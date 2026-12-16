#include "game.hpp"
#include "data.hpp"
#include "natives.hpp"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <fstream>
#include <mutex>
#include <sstream>

namespace game {
using namespace nat;

Entity ped(const ViceHook& h) { return h.call(PLAYER_PED_ID).entity(); }

Entity vehicle(const ViceHook& h) {
    Entity v = h.call(GET_VEHICLE_PED_IS_USING, {E(ped(h)), I(0)}).entity();
    return v;
}

Entity body(const ViceHook& h) {
    Entity v = vehicle(h);
    return v.none() ? ped(h) : v;
}

bool exists(const ViceHook& h, Entity e) { return !e.none() && h.call(DOES_ENTITY_EXIST, {E(e)}).flag(); }

Vec3 position(const ViceHook& h, Entity e) { return h.call(GET_ENTITY_COORDS, {E(e), I(1)}).vec3(); }

void place(const ViceHook& h, Entity e, Vec3 at) {
    h.call(SET_ENTITY_COORDS, {E(e), V(at), I(0), I(0), I(0), I(0), F(-1.0f)});
}

Vec3 forward_vector(const ViceHook& h, Entity e) { return h.call(GET_ENTITY_FORWARD_VECTOR, {E(e)}).vec3(); }
float heading(const ViceHook& h, Entity e) { return h.call(GET_ENTITY_HEADING, {E(e)}).f32(); }

static float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
static Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

float distance_to_player(const ViceHook& h, Entity e) { return length(sub(position(h, ped(h)), position(h, e))); }

static Vec3 direction(float pitch, float yaw) { return {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)}; }

// The game answers the camera's angles in degrees or in radians depending on the version: the one that points at the
// player is kept.
static int g_units = 0;  // 0 unknown, 1 degrees, 2 radians

Camera camera(const ViceHook& h) {
    Camera cam;
    cam.at = h.call(GET_CAM_COORD).vec3();
    Vec3 rot = h.call(GET_CAM_ROT, {I(2)}).vec3();
    Vec3 target = position(h, body(h));
    Vec3 to = {target.x - cam.at.x, target.y - cam.at.y, target.z + 0.4f - cam.at.z};
    float len = length(to);
    constexpr float kRad = 3.14159265f / 180.0f;
    if (len > 1.0f) {
        auto score = [&](Vec3 d) { return dot(d, to) / len; };
        float degrees = score(direction(rot.x * kRad, rot.z * kRad)), radians = score(direction(rot.x, rot.z));
        if (std::fabs(degrees - radians) > 0.3f && std::max(degrees, radians) > 0.8f) {
            int found = radians > degrees ? 2 : 1;
            if (g_units != found) {
                g_units = found;
                log_line(found == 2 ? "angles de camera en radians" : "angles de camera en degres");
            }
        }
    }
    cam.pitch = g_units == 1 ? rot.x * kRad : rot.x;
    cam.yaw = g_units == 1 ? rot.z * kRad : rot.z;
    float fov = h.call(GET_CAM_FOV).f32();
    cam.fov = (fov > 1.0f && fov < 170.0f) ? fov : 50.0f;
    return cam;
}

struct Basis {
    Vec3 forward, right, up;
    float half;
};

static Basis basis(const Camera& cam) {
    Basis b;
    b.forward = direction(cam.pitch, cam.yaw);
    b.right = {std::cos(cam.yaw), std::sin(cam.yaw), 0.0f};
    b.up = {b.right.y * b.forward.z, -b.right.x * b.forward.z, b.right.x * b.forward.y - b.right.y * b.forward.x};
    b.half = std::tan(cam.fov * 3.14159265f / 180.0f * 0.5f);
    return b;
}

bool project(const Camera& cam, Vec3 point, float aspect, float* x, float* y) {
    Basis b = basis(cam);
    Vec3 d = sub(point, cam.at);
    float depth = dot(d, b.forward);
    if (depth < 0.1f) return false;
    *x = 0.5f + (dot(d, b.right) / depth) / (2.0f * b.half * aspect);
    *y = 0.5f - (dot(d, b.up) / depth) / (2.0f * b.half);
    return true;
}

// ---- rays ----------------------------------------------------------------------------------------

struct alignas(16) Out {
    uint64_t v[2] = {0, 0};
};

struct Hit {
    Vec3 at;
    Entity entity;
};

