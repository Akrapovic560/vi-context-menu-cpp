// The game, seen from the script thread: where things are, what the camera looks at, what is under the cursor.
#pragma once
#include "bridge.hpp"

namespace game {
Entity ped(const ViceHook& h);
Entity vehicle(const ViceHook& h);  // none when on foot
Entity body(const ViceHook& h);     // the vehicle when in one, else the ped
bool exists(const ViceHook& h, Entity e);
Vec3 position(const ViceHook& h, Entity e);
void place(const ViceHook& h, Entity e, Vec3 at);
Vec3 forward_vector(const ViceHook& h, Entity e);
float heading(const ViceHook& h, Entity e);
float distance_to_player(const ViceHook& h, Entity e);

struct Camera {
    Vec3 at;
    float pitch = 0, yaw = 0, fov = 50;
};
Camera camera(const ViceHook& h);
// Where a point of the world is on the screen (0..1), false when behind the camera.
bool project(const Camera& cam, Vec3 point, float aspect, float* x, float* y);

// What is under the point (x, y) of the screen (0..1). `range` in metres.
Target pick(const ViceHook& h, float x, float y, float aspect, float range, bool choose_self);

void eject(const ViceHook& h, Entity who, Entity car);
void restore_health(const ViceHook& h, Entity who);
void revive(const ViceHook& h, Entity who);
void take_wheel(const ViceHook& h, Entity car);
void delete_entity(const ViceHook& h, const Target& t);
// Creates a vehicle in front of the player, and gets in when asked. False when the game refuses.
bool spawn_vehicle(const ViceHook& h, uint64_t model, bool enter);
void bring_to_front(const ViceHook& h, Entity e, float metres);

// Saved positions and the last one left; far teleports wait for the ground to load.
extern Vec3 spots[3];
extern bool spot_set[3];
extern Vec3 last_position;
extern bool has_last;
void travel(const ViceHook& h, float x, float y);
void jump_to(const ViceHook& h, Vec3 at);
bool waypoint(const ViceHook& h, Vec3* at);

// What the object is (door, vending machine): remembered by model, in the menu's folder.
int tag_of(uint64_t model);
void set_tag(uint64_t model, int tag);

std::vector<std::string> details(const ViceHook& h, const Target& t);
std::string title(const Target& t);
}  // namespace game
