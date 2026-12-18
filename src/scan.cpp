#include "scan.hpp"
#include "data.hpp"
#include "game.hpp"
#include "natives.hpp"
#include <algorithm>
#include <cmath>

namespace {
using namespace nat;

constexpr uint32_t kBuild = 1794606036;
constexpr uint32_t kImageSize = 0x0B06D000;
constexpr size_t kPedEntity = 0x0526E340, kBoneIndex = 0x000746E0, kBonePosition = 0x04FB4F10;

const char* const kBones[17] = {"skel_head", "skel_neck1", "skel_spine3", "skel_spine0", "skel_pelvis", "skel_l_upperarm", "skel_l_forearm",
                                "skel_l_hand", "skel_r_upperarm", "skel_r_forearm", "skel_r_hand", "skel_l_thigh", "skel_l_calf",
                                "skel_l_foot", "skel_r_thigh", "skel_r_calf", "skel_r_foot"};

bool readable(uint64_t address, size_t size) {
    if (address < 0x10000 || address + size < address) return false;
    for (uint64_t page = address & ~0xFFFull; page < address + size; page += 0x1000) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(page), &info, sizeof info) || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(info.Protect & 0xEE))
            return false;
    }
    return true;
}

template <class T>
T read(uint64_t address) {
    T value{};
    if (readable(address, sizeof(T))) memcpy(&value, reinterpret_cast<void*>(address), sizeof(T));
    return value;
}

// The game's image start, only when it is the build the addresses are for and the functions look as expected.
uint64_t image_base(const ViceHook& h) {
    static uint64_t base = 0;
    static bool done = false;
    if (done) return base;
    done = true;
    uint64_t b = h.game_base();
    if (!b) return 0;
    uint64_t pe = b + read<uint32_t>(b + 0x3C);
    if (read<uint32_t>(pe + 8) != kBuild || read<uint32_t>(pe + 0x50) != kImageSize) {
        log_line("bones: this is not the game build the addresses are for");
        return 0;
    }
    static const uint8_t ped_entity[12] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85};
    static const uint8_t bone_index[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38};
    static const uint8_t bone_pos[16] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF};
    bool same = readable(b + kPedEntity, 12) && memcmp(reinterpret_cast<void*>(b + kPedEntity), ped_entity, 12) == 0 &&
                readable(b + kBoneIndex, 16) && memcmp(reinterpret_cast<void*>(b + kBoneIndex), bone_index, 16) == 0 &&
                readable(b + kBonePosition, 16) && memcmp(reinterpret_cast<void*>(b + kBonePosition), bone_pos, 16) == 0;
    if (!same) {
        log_line("bones: the game's functions are not where expected");
        return 0;
    }
    base = b;
    return base;
}

struct alignas(16) Ref {
    Entity e;
};
struct alignas(16) Vector4 {
    float v[4];
};

// The skeleton object of a character, if everything about it looks right.
uint64_t skeleton_of(uint64_t base, Entity who) {
    auto inside = [&](uint64_t p) { return p >= base && p < base + kImageSize; };
    auto object_of = reinterpret_cast<uint64_t (*)(const Ref*)>(base + kPedEntity);
    Ref ref{who};
    uint64_t ped = object_of(&ref);
    uint64_t table = read<uint64_t>(ped);
    if (!inside(table)) return 0;
    uint64_t function = read<uint64_t>(table + 0xA8);
    if (!inside(function)) return 0;
    uint64_t skeleton = reinterpret_cast<uint64_t (*)(uint64_t)>(function)(ped);
    if (skeleton < 0x10000) return 0;
    uint64_t buffer = read<uint64_t>(skeleton);
    uint32_t parts = read<uint32_t>(skeleton + 0x14), rig = read<uint32_t>(skeleton + 0x1D0), all = read<uint32_t>(skeleton + 0x1D4);
    int32_t posed = read<int32_t>(skeleton + 0x1D8);
    bool sound = posed >= 1 && posed <= 2048 && all >= 1 && all <= 4096 && parts >= 1 && parts <= 48 && rig <= all &&
                 readable(buffer, (2 * static_cast<size_t>(posed) + 1) * 48 + static_cast<size_t>(all) * 4);
    return sound ? skeleton : 0;
}

bool pose(uint64_t base, Entity who, Vec3 near_pos, NearPed& out) {
    uint64_t skeleton = skeleton_of(base, who);
    if (!skeleton) return false;
    auto index_of = reinterpret_cast<uint8_t (*)(uint64_t, uint32_t, int32_t*)>(base + kBoneIndex);
    auto position_of = reinterpret_cast<void (*)(uint64_t, Vector4*, int32_t)>(base + kBonePosition);
    bool any = false;
    for (int i = 0; i < 17; ++i) {
        int32_t index = -1;
        out.bone_ok[i] = false;
        if (index_of(skeleton, data::joaat(kBones[i]), &index) == 0 || index < 0) continue;
        Vector4 at{{NAN, NAN, NAN, NAN}};
        position_of(skeleton, &at, index);
        float dx = at.v[0] - near_pos.x, dy = at.v[1] - near_pos.y, dz = at.v[2] - near_pos.z;
        if (!(dx * dx + dy * dy + dz * dz < 9.0f)) continue;  // far from the character himself (and NaN): left out
        out.bone[i] = {at.v[0], at.v[1], at.v[2]};
        out.bone_ok[i] = true;
        any = true;
    }
    return any;
}

struct alignas(16) Buffer {
    uint64_t v[8] = {};
};

