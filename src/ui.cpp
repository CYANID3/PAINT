// Интерфейс: тихий, плоский, ничего лишнего. Всё, что парит над холстом, имеет рамку.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "ui_common.h"
#include <mutex>
#include "pigment.h"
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

float S = 1.f;   // масштаб интерфейса
Pal P;
ImFont* g_bold = nullptr;   // полужирный для заголовков (main.cpp)
ImVec4 V(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
ImU32 withA(ImU32 c, float a) { return (c & 0x00FFFFFF) | ((ImU32)(std::clamp(a, 0.f, 1.f) * 255) << 24); }
ImU32 lerpCol(ImU32 a, ImU32 b, float t) {
    ImVec4 x = V(a), y = V(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}

// Плавные переходы: значение по id догоняет цель; пока не догнало — просим ещё кадр.
static std::map<ImGuiID, float> g_anim;
float anim(ImGuiID id, float target, float speed) {
    if (app.perfMode) return target;   // режим производительности: всё сразу, без плавности
    auto it = g_anim.find(id);
    if (it == g_anim.end()) { g_anim[id] = target; return target; }
    float& v = it->second;
    float k = 1 - std::exp(-std::min(ImGui::GetIO().DeltaTime, .05f) * speed);
    v += (target - v) * k;
    if (std::fabs(target - v) < .003f) v = target; else app.uiAnimating = true;
    return v;
}
float animItem(const char* key, float target, float speed) { return anim(ImGui::GetID(key), target, speed); }

// Пунктирная рамка со скруглёнными углами: штрихи идут ровно по всему контуру, включая углы,
// и укладываются целым числом — без обрубков и «ступенек».
void dashRoundRect(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, ImU32 col, float thick, float dash, float gap) {
    a.x += thick * .5f; a.y += thick * .5f; b.x -= thick * .5f; b.y -= thick * .5f;   // линия целиком внутри
    r = std::min(r, std::min(b.x - a.x, b.y - a.y) * .5f);
    std::vector<ImVec2> pts;   // контур по часовой: стороны и дуги углов
    auto arc = [&](float cx, float cy, float a0) { for (int i = 0; i <= 8; ++i) { float t = a0 + i * 1.5707963f / 8; pts.push_back(ImVec2(cx + std::cos(t) * r, cy + std::sin(t) * r)); } };
    arc(b.x - r, a.y + r, -1.5707963f);
    arc(b.x - r, b.y - r, 0);
    arc(a.x + r, b.y - r, 1.5707963f);
    arc(a.x + r, a.y + r, 3.1415927f);
    pts.push_back(pts[0]);
    std::vector<float> cum(pts.size(), 0.f);   // длина контура до каждой точки
    for (size_t i = 1; i < pts.size(); ++i) cum[i] = cum[i - 1] + std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    float per = cum.back();
    if (per <= 0) return;
    int n = std::max(4, (int)std::lround(per / (dash + gap)));
    float period = per / n, D = period * dash / (dash + gap);   // ровно n штрихов
    auto at = [&](float s, size_t& k) {   // точка на контуре на расстоянии s (k — с какого отрезка искать)
        while (k + 1 < pts.size() - 1 && cum[k + 1] < s) ++k;
        float L = std::max(1e-6f, cum[k + 1] - cum[k]), u = std::clamp((s - cum[k]) / L, 0.f, 1.f);
        return ImVec2(pts[k].x + (pts[k + 1].x - pts[k].x) * u, pts[k].y + (pts[k + 1].y - pts[k].y) * u);
    };
    size_t k = 0;
    std::vector<ImVec2> seg;
    for (int d = 0; d < n; ++d) {
        float s0 = d * period, s1 = s0 + D;
        seg.clear();
        seg.push_back(at(s0, k));
        size_t kk = k;
        while (kk + 1 < pts.size() && cum[kk + 1] < s1) { seg.push_back(pts[kk + 1]); ++kk; }   // углы штриха на дуге
        size_t k2 = k;
        seg.push_back(at(s1, k2));
        dl->AddPolyline(seg.data(), (int)seg.size(), col, 0, thick);
    }
}

// Мягкая тень под парящей поверхностью (рисуется под окнами).
void softShadow(ImVec2 a, ImVec2 b, float r, ImDrawList* dl) {
    if (app.perfMode) {   // вместо мягкой тени — тонкая граница
        if (!dl) dl = ImGui::GetBackgroundDrawList();
        dl->AddRect(a, b, P.edge, r, 0, 1.f);
        return;
    }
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
// Кольцо оттенков одним мешем: цвет плавно меняется от вершины к вершине (без ступенек секторов),
// внутренний и внешний край — полупиксельная растушёвка (без лесенки). Число секторов — от длины окружности.
void hueRing(ImDrawList* dl, ImVec2 c, float ri, float ro, float sat, float val) {
    const int N = std::clamp((int)(ro * .9f), 48, 360);
    const float rr[4] = {ri - .5f, ri + .5f, ro - .5f, ro + .5f};
    dl->PrimReserve(N * 18, N * 4);
    ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    for (int i = 0; i < N; ++i) {
        float t = i / (float)N, an = -PI / 2 + t * 2 * PI, cs = std::cos(an), sn = std::sin(an);
        float r, g, b; ImGui::ColorConvertHSVtoRGB(t, sat, val, r, g, b);
        ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1)), clear = col & ~IM_COL32_A_MASK;
        for (int k = 0; k < 4; ++k) dl->PrimWriteVtx(ImVec2(c.x + cs * rr[k], c.y + sn * rr[k]), uv, (k == 0 || k == 3) ? clear : col);
    }
    for (int i = 0; i < N; ++i) {
        ImDrawIdx a = base + i * 4, b = base + ((i + 1) % N) * 4;
        for (int k = 0; k < 3; ++k) {
            dl->PrimWriteIdx(a + k); dl->PrimWriteIdx(b + k); dl->PrimWriteIdx(b + k + 1);
            dl->PrimWriteIdx(a + k); dl->PrimWriteIdx(b + k + 1); dl->PrimWriteIdx(a + k + 1);
        }
    }
}

ImVec2 dialogCenter(float W, float H) {
    WorkArea wa = workArea();
    float left = wa.x0, right = wa.x1, top = wa.y0, bot = wa.y1;
    if (right - left < W + 24 * S) { left = 0; right = (float)app.winW; }
    if (bot - top < H + 24 * S) { top = app.titleH; bot = (float)app.winH; }
    return ImVec2((left + right) * .5f, (top + bot) * .5f);
}

void mutedWrapped(const char* t) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", t);
    ImGui::PopStyleColor();
}

void windowShadow() {
    ImVec2 a = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
    softShadow(a, ImVec2(a.x + sz.x, a.y + sz.y), ImGui::GetStyle().WindowRounding, ImGui::GetWindowDrawList());
}

void setupStyle(float scale) {
    S = scale;
    if (app.dark) P = {COLRGB(0x26, 0x26, 0x29), COLRGB(0x14, 0x14, 0x16), COLRGB(0xF2, 0xF2, 0xF5), COLRGB(0x98, 0x98, 0xA0), COLRGB(0x3A, 0x3A, 0x3F),
                       IM_COL32(255, 255, 255, 30), COLRGB(0x3A, 0x3A, 0x3F), COLRGB(0xFF, 0x5A, 0x36),
                       COLRGB(0x31, 0x31, 0x35), COLRGB(0x40, 0x40, 0x45), IM_COL32(255, 255, 255, 22)};
    // Светлая тема — приглушённая: панели светло-серые, карточки чуть светлее, чистого белого нет (не слепит рядом с холстом).
    else P = {COLRGB(0xE6, 0xE6, 0xE9), COLRGB(0xCF, 0xCF, 0xD4), COLRGB(0x1D, 0x1D, 0x1F), COLRGB(0x76, 0x76, 0x7C), COLRGB(0xD0, 0xD0, 0xD5),
              IM_COL32(0, 0, 0, 28), COLRGB(0xD9, 0xD9, 0xDE), COLRGB(0xFF, 0x5A, 0x36),
              COLRGB(0xF1, 0xF1, 0xF3), COLRGB(0xDD, 0xDD, 0xE1), IM_COL32(0, 0, 0, 22)};
    P.ac = ImGui::ColorConvertFloat4ToU32(ImVec4(app.accent[0], app.accent[1], app.accent[2], 1));
    ImGuiStyle st;
    st.WindowRounding = R_XL; st.ChildRounding = R_LG; st.FrameRounding = R_MD; st.PopupRounding = R_LG; st.GrabRounding = R_MD;
    st.ScrollbarRounding = R_MD; st.TabRounding = R_MD;
    st.WindowBorderSize = 1; st.PopupBorderSize = 1; st.ChildBorderSize = 0; st.FrameBorderSize = 0;   // поверхности — тонкая полупрозрачная граница и тень, поля — заливка без рамки
    st.WindowPadding = ImVec2(14, 14); st.FramePadding = ImVec2(8, 5); st.ItemSpacing = ImVec2(8, 7);
    st.ItemInnerSpacing = ImVec2(6, 6); st.ScrollbarSize = 8; st.GrabMinSize = 12;
    st.WindowTitleAlign = ImVec2(0, .5f); st.SeparatorTextBorderSize = 1;
    st.DisplaySafeAreaPadding = ImVec2(8, 8);   // меню и подсказки не прилипают к краю окна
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
    st.FontScaleDpi = std::round(15 * scale) / 15;   // размер шрифта — целое число пикселей: так хинтинг попадает в сетку экрана
    ImGui::GetStyle() = st;
}

// ---------------------------------------------------------------- иконки (сетка 24×24, как в SVG)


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

int checkIcons() {   // для самопроверки: сколько значков не растеризуется
    int bad = 0;
    for (int i = 0; i < I_NONE; ++i) if (!iconTexture((Icon)i, 24)) ++bad;
    return bad;
}
void drawIcon(ImDrawList* dl, ImVec2 c, float size, Icon id, ImU32 col) {
    int px = (int)std::lround(size);
    // На экранах, где пикселей больше, чем точек окна (Retina, масштаб SDL), значок растеризуется под реальные пиксели.
    float fb = ImGui::GetIO().DisplayFramebufferScale.x;
    int rpx = fb > 1.01f ? (int)std::lround(size * fb) : px;
    if (GLuint t = iconTexture(id, rpx)) {
        ImVec2 a(std::floor(c.x - px * .5f + .5f), std::floor(c.y - px * .5f + .5f));
        dl->AddImage((ImTextureID)(intptr_t)t, a, ImVec2(a.x + px, a.y + px), ImVec2(0, 0), ImVec2(1, 1), col);
    }
}
// (старые значки из примитивов убраны: все значки — SVG Lucide)

Icon itemIcon(const std::string& id) {
    auto brushIcon = [](const Brush* b) { return b ? brushKindIcon(*b) : I_BRUSH; };
    if (id.rfind("brush:", 0) == 0) { for (auto& b : app.brushes) if (b.name == id.substr(6)) return brushIcon(&b); return I_BRUSH; }
    if (id.size() == 2 && id[0] == 'p') { int i = id[1] - '1'; return brushIcon(i < (int)app.brushes.size() ? &app.brushes[i] : nullptr); }
    if (id == "brush") return I_BRUSH;
    if (id == "fit") return I_FIT;
    if (id == "flip") return I_FLIP;
    if (id == "flipY") return I_FLIPV;
    if (id == "rotR") return I_ROTATE;
    if (id == "rotL" || id == "rot0") return I_ROTL;
    if (id == "zoomIn") return I_ZOOMIN;
    if (id == "zoomOut") return I_ZOOMOUT;
    if (id == "zoom100") return I_ZOOM;
    if (id == "lUp") return I_UP;
    if (id == "lDown") return I_DOWN;
    if (id == "open") return I_FOLDER;
    if (id == "save" || id == "saveAs") return I_SAVE;
    if (id == "new") return I_NEW;
    if (id == "import") return I_IMAGE;
    if (id == "smaller" || id == "bigger") return I_SIZE;
    if (id == "opLess" || id == "opMore") return I_OPACITY;
    if (id == "eraser") return I_ERASER;
    if (id == "pick") return I_PICK;
    if (id == "fill") return I_BUCKET;
    if (id == "vecEdit") return I_VECTOR;
    if (id == "lVec") return I_VLAYER;
    if (id == "lRaster") return I_IMAGE;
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
    if (id == "select" || id == "selAll") return I_SELECT;
    if (id == "selNone") return I_SELNONE;
    if (id == "selInvert") return I_SWAP;
    if (id == "selHatch") return I_HATCH;
    if (id == "lasso") return I_LASSO;
    if (id == "wand") return I_WAND;
    if (id == "copy" || id == "lDup") return I_COPY;
    if (id == "cut") return I_CUT;
    if (id == "paste") return I_PASTE;
    if (id == "transform") return I_MOVE;
    if (id == "symmetry") return I_MIRROR;
    if (id == "grid") return I_GRID;
    if (id == "persp") return I_PERSP;
    if (id == "gray") return I_GRAY;
    if (id == "reference") return I_IMAGE;
    if (id == "canvasSize") return I_CANVAS;
    if (id == "imageSize") return I_SIZE;
    if (id == "crop") return I_CROP;
    if (id == "adjust") return I_ADJUST;
    if (id == "gradMap") return I_GRADIENT;
    if (id == "flipH") return I_FLIP;
    if (id == "flipV") return I_FLIPV;
    if (id == "navigator") return I_NAV;
    if (id == "minimap") return I_MAP;
    if (id == "liquify") return I_LIQUIFY;
    if (id == "gradient") return I_GRADIENT;
    if (id == "blurLayer") return I_BLUR;
    if (id == "sharpenLayer") return I_SHARPEN;
    if (id == "noiseLayer") return I_NOISE;
    if (id == "library") return I_LAYERS;
    if (id == "zen") return I_FIT;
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

void tip(const char* t) { ImGui::SetItemTooltip("%s", t); }
ImU32 cardBg() { return P.card; }

static void subTitle(const char* t) {
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::TextDisabled("%s", t);
}

// Подпись и значение в одной строке, слайдер на всю ширину под ними. Подсказка — при наведении.
// Ползунок как в macOS: тонкая дорожка с акцентной заливкой до ручки, белая круглая ручка с тенью.
bool track(float* v, float lo, float hi, float full, bool log, const char* help) {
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
    dl->AddCircleFilled(ImVec2(kx, cy + 1.2f * S), kr + .8f * S, IM_COL32(0, 0, 0, app.dark ? 90 : 38), 0);
    dl->AddCircleFilled(ImVec2(kx, cy), kr, app.dark ? COLRGB(0xE9, 0xE9, 0xEC) : IM_COL32_WHITE, 0);
    dl->AddCircle(ImVec2(kx, cy), kr, IM_COL32(0, 0, 0, 28), 0, 1.f);
    return ch;
}

bool slider(const char* label, float* v, float lo, float hi, const char* valfmt, float shown, const char* help, bool log) {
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

bool toggle(const char* label, bool* v, const char* help) {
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
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2 + .8f * S), h / 2 - 1.5f * S, IM_COL32(0, 0, 0, 40), 0);
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2), h / 2 - 2 * S, IM_COL32_WHITE, 0);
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
bool segmentedEx(const char* id, const char* const* opts, const Icon* icons, const char* const* tips, int n, int* v, float w) {
    ImGui::PushID(id);
    ImVec2 a = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight() + 2 * S, bw = w / n;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float rr = R_MD * S;
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.fill, rr);
    float px = animItem("##pill", (float)std::clamp(*v, 0, n - 1), 22);
    if (*v >= 0 && *v < n) {
        ImVec2 p0(a.x + px * bw + 2 * S, a.y + 2 * S), p1(p0.x + bw - 4 * S, a.y + h - 2 * S);
        dl->AddRectFilled(ImVec2(p0.x, p0.y + 1 * S), ImVec2(p1.x, p1.y + 1 * S), IM_COL32(0, 0, 0, app.dark ? 70 : 22), rr - 2 * S);
        dl->AddRectFilled(p0, p1, app.dark ? COLRGB(0x5A, 0x5A, 0x60) : COLRGB(0xF8, 0xF8, 0xFA), rr - 2 * S);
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
bool segmented(const char* id, const char* const* opts, int n, int* v, float w) { return segmentedEx(id, opts, nullptr, nullptr, n, v, w); }

// Кнопка как в macOS: светло-серая заливка, скругление, без рамки.
bool pushButton(const char* label, float w, Icon ic, bool primary) {
    ImVec2 ts = ImGui::CalcTextSize(label, nullptr, true);
    float h = ImGui::GetFrameHeight() + 2 * S;
    if (w <= 0) w = ts.x + 24 * S + (ic != I_NONE ? 22 * S : 0);
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool off = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;
    bool pr = ImGui::InvisibleButton(label, ImVec2(w, h));
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    float hv = anim(ImGui::GetItemID(), act ? 1.f : hov ? .6f : 0.f, 26);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = primary ? lerpCol(P.ac, IM_COL32(0, 0, 0, 255), hv * .12f) : lerpCol(P.fill, P.hv, hv);
    if (off) { bg = withA(bg, primary ? .35f : .6f); }   // недоступна — бледная
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), bg, R_MD * S);
    ImU32 tc = primary ? IM_COL32_WHITE : P.ink;
    if (off) tc = withA(tc, .55f);
    float cw = ts.x + (ic != I_NONE ? 22 * S : 0), x = a.x + std::max(8 * S, (w - cw) / 2);
    if (ic != I_NONE) { drawIcon(dl, ImVec2(x + 8 * S, a.y + h / 2), 16 * S, ic, tc); x += 22 * S; }
    dl->PushClipRect(a, ImVec2(a.x + w - 4 * S, a.y + h), true);
    dl->AddText(ImVec2(std::floor(x), std::floor(a.y + (h - ts.y) / 2)), tc, label, ImGui::FindRenderedTextEnd(label));
    dl->PopClipRect();
    return pr;
}

// Сгруппированная карточка (как формы в настройках macOS): белая подложка на сером, отступы внутри.
static std::map<ImGuiID, float> g_grpH;
void grpBegin(const char* id, float padY) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(P.card));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, R_LG * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * S, padY * S));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
}
void grpEnd() {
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
void caption(const char* t) {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * .87f);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
    ImGui::PopStyleColor();
}
void hint(const char* t) {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * .87f);
    ImGui::TextWrapped("%s", t);
    ImGui::PopFont();
    ImGui::PopStyleColor();
}
void hairline() {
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
bool comboBegin(const char* id, const char* preview) {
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
    dl->AddRectFilled(ma, ImVec2(ma.x + mk, ma.y + mk), P.ac, R_SM * S);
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
// Строка меню в стиле macOS: значок, подпись, справа — клавиша или число, галочка. Под курсором — акцентом.
bool popItem(Icon ic, const char* label, const char* right, bool checked, bool enabled, float w) {
    if (w <= 0) w = 260 * S;
    float h = 32 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::PushID(label);
    ImGui::BeginDisabled(!enabled);
    bool pr = ImGui::InvisibleButton("m", ImVec2(w, h));
    ImGui::EndDisabled();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool hv = ImGui::IsItemHovered() && enabled;
    if (hv) dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.ac, R_MD * S);
    ImU32 c = hv ? IM_COL32_WHITE : enabled ? P.ink : P.mut;
    if (ic != I_NONE) drawIcon(dl, ImVec2(a.x + 16 * S, a.y + h / 2), 17 * S, ic, c);
    float rx = a.x + w - 10 * S;
    if (checked) {
        ImVec2 q(rx - 10 * S, a.y + h / 2);
        dl->AddLine(ImVec2(q.x - 5 * S, q.y), ImVec2(q.x - 1 * S, q.y + 4 * S), hv ? c : P.ac, 2 * S);
        dl->AddLine(ImVec2(q.x - 1 * S, q.y + 4 * S), ImVec2(q.x + 6 * S, q.y - 4 * S), hv ? c : P.ac, 2 * S);
        rx -= 24 * S;
    }
    float rw = 0;
    if (right && *right) { ImVec2 ks = ImGui::CalcTextSize(right); rw = ks.x + 10 * S; dl->AddText(ImVec2(rx - ks.x, a.y + (h - ks.y) / 2), hv ? withA(IM_COL32_WHITE, .8f) : P.mut, right); }
    float lx = a.x + (ic != I_NONE ? 34 * S : 12 * S);
    dl->PushClipRect(ImVec2(lx, a.y), ImVec2(rx - rw, a.y + h), true);   // длинная подпись не наезжает на клавишу
    dl->AddText(ImVec2(lx, a.y + (h - ImGui::GetFontSize()) / 2), c, label);
    dl->PopClipRect();
    return pr;
}

void popSep(float w) {
    if (w <= 0) w = 260 * S;
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x + 8 * S, a.y), ImVec2(a.x + w - 8 * S, a.y), P.ln, 1);
    ImGui::Dummy(ImVec2(0, 3 * S));
}

