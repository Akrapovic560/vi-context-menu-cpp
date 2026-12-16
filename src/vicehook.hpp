// What ViceHook.dll exports: the script thread, the game's own functions, and the pad.
#pragma once
#include "common.hpp"
#include <array>
#include <cstring>
#include <initializer_list>
#include <vector>

// A game entity (character, vehicle): 16 bytes, all zero = none.
struct Entity {
    uint64_t a = 0, b = 0;
    bool none() const { return a == 0 && b == 0; }
    bool operator==(const Entity&) const = default;
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// One argument of a game function.
struct Arg {
    enum Kind { Int, Float, Ent, Vec } kind;
    uint64_t i = 0;
    float f = 0;
    Entity e{};
    Vec3 v{};
    static Arg integer(uint64_t v) { Arg a{Int}; a.i = v; return a; }
    static Arg real(float v) { Arg a{Float}; a.f = v; return a; }
    static Arg entity(Entity v) { Arg a{Ent}; a.e = v; return a; }
    static Arg vec(Vec3 v) { Arg a{Vec}; a.v = v; return a; }
};
inline Arg I(uint64_t v) { return Arg::integer(v); }
inline Arg F(float v) { return Arg::real(v); }
inline Arg E(Entity v) { return Arg::entity(v); }
inline Arg V(Vec3 v) { return Arg::vec(v); }

struct Result {
    uint64_t a = 0, b = 0;
    bool flag() const { return (a & 0xFF) != 0; }
    int32_t i32() const { return static_cast<int32_t>(a); }
    float f32() const { uint32_t u = static_cast<uint32_t>(a); float f; memcpy(&f, &u, 4); return f; }
    Entity entity() const { return {a, b}; }
    Vec3 vec3() const {
        uint32_t x = static_cast<uint32_t>(a), y = static_cast<uint32_t>(a >> 32), z = static_cast<uint32_t>(b);
        Vec3 v; memcpy(&v.x, &x, 4); memcpy(&v.y, &y, 4); memcpy(&v.z, &z, 4);
        return v;
    }
};

// spawnVehicle takes its position by value, as four floats.
struct SpawnVec {
    float v[4];
};

class ViceHook {
public:
    // False when ViceHook is not loaded in this process (or too old).
    bool load();

    using Script = void (*)();
    void register_script(HMODULE module, Script fn) const { script_register_(module, fn); }
    void unregister_script(HMODULE module) const { script_unregister_(module); }
    void wait(uint32_t frames) const { script_wait_(frames); }
    void block_input(uint32_t what) const { block_input_(what); }

    // Calls a game function. Only from the script thread.
    Result call(uint64_t id, std::initializer_list<Arg> args = {}) const { return call(id, args.begin(), args.size()); }
    Result call(uint64_t id, const std::vector<Arg>& args) const { return call(id, args.data(), args.size()); }
    Result call(uint64_t id, const Arg* args, size_t count) const;
    bool exists(uint64_t id) const { return native_exists_(id) != 0; }
    bool spawn_vehicle(uint64_t model, Vec3 at, float heading, Entity* out) const;
    uint16_t pad_buttons() const;
    uint64_t game_base() const { return game_base_ ? game_base_() : 0; }

private:
    void (*script_register_)(void*, Script) = nullptr;
    void (*script_unregister_)(void*) = nullptr;
    void (*script_wait_)(uint32_t) = nullptr;
    void (*block_input_)(uint32_t) = nullptr;
    void (*native_init_)(uint64_t) = nullptr;
    void (*native_push_)(uint64_t) = nullptr;
    const uint64_t* (*native_call_)() = nullptr;
    int (*native_exists_)(uint64_t) = nullptr;
    int (*spawn_)(uint64_t, SpawnVec, float, Entity*) = nullptr;
    int (*pad_)(void*) = nullptr;
    uint64_t (*game_base_)() = nullptr;
};

// The one instance, set when the script starts.
extern ViceHook g_hook;
