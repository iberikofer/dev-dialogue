#include "services/LocalStore.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <nlohmann/json.hpp>

namespace devdialogue::services {

namespace {

QString defaultBaseDirectory() {
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (baseDir.isEmpty()) {
        baseDir = QDir::homePath() + QStringLiteral("/.devdialogue");
    }
    return baseDir;
}

QString sanitizeProfileFileStem(const QString& normalizedKey) {
    if (normalizedKey.isEmpty() || normalizedKey == QStringLiteral("guest")) {
        return QStringLiteral("guest");
    }
    QString safePrefix;
    safePrefix.reserve(32);
    for (const QChar ch : normalizedKey) {
        if (safePrefix.size() >= 32) {
            break;
        }
        if ((ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
            (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
            ch == QLatin1Char('-') || ch == QLatin1Char('_')) {
            safePrefix.append(ch);
        } else if (safePrefix.isEmpty() || safePrefix.back() != QLatin1Char('_')) {
            safePrefix.append(QLatin1Char('_'));
        }
    }
    while (safePrefix.endsWith(QLatin1Char('_'))) {
        safePrefix.chop(1);
    }
    if (safePrefix.isEmpty()) {
        safePrefix = QStringLiteral("profile");
    }
    const QByteArray digest = QCryptographicHash::hash(normalizedKey.toUtf8(), QCryptographicHash::Sha256).toHex();
    return safePrefix + QLatin1Char('_') + QString::fromLatin1(digest.left(12));
}

std::string toStd(const QString& value) {
    return value.toUtf8().toStdString();
}

QString toQt(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QString readJsonString(const nlohmann::json& obj, const char* key, const QString& fallback = QString()) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_string()) {
        return fallback;
    }
    return toQt(obj[key].get<std::string>());
}

int readJsonInt(const nlohmann::json& obj, const char* key, int fallback = 0) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_number_integer()) {
        return fallback;
    }
    const int val = obj[key].get<int>();
    return val < 0 ? 0 : val;
}

bool readJsonBool(const nlohmann::json& obj, const char* key, bool fallback = false) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_boolean()) {
        return fallback;
    }
    return obj[key].get<bool>();
}

} // namespace

LocalStore::LocalStore(QObject* parent)
    : LocalStore(defaultBaseDirectory(), QStringLiteral("guest"), parent) {}

LocalStore::LocalStore(const QString& storageFilePath, QObject* parent)
    : QObject(parent),
      m_baseDir(QFileInfo(storageFilePath).absolutePath()),
      m_filePath(storageFilePath) {
    load();
}

LocalStore::LocalStore(const QString& baseDir, const QString& profileKey, QObject* parent)
    : QObject(parent),
      m_baseDir(baseDir.trimmed().isEmpty() ? defaultBaseDirectory() : baseDir),
      m_profileKey(profileKey.trimmed().isEmpty() ? QStringLiteral("guest") : profileKey.trimmed()),
      m_filePath(storagePathForProfile(m_baseDir, m_profileKey)) {
    load();
}

QString LocalStore::profileKeyForUser(const std::optional<models::UserProfile>& user) {
    if (!user.has_value()) {
        return QStringLiteral("guest");
    }
    if (user->id == "mock-user-123") {
        return (user->role == models::UserRole::Admin)
                   ? QStringLiteral("demo:admin")
                   : QStringLiteral("demo:candidate");
    }
    const QString id = QString::fromStdString(user->id).trimmed();
    if (!id.isEmpty()) {
        return QStringLiteral("user:") + id;
    }
    const QString email = QString::fromStdString(user->email).trimmed().toLower();
    if (!email.isEmpty()) {
        return QStringLiteral("email:") + email;
    }
    return QStringLiteral("guest");
}

QString LocalStore::storagePathForProfile(const QString& baseDir, const QString& profileKey) {
    const QString effectiveBase = baseDir.trimmed().isEmpty() ? defaultBaseDirectory() : baseDir;
    const QString normalized = profileKey.trimmed().isEmpty()
                                   ? QStringLiteral("guest")
                                   : profileKey.trimmed().toLower();
    const QString fileName = sanitizeProfileFileStem(normalized) + QStringLiteral(".json");
    return QDir(effectiveBase).filePath(QStringLiteral("profiles/") + fileName);
}