void popHeader(const char* t) {   // мелкий серый заголовок группы
    ImGui::Dummy(ImVec2(0, 1 * S));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 12 * S);
    ImGui::PushFont(nullptr, ImGui::GetFontSize() * .85f);
    ImGui::TextDisabled("%s", t);
    ImGui::PopFont();
}

static bool menuRow(const char* id, Icon ic, const char* label, bool checked = false, bool enabled = true) {
    std::string key;
    for (auto& a : actions()) if (std::string(a.id) == id) key = app.binds[a.id];
    ImGui::PushID(id);
    bool pr = popItem(ic, label, key.c_str(), checked, enabled, 300 * S);
    ImGui::PopID();
    if (pr) {
        size_t L = std::strlen(label);
        bool opensWindow = L >= 3 && std::strcmp(label + L - 3, "…") == 0;   // пункт с «…» открывает окно — меню убираем всегда
        if (!app.menuStay || opensWindow) ImGui::CloseCurrentPopup();
        if (app.place.active && std::string(id) != "transform") placeCommit();
        runAction(id);
    }
    return pr;
}
// Закрыть меню после выбора, если так настроено (для меню палитр и кистей).
static void popDone() { if (!app.menuStay) ImGui::CloseCurrentPopup(); }

static void menuSep() { popSep(300 * S); }

// Настройки пункта меню — карточкой под ним, ровно по левому краю подписи.
static void subBegin() {
    ImGui::GetWindowDrawList()->ChannelsSplit(2);
    ImGui::GetWindowDrawList()->ChannelsSetCurrent(1);
    ImGui::Indent(34 * S);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::Indent(8 * S);
    ImGui::PushItemWidth(250 * S);
}
static void subEnd() {
    ImGui::PopItemWidth();
    ImGui::Unindent(8 * S);
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::EndGroup();
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(a.x + 266 * S, b.y), withA(P.fill, .7f), R_LG * S);
    dl->ChannelsMerge();
    ImGui::Unindent(34 * S);
    ImGui::Dummy(ImVec2(0, 3 * S));
}
static float subW() { return 250 * S; }
// Ползунок в одну строку: подпись слева, дорожка, значение справа.
static bool subSlider(const char* label, float* v, float lo, float hi, const char* valfmt, float shown, bool log = false, const char* help = nullptr) {
    ImGui::PushID(label);
    float lw = 62 * S, vw = 46 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    float rowH = 26 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(a.x, a.y + (rowH - ImGui::GetFontSize()) / 2), P.mut, label);
    ImGui::SetCursorScreenPos(ImVec2(a.x + lw, a.y + (rowH - 22 * S) / 2));
    bool ch = track(v, lo, hi, subW() - lw - vw, log, help);
    char buf[32]; std::snprintf(buf, sizeof buf, valfmt, shown);
    ImVec2 ts = ImGui::CalcTextSize(buf);
    dl->AddText(ImVec2(a.x + subW() - ts.x, a.y + (rowH - ts.y) / 2), P.mut, buf);
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + rowH));
    ImGui::Dummy(ImVec2(subW(), 0));
    ImGui::PopID();
    return ch;
}

static void imageMenu() {
    windowShadow();
    bool sel = app.cv.hasSel();
    menuRow("flipH", I_FLIP, "Отразить слой по горизонтали");
    menuRow("flipV", I_FLIPV, "Отразить слой по вертикали");
    menuRow("adjust", I_ADJUST, "Коррекция цвета…");
    menuRow("gradMap", I_GRADIENT, "Карта градиента…");
    menuRow("blurLayer", I_BLUR, "Размыть слой…");
    menuRow("sharpenLayer", I_SHARPEN, "Резкость…");
    menuRow("noiseLayer", I_NOISE, "Шум…");
    menuSep();
    menuRow("canvasSize", I_CANVAS, "Размер холста…");
    menuRow("imageSize", I_SIZE, "Размер изображения…");
    menuRow("crop", I_CROP, "Обрезать по выделению", false, sel);
}

static void viewMenu() {
    windowShadow();
    menuRow("grid", I_GRID, "Сетка", app.grid);
    if (app.grid) {
        subBegin();
        if (subSlider("Ячейка", &app.gridSize, 8, 400, "%.0f px", app.gridSize, true, "Размер клетки сетки")) saveSettings();
        subEnd();
    }
    menuRow("persp", I_PERSP, "Перспектива", app.persp != 0);
    if (app.persp) {
        subBegin();
        static const char* pm[2] = {"1 точка", "2 точки"};
        int m = app.persp - 1;
        float bw = 74 * S;
        ImGui::BeginGroup();
        if (segmented("perspN", pm, 2, &m, subW() - bw - 6 * S)) { app.persp = m + 1; perspReset(); }
        ImGui::EndGroup();
        ImGui::SameLine(0, 6 * S);
        if (pushButton("Сброс", bw)) perspReset();
        if (toggle("Вести по линиям", &app.perspSnap, "Мазок сам ложится на ближайшую линию: к точке схода или вертикаль.\nБез этого — только прямые с зажатой Z.")) saveSettings();
        subEnd();
    }
    menuRow("symmetry", I_MIRROR, "Зеркальное рисование", app.cv.symOn());
    if (app.cv.symOn()) {
        Canvas& cv = app.cv;
        subBegin();
        static const char* sm[4] = {"↔", "↕", "Обе", "Лучи"};
        static const char* st[4] = {"Ось сверху вниз: левая половина повторяет правую", "Ось слева направо: верх повторяет низ",
                                    "Обе оси: рисунок повторяется в четырёх четвертях", "Радиальная симметрия: 3–12 лучей вокруг центра, как узор или снежинка"};
        int m = cv.symRad ? 3 : (cv.symX && cv.symY) ? 2 : cv.symY ? 1 : 0;
        if (segmentedEx("symm", sm, nullptr, st, 4, &m, subW())) {
            cv.symRad = 0; cv.symX = m == 0 || m == 2; cv.symY = m == 1 || m == 2;
            if (m == 3) { cv.symRad = app.symRays; cv.symKaleido = app.symKaleido; cv.symX = cv.symY = false; showToast("Лучи: центр можно перетащить за кружок"); }
        }
        if (cv.symRad) {
            float r = (float)app.symRays;
            if (subSlider("Лучей", &r, 3, 12, "%.0f", std::round(r))) { app.symRays = (int)std::lround(r); cv.symRad = app.symRays; saveSettings(); }
            if (toggle("Калейдоскоп", &app.symKaleido, "В каждом луче ещё и зеркальная копия — как узор в калейдоскопе.\nБез этого линии просто повторяются по кругу.")) { cv.symKaleido = app.symKaleido; saveSettings(); }
        }
        subEnd();
    }
    menuRow("gray", I_GRAY, "Оттенки серого", app.gray);
    menuRow("selHatch", I_HATCH, "Штриховка вне выделения", app.selHatch);
    menuRow("reference", I_IMAGE, "Референс в панели", !app.panelCollapsed["ref"]);
    menuRow("minimap", I_MAP, "Миникарта", app.showMap);
    menuRow("navigator", I_NAV, "Навигатор в окне", navIsOpen());
    menuSep();
    {   // раскладки панелей: сохранить текущую, переключиться, вернуть обычную
        static bool naming = false;
        static char nbuf[48];
        popHeader("Раскладка панелей");
        std::string cur = layoutString();
        int del = -1;
        for (size_t i = 0; i < app.layouts.size(); ++i) {
            ImGui::PushID((int)i);
            if (popItem(I_LAYOUT, app.layouts[i].name.c_str(), nullptr, app.layouts[i].data == cur, true, 300 * S)) { applyLayoutString(app.layouts[i].data); if (!app.menuStay) ImGui::CloseCurrentPopup(); }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) del = (int)i;
            if (ImGui::IsItemHovered()) tip("Правая кнопка — удалить раскладку");
            ImGui::PopID();
        }
        if (del >= 0) { app.layouts.erase(app.layouts.begin() + del); saveSettings(); }
        if (naming) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8 * S);
            ImGui::SetNextItemWidth(284 * S);
            if (!ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
            if (ImGui::InputTextWithHint("##lname", "Название, Enter — сохранить", nbuf, sizeof nbuf, ImGuiInputTextFlags_EnterReturnsTrue)) {
                std::string n = nbuf;
                for (char& c : n) if (c == '|') c = ' ';
                if (!n.empty()) {
                    bool found = false;
                    for (auto& l : app.layouts) if (l.name == n) { l.data = cur; found = true; }
                    if (!found && app.layouts.size() < 16) app.layouts.push_back({n, cur});
                    saveSettings(); showToast("Раскладка «" + n + "» сохранена");
                }
                naming = false;
            }
        } else if (popItem(I_PLUS, "Сохранить текущую…", nullptr, false, true, 300 * S)) { naming = true; std::snprintf(nbuf, sizeof nbuf, "Раскладка %d", (int)app.layouts.size() + 1); }
        if (popItem(I_ROTL, "Обычная раскладка", nullptr, false, true, 300 * S)) {
            applyLayoutString("order=color,mixer,brushes,brush,layers,ref,history,;col=ref,;float=;w=300;panel=1;side=1;tb=0");
            fitView();
            if (!app.menuStay) ImGui::CloseCurrentPopup();
        }
        tip("Все разделы — в правой панели, по порядку; инструменты слева");
    }
    menuSep();
    menuRow("flip", I_FLIP, "Отразить вид", app.v.f);
    menuRow("flipY", I_FLIPV, "Перевернуть вид", app.v.fy);
    menuRow("rot0", I_ROTL, "Сбросить поворот");
    menuRow("fit", I_FIT, "Вписать холст");
}

static bool g_openImgMenu = false;
void requestImageMenu() { g_openImgMenu = true; }

// ---------------------------------------------------------------- левая панель инструментов (настраивается)
std::vector<std::string> defaultToolbar() {
    return {"draw", "erase", "pick", "fill", "vecEdit", "grad", "liq", "hand", "select", "|", "undo", "redo", "|", "transform", "image", "view", "|", "file", "settings"};
}
static const char* tbBuiltinName(const std::string& id) {
    static const std::pair<const char*, const char*> m[] = {{"draw", "Кисть"}, {"erase", "Ластик"}, {"pick", "Пипетка"}, {"fill", "Заливка"}, {"vecEdit", "Правка линий"},
        {"grad", "Градиент"}, {"liq", "Пластика"}, {"hand", "Рука"}, {"select", "Выделение"}, {"undo", "Отменить"}, {"redo", "Вернуть"}, {"transform", "Трансформировать"},
        {"image", "Меню «Изображение»"}, {"view", "Меню «Вид»"}, {"file", "Файл"}, {"settings", "Настройки"}, {"|", "Разделитель"}};
    for (auto& e : m) if (id == e.first) return e.second;
    return nullptr;
}
static std::string tbName(const std::string& id) {
    if (const char* n = tbBuiltinName(id)) return n;
    for (auto& a : actions()) if (id == a.id) return a.label;
    return id;
}
static Icon tbIcon(const std::string& id) {
    static const std::pair<const char*, Icon> m[] = {{"draw", I_BRUSH}, {"erase", I_ERASER}, {"pick", I_PICK}, {"fill", I_BUCKET}, {"vecEdit", I_VECTOR}, {"grad", I_GRADIENT},
        {"liq", I_LIQUIFY}, {"hand", I_HAND}, {"select", I_SELECT}, {"undo", I_UNDO}, {"redo", I_REDO}, {"transform", I_MOVE}, {"image", I_IMAGE}, {"view", I_VIEW},
        {"file", I_FILE}, {"settings", I_SETTINGS}};
    for (auto& e : m) if (id == e.first) return e.second;
    return itemIcon(id);
}
// Размер кнопок панели инструментов: чтобы она целиком влезла вдоль своей стороны (от 30 до 42).
static float tbButtonSize(float availLen) {
    auto& items = app.toolbarItems;
    if (items.empty()) items = defaultToolbar();
    int nb = 0, ns = 0;
    for (auto& id : items) (id == "|" ? ns : nb)++;
    if (!nb) return 42;
    return std::clamp(std::floor(((availLen - ns * 7 * S - 12 * S) / nb - 2 * S) / S), 30.f, 42.f);
}
static bool tbHoriz() { return app.toolbarSide >= 2; }
static bool panelOn() { return !app.zen && app.showPanel; }

WorkArea workArea() {
    WorkArea w{0, app.titleH, (float)app.winW, (float)app.winH};
    if (panelOn()) { float pw = (app.panelW + 24) * S; if (app.panelSide == 1) w.x1 -= pw; else w.x0 += pw; }
    if (!tbHoriz()) {
        float sz = tbButtonSize(app.winH - app.titleH - 24 * S), t = (sz + 28) * S;
        if (app.toolbarSide == 0) w.x0 += t; else w.x1 -= t;
    } else {
        float sz = tbButtonSize(w.x1 - w.x0 - 24 * S), t = (sz + 24) * S;
        if (app.toolbarSide == 2) w.y0 += t; else w.y1 -= t;
    }
    return w;
}

static bool g_tbEdit = false;
static std::string g_tbMenuItem;

// Меню кнопки панели инструментов открывается в сторону холста.
static void tbMenuPos(ImVec2 bp, float sz) {
    float d = (sz + 8) * S;
    switch (app.toolbarSide) {
    case 0: ImGui::SetNextWindowPos(ImVec2(bp.x + d, bp.y), ImGuiCond_Appearing); break;
    case 1: ImGui::SetNextWindowPos(ImVec2(bp.x - 8 * S, bp.y), ImGuiCond_Appearing, ImVec2(1, 0)); break;
    case 2: ImGui::SetNextWindowPos(ImVec2(bp.x, bp.y + d), ImGuiCond_Appearing); break;
    default: ImGui::SetNextWindowPos(ImVec2(bp.x, bp.y - 8 * S), ImGuiCond_Appearing, ImVec2(0, 1)); break;
    }
}

static void toolbarItem(const std::string& id, float sz) {
    std::string t = curTool();
    bool er = app.brushes[app.cur].erase;
    const char* c = id.c_str();
    if (id == "draw") { if (iconButton(c, I_BRUSH, t == "draw" && !er, withKey("Кисть", "brush"), sz)) runAction("brush"); }
    else if (id == "erase") { if (iconButton(c, I_ERASER, t == "draw" && er, withKey("Ластик", "eraser") + "\nили зажать " + comboHuman(app.binds["holdErase"]), sz)) runAction("eraser"); }
    else if (id == "pick") { if (iconButton(c, I_PICK, t == "pick", withKey("Пипетка", "pick") + "\nили зажать Alt", sz)) runAction("pick"); }
    else if (id == "fill") { if (iconButton(c, I_BUCKET, t == "fill", withKey("Заливка", "fill"), sz)) runAction("fill"); }
    else if (id == "vecEdit") { if (iconButton(c, I_VECTOR, t == "vecEdit", withKey("Правка линий на векторном слое: двигать, толщина, цвет", "vecEdit"), sz)) runAction("vecEdit"); }
    else if (id == "grad") { if (iconButton(c, I_GRADIENT, t == "gradient", withKey("Градиент: потяните от начала к концу", "gradient"), sz)) runAction("gradient"); }
    else if (id == "liq") { if (iconButton(c, I_LIQUIFY, t == "liquify", withKey("Пластика: тянуть, раздувать, сжимать, закручивать рисунок", "liquify"), sz)) runAction("liquify"); }
    else if (id == "hand") { if (iconButton(c, I_HAND, t == "hand", withKey("Рука — двигать холст", "hand") + "\nили зажать пробел", sz)) runAction("hand"); }
    else if (id == "select") {
        Icon si = app.selMode == 1 ? I_ELLIPSE : app.selMode == 2 ? I_LASSO : app.selMode == 3 ? I_WAND : I_SELECT;
        if (iconButton(c, si, t == "select", withKey("Выделение", "select") + "\nЛассо — " + comboHuman(app.binds["lasso"]) + ", палочка — " + comboHuman(app.binds["wand"]) +
                                                 "\nShift — добавить, Alt — вычесть", sz)) app.tool = "select";
    }
    else if (id == "undo") { if (iconButton(c, I_UNDO, false, withKey("Отменить", "undo"), sz)) runAction("undo"); }
    else if (id == "redo") { if (iconButton(c, I_REDO, false, withKey("Вернуть", "redo"), sz)) runAction("redo"); }
    else if (id == "transform") { if (iconButton(c, I_MOVE, app.place.active && app.place.kind == 1, withKey("Трансформировать: двигать, размер, поворот", "transform"), sz)) runAction("transform"); }
    else if (id == "image") {
        ImVec2 bp = ImGui::GetCursorScreenPos();
        if (iconButton(c, I_IMAGE, ImGui::IsPopupOpen("##imgmenu"), "Изображение: размер, обрезка, коррекция, отражение", sz) || g_openImgMenu) { ImGui::OpenPopup("##imgmenu"); g_openImgMenu = false; }
        tbMenuPos(bp, sz);
        if (ImGui::BeginPopup("##imgmenu")) { imageMenu(); ImGui::EndPopup(); }
    }
    else if (id == "view") {
        ImVec2 bp = ImGui::GetCursorScreenPos();
        if (iconButton(c, I_VIEW, ImGui::IsPopupOpen("##viewmenu") || app.grid || app.persp || app.gray || app.cv.symOn(),
                       "Вид: сетка, перспектива, симметрия, оттенки серого, референс", sz)) ImGui::OpenPopup("##viewmenu");
        tbMenuPos(bp, sz);
        if (app.testViewMenu) { ImGui::OpenPopup("##viewmenu"); app.testViewMenu = false; }
        if (ImGui::BeginPopup("##viewmenu")) { viewMenu(); ImGui::EndPopup(); }
    }
    else if (id == "file") { if (iconButton(c, I_FILE, app.showFile, "Файл: новый, открыть, сохранить", sz)) app.showFile = !app.showFile; }
    else if (id == "settings") { if (iconButton(c, I_SETTINGS, app.showSettings, withKey("Настройки: тема, перо, мышь, клавиши, радиальное меню", "settings"), sz)) app.showSettings = !app.showSettings; }
    else {   // любое действие из списка клавиш
        bool on = (id == "grid" && app.grid) || (id == "gray" && app.gray) || (id == "symmetry" && app.cv.symOn()) || (id == "persp" && app.persp) || (id == "minimap" && app.showMap);
        if (iconButton(c, tbIcon(id), on, withKey(tbName(id).c_str(), id.c_str()), sz)) runAction(id);
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) { g_tbMenuItem = id; ImGui::OpenPopup("##tbmenu"); }
}

