// The two threads meet here. The script thread (the game's) reads the game and runs actions; the interface thread draws
// and never touches the game: it reads a snapshot and posts actions.
#pragma once
#include "vicehook.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

// What the cursor points at.
enum class Kind { None, Me, Ped, Vehicle, Object, World };
enum Tag { TagNone = 0, TagDoor = 1, TagVending = 2 };

struct Target {
    Kind kind = Kind::None;
    Entity entity;
    Vec3 at;
    float distance = 0;
    int part = 0;          // vehicles: which door
    bool dead = false, seated = false, mine = false;
    uint64_t model = 0;
    int tag = TagNone;
    std::string name;      // the model's name, if listed
    float sx = 0, sy = 0;  // where the hit point is on the screen, 0..1
    bool on_screen = false;
};

// The camera of the moment, to draw over the world.
struct View {
    Vec3 at;
    float pitch = 0, yaw = 0, fov = 50, aspect = 16.0f / 9.0f;
    bool valid = false;
};

// A character near the player, for the ESP, the radar and the list of what is around.
struct NearPed {
    Entity entity;
    Vec3 pos;
    float health = 0, max_health = 0, distance = 0;
    bool dead = false, armed = false, seated = false;
    bool has_bones = false;
    bool bone_ok[17] = {};
    Vec3 bone[17];
};

struct NearCar {
    Entity entity;
    Vec3 pos, forward;
    float distance = 0, speed = 0;
    bool driven = false, locked = false;
    uint64_t model = 0;
    std::string name;
    int price = 0;
};

// What the interface knows about the game, refreshed every game frame.
struct Snapshot {
    bool in_game = false;
    Entity player;
    float health = 0, max_health = 100;
    Vec3 position;
    bool in_vehicle = false;
    Target hover;          // under the cursor while the context key is held
    View view;
    float speed = 0;       // km/h, of the vehicle or the character
    float heading = 0;     // degrees, 0 = north
    std::vector<NearPed> peds;
    std::vector<NearCar> cars;
    uint64_t frame = 0;
};

namespace bridge {
Snapshot snapshot();
void publish(const Snapshot& s);

// Something to do in the game, queued by the interface.
using Action = std::function<void(const ViceHook&)>;
void post(Action action);
// Script thread: runs every queued action.
void run_actions(const ViceHook& hook);

// Work that goes on over several frames (the game takes a moment). Returns true when finished.
using Task = std::function<bool(const ViceHook&)>;
void later(Task task);
void run_tasks(const ViceHook& hook);

// Short messages at the top of the screen.
void say(const std::string& text);
struct Toast {
    std::string text;
    double born;
};
std::vector<Toast> toasts();

// Lines describing the target of the open card (health, price, position...), kept fresh by the script thread.
struct Info {
    std::vector<std::string> lines;
    float health = -1;  // 0..1, or -1 when it has none
};
void set_info(Info info);
Info info();
// The interface says which target its card is about; none while it is closed.
void set_card(bool open, const Target& target);
bool card_open(Target* target = nullptr);
// The interface asks for its settings window to open (from the context menu).
void request_panel();
bool take_panel_request();

// What the interface wants the script thread to look at (it costs game calls, so only when shown).
struct Needs {
    bool peds = false, cars = false, bones = false;
    float range = 100.0f;
};
void set_needs(const Needs& needs);
Needs needs();

// The Eject button of the settings window.
void request_eject();
bool eject_requested();

double now();  // seconds, steady
}  // namespace bridge
