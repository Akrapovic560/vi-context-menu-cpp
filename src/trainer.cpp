#include "trainer.hpp"
#include "game.hpp"
#include "input.hpp"
#include "natives.hpp"
#include "settings.hpp"
#include <cmath>

namespace trainer {
using namespace nat;

namespace {
Options g_applied;            // what the game has been given, to find what changed
bool g_first = true;
int g_saved_max_wanted = 0;
Entity g_tough, g_tyres, g_floating;  // vehicles holding an option
Entity g_noclip;
bool g_flying_set = false;
Vec3 g_flying_at;

// Runs `f` while an option is on, and once more with false as it goes off.
template <class F>
void state(bool now, bool was, F f) {
    if (now || was) f(now);
}

// An option applied to the vehicle the player is in; it is undone on the one left behind.
void follow(const ViceHook& h, Entity& held, Entity wanted, uint64_t id, int on_value, int off_value) {
    if (held != wanted) {
        if (!held.none()) h.call(id, {E(held), I(static_cast<uint64_t>(off_value))});
        held = wanted;
    }
    if (!held.none()) h.call(id, {E(held), I(static_cast<uint64_t>(on_value))});
}

bool key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// Fly: WASD along the camera, Space up, C down, Shift faster.
void fly(const ViceHook& h, const Options& o) {
    bool active = o.noclip;
    Entity target = active ? game::body(h) : Entity{};
    if (g_noclip != target && !g_noclip.none()) {
        h.call(SET_ENTITY_COLLISION, {E(g_noclip), I(1), I(1), I(0)});
        h.call(FREEZE_ENTITY_POSITION, {E(g_noclip), I(0)});
    }
    if (g_noclip != target) g_flying_set = false;
    g_noclip = target;
    if (!active) {
        g_flying_set = false;
        return;
    }
    h.call(FREEZE_ENTITY_POSITION, {E(target), I(1)});
    h.call(SET_ENTITY_COLLISION, {E(target), I(0), I(0), I(0)});
    float yaw = game::camera(h).yaw;
    float speed = o.noclip_speed * (key(VK_SHIFT) ? 4.0f : 1.0f);
    // Keys only count while the game is in front and no menu holds the keyboard.
    bool keys = input::game_in_front() && !input::capturing();
    auto axis = [&](int plus, int minus) { return keys ? static_cast<float>(key(plus) - key(minus)) * speed : 0.0f; };
    float ahead = axis('W', 'S'), side = axis('D', 'A'), up = axis(VK_SPACE, 'C');
    // Taken from the game when the flight starts, or when something else moved the body (a teleport).
    Vec3 real = game::position(h, target), at = g_flying_set ? g_flying_at : real;
    if (std::fabs(real.x - at.x) > 8 || std::fabs(real.y - at.y) > 8 || std::fabs(real.z - at.z) > 8) at = real;
    Vec3 to{at.x - std::sin(yaw) * ahead + std::cos(yaw) * side, at.y + std::cos(yaw) * ahead + std::sin(yaw) * side, at.z + up};
    g_flying_at = to;
    g_flying_set = true;
    game::place(h, target, to);
    h.call(SET_ENTITY_HEADING, {E(target), F(yaw * 57.29578f)});
}

void apply_world(const ViceHook& h, const Options& o, const Options& was, bool first) {
    // Values that are set when the player moves the slider, not every frame (the game's clock keeps running).
    if (!first && o.hour != was.hour) h.call(SET_CLOCK_TIME, {I(static_cast<uint64_t>(o.hour)), I(0), I(0), I(0)});
    if (!first && o.gravity != was.gravity) h.call(SET_GRAVITY_LEVEL, {I(static_cast<uint64_t>(o.gravity))});
    if (!first && o.wind != was.wind) h.call(SET_WIND_SPEED, {F(o.wind)});
    if (!first && o.opacity != was.opacity) h.call(SET_ENTITY_ALPHA, {E(game::ped(h)), I(static_cast<uint64_t>(o.opacity)), I(0)});
}
}  // namespace

namespace {
void run(const ViceHook& h, Options o) {
    Entity ped = game::ped(h);
    Options& was = g_applied;
    bool first = g_first;
    g_first = false;
    if (first) {
        // Nothing is forced on start: only the switches that are on are applied; sliders keep the game's own values
        // until the player moves them.
        was = o;
    }

    struct Pair { bool now, before; uint64_t id; int on, off; };
    const Pair list[] = {
        {o.god, was.god, SET_ENTITY_INVINCIBLE, 1, 0},
        {o.no_ragdoll, was.no_ragdoll, SET_PED_CAN_RAGDOLL, 0, 1},
        {o.invisible, was.invisible, SET_ENTITY_VISIBLE, 0, 1},
        {o.frozen, was.frozen, FREEZE_ENTITY_POSITION, 1, 0},
        {o.police_blind, was.police_blind, SET_POLICE_IGNORE_PLAYER, 1, 0},
        {o.ignored, was.ignored, SET_EVERYONE_IGNORE_PLAYER, 1, 0},
        {o.infinite_ammo, was.infinite_ammo, SET_PED_INFINITE_AMMO_CLIP, 1, 0},
        {o.stuck_on_bike, was.stuck_on_bike, SET_PED_KNOCKED_OFF_VEHICLE, 1, 0},
    };
    for (const Pair& p : list)
        state(p.now, p.before, [&](bool on) { h.call(p.id, {E(ped), I(static_cast<uint64_t>(on ? p.on : p.off))}); });

    state(o.fast_run, was.fast_run, [&](bool on) { h.call(SET_PED_MOVE_RATE_OVERRIDE, {E(ped), F(on ? o.run_rate : 1.0f)}); });
    state(o.no_cops, was.no_cops, [&](bool on) { h.call(SET_CREATE_RANDOM_COPS, {I(on ? 0u : 1u)}); });
    state(o.frozen_clock, was.frozen_clock, [&](bool on) { h.call(PAUSE_CLOCK, {I(on ? 1u : 0u), I(0)}); });
    state(o.never_wanted, was.never_wanted, [&](bool on) {
        if (on) {
            if (!was.never_wanted) g_saved_max_wanted = h.call(GET_MAX_WANTED_LEVEL).i32();
            h.call(SET_MAX_WANTED_LEVEL, {I(0)});
            h.call(CLEAR_PLAYER_WANTED_LEVEL, {E(ped)});
        } else {
            h.call(SET_MAX_WANTED_LEVEL, {I(static_cast<uint64_t>(g_saved_max_wanted == 0 ? 5 : g_saved_max_wanted))});
        }
    });
    if (o.no_traffic)
        for (uint64_t id : {VEHICLE_DENSITY, RANDOM_VEHICLE_DENSITY, PARKED_VEHICLE_DENSITY}) h.call(id, {F(0.0f)});
    if (o.no_peds) h.call(PED_DENSITY, {F(0.0f)});
    if (o.panic) h.call(PEDS_FLEE, {E(ped)});

    Entity car = game::vehicle(h);
    follow(h, g_tough, o.tough_vehicle ? car : Entity{}, SET_ENTITY_INVINCIBLE, 1, 0);
    follow(h, g_tyres, o.tough_tyres ? car : Entity{}, SET_VEHICLE_TYRES_CAN_BURST, 0, 1);
    follow(h, g_floating, o.no_car_gravity ? car : Entity{}, SET_VEHICLE_GRAVITY, 0, 1);
    if (o.auto_repair && !car.none()) h.call(SET_VEHICLE_FIXED, {E(car)});
    bool slow = o.slow_motion && input::context_held();
    static bool was_slow = false;
    if (slow) h.call(SET_TIME_SCALE, {F(0.1f)});
    else if (was_slow || o.game_speed != 1.0f) h.call(SET_TIME_SCALE, {F(o.game_speed)});
    was_slow = slow;

    apply_world(h, o, was, first);
    // Stars set with the slider are raised once, when the slider moves.
    if (!first && o.stars != was.stars) h.call(RAISE_PLAYER_WANTED_LEVEL, {E(ped), I(static_cast<uint64_t>(o.stars))});
    fly(h, o);
    was = o;
}
}  // namespace

void tick(const ViceHook& h) { run(h, g_options); }  // a copy: one consistent set for the frame

void restore(const ViceHook& h) {
    Options off;  // everything off (the saved settings are left alone)
    off.hour = g_options.hour;
    run(h, off);
    h.call(SET_TIME_SCALE, {F(1.0f)});
    h.call(SET_GRAVITY_LEVEL, {I(0)});
    h.call(SET_WIND_SPEED, {F(0.0f)});
    h.call(SET_ENTITY_ALPHA, {E(game::ped(h)), I(255), I(0)});
    h.call(CLEAR_WEATHER_TYPE_PERSIST);
}
}  // namespace trainer
