#pragma once

#include <QAbstractItemModel>
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <memory>
#include <optional>

#include "services/InterviewService.hpp"
#include "viewmodels/MessageListModel.hpp"
#include "viewmodels/NavigationViewModel.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

// Interview room controller (port of the web ChatRoom.tsx): the transcript,
// sending answers, the session clock and finishing the interview.
class ChatViewModel : public QObject, public support::BackendAware {
    Q_OBJECT
    Q_PROPERTY(QString interviewId READ interviewId NOTIFY sessionChanged)
    Q_PROPERTY(QString currentDirection READ currentDirection NOTIFY sessionChanged)
    Q_PROPERTY(QString currentLevel READ currentLevel NOTIFY sessionChanged)
    Q_PROPERTY(QString sessionLanguage READ sessionLanguage NOTIFY sessionChanged)
    Q_PROPERTY(QAbstractItemModel* messagesModel READ messagesModel CONSTANT)
    Q_PROPERTY(int candidateAnswersCount READ candidateAnswersCount NOTIFY messagesChanged)
    Q_PROPERTY(bool isBusy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(bool isCompleting READ isCompleting NOTIFY completingChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString lastUnsentAnswer READ lastUnsentAnswer NOTIFY unsyncedStateChanged)
    Q_PROPERTY(bool hasPendingRetryMessage READ hasPendingRetryMessage NOTIFY unsyncedStateChanged)
    Q_PROPERTY(bool hasUnsyncedCompletion READ hasUnsyncedCompletion NOTIFY unsyncedStateChanged)
    Q_PROPERTY(QString elapsedText READ elapsedText NOTIFY elapsedChanged)
    // True for a session that runs locally without the backend.
    Q_PROPERTY(bool isLocalSession READ isLocalSession NOTIFY sessionChanged)
    // A session is open and not finished yet (drives the sidebar entry).
    Q_PROPERTY(bool hasActiveSession READ hasActiveSession NOTIFY sessionChanged)
    // True after the interviewer scores an answer and offers follow-up choices instead of free text.
    Q_PROPERTY(bool awaitingNextAction READ awaitingNextAction NOTIFY actionStateChanged)
    Q_PROPERTY(QStringList suggestedActions READ suggestedActions NOTIFY actionStateChanged)
    // The spoken words for the actions shown now: «далі», «еталон», «поясни бал», «завершити».
    Q_PROPERTY(QString voiceCommandWords READ voiceCommandWords NOTIFY actionStateChanged)
    // Server-run progress: 0 = intro, 1..total = technical question; -1 when the server does not track it.
    Q_PROPERTY(int questionNumber READ questionNumber NOTIFY progressChanged)
    Q_PROPERTY(int totalQuestions READ totalQuestions NOTIFY progressChanged)
    // Score of the last answer (-1 = none) and its criteria as [{name, score}].
    Q_PROPERTY(int lastScore READ lastScore NOTIFY progressChanged)
    Q_PROPERTY(QVariantList lastCriteria READ lastCriteria NOTIFY progressChanged)
    // A hint about the last voice input: nothing heard, not recognised, not a command.
    Q_PROPERTY(QString voiceNotice READ voiceNotice NOTIFY voiceNoticeChanged)
    // Subtitles under the avatar: the last line of the conversation, with code blocks replaced by a note.
    Q_PROPERTY(QString subtitleText READ subtitleText NOTIFY messagesChanged)
    Q_PROPERTY(bool subtitleFromCandidate READ subtitleFromCandidate NOTIFY messagesChanged)

    // 3D Avatar state & controls (interview room + Debug wardrobe/voice panel).
    Q_PROPERTY(QString avatarEmotion READ avatarEmotion NOTIFY avatarEmotionChanged)
    Q_PROPERTY(qreal avatarVolume READ avatarVolume WRITE setAvatarVolume NOTIFY avatarVolumeChanged)
    Q_PROPERTY(bool avatarMuted READ avatarMuted WRITE setAvatarMuted NOTIFY avatarMutedChanged)
    Q_PROPERTY(QString avatarVoice READ avatarVoice WRITE setAvatarVoice NOTIFY avatarVoiceChanged)
    Q_PROPERTY(QString avatarOutputMode READ avatarOutputMode WRITE setAvatarOutputMode NOTIFY avatarOutputModeChanged)
    Q_PROPERTY(QString avatarSoundEffect READ avatarSoundEffect WRITE setAvatarSoundEffect NOTIFY avatarSoundEffectChanged)
    Q_PROPERTY(QString avatarGender READ avatarGender WRITE setAvatarGender NOTIFY avatarGenderChanged)
    Q_PROPERTY(QString avatarPreset READ avatarPreset WRITE setAvatarPreset NOTIFY avatarPresetChanged)
    Q_PROPERTY(bool hatVisible READ hatVisible WRITE setHatVisible NOTIFY avatarWardrobeChanged)
    Q_PROPERTY(bool glassesVisible READ glassesVisible WRITE setGlassesVisible NOTIFY avatarWardrobeChanged)
    Q_PROPERTY(bool tieVisible READ tieVisible WRITE setTieVisible NOTIFY avatarWardrobeChanged)
    Q_PROPERTY(bool hornsVisible READ hornsVisible WRITE setHornsVisible NOTIFY avatarWardrobeChanged)
    Q_PROPERTY(bool haloVisible READ haloVisible WRITE setHaloVisible NOTIFY avatarWardrobeChanged)
    Q_PROPERTY(QVariantList availableVoices READ availableVoices CONSTANT)
    Q_PROPERTY(QVariantList availablePresets READ availablePresets CONSTANT)
    Q_PROPERTY(QVariantList availableSoundEffects READ availableSoundEffects CONSTANT)

public:
    explicit ChatViewModel(std::shared_ptr<services::InterviewService> interviewService,
                           NavigationViewModel* navigation, QObject* parent = nullptr);

    // Text for the avatar's voice: ``` code blocks stay in the chat only, markdown marks are dropped.
    static QString speechText(const QString& message);
    // What the avatar says for a long reply (reference, score explanation): its first two sentences,
    // and a third while that stays within 300 characters. Always whole sentences.
    static QString spokenPart(const QString& text);
    // True when recognised speech holds no content, only fillers and noise («е-е», «ну, так», «Yeah, um.»).
    Q_INVOKABLE static bool isFillerSpeech(const QString& text);
    // The follow-up action a short spoken phrase asks for («далі», «еталон», «поясни бал»,
    // «завершити»), or empty when it is not a command.
    static QString voiceCommand(const QString& text);
    QString voiceNotice() const { return m_voiceNotice; }
    QString voiceCommandWords() const;
    QString subtitleText() const;
    bool subtitleFromCandidate() const;

    QString interviewId() const { return m_interviewId; }
    QString currentDirection() const { return m_direction; }
    QString currentLevel() const { return m_level; }
    QString sessionLanguage() const { return m_language; }
    QAbstractItemModel* messagesModel() { return &m_messages; }
    int candidateAnswersCount() const { return m_answeredCount; }
    bool isBusy() const { return m_isBusy; }
    bool isCompleting() const { return m_isCompleting; }
    QString errorMessage() const { return m_errorMessage; }
    QString lastUnsentAnswer() const { return m_lastUnsentAnswer; }
    bool hasPendingRetryMessage() const { return !m_lastUnsentAnswer.isEmpty(); }
    bool hasUnsyncedCompletion() const { return m_hasUnsyncedCompletion; }
    // Session time as "mm:ss".
    QString elapsedText() const;
    bool isLocalSession() const { return m_offline; }
    bool hasActiveSession() const { return !m_interviewId.isEmpty() && !m_completed; }
    bool awaitingNextAction() const { return m_awaitingNextAction; }
    QStringList suggestedActions() const { return m_suggestedActions; }
    int questionNumber() const { return m_questionNumber; }
    int totalQuestions() const { return m_totalQuestions; }
    int lastScore() const { return m_lastScore; }
    QVariantList lastCriteria() const { return m_lastCriteria; }

    QString avatarEmotion() const { return m_avatarEmotion; }
    qreal avatarVolume() const { return m_avatarVolume; }
    bool avatarMuted() const { return m_avatarMuted; }
    QString avatarVoice() const { return m_avatarVoice; }
    QString avatarOutputMode() const { return m_avatarOutputMode; }
    QString avatarSoundEffect() const { return m_avatarSoundEffect; }
    QString avatarGender() const { return m_avatarGender; }
    QString avatarPreset() const { return m_avatarPreset; }
    bool hatVisible() const { return m_hatVisible; }
    bool glassesVisible() const { return m_glassesVisible; }
    bool tieVisible() const { return m_tieVisible; }
    bool hornsVisible() const { return m_hornsVisible; }
    bool haloVisible() const { return m_haloVisible; }
    QVariantList availableVoices() const;
    QVariantList availablePresets() const;
    QVariantList availableSoundEffects() const;

    Q_INVOKABLE void setAvatarVolume(qreal volume);
    Q_INVOKABLE void setAvatarMuted(bool muted);
    Q_INVOKABLE void toggleAvatarMute();
    Q_INVOKABLE void stopAvatarSpeech();
    Q_INVOKABLE void setAvatarVoice(const QString& voiceId);
    Q_INVOKABLE void setAvatarOutputMode(const QString& mode);
    Q_INVOKABLE void toggleAvatarOutputMode();
    Q_INVOKABLE void setAvatarSoundEffect(const QString& soundFile);
    Q_INVOKABLE void cycleAvatarSoundEffect();
    Q_INVOKABLE void setAvatarGender(const QString& gender);
    Q_INVOKABLE void setAvatarPreset(const QString& presetId);
    Q_INVOKABLE void setAccessoryVisible(const QString& name, bool visible);
    void setHatVisible(bool visible) { setAccessoryVisible(QStringLiteral("Hat"), visible); }
    void setGlassesVisible(bool visible) { setAccessoryVisible(QStringLiteral("Glasses"), visible); }
    void setTieVisible(bool visible) { setAccessoryVisible(QStringLiteral("Tie"), visible); }
    void setHornsVisible(bool visible) { setAccessoryVisible(QStringLiteral("Horns"), visible); }
    void setHaloVisible(bool visible) { setAccessoryVisible(QStringLiteral("Halo"), visible); }
    Q_INVOKABLE void toggleAccessory(const QString& name);
    Q_INVOKABLE void triggerTestEmotion(const QString& emotion);

    // Posts the candidate's answer and appends the interviewer's reply. Explicit
    // offline sessions use scripted demo replies; online sessions report errors
    // and preserve the draft for retry.
    Q_INVOKABLE void sendAnswer(const QString& text, bool voice = false);
    Q_INVOKABLE void retryLastMessage();

    // Executes one of the post-evaluation actions (explain_reference, explain_answer, next_question, finish).
    Q_INVOKABLE void triggerFollowUpAction(const QString& action);
    Q_INVOKABLE bool hasSuggestedAction(const QString& action) const { return m_suggestedActions.contains(action); }

    // Takes recognised speech: an answer is sent, a command after the score runs its action,
    // fillers and anything else only show a hint. While the interviewer is busy the text is
    // returned for the input box instead.
    Q_INVOKABLE QString handleVoiceInput(const QString& text);
    // Takes speech dictated with the chat field's mic: returns the text for the input box and sends
    // nothing, so the candidate can fix it first. Fillers return nothing and show the "no words" hint.
    Q_INVOKABLE QString handleDictation(const QString& text);
    // Shows a hint for a voice problem: "no_speech", "error" or "mic_ready".
    Q_INVOKABLE void showVoiceNotice(const QString& kind);

    // Finishes the interview and opens the report.
    Q_INVOKABLE void completeInterview();

    // Resumes an existing interview by loading its transcript.
    Q_INVOKABLE void openSession(const QString& interviewId);

    // Milliseconds before a scripted demo reply appears (tests shorten it).
    void setFallbackReplyDelay(int milliseconds) { m_fallbackReplyDelayMs = milliseconds; }

    void setEnsureServicesProbe(std::function<void()> probe) { m_ensureServicesProbe = std::move(probe); }
    void setLocalModelReadyProbe(std::function<bool()> probe) { m_localModelReadyProbe = std::move(probe); }

public slots:
    // Starts a freshly created interview (wired to SetupViewModel::interviewStarted).
    // `totalQuestions` > 0 means the server runs the flow and the first message is the intro.
    void beginSession(const QString& interviewId, const QString& direction, const QString& level,
                      const QString& language, const QString& firstQuestion, bool offline,
                      int totalQuestions = 0);
    // Retries pending unsynced completion once backend connectivity recovers.
    void onBackendOnlineRecovered();

signals:
    void sessionChanged();
    void messagesChanged();
    void busyChanged();
    void completingChanged();
    void errorMessageChanged();
    void unsyncedStateChanged();
    void restoreDraftRequested(const QString& text);
    void elapsedChanged();
    void actionStateChanged();
    void progressChanged();
    void voiceNoticeChanged();
    void interviewCompleted(const QString& interviewId);
    void interviewCompletedWithScore(const QString& interviewId, const QString& direction,
                                     const QString& level, int score);
    void localModelRequired();
    void avatarEmotionChanged();
    void avatarVolumeChanged();
    void avatarMutedChanged();
    void avatarVoiceChanged();
    void avatarOutputModeChanged();
    void avatarSoundEffectChanged();
    void avatarGenderChanged();
    void avatarPresetChanged();
    void avatarWardrobeChanged();
    void avatarSpeakRequested(const QString& text, const QString& emotion,
                              const QStringList& actionsSequence, const QJsonArray& uiCommands);
    void avatarReactRequested(const QString& emotion,
                              const QStringList& actionsSequence, const QJsonArray& uiCommands);
    void avatarSpeechStopRequested();

private:
    void applyAvatarResponse(const QString& textToSpeak, const QString& emotion,
                             const std::vector<std::string>& actionsSequence,
                             const std::vector<models::AvatarUiCommand>& uiCommands);
    void syncUiCommandState(const models::AvatarUiCommand& cmd);
    void setActionState(bool awaiting, const QStringList& actions);
    // Takes progress, score and criteria from a server reply. Returns false
    // when the server does not track progress (demo API), so the caller keeps
    // counting answers itself.
    bool applyServerProgress(const models::SendMessageResponse& reply);
    void clearLastScore();
    void showThinking();
    void resetSession(const QString& interviewId, const QString& direction, const QString& level,
                      const QString& language, bool offline);
    void appendMessage(const QString& role, const QString& content);
    void appendWelcome();
    void scheduleFallbackReply(int answersBefore);
    // Keeps a finished local interview in the demo history.
    void recordLocalInterview() const;
    void setBusy(bool busy);
    void setCompleting(bool completing);
    void setErrorMessage(const QString& message);
    void setVoiceNotice(const QString& notice);

    std::shared_ptr<services::InterviewService> m_interviewService;
    NavigationViewModel* m_navigation;
    std::function<void()> m_ensureServicesProbe;
    std::function<bool()> m_localModelReadyProbe;
    MessageListModel m_messages;
    QTimer m_clock;

    QString m_interviewId;
    QString m_direction;
    QString m_level;
    QString m_language;
    QString m_errorMessage;
    QString m_lastUnsentAnswer;
    std::string m_startedAt;
    // Incremented for every new session so late replies of an old one are ignored.
    int m_sessionToken{0};
    int m_elapsedSeconds{0};
    int m_fallbackReplyDelayMs{900};
    bool m_offline{false};
    bool m_completed{false};
    bool m_hasUnsyncedCompletion{false};
    bool m_isBusy{false};
    bool m_isCompleting{false};
    bool m_awaitingNextAction{false};
    int m_answeredCount{0};
    QStringList m_suggestedActions;
    int m_questionNumber{-1};
    int m_totalQuestions{5};
    int m_lastScore{-1};
    QVariantList m_lastCriteria;
    QString m_voiceNotice;

    QString m_avatarEmotion{QStringLiteral("smile")};
    qreal m_avatarVolume{0.85};
    bool m_avatarMuted{true};
    QString m_avatarVoice{QStringLiteral("uk-UA-OstapNeural")};
    QString m_avatarOutputMode{QStringLiteral("voice")};
    QString m_avatarSoundEffect{QStringLiteral("dialogue_blip_soft.wav")};
    QString m_avatarGender{QStringLiteral("Male")};
    QString m_avatarPreset{QStringLiteral("realistic")};
    bool m_hatVisible{false};
    bool m_glassesVisible{false};
    bool m_tieVisible{false};
    bool m_hornsVisible{false};
    bool m_haloVisible{false};
};

} // namespace devdialogue::viewmodels
