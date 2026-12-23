using System.Diagnostics;
using System.Net.Http.Json;
using System.Text;
using System.Text.Json;

namespace DevDialogue.Api.Services.AI;

public sealed record LocalModelStatusDto(
    string AiProvider,
    string Model,
    bool Required,
    bool OllamaInstalled,
    bool OllamaRunning,
    bool ModelDownloaded,
    bool IsDownloading,
    int DownloadProgress,
    string StatusText,
    string Error,
    bool AvatarServerReady = true,
    bool AvatarHttp8080Running = false,
    bool AvatarTts8085Running = false,
    bool RhubarbAvailable = false,
    string AvatarStatusText = "",
    bool SttModelReady = true,
    bool SttModelInitialized = false,
    string SttModelName = "parakeet-tdt-0.6b-v3",
    bool BypassLocalModels = false,
    bool HasCloudApiKey = false,
    string CloudBaseUrl = "",
    bool ModelLoadedInContext = false,
    bool IsLoadingModel = false,
    IReadOnlyList<string>? InstalledModels = null,
    string DownloadingModel = "",
    bool SttDownloading = false,
    int SttDownloadProgress = 0,
    bool SttInitializing = false,
    string SttError = ""
);

/// <summary>
/// Inspects and downloads the local Ollama models (e.g. qwen2.5:1.5b, gemma3:4b, gemma4:e4b)
/// and manages preload/unload lifecycle tied to the desktop application.
/// </summary>
public sealed class LocalModelManager
{
    public static readonly string[] SupportedCatalogModels = ["qwen2.5:1.5b", "gemma3:4b", "gemma4:e4b"];

    private readonly IConfiguration _config;
    private readonly ILogger<LocalModelManager> _logger;
    private readonly ParakeetSpeechToTextService _sttService;
    private readonly AiRuntimeModeState _aiMode;
    private readonly object _sync = new();

    private bool _isDownloading;
    private bool _isLoadingModel;
    private int _downloadProgress;
    private string _downloadingModel = string.Empty;
    private string _statusText = string.Empty;
    private string _lastError = string.Empty;
    private bool _sttDownloading;
    private int _sttDownloadProgress;
    private bool _sttInitializing;
    private string _sttError = string.Empty;
    private int _sttWorkflowRunning;

    public LocalModelManager(
        IConfiguration config,
        ILogger<LocalModelManager> logger,
        ParakeetSpeechToTextService sttService,
        AiRuntimeModeState? aiMode = null)
    {
        _config = config;
        _logger = logger;
        _sttService = sttService;
        _aiMode = aiMode ?? new AiRuntimeModeState(config);
    }

    public string AiProvider => _aiMode.Provider;

    public string OllamaUrl => _aiMode.OllamaUrl;

    public string ModelName => _aiMode.ActiveModel;

    public bool BypassLocalModels => _aiMode.BypassLocalModels;

    public bool IsLocalModelRequired => _aiMode.IsLocalModelRequired;

