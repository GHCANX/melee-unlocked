# Builds only the Linux launcher (no game, no MELEE_PORT_GEN): for working on the launcher.
#   python3 linux-launcher-qt/dev/launcher-only/setup.py <build folder> [imgui|qt]
# setup.py makes a source folder with port/ and VERSION linked from the repo and this file, then configures it.
# Also builds shot_test (shot.cpp beside this file): it opens the Qt window and saves renders of its pages.
cmake_minimum_required(VERSION 3.22)
project(melee_launcher_only C CXX)
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)   # the launcher's script tests
find_package(SDL2 REQUIRED)
find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)
set(PORT "${PROJECT_SOURCE_DIR}/port")
enable_testing()
# What port/linux/full defines for the launcher.
add_library(full_monocypher STATIC "${PORT}/third_party/monocypher/monocypher.c" "${PORT}/third_party/monocypher/monocypher-ed25519.c")
target_include_directories(full_monocypher PUBLIC "${PORT}/third_party/monocypher")
if(MELEE_LAUNCHER_UI STREQUAL "imgui")
  find_package(OpenGL REQUIRED)
  find_package(GLEW REQUIRED)
  add_library(full_imgui STATIC
    "${PORT}/third_party/imgui/imgui.cpp" "${PORT}/third_party/imgui/imgui_draw.cpp"
    "${PORT}/third_party/imgui/imgui_tables.cpp" "${PORT}/third_party/imgui/imgui_widgets.cpp"
    "${PORT}/third_party/imgui/backends/imgui_impl_sdl2.cpp" "${PORT}/third_party/imgui/backends/imgui_impl_opengl3.cpp")
  target_include_directories(full_imgui PUBLIC "${PORT}/third_party/imgui" "${PORT}/third_party/imgui/backends")
  target_compile_features(full_imgui PUBLIC cxx_std_17)
  target_link_libraries(full_imgui PUBLIC SDL2::SDL2 ${CMAKE_DL_LIBS})
endif()
add_subdirectory("${PORT}/linux/launcher" "${CMAKE_CURRENT_BINARY_DIR}/launcher")

if(MELEE_LAUNCHER_UI STREQUAL "qt")
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets)
  set(Q "${PORT}/linux/launcher/qt")
  file(GLOB_RECURSE SHOT_SRC CONFIGURE_DEPENDS "${Q}/*.cpp" "${Q}/*.h")
  list(FILTER SHOT_SRC EXCLUDE REGEX "/main\\.cpp$")
  qt_add_executable(shot_test "${CMAKE_CURRENT_SOURCE_DIR}/shot.cpp" ${SHOT_SRC} "${Q}/resources.qrc")
  set_target_properties(shot_test PROPERTIES AUTOMOC ON AUTORCC ON)
  target_include_directories(shot_test PRIVATE "${Q}" "${PORT}/app")
  target_link_libraries(shot_test PRIVATE melee_launcher_core Qt6::Widgets)
endif()

# replay_probe: the core replay functions without a window, on a real replay folder.
add_executable(replay_probe "${CMAKE_CURRENT_SOURCE_DIR}/replay_probe.cpp")
target_link_libraries(replay_probe PRIVATE melee_launcher_core)
# mods_probe: the core mod manager without a window, for tests with real mod files.
add_executable(mods_probe "${CMAKE_CURRENT_SOURCE_DIR}/mods_probe.cpp")
target_link_libraries(mods_probe PRIVATE melee_launcher_core)

# lobby_probe: the YouGame sign-in by code and the lobby without a window, against tools/yougame_fake/fake_site.py.
add_executable(lobby_probe "${CMAKE_CURRENT_SOURCE_DIR}/lobby_probe.cpp")
target_link_libraries(lobby_probe PRIVATE melee_launcher_core)

# pad_probe: the core controller reader without a window, on a real adapter or controller.
add_executable(pad_probe "${CMAKE_CURRENT_SOURCE_DIR}/pad_probe.cpp")
target_link_libraries(pad_probe PRIVATE melee_launcher_core)
