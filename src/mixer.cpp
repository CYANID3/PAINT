// Смеситель — палитра для смешивания, как в SAI. Краски смешиваются как настоящие (pigment.h:
// спектральная модель Кубелки — Мунка), поэтому жёлтый с синим дают зелёный, а не серый.
// Каждая точка хранит рабочий вектор краски, а не цвет — точность не теряется при многократном смешивании.
// Содержимое сохраняется в Palettes/mixer.png и восстанавливается при запуске.
#include "app.h"
#include "engine.h"
#include "pigment.h"
#include "ui_common.h"
#include "stb_image.h"
#include "stb_image_write.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr int MW = 480, MH = 300, PW = pig::W;
const float kPaper[3] = {251, 248, 242};   // бумага смесителя

std::vector<float> g_v, g_undo;      // краска по точкам (PW чисел на точку)
std::vector<uint8_t> g_rgba;         // что видно: краска поверх бумаги
Tex g_tex;
bool g_ready = false, g_dirtyFile = false, g_canUndo = false;
int g_dx0 = MW, g_dy0 = MH, g_dx1 = 0, g_dy1 = 0;   // область, которую надо перерисовать
int g_mode = 0;                      // 0 краска, 1 растушка
float g_size = 22;                   // радиус кисти смесителя, точки смесителя
float g_bv[PW];                      // краска на кисти
bool g_down = false;
float g_lx = 0, g_ly = 0;

void markDirty(int x0, int y0, int x1, int y1) {
    g_dx0 = std::min(g_dx0, std::max(0, x0)); g_dy0 = std::min(g_dy0, std::max(0, y0));
    g_dx1 = std::max(g_dx1, std::min(MW, x1)); g_dy1 = std::max(g_dy1, std::min(MH, y1));
}

void shade(int x0, int y0, int x1, int y1) {   // вектор краски → цвет поверх бумаги
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            size_t i = size_t(y) * MW + x;
            float p[4];
            pig::dec(&g_v[i * PW], p);
            float ia = 1 - p[3] / 255;
            uint8_t* o = &g_rgba[i * 4];
            for (int c = 0; c < 3; ++c) o[c] = (uint8_t)std::clamp(p[c] + kPaper[c] * ia + .5f, 0.f, 255.f);
            o[3] = 255;
        }
}

std::string filePath() { return app.palDir.empty() ? std::string() : app.palDir + "mixer.png"; }

