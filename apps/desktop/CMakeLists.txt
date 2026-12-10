cmake_minimum_required(VERSION 3.25)

project(DevDialogueDesktop
    VERSION 1.0.0
    DESCRIPTION "Dev Dialogue - Technical Interview Simulator C++ Desktop App"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Wconversion)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickControls2
    Network
    Svg
    Concurrent
)

find_package(nlohmann_json 3.11.3 REQUIRED)

# Qt6Keychain: mandatory in Release (without QUIET), warning in Debug
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    find_package(Qt6Keychain REQUIRED)
else()
    find_package(Qt6Keychain QUIET)
    if(NOT Qt6Keychain_FOUND)
        message(WARNING "Qt6Keychain not found in Debug mode. Falling back to in-memory secure storage.")
    endif()
endif()

# Screen view models and list models of the UI layer. Shared by the app and
# the test target.
set(DESKTOP_UI_VIEWMODEL_SOURCES
    src/viewmodels/AchievementsViewModel.cpp
    src/viewmodels/AnalyticsViewModel.cpp
    src/viewmodels/AdminViewModel.cpp
    src/viewmodels/BackendStatusViewModel.cpp
    src/viewmodels/ChatViewModel.cpp
    src/viewmodels/DailyQuestionViewModel.cpp
    src/viewmodels/DashboardViewModel.cpp
    src/viewmodels/DemoData.cpp
    src/viewmodels/FormValidator.cpp
    src/viewmodels/LeaderboardViewModel.cpp
    src/viewmodels/LibraryViewModel.cpp
    src/viewmodels/InterviewListModel.cpp
    src/viewmodels/MessageListModel.cpp
    src/viewmodels/NotesViewModel.cpp
    src/viewmodels/PreparationViewModel.cpp
    src/viewmodels/QuestionListModel.cpp
    src/viewmodels/ReportPdf.cpp
    src/viewmodels/ReportTips.cpp
    src/viewmodels/ReportViewModel.cpp
    src/viewmodels/SettingsViewModel.cpp
    src/viewmodels/SetupViewModel.cpp
    src/viewmodels/StudyPlanViewModel.cpp
    src/viewmodels/TrainingViewModel.cpp
)
set(DESKTOP_UI_VIEWMODEL_HEADERS
    include/viewmodels/AchievementsViewModel.hpp
    include/viewmodels/AnalyticsViewModel.hpp
    include/viewmodels/AdminViewModel.hpp
    include/viewmodels/BackendStatusViewModel.hpp
    include/viewmodels/ChatViewModel.hpp
    include/viewmodels/DailyQuestionViewModel.hpp
    include/viewmodels/DashboardViewModel.hpp
    include/viewmodels/DemoData.hpp
    include/viewmodels/FormValidator.hpp
    include/viewmodels/LeaderboardViewModel.hpp
    include/viewmodels/LibraryViewModel.hpp
    include/viewmodels/InterviewListModel.hpp
    include/viewmodels/MessageListModel.hpp
    include/viewmodels/NotesViewModel.hpp
    include/viewmodels/PreparationViewModel.hpp
    include/viewmodels/QuestionListModel.hpp
    include/viewmodels/ReportPdf.hpp
    include/viewmodels/ReportTips.hpp
    include/viewmodels/ReportViewModel.hpp
    include/viewmodels/SettingsViewModel.hpp
    include/viewmodels/SetupViewModel.hpp
    include/viewmodels/StudyPlanViewModel.hpp
    include/viewmodels/TrainingViewModel.hpp
    include/viewmodels/ViewModelSupport.hpp
)

