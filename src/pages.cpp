#include "pages.hpp"
#include "data.hpp"
#include "game.hpp"
#include "natives.hpp"
#include "settings.hpp"
#include "widgets.hpp"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace {
using namespace nat;

bool has(const std::string& text, const char* needle) {
    if (!*needle) return true;
    std::string a = text, b = needle;
    for (auto& c : a) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    for (auto& c : b) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return a.find(b) != std::string::npos;
}

// A pill-shaped button that fits its text, to the right of a row.
bool pill(const char* label, ImVec2 at, bool danger = false) {
    ImVec2 ts = ImGui::CalcTextSize(label);
    ImVec2 size(ts.x + w::S(22), w::S(26));
    ImGui::SetCursorScreenPos(at);
    ImGuiID id = ImGui::GetID(label);
    ImGui::InvisibleButton(label, size);
    bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    float hot = w::Anim(id + 1, hovered ? 1.0f : 0.0f, 20.0f), press = w::Anim(id + 2, held ? 1.0f : 0.0f, 30.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float s = w::S(1.5f) * press;
    ImVec2 a(at.x + s, at.y + s), b(at.x + size.x - s, at.y + size.y - s);
    ImVec4 base = danger ? ImVec4(1.0f, 0.35f, 0.35f, 1) : w::accent;
    dl->AddRectFilled(a, b, w::U32(w::mix(ImVec4(1, 1, 1, 0.07f), base, 0.18f + 0.5f * hot)), size.y * 0.5f);
    dl->AddText(ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), w::U32(w::mix(ImVec4(0.8f, 0.83f, 0.88f, 1), ImVec4(1, 1, 1, 1), hot)), label);
    return ImGui::IsItemDeactivated() && hovered;
}

// A row of the lists: a title, a smaller line under it, and pills on the right (laid out by the caller).
struct RowSpace {
    ImVec2 min, max;
};

RowSpace begin_row(float height) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    ImGui::Dummy(ImVec2(width, height));
    return {p, ImVec2(p.x + width, p.y + height)};
}

void row_text(const RowSpace& r, const char* title, const char* sub, ImVec4 dot) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool hovered = ImGui::IsMouseHoveringRect(r.min, r.max);
    if (hovered) dl->AddRectFilled(r.min, r.max, w::U32(ImVec4(1, 1, 1, 0.045f)), w::S(10));
    dl->AddCircleFilled(ImVec2(r.min.x + w::S(18), (r.min.y + r.max.y) * 0.5f), w::S(4), w::U32(dot), 12);
    dl->AddText(ImVec2(r.min.x + w::S(32), r.min.y + w::S(6)), w::U32(ImVec4(0.92f, 0.93f, 0.95f, 1)), title);
    dl->AddText(ImVec2(r.min.x + w::S(32), r.min.y + w::S(6) + ImGui::GetFontSize() + w::S(1)), w::U32(ImVec4(0.52f, 0.56f, 0.62f, 1)), sub);
}

void toast_failed(bool ok, const char* what) { if (!ok) bridge::say(std::string("The game refused: ") + what); }
}  // namespace

namespace pages {
void garage() {
    static char query[48] = "";
    static int category = 0;  // 0 = every category
    static std::vector<std::string> cats;
    static std::vector<const char*> cat_names;
    if (cats.empty()) {
        cats.push_back("All");
        for (const auto& m : data::vehicles())
            if (std::find(cats.begin(), cats.end(), m.category) == cats.end()) cats.push_back(m.category);
        for (auto& c : cats) cat_names.push_back(c.c_str());
    }
    w::Toggle("Get in what I spawn", &g_options.enter_spawned);
    ImGui::Dummy(ImVec2(0, w::S(4)));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w::S(12));
    w::Input("##garage_search", "Search a vehicle...", query, sizeof query, ImGui::GetContentRegionAvail().x - w::S(24));
    ImGui::Dummy(ImVec2(0, w::S(4)));
    int picked = w::Chips("Category", cat_names.data(), static_cast<int>(cat_names.size()), category);
    if (picked >= 0) category = picked;

    std::vector<const data::Model*> shown;
    for (const auto& m : data::vehicles())
        if ((category == 0 || m.category == cats[category]) && (has(m.name, query) || has(m.category, query))) shown.push_back(&m);
    char count[48];
    snprintf(count, sizeof count, "%zu vehicles", shown.size());
    w::Section(count);

    float row = w::S(34), step = row + ImGui::GetStyle().ItemSpacing.y;
    ImGuiListClipper clip;
    clip.Begin(static_cast<int>(shown.size()), step);
    float width = ImGui::GetContentRegionAvail().x - w::S(4);
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const data::Model& m = *shown[i];
            ImGui::PushID(i);
            if (w::Row(m.name.c_str(), width, false, false, m.category.c_str())) {
                uint64_t key = m.key;
                std::string name = m.name;
                bridge::post([key, name](const ViceHook& h) {
                    bool ok = game::spawn_vehicle(h, key, g_options.enter_spawned);
                    if (ok) bridge::say(name + " spawned");
                    else toast_failed(false, name.c_str());
                });
            }
            ImGui::PopID();
        }
    }
}

