// Интерфейс: тихий, плоский, ничего лишнего. Всё, что парит над холстом, имеет рамку.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "app.h"
#include "pigment.h"
#include "imgui.h"
#include <array>
#include <map>
#include "imgui_internal.h"
#include <string>
#include <vector>
#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"
#include "icons_svg.h"

static const float PI = 3.14159265f;
static float S = 1.f;   // масштаб интерфейса

// Палитра в духе macOS: серая «подложка» панелей, белые карточки, заливка контролов, тонкие линии.
struct Pal { ImU32 pn, ws, ink, mut, ln, edge, hv, ac, card, fill, sep; };
static Pal P;
ImFont* g_bold = nullptr;   // полужирный для заголовков (main.cpp)
static ImVec4 V(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
#define COLRGB(r, g, b) IM_COL32(r, g, b, 255)
static ImU32 withA(ImU32 c, float a) { return (c & 0x00FFFFFF) | ((ImU32)(std::clamp(a, 0.f, 1.f) * 255) << 24); }
static ImU32 lerpCol(ImU32 a, ImU32 b, float t) {
    ImVec4 x = V(a), y = V(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}

// Плавные переходы: значение по id догоняет цель; пока не догнало — просим ещё кадр.
static std::map<ImGuiID, float> g_anim;
static float anim(ImGuiID id, float target, float speed = 20.f) {
    auto it = g_anim.find(id);
    if (it == g_anim.end()) { g_anim[id] = target; return target; }
    float& v = it->second;
    float k = 1 - std::exp(-std::min(ImGui::GetIO().DeltaTime, .05f) * speed);
    v += (target - v) * k;
    if (std::fabs(target - v) < .003f) v = target; else app.uiAnimating = true;
    return v;
}
static float animItem(const char* key, float target, float speed = 20.f) { return anim(ImGui::GetID(key), target, speed); }

// Мягкая тень под парящей поверхностью (рисуется под окнами).
static void softShadow(ImVec2 a, ImVec2 b, float r, ImDrawList* dl = nullptr) {
    bool own = dl != nullptr;
    if (!dl) dl = ImGui::GetBackgroundDrawList();
    if (own) dl->PushClipRectFullScreen();
    float R = 14 * S, oy = 3 * S;
    float base = app.dark ? .30f : .10f;
    for (int i = 1; i <= 10; ++i) {
        float k = i / 10.f, e = R * k, al = base * (1 - k) * (1 - k) * .45f;
        dl->AddRect(ImVec2(a.x - e, a.y - e + oy), ImVec2(b.x + e, b.y + e + oy), IM_COL32(0, 0, 0, (int)(al * 255)), r + e, 0, R / 10 + 1);
    }
    if (own) dl->PopClipRect();
}
static void windowShadow() {
    ImVec2 a = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
    softShadow(a, ImVec2(a.x + sz.x, a.y + sz.y), ImGui::GetStyle().WindowRounding, ImGui::GetWindowDrawList());
}

void setupStyle(float scale) {
    S = scale;
    if (app.dark) P = {COLRGB(0x26, 0x26, 0x29), COLRGB(0x14, 0x14, 0x16), COLRGB(0xF2, 0xF2, 0xF5), COLRGB(0x98, 0x98, 0xA0), COLRGB(0x3A, 0x3A, 0x3F),
                       IM_COL32(255, 255, 255, 30), COLRGB(0x3A, 0x3A, 0x3F), COLRGB(0xFF, 0x5A, 0x36),
                       COLRGB(0x31, 0x31, 0x35), COLRGB(0x40, 0x40, 0x45), IM_COL32(255, 255, 255, 22)};
    else P = {COLRGB(0xF5, 0xF5, 0xF7), COLRGB(0xE3, 0xE3, 0xE8), COLRGB(0x1D, 0x1D, 0x1F), COLRGB(0x86, 0x86, 0x8B), COLRGB(0xE2, 0xE2, 0xE7),
              IM_COL32(0, 0, 0, 26), COLRGB(0xE8, 0xE8, 0xED), COLRGB(0xFF, 0x5A, 0x36),
              COLRGB(0xFF, 0xFF, 0xFF), COLRGB(0xEE, 0xEE, 0xF2), IM_COL32(0, 0, 0, 20)};
    P.ac = ImGui::ColorConvertFloat4ToU32(ImVec4(app.accent[0], app.accent[1], app.accent[2], 1));
    ImGuiStyle st;
    st.WindowRounding = 14; st.ChildRounding = 12; st.FrameRounding = 7; st.PopupRounding = 12; st.GrabRounding = 8;
    st.ScrollbarRounding = 8; st.TabRounding = 8;
    st.WindowBorderSize = 1; st.PopupBorderSize = 1; st.ChildBorderSize = 0; st.FrameBorderSize = 0;   // поверхности — тонкая полупрозрачная граница и тень, поля — заливка без рамки
    st.WindowPadding = ImVec2(14, 14); st.FramePadding = ImVec2(8, 5); st.ItemSpacing = ImVec2(8, 7);
    st.ItemInnerSpacing = ImVec2(6, 6); st.ScrollbarSize = 8; st.GrabMinSize = 12;
    st.WindowTitleAlign = ImVec2(0, .5f); st.SeparatorTextBorderSize = 1;
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = V(P.ink); c[ImGuiCol_TextDisabled] = V(P.mut);
    c[ImGuiCol_WindowBg] = V(P.pn); c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0); c[ImGuiCol_PopupBg] = V(P.card);
    c[ImGuiCol_Border] = V(P.edge); c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = V(P.fill); c[ImGuiCol_FrameBgHovered] = V(P.hv); c[ImGuiCol_FrameBgActive] = V(P.hv);
    c[ImGuiCol_TitleBg] = V(P.pn); c[ImGuiCol_TitleBgActive] = V(P.pn); c[ImGuiCol_TitleBgCollapsed] = V(P.pn);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0); c[ImGuiCol_ScrollbarGrab] = V(P.ln); c[ImGuiCol_ScrollbarGrabHovered] = V(P.mut); c[ImGuiCol_ScrollbarGrabActive] = V(P.mut);
    c[ImGuiCol_CheckMark] = V(P.ac); c[ImGuiCol_SliderGrab] = V(P.ink); c[ImGuiCol_SliderGrabActive] = V(P.ac);
    c[ImGuiCol_Button] = V(P.fill); c[ImGuiCol_ButtonHovered] = V(P.hv); c[ImGuiCol_ButtonActive] = V(P.ln);
    c[ImGuiCol_Header] = V(withA(P.ac, .18f)); c[ImGuiCol_HeaderHovered] = V(P.hv); c[ImGuiCol_HeaderActive] = V(withA(P.ac, .25f));
    c[ImGuiCol_Separator] = V(P.ln); c[ImGuiCol_SeparatorHovered] = V(P.ln); c[ImGuiCol_SeparatorActive] = V(P.ln);
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0); c[ImGuiCol_ResizeGripHovered] = V(P.ln); c[ImGuiCol_ResizeGripActive] = V(P.mut);
    c[ImGuiCol_TableHeaderBg] = V(P.hv); c[ImGuiCol_TableBorderLight] = V(P.ln); c[ImGuiCol_TableBorderStrong] = V(P.ln);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0); c[ImGuiCol_TableRowBgAlt] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TextSelectedBg] = ImVec4(app.accent[0], app.accent[1], app.accent[2], .3f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(.04f, .04f, .05f, .38f);
    c[ImGuiCol_NavCursor] = V(P.ac);
    c[ImGuiCol_Tab] = V(P.hv); c[ImGuiCol_TabHovered] = V(P.ln); c[ImGuiCol_TabSelected] = V(P.pn);
    c[ImGuiCol_TabSelectedOverline] = V(P.ac); c[ImGuiCol_TabDimmed] = V(P.hv); c[ImGuiCol_TabDimmedSelected] = V(P.pn);
    c[ImGuiCol_TabDimmedSelectedOverline] = V(P.edge);
    st.TabBarOverlineSize = 2; st.TabBarBorderSize = 1; st.TabBorderSize = 1;
    st.ScaleAllSizes(scale);
    st.FontScaleDpi = scale;
    ImGui::GetStyle() = st;
}

// ---------------------------------------------------------------- иконки (сетка 24×24, как в SVG)
enum Icon { I_BRUSH, I_ERASER, I_PICK, I_HAND, I_UNDO, I_REDO, I_FILE, I_KEYS, I_PLUS, I_COPY, I_MERGE, I_UP, I_DOWN, I_TRASH,
            I_EYE, I_EYEOFF, I_SUN, I_RADIAL, I_PALETTE, I_EXPORT, I_SWAP, I_FIT, I_FLIP, I_ROTATE, I_ZOOMIN, I_ZOOMOUT, I_ZOOM,
            I_LAYERS, I_SAVE, I_FOLDER, I_IMAGE, I_SIZE, I_OPACITY, I_NEW, I_SETTINGS, I_BUCKET, I_SELECT, I_ELLIPSE, I_LASSO, I_WAND,
            I_MOVE, I_SYM, I_GRID, I_PERSP, I_CROP, I_ADJUST, I_LOCK, I_ALPHA, I_CLIP, I_VIEW, I_SMUDGE, I_CUT, I_PASTE, I_FOLDERPLUS, I_OUT,
            I_VIDEO, I_BLUR, I_STAR, I_PICKPEN, I_GRADIENT, I_SELBRUSH, I_CHEVRON, I_CHEVRIGHT, I_MORE, I_FLIPV, I_CANVAS, I_MAP, I_ROTL, I_GRAY, I_MIRROR, I_LIQUIFY, I_LQPUSH, I_LQBLOAT, I_LQPINCH, I_LQTWIRL, I_NONE };

// Чёткие иконки: SVG растеризуется под точный размер в пикселях и кэшируется.
static std::map<int, GLuint> g_iconTex;
static GLuint iconTexture(Icon id, int px) {
    int key = id * 512 + px;
    auto it = g_iconTex.find(key);
    if (it != g_iconTex.end()) return it->second;
    GLuint t = 0;
    if (id < I_NONE && px > 0 && px < 512) {
        std::string src = kIconSvg[id];
        if (NSVGimage* im = nsvgParse(src.data(), "px", 96)) {
            static NSVGrasterizer* rast = nsvgCreateRasterizer();
            std::vector<unsigned char> buf(size_t(px) * px * 4);
            nsvgRasterize(rast, im, 0, 0, px / 24.f, buf.data(), px, px, px * 4);
            nsvgDelete(im);
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, px, px, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
        }
    }
    g_iconTex[key] = t;
    return t;
}

static Icon brushKindIcon(const Brush& b);
static void drawIconVec(ImDrawList* dl, ImVec2 c, float size, Icon id, ImU32 col);
static void drawIcon(ImDrawList* dl, ImVec2 c, float size, Icon id, ImU32 col) {
    int px = (int)std::lround(size);
    if (GLuint t = iconTexture(id, px)) {
        ImVec2 a(std::floor(c.x - px * .5f + .5f), std::floor(c.y - px * .5f + .5f));
        dl->AddImage((ImTextureID)(intptr_t)t, a, ImVec2(a.x + px, a.y + px), ImVec2(0, 0), ImVec2(1, 1), col);
        return;
    }
    drawIconVec(dl, c, size, id, col);
}
static void drawIconVec(ImDrawList* dl, ImVec2 c, float size, Icon id, ImU32 col) {
    float k = size / 24.f, t = std::max(1.f, 1.8f * k);
    auto p = [&](float x, float y) { return ImVec2(c.x + (x - 12) * k, c.y + (y - 12) * k); };
    auto L = [&](float a, float b, float x, float y) { dl->AddLine(p(a, b), p(x, y), col, t); };
    auto poly = [&](std::initializer_list<ImVec2> pts, bool closed) {
        for (auto q : pts) dl->PathLineTo(p(q.x, q.y));
        dl->PathStroke(col, closed ? ImDrawFlags_Closed : 0, t);
    };
    auto arc = [&](float cx, float cy, float r, float a0, float a1) { dl->PathArcTo(p(cx, cy), r * k, a0, a1, 12); };
    switch (id) {
    case I_BRUSH:   // кисть: ручка и мазок (по мотивам Lucide)
        dl->PathLineTo(p(9.06f, 11.9f)); dl->PathLineTo(p(17.13f, 3.84f));
        arc(19.15f, 5.85f, 2.85f, PI * 1.25f, PI * 2.25f);
        dl->PathLineTo(p(13.1f, 15.95f)); dl->PathStroke(col, 0, t);
        dl->PathLineTo(p(7.07f, 14.94f));
        dl->PathBezierCubicCurveTo(p(5.41f, 14.94f), p(4.07f, 16.29f), p(4.07f, 17.96f));
        dl->PathBezierCubicCurveTo(p(4.07f, 19.29f), p(1.57f, 19.48f), p(2.07f, 19.98f));
        dl->PathBezierCubicCurveTo(p(3.15f, 21.08f), p(4.56f, 22), p(6.07f, 22));
        dl->PathBezierCubicCurveTo(p(8.27f, 22), p(10.07f, 20.2f), p(10.07f, 17.96f));
        dl->PathBezierCubicCurveTo(p(10.07f, 16.3f), p(8.73f, 14.94f), p(7.07f, 14.94f));
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        break;
    case I_ERASER:
        poly({{7, 21}, {3, 17}, {2.8f, 13.4f}, {12.4f, 3.8f}, {15.6f, 3.8f}, {21.2f, 9.4f}, {21.2f, 12.6f}, {13, 21}}, false);
        L(22, 21, 7, 21); L(5, 11, 14, 20);
        break;
    case I_PICK:   // пипетка
        poly({{2, 22}, {3, 21}, {6, 21}, {15, 12}}, false);
        poly({{3, 21}, {3, 18}, {12, 9}}, false);
        dl->PathLineTo(p(15, 6)); dl->PathLineTo(p(18.4f, 2.6f));
        arc(19.9f, 4.1f, 2.1f, PI * 1.25f, PI * 2.25f);
        dl->PathLineTo(p(18, 9)); dl->PathStroke(col, 0, t);
        L(11, 7, 17, 13);
        break;
    case I_HAND:   // ладонь: четыре пальца и большой палец (по мотивам Lucide, ISC)
        dl->PathLineTo(p(6, 14)); dl->PathLineTo(p(6, 6)); arc(8, 6, 2, PI, 2 * PI); dl->PathLineTo(p(10, 10.5f)); dl->PathStroke(col, 0, t);
        dl->PathLineTo(p(10, 6)); dl->PathLineTo(p(10, 4)); arc(12, 4, 2, PI, 2 * PI); dl->PathLineTo(p(14, 10)); dl->PathStroke(col, 0, t);
        dl->PathLineTo(p(14, 6)); arc(16, 6, 2, PI, 2 * PI); dl->PathLineTo(p(18, 11)); dl->PathStroke(col, 0, t);
        dl->PathLineTo(p(18, 8)); arc(20, 8, 2, PI, 2 * PI); dl->PathLineTo(p(22, 14)); arc(14, 14, 8, 0, PI / 2);
        dl->PathLineTo(p(12, 22)); dl->PathBezierCubicCurveTo(p(9.2f, 22), p(7.5f, 21.14f), p(6.01f, 19.66f));
        dl->PathLineTo(p(2.41f, 16.06f)); arc(3.83f, 14.65f, 2, PI * .75f, PI * 1.75f); dl->PathLineTo(p(7, 15));
        dl->PathStroke(col, 0, t);
        break;
    case I_UNDO: case I_REDO: {
        float s = id == I_UNDO ? 1.f : -1.f;
        auto X = [&](float x) { return 12 + (x - 12) * s; };
        poly({{X(9), 4}, {X(4), 9}, {X(9), 14}}, false);
        L(X(4), 9, X(14), 9);
        dl->PathArcTo(p(X(14), 15), 6 * k, s > 0 ? -PI / 2 : PI * 1.5f, PI / 2);
        dl->PathStroke(col, 0, t);
        L(X(14), 21, X(11), 21);
        break;
    }
    case I_FILE:
        dl->AddRect(p(5, 3), p(19, 21), col, 2.5f * k, 0, t);
        L(9, 9, 15, 9); L(9, 13, 15, 13); L(9, 17, 13, 17);
        break;
    case I_EXPORT:
        dl->AddRect(p(4, 9), p(20, 21), col, 2.5f * k, 0, t);
        L(12, 3, 12, 14); poly({{8, 7}, {12, 3}, {16, 7}}, false);
        break;
    case I_KEYS:
        dl->AddRect(p(3, 6), p(21, 18), col, 2 * k, 0, t);
        for (float x : {7.f, 11.f, 15.f, 17.5f}) dl->AddCircleFilled(p(x, 10), t * .75f, col);
        L(7, 14, 17, 14);
        break;
    case I_RADIAL:
        dl->AddCircle(p(12, 12), 9 * k, col, 24, t);
        dl->AddCircle(p(12, 12), 3 * k, col, 12, t);
        for (int i = 0; i < 4; ++i) { float a = i * PI / 2 + PI / 4; L(12 + std::cos(a) * 3, 12 + std::sin(a) * 3, 12 + std::cos(a) * 9, 12 + std::sin(a) * 9); }
        break;
    case I_PALETTE:   // палитра художника
        arc(12, 12, 10, PI * .5f, PI * 2);
        dl->PathBezierCubicCurveTo(p(22, 14.2f), p(19.8f, 16), p(17, 16));
        dl->PathLineTo(p(14.8f, 16));
        dl->PathBezierCubicCurveTo(p(13.4f, 16), p(12.6f, 17.6f), p(13.4f, 18.8f));
        dl->PathBezierCubicCurveTo(p(14.2f, 20), p(13.4f, 22), p(12, 22));
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        for (auto q : {ImVec2(13.5f, 6.5f), ImVec2(17.5f, 10.5f), ImVec2(8.5f, 7.5f), ImVec2(6.5f, 12.5f)}) dl->AddCircleFilled(p(q.x, q.y), t * .75f, col);
        break;
    case I_SWAP:
        poly({{5, 9}, {9, 5}, {13, 9}}, false); L(9, 5, 9, 16);
        poly({{11, 15}, {15, 19}, {19, 15}}, false); L(15, 19, 15, 8);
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
    case I_FIT:
        poly({{4, 9}, {4, 4}, {9, 4}}, false); poly({{15, 4}, {20, 4}, {20, 9}}, false);
        poly({{20, 15}, {20, 20}, {15, 20}}, false); poly({{9, 20}, {4, 20}, {4, 15}}, false);
        break;
    case I_FLIP:
        poly({{3, 7}, {8, 12}, {3, 17}}, true); poly({{21, 7}, {16, 12}, {21, 17}}, true);
        for (float y : {2.f, 8.f, 14.f, 20.f}) L(12, y, 12, y + 2);
        break;
    case I_ROTATE:   // по мотивам Lucide rotate-cw: дуга и стрелка в конце
        dl->PathArcTo(p(12, 12), 8 * k, 0, PI * 1.5f, 24);
        dl->PathBezierCubicCurveTo(p(14.2f, 4), p(16.3f, 4.9f), p(17.9f, 6.4f));
        dl->PathLineTo(p(20, 8.4f));
        dl->PathStroke(col, 0, t);
        poly({{20, 3.5f}, {20, 8.4f}, {15.2f, 8.4f}}, false);
        break;
    case I_ZOOMIN: case I_ZOOMOUT: case I_ZOOM:
        dl->AddCircle(p(10.5f, 10.5f), 6.5f * k, col, 20, t);
        L(15.3f, 15.3f, 20, 20);
        if (id != I_ZOOM) L(7.5f, 10.5f, 13.5f, 10.5f);
        if (id == I_ZOOMIN) L(10.5f, 7.5f, 10.5f, 13.5f);
        break;
    case I_LAYERS:
        poly({{12, 4}, {21, 9}, {12, 14}, {3, 9}}, true); poly({{3, 14}, {12, 19}, {21, 14}}, false);
        break;
    case I_SAVE:
        dl->AddRect(p(4, 4), p(20, 20), col, 2 * k, 0, t);
        dl->AddRect(p(8, 4), p(16, 9), col, 0, 0, t);
        dl->AddRect(p(7, 13), p(17, 20), col, 0, 0, t);
        break;
    case I_FOLDER: poly({{3, 6}, {9, 6}, {11, 9}, {21, 9}, {21, 19}, {3, 19}}, true); break;
    case I_IMAGE:
        dl->AddRect(p(3, 5), p(21, 19), col, 2 * k, 0, t);
        dl->AddCircle(p(8.5f, 10), 1.8f * k, col, 12, t);
        poly({{3, 17}, {9, 12}, {13, 15}, {16, 13}, {21, 17}}, false);
        break;
    case I_SIZE: dl->AddCircle(p(6.5f, 12), 2.5f * k, col, 12, t); dl->AddCircle(p(15.5f, 12), 5.5f * k, col, 20, t); break;
    case I_OPACITY:   // капля
        arc(12, 15, 7, 0, PI);
        dl->PathBezierCubicCurveTo(p(5, 13), p(6, 11.1f), p(8, 9.5f));
        dl->PathBezierCubicCurveTo(p(10, 7.9f), p(11.5f, 5.5f), p(12, 3));
        dl->PathBezierCubicCurveTo(p(12.5f, 5.5f), p(14, 7.9f), p(16, 9.5f));
        dl->PathBezierCubicCurveTo(p(18, 11.1f), p(19, 13), p(19, 15));
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        break;
    case I_NEW:
        dl->AddRect(p(5, 3), p(19, 21), col, 2.5f * k, 0, t);
        L(12, 8, 12, 16); L(8, 12, 16, 12);
        break;
    case I_SETTINGS:   // ползунки
        L(21, 4, 14, 4); L(10, 4, 3, 4); L(21, 12, 12, 12); L(8, 12, 3, 12); L(21, 20, 16, 20); L(12, 20, 3, 20);
        L(14, 2, 14, 6); L(8, 10, 8, 14); L(16, 18, 16, 22);
        break;
    case I_BUCKET:   // ведро-ромб с уровнем краски и капля
        poly({{3.5f, 10.5f}, {10.5f, 3.5f}, {17.5f, 10.5f}, {10.5f, 17.5f}}, true);
        L(3.5f, 10.5f, 17.5f, 10.5f);
        L(8.5f, 5.5f, 5.5f, 2.5f);
        arc(20, 19.2f, 2.2f, 0, PI);
        dl->PathBezierCubicCurveTo(p(17.8f, 17.6f), p(19.4f, 16.4f), p(20, 14.2f));
        dl->PathBezierCubicCurveTo(p(20.6f, 16.4f), p(22.2f, 17.6f), p(22.2f, 19.2f));
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        break;
    case I_SELECT: {   // пунктирный прямоугольник
        auto dash = [&](float a, float b, float x, float y) {
            float len = std::hypot(x - a, y - b);
            for (float t0 = 0; t0 < len; t0 += 4) { float t1 = std::min(len, t0 + 2.4f); L(a + (x - a) * t0 / len, b + (y - b) * t0 / len, a + (x - a) * t1 / len, b + (y - b) * t1 / len); }
        };
        dash(4, 5, 20, 5); dash(20, 5, 20, 19); dash(20, 19, 4, 19); dash(4, 19, 4, 5);
        break;
    }
    case I_ELLIPSE:
        for (int i = 0; i < 12; ++i) { float a0 = i * PI / 6, a1 = a0 + PI / 10; arc(12, 12, 8.5f, a0, a1); dl->PathStroke(col, 0, t); }
        break;
    case I_LASSO:
        dl->PathEllipticalArcTo(p(13, 9), ImVec2(8 * k, 5.5f * k), 0, PI * .75f, PI * 2.6f, 28);
        dl->PathStroke(col, 0, t);
        dl->PathLineTo(p(7.5f, 12.4f)); dl->PathBezierCubicCurveTo(p(5, 15), p(8, 17), p(6, 21)); dl->PathStroke(col, 0, t);
        dl->AddCircle(p(7.2f, 13), 1.6f * k, col, 10, t);
        break;
    case I_WAND:
        L(4, 20, 14, 10);
        L(17, 3, 17, 7); L(15, 5, 19, 5); L(20, 9, 20, 11); L(19, 10, 21, 10); L(11, 4, 11, 6); L(10, 5, 12, 5);
        break;
    case I_MOVE:
        L(12, 3, 12, 21); L(3, 12, 21, 12);
        poly({{9, 6}, {12, 3}, {15, 6}}, false); poly({{9, 18}, {12, 21}, {15, 18}}, false);
        poly({{6, 9}, {3, 12}, {6, 15}}, false); poly({{18, 9}, {21, 12}, {18, 15}}, false);
        break;
    case I_SYM:   // ось и две зеркальные половинки
        for (float y : {2.f, 7.f, 12.f, 17.f}) L(12, y, 12, y + 3);
        dl->PathLineTo(p(9, 5)); dl->PathBezierCubicCurveTo(p(3, 7), p(3, 17), p(9, 19)); dl->PathStroke(col, 0, t);
        dl->PathLineTo(p(15, 5)); dl->PathBezierCubicCurveTo(p(21, 7), p(21, 17), p(15, 19)); dl->PathStroke(col, 0, t);
        break;
    case I_GRID:
        dl->AddRect(p(4, 4), p(20, 20), col, 2 * k, 0, t);
        L(9.33f, 4, 9.33f, 20); L(14.67f, 4, 14.67f, 20); L(4, 9.33f, 20, 9.33f); L(4, 14.67f, 20, 14.67f);
        break;
    case I_PERSP:
        L(2, 9, 22, 9);
        L(12, 9, 3, 21); L(12, 9, 21, 21); L(12, 9, 9, 21); L(12, 9, 15, 21);
        dl->AddCircleFilled(p(12, 9), t * 1.2f, col);
        break;
    case I_CROP:
        poly({{6, 2}, {6, 18}, {22, 18}}, false); poly({{2, 6}, {18, 6}, {18, 22}}, false);
        break;
    case I_ADJUST:
        dl->AddCircle(p(12, 12), 8.5f * k, col, 24, t);
        arc(12, 12, 8.5f, -PI / 2, PI / 2); dl->PathFillConvex(col);
        break;
    case I_LOCK:
        dl->AddRect(p(5, 11), p(19, 21), col, 2 * k, 0, t);
        arc(12, 11, 4, PI, 2 * PI); dl->PathLineTo(p(16, 11)); dl->PathStroke(col, 0, t);
        L(8, 11, 8, 8); L(16, 11, 16, 8);
        dl->AddCircleFilled(p(12, 16), t * .8f, col);
        break;
    case I_ALPHA:   // квадрат «шахматкой» с замочком
        dl->AddRect(p(3, 3), p(15, 15), col, 1.5f * k, 0, t);
        dl->AddRectFilled(p(3, 3), p(9, 9), col); dl->AddRectFilled(p(9, 9), p(15, 15), col);
        dl->AddRect(p(14, 15), p(22, 22), col, 1.5f * k, 0, t);
        arc(18, 15, 2.2f, PI, 2 * PI); dl->PathStroke(col, 0, t);
        break;
    case I_CLIP:   // стрелка вниз в слой ниже
        poly({{8, 4}, {8, 15}, {18, 15}}, false); poly({{15, 12}, {18, 15}, {15, 18}}, false);
        break;
    case I_VIEW:
        dl->PathEllipticalArcTo(p(12, 12), ImVec2(9.5f * k, 6 * k), 0, 0, 2 * PI, 32);
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        dl->AddCircleFilled(p(12, 12), 3 * k, col);
        break;
    case I_SMUDGE:   // палец
        dl->PathLineTo(p(9, 21)); dl->PathLineTo(p(9, 7)); arc(11.5f, 7, 2.5f, PI, 2 * PI); dl->PathLineTo(p(14, 13));
        dl->PathLineTo(p(18, 14)); dl->PathBezierCubicCurveTo(p(20, 15), p(19, 21), p(17, 21)); dl->PathStroke(col, 0, t);
        L(3, 12, 6, 12); L(3, 16, 6, 16);
        break;
    case I_CUT:
        dl->AddCircle(p(6, 18), 3 * k, col, 12, t); dl->AddCircle(p(18, 18), 3 * k, col, 12, t);
        L(8, 16, 18, 3); L(16, 16, 6, 3);
        break;
    case I_PASTE:
        dl->AddRect(p(5, 4), p(19, 21), col, 2 * k, 0, t);
        dl->AddRectFilled(p(9, 2), p(15, 6), col, 1.5f * k);
        L(9, 11, 15, 11); L(9, 15, 15, 15);
        break;
    case I_FOLDERPLUS:
        poly({{3, 6}, {9, 6}, {11, 9}, {21, 9}, {21, 19}, {3, 19}}, true);
        L(12, 11, 12, 17); L(9, 14, 15, 14);
        break;
    case I_OUT:   // из папки: стрелка вверх-влево
        poly({{3, 6}, {9, 6}, {11, 9}, {21, 9}, {21, 19}, {3, 19}}, true);
        L(12, 17, 12, 11); poly({{9, 13.5f}, {12, 10.5f}, {15, 13.5f}}, false);
        break;
    case I_VIDEO:
        dl->AddRect(p(3, 6), p(16, 18), col, 2 * k, 0, t);
        poly({{16, 10}, {21, 7}, {21, 17}, {16, 14}}, true);
        break;
    case I_BLUR:   // мягкие круги
        dl->AddCircle(p(12, 12), 3 * k, col, 14, t);
        for (int i = 0; i < 10; ++i) { float a0 = i * PI / 5, a1 = a0 + PI / 9; arc(12, 12, 8.5f, a0, a1); dl->PathStroke(col, 0, t); }
        break;
    case I_STAR: {
        for (int i = 0; i < 10; ++i) { float a = -PI / 2 + i * PI / 5, r = (i % 2) ? 4.f : 9.f; dl->PathLineTo(p(12 + std::cos(a) * r, 12.5f + std::sin(a) * r)); }
        dl->PathStroke(col, ImDrawFlags_Closed, t);
        break;
    }
    case I_GRADIENT:   // квадрат с переходом штриховкой
        dl->AddRect(p(3, 4), p(21, 20), col, 2 * k, 0, t);
        for (int i = 0; i < 4; ++i) { float x = 6 + i * 3.6f; float h = 1.2f + i * .9f; dl->AddRectFilled(p(x, 4), p(x + h, 20), col); }
        break;
    case I_SELBRUSH: {   // кисть и пунктир
        auto dash = [&](float a, float b, float x, float y) {
            float len = std::hypot(x - a, y - b);
            for (float t0 = 0; t0 < len; t0 += 4) { float t1 = std::min(len, t0 + 2.2f); L(a + (x - a) * t0 / len, b + (y - b) * t0 / len, a + (x - a) * t1 / len, b + (y - b) * t1 / len); }
        };
        dash(2, 3, 14, 3); dash(2, 3, 2, 15);
        poly({{8, 21}, {9.5f, 16.5f}, {19, 7}, {22, 10}, {12.5f, 19.5f}}, true);
        break;
    }
    case I_PICKPEN:   // ручка: тонкий наконечник
        poly({{4, 20}, {5.5f, 14.5f}, {16, 4}, {20, 8}, {9.5f, 18.5f}}, true);
        L(4, 20, 7.5f, 16.5f); L(14, 6, 18, 10);
        break;
    case I_NONE: break;
    }
}

