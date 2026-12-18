// The DLL injected into the game: starts the interface, the mouse and keyboard hooks, and the script that talks to the game.
#include "bridge.hpp"
#include "game.hpp"
#include "natives.hpp"
#include "scan.hpp"
#include "settings.hpp"
#include "arsenal.hpp"
#include "chaos.hpp"
#include "trainer.hpp"
#include "wardrobe.hpp"
#include "input.hpp"
#include "rawinput.hpp"
#include "render.hpp"
#include "ui.hpp"
#include <algorithm>
#include <atomic>

namespace {
std::atomic<bool> g_stop{false}, g_stopped{false};
HMODULE g_module = nullptr;

using namespace nat;

// Width over height of the game window.
float aspect() {
    RECT r;
    if (!input::game_area(&r) || r.bottom <= r.top) return 16.0f / 9.0f;
    return static_cast<float>(r.right - r.left) / static_cast<float>(r.bottom - r.top);
}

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

bool refresh(const ViceHook& hook, uint64_t frame) {
    Snapshot s;
    s.frame = frame;
    s.player = hook.call(PLAYER_PED_ID).entity();
    if (!s.player.none()) {
        s.health = static_cast<float>(hook.call(GET_ENTITY_HEALTH, {E(s.player)}).i32());
        s.max_health = static_cast<float>(hook.call(GET_ENTITY_MAX_HEALTH, {E(s.player)}).i32());
        s.position = hook.call(GET_ENTITY_COORDS, {E(s.player), I(1)}).vec3();
        s.in_game = s.max_health > 0;
        s.in_vehicle = !game::vehicle(hook).none();
    }
    // While the context key is held and no card is open, the cursor aims at things.
    Target open_target;
    bool card = bridge::card_open(&open_target);
    if (s.in_game && input::context_held() && !card) {
        float x, y;
        input::cursor(&x, &y);
        s.hover = game::pick(hook, x, y, aspect(), g_options.range, g_options.ctx_self);
        const Options& o = g_options;
        bool allowed = s.hover.kind == Kind::Me ? o.ctx_self : s.hover.kind == Kind::Ped ? o.ctx_peds : s.hover.kind == Kind::Vehicle ? o.ctx_vehicles :
                       s.hover.kind == Kind::Object ? o.ctx_objects : s.hover.kind == Kind::World ? o.ctx_world : true;
        if (!allowed) s.hover = Target{};
    }
    // What is around, for the ESP, the radar and the list: only what is shown.
    if (s.in_game && input::game_in_front()) {
        const Options& o = g_options;
        bridge::Needs ask = bridge::needs();
        bool peds = ask.peds || o.esp_peds || o.esp_bones || o.radar, cars = ask.cars || o.esp_vehicles || o.radar;
        float range = std::max(ask.range, std::max(o.esp_range, o.radar ? o.radar_range : 0.0f));
        float aspect_now = aspect();
        if (peds || cars || o.compass || o.radar || o.speedometer || o.coords) scan::collect(hook, s, range, peds, cars, o.esp_bones || ask.bones);
        s.view.aspect = aspect_now;
    }
    if (s.in_game && card) {
        static double last = 0;
        double t = bridge::now();
        if (t - last > 0.2) {
            last = t;
            if (!game::exists(hook, open_target.entity) && open_target.kind != Kind::World && open_target.kind != Kind::Me) {
                bridge::set_card(false, Target{});
            } else {
                bridge::Info info;
                info.lines = game::details(hook, open_target);
                if (open_target.kind == Kind::Me || open_target.kind == Kind::Ped) {
                    float max = static_cast<float>(hook.call(GET_ENTITY_MAX_HEALTH, {E(open_target.entity), I(0)}).i32());
                    float now = static_cast<float>(hook.call(GET_ENTITY_HEALTH, {E(open_target.entity)}).i32());
                    if (max > 0) info.health = std::clamp(now / max, 0.0f, 1.0f);
                }
                bridge::set_info(std::move(info));
            }
        }
    }
    bridge::publish(s);
    return s.in_game;
}

// Runs on the game's script thread: the only place its functions may be called.
void script() {
    uint64_t frame = 0;
    for (;;) {
        if (g_stop) {
            if (!g_stopped.exchange(true)) {
                arsenal::clear(g_hook);
                chaos::clear(g_hook);
                wardrobe::clear();
                trainer::restore(g_hook);
                log_line("ejected");
            }
        } else {
            input::set_busy(mod_menu_busy());
            // Decided here, not by the interface: it only draws once the keys are enabled.
            input::set_enabled(!ui::panel_open() && !input::busy());
            input::set_context_key(g_options.context_key);
            input::set_sensitivity(g_options.sensitivity);
            bool in_game = refresh(g_hook, ++frame);
            if (in_game) {
                trainer::tick(g_hook);
                arsenal::tick(g_hook, input::capturing() || ui::panel_open());
                wardrobe::tick(g_hook);
                chaos::tick(g_hook);
            }
            static double saved = 0;
            if (bridge::now() - saved > 1.5) {
                saved = bridge::now();
                settings::save_if_changed();
            }
            bridge::run_actions(g_hook);
            bridge::run_tasks(g_hook);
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
    settings::load();
    g_hook.register_script(g_module, script);

    // The hooks need a message loop on this thread.
    input::install(g_module);
    rawinput::install();
    render::start();
    MSG msg;
    while (!g_stop && !bridge::eject_requested() && MsgWaitForMultipleObjects(1, &eject, FALSE, 100, QS_ALLINPUT) != WAIT_OBJECT_0)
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
