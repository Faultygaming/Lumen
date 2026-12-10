cmake_minimum_required(VERSION 3.21)
# The one version number: --version, the release tag and the packages read it.
project(lumen VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 QuickTest DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB lumen_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM lumen_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(lumen_core STATIC ${lumen_sources})
target_include_directories(lumen_core PUBLIC src)
target_link_libraries(lumen_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(lumen_core PUBLIC -Wall -Wextra)
# Screen glow reads the screen through PipeWire, loaded at run time, so
# only its headers are needed here (as system headers: their warnings aren't
# ours) and Lumen still runs where PipeWire is missing.
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED libpipewire-0.3)
target_include_directories(lumen_core SYSTEM PRIVATE ${PIPEWIRE_INCLUDE_DIRS})

add_executable(lumen src/main.cpp src/resources.qrc)
target_link_libraries(lumen PRIVATE lumen_core)
target_compile_definitions(lumen PRIVATE LUMEN_VERSION="${PROJECT_VERSION}")

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(lumen_tests tests/lumen_tests.cpp tests/fakescreen.h src/resources.qrc)
target_link_libraries(lumen_tests PRIVATE lumen_core Qt6::Test Qt6::QuickTest)
add_test(NAME lumen_tests COMMAND lumen_tests)
set_tests_properties(lumen_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
add_executable(core_tests tests/core_tests.cpp tests/fakescreen.h)
target_link_libraries(core_tests PRIVATE lumen_core Qt6::Test)
add_test(NAME core_tests COMMAND core_tests)
set_tests_properties(core_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS lumen RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/lumen.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/lumen.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/lumen)
