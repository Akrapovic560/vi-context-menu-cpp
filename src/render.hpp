// Draws the interface with Dear ImGui and Direct3D 11. Two ways out: a transparent window over the game, or a picture
// (to look at the design without the game).
#pragma once
#include "common.hpp"
#include <string>

namespace render {
// A window over the game, drawn on its own thread at the screen's refresh rate.
bool start();
void stop();

// A picture instead of a window: runs `frames` frames of 1/60 s at this size, then writes a PNG.
// `script(frame, width, height)` may feed the mouse (through ImGui's IO) before each frame.
using Script = void (*)(int frame, int width, int height);
bool shoot(const std::wstring& path, int width, int height, int frames, Script script);
}  // namespace render