void LocalStore::setProfileKey(const QString& profileKey) {
    const QString normalized = profileKey.trimmed().isEmpty()
                                   ? QStringLiteral("guest")
                                   : profileKey.trimmed();
    const QString nextPath = storagePathForProfile(m_baseDir, normalized);
    if (m_profileKey == normalized && m_filePath == nextPath) {
        return;
    }
    m_profileKey = normalized;
    m_filePath = nextPath;
    load();
    emit profileChanged();
    emit storeChanged();
}

void LocalStore::resetToDefaults() {
    m_knownCardIds.clear();
    m_reviewedCardsCount = 0;
    m_preparationAnalyzedCount = 0;
    m_visitedTabs.clear();
    m_studyPlanItems.clear();
    m_dailyState = models::DailyQuestionState{};
    m_unlockedAchievements.clear();
    m_bookmarkedUrls.clear();
    m_notes.clear();
    m_completedInterviewsCount = 0;
    m_bestInterviewScore = 0;
    m_completedInterviewDirections.clear();
    m_blitzBestScore = 0;
    m_blitzBestTimeSeconds = 0;
    m_cloudSyncItems.clear();
}

void LocalStore::load() {
    resetToDefaults();

    QFile file(m_filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }

    const QByteArray raw = file.readAll();
    file.close();
    if (raw.trimmed().isEmpty()) {
        return;
    }

    try {
        const nlohmann::json root = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        if (!root.is_object()) {
            return;
        }

        const int version = readJsonInt(root, "schemaVersion", 0);
        if (version <= 0 || version > CurrentSchemaVersion) {
            return;
        }

        if (root.contains("knownCardIds") && root["knownCardIds"].is_array()) {
            for (const auto& entry : root["knownCardIds"]) {
                if (entry.is_string()) {
                    const QString id = toQt(entry.get<std::string>());
                    if (!id.isEmpty()) {
                        m_knownCardIds.insert(id);
                    }
                }
            }
        }

        m_reviewedCardsCount = readJsonInt(root, "reviewedCardsCount", 0);
        m_preparationAnalyzedCount = readJsonInt(root, "preparationAnalyzedCount", 0);

        if (root.contains("visitedTabs") && root["visitedTabs"].is_array()) {
            for (const auto& entry : root["visitedTabs"]) {
                if (entry.is_string()) {
                    const QString tab = toQt(entry.get<std::string>());
                    if (!tab.isEmpty()) {
                        m_visitedTabs.insert(tab);
                    }
                }
            }
        }

        if (root.contains("studyPlanItems") && root["studyPlanItems"].is_array()) {
            for (const auto& itemJson : root["studyPlanItems"]) {
                if (!itemJson.is_object()) {
                    continue;
                }
                models::StudyPlanItem item;
                item.id = readJsonString(itemJson, "id");
                if (item.id.isEmpty()) {
                    continue;
                }
                item.topicId = readJsonString(itemJson, "topicId");
                item.direction = readJsonString(itemJson, "direction", QStringLiteral("frontend"));
                item.titleEn = readJsonString(itemJson, "titleEn");
                item.titleUk = readJsonString(itemJson, "titleUk");
                item.categoryEn = readJsonString(itemJson, "categoryEn");
                item.categoryUk = readJsonString(itemJson, "categoryUk");
                item.priority = readJsonString(itemJson, "priority", QStringLiteral("medium"));
                item.isManual = readJsonBool(itemJson, "isManual", false);
                item.completed = readJsonBool(itemJson, "completed", false);
                item.addedAtIso = readJsonString(itemJson, "addedAtIso");
                item.completedAtIso = readJsonString(itemJson, "completedAtIso");

                if (itemJson.contains("materials") && itemJson["materials"].is_array()) {
                    for (const auto& matJson : itemJson["materials"]) {
                        if (!matJson.is_object()) {
                            continue;
                        }
                        models::StudyPlanMaterial mat;
                        mat.title = readJsonString(matJson, "title");
                        mat.url = readJsonString(matJson, "url");
                        if (!mat.url.isEmpty()) {
                            item.materials.append(mat);
                        }
                    }
                }
                m_studyPlanItems.append(item);
            }
        }

        if (root.contains("daily") && root["daily"].is_object()) {
            const auto& d = root["daily"];
            m_dailyState.lastAnsweredDate = readJsonString(d, "lastAnsweredDate");
            m_dailyState.lastAnsweredKnown = readJsonBool(d, "lastAnsweredKnown", false);
            m_dailyState.streakCount = readJsonInt(d, "streakCount", 0);
            m_dailyState.bestStreak = readJsonInt(d, "bestStreak", 0);
            if (d.contains("historyDates") && d["historyDates"].is_array()) {
                for (const auto& dt : d["historyDates"]) {
                    if (dt.is_string()) {
                        const QString dateStr = toQt(dt.get<std::string>());
                        if (!dateStr.isEmpty() && !m_dailyState.historyDates.contains(dateStr)) {
                            m_dailyState.historyDates.append(dateStr);
                        }
                    }
                }
            }
        }

        if (root.contains("achievements") && root["achievements"].is_object()) {
            for (auto it = root["achievements"].begin(); it != root["achievements"].end(); ++it) {
                if (it.value().is_string()) {
                    const QString id = toQt(it.key());
                    const QString dateStr = toQt(it.value().get<std::string>());
                    if (!id.isEmpty()) {
                        m_unlockedAchievements.insert(id, dateStr);
                    }
                }
            }
        }

        if (root.contains("bookmarkedUrls") && root["bookmarkedUrls"].is_array()) {
            for (const auto& entry : root["bookmarkedUrls"]) {
                if (entry.is_string()) {
                    const QString url = toQt(entry.get<std::string>());
                    if (!url.isEmpty()) {
                        m_bookmarkedUrls.insert(url);
                    }
                }
            }
        }

        if (root.contains("notes") && root["notes"].is_object()) {
            for (auto it = root["notes"].begin(); it != root["notes"].end(); ++it) {
                models::NoteEntry entry;
                entry.text = readJsonString(it.value(), "text");
                entry.updatedAtIso = readJsonString(it.value(), "updatedAt");
                const QString key = toQt(it.key());
                if (!key.isEmpty() && !entry.text.trimmed().isEmpty()) {
                    m_notes.insert(key, entry);
                }
            }
        }

        if (root.contains("interviews") && root["interviews"].is_object()) {
            const auto& iv = root["interviews"];
            m_completedInterviewsCount = readJsonInt(iv, "completedCount", 0);
            m_bestInterviewScore = readJsonInt(iv, "bestScore", 0);
            if (iv.contains("directions") && iv["directions"].is_array()) {
                for (const auto& d : iv["directions"]) {
                    if (d.is_string()) {
                        const QString dir = toQt(d.get<std::string>());
                        if (!dir.isEmpty()) {
                            m_completedInterviewDirections.insert(dir);
                        }
                    }
                }
            }
        }

        if (root.contains("blitz") && root["blitz"].is_object()) {
            const auto& b = root["blitz"];
            m_blitzBestScore = readJsonInt(b, "bestScore", 0);
            m_blitzBestTimeSeconds = readJsonInt(b, "bestTimeSeconds", 0);
        }

        if (root.contains("cloudSync") && root["cloudSync"].is_object()) {
            const auto& cs = root["cloudSync"];
            const int csVersion = readJsonInt(cs, "version", 0);
            if (csVersion > 0 && csVersion <= CloudSyncSchemaVersion &&
                cs.contains("items") && cs["items"].is_array()) {
                for (const auto& entry : cs["items"]) {
                    if (!entry.is_object()) {
                        continue;
                    }
                    models::CloudSyncQueueItem item;
                    item.clientInterviewId = readJsonString(entry, "clientInterviewId");
                    item.userId = readJsonString(entry, "userId");
                    if (item.clientInterviewId.isEmpty() || item.userId.isEmpty()) {
                        continue;
                    }
                    item.status = models::cloudSyncStatusFromString(readJsonString(entry, "status", QStringLiteral("pending")));
                    item.cloudId = readJsonString(entry, "cloudId");
                    item.retryCount = readJsonInt(entry, "retryCount", 0);
                    item.nextRetryAtIso = readJsonString(entry, "nextRetryAtIso");
                    item.lastError = readJsonString(entry, "lastError");
                    item.updatedAtIso = readJsonString(entry, "updatedAtIso");
                    if (entry.contains("payload") && entry["payload"].is_object()) {
                        entry["payload"].get_to(item.payload);
                    }
                    m_cloudSyncItems.append(std::move(item));
                }
            }
        }
    } catch (const nlohmann::json::exception&) {
        resetToDefaults();
    }
}

