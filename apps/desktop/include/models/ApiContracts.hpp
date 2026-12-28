#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cctype>

namespace devdialogue::models {

// ==========================================
// Strongly-Typed Enums with Unknown = 0
// ==========================================

enum class UserRole {
    Unknown = 0,
    User,
    Admin
};

enum class InterviewDirection {
    Unknown = 0,
    Frontend,
    Backend,
    DevOps,
    Pm,
    Qa
};

enum class InterviewLevel {
    Unknown = 0,
    Trainee,
    Junior,
    Middle,
    Senior
};

enum class InterviewLanguage {
    Unknown = 0,
    Uk,
    En
};

enum class InterviewStage {
    Unknown = 0,
    HardSkills,
    SoftSkills,
    English
};

enum class InterviewStatus {
    Unknown = 0,
    Active,
    Completed,
    Abandoned
};

// ==========================================
// DTOs & Domain Entities
// ==========================================

struct UserProfile {
    std::string id;
    std::string email;
    std::optional<std::string> fullName;
    std::optional<std::string> nickname;
    std::optional<std::string> avatarUrl;
    UserRole role{UserRole::User};
    bool leaderboardOptIn{false};
    int dailyInterviewsCount{0};
    std::optional<std::string> lastInterviewDate;
    std::string createdAt;
};

struct AuthMeResponse {
    std::string id;
    std::string email;
    std::optional<std::string> fullName;
    std::optional<std::string> nickname;
    std::optional<std::string> avatarUrl;
    UserRole role{UserRole::User};
    bool leaderboardOptIn{false};
};

struct UpdateCloudProfileRequest {
    std::optional<std::string> nickname;
    bool leaderboardOptIn{false};
};

struct InterviewMessage {
    std::string role; // "system" | "assistant" | "user"
    std::string content;
    std::string timestamp;
};

struct QuestionScoreItem {
    std::string question;
    int score{0};
    std::string comment;
    int responseSeconds{0};
    std::string userAnswer;
    std::unordered_map<std::string, int> criteria;
};

struct RecommendationItem {
    std::string topic;
    std::string resource;
};

struct InterviewFeedbackReport {
    std::string summary;
    int score{0};
    std::vector<std::string> strengths;
    std::vector<std::string> weaknesses;
    std::vector<RecommendationItem> recommendations;
    std::vector<QuestionScoreItem> questionScores;
    int averageResponseSeconds{0};
    int totalDurationSeconds{0};
    std::string timingAnalysis;
};

struct InterviewSummary {
    std::string id;
    std::string userId;
    InterviewDirection direction{InterviewDirection::Frontend};
    InterviewLevel level{InterviewLevel::Junior};
    InterviewLanguage language{InterviewLanguage::Uk};
    InterviewStage stage{InterviewStage::HardSkills};
    InterviewStatus status{InterviewStatus::Active};
    std::optional<int> score;
    int questionCount{0};
    std::string createdAt;
    std::string updatedAt;
    bool adaptiveMode{false};
    bool isArchived{false};
    std::string archivedAt;
};

struct InterviewDetail : public InterviewSummary {
    std::vector<InterviewMessage> transcript;
    std::optional<InterviewFeedbackReport> feedback;
    // Progress of a server-run session; empty when the server does not track it.
    std::optional<int> questionNumber;
    std::optional<int> totalQuestions;
    std::optional<int> answeredQuestions;
    bool awaitingNextAction{false};
    std::vector<std::string> suggestedActions;
};

struct CreateInterviewRequest {
    InterviewDirection direction{InterviewDirection::Frontend};
    InterviewLevel level{InterviewLevel::Junior};
    InterviewLanguage language{InterviewLanguage::Uk};
    std::string studyPlanContext;
};

struct AvatarUiCommand {
    std::string action;
    std::string target;
};

struct CreateInterviewResponse {
    std::string interviewId;
    std::string firstQuestion;
    std::string emotion{"smile"};
    std::vector<std::string> actionsSequence;
    std::vector<AvatarUiCommand> uiCommands;
    // Set when the server runs the question flow (intro, then N questions).
    std::optional<int> totalQuestions;
};

struct SendMessageRequest {
    std::string content;
    std::optional<std::string> action;
    // Dictated through the microphone: the API grades the content, not terms speech recognition garbled.
    bool voice{false};
};

struct CriterionScore {
    std::string name;
    int score{0};
    double weight{0.0};
};

struct SendMessageResponse {
    std::string message;
    int questionCount{0};
    std::optional<bool> isCompleted;
    bool awaitingNextAction{false};
    std::optional<int> lastScore;
    std::vector<std::string> suggestedActions;
    std::string emotion{"neutral"};
    std::vector<std::string> actionsSequence;
    std::vector<AvatarUiCommand> uiCommands;
    std::vector<CriterionScore> criteriaBreakdown;
    std::optional<int> questionNumber;
    std::optional<int> totalQuestions;
    std::optional<int> answeredQuestions;
};

struct CompleteInterviewResponse {
    int score{0};
    InterviewFeedbackReport feedback;
};

struct QuestionBankItem {
    std::string id;
    InterviewDirection direction{InterviewDirection::Frontend};
    InterviewStage stage{InterviewStage::HardSkills};
    InterviewLevel level{InterviewLevel::Junior};
    std::string topic;
    std::string questionText;
    bool isActive{true};
    std::optional<std::string> createdBy;
    std::string createdAt;
};

struct CreateQuestionRequest {
    InterviewDirection direction{InterviewDirection::Frontend};
    InterviewStage stage{InterviewStage::HardSkills};
    InterviewLevel level{InterviewLevel::Junior};
    std::string topic;
    std::string questionText;
};

struct UpdateQuestionRequest {
    std::optional<InterviewDirection> direction;
    std::optional<InterviewStage> stage;
    std::optional<InterviewLevel> level;
    std::optional<std::string> topic;
    std::optional<std::string> questionText;
    std::optional<bool> isActive;
};

struct UserDashboardStats {
    int totalInterviews{0};
    double averageScore{0.0};
    int dailyInterviewsCount{0};
    int dailyLimit{10};
    int remainingToday{10};
    int archivedCount{0};
};

template<typename T>
struct PagedResult {
    std::vector<T> items;
    int page{1};
    int pageSize{20};
    int totalCount{0};
    std::optional<int> totalPages;
};

struct SupportedLanguageOption {
    std::string id;
    std::string code;
    std::string name;
};

struct OptionsResponse {
    std::vector<std::string> directions;
    std::vector<std::string> levels;
    std::vector<std::string> stages;
    std::vector<SupportedLanguageOption> languages;
};

struct LeaderboardEntryDto {
    int rank{0};
    std::string nickname;
    double averageScore{0.0};
    int completedInterviews{0};
    int bestScore{0};
    double primaryScore{0.0};
    int achievementsCount{0};
    int achievementPoints{0};
    int currentStreak{0};
    int bestStreak{0};
    int quizTotalAnswers{0};
};

struct LeaderboardResponseDto {
    std::vector<LeaderboardEntryDto> items;
    std::optional<LeaderboardEntryDto> myEntry;
    int totalCount{0};
    int page{1};
    int pageSize{20};
    int totalPages{0};
    int minCompletedInterviews{1};
    std::string mode{"overall"};
    int totalAchievements{14};
    int maxAchievementPoints{350};
};

// ==========================================
// Comprehensive Unified ApiError Model
// ==========================================

struct ApiError {
    int statusCode{0};
    std::string code;
    std::string message;
    std::string rawPayload;
    bool isNetworkDown{false};
    std::unordered_map<std::string, std::vector<std::string>> validationErrors;
    std::vector<std::pair<std::string, std::string>> validationDetails;

