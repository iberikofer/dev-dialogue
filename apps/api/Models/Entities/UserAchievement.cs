using System.ComponentModel.DataAnnotations.Schema;

namespace DevDialogue.Api.Models.Entities;

[Table("user_achievements", Schema = "public")]
public class UserAchievement
{
    [Column("user_id")]
    public Guid UserId { get; set; }

    [Column("achievement_id")]
    public string AchievementId { get; set; } = string.Empty;

    [Column("unlocked_at")]
    public DateTime UnlockedAt { get; set; } = DateTime.UtcNow;

    public User? User { get; set; }
}

