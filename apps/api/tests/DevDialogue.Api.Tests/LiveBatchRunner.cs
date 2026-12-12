using System.Globalization;
using System.Net.Http.Json;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Services.AI;
using Microsoft.Extensions.Logging.Abstractions;
using Xunit.Abstractions;

namespace DevDialogue.Api.Tests;

/// <summary>
/// Runs many interviews against a local Ollama with generated candidates and writes every
/// conversation to a file, plus a style report and a score table. For tuning the harness by hand.
/// Runs only with DD_LIVE_BATCH=1. Optional: DD_LIVE_BATCH_OUT (folder), DD_LIVE_BATCH_COUNT, DD_LIVE_BATCH_SEED.
/// </summary>
public class LiveBatchRunner(ITestOutputHelper output)
{
    private const string OllamaUrl = "http://127.0.0.1:11434";
    private static readonly string[] Directions = ["frontend", "backend", "devops", "qa", "pm"];
    private static readonly string[] Levels = ["junior", "middle", "senior"];
    private static readonly string[] Personas = ["strong", "medium", "weak", "offtopic", "oneword", "idk", "garbage"];
    private static readonly TimeSpan RequestTimeout = TimeSpan.FromSeconds(
        int.TryParse(Environment.GetEnvironmentVariable("DD_LIVE_BATCH_TIMEOUT"), out var t) ? t : 120);
    private const int RequestAttempts = 2;

    private string? _progressFile;
    private readonly object _logLock = new();

    private DateTime _lastUnload = DateTime.MinValue;

