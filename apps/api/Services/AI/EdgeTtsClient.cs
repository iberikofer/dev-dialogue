using System.Buffers.Binary;
using System.Globalization;
using System.Net;
using System.Net.WebSockets;
using System.Security;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// Native .NET Microsoft Edge neural TTS client over WebSocket (no Python / edge-tts dependency).
/// Synthesizes 24 kHz 48 kbps mono MP3 audio along with WordBoundary timestamps.
/// </summary>
public static partial class EdgeTtsClient
{
    private const string BaseUrl = "speech.platform.bing.com/consumer/speech/synthesize/readaloud";
    private const string TrustedClientToken = "6A5AA1D4EAFF4E9FB37E23D68491D6F4";
    private const string ChromiumFullVersion = "143.0.3650.75";
    private const string ChromiumMajorVersion = "143";
    private const string SecMsGecVersion = "2-" + ChromiumFullVersion;
    private const long WinEpochSeconds = 11644473600L;
    private const long TicksPerSecond = 10_000_000L;
    private const long Mp3BitrateBps = 48_000L;
    private const int MaxChunkUtf8Bytes = 3200;

    private static double _clockSkewSeconds;

    [GeneratedRegex(@"^([a-z]{2,})-([A-Z]{2,})-(.+Neural)$", RegexOptions.CultureInvariant)]
    private static partial Regex ShortVoiceRegex();

    [GeneratedRegex(@"^[+-]\d+%$", RegexOptions.CultureInvariant)]
    private static partial Regex RateRegex();

    [GeneratedRegex(@"^[+-]\d+Hz$", RegexOptions.CultureInvariant)]
    private static partial Regex PitchRegex();

    public sealed record SynthesisResult(byte[] Mp3Bytes, List<AvatarWordBoundary> Words);

    public static async Task<SynthesisResult> SynthesizeAsync(
        string text,
        string voice,
        string rate = "+0%",
        string pitch = "+0Hz",
        CancellationToken cancellationToken = default)
    {
        var fullVoice = NormalizeVoice(voice);
        var validRate = RateRegex().IsMatch(rate) ? rate : "+0%";
        var validPitch = PitchRegex().IsMatch(pitch) ? pitch : "+0Hz";

        var sanitized = RemoveIncompatibleChars(text);
        var chunks = SplitTextIntoChunks(sanitized, MaxChunkUtf8Bytes);

        using var audioStream = new MemoryStream();
        var words = new List<AvatarWordBoundary>();
        long cumulativeAudioBytes = 0;

        foreach (var chunk in chunks)
        {
            if (string.IsNullOrWhiteSpace(chunk))
                continue;

            var escaped = SecurityElement.Escape(chunk) ?? string.Empty;
            var offsetCompensationTicks = cumulativeAudioBytes * 8L * TicksPerSecond / Mp3BitrateBps;

            var (chunkAudio, chunkWords) = await SynthesizeChunkWithRetryAsync(
                escaped, fullVoice, validRate, validPitch, offsetCompensationTicks, cancellationToken);

            await audioStream.WriteAsync(chunkAudio, cancellationToken);
            cumulativeAudioBytes += chunkAudio.Length;
            words.AddRange(chunkWords);
        }

        var mp3Bytes = audioStream.ToArray();
        if (mp3Bytes.Length == 0)
            throw new InvalidOperationException("Edge TTS returned no audio data.");

        return new SynthesisResult(mp3Bytes, words);
    }

    private static async Task<(byte[] Audio, List<AvatarWordBoundary> Words)> SynthesizeChunkWithRetryAsync(
        string escapedText,
        string fullVoice,
        string rate,
        string pitch,
        long offsetCompensationTicks,
        CancellationToken cancellationToken)
    {
        const int maxAttempts = 2;
        Exception? lastError = null;

        for (var attempt = 0; attempt < maxAttempts; attempt++)
        {
            try
            {
                return await StreamChunkAsync(
                    escapedText, fullVoice, rate, pitch, offsetCompensationTicks, cancellationToken);
            }
            catch (WebSocketException ex) when (attempt + 1 < maxAttempts)
            {
                lastError = ex;
                await Task.Delay(350, cancellationToken);
            }
            catch (Exception ex) when (attempt + 1 < maxAttempts && !cancellationToken.IsCancellationRequested)
            {
                lastError = ex;
                await Task.Delay(350, cancellationToken);
            }
        }

        throw new InvalidOperationException(
            $"Native Edge TTS failed: {lastError?.Message ?? "unknown error"}", lastError);
    }