static bool ray(const ViceHook& h, Vec3 from, Vec3 to, Entity ignore, Hit* out) {
    // The last argument, 4, keeps windows, fences and foliage.
    uint64_t handle = h.call(START_PROBE, {V(from), V(to), I(static_cast<uint64_t>(-1)), E(ignore), I(4)}).a;
    Out hit, end, normal, entity;
    auto ptr = [](Out& o) { return I(reinterpret_cast<uint64_t>(o.v)); };
    uint64_t status = h.call(GET_PROBE_RESULT, {I(handle & 0xFFFFFFFF), ptr(hit), ptr(end), ptr(normal), ptr(entity), I(0)}).a & 0xFFFFFFFF;
    if (status != 2 || (*reinterpret_cast<volatile uint64_t*>(&hit.v[0]) & 0xFF) == 0) return false;
    Entity e{*reinterpret_cast<volatile uint64_t*>(&entity.v[0]), *reinterpret_cast<volatile uint64_t*>(&entity.v[1])};
    if (!e.none() && !h.call(DOES_ENTITY_EXIST, {E(e)}).flag()) e = {};
    Result r{*reinterpret_cast<volatile uint64_t*>(&end.v[0]), *reinterpret_cast<volatile uint64_t*>(&end.v[1])};
    *out = {r.vec3(), e};
    return true;
}

static int part_of(const ViceHook& h, Entity car, Vec3 at) {
    Vec3 origin = position(h, car), fwd = forward_vector(h, car);
    float dx = at.x - origin.x, dy = at.y - origin.y;
    float ahead = dx * fwd.x + dy * fwd.y, side = dx * fwd.y - dy * fwd.x;
    if (ahead > 1.4f) return 4;
    if (ahead < -1.4f) return 5;
    return (ahead < 0.0f ? 2 : 0) + (side > 0.0f ? 1 : 0);
}

static bool probe(const ViceHook& h, float x, float y, float aspect, float range, bool choose_self, Target* out) {
    Camera cam = camera(h);
    Basis b = basis(cam);
    float nx = (x - 0.5f) * 2.0f * b.half * aspect, ny = (0.5f - y) * 2.0f * b.half;
    Vec3 dir = {b.forward.x + b.right.x * nx + b.up.x * ny, b.forward.y + b.right.y * nx + b.up.y * ny,
                b.forward.z + b.right.z * nx + b.up.z * ny};
    float len = length(dir);
    Vec3 to = {cam.at.x + dir.x / len * range, cam.at.y + dir.y / len * range, cam.at.z + dir.z / len * range};

    Entity me = ped(h), car = vehicle(h);
    Hit hit;
    if (!ray(h, cam.at, to, {}, &hit)) return false;
    Vec3 at = hit.at;
    Entity entity = hit.entity;
    // Aiming at oneself is allowed, except from very close (first person) or when the option is off.
    Vec3 d = sub(at, cam.at);
    bool close_by = dot(d, d) < 0.6f;
    if (entity == me && (close_by || !choose_self)) {
        Hit behind;
        if (ray(h, cam.at, to, me, &behind) && !behind.entity.none()) {
            at = behind.at;
            entity = behind.entity;
        } else if (!car.none()) {
            entity = car;
        } else if (!ray(h, cam.at, to, me, &behind)) {
            return false;
        } else {
            at = behind.at;
            entity = behind.entity;
        }
    }
    // First-person view: aim through one's own windows.
    if (!car.none() && entity == car) {
        Vec3 o = sub(position(h, car), cam.at);
        if (dot(o, o) < 2.5f) {
            Hit behind;
            if (ray(h, cam.at, to, car, &behind) && !behind.entity.none() && behind.entity != me) {
                at = behind.at;
                entity = behind.entity;
            }
        }
    }

    Target t;
    t.entity = entity;
    t.at = at;
    Vec3 dd = sub(at, cam.at);
    t.distance = length(dd);
    t.mine = !car.none() && car == entity;
    if (entity == me) t.kind = Kind::Me;
    else if (entity.none()) t.kind = Kind::World;
    else if (h.call(IS_ENTITY_A_PED, {E(entity)}).flag()) t.kind = Kind::Ped;
    else if (h.call(IS_ENTITY_A_VEHICLE, {E(entity)}).flag()) t.kind = Kind::Vehicle;
    else t.kind = Kind::Object;
    if (t.kind == Kind::Ped) {
        t.dead = h.call(IS_PED_DEAD_OR_DYING, {E(entity), I(1)}).flag();
        t.seated = h.call(IS_PED_IN_ANY_VEHICLE, {E(entity), I(0), I(0), I(0)}).flag();
    }
    if (t.kind == Kind::Vehicle) t.part = part_of(h, entity, at);
    if (t.kind != Kind::World) {
        t.model = h.call(GET_ENTITY_MODEL, {E(entity)}).a;
        if (const std::string* name = data::model_name(t.model)) t.name = *name;
        if (t.kind == Kind::Object) t.tag = tag_of(t.model);
    }
    t.on_screen = project(cam, at, aspect, &t.sx, &t.sy);
    *out = t;
    return true;
}

