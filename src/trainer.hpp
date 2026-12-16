// Applies the options to the game, every frame, on the script thread. What an option switched on is undone when it is
// switched off, and when the menu is ejected.
#pragma once
#include "bridge.hpp"

namespace trainer {
void tick(const ViceHook& h);
// Before the ejection: everything goes back to normal.
void restore(const ViceHook& h);
}  // namespace trainer
