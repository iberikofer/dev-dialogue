using System.Text.Json;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// Holds the active AI runtime configuration (Ollama, Cloud OpenAI-compatible API, or Mock)
/// and whether local model readiness checks are bypassed. Can be switched at runtime via /api/health/ai-mode.
/// </summary>
public sealed class AiRuntimeModeState
{
    private readonly object _sync = new();
    private readonly string _localConfigPath;

    private string _provider;
    private string _cloudBaseUrl;
    private string _cloudApiKey;
    private string _cloudModel;
    private string _ollamaUrl;
    private string _ollamaModel;
    private bool _bypassLocalModels;

    public AiRuntimeModeState(IConfiguration config)
    {
        var rawProvider = config["AI:Provider"]
                          ?? Environment.GetEnvironmentVariable("AI_PROVIDER")
                          ?? "Mock";
        _provider = NormalizeProvider(rawProvider);

        _cloudBaseUrl = (config["AI:BaseUrl"]
                         ?? Environment.GetEnvironmentVariable("AI_BASE_URL")
                         ?? "https://api.groq.com/openai/v1").Trim().TrimEnd('/');

        _cloudApiKey = (config["AI:ApiKey"]
                        ?? Environment.GetEnvironmentVariable("AI_API_KEY")
                        ?? string.Empty).Trim();

        _cloudModel = (config["AI:Model"]
                       ?? Environment.GetEnvironmentVariable("AI_MODEL")
                       ?? "openai/gpt-oss-120b").Trim();

        _ollamaUrl = (config["AI:OllamaUrl"]
                      ?? Environment.GetEnvironmentVariable("OLLAMA_URL")
                      ?? "http://127.0.0.1:11434").Trim().TrimEnd('/');

        _ollamaModel = (config["AI:OllamaModel"]
                        ?? Environment.GetEnvironmentVariable("OLLAMA_MODEL")
                        ?? "gemma4:e4b").Trim();

        var localDataDir = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "DevDialogue",
            "data");
        _localConfigPath = Path.Combine(localDataDir, "local_model_config.json");
        LoadPersistedOllamaModel();

        var bypassCfg = config["AI:BypassLocalModels"] ?? Environment.GetEnvironmentVariable("AI_BYPASS_LOCAL_MODELS");
        _bypassLocalModels = bool.TryParse(bypassCfg, out var parsed) && parsed;
    }

    public string Provider
    {
        get { lock (_sync) return _provider; }
    }

    public string CloudBaseUrl
    {
        get { lock (_sync) return _cloudBaseUrl; }
    }

    public string CloudApiKey
    {
        get { lock (_sync) return _cloudApiKey; }
    }

    public bool HasCloudApiKey
    {
        get { lock (_sync) return !string.IsNullOrWhiteSpace(_cloudApiKey); }
    }

    public string CloudModel
    {
        get { lock (_sync) return _cloudModel; }
    }

    public string OllamaUrl
    {
        get { lock (_sync) return _ollamaUrl; }
    }

    public string OllamaModel
    {
        get { lock (_sync) return _ollamaModel; }
    }

    public bool BypassLocalModels
    {
        get { lock (_sync) return _bypassLocalModels; }
    }

    public bool IsCloud
    {
        get { lock (_sync) return string.Equals(_provider, "Cloud", StringComparison.OrdinalIgnoreCase); }
    }

    public bool IsMock
    {
        get { lock (_sync) return string.Equals(_provider, "Mock", StringComparison.OrdinalIgnoreCase); }
    }

    public bool IsOllama
    {
        get { lock (_sync) return string.Equals(_provider, "Ollama", StringComparison.OrdinalIgnoreCase); }
    }

    public bool IsLocalModelRequired
    {
        get { lock (_sync) return string.Equals(_provider, "Ollama", StringComparison.OrdinalIgnoreCase) && !_bypassLocalModels; }
    }

    public string ActiveModel
    {
        get
        {
            lock (_sync)
            {
                return _provider switch
                {
                    "Cloud" => _cloudModel,
                    "Mock" => "mock-offline-v1",
                    _ => _ollamaModel
                };
            }
        }
    }

    public void SetOllamaModel(string model)
    {
        if (string.IsNullOrWhiteSpace(model)) return;
        var trimmed = model.Trim();
        lock (_sync)
        {
            _ollamaModel = trimmed;
            try
            {
                var dir = Path.GetDirectoryName(_localConfigPath);
                if (!string.IsNullOrEmpty(dir))
                {
                    Directory.CreateDirectory(dir);
                }
                var json = JsonSerializer.Serialize(
                    new { ollamaModel = trimmed },
                    new JsonSerializerOptions { WriteIndented = true });
                File.WriteAllText(_localConfigPath, json);
            }
            catch
            {
                // Best-effort persistence in local user app data.
            }
        }
    }

    private void LoadPersistedOllamaModel()
    {
        try
        {
            if (!File.Exists(_localConfigPath)) return;
            var raw = File.ReadAllText(_localConfigPath);
            using var doc = JsonDocument.Parse(raw);
            if (doc.RootElement.TryGetProperty("ollamaModel", out var prop)
                && prop.ValueKind == JsonValueKind.String)
            {
                var saved = prop.GetString()?.Trim();
                if (!string.IsNullOrWhiteSpace(saved))
                {
                    _ollamaModel = saved;
                }
            }
        }
        catch
        {
            // Ignore malformed or unreadable config and keep default.
        }
    }

    public void UpdateCloudModel(string model)
    {
        if (string.IsNullOrWhiteSpace(model)) return;
        lock (_sync)
        {
            _cloudModel = model.Trim();
        }
    }

    public void Update(string? provider = null, bool? bypassLocalModels = null)
    {
        lock (_sync)
        {
            if (!string.IsNullOrWhiteSpace(provider))
            {
                _provider = NormalizeProvider(provider);
            }
            if (bypassLocalModels.HasValue)
            {
                _bypassLocalModels = bypassLocalModels.Value;
            }
        }
    }

    private static string NormalizeProvider(string raw)
    {
        var trimmed = (raw ?? string.Empty).Trim();
        if (trimmed.Equals("Cloud", StringComparison.OrdinalIgnoreCase)) return "Cloud";
        if (trimmed.Equals("Ollama", StringComparison.OrdinalIgnoreCase)) return "Ollama";
        return "Mock";
    }
}

