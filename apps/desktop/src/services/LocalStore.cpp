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

void LocalStore::setProfileKey(const QString& profileKey, bool resetData) {
    const QString normalized = profileKey.trimmed().isEmpty()
                                   ? QStringLiteral("guest")
                                   : profileKey.trimmed();
    const QString nextPath = storagePathForProfile(m_baseDir, normalized);
    if (!resetData && m_profileKey == normalized && m_filePath == nextPath) {
        return;
    }
    m_profileKey = normalized;
    m_filePath = nextPath;
    if (resetData) {
        resetToDefaults();
        if (!m_filePath.isEmpty() && QFile::exists(m_filePath)) {
            QFile::remove(m_filePath);
        }
    } else {
        load();
    }
    emit profileChanged();
    emit storeChanged();
}

void LocalStore::clearCurrentProfileData() {
    resetToDefaults();
    if (!m_filePath.isEmpty() && QFile::exists(m_filePath)) {
        QFile::remove(m_filePath);
    }
    emit profileChanged();
    emit storeChanged();
}

void LocalStore::resetToDefaults() {
    m_knownCardIds.clear();
    m_reviewCardIds.clear();
    m_customCards.clear();
    m_customFolders.clear();
    m_cardFolders.clear();
    m_caseCache.clear();
    m_studyPlans.clear();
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
    m_cloudSyncOutbox.clear();
    m_cachedLeaderboardJson.clear();
    m_cachedAchievementStatsJson.clear();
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

        if (root.contains("reviewCardIds") && root["reviewCardIds"].is_array()) {
            for (const auto& entry : root["reviewCardIds"]) {
                if (entry.is_string()) {
                    const QString id = toQt(entry.get<std::string>());
                    if (!id.isEmpty() && !m_knownCardIds.contains(id)) {
                        m_reviewCardIds.insert(id);
                    }
                }
            }
        }

        if (root.contains("customCards") && root["customCards"].is_array()) {
            for (const auto& cJson : root["customCards"]) {
                if (!cJson.is_object()) continue;
                models::FlashcardItem card;
                card.id = readJsonString(cJson, "id");
                if (card.id.isEmpty()) continue;
                card.direction = readJsonString(cJson, "direction", QStringLiteral("backend"));
                card.topicId = readJsonString(cJson, "topicId");
                card.topicTitleEn = readJsonString(cJson, "topicTitleEn");
                card.topicTitleUk = readJsonString(cJson, "topicTitleUk");
                card.level = readJsonString(cJson, "level", QStringLiteral("middle"));
                card.questionEn = readJsonString(cJson, "questionEn");
                card.questionUk = readJsonString(cJson, "questionUk");
                card.answerEn = readJsonString(cJson, "answerEn");
                card.answerUk = readJsonString(cJson, "answerUk");
                card.resourceTitleEn = readJsonString(cJson, "resourceTitleEn");
                card.resourceTitleUk = readJsonString(cJson, "resourceTitleUk");
                card.resourceUrl = readJsonString(cJson, "resourceUrl");
                card.caseQuestionEn = readJsonString(cJson, "caseQuestionEn");
                card.caseQuestionUk = readJsonString(cJson, "caseQuestionUk");
                card.kind = readJsonString(cJson, "kind", QStringLiteral("classic"));
                card.isCustom = true;
                m_customCards.append(card);
            }
        }

        if (root.contains("customFolders") && root["customFolders"].is_array()) {
            for (const auto& fJson : root["customFolders"]) {
                if (!fJson.is_object()) continue;
                models::CustomFlashcardFolder f;
                f.id = readJsonString(fJson, "id");
                f.name = readJsonString(fJson, "name");
                if (f.id.isEmpty() || f.name.isEmpty()) continue;
                f.color = readJsonString(fJson, "color", QStringLiteral("#3b82f6"));
                f.description = readJsonString(fJson, "description");
                f.createdAtIso = readJsonString(fJson, "createdAtIso");
                m_customFolders.append(f);
            }
        }

        if (root.contains("cardFolders") && root["cardFolders"].is_object()) {
            for (auto it = root["cardFolders"].begin(); it != root["cardFolders"].end(); ++it) {
                if (!it.value().is_array()) continue;
                const QString cardId = toQt(it.key());
                QStringList fIds;
                for (const auto& entry : it.value()) {
                    if (entry.is_string()) {
                        const QString fid = toQt(entry.get<std::string>());
                        if (!fid.isEmpty() && !fIds.contains(fid)) {
                            fIds.append(fid);
                        }
                    }
                }
                if (!cardId.isEmpty() && !fIds.isEmpty()) {
                    m_cardFolders.insert(cardId, fIds);
                }
            }
        }

        if (root.contains("caseCache") && root["caseCache"].is_object()) {
            for (auto it = root["caseCache"].begin(); it != root["caseCache"].end(); ++it) {
                if (!it.value().is_object()) continue;
                const QString cid = toQt(it.key());
                const QString uk = readJsonString(it.value(), "uk");
                const QString en = readJsonString(it.value(), "en");
                if (!cid.isEmpty() && (!uk.isEmpty() || !en.isEmpty())) {
                    m_caseCache.insert(cid, qMakePair(uk, en));
                }
            }
        }

        if (root.contains("studyPlans") && root["studyPlans"].is_array()) {
            for (const auto& pJson : root["studyPlans"]) {
                if (!pJson.is_object()) continue;
                models::StudyPlanBlock p;
                p.id = readJsonString(pJson, "id");
                if (p.id.isEmpty()) continue;
                p.title = readJsonString(pJson, "title");
                p.description = readJsonString(pJson, "description");
                p.direction = readJsonString(pJson, "direction", QStringLiteral("frontend"));
                p.level = readJsonString(pJson, "level", QStringLiteral("junior"));
                p.sourceDescription = readJsonString(pJson, "sourceDescription");
                p.analysisSource = readJsonString(pJson, "analysisSource");
                p.aiParagraphRaw = readJsonString(pJson, "aiParagraphRaw");
                p.folderId = readJsonString(pJson, "folderId");
                p.notes = readJsonString(pJson, "notes");
                p.interviewCompleted = readJsonBool(pJson, "interviewCompleted", false);
                p.createdAtIso = readJsonString(pJson, "createdAtIso");
                p.updatedAtIso = readJsonString(pJson, "updatedAtIso");
                if (pJson.contains("missingFrameworks") && pJson["missingFrameworks"].is_array()) {
                    for (const auto& mf : pJson["missingFrameworks"]) {
                        if (mf.is_string()) p.missingFrameworks.append(toQt(mf.get<std::string>()));
                    }
                }
                if (pJson.contains("flashcardIds") && pJson["flashcardIds"].is_array()) {
                    for (const auto& fid : pJson["flashcardIds"]) {
                        if (fid.is_string()) p.flashcardIds.append(toQt(fid.get<std::string>()));
                    }
                }
                auto readPlanQs = [](const nlohmann::json& arr, bool isGap) {
                    QVector<models::PlanQuestionItem> out;
                    if (!arr.is_array()) return out;
                    for (const auto& qj : arr) {
                        if (!qj.is_object()) continue;
                        models::PlanQuestionItem q;
                        q.id = readJsonString(qj, "id");
                        q.topicId = readJsonString(qj, "topicId");
                        q.tag = readJsonString(qj, "tag");
                        q.question = readJsonString(qj, "question");
                        q.answer = readJsonString(qj, "answer");
                        q.isGap = isGap;
                        q.pinnedToPrompt = readJsonBool(qj, "pinnedToPrompt", false);
                        if (!q.question.isEmpty()) out.append(q);
                    }
                    return out;
                };
                if (pJson.contains("knownQuestions")) p.knownQuestions = readPlanQs(pJson["knownQuestions"], false);
                if (pJson.contains("gapQuestions")) p.gapQuestions = readPlanQs(pJson["gapQuestions"], true);
                if (pJson.contains("topics") && pJson["topics"].is_array()) {
                    for (const auto& tj : pJson["topics"]) {
                        if (!tj.is_object()) continue;
                        models::StudyPlanItem t;
                        t.id = readJsonString(tj, "id");
                        t.topicId = readJsonString(tj, "topicId");
                        t.direction = readJsonString(tj, "direction", p.direction);
                        t.titleEn = readJsonString(tj, "titleEn");
                        t.titleUk = readJsonString(tj, "titleUk");
                        t.categoryEn = readJsonString(tj, "categoryEn");
                        t.categoryUk = readJsonString(tj, "categoryUk");
                        t.priority = readJsonString(tj, "priority", QStringLiteral("medium"));
                        t.isManual = readJsonBool(tj, "isManual", false);
                        t.completed = readJsonBool(tj, "completed", false);
                        t.addedAtIso = readJsonString(tj, "addedAtIso");
                        t.completedAtIso = readJsonString(tj, "completedAtIso");
                        if (tj.contains("materials") && tj["materials"].is_array()) {
                            for (const auto& mj : tj["materials"]) {
                                if (!mj.is_object()) continue;
                                models::StudyPlanMaterial mat{readJsonString(mj, "title"), readJsonString(mj, "url")};
                                if (!mat.url.isEmpty()) t.materials.append(mat);
                            }
                        }
                        if (!t.id.isEmpty()) p.topics.append(t);
                    }
                }
                if (pJson.contains("sessions") && pJson["sessions"].is_array()) {
                    for (const auto& sj : pJson["sessions"]) {
                        if (!sj.is_object()) continue;
                        models::StudyPlanSession s;
                        s.id = readJsonString(sj, "id");
                        s.name = readJsonString(sj, "name");
                        s.cardCount = readJsonInt(sj, "cardCount", 5);
                        s.progressWeight = readJsonInt(sj, "progressWeight", 20);
                        s.completed = readJsonBool(sj, "completed", false);
                        if (sj.contains("cardIds") && sj["cardIds"].is_array()) {
                            for (const auto& cid : sj["cardIds"]) {
                                if (cid.is_string()) s.cardIds.append(toQt(cid.get<std::string>()));
                            }
                        }
                        if (!s.id.isEmpty()) p.sessions.append(s);
                    }
                }
                m_studyPlans.append(p);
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
        if (root.contains("cloudSyncOutbox") && root["cloudSyncOutbox"].is_array()) {
            for (const auto& entry : root["cloudSyncOutbox"]) {
                if (!entry.is_object()) continue;
                CloudSyncItem item;
                item.idempotencyKey = readJsonString(entry, "idempotencyKey");
                item.endpoint = readJsonString(entry, "endpoint");
                item.verb = readJsonString(entry, "verb", QStringLiteral("POST"));
                item.payloadJson = readJsonString(entry, "payloadJson");
                item.updatedAt = readJsonString(entry, "updatedAt");
                item.retryCount = readJsonInt(entry, "retryCount", 0);
                if (!item.idempotencyKey.isEmpty() && !item.endpoint.isEmpty()) {
                    m_cloudSyncOutbox.append(item);
                }
            }
        }
        if (root.contains("cachedLeaderboardJson") && root["cachedLeaderboardJson"].is_string()) {
            m_cachedLeaderboardJson = QString::fromStdString(root["cachedLeaderboardJson"].get<std::string>());
        }
        if (root.contains("cachedAchievementStatsJson") && root["cachedAchievementStatsJson"].is_string()) {
            m_cachedAchievementStatsJson = QString::fromStdString(root["cachedAchievementStatsJson"].get<std::string>());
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

    nlohmann::json reviewArr = nlohmann::json::array();
    for (const QString& id : m_reviewCardIds) {
        reviewArr.push_back(toStd(id));
    }
    root["reviewCardIds"] = reviewArr;

    nlohmann::json customCardsArr = nlohmann::json::array();
    for (const auto& card : m_customCards) {
        customCardsArr.push_back({
            {"id", toStd(card.id)},
            {"direction", toStd(card.direction)},
            {"topicId", toStd(card.topicId)},
            {"topicTitleEn", toStd(card.topicTitleEn)},
            {"topicTitleUk", toStd(card.topicTitleUk)},
            {"level", toStd(card.level)},
            {"questionEn", toStd(card.questionEn)},
            {"questionUk", toStd(card.questionUk)},
            {"answerEn", toStd(card.answerEn)},
            {"answerUk", toStd(card.answerUk)},
            {"resourceTitleEn", toStd(card.resourceTitleEn)},
            {"resourceTitleUk", toStd(card.resourceTitleUk)},
            {"resourceUrl", toStd(card.resourceUrl)},
            {"caseQuestionEn", toStd(card.caseQuestionEn)},
            {"caseQuestionUk", toStd(card.caseQuestionUk)},
            {"kind", toStd(card.kind)}
        });
    }
    root["customCards"] = customCardsArr;

    nlohmann::json foldersArr = nlohmann::json::array();
    for (const auto& f : m_customFolders) {
        foldersArr.push_back({
            {"id", toStd(f.id)},
            {"name", toStd(f.name)},
            {"color", toStd(f.color)},
            {"description", toStd(f.description)},
            {"createdAtIso", toStd(f.createdAtIso)}
        });
    }
    root["customFolders"] = foldersArr;

    nlohmann::json cardFoldersObj = nlohmann::json::object();
    for (auto it = m_cardFolders.cbegin(); it != m_cardFolders.cend(); ++it) {
        nlohmann::json arr = nlohmann::json::array();
        for (const QString& fid : it.value()) {
            arr.push_back(toStd(fid));
        }
        cardFoldersObj[toStd(it.key())] = arr;
    }
    root["cardFolders"] = cardFoldersObj;

    nlohmann::json caseCacheObj = nlohmann::json::object();
    for (auto it = m_caseCache.cbegin(); it != m_caseCache.cend(); ++it) {
        caseCacheObj[toStd(it.key())] = {{"uk", toStd(it.value().first)}, {"en", toStd(it.value().second)}};
    }
    root["caseCache"] = caseCacheObj;

    nlohmann::json studyPlansArr = nlohmann::json::array();
    for (const auto& p : m_studyPlans) {
        nlohmann::json mfArr = nlohmann::json::array();
        for (const QString& mf : p.missingFrameworks) mfArr.push_back(toStd(mf));
        nlohmann::json fcArr = nlohmann::json::array();
        for (const QString& fid : p.flashcardIds) fcArr.push_back(toStd(fid));
        auto writePlanQs = [](const QVector<models::PlanQuestionItem>& list) {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& q : list) {
                arr.push_back({
                    {"id", toStd(q.id)},
                    {"topicId", toStd(q.topicId)},
                    {"tag", toStd(q.tag)},
                    {"question", toStd(q.question)},
                    {"answer", toStd(q.answer)},
                    {"pinnedToPrompt", q.pinnedToPrompt}
                });
            }
            return arr;
        };
        nlohmann::json topicsArr = nlohmann::json::array();
        for (const auto& t : p.topics) {
            nlohmann::json mats = nlohmann::json::array();
            for (const auto& mat : t.materials) {
                mats.push_back({{"title", toStd(mat.title)}, {"url", toStd(mat.url)}});
            }
            topicsArr.push_back({
                {"id", toStd(t.id)},
                {"topicId", toStd(t.topicId)},
                {"direction", toStd(t.direction)},
                {"titleEn", toStd(t.titleEn)},
                {"titleUk", toStd(t.titleUk)},
                {"categoryEn", toStd(t.categoryEn)},
                {"categoryUk", toStd(t.categoryUk)},
                {"priority", toStd(t.priority)},
                {"isManual", t.isManual},
                {"completed", t.completed},
                {"addedAtIso", toStd(t.addedAtIso)},
                {"completedAtIso", toStd(t.completedAtIso)},
                {"materials", mats}
            });
        }
        nlohmann::json sessionsArr = nlohmann::json::array();
        for (const auto& s : p.sessions) {
            nlohmann::json sCardIds = nlohmann::json::array();
            for (const QString& cid : s.cardIds) sCardIds.push_back(toStd(cid));
            sessionsArr.push_back({
                {"id", toStd(s.id)},
                {"name", toStd(s.name)},
                {"cardCount", s.cardCount},
                {"progressWeight", s.progressWeight},
                {"completed", s.completed},
                {"cardIds", sCardIds}
            });
        }
        studyPlansArr.push_back({
            {"id", toStd(p.id)},
            {"title", toStd(p.title)},
            {"description", toStd(p.description)},
            {"direction", toStd(p.direction)},
            {"level", toStd(p.level)},
            {"sourceDescription", toStd(p.sourceDescription)},
            {"analysisSource", toStd(p.analysisSource)},
            {"aiParagraphRaw", toStd(p.aiParagraphRaw)},
            {"missingFrameworks", mfArr},
            {"folderId", toStd(p.folderId)},
            {"flashcardIds", fcArr},
            {"knownQuestions", writePlanQs(p.knownQuestions)},
            {"gapQuestions", writePlanQs(p.gapQuestions)},
            {"topics", topicsArr},
            {"sessions", sessionsArr},
            {"notes", toStd(p.notes)},
            {"interviewCompleted", p.interviewCompleted},
            {"createdAtIso", toStd(p.createdAtIso)},
            {"updatedAtIso", toStd(p.updatedAtIso)}
        });
    }
    root["studyPlans"] = studyPlansArr;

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

    nlohmann::json outboxJson = nlohmann::json::array();
    for (const auto& item : m_cloudSyncOutbox) {
        outboxJson.push_back({
            {"idempotencyKey", item.idempotencyKey.toStdString()},
            {"endpoint", item.endpoint.toStdString()},
            {"verb", item.verb.toStdString()},
            {"payloadJson", item.payloadJson.toStdString()},
            {"updatedAt", item.updatedAt.toStdString()},
            {"retryCount", item.retryCount}
        });
    }
    root["cloudSyncOutbox"] = std::move(outboxJson);
    if (!m_cachedLeaderboardJson.isEmpty()) {
        root["cachedLeaderboardJson"] = m_cachedLeaderboardJson.toStdString();
    }
    if (!m_cachedAchievementStatsJson.isEmpty()) {
        root["cachedAchievementStatsJson"] = m_cachedAchievementStatsJson.toStdString();
    }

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
        if (m_reviewCardIds.remove(cardId)) {
            changed = true;
        }
    } else {
        if (m_knownCardIds.remove(cardId)) {
            changed = true;
        }
        if (!m_reviewCardIds.contains(cardId)) {
            m_reviewCardIds.insert(cardId);
            changed = true;
        }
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
        if (m_reviewCardIds.remove(id)) {
            changed = true;
        }
    }
    if (changed) {
        save();
        emit storeChanged();
    }
}

void LocalStore::addCustomCards(const QVector<models::FlashcardItem>& cards) {
    if (cards.isEmpty()) {
        return;
    }
    for (auto card : cards) {
        if (card.id.isEmpty()) continue;
        card.isCustom = true;
        bool updated = false;
        for (auto& existing : m_customCards) {
            if (existing.id == card.id) {
                existing = card;
                updated = true;
                break;
            }
        }
        if (!updated) {
            m_customCards.prepend(card);
        }
    }
    save();
    emit storeChanged();
}

void LocalStore::removeCustomCard(const QString& cardId) {
    if (cardId.isEmpty()) return;
    bool removed = false;
    for (int i = 0; i < m_customCards.size(); ++i) {
        if (m_customCards.at(i).id == cardId) {
            m_customCards.removeAt(i);
            removed = true;
            break;
        }
    }
    if (removed) {
        m_knownCardIds.remove(cardId);
        m_reviewCardIds.remove(cardId);
        m_cardFolders.remove(cardId);
        m_caseCache.remove(cardId);
        save();
        emit storeChanged();
    }
}

void LocalStore::updateCardCaseQuestion(const QString& cardId, const QString& caseUk, const QString& caseEn) {
    if (cardId.isEmpty()) return;
    auto entry = m_caseCache.value(cardId);
    if (!caseUk.isEmpty()) entry.first = caseUk;
    if (!caseEn.isEmpty()) entry.second = caseEn;
    m_caseCache.insert(cardId, entry);
    for (auto& c : m_customCards) {
        if (c.id == cardId) {
            if (!caseUk.isEmpty()) c.caseQuestionUk = caseUk;
            if (!caseEn.isEmpty()) c.caseQuestionEn = caseEn;
            break;
        }
    }
    save();
    emit storeChanged();
}

QString LocalStore::cachedCaseQuestion(const QString& cardId, bool uk) const {
    if (!m_caseCache.contains(cardId)) return QString();
    const auto pair = m_caseCache.value(cardId);
    return uk ? (!pair.first.isEmpty() ? pair.first : pair.second)
              : (!pair.second.isEmpty() ? pair.second : pair.first);
}

void LocalStore::upsertCustomFolder(const models::CustomFlashcardFolder& folder) {
    if (folder.id.isEmpty() || folder.name.trimmed().isEmpty()) return;
    bool updated = false;
    for (auto& existing : m_customFolders) {
        if (existing.id == folder.id) {
            existing = folder;
            updated = true;
            break;
        }
    }
    if (!updated) {
        m_customFolders.append(folder);
    }
    save();
    emit storeChanged();
}

void LocalStore::removeCustomFolder(const QString& folderId) {
    if (folderId.isEmpty()) return;
    bool removed = false;
    for (int i = 0; i < m_customFolders.size(); ++i) {
        if (m_customFolders.at(i).id == folderId) {
            m_customFolders.removeAt(i);
            removed = true;
            break;
        }
    }
    if (removed) {
        for (auto it = m_cardFolders.begin(); it != m_cardFolders.end(); ) {
            it.value().removeAll(folderId);
            if (it.value().isEmpty()) {
                it = m_cardFolders.erase(it);
            } else {
                ++it;
            }
        }
        save();
        emit storeChanged();
    }
}

void LocalStore::setCardInFolder(const QString& cardId, const QString& folderId, bool inFolder) {
    if (cardId.isEmpty() || folderId.isEmpty()) return;
    QStringList list = m_cardFolders.value(cardId);
    bool changed = false;
    if (inFolder) {
        if (!list.contains(folderId)) {
            list.append(folderId);
            m_cardFolders.insert(cardId, list);
            changed = true;
        }
    } else {
        if (list.removeAll(folderId) > 0) {
            if (list.isEmpty()) m_cardFolders.remove(cardId);
            else m_cardFolders.insert(cardId, list);
            changed = true;
        }
    }
    if (changed) {
        save();
        emit storeChanged();
    }
}

void LocalStore::upsertStudyPlan(const models::StudyPlanBlock& plan) {
    if (plan.id.isEmpty()) return;
    bool updated = false;
    for (auto& existing : m_studyPlans) {
        if (existing.id == plan.id) {
            existing = plan;
            updated = true;
            break;
        }
    }
    if (!updated) {
        m_studyPlans.prepend(plan);
    }
    save();
    emit storeChanged();
}

void LocalStore::removeStudyPlan(const QString& planId) {
    if (planId.isEmpty()) return;
    for (int i = 0; i < m_studyPlans.size(); ++i) {
        if (m_studyPlans.at(i).id == planId) {
            m_studyPlans.removeAt(i);
            save();
            emit storeChanged();
            return;
        }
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

void LocalStore::enqueueCloudSync(const CloudSyncItem& item) {
    if (item.idempotencyKey.isEmpty() || item.endpoint.isEmpty()) {
        return;
    }
    bool updated = false;
    for (auto& existing : m_cloudSyncOutbox) {
        if (existing.idempotencyKey == item.idempotencyKey) {
            existing = item;
            updated = true;
            break;
        }
    }
    if (!updated) {
        m_cloudSyncOutbox.append(item);
    }
    save();
    emit cloudSyncEnqueued();
}

void LocalStore::removeCloudSyncItem(const QString& idempotencyKey) {
    for (int i = 0; i < m_cloudSyncOutbox.size(); ++i) {
        if (m_cloudSyncOutbox.at(i).idempotencyKey == idempotencyKey) {
            m_cloudSyncOutbox.removeAt(i);
            save();
            return;
        }
    }
}

void LocalStore::incrementCloudSyncRetry(const QString& idempotencyKey) {
    for (auto& item : m_cloudSyncOutbox) {
        if (item.idempotencyKey == idempotencyKey) {
            item.retryCount += 1;
            if (item.retryCount > 12) {
                removeCloudSyncItem(idempotencyKey);
                return;
            }
            save();
            return;
        }
    }
}

void LocalStore::setCachedLeaderboardJson(const QString& json) {
    if (m_cachedLeaderboardJson == json) {
        return;
    }
    m_cachedLeaderboardJson = json;
    save();
}

void LocalStore::setCachedAchievementStatsJson(const QString& json) {
    if (m_cachedAchievementStatsJson == json) {
        return;
    }
    m_cachedAchievementStatsJson = json;
    save();
}

} // namespace devdialogue::services
