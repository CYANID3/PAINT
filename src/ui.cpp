// Интерфейс: тихий, плоский, ничего лишнего.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "app.h"
#include "imgui.h"

static const float PI = 3.14159265f;
static float S = 1.f;   // масштаб интерфейса

struct Pal { ImU32 pn, ws, ink, mut, ln, hv, ac; };
static Pal P;
static ImVec4 V(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
#define COLRGB(r, g, b) IM_COL32(r, g, b, 255)

void setupStyle(float scale) {
    S = scale;
    if (app.dark) P = {COLRGB(0x22, 0x23, 0x26), COLRGB(0x11, 0x11, 0x13), COLRGB(0xEC, 0xEC, 0xEF), COLRGB(0x8F, 0x8F, 0x98), COLRGB(0x34, 0x35, 0x3A), COLRGB(0x2D, 0x2E, 0x32), COLRGB(0xFF, 0x5A, 0x36)};
    else P = {COLRGB(0xFF, 0xFF, 0xFF), COLRGB(0xDC, 0xDC, 0xE0), COLRGB(0x1B, 0x1B, 0x1E), COLRGB(0x74, 0x74, 0x7C), COLRGB(0xE4, 0xE4, 0xE8), COLRGB(0xF0, 0xF0, 0xF3), COLRGB(0xFF, 0x5A, 0x36)};
    ImGuiStyle st;
    st.WindowRounding = 14; st.ChildRounding = 10; st.FrameRounding = 8; st.PopupRounding = 10; st.GrabRounding = 8;
    st.ScrollbarRounding = 8; st.TabRounding = 8;
    st.WindowBorderSize = 0; st.PopupBorderSize = 1; st.FrameBorderSize = 0;
    st.WindowPadding = ImVec2(14, 14); st.FramePadding = ImVec2(8, 5); st.ItemSpacing = ImVec2(8, 7);
    st.ItemInnerSpacing = ImVec2(6, 6); st.ScrollbarSize = 8; st.GrabMinSize = 12;
    st.WindowTitleAlign = ImVec2(0, .5f); st.SeparatorTextBorderSize = 1;
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = V(P.ink); c[ImGuiCol_TextDisabled] = V(P.mut);
    c[ImGuiCol_WindowBg] = V(P.pn); c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0); c[ImGuiCol_PopupBg] = V(P.pn);
    c[ImGuiCol_Border] = V(P.ln); c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = V(P.hv); c[ImGuiCol_FrameBgHovered] = V(P.ln); c[ImGuiCol_FrameBgActive] = V(P.ln);
    c[ImGuiCol_TitleBg] = V(P.pn); c[ImGuiCol_TitleBgActive] = V(P.pn); c[ImGuiCol_TitleBgCollapsed] = V(P.pn);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0); c[ImGuiCol_ScrollbarGrab] = V(P.ln); c[ImGuiCol_ScrollbarGrabHovered] = V(P.mut); c[ImGuiCol_ScrollbarGrabActive] = V(P.mut);
    c[ImGuiCol_CheckMark] = V(P.ac); c[ImGuiCol_SliderGrab] = V(P.ink); c[ImGuiCol_SliderGrabActive] = V(P.ac);
    c[ImGuiCol_Button] = V(P.hv); c[ImGuiCol_ButtonHovered] = V(P.ln); c[ImGuiCol_ButtonActive] = V(P.ln);
    c[ImGuiCol_Header] = V(P.hv); c[ImGuiCol_HeaderHovered] = V(P.hv); c[ImGuiCol_HeaderActive] = V(P.ln);
    c[ImGuiCol_Separator] = V(P.ln); c[ImGuiCol_SeparatorHovered] = V(P.ln); c[ImGuiCol_SeparatorActive] = V(P.ln);
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0); c[ImGuiCol_ResizeGripHovered] = V(P.ln); c[ImGuiCol_ResizeGripActive] = V(P.mut);
    c[ImGuiCol_TableHeaderBg] = V(P.hv); c[ImGuiCol_TableBorderLight] = V(P.ln); c[ImGuiCol_TableBorderStrong] = V(P.ln);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0); c[ImGuiCol_TableRowBgAlt] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TextSelectedBg] = ImVec4(1, .35f, .21f, .3f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(.04f, .04f, .05f, .38f);
    c[ImGuiCol_NavCursor] = V(P.ac);
    st.ScaleAllSizes(scale);
    st.FontScaleDpi = scale;
    ImGui::GetStyle() = st;
}

// ---------------------------------------------------------------- иконки (24×24 как в SVG)
enum Icon { I_BRUSH, I_ERASER, I_PICK, I_HAND, I_UNDO, I_REDO, I_FILE, I_KEYS, I_PLUS, I_COPY, I_MERGE, I_UP, I_DOWN, I_TRASH, I_EYE, I_EYEOFF, I_SUN };