static Icon itemIcon(const std::string& id) {
    auto brushIcon = [](const Brush* b) { return b ? brushKindIcon(*b) : I_BRUSH; };
    if (id.rfind("brush:", 0) == 0) { for (auto& b : app.brushes) if (b.name == id.substr(6)) return brushIcon(&b); return I_BRUSH; }
    if (id.size() == 2 && id[0] == 'p') { int i = id[1] - '1'; return brushIcon(i < (int)app.brushes.size() ? &app.brushes[i] : nullptr); }
    if (id == "brush") return I_BRUSH;
    if (id == "fit") return I_FIT;
    if (id == "flip") return I_FLIP;
    if (id == "rotL" || id == "rotR" || id == "rot0") return I_ROTATE;
    if (id == "zoomIn") return I_ZOOMIN;
    if (id == "zoomOut") return I_ZOOMOUT;
    if (id == "zoom100") return I_ZOOM;
    if (id == "lUp" || id == "lDown") return I_LAYERS;
    if (id == "open") return I_FOLDER;
    if (id == "save" || id == "saveAs") return I_SAVE;
    if (id == "new") return I_NEW;
    if (id == "import") return I_IMAGE;
    if (id == "smaller" || id == "bigger") return I_SIZE;
    if (id == "opLess" || id == "opMore") return I_OPACITY;
    if (id == "zen") return I_EYEOFF;
    if (id == "eraser") return I_ERASER;
    if (id == "pick") return I_PICK;
    if (id == "fill") return I_BUCKET;
    if (id == "hand") return I_HAND;
    if (id == "undo") return I_UNDO;
    if (id == "redo" || id == "redo2") return I_REDO;
    if (id == "colorWheel") return I_PALETTE;
    if (id == "swap") return I_SWAP;
    if (id == "lNew") return I_PLUS;
    if (id == "lMerge") return I_MERGE;
    if (id == "lClear") return I_TRASH;
    if (id == "keys") return I_KEYS;
    if (id == "settings") return I_SETTINGS;
    if (id == "radialSetup") return I_RADIAL;
    if (id == "export") return I_EXPORT;
    if (id == "select" || id == "selAll" || id == "selNone" || id == "selInvert") return I_SELECT;
    if (id == "lasso") return I_LASSO;
    if (id == "wand") return I_WAND;
    if (id == "copy" || id == "lDup") return I_COPY;
    if (id == "cut") return I_CUT;
    if (id == "paste") return I_PASTE;
    if (id == "transform") return I_MOVE;
    if (id == "symmetry") return I_SYM;
    if (id == "grid") return I_GRID;
    if (id == "persp") return I_PERSP;
    if (id == "gray") return I_ADJUST;
    if (id == "reference") return I_IMAGE;
    if (id == "canvasSize" || id == "imageSize" || id == "crop") return I_CROP;
    if (id == "adjust") return I_ADJUST;
    if (id == "flipH" || id == "flipV") return I_FLIP;
    if (id == "lFolder") return I_FOLDERPLUS;
    if (id == "lLockA") return I_ALPHA;
    if (id == "lClip") return I_CLIP;
    return I_RADIAL;
}

static std::string withKey(const char* label, const char* id) {
    std::string k = app.binds[id];
    return k.empty() ? label : std::string(label) + "   " + k;
}

static bool iconButton(const char* id, Icon ic, bool on, const std::string& tipText, float sz = 42) {
    ImVec2 size(sz * S, sz * S);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, size);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float h = animItem((std::string(id) + "#h").c_str(), hov ? 1.f : 0.f, 24), o = animItem((std::string(id) + "#o").c_str(), on ? 1.f : 0.f, 22);
    ImVec2 b(pos.x + size.x, pos.y + size.y);
    float rr = 10 * S;
    if (h > 0 && o < 1) dl->AddRectFilled(pos, b, withA(P.hv, h * (1 - o) * (act ? 1.f : .85f)), rr);
    if (o > 0) dl->AddRectFilled(pos, b, withA(P.ac, .15f * o), rr);
    drawIcon(dl, ImVec2(pos.x + size.x / 2, pos.y + size.y / 2), 22 * S * sz / 42, ic, lerpCol(P.ink, P.ac, o));
    if (!tipText.empty()) ImGui::SetItemTooltip("%s", tipText.c_str());
    return pressed;
}

static void tip(const char* t) { ImGui::SetItemTooltip("%s", t); }
static ImU32 cardBg() { return P.card; }

static void subTitle(const char* t) {
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::TextDisabled("%s", t);
}

// Подпись и значение в одной строке, слайдер на всю ширину под ними. Подсказка — при наведении.
// Ползунок как в macOS: тонкая дорожка с акцентной заливкой до ручки, белая круглая ручка с тенью.
static bool track(float* v, float lo, float hi, float full, bool log, const char* help) {
    bool ch = false;
    float kh = 18 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##s", ImVec2(full, kh + 4 * S));
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    if (help) tip(help);
    float r = kh * .5f, x1 = a.x + r, x2 = a.x + full - r;
    auto toT = [&](float val) { return log && lo > 0 ? std::log(val / lo) / std::log(hi / lo) : (val - lo) / (hi - lo); };
    if (act) {
        float t = std::clamp((ImGui::GetIO().MousePos.x - x1) / std::max(1.f, x2 - x1), 0.f, 1.f);
        float nv = log && lo > 0 ? lo * std::pow(hi / lo, t) : lo + (hi - lo) * t;
        if (nv != *v) { *v = nv; ch = true; ImGui::MarkItemEdited(ImGui::GetItemID()); }
    }
    if (hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    float t = std::clamp(toT(*v), 0.f, 1.f);
    float cy = a.y + (kh + 4 * S) / 2, kx = x1 + (x2 - x1) * t;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float th = 4 * S;
    dl->AddRectFilled(ImVec2(x1 - th / 2, cy - th / 2), ImVec2(x2 + th / 2, cy + th / 2), P.fill, th);
    dl->AddRectFilled(ImVec2(x1 - th / 2, cy - th / 2), ImVec2(kx, cy + th / 2), P.ac, th);
    float g = animItem("##grow", act ? 1.f : hov ? .5f : 0.f, 26);
    float kr = r - 2 * S + g * 1.2f * S;
    dl->AddCircleFilled(ImVec2(kx, cy + 1.2f * S), kr + .8f * S, IM_COL32(0, 0, 0, app.dark ? 90 : 38), 28);
    dl->AddCircleFilled(ImVec2(kx, cy), kr, app.dark ? COLRGB(0xE9, 0xE9, 0xEC) : IM_COL32_WHITE, 28);
    dl->AddCircle(ImVec2(kx, cy), kr, IM_COL32(0, 0, 0, 28), 28, 1.f);
    return ch;
}

static bool slider(const char* label, float* v, float lo, float hi, const char* valfmt, float shown, const char* help, bool log = false) {
    ImGui::PushID(label);
    char buf[48]; std::snprintf(buf, sizeof buf, valfmt, shown);
    float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
    ImGui::TextUnformatted(label);
    if (help) tip(help);
    ImGui::SameLine(x0 + full - ImGui::CalcTextSize(buf).x);
    ImGui::TextDisabled("%s", buf);
    bool ch = track(v, lo, hi, full, log, help);
    ImGui::PopID();
    return ch;
}

static bool toggle(const char* label, bool* v, const char* help = nullptr) {
    ImGui::PushID(label);
    float h = 20 * S, w = 34 * S;
    float full = ImGui::GetContentRegionAvail().x;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("##t", ImVec2(full, h + 8 * S));
    if (pressed) *v = !*v;
    if (help) tip(help);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(pos, ImVec2(pos.x + full - w - 6 * S, pos.y + h + 8 * S), true);
    dl->AddText(ImVec2(pos.x, pos.y + (h + 8 * S - ImGui::GetFontSize()) / 2), P.ink, label);
    dl->PopClipRect();
    float o = animItem("##k", *v ? 1.f : 0.f, 22);
    ImVec2 a(pos.x + full - w, pos.y + 4 * S);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(P.fill, P.ac, o), h / 2);
    float kx = a.x + h / 2 + (w - h) * o;
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2 + .8f * S), h / 2 - 1.5f * S, IM_COL32(0, 0, 0, 40), 24);
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2), h / 2 - 2 * S, IM_COL32_WHITE, 24);
    ImGui::PopID();
    return pressed;
}

static bool chip(const char* label, bool on) {
    ImVec2 ts = ImGui::CalcTextSize(label);
    ImVec2 size(ts.x + 20 * S, ImGui::GetFrameHeight());
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(label, size);
    bool hov = ImGui::IsItemHovered();
    float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26), o = anim(ImGui::GetItemID() + 5, on ? 1.f : 0.f, 22);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 b(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(pos, b, lerpCol(lerpCol(P.fill, P.hv, hv), withA(P.ac, 1), o * .16f), size.y / 2);
    dl->AddText(ImVec2(pos.x + 10 * S, pos.y + (size.y - ts.y) / 2), lerpCol(P.ink, P.ac, o), label);
    return pressed;
}

// Сегментный переключатель как в macOS: серая дорожка, выбранный сегмент — белая «таблетка», плавно переезжает.
static bool segmentedEx(const char* id, const char* const* opts, const Icon* icons, const char* const* tips, int n, int* v, float w) {
    ImGui::PushID(id);
    ImVec2 a = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight() + 2 * S, bw = w / n;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float rr = 8 * S;
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.fill, rr);
    float px = animItem("##pill", (float)std::clamp(*v, 0, n - 1), 22);
    if (*v >= 0 && *v < n) {
        ImVec2 p0(a.x + px * bw + 2 * S, a.y + 2 * S), p1(p0.x + bw - 4 * S, a.y + h - 2 * S);
        dl->AddRectFilled(ImVec2(p0.x, p0.y + 1 * S), ImVec2(p1.x, p1.y + 1 * S), IM_COL32(0, 0, 0, app.dark ? 70 : 22), rr - 2 * S);
        dl->AddRectFilled(p0, p1, app.dark ? COLRGB(0x5A, 0x5A, 0x60) : IM_COL32_WHITE, rr - 2 * S);
    }
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(a.x + i * bw, a.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("o", ImVec2(bw, h)) && *v != i) { *v = i; changed = true; }
        bool hov = ImGui::IsItemHovered();
        if (tips && tips[i]) tip(tips[i]);
        ImGui::PopID();
        if (i > 0 && i != *v && i - 1 != *v) {   // разделитель между невыбранными
            dl->AddLine(ImVec2(a.x + i * bw, a.y + 7 * S), ImVec2(a.x + i * bw, a.y + h - 7 * S), P.edge, 1);
        }
        ImU32 col = *v == i ? P.ink : hov ? P.ink : lerpCol(P.ink, P.mut, .55f);
        if (icons) { drawIcon(dl, ImVec2(a.x + i * bw + bw / 2, a.y + h / 2), 17 * S, icons[i], col); continue; }
        ImFont* f = (*v == i && g_bold) ? g_bold : ImGui::GetFont();
        float fs = ImGui::GetFontSize() * .93f;
        ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, opts[i]);
        if (ts.x > bw - 8 * S) { fs *= (bw - 8 * S) / ts.x; ts = f->CalcTextSizeA(fs, 1e9f, 0, opts[i]); }
        dl->AddText(f, fs, ImVec2(std::floor(a.x + i * bw + (bw - ts.x) / 2), std::floor(a.y + (h - ts.y) / 2)), col, opts[i]);
    }
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + h));
    ImGui::Dummy(ImVec2(w, 0));
    ImGui::PopID();
    return changed;
}
static bool segmented(const char* id, const char* const* opts, int n, int* v, float w) { return segmentedEx(id, opts, nullptr, nullptr, n, v, w); }

// Кнопка как в macOS: светло-серая заливка, скругление, без рамки.
static bool pushButton(const char* label, float w, Icon ic = I_NONE, bool primary = false) {
    ImVec2 ts = ImGui::CalcTextSize(label, nullptr, true);
    float h = ImGui::GetFrameHeight() + 2 * S;
    if (w <= 0) w = ts.x + 24 * S + (ic != I_NONE ? 22 * S : 0);
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool pr = ImGui::InvisibleButton(label, ImVec2(w, h));
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    float hv = anim(ImGui::GetItemID(), act ? 1.f : hov ? .6f : 0.f, 26);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = primary ? lerpCol(P.ac, IM_COL32(0, 0, 0, 255), hv * .12f) : lerpCol(P.fill, P.hv, hv);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), bg, 8 * S);
    ImU32 tc = primary ? IM_COL32_WHITE : P.ink;
    float cw = ts.x + (ic != I_NONE ? 22 * S : 0), x = a.x + std::max(8 * S, (w - cw) / 2);
    if (ic != I_NONE) { drawIcon(dl, ImVec2(x + 8 * S, a.y + h / 2), 16 * S, ic, tc); x += 22 * S; }
    dl->PushClipRect(a, ImVec2(a.x + w - 4 * S, a.y + h), true);
    dl->AddText(ImVec2(std::floor(x), std::floor(a.y + (h - ts.y) / 2)), tc, label, ImGui::FindRenderedTextEnd(label));
    dl->PopClipRect();
    return pr;
}

// Сгруппированная карточка (как формы в настройках macOS): белая подложка на сером, отступы внутри.
static std::map<ImGuiID, float> g_grpH;
static void grpBegin(const char* id, float padY = 10) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(P.card));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * S, padY * S));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
}
static void grpEnd() {
    ImGui::PopStyleVar();
    ImGuiID id = ImGui::GetCurrentWindowRead() ? ImGui::GetID("##grp") : 0;
    ImGui::EndChild();
    float h = ImGui::GetItemRectSize().y;
    float& last = g_grpH[id];
    if (std::fabs(last - h) > .5f) { last = h; app.uiAnimating = true; }   // высота подстроится на следующем кадре
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}
// Мелкая серая подпись над группой контролов.
static void caption(const char* t) {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * .87f);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
    ImGui::PopStyleColor();
}
static void hint(const char* t) {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * .87f);
    ImGui::TextWrapped("%s", t);
    ImGui::PopFont();
    ImGui::PopStyleColor();
}
static void hairline() {
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, a.y), ImVec2(a.x + ImGui::GetContentRegionAvail().x, a.y), P.sep, 1);
    ImGui::Dummy(ImVec2(0, 1 * S));
}
// Раскрывающаяся строка внутри карточки: подпись и шеврон справа, поворачивается при раскрытии.
static bool disclosure(const char* label) {
    ImGuiStorage* st = ImGui::GetStateStorage();
    ImGuiID id = ImGui::GetID(label);
    bool open = st->GetBool(id, false);
    float full = ImGui::GetContentRegionAvail().x, h = 26 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton(label, ImVec2(full, h))) { open = !open; st->SetBool(id, open); }
    bool hov = ImGui::IsItemHovered();
    float o = anim(id + 1, open ? 1.f : 0.f, 22);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = g_bold ? g_bold : ImGui::GetFont();
    dl->AddText(f, ImGui::GetFontSize(), ImVec2(a.x, a.y + (h - ImGui::GetFontSize()) / 2), P.ink, label);
    ImVec2 c(a.x + full - 8 * S, a.y + h / 2);
    float r = 3.6f * S, an = (1 - o) * -PI / 2;   // вниз, когда раскрыто
    auto rot = [&](float x, float y) { return ImVec2(c.x + x * std::cos(an) - y * std::sin(an), c.y + x * std::sin(an) + y * std::cos(an)); };
    dl->AddPolyline(std::array<ImVec2, 3>{rot(-r, -r * .5f), rot(0, r * .5f), rot(r, -r * .5f)}.data(), 3, hov ? P.ink : P.mut, 0, 1.6f * S);
    return open;
}


// Всплывающий список как в macOS: заливка без рамки и стрелки ⌃⌄ справа.
static bool comboBegin(const char* id, const char* preview) {
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10 * S, 6 * S));
    float h = ImGui::GetFrameHeight(), w = ImGui::CalcItemWidth();
    bool r = ImGui::BeginCombo(id, preview, ImGuiComboFlags_NoArrowButton);
    ImGui::PopStyleVar();
    if (r) windowShadow();
    ImVec2 c(a.x + w - 13 * S, a.y + h / 2);
    float rr = 3 * S;
    dl->AddPolyline(std::array<ImVec2, 3>{ImVec2(c.x - rr, c.y - 2 * S), ImVec2(c.x, c.y - 2 * S - rr), ImVec2(c.x + rr, c.y - 2 * S)}.data(), 3, P.mut, 0, 1.5f * S);
    dl->AddPolyline(std::array<ImVec2, 3>{ImVec2(c.x - rr, c.y + 2 * S), ImVec2(c.x, c.y + 2 * S + rr), ImVec2(c.x + rr, c.y + 2 * S)}.data(), 3, P.mut, 0, 1.5f * S);
    return r;
}

static void flowNext(float nextW) {
    float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    float x = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x * .6f;
    if (x + nextW <= right) ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * .6f);
}

// ---------------------------------------------------------------- своя строка заголовка
static float g_titleButtonsX = 1e9f;

bool titleBarHit(float x, float y, int* kind) {
    if (kind) *kind = 0;
    return app.titleH > 0 && y < app.titleH && x < g_titleButtonsX;
}

static void titleBar() {
    float H = app.titleH;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2((float)app.winW, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##title", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();
    dl->AddLine(ImVec2(o.x, o.y + H - 1), ImVec2(o.x + app.winW, o.y + H - 1), P.edge, 1);
    float cy = o.y + H / 2;   // знак программы: плашка акцентного цвета с белой волной
    float mk = 18 * S;
    ImVec2 ma(o.x + 12 * S, cy - mk / 2);
    dl->AddRectFilled(ma, ImVec2(ma.x + mk, ma.y + mk), P.ac, 5 * S);
    for (int i = 0; i <= 16; ++i) {
        float t = i / 16.f;
        dl->PathLineTo(ImVec2(ma.x + 4 * S + t * (mk - 8 * S), cy - std::sin(t * 2 * PI) * 2.6f * S));
    }
    dl->PathStroke(IM_COL32_WHITE, 0, 1.8f * S);
    std::string name = "без названия";
    if (!app.docPath.empty()) {
        auto s = app.docPath.find_last_of("/\\");
        name = s == std::string::npos ? app.docPath : app.docPath.substr(s + 1);
    }
    float tx = ma.x + mk + 10 * S, ty = cy - ImGui::GetFontSize() / 2;
    dl->AddText(ImVec2(tx, ty), P.ink, "Molbert");
    tx += ImGui::CalcTextSize("Molbert").x + 10 * S;
    dl->AddText(ImVec2(tx, ty), P.mut, name.c_str());
    tx += ImGui::CalcTextSize(name.c_str()).x + 8 * S;
    if (app.cv.modified) {
        dl->AddCircleFilled(ImVec2(tx + 3 * S, cy + .5f * S), 2.6f * S, P.ac);
        ImGui::SetCursorScreenPos(ImVec2(tx - 2 * S, cy - 6 * S));
        ImGui::InvisibleButton("dirty", ImVec2(10 * S, 12 * S));
        tip("Есть несохранённые изменения");
    }
    float bw = 46 * S;
    g_titleButtonsX = app.winW - 3 * bw - bw;
    {   // режим «только холст»
        ImVec2 a(o.x + g_titleButtonsX, o.y);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton("zen", ImVec2(bw, H - 1))) app.zen = true;
        if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + bw, a.y + H - 1), P.hv);
        drawIcon(dl, ImVec2(a.x + bw / 2, a.y + H / 2), 16 * S, I_FIT, P.ink);
        tip((std::string("Только холст — ") + (app.binds["zen"].empty() ? "Tab" : app.binds["zen"]) + "\nВыход: тот же клавишей или Esc").c_str());
    }
    bool maxd = SDL_GetWindowFlags(app.win) & SDL_WINDOW_MAXIMIZED;
    for (int i = 0; i < 3; ++i) {
        ImVec2 a(o.x + g_titleButtonsX + bw + i * bw, o.y);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        bool pr = ImGui::InvisibleButton("wb", ImVec2(bw, H - 1));
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        if (hov) dl->AddRectFilled(a, ImVec2(a.x + bw, a.y + H - 1), i == 2 ? COLRGB(0xE8, 0x11, 0x23) : P.hv);
        ImU32 col = (hov && i == 2) ? IM_COL32_WHITE : P.ink;
        ImVec2 c(a.x + bw / 2, a.y + H / 2);
        float r = 5 * S;
        if (i == 0) dl->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x + r, c.y), col, 1.f);
        else if (i == 1) {
            if (maxd) {
                dl->AddRect(ImVec2(c.x - r + 2 * S, c.y - r), ImVec2(c.x + r, c.y + r - 2 * S), col, 1 * S);
                dl->AddRectFilled(ImVec2(c.x - r, c.y - r + 2 * S), ImVec2(c.x + r - 2 * S, c.y + r), hov ? P.hv : P.pn);
                dl->AddRect(ImVec2(c.x - r, c.y - r + 2 * S), ImVec2(c.x + r - 2 * S, c.y + r), col, 1 * S);
            } else dl->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), col, 1 * S);
        } else { dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), col, 1.f); dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), col, 1.f); }
        if (pr) {
            if (i == 0) SDL_MinimizeWindow(app.win);
            else if (i == 1) { if (maxd) SDL_RestoreWindow(app.win); else SDL_MaximizeWindow(app.win); }
            else { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); }
        }
        const char* tips[3] = {"Свернуть", maxd ? "Восстановить" : "Развернуть", "Закрыть"};
        if (hov) ImGui::SetTooltip("%s", tips[i]);
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}

// ---------------------------------------------------------------- панель инструментов
// Строка меню со значком, подписью, клавишей и галочкой.
static bool menuRow(const char* id, Icon ic, const char* label, bool checked = false, bool enabled = true) {
    std::string key;
    for (auto& a : actions()) if (std::string(a.id) == id) key = app.binds[a.id];
    float w = 300 * S, h = 32 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    ImGui::BeginDisabled(!enabled);
    bool pr = ImGui::InvisibleButton("m", ImVec2(w, h));
    ImGui::EndDisabled();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool hv = ImGui::IsItemHovered() && enabled;
    if (hv) dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.ac, 7 * S);   // как в меню macOS: строка под курсором — акцентом
    ImU32 c = hv ? IM_COL32_WHITE : enabled ? P.ink : P.mut;
    drawIcon(dl, ImVec2(a.x + 16 * S, a.y + h / 2), 17 * S, ic, c);
    dl->AddText(ImVec2(a.x + 34 * S, a.y + (h - ImGui::GetFontSize()) / 2), c, label);
    float rx = a.x + w - 10 * S;
    if (checked) {
        ImVec2 q(rx - 10 * S, a.y + h / 2);
        dl->AddLine(ImVec2(q.x - 5 * S, q.y), ImVec2(q.x - 1 * S, q.y + 4 * S), hv ? c : P.ac, 2 * S);
        dl->AddLine(ImVec2(q.x - 1 * S, q.y + 4 * S), ImVec2(q.x + 6 * S, q.y - 4 * S), hv ? c : P.ac, 2 * S);
        rx -= 24 * S;
    }
    if (!key.empty()) { ImVec2 ks = ImGui::CalcTextSize(key.c_str()); dl->AddText(ImVec2(rx - ks.x, a.y + (h - ks.y) / 2), hv ? withA(IM_COL32_WHITE, .8f) : P.mut, key.c_str()); }
    if (pr) { ImGui::CloseCurrentPopup(); if (app.place.active && std::string(id) != "transform") placeCommit(); runAction(id); }
    return pr;
}

static void menuSep() { ImGui::Dummy(ImVec2(0, 2 * S)); ImVec2 a = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddLine(a, ImVec2(a.x + 300 * S, a.y), P.ln, 1); ImGui::Dummy(ImVec2(0, 3 * S)); }

static void imageMenu() {
    windowShadow();
    bool sel = app.cv.hasSel();
    menuRow("flipH", I_FLIP, "Отразить слой по горизонтали");
    menuRow("flipV", I_FLIPV, "Отразить слой по вертикали");
    menuRow("adjust", I_ADJUST, "Коррекция цвета…");
    menuRow("blurLayer", I_BLUR, "Размыть слой…");
    menuSep();
    menuRow("canvasSize", I_CANVAS, "Размер холста…");
    menuRow("imageSize", I_SIZE, "Размер изображения…");
    menuRow("crop", I_CROP, "Обрезать по выделению", false, sel);
}

