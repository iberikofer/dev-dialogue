-- Backwards-compatible migration for Supabase (PostgreSQL)
-- Apply manually in Supabase SQL Editor or via: dotnet ef database update

ALTER TABLE public.users
    ADD COLUMN IF NOT EXISTS nickname text NULL,
    ADD COLUMN IF NOT EXISTS leaderboard_opt_in boolean NOT NULL DEFAULT false;

CREATE UNIQUE INDEX IF NOT EXISTS idx_users_nickname_lower
    ON public.users (lower(nickname))
    WHERE nickname IS NOT NULL;

CREATE INDEX IF NOT EXISTS idx_interviews_leaderboard
    ON public.interviews (status, direction, level, score);

-- Optional: record EF Core migration id if using __EFMigrationsHistory
INSERT INTO "__EFMigrationsHistory" ("MigrationId", "ProductVersion")
VALUES ('20261209120000_AddLeaderboardAndUserNickname', '9.0.1')
ON CONFLICT ("MigrationId") DO NOTHING;