static void drawIcon(ImDrawList* dl, ImVec2 c, float size, Icon id, ImU32 col) {
    float k = size / 24.f, t = std::max(1.f, 1.8f * k);
    auto p = [&](float x, float y) { return ImVec2(c.x + (x - 12) * k, c.y + (y - 12) * k); };
    auto L = [&](float a, float b, float x, float y) { dl->AddLine(p(a, b), p(x, y), col, t); };
    auto poly = [&](std::initializer_list<ImVec2> pts, bool closed) {
        for (auto q : pts) dl->PathLineTo(p(q.x, q.y));
        dl->PathStroke(col, closed ? ImDrawFlags_Closed : 0, t);
    };
    switch (id) {
    case I_BRUSH:
        L(9.5f, 14.5f, 18.5f, 5.5f);
        dl->AddCircleFilled(p(6.5f, 17.5f), 2.6f * k, col);
        dl->AddLine(p(5, 20), p(7, 20), col, t);
        break;
    case I_ERASER:
        poly({{5.5f, 14.5f}, {12.5f, 7.5f}, {17.5f, 12.5f}, {10.5f, 19.5f}}, true);
        L(9, 11, 14, 16); L(12, 20, 20, 20);
        break;
    case I_PICK:
        L(5, 19, 14.5f, 9.5f);
        dl->AddLine(p(13, 7), p(17, 11), col, 3.2f * k);
        dl->AddCircleFilled(p(17.5f, 6.5f), 2.4f * k, col);
        break;
    case I_HAND:
        dl->AddRect(p(6.5f, 11), p(17.5f, 20.5f), col, 4 * k, 0, t);
        L(8.5f, 11, 8.5f, 6.5f); L(11.5f, 11, 11.5f, 4.5f); L(14.5f, 11, 14.5f, 5.5f); L(17.5f, 13, 17.5f, 8.5f);
        break;
    case I_UNDO: case I_REDO: {
        float s = id == I_UNDO ? 1.f : -1.f;
        auto q = [&](float x, float y) { return ImVec2(12 + (x - 12) * s, y); };
        poly({q(9, 4), q(4, 9), q(9, 14)}, false);
        L(q(4, 9).x, 9, q(14, 9).x, 9);
        dl->PathArcTo(p(q(14, 15).x, 15), 6 * k, s > 0 ? -PI / 2 : PI * 1.5f, s > 0 ? PI / 2 : PI / 2);
        dl->PathStroke(col, 0, t);
        L(q(14, 21).x, 21, q(11, 21).x, 21);
        break;
    }
    case I_FILE:
        dl->AddRect(p(5, 3), p(19, 21), col, 2.5f * k, 0, t);
        L(12, 8, 12, 16); poly({{9, 13}, {12, 16}, {15, 13}}, false);
        break;
    case I_KEYS:
        dl->AddRect(p(3, 6), p(21, 18), col, 2.5f * k, 0, t);
        for (float x : {7.f, 11.f, 15.f, 17.5f}) dl->AddCircleFilled(p(x, 10), 1.f * k, col);
        L(7, 14, 17, 14);
        break;
    case I_PLUS: L(12, 5, 12, 19); L(5, 12, 19, 12); break;
    case I_COPY:
        dl->AddRect(p(9, 9), p(20, 20), col, 2 * k, 0, t);
        poly({{15, 9}, {15, 4}, {4, 4}, {4, 15}, {9, 15}}, false);
        break;
    case I_MERGE: L(12, 4, 12, 15); poly({{7, 10}, {12, 15}, {17, 10}}, false); L(5, 20, 19, 20); break;
    case I_UP: poly({{6, 15}, {12, 9}, {18, 15}}, false); break;
    case I_DOWN: poly({{6, 9}, {12, 15}, {18, 9}}, false); break;
    case I_TRASH:
        L(4, 7, 20, 7); poly({{6, 7}, {7, 20}, {17, 20}, {18, 7}}, false); poly({{9, 7}, {9, 4}, {15, 4}, {15, 7}}, false);
        L(10, 11, 10, 16); L(14, 11, 14, 16);
        break;
    case I_EYE: case I_EYEOFF:
        dl->PathEllipticalArcTo(p(12, 12), ImVec2(9.5f * k, 6 * k), 0, 0, 2 * PI, 32);
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        dl->AddCircle(p(12, 12), 2.6f * k, col, 16, t);
        if (id == I_EYEOFF) L(4, 4, 20, 20);
        break;
    case I_SUN:
        dl->AddCircle(p(12, 12), 4 * k, col, 20, t);
        for (int i = 0; i < 8; ++i) { float a = i * PI / 4; L(12 + std::cos(a) * 7, 12 + std::sin(a) * 7, 12 + std::cos(a) * 9.5f, 12 + std::sin(a) * 9.5f); }
        break;
    }
}

