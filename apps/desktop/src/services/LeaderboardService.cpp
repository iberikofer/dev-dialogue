#include "services/LeaderboardService.hpp"

#include <QUrlQuery>
#include <algorithm>

#include "network/NetworkEndpoints.hpp"

namespace devdialogue::services {

LeaderboardService::LeaderboardService(std::shared_ptr<network::ApiClient> apiClient, QObject* parent)
    : QObject(parent), m_apiClient(std::move(apiClient)) {}

void LeaderboardService::fetchLeaderboard(
    const QString& mode,
    const QString& direction,
    const QString& level,
    const QString& period,
    int page,
    int pageSize,
    std::function<void(bool success, const models::LeaderboardResponseDto& response, const QString& error)> callback,
    bool anonymousReadOnly
) {
    if (!m_apiClient) {
        if (callback) callback(false, {}, QStringLiteral("Client not initialized"));
        return;
    }

    QUrlQuery query;
    const QString cleanMode = mode.trimmed().toLower();
    if (cleanMode == QLatin1String("interviews") || cleanMode == QLatin1String("streaks")
        || cleanMode == QLatin1String("achievements")) {
        query.addQueryItem(QStringLiteral("mode"), cleanMode);
    } else {
        query.addQueryItem(QStringLiteral("mode"), QStringLiteral("overall"));
    }
    const QString cleanDir = direction.trimmed().toLower();
    const QString cleanLevel = level.trimmed().toLower();
    const QString cleanPeriod = period.trimmed().toLower();
    if (!cleanDir.isEmpty()) {
        query.addQueryItem(QStringLiteral("direction"), cleanDir);
    }
    if (!cleanLevel.isEmpty()) {
        query.addQueryItem(QStringLiteral("level"), cleanLevel);
    }
    query.addQueryItem(QStringLiteral("period"), cleanPeriod == QLatin1String("week") ? QStringLiteral("week") : QStringLiteral("all"));
    query.addQueryItem(QStringLiteral("page"), QString::number(std::max(1, page)));
    query.addQueryItem(QStringLiteral("pageSize"), QString::number(std::clamp(pageSize, 1, 100)));

    const QString endpoint = endpoints::api::Leaderboard + QLatin1Char('?') + query.toString(QUrl::FullyEncoded);
    if (anonymousReadOnly) {
        // Read-only public fetch for Demo accounts: never sends auth tokens and never triggers 401 logout.
        m_apiClient->sendCloudSilentWithBody(
            endpoint,
            "GET",
            QByteArray(),
            false,
            [callback](bool ok, int statusCode, const QByteArray& body) {
                if (!callback) return;
                if (!ok || body.isEmpty()) {
                    const QString msg = statusCode == 401
                        ? QStringLiteral("SERVER_UPDATE_REQUIRED")
                        : QStringLiteral("HTTP %1").arg(statusCode);
                    callback(false, {}, msg);
                    return;
                }
                try {
                    const auto j = nlohmann::json::parse(body.constData(), body.constData() + body.size());
                    models::LeaderboardResponseDto dto;
                    models::from_json(j, dto);
                    callback(true, dto, QString());
                } catch (...) {
                    callback(false, {}, QStringLiteral("Invalid leaderboard response"));
                }
            });
        return;
    }

    m_apiClient->get<models::LeaderboardResponseDto>(endpoint,
        [callback](const std::variant<models::LeaderboardResponseDto, models::ApiError>& res) {
            if (!callback) {
                return;
            }
            if (std::holds_alternative<models::LeaderboardResponseDto>(res)) {
                callback(true, std::get<models::LeaderboardResponseDto>(res), QString());
            } else {
                const auto& err = std::get<models::ApiError>(res);
                const QString msg = err.statusCode == 401
                                        ? QStringLiteral("AUTH_REQUIRED")
                                        : QString::fromStdString(err.message);
                callback(false, {}, msg);
            }
        });
}

void LeaderboardService::fetchOptions(
    std::function<void(bool success, const models::OptionsResponse& options)> callback
) {
    if (!m_apiClient) {
        if (callback) callback(false, {});
        return;
    }

    m_apiClient->get<models::OptionsResponse>(endpoints::api::Options,
        [callback](const std::variant<models::OptionsResponse, models::ApiError>& res) {
            if (!callback) {
                return;
            }
            if (std::holds_alternative<models::OptionsResponse>(res)) {
                callback(true, std::get<models::OptionsResponse>(res));
            } else {
                callback(false, {});
            }
        });
}

} // namespace devdialogue::services
