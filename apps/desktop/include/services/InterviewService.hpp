#pragma once

#include <QObject>
#include <QString>
#include <memory>
#include <functional>

#include "models/ApiContracts.hpp"
#include "network/ApiClient.hpp"

namespace devdialogue::services {

class InterviewService : public QObject {
    Q_OBJECT

public:
    explicit InterviewService(
        std::shared_ptr<network::ApiClient> apiClient,
        QObject* parent = nullptr
    );
    ~InterviewService() override = default;

    void getOptions(network::ApiCallback<models::OptionsResponse> callback);

    void createInterview(
        const models::CreateInterviewRequest& req,
        network::ApiCallback<models::CreateInterviewResponse> callback
    );

    void getInterviews(
        int page,
        int pageSize,
        network::ApiCallback<models::PagedResult<models::InterviewSummary>> callback,
        bool includeArchived = false,
        bool archivedOnly = false
    );

    void getInterview(
        const QString& id,
        network::ApiCallback<models::InterviewDetail> callback
    );

    void sendMessage(
        const QString& id,
        const QString& content,
        network::ApiCallback<models::SendMessageResponse> callback,
        const QString& action = QString(),
        bool voice = false
    );

    void completeInterview(
        const QString& id,
        network::ApiCallback<models::CompleteInterviewResponse> callback
    );

    void archiveInterview(
        const QString& id,
        network::ApiCallback<models::InterviewSummary> callback
    );

    void unarchiveInterview(
        const QString& id,
        network::ApiCallback<models::InterviewSummary> callback
    );

    void deleteInterview(
        const QString& id,
        std::function<void(bool success, const QString& error)> callback
    );

    void getStats(
        network::ApiCallback<models::UserDashboardStats> callback,
        bool includeArchived = true
    );

private:
    std::shared_ptr<network::ApiClient> m_apiClient;
};

} // namespace devdialogue::services
