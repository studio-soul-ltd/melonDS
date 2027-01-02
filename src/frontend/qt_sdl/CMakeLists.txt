include(CMakeDependentOption)

include(FixInterfaceIncludes)

set(SOURCES_QT_SDL
    main.cpp
    main_shaders.h
    Screen.cpp
    AppShell.cpp
    StatTraining.cpp
    TeamPreview.cpp
    TeamPreviewLook.cpp
    LeaderStage.cpp
    PlacePicture.cpp
    PlaceWorld.cpp
    PickLesson.cpp
    AffixLines.cpp
    AffixRead.cpp
    AffixScreens.cpp
    SummaryView.cpp
    SummaryLook.cpp
    MonPhone.cpp
    MonShapes.cpp
    MovePlate.cpp
    MonTables.cpp
    AffixPlatesPaint.cpp
    SummaryExtras.cpp
    SummaryPaint.cpp
    SummaryTabsPaint.cpp
    CaughtScreen.cpp
    CaughtScreenPaint.cpp
    PokeSprite.cpp
    OutfitDraw.cpp
    OutfitPolygons.cpp
    SpritePolygons.cpp
    SpriteShape.cpp
    SpriteTrail.cpp
    AffixLooks.cpp
    AffixGlow.cpp
    AuraSpace.cpp
    GlowPaint.cpp
    LegendAuras.cpp
    AffixStage.cpp
    AffixBanner.cpp
    BattleAffixes.cpp
    BattlePicture.cpp
    BattleLayers.cpp
    BattleSprites.cpp
    BattleOutfits.cpp
    Wardrobe.cpp
    DressingRoom.cpp
    PropNames.cpp
    DressingInterface.cpp
    DressedFigure.cpp
    RoomPicture.cpp
    SpriteCredits.cpp
    NewGameSetup.cpp
    CharacterPicker.cpp
    AppSignal.cpp
    PocketKeeper.cpp
    PocketWarnings.cpp
    PocketCard.cpp
    RunCard.cpp
    RunCardLook.cpp
    RunLook.cpp
    CameraBar.cpp
    CameraBarLook.cpp
    FpsCounter.cpp
    FollowerCard.cpp
    MegaCutIn.cpp
    MegaCutInPaint.cpp
    MegaTrainers.cpp
    KeyStoneBurst.cpp
    FollowerCoop.cpp
    OutfitCoop.cpp
    RunLink.cpp
    RiftLink.cpp
    FollowerLink.cpp
    BoardsFeed.cpp
    LiveBoards.cpp
    Gifts.cpp
    GiftMailbox.cpp
    ServiceAddress.cpp
    TitleScreen.cpp
    LoadingScreen.cpp
    VsPrompt.cpp
    VsPromptLook.cpp
    SpeechLook.cpp
    FieldPopupsLook.cpp
    CoopWait.cpp
    LevelUpCard.cpp
    CardParts.cpp
    LevelUpLook.cpp
    MoveButton.cpp
    StoryPages.cpp
    RoundMenu.cpp
    RoundMenuPaint.cpp
    DirectMailbox.cpp
    BattleRead.cpp
    BattleLook.cpp
    BattlePanel.cpp
    BattlePanelBoxes.cpp
    BattlePanelBoxesLook.cpp
    BattlePanelCommandLook.cpp
    BattlePanelDirect.cpp
    BattlePanelInput.cpp
    BattlePanelNumbers.cpp
    BattlePanelSide.cpp
    BattlePanelLook.cpp
    BattlePanelLookPanels.cpp
    BattlePanelSideLook.cpp
    BattlePanelTextLook.cpp
    BattlePanelUpright.cpp
    BattlePanelWide.cpp
    BattleApp.cpp
    ShellScreens.cpp
    TouchFrame.cpp
    TestBattles.cpp
    ReportNote.cpp
    SettingsPage.cpp
    KeyBindings.cpp
    KeyboardInput.cpp
    KeyBindingsPage.cpp
    KeyBindingsPagePaint.cpp
    KeyBindingsPageLook.cpp
    KeyBindingsPageLookView.cpp
    PadPictures.cpp
    RomArt.cpp
    PixelCanvas.cpp
    UiText.cpp
    UiPainter.cpp
    UiPage.cpp
    UiScroll.cpp
    MovingParts.cpp
    UiPrompts.cpp
    UiKeySheet.cpp
    SlidingKeys.cpp
    UiKeys.cpp
    UiKeyCursor.cpp
    UiNamePage.cpp
    NamingScreen.cpp
    MenuXMenuLook.cpp
    DeviceFacts.cpp
    SaveAge.cpp
    TextAudit.cpp
    UiLook.cpp
    CoopPage.cpp
    CoopPagePaint.cpp
    CoopGearPage.cpp
    CoopGearLook.cpp
    MenuScreens.cpp
    MenuPictures.cpp
    PaintRecord.cpp
    MenuXMenu.cpp
    MenuDebugCorner.cpp
    BugCorner.cpp
    BugCornerLook.cpp
    BattleBugButton.cpp
    MenuBag.cpp
    GameBag.cpp
    MenuShop.cpp
    MenuRouteDex.cpp
    MenuOptions.cpp
    MenuTownMap.cpp
    MenuCredits.cpp
    MenuCreditsPaint.cpp
    MenuBeaten.cpp
    MenuTierDeck.cpp
    BiancaLesson.cpp
    UnovaMap.cpp
    MenuParty.cpp
    MenuDressing.cpp
    PartyTierView.cpp
    CandyPick.cpp
    ExpPick.cpp
    EvPage.cpp
    EvPagePaint.cpp
    EvPageLook.cpp
    CurrencyPage.cpp
    CurrencyPageLook.cpp
    CurrencyPick.cpp
    MoveOfferLink.cpp
    MoveOfferLook.cpp
    StarterLook.cpp
    MoveOfferPaint.cpp
    MoveOfferScreen.cpp
    Moves.cpp
    MovesHome.cpp
    PartyInPlay.cpp
    MovesPage.cpp
    MovesPagePaint.cpp
    MovesPageLook.cpp
    MovesLook.cpp
    MovesRom.cpp
    GameData.cpp
    MenuCard.cpp
    MenuSave.cpp
    MenuPokedex.cpp
    MenuAffixes.cpp
    MenuGadgets.cpp
    MenuCGear.cpp
    MenuPalPad.cpp
    MenuPalPadPaint.cpp
    MenuPalPadPage.cpp
    MenuPalPadLook.cpp
    MenuGadgetsLook.cpp
    MenuXtransceiver.cpp
    MenuXtransceiverPaint.cpp
    MenuXtransceiverPage.cpp
    MenuXtransceiverLook.cpp
    MenuMedals.cpp
    MenuMedalsPaint.cpp
    MenuMedalsPage.cpp
    MenuMedalsLook.cpp
    MenuPC.cpp
    MenuPCInput.cpp
    MenuPCPaint.cpp
    MenuPCPage.cpp
    MenuPCLook.cpp
    MenuPCAffixes.cpp
    MenuPCPort.cpp
    MenuPCDraw.cpp
    MenuPCResults.cpp
    MenuPCStore.cpp
    MenuPCSteps.cpp
    MenuPCWindows.cpp
    MenuPCWindowsPaint.cpp
    MenuPCWindowsLook.cpp
    MenuPCWindowStack.cpp
    MenuPCIsland.cpp
    MenuPCIslandDrop.cpp
    MenuPCIslandLand.cpp
    MenuPCIslandFit.cpp
    MenuPCIslandAway.cpp
    MenuPCIslandMember.cpp
    MenuPCIslandCrates.cpp
    MenuPCBagMoves.cpp
    MenuPCIslandFactory.cpp
    MenuPCIslandFactoryWords.cpp
    MenuIcons.cpp
    RouteDex.cpp
    RouteDexTier.cpp
    PlaceBanner.cpp
    PlaceBannerDungeon.cpp
    PlaceBannerLettering.cpp
    PlaceBannerLook.cpp
    PlaceBannerSeason.cpp
    PlaceLook.cpp
    TierDeckLook.cpp
    BeatenLook.cpp
    CaughtLook.cpp
    CaughtScreenLook.cpp
    OverlayClock.cpp
    TextUI.cpp
    TextUINaming.cpp
    TextUIMessages.cpp
    TextUILookView.cpp
    TextUIIntro.cpp
    TextUIStarter.cpp
    TextUIStarterLook.cpp
    TextUIStarterPresses.cpp
    IntroDream.cpp
    NameKeyboard.cpp
    PhoneNameCard.cpp
    FieldPopups.cpp
    FieldPopupsPaint.cpp
    FieldPopupsLookView.cpp
    IronMusic.cpp
    RecorderSound.cpp
    TimeStretch.cpp
    IronSaveMusic.cpp
    IronFx.cpp
    IronLeave.cpp
    FieldCutscene.cpp
    IronObjects.cpp
    IronWorld.cpp
    MegaWorld.cpp
    BattlePass.cpp
    BattlePlace.cpp
    EffectsStepDown.cpp
    WorldLooks.cpp
    RoomLights.cpp
    Surfaces.cpp
    CloudDays.cpp
    WatchedFiles.cpp
    IronStick.cpp
    IronCoop.cpp
    IronEngine.cpp
    IronDebug.cpp
    CrashGuard.cpp
    CrashNow.cpp
    ScrollTestPage.cpp
    CrashModules.cpp
    CrashSignals.cpp
    CrashWrite.cpp
    DeadRuns.cpp
    DeviceInfo.cpp
    DuoReport.cpp
    ReportFiles.cpp
    ReportKind.cpp
    ReportPrivacy.cpp
    ReportSender.cpp
    ReportPage.cpp
    ReportPagePaint.cpp
    ReportPageLook.cpp
    ReportPagePort.cpp
    ReportBox.cpp
    RunLock.cpp
    Watchdog.cpp
    IronControl.cpp
    IronPatch.cpp
    SaveSelect.cpp
    FirstStart.cpp
    KyuremView.cpp
    OpeningView.cpp
    Outlook.cpp
    Drift.cpp
    IslandView.cpp
    CartLease.cpp
    OffscreenGl.cpp
    LaterPicture.cpp
    OffscreenView.cpp
    OpeningScreen.cpp
    OpeningScreenPaint.cpp
    sseq/Channel.cpp
    sseq/FATSection.cpp
    sseq/INFOEntry.cpp
    sseq/INFOSection.cpp
    sseq/NDSStdHeader.cpp
    sseq/Player.cpp
    sseq/SBNK.cpp
    sseq/SDAT.cpp
    sseq/SSEQ.cpp
    sseq/SWAR.cpp
    sseq/SWAV.cpp
    sseq/SYMBSection.cpp
    sseq/Track.cpp
    TouchControls.cpp
    TouchControlsPaint.cpp
    Window.cpp
    EmuInstance.cpp
    EmuInstanceAudio.cpp
    EmuInstanceInput.cpp
    EmuThread.cpp
    CheatImportDialog.cpp
    CheatsDialog.cpp
    Config.cpp
    SettingsFile.cpp
    DateTimeDialog.cpp
    EmuSettingsDialog.cpp
    PowerManagement/PowerManagementDialog.cpp
    PowerManagement/resources/battery.qrc
    InputConfig/InputConfigDialog.cpp
    InputConfig/MapButton.h
    InputConfig/resources/ds.qrc
    VideoSettingsDialog.cpp
    CameraSettingsDialog.cpp
    AudioSettingsDialog.cpp
    FirmwareSettingsDialog.cpp
    PathSettingsDialog.cpp
    MPSettingsDialog.cpp
    WifiSettingsDialog.cpp
    InterfaceSettingsDialog.cpp
    ROMInfoDialog.cpp
    RAMInfoDialog.cpp
    TitleManagerDialog.cpp
    OSD_shaders.h
    font.h
    Platform.cpp
    Platform_AAC.cpp
    QPathInput.h
    SaveManager.cpp
    SaveFile.cpp
    SaveNews.cpp
    SaveQuestion.cpp
    CameraManager.cpp
    AboutDialog.cpp
    AboutDialog.h
    AboutDialog.ui

    ArchiveUtil.h
    ArchiveUtil.cpp

    ../ScreenLayout.cpp
    ../mic_blow.h

    ../glad/glad.c
    ../duckstation/gl/context.cpp

    ${CMAKE_SOURCE_DIR}/res/melon.qrc

    CLI.h
    CLI.cpp

    LANDialog.cpp
    NetplayDialog.cpp
    # Duotone: the player's account (Duotone docs/ACCOUNT_CLIENT.md; the key store is each system's own, below)
    Account.cpp
    AccountAddress.cpp
    AccountCardLook.cpp
    AccountCards.cpp
    AccountErrands.cpp
    AccountFlow.cpp
    AccountMail.cpp
    AccountMarks.cpp
    AccountPage.cpp
    AccountPageLook.cpp
    AccountPieces.cpp
    AccountPng.cpp
    AccountService.cpp
    AccountSign.cpp
    AccountTeam.cpp
    AccountTeamPictures.cpp
    AccountTeamWatch.cpp
    GiftAccount.cpp
    AccountVault.cpp
    AccountKeysFile.cpp
    MenuCreditsLook.cpp
    MenuCreditsPage.cpp
    DebugCardLook.cpp
    RoundMenuLook.cpp
    MenuBagPaint.cpp
    MenuShopPaint.cpp
    MenuOptionsPaint.cpp
    MenuTownMapPaint.cpp
    MenuRouteDexPaint.cpp
    MenuPartyPaint.cpp
    MenuPokedexPaint.cpp
    MenuPokedexView.cpp
    MenuPokedexKeys.cpp
    MenuPokedexLook.cpp
    MenuPokedexPagesLook.cpp
    MenuPokedexSearchLook.cpp
    MenuPokedexShapes.cpp
    MenuPokedexData.cpp
    MenuCardPaint.cpp
    MenuBagView.cpp
    MenuShopView.cpp
    MenuBagLook.cpp
    MenuBagShapes.cpp
    MenuFilterLook.cpp
    MenuFilters.cpp
    MenuShopLook.cpp
    MenuPartyLook.cpp
    MenuOptionsLook.cpp
    MenuTownMapLook.cpp
    MenuSaveLook.cpp
    MenuCardLook.cpp
    MenuCardView.cpp
    MenuRouteDexView.cpp
    MenuRouteDexLook.cpp
    UnovaMapLook.cpp
    MenuBagArt.cpp

    NewGameSetupPaint.cpp
    CharacterPickerPaint.cpp
    SaveSelectPaint.cpp
    FirstStartPaint.cpp
    LoadingScreenPaint.cpp
    PlayerArt.cpp
    NewGameSetupView.cpp
    BeforeGameLook.cpp
    NewGameSetupLook.cpp
    CharacterPickerLook.cpp
    SaveSelectView.cpp
    SaveSelectDelete.cpp
    SaveDeleteWord.cpp
    SaveSelectLook.cpp
    LoadingLook.cpp
    TitleLook.cpp
    KyuremStage.cpp
    SaveSelectScript.cpp
    PageScript.cpp
    FirstStartLook.cpp
    FirstStartScript.cpp
    OpeningLook.cpp
    TouchControlsLook.cpp
    TesterData.cpp
)