static void viewMenu() {
    windowShadow();
    float iw = 300 * S;
    menuRow("grid", I_GRID, "Сетка", app.grid);
    if (app.grid) {
        ImGui::Indent(34 * S);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Ячейка");
        ImGui::SameLine(90 * S);
        ImGui::SetNextItemWidth(iw - 170 * S);
        if (ImGui::SliderFloat("##gs", &app.gridSize, 8, 400, "", ImGuiSliderFlags_Logarithmic)) saveSettings();
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f px", app.gridSize);
        ImGui::Unindent(34 * S);
    }
    menuRow("persp", I_PERSP, "Перспектива", app.persp != 0);
    if (app.persp) {
        ImGui::Indent(34 * S);
        if (chip("1 точка", app.persp == 1)) { app.persp = 1; perspReset(); }
        ImGui::SameLine();
        if (chip("2 точки", app.persp == 2)) { app.persp = 2; perspReset(); }
        ImGui::SameLine();
        if (chip("Сброс", false)) perspReset();
        ImGui::PushItemWidth(iw - 44 * S);
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(iw - 44 * S, 0));
        if (toggle("Вести линии по перспективе", &app.perspSnap, "Мазок сам ложится на ближайшую линию: к точке схода или вертикаль.\nБез этого — только прямые с зажатой Z.")) saveSettings();
        ImGui::EndGroup();
        ImGui::PopItemWidth();
        ImGui::Unindent(34 * S);
    }
    menuRow("symmetry", I_MIRROR, "Зеркальное рисование", app.cv.symX || app.cv.symY);
    if (app.cv.symX || app.cv.symY) {
        ImGui::Indent(34 * S);
        if (chip("Слева-справа", app.cv.symX)) app.cv.symX = !app.cv.symX;
        ImGui::SameLine();
        if (chip("Сверху-снизу", app.cv.symY)) app.cv.symY = !app.cv.symY;
        ImGui::Unindent(34 * S);
    }
    menuRow("gray", I_GRAY, "Оттенки серого", app.gray);
    menuRow("selHatch", I_SELECT, "Штриховка вне выделения", app.selHatch);
    menuRow("reference", I_IMAGE, "Референс в панели", !app.panelCollapsed["ref"]);
    menuRow("minimap", I_MAP, "Миникарта", app.showMap);
    menuSep();
    menuRow("flip", I_SWAP, "Отразить вид", app.v.f);
    menuRow("rot0", I_ROTL, "Сбросить поворот");
    menuRow("fit", I_FIT, "Вписать холст");
}

static void toolbar() {
    float top = app.titleH;
    ImGui::SetNextWindowPos(ImVec2(12 * S, top + (app.winH - top) * .5f), ImGuiCond_Always, ImVec2(0, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * S, 2 * S));
    ImGui::Begin("##tools", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    windowShadow();
    std::string t = curTool();
    bool er = app.brushes[app.cur].erase;
    if (iconButton("draw", I_BRUSH, t == "draw" && !er, withKey("Кисть", "brush"))) runAction("brush");
    if (iconButton("erase", I_ERASER, t == "draw" && er, withKey("Ластик", "eraser"))) runAction("eraser");
    if (iconButton("pick", I_PICK, t == "pick", withKey("Пипетка", "pick") + "\nили зажать Alt")) runAction("pick");
    if (iconButton("fill", I_BUCKET, t == "fill", withKey("Заливка", "fill"))) runAction("fill");
    if (iconButton("grad", I_GRADIENT, t == "gradient", withKey("Градиент: потяните от начала к концу", "gradient"))) runAction("gradient");
    if (iconButton("liq", I_LIQUIFY, t == "liquify", withKey("Пластика: тянуть, раздувать, сжимать, закручивать рисунок", "liquify"))) runAction("liquify");
    if (iconButton("hand", I_HAND, t == "hand", withKey("Рука — двигать холст", "hand") + "\nили зажать пробел")) runAction("hand");
    {
        Icon si = app.selMode == 1 ? I_ELLIPSE : app.selMode == 2 ? I_LASSO : app.selMode == 3 ? I_WAND : I_SELECT;
        if (iconButton("select", si, t == "select", withKey("Выделение", "select") + "\nЛассо — " + comboHuman(app.binds["lasso"]) + ", палочка — " + comboHuman(app.binds["wand"]) +
                                                       "\nShift — добавить, Alt — вычесть")) app.tool = "select";
    }
    auto sep = [] { ImGui::Dummy(ImVec2(0, 3 * S)); ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x + 9 * S, a.y), ImVec2(a.x + 33 * S, a.y), P.ln, 1); ImGui::Dummy(ImVec2(0, 3 * S)); };
    sep();
    if (iconButton("undo", I_UNDO, false, withKey("Отменить", "undo"))) runAction("undo");
    if (iconButton("redo", I_REDO, false, withKey("Вернуть", "redo"))) runAction("redo");
    sep();
    if (iconButton("transform", I_MOVE, app.place.active && app.place.kind == 1, withKey("Трансформировать: двигать, размер, поворот", "transform"))) runAction("transform");
    {
        ImVec2 bp = ImGui::GetCursorScreenPos();
        if (iconButton("image", I_IMAGE, ImGui::IsPopupOpen("##imgmenu"), "Изображение: размер, обрезка, коррекция, отражение")) ImGui::OpenPopup("##imgmenu");
        ImGui::SetNextWindowPos(ImVec2(bp.x + 50 * S, bp.y), ImGuiCond_Appearing);
        if (ImGui::BeginPopup("##imgmenu")) { imageMenu(); ImGui::EndPopup(); }
        bp = ImGui::GetCursorScreenPos();
        if (iconButton("view", I_VIEW, ImGui::IsPopupOpen("##viewmenu") || app.grid || app.persp || app.gray || app.cv.symX || app.cv.symY,
                       "Вид: сетка, перспектива, симметрия, оттенки серого, референс")) ImGui::OpenPopup("##viewmenu");
        ImGui::SetNextWindowPos(ImVec2(bp.x + 50 * S, bp.y), ImGuiCond_Appearing);
        if (ImGui::BeginPopup("##viewmenu")) { viewMenu(); ImGui::EndPopup(); }
    }
    sep();
    if (iconButton("file", I_FILE, app.showFile, "Файл: новый, открыть, сохранить")) app.showFile = !app.showFile;
    if (iconButton("settings", I_SETTINGS, app.showSettings, withKey("Настройки: тема, перо, мышь, клавиши, радиальное меню", "settings"))) app.showSettings = !app.showSettings;
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------- разделы боковой панели
// Цвет из кода: #RGB, #RRGGBB (решётка не обязательна) или «r, g, b» от 0 до 255.
static bool parseColor(const char* in, float out[3]) {
    std::string t;
    for (const char* q = in; *q; ++q) if (*q != ' ' && *q != '#') t += *q;
    if (t.empty()) return false;
    int r, g, b;
    if (std::strchr(in, ',') ? std::sscanf(in, " %d , %d , %d", &r, &g, &b) == 3 : (std::sscanf(in, " %d %d %d", &r, &g, &b) == 3 && std::strchr(in, ' '))) {
        if (r < 0 || g < 0 || b < 0 || r > 255 || g > 255 || b > 255) return false;
        out[0] = r / 255.f; out[1] = g / 255.f; out[2] = b / 255.f;
        return true;
    }
    for (char ch : t) if (!std::isxdigit((unsigned char)ch)) return false;
    if (t.size() == 3) t = {t[0], t[0], t[1], t[1], t[2], t[2]};
    if (t.size() != 6) return false;
    unsigned v = (unsigned)std::strtoul(t.c_str(), nullptr, 16);
    out[0] = ((v >> 16) & 255) / 255.f; out[1] = ((v >> 8) & 255) / 255.f; out[2] = (v & 255) / 255.f;
    return true;
}

static void addToPalette(const float c[3]) {
    for (auto& p : app.palette) if (std::fabs(p[0] - c[0]) + std::fabs(p[1] - c[1]) + std::fabs(p[2] - c[2]) < .004f) { showToast("Этот цвет уже в палитре"); return; }
    app.palette.push_back({c[0], c[1], c[2]});
    saveSettings();
}

static void swatchRow(const char* id, std::vector<std::array<float, 3>>& list, bool removable) {
    float sw = 20 * S;
    int remove = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        if (i) flowNext(sw);
        ImGui::PushID(id); ImGui::PushID((int)i);
        auto& r = list[i];
        ImVec2 a = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("s", ImVec2(sw, sw))) { float cc[3] = {r[0], r[1], r[2]}; setColor(cc); }
        bool hov = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float g = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26) * 1.5f * S;
        ImVec2 c0(a.x - g, a.y - g), c1(a.x + sw + g, a.y + sw + g);
        dl->AddRectFilled(c0, c1, ImGui::ColorConvertFloat4ToU32(ImVec4(r[0], r[1], r[2], 1)), sw * .5f + g);
        dl->AddRect(c0, c1, P.edge, sw * .5f + g, 0, 1.f);
        char hx[64]; std::snprintf(hx, sizeof hx, removable ? "#%02X%02X%02X\nПравая кнопка — убрать" : "#%02X%02X%02X",
                                   (int)std::lround(r[0] * 255), (int)std::lround(r[1] * 255), (int)std::lround(r[2] * 255));
        tip(hx);
        if (removable && hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) remove = (int)i;
        ImGui::PopID(); ImGui::PopID();
    }
    if (remove >= 0) { list.erase(list.begin() + remove); saveSettings(); }
}

// Цветовой круг в панели, как в SAI 2: кольцо оттенков и квадрат насыщенность/яркость.
static void colorRing() {
    float fw = ImGui::GetContentRegionAvail().x;
    float D = std::min(fw, 208 * S), R = D / 2, ri = R - 14 * S, q = (ri - 6 * S) * .7071f;
    ImVec2 a = ImGui::GetCursorScreenPos(), c(a.x + fw / 2, a.y + R);
    ImGui::SetCursorScreenPos(ImVec2(c.x - R, a.y));
    ImGui::InvisibleButton("##ring", ImVec2(D, D));
    static int drag = 0;
    float h, sat, val;
    ImGui::ColorConvertRGBtoHSV(app.color[0], app.color[1], app.color[2], h, sat, val);
    if (sat < .001f || val < .001f) h = app.wheel.h;
    ImVec2 m = ImGui::GetIO().MousePos;
    float dx = m.x - c.x, dy = m.y - c.y, d = std::hypot(dx, dy);
    if (ImGui::IsItemActivated()) drag = (d >= ri - 4 * S && d <= R + 4 * S) ? 1 : (std::fabs(dx) <= q + 4 * S && std::fabs(dy) <= q + 4 * S) ? 2 : 0;
    if (ImGui::IsItemActive() && drag) {
        float nc[3];
        if (drag == 1) { float an = std::atan2(dy, dx) + PI / 2; if (an < 0) an += 2 * PI; h = an / (2 * PI); if (sat < .001f) sat = 1; if (val < .001f) val = 1; }
        else { sat = std::clamp((dx + q) / (2 * q), 0.f, 1.f); val = std::clamp(1 - (dy + q) / (2 * q), 0.f, 1.f); }
        app.wheel.h = h;
        ImGui::ColorConvertHSVtoRGB(h, sat, val, nc[0], nc[1], nc[2]);
        setColor(nc);
    }
    if (ImGui::IsItemDeactivated()) { drag = 0; addRecent(); }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int N = 96;
    for (int i = 0; i < N; ++i) {
        float a0 = -PI / 2 + i * 2 * PI / N, a1 = a0 + 2 * PI / N + .01f;
        float r, g, bb; ImGui::ColorConvertHSVtoRGB((i + .5f) / N, 1, 1, r, g, bb);
        ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, bb, 1));
        dl->AddQuadFilled(ImVec2(c.x + std::cos(a0) * ri, c.y + std::sin(a0) * ri), ImVec2(c.x + std::cos(a0) * R, c.y + std::sin(a0) * R),
                          ImVec2(c.x + std::cos(a1) * R, c.y + std::sin(a1) * R), ImVec2(c.x + std::cos(a1) * ri, c.y + std::sin(a1) * ri), col);
    }

    float hr, hg, hb; ImGui::ColorConvertHSVtoRGB(h, 1, 1, hr, hg, hb);
    ImU32 hue = ImGui::ColorConvertFloat4ToU32(ImVec4(hr, hg, hb, 1));
    ImVec2 p0(c.x - q, c.y - q), p1(c.x + q, c.y + q);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32_WHITE, hue, hue, IM_COL32_WHITE);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32_BLACK, IM_COL32_BLACK);
    ImVec2 mk(c.x - q + sat * 2 * q, c.y + q - val * 2 * q);
    dl->AddCircle(mk, 6.5f * S, IM_COL32(0, 0, 0, 70), 24, 1.f * S);
    dl->AddCircle(mk, 5.5f * S, IM_COL32_WHITE, 24, 2 * S);
    float ha = -PI / 2 + h * 2 * PI, hm = (ri + R) / 2;
    ImVec2 hp(c.x + std::cos(ha) * hm, c.y + std::sin(ha) * hm);
    dl->AddCircleFilled(hp, (R - ri) / 2 - 1 * S, hue, 24);
    dl->AddCircle(hp, (R - ri) / 2, IM_COL32_WHITE, 24, 2.5f * S);
    dl->AddCircle(hp, (R - ri) / 2 + 1.5f * S, IM_COL32(0, 0, 0, 70), 24, 1.f);
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + D + 6 * S));
    ImGui::Dummy(ImVec2(0, 0));
}

// Основной и второй цвет, как в SAI: щелчок по второму — сделать основным, стрелка — поменять.
static void colorPair(float sz) {
    ImVec2 a = ImGui::GetCursorScreenPos();
    float s1 = sz * .72f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto col = [](const float* c) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], 1)); };
    ImVec2 b0(a.x + sz - s1, a.y + sz - s1);
    ImGui::SetCursorScreenPos(b0);
    if (ImGui::InvisibleButton("##c2", ImVec2(s1, s1))) runAction("swap");
    tip(withKey("Второй цвет — щелчок или клавиша, чтобы поменять местами", "swap").c_str());
    float r = s1 / 2;
    ImVec2 c2(b0.x + r, b0.y + r), c1(a.x + r, a.y + r);
    dl->AddCircleFilled(c2, r, col(app.color2), 32);
    dl->AddCircle(c2, r, P.edge, 32, 1.f);
    dl->AddCircleFilled(c1, r + 2 * S, P.card, 32);
    dl->AddCircleFilled(c1, r, col(app.color), 32);
    dl->AddCircle(c1, r, P.edge, 32, 1.f);
    ImGui::SetCursorScreenPos(ImVec2(a.x + sz + 8 * S, a.y));
}

static void colorSection() {
    grpBegin("color");
    colorRing();
    char hex[8];
    std::snprintf(hex, sizeof hex, "%02X%02X%02X", (int)std::lround(app.color[0] * 255), (int)std::lround(app.color[1] * 255), (int)std::lround(app.color[2] * 255));
    float fh = ImGui::GetFrameHeight() + 2 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    colorPair(fh * 1.15f);
    static char buf[32] = "";
    static bool editing = false;
    if (!editing) std::snprintf(buf, sizeof buf, "#%s", hex);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10 * S, 6 * S));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
    bool enter = ImGui::InputTextWithHint("##hex", "#RRGGBB или r, g, b", buf, sizeof buf, ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleVar();
    float ih = ImGui::GetItemRectSize().y;
    editing = ImGui::IsItemActive();
    tip("Код цвета: #C1D810, C1D810, #FA3 или 193, 216, 16.\nEnter — применить и добавить в палитру.");
    float parsed[3];
    bool ok = parseColor(buf, parsed);
    if (editing && ok) setColor(parsed);   // применяем на лету
    if (enter) {
        if (ok) { setColor(parsed); addToPalette(parsed); }
        else showToast("Не понял код цвета. Примеры: #C1D810 или 193, 216, 16");
    }
    if (editing) {
        ImVec2 r0 = ImGui::GetItemRectMin(), r1 = ImGui::GetItemRectMax();
        dl->AddRect(r0, r1, ok || !buf[0] ? withA(P.ac, .7f) : withA(COLRGB(0xE8, 0x11, 0x23), .8f), ImGui::GetStyle().FrameRounding, 0, 1.5f * S);
    }
    ImGui::SameLine();
    ImVec2 pb = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("addpal", ImVec2(ih, ih))) addToPalette(app.color);
    float hv = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26);
    float bh = ImGui::GetItemRectSize().y;
    dl->AddRectFilled(pb, ImVec2(pb.x + ih, pb.y + bh), lerpCol(P.fill, P.hv, hv), 7 * S);
    drawIcon(dl, ImVec2(pb.x + ih / 2, pb.y + bh / 2), 16 * S, I_PLUS, P.ink);
    tip("Добавить текущий цвет в палитру");
    ImGui::Dummy(ImVec2(0, 1 * S));
    caption("Палитра");
    if (app.palette.empty()) hint("Нажмите «+», чтобы сохранить цвет.");
    else swatchRow("pal", app.palette, true);
    if (!app.recent.empty()) { caption("Недавние"); swatchRow("rec", app.recent, false); }
    grpEnd();
}

// Превью кисти рисует тот же движок, что и холст: маленький отдельный холст, настоящий мазок с нажимом.
// Перерисовывается только когда меняются настройки кисти или цвет.
static Canvas* g_pv = nullptr;
static void brushPreview(const Brush& b) {
    float w = ImGui::GetContentRegionAvail().x, h = 62 * S;
    ImVec2 a(std::floor(ImGui::GetCursorScreenPos().x), std::floor(ImGui::GetCursorScreenPos().y));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int W = std::max(16, (int)w), H = std::max(16, (int)h);
    bool selK = b.kind == K_SELPEN || b.kind == K_SELERASE;
    float lum = .3f * app.color[0] + .59f * app.color[1] + .11f * app.color[2];
    bool darkPaper = !b.erase && !selK && b.kind == K_NORMAL && lum > .72f;   // светлую кисть — на тёмной бумаге
    char ck[96];
    std::snprintf(ck, sizeof ck, "|%d|%d|%.3f|%.3f|%.3f|%d", W, H, app.color[0], app.color[1], app.color[2], darkPaper);
    std::string key = brushLine(b) + ck;
    static std::string lastKey;
    if (!g_pv) { g_pv = new Canvas(); if (!g_pv->init()) { delete g_pv; g_pv = nullptr; } }
    if (g_pv && key != lastKey) {
        lastKey = key;
        Canvas& c = *g_pv;
        c.newDoc(W, H, true);
        auto run = [&](const Brush& br, const float col[3], const std::vector<Pt>& pts) {
            c.beginStroke(br, pts[0], col, tipTexture(br.tip));
            for (size_t i = 1; i < pts.size(); ++i) c.moveStroke(pts[i]);
            c.endStroke();
        };
        Brush flat; flat.size = (float)H * 3; flat.hard = 1; flat.sp = .05f; flat.ps = flat.po = false; flat.stab = 0;
        if (darkPaper) { float dk[3] = {.16f, .16f, .17f}; run(flat, dk, {{-10.f, H * .5f, 1}, {W + 10.f, H * .5f, 1}}); }
        if (b.kind != K_NORMAL && !selK) {   // смешивающие кисти: зелёная и красная полосы, по ним — мазок
            Brush band = flat; band.size = H * .5f;
            float g[3] = {.16f, .78f, .24f}, r[3] = {.9f, .16f, .12f};
            run(band, g, {{-10.f, H * .82f, 1}, {W * .5f, H * .82f, 1}});
            run(band, r, {{W * .5f, H * .82f, 1}, {W + 10.f, H * .82f, 1}});
        }
        Brush br = b;
        br.stab = 0;
        if (selK) { br.kind = K_NORMAL; br.erase = false; }
        float base = std::min(b.size, H * .6f);
        if (!b.tip.empty() && b.sp > .5f) base = std::min(b.size, H * .5f);   // штампы — целиком
        br.size = base;
        std::vector<Pt> pts;
        if (b.single) pts = {{W * .5f, H * .5f, .9f}};
        else {
            int n = 120;
            float x0 = 14 * S + base * .3f, x1 = W - 14 * S - base * .3f;
            for (int i = 0; i <= n; ++i) {
                float t = i / (float)n;
                float pr = std::pow(std::sin(t * PI), .7f);   // нажим: плавно давим и отпускаем
                pts.push_back({x0 + (x1 - x0) * t, H * .5f + std::sin(t * 2 * PI) * H * .16f, std::max(.02f, pr)});
            }
        }
        float ink[3] = {app.color[0], app.color[1], app.color[2]};
        if (selK) { ink[0] = .25f; ink[1] = .45f; ink[2] = .9f; }
        if (b.erase) {   // ластик: сначала полоса, потом стираем её
            Brush band = flat; band.size = H * .45f;
            float gr[3] = {.55f, .55f, .6f};
            run(band, gr, {{-10.f, H * .5f, 1}, {W + 10.f, H * .5f, 1}});
        }
        run(br, ink, pts);
        c.update();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    if (g_pv) dl->AddImageRounded((ImTextureID)(intptr_t)g_pv->compTex(), a, ImVec2(a.x + W, a.y + H), ImVec2(0, 1), ImVec2(1, 0), IM_COL32_WHITE, 8 * S);
    else dl->AddRectFilled(a, ImVec2(a.x + W, a.y + H), IM_COL32(247, 247, 249, 255), 8 * S);
    dl->AddRect(a, ImVec2(a.x + W, a.y + H), P.sep, 8 * S);
    ImGui::Dummy(ImVec2(w, h));
}

static void fillOptions() {
    grpBegin("fill");
    if (slider("Допуск", &app.fillTol, 0, 1, "%.0f%%", app.fillTol * 100, "Насколько похожие по цвету пиксели захватывать.\n0% — только точно такой же цвет, больше — шире.")) saveSettings();
    if (slider("Непрозрачность", &app.fillOp, .01f, 1, "%.0f%%", app.fillOp * 100, "Прозрачность заливки")) saveSettings();
    float g = (float)app.fillGrow;
    if (slider("Расширить край", &g, 0, 4, app.fillGrow ? "%.0f px" : "нет", g, "Заливка заходит под линию на столько пикселей.\nУбирает светлую кайму у сглаженных краёв.")) { app.fillGrow = (int)std::lround(g); saveSettings(); }
    hairline();
    if (toggle("Границы по всем слоям", &app.fillAll, "Включено — граница берётся по всему видимому рисунку (удобно заливать под линиями на другом слое).\nВыключено — только по текущему слою.")) saveSettings();
    grpEnd();
    hint("Щёлкните внутри области — она зальётся основным цветом.");
}

static void smallButtons(std::initializer_list<std::pair<const char*, const char*>> items, int perRow) {
    float sp = 6 * S;
    float bw = (ImGui::GetContentRegionAvail().x - sp * (perRow - 1)) / perRow;
    int i = 0;
    for (auto& it : items) {
        if (i % perRow) ImGui::SameLine(0, sp);
        if (pushButton(it.first, bw)) runAction(it.second);
        std::string k = app.binds[it.second];
        if (!k.empty()) tip(comboHuman(k));
        ++i;
    }
}

static void selectOptions() {
    grpBegin("sel");
    static const Icon mi[4] = {I_SELECT, I_ELLIPSE, I_LASSO, I_WAND};
    static const char* mt[4] = {"Прямоугольник", "Овал", "Лассо", "Волшебная палочка"};
    caption("Форма");
    segmentedEx("selmode", nullptr, mi, mt, 4, &app.selMode, ImGui::GetContentRegionAvail().x);
    caption("Режим");
    static const char* ops[] = {"Заменить", "Добавить", "Вычесть"};
    static const char* opt[] = {"Новое выделение вместо старого", "Добавить к выделению (или держите Shift)", "Вычесть из выделения (или держите Alt)"};
    segmentedEx("selop", ops, nullptr, opt, 3, &app.selOp, ImGui::GetContentRegionAvail().x);
    if (app.selMode == 3) {
        hairline();
        if (slider("Допуск", &app.wandTol, 0, 1, "%.0f%%", app.wandTol * 100, "Насколько похожие по цвету пиксели захватывать")) saveSettings();
        if (toggle("По всем слоям", &app.wandAll, "Включено — граница по всему видимому рисунку, выключено — по текущему слою")) saveSettings();
    }
    grpEnd();
    ImGui::Dummy(ImVec2(0, 2 * S));
    grpBegin("selact");
    smallButtons({{"Выделить всё", "selAll"}}, 1);
    if (app.cv.hasSel()) { const Rect& r = app.cv.selBox; char b[64]; std::snprintf(b, sizeof b, "Выделено %d × %d", r.w(), r.h()); hint(b); }
    grpEnd();
}

static Icon brushKindIcon(const Brush& b) {
    if (b.erase) return I_ERASER;
    if (b.kind == K_MIX) return I_OPACITY;
    if (b.kind == K_PAINT) return I_PALETTE;
    if (b.kind == K_SMUDGE) return I_SMUDGE;
    if (b.kind == K_SELPEN) return I_SELBRUSH;
    if (b.kind == K_SELERASE) return I_SELECT;
    if (b.kind == K_BLUR) return I_BLUR;
    if (!b.tip.empty()) return b.keep ? I_IMAGE : I_STAR;
    return b.size <= 8 ? I_PICKPEN : I_BRUSH;
}

static bool g_showLibrary = false;
void openLibrary() { g_showLibrary = true; }

static std::string brushKey(int i) {
    const Brush& b = app.brushes[i];
    if (app.capture == "brush#" + std::to_string(i)) return "…";
    if (!b.key.empty()) return b.key;
    if (b.erase && b.name == "Ластик") return app.binds["eraser"];
    return "";
}

static std::vector<std::string> brushSets() {
    std::vector<std::string> v;
    for (auto& b : app.brushes) if (std::find(v.begin(), v.end(), b.set) == v.end()) v.push_back(b.set);
    return v;
}

static int g_renameBrush = -1;
static char g_brushName[64];

// Ячейка кисти как в SAI: название сверху, значок снизу справа; правая кнопка — меню.
static void brushCell(int i, float w, float h) {
    Brush& b = app.brushes[i];
    ImGui::PushID(i);
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool on = i == app.cur && curTool() == "draw";
    if (ImGui::InvisibleButton("c", ImVec2(w, h))) { if (app.place.active) placeCommit(); selectBrush(i); }
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26), o = anim(ImGui::GetItemID() + 7, on ? 1.f : 0.f, 22);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(lerpCol(P.fill, P.hv, hv), withA(P.ac, 1), o * .16f), 8 * S);
    if (o > 0) dl->AddRect(a, ImVec2(a.x + w, a.y + h), withA(P.ac, o), 8 * S, 0, 1.6f * S);
    float fs = ImGui::GetFontSize() * .86f;
    dl->PushClipRect(a, ImVec2(a.x + w - 2 * S, a.y + h), true);
    // название в две строки, если длинное
    std::string nm = b.name, l1 = nm, l2;
    if (ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, nm.c_str()).x > w - 10 * S) {
        size_t sp = nm.find(' ');
        if (sp != std::string::npos) { l1 = nm.substr(0, sp); l2 = nm.substr(sp + 1); }
    }
    ImU32 tc = lerpCol(P.ink, P.ac, o);
    ImFont* nf = on && g_bold ? g_bold : ImGui::GetFont();
    dl->AddText(nf, fs, ImVec2(a.x + 7 * S, a.y + 5 * S), tc, l1.c_str());
    if (!l2.empty()) dl->AddText(nf, fs, ImVec2(a.x + 7 * S, a.y + 5 * S + fs), tc, l2.c_str());
    dl->PopClipRect();
    TipTex tt = b.tip.empty() ? TipTex{} : tipTexture(b.tip);
    ImVec2 ic(a.x + w - 14 * S, a.y + h - 13 * S);
    if (tt.mask && !b.erase) dl->AddImage((ImTextureID)(intptr_t)(b.keep ? tt.color : tt.mask), ImVec2(ic.x - 10 * S, ic.y - 10 * S), ImVec2(ic.x + 10 * S, ic.y + 10 * S),
                                          ImVec2(0, 0), ImVec2(1, 1), b.keep ? IM_COL32_WHITE : tc);
    else drawIcon(dl, ic, 15 * S, brushKindIcon(b), tc);
    std::string k = brushKey(i);
    if (!k.empty()) dl->AddText(ImGui::GetFont(), fs * .9f, ImVec2(a.x + 7 * S, a.y + h - fs - 4 * S), P.mut, k.c_str());
    if (hov) tip((b.name + (k.empty() ? "" : "  —  клавиша " + k) + "\nПравая кнопка: переименовать, клавиша, набор, копия, удалить").c_str());
    if (ImGui::BeginPopupContextItem("ctx")) {
        if (ImGui::MenuItem("Переименовать…")) { g_renameBrush = i; std::snprintf(g_brushName, sizeof g_brushName, "%s", b.name.c_str()); }
        if (ImGui::MenuItem("Назначить клавишу…")) { app.capture = "brush#" + std::to_string(i); app.capturePend.clear(); showToast("Нажмите клавишу для кисти «" + b.name + "». Esc — отмена, Backspace — убрать"); }
        if (ImGui::BeginMenu("Перенести в набор")) {
            for (auto& st : brushSets()) if (st != b.set && ImGui::MenuItem(st.c_str())) { b.set = st; saveSettings(); }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Копия")) { Brush c = b; c.name += " 2"; c.key.clear(); app.brushes.insert(app.brushes.begin() + i + 1, c); selectBrush(i + 1); saveSettings(); }
        if (ImGui::MenuItem("Удалить", nullptr, false, app.brushes.size() > 1)) {
            app.brushes.erase(app.brushes.begin() + i);
            app.cur = std::clamp(app.cur >= i ? app.cur - 1 : app.cur, 0, (int)app.brushes.size() - 1);
            if (app.prev >= (int)app.brushes.size() || app.brushes[app.prev].erase) app.prev = 0;
            saveSettings();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

// Набор кистей: вкладки наборов и сетка ячеек, как в SAI.
static void brushesSection() {
    auto sets = brushSets();
    if (std::find(sets.begin(), sets.end(), app.brushSet) == sets.end()) app.brushSet = sets.empty() ? "Основные" : sets[0];
    grpBegin("brushes");
    {   // наборы — ровная сетка одинаковых сегментов (как сегментный переключатель macOS), справа «+»
        float fh = ImGui::GetFrameHeight() + 4 * S, full = ImGui::GetContentRegionAvail().x;
        float gw = full;
        int n = (int)sets.size(), cols = std::max(1, n);
        ImFont* bf = g_bold ? g_bold : ImGui::GetFont();
        float fs = ImGui::GetFontSize() * .93f, maxW = 0;
        for (auto& st : sets) maxW = std::max(maxW, bf->CalcTextSizeA(fs, 1e9f, 0, st.c_str()).x);
        while (cols > 1 && gw / cols < maxW * .8f + 10 * S) cols = cols > 2 ? (cols + 1) / 2 : 1;   // лучше чуть уменьшить шрифт, чем ставить в столбик
        int rows = (n + cols - 1) / cols;
        float cw = gw / cols, gh = rows * fh;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + gw, a.y + gh), P.fill, 9 * S);
        int cur = 0;
        for (int q = 0; q < n; ++q) if (sets[q] == app.brushSet) cur = q;
        float px = anim(ImGui::GetID("##setx"), (float)(cur % cols), 22), py = anim(ImGui::GetID("##sety"), (float)(cur / cols), 22);
        {   // белая «таблетка» выбранного набора плавно переезжает
            ImVec2 p0(a.x + px * cw + 2 * S, a.y + py * fh + 2 * S), p1(p0.x + cw - 4 * S, p0.y + fh - 4 * S);
            dl->AddRectFilled(ImVec2(p0.x, p0.y + 1 * S), ImVec2(p1.x, p1.y + 1 * S), IM_COL32(0, 0, 0, app.dark ? 70 : 22), 7 * S);
            dl->AddRectFilled(p0, p1, app.dark ? COLRGB(0x5A, 0x5A, 0x60) : IM_COL32_WHITE, 7 * S);
        }
        for (int q = 0; q < n; ++q) {
            int c = q % cols, r = q / cols;
            ImVec2 o(a.x + c * cw, a.y + r * fh);
            ImGui::SetCursorScreenPos(o);
            ImGui::PushID(q);
            if (ImGui::InvisibleButton("set", ImVec2(cw, fh)) && q != cur) { app.brushSet = sets[q]; saveSettings(); }
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            bool on = q == cur;
            ImFont* f = on ? bf : ImGui::GetFont();
            float tfs = fs;
            ImVec2 ts = f->CalcTextSizeA(tfs, 1e9f, 0, sets[q].c_str());
            if (ts.x > cw - 10 * S) { tfs *= (cw - 10 * S) / ts.x; ts = f->CalcTextSizeA(tfs, 1e9f, 0, sets[q].c_str()); }
            dl->AddText(f, tfs, ImVec2(std::floor(o.x + (cw - ts.x) / 2), std::floor(o.y + (fh - ts.y) / 2)), on || hov ? P.ink : lerpCol(P.ink, P.mut, .45f), sets[q].c_str());
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + gh));
        ImGui::Dummy(ImVec2(full, 2 * S));
    }
    float sp = 4 * S, fw = ImGui::GetContentRegionAvail().x;
    int cols = std::max(3, (int)(fw / (76 * S)));
    float cw = (fw - sp * (cols - 1)) / cols, ch = 46 * S;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, sp));
    int n = 0;
    for (int i = 0; i < (int)app.brushes.size(); ++i) {
        if (app.brushes[i].set != app.brushSet) continue;
        if (n % cols) ImGui::SameLine();
        brushCell(i, cw, ch);
        ++n;
    }
    {   // последняя плитка — «+»: новая кисть, библиотека, наборы
        if (n % cols) ImGui::SameLine();
        ImVec2 pb = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##add", ImVec2(cw, ch))) ImGui::OpenPopup("##newbrush");
        float h2 = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 lc = lerpCol(P.mut, P.ink, h2);
        if (h2 > 0) dl->AddRectFilled(pb, ImVec2(pb.x + cw, pb.y + ch), withA(P.fill, h2), 8 * S);
        for (int side = 0; side < 4; ++side) {   // пунктирная рамка
            ImVec2 p0 = side == 0 ? pb : side == 1 ? ImVec2(pb.x + cw, pb.y) : side == 2 ? ImVec2(pb.x + cw, pb.y + ch) : ImVec2(pb.x, pb.y + ch);
            ImVec2 p1 = side == 0 ? ImVec2(pb.x + cw, pb.y) : side == 1 ? ImVec2(pb.x + cw, pb.y + ch) : side == 2 ? ImVec2(pb.x, pb.y + ch) : pb;
            float len = std::hypot(p1.x - p0.x, p1.y - p0.y), d = 4 * S;
            for (float t = 9 * S; t < len - 9 * S; t += 2 * d) {
                float t2 = std::min(t + d, len - 9 * S);
                dl->AddLine(ImVec2(p0.x + (p1.x - p0.x) * t / len, p0.y + (p1.y - p0.y) * t / len), ImVec2(p0.x + (p1.x - p0.x) * t2 / len, p0.y + (p1.y - p0.y) * t2 / len), withA(lc, .5f), 1.f);
            }
        }
        drawIcon(dl, ImVec2(pb.x + cw / 2, pb.y + ch / 2), 18 * S, I_PLUS, lc);
        tip("Новая кисть или штамп, библиотека, наборы");
    }
    ImGui::PopStyleVar();
    if (ImGui::BeginPopup("##newbrush")) {
        windowShadow();
        if (ImGui::MenuItem("Копия текущей")) { Brush c = app.brushes[app.cur]; c.name += " 2"; c.key.clear(); c.set = app.brushSet; app.brushes.push_back(c); selectBrush((int)app.brushes.size() - 1); saveSettings(); }
        if (ImGui::MenuItem("Кисть из картинки…")) openFileDialog(5);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Форма отпечатка — из вашей картинки: тёмное = краска. Рисует текущим цветом.");
        if (ImGui::MenuItem("Штамп из картинки…")) openFileDialog(6);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Картинка ставится как есть, в своих цветах. Один клик — один отпечаток.");
        ImGui::Separator();
        if (ImGui::MenuItem("Новый набор")) {
            std::string nm = "Набор";
            for (int k = 2; std::find(sets.begin(), sets.end(), nm) != sets.end(); ++k) nm = "Набор " + std::to_string(k);
            Brush c = app.brushes[app.cur]; c.name += " 2"; c.key.clear(); c.set = nm;
            app.brushes.push_back(c); app.brushSet = nm; selectBrush((int)app.brushes.size() - 1); saveSettings();
            showToast("Набор «" + nm + "» создан. Переносите в него кисти правой кнопкой");
        }
        if (ImGui::MenuItem("Библиотека стандартных кистей…")) g_showLibrary = true;
        if (ImGui::MenuItem("Загрузить набор из файла…")) openFileDialog(9);
        if (ImGui::MenuItem("Импорт кистей Photoshop (.abr)…")) openFileDialog(11);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Кисти-отпечатки из Photoshop станут новым набором.\nМожно и просто перетащить .abr в окно.");
        if (ImGui::MenuItem("Сохранить кисти в файл…")) exportBrushes();
        ImGui::EndPopup();
    }
    if (g_renameBrush >= 0) { ImGui::OpenPopup("##rename"); }
    if (ImGui::BeginPopup("##rename")) {
        ImGui::TextDisabled("Название кисти");
        ImGui::SetNextItemWidth(220 * S);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool ok = ImGui::InputText("##nm", g_brushName, sizeof g_brushName, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ok && g_renameBrush < (int)app.brushes.size()) {
            std::string nm = g_brushName;
            for (auto& c : nm) if (c == '\t' || c == '\n' || c == '|') c = ' ';
            if (!nm.empty()) app.brushes[g_renameBrush].name = nm;
            saveSettings();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!ImGui::IsPopupOpen("##rename")) g_renameBrush = -1;
    grpEnd();
}

