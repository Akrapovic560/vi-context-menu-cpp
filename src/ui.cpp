#include "imgui_internal.h"
#include "ui.hpp"
#include "input.hpp"
#include "features.hpp"
#include "game.hpp"
#include "menu.hpp"
#include "overlay.hpp"
#include "pages.hpp"
#include "settings.hpp"
#include "wardrobe.hpp"
#include "widgets.hpp"
#include <algorithm>
#include <cmath>

namespace {
ImFont* g_body = nullptr;
ImFont* g_title = nullptr;

struct State {
    Options& o = g_options;
    bool panel = false;
    int page = 0;
    float panel_t = 0, context_t = 0;
    bool card = false, preview = false;
    ImVec4 accent_now = ImVec4(0.31f, 0.82f, 0.77f, 1.0f);
};
State g;

const ImVec4 kAccents[5] = {
    ImVec4(0x4F / 255.f, 0xD1 / 255.f, 0xC5 / 255.f, 1), ImVec4(0x22 / 255.f, 0xE0 / 255.f, 0x5A / 255.f, 1),
    ImVec4(1.0f, 0x6F / 255.f, 0xB5 / 255.f, 1),         ImVec4(1.0f, 0x9F / 255.f, 0x43 / 255.f, 1),
    ImVec4(0x5B / 255.f, 0x9D / 255.f, 0xFF / 255.f, 1),
};
float ease(float t) { return t * t * (3.0f - 2.0f * t); }

const char* const kRail[] = {"Player", "Vehicle", "Garage", "Arsenal", "Character", "Chaos", "World", "Visuals", "Teleport", "Nearby", "Settings"};
constexpr int kRailCount = 11;
bool is_page(int page, const char* name) { return strcmp(kRail[page], name) == 0; }

char g_search[64] = "";

void draw_panel(ImVec2 size, const Snapshot& game) {
    float t = ease(g.panel_t);
    if (t <= 0.001f) return;
    float width = w::S(900), height = std::min(w::S(720), size.y - w::S(40));
    float lift = (1.0f - t) * w::S(18);
    ImVec2 pos((size.x - width) * 0.5f, (size.y - height) * 0.5f + lift);
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, w::S(18));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.065f, 0.085f, g.o.panel_opacity));
    ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    // Border and a thin accent line along the top.
    dl->AddRect(p, ImVec2(p.x + width, p.y + height), w::U32(ImVec4(1, 1, 1, 0.07f)), w::S(18));
    dl->AddRectFilledMultiColor(ImVec2(p.x + w::S(24), p.y), ImVec2(p.x + width - w::S(24), p.y + w::S(2)), w::U32(w::accent, 0.0f),
                                w::U32(w::accent, 0.9f), w::U32(w::accent, 0.9f), w::U32(w::accent, 0.0f));

    float rail = w::S(206);
    // The rail: title, tabs, health, eject.
    ImGui::SetCursorPos(ImVec2(w::S(22), w::S(20)));
    ImGui::PushFont(g_title);
    ImGui::TextColored(ImVec4(0.94f, 0.95f, 0.97f, 1), "VI Context Menu");
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(w::S(22), w::S(50)));
    ImGui::TextDisabled("C++ / Dear ImGui");
    ImGui::SetCursorPos(ImVec2(w::S(14), w::S(86)));
    ImGui::BeginChild("##tabs", ImVec2(rail - w::S(28), w::S(44) * kRailCount + w::S(8)), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    for (int i = 0; i < kRailCount; ++i)
        if (w::Tab(kRail[i], g.page == i && !g_search[0])) {
            g.page = i;
            g_search[0] = 0;
        }
    ImGui::EndChild();

    ImGui::SetCursorPos(ImVec2(w::S(22), height - w::S(100)));
    ImGui::BeginGroup();
    ImGui::TextDisabled(game.in_game ? "Health" : "Not in game");
    w::Bar(game.max_health > 0 ? game.health / game.max_health : 0, ImVec2(rail - w::S(44), w::S(7)), ImVec4(0.30f, 0.86f, 0.52f, 1));
    ImGui::EndGroup();
    ImGui::SetCursorPos(ImVec2(w::S(14), height - w::S(62)));
    if (w::Button("Eject", ImVec2(rail - w::S(28), w::S(40)))) bridge::request_eject();

    dl->AddLine(ImVec2(p.x + rail, p.y + w::S(20)), ImVec2(p.x + rail, p.y + height - w::S(20)), w::U32(ImVec4(1, 1, 1, 0.07f)));

    // The header of the page: its title and the search field. Typing anywhere goes to the search.
    bool searching = g_search[0] != 0;
    int shown_index = searching ? -1 : g.page;
    static int shown_page = -2;
    static float page_t = 1.0f;
    if (shown_page != shown_index) { shown_page = shown_index; page_t = 0.0f; }
    page_t = std::min(1.0f, page_t + ImGui::GetIO().DeltaTime * 5.0f);
    float pe = ease(page_t);
    ImGui::SetCursorPos(ImVec2(rail + w::S(16) + (1 - pe) * w::S(22), w::S(16)));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t * pe);
    ImGui::PushFont(g_title);
    ImGui::TextColored(ImVec4(0.94f, 0.95f, 0.97f, 1), "%s", searching ? "Search" : kRail[g.page]);
    ImGui::PopFont();
    ImGui::PopStyleVar();

    float field = w::S(250);
    ImGui::SetCursorPos(ImVec2(width - field - w::S(24), w::S(14)));
    // A key typed with nothing focused starts the search.
    if (!ImGui::GetIO().InputQueueCharacters.empty() && !ImGui::IsAnyItemActive() && !(is_page(g.page, "Garage") || is_page(g.page, "Character") || is_page(g.page, "Arsenal"))) ImGui::SetKeyboardFocusHere();
    w::Input("##search", "Search every feature...", g_search, sizeof g_search, field);

    ImGui::SetCursorPos(ImVec2(rail + w::S(10) + (1 - pe) * w::S(22), w::S(62)));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t * pe);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, w::S(6));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, w::S(3));
    ImGui::BeginChild("##page", ImVec2(width - rail - w::S(22), height - w::S(76)), false, ImGuiWindowFlags_NoBackground);
    if (searching) {
        features::draw_matches(g_search);
    } else if (is_page(g.page, "Garage")) {
        pages::garage();
    } else if (is_page(g.page, "Nearby")) {
        pages::nearby(game);
    } else if (is_page(g.page, "Character")) {
        pages::character();
    } else {
        features::draw_page(kRail[g.page]);
        if (is_page(g.page, "Arsenal")) pages::weapons();
    }
    ImGui::Dummy(ImVec2(0, w::S(14)));
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}

