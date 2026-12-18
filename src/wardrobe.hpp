// Clothes and hair of Jason and Lucia: what they own (the game's inventory), what they wear (read from the body),
// and putting any piece of the catalogue on. Characters always stay dressed: clothes are swapped, only outer layers
// and accessories come off. The method and addresses are Kerosene's (MIT, see THIRD-PARTY-NOTICES.md).
#pragma once
#include "bridge.hpp"

namespace wardrobe {
struct Item {
    int category = 0;
    int gender = 0;  // 1 Jason, 2 Lucia, 0 both
    uint32_t hash = 0;
    std::string name;
};
extern const char* const kCategories[43];
const std::vector<Item>& items();
bool removable(int category);

enum class Who { None, Jason, Lucia };
// What the window shows (a copy, safe to read from the interface thread).
struct View {
    Who who = Who::None;
    std::vector<uint32_t> owned, on;
    bool busy = false;
};
View view();

// Script thread.
void open(const ViceHook& h);  // reads the character: who they are, what they own and wear
void wear(const ViceHook& h, uint32_t hash);
void remove(const ViceHook& h, uint32_t hash);
void tick(const ViceHook& h);
void clear();
void demo();
}  // namespace wardrobe