# Duotone player build (make release, docs/RELEASE.md): -DIRON_RELEASE=ON leaves the developer
# tools out at compile time (the control port here; the rest is #ifdef IRON_RELEASE in the code)
option(IRON_RELEASE "Duotone player build: no control port, test tools, save states or cheats" OFF)
if (IRON_RELEASE)
    # (and the crash reports' crash_now switch: a player's app has no way to crash itself)
    list(REMOVE_ITEM SOURCES_QT_SDL IronControl.cpp CrashNow.cpp ScrollTestPage.cpp)
endif()

# Duotone: the app's version (emulator/android/build.sh and the release scripts: DUOTONE_VERSION
# X.Y.Z, Android's code X*10000+Y*100+Z) and the fork's commit at configure time, both for crash
# reports' version.txt (CrashGuard, Duotone docs/CRASH_REPORTS.md); the commit is as of the last
# cmake run (a release build always configures fresh)
if(NOT DUOTONE_VERSION_NAME)
    set(DUOTONE_VERSION_NAME "0.1.0")
    set(DUOTONE_VERSION_CODE 100)
endif()
execute_process(COMMAND git rev-parse --short=12 HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE DUOTONE_FORK_REV OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT DUOTONE_FORK_REV)
    set(DUOTONE_FORK_REV "unknown")
endif()

if (ANDROID)
    set(ACCOUNT_KEYS AccountKeysAndroid.cpp)
elseif (WIN32)
    set(ACCOUNT_KEYS AccountKeysWin.cpp)
    set(ACCOUNT_KEYS_LIBS advapi32)
elseif (APPLE)
    set(ACCOUNT_KEYS AccountKeysMac.cpp)
    set(ACCOUNT_KEYS_LIBS "-framework Security" "-framework CoreFoundation")
else()
    set(ACCOUNT_KEYS AccountKeysLinux.cpp)
endif()
list(APPEND SOURCES_QT_SDL ${ACCOUNT_KEYS})

option(USE_QT6 "Use Qt 6 instead of Qt 5" ON)

if (USE_QT6)
    find_package(Qt6 COMPONENTS Core Gui Widgets Network Multimedia OpenGL OpenGLWidgets Svg REQUIRED)
    set(QT_LINK_LIBS Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Multimedia Qt6::OpenGL Qt6::OpenGLWidgets)
else()
    find_package(Qt5 COMPONENTS Core Gui Widgets Network Multimedia Svg REQUIRED)
    set(QT_LINK_LIBS Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Network Qt5::Multimedia)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Threads REQUIRED)
if (NOT ANDROID)
    find_package(PkgConfig REQUIRED)
endif()

if (BUILD_STATIC)
    list(APPEND PKG_CONFIG_EXECUTABLE "--static")
endif()

