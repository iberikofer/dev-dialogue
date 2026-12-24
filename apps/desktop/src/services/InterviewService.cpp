#include "services/InterviewService.hpp"
#include "core/Constants.hpp"
#include "network/NetworkEndpoints.hpp"
#include <QUrlQuery>

namespace devdialogue::services {

InterviewService::InterviewService(
    std::shared_ptr<network::ApiClient> apiClient,
    QObject* parent
) : QObject(parent), m_apiClient(std::move(apiClient)) {}

void InterviewService::getOptions(network::ApiCallback<models::OptionsResponse> callback) {
    m_apiClient->get<models::OptionsResponse>(endpoints::api::Options, callback);
}

void InterviewService::createInterview(
    const models::CreateInterviewRequest& req,
    network::ApiCallback<models::CreateInterviewResponse> callback
) {
    m_apiClient->post<models::CreateInterviewRequest, models::CreateInterviewResponse>(
        endpoints::api::Interviews, req, callback, core::constants::ColdStartTimeoutMs);
}

void InterviewService::getInterviews(
    int page,
    int pageSize,
    network::ApiCallback<models::PagedResult<models::InterviewSummary>> callback,
    bool includeArchived,
    bool archivedOnly
) {
    QString endpoint = QString("%1?page=%2&pageSize=%3")
        .arg(endpoints::api::Interviews)
        .arg(page)
        .arg(pageSize);
    if (archivedOnly) {
        endpoint += QStringLiteral("&archivedOnly=true");
    } else if (includeArchived) {
        endpoint += QStringLiteral("&includeArchived=true");
    }
    m_apiClient->get<models::PagedResult<models::InterviewSummary>>(endpoint, callback);
}

void InterviewService::getInterview(
    const QString& id,
    network::ApiCallback<models::InterviewDetail> callback
) {
    m_apiClient->get<models::InterviewDetail>(endpoints::api::interviewById(id), callback);
}

void InterviewService::sendMessage(
    const QString& id,
    const QString& content,
    network::ApiCallback<models::SendMessageResponse> callback,
    const QString& action,
    bool voice
) {
    models::SendMessageRequest req{content.toStdString(), std::nullopt, voice};
    if (!action.isEmpty()) {
        req.action = action.toStdString();
    }
    m_apiClient->post<models::SendMessageRequest, models::SendMessageResponse>(
        endpoints::api::interviewMessage(id), req, callback, core::constants::ColdStartTimeoutMs);
}

void InterviewService::completeInterview(
    const QString& id,
    network::ApiCallback<models::CompleteInterviewResponse> callback
) {
    nlohmann::json body = nlohmann::json::object();
    m_apiClient->post<nlohmann::json, models::CompleteInterviewResponse>(
        endpoints::api::interviewComplete(id), body, callback, core::constants::ColdStartTimeoutMs);
}

void InterviewService::archiveInterview(
    const QString& id,
    network::ApiCallback<models::InterviewSummary> callback
) {
    nlohmann::json body = nlohmann::json::object();
    m_apiClient->post<nlohmann::json, models::InterviewSummary>(
        endpoints::api::interviewById(id) + QStringLiteral("/archive"), body, callback);
}

void InterviewService::unarchiveInterview(
    const QString& id,
    network::ApiCallback<models::InterviewSummary> callback
) {
    nlohmann::json body = nlohmann::json::object();
    m_apiClient->post<nlohmann::json, models::InterviewSummary>(
        endpoints::api::interviewById(id) + QStringLiteral("/unarchive"), body, callback);
}

void InterviewService::deleteInterview(
    const QString& id,
    std::function<void(bool success, const QString& error)> callback
) {
    m_apiClient->del(
        endpoints::api::interviewById(id),
        [callback](bool ok, const models::ApiError& err) {
            if (callback) {
                callback(ok, ok ? QString() : QString::fromStdString(err.message));
            }
        });
}

void InterviewService::getStats(
    network::ApiCallback<models::UserDashboardStats> callback,
    bool includeArchived
) {
    const QString endpoint = includeArchived
        ? endpoints::api::InterviewStats
        : QString("%1?includeArchived=false").arg(endpoints::api::InterviewStats);
    m_apiClient->get<models::UserDashboardStats>(endpoint, callback);
}

} // namespace devdialogue::services
