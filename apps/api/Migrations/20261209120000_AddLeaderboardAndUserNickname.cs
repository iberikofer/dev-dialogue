using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace DevDialogue.Api.Migrations
{
    /// <inheritdoc />
    public partial class AddLeaderboardAndUserNickname : Migration
    {
        /// <inheritdoc />
        protected override void Up(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.AddColumn<string>(
                name: "nickname",
                schema: "public",
                table: "users",
                type: "text",
                maxLength: 20,
                nullable: true);

            migrationBuilder.AddColumn<bool>(
                name: "leaderboard_opt_in",
                schema: "public",
                table: "users",
                type: "boolean",
                nullable: false,
                defaultValue: false);

            migrationBuilder.CreateIndex(
                name: "idx_interviews_leaderboard",
                schema: "public",
                table: "interviews",
                columns: new[] { "status", "direction", "level", "score" });

            if (ActiveProvider == "Npgsql.EntityFrameworkCore.PostgreSQL")
            {
                migrationBuilder.Sql(
                    "CREATE UNIQUE INDEX IF NOT EXISTS \"idx_users_nickname_lower\" " +
                    "ON \"public\".\"users\" (lower(\"nickname\")) " +
                    "WHERE \"nickname\" IS NOT NULL;");
            }
            else if (ActiveProvider == "Microsoft.EntityFrameworkCore.Sqlite")
            {
                migrationBuilder.Sql(
                    "CREATE UNIQUE INDEX IF NOT EXISTS \"idx_users_nickname_lower\" " +
                    "ON \"users\" (lower(\"nickname\")) " +
                    "WHERE \"nickname\" IS NOT NULL;");
            }
        }

        /// <inheritdoc />
        protected override void Down(MigrationBuilder migrationBuilder)
        {
            if (ActiveProvider == "Npgsql.EntityFrameworkCore.PostgreSQL")
            {
                migrationBuilder.Sql("DROP INDEX IF EXISTS \"public\".\"idx_users_nickname_lower\";");
            }
            else if (ActiveProvider == "Microsoft.EntityFrameworkCore.Sqlite")
            {
                migrationBuilder.Sql("DROP INDEX IF EXISTS \"idx_users_nickname_lower\";");
            }

            migrationBuilder.DropIndex(
                name: "idx_interviews_leaderboard",
                schema: "public",
                table: "interviews");

            migrationBuilder.DropColumn(
                name: "leaderboard_opt_in",
                schema: "public",
                table: "users");

            migrationBuilder.DropColumn(
                name: "nickname",
                schema: "public",
                table: "users");
        }
    }
}
