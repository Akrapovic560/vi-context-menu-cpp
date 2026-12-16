// The game reads the mouse through Raw Input, which Windows hooks cannot hold back. Its modules' import tables are
// pointed at our versions of the two reading functions: while the menu has the mouse, they report no movement.
#pragma once
#include "common.hpp"

namespace rawinput {
void install();
void remove();
// Packets with movement, blocked by the menu and let through to the game (for measures).
uint32_t blocked();
uint32_t passed();
}  // namespace rawinput
