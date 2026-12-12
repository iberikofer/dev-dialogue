#include "viewmodels/PreparationViewModel.hpp"

#include <QPointer>
#include <QRegularExpression>
#include <QUuid>
#include <QVariantMap>

#include "network/NetworkEndpoints.hpp"
#include "services/TrainingQuestionBank.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

namespace {

QString jsonStr(const nlohmann::json& obj, const char* key, const QString& fallback = QString()) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_string()) {
        return fallback;
    }
    return QString::fromStdString(obj[key].get<std::string>()).trimmed();
}

QString composeProfileText(const QVariantMap& profile, bool isUk) {
    const QString targetRole = profile.value(QStringLiteral("targetRole")).toString().trimmed();
    const QStringList known = profile.value(QStringLiteral("knownSkills")).toStringList();
    const QStringList unknown = profile.value(QStringLiteral("unknownSkills")).toStringList();
    const QString exp = profile.value(QStringLiteral("experienceSummary")).toString().trimmed();
    const QString edited = profile.value(QStringLiteral("editedSummary")).toString().trimmed();

    QStringList parts;
    if (!targetRole.isEmpty()) {
        parts.append((isUk ? QStringLiteral("Цільова вакансія: ") : QStringLiteral("Target role: ")) + targetRole);
    }
    if (!known.isEmpty()) {
        parts.append((isUk ? QStringLiteral("Знаю технології: ") : QStringLiteral("Known stack: ")) + known.join(QStringLiteral(", ")));
    }
    if (!unknown.isEmpty()) {
        parts.append((isUk ? QStringLiteral("Ще не знаю: ") : QStringLiteral("Not yet familiar with: ")) + unknown.join(QStringLiteral(", ")));
    }
    if (!exp.isEmpty()) {
        parts.append(exp);
    } else if (!edited.isEmpty()) {
        parts.append(edited);
    }
    return parts.join(QStringLiteral(". "));
}

QString defaultPlanTitle(const QString& direction, const QString& level) {
    QString dirTitle = direction;
    if (direction == QLatin1String("frontend")) dirTitle = QStringLiteral("Frontend");
    else if (direction == QLatin1String("backend")) dirTitle = QStringLiteral("Backend");
    else if (direction == QLatin1String("devops")) dirTitle = QStringLiteral("DevOps");
    else if (direction == QLatin1String("qa")) dirTitle = QStringLiteral("QA");
    else if (direction == QLatin1String("pm")) dirTitle = QStringLiteral("PM");

    QString lvlTitle = level;
    if (!lvlTitle.isEmpty()) {
        lvlTitle[0] = lvlTitle[0].toUpper();
    }
    return lvlTitle + QStringLiteral(" ") + dirTitle;
}

QVariantList planQuestionsToVariant(const QVector<models::PlanQuestionItem>& list) {
    QVariantList out;
    out.reserve(list.size());
    for (const auto& q : list) {
        QVariantMap m;
        m[QStringLiteral("id")] = q.id;
        m[QStringLiteral("topicId")] = q.topicId;
        m[QStringLiteral("tag")] = q.tag;
        m[QStringLiteral("question")] = q.question;
        m[QStringLiteral("answer")] = q.answer;
        m[QStringLiteral("isGap")] = q.isGap;
        out.append(m);
    }
    return out;
}

} // namespace

PreparationViewModel::PreparationViewModel(
    std::shared_ptr<services::IPreparationService> service,
    NavigationViewModel* navigation,
    QObject* parent
) : QObject(parent),
    m_service(std::move(service)),
    m_navigation(navigation) {
    updateValidation();
}

void PreparationViewModel::setPlanTitle(const QString& title) {
    if (m_planTitle != title) {
        m_planTitle = title;
        emit planTitleChanged();
    }
}

void PreparationViewModel::setDirection(const QString& dir) {
    if (m_direction != dir) {
        m_direction = dir;
        emit directionChanged();
    }
}

void PreparationViewModel::setLevel(const QString& lvl) {
    if (m_level != lvl) {
        m_level = lvl;
        emit levelChanged();
    }
}

void PreparationViewModel::setLanguage(const QString& lang) {
    if (m_language != lang) {
        m_language = lang;
        emit languageChanged();
        emit uiLanguageChanged();
        updateValidation();
    }
}

void PreparationViewModel::setUiLanguage(const QString& lang) {
    setLanguage(lang);
}

void PreparationViewModel::setUserDescription(const QString& desc) {
    if (m_userDescription != desc) {
        m_userDescription = desc;
        emit userDescriptionChanged();
        updateValidation();
    }
}

bool PreparationViewModel::isValidInput() const {
    return m_isValidInput;
}

