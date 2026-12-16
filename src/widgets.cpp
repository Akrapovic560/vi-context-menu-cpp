#include "widgets.hpp"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace w {
ImVec4 accent = ImVec4(0.31f, 0.82f, 0.77f, 1.0f);
float scale = 1.0f;

static const ImVec4 kText = ImVec4(0.91f, 0.92f, 0.93f, 1.0f);
static const ImVec4 kDim = ImVec4(0.58f, 0.62f, 0.68f, 1.0f);

float Anim(ImGuiID id, float target, float speed) {
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float v = storage->GetFloat(id, target);
    float k = 1.0f - std::exp(-speed * ImGui::GetIO().DeltaTime);
    v += (target - v) * k;
    if (std::fabs(target - v) < 0.0005f) v = target;
    storage->SetFloat(id, v);
    return v;
}

static ImGuiID sub(ImGuiID id, int n) { return ImHashData(&n, sizeof n, id); }

bool Toggle(const char* label, bool* value, const char* hint) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x, height = S(hint ? 46 : 36);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    if (!ImGui::ItemAdd(box, id)) return false;
    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(box, id, &hovered, &held);
    if (pressed) *value = !*value;

    float on = Anim(sub(id, 1), *value ? 1.0f : 0.0f, 18.0f);
    float hot = Anim(sub(id, 2), hovered ? 1.0f : 0.0f, 20.0f);
    float press = Anim(sub(id, 3), held ? 1.0f : 0.0f, 30.0f);
    ImDrawList* dl = win->DrawList;
    float round = S(10);
    dl->AddRectFilled(box.Min, box.Max, U32(ImVec4(1, 1, 1, 0.055f), hot), round);

    ImVec2 text_at(box.Min.x + S(12), box.Min.y + (hint ? S(6) : (height - ImGui::GetFontSize()) * 0.5f));
    dl->AddText(text_at, U32(mix(kDim, kText, 0.55f + 0.45f * std::max(on, hot))), label);
    if (hint) dl->AddText(ImVec2(text_at.x, text_at.y + ImGui::GetFontSize() + S(1)), U32(kDim, 0.8f), hint);

    float tw = S(44), th = S(24), pad = S(3);
    ImVec2 t0(box.Max.x - tw - S(12), box.Min.y + (height - th) * 0.5f);
    ImVec2 t1(t0.x + tw, t0.y + th);
    ImVec4 off_color(0.23f, 0.25f, 0.30f, 1.0f);
    dl->AddRectFilled(t0, t1, U32(mix(off_color, accent, on)), th * 0.5f);
    if (on > 0.01f) dl->AddRect(ImVec2(t0.x - 1, t0.y - 1), ImVec2(t1.x + 1, t1.y + 1), U32(accent, 0.28f * on), th * 0.5f + 1, 0, S(3));
    float knob_r = (th - 2 * pad) * 0.5f * (1.0f + 0.12f * press);
    float cx = t0.x + pad + knob_r + (tw - 2 * pad - 2 * knob_r) * on;
    dl->AddCircleFilled(ImVec2(cx, t0.y + th * 0.5f + S(0.6f)), knob_r + S(1), U32(ImVec4(0, 0, 0, 0.30f)), 24);
    dl->AddCircleFilled(ImVec2(cx, t0.y + th * 0.5f), knob_r, U32(mix(ImVec4(0.86f, 0.88f, 0.92f, 1), ImVec4(1, 1, 1, 1), on)), 24);
    return pressed;
}

