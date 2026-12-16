#include "overlay.hpp"
#include "game.hpp"
#include "settings.hpp"
#include "widgets.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
const ImVec4 kPerson(0.31f, 0.82f, 0.77f, 1), kArmed(1.0f, 0.30f, 0.30f, 1), kDead(0.54f, 0.56f, 0.60f, 1);
const ImVec4 kOpen(0.13f, 0.88f, 0.35f, 1), kLocked(1.0f, 0.62f, 0.26f, 1), kDriven(1.0f, 0.43f, 0.71f, 1);
constexpr float kPi = 3.14159265f;

ImVec2 operator+(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }

struct Screen {
    ImVec2 size;
    game::Camera cam;
    float aspect;
    bool project(Vec3 p, ImVec2* out) const {
        float x, y;
        if (!game::project(cam, p, aspect, &x, &y)) return false;
        *out = ImVec2(x * size.x, y * size.y);
        return x > -0.3f && x < 1.3f && y > -0.3f && y < 1.3f;
    }
};

// A line with a dark edge, so that it reads on any background.
void line(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec4 c, float alpha, float width) {
    dl->AddLine(a, b, w::U32(ImVec4(0, 0, 0, 0.75f), alpha), width + w::S(1.8f));
    dl->AddLine(a, b, w::U32(c, alpha), width);
}

void tag(ImDrawList* dl, ImVec2 center_top, const char* text, ImVec4 c, float alpha) {
    ImVec2 ts = ImGui::CalcTextSize(text);
    float pad = w::S(7);
    ImVec2 a(center_top.x - ts.x * 0.5f - pad, center_top.y - ts.y - pad * 1.5f), b(center_top.x + ts.x * 0.5f + pad, center_top.y - w::S(2));
    dl->AddRectFilled(a, b, w::U32(ImVec4(0.04f, 0.05f, 0.07f, 0.78f), alpha), (b.y - a.y) * 0.5f);
    dl->AddRect(a, b, w::U32(c, 0.5f * alpha), (b.y - a.y) * 0.5f, 0, w::S(1.0f));
    dl->AddText(ImVec2(a.x + pad, a.y + pad * 0.6f), w::U32(ImVec4(0.94f, 0.95f, 0.97f, 1), alpha), text);
}

const int kLinks[16][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 6}, {6, 7}, {1, 8}, {8, 9}, {9, 10}, {4, 11}, {11, 12}, {12, 13}, {4, 14}, {14, 15}, {15, 16}};

