namespace DevDialogue.Api.Models.Dtos;

public record AuthMeDto(
    Guid Id,
    string Email,
    string? FullName,
    string? Nickname,
    string? AvatarUrl,
    string Role,
    bool LeaderboardOptIn
);

public record UpdateProfileDto(
    string? Nickname,
    bool LeaderboardOptIn
);

public record UserProfileDto(
    Guid Id,
    string Email,
    string? FullName,
    string? Nickname,
    string? AvatarUrl,
    string Role,
    bool LeaderboardOptIn,
    int DailyInterviewsCount,
    DateOnly? LastInterviewDate,
    DateTime CreatedAt
);
