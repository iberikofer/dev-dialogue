using System.Text.Json;

namespace DevDialogue.Api.Services.AI;

/// <summary>One question of the built-in bank, with its Ukrainian and English wording and short reference answers.</summary>
public sealed record CatalogQuestion(
    string Direction,
    string Level,
    string Topic,
    string UkQuestion,
    string UkAnswer,
    string EnQuestion,
    string EnAnswer)
{
    public string Question(bool isUk) => isUk ? UkQuestion : EnQuestion;
    public string Answer(bool isUk) => isUk ? UkAnswer : EnAnswer;
}

/// <summary>
/// The built-in question bank: Data/QuestionBank/{direction}.json, built into the assembly.
/// It seeds the database and serves as the pool when no database is available.
/// </summary>
public static class QuestionCatalog
{
    private static readonly Lazy<IReadOnlyList<CatalogQuestion>> All = new(Load);

    public static IReadOnlyList<CatalogQuestion> Questions => All.Value;

    public static bool Covers(string direction)
        => Questions.Any(q => string.Equals(q.Direction, direction, StringComparison.OrdinalIgnoreCase));

    private static IReadOnlyList<CatalogQuestion> Load()
    {
        var assembly = typeof(QuestionCatalog).Assembly;
        var list = new List<CatalogQuestion>();
        foreach (var name in assembly.GetManifestResourceNames().Where(n => n.StartsWith("QuestionBank.", StringComparison.Ordinal)))
        {
            using var stream = assembly.GetManifestResourceStream(name)!;
            using var doc = JsonDocument.Parse(stream);
            var direction = doc.RootElement.GetProperty("direction").GetString()!;
            foreach (var q in doc.RootElement.GetProperty("questions").EnumerateArray())
            {
                var uk = q.GetProperty("uk");
                var en = q.GetProperty("en");
                list.Add(new CatalogQuestion(
                    direction,
                    q.GetProperty("level").GetString()!,
                    q.GetProperty("topic").GetString()!,
                    uk.GetProperty("q").GetString()!,
                    uk.GetProperty("a").GetString()!,
                    en.GetProperty("q").GetString()!,
                    en.GetProperty("a").GetString()!));
            }
        }
        return list;
    }
}