void esp_person(ImDrawList* dl, const Screen& sc, const NearPed& p, const Options& o, float range) {
    if (p.dead && !o.esp_dead) return;
    ImVec2 head, feet;
    if (!sc.project({p.pos.x, p.pos.y, p.pos.z + 0.9f}, &head) || !sc.project({p.pos.x, p.pos.y, p.pos.z - 1.0f}, &feet)) return;
    float fade = std::clamp(1.0f - (p.distance / range) * (p.distance / range) * 0.55f, 0.25f, 1.0f);
    ImVec4 c = p.dead ? kDead : p.armed ? kArmed : kPerson;
    float h = std::clamp(std::fabs(feet.y - head.y), w::S(8), sc.size.y * 0.9f), wd = h * 0.46f;
    float mid = (head.x + feet.x) * 0.5f, top = std::min(head.y, feet.y);
    ImVec2 a(mid - wd * 0.5f, top), b(mid + wd * 0.5f, top + h);

    if (o.esp_lines) line(dl, ImVec2(sc.size.x * 0.5f, sc.size.y), ImVec2(mid, b.y), c, 0.35f * fade, w::S(1.0f));

    bool drew_bones = false;
    if (o.esp_bones && p.has_bones) {
        ImVec2 pts[17];
        bool ok[17];
        for (int i = 0; i < 17; ++i) ok[i] = p.bone_ok[i] && sc.project(p.bone[i], &pts[i]);
        for (auto& l : kLinks)
            if (ok[l[0]] && ok[l[1]]) line(dl, pts[l[0]], pts[l[1]], c, fade, w::S(1.6f));
        if (ok[0] && ok[1]) {
            float r = std::max(w::S(3), std::hypot(pts[0].x - pts[1].x, pts[0].y - pts[1].y));
            dl->AddCircle(pts[0], r + w::S(0.9f), w::U32(ImVec4(0, 0, 0, 0.75f), fade), 20, w::S(3.4f));
            dl->AddCircle(pts[0], r, w::U32(c, fade), 20, w::S(1.6f));
        }
        drew_bones = true;
    }
    if (o.esp_peds) {
        // Only the corners, as overlays usually draw them.
        float cw = (b.x - a.x) * 0.28f, ch = (b.y - a.y) * 0.2f;
        const ImVec2 corner[4] = {{a.x, a.y}, {b.x, a.y}, {a.x, b.y}, {b.x, b.y}};
        for (int i = 0; i < 4; ++i) {
            float dx = (i & 1) ? -cw : cw, dy = (i & 2) ? -ch : ch;
            line(dl, corner[i], ImVec2(corner[i].x + dx, corner[i].y), c, fade, w::S(1.6f));
            line(dl, corner[i], ImVec2(corner[i].x, corner[i].y + dy), c, fade, w::S(1.6f));
        }
        if (o.esp_health && !p.dead && p.max_health > 0) {
            float share = std::clamp(p.health / p.max_health, 0.0f, 1.0f);
            float x = a.x - w::S(6);
            dl->AddRectFilled(ImVec2(x - w::S(2), a.y - w::S(1)), ImVec2(x + w::S(2), b.y + w::S(1)), w::U32(ImVec4(0, 0, 0, 0.7f), fade), w::S(2));
            ImVec4 hc = share > 0.5f ? kOpen : share > 0.25f ? kLocked : kArmed;
            dl->AddRectFilled(ImVec2(x - w::S(1), b.y - (b.y - a.y) * share), ImVec2(x + w::S(1), b.y), w::U32(hc, fade), w::S(1));
        }
        if (o.esp_names) {
            char text[48];
            if (p.dead) snprintf(text, sizeof text, "Dead  %.0f m", p.distance);
            else if (p.armed) snprintf(text, sizeof text, "Armed  %.0f m", p.distance);
            else snprintf(text, sizeof text, "%.0f m", p.distance);
            tag(dl, ImVec2(mid, a.y), text, c, fade);
        }
    }
    (void)drew_bones;
}