static std::string withKey(const char* label, const char* id) {
    std::string k = app.binds[id];
    return k.empty() ? label : std::string(label) + "   " + k;
}

static bool iconButton(const char* id, Icon ic, bool on, const std::string& tip, float sz = 42) {
    ImVec2 size(sz * S, sz * S);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, size);
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (on) dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), P.ink, 10 * S);
    else if (hov) dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), P.hv, 10 * S);
    drawIcon(dl, ImVec2(pos.x + size.x / 2, pos.y + size.y / 2), 22 * S, ic, on ? P.pn : P.ink);
    if (!tip.empty()) ImGui::SetItemTooltip("%s", tip.c_str());
    return pressed;
}

static void sectionTitle(const char* t, const char* right = nullptr) {
    ImGui::TextUnformatted(t);
    if (right) {
        float w = ImGui::CalcTextSize(right).x;
        ImGui::SameLine(ImGui::GetContentRegionMax().x - w);
        ImGui::TextDisabled("%s", right);
    }
}

static void sectionGap() {
    ImGui::Dummy(ImVec2(0, 4 * S));
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(a, ImVec2(a.x + ImGui::GetContentRegionAvail().x, a.y), P.ln, 1);
    ImGui::Dummy(ImVec2(0, 8 * S));
}

// Одна строка: подпись — тонкий слайдер — значение.
static bool slider(const char* label, float* v, float lo, float hi, const char* valfmt, float shown, bool log = false) {
    float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
    float labW = full * .44f, valW = 50 * S;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(x0 + labW);
    ImGui::SetNextItemWidth(full - labW - valW);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * S, 3 * S));
    ImGui::PushID(label);
    bool ch = ImGui::SliderFloat("##s", v, lo, hi, "", (log ? ImGuiSliderFlags_Logarithmic : 0) | ImGuiSliderFlags_NoRoundToFormat);
    ImGui::PopID();
    ImGui::PopStyleVar();
    char buf[32]; std::snprintf(buf, sizeof buf, valfmt, shown);
    ImGui::SameLine(x0 + full - ImGui::CalcTextSize(buf).x);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(buf);
    return ch;
}

static bool toggle(const char* label, bool* v) {
    ImGui::PushID(label);
    float h = 18 * S, w = 32 * S;
    float full = ImGui::GetContentRegionAvail().x;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("##t", ImVec2(full, h + 6 * S));
    if (pressed) *v = !*v;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(pos.x, pos.y + (h + 6 * S - ImGui::GetFontSize()) / 2), P.ink, label);
    ImVec2 a(pos.x + full - w, pos.y + 3 * S);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), *v ? P.ac : P.ln, h / 2);
    float kx = *v ? a.x + w - h / 2 : a.x + h / 2;
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2), h / 2 - 2 * S, IM_COL32_WHITE);
    ImGui::PopID();
    return pressed;
}

static bool chip(const char* label, bool on) {
    ImVec2 ts = ImGui::CalcTextSize(label);
    ImVec2 size(ts.x + 20 * S, 28 * S);
    float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    ImVec2 lastMax = ImGui::GetItemRectMax();
    (void)lastMax;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(label, size);
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 b(pos.x + size.x, pos.y + size.y);
    if (on) dl->AddRectFilled(pos, b, P.ink, size.y / 2);
    else { if (hov) dl->AddRectFilled(pos, b, P.hv, size.y / 2); dl->AddRect(pos, b, P.ln, size.y / 2, 0, 1.f); }
    dl->AddText(ImVec2(pos.x + 10 * S, pos.y + (size.y - ts.y) / 2), on ? P.pn : P.ink, label);
    (void)right;
    return pressed;
}

// перенос «чипов» на новую строку
static void flowNext(float nextW) {
    float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    float x = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x * .6f;
    if (x + nextW <= right) ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * .6f);
}