add_executable(DevDialogue
    src/main.cpp
    
    # Core Infrastructure
    src/core/AppConfig.cpp
    include/core/AppConfig.hpp
    include/core/Constants.hpp
    
    # Models & Contracts
    include/models/ApiContracts.hpp
    include/models/PreparationModels.hpp
    include/models/StudyPlanModels.hpp
    include/models/TrainingModels.hpp

    # Network
    src/network/ApiClient.cpp
    include/network/ApiClient.hpp
    include/network/NetworkEndpoints.hpp

    # Services & Secure Storage
    include/services/ISecureStorage.hpp
    include/services/InMemorySecureStorage.hpp
    include/services/QtKeychainSecureStorage.hpp
    include/services/AuthService.hpp
    include/services/InterviewService.hpp
    include/services/LeaderboardService.hpp
    include/services/AdminService.hpp
    include/services/AvatarWebViewHost.hpp
    include/services/MicrophoneService.hpp
    include/services/MicConsent.hpp
    include/services/IPreparationService.hpp
    include/services/DemoPreparationService.hpp
    include/services/LocalStore.hpp
    include/services/IQuestionTrainingService.hpp
    include/services/TrainingQuestionBank.hpp
    include/services/LocalQuestionTrainingService.hpp
    include/services/StudyPlanService.hpp
    include/services/AchievementService.hpp
    include/services/InterviewInsights.hpp
    src/services/InMemorySecureStorage.cpp
    src/services/QtKeychainSecureStorage.cpp
    src/services/AuthService.cpp
    src/services/InterviewService.cpp
    src/services/LeaderboardService.cpp
    src/services/AdminService.cpp
    src/services/AvatarWebViewHost.cpp
    src/services/MicrophoneService.cpp
    src/services/DemoPreparationService.cpp
    src/services/LocalStore.cpp
    src/services/TrainingQuestionBank.cpp
    src/services/LocalQuestionTrainingService.cpp
    src/services/StudyPlanService.cpp
    src/services/AchievementService.cpp
    src/services/InterviewInsights.cpp
    
    # ViewModels
    src/viewmodels/AuthViewModel.cpp
    include/viewmodels/AuthViewModel.hpp
    src/viewmodels/NavigationViewModel.cpp
    include/viewmodels/NavigationViewModel.hpp
    ${DESKTOP_UI_VIEWMODEL_SOURCES}
    ${DESKTOP_UI_VIEWMODEL_HEADERS}
)