void load() {
    g_ready = true;
    g_v.assign(size_t(MW) * MH * PW, 0.f);
    g_rgba.assign(size_t(MW) * MH * 4, 255);
    std::string fp = filePath();
    int w = 0, h = 0, c = 0;
    uint8_t* img = fp.empty() ? nullptr : stbi_load(fp.c_str(), &w, &h, &c, 4);
    if (img) {
        if (w == MW && h == MH)
            for (size_t i = 0; i < size_t(MW) * MH; ++i) {
                const uint8_t* s = img + i * 4;
                if (s[3] < 2) continue;
                float a = s[3] / 255.f, p[4] = {s[0] * a, s[1] * a, s[2] * a, (float)s[3]};
                pig::enc(p, &g_v[i * PW]);
            }
        stbi_image_free(img);
    }
    shade(0, 0, MW, MH);
    g_tex = makeTex(MW, MH, false, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    markDirty(0, 0, MW, MH);   // картинка уйдёт в текстуру тем же путём, что и мазки
}

void upload() {
    if (g_dx1 <= g_dx0 || g_dy1 <= g_dy0) return;
    shade(g_dx0, g_dy0, g_dx1, g_dy1);
    glBindTexture(GL_TEXTURE_2D, g_tex.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, MW);
    glTexSubImage2D(GL_TEXTURE_2D, 0, g_dx0, g_dy0, g_dx1 - g_dx0, g_dy1 - g_dy0, GL_RGBA, GL_UNSIGNED_BYTE, &g_rgba[(size_t(g_dy0) * MW + g_dx0) * 4]);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    g_dx0 = MW; g_dy0 = MH; g_dx1 = g_dy1 = 0;
}

inline float falloff(float d, float r) { float q = 1 - d / r; return q <= 0 ? 0 : std::min(1.f, q * 2.2f); }

void dab(float x, float y) {   // мазок краской: точка становится ближе к краске на кисти, кисть подхватывает краску с бумаги
    float r = g_size;
    int x0 = (int)std::floor(x - r), y0 = (int)std::floor(y - r), x1 = (int)std::ceil(x + r) + 1, y1 = (int)std::ceil(y + r) + 1;
    int cx = std::clamp((int)x, 0, MW - 1), cy = std::clamp((int)y, 0, MH - 1);
    const float* under = &g_v[(size_t(cy) * MW + cx) * PW];
    if (under[pig::N + 1] > .3f) for (int k = 0; k < PW; ++k) g_bv[k] = g_bv[k] * .97f + under[k] * .03f;   // подхват понемногу: мазок остаётся своего цвета, но тянет за собой смесь
    for (int py = std::max(0, y0); py < std::min(MH, y1); ++py)
        for (int px = std::max(0, x0); px < std::min(MW, x1); ++px) {
            float a = falloff(std::hypot(px + .5f - x, py + .5f - y), r) * .75f;   // не до конца: краска ложится слоями и смешивается с тем, что под ней
            if (a <= 0) continue;
            float* v = &g_v[(size_t(py) * MW + px) * PW];
            for (int k = 0; k < PW; ++k) v[k] += (g_bv[k] - v[k]) * a;
        }
    markDirty(x0, y0, x1, y1);
}

void smudge(float fx, float fy, float x, float y) {   // растушка: тянем краску с прошлого места на новое
    int r = (int)std::ceil(g_size), D = 2 * r + 1;
    std::vector<float> src(size_t(D) * D * PW, 0.f);
    std::vector<char> has(size_t(D) * D, 0);
    for (int j = 0; j < D; ++j)
        for (int i = 0; i < D; ++i) {
            int sx = (int)std::lround(fx) - r + i, sy = (int)std::lround(fy) - r + j;
            if (sx < 0 || sy < 0 || sx >= MW || sy >= MH) continue;
            std::memcpy(&src[(size_t(j) * D + i) * PW], &g_v[(size_t(sy) * MW + sx) * PW], sizeof(float) * PW);
            has[size_t(j) * D + i] = 1;
        }
    int bx = (int)std::lround(x) - r, by = (int)std::lround(y) - r;
    for (int j = 0; j < D; ++j)
        for (int i = 0; i < D; ++i) {
            int px = bx + i, py = by + j;
            if (px < 0 || py < 0 || px >= MW || py >= MH || !has[size_t(j) * D + i]) continue;
            const float* s = &src[(size_t(j) * D + i) * PW];
            // тянется краска, а не пустая бумага: чистое место не стирает то, на что его натащили
            float t = std::min(.6f, falloff(std::hypot(float(i - r), float(j - r)), g_size)) * std::clamp(s[pig::N + 1] * 1.5f, 0.f, 1.f);
            if (t <= 0) continue;
            float* v = &g_v[(size_t(py) * MW + px) * PW];
            for (int k = 0; k < PW; ++k) v[k] += (s[k] - v[k]) * t;
        }
    markDirty(bx, by, bx + D, by + D);
}

void pickAt(float x, float y) {   // пипетка: цвет смеси (на бумаге) становится основным цветом
    int cx = std::clamp((int)x, 0, MW - 1), cy = std::clamp((int)y, 0, MH - 1);
    const uint8_t* o = &g_rgba[(size_t(cy) * MW + cx) * 4];
    float c[3] = {o[0] / 255.f, o[1] / 255.f, o[2] / 255.f};
    setColor(c);
}
}   // namespace

void mixerSave() {
    if (!g_ready || !g_dirtyFile) return;
    std::string fp = filePath();
    if (fp.empty()) return;
    std::vector<uint8_t> out(size_t(MW) * MH * 4);   // краска без бумаги, прозрачность — где пусто
    for (size_t i = 0; i < size_t(MW) * MH; ++i) {
        float p[4];
        pig::dec(&g_v[i * PW], p);
        float a = p[3] / 255;
        uint8_t* o = &out[i * 4];
        for (int c = 0; c < 3; ++c) o[c] = (uint8_t)std::clamp(a > 1e-3f ? p[c] / a + .5f : 0.f, 0.f, 255.f);
        o[3] = (uint8_t)std::clamp(p[3] + .5f, 0.f, 255.f);
    }
    if (stbi_write_png(fp.c_str(), MW, MH, 4, out.data(), MW * 4)) g_dirtyFile = false;
}