// ---------------------------------------------------------------- панели
static void toolbar() {
    ImGui::SetNextWindowPos(ImVec2(12 * S, app.winH * .5f), ImGuiCond_Always, ImVec2(0, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * S, 2 * S));
    ImGui::Begin("##tools", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    std::string t = curTool();
    bool er = app.brushes[app.cur].erase;
    if (iconButton("draw", I_BRUSH, t == "draw" && !er, withKey("Кисть", "brush"))) runAction("brush");
    if (iconButton("erase", I_ERASER, t == "draw" && er, withKey("Ластик", "eraser"))) runAction("eraser");
    if (iconButton("pick", I_PICK, t == "pick", withKey("Пипетка", "pick") + "\nправая кнопка мыши — тоже пипетка")) runAction("pick");
    if (iconButton("hand", I_HAND, t == "hand", withKey("Рука", "hand") + "\nили зажать пробел")) runAction("hand");
    auto sep = [] { ImGui::Dummy(ImVec2(0, 3 * S)); ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x + 9 * S, a.y), ImVec2(a.x + 33 * S, a.y), P.ln, 1); ImGui::Dummy(ImVec2(0, 3 * S)); };
    sep();
    if (iconButton("undo", I_UNDO, false, withKey("Отменить", "undo"))) runAction("undo");
    if (iconButton("redo", I_REDO, false, withKey("Вернуть", "redo"))) runAction("redo");
    sep();
    if (iconButton("file", I_FILE, app.showFile, "Файл: новый, открыть, сохранить, экспорт")) app.showFile = !app.showFile;
    if (iconButton("keys", I_KEYS, app.showKeys, withKey("Горячие клавиши", "keys"))) app.showKeys = !app.showKeys;
    if (iconButton("theme", I_SUN, false, app.dark ? "Светлая тема" : "Тёмная тема")) app.dark = !app.dark;
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static void colorSection() {
    char hex[8];
    std::snprintf(hex, sizeof hex, "%02X%02X%02X", (int)std::lround(app.color[0] * 255), (int)std::lround(app.color[1] * 255), (int)std::lround(app.color[2] * 255));
    char title[16]; std::snprintf(title, sizeof title, "#%s", hex);
    sectionTitle("Цвет", title);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .8f);
    float c[3] = {app.color[0], app.color[1], app.color[2]};
    if (ImGui::ColorPicker3("##picker", c, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel |
                                               ImGuiColorEditFlags_PickerHueBar | ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoAlpha))
        setColor(c);
    ImVec4 col(app.color[0], app.color[1], app.color[2], 1);
    ImGui::ColorButton("##cur", col, ImGuiColorEditFlags_NoTooltip, ImVec2(30 * S, 28 * S));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(96 * S);
    static char buf[8] = "";
    if (ImGui::InputText("##hex", buf, 7, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_AutoSelectAll)) {
        if (std::strlen(buf) == 6) {
            unsigned v = 0; std::sscanf(buf, "%x", &v);
            float n[3] = {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f};
            setColor(n);
        }
    }
    if (!ImGui::IsItemActive()) std::memcpy(buf, hex, 7);
    ImGui::Dummy(ImVec2(0, 2 * S));
    float sw = 20 * S;
    for (size_t i = 0; i < app.recent.size(); ++i) {
        if (i) flowNext(sw);
        ImGui::PushID((int)i);
        auto& r = app.recent[i];
        if (ImGui::ColorButton("##r", ImVec4(r[0], r[1], r[2], 1), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder, ImVec2(sw, sw))) {
            float cc[3] = {r[0], r[1], r[2]};
            setColor(cc);
        }
        ImGui::PopID();
    }
}

static void brushPreview(const Brush& b) {
    float w = ImGui::GetContentRegionAvail().x, h = 58 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), app.dark ? IM_COL32(0x1A, 0x1B, 0x1E, 255) : IM_COL32(0xF5, 0xF5, 0xF7, 255), 10 * S);
    dl->PushClipRect(a, ImVec2(a.x + w, a.y + h), true);
    float base = std::min(b.size * S, h * .62f);
    float x0 = a.x + 16 * S, x1 = a.x + w - 16 * S;
    int n = std::clamp((int)((x1 - x0) / std::max(1.f, base * .35f)), 24, 400);
    ImVec4 bg = app.dark ? ImVec4(.102f, .106f, .118f, 1) : ImVec4(.96f, .96f, .97f, 1);
    ImVec4 fg = b.erase ? ImVec4(.56f, .56f, .6f, 1) : ImVec4(app.color[0], app.color[1], app.color[2], 1);
    auto mixc = [&](float al) { al = std::clamp(al, 0.f, 1.f); return ImGui::ColorConvertFloat4ToU32(ImVec4(bg.x + (fg.x - bg.x) * al, bg.y + (fg.y - bg.y) * al, bg.z + (fg.z - bg.z) * al, 1)); };
    float dens = std::min(1.f, b.flow * (b.hard > .5f ? 4.f : 2.5f));
    for (int i = 0; i <= n; ++i) {
        float t = (float)i / n, pr = std::sin(t * PI);
        float x = x0 + (x1 - x0) * t, y = a.y + h / 2 + std::sin(t * 2 * PI) * h * .17f;
        float s = std::max(.75f, base * (b.ps ? std::max(.05f, pr) : 1.f)) * .5f;
        float al = b.op * (b.po ? pr : 1.f) * dens;
        if (b.hard > .5f) dl->AddCircleFilled(ImVec2(x, y), s, mixc(al));
        else { dl->AddCircleFilled(ImVec2(x, y), s, mixc(al * .35f)); dl->AddCircleFilled(ImVec2(x, y), s * .6f, mixc(al * .7f)); }
    }
    dl->PopClipRect();
    ImGui::Dummy(ImVec2(w, h));
}

