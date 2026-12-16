// What the player can switch. Written by the interface, read by the script thread: plain values, one at a time.
// Every field is listed in settings.cpp, which saves and loads them.
#pragma once

struct Options {
    // Player
    bool god = false, no_ragdoll = false, invisible = false, fast_run = false, frozen = false, noclip = false;
    bool never_wanted = false, police_blind = false, ignored = false, no_cops = false, infinite_ammo = false;
    float noclip_speed = 0.75f, run_rate = 1.15f, opacity = 255, stars = 3;
    // Vehicle
    bool tough_vehicle = false, tough_tyres = false, auto_repair = false, stuck_on_bike = false, no_car_gravity = false, enter_spawned = true;
    float boost = 60;
    // World
    bool no_traffic = false, no_peds = false, panic = false, frozen_clock = false;
    float hour = 12, game_speed = 1.0f, wind = 0;
    int gravity = 0;  // 0 normal, 1 low, 2 very low, 3 none
    // Visuals
    bool esp_peds = false, esp_vehicles = false, esp_bones = false, esp_names = true, esp_dead = true, esp_health = true, esp_lines = false;
    float esp_range = 100.0f;
    bool radar = false, speedometer = false, compass = false, coords = false, fps = false, crosshair = false;
    float radar_range = 80.0f, radar_size = 190.0f, crosshair_size = 9.0f;
    // Menu
    int language = 0, accent = 0, context_key = 0;
    float sensitivity = 1.0f, ui_scale = 1.0f, panel_opacity = 0.93f;
    float range = 100.0f;  // how far the context menu aims, metres
    bool slow_motion = false, info_card = true, ctx_peds = true, ctx_vehicles = true, ctx_objects = true, ctx_world = true, ctx_self = true;
    bool check_updates_hint = true;
};

inline Options g_options;

namespace settings {
void load();                 // at start
void save_if_changed();      // cheap: called every second or so
void reset();                // back to the defaults
}  // namespace settings