QString PreparationViewModel::validationMessage() const {
    return m_validationMessage;
}

void PreparationViewModel::updateValidation() {
    const int len = charCount();
    const bool isUk = m_language.trimmed().toLower() != QStringLiteral("en");

    bool valid = true;
    QString msg;

    if (len == 0) {
        valid = false;
        msg = isUk ? QStringLiteral("Введіть опис ваших навичок та технологічного стеку.")
                   : QStringLiteral("Enter a description of your skills and tech stack.");
    } else if (len < MinDescriptionLength) {
        valid = false;
        msg = isUk ? QStringLiteral("Опишіть детальніше (ще мінімум %1 символів).").arg(MinDescriptionLength - len)
                   : QStringLiteral("Please describe in more detail (at least %1 more characters).").arg(MinDescriptionLength - len);
    } else if (len > MaxDescriptionLength) {
        valid = false;
        msg = isUk ? QStringLiteral("Перевищено ліміт на %1 символів (максимум %2).").arg(len - MaxDescriptionLength).arg(MaxDescriptionLength)
                   : QStringLiteral("Exceeded limit by %1 characters (max %2).").arg(len - MaxDescriptionLength).arg(MaxDescriptionLength);
    }

    if (m_isValidInput != valid || m_validationMessage != msg) {
        m_isValidInput = valid;
        m_validationMessage = msg;
        emit validationChanged();
    }
}

void PreparationViewModel::setAnalyzing(bool analyzing) {
    if (m_isAnalyzing != analyzing) {
        m_isAnalyzing = analyzing;
        emit analyzingChanged();
    }
}

void PreparationViewModel::setErrorMessage(const QString& msg) {
    if (m_errorMessage != msg) {
        m_errorMessage = msg;
        emit errorMessageChanged();
    }
}

QString PreparationViewModel::renderInteractiveParagraphHtml(
    const QString& rawText,
    const QVector<models::PlanQuestionItem>& gapQuestions,
    const QVector<models::PlanQuestionItem>& knownQuestions) {
    if (rawText.trimmed().isEmpty()) {
        return QString();
    }

    QString escaped = rawText.toHtmlEscaped();
    // Convert [[id|Label]] markers into clickable styled HTML links.
    static const QRegularExpression re(QStringLiteral(R"(\[\[([^|\]]+)\|([^\]]+)\]\])"));
    int linkCount = 0;
    QString out;
    int lastPos = 0;
    auto it = re.globalMatch(escaped);
    while (it.hasNext()) {
        const auto m = it.next();
        out += escaped.mid(lastPos, m.capturedStart() - lastPos);
        const QString qId = m.captured(1).trimmed();
        const QString label = m.captured(2).trimmed();
        const bool isGap = qId.startsWith(QLatin1String("gap"), Qt::CaseInsensitive);
        const QString color = isGap ? QStringLiteral("#fbbf24") : QStringLiteral("#60a5fa");
        out += QStringLiteral("<a href=\"question:%1\" style=\"color:%2; text-decoration:underline;\">%3</a>")
                   .arg(qId, color, label);
        ++linkCount;
        lastPos = static_cast<int>(m.capturedEnd());
    }
    out += escaped.mid(lastPos);

    // If the model didn't embed explicit [[id|Label]] links, append quick clickable jumps.
    if (linkCount == 0 && (!gapQuestions.isEmpty() || !knownQuestions.isEmpty())) {
        QStringList refs;
        for (int i = 0; i < std::min<int>(3, static_cast<int>(gapQuestions.size())); ++i) {
            const auto& g = gapQuestions.at(i);
            const QString label = !g.tag.isEmpty() ? g.tag : g.id;
            refs.append(QStringLiteral("<a href=\"question:%1\" style=\"color:#fbbf24; text-decoration:underline;\">%2</a>")
                            .arg(g.id, label.toHtmlEscaped()));
        }
        for (int i = 0; i < std::min<int>(2, static_cast<int>(knownQuestions.size())); ++i) {
            const auto& k = knownQuestions.at(i);
            const QString label = !k.tag.isEmpty() ? k.tag : k.id;
            refs.append(QStringLiteral("<a href=\"question:%1\" style=\"color:#60a5fa; text-decoration:underline;\">%2</a>")
                            .arg(k.id, label.toHtmlEscaped()));
        }
        if (!refs.isEmpty()) {
            out += QStringLiteral(" — ") + refs.join(QStringLiteral(", "));
        }
    }

    return out;
}

