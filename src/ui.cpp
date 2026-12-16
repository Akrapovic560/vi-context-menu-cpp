#include "ui.hpp"
#include "input.hpp"
#include "widgets.hpp"
#include <algorithm>
#include <cmath>

namespace {
ImFont* g_body = nullptr;
ImFont* g_title = nullptr;

// What the player can switch. Applied by the game side (steps to come).
struct Options {
    // Player
    bool god = false, no_ragdoll = false, invisible = false, fast_run = false, frozen = false, noclip = false;
    bool never_wanted = false, police_blind = false, ignored = false, no_cops = false, infinite_ammo = false;
    float noclip_speed = 0.75f, stars = 3;
    // Vehicle
    bool tough_vehicle = false, tough_tyres = false, auto_repair = false, stuck_on_bike = false, no_car_gravity = false, enter_spawned = true;
    // World
    bool no_traffic = false, no_peds = false, panic = false, frozen_clock = false;
    float hour = 12, game_speed = 1.0f, gravity = 1.0f, wind = 0;
    // Visuals
    bool esp_peds = false, esp_vehicles = false, esp_bones = false;
    int esp_range = 1;
    // Menu
    int language = 0, accent = 0, context_key = 0;
    float sensitivity = 1.0f;
    bool slow_motion = false, info_card = true, ctx_peds = true, ctx_vehicles = true, ctx_objects = true, ctx_world = true, ctx_self = true;
};

struct State {
    Options o;
    bool panel = false;
    int page = 0;
    float panel_t = 0, context_t = 0;
    // The context menu card: where it opens, what it is about.
    bool card = false, preview = false;
    ImVec2 card_at{0, 0};
    float card_t = 0;
    int card_sub = -1;
    ImVec4 accent_now = ImVec4(0.31f, 0.82f, 0.77f, 1.0f);
};
State g;

const ImVec4 kAccents[5] = {
    ImVec4(0x4F / 255.f, 0xD1 / 255.f, 0xC5 / 255.f, 1), ImVec4(0x22 / 255.f, 0xE0 / 255.f, 0x5A / 255.f, 1),
    ImVec4(1.0f, 0x6F / 255.f, 0xB5 / 255.f, 1),         ImVec4(1.0f, 0x9F / 255.f, 0x43 / 255.f, 1),
    ImVec4(0x5B / 255.f, 0x9D / 255.f, 0xFF / 255.f, 1),
};
const char* const kPages[] = {"Player", "Vehicle", "World", "Weapons", "Visuals", "Settings"};

float ease(float t) { return t * t * (3.0f - 2.0f * t); }

void page_player(Options& o) {
    w::Section("Body");
    w::Toggle("God mode", &o.god, "Nothing can hurt you");
    w::Toggle("Never fall", &o.no_ragdoll);
    w::Toggle("Invisible", &o.invisible);
    w::Toggle("Fast run", &o.fast_run);
    w::Toggle("Freeze in place", &o.frozen);
    w::Section("Flight");
    w::Toggle("Noclip", &o.noclip, "W A S D, Space up, C down, Shift faster");
    w::Slider("Noclip speed", &o.noclip_speed, 0.1f, 5.0f, "%.2f");
    w::Section("Police");
    w::Toggle("Never wanted", &o.never_wanted);
    w::Toggle("Police are blind", &o.police_blind);
    w::Toggle("Nobody sees me", &o.ignored);
    w::Toggle("No police", &o.no_cops);
    w::Slider("Stars", &o.stars, 1, 5, "%.0f", 1);
}

void page_vehicle(Options& o) {
    w::Section("Durability");
    w::Toggle("Tough vehicle", &o.tough_vehicle);
    w::Toggle("Tough tyres", &o.tough_tyres);
    w::Toggle("Repair by itself", &o.auto_repair);
    w::Section("Handling");
    w::Toggle("Stay on the bike", &o.stuck_on_bike);
    w::Toggle("No gravity on the vehicle", &o.no_car_gravity);
    w::Toggle("Get in what I spawn", &o.enter_spawned);
}

void page_world(Options& o) {
    w::Section("Crowd");
    w::Toggle("No traffic", &o.no_traffic);
    w::Toggle("Empty streets", &o.no_peds);
    w::Toggle("General panic", &o.panic);
    w::Section("Time and weather");
    w::Slider("Hour", &o.hour, 0, 23, "%.0f h", 1);
    w::Toggle("Freeze the clock", &o.frozen_clock);
    w::Slider("Game speed", &o.game_speed, 0.1f, 1.0f, "%.2fx");
    w::Slider("Gravity", &o.gravity, 0.0f, 1.0f, "%.2f");
    w::Slider("Wind", &o.wind, 0, 12, "%.0f", 1);
}

void page_weapons(Options& o) {
    w::Section("Ammunition");
    w::Toggle("Infinite magazine", &o.infinite_ammo);
    ImGui::Dummy(ImVec2(0, w::S(10)));
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("The full weapon list, shot effects and loadouts arrive with the weapons step.");
    ImGui::PopTextWrapPos();
}

void page_visuals(Options& o) {
    w::Section("ESP");
    w::Toggle("Characters", &o.esp_peds, "Box and health bar");
    w::Toggle("Vehicles", &o.esp_vehicles, "3D box");
    w::Toggle("Skeletons", &o.esp_bones);
    static const char* const ranges[] = {"50 m", "100 m", "200 m"};
    w::Segmented("Range", &o.esp_range, ranges, 3);
}

void page_settings(Options& o) {
    w::Section("Look");
    w::Swatches("Accent colour", &o.accent, kAccents, 5);
    static const char* const languages[] = {"English", "Francais"};
    w::Segmented("Language", &o.language, languages, 2);
    w::Section("Context menu");
    static const char* const keys[] = {"Ctrl", "Alt", "Wheel"};
    w::Segmented("Hold to open", &o.context_key, keys, 3);
    w::Slider("Pointer speed", &o.sensitivity, 0.5f, 2.0f, "%.2fx");
    w::Toggle("Slow motion while open", &o.slow_motion);
    w::Toggle("Information card", &o.info_card);
    w::Section("Opens on");
    w::Toggle("Myself", &o.ctx_self);
    w::Toggle("Characters", &o.ctx_peds);
    w::Toggle("Vehicles", &o.ctx_vehicles);
    w::Toggle("Objects", &o.ctx_objects);
    w::Toggle("The ground", &o.ctx_world);
}

void draw_panel(ImVec2 size, const Snapshot& game) {
    float t = ease(g.panel_t);
    if (t <= 0.001f) return;
    float width = w::S(820), height = w::S(560);
    float lift = (1.0f - t) * w::S(18);
    ImVec2 pos((size.x - width) * 0.5f, (size.y - height) * 0.5f + lift);
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, w::S(18));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.065f, 0.085f, 0.93f));
    ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    // Shadow, border and a thin accent line along the top.
    dl->AddRect(p, ImVec2(p.x + width, p.y + height), w::U32(ImVec4(1, 1, 1, 0.07f)), w::S(18));
    dl->AddRectFilledMultiColor(ImVec2(p.x + w::S(24), p.y), ImVec2(p.x + width - w::S(24), p.y + w::S(2)), w::U32(w::accent, 0.0f),
                                w::U32(w::accent, 0.9f), w::U32(w::accent, 0.9f), w::U32(w::accent, 0.0f));

    float rail = w::S(210);
    // The rail: title, tabs, health.
    ImGui::SetCursorPos(ImVec2(w::S(22), w::S(20)));
    ImGui::PushFont(g_title);
    ImGui::TextColored(ImVec4(0.94f, 0.95f, 0.97f, 1), "VI Context Menu");
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(w::S(22), w::S(50)));
    ImGui::TextDisabled("v2 - C++ / ImGui");
    ImGui::SetCursorPos(ImVec2(w::S(14), w::S(96)));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(rail - w::S(28));
    ImGui::BeginChild("##tabs", ImVec2(rail - w::S(28), w::S(40) * 6 + w::S(10)), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    for (int i = 0; i < 6; ++i)
        if (w::Tab(kPages[i], g.page == i)) g.page = i;
    ImGui::EndChild();
    ImGui::PopItemWidth();
    ImGui::EndGroup();

    // The player's state at the bottom of the rail.
    ImGui::SetCursorPos(ImVec2(w::S(22), height - w::S(96)));
    ImGui::BeginGroup();
    ImGui::TextDisabled(game.in_game ? "Health" : "Not in game");
    w::Bar(game.max_health > 0 ? game.health / game.max_health : 0, ImVec2(rail - w::S(44), w::S(7)), ImVec4(0.30f, 0.86f, 0.52f, 1));
    ImGui::EndGroup();
    ImGui::SetCursorPos(ImVec2(w::S(14), height - w::S(60)));
    if (w::Button("Eject", ImVec2(rail - w::S(28), w::S(38)))) bridge::say("Eject is wired with the launcher step");

    dl->AddLine(ImVec2(p.x + rail, p.y + w::S(20)), ImVec2(p.x + rail, p.y + height - w::S(20)), w::U32(ImVec4(1, 1, 1, 0.07f)));

    // The page, which slides in from the side when it changes.
    static int shown_page = -1;
    static float page_t = 1.0f;
    if (shown_page != g.page) { shown_page = g.page; page_t = 0.0f; }
    page_t = std::min(1.0f, page_t + ImGui::GetIO().DeltaTime * 5.0f);
    float pe = ease(page_t);
    ImGui::SetCursorPos(ImVec2(rail + w::S(16) + (1 - pe) * w::S(22), w::S(16)));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t * pe);
    ImGui::PushFont(g_title);
    ImGui::TextColored(ImVec4(0.94f, 0.95f, 0.97f, 1), "%s", kPages[g.page]);
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(rail + w::S(10) + (1 - pe) * w::S(22), w::S(58)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, w::S(6));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, w::S(3));
    ImGui::BeginChild("##page", ImVec2(width - rail - w::S(22), height - w::S(74)), false, ImGuiWindowFlags_NoBackground);
    Options& o = g.o;
    switch (g.page) {
    case 0: page_player(o); break;
    case 1: page_vehicle(o); break;
    case 2: page_world(o); break;
    case 3: page_weapons(o); break;
    case 4: page_visuals(o); break;
    default: page_settings(o); break;
    }
    ImGui::Dummy(ImVec2(0, w::S(14)));
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}