if (ANDROID)
    # Duotone Android build (emulator/android in the Duotone repo): SDL2 is replaced by
    # a small shim (android/SDL2/SDL.h: threads, Qt Multimedia sound, no joysticks), no AAC
    # (DSi only); zstd and libarchive (no compression libraries but zlib) are built for
    # Android into ANDROID_DEPS (emulator/android/build_deps.sh).
    set(ANDROID_DEPS "" CACHE PATH "Prefix with lib/libzstd.a, lib/libarchive.a and their headers")
    add_library(AndroidArchive STATIC IMPORTED)
    set_target_properties(AndroidArchive PROPERTIES
        IMPORTED_LOCATION "${ANDROID_DEPS}/lib/libarchive.a"
        INTERFACE_INCLUDE_DIRECTORIES "${ANDROID_DEPS}/include"
        INTERFACE_LINK_LIBRARIES z)
    add_compile_definitions(ARCHIVE_SUPPORT_ENABLED)
    add_library(AndroidZstd STATIC IMPORTED)
    set_target_properties(AndroidZstd PROPERTIES
        IMPORTED_LOCATION "${ANDROID_DEPS}/lib/libzstd.a"
        INTERFACE_INCLUDE_DIRECTORIES "${ANDROID_DEPS}/include")
    list(REMOVE_ITEM SOURCES_QT_SDL Platform_AAC.cpp)
    list(APPEND SOURCES_QT_SDL android/sdl_shim.cpp android/aac_stub.cpp AndroidGLView.cpp)
    # the OpenGL renderer runs on OpenGL ES 3 (its desktop-only calls under MELONDS_GLES)
    target_compile_definitions(core PUBLIC MELONDS_GLES)
    # the package id (emulator/android/build.sh: DUOTONE_ANDROID_PACKAGE): another one installs a test
    # app beside the player's, with its own data folder (the Java classes keep com.duotone.melonds)
    set(IRON_ANDROID_PACKAGE "com.duotone.melonds" CACHE STRING "the Android app's package id")
    qt_add_executable(melonDS ${SOURCES_QT_SDL})
    target_include_directories(melonDS PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/android")
    set_target_properties(melonDS PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android/package"
        QT_ANDROID_PACKAGE_NAME "${IRON_ANDROID_PACKAGE}"
        QT_ANDROID_VERSION_NAME "${DUOTONE_VERSION_NAME}"
        QT_ANDROID_VERSION_CODE ${DUOTONE_VERSION_CODE}
        QT_ANDROID_TARGET_SDK_VERSION 35
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_APP_NAME "Duotone")
else()
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(LibArchive REQUIRED IMPORTED_TARGET libarchive)
pkg_check_modules(Zstd REQUIRED IMPORTED_TARGET libzstd)
pkg_check_modules(Faad REQUIRED IMPORTED_TARGET faad2)

fix_interface_includes(PkgConfig::SDL2 PkgConfig::LibArchive)

add_compile_definitions(ARCHIVE_SUPPORT_ENABLED)

add_executable(melonDS ${SOURCES_QT_SDL})
endif()

add_subdirectory("../../net"
    ${CMAKE_BINARY_DIR}/net)

target_link_libraries(melonDS PRIVATE net-utils)

if (WIN32)
    target_link_libraries(melonDS PUBLIC opengl32)

    target_sources(melonDS PRIVATE
        ../duckstation/gl/context_wgl.cpp

        ../glad/glad_wgl.c
    )

    if (MINGW AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set_property(TARGET melonDS PROPERTY AUTORCC_OPTIONS "--no-zstd")
    endif()

    if (BUILD_STATIC)
        find_package(SDL2 CONFIG COMPONENTS SDL2main)
        if (TARGET SDL2::SDL2main)
            target_link_libraries(melonDS PRIVATE SDL2::SDL2main)
        endif()
    endif()
elseif (ANDROID)
    target_link_libraries(melonDS PRIVATE log EGL GLESv3)
    add_compile_definitions(QAPPLICATION_CLASS=QApplication)
elseif (APPLE)
    if (NOT USE_QT6)
        find_library(COCOA_LIB Cocoa)
        target_link_libraries(melonDS PRIVATE ${COCOA_LIB})
    endif()
    find_library(OPENGL_LIB OpenGL)
    target_link_libraries(melonDS PRIVATE ${OPENGL_LIB})
    target_sources(melonDS PRIVATE
        ../duckstation/gl/context_agl.mm
        AppNap.mm   # (crash reports' watchdog: no App Nap, Watchdog.cpp)
    )
    set_source_files_properties(
        ../duckstation/gl/context_agl.mm
        PROPERTIES COMPILE_OPTIONS "-Wno-deprecated-declarations"
    )
else()
    find_package(X11 REQUIRED)
    find_package(EGL REQUIRED)

    option(ENABLE_WAYLAND "Enable Wayland support" ON)

    if (ENABLE_WAYLAND)
        # we only need ECM for Wayland
        # so we only require it from here
        find_package(ECM REQUIRED NO_MODULE)
        list(APPEND CMAKE_MODULE_PATH "${ECM_MODULE_PATH}")

        find_package(Wayland REQUIRED Client)

        target_compile_definitions(melonDS PRIVATE WAYLAND_ENABLED)

        target_sources(melonDS PRIVATE
            ../duckstation/gl/context_egl_wayland.cpp
        )
    endif()

    target_sources(melonDS PRIVATE
        ../duckstation/gl/context_egl.cpp
        ../duckstation/gl/context_egl_x11.cpp
        ../duckstation/gl/context_glx.cpp
        ../duckstation/gl/x11_window.cpp

        ../glad/glad_egl.c
        ../glad/glad_glx.c
    )
    target_link_libraries(melonDS PRIVATE "${X11_LIBRARIES}" "${EGL_LIBRARIES}")
    target_include_directories(melonDS PRIVATE "${X11_INCLUDE_DIR}")
    add_compile_definitions(QAPPLICATION_CLASS=QApplication)
endif()


if (BUILD_STATIC)
    qt_import_plugins(melonDS INCLUDE Qt::QSvgPlugin)
    if (WIN32 AND USE_QT6)
        qt_import_plugins(melonDS INCLUDE Qt::QModernWindowsStylePlugin)
    endif()
    if (USE_VCPKG AND UNIX AND NOT APPLE)
        pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
        target_link_libraries(melonDS PRIVATE PkgConfig::ALSA)
    else()
        target_link_options(melonDS PRIVATE -static)
    endif()
endif()

target_include_directories(melonDS PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/..")

if (USE_QT6)
    target_include_directories(melonDS PUBLIC ${Qt6Gui_PRIVATE_INCLUDE_DIRS})
else()
    target_include_directories(melonDS PUBLIC ${Qt5Gui_PRIVATE_INCLUDE_DIRS})
endif()
target_link_libraries(melonDS PRIVATE core)
if (ANDROID)
    target_link_libraries(melonDS PRIVATE AndroidZstd AndroidArchive)
else()
    target_link_libraries(melonDS PRIVATE PkgConfig::SDL2 PkgConfig::LibArchive PkgConfig::Zstd PkgConfig::Faad)
endif()
target_link_libraries(melonDS PRIVATE ${QT_LINK_LIBS} ${CMAKE_DL_LIBS} ${ACCOUNT_KEYS_LIBS})

target_compile_definitions(melonDS PRIVATE DUOTONE_APP_VERSION="${DUOTONE_VERSION_NAME}" DUOTONE_FORK_REV="${DUOTONE_FORK_REV}")

if (ANDROID)
    # Duotone: OpenSSL in the APK (Qt Network's only TLS on Android: without it every https://
    # request fails, crash reports can't be sent). Built by Duotone's emulator/android/build.sh
    # (libcrypto_3.so / libssl_3.so, the names Qt loads), never kept in this repository.
    set(DUOTONE_ANDROID_OPENSSL "" CACHE PATH "Folder with OpenSSL's libcrypto_3.so and libssl_3.so for Android")
    if (DUOTONE_ANDROID_OPENSSL AND EXISTS "${DUOTONE_ANDROID_OPENSSL}/libssl_3.so" AND EXISTS "${DUOTONE_ANDROID_OPENSSL}/libcrypto_3.so")
        set_property(TARGET melonDS APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
            "${DUOTONE_ANDROID_OPENSSL}/libcrypto_3.so" "${DUOTONE_ANDROID_OPENSSL}/libssl_3.so")
    else()
        message(WARNING "Duotone: no OpenSSL for Android (DUOTONE_ANDROID_OPENSSL): the app can't use https")
    endif()
endif()

# Duotone crash reports' unit tests (tests/ReportTests.cpp): the pure parts (DeadRuns, ReportKind,
# RunLock, ReportFiles, ReportPrivacy) on folders the test makes. Not built by default:
#   cmake --build <build> --target duotone-report-tests && <build>/duotone-report-tests
# (Duotone: make emulator-report-test)
if (NOT ANDROID)
    add_executable(duotone-report-tests EXCLUDE_FROM_ALL
        tests/ReportTests.cpp CrashModules.cpp CrashSignals.cpp CrashWrite.cpp DeadRuns.cpp ReportFiles.cpp ReportKind.cpp ReportPrivacy.cpp RunLock.cpp)
    target_include_directories(duotone-report-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    list(GET QT_LINK_LIBS 0 QT_CORE_LIB)   # (QtCore only: ReportPrivacy's regular expressions)
    target_link_libraries(duotone-report-tests PRIVATE ${QT_CORE_LIB})
endif()

# Duotone: the account (tests/AccountTests.cpp), against the real service's code (Duotone's tools/sync/standin) and one that
# goes wrong on purpose. Not built by default (Duotone: make emulator-account-test)
if (NOT ANDROID)
    add_executable(duotone-account-tests EXCLUDE_FROM_ALL
        tests/AccountTests.cpp tests/AccountErrandsTests.cpp Account.cpp AccountAddress.cpp AccountErrands.cpp AccountMail.cpp AccountPieces.cpp AccountService.cpp
        AccountTeam.cpp AccountTeamPictures.cpp AccountVault.cpp ${ACCOUNT_KEYS})
    target_include_directories(duotone-account-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(duotone-account-tests PRIVATE DUOTONE_APP_VERSION="${DUOTONE_VERSION_NAME}")
    target_link_libraries(duotone-account-tests PRIVATE ${QT_LINK_LIBS} ${ACCOUNT_KEYS_LIBS})
endif()

# Duotone: a tester's build (TesterData.h): a player build with its own data folder
option(DUOTONE_TESTER "Duotone tester's build: its own data folder, the player's saves copied into it" OFF)
if (DUOTONE_TESTER)
    if (NOT IRON_RELEASE)
        message(FATAL_ERROR "DUOTONE_TESTER is a player build: it needs IRON_RELEASE=ON")
    endif()
    target_compile_definitions(melonDS PRIVATE DUOTONE_TESTER=1)
endif()

if (IRON_RELEASE)
    target_compile_definitions(melonDS PRIVATE IRON_RELEASE=1)
    message(STATUS "Duotone: player build (IRON_RELEASE)")
endif()

# Duotone co-op: the Rust client library (Duotone's coop/ folder, built by
# emulator/build_melonds.sh with cargo). Without it Coop.cpp builds as "no co-op".
set(IRON_COOP_DIR "" CACHE PATH "Duotone's coop/ folder (the Rust co-op client)")
# On Android it's the aarch64-linux-android build (emulator/android/build.sh).
if (ANDROID)
    set(IRON_COOP_LIB "${IRON_COOP_DIR}/target/aarch64-linux-android/release/libcoop_client.a")
elseif (WIN32)
    # Windows (MinGW-w64, emulator/build_melonds.sh): Rust's x86_64-pc-windows-gnu build, which
    # links with MinGW's gcc (the MSVC target's .lib wouldn't)
    set(IRON_COOP_LIB "${IRON_COOP_DIR}/target/x86_64-pc-windows-gnu/release/libcoop_client.a")
else()
    set(IRON_COOP_LIB "${IRON_COOP_DIR}/target/release/libcoop_client.a")
endif()
# (With the battle engine below, the co-op client comes inside the engine's library instead:
# only one Rust static library can be linked, each carries Rust's standard library.)
set(IRON_ENGINE_DIR "" CACHE PATH "Duotone's engine/ folder (the Rust battle engine)")
if (IRON_ENGINE_LIB)   # (given: the player build's own, built with --features release)
elseif (ANDROID)
    set(IRON_ENGINE_LIB "${IRON_ENGINE_DIR}/target/aarch64-linux-android/release/libduo_engine_c.a")
elseif (WIN32)
    # Windows (MinGW-w64, emulator/build_melonds.sh): Rust's x86_64-pc-windows-gnu build, which
    # links with MinGW's gcc (the MSVC target's .lib wouldn't)
    set(IRON_ENGINE_LIB "${IRON_ENGINE_DIR}/target/x86_64-pc-windows-gnu/release/libduo_engine_c.a")
else()
    set(IRON_ENGINE_LIB "${IRON_ENGINE_DIR}/target/release/libduo_engine_c.a")
endif()
set(IRON_ENGINE_FOUND OFF)
if (IRON_ENGINE_DIR AND EXISTS "${IRON_ENGINE_LIB}")
    set(IRON_ENGINE_FOUND ON)
endif()
if (IRON_COOP_DIR AND (EXISTS "${IRON_COOP_LIB}" OR IRON_ENGINE_FOUND))
    target_include_directories(melonDS PRIVATE "${IRON_COOP_DIR}/client/include")
    if (NOT IRON_ENGINE_FOUND)
        target_link_libraries(melonDS PRIVATE "${IRON_COOP_LIB}")
    endif()
    target_compile_definitions(melonDS PRIVATE IRON_COOP=1)
    message(STATUS "Duotone co-op: on")
endif()

# Duotone's engine library (Duotone's engine/ folder, built by emulator/build_melonds.sh with
# rustup's cargo): the battle engine and the game data reader (GameData.cpp: every screen's
# Pokemon and names). The app needs it: no build without it.
# (the library and IRON_ENGINE_FOUND are set above, with the co-op client)
if (NOT IRON_ENGINE_FOUND)
    message(FATAL_ERROR "Duotone: the engine library isn't at '${IRON_ENGINE_LIB}': build it (cargo build --release -p duo-engine-capi in Duotone's engine/) and give -DIRON_ENGINE_DIR=<Duotone>/engine")
endif()
target_include_directories(melonDS PRIVATE "${IRON_ENGINE_DIR}/capi/include")
# The library and, on Windows, what Rust's standard library calls in the system (rustc --print
# native-static-libs), after it on the link line (MinGW's ld only takes what's already asked for).
set(DUOTONE_ENGINE_LIBS "${IRON_ENGINE_LIB}")
if (WIN32)
    list(APPEND DUOTONE_ENGINE_LIBS ws2_32 userenv ntdll bcrypt advapi32 kernel32 dbghelp synchronization iphlpapi)
endif()
# The app takes them by name: the engine library must stand before the app's own ws2_32 (further down) and
# before what the other libraries bring with them. Through a target CMake puts it after those, and on Windows the
# exe then starts but crashes at its Rust code's first call into the sockets (a co-op game shared on the Wi-Fi;
# 2026-12-27). Likely two import libraries for one DLL; not proven.
target_link_libraries(melonDS PRIVATE ${DUOTONE_ENGINE_LIBS})
# Everything else that links the engine library (the look's unit tests) links this target. On Windows not for a
# program that names ws2_32 itself or uses the engine's sockets: it would meet the same crash
add_library(duotone-engine INTERFACE)
target_link_libraries(duotone-engine INTERFACE ${DUOTONE_ENGINE_LIBS})
if (NOT IRON_RELEASE)   # (a player build reads <data folder>/engine-data: no path of this Mac in it)
    target_compile_definitions(melonDS PRIVATE
        IRON_ENGINE_DATA_DEFAULT="${IRON_ENGINE_DIR}/../third_party/battler/battle-data/data")
endif()
message(STATUS "Duotone engine library: linking ${IRON_ENGINE_LIB}")

# Duotone's mailboxes: the readers made from each Mailbox description (Duotone's src/mailboxes/:
# <MAGIC>_reader.h, generated by its codebuild and committed there; nothing generated is kept in
# this fork). IronEngine.cpp and the others include them, so the folder is needed in every build:
# by default next to the engine's or the co-op client's folder (both are in the Duotone repo).
set(IRON_MAILBOX_DIR "" CACHE PATH "Duotone's src/mailboxes folder (the mailbox readers)")
if (NOT IRON_MAILBOX_DIR)
    if (IRON_ENGINE_DIR)
        set(IRON_MAILBOX_DIR "${IRON_ENGINE_DIR}/../src/mailboxes")
    elseif (IRON_COOP_DIR)
        set(IRON_MAILBOX_DIR "${IRON_COOP_DIR}/../src/mailboxes")
    endif()
endif()
if (NOT IRON_MAILBOX_DIR OR NOT EXISTS "${IRON_MAILBOX_DIR}/IRONENGN_reader.h")
    message(FATAL_ERROR "Duotone: the mailbox readers aren't at '${IRON_MAILBOX_DIR}': give -DIRON_MAILBOX_DIR=<Duotone>/src/mailboxes (or IRON_ENGINE_DIR / IRON_COOP_DIR)")
endif()
target_include_directories(melonDS PRIVATE "${IRON_MAILBOX_DIR}")
message(STATUS "Duotone mailboxes: ${IRON_MAILBOX_DIR}")

# The Crate Terminal's item moves' unit tests (tests/PcBagMovesTests.cpp: MenuPCBagMoves alone,
# against a store written in the test). Not built by default:
#   cmake --build <build> --target duotone-pcbag-tests && <build>/duotone-pcbag-tests
# (Duotone: make emulator-pcbag-test)
if (NOT ANDROID)
    add_executable(duotone-pcbag-tests EXCLUDE_FROM_ALL tests/PcBagMovesTests.cpp MenuPCBagMoves.cpp)
    target_include_directories(duotone-pcbag-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../.." "${IRON_MAILBOX_DIR}")
    list(GET QT_LINK_LIBS 0 QT_CORE_LIB)   # (QtCore only: QJsonObject, QString)
    target_link_libraries(duotone-pcbag-tests PRIVATE ${QT_CORE_LIB})
    # the cards' row pager's (tests/RowPagerTests.cpp: MenuPCIslandPager.h alone; Duotone: make
    # emulator-pager-test)
    add_executable(duotone-pager-tests EXCLUDE_FROM_ALL tests/RowPagerTests.cpp)
    target_include_directories(duotone-pager-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-pager-tests PRIVATE ${QT_CORE_LIB})
    # the run loot's waiting events and toast (tests/RunEventsTests.cpp: RunEvents.h and RunToast.h alone; Duotone: make
    # emulator-runevents-test)
    add_executable(duotone-runevents-tests EXCLUDE_FROM_ALL tests/RunEventsTests.cpp)
    target_include_directories(duotone-runevents-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    target_link_libraries(duotone-runevents-tests PRIVATE ${QT_CORE_LIB})
    # which of the game's text windows are open (tests/TextWindowTilesTests.cpp: TextWindowTiles.h alone;
    # Duotone: make emulator-textwindow-test)
    add_executable(duotone-textwindow-tests EXCLUDE_FROM_ALL tests/TextWindowTilesTests.cpp)
    target_include_directories(duotone-textwindow-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # the keys and controller buttons (tests/KeyBindingsTests.cpp: KeyBindings.cpp and KeyboardInput.cpp, QtGui;
    # Duotone: make emulator-keybindings-test)
    add_executable(duotone-keybindings-tests EXCLUDE_FROM_ALL tests/KeyBindingsTests.cpp KeyBindings.cpp KeyboardInput.cpp)
    target_include_directories(duotone-keybindings-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    list(GET QT_LINK_LIBS 1 QT_GUI_LIB)
    target_link_libraries(duotone-keybindings-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # the gates' live lines: asking our service, and what is kept (tests/BoardsFeedTests.cpp: BoardsFeed.cpp
    # with a service and a setting of the test's; Duotone: make emulator-boards-test)
    add_executable(duotone-boardsfeed-tests EXCLUDE_FROM_ALL tests/BoardsFeedTests.cpp tests/PlatformStubs.cpp BoardsFeed.cpp ServiceAddress.cpp Config.cpp KeyBindings.cpp SettingsFile.cpp)
    target_include_directories(duotone-boardsfeed-tests PRIVATE $<TARGET_PROPERTY:melonDS,INCLUDE_DIRECTORIES>)
    target_compile_definitions(duotone-boardsfeed-tests PRIVATE $<TARGET_PROPERTY:melonDS,COMPILE_DEFINITIONS>)
    # (the engine by name, with what Rust needs of Windows, as the app takes it: DUOTONE_ENGINE_LIBS above)
    target_link_libraries(duotone-boardsfeed-tests PRIVATE ${QT_LINK_LIBS} ${DUOTONE_ENGINE_LIBS})
    # the account's gifts into the save (tests/GiftsTests.cpp: Gifts.cpp with a game and a service of the test's, the
    # engine library's own rules; Duotone: make emulator-gifts-test)
    add_executable(duotone-gifts-tests EXCLUDE_FROM_ALL tests/GiftsTests.cpp Gifts.cpp)
    target_include_directories(duotone-gifts-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-gifts-tests PRIVATE ${QT_LINK_LIBS} ${DUOTONE_ENGINE_LIBS})
    # the new look's pieces, each alone (Duotone docs/UI_LOOK_BUILD.md; Duotone: make emulator-look-test):
    # the game's screen parts as QImages (tests/RomArtTests.cpp: RomArt.cpp and the engine library)
    add_executable(duotone-romart-tests EXCLUDE_FROM_ALL tests/RomArtTests.cpp RomArt.cpp)
    target_include_directories(duotone-romart-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-romart-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the pixel grid and the switch (tests/PixelCanvasTests.cpp)
    add_executable(duotone-pixelcanvas-tests EXCLUDE_FROM_ALL tests/PixelCanvasTests.cpp PixelCanvas.cpp TextAudit.cpp UiLook.cpp RomArt.cpp MenuPictures.cpp)
    target_include_directories(duotone-pixelcanvas-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-pixelcanvas-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... which screens players have in it, in our own build and in a player's (tests/UiLookReleasedTests.cpp)
    foreach (build uilookours uilookplayers)
        add_executable(duotone-${build}-tests EXCLUDE_FROM_ALL tests/UiLookReleasedTests.cpp UiLook.cpp RomArt.cpp)
        target_include_directories(duotone-${build}-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${IRON_ENGINE_DIR}/capi/include")
        target_link_libraries(duotone-${build}-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    endforeach()
    target_compile_definitions(duotone-uilookplayers-tests PRIVATE IRON_RELEASE=1)
    # ... what screens draw with (tests/UiPainterTests.cpp)
    add_executable(duotone-uipainter-tests EXCLUDE_FROM_ALL tests/UiPainterTests.cpp tests/UiRarityTests.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp)
    target_include_directories(duotone-uipainter-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-uipainter-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    target_compile_definitions(duotone-uipainter-tests PRIVATE DUO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    # ... what to press (tests/UiPromptsTests.cpp)
    add_executable(duotone-uiprompts-tests EXCLUDE_FROM_ALL tests/UiPromptsTests.cpp UiPrompts.cpp UiPainter.cpp UiText.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp)
    target_include_directories(duotone-uiprompts-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-uiprompts-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the keyboard that slides up (tests/UiKeySheetTests.cpp)
    add_executable(duotone-uikeysheet-tests EXCLUDE_FROM_ALL tests/UiKeySheetTests.cpp UiKeySheet.cpp SlidingKeys.cpp UiKeyCursor.cpp UiKeys.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp OverlayClock.cpp)
    target_include_directories(duotone-uikeysheet-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-uikeysheet-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the Bag's page (tests/MenuBagLookTests.cpp)
    add_executable(duotone-baglook-tests EXCLUDE_FROM_ALL tests/MenuBagLookTests.cpp MenuBagLook.cpp MenuFilterLook.cpp MenuFilters.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-baglook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-baglook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the Shop's (tests/MenuShopLookTests.cpp)
    add_executable(duotone-shoplook-tests EXCLUDE_FROM_ALL tests/MenuShopLookTests.cpp MenuShopLook.cpp MenuFilterLook.cpp MenuFilters.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-shoplook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-shoplook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the party's (tests/MenuPartyLookTests.cpp)
    add_executable(duotone-partylook-tests EXCLUDE_FROM_ALL tests/MenuPartyLookTests.cpp MenuPartyLook.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-partylook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-partylook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the options' (tests/MenuOptionsLookTests.cpp)
    add_executable(duotone-optionslook-tests EXCLUDE_FROM_ALL tests/MenuOptionsLookTests.cpp MenuOptionsLook.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-optionslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-optionslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the Town Map's, with the map itself (tests/MenuTownMapLookTests.cpp)
    add_executable(duotone-townmaplook-tests EXCLUDE_FROM_ALL tests/MenuTownMapLookTests.cpp MenuTownMapLook.cpp UnovaMapLook.cpp UnovaMap.cpp PokeSprite.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-townmaplook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-townmaplook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the page with all the keys, for a name (tests/UiNamePageTests.cpp)
    add_executable(duotone-uinamepage-tests EXCLUDE_FROM_ALL tests/UiNamePageTests.cpp UiNamePage.cpp UiKeySheet.cpp SlidingKeys.cpp UiKeyCursor.cpp UiKeys.cpp UiPrompts.cpp KeyBindings.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp OverlayClock.cpp)
    target_include_directories(duotone-uinamepage-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-uinamepage-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the pages before the game (tests/BeforeGameLookTests.cpp)
    add_executable(duotone-beforegamelook-tests EXCLUDE_FROM_ALL tests/BeforeGameLookTests.cpp tests/BeforeGamePages.cpp tests/BeforeGamePictures.cpp BeforeGameLook.cpp NewGameSetupLook.cpp CharacterPickerLook.cpp SaveSelectLook.cpp SaveDeleteWord.cpp LoadingLook.cpp TitleLook.cpp FirstStartLook.cpp OpeningLook.cpp UiPrompts.cpp UiPage.cpp MovingParts.cpp UiScroll.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp OverlayClock.cpp)
    target_include_directories(duotone-beforegamelook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-beforegamelook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the on-screen DS buttons (tests/TouchControlsLookTests.cpp)
    add_executable(duotone-touchcontrolslook-tests EXCLUDE_FROM_ALL tests/TouchControlsLookTests.cpp TouchControls.cpp TouchControlsPaint.cpp TouchControlsLook.cpp UiLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp)
    target_include_directories(duotone-touchcontrolslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-touchcontrolslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the X menu's page (tests/MenuXMenuLookTests.cpp)
    add_executable(duotone-xmenulook-tests EXCLUDE_FROM_ALL tests/MenuXMenuLookTests.cpp MenuXMenuLook.cpp BugCornerLook.cpp AccountSign.cpp SaveAge.cpp UiPrompts.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp OverlayClock.cpp)
    target_include_directories(duotone-xmenulook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-xmenulook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the route Pokedex's (tests/MenuRouteDexLookTests.cpp)
    add_executable(duotone-routedexlook-tests EXCLUDE_FROM_ALL tests/MenuRouteDexLookTests.cpp MenuRouteDexLook.cpp UnovaMapLook.cpp UnovaMap.cpp PokeSprite.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-routedexlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-routedexlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the summary's (tests/SummaryLookTests.cpp)
    add_executable(duotone-summarylook-tests EXCLUDE_FROM_ALL tests/SummaryLookTests.cpp SummaryLook.cpp MonPhone.cpp MonShapes.cpp MonTables.cpp MovePlate.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-summarylook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-summarylook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... Party > Moves (tests/MovesLookTests.cpp)
    add_executable(duotone-moveslook-tests EXCLUDE_FROM_ALL tests/MovesLookTests.cpp MovesLook.cpp CardParts.cpp MoveButton.cpp MonShapes.cpp MovePlate.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-moveslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-moveslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the Stats page's (tests/EvPageLookTests.cpp)
    add_executable(duotone-evpagelook-tests EXCLUDE_FROM_ALL tests/EvPageLookTests.cpp EvPageLook.cpp MonPhone.cpp MonShapes.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-evpagelook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-evpagelook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the Pokedex's (tests/MenuPokedexLookTests.cpp)
    add_executable(duotone-pokedexlook-tests EXCLUDE_FROM_ALL tests/MenuPokedexLookTests.cpp MenuPokedexLook.cpp MenuPokedexPagesLook.cpp MenuPokedexSearchLook.cpp MenuPokedexShapes.cpp UnovaMapLook.cpp UnovaMap.cpp PokeSprite.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-pokedexlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-pokedexlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... Save's (tests/MenuSaveLookTests.cpp)
    add_executable(duotone-savelook-tests EXCLUDE_FROM_ALL tests/MenuSaveLookTests.cpp MenuSaveLook.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-savelook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-savelook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the Trainer Card's (tests/MenuCardLookTests.cpp)
    add_executable(duotone-cardlook-tests EXCLUDE_FROM_ALL tests/MenuCardLookTests.cpp MenuCardLook.cpp PokeSprite.cpp MenuBagShapes.cpp MenuBagArt.cpp UiPrompts.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp KeyBindings.cpp MenuPictures.cpp)
    target_include_directories(duotone-cardlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-cardlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # what a screen says of a Pokemon's affixes (tests/AffixLinesTests.cpp: AffixLines.cpp alone; Duotone:
    # make emulator-affixlines-test)
    add_executable(duotone-affixlines-tests EXCLUDE_FROM_ALL tests/AffixLinesTests.cpp AffixLines.cpp)
    target_include_directories(duotone-affixlines-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-affixlines-tests PRIVATE ${QT_CORE_LIB})
    # the player's save file on the disk, what is said when it can't be written, and the question at the end
    # (tests/SaveFileTests.cpp: SaveFile, SaveManager, SaveNews and SaveQuestion, QtWidgets; Duotone: make
    # emulator-savefile-test)
    add_executable(duotone-savefile-tests EXCLUDE_FROM_ALL tests/SaveFileTests.cpp SaveFile.cpp SaveManager.cpp SaveNews.cpp SaveAge.cpp SaveQuestion.cpp RunLock.cpp)
    target_include_directories(duotone-savefile-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    list(GET QT_LINK_LIBS 1 QT_GUI_LIB)
    list(GET QT_LINK_LIBS 2 QT_WIDGETS_LIB)
    target_link_libraries(duotone-savefile-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} ${QT_WIDGETS_LIB})
    # a tester's build's copy of the player's saves (TesterData.h, tests/TesterDataTests.cpp; Duotone: make
    # emulator-tester-test)
    add_executable(duotone-tester-tests EXCLUDE_FROM_ALL tests/TesterDataTests.cpp TesterData.cpp SaveFile.cpp RunLock.cpp)
    target_include_directories(duotone-tester-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../.." "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-tester-tests PRIVATE ${QT_CORE_LIB} duotone-engine)
    # when the window shows a frame (tests/PresentPacerTests.cpp: PresentPacer.h alone; Duotone: make
    # emulator-pacer-test)
    add_executable(duotone-pacer-tests EXCLUDE_FROM_ALL tests/PresentPacerTests.cpp)
    target_include_directories(duotone-pacer-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # fast forward's keys and picks, alone and in a room (tests/FastForwardTests.cpp: FastForward.h alone; Duotone:
    # make emulator-fastforward-test)
    add_executable(duotone-fastforward-tests EXCLUDE_FROM_ALL tests/FastForwardTests.cpp)
    target_include_directories(duotone-fastforward-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # when a game says it is free for a battle together (tests/CoopFreeTests.cpp: CoopFree.h alone;
    # Duotone: make emulator-coopfree-test)
    add_executable(duotone-coopfree-tests EXCLUDE_FROM_ALL tests/CoopFreeTests.cpp)
    target_include_directories(duotone-coopfree-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # full screen as a setting (tests/FullScreenTests.cpp: FullScreen.h alone; Duotone: make
    # emulator-fullscreen-test)
    add_executable(duotone-fullscreen-tests EXCLUDE_FROM_ALL tests/FullScreenTests.cpp)
    target_include_directories(duotone-fullscreen-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # a tap meant for the message that has just gone (tests/MessageTapsTests.cpp: MessageTaps.h
    # alone; Duotone: make emulator-messagetaps-test)
    add_executable(duotone-messagetaps-tests EXCLUDE_FROM_ALL tests/MessageTapsTests.cpp)
    target_include_directories(duotone-messagetaps-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # how long a VS question lives (tests/CoopVsTests.cpp: CoopVs.h alone; Duotone: make emulator-coopvs-test)
    add_executable(duotone-coopvs-tests EXCLUDE_FROM_ALL tests/CoopVsTests.cpp)
    target_include_directories(duotone-coopvs-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src")
    # when the partner's name tag shows (tests/CoopTagTests.cpp: CoopTag.h alone; Duotone: make emulator-cooptag-test)
    add_executable(duotone-cooptag-tests EXCLUDE_FROM_ALL tests/CoopTagTests.cpp)
    target_include_directories(duotone-cooptag-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # a button held on past the screen its press was for (tests/ButtonHoldTests.cpp: ButtonHold.h
    # alone; Duotone: make emulator-buttonhold-test)
    add_executable(duotone-buttonhold-tests EXCLUDE_FROM_ALL tests/ButtonHoldTests.cpp)
    target_include_directories(duotone-buttonhold-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src")
    # no page of the level-up card goes unseen (tests/PageHoldTests.cpp: PageHold.h alone; Duotone:
    # make emulator-pagehold-test)
    add_executable(duotone-pagehold-tests EXCLUDE_FROM_ALL tests/PageHoldTests.cpp)
    target_include_directories(duotone-pagehold-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src")
    # what a frame's snapshot of the battle starts as (tests/BattleStateTests.cpp: BattlePanel.h alone,
    # QtGui; Duotone: make emulator-battlestate-test)
    add_executable(duotone-battlestate-tests EXCLUDE_FROM_ALL tests/BattleStateTests.cpp)
    target_include_directories(duotone-battlestate-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-battlestate-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # the menus' kept pictures (tests/MenuPicturesTests.cpp: MenuPictures.cpp alone, QtGui;
    # Duotone: make emulator-pictures-test)
    add_executable(duotone-pictures-tests EXCLUDE_FROM_ALL tests/MenuPicturesTests.cpp MenuPictures.cpp)
    target_include_directories(duotone-pictures-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    list(GET QT_LINK_LIBS 1 QT_GUI_LIB)
    target_link_libraries(duotone-pictures-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # a dressed sprite drawn from a ROM, for Duotone's renderer to compare with (tests/OutfitDrawTests.cpp:
    # OutfitDraw.cpp and PokeSprite.cpp, QtGui; Duotone: make emulator-outfits-test)
    add_executable(duotone-outfits-tests EXCLUDE_FROM_ALL tests/OutfitDrawTests.cpp OutfitDraw.cpp PokeSprite.cpp)
    target_include_directories(duotone-outfits-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../.." "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-outfits-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # ... and in battle, as polygons among the game's (tests/OutfitPolygonsTests.cpp: OutfitPolygons.cpp alone;
    # the same make target)
    add_executable(duotone-outfitpolygons-tests EXCLUDE_FROM_ALL tests/OutfitPolygonsTests.cpp OutfitPolygons.cpp SpritePolygons.cpp)
    target_include_directories(duotone-outfitpolygons-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../.." "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-outfitpolygons-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # ... and what the core makes of them (tests/AddedPolygonsTests.cpp: the core, on a platform without files
    # or network; the same make target)
    add_executable(duotone-addedpolygons-tests EXCLUDE_FROM_ALL tests/AddedPolygonsTests.cpp tests/PlatformStubs.cpp)
    target_link_libraries(duotone-addedpolygons-tests PRIVATE core)
    # the affixes' effects in battle: which shows when (tests/AffixStageTests.cpp) and how it looks
    # (tests/AffixGlowTests.cpp); no game (Duotone: make emulator-affixfx-test)
    set(DUOTONE_AFFIXFX_SOURCES AffixStage.cpp AffixGlow.cpp AffixLooks.cpp AuraSpace.cpp GlowPaint.cpp LegendAuras.cpp SpriteShape.cpp SpriteTrail.cpp SpritePolygons.cpp)
    add_executable(duotone-affixstage-tests EXCLUDE_FROM_ALL tests/AffixStageTests.cpp ${DUOTONE_AFFIXFX_SOURCES})
    add_executable(duotone-affixglow-tests EXCLUDE_FROM_ALL tests/AffixGlowTests.cpp ${DUOTONE_AFFIXFX_SOURCES})
    foreach (test duotone-affixstage-tests duotone-affixglow-tests)
        target_include_directories(${test} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../..")
        target_link_libraries(${test} PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    endforeach()
    # whether the DS touch screen has anything on it (tests/TouchBlankTests.cpp: TouchBlank.h alone;
    # Duotone: make emulator-touchblank-test)
    add_executable(duotone-touchblank-tests EXCLUDE_FROM_ALL tests/TouchBlankTests.cpp)
    target_include_directories(duotone-touchblank-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    # the world effects' looks (tests/WorldLooksTests.cpp: WorldLooks.cpp and CloudDays.cpp alone; Duotone: make
    # emulator-worldlooks-test)
    add_executable(duotone-worldlooks-tests EXCLUDE_FROM_ALL tests/WorldLooksTests.cpp WorldLooks.cpp CloudDays.cpp)
    target_include_directories(duotone-worldlooks-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-worldlooks-tests PRIVATE ${QT_CORE_LIB})
    # the lights of the game's rooms (tests/RoomLightsTests.cpp: RoomLights.cpp alone, QtCore; the same make target)
    add_executable(duotone-roomlights-tests EXCLUDE_FROM_ALL tests/RoomLightsTests.cpp RoomLights.cpp WorldLooks.cpp CloudDays.cpp)
    target_include_directories(duotone-roomlights-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-roomlights-tests PRIVATE ${QT_CORE_LIB})
    # the wind through the rooms that are open to the outside (tests/DriftTests.cpp: Drift.cpp alone, no Qt; the same make target)
    add_executable(duotone-drift-tests EXCLUDE_FROM_ALL tests/DriftTests.cpp Drift.cpp)
    target_include_directories(duotone-drift-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    # whether they slow the game down (tests/EffectsWatchTests.cpp: EffectsWatch.h alone; the same make target)
    add_executable(duotone-effectswatch-tests EXCLUDE_FROM_ALL tests/EffectsWatchTests.cpp)
    target_include_directories(duotone-effectswatch-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # ... and what is done about it (tests/EffectsStepDownTests.cpp: EffectsStepDown.cpp with a config of the
    # test's own, QtCore), also under ThreadSanitizer: the setting is clicked on another thread
    add_executable(duotone-effectsstepdown-tests EXCLUDE_FROM_ALL tests/EffectsStepDownTests.cpp EffectsStepDown.cpp WorldLooks.cpp CloudDays.cpp)
    target_include_directories(duotone-effectsstepdown-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-effectsstepdown-tests PRIVATE ${QT_CORE_LIB})
    add_executable(duotone-effectsstepdown-tests-tsan EXCLUDE_FROM_ALL tests/EffectsStepDownTests.cpp EffectsStepDown.cpp WorldLooks.cpp CloudDays.cpp)
    target_include_directories(duotone-effectsstepdown-tests-tsan PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(duotone-effectsstepdown-tests-tsan PRIVATE -fsanitize=thread -g)
    target_link_options(duotone-effectsstepdown-tests-tsan PRIVATE -fsanitize=thread)
    target_link_libraries(duotone-effectsstepdown-tests-tsan PRIVATE ${QT_CORE_LIB})
    # what casts the sun's shadows and which the game painted (tests/SunCastersTests.cpp: the core's
    # SunCasters.cpp alone, no Qt; the same make target)
    add_executable(duotone-suncasters-tests EXCLUDE_FROM_ALL tests/SunCastersTests.cpp ../../SunCasters.cpp ../../SunFloors.cpp ../../SurfaceKinds.cpp)
    target_include_directories(duotone-suncasters-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    # who fights in a picture of a battle (tests/BattleFightersTests.cpp: the core's BattleFighters.cpp alone,
    # no Qt; the same make target)
    add_executable(duotone-battlefighters-tests EXCLUDE_FROM_ALL tests/BattleFightersTests.cpp ../../BattleFighters.cpp)
    target_include_directories(duotone-battlefighters-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    # how far the game has faded a battle's surroundings (tests/PlaceFadeTests.cpp: the core's PlaceFade.cpp alone,
    # no Qt; the same make target)
    add_executable(duotone-placefade-tests EXCLUDE_FROM_ALL tests/PlaceFadeTests.cpp ../../PlaceFade.cpp)
    target_include_directories(duotone-placefade-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    # which way people's shadows fall in a room (tests/PeopleShadowsTests.cpp: the core's PeopleShadows.cpp
    # alone, no Qt; the same make target)
    add_executable(duotone-peopleshadows-tests EXCLUDE_FROM_ALL tests/PeopleShadowsTests.cpp ../../PeopleShadows.cpp)
    target_include_directories(duotone-peopleshadows-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    # which of the game's textures are water (tests/SurfacesTests.cpp: Surfaces.cpp and the core's
    # SurfaceKinds.cpp alone, QtCore; the same make target)
    add_executable(duotone-surfaces-tests EXCLUDE_FROM_ALL tests/SurfacesTests.cpp Surfaces.cpp ../../SurfaceKinds.cpp)
    target_include_directories(duotone-surfaces-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    target_link_libraries(duotone-surfaces-tests PRIVATE ${QT_CORE_LIB})
    # the shader files read again when they change (tests/WatchedFilesTests.cpp: WatchedFiles.cpp
    # alone, no Qt; the same make target)
    add_executable(duotone-watchedfiles-tests EXCLUDE_FROM_ALL tests/WatchedFilesTests.cpp WatchedFiles.cpp)
    target_include_directories(duotone-watchedfiles-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # a paint kept as steps and played later (tests/PaintRecordTests.cpp: PaintRecord.cpp alone,
    # QtGui; Duotone: make emulator-paintrecord-test)
    add_executable(duotone-paintrecord-tests EXCLUDE_FROM_ALL tests/PaintRecordTests.cpp PaintRecord.cpp)
    target_include_directories(duotone-paintrecord-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-paintrecord-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # ... and the same under ThreadSanitizer (its two-thread test: no data race in our code)
    add_executable(duotone-paintrecord-tests-tsan EXCLUDE_FROM_ALL tests/PaintRecordTests.cpp PaintRecord.cpp)
    target_include_directories(duotone-paintrecord-tests-tsan PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(duotone-paintrecord-tests-tsan PRIVATE -fsanitize=thread -g)
    target_link_options(duotone-paintrecord-tests-tsan PRIVATE -fsanitize=thread)
    target_link_libraries(duotone-paintrecord-tests-tsan PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})

    # The settings (Config.h): the file and several threads at once; plain and under ThreadSanitizer
    # (Duotone: make emulator-config-test). Config.cpp sees the app's headers, so its include folders.
    foreach (config_test duotone-config-tests duotone-config-tests-tsan)
        add_executable(${config_test} EXCLUDE_FROM_ALL tests/ConfigTests.cpp Config.cpp KeyBindings.cpp SettingsFile.cpp)
        target_include_directories(${config_test} PRIVATE $<TARGET_PROPERTY:melonDS,INCLUDE_DIRECTORIES>)
        target_compile_definitions(${config_test} PRIVATE $<TARGET_PROPERTY:melonDS,COMPILE_DEFINITIONS>)
        target_link_libraries(${config_test} PRIVATE ${QT_LINK_LIBS})
    endforeach()
    target_compile_options(duotone-config-tests-tsan PRIVATE -fsanitize=thread -g)
    target_link_options(duotone-config-tests-tsan PRIVATE -fsanitize=thread)
    # the Credits page in the new look (tests/MenuCreditsLookTests.cpp; Duotone: make emulator-look-test)
    add_executable(duotone-creditslook-tests EXCLUDE_FROM_ALL tests/MenuCreditsLookTests.cpp MenuCreditsLook.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-creditslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-creditslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the battle's round menu (tests/RoundMenuLookTests.cpp; the same make target)
    add_executable(duotone-roundlook-tests EXCLUDE_FROM_ALL tests/RoundMenuLookTests.cpp RoundMenuLook.cpp DebugCardLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-roundlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-roundlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the red "!" under it (tests/BugCornerLookTests.cpp; the same make target)
    add_executable(duotone-bugcornerlook-tests EXCLUDE_FROM_ALL tests/BugCornerLookTests.cpp BugCornerLook.cpp RoundMenuLook.cpp DebugCardLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-bugcornerlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-bugcornerlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the PC's boxes (tests/MenuPCLookTests.cpp; the same make target)
    add_executable(duotone-pclook-tests EXCLUDE_FROM_ALL tests/MenuPCLookTests.cpp MenuPCLook.cpp MenuPCAffixes.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-pclook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-pclook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the report page (tests/ReportPageLookTests.cpp; the same make target)
    add_executable(duotone-reportlook-tests EXCLUDE_FROM_ALL tests/ReportPageLookTests.cpp ReportPageLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-reportlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-reportlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the gadgets: the Pal Pad, the Xtransceiver, the Medal Box (tests/MenuGadgetsLookTests.cpp; the same make target)
    add_executable(duotone-gadgetslook-tests EXCLUDE_FROM_ALL tests/MenuGadgetsLookTests.cpp MenuGadgetsLook.cpp MenuPalPadLook.cpp MenuXtransceiverLook.cpp MenuMedalsLook.cpp UiScroll.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp
                   PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-gadgetslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-gadgetslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... the lists' scrolling (tests/MenuScrollTests.cpp; the same make target)
    add_executable(duotone-menuscroll-tests EXCLUDE_FROM_ALL tests/MenuScrollTests.cpp)
    target_include_directories(duotone-menuscroll-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-menuscroll-tests PRIVATE ${QT_CORE_LIB})
    # ... the PC's windows: what has just opened takes no second click (tests/MenuPCWindowStackTests.cpp; the same make target)
    add_executable(duotone-pcwindows-tests EXCLUDE_FROM_ALL tests/MenuPCWindowStackTests.cpp MenuPCWindowStack.cpp)
    target_include_directories(duotone-pcwindows-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include" "${IRON_MAILBOX_DIR}")
    target_link_libraries(duotone-pcwindows-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB})
    # ... and co-op as the C-Gear (tests/CoopGearLookTests.cpp; the same make target)
    add_executable(duotone-coopgear-tests EXCLUDE_FROM_ALL tests/CoopGearLookTests.cpp CoopGearLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-coopgear-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-coopgear-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and Keys and buttons (tests/KeyBindingsPageLookTests.cpp; the same make target)
    add_executable(duotone-keyslook-tests EXCLUDE_FROM_ALL tests/KeyBindingsPageLookTests.cpp KeyBindingsPageLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-keyslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-keyslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the partner's VS question on the map (tests/VsPromptLookTests.cpp; the same make target)
    add_executable(duotone-vslook-tests EXCLUDE_FROM_ALL tests/VsPromptLookTests.cpp VsPromptLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-vslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-vslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the level-up card (tests/LevelUpLookTests.cpp; the same make target)
    add_executable(duotone-leveluplook-tests EXCLUDE_FROM_ALL tests/LevelUpLookTests.cpp LevelUpLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-leveluplook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-leveluplook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the move offer's card (tests/MoveOfferLookTests.cpp; the same make target)
    add_executable(duotone-offerlook-tests EXCLUDE_FROM_ALL tests/MoveOfferLookTests.cpp MoveOfferLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-offerlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-offerlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the starter choice (tests/StarterLookTests.cpp; the same make target)
    add_executable(duotone-starterlook-tests EXCLUDE_FROM_ALL tests/StarterLookTests.cpp StarterLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-starterlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-starterlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the place names, dungeon titles and season cards (tests/PlaceLookTests.cpp; the same make target)
    add_executable(duotone-placelook-tests EXCLUDE_FROM_ALL tests/PlaceLookTests.cpp PlaceLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-placelook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-placelook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the run card and its badge (tests/RunLookTests.cpp; the same make target)
    add_executable(duotone-runlook-tests EXCLUDE_FROM_ALL tests/RunLookTests.cpp RunLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-runlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-runlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and Bianca's rare Pokemon cards (tests/TierDeckLookTests.cpp; the same make target)
    add_executable(duotone-tierdecklook-tests EXCLUDE_FROM_ALL tests/TierDeckLookTests.cpp TierDeckLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-tierdecklook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-tierdecklook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the beaten page (tests/BeatenLookTests.cpp; the same make target)
    add_executable(duotone-beatenlook-tests EXCLUDE_FROM_ALL tests/BeatenLookTests.cpp BeatenLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-beatenlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-beatenlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the caught page (tests/CaughtLookTests.cpp; the same make target)
    add_executable(duotone-caughtlook-tests EXCLUDE_FROM_ALL tests/CaughtLookTests.cpp CaughtLook.cpp CardParts.cpp MoveButton.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-caughtlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-caughtlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the talk, the answers, the cards and the notes on the map (tests/FieldPopupsLookTests.cpp; the same make target)
    add_executable(duotone-popupslook-tests EXCLUDE_FROM_ALL tests/FieldPopupsLookTests.cpp FieldPopupsLook.cpp SpeechLook.cpp RoundMenuLook.cpp DebugCardLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp
                   PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-popupslook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-popupslook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the bar where a phone's camera is (tests/CameraBarLookTests.cpp; the same make target)
    add_executable(duotone-camerabarlook-tests EXCLUDE_FROM_ALL tests/CameraBarLookTests.cpp CameraBarLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-camerabarlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-camerabarlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and Pick four's team preview (tests/TeamPreviewLookTests.cpp; the same make target)
    add_executable(duotone-previewlook-tests EXCLUDE_FROM_ALL tests/TeamPreviewLookTests.cpp TeamPreviewLook.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-previewlook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-previewlook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and how the 3D place behind it gets its size and is read back (tests/PlacePictureTests.cpp; the same make target)
    add_executable(duotone-placepicture-tests EXCLUDE_FROM_ALL tests/PlacePictureTests.cpp LaterPicture.cpp OffscreenGl.cpp)
    target_include_directories(duotone-placepicture-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(duotone-placepicture-tests PRIVATE ${QT_LINK_LIBS})
    # ... and the world effects on it (tests/PlaceWorldTests.cpp; the same make target)
    add_executable(duotone-placeworld-tests EXCLUDE_FROM_ALL tests/PlaceWorldTests.cpp PlaceWorld.cpp OffscreenGl.cpp "${CMAKE_SOURCE_DIR}/src/GPU3D_OpenGL_WorldText.cpp")
    target_compile_definitions(duotone-placeworld-tests PRIVATE OGLRENDERER_ENABLED MELONDS_GL_HEADER="frontend/glad/glad.h")
    target_include_directories(duotone-placeworld-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-placeworld-tests PRIVATE ${QT_LINK_LIBS})
    # ... and the battle's panel (tests/BattlePanelLookTests.cpp; the same make target)
    add_executable(duotone-battlelook-tests EXCLUDE_FROM_ALL tests/BattlePanelLookTests.cpp BattleLook.cpp BattlePanelBoxesLook.cpp BattlePanelCommandLook.cpp BattlePanelSideLook.cpp BattlePanelTextLook.cpp UiPage.cpp MovingParts.cpp
                   UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
    target_include_directories(duotone-battlelook-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-battlelook-tests PRIVATE ${QT_CORE_LIB} ${QT_GUI_LIB} duotone-engine)
    # ... and the account pages: their steps (tests/AccountFlowTests.cpp; Duotone: make emulator-account-test) and their paint
    # (tests/AccountPageLookTests.cpp; the same make target as the others here)
    foreach (ACCOUNT_TEST IN ITEMS duotone-accountflow-tests duotone-accountlook-tests)
        add_executable(${ACCOUNT_TEST} EXCLUDE_FROM_ALL AccountFlow.cpp AccountMail.cpp AccountPieces.cpp)
        target_include_directories(${ACCOUNT_TEST} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
        target_link_libraries(${ACCOUNT_TEST} PRIVATE ${QT_LINK_LIBS} duotone-engine)
    endforeach()
    # (the account's own test, above, reads a party's Pokémon for the team it sends)
    target_include_directories(duotone-account-tests PRIVATE "${CMAKE_SOURCE_DIR}/src" "${IRON_ENGINE_DIR}/capi/include")
    target_link_libraries(duotone-account-tests PRIVATE duotone-engine)
    target_sources(duotone-accountflow-tests PRIVATE tests/AccountFlowTests.cpp)
    target_sources(duotone-accountlook-tests PRIVATE tests/AccountPageLookTests.cpp AccountPageLook.cpp AccountCardLook.cpp MonShapes.cpp MonTables.cpp MovePlate.cpp AccountPng.cpp AccountSign.cpp UiPage.cpp MovingParts.cpp UiPainter.cpp UiPrompts.cpp UiText.cpp PixelCanvas.cpp
                   TextAudit.cpp RomArt.cpp MenuPictures.cpp KeyBindings.cpp)
endif()

if (WIN32)
    option(PORTABLE "Make a portable build that looks for its configuration in the current directory" ON)

    if (PORTABLE)
        target_compile_definitions(melonDS PRIVATE WIN32_PORTABLE)
    endif()

    string(REPLACE . , MELON_RC_VERSION ${melonDS_VERSION})
    configure_file("${CMAKE_SOURCE_DIR}/res/melon.rc.in" "${CMAKE_BINARY_DIR}/res/melon.rc")
    target_sources(melonDS PUBLIC "${CMAKE_BINARY_DIR}/res/melon.rc")
    target_include_directories(melonDS PRIVATE "${CMAKE_BINARY_DIR}/res")

    if (${ARCHITECTURE} STREQUAL x86_64)
        set(WIN32_ARCHITECTURE amd64)
    elseif (${ARCHITECTURE} STREQUAL x86)
        set(WIN32_ARCHITECTURE x86)
    elseif (${ARCHITECTURE} MATCHES "ARM(64)?")
        string(TOLOWER "${ARCHITECTURE}" WIN32_ARCHITECTURE)
    endif()


    target_link_libraries(melonDS PRIVATE ws2_32 iphlpapi)
    set_target_properties(melonDS PROPERTIES WIN32_EXECUTABLE $<IF:$<CONFIG:Debug>,OFF,ON>)

    if (MINGW)
        configure_file("${CMAKE_SOURCE_DIR}/res/xp.manifest.in" "${CMAKE_BINARY_DIR}/res/xp.manifest")
    else()
        # Work around faad2 unconditionally linking libm even on Windows
        if (USE_VCPKG)
            add_library(m STATIC)
            target_link_libraries(melonDS PUBLIC m)
        endif()
    endif()
endif()

if (APPLE)
    # Copy icon into the bundle
    set(RESOURCE_FILES "${CMAKE_SOURCE_DIR}/res/melon.icns")
    target_sources(melonDS PUBLIC "${RESOURCE_FILES}")

    set_target_properties(melonDS PROPERTIES
        MACOSX_BUNDLE true
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/res/melon.plist.in
        OUTPUT_NAME melonDS
        RESOURCE "${RESOURCE_FILES}")


    option(MACOS_BUNDLE_LIBS "Bundle libraries with the app on macOS" OFF)
    option(MACOS_BUILD_DMG "Build DMG image of the macOS application bundle" OFF)

    if (MACOS_BUNDLE_LIBS)
        if (MACOS_BUILD_DMG)
            set(DMGARG "--dmg")
        endif()
        add_custom_command(TARGET melonDS POST_BUILD
            COMMAND ${CMAKE_SOURCE_DIR}/tools/mac-libs.rb ${DMGARG} ${CMAKE_BINARY_DIR}
            COMMENT "Bundling macOS libraries...")
    endif()
endif()

if (UNIX AND NOT APPLE AND NOT ANDROID)
    foreach(SIZE 16 32 48 64 128 256)
        install(FILES ${CMAKE_SOURCE_DIR}/res/icon/melon_${SIZE}x${SIZE}.png
            DESTINATION ${CMAKE_INSTALL_PREFIX}/share/icons/hicolor/${SIZE}x${SIZE}/apps
            RENAME net.kuribo64.melonDS.png)
    endforeach()

    install(FILES ${CMAKE_SOURCE_DIR}/res/net.kuribo64.melonDS.desktop DESTINATION ${CMAKE_INSTALL_PREFIX}/share/applications)
    install(TARGETS melonDS BUNDLE DESTINATION ${CMAKE_BINARY_DIR} RUNTIME DESTINATION ${CMAKE_INSTALL_PREFIX}/bin)

    if (NOT USE_QT6)
        set_target_properties(melonDS PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    endif()
elseif(APPLE)
    install(TARGETS melonDS BUNDLE DESTINATION "${CMAKE_INSTALL_PREFIX}/Applications")
endif()

if (ENABLE_OGLRENDERER)
    set(MELONDS_GL_HEADER \"frontend/glad/glad.h\" CACHE STRING "Path to a header that contains OpenGL function and type declarations.")

    target_compile_definitions(melonDS PUBLIC OGLRENDERER_ENABLED)
    target_compile_definitions(melonDS PUBLIC MELONDS_GL_HEADER=${MELONDS_GL_HEADER})
    target_compile_definitions(core PUBLIC MELONDS_GL_HEADER=${MELONDS_GL_HEADER})
endif()