# GUI subsystem: no console window behind the app window.
if(WIN32)
    set_target_properties(DevDialogue PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_include_directories(DevDialogue PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/build/native/include
)

target_link_libraries(DevDialogue PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::Svg
    Qt6::Concurrent
    nlohmann_json::nlohmann_json
)

if(TARGET qt6keychain)
    target_link_libraries(DevDialogue PRIVATE qt6keychain)
    target_compile_definitions(DevDialogue PRIVATE HAS_QTKEYCHAIN=1)
elseif(TARGET Qt6Keychain::Qt6Keychain)
    target_link_libraries(DevDialogue PRIVATE Qt6Keychain::Qt6Keychain)
    target_compile_definitions(DevDialogue PRIVATE HAS_QTKEYCHAIN=1)
endif()

set(DEVDIALOGUE_APP_VERSION "" CACHE STRING "Application semantic version injected at build time")
if(NOT DEVDIALOGUE_APP_VERSION)
    set(REPO_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION")
    if(EXISTS "${REPO_VERSION_FILE}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${REPO_VERSION_FILE}")
        file(READ "${REPO_VERSION_FILE}" REPO_VERSION_RAW)
        string(STRIP "${REPO_VERSION_RAW}" REPO_VERSION_RAW)
        string(REGEX REPLACE "^[vV]" "" REPO_VERSION_RAW "${REPO_VERSION_RAW}")
        if(REPO_VERSION_RAW MATCHES "^[0-9]+\\.[0-9]+$")
            set(DEVDIALOGUE_APP_VERSION "${REPO_VERSION_RAW}.0")
        elseif(REPO_VERSION_RAW)
            set(DEVDIALOGUE_APP_VERSION "${REPO_VERSION_RAW}")
        endif()
    endif()
endif()
if(NOT DEVDIALOGUE_APP_VERSION)
    set(DEVDIALOGUE_APP_VERSION "${PROJECT_VERSION}")
endif()

set(DEV_DIALOGUE_DEFAULT_API_URL "" CACHE STRING "Optional default API URL embedded at build time")
set(DEV_DIALOGUE_DEFAULT_SUPABASE_URL "" CACHE STRING "Optional default Supabase URL embedded at build time")
set(DEV_DIALOGUE_DEFAULT_SUPABASE_ANON_KEY "" CACHE STRING "Optional default Supabase anon key embedded at build time")

set(DEVDIALOGUE_ONLINE_MODE "$<IF:$<CONFIG:Release>,1,0>")
set(REPO_FEATURES_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../../app-features.json")
if(EXISTS "${REPO_FEATURES_FILE}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${REPO_FEATURES_FILE}")
    file(READ "${REPO_FEATURES_FILE}" REPO_FEATURES_JSON)
    string(JSON FEAT_ONLINE ERROR_VARIABLE FEAT_ONLINE_ERR GET "${REPO_FEATURES_JSON}" "onlineMode")
    if(NOT FEAT_ONLINE_ERR AND FEAT_ONLINE STREQUAL "ON")
        set(DEVDIALOGUE_ONLINE_MODE 1)
    elseif(NOT FEAT_ONLINE_ERR AND FEAT_ONLINE STREQUAL "OFF")
        # Keep Release builds online by default even when repo app-features.json disables onlineMode for local Debug.
        set(DEVDIALOGUE_ONLINE_MODE "$<IF:$<CONFIG:Release>,1,0>")
    elseif(FEAT_ONLINE_ERR)
        string(JSON FEAT_AUTH ERROR_VARIABLE FEAT_AUTH_ERR GET "${REPO_FEATURES_JSON}" "authEnabled")
        if(NOT FEAT_AUTH_ERR AND FEAT_AUTH STREQUAL "ON")
            set(DEVDIALOGUE_ONLINE_MODE 1)
        elseif(NOT FEAT_AUTH_ERR AND FEAT_AUTH STREQUAL "OFF")
            set(DEVDIALOGUE_ONLINE_MODE "$<IF:$<CONFIG:Release>,1,0>")
        endif()
    endif()
endif()

execute_process(
    COMMAND git -C "${CMAKE_CURRENT_SOURCE_DIR}/../.." rev-parse --short HEAD
    OUTPUT_VARIABLE DEVDIALOGUE_GIT_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT DEVDIALOGUE_GIT_COMMIT)
    set(DEVDIALOGUE_GIT_COMMIT "dev")
endif()
target_compile_definitions(DevDialogue PRIVATE
    DEVDIALOGUE_GIT_COMMIT="${DEVDIALOGUE_GIT_COMMIT}"
    DEVDIALOGUE_APP_VERSION="${DEVDIALOGUE_APP_VERSION}"
    DEVDIALOGUE_ONLINE_MODE=${DEVDIALOGUE_ONLINE_MODE}
    DEV_DIALOGUE_ONLINE_MODE=${DEVDIALOGUE_ONLINE_MODE}
    DEV_DIALOGUE_DEFAULT_API_URL="${DEV_DIALOGUE_DEFAULT_API_URL}"
    DEV_DIALOGUE_DEFAULT_SUPABASE_URL="${DEV_DIALOGUE_DEFAULT_SUPABASE_URL}"
    DEV_DIALOGUE_DEFAULT_SUPABASE_ANON_KEY="${DEV_DIALOGUE_DEFAULT_SUPABASE_ANON_KEY}"
)

if(WIN32)
    target_link_libraries(DevDialogue PRIVATE Crypt32 Advapi32 ole32 oleaut32 winmm psapi)
    set(WEBVIEW2_LOADER_DLL "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/build/native/x64/WebView2Loader.dll")
    if(EXISTS "${WEBVIEW2_LOADER_DLL}")
        add_custom_command(TARGET DevDialogue POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${WEBVIEW2_LOADER_DLL}"
                "$<TARGET_FILE_DIR:DevDialogue>/WebView2Loader.dll"
            COMMENT "Copying WebView2Loader.dll next to DevDialogue.exe..."
        )
    endif()
endif()

# Application icon shown by Explorer and the taskbar (resources/app).
if(WIN32)
    target_sources(DevDialogue PRIVATE resources/app/app-icon.rc)
endif()

# Design-token singletons (each file also declares `pragma Singleton`).
set_source_files_properties(
    qml/styles/Theme.qml
    qml/styles/Typography.qml
    qml/styles/Icons.qml
    qml/styles/I18n.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE
)

# Bundled icon set (see resources/NOTICE.md).
file(GLOB DESKTOP_ICON_FILES
    RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    CONFIGURE_DEPENDS
    resources/icons/*.svg
)

qt_add_qml_module(DevDialogue
    URI "DevDialogue.App"
    VERSION 1.0
    QML_FILES
        qml/Main.qml

        # Design tokens
        qml/styles/Theme.qml
        qml/styles/Typography.qml
        qml/styles/Icons.qml
        qml/styles/I18n.qml

        # Reusable components
        qml/components/AchievementBadge3D.qml
        qml/components/AchievementInspectModal.qml
        qml/components/AchievementUnlockBanner.qml
        qml/components/AlertBox.qml
        qml/components/AppPage.qml
        qml/components/AppText.qml
        qml/components/AppToolTip.qml
        qml/components/Badge.qml
        qml/components/DarkCard.qml
        qml/components/DarkTextArea.qml
        qml/components/DarkTextField.qml
        qml/components/DeviceSettingsOverlay.qml
        qml/components/GlowBlob.qml
        qml/components/Icon.qml
        qml/components/KpiTile.qml
        qml/components/LeaderboardSection.qml
        qml/components/LocalModelOverlay.qml
        qml/components/MessageBubble.qml
        qml/components/ModalOverlay.qml
        qml/components/NoteEditor.qml
        qml/components/MonoText.qml
        qml/components/ProgressRing.qml
        qml/components/PulseDot.qml
        qml/components/ResourceLinkRow.qml
        qml/components/ScoreChart.qml
        qml/components/ScoreGauge.qml
        qml/components/SegmentedControl.qml
        qml/components/SelectBox.qml
        qml/components/SelectCard.qml
        qml/components/Sidebar.qml
        qml/components/SidebarItem.qml
        qml/components/Skeleton.qml
        qml/components/SoftGlow.qml
        qml/components/Spinner.qml
        qml/components/SplashOverlay.qml
        qml/components/TactileButton.qml
        qml/components/ThemedScrollBar.qml
        qml/components/Toast.qml
        qml/components/ToggleSwitch.qml
        qml/components/UserAvatar.qml

        # Screens
        qml/views/LoginView.qml
        qml/views/DashboardView.qml
        qml/views/SetupView.qml
        qml/views/PreparationView.qml
        qml/views/TrainingView.qml
        qml/views/StudyPlanView.qml
        qml/views/DailyQuestionView.qml
        qml/views/AchievementsView.qml
        qml/views/AnalyticsView.qml
        qml/views/LibraryView.qml
        qml/views/ChatRoomView.qml
        qml/views/ReportView.qml
        qml/views/AdminView.qml
        qml/views/AccountView.qml
    RESOURCES
        resources/fonts/Geist-Variable.ttf
        resources/fonts/GeistMono-Variable.ttf
        resources/app/app-icon.svg
        resources/app/app-icon.png
        ${DESKTOP_ICON_FILES}
)

# ==========================================
# Testing (GoogleTest)
# ==========================================
find_package(GTest QUIET)
if(GTest_FOUND)
    enable_testing()

    add_executable(DevDialogueTests
        tests/main.cpp
        tests/helpers/MockHttpServer.hpp
        tests/unit/TestApiContracts.cpp
        tests/unit/TestSecureStorage.cpp
        tests/unit/TestApiClient.cpp
        tests/unit/TestAuthService.cpp
        tests/unit/TestFormValidator.cpp
        tests/unit/TestListModels.cpp
        tests/unit/TestViewModels.cpp
        tests/unit/TestPreparation.cpp
        tests/unit/TestLearningState.cpp
        tests/unit/TestAnalytics.cpp
        tests/unit/TestLibrary.cpp
        tests/unit/TestNotes.cpp
        tests/unit/TestLocalStore.cpp
        tests/unit/TestDailyQuestion.cpp
        tests/unit/TestTrainingAndStudyPlan.cpp

        # Headers for AUTOMOC
        include/core/AppConfig.hpp
        include/core/Constants.hpp
        include/models/ApiContracts.hpp
        include/models/PreparationModels.hpp
        include/models/StudyPlanModels.hpp
        include/models/TrainingModels.hpp
        include/network/ApiClient.hpp
        include/network/NetworkEndpoints.hpp
        include/services/ISecureStorage.hpp
        include/services/InMemorySecureStorage.hpp
        include/services/QtKeychainSecureStorage.hpp
        include/services/AuthService.hpp
        include/services/InterviewService.hpp
        include/services/LeaderboardService.hpp
        include/services/AdminService.hpp
        include/services/IPreparationService.hpp
        include/services/DemoPreparationService.hpp
        include/services/LocalStore.hpp
        include/services/IQuestionTrainingService.hpp
        include/services/TrainingQuestionBank.hpp
        include/services/LocalQuestionTrainingService.hpp
        include/services/StudyPlanService.hpp
        include/services/AchievementService.hpp
        include/services/InterviewInsights.hpp
        include/viewmodels/NavigationViewModel.hpp
        ${DESKTOP_UI_VIEWMODEL_HEADERS}

        # Sources required for tests
        src/core/AppConfig.cpp
        src/network/ApiClient.cpp
        src/services/InMemorySecureStorage.cpp
        src/services/QtKeychainSecureStorage.cpp
        src/services/AuthService.cpp
        src/services/InterviewService.cpp
        src/services/LeaderboardService.cpp
        src/services/AdminService.cpp
        src/services/DemoPreparationService.cpp
        src/services/LocalStore.cpp
        src/services/TrainingQuestionBank.cpp
        src/services/LocalQuestionTrainingService.cpp
        src/services/StudyPlanService.cpp
        src/services/AchievementService.cpp
        src/services/InterviewInsights.cpp
        src/viewmodels/NavigationViewModel.cpp
        ${DESKTOP_UI_VIEWMODEL_SOURCES}
    )

    target_include_directories(DevDialogueTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}
    )

    target_link_libraries(DevDialogueTests PRIVATE
        GTest::gtest
        Qt6::Core
        Qt6::Gui
        Qt6::Network
        nlohmann_json::nlohmann_json
    )

    target_compile_definitions(DevDialogueTests PRIVATE
        DEVDIALOGUE_GIT_COMMIT="${DEVDIALOGUE_GIT_COMMIT}"
        DEVDIALOGUE_APP_VERSION="${DEVDIALOGUE_APP_VERSION}"
        DEVDIALOGUE_ONLINE_MODE=0
        DEV_DIALOGUE_ONLINE_MODE=0
    )

    if(TARGET qt6keychain)
        target_link_libraries(DevDialogueTests PRIVATE qt6keychain)
        target_compile_definitions(DevDialogueTests PRIVATE HAS_QTKEYCHAIN=1)
    elseif(TARGET Qt6Keychain::Qt6Keychain)
        target_link_libraries(DevDialogueTests PRIVATE Qt6Keychain::Qt6Keychain)
        target_compile_definitions(DevDialogueTests PRIVATE HAS_QTKEYCHAIN=1)
    endif()

    if(WIN32)
        target_link_libraries(DevDialogueTests PRIVATE Crypt32 Advapi32)
    endif()

    include(GoogleTest)
    gtest_discover_tests(DevDialogueTests
        DISCOVERY_MODE PRE_TEST
        PROPERTIES ENVIRONMENT "PATH=${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/bin;$ENV{PATH}"
    )
endif()

find_program(WINDEPLOYQT_EXECUTABLE windeployqt
    HINTS "${Qt6_DIR}/../../../tools/Qt6/bin" "${Qt6_DIR}/../../../bin"
)

if(WIN32 AND WINDEPLOYQT_EXECUTABLE AND CMAKE_BUILD_TYPE STREQUAL "Release")
    # The MSYS2 Qt build keeps qmlimportscanner in share/qt6/bin, and
    # windeployqt aborts (exit 1) when it cannot start it - which fails the
    # build right after linking. Put the Qt bin and tools dirs on PATH.
    get_filename_component(QT_BIN_DIR "${Qt6_DIR}/../../../bin" ABSOLUTE)
    get_filename_component(QT_TOOLS_DIR "${Qt6_DIR}/../../../share/qt6/bin" ABSOLUTE)
    add_custom_command(TARGET DevDialogue POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E env
            "PATH=${QT_BIN_DIR};${QT_TOOLS_DIR};$ENV{PATH}"
            "${WINDEPLOYQT_EXECUTABLE}"
            --qmldir ${CMAKE_CURRENT_SOURCE_DIR}/qml
            --no-translations
            $<TARGET_FILE:DevDialogue>
        COMMENT "Deploying Qt runtime libraries with windeployqt..."
    )
endif()
