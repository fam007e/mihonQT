cmake_minimum_required(VERSION 3.16)

# Check if version is provided from command line (for releases)
if(NOT DEFINED PROJECT_VERSION)
    set(PROJECT_VERSION "0.6.0")
endif()

project(MihonQT VERSION ${PROJECT_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- Options ---
option(BUILD_TESTS "Build unit tests" ON)
option(ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(BUILD_FUZZERS "Build libFuzzer fuzzing targets" OFF)

if(ENABLE_SANITIZERS)
    message(STATUS "Sanitizers enabled: AddressSanitizer and UndefinedBehaviorSanitizer")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# --- Qt Setup ---
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 COMPONENTS Core Gui Widgets Sql Concurrent Quick Qml Core5Compat WebEngineWidgets WebEngineCore REQUIRED) # Add Core5Compat and WebEngine
# The tools behind translations/: lupdate collects the tr() strings into a .ts,
# lrelease compiles it into the .qm that the app embeds.
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)

# --- Gumbo HTML5 Parser & WebP ---
find_package(PkgConfig REQUIRED)
# IMPORTED_TARGET carries include dirs AND the library search path, which
# bare ${GUMBO_LIBRARIES} lacks (breaks linking against Homebrew on macOS).
pkg_check_modules(GUMBO IMPORTED_TARGET REQUIRED gumbo)
pkg_check_modules(WEBP IMPORTED_TARGET REQUIRED libwebp)

# --- QuaZip ---
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static QuaZip" FORCE)
set(QUAZIP_INSTALL OFF CACHE BOOL "Disable QuaZip install" FORCE)
set(QUAZIP_QT_MAJOR_VERSION 6 CACHE STRING "Qt version to use (6 or 5)" FORCE)
set(QUAZIP_ENABLE_QTEXTCODEC OFF CACHE BOOL "Enable use of QTextCodec" FORCE) # Disable QTextCodec
add_subdirectory(libs/quazip)

# --- Secrets Configuration ---
if(NOT DEFINED ANILIST_CLIENT_ID)
    set(ANILIST_CLIENT_ID "$ENV{ANILIST_CLIENT_ID}")
endif()
if(NOT DEFINED MAL_CLIENT_ID)
    set(MAL_CLIENT_ID "$ENV{MAL_CLIENT_ID}")
endif()
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/config/AppSecrets.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/AppSecrets.h"
    @ONLY
)

# --- Project Files ---
add_executable(MihonQT
    src/main.cpp
    src/MainWindow.cpp
    src/database/DatabaseManager.cpp
    src/model/Manga.cpp
    src/model/Chapter.cpp
    src/source/model/SChapter.cpp
    src/database/MangaRepository.cpp
    src/database/ChapterRepository.cpp
    src/config/PreferenceManager.cpp
    src/source/LocalSource.cpp
    src/source/SourceBase.cpp
    src/source/SourceManager.cpp
    src/source/JavascriptSource.cpp # Add JavascriptSource.cpp
    src/source/HtmlParser.cpp # Add HtmlParser.cpp
    src/util/ImageUtil.cpp # WebP and Image utility
    src/util/ImageTransform.cpp # source-declared page decoding (#xor= / #unscramble=)
    src/util/CoverCache.cpp # Cover memory+disk cache
    src/network/NetworkAccessManager.cpp # Add NetworkAccessManager.cpp
    src/ui/reader/ReaderWidget.cpp
    src/ui/reader/ReaderSettingsOverlay.cpp
    src/ui/reader/ReaderBarsOverlay.cpp
    src/ui/SourceListView.cpp
    src/ui/MangaListView.cpp
    src/ui/MangaDetailsView.cpp
    src/ui/ThemeManager.cpp
    src/ui/SettingsView.cpp
    src/ui/CategoryEditDialog.cpp
    src/ui/WhatsNewDialog.cpp
    src/ui/OnboardingDialog.cpp
    src/ui/SidebarWidget.cpp
    src/ui/FlowLayout.cpp
    src/ui/MoreView.cpp
    src/ui/WebViewDialog.cpp
    src/ui/UpdatesView.cpp
    src/ui/HistoryView.cpp
    src/ui/LibraryView.cpp
    src/ui/SourceBrowseView.cpp
    src/ui/MangaCoverCard.cpp
    src/ui/DownloadView.cpp
    src/download/DownloadManager.cpp
    src/tracking/TrackingService.cpp
    src/tracking/AniListTracker.cpp
    src/tracking/MyAnimeListTracker.cpp
    src/tracking/MangaUpdatesTracker.cpp
    src/tracking/TrackerManager.cpp
    src/ui/TrackingWidget.cpp
    src/backup/BackupManager.cpp
    src/backup/AndroidBackup.cpp
    src/util/UpdateChecker.cpp
    src/util/UpdateInstall.cpp # how this copy of the app is installed, and how it takes an update
    src/util/UpdateService.cpp # finds the newer release and downloads it, verified
    src/util/Localization.cpp # which language the app speaks
    src/ui/UpdateDialog.cpp # says what the updater is doing, and asks before the app quits
    src/model/Category.cpp
    src/database/CategoryRepository.cpp
    src/database/HistoryRepository.cpp
    src/source/ExtensionManager.cpp
    src/source/ExtensionRepoManager.cpp
    src/source/ExtensionIndex.cpp
    src/ui/ExtensionsView.cpp
    src/ui/ExtensionManagerView.cpp
    src/ui/StatisticsView.cpp
    resources.qrc
)