    private static async Task<(byte[] Audio, List<AvatarWordBoundary> Words)> StreamChunkAsync(
        string escapedText,
        string fullVoice,
        string rate,
        string pitch,
        long offsetCompensationTicks,
        CancellationToken cancellationToken)
    {
        var connectionId = Guid.NewGuid().ToString("N");
        var secMsGec = GenerateSecMsGecV2();
        var uri = new Uri(
            $"wss://{BaseUrl}/edge/v1?TrustedClientToken={TrustedClientToken}" +
            $"&ConnectionId={connectionId}&Sec-MS-GEC={secMsGec}&Sec-MS-GEC-Version={SecMsGecVersion}");

        using var ws = new ClientWebSocket();
        ws.Options.SetRequestHeader("Pragma", "no-cache");
        ws.Options.SetRequestHeader("Cache-Control", "no-cache");
        ws.Options.SetRequestHeader("Origin", "chrome-extension://jdiccldimpdaibmpdkjnbmckianbfold");
        ws.Options.SetRequestHeader(
            "User-Agent",
            $"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/{ChromiumMajorVersion}.0.0.0 Safari/537.36 Edg/{ChromiumMajorVersion}.0.0.0");
        ws.Options.SetRequestHeader("Accept-Language", "en-US,en;q=0.9");
        ws.Options.SetRequestHeader("Cookie", $"muid={GenerateMuid()};");
        ws.Options.CollectHttpResponseDetails = true;

        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeoutCts.CancelAfter(TimeSpan.FromSeconds(25));

        try
        {
            await ws.ConnectAsync(uri, timeoutCts.Token);
        }
        catch (WebSocketException) when (ws.HttpStatusCode == HttpStatusCode.Forbidden && ws.HttpResponseHeaders is not null)
        {
            if (ws.HttpResponseHeaders.TryGetValue("Date", out var dateValues))
            {
                var dateHeader = dateValues.FirstOrDefault();
                if (!string.IsNullOrWhiteSpace(dateHeader) &&
                    DateTimeOffset.TryParse(dateHeader, CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal, out var serverTime))
                {
                    var clientNow = DateTimeOffset.UtcNow.ToUnixTimeSeconds() + _clockSkewSeconds;
                    _clockSkewSeconds += serverTime.ToUnixTimeSeconds() - clientNow;
                }
            }
            throw;
        }

        // 1. Send speech.config
        var configPayload =
            $"X-Timestamp:{FormatJsUtcDate()}\r\n" +
            "Content-Type:application/json; charset=utf-8\r\n" +
            "Path:speech.config\r\n\r\n" +
            "{\"context\":{\"synthesis\":{\"audio\":{\"metadataoptions\":{" +
            "\"sentenceBoundaryEnabled\":\"false\",\"wordBoundaryEnabled\":\"true\"}," +
            "\"outputFormat\":\"audio-24khz-48kbitrate-mono-mp3\"}}}}\r\n";

        await SendTextAsync(ws, configPayload, timeoutCts.Token);

        // 2. Send SSML request
        var requestId = Guid.NewGuid().ToString("N");
        var ssml =
            "<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='en-US'>" +
            $"<voice name='{fullVoice}'>" +
            $"<prosody pitch='{pitch}' rate='{rate}' volume='+0%'>{escapedText}</prosody>" +
            "</voice></speak>";

        var ssmlPayload =
            $"X-RequestId:{requestId}\r\n" +
            "Content-Type:application/ssml+xml\r\n" +
            $"X-Timestamp:{FormatJsUtcDate()}Z\r\n" +
            "Path:ssml\r\n\r\n" +
            ssml;

        await SendTextAsync(ws, ssmlPayload, timeoutCts.Token);

        // 3. Receive audio + metadata until turn.end
        using var audioOut = new MemoryStream();
        var words = new List<AvatarWordBoundary>();
        var buffer = new byte[16 * 1024];
        using var messageBuffer = new MemoryStream();
        var turnEnded = false;

        while (ws.State == WebSocketState.Open && !turnEnded)
        {
            messageBuffer.SetLength(0);
            WebSocketReceiveResult recv;
            do
            {
                recv = await ws.ReceiveAsync(buffer, timeoutCts.Token);
                if (recv.MessageType == WebSocketMessageType.Close)
                    break;
                if (recv.Count > 0)
                    messageBuffer.Write(buffer, 0, recv.Count);
            }
            while (!recv.EndOfMessage);

            if (recv.MessageType == WebSocketMessageType.Close)
                break;

            var msgBytes = messageBuffer.ToArray();
            if (recv.MessageType == WebSocketMessageType.Text)
            {
                var msgText = Encoding.UTF8.GetString(msgBytes);
                var sepIdx = msgText.IndexOf("\r\n\r\n", StringComparison.Ordinal);
                if (sepIdx < 0) continue;

                var headerBlock = msgText[..sepIdx];
                var body = msgText[(sepIdx + 4)..];
                var path = ExtractHeader(headerBlock, "Path");

                if (string.Equals(path, "audio.metadata", StringComparison.OrdinalIgnoreCase))
                {
                    ParseWordMetadata(body, offsetCompensationTicks, words);
                }
                else if (string.Equals(path, "turn.end", StringComparison.OrdinalIgnoreCase))
                {
                    turnEnded = true;
                }
            }
            else if (recv.MessageType == WebSocketMessageType.Binary)
            {
                if (msgBytes.Length < 2) continue;
                var headerLen = BinaryPrimitives.ReadUInt16BigEndian(msgBytes.AsSpan(0, 2));
                var dataOffset = 2 + headerLen;
                if (dataOffset > msgBytes.Length) continue;

                var headerBlock = Encoding.UTF8.GetString(msgBytes, 2, headerLen);
                var path = ExtractHeader(headerBlock, "Path");
                if (string.Equals(path, "audio", StringComparison.OrdinalIgnoreCase) && dataOffset < msgBytes.Length)
                {
                    audioOut.Write(msgBytes, dataOffset, msgBytes.Length - dataOffset);
                }
            }
        }

        if (ws.State == WebSocketState.Open)
        {
            try
            {
                await ws.CloseAsync(WebSocketCloseStatus.NormalClosure, "done", CancellationToken.None);
            }
            catch
            {
                // Ignore graceful close errors.
            }
        }

        var resultAudio = audioOut.ToArray();
        if (!turnEnded && resultAudio.Length == 0)
            throw new InvalidOperationException("Edge TTS connection closed before audio was received.");

        return (resultAudio, words);
    }

