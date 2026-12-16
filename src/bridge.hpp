// The two threads meet here. The script thread (the game's) reads the game and runs actions; the interface thread draws
// and never touches the game: it reads a snapshot and posts actions.
#pragma once
#include "vicehook.hpp"
#include <functional>
#include <string>
#include <vector>

// What the interface knows about the game, refreshed every game frame.
struct Snapshot {
    bool in_game = false;
    Entity player;
    float health = 0, max_health = 100;
    Vec3 position;
    Vec3 camera;
    float pitch = 0, yaw = 0;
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

// Short messages at the top of the screen.
void say(const std::string& text);
struct Toast {
    std::string text;
    double born;
};
std::vector<Toast> toasts();

double now();  // seconds, steady
}  // namespace bridge