static void toolbar() {
    float top = app.titleH;
    auto& items = app.toolbarItems;
    if (items.empty()) items = defaultToolbar();
    bool horiz = tbHoriz();
    // место без боковой панели; кнопки — такого размера, чтобы панель влезла целиком
    float px0 = 0, px1 = (float)app.winW;
    if (panelOn()) { float pw = (app.panelW + 24) * S; if (app.panelSide == 1) px1 -= pw; else px0 += pw; }
    float avail = horiz ? px1 - px0 - 24 * S : app.winH - top - 24 * S;
    float sz = tbButtonSize(avail);
    if (!horiz) {
        float x = app.toolbarSide == 0 ? px0 + 12 * S : px1 - 12 * S;
        ImGui::SetNextWindowPos(ImVec2(x, top + (app.winH - top) * .5f), ImGuiCond_Always, ImVec2(app.toolbarSide == 0 ? 0.f : 1.f, .5f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(1e6f, avail));
    } else {
        float y = app.toolbarSide == 2 ? top + 8 * S : app.winH - 12 * S;
        ImGui::SetNextWindowPos(ImVec2((px0 + px1) * .5f, y), ImGuiCond_Always, ImVec2(.5f, app.toolbarSide == 2 ? 0.f : 1.f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(avail, 1e6f));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * S, 2 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 0);
    ImGui::Begin("##tools", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    windowShadow();
    // Не помещаются даже самые маленькие кнопки (низкое окно, крупный масштаб) — хвост уходит в меню «Ещё», за край не вылезает.
    size_t cut = items.size();
    {
        float btn = sz * S + 2 * S, sepW = 7 * S, need = 12 * S;
        for (auto& id : items) need += id == "|" ? sepW : btn;
        if (need > avail) {
            float room = avail - 12 * S - btn, used = 0;
            cut = 0;
            for (size_t i = 0; i < items.size(); ++i) { float w = items[i] == "|" ? sepW : btn; if (used + w > room) break; used += w; cut = i + 1; }
            while (cut > 0 && items[cut - 1] == "|") --cut;
        }
    }
    for (size_t i = 0; i < cut; ++i) {
        const std::string& id = items[i];
        if (horiz && i) ImGui::SameLine();
        if (id == "|") {
            ImVec2 a = ImGui::GetCursorScreenPos();
            if (horiz) {
                float cy = a.y + sz * S * .5f;
                ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x + 2.5f * S, cy - 12 * S), ImVec2(a.x + 2.5f * S, cy + 12 * S), P.ln, 1);
                ImGui::Dummy(ImVec2(5 * S, sz * S));
            } else {
                float cx = a.x + sz * S * .5f, cy = a.y + 2.5f * S;
                ImGui::GetWindowDrawList()->AddLine(ImVec2(cx - 12 * S, cy), ImVec2(cx + 12 * S, cy), P.ln, 1);
                ImGui::Dummy(ImVec2(sz * S, 5 * S));
            }
            continue;
        }
        ImGui::PushID((int)i);
        toolbarItem(id, sz);
        ImGui::PopID();
    }
    if (cut < items.size()) {
        if (horiz && cut) ImGui::SameLine();
        ImVec2 bp = ImGui::GetCursorScreenPos();
        if (iconButton("##tbmore", I_MORE, ImGui::IsPopupOpen("##tbmore"), "Ещё кнопки — не поместились на панели", sz)) ImGui::OpenPopup("##tbmore");
        tbMenuPos(bp, sz);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * S, 2 * S));
        if (ImGui::BeginPopup("##tbmore")) {
            windowShadow();
            int k = 0;
            for (size_t i = cut; i < items.size(); ++i) {
                if (items[i] == "|") continue;
                if (k % 4) ImGui::SameLine();
                ImGui::PushID((int)i);
                toolbarItem(items[i], sz);
                ImGui::PopID();
                ++k;
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
    }
    if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { g_tbMenuItem.clear(); ImGui::OpenPopup("##tbmenu"); }
    if (ImGui::BeginPopup("##tbmenu")) {
        windowShadow();
        if (!g_tbMenuItem.empty() && popItem(I_TRASH, ("Убрать «" + tbName(g_tbMenuItem) + "» с панели").c_str())) {
            items.erase(std::remove(items.begin(), items.end(), g_tbMenuItem), items.end());
            saveSettings(); ImGui::CloseCurrentPopup();
        }
        if (popItem(I_LAYOUT, "Настроить панель инструментов…")) { g_tbEdit = true; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}

// Окно настройки левой панели: порядок перетаскиванием, убрать, добавить любое действие, разделители.
void openToolbarEditor() { g_tbEdit = true; }
static void toolbarEditWindow() {
    if (app.testPop == "tbedit") { g_tbEdit = true; app.testPop.clear(); }
    if (!g_tbEdit) return;
    auto& items = app.toolbarItems;
    float W = 360 * S, H = std::min(560 * S, app.winH - app.titleH - 40 * S);
    ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
    { WorkArea wa = workArea(); ImGui::SetNextWindowPos(ImVec2(wa.x0 + 12 * S, wa.y0 + 12 * S), ImGuiCond_Appearing); }   // рядом с панелью, не поверх неё
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * S, 14 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    ImGui::Begin("##tbedit", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar(2);
    windowShadow();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    {
        ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.2f);
        ImGui::TextUnformatted("Панель инструментов");
        ImGui::PopFont();
        float cb = 28 * S;
        ImGui::SameLine(W - 16 * S - cb);
        ImVec2 a = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("close", ImVec2(cb, cb))) g_tbEdit = false;
        if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + cb, a.y + cb), P.hv, R_MD * S);
        float r = 5 * S; ImVec2 c(a.x + cb / 2, a.y + cb / 2);
        dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), P.ink, 1.6f * S);
        dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), P.ink, 1.6f * S);
    }
    hint("Тяните строки, чтобы поменять порядок. Крестик — убрать кнопку.");
    float listH = H - 190 * S;
    ImGui::BeginChild("tblist", ImVec2(0, listH));
    static int dragI = -1;
    static float grabDy = 0;
    float rowH = 34 * S, rw = ImGui::GetContentRegionAvail().x;
    ImVec2 o = ImGui::GetCursorScreenPos();
    ImDrawList* cl = ImGui::GetWindowDrawList();
    int drop = -1;
    float my = ImGui::GetIO().MousePos.y;
    if (dragI >= 0) drop = std::clamp((int)std::floor((my - o.y) / rowH + .5f), 0, (int)items.size());
    int removeI = -1;
    for (int i = 0; i < (int)items.size(); ++i) {
        ImGui::PushID(i);
        ImVec2 a(o.x, o.y + i * rowH);
        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton("row", ImVec2(rw - 34 * S, rowH - 2 * S));
        bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemActive() && dragI < 0 && ImGui::IsMouseDragging(0, 4 * S)) { dragI = i; grabDy = ImGui::GetIO().MouseClickedPos[0].y - a.y; }
        if (hov && dragI < 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bool lifted = dragI == i;
        if (hov && dragI < 0) cl->AddRectFilled(a, ImVec2(a.x + rw, a.y + rowH - 2 * S), P.hv, R_MD * S);
        float alpha = lifted ? .35f : 1.f;
        // ручка
        for (int k = 0; k < 3; ++k) for (int j = 0; j < 2; ++j) cl->AddCircleFilled(ImVec2(a.x + 10 * S + j * 5 * S, a.y + rowH / 2 - 5 * S + k * 5 * S - S), 1.3f * S, withA(P.mut, alpha));
        const std::string& id = items[i];
        if (id == "|") cl->AddLine(ImVec2(a.x + 30 * S, a.y + rowH / 2 - S), ImVec2(a.x + rw - 44 * S, a.y + rowH / 2 - S), withA(P.mut, alpha), 1.2f * S);
        else {
            drawIcon(cl, ImVec2(a.x + 38 * S, a.y + rowH / 2 - S), 17 * S, tbIcon(id), withA(P.ink, alpha));
            cl->AddText(ImVec2(a.x + 58 * S, a.y + (rowH - ImGui::GetFontSize()) / 2 - S), withA(P.ink, alpha), tbName(id).c_str());
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x + rw - 30 * S, a.y + 2 * S));
        if (ImGui::InvisibleButton("x", ImVec2(26 * S, rowH - 6 * S))) removeI = i;
        bool xh = ImGui::IsItemHovered();
        if (xh) cl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), P.hv, R_SM * S);
        ImVec2 xc((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
        float r = 4 * S;
        cl->AddLine(ImVec2(xc.x - r, xc.y - r), ImVec2(xc.x + r, xc.y + r), xh ? P.ink : P.mut, 1.4f * S);
        cl->AddLine(ImVec2(xc.x - r, xc.y + r), ImVec2(xc.x + r, xc.y - r), xh ? P.ink : P.mut, 1.4f * S);
        if (xh) tip("Убрать с панели");
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + items.size() * rowH));
    ImGui::Dummy(ImVec2(rw, 4 * S));
    if (dragI >= 0) {
        app.uiAnimating = true;
        if (drop != dragI && drop != dragI + 1) {   // куда встанет
            float iy = o.y + drop * rowH - S;
            cl->AddLine(ImVec2(o.x + 6 * S, iy), ImVec2(o.x + rw - 6 * S, iy), P.ac, 2.5f * S);
            cl->AddCircle(ImVec2(o.x + 6 * S, iy), 3.5f * S, P.ac, 0, 2 * S);
        }
        // строка под курсором
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        ImVec2 g(o.x, my - grabDy);
        softShadow(g, ImVec2(g.x + rw, g.y + rowH - 2 * S), 8 * S, fg);
        fg->AddRectFilled(g, ImVec2(g.x + rw, g.y + rowH - 2 * S), P.card, R_MD * S);
        fg->AddRect(g, ImVec2(g.x + rw, g.y + rowH - 2 * S), withA(P.ac, .6f), R_MD * S, 0, 1.5f * S);
        const std::string& id = items[dragI];
        if (id == "|") fg->AddLine(ImVec2(g.x + 30 * S, g.y + rowH / 2 - S), ImVec2(g.x + rw - 14 * S, g.y + rowH / 2 - S), P.mut, 1.2f * S);
        else {
            drawIcon(fg, ImVec2(g.x + 38 * S, g.y + rowH / 2 - S), 17 * S, tbIcon(id), P.ink);
            fg->AddText(ImVec2(g.x + 58 * S, g.y + (rowH - ImGui::GetFontSize()) / 2 - S), P.ink, tbName(id).c_str());
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        float wy0 = ImGui::GetWindowPos().y, wy1 = wy0 + ImGui::GetWindowHeight();   // у краёв — прокрутка
        if (my < wy0 + 24 * S) ImGui::SetScrollY(ImGui::GetScrollY() - 8 * S);
        else if (my > wy1 - 24 * S) ImGui::SetScrollY(ImGui::GetScrollY() + 8 * S);
        if (!ImGui::IsMouseDown(0)) {
            if (drop != dragI && drop != dragI + 1) {
                std::string v = items[dragI];
                items.erase(items.begin() + dragI);
                items.insert(items.begin() + (drop > dragI ? drop - 1 : drop), v);
                saveSettings();
            }
            dragI = -1;
        }
    }
    ImGui::EndChild();
    if (removeI >= 0) { items.erase(items.begin() + removeI); saveSettings(); }
    ImGui::Dummy(ImVec2(0, 4 * S));
    caption("Добавить кнопку");
    static std::string addSel;
    ImGui::SetNextItemWidth(-1);
    if (comboBegin("##tbadd", addSel.empty() ? "Выберите действие…" : tbName(addSel).c_str())) {
        auto offer = [&](const std::string& id) {
            if (std::find(items.begin(), items.end(), id) != items.end()) return;
            ImGui::PushID(id.c_str());
            if (ImGui::Selectable(tbName(id).c_str(), false)) { items.push_back(id); saveSettings(); }
            ImGui::PopID();
        };
        for (auto& id : defaultToolbar()) if (id != "|") offer(id);
        for (auto& a : actions()) {
            std::string id = a.id;
            if (a.hold || id == "brush" || id == "eraser" || id == "fill" || id == "gradient" || id == "liquify" || id == "hand" || id == "pick" || id == "select" ||
                id == "undo" || id == "redo" || id == "transform" || id == "vecEdit" || id == "settings" || id == "redo2") continue;
            offer(id);
        }
        ImGui::EndCombo();
    }
    float bw = (ImGui::GetContentRegionAvail().x - 8 * S) / 2;
    if (pushButton("Разделитель", bw)) { items.push_back("|"); saveSettings(); }
    ImGui::SameLine(0, 8 * S);
    if (pushButton("Как было", bw)) { items = defaultToolbar(); saveSettings(); }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)) g_tbEdit = false;
    ImGui::End();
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

// Заголовок палитры: имя открытой палитры — кнопка со списком палитр и действиями.
static void paletteHeader() {
    app.palette();
    static bool renaming = false;
    static char nbuf[64];
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const std::string& nm = app.pals[app.palIdx].name;
    ImVec2 a = ImGui::GetCursorScreenPos();
    float fs = ImGui::GetFontSize() * .85f;
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, nm.c_str());
    float bw = std::min(ts.x + 30 * S, ImGui::GetContentRegionAvail().x), bh = 22 * S;
    if (ImGui::InvisibleButton("palmenu", ImVec2(bw, bh))) { ImGui::OpenPopup("##palpop"); renaming = false; }
    float hv = anim(ImGui::GetItemID(), ImGui::IsItemHovered() || ImGui::IsPopupOpen("##palpop") ? 1.f : 0.f, 26);
    dl->AddRectFilled(ImVec2(a.x - 4 * S, a.y), ImVec2(a.x + bw, a.y + bh), withA(P.fill, hv), R_SM * S);
    dl->PushClipRect(a, ImVec2(a.x + bw - 18 * S, a.y + bh), true);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x, a.y + (bh - fs) / 2), P.mut, nm.c_str());
    dl->PopClipRect();
    drawIcon(dl, ImVec2(a.x + bw - 9 * S, a.y + bh / 2), 12 * S, I_CHEVRON, P.mut);
    tip("Палитры: выбрать, создать, импорт .gpl / .ase");
    if (app.testPop == "pal") { ImGui::OpenPopup("##palpop"); app.testPop.clear(); }
    ImGui::SetNextWindowPos(ImVec2(a.x - 4 * S, a.y + bh + 4 * S), ImGuiCond_Appearing);   // меню — под кнопкой
    if (ImGui::BeginPopup("##palpop")) {
        windowShadow();
        popHeader("Палитры");
        for (size_t i = 0; i < app.pals.size(); ++i) {
            char cnt[16]; std::snprintf(cnt, sizeof cnt, "%d", (int)app.pals[i].colors.size());
            ImGui::PushID((int)i);
            if (popItem(I_SWATCH, app.pals[i].name.c_str(), cnt, (int)i == app.palIdx)) { app.palIdx = (int)i; saveSettings(); popDone(); }
            ImGui::PopID();
        }
        popSep();
        if (renaming) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8 * S);
            ImGui::SetNextItemWidth(244 * S);
            if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
            if (ImGui::InputText("##palname", nbuf, sizeof nbuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
                std::string n = nbuf;
                for (char& c : n) if (c == '|') c = ' ';
                if (!n.empty()) { app.pals[app.palIdx].name = n; saveSettings(); }
                renaming = false; ImGui::CloseCurrentPopup();
            }
            ImGui::Dummy(ImVec2(0, 2 * S));
        } else {
            if (popItem(I_PLUS, "Новая палитра")) { app.pals.push_back({"Палитра " + std::to_string(app.pals.size() + 1), {}}); app.palIdx = (int)app.pals.size() - 1; saveSettings(); popDone(); }
            if (popItem(I_PICKPEN, "Переименовать…")) { std::snprintf(nbuf, sizeof nbuf, "%s", app.pals[app.palIdx].name.c_str()); renaming = true; }
            if (popItem(I_IMPORT, "Импорт .gpl / .ase…")) { openFileDialog(12); ImGui::CloseCurrentPopup(); }
            tip("Палитры GIMP, Krita, Inkscape (.gpl) и Adobe (.ase).\nМожно и просто перетащить файл в окно.");
            if (popItem(I_FILEOUT, "Экспорт в .gpl…", nullptr, false, !app.palette().empty())) { openFileDialog(13); ImGui::CloseCurrentPopup(); }
            if (popItem(I_TRASH, "Удалить палитру", nullptr, false, app.pals.size() > 1)) { app.pals.erase(app.pals.begin() + app.palIdx); app.palIdx = std::max(0, app.palIdx - 1); saveSettings(); popDone(); }
        }
        ImGui::EndPopup();
    }
}

static void addToPalette(const float c[3]) {
    for (auto& p : app.palette()) if (std::fabs(p[0] - c[0]) + std::fabs(p[1] - c[1]) + std::fabs(p[2] - c[2]) < .004f) { showToast("Этот цвет уже в палитре"); return; }
    app.palette().push_back({c[0], c[1], c[2]});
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
    hueRing(dl, c, ri, R);

    float hr, hg, hb; ImGui::ColorConvertHSVtoRGB(h, 1, 1, hr, hg, hb);
    ImU32 hue = ImGui::ColorConvertFloat4ToU32(ImVec4(hr, hg, hb, 1));
    ImVec2 p0(c.x - q, c.y - q), p1(c.x + q, c.y + q);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32_WHITE, hue, hue, IM_COL32_WHITE);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32_BLACK, IM_COL32_BLACK);
    ImVec2 mk(c.x - q + sat * 2 * q, c.y + q - val * 2 * q);
    dl->AddCircle(mk, 6.5f * S, IM_COL32(0, 0, 0, 70), 0, 1.f * S);
    dl->AddCircle(mk, 5.5f * S, IM_COL32_WHITE, 0, 2 * S);
    float ha = -PI / 2 + h * 2 * PI, hm = (ri + R) / 2;
    ImVec2 hp(c.x + std::cos(ha) * hm, c.y + std::sin(ha) * hm);
    dl->AddCircleFilled(hp, (R - ri) / 2 - 1 * S, hue, 0);
    dl->AddCircle(hp, (R - ri) / 2, IM_COL32_WHITE, 0, 2.5f * S);
    dl->AddCircle(hp, (R - ri) / 2 + 1.5f * S, IM_COL32(0, 0, 0, 70), 0, 1.f);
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
    dl->AddCircleFilled(c2, r, col(app.color2), 0);
    dl->AddCircle(c2, r, P.edge, 0, 1.f);
    dl->AddCircleFilled(c1, r + 2 * S, P.card, 0);
    dl->AddCircleFilled(c1, r, col(app.color), 0);
    dl->AddCircle(c1, r, app.dark ? IM_COL32(255, 255, 255, 70) : P.edge, 0, 1.f);   // тёмный цвет на тёмной теме тоже виден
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
    dl->AddRectFilled(pb, ImVec2(pb.x + ih, pb.y + bh), lerpCol(P.fill, P.hv, hv), R_MD * S);
    drawIcon(dl, ImVec2(pb.x + ih / 2, pb.y + bh / 2), 16 * S, I_PLUS, P.ink);
    tip("Добавить текущий цвет в палитру");
    ImGui::Dummy(ImVec2(0, 1 * S));
    paletteHeader();
    if (app.palette().empty()) hint("Нажмите «+», чтобы сохранить цвет.");
    else swatchRow("pal", app.palette(), true);
    if (!app.recent.empty()) { caption("Недавние"); swatchRow("rec", app.recent, false); }
    grpEnd();
}