// Свойства выбранной кисти (или настройки заливки и выделения, когда выбраны они).
static void liquifyOptions() {
    grpBegin("liq");
    static const Icon mi[4] = {I_LQPUSH, I_LQBLOAT, I_LQPINCH, I_LQTWIRL};
    static const char* mt[4] = {"Сдвиг — тянуть рисунок за пером", "Раздуть — держите перо на месте", "Сжать — держите перо на месте", "Закрутить — держите на месте, Alt — в другую сторону"};
    static const char* mn[4] = {"Сдвиг", "Раздуть", "Сжать", "Закрутить"};
    caption("Режим");
    if (segmentedEx("liqmode", nullptr, mi, mt, 4, &app.liqMode, ImGui::GetContentRegionAvail().x)) saveSettings();
    {   // подпись выбранного режима — чтобы не гадать по значку
        float fw = ImGui::GetContentRegionAvail().x, cw = fw / 4;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float fs = ImGui::GetFontSize() * .82f;
        for (int i = 0; i < 4; ++i) {
            ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, mn[i]);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x + i * cw + (cw - ts.x) / 2, a.y), i == app.liqMode ? P.ink : P.mut, mn[i]);
        }
        ImGui::Dummy(ImVec2(fw, fs + 2 * S));
    }
    hairline();
    if (slider("Размер", &app.liqSize, 5, 2000, "%.0f px", app.liqSize, "Диаметр области, которую двигаем. Быстро: [ и ]", true)) saveSettings();
    if (slider("Сила", &app.liqStrength, .05f, 1, "%.0f%%", app.liqStrength * 100, "Как сильно и быстро меняется рисунок")) saveSettings();
    grpEnd();
    hint(app.liqMode == 0 ? "Ведите пером — рисунок плывёт следом. Один мазок — один шаг отмены, Esc — отменить мазок."
                          : "Прижмите перо и держите: эффект нарастает. Можно вести. Esc — отменить мазок.");
}

static void gradientOptions() {
    grpBegin("grad");
    static const char* modes[3] = {"Линейный", "Круговой", "Зеркальный"};
    caption("Тип");
    if (segmented("gmode", modes, 3, &app.gradMode, ImGui::GetContentRegionAvail().x)) saveSettings();
    caption("Переход");
    static const char* to[2] = {"Во второй цвет", "В прозрачный"};
    int t = app.gradToClear ? 1 : 0;
    if (segmented("gto", to, 2, &t, ImGui::GetContentRegionAvail().x)) { app.gradToClear = t == 1; saveSettings(); }
    hairline();
    slider("Непрозрачность", &app.gradOp, .01f, 1, "%.0f%%", app.gradOp * 100, "Насколько плотно ложится градиент");
    grpEnd();
    hint("Потяните по холсту от начала к концу. Цвета — основной и второй (X — поменять). Работает внутри выделения.");
}

static void brushSection() {
    if (curTool() == "fill") { fillOptions(); return; }
    if (curTool() == "gradient") { gradientOptions(); return; }
    if (curTool() == "liquify") { liquifyOptions(); return; }
    if (curTool() == "select") { selectOptions(); return; }
    Brush& b = app.brushes[app.cur];
    grpBegin("bp");
    brushPreview(b);
    ImGui::Dummy(ImVec2(0, 2 * S));
    slider("Размер", &b.size, 1, 2000, b.size < 10 ? "%.1f px" : "%.0f px", b.size, "Диаметр кисти в пикселях холста.\nБыстро: [ и ] или зажать Ctrl+Shift и вести влево-вправо.", true);
    slider("Непрозрачность", &b.op, .01f, 1, "%.0f%%", b.op * 100, "Насколько плотным получится весь мазок целиком.");
    if (b.kind == K_SMUDGE) {
        slider("Сила", &b.mix, 0, 1, "%.0f%%", b.mix * 100, "Насколько сильно палец сдвигает краску");
        slider("Длина мазка", &b.persist, 0, .98f, "%.0f%%", b.persist * 100, "Как далеко тянется краска");
    } else if (b.kind == K_PAINT) {
        slider("Смешивание", &b.mix, 0, 1, "%.0f%%", b.mix * 100, "Сколько краски с холста кисть подхватывает и смешивает со своей.\n0% — чистый цвет кисти.");
        slider("Длина смешивания", &b.persist, 0, .98f, "%.0f%%", b.persist * 100, "Как долго подхваченная краска остаётся в кисти");
    } else if (b.kind == K_BLUR) {
        slider("Сила размытия", &b.mix, 0, 1, "%.0f%%", b.mix * 100, "Радиус размытия относительно размера кисти");
    }
    slider("Плотность", &b.flow, .01f, 1, "%.0f%%", b.flow * 100, "Сколько краски даёт каждый отпечаток.\nМеньше — мазок мягкий и набирается, если водить по одному месту.");
    if (b.tip.empty()) {
        float soft = 1 - b.hard;
        if (slider("Размытие края", &soft, 0, 1, "%.0f%%", soft * 100, "0% — чёткий край, как у ручки.\n100% — мягкий, растушёванный, как у аэрографа.")) b.hard = 1 - soft;
    }
    grpEnd();
    ImGui::Dummy(ImVec2(0, 2 * S));
    grpBegin("bline");
    float st = (float)b.stab;
    if (slider("Сглаживание линии", &st, 0, 15, b.stab ? "%.0f" : "выкл", st, "Стабилизатор: линия догоняет перо с задержкой и выходит ровнее.")) b.stab = (int)std::lround(st);
    toggle("Нажим — толщина", &b.ps, "Толщина линии зависит от силы нажима пера");
    if (b.ps) slider("Толщина при слабом нажиме", &b.minSize, 0, 1, "%.0f%%", b.minSize * 100,
                     "Насколько тонкой становится линия, если едва касаться.\n0% — сходит на нет (как G-перо), 100% — нажим не влияет.");
    toggle("Нажим — плотность", &b.po, "Прозрачность линии зависит от силы нажима пера");
    if (b.kind == K_SELPEN && toggle("Выделять внутри контура", &app.selFill, "Обвели замкнутый контур — выделится и всё внутри него.\nВыключено — только сама линия, как в SAI.")) saveSettings();
    grpEnd();
    ImGui::Dummy(ImVec2(0, 2 * S));
    grpBegin("bmore", 4);

    if (b.kind == K_NORMAL && disclosure("Форма и штамп")) {
        TipTex tt = tipTexture(b.tip);
        float s = 40 * S;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + s, a.y + s), P.fill, 8 * S);
        if (tt.mask) dl->AddImage((ImTextureID)(intptr_t)(b.keep ? tt.color : tt.mask), ImVec2(a.x + 3 * S, a.y + 3 * S), ImVec2(a.x + s - 3 * S, a.y + s - 3 * S),
                                  ImVec2(0, 0), ImVec2(1, 1), b.keep ? IM_COL32_WHITE : P.ink);
        else dl->AddCircleFilled(ImVec2(a.x + s / 2, a.y + s / 2), s * .32f, P.ink);
        ImGui::Dummy(ImVec2(s, s));
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (s - ImGui::GetFrameHeight() - 2 * S) / 2);
        float w2 = b.tip.empty() ? ImGui::GetContentRegionAvail().x : (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (pushButton(b.tip.empty() ? "Форма из картинки…" : "Другая картинка…", w2)) openFileDialog(4);
        tip("Взять форму отпечатка из картинки: тёмное = краска");
        if (!b.tip.empty()) {
            ImGui::SameLine();
            if (pushButton("Снова круг", ImGui::GetContentRegionAvail().x)) { b.tip.clear(); b.keep = false; }
        }
        if (!b.tip.empty()) {
            toggle("Цвета картинки (штамп)", &b.keep, "Включено — отпечаток в цветах самой картинки.\nВыключено — картинка красится текущим цветом.");
            toggle("Один отпечаток за клик", &b.single, "Ставит картинку один раз в месте нажатия, без линии");
        }
        slider("Сплющенность", &b.ratio, .1f, 1, b.ratio > .99f ? "круг" : "%.0f%%", b.ratio * 100,
               "Плоский наконечник, как у маркера или пера для каллиграфии.\nЛиния толще поперёк наклона и тоньше вдоль.");
        slider("Поворот", &b.angle, -180, 180, "%.0f°", b.angle, "Постоянный наклон отпечатка");
        toggle("Поворачивать по линии", &b.follow, "Отпечаток разворачивается по направлению движения пера");
        slider("Случайный поворот", &b.jitter, 0, 1, "%.0f%%", b.jitter * 100, "Каждый отпечаток поворачивается случайно");
        slider("Рассеивание", &b.scatter, 0, 2, "%.0f%%", b.scatter * 100, "Отпечатки разлетаются от линии в стороны");
        slider("Шаг отпечатков", &b.sp, .02f, 2, "%.0f%%", b.sp * 100, "Расстояние между отпечатками: мало — сплошная линия, много — отдельные штампы");
    }
    if (b.kind == K_NORMAL) hairline();
    if (disclosure("Дополнительно")) {
        const int show[6] = {K_NORMAL, K_PAINT, K_SMUDGE, K_BLUR, K_SELPEN, K_SELERASE};
        const char* kinds[6] = {"Рисует цветом", "Краска смешивается с холстом", "Палец: размазывает", "Размывает", "Выделяет кистью", "Стирает выделение"};
        int cur = b.kind == K_PAINT ? 1 : b.kind == K_SMUDGE || b.kind == K_MIX ? 2 : b.kind == K_BLUR ? 3 : b.kind == K_SELPEN ? 4 : b.kind == K_SELERASE ? 5 : 0;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Тип");
        ImGui::SameLine(60 * S);
        ImGui::SetNextItemWidth(-1);
        if (comboBegin("##kind", kinds[cur])) {
            for (int i = 0; i < 6; ++i) if (ImGui::Selectable(kinds[i], cur == i)) { b.kind = show[i]; if (show[i] != K_NORMAL) b.erase = false; }
            ImGui::EndCombo();
        }
        if (b.kind == K_SMUDGE || b.kind == K_PAINT || b.kind == K_MIX)
            toggle("Смешивать как краски", &b.pigment, "Включено — как настоящие краски: синий + жёлтый = зелёный.\nВыключено — как свет на экране: синий + жёлтый = серый.");
        if (b.kind == K_NORMAL) toggle("Работает как ластик", &b.erase, "Кисть стирает вместо рисования");
        if (b.tip.empty()) slider("Шаг отпечатков", &b.sp, .02f, 1.5f, "%.0f%%", b.sp * 100, "Расстояние между отпечатками в долях размера");
    }
    grpEnd();
}



static int renameId = -1;
static char renameBuf[128];

static bool flagButton(const char* id, Icon ic, const char* label, bool on, float w, const char* help) {
    ImVec2 a = ImGui::GetCursorScreenPos();
    float h = 30 * S;
    bool pr = ImGui::InvisibleButton(id, ImVec2(w, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool hov = ImGui::IsItemHovered();
    float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26), o = anim(ImGui::GetItemID() + 3, on ? 1.f : 0.f, 22);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(lerpCol(P.fill, P.hv, hv), withA(P.ac, 1), o * .16f), 8 * S);
    ImU32 c = lerpCol(P.ink, P.ac, o);
    float fs = ImGui::GetFontSize() * .9f;
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, label);
    float x = a.x + std::max(4 * S, (w - ts.x - 20 * S) / 2);
    drawIcon(dl, ImVec2(x + 7 * S, a.y + h / 2), 15 * S, ic, c);
    dl->PushClipRect(a, ImVec2(a.x + w - 3 * S, a.y + h), true);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(x + 19 * S, a.y + (h - ts.y) / 2), c, label);
    dl->PopClipRect();
    tip(help);
    return pr;
}

// Перетаскивание слоёв: за строку тянут вверх-вниз, линия показывает, куда встанет; на середине папки — внутрь.
struct LayerRowRect { int i; float y0, y1; bool folder; };
static std::vector<LayerRowRect> g_lrows, g_lrowsPrev;
static int g_ldragId = -1;      // id перетаскиваемого слоя
static int g_ldropT = -1, g_ldropW = 0;

