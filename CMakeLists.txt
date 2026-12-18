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

set(GENERATED ${CMAKE_BINARY_DIR}/embedded.cpp)
add_custom_command(OUTPUT ${GENERATED}
  COMMAND ${CMAKE_COMMAND} -DOUT=${GENERATED} "-DFILES=vehicles=${CMAKE_SOURCE_DIR}/data/vehicles.txt;peds=${CMAKE_SOURCE_DIR}/data/peds.txt;sale_values=${CMAKE_SOURCE_DIR}/data/sale_values.txt;weapons=${CMAKE_SOURCE_DIR}/data/weapons.txt;wardrobe=${CMAKE_SOURCE_DIR}/data/wardrobe.txt;inter_regular=${CMAKE_SOURCE_DIR}/data/fonts/Inter-Regular.ttf;inter_semibold=${CMAKE_SOURCE_DIR}/data/fonts/Inter-SemiBold.ttf" -P ${CMAKE_SOURCE_DIR}/cmake_embed.cmake
  DEPENDS ${CMAKE_SOURCE_DIR}/data/weapons.txt ${CMAKE_SOURCE_DIR}/data/wardrobe.txt ${CMAKE_SOURCE_DIR}/data/vehicles.txt ${CMAKE_SOURCE_DIR}/data/peds.txt ${CMAKE_SOURCE_DIR}/data/sale_values.txt ${CMAKE_SOURCE_DIR}/data/fonts/Inter-Regular.ttf ${CMAKE_SOURCE_DIR}/data/fonts/Inter-SemiBold.ttf ${CMAKE_SOURCE_DIR}/cmake_embed.cmake)

set(CORE
  ${GENERATED}
  src/data.cpp
  src/mem.cpp
  src/arsenal.cpp
  src/wardrobe.cpp
  src/chaos.cpp
  src/settings.cpp
  src/scan.cpp
  src/trainer.cpp
  src/features.cpp
  src/overlay.cpp
  src/pages.cpp
  src/fonts.cpp
  src/game.cpp
  src/menu.cpp
  src/log.cpp
  src/vicehook.cpp
  src/bridge.cpp
  src/input.cpp
  src/rawinput.cpp
  src/render.cpp
  src/widgets.cpp
  src/ui.cpp)

# The menu, injected into the game. Same name as the Rust version: the launcher injects either.
include_directories(src)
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

# The launcher: a small window that injects, ejects, installs and updates the menu.
set(VI_VERSION "0.4.0" CACHE STRING "Version of the menu and the launcher")
add_executable(VIContextMenuLauncher WIN32 launcher/launcher.cpp src/log.cpp src/widgets.cpp src/fonts.cpp ${GENERATED})
target_include_directories(VIContextMenuLauncher PRIVATE src)
target_link_libraries(VIContextMenuLauncher PRIVATE imgui d3d11 dxgi dwmapi user32 gdi32 shell32)
target_compile_definitions(VIContextMenuLauncher PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE "VI_VERSION=\"${VI_VERSION}\"")
if(MSVC)
  target_compile_options(VIContextMenuLauncher PRIVATE /O2 /GL /utf-8 /W3 /permissive-)
  target_link_options(VIContextMenuLauncher PRIVATE /LTCG)
endif()