Target pick(const ViceHook& h, float x, float y, float aspect, float range, bool choose_self) {
    Target center;
    bool ok = probe(h, x, y, aspect, range, choose_self, &center);
    if (ok && center.kind != Kind::World) return center;
    // Small things (posts, props) are caught within a few pixels.
    constexpr float R = 0.009f;
    const float offsets[8][2] = {{R, 0}, {-R, 0}, {0, R}, {0, -R}, {R, R}, {-R, -R}, {R, -R}, {-R, R}};
    for (auto& o : offsets) {
        Target close_by;
        if (probe(h, x + o[0] / aspect, y + o[1], aspect, range, choose_self, &close_by) && close_by.kind != Kind::World) return close_by;
    }
    if (!ok) center.kind = Kind::None;
    return center;
}

// ---- things done to targets ----------------------------------------------------------------------

void eject(const ViceHook& h, Entity who, Entity car) {
    if (!h.call(IS_PED_DEAD_OR_DYING, {E(who), I(1)}).flag()) {
        h.call(TASK_LEAVE_VEHICLE, {E(who), E(car), I(16), E({}), I(0), I(0)}); // 16: leave at once
        return;
    }
    // A dead one cannot get out by himself: he is put beside the vehicle.
    Vec3 origin = position(h, car), fwd = forward_vector(h, car);
    h.call(CLEAR_PED_TASKS, {E(who), I(1), I(1)});
    place(h, who, {origin.x - fwd.y * 2.2f, origin.y + fwd.x * 2.2f, origin.z + 0.3f});
}

void restore_health(const ViceHook& h, Entity who) {
    int max = h.call(GET_ENTITY_MAX_HEALTH, {E(who), I(0)}).i32();
    if (max > 0) h.call(SET_ENTITY_HEALTH, {E(who), I(static_cast<uint32_t>(max)), E({}), I(0), I(0)});
}

void revive(const ViceHook& h, Entity who) {
    h.call(RESURRECT_PED, {E(who)});
    h.call(REVIVE_INJURED_PED, {E(who)});
    restore_health(h, who);
    h.call(CLEAR_PED_TASKS, {E(who), I(1), I(1)});
    // The game takes a moment: look again afterwards to see whether it obeyed.
    double since = bridge::now();
    bridge::later([who, since](const ViceHook& hook) {
        if (bridge::now() - since < 0.5) return false;
        if (!exists(hook, who)) return true;
        bool dead = hook.call(IS_PED_DEAD_OR_DYING, {E(who), I(1)}).flag();
        if (!dead) restore_health(hook, who);
        log_line(dead ? "reanimation refusee par le jeu" : "personnage reanime");
        bridge::say(dead ? "The game refuses to revive them" : "Character revived");
        return true;
    });
}

void take_wheel(const ViceHook& h, Entity car) {
    Entity me = ped(h);
    Entity driver = h.call(GET_PED_IN_VEHICLE_SEAT, {E(car), I(static_cast<uint64_t>(-1))}).entity();
    if (!driver.none() && driver != me) eject(h, driver, car);
    double since = bridge::now();
    bridge::later([car, since](const ViceHook& hook) {
        if (!exists(hook, car)) return true;
        Entity me2 = ped(hook);
        Entity d = hook.call(GET_PED_IN_VEHICLE_SEAT, {E(car), I(static_cast<uint64_t>(-1))}).entity();
        double waited = bridge::now() - since;
        if (d == me2) return true;
        if (d.none()) hook.call(SET_PED_INTO_VEHICLE, {E(me2), E(car), I(static_cast<uint64_t>(-1))});
        else if (waited > 0.5) hook.call(CLEAR_PED_TASKS, {E(d), I(1), I(1)}); // he holds on: stop what he is doing
        if (waited > 3.0) {
            bridge::say("Cannot take the wheel");
            return true;
        }
        return false;
    });
}