static void layerSection() {
    Canvas& cv = app.cv;
    Layer& A = cv.active();
    grpBegin("lprops");
    ImGui::SetNextItemWidth(-1);
    if (comboBegin("##blend", kBlendNames[A.blend])) {
        for (int i = 0; i < B_COUNT; ++i) if (ImGui::Selectable(kBlendNames[i], A.blend == i)) { A.blend = i; cv.touched(); }
        ImGui::EndCombo();
    }
    tip("Режим наложения слоя: как он смешивается со слоями под ним");
    if (slider(A.folder ? "Непрозрачность папки" : "Непрозрачность слоя", &A.op, 0, 1, "%.0f%%", A.op * 100, "Прозрачность всего выбранного слоя или папки")) cv.touched();
    {
        float sp = 4 * S, fw = (ImGui::GetContentRegionAvail().x - 2 * sp) / 3;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, sp));
        ImGui::BeginDisabled(A.folder);
        if (flagButton("lockA", I_ALPHA, "Прозр.", A.lockA, fw, ("Закрепить прозрачность: краска ложится только на уже нарисованное.\nУдобно красить внутри линий и тени. " + std::string(comboHuman(app.binds["lLockA"]))).c_str())) { A.lockA = !A.lockA; cv.touched(); }
        ImGui::SameLine();
        if (flagButton("clip", I_CLIP, "Обтравка", A.clip, fw, ("Обтравочная маска: слой виден только там, где нарисован слой ниже.\nТени и блики без выхода за край. " + std::string(comboHuman(app.binds["lClip"]))).c_str())) { A.clip = !A.clip; cv.touched(); }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (flagButton("lock", I_LOCK, "Замок", A.locked, fw, "Закрыть слой от случайных изменений")) { A.locked = !A.locked; cv.touched(); }
        ImGui::PopStyleVar();
    }
    grpEnd();
    ImGui::Dummy(ImVec2(0, 2 * S));
    grpBegin("llist", 6);
    float rowH = 44 * S;
    g_lrowsPrev.swap(g_lrows);
    g_lrows.clear();
    bool ldrag = g_ldragId >= 0;
    float listX0 = ImGui::GetCursorScreenPos().x, listW = ImGui::GetContentRegionAvail().x;
    if (ldrag) {   // куда встанет: по прошлому кадру строк
        float my = ImGui::GetIO().MousePos.y;
        g_ldropT = -1;
        int lo = cv.blockStart(cv.ai), top = cv.ai;
        for (auto& r : g_lrowsPrev) {
            if (my < r.y0 || my >= r.y1) continue;
            if (r.i >= lo && r.i <= top) break;   // над самим собой — никуда
            float t = (my - r.y0) / (r.y1 - r.y0);
            g_ldropT = r.i;
            g_ldropW = r.folder && t > .3f && t < .7f ? 2 : t < .5f ? 0 : 1;
            break;
        }
        if (g_ldropT < 0 && !g_lrowsPrev.empty()) {   // выше первой или ниже последней строки
            if (my < g_lrowsPrev.front().y0) { g_ldropT = g_lrowsPrev.front().i; g_ldropW = 0; }
            else if (my >= g_lrowsPrev.back().y1) { g_ldropT = g_lrowsPrev.back().i; g_ldropW = 1; }
            if (g_ldropT >= lo && g_ldropT <= top) g_ldropT = -1;
        }
        // у краёв панели — прокрутка
        ImGuiWindow* pw = ImGui::GetCurrentWindow()->ParentWindow ? ImGui::GetCurrentWindow()->ParentWindow : ImGui::GetCurrentWindow();
        float wy0 = pw->Pos.y, wy1 = pw->Pos.y + pw->Size.y, edge = 40 * S;
        if (my < wy0 + edge) { ImGui::SetScrollY(pw, std::max(0.f, pw->Scroll.y - 12 * S)); app.uiAnimating = true; }
        else if (my > wy1 - edge) { ImGui::SetScrollY(pw, std::min(pw->ScrollMax.y, pw->Scroll.y + 12 * S)); app.uiAnimating = true; }
        if (!ImGui::IsMouseDown(0)) {   // отпустили — переносим
            if (g_ldropT >= 0) { if (app.place.active) placeCommit(); cv.moveBlockTo(g_ldropT, g_ldropW); }
            g_ldragId = -1; g_ldropT = -1; ldrag = false;
        }
    }
    for (int i = (int)cv.layers.size() - 1; i >= 0; --i) {
        bool shown = true;
        for (int p = cv.parentOf(i); p >= 0; p = cv.parentOf(p)) if (!cv.layers[p]->open) { shown = false; break; }
        if (!shown) continue;
        Layer& L = *cv.layers[i];
        bool dim = !L.vis || cv.hiddenByParent(i);
        ImGui::PushID(L.id);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        float ind = std::min(L.depth, 6) * 14 * S;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        bool sel = i == cv.ai;
        g_lrows.push_back({i, pos.y, pos.y + rowH + 2 * S, L.folder && L.open});
        bool inDrag = ldrag && i >= cv.blockStart(cv.ai) && i <= cv.ai;
        {
            float o = anim(ImGui::GetID("##selbg"), sel ? 1.f : 0.f, 22);
            if (o > 0) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), withA(P.ac, .16f * o), 8 * S);
        }
        for (int d = 0; d < std::min(L.depth, 6); ++d) dl->AddLine(ImVec2(pos.x + 34 * S + d * 14 * S, pos.y + 4 * S), ImVec2(pos.x + 34 * S + d * 14 * S, pos.y + rowH - 4 * S), P.ln, 1.f);
        ImGui::SetCursorScreenPos(pos);
        if (ImGui::InvisibleButton("eye", ImVec2(28 * S, rowH))) { L.vis = !L.vis; cv.touched(); }
        tip(L.vis ? "Скрыть" : "Показать");
        drawIcon(dl, ImVec2(pos.x + 14 * S, pos.y + rowH / 2), 16 * S, L.vis ? I_EYE : I_EYEOFF, L.vis ? P.ink : P.mut);
        float tw = 48 * S, th = 32 * S;
        float tx = pos.x + 32 * S + ind + (L.clip ? 12 * S : 0);
        if (L.clip) drawIcon(dl, ImVec2(tx - 8 * S, pos.y + rowH / 2), 12 * S, I_CLIP, P.ac);
        ImVec2 ta(tx, pos.y + (rowH - th) / 2), tb(ta.x + tw, ta.y + th);
        if (L.folder) {
            ImGui::SetCursorScreenPos(ta);
            if (ImGui::InvisibleButton("open", ImVec2(tw, th))) L.open = !L.open;
            tip(L.open ? "Свернуть папку" : "Развернуть папку");
            ImVec2 c(ta.x + 9 * S, ta.y + th / 2);
            float r = 4 * S;
            if (L.open) dl->AddTriangleFilled(ImVec2(c.x - r, c.y - r * .6f), ImVec2(c.x + r, c.y - r * .6f), ImVec2(c.x, c.y + r * .8f), P.mut);
            else dl->AddTriangleFilled(ImVec2(c.x - r * .6f, c.y - r), ImVec2(c.x - r * .6f, c.y + r), ImVec2(c.x + r * .8f, c.y), P.mut);
            drawIcon(dl, ImVec2(ta.x + 30 * S, ta.y + th / 2), 22 * S, I_FOLDER, dim ? P.mut : P.ink);
        } else {
            dl->AddRectFilled(ta, tb, IM_COL32_WHITE, 5 * S);
            float cs = 8 * S;
            for (float y = ta.y; y < tb.y; y += cs) for (float x = ta.x; x < tb.x; x += cs)
                if (((int)((x - ta.x) / cs) + (int)((y - ta.y) / cs)) & 1) dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cs, tb.x), std::min(y + cs, tb.y)), IM_COL32(0xE7, 0xE7, 0xEB, 255));
            float sc = std::min(tw / cv.w, th / cv.h);
            float iw = cv.w * sc, ih = cv.h * sc;
            ImVec2 ia(ta.x + (tw - iw) / 2, ta.y + (th - ih) / 2);
            dl->AddImageRounded((ImTextureID)(intptr_t)cv.thumb(L), ia, ImVec2(ia.x + iw, ia.y + ih), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 5 * S);
            dl->AddRect(ta, tb, sel ? withA(P.ac, .8f) : P.edge, 5 * S, 0, sel ? 1.5f * S : 1.f);
        }
        float nx = tb.x + 8 * S, nw = pos.x + w - nx;
        ImGui::SetCursorScreenPos(ImVec2(nx, pos.y));
        if (renameId == L.id) {
            ImGui::SetCursorScreenPos(ImVec2(nx, pos.y + (rowH - ImGui::GetFrameHeight()) / 2));
            ImGui::SetNextItemWidth(nw - 4 * S);
            ImGui::SetKeyboardFocusHere();
            if (ImGui::InputText("##rn", renameBuf, sizeof renameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
                if (renameBuf[0]) L.name = renameBuf;
                renameId = -1;
            } else if (ImGui::IsItemDeactivated()) { if (renameBuf[0]) L.name = renameBuf; renameId = -1; }
        } else {
            if (ImGui::InvisibleButton("row", ImVec2(std::max(1.f, nw), rowH))) { if (app.place.active) placeCommit(); cv.selectLayer(i); }
            if (ImGui::IsItemActive() && g_ldragId < 0 && ImGui::IsMouseDragging(0, 6 * S)) {   // начали тянуть
                if (app.place.active) placeCommit();
                cv.selectLayer(i);
                g_ldragId = L.id;
            }
            if (ImGui::IsItemHovered() && !ldrag) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { renameId = L.id; std::snprintf(renameBuf, sizeof renameBuf, "%s", L.name.c_str()); }
            float hh = anim(ImGui::GetItemID(), ImGui::IsItemHovered() && !sel ? 1.f : 0.f, 26);
            if (hh > 0) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), withA(P.fill, hh), 8 * S);
            tip(L.folder ? "Выбрать папку. Двойной клик — переименовать" : "Выбрать слой. Двойной клик — переименовать");
            float badges = 0;
            if (L.locked) { badges += 18 * S; drawIcon(dl, ImVec2(pos.x + w - badges + 6 * S, pos.y + rowH / 2), 13 * S, I_LOCK, P.mut); }
            if (L.lockA) { badges += 18 * S; drawIcon(dl, ImVec2(pos.x + w - badges + 6 * S, pos.y + rowH / 2), 13 * S, I_ALPHA, P.mut); }
            dl->PushClipRect(ImVec2(nx, pos.y), ImVec2(pos.x + w - badges - 4 * S, pos.y + rowH), true);
            ImFont* lf = sel && g_bold ? g_bold : ImGui::GetFont();
            dl->AddText(lf, ImGui::GetFontSize(), ImVec2(nx, pos.y + (rowH - ImGui::GetFontSize()) / 2), dim ? P.mut : P.ink, L.name.c_str());
            dl->PopClipRect();
        }
        if (inDrag) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), withA(P.card, .6f), 8 * S);   // то, что тянем, — бледнее
        if (ldrag && g_ldropT == i) {   // куда встанет
            float iy = g_ldropW == 0 ? pos.y - 1 * S : pos.y + rowH + 1 * S;
            float ix = pos.x + 30 * S + (g_ldropW == 1 && L.folder && L.open ? ind + 14 * S : ind);
            if (g_ldropW == 2) dl->AddRect(pos, ImVec2(pos.x + w, pos.y + rowH), P.ac, 8 * S, 0, 2 * S);
            else {
                dl->AddLine(ImVec2(ix, iy), ImVec2(pos.x + w - 4 * S, iy), P.ac, 2.5f * S);
                dl->AddCircle(ImVec2(ix, iy), 3.5f * S, P.ac, 12, 2 * S);
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + rowH + 2 * S));
        ImGui::Dummy(ImVec2(0, 0));
        ImGui::PopID();
    }
    if (ldrag) {   // «призрак» строки у курсора
        Layer* D = nullptr;
        for (auto& Lp : cv.layers) if (Lp->id == g_ldragId) D = Lp.get();
        if (D) {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            ImVec2 m = ImGui::GetIO().MousePos;
            float gh = 34 * S, gy = m.y + 14 * S;   // чуть ниже курсора — не закрывает линию вставки
            ImVec2 a(listX0 + 28 * S, gy), b(listX0 + listW - 4 * S, gy + gh);
            m.y = gy + gh / 2;
            softShadow(a, b, 10 * S, fg);
            fg->AddRectFilled(a, b, withA(P.card, .92f), 10 * S);
            fg->AddRect(a, b, withA(P.ac, .6f), 10 * S, 0, 1.5f * S);
            drawIcon(fg, ImVec2(a.x + 18 * S, m.y), 16 * S, D->folder ? I_FOLDER : I_LAYERS, P.ac);
            ImFont* lf = g_bold ? g_bold : ImGui::GetFont();
            fg->AddText(lf, ImGui::GetFontSize(), ImVec2(a.x + 34 * S, m.y - ImGui::GetFontSize() / 2), P.ink, D->name.c_str());
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        }
        app.uiAnimating = true;
    }
    hairline();
    const int NB = 7;
    float bw = (ImGui::GetContentRegionAvail().x - (NB - 1) * 2 * S) / NB;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * S, 2 * S));
    bool inFolder = cv.parentOf(cv.ai) >= 0;
    struct B { const char* id; Icon ic; std::string tip; } bs[NB] = {
        {"add", I_PLUS, withKey("Новый слой", "lNew")}, {"fold", inFolder ? I_OUT : I_FOLDERPLUS, inFolder ? std::string("Вынуть из папки") : withKey("Положить в новую папку", "lFolder")},
        {"dup", I_COPY, withKey("Дублировать", "lDup")}, {"merge", I_MERGE, A.folder ? std::string("Свести папку в один слой") : withKey("Объединить с нижним", "lMerge")},
        {"up", I_UP, "Выше (в папку и из папки — тоже)"}, {"down", I_DOWN, "Ниже"}, {"del", I_TRASH, A.folder ? "Удалить папку вместе с содержимым" : "Удалить слой"}};
    for (int k = 0; k < NB; ++k) {
        if (k) ImGui::SameLine();
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool pr = ImGui::InvisibleButton(bs[k].id, ImVec2(bw, 30 * S));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float hv = anim(ImGui::GetItemID(), ImGui::IsItemActive() ? 1.f : ImGui::IsItemHovered() ? .7f : 0.f, 26);
        if (hv > 0) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + 30 * S), withA(P.fill, hv), 7 * S);
        drawIcon(dl, ImVec2(p.x + bw / 2, p.y + 15 * S), 17 * S, bs[k].ic, k == 6 ? lerpCol(P.ink, COLRGB(0xE5, 0x3B, 0x30), hv) : P.ink);
        tip(bs[k].tip.c_str());
        if (pr) {
            if (app.place.active) placeCommit();
            switch (k) {
            case 0: cv.addLayer(); break;
            case 1: if (inFolder) cv.outOfFolder(); else cv.addFolder(); break;
            case 2: cv.duplicateLayer(); break;
            case 3: cv.mergeDown(); break;
            case 4: cv.moveLayer(1); break;
            case 5: cv.moveLayer(-1); break;
            case 6: { int rest = 0; for (auto& L : cv.layers) if (!L->folder) ++rest; if (rest > 1 || A.folder) cv.deleteLayer(); else showToast("Нужен хотя бы один слой"); break; }
            }
        }
    }
    ImGui::PopStyleVar();
    grpEnd();
}

// Миникарта в правом нижнем углу: весь рисунок и рамка того, что видно на экране. Щелчок или перетаскивание — перейти.
static void minimap() {
    if (!app.showMap) return;
    Canvas& cv = app.cv;
    int nw, nh;
    GLuint tex = cv.navTex(nw, nh);
    float right = app.zen ? app.winW - 12 * S : app.winW - (app.panelW + 24) * S;
    {   // весь холст и так виден — карта не нужна
        bool all = true;
        float cs[4][2] = {{0, 0}, {(float)cv.w, 0}, {(float)cv.w, (float)cv.h}, {0, (float)cv.h}};
        for (auto& c : cs) { float sx, sy; toScreen(c[0], c[1], sx, sy); if (sx < 66 * S || sx > right + 12 * S || sy < app.titleH || sy > app.winH) all = false; }
        static bool held = false;
        if (all && !held) return;
        held = ImGui::IsMouseDown(0) && held;
    }
    static bool hovered = false;
    float maxW = 150 * S, maxH = 105 * S;
    float sc = std::min(maxW / nw, maxH / nh);
    float iw = nw * sc, ih = nh * sc, pad = 6 * S, barH = 24 * S;
    float W = iw + pad * 2, H = ih + pad * 2 + (hovered ? barH + pad : 0);
    ImGui::SetNextWindowPos(ImVec2(right - W, app.winH - 12 * S - H), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(hovered ? 1.f : .55f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12 * S);
    ImGui::Begin("##minimap", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                           ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 ia = ImGui::GetCursorScreenPos();
    ImU32 tint = hovered ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 150);   // в покое — полупрозрачная
    dl->AddRectFilled(ia, ImVec2(ia.x + iw, ia.y + ih), tint, 4 * S);
    dl->AddImage((ImTextureID)(intptr_t)tex, ia, ImVec2(ia.x + iw, ia.y + ih), ImVec2(0, 0), ImVec2(1, 1), tint);
    ImGui::InvisibleButton("map", ImVec2(iw, ih));
    if (ImGui::IsItemActive()) {   // центр вида — в точку щелчка
        ImVec2 m = ImGui::GetIO().MousePos;
        float px = (m.x - ia.x) / iw * cv.w, py = (m.y - ia.y) / ih * cv.h;
        float cx = (70 * S + right) * .5f, cy = app.titleH + (app.winH - app.titleH) * .5f, sx, sy;
        toScreen(px, py, sx, sy);
        app.v.x += cx - sx; app.v.y += cy - sy;
    }
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0) runAction(ImGui::GetIO().MouseWheel > 0 ? "zoomIn" : "zoomOut");
    tip("Щёлкните или тяните — перейти к месту. Колесо — масштаб.");
    float sw = (float)app.winW, sh = (float)app.winH;   // рамка видимой области
    ImVec2 q[4];
    float pts[4][2] = {{0, app.titleH}, {sw, app.titleH}, {sw, sh}, {0, sh}};
    for (int i = 0; i < 4; ++i) { float px, py; toDoc(pts[i][0], pts[i][1], px, py); q[i] = ImVec2(ia.x + px / cv.w * iw, ia.y + py / cv.h * ih); }
    dl->PushClipRect(ImVec2(ia.x - 1, ia.y - 1), ImVec2(ia.x + iw + 1, ia.y + ih + 1), true);
    for (int i = 0; i < 4; ++i) dl->AddLine(q[i], q[(i + 1) % 4], IM_COL32(255, 255, 255, 230), 3 * S);
    for (int i = 0; i < 4; ++i) dl->AddLine(q[i], q[(i + 1) % 4], P.ac, 1.5f * S);
    dl->PopClipRect();
    hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) || ImGui::IsItemActive();
    if (!hovered && !ImGui::IsMouseHoveringRect(ImGui::GetWindowPos(), ImVec2(ImGui::GetWindowPos().x + W, ImGui::GetWindowPos().y + H))) {
        ImGui::End();
        ImGui::PopStyleVar(2);
        return;
    }
    // строка масштаба (только при наведении): − 100% + вписать
    ImGui::SetCursorScreenPos(ImVec2(ia.x, ia.y + ih + pad));
    float bw = barH, gap = 4 * S;
    auto small = [&](const char* id, Icon ic, const char* t, const char* act) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool pr = ImGui::InvisibleButton(id, ImVec2(bw, barH));
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + barH), P.hv, 7 * S);
        drawIcon(dl, ImVec2(p.x + bw / 2, p.y + barH / 2), 14 * S, ic, P.ink);
        tip(t);
        if (pr) runAction(act);
        ImGui::SameLine(0, gap);
    };
    small("zo", I_ZOOMOUT, "Отдалить", "zoomOut");
    {
        char zb[16]; std::snprintf(zb, sizeof zb, "%d%%", (int)std::lround(app.v.z * 100));
        ImVec2 p = ImGui::GetCursorScreenPos();
        float zw = iw - 4 * (bw + gap);
        if (ImGui::InvisibleButton("z100", ImVec2(zw, barH))) runAction("zoom100");
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + zw, p.y + barH), P.hv, 7 * S);
        ImVec2 ts = ImGui::CalcTextSize(zb);
        dl->AddText(ImVec2(p.x + (zw - ts.x) / 2, p.y + (barH - ts.y) / 2), P.ink, zb);
        tip("Масштаб 100%");
        ImGui::SameLine(0, gap);
    }
    small("zi", I_ZOOMIN, "Приблизить", "zoomIn");
    small("fit", I_FIT, "Вписать холст", "fit");
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("hide", ImVec2(bw, barH))) app.showMap = false;
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + barH), P.hv, 7 * S);
        float c = 4 * S; ImVec2 m(p.x + bw / 2, p.y + barH / 2);
        dl->AddLine(ImVec2(m.x - c, m.y - c), ImVec2(m.x + c, m.y + c), P.mut, 1.6f * S);
        dl->AddLine(ImVec2(m.x - c, m.y + c), ImVec2(m.x + c, m.y - c), P.mut, 1.6f * S);
        tip("Скрыть миникарту (вернуть — меню «Вид»)");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static std::map<std::string, float> g_headerY, g_secAnim;
static std::string g_dragSec;
static float g_dragGrab = 0;
static bool g_wasDragging = false;

static void sectionHeader(ImDrawList* dl, ImVec2 pos, float fw, float hh, const char* title, bool collapsed, bool hov, bool ghost, const char* sub = nullptr) {
    if (ghost) {
        softShadow(pos, ImVec2(pos.x + fw, pos.y + hh), 10 * S, dl);
        dl->AddRectFilled(pos, ImVec2(pos.x + fw, pos.y + hh), P.card, 10 * S);
    }
    float o = anim(ImHashStr(title) ^ 0x5EC, collapsed ? 0.f : 1.f, 22);
    float hv = anim(ImHashStr(title) ^ 0x4F1, hov ? 1.f : 0.f, 26);
    ImFont* f = g_bold ? g_bold : ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    float tx = pos.x + 4 * S + (ghost ? 8 * S : 0), ty = pos.y + (hh - fs) / 2;
    dl->AddText(f, fs, ImVec2(tx, ty), P.ink, title);
    if (sub) dl->AddText(ImVec2(tx + f->CalcTextSizeA(fs, 1e9f, 0, title).x + 6 * S, ty), P.mut, sub);
    // шеврон справа: вниз — раскрыт, вправо — свёрнут; ярче при наведении
    ImVec2 c(pos.x + fw - 10 * S, pos.y + hh / 2);
    float r = 3.8f * S, an = (1 - o) * -PI / 2;
    auto rot = [&](float x, float y) { return ImVec2(c.x + x * std::cos(an) - y * std::sin(an), c.y + x * std::sin(an) + y * std::cos(an)); };
    dl->AddPolyline(std::array<ImVec2, 3>{rot(-r, -r * .5f), rot(0, r * .5f), rot(r, -r * .5f)}.data(), 3, lerpCol(withA(P.mut, .6f), P.ink, hv), 0, 1.7f * S);
}

static void refSection();

static void panel() {
    float w = app.panelW * S, top = app.titleH + 12 * S;
    ImGui::SetNextWindowPos(ImVec2(app.winW - 12 * S, top), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(w, app.winH - top - 12 * S), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * S, 8 * S));
    ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    windowShadow();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
    struct Sec { const char* id; const char* title; void (*fn)(); };
    static const Sec secs[] = {{"color", "Цвет", colorSection}, {"brushes", "Кисти", brushesSection}, {"brush", "Свойства кисти", brushSection},
                               {"layers", "Слои", layerSection}, {"ref", "Референс", refSection}};
    auto& order = app.panelOrder;
    order.erase(std::remove(order.begin(), order.end(), std::string("pen")), order.end());   // перо — в настройках, не дублируем
    bool dragging = !g_dragSec.empty();
    bool justStarted = dragging && !g_wasDragging;   // первый кадр: сразу на места, без «съезда» из развёрнутого вида
    g_wasDragging = dragging;
    float hh = 34 * S, kk = 1 - std::exp(-std::min(ImGui::GetIO().DeltaTime, .05f) * 22.f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float fw = ImGui::GetContentRegionAvail().x;
    float firstY = 0, lastY = 0;
    for (size_t k = 0; k < order.size(); ++k) {
        const Sec* sec = nullptr;
        for (auto& sc : secs) if (order[k] == sc.id) sec = &sc;
        if (!sec) continue;
        ImGui::PushID(sec->id);
        bool collapsed = app.panelCollapsed[sec->id];
        ImVec2 pos = ImGui::GetCursorScreenPos();
        g_headerY[sec->id] = pos.y;
        if (k == 0) firstY = pos.y;
        lastY = pos.y;
        float& ay = g_secAnim[sec->id];
        if (!dragging || justStarted || ay == 0) ay = pos.y;
        else { ay += (pos.y - ay) * kk; if (std::fabs(pos.y - ay) < .5f) ay = pos.y; }   // плавный сдвиг к новому месту
        if (ay != pos.y) app.uiAnimating = true;
        ImGui::InvisibleButton("hdr", ImVec2(fw, hh));
        bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
        if (act && !dragging && std::fabs(ImGui::GetMouseDragDelta(0, 4 * S).y) > 0) { g_dragSec = sec->id; g_dragGrab = ImGui::GetIO().MouseClickedPos[0].y - pos.y; }
        if (ImGui::IsItemDeactivated()) {
            if (g_dragSec.empty()) app.panelCollapsed[sec->id] = !collapsed;
            g_dragSec.clear();
            saveSettings();
        }
        if (!dragging) tip("Щелчок — свернуть или развернуть.\nПотяните вверх или вниз, чтобы переставить раздел.");
        if (g_dragSec == sec->id) {   // место, куда встанет раздел
            ImVec2 a(pos.x, ay);
            dl->AddRectFilled(a, ImVec2(a.x + fw, a.y + hh), withA(P.ac, .10f), 10 * S);
        } else {
            std::string sid = sec->id, tool = curTool();
            const char* title = sec->title;
            const char* sub = nullptr;
            if (sid == "brush") {
                if (tool == "fill") title = "Заливка";
                else if (tool == "select") title = "Выделение";
                else if (tool == "gradient") title = "Градиент";
                else if (tool == "liquify") title = "Пластика";
                else { title = app.brushes[app.cur].name.c_str(); sub = "настройки"; }
            }
            sectionHeader(dl, ImVec2(pos.x, ay), fw, hh, title, collapsed || dragging, hov && !dragging, false, sub);
        }
        // раскрытие и сворачивание — плавно: содержимое показывается в растущей по высоте «шторке»
        static std::map<std::string, float> contentH;
        float open = anim(ImGui::GetID("##open"), collapsed || dragging ? 0.f : 1.f, 18);
        if (dragging) open = 0;
        if (open > 0) {
            float y0 = ImGui::GetCursorScreenPos().y;
            bool partial = open < 1;
            float ch = contentH[sec->id];
            if (partial) ImGui::PushClipRect(ImVec2(pos.x - 4 * S, y0), ImVec2(pos.x + fw + 4 * S, y0 + ch * open), true);
            sec->fn();
            float hNow = ImGui::GetCursorScreenPos().y - y0;
            if (partial) {
                ImGui::PopClipRect();
                ImGui::SetCursorScreenPos(ImVec2(pos.x, y0 + std::min(hNow, ch) * open));
                ImGui::Dummy(ImVec2(0, 0));
            }
            if (!partial || ch == 0) contentH[sec->id] = hNow;
        }
        if (!dragging) ImGui::Dummy(ImVec2(0, 6 * S));
        ImGui::PopID();
    }
    if (!g_dragSec.empty()) {
        app.uiAnimating = true;   // заголовок под курсором — рисуем каждый кадр
        if (ImGui::IsMouseDown(0)) {
            float gy = std::clamp(ImGui::GetIO().MousePos.y - g_dragGrab, firstY - 6 * S, lastY + 6 * S);
            const Sec* ds = nullptr;
            for (auto& sc : secs) if (g_dragSec == sc.id) ds = &sc;
            if (ds) sectionHeader(ImGui::GetForegroundDrawList(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetStyle().WindowPadding.x, gy), fw, hh, ds->title, true, false, true);
            auto it = std::find(order.begin(), order.end(), g_dragSec);
            if (it != order.end()) {
                size_t k = it - order.begin();
                float mid = gy + hh / 2;
                if (k > 0 && mid < g_headerY[order[k - 1]] + hh / 2) std::swap(order[k], order[k - 1]);
                else if (k + 1 < order.size() && mid > g_headerY[order[k + 1]] + hh / 2) std::swap(order[k], order[k + 1]);
            }
        } else { g_dragSec.clear(); saveSettings(); }
    }
    ImGui::PopStyleVar();
    // ширина панели: тянуть за левый край
    {
        ImVec2 wp = ImGui::GetWindowPos();
        float wh = ImGui::GetWindowHeight();
        ImGui::SetCursorScreenPos(ImVec2(wp.x - 4 * S, wp.y + 14 * S));
        ImGui::PushClipRect(ImVec2(wp.x - 6 * S, wp.y), ImVec2(wp.x + 6 * S, wp.y + wh), false);
        ImGui::InvisibleButton("##resize", ImVec2(9 * S, wh - 28 * S));
        bool hv = ImGui::IsItemHovered(), ac = ImGui::IsItemActive();
        if (hv || ac) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            ImGui::GetForegroundDrawList()->AddLine(ImVec2(wp.x, wp.y + 16 * S), ImVec2(wp.x, wp.y + wh - 16 * S), ac ? P.ac : P.mut, 2 * S);
        }
        if (ac) {
            float nw = (app.winW - 12 * S - ImGui::GetIO().MousePos.x) / S;
            app.panelW = std::clamp(nw, 240.f, std::min(600.f, app.winW / S * .6f));
        }
        if (ImGui::IsItemDeactivated()) saveSettings();
        if (hv && !ac) tip("Потяните, чтобы сделать панель шире или уже");
        ImGui::PopClipRect();
    }
    ImGui::End();
}


