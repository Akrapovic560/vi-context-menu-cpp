#include "mem.hpp"
#include "common.hpp"

namespace mem {
namespace {
constexpr uint32_t kBuild = 1794606036;
constexpr uint64_t kPedEntity = 0x0526E340;
struct Signature {
    uint64_t rva;
    uint8_t bytes[12];
};
const Signature kSignatures[] = {
    {kPedEntity, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85}},
    {0x050AB0D0, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
    {0x00129270, {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},
    {0x00B7CA10, {0x48, 0x85, 0xC9, 0x74, 0x10, 0xBA, 0x83, 0x70, 0x40, 0x7C, 0x41, 0xB8}},
    {0x011FC930, {0x4D, 0x85, 0xC9, 0x0F, 0x8F, 0xA7, 0x7E, 0xCC, 0x01, 0x8B, 0x05, 0x41}},
    {0x0381A110, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}},
    {0x0205D410, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}},
};
}  // namespace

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

bool matches(uint64_t base, uint64_t rva, const uint8_t* bytes, size_t count) {
    return readable(base + rva, count) && memcmp(reinterpret_cast<void*>(base + rva), bytes, count) == 0;
}

uint64_t game(const ViceHook& h) {
    static uint64_t base = 0;
    static bool done = false;
    if (done) return base;
    done = true;
    uint64_t b = h.game_base();
    if (!b) return 0;
    uint64_t pe = b + read<uint32_t>(b + 0x3C);
    bool same_build = read<uint32_t>(pe + 8) == kBuild && read<uint32_t>(pe + 0x50) == kImageSize;
    bool same_code = same_build;
    for (const Signature& s : kSignatures) same_code = same_code && matches(b, s.rva, s.bytes, sizeof s.bytes);
    log_linef("game image at 0x%llx: build %s, code %s", static_cast<unsigned long long>(b), same_build ? "ok" : "different", same_code ? "ok" : "different");
    if (same_code) base = b;
    return base;
}

uint64_t ped_object(uint64_t base, Entity who) {
    struct alignas(16) Reference {
        Entity e;
    } reference{who};
    auto object_of = reinterpret_cast<uint64_t (*)(const Reference*)>(base + kPedEntity);
    return object_of(&reference);
}

std::string folder() {
    char base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableA("APPDATA", base, MAX_PATH);
    std::string dir = (n ? std::string(base) : std::string(".")) + "\\" + product::kFolder;
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
}
}  // namespace mem