void LocalStore::save() {
    const QFileInfo info(m_filePath);
    QDir().mkpath(info.absolutePath());

    nlohmann::json root;
    root["schemaVersion"] = CurrentSchemaVersion;

    nlohmann::json knownArr = nlohmann::json::array();
    for (const QString& id : m_knownCardIds) {
        knownArr.push_back(toStd(id));
    }
    root["knownCardIds"] = knownArr;

    root["reviewedCardsCount"] = m_reviewedCardsCount;
    root["preparationAnalyzedCount"] = m_preparationAnalyzedCount;

    nlohmann::json tabsArr = nlohmann::json::array();
    for (const QString& tab : m_visitedTabs) {
        tabsArr.push_back(toStd(tab));
    }
    root["visitedTabs"] = tabsArr;

    nlohmann::json planArr = nlohmann::json::array();
    for (const auto& item : m_studyPlanItems) {
        nlohmann::json obj;
        obj["id"] = toStd(item.id);
        obj["topicId"] = toStd(item.topicId);
        obj["direction"] = toStd(item.direction);
        obj["titleEn"] = toStd(item.titleEn);
        obj["titleUk"] = toStd(item.titleUk);
        obj["categoryEn"] = toStd(item.categoryEn);
        obj["categoryUk"] = toStd(item.categoryUk);
        obj["priority"] = toStd(item.priority);
        obj["isManual"] = item.isManual;
        obj["completed"] = item.completed;
        obj["addedAtIso"] = toStd(item.addedAtIso);
        obj["completedAtIso"] = toStd(item.completedAtIso);

        nlohmann::json mats = nlohmann::json::array();
        for (const auto& mat : item.materials) {
            mats.push_back({{"title", toStd(mat.title)}, {"url", toStd(mat.url)}});
        }
        obj["materials"] = mats;
        planArr.push_back(obj);
    }
    root["studyPlanItems"] = planArr;

    nlohmann::json historyArr = nlohmann::json::array();
    for (const QString& dt : m_dailyState.historyDates) {
        historyArr.push_back(toStd(dt));
    }
    root["daily"] = {
        {"lastAnsweredDate", toStd(m_dailyState.lastAnsweredDate)},
        {"lastAnsweredKnown", m_dailyState.lastAnsweredKnown},
        {"streakCount", m_dailyState.streakCount},
        {"bestStreak", m_dailyState.bestStreak},
        {"historyDates", historyArr}
    };

    nlohmann::json achObj = nlohmann::json::object();
    for (auto it = m_unlockedAchievements.cbegin(); it != m_unlockedAchievements.cend(); ++it) {
        achObj[toStd(it.key())] = toStd(it.value());
    }
    root["achievements"] = achObj;

    nlohmann::json bookmarksArr = nlohmann::json::array();
    for (const QString& url : m_bookmarkedUrls) {
        bookmarksArr.push_back(toStd(url));
    }
    root["bookmarkedUrls"] = bookmarksArr;

    nlohmann::json notesObj = nlohmann::json::object();
    for (auto it = m_notes.cbegin(); it != m_notes.cend(); ++it) {
        notesObj[toStd(it.key())] = {{"text", toStd(it.value().text)}, {"updatedAt", toStd(it.value().updatedAtIso)}};
    }
    root["notes"] = notesObj;

    nlohmann::json ivDirs = nlohmann::json::array();
    for (const QString& d : m_completedInterviewDirections) {
        ivDirs.push_back(toStd(d));
    }
    root["interviews"] = {
        {"completedCount", m_completedInterviewsCount},
        {"bestScore", m_bestInterviewScore},
        {"directions", ivDirs}
    };

    root["blitz"] = {
        {"bestScore", m_blitzBestScore},
        {"bestTimeSeconds", m_blitzBestTimeSeconds}
    };

    nlohmann::json syncItemsArr = nlohmann::json::array();
    for (const auto& item : m_cloudSyncItems) {
        syncItemsArr.push_back({
            {"clientInterviewId", toStd(item.clientInterviewId)},
            {"userId", toStd(item.userId)},
            {"status", toStd(models::cloudSyncStatusToString(item.status))},
            {"cloudId", toStd(item.cloudId)},
            {"retryCount", item.retryCount},
            {"nextRetryAtIso", toStd(item.nextRetryAtIso)},
            {"lastError", toStd(item.lastError)},
            {"updatedAtIso", toStd(item.updatedAtIso)},
            {"payload", item.payload}
        });
    }
    root["cloudSync"] = {
        {"version", CloudSyncSchemaVersion},
        {"items", syncItemsArr}
    };

    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    const std::string serialized = root.dump(2);
    file.write(serialized.data(), static_cast<qint64>(serialized.size()));
    file.commit();
}

