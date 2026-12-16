// What is drawn over the game world: ESP, radar, speedometer, compass, crosshair. Pure drawing from a snapshot.
#pragma once
#include "bridge.hpp"
#include "imgui.h"

namespace overlay {
void draw(ImVec2 size, const Snapshot& s, bool menu_has_mouse);
// Is something to draw (so a frame is worth it)?
bool active();
}  // namespace overlay
