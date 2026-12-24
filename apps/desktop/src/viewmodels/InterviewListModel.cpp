#include "viewmodels/InterviewListModel.hpp"

#include "services/ICloudSyncService.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

InterviewListModel::InterviewListModel(QObject* parent) : QAbstractListModel(parent) {}

int InterviewListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant InterviewListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count()) {
        return {};
    }
    const models::InterviewSummary& item = m_interviews[static_cast<std::size_t>(index.row())];

    switch (role) {
    case InterviewIdRole:
        return QString::fromStdString(item.id);
    case DateTextRole:
        return support::formatDateTime(item.createdAt);
    case DirectionRole:
        return support::enumToString(item.direction);
    case LevelRole:
        return support::enumToString(item.level);
    case StatusRole:
        return support::enumToString(item.status);
    case IsCompletedRole:
        return item.status == models::InterviewStatus::Completed;
    case HasScoreRole:
        return item.score.has_value();
    case ScoreRole:
        return item.score.value_or(0);
    case SyncStatusRole:
        return m_cloudSyncService
            ? m_cloudSyncService->statusForInterview(QString::fromStdString(item.id))
            : QString();
    case SyncErrorRole:
        return m_cloudSyncService
            ? m_cloudSyncService->errorForInterview(QString::fromStdString(item.id))
            : QString();
    case IsArchivedRole:
        return item.isArchived;
    default:
        return {};
    }
}

QHash<int, QByteArray> InterviewListModel::roleNames() const {
    return {
        {InterviewIdRole, "interviewId"},
        {DateTextRole, "dateText"},
        {DirectionRole, "direction"},
        {LevelRole, "level"},
        {StatusRole, "status"},
        {IsCompletedRole, "isCompleted"},
        {HasScoreRole, "hasScore"},
        {ScoreRole, "score"},
        {SyncStatusRole, "syncStatus"},
        {SyncErrorRole, "syncError"},
        {IsArchivedRole, "isArchived"},
    };
}

void InterviewListModel::setInterviews(std::vector<models::InterviewSummary> interviews) {
    beginResetModel();
    m_interviews = std::move(interviews);
    endResetModel();
}

void InterviewListModel::setCloudSyncService(services::ICloudSyncService* cloudSyncService) {
    m_cloudSyncService = cloudSyncService;
    refreshSyncStatuses();
}

void InterviewListModel::refreshSyncStatuses() {
    if (m_interviews.empty()) {
        return;
    }
    emit dataChanged(index(0, 0), index(count() - 1, 0), {SyncStatusRole, SyncErrorRole});
}

} // namespace devdialogue::viewmodels
