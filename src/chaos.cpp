#include "chaos.hpp"
#include "data.hpp"
#include "game.hpp"
#include "input.hpp"
#include "mem.hpp"
#include "natives.hpp"
#include "scan.hpp"
#include <algorithm>
#include <cmath>

namespace chaos {
using namespace nat;

Toggles on;

namespace {
std::vector<Entity> g_cars, g_peds;   // refreshed a few times a second
uint64_t g_refreshed = 0;
std::vector<Entity> g_light;          // vehicles whose gravity was switched off
Vec3 g_last_pos;
double g_last_time = 0;
float g_speed = 0;                    // m/s of the player's body
bool g_regen = false, g_lungs = false;
bool g_was_j = false;
double g_stamina_at = 0, g_trail_at = 0, g_mayhem_at = 0;

bool key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

bool near_me(const ViceHook& h, Entity e, Vec3 me, float range, Vec3* at) {
    *at = game::position(h, e);
    return length(minus(*at, me)) <= range;
}

void refresh(const ViceHook& h, uint64_t frame, bool peds, bool cars) {
    if (frame - g_refreshed < 8 && g_refreshed) return;
    g_refreshed = frame;
    if (peds) g_peds = scan::nearby_peds(h);
    if (cars) g_cars = scan::nearby_cars(h);
}

void fling(const ViceHook& h, Entity e, Vec3 v) { h.call(SET_ENTITY_VELOCITY, {E(e), V(v)}); }

void release_gravity(const ViceHook& h) {
    for (Entity e : g_light) if (h.call(DOES_ENTITY_EXIST, {E(e)}).flag()) h.call(SET_VEHICLE_GRAVITY, {E(e), I(1)});
    g_light.clear();
}
}  // namespace

void tick(const ViceHook& h) {
    static uint64_t frame = 0;
    ++frame;
    Entity me = game::ped(h), car = game::vehicle(h), body = car.none() ? me : car;
    Vec3 here = game::position(h, body);
    double now = bridge::now();
    if (g_last_time > 0 && now > g_last_time) {
        float v = length(minus(here, g_last_pos)) / static_cast<float>(now - g_last_time);
        g_speed += (std::min(v, 250.0f) - g_speed) * 0.5f;
    }
    g_last_pos = here;
    g_last_time = now;
    bool keys = input::game_in_front() && !input::capturing();

    // ---- around you
    float range = on.radius;
    bool want_cars = on.magnet || on.tornado || on.moon_cars || on.traffic_mayhem, want_peds = on.tornado;
    if (want_cars || want_peds) refresh(h, frame, want_peds, want_cars);
    if (on.magnet) {
        for (Entity e : g_cars) {
            Vec3 at;
            if (!near_me(h, e, here, range, &at)) continue;
            Vec3 d = minus(here, at);
            float dist = std::max(1.0f, length(d));
            float pull = std::min(30.0f, dist * 0.9f);
            fling(h, e, {d.x / dist * pull, d.y / dist * pull, d.z / dist * pull + 1.5f});
        }
    }
    if (on.tornado) {
        auto spin = [&](Entity e, float strength) {
            Vec3 at;
            if (!near_me(h, e, here, range, &at)) return;
            Vec3 r = minus(at, here);
            float dist = std::max(2.0f, std::sqrt(r.x * r.x + r.y * r.y));
            fling(h, e, {(-r.y / dist) * strength - r.x / dist * 5.0f, (r.x / dist) * strength - r.y / dist * 5.0f, 7.0f + dist * 0.15f});
        };
        for (Entity e : g_cars) spin(e, 20.0f);
        for (Entity e : g_peds) spin(e, 14.0f);
    }
    if (on.moon_cars) {
        for (Entity e : g_cars) {
            Vec3 at;
            if (!near_me(h, e, here, range, &at)) continue;
            if (std::find(g_light.begin(), g_light.end(), e) == g_light.end()) {
                h.call(SET_VEHICLE_GRAVITY, {E(e), I(0)});
                fling(h, e, {0, 0, 4.0f});
                g_light.push_back(e);
            }
        }
    } else if (!g_light.empty()) {
        release_gravity(h);
    }
    if (on.traffic_mayhem && now - g_mayhem_at > 2.0) {
        g_mayhem_at = now;
        for (Entity e : g_cars) {
            Vec3 at;
            if (near_me(h, e, here, range, &at) && !h.call(GET_PED_IN_VEHICLE_SEAT, {E(e), I(static_cast<uint64_t>(-1))}).entity().none())
                h.call(SET_VEHICLE_FORWARD_SPEED, {E(e), F(55.0f)});
        }
    }

    // ---- you
    if (on.stamina && now - g_stamina_at > 0.4) {
        g_stamina_at = now;
        h.call(RESTORE_PED_STAMINA, {E(me), F(100.0f)});
        if (on.special) h.call(CHARGE_SPECIAL_ABILITY, {E(me), I(0), F(100.0f), I(1), I(0)});
    } else if (on.special && now - g_stamina_at > 0.4) {
        g_stamina_at = now;
        h.call(CHARGE_SPECIAL_ABILITY, {E(me), I(0), F(100.0f), I(1), I(0)});
    }
    if (on.regen != g_regen) {
        g_regen = on.regen;
        h.call(SET_HEALTH_RECHARGE_MULTIPLIER, {E(me), F(g_regen ? 20.0f : 1.0f)});
    }
    if (on.lungs != g_lungs) {
        g_lungs = on.lungs;
        h.call(SET_PED_MAX_TIME_UNDERWATER, {E(me), F(g_lungs ? 10000.0f : 10.0f)});
    }

    // ---- keys: J jumps, N is the nitro, X stops the vehicle
    bool j = keys && key('J');
    if (j && !g_was_j) {
        float up = 9.0f * on.power;
        if (car.none() && on.super_jump) {
            Vec3 f = game::forward_vector(h, me);
            fling(h, me, {f.x * 3.0f, f.y * 3.0f, up + 3.0f});
        } else if (!car.none() && on.jump) {
            Vec3 f = game::forward_vector(h, car);
            fling(h, car, {f.x * g_speed, f.y * g_speed, up});
        }
    }
    g_was_j = j;
    if (!car.none()) {
        if (on.nitro && keys && key('N')) h.call(SET_VEHICLE_FORWARD_SPEED, {E(car), F(std::min(110.0f, g_speed + 1.3f * on.power))});
        if (on.stop && keys && key('X')) h.call(SET_VEHICLE_FORWARD_SPEED, {E(car), F(0.0f)});
        if (on.trail && g_speed > 8.0f && now - g_trail_at > 0.5) {
            g_trail_at = now;
            Vec3 f = game::forward_vector(h, car);
            h.call(ADD_EXPLOSION, {V({here.x - f.x * 9.0f, here.y - f.y * 9.0f, here.z}), I(2), F(1.5f), I(1), I(0), F(0.2f)});
        }
    }
}

void clear(const ViceHook& h) {
    release_gravity(h);
    Entity me = game::ped(h);
    if (g_regen) h.call(SET_HEALTH_RECHARGE_MULTIPLIER, {E(me), F(1.0f)});
    if (g_lungs) h.call(SET_PED_MAX_TIME_UNDERWATER, {E(me), F(10.0f)});
    g_regen = g_lungs = false;
    on = Toggles{};
}

void car_rain(const ViceHook& h, int count) {
    Vec3 at = game::position(h, game::ped(h));
    const auto& all = data::vehicles();
    int made = 0;
    for (int i = 0; i < count; ++i) {
        uint64_t model = all[(GetTickCount64() / 7 + static_cast<uint64_t>(i) * 37) % all.size()].key;
        float angle = static_cast<float>(i) * 2.4f, radius = 6.0f + static_cast<float>(i % 5) * 4.0f;
        Entity car;
        if (h.spawn_vehicle(model, {at.x + std::cos(angle) * radius, at.y + std::sin(angle) * radius, at.z + 35.0f + static_cast<float>(i) * 4.0f}, angle, &car)) {
            h.call(SET_ENTITY_VISIBLE, {E(car), I(1)});
            ++made;
        }
    }
    bridge::say(made ? "Cars are falling" : "The game refused");
}

void launch_everything(const ViceHook& h) {
    Vec3 me = game::position(h, game::ped(h));
    int n = 0;
    for (Entity e : scan::nearby_cars(h)) {
        Vec3 at;
        if (near_me(h, e, me, on.radius, &at)) fling(h, e, {0, 0, 40.0f}), ++n;
    }
    for (Entity e : scan::nearby_peds(h)) {
        Vec3 at;
        if (near_me(h, e, me, on.radius, &at)) fling(h, e, {0, 0, 25.0f}), ++n;
    }
    bridge::say(std::to_string(n) + " things sent up");
}

void launch_me(const ViceHook& h) {
    Entity car = game::vehicle(h);
    Entity body = car.none() ? game::ped(h) : car;
    fling(h, body, {0, 0, 60.0f});
}

void explode_cars(const ViceHook& h) {
    Vec3 me = game::position(h, game::ped(h));
    int n = 0;
    for (Entity e : scan::nearby_cars(h)) {
        Vec3 at;
        if (near_me(h, e, me, on.radius, &at) && length(minus(at, me)) > 12.0f) h.call(ADD_EXPLOSION, {V(at), I(2), F(4.0f), I(1), I(0), F(1.0f)}), ++n;
    }
    bridge::say(std::to_string(n) + " vehicles exploded");
}

void explode_peds(const ViceHook& h) {
    Vec3 me = game::position(h, game::ped(h));
    int n = 0;
    for (Entity e : scan::nearby_peds(h)) {
        Vec3 at;
        if (near_me(h, e, me, on.radius, &at) && length(minus(at, me)) > 10.0f) h.call(ADD_EXPLOSION, {V(at), I(2), F(2.0f), I(1), I(0), F(1.0f)}), ++n;
    }
    bridge::say(std::to_string(n) + " characters exploded");
}

void fireworks(const ViceHook& h) {
    Vec3 me = game::position(h, game::ped(h));
    for (int i = 0; i < 14; ++i) {
        float angle = static_cast<float>(i) * 0.45f, r = 14.0f + static_cast<float>(i % 4) * 6.0f;
        h.call(ADD_EXPLOSION, {V({me.x + std::cos(angle) * r, me.y + std::sin(angle) * r, me.z + 25.0f + static_cast<float>(i % 5) * 6.0f}), I(2), F(5.0f), I(1), I(0), F(0.1f)});
    }
}

void delete_cars(const ViceHook& h) {
    Vec3 me = game::position(h, game::ped(h));
    int n = 0;
    for (Entity e : scan::nearby_cars(h)) {
        Vec3 at;
        if (!near_me(h, e, me, on.radius, &at)) continue;
        Target t;
        t.kind = Kind::Vehicle;
        t.entity = e;
        game::delete_entity(h, t);
        ++n;
    }
    bridge::say(std::to_string(n) + " vehicles removed");
}

void delete_peds(const ViceHook& h) {
    Vec3 me = game::position(h, game::ped(h));
    int n = 0;
    for (Entity e : scan::nearby_peds(h)) {
        Vec3 at;
        if (!near_me(h, e, me, on.radius, &at)) continue;
        Target t;
        t.kind = Kind::Ped;
        t.entity = e;
        game::delete_entity(h, t);
        ++n;
    }
    bridge::say(std::to_string(n) + " characters removed");
}

void everyone(const ViceHook& h, int what) {
    Entity me = game::ped(h);
    Vec3 here = game::position(h, me);
    int n = 0;
    for (Entity e : scan::nearby_peds(h)) {
        Vec3 at;
        if (!near_me(h, e, here, on.radius, &at)) continue;
        ++n;
        switch (what) {
        case 0: h.call(TASK_HANDS_UP, {E(e), I(10000), E(Entity{}), I(static_cast<uint64_t>(-1)), I(0)}); break;
        case 1: h.call(PEDS_FLEE, {E(me)}); break;
        case 2: h.call(TASK_COMBAT, {E(e), E(me), I(0), I(0), I(0), I(0)}); break;
        case 3: h.call(TASK_FOLLOW, {E(e), E(me), V({0, -1.5f, 0}), F(2.0f), I(static_cast<uint64_t>(-1)), F(0.75f), I(1), I(0), I(0), I(0), I(0)}); break;
        case 4: h.call(CLEAR_PED_TASKS, {E(e), I(1), I(1)}); break;
        case 5: h.call(SET_ENTITY_HEALTH, {E(e), I(0), E(me), I(0), I(0)}); break;
        case 6: game::restore_health(h, e); break;
        }
    }
    bridge::say(std::to_string(n) + " characters affected");
}
}  // namespace chaos