// Calls one of the game's "nearby" functions and reads the array it fills.
std::vector<Entity> nearby(const ViceHook& h, uint64_t id, std::vector<Arg> args, Buffer& buffer, std::vector<Arg> after = {}) {
    args.push_back(I(reinterpret_cast<uint64_t>(buffer.v)));
    args.insert(args.end(), after.begin(), after.end());
    h.call(id, args);
    uint64_t array = *reinterpret_cast<volatile uint64_t*>(&buffer.v[0]);
    std::vector<Entity> out;
    if (!array) return out;
    uint64_t count = read<uint64_t>(array + 0x10);
    if (count > 512) return out;
    for (uint64_t i = 0; i < count; ++i) {
        Entity e = read<Entity>(array + 0x28 + i * 16);
        if (!e.none() && h.call(DOES_ENTITY_EXIST, {E(e)}).flag()) out.push_back(e);
    }
    return out;
}

float dist(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
}  // namespace

bool scan::bones_supported() { return true; }

void scan::collect(const ViceHook& h, Snapshot& s, float range, bool want_peds, bool want_cars, bool want_bones) {
    game::Camera cam = game::camera(h);
    s.view = {cam.at, cam.pitch, cam.yaw, cam.fov, 16.0f / 9.0f, true};
    Entity me = s.player;
    Vec3 from = s.position;
    Entity own = game::vehicle(h);

    // Speed from the movement since the last frame (the game has no direct answer here).
    static Vec3 last_pos;
    static double last_time = 0;
    static float smooth = 0;
    double now = bridge::now();
    Vec3 body_pos = game::position(h, own.none() ? me : own);
    if (last_time > 0 && now > last_time) {
        float v = dist(body_pos, last_pos) / static_cast<float>(now - last_time) * 3.6f;
        smooth += (std::min(v, 900.0f) - smooth) * 0.35f;  // light smoothing
    }
    s.speed = smooth;
    last_pos = body_pos;
    last_time = now;
    Vec3 fwd = game::forward_vector(h, own.none() ? me : own);
    s.heading = std::fmod(std::atan2(-fwd.x, fwd.y) * 57.29578f + 360.0f, 360.0f);

    uint64_t base = want_bones ? image_base(h) : 0;
    if (want_peds) {
        Buffer buffer;
        for (Entity e : nearby(h, GET_PED_NEARBY_PEDS, {E(me)}, buffer, {I(static_cast<uint64_t>(-1))})) {
            if (e == me) continue;
            Vec3 at = game::position(h, e);
            float d = dist(from, at);
            if (d > range) continue;
            NearPed p;
            p.entity = e;
            p.pos = at;
            p.distance = d;
            p.dead = h.call(IS_PED_DEAD_OR_DYING, {E(e), I(1)}).flag();
            p.max_health = static_cast<float>(h.call(GET_ENTITY_MAX_HEALTH, {E(e), I(0)}).i32());
            p.health = static_cast<float>(h.call(GET_ENTITY_HEALTH, {E(e)}).i32());
            p.seated = h.call(IS_PED_IN_ANY_VEHICLE, {E(e), I(0), I(0), I(0)}).flag();
            if (!p.dead) {
                Buffer held;
                h.call(GET_CURRENT_PED_WEAPON, {E(e), I(reinterpret_cast<uint64_t>(held.v)), I(0), I(0)});
                uint32_t hash = static_cast<uint32_t>(*reinterpret_cast<volatile uint64_t*>(&held.v[0]));
                if (hash == 0 || hash == 0x5595784F) hash = static_cast<uint32_t>(h.call(GET_BEST_PED_WEAPON, {E(e), I(0), I(0)}).a);
                p.armed = hash != 0 && hash != 0x5595784F;
            }
            if (base) p.has_bones = pose(base, e, at, p);
            s.peds.push_back(p);
        }
        std::sort(s.peds.begin(), s.peds.end(), [](const NearPed& a, const NearPed& b) { return a.distance < b.distance; });
        if (s.peds.size() > 80) s.peds.resize(80);
    }
    if (want_cars) {
        Buffer buffer;
        for (Entity e : nearby(h, GET_PED_NEARBY_VEHICLES, {E(me)}, buffer)) {
            if (e == own) continue;
            Vec3 at = game::position(h, e);
            float d = dist(from, at);
            if (d > range) continue;
            NearCar c;
            c.entity = e;
            c.pos = at;
            c.forward = game::forward_vector(h, e);
            c.distance = d;
            c.driven = !h.call(GET_PED_IN_VEHICLE_SEAT, {E(e), I(static_cast<uint64_t>(-1))}).entity().none();
            c.locked = h.call(GET_VEHICLE_DOOR_LOCK_STATUS, {E(e)}).i32() >= 2;
            c.model = h.call(GET_ENTITY_MODEL, {E(e)}).a;
            if (const std::string* name = data::model_name(c.model)) c.name = *name;
            if (const data::Price* price = data::price_of(c.model)) c.price = static_cast<int>(price->sale);
            s.cars.push_back(c);
        }
        std::sort(s.cars.begin(), s.cars.end(), [](const NearCar& a, const NearCar& b) { return a.distance < b.distance; });
        if (s.cars.size() > 60) s.cars.resize(60);
    }
}

std::vector<Entity> scan::nearby_peds(const ViceHook& h) {
    Buffer buffer;
    Entity me = game::ped(h);
    std::vector<Entity> out;
    for (Entity e : nearby(h, GET_PED_NEARBY_PEDS, {E(me)}, buffer, {I(static_cast<uint64_t>(-1))}))
        if (!(e == me)) out.push_back(e);
    return out;
}

std::vector<Entity> scan::nearby_cars(const ViceHook& h) {
    Buffer buffer;
    Entity own = game::vehicle(h);
    std::vector<Entity> out;
    for (Entity e : nearby(h, GET_PED_NEARBY_VEHICLES, {E(game::ped(h))}, buffer))
        if (!(e == own)) out.push_back(e);
    return out;
}
