cmake_minimum_required(VERSION 3.21)
project(mv7-control LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB mv7-control_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM mv7-control_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(mv7-control_core STATIC ${mv7-control_sources})
target_include_directories(mv7-control_core PUBLIC src)
target_link_libraries(mv7-control_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus PkgConfig::UDEV)
target_compile_options(mv7-control_core PUBLIC -Wall -Wextra)

add_executable(mv7-control src/main.cpp src/resources.qrc)
target_link_libraries(mv7-control PRIVATE mv7-control_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(mv7-control_tests tests/mv7-control_tests.cpp src/resources.qrc)
target_link_libraries(mv7-control_tests PRIVATE mv7-control_core Qt6::Test)
add_test(NAME mv7-control_tests COMMAND mv7-control_tests
  protocolEncodesOnlyKnownSettings settingsReadBackAndFollowTouchEvents
  refusedWriteKeepsTheConfirmedValue unplugClearsPendingWrites
  themeFallsBack themeReadsThePalette themeFollowsFontSize
  translatorFallsBackToEnglish translatorFollowsTheLanguageFile
  translatorSeesAFirstPick translatorPicksPluralForms englishCatalogListsEveryString
  catalogsMatchTheEnglishOne windowLoadsAndAnswersTheKeyboard)
add_test(NAME hyprland_socket_tests COMMAND mv7-control_tests
  themeAsksHyprlandAgainOnlyWhenItReloads themeReachesHyprlandOnceItListens)
set_tests_properties(mv7-control_tests hyprland_socket_tests
  PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS mv7-control RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/mv7-control.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/mv7-control.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/mv7-control)