// кисти, их настройки и редактор кисти — в ui_brush.cpp
static int renameId = -1;
static char renameBuf[128];
static bool flagButton(const char* id, Icon ic, const char* label, bool on, float w, const char* help) {
    ImVec2 a = ImGui::GetCursorScreenPos();
    float h = 30 * S;
    bool pr = ImGui::InvisibleButton(id, ImVec2(w, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool hov = ImGui::IsItemHovered();
    float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26), o = anim(ImGui::GetItemID() + 3, on ? 1.f : 0.f, 22);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(lerpCol(P.fill, P.hv, hv), withA(P.ac, 1), o * .16f), R_MD * S);
    ImU32 c = lerpCol(P.ink, P.ac, o);
    float fs = ImGui::GetFontSize() * .9f;
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, label);
    float room = w - 27 * S;   // место под подпись: длинная чуть уменьшается, а не обрезается
    if (ts.x > room && room > 0) { fs *= std::max(.78f, room / ts.x); ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, label); }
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
        float sp = 4 * S, avail = ImGui::GetContentRegionAvail().x - 2 * sp;   // свойства слоя — в один ряд, ширина по подписи
        float fs = ImGui::GetFontSize() * .9f, nat[3];
        const char* names[3] = {"Прозрачность", "Обтравка", "Замок"};
        for (int k = 0; k < 3; ++k) nat[k] = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, names[k]).x + 30 * S;
        float k0 = avail / (nat[0] + nat[1] + nat[2]);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, sp));
        ImGui::BeginDisabled(A.folder);
        if (flagButton("lockA", I_ALPHA, names[0], A.lockA, nat[0] * k0, ("Закрепить прозрачность: краска ложится только на уже нарисованное.\nУдобно красить внутри линий и тени. " + std::string(comboHuman(app.binds["lLockA"]))).c_str())) { A.lockA = !A.lockA; cv.touched(); }
        ImGui::SameLine();
        if (flagButton("clip", I_CLIP, names[1], A.clip, nat[1] * k0, ("Обтравочная маска: слой виден только там, где нарисован слой ниже.\nТени и блики без выхода за край. " + std::string(comboHuman(app.binds["lClip"]))).c_str())) { A.clip = !A.clip; cv.touched(); }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (flagButton("lock", I_LOCK, names[2], A.locked, nat[2] * k0, "Закрыть слой от случайных изменений")) { A.locked = !A.locked; cv.touched(); }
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
            if (o > 0) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), withA(P.ac, .16f * o), R_MD * S);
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
            dl->AddRectFilled(ta, tb, IM_COL32_WHITE, R_SM * S);
            float cs = 8 * S;
            for (float y = ta.y; y < tb.y; y += cs) for (float x = ta.x; x < tb.x; x += cs)
                if (((int)((x - ta.x) / cs) + (int)((y - ta.y) / cs)) & 1) dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cs, tb.x), std::min(y + cs, tb.y)), IM_COL32(0xE7, 0xE7, 0xEB, 255));
            float sc = std::min(tw / cv.w, th / cv.h);
            float iw = cv.w * sc, ih = cv.h * sc;
            ImVec2 ia(ta.x + (tw - iw) / 2, ta.y + (th - ih) / 2);
            dl->AddImageRounded((ImTextureID)(intptr_t)cv.thumb(L), ia, ImVec2(ia.x + iw, ia.y + ih), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 5 * S);
            dl->AddRect(ta, tb, sel ? withA(P.ac, .8f) : P.edge, R_SM * S, 0, sel ? 1.5f * S : 1.f);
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
            if (hh > 0) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), withA(P.fill, hh), R_MD * S);
            tip(L.folder ? "Выбрать папку. Двойной клик — переименовать" : L.vec ? "Векторный слой: линии можно двигать и править («Правка линий», V).\nДвойной клик — переименовать, правая кнопка — меню" : "Выбрать слой. Двойной клик — переименовать, правая кнопка — меню");
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) { if (app.place.active) placeCommit(); cv.selectLayer(i); ImGui::OpenPopup("##laymenu"); }
            float badges = 0;
            if (L.locked) { badges += 18 * S; drawIcon(dl, ImVec2(pos.x + w - badges + 6 * S, pos.y + rowH / 2), 13 * S, I_LOCK, P.mut); }
            if (L.lockA) { badges += 18 * S; drawIcon(dl, ImVec2(pos.x + w - badges + 6 * S, pos.y + rowH / 2), 13 * S, I_ALPHA, P.mut); }
            if (L.vec) { badges += 18 * S; drawIcon(dl, ImVec2(pos.x + w - badges + 6 * S, pos.y + rowH / 2), 14 * S, I_VLAYER, P.ac); }
            dl->PushClipRect(ImVec2(nx, pos.y), ImVec2(pos.x + w - badges - 4 * S, pos.y + rowH), true);
            ImFont* lf = sel && g_bold ? g_bold : ImGui::GetFont();
            dl->AddText(lf, ImGui::GetFontSize(), ImVec2(nx, pos.y + (rowH - ImGui::GetFontSize()) / 2), dim ? P.mut : P.ink, L.name.c_str());
            dl->PopClipRect();
        }
        if (inDrag) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + rowH), withA(P.card, .6f), R_MD * S);   // то, что тянем, — бледнее
        if (ldrag && g_ldropT == i) {   // куда встанет
            float iy = g_ldropW == 0 ? pos.y - 1 * S : pos.y + rowH + 1 * S;
            float ix = pos.x + 30 * S + (g_ldropW == 1 && L.folder && L.open ? ind + 14 * S : ind);
            if (g_ldropW == 2) dl->AddRect(pos, ImVec2(pos.x + w, pos.y + rowH), P.ac, R_MD * S, 0, 2 * S);
            else {
                dl->AddLine(ImVec2(ix, iy), ImVec2(pos.x + w - 4 * S, iy), P.ac, 2.5f * S);
                dl->AddCircle(ImVec2(ix, iy), 3.5f * S, P.ac, 0, 2 * S);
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
            fg->AddRectFilled(a, b, withA(P.card, .92f), R_LG * S);
            fg->AddRect(a, b, withA(P.ac, .6f), R_LG * S, 0, 1.5f * S);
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
        if (hv > 0) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + 30 * S), withA(P.fill, hv), R_MD * S);
        drawIcon(dl, ImVec2(p.x + bw / 2, p.y + 15 * S), 17 * S, bs[k].ic, k == 6 ? lerpCol(P.ink, COLRGB(0xE5, 0x3B, 0x30), hv) : P.ink);
        tip(k == 0 ? (bs[k].tip + "\nПравая кнопка — векторный слой").c_str() : bs[k].tip.c_str());
        if (k == 0 && ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup("##addmenu");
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
    if (ImGui::BeginPopup("##addmenu")) {
        if (popItem(I_PLUS, "Обычный слой", comboHuman(app.binds["lNew"]))) { if (app.place.active) placeCommit(); cv.addLayer(); ImGui::CloseCurrentPopup(); }
        if (popItem(I_VLAYER, "Векторный слой (линии)", comboHuman(app.binds["lVec"]))) { runAction("lVec"); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("##laymenu")) {
        Layer& M = cv.active();
        if (popItem(I_PLUS, "Новый слой", comboHuman(app.binds["lNew"]))) { cv.addLayer(); ImGui::CloseCurrentPopup(); }
        if (popItem(I_VLAYER, "Новый векторный слой", comboHuman(app.binds["lVec"]))) { runAction("lVec"); ImGui::CloseCurrentPopup(); }
        popSep();
        if (popItem(I_COPY, "Дублировать", comboHuman(app.binds["lDup"]))) { cv.duplicateLayer(); ImGui::CloseCurrentPopup(); }
        if (M.vec && popItem(I_IMAGE, "Растеризовать", nullptr)) { runAction("lRaster"); ImGui::CloseCurrentPopup(); }
        if (!M.folder && popItem(I_MERGE, "Объединить с нижним", comboHuman(app.binds["lMerge"]), false, cv.ai > 0 && !cv.layers[cv.ai - 1]->vec)) { runAction("lMerge"); ImGui::CloseCurrentPopup(); }
        popSep();
        if (popItem(I_TRASH, M.folder ? "Удалить папку" : "Удалить слой")) { int rest = 0; for (auto& L : cv.layers) if (!L->folder) ++rest; if (rest > 1 || M.folder) cv.deleteLayer(); else showToast("Нужен хотя бы один слой"); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    grpEnd();
}

// Миникарта в правом нижнем углу: весь рисунок и рамка того, что видно на экране. Щелчок или перетаскивание — перейти.
static void minimap() {
    if (!app.showMap) return;
    Canvas& cv = app.cv;
    int nw, nh;
    GLuint tex = cv.navTex(nw, nh);
    WorkArea wa = workArea();
    float right = wa.x1 >= app.winW - 1 ? wa.x1 - 12 * S : wa.x1;
    {   // весь холст и так виден — карта не нужна
        bool all = true;
        float cs[4][2] = {{0, 0}, {(float)cv.w, 0}, {(float)cv.w, (float)cv.h}, {0, (float)cv.h}};
        for (auto& c : cs) { float sx, sy; toScreen(c[0], c[1], sx, sy); if (sx < wa.x0 || sx > wa.x1 || sy < wa.y0 || sy > wa.y1) all = false; }
        static bool held = false;
        if (all && !held) return;
        held = ImGui::IsMouseDown(0) && held;
    }
    static bool hovered = false;
    float maxW = 150 * S, maxH = 105 * S;
    float sc = std::min(maxW / nw, maxH / nh);
    float iw = nw * sc, ih = nh * sc, pad = 6 * S, barH = 24 * S;
    float W = iw + pad * 2, H = ih + pad * 2 + (hovered ? barH + pad : 0);
    ImGui::SetNextWindowPos(ImVec2(right - W, wa.y1 - 12 * S - H), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(hovered ? 1.f : .55f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_LG * S);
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
        float cx = (wa.x0 + wa.x1) * .5f, cy = (wa.y0 + wa.y1) * .5f, sx, sy;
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
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + barH), P.hv, R_MD * S);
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
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + zw, p.y + barH), P.hv, R_MD * S);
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
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + barH), P.hv, R_MD * S);
        float c = 4 * S; ImVec2 m(p.x + bw / 2, p.y + barH / 2);
        dl->AddLine(ImVec2(m.x - c, m.y - c), ImVec2(m.x + c, m.y + c), P.mut, 1.6f * S);
        dl->AddLine(ImVec2(m.x - c, m.y + c), ImVec2(m.x + c, m.y - c), P.mut, 1.6f * S);
        tip("Скрыть миникарту (вернуть — меню «Вид»)");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static std::map<std::string, float> g_headerY;
static std::string g_dragSec;
static bool g_panelShown = false, g_dragFromFloat = false;
static int g_dragEndFrame = -10;   // кадр, когда отпустили перетаскиваемый раздел (щелчок по заголовку после этого — не «свернуть»)

