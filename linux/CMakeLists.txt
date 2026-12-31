cmake_minimum_required(VERSION 3.16)
project(mixers VERSION 3.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets DBus Network Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)

set(COMMON_SOURCES
    src/AppLog.h src/AppLog.cpp
    src/controls/Icons.h src/controls/Icons.cpp
    src/controls/VolumeSliderControl.h src/controls/VolumeSliderControl.cpp
    src/controls/OsdWindow.h src/controls/OsdWindow.cpp
    src/services/SettingsService.h src/services/SettingsService.cpp
    src/services/ThemeService.h src/services/ThemeService.cpp
    src/services/OpenAppsService.h src/services/OpenAppsService.cpp
    src/services/AudioService.h src/services/AudioService.cpp
    src/services/AutoAudioSwitchService.h src/services/AutoAudioSwitchService.cpp
    src/services/MediaInfoService.h src/services/MediaInfoService.cpp
    src/services/IconService.h src/services/IconService.cpp
    src/services/HotkeyService.h src/services/HotkeyService.cpp
    src/services/TrayService.h src/services/TrayService.cpp
    src/services/InstallationService.h src/services/InstallationService.cpp
    src/services/UpdateService.h src/services/UpdateService.cpp
    src/services/ZefirBridgeService.h src/services/ZefirBridgeService.cpp
)

add_executable(mixers
    ${COMMON_SOURCES}
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/MainWindow_Audio.cpp
    src/ui/MainWindow_AutoAudio.cpp
    src/ui/MainWindow_Settings.cpp
    src/main.cpp
)

target_include_directories(mixers PRIVATE src)
target_link_libraries(mixers PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus Qt6::Network
    PkgConfig::PULSE PkgConfig::X11
)

enable_testing()
add_executable(mixers_tests ${COMMON_SOURCES} tests/CoreServicesTests.cpp)
target_include_directories(mixers_tests PRIVATE src)
target_link_libraries(mixers_tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus Qt6::Network Qt6::Test
    PkgConfig::PULSE PkgConfig::X11
)
add_test(NAME CoreServicesTests COMMAND mixers_tests)
set_tests_properties(CoreServicesTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