// Плавающая панель выделения (как в Procreate): видно, что выделение активно, и его легко снять.
static void selectionBar() {
    if (!app.cv.hasSel() || app.place.active || app.zen) return;
    bool wide = app.winW > 900 * S;
    float cx = wide ? (70 * S + app.winW - (app.panelW + 24) * S) * .5f : app.winW * .5f;
    ImGui::SetNextWindowPos(ImVec2(cx, app.winH - 52 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 4 * S));
    ImGui::Begin("##selbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    windowShadow();
    struct B { const char* label; const char* act; Icon ic; };
    static const B bs[] = {{"Снять", "selNone", I_SELECT}, {"Инверсия", "selInvert", I_SWAP}, {"Трансформ", "transform", I_MOVE}, {"Очистить", "lClear", I_TRASH}};
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        if (pushButton(bs[i].label, 0, bs[i].ic, i == 0)) runAction(bs[i].act);
        std::string k = app.binds[bs[i].act];
        if (!k.empty()) tip(comboHuman(k));
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}

static void statusBar() {
    char b[160];
    std::snprintf(b, sizeof b, "%d%%     %d°%s     %d × %d     нажим %.2f", (int)std::lround(app.v.z * 100), (int)std::lround(app.v.r),
                  app.v.f ? " ↔" : "", app.cv.w, app.cv.h, app.penIn ? app.penP : 0.f);
    bool wide = app.winW > 760 * S;
    float cx = wide ? (70 * S + app.winW - (app.panelW + 24) * S) * .5f : app.winW * .5f;
    ImGui::SetNextWindowPos(ImVec2(cx, app.winH - 12 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(10, 10));
    ImGui::Begin("##status", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                          ImGuiWindowFlags_NoInputs);
    windowShadow();
    ImGui::TextDisabled("%s", b);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

// ---------------------------------------------------------------- окна
static bool beginDialog(const char* title, bool* open, float w) {
    ImGui::SetNextWindowSize(ImVec2(w * S, 0), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * S, 14 * S));
    bool r = ImGui::Begin(title, open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    if (r) windowShadow();
    return r;
}

static std::string shortPath(const std::string& p) {
    auto s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

// Файл: при запуске — стартовое окно (новый холст или открыть), позже — ещё и сохранение.
static bool iconTextButton(const char* id, Icon ic, const char* label, ImVec2 size, bool primary = false) {
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool pr = ImGui::InvisibleButton(id, size);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float hv = anim(ImGui::GetItemID(), act ? 1.f : hov ? .6f : 0.f, 26);
    ImU32 bg = primary ? lerpCol(P.ac, IM_COL32(0, 0, 0, 255), hv * .12f) : lerpCol(P.fill, P.hv, hv);
    dl->AddRectFilled(a, ImVec2(a.x + size.x, a.y + size.y), bg, 10 * S);
    ImU32 fg = primary ? IM_COL32_WHITE : P.ink;
    ImVec2 ts = ImGui::CalcTextSize(label);
    float iw = ic != I_NONE ? 26 * S : 0, x = a.x + (size.x - ts.x - iw) / 2;
    if (ic != I_NONE) drawIcon(dl, ImVec2(x + 9 * S, a.y + size.y / 2), 18 * S, ic, fg);
    dl->AddText(ImVec2(x + iw, a.y + (size.y - ts.y) / 2), fg, label);
    return pr;
}

static std::string folderOf(const std::string& p) {
    auto s = p.find_last_of("/\\");
    return s == std::string::npos ? "" : p.substr(0, s);
}

static void fileWindow(bool start) {
    bool* open = start ? &app.showStart : &app.showFile;
    if (!*open) return;
    const float pad = 22 * S, gap = 14 * S, cardW = 300 * S, cardH = 292 * S, W = pad * 2 + cardW * 2 + gap;
    ImGui::SetNextWindowSize(ImVec2(W, 0), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.titleH + (app.winH - app.titleH) * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, 18 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    bool vis = ImGui::Begin(start ? "##start" : "##file", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar);
    if (vis) windowShadow();
    ImGui::PopStyleVar(2);
    if (!vis) { ImGui::End(); return; }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // шапка
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.35f);
    ImGui::TextUnformatted(start ? "Molbert" : "Файл");
    ImGui::PopFont();
    ImGui::TextDisabled(start ? "Создайте новый рисунок или продолжите начатый." : "Новый холст, открыть, сохранить или экспортировать.");
    {
        float cb = 32 * S;
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 backup = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(wp.x + W - cb - 14 * S, wp.y + 14 * S));
        ImVec2 a = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("close", ImVec2(cb, cb))) *open = false;
        if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + cb, a.y + cb), P.hv, 8 * S);
        float r = 6 * S; ImVec2 c(a.x + cb / 2, a.y + cb / 2);
        dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), P.ink, 1.6f * S);
        dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), P.ink, 1.6f * S);
        tip("Закрыть (Esc)");
        ImGui::SetCursorScreenPos(backup);
    }
    ImGui::Dummy(ImVec2(0, 6 * S));
    if (!app.recoveryPath.empty()) {   // после сбоя
        ImVec2 a = ImGui::GetCursorScreenPos();
        float bw = W - pad * 2, bh = 52 * S;
        dl->AddRectFilled(a, ImVec2(a.x + bw, a.y + bh), withA(P.ac, .12f), 12 * S);
        dl->AddRect(a, ImVec2(a.x + bw, a.y + bh), withA(P.ac, .6f), 12 * S);
        std::string nm = app.recoveryDoc.empty() ? "без названия" : shortPath(app.recoveryDoc);
        dl->AddText(ImVec2(a.x + 16 * S, a.y + 8 * S), P.ink, "Есть несохранённый рисунок с прошлого раза");
        dl->AddText(ImVec2(a.x + 16 * S, a.y + 28 * S), P.mut, nm.c_str());
        ImGui::SetCursorScreenPos(ImVec2(a.x + bw - 250 * S, a.y + 9 * S));
        if (iconTextButton("recover", I_NONE, "Восстановить", ImVec2(140 * S, 34 * S), true)) recoverAutosave();
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("dropr", I_NONE, "Удалить", ImVec2(92 * S, 34 * S))) dropRecovery();
        tip("Удалить сохранённую копию навсегда");
        ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + bh + 10 * S));
    }
    auto card = [&](const char* id, float w, float h) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, V(cardBg()));
        ImGui::PushStyleColor(ImGuiCol_Border, V(P.ln));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12 * S);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * S, 14 * S));
        ImGui::BeginChild(id, ImVec2(w, h), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    };
    auto cardDone = [] { ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor(2); };

    // новый холст
    card("new", cardW, cardH);
    {
        ImGui::TextUnformatted("Новый холст");
        ImGui::TextDisabled("Размер в пикселях");
        float iw = (ImGui::GetContentRegionAvail().x - 24 * S) / 2;
        ImGui::SetNextItemWidth(iw); ImGui::InputInt("##w", &app.newW, 0);
        ImGui::SameLine(0, 0); ImGui::Dummy(ImVec2(24 * S, 0)); 
        ImVec2 xp = ImGui::GetItemRectMin();
        dl = ImGui::GetWindowDrawList();
        ImVec2 xs = ImGui::CalcTextSize("×");
        dl->AddText(ImVec2(xp.x + (24 * S - xs.x) / 2, xp.y + (ImGui::GetFrameHeight() - xs.y) / 2), P.mut, "×");
        ImGui::SameLine(0, 0); ImGui::SetNextItemWidth(iw); ImGui::InputInt("##h", &app.newH, 0);
        app.newW = std::clamp(app.newW, 16, app.cv.maxTex); app.newH = std::clamp(app.newH, 16, app.cv.maxTex);
        ImGui::Dummy(ImVec2(0, 2 * S));
        struct Pr { const char* n; int w, h; } pr[] = {{"1920 × 1080", 1920, 1080}, {"A4 · 300 dpi", 2480, 3508}, {"3000 × 3000", 3000, 3000}, {"4K", 3840, 2160}};
        float bw = (ImGui::GetContentRegionAvail().x - 6 * S) / 2, bh = 32 * S;
        for (int i = 0; i < 4; ++i) {
            if (i % 2) ImGui::SameLine(0, 6 * S);
            ImGui::PushID(i);
            ImVec2 a = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("pr", ImVec2(bw, bh))) { app.newW = pr[i].w; app.newH = pr[i].h; }
            bool on = app.newW == pr[i].w && app.newH == pr[i].h, hov = ImGui::IsItemHovered();
            dl->AddRectFilled(a, ImVec2(a.x + bw, a.y + bh), hov ? P.hv : P.pn, 8 * S);
            dl->AddRect(a, ImVec2(a.x + bw, a.y + bh), on ? P.ac : P.edge, 8 * S, 0, on ? 1.6f * S : 1.f);
            ImVec2 ts = ImGui::CalcTextSize(pr[i].n);
            dl->AddText(ImVec2(a.x + (bw - ts.x) / 2, a.y + (bh - ts.y) / 2), on ? P.ink : P.mut, pr[i].n);
            ImGui::PopID();
        }
        if (!start && app.cv.modified) ImGui::TextDisabled("Рисунок не сохранён — спросим.");
        ImGui::SetCursorPosY(cardH - 14 * S - 40 * S);
        if (iconTextButton("create", I_PLUS, "Создать холст", ImVec2(ImGui::GetContentRegionAvail().x, 40 * S), true)) guardAction("new");
    }
    cardDone();
    ImGui::SameLine(0, gap);

    // открыть и недавние
    card("open", cardW, cardH);
    {
        ImGui::TextUnformatted("Открыть");
        ImGui::TextDisabled("Проект .molbert или картинка");
        if (iconTextButton("openf", I_FOLDER, "Открыть файл…", ImVec2(ImGui::GetContentRegionAvail().x, 40 * S))) { *open = false; guardAction("open"); }
        ImGui::Dummy(ImVec2(0, 2 * S));
        ImGui::TextDisabled("Недавние");
        if (app.recentFiles.empty()) {
            ImGui::Dummy(ImVec2(0, 20 * S));
            const char* e = "Здесь появятся файлы,\nкоторые вы откроете или сохраните.";
            ImVec2 ts = ImGui::CalcTextSize(e);
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ts.x) / 2);
            ImGui::TextDisabled("%s", e);
        } else {
            std::string toOpen;
            ImGui::BeginChild("recent", ImVec2(0, 0), 0);
            for (auto& f : app.recentFiles) {
                ImGui::PushID(f.c_str());
                ImVec2 a = ImGui::GetCursorScreenPos();
                float rw = ImGui::GetContentRegionAvail().x, rh = 40 * S;
                if (ImGui::InvisibleButton("r", ImVec2(rw, rh))) toOpen = f;
                tip(f.c_str());
                ImDrawList* d2 = ImGui::GetWindowDrawList();
                if (ImGui::IsItemHovered()) d2->AddRectFilled(a, ImVec2(a.x + rw, a.y + rh), P.hv, 8 * S);
                drawIcon(d2, ImVec2(a.x + 16 * S, a.y + rh / 2), 18 * S, I_FILE, P.mut);
                std::string nm = shortPath(f), dir = folderOf(f);
                d2->PushClipRect(a, ImVec2(a.x + rw - 6 * S, a.y + rh), true);
                d2->AddText(ImVec2(a.x + 34 * S, a.y + 4 * S), P.ink, nm.c_str());
                d2->AddText(ImGui::GetFont(), ImGui::GetFontSize() * .85f, ImVec2(a.x + 34 * S, a.y + 22 * S), P.mut, dir.c_str());
                d2->PopClipRect();
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (!toOpen.empty()) { *open = false; guardAction("openPath:" + toOpen); }
        }
    }
    cardDone();

    if (!start) {
        ImGui::Dummy(ImVec2(0, 4 * S));
        ImGui::TextDisabled("Этот рисунок");
        float bw = (W - pad * 2 - 4 * 8 * S) / 5, bh = 40 * S;
        if (iconTextButton("save", I_SAVE, "Сохранить", ImVec2(bw, bh))) { saveProject(false); app.showFile = false; }
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("saveas", I_SAVE, "Как…", ImVec2(bw, bh))) { saveProject(true); app.showFile = false; }
        tip("Сохранить как новый файл");
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("exp", I_EXPORT, "Экспорт…", ImVec2(bw, bh))) { app.showExport = true; app.showFile = false; }
        tip("PNG, JPEG, PSD со слоями…");
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("imp", I_IMAGE, "Слой…", ImVec2(bw, bh))) { openFileDialog(1); app.showFile = false; }
        tip("Добавить картинку новым слоем. Можно просто перетащить файл в окно или вставить Ctrl+V.");
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("tl", I_VIDEO, "Таймлапс…", ImVec2(bw, bh))) { exportTimelapse(); app.showFile = false; }
        tip("Видео процесса рисования (AVI). Записывается само, пока вы рисуете, и хранится в файле .molbert.");
    } else {
        ImGui::Dummy(ImVec2(0, 2 * S));
        ImGui::TextDisabled("Позже это окно открывается кнопкой «Файл» слева или Ctrl+N.");
    }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)) *open = false;
    ImGui::End();
}

// Окно «сохранить изменения?» — в стиле программы, вместо системного.
static void confirmWindow() {
    if (app.confirmAction.empty()) return;
    if (!ImGui::IsPopupOpen("##confirm")) ImGui::OpenPopup("##confirm");
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(420 * S, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * S, 18 * S));
    if (ImGui::BeginPopupModal("##confirm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        const std::string& a = app.confirmAction;
        const char* q = a == "quit" ? "Сохранить рисунок перед выходом?" : a == "new" ? "Сохранить рисунок перед созданием нового?" : "Сохранить рисунок перед открытием другого?";
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float r = 16 * S;
        dl->AddCircleFilled(ImVec2(p.x + r, p.y + r), r, withA(P.ac, .15f), 24);
        dl->AddLine(ImVec2(p.x + r, p.y + r - 7 * S), ImVec2(p.x + r, p.y + r + 2 * S), P.ac, 2.4f * S);
        dl->AddCircleFilled(ImVec2(p.x + r, p.y + r + 7 * S), 1.6f * S, P.ac);
        ImGui::Dummy(ImVec2(2 * r, 2 * r));
        ImGui::SameLine(0, 14 * S);
        ImGui::BeginGroup();
        ImGui::TextUnformatted(q);
        std::string name = "без названия";
        if (!app.docPath.empty()) { auto s = app.docPath.find_last_of("/\\"); name = s == std::string::npos ? app.docPath : app.docPath.substr(s + 1); }
        ImGui::TextDisabled("«%s» — изменения не сохранены.", name.c_str());
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, 10 * S));
        float bw = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        int choice = -1;
        if (ImGui::Button("Отмена", ImVec2(bw, 34 * S))) choice = 2;
        ImGui::SameLine();
        if (ImGui::Button("Не сохранять", ImVec2(bw, 34 * S))) choice = 1;
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, V(P.ac));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V(withA(P.ac, .88f)));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, V(withA(P.ac, .75f)));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button("Сохранить", ImVec2(bw, 34 * S))) choice = 0;
        ImGui::PopStyleColor(4);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) choice = 2;
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) choice = 0;
        if (choice >= 0) { ImGui::CloseCurrentPopup(); confirmChoice(choice); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

static void exportWindow() {
    if (!app.showExport) return;
    if (!beginDialog("Экспорт", &app.showExport, 430)) { ImGui::End(); return; }
    ImGui::TextDisabled("Формат");
    const char* notes[5] = {"Без потерь, с прозрачностью. Лучший выбор для интернета.", "Маленький файл, без прозрачности (фон станет белым).",
                            "Без сжатия, без прозрачности.", "Без потерь, с прозрачностью, для старых программ.",
                            "Photoshop: все слои с именами, режимами и прозрачностью. Откроется в Krita, SAI, Clip Studio."};
    for (int i = 0; i < 5; ++i) {
        if (ImGui::RadioButton(kExportName[i], app.exportFmt == i)) app.exportFmt = i;
        if (app.exportFmt == i) {
            ImGui::Indent(26 * S);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 340 * S);
            ImGui::TextDisabled("%s", notes[i]);
            ImGui::PopTextWrapPos();
            ImGui::Unindent(26 * S);
        }
    }
    ImGui::Dummy(ImVec2(0, 4 * S));
    if (app.exportFmt == 1) {
        float q = (float)app.jpgQ;
        if (slider("Качество", &q, 40, 100, "%.0f", q, "Выше — чётче и тяжелее файл. 90 — хороший баланс.")) app.jpgQ = (int)std::lround(q);
    }
    if (app.exportFmt == 0 || app.exportFmt == 3 || app.exportFmt == 4) toggle("Белый фон вместо прозрачного", &app.exportBg, "Прозрачные места станут белыми");
    ImGui::TextDisabled("%d × %d пикселей, видимые слои", app.cv.w, app.cv.h);
    ImGui::Dummy(ImVec2(0, 4 * S));
    if (ImGui::Button("Экспортировать…", ImVec2(-1, 34 * S))) { openFileDialog(3); app.showExport = false; saveSettings(); }
    ImGui::End();
}

// ---------------------------------------------------------------- окно настроек
// Своя шапка, разделы слева, справа карточки со строками «название + пояснение — элемент».
static float g_rowY = 0, g_rowH = 0;
static bool g_rowFirst = true;

static void cardBegin(const char* id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(cardBg()));
    ImGui::PushStyleColor(ImGuiCol_Border, V(P.ln));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * S, 4 * S));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    g_rowFirst = true;
}
static void cardEnd() {
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 8 * S));
}
static void cardTitle(const char* t) { ImGui::TextDisabled("%s", t); }

static void row(const char* title, const char* desc, float cw) {
    if (!g_rowFirst) {
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, a.y), ImVec2(a.x + ImGui::GetContentRegionAvail().x, a.y), P.ln, 1);
    }
    g_rowFirst = false;
    ImGui::Dummy(ImVec2(0, 6 * S));
    float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
    g_rowY = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(x0 + full - cw - 16 * S);
    if (!desc) ImGui::AlignTextToFramePadding();   // одна строка — по центру элемента справа
    ImGui::TextUnformatted(title);
    if (desc) { ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut)); ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * .9f); ImGui::TextWrapped("%s", desc); ImGui::PopFont(); ImGui::PopStyleColor(); }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    g_rowH = ImGui::GetItemRectSize().y;
    ImGui::SameLine(x0 + full - cw);
    ImGui::SetCursorPosY(g_rowY + std::max(0.f, (g_rowH - ImGui::GetFrameHeight()) / 2));
}
static void rowEnd() {
    float y = std::max(ImGui::GetCursorPosY(), g_rowY + g_rowH + ImGui::GetStyle().ItemSpacing.y);
    ImGui::SetCursorPosY(y);
    ImGui::Dummy(ImVec2(0, 2 * S));
}

static bool switchCtl(const char* id, bool* v) {
    float h = 20 * S, w = 34 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    a.y += (ImGui::GetFrameHeight() - h) / 2;
    ImGui::PushID(id);
    bool pr = ImGui::InvisibleButton("sw", ImVec2(w, ImGui::GetFrameHeight()));
    if (pr) { *v = !*v; saveSettings(); }
    float o = animItem("##k", *v ? 1.f : 0.f, 22);
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(P.fill, P.ac, o), h / 2);
    float kx = a.x + h / 2 + (w - h) * o;
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2 + .8f * S), h / 2 - 1.5f * S, IM_COL32(0, 0, 0, 40), 24);
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2), h / 2 - 2 * S, IM_COL32_WHITE, 24);
    return pr;
}


static bool valueSlider(const char* id, float* v, float lo, float hi, const char* fmt, float shown, float w) {
    char buf[32]; std::snprintf(buf, sizeof buf, fmt, shown);
    float vw = 52 * S;
    ImGui::PushID(id);
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + (ImGui::GetFrameHeight() - 22 * S) / 2));
    bool ch = track(v, lo, hi, w - vw, false, nullptr);
    float tw = ImGui::CalcTextSize(buf).x;
    ImGui::GetWindowDrawList()->AddText(ImVec2(a.x + w - tw, a.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) / 2), P.mut, buf);
    ImGui::PopID();
    return ch;
}

static const char* kMouseOpts[] = {"radial", "pick", "hand", "wheel", "none"};
static const char* kMouseNames[] = {"Радиальное меню", "Пипетка", "Рука", "Цветовой круг", "Ничего"};

static void mouseRow(const char* title, const char* desc, std::string* v) {
    row(title, desc, 200 * S);
    int cur = 4;
    for (int i = 0; i < 5; ++i) if (*v == kMouseOpts[i]) cur = i;
    ImGui::SetNextItemWidth(200 * S);
    ImGui::PushID(title);
    if (comboBegin("##m", kMouseNames[cur])) {
        for (int i = 0; i < 5; ++i) if (ImGui::Selectable(kMouseNames[i], i == cur)) { *v = kMouseOpts[i]; saveSettings(); }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    rowEnd();
}

static const char* kClickOpts[] = {"none", "radial", "wheel", "pickHere", "eraser", "undo", "redo", "swap", "selNone", "fit", "flip"};
static const char* kClickNames[] = {"Ничего", "Радиальное меню", "Цветовой круг", "Взять цвет под пером", "Ластик ↔ кисть", "Отменить", "Вернуть",
                                    "Поменять цвета", "Снять выделение", "Вписать холст", "Отразить вид"};
static void clickRow(const char* title, const char* desc, std::string* v) {
    const int n = (int)(sizeof kClickOpts / sizeof *kClickOpts);
    row(title, desc, 200 * S);
    int cur = 0;
    for (int i = 0; i < n; ++i) if (*v == kClickOpts[i]) cur = i;
    ImGui::SetNextItemWidth(200 * S);
    ImGui::PushID(title);
    if (comboBegin("##c", kClickNames[cur])) {
        for (int i = 0; i < n; ++i) if (ImGui::Selectable(kClickNames[i], i == cur)) { *v = kClickOpts[i]; saveSettings(); }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    rowEnd();
}

static void generalPage() {
    cardTitle("Внешний вид");
    cardBegin("look");
    row("Тема", "Светлая или тёмная. Холст при этом не меняется.", 220 * S);
    const char* th[2] = {"Светлая", "Тёмная"};
    int t = app.dark ? 1 : 0;
    if (segmented("theme", th, 2, &t, 220 * S)) { app.dark = t == 1; saveSettings(); }
    rowEnd();
    row("Акцентный цвет", "Переключатели, выделение, радиальное меню, знак программы.", 262 * S);
    struct Ac { const char* n; float c[3]; } acs[] = {{"Киноварь", {1.f, .353f, .212f}}, {"Синий", {.18f, .44f, .93f}}, {"Фиолетовый", {.52f, .36f, .93f}},
                                                     {"Розовый", {.93f, .29f, .55f}}, {"Зелёный", {.16f, .66f, .42f}}, {"Янтарный", {.95f, .62f, .1f}}, {"Графит", {.35f, .37f, .42f}}};
    {   // кружки рисуем по точным координатам, чтобы ряд не переносился
        ImVec2 start = ImGui::GetCursorScreenPos();
        float d = 26 * S, gap = 6 * S;
        start.y += (ImGui::GetFrameHeight() - d) / 2;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < 7; ++i) {
            ImVec2 pos(start.x + i * (d + gap), start.y);
            ImGui::SetCursorScreenPos(pos);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("ac", ImVec2(d, d))) { std::memcpy(app.accent, acs[i].c, sizeof app.accent); saveSettings(); }
            tip(acs[i].n);
            ImGui::PopID();
            bool on = std::fabs(app.accent[0] - acs[i].c[0]) + std::fabs(app.accent[1] - acs[i].c[1]) + std::fabs(app.accent[2] - acs[i].c[2]) < .01f;
            ImVec2 cc(pos.x + d / 2, pos.y + d / 2);
            dl->AddCircleFilled(cc, d / 2 - 3 * S, ImGui::ColorConvertFloat4ToU32(ImVec4(acs[i].c[0], acs[i].c[1], acs[i].c[2], 1)), 24);
            if (on) dl->AddCircle(cc, d / 2 - .5f * S, P.ink, 24, 1.8f * S);
        }
        ImGui::SetCursorScreenPos(ImVec2(start.x + 7 * (d + gap), start.y + (d - ImGui::GetFrameHeight()) / 2));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 13 * S);
        if (ImGui::ColorEdit3("##accent", app.accent, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoTooltip)) saveSettings();
        ImGui::PopStyleVar();
    }
    tip("Свой цвет");
    rowEnd();
    static float pending = -1;
    if (pending < 0) pending = app.uiScale;
    row("Масштаб интерфейса", "Размер панелей и текста. Применится, когда отпустите ползунок.", 220 * S);
    valueSlider("scale", &pending, .75f, 1.75f, "%.0f%%", pending * 100, 220 * S);
    if (!ImGui::IsAnyItemActive() && std::fabs(pending - app.uiScale) > .001f) { app.uiScale = std::round(pending * 20) / 20; pending = app.uiScale; saveSettings(); }
    rowEnd();
    cardEnd();

    cardTitle("Работа");
    cardBegin("work");
    row("Стартовое окно", "При запуске предлагать создать холст или открыть файл.", 36 * S);
    switchCtl("start", &app.showStartup);
    rowEnd();
    row("Синхронизация кадров (VSync)", "Без разрывов картинки. Выключите, если линия отстаёт от пера.", 36 * S);
    switchCtl("vsync", &app.vsync);
    rowEnd();
    row("Автосохранение", "Копия на случай сбоя. После вылета программа предложит восстановить рисунок.", 220 * S);
    {
        float m = (float)app.autosaveMin;
        if (valueSlider("autos", &m, 0, 30, app.autosaveMin ? "%.0f мин" : "выкл", m, 220 * S)) { app.autosaveMin = (int)std::lround(m); saveSettings(); }
    }
    rowEnd();
    row("Записывать таймлапс", "Процесс рисования сохраняется в файл. Видео — «Файл → Таймлапс…».", 36 * S);
    if (switchCtl("tl", &app.timelapse)) saveSettings();
    rowEnd();
    row("Размер нового холста", "Предлагается в окне «Новый холст».", 220 * S);
    ImGui::SetNextItemWidth(96 * S); ImGui::InputInt("##dw", &app.newW, 0); ImGui::SameLine(); ImGui::TextDisabled("×"); ImGui::SameLine();
    ImGui::SetNextItemWidth(96 * S); ImGui::InputInt("##dh", &app.newH, 0);
    app.newW = std::clamp(app.newW, 16, app.cv.maxTex); app.newH = std::clamp(app.newH, 16, app.cv.maxTex);
    rowEnd();
    cardEnd();

    cardTitle("Сброс");
    cardBegin("reset");
    row("Кисти по умолчанию", "Вернуть стандартный набор. Ваши кисти будут удалены.", 150 * S);
    if (ImGui::Button("Сбросить кисти", ImVec2(150 * S, 0))) { app.brushes = defaultBrushes(); app.cur = 0; app.prev = 0; saveSettings(); showToast("Кисти сброшены"); }
    rowEnd();
    row("Боковая панель", "Вернуть исходный порядок разделов и развернуть их.", 150 * S);
    if (ImGui::Button("Сбросить панель", ImVec2(150 * S, 0))) {
        app.panelOrder = {"color", "brushes", "brush", "layers", "ref"};
        app.panelCollapsed = {{"ref", true}};
        app.panelW = 300;
        saveSettings();
    }
    rowEnd();
    cardEnd();
}

static void penPage() {
    cardTitle("Перо");
    cardBegin("pen");
    row("Чувствительность", "Меньше 1 — мягче, давить слабее. Больше 1 — жёстче, тонкие линии легче.", 220 * S);
    if (valueSlider("curve", &app.curve, .25f, 3.f, "%.2f", app.curve, 220 * S)) saveSettings();
    rowEnd();
    row("Нажим сейчас", "Проведите пером по планшету. Если полоска не двигается — включите Windows Ink в драйвере.", 220 * S);
    {
        ImVec2 a = ImGui::GetCursorScreenPos();
        float w = 220 * S, h = 8 * S;
        a.y += (ImGui::GetFrameHeight() - h) / 2;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.ln, h / 2);
        float pv = app.penIn ? std::pow(std::clamp(app.penP, 0.f, 1.f), app.curve) : 0.f;
        if (pv > 0) dl->AddRectFilled(a, ImVec2(a.x + std::max(h, w * pv), a.y + h), P.ac, h / 2);
        ImGui::Dummy(ImVec2(w, ImGui::GetFrameHeight()));
    }
    rowEnd();
    cardEnd();

    cardTitle("Жесты удержания (как в Procreate)");
    cardBegin("hold");
    row("Ровные фигуры", "Проведите линию, круг или угол и задержите перо в конце — фигура станет ровной. Прямую потом можно дотянуть.", 36 * S);
    if (switchCtl("qs", &app.quickShape)) saveSettings();
    rowEnd();
    row("Пипетка удержанием", "Нажмите пером и подержите на месте — возьмётся цвет; ведите, чтобы выбрать, отпустите.", 36 * S);
    if (switchCtl("hp", &app.holdPick)) saveSettings();
    rowEnd();
    row("Сколько держать", "Задержка перед срабатыванием.", 220 * S);
    if (valueSlider("hd", &app.holdDelay, .25f, 1.5f, "%.2f с", app.holdDelay, 220 * S)) saveSettings();
    rowEnd();
    cardEnd();

    static const char* trigName[4] = {"Нижняя кнопка пера", "Верхняя кнопка пера", "Правая кнопка мыши", "Средняя кнопка мыши"};
    static const char* trigDesc[4] = {"Работает и без касания. Не срабатывает — назначьте ей «Windows Ink» в драйвере планшета.", "Вторая кнопка на корпусе пера.", "", "Колесо мыши."};
    std::string* holdV[4] = {&app.penBtn1, &app.penBtn2, &app.mouseRight, &app.mouseMiddle};
    for (int i = 0; i < 4; ++i) {
        cardTitle(trigName[i]);
        if (trigDesc[i][0]) hint(trigDesc[i]);
        ImGui::PushID(i);
        cardBegin("btn");
        clickRow("Нажатие", "Быстро нажать и отпустить.", &app.btnClick[i]);
        clickRow("Двойное нажатие", "Два быстрых нажатия подряд.", &app.btnDbl[i]);
        mouseRow("Удержание", "Пока кнопка зажата. Если нажатие и двойное не назначены — срабатывает сразу.", holdV[i]);
        cardEnd();
        ImGui::PopID();
    }
}

static const char* actionGroup(const std::string& id) {
    if (id.rfind("hold", 0) == 0) return "Жесты и удержание";
    if (id == "brush" || id == "eraser" || id == "pick" || id == "hand" || id == "colorWheel" || id == "fill" || id == "select" || id == "lasso" || id == "wand") return "Инструменты";
    if (id == "selAll" || id == "selNone" || id == "selInvert" || id == "copy" || id == "cut" || id == "paste" || id == "transform") return "Выделение";
    if (id == "canvasSize" || id == "imageSize" || id == "crop" || id == "adjust" || id == "flipH" || id == "flipV") return "Изображение";
    if (id == "undo" || id == "redo" || id == "redo2") return "Правка";
    if (id == "smaller" || id == "bigger" || id == "opLess" || id == "opMore" || id == "swap") return "Кисть и цвет";
    if (id[0] == 'l' && id.size() > 2 && std::isupper((unsigned char)id[1])) return "Слои";
    if (id == "new" || id == "open" || id == "save" || id == "saveAs" || id == "export" || id == "import") return "Файл";
    if (id == "zen") return "Вид";
    if (id == "settings" || id == "keys" || id == "radialSetup") return "Окна";
    return "Вид";
}