static void brushSection() {
    sectionTitle("Кисти", "1–9 — выбор");
    for (int i = 0; i < (int)app.brushes.size(); ++i) {
        const char* nm = app.brushes[i].name.c_str();
        if (i) flowNext(ImGui::CalcTextSize(nm).x + 20 * S);
        ImGui::PushID(i);
        if (chip(nm, i == app.cur)) selectBrush(i);
        ImGui::PopID();
    }
    flowNext(ImGui::CalcTextSize("+ кисть").x + 20 * S);
    if (chip("+ кисть", false)) {
        Brush b = app.brushes[app.cur];
        b.name = "Кисть " + std::to_string(app.brushes.size() + 1);
        app.brushes.push_back(b);
        selectBrush((int)app.brushes.size() - 1);
        showToast("Кисть добавлена — настройте её ниже");
    }
    ImGui::Dummy(ImVec2(0, 2 * S));
    Brush& b = app.brushes[app.cur];
    brushPreview(b);
    char name[64]; std::snprintf(name, sizeof name, "%s", b.name.c_str());
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##name", "Название кисти", name, sizeof name)) {
        std::string s = name;
        for (auto& ch : s) if (ch == '\t' || ch == '\n') ch = ' ';
        if (!s.empty()) b.name = s;
    }
    slider("Размер", &b.size, 1, 2000, b.size < 10 ? "%.1f px" : "%.0f px", b.size, true);
    slider("Непрозрачность", &b.op, .01f, 1, "%.0f%%", b.op * 100);
    slider("Плотность", &b.flow, .01f, 1, "%.0f%%", b.flow * 100);
    slider("Жёсткость", &b.hard, 0, 1, "%.0f%%", b.hard * 100);
    slider("Интервал", &b.sp, .02f, 1, "%.0f%%", b.sp * 100);
    float st = (float)b.stab;
    if (slider("Стабилизатор", &st, 0, 15, b.stab ? "%.0f" : "выкл", st)) b.stab = (int)std::lround(st);
    toggle("Нажим → размер", &b.ps);
    toggle("Нажим → непрозрачность", &b.po);
    toggle("Стирает", &b.erase);
    float bw = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button(b.tip.empty() ? "Форма…" : "Сменить…", ImVec2(bw * .52f, 0))) openFileDialog(4);
    ImGui::SetItemTooltip("Чёрное на белом или PNG с прозрачностью. Тёмное = краска.");
    ImGui::SameLine();
    ImGui::BeginDisabled(b.tip.empty());
    if (ImGui::Button("Круг", ImVec2(bw * .22f, 0))) b.tip.clear();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(app.brushes.size() < 2);
    if (ImGui::Button("Удалить", ImVec2(-1, 0))) {
        app.brushes.erase(app.brushes.begin() + app.cur);
        app.cur = std::max(0, app.cur - 1);
        if (app.prev >= (int)app.brushes.size() || app.brushes[app.prev].erase) app.prev = 0;
    }
    ImGui::EndDisabled();
}

static void penSection() {
    sectionTitle("Перо");
    slider("Кривая нажима", &app.curve, .25f, 3.f, "%.2f", app.curve);
    ImGui::SetItemTooltip("Меньше 1 — мягче (меньше давить), больше 1 — жёстче");
    ImGui::TextDisabled("Нажим сейчас");
    ImVec2 a = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + 6 * S), P.ln, 3 * S);
    float pv = app.penIn ? std::pow(std::clamp(app.penP, 0.f, 1.f), app.curve) : 0.f;
    dl->AddRectFilled(a, ImVec2(a.x + w * pv, a.y + 6 * S), P.ac, 3 * S);
    ImGui::Dummy(ImVec2(w, 10 * S));
    toggle("Вертикальная синхронизация", &app.vsync);
    ImGui::SetItemTooltip("Выключите, если линия запаздывает за пером");
}

static int renameId = -1;
static char renameBuf[128];

