using DevDialogue.Api.Data;
using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;

namespace DevDialogue.Api.Controllers;

[ApiController]
[Route("[controller]")]
public class HealthController : ControllerBase
{
    [HttpGet]
    [AllowAnonymous]
    [Route("/health")]
    [Route("/api/health/ping")]
    public IActionResult GetHealth()
    {
        return Ok(new
        {
            status = "healthy",
            service = "dev-dialogue-api",
            timestamp = DateTime.UtcNow
        });
    }

    [HttpGet]
    [AllowAnonymous]
    [Route("/api/health/db")]
    public async Task<IActionResult> CheckDatabase(
        [FromServices] AppDbContext db,
        [FromServices] ILogger<HealthController> logger)
    {
        try
        {
            var canConnect = await db.Database.CanConnectAsync();
            return canConnect
                ? Ok(new
                {
                    status = "DB connected",
                    database = db.Database.ProviderName,
                    timestamp = DateTime.UtcNow
                })
                : StatusCode(500, new { status = "DB connection failed" });
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Database health check failed.");
            return StatusCode(500, new { status = "DB error" });
        }
    }

    [HttpGet]
    [Route("/api/health/local-model")]
    public async Task<ActionResult<LocalModelStatusDto>> GetLocalModelStatus(
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        var baseStatus = await modelManager.GetStatusAsync(cancellationToken, autoStartOllama: true);
        var avatarStatus = avatarSpeech.Get3DServersStatus();
        if (!avatarStatus.Http8080Running || !avatarStatus.Tts8085Running)
        {
            avatarStatus = await avatarSpeech.Ensure3DServersRunningAsync(forceRestart: false, cancellationToken);
        }

        var full = baseStatus with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        };
        return Ok(full);
    }

    [HttpPost]
    [Route("/api/health/services/ensure")]
    public async Task<ActionResult<LocalModelStatusDto>> EnsureServicesRunning(
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        _ = modelManager.EnsureSttAutoReadyAsync();
        await modelManager.EnsureReadyForInterviewAsync(cancellationToken);
        var avatarStatus = await avatarSpeech.Ensure3DServersRunningAsync(forceRestart: false, cancellationToken);
        var baseStatus = await modelManager.GetStatusAsync(cancellationToken, autoStartOllama: true);

        return Ok(baseStatus with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        });
    }

    public sealed record ServiceRestartRequestDto(string? Target = "all");

    [HttpPost]
    [Route("/api/health/services/restart")]
    public async Task<ActionResult<LocalModelStatusDto>> RestartServices(
        [FromBody] ServiceRestartRequestDto? request,
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        var target = (request?.Target ?? "all").Trim().ToLowerInvariant();

        if (target is "all" or "avatar" or "3d")
        {
            await avatarSpeech.Ensure3DServersRunningAsync(forceRestart: true, cancellationToken);
        }

        if (target is "all" or "models" or "ollama")
        {
            await modelManager.RestartOllamaAsync(cancellationToken);
        }

        if (target is "all" or "models" or "stt")
        {
            await sttService.EnsureReadyAsync(forceReload: true, cancellationToken);
        }

        var avatarStatus = avatarSpeech.Get3DServersStatus();
        var baseStatus = await modelManager.GetStatusAsync(cancellationToken, autoStartOllama: true);

        return Ok(baseStatus with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        });
    }

    public sealed record AiModeSwitchRequestDto(string? Provider = null, bool? BypassLocalModels = null);

    [HttpGet]
    [Route("/api/health/ai-mode")]
    public IActionResult GetAiMode([FromServices] AiRuntimeModeState aiMode)
    {
        return Ok(new
        {
            provider = aiMode.Provider,
            model = aiMode.ActiveModel,
            baseUrl = aiMode.CloudBaseUrl,
            hasApiKey = aiMode.HasCloudApiKey,
            bypassLocalModels = aiMode.BypassLocalModels,
            required = aiMode.IsLocalModelRequired,
            ollamaUrl = aiMode.OllamaUrl
        });
    }

    [HttpPost]
    [Route("/api/health/ai-mode")]
    public async Task<ActionResult<LocalModelStatusDto>> SwitchAiMode(
        [FromBody] AiModeSwitchRequestDto? request,
        [FromServices] AiRuntimeModeState aiMode,
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        aiMode.Update(request?.Provider, request?.BypassLocalModels);

        var avatarStatus = avatarSpeech.Get3DServersStatus();
        var baseStatus = await modelManager.GetStatusAsync(
            cancellationToken,
            autoStartOllama: modelManager.IsLocalModelRequired);

        return Ok(baseStatus with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        });
    }

    public sealed record LocalModelTargetRequestDto(string? Model = null);

    [HttpPost]
    [Route("/api/health/local-model/download")]
    public async Task<ActionResult<LocalModelStatusDto>> StartLocalModelDownload(
        [FromBody] LocalModelTargetRequestDto? request,
        [FromServices] LocalModelManager modelManager,
        CancellationToken cancellationToken)
    {
        var status = await modelManager.StartDownloadAsync(cancellationToken, request?.Model);
        return Accepted(status);
    }

    [HttpPost]
    [Route("/api/health/local-model/select")]
    public async Task<ActionResult<LocalModelStatusDto>> SelectLocalModel(
        [FromBody] LocalModelTargetRequestDto? request,
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        var status = await modelManager.SelectModelAsync(request?.Model ?? string.Empty, cancellationToken);
        var avatarStatus = avatarSpeech.Get3DServersStatus();
        return Accepted(status with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        });
    }

    [HttpPost]
    [Route("/api/health/local-model/preload")]
    public async Task<ActionResult<LocalModelStatusDto>> PreloadLocalModel(
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        var status = await modelManager.StartPreloadAsync(cancellationToken);
        var avatarStatus = avatarSpeech.Get3DServersStatus();
        return Accepted(status with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        });
    }

    [HttpPost]
    [Route("/api/health/local-model/delete")]
    public async Task<ActionResult<LocalModelStatusDto>> DeleteLocalModel(
        [FromBody] LocalModelTargetRequestDto? request,
        [FromServices] LocalModelManager modelManager,
        [FromServices] AvatarSpeechService avatarSpeech,
        [FromServices] ParakeetSpeechToTextService sttService,
        CancellationToken cancellationToken)
    {
        var status = await modelManager.DeleteModelAsync(request?.Model ?? string.Empty, cancellationToken);
        var avatarStatus = avatarSpeech.Get3DServersStatus();
        return Ok(status with
        {
            AvatarServerReady = avatarStatus.Ready,
            AvatarHttp8080Running = avatarStatus.Http8080Running,
            AvatarTts8085Running = avatarStatus.Tts8085Running,
            RhubarbAvailable = avatarStatus.RhubarbAvailable,
            AvatarStatusText = avatarStatus.StatusText,
            SttModelReady = sttService.IsModelAvailable,
            SttModelInitialized = sttService.IsInitialized,
            SttModelName = sttService.ModelName
        });
    }

    [HttpPost]
    [Route("/api/health/local-model/unload")]
    public async Task<IActionResult> UnloadLocalModel(
        [FromServices] LocalModelManager modelManager,
        CancellationToken cancellationToken)
    {
        await modelManager.UnloadModelAsync(cancellationToken);
        return Ok(new { unloaded = true });
    }
}
