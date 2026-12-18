#include "wardrobe.hpp"
#include "data.hpp"
#include "embedded.hpp"
#include "game.hpp"
#include "mem.hpp"
#include "natives.hpp"
#include <algorithm>
#include <mutex>
#include <optional>
#include <sstream>

namespace wardrobe {
using namespace nat;

const char* const kCategories[43] = {
    "Tops and t-shirts", "Shirts", "Sweaters", "Hoodies", "Jackets and coats", "Vests", "Bras and swim tops", "Swimsuits", "Dresses",
    "Jumpsuits", "Trousers", "Shorts", "Skirts", "Swim bottoms", "Leggings", "Shoes", "Socks", "Hats", "Helmets", "Masks", "Glasses",
    "Earphones", "Necklaces", "Watches", "Bracelets", "Rings", "Gloves", "Bags", "Body armour", "Full outfits", "", "Hairstyles",
    "Hair colour", "Beards", "Beard colour", "Eyebrows", "Makeup", "Nails", "Tattoos", "Piercings and earrings", "Grillz", "Chest hair", ""};

namespace {
constexpr int kUpper[] = {0, 1, 2, 3, 6, 7, 8, 9, 29};
constexpr uint32_t kJason = 0x072B3FF4, kLucia = 0xD058819F, kCharacterItem = 0x4F31C2D3, kWardrobeItem = 0x350BCC77;
constexpr uint64_t kWardrobeSlot = 0x3DABBFA7;
constexpr uint32_t kBodies[2] = {0x28B9713F, 0xF31883A7};
constexpr uint64_t kBuildKey = 0x01A67930, kIsLoaded = 0x019E4DD0, kRequest = 0x007A0E80, kMetaPed = 0x00FE83B0;

struct Sig { uint64_t rva; std::vector<uint8_t> bytes; };
const Sig kSigs[4] = {
    {kBuildKey, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC0, 0x44, 0x89, 0xC5, 0x89, 0x11}},
    {kIsLoaded, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x8D, 0x7C, 0x24, 0x20}},
    {kRequest, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x4C, 0x89, 0xC8, 0x4C, 0x8B, 0x8C, 0x24, 0xB8}},
    {kMetaPed, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00}},
};

std::vector<Item> g_items;
const Item* find(uint32_t hash) {
    for (const Item& i : items()) if (i.hash == hash) return &i;
    return nullptr;
}

struct alignas(16) Record { uint8_t b[128] = {}; 
    uint32_t word(size_t at) const { uint32_t v; memcpy(&v, b + at, 4); return v; }
    uint32_t item() const { return word(0x10); }
    uint32_t children() const { return word(0x38); } };
struct alignas(16) Guid { uint64_t v[4] = {}; };
Guid guid_of(const Record& r, size_t at) { Guid g; memcpy(&g.v[0], r.b + at, 8); memcpy(&g.v[1], r.b + at + 8, 8); return g; }
struct Owned { uint32_t item; Guid guid; };

bool record(const ViceHook& h, uint64_t inventory, const Guid& guid, Record* out) {
    return h.call(INVENTORY_GET_ITEM, {I(inventory), I(reinterpret_cast<uint64_t>(&guid)), I(reinterpret_cast<uint64_t>(out)), I(0)}).flag();
}
bool child(const ViceHook& h, uint64_t inventory, const Guid& guid, uint32_t index, Record* out) {
    return h.call(INVENTORY_GET_CHILD, {I(inventory), I(reinterpret_cast<uint64_t>(&guid)), I(index), I(reinterpret_cast<uint64_t>(out))}).flag();
}