    ApiError() = default;
    ApiError(int status, std::string msg, std::string payload = "", bool isDown = false, std::string c = "")
        : statusCode(status), code(std::move(c)), message(std::move(msg)), rawPayload(std::move(payload)), isNetworkDown(isDown) {}

    static ApiError fromJson(int statusCode, const std::string& rawPayload) {
        ApiError err;
        err.statusCode = statusCode;
        err.rawPayload = rawPayload;

        if (rawPayload.empty()) {
            err.message = "Empty response from server";
            return err;
        }

        try {
            auto j = nlohmann::json::parse(rawPayload);

            // 1. Supabase Auth errors: { "error": "...", "error_description": "..." }
            if (j.contains("error_description") && j["error_description"].is_string()) {
                err.message = j["error_description"].get<std::string>();
                if (j.contains("error") && j["error"].is_string()) {
                    err.code = j["error"].get<std::string>();
                }
                return err;
            }

            // 2. Supabase Auth alternative: { "msg": "..." } or { "error_code": "...", "message": "..." }
            if (j.contains("error_code") && j["error_code"].is_string()) {
                err.code = j["error_code"].get<std::string>();
            }

            if (j.contains("msg") && j["msg"].is_string()) {
                err.message = j["msg"].get<std::string>();
                if (j.contains("code")) {
                    err.code = j["code"].is_number() ? std::to_string(j["code"].get<int>()) : j["code"].get<std::string>();
                }
                return err;
            }

            // 3. ProblemDetails: { "title": "...", "detail": "...", "errors": { "field": ["..."] } }
            if (j.contains("errors") && j["errors"].is_object()) {
                for (auto& [field, msgs] : j["errors"].items()) {
                    if (msgs.is_array()) {
                        std::vector<std::string> list;
                        for (auto& m : msgs) {
                            if (m.is_string()) list.push_back(m.get<std::string>());
                        }
                        err.validationErrors[field] = list;
                    }
                }
            }

            if (j.contains("details") && j["details"].is_array()) {
                for (const auto& d : j["details"]) {
                    if (d.is_object() && d.contains("field") && d["field"].is_string()
                        && d.contains("rule") && d["rule"].is_string()) {
                        err.validationDetails.emplace_back(
                            d["field"].get<std::string>(),
                            d["rule"].get<std::string>());
                    }
                }
            }

            if (j.contains("title") && j["title"].is_string()) {
                err.message = j["title"].get<std::string>();
                if (j.contains("detail") && j["detail"].is_string()) {
                    err.message += ": " + j["detail"].get<std::string>();
                }
                if (j.contains("status") && j["status"].is_number()) {
                    err.code = std::to_string(j["status"].get<int>());
                }
                return err;
            }

            // 4. Custom ASP.NET error: { "error": "...", "code": "...", "message": "..." }
            if (j.contains("code") && j["code"].is_string()) {
                err.code = j["code"].get<std::string>();
            }

            if (j.contains("message") && j["message"].is_string()) {
                err.message = j["message"].get<std::string>();
            } else if (j.contains("error") && j["error"].is_string()) {
                err.message = j["error"].get<std::string>();
            }

        } catch (...) {
            err.message = rawPayload;
        }

        if (err.message.empty()) {
            err.message = "HTTP Error " + std::to_string(statusCode);
        }

        return err;
    }

