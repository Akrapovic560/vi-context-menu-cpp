// The look of the interface: widgets with animations (everything eases towards where it is going, whatever the frame rate).
#pragma once
#include "imgui.h"

namespace w {
extern ImVec4 accent;   // the colour of the moment (eases between accents)
extern float scale;     // 1.0 at 1080 pixels high

inline float S(float v) { return v * scale; }
inline ImU32 U32(ImVec4 c, float alpha = 1.0f) { c.w *= alpha; return ImGui::ColorConvertFloat4ToU32(c); }
inline ImVec4 mix(ImVec4 a, ImVec4 b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

// A value that eases towards `target`; `speed` is how fast (per second). Kept per widget.
float Anim(ImGuiID id, float target, float speed = 16.0f);

bool Toggle(const char* label, bool* value, const char* hint = nullptr);
bool Slider(const char* label, float* value, float low, float high, const char* format = "%.0f", float step = 0.0f);
bool Button(const char* label, ImVec2 size = ImVec2(0, 0), bool primary = false);
// A line of a menu: highlight on hover, a chevron when it opens something. True when clicked.
bool Row(const char* label, float width, bool arrow = false, bool danger = false, const char* value = nullptr);
bool Segmented(const char* label, int* value, const char* const* names, int count);
bool Tab(const char* label, bool selected);
void Section(const char* text);
// A row of pills, one of which is picked now and then: the index picked, else -1.
int Chips(const char* label, const char* const* names, int count, int selected = -1);
// A line that does something when clicked.
bool ActionRow(const char* label, const char* hint = nullptr);
// A rounded text field. True when the text changed.
bool Input(const char* id, const char* hint, char* buffer, size_t size, float width);
bool Swatches(const char* label, int* value, const ImVec4* colors, int count);
// Thin bar with a smooth fill (health).
void Bar(float fraction, ImVec2 size, ImVec4 color);

// The arrow that stands for the mouse while the menu holds it.
void DrawCursor(ImDrawList* list, ImVec2 at, float scale);
}  // namespace w
