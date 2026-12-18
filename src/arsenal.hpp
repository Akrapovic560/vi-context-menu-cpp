// Weapons: every weapon of the game, loadouts, what your shots do, and cash.
#pragma once
#include "bridge.hpp"

namespace arsenal {
struct Weapon {
    uint32_t hash = 0;
    std::string name, group;
};

// What shots do. Never saved: nothing explodes by surprise at the next start.
struct Shots {
    bool kill = false, cars = false, aimbot = false, rapid = false;
    int damage = 0;     // 0 x1, 1 x2, 2 x5, 3 x10
    int explosion = 0;  // 0 none, 1 small, 2 big
};
extern Shots shots;

// The weapons, once the game has been asked which entries are weapons (empty until then).
const std::vector<Weapon>& list();
// Every frame, on the script thread.
void tick(const ViceHook& h, bool menu_open);
void clear(const ViceHook& h);

void give(const ViceHook& h, uint32_t hash);
void give_many(const ViceHook& h, const std::vector<uint32_t>& hashes);
void give_all(const ViceHook& h);
void save_loadout(const ViceHook& h, int slot);
void load_loadout(const ViceHook& h, int slot);
void refill_ammo(const ViceHook& h);
void drop_current(const ViceHook& h);

// Pays dollars into the player's wallet (it holds 20 000 at most).
void add_cash(const ViceHook& h, int amount);
// Weapon in the hands of a character, else the best one they carry; 0 = none.
uint32_t weapon_of(const ViceHook& h, Entity who);
// Picture of the interface without the game: a made-up list.
void demo();
}  // namespace arsenal