// The inventory of a story character and what its wardrobe holds.
bool load(const ViceHook& h, Entity ped, Who who, uint64_t* inventory_out, std::vector<Owned>* list) {
    uint64_t inventory = h.call(GET_PED_INVENTORY_ID, {E(ped)}).a & 0xFFFFFFFF;
    if (inventory == 0xFFFFFFFF) return false;
    Guid zero, root;
    if (!h.call(INVENTORY_GUID_FROM_ITEM, {I(inventory), I(reinterpret_cast<uint64_t>(&zero)), I(kWardrobeItem), I(kWardrobeSlot), I(reinterpret_cast<uint64_t>(&root))}).flag()) return false;
    for (int i = 0; i < 8; ++i) {  // up to the top of the tree
        Record r;
        static const uint8_t none[16] = {};
        if (!record(h, inventory, root, &r) || memcmp(r.b + 0x14, none, 16) == 0) break;
        root = guid_of(r, 0x14);
    }
    Record top;
    if (!record(h, inventory, root, &top)) return false;
    for (uint32_t i = 0; i < std::min<uint32_t>(top.children(), 64); ++i) {
        Record character;
        if (!child(h, inventory, root, i, &character) || character.item() != kCharacterItem) continue;
        Guid character_guid = guid_of(character, 0);
        for (uint32_t j = 0; j < std::min<uint32_t>(character.children(), 256); ++j) {
            Record wardrobe;
            if (!child(h, inventory, character_guid, j, &wardrobe) || wardrobe.item() != kWardrobeItem) continue;
            Guid wardrobe_guid = guid_of(wardrobe, 0);
            std::vector<Owned> owned;
            for (uint32_t n = 0; n < std::min<uint32_t>(wardrobe.children(), 8192); ++n) {
                Record e;
                if (child(h, inventory, wardrobe_guid, n, &e)) owned.push_back({e.item(), guid_of(e, 0)});
            }
            // The wardrobe of this character holds their own body.
            bool mine = false;
            for (const Owned& o : owned) mine = mine || o.item == kBodies[(who == Who::Jason ? 1 : 2) - 1];
            if (mine) {
                *inventory_out = inventory;
                *list = std::move(owned);
                return true;
            }
        }
    }
    return false;
}

void equip(const ViceHook& h, uint64_t inventory, const Owned& piece, bool on) {
    h.call(INVENTORY_EQUIP_WITH_GUID, {I(inventory), I(reinterpret_cast<uint64_t>(&piece.guid)), I(on), I(0)});
}

uint64_t routines(const ViceHook& h) {
    static uint64_t base = 0;
    static bool done = false;
    if (done) return base;
    done = true;
    uint64_t b = mem::game(h);
    if (!b) return 0;
    bool ready = true;
    for (const Sig& s : kSigs) ready = ready && mem::matches(b, s.rva, s.bytes.data(), s.bytes.size());
    log_linef("wardrobe: clothing routines %s", ready ? "found" : "moved");
    if (ready) base = b;
    return base;
}

struct Piece { uint32_t item, part; };

bool on_body(const ViceHook& h, Entity ped, std::vector<Piece>* out) {
    uint64_t base = routines(h);
    if (!base) return false;
    uint64_t object = mem::ped_object(base, ped);
    uint32_t handle = mem::read<uint32_t>(object + 0x9C);
    if (!handle) return false;
    uint64_t meta = reinterpret_cast<uint64_t (*)(uint32_t)>(base + kMetaPed)(handle);
    uint32_t count = mem::read<uint32_t>(meta + 0x160);
    if (!meta || count > 512) return false;
    out->clear();
    for (uint64_t i = 0; i < count; ++i) {
        uint64_t block = mem::read<uint64_t>(meta + 0x168 + i / 3 * 8);
        uint64_t definition = mem::read<uint64_t>(block + i % 3 * 0x28);
        if (block && definition) out->push_back({mem::read<uint32_t>(definition + 0x50), mem::read<uint32_t>(definition + 0x54)});
    }
    return true;
}

struct alignas(16) Key { uint8_t b[16] = {}; };

bool key_of(const ViceHook& h, Entity ped, uint32_t item, Key* key) {
    uint64_t base = routines(h);
    if (!base) return false;
    uint64_t object = mem::ped_object(base, ped);
    uint64_t model = mem::read<uint64_t>(object + 0x20);
    if (!model || !mem::readable(model + 0x264, 4)) return false;
    uint32_t kind = mem::read<uint32_t>(model + 0x264);
    uint32_t gender = (kind != 0 && kind != 0xF6A70676) ? 1 : 0;
    reinterpret_cast<uint8_t* (*)(uint8_t*, uint32_t, uint32_t, uint32_t)>(base + kBuildKey)(key->b, item, gender, 0);
    key->b[10] = 0x0F;  // every level of detail
    return memcmp(key->b, &item, 4) == 0;
}