struct Entry {
    const char* label;
    bool arrow = false;
    bool danger = false;
};

// The card of the context menu: a title with a health bar, then the actions; a second card opens beside it.
void draw_card(ImVec2 size) {
    float t = ease(g.card_t);
    if (t <= 0.001f) return;
    static const Entry main_entries[] = {{"Search", false}, {"Take cash", false}, {"Take weapon", false}, {"Behaviour", true},
                                         {"Health", true}, {"Appearance", true}, {"Wardrobe", true}, {"Delete", false, true}};
    static const Entry sub_entries[3][4] = {
        {{"Wander"}, {"Calm down"}, {"Follow me"}, {"Attack me"}},
        {{"Heal"}, {"Kill"}, {"Invincible"}, {"Vulnerable"}},
        {{"Invisible"}, {"Visible"}, {"Transparent"}, {"Opaque"}}};
    float width = w::S(250), pad = w::S(8);
    float header = w::S(62);
    float height = header + pad + (w::S(34) + ImGui::GetStyle().ItemSpacing.y) * 8 + pad;
    ImVec2 at = g.card_at;
    at.x = std::min(at.x, size.x - width * 2 - w::S(20));
    at.y = std::min(at.y, size.y - height - w::S(10));
    float slide = (1.0f - t) * w::S(10);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, w::S(16));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, w::S(2)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.065f, 0.085f, 0.95f));
    ImGui::SetNextWindowPos(ImVec2(at.x, at.y + slide));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::Begin("##card", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    dl->AddRect(p, ImVec2(p.x + width, p.y + height), w::U32(ImVec4(1, 1, 1, 0.07f)), w::S(16));
    dl->AddRectFilledMultiColor(ImVec2(p.x + w::S(18), p.y), ImVec2(p.x + width - w::S(18), p.y + w::S(2)), w::U32(w::accent, 0.0f),
                                w::U32(w::accent, 0.95f), w::U32(w::accent, 0.95f), w::U32(w::accent, 0.0f));
    ImGui::SetCursorPos(ImVec2(w::S(12), w::S(10)));
    ImGui::PushFont(g_title);
    ImGui::TextColored(ImVec4(0.94f, 0.95f, 0.97f, 1), "Character");
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(w::S(12), w::S(36)));
    ImGui::BeginGroup();
    w::Bar(0.72f, ImVec2(width - w::S(24), w::S(6)), ImVec4(0.30f, 0.86f, 0.52f, 1));
    ImGui::EndGroup();
    ImGui::SetCursorPos(ImVec2(pad, header));
    float row_width = width - 2 * pad;
    int hovered_sub = -1;
    for (int i = 0; i < 8; ++i) {
        if (w::Row(main_entries[i].label, row_width, main_entries[i].arrow, main_entries[i].danger))
            bridge::say(std::string(main_entries[i].label));
        if (main_entries[i].arrow && ImGui::IsItemHovered()) hovered_sub = i == 3 ? 0 : i == 4 ? 1 : i == 5 ? 2 : -1;
    }
    ImGui::End();
    if (hovered_sub >= 0) g.card_sub = hovered_sub;
    // The sub-menu, a second card at the side.
    static float sub_t = 0;
    sub_t = std::clamp(sub_t + ImGui::GetIO().DeltaTime * (g.card_sub >= 0 ? 7.0f : -7.0f), 0.0f, 1.0f);
    if (sub_t > 0.001f && g.card_sub >= 0) {
        float st = ease(sub_t);
        float sh = pad * 2 + (w::S(34) + w::S(2)) * 4;
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t * st);
        ImGui::SetNextWindowPos(ImVec2(at.x + width + w::S(8) - (1 - st) * w::S(14), at.y + slide + header + w::S(34) * 3));
        ImGui::SetNextWindowSize(ImVec2(width, sh));
        ImGui::Begin("##sub", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
        ImVec2 sp = ImGui::GetWindowPos();
        ImGui::GetWindowDrawList()->AddRect(sp, ImVec2(sp.x + width, sp.y + sh), w::U32(ImVec4(1, 1, 1, 0.07f)), w::S(16));
        for (int i = 0; i < 4; ++i)
            if (w::Row(sub_entries[g.card_sub][i].label, row_width)) bridge::say(sub_entries[g.card_sub][i].label);
        bool inside = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        ImGui::End();
        ImGui::PopStyleVar();
        (void)inside;
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(6);
}

