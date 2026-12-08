using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;

namespace DevDialogue.Api.Controllers;

[ApiController]
[Route("api/[controller]")]
[Authorize]
public class ProfileController : ControllerBase
{
    public sealed record AnalyzeProfileRequestDto(string Paragraph, string? Language = "uk");
    public sealed record AdaptiveModeRequestDto(bool Enabled);

    private readonly UserProfileService _profileService;
    private readonly ILogger<ProfileController> _logger;

    public ProfileController(UserProfileService profileService, ILogger<ProfileController> logger)
    {
        _profileService = profileService;
        _logger = logger;
    }

    [HttpGet]
    public ActionResult<UserProfileDto> GetProfile()
    {
        return Ok(_profileService.GetProfile());
    }

    [HttpPost("analyze")]
    public async Task<ActionResult<UserProfileDto>> AnalyzeProfile(
        [FromBody] AnalyzeProfileRequestDto request,
        CancellationToken cancellationToken)
    {
        var paragraph = (request?.Paragraph ?? string.Empty).Trim();
        if (paragraph.Length < 10)
        {
            return BadRequest(new
            {
                error = "Опишіть себе детальніше (щонайменше 10 символів).",
                code = "PARAGRAPH_TOO_SHORT"
            });
        }

        try
        {
            var result = await _profileService.AnalyzeAndSaveAsync(paragraph, request?.Language ?? "uk", cancellationToken);
            return Ok(result);
        }
        catch (HttpRequestException ex)
        {
            _logger.LogWarning(ex, "Ollama unavailable during profile analysis.");
            return StatusCode(StatusCodes.Status503ServiceUnavailable, new
            {
                error = "Локальна модель зараз недоступна. Переконайтеся, що вона активна.",
                code = "MODEL_UNAVAILABLE"
            });
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Failed to analyze user profile.");
            return StatusCode(StatusCodes.Status500InternalServerError, new
            {
                error = ex.Message,
                code = "PROFILE_ANALYSIS_FAILED"
            });
        }
    }

    [HttpPut]
    public ActionResult<UserProfileDto> SaveManualProfile([FromBody] UserProfileDto input)
    {
        if (input == null)
        {
            return BadRequest(new { error = "Profile payload is required." });
        }
        var saved = _profileService.SaveManualProfile(input);
        return Ok(saved);
    }

    [HttpPost("adaptive-mode")]
    public ActionResult<UserProfileDto> SetAdaptiveMode([FromBody] AdaptiveModeRequestDto request)
    {
        var current = _profileService.GetProfile();
        if (request.Enabled && !current.HasProfile)
        {
            return BadRequest(new
            {
                error = "Спочатку налаштуйте профіль користувача через локальну модель.",
                code = "PROFILE_REQUIRED"
            });
        }

        var updated = _profileService.SetAdaptiveMode(request.Enabled);
        return Ok(updated);
    }
}