    private static Task SendTextAsync(ClientWebSocket ws, string text, CancellationToken ct)
    {
        var bytes = Encoding.UTF8.GetBytes(text);
        return ws.SendAsync(bytes, WebSocketMessageType.Text, true, ct);
    }

    private static string? ExtractHeader(string headerBlock, string name)
    {
        var lines = headerBlock.Split("\r\n", StringSplitOptions.RemoveEmptyEntries);
        foreach (var line in lines)
        {
            var colon = line.IndexOf(':');
            if (colon <= 0) continue;
            if (line[..colon].Trim().Equals(name, StringComparison.OrdinalIgnoreCase))
                return line[(colon + 1)..].Trim();
        }
        return null;
    }

    private static void ParseWordMetadata(string json, long offsetCompensationTicks, List<AvatarWordBoundary> words)
    {
        try
        {
            using var doc = JsonDocument.Parse(json);
            if (!doc.RootElement.TryGetProperty("Metadata", out var metaArr) || metaArr.ValueKind != JsonValueKind.Array)
                return;

            foreach (var item in metaArr.EnumerateArray())
            {
                var type = item.TryGetProperty("Type", out var tEl) ? tEl.GetString() : null;
                if (!string.Equals(type, "WordBoundary", StringComparison.OrdinalIgnoreCase))
                    continue;

                if (!item.TryGetProperty("Data", out var dataEl))
                    continue;

                var offsetTicks = (dataEl.TryGetProperty("Offset", out var oEl) ? oEl.GetInt64() : 0L) + offsetCompensationTicks;
                var durTicks = dataEl.TryGetProperty("Duration", out var dEl) ? dEl.GetInt64() : 0L;
                var wordText = string.Empty;
                if (dataEl.TryGetProperty("text", out var txtObj) && txtObj.TryGetProperty("Text", out var txtEl))
                    wordText = WebUtility.HtmlDecode(txtEl.GetString() ?? string.Empty);

                var start = Math.Round(offsetTicks / (double)TicksPerSecond, 3);
                var duration = Math.Round(durTicks / (double)TicksPerSecond, 3);
                var end = Math.Round((offsetTicks + durTicks) / (double)TicksPerSecond, 3);
                words.Add(new AvatarWordBoundary(start, duration, end, wordText));
            }
        }
        catch
        {
            // Non-fatal metadata parse failure.
        }
    }