static void layerSection() {
    Canvas& cv = app.cv;
    sectionTitle("Слои");
    Layer& A = cv.active();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##blend", kBlendNames[A.blend])) {
        for (int i = 0; i < B_COUNT; ++i) if (ImGui::Selectable(kBlendNames[i], A.blend == i)) { A.blend = i; cv.touched(); }
        ImGui::EndCombo();
    }
    if (slider("Непрозрачность", &A.op, 0, 1, "%.0f%%", A.op * 100)) cv.touched();
    ImGui::Dummy(ImVec2(0, 2 * S));
    float rowH = 40 * S;
    for (int i = (int)cv.layers.size() - 1; i >= 0; --i) {
        Layer& L = *cv.layers[i];
        ImGui::PushID(L.id);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        bool sel = i == cv.ai;
        if (sel) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), P.hv, 9 * S);
        // глаз
        ImGui::SetCursorScreenPos(pos);
        if (ImGui::InvisibleButton("eye", ImVec2(28 * S, rowH))) { L.vis = !L.vis; cv.touched(); }
        drawIcon(dl, ImVec2(pos.x + 14 * S, pos.y + rowH / 2), 16 * S, L.vis ? I_EYE : I_EYEOFF, L.vis ? P.ink : P.mut);
        // миниатюра
        float tw = 48 * S, th = 32 * S;
        ImVec2 ta(pos.x + 32 * S, pos.y + (rowH - th) / 2), tb(ta.x + tw, ta.y + th);
        dl->AddRectFilled(ta, tb, IM_COL32_WHITE, 5 * S);
        float cs = 8 * S;
        for (float y = ta.y; y < tb.y; y += cs) for (float x = ta.x; x < tb.x; x += cs)
            if (((int)((x - ta.x) / cs) + (int)((y - ta.y) / cs)) & 1) dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cs, tb.x), std::min(y + cs, tb.y)), IM_COL32(0xE7, 0xE7, 0xEB, 255));
        float sc = std::min(tw / cv.w, th / cv.h);
        float iw = cv.w * sc, ih = cv.h * sc;
        ImVec2 ia(ta.x + (tw - iw) / 2, ta.y + (th - ih) / 2);
        dl->AddImage((ImTextureID)(intptr_t)cv.thumb(L), ia, ImVec2(ia.x + iw, ia.y + ih));
        dl->AddRect(ta, tb, P.ln, 5 * S);
        // имя
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 88 * S, pos.y));
        if (renameId == L.id) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + 88 * S, pos.y + (rowH - ImGui::GetFrameHeight()) / 2));
            ImGui::SetNextItemWidth(w - 92 * S);
            ImGui::SetKeyboardFocusHere();
            if (ImGui::InputText("##rn", renameBuf, sizeof renameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
                if (renameBuf[0]) L.name = renameBuf;
                renameId = -1;
            } else if (ImGui::IsItemDeactivated()) { if (renameBuf[0]) L.name = renameBuf; renameId = -1; }
        } else {
            if (ImGui::InvisibleButton("row", ImVec2(w - 88 * S, rowH))) cv.selectLayer(i);
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { renameId = L.id; std::snprintf(renameBuf, sizeof renameBuf, "%s", L.name.c_str()); }
            if (ImGui::IsItemHovered() && !sel) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), (P.hv & 0x00FFFFFF) | 0x80000000, 9 * S);
            ImGui::SetItemTooltip("Двойной клик — переименовать");
            dl->AddText(ImVec2(pos.x + 88 * S, pos.y + (rowH - ImGui::GetFontSize()) / 2), sel ? P.ink : (L.vis ? P.ink : P.mut), L.name.c_str());
        }
        ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + rowH + 2 * S));
        ImGui::Dummy(ImVec2(0, 0));
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 2 * S));
    float bw = (ImGui::GetContentRegionAvail().x - 5 * 4 * S) / 6;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 4 * S));
    struct B { const char* id; Icon ic; const char* tip; } bs[] = {
        {"add", I_PLUS, "Новый слой"}, {"dup", I_COPY, "Дублировать"}, {"merge", I_MERGE, "Объединить с нижним"},
        {"up", I_UP, "Выше"}, {"down", I_DOWN, "Ниже"}, {"del", I_TRASH, "Удалить слой"}};
    for (int k = 0; k < 6; ++k) {
        if (k) ImGui::SameLine();
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool pr = ImGui::InvisibleButton(bs[k].id, ImVec2(bw, 32 * S));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + 32 * S), P.hv, 8 * S);
        dl->AddRect(p, ImVec2(p.x + bw, p.y + 32 * S), P.ln, 8 * S);
        drawIcon(dl, ImVec2(p.x + bw / 2, p.y + 16 * S), 16 * S, bs[k].ic, P.ink);
        ImGui::SetItemTooltip("%s", bs[k].tip);
        if (pr) switch (k) {
            case 0: cv.addLayer(); break;
            case 1: cv.duplicateLayer(); break;
            case 2: cv.mergeDown(); break;
            case 3: cv.moveLayer(1); break;
            case 4: cv.moveLayer(-1); break;
            case 5: if (cv.layers.size() > 1) cv.deleteLayer(); else showToast("Нужен хотя бы один слой"); break;
        }
    }
    ImGui::PopStyleVar();
}

