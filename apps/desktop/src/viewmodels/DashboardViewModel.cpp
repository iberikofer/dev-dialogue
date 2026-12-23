#include "viewmodels/DashboardViewModel.hpp"

#include <QPointer>
#include <algorithm>
#include <optional>
#include <variant>

namespace devdialogue::viewmodels {

namespace {

constexpr int HistoryPageSize = 50;

// Result of the two parallel dashboard requests.
struct PendingLoad {
    std::optional<models::UserDashboardStats> stats;
    std::optional<std::vector<models::InterviewSummary>> interviews;
    int remaining{2};
    bool failed{false};
};

} // namespace

DashboardViewModel::DashboardViewModel(std::shared_ptr<services::InterviewService> interviewService,
                                       QObject* parent)
    : QObject(parent), m_interviewService(std::move(interviewService)) {}

QString DashboardViewModel::averageScoreText() const {
    if (m_stats.averageScore <= 0.0) {
        return QString();
    }
    QString text = QString::number(m_stats.averageScore, 'f', 1);
    if (text.endsWith(QLatin1String(".0"))) {
        text.chop(2);
    }
    return text;
}

void DashboardViewModel::refresh() {
    const int generation = ++m_generation;
    setLoading(true);

    if (!m_interviewService || !backendLikelyOnline()) {
        apply(models::UserDashboardStats{}, {}, false);
        return;
    }

    auto pending = std::make_shared<PendingLoad>();
    QPointer<DashboardViewModel> self(this);
    auto finish = [self, pending, generation]() {
        if (--pending->remaining > 0 || !self || generation != self->m_generation) {
            return;
        }
        if (pending->failed || !pending->stats.has_value() || !pending->interviews.has_value()) {
            self->apply(models::UserDashboardStats{}, {}, false);
        } else {
            self->apply(*pending->stats, std::move(*pending->interviews), false);
        }
    };

    m_interviewService->getStats(
        [pending, finish](const std::variant<models::UserDashboardStats, models::ApiError>& result) {
            if (const auto* stats = std::get_if<models::UserDashboardStats>(&result)) {
                pending->stats = *stats;
            } else {
                pending->failed = true;
            }
            finish();
        });

    m_interviewService->getInterviews(
        1, HistoryPageSize,
        [pending, finish](const std::variant<models::PagedResult<models::InterviewSummary>, models::ApiError>& result) {
            if (const auto* page = std::get_if<models::PagedResult<models::InterviewSummary>>(&result)) {
                pending->interviews = page->items;
            } else {
                pending->failed = true;
            }
            finish();
        });
}

void DashboardViewModel::setCloudSyncService(std::shared_ptr<services::ICloudSyncService> cloudSyncService) {
    m_cloudSyncService = std::move(cloudSyncService);
    m_interviews.setCloudSyncService(m_cloudSyncService.get());
    if (m_cloudSyncService) {
        connect(m_cloudSyncService.get(), &services::ICloudSyncService::syncStateChanged,
                this, [this]() { m_interviews.refreshSyncStatuses(); });
        connect(m_cloudSyncService.get(), &services::ICloudSyncService::interviewSynced,
                this, [this]() { m_interviews.refreshSyncStatuses(); });
    }
}

void DashboardViewModel::setLoading(bool value) {
    if (m_loading != value) {
        m_loading = value;
        emit loadingChanged();
    }
}

void DashboardViewModel::apply(const models::UserDashboardStats& stats,
                               std::vector<models::InterviewSummary> interviews, bool isDemo) {
    if (m_cloudSyncService) {
        interviews.erase(
            std::remove_if(interviews.begin(), interviews.end(),
                [this](const models::InterviewSummary& item) {
                    return m_cloudSyncService->isKnownCloudDuplicate(QString::fromStdString(item.id));
                }),
            interviews.end());
    }
    m_stats = stats;
    m_isDemoData = isDemo;
    m_interviews.setInterviews(std::move(interviews));
    emit statsChanged();
    emit interviewsChanged();
    setLoading(false);
}

} // namespace devdialogue::viewmodels
