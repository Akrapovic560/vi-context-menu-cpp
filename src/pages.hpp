// The two pages of the settings window that are lists rather than switches: the garage and what is around.
#pragma once
#include "bridge.hpp"

namespace pages {
void garage();
void nearby(const Snapshot& s);
}  // namespace pages

namespace pages {
void weapons();    // the list of weapons (the switches above it come from the features)
void character();  // the wardrobe
}  // namespace pages