bool Slider(const char* label, float* value, float low, float high, const char* format, float step) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x, height = S(52);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    if (!ImGui::ItemAdd(box, id)) return false;
    bool hovered, held;
    ImGui::ButtonBehavior(box, id, &hovered, &held, ImGuiButtonFlags_PressedOnClick);

    float x0 = box.Min.x + S(12), x1 = box.Max.x - S(12), y = box.Max.y - S(15);
    bool changed = false;
    if (held) {
        float t = std::clamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.0f, 1.0f);
        float v = low + (high - low) * t;
        if (step > 0) v = std::round(v / step) * step;
        if (v != *value) { *value = v; changed = true; }
    }
    float fraction = std::clamp((*value - low) / (high - low), 0.0f, 1.0f);
    float shown = Anim(sub(id, 1), fraction, 28.0f);
    float hot = Anim(sub(id, 2), (hovered || held) ? 1.0f : 0.0f, 20.0f);
    ImDrawList* dl = win->DrawList;
    dl->AddRectFilled(box.Min, box.Max, U32(ImVec4(1, 1, 1, 0.055f), hot), S(10));
    ImVec2 text_at(box.Min.x + S(12), box.Min.y + S(7));
    dl->AddText(text_at, U32(mix(kDim, kText, 0.55f + 0.45f * hot)), label);
    char text[48];
    snprintf(text, sizeof text, format, *value);
    ImVec2 size = ImGui::CalcTextSize(text);
    dl->AddText(ImVec2(box.Max.x - S(12) - size.x, text_at.y), U32(accent), text);

    float track = S(5);
    dl->AddRectFilled(ImVec2(x0, y - track * 0.5f), ImVec2(x1, y + track * 0.5f), U32(ImVec4(0.23f, 0.25f, 0.30f, 1)), track);
    float fx = x0 + (x1 - x0) * shown;
    dl->AddRectFilled(ImVec2(x0, y - track * 0.5f), ImVec2(fx, y + track * 0.5f), U32(accent), track);
    float r = S(7) + S(2.5f) * hot;
    dl->AddCircleFilled(ImVec2(fx, y + S(1)), r + S(1), U32(ImVec4(0, 0, 0, 0.3f)), 24);
    dl->AddCircleFilled(ImVec2(fx, y), r, U32(ImVec4(1, 1, 1, 1)), 24);
    dl->AddCircle(ImVec2(fx, y), r + S(3) * hot, U32(accent, 0.35f * hot), 24, S(2));
    return changed;
}

bool Button(const char* label, ImVec2 size, bool primary) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    ImVec2 text = ImGui::CalcTextSize(label);
    if (size.x <= 0) size.x = text.x + S(34);
    if (size.y <= 0) size.y = S(36);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + size.x, p.y + size.y));
    ImGui::ItemSize(box);
    if (!ImGui::ItemAdd(box, id)) return false;
    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(box, id, &hovered, &held);
    float hot = Anim(sub(id, 1), hovered ? 1.0f : 0.0f, 20.0f);
    float press = Anim(sub(id, 2), held ? 1.0f : 0.0f, 32.0f);
    ImDrawList* dl = win->DrawList;
    float shrink = S(1.5f) * press;
    ImVec2 a(box.Min.x + shrink, box.Min.y + shrink), b(box.Max.x - shrink, box.Max.y - shrink);
    if (primary) {
        ImVec4 base = mix(accent, ImVec4(1, 1, 1, 1), 0.14f * hot);
        dl->AddRectFilled(a, b, U32(base), S(10));
        dl->AddText(ImVec2((a.x + b.x - text.x) * 0.5f, (a.y + b.y - text.y) * 0.5f), U32(ImVec4(0.04f, 0.06f, 0.07f, 1)), label);
    } else {
        dl->AddRectFilled(a, b, U32(mix(ImVec4(1, 1, 1, 0.07f), ImVec4(1, 1, 1, 0.14f), hot)), S(10));
        dl->AddRect(a, b, U32(accent, 0.55f * hot), S(10), 0, S(1.2f));
        dl->AddText(ImVec2((a.x + b.x - text.x) * 0.5f, (a.y + b.y - text.y) * 0.5f), U32(mix(kDim, kText, 0.6f + 0.4f * hot)), label);
    }
    return pressed;
}

bool Row(const char* label, float width, bool arrow, bool danger, const char* value) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float height = S(34);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    if (!ImGui::ItemAdd(box, id)) return false;
    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(box, id, &hovered, &held);
    float hot = Anim(sub(id, 1), hovered ? 1.0f : 0.0f, 22.0f);
    ImDrawList* dl = win->DrawList;
    ImVec4 tint = danger ? ImVec4(1.0f, 0.38f, 0.38f, 1) : accent;
    dl->AddRectFilled(box.Min, box.Max, U32(tint, 0.16f * hot), S(9));
    float bar = S(3);
    dl->AddRectFilled(ImVec2(box.Min.x + S(3), box.Min.y + S(8) + S(3) * (1 - hot)), ImVec2(box.Min.x + S(3) + bar, box.Max.y - S(8) - S(3) * (1 - hot)),
                      U32(tint, hot), bar);
    float nudge = S(4) * hot;
    ImVec4 col = danger ? mix(ImVec4(0.85f, 0.55f, 0.55f, 1), ImVec4(1, 0.5f, 0.5f, 1), hot) : mix(kDim, kText, 0.62f + 0.38f * hot);
    dl->AddText(ImVec2(box.Min.x + S(14) + nudge, box.Min.y + (height - ImGui::GetFontSize()) * 0.5f), U32(col), label);
    float right = box.Max.x - S(12);
    if (arrow) {
        float cx = right - S(3) + nudge * 0.5f, cy = (box.Min.y + box.Max.y) * 0.5f, s = S(4.5f);
        ImVec2 chevron[3] = {ImVec2(cx - s * 0.5f, cy - s), ImVec2(cx + s * 0.5f, cy), ImVec2(cx - s * 0.5f, cy + s)};
        dl->AddPolyline(chevron, 3, U32(mix(kDim, tint, hot)), 0, S(1.8f));
        right -= S(18);
    }
    if (value) {
        ImVec2 size = ImGui::CalcTextSize(value);
        dl->AddText(ImVec2(right - size.x, box.Min.y + (height - size.y) * 0.5f), U32(tint, 0.9f), value);
    }
    return pressed;
}

