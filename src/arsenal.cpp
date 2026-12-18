#include "arsenal.hpp"
#include "data.hpp"
#include "embedded.hpp"
#include "game.hpp"
#include "mem.hpp"
#include "natives.hpp"
#include "scan.hpp"
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <fstream>
#include <optional>
#include <sstream>

namespace arsenal {
using namespace nat;
using Clock = std::chrono::steady_clock;

Shots shots;

namespace {
constexpr uint32_t kUnarmed = 0x5595784F;
constexpr uint32_t kCashItem = 0x7C407083, kPayReason = 0xBC9403C8;
constexpr int64_t kWalletCap = 20000;
constexpr uint64_t kEntityFromHandle = 0x050AB0D0, kInventoryReady = 0x00129270, kInventoryCash = 0x00B7CA10, kPay = 0x011FC930,
                   kNoTransaction = 0x0AB3CD80, kPin = 0x0381A110, kUnpin = 0x0205D410;
constexpr uint64_t kTaskType = 0xB160382E3F59FF92ull;

const char* const kGroups[11][2] = {{"GROUP_PISTOL", "Pistols"},       {"GROUP_REVOLVER", "Revolvers"}, {"GROUP_SMG", "Submachine guns"},
                                   {"GROUP_RIFLE", "Assault rifles"}, {"GROUP_REPEATER", "Carbines"},  {"GROUP_MG", "Machine guns"},
                                   {"GROUP_SHOTGUN", "Shotguns"},     {"GROUP_SNIPER", "Snipers"},     {"GROUP_HEAVY", "Heavy weapons"},
                                   {"GROUP_THROWN", "Thrown"},        {"GROUP_MELEE", "Melee"}};
const char* const kOther = "Tools and misc";

std::atomic<bool> g_ready{false};
std::vector<Weapon> g_list;

void build(const ViceHook& h) {
    struct Found { uint32_t hash; std::string name; size_t group; };
    std::vector<Found> found;
    std::vector<uint32_t> seen;
    uint32_t groups[11];
    for (int i = 0; i < 11; ++i) groups[i] = data::joaat(kGroups[i][0]);
    std::istringstream text{std::string(embedded::weapons.text())};
    std::string line;
    while (std::getline(text, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        uint32_t hash = static_cast<uint32_t>(strtoul(line.substr(0, space).c_str(), nullptr, 16));
        std::string name = line.substr(space + 1);
        while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
        if (name == "Unarmed" || std::find(seen.begin(), seen.end(), hash) != seen.end()) continue;
        seen.push_back(hash);
        if (!h.call(IS_WEAPON_VALID, {I(hash)}).flag()) continue;
        uint32_t group = static_cast<uint32_t>(h.call(GET_WEAPONTYPE_GROUP, {I(hash)}).a);
        size_t at = 11;
        for (size_t i = 0; i < 11; ++i) if (groups[i] == group) at = i;
        found.push_back({hash, name, at});
    }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.group != b.group ? a.group < b.group : a.name < b.name; });
    for (size_t i = 0; i < found.size(); ++i) {
        int twins = 0;
        for (size_t j = 0; j < i; ++j) twins += found[j].name == found[i].name;
        std::string name = twins ? found[i].name + " #" + std::to_string(twins + 1) : found[i].name;
        g_list.push_back({found[i].hash, name, found[i].group < 11 ? kGroups[found[i].group][1] : kOther});
    }
    log_linef("weapons: %zu of %zu entries", g_list.size(), seen.size());
    g_ready = true;
}

bool carries(const ViceHook& h, uint32_t weapon) { return h.call(IS_PED_CARRYING_WEAPON, {E(game::ped(h)), I(weapon)}).flag(); }

// ---- the game's own code ----------------------------------------------------------------------------

uint64_t thread_block(uint64_t slot) { return mem::read<uint64_t>(__readgsqword(0x58) + slot * 8); }

// The game script program that task objects are created in, and the thread slot it was found through.
bool find_program(uint64_t base, uint64_t* program, uint64_t* slot_out) {
    auto inside = [&](uint64_t p) { return p >= base && p < base + mem::kImageSize; };
    auto probe = [&](uint64_t slot) {
        uint64_t context = mem::read<uint64_t>(thread_block(slot) + 0x1478);
        uint64_t table = mem::read<uint64_t>(context);
        uint64_t function = inside(table) ? mem::read<uint64_t>(table + 0x20) : 0;
        if (!inside(function)) return false;
        uint64_t found = reinterpret_cast<uint64_t (*)(uint64_t)>(function)(context);
        uint32_t count = mem::read<uint32_t>(found + 0x144);
        if (count < 1 || count > 64 || !mem::readable(mem::read<uint64_t>(found + 0x148), 24)) return false;
        *program = found;
        *slot_out = slot;
        return true;
    };
    if (probe(16)) return true;
    for (uint64_t slot = 0; slot < 128; ++slot) if (probe(slot)) return true;
    return false;
}

bool task_token(uint64_t program, uint64_t* token) {
    uint64_t table = mem::read<uint64_t>(program + 0x148);
    uint32_t count = std::min<uint32_t>(mem::read<uint32_t>(program + 0x144), 64);
    for (uint64_t i = 0; i < count; ++i) {
        uint64_t entry = table + i * 24;
        uint64_t records = mem::read<uint64_t>(mem::read<uint64_t>(entry) + 0x30);
        uint32_t first = mem::read<uint32_t>(entry + 0x10), end = mem::read<uint32_t>(entry + 0x14);
        if (!records || end <= first || end - first > 200000) continue;
        for (uint32_t t = first; t < end; ++t)
            if (mem::read<uint64_t>(records + static_cast<uint64_t>(t - first) * 136 + 0x10) == kTaskType) {
                *token = t;
                return true;
            }
    }
    return false;
}

// A running give: the task is held until the game says it is done.
struct Give {
    uint64_t holder[4] = {};
    uint64_t slot = 0;
};

bool start_give(const ViceHook& h, uint32_t weapon, bool swap, Give& give) {
    uint64_t base = mem::game(h), program = 0, token = 0;
    if (!base) return false;
    if (!find_program(base, &program, &give.slot)) return log_line("give: no script program found"), false;
    if (!task_token(program, &token)) return log_line("give: no task type"), false;
    uint64_t fit = swap ? (1ull | (2ull << 32)) : 0;
    uint64_t task = h.call(VI_GIVE_ITEM_TO_PED_ASYNC, {E(game::ped(h)), I(0), I(0), I(weapon), I(1ull | (0xFFFFFFFFull << 32)), I(0xE4DF46D5ull << 32), I(fit), I(0), I(token)}).a;
    if (!mem::readable(task, 0x40)) return log_linef("give %08X: no task came back", weapon), false;
    reinterpret_cast<void (*)(uint64_t*, uint64_t)>(base + kPin)(give.holder, task);
    return true;
}

bool finished(const ViceHook& h, Give& give) {
    uint32_t handle = static_cast<uint32_t>(give.holder[0]);
    if (handle == 0) return true;
    uint64_t heap = mem::read<uint64_t>(thread_block(give.slot) + 0x1470);
    uint64_t slots = mem::read<uint64_t>(heap + 0x1610);
    uint64_t stride = mem::read<uint32_t>(heap + 0x161C);
    uint64_t object = mem::read<uint64_t>(slots + static_cast<uint64_t>((handle >> 4) & 0x00FFFFFF) * stride) & 0x00FFFFFFFFFFFFFFull;
    if (((mem::read<uint64_t>(object + 0x10) >> 16) & 0xFF) < 5) return false;
    if (uint64_t base = mem::game(h)) reinterpret_cast<void (*)(uint64_t*, uint64_t)>(base + kUnpin)(give.holder, 0);
    return true;
}

// ---- delivering weapons, one at a time (the game needs a moment for each) -----------------------------

struct Giving {
    uint32_t weapon;
    std::optional<Give> give;
    bool swapped = false;
    int frames = 0;
};
std::deque<uint32_t> g_queue;
std::optional<Giving> g_giving;

void ready(const ViceHook& h, uint32_t weapon) {
    Entity me = game::ped(h);
    uint64_t ammo = h.call(GET_PED_AMMO_TYPE_FROM_WEAPON, {E(me), I(weapon)}).a & 0xFFFFFFFF;
    if (ammo) h.call(SET_PED_AMMO_BY_TYPE, {E(me), I(ammo), I(500), I(0)});
    h.call(SET_CURRENT_PED_WEAPON, {E(me), I(weapon), I(1), I(0), I(0), I(0), I(0)});
}

void deliver(const ViceHook& h) {
    if (!g_giving) {
        if (g_queue.empty()) return;
        uint32_t weapon = g_queue.front();
        g_queue.pop_front();
        if (carries(h, weapon)) return ready(h, weapon), bridge::say("Weapon in hand");
        Give give;
        if (start_give(h, weapon, false, give)) g_giving = Giving{weapon, give};
        else {
            g_queue.clear();
            bridge::say(mem::game(h) ? "The game refused this weapon" : "Game version not supported");
        }
        return;
    }
    Giving& now = *g_giving;
    ++now.frames;
    bool has = carries(h, now.weapon), done = !now.give || finished(h, *now.give);
    if (has && done) {
        ready(h, now.weapon);
        g_giving.reset();
        return bridge::say("Weapon in hand");
    }
    if (done && !now.swapped && now.frames > 20) {
        // No room: it replaces the weapon of the same kind.
        now.swapped = true;
        Give give;
        now.give = start_give(h, now.weapon, true, give) ? std::optional<Give>(give) : std::nullopt;
    }
    if (now.frames > 120) {
        log_linef("weapon %08X refused", now.weapon);
        g_giving.reset();
        bridge::say("The game refused this weapon");
    }
}

// ---- shots -------------------------------------------------------------------------------------------

struct Watch {
    Entity ped;
    int health = 0;
    Clock::time_point until;
};
std::optional<Watch> g_watch;
Clock::time_point g_last_fired, g_last_extra, g_last_shot;
bool g_fired_once = false;
std::deque<std::pair<Entity, Clock::time_point>> g_cars;
uint64_t g_model = 0;

float seconds_since(Clock::time_point t) { return std::chrono::duration<float>(Clock::now() - t).count(); }

void remove_car(const ViceHook& h, Entity car) {
    if (!h.call(DOES_ENTITY_EXIST, {E(car)}).flag()) return;
    h.call(SET_ENTITY_AS_MISSION_ENTITY, {E(car), I(1), I(1)});
    mem::Buf r = mem::ref(car);
    h.call(DELETE_VEHICLE, {I(r.arg())});
}

Vec3 dir_of(const game::Camera& c) { return {-std::sin(c.yaw) * std::cos(c.pitch), std::cos(c.yaw) * std::cos(c.pitch), std::sin(c.pitch)}; }

struct Aim {
    Vec3 from, direction, at;
    Entity entity;
    bool hit = false;
};

Aim aim_of(const ViceHook& h) {
    game::Camera cam = game::camera(h);
    Aim a;
    a.from = cam.at;
    a.direction = dir_of(cam);
    Target t = game::pick(h, 0.5f, 0.5f, 16.0f / 9.0f, 250.0f, false);
    a.hit = t.kind != Kind::None;
    a.at = a.hit ? t.at : Vec3{cam.at.x + a.direction.x * 250, cam.at.y + a.direction.y * 250, cam.at.z + a.direction.z * 250};
    a.entity = t.entity;
    return a;
}

bool alive_ped(const ViceHook& h, Entity who) {
    return !who.none() && !(who == game::ped(h)) && h.call(IS_ENTITY_A_PED, {E(who)}).flag() && !h.call(IS_PED_DEAD_OR_DYING, {E(who), I(1)}).flag();
}

int health_of(const ViceHook& h, Entity who) { return h.call(GET_ENTITY_HEALTH, {E(who)}).i32(); }
void wound(const ViceHook& h, Entity who, int health) { h.call(SET_ENTITY_HEALTH, {E(who), I(static_cast<uint64_t>(std::max(0, health))), E(game::ped(h)), I(0), I(0)}); }

void bullet_between(const ViceHook& h, Vec3 from, Vec3 to) {
    Entity me = game::ped(h);
    uint32_t weapon = weapon_of(h, me);
    if (!weapon) return;
    h.call(SHOOT_SINGLE_BULLET_BETWEEN_COORDS, {V(from), V(to), I(40), I(1), I(weapon), E(me), I(1), F(-1.0f), I(0)});
}

// How far a point is from the crosshair: 1 is dead centre.
float centred(Vec3 from, Vec3 d, Vec3 at) {
    Vec3 to{at.x - from.x, at.y - from.y, at.z - from.z};
    float length = std::max(0.001f, std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z));
    return (to.x * d.x + to.y * d.y + to.z * d.z) / length;
}

