#include "menu.hpp"
#include "data.hpp"
#include "game.hpp"
#include "natives.hpp"
#include "settings.hpp"
#include <cmath>
#include <fstream>

namespace menu {
using namespace nat;

namespace {
Item act(std::string label, Run run, bool danger = false) {
    Item i;
    i.label = std::move(label);
    i.run = std::move(run);
    i.danger = danger;
    return i;
}

Item open(std::string label, std::vector<Item> children) {
    Item i;
    i.label = std::move(label);
    i.children = std::move(children);
    return i;
}

Item section(std::string label) {
    Item i;
    i.label = std::move(label);
    i.section = true;
    return i;
}

// A game function applied to the target, with these arguments after it.
Item call(std::string label, uint64_t id, std::vector<Arg> rest = {}) {
    return act(std::move(label), [id, rest](const Target& t, const ViceHook& h) {
        std::vector<Arg> args{E(t.entity)};
        args.insert(args.end(), rest.begin(), rest.end());
        h.call(id, args);
    });
}

Item on_player(std::string label, std::function<void(const ViceHook&)> f) {
    return act(std::move(label), [f](const Target&, const ViceHook& h) { f(h); });
}

constexpr float kQuarterTurn = 0.78539816f;

using game::travel;
using game::jump_to;
Vec3 (&g_spots)[3] = game::spots;
bool (&g_spot_set)[3] = game::spot_set;
Vec3& g_last = game::last_position;
bool& g_has_last = game::has_last;

// ---- menus ----------------------------------------------------------------------------------------

std::vector<Item> behaviour() {
    return {
        call("Hands up", TASK_HANDS_UP, {I(10000), E({}), I(static_cast<uint64_t>(-1)), I(0)}),
        act("Follow me", [](const Target& t, const ViceHook& h) {
            h.call(TASK_FOLLOW, {E(t.entity), E(game::ped(h)), V({0, -1.5f, 0}), F(2.0f), I(static_cast<uint64_t>(-1)), F(0.75f),
                                 I(1), I(0), I(0), I(0), I(0)});
        }),
        call("Wander", TASK_WANDER, {F(10.0f), I(10)}),
        act("Attack me", [](const Target& t, const ViceHook& h) {
            h.call(TASK_COMBAT, {E(t.entity), E(game::ped(h)), I(0), I(0), I(0), I(0)});
        }),
        call("Stop what they do", CLEAR_PED_TASKS, {I(1), I(1)}),
        act("Get in with me", [](const Target& t, const ViceHook& h) {
            Entity car = game::vehicle(h);
            if (car.none()) return bridge::say("Get in a vehicle first");
            h.call(SET_PED_INTO_VEHICLE, {E(t.entity), E(car), I(0)});
        }),
        act("Make them get out", [](const Target& t, const ViceHook& h) {
            game::eject(h, t.entity, h.call(GET_VEHICLE_PED_IS_USING, {E(t.entity), I(0)}).entity());
        }),
    };
}

std::vector<Item> health_ped() {
    return {
        act("Heal", [](const Target& t, const ViceHook& h) { game::restore_health(h, t.entity); }),
        act("Kill", [](const Target& t, const ViceHook& h) { h.call(SET_ENTITY_HEALTH, {E(t.entity), I(0), E(game::ped(h)), I(0), I(0)}); }),
        call("Invincible", SET_ENTITY_INVINCIBLE, {I(1)}),
        call("Vulnerable", SET_ENTITY_INVINCIBLE, {I(0)}),
    };
}

std::vector<Item> look_ped() {
    return {
        call("Invisible", SET_ENTITY_VISIBLE, {I(0)}),
        call("Visible", SET_ENTITY_VISIBLE, {I(1)}),
        call("Transparent", SET_ENTITY_ALPHA, {I(100), I(0)}),
        call("Opaque", SET_ENTITY_ALPHA, {I(255), I(0)}),
    };
}

std::vector<Item> move_menu() {
    auto shift = [](const char* label, float ahead, float side, float up) {
        return act(label, [=](const Target& t, const ViceHook& h) {
            Entity me = game::ped(h);
            Vec3 way = game::forward_vector(h, me);
            Entity e = t.entity == me ? game::body(h) : t.entity;
            Vec3 at = game::position(h, e);
            game::place(h, e, {at.x + way.x * ahead + way.y * side, at.y + way.y * ahead - way.x * side, at.z + up});
        });
    };
    auto turn = [](const char* label, float angle) {
        return act(label, [=](const Target& t, const ViceHook& h) {
            h.call(SET_ENTITY_HEADING, {E(t.entity), F(game::heading(h, t.entity) + angle)});
        });
    };
    return {
        act("Bring in front of me", [](const Target& t, const ViceHook& h) {
            Entity me = game::ped(h);
            Vec3 at = game::position(h, me), way = game::forward_vector(h, me);
            game::place(h, t.entity, {at.x + way.x * 4, at.y + way.y * 4, at.z});
        }),
        act("Teleport me onto it", [](const Target& t, const ViceHook& h) {
            Vec3 at = game::position(h, t.entity);
            game::place(h, game::body(h), {at.x, at.y, at.z + 1.5f});
        }),
        shift("Move away 1 m", 1, 0, 0), shift("Come closer 1 m", -1, 0, 0), shift("Move right", 0, 1, 0), shift("Move left", 0, -1, 0),
        shift("Up 1 m", 0, 0, 1), shift("Down 1 m", 0, 0, -1), turn("Turn left", kQuarterTurn), turn("Turn right", -kQuarterTurn),
    };
}

std::vector<Item> physics_menu() {
    return {
        call("Freeze", FREEZE_ENTITY_POSITION, {I(1)}), call("Unfreeze", FREEZE_ENTITY_POSITION, {I(0)}),
        call("Launch in the air", SET_ENTITY_VELOCITY, {V({0, 0, 25})}),
        act("Push forward", [](const Target& t, const ViceHook& h) {
            Vec3 way = game::forward_vector(h, game::ped(h));
            h.call(SET_ENTITY_VELOCITY, {E(t.entity), V({way.x * 20, way.y * 20, 2})});
        }),
        act("Pull towards me", [](const Target& t, const ViceHook& h) {
            Vec3 way = game::forward_vector(h, game::ped(h));
            h.call(SET_ENTITY_VELOCITY, {E(t.entity), V({-way.x * 20, -way.y * 20, 2})});
        }),
        call("Walk through", SET_ENTITY_COLLISION, {I(0), I(1), I(0)}), call("Make solid", SET_ENTITY_COLLISION, {I(1), I(1), I(0)}),
    };
}

Item boom(const char* label, float size) {
    return act(label, [size](const Target& t, const ViceHook& h) { h.call(ADD_EXPLOSION, {V(t.at), I(2), F(size), I(1), I(0), F(1.0f)}); });
}

std::vector<Item> tools_menu() {
    return {
        boom("Explode", 3.0f), call("Invisible", SET_ENTITY_VISIBLE, {I(0)}), call("Visible", SET_ENTITY_VISIBLE, {I(1)}),
        call("Invincible", SET_ENTITY_INVINCIBLE, {I(1)}), call("Vulnerable", SET_ENTITY_INVINCIBLE, {I(0)}),
        act("Delete", [](const Target& t, const ViceHook& h) { game::delete_entity(h, t); }, true),
    };
}

Item note() {
    return act("Save these details", [](const Target& t, const ViceHook& h) {
        char base[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableA("APPDATA", base, MAX_PATH);
        std::string path = (n ? std::string(base) : std::string(".")) + "\\" + product::kFolder + "\\notes.txt";
        std::ofstream out(path, std::ios::app);
        out << "== " << game::title(t) << '\n';
        for (auto& line : game::details(h, t)) out << line << '\n';
        out << '\n';
        bridge::say("Saved to notes.txt");
    });
}

std::vector<Item> doors_menu() {
    static const char* const names[] = {"Front left door", "Front right door", "Rear left door", "Rear right door", "Hood", "Trunk"};
    std::vector<Item> list;
    for (int d = 0; d < 6; ++d)
        list.push_back(act(names[d], [d](const Target& t, const ViceHook& h) { h.call(SET_VEHICLE_DOOR_OPEN, {E(t.entity), I(d), I(0), I(0)}); }));
    list.push_back(act("Open all", [](const Target& t, const ViceHook& h) {
        for (int d = 0; d < 6; ++d) h.call(SET_VEHICLE_DOOR_OPEN, {E(t.entity), I(d), I(0), I(0)});
    }));
    list.push_back(call("Close all", SET_VEHICLE_DOORS_SHUT, {I(0)}));
    list.push_back(call("Lock", SET_VEHICLE_DOORS_LOCKED, {I(2)}));
    list.push_back(call("Unlock", SET_VEHICLE_DOORS_LOCKED, {I(1)}));
    return list;
}

std::vector<Item> engine_menu() {
    return {call("Start the engine", SET_VEHICLE_ENGINE_ON, {I(1), I(1), I(0)}), call("Stop the engine", SET_VEHICLE_ENGINE_ON, {I(0), I(1), I(0)}),
            call("Lights on", SET_VEHICLE_LIGHTS, {I(2)}), call("Lights off", SET_VEHICLE_LIGHTS, {I(1)}),
            call("Automatic lights", SET_VEHICLE_LIGHTS, {I(0)}), call("Set off the alarm", SET_VEHICLE_ALARM, {I(1)})};
}

std::vector<Item> condition_menu() {
    return {call("Repair", SET_VEHICLE_FIXED), call("Wash", SET_VEHICLE_DIRT_LEVEL, {F(0.0f)}), call("Make dirty", SET_VEHICLE_DIRT_LEVEL, {F(15.0f)}),
            call("Invincible", SET_ENTITY_INVINCIBLE, {I(1)}), call("Vulnerable", SET_ENTITY_INVINCIBLE, {I(0)}),
            call("Puncture-proof tyres", SET_VEHICLE_TYRES_CAN_BURST, {I(0)}), call("Normal tyres", SET_VEHICLE_TYRES_CAN_BURST, {I(1)})};
}

std::vector<Item> driving_menu() {
    return {call("Turbo", SET_VEHICLE_FORWARD_SPEED, {F(60.0f), I(0)}), call("Launch at 200", SET_VEHICLE_FORWARD_SPEED, {F(200.0f), I(0)}),
            call("Reverse", SET_VEHICLE_FORWARD_SPEED, {F(-30.0f), I(0)}), call("Dead stop", SET_VEHICLE_FORWARD_SPEED, {F(0.0f), I(0)}),
            call("Set upright", SET_VEHICLE_ON_GROUND_PROPERLY, {I(0), I(0), I(0)}),
            call("No gravity", SET_VEHICLE_GRAVITY, {I(0)}), call("Normal gravity", SET_VEHICLE_GRAVITY, {I(1)})};
}

std::vector<Item> explosions_menu() { return {boom("Small", 1.0f), boom("Medium", 5.0f), boom("Huge", 20.0f)}; }

std::vector<Item> time_menu() {
    auto hour = [](const char* label, int h24) {
        return on_player(label, [h24](const ViceHook& h) { h.call(SET_CLOCK_TIME, {I(h24), I(0), I(0), I(0)}); });
    };
    return {hour("Dawn (6 h)", 6), hour("Morning (9 h)", 9), hour("Noon", 12), hour("Afternoon (16 h)", 16), hour("Sunset (19 h)", 19), hour("Night (23 h)", 23)};
}

std::vector<Item> weather_menu() {
    auto weather = [](const char* label, const char* name) {
        uint32_t hash = data::joaat(name);
        return on_player(label, [hash](const ViceHook& h) {
            h.call(SET_WEATHER_TYPE, {I(hash), I(1), I(1), I(0), F(0.0f), I(2), I(0)});
            bridge::say("Weather changed");
        });
    };
    std::vector<Item> list;
    list.push_back(on_player("Game weather", [](const ViceHook& h) {
        h.call(CLEAR_WEATHER_TYPE_PERSIST);
        bridge::say("Game weather");
    }));
    for (auto [label, name] : std::initializer_list<std::pair<const char*, const char*>>{
             {"Clear sky", "am_clear"}, {"Cloudy", "am_clouds"}, {"Overcast", "am_overcast"}, {"Fog", "am_fog"},
             {"Rain", "am_rain"}, {"Thunderstorm", "am_thunder_storm"}, {"Hurricane", "am_hurricane"}})
        list.push_back(weather(label, name));
    return list;
}

std::vector<Item> travel_menu() {
    std::vector<Item> list;
    list.push_back(on_player("Go to the waypoint", [](const ViceHook& h) {
        if (!h.call(IS_WAYPOINT_ACTIVE).flag()) return bridge::say("Put a waypoint on the map");
        Vec3 at = h.call(GET_WAYPOINT_COORDS).vec3();
        travel(h, at.x, at.y);
    }));
    list.push_back(on_player("Go back", [](const ViceHook& h) {
        if (!g_has_last) return bridge::say("No previous position");
        jump_to(h, g_last);
    }));
    for (int s = 0; s < 3; ++s) {
        list.push_back(on_player("Save position " + std::to_string(s + 1), [s](const ViceHook& h) {
            g_spots[s] = game::position(h, game::ped(h));
            g_spot_set[s] = true;
            bridge::say("Position saved: " + std::to_string(s + 1));
        }));
    }
    for (int s = 0; s < 3; ++s) {
        list.push_back(on_player("Go to position " + std::to_string(s + 1), [s](const ViceHook& h) {
            if (!g_spot_set[s]) return bridge::say("Empty slot");
            jump_to(h, g_spots[s]);
        }));
    }
    return list;
}

std::vector<Item> movement_menu() {
    auto jump = [](const char* label, float metres) {
        return on_player(label, [metres](const ViceHook& h) {
            Entity e = game::body(h);
            Vec3 at = game::position(h, e), way = game::forward_vector(h, e);
            g_last = at;
            g_has_last = true;
            game::place(h, e, {at.x + way.x * metres, at.y + way.y * metres, at.z + 0.5f});
        });
    };
    auto rise = [](const char* label, float metres) {
        return on_player(label, [metres](const ViceHook& h) {
            Entity e = game::body(h);
            Vec3 at = game::position(h, e);
            game::place(h, e, {at.x, at.y, at.z + metres});
        });
    };
    return {jump("Forward 5 m", 5), jump("Forward 15 m", 15), jump("Forward 50 m", 50), jump("Forward 200 m", 200), rise("Up 10 m", 10), rise("Up 100 m", 100)};
}

std::vector<Item> police_menu() {
    auto stars = [](int n) {
        return on_player(std::to_string(n) + (n == 1 ? " star" : " stars"), [n](const ViceHook& h) {
            h.call(RAISE_PLAYER_WANTED_LEVEL, {E(game::ped(h)), I(n)});
        });
    };
    return {on_player("Clear the stars", [](const ViceHook& h) {
                h.call(CLEAR_PLAYER_WANTED_LEVEL, {E(game::ped(h))});
                bridge::say("Stars cleared");
            }), stars(1), stars(3), stars(5)};
}

std::vector<Item> my_car_menu() {
    return {call("Repair", SET_VEHICLE_FIXED), call("Turbo", SET_VEHICLE_FORWARD_SPEED, {F(60.0f), I(0)}),
            call("Dead stop", SET_VEHICLE_FORWARD_SPEED, {F(0.0f), I(0)}), call("Set upright", SET_VEHICLE_ON_GROUND_PROPERLY, {I(0), I(0), I(0)}),
            call("Wash", SET_VEHICLE_DIRT_LEVEL, {F(0.0f)}), call("Invincible", SET_ENTITY_INVINCIBLE, {I(1)}),
            call("Puncture-proof tyres", SET_VEHICLE_TYRES_CAN_BURST, {I(0)}), call("No gravity", SET_VEHICLE_GRAVITY, {I(0)})};
}

Item me_menu() {
    return open("Me", {
        on_player("Heal me", [](const ViceHook& h) {
            game::restore_health(h, game::ped(h));
            bridge::say("Healed");
        }),
        on_player("Clean the blood", [](const ViceHook& h) {
            h.call(CLEAR_PED_BLOOD_DAMAGE, {E(game::ped(h))});
            bridge::say("Blood cleaned");
        }),
        on_player("Clear the stars", [](const ViceHook& h) { h.call(CLEAR_PLAYER_WANTED_LEVEL, {E(game::ped(h))}); }),
        on_player("Go to the waypoint", [](const ViceHook& h) {
            if (!h.call(IS_WAYPOINT_ACTIVE).flag()) return bridge::say("Put a waypoint on the map");
            Vec3 at = h.call(GET_WAYPOINT_COORDS).vec3();
            travel(h, at.x, at.y);
        }),
    });
}
}  // namespace

std::vector<Item> build(const Target& t, bool in_vehicle) {
    std::vector<Item> list;
    auto common = [&] {
        list.push_back(open("Move", move_menu()));
        list.push_back(open("Physics", physics_menu()));
        list.push_back(open("Tools", tools_menu()));
        list.push_back(note());
    };
    switch (t.kind) {
    case Kind::Me:
        list.push_back(on_player("Heal me", [](const ViceHook& h) {
            game::restore_health(h, game::ped(h));
            bridge::say("Healed");
        }));
        list.push_back(on_player("Clean the blood", [](const ViceHook& h) { h.call(CLEAR_PED_BLOOD_DAMAGE, {E(game::ped(h))}); }));
        list.push_back(open("Movement", movement_menu()));
        list.push_back(open("Police", police_menu()));
        list.push_back(open("Travel", travel_menu()));
        list.push_back(open("Time", time_menu()));
        list.push_back(open("Weather", weather_menu()));
        if (in_vehicle) list.push_back(open("My vehicle", my_car_menu()));
        list.push_back(act("Settings (F2)", [](const Target&, const ViceHook&) { bridge::request_panel(); }));
        list.push_back(note());
        break;
    case Kind::Ped:
        if (t.dead) {
            list.push_back(act("Revive", [](const Target& tt, const ViceHook& h) { game::revive(h, tt.entity); }));
        } else {
            if (t.seated) list.push_back(act("Make them get out", [](const Target& tt, const ViceHook& h) {
                game::eject(h, tt.entity, h.call(GET_VEHICLE_PED_IS_USING, {E(tt.entity), I(0)}).entity());
            }));
            list.push_back(open("Behaviour", behaviour()));
            list.push_back(open("Health", health_ped()));
            list.push_back(open("Appearance", look_ped()));
        }
        if (t.dead && t.seated)
            list.push_back(act("Take the body out", [](const Target& tt, const ViceHook& h) {
                game::eject(h, tt.entity, h.call(GET_VEHICLE_PED_IS_USING, {E(tt.entity), I(0)}).entity());
            }));
        common();
        break;
    case Kind::Vehicle: {
        static const char* const parts[] = {"Front left door", "Front right door", "Rear left door", "Rear right door", "Hood", "Trunk"};
        list.push_back(section(parts[t.part]));
        int door = t.part;
        list.push_back(act(door == 4 ? "Open the hood" : door == 5 ? "Open the trunk" : "Open this door",
                           [door](const Target& tt, const ViceHook& h) { h.call(SET_VEHICLE_DOOR_OPEN, {E(tt.entity), I(door), I(0), I(0)}); }));
        list.push_back(act(door == 4 ? "Close the hood" : door == 5 ? "Close the trunk" : "Close this door",
                           [door](const Target& tt, const ViceHook& h) { h.call(SET_VEHICLE_DOOR_SHUT, {E(tt.entity), I(door), I(0)}); }));
        if (door < 4 && !t.mine)
            list.push_back(act("Pick the lock", [](const Target& tt, const ViceHook& h) {
                if (game::distance_to_player(h, tt.entity) > 4.0f) return bridge::say("Get closer to the vehicle");
                h.call(SET_VEHICLE_DOORS_LOCKED, {E(tt.entity), I(1)});
                bridge::say("Lock picked");
            }));
        list.push_back(section("The whole vehicle"));
        if (t.mine) {
            list.push_back(act("Get out", [](const Target& tt, const ViceHook& h) {
                h.call(TASK_LEAVE_VEHICLE, {E(game::ped(h)), E(tt.entity), I(0), E({}), I(0), I(0)});
            }));
            list.push_back(open("Me", me_menu().children));
        } else {
            list.push_back(act("Take the wheel", [](const Target& tt, const ViceHook& h) { game::take_wheel(h, tt.entity); }));
            list.push_back(act("Ride as passenger", [](const Target& tt, const ViceHook& h) {
                for (int seat = 0; seat < 4; ++seat)
                    if (h.call(IS_VEHICLE_SEAT_FREE, {E(tt.entity), I(seat)}).flag()) {
                        h.call(SET_PED_INTO_VEHICLE, {E(game::ped(h)), E(tt.entity), I(seat)});
                        return;
                    }
                bridge::say("No free passenger seat");
            }));
        }
        list.push_back(act("Make the occupants get out", [](const Target& tt, const ViceHook& h) {
            Entity me = game::ped(h);
            int count = 0;
            for (int seat = -1; seat < 4; ++seat) {
                Entity o = h.call(GET_PED_IN_VEHICLE_SEAT, {E(tt.entity), I(static_cast<uint64_t>(seat))}).entity();
                if (!o.none() && o != me) {
                    game::eject(h, o, tt.entity);
                    ++count;
                }
            }
            if (!count) bridge::say("Nobody to get out");
        }));
        list.push_back(open("Doors", doors_menu()));
        list.push_back(open("Engine and lights", engine_menu()));
        list.push_back(open("Condition", condition_menu()));
        list.push_back(open("Driving", driving_menu()));
        common();
        break;
    }
    case Kind::Object:
        if (t.tag == TagDoor) {
            list.push_back(call("Open the door", SET_ENTITY_HEADING, {}));
            list.back() = act("Open the door", [](const Target& tt, const ViceHook& h) {
                h.call(SET_ENTITY_HEADING, {E(tt.entity), F(game::heading(h, tt.entity) + 1.5707963f)});
            });
            list.push_back(act("Close the door", [](const Target& tt, const ViceHook& h) {
                h.call(SET_ENTITY_HEADING, {E(tt.entity), F(game::heading(h, tt.entity) - 1.5707963f)});
            }));
            list.push_back(call("Walk through", SET_ENTITY_COLLISION, {I(0), I(1), I(0)}));
            list.push_back(call("Make solid", SET_ENTITY_COLLISION, {I(1), I(1), I(0)}));
            list.push_back(act("This is not a door", [](const Target& tt, const ViceHook&) {
                game::set_tag(tt.model, TagNone);
                bridge::say("Object remembered");
            }));
        } else if (t.tag == TagVending) {
            list.push_back(on_player("Take a drink", [](const ViceHook& h) {
                game::restore_health(h, game::ped(h));
                bridge::say("You drink: healed");
            }));
            list.push_back(act("This is not a vending machine", [](const Target& tt, const ViceHook&) {
                game::set_tag(tt.model, TagNone);
                bridge::say("Object remembered");
            }));
        } else {
            list.push_back(act("This is a door", [](const Target& tt, const ViceHook&) {
                game::set_tag(tt.model, TagDoor);
                bridge::say("Object remembered");
            }));
            list.push_back(act("This is a vending machine", [](const Target& tt, const ViceHook&) {
                game::set_tag(tt.model, TagVending);
                bridge::say("Object remembered");
            }));
        }
        common();
        break;
    case Kind::World:
        list.push_back(act("Teleport me here", [](const Target& tt, const ViceHook& h) {
            game::place(h, game::body(h), {tt.at.x, tt.at.y, tt.at.z + 1.0f});
        }));
        list.push_back(open("Explosions", explosions_menu()));
        list.push_back(open("Travel", travel_menu()));
        list.push_back(open("Time", time_menu()));
        list.push_back(open("Weather", weather_menu()));
        list.push_back(act("Settings (F2)", [](const Target&, const ViceHook&) { bridge::request_panel(); }));
        list.push_back(note());
        break;
    default: break;
    }
    return list;
}
}  // namespace menu