static void keysPage() {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::TextWrapped("Нажмите на сочетание и введите новое. Esc — отмена, Backspace — убрать. Раскладка не важна. "
                       "Для «зажать и вести» можно назначить одни модификаторы, например Ctrl+Shift. "
                       "Одно сочетание — одно действие: если назначить занятое, у прежнего действия оно снимется.");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 2 * S));
    cardBegin("keyhint");
    ImGui::TextUnformatted("Одна клавиша — три действия");
    hint("Нажмите клавишу один раз — обычное нажатие (E). Дважды подряд — двойное (E ×2). "
         "Зажмите и подержите — удержание (E удерж.). Удобно для кнопок на планшете: в драйвере назначьте им клавиши, "
         "например F13–F19 или буквы, и здесь дайте каждой до трёх действий.");
    cardEnd();
    static char filter[64] = "";
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##flt", "Поиск действия или клавиши…", filter, sizeof filter);
    ImGui::Dummy(ImVec2(0, 4 * S));
    std::string fl = filter;
    const char* groups[] = {"Инструменты", "Жесты и удержание", "Правка", "Выделение", "Кисть и цвет", "Кисти", "Вид", "Слои", "Изображение", "Файл", "Окна"};
    for (const char* g : groups) {
        if (std::string(g) == "Кисти") {   // у каждой кисти своя клавиша
            std::vector<int> bl;
            for (int i = 0; i < (int)app.brushes.size(); ++i)
                if (fl.empty() || app.brushes[i].name.find(fl) != std::string::npos || app.brushes[i].key == fl) bl.push_back(i);
            if (bl.empty()) continue;
            cardTitle(g);
            cardBegin(g);
            for (int i : bl) {
                Brush& b = app.brushes[i];
                row(b.name.c_str(), nullptr, 150 * S);
                std::string id = "brush#" + std::to_string(i);
                bool cap = app.capture == id;
                std::string txt = cap ? "Нажмите…" : comboHuman(b.key);
                if (cap) { ImGui::PushStyleColor(ImGuiCol_Text, V(P.ac)); ImGui::PushStyleColor(ImGuiCol_Button, V(withA(P.ac, .12f))); }
                ImGui::PushID(id.c_str());
                if (ImGui::Button(txt.c_str(), ImVec2(150 * S, 0))) { app.capture = id; app.capturePend.clear(); }
                ImGui::PopID();
                if (cap) ImGui::PopStyleColor(2);
                rowEnd();
            }
            cardEnd();
            continue;
        }
        std::vector<const Action*> list;
        for (auto& a : actions()) {
            if (std::string(actionGroup(a.id)) != g) continue;
            std::string lab = a.label;
            if (a.id[0] == 'p' && std::string(a.id).size() == 2) lab += " — " + itemLabel(a.id);
            if (!fl.empty() && lab.find(fl) == std::string::npos && app.binds[a.id].find(fl) == std::string::npos) continue;
            list.push_back(&a);
        }
        if (list.empty()) continue;
        cardTitle(g);
        cardBegin(g);
        for (auto* a : list) {
            std::string lab = a->label;
            if (a->id[0] == 'p' && std::string(a->id).size() == 2) lab += " — " + itemLabel(a->id);
            row(lab.c_str(), nullptr, 150 * S);
            bool cap = app.capture == a->id;
            std::string txt = cap ? (app.capturePend.empty() ? "Нажмите…" : app.capturePend + "…") : comboHuman(app.binds[a->id]);
            if (cap) { ImGui::PushStyleColor(ImGuiCol_Text, V(P.ac)); ImGui::PushStyleColor(ImGuiCol_Button, V(withA(P.ac, .12f))); }
            ImGui::PushID(a->id);
            if (ImGui::Button(txt.c_str(), ImVec2(150 * S, 0))) { app.capture = a->id; app.capturePend.clear(); }
            ImGui::PopID();
            if (cap) ImGui::PopStyleColor(2);
            for (auto& c : bindConflicts(a->id)) { ImGui::SameLine(); ImGui::TextColored(V(COLRGB(0xE8, 0x40, 0x30)), "занято: %s", c.c_str()); }
            rowEnd();
        }
        cardEnd();
    }
    if (ImGui::Button("Вернуть все клавиши по умолчанию")) {
        for (auto& a : actions()) app.binds[a.id] = a.def;
        g_explicitBinds.clear();
        auto def = defaultBrushes();
        for (auto& b : app.brushes) { b.key.clear(); for (auto& d : def) if (d.name == b.name) b.key = d.key; }
        saveSettings();
    }
}

static void radialPage() {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::TextWrapped("Зажмите правую кнопку мыши или кнопку на пере, наведите на пункт и отпустите. "
                       "Пункты идут по часовой стрелке, первый — сверху. Кнопку для меню можно сменить в разделе «Перо и мышь».");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4 * S));
    auto choices = radialChoices();
    auto& items = app.radialItems;
    int del = -1, up = -1;
    cardTitle("Пункты меню");
    cardBegin("items");
    for (int i = 0; i < (int)items.size(); ++i) {
        ImGui::PushID(i);
        if (i) { ImVec2 a = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddLine(a, ImVec2(a.x + ImGui::GetContentRegionAvail().x, a.y), P.ln, 1); }
        ImGui::Dummy(ImVec2(0, 4 * S));
        ImVec2 p = ImGui::GetCursorScreenPos();
        float fh = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + fh / 2, p.y + fh / 2), fh / 2, P.pn, 24);
        ImGui::GetWindowDrawList()->AddCircle(ImVec2(p.x + fh / 2, p.y + fh / 2), fh / 2, P.edge, 24, 1.f);
        drawIcon(ImGui::GetWindowDrawList(), ImVec2(p.x + fh / 2, p.y + fh / 2), 16 * S, itemIcon(items[i]), P.ink);
        ImGui::Dummy(ImVec2(fh, fh));
        ImGui::SameLine(0, 10 * S);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 2 * (fh + 6 * S));
        if (comboBegin("##it", itemLabel(items[i]).c_str())) {
            for (auto& c : choices) {
                std::string lab = itemLabel(c);
                if (c.rfind("brush:", 0) == 0) lab = "Кисть: " + lab;
                if (ImGui::Selectable(lab.c_str(), c == items[i])) { items[i] = c; saveSettings(); }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0, 6 * S);
        ImVec2 b = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("up", ImVec2(fh, fh)) && i > 0) up = i;
        tip("Выше");
        if (ImGui::IsItemHovered()) ImGui::GetWindowDrawList()->AddRectFilled(b, ImVec2(b.x + fh, b.y + fh), P.hv, 8 * S);
        drawIcon(ImGui::GetWindowDrawList(), ImVec2(b.x + fh / 2, b.y + fh / 2), 16 * S, I_UP, i > 0 ? P.ink : P.ln);
        ImGui::SameLine(0, 6 * S);
        b = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("del", ImVec2(fh, fh))) del = i;
        tip("Убрать пункт");
        if (ImGui::IsItemHovered()) ImGui::GetWindowDrawList()->AddRectFilled(b, ImVec2(b.x + fh, b.y + fh), P.hv, 8 * S);
        drawIcon(ImGui::GetWindowDrawList(), ImVec2(b.x + fh / 2, b.y + fh / 2), 16 * S, I_TRASH, items.size() > 2 ? P.ink : P.ln);
        ImGui::Dummy(ImVec2(0, 2 * S));
        ImGui::PopID();
    }
    cardEnd();
    if (up > 0) { std::swap(items[up], items[up - 1]); saveSettings(); }
    if (del >= 0 && items.size() > 2) { items.erase(items.begin() + del); saveSettings(); }
    ImGui::BeginDisabled(items.size() >= 12);
    if (ImGui::Button("+ Добавить пункт")) { items.push_back("undo"); saveSettings(); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Вернуть по умолчанию")) { items = defaultRadial(); saveSettings(); }
    ImGui::Dummy(ImVec2(0, 8 * S));
    cardTitle("Вид меню действий");
    cardBegin("rlook");
    row("Размер", "Насколько крупно меню на экране.", 220 * S);
    { float v = app.radialScale; if (valueSlider("rsc", &v, .7f, 1.6f, "%.0f%%", v * 100, 220 * S)) { app.radialScale = v; saveSettings(); } }
    rowEnd();
    row("Подпись в центре", "Название пункта под курсором.", 36 * S);
    if (switchCtl("rlab", &app.radialLabels)) saveSettings();
    rowEnd();
    cardEnd();
    ImGui::Dummy(ImVec2(0, 8 * S));
    cardTitle("Цветовой круг");
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::TextWrapped("Открывается клавишей %s (зажать — пока держите) или кнопкой мыши и пера — это задаётся в «Перо и мышь».",
                       comboHuman(app.binds["holdColor"]));
    ImGui::PopStyleColor();
    cardBegin("wlook");
    row("Размер", "Насколько крупно круг на экране.", 220 * S);
    { float v = app.wheelScale; if (valueSlider("wsc", &v, .7f, 1.6f, "%.0f%%", v * 100, 220 * S)) { app.wheelScale = v; saveSettings(); } }
    rowEnd();
    row("Недавние цвета вокруг", "Сколько последних цветов показывать по краю. 0 — не показывать.", 220 * S);
    { float v = (float)app.wheelRecent; if (valueSlider("wrc", &v, 0, 16, "%.0f", v, 220 * S)) { app.wheelRecent = (int)std::lround(v); saveSettings(); } }
    rowEnd();
    cardEnd();
}

static void settingsWindow() {
    if (!app.showSettings) { app.capture.clear(); return; }
    static int page = 0;
    if (app.settingsTab >= 0) { page = app.settingsTab; app.settingsTab = -1; }
    float W = std::min(780 * S, app.winW - 40 * S), H = std::min(580 * S, app.winH - app.titleH - 40 * S);
    ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.titleH + (app.winH - app.titleH) * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    bool open = ImGui::Begin("##settings", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    if (open) windowShadow();
    if (open) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetWindowPos();
        float navW = 200 * S, head = 56 * S;
        // слева — подложка навигации
        dl->AddRectFilled(o, ImVec2(o.x + navW, o.y + H), cardBg(), 16 * S, ImDrawFlags_RoundCornersLeft);
        dl->AddLine(ImVec2(o.x + navW, o.y), ImVec2(o.x + navW, o.y + H), P.ln, 1);
        // заголовок раздела навигации
        ImGui::SetCursorPos(ImVec2(20 * S, 18 * S));
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.35f);
        ImGui::TextUnformatted("Настройки");
        ImGui::PopFont();
        struct Pg { const char* n; Icon ic; } pages[4] = {{"Общие", I_SETTINGS}, {"Перо и мышь", I_BRUSH}, {"Клавиши", I_KEYS}, {"Круговые меню", I_RADIAL}};
        float y = head + 8 * S;
        for (int i = 0; i < 4; ++i) {
            ImGui::SetCursorPos(ImVec2(10 * S, y));
            ImGui::PushID(i);
            ImVec2 a = ImGui::GetCursorScreenPos();
            float iw = navW - 20 * S, ih = 38 * S;
            if (ImGui::InvisibleButton("nav", ImVec2(iw, ih))) { page = i; app.capture.clear(); }
            bool hov = ImGui::IsItemHovered(), sel = page == i;
            if (sel) { dl->AddRectFilled(a, ImVec2(a.x + iw, a.y + ih), P.pn, 10 * S); dl->AddRect(a, ImVec2(a.x + iw, a.y + ih), P.ln, 10 * S); }
            else if (hov) dl->AddRectFilled(a, ImVec2(a.x + iw, a.y + ih), P.hv, 10 * S);
            drawIcon(dl, ImVec2(a.x + 20 * S, a.y + ih / 2), 18 * S, pages[i].ic, sel ? P.ac : P.mut);
            dl->AddText(ImVec2(a.x + 38 * S, a.y + (ih - ImGui::GetFontSize()) / 2), sel ? P.ink : P.mut, pages[i].n);
            ImGui::PopID();
            y += ih + 4 * S;
        }
        // справа — шапка страницы и закрыть
        ImGui::SetCursorPos(ImVec2(navW + 24 * S, 18 * S));
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.35f);
        ImGui::TextUnformatted(pages[page].n);
        ImGui::PopFont();
        {
            float cb = 32 * S;
            ImGui::SetCursorPos(ImVec2(W - cb - 14 * S, 14 * S));
            ImVec2 a = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("close", ImVec2(cb, cb))) app.showSettings = false;
            if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + cb, a.y + cb), P.hv, 8 * S);
            float r = 6 * S; ImVec2 c(a.x + cb / 2, a.y + cb / 2);
            dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), P.ink, 1.6f * S);
            dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), P.ink, 1.6f * S);
            tip("Закрыть (Esc)");
        }
        ImGui::SetCursorPos(ImVec2(navW + 1, head));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * S, 8 * S));
        ImGui::BeginChild("page", ImVec2(W - navW - 2, H - head - 6 * S), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        switch (page) {
        case 0: generalPage(); break;
        case 1: penPage(); break;
        case 2: keysPage(); break;
        case 3: radialPage(); break;
        }
        ImGui::Dummy(ImVec2(0, 12 * S));
        ImGui::EndChild();
        if (app.capture.empty() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)) app.showSettings = false;
    }
    ImGui::End();
    if (!app.showSettings) { app.capture.clear(); saveSettings(); }
}

// ---------------------------------------------------------------- радиальное меню
// Круглые кнопки со значками по кругу; название пункта под курсором — в центре.
static float RS() { return S * app.radialScale; }
static float rBtn() { return 25 * RS(); }
static float rRing() {
    int n = std::max(1, (int)app.radialItems.size());
    return std::max(92.f * RS(), n * (rBtn() * 2 + 14 * RS()) / (2 * PI));
}
static float rIn() { return 30 * RS(); }

// Общая подложка круговых меню: диск с тенью и рамкой — одинаково у меню действий и цветового круга.
static void roundBase(ImDrawList* dl, ImVec2 c, float R) {
    softShadow(ImVec2(c.x - R, c.y - R), ImVec2(c.x + R, c.y + R), R, dl);
    dl->AddCircleFilled(c, R, P.pn, 96);
    dl->AddCircle(c, R, P.edge, 96, 1.2f);
}
// Кнопка-кружок по краю меню: значок или цвет; под курсором — акцентная обводка.
static void roundSlot(ImDrawList* dl, ImVec2 m, float r, bool hot, ImU32 fill, Icon ic) {
    float rr = hot ? r * 1.12f : r;
    dl->AddCircleFilled(ImVec2(m.x, m.y + 2 * S), rr, IM_COL32(0, 0, 0, hot ? 45 : 22), 32);
    dl->AddCircleFilled(m, rr, fill, 32);
    dl->AddCircle(m, rr, hot ? P.ac : P.edge, 32, hot ? 2.5f * S : 1.f);
    if (ic != I_NONE) drawIcon(dl, m, rr * .9f, ic, hot ? P.ac : P.ink);
}

int radialHit(float x, float y) {
    int n = (int)app.radialItems.size();
    if (!app.radial.open || n == 0) return -1;
    float dx = x - app.radial.cx, dy = y - app.radial.cy;
    if (std::hypot(dx, dy) < rIn()) return -1;
    float a = std::atan2(dy, dx) + PI / 2;   // 0 — вверху, по часовой
    if (a < 0) a += 2 * PI;
    float step = 2 * PI / n;
    return (int)std::floor((a + step / 2) / step) % n;
}

static void drawRadial() {
    if (!app.radial.open) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    int n = (int)app.radialItems.size();
    ImVec2 c(app.radial.cx, app.radial.cy);
    float R = rRing(), rb = rBtn(), step = 2 * PI / n;
    roundBase(dl, c, R + rb + 12 * RS());
    int hv = app.radial.hover;
    for (int i = 0; i < n; ++i) {
        float a = -PI / 2 + i * step;
        ImVec2 m(c.x + std::cos(a) * R, c.y + std::sin(a) * R);
        roundSlot(dl, m, rb, i == hv, P.hv, itemIcon(app.radialItems[i]));
    }
    // центр: название пункта и указатель направления
    float cr = 40 * RS();
    dl->AddCircleFilled(c, cr, cardBg(), 48);
    dl->AddCircle(c, cr, P.edge, 48, 1.f);
    if (hv >= 0) {
        float a = -PI / 2 + hv * step;
        dl->PathArcTo(c, cr - 1.5f * S, a - .35f, a + .35f, 12);
        dl->PathStroke(P.ac, 0, 3 * S);
    }
    if (!app.radialLabels) return;
    std::string lab = hv >= 0 ? itemLabel(app.radialItems[hv]) : "Отпустите\nнад пунктом";
    float fs = ImGui::GetFontSize() * (hv >= 0 ? .92f : .8f), wrap = cr * 1.7f;
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, wrap, lab.c_str());
    // выравниваем по центру каждую строку
    float y = c.y - ts.y / 2;
    size_t st = 0;
    while (st <= lab.size()) {
        size_t e = lab.find('\n', st);
        std::string line = lab.substr(st, e == std::string::npos ? std::string::npos : e - st);
        // перенос длинной строки по словам
        std::vector<std::string> parts;
        std::string acc, wordBuf;
        auto flush = [&] { if (!acc.empty()) { parts.push_back(acc); acc.clear(); } };
        for (size_t k = 0; k <= line.size(); ++k) {
            if (k == line.size() || line[k] == ' ') {
                std::string test = acc.empty() ? wordBuf : acc + " " + wordBuf;
                if (!acc.empty() && ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, test.c_str()).x > wrap) { flush(); acc = wordBuf; }
                else acc = test;
                wordBuf.clear();
            } else wordBuf += line[k];
        }
        flush();
        for (auto& pl : parts) {
            ImVec2 ps = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, pl.c_str());
            dl->AddText(ImGui::GetFont(), fs, ImVec2(c.x - ps.x / 2, y), hv >= 0 ? P.ink : P.mut, pl.c_str());
            y += ps.y;
        }
        if (e == std::string::npos) break;
        st = e + 1;
    }
}

// ---------------------------------------------------------------- цветовой круг
static float WS() { return S * app.wheelScale; }
static float wRo() { return 116 * WS(); }
static float wRi() { return 92 * WS(); }
static float wQ() { return 60 * WS(); }
static float wSw() { return 142 * WS(); }

struct WheelSpot { float x, y, r; int kind; int idx; };   // kind: 1 недавний цвет, 2 пипетка, 3 предыдущий, 4 текущий
static std::vector<WheelSpot> wheelSpots() {
    std::vector<WheelSpot> v;
    float cx = app.wheel.cx, cy = app.wheel.cy, R = wSw();
    int n = std::min<int>((int)app.recent.size(), app.wheelRecent);
    for (int i = 0; i < n; ++i) {   // недавние — по дуге сверху и с боков
        float a = (150.f + 240.f * (n == 1 ? .5f : i / (float)(n - 1))) * PI / 180.f;
        v.push_back({cx + std::cos(a) * R, cy + std::sin(a) * R, 11 * WS(), 1, i});
    }
    float ab[3] = {60, 90, 120};
    int kinds[3] = {3, 4, 2};
    for (int i = 0; i < 3; ++i) {
        float a = ab[i] * PI / 180.f;
        v.push_back({cx + std::cos(a) * R, cy + std::sin(a) * R, (kinds[i] == 4 ? 18 : 16) * WS(), kinds[i], 0});
    }
    return v;
}

static void wheelHSV(float& h, float& s, float& v) {
    ImGui::ColorConvertRGBtoHSV(app.color[0], app.color[1], app.color[2], h, s, v);
    if (s < .001f || v < .001f) h = app.wheel.h;
}

static void wheelSet(float h, float s, float v) {
    float c[3];
    ImGui::ColorConvertHSVtoRGB(h, s, v, c[0], c[1], c[2]);
    app.wheel.h = h;
    setColor(c);
}

bool wheelPointer(int ev, float x, float y) {
    ColorWheel& w = app.wheel;
    if (!w.open) return false;
    float dx = x - w.cx, dy = y - w.cy, d = std::hypot(dx, dy);
    float h, s, v; wheelHSV(h, s, v);
    auto hueAt = [&] { float a = std::atan2(dy, dx) + PI / 2; if (a < 0) a += 2 * PI; return a / (2 * PI); };
    auto svAt = [&] { float q = wQ(); wheelSet(h, std::clamp((dx + q) / (2 * q), 0.f, 1.f), std::clamp(1 - (dy + q) / (2 * q), 0.f, 1.f)); };
    if (ev == 0) {
        if (d >= wRi() - 6 * S && d <= wRo() + 6 * S) { w.drag = 1; wheelSet(hueAt(), s < .001f ? 1.f : s, v < .001f ? 1.f : v); return true; }
        if (std::fabs(dx) <= wQ() + 4 * S && std::fabs(dy) <= wQ() + 4 * S) { w.drag = 2; svAt(); return true; }
        for (auto& sp : wheelSpots()) {
            if (std::hypot(x - sp.x, y - sp.y) > sp.r + 3 * S) continue;
            if (sp.kind == 1) { auto c = app.recent[sp.idx]; float cc[3] = {c[0], c[1], c[2]}; setColor(cc); }
            else if (sp.kind == 2) { app.tool = "pick"; w.open = false; showToast("Пипетка: щёлкните по холсту"); }
            else if (sp.kind == 3) runAction("swap");
            return true;
        }
        return d < wSw() + 20 * S;
    }
    if (ev == 1) {
        if (w.drag == 1) wheelSet(hueAt(), s, v);
        else if (w.drag == 2) svAt();
        return w.drag != 0;
    }
    w.drag = 0;   // в «недавние» цвет попадёт, когда им порисуют
    if (!w.sticky && app.hold != "holdColor") w.open = false;
    return true;
}

static void drawWheel() {
    ColorWheel& w = app.wheel;
    if (!w.open) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 c(w.cx, w.cy);
    float ro = wRo(), ri = wRi(), q = wQ(), R = wSw() + 22 * WS();
    roundBase(dl, c, R);
    const int N = 120;
    for (int i = 0; i < N; ++i) {   // кольцо оттенков
        float a0 = -PI / 2 + i * 2 * PI / N, a1 = a0 + 2 * PI / N + .01f;
        float r, g, b; ImGui::ColorConvertHSVtoRGB((i + .5f) / N, 1, 1, r, g, b);
        ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1));
        dl->AddQuadFilled(ImVec2(c.x + std::cos(a0) * ri, c.y + std::sin(a0) * ri), ImVec2(c.x + std::cos(a0) * ro, c.y + std::sin(a0) * ro),
                          ImVec2(c.x + std::cos(a1) * ro, c.y + std::sin(a1) * ro), ImVec2(c.x + std::cos(a1) * ri, c.y + std::sin(a1) * ri), col);
    }
    dl->AddCircle(c, ro, P.edge, 96, 1.f);
    dl->AddCircle(c, ri, P.edge, 96, 1.f);
    float h, s, v; wheelHSV(h, s, v);
    float hr, hg, hb; ImGui::ColorConvertHSVtoRGB(h, 1, 1, hr, hg, hb);
    ImU32 hue = ImGui::ColorConvertFloat4ToU32(ImVec4(hr, hg, hb, 1));
    ImVec2 p0(c.x - q, c.y - q), p1(c.x + q, c.y + q);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32_WHITE, hue, hue, IM_COL32_WHITE);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32_BLACK, IM_COL32_BLACK);
    dl->AddRect(p0, p1, P.edge, 0, 0, 1.f);
    ImVec2 m(c.x - q + s * 2 * q, c.y + q - v * 2 * q);
    dl->AddCircle(m, 6 * S, v > .6f && s < .45f ? IM_COL32_BLACK : IM_COL32_WHITE, 20, 2 * S);
    float ha = -PI / 2 + h * 2 * PI, hm = (ri + ro) / 2;
    ImVec2 hp(c.x + std::cos(ha) * hm, c.y + std::sin(ha) * hm);
    dl->AddCircle(hp, (ro - ri) / 2 + 1 * S, IM_COL32_WHITE, 20, 2.5f * S);
    dl->AddCircle(hp, (ro - ri) / 2 + 2.5f * S, IM_COL32(0, 0, 0, 120), 20, 1.f);
    for (auto& sp : wheelSpots()) {
        ImVec2 sc(sp.x, sp.y);
        bool hot = w.drag == 0 && std::hypot(app.hx - sp.x, app.hy - sp.y) <= sp.r + 3 * S;
        if (sp.kind == 1) {
            auto& r = app.recent[sp.idx];
            roundSlot(dl, sc, sp.r, hot, ImGui::ColorConvertFloat4ToU32(ImVec4(r[0], r[1], r[2], 1)), I_NONE);
        } else if (sp.kind == 4) {
            roundSlot(dl, sc, sp.r, false, ImGui::ColorConvertFloat4ToU32(ImVec4(app.color[0], app.color[1], app.color[2], 1)), I_NONE);
        } else roundSlot(dl, sc, sp.r, hot, P.hv, sp.kind == 2 ? I_PICK : I_SWAP);
    }
}

// ---------------------------------------------------------------- вставленная картинка: рамка, углы, кнопки
static void placeCorners(ImVec2 c[4]) {
    Place& p = app.place;
    float hw = p.w * p.sc / 2, hh = p.h * p.sc / 2, cr = std::cos(p.rot), sr = std::sin(p.rot);
    float lx[4] = {-hw, hw, hw, -hw}, ly[4] = {-hh, -hh, hh, hh};
    for (int i = 0; i < 4; ++i) toScreen(p.cx + lx[i] * cr - ly[i] * sr, p.cy + lx[i] * sr + ly[i] * cr, c[i].x, c[i].y);
}

static ImVec2 rotHandle(const ImVec2 c[4]) {   // кружок поворота над верхней стороной
    ImVec2 m((c[0].x + c[1].x) / 2, (c[0].y + c[1].y) / 2), q((c[2].x + c[3].x) / 2, (c[2].y + c[3].y) / 2);
    float dx = m.x - q.x, dy = m.y - q.y, l = std::max(1.f, std::hypot(dx, dy));
    return ImVec2(m.x + dx / l * 30 * S, m.y + dy / l * 30 * S);
}

int placeHit(float x, float y) {
    if (!app.place.active) return 0;
    ImVec2 c[4]; placeCorners(c);
    ImVec2 rh = rotHandle(c);
    if (std::hypot(x - rh.x, y - rh.y) < 12 * S) return 6;
    for (int i = 0; i < 4; ++i) if (std::hypot(x - c[i].x, y - c[i].y) < 11 * S) return 2 + i;
    // внутри четырёхугольника (вид может быть повёрнут)
    bool in = true;
    for (int i = 0; i < 4; ++i) {
        ImVec2 a = c[i], b = c[(i + 1) % 4];
        float cr = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
        if (i == 0) in = cr >= 0; else if ((cr >= 0) != in) return 0;
    }
    return 1;
}

static void dashLine(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c1, ImU32 c2, float w, float step) {
    float len = std::hypot(b.x - a.x, b.y - a.y);
    if (len < .5f) return;
    dl->AddLine(a, b, c1, w);
    for (float t = 0; t < len; t += step * 2) {
        float t2 = std::min(len, t + step);
        dl->AddLine(ImVec2(a.x + (b.x - a.x) * t / len, a.y + (b.y - a.y) * t / len), ImVec2(a.x + (b.x - a.x) * t2 / len, a.y + (b.y - a.y) * t2 / len), c2, w);
    }
}

// Помощники на холсте: сетка, перспектива, ось симметрии, граница выделения.
static ImVec2 scr(float x, float y) { ImVec2 r; toScreen(x, y, r.x, r.y); return r; }

int vpHit(float x, float y) {
    for (int i = 0; i < app.persp; ++i) { ImVec2 v = scr(app.vp[i][0], app.vp[i][1]); if (std::hypot(x - v.x, y - v.y) < 13 * S) return i; }
    return -1;
}

static bool symHandle(int axis, ImVec2& h) {
    Canvas& cv = app.cv;
    if (axis == 0 && cv.symX) { ImVec2 a = scr(cv.symCx, 0), b = scr(cv.symCx, (float)cv.h); float dx = a.x - b.x, dy = a.y - b.y, l = std::max(1.f, std::hypot(dx, dy)); h = ImVec2(a.x + dx / l * 18 * S, a.y + dy / l * 18 * S); return true; }
    if (axis == 1 && cv.symY) { ImVec2 a = scr(0, cv.symCy), b = scr((float)cv.w, cv.symCy); float dx = a.x - b.x, dy = a.y - b.y, l = std::max(1.f, std::hypot(dx, dy)); h = ImVec2(a.x + dx / l * 18 * S, a.y + dy / l * 18 * S); return true; }
    return false;
}

bool symHit(float x, float y) {
    ImVec2 h;
    for (int i = 0; i < 2; ++i) if (symHandle(i, h) && std::hypot(x - h.x, y - h.y) < 12 * S) return true;
    return false;
}