// The living, visible character closest to the crosshair, within about 15 degrees.
bool lock_on(const ViceHook& h, const Aim& aim, Entity* out, Vec3* head) {
    Entity me = game::ped(h);
    float best = 0.965f;
    bool found = false;
    for (Entity other : scan::nearby_peds(h)) {
        Vec3 at = game::position(h, other);
        at.z += 0.65f;
        float score = centred(aim.from, aim.direction, at);
        if (score > best && alive_ped(h, other) && h.call(HAS_ENTITY_CLEAR_LOS_TO_ENTITY, {E(me), E(other), I(0), I(0)}).flag()) {
            best = score;
            *out = other;
            *head = at;
            found = true;
        }
    }
    return found;
}

void multiply(const ViceHook& h, int factor, Entity aimed, bool shooting) {
    if (g_watch) {
        int now = health_of(h, g_watch->ped);
        if (now < g_watch->health && Clock::now() < g_watch->until) {
            int total = now - (g_watch->health - now) * (factor - 1);
            wound(h, g_watch->ped, total);
            g_watch->health = std::max(0, total);
            return;
        }
        g_watch->health = now;
        if (Clock::now() < g_watch->until) {
            if (shooting && g_watch->ped == aimed) g_watch->until = Clock::now() + std::chrono::milliseconds(300);
            return;
        }
    }
    g_watch.reset();
    if (alive_ped(h, aimed)) g_watch = Watch{aimed, health_of(h, aimed), Clock::now() + std::chrono::milliseconds(shooting ? 300 : 0)};
}

