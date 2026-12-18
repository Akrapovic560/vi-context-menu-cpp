// What is around the player, read once per game frame on the script thread: characters (with bones), vehicles, the camera.
#pragma once
#include "bridge.hpp"

namespace scan {
// Fills the view, speed, heading, and the lists of characters and vehicles within `range` metres.
void collect(const ViceHook& h, Snapshot& s, float range, bool want_peds, bool want_cars, bool want_bones);
// True when the game build is the one the bone functions are known for.
bool bones_supported();
}  // namespace scan

namespace scan {
// The characters and vehicles the game lists around the player (the player and the vehicle they are in left out).
std::vector<Entity> nearby_peds(const ViceHook& h);
std::vector<Entity> nearby_cars(const ViceHook& h);
}  // namespace scan