void LocalStore::setCardKnown(const QString& cardId, bool known) {
    if (cardId.isEmpty()) {
        return;
    }
    bool changed = false;
    if (known) {
        if (!m_knownCardIds.contains(cardId)) {
            m_knownCardIds.insert(cardId);
            changed = true;
        }
    } else {
        changed = m_knownCardIds.remove(cardId);
    }
    if (changed) {
        save();
        emit storeChanged();
    }
}

void LocalStore::resetKnownCards(const QSet<QString>& cardIds) {
    bool changed = false;
    for (const QString& id : cardIds) {
        if (m_knownCardIds.remove(id)) {
            changed = true;
        }
    }
    if (changed) {
        save();
        emit storeChanged();
    }
}

void LocalStore::incrementReviewedCardsCount(int delta) {
    if (delta <= 0) {
        return;
    }
    m_reviewedCardsCount += delta;
    save();
    emit storeChanged();
}

void LocalStore::incrementPreparationAnalyzedCount() {
    m_preparationAnalyzedCount += 1;
    save();
    emit storeChanged();
}

bool LocalStore::markTabVisited(const QString& tabKey) {
    if (tabKey.isEmpty() || m_visitedTabs.contains(tabKey)) {
        return false;
    }
    m_visitedTabs.insert(tabKey);
    save();
    emit storeChanged();
    return true;
}