static void sectionHeader(ImDrawList* dl, ImVec2 pos, float fw, float hh, const char* title, bool collapsed, bool hov, bool ghost, const char* sub = nullptr) {
    if (ghost) {
        softShadow(pos, ImVec2(pos.x + fw, pos.y + hh), 10 * S, dl);
        dl->AddRectFilled(pos, ImVec2(pos.x + fw, pos.y + hh), P.card, R_LG * S);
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

// ---------------------------------------------------------------- история
// Список шагов: сверху — давнее, внизу — последнее. Щелчок — вернуться к этому шагу (дальнейшие можно вернуть обратно).
static Icon histIcon(const std::string& l) {
    static const std::pair<const char*, Icon> m[] = {{"Заливка", I_BUCKET}, {"Градиент", I_GRADIENT}, {"Пластика", I_LIQUIFY}, {"Вставка картинки", I_IMAGE},
        {"Трансформация", I_MOVE}, {"Искажение", I_WARP}, {"Коррекция цвета", I_ADJUST}, {"Размытие слоя", I_BLUR}, {"Резкость", I_SHARPEN}, {"Шум", I_NOISE},
        {"Новый слой", I_PLUS}, {"Дубль", I_COPY}, {"Удалить слой", I_TRASH}, {"Порядок слоёв", I_LAYERS}, {"Размер холста", I_CANVAS}, {"Открыто", I_FILE},
        {"Векторный слой", I_VLAYER}, {"Растеризовать", I_IMAGE}, {"Линия", I_VLAYER}, {"Ластик (линии)", I_ERASER}, {"Сдвиг линий", I_VECTOR},
        {"Толщина линий", I_VECTOR}, {"Цвет линий", I_PALETTE}, {"Удалить линии", I_TRASH}, {"Отразить слой", I_FLIP}, {"Очистить слой", I_TRASH}};
    for (auto& e : m) if (l == e.first) return e.second;
    for (auto& b : app.brushes) if (b.name == l) return brushKindIcon(b);
    return I_LAYERS;
}
static void historySection() {
    Canvas& cv = app.cv;
    grpBegin("hist");
    int nh = (int)cv.hist.size(), nr = (int)cv.redoS.size(), total = nh + nr + 1;   // +1 — «Начало»
    bool busy = cv.drawing || app.place.active || app.mode == M_GRAD || app.mode == M_LIQ || app.showBlur || app.showAdjust;
    float rowH = 28 * S, viewH = std::min(total, 8) * (rowH + ImGui::GetStyle().ItemSpacing.y);
    static int lastNh = -1, lastTotal = -1;
    ImGui::BeginChild("##histlist", ImVec2(0, viewH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float w = ImGui::GetContentRegionAvail().x;
    int jump = -1;
    bool follow = nh != lastNh || total != lastTotal;   // новый шаг или откат — текущая строка на виду
    lastNh = nh; lastTotal = total;
    for (int i = 0; i < total; ++i) {
        // i = 0 — начало; 1..nh — сделанные шаги; дальше — отменённые (их можно вернуть)
        const std::string* lab = nullptr;
        if (i >= 1 && i <= nh) lab = &cv.hist[i - 1].label;
        else if (i > nh) lab = &cv.redoS[nr - 1 - (i - nh - 1)].label;
        bool cur = i == nh, future = i > nh;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        bool pr = ImGui::InvisibleButton("h", ImVec2(w, rowH)) && !busy;
        bool hv = ImGui::IsItemHovered() && !busy;
        ImGui::PopID();
        if (cur) dl->AddRectFilled(a, ImVec2(a.x + w, a.y + rowH), withA(P.ac, .16f), R_MD * S);
        else if (hv) dl->AddRectFilled(a, ImVec2(a.x + w, a.y + rowH), P.fill, R_MD * S);
        ImU32 col = future ? withA(P.mut, .75f) : cur ? P.ac : P.ink;
        std::string text = i == 0 ? (cv.histTrimmed ? "Раньше (не хранится)" : "Начало") : (lab && !lab->empty() ? *lab : std::string("Изменение"));
        drawIcon(dl, ImVec2(a.x + 14 * S, a.y + rowH / 2), 15 * S, i == 0 ? I_FILE : histIcon(text), col);
        dl->PushClipRect(ImVec2(a.x + 28 * S, a.y), ImVec2(a.x + w - 6 * S, a.y + rowH), true);
        dl->AddText(ImVec2(a.x + 28 * S, a.y + (rowH - ImGui::GetFontSize()) / 2), col, text.c_str());
        dl->PopClipRect();
        if (cur && follow) ImGui::SetScrollHereY(.7f);
        if (pr) jump = i;
        if (hv) tip(future ? "Вернуть до этого шага" : i == nh ? "Сейчас здесь" : "Отменить до этого шага");
    }
    ImGui::EndChild();
    if (jump >= 0 && jump != nh) {   // откат или возврат сразу на много шагов
        if (app.place.active) placeCancel();
        while ((int)cv.hist.size() > jump && !cv.hist.empty()) cv.undo();
        while ((int)cv.hist.size() < jump && !cv.redoS.empty()) cv.redo();
    }
    if (busy) hint("Сначала закончите текущее действие.");
    else if (total == 1) hint("Здесь появятся ваши действия: мазки, заливки, слои…");
    grpEnd();
}

struct Sec { const char* id; const char* title; void (*fn)(); };
static const std::vector<Sec>& panelSecs() {
    static const std::vector<Sec> v = {{"color", "Цвет", colorSection}, {"mixer", "Смеситель", mixerSection}, {"brushes", "Кисти", brushesSection}, {"brush", "Свойства кисти", brushSection},
                                       {"layers", "Слои", layerSection}, {"ref", "Референс", refSection}, {"history", "История", historySection}};
    return v;
}
static std::string g_floatMenu;   // раздел, по заголовку которого щёлкнули правой кнопкой

// Меню заголовка раздела: отдельным окном / обратно в панель.
static void sectionMenu(const std::string& id, bool floating) {
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) { g_floatMenu = id; ImGui::OpenPopup("##secmenu"); }
    if (g_floatMenu != id) return;
    if (ImGui::BeginPopup("##secmenu")) {
        windowShadow();
        if (!floating && popItem(I_WINDOW, "Отдельным окном")) {
            ImVec2 m = ImGui::GetMousePos();
            app.panelFloat[id] = {std::max(80.f, (m.x - app.panelW * S - 40 * S)) / S, m.y / S};
            saveSettings(); ImGui::CloseCurrentPopup();
        }
        if (floating && popItem(I_DOCK, "Вернуть в панель")) { app.panelFloat.erase(id); saveSettings(); ImGui::CloseCurrentPopup(); }
        popSep();
        bool c = app.panelCollapsed[id];
        if (popItem(I_CHEVRON, c ? "Развернуть" : "Свернуть")) { app.panelCollapsed[id] = !c; saveSettings(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

// Разделы, вынесенные отдельными окнами поверх холста: таскать за заголовок, кнопка — обратно в панель.
static void floatingPanels() {
    if (app.zen) return;
    std::vector<std::string> back;
    for (auto& [id, pos] : app.panelFloat) {
        const Sec* sec = nullptr;
        for (auto& sc : panelSecs()) if (id == sc.id) sec = &sc;
        if (!sec) continue;
        float w = app.panelW * S, hh = 34 * S;
        ImVec2 p(std::clamp(pos[0] * S, 0.f, app.winW - 120 * S), std::clamp(pos[1] * S, app.titleH, app.winH - 60 * S));
        ImGui::SetNextWindowPos(p, ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, app.winH - p.y - 12 * S));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * S, 6 * S));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
        std::string wid = "##float_" + id;
        ImGui::Begin(wid.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav);
        windowShadow();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float fw = ImGui::GetContentRegionAvail().x;
        ImVec2 hp = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("fhdr", ImVec2(fw - 30 * S, hh));
        bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 2 * S)) {   // тянуть окно за заголовок; на панель — вернуть в неё
            ImVec2 d = ImGui::GetIO().MouseDelta;
            pos[0] += d.x / S; pos[1] += d.y / S;
            if (g_dragSec.empty()) { g_dragSec = id; g_dragFromFloat = true; }
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else if (ImGui::IsItemDeactivated() && ImGui::GetMouseDragDelta(0).x == 0 && ImGui::GetMouseDragDelta(0).y == 0) app.panelCollapsed[id] = !app.panelCollapsed[id];
        if (ImGui::IsItemDeactivated()) saveSettings();
        if (hov && g_dragSec.empty()) tip("Тяните — переставить окно, на боковую панель — вернуть в неё.\nЩелчок — свернуть. Правая кнопка — меню.");
        sectionMenu(id, true);
        bool collapsed = app.panelCollapsed[id];
        sectionHeader(dl, hp, fw - 30 * S, hh, sec->title, collapsed, hov, false);
        ImGui::SameLine(0, 4 * S);
        {   // кнопка «в панель»
            ImVec2 b = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("dock", ImVec2(26 * S, hh))) back.push_back(id);
            bool bh = ImGui::IsItemHovered();
            if (bh) dl->AddRectFilled(ImVec2(b.x, b.y + 4 * S), ImVec2(b.x + 26 * S, b.y + hh - 4 * S), P.fill, R_SM * S);
            drawIcon(dl, ImVec2(b.x + 13 * S, b.y + hh / 2), 15 * S, I_DOCK, bh ? P.ink : P.mut);
            if (bh) tip("Вернуть в панель");
        }
        if (!collapsed) { sec->fn(); ImGui::Dummy(ImVec2(0, 2 * S)); }
        ImGui::PopStyleVar();
        ImGui::End();
        ImGui::PopStyleVar(2);
    }
    for (auto& id : back) app.panelFloat.erase(id);
    if (!back.empty()) saveSettings();
}

// ---------------------------------------------------------------- перетаскивание разделов
// Раздел тянут за заголовок: по панели — показывается линия, куда он встанет; на холст — превью окна.
// Отпустили на панели — встаёт на место (в том числе отдельное окно возвращается в панель), на холсте — становится окном.
struct SecRow { std::string id; float y0, y1; };
static std::vector<SecRow> g_rows, g_rowsPrev;
static ImVec2 g_panelMin, g_panelMax;
static ImVec2 g_grab;
static std::map<std::string, float> g_contentH;

static const char* secTitle(const std::string& id) { for (auto& sc : panelSecs()) if (id == sc.id) return sc.title; return ""; }

// Перед каким разделом встанет перетаскиваемый ("" — в конец); noop — место то же.
static std::string dropTarget(float my, bool& noop) {
    std::string before;
    bool found = false;
    for (auto& r : g_rowsPrev) {
        if (r.id == g_dragSec) continue;
        if (my < (r.y0 + r.y1) * .5f) { before = r.id; found = true; break; }
    }
    noop = false;
    if (!g_dragFromFloat) {   // сразу за собой или перед собой — ничего не меняется
        for (size_t i = 0; i < g_rowsPrev.size(); ++i) if (g_rowsPrev[i].id == g_dragSec) {
            std::string next = i + 1 < g_rowsPrev.size() ? g_rowsPrev[i + 1].id : "";
            noop = found ? before == next : next.empty();
        }
    }
    return before;
}

static void sectionDragUpdate() {
    if (g_dragSec.empty()) return;
    app.uiAnimating = true;
    ImVec2 mp = ImGui::GetIO().MousePos;
    bool overPanel = g_panelShown && (app.panelSide == 1 ? mp.x >= g_panelMin.x - 24 * S : mp.x <= g_panelMax.x + 24 * S);   // по высоте не важно: выше первого — встанет первым, ниже — последним
    bool noop = false;
    std::string before = dropTarget(mp.y, noop);
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    float fw = g_panelShown ? g_panelMax.x - g_panelMin.x - 20 * S : app.panelW * S - 20 * S, hh = 34 * S;
    if (ImGui::IsMouseDown(0)) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        if (overPanel && !noop && !g_rowsPrev.empty()) {   // линия вставки
            float iy = g_rowsPrev.back().y1 + 2 * S;
            for (auto& r : g_rowsPrev) if (r.id == before) { iy = r.y0 - 4 * S; break; }
            float x0 = g_panelMin.x + 12 * S, x1 = g_panelMax.x - 12 * S;
            fg->AddLine(ImVec2(x0 + 4 * S, iy), ImVec2(x1, iy), P.ac, 2.5f * S);
            fg->AddCircleFilled(ImVec2(x0, iy), 4 * S, P.ac, 0);
        }
        if (!g_dragFromFloat) {
            if (overPanel) {   // заголовок под курсором, по ширине панели
                ImVec2 a(g_panelMin.x + 10 * S, mp.y - g_grab.y);
                softShadow(a, ImVec2(a.x + fw, a.y + hh), 10 * S, fg);
                fg->AddRectFilled(a, ImVec2(a.x + fw, a.y + hh), P.card, R_LG * S);
                fg->AddRect(a, ImVec2(a.x + fw, a.y + hh), withA(P.ac, .5f), R_LG * S, 0, 1.2f * S);
                sectionHeader(fg, ImVec2(a.x + 6 * S, a.y), fw - 12 * S, hh, secTitle(g_dragSec), true, false, false);
            } else {   // превью будущего окна в его настоящую величину
                float bodyH = std::clamp(g_contentH[g_dragSec], 60 * S, 260 * S);
                ImVec2 a(mp.x - g_grab.x, mp.y - g_grab.y), b(a.x + fw + 20 * S, a.y + hh + bodyH + 12 * S);
                softShadow(a, b, 14 * S, fg);
                fg->AddRectFilled(a, b, withA(P.pn, .94f), R_XL * S);
                dashRoundRect(fg, a, b, 14 * S, withA(P.ac, .85f), 1.6f * S, 8 * S, 6 * S);
                sectionHeader(fg, ImVec2(a.x + 10 * S, a.y + 6 * S), fw, hh, secTitle(g_dragSec), true, false, false);
                ImVec2 ca(a.x + 10 * S, a.y + hh + 6 * S), cb(b.x - 10 * S, b.y - 8 * S);
                fg->AddRectFilled(ca, cb, withA(P.card, .9f), R_LG * S);
                const char* t = "Отпустите — отдельным окном";
                ImVec2 ts = ImGui::CalcTextSize(t);
                fg->AddText(ImVec2((ca.x + cb.x - ts.x) * .5f, (ca.y + cb.y - ts.y) * .5f), P.ac, t);
            }
        }
        if (overPanel) {   // у краёв панели — прокрутка
            ImGuiWindow* pw = ImGui::FindWindowByName("##panel");
            if (pw) {
                float edge = 40 * S;
                if (mp.y < g_panelMin.y + edge) ImGui::SetScrollY(pw, std::max(0.f, pw->Scroll.y - 14 * S));
                else if (mp.y > g_panelMax.y - edge) ImGui::SetScrollY(pw, std::min(pw->ScrollMax.y, pw->Scroll.y + 14 * S));
            }
        }
        return;
    }
    // отпустили
    std::string id = g_dragSec;
    g_dragSec.clear();
    g_dragEndFrame = ImGui::GetFrameCount();
    if (overPanel) {
        if (!noop) {
            auto& order = app.panelOrder;
            order.erase(std::remove(order.begin(), order.end(), id), order.end());
            auto it = before.empty() ? order.end() : std::find(order.begin(), order.end(), before);
            order.insert(it, id);
        }
        app.panelFloat.erase(id);
    } else if (!g_dragFromFloat) {
        float W = app.panelW * S;
        float x = std::clamp(mp.x - g_grab.x, 0.f, app.winW - W), y = std::clamp(mp.y - g_grab.y, app.titleH, app.winH - 80 * S);
        app.panelFloat[id] = {x / S, y / S};
    }
    saveSettings();
}

static void panel() {
    float w = app.panelW * S, top = app.titleH + 12 * S;
    bool leftSide = app.panelSide == 0;
    ImGui::SetNextWindowPos(ImVec2(leftSide ? 12 * S : app.winW - 12 * S, top), ImGuiCond_Always, ImVec2(leftSide ? 0.f : 1.f, 0));
    ImGui::SetNextWindowSize(ImVec2(w, app.winH - top - 12 * S), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * S, 8 * S));
    ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    windowShadow();
    g_panelShown = true;
    g_panelMin = ImGui::GetWindowPos();
    g_panelMax = ImVec2(g_panelMin.x + ImGui::GetWindowWidth(), g_panelMin.y + ImGui::GetWindowHeight());
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
    const auto& secs = panelSecs();
    auto& order = app.panelOrder;
    order.erase(std::remove(order.begin(), order.end(), std::string("pen")), order.end());   // перо — в настройках, не дублируем
    float hh = 34 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float fw = ImGui::GetContentRegionAvail().x;
    g_rows.clear();
    for (size_t k = 0; k < order.size(); ++k) {
        const Sec* sec = nullptr;
        for (auto& sc : secs) if (order[k] == sc.id) sec = &sc;
        if (!sec || app.panelFloat.count(sec->id)) continue;   // вынесен отдельным окном
        ImGui::PushID(sec->id);
        bool collapsed = app.panelCollapsed[sec->id];
        bool lifted = g_dragSec == sec->id && !g_dragFromFloat;
        ImVec2 pos = ImGui::GetCursorScreenPos();
        g_headerY[sec->id] = pos.y;
        ImGui::InvisibleButton("hdr", ImVec2(fw, hh));
        bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
        if (act && g_dragSec.empty() && ImGui::IsMouseDragging(0, 5 * S)) {
            g_dragSec = sec->id; g_dragFromFloat = false;
            ImVec2 c = ImGui::GetIO().MouseClickedPos[0];
            g_grab = ImVec2(c.x - pos.x + 10 * S, c.y - pos.y);
        }
        if (ImGui::IsItemDeactivated() && g_dragSec.empty() && !lifted && ImGui::GetFrameCount() - g_dragEndFrame > 2) { app.panelCollapsed[sec->id] = !collapsed; saveSettings(); }
        if (g_dragSec.empty()) tip("Щелчок — свернуть или развернуть.\nПотяните вверх или вниз — переставить,\nна холст — отдельным окном. Правая кнопка — меню.");
        if (hov && g_dragSec.empty()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        sectionMenu(sec->id, false);
        {
            std::string sid = sec->id, tool = curTool();
            const char* title = sec->title;
            const char* sub = nullptr;
            if (sid == "brush") {
                if (tool == "fill") title = "Заливка";
                else if (tool == "select") title = "Выделение";
                else if (tool == "gradient") title = "Градиент";
                else if (tool == "liquify") title = "Пластика";
                else if (tool == "vecEdit") title = "Правка линий";
                else { title = app.brushes[app.cur].name.c_str(); sub = "настройки"; }
            }
            sectionHeader(dl, pos, fw, hh, title, collapsed, hov && g_dragSec.empty(), false, sub);
        }
        // раскрытие и сворачивание — плавно: содержимое показывается в растущей по высоте «шторке»
        float open = anim(ImGui::GetID("##open"), collapsed ? 0.f : 1.f, 18);
        if (open > 0) {
            float y0 = ImGui::GetCursorScreenPos().y;
            bool partial = open < 1;
            float ch = g_contentH[sec->id];
            if (partial) ImGui::PushClipRect(ImVec2(pos.x - 4 * S, y0), ImVec2(pos.x + fw + 4 * S, y0 + ch * open), true);
            sec->fn();
            float hNow = ImGui::GetCursorScreenPos().y - y0;
            if (partial) {
                ImGui::PopClipRect();
                ImGui::SetCursorScreenPos(ImVec2(pos.x, y0 + std::min(hNow, ch) * open));
                ImGui::Dummy(ImVec2(0, 0));
            }
            if (!partial || ch == 0) g_contentH[sec->id] = hNow;
        }
        float y1 = ImGui::GetCursorScreenPos().y;
        if (lifted) {   // поднятый раздел на старом месте — приглушён
            dl->AddRectFilled(ImVec2(pos.x - 4 * S, pos.y), ImVec2(pos.x + fw + 4 * S, y1), withA(P.pn, .72f), R_LG * S);
            dashRoundRect(dl, ImVec2(pos.x - 2 * S, pos.y + S), ImVec2(pos.x + fw + 2 * S, std::max(pos.y + hh, y1 - S)), 10 * S, withA(P.mut, .5f), 1.2f * S, 6 * S, 5 * S);
        }
        g_rows.push_back({sec->id, pos.y, y1});
        ImGui::Dummy(ImVec2(0, 6 * S));
        ImGui::PopID();
    }
    g_rowsPrev = g_rows;
    ImGui::PopStyleVar();
    // ширина панели: тянуть за внутренний край (к холсту)
    {
        ImVec2 wp = ImGui::GetWindowPos();
        float wh = ImGui::GetWindowHeight();
        float ex = leftSide ? wp.x + ImGui::GetWindowWidth() : wp.x;
        ImGui::SetCursorScreenPos(ImVec2(ex - 4 * S, wp.y + 14 * S));
        ImGui::PushClipRect(ImVec2(ex - 6 * S, wp.y), ImVec2(ex + 6 * S, wp.y + wh), false);
        ImGui::InvisibleButton("##resize", ImVec2(9 * S, wh - 28 * S));
        bool hv = ImGui::IsItemHovered(), ac = ImGui::IsItemActive();
        if (hv || ac) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            ImGui::GetForegroundDrawList()->AddLine(ImVec2(ex, wp.y + 16 * S), ImVec2(ex, wp.y + wh - 16 * S), ac ? P.ac : P.mut, 2 * S);
        }
        if (ac) {
            float mx = ImGui::GetIO().MousePos.x;
            float nw = (leftSide ? mx - 12 * S : app.winW - 12 * S - mx) / S;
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
    WorkArea wa = workArea();
    ImGui::SetNextWindowPos(ImVec2((wa.x0 + wa.x1) * .5f, wa.y1 - 52 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 4 * S));
    ImGui::Begin("##selbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    windowShadow();
    struct B { const char* label; const char* act; Icon ic; };
    static const B bs[] = {{"Снять", "selNone", I_SELNONE}, {"Инверсия", "selInvert", I_SWAP}, {"Трансформ", "transform", I_MOVE}, {"Очистить", "lClear", I_TRASH}};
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
                  app.v.f ? (app.v.fy ? " ↔↕" : " ↔") : app.v.fy ? " ↕" : "", app.cv.w, app.cv.h, app.penIn ? app.penP : 0.f);
    WorkArea wa = workArea();
    ImGui::SetNextWindowPos(ImVec2((wa.x0 + wa.x1) * .5f, wa.y1 - 12 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 6 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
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
// Диалог в едином стиле программы: крупный заголовок, крестик, тянется за шапку, по центру холста.
static bool beginDialog(const char* title, bool* open, float w) {
    WorkArea wa = workArea();
    float maxH = app.winH - app.titleH - 24 * S;   // выше окна программы не бывает: лишнее прокручивается
    ImGui::SetNextWindowSize(ImVec2(w * S, 0), ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(w * S, 0), ImVec2(w * S, maxH));
    ImGui::SetNextWindowPos(ImVec2((wa.x0 + wa.x1) * .5f, (wa.y0 + wa.y1) * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * S, 16 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6 * S);
    bool r = ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                              ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar(3);
    {   // не даём уехать за края окна программы
        ImVec2 p = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
        ImVec2 q(std::clamp(p.x, 0.f, std::max(0.f, app.winW - sz.x)), std::clamp(p.y, app.titleH, std::max(app.titleH, app.winH - sz.y)));
        if (q.x != p.x || q.y != p.y) ImGui::SetWindowPos(q);
    }
    if (!r) return false;
    windowShadow();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    float W = ImGui::GetWindowWidth(), cb = 30 * S, hh = 30 * S;
    ImVec2 c0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##dlgdrag", ImVec2(std::max(1.f, W - 40 * S - cb - 8 * S), hh));   // шапка: потянуть — подвинуть окно
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 1)) {
        ImVec2 d = ImGui::GetIO().MouseDelta;
        ImGui::SetWindowPos(ImVec2(wp.x + d.x, std::max(app.titleH, wp.y + d.y)));
    }
    ImFont* f = g_bold ? g_bold : ImGui::GetFont();
    float fs = ImGui::GetFontSize() * 1.2f;
    dl->AddText(f, fs, ImVec2(c0.x, c0.y + (hh - fs) * .5f), P.ink, title);
    ImVec2 a(wp.x + W - cb - 12 * S, wp.y + 12 * S);
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##dlgclose", ImVec2(cb, cb))) *open = false;
    if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + cb, a.y + cb), P.hv, R_MD * S);
    float rr = 5.5f * S; ImVec2 c(a.x + cb / 2, a.y + cb / 2);
    dl->AddLine(ImVec2(c.x - rr, c.y - rr), ImVec2(c.x + rr, c.y + rr), P.ink, 1.6f * S);
    dl->AddLine(ImVec2(c.x - rr, c.y + rr), ImVec2(c.x + rr, c.y - rr), P.ink, 1.6f * S);
    tip("Закрыть (Esc)");
    ImGui::SetCursorScreenPos(ImVec2(c0.x, c0.y + hh + 8 * S));
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) *open = false;
    return true;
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
    dl->AddRectFilled(a, ImVec2(a.x + size.x, a.y + size.y), bg, R_LG * S);
    ImU32 fg = primary ? IM_COL32_WHITE : P.ink;
    ImVec2 ts = ImGui::CalcTextSize(label);
    float iw = ic != I_NONE ? 26 * S : 0, x = std::max(a.x + 8 * S, a.x + (size.x - ts.x - iw) / 2);   // длинная подпись — не левее края кнопки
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
    const float maxH = app.winH - app.titleH - 24 * S;   // низкое окно — содержимое прокручивается, окно за край не выходит
    ImGui::SetNextWindowSize(ImVec2(W, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(W, maxH));
    ImGui::SetNextWindowPos(dialogCenter(W, std::min(maxH, 560 * S)), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, 18 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    bool vis = ImGui::Begin(start ? "##start" : "##file", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    {   // держать целиком в окне программы, ниже строки заголовка
        ImVec2 p = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize(), q = p;
        q.y = std::clamp(q.y, app.titleH + 12 * S, std::max(app.titleH + 12 * S, app.winH - 12 * S - sz.y));
        q.x = std::clamp(q.x, 12 * S, std::max(12 * S, app.winW - 12 * S - sz.x));
        if (q.x != p.x || q.y != p.y) ImGui::SetWindowPos(q);
    }
    if (vis) windowShadow();
    ImGui::PopStyleVar(2);
    if (!vis) { ImGui::End(); return; }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // шапка
    ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.3f);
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
        if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + cb, a.y + cb), P.hv, R_MD * S);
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
        dl->AddRectFilled(a, ImVec2(a.x + bw, a.y + bh), withA(P.ac, .12f), R_LG * S);
        dl->AddRect(a, ImVec2(a.x + bw, a.y + bh), withA(P.ac, .6f), R_LG * S);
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
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, R_LG * S);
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
            dl->AddRectFilled(a, ImVec2(a.x + bw, a.y + bh), hov ? P.hv : P.pn, R_MD * S);
            dl->AddRect(a, ImVec2(a.x + bw, a.y + bh), on ? P.ac : P.edge, R_MD * S, 0, on ? 1.6f * S : 1.f);
            ImVec2 ts = ImGui::CalcTextSize(pr[i].n);
            dl->AddText(ImVec2(a.x + (bw - ts.x) / 2, a.y + (bh - ts.y) / 2), on ? P.ac : P.ink, pr[i].n);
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
                if (ImGui::IsItemHovered()) d2->AddRectFilled(a, ImVec2(a.x + rw, a.y + rh), P.hv, R_MD * S);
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
        float full = W - pad * 2, bh = 40 * S, g = 8 * S;   // два ровных ряда, подписи целиком
        float b3 = (full - 2 * g) / 3, b2 = (full - g) / 2;
        if (iconTextButton("save", I_SAVE, "Сохранить", ImVec2(b3, bh))) { saveProject(false); app.showFile = false; }
        tip(withKey("Сохранить проект .molbert со слоями", "save").c_str());
        ImGui::SameLine(0, g);
        if (iconTextButton("saveas", I_SAVE, "Сохранить как…", ImVec2(b3, bh))) { saveProject(true); app.showFile = false; }
        tip("Сохранить как новый файл");
        ImGui::SameLine(0, g);
        if (iconTextButton("exp", I_EXPORT, "Экспорт…", ImVec2(b3, bh))) { app.showExport = true; app.showFile = false; }
        tip("PNG, JPEG, BMP, TGA, PSD со слоями");
        if (iconTextButton("imp", I_IMAGE, "Картинку слоем…", ImVec2(b2, bh))) { openFileDialog(1); app.showFile = false; }
        tip("Добавить картинку новым слоем. Можно просто перетащить файл в окно или вставить Ctrl+V.");
        ImGui::SameLine(0, g);
        if (iconTextButton("tl", I_VIDEO, "Таймлапс…", ImVec2(b2, bh))) { exportTimelapse(); app.showFile = false; }
        tip("Видео процесса рисования (MP4 или AVI — в настройках). Записывается само, пока вы рисуете, и хранится в файле .molbert.");
    } else {
        ImGui::Dummy(ImVec2(0, 2 * S));
        mutedWrapped("Позже это окно открывается кнопкой «Файл» слева или Ctrl+N.");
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
        dl->AddCircleFilled(ImVec2(p.x + r, p.y + r), r, withA(P.ac, .15f), 0);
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
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);   // у невыбранных кружков видна граница
    ImGui::PushStyleColor(ImGuiCol_Border, V(app.dark ? IM_COL32(255, 255, 255, 60) : IM_COL32(0, 0, 0, 45)));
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
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 4 * S));
    if (app.exportFmt == 1) {
        float q = (float)app.jpgQ;
        if (slider("Качество", &q, 40, 100, "%.0f", q, "Выше — чётче и тяжелее файл. 90 — хороший баланс.")) app.jpgQ = (int)std::lround(q);
    }
    if (app.exportFmt == 0 || app.exportFmt == 3 || app.exportFmt == 4) toggle("Белый фон вместо прозрачного", &app.exportBg, "Прозрачные места станут белыми");
    ImGui::TextDisabled("%d × %d пикселей, видимые слои", app.cv.w, app.cv.h);
    ImGui::Dummy(ImVec2(0, 4 * S));
    if (pushButton("Экспортировать…", ImGui::GetContentRegionAvail().x, I_EXPORT, true)) { openFileDialog(3); app.showExport = false; saveSettings(); }
    ImGui::End();
}