void nearby(const Snapshot& s) {
    static int tab = 0;
    const char* names[] = {"Characters", "Vehicles"};
    int picked = w::Chips("Around you", names, 2, tab);
    if (picked >= 0) tab = picked;
    char head[64];
    snprintf(head, sizeof head, "%zu %s within %.0f m", tab == 0 ? s.peds.size() : s.cars.size(), tab == 0 ? "characters" : "vehicles", 120.0f);
    w::Section(head);
    float h = w::S(48);
    if (tab == 0) {
        for (size_t i = 0; i < s.peds.size(); ++i) {
            const NearPed& p = s.peds[i];
            ImGui::PushID(static_cast<int>(i));
            RowSpace r = begin_row(h);
            char title[48], sub[64];
            snprintf(title, sizeof title, p.dead ? "Body" : p.armed ? "Armed character" : "Character");
            snprintf(sub, sizeof sub, "%.0f m   health %.0f / %.0f", p.distance, std::max(0.0f, p.health), p.max_health);
            row_text(r, title, sub, p.dead ? ImVec4(0.54f, 0.56f, 0.6f, 1) : p.armed ? ImVec4(1, 0.3f, 0.3f, 1) : ImVec4(0.31f, 0.82f, 0.77f, 1));
            float x = r.max.x - w::S(8), y = r.min.y + (h - w::S(26)) * 0.5f;
            Entity e = p.entity;
            Target t;
            t.entity = e;
            t.kind = Kind::Ped;
            auto place = [&](const char* label, bool danger) {
                float width = ImGui::CalcTextSize(label).x + w::S(22);
                x -= width;
                bool hit = pill(label, ImVec2(x, y), danger);
                x -= w::S(6);
                return hit;
            };
            if (place("Delete", true)) bridge::post([t](const ViceHook& hk) { game::delete_entity(hk, t); });
            if (p.dead) {
                if (place("Revive", false)) bridge::post([e](const ViceHook& hk) { game::revive(hk, e); });
            } else {
                if (place("Kill", true)) bridge::post([e](const ViceHook& hk) { hk.call(SET_ENTITY_HEALTH, {E(e), I(0), E(game::ped(hk)), I(0), I(0)}); });
                if (place("Heal", false)) bridge::post([e](const ViceHook& hk) { game::restore_health(hk, e); });
            }
            if (place("Bring", false)) bridge::post([e](const ViceHook& hk) { game::bring_to_front(hk, e, 3.0f); });
            if (place("Go", false)) bridge::post([e](const ViceHook& hk) {
                Vec3 at = game::position(hk, e);
                game::jump_to(hk, {at.x + 1.5f, at.y, at.z + 0.5f});
            });
            ImGui::PopID();
        }
    } else {
        for (size_t i = 0; i < s.cars.size(); ++i) {
            const NearCar& c = s.cars[i];
            ImGui::PushID(static_cast<int>(i));
            RowSpace r = begin_row(h);
            char sub[96];
            snprintf(sub, sizeof sub, "%.0f m   %s%s", c.distance, c.driven ? "driven" : "empty", c.locked ? "   locked" : "");
            if (c.price > 0) snprintf(sub + strlen(sub), sizeof sub - strlen(sub), "   ~%d $", c.price);
            row_text(r, c.name.empty() ? "Vehicle" : c.name.c_str(), sub, c.driven ? ImVec4(1.0f, 0.43f, 0.71f, 1) : c.locked ? ImVec4(1.0f, 0.62f, 0.26f, 1) : ImVec4(0.13f, 0.88f, 0.35f, 1));
            float x = r.max.x - w::S(8), y = r.min.y + (h - w::S(26)) * 0.5f;
            Entity e = c.entity;
            Target t;
            t.entity = e;
            t.kind = Kind::Vehicle;
            auto place = [&](const char* label, bool danger) {
                x -= ImGui::CalcTextSize(label).x + w::S(22);
                bool hit = pill(label, ImVec2(x, y), danger);
                x -= w::S(6);
                return hit;
            };
            if (place("Delete", true)) bridge::post([t](const ViceHook& hk) { game::delete_entity(hk, t); });
            if (place("Unlock", false)) bridge::post([e](const ViceHook& hk) { hk.call(SET_VEHICLE_DOORS_LOCKED, {E(e), I(1)}); });
            if (place("Drive", false)) bridge::post([e](const ViceHook& hk) { game::take_wheel(hk, e); });
            if (place("Bring", false)) bridge::post([e](const ViceHook& hk) { game::bring_to_front(hk, e, 6.0f); });
            ImGui::PopID();
        }
    }
    if ((tab == 0 && s.peds.empty()) || (tab == 1 && s.cars.empty())) {
        ImGui::Dummy(ImVec2(0, w::S(24)));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w::S(12));
        ImGui::TextDisabled("Nothing around you right now.");
    }
}
}  // namespace pages