# --- Windows application icon ---
# Embedding the icon via a .rc gives MihonQT.exe (and every shortcut,
# taskbar entry and the Add/Remove Programs entry) the real logo instead
# of the generic Windows application icon. Windows-only: .rc sources are
# meaningless to the resource compiler on other platforms.
if(WIN32)
    enable_language(RC)
    target_sources(MihonQT PRIVATE packaging/windows/mihonqt.rc)
endif()

# --- Link Libraries ---
target_link_libraries(MihonQT PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Concurrent Qt6::Quick Qt6::Qml Qt6::WebEngineWidgets Qt6::WebEngineCore QuaZip::QuaZip PkgConfig::GUMBO PkgConfig::WEBP) # Link QuaZip, WebEngine, Gumbo and WebP

# --- Deployment ---
if(APPLE)
    set_target_properties(MihonQT PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "MihonQT"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.mihonqt.app"
        # What Finder's "Get Info" shows. Without these the bundle declares
        # no version at all.
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    )
endif()

if(WIN32)
    include(cmake/WinDeploy.cmake)
    deploy_windows_dependencies(MihonQT USES_QT)
endif()

# --- Include Directories ---
target_include_directories(MihonQT PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/generated
    ${GUMBO_INCLUDE_DIRS}
    ${WEBP_INCLUDE_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/database
    ${CMAKE_CURRENT_SOURCE_DIR}/src/model
    ${CMAKE_CURRENT_SOURCE_DIR}/src/config
    ${CMAKE_CURRENT_SOURCE_DIR}/src/source
    ${CMAKE_CURRENT_SOURCE_DIR}/src/source/model
    ${CMAKE_CURRENT_SOURCE_DIR}/src/network # Add src/network include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/util # Add src/util include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/reader
    ${CMAKE_CURRENT_SOURCE_DIR}/src/download
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tracking
    ${CMAKE_CURRENT_SOURCE_DIR}/src/backup
)

# --- Translations ---
# Every catalog under translations/ is compiled into a .qm and embedded under
# :/i18n/, where Localization looks for it at run time.
#
#   mihonqt_<language>.ts  the app's own strings. lupdate fills these from the
#                          tr() calls; build the target MihonQT_lupdate to
#                          collect the strings of new or changed calls.
#   qtbase_<language>.ts   Qt's standard strings, in the languages Qt itself
#                          ships no catalog for. These are written by hand:
#                          lupdate never touches them.
file(GLOB appTranslationSources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/translations/mihonqt_*.ts")
file(GLOB qtTranslationSources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/translations/qtbase_*.ts")
# lupdate reads the sources listed for MihonQT, and none of them is a header:
# nothing is compiled from one. A message may still live in a header — UiUtils.h
# writes the ages of History and Updates — so every header is handed to lupdate
# too. A string it never hears of stays English, and nothing would say so.
file(GLOB_RECURSE appHeaders CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
qt_add_lrelease(
    TS_FILES ${appTranslationSources} ${qtTranslationSources}
    QM_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/translations"
    QM_FILES_OUTPUT_VARIABLE translationCatalogs
)
qt_add_lupdate(
    SOURCE_TARGETS MihonQT
    SOURCES ${appHeaders}
    TS_FILES ${appTranslationSources}
    OPTIONS -no-obsolete -locations none -source-language en
)
set_source_files_properties(${translationCatalogs} PROPERTIES GENERATED TRUE)
qt_add_resources(MihonQT "translationCatalogs"
    PREFIX "/i18n"
    BASE "${CMAKE_CURRENT_BINARY_DIR}/translations"
    FILES ${translationCatalogs}
)
# The catalogs are compiled before anything of the app is.
add_dependencies(MihonQT ${PROJECT_NAME}_lrelease)

set(MIHONQT_TRANSLATION_DIR "${CMAKE_CURRENT_BINARY_DIR}/translations")

# --- Unit Tests ---
if(BUILD_TESTS)
    enable_testing()
    find_package(Qt6 COMPONENTS Test REQUIRED)

    function(add_mihon_test test_name test_source)
        add_executable(${test_name} ${test_source} ${ARGN})
        target_include_directories(${test_name} PRIVATE
            ${GUMBO_INCLUDE_DIRS}
            ${WEBP_INCLUDE_DIRS}
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/src/database
            ${CMAKE_CURRENT_SOURCE_DIR}/src/model
            ${CMAKE_CURRENT_SOURCE_DIR}/src/config
            ${CMAKE_CURRENT_SOURCE_DIR}/src/source
            ${CMAKE_CURRENT_SOURCE_DIR}/src/source/model
            ${CMAKE_CURRENT_SOURCE_DIR}/src/network
            ${CMAKE_CURRENT_SOURCE_DIR}/src/util
            ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
            ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/reader
            ${CMAKE_CURRENT_SOURCE_DIR}/src/download
            ${CMAKE_CURRENT_SOURCE_DIR}/src/tracking
            ${CMAKE_CURRENT_SOURCE_DIR}/src/backup
        )
        target_link_libraries(${test_name} PRIVATE
            Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Test Qt6::Network Qt6::Qml Qt6::Concurrent
            Qt6::WebEngineWidgets
            QuaZip::QuaZip
            PkgConfig::GUMBO PkgConfig::WEBP
        )
        add_test(NAME ${test_name} COMMAND ${test_name})
    endfunction()

    add_mihon_test(test_html_parser tests/test_html_parser.cpp src/source/HtmlParser.cpp)
    add_mihon_test(test_chapter_sort tests/test_chapter_sort.cpp src/model/Chapter.cpp src/model/Manga.cpp)
    add_mihon_test(test_image_util tests/test_image_util.cpp src/util/ImageUtil.cpp)
    add_mihon_test(test_image_transform tests/test_image_transform.cpp
        src/util/ImageTransform.cpp
        src/util/ImageUtil.cpp
    )
    add_mihon_test(test_database tests/test_database.cpp
        src/database/DatabaseManager.cpp
        src/database/MangaRepository.cpp
        src/database/ChapterRepository.cpp
        src/database/CategoryRepository.cpp
        src/database/HistoryRepository.cpp
        src/model/Manga.cpp
        src/model/Chapter.cpp
        src/model/Category.cpp
        src/source/model/SChapter.cpp
        resources.qrc
    )
    add_mihon_test(test_android_backup tests/test_android_backup.cpp src/backup/AndroidBackup.cpp)
    add_mihon_test(test_context_menu_safety tests/test_context_menu_safety.cpp)
    add_mihon_test(test_update_checker tests/test_update_checker.cpp src/util/UpdateChecker.cpp)
    add_mihon_test(test_update_install tests/test_update_install.cpp src/util/UpdateInstall.cpp)
    add_mihon_test(test_update_service tests/test_update_service.cpp
        src/util/UpdateService.cpp
        src/util/UpdateInstall.cpp
        src/util/UpdateChecker.cpp
    )
    add_mihon_test(test_update_dialog tests/test_update_dialog.cpp
        src/ui/UpdateDialog.cpp
        src/ui/ThemeManager.cpp
        src/config/PreferenceManager.cpp
        src/util/UpdateService.cpp
        src/util/UpdateInstall.cpp
        src/util/UpdateChecker.cpp
    )
    # Reads the compiled catalogs straight from the build folder.
    add_mihon_test(test_i18n tests/test_i18n.cpp src/util/Localization.cpp)
    target_compile_definitions(test_i18n PRIVATE
        MIHONQT_TRANSLATION_DIR="${MIHONQT_TRANSLATION_DIR}"
        MIHONQT_TRANSLATION_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/translations"
    )
    add_dependencies(test_i18n ${PROJECT_NAME}_lrelease)
    add_mihon_test(test_brightness_overlay tests/test_brightness_overlay.cpp)
    add_mihon_test(test_native_popup_style tests/test_native_popup_style.cpp src/ui/ThemeManager.cpp src/config/PreferenceManager.cpp)
    add_mihon_test(test_source_filters tests/test_source_filters.cpp
        src/source/SourceBase.cpp # compiles moc_SourceBase for the Q_OBJECT base
        src/source/JavascriptSource.cpp
        src/source/ExtensionManager.cpp
        src/network/NetworkAccessManager.cpp
        src/ui/WebViewDialog.cpp
        src/source/HtmlParser.cpp
        src/config/PreferenceManager.cpp
        src/model/Manga.cpp
        src/source/model/SChapter.cpp
    )
    add_mihon_test(test_page_contract tests/test_page_contract.cpp
        src/source/SourceBase.cpp
        src/source/JavascriptSource.cpp
        src/source/ExtensionManager.cpp
        src/network/NetworkAccessManager.cpp
        src/ui/WebViewDialog.cpp
        src/source/HtmlParser.cpp
        src/config/PreferenceManager.cpp
        src/model/Manga.cpp
        src/model/Chapter.cpp
        src/source/model/SChapter.cpp
        src/util/ImageTransform.cpp
        src/util/ImageUtil.cpp
    )
    add_mihon_test(test_spread_logic tests/test_spread_logic.cpp)
    add_mihon_test(test_theme_style tests/test_theme_style.cpp
        src/ui/ThemeManager.cpp
        src/config/PreferenceManager.cpp
    )
    add_mihon_test(test_more_view_focus tests/test_more_view_focus.cpp
        src/ui/MoreView.cpp
        src/ui/ThemeManager.cpp
        src/config/PreferenceManager.cpp
    )
    add_mihon_test(test_extension_list tests/test_extension_list.cpp
        src/source/ExtensionIndex.cpp
        src/ui/ExtensionManagerView.cpp
        src/util/Localization.cpp
        src/source/ExtensionRepoManager.cpp
        src/source/ExtensionManager.cpp
        src/network/NetworkAccessManager.cpp
        src/ui/WebViewDialog.cpp
        src/source/HtmlParser.cpp
        src/ui/ThemeManager.cpp
        src/config/PreferenceManager.cpp
    )
    add_mihon_test(test_statistics_view tests/test_statistics_view.cpp
        src/ui/StatisticsView.cpp
        src/util/Localization.cpp
        src/ui/ThemeManager.cpp
        src/config/PreferenceManager.cpp
        src/database/DatabaseManager.cpp
        src/database/MangaRepository.cpp
        src/database/ChapterRepository.cpp
        src/database/CategoryRepository.cpp
        src/database/HistoryRepository.cpp
        src/model/Manga.cpp
        src/model/Chapter.cpp
        src/model/Category.cpp
        src/source/model/SChapter.cpp
        resources.qrc
    )
endif()

# --- Fuzzers (libFuzzer) ---
if(BUILD_FUZZERS)
    function(add_mihon_fuzzer fuzzer_name fuzzer_source)
        add_executable(${fuzzer_name} ${fuzzer_source} ${ARGN})
        target_compile_options(${fuzzer_name} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -g)
        target_link_options(${fuzzer_name} PRIVATE -fsanitize=fuzzer,address,undefined)
        target_include_directories(${fuzzer_name} PRIVATE
            ${GUMBO_INCLUDE_DIRS}
            ${WEBP_INCLUDE_DIRS}
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/src/database
            ${CMAKE_CURRENT_SOURCE_DIR}/src/model
            ${CMAKE_CURRENT_SOURCE_DIR}/src/config
            ${CMAKE_CURRENT_SOURCE_DIR}/src/source
            ${CMAKE_CURRENT_SOURCE_DIR}/src/source/model
            ${CMAKE_CURRENT_SOURCE_DIR}/src/network
            ${CMAKE_CURRENT_SOURCE_DIR}/src/util
        )
        target_link_libraries(${fuzzer_name} PRIVATE
            Qt6::Core Qt6::Gui
            PkgConfig::GUMBO PkgConfig::WEBP
        )
    endfunction()

    add_mihon_fuzzer(fuzz_html_parser fuzz/fuzz_html_parser.cpp src/source/HtmlParser.cpp)
    add_mihon_fuzzer(fuzz_image_util fuzz/fuzz_image_util.cpp src/util/ImageUtil.cpp)
    add_mihon_fuzzer(fuzz_chapter_sort fuzz/fuzz_chapter_sort.cpp src/model/Chapter.cpp src/model/Manga.cpp)
endif()

# --- Installation & CPack Packaging ---
include(GNUInstallDirs)
install(TARGETS MihonQT
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(UNIX AND NOT APPLE)
    install(FILES resources/mihonqt.desktop
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
    )
    install(FILES docs/logo.png
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/256x256/apps
        RENAME mihonqt.png
    )
endif()

set(CPACK_PACKAGE_NAME "mihonqt")
set(CPACK_PACKAGE_VENDOR "MihonQT Contributors")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Desktop manga reader built with C++ and Qt 6")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")

# Debian / Ubuntu package settings (.deb)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "MihonQT Contributors <faisalmoshiur+mihonqt@gmail.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "graphics")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME "MihonQT-linux-x86_64.deb")

# RPM / Fedora package settings (.rpm)
set(CPACK_RPM_PACKAGE_LICENSE "Apache-2.0")
set(CPACK_RPM_PACKAGE_GROUP "Amusements/Graphics")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_FILE_NAME "MihonQT-linux-x86_64.rpm")

include(CPack)