    static ApiError fromJson(const nlohmann::json& j, int statusCode) {
        return fromJson(statusCode, j.dump());
    }
};

// ==========================================
// Robust Enums Serialization (Fallback to Unknown)
// ==========================================

inline void to_json(nlohmann::json& j, const UserRole& r) {
    switch (r) {
        case UserRole::Admin: j = "admin"; break;
        case UserRole::User: j = "user"; break;
        default: j = "unknown"; break;
    }
}

inline void from_json(const nlohmann::json& j, UserRole& r) {
    if (j.is_string()) {
        std::string s = j.get<std::string>();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (s == "admin") { r = UserRole::Admin; return; }
        if (s == "user") { r = UserRole::User; return; }
    }
    r = UserRole::Unknown;
}

inline void to_json(nlohmann::json& j, const InterviewDirection& d) {
    switch (d) {
        case InterviewDirection::Frontend: j = "frontend"; break;
        case InterviewDirection::Backend: j = "backend"; break;
        case InterviewDirection::DevOps: j = "devops"; break;
        case InterviewDirection::Pm: j = "pm"; break;
        case InterviewDirection::Qa: j = "qa"; break;
        default: j = "unknown"; break;
    }
}

inline void from_json(const nlohmann::json& j, InterviewDirection& d) {
    if (j.is_string()) {
        std::string s = j.get<std::string>();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (s == "frontend") { d = InterviewDirection::Frontend; return; }
        if (s == "backend") { d = InterviewDirection::Backend; return; }
        if (s == "devops") { d = InterviewDirection::DevOps; return; }
        if (s == "pm") { d = InterviewDirection::Pm; return; }
        if (s == "qa") { d = InterviewDirection::Qa; return; }
    }
    d = InterviewDirection::Unknown;
}

inline void to_json(nlohmann::json& j, const InterviewLevel& l) {
    switch (l) {
        case InterviewLevel::Trainee: j = "trainee"; break;
        case InterviewLevel::Junior: j = "junior"; break;
        case InterviewLevel::Middle: j = "middle"; break;
        case InterviewLevel::Senior: j = "senior"; break;
        default: j = "unknown"; break;
    }
}

inline void from_json(const nlohmann::json& j, InterviewLevel& l) {
    if (j.is_string()) {
        std::string s = j.get<std::string>();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (s == "trainee") { l = InterviewLevel::Trainee; return; }
        if (s == "junior") { l = InterviewLevel::Junior; return; }
        if (s == "middle") { l = InterviewLevel::Middle; return; }
        if (s == "senior") { l = InterviewLevel::Senior; return; }
    }
    l = InterviewLevel::Unknown;
}

inline void to_json(nlohmann::json& j, const InterviewLanguage& l) {
    switch (l) {
        case InterviewLanguage::Uk: j = "uk"; break;
        case InterviewLanguage::En: j = "en"; break;
        default: j = "unknown"; break;
    }
}

inline void from_json(const nlohmann::json& j, InterviewLanguage& l) {
    if (j.is_string()) {
        std::string s = j.get<std::string>();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (s == "uk") { l = InterviewLanguage::Uk; return; }
        if (s == "en") { l = InterviewLanguage::En; return; }
    }
    l = InterviewLanguage::Unknown;
}

inline void to_json(nlohmann::json& j, const InterviewStage& s) {
    switch (s) {
        case InterviewStage::HardSkills: j = "hard_skills"; break;
        case InterviewStage::SoftSkills: j = "soft_skills"; break;
        case InterviewStage::English: j = "english"; break;
        default: j = "unknown"; break;
    }
}

inline void from_json(const nlohmann::json& j, InterviewStage& st) {
    if (j.is_string()) {
        std::string s = j.get<std::string>();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (s == "hard_skills" || s == "hardskills") { st = InterviewStage::HardSkills; return; }
        if (s == "soft_skills" || s == "softskills") { st = InterviewStage::SoftSkills; return; }
        if (s == "english") { st = InterviewStage::English; return; }
    }
    st = InterviewStage::Unknown;
}

inline void to_json(nlohmann::json& j, const InterviewStatus& s) {
    switch (s) {
        case InterviewStatus::Active: j = "active"; break;
        case InterviewStatus::Completed: j = "completed"; break;
        case InterviewStatus::Abandoned: j = "abandoned"; break;
        default: j = "unknown"; break;
    }
}

inline void from_json(const nlohmann::json& j, InterviewStatus& s) {
    if (j.is_string()) {
        std::string str = j.get<std::string>();
        std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (str == "active") { s = InterviewStatus::Active; return; }
        if (str == "completed") { s = InterviewStatus::Completed; return; }
        if (str == "abandoned") { s = InterviewStatus::Abandoned; return; }
    }
    s = InterviewStatus::Unknown;
}

} // namespace devdialogue::models

// ==========================================
// Custom nlohmann::adl_serializer for std::optional
// ==========================================

namespace nlohmann {

template <typename T>
struct adl_serializer<std::optional<T>> {
    static void to_json(json& j, const std::optional<T>& opt) {
        if (opt.has_value()) {
            j = *opt;
        } else {
            j = nullptr;
        }
    }

    static void from_json(const json& j, std::optional<T>& opt) {
        if (j.is_null()) {
            opt = std::nullopt;
        } else {
            opt = j.get<T>();
        }
    }
};

} // namespace nlohmann

