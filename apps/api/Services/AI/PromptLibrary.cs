using System.Globalization;
using System.Reflection;
using System.Text.RegularExpressions;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// What the interviewer tells the model, kept in Prompts/*.md next to the API (see Prompts/README.md).
/// The files are read once, at start. The same files are built into the assembly: when a file is missing
/// or broken (a section is gone, empty or has a variable the code doesn't fill), its built-in copy is used
/// and the log says so.
/// </summary>
public sealed class PromptLibrary
{
    private const string ResourcePrefix = "Prompts.";
    private static readonly Regex Variable = new(@"\{([a-z_]+)\}", RegexOptions.Compiled);

    private readonly Dictionary<string, Dictionary<string, string>> _files;

    private PromptLibrary(Dictionary<string, Dictionary<string, string>> files) => _files = files;

    /// <summary>Reads Prompts/*.md from <paramref name="directory"/> (by default next to the API) and logs where they came from.</summary>
    public static PromptLibrary Load(ILogger logger, string? directory = null)
    {
        directory ??= Path.Combine(AppContext.BaseDirectory, "Prompts");
        var assembly = typeof(PromptLibrary).Assembly;
        var files = new Dictionary<string, Dictionary<string, string>>(StringComparer.Ordinal);
        var builtIn = new List<string>();

        foreach (var resource in assembly.GetManifestResourceNames()
                     .Where(n => n.StartsWith(ResourcePrefix, StringComparison.Ordinal) && n.EndsWith(".md", StringComparison.Ordinal))
                     .Order(StringComparer.Ordinal))
        {
            var fileName = resource[ResourcePrefix.Length..];
            var embedded = Parse(ReadResource(assembly, resource));
            var path = Path.Combine(directory, fileName);

            Dictionary<string, string>? fromDisk = null;
            string? problem;
            if (!File.Exists(path))
            {
                problem = "the file is missing";
            }
            else
            {
                try
                {
                    fromDisk = Parse(File.ReadAllText(path));
                    problem = FindProblem(fromDisk, embedded);
                }
                catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or FormatException)
                {
                    problem = ex.Message;
                }
            }

            if (problem == null)
            {
                files[Path.GetFileNameWithoutExtension(fileName)] = fromDisk!;
            }
            else
            {
                logger.LogWarning("Prompt file {Path}: {Problem}. Using the built-in text instead.", path, problem);
                files[Path.GetFileNameWithoutExtension(fileName)] = embedded;
                builtIn.Add(fileName);
            }
        }

        if (builtIn.Count == 0)
        {
            logger.LogInformation("Prompts: {Count} files loaded from {Directory}", files.Count, directory);
        }
        else if (builtIn.Count == files.Count)
        {
            logger.LogWarning("Prompts: no usable files in {Directory}, using the built-in text", directory);
        }
        else
        {
            logger.LogWarning("Prompts: {Count} files loaded from {Directory}, built-in text for {BuiltIn}",
                files.Count - builtIn.Count, directory, string.Join(", ", builtIn));
        }

        return new PromptLibrary(files);
    }

    /// <summary>Section <paramref name="section"/> of Prompts/<paramref name="file"/>.md with its {variables} filled in.</summary>
    public string Text(string file, string section, params (string Name, object? Value)[] values)
    {
        var template = _files[file][section];
        if (values.Length == 0)
        {
            return template;
        }

        var map = values.ToDictionary(v => v.Name, v => Convert.ToString(v.Value, CultureInfo.InvariantCulture) ?? string.Empty);
        return Variable.Replace(template, m => map.TryGetValue(m.Groups[1].Value, out var value) ? value : m.Value);
    }

    /// <summary>
    /// A file is a title and notes for people, then sections. A section starts with "## name" and runs to the next one;
    /// blank lines around it are dropped, every other line goes to the model as is.
    /// </summary>
    internal static Dictionary<string, string> Parse(string text)
    {
        var sections = new Dictionary<string, string>(StringComparer.Ordinal);
        string? name = null;
        var body = new List<string>();

        void Flush()
        {
            if (name == null)
            {
                return;
            }
            var start = body.FindIndex(l => !string.IsNullOrWhiteSpace(l));
            var end = body.FindLastIndex(l => !string.IsNullOrWhiteSpace(l));
            if (!sections.TryAdd(name, start < 0 ? string.Empty : string.Join("\n", body.GetRange(start, end - start + 1))))
            {
                throw new FormatException($"section '## {name}' appears twice");
            }
        }

        foreach (var line in text.Replace("\r\n", "\n").Split('\n'))
        {
            if (line.StartsWith("## ", StringComparison.Ordinal))
            {
                Flush();
                name = line[3..].Trim();
                body.Clear();
            }
            else if (name != null)
            {
                body.Add(line);
            }
        }
        Flush();
        return sections;
    }

    /// <summary>Why a file from disk can't be used instead of the built-in one, or null when it can.</summary>
    private static string? FindProblem(Dictionary<string, string> fromDisk, Dictionary<string, string> builtIn)
    {
        foreach (var (name, builtInText) in builtIn)
        {
            if (!fromDisk.TryGetValue(name, out var text))
            {
                return $"section '## {name}' is missing";
            }
            if (text.Length == 0)
            {
                return $"section '## {name}' is empty";
            }

            var known = Variables(builtInText);
            var unknown = Variables(text).FirstOrDefault(v => !known.Contains(v));
            if (unknown != null)
            {
                return $"section '## {name}' has {{{unknown}}}, which the code doesn't fill";
            }
        }
        return null;
    }

    internal static HashSet<string> Variables(string text)
        => Variable.Matches(text).Select(m => m.Groups[1].Value).ToHashSet(StringComparer.Ordinal);

    private static string ReadResource(Assembly assembly, string name)
    {
        using var stream = assembly.GetManifestResourceStream(name)!;
        using var reader = new StreamReader(stream);
        return reader.ReadToEnd();
    }
}
