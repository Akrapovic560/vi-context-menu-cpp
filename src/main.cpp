// The DLL injected into the game: starts the interface, the mouse and keyboard hooks, and the script that talks to the game.
#include "bridge.hpp"
#include "input.hpp"
#include "rawinput.hpp"
#include "render.hpp"
#include "ui.hpp"
#include <atomic>

namespace {
std::atomic<bool> g_stop{false}, g_stopped{false};
HMODULE g_module = nullptr;

// The game's functions this file uses (ids from Kerosene's list of natives).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77, GET_ENTITY_HEALTH = 0x158C3F087DC97878,
                   GET_ENTITY_MAX_HEALTH = 0x92E8F3C3EA28A89F, GET_ENTITY_COORDS = 0x6C660BB25792A0F9;

// VI Mod Menu says when it is using the keyboard.
bool mod_menu_busy() {
    wchar_t name[64];
    swprintf(name, 64, L"Local\\VIModMenu_Busy_%lu", GetCurrentProcessId());
    HANDLE event = OpenEventW(0x00100000, FALSE, name); // SYNCHRONIZE
    if (!event) return false;
    bool busy = WaitForSingleObject(event, 0) == WAIT_OBJECT_0;
    CloseHandle(event);
    return busy;
}

void refresh(const ViceHook& hook, uint64_t frame) {
    Snapshot s;
    s.frame = frame;
    s.player = hook.call(PLAYER_PED_ID).entity();
    if (!s.player.none()) {
        s.health = static_cast<float>(hook.call(GET_ENTITY_HEALTH, {E(s.player)}).i32());
        s.max_health = static_cast<float>(hook.call(GET_ENTITY_MAX_HEALTH, {E(s.player)}).i32());
        s.position = hook.call(GET_ENTITY_COORDS, {E(s.player), I(1)}).vec3();
        s.in_game = s.max_health > 0;
    }
    bridge::publish(s);
}

// Runs on the game's script thread: the only place its functions may be called.
void script() {
    uint64_t frame = 0;
    for (;;) {
        if (g_stop) {
            if (!g_stopped.exchange(true)) log_line("ejected");
        } else {
            input::set_busy(mod_menu_busy());
            refresh(g_hook, ++frame);
            bridge::run_actions(g_hook);
            // While the settings window is open, the keyboard and the pad's menu keys are ours.
            if (ui::panel_open()) g_hook.block_input(3);
        }
        g_hook.wait(0);
    }
}

DWORD WINAPI run(void*) {
    wchar_t name[96];
    swprintf(name, 96, L"Local\\%S_Eject_%lu", product::kId, GetCurrentProcessId());
    HANDLE eject = CreateEventW(nullptr, TRUE, FALSE, name);
    if (!g_hook.load()) {
        log_line("ViceHook missing or too old");
        MessageBoxW(nullptr, L"ViceHook.dll is not loaded in the game: the menu cannot work.", product::kName, MB_ICONWARNING | MB_TOPMOST);
        CloseHandle(eject);
        FreeLibraryAndExitThread(g_module, 0);
    }
    log_line("loaded");
    g_hook.register_script(g_module, script);

    // The hooks need a message loop on this thread.
    input::install(g_module);
    rawinput::install();
    render::start();
    MSG msg;
    while (!g_stop && MsgWaitForMultipleObjects(1, &eject, FALSE, 100, QS_ALLINPUT) != WAIT_OBJECT_0)
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {}
    input::remove();
    rawinput::remove();
    render::stop();

    g_stop = true;
    for (int i = 0; i < 200 && !g_stopped; ++i) Sleep(10);
    g_hook.unregister_script(g_module);
    Sleep(200);
    CloseHandle(eject);
    FreeLibraryAndExitThread(g_module, 0);
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        CloseHandle(CreateThread(nullptr, 0, run, nullptr, 0, nullptr));
    }
    return TRUE;
}
