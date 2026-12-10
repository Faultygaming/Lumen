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

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 QuickTest Test)
if(NOT WIN32)
  find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB lumen_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM lumen_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
# Each OS has its own half of the platform seam (platform.h). Screen glow's
# capture (the desktop portal and PipeWire) exists on Linux only.
list(FILTER lumen_sources EXCLUDE REGEX "/src/(platform_[a-z]+\\.cpp|screencast\\.(cpp|h)|pipewirestream\\.(cpp|h))$")
if(WIN32)
  list(APPEND lumen_sources ${CMAKE_SOURCE_DIR}/src/platform_windows.cpp)
else()
  list(APPEND lumen_sources
    ${CMAKE_SOURCE_DIR}/src/platform_linux.cpp
    ${CMAKE_SOURCE_DIR}/src/screencast.cpp ${CMAKE_SOURCE_DIR}/src/screencast.h
    ${CMAKE_SOURCE_DIR}/src/pipewirestream.cpp ${CMAKE_SOURCE_DIR}/src/pipewirestream.h)
endif()
add_library(lumen_core STATIC ${lumen_sources})
target_include_directories(lumen_core PUBLIC src)
target_link_libraries(lumen_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)
if(MSVC)
  # /utf-8: the sources hold "…" and other text outside ASCII.
  target_compile_options(lumen_core PUBLIC /W4 /permissive- /utf-8)
else()
  target_compile_options(lumen_core PUBLIC -Wall -Wextra)
endif()
if(WIN32)
  # The user's SID, for the single-instance pipe's name.
  target_link_libraries(lumen_core PUBLIC advapi32)
else()
  target_link_libraries(lumen_core PUBLIC Qt6::DBus)
  # Screen glow reads the screen through PipeWire, loaded at run time, so
  # only its headers are needed here (as system headers: their warnings aren't
  # ours) and Lumen still runs where PipeWire is missing.
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(PIPEWIRE REQUIRED libpipewire-0.3)
  target_include_directories(lumen_core SYSTEM PRIVATE ${PIPEWIRE_INCLUDE_DIRS})
endif()

add_executable(lumen src/main.cpp src/resources.qrc)
target_link_libraries(lumen PRIVATE lumen_core)
target_compile_definitions(lumen PRIVATE LUMEN_VERSION="${PROJECT_VERSION}")
# A window app on Windows: no console opens with it. (So `lumen status` prints
# nothing there yet; a separate console lumen-cli.exe is planned.)
set_target_properties(lumen PROPERTIES WIN32_EXECUTABLE ON)
if(WIN32)
  # The icon and version details Explorer and Task Manager show.
  configure_file(share/windows/lumen.rc.in ${CMAKE_BINARY_DIR}/lumen.rc @ONLY)
  target_sources(lumen PRIVATE ${CMAKE_BINARY_DIR}/lumen.rc)
  set_property(SOURCE ${CMAKE_BINARY_DIR}/lumen.rc APPEND PROPERTY OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/share/lumen.ico)
endif()

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(lumen_tests tests/lumen_tests.cpp tests/fakescreen.h tests/fakehttp.h src/resources.qrc)
target_link_libraries(lumen_tests PRIVATE lumen_core Qt6::Test Qt6::QuickTest)
add_test(NAME lumen_tests COMMAND lumen_tests)
set_tests_properties(lumen_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
# A program for tests to start in place of a real one (OpenRGB): it prints
# FAKE_TOOL_OUTPUT and exits with FAKE_TOOL_EXIT, on any OS.
add_executable(fake_tool tests/fake_tool.cpp)
add_executable(core_tests tests/core_tests.cpp tests/fakescreen.h tests/fakehttp.h)
target_link_libraries(core_tests PRIVATE lumen_core Qt6::Test)
target_compile_definitions(core_tests PRIVATE FAKE_TOOL="$<TARGET_FILE:fake_tool>")
add_dependencies(core_tests fake_tool)
add_test(NAME core_tests COMMAND core_tests)
set_tests_properties(core_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
if(WIN32)
  # Windows finds DLLs on the PATH: Qt's are beside its tools.
  set_tests_properties(lumen_tests core_tests PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS lumen RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(UNIX)
  install(FILES share/lumen.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES share/lumen.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/lumen)
endif()
