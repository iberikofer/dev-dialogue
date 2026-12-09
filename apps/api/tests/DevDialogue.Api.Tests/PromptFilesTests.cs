using System.Text.RegularExpressions;
using DevDialogue.Api.Services.AI;
using Microsoft.Extensions.Logging;
using Xunit;

namespace DevDialogue.Api.Tests;

/// <summary>The prompts in apps/api/Prompts/*.md: they ship next to the API and every variable gets filled.</summary>
public class PromptFilesTests
{
    private static readonly string PromptDir = Path.Combine(AppContext.BaseDirectory, "Prompts");

    private static readonly string[] Files =
    [
        "corrections.md", "evaluation.md", "explanation.md", "greeting.md", "intro-reaction.md", "nonsense.md",
        "precheck.md", "reaction.md", "reference.md", "report-summary.md", "retry-tone.md", "style.md"
    ];

    [Fact]
    public void AllFiles_AreNextToTheBuild_AndLoadWithoutWarnings()
    {
        foreach (var file in Files)
        {
            Assert.True(File.Exists(Path.Combine(PromptDir, file)), $"{file} is not next to the build");
        }

        var log = new ListLogger();
        PromptLibrary.Load(log, PromptDir);

        Assert.DoesNotContain(log.Entries, e => e.Level >= LogLevel.Warning);
        Assert.Contains(log.Entries, e => e.Message == $"Prompts: {Files.Length} files loaded from {PromptDir}");
    }

    [Fact]
    public async Task EveryVariable_IsFilled_InWhatGoesToTheModel()
    {
        var text = await PromptSnapshot.RunAll((host, _) => Task.FromResult(
            string.Join("\n", host.Ollama.Requests.Select(r => r.System + "\n" + r.User))));

        Assert.Contains("Владислав", text);
        var left = Regex.Matches(text, @"\{[a-z_]+\}").Select(m => m.Value).Distinct().ToList();
        Assert.True(left.Count == 0, "Not filled: " + string.Join(", ", left));
    }

    [Fact]
    public void MissingOrBrokenFile_FallsBackToTheBuiltInText_WithAWarning()
    {
        var dir = Path.Combine(Path.GetTempPath(), "dd-prompts-" + Guid.NewGuid());
        Directory.CreateDirectory(dir);
        try
        {
            foreach (var file in Files)
            {
                File.Copy(Path.Combine(PromptDir, file), Path.Combine(dir, file));
            }
            File.Delete(Path.Combine(dir, "greeting.md"));
            var reaction = Path.Combine(dir, "reaction.md");
            File.WriteAllText(reaction, File.ReadAllText(reaction).Replace("## uk user", "## uk usr"));
            var style = Path.Combine(dir, "style.md");
            File.WriteAllText(style, File.ReadAllText(style).Replace("Як ти говориш", "{tone} Як ти говориш"));
            var reference = Path.Combine(dir, "reference.md");
            File.WriteAllText(reference, File.ReadAllText(reference).Replace("Ти — Владислав", "Ти — Влад"));

            var log = new ListLogger();
            var prompts = PromptLibrary.Load(log, dir);
            var shipped = PromptLibrary.Load(new ListLogger(), PromptDir);

            var warnings = log.Entries.Where(e => e.Level == LogLevel.Warning).Select(e => e.Message).ToList();
            Assert.Contains(warnings, w => w.Contains("greeting.md") && w.Contains("the file is missing"));
            Assert.Contains(warnings, w => w.Contains("reaction.md") && w.Contains("'## uk user' is missing"));
            Assert.Contains(warnings, w => w.Contains("style.md") && w.Contains("{tone}"));
            Assert.Contains(warnings, w => w.StartsWith("Prompts: 9 files loaded") && w.Contains("greeting.md, reaction.md, style.md"));

            // The broken files come from the assembly; a good file with an edit is used as it is.
            Assert.Equal(shipped.Text("greeting", "uk system"), prompts.Text("greeting", "uk system"));
            Assert.Equal(shipped.Text("reaction", "uk user"), prompts.Text("reaction", "uk user"));
            Assert.Equal(shipped.Text("style", "uk short"), prompts.Text("style", "uk short"));
            Assert.StartsWith("Ти — Влад,", prompts.Text("reference", "uk system"));
        }
        finally
        {
            Directory.Delete(dir, recursive: true);
        }
    }

    [Theory]
    [InlineData("uk")]
    [InlineData("en")]
    public void GapForms_AreFive_AndEachIsFoundByItsOwnMarker(string lang)
    {
        var prompts = PromptLibrary.Load(new ListLogger(), PromptDir);
        var forms = InterviewHarness.ParseGapForms(prompts.Text("reaction", $"{lang} gaps"));

        Assert.Equal(5, forms.Count);
        Assert.All(forms, f => Assert.Equal(f, InterviewHarness.GapFormOf(f.Text, forms)));

        // «Nothing is missing» is one more such line; none of the gap forms may hide in it.
        var nothing = Assert.Single(InterviewHarness.ParseGapForms(prompts.Text("reaction", $"{lang} nothing missing")));
        Assert.True(InterviewHarness.NamesGap(nothing.Text, [], nothing));
        Assert.Null(InterviewHarness.GapFormOf(nothing.Text, forms));
    }

    [Fact]
    public void Text_FillsVariables_ButNotTheJsonExample_OrTheValues()
    {
        var prompts = PromptLibrary.Load(new ListLogger(), PromptDir);

        var user = prompts.Text("reference", "uk user", ("question", "Що таке {answer}?"), ("reference", 42));
        var system = prompts.Text("reference", "uk system");

        Assert.Equal("Питання: Що таке {answer}?\nЕталон: 42", user);
        Assert.EndsWith("Поверни ТІЛЬКИ JSON: {\"reply\":\"...\"}.", system);
    }

    private sealed class ListLogger : ILogger
    {
        public List<(LogLevel Level, string Message)> Entries { get; } = new();

        public IDisposable? BeginScope<TState>(TState state) where TState : notnull => null;
        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception, Func<TState, Exception?, string> formatter)
            => Entries.Add((logLevel, formatter(state, exception)));
    }
}
