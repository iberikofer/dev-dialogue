using DevDialogue.Api.Services.AI;

namespace DevDialogue.Api.Tests;

public class QuestionBankSelectorTests
{
    [Theory]
    [InlineData("Як працює Virtual DOM?", true, true)]
    [InlineData("How does the Virtual DOM work?", true, false)]
    [InlineData("How does the Virtual DOM work?", false, true)]
    [InlineData("Як працює Virtual DOM?", false, false)]
    public void IsInLanguage_UsesTheScript(string text, bool isUk, bool expected)
    {
        Assert.Equal(expected, QuestionBankSelector.IsInLanguage(text, isUk));
    }

    [Fact]
    public void PreferBySkills_KeepsKnownAndDropsUnknown()
    {
        var pool = new List<string> { "React hooks", "Vue reactivity", "CSS grid" };

        Assert.Equal(["React hooks"], QuestionBankSelector.PreferBySkills(pool, s => s, ["hooks"], null));
        Assert.Equal(["React hooks", "CSS grid"], QuestionBankSelector.PreferBySkills(pool, s => s, null, ["Vue"]));
        Assert.Equal(pool, QuestionBankSelector.PreferBySkills(pool, s => s, null, null));
    }

    [Fact]
    public void PreferBySkills_NeverEmptiesThePool()
    {
        var pool = new List<string> { "Vue reactivity" };

        Assert.Equal(pool, QuestionBankSelector.PreferBySkills(pool, s => s, ["Angular"], ["Vue"]));
    }

    [Theory]
    [InlineData("frontend")]
    [InlineData("backend")]
    [InlineData("devops")]
    [InlineData("qa")]
    [InlineData("pm")]
    public async Task EnglishFallback_HasFiveDistinctQuestionsPerDirection(string direction)
    {
        var asked = new List<string>();
        for (var i = 0; i < 5; i++)
        {
            var q = await QuestionBankSelector.PickNextQuestionAsync(null, direction, "junior", "en", null, asked, i);
            Assert.DoesNotContain(q.QuestionText, asked);
            asked.Add(q.QuestionText);
        }
    }
}
