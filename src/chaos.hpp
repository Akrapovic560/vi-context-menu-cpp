// Things to play with: the world as a toy. None of it is saved, and all of it is undone when the menu is ejected.
#pragma once
#include "bridge.hpp"

namespace chaos {
struct Toggles {
    // Around you
    bool magnet = false, tornado = false, moon_cars = false, traffic_mayhem = false;
    // You
    bool super_jump = false, stamina = false, special = false, regen = false, lungs = false;
    // Your vehicle
    bool nitro = false, jump = false, stop = false, trail = false;
    float power = 1.0f;   // nitro and jump strength
    float radius = 60.0f; // how far "around you" reaches
};
extern Toggles on;

void tick(const ViceHook& h);
void clear(const ViceHook& h);

// One-shot things.
void car_rain(const ViceHook& h, int count);
void launch_everything(const ViceHook& h);
void launch_me(const ViceHook& h);
void explode_cars(const ViceHook& h);
void explode_peds(const ViceHook& h);
void fireworks(const ViceHook& h);
void delete_cars(const ViceHook& h);
void delete_peds(const ViceHook& h);
// 0 hands up, 1 flee, 2 attack me, 3 follow me, 4 calm, 5 kill, 6 heal
void everyone(const ViceHook& h, int what);
}  // namespace chaos
