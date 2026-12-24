#pragma once

#include <QObject>
#include <QString>
#include <functional>
#include <memory>

#include "models/ApiContracts.hpp"
#include "network/ApiClient.hpp"

namespace devdialogue::services {

class LeaderboardService : public QObject {
    Q_OBJECT

public:
    explicit LeaderboardService(std::shared_ptr<network::ApiClient> apiClient, QObject* parent = nullptr);
    ~LeaderboardService() override = default;

    void fetchLeaderboard(
        const QString& mode,
        const QString& direction,
        const QString& level,
        const QString& period,
        int page,
        int pageSize,
        std::function<void(bool success, const models::LeaderboardResponseDto& response, const QString& error)> callback,
        bool anonymousReadOnly = false
    );

    void fetchOptions(
        std::function<void(bool success, const models::OptionsResponse& options)> callback
    );

private:
    std::shared_ptr<network::ApiClient> m_apiClient;
};

} // namespace devdialogue::services