static void drawGuides() {
    Canvas& cv = app.cv;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    float W = (float)cv.w, H = (float)cv.h;
    if (app.grid) {
        float g = app.gridSize;
        while (g * app.v.z < 6) g *= 2;
        ImU32 c1 = IM_COL32(70, 100, 150, 45), c2 = IM_COL32(70, 100, 150, 95);   // видно и на белом, и на тёмном рисунке
        int n = 0;
        for (float x = 0; x <= W && n < 2000; x += g, ++n) dl->AddLine(scr(x, 0), scr(x, H), (n % 4 == 0) ? c2 : c1, 1.f);
        n = 0;
        for (float y = 0; y <= H && n < 2000; y += g, ++n) dl->AddLine(scr(0, y), scr(W, y), (n % 4 == 0) ? c2 : c1, 1.f);
    }
    if (app.persp) {
        ImU32 cols[2] = {IM_COL32(46, 112, 237, 90), IM_COL32(232, 72, 60, 90)};
        ImVec2 q[4] = {scr(0, 0), scr(W, 0), scr(W, H), scr(0, H)};
        float x0 = std::min({q[0].x, q[1].x, q[2].x, q[3].x}), x1 = std::max({q[0].x, q[1].x, q[2].x, q[3].x});
        float y0 = std::min({q[0].y, q[1].y, q[2].y, q[3].y}), y1 = std::max({q[0].y, q[1].y, q[2].y, q[3].y});
        dl->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y1), true);
        for (int i = 0; i < app.persp; ++i) {
            ImVec2 v = scr(app.vp[i][0], app.vp[i][1]);
            for (int k = 0; k < 48; ++k) {
                float a = k * 3.14159265f / 24;
                dl->AddLine(v, ImVec2(v.x + std::cos(a) * 6000, v.y + std::sin(a) * 6000), cols[i], 1.f);
            }
        }
        ImVec2 v0 = scr(app.vp[0][0], app.vp[0][1]);   // линия горизонта
        if (app.persp == 2) {
            ImVec2 v1 = scr(app.vp[1][0], app.vp[1][1]);
            float dx = v1.x - v0.x, dy = v1.y - v0.y, l = std::max(1.f, std::hypot(dx, dy));
            dl->AddLine(ImVec2(v0.x - dx / l * 9000, v0.y - dy / l * 9000), ImVec2(v1.x + dx / l * 9000, v1.y + dy / l * 9000), IM_COL32(30, 160, 90, 170), 1.5f);
        } else { ImVec2 h1 = scr(-W * 3, app.vp[0][1]), h2 = scr(W * 4, app.vp[0][1]); dl->AddLine(h1, h2, IM_COL32(30, 160, 90, 170), 1.5f); }
        dl->PopClipRect();
        for (int i = 0; i < app.persp; ++i) {
            ImVec2 v = scr(app.vp[i][0], app.vp[i][1]);
            bool hot = app.vpDrag == i || (app.mode == M_NONE && vpHit(app.hx, app.hy) == i);
            dl->AddCircleFilled(v, (hot ? 9.f : 7.f) * S, IM_COL32_WHITE, 20);
            dl->AddCircle(v, (hot ? 9.f : 7.f) * S, (cols[i] & 0x00FFFFFF) | 0xFF000000, 20, 2 * S);
            dl->AddCircleFilled(v, 2 * S, (cols[i] & 0x00FFFFFF) | 0xFF000000);
        }
    }
    for (int ax = 0; ax < 2; ++ax) {
        ImVec2 h;
        if (!symHandle(ax, h)) continue;
        ImVec2 a = ax == 0 ? scr(cv.symCx, 0) : scr(0, cv.symCy), b = ax == 0 ? scr(cv.symCx, H) : scr(W, cv.symCy);
        dashLine(dl, a, b, withA(P.ac, .35f), P.ac, 1.5f * S, 6 * S);
        dl->AddLine(h, a, P.ac, 1.5f * S);
        dl->AddCircleFilled(h, 7 * S, IM_COL32_WHITE, 18);
        dl->AddCircle(h, 7 * S, P.ac, 18, 2 * S);
    }
    if (!cv.selEdges.empty() && !(app.place.active && app.place.kind == 1)) {   // граница выделения: светлая линия с тёмным пунктиром
        const auto& e = cv.selEdges;
        bool many = e.size() > 4 * 6000;
        for (size_t i = 0; i + 3 < e.size(); i += 4) {
            ImVec2 a = scr(e[i], e[i + 1]), b = scr(e[i + 2], e[i + 3]);
            if (many) { dl->AddLine(a, b, IM_COL32(20, 20, 24, 220), 1.f); continue; }
            dashLine(dl, a, b, IM_COL32(255, 255, 255, 235), IM_COL32(20, 20, 24, 235), 1.f, 4.f);
        }
    }
    if (app.mode == M_GRAD) {   // линия градиента
        ImVec2 ga = scr(app.gradA[0], app.gradA[1]), gb = scr(app.gradB[0], app.gradB[1]);
        dl->AddLine(ga, gb, IM_COL32(255, 255, 255, 230), 3 * S);
        dl->AddLine(ga, gb, P.ac, 1.5f * S);
        for (ImVec2 q : {ga, gb}) { dl->AddCircleFilled(q, 6 * S, IM_COL32_WHITE, 16); dl->AddCircle(q, 6 * S, P.ac, 16, 2 * S); }
    }
    if (app.mode == M_SEL && app.selPts.size() >= 4) {
        const auto& v = app.selPts;
        std::vector<ImVec2> pts;
        if (app.selMode == 2) for (size_t i = 0; i + 1 < v.size(); i += 2) pts.push_back(scr(v[i], v[i + 1]));
        else if (app.selMode == 1) {
            float cx = (v[0] + v[2]) / 2, cy = (v[1] + v[3]) / 2, rx = std::fabs(v[2] - v[0]) / 2, ry = std::fabs(v[3] - v[1]) / 2;
            for (int i = 0; i < 64; ++i) { float t = i * 6.2831853f / 64; pts.push_back(scr(cx + std::cos(t) * rx, cy + std::sin(t) * ry)); }
        } else pts = {scr(v[0], v[1]), scr(v[2], v[1]), scr(v[2], v[3]), scr(v[0], v[3])};
        for (size_t i = 0; i < pts.size(); ++i) {
            ImVec2 a = pts[i], b = pts[(i + 1) % pts.size()];
            dashLine(dl, a, b, IM_COL32(255, 255, 255, 240), withA(P.ac, 1), 1.5f, 5.f);
        }
    }
}

static void drawPlace() {
    Place& p = app.place;
    if (!p.active) return;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();   // под панелями, но над холстом
    ImVec2 c[4]; placeCorners(c);
    ImVec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    if (p.flip) { std::swap(uv[0], uv[1]); std::swap(uv[2], uv[3]); }
    bg->AddImageQuad((ImTextureID)(intptr_t)p.tex, c[0], c[1], c[2], c[3], uv[0], uv[1], uv[2], uv[3]);
    for (int i = 0; i < 4; ++i) {   // пунктирная рамка
        ImVec2 a = c[i], b = c[(i + 1) % 4];
        float len = std::hypot(b.x - a.x, b.y - a.y), step = 6 * S;
        for (float t = 0; t < len; t += step * 2) {
            float t2 = std::min(len, t + step);
            ImVec2 q0(a.x + (b.x - a.x) * t / len, a.y + (b.y - a.y) * t / len), q1(a.x + (b.x - a.x) * t2 / len, a.y + (b.y - a.y) * t2 / len);
            bg->AddLine(q0, q1, IM_COL32_WHITE, 2.5f * S);
            bg->AddLine(q0, q1, P.ac, 1.5f * S);
        }
    }
    int hot = app.mode == M_PLACE ? p.drag : placeHit(app.hx, app.hy);
    {
        ImVec2 rh = rotHandle(c), m((c[0].x + c[1].x) / 2, (c[0].y + c[1].y) / 2);
        bg->AddLine(m, rh, P.ac, 1.5f * S);
        float r = (hot == 6 ? 7.5f : 6.f) * S;
        bg->AddCircleFilled(rh, r + 1.5f * S, P.ac, 18);
        bg->AddCircleFilled(rh, r, IM_COL32_WHITE, 18);
    }
    for (int i = 0; i < 4; ++i) {
        float r = (hot == 2 + i ? 7.f : 5.5f) * S;
        bg->AddCircleFilled(c[i], r + 1.5f * S, P.ac, 16);
        bg->AddCircleFilled(c[i], r, IM_COL32_WHITE, 16);
    }
    if (hot == 6) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    else if (hot >= 2) ImGui::SetMouseCursor((hot == 2 || hot == 4) ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
    else if (hot == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);

    // панель действий внизу
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH - 56 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8 * S, 8 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
    ImGui::Begin("##placebar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    windowShadow();
    char info[80]; std::snprintf(info, sizeof info, "%d × %d  ·  %d%%  ·  %d°", (int)std::lround(p.w * p.sc), (int)std::lround(p.h * p.sc), (int)std::lround(p.sc * 100),
                                 (int)std::lround(std::remainder(p.rot, 6.2831853f) * 57.29578f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("  %s  ", info);
    ImGui::SameLine();
    float bh = 34 * S;
    if (iconTextButton("pfit", I_FIT, "Вписать", ImVec2(110 * S, bh))) placeFitCanvas();
    tip("Растянуть по размеру холста");
    ImGui::SameLine();
    if (iconTextButton("p100", I_ZOOM, "100%", ImVec2(90 * S, bh))) p.sc = 1;
    tip("Исходный размер картинки");
    ImGui::SameLine();
    if (iconTextButton("pflip", I_FLIP, "Отразить", ImVec2(120 * S, bh))) p.flip = !p.flip;
    ImGui::SameLine();
    if (iconTextButton("pcancel", I_NONE, "Отмена", ImVec2(90 * S, bh))) placeCancel();
    tip("Esc");
    ImGui::SameLine();
    if (iconTextButton("pok", I_NONE, "Применить", ImVec2(120 * S, bh), true)) placeCommit();
    tip("Enter или щелчок мимо картинки");
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------- подсказки поверх всего
static void overlays() {
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    double t = SDL_GetTicks() / 1000.0;
    auto pill = [&](ImVec2 c, const std::string& s, float alpha) {
        ImVec2 ts = ImGui::CalcTextSize(s.c_str());
        float e = 1 - alpha;
        c.y -= e * e * 10 * S;   // лёгкий «въезд» сверху
        ImVec2 a(c.x - ts.x / 2 - 16 * S, c.y - ts.y / 2 - 8 * S), b(c.x + ts.x / 2 + 16 * S, c.y + ts.y / 2 + 8 * S);
        float rr = (b.y - a.y) / 2;
        if (alpha > .3f) softShadow(a, b, rr, fg);
        fg->AddRectFilled(a, b, IM_COL32(28, 28, 31, (int)(alpha * 232)), rr);
        fg->AddRect(a, b, IM_COL32(255, 255, 255, (int)(alpha * 28)), rr, 0, 1.f);
        fg->AddText(ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), IM_COL32(255, 255, 255, (int)(alpha * 255)), s.c_str());
    };
    drawPlace();
    drawRadial();
    drawWheel();
    if (t < app.toastUntil) pill(ImVec2(app.winW * .5f, app.titleH + 30 * S), app.toast, (float)std::min(1.0, (app.toastUntil - t) * 4));
    if (t < app.hudUntil || app.adj.on) pill(ImVec2(app.hudX, app.hudY - 30 * S), app.adj.on ? adjText(app.adj.t) : app.hud, app.adj.on ? 1.f : (float)std::min(1.0, (app.hudUntil - t) * 4));

    if (app.place.active) return;   // при размещении картинки — обычный курсор
    if (app.radial.open || (app.wheel.open && (app.mode == M_WHEEL || std::hypot(app.hx - app.wheel.cx, app.hy - app.wheel.cy) < wSw() + 22 * S))) return;
    std::string tool = curTool();
    bool ui = ImGui::GetIO().WantCaptureMouse && app.mode == M_NONE && !app.adj.on;
    if (!app.hover || ui || app.hy < app.titleH) return;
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
    } else if (tool == "fill") {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        fg->AddLine(ImVec2(x - 6, y), ImVec2(x + 6, y), IM_COL32(255, 255, 255, 220), 3);
        fg->AddLine(ImVec2(x, y - 6), ImVec2(x, y + 6), IM_COL32(255, 255, 255, 220), 3);
        fg->AddLine(ImVec2(x - 5, y), ImVec2(x + 5, y), IM_COL32(0, 0, 0, 200), 1);
        fg->AddLine(ImVec2(x, y - 5), ImVec2(x, y + 5), IM_COL32(0, 0, 0, 200), 1);
        ImVec2 ic(x + 16 * S, y + 14 * S);
        fg->AddCircleFilled(ic, 12 * S, withA(P.pn, .92f), 20);
        fg->AddCircle(ic, 12 * S, P.edge, 20, 1.f);
        drawIcon(fg, ic, 15 * S, I_BUCKET, P.ink);
    } else if (tool == "liquify") {   // круг размера и значок режима
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        float r = app.liqSize * .5f * app.v.z;
        int seg = std::clamp((int)(r * .6f), 24, 128);
        fg->AddCircle(ImVec2(x, y), r + 1, IM_COL32(255, 255, 255, 210), seg, 1.f);
        fg->AddCircle(ImVec2(x, y), r, IM_COL32(0, 0, 0, 170), seg, 1.f);
        fg->AddCircle(ImVec2(x, y), r * .5f, IM_COL32(0, 0, 0, 60), seg, 1.f);
        fg->AddCircleFilled(ImVec2(x, y), 1.5f, IM_COL32(0, 0, 0, 180));
        static const Icon mi[4] = {I_LQPUSH, I_LQBLOAT, I_LQPINCH, I_LQTWIRL};
        ImVec2 ic(x + std::max(r, 10.f) * .7071f + 12 * S, y + std::max(r, 10.f) * .7071f + 12 * S);
        fg->AddCircleFilled(ic, 12 * S, withA(P.pn, .92f), 20);
        fg->AddCircle(ic, 12 * S, P.edge, 20, 1.f);
        drawIcon(fg, ic, 15 * S, mi[std::clamp(app.liqMode, 0, 3)], P.ink);
    } else if (tool == "hand") ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    else if (tool == "zoom") ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    else if (tool == "rot") ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
}

// ---------------------------------------------------------------- окна изображения
static void anchorPicker(int* ax, int* ay) {
    float c = 26 * S, g = 4 * S;
    ImVec2 o = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) {
        ImVec2 a(o.x + i * (c + g), o.y + j * (c + g));
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(j * 3 + i);
        if (ImGui::InvisibleButton("an", ImVec2(c, c))) { *ax = i; *ay = j; }
        ImGui::PopID();
        bool on = *ax == i && *ay == j;
        dl->AddRectFilled(a, ImVec2(a.x + c, a.y + c), on ? P.ac : (ImGui::IsItemHovered() ? P.hv : P.ln), 5 * S);
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + 3 * (c + g)));
}

static void canvasSizeWindow() {
    if (!app.showCanvasSize) return;
    static int nw = 0, nh = 0, ax = 1, ay = 1;
    static bool init = false;
    if (!init) { nw = app.cv.w; nh = app.cv.h; init = true; }
    if (beginDialog("Размер холста", &app.showCanvasSize, 380)) {
        ImGui::TextDisabled("Рисунок не масштабируется: холст расширяется или обрезается.");
        ImGui::SetNextItemWidth(120 * S); ImGui::InputInt("Ширина##cw", &nw, 0);
        ImGui::SetNextItemWidth(120 * S); ImGui::InputInt("Высота##ch", &nh, 0);
        nw = std::clamp(nw, 16, app.cv.maxTex); nh = std::clamp(nh, 16, app.cv.maxTex);
        ImGui::TextDisabled("Где останется рисунок");
        anchorPicker(&ax, &ay);
        ImGui::Dummy(ImVec2(0, 4 * S));
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(160 * S, 36 * S), true)) {
            if (app.place.active) placeCommit();
            int ox = ax == 0 ? 0 : ax == 1 ? (nw - app.cv.w) / 2 : nw - app.cv.w;
            int oy = ay == 0 ? 0 : ay == 1 ? (nh - app.cv.h) / 2 : nh - app.cv.h;
            app.cv.resizeCanvas(nw, nh, ox, oy);
            fitView();
            app.showCanvasSize = false;
        }
        ImGui::SameLine();
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(110 * S, 36 * S))) app.showCanvasSize = false;
    }
    ImGui::End();
    if (!app.showCanvasSize) init = false;
}

static void imageSizeWindow() {
    if (!app.showImageSize) return;
    static int nw = 0, nh = 0;
    static bool keep = true, init = false;
    if (!init) { nw = app.cv.w; nh = app.cv.h; init = true; }
    if (beginDialog("Размер изображения", &app.showImageSize, 380)) {
        ImGui::TextDisabled("Весь рисунок со слоями растягивается или сжимается.");
        int ow = nw, oh = nh;
        ImGui::SetNextItemWidth(120 * S); ImGui::InputInt("Ширина##iw", &nw, 0);
        ImGui::SetNextItemWidth(120 * S); ImGui::InputInt("Высота##ih", &nh, 0);
        if (keep && nw != ow) nh = std::max(1, (int)std::lround(nw * (double)app.cv.h / app.cv.w));
        else if (keep && nh != oh) nw = std::max(1, (int)std::lround(nh * (double)app.cv.w / app.cv.h));
        nw = std::clamp(nw, 16, app.cv.maxTex); nh = std::clamp(nh, 16, app.cv.maxTex);
        ImGui::Dummy(ImVec2(300 * S, 0));
        toggle("Сохранять пропорции", &keep);
        for (int pc : {25, 50, 200}) {
            char b[16]; std::snprintf(b, sizeof b, "%d%%", pc);
            if (ImGui::Button(b, ImVec2(70 * S, 0))) { nw = std::clamp(app.cv.w * pc / 100, 16, app.cv.maxTex); nh = std::clamp(app.cv.h * pc / 100, 16, app.cv.maxTex); }
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Dummy(ImVec2(0, 4 * S));
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(160 * S, 36 * S), true)) {
            if (app.place.active) placeCommit();
            app.cv.scaleImage(nw, nh);
            fitView();
            app.showImageSize = false;
        }
        ImGui::SameLine();
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(110 * S, 36 * S))) app.showImageSize = false;
    }
    ImGui::End();
    if (!app.showImageSize) init = false;
}

static void adjustWindow() {
    Canvas& cv = app.cv;
    if (!app.showAdjust) { if (cv.adjPreview) { cv.adjPreview = false; cv.adj = AdjP{}; cv.markAll(); } return; }
    bool open = true;
    if (beginDialog("Коррекция цвета", &open, 400)) {
        AdjP& a = cv.adj;
        AdjP before = a;
        ImGui::TextDisabled(cv.hasSel() ? "Меняется только выделенное на текущем слое." : "Меняется весь текущий слой.");
        subTitle("Цвет");
        float hue = a.hue * 360;
        if (slider("Оттенок", &hue, -180, 180, "%.0f°", hue, "Сдвиг всех цветов по цветовому кругу")) a.hue = hue / 360;
        slider("Насыщенность", &a.sat, -1, 1, "%+.0f%%", a.sat * 100, "−100% — чёрно-белое");
        slider("Светлота", &a.light, -1, 1, "%+.0f%%", a.light * 100, "Темнее или светлее");
        slider("Контраст", &a.contrast, -1, .95f, "%+.0f%%", a.contrast * 100, "Разница между светлым и тёмным");
        subTitle("Уровни");
        slider("Чёрная точка", &a.black, 0, .95f, "%.0f", a.black * 255, "Всё темнее этого — станет чёрным");
        slider("Белая точка", &a.white, .05f, 1, "%.0f", a.white * 255, "Всё светлее этого — станет белым");
        if (a.white < a.black + .05f) a.white = a.black + .05f;
        slider("Гамма", &a.gamma, .2f, 3, "%.2f", a.gamma, "Больше 1 — светлее полутона, меньше — темнее", true);
        toggle("Инвертировать", &a.invert, "Негатив");
        if (std::memcmp(&before, &a, sizeof a) != 0) cv.markAll();
        ImGui::Dummy(ImVec2(0, 4 * S));
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(150 * S, 36 * S), true)) { cv.applyAdjust(); app.showAdjust = false; }
        ImGui::SameLine();
        if (iconTextButton("reset", I_NONE, "Сбросить", ImVec2(110 * S, 36 * S))) { a = AdjP{}; cv.markAll(); }
        ImGui::SameLine();
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(100 * S, 36 * S))) open = false;
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Enter)) { cv.applyAdjust(); app.showAdjust = false; }
    }
    ImGui::End();
    if (!open) app.showAdjust = false;
}

// Референс: картинка-образец в своём окне. Колесо — масштаб, правая кнопка — двигать, щелчок — взять цвет.
// Референс — раздел панели (как «Подвид» в Clip Studio): картинка-образец всегда под рукой.
// Щелчок — взять цвет, колесо — масштаб, правая кнопка — двигать. Картинка запоминается до следующего запуска.
static ImVec2 g_refA, g_refB;
static int g_refFrame = -1;
bool refHit(float x, float y) { return g_refFrame >= ImGui::GetFrameCount() - 1 && x >= g_refA.x && y >= g_refA.y && x < g_refB.x && y < g_refB.y; }

static void refSectionBody();
static void refSection() { grpBegin("ref"); refSectionBody(); grpEnd(); }
static void refSectionBody() {
    static float z = 0, ox = 0, oy = 0;
    static int lastW = 0, lastH = 0;
    float fw = ImGui::GetContentRegionAvail().x;
    {   // строка значков
        struct B { const char* id; Icon ic; const char* tip; } bs[] = {
            {"open", I_FOLDER, "Открыть картинку…"}, {"paste", I_PASTE, "Вставить из буфера обмена"},
            {"fit", I_FIT, "Вписать целиком"}, {"clear", I_TRASH, "Убрать референс"}};
        float bw = (fw - 3 * 4 * S) / 4, bh = 30 * S;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 4 * S));
        for (int i = 0; i < 4; ++i) {
            if (i) ImGui::SameLine();
            ImVec2 p = ImGui::GetCursorScreenPos();
            bool pr = ImGui::InvisibleButton(bs[i].id, ImVec2(bw, bh));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float hv = anim(ImGui::GetItemID(), ImGui::IsItemActive() ? 1.f : ImGui::IsItemHovered() ? .6f : 0.f, 26);
            dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + bh), lerpCol(P.fill, P.hv, hv), 7 * S);
            drawIcon(dl, ImVec2(p.x + bw / 2, p.y + bh / 2), 16 * S, bs[i].ic, P.ink);
            tip(bs[i].tip);
            if (pr) {
                if (i == 0) openFileDialog(7);
                if (i == 1) refFromClipboard();
                if (i == 2) z = 0;
                if (i == 3 && app.refTex) { glDeleteTextures(1, &app.refTex); app.refTex = 0; app.refW = app.refH = 0; app.refPx.clear(); app.refPath.clear(); saveSettings(); }
            }
        }
        ImGui::PopStyleVar();
    }
    float ah = app.refTex ? std::clamp(fw * app.refH / std::max(1, app.refW), 120 * S, 420 * S) : 120 * S;
    ImVec2 a = ImGui::GetCursorScreenPos(), av(fw, ah);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + av.x, a.y + av.y), P.fill, 8 * S);
    ImGui::InvisibleButton("area", av, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    g_refA = a; g_refB = ImVec2(a.x + av.x, a.y + av.y); g_refFrame = ImGui::GetFrameCount();
    if (!app.refTex) {
        const char* e = "Перетащите картинку сюда\nили наведите и нажмите Ctrl+V";
        ImVec2 ts = ImGui::CalcTextSize(e);
        drawIcon(dl, ImVec2(a.x + av.x / 2, a.y + (av.y - ts.y) / 2 - 6 * S), 22 * S, I_IMAGE, P.mut);
        dl->AddText(ImVec2(a.x + (av.x - ts.x) / 2, a.y + (av.y - ts.y) / 2 + 12 * S), P.mut, e);
        return;
    }
    float fit = std::min(av.x / app.refW, av.y / app.refH);
    if (app.refW != lastW || app.refH != lastH) { z = 0; lastW = app.refW; lastH = app.refH; }
    if (z <= 0) { z = fit; ox = (av.x - app.refW * z) / 2; oy = (av.y - app.refH * z) / 2; }
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemHovered() && io.MouseWheel != 0) {
        float nz = std::clamp(z * std::pow(1.15f, io.MouseWheel), fit * .5f, 32.f);
        float mx = io.MousePos.x - a.x, my = io.MousePos.y - a.y;
        ox = mx - (mx - ox) * nz / z; oy = my - (my - oy) * nz / z; z = nz;
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(1) || ImGui::IsMouseDragging(2))) { ox += io.MouseDelta.x; oy += io.MouseDelta.y; }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(0)) {   // пипетка
        int px = (int)((io.MousePos.x - a.x - ox) / z), py = (int)((io.MousePos.y - a.y - oy) / z);
        if (px >= 0 && py >= 0 && px < app.refW && py < app.refH) {
            const uint8_t* q = &app.refPx[(size_t(py) * app.refW + px) * 4];
            float c[3] = {q[0] / 255.f, q[1] / 255.f, q[2] / 255.f};
            setColor(c);
        }
    }
    if (ImGui::IsItemDeactivated()) addRecent();
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    dl->PushClipRect(a, ImVec2(a.x + av.x, a.y + av.y), true);
    ImVec2 i0(a.x + ox, a.y + oy), i1(a.x + ox + app.refW * z, a.y + oy + app.refH * z);
    dl->AddRectFilled(i0, i1, IM_COL32_WHITE);   // прозрачное — на белом, как на холсте
    dl->AddImage((ImTextureID)(intptr_t)app.refTex, i0, i1);
    dl->PopClipRect();
    hint("Щелчок — взять цвет, колесо — масштаб, правая кнопка — двигать.");
}

static void blurWindow() {
    Canvas& cv = app.cv;
    if (!app.showBlur) { if (cv.filtering() && app.mode != M_GRAD && app.mode != M_LIQ) cv.filterCancel(); return; }
    static float radius = 8, shown = -1;
    static double lastT = 0;
    bool open = true;
    if (beginDialog("Размытие слоя", &open, 380)) {
        ImGui::TextDisabled(cv.hasSel() ? "Размывается только выделенное." : "Размывается весь текущий слой.");
        slider("Радиус", &radius, 0, 120, "%.0f px", radius, "Насколько сильно размыть", true);
        double t = ImGui::GetTime();
        if (radius != shown && (t - lastT > .12 || !ImGui::IsMouseDown(0))) { cv.blurPreview(radius); shown = radius; lastT = t; }
        ImGui::Dummy(ImVec2(0, 4 * S));
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(150 * S, 36 * S), true) || (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
            if (shown != radius) cv.blurPreview(radius);
            cv.filterApply(); app.showBlur = false; shown = -1;
        }
        ImGui::SameLine();
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(110 * S, 36 * S))) open = false;
    }
    ImGui::End();
    if (!open) { app.showBlur = false; cv.filterCancel(); shown = -1; }
}

// Библиотека готовых кистей: выбрать и добавить к своим.
static void libraryWindow() {
    if (!g_showLibrary) return;
    static std::vector<LibBrush> lib;
    if (lib.empty()) lib = libraryBrushes();
    if (beginDialog("Библиотека кистей", &g_showLibrary, 560)) {
        ImGui::TextDisabled("Добавленная кисть появится в разделе «Кисти». Её можно настроить и назначить клавишу.");
        ImGui::BeginChild("lib", ImVec2(0, std::min(560 * S, app.winH * .6f)), 0);
        std::string last;
        for (size_t i = 0; i < lib.size(); ++i) {
            LibBrush& e = lib[i];
            if (last != e.group) { subTitle(e.group.c_str()); last = e.group; }
            bool have = std::any_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& b) { return b.name == e.b.name; });
            ImGui::PushID((int)i);
            ImVec2 a = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x, h = 50 * S;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), cardBg(), 10 * S);
            dl->AddRect(a, ImVec2(a.x + w, a.y + h), P.ln, 10 * S);
            drawIcon(dl, ImVec2(a.x + 22 * S, a.y + h / 2), 18 * S, brushKindIcon(e.b), P.ink);
            dl->AddText(ImVec2(a.x + 44 * S, a.y + 8 * S), P.ink, e.b.name.c_str());
            dl->PushClipRect(ImVec2(a.x + 44 * S, a.y), ImVec2(a.x + w - 130 * S, a.y + h), true);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * .9f, ImVec2(a.x + 44 * S, a.y + 27 * S), P.mut, e.desc);
            dl->PopClipRect();
            ImGui::SetCursorScreenPos(ImVec2(a.x + w - 118 * S, a.y + (h - 32 * S) / 2));
            if (have) {
                ImGui::BeginDisabled();
                ImGui::Button("Уже есть", ImVec2(108 * S, 32 * S));
                ImGui::EndDisabled();
            } else if (iconTextButton("add", I_PLUS, "Добавить", ImVec2(108 * S, 32 * S), true)) {
                app.brushes.push_back(e.b);
                selectBrush((int)app.brushes.size() - 1);
                saveSettings();
                showToast("Кисть «" + e.b.name + "» добавлена");
            }
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + h + 6 * S));
            ImGui::Dummy(ImVec2(0, 0));
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

void drawUI() {
    drawGuides();
    if (!app.zen) { titleBar(); panel(); statusBar(); selectionBar(); }
    minimap();
    toolbar();   // в режиме «только холст» остаётся одна левая панель
    fileWindow(true);
    fileWindow(false);
    exportWindow();
    settingsWindow();
    canvasSizeWindow();
    imageSizeWindow();
    adjustWindow();
    blurWindow();
    libraryWindow();
    confirmWindow();
    overlays();
}