void mixerSection() {
    if (!g_ready) load();
    grpBegin("mixer");
    float w = ImGui::GetContentRegionAvail().x, h = std::floor(w * MH / MW);
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##mixpad", ImVec2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImVec2 mp = ImGui::GetIO().MousePos;
    float k = MW / w, x = (mp.x - a.x) * k, y = (mp.y - a.y) * k;
    bool pick = ImGui::IsItemClicked(ImGuiMouseButton_Right) || (ImGui::IsItemClicked(ImGuiMouseButton_Left) && ImGui::GetIO().KeyAlt);
    if (pick) pickAt(x, y);
    else if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {   // начало мазка: запомнить для «отменить», взять краску основного цвета
        g_undo = g_v; g_canUndo = true;
        float p[4] = {app.color[0] * 255, app.color[1] * 255, app.color[2] * 255, 255};
        pig::enc(p, g_bv);
        g_down = true; g_lx = x; g_ly = y;
        if (g_mode == 0) dab(x, y);
    }
    if (g_down && act && ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt) {
        float dx = x - g_lx, dy = y - g_ly, d = std::hypot(dx, dy), step = std::max(1.f, g_size * (g_mode == 0 ? .25f : .1f));   // растушка — частыми шагами, без полос
        int n = (int)(d / step);
        for (int i = 1; i <= n; ++i) {
            float px = g_lx + dx * i / n, py = g_ly + dy * i / n;
            if (g_mode == 0) dab(px, py); else smudge(px - dx / n, py - dy / n, px, py);
        }
        if (n > 0) { g_lx = x; g_ly = y; }
    }
    if (g_down && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { g_down = false; g_dirtyFile = true; saveSettings(); }
    upload();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImageRounded((ImTextureID)(intptr_t)g_tex.tex, a, ImVec2(a.x + w, a.y + h), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 8 * S);
    dl->AddRect(a, ImVec2(a.x + w, a.y + h), P.edge, R_MD * S);
    if (hov || act) {   // круг кисти; с Alt — пипетка
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        bool alt = ImGui::GetIO().KeyAlt;
        float rs = alt ? 5 * S : g_size / k;
        dl->PushClipRect(a, ImVec2(a.x + w, a.y + h), true);
        dl->AddCircle(mp, rs, IM_COL32(255, 255, 255, 200), 0, 2.5f * S);
        dl->AddCircle(mp, rs, IM_COL32(30, 30, 30, 220), 0, 1.2f * S);
        dl->PopClipRect();
        if (!act) tip(g_mode == 0 ? "Краска основного цвета.\nПравая кнопка или Alt+щелчок — взять цвет смеси" : "Растушка: тянет и смешивает краску.\nПравая кнопка или Alt+щелчок — взять цвет смеси");
    }
    ImGui::Dummy(ImVec2(0, 2 * S));
    float sp = 6 * S, bh = ImGui::GetFrameHeight();
    float ib = bh + 4 * S, availW = ImGui::GetContentRegionAvail().x, segW = availW - 2 * (ib + sp);
    ImVec2 row = ImGui::GetCursorScreenPos();
    auto iconBtn = [&](const char* id, Icon ic, const char* t, bool enabled, float x) {
        ImVec2 p(x, row.y);
        ImGui::SetCursorScreenPos(p);
        ImGui::BeginDisabled(!enabled);
        bool r = ImGui::InvisibleButton(id, ImVec2(ib, bh));
        ImGui::EndDisabled();
        bool hv = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        dl->AddRectFilled(p, ImVec2(p.x + ib, p.y + bh), hv && enabled ? P.hv : P.fill, R_MD * S);
        drawIcon(dl, ImVec2(p.x + ib / 2, p.y + bh / 2), 16 * S, ic, enabled ? P.ink : withA(P.mut, .5f));
        if (hv) tip(t);
        return r;
    };
    // справа две кнопки, слева — переключатель режима; всё в одну строку
    if (iconBtn("mixundo", I_UNDO, "Отменить последний мазок в смесителе", g_canUndo, row.x + availW - 2 * ib - sp)) {
        std::swap(g_v, g_undo); markDirty(0, 0, MW, MH); g_dirtyFile = true; saveSettings();
    }
    if (iconBtn("mixclear", I_TRASH, "Очистить смеситель (отменяется соседней кнопкой)", true, row.x + availW - ib)) {
        g_undo = g_v; g_canUndo = true;
        std::fill(g_v.begin(), g_v.end(), 0.f); markDirty(0, 0, MW, MH); g_dirtyFile = true; saveSettings();
    }
    ImGui::SetCursorScreenPos(row);
    static const char* modes[2] = {"Краска", "Растушка"};
    segmented("mixmode", modes, 2, &g_mode, segW);
    if (slider("Размер кисти", &g_size, 4, 60, "%.0f", g_size, "Радиус кисти смесителя")) {}
    grpEnd();
}

// Проверка для тестов: жёлтый мазок, поверх синий, растушка; в лог — цвета.
void mixerTest() {
    if (!g_ready) load();
    std::fill(g_v.begin(), g_v.end(), 0.f);
    auto stroke = [&](float r, float g, float b, float y, int mode) {
        float p[4] = {r, g, b, 255};
        pig::enc(p, g_bv);
        g_mode = mode;
        for (float x = 60; x < 420; x += 3) mode == 0 ? dab(x, y) : smudge(x - 3, y, x, y);
    };
    g_size = 30;
    stroke(245, 205, 40, 130, 0);
    g_size = 22;
    stroke(30, 80, 190, 150, 0);   // поверх жёлтого, чуть ниже: смешивается на краю и через подхват
    for (int k = 0; k < 6; ++k) { g_size = 16; float p[4]; (void)p; for (float x = 200; x < 300; x += 3) smudge(x, 120 + k * 8, x, 150 - k * 4); }
    g_mode = 0; g_size = 14;
    shade(0, 0, MW, MH); markDirty(0, 0, MW, MH);
    auto at = [&](int x, int y) { const uint8_t* o = &g_rgba[(size_t(y) * MW + x) * 4]; SDL_Log("mixer %d,%d = %d %d %d", x, y, o[0], o[1], o[2]); };
    at(100, 110); at(100, 145); at(100, 170); at(250, 140); at(380, 170);
    g_dirtyFile = true;
}