// ---- the context menu ----------------------------------------------------------------------------

// The target the open card is about, what it offers, and which entries are open (one per level).
struct Card {
    Target target;
    std::vector<menu::Item> items;
    std::vector<int> open;   // index opened at each level, -1 when none
    ImVec2 at{0, 0};
    bool left = false;       // the levels open towards the left when the right side is full
    float level_t[4] = {0, 0, 0, 0};
};
Card g_card;
float g_card_t = 0;

// A marker where the cursor aims: a ring that breathes, with the name of what is there.
void draw_hover(ImVec2 size, const Snapshot& game) {
    const Target& t = game.hover;
    static float seen = 0;
    bool has = t.kind != Kind::None && t.on_screen && input::context_held() && !g.card;
    seen = std::clamp(seen + ImGui::GetIO().DeltaTime * (has ? 9.0f : -9.0f), 0.0f, 1.0f);
    if (seen <= 0.001f) return;
    static Target last;
    if (has) last = t;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 c(last.sx * size.x, last.sy * size.y);
    float a = ease(seen), pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.0f);
    float r = w::S(9) + w::S(3) * pulse;
    dl->AddCircle(c, r + w::S(5), w::U32(w::accent, 0.18f * a), 32, w::S(5));
    dl->AddCircle(c, r, w::U32(w::accent, 0.95f * a), 32, w::S(2));
    dl->AddCircleFilled(c, w::S(2.5f), w::U32(w::accent, a));
    std::string text = game::title(last);
    ImVec2 ts = ImGui::CalcTextSize(text.c_str());
    ImVec2 a0(c.x + w::S(22), c.y - ts.y * 0.5f - w::S(7)), a1(a0.x + ts.x + w::S(24), a0.y + ts.y + w::S(14));
    a0.x = std::min(a0.x, size.x - (a1.x - a0.x) - w::S(8));
    a1.x = a0.x + ts.x + w::S(24);
    dl->AddRectFilled(a0, a1, w::U32(ImVec4(0.055f, 0.065f, 0.085f, 0.92f), a), (a1.y - a0.y) * 0.5f);
    dl->AddRect(a0, a1, w::U32(w::accent, 0.4f * a), (a1.y - a0.y) * 0.5f, 0, w::S(1.2f));
    dl->AddText(ImVec2(a0.x + w::S(12), a0.y + w::S(7)), w::U32(ImVec4(0.93f, 0.94f, 0.96f, 1), a), text.c_str());
}

