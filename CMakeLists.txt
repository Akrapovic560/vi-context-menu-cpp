cmake_minimum_required(VERSION 3.20)
project(vi_context_menu_cpp CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The program is injected into the game: link the C++ runtime in, so nothing else has to be installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(imgui STATIC
  third_party/imgui/imgui.cpp
  third_party/imgui/imgui_draw.cpp
  third_party/imgui/imgui_tables.cpp
  third_party/imgui/imgui_widgets.cpp
  third_party/imgui/imgui_impl_dx11.cpp)
target_include_directories(imgui PUBLIC third_party/imgui)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEBUG_TOOLS)

set(CORE
  src/log.cpp
  src/vicehook.cpp
  src/bridge.cpp
  src/input.cpp
  src/rawinput.cpp
  src/render.cpp
  src/widgets.cpp
  src/ui.cpp)

# The menu, injected into the game. Same name as the Rust version: the launcher injects either.
add_library(vi_context_menu SHARED ${CORE} src/main.cpp)
target_link_libraries(vi_context_menu PRIVATE imgui d3d11 dxgi dcomp dwmapi user32 gdi32 shell32)
target_compile_definitions(vi_context_menu PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# Draws the interface without the game: pictures of it, to look at the design.
add_executable(ui_shot ${CORE} src/shot.cpp)
target_link_libraries(ui_shot PRIVATE imgui d3d11 dxgi dcomp dwmapi user32 gdi32 shell32)
target_compile_definitions(ui_shot PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_include_directories(ui_shot PRIVATE third_party)
target_compile_definitions(ui_shot PRIVATE VI_WITH_SHOT)

if(MSVC)
  foreach(t vi_context_menu ui_shot imgui)
    target_compile_options(${t} PRIVATE /O2 /GL /utf-8 /W3 /permissive-)
    target_link_options(${t} PRIVATE /LTCG)
  endforeach()
endif()
