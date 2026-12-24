pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Standalone Leaderboard page (includes top-3 podium, full ranking table,
// and the local Term Debug mini-game).
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    title: I18n.t("Таблиця лідерів", "Leaderboard")
    subtitle: I18n.t(
        "Загальний рейтинг, співбесіди, серії щоденного квізу, досягнення та міні-гра «Дебаг термінів».",
        "Overall score, interviews, Daily Quiz streaks, achievements, and the Term Debug mini-game."
    )
    scrollable: true

    Item {
        Layout.fillWidth: true
        implicitHeight: lbContent.implicitHeight

        LeaderboardSection {
            id: lbContent
            width: Math.min(parent.width, leaderboardVM.mode === "achievements" ? 1060 : 860)
            anchors.horizontalCenter: parent.horizontalCenter
            activeSection: page.active
            onOpenSignInRequested: authVM.isLoginModalOpen = true
        }
    }
}