void fire_car(const ViceHook& h, Vec3 direction) {
    Vec3 at = game::position(h, game::ped(h));
    Vec3 from{at.x + direction.x * 7, at.y + direction.y * 7, at.z + direction.z * 7 + 0.8f};
    uint64_t model = g_model;
    if (!model) {
        const auto& all = data::vehicles();
        model = all[static_cast<size_t>(GetTickCount64()) % all.size()].key;
    }
    Entity car;
    if (!h.spawn_vehicle(model, from, std::atan2(-direction.x, direction.y), &car)) return;
    h.call(SET_ENTITY_VISIBLE, {E(car), I(1)});
    h.call(SET_ENTITY_VELOCITY, {E(car), V({direction.x * 80, direction.y * 80, direction.z * 80})});
    g_cars.push_back({car, Clock::now()});
}

void shoot(const ViceHook& h) {
    const Shots& s = shots;
    if (!(s.kill || s.cars || s.aimbot || s.rapid || s.damage || s.explosion)) return;
    Entity me = game::ped(h);
    bool shooting = h.call(IS_PED_SHOOTING, {E(me)}).flag();
    if (shooting) g_last_fired = Clock::now(), g_fired_once = true;
    int factor = s.damage == 1 ? 2 : s.damage == 2 ? 5 : s.damage == 3 ? 10 : 1;
    float size = s.explosion == 2 ? 8.0f : s.explosion == 1 ? 2.0f : 0.0f;
    // Extra bullets while the button stays down and the weapon has just fired.
    bool rapid = s.rapid && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) && g_fired_once && seconds_since(g_last_fired) < 0.4f && seconds_since(g_last_extra) > 0.05f;
    if (!shooting && !rapid && factor == 1) return;
    Aim aim = aim_of(h);
    Entity locked;
    if (s.aimbot && (shooting || rapid)) {
        Entity target;
        Vec3 head;
        if (lock_on(h, aim, &target, &head)) aim.entity = locked = target, aim.at = head, aim.hit = true;
    }
    if (factor > 1) multiply(h, factor, aim.entity, shooting || rapid);
    if (rapid) {
        g_last_extra = Clock::now();
        Vec3 at = game::position(h, me);
        bullet_between(h, {at.x + aim.direction.x, at.y + aim.direction.y, at.z + aim.direction.z + 0.6f}, aim.at);
    }
    if (!shooting) return;
    if (alive_ped(h, aim.entity)) {
        if (s.kill) wound(h, aim.entity, 0);
        else if (!locked.none()) {
            bullet_between(h, {aim.at.x - aim.direction.x * 0.4f, aim.at.y - aim.direction.y * 0.4f, aim.at.z - aim.direction.z * 0.4f},
                           {aim.at.x + aim.direction.x * 0.2f, aim.at.y + aim.direction.y * 0.2f, aim.at.z + aim.direction.z * 0.2f});
            wound(h, locked, 0);
        }
    }
    if (seconds_since(g_last_shot) <= (s.cars ? 1.0f : 0.15f)) return;
    Vec3 from = game::position(h, me);
    float away = static_cast<float>(std::sqrt(std::pow(aim.at.x - from.x, 2) + std::pow(aim.at.y - from.y, 2) + std::pow(aim.at.z - from.z, 2)));
    // Never right next to you.
    if (size > 0 && aim.hit && away > 4.0f + size) {
        h.call(ADD_EXPLOSION, {V(aim.at), I(2), F(size), I(1), I(0), F(1.0f)});
        g_last_shot = Clock::now();
    }
    if (s.cars) {
        g_last_shot = Clock::now();
        fire_car(h, aim.direction);
    }
}

