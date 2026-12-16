#include "input.hpp"
#include <atomic>
#include <mutex>

namespace {
std::atomic<bool> g_busy{false}, g_enabled{true}, g_ctx_held{false}, g_panel_open{false}, g_panel_key{false}, g_escape{false};
std::atomic<int> g_ctx_key{0};
std::atomic<float> g_speed{1.0f}, g_x{0.5f}, g_y{0.5f}, g_aspect{16.0f / 9.0f};
std::atomic<bool> g_buttons[3];
std::atomic<bool> g_held[256];
std::mutex g_lock;
std::vector<input::Event> g_events;
HHOOK g_keyboard = nullptr, g_mouse = nullptr;

void push(input::Event e) {
    std::lock_guard g(g_lock);
    if (g_events.size() < 512) g_events.push_back(e);
}

bool is_context_key(DWORD vk) {
    switch (g_ctx_key.load()) {
    case 0: return vk == VK_LCONTROL || vk == VK_RCONTROL;
    case 1: return vk == VK_LMENU;
    default: return false;
    }
}

void hold_context(bool down) {
    if (down && !g_ctx_held) {
        g_x = g_y = 0.5f;
        std::lock_guard g(g_lock);
        g_events.clear();
        g_events.push_back({input::Event::Move, 0, false, 0.5f, 0.5f, 0});
    }
    g_ctx_held = down;
}

bool wanted() { return (g_ctx_held && g_enabled) || g_panel_open; }

LRESULT CALLBACK keyboard_hook(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0) {
        DWORD vk = reinterpret_cast<KBDLLHOOKSTRUCT*>(lp)->vkCode & 0xFF;
        bool pressed = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        auto& held = g_held[vk];
        if (is_context_key(vk)) {
            if (pressed && g_enabled && input::game_in_front()) {
                held = true;
                hold_context(true);
                return 1;
            }
            if (!pressed && held.exchange(false)) {
                hold_context(false);
                return 1;
            }
        }
        if (pressed && input::game_in_front()) {
            if (vk == VK_F2 && !g_busy && (g_enabled || g_panel_open)) {
                if (!held.exchange(true)) g_panel_key = true;
                return 1;
            }
            if (vk == VK_ESCAPE && g_panel_open) {
                if (!held.exchange(true)) g_escape = true;
                return 1;
            }
        }
        // The settings window has the keyboard: typed text and editing keys go to it, the game sees nothing.
        if (pressed && g_panel_open && input::game_in_front()) {
            auto* info = reinterpret_cast<KBDLLHOOKSTRUCT*>(lp);
            push({input::Event::Key, static_cast<int>(vk), true, 0, 0, 0});
            BYTE state[256] = {};
            if (GetAsyncKeyState(VK_SHIFT) & 0x8000) state[VK_SHIFT] = 0x80;
            if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
            bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (ctrl) state[VK_CONTROL] = 0x80;
            if (alt) state[VK_MENU] = 0x80;
            WCHAR text[4] = {};
            int n = ToUnicodeEx(vk, info->scanCode, state, text, 4, 0x4, GetKeyboardLayout(0));
            if (n >= 1 && text[0] >= 32 && (!ctrl || alt)) push({input::Event::Char, static_cast<int>(text[0]), true, 0, 0, 0});
            held = true;
            return 1;
        }
        // The release of a key the game never saw pressed.
        if (!pressed && held.exchange(false)) {
            if (g_panel_open) push({input::Event::Key, static_cast<int>(vk), false, 0, 0, 0});
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

void move_cursor(POINT to) {
    POINT now{};
    RECT area{};
    GetCursorPos(&now);
    if (!input::game_area(&area)) return;
    float w = static_cast<float>(area.right - area.left), h = static_cast<float>(area.bottom - area.top);
    if (w <= 0 || h <= 0) return;
    g_aspect = w / h;
    // The mouse is held back: the gap with where it is now is the movement asked for.
    float speed = g_speed;
    auto step = [&](std::atomic<float>& v, long delta, float size) {
        float n = v + static_cast<float>(delta) * speed / size;
        v = n < 0.0f ? 0.0f : (n > 0.998f ? 0.998f : n);
    };
    step(g_x, to.x - now.x, w);
    step(g_y, to.y - now.y, h);
    push({input::Event::Move, 0, false, g_x, g_y, 0});
}

LRESULT CALLBACK mouse_hook(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0) {
        auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(lp);
        bool active = wanted() && input::game_in_front();
        int button = -1;
        bool down = false;
        switch (wp) {
        case WM_LBUTTONDOWN: button = 0; down = true; break;
        case WM_LBUTTONUP: button = 0; break;
        case WM_RBUTTONDOWN: button = 1; down = true; break;
        case WM_RBUTTONUP: button = 1; break;
        case WM_MBUTTONDOWN: button = 2; down = true; break;
        case WM_MBUTTONUP: button = 2; break;
        }
        // The wheel can open the menu too.
        if (button == 2 && g_ctx_key == 2) {
            if (down && g_enabled && input::game_in_front()) {
                g_buttons[2] = true;
                hold_context(true);
                return 1;
            }
            if (!down && g_buttons[2].exchange(false)) {
                hold_context(false);
                return 1;
            }
        }
        if (button >= 0) {
            if (down && active) {
                g_buttons[button] = true;
                push({input::Event::Button, button, true, g_x, g_y, 0});
                return 1;
            }
            if (!down && g_buttons[button].exchange(false)) {
                push({input::Event::Button, button, false, g_x, g_y, 0});
                return 1;
            }
        } else if (active) {
            if (wp == WM_MOUSEMOVE) move_cursor(info->pt);
            if (wp == WM_MOUSEWHEEL) {
                short delta = static_cast<short>(info->mouseData >> 16);
                push({input::Event::Wheel, 0, false, g_x, g_y, static_cast<float>(delta) / 120.0f});
            }
            return 1; // the game sees neither camera nor wheel
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
}  // namespace

namespace input {
void install(HMODULE module) {
    g_keyboard = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_hook, module, 0);
    g_mouse = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, module, 0);
}

void remove() {
    if (g_keyboard) UnhookWindowsHookEx(g_keyboard);
    if (g_mouse) UnhookWindowsHookEx(g_mouse);
    g_keyboard = g_mouse = nullptr;
    g_ctx_held = false;
}

void set_enabled(bool enabled) { g_enabled = enabled; }
void set_busy(bool busy) { g_busy = busy; }
bool busy() { return g_busy; }
void set_context_key(int key) { g_ctx_key = key; }
void set_sensitivity(float s) { g_speed = s; }
void set_panel_open(bool open) {
    if (open && !g_panel_open) {
        g_x = g_y = 0.5f;
        std::lock_guard g(g_lock);
        g_events.clear();
        g_events.push_back({Event::Move, 0, false, 0.5f, 0.5f, 0});
    }
    g_panel_open = open;
}

bool context_held() { return g_ctx_held && g_enabled; }
bool capturing() { return wanted() && game_in_front(); }

bool game_in_front() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

bool panel_open_for_keys() { return g_panel_open && game_in_front(); }
bool take_panel_key() { return g_panel_key.exchange(false); }
bool panel_key_pending() { return g_panel_key; }
bool take_escape() { return g_escape.exchange(false); }

void cursor(float* x, float* y) {
    *x = g_x;
    *y = g_y;
}

std::vector<Event> drain() {
    std::lock_guard g(g_lock);
    std::vector<Event> out;
    out.swap(g_events);
    return out;
}

bool game_area(RECT* area) {
    HWND window = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId()) return false;
    RECT client{};
    POINT origin{0, 0};
    GetClientRect(window, &client);
    ClientToScreen(window, &origin);
    if (client.right <= 0) return false;
    *area = {origin.x, origin.y, origin.x + client.right, origin.y + client.bottom};
    return true;
}
}  // namespace input