// окно настроек — в ui_settings.cpp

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
    dl->AddCircleFilled(ImVec2(m.x, m.y + 2 * S), rr, IM_COL32(0, 0, 0, hot ? 45 : 22), 0);
    dl->AddCircleFilled(m, rr, fill, 0);
    dl->AddCircle(m, rr, hot ? P.ac : P.edge, 0, hot ? 2.5f * S : 1.f);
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
    dl->AddCircleFilled(c, cr, cardBg(), 0);
    dl->AddCircle(c, cr, P.edge, 0, 1.f);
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
    hueRing(dl, c, ri, ro);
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
    dl->AddCircle(m, 6 * S, v > .6f && s < .45f ? IM_COL32_BLACK : IM_COL32_WHITE, 0, 2 * S);
    float ha = -PI / 2 + h * 2 * PI, hm = (ri + ro) / 2;
    ImVec2 hp(c.x + std::cos(ha) * hm, c.y + std::sin(ha) * hm);
    dl->AddCircle(hp, (ro - ri) / 2 + 1 * S, IM_COL32_WHITE, 0, 2.5f * S);
    dl->AddCircle(hp, (ro - ri) / 2 + 2.5f * S, IM_COL32(0, 0, 0, 120), 0, 1.f);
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

// Края искажённой картинки на экране (по 24 точки на сторону) — для рамки и проверки «внутри».
static std::vector<ImVec2> warpOutline() {
    std::vector<ImVec2> o;
    const int K = 24;
    auto add = [&](float u, float v) { float x, y; placeMap(u, v, x, y); ImVec2 q; toScreen(x, y, q.x, q.y); o.push_back(q); };
    for (int i = 0; i < K; ++i) add(i / (float)K, 0);
    for (int i = 0; i < K; ++i) add(1, i / (float)K);
    for (int i = K; i > 0; --i) add(i / (float)K, 1);
    for (int i = K; i > 0; --i) add(0, i / (float)K);
    return o;
}

static ImVec2 warpPt(int k) { Place& p = app.place; ImVec2 q; toScreen(p.wp[k * 2], p.wp[k * 2 + 1], q.x, q.y); return q; }

int placeHit(float x, float y) {
    if (!app.place.active) return 0;
    Place& pl = app.place;
    if (pl.warp) {
        int n = (int)pl.wp.size() / 2, best = -1; float bd = 12 * S;
        for (int k = 0; k < n; ++k) { ImVec2 q = warpPt(k); float d = std::hypot(x - q.x, y - q.y); if (d < bd) { bd = d; best = k; } }
        if (best >= 0) return 10 + best;
        auto o = warpOutline();   // чётность пересечений: внутри ли
        bool in = false;
        for (size_t i = 0, j = o.size() - 1; i < o.size(); j = i++)
            if ((o[i].y > y) != (o[j].y > y) && x < (o[j].x - o[i].x) * (y - o[i].y) / (o[j].y - o[i].y) + o[i].x) in = !in;
        return in ? 1 : 0;
    }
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
    if (app.cv.symRad) { h = scr(app.cv.symCx, app.cv.symCy); return std::hypot(x - h.x, y - h.y) < 12 * S; }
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
    if (app.pxGrid && app.v.z >= 6) {   // сетка пикселей при сильном увеличении
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        float sc[4][2] = {{0, 0}, {(float)app.winW, 0}, {(float)app.winW, (float)app.winH}, {0, (float)app.winH}};
        for (auto& c : sc) { float px, py; toDoc(c[0], c[1], px, py); x0 = std::min(x0, px); y0 = std::min(y0, py); x1 = std::max(x1, px); y1 = std::max(y1, py); }
        int ix0 = std::max(0, (int)std::floor(x0)), iy0 = std::max(0, (int)std::floor(y0)), ix1 = std::min(cv.w, (int)std::ceil(x1)), iy1 = std::min(cv.h, (int)std::ceil(y1));
        float k = std::clamp((app.v.z - 6) / 6, 0.f, 1.f);   // проявляется плавно
        ImU32 gc = app.dark ? IM_COL32(255, 255, 255, (int)(18 + 22 * k)) : IM_COL32(0, 0, 0, (int)(14 + 20 * k));
        if (ix1 - ix0 < 1500 && iy1 - iy0 < 1500) {
            for (int x = ix0; x <= ix1; ++x) dl->AddLine(scr((float)x, (float)iy0), scr((float)x, (float)iy1), gc, 1.f);
            for (int y = iy0; y <= iy1; ++y) dl->AddLine(scr((float)ix0, (float)y), scr((float)ix1, (float)y), gc, 1.f);
        }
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
        for (int i = 0; i < std::min(app.persp, 2); ++i) {
            ImVec2 v = scr(app.vp[i][0], app.vp[i][1]);
            bool hot = app.vpDrag == i || (app.mode == M_NONE && vpHit(app.hx, app.hy) == i);
            dl->AddCircleFilled(v, (hot ? 9.f : 7.f) * S, IM_COL32_WHITE, 0);
            dl->AddCircle(v, (hot ? 9.f : 7.f) * S, (cols[i] & 0x00FFFFFF) | 0xFF000000, 0, 2 * S);
            dl->AddCircleFilled(v, 2 * S, (cols[i] & 0x00FFFFFF) | 0xFF000000);
        }
    }
    if (cv.symRad) {   // лучи от центра до края холста и кружок центра
        ImVec2 c = scr(cv.symCx, cv.symCy);
        float R = std::hypot(std::max(cv.symCx, W - cv.symCx), std::max(cv.symCy, H - cv.symCy));
        ImVec2 q[4] = {scr(0, 0), scr(W, 0), scr(W, H), scr(0, H)};   // только в пределах холста
        dl->PushClipRect(ImVec2(std::min({q[0].x, q[1].x, q[2].x, q[3].x}), std::min({q[0].y, q[1].y, q[2].y, q[3].y})),
                         ImVec2(std::max({q[0].x, q[1].x, q[2].x, q[3].x}), std::max({q[0].y, q[1].y, q[2].y, q[3].y})), true);
        for (int k = 0; k < cv.symRad; ++k) {
            float t = k * 6.2831853f / cv.symRad - 1.5707963f;
            dashLine(dl, scr(cv.symCx + std::cos(t) * 14 / app.v.z, cv.symCy + std::sin(t) * 14 / app.v.z), scr(cv.symCx + std::cos(t) * R, cv.symCy + std::sin(t) * R), withA(P.ac, .3f), withA(P.ac, .8f), 1.5f * S, 6 * S);
        }
        dl->PopClipRect();
        bool hot = app.mode == M_SYM || (app.mode == M_NONE && symHit(app.hx, app.hy));
        dl->AddCircleFilled(c, (hot ? 9.f : 7.f) * S, IM_COL32_WHITE, 0);
        dl->AddCircle(c, (hot ? 9.f : 7.f) * S, P.ac, 0, 2 * S);
        dl->AddCircleFilled(c, 2 * S, P.ac);
    }
    for (int ax = 0; ax < 2 && !cv.symRad; ++ax) {
        ImVec2 h;
        if (!symHandle(ax, h)) continue;
        ImVec2 a = ax == 0 ? scr(cv.symCx, 0) : scr(0, cv.symCy), b = ax == 0 ? scr(cv.symCx, H) : scr(W, cv.symCy);
        dashLine(dl, a, b, withA(P.ac, .35f), P.ac, 1.5f * S, 6 * S);
        dl->AddLine(h, a, P.ac, 1.5f * S);
        dl->AddCircleFilled(h, 7 * S, IM_COL32_WHITE, 0);
        dl->AddCircle(h, 7 * S, P.ac, 0, 2 * S);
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
        for (ImVec2 q : {ga, gb}) { dl->AddCircleFilled(q, 6 * S, IM_COL32_WHITE, 0); dl->AddCircle(q, 6 * S, P.ac, 0, 2 * S); }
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

static void drawWarp(ImDrawList* bg) {
    Place& p = app.place;
    const int N = 24;   // картинка на экране — мелкими четырёхугольниками
    std::vector<ImVec2> g((N + 1) * (N + 1));
    for (int j = 0; j <= N; ++j) for (int i = 0; i <= N; ++i) { float x, y; placeMap(i / (float)N, j / (float)N, x, y); toScreen(x, y, g[j * (N + 1) + i].x, g[j * (N + 1) + i].y); }
    for (int j = 0; j < N; ++j) for (int i = 0; i < N; ++i) {
        float u0 = i / (float)N, u1 = (i + 1) / (float)N, v0 = j / (float)N, v1 = (j + 1) / (float)N;
        if (p.flip) { u0 = 1 - u0; u1 = 1 - u1; }
        if (p.flipV) { v0 = 1 - v0; v1 = 1 - v1; }
        int a = j * (N + 1) + i;
        bg->AddImageQuad((ImTextureID)(intptr_t)p.tex, g[a], g[a + 1], g[a + N + 2], g[a + N + 1], ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1), ImVec2(u0, v1));
    }
    auto o = warpOutline();
    for (size_t i = 0; i < o.size(); ++i) { bg->AddLine(o[i], o[(i + 1) % o.size()], IM_COL32_WHITE, 2.5f * S); bg->AddLine(o[i], o[(i + 1) % o.size()], P.ac, 1.2f * S); }
    int hot = app.mode == M_PLACE ? p.drag : placeHit(app.hx, app.hy);
    int n = (int)p.wp.size() / 2;
    if (p.warp == 2) {   // сетка: линии между точками — видно, какая точка за что тянет
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
            if (i < 3) bg->AddLine(warpPt(j * 4 + i), warpPt(j * 4 + i + 1), withA(P.ac, .45f), 1 * S);
            if (j < 3) bg->AddLine(warpPt(j * 4 + i), warpPt((j + 1) * 4 + i), withA(P.ac, .45f), 1 * S);
        }
    }
    for (int k = 0; k < n; ++k) {
        bool corner = p.warp == 1 || k == 0 || k == 3 || k == 12 || k == 15;
        float r = ((hot == 10 + k) ? 7.f : corner ? 5.5f : 4.5f) * S;
        ImVec2 q = warpPt(k);
        bg->AddCircleFilled(q, r + 1.5f * S, P.ac, 0);
        bg->AddCircleFilled(q, r, corner ? IM_COL32_WHITE : withA(IM_COL32_WHITE, .85f), 0);
    }
    if (hot >= 10) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    else if (hot == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
}

static void drawPlace() {
    Place& p = app.place;
    if (!p.active) return;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();   // под панелями, но над холстом
    if (p.warp) drawWarp(bg);
    ImVec2 c[4]; placeCorners(c);
    if (!p.warp) {
    ImVec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    if (p.flip) { std::swap(uv[0], uv[1]); std::swap(uv[2], uv[3]); }
    if (p.flipV) { std::swap(uv[0], uv[3]); std::swap(uv[1], uv[2]); }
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
        bg->AddCircleFilled(rh, r + 1.5f * S, P.ac, 0);
        bg->AddCircleFilled(rh, r, IM_COL32_WHITE, 0);
    }
    for (int i = 0; i < 4; ++i) {
        float r = (hot == 2 + i ? 7.f : 5.5f) * S;
        bg->AddCircleFilled(c[i], r + 1.5f * S, P.ac, 0);
        bg->AddCircleFilled(c[i], r, IM_COL32_WHITE, 0);
    }
    if (hot == 6) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    else if (hot >= 2) ImGui::SetMouseCursor((hot == 2 || hot == 4) ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
    else if (hot == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
    }

    // панель действий внизу: по центру холста (между инструментами и боковой панелью), в три ровных ряда
    WorkArea wa = workArea();
    float BW = std::clamp(wa.x1 - wa.x0 - 32 * S, 420 * S, 560 * S);
    ImGui::SetNextWindowPos(ImVec2((wa.x0 + wa.x1) * .5f, wa.y1 - 52 * S), ImGuiCond_Always, ImVec2(.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * S, 10 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 8 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    ImGui::Begin("##placebar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    windowShadow();
    float bh = 34 * S;
    {   // подсказка-состояние сверху, по центру
        char info[96];
        if (!p.warp) std::snprintf(info, sizeof info, "%d × %d  ·  %d%%  ·  %d°", (int)std::lround(p.w * p.sc), (int)std::lround(p.h * p.sc), (int)std::lround(p.sc * 100),
                                   (int)std::lround(std::remainder(p.rot, 6.2831853f) * 57.29578f));
        else std::snprintf(info, sizeof info, "%s", p.warp == 1 ? "Тяните любой угол — картинка ляжет в перспективу" : "Тяните точки — картинка изгибается плавно");
        float x0 = ImGui::GetCursorPosX();
        ImGui::SetCursorPosX(x0 + (BW - ImGui::CalcTextSize(info).x) / 2);
        ImGui::TextDisabled("%s", info);
    }
    {   // режим рамки
        static const char* modes[3] = {"Свободно", "Перспектива", "Сетка"};
        static const char* mtips[3] = {"Двигать, менять размер, поворачивать.\nВозврат сюда убирает искажение.",
                                       "Каждый угол тянется отдельно — картинка ложится в перспективу (стена, экран, коробка)",
                                       "16 точек изгибают картинку плавно, как ткань: углы — на краю, остальные тянут, как магниты"};
        int m = p.warp;
        if (segmentedEx("pmode", modes, nullptr, mtips, 3, &m, BW)) placeSetWarp(m);
    }
    {   // кнопки — на всю ширину; отражения — квадратные значки
        int n = p.warp ? 3 : 4;
        float gap = 6 * S, sq = bh, w = (BW - gap * (n + 1) - sq * 2) / n;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, 0));
        if (!p.warp) {
            if (iconTextButton("pfit", I_FIT, "Вписать", ImVec2(w, bh))) placeFitCanvas();
            tip("Растянуть по размеру холста");
            ImGui::SameLine();
            if (iconTextButton("p100", I_NONE, "100%", ImVec2(w, bh))) p.sc = 1;
            tip("Исходный размер картинки");
        } else {
            if (iconTextButton("preset", I_ROTL, "Сброс", ImVec2(w, bh))) { int m = p.warp; p.warp = 0; p.wp.clear(); placeSetWarp(m); }
            tip("Убрать искажение, оставить режим");
        }
        ImGui::SameLine();
        auto flipBtn = [&](const char* id, Icon ic, bool on, const char* help) {
            ImVec2 q = ImGui::GetCursorScreenPos();
            bool pr = ImGui::InvisibleButton(id, ImVec2(sq, bh));
            float hv = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(q, ImVec2(q.x + sq, q.y + bh), on ? withA(P.ac, .18f) : lerpCol(P.fill, P.hv, hv), R_LG * S);
            drawIcon(dl, ImVec2(q.x + sq / 2, q.y + bh / 2), 18 * S, ic, on ? P.ac : P.ink);
            tip(help);
            return pr;
        };
        if (flipBtn("pflip", I_FLIP, p.flip, "Отразить слева направо")) p.flip = !p.flip;
        ImGui::SameLine();
        if (flipBtn("pflipv", I_FLIPV, p.flipV, "Отразить сверху вниз")) p.flipV = !p.flipV;
        ImGui::SameLine();
        if (iconTextButton("pcancel", I_NONE, "Отмена", ImVec2(w, bh))) placeCancel();
        tip("Esc");
        ImGui::SameLine();
        if (iconTextButton("pok", I_NONE, "Применить", ImVec2(w, bh), true)) placeCommit();
        tip("Enter или щелчок мимо картинки");
        ImGui::PopStyleVar();
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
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
    // помощники: тонкий прицел и значок инструмента рядом — видно, что сейчас сделает щелчок
    auto cross = [&] {
        fg->AddLine(ImVec2(x - 7, y), ImVec2(x + 7, y), IM_COL32(255, 255, 255, 220), 3);
        fg->AddLine(ImVec2(x, y - 7), ImVec2(x, y + 7), IM_COL32(255, 255, 255, 220), 3);
        fg->AddLine(ImVec2(x - 6, y), ImVec2(x + 6, y), IM_COL32(0, 0, 0, 200), 1);
        fg->AddLine(ImVec2(x, y - 6), ImVec2(x, y + 6), IM_COL32(0, 0, 0, 200), 1);
    };
    auto badge = [&](Icon ic, float dx = 16, float dy = 14) {
        ImVec2 c(x + dx * S, y + dy * S);
        fg->AddCircleFilled(c, 12 * S, withA(P.pn, .94f), 0);
        fg->AddCircle(c, 12 * S, P.edge, 0, 1.f);
        drawIcon(fg, c, 15 * S, ic, P.ink);
    };
    bool paintTool = tool == "draw" || tool == "fill" || tool == "gradient" || tool == "liquify";
    if (paintTool && app.mode == M_NONE && !(tool == "draw" && (app.brushes[app.cur].kind == K_SELPEN || app.brushes[app.cur].kind == K_SELERASE)) && !app.cv.canPaint(nullptr, tool == "draw")) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_NotAllowed);   // слой закрыт, папка или идёт фильтр — рисовать нельзя
        badge(I_LOCK);
        return;
    }
    if (app.mode == M_SYM || app.mode == M_VP) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll); return; }
    if (app.mode == M_NONE && (symHit(x, y) || (app.persp && vpHit(x, y) >= 0))) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); return; }   // ручки осей и точек схода
    if (app.mode == M_PAN || tool == "hand") { ImGui::SetMouseCursor(app.mode == M_PAN ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand); return; }
    if (tool == "select") {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        cross();
        badge(app.selMode == 1 ? I_ELLIPSE : app.selMode == 2 ? I_LASSO : app.selMode == 3 ? I_WAND : I_SELECT);
        return;
    }
    if (tool == "gradient") { ImGui::SetMouseCursor(ImGuiMouseCursor_None); cross(); badge(I_GRADIENT); return; }
    if (tool == "vecEdit") {
        bool onVec = !app.cv.layers.empty() && app.cv.active().vec;
        ImGui::SetMouseCursor(!onVec ? ImGuiMouseCursor_NotAllowed : app.vecDrag == 1 ? ImGuiMouseCursor_ResizeAll : app.vecHover >= 0 ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_Arrow);
        return;
    }
    if (tool == "zoom" || tool == "rot" || tool == "opac") {   // жесты «зажать и вести»: стрелка направления и что меняется
        ImGui::SetMouseCursor(tool == "zoom" ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
        badge(tool == "zoom" ? I_ZOOM : tool == "rot" ? I_ROTATE : I_OPACITY, 20, 18);
        return;
    }
    if (tool == "draw" && app.brushes[app.cur].pixel && app.v.z >= 2) {   // пиксель-арт: рамка ровно по пикселям, куда ляжет точка
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        const Brush& b = app.brushes[app.cur];
        float px, py; toDoc(x, y, px, py);
        float n = std::max(1.f, std::round(b.size));
        float cx = ((int)n % 2) ? std::floor(px) + .5f : std::round(px), cy = ((int)n % 2) ? std::floor(py) + .5f : std::round(py);
        ImVec2 q[4];
        float h = n * .5f, cs[4][2] = {{cx - h, cy - h}, {cx + h, cy - h}, {cx + h, cy + h}, {cx - h, cy + h}};
        for (int i = 0; i < 4; ++i) toScreen(cs[i][0], cs[i][1], q[i].x, q[i].y);
        fg->AddPolyline(q, 4, IM_COL32(255, 255, 255, 230), ImDrawFlags_Closed, 3.f);
        fg->AddPolyline(q, 4, IM_COL32(0, 0, 0, 220), ImDrawFlags_Closed, 1.2f);
    } else if (tool == "draw" || (app.adj.on && app.adj.t == "size")) {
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
        fg->AddCircle(ImVec2(x, y), 9 * S, IM_COL32(255, 255, 255, 230), 0, 3);
        fg->AddCircle(ImVec2(x, y), 9 * S, IM_COL32(0, 0, 0, 200), 0, 1.2f);
        fg->AddCircleFilled(ImVec2(x, y), 6 * S, ImGui::ColorConvertFloat4ToU32(ImVec4(app.color[0], app.color[1], app.color[2], 1)));
    } else if (tool == "fill") {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        cross();
        badge(I_BUCKET);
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
        fg->AddCircleFilled(ic, 12 * S, withA(P.pn, .92f), 0);
        fg->AddCircle(ic, 12 * S, P.edge, 0, 1.f);
        drawIcon(fg, ic, 15 * S, mi[std::clamp(app.liqMode, 0, 3)], P.ink);
    } else ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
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
        dl->AddRectFilled(a, ImVec2(a.x + c, a.y + c), on ? P.ac : (ImGui::IsItemHovered() ? P.hv : P.ln), R_SM * S);
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + 3 * (c + g)));
}