std::string loadout_path(int slot) { return mem::folder() + "\\loadout_" + std::to_string(slot + 1) + ".txt"; }

// ---- cash ----------------------------------------------------------------------------------------------

struct Purse {
    uint64_t inventory = 0, query = 0;
};

bool purse_of(uint64_t base, Entity who, Purse* out) {
    uint64_t entity = mem::ped_object(base, who);
    uint32_t handle = mem::read<uint32_t>(entity + 0x9C);
    if (!handle) return false;
    uint64_t inventory = reinterpret_cast<uint64_t (*)(uint32_t)>(base + kEntityFromHandle)(handle);
    uint64_t query = mem::read<uint64_t>(inventory + 0x198);
    if (!mem::readable(inventory, 0x200) || !mem::readable(query, 8)) return false;
    *out = {inventory, query};
    return true;
}

int64_t wallet(uint64_t base, const Purse& p) {
    int64_t cash = reinterpret_cast<int64_t (*)(uint64_t)>(base + kInventoryCash)(p.inventory);
    return cash >= 0 && cash <= kWalletCap * 1000 ? cash : 0;
}
}  // namespace

const std::vector<Weapon>& list() {
    static const std::vector<Weapon> none;
    return g_ready ? g_list : none;
}

uint32_t weapon_of(const ViceHook& h, Entity who) {
    mem::Buf held;
    h.call(GET_CURRENT_PED_WEAPON, {E(who), I(held.arg()), I(0), I(0)});
    uint32_t hash = static_cast<uint32_t>(held.first());
    if (hash == 0 || hash == kUnarmed) hash = static_cast<uint32_t>(h.call(GET_BEST_PED_WEAPON, {E(who), I(0), I(0)}).a);
    return hash == kUnarmed ? 0 : hash;
}

