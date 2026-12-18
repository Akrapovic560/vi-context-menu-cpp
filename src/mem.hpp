// Reading the game's memory, and the check that makes calling its own code safe: only the build the addresses are for.
#pragma once
#include "vicehook.hpp"
#include <string>

namespace mem {
bool readable(uint64_t address, size_t size);

template <class T>
T read(uint64_t address) {
    T value{};
    if (readable(address, sizeof(T))) memcpy(&value, reinterpret_cast<void*>(address), sizeof(T));
    return value;
}

// Start of the game's image when it is the build the addresses are for and the functions look as expected, else 0.
uint64_t game(const ViceHook& h);
constexpr uint64_t kImageSize = 0x0B06D000;
// True when the bytes at base + rva are those given.
bool matches(uint64_t base, uint64_t rva, const uint8_t* bytes, size_t count);
// The game's object of a character (what the game's own functions take).
uint64_t ped_object(uint64_t base, Entity who);

// A 64-byte buffer the game writes results into.
struct alignas(16) Buf {
    uint64_t v[8] = {};
    uint64_t first() const { return *reinterpret_cast<const volatile uint64_t*>(&v[0]); }
    uint64_t arg() { return reinterpret_cast<uint64_t>(v); }
};
// A reference to an entity, as some functions take it.
inline Buf ref(Entity e) { Buf b; b.v[0] = e.a; b.v[1] = e.b; return b; }

// %APPDATA%\vi_context_menu, created when missing.
std::string folder();
}  // namespace mem
