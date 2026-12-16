// The interface: the settings window (F2), the context menu, the messages.
#pragma once
#include "bridge.hpp"
#include "imgui.h"

namespace ui {
void set_fonts(ImFont* body, ImFont* title);
void init_style();
// One frame of ImGui calls, between NewFrame and Render.
void draw(ImVec2 size, const Snapshot& game);
// Is there anything on screen (or fading), so a frame is worth drawing?
bool wants_frame();
bool panel_open();
// For the pictures: put the interface in a state without the keyboard.
void preview(int page, bool context, bool panel);
}  // namespace ui