void tick(const ViceHook& h, bool menu_open) {
    if (!g_ready) build(h);
    if (!g_queue.empty() || g_giving) deliver(h);
    if (!menu_open) shoot(h);
    Entity car = game::vehicle(h);
    if (!car.none()) g_model = h.call(GET_ENTITY_MODEL, {E(car)}).a;
    while (!g_cars.empty() && (seconds_since(g_cars.front().second) > 10.0f || g_cars.size() > 12)) {
        remove_car(h, g_cars.front().first);
        g_cars.pop_front();
    }
}

void clear(const ViceHook& h) {
    shots = Shots{};
    g_watch.reset();
    g_queue.clear();
    g_giving.reset();
    while (!g_cars.empty()) remove_car(h, g_cars.front().first), g_cars.pop_front();
}

void give(const ViceHook&, uint32_t hash) { g_queue.push_back(hash); }

void give_many(const ViceHook&, const std::vector<uint32_t>& hashes) { g_queue.insert(g_queue.end(), hashes.begin(), hashes.end()); }

void give_all(const ViceHook& h) {
    std::vector<uint32_t> all;
    for (const Weapon& w : list()) all.push_back(w.hash);
    give_many(h, all);
    bridge::say("Giving every weapon, one by one...");
}

void save_loadout(const ViceHook& h, int slot) {
    std::string out;
    char line[96];
    for (const Weapon& w : list())
        if (carries(h, w.hash)) {
            snprintf(line, sizeof line, "%08X %s\n", w.hash, w.name.c_str());
            out += line;
        }
    if (out.empty()) return bridge::say("You carry no weapon");
    std::ofstream(loadout_path(slot), std::ios::binary) << out;
    bridge::say("Loadout " + std::to_string(slot + 1) + " saved");
}

