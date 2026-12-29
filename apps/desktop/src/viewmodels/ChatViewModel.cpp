#include "viewmodels/ChatViewModel.hpp"

#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <algorithm>
#include <variant>

#include "viewmodels/DemoData.hpp"

namespace devdialogue::viewmodels {

namespace {

const QString RoleAssistant = QStringLiteral("assistant");
const QString RoleUser = QStringLiteral("user");
const QString DefaultDirection = QStringLiteral("frontend");
const QString DefaultLevel = QStringLiteral("junior");
const QString DefaultLanguage = QStringLiteral("uk");

} // namespace

ChatViewModel::ChatViewModel(
    std::shared_ptr<services::InterviewService> interviewService,
    NavigationViewModel *navigation, QObject *parent)
    : QObject(parent), m_interviewService(std::move(interviewService)),
      m_navigation(navigation) {
  m_clock.setInterval(1000);
  connect(&m_clock, &QTimer::timeout, this, [this]() {
    ++m_elapsedSeconds;
    emit elapsedChanged();
  });
}

QString ChatViewModel::elapsedText() const {
  return QStringLiteral("%1:%2")
      .arg(m_elapsedSeconds / 60, 2, 10, QLatin1Char('0'))
      .arg(m_elapsedSeconds % 60, 2, 10, QLatin1Char('0'));
}

void ChatViewModel::beginSession(const QString &interviewId,
                                 const QString &direction, const QString &level,
                                 const QString &language,
                                 const QString &firstQuestion, bool offline,
                                 int totalQuestions) {
  resetSession(interviewId, direction, level, language, offline);
  if (totalQuestions > 0 && !offline) {
    m_questionNumber = 0;
    m_totalQuestions = totalQuestions;
    emit progressChanged();
  }
  const bool uk = m_language == QLatin1String("uk");
  const QString expectedDefaultVoice =
      uk ? (m_avatarGender == QLatin1String("Female")
                ? QStringLiteral("uk-UA-PolinaNeural")
                : QStringLiteral("uk-UA-OstapNeural"))
         : (m_avatarGender == QLatin1String("Female")
                ? QStringLiteral("en-US-AvaNeural")
                : QStringLiteral("en-US-AndrewNeural"));
  if (m_avatarVoice != expectedDefaultVoice &&
      (m_avatarVoice.startsWith(QLatin1String("uk-UA-")) ||
       m_avatarVoice.startsWith(QLatin1String("en-US-")))) {
    m_avatarVoice = expectedDefaultVoice;
    emit avatarVoiceChanged();
  }

  QString spoken = firstQuestion;
  if (firstQuestion.isEmpty()) {
    appendWelcome();
    spoken = demo::chatWelcome(m_direction, m_level, m_language);
  } else {
    appendMessage(RoleAssistant, firstQuestion);
  }
  applyAvatarResponse(spoken, QStringLiteral("smile"), {"Smile"}, {});
}

void ChatViewModel::openSession(const QString &interviewId) {
  if (m_ensureServicesProbe) {
    m_ensureServicesProbe();
  }
  if (m_localModelReadyProbe && !m_localModelReadyProbe()) {
    emit localModelRequired();
  }

  resetSession(interviewId, DefaultDirection, DefaultLevel, DefaultLanguage,
               false);

  if (!m_interviewService || !backendLikelyOnline()) {
    if (support::isOfflineSessionId(interviewId)) {
      m_offline = true;
      emit sessionChanged();
      appendWelcome();
    } else {
      const bool uk = m_language == QLatin1String("uk");
      setErrorMessage(
          uk ? QString::fromUtf8("Сервер тимчасово недоступний. Перевірте "
                                 "з'єднання і спробуйте ще раз.")
             : QStringLiteral("Server temporarily unavailable. Check your "
                              "connection and try again."));
    }
    return;
  }

  const int token = m_sessionToken;
  QPointer<ChatViewModel> self(this);
  m_interviewService->getInterview(
      interviewId, [self, token](const std::variant<models::InterviewDetail,
                                                    models::ApiError> &result) {
        if (!self || token != self->m_sessionToken) {
          return;
        }
        if (const auto *detail =
                std::get_if<models::InterviewDetail>(&result)) {
          self->m_direction = support::enumToString(detail->direction);
          self->m_level = support::enumToString(detail->level);
          self->m_language = support::enumToString(detail->language);
          emit self->sessionChanged();

          self->m_messages.setMessages(detail->transcript);
          self->m_answeredCount = self->m_messages.userMessageCount();
          if (detail->answeredQuestions.has_value()) {
            // The server knows the progress: restore it as is.
            self->m_answeredCount = *detail->answeredQuestions;
            self->m_questionNumber = detail->questionNumber.value_or(0);
            self->m_totalQuestions =
                detail->totalQuestions.value_or(self->m_totalQuestions);
            emit self->progressChanged();
            QStringList restoredActions;
            for (const std::string &act : detail->suggestedActions) {
              restoredActions.append(QString::fromStdString(act));
            }
            self->setActionState(detail->awaitingNextAction, restoredActions);
          }
          emit self->messagesChanged();
          if (self->m_messages.count() == 0) {
            self->appendWelcome();
          } else if (!detail->answeredQuestions.has_value() &&
                     !detail->transcript.empty() &&
                     detail->transcript.back().role == "assistant") {
            const QString lastMsg =
                QString::fromStdString(detail->transcript.back().content);
            if (lastMsg.startsWith(QString::fromUtf8("Оцінка:")) ||
                lastMsg.startsWith(QLatin1String("Score:")) ||
                lastMsg.startsWith(QString::fromUtf8("Еталонна відповідь:")) ||
                lastMsg.startsWith(QLatin1String("Reference answer:")) ||
                lastMsg.startsWith(QString::fromUtf8("Розбір балу")) ||
                lastMsg.startsWith(QLatin1String("Score breakdown"))) {
              QStringList restoredActions{QStringLiteral("explain_reference"),
                                          QStringLiteral("explain_answer")};
              if (self->m_answeredCount < 5) {
                restoredActions.append(QStringLiteral("next_question"));
              }
              self->setActionState(true, restoredActions);
            }
          }
          return;
        }
        if (support::isOfflineSessionId(self->m_interviewId)) {
          self->m_offline = true;
          emit self->sessionChanged();
          self->appendWelcome();
        } else {
          const auto &err = std::get<models::ApiError>(result);
          const bool uk = self->m_language == QLatin1String("uk");
          self->setErrorMessage(
              !err.message.empty()
                  ? QString::fromStdString(err.message)
                  : (uk ? QString::fromUtf8(
                              "Не вдалося завантажити співбесіду із сервера.")
                        : QStringLiteral(
                              "Failed to load interview from server.")));
        }
      });
}

void ChatViewModel::sendAnswer(const QString &text, bool voice) {
  const QString answer = text.trimmed();
  if (answer.isEmpty() || m_isBusy || m_isCompleting || m_awaitingNextAction ||
      m_interviewId.isEmpty()) {
    return;
  }

  const bool explicitOffline =
      m_offline || support::isOfflineSessionId(m_interviewId);
  const int answersBefore = m_answeredCount;
  ++m_answeredCount;
  appendMessage(RoleUser, answer);
  setErrorMessage(QString());
  if (!m_lastUnsentAnswer.isEmpty()) {
    m_lastUnsentAnswer.clear();
    emit unsyncedStateChanged();
  }
  setBusy(true);

  if (explicitOffline) {
    scheduleFallbackReply(answersBefore);
    return;
  }

  if (!m_interviewService) {
    if (m_answeredCount > 0) {
      --m_answeredCount;
    }
    m_messages.removeLast();
    emit messagesChanged();
    m_lastUnsentAnswer = answer;
    emit restoreDraftRequested(answer);
    emit unsyncedStateChanged();
    setErrorMessage(
        m_language == QLatin1String("uk")
            ? QString::fromUtf8("Сервіс співбесід недоступний. Спробуйте "
                                "надіслати відповідь ще раз.")
            : QStringLiteral("Interview service is unavailable. Please retry "
                             "sending your answer."));
    setBusy(false);
    return;
  }

  const int token = m_sessionToken;
  QPointer<ChatViewModel> self(this);
  showThinking();
  m_interviewService->sendMessage(
      m_interviewId, answer,
      [self, token, answersBefore,
       answer](const std::variant<models::SendMessageResponse, models::ApiError>
                   &result) {
        if (!self || token != self->m_sessionToken) {
          return;
        }
        if (const auto *reply =
                std::get_if<models::SendMessageResponse>(&result)) {
          if (!self->applyServerProgress(*reply) &&
              !reply->awaitingNextAction && reply->suggestedActions.empty() &&
              !reply->lastScore.has_value()) {
            // Not scored (a retry or a clarification): it was not an answer.
            if (self->m_answeredCount > 0) {
              --self->m_answeredCount;
              emit self->messagesChanged();
            }
          }
          QString replyText;
          if (!reply->message.empty()) {
            replyText = QString::fromStdString(reply->message);
            self->appendMessage(RoleAssistant, replyText);
          }
          QStringList actions;
          for (const std::string &act : reply->suggestedActions) {
            actions.append(QString::fromStdString(act));
          }
          self->setActionState(reply->awaitingNextAction, actions);
          self->applyAvatarResponse(replyText,
                                    QString::fromStdString(reply->emotion),
                                    reply->actionsSequence, reply->uiCommands);
          self->setBusy(false);
          return;
        }

        // Online session error: NEVER fall back to m_offline = true or fake
        // demo replies. Roll back the optimistic user message and preserve the
        // draft for retry.
        if (self->m_answeredCount > 0) {
          --self->m_answeredCount;
        }
        self->m_messages.removeLast();
        emit self->messagesChanged();

        self->m_lastUnsentAnswer = answer;
        emit self->restoreDraftRequested(answer);
        emit self->unsyncedStateChanged();

        const auto &err = std::get<models::ApiError>(result);
        const bool uk = self->m_language == QLatin1String("uk");
        const bool transient = err.isNetworkDown || err.statusCode == 503 ||
                               err.statusCode == 502 || err.statusCode == 504;
        if (transient) {
          self->setErrorMessage(
              uk ? QString::fromUtf8(
                       "Сервер тимчасово недоступний або прокидається. Текст "
                       "збережено — натисніть «Повторити».")
                 : QStringLiteral(
                       "Server temporarily unavailable or waking up. Your "
                       "answer was preserved — click Retry."));
        } else if (!err.message.empty()) {
          self->setErrorMessage(QString::fromStdString(err.message));
        } else {
          self->setErrorMessage(
              uk ? QString::fromUtf8(
                       "Не вдалося надіслати відповідь. Натисніть «Повторити».")
                 : QStringLiteral("Failed to send answer. Click Retry."));
        }
        self->setBusy(false);
      },
      QString(), voice);
}

void ChatViewModel::retryLastMessage() {
  if (m_lastUnsentAnswer.isEmpty() || m_isBusy || m_isCompleting ||
      m_interviewId.isEmpty()) {
    return;
  }
  const QString pending = m_lastUnsentAnswer;
  sendAnswer(pending);
}

void ChatViewModel::triggerFollowUpAction(const QString &action) {
  const QString trimmed = action.trimmed();
  if (trimmed.isEmpty() || !m_awaitingNextAction || m_isBusy ||
      m_isCompleting || m_interviewId.isEmpty()) {
    return;
  }
  if (trimmed == QLatin1String("finish")) {
    // After the last answer the interview just ends: no closing speech.
    completeInterview();
    return;
  }

  const bool uk = m_language == QLatin1String("uk");
  QString userPromptText = trimmed;
  if (trimmed == QLatin1String("explain_reference")) {
    userPromptText = uk ? QString::fromUtf8("Поясни еталонну відповідь")
                        : QStringLiteral("Explain the reference answer");
  } else if (trimmed == QLatin1String("explain_answer")) {
    userPromptText =
        uk ? QString::fromUtf8("Поясни мою відповідь і чому саме такий бал")
           : QStringLiteral("Explain my answer and score");
  } else if (trimmed == QLatin1String("next_question")) {
    userPromptText = uk ? QString::fromUtf8("Перейти до наступного питання")
                        : QStringLiteral("Move to the next question");
  }

  appendMessage(RoleUser, userPromptText);
  setErrorMessage(QString());
  setVoiceNotice(QString());
  if (trimmed == QLatin1String("next_question")) {
    clearLastScore();
  }
  setBusy(true);

  if (m_offline || !m_interviewService) {
    if (trimmed == QLatin1String("next_question")) {
      setActionState(false, {});
      m_messages.clear();
      emit messagesChanged();
      scheduleFallbackReply(m_answeredCount);
    } else {
      appendMessage(
          RoleAssistant,
          uk ? QString::fromUtf8("Офлайн-демо: детальний розбір і оцінка "
                                 "моделі доступні при підключеному сервері.")
             : QStringLiteral("Offline demo: detailed AI breakdown is "
                              "available when connected to the server."));
      QStringList remaining = m_suggestedActions;
      remaining.removeAll(trimmed);
      setActionState(!remaining.isEmpty(), remaining);
      setBusy(false);
    }
    return;
  }

  const int token = m_sessionToken;
  QPointer<ChatViewModel> self(this);
  showThinking();
  m_interviewService->sendMessage(
      m_interviewId, userPromptText,
      [self, token, trimmed](const std::variant<models::SendMessageResponse,
                                                models::ApiError> &result) {
        if (!self || token != self->m_sessionToken) {
          return;
        }
        if (const auto *reply =
                std::get_if<models::SendMessageResponse>(&result)) {
          if (trimmed == QLatin1String("next_question") &&
              !reply->awaitingNextAction) {
            // One chat = one question: clear the previous question thread and
            // show only the fresh question.
            self->m_messages.clear();
            emit self->messagesChanged();
          }
          self->applyServerProgress(*reply);
          QString replyText;
          if (!reply->message.empty()) {
            replyText = QString::fromStdString(reply->message);
            self->appendMessage(RoleAssistant, replyText);
          }
          QStringList actions;
          for (const std::string &act : reply->suggestedActions) {
            actions.append(QString::fromStdString(act));
          }
          self->setActionState(reply->awaitingNextAction, actions);
          // The reference and the score explanation are long: the avatar says
          // the first few sentences, the whole text stays in the chat.
          const bool longReply =
              trimmed == QLatin1String("explain_reference") ||
              trimmed == QLatin1String("explain_answer");
          self->applyAvatarResponse(
              longReply ? spokenPart(speechText(replyText)) : replyText,
              QString::fromStdString(reply->emotion), reply->actionsSequence,
              reply->uiCommands);
          self->setBusy(false);
          return;
        }
        self->setErrorMessage(
            QString::fromStdString(std::get<models::ApiError>(result).message));
        self->setBusy(false);
      },
      trimmed);
}

void ChatViewModel::completeInterview() {
  if (m_isCompleting || m_interviewId.isEmpty()) {
    return;
  }
  setCompleting(true);
  setErrorMessage(QString());
  m_clock.stop();
  emit avatarSpeechStopRequested();

  const QString interviewId = m_interviewId;
  const int token = m_sessionToken;
  QPointer<ChatViewModel> self(this);
  auto finish = [self, token, interviewId](int finalScore) {
    if (!self || token != self->m_sessionToken) {
      return;
    }
    self->setCompleting(false);
    self->m_completed = true;
    if (self->m_hasUnsyncedCompletion) {
      self->m_hasUnsyncedCompletion = false;
      emit self->unsyncedStateChanged();
    }
    emit self->sessionChanged();
    emit self->interviewCompleted(interviewId);
    emit self->interviewCompletedWithScore(interviewId, self->m_direction,
                                           self->m_level, finalScore);
    if (self->m_navigation) {
      self->m_navigation->navigateToReport(interviewId);
    }
  };

  // Local offline report is strictly reserved for explicit offline sessions.
  if (m_offline || support::isOfflineSessionId(interviewId)) {
    recordLocalInterview();
    finish(-1);
    return;
  }

  if (!m_interviewService) {
    setCompleting(false);
    m_hasUnsyncedCompletion = true;
    emit unsyncedStateChanged();
    setErrorMessage(
        m_language == QLatin1String("uk")
            ? QString::fromUtf8(
                  "Не синхронізовано із сервером: сервіс недоступний. "
                  "Натисніть «Повторити завершення».")
            : QStringLiteral("Not synced with server: service unavailable. "
                             "Click Retry completion."));
    return;
  }

  m_interviewService->completeInterview(
      interviewId, [self, token, finish](
                       const std::variant<models::CompleteInterviewResponse,
                                          models::ApiError> &res) {
        if (!self || token != self->m_sessionToken) {
          return;
        }
        if (const auto *ok =
                std::get_if<models::CompleteInterviewResponse>(&res)) {
          finish(ok->score);
          return;
        }

        // Online completion failed: keep session as unsynced draft, do NOT
        // call finish(-1) or navigate to a fake demo report.
        self->setCompleting(false);
        self->m_hasUnsyncedCompletion = true;
        emit self->unsyncedStateChanged();

        const auto &err = std::get<models::ApiError>(res);
        const bool uk = self->m_language == QLatin1String("uk");
        const bool transient = err.isNetworkDown || err.statusCode == 503 ||
                               err.statusCode == 502 || err.statusCode == 504;
        if (transient) {
          self->setErrorMessage(
              uk ? QString::fromUtf8(
                       "Не синхронізовано із сервером: сервер тимчасово "
                       "недоступний. Натисніть «Повторити завершення» або "
                       "дочекайтесь відновлення з'єднання.")
                 : QStringLiteral("Not synced with server: server temporarily "
                                  "unavailable. Click Retry completion or wait "
                                  "for reconnection."));
        } else if (!err.message.empty()) {
          self->setErrorMessage(
              uk ? QString::fromUtf8("Не синхронізовано із сервером: %1")
                       .arg(QString::fromStdString(err.message))
                 : QStringLiteral("Not synced with server: %1")
                       .arg(QString::fromStdString(err.message)));
        } else {
          self->setErrorMessage(
              uk ? QString::fromUtf8(
                       "Не вдалося завершити співбесіду на сервері. Натисніть "
                       "«Повторити завершення».")
                 : QStringLiteral("Could not complete interview on server. "
                                  "Click Retry completion."));
        }
      });
}

void ChatViewModel::onBackendOnlineRecovered() {
  if (m_hasUnsyncedCompletion && !m_isCompleting && !m_completed &&
      !m_offline && !support::isOfflineSessionId(m_interviewId)) {
    completeInterview();
  }
}

void ChatViewModel::resetSession(const QString &interviewId,
                                 const QString &direction, const QString &level,
                                 const QString &language, bool offline) {
  ++m_sessionToken;
  m_interviewId = interviewId;
  m_direction = direction;
  m_level = level;
  m_language = language;
  m_offline = offline;
  m_completed = false;
  m_hasUnsyncedCompletion = false;
  m_lastUnsentAnswer.clear();
  m_startedAt = support::nowIso();
  emit sessionChanged();
  emit unsyncedStateChanged();

  m_messages.clear();
  m_answeredCount = 0;
  emit messagesChanged();

  m_questionNumber = -1;
  m_totalQuestions = 5;
  m_lastScore = -1;
  m_lastCriteria.clear();
  emit progressChanged();

  setBusy(false);
  setCompleting(false);
  setErrorMessage(QString());
  setActionState(false, {});

  m_elapsedSeconds = 0;
  emit elapsedChanged();
  m_clock.start();
}

QString ChatViewModel::subtitleText() const {
  const int last = m_messages.rowCount() - 1;
  if (last < 0) {
    return {};
  }
  QString text =
      m_messages.data(m_messages.index(last), MessageListModel::ContentRole)
          .toString();
  // Code can't be read out loud or in one line: the subtitle points to the chat
  // instead.
  static const QRegularExpression codeBlock(
      QStringLiteral("```[\\s\\S]*?(?:```|$)"));
  const QString codeNote = m_language == QLatin1String("uk")
                               ? QString::fromUtf8(" [приклад коду в чаті] ")
                               : QStringLiteral(" [code example in the chat] ");
  text.replace(codeBlock, codeNote);
  text.remove(QLatin1Char('*'));
  static const QRegularExpression spaces(QStringLiteral("\\s+"));
  return text.replace(spaces, QStringLiteral(" ")).trimmed();
}

bool ChatViewModel::subtitleFromCandidate() const {
  const int last = m_messages.rowCount() - 1;
  return last >= 0 &&
         m_messages.data(m_messages.index(last), MessageListModel::RoleRole)
                 .toString() == RoleUser;
}

void ChatViewModel::appendMessage(const QString &role, const QString &content) {
  m_messages.append(role, content);
  emit messagesChanged();
}

void ChatViewModel::appendWelcome() {
  appendMessage(RoleAssistant,
                demo::chatWelcome(m_direction, m_level, m_language));
}

void ChatViewModel::scheduleFallbackReply(int answersBefore) {
  const int token = m_sessionToken;
  QTimer::singleShot(
      m_fallbackReplyDelayMs, this, [this, token, answersBefore]() {
        if (token != m_sessionToken) {
          return;
        }
        const QStringList replies = demo::chatReplies(m_direction, m_language);
        const qsizetype index =
            std::min<qsizetype>(answersBefore, replies.size() - 1);
        const QString replyText = replies.at(index);
        appendMessage(RoleAssistant, replyText);
        applyAvatarResponse(replyText, QStringLiteral("thinking"), {"Thinking"},
                            {});
        setBusy(false);
      });
}

void ChatViewModel::recordLocalInterview() const {
  models::InterviewDetail interview;
  interview.id = m_interviewId.toStdString();
  interview.direction =
      support::enumFromString<models::InterviewDirection>(m_direction);
  interview.level = support::enumFromString<models::InterviewLevel>(m_level);
  interview.language =
      support::enumFromString<models::InterviewLanguage>(m_language);
  interview.status = models::InterviewStatus::Completed;
  interview.createdAt = m_startedAt;
  interview.updatedAt = support::nowIso();
  interview.transcript = m_messages.messages();
  demo::recordFinishedInterview(interview);
}

void ChatViewModel::setBusy(bool busy) {
  if (m_isBusy != busy) {
    m_isBusy = busy;
    emit busyChanged();
  }
}

void ChatViewModel::setCompleting(bool completing) {
  if (m_isCompleting != completing) {
    m_isCompleting = completing;
    emit completingChanged();
  }
}

void ChatViewModel::setErrorMessage(const QString &message) {
  if (m_errorMessage != message) {
    m_errorMessage = message;
    emit errorMessageChanged();
  }
}

void ChatViewModel::setActionState(bool awaiting, const QStringList &actions) {
  if (m_awaitingNextAction != awaiting || m_suggestedActions != actions) {
    m_awaitingNextAction = awaiting;
    m_suggestedActions = actions;
    emit actionStateChanged();
  }
}

bool ChatViewModel::applyServerProgress(
    const models::SendMessageResponse &reply) {
  bool changed = false;
  if (reply.totalQuestions.has_value() && *reply.totalQuestions > 0) {
    m_totalQuestions = *reply.totalQuestions;
    changed = true;
  }
  if (reply.questionNumber.has_value()) {
    m_questionNumber = *reply.questionNumber;
    changed = true;
  }
  if (reply.lastScore.has_value()) {
    m_lastScore = *reply.lastScore;
    changed = true;
  }
  if (!reply.criteriaBreakdown.empty()) {
    m_lastCriteria.clear();
    for (const models::CriterionScore &c : reply.criteriaBreakdown) {
      m_lastCriteria.append(
          QVariantMap{{QStringLiteral("name"), QString::fromStdString(c.name)},
                      {QStringLiteral("score"), c.score}});
    }
    changed = true;
  }
  if (changed) {
    emit progressChanged();
  }
  if (!reply.answeredQuestions.has_value()) {
    return false;
  }
  m_answeredCount = *reply.answeredQuestions;
  emit messagesChanged();
  return true;
}

void ChatViewModel::clearLastScore() {
  if (m_lastScore != -1 || !m_lastCriteria.isEmpty()) {
    m_lastScore = -1;
    m_lastCriteria.clear();
    emit progressChanged();
  }
}

void ChatViewModel::showThinking() {
  // The interviewer visibly thinks while the server prepares the reply.
  applyAvatarResponse(QString(), QStringLiteral("thinking"), {"Thinking"}, {});
}

QVariantList ChatViewModel::availableVoices() const {
  auto item = [](const QString &id, const QString &label,
                 const QString &gender) {
    return QVariantMap{{QStringLiteral("id"), id},
                       {QStringLiteral("label"), label},
                       {QStringLiteral("gender"), gender}};
  };
  return {
      item(QStringLiteral("uk-UA-OstapNeural"),
           QString::fromUtf8("🇺🇦 Остап (UA, Чол.)"), QStringLiteral("Male")),
      item(QStringLiteral("uk-UA-PolinaNeural"),
           QString::fromUtf8("🇺🇦 Поліна (UA, Жін.)"), QStringLiteral("Female")),
      item(QStringLiteral("en-US-AndrewNeural"),
           QString::fromUtf8("🇺🇸 Andrew (EN-US, Чол.)"),
           QStringLiteral("Male")),
      item(QStringLiteral("en-US-AvaNeural"),
           QString::fromUtf8("🇺🇸 Ava (EN-US, Жін.)"), QStringLiteral("Female")),
      item(QStringLiteral("en-US-BrianNeural"),
           QString::fromUtf8("🇺🇸 Brian (EN-US, Баритон)"),
           QStringLiteral("Male")),
      item(QStringLiteral("en-US-EmmaMultilingualNeural"),
           QString::fromUtf8("🇺🇸 Emma (Multilingual)"),
           QStringLiteral("Female")),
      item(QStringLiteral("en-GB-RyanNeural"),
           QString::fromUtf8("🇬🇧 Ryan (EN-GB, Чол.)"), QStringLiteral("Male")),
      item(QStringLiteral("en-GB-SoniaNeural"),
           QString::fromUtf8("🇬🇧 Sonia (EN-GB, Жін.)"),
           QStringLiteral("Female")),
      item(QStringLiteral("pl-PL-MarekNeural"),
           QString::fromUtf8("🇵🇱 Marek (PL, Чол.)"), QStringLiteral("Male")),
      item(QStringLiteral("de-DE-KatjaNeural"),
           QString::fromUtf8("🇩🇪 Katja (DE, Жін.)"), QStringLiteral("Female")),
      item(QStringLiteral("fr-FR-DeniseNeural"),
           QString::fromUtf8("🇫🇷 Denise (FR, Жін.)"),
           QStringLiteral("Female"))};
}

QVariantList ChatViewModel::availablePresets() const {
  auto item = [](const QString &id, const QString &label) {
    return QVariantMap{{QStringLiteral("id"), id},
                       {QStringLiteral("label"), label}};
  };
  return {item(QStringLiteral("realistic"), QStringLiteral("Realistic")),
          item(QStringLiteral("warm_olive"), QStringLiteral("Warm Olive")),
          item(QStringLiteral("freckled"), QStringLiteral("Freckled")),
          item(QStringLiteral("deep_ebony"), QStringLiteral("Deep Ebony")),
          item(QStringLiteral("golden_asian"), QStringLiteral("Golden")),
          item(QStringLiteral("cyber"), QStringLiteral("Cyber")),
          item(QStringLiteral("noir"), QStringLiteral("Noir")),
          item(QStringLiteral("alien"), QStringLiteral("Alien"))};
}

QVariantList ChatViewModel::availableSoundEffects() const {
  auto item = [](const QString &id, const QString &label) {
    return QVariantMap{{QStringLiteral("id"), id},
                       {QStringLiteral("label"), label}};
  };
  return {item(QStringLiteral("dialogue_blip_soft.wav"),
               QString::fromUtf8("Діалоговий бліп (RPG)")),
          item(QStringLiteral("dialogue_blip_synth.wav"),
               QString::fromUtf8("Синтетичний бліп")),
          item(QStringLiteral("text_print_soft.wav"),
               QString::fromUtf8("М'який друк тексту")),
          item(QStringLiteral("typewriter_key.wav"),
               QString::fromUtf8("Клавіша машинки")),
          item(QStringLiteral("tech_ui_chirp.wav"),
               QString::fromUtf8("Футуристичний чирп")),
          item(QStringLiteral("whisper_murmur.wav"),
               QString::fromUtf8("Шепіт / шелест")),
          item(QStringLiteral("chime_done.wav"),
               QString::fromUtf8("М'який дзвіночок"))};
}

void ChatViewModel::setAvatarVolume(qreal volume) {
  const qreal clamped = std::clamp(volume, 0.0, 1.0);
  if (!qFuzzyCompare(1.0 + m_avatarVolume, 1.0 + clamped)) {
    m_avatarVolume = clamped;
    emit avatarVolumeChanged();
  }
}

void ChatViewModel::setAvatarMuted(bool muted) {
  if (m_avatarMuted != muted) {
    m_avatarMuted = muted;
    emit avatarMutedChanged();
  }
}

void ChatViewModel::toggleAvatarMute() { setAvatarMuted(!m_avatarMuted); }

void ChatViewModel::stopAvatarSpeech() { emit avatarSpeechStopRequested(); }

void ChatViewModel::setAvatarVoice(const QString &voiceId) {
  const QString trimmed = voiceId.trimmed();
  if (!trimmed.isEmpty() && m_avatarVoice != trimmed) {
    m_avatarVoice = trimmed;
    emit avatarVoiceChanged();
  }
}

void ChatViewModel::setAvatarOutputMode(const QString &mode) {
  const QString clean = mode.trimmed().toLower();
  if ((clean == QLatin1String("voice") || clean == QLatin1String("sound") ||
       clean == QLatin1String("silent")) &&
      m_avatarOutputMode != clean) {
    m_avatarOutputMode = clean;
    emit avatarOutputModeChanged();
  }
}

void ChatViewModel::toggleAvatarOutputMode() {
  setAvatarOutputMode(m_avatarOutputMode == QLatin1String("sound")
                          ? QStringLiteral("voice")
                          : QStringLiteral("sound"));
}

void ChatViewModel::setAvatarSoundEffect(const QString &soundFile) {
  const QString trimmed = soundFile.trimmed();
  if (!trimmed.isEmpty() && m_avatarSoundEffect != trimmed) {
    m_avatarSoundEffect = trimmed;
    emit avatarSoundEffectChanged();
  }
}

void ChatViewModel::cycleAvatarSoundEffect() {
  const QVariantList list = availableSoundEffects();
  if (list.isEmpty())
    return;
  int idx = 0;
  for (int i = 0; i < list.size(); ++i) {
    if (list.at(i).toMap().value(QStringLiteral("id")).toString() ==
        m_avatarSoundEffect) {
      idx = (i + 1) % static_cast<int>(list.size());
      break;
    }
  }
  setAvatarSoundEffect(
      list.at(idx).toMap().value(QStringLiteral("id")).toString());
  if (m_avatarOutputMode != QLatin1String("sound")) {
    setAvatarOutputMode(QStringLiteral("sound"));
  }
}

void ChatViewModel::setAvatarGender(const QString &gender) {
  if ((gender == QLatin1String("Male") || gender == QLatin1String("Female")) &&
      m_avatarGender != gender) {
    m_avatarGender = gender;
    emit avatarGenderChanged();
  }
}

void ChatViewModel::setAvatarPreset(const QString &presetId) {
  const QString trimmed = presetId.trimmed();
  if (!trimmed.isEmpty() && m_avatarPreset != trimmed) {
    m_avatarPreset = trimmed;
    emit avatarPresetChanged();
  }
}

void ChatViewModel::setAccessoryVisible(const QString &name, bool visible) {
  bool changed = false;
  auto updateFlag = [&](bool &slot) {
    if (slot != visible) {
      slot = visible;
      changed = true;
    }
  };
  if (name == QLatin1String("Hat"))
    updateFlag(m_hatVisible);
  else if (name == QLatin1String("Glasses"))
    updateFlag(m_glassesVisible);
  else if (name == QLatin1String("Tie"))
    updateFlag(m_tieVisible);
  else if (name == QLatin1String("Horns"))
    updateFlag(m_hornsVisible);
  else if (name == QLatin1String("Halo"))
    updateFlag(m_haloVisible);

  if (changed) {
    emit avatarWardrobeChanged();
  }
}

void ChatViewModel::toggleAccessory(const QString &name) {
  if (name == QLatin1String("Hat"))
    setAccessoryVisible(name, !m_hatVisible);
  else if (name == QLatin1String("Glasses"))
    setAccessoryVisible(name, !m_glassesVisible);
  else if (name == QLatin1String("Tie"))
    setAccessoryVisible(name, !m_tieVisible);
  else if (name == QLatin1String("Horns"))
    setAccessoryVisible(name, !m_hornsVisible);
  else if (name == QLatin1String("Halo"))
    setAccessoryVisible(name, !m_haloVisible);
}

void ChatViewModel::triggerTestEmotion(const QString &emotion) {
  const QString clean = emotion.trimmed().toLower();
  if (clean.isEmpty())
    return;
  if (m_avatarEmotion != clean) {
    m_avatarEmotion = clean;
    emit avatarEmotionChanged();
  }
  if (clean == QLatin1String("speaking")) {
    // ~15 words drives roughly 5 seconds of lip-sync speech animation.
    emit avatarSpeakRequested(
        QStringLiteral("Tell me about a challenging technical problem you "
                       "solved recently and how you debugged it."),
        QStringLiteral("neutral"), {}, QJsonArray());
    return;
  }
  emit avatarSpeechStopRequested();
  const QString clip = clean.left(1).toUpper() + clean.mid(1);
  emit avatarReactRequested(clean, {clip}, QJsonArray());
}

void ChatViewModel::syncUiCommandState(const models::AvatarUiCommand &cmd) {
  const QString action = QString::fromStdString(cmd.action);
  const QString target = QString::fromStdString(cmd.target);
  if (action == QLatin1String("accessory_on")) {
    setAccessoryVisible(target, true);
  } else if (action == QLatin1String("accessory_off")) {
    setAccessoryVisible(target, false);
  } else if (action == QLatin1String("accessory_toggle")) {
    toggleAccessory(target);
  } else if (action == QLatin1String("set_gender")) {
    setAvatarGender(target);
  }
}

void ChatViewModel::applyAvatarResponse(
    const QString &textToSpeak, const QString &emotion,
    const std::vector<std::string> &actionsSequence,
    const std::vector<models::AvatarUiCommand> &uiCommands) {
  const QString nextEmotion = emotion.trimmed().isEmpty()
                                  ? QStringLiteral("neutral")
                                  : emotion.trimmed().toLower();
  if (m_avatarEmotion != nextEmotion) {
    m_avatarEmotion = nextEmotion;
    emit avatarEmotionChanged();
  }

  QStringList seqList;
  seqList.reserve(static_cast<qsizetype>(actionsSequence.size()));
  for (const std::string &a : actionsSequence) {
    seqList.append(QString::fromStdString(a));
  }

  QJsonArray uiArr;
  for (const auto &cmd : uiCommands) {
    syncUiCommandState(cmd);
    QJsonObject obj;
    obj.insert(QStringLiteral("action"), QString::fromStdString(cmd.action));
    obj.insert(QStringLiteral("target"), QString::fromStdString(cmd.target));
    uiArr.append(obj);
  }

  const QString cleanSpeech = speechText(textToSpeak);
  if (!cleanSpeech.isEmpty()) {
    emit avatarSpeakRequested(cleanSpeech, nextEmotion, seqList, uiArr);
  } else {
    emit avatarReactRequested(nextEmotion, seqList, uiArr);
  }
}

bool ChatViewModel::isFillerSpeech(const QString &text) {
  static const QRegularExpression wordSplit(
      QStringLiteral("[^\\p{L}\\p{N}]+"),
      QRegularExpression::UseUnicodePropertiesOption);
  static const QRegularExpression filler(
      QStringLiteral(
          "^(е+|е+м+|а+|у+|о+|м+|г+м+|х+м+|ну|так|ага|ок|окей|e+|eh+|uh+|um+|"
          "erm*|ah+|oh+|hm+|mm+|yeah|yep|yes|ok|okay|so|well)$"),
      QRegularExpression::UseUnicodePropertiesOption);
  const QStringList words = text.toLower().split(wordSplit, Qt::SkipEmptyParts);
  for (const QString &word : words) {
    if (!filler.match(word).hasMatch()) {
      return false;
    }
  }
  return true;
}

QString ChatViewModel::voiceCommand(const QString &text) {
  // Only a short phrase is a command: «далі» inside a spoken answer must not
  // switch the question.
  constexpr int MaxCommandWords = 6;
  static const QRegularExpression wordSplit(
      QStringLiteral("[^\\p{L}\\p{N}]+"),
      QRegularExpression::UseUnicodePropertiesOption);
  const QStringList words = text.toLower().split(wordSplit, Qt::SkipEmptyParts);
  if (words.isEmpty() || words.size() > MaxCommandWords) {
    return {};
  }
  auto has = [&words](std::initializer_list<const char *> stems) {
    for (const QString &word : words) {
      for (const char *stem : stems) {
        if (word.startsWith(QString::fromUtf8(stem))) {
          return true;
        }
      }
    }
    return false;
  };
  if (has({"заверш", "закінч", "finish"})) {
    return QStringLiteral("finish");
  }
  if (has({"наступн", "далі", "продовж", "next", "continue"})) {
    return QStringLiteral("next_question");
  }
  if (has({"еталон", "reference"})) {
    return QStringLiteral("explain_reference");
  }
  if (has({"поясн", "бал", "оцінк", "explain", "score"})) {
    return QStringLiteral("explain_answer");
  }
  return {};
}

QString ChatViewModel::handleVoiceInput(const QString &text) {
  const QString heard = text.trimmed();
  if (isFillerSpeech(heard)) {
    showVoiceNotice(QStringLiteral("no_speech"));
    return {};
  }
  if (m_isBusy || m_isCompleting) {
    return heard;
  }
  if (!m_awaitingNextAction) {
    sendAnswer(heard, true);
    return {};
  }
  const QString action = voiceCommand(heard);
  if (!action.isEmpty() && m_suggestedActions.contains(action)) {
    triggerFollowUpAction(action);
    return {};
  }
  // Not a command: say which words work instead of guessing an action.
  const bool uk = m_language == QLatin1String("uk");
  setVoiceNotice(
      uk ? QString::fromUtf8("Розпізнано: «%1». Це не команда: скажіть %2 або "
                             "натисніть кнопку.")
               .arg(heard, voiceCommandWords())
         : QStringLiteral(
               "Heard: “%1”. That is not a command: say %2 or press a button.")
               .arg(heard, voiceCommandWords()));
  return {};
}

QString ChatViewModel::voiceCommandWords() const {
  const bool uk = m_language == QLatin1String("uk");
  QStringList words;
  if (m_suggestedActions.contains(QStringLiteral("next_question"))) {
    words << (uk ? QString::fromUtf8("«далі»") : QStringLiteral("“next”"));
  }
  if (m_suggestedActions.contains(QStringLiteral("explain_reference"))) {
    words << (uk ? QString::fromUtf8("«еталон»")
                 : QStringLiteral("“reference”"));
  }
  if (m_suggestedActions.contains(QStringLiteral("explain_answer"))) {
    words << (uk ? QString::fromUtf8("«поясни бал»")
                 : QStringLiteral("“explain score”"));
  }
  if (m_suggestedActions.contains(QStringLiteral("finish"))) {
    words << (uk ? QString::fromUtf8("«завершити»")
                 : QStringLiteral("“finish”"));
  }
  return words.join(QStringLiteral(", "));
}

QString ChatViewModel::handleDictation(const QString &text) {
  const QString heard = text.trimmed();
  if (isFillerSpeech(heard)) {
    showVoiceNotice(QStringLiteral("no_speech"));
    return {};
  }
  setVoiceNotice(QString());
  return heard;
}

void ChatViewModel::showVoiceNotice(const QString &kind) {
  const bool uk = m_language == QLatin1String("uk");
  if (kind == QLatin1String("no_speech")) {
    setVoiceNotice(uk ? QString::fromUtf8("Слів не чути. Говоріть ближче до "
                                          "мікрофона і спробуйте ще раз.")
                      : QStringLiteral("No words heard. Speak closer to the "
                                       "microphone and try again."));
  } else if (kind == QLatin1String("error")) {
    setVoiceNotice(
        uk ? QString::fromUtf8("Не вдалося розпізнати мову. Спробуйте ще раз "
                               "або напишіть відповідь.")
           : QStringLiteral(
                 "Speech recognition failed. Try again or type your answer."));
  } else if (kind == QLatin1String("mic_ready")) {
    setVoiceNotice(
        uk ? QString::fromUtf8(
                 "Мікрофон дозволено. Затисніть кнопку мікрофона і говоріть.")
           : QStringLiteral(
                 "Microphone allowed. Hold the mic button and speak."));
  }
}

void ChatViewModel::setVoiceNotice(const QString &notice) {
  if (m_voiceNotice != notice) {
    m_voiceNotice = notice;
    emit voiceNoticeChanged();
  }
}

QString ChatViewModel::spokenPart(const QString &text) {
  // A sentence ends at . ! ? or … after a word, followed by a space and a
  // capital letter, a digit or a quote. Dots in «React.js», «18.2», a bare «?.»
  // or an abbreviation like «напр.» do not end one.
  static const QRegularExpression end(
      QStringLiteral("(?<=[\\p{L}\\p{N}»”\"')\\]%])(?<!\\bнапр)(?<!\\bдив)(?<!"
                     "\\bангл)(?<!\\bvs)(?<!\\be\\.g)(?<!\\bi\\.e)"
                     "[.!?…]+[»”\"')]*(?=\\s+[\\p{Lu}\\d«“\"'])"),
      QRegularExpression::UseUnicodePropertiesOption);
  static const QRegularExpression letter(QStringLiteral("\\p{L}"));
  constexpr int MinSentences = 2;
  constexpr int MaxSentences = 3;
  constexpr int MaxLength = 300;
  const QString clean = text.trimmed();
  qsizetype taken = 0;
  qsizetype from = 0;
  for (int sentences = 0; sentences < MaxSentences;) {
    const QRegularExpressionMatch m = end.match(clean, from);
    const qsizetype next = m.hasMatch() ? m.capturedEnd() : clean.size();
    if (sentences >= MinSentences && next > MaxLength) {
      break;
    }
    // A list number («1.») is not a sentence of its own.
    if (clean.mid(taken, next - taken).contains(letter)) {
      ++sentences;
      taken = next;
    }
    from = next;
    if (!m.hasMatch()) {
      break;
    }
  }
  return clean.left(taken).trimmed();
}

QString ChatViewModel::speechText(const QString &message) {
  static const QRegularExpression codeBlock(
      QStringLiteral("```[\\s\\S]*?(```|$)"));
  static const QRegularExpression spaces(QStringLiteral("\\s+"));
  QString speech = message;
  speech.remove(codeBlock);
  speech.remove(QLatin1Char('`'));
  speech.remove(QLatin1Char('*'));
  return speech.replace(spaces, QStringLiteral(" ")).trimmed();
}

} // namespace devdialogue::viewmodels
