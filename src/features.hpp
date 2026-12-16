// Every switch, slider and button of the settings window, in one list: the pages are drawn from it, and so is the search.
#pragma once
#include "bridge.hpp"
#include "imgui.h"
#include <functional>
#include <string>
#include <vector>

namespace features {
struct Feature {
    enum Kind { Toggle, Slider, Choice, Chips, Action, Swatches } kind = Toggle;
    const char* page = "";
    const char* section = "";
    const char* label = "";
    const char* hint = nullptr;
    bool* flag = nullptr;
    float* number = nullptr;
    int* index = nullptr;
    float low = 0, high = 1, step = 0;
    const char* format = "%.0f";
    std::vector<const char*> names;                     // Choice, Chips
    std::function<void(int, const ViceHook&)> pick;     // Chips: what was picked
    std::function<void(const ViceHook&)> run;           // Action
};

const std::vector<Feature>& all();
// The pages that are lists of features, in the order of the rail.
const std::vector<const char*>& pages();
// Draws the features of one page, with its section titles. Returns true when something was changed.
void draw_page(const char* page);
// Draws the features whose name or page matches `query`.
void draw_matches(const char* query);
}  // namespace features
