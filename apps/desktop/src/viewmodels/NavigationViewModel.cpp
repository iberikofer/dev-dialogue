#include "viewmodels/NavigationViewModel.hpp"

#include <QClipboard>
#include <QGuiApplication>

namespace devdialogue::viewmodels {

NavigationViewModel::NavigationViewModel(QObject *parent)
    : QObject(parent), m_currentViewIndex(ViewIndex::Landing) {}

int NavigationViewModel::currentViewIndex() const { return m_currentViewIndex; }

void NavigationViewModel::setCurrentViewIndex(int index) {
  if (m_currentViewIndex != index) {
    m_currentViewIndex = index;
    emit currentViewIndexChanged(m_currentViewIndex);
  }
}

QString NavigationViewModel::activeInterviewId() const {
  return m_activeInterviewId;
}

void NavigationViewModel::navigateToLanding() {
  setCurrentViewIndex(ViewIndex::Landing);
}

void NavigationViewModel::navigateToDashboard() {
  setCurrentViewIndex(ViewIndex::Dashboard);
}

void NavigationViewModel::navigateToSetup() {
  setCurrentViewIndex(ViewIndex::Setup);
}

void NavigationViewModel::navigateToChat(const QString &interviewId) {
  m_activeInterviewId = interviewId;
  emit activeInterviewIdChanged(m_activeInterviewId);
  setCurrentViewIndex(ViewIndex::ChatRoom);
}

void NavigationViewModel::navigateToReport(const QString &interviewId) {
  m_activeInterviewId = interviewId;
  emit activeInterviewIdChanged(m_activeInterviewId);
  setCurrentViewIndex(ViewIndex::Report);
}

void NavigationViewModel::navigateToAdmin() {
  setCurrentViewIndex(ViewIndex::Admin);
}

void NavigationViewModel::navigateToPreparation() {
  setCurrentViewIndex(ViewIndex::Preparation);
}

void NavigationViewModel::navigateToTraining() {
  setCurrentViewIndex(ViewIndex::Training);
}

void NavigationViewModel::navigateToStudyPlan() {
  setCurrentViewIndex(ViewIndex::StudyPlan);
}

void NavigationViewModel::navigateToDailyQuestion() {
  setCurrentViewIndex(ViewIndex::DailyQuestion);
}

void NavigationViewModel::navigateToAchievements() {
  setCurrentViewIndex(ViewIndex::Achievements);
}

void NavigationViewModel::navigateToAnalytics() {
  setCurrentViewIndex(ViewIndex::Analytics);
}

void NavigationViewModel::navigateToLibrary() {
  setCurrentViewIndex(ViewIndex::Library);
}

void NavigationViewModel::copyToClipboard(const QString &text) const {
  if (QClipboard *clipboard = QGuiApplication::clipboard()) {
    clipboard->setText(text);
  }
}

} // namespace devdialogue::viewmodels