bool Segmented(const char* label, int* value, const char* const* names, int count) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x, height = S(60);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    ImDrawList* dl = win->DrawList;
    dl->AddText(ImVec2(box.Min.x + S(12), box.Min.y + S(4)), U32(mix(kDim, kText, 0.7f)), label);
    float x0 = box.Min.x + S(12), x1 = box.Max.x - S(12), y0 = box.Min.y + S(26), y1 = box.Max.y - S(2);
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), U32(ImVec4(0, 0, 0, 0.28f)), S(10));
    float cell = (x1 - x0) / count;
    float at = Anim(sub(id, 99), static_cast<float>(*value), 20.0f);
    dl->AddRectFilled(ImVec2(x0 + cell * at + S(3), y0 + S(3)), ImVec2(x0 + cell * (at + 1) - S(3), y1 - S(3)), U32(accent, 0.95f), S(8));
    bool changed = false;
    for (int i = 0; i < count; ++i) {
        ImRect cellbox(ImVec2(x0 + cell * i, y0), ImVec2(x0 + cell * (i + 1), y1));
        ImGuiID cid = sub(id, i);
        if (!ImGui::ItemAdd(cellbox, cid)) continue;
        bool hovered, held;
        if (ImGui::ButtonBehavior(cellbox, cid, &hovered, &held) && *value != i) { *value = i; changed = true; }
        float sel = std::max(0.0f, 1.0f - std::fabs(at - i) * 1.4f);
        ImVec2 size = ImGui::CalcTextSize(names[i]);
        ImVec4 col = mix(mix(kDim, kText, hovered ? 0.8f : 0.5f), ImVec4(0.04f, 0.06f, 0.07f, 1), sel);
        dl->AddText(ImVec2(cellbox.Min.x + (cell - size.x) * 0.5f, (y0 + y1 - size.y) * 0.5f), U32(col), names[i]);
    }
    return changed;
}

bool Tab(const char* label, bool selected) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x, height = S(40);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    if (!ImGui::ItemAdd(box, id)) return false;
    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(box, id, &hovered, &held);
    float sel = Anim(sub(id, 1), selected ? 1.0f : 0.0f, 16.0f);
    float hot = Anim(sub(id, 2), hovered ? 1.0f : 0.0f, 20.0f);
    ImDrawList* dl = win->DrawList;
    dl->AddRectFilled(box.Min, box.Max, U32(accent, 0.14f * sel + 0.05f * hot * (1 - sel)), S(10));
    dl->AddRectFilled(ImVec2(box.Min.x, box.Min.y + S(10)), ImVec2(box.Min.x + S(3.5f), box.Max.y - S(10)), U32(accent, sel), S(2));
    dl->AddText(ImVec2(box.Min.x + S(18) + S(3) * sel, box.Min.y + (height - ImGui::GetFontSize()) * 0.5f),
                U32(mix(mix(kDim, kText, hot * 0.7f), accent, sel * 0.85f)), label);
    return pressed;
}

void Section(const char* text) {
    ImGui::Dummy(ImVec2(0, S(8)));
    ImVec2 p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(p.x + S(12), p.y), U32(accent, 0.9f), text);
    float tw = ImGui::CalcTextSize(text).x;
    dl->AddLine(ImVec2(p.x + S(20) + tw, p.y + ImGui::GetFontSize() * 0.55f), ImVec2(p.x + width - S(12), p.y + ImGui::GetFontSize() * 0.55f),
                U32(ImVec4(1, 1, 1, 0.08f)), 1.0f);
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() + S(6)));
}

