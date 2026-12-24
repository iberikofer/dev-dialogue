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
        "Рейтинг кандидатів із принаймні однією успішно пройденою співбесідою (50%+), та міні-гра «Дебаг термінів».",
        "Ranking of candidates with at least one passed interview (50%+), plus the Term Debug mini-game."
    )
    scrollable: true

    Item {
        Layout.fillWidth: true
        implicitHeight: lbContent.implicitHeight

        LeaderboardSection {
            id: lbContent
            width: Math.min(parent.width, 860)
            anchors.horizontalCenter: parent.horizontalCenter
            activeSection: page.active
            onOpenSignInRequested: authVM.isLoginModalOpen = true
        }
    }
}

