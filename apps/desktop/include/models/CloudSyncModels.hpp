#pragma once

#include <QString>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "models/ApiContracts.hpp"

namespace devdialogue::models {

enum class CloudSyncStatus {
    Pending = 0,
    Synced,
    Failed,
    NotEligible
};

inline QString cloudSyncStatusToString(CloudSyncStatus status) {
    switch (status) {
    case CloudSyncStatus::Synced:
        return QStringLiteral("synced");
    case CloudSyncStatus::Failed:
        return QStringLiteral("failed");
    case CloudSyncStatus::NotEligible:
        return QStringLiteral("not_eligible");
    case CloudSyncStatus::Pending:
    default:
        return QStringLiteral("pending");
    }
}

inline CloudSyncStatus cloudSyncStatusFromString(const QString& raw) {
    if (raw == QLatin1String("synced")) {
        return CloudSyncStatus::Synced;
    }
    if (raw == QLatin1String("failed")) {
        return CloudSyncStatus::Failed;
    }
    if (raw == QLatin1String("not_eligible")) {
        return CloudSyncStatus::NotEligible;
    }
    return CloudSyncStatus::Pending;
}

struct SyncInterviewRequest {
    std::string clientInterviewId;
    InterviewDirection direction{InterviewDirection::Frontend};
    InterviewLevel level{InterviewLevel::Junior};
    InterviewLanguage language{InterviewLanguage::Uk};
    InterviewStage stage{InterviewStage::HardSkills};
    int score{0};
    int questionCount{1};
    std::string startedAt;
    std::string completedAt;
    std::vector<InterviewMessage> transcript;
    InterviewFeedbackReport feedback;
};

struct SyncInterviewResponse {
    std::string interviewId;
    bool alreadySynced{false};
};

struct CloudSyncQueueItem {
    QString clientInterviewId;
    QString userId;
    CloudSyncStatus status{CloudSyncStatus::Pending};
    QString cloudId;
    int retryCount{0};
    QString nextRetryAtIso;
    QString lastError;
    QString updatedAtIso;
    SyncInterviewRequest payload;
};

inline std::string syncDirectionToString(InterviewDirection d) {
    switch (d) {
    case InterviewDirection::Backend: return "backend";
    case InterviewDirection::DevOps: return "devops";
    case InterviewDirection::Pm: return "pm";
    case InterviewDirection::Qa: return "qa";
    case InterviewDirection::Frontend:
    default:
        return "frontend";
    }
}

inline std::string syncLevelToString(InterviewLevel l) {
    switch (l) {
    case InterviewLevel::Middle: return "middle";
    case InterviewLevel::Senior: return "senior";
    case InterviewLevel::Trainee:
    case InterviewLevel::Junior:
    default:
        // Server SupportedOptions allows junior/middle/senior; map trainee -> junior for cloud sync only.
        return "junior";
    }
}

inline std::string syncLanguageToString(InterviewLanguage l) {
    return l == InterviewLanguage::En ? "en" : "uk";
}

inline std::string syncStageToString(InterviewStage s) {
    switch (s) {
    case InterviewStage::SoftSkills: return "soft_skills";
    case InterviewStage::English: return "english";
    case InterviewStage::HardSkills:
    default:
        return "hard_skills";
    }
}

inline nlohmann::json syncFeedbackToJson(const InterviewFeedbackReport& r, int clampedScore) {
    nlohmann::json questionScoresArr = nlohmann::json::array();
    for (const auto& q : r.questionScores) {
        questionScoresArr.push_back({
            {"question", q.question},
            {"score", std::clamp(q.score, 0, 100)},
            {"comment", q.comment},
            {"response_seconds", std::max(0, q.responseSeconds)},
            {"user_answer", q.userAnswer},
            {"criteria", q.criteria}
        });
    }
    return nlohmann::json{
        {"summary", r.summary},
        {"score", clampedScore},
        {"strengths", r.strengths},
        {"weaknesses", r.weaknesses},
        {"recommendations", r.recommendations},
        {"question_scores", std::move(questionScoresArr)},
        {"average_response_seconds", std::max(0, r.averageResponseSeconds)},
        {"total_duration_seconds", std::max(0, r.totalDurationSeconds)},
        {"timing_analysis", r.timingAnalysis}
    };
}

inline void to_json(nlohmann::json& j, const SyncInterviewRequest& r) {
    const int clampedScore = std::clamp(r.score, 0, 100);
    const int clampedQuestions = std::clamp(r.questionCount, 1, 50);
    j = nlohmann::json{
        {"clientInterviewId", r.clientInterviewId},
        {"direction", syncDirectionToString(r.direction)},
        {"level", syncLevelToString(r.level)},
        {"language", syncLanguageToString(r.language)},
        {"stage", syncStageToString(r.stage)},
        {"score", clampedScore},
        {"questionCount", clampedQuestions},
        {"startedAt", r.startedAt},
        {"completedAt", r.completedAt},
        {"transcript", r.transcript},
        {"feedback", syncFeedbackToJson(r.feedback, clampedScore)}
    };
}

inline void from_json(const nlohmann::json& j, SyncInterviewRequest& r) {
    if (j.contains("clientInterviewId") && j["clientInterviewId"].is_string()) {
        j.at("clientInterviewId").get_to(r.clientInterviewId);
    }
    if (j.contains("direction")) j.at("direction").get_to(r.direction);
    if (j.contains("level")) j.at("level").get_to(r.level);
    if (j.contains("language")) j.at("language").get_to(r.language);
    if (j.contains("stage")) j.at("stage").get_to(r.stage);
    if (j.contains("score") && j["score"].is_number_integer()) {
        j.at("score").get_to(r.score);
    }
    if (j.contains("questionCount") && j["questionCount"].is_number_integer()) {
        j.at("questionCount").get_to(r.questionCount);
    }
    if (j.contains("startedAt") && j["startedAt"].is_string()) {
        j.at("startedAt").get_to(r.startedAt);
    }
    if (j.contains("completedAt") && j["completedAt"].is_string()) {
        j.at("completedAt").get_to(r.completedAt);
    }
    if (j.contains("transcript") && j["transcript"].is_array()) {
        j.at("transcript").get_to(r.transcript);
    }
    if (j.contains("feedback") && j["feedback"].is_object()) {
        j.at("feedback").get_to(r.feedback);
    }
}

inline void to_json(nlohmann::json& j, const SyncInterviewResponse& r) {
    j = nlohmann::json{
        {"interviewId", r.interviewId},
        {"alreadySynced", r.alreadySynced}
    };
}

inline void from_json(const nlohmann::json& j, SyncInterviewResponse& r) {
    if (j.contains("interviewId") && j["interviewId"].is_string()) {
        j.at("interviewId").get_to(r.interviewId);
    }
    if (j.contains("alreadySynced") && j["alreadySynced"].is_boolean()) {
        j.at("alreadySynced").get_to(r.alreadySynced);
    }
}

} // namespace devdialogue::models