    private static string NormalizeVoice(string voice)
    {
        var trimmed = string.IsNullOrWhiteSpace(voice) ? "uk-UA-OstapNeural" : voice.Trim();
        if (trimmed.StartsWith("Microsoft Server Speech Text to Speech Voice (", StringComparison.Ordinal))
            return trimmed;

        var m = ShortVoiceRegex().Match(trimmed);
        if (!m.Success)
            return "Microsoft Server Speech Text to Speech Voice (uk-UA, OstapNeural)";

        var lang = m.Groups[1].Value;
        var region = m.Groups[2].Value;
        var name = m.Groups[3].Value;
        var dash = name.IndexOf('-');
        if (dash > 0)
        {
            region = $"{region}-{name[..dash]}";
            name = name[(dash + 1)..];
        }

        return $"Microsoft Server Speech Text to Speech Voice ({lang}-{region}, {name})";
    }

    private static string RemoveIncompatibleChars(string text)
    {
        var sb = new StringBuilder(text.Length);
        foreach (var ch in text)
        {
            var code = (int)ch;
            if ((code >= 0 && code <= 8) || (code >= 11 && code <= 12) || (code >= 14 && code <= 31))
                sb.Append(' ');
            else
                sb.Append(ch);
        }
        return sb.ToString().Trim();
    }

    private static List<string> SplitTextIntoChunks(string text, int maxUtf8Bytes)
    {
        var result = new List<string>();
        if (Encoding.UTF8.GetByteCount(text) <= maxUtf8Bytes)
        {
            result.Add(text);
            return result;
        }

        var remaining = text.AsSpan();
        while (!remaining.IsEmpty)
        {
            if (Encoding.UTF8.GetByteCount(remaining) <= maxUtf8Bytes)
            {
                result.Add(remaining.ToString().Trim());
                break;
            }

            var splitAt = remaining.Length;
            while (splitAt > 1 && Encoding.UTF8.GetByteCount(remaining[..splitAt]) > maxUtf8Bytes)
                splitAt -= Math.Max(1, splitAt / 8);

            var breakIdx = remaining[..splitAt].LastIndexOfAny(".!?\n ".AsSpan());
            if (breakIdx > splitAt / 3)
                splitAt = breakIdx + 1;

            result.Add(remaining[..splitAt].ToString().Trim());
            remaining = remaining[splitAt..].TrimStart();
        }

        return result;
    }

    private static string FormatJsUtcDate()
        => DateTime.UtcNow.ToString("ddd MMM dd yyyy HH:mm:ss 'GMT+0000 (Coordinated Universal Time)'", CultureInfo.InvariantCulture);

    private static string GenerateMuid()
        => Convert.ToHexString(RandomNumberGenerator.GetBytes(16));

    // ---- Edge-TTS v2 Sec-MS-GEC DRM token (<CS64 16 hex>-<SHA256 64 hex>) ----

    private static readonly uint[] Sha256Initial =
    [
        0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
        0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19
    ];

    private static readonly uint[] Sha256State =
    [
        0xFD9FBEA2, 0x91243CE7, 0xBE499094, 0xCD2E1E0A,
        0x6C006F49, 0x04BD35AB, 0xFEB0A7E4, 0x03EFFBD2
    ];

    private static readonly uint[] Sha256Schedule =
    [
        0xEB24BF9E, 0x1558691F, 0xA0C09EE2, 0x0CFA32BA,
        0xA622EE8C, 0xD1DD9491, 0xC0DD25A0, 0xF9E70AB6,
        0xF0C31573, 0x7058CE4E, 0x7188E606, 0x00E5AB33,
        0xD258B060, 0x72766564
    ];

    private static readonly uint[] Sha256RoundConstants =
    [
        0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5, 0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5,
        0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3, 0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
        0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC, 0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA,
        0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7, 0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
        0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13, 0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85,
        0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3, 0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
        0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5, 0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3,
        0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208, 0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2
    ];

    private const uint Sha256Adjustment = 0xC9DC06A7;
    private const uint Sha256Sigma0Adjustment = 0x059C0B80;
    private const uint Sha256Sigma1Adjustment = 0x000B92C0;