static void canvasSizeWindow() {
    if (!app.showCanvasSize) return;
    static int nw = 0, nh = 0, ax = 1, ay = 1;
    static bool init = false;
    if (!init) { nw = app.cv.w; nh = app.cv.h; init = true; }
    if (beginDialog("Размер холста", &app.showCanvasSize, 380)) {
        mutedWrapped("Рисунок не масштабируется: холст расширяется или обрезается.");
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
        mutedWrapped("Весь рисунок со слоями растягивается или сжимается.");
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

// Кривые: точки тянутся мышью, щелчок по пустому месту — новая точка, двойной щелчок или правая кнопка — убрать.
static bool curveEditor(AdjP& a, int ch, const std::vector<float>& hist) {
    float w = ImGui::GetContentRegionAvail().x, h = w;
    ImVec2 o = ImGui::GetCursorScreenPos();
    float pad = 8 * S;
    auto toS = [&](float x, float y) { return ImVec2(o.x + pad + x * (w - 2 * pad), o.y + h - pad - y * (h - 2 * pad)); };
    auto toD = [&](ImVec2 p) { return ImVec2(std::clamp((p.x - o.x - pad) / (w - 2 * pad), 0.f, 1.f), std::clamp((o.y + h - pad - p.y) / (h - 2 * pad), 0.f, 1.f)); };
    ImGui::InvisibleButton("curves", ImVec2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = ImGui::IsItemHovered(), ch0 = false;
    static int drag = -1;
    float* X = a.cx[ch]; float* Y = a.cy[ch]; int& n = a.cn[ch];
    ImVec2 m = ImGui::GetIO().MousePos;
    int near = -1;
    for (int i = 0; i < n; ++i) { ImVec2 q = toS(X[i], Y[i]); if (std::hypot(m.x - q.x, m.y - q.y) < 10 * S) near = i; }
    if (hov && ImGui::IsMouseClicked(0)) {
        if (near < 0 && n < AdjP::kMaxPts) {   // новая точка на кривой
            ImVec2 d = toD(m);
            int k = 1;
            while (k < n && X[k] < d.x) ++k;
            if (d.x - X[k - 1] > .02f && X[k] - d.x > .02f) {
                for (int i = n; i > k; --i) { X[i] = X[i - 1]; Y[i] = Y[i - 1]; }
                X[k] = d.x; Y[k] = d.y; ++n; near = k; ch0 = true;
            }
        }
        drag = near;
    }
    if (hov && near > 0 && near < n - 1 && (ImGui::IsMouseDoubleClicked(0) || ImGui::IsMouseClicked(1))) {
        for (int i = near; i + 1 < n; ++i) { X[i] = X[i + 1]; Y[i] = Y[i + 1]; }
        --n; drag = -1; near = -1; ch0 = true;
    }
    if (drag >= 0 && ImGui::IsItemActive()) {
        ImVec2 d = toD(m);
        if (drag == 0) d.x = 0; else if (drag == n - 1) d.x = 1;   // концы двигаются только по высоте
        else d.x = std::clamp(d.x, X[drag - 1] + .01f, X[drag + 1] - .01f);
        if (X[drag] != d.x || Y[drag] != d.y) { X[drag] = d.x; Y[drag] = d.y; ch0 = true; }
    }
    if (!ImGui::IsItemActive()) drag = -1;
    tip("Тяните точку. Щелчок по пустому месту — новая точка, двойной щелчок или правая кнопка — убрать.");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(o, ImVec2(o.x + w, o.y + h), P.fill, R_LG * S);
    if (!hist.empty()) {   // гистограмма слоя под сеткой
        float mx = 1; for (float v : hist) mx = std::max(mx, v);
        for (int i = 0; i < 256; ++i) {
            float v = std::sqrt(hist[i] / mx);
            ImVec2 b = toS(i / 255.f, 0), t = toS((i + 1) / 255.f, v * .9f);
            dl->AddRectFilled(ImVec2(b.x, t.y), ImVec2(t.x + .5f, b.y), withA(P.mut, .18f));
        }
    }
    for (int i = 1; i < 4; ++i) {
        ImVec2 p0 = toS(i / 4.f, 0), p1 = toS(i / 4.f, 1), q0 = toS(0, i / 4.f), q1 = toS(1, i / 4.f);
        dl->AddLine(p0, p1, P.sep, 1); dl->AddLine(q0, q1, P.sep, 1);
    }
    dl->AddLine(toS(0, 0), toS(1, 1), withA(P.mut, .35f), 1);
    static const ImU32 cols[4] = {0, IM_COL32(232, 64, 56, 255), IM_COL32(40, 170, 80, 255), IM_COL32(50, 110, 235, 255)};
    for (int c = 0; c < 4; ++c) {   // другие каналы — бледно, текущий — ярко
        bool cur = c == ch;
        if (!cur && a.cn[c] == 2 && a.cx[c][0] == a.cy[c][0] && a.cx[c][1] == a.cy[c][1]) continue;
        ImU32 col = c == 0 ? P.ink : cols[c];
        std::vector<ImVec2> pts;
        for (int i = 0; i <= 96; ++i) { float x = i / 96.f; pts.push_back(toS(x, std::clamp(curveEval(a.cx[c], a.cy[c], a.cn[c], x), 0.f, 1.f))); }
        dl->AddPolyline(pts.data(), (int)pts.size(), cur ? col : withA(col, .3f), 0, (cur ? 2.2f : 1.4f) * S);
    }
    for (int i = 0; i < n; ++i) {
        ImVec2 q = toS(X[i], Y[i]);
        bool hot = i == drag || (hov && i == near);
        dl->AddCircleFilled(q, (hot ? 6.5f : 5.f) * S, IM_COL32_WHITE, 0);
        dl->AddCircle(q, (hot ? 6.5f : 5.f) * S, ch == 0 ? P.ink : cols[ch], 0, 2 * S);
    }
    if (hov && near >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return ch0;
}

// Ползунок цветового баланса: дорожка от одного цвета к другому, ноль посередине.
static bool balSlider(const char* l, const char* r, float* v, ImU32 cl, ImU32 cr) {
    ImGui::PushID(l);
    float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
    ImGui::TextUnformatted(l);
    char buf[16]; std::snprintf(buf, sizeof buf, "%+.0f", *v * 100);
    ImGui::SameLine(x0 + (full - ImGui::CalcTextSize(buf).x) / 2);
    ImGui::TextDisabled("%s", buf);
    ImGui::SameLine(x0 + full - ImGui::CalcTextSize(r).x);
    ImGui::TextUnformatted(r);
    ImVec2 a = ImGui::GetCursorScreenPos();
    float kh = 18 * S;
    ImGui::InvisibleButton("##b", ImVec2(full, kh + 4 * S));
    bool ch = false;
    if (ImGui::IsItemActive()) {
        float t = std::clamp((ImGui::GetIO().MousePos.x - a.x - kh / 2) / (full - kh), 0.f, 1.f), nv = t * 2 - 1;
        if (std::fabs(nv) < .03f) nv = 0;   // ноль «прилипает»
        if (nv != *v) { *v = nv; ch = true; }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { *v = 0; ch = true; }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cy = a.y + (kh + 4 * S) / 2, x1 = a.x + kh / 2, x2 = a.x + full - kh / 2;
    dl->AddRectFilledMultiColor(ImVec2(x1, cy - 2.5f * S), ImVec2(x2, cy + 2.5f * S), cl, cr, cr, cl);
    dl->AddLine(ImVec2((x1 + x2) / 2, cy - 6 * S), ImVec2((x1 + x2) / 2, cy + 6 * S), withA(P.mut, .6f), 1.5f * S);
    float kx = x1 + (*v + 1) / 2 * (x2 - x1);
    dl->AddCircleFilled(ImVec2(kx, cy + 1 * S), kh / 2, IM_COL32(0, 0, 0, 40), 0);
    dl->AddCircleFilled(ImVec2(kx, cy), kh / 2 - .5f * S, IM_COL32_WHITE, 0);
    ImGui::PopID();
    return ch;
}

// ---------------------------------------------------------------- карта градиента
struct GmBuiltin { const char* name; std::vector<std::array<float, 4>> st; };
static const std::vector<GmBuiltin>& gmBuiltins() {
    auto c = [](float p, int r, int g, int b) { return std::array<float, 4>{p, r / 255.f, g / 255.f, b / 255.f}; };
    static const std::vector<GmBuiltin> v = {
        {"Закат", {c(0, 40, 20, 70), c(.35f, 170, 40, 90), c(.65f, 240, 120, 60), c(1, 255, 236, 180)}},
        {"Кожа", {c(0, 60, 30, 30), c(.5f, 200, 120, 100), c(1, 255, 230, 210)}},
        {"Ночь", {c(0, 5, 10, 30), c(.5f, 40, 70, 140), c(1, 190, 220, 255)}},
        {"Сепия", {c(0, 40, 25, 15), c(.6f, 170, 130, 90), c(1, 250, 235, 210)}},
        {"Неон", {c(0, 20, 0, 40), c(.5f, 220, 0, 180), c(1, 0, 240, 255)}},
        {"Лес", {c(0, 10, 30, 20), c(.5f, 70, 130, 60), c(1, 230, 240, 170)}},
    };
    return v;
}
static void gmLoad(AdjP& a, const std::vector<std::array<float, 4>>& st) {
    a.gn = std::min((int)st.size(), (int)AdjP::kMaxStops);
    for (int i = 0; i < a.gn; ++i) { a.gpos[i] = st[i][0]; for (int k = 0; k < 3; ++k) a.gcol[i][k] = st[i][k + 1]; }
}
static std::vector<std::array<float, 4>> gmSave(const AdjP& a) {
    std::vector<std::array<float, 4>> v;
    for (int i = 0; i < a.gn; ++i) v.push_back({a.gpos[i], a.gcol[i][0], a.gcol[i][1], a.gcol[i][2]});
    return v;
}
static void gmBarFill(ImDrawList* dl, ImVec2 a, ImVec2 b, const AdjP& g, float r) {   // полоса градиента по точкам
    const int N = 48;
    float w = b.x - a.x;
    dl->PushClipRect(a, b, true);
    for (int i = 0; i < N; ++i) {
        float t0 = i / (float)N, t1 = (i + 1) / (float)N, c0[3], c1[3];
        g.gmColor(g.gmRev ? 1 - t0 : t0, c0); g.gmColor(g.gmRev ? 1 - t1 : t1, c1);
        ImU32 u0 = ImGui::ColorConvertFloat4ToU32(ImVec4(c0[0], c0[1], c0[2], 1)), u1 = ImGui::ColorConvertFloat4ToU32(ImVec4(c1[0], c1[1], c1[2], 1));
        dl->AddRectFilledMultiColor(ImVec2(a.x + w * t0, a.y), ImVec2(a.x + w * t1 + 1, b.y), u0, u1, u1, u0);
    }
    dl->PopClipRect();
    // скругление углов: подложка цвета окна по углам
    for (int k = 0; k < 4; ++k) {
        ImVec2 cn((k & 1) ? b.x : a.x, (k & 2) ? b.y : a.y);
        float sx = (k & 1) ? -1.f : 1.f, sy = (k & 2) ? -1.f : 1.f;
        ImVec2 ctr(cn.x + sx * r, cn.y + sy * r);
        dl->PathLineTo(cn);
        float a0 = (k == 0) ? 3.1415927f : (k == 1) ? 4.712389f : (k == 2) ? 1.5707964f : 0.f;
        dl->PathArcTo(ctr, r, a0, a0 + 1.5707964f, 6);
        dl->PathFillConvex(P.card);
    }
}

static void gradMapWindow() {
    Canvas& cv = app.cv;
    static int selStop = 1;
    static bool wasOpen = false;
    if (!app.showGradMap) { if (wasOpen) { wasOpen = false; if (cv.adjPreview) { cv.adjPreview = false; cv.adj = AdjP{}; cv.markAll(); } } return; }
    AdjP& a = cv.adj;
    if (!wasOpen) { wasOpen = true; a = AdjP{}; a.gm = true; gmLoad(a, gmBuiltins()[0].st); selStop = 1; cv.markAll(); }
    bool open = true;
    if (beginDialog("Карта градиента", &open, 440)) {
        AdjP before = a;
        ImGui::TextDisabled(cv.hasSel() ? "Меняется только выделенное на текущем слое." : "Меняется весь текущий слой.");
        ImGui::Dummy(ImVec2(0, 4 * S));
        // полоса с точками
        float w = ImGui::GetContentRegionAvail().x, bh = 40 * S;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImGui::InvisibleButton("gmbar", ImVec2(w, bh));
        bool barHov = ImGui::IsItemHovered();
        gmBarFill(dl, p0, ImVec2(p0.x + w, p0.y + bh), a, 10 * S);
        float hy = p0.y + bh + 6 * S, hs = 22 * S;
        ImGui::Dummy(ImVec2(w, hs + 14 * S));
        static int drag = -1;
        static float dragY0 = 0;
        ImVec2 m = ImGui::GetIO().MousePos;
        auto xOf = [&](float t) { return p0.x + (a.gmRev ? 1 - t : t) * w; };
        auto tOf = [&](float x) { float t = std::clamp((x - p0.x) / w, 0.f, 1.f); return a.gmRev ? 1 - t : t; };
        int hover = -1;
        for (int i = 0; i < a.gn; ++i) { float x = xOf(a.gpos[i]); if (std::fabs(m.x - x) < hs * .6f && m.y > hy - 4 * S && m.y < hy + hs + 14 * S) hover = i; }
        if (hover >= 0 && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0)) { drag = hover; selStop = hover; dragY0 = m.y; }
        if (hover >= 0 && ImGui::IsWindowHovered() && ImGui::IsMouseDoubleClicked(0)) ImGui::OpenPopup("##gmcol");
        if (barHov && ImGui::IsMouseClicked(0) && a.gn < AdjP::kMaxStops) {   // новая точка — цветом полосы в этом месте
            float t = tOf(m.x), c[3];
            a.gmColor(t, c);
            int k = 0; while (k < a.gn && a.gpos[k] < t) ++k;
            for (int i = a.gn; i > k; --i) { a.gpos[i] = a.gpos[i - 1]; std::memcpy(a.gcol[i], a.gcol[i - 1], sizeof a.gcol[i]); }
            a.gpos[k] = t; std::memcpy(a.gcol[k], c, sizeof c); ++a.gn; selStop = k; drag = k; dragY0 = m.y;
        }
        if (drag >= 0 && ImGui::IsMouseDown(0)) {
            float t = tOf(m.x);
            float lo = drag > 0 ? a.gpos[drag - 1] : 0.f, hi = drag < a.gn - 1 ? a.gpos[drag + 1] : 1.f;
            a.gpos[drag] = std::clamp(t, lo, hi);
            if (m.y - dragY0 > 50 * S && a.gn > 2) {   // стащили вниз — убрать точку
                for (int i = drag; i + 1 < a.gn; ++i) { a.gpos[i] = a.gpos[i + 1]; std::memcpy(a.gcol[i], a.gcol[i + 1], sizeof a.gcol[i]); }
                --a.gn; drag = -1; selStop = std::min(selStop, a.gn - 1);
            }
        }
        if (!ImGui::IsMouseDown(0)) drag = -1;
        for (int i = 0; i < a.gn; ++i) {   // ручки точек
            float x = xOf(a.gpos[i]);
            bool on = i == selStop;
            ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(a.gcol[i][0], a.gcol[i][1], a.gcol[i][2], 1));
            dl->AddTriangleFilled(ImVec2(x, hy), ImVec2(x - 7 * S, hy + 9 * S), ImVec2(x + 7 * S, hy + 9 * S), on ? P.ac : P.edge);
            ImVec2 q0(x - hs / 2, hy + 9 * S), q1(x + hs / 2, hy + 9 * S + hs);
            dl->AddRectFilled(ImVec2(q0.x - 2 * S, q0.y - 2 * S), ImVec2(q1.x + 2 * S, q1.y + 2 * S), on ? P.ac : IM_COL32_WHITE, (R_SM + 2) * S);
            dl->AddRectFilled(q0, q1, col, R_SM * S);
        }
        if (hover >= 0 || drag >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        else if (barHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::BeginPopup("##gmcol")) {   // цвет точки
            windowShadow();
            if (selStop >= 0 && selStop < a.gn) {
                ImGui::SetNextItemWidth(220 * S);
                ImGui::ColorPicker3("##gmpick", a.gcol[selStop], ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoInputs);
                if (pushButton("Взять основной цвет", 220 * S)) std::memcpy(a.gcol[selStop], app.color, sizeof app.color);
            }
            ImGui::EndPopup();
        }
        hint("Щелчок по полосе — новая точка · тяните точки\nДвойной щелчок — цвет точки · стащить точку вниз — убрать");
        // наборы
        caption("Готовые");
        auto& bi = gmBuiltins();
        int nAll = (int)bi.size() + (int)app.gmUser.size();
        int perRow = 6;
        float gap = 8 * S, pw = (ImGui::GetContentRegionAvail().x - gap * (perRow - 1)) / perRow;
        int delUser = -1;
        for (int i = 0; i < nAll; ++i) {
            bool user = i >= (int)bi.size();
            const auto& st = user ? app.gmUser[i - bi.size()].stops : bi[i].st;
            const char* nm = user ? app.gmUser[i - bi.size()].name.c_str() : bi[i].name;
            if (i % perRow) ImGui::SameLine(0, gap);
            ImGui::BeginGroup();
            ImVec2 q = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            bool pr = ImGui::InvisibleButton("p", ImVec2(pw, 30 * S));
            bool hv = ImGui::IsItemHovered();
            if (user && ImGui::IsItemClicked(ImGuiMouseButton_Right)) delUser = i - (int)bi.size();
            ImGui::PopID();
            AdjP tmp; tmp.gm = true; gmLoad(tmp, st);
            bool same = tmp.gn == a.gn && std::equal(tmp.gpos, tmp.gpos + tmp.gn, a.gpos) && std::memcmp(tmp.gcol, a.gcol, sizeof(float) * 3 * tmp.gn) == 0;
            gmBarFill(dl, q, ImVec2(q.x + pw, q.y + 30 * S), tmp, 7 * S);
            if (same) dl->AddRect(ImVec2(q.x - 3 * S, q.y - 3 * S), ImVec2(q.x + pw + 3 * S, q.y + 33 * S), P.ac, (R_MD + 3) * S, 0, 2 * S);
            else if (hv) dl->AddRect(ImVec2(q.x - 2 * S, q.y - 2 * S), ImVec2(q.x + pw + 2 * S, q.y + 32 * S), P.edge, (R_MD + 2) * S, 0, 1.5f * S);
            float fs = ImGui::GetFontSize() * .82f;
            ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, nm);
            ImGui::Dummy(ImVec2(pw, fs + 4 * S));
            dl->PushClipRect(ImVec2(q.x, q.y + 30 * S), ImVec2(q.x + pw, q.y + 34 * S + fs + 4 * S), true);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(q.x + std::max(0.f, (pw - ts.x) / 2), q.y + 33 * S), same ? P.ink : P.mut, nm);
            dl->PopClipRect();
            ImGui::EndGroup();
            if (hv) tip(user ? "Свой набор. Правая кнопка — удалить" : nm);
            if (pr) { bool rev = a.gmRev; float amt = a.gmAmt; gmLoad(a, st); a.gmRev = rev; a.gmAmt = amt; selStop = std::min(selStop, a.gn - 1); }
        }
        if (delUser >= 0) { app.gmUser.erase(app.gmUser.begin() + delUser); saveSettings(); }
        ImGui::Dummy(ImVec2(0, 4 * S));
        slider("Сила", &a.gmAmt, 0, 1, "%.0f%%", a.gmAmt * 100, "Меньше — исходные цвета просвечивают");
        toggle("Обратить", &a.gmRev, "Светлое и тёмное меняются местами");
        if (std::memcmp(&before, &a, sizeof a) != 0) cv.markAll();
        ImGui::Dummy(ImVec2(0, 6 * S));
        float bw = (ImGui::GetContentRegionAvail().x - 16 * S) / 3;
        auto apply = [&] { cv.nextLabel = "Карта градиента"; cv.applyAdjust(); cv.nextLabel.clear(); app.showGradMap = false; };
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(bw, 36 * S), true)) apply();
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("save", I_NONE, "В мои наборы", ImVec2(bw, 36 * S)) && app.gmUser.size() < 24) {
            app.gmUser.push_back({"Свой " + std::to_string(app.gmUser.size() + 1), gmSave(a)});
            saveSettings();
            showToast("Набор сохранён — он среди готовых. Правая кнопка — удалить");
        }
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(bw, 36 * S))) open = false;
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Enter) && !ImGui::IsPopupOpen("##gmcol")) apply();
    }
    ImGui::End();
    if (!open) app.showGradMap = false;
}