void PreparationViewModel::analyze() {
    if (!m_isValidInput || m_isAnalyzing || !m_service) {
        return;
    }

    setAnalyzing(true);
    setErrorMessage(QString());

    const uint64_t reqId = ++m_currentRequestId;
    QPointer<PreparationViewModel> guard(this);

    m_service->analyzeProfile(m_direction, m_level, m_userDescription, m_language,
        [guard, reqId](const models::PreparationPlanResult& baseResult, const QString& error) {
            if (!guard || guard->m_currentRequestId != reqId) {
                return;
            }
            if (!error.isEmpty()) {
                guard->onAnalysisCompleted(baseResult, error);
                return;
            }

            // If local backend API is online, ask Ollama for rich AI analysis + questions + flashcards.
            if (guard->m_apiClient && guard->m_apiClient->isOnline()) {
                nlohmann::json libTopics = nlohmann::json::array();
                for (const auto& t : baseResult.topics) {
                    libTopics.push_back({
                        {"id", t.id.toStdString()},
                        {"title", t.title.toStdString()}
                    });
                }
                nlohmann::json reqBody = {
                    {"direction", guard->m_direction.toStdString()},
                    {"level", guard->m_level.toStdString()},
                    {"language", guard->m_language.toStdString()},
                    {"planName", guard->m_planTitle.trimmed().toStdString()},
                    {"description", guard->m_userDescription.trimmed().toStdString()},
                    {"libraryTopics", libTopics}
                };
                guard->m_apiClient->post<nlohmann::json, nlohmann::json>(
                    network::endpoints::api::PreparationAnalyze,
                    reqBody,
                    [guard, reqId, baseResult](const std::variant<nlohmann::json, models::ApiError>& res) {
                        if (!guard || guard->m_currentRequestId != reqId) {
                            return;
                        }
                        if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                            guard->applyAiAnalysisJson(baseResult, *json);
                        } else {
                            // Seamless offline fallback
                            guard->onAnalysisCompleted(baseResult, QString());
                        }
                    });
                return;
            }

            guard->onAnalysisCompleted(baseResult, QString());
        });
}

