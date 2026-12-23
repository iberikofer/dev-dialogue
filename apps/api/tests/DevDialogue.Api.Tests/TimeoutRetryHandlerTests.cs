using System.Net;
using Xunit;

namespace DevDialogue.Api.Tests;

public class TimeoutRetryHandlerTests
{
    /// <summary>Hangs on the first <c>hangs</c> requests, then answers.</summary>
    private sealed class HangingHandler(int hangs) : HttpMessageHandler
    {
        public int Calls { get; private set; }

        protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
        {
            Calls++;
            if (Calls <= hangs)
            {
                await Task.Delay(Timeout.Infinite, cancellationToken);
            }
            return new HttpResponseMessage(HttpStatusCode.OK) { Content = new StringContent("{}") };
        }
    }

    [Fact]
    public async Task HungRequest_IsLogged_AndSentAgain()
    {
        var inner = new HangingHandler(hangs: 1);
        var log = new List<string>();
        using var http = new HttpClient(new TimeoutRetryHandler(TimeSpan.FromMilliseconds(200), 2, log.Add, inner));

        using var response = await http.PostAsync("http://ollama/api/chat", new StringContent("{\"a\":1}"));

        Assert.Equal(HttpStatusCode.OK, response.StatusCode);
        Assert.Equal(2, inner.Calls);
        Assert.Single(log, l => l.StartsWith("TIMEOUT") && l.Contains("attempt 1 of 2"));
    }

    [Fact]
    public async Task RequestHungEveryTime_FailsWithTimeout()
    {
        var log = new List<string>();
        using var http = new HttpClient(new TimeoutRetryHandler(TimeSpan.FromMilliseconds(100), 2, log.Add, new HangingHandler(hangs: 9)));

        await Assert.ThrowsAsync<TimeoutException>(() => http.PostAsync("http://ollama/api/chat", new StringContent("{}")));
        Assert.Equal(2, log.Count);
    }
}