bool loaded(const ViceHook& h, const Key& key, bool ask) {
    uint64_t base = routines(h);
    if (!base) return false;
    if (reinterpret_cast<uint8_t (*)(const uint8_t*)>(base + kIsLoaded)(key.b) != 0) return true;
    if (ask) {
        struct alignas(16) Nothing { uint64_t v[8] = {}; } none;
        Key out, position;
        const uint8_t* n = reinterpret_cast<const uint8_t*>(&none);
        reinterpret_cast<uint64_t (*)(uint8_t*, const uint8_t*, uint32_t, const uint8_t*, const uint8_t*, const uint8_t*)>(base + kRequest)(out.b, key.b, 0, position.b, n, n + 32);
    }
    return false;
}

bool is_body(uint32_t part) {
    for (const char* name : {"basetops", "basebottoms", "bodyuppers", "bodylowers"}) if (data::joaat(name) == part) return true;
    return false;
}

// What a new piece takes the place of: the other pieces on the same parts of the body.
std::vector<uint32_t> replaced(const std::vector<Piece>& pieces, uint32_t added) {
    std::vector<uint32_t> parts, old;
    for (const Piece& p : pieces) if (p.item == added && !is_body(p.part)) parts.push_back(p.part);
    for (const Piece& p : pieces) {
        bool body = p.item == kBodies[0] || p.item == kBodies[1];
        if (p.item != 0 && p.item != added && !body && std::find(parts.begin(), parts.end(), p.part) != parts.end() && std::find(old.begin(), old.end(), p.item) == old.end()) old.push_back(p.item);
    }
    return old;
}

// A jacket or a vest only comes off with something under it.
bool leaves_dressed(const std::vector<Piece>& pieces, Who who, uint32_t hash) {
    const Item* item = find(hash);
    if (!item || !removable(item->category)) return false;
    if (who == Who::Jason || !(item->category == 4 || item->category == 5)) return true;
    for (const Piece& p : pieces) {
        const Item* other = find(p.item);
        if (p.item != hash && other && std::find(std::begin(kUpper), std::end(kUpper), other->category) != std::end(kUpper)) return true;
    }
    return false;
}

struct Job {
    Entity ped;
    Who who;
    bool put_on;
    uint32_t hash;
    int frames = 0;
    std::optional<int> put;  // frame at which the game was told to put the piece on
};
std::optional<Job> g_job;
std::mutex g_lock;
View g_view;

Who who_is(const ViceHook& h, Entity ped) {
    struct { uint32_t hash; Who who; } both[] = {{kJason, Who::Jason}, {kLucia, Who::Lucia}};
    for (auto& b : both) {
        Result character = h.call(GET_PERSISTENT_CHARACTER, {I(b.hash)});
        Result body = h.call(GET_PERSCHAR_PED_INDEX, {E({character.a, character.b})});
        if (Entity{body.a, body.b} == ped) return b.who;
    }
    switch (static_cast<uint32_t>(h.call(GET_PERSCHAR_CHARACTER_HASH, {E(ped)}).a)) {
    case kJason: return Who::Jason;
    case kLucia: return Who::Lucia;
    }
    // You are always one of the two, and they are a man and a woman.
    if (ped == game::ped(h)) return h.call(IS_PED_MALE, {E(ped)}).flag() ? Who::Jason : Who::Lucia;
    return Who::None;
}

void remember(const ViceHook& h, Entity ped, Who who) {
    View v;
    v.who = who;
    uint64_t inventory = 0;
    std::vector<Owned> owned;
    if (load(h, ped, who, &inventory, &owned)) for (const Owned& o : owned) v.owned.push_back(o.item);
    std::vector<Piece> body;
    if (on_body(h, ped, &body)) for (const Piece& p : body) v.on.push_back(p.item);
    std::lock_guard<std::mutex> lock(g_lock);
    g_view = std::move(v);
}

void record_choice(const ViceHook& h, const Job& job, bool on) {
    uint64_t inventory = 0;
    std::vector<Owned> owned;
    if (!load(h, job.ped, job.who, &inventory, &owned)) return;
    for (const Owned& o : owned) if (o.item == job.hash) return equip(h, inventory, o, on);
}