void delete_entity(const ViceHook& h, const Target& t) {
    h.call(SET_ENTITY_AS_MISSION_ENTITY, {E(t.entity), I(1), I(1)});
    uint64_t id = t.kind == Kind::Ped ? DELETE_PED : t.kind == Kind::Vehicle ? DELETE_VEHICLE : DELETE_ENTITY;
    // These functions take the address of the reference and clear it.
    Out reference;
    reference.v[0] = t.entity.a;
    reference.v[1] = t.entity.b;
    h.call(id, {I(reinterpret_cast<uint64_t>(reference.v))});
}

Vec3 spots[3];
bool spot_set[3] = {false, false, false};
Vec3 last_position;
bool has_last = false;

bool waypoint(const ViceHook& h, Vec3* at) {
    if (!h.call(IS_WAYPOINT_ACTIVE).flag()) return false;
    *at = h.call(GET_WAYPOINT_COORDS).vec3();
    return true;
}

// Far away, the ground may not be loaded: the body stays frozen and goes down in steps until the game finds the floor.
void travel(const ViceHook& h, float x, float y) {
    Entity e = game::body(h);
    last_position = game::position(h, e);
    has_last = true;
    h.call(FREEZE_ENTITY_POSITION, {E(e), I(1)});
    bridge::say("Teleporting...");
    auto frame = std::make_shared<int>(0);
    bridge::later([e, x, y, frame](const ViceHook& hook) {
        static const float heights[] = {30, 80, 150, 300, 600, 1000};
        int step = *frame / 45;
        float height = step < 6 ? heights[step] : 150.0f;
        game::place(hook, e, {x, y, height});
        ++*frame;
        struct alignas(16) Cell { float v[4] = {}; } z, normal;
        Vec3 at{x, y, height};
        bool found = hook.call(GET_GROUND_Z, {V(at), I(reinterpret_cast<uint64_t>(z.v)), I(reinterpret_cast<uint64_t>(normal.v))}).flag();
        if (found) game::place(hook, e, {x, y, *reinterpret_cast<volatile float*>(z.v) + 1.0f});
        else if (step < 6) return false;
        hook.call(FREEZE_ENTITY_POSITION, {E(e), I(0)});
        return true;
    });
}

void jump_to(const ViceHook& h, Vec3 at) {
    Entity e = game::body(h);
    last_position = game::position(h, e);
    has_last = true;
    game::place(h, e, at);
}

bool spawn_vehicle(const ViceHook& h, uint64_t model, bool enter) {
    Entity me = ped(h);
    Vec3 at = position(h, me), way = forward_vector(h, me);
    Vec3 front{at.x + way.x * 5.0f, at.y + way.y * 5.0f, at.z + 0.5f};
    Entity car;
    if (!h.spawn_vehicle(model, front, heading(h, me), &car)) {
        log_linef("creation refusee : 0x%016llX", static_cast<unsigned long long>(model));
        return false;
    }
    h.call(SET_ENTITY_VISIBLE, {E(car), I(1)});
    if (enter) h.call(SET_PED_INTO_VEHICLE, {E(me), E(car), I(static_cast<uint64_t>(-1))});
    return true;
}

void bring_to_front(const ViceHook& h, Entity e, float metres) {
    Entity me = ped(h);
    Vec3 at = position(h, me), way = forward_vector(h, me);
    place(h, e, {at.x + way.x * metres, at.y + way.y * metres, at.z});
}

// ---- remembered object types ---------------------------------------------------------------------

static std::mutex g_tags_lock;
static std::vector<std::pair<uint64_t, int>> g_tags;
static bool g_tags_loaded = false;

static std::string tags_path() {
    char base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableA("APPDATA", base, MAX_PATH);
    std::string dir = (n ? std::string(base) : std::string(".")) + "\\" + product::kFolder;
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir + "\\objets.txt";
}

static void load_tags() {
    if (g_tags_loaded) return;
    g_tags_loaded = true;
    std::ifstream in(tags_path());
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line);
        uint64_t model;
        std::string kind;
        if (s >> model >> kind) g_tags.push_back({model, kind == "porte" ? TagDoor : TagVending});
    }
}

int tag_of(uint64_t model) {
    std::lock_guard g(g_tags_lock);
    load_tags();
    for (auto& t : g_tags)
        if (t.first == model) return t.second;
    return TagNone;
}