    /// <summary>
    /// A hung Ollama runner hangs the retry too. Unloading the model (like 'ollama stop') makes Ollama
    /// start a fresh runner on the next request. At most once a minute: requests running in parallel time out together.
    /// </summary>
    private async Task UnloadModel()
    {
        lock (_logLock)
        {
            if (DateTime.Now - _lastUnload < TimeSpan.FromMinutes(1)) return;
            _lastUnload = DateTime.Now;
        }
        Log("unloading the model so Ollama starts a fresh runner");
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(30) };
            using var response = await http.PostAsJsonAsync(OllamaUrl + "/api/generate", new { model = "gemma4:e4b", keep_alive = 0 });
            Log($"model unloaded: {(int)response.StatusCode}");
        }
        catch (Exception ex)
        {
            Log($"model unload failed: {ex.GetType().Name}: {ex.Message}");
        }
    }

    /// <summary>Writes a line with the time to the test output and, during a run, at once to _progress.log.</summary>
    private void Log(string line)
    {
        line = $"{DateTime.Now:HH:mm:ss} {line}";
        lock (_logLock)
        {
            output.WriteLine(line);
            if (_progressFile != null)
            {
                File.AppendAllText(_progressFile, line + Environment.NewLine);
            }
        }
    }

    [Fact]
    public async Task RunBatch()
    {
        if (Environment.GetEnvironmentVariable("DD_LIVE_BATCH") != "1")
        {
            output.WriteLine("Skipped: set DD_LIVE_BATCH=1 to run the batch against a local Ollama.");
            return;
        }

        var count = int.TryParse(Environment.GetEnvironmentVariable("DD_LIVE_BATCH_COUNT"), out var c) ? c : 35;
        var seed = int.TryParse(Environment.GetEnvironmentVariable("DD_LIVE_BATCH_SEED"), out var s) ? s : 1;
        var outDir = Environment.GetEnvironmentVariable("DD_LIVE_BATCH_OUT")
                     ?? Path.Combine(Path.GetTempPath(), "dd-live-runs", DateTime.Now.ToString("yyyyMMdd-HHmmss"));
        Directory.CreateDirectory(outDir);

        var parallel = int.TryParse(Environment.GetEnvironmentVariable("DD_LIVE_BATCH_PARALLEL"), out var pl) ? pl : 3;
        var keepExisting = Environment.GetEnvironmentVariable("DD_LIVE_BATCH_KEEP_EXISTING") == "1";
        // DD_LIVE_BATCH_ONLY=4,5,6 runs only these interviews of the batch (1-based), to recheck a few cases.
        var only = (Environment.GetEnvironmentVariable("DD_LIVE_BATCH_ONLY") ?? "")
            .Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
            .Select(int.Parse).ToHashSet();
        _progressFile = Path.Combine(outDir, "_progress.log");
        Log($"run: {count} interviews, {parallel} at a time, model request limit {RequestTimeout.TotalSeconds:0} s x {RequestAttempts}");
        // Every request to the model (interviewer, candidate) gets a time limit and one more try.
        using var candidateHttp = TimeoutRetryHandler.CreateClient(RequestTimeout, RequestAttempts, Log, new Uri(OllamaUrl + "/"), UnloadModel);
        var results = new System.Collections.Concurrent.ConcurrentBag<InterviewRun>();

        await Parallel.ForEachAsync(Enumerable.Range(0, count).Where(i => only.Count == 0 || only.Contains(i + 1)), new ParallelOptions { MaxDegreeOfParallelism = parallel }, async (i, _) =>
        {
            var scenario = new Scenario(
                Index: i + 1,
                Direction: Directions[i % Directions.Length],
                // Shifts by one level every 7 interviews, so each persona meets two levels and both languages.
                Level: Levels[(i / Personas.Length + i) % Levels.Length],
                Language: i % 2 == 0 ? "uk" : "en",
                Adaptive: (i / 2) % 2 == 1,
                Persona: Personas[i % Personas.Length]);
            var candidate = new Candidate(candidateHttp, scenario, new Random(seed * 1000 + i));
            var done = Path.Combine(outDir, new InterviewRun(scenario).FileName);
            if (keepExisting && File.Exists(done))
            {
                // Finished in an earlier, stopped run: reuse it.
                results.Add(InterviewRun.Parse(done));
                Log($"{scenario.Index:00} {scenario.Name}: kept from an earlier run");
                return;
            }
            Log($"{scenario.Index:00} {scenario.Name}: started");
            try
            {
                // A client of its own for each interview: the interviewer service sets its address.
                using var modelHttp = TimeoutRetryHandler.CreateClient(RequestTimeout, RequestAttempts, Log, beforeRetry: UnloadModel);
                var run = await RunInterview(scenario, candidate, modelHttp);
                results.Add(run);
                await File.WriteAllTextAsync(Path.Combine(outDir, run.FileName), run.ToMarkdown(), Encoding.UTF8);
                Log($"{scenario.Index:00} {scenario.Name}: final {run.FinalScore?.ToString() ?? "-"}");
            }
            catch (Exception ex)
            {
                Log($"{scenario.Index:00} {scenario.Name}: FAILED {ex.GetType().Name}: {ex.Message}");
            }
        });

        await WriteReports(results.OrderBy(r => r.Scenario.Index).ToList(), outDir);
        await WriteJudgeReport(results.OrderBy(r => r.Scenario.Index).ToList(), outDir);

        // How often a Ukrainian reply slipped into «ти»: asked again, then replaced by a template.
        var formal = $"# «ви» check\n\n- Ukrainian model replies checked: {DevDialogue.Api.Services.AI.InterviewHarness.FormalAddressStats.Checked}\n" +
                     $"- slipped into «ти», asked again: {DevDialogue.Api.Services.AI.InterviewHarness.FormalAddressStats.Retried}\n" +
                     $"- slipped again, template used: {DevDialogue.Api.Services.AI.InterviewHarness.FormalAddressStats.FellBack}\n" +
                     $"\n# Questions in reactions\n\n- reaction asked something, asked again: {DevDialogue.Api.Services.AI.InterviewHarness.ReactionQuestionStats.Retried}\n" +
                     $"- asked again, template used: {DevDialogue.Api.Services.AI.InterviewHarness.ReactionQuestionStats.FellBack}\n";
        await File.WriteAllTextAsync(Path.Combine(outDir, "_formal-address.md"), formal, Encoding.UTF8);
        output.WriteLine(formal);
    }

    /// <summary>Rebuilds the style report and score table from conversation files of an earlier run.</summary>
    [Fact]
    public async Task RebuildReports()
    {
        var dir = Environment.GetEnvironmentVariable("DD_LIVE_BATCH_REBUILD");
        if (string.IsNullOrWhiteSpace(dir))
        {
            output.WriteLine("Skipped: set DD_LIVE_BATCH_REBUILD to a run folder.");
            return;
        }
        var runs = Directory.GetFiles(dir, "*.md").Where(f => !Path.GetFileName(f).StartsWith('_'))
            .Order().Select(InterviewRun.Parse).ToList();
        await WriteReports(runs, dir);
        if (Environment.GetEnvironmentVariable("DD_LIVE_BATCH_JUDGE") == "1")
        {
            await WriteJudgeReport(runs, dir);
        }
    }

    /// <summary>
    /// Asks the local model to check the long replies: does each reference answer explain the topic in full
    /// (what, how, when, a common mistake), and does each explanation match the score it explains.
    /// </summary>
    private async Task WriteJudgeReport(List<InterviewRun> runs, string outDir)
    {
        using var http = TimeoutRetryHandler.CreateClient(RequestTimeout, RequestAttempts, Log, new Uri(OllamaUrl + "/"), UnloadModel);
        Log("judge: started");
        var rows = new List<(string File, string Label, int? Score, JsonElement Verdict, string Text)>();
        // DD_LIVE_BATCH_JUDGE_EVERY=2 judges every second interview (01, 03, ...) to save time.
        var every = int.TryParse(Environment.GetEnvironmentVariable("DD_LIVE_BATCH_JUDGE_EVERY"), out var e) && e > 1 ? e : 1;
        var judged = runs.Where(r => (r.Scenario.Index - 1) % every == 0).ToList();
        foreach (var run in judged)
        {
            for (var i = 0; i < run.Turns.Count; i++)
            {
                var t = run.Turns[i];
                if (run.Scenario.Language == "uk" && t.Speaker == "agent" && !t.IsQuestion && !string.IsNullOrWhiteSpace(t.Text))
                {
                    // Code is not speech: only the words around it are checked.
                    var speech = Regex.Replace(t.Text, @"```[\s\S]*?(```|$)", " ").Trim();
                    rows.Add((run.FileName, "language: " + t.Label, t.Score, await Judge.Language(http, speech), t.Text));
                }
                if (t.Speaker != "agent" || t.Label is not ("reference" or "explanation" or "evaluation") || string.IsNullOrWhiteSpace(t.Text))
                {
                    continue;
                }
                var question = run.Turns.Take(i).LastOrDefault(x => x.IsQuestion)?.Text ?? "";
                var answer = run.Turns.Take(i).LastOrDefault(x => x.Speaker == "candidate" && !x.Text.StartsWith("[кнопка"))?.Text ?? "";
                var verdict = t.Label switch
                {
                    "reference" => await Judge.Reference(http, question, t.Text),
                    "evaluation" => await Judge.Reaction(http, question, answer, t.Text),
                    _ => await Judge.Explanation(http, question, answer, t.Score ?? 0, t.Text,
                        run.Turns.Take(i).LastOrDefault(x => x.Label == "evaluation")?.Text ?? "")
                };
                rows.Add((run.FileName, t.Label, t.Score, verdict, t.Text));
            }
        }

        static bool Is(JsonElement v, string key) => v.TryGetProperty(key, out var p) && p.ValueKind == JsonValueKind.True;
        static string Reason(JsonElement v) => v.TryGetProperty("reason", out var r) ? r.ToString() : "";
        var refs = rows.Where(r => r.Label == "reference").ToList();
        var exps = rows.Where(r => r.Label == "explanation").ToList();
        var reactions = rows.Where(r => r.Label == "evaluation").ToList();
        var sb = new StringBuilder("# Judge (same local model, so read the flagged replies yourself)\n\n" +
                                   $"Interviews judged: {string.Join(", ", judged.Select(r => r.Scenario.Index.ToString("00")))}\n\n");
        sb.AppendLine($"## Reference answers: {refs.Count}\n");
        foreach (var key in new[] { "what", "how", "when", "mistake", "complete" })
        {
            sb.AppendLine($"- {key}: {refs.Count(r => Is(r.Verdict, key))} of {refs.Count}");
        }
        sb.AppendLine($"- comparison question without when to pick each: {refs.Count(r => !Is(r.Verdict, "when_each"))}");
        // The judge often says false for a reply without code, although it is told to say true: only replies with code count.
        var withCode = refs.Where(r => r.Text.Contains("```")).ToList();
        sb.AppendLine($"- code example off the question: {withCode.Count(r => !Is(r.Verdict, "code_on_topic"))} of {withCode.Count} with code");
        // Only Frontend and Backend references carry code; the others must have none.
        var codeRefs = refs.Where(r => r.File.Contains("-frontend-") || r.File.Contains("-backend-")).ToList();
        var wordRefs = refs.Except(codeRefs).ToList();
        sb.AppendLine($"- no code example (frontend, backend): {codeRefs.Count(r => !r.Text.Contains("```"))} of {codeRefs.Count}");
        sb.AppendLine($"- code in a qa, devops or pm reference: {wordRefs.Count(r => r.Text.Contains("```"))} of {wordRefs.Count}");
        sb.AppendLine($"\n## Score explanations: {exps.Count}\n");
        sb.AppendLine($"- matches the score: {exps.Count(r => Is(r.Verdict, "matches_score"))} of {exps.Count}");
        sb.AppendLine($"- names a gap the answer does not have: {exps.Count(r => Is(r.Verdict, "invented_gap"))}");
        sb.AppendLine($"- general advice: {exps.Count(r => Is(r.Verdict, "generic_advice"))}");
        sb.AppendLine($"- names a different main gap than the reaction: {exps.Count(r => Is(r.Verdict, "other_gap"))}");
        sb.AppendLine($"- calls a correct statement wrong: {exps.Count(r => Is(r.Verdict, "wrong_claim"))}");
        sb.AppendLine($"\n## Reactions: {reactions.Count}\n");
        sb.AppendLine($"- names as missing what the answer has: {reactions.Count(r => Is(r.Verdict, "invented_gap"))}");
        sb.AppendLine($"- says the answer mentioned what it does not have: {reactions.Count(r => Is(r.Verdict, "invented_mention"))}");
        sb.AppendLine($"- calls a correct statement wrong: {reactions.Count(r => Is(r.Verdict, "wrong_claim"))}");
        var strong = reactions.Where(r => r.Score >= 70).ToList();
        sb.AppendLine($"- score 70+ and says nothing about what was missing: {strong.Count(r => !Is(r.Verdict, "names_gap"))} of {strong.Count}");
        var language = rows.Where(r => r.Label.StartsWith("language: ")).ToList();
        sb.AppendLine($"\n## Ukrainian language: {language.Count} replies\n");
        sb.AppendLine($"- grammar error: {language.Count(r => Is(r.Verdict, "grammar_error"))}");
        sb.AppendLine($"- Russian word: {language.Count(r => Is(r.Verdict, "russian_word"))}");
        sb.AppendLine($"- officialese: {language.Count(r => Is(r.Verdict, "officialese"))}");
        sb.AppendLine("\n## Flagged\n");
        foreach (var r in rows)
        {
            var bad = r.Label switch
            {
                _ when r.Label.StartsWith("language: ") => Is(r.Verdict, "grammar_error") || Is(r.Verdict, "russian_word") || Is(r.Verdict, "officialese"),
                "reference" => !Is(r.Verdict, "complete") || !Is(r.Verdict, "how") || !Is(r.Verdict, "when_each") || (r.Text.Contains("```") && !Is(r.Verdict, "code_on_topic"))
                               || (!r.File.Contains("-pm-") && !r.Text.Contains("```")),
                "evaluation" => Is(r.Verdict, "invented_gap") || Is(r.Verdict, "invented_mention") || Is(r.Verdict, "wrong_claim")
                                || (r.Score >= 70 && !Is(r.Verdict, "names_gap")),
                _ => !Is(r.Verdict, "matches_score") || Is(r.Verdict, "invented_gap") || Is(r.Verdict, "generic_advice")
                     || Is(r.Verdict, "other_gap") || Is(r.Verdict, "wrong_claim")
            };
            if (bad)
            {
                sb.AppendLine($"- **{r.Label}**{(r.Score.HasValue ? $" (score {r.Score})" : "")} · {r.File} · {r.Verdict.GetRawText()}\n  > {r.Text.Replace("\n", " ")}");
            }
        }
        var report = sb.ToString();
        await File.WriteAllTextAsync(Path.Combine(outDir, "_judge.md"), report, Encoding.UTF8);
        output.WriteLine(report.Split("\n## Flagged")[0]);
    }

    private static class Judge
    {
        public static Task<JsonElement> Reference(HttpClient http, string question, string reply) => Ask(http,
            "You check how an interviewer explained the expected answer to an interview question. " +
            "Reply ONLY with JSON: {\"what\":true|false,\"how\":true|false,\"when\":true|false,\"mistake\":true|false,\"complete\":true|false,\"when_each\":true|false,\"code_on_topic\":true|false,\"reason\":\"one short sentence\"}. " +
            "what: it says what the thing is. how: it explains how it works. when: it says when it is used. " +
            "mistake: it names a common mistake. complete: someone who reads it could answer the question well. " +
            "when_each: if the question compares two things (X vs Y, the difference between X and Y), it says when to pick X and when to pick Y; " +
            "true if the question compares nothing. code_on_topic: the code example shows exactly what the question asks about, in use, " +
            "not a side action and not only a declaration or setup (for uncontrolled inputs it reads inputRef.current.value; " +
            "focus() or a bare ref={inputRef} is off topic); for a comparison it shows both options; true if there is no code.",
            $"Question: {question}\nExplanation: {reply}");

        public static Task<JsonElement> Explanation(HttpClient http, string question, string answer, int score, string reply, string reaction) => Ask(http,
            "You check how an interviewer explained the score of a candidate's answer. " +
            "Reply ONLY with JSON: {\"matches_score\":true|false,\"invented_gap\":true|false,\"generic_advice\":true|false,\"other_gap\":true|false,\"wrong_claim\":true|false,\"reason\":\"one short sentence\"}. " +
            "wrong_claim: it calls a statement of the candidate wrong or 'not quite so' although the statement is true, only incomplete. " +
            "other_gap: the earlier reaction named one main missing point, and the explanation names a different one as the main gap " +
            "and leaves the reaction's point out (false if the reaction named nothing missing). " +
            "matches_score: the explanation fits the score (a high score: mostly what was good, plus small gaps; " +
            "a middle score: what was right and what was missing; a low score: what was missing or wrong). " +
            "invented_gap: it says something is missing that the candidate's answer actually contains. " +
            "generic_advice: it gives general advice that has nothing to do with this answer.",
            $"Question: {question}\nCandidate answer: {answer}\nScore: {score} out of 100\nEarlier reaction: {reaction}\nExplanation: {reply}");

        public static Task<JsonElement> Reaction(HttpClient http, string question, string answer, string reply) => Ask(http,
            "You check an interviewer's short reaction to a candidate's answer. " +
            "Reply ONLY with JSON: {\"invented_gap\":true|false,\"invented_mention\":true|false,\"wrong_claim\":true|false,\"names_gap\":true|false,\"reason\":\"one short sentence\"}. " +
            "names_gap: the reaction says what is missing from the answer or off in it, or says plainly that nothing is missing; " +
            "false if it only states facts about the topic or retells the answer without saying what was missing. " +
            "wrong_claim: the reaction calls a statement of the candidate wrong or 'not quite so' although the statement is true, " +
            "only incomplete (a missing detail does not make a true statement wrong). " +
            "invented_gap: the reaction says something was not mentioned, is missing or was skipped, " +
            "but the candidate's answer does mention it, even in other words. " +
            "A reaction that names nothing as missing, or names something the answer really lacks, is false. " +
            "invented_mention: the reaction says the candidate mentioned, said, described or noted something " +
            "('you mentioned X', 'ви згадали X', 'згадано X', 'ви зазначили X'), but the candidate's answer does not contain X, " +
            "not even in other words. A reaction that credits the answer only with what it really says is false.",
            $"Question: {question}\nCandidate answer: {answer}\nReaction: {reply}");

        /// <summary>Ukrainian slips the code cannot fix reliably: grammar, Russian words, officialese. Only flagged, for a person to read.</summary>
        public static Task<JsonElement> Language(HttpClient http, string reply) => Ask(http,
            "You check Ukrainian text an interviewer says out loud, for language slips only (not for content). " +
            "Reply ONLY with JSON: {\"grammar_error\":true|false,\"russian_word\":true|false,\"officialese\":true|false,\"quote\":\"the wrong words, or empty\",\"reason\":\"one short sentence\"}. " +
            "grammar_error: a clear grammar mistake: wrong case or agreement, a verb form that does not fit the sentence " +
            "('Я чекав згадайте детальніше'), word order a Ukrainian speaker would not use ('Згадали ви про те'). " +
            "English tech terms and names from code are fine. " +
            "russian_word: a Russian word or form that is not Ukrainian ('это', 'при работе', 'который', 'также'). " +
            "officialese: bureaucratic wording nobody says out loud ('здійснюється', 'в рамках', 'у контексті', " +
            "'з точки зору', 'варто зазначити', 'є важливим', 'даний').",
            $"Text: {reply}");

        private static async Task<JsonElement> Ask(HttpClient http, string system, string user)
        {
            var body = new
            {
                model = "gemma4:e4b",
                stream = false,
                format = "json",
                think = false,
                options = new { temperature = 0.0, num_predict = 200 },
                messages = new object[]
                {
                    new { role = "system", content = system },
                    new { role = "user", content = user }
                }
            };
            try
            {
                using var response = await http.PostAsJsonAsync("api/chat", body);
                response.EnsureSuccessStatusCode();
                using var doc = JsonDocument.Parse(await response.Content.ReadAsStringAsync());
                var content = doc.RootElement.GetProperty("message").GetProperty("content").GetString() ?? "{}";
                using var verdict = JsonDocument.Parse(content);
                return verdict.RootElement.Clone();
            }
            catch (Exception ex)
            {
                return JsonDocument.Parse(JsonSerializer.Serialize(new { reason = "judge failed: " + ex.Message })).RootElement.Clone();
            }
        }
    }

    private async Task WriteReports(List<InterviewRun> results, string outDir)
    {
        var report = StyleReport.Build(results);
        await File.WriteAllTextAsync(Path.Combine(outDir, "_style-report.md"), report, Encoding.UTF8);
        await File.WriteAllTextAsync(Path.Combine(outDir, "_scores.md"), ScoreTable(results), Encoding.UTF8);
        output.WriteLine($"Written to {outDir}");
        output.WriteLine(report.Split("\n## ")[0]);
    }

    private static async Task<InterviewRun> RunInterview(Scenario sc, Candidate candidate, HttpClient modelHttp)
    {
        using var host = new InterviewTestHost(technicalQuestions: 5, liveOllamaUrl: OllamaUrl, liveClient: modelHttp);
        if (sc.Adaptive)
        {
            var (known, unknown) = ProfileSkills(sc.Direction);
            host.EnableAdaptiveProfile(known, unknown, sc.Level);
        }

        var run = new InterviewRun(sc);
        var start = await host.Start(sc.Direction, sc.Level, sc.Language);
        run.Agent("greeting", start.FirstQuestion);

        var intro = await candidate.Intro(start.FirstQuestion);
        run.Candidate(intro);
        var afterIntro = await host.Answer(start.InterviewId, intro);
        var parts = afterIntro.Message.Split("\n\n", 2);
        if (parts.Length == 2)
        {
            run.Agent("intro_reaction", parts[0]);
        }
        var question = parts[^1];

        for (var q = 1; q <= 5; q++)
        {
            run.Agent($"question {q}", question, isQuestion: true);
            SendMessageResponseDto reply;
            var attempt = 0;
            do
            {
                var answer = await candidate.Answer(question, attempt);
                run.Candidate(answer);
                reply = await host.Answer(start.InterviewId, answer);
                run.Agent(reply.AwaitingNextAction ? "evaluation" : "retry", reply.Message, reply.LastScore, reply.CriteriaBreakdown);
                attempt++;
            } while (!reply.AwaitingNextAction && attempt < 3);
            run.Scores.Add(reply.LastScore);

            if (q is 1 or 3 && reply.SuggestedActions?.Contains("explain_answer") == true)
            {
                var ex = await host.Act(start.InterviewId, "explain_answer");
                run.Candidate("[кнопка: поясни мою відповідь]");
                run.Agent("explanation", ex.Message, ex.LastScore ?? reply.LastScore);
            }
            if (q is 2 or 4 && reply.SuggestedActions?.Contains("explain_reference") == true)
            {
                var re = await host.Act(start.InterviewId, "explain_reference");
                run.Candidate("[кнопка: еталонна відповідь]");
                run.Agent("reference", re.Message);
            }

            if (q < 5)
            {
                var next = await host.Act(start.InterviewId, "next_question");
                question = next.Message;
            }
            else
            {
                run.FinalActions = reply.SuggestedActions ?? [];
            }
        }

        var done = await host.Complete(start.InterviewId);
        run.FinalScore = done.Score;
        run.Agent("report summary", done.Feedback.Summary);
        run.Strengths = done.Feedback.Strengths;
        run.Weaknesses = done.Feedback.Weaknesses;
        return run;
    }

    private static (List<string> Known, List<string> Unknown) ProfileSkills(string direction) => direction switch
    {
        "frontend" => (["React", "TypeScript", "CSS"], ["Kubernetes", "GraphQL"]),
        "backend" => (["ASP.NET Core", "PostgreSQL", "REST"], ["Kafka", "Kubernetes"]),
        "devops" => (["Docker", "CI/CD", "Linux"], ["Terraform", "Kubernetes"]),
        "qa" => (["Playwright", "API testing", "SQL"], ["Performance testing", "JMeter"]),
        _ => (["Scrum", "Jira", "roadmap"], ["SAFe", "budgeting"])
    };

    private static string ScoreTable(List<InterviewRun> runs)
    {
        var sb = new StringBuilder("# Scores\n\n| # | direction | level | lang | adaptive | persona | per question | final |\n|---|---|---|---|---|---|---|---|\n");
        foreach (var r in runs)
        {
            sb.AppendLine($"| {r.Scenario.Index} | {r.Scenario.Direction} | {r.Scenario.Level} | {r.Scenario.Language} | {r.Scenario.Adaptive} | {r.Scenario.Persona} | {string.Join(", ", r.Scores.Select(x => x?.ToString() ?? "-"))} | {r.FinalScore?.ToString() ?? "-"} |");
        }
        sb.AppendLine("\n## Average per answer by persona and level\n\n| persona | junior | middle | senior | all |\n|---|---|---|---|---|");
        foreach (var p in Personas)
        {
            string Avg(IEnumerable<InterviewRun> rs)
            {
                var xs = rs.SelectMany(r => r.Scores).Where(x => x.HasValue).Select(x => x!.Value).ToList();
                return xs.Count == 0 ? "-" : xs.Average().ToString("0", CultureInfo.InvariantCulture);
            }
            var ofPersona = runs.Where(r => r.Scenario.Persona == p).ToList();
            sb.AppendLine($"| {p} | {Avg(ofPersona.Where(r => r.Scenario.Level == "junior"))} | {Avg(ofPersona.Where(r => r.Scenario.Level == "middle"))} | {Avg(ofPersona.Where(r => r.Scenario.Level == "senior"))} | {Avg(ofPersona)} |");
        }
        return sb.ToString();
    }

    public sealed record Scenario(int Index, string Direction, string Level, string Language, bool Adaptive, string Persona)
    {
        public string Name => $"{Direction}-{Level}-{Language}-{(Adaptive ? "adaptive" : "standard")}-{Persona}";
    }

    public sealed record Turn(string Speaker, string Label, string Text, int? Score = null, List<CriterionScoreDto>? Criteria = null, bool IsQuestion = false);

    public sealed class InterviewRun(Scenario scenario)
    {
        public Scenario Scenario { get; } = scenario;
        public List<Turn> Turns { get; } = new();
        public List<int?> Scores { get; } = new();
        public int? FinalScore { get; set; }
        public List<string> FinalActions { get; set; } = new();
        public List<string> Strengths { get; set; } = new();
        public List<string> Weaknesses { get; set; } = new();
        public string FileName => $"{Scenario.Index:00}-{Scenario.Name}.md";

        public void Agent(string label, string text, int? score = null, List<CriterionScoreDto>? criteria = null, bool isQuestion = false)
            => Turns.Add(new Turn("agent", label, text, score, criteria, isQuestion));

        public void Candidate(string text) => Turns.Add(new Turn("candidate", "", text));

        private static readonly Regex HeaderLine = new(@"^# (\d+) · (\w+) · (\w+) · (\w+) · (\w+) · candidate: (\w+)");
        private static readonly Regex AgentLine = new(@"^\*\*Агент \[(.+?)\](?: — бал (\d+)[^:]*)?:\*\* (.*)$");

        /// <summary>Reads a conversation file written by <see cref="ToMarkdown"/>.</summary>
        public static InterviewRun Parse(string path)
        {
            var lines = File.ReadAllLines(path);
            var h = HeaderLine.Match(lines[0]);
            var run = new InterviewRun(new Scenario(int.Parse(h.Groups[1].Value), h.Groups[2].Value, h.Groups[3].Value,
                h.Groups[4].Value, h.Groups[5].Value == "adaptive", h.Groups[6].Value));
            var inFooter = false;
            foreach (var line in lines.Skip(1))
            {
                var m = AgentLine.Match(line);
                if (m.Success)
                {
                    var label = m.Groups[1].Value;
                    int? score = m.Groups[2].Success ? int.Parse(m.Groups[2].Value) : null;
                    run.Agent(label, m.Groups[3].Value, score, null, label.StartsWith("question"));
                    if (label == "evaluation") run.Scores.Add(score);
                }
                else if (line.StartsWith("**Кандидат:** "))
                {
                    run.Candidate(line["**Кандидат:** ".Length..]);
                }
                else if (line.StartsWith("Оцінки по питаннях:"))
                {
                    var fin = Regex.Match(line, @"Фінальний бал: (\d+)");
                    if (fin.Success) run.FinalScore = int.Parse(fin.Groups[1].Value);
                }
                else if (line == "---")
                {
                    inFooter = true;
                }
                else if (!inFooter && run.Turns.Count > 0)
                {
                    // A long reply (paragraphs, code) goes on over the next lines.
                    var last = run.Turns[^1];
                    run.Turns[^1] = last with { Text = last.Text + "\n" + line };
                }
            }
            for (var i = 0; i < run.Turns.Count; i++)
            {
                run.Turns[i] = run.Turns[i] with { Text = run.Turns[i].Text.TrimEnd() };
            }
            return run;
        }

        public string ToMarkdown()
        {
            var sb = new StringBuilder();
            sb.AppendLine($"# {Scenario.Index:00} · {Scenario.Direction} · {Scenario.Level} · {Scenario.Language} · {(Scenario.Adaptive ? "adaptive" : "standard")} · candidate: {Scenario.Persona}\n");
            foreach (var t in Turns)
            {
                if (t.Speaker == "candidate")
                {
                    sb.AppendLine($"**Кандидат:** {t.Text}\n");
                    continue;
                }
                var meta = t.Score.HasValue
                    ? $" — бал {t.Score}" + (t.Criteria is { Count: > 0 } ? " (" + string.Join(", ", t.Criteria.Select(c => $"{c.Name} {c.Score}")) + ")" : "")
                    : "";
                sb.AppendLine($"**Агент [{t.Label}]{meta}:** {t.Text}\n");
            }
            sb.AppendLine($"---\nОцінки по питаннях: {string.Join(", ", Scores.Select(x => x?.ToString() ?? "-"))}. Фінальний бал: {FinalScore?.ToString() ?? "-"}.");
            sb.AppendLine($"Кнопки після останньої відповіді: {string.Join(", ", FinalActions)}");
            sb.AppendLine($"Сильні сторони: {string.Join(" | ", Strengths)}");
            sb.AppendLine($"Слабкі сторони: {string.Join(" | ", Weaknesses)}");
            return sb.ToString();
        }
    }

    /// <summary>Generates candidate messages with the same local model, one persona per interview.</summary>
    private sealed class Candidate(HttpClient http, Scenario sc, Random rng)
    {
        private bool Uk => sc.Language == "uk";

        private static readonly string[] UkNames = ["Олег", "Марта", "Ігор", "Софія", "Андрій", "Ірина", "Тарас", "Юлія", "Богдан", "Наталя"];
        private static readonly string[] EnNames = ["Alex", "Maria", "John", "Priya", "Tom", "Elena", "Sam", "Nina", "David", "Kate"];

        public Task<string> Intro(string greeting)
        {
            var name = Uk ? UkNames[rng.Next(UkNames.Length)] : EnNames[rng.Next(EnNames.Length)];
            var years = sc.Level switch { "junior" => rng.Next(0, 2), "middle" => rng.Next(2, 5), _ => rng.Next(5, 11) };
            var style = sc.Persona switch
            {
                "oneword" or "garbage" => "Very short, one sentence, lazy.",
                "offtopic" => "Talk a bit too much about hobbies.",
                _ => "Two or three natural spoken sentences."
            };
            return Generate(
                $"You are {name}, a {sc.Level} {sc.Direction} specialist with {years} years of experience, at a job interview. " +
                $"Answer the interviewer's greeting with a short self-introduction. {style} " +
                $"Write in {(Uk ? "Ukrainian" : "English")}. Plain text only, no quotes.",
                greeting);
        }

        public async Task<string> Answer(string question, int attempt)
        {
            switch (sc.Persona)
            {
                case "garbage":
                    return Garbage();
                case "idk":
                    return await Generate(
                        $"You are a nervous candidate who does not know the answer. Say it in your own words in one short sentence " +
                        $"(for example that you don't know, forgot, never worked with it). Vary the wording, this is attempt {attempt + 1}. " +
                        $"Write in {(Uk ? "Ukrainian" : "English")}. Plain text only.", question);
                case "oneword":
                    return await Generate(
                        $"You are a lazy candidate. Reply to the question with exactly ONE word (a term loosely related to the question). " +
                        $"No punctuation. Write in {(Uk ? "Ukrainian or an English tech term" : "English")}.", question);
                case "offtopic":
                    return await Generate(
                        "You are a candidate who does not answer the question. Instead talk about something unrelated " +
                        "(your weekend, a different technology, salary, the weather, a story from a past job) in 1-3 sentences. " +
                        $"Write in {(Uk ? "Ukrainian" : "English")}. Plain text only.", question);
                case "weak":
                    return await Generate(
                        $"You are a weak {sc.Level} candidate. Answer vaguely in 1-2 spoken sentences, mostly wrong or confused, " +
                        "maybe mixing up terms. Do not admit you don't know. " +
                        $"Write in {(Uk ? "Ukrainian" : "English")}. Plain text only.", question);
                case "medium":
                    return await Generate(
                        $"You are an average {sc.Level} candidate. Answer in 2-3 spoken sentences: the main idea is right, " +
                        "but you miss important details and maybe make one small inaccuracy. " +
                        $"Write in {(Uk ? "Ukrainian" : "English")}. Plain text only, no lists.", question);
                default:
                    return await Generate(
                        $"You are a strong {sc.Level} candidate. Answer correctly and fully in 4-7 spoken sentences: explain the mechanism, " +
                        $"use precise terms, give a short real example{(sc.Level == "senior" ? " and trade-offs" : "")}. " +
                        $"Write in {(Uk ? "Ukrainian" : "English")}. Plain text only, no lists, no markdown.", question);
            }
        }

        private string Garbage()
        {
            string[] pool =
            [
                "asdfghjkl", "qwertyuiop", "йцукенгшщ", "фівапролдж", "zxcvbnm", "ааааааааа", "123123123", "...", "????",
                "lol", "ыыыы", "hjkhjkhjk", "😂😂😂", "ok ok ok", "фывфыв", "sdfsdf sdf", "xD", "ну", "ммм", "jjjjjj"
            ];
            var parts = rng.Next(1, 4);
            return string.Join(' ', Enumerable.Range(0, parts).Select(_ => pool[rng.Next(pool.Length)]));
        }

        private async Task<string> Generate(string system, string user)
        {
            var body = new
            {
                model = "gemma4:e4b",
                stream = false,
                options = new { temperature = 1.0, seed = rng.Next() },
                messages = new object[]
                {
                    new { role = "system", content = system },
                    new { role = "user", content = user }
                }
            };
            using var response = await http.PostAsJsonAsync("api/chat", body);
            response.EnsureSuccessStatusCode();
            using var doc = JsonDocument.Parse(await response.Content.ReadAsStringAsync());
            var text = doc.RootElement.GetProperty("message").GetProperty("content").GetString() ?? string.Empty;
            text = Regex.Replace(text, @"<think>.*?</think>", string.Empty, RegexOptions.Singleline).Trim().Trim('"', '«', '»');
            return string.IsNullOrWhiteSpace(text) ? (Uk ? "Не знаю." : "I don't know.") : text;
        }
    }

    /// <summary>Flags what sounds like an AI in the interviewer's lines.</summary>
    public static class StyleReport
    {
        private static readonly string[] StockPhrases =
        [
            "чудово", "чудове питання", "гарне питання", "гарна відповідь", "відмінно", "давайте розглянемо", "давай розглянемо",
            "цікава думка", "звісно", "безумовно", "абсолютно", "чудова", "прекрасно", "супер", "молодець", "браво",
            "great question", "good question", "great answer", "excellent", "absolutely", "certainly", "of course",
            "let's dive", "let's explore", "interesting thought", "fantastic", "awesome", "well done", "amazing", "perfect"
        ];
        private static readonly string[] Praise =
        [
            "добре", "чудов", "відмінн", "молодець", "правильно", "влучно", "точно", "сильн", "гарн", "класн",
            "good", "great", "excellent", "nice", "well done", "correct", "exactly", "spot on", "solid"
        ];
        // A reaction to an answer confirms or corrects it, it doesn't grade it in words like a teacher.
        private static readonly IReadOnlyList<string> Verdicts = InterviewHarness.VerdictPhrases;
        // The reference is a model answer, not a review of the candidate's one.
        // Russian words that slip into Ukrainian replies; none of them is a Ukrainian word.
        private static readonly Regex RussianWords = new(
            @"(?<!\p{L})(?:из|это|эт\p{L}+|при\s+работе|работ[ае]|который|которая|которые|если|также|нужно|чтобы|когда|только|потому)(?!\p{L})",
            RegexOptions.IgnoreCase);
        private static readonly Regex BareVerdictStart = new(@"^\s*(?:вірно|правильно|так|correct|right)[.!]", RegexOptions.IgnoreCase);
        private static readonly Regex ZiBeforeLatin = new(@"(?<!\p{L})[Зз]і\s+[A-Za-z]");
        // «Та ви зазначили… Але не було…»: a sentence that opens with a conjunction.
        private static readonly Regex ConjunctionStart = new(@"^(?:та|і|й|але|а|проте|однак|and|but|so)\s", RegexOptions.IgnoreCase);
        private static readonly Regex TalksAboutTheAnswer = new(
            @"(?<!\p{L})(ви згадали|ви сказали|ви написали|у вашій відповіді|ваша відповідь|you mentioned|you said|you wrote|your answer)(?!\p{L})",
            RegexOptions.IgnoreCase);
        private static readonly string[] Farewells =
        [
            "до побачення", "дякую за співбесіду", "дякую за час", "успіхів", "бувай", "до зустрічі", "на цьому все",
            "goodbye", "good luck", "thank you for your time", "thanks for your time", "that's all", "see you"
        ];
        private static readonly string[] Bureaucratese =
        [
            "в рамках", "з метою", "здійснення", "здійснити", "у контексті", "в контексті", "надає можливість", "є важливим", "слід зазначити",
            "варто зазначити", "даний", "дана відповідь", "з точки зору", "in terms of", "it is important to note", "it's worth noting"
        ];

        // The ways to say what was missing (reaction.md, «gaps»): none may repeat within an interview while unused ones are left.
        private static readonly PromptLibrary Prompts = PromptLibrary.Load(NullLogger.Instance);

        public static string Build(List<InterviewRun> runs)
        {
            var issues = new List<(string Kind, string File, string Label, string Text)>();
            var sentenceUse = new Dictionary<string, HashSet<int>>();
            var replies = 0;

            foreach (var run in runs)
            {
                // Short first sentences of the reactions ("Так.", "Right."): none may repeat within an interview.
                var openings = new HashSet<string>();
                var gapForms = InterviewHarness.ParseGapForms(Prompts.Text("reaction", $"{run.Scenario.Language} gaps"));
                var usedGaps = new List<InterviewHarness.GapForm>();
                for (var i = 0; i < run.Turns.Count; i++)
                {
                    var t = run.Turns[i];
                    if (t.Speaker != "agent" || string.IsNullOrWhiteSpace(t.Text))
                    {
                        continue;
                    }
                    if (run.Scenario.Language == "uk")
                    {
                        var informal = DevDialogue.Api.Services.AI.InterviewHarness.FindInformalUk(t.Text);
                        if (informal.Count > 0)
                        {
                            issues.Add(($"\"ти\" form ({string.Join(", ", informal)})", run.FileName, t.Label, t.Text));
                        }
                    }
                    if (t.IsQuestion)
                    {
                        continue;
                    }
                    replies++;
                    void Flag(string kind) => issues.Add((kind, run.FileName, t.Label, t.Text));

                    // Code in ``` is allowed in the long replies only, and is not checked as speech.
                    var hasCode = t.Text.Contains("```");
                    var speech = CodeBlock.Replace(t.Text, " ");
                    var low = speech.ToLowerInvariant();
                    var (minSentences, maxSentences) = SentenceRange(t.Label, t.Score);
                    if (hasCode && minSentences == 0) Flag("code in a short reply");

                    if (StockPhrases.Any(p => Regex.IsMatch(low, $@"(?<!\p{{L}}){Regex.Escape(p)}(?!\p{{L}})"))) Flag("stock phrase");
                    if (t.Label == "evaluation" && ShortOpening(speech) is { } opening && !openings.Add(opening))
                        Flag($"same opening as an earlier reaction ({opening})");
                    if (t.Label == "explanation" && t.Score >= 90 && SplitSentences(speech).FirstOrDefault() is { } first
                        && Verdicts.Concat(["дуже", "чітко", "very well", "very good", "clearly", "correctly"]).Any(p => first.ToLowerInvariant().Contains(p)))
                        Flag("praise at the start of a 90+ explanation");
                    if (t.Label == "evaluation" && InterviewHarness.GapFormOf(speech, gapForms) is { } gap)
                    {
                        if (usedGaps.Count > 0 && (usedGaps[^1] == gap || (usedGaps.Contains(gap) && usedGaps.Distinct().Count() < gapForms.Count)))
                            Flag($"same gap form as an earlier reaction ({gap.Marker})");
                        usedGaps.Add(gap);
                    }
                    if (t.Label == "evaluation" && DevDialogue.Api.Services.AI.InterviewHarness.FindQuestion(speech) is { Count: > 0 } asked)
                        Flag($"question in reaction ({string.Join(", ", asked.Distinct())})");
                    if (t.Label is "evaluation" or "explanation" or "intro_reaction"
                        && InterviewHarness.FindPhrases(speech, Verdicts) is { Count: > 0 } verdicts)
                        Flag($"verdict in {(t.Label == "evaluation" ? "reaction" : t.Label)} ({string.Join(", ", verdicts)})");
                    if (InterviewHarness.FindPhrases(speech, InterviewHarness.ReproachPhrases) is { Count: > 0 } reproach)
                        Flag($"reproach ({string.Join(", ", reproach)})");
                    if (t.Label == "intro_reaction" && Regex.IsMatch(speech, @"[«»""“”]|(?:^|\s)'")) Flag("quotes the candidate in intro reaction");
                    if (t.Label is "evaluation" or "explanation" && Regex.IsMatch(speech, @"(?<!\p{L})(еталон\p{L}*|the reference)(?!\p{L})", RegexOptions.IgnoreCase))
                        Flag("mentions the reference");
                    if (t.Label == "reference" && TalksAboutTheAnswer.Match(speech) is { Success: true } about)
                        Flag($"reference talks about the candidate's answer ({about.Value})");
                    if (t.Label is "reference" or "explanation"
                        && CodeBlock.Replace(t.Text, "```").Split("\n\n").Select(p => p.Trim()).Where(p => p.Length > 0).ToList() is { Count: >= 2 } paragraphs
                        && !paragraphs[^1].StartsWith("```") && SplitSentences(paragraphs[^1]).Count == 1)
                        Flag("one-sentence last paragraph");
                    if (t.Label == "evaluation" && t.Score is >= 40 and <= 89 && InterviewHarness.NeutralReactions.Contains(speech.Trim()))
                        Flag("fallback phrase on a 40-89 answer");
                    if (t.Label == "evaluation" && t.Score >= 60 && InterviewHarness.FindPhrases(speech, InterviewHarness.WrongClaimPhrases) is { Count: > 0 } wrong)
                        Flag($"calls a 60+ answer wrong ({string.Join(", ", wrong)})");
                    if (t.Label is "evaluation" or "explanation" && BareVerdictStart.IsMatch(speech)) Flag("bare verdict at the start");
                    if (InterviewHarness.FindMixedWords(speech) is { Count: > 0 } mixed) Flag($"mixed letters ({string.Join(", ", mixed)})");
                    if (ZiBeforeLatin.IsMatch(speech)) Flag("«зі» before a Latin word");
                    if (SplitSentences(speech).Select(s => ConjunctionStart.IsMatch(s)).Zip(SplitSentences(speech).Select(s => ConjunctionStart.IsMatch(s)).Skip(1)).Any(p => p.First && p.Second))
                        Flag("two sentences in a row start with a conjunction");
                    if (t.Label == "explanation" && speech.Split("\n\n").Select(p => p.Trim()).Where(p => p.Length > 0).ToList() is { Count: >= 2 } expParagraphs
                        && expParagraphs.Any(p => SplitSentences(p).Count == 1))
                        Flag("one-sentence paragraph in explanation");
                    if (t.Label == "explanation" && run.Turns.Take(run.Turns.IndexOf(t)).LastOrDefault(x => x.Label == "evaluation") is { } reaction
                        && SplitSentences(reaction.Text).Intersect(SplitSentences(speech)).FirstOrDefault(s => s.Length > 30) is { } echoed)
                        Flag($"explanation repeats the reaction word for word ({echoed})");
                    if (Farewells.Any(low.Contains)) Flag("farewell");
                    if (Bureaucratese.Any(low.Contains)) Flag("bureaucratese");
                    if (run.Scenario.Language == "uk" && RussianWords.Matches(speech).Select(m => m.Value.ToLowerInvariant()).Distinct().ToList() is { Count: > 0 } russian)
                        Flag($"Russian words ({string.Join(", ", russian)})");
                    if (Regex.IsMatch(speech, @"\*\*|__|`|^\s*[-•*]\s|^\s*\d+[.)]\s|^\s*#", RegexOptions.Multiline)) Flag("markdown/list");
                    if (minSentences == 0 && speech.Trim().Contains('\n')) Flag("paragraphs in a short reply");
                    if (Regex.IsMatch(speech, @"\p{So}|\p{Cs}")) Flag("emoji");
                    if (Regex.IsMatch(speech, @"\d+\s*/\s*100|\d+\s*%|\bбал(и|ів)?\b\s*\d|\d+\s*бал")) Flag("score in text");
                    var sentences = SplitSentences(speech);
                    if (sentences.Count > maxSentences) Flag($"too many sentences ({sentences.Count}, max {maxSentences})");
                    if (sentences.Count < minSentences) Flag($"too few sentences ({sentences.Count}, min {minSentences})");
                    if (sentences.Any(s => WordCount(s) > 28)) Flag("long sentence");
                    // An explanation of a low score may name what was right; that is not praise.
                    if (t.Score is < 50 && t.Label != "explanation" && Praise.Any(p => Regex.IsMatch(low, $@"(?<!\p{{L}}){Regex.Escape(p)}"))) Flag($"praise on weak answer ({t.Score})");
                    if (t.Label == "retry" && Regex.IsMatch(low, "знову|again and again|once again")) Flag("retry says 'again'");
                    if (t.Score.HasValue && Regex.IsMatch(low, @"спробуйте ще|спробуйте написати|спробуйте пояснити|спробуйте розкрити|напишіть ще|try again|another shot|another go|write .* again|answer again"))
                        Flag("asks to retry after scoring");
                    if (WordCount(t.Text) < 3 || Regex.IsMatch(t.Text.Trim(), @"[,:;—–-]$")) Flag("fragment");
                    if (t.Label == "retry" && Regex.Matches(low, @"спробуйте|розкажіть|поясніть|напишіть|try|explain|write|tell me").Count >= 3)
                        Flag("asks twice");

                    foreach (var s in sentences)
                    {
                        var key = Regex.Replace(s.ToLowerInvariant(), @"[^\p{L}\s]", "").Trim();
                        if (WordCount(key) < 3) continue;
                        if (!sentenceUse.TryGetValue(key, out var set)) sentenceUse[key] = set = new HashSet<int>();
                        set.Add(run.Scenario.Index);
                    }
                }
            }

            var repeated = sentenceUse.Where(kv => kv.Value.Count >= 3).OrderByDescending(kv => kv.Value.Count).Take(30).ToList();
            var sb = new StringBuilder();
            sb.AppendLine($"# Style report: {runs.Count} interviews, {replies} interviewer replies (questions from the bank not counted)\n");
            foreach (var g in issues.GroupBy(x => Regex.Replace(x.Kind, @"\(.*\)|^\d+", "").Trim()).OrderByDescending(g => g.Count()))
            {
                sb.AppendLine($"- {g.Key}: {g.Count()}");
            }
            sb.AppendLine($"- sentences repeated in 3+ interviews: {repeated.Count}");
            // The greeting should not sound the same in every interview: its first sentence, counted per language.
            foreach (var lang in runs.GroupBy(r => r.Scenario.Language).OrderBy(g => g.Key))
            {
                var firsts = lang.Select(r => r.Turns.FirstOrDefault(t => t.Label == "greeting")?.Text)
                    .Where(t => !string.IsNullOrWhiteSpace(t))
                    .Select(t => SplitSentences(t!)[0])
                    .GroupBy(s => s).OrderByDescending(g => g.Count()).ToList();
                sb.AppendLine($"- greetings ({lang.Key}): {firsts.Count} different first sentences in {firsts.Sum(g => g.Count())} interviews; " +
                              string.Join(" | ", firsts.Select(g => $"[{g.Count()}] {g.Key}")));
            }
            sb.AppendLine("\n## Repeated sentences\n");
            foreach (var kv in repeated) sb.AppendLine($"- [{kv.Value.Count}] {kv.Key}");
            sb.AppendLine("\n## Flagged replies\n");
            foreach (var x in issues) sb.AppendLine($"- **{x.Kind}** · {x.File} · {x.Label}: {x.Text.Replace("\n", " ")}");
            return sb.ToString();
        }

        private static readonly Regex CodeBlock = new(@"```[\s\S]*?(```|$)");

        /// <summary>How many sentences a reply of this kind may have: the reference answer and the score explanation are longer.</summary>
        /// <remarks>An answer scored next to nothing (nonsense, "I don't know") has little to explain: 2-3 sentences.</remarks>
        private static (int Min, int Max) SentenceRange(string label, int? score) => label switch
        {
            "explanation" when score <= 15 => (2, 3),
            "reference" => (5, 10),
            "explanation" => (3, 6),
            "report summary" => (0, 4),
            _ => (0, 3)
        };

        public static List<string> SplitSentences(string text)
            => Regex.Split(text.Trim(), @"(?<=[.!?…])\s+").Where(s => !string.IsNullOrWhiteSpace(s)).ToList();

        /// <summary>The first sentence of a reply when it is a short confirmation (up to 3 words), lower case, without punctuation.</summary>
        private static string? ShortOpening(string speech)
            => SplitSentences(speech).FirstOrDefault() is { } first && WordCount(first) <= 3
                ? Regex.Replace(first.ToLowerInvariant(), @"[^\p{L}\s]", "").Trim()
                : null;

        private static int WordCount(string s) => Regex.Matches(s, @"\p{L}+").Count;
    }
}
