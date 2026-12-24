pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// New interview: choose track, level and language on the left; the summary
// panel on the right always shows the current choice and starts the session.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    onActiveChanged: {
        if (active) {
            backendVM.ensureAllServicesRunning()
            if (!avatarHost.ready && !backendVM.isOffline) {
                avatarHost.reload()
            }
        }
    }
    title: I18n.t("Нова співбесіда", "New interview")
    subtitle: I18n.t("Оберіть напрямок, рівень і мову інтерв'ю.", "Pick a track, a level and the interview language.")

    readonly property var directions: [
        { id: "frontend", icon: "code-xml", title: qsTr("Frontend"),
          desc: qsTr("React, Next.js, TypeScript, browser APIs, CSS architecture") },
        { id: "backend", icon: "server", title: qsTr("Backend"),
          desc: qsTr("ASP.NET Core, C#, databases, REST, async, system design") },
        { id: "devops", icon: "cloud-cog", title: qsTr("DevOps"),
          desc: qsTr("Docker, CI/CD, Kubernetes, monitoring, cloud") },
        { id: "qa", icon: "circle-check", title: qsTr("Quality Assurance"),
          desc: qsTr("Test design, automation, regression, API testing") },
        { id: "pm", icon: "briefcase", title: qsTr("Project Management"),
          desc: qsTr("Agile, backlog, risk management, team dynamics") }
    ]
    readonly property var levels: [
        { id: "junior", title: "Junior", subtitle: I18n.t("Основи розробки, API та практика", "Hands-on development and APIs"), disabled: false },
        { id: "middle", title: "Middle", subtitle: I18n.t("Архітектура, патерни та внутрішні механізми", "Architecture and internals"), disabled: false },
        { id: "senior", title: "Senior", subtitle: I18n.t("Масштабування, системний дизайн та trade-offs", "System design, scaling & trade-offs"), disabled: true }
    ]
    readonly property var languages: [
        { id: "uk", short: "UA", title: "Українська" },
        { id: "en", short: "EN", title: "English" }
    ]

    function lookup(list, id) {
        for (let i = 0; i < list.length; ++i)
            if (list[i].id === id)
                return list[i]
        return list[0]
    }

    component SectionLabel: MonoText {
        Layout.fillWidth: true
        caps: true
        font.weight: Typography.semibold
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 24

        // ------------------------------------------------------ Choices
        Flickable {
            id: choices
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: choiceColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThemedScrollBar {}

            ColumnLayout {
                id: choiceColumn
                width: choices.width - 12
                spacing: 12

                AlertBox {
                    visible: !backendVM.systemFullyReady
                    Layout.fillWidth: true
                    Layout.bottomMargin: 4
                    tone: (backendVM.readinessStage === "llm_missing" || backendVM.readinessStage === "error")
                        ? "error" : "info"
                    text: {
                        switch (backendVM.readinessStage) {
                        case "api":
                            return I18n.t("Підготовка системи (%1%)… Співбесіда розблокується автоматично.",
                                          "Preparing system (%1%)… Interview will unlock automatically.")
                                .arg(backendVM.readinessPercent)
                        case "llm_download":
                            return I18n.t("Завантаження моделі %1 (%2%)… Співбесіда розблокується після завершення.",
                                          "Downloading model %1 (%2%)… Interview will unlock once ready.")
                                .arg(backendVM.localModelName).arg(backendVM.modelDownloadProgress)
                        case "llm_warmup":
                            return I18n.t("Модель (%1) прогрівається в пам'яті (%2%)… зачекайте кілька секунд.",
                                          "Model (%1) is warming up in memory (%2%)… please wait a few seconds.")
                                .arg(backendVM.localModelName).arg(backendVM.readinessPercent)
                        case "stt_download":
                            return I18n.t("Завантаження модуля розпізнавання голосу (%1%)…",
                                          "Downloading voice recognition module (%1%)…")
                                .arg(backendVM.sttDownloadProgress)
                        case "stt_init":
                            return I18n.t("Підготовка розпізнавання голосу (%1%)…",
                                          "Preparing voice recognition (%1%)…")
                                .arg(backendVM.readinessPercent)
                        case "llm_missing":
                            return I18n.t("Модель (%1) не завантажена. Оберіть та завантажте її у «Профіль → Модель».",
                                          "Model (%1) is not downloaded. Please select and download it in Profile → Model.")
                                .arg(backendVM.localModelName)
                        default:
                            return backendVM.localModelError !== ""
                                ? backendVM.localModelError
                                : (backendVM.sttError !== ""
                                    ? backendVM.sttError
                                    : I18n.t("Підготовка сервісів (%1%)…", "Preparing services (%1%)…").arg(backendVM.readinessPercent))
                        }
                    }
                }

                AlertBox {
                    visible: setupVM.errorMessage !== ""
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                    text: setupVM.errorMessage
                }

                SectionLabel { text: qsTr("Track") }
                GridLayout {
                    id: trackGrid
                    Layout.fillWidth: true
                    columns: width > 760 ? 3 : 2
                    columnSpacing: 12
                    rowSpacing: 12

                    Repeater {
                        model: page.directions
                        SelectCard {
                            id: trackCard
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: (trackGrid.width - trackGrid.columnSpacing * (trackGrid.columns - 1)) / trackGrid.columns
                            selected: setupVM.direction === modelData.id
                            onClicked: setupVM.direction = modelData.id

                            contentItem: RowLayout {
                                spacing: 14
                                Rectangle {
                                    Layout.alignment: Qt.AlignTop
                                    implicitWidth: 40
                                    implicitHeight: 40
                                    radius: Theme.radiusMd
                                    color: trackCard.selected ? Theme.primary : Theme.zinc800
                                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                                    Icon {
                                        anchors.centerIn: parent
                                        name: trackCard.modelData.icon
                                        size: 20
                                        color: trackCard.selected ? Theme.textOnAccent : Theme.zinc400
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignTop
                                    spacing: 4
                                    AppText {
                                        Layout.fillWidth: true
                                        text: trackCard.modelData.title
                                        font.weight: Typography.semibold
                                        elide: Text.ElideRight
                                    }
                                    AppText {
                                        Layout.fillWidth: true
                                        text: trackCard.modelData.desc
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.xs
                                        lineHeight: Typography.leadingNormal
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                        }
                    }
                }

                SectionLabel { Layout.topMargin: 16; text: I18n.t("Рівень", "Level") }
                RowLayout {
                    id: levelRow
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: page.levels
                        Item {
                            id: levelWrap
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            implicitHeight: levelCard.implicitHeight

                            SelectCard {
                                id: levelCard
                                anchors.fill: parent
                                enabled: !levelWrap.modelData.disabled
                                opacity: levelWrap.modelData.disabled ? 0.5 : 1.0
                                selected: !levelWrap.modelData.disabled && setupVM.level === levelWrap.modelData.id
                                onClicked: {
                                    if (!levelWrap.modelData.disabled)
                                        setupVM.level = levelWrap.modelData.id
                                }
                                contentItem: ColumnLayout {
                                    spacing: 4
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        AppText {
                                            text: levelWrap.modelData.title
                                            font.weight: Typography.semibold
                                        }
                                        Badge {
                                            visible: levelWrap.modelData.disabled
                                            tone: "amber"
                                            text: I18n.t("В розробці", "Soon")
                                            fontSize: Typography.micro
                                        }
                                    }
                                    AppText {
                                        Layout.fillWidth: true
                                        text: levelWrap.modelData.subtitle
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.xs
                                        wrapMode: Text.WordWrap
                                    }
                                    Item { Layout.fillHeight: true }
                                }
                            }

                            HoverHandler {
                                id: seniorHover
                                enabled: levelWrap.modelData.disabled
                            }
                            AppToolTip {
                                visible: levelWrap.modelData.disabled && seniorHover.hovered
                                text: I18n.t("В розробці — скоро буде доступно", "In development — coming soon")
                            }
                        }
                    }
                }

                SectionLabel { Layout.topMargin: 16; text: qsTr("Interview language") }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 420
                    spacing: 12
                    Repeater {
                        model: page.languages
                        SelectCard {
                            id: languageCard
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            selected: setupVM.language === modelData.id
                            onClicked: {
                                setupVM.language = modelData.id
                                settingsVM.modelLanguage = modelData.id
                            }
                            contentItem: RowLayout {
                                spacing: 12
                                MonoText {
                                    text: languageCard.modelData.short
                                    color: languageCard.selected ? Theme.blue300 : Theme.zinc500
                                    font.pixelSize: Typography.base
                                    font.weight: Typography.bold
                                }
                                AppText {
                                    Layout.fillWidth: true
                                    text: languageCard.modelData.title
                                    font.weight: Typography.semibold
                                }
                            }
                        }
                    }
                }
                Item { implicitHeight: 8 }
            }
        }

        // ------------------------------------------------------ Summary
        DarkCard {
            Layout.preferredWidth: 300
            Layout.alignment: Qt.AlignTop
            padding: 24
            fillColor: Theme.alpha(Theme.zinc900, 0.7)

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                MonoText {
                    caps: true
                    text: qsTr("Your session")
                    font.weight: Typography.semibold
                }

                Repeater {
                    model: [
                        { label: qsTr("Track"), value: page.lookup(page.directions, setupVM.direction).title },
                        { label: qsTr("Level"), value: page.lookup(page.levels, setupVM.level).title },
                        { label: qsTr("Language"), value: page.lookup(page.languages, setupVM.language).title }
                    ]
                    RowLayout {
                        id: summaryRow
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.topMargin: 16
                        AppText {
                            Layout.fillWidth: true
                            text: summaryRow.modelData.label
                            color: Theme.zinc400
                        }
                        AppText {
                            text: summaryRow.modelData.value
                            font.weight: Typography.semibold
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 20
                    Layout.bottomMargin: 20
                    implicitHeight: 1
                    color: Theme.borderFaint
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Icon { Layout.alignment: Qt.AlignTop; name: "info"; size: 16; color: Theme.blue400 }
                    AppText {
                        Layout.fillWidth: true
                        text: qsTr("5–7 questions. Finish whenever you like and get a scorecard for the answers given.")
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                        lineHeight: Typography.leadingNormal
                        wrapMode: Text.WordWrap
                    }
                }

                TactileButton {
                    Layout.fillWidth: true
                    Layout.topMargin: 24
                    text: setupVM.isBusy ? I18n.t("Запуск...", "Starting...")
                        : (backendVM.readinessStage === "llm_missing"
                            ? I18n.t("Завантажити модель", "Download model")
                            : (!backendVM.systemFullyReady
                                ? I18n.t("Підготовка (%1%)…", "Preparing (%1%)…").arg(backendVM.readinessPercent)
                                : I18n.t("Почати співбесіду", "Start interview")))
                    iconRight: setupVM.isBusy ? "" : "arrow-right"
                    busy: setupVM.isBusy || (!backendVM.systemFullyReady && backendVM.readinessStage !== "llm_missing" && backendVM.readinessStage !== "error")
                    enabled: !setupVM.isBusy && (backendVM.systemFullyReady || backendVM.readinessStage === "llm_missing")
                    implicitHeight: 46
                    glow: true
                    onClicked: {
                        if (backendVM.readinessStage === "llm_missing") {
                            backendVM.downloadLocalModel()
                        } else {
                            setupVM.start()
                        }
                    }
                }
            }
        }
    }
}
