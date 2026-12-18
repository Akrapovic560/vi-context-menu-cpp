#include "features.hpp"
#include "data.hpp"
#include "arsenal.hpp"
#include "chaos.hpp"
#include "game.hpp"
#include "natives.hpp"
#include "settings.hpp"
#include "widgets.hpp"
#include <algorithm>
#include <cctype>

namespace features {
using namespace nat;

namespace {
using Feat = Feature;

Feat toggle(const char* page, const char* section, const char* label, bool* flag, const char* hint = nullptr) {
    Feat f;
    f.kind = Feat::Toggle;
    f.page = page; f.section = section; f.label = label; f.flag = flag; f.hint = hint;
    return f;
}

Feat slider(const char* page, const char* section, const char* label, float* v, float lo, float hi, const char* fmt, float step = 0) {
    Feat f;
    f.kind = Feat::Slider;
    f.page = page; f.section = section; f.label = label; f.number = v; f.low = lo; f.high = hi; f.format = fmt; f.step = step;
    return f;
}

Feat choice(const char* page, const char* section, const char* label, int* index, std::vector<const char*> names) {
    Feat f;
    f.kind = Feat::Choice;
    f.page = page; f.section = section; f.label = label; f.index = index; f.names = std::move(names);
    return f;
}

Feat chips(const char* page, const char* section, const char* label, std::vector<const char*> names, std::function<void(int, const ViceHook&)> pick) {
    Feat f;
    f.kind = Feat::Chips;
    f.page = page; f.section = section; f.label = label; f.names = std::move(names); f.pick = std::move(pick);
    return f;
}

Feat action(const char* page, const char* section, const char* label, std::function<void(const ViceHook&)> run, const char* hint = nullptr) {
    Feat f;
    f.kind = Feat::Action;
    f.page = page; f.section = section; f.label = label; f.run = std::move(run); f.hint = hint;
    return f;
}

// An action that needs the player to be in a vehicle.
std::function<void(const ViceHook&)> in_car(std::function<void(const ViceHook&, Entity)> f) {
    return [f](const ViceHook& h) {
        Entity car = game::vehicle(h);
        if (car.none()) return bridge::say("Get in a vehicle first");
        f(h, car);
    };
}

std::vector<Feat> build() {
    Options& o = g_options;
    std::vector<Feat> v;
    auto add = [&](Feat f) { v.push_back(std::move(f)); };

    // ---- Player
    add(toggle("Player", "Body", "God mode", &o.god, "Nothing can hurt you"));
    add(toggle("Player", "Body", "Never fall", &o.no_ragdoll));
    add(toggle("Player", "Body", "Invisible", &o.invisible));
    add(toggle("Player", "Body", "Fast run", &o.fast_run));
    add(slider("Player", "Body", "Run speed", &o.run_rate, 1.0f, 1.5f, "%.2fx"));
    add(slider("Player", "Body", "Opacity", &o.opacity, 40, 255, "%.0f", 1));
    add(toggle("Player", "Body", "Freeze in place", &o.frozen));
    add(toggle("Player", "Body", "Infinite magazine", &o.infinite_ammo));
    add(action("Player", "Body", "Heal", [](const ViceHook& h) {
        game::restore_health(h, game::ped(h));
        bridge::say("Healed");
    }));
    add(action("Player", "Body", "Clean the blood", [](const ViceHook& h) { h.call(CLEAR_PED_BLOOD_DAMAGE, {E(game::ped(h))}); bridge::say("Blood cleaned"); }));
    add(toggle("Player", "Flight", "Noclip", &o.noclip, "W A S D, Space up, C down, Shift faster"));
    add(slider("Player", "Flight", "Noclip speed", &o.noclip_speed, 0.1f, 5.0f, "%.2f"));
    add(toggle("Player", "Police", "Never wanted", &o.never_wanted));
    add(toggle("Player", "Police", "Police are blind", &o.police_blind));
    add(toggle("Player", "Police", "Nobody sees me", &o.ignored));
    add(toggle("Player", "Police", "No police", &o.no_cops));
    add(slider("Player", "Police", "Stars", &o.stars, 1, 5, "%.0f", 1));
    add(action("Player", "Police", "Clear the stars", [](const ViceHook& h) { h.call(CLEAR_PLAYER_WANTED_LEVEL, {E(game::ped(h))}); bridge::say("Stars cleared"); }));

    // ---- Vehicle
    add(toggle("Vehicle", "Durability", "Tough vehicle", &o.tough_vehicle));
    add(toggle("Vehicle", "Durability", "Tough tyres", &o.tough_tyres));
    add(toggle("Vehicle", "Durability", "Repair by itself", &o.auto_repair));
    add(toggle("Vehicle", "Handling", "Stay on the bike", &o.stuck_on_bike));
    add(toggle("Vehicle", "Handling", "No gravity on the vehicle", &o.no_car_gravity));
    add(slider("Vehicle", "Handling", "Boost", &o.boost, 20, 250, "%.0f km/h", 10));
    add(action("Vehicle", "Handling", "Boost now", in_car([](const ViceHook& h, Entity car) {
        h.call(SET_VEHICLE_FORWARD_SPEED, {E(car), F(g_options.boost / 3.6f), I(0)});
    })));
    add(action("Vehicle", "Handling", "Dead stop", in_car([](const ViceHook& h, Entity car) { h.call(SET_VEHICLE_FORWARD_SPEED, {E(car), F(0.0f), I(0)}); })));
    add(action("Vehicle", "Care", "Repair", in_car([](const ViceHook& h, Entity car) { h.call(SET_VEHICLE_FIXED, {E(car)}); bridge::say("Vehicle repaired"); })));
    add(action("Vehicle", "Care", "Set upright", in_car([](const ViceHook& h, Entity car) { h.call(SET_VEHICLE_ON_GROUND_PROPERLY, {E(car), I(0), I(0), I(0)}); })));
    add(action("Vehicle", "Care", "Wash", in_car([](const ViceHook& h, Entity car) { h.call(SET_VEHICLE_DIRT_LEVEL, {E(car), F(0.0f)}); })));
    add(action("Vehicle", "Care", "Make dirty", in_car([](const ViceHook& h, Entity car) { h.call(SET_VEHICLE_DIRT_LEVEL, {E(car), F(15.0f)}); })));
    add(chips("Vehicle", "Parts", "Engine", {"Start", "Stop"}, [](int i, const ViceHook& h) {
        Entity car = game::vehicle(h);
        if (car.none()) return bridge::say("Get in a vehicle first");
        h.call(SET_VEHICLE_ENGINE_ON, {E(car), I(i == 0 ? 1u : 0u), I(1), I(0)});
    }));
    add(chips("Vehicle", "Parts", "Lights", {"Auto", "Off", "On"}, [](int i, const ViceHook& h) {
        Entity car = game::vehicle(h);
        if (car.none()) return bridge::say("Get in a vehicle first");
        h.call(SET_VEHICLE_LIGHTS, {E(car), I(i == 0 ? 0u : i == 1 ? 1u : 2u)});
    }));
    add(chips("Vehicle", "Parts", "Doors", {"Open all", "Close all", "Lock", "Unlock"}, [](int i, const ViceHook& h) {
        Entity car = game::vehicle(h);
        if (car.none()) return bridge::say("Get in a vehicle first");
        if (i == 0) for (int d = 0; d < 6; ++d) h.call(SET_VEHICLE_DOOR_OPEN, {E(car), I(d), I(0), I(0)});
        if (i == 1) h.call(SET_VEHICLE_DOORS_SHUT, {E(car), I(0)});
        if (i == 2) h.call(SET_VEHICLE_DOORS_LOCKED, {E(car), I(2)});
        if (i == 3) h.call(SET_VEHICLE_DOORS_LOCKED, {E(car), I(1)});
    }));
    add(toggle("Vehicle", "Garage", "Get in what I spawn", &o.enter_spawned));

    // ---- World
    add(toggle("World", "Crowd", "No traffic", &o.no_traffic));
    add(toggle("World", "Crowd", "Empty streets", &o.no_peds));
    add(toggle("World", "Crowd", "General panic", &o.panic));
    add(slider("World", "Time", "Hour", &o.hour, 0, 23, "%.0f h", 1));
    add(toggle("World", "Time", "Freeze the clock", &o.frozen_clock));
    add(chips("World", "Time", "Quick time", {"Dawn", "Morning", "Noon", "Sunset", "Night"}, [](int i, const ViceHook& h) {
        static const int hours[] = {6, 9, 12, 19, 23};
        g_options.hour = static_cast<float>(hours[i]);
        h.call(SET_CLOCK_TIME, {I(static_cast<uint64_t>(hours[i])), I(0), I(0), I(0)});
    }));
    add(chips("World", "Weather", "Weather", {"Game", "Clear", "Clouds", "Overcast", "Fog", "Rain", "Storm", "Hurricane"}, [](int i, const ViceHook& h) {
        static const char* const names[] = {"", "am_clear", "am_clouds", "am_overcast", "am_fog", "am_rain", "am_thunder_storm", "am_hurricane"};
        if (i == 0) h.call(CLEAR_WEATHER_TYPE_PERSIST);
        else h.call(SET_WEATHER_TYPE, {I(data::joaat(names[i])), I(1), I(1), I(0), F(0.0f), I(2), I(0)});
        bridge::say("Weather changed");
    }));
    add(slider("World", "Physics", "Game speed", &o.game_speed, 0.1f, 1.0f, "%.2fx"));
    add(choice("World", "Physics", "Gravity", &o.gravity, {"Normal", "Low", "Very low", "None"}));
    add(slider("World", "Physics", "Wind", &o.wind, 0, 12, "%.0f", 1));

    // ---- Visuals
    add(toggle("Visuals", "ESP", "Characters", &o.esp_peds, "Corner box, health, distance"));
    add(toggle("Visuals", "ESP", "Skeletons", &o.esp_bones));
    add(toggle("Visuals", "ESP", "Vehicles", &o.esp_vehicles, "3D box, name and price"));
    add(toggle("Visuals", "ESP", "Names and distance", &o.esp_names));
    add(toggle("Visuals", "ESP", "Health bars", &o.esp_health));
    add(toggle("Visuals", "ESP", "Show the dead", &o.esp_dead));
    add(toggle("Visuals", "ESP", "Lines to the feet", &o.esp_lines));
    add(slider("Visuals", "ESP", "Range", &o.esp_range, 20, 300, "%.0f m", 10));
    add(toggle("Visuals", "Radar", "Radar", &o.radar, "Characters and vehicles around you"));
    add(slider("Visuals", "Radar", "Radar range", &o.radar_range, 30, 250, "%.0f m", 10));
    add(slider("Visuals", "Radar", "Radar size", &o.radar_size, 120, 300, "%.0f", 10));
    add(toggle("Visuals", "HUD", "Speedometer", &o.speedometer));
    add(toggle("Visuals", "HUD", "Compass", &o.compass));
    add(toggle("Visuals", "HUD", "Coordinates", &o.coords));
    add(toggle("Visuals", "HUD", "Frame rate", &o.fps));
    add(toggle("Visuals", "Crosshair", "Crosshair", &o.crosshair));
    add(slider("Visuals", "Crosshair", "Crosshair size", &o.crosshair_size, 3, 24, "%.0f", 1));

    // ---- Teleport
    add(action("Teleport", "Go", "To the waypoint", [](const ViceHook& h) {
        Vec3 at;
        if (!game::waypoint(h, &at)) return bridge::say("Put a waypoint on the map");
        game::travel(h, at.x, at.y);
    }));
    add(action("Teleport", "Go", "Back", [](const ViceHook& h) {
        if (!game::has_last) return bridge::say("No previous position");
        game::jump_to(h, game::last_position);
    }));
    add(chips("Teleport", "Jump", "Forward", {"5 m", "15 m", "50 m", "200 m"}, [](int i, const ViceHook& h) {
        static const float metres[] = {5, 15, 50, 200};
        Entity e = game::body(h);
        Vec3 at = game::position(h, e), way = game::forward_vector(h, e);
        game::last_position = at;
        game::has_last = true;
        game::place(h, e, {at.x + way.x * metres[i], at.y + way.y * metres[i], at.z + 0.5f});
    }));
    add(chips("Teleport", "Jump", "Up", {"10 m", "50 m", "200 m"}, [](int i, const ViceHook& h) {
        static const float metres[] = {10, 50, 200};
        Entity e = game::body(h);
        Vec3 at = game::position(h, e);
        game::place(h, e, {at.x, at.y, at.z + metres[i]});
    }));
    add(chips("Teleport", "Places", "Save here", {"Slot 1", "Slot 2", "Slot 3"}, [](int i, const ViceHook& h) {
        game::spots[i] = game::position(h, game::ped(h));
        game::spot_set[i] = true;
        bridge::say("Position saved: " + std::to_string(i + 1));
    }));
    add(chips("Teleport", "Places", "Go to", {"Slot 1", "Slot 2", "Slot 3"}, [](int i, const ViceHook& h) {
        if (!game::spot_set[i]) return bridge::say("Empty slot");
        game::jump_to(h, game::spots[i]);
    }));

    // ---- Settings
    Feat accents;
    accents.kind = Feat::Swatches;
    accents.page = "Settings"; accents.section = "Look"; accents.label = "Accent colour"; accents.index = &o.accent;
    add(accents);
    add(slider("Settings", "Look", "Interface size", &o.ui_scale, 0.75f, 1.4f, "%.2fx"));
    add(slider("Settings", "Look", "Window opacity", &o.panel_opacity, 0.6f, 1.0f, "%.2f"));
    add(choice("Settings", "Context menu", "Hold to open", &o.context_key, {"Ctrl", "Alt", "Wheel"}));
    add(slider("Settings", "Context menu", "Pointer speed", &o.sensitivity, 0.5f, 2.0f, "%.2fx"));
    add(slider("Settings", "Context menu", "Aiming range", &o.range, 25, 300, "%.0f m", 5));
    add(toggle("Settings", "Context menu", "Slow motion while open", &o.slow_motion));
    add(toggle("Settings", "Context menu", "Information card", &o.info_card));
    add(toggle("Settings", "Opens on", "Myself", &o.ctx_self));
    add(toggle("Settings", "Opens on", "Characters", &o.ctx_peds));
    add(toggle("Settings", "Opens on", "Vehicles", &o.ctx_vehicles));
    add(toggle("Settings", "Opens on", "Objects", &o.ctx_objects));
    add(toggle("Settings", "Opens on", "The ground", &o.ctx_world));

    // ---- Player, more
    add(toggle("Player", "Stamina and health", "Endless stamina", &chaos::on.stamina));
    add(toggle("Player", "Stamina and health", "Special ability always full", &chaos::on.special));
    add(toggle("Player", "Stamina and health", "Fast health regeneration", &chaos::on.regen));
    add(toggle("Player", "Stamina and health", "Endless breath underwater", &chaos::on.lungs));
    add(toggle("Player", "Jump", "Super jump", &chaos::on.super_jump, "Press J on foot"));
    add(slider("Player", "Jump", "Jump and nitro power", &chaos::on.power, 0.5f, 3.0f, "%.1fx"));
    add(chips("Player", "Cash", "Add to the wallet (20 000 at most)", {"+ 1 000 $", "+ 5 000 $", "+ 10 000 $", "Fill the wallet"}, [](int i, const ViceHook& h) {
        static const int amounts[] = {1000, 5000, 10000, -1};
        arsenal::add_cash(h, amounts[i]);
    }));

    // ---- Vehicle, more
    add(toggle("Vehicle", "Driving tricks", "Nitro", &chaos::on.nitro, "Hold N"));
    add(toggle("Vehicle", "Driving tricks", "Car jump", &chaos::on.jump, "Press J in a vehicle"));
    add(toggle("Vehicle", "Driving tricks", "Instant stop", &chaos::on.stop, "Hold X"));
    add(toggle("Vehicle", "Driving tricks", "Explosive trail", &chaos::on.trail, "Small blasts behind you"));
    add(chips("Vehicle", "Look", "Dirt", {"Spotless", "A little", "Dirty", "Filthy"}, [](int i, const ViceHook& h) {
        Entity car = game::vehicle(h);
        if (car.none()) return bridge::say("Get in a vehicle first");
        static const float levels[] = {0, 5, 10, 15};
        h.call(SET_VEHICLE_DIRT_LEVEL, {E(car), F(levels[i])});
    }));
    add(action("Vehicle", "Look", "Sound the alarm", in_car([](const ViceHook& h, Entity car) { h.call(SET_VEHICLE_ALARM, {E(car), I(1)}); })));
    add(chips("Vehicle", "Look", "Doors", {"Unlock", "Lock", "Lock for everyone else"}, [](int i, const ViceHook& h) {
        Entity car = game::vehicle(h);
        if (car.none()) return bridge::say("Get in a vehicle first");
        static const int modes[] = {1, 2, 4};
        h.call(SET_VEHICLE_DOORS_LOCKED, {E(car), I(modes[i])});
    }));

    // ---- Arsenal
    add(toggle("Arsenal", "What your shots do", "Instant kill", &arsenal::shots.kill));
    add(toggle("Arsenal", "What your shots do", "Aimbot", &arsenal::shots.aimbot, "Headshots on whoever is near the crosshair"));
    add(toggle("Arsenal", "What your shots do", "Rapid fire", &arsenal::shots.rapid, "Hold the button down"));
    add(toggle("Arsenal", "What your shots do", "Bullets are cars", &arsenal::shots.cars, "A vehicle leaves the barrel"));
    add(choice("Arsenal", "What your shots do", "Explosive bullets", &arsenal::shots.explosion, {"Off", "Small", "Big"}));
    add(choice("Arsenal", "What your shots do", "Damage", &arsenal::shots.damage, {"x1", "x2", "x5", "x10"}));
    add(chips("Arsenal", "Loadouts", "Save what I carry", {"Slot 1", "Slot 2", "Slot 3"}, [](int i, const ViceHook& h) { arsenal::save_loadout(h, i); }));
    add(chips("Arsenal", "Loadouts", "Equip a loadout", {"Slot 1", "Slot 2", "Slot 3"}, [](int i, const ViceHook& h) { arsenal::load_loadout(h, i); }));
    add(action("Arsenal", "Weapons", "Refill ammunition", [](const ViceHook& h) { arsenal::refill_ammo(h); }));
    add(action("Arsenal", "Weapons", "Drop my weapon", [](const ViceHook& h) { arsenal::drop_current(h); }));
    add(action("Arsenal", "Weapons", "Give every weapon", [](const ViceHook& h) { arsenal::give_all(h); }, "One by one: it takes a minute"));

    // ---- Chaos
    add(slider("Chaos", "Reach", "How far it reaches", &chaos::on.radius, 15, 150, "%.0f m", 5));
    add(toggle("Chaos", "Around you, all the time", "Magnet: vehicles come to you", &chaos::on.magnet));
    add(toggle("Chaos", "Around you, all the time", "Tornado", &chaos::on.tornado, "Characters and vehicles spin around you"));
    add(toggle("Chaos", "Around you, all the time", "Moon cars", &chaos::on.moon_cars, "Vehicles lose their weight"));
    add(toggle("Chaos", "Around you, all the time", "Traffic mayhem", &chaos::on.traffic_mayhem, "Drivers floor it"));
    add(chips("Chaos", "Crowd", "Everyone around you", {"Hands up", "Flee", "Attack me", "Follow me", "Calm down", "Kill", "Heal"}, [](int i, const ViceHook& h) { chaos::everyone(h, i); }));
    add(chips("Chaos", "Sky", "Rain of cars", {"5 cars", "15 cars", "40 cars"}, [](int i, const ViceHook& h) { static const int n[] = {5, 15, 40}; chaos::car_rain(h, n[i]); }));
    add(action("Chaos", "Sky", "Fireworks", [](const ViceHook& h) { chaos::fireworks(h); }));
    add(action("Chaos", "Sky", "Send everything around you up", [](const ViceHook& h) { chaos::launch_everything(h); }));
    add(action("Chaos", "Sky", "Launch me", [](const ViceHook& h) { chaos::launch_me(h); }));
    add(action("Chaos", "Boom", "Blow up the vehicles around", [](const ViceHook& h) { chaos::explode_cars(h); }));
    add(action("Chaos", "Boom", "Blow up the characters around", [](const ViceHook& h) { chaos::explode_peds(h); }));
    add(action("Chaos", "Clean up", "Remove the vehicles around", [](const ViceHook& h) { chaos::delete_cars(h); }));
    add(action("Chaos", "Clean up", "Remove the characters around", [](const ViceHook& h) { chaos::delete_peds(h); }));

    add(action("Settings", "Reset", "Reset every setting", [](const ViceHook&) { settings::reset(); bridge::say("Settings reset"); }, "Switches off everything and restores the defaults"));
    return v;
}

const ImVec4 kAccentColors[5] = {
    ImVec4(0x4F / 255.f, 0xD1 / 255.f, 0xC5 / 255.f, 1), ImVec4(0x22 / 255.f, 0xE0 / 255.f, 0x5A / 255.f, 1),
    ImVec4(1.0f, 0x6F / 255.f, 0xB5 / 255.f, 1),         ImVec4(1.0f, 0x9F / 255.f, 0x43 / 255.f, 1),
    ImVec4(0x5B / 255.f, 0x9D / 255.f, 0xFF / 255.f, 1),
};

void draw_one(const Feature& f) {
    switch (f.kind) {
    case Feature::Toggle: w::Toggle(f.label, f.flag, f.hint); break;
    case Feature::Slider: w::Slider(f.label, f.number, f.low, f.high, f.format, f.step); break;
    case Feature::Choice: w::Segmented(f.label, f.index, f.names.data(), static_cast<int>(f.names.size())); break;
    case Feature::Swatches: w::Swatches(f.label, f.index, kAccentColors, 5); break;
    case Feature::Chips: {
        int picked = w::Chips(f.label, f.names.data(), static_cast<int>(f.names.size()));
        if (picked >= 0) {
            auto pick = f.pick;
            bridge::post([pick, picked](const ViceHook& h) { pick(picked, h); });
        }
        break;
    }
    case Feature::Action:
        if (w::ActionRow(f.label, f.hint)) {
            auto run = f.run;
            bridge::post([run](const ViceHook& h) { run(h); });
        }
        break;
    }
}

bool contains(const std::string& text, const std::string& needle) {
    auto lower = [](std::string s) { for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; };
    return lower(text).find(lower(needle)) != std::string::npos;
}
}  // namespace

const std::vector<Feature>& all() {
    static const std::vector<Feature> list = build();
    return list;
}

const std::vector<const char*>& pages() {
    static const std::vector<const char*> list = {"Player", "Vehicle", "Arsenal", "Chaos", "World", "Visuals", "Teleport", "Settings"};
    return list;
}

void draw_page(const char* page) {
    const char* section = nullptr;
    for (const Feature& f : all()) {
        if (strcmp(f.page, page) != 0) continue;
        if (!section || strcmp(section, f.section) != 0) {
            section = f.section;
            w::Section(section);
        }
        draw_one(f);
    }
}

void draw_matches(const char* query) {
    int found = 0;
    for (const Feature& f : all()) {
        if (!(contains(f.label, query) || contains(f.section, query) || contains(f.page, query) || (f.hint && contains(f.hint, query)))) continue;
        if (found++ == 0) w::Section("Results");
        std::string where = std::string(f.page) + "  /  " + f.section;
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.48f, 0.52f, 0.58f, 1));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w::S(12));
        ImGui::TextUnformatted(where.c_str());
        ImGui::PopStyleColor();
        draw_one(f);
    }
    if (!found) {
        ImGui::Dummy(ImVec2(0, w::S(30)));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.52f, 0.56f, 0.62f, 1));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w::S(12));
        ImGui::TextUnformatted("Nothing matches.");
        ImGui::PopStyleColor();
    }
}
}  // namespace features