static void adjustWindow() {
    Canvas& cv = app.cv;
    static int tab = 0, ch = 0, tone = 1;
    static std::vector<float> hist;
    static bool wasOpen = false;
    if (!app.showAdjust) { if (wasOpen && cv.adjPreview && !app.showGradMap) { cv.adjPreview = false; cv.adj = AdjP{}; cv.markAll(); } wasOpen = false; return; }
    if (!wasOpen) {   // гистограмма яркости слоя — один раз при открытии
        wasOpen = true;
        hist.assign(256, 0);
        auto px = cv.read(cv.active().t, Rect{0, 0, cv.w, cv.h});
        for (size_t i = 0; i < px.size(); i += 16) {   // каждый четвёртый пиксель — достаточно для формы
            int al = px[i + 3]; if (!al) continue;
            float l = (px[i] * .3f + px[i + 1] * .59f + px[i + 2] * .11f) / al;
            hist[std::clamp((int)(l * 255), 0, 255)] += 1;
        }
    }
    bool open = true;
    if (beginDialog("Коррекция цвета", &open, 400)) {
        AdjP& a = cv.adj;
        AdjP before = a;
        ImGui::TextDisabled(cv.hasSel() ? "Меняется только выделенное на текущем слое." : "Меняется весь текущий слой.");
        ImGui::Dummy(ImVec2(0, 2 * S));
        static const char* tabs[3] = {"Основное", "Кривые", "Баланс"};
        if (app.adjTabTest >= 0) { tab = app.adjTabTest; app.adjTabTest = -1; }
        segmented("adjtab", tabs, 3, &tab, ImGui::GetContentRegionAvail().x);
        ImGui::Dummy(ImVec2(0, 4 * S));
        if (tab == 0) {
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
        } else if (tab == 1) {
            static const char* chs[4] = {"Общая", "Красный", "Зелёный", "Синий"};
            segmented("curvech", chs, 4, &ch, ImGui::GetContentRegionAvail().x);
            ImGui::Dummy(ImVec2(0, 2 * S));
            curveEditor(a, ch, hist);
            ImGui::Dummy(ImVec2(0, 2 * S));
            if (pushButton("Сбросить кривую", ImGui::GetContentRegionAvail().x)) { AdjP d; std::memcpy(a.cx[ch], d.cx[ch], sizeof a.cx[ch]); std::memcpy(a.cy[ch], d.cy[ch], sizeof a.cy[ch]); a.cn[ch] = 2; }
            hint("Изгиб вверх — светлее, вниз — темнее. S-образная кривая добавляет контраст.");
        } else {
            static const char* tones[3] = {"Тени", "Средние", "Света"};
            segmented("baltone", tones, 3, &tone, ImGui::GetContentRegionAvail().x);
            ImGui::Dummy(ImVec2(0, 4 * S));
            balSlider("Голубой", "Красный", &a.bal[tone][0], IM_COL32(40, 190, 220, 255), IM_COL32(230, 60, 50, 255));
            balSlider("Пурпурный", "Зелёный", &a.bal[tone][1], IM_COL32(210, 60, 200, 255), IM_COL32(50, 180, 80, 255));
            balSlider("Жёлтый", "Синий", &a.bal[tone][2], IM_COL32(240, 200, 40, 255), IM_COL32(50, 100, 235, 255));
            ImGui::Dummy(ImVec2(0, 2 * S));
            if (pushButton("Сбросить баланс", ImGui::GetContentRegionAvail().x)) std::memset(a.bal, 0, sizeof a.bal);
            hint("Сдвигает цвета в тенях, средних тонах или светах отдельно.\nНапример: тени в синий, света в жёлтый — «тёплый вечер». Двойной щелчок — ноль.");
        }
        if (std::memcmp(&before, &a, sizeof a) != 0) cv.markAll();
        ImGui::Dummy(ImVec2(0, 6 * S));
        float bw = (ImGui::GetContentRegionAvail().x - 16 * S) / 3;
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(bw, 36 * S), true)) { cv.nextLabel = "Коррекция цвета"; cv.applyAdjust(); cv.nextLabel.clear(); app.showAdjust = false; }
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("reset", I_NONE, "Сбросить всё", ImVec2(bw, 36 * S))) { a = AdjP{}; cv.markAll(); }
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(bw, 36 * S))) open = false;
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Enter)) { cv.nextLabel = "Коррекция цвета"; cv.applyAdjust(); cv.nextLabel.clear(); app.showAdjust = false; }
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
            dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + bh), lerpCol(P.fill, P.hv, hv), R_MD * S);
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
    dl->AddRectFilled(a, ImVec2(a.x + av.x, a.y + av.y), P.fill, R_MD * S);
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

// Фильтры слоя с предпросмотром: размытие, резкость, шум.
static void blurWindow() {
    Canvas& cv = app.cv;
    if (!app.showBlur) { if (cv.filtering() && app.mode != M_GRAD && app.mode != M_LIQ) cv.filterCancel(); return; }
    static float radius = 8, sRad = 2, sAmt = 1, nAmt = .25f;
    static bool mono = true;
    static float shown[4] = {-1, -1, -1, -1};
    static int shownKind = -1;
    static double lastT = 0;
    int k = app.fltKind;
    bool open = true;
    static const char* titles[3] = {"Размытие слоя", "Резкость", "Шум"};
    char title[64]; std::snprintf(title, sizeof title, "%s###filterdlg", titles[std::clamp(k, 0, 2)]);
    auto preview = [&] {
        if (k == 0) cv.blurPreview(radius);
        else if (k == 1) cv.sharpenPreview(sRad, sAmt);
        else cv.noisePreview(nAmt, mono);
        shown[0] = radius; shown[1] = sRad; shown[2] = sAmt; shown[3] = nAmt + (mono ? 10 : 0); shownKind = k;
    };
    bool stale = shownKind != k || (k == 0 && shown[0] != radius) || (k == 1 && (shown[1] != sRad || shown[2] != sAmt)) || (k == 2 && shown[3] != nAmt + (mono ? 10 : 0));
    if (beginDialog(title, &open, 380)) {
        ImGui::TextDisabled(cv.hasSel() ? "Меняется только выделенное." : "Меняется весь текущий слой.");
        ImGui::Dummy(ImVec2(0, 2 * S));
        if (k == 0) slider("Радиус", &radius, 0, 120, "%.0f px", radius, "Насколько сильно размыть", true);
        else if (k == 1) {
            slider("Сила", &sAmt, 0, 3, "%.0f%%", sAmt * 100, "Насколько подчеркнуть края");
            slider("Радиус", &sRad, .5f, 20, "%.1f px", sRad, "Тонкие детали — 1–2 px, крупные формы — больше", true);
        } else {
            slider("Сила", &nAmt, 0, 1, "%.0f%%", nAmt * 100, "Насколько заметны крапинки");
            toggle("Без цвета", &mono, "Включено — только светлее/темнее, как зерно плёнки.\nВыключено — цветные крапинки.");
        }
        double t = ImGui::GetTime();
        if (stale && (t - lastT > .12 || !ImGui::IsMouseDown(0))) { preview(); lastT = t; }
        ImGui::Dummy(ImVec2(0, 6 * S));
        float bw = (ImGui::GetContentRegionAvail().x - 8 * S) / 2;
        if (iconTextButton("apply", I_NONE, "Применить", ImVec2(bw, 36 * S), true) || (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
            if (stale) preview();
            cv.nextLabel = titles[std::clamp(k, 0, 2)]; cv.filterApply(); cv.nextLabel.clear(); app.showBlur = false; shownKind = -1;
        }
        ImGui::SameLine(0, 8 * S);
        if (iconTextButton("cancel", I_NONE, "Отмена", ImVec2(bw, 36 * S))) open = false;
    }
    ImGui::End();
    if (!open) { app.showBlur = false; cv.filterCancel(); shownKind = -1; }
}

// Библиотека готовых кистей: выбрать и добавить к своим.
static void libraryWindow() {
    if (!g_showLibrary) return;
    static std::vector<LibBrush> lib;
    if (lib.empty()) lib = libraryBrushes();
    if (beginDialog("Библиотека кистей", &g_showLibrary, 680)) {
        mutedWrapped("Добавленная кисть появится в разделе «Кисти». Её можно настроить и назначить клавишу.");
        ImGui::BeginChild("lib", ImVec2(0, std::min(560 * S, app.winH * .6f)), 0);
        std::string last;
        for (size_t i = 0; i < lib.size(); ++i) {
            LibBrush& e = lib[i];
            if (last != e.group) { subTitle(e.group.c_str()); last = e.group; }
            bool have = std::any_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& b) { return b.name == e.b.name; });
            ImGui::PushID((int)i);
            ImVec2 a = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x, h = 54 * S;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), cardBg(), R_LG * S);
            dl->AddRect(a, ImVec2(a.x + w, a.y + h), P.ln, R_LG * S);
            drawIcon(dl, ImVec2(a.x + 22 * S, a.y + h / 2), 18 * S, brushKindIcon(e.b), P.ink);
            {   // пробный мазок — настоящим движком
                int tw = (int)(150 * S), th = (int)(h - 12 * S);
                ImVec2 t0(std::floor(a.x + w - 126 * S - tw), std::floor(a.y + 6 * S));
                GLuint t = e.b.pixel ? 0 : brushThumb(e.b, tw, th);
                if (t) dl->AddImageRounded((ImTextureID)(intptr_t)t, t0, ImVec2(t0.x + tw, t0.y + th), ImVec2(0, 1), ImVec2(1, 0), IM_COL32_WHITE, R_MD * S);
                else if (!e.b.pixel) dl->AddRectFilled(t0, ImVec2(t0.x + tw, t0.y + th), IM_COL32(247, 247, 249, 255), R_MD * S);
            }
            dl->PushClipRect(ImVec2(a.x + 44 * S, a.y), ImVec2(a.x + w - 290 * S, a.y + h), true);
            dl->AddText(ImVec2(a.x + 44 * S, a.y + 8 * S), P.ink, e.b.name.c_str());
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

// Над окном тащат файл: рамка и подсказка, что будет, если отпустить.
// ---------------------------------------------------------------- установка при первом запуске
static void installWindow() {
    if (!app.needInstall) return;
    static char dir[512] = {0};
    static bool desk = true, start = true, inited = false;
    static std::string err;
    static std::mutex mx;
    static std::string picked;
    if (!inited) { inited = true; std::snprintf(dir, sizeof dir, "%s", defaultInstallDir().c_str()); }
    { std::lock_guard<std::mutex> lk(mx); if (!picked.empty()) { std::snprintf(dir, sizeof dir, "%s", picked.c_str()); picked.clear(); err.clear(); } }
    ImGui::GetForegroundDrawList();   // фон затемняем — сначала установка
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2((float)app.winW, (float)app.winH), IM_COL32(0, 0, 0, 60));
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(520 * S, 0));
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * S, 20 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    ImGui::Begin("##install", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    windowShadow();
    ImGui::PushFont(g_bold, ImGui::GetFontSize() * 1.35f);
    ImGui::TextUnformatted("Установка Molbert");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 470 * S);
    mutedWrapped("Программа скопирует себя в выбранную папку и будет хранить рядом с собой настройки, кисти, палитры и автосохранения — их легко найти и перенести.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 8 * S));
    caption("Папка");
    float bw = 110 * S;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - 8 * S);
    if (ImGui::InputText("##idir", dir, sizeof dir)) err.clear();
    ImGui::SameLine(0, 8 * S);
    if (pushButton("Выбрать…", bw)) {
        SDL_ShowOpenFolderDialog([](void*, const char* const* list, int) {
            if (list && list[0]) { std::lock_guard<std::mutex> lk(mx); picked = std::string(list[0]) + "/Molbert"; }
        }, nullptr, app.win, dir, false);
    }
    hint("Например D:\\Molbert. В «Program Files» без прав администратора писать нельзя.");
    ImGui::Dummy(ImVec2(0, 4 * S));
    ImGui::PushItemWidth(-1);
    toggle("Ярлык на рабочем столе", &desk);
    toggle("Ярлык в меню «Пуск»", &start);
    ImGui::PopItemWidth();
    if (hasLegacyData()) hint("Ваши кисти, палитры и настройки из прошлой версии будут перенесены в эту папку.");
    if (!err.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.9f, .25f, .2f, 1)); ImGui::TextWrapped("%s", err.c_str()); ImGui::PopStyleColor(); }
    ImGui::Dummy(ImVec2(0, 8 * S));
    float w2 = (ImGui::GetContentRegionAvail().x - 8 * S) / 2;
    if (iconTextButton("inst", I_NONE, "Установить", ImVec2(w2, 38 * S), true)) {
        std::string e;
        bool restart = installTo(dir, desk, start, true, e);
        if (!e.empty()) err = e;
        else if (restart) app.wantQuit = true;   // установленная копия уже запущена
        else showToast("Готово: данные лежат в " + std::string(dir));
    }
    ImGui::SameLine(0, 8 * S);
    if (iconTextButton("port", I_NONE, "Без установки", ImVec2(w2, 38 * S))) { usePortableHere(); showToast("Данные будут храниться рядом с программой"); }
    tip("Работать прямо отсюда (например, с флешки): папки создадутся рядом с этим exe");
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// Заливка лассо: пока обводят — контур и полупрозрачная заливка основным цветом.
static void fillLassoPreview() {
    if (app.mode != M_FILL || !app.fillLasso || app.fillPts.size() < 4) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    std::vector<ImVec2> pts;
    for (size_t i = 0; i + 1 < app.fillPts.size(); i += 2) { ImVec2 q; toScreen(app.fillPts[i], app.fillPts[i + 1], q.x, q.y); pts.push_back(q); }
    ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(app.color[0], app.color[1], app.color[2], .45f * app.fillOp + .1f));
    if (pts.size() >= 3) dl->AddConcavePolyFilled(pts.data(), (int)pts.size(), col);
    dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(255, 255, 255, 220), ImDrawFlags_Closed, 3 * S);
    dl->AddPolyline(pts.data(), (int)pts.size(), P.ac, ImDrawFlags_Closed, 1.5f * S);
}

// Правка линий: подсветка линии под курсором, выбранные линии, рамка выбора.
static void vecOverlay() {
    if (curTool() != "vecEdit" || app.cv.layers.empty() || !app.cv.active().vec) return;
    if (app.vecWidthEdit && !ImGui::IsMouseDown(0)) vecWidthLive(app.vecWidth, true);   // отпустили ползунок толщины
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    auto& vs = app.cv.active().vs;
    std::vector<ImVec2> q;
    auto line = [&](const VStroke& s, ImU32 c, float th) {
        q.clear();
        for (auto& p : s.pts) { ImVec2 v; toScreen(p.x, p.y, v.x, v.y); q.push_back(v); }
        if (q.size() == 1) { dl->AddCircleFilled(q[0], th, c); return; }
        dl->AddPolyline(q.data(), (int)q.size(), c, 0, th);
    };
    bool valid = vecSelValid();
    if (app.vecHover >= 0 && app.vecHover < (int)vs.size() && app.vecDrag == 0) line(vs[app.vecHover], withA(P.ac, .55f), 3 * S);
    if (valid) for (int i : app.vecSel) { line(vs[i], IM_COL32(255, 255, 255, 200), 3.2f * S); line(vs[i], P.ac, 1.6f * S); }
    if (valid) {   // точки выбранных линий — видно, из чего линия
        for (int i : app.vecSel) for (auto& p : vs[i].pts) { ImVec2 v; toScreen(p.x, p.y, v.x, v.y); dl->AddCircleFilled(v, 2.2f * S, P.ac); }
    }
    if (app.vecDrag == 2) {
        ImVec2 a, b;
        toScreen(app.vecX0, app.vecY0, a.x, a.y); toScreen(app.vecX1, app.vecY1, b.x, b.y);
        ImVec2 mn(std::min(a.x, b.x), std::min(a.y, b.y)), mx(std::max(a.x, b.x), std::max(a.y, b.y));
        dl->AddRectFilled(mn, mx, withA(P.ac, .08f));
        dl->AddRect(mn, mx, P.ac, 0, 0, 1.2f * S);
    }
}

static void dropOverlay() {
    float k = anim(ImGui::GetID("##dropov"), app.dropping ? 1.f : 0.f, 18);
    if (k <= .01f) return;
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    bool onRef = refHit(app.dropX, app.dropY);
    ImVec2 a(8 * S, app.titleH + 8 * S), b(app.winW - 8 * S, app.winH - 8 * S);
    if (onRef) { a = ImVec2(g_refA.x - 4 * S, g_refA.y - 4 * S); b = ImVec2(g_refB.x + 4 * S, g_refB.y + 4 * S); }
    fg->AddRectFilled(a, b, withA(P.ac, .07f * k), R_XL * S);
    dashRoundRect(fg, a, b, 14 * S, withA(P.ac, .9f * k), 2.5f * S, 10 * S, 7 * S);
    const char* l1 = onRef ? "Отпустите — референсом" : "Отпустите, чтобы добавить";
    const char* l2 = onRef ? "картинка появится в окне референса" : "картинка — новым слоем там, где отпустите  ·  .molbert — открыть  ·  .abr — кисти  ·  .gpl / .ase — палитра";
    ImVec2 t1 = ImGui::CalcTextSize(l1), t2 = ImGui::CalcTextSize(l2);
    float w = std::max(t1.x, t2.x) + 40 * S, h = 70 * S;
    ImVec2 c(onRef ? (a.x + b.x) / 2 : app.winW * .5f, onRef ? (a.y + b.y) / 2 : app.winH * .5f);
    if (onRef) w = std::min(w, b.x - a.x - 16 * S);
    ImVec2 p0(c.x - w / 2, c.y - h / 2), p1(c.x + w / 2, c.y + h / 2);
    fg->AddRectFilled(ImVec2(p0.x, p0.y + 3 * S), ImVec2(p1.x, p1.y + 3 * S), IM_COL32(0, 0, 0, (int)(40 * k)), R_XL * S);
    fg->AddRectFilled(p0, p1, withA(P.card, .97f * k), R_XL * S);
    fg->PushClipRect(p0, p1, true);
    fg->AddText(g_bold, ImGui::GetFontSize() * 1.1f, ImVec2(c.x - t1.x * 1.1f / 2, p0.y + 14 * S), withA(P.ink, k), l1);
    fg->AddText(ImVec2(c.x - t2.x / 2, p0.y + 42 * S), withA(P.mut, k), l2);
    fg->PopClipRect();
}

void drawUI() {
    drawGuides();
    fillLassoPreview();
    vecOverlay();
    g_panelShown = false;
    if (!app.zen) { titleBar(); panel(); statusBar(); selectionBar(); }
    floatingPanels();
    sectionDragUpdate();
    minimap();
    toolbar();   // в режиме «только холст» остаётся одна левая панель
    toolbarEditWindow();
    fileWindow(true);
    fileWindow(false);
    exportWindow();
    settingsWindow();
    canvasSizeWindow();
    imageSizeWindow();
    adjustWindow();
    gradMapWindow();
    brushStudio();
    blurWindow();
    libraryWindow();
    confirmWindow();
    overlays();
    dropOverlay();
    installWindow();
}