    private static readonly (uint Coeff, uint Offset)[] Cs64Coefficients =
    [
        (0xE82E91B1, 0xB32700D0), (0x44DE24C6, 0x88DFF51D), (0x3BEB65BC, 0x29514038), (0xC89C5933, 0xB328CBDF),
        (0x8D1EC211, 0xD405B4D5), (0x314EF5D5, 0x26E55F3C), (0xE92491B1, 0x607801C6), (0xF0A5B9D5, 0x82B2C1FB),
        (0x06064CF3, 0xFA51A3DA), (0xDA79FA60, 0x207CC464), (0xBED20560, 0x3C3C74F3), (0x89F9C9F8, 0xD2D14B61),
        (0x35FA38C6, 0xBB04A2C1), (0xCB49E3C6, 0xC5626167)
    ];

    private const uint Cs64Factor = 0x82893933;
    private const uint Cs64Adjustment0 = 0xF2F90B1A;
    private const uint Cs64Adjustment1 = 0x0B1A0000;

    private static string GenerateSecMsGecV2()
    {
        var unixSeconds = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() / 1000.0 + _clockSkewSeconds;
        var ticks = unixSeconds + WinEpochSeconds;
        ticks -= ticks % 300.0;
        ticks *= TicksPerSecond;

        var data = Encoding.ASCII.GetBytes($"{ticks:F0}{TrustedClientToken}");
        var digest = ComputeSha256V2(data);
        var (cs0, cs1) = ComputeCs64(data, digest);

        Span<byte> csBytes = stackalloc byte[8];
        BinaryPrimitives.WriteUInt32LittleEndian(csBytes[..4], cs0);
        BinaryPrimitives.WriteUInt32LittleEndian(csBytes[4..], cs1);

        return $"{Convert.ToHexString(csBytes)}-{Convert.ToHexString(digest)}";
    }

    private static uint RotR(uint v, int n) => (v >> n) | (v << (32 - n));
    private static uint Rol16(uint v) => (v << 16) | (v >> 16);
    private static uint Sigma0(uint v) => RotR(v, 7) ^ RotR(v, 18) ^ (v >> 3);
    private static uint Sigma1(uint v) => RotR(v, 17) ^ RotR(v, 19) ^ (v >> 10);

    private static void ExpandSchedule(uint[] w, int firstWord)
    {
        unchecked
        {
            for (var i = firstWord; i < 64; i++)
                w[i] = Sigma1(w[i - 2]) + w[i - 7] + Sigma0(w[i - 15]) + w[i - 16];
        }
    }

    private static uint[] RunSha256Rounds(uint[] state, uint[] w, int firstRound)
    {
        unchecked
        {
            uint a = state[0], b = state[1], c = state[2], d = state[3],
                 e = state[4], f = state[5], g = state[6], h = state[7];

            for (var i = firstRound; i < 64; i++)
            {
                var k = (firstRound == 14 && i == 14) ? Sha256Adjustment : Sha256RoundConstants[i];
                var s1 = RotR(e, 6) ^ RotR(e, 11) ^ RotR(e, 25);
                var ch = g ^ (e & (f ^ g));
                var t1 = h + s1 + ch + k + w[i];
                var s0 = RotR(a, 2) ^ RotR(a, 13) ^ RotR(a, 22);
                var maj = (a & b) | (c & (a | b));
                var t2 = s0 + maj;

                h = g;
                g = f;
                f = e;
                e = d + t1;
                d = c;
                c = b;
                b = a;
                a = t1 + t2;
            }

            return [a, b, c, d, e, f, g, h];
        }
    }

