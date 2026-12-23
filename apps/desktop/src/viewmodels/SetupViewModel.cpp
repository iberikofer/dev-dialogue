#include "viewmodels/SetupViewModel.hpp"

#include <QPointer>
#include <variant>

#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

namespace {

// A request the server understood and refused (validation, daily limit,
// permissions) is reported to the user.
bool isRejectedByServer(const models::ApiError& error) {
    return !error.isNetworkDown && error.statusCode >= 400 && error.statusCode < 500
        && error.statusCode != 401 && error.statusCode != 404;
}

} // namespace

SetupViewModel::SetupViewModel(std::shared_ptr<services::InterviewService> interviewService,
                               NavigationViewModel* navigation, QObject* parent)
    : QObject(parent), m_interviewService(std::move(interviewService)), m_navigation(navigation) {}

void SetupViewModel::setDirection(const QString& value) {
    if (m_direction != value) {
        m_direction = value;
        emit directionChanged();
    }
}

void SetupViewModel::setLevel(const QString& value) {
    if (m_level != value) {
        m_level = value;
        emit levelChanged();
    }
}

void SetupViewModel::setLanguage(const QString& value) {
    if (m_language != value) {
        m_language = value;
        emit languageChanged();
    }
}

void SetupViewModel::setLocalModelReadyProbe(std::function<bool()> probe) {
    m_localModelReadyProbe = std::move(probe);
}

void SetupViewModel::start() {
    startWithContext(m_direction, m_level, m_language, QString());
}

void SetupViewModel::startWithContext(const QString& direction, const QString& level,
                                      const QString& language, const QString& studyPlanContext) {
    if (m_isBusy) {
        return;
    }
    if (!direction.trimmed().isEmpty()) {
        setDirection(direction.trimmed().toLower());
    }
    if (!level.trimmed().isEmpty()) {
        setLevel(level.trimmed().toLower());
    }
    if (!language.trimmed().isEmpty()) {
        setLanguage(language.trimmed().toLower());
    }
    setErrorMessage(QString());

    if (m_ensureServicesProbe) {
        m_ensureServicesProbe();
    }

    if (m_localModelReadyProbe && !m_localModelReadyProbe()) {
        setErrorMessage(tr("Спочатку завантажте та підготуйте локальну модель у Профілі."));
        emit localModelRequired();
        return;
    }

    if (!m_interviewService || !backendLikelyOnline()) {
        setErrorMessage(tr("Сервіс ще запускається або недоступний. Спробуйте за кілька секунд."));
        return;
    }

    setBusy(true);
    models::CreateInterviewRequest request;
    request.direction = support::enumFromString<models::InterviewDirection>(m_direction);
    request.level = support::enumFromString<models::InterviewLevel>(m_level);
    request.language = support::enumFromString<models::InterviewLanguage>(m_language);
    request.studyPlanContext = studyPlanContext.trimmed().toStdString();

    QPointer<SetupViewModel> self(this);
    m_interviewService->createInterview(
        request, [self](const std::variant<models::CreateInterviewResponse, models::ApiError>& result) {
            if (!self) {
                return;
            }
            self->setBusy(false);
            if (const auto* created = std::get_if<models::CreateInterviewResponse>(&result)) {
                self->launch(QString::fromStdString(created->interviewId),
                             QString::fromStdString(created->firstQuestion), false,
                             created->totalQuestions.value_or(0));
                return;
            }
            const models::ApiError& error = std::get<models::ApiError>(result);
            if (isRejectedByServer(error)) {
                const QString msg = QString::fromStdString(error.message);
                self->setErrorMessage(msg);
                if (error.code == "LOCAL_MODEL_REQUIRED"
                    || msg.contains(QStringLiteral("Local AI model"), Qt::CaseInsensitive)) {
                    emit self->localModelRequired();
                }
                return;
            }
            const QString fallbackErr = QString::fromStdString(error.message).trimmed();
            self->setErrorMessage(fallbackErr.isEmpty()
                ? tr("Не вдалося створити сесію співбесіди. Перевірте локальний сервер.")
                : fallbackErr);
        });
}

void SetupViewModel::setBusy(bool busy) {
    if (m_isBusy != busy) {
        m_isBusy = busy;
        emit busyChanged();
    }
}

void SetupViewModel::setErrorMessage(const QString& message) {
    if (m_errorMessage != message) {
        m_errorMessage = message;
        emit errorMessageChanged();
    }
}

void SetupViewModel::launch(const QString& interviewId, const QString& firstQuestion, bool offline,
                            int totalQuestions) {
    emit interviewStarted(interviewId, m_direction, m_level, m_language, firstQuestion, offline, totalQuestions);
    if (m_navigation) {
        m_navigation->navigateToChat(interviewId);
    }
}

} // namespace devdialogue::viewmodels