    public async Task<LocalModelStatusDto> GetStatusAsync(
        CancellationToken cancellationToken = default,
        bool autoStartOllama = true)
    {
        var model = ModelName;
        var required = IsLocalModelRequired;
        if (!required)
        {
            var nonLocalStatus = AiProvider switch
            {
                "Cloud" => _aiMode.HasCloudApiKey
                    ? $"Cloud API ready ({_aiMode.CloudModel})"
                    : "Cloud API key missing (set AI:ApiKey in appsettings.Local.json)",
                "Mock" => "Mock AI ready",
                _ => "Local models bypassed"
            };

            return new LocalModelStatusDto(
                AiProvider: AiProvider,
                Model: model,
                Required: false,
                OllamaInstalled: false,
                OllamaRunning: false,
                ModelDownloaded: true,
                IsDownloading: false,
                DownloadProgress: 100,
                StatusText: nonLocalStatus,
                Error: string.Empty,
                BypassLocalModels: _aiMode.BypassLocalModels,
                HasCloudApiKey: _aiMode.HasCloudApiKey,
                CloudBaseUrl: _aiMode.CloudBaseUrl,
                ModelLoadedInContext: true,
                IsLoadingModel: false,
                InstalledModels: Array.Empty<string>(),
                DownloadingModel: string.Empty
            );
        }

        var ollamaPath = FindOllamaExecutable();
        var installed = !string.IsNullOrEmpty(ollamaPath);
        var running = false;
        var modelDownloaded = false;
        var modelLoadedInContext = false;
        var installedSet = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        if (installed && autoStartOllama && !await PingOllamaAsync(cancellationToken))
        {
            await EnsureOllamaRunningAsync(cancellationToken);
        }

        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(2) };
            using var resp = await http.GetAsync($"{OllamaUrl}/api/tags", cancellationToken);
            if (resp.IsSuccessStatusCode)
            {
                running = true;
                var json = await resp.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
                if (json.TryGetProperty("models", out var modelsArr) && modelsArr.ValueKind == JsonValueKind.Array)
                {
                    foreach (var item in modelsArr.EnumerateArray())
                    {
                        var name = item.TryGetProperty("name", out var n) ? n.GetString()?.Trim() : null;
                        var modelField = item.TryGetProperty("model", out var m) ? m.GetString()?.Trim() : null;
                        if (!string.IsNullOrWhiteSpace(name))
                        {
                            installedSet.Add(name);
                        }
                        if (!string.IsNullOrWhiteSpace(modelField))
                        {
                            installedSet.Add(modelField);
                        }
                        if (string.Equals(name, model, StringComparison.OrdinalIgnoreCase)
                            || string.Equals(modelField, model, StringComparison.OrdinalIgnoreCase))
                        {
                            modelDownloaded = true;
                        }
                    }
                }
            }
        }
        catch
        {
            running = false;
        }

        if (running && modelDownloaded)
        {
            modelLoadedInContext = await IsModelLoadedInContextAsync(model, cancellationToken);
        }

        if (!running)
        {
            if (HasManifestOnDisk(model))
            {
                modelDownloaded = true;
                installedSet.Add(model);
            }
            foreach (var catalogModel in SupportedCatalogModels)
            {
                if (HasManifestOnDisk(catalogModel))
                {
                    installedSet.Add(catalogModel);
                }
            }
        }

        bool downloading;
        bool loadingModel;
        int progress;
        string downloadingModel;
        string statusText;
        string error;
        bool sttDownloading;
        int sttDownloadProgress;
        bool sttInitializing;
        string sttError;
        lock (_sync)
        {
            downloading = _isDownloading;
            loadingModel = _isLoadingModel;
            downloadingModel = _isDownloading ? _downloadingModel : string.Empty;
            progress = downloading ? _downloadProgress : (modelDownloaded ? 100 : 0);
            statusText = downloading && !string.IsNullOrWhiteSpace(_statusText)
                ? _statusText
                : (modelDownloaded
                    ? (modelLoadedInContext
                        ? "Ready"
                        : (loadingModel ? "Loading model into context..." : (running ? "Model downloaded" : "Ollama stopped")))
                    : (installed ? "Model not downloaded" : "Ollama not installed"));
            error = _lastError;
            sttDownloading = _sttDownloading;
            sttDownloadProgress = _sttDownloading ? _sttDownloadProgress : (_sttService.IsModelAvailable ? 100 : 0);
            sttInitializing = _sttInitializing;
            sttError = _sttError;
        }

        return new LocalModelStatusDto(
            AiProvider: AiProvider,
            Model: model,
            Required: IsLocalModelRequired,
            OllamaInstalled: installed,
            OllamaRunning: running,
            ModelDownloaded: modelDownloaded,
            IsDownloading: downloading,
            DownloadProgress: progress,
            StatusText: statusText,
            Error: error,
            SttModelReady: _sttService.IsModelAvailable,
            SttModelInitialized: _sttService.IsInitialized,
            SttModelName: _sttService.ModelName,
            BypassLocalModels: _aiMode.BypassLocalModels,
            HasCloudApiKey: _aiMode.HasCloudApiKey,
            CloudBaseUrl: _aiMode.CloudBaseUrl,
            ModelLoadedInContext: modelLoadedInContext,
            IsLoadingModel: loadingModel,
            InstalledModels: installedSet.OrderBy(x => x, StringComparer.OrdinalIgnoreCase).ToList(),
            DownloadingModel: downloadingModel,
            SttDownloading: sttDownloading,
            SttDownloadProgress: sttDownloadProgress,
            SttInitializing: sttInitializing,
            SttError: sttError
        );
    }

    public Task<LocalModelStatusDto> StartPreloadAsync(CancellationToken cancellationToken = default)
    {
        if (!IsLocalModelRequired)
        {
            return GetStatusAsync(cancellationToken, autoStartOllama: false);
        }

        lock (_sync)
        {
            if (_isLoadingModel || _isDownloading)
            {
                return GetStatusAsync(cancellationToken, autoStartOllama: false);
            }
            _isLoadingModel = true;
            _lastError = string.Empty;
        }

        _ = Task.Run(async () =>
        {
            try
            {
                if (!await EnsureOllamaRunningAsync(CancellationToken.None))
                {
                    throw new InvalidOperationException($"Ollama server did not respond on {OllamaUrl}.");
                }
                if (!HasManifestOnDisk(ModelName))
                {
                    return;
                }
                // Evict any OTHER models currently sitting in VRAM so only one model occupies memory.
                await UnloadOtherModelsAsync(ModelName, CancellationToken.None);

                if (await IsModelLoadedInContextAsync(ModelName, CancellationToken.None))
                {
                    return;
                }

                using var http = new HttpClient { Timeout = TimeSpan.FromMinutes(3) };
                var payload = new
                {
                    model = ModelName,
                    prompt = "",
                    keep_alive = "30m",
                    stream = false,
                    options = new
                    {
                        num_ctx = 4096
                    }
                };
                using var resp = await http.PostAsJsonAsync($"{OllamaUrl}/api/generate", payload, CancellationToken.None);
                resp.EnsureSuccessStatusCode();
            }
            catch (Exception ex)
            {
                _logger.LogWarning(ex, "Failed to preload model {Model} into Ollama context.", ModelName);
                lock (_sync)
                {
                    _lastError = ex.Message;
                }
            }
            finally
            {
                lock (_sync)
                {
                    _isLoadingModel = false;
                }
            }
        });

        return GetStatusAsync(cancellationToken, autoStartOllama: true);
    }

    public async Task<LocalModelStatusDto> SelectModelAsync(string targetModel, CancellationToken cancellationToken = default)
    {
        var trimmed = (targetModel ?? string.Empty).Trim();
        if (string.IsNullOrWhiteSpace(trimmed))
        {
            return await GetStatusAsync(cancellationToken, autoStartOllama: false);
        }

        var previousModel = ModelName;
        if (!string.Equals(previousModel, trimmed, StringComparison.OrdinalIgnoreCase))
        {
            await UnloadModelAsync(previousModel, cancellationToken);
            _aiMode.SetOllamaModel(trimmed);
        }

        lock (_sync)
        {
            _lastError = string.Empty;
        }

        return await StartPreloadAsync(cancellationToken);
    }

    public async Task<LocalModelStatusDto> DeleteModelAsync(string targetModel, CancellationToken cancellationToken = default)
    {
        var trimmed = (targetModel ?? string.Empty).Trim();
        if (string.IsNullOrWhiteSpace(trimmed))
        {
            return await GetStatusAsync(cancellationToken, autoStartOllama: false);
        }

        lock (_sync)
        {
            if (_isDownloading && string.Equals(_downloadingModel, trimmed, StringComparison.OrdinalIgnoreCase))
            {
                _lastError = "Неможливо видалити модель під час її завантаження.";
                return GetStatusAsync(cancellationToken, autoStartOllama: false).GetAwaiter().GetResult();
            }
            _lastError = string.Empty;
        }

        var wasActive = string.Equals(ModelName, trimmed, StringComparison.OrdinalIgnoreCase);

        try
        {
            await UnloadModelAsync(trimmed, cancellationToken);
        }
        catch (Exception ex)
        {
            _logger.LogDebug(ex, "Unload before delete skipped for {Model}.", trimmed);
        }

        var deleted = false;
        string? deleteError = null;

        try
        {
            if (!await PingOllamaAsync(cancellationToken))
            {
                await EnsureOllamaRunningAsync(cancellationToken);
            }

            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(30) };
            using var req = new HttpRequestMessage(HttpMethod.Delete, $"{OllamaUrl}/api/delete")
            {
                Content = JsonContent.Create(new { name = trimmed })
            };
            using var resp = await http.SendAsync(req, cancellationToken);
            if (resp.IsSuccessStatusCode)
            {
                deleted = true;
            }
            else
            {
                deleteError = $"HTTP {(int)resp.StatusCode}";
            }
        }
        catch (Exception ex)
        {
            deleteError = ex.Message;
            _logger.LogWarning(ex, "Ollama HTTP delete failed for {Model}, falling back to CLI.", trimmed);
        }

        if (!deleted)
        {
            var ollamaExe = FindOllamaExecutable();
            if (!string.IsNullOrWhiteSpace(ollamaExe))
            {
                try
                {
                    var psi = new ProcessStartInfo
                    {
                        FileName = ollamaExe,
                        Arguments = $"rm \"{trimmed}\"",
                        UseShellExecute = false,
                        RedirectStandardOutput = true,
                        RedirectStandardError = true,
                        CreateNoWindow = true
                    };
                    using var proc = Process.Start(psi);
                    if (proc != null)
                    {
                        await proc.WaitForExitAsync(cancellationToken);
                        if (proc.ExitCode == 0)
                        {
                            deleted = true;
                            deleteError = null;
                        }
                        else
                        {
                            var stderr = await proc.StandardError.ReadToEndAsync(cancellationToken);
                            deleteError = string.IsNullOrWhiteSpace(stderr) ? $"exit {proc.ExitCode}" : stderr.Trim();
                        }
                    }
                }
                catch (Exception ex)
                {
                    deleteError = ex.Message;
                }
            }
        }

        if (!deleted && !string.IsNullOrWhiteSpace(deleteError))
        {
            lock (_sync)
            {
                _lastError = $"Не вдалося видалити модель {trimmed}: {deleteError}";
            }
        }

        var updatedStatus = await GetStatusAsync(cancellationToken, autoStartOllama: false);
        if (deleted && wasActive)
        {
            var remaining = (updatedStatus.InstalledModels ?? Array.Empty<string>())
                .Where(m => !string.Equals(m, trimmed, StringComparison.OrdinalIgnoreCase))
                .ToList();
            var fallback = SupportedCatalogModels
                .FirstOrDefault(cat => remaining.Any(r => string.Equals(r, cat, StringComparison.OrdinalIgnoreCase)))
                ?? remaining.FirstOrDefault();

            if (!string.IsNullOrWhiteSpace(fallback))
            {
                _aiMode.SetOllamaModel(fallback);
                return await StartPreloadAsync(cancellationToken);
            }
        }

        return await GetStatusAsync(cancellationToken, autoStartOllama: false);
    }

    public async Task UnloadModelAsync(CancellationToken cancellationToken = default)
    {
        await UnloadModelAsync(null, cancellationToken);
    }

    public async Task UnloadModelAsync(string? specificModel, CancellationToken cancellationToken = default)
    {
        if (!IsLocalModelRequired)
        {
            return;
        }
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(3) };
            var modelsToUnload = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (!string.IsNullOrWhiteSpace(specificModel))
            {
                modelsToUnload.Add(specificModel.Trim());
            }
            else
            {
                modelsToUnload.Add(ModelName);
                try
                {
                    using var psResp = await http.GetAsync($"{OllamaUrl}/api/ps", cancellationToken);
                    if (psResp.IsSuccessStatusCode)
                    {
                        var psJson = await psResp.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
                        if (psJson.TryGetProperty("models", out var modelsArr) && modelsArr.ValueKind == JsonValueKind.Array)
                        {
                            foreach (var item in modelsArr.EnumerateArray())
                            {
                                var name = item.TryGetProperty("name", out var n) ? n.GetString()?.Trim() : null;
                                var modelField = item.TryGetProperty("model", out var m) ? m.GetString()?.Trim() : null;
                                if (!string.IsNullOrWhiteSpace(name)) modelsToUnload.Add(name);
                                else if (!string.IsNullOrWhiteSpace(modelField)) modelsToUnload.Add(modelField);
                            }
                        }
                    }
                }
                catch
                {
                    // Ignore ps failure and still try ModelName.
                }
            }

            foreach (var m in modelsToUnload)
            {
                try
                {
                    var payload = new
                    {
                        model = m,
                        prompt = "",
                        keep_alive = 0,
                        stream = false
                    };
                    using var _ = await http.PostAsJsonAsync($"{OllamaUrl}/api/generate", payload, cancellationToken);
                }
                catch
                {
                    // Best-effort per-model unload.
                }
            }
        }
        catch
        {
            // Best-effort unload on shutdown.
        }
    }

    public async Task UnloadOtherModelsAsync(string keepModel, CancellationToken cancellationToken = default)
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(3) };
            using var psResp = await http.GetAsync($"{OllamaUrl}/api/ps", cancellationToken);
            if (!psResp.IsSuccessStatusCode) return;

            var psJson = await psResp.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
            if (!psJson.TryGetProperty("models", out var modelsArr) || modelsArr.ValueKind != JsonValueKind.Array)
            {
                return;
            }

            foreach (var item in modelsArr.EnumerateArray())
            {
                var name = item.TryGetProperty("name", out var n) ? n.GetString()?.Trim() : null;
                var modelField = item.TryGetProperty("model", out var m) ? m.GetString()?.Trim() : null;
                var loadedName = !string.IsNullOrWhiteSpace(name) ? name : modelField;
                if (string.IsNullOrWhiteSpace(loadedName)
                    || string.Equals(loadedName, keepModel, StringComparison.OrdinalIgnoreCase))
                {
                    continue;
                }

                try
                {
                    var payload = new { model = loadedName, prompt = "", keep_alive = 0, stream = false };
                    using var _ = await http.PostAsJsonAsync($"{OllamaUrl}/api/generate", payload, cancellationToken);
                    _logger.LogInformation("Evicted non-active Ollama model {Model} from VRAM before loading {Keep}.", loadedName, keepModel);
                }
                catch
                {
                    // Best-effort eviction.
                }
            }
        }
        catch
        {
            // Ignore /api/ps failure.
        }
    }

    public Task EnsureSttAutoReadyAsync()
    {
        if (!IsLocalModelRequired || _sttService.IsInitialized)
        {
            return Task.CompletedTask;
        }
        if (Interlocked.CompareExchange(ref _sttWorkflowRunning, 1, 0) != 0)
        {
            return Task.CompletedTask;
        }

        return Task.Run(async () =>
        {
            try
            {
                lock (_sync)
                {
                    _sttError = string.Empty;
                }

                if (!_sttService.IsModelAvailable)
                {
                    lock (_sync)
                    {
                        _sttDownloading = true;
                        _sttDownloadProgress = 0;
                    }
                    await DownloadParakeetSttAsync(trackStandaloneProgress: true);
                    lock (_sync)
                    {
                        _sttDownloading = false;
                        _sttDownloadProgress = 100;
                    }
                }

                if (_sttService.IsModelAvailable && !_sttService.IsInitialized)
                {
                    lock (_sync)
                    {
                        _sttInitializing = true;
                    }
                    var ok = await _sttService.EnsureReadyAsync(forceReload: false, CancellationToken.None);
                    if (!ok)
                    {
                        lock (_sync)
                        {
                            _sttError = "Failed to initialize Parakeet STT recognizer.";
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                _logger.LogWarning(ex, "Automatic Parakeet STT preparation failed.");
                lock (_sync)
                {
                    _sttError = ex.Message;
                }
            }
            finally
            {
                lock (_sync)
                {
                    _sttDownloading = false;
                    _sttInitializing = false;
                }
                Interlocked.Exchange(ref _sttWorkflowRunning, 0);
            }
        });
    }

    private async Task<bool> IsModelLoadedInContextAsync(string modelName, CancellationToken cancellationToken)
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(1.5) };
            using var resp = await http.GetAsync($"{OllamaUrl}/api/ps", cancellationToken);
            if (!resp.IsSuccessStatusCode)
            {
                return false;
            }
            var json = await resp.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
            if (json.TryGetProperty("models", out var modelsArr) && modelsArr.ValueKind == JsonValueKind.Array)
            {
                foreach (var item in modelsArr.EnumerateArray())
                {
                    var name = item.TryGetProperty("name", out var n) ? n.GetString() : null;
                    var modelField = item.TryGetProperty("model", out var m) ? m.GetString() : null;
                    if (string.Equals(name, modelName, StringComparison.OrdinalIgnoreCase)
                        || string.Equals(modelField, modelName, StringComparison.OrdinalIgnoreCase))
                    {
                        return true;
                    }
                }
            }
        }
        catch
        {
            return false;
        }
        return false;
    }

    public async Task<bool> RestartOllamaAsync(CancellationToken cancellationToken = default)
    {
        if (OperatingSystem.IsWindows())
        {
            foreach (var procName in new[] { "ollama" })
            {
                foreach (var p in Process.GetProcessesByName(procName))
                {
                    try { p.Kill(entireProcessTree: true); } catch { }
                    p.Dispose();
                }
            }
            await Task.Delay(350, cancellationToken);
        }

        return await EnsureOllamaRunningAsync(cancellationToken);
    }

    public async Task<bool> EnsureReadyForInterviewAsync(CancellationToken cancellationToken = default)
    {
        if (!IsLocalModelRequired)
        {
            return true;
        }
        if (!_sttService.IsModelAvailable || !_sttService.IsInitialized)
        {
            _ = EnsureSttAutoReadyAsync();
            return false;
        }
        var status = await GetStatusAsync(cancellationToken);
        if (!status.Required)
        {
            return true;
        }
        if (!status.ModelDownloaded)
        {
            return false;
        }
        if (!status.OllamaRunning && status.OllamaInstalled)
        {
            await EnsureOllamaRunningAsync(cancellationToken);
        }
        return true;
    }

    public Task<LocalModelStatusDto> StartDownloadAsync(CancellationToken cancellationToken = default, string? targetModel = null)
    {
        var modelToPull = string.IsNullOrWhiteSpace(targetModel) ? ModelName : targetModel.Trim();
        lock (_sync)
        {
            if (_isDownloading)
            {
                return GetStatusAsync(cancellationToken);
            }
            _isDownloading = true;
            _downloadingModel = modelToPull;
            _downloadProgress = 0;
            _lastError = string.Empty;
            _statusText = $"Preparing download for {modelToPull}...";
        }

        _ = Task.Run(() => RunDownloadWorkflowAsync(modelToPull));
        return GetStatusAsync(cancellationToken);
    }

    private async Task RunDownloadWorkflowAsync(string modelToPull)
    {
        var succeeded = false;
        try
        {
            var ollamaExe = FindOllamaExecutable();
            if (string.IsNullOrEmpty(ollamaExe))
            {
                UpdateProgress(2, "Downloading Ollama installer...");
                await InstallOllamaWindowsAsync();
                ollamaExe = FindOllamaExecutable();
                if (string.IsNullOrEmpty(ollamaExe))
                {
                    throw new InvalidOperationException("Ollama was installed, but ollama.exe was not found.");
                }
            }

            if (!await EnsureOllamaRunningAsync(CancellationToken.None))
            {
                throw new InvalidOperationException($"Ollama server did not respond on {OllamaUrl}.");
            }

            var pulled = await PullModelAsync(modelToPull);
            if (pulled == PullOutcome.RequiresOllamaUpdate)
            {
                UpdateProgress(3, "Updating Ollama to the latest version...");
                await InstallOllamaWindowsAsync();
                if (!await EnsureOllamaRunningAsync(CancellationToken.None))
                {
                    throw new InvalidOperationException($"Updated Ollama server did not respond on {OllamaUrl}.");
                }
                var retried = await PullModelAsync(modelToPull);
                if (retried == PullOutcome.RequiresOllamaUpdate)
                {
                    throw new InvalidOperationException("Ollama still requires a newer version to pull this model.");
                }
            }

            if (!_sttService.IsModelAvailable)
            {
                await DownloadParakeetSttAsync();
            }

            var previousModel = ModelName;
            if (!string.Equals(previousModel, modelToPull, StringComparison.OrdinalIgnoreCase))
            {
                await UnloadModelAsync(previousModel, CancellationToken.None);
            }
            _aiMode.SetOllamaModel(modelToPull);
            UpdateProgress(100, "Ready");
            succeeded = true;
        }
        catch (Exception ex)
        {
            _logger.LogError(ex, "Failed to download local AI model {Model}", modelToPull);
            lock (_sync)
            {
                _lastError = ex.Message;
                _statusText = "Download failed";
            }
        }
        finally
        {
            lock (_sync)
            {
                _isDownloading = false;
                _downloadingModel = string.Empty;
            }
        }

        if (succeeded)
        {
            try
            {
                await StartPreloadAsync(CancellationToken.None);
            }
            catch
            {
                // Preload errors are captured inside StartPreloadAsync.
            }
        }
    }

    private enum PullOutcome
    {
        Succeeded,
        RequiresOllamaUpdate
    }

    private async Task<PullOutcome> PullModelAsync(string modelToPull)
    {
        UpdateProgress(5, $"Downloading {modelToPull}...");
        using var http = new HttpClient { Timeout = TimeSpan.FromMinutes(60) };
        var payload = new StringContent(
            JsonSerializer.Serialize(new { name = modelToPull, stream = true }),
            Encoding.UTF8,
            "application/json");

        using var req = new HttpRequestMessage(HttpMethod.Post, $"{OllamaUrl}/api/pull") { Content = payload };
        using var resp = await http.SendAsync(req, HttpCompletionOption.ResponseHeadersRead);
        if ((int)resp.StatusCode == 412)
        {
            return PullOutcome.RequiresOllamaUpdate;
        }
        resp.EnsureSuccessStatusCode();

        await using var stream = await resp.Content.ReadAsStreamAsync();
        using var reader = new StreamReader(stream);

        var layerTotals = new Dictionary<string, (long Total, long Completed)>(StringComparer.Ordinal);
        var maxPullPct = 5;

        while (await reader.ReadLineAsync() is { } line)
        {
            if (string.IsNullOrWhiteSpace(line))
            {
                continue;
            }

            try
            {
                using var doc = JsonDocument.Parse(line);
                var root = doc.RootElement;
                if (root.TryGetProperty("error", out var errProp))
                {
                    var errText = errProp.GetString() ?? "Ollama pull failed.";
                    if (errText.Contains("412", StringComparison.OrdinalIgnoreCase)
                        || errText.Contains("newer version of Ollama", StringComparison.OrdinalIgnoreCase))
                    {
                        return PullOutcome.RequiresOllamaUpdate;
                    }
                    throw new InvalidOperationException(errText);
                }

                var status = root.TryGetProperty("status", out var sProp) ? sProp.GetString() ?? string.Empty : string.Empty;
                if (root.TryGetProperty("total", out var tProp) && root.TryGetProperty("completed", out var cProp))
                {
                    var total = tProp.GetInt64();
                    var completed = cProp.GetInt64();
                    if (total > 0)
                    {
                        var digestKey = root.TryGetProperty("digest", out var dProp)
                            ? dProp.GetString() ?? $"layer-{total}"
                            : $"layer-{total}";
                        layerTotals[digestKey] = (total, Math.Clamp(completed, 0, total));

                        long sumTotal = 0;
                        long sumCompleted = 0;
                        foreach (var entry in layerTotals.Values)
                        {
                            sumTotal += entry.Total;
                            sumCompleted += entry.Completed;
                        }

                        var rawPct = sumTotal > 0 ? (int)Math.Round(sumCompleted * 100.0 / sumTotal) : 5;
                        maxPullPct = Math.Max(maxPullPct, Math.Clamp(rawPct, 5, 99));
                        UpdateProgress(maxPullPct, $"Downloading {modelToPull} ({maxPullPct}%)...");
                        continue;
                    }
                }

                if (!string.IsNullOrWhiteSpace(status))
                {
                    UpdateProgress(maxPullPct, status);
                }
            }
            catch (JsonException)
            {
                // Ignore partial non-JSON lines from stream
            }
        }

        return PullOutcome.Succeeded;
    }

    private async Task DownloadParakeetSttAsync(bool trackStandaloneProgress = false)
    {
        var targetDir = ParakeetSpeechToTextService.DefaultInstallDirectory;
        Directory.CreateDirectory(targetDir);
        var files = new[] { "encoder.int8.onnx", "decoder.int8.onnx", "joiner.int8.onnx", "tokens.txt" };
        // Approximate weights (encoder ~652 MB, decoder ~12 MB, joiner ~2 MB, tokens <1 MB)
        var weights = new[] { 95.0, 3.0, 1.5, 0.5 };
        const string baseUrl = "https://huggingface.co/csukuangfj/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/resolve/main";

        using var http = new HttpClient { Timeout = TimeSpan.FromMinutes(30) };
        double completedWeight = 0.0;

        for (int i = 0; i < files.Length; i++)
        {
            var fileName = files[i];
            var dest = Path.Combine(targetDir, fileName);
            if (File.Exists(dest) && new FileInfo(dest).Length > 0)
            {
                completedWeight += weights[i];
                if (trackStandaloneProgress)
                {
                    lock (_sync) { _sttDownloadProgress = Math.Clamp((int)Math.Round(completedWeight), 0, 99); }
                }
                continue;
            }

            if (!trackStandaloneProgress)
            {
                UpdateProgress(90 + i * 2, $"Downloading speech model ({fileName})...");
            }

            var tmpDest = dest + ".part";
            using var resp = await http.GetAsync($"{baseUrl}/{fileName}", HttpCompletionOption.ResponseHeadersRead);
            resp.EnsureSuccessStatusCode();
            var totalBytes = resp.Content.Headers.ContentLength ?? -1L;

            await using (var src = await resp.Content.ReadAsStreamAsync())
            await using (var dst = File.Create(tmpDest))
            {
                var buffer = new byte[81920];
                long readTotal = 0;
                int n;
                while ((n = await src.ReadAsync(buffer)) > 0)
                {
                    await dst.WriteAsync(buffer.AsMemory(0, n));
                    readTotal += n;
                    if (trackStandaloneProgress && totalBytes > 0)
                    {
                        var fileFrac = Math.Clamp((double)readTotal / totalBytes, 0.0, 1.0);
                        var pct = Math.Clamp((int)Math.Round(completedWeight + fileFrac * weights[i]), 1, 99);
                        lock (_sync) { _sttDownloadProgress = pct; }
                    }
                }
            }

            File.Move(tmpDest, dest, overwrite: true);
            completedWeight += weights[i];
            if (trackStandaloneProgress)
            {
                lock (_sync) { _sttDownloadProgress = Math.Clamp((int)Math.Round(completedWeight), 1, 100); }
            }
        }
    }

    private async Task InstallOllamaWindowsAsync()
    {
        if (!OperatingSystem.IsWindows())
        {
            throw new PlatformNotSupportedException("Automatic Ollama installation is only supported on Windows.");
        }

        // Stop any older Ollama desktop/server processes so setup can replace binaries cleanly.
        foreach (var procName in new[] { "ollama app", "ollama" })
        {
            foreach (var p in Process.GetProcessesByName(procName))
            {
                try { p.Kill(entireProcessTree: true); } catch { }
                p.Dispose();
            }
        }
        await Task.Delay(800);

        var installerPath = Path.Combine(Path.GetTempPath(), "OllamaSetup.exe");
        using (var http = new HttpClient { Timeout = TimeSpan.FromMinutes(15) })
        {
            using var resp = await http.GetAsync("https://ollama.com/download/OllamaSetup.exe", HttpCompletionOption.ResponseHeadersRead);
            resp.EnsureSuccessStatusCode();
            var totalBytes = resp.Content.Headers.ContentLength ?? -1L;
            await using var src = await resp.Content.ReadAsStreamAsync();
            await using var dst = File.Create(installerPath);

            var buffer = new byte[81920];
            long downloadedBytes = 0;
            int read;
            while ((read = await src.ReadAsync(buffer)) > 0)
            {
                await dst.WriteAsync(buffer.AsMemory(0, read));
                downloadedBytes += read;
                if (totalBytes > 0)
                {
                    var pct = Math.Clamp((int)Math.Round(downloadedBytes * 100.0 / totalBytes), 3, 98);
                    UpdateProgress(pct, $"Downloading Ollama update ({pct}%)...");
                }
                else
                {
                    UpdateProgress(25, $"Downloading Ollama update ({downloadedBytes / (1024 * 1024)} MB)...");
                }
            }
        }

        UpdateProgress(4, "Installing latest Ollama...");
        using var proc = Process.Start(new ProcessStartInfo
        {
            FileName = installerPath,
            Arguments = "/VERYSILENT /NORESTART",
            UseShellExecute = true,
            WindowStyle = ProcessWindowStyle.Hidden
        });

        if (proc != null)
        {
            await proc.WaitForExitAsync();
            if (proc.ExitCode != 0)
            {
                throw new InvalidOperationException($"OllamaSetup.exe exited with code {proc.ExitCode}.");
            }
        }

        try { File.Delete(installerPath); } catch { }
    }

    private async Task<bool> EnsureOllamaRunningAsync(CancellationToken cancellationToken)
    {
        if (await PingOllamaAsync(cancellationToken))
        {
            return true;
        }

        var exe = FindOllamaExecutable();
        if (string.IsNullOrEmpty(exe))
        {
            return false;
        }

        try
        {
            var servePsi = new ProcessStartInfo
            {
                FileName = exe,
                Arguments = "serve",
                UseShellExecute = false,
                CreateNoWindow = true,
                WindowStyle = ProcessWindowStyle.Hidden
            };
            servePsi.Environment["OLLAMA_FLASH_ATTENTION"] = "1";
            servePsi.Environment["OLLAMA_KV_CACHE_TYPE"] = "q8_0";
            servePsi.Environment["OLLAMA_KEEP_ALIVE"] = "30m";
            Process.Start(servePsi);
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Could not start ollama serve process.");
            return false;
        }

        for (int i = 0; i < 20; i++)
        {
            await Task.Delay(500, cancellationToken);
            if (await PingOllamaAsync(cancellationToken))
            {
                return true;
            }
        }

        return false;
    }

    private async Task<bool> PingOllamaAsync(CancellationToken cancellationToken)
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(1.5) };
            using var resp = await http.GetAsync($"{OllamaUrl}/api/tags", cancellationToken);
            return resp.IsSuccessStatusCode;
        }
        catch
        {
            return false;
        }
    }

    private void UpdateProgress(int progress, string statusText)
    {
        lock (_sync)
        {
            _downloadProgress = progress;
            _statusText = statusText;
        }
    }

    private static string? FindOllamaExecutable()
    {
        var candidates = new List<string?>
        {
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Ollama", "ollama.exe"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "Ollama", "ollama.exe"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Ollama", "ollama.exe")
        };

        var pathEnv = Environment.GetEnvironmentVariable("PATH") ?? string.Empty;
        foreach (var dir in pathEnv.Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries))
        {
            candidates.Add(Path.Combine(dir.Trim(), "ollama.exe"));
        }

        return candidates.FirstOrDefault(p => !string.IsNullOrWhiteSpace(p) && File.Exists(p));
    }

    private static bool HasManifestOnDisk(string modelName)
    {
        var parts = modelName.Split(':', 2);
        var repo = parts[0];
        var tag = parts.Length > 1 ? parts[1] : "latest";
        var manifest = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
            ".ollama", "models", "manifests", "registry.ollama.ai", "library", repo, tag);
        return File.Exists(manifest);
    }
}