    private static byte[] ComputeSha256V2(byte[] data)
    {
        unchecked
        {
            // Initial state from first 7 bytes
            var initW = new uint[64];
            initW[14] = ((uint)data[0] << 16) | ((uint)data[1] << 8) | data[2];
            initW[15] = BinaryPrimitives.ReadUInt32BigEndian(data.AsSpan(3, 4));

            for (var i = 16; i < 30; i++)
            {
                var v = Sha256Schedule[i - 16];
                if (i - 2 >= 14)
                    v += i == 16 ? (Sigma1(initW[i - 2]) ^ Sha256Sigma1Adjustment) : Sigma1(initW[i - 2]);
                if (i - 7 >= 14)
                    v += initW[i - 7];
                if (i - 15 >= 14)
                    v += i == 29 ? (Sigma0(initW[i - 15]) ^ Sha256Sigma0Adjustment) : Sigma0(initW[i - 15]);
                initW[i] = v;
            }

            initW[30] = Sigma1(initW[28]) + initW[23] + Sigma0(initW[15]) + initW[14]
                        + Sha256Adjustment - Sha256RoundConstants[14];
            ExpandSchedule(initW, 31);

            var working = RunSha256Rounds(Sha256State, initW, 14);
            var state = new uint[8];
            for (var i = 0; i < 8; i++)
                state[i] = Sha256Initial[i] + working[i];

            // Pad remaining bytes
            var totalLen = 57 + data.Length;
            var remLen = data.Length - 7;
            var padZeros = ((55 - totalLen) % 64 + 64) % 64;
            var padded = new byte[remLen + 1 + padZeros + 8];
            Buffer.BlockCopy(data, 7, padded, 0, remLen);
            padded[remLen] = 0x80;
            BinaryPrimitives.WriteUInt64BigEndian(padded.AsSpan(padded.Length - 8, 8), (ulong)totalLen * 8UL);

            var w = new uint[64];
            for (var off = 0; off < padded.Length; off += 64)
            {
                for (var i = 0; i < 16; i++)
                    w[i] = BinaryPrimitives.ReadUInt32BigEndian(padded.AsSpan(off + i * 4, 4));
                ExpandSchedule(w, 16);
                var blk = RunSha256Rounds(state, w, 0);
                for (var i = 0; i < 8; i++)
                    state[i] += blk[i];
            }

            var output = new byte[32];
            for (var i = 0; i < 8; i++)
                BinaryPrimitives.WriteUInt32BigEndian(output.AsSpan(i * 4, 4), state[i]);
            return output;
        }
    }

    private static (uint Word0, uint Word1) ComputeCs64(byte[] data, byte[] digest)
    {
        unchecked
        {
            var keyA = BinaryPrimitives.ReadUInt32LittleEndian(digest.AsSpan(0, 4)) | 1u;
            var keyB = BinaryPrimitives.ReadUInt32LittleEndian(digest.AsSpan(4, 4)) | 1u;
            var factorA = keyA * Cs64Factor;
            var factorB = keyB * Cs64Factor;

            var terms = new List<uint>(32);
            var offsets = new List<uint>(32);
            for (var i = 0; i < Cs64Coefficients.Length; i++)
            {
                terms.Add(Cs64Coefficients[i].Coeff * ((i & 1) == 0 ? factorA : factorB));
                offsets.Add(Cs64Coefficients[i].Offset);
            }

            var prefLen = 1 + data.Length;
            var padLen = prefLen + ((4 - (prefLen % 4)) % 4);
            var wordCount = padLen / 4;
            if ((wordCount & 1) != 0) wordCount++;

            var buf = new byte[wordCount * 4];
            Buffer.BlockCopy(data, 0, buf, 1, data.Length);

            for (var i = 0; i < wordCount; i++)
            {
                var word = BinaryPrimitives.ReadUInt32LittleEndian(buf.AsSpan(i * 4, 4));
                var term = word * ((i & 1) == 0 ? keyA : keyB);
                var offset = Rol16(word) * ((i & 1) == 0 ? 0xEF0569FBu : 0xC31713DBu);
                if (i == 0)
                {
                    term += Cs64Adjustment0 * factorA;
                    offset += Cs64Adjustment1;
                }
                terms.Add(term);
                offsets.Add(offset);
            }

            uint swapAcc = 0, swapLast = 0, state = 0, acc = 0;
            for (var i = 0; i < terms.Count; i += 2)
            {
                var x = terms[i];
                var y = terms[i + 1];

                var t = Rol16(offsets[i] + x);
                var q = t * 0x76F50F34u;
                swapAcc += Rol16(q) * 0xC3EFEA97u + q;

                t = Rol16(offsets[i + 1] + y);
                q = t * 0x1881CE3Cu;
                swapLast = Rol16(q) * 0x35BD1EC9u + q;
                swapAcc += swapLast;

                state = state * keyA + x;
                state = Rol16(state) * 0xCF98B111u;
                state = Rol16(state) * 0x87085B9Fu;
                state = Rol16(state) * 0x12CEB96Du;
                state = Rol16(state) * 0x257E1D83u;
                acc += state;

                t = state * keyB + y;
                t = Rol16(t) * 0xA27416F5u;
                t = Rol16(t) * 0xD38396FFu;
                state = Rol16(Rol16(t) * 0x7C932B89u) * 0xBFA49F69u;
                acc += state;
            }

            return (swapLast ^ state, swapAcc ^ acc);
        }
    }
}