void draw_toasts(ImVec2 size) {
    auto list = bridge::toasts();
    double now = bridge::now();
    float y = w::S(36);
    for (auto& t : list) {
        float age = static_cast<float>(now - t.born);
        float in = ease(std::clamp(age / 0.25f, 0.0f, 1.0f)), out = ease(std::clamp((3.0f - age) / 0.4f, 0.0f, 1.0f));
        float a = in * out;
        ImVec2 ts = ImGui::CalcTextSize(t.text.c_str());
        float w2 = ts.x + w::S(44), h2 = w::S(40);
        ImVec2 a0((size.x - w2) * 0.5f, y - (1 - in) * w::S(14)), a1(a0.x + w2, a0.y + h2);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled(a0, a1, w::U32(ImVec4(0.055f, 0.065f, 0.085f, 0.95f), a), h2 * 0.5f);
        dl->AddRect(a0, a1, w::U32(w::accent, 0.45f * a), h2 * 0.5f, 0, w::S(1.2f));
        dl->AddCircleFilled(ImVec2(a0.x + w::S(18), (a0.y + a1.y) * 0.5f), w::S(4), w::U32(w::accent, a));
        dl->AddText(ImVec2(a0.x + w::S(30), a0.y + (h2 - ts.y) * 0.5f), w::U32(ImVec4(0.93f, 0.94f, 0.96f, 1), a), t.text.c_str());
        y += h2 + w::S(8);
    }
}

