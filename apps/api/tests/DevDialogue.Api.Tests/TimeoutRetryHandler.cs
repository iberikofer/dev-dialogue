namespace DevDialogue.Api.Tests;

/// <summary>
/// Gives each request to a live model a time limit and sends it again once the limit is hit,
/// so a hung Ollama shows up in the log instead of stalling a batch run without a word.
/// </summary>
public sealed class TimeoutRetryHandler(
    TimeSpan timeout, int attempts, Action<string> log, HttpMessageHandler? inner = null, Func<Task>? beforeRetry = null)
    : DelegatingHandler(inner ?? new HttpClientHandler())
{
    protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
    {
        var body = request.Content is null ? null : await request.Content.ReadAsByteArrayAsync(cancellationToken);
        var contentType = request.Content?.Headers.ContentType;
        for (var attempt = 1; ; attempt++)
        {
            using var limit = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            limit.CancelAfter(timeout);
            using var copy = new HttpRequestMessage(request.Method, request.RequestUri);
            if (body != null)
            {
                copy.Content = new ByteArrayContent(body);
                copy.Content.Headers.ContentType = contentType;
            }

            try
            {
                var response = await base.SendAsync(copy, limit.Token);
                // Ollama without streaming sends the whole reply at once; read it inside the limit too.
                await response.Content.LoadIntoBufferAsync(limit.Token);
                return response;
            }
            catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
            {
                log($"TIMEOUT {timeout.TotalSeconds:0} s: {request.RequestUri?.AbsolutePath}, attempt {attempt} of {attempts}");
                if (attempt >= attempts)
                {
                    throw new TimeoutException($"No reply from the model in {attempts} attempts of {timeout.TotalSeconds:0} s.");
                }
                if (beforeRetry != null)
                {
                    await beforeRetry();
                }
            }
        }
    }

    /// <summary>An HttpClient whose own timeout does not cut the retries short.</summary>
    public static HttpClient CreateClient(TimeSpan timeout, int attempts, Action<string> log, Uri? baseAddress = null, Func<Task>? beforeRetry = null)
        => new(new TimeoutRetryHandler(timeout, attempts, log, beforeRetry: beforeRetry)) { Timeout = Timeout.InfiniteTimeSpan, BaseAddress = baseAddress };
}