void esp_car(ImDrawList* dl, const Screen& sc, const NearCar& car, const Options& o, float range) {
    float fade = std::clamp(1.0f - (car.distance / range) * (car.distance / range) * 0.55f, 0.25f, 1.0f);
    ImVec4 c = car.driven ? kDriven : car.locked ? kLocked : kOpen;
    float flat = std::max(0.001f, std::hypot(car.forward.x, car.forward.y));
    float fx = car.forward.x / flat, fy = car.forward.y / flat;
    const float wide = 1.0f, lng = 2.3f, low = 0.6f, high = 0.9f;
    auto corner = [&](int i, float z, ImVec2* out) {
        static const float s[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        float side = s[i % 4][0], ahead = s[i % 4][1];
        return sc.project({car.pos.x + fy * side * wide + fx * ahead * lng, car.pos.y - fx * side * wide + fy * ahead * lng, car.pos.z + z}, out);
    };
    for (int i = 0; i < 4; ++i) {
        ImVec2 a0, a1, b0, b1;
        bool ok = corner(i, -low, &a0) & corner(i + 1, -low, &a1) & corner(i, high, &b0) & corner(i + 1, high, &b1);
        if (!ok) continue;
        line(dl, a0, a1, c, fade, w::S(1.3f));
        line(dl, b0, b1, c, fade, w::S(1.3f));
        line(dl, a0, b0, c, fade, w::S(1.3f));
    }
    ImVec2 top;
    if (o.esp_names && sc.project({car.pos.x, car.pos.y, car.pos.z + 1.3f}, &top)) {
        char text[96];
        if (!car.name.empty() && car.price > 0) snprintf(text, sizeof text, "%s  %.0f m  %d $", car.name.c_str(), car.distance, car.price);
        else if (!car.name.empty()) snprintf(text, sizeof text, "%s  %.0f m", car.name.c_str(), car.distance);
        else snprintf(text, sizeof text, "%.0f m", car.distance);
        tag(dl, top, text, c, fade);
    }
}

void draw_radar(ImDrawList* dl, ImVec2 size, const Snapshot& s, const Options& o) {
    float R = w::S(o.radar_size) * 0.5f, margin = w::S(26);
    ImVec2 c(margin + R, size.y - margin - R - w::S(40));
    float yaw = s.view.yaw, fx = -std::sin(yaw), fy = std::cos(yaw), rx = std::cos(yaw), ry = std::sin(yaw);
    dl->AddCircleFilled(c, R + w::S(3), w::U32(ImVec4(0, 0, 0, 0.35f)), 64);
    dl->AddCircleFilled(c, R, w::U32(ImVec4(0.04f, 0.055f, 0.075f, 0.78f)), 64);
    for (float k : {1.0f / 3, 2.0f / 3}) dl->AddCircle(c, R * k, w::U32(ImVec4(1, 1, 1, 0.07f)), 48, w::S(1));
    dl->AddLine(ImVec2(c.x - R, c.y), ImVec2(c.x + R, c.y), w::U32(ImVec4(1, 1, 1, 0.06f)));
    dl->AddLine(ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R), w::U32(ImVec4(1, 1, 1, 0.06f)));
    // A sweep that turns, and fades behind it.
    float t = static_cast<float>(ImGui::GetTime()), sweep = std::fmod(t * 1.1f, 2 * kPi);
    for (int i = 0; i < 18; ++i) {
        float a0 = sweep - i * 0.045f, a1 = sweep - (i + 1) * 0.045f;
        dl->AddTriangleFilled(c, ImVec2(c.x + std::cos(a0) * R, c.y + std::sin(a0) * R), ImVec2(c.x + std::cos(a1) * R, c.y + std::sin(a1) * R),
                              w::U32(w::accent, 0.16f * (1.0f - i / 18.0f)));
    }
    dl->AddCircle(c, R, w::U32(w::accent, 0.55f), 64, w::S(1.6f));

    auto place = [&](Vec3 p, ImVec2* out, bool* edge) {
        float dx = p.x - s.position.x, dy = p.y - s.position.y;
        float x = dx * rx + dy * ry, y = -(dx * fx + dy * fy);
        float scale = R / o.radar_range;
        ImVec2 v(x * scale, y * scale);
        float len = std::hypot(v.x, v.y);
        *edge = len > R - w::S(5);
        if (*edge) { v.x *= (R - w::S(5)) / len; v.y *= (R - w::S(5)) / len; }
        *out = ImVec2(c.x + v.x, c.y + v.y);
    };
    for (const NearCar& car : s.cars) {
        ImVec2 q;
        bool edge;
        place(car.pos, &q, &edge);
        ImVec4 col = car.driven ? kDriven : car.locked ? kLocked : kOpen;
        float r = w::S(3.4f);
        dl->AddRectFilled(ImVec2(q.x - r, q.y - r), ImVec2(q.x + r, q.y + r), w::U32(col, edge ? 0.4f : 0.95f), w::S(1.5f));
    }
    for (const NearPed& p : s.peds) {
        if (p.dead && !o.esp_dead) continue;
        ImVec2 q;
        bool edge;
        place(p.pos, &q, &edge);
        ImVec4 col = p.dead ? kDead : p.armed ? kArmed : kPerson;
        if (p.armed && !p.dead) dl->AddCircle(q, w::S(4) + w::S(4) * (0.5f + 0.5f * std::sin(t * 6.0f)), w::U32(col, 0.5f), 16, w::S(1.2f));
        dl->AddCircleFilled(q, w::S(p.dead ? 2.2f : 3.0f), w::U32(col, edge ? 0.4f : 0.95f), 12);
    }
    // The player at the centre, and the view cone.
    dl->AddTriangleFilled(ImVec2(c.x, c.y - w::S(7)), ImVec2(c.x - w::S(5), c.y + w::S(5)), ImVec2(c.x + w::S(5), c.y + w::S(5)), w::U32(ImVec4(1, 1, 1, 0.95f)));
    float cone = 0.5f * (s.view.fov * kPi / 180.0f) * s.view.aspect;
    for (float a : {-cone, cone}) {
        float ang = -kPi / 2 + a;
        dl->AddLine(c, ImVec2(c.x + std::cos(ang) * R, c.y + std::sin(ang) * R), w::U32(ImVec4(1, 1, 1, 0.16f)));
    }
    // North turns with the camera.
    ImVec2 np(c.x + (0 * rx + 1 * ry) * (R - w::S(11)), c.y - (0 * fx + 1 * fy) * (R - w::S(11)));
    ImVec2 ts = ImGui::CalcTextSize("N");
    dl->AddText(ImVec2(np.x - ts.x * 0.5f, np.y - ts.y * 0.5f), w::U32(w::accent), "N");
}