void set_tag(uint64_t model, int tag) {
    std::lock_guard g(g_tags_lock);
    load_tags();
    g_tags.erase(std::remove_if(g_tags.begin(), g_tags.end(), [&](auto& t) { return t.first == model; }), g_tags.end());
    if (tag != TagNone) g_tags.push_back({model, tag});
    std::ofstream out(tags_path());
    for (auto& t : g_tags) out << t.first << ' ' << (t.second == TagDoor ? "porte" : "distributeur") << '\n';
}

// ---- describing a target -------------------------------------------------------------------------

static int percent(const ViceHook& h, uint64_t id, Entity e) {
    float v = h.call(id, {E(e)}).f32() / 10.0f;
    return static_cast<int>(std::lround(std::clamp(v, 0.0f, 100.0f)));
}

static std::string fmt(const char* format, ...) {
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    return text;
}

std::string title(const Target& t) {
    static const char* const parts[] = {"Front left door", "Front right door", "Rear left door", "Rear right door", "Hood", "Trunk"};
    const char* kind = "Ground / scenery";
    switch (t.kind) {
    case Kind::Me: kind = "Me"; break;
    case Kind::Ped: kind = t.dead ? "Body" : "Character"; break;
    case Kind::Vehicle: kind = t.mine ? "My vehicle" : parts[t.part]; break;
    case Kind::Object: kind = t.tag == TagDoor ? "Door" : t.tag == TagVending ? "Vending machine" : "Object"; break;
    default: break;
    }
    return fmt("%s  %.0f m", kind, t.distance);
}

std::vector<std::string> details(const ViceHook& h, const Target& t) {
    std::vector<std::string> lines;
    Vec3 at = t.kind == Kind::World ? t.at : position(h, t.entity);
    if (t.kind != Kind::World) {
        if (!t.name.empty()) lines.push_back(t.name);
        lines.push_back(fmt("Model 0x%016llX", static_cast<unsigned long long>(t.model)));
        int max = h.call(GET_ENTITY_MAX_HEALTH, {E(t.entity), I(0)}).i32();
        int now = h.call(GET_ENTITY_HEALTH, {E(t.entity)}).i32();
        if (t.kind == Kind::Me || t.kind == Kind::Ped) {
            std::string first = max > 0 ? fmt("Health %d / %d", std::max(now, 0), max) : "";
            if (t.dead) first = "Dead   " + first;
            lines.push_back(first);
        } else if (t.kind == Kind::Object && max > 0) {
            lines.push_back(fmt("Health %d / %d", std::max(now, 0), max));
        } else if (t.kind == Kind::Vehicle) {
            lines.push_back(fmt("Engine %d%%   Body %d%%   Tank %d%%", percent(h, GET_VEHICLE_ENGINE_HEALTH, t.entity),
                                percent(h, GET_VEHICLE_BODY_HEALTH, t.entity), percent(h, GET_VEHICLE_PETROL_TANK_HEALTH, t.entity)));
            int burst = 0;
            for (int w = 0; w < 6; ++w) burst += h.call(IS_VEHICLE_TYRE_BURST, {E(t.entity), I(w), I(0)}).flag();
            bool locked = h.call(GET_VEHICLE_DOOR_LOCK_STATUS, {E(t.entity)}).i32() >= 2;
            std::string state = fmt("%s   Burst tyres %d", locked ? "Locked" : "Unlocked", burst);
            if (h.call(IS_VEHICLE_ALARM_ACTIVATED, {E(t.entity)}).flag()) state += "   Alarm!";
            if (h.call(IS_VEHICLE_STOLEN, {E(t.entity)}).flag()) state += "   Stolen";
            lines.push_back(state);
            if (const data::Price* p = data::price_of(t.model)) {
                std::string low = p->lowest >= 0 ? fmt(" (min %d $)", p->lowest) : "";
                lines.push_back(fmt("Resale ~%u $%s", p->sale, low.c_str()));
                lines.push_back(fmt("Registration ~%u $", p->register_cost));
            } else {
                lines.push_back("Resale: unknown price");
            }
        }
    }
    lines.push_back(fmt("X %.2f   Y %.2f", at.x, at.y));
    std::string last = fmt("Z %.2f", at.z);
    if (t.kind != Kind::World) last += fmt("   Heading %.0f deg", std::fmod(heading(h, t.entity) * 57.29578f + 720.0f, 360.0f));
    lines.push_back(last);
    return lines;
}
}  // namespace game
