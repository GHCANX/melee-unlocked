# Exercise the shipped ImGui core without a window, renderer, adapter or game process.
add_executable(port_settings_mouse_test
  "${PROJECT_SOURCE_DIR}/port/tests/settings_mouse_test.cpp"
  "${PROJECT_SOURCE_DIR}/port/third_party/imgui/imgui.cpp"
  "${PROJECT_SOURCE_DIR}/port/third_party/imgui/imgui_draw.cpp"
  "${PROJECT_SOURCE_DIR}/port/third_party/imgui/imgui_tables.cpp"
  "${PROJECT_SOURCE_DIR}/port/third_party/imgui/imgui_widgets.cpp")
target_include_directories(port_settings_mouse_test PRIVATE
  "${PROJECT_SOURCE_DIR}/port/runtime/gx" "${PROJECT_SOURCE_DIR}/port/third_party/imgui")
target_compile_features(port_settings_mouse_test PRIVATE cxx_std_17)
target_compile_definitions(port_settings_mouse_test PRIVATE YOUGAME_AGENT_TEST_HOOK)
add_test(NAME port_settings_mouse COMMAND port_settings_mouse_test)
add_executable(port_settings_nav_test "${PROJECT_SOURCE_DIR}/port/tests/settings_nav_test.cpp")
target_include_directories(port_settings_nav_test PRIVATE "${PROJECT_SOURCE_DIR}/port/runtime/host")
target_compile_features(port_settings_nav_test PRIVATE cxx_std_17)
add_test(NAME port_settings_nav COMMAND port_settings_nav_test)
add_test(NAME port_settings_navigation_wiring COMMAND "${Python3_EXECUTABLE}" -B
  "${PROJECT_SOURCE_DIR}/port/tests/settings_navigation_wiring_test.py")
# The menus' pointer: the character select's own hand, from the disc's file (host/mouse_menu.cpp).
add_executable(port_mouse_menu_hand_test "${PROJECT_SOURCE_DIR}/port/tests/mouse_menu_hand_test.cpp"
  "${PROJECT_SOURCE_DIR}/port/runtime/host/mouse_menu.cpp")
target_include_directories(port_mouse_menu_hand_test PRIVATE "${PROJECT_SOURCE_DIR}/port/runtime" "${PROJECT_SOURCE_DIR}/port/runtime/ppc")
target_compile_features(port_mouse_menu_hand_test PRIVATE cxx_std_20)
if(WIN32)
  target_compile_definitions(port_mouse_menu_hand_test PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(port_mouse_menu_hand_test PRIVATE user32 gdi32)
endif()
add_test(NAME port_mouse_menu_hand COMMAND port_mouse_menu_hand_test)
