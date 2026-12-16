// Draws the interface into pictures, without the game: ui_shot.exe <folder>
#include "bridge.hpp"
#include "imgui.h"
#include "render.hpp"
#include "ui.hpp"
#include <filesystem>

namespace {
ImVec2 g_mouse{-1, -1};
void script(int, int, int) {
    ImGuiIO& io = ImGui::GetIO();
    if (g_mouse.x >= 0) io.AddMousePosEvent(g_mouse.x, g_mouse.y);
}
}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path out = argc > 1 ? argv[1] : ".";
    std::filesystem::create_directories(out);
    Snapshot s;
    s.in_game = true;
    s.health = 72;
    s.max_health = 100;
    bridge::publish(s);
    bridge::say("Vehicle repaired");

    struct Scene { const char* name; int page; bool context; bool panel; ImVec2 mouse; };
    const Scene scenes[] = {
        {"panel_player", 0, false, true, {640, 330}},
        {"panel_world", 2, false, true, {1010, 440}},
        {"panel_visuals", 4, false, true, {980, 380}},
        {"panel_settings", 5, false, true, {1060, 360}},
        {"context", 0, true, false, {1100, 470}},
    };
    for (const Scene& scene : scenes) {
        ui::preview(scene.page, scene.context, scene.panel);
        g_mouse = scene.mouse;
        auto path = (out / (std::string(scene.name) + ".png")).wstring();
        if (!render::shoot(path, 1920, 1080, 90, script)) return 1;
        printf("%s\n", scene.name);
    }
    return 0;
}