void draw_hint(ImVec2 size, float t) {
    if (t <= 0.001f) return;
    const char* text = "Right-click an object, a character or the ground";
    ImVec2 ts = ImGui::CalcTextSize(text);
    float w2 = ts.x + w::S(36), h2 = w::S(34);
    ImVec2 a0((size.x - w2) * 0.5f, size.y - w::S(80) + (1 - t) * w::S(12)), a1(a0.x + w2, a0.y + h2);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(a0, a1, w::U32(ImVec4(0.055f, 0.065f, 0.085f, 0.9f), t), h2 * 0.5f);
    dl->AddText(ImVec2(a0.x + w::S(18), a0.y + (h2 - ts.y) * 0.5f), w::U32(ImVec4(0.8f, 0.83f, 0.88f, 1), t), text);
}
}  // namespace

namespace ui {
void set_fonts(ImFont* body, ImFont* title) {
    g_body = body;
    g_title = title;
}

void init_style() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.AntiAliasedFill = true;
    s.AntiAliasedLines = true;
    s.AntiAliasedLinesUseTex = true;
    s.CircleTessellationMaxError = 0.2f;
    s.WindowPadding = ImVec2(10, 10);
    s.ItemSpacing = ImVec2(8, 4);
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = ImVec4(0.91f, 0.92f, 0.93f, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(0.52f, 0.56f, 0.62f, 1);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1, 1, 1, 0.14f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1, 1, 1, 0.25f);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(1, 1, 1, 0.35f);
}