void PreparationViewModel::applyAiAnalysisJson(
    const models::PreparationPlanResult& baseCatalog,
    const nlohmann::json& aiJson) {
    setAnalyzing(false);

    const bool isUk = m_language.trimmed().toLower() != QStringLiteral("en");
    const QString modelName = jsonStr(aiJson, "model", QStringLiteral("AI"));
    const QString resolvedTitle = !m_planTitle.trimmed().isEmpty()
                                      ? m_planTitle.trimmed()
                                      : jsonStr(aiJson, "planTitle", defaultPlanTitle(m_direction, m_level));
    const QString aiParaRaw = jsonStr(aiJson, "aiParagraph", baseCatalog.summary);

    QStringList missingFw;
    if (aiJson.contains("missingFrameworks") && aiJson["missingFrameworks"].is_array()) {
        for (const auto& entry : aiJson["missingFrameworks"]) {
            if (entry.is_string()) {
                const QString fw = QString::fromStdString(entry.get<std::string>()).trimmed();
                if (!fw.isEmpty() && !missingFw.contains(fw)) {
                    missingFw.append(fw);
                }
            }
        }
    }

    // Build lookup of AI topic assessments keyed by Library topicId
    QHash<QString, QPair<QString, QString>> aiAssess;
    if (aiJson.contains("topicAssessments") && aiJson["topicAssessments"].is_array()) {
        for (const auto& t : aiJson["topicAssessments"]) {
            const QString tid = jsonStr(t, "topicId");
            if (!tid.isEmpty()) {
                aiAssess.insert(tid, qMakePair(jsonStr(t, "status", QStringLiteral("not_mentioned")),
                                               jsonStr(t, "reason")));
            }
        }
    }

    // Merge AI assessments with guaranteed real Library URLs from baseCatalog
    models::PreparationPlanResult merged = baseCatalog;
    merged.summary = aiParaRaw;
    int covered = 0;
    for (auto& topic : merged.topics) {
        if (aiAssess.contains(topic.id)) {
            const auto& [st, reason] = aiAssess.value(topic.id);
            if (st == QLatin1String("known")) {
                topic.status = models::PreparationTopicStatus::Known;
            } else if (st == QLatin1String("unclear")) {
                topic.status = models::PreparationTopicStatus::Unclear;
            } else {
                topic.status = models::PreparationTopicStatus::NotMentioned;
            }
            if (!reason.isEmpty()) {
                topic.reason = reason;
            }
        }
        if (topic.status == models::PreparationTopicStatus::Known) {
            ++covered;
        }
    }
    merged.coveredTopics = covered;

    // Parse AI known & gap questions
    auto parseQuestions = [](const nlohmann::json& root, const char* key, bool isGap, const QString& prefix) {
        QVector<models::PlanQuestionItem> out;
        if (root.contains(key) && root[key].is_array()) {
            int idx = 1;
            for (const auto& qj : root[key]) {
                models::PlanQuestionItem q;
                q.id = jsonStr(qj, "id", prefix + QString::number(idx));
                q.topicId = jsonStr(qj, "topicId");
                q.tag = jsonStr(qj, "tag");
                q.question = jsonStr(qj, "question");
                q.answer = jsonStr(qj, "answer");
                q.isGap = isGap;
                if (!q.question.isEmpty()) {
                    out.append(q);
                    ++idx;
                }
            }
        }
        return out;
    };

    QVector<models::PlanQuestionItem> knownQs = parseQuestions(aiJson, "knownQuestions", false, QStringLiteral("known-"));
    QVector<models::PlanQuestionItem> gapQs = parseQuestions(aiJson, "gapQuestions", true, QStringLiteral("gap-"));

    // Parse AI-generated flashcards for this study plan
    QVector<models::FlashcardItem> genCards;
    if (aiJson.contains("flashcards") && aiJson["flashcards"].is_array()) {
        for (const auto& fc : aiJson["flashcards"]) {
            const QString q = jsonStr(fc, "question");
            const QString a = jsonStr(fc, "answer");
            if (q.isEmpty() || a.isEmpty()) continue;
            models::FlashcardItem card;
            card.id = QStringLiteral("plan-ai-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
            card.direction = m_direction;
            card.level = jsonStr(fc, "level", m_level);
            card.questionUk = q;
            card.questionEn = q;
            card.answerUk = a;
            card.answerEn = a;
            const QString caseQ = jsonStr(fc, "caseQuestion");
            card.caseQuestionUk = caseQ;
            card.caseQuestionEn = caseQ;
            card.kind = jsonStr(fc, "kind", QStringLiteral("classic"));
            card.isCustom = true;
            genCards.append(card);
        }
    }

    // Populate recommended/covered topic lists (reusing exact same structure)
    QVariantList recList;
    QVariantList covList;
    for (const auto& topic : merged.topics) {
        QVariantMap map;
        map[QStringLiteral("id")] = topic.id;
        map[QStringLiteral("title")] = topic.title;
        map[QStringLiteral("category")] = topic.category;
        map[QStringLiteral("titleEn")] = topic.titleEn;
        map[QStringLiteral("titleUk")] = topic.titleUk;
        map[QStringLiteral("categoryEn")] = topic.categoryEn;
        map[QStringLiteral("categoryUk")] = topic.categoryUk;
        map[QStringLiteral("reason")] = topic.reason;
        map[QStringLiteral("priority")] = topic.priority == models::TopicPriority::High
                                              ? QStringLiteral("high")
                                              : (topic.priority == models::TopicPriority::Low ? QStringLiteral("low") : QStringLiteral("medium"));
        map[QStringLiteral("priorityText")] = topic.priority == models::TopicPriority::High
                                                  ? (isUk ? QStringLiteral("Високий пріоритет") : QStringLiteral("High priority"))
                                                  : (topic.priority == models::TopicPriority::Low
                                                         ? (isUk ? QStringLiteral("Базовий пріоритет") : QStringLiteral("Low priority"))
                                                         : (isUk ? QStringLiteral("Середній пріоритет") : QStringLiteral("Medium priority")));
        map[QStringLiteral("status")] = topic.status == models::PreparationTopicStatus::Known
                                            ? QStringLiteral("known")
                                            : (topic.status == models::PreparationTopicStatus::Unclear ? QStringLiteral("unclear") : QStringLiteral("not_mentioned"));
        map[QStringLiteral("statusText")] = topic.status == models::PreparationTopicStatus::Known
                                                ? (isUk ? QStringLiteral("Уже покрито") : QStringLiteral("Already covered"))
                                                : (topic.status == models::PreparationTopicStatus::Unclear
                                                       ? (isUk ? QStringLiteral("Потребує повторення") : QStringLiteral("Needs review"))
                                                       : (isUk ? QStringLiteral("Не згадано в описі") : QStringLiteral("Not mentioned")));
        QVariantList matList;
        for (const auto& mat : topic.materials) {
            matList.append(QVariantMap{{QStringLiteral("title"), mat.title}, {QStringLiteral("url"), mat.url}});
        }
        map[QStringLiteral("materials")] = matList;
        if (topic.status == models::PreparationTopicStatus::Known) covList.append(map);
        else recList.append(map);
    }

    m_summaryText = aiParaRaw;
    m_totalTopicsCount = merged.totalTopics;
    m_coveredTopicsCount = merged.coveredTopics;
    m_recommendedTopics = recList;
    m_coveredTopics = covList;

    const QString sourceBadge = (isUk ? QStringLiteral("AI-аналіз · ") : QStringLiteral("AI analysis · ")) + modelName;
    finalizeAndPersistStudyPlan(resolvedTitle, aiParaRaw, sourceBadge, missingFw, knownQs, gapQs, genCards);
}

void PreparationViewModel::onAnalysisCompleted(const models::PreparationPlanResult& result, const QString& error) {
    setAnalyzing(false);

    if (!error.isEmpty()) {
        setErrorMessage(error);
        m_hasResult = false;
        emit resultChanged();
        return;
    }

    m_summaryText = result.summary;
    m_totalTopicsCount = result.totalTopics;
    m_coveredTopicsCount = result.coveredTopics;

    QVariantList recList;
    QVariantList covList;
    QSet<QString> knownTopicIds;
    QSet<QString> gapTopicIds;
    QStringList missingFw;

    const bool isUk = m_language.trimmed().toLower() != QStringLiteral("en");

    for (const auto& topic : result.topics) {
        QVariantMap map;
        map[QStringLiteral("id")] = topic.id;
        map[QStringLiteral("title")] = topic.title;
        map[QStringLiteral("category")] = topic.category;
        map[QStringLiteral("titleEn")] = topic.titleEn;
        map[QStringLiteral("titleUk")] = topic.titleUk;
        map[QStringLiteral("categoryEn")] = topic.categoryEn;
        map[QStringLiteral("categoryUk")] = topic.categoryUk;
        map[QStringLiteral("reason")] = topic.reason;

        QString priorityStr;
        QString priorityText;
        switch (topic.priority) {
        case models::TopicPriority::High:
            priorityStr = QStringLiteral("high");
            priorityText = isUk ? QStringLiteral("Високий пріоритет") : QStringLiteral("High priority");
            break;
        case models::TopicPriority::Medium:
            priorityStr = QStringLiteral("medium");
            priorityText = isUk ? QStringLiteral("Середній пріоритет") : QStringLiteral("Medium priority");
            break;
        case models::TopicPriority::Low:
            priorityStr = QStringLiteral("low");
            priorityText = isUk ? QStringLiteral("Базовий пріоритет") : QStringLiteral("Low priority");
            break;
        }
        map[QStringLiteral("priority")] = priorityStr;
        map[QStringLiteral("priorityText")] = priorityText;

        QString statusStr;
        QString statusText;
        switch (topic.status) {
        case models::PreparationTopicStatus::Known:
            statusStr = QStringLiteral("known");
            statusText = isUk ? QStringLiteral("Уже покрито") : QStringLiteral("Already covered");
            knownTopicIds.insert(topic.id);
            break;
        case models::PreparationTopicStatus::Unclear:
            statusStr = QStringLiteral("unclear");
            statusText = isUk ? QStringLiteral("Потребує повторення") : QStringLiteral("Needs review");
            gapTopicIds.insert(topic.id);
            missingFw.append(topic.title);
            break;
        case models::PreparationTopicStatus::NotMentioned:
            statusStr = QStringLiteral("not_mentioned");
            statusText = isUk ? QStringLiteral("У вашому описі це не згадано") : QStringLiteral("Not mentioned in your description");
            gapTopicIds.insert(topic.id);
            missingFw.append(topic.title);
            break;
        }
        map[QStringLiteral("status")] = statusStr;
        map[QStringLiteral("statusText")] = statusText;

        QVariantList matList;
        for (const auto& mat : topic.materials) {
            QVariantMap matMap;
            matMap[QStringLiteral("title")] = mat.title;
            matMap[QStringLiteral("url")] = mat.url;
            matList.append(matMap);
        }
        map[QStringLiteral("materials")] = matList;

        if (topic.status == models::PreparationTopicStatus::Known) {
            covList.append(map);
        } else {
            recList.append(map);
        }
    }

    m_recommendedTopics = recList;
    m_coveredTopics = covList;

    // Build fallback known & gap questions directly from TrainingQuestionBank
    QVector<models::PlanQuestionItem> knownQs;
    QVector<models::PlanQuestionItem> gapQs;
    const auto allBank = services::training_bank::allFlashcards();
    int kIdx = 1;
    int gIdx = 1;
    for (const auto& card : allBank) {
        if (card.direction != m_direction) continue;
        if (knownTopicIds.contains(card.topicId) && knownQs.size() < 4) {
            knownQs.append({
                QStringLiteral("known-") + QString::number(kIdx++),
                card.topicId,
                isUk ? card.topicTitleUk : card.topicTitleEn,
                isUk ? card.questionUk : card.questionEn,
                isUk ? card.answerUk : card.answerEn,
                false
            });
        } else if (gapTopicIds.contains(card.topicId) && gapQs.size() < 6) {
            gapQs.append({
                QStringLiteral("gap-") + QString::number(gIdx++),
                card.topicId,
                isUk ? card.topicTitleUk : card.topicTitleEn,
                isUk ? card.questionUk : card.questionEn,
                isUk ? card.answerUk : card.answerEn,
                true
            });
        }
    }

    // Build rich interactive paragraph with unique inline [[id|Label]] references
    QString rawPara = result.summary;
    if (!gapQs.isEmpty()) {
        QStringList gapLinks;
        QSet<QString> seenTags;
        for (const auto& gq : gapQs) {
            const QString normTag = gq.tag.trimmed().toLower();
            if (seenTags.contains(normTag)) continue;
            seenTags.insert(normTag);
            gapLinks.append(QStringLiteral("[[%1|%2]]").arg(gq.id, gq.tag));
            if (gapLinks.size() >= 3) break;
        }
        if (!gapLinks.isEmpty()) {
            rawPara += (isUk ? QStringLiteral(" Рекомендуємо першочергово підтягнути: ")
                             : QStringLiteral(" Focus first on: "))
                       + gapLinks.join(QStringLiteral(", ")) + QStringLiteral(".");
        }
    }
    if (!knownQs.isEmpty()) {
        rawPara += (isUk ? QStringLiteral(" Також перевірте впевненість у знайомих темах: ")
                         : QStringLiteral(" Also verify your grasp of familiar topics: "))
                   + QStringLiteral("[[%1|%2]].").arg(knownQs.first().id, knownQs.first().tag);
    }

    const QString resolvedTitle = !m_planTitle.trimmed().isEmpty()
                                      ? m_planTitle.trimmed()
                                      : defaultPlanTitle(m_direction, m_level);
    const QString sourceBadge = isUk ? QStringLiteral("Офлайн-аналіз") : QStringLiteral("Offline analysis");

    finalizeAndPersistStudyPlan(resolvedTitle, rawPara, sourceBadge, missingFw, knownQs, gapQs, {});
}

void PreparationViewModel::finalizeAndPersistStudyPlan(
    const QString& resolvedTitle,
    const QString& aiParagraphRaw,
    const QString& sourceBadge,
    const QStringList& missingFw,
    const QVector<models::PlanQuestionItem>& knownQs,
    const QVector<models::PlanQuestionItem>& gapQs,
    const QVector<models::FlashcardItem>& generatedCards) {
    const bool isUk = m_language.trimmed().toLower() != QStringLiteral("en");

    // Supplement with bank questions without duplicating questions between gap and known lists
    QSet<QString> seenQuestionKeys;
    QVector<models::PlanQuestionItem> finalGap;
    for (auto q : gapQs) {
        const QString key = q.question.trimmed().toLower();
        if (key.isEmpty() || seenQuestionKeys.contains(key)) continue;
        seenQuestionKeys.insert(key);
        q.isGap = true;
        finalGap.append(q);
    }
    QVector<models::PlanQuestionItem> finalKnown;
    for (auto q : knownQs) {
        const QString key = q.question.trimmed().toLower();
        if (key.isEmpty() || seenQuestionKeys.contains(key)) continue;
        seenQuestionKeys.insert(key);
        q.isGap = false;
        finalKnown.append(q);
    }

    if (finalKnown.size() < 3 || finalGap.size() < 4) {
        const auto bank = services::training_bank::allFlashcards();
        for (const auto& card : bank) {
            if (card.direction != m_direction) continue;
            const QString qText = isUk ? card.questionUk : card.questionEn;
            const QString key = qText.trimmed().toLower();
            if (key.isEmpty() || seenQuestionKeys.contains(key)) continue;

            if (finalGap.size() < 4) {
                seenQuestionKeys.insert(key);
                finalGap.append({
                    QStringLiteral("gap-") + QString::number(finalGap.size() + 1),
                    card.topicId,
                    isUk ? card.topicTitleUk : card.topicTitleEn,
                    qText,
                    isUk ? card.answerUk : card.answerEn,
                    true,
                    finalGap.size() < 2
                });
            } else if (finalKnown.size() < 3) {
                seenQuestionKeys.insert(key);
                finalKnown.append({
                    QStringLiteral("known-") + QString::number(finalKnown.size() + 1),
                    card.topicId,
                    isUk ? card.topicTitleUk : card.topicTitleEn,
                    qText,
                    isUk ? card.answerUk : card.answerEn,
                    false,
                    false
                });
            }
            if (finalGap.size() >= 4 && finalKnown.size() >= 3) break;
        }
    }
    // Pin first 2 gaps to interview prompt by default if none pinned yet
    bool anyPinned = false;
    for (const auto& g : finalGap) {
        if (g.pinnedToPrompt) { anyPinned = true; break; }
    }
    if (!anyPinned) {
        for (int i = 0; i < std::min<int>(2, static_cast<int>(finalGap.size())); ++i) {
            finalGap[i].pinnedToPrompt = true;
        }
    }

    m_analysisSource = sourceBadge;
    m_missingFrameworks = missingFw;
    m_knownQuestions = planQuestionsToVariant(finalKnown);
    m_gapQuestions = planQuestionsToVariant(finalGap);
    m_aiParagraphHtml = renderInteractiveParagraphHtml(aiParagraphRaw, finalGap, finalKnown);
    m_hasResult = true;

    // Persist unified StudyPlanBlock + linked flashcard folder into LocalStore
    if (m_store) {
        const QString nowIso = QString::fromStdString(support::nowIso());
        const QString planId = QStringLiteral("plan-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
        const QString folderId = QStringLiteral("folder-") + planId;

        models::CustomFlashcardFolder folder;
        folder.id = folderId;
        folder.name = resolvedTitle;
        folder.color = QStringLiteral("#3b82f6");
        folder.description = isUk ? QStringLiteral("Картки для плану навчання «%1».").arg(resolvedTitle)
                                  : QStringLiteral("Flashcards for study plan \"%1\".").arg(resolvedTitle);
        folder.createdAtIso = nowIso;
        m_store->upsertCustomFolder(folder);

        QVector<models::FlashcardItem> cardsToSave = generatedCards;
        if (cardsToSave.isEmpty()) {
            // Convert gap & known questions into ready-to-run flashcards for this plan
            for (const auto& gq : finalGap) {
                models::FlashcardItem c;
                c.id = QStringLiteral("plan-card-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
                c.direction = m_direction;
                c.topicId = gq.topicId;
                c.topicTitleUk = gq.tag;
                c.topicTitleEn = gq.tag;
                c.level = m_level;
                c.questionUk = gq.question;
                c.questionEn = gq.question;
                c.answerUk = gq.answer;
                c.answerEn = gq.answer;
                c.kind = QStringLiteral("classic");
                c.isCustom = true;
                cardsToSave.append(c);
            }
        }

        QStringList savedCardIds;
        if (!cardsToSave.isEmpty()) {
            m_store->addCustomCards(cardsToSave);
            for (const auto& c : cardsToSave) {
                savedCardIds.append(c.id);
                m_store->setCardInFolder(c.id, folderId, true);
            }
        }

        models::StudyPlanBlock block;
        block.id = planId;
        block.title = resolvedTitle;
        block.description = m_userDescription.trimmed().left(240);
        block.direction = m_direction;
        block.level = m_level;
        block.sourceDescription = m_userDescription.trimmed();
        block.analysisSource = sourceBadge;
        block.aiParagraphRaw = aiParagraphRaw;
        block.missingFrameworks = missingFw;
        block.folderId = folderId;
        block.flashcardIds = savedCardIds;
        block.knownQuestions = finalKnown;
        block.gapQuestions = finalGap;
        // Build 3 structured AI flashcard sessions (+20% each; +40% interview = 100%)
        const int totalCards = std::max(3, static_cast<int>(savedCardIds.size()));
        const int perSession = std::max(2, (totalCards + 2) / 3);
        const QStringList sessionNames = isUk
            ? QStringList{QStringLiteral("Сесія 1 · Прогалини"), QStringLiteral("Сесія 2 · Практичні кейси"), QStringLiteral("Сесія 3 · Закріплення")}
            : QStringList{QStringLiteral("Session 1 · Gaps"), QStringLiteral("Session 2 · Practice cases"), QStringLiteral("Session 3 · Consolidation")};
        for (int sIdx = 0; sIdx < 3; ++sIdx) {
            models::StudyPlanSession sess;
            sess.id = QStringLiteral("sess-%1-%2").arg(planId).arg(sIdx + 1);
            sess.name = sessionNames.at(sIdx);
            sess.progressWeight = 20;
            sess.completed = false;
            const int start = sIdx * perSession;
            for (int cIdx = start; cIdx < std::min<int>(start + perSession, static_cast<int>(savedCardIds.size())); ++cIdx) {
                sess.cardIds.append(savedCardIds.at(cIdx));
            }
            sess.cardCount = std::max(3, static_cast<int>(sess.cardIds.isEmpty() ? savedCardIds.size() : sess.cardIds.size()));
            block.sessions.append(sess);
        }
        block.createdAtIso = nowIso;
        block.updatedAtIso = nowIso;

        for (const QVariant& entry : m_recommendedTopics) {
            const QVariantMap tm = entry.toMap();
            models::StudyPlanItem item;
            item.id = tm.value(QStringLiteral("id")).toString();
            item.topicId = item.id;
            item.direction = m_direction;
            item.titleEn = tm.value(QStringLiteral("titleEn")).toString();
            item.titleUk = tm.value(QStringLiteral("titleUk")).toString();
            item.categoryEn = tm.value(QStringLiteral("categoryEn")).toString();
            item.categoryUk = tm.value(QStringLiteral("categoryUk")).toString();
            item.priority = tm.value(QStringLiteral("priority"), QStringLiteral("medium")).toString();
            item.completed = false;
            item.addedAtIso = nowIso;
            for (const QVariant& mv : tm.value(QStringLiteral("materials")).toList()) {
                const QVariantMap mm = mv.toMap();
                const QString u = mm.value(QStringLiteral("url")).toString();
                if (!u.isEmpty()) {
                    item.materials.append({mm.value(QStringLiteral("title")).toString(), u});
                }
            }
            block.topics.append(item);
        }

        m_store->upsertStudyPlan(block);
        m_lastCreatedPlanId = planId;
        emit planCreated(planId);
    }

    emit resultChanged();
    if (m_onAnalysisCompletedCallback) {
        m_onAnalysisCompletedCallback();
    }
}

void PreparationViewModel::refineDescription() {
    m_hasResult = false;
    setErrorMessage(QString());
    emit resultChanged();
}

void PreparationViewModel::copyFromUserProfile(const QVariantMap& profile) {
    if (!profile.value(QStringLiteral("hasProfile")).toBool()) {
        return;
    }
    const QString dir = profile.value(QStringLiteral("direction")).toString().trimmed().toLower();
    const QString lvl = profile.value(QStringLiteral("level")).toString().trimmed().toLower();
    if (!dir.isEmpty()) setDirection(dir);
    if (!lvl.isEmpty()) setLevel(lvl);

    const QString targetRole = profile.value(QStringLiteral("targetRole")).toString().trimmed();
    if (!targetRole.isEmpty() && m_planTitle.trimmed().isEmpty()) {
        setPlanTitle(targetRole);
    }

    const bool isUk = m_language.trimmed().toLower() != QStringLiteral("en");
    const QString composed = composeProfileText(profile, isUk);
    if (!composed.isEmpty()) {
        setUserDescription(composed);
    }
}

void PreparationViewModel::applyAdaptiveProfile(bool enabled, const QVariantMap& profile) {
    const bool hasProfile = profile.value(QStringLiteral("hasProfile")).toBool();
    if (!enabled || !hasProfile) {
        if (m_adaptiveProfileActive || !m_adaptiveProfileSummary.isEmpty()) {
            m_adaptiveProfileActive = false;
            m_adaptiveProfileSummary.clear();
            emit adaptiveProfileChanged();
        }
        return;
    }

    const QString dir = profile.value(QStringLiteral("direction")).toString().trimmed().toLower();
    const QString lvl = profile.value(QStringLiteral("level")).toString().trimmed().toLower();
    if (!dir.isEmpty()) setDirection(dir);
    if (!lvl.isEmpty()) setLevel(lvl);

    const QString targetRole = profile.value(QStringLiteral("targetRole")).toString().trimmed();
    if (!targetRole.isEmpty() && m_planTitle.trimmed().isEmpty()) {
        setPlanTitle(targetRole);
    }

    const bool isUk = m_language.trimmed().toLower() != QStringLiteral("en");
    const QString edited = profile.value(QStringLiteral("editedSummary")).toString().trimmed();
    const QString composed = composeProfileText(profile, isUk);
    if (!composed.isEmpty()) {
        setUserDescription(composed);
    }

    m_adaptiveProfileSummary = !edited.isEmpty() ? edited : composed;
    m_adaptiveProfileActive = true;
    emit adaptiveProfileChanged();
}

void PreparationViewModel::reset() {
    m_currentRequestId++;
    if (m_isAnalyzing) {
        m_isAnalyzing = false;
        emit analyzingChanged();
    }
    m_hasResult = false;
    m_planTitle.clear();
    m_userDescription.clear();
    setErrorMessage(QString());
    m_recommendedTopics.clear();
    m_coveredTopics.clear();
    m_knownQuestions.clear();
    m_gapQuestions.clear();
    m_missingFrameworks.clear();
    m_summaryText.clear();
    m_aiParagraphHtml.clear();
    m_analysisSource.clear();
    m_totalTopicsCount = 0;
    m_coveredTopicsCount = 0;
    emit planTitleChanged();
    emit userDescriptionChanged();
    updateValidation();
    emit resultChanged();
}

} // namespace devdialogue::viewmodels
