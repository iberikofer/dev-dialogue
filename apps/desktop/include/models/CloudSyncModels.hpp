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
    Failed
};

inline QString cloudSyncStatusToString(CloudSyncStatus status) {
    switch (status) {
    case CloudSyncStatus::Synced:
        return QStringLiteral("synced");
    case CloudSyncStatus::Failed:
        return QStringLiteral("failed");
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

inline void to_json(nlohmann::json& j, const SyncInterviewRequest& r) {
    j = nlohmann::json{
        {"clientInterviewId", r.clientInterviewId},
        {"direction", r.direction},
        {"level", r.level},
        {"language", r.language},
        {"stage", r.stage},
        {"score", r.score},
        {"questionCount", r.questionCount},
        {"startedAt", r.startedAt},
        {"completedAt", r.completedAt},
        {"transcript", r.transcript},
        {"feedback", r.feedback}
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