void LocalStore::setStudyPlanItems(const QVector<models::StudyPlanItem>& items) {
    m_studyPlanItems = items;
    save();
    emit storeChanged();
}

void LocalStore::setDailyState(const models::DailyQuestionState& state) {
    m_dailyState = state;
    save();
    emit storeChanged();
}

void LocalStore::setBookmarked(const QString& url, bool bookmarked) {
    if (url.isEmpty()) {
        return;
    }
    const bool changed = bookmarked ? !m_bookmarkedUrls.contains(url) : m_bookmarkedUrls.contains(url);
    if (!changed) {
        return;
    }
    if (bookmarked) {
        m_bookmarkedUrls.insert(url);
    } else {
        m_bookmarkedUrls.remove(url);
    }
    save();
    emit storeChanged();
}

void LocalStore::setNote(const QString& key, const QString& text, const QString& updatedAtIso) {
    if (key.isEmpty()) {
        return;
    }
    if (text.trimmed().isEmpty()) {
        removeNote(key);
        return;
    }
    const auto existing = m_notes.constFind(key);
    if (existing != m_notes.cend() && existing->text == text) {
        return;
    }
    m_notes.insert(key, {text, updatedAtIso});
    save();
    emit storeChanged();
}

void LocalStore::removeNote(const QString& key) {
    if (m_notes.remove(key) > 0) {
        save();
        emit storeChanged();
    }
}

void LocalStore::markAchievementUnlocked(const QString& id, const QString& dateIso) {
    if (id.isEmpty() || m_unlockedAchievements.contains(id)) {
        return;
    }
    m_unlockedAchievements.insert(id, dateIso);
    save();
    emit storeChanged();
}

void LocalStore::recordCompletedInterview(const QString& direction, int score) {
    m_completedInterviewsCount += 1;
    if (score > m_bestInterviewScore) {
        m_bestInterviewScore = score;
    }
    const QString normDir = direction.trimmed().toLower();
    if (!normDir.isEmpty()) {
        m_completedInterviewDirections.insert(normDir);
    }
    save();
    emit storeChanged();
}

void LocalStore::updateBlitzRecord(int score, int elapsedSeconds) {
    m_blitzBestScore = std::max(0, score);
    m_blitzBestTimeSeconds = std::max(0, elapsedSeconds);
    save();
    emit storeChanged();
}

std::optional<models::CloudSyncQueueItem> LocalStore::cloudSyncItem(const QString& clientInterviewId) const {
    for (const auto& item : m_cloudSyncItems) {
        if (item.clientInterviewId == clientInterviewId) {
            return item;
        }
    }
    return std::nullopt;
}

void LocalStore::upsertCloudSyncItem(const models::CloudSyncQueueItem& item) {
    if (item.clientInterviewId.isEmpty() || item.userId.isEmpty()) {
        return;
    }
    bool updated = false;
    for (int i = 0; i < m_cloudSyncItems.size(); ++i) {
        if (m_cloudSyncItems[i].clientInterviewId == item.clientInterviewId &&
            m_cloudSyncItems[i].userId == item.userId) {
            m_cloudSyncItems[i] = item;
            updated = true;
            break;
        }
    }
    if (!updated) {
        m_cloudSyncItems.append(item);
    }
    save();
    emit cloudSyncChanged();
    emit storeChanged();
}

} // namespace devdialogue::services