void draw_speedometer(ImDrawList* dl, ImVec2 size, const Snapshot& s) {
    float R = w::S(78);
    ImVec2 c(size.x * 0.5f, size.y - w::S(70));
    float a0 = kPi * 0.78f, a1 = kPi * 2.22f;
    dl->PathArcTo(c, R, a0, a1, 48);
    dl->PathStroke(w::U32(ImVec4(1, 1, 1, 0.08f)), 0, w::S(7));
    float share = std::clamp(s.speed / 300.0f, 0.0f, 1.0f);
    static float shown = 0;
    shown += (share - shown) * (1.0f - std::exp(-12.0f * ImGui::GetIO().DeltaTime));
    ImVec4 col = w::mix(w::accent, ImVec4(1.0f, 0.3f, 0.3f, 1), std::clamp((shown - 0.55f) / 0.45f, 0.0f, 1.0f));
    if (shown > 0.003f) {
        dl->PathArcTo(c, R, a0, a0 + (a1 - a0) * shown, 48);
        dl->PathStroke(w::U32(col), 0, w::S(7));
    }
    char text[16];
    snprintf(text, sizeof text, "%.0f", s.speed);
    ImFont* big = ImGui::GetIO().Fonts->Fonts.Size > 1 ? ImGui::GetIO().Fonts->Fonts[1] : nullptr;
    if (big) ImGui::PushFont(big);
    float fs = big ? big->FontSize * 1.9f : ImGui::GetFontSize() * 2.2f;
    ImVec2 ts = ImGui::CalcTextSize(text);
    ts.x *= fs / (big ? big->FontSize : ImGui::GetFontSize());
    dl->AddText(big ? big : ImGui::GetFont(), fs, ImVec2(c.x - ts.x * 0.5f, c.y - fs * 0.62f), w::U32(ImVec4(0.96f, 0.97f, 0.98f, 1)), text);
    if (big) ImGui::PopFont();
    ImVec2 us = ImGui::CalcTextSize("km/h");
    dl->AddText(ImVec2(c.x - us.x * 0.5f, c.y + w::S(14)), w::U32(ImVec4(0.6f, 0.64f, 0.7f, 1)), "km/h");
}

void draw_compass(ImDrawList* dl, ImVec2 size, const Snapshot& s) {
    float yaw_deg = std::fmod(-s.view.yaw * 180.0f / kPi + 720.0f, 360.0f);
    float width = w::S(460), cx = size.x * 0.5f, y = w::S(26), pxdeg = width / 120.0f;  // 120 degrees across
    dl->AddRectFilled(ImVec2(cx - width * 0.5f - w::S(10), y - w::S(6)), ImVec2(cx + width * 0.5f + w::S(10), y + w::S(34)), w::U32(ImVec4(0.04f, 0.05f, 0.07f, 0.55f)), w::S(18));
    static const char* const names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    for (int d = -75; d <= 75; ++d) {
        float deg = std::floor(yaw_deg) + d;
        int whole = static_cast<int>(std::fmod(deg + 720.0f, 360.0f));
        if (whole % 5) continue;
        float x = cx + (deg - yaw_deg) * pxdeg;
        float edge = 1.0f - std::clamp(std::fabs(x - cx) / (width * 0.5f), 0.0f, 1.0f);
        float fade = std::clamp(edge * 2.2f, 0.0f, 1.0f);
        bool major = whole % 45 == 0;
        float len = major ? w::S(11) : (whole % 15 == 0 ? w::S(7) : w::S(4));
        dl->AddLine(ImVec2(x, y + w::S(2)), ImVec2(x, y + w::S(2) + len), w::U32(major ? w::accent : ImVec4(1, 1, 1, 0.55f), fade), w::S(major ? 1.8f : 1.1f));
        if (major) {
            const char* name = names[whole / 45];
            ImVec2 ts = ImGui::CalcTextSize(name);
            dl->AddText(ImVec2(x - ts.x * 0.5f, y + w::S(14)), w::U32(ImVec4(0.95f, 0.96f, 0.98f, 1), fade), name);
        }
    }
    dl->AddTriangleFilled(ImVec2(cx, y - w::S(5)), ImVec2(cx - w::S(5), y - w::S(11)), ImVec2(cx + w::S(5), y - w::S(11)), w::U32(w::accent));
}

