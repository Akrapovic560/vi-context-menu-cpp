// Draws the interface into pictures, without the game: ui_shot.exe <folder>
#include "bridge.hpp"
#include "settings.hpp"
#include "imgui.h"
#include "render.hpp"
#include "ui.hpp"
#include "arsenal.hpp"
#include "wardrobe.hpp"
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
    s.view = {{0, 0, 2.0f}, 0, 0, 50.0f, 16.0f / 9.0f, true};
    s.position = {0, 0, 1.0f};
    s.speed = 96;
    // A few people and cars ahead of the camera, with standing skeletons.
    static const float rig[17][3] = {{0, 0, .75f}, {0, 0, .6f}, {0, 0, .45f}, {0, 0, .25f}, {0, 0, .05f}, {-.2f, 0, .55f}, {-.3f, 0, .35f}, {-.32f, 0, .15f},
                                     {.2f, 0, .55f}, {.3f, 0, .35f}, {.32f, 0, .15f}, {-.1f, 0, -.05f}, {-.1f, 0, -.45f}, {-.1f, 0, -.85f}, {.1f, 0, -.05f},
                                     {.1f, 0, -.45f}, {.1f, 0, -.85f}};
    const float spots[5][3] = {{-3.0f, 14, 1.0f}, {2.0f, 20, 1.0f}, {7.0f, 28, 1.0f}, {-9.0f, 33, 1.0f}, {4.0f, 12, 1.0f}};
    for (int k = 0; k < 5; ++k) {
        NearPed p;
        p.pos = {spots[k][0], spots[k][1], spots[k][2]};
        p.distance = spots[k][1];
        p.health = k == 3 ? 0.0f : 40.0f + 12 * k;
        p.max_health = 100;
        p.dead = k == 3;
        p.armed = k == 1;
        p.has_bones = true;
        for (int b = 0; b < 17; ++b) {
            p.bone_ok[b] = true;
            p.bone[b] = {p.pos.x + rig[b][0], p.pos.y, p.pos.z + rig[b][2]};
        }
        s.peds.push_back(p);
    }
    NearCar car;
    car.pos = {-8.0f, 24, 0.7f};
    car.forward = {0, 1, 0};
    car.distance = 24;
    car.name = "Sultan RS";
    car.price = 18200;
    s.cars.push_back(car);
    car.pos = {10.0f, 36, 0.7f};
    car.locked = true;
    car.name = "Vapid Dominator";
    car.price = 24000;
    car.distance = 36;
    s.cars.push_back(car);
    arsenal::demo();
    wardrobe::demo();
    bridge::publish(s);
    Options& o = g_options;
    o.esp_peds = o.esp_bones = o.esp_vehicles = o.radar = o.speedometer = o.compass = o.coords = o.fps = o.crosshair = true;
    bridge::say("Vehicle repaired");

    struct Scene { const char* name; int page; bool context; bool panel; ImVec2 mouse; };
    const Scene scenes[] = {
        {"panel_player", 0, false, true, {640, 330}},
        {"panel_world", 6, false, true, {1010, 440}},
        {"panel_visuals", 7, false, true, {980, 380}},
        {"panel_garage", 2, false, true, {1010, 420}},
        {"panel_nearby", 9, false, true, {1010, 420}},
        {"panel_settings", 10, false, true, {1060, 360}},
        {"panel_arsenal", 3, false, true, {1010, 520}},
        {"panel_character", 4, false, true, {1010, 520}},
        {"panel_chaos", 5, false, true, {1010, 520}},
        {"overlay", 0, false, false, {-1, -1}},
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