void open_card(ImVec2 at, const Target& target, bool in_vehicle) {
    g_card.target = target;
    g_card.items = menu::build(target, in_vehicle);
    g_card.open.clear();
    g_card.at = at;
    g.card = true;
    for (float& t : g_card.level_t) t = 0;
    bridge::set_card(true, target);
}

void close_card() {
    g.card = false;
    bridge::set_card(false, Target{});
}

const std::vector<menu::Item>* level_items(int level) {
    const std::vector<menu::Item>* list = &g_card.items;
    for (int i = 0; i < level; ++i) {
        if (i >= static_cast<int>(g_card.open.size()) || g_card.open[i] < 0) return nullptr;
        list = &(*list)[g_card.open[i]].children;
    }
    return list;
}

// One card of the menu. Returns the rectangle it took.
ImRect draw_level(int level, ImVec2 pos, float width, float alpha, const std::vector<menu::Item>& items, bool with_header, ImVec2 size) {
    float pad = w::S(8), row = w::S(34), gap = w::S(2);
    float header = 0;
    std::vector<std::string> lines;
    float fraction = -1;
    if (with_header) {
        auto info = bridge::info();
        lines = info.lines;
        fraction = info.health;
        header = w::S(46) + (g.o.info_card ? lines.size() * (ImGui::GetFontSize() * 0.9f + w::S(2)) + w::S(8) : 0.0f);
        if (fraction >= 0) header += w::S(10);
    }
    int visible = std::min<int>(static_cast<int>(items.size()), 10);
    float list_h = visible * (row + gap);
    float height = header + list_h + pad * 2;
    if (pos.y + height > size.y - w::S(8)) pos.y = std::max(w::S(8), size.y - w::S(8) - height);
    char id[32];
    snprintf(id, sizeof id, "##level%d", level);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, w::S(16));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, gap));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.065f, 0.085f, 0.95f));
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                                  ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    dl->AddRect(p, ImVec2(p.x + width, p.y + height), w::U32(ImVec4(1, 1, 1, 0.07f)), w::S(16));
    dl->AddRectFilledMultiColor(ImVec2(p.x + w::S(18), p.y), ImVec2(p.x + width - w::S(18), p.y + w::S(2)), w::U32(w::accent, 0.0f),
                                w::U32(w::accent, 0.95f), w::U32(w::accent, 0.95f), w::U32(w::accent, 0.0f));
    if (with_header) {
        ImGui::SetCursorPos(ImVec2(w::S(12), w::S(9)));
        ImGui::PushFont(g_title);
        ImGui::TextColored(ImVec4(0.94f, 0.95f, 0.97f, 1), "%s", game::title(g_card.target).c_str());
        ImGui::PopFont();
        float y = w::S(36);
        if (fraction >= 0) {
            ImGui::SetCursorPos(ImVec2(w::S(12), y));
            ImGui::BeginGroup();
            w::Bar(fraction, ImVec2(width - w::S(24), w::S(6)), ImVec4(0.30f, 0.86f, 0.52f, 1));
            ImGui::EndGroup();
            y += w::S(10);
        }
        if (g.o.info_card) {
            for (const std::string& line : lines) {
                ImGui::SetCursorPos(ImVec2(w::S(12), y));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.66f, 0.72f, 1));
                ImGui::TextUnformatted(line.c_str());
                ImGui::PopStyleColor();
                y += ImGui::GetFontSize() * 0.9f + w::S(2);
            }
        }
    }
    ImGui::SetCursorPos(ImVec2(pad, header + pad));
    ImGui::BeginChild("##rows", ImVec2(width - 2 * pad, list_h), false, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, gap));
    float row_width = width - 2 * pad;
    int hovered = -1;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const menu::Item& item = items[i];
        if (item.section) {
            ImGui::Dummy(ImVec2(0, w::S(4)));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(w::accent.x, w::accent.y, w::accent.z, 0.9f));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w::S(8));
            ImGui::TextUnformatted(item.label.c_str());
            ImGui::PopStyleColor();
            continue;
        }
        bool clicked = w::Row(item.label.c_str(), row_width - (items.size() > 10 ? w::S(8) : 0), !item.children.empty(), item.danger);
        if (ImGui::IsItemHovered()) hovered = i;
        if (hovered == i) {
            // The next level opens beside the row.
            if (static_cast<int>(g_card.open.size()) <= level) g_card.open.resize(level + 1, -1);
            if (!item.children.empty()) {
                if (g_card.open[level] != i) {
                    g_card.open[level] = i;
                    g_card.open.resize(level + 1);
                    for (int l = level + 1; l < 4; ++l) g_card.level_t[l] = 0;
                }
                ImVec2 rmin = ImGui::GetItemRectMin();
                static ImVec2 anchor[4];
                anchor[level] = ImVec2(rmin.x, rmin.y);
                ImGui::GetStateStorage()->SetFloat(ImGui::GetID("anchor_y"), rmin.y);
                ImGui::GetStateStorage()->SetFloat(ImGui::GetID("anchor_x"), rmin.x);
            } else if (g_card.open.size() > static_cast<size_t>(level) && g_card.open[level] >= 0) {
                g_card.open.resize(level);
            }
        }
        if (clicked && item.run) {
            Target target = g_card.target;
            menu::Run run = item.run;
            bridge::post([run, target](const ViceHook& h) { run(target, h); });
            close_card();
        }
    }
    ImGui::PopStyleVar();
    // The wheel scrolls long lists.
    if (items.size() > 10 && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseWheel * (row + gap) * 2);
    }
    ImGui::EndChild();
    ImRect rect(p, ImVec2(p.x + width, p.y + height));
    float anchor_y = ImGui::GetStateStorage()->GetFloat(ImGui::GetID("anchor_y"), pos.y);
    ImGui::GetStateStorage()->SetFloat(ImGui::GetID("anchor_out"), anchor_y);
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(5);
    return rect;
}

