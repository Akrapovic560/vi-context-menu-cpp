// What the context menu offers for each kind of target. A tree: an entry either does something or opens more entries.
#pragma once
#include "bridge.hpp"
#include <functional>
#include <string>
#include <vector>

namespace menu {
// Runs on the script thread, with the target the menu was opened on.
using Run = std::function<void(const Target&, const ViceHook&)>;

struct Item {
    std::string label;
    std::vector<Item> children;
    Run run;
    bool danger = false;
    bool section = false;   // a small heading, not clickable
};

std::vector<Item> build(const Target& target, bool in_vehicle);
}  // namespace menu