// The message once finished, null while the game is still working.
const char* step(const ViceHook& h, Job& job) {
    std::vector<Piece> body;
    if (!on_body(h, job.ped, &body)) return "Cannot read this character's clothes";
    if (!job.put_on) {
        if (!leaves_dressed(body, job.who, job.hash)) return "Nothing underneath: it stays on";
        record_choice(h, job, false);
        h.call(REMOVE_METAPED_ITEM, {E(job.ped), I(job.hash)});
        return "Taken off";
    }
    bool present = false;
    for (const Piece& p : body) present = present || p.item == job.hash;
    if (job.put) {
        if (present) {
            for (uint32_t old : replaced(body, job.hash)) h.call(REMOVE_METAPED_ITEM, {E(job.ped), I(old)});
            record_choice(h, job, true);
            return "Put on";
        }
        return job.frames > *job.put + 180 ? "The game did not put it on" : nullptr;
    }
    if (present) return "Already worn";
    Key key;
    if (!key_of(h, job.ped, job.hash, &key)) return "No such piece for this body";
    if (!loaded(h, key, job.frames % 20 == 1)) return job.frames > 600 ? "Not loaded, try again" : nullptr;
    auto word = [&](size_t at, size_t size) { uint64_t v = 0; memcpy(&v, key.b + at, size); return v; };
    h.call(WEAR_METAPED_KEY, {E(job.ped), I(word(0, 8)), I(word(8, 4)), I(1)});
    job.put = job.frames;
    return nullptr;
}

void ask(const ViceHook& h, uint32_t hash, bool put_on) {
    Entity ped = game::ped(h);
    Who who = who_is(h, ped);
    if (who == Who::None) return bridge::say("The wardrobe is for Jason and Lucia");
    g_job = Job{ped, who, put_on, hash};
    std::lock_guard<std::mutex> lock(g_lock);
    g_view.busy = true;
}
}  // namespace

const std::vector<Item>& items() {
    if (g_items.empty()) {
        std::istringstream text{std::string(embedded::wardrobe.text())};
        std::string line;
        while (std::getline(text, line)) {
            if (line.empty() || line[0] == '#') continue;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream parts(line);
            Item item;
            std::string hash;
            if (!(parts >> item.category >> item.gender >> hash)) continue;
            std::getline(parts >> std::ws, item.name);
            item.hash = static_cast<uint32_t>(strtoul(hash.c_str(), nullptr, 16));
            g_items.push_back(std::move(item));
        }
    }
    return g_items;
}

bool removable(int c) { return c == 4 || c == 5 || (c >= 15 && c <= 28); }

View view() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_view;
}

void open(const ViceHook& h) {
    items();
    Entity ped = game::ped(h);
    Who who = who_is(h, ped);
    if (who == Who::None) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_view = View{};
        return;
    }
    remember(h, ped, who);
    View v = view();
    log_linef("wardrobe: %s, %zu owned, %zu on the body", who == Who::Jason ? "Jason" : "Lucia", v.owned.size(), v.on.size());
}

void wear(const ViceHook& h, uint32_t hash) { ask(h, hash, true); }
void remove(const ViceHook& h, uint32_t hash) { ask(h, hash, false); }

void tick(const ViceHook& h) {
    if (!g_job) return;
    Job& job = *g_job;
    ++job.frames;
    const char* message = step(h, job);
    if (!message) return;
    remember(h, job.ped, job.who);
    log_linef("wardrobe: %s (%08X, frame %d)", message, job.hash, job.frames);
    bridge::say(message);
    g_job.reset();
}

void clear() { g_job.reset(); }

void demo() {
    std::lock_guard<std::mutex> lock(g_lock);
    g_view = View{};
    g_view.who = Who::Jason;
    int n = 0;
    for (const Item& i : items()) {
        if ((i.gender == 0 || i.gender == 1) && n < 400 && n++ % 5 == 0) g_view.owned.push_back(i.hash);
        if (i.category == 0 && g_view.on.empty() && (i.gender == 0 || i.gender == 1)) g_view.on.push_back(i.hash);
    }
}
}  // namespace wardrobe