void draw_card(ImVec2 size) {

    g_card_t = std::clamp(g_card_t + ImGui::GetIO().DeltaTime * (g.card ? 9.0f : -9.0f), 0.0f, 1.0f);
    if (g_card_t <= 0.001f) return;
    float t = ease(g_card_t);
    float width = w::S(262), gap = w::S(8);
    ImVec2 at = g_card.at;
    int levels = 1;
    for (size_t i = 0; i < g_card.open.size(); ++i) if (g_card.open[i] >= 0) ++levels;
    levels = std::min(levels, 4);
    // Towards the right while it fits, else towards the left.
    g_card.left = at.x + width * 3 + gap * 2 > size.x;
    at.x = std::clamp(at.x, w::S(8), size.x - width - w::S(8));
    float slide = (1.0f - t) * w::S(10);
    float prev_y = at.y;
    ImRect first = draw_level(0, ImVec2(at.x, at.y + slide), width, t, g_card.items, true, size);
    prev_y = first.Min.y;
    ImRect last = first;
    for (int level = 1; level < levels; ++level) {
        const auto* items = level_items(level);
        if (!items || items->empty()) break;
        float lt = g_card.level_t[level] = std::min(1.0f, g_card.level_t[level] + ImGui::GetIO().DeltaTime * 8.0f);
        float e = ease(lt);
        // Beside the row that opened it.
        float row_y = ImGui::GetStateStorage()->GetFloat(ImGui::GetID("anchor_out"), prev_y);
        float x = g_card.left ? last.Min.x - gap - width + (1 - e) * w::S(14) : last.Max.x + gap - (1 - e) * w::S(14);
        last = draw_level(level, ImVec2(x, row_y - w::S(8)), width, t * e, *items, false, size);
    }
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
    g.preview = true;
    if (context) {
        Target t;
        t.kind = Kind::Ped;
        t.distance = 7;
        t.at = {0, 0, 0};
        open_card(ImVec2(0.52f * 1920, 0.30f * 1080), t, false);
        bridge::set_info({{"Demo character", "Model 0x1A2B3C4D5E6F7788", "Health 72 / 100", "X 412.30   Y -88.15", "Z 12.40   Heading 213 deg"}, 0.72f});
    }
}