void preview(int page, bool context, bool panel) {
    g.page = page;
    g.panel = panel;
    g.card = context;
    g.preview = true;
    g.card_at = ImVec2(0.52f * 1920, 0.30f * 1080);
}

bool panel_open() { return g.panel; }

bool wants_frame() {
    return input::capturing() || g.panel || g.panel_t > 0.002f || g.card_t > 0.002f || g.context_t > 0.002f || !bridge::toasts().empty();
}

void draw(ImVec2 size, const Snapshot& game) {
    ImGuiIO& io = ImGui::GetIO();
    w::scale = std::max(0.6f, size.y / 1080.0f);
    if (g_body) ImGui::PushFont(g_body);

    // Keys.
    if (input::take_panel_key()) g.panel = !g.panel;
    if (input::take_escape()) g.panel = false;
    bool context = input::context_held();
    input::set_panel_open(g.panel);
    input::set_enabled(!g.panel && !input::busy());

    // Everything eases.
    float dt = io.DeltaTime;
    auto approach = [&](float& v, bool on, float speed) { v = std::clamp(v + dt * speed * (on ? 1.0f : -1.0f), 0.0f, 1.0f); };
    approach(g.panel_t, g.panel, 6.5f);
    approach(g.context_t, context, 8.0f);
    if (context && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !ImGui::GetIO().WantCaptureMouse) {
        g.card = true;
        g.card_at = io.MousePos;
        g.card_sub = -1;
    }
    if (!g.preview && !context) g.card = false; // it closes when the key is let go
    approach(g.card_t, g.card, 9.0f);

    // The accent eases from one colour to the next.
    ImVec4 want = kAccents[std::clamp(g.o.accent, 0, 4)];
    float k = 1.0f - std::exp(-10.0f * dt);
    g.accent_now = w::mix(g.accent_now, want, k);
    w::accent = g.accent_now;

    draw_panel(size, game);
    draw_card(size);
    draw_hint(size, ease(g.context_t) * (g.card ? 0.0f : 1.0f));
    draw_toasts(size);
    if (input::capturing() || g.panel_t > 0.01f) w::DrawCursor(ImGui::GetForegroundDrawList(), io.MousePos, std::max(0.8f, w::scale * 1.15f));
    if (g_body) ImGui::PopFont();
}
}  // namespace ui
