// What is around the player, read once per game frame on the script thread: characters (with bones), vehicles, the camera.
#pragma once
#include "bridge.hpp"

namespace scan {
// Fills the view, speed, heading, and the lists of characters and vehicles within `range` metres.
void collect(const ViceHook& h, Snapshot& s, float range, bool want_peds, bool want_cars, bool want_bones);
// True when the game build is the one the bone functions are known for.
bool bones_supported();
}  // namespace scan