void chip(ImDrawList* dl, ImVec2 at, const char* text, bool right_align) {
    ImVec2 ts = ImGui::CalcTextSize(text);
    float pad = w::S(10);
    ImVec2 a(right_align ? at.x - ts.x - pad * 2 : at.x, at.y), b(a.x + ts.x + pad * 2, at.y + ts.y + pad);
    dl->AddRectFilled(a, b, w::U32(ImVec4(0.04f, 0.05f, 0.07f, 0.72f)), (b.y - a.y) * 0.5f);
    dl->AddText(ImVec2(a.x + pad, a.y + pad * 0.5f), w::U32(ImVec4(0.9f, 0.92f, 0.95f, 1)), text);
}
}  // namespace

namespace overlay {
bool active() {
    const Options& o = g_options;
    return o.esp_peds || o.esp_vehicles || o.esp_bones || o.radar || o.speedometer || o.compass || o.coords || o.fps || o.crosshair;
}

void draw(ImVec2 size, const Snapshot& s, bool menu_has_mouse) {
    const Options& o = g_options;
    if (!s.in_game) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    Screen sc{size, {s.view.at, s.view.pitch, s.view.yaw, s.view.fov}, size.x / std::max(1.0f, size.y)};
    if (s.view.valid && (o.esp_peds || o.esp_bones || o.esp_vehicles)) {
        if (o.esp_vehicles)
            for (const NearCar& car : s.cars) esp_car(dl, sc, car, o, o.esp_range);
        if (o.esp_peds || o.esp_bones)
            for (const NearPed& p : s.peds)
                if (p.distance <= o.esp_range) esp_person(dl, sc, p, o, o.esp_range);
    }
    if (o.radar && s.view.valid) draw_radar(dl, size, s, o);
    if (o.compass && s.view.valid) draw_compass(dl, size, s);
    if (o.speedometer) draw_speedometer(dl, size, s);
    if (o.coords) {
        char text[96];
        snprintf(text, sizeof text, "X %.1f   Y %.1f   Z %.1f   H %.0f", s.position.x, s.position.y, s.position.z, s.heading);
        chip(dl, ImVec2(w::S(22), w::S(22)), text, false);
    }
    if (o.fps) {
        char text[24];
        snprintf(text, sizeof text, "%.0f fps", ImGui::GetIO().Framerate);
        chip(dl, ImVec2(size.x - w::S(22), w::S(22)), text, true);
    }
    if (o.crosshair && !menu_has_mouse) {
        ImVec2 c(size.x * 0.5f, size.y * 0.5f);
        float gap = w::S(4), len = w::S(o.crosshair_size);
        for (int i = 0; i < 4; ++i) {
            float dx = (i == 0) - (i == 1), dy = (i == 2) - (i == 3);
            ImVec2 a(c.x + dx * gap, c.y + dy * gap), b(c.x + dx * (gap + len), c.y + dy * (gap + len));
            line(dl, a, b, w::accent, 1.0f, w::S(1.6f));
        }
        dl->AddCircleFilled(c, w::S(1.6f), w::U32(w::accent), 8);
    }
}
}  // namespace overlay