static void panel() {
    float w = 284 * S;
    ImGui::SetNextWindowPos(ImVec2(app.winW - 12 * S, 12 * S), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(w, app.winH - 24 * S), ImGuiCond_Always);
    ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
    colorSection(); sectionGap();
    brushSection(); sectionGap();
    penSection(); sectionGap();
    layerSection();
    ImGui::PopStyleVar();
    ImGui::End();
}

static void statusBar() {
    char b[160];
    std::snprintf(b, sizeof b, "%d%%     %d°%s     %d × %d     нажим %.2f", (int)std::lround(app.v.z * 100), (int)std::lround(app.v.r),
                  app.v.f ? " ↔" : "", app.cv.w, app.cv.h, app.penIn ? app.penP : 0.f);
    bool wide = app.winW > 760 * S;
    float cx = wide ? (70 * S + app.winW - 306 * S) * .5f : app.winW * .5f;
    ImGui::SetNextWindowPos(ImVec2(cx, app.winH - 12 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(10, 10));
    ImGui::Begin("##status", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                          ImGuiWindowFlags_NoInputs);
    ImGui::TextDisabled("%s", b);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

// ---------------------------------------------------------------- окна
static void keysWindow() {
    if (!app.showKeys) return;
    ImGui::SetNextWindowSize(ImVec2(540 * S, std::min(660 * S, app.winH - 80 * S)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * S, 14 * S));
    if (ImGui::Begin("Горячие клавиши", &app.showKeys, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextWrapped("Нажмите на сочетание и введите новое. Esc — отмена, Backspace — убрать. Раскладка не важна.");
        ImGui::TextDisabled("Для жестов «зажать и вести» можно назначить одни модификаторы — например, Ctrl+Shift.");
        ImGui::Dummy(ImVec2(0, 4 * S));
        if (ImGui::BeginTable("k", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY, ImVec2(0, -42 * S))) {
            ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthFixed, 150 * S);
            for (auto& a : actions()) {
                ImGui::TableNextRow(0, 34 * S);
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(a.label);
                ImGui::TableNextColumn();
                bool cap = app.capture == a.id;
                std::string txt = cap ? (app.capturePend.empty() ? "Нажмите…" : app.capturePend + "…") : comboHuman(app.binds[a.id]);
                if (cap) ImGui::PushStyleColor(ImGuiCol_Text, V(P.ac));
                ImGui::PushID(a.id);
                if (ImGui::Button(txt.c_str(), ImVec2(-1, 0))) { app.capture = a.id; app.capturePend.clear(); }
                ImGui::PopID();
                if (cap) ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
        if (ImGui::Button("Вернуть по умолчанию")) {
            for (auto& a : actions()) app.binds[a.id] = a.def;
            saveSettings();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (!app.showKeys) app.capture.clear();
}

static void fileWindow() {
    if (!app.showFile) return;
    ImGui::SetNextWindowSize(ImVec2(440 * S, 0), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * S, 14 * S));
    if (ImGui::Begin("Файл", &app.showFile, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextDisabled("Новый холст");
        ImGui::SetNextItemWidth(110 * S); ImGui::InputInt("##w", &app.newW, 0); ImGui::SameLine(); ImGui::TextUnformatted("×"); ImGui::SameLine();
        ImGui::SetNextItemWidth(110 * S); ImGui::InputInt("##h", &app.newH, 0); ImGui::SameLine();
        app.newW = std::clamp(app.newW, 16, app.cv.maxTex); app.newH = std::clamp(app.newH, 16, app.cv.maxTex);
        if (ImGui::Button("Создать")) {
            app.cv.newDoc(app.newW, app.newH); app.docPath.clear(); fitView(); app.showFile = false;
            showToast("Новый холст " + std::to_string(app.newW) + " × " + std::to_string(app.newH));
        }
        struct Pr { const char* n; int w, h; } pr[] = {{"1920×1080", 1920, 1080}, {"A4 300 dpi", 2480, 3508}, {"3000²", 3000, 3000}, {"4K", 3840, 2160}};
        for (int i = 0; i < 4; ++i) { if (i) ImGui::SameLine(); if (ImGui::Button(pr[i].n)) { app.newW = pr[i].w; app.newH = pr[i].h; } }
        if (app.cv.modified) ImGui::TextDisabled("В текущем рисунке есть несохранённые изменения.");
        ImGui::Dummy(ImVec2(0, 6 * S));
        ImGui::TextDisabled("Проект");
        float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button(withKey("Открыть", "open").c_str(), ImVec2(bw, 0))) { openFileDialog(0); app.showFile = false; }
        ImGui::SameLine();
        if (ImGui::Button(withKey("Сохранить", "save").c_str(), ImVec2(bw, 0))) { saveProject(false); app.showFile = false; }
        if (ImGui::Button(withKey("Сохранить как", "saveAs").c_str(), ImVec2(bw, 0))) { saveProject(true); app.showFile = false; }
        ImGui::SameLine();
        if (ImGui::Button(withKey("Экспорт PNG", "export").c_str(), ImVec2(bw, 0))) { openFileDialog(3); app.showFile = false; }
        if (ImGui::Button(withKey("Картинку слоем", "import").c_str(), ImVec2(bw, 0))) { openFileDialog(1); app.showFile = false; }
        ImGui::Dummy(ImVec2(0, 4 * S));
        ImGui::TextDisabled("Проект .molbert хранит слои. Картинку можно просто перетащить в окно.");
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

static void overlays() {
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    double t = SDL_GetTicks() / 1000.0;
    auto pill = [&](ImVec2 c, const std::string& s, float alpha) {
        ImVec2 ts = ImGui::CalcTextSize(s.c_str());
        ImVec2 a(c.x - ts.x / 2 - 12 * S, c.y - ts.y / 2 - 6 * S), b(c.x + ts.x / 2 + 12 * S, c.y + ts.y / 2 + 6 * S);
        ImU32 bg = (P.ink & 0x00FFFFFF) | ((ImU32)(alpha * 240) << 24), fgc = (P.pn & 0x00FFFFFF) | ((ImU32)(alpha * 255) << 24);
        fg->AddRectFilled(a, b, bg, 9 * S);
        fg->AddText(ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), fgc, s.c_str());
    };
    if (t < app.toastUntil) pill(ImVec2(app.winW * .5f, 32 * S), app.toast, (float)std::min(1.0, (app.toastUntil - t) * 4));
    if (t < app.hudUntil || app.adj.on) pill(ImVec2(app.hudX, app.hudY - 30 * S), app.adj.on ? adjText(app.adj.t) : app.hud, app.adj.on ? 1.f : (float)std::min(1.0, (app.hudUntil - t) * 4));

    // курсор кисти
    std::string tool = curTool();
    bool ui = ImGui::GetIO().WantCaptureMouse && app.mode == M_NONE && !app.adj.on;
    if (!app.hover || ui) return;
    float x = app.hx, y = app.hy;
    if (tool == "draw" || (app.adj.on && app.adj.t == "size")) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        float r = app.brushes[app.cur].size * .5f * app.v.z;
        if (r < 3) {
            fg->AddLine(ImVec2(x - 6, y), ImVec2(x + 6, y), IM_COL32(255, 255, 255, 220), 3);
            fg->AddLine(ImVec2(x, y - 6), ImVec2(x, y + 6), IM_COL32(255, 255, 255, 220), 3);
            fg->AddLine(ImVec2(x - 5, y), ImVec2(x + 5, y), IM_COL32(0, 0, 0, 200), 1);
            fg->AddLine(ImVec2(x, y - 5), ImVec2(x, y + 5), IM_COL32(0, 0, 0, 200), 1);
        } else {
            int seg = std::clamp((int)(r * .6f), 24, 128);
            fg->AddCircle(ImVec2(x, y), r + 1, IM_COL32(255, 255, 255, 210), seg, 1.f);
            fg->AddCircle(ImVec2(x, y), r, IM_COL32(0, 0, 0, 170), seg, 1.f);
            fg->AddCircleFilled(ImVec2(x, y), 1.2f, IM_COL32(0, 0, 0, 160));
        }
    } else if (tool == "pick") {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        fg->AddCircle(ImVec2(x, y), 9 * S, IM_COL32(255, 255, 255, 230), 32, 3);
        fg->AddCircle(ImVec2(x, y), 9 * S, IM_COL32(0, 0, 0, 200), 32, 1.2f);
        fg->AddCircleFilled(ImVec2(x, y), 6 * S, ImGui::ColorConvertFloat4ToU32(ImVec4(app.color[0], app.color[1], app.color[2], 1)));
    } else if (tool == "hand") ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    else if (tool == "zoom") ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    else if (tool == "rot") ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
}

void drawUI() {
    if (!app.zen) { toolbar(); panel(); statusBar(); }
    keysWindow();
    fileWindow();
    overlays();
}
