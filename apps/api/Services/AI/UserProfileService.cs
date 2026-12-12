using System.Net.Http.Json;
using System.Text.Json;

namespace DevDialogue.Api.Services.AI;

public sealed record UserProfileDto(
    bool HasProfile,
    bool AdaptiveMode,
    string RawParagraph,
    string TargetRole,
    string Direction,
    string Level,
    List<string> KnownSkills,
    List<string> UnknownSkills,
    string ExperienceSummary,
    string EditedSummary,
    string UpdatedAtUtc
);

/// <summary>
/// Persists the candidate's AI-analyzed profile in %LocalAppData%\DevDialogue\data\user_profile.json
/// and provides adaptive interviewer background context when AdaptiveMode is enabled.
/// </summary>
public sealed class UserProfileService
{
    private readonly AiRuntimeModeState _aiMode;
    private readonly IConfiguration _config;
    private readonly ILogger<UserProfileService> _logger;
    private readonly object _sync = new();
    private readonly string _profilePath;
    private UserProfileDto _cached;

    public UserProfileService(
        AiRuntimeModeState aiMode,
        IConfiguration config,
        ILogger<UserProfileService> logger,
        string? profilePath = null)
    {
        _aiMode = aiMode;
        _config = config;
        _logger = logger;

        var dataDir = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "DevDialogue",
            "data");
        // Tests pass their own file so the real profile is never touched.
        _profilePath = profilePath ?? Path.Combine(dataDir, "user_profile.json");
        _cached = LoadFromDisk();
    }

    public UserProfileDto GetProfile()
    {
        lock (_sync)
        {
            _cached = LoadFromDisk();
            return _cached;
        }
    }

    public UserProfileDto SaveManualProfile(UserProfileDto input)
    {
        lock (_sync)
        {
            var current = LoadFromDisk();
            var direction = NormalizeDirection(input.Direction);
            var level = NormalizeLevel(input.Level);
            var targetRole = string.IsNullOrWhiteSpace(input.TargetRole)
                ? $"{ToTitleLevel(level)} {ToTitleDirection(direction)}"
                : input.TargetRole.Trim();
            var known = CleanSkillList(input.KnownSkills);
            var unknown = CleanSkillList(input.UnknownSkills);
            var exp = (input.ExperienceSummary ?? string.Empty).Trim();
            var edited = (input.EditedSummary ?? string.Empty).Trim();
            if (string.IsNullOrWhiteSpace(edited))
            {
                edited = BuildFallbackEditedSummary(targetRole, direction, level, known, unknown, exp);
            }

            var updated = new UserProfileDto(
                HasProfile: true,
                AdaptiveMode: current.AdaptiveMode,
                RawParagraph: string.IsNullOrWhiteSpace(input.RawParagraph) ? current.RawParagraph : input.RawParagraph.Trim(),
                TargetRole: targetRole,
                Direction: direction,
                Level: level,
                KnownSkills: known,
                UnknownSkills: unknown,
                ExperienceSummary: exp,
                EditedSummary: edited,
                UpdatedAtUtc: DateTime.UtcNow.ToString("O")
            );
            SaveToDisk(updated);
            _cached = updated;
            return updated;
        }
    }

    public UserProfileDto SetAdaptiveMode(bool enabled)
    {
        lock (_sync)
        {
            var current = LoadFromDisk();
            var effective = enabled && current.HasProfile;
            var updated = current with
            {
                AdaptiveMode = effective,
                UpdatedAtUtc = DateTime.UtcNow.ToString("O")
            };
            SaveToDisk(updated);
            _cached = updated;
            return updated;
        }
    }

    public async Task<UserProfileDto> AnalyzeAndSaveAsync(
        string paragraph,
        string language,
        CancellationToken cancellationToken = default)
    {
        var raw = (paragraph ?? string.Empty).Trim();
        var isUk = !string.Equals(language?.Trim(), "en", StringComparison.OrdinalIgnoreCase);

        var ollamaUrl = (_aiMode.OllamaUrl
                         ?? _config["AI:OllamaUrl"]
                         ?? "http://127.0.0.1:11434").TrimEnd('/');
        var model = _aiMode.OllamaModel;

        var systemPrompt = isUk
            ? "Ти — технічний кар'єрний аналітик. Проаналізуй короткий абзац кандидата про себе та поверни структуровану версію профілю.\n" +
              "Обов'язково визнач:\n" +
              "- targetRole: цільова посада (наприклад \"Junior Frontend Developer\")\n" +
              "- direction: строго одне з [\"frontend\", \"backend\", \"devops\", \"qa\", \"pm\"]\n" +
              "- level: строго одне з [\"junior\", \"middle\", \"senior\"]\n" +
              "- knownSkills: масив рядків — фреймворки, мови та інструменти, які кандидат знає або з якими працював\n" +
              "- unknownSkills: масив рядків — бібліотеки, фреймворки чи технології, про які кандидат зазначив, що НЕ знає / ще не вивчав\n" +
              "- experienceSummary: 1-2 речення про реальний досвід кандидата\n" +
              "- editedSummary: охайна, відредагована для відображення в профілі версія опису (2-4 речення українською)\n" +
              "Поверни ТІЛЬКИ валідний JSON із цими полями."
            : "You are a technical career analyst. Analyze the candidate's short paragraph about themselves and return a structured profile.\n" +
              "Required JSON fields:\n" +
              "- targetRole: target job title (e.g. \"Junior Frontend Developer\")\n" +
              "- direction: strictly one of [\"frontend\", \"backend\", \"devops\", \"qa\", \"pm\"]\n" +
              "- level: strictly one of [\"junior\", \"middle\", \"senior\"]\n" +
              "- knownSkills: string array of frameworks, languages, and tools the candidate knows\n" +
              "- unknownSkills: string array of libraries/frameworks/tools the candidate explicitly does NOT know or hasn't used yet\n" +
              "- experienceSummary: 1-2 crisp sentences about their practical experience\n" +
              "- editedSummary: polished profile bio (2-4 sentences in English)\n" +
              "Return ONLY valid JSON with these fields.";

        var payload = new
        {
            model,
            messages = new object[]
            {
                new { role = "system", content = systemPrompt },
                new { role = "user", content = raw }
            },
            format = "json",
            think = false,
            stream = false,
            keep_alive = "30m",
            options = new
            {
                temperature = 0.2,
                num_predict = 450,
                num_ctx = 4096
            }
        };

        using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(60) };
        using var resp = await http.PostAsJsonAsync($"{ollamaUrl}/api/chat", payload, cancellationToken);
        resp.EnsureSuccessStatusCode();

        var body = await resp.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
        var rawText = string.Empty;
        if (body.TryGetProperty("message", out var msgProp)
            && msgProp.TryGetProperty("content", out var contentProp)
            && contentProp.ValueKind == JsonValueKind.String)
        {
            rawText = contentProp.GetString()?.Trim() ?? string.Empty;
        }
        else if (body.TryGetProperty("response", out var respProp)
                 && respProp.ValueKind == JsonValueKind.String)
        {
            rawText = respProp.GetString()?.Trim() ?? string.Empty;
        }

        var parsed = ExtractJsonObject(rawText);
        if (!parsed.HasValue)
        {
            throw new InvalidOperationException(isUk
                ? "Модель повернула некоректний формат профілю."
                : "Model returned an invalid profile JSON response.");
        }

        var root = parsed.Value;
        var direction = NormalizeDirection(GetString(root, "direction") ?? GuessDirectionFromText(raw));
        var level = NormalizeLevel(GetString(root, "level") ?? GuessLevelFromText(raw));
        var targetRole = GetString(root, "targetRole");
        if (string.IsNullOrWhiteSpace(targetRole))
        {
            targetRole = $"{ToTitleLevel(level)} {ToTitleDirection(direction)}";
        }
        var known = CleanSkillList(GetStringList(root, "knownSkills"));
        var unknown = CleanSkillList(GetStringList(root, "unknownSkills"));
        var experienceSummary = GetString(root, "experienceSummary") ?? raw;
        var editedSummary = GetString(root, "editedSummary");
        if (string.IsNullOrWhiteSpace(editedSummary))
        {
            editedSummary = BuildFallbackEditedSummary(targetRole, direction, level, known, unknown, experienceSummary);
        }

        lock (_sync)
        {
            var current = LoadFromDisk();
            var dto = new UserProfileDto(
                HasProfile: true,
                AdaptiveMode: current.AdaptiveMode,
                RawParagraph: raw,
                TargetRole: targetRole.Trim(),
                Direction: direction,
                Level: level,
                KnownSkills: known,
                UnknownSkills: unknown,
                ExperienceSummary: experienceSummary.Trim(),
                EditedSummary: editedSummary.Trim(),
                UpdatedAtUtc: DateTime.UtcNow.ToString("O")
            );
            SaveToDisk(dto);
            _cached = dto;
            return dto;
        }
    }

    public string BuildInterviewBackgroundPrompt(bool isUk)
    {
        var profile = GetProfile();
        if (!profile.AdaptiveMode || !profile.HasProfile)
        {
            return string.Empty;
        }

        var known = profile.KnownSkills.Count > 0 ? string.Join(", ", profile.KnownSkills) : (isUk ? "не вказано" : "not specified");
        var unknown = profile.UnknownSkills.Count > 0 ? string.Join(", ", profile.UnknownSkills) : (isUk ? "не вказано" : "none specified");

        if (isUk)
        {
            return "\nКонтекст кандидата (Адаптивний режим):\n" +
                   $"- Цільова роль: {profile.TargetRole} ({profile.Direction}, {profile.Level})\n" +
                   $"- Відомий стек: {known}\n" +
                   $"- Незнайомі технології/бібліотеки (кандидат вказав, що ще не знає): {unknown}\n" +
                   $"- Досвід: {profile.ExperienceSummary}\n" +
                   "Правило адаптивної оцінки: якщо запитання стосується конкретної бібліотеки чи фреймворку, яких кандидат не знає (вказано вище або поза його відомим стеком), оцінюй передусім розуміння базових інженерних принципів, алгоритмів та логіки, а не штрафуй жорстко за незнання вузького синтаксису незнайомої бібліотеки; обов'язково коректно врахуй це у реакції та підсумку.";
        }

        return "\nCandidate Background (Adaptive Mode):\n" +
               $"- Target role: {profile.TargetRole} ({profile.Direction}, {profile.Level})\n" +
               $"- Known stack: {known}\n" +
               $"- Unfamiliar frameworks/libraries (explicitly not known yet): {unknown}\n" +
               $"- Experience: {profile.ExperienceSummary}\n" +
               "Adaptive scoring rule: when a question involves a specific library or framework outside the candidate's known stack (or marked unfamiliar above), evaluate primarily their core engineering reasoning and foundational understanding rather than harshly penalizing unfamiliar API syntax, and acknowledge that context fairly in feedback.";
    }

    private UserProfileDto LoadFromDisk()
    {
        try
        {
            if (File.Exists(_profilePath))
            {
                var json = File.ReadAllText(_profilePath);
                var dto = JsonSerializer.Deserialize<UserProfileDto>(json, new JsonSerializerOptions
                {
                    PropertyNameCaseInsensitive = true
                });
                if (dto != null)
                {
                    return dto with
                    {
                        KnownSkills = dto.KnownSkills ?? new List<string>(),
                        UnknownSkills = dto.UnknownSkills ?? new List<string>(),
                        Direction = NormalizeDirection(dto.Direction),
                        Level = NormalizeLevel(dto.Level),
                        AdaptiveMode = dto.AdaptiveMode && dto.HasProfile
                    };
                }
            }
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Failed to read adaptive user profile from {Path}", _profilePath);
        }

        return new UserProfileDto(
            HasProfile: false,
            AdaptiveMode: false,
            RawParagraph: string.Empty,
            TargetRole: string.Empty,
            Direction: "frontend",
            Level: "junior",
            KnownSkills: new List<string>(),
            UnknownSkills: new List<string>(),
            ExperienceSummary: string.Empty,
            EditedSummary: string.Empty,
            UpdatedAtUtc: string.Empty
        );
    }

    private void SaveToDisk(UserProfileDto dto)
    {
        var dir = Path.GetDirectoryName(_profilePath);
        if (!string.IsNullOrEmpty(dir))
        {
            Directory.CreateDirectory(dir);
        }
        var json = JsonSerializer.Serialize(dto, new JsonSerializerOptions
        {
            WriteIndented = true,
            PropertyNamingPolicy = JsonNamingPolicy.CamelCase
        });
        File.WriteAllText(_profilePath, json);
    }

    private static JsonElement? ExtractJsonObject(string text)
    {
        if (string.IsNullOrWhiteSpace(text)) return null;
        var start = text.IndexOf('{');
        var end = text.LastIndexOf('}');
        if (start < 0 || end <= start) return null;
        try
        {
            using var doc = JsonDocument.Parse(text.Substring(start, end - start + 1));
            return doc.RootElement.Clone();
        }
        catch
        {
            return null;
        }
    }

    private static string? GetString(JsonElement root, string prop)
    {
        if (root.TryGetProperty(prop, out var el) && el.ValueKind == JsonValueKind.String)
        {
            return el.GetString()?.Trim();
        }
        return null;
    }

    private static List<string> GetStringList(JsonElement root, string prop)
    {
        var list = new List<string>();
        if (!root.TryGetProperty(prop, out var el)) return list;
        if (el.ValueKind == JsonValueKind.Array)
        {
            foreach (var item in el.EnumerateArray())
            {
                if (item.ValueKind == JsonValueKind.String)
                {
                    var s = item.GetString()?.Trim();
                    if (!string.IsNullOrWhiteSpace(s)) list.Add(s);
                }
            }
        }
        else if (el.ValueKind == JsonValueKind.String)
        {
            var raw = el.GetString() ?? string.Empty;
            foreach (var part in raw.Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
            {
                list.Add(part);
            }
        }
        return list;
    }

    private static List<string> CleanSkillList(IEnumerable<string>? items)
    {
        var list = new List<string>();
        if (items == null) return list;
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var raw in items)
        {
            var trimmed = (raw ?? string.Empty).Trim();
            if (!string.IsNullOrWhiteSpace(trimmed) && seen.Add(trimmed))
            {
                list.Add(trimmed);
            }
        }
        return list;
    }

    private static string NormalizeDirection(string? raw)
    {
        var low = (raw ?? string.Empty).Trim().ToLowerInvariant();
        if (low.Contains("back")) return "backend";
        if (low.Contains("devops") || low.Contains("sre") || low.Contains("cloud")) return "devops";
        if (low.Contains("qa") || low.Contains("test")) return "qa";
        if (low.Contains("pm") || low.Contains("product") || low.Contains("project")) return "pm";
        return "frontend";
    }

    private static string NormalizeLevel(string? raw)
    {
        var low = (raw ?? string.Empty).Trim().ToLowerInvariant();
        if (low.Contains("senior") || low.Contains("lead")) return "senior";
        if (low.Contains("mid")) return "middle";
        return "junior";
    }

    private static string GuessDirectionFromText(string raw)
    {
        var low = raw.ToLowerInvariant();
        if (low.Contains("c#") || low.Contains(".net") || low.Contains("backend") || low.Contains("django") || low.Contains("spring") || low.Contains("postgres"))
            return "backend";
        if (low.Contains("docker") || low.Contains("kubernetes") || low.Contains("terraform") || low.Contains("devops") || low.Contains("ci/cd"))
            return "devops";
        if (low.Contains("qa") || low.Contains("тест") || low.Contains("playwright") || low.Contains("selenium") || low.Contains("cypress"))
            return "qa";
        if (low.Contains("scrum") || low.Contains("kanban") || low.Contains("project manager") || low.Contains("product manager"))
            return "pm";
        return "frontend";
    }

    private static string GuessLevelFromText(string raw)
    {
        var low = raw.ToLowerInvariant();
        if (low.Contains("senior")) return "senior";
        if (low.Contains("middle")) return "middle";
        return "junior";
    }

    private static string ToTitleDirection(string dir) => dir switch
    {
        "backend" => "Backend Developer",
        "devops" => "DevOps Engineer",
        "qa" => "QA Engineer",
        "pm" => "Project Manager",
        _ => "Frontend Developer"
    };

    private static string ToTitleLevel(string lvl) => lvl switch
    {
        "senior" => "Senior",
        "middle" => "Middle",
        _ => "Junior"
    };

    private static string BuildFallbackEditedSummary(
        string targetRole,
        string direction,
        string level,
        List<string> known,
        List<string> unknown,
        string exp)
    {
        var parts = new List<string> { $"{targetRole} ({ToTitleLevel(level)} · {direction.ToUpperInvariant()})." };
        if (known.Count > 0) parts.Add($"Стек: {string.Join(", ", known)}.");
        if (unknown.Count > 0) parts.Add($"Поза поточним досвідом: {string.Join(", ", unknown)}.");
        if (!string.IsNullOrWhiteSpace(exp)) parts.Add(exp);
        return string.Join(" ", parts);
    }
}