bool panel_open() { return g.panel; }

bool wants_frame() {
    return input::capturing() || overlay::active() || input::panel_key_pending() || g.panel || g.panel_t > 0.002f || g_card_t > 0.002f || g.context_t > 0.002f || !bridge::toasts().empty();
}

void draw(ImVec2 size, const Snapshot& game) {
    ImGuiIO& io = ImGui::GetIO();
    w::scale = std::max(0.5f, size.y / 1080.0f * g.o.ui_scale);
    if (g_body) ImGui::PushFont(g_body);

    // Keys.
    if (input::take_panel_key()) g.panel = !g.panel;
    if (input::take_escape()) g.panel = false;
    bool context = input::context_held();
    input::set_panel_open(g.panel);

    // Everything eases.
    float dt = io.DeltaTime;
    auto approach = [&](float& v, bool on, float speed) { v = std::clamp(v + dt * speed * (on ? 1.0f : -1.0f), 0.0f, 1.0f); };
    approach(g.panel_t, g.panel, 6.5f);
    approach(g.context_t, context, 8.0f);
    if (context && !g.card && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && game.hover.kind != Kind::None) {
        open_card(io.MousePos, game.hover, game.in_vehicle);
    } else if (g.card && !g.preview && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
        close_card();  // a click beside it closes it
    }
    if (!g.preview && !context && g.card) close_card();  // it closes when the key is let go
    draw_hover(size, game);
    approach(g_card_t, g.card, 9.0f);

    // The accent eases from one colour to the next.
    ImVec4 want = kAccents[std::clamp(g.o.accent, 0, 4)];
    float k = 1.0f - std::exp(-10.0f * dt);
    g.accent_now = w::mix(g.accent_now, want, k);
    w::accent = g.accent_now;

    {
        static bool wardrobe_asked = false;
        bool on_wardrobe = g.panel && is_page(g.page, "Character") && !g.preview;
        if (on_wardrobe && !wardrobe_asked) bridge::post([](const ViceHook& h) { wardrobe::open(h); });
        wardrobe_asked = on_wardrobe;
    }
    // What the script thread must look at, for the lists and the overlays.
    {
        bridge::Needs ask;
        if (g.panel && is_page(g.page, "Nearby") && !g_search[0]) {
            ask.peds = ask.cars = true;
            ask.range = 120.0f;
        }
        bridge::set_needs(ask);
    }
    overlay::draw(size, game, input::capturing());
    draw_panel(size, game);
    draw_card(size);
    draw_hint(size, ease(g.context_t) * (g.card ? 0.0f : 1.0f));
    draw_toasts(size);
    if (input::capturing() || g.panel_t > 0.01f) w::DrawCursor(ImGui::GetForegroundDrawList(), io.MousePos, std::max(0.8f, w::scale * 1.15f));
    if (g_body) ImGui::PopFont();
}
}  // namespace ui
