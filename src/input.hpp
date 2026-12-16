// Keys and mouse. While the menu is in use, the mouse is held back from the game and drives a cursor of its own.
#pragma once
#include "common.hpp"
#include <vector>

namespace input {
struct Event {
    enum Kind { Move, Button, Wheel, Char, Key } kind;
    int button = 0;     // 0 left, 1 right, 2 middle
    bool down = false;
    float x = 0, y = 0; // cursor, 0..1 of the game window
    float wheel = 0;    // notches, positive = up
};

// A message loop must run on the thread that calls install.
void install(HMODULE module);
void remove();

// Set by the script thread.
void set_enabled(bool enabled);   // the context menu may open
void set_context_key(int key);    // 0 Ctrl, 1 Alt, 2 middle button
void set_sensitivity(float s);
void set_panel_open(bool open);   // the settings window uses the mouse too
void set_busy(bool busy);         // another menu is using the keyboard
bool busy();

bool context_held();              // the context key is down
bool capturing();                 // the menu has the mouse (game in front)
bool game_in_front();
// F2 pressed since the last call.
bool take_panel_key();
bool panel_open_for_keys();  // the panel has the keyboard (and the game is in front)
bool panel_key_pending();  // F2 was pressed and not yet taken
// Escape pressed while the panel is open.
bool take_escape();

void cursor(float* x, float* y);
std::vector<Event> drain();
// The window of the game, in screen pixels.
bool game_area(RECT* area);
}  // namespace input