bool Swatches(const char* label, int* value, const ImVec4* colors, int count) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x, height = S(64);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    ImDrawList* dl = win->DrawList;
    dl->AddText(ImVec2(box.Min.x + S(12), box.Min.y + S(4)), U32(mix(kDim, kText, 0.7f)), label);
    bool changed = false;
    float r = S(14), gap = S(12);
    for (int i = 0; i < count; ++i) {
        ImVec2 c(box.Min.x + S(12) + r + i * (2 * r + gap), box.Min.y + S(40));
        ImRect cb(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r));
        ImGuiID cid = sub(id, i);
        if (!ImGui::ItemAdd(cb, cid)) continue;
        bool hovered, held;
        if (ImGui::ButtonBehavior(cb, cid, &hovered, &held) && *value != i) { *value = i; changed = true; }
        float sel = Anim(sub(id, 50 + i), *value == i ? 1.0f : 0.0f, 18.0f);
        float hot = Anim(sub(id, 80 + i), hovered ? 1.0f : 0.0f, 20.0f);
        dl->AddCircleFilled(c, r * (0.82f + 0.12f * hot) , U32(colors[i]), 28);
        dl->AddCircle(c, r + S(2.5f), U32(ImVec4(1, 1, 1, 1), sel), 28, S(2));
    }
    return changed;
}

void Bar(float fraction, ImVec2 size, ImVec4 color) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGuiID id = ImGui::GetID("bar");
    float shown = Anim(id, std::clamp(fraction, 0.0f, 1.0f), 10.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), U32(ImVec4(1, 1, 1, 0.10f)), size.y * 0.5f);
    if (shown > 0.002f) dl->AddRectFilled(p, ImVec2(p.x + size.x * shown, p.y + size.y), U32(color), size.y * 0.5f);
    ImGui::Dummy(size);
}

// A row of pills: one of them is picked now and then (the weather, a quick time). Returns the picked index, else -1.
int Chips(const char* label, const char* const* names, int count, int selected) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x - S(24);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float pad = S(14), gap = S(6), chip_h = S(30), x = 0, y = S(26);
    // Where each chip goes, wrapping to the next line.
    std::vector<ImRect> boxes;
    for (int i = 0; i < count; ++i) {
        float cw = ImGui::CalcTextSize(names[i]).x + pad * 2;
        if (x > 0 && x + cw > width) { x = 0; y += chip_h + gap; }
        boxes.emplace_back(ImVec2(p.x + S(12) + x, p.y + y), ImVec2(p.x + S(12) + x + cw, p.y + y + chip_h));
        x += cw + gap;
    }
    float height = y + chip_h + S(8);
    ImRect whole(p, ImVec2(p.x + width + S(24), p.y + height));
    ImGui::ItemSize(whole);
    ImDrawList* dl = win->DrawList;
    dl->AddText(ImVec2(p.x + S(12), p.y + S(4)), U32(mix(kDim, kText, 0.7f)), label);
    int picked = -1;
    for (int i = 0; i < count; ++i) {
        ImGuiID cid = sub(id, i);
        if (!ImGui::ItemAdd(boxes[i], cid)) continue;
        bool hovered, held;
        if (ImGui::ButtonBehavior(boxes[i], cid, &hovered, &held)) {
            picked = i;
            ImGui::GetStateStorage()->SetFloat(sub(cid, 7), 1.0f);  // flash
        }
        float hot = Anim(sub(cid, 1), hovered ? 1.0f : 0.0f, 20.0f), press = Anim(sub(cid, 2), held ? 1.0f : 0.0f, 30.0f);
        float flash = ImGui::GetStateStorage()->GetFloat(sub(cid, 7), 0.0f);
        flash = std::max(0.0f, flash - ImGui::GetIO().DeltaTime * 2.8f);
        ImGui::GetStateStorage()->SetFloat(sub(cid, 7), flash);
        flash = std::max(flash, Anim(sub(cid, 9), i == selected ? 0.92f : 0.0f, 16.0f));
        ImRect b = boxes[i];
        float shrink = S(1.5f) * press;
        ImVec2 a(b.Min.x + shrink, b.Min.y + shrink), e(b.Max.x - shrink, b.Max.y - shrink);
        dl->AddRectFilled(a, e, U32(mix(mix(ImVec4(1, 1, 1, 0.07f), ImVec4(1, 1, 1, 0.14f), hot), accent, flash * 0.85f)), chip_h * 0.5f);
        if (hot > 0.01f) dl->AddRect(a, e, U32(accent, 0.5f * hot), chip_h * 0.5f, 0, S(1.2f));
        ImVec2 ts = ImGui::CalcTextSize(names[i]);
        dl->AddText(ImVec2((a.x + e.x - ts.x) * 0.5f, (a.y + e.y - ts.y) * 0.5f),
                    U32(mix(mix(kDim, kText, 0.55f + 0.45f * hot), ImVec4(0.04f, 0.06f, 0.07f, 1), flash)), names[i]);
    }
    return picked;
}