void load_loadout(const ViceHook& h, int slot) {
    std::ifstream in(loadout_path(slot));
    std::vector<uint32_t> hashes;
    std::string line;
    while (std::getline(in, line)) {
        uint32_t hash = static_cast<uint32_t>(strtoul(line.c_str(), nullptr, 16));
        if (hash) hashes.push_back(hash);
    }
    if (hashes.empty()) return bridge::say("Slot " + std::to_string(slot + 1) + " is empty");
    give_many(h, hashes);
    bridge::say("Equipping loadout " + std::to_string(slot + 1) + "...");
}

void refill_ammo(const ViceHook& h) {
    Entity me = game::ped(h);
    uint32_t weapon = weapon_of(h, me);
    uint64_t ammo = weapon ? h.call(GET_PED_AMMO_TYPE_FROM_WEAPON, {E(me), I(weapon)}).a & 0xFFFFFFFF : 0;
    if (!ammo) return bridge::say("No weapon in hand");
    h.call(SET_PED_AMMO_BY_TYPE, {E(me), I(ammo), I(900), I(0)});
    bridge::say("Ammunition refilled");
}

void drop_current(const ViceHook& h) {
    h.call(MAKE_PED_DROP_WEAPON, {E(game::ped(h)), I(1), I(0), I(0), I(0)});
}

void add_cash(const ViceHook& h, int amount) {
    uint64_t base = mem::game(h);
    if (!base) return bridge::say("Game version not supported");
    Purse p;
    if (!purse_of(base, game::ped(h), &p)) return bridge::say("This character has no wallet");
    int64_t room = kWalletCap - wallet(base, p);
    int64_t pay = amount < 0 ? room : std::min<int64_t>(amount, room);
    if (pay < 1) return bridge::say("Wallet full");
    uint32_t a = mem::read<uint32_t>(p.inventory + 0x0C);
    uint64_t b = mem::read<uint64_t>(p.inventory + 0x10);
    if (reinterpret_cast<uint32_t (*)(uint32_t, uint64_t)>(base + kInventoryReady)(a, b) == 0) return bridge::say("Inventory not ready");
    uint32_t none = mem::read<uint32_t>(base + kNoTransaction), transaction = none;
    uint8_t flags = 0;
    reinterpret_cast<void (*)(uint64_t, uint32_t*, uint32_t, int64_t, uint32_t, const uint8_t*)>(base + kPay)(p.query, &transaction, kCashItem, pay, kPayReason, &flags);
    if (transaction == none) return bridge::say("The game refused the payment");
    bridge::say("+" + std::to_string(pay) + " $");
}

void demo() {
    const char* groups[] = {"Pistols", "Submachine guns", "Assault rifles", "Shotguns", "Snipers", "Heavy weapons", "Melee"};
    const char* names[] = {"Service Pistol", "Compact SMG", "Battle Rifle", "Pump Shotgun", "Marksman Rifle", "Grenade Launcher", "Baseball Bat", "Machete", "Heavy Revolver", "Carbine"};
    for (int i = 0; i < 40; ++i) g_list.push_back({static_cast<uint32_t>(i + 1), std::string(names[i % 10]) + (i >= 10 ? " " + std::to_string(i / 10 + 1) : ""), groups[i % 7]});
    g_ready = true;
}
}  // namespace arsenal