namespace devdialogue::models {

// ==========================================
// Struct Serialization (to_json & from_json)
// ==========================================

inline void to_json(nlohmann::json& j, const UserProfile& u) {
    j = nlohmann::json{
        {"id", u.id},
        {"email", u.email},
        {"fullName", u.fullName},
        {"nickname", u.nickname},
        {"avatarUrl", u.avatarUrl},
        {"role", u.role},
        {"leaderboardOptIn", u.leaderboardOptIn},
        {"dailyInterviewsCount", u.dailyInterviewsCount},
        {"lastInterviewDate", u.lastInterviewDate},
        {"createdAt", u.createdAt}
    };
}

inline void from_json(const nlohmann::json& j, UserProfile& u) {
    if (j.contains("id")) j.at("id").get_to(u.id);
    if (j.contains("email")) j.at("email").get_to(u.email);
    if (j.contains("fullName")) j.at("fullName").get_to(u.fullName);
    if (j.contains("nickname")) j.at("nickname").get_to(u.nickname);
    if (j.contains("avatarUrl")) j.at("avatarUrl").get_to(u.avatarUrl);
    if (j.contains("role")) j.at("role").get_to(u.role);
    if (j.contains("leaderboardOptIn") && j.at("leaderboardOptIn").is_boolean()) {
        u.leaderboardOptIn = j.at("leaderboardOptIn").get<bool>();
    }
    if (j.contains("dailyInterviewsCount")) j.at("dailyInterviewsCount").get_to(u.dailyInterviewsCount);
    if (j.contains("lastInterviewDate")) j.at("lastInterviewDate").get_to(u.lastInterviewDate);
    if (j.contains("createdAt")) j.at("createdAt").get_to(u.createdAt);
}

inline void to_json(nlohmann::json& j, const AuthMeResponse& a) {
    j = nlohmann::json{
        {"id", a.id},
        {"email", a.email},
        {"fullName", a.fullName},
        {"nickname", a.nickname},
        {"avatarUrl", a.avatarUrl},
        {"role", a.role},
        {"leaderboardOptIn", a.leaderboardOptIn}
    };
}

inline void from_json(const nlohmann::json& j, AuthMeResponse& a) {
    if (j.contains("id")) j.at("id").get_to(a.id);
    if (j.contains("email")) j.at("email").get_to(a.email);
    if (j.contains("fullName")) j.at("fullName").get_to(a.fullName);
    if (j.contains("nickname")) j.at("nickname").get_to(a.nickname);
    if (j.contains("avatarUrl")) j.at("avatarUrl").get_to(a.avatarUrl);
    if (j.contains("role")) j.at("role").get_to(a.role);
    if (j.contains("leaderboardOptIn") && j.at("leaderboardOptIn").is_boolean()) {
        a.leaderboardOptIn = j.at("leaderboardOptIn").get<bool>();
    }
}

inline void to_json(nlohmann::json& j, const UpdateCloudProfileRequest& r) {
    j = nlohmann::json{
        {"nickname", r.nickname},
        {"leaderboardOptIn", r.leaderboardOptIn}
    };
}

inline void to_json(nlohmann::json& j, const InterviewMessage& m) {
    j = nlohmann::json{
        {"role", m.role},
        {"content", m.content},
        {"timestamp", m.timestamp}
    };
}

inline void from_json(const nlohmann::json& j, InterviewMessage& m) {
    if (j.contains("role")) j.at("role").get_to(m.role);
    if (j.contains("content")) j.at("content").get_to(m.content);
    if (j.contains("timestamp")) j.at("timestamp").get_to(m.timestamp);
}

inline void to_json(nlohmann::json& j, const QuestionScoreItem& q) {
    j = nlohmann::json{
        {"question", q.question},
        {"score", q.score},
        {"comment", q.comment},
        {"responseSeconds", q.responseSeconds},
        {"userAnswer", q.userAnswer},
        {"criteria", q.criteria}
    };
}

inline void from_json(const nlohmann::json& j, QuestionScoreItem& q) {
    if (j.contains("question") && j["question"].is_string()) j.at("question").get_to(q.question);
    if (j.contains("score") && j["score"].is_number()) j.at("score").get_to(q.score);
    if (j.contains("comment") && j["comment"].is_string()) j.at("comment").get_to(q.comment);
    if (j.contains("responseSeconds") && j["responseSeconds"].is_number()) j.at("responseSeconds").get_to(q.responseSeconds);
    else if (j.contains("response_seconds") && j["response_seconds"].is_number()) j.at("response_seconds").get_to(q.responseSeconds);
    if (j.contains("userAnswer") && j["userAnswer"].is_string()) j.at("userAnswer").get_to(q.userAnswer);
    else if (j.contains("user_answer") && j["user_answer"].is_string()) j.at("user_answer").get_to(q.userAnswer);
    if (j.contains("criteria") && j["criteria"].is_object()) j.at("criteria").get_to(q.criteria);
}

inline void to_json(nlohmann::json& j, const RecommendationItem& r) {
    j = nlohmann::json{
        {"topic", r.topic},
        {"resource", r.resource}
    };
}

inline void from_json(const nlohmann::json& j, RecommendationItem& r) {
    if (j.contains("topic")) j.at("topic").get_to(r.topic);
    if (j.contains("resource")) j.at("resource").get_to(r.resource);
}

inline void to_json(nlohmann::json& j, const InterviewFeedbackReport& r) {
    j = nlohmann::json{
        {"summary", r.summary},
        {"score", r.score},
        {"strengths", r.strengths},
        {"weaknesses", r.weaknesses},
        {"recommendations", r.recommendations},
        {"questionScores", r.questionScores},
        {"averageResponseSeconds", r.averageResponseSeconds},
        {"totalDurationSeconds", r.totalDurationSeconds},
        {"timingAnalysis", r.timingAnalysis}
    };
}

inline void from_json(const nlohmann::json& j, InterviewFeedbackReport& r) {
    if (j.contains("summary") && j["summary"].is_string()) j.at("summary").get_to(r.summary);
    if (j.contains("score") && j["score"].is_number()) j.at("score").get_to(r.score);
    if (j.contains("strengths") && j["strengths"].is_array()) j.at("strengths").get_to(r.strengths);
    if (j.contains("weaknesses") && j["weaknesses"].is_array()) j.at("weaknesses").get_to(r.weaknesses);
    if (j.contains("recommendations") && j["recommendations"].is_array()) j.at("recommendations").get_to(r.recommendations);
    if (j.contains("averageResponseSeconds") && j["averageResponseSeconds"].is_number()) j.at("averageResponseSeconds").get_to(r.averageResponseSeconds);
    else if (j.contains("average_response_seconds") && j["average_response_seconds"].is_number()) j.at("average_response_seconds").get_to(r.averageResponseSeconds);
    if (j.contains("totalDurationSeconds") && j["totalDurationSeconds"].is_number()) j.at("totalDurationSeconds").get_to(r.totalDurationSeconds);
    else if (j.contains("total_duration_seconds") && j["total_duration_seconds"].is_number()) j.at("total_duration_seconds").get_to(r.totalDurationSeconds);
    if (j.contains("timingAnalysis") && j["timingAnalysis"].is_string()) j.at("timingAnalysis").get_to(r.timingAnalysis);
    else if (j.contains("timing_analysis") && j["timing_analysis"].is_string()) j.at("timing_analysis").get_to(r.timingAnalysis);

    // Support both camelCase ("questionScores") and ASP.NET Core snake_case ("question_scores")
    if (j.contains("questionScores") && j["questionScores"].is_array()) {
        j.at("questionScores").get_to(r.questionScores);
    } else if (j.contains("question_scores") && j["question_scores"].is_array()) {
        j.at("question_scores").get_to(r.questionScores);
    }
}

inline void to_json(nlohmann::json& j, const InterviewSummary& s) {
    j = nlohmann::json{
        {"id", s.id},
        {"userId", s.userId},
        {"direction", s.direction},
        {"level", s.level},
        {"language", s.language},
        {"stage", s.stage},
        {"status", s.status},
        {"score", s.score},
        {"questionCount", s.questionCount},
        {"createdAt", s.createdAt},
        {"updatedAt", s.updatedAt},
        {"adaptiveMode", s.adaptiveMode}
    };
}

inline void from_json(const nlohmann::json& j, InterviewSummary& s) {
    if (j.contains("id")) j.at("id").get_to(s.id);
    if (j.contains("userId")) j.at("userId").get_to(s.userId);
    if (j.contains("direction")) j.at("direction").get_to(s.direction);
    if (j.contains("level")) j.at("level").get_to(s.level);
    if (j.contains("language")) j.at("language").get_to(s.language);
    if (j.contains("stage")) j.at("stage").get_to(s.stage);
    if (j.contains("status")) j.at("status").get_to(s.status);
    if (j.contains("score")) j.at("score").get_to(s.score);
    if (j.contains("questionCount")) j.at("questionCount").get_to(s.questionCount);
    if (j.contains("createdAt")) j.at("createdAt").get_to(s.createdAt);
    if (j.contains("updatedAt")) j.at("updatedAt").get_to(s.updatedAt);
    if (j.contains("adaptiveMode") && j.at("adaptiveMode").is_boolean()) j.at("adaptiveMode").get_to(s.adaptiveMode);
    if (j.contains("isArchived") && j.at("isArchived").is_boolean()) j.at("isArchived").get_to(s.isArchived);
    if (j.contains("archivedAt") && j.at("archivedAt").is_string()) j.at("archivedAt").get_to(s.archivedAt);
}

// Reads an optional integer; a missing or null value leaves it empty.
inline void readOptionalInt(const nlohmann::json& j, const char* key, std::optional<int>& target) {
    if (j.contains(key) && j.at(key).is_number()) target = j.at(key).get<int>();
}

inline void to_json(nlohmann::json& j, const InterviewDetail& d) {
    to_json(j, static_cast<const InterviewSummary&>(d));
    j["transcript"] = d.transcript;
    j["feedback"] = d.feedback;
    j["questionNumber"] = d.questionNumber;
    j["totalQuestions"] = d.totalQuestions;
    j["answeredQuestions"] = d.answeredQuestions;
    j["awaitingNextAction"] = d.awaitingNextAction;
    j["suggestedActions"] = d.suggestedActions;
}

inline void from_json(const nlohmann::json& j, InterviewDetail& d) {
    from_json(j, static_cast<InterviewSummary&>(d));
    if (j.contains("transcript")) j.at("transcript").get_to(d.transcript);
    if (j.contains("feedback")) j.at("feedback").get_to(d.feedback);
    readOptionalInt(j, "questionNumber", d.questionNumber);
    readOptionalInt(j, "totalQuestions", d.totalQuestions);
    readOptionalInt(j, "answeredQuestions", d.answeredQuestions);
    if (j.contains("awaitingNextAction") && j.at("awaitingNextAction").is_boolean()) j.at("awaitingNextAction").get_to(d.awaitingNextAction);
    if (j.contains("suggestedActions") && j.at("suggestedActions").is_array()) j.at("suggestedActions").get_to(d.suggestedActions);
}

inline void to_json(nlohmann::json& j, const CreateInterviewRequest& r) {
    j = nlohmann::json{
        {"direction", r.direction},
        {"level", r.level},
        {"language", r.language}
    };
    if (!r.studyPlanContext.empty()) {
        j["studyPlanContext"] = r.studyPlanContext;
    }
}

inline void from_json(const nlohmann::json& j, CreateInterviewRequest& r) {
    if (j.contains("direction")) j.at("direction").get_to(r.direction);
    if (j.contains("level")) j.at("level").get_to(r.level);
    if (j.contains("language")) j.at("language").get_to(r.language);
    if (j.contains("studyPlanContext") && j.at("studyPlanContext").is_string()) {
        j.at("studyPlanContext").get_to(r.studyPlanContext);
    }
}

inline void to_json(nlohmann::json& j, const AvatarUiCommand& c) {
    j = nlohmann::json{{"action", c.action}, {"target", c.target}};
}

inline void from_json(const nlohmann::json& j, AvatarUiCommand& c) {
    if (j.contains("action") && j.at("action").is_string()) j.at("action").get_to(c.action);
    if (j.contains("target") && j.at("target").is_string()) j.at("target").get_to(c.target);
}

inline void to_json(nlohmann::json& j, const CreateInterviewResponse& r) {
    j = nlohmann::json{
        {"interviewId", r.interviewId},
        {"firstQuestion", r.firstQuestion},
        {"emotion", r.emotion},
        {"actionsSequence", r.actionsSequence},
        {"uiCommands", r.uiCommands},
        {"totalQuestions", r.totalQuestions}
    };
}

inline void from_json(const nlohmann::json& j, CreateInterviewResponse& r) {
    if (j.contains("interviewId")) j.at("interviewId").get_to(r.interviewId);
    if (j.contains("firstQuestion")) j.at("firstQuestion").get_to(r.firstQuestion);
    if (j.contains("emotion") && j.at("emotion").is_string()) j.at("emotion").get_to(r.emotion);
    if (j.contains("actionsSequence") && j.at("actionsSequence").is_array()) j.at("actionsSequence").get_to(r.actionsSequence);
    if (j.contains("uiCommands") && j.at("uiCommands").is_array()) j.at("uiCommands").get_to(r.uiCommands);
    readOptionalInt(j, "totalQuestions", r.totalQuestions);
}

inline void to_json(nlohmann::json& j, const SendMessageRequest& r) {
    j = nlohmann::json{{"content", r.content}};
    if (r.action.has_value() && !r.action->empty()) {
        j["action"] = *r.action;
    }
    if (r.voice) {
        j["voice"] = true;
    }
}

inline void from_json(const nlohmann::json& j, SendMessageRequest& r) {
    if (j.contains("content")) j.at("content").get_to(r.content);
    if (j.contains("action") && !j.at("action").is_null()) r.action = j.at("action").get<std::string>();
    if (j.contains("voice") && j.at("voice").is_boolean()) j.at("voice").get_to(r.voice);
}

inline void to_json(nlohmann::json& j, const CriterionScore& c) {
    j = nlohmann::json{{"name", c.name}, {"score", c.score}, {"weight", c.weight}};
}

inline void from_json(const nlohmann::json& j, CriterionScore& c) {
    if (j.contains("name") && j.at("name").is_string()) j.at("name").get_to(c.name);
    if (j.contains("score") && j.at("score").is_number()) j.at("score").get_to(c.score);
    if (j.contains("weight") && j.at("weight").is_number()) j.at("weight").get_to(c.weight);
}

inline void to_json(nlohmann::json& j, const SendMessageResponse& r) {
    j = nlohmann::json{
        {"message", r.message},
        {"questionCount", r.questionCount},
        {"isCompleted", r.isCompleted},
        {"awaitingNextAction", r.awaitingNextAction},
        {"lastScore", r.lastScore},
        {"suggestedActions", r.suggestedActions},
        {"emotion", r.emotion},
        {"actionsSequence", r.actionsSequence},
        {"uiCommands", r.uiCommands},
        {"criteriaBreakdown", r.criteriaBreakdown},
        {"questionNumber", r.questionNumber},
        {"totalQuestions", r.totalQuestions},
        {"answeredQuestions", r.answeredQuestions}
    };
}

inline void from_json(const nlohmann::json& j, SendMessageResponse& r) {
    if (j.contains("message")) j.at("message").get_to(r.message);
    if (j.contains("questionCount")) j.at("questionCount").get_to(r.questionCount);
    if (j.contains("isCompleted")) j.at("isCompleted").get_to(r.isCompleted);
    if (j.contains("awaitingNextAction") && !j.at("awaitingNextAction").is_null()) j.at("awaitingNextAction").get_to(r.awaitingNextAction);
    if (j.contains("lastScore") && !j.at("lastScore").is_null()) r.lastScore = j.at("lastScore").get<int>();
    if (j.contains("suggestedActions") && j.at("suggestedActions").is_array()) j.at("suggestedActions").get_to(r.suggestedActions);
    if (j.contains("emotion") && j.at("emotion").is_string()) j.at("emotion").get_to(r.emotion);
    if (j.contains("actionsSequence") && j.at("actionsSequence").is_array()) j.at("actionsSequence").get_to(r.actionsSequence);
    if (j.contains("uiCommands") && j.at("uiCommands").is_array()) j.at("uiCommands").get_to(r.uiCommands);
    if (j.contains("criteriaBreakdown") && j.at("criteriaBreakdown").is_array()) j.at("criteriaBreakdown").get_to(r.criteriaBreakdown);
    readOptionalInt(j, "questionNumber", r.questionNumber);
    readOptionalInt(j, "totalQuestions", r.totalQuestions);
    readOptionalInt(j, "answeredQuestions", r.answeredQuestions);
}

inline void to_json(nlohmann::json& j, const CompleteInterviewResponse& r) {
    j = nlohmann::json{
        {"score", r.score},
        {"feedback", r.feedback}
    };
}

inline void from_json(const nlohmann::json& j, CompleteInterviewResponse& r) {
    if (j.contains("score")) j.at("score").get_to(r.score);
    if (j.contains("feedback")) j.at("feedback").get_to(r.feedback);
}

inline void to_json(nlohmann::json& j, const QuestionBankItem& q) {
    j = nlohmann::json{
        {"id", q.id},
        {"direction", q.direction},
        {"stage", q.stage},
        {"level", q.level},
        {"topic", q.topic},
        {"questionText", q.questionText},
        {"isActive", q.isActive},
        {"createdBy", q.createdBy},
        {"createdAt", q.createdAt}
    };
}

inline void from_json(const nlohmann::json& j, QuestionBankItem& q) {
    if (j.contains("id")) j.at("id").get_to(q.id);
    if (j.contains("direction")) j.at("direction").get_to(q.direction);
    if (j.contains("stage")) j.at("stage").get_to(q.stage);
    if (j.contains("level")) j.at("level").get_to(q.level);
    if (j.contains("topic")) j.at("topic").get_to(q.topic);
    if (j.contains("questionText")) j.at("questionText").get_to(q.questionText);
    if (j.contains("isActive")) j.at("isActive").get_to(q.isActive);
    if (j.contains("createdBy")) j.at("createdBy").get_to(q.createdBy);
    if (j.contains("createdAt")) j.at("createdAt").get_to(q.createdAt);
}

inline void to_json(nlohmann::json& j, const CreateQuestionRequest& r) {
    j = nlohmann::json{
        {"direction", r.direction},
        {"stage", r.stage},
        {"level", r.level},
        {"topic", r.topic},
        {"questionText", r.questionText}
    };
}

inline void from_json(const nlohmann::json& j, CreateQuestionRequest& r) {
    if (j.contains("direction")) j.at("direction").get_to(r.direction);
    if (j.contains("stage")) j.at("stage").get_to(r.stage);
    if (j.contains("level")) j.at("level").get_to(r.level);
    if (j.contains("topic")) j.at("topic").get_to(r.topic);
    if (j.contains("questionText")) j.at("questionText").get_to(r.questionText);
}

inline void to_json(nlohmann::json& j, const UpdateQuestionRequest& r) {
    j = nlohmann::json::object();
    if (r.direction.has_value()) j["direction"] = r.direction.value();
    if (r.stage.has_value()) j["stage"] = r.stage.value();
    if (r.level.has_value()) j["level"] = r.level.value();
    if (r.topic.has_value()) j["topic"] = r.topic.value();
    if (r.questionText.has_value()) j["questionText"] = r.questionText.value();
    if (r.isActive.has_value()) j["isActive"] = r.isActive.value();
}

inline void from_json(const nlohmann::json& j, UpdateQuestionRequest& r) {
    if (j.contains("direction")) j.at("direction").get_to(r.direction);
    if (j.contains("stage")) j.at("stage").get_to(r.stage);
    if (j.contains("level")) j.at("level").get_to(r.level);
    if (j.contains("topic")) j.at("topic").get_to(r.topic);
    if (j.contains("questionText")) j.at("questionText").get_to(r.questionText);
    if (j.contains("isActive")) j.at("isActive").get_to(r.isActive);
}

inline void to_json(nlohmann::json& j, const UserDashboardStats& s) {
    j = nlohmann::json{
        {"totalInterviews", s.totalInterviews},
        {"averageScore", s.averageScore},
        {"dailyInterviewsCount", s.dailyInterviewsCount},
        {"dailyLimit", s.dailyLimit},
        {"remainingToday", s.remainingToday}
    };
}

inline void from_json(const nlohmann::json& j, UserDashboardStats& s) {
    if (j.contains("totalInterviews")) j.at("totalInterviews").get_to(s.totalInterviews);
    if (j.contains("averageScore")) j.at("averageScore").get_to(s.averageScore);
    if (j.contains("dailyInterviewsCount")) j.at("dailyInterviewsCount").get_to(s.dailyInterviewsCount);
    if (j.contains("dailyLimit")) j.at("dailyLimit").get_to(s.dailyLimit);
    if (j.contains("remainingToday")) j.at("remainingToday").get_to(s.remainingToday);
    if (j.contains("archivedCount") && j.at("archivedCount").is_number_integer()) j.at("archivedCount").get_to(s.archivedCount);
}

template<typename T>
void to_json(nlohmann::json& j, const PagedResult<T>& p) {
    j = nlohmann::json{
        {"items", p.items},
        {"page", p.page},
        {"pageSize", p.pageSize},
        {"totalCount", p.totalCount},
        {"totalPages", p.totalPages}
    };
}

template<typename T>
void from_json(const nlohmann::json& j, PagedResult<T>& p) {
    if (j.contains("items")) j.at("items").get_to(p.items);
    if (j.contains("page")) j.at("page").get_to(p.page);
    if (j.contains("pageSize")) j.at("pageSize").get_to(p.pageSize);
    if (j.contains("totalCount")) j.at("totalCount").get_to(p.totalCount);
    if (j.contains("totalPages")) j.at("totalPages").get_to(p.totalPages);
}

inline void to_json(nlohmann::json& j, const SupportedLanguageOption& l) {
    j = nlohmann::json{
        {"id", l.id},
        {"code", l.code},
        {"name", l.name}
    };
}

inline void from_json(const nlohmann::json& j, SupportedLanguageOption& l) {
    if (j.contains("id")) j.at("id").get_to(l.id);
    if (j.contains("code")) j.at("code").get_to(l.code);
    if (j.contains("name")) j.at("name").get_to(l.name);
}

inline void to_json(nlohmann::json& j, const OptionsResponse& o) {
    j = nlohmann::json{
        {"directions", o.directions},
        {"levels", o.levels},
        {"stages", o.stages},
        {"languages", o.languages}
    };
}

inline void from_json(const nlohmann::json& j, OptionsResponse& o) {
    if (j.contains("directions")) j.at("directions").get_to(o.directions);
    if (j.contains("levels")) j.at("levels").get_to(o.levels);
    if (j.contains("stages")) j.at("stages").get_to(o.stages);
    if (j.contains("languages")) j.at("languages").get_to(o.languages);
}

inline void from_json(const nlohmann::json& j, LeaderboardEntryDto& e) {
    if (j.contains("rank") && j["rank"].is_number_integer()) e.rank = j["rank"].get<int>();
    if (j.contains("nickname") && j["nickname"].is_string()) e.nickname = j["nickname"].get<std::string>();
    if (j.contains("averageScore") && j["averageScore"].is_number()) e.averageScore = j["averageScore"].get<double>();
    if (j.contains("completedInterviews") && j["completedInterviews"].is_number_integer()) e.completedInterviews = j["completedInterviews"].get<int>();
    if (j.contains("bestScore") && j["bestScore"].is_number_integer()) e.bestScore = j["bestScore"].get<int>();
    if (j.contains("primaryScore") && j["primaryScore"].is_number()) e.primaryScore = j["primaryScore"].get<double>();
    else e.primaryScore = e.averageScore;
    if (j.contains("achievementsCount") && j["achievementsCount"].is_number_integer()) e.achievementsCount = j["achievementsCount"].get<int>();
    if (j.contains("achievementPoints") && j["achievementPoints"].is_number_integer()) e.achievementPoints = j["achievementPoints"].get<int>();
    if (j.contains("currentStreak") && j["currentStreak"].is_number_integer()) e.currentStreak = j["currentStreak"].get<int>();
    if (j.contains("bestStreak") && j["bestStreak"].is_number_integer()) e.bestStreak = j["bestStreak"].get<int>();
    if (j.contains("quizTotalAnswers") && j["quizTotalAnswers"].is_number_integer()) e.quizTotalAnswers = j["quizTotalAnswers"].get<int>();
}

inline void from_json(const nlohmann::json& j, LeaderboardResponseDto& r) {
    if (j.contains("items") && j["items"].is_array()) {
        j.at("items").get_to(r.items);
    }
    if (j.contains("myEntry") && j["myEntry"].is_object()) {
        LeaderboardEntryDto entry;
        from_json(j.at("myEntry"), entry);
        r.myEntry = entry;
    }
    if (j.contains("totalCount") && j["totalCount"].is_number_integer()) r.totalCount = j["totalCount"].get<int>();
    if (j.contains("page") && j["page"].is_number_integer()) r.page = j["page"].get<int>();
    if (j.contains("pageSize") && j["pageSize"].is_number_integer()) r.pageSize = j["pageSize"].get<int>();
    if (j.contains("totalPages") && j["totalPages"].is_number_integer()) r.totalPages = j["totalPages"].get<int>();
    if (j.contains("minCompletedInterviews") && j["minCompletedInterviews"].is_number_integer()) {
        r.minCompletedInterviews = j["minCompletedInterviews"].get<int>();
    }
    if (j.contains("mode") && j["mode"].is_string()) r.mode = j["mode"].get<std::string>();
    if (j.contains("totalAchievements") && j["totalAchievements"].is_number_integer()) r.totalAchievements = j["totalAchievements"].get<int>();
    if (j.contains("maxAchievementPoints") && j["maxAchievementPoints"].is_number_integer()) r.maxAchievementPoints = j["maxAchievementPoints"].get<int>();
}

struct DbModeStatus {
    std::string mode;
    bool useSqlite{false};
    bool encrypted{false};
    std::string cipher;
    std::string database;
};

struct DbModeSwitchRequest {
    std::string provider;
};

inline void to_json(nlohmann::json& j, const DbModeSwitchRequest& r) {
    j = nlohmann::json{{"provider", r.provider}};
}

inline void from_json(const nlohmann::json& j, DbModeStatus& s) {
    if (j.contains("mode") && !j.at("mode").is_null()) j.at("mode").get_to(s.mode);
    if (j.contains("useSqlite") && !j.at("useSqlite").is_null()) j.at("useSqlite").get_to(s.useSqlite);
    if (j.contains("encrypted") && !j.at("encrypted").is_null()) j.at("encrypted").get_to(s.encrypted);
    if (j.contains("cipher") && !j.at("cipher").is_null()) j.at("cipher").get_to(s.cipher);
    if (j.contains("database") && !j.at("database").is_null()) j.at("database").get_to(s.database);
}

} // namespace devdialogue::models