// A rounded text field.
bool Input(const char* id, const char* hint, char* buffer, size_t size, float width) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(14), S(8)));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(14));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1, 1, 1, 0.07f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1, 1, 1, 0.10f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1, 1, 1, 0.13f));
    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(accent.x, accent.y, accent.z, 0.35f));
    ImGui::SetNextItemWidth(width);
    bool changed = ImGui::InputTextWithHint(id, hint, buffer, size);
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    return changed;
}

// A line that does something when clicked, with a small "Run" pill on its right.
bool ActionRow(const char* label, const char* hint) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImGuiID id = win->GetID(label);
    float width = ImGui::GetContentRegionAvail().x, height = S(hint ? 46 : 36);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImRect box(p, ImVec2(p.x + width, p.y + height));
    ImGui::ItemSize(box);
    if (!ImGui::ItemAdd(box, id)) return false;
    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(box, id, &hovered, &held);
    if (pressed) ImGui::GetStateStorage()->SetFloat(sub(id, 7), 1.0f);
    float hot = Anim(sub(id, 2), hovered ? 1.0f : 0.0f, 20.0f), press = Anim(sub(id, 3), held ? 1.0f : 0.0f, 30.0f);
    float flash = std::max(0.0f, ImGui::GetStateStorage()->GetFloat(sub(id, 7), 0.0f) - ImGui::GetIO().DeltaTime * 2.8f);
    ImGui::GetStateStorage()->SetFloat(sub(id, 7), flash);
    ImDrawList* dl = win->DrawList;
    dl->AddRectFilled(box.Min, box.Max, U32(ImVec4(1, 1, 1, 0.055f), hot), S(10));
    ImVec2 at(box.Min.x + S(12), box.Min.y + (hint ? S(6) : (height - ImGui::GetFontSize()) * 0.5f));
    dl->AddText(at, U32(mix(kDim, kText, 0.55f + 0.45f * hot)), label);
    if (hint) dl->AddText(ImVec2(at.x, at.y + ImGui::GetFontSize() + S(1)), U32(kDim, 0.8f), hint);
    float pw = S(54), ph = S(24);
    ImVec2 a(box.Max.x - pw - S(12) + S(1.5f) * press, box.Min.y + (height - ph) * 0.5f + S(1.5f) * press), e(a.x + pw - S(3) * press, a.y + ph - S(3) * press);
    dl->AddRectFilled(a, e, U32(mix(mix(ImVec4(1, 1, 1, 0.08f), accent, 0.25f + 0.35f * hot), accent, flash)), ph * 0.5f);
    ImVec2 ts = ImGui::CalcTextSize("Run");
    dl->AddText(ImVec2((a.x + e.x - ts.x) * 0.5f, (a.y + e.y - ts.y) * 0.5f), U32(mix(accent, ImVec4(0.04f, 0.06f, 0.07f, 1), flash)), "Run");
    return pressed;
}

void DrawCursor(ImDrawList* list, ImVec2 at, float s) {
    // An arrow, black edge then accent.
    ImVec2 pts[] = {ImVec2(0, 0), ImVec2(0, 17), ImVec2(4.2f, 13.2f), ImVec2(7.2f, 19.5f), ImVec2(9.6f, 18.4f), ImVec2(6.7f, 12.3f), ImVec2(12.2f, 12.3f)};
    ImVec2 out[7], inner[7];
    for (int i = 0; i < 7; ++i) {
        out[i] = ImVec2(at.x + pts[i].x * s, at.y + pts[i].y * s);
        inner[i] = out[i];
    }
    auto fill = [&](const ImVec2* v, ImU32 color) {
        static const int tri[5][3] = {{0, 1, 2}, {0, 2, 5}, {0, 5, 6}, {2, 3, 4}, {2, 4, 5}};
        for (auto& t : tri) list->AddTriangleFilled(v[t[0]], v[t[1]], v[t[2]], color);
    };
    fill(out, U32(ImVec4(0, 0, 0, 0.35f)));
    list->AddPolyline(out, 7, U32(ImVec4(0.02f, 0.03f, 0.04f, 0.95f)), ImDrawFlags_Closed, 3.2f * s);
    fill(inner, U32(accent));
    list->AddPolyline(inner, 7, U32(ImVec4(1, 1, 1, 0.5f)), ImDrawFlags_Closed, 0.8f * s);
}
}  // namespace w
