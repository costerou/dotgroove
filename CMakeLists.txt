cmake_minimum_required(VERSION 3.21)
project(omapulse LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test Concurrent)
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate WaylandClient)
find_package(LayerShellQt 6.6 REQUIRED)

# Keep compositor-specific code out of the shared library and offscreen tests.
file(GLOB omapulse_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omapulse_sources ${CMAKE_SOURCE_DIR}/src/main.cpp ${CMAKE_SOURCE_DIR}/src/paneldismissal.cpp)
add_library(omapulse_core STATIC ${omapulse_sources})
target_include_directories(omapulse_core PUBLIC src)
target_link_libraries(omapulse_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Concurrent PkgConfig::PULSE)
target_compile_options(omapulse_core PUBLIC -Wall -Wextra)

add_executable(omapulse src/main.cpp src/paneldismissal.cpp src/resources.qrc)
target_link_libraries(omapulse PRIVATE omapulse_core LayerShellQt::Interface Qt6::WaylandClient Qt6::GuiPrivate Wayland::Client)
qt6_generate_wayland_protocol_client_sources(omapulse PRIVATE_CODE FILES
  ${CMAKE_CURRENT_SOURCE_DIR}/protocols/hyprland-focus-grab-v1.xml)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omapulse_tests tests/omapulse_tests.cpp src/resources.qrc)
target_link_libraries(omapulse_tests PRIVATE omapulse_core Qt6::Test)
add_test(NAME omapulse_tests COMMAND omapulse_tests)
set_tests_properties(omapulse_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# Keep deterministic collectors and the GUI test suite independently runnable.
foreach(module metrics sensors processes backend appearance playback desktopbar)
  add_executable(${module}_tests tests/${module}_tests.cpp)
  target_link_libraries(${module}_tests PRIVATE omapulse_core Qt6::Test)
  add_test(NAME ${module}_tests COMMAND ${module}_tests)
  set_tests_properties(${module}_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endforeach()
add_dependencies(appearance_tests omapulse) # Launches the headless --bar-style command.

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omapulse RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omapulse.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omapulse.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omapulse)
install(FILES protocols/hyprland-focus-grab-v1.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omapulse)

# The optional desktop regression suite exercises the locally installed
# Omarchy model. Standalone app builds don't require Node or Omarchy.
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
  add_test(NAME spaces_model COMMAND "${NODE_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/bar/spaces/model.test.js")
endif()
set(omarchy_path "$ENV{OMARCHY_PATH}")
if(NOT omarchy_path)
  set(omarchy_path /usr/share/omarchy)
endif()
if(NODE_EXECUTABLE AND EXISTS "${omarchy_path}/shell/plugins/bar/BarModel.js")
  add_test(NAME bar_layout COMMAND "${NODE_EXECUTABLE}" --test "${CMAKE_SOURCE_DIR}/tests/bar/layout.test.js")
  set_tests_properties(bar_layout PROPERTIES ENVIRONMENT "OMARCHY_PATH=${omarchy_path}")
endif()
