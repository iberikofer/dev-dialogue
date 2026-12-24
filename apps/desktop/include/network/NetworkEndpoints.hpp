#pragma once

#include <QString>

namespace devdialogue::network::endpoints {

namespace api {
inline const QString HealthPing = "/api/health/ping";
inline const QString Health = "/health";
inline const QString HealthDbMode = "/api/health/db-mode";
inline const QString HealthAiMode = "/api/health/ai-mode";
inline const QString HealthDebugInfo = "/api/health/debug-info";
inline const QString HealthLocalModel = "/api/health/local-model";
inline const QString HealthLocalModelDownload = "/api/health/local-model/download";
inline const QString HealthLocalModelSelect = "/api/health/local-model/select";
inline const QString HealthLocalModelDelete = "/api/health/local-model/delete";
inline const QString HealthLocalModelPreload = "/api/health/local-model/preload";
inline const QString HealthLocalModelUnload = "/api/health/local-model/unload";
inline const QString Profile = "/api/profile";
inline const QString ProfileAnalyze = "/api/profile/analyze";
inline const QString ProfileAdaptiveMode = "/api/profile/adaptive-mode";
inline const QString PreparationAnalyze = "/api/preparation/analyze";
inline const QString StudyPlanChat = "/api/study-plan/chat";
inline const QString TrainingGenerate = "/api/training/generate";
inline const QString TrainingCaseFromQuestion = "/api/training/case-from-question";
inline const QString QuizEvaluate = "/api/quiz/evaluate";
inline const QString HealthServicesEnsure = "/api/health/services/ensure";
inline const QString HealthServicesRestart = "/api/health/services/restart";
inline const QString AuthMe = "/api/auth/me";
inline const QString AuthProfile = "/api/auth/profile";
inline const QString Leaderboard = "/api/leaderboard";
inline const QString AchievementsStats = "/api/achievements/stats";
inline const QString AchievementsSync = "/api/achievements/sync";
inline const QString Options = "/api/options";

inline const QString Interviews = "/api/interviews";
inline const QString InterviewStats = "/api/interviews/stats";
inline QString interviewById(const QString& id) { return "/api/interviews/" + id; }
inline QString interviewMessage(const QString& id) { return "/api/interviews/" + id + "/message"; }
inline QString interviewComplete(const QString& id) { return "/api/interviews/" + id + "/complete"; }

inline const QString AdminQuestions = "/api/admin/questions";
inline QString adminQuestionById(const QString& id) { return "/api/admin/questions/" + id; }
} // namespace api

namespace supabase {
inline const QString Token = "/auth/v1/token";
inline const QString PasswordToken = "/auth/v1/token?grant_type=password";
inline const QString RefreshToken = "/auth/v1/token?grant_type=refresh_token";
inline const QString Signup = "/auth/v1/signup";
inline const QString Logout = "/auth/v1/logout";
} // namespace supabase

// Export symbols into endpoints namespace as well
using namespace api;
using namespace supabase;

} // namespace devdialogue::network::endpoints

namespace devdialogue {
namespace endpoints = network::endpoints;
}
