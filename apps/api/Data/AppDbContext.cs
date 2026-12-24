using DevDialogue.Api.Models.Entities;
using DevDialogue.Models;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Storage.ValueConversion;

namespace DevDialogue.Api.Data;

public class AppDbContext : DbContext
{
    public AppDbContext(DbContextOptions<AppDbContext> options) : base(options)
    {
    }

    public DbSet<User> Users => Set<User>();
    public DbSet<Interview> Interviews => Set<Interview>();
    public DbSet<QuestionBank> QuestionsBank => Set<QuestionBank>();
    public DbSet<UserAchievement> UserAchievements => Set<UserAchievement>();

    // Legacy table for backwards compatibility
    public DbSet<Question> Questions => Set<Question>();

    // Every time in the database is UTC, but SQLite keeps no mark of that: without the mark the JSON has no «Z»
    // and the app shows UTC as if it were local time.
    protected override void ConfigureConventions(ModelConfigurationBuilder configurationBuilder)
        => configurationBuilder.Properties<DateTime>().HaveConversion<UtcConverter>();

    private sealed class UtcConverter() : ValueConverter<DateTime, DateTime>(
        value => value,
        value => DateTime.SpecifyKind(value, DateTimeKind.Utc));

    protected override void OnModelCreating(ModelBuilder modelBuilder)
    {
        base.OnModelCreating(modelBuilder);

        // Users mapping
        modelBuilder.Entity<User>(entity =>
        {
            entity.ToTable("users", "public");
            entity.HasKey(u => u.Id);
            entity.Property(u => u.Email).IsRequired();
            entity.Property(u => u.Role).HasDefaultValue("user");
            entity.Property(u => u.LeaderboardOptIn).HasDefaultValue(false);
            entity.Property(u => u.DailyInterviewsCount).HasDefaultValue(0);
            entity.Property(u => u.QuizCurrentStreak).HasDefaultValue(0);
            entity.Property(u => u.QuizBestStreak).HasDefaultValue(0);
            entity.Property(u => u.QuizTotalAnswers).HasDefaultValue(0);
        });

        // UserAchievements mapping
        modelBuilder.Entity<UserAchievement>(entity =>
        {
            entity.ToTable("user_achievements", "public");
            entity.HasKey(a => new { a.UserId, a.AchievementId });
            entity.Property(a => a.AchievementId).HasMaxLength(64).IsRequired();
            entity.HasIndex(a => a.AchievementId).HasDatabaseName("idx_user_achievements_id");

            entity.HasOne(a => a.User)
                  .WithMany(u => u.Achievements)
                  .HasForeignKey(a => a.UserId)
                  .OnDelete(DeleteBehavior.Cascade);
        });

        // Interviews mapping
        modelBuilder.Entity<Interview>(entity =>
        {
            entity.ToTable("interviews", "public");
            entity.HasKey(i => i.Id);
            entity.Property(i => i.Transcript).HasColumnType("jsonb").HasDefaultValue("[]");
            entity.Property(i => i.Feedback).HasColumnType("jsonb");
            entity.Property(i => i.Language).HasDefaultValue("uk");
            entity.Property(i => i.Stage).HasDefaultValue("hard_skills");
            entity.Property(i => i.Status).HasDefaultValue("active");
            entity.Property(i => i.AdaptiveMode).HasDefaultValue(false);

            entity.HasOne(i => i.User)
                  .WithMany(u => u.Interviews)
                  .HasForeignKey(i => i.UserId)
                  .OnDelete(DeleteBehavior.Cascade);

            entity.HasIndex(i => i.UserId).HasDatabaseName("idx_interviews_user_id");
            entity.HasIndex(i => i.CreatedAt).HasDatabaseName("idx_interviews_created_at");
            entity.HasIndex(i => new { i.Status, i.Direction, i.Level, i.Score })
                  .HasDatabaseName("idx_interviews_leaderboard");
        });

        // QuestionsBank mapping
        modelBuilder.Entity<QuestionBank>(entity =>
        {
            entity.ToTable("questions_bank", "public");
            entity.HasKey(q => q.Id);
            entity.Property(q => q.IsActive).HasDefaultValue(true);

            entity.HasOne(q => q.Creator)
                  .WithMany()
                  .HasForeignKey(q => q.CreatedBy)
                  .OnDelete(DeleteBehavior.SetNull);

            entity.HasIndex(q => new { q.Direction, q.Level }).HasDatabaseName("idx_questions_direction_level");
        });

        // Exclude legacy questions table from migrations
        modelBuilder.Entity<Question>(e =>
        {
            e.ToTable("questions", "public", t => t.ExcludeFromMigrations());
            e.Property(q => q.Id).HasColumnName("id");
            e.Property(q => q.Content).HasColumnName("question_text");
            e.Property(q => q.ExpectedAnswer).HasColumnName("answer_text");
            e.Property(q => q.Category).HasColumnName("category");
            e.Property(q => q.DifficultyLevel).HasColumnName("difficulty_level");
            e.Property(q => q.Role).HasColumnName("role");
            e.Property(q => q.Level).HasColumnName("level");
            e.Property(q => q.Language).HasColumnName("language");
            e.Property(q => q.Framework).HasColumnName("framework");
        });
    }
}