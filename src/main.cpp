// Molbert — быстрая минималистичная рисовалка.
#include "app.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <mutex>
#include "gl.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "stb_image.h"
#include "stb_image_write.h"

App app;

static const std::vector<Action> ACTS = {
    {"brush", "Кисть", "B", false, false, "Кисть"},
    {"eraser", "Ластик / обратно к кисти", "E", false, false, "Ластик"},
    {"pick", "Пипетка", "I"},
    {"fill", "Заливка", "G", false, false, "Заливка"},
    {"hand", "Рука", "H"},
    {"holdHand", "Рука, пока зажата", "Space", true},
    {"holdPick", "Пипетка, пока зажата", "Alt", true},
    {"holdColor", "Цветовой круг, пока зажат", "C", true},
    {"colorWheel", "Цветовой круг (открыть/закрыть)", "Shift+C", false, false, "Палитра"},
    {"holdZoom", "Зум: зажать и вести вверх-вниз", "Shift", true},
    {"holdSize", "Размер кисти: зажать и вести влево-вправо", "Ctrl+Shift", true},
    {"holdRot", "Поворот: зажать и вести влево-вправо", "Shift+Alt", true},
    {"holdOp", "Непрозрачность: зажать и вести влево-вправо", "Ctrl+Alt", true},
    {"undo", "Отменить", "Ctrl+Z", false, true},
    {"redo", "Вернуть", "Ctrl+Shift+Z", false, true},
    {"redo2", "Вернуть (ещё)", "Ctrl+Y", false, true, "Вернуть"},
    {"smaller", "Кисть меньше", "[", false, true, "Меньше"},
    {"bigger", "Кисть больше", "]", false, true, "Больше"},
    {"opLess", "Кисть прозрачнее", "Shift+[", false, true, "Прозрачнее"},
    {"opMore", "Кисть плотнее", "Shift+]", false, true, "Плотнее"},
    {"swap", "Предыдущий цвет", "X", false, false, "Прошлый цвет"},
    {"zoomIn", "Приблизить", "=", false, true},
    {"zoomOut", "Отдалить", "-", false, true},
    {"fit", "Вписать холст", "0", false, false, "Вписать"},
    {"zoom100", "Масштаб 100%", "Ctrl+1", false, false, "100%"},
    {"rotL", "Повернуть влево", ",", false, true, "Влево"},
    {"rotR", "Повернуть вправо", ".", false, true, "Вправо"},
    {"rot0", "Сбросить поворот", "/", false, false, "Поворот 0°"},
    {"flip", "Отразить вид", "M", false, false, "Отразить"},
    {"lNew", "Новый слой", "Shift+N", false, false, "Новый слой"},
    {"lClear", "Очистить слой", "Delete", false, false, "Очистить"},
    {"lMerge", "Объединить с нижним", "Ctrl+E", false, false, "Объединить"},
    {"lUp", "Выбрать слой выше", "Shift+Up", false, false, "Слой выше"},
    {"lDown", "Выбрать слой ниже", "Shift+Down", false, false, "Слой ниже"},
    {"zen", "Только холст и инструменты", "Tab", false, false, "Только холст"},
    {"new", "Новый холст", "Ctrl+N", false, false, "Новый"},
    {"open", "Открыть", "Ctrl+O"},
    {"save", "Сохранить", "Ctrl+S"},
    {"saveAs", "Сохранить как", "Ctrl+Shift+S", false, false, "Сохранить как"},
    {"export", "Экспорт", "Ctrl+Shift+E"},
    {"paste", "Вставить картинку из буфера", "Ctrl+V", false, false, "Вставить"},
    {"import", "Импорт картинки слоем", "Ctrl+Shift+I", false, false, "Картинка"},
    {"settings", "Настройки", "Ctrl+,", false, false, "Настройки"},
    {"keys", "Горячие клавиши", "F1", false, false, "Клавиши"},
    {"radialSetup", "Настроить радиальное меню", "F2", false, false, "Меню ПКМ"},
    {"p1", "Кисть №1", "1"}, {"p2", "Кисть №2", "2"}, {"p3", "Кисть №3", "3"},
    {"p4", "Кисть №4", "4"}, {"p5", "Кисть №5", "5"}, {"p6", "Кисть №6", "6"},
    {"p7", "Кисть №7", "7"}, {"p8", "Кисть №8", "8"}, {"p9", "Кисть №9", "9"},
};
const std::vector<Action>& actions() { return ACTS; }

static double now() { return SDL_GetTicks() / 1000.0; }
void showToast(const std::string& s) { app.toast = s; app.toastUntil = now() + 2.0; }
void showHud(float x, float y, const std::string& s) { app.hud = s; app.hudX = x; app.hudY = y; app.hudUntil = now() + 0.7; }

// ---------------------------------------------------------------- вид
static void docToScreen(float px, float py, float& sx, float& sy) {
    float c = std::cos(app.v.r * 3.14159265f / 180), s = std::sin(app.v.r * 3.14159265f / 180);
    float zx = app.v.z * (app.v.f ? -1 : 1), z = app.v.z;
    sx = app.v.x + c * px * zx - s * py * z;
    sy = app.v.y + s * px * zx + c * py * z;
}
static void screenToDoc(float sx, float sy, float& px, float& py) {
    float c = std::cos(app.v.r * 3.14159265f / 180), s = std::sin(app.v.r * 3.14159265f / 180);
    float zx = app.v.z * (app.v.f ? -1 : 1), z = app.v.z;
    float dx = sx - app.v.x, dy = sy - app.v.y;
    px = (c * dx + s * dy) / zx;
    py = (-s * dx + c * dy) / z;
}
void toScreen(float px, float py, float& sx, float& sy) { docToScreen(px, py, sx, sy); }
void toDoc(float sx, float sy, float& px, float& py) { screenToDoc(sx, sy, px, py); }

static void pinAt(float px, float py, float sx, float sy) {
    app.v.x = 0; app.v.y = 0;
    float ax, ay; docToScreen(px, py, ax, ay);
    app.v.x = sx - ax; app.v.y = sy - ay;
}
void zoomAt(float sx, float sy, float z) {
    float px, py; screenToDoc(sx, sy, px, py);
    app.v.z = std::clamp(z, 0.03f, 48.f);
    pinAt(px, py, sx, sy);
}
void rotBy(float deg, bool reset) {
    float cx = app.winW * .5f, cy = app.winH * .5f, px, py;
    screenToDoc(cx, cy, px, py);
    app.v.r = reset ? 0 : std::fmod(std::fmod(app.v.r + deg, 360.f) + 360.f, 360.f);
    pinAt(px, py, cx, cy);
}
void flipView() {
    float cx = app.winW * .5f, cy = app.winH * .5f, px, py;
    screenToDoc(cx, cy, px, py);
    app.v.f = !app.v.f;
    pinAt(px, py, cx, cy);
}
void fitView() {
    float sc = SDL_GetWindowDisplayScale(app.win) * app.uiScale;
    bool wide = app.winW > 760 * sc;
    float l = wide ? 70 * sc : 0, r = (wide && !app.zen) ? app.winW - 306 * sc : (float)app.winW;
    float top = app.titleH, hh = app.winH - top;
    app.v.r = 0; app.v.f = false;
    app.v.z = std::min({(r - l - 40 * sc) / app.cv.w, (hh - 80 * sc) / (float)app.cv.h, 4.f});
    app.v.x = l + (r - l - app.cv.w * app.v.z) / 2;
    app.v.y = top + (hh - app.cv.h * app.v.z) / 2;
}

// ---------------------------------------------------------------- цвет и кисти
void setColor(const float c[3]) { for (int i = 0; i < 3; ++i) app.color[i] = std::clamp(c[i], 0.f, 1.f); }
void addRecent() {
    std::array<float, 3> c{app.color[0], app.color[1], app.color[2]};
    auto same = [&](const std::array<float, 3>& o) { return std::fabs(o[0] - c[0]) + std::fabs(o[1] - c[1]) + std::fabs(o[2] - c[2]) < .004f; };
    if (!app.recent.empty() && same(app.recent[0])) return;
    app.recent.erase(std::remove_if(app.recent.begin(), app.recent.end(), same), app.recent.end());
    app.recent.insert(app.recent.begin(), c);
    if (app.recent.size() > 16) app.recent.resize(16);
}
void selectBrush(int i) {
    if (i < 0 || i >= (int)app.brushes.size()) return;
    app.cur = i;
    if (!app.brushes[i].erase) app.prev = i;
    app.tool = "draw";
}
void toggleEraser() {
    if (app.brushes[app.cur].erase && app.tool == "draw") { selectBrush(app.prev); return; }
    int e = -1;
    for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].erase) { e = i; break; }
    if (e < 0) { app.brushes.push_back(defaultBrushes()[4]); e = (int)app.brushes.size() - 1; }
    selectBrush(e);
}

// Форма кисти хранится как RGBA 256×256. Из неё делаются две текстуры:
// маска (для обычной кисти, красится цветом кисти) и цветная (для штампа).
TipTex tipTexture(const std::string& name) {
    if (name.empty()) return {};
    auto it = app.tips.find(name);
    if (it != app.tips.end()) return it->second;
    TipTex t;
    size_t n = 0;
    void* d = SDL_LoadFile((app.prefDir + name).c_str(), &n);
    if (d) {
        int w, h, c;
        uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
        SDL_free(d);
        if (img) {
            size_t N = size_t(w) * h;
            bool opaque = true;
            for (size_t i = 0; i < N; ++i) if (img[i * 4 + 3] < 250) { opaque = false; break; }
            std::vector<uint8_t> mask(N * 4, 0), col(N * 4);
            for (size_t i = 0; i < N; ++i) {
                const uint8_t* p = img + i * 4;
                float lum = (p[0] * .3f + p[1] * .59f + p[2] * .11f) / 255.f;
                // непрозрачная картинка: тёмное = краска, белый фон уходит
                mask[i * 4 + 3] = opaque ? (uint8_t)std::lround((1 - lum) * 255) : p[3];
                float a = opaque ? std::clamp((1.f - lum) / .06f, 0.f, 1.f) : p[3] / 255.f;
                for (int k = 0; k < 3; ++k) col[i * 4 + k] = (uint8_t)std::lround(p[k] * a);
                col[i * 4 + 3] = (uint8_t)std::lround(a * 255);
            }
            stbi_image_free(img);
            Tex m = makeTex(w, h, false, mask.data()), cc = makeTex(w, h, false, col.data());
            glDeleteFramebuffers(1, &m.fbo); glDeleteFramebuffers(1, &cc.fbo);   // FBO не нужны
            t.mask = m.tex; t.color = cc.tex;
        }
    }
    app.tips[name] = t;
    return t;
}

static void pngToVec(void* ctx, void* data, int size) {
    auto* v = (std::vector<uint8_t>*)ctx;
    v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
}

static std::string fileStem(const std::string& p) {
    auto s = p.find_last_of("/\\");
    std::string n = s == std::string::npos ? p : p.substr(s + 1);
    auto dot = n.rfind('.');
    if (dot != std::string::npos) n.resize(dot);
    for (auto& ch : n) if (ch == '\t' || ch == '|' || ch == '\n') ch = ' ';
    return n.empty() ? "Кисть" : n;
}

void loadTipFromImage(const std::string& path, int mode) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) { showToast("Не удалось открыть картинку"); return; }
    int w, h, c;
    uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
    SDL_free(d);
    if (!img) { showToast("Формат картинки не поддерживается"); return; }
    bool opaque = true;
    for (size_t i = 3; i < size_t(w) * h * 4; i += 4) if (img[i] < 250) { opaque = false; break; }
    const int N = 256;
    std::vector<uint8_t> out(N * N * 4, 0);
    if (opaque) for (size_t i = 0; i < out.size(); ++i) out[i] = 255;   // белые поля у непрозрачной картинки
    float s = std::min((float)N / w, (float)N / h);
    float ox = (N - w * s) / 2, oy = (N - h * s) / 2;
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {   // уменьшение усреднением 3×3
        float acc[4] = {0, 0, 0, 0}; int cnt = 0;
        for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) {
            float sx = (x - ox + (i + .5f) / 3) / s, sy = (y - oy + (j + .5f) / 3) / s;
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            const uint8_t* p = img + (size_t(sy) * w + size_t(sx)) * 4;
            for (int k = 0; k < 4; ++k) acc[k] += p[k];
            ++cnt;
        }
        if (cnt) for (int k = 0; k < 4; ++k) out[(size_t(y) * N + x) * 4 + k] = (uint8_t)std::lround(acc[k] / cnt);
    }
    stbi_image_free(img);
    std::vector<uint8_t> png;
    stbi_write_png_to_func(pngToVec, &png, N, N, 4, out.data(), N * 4);
    std::string name = "tip_" + std::to_string(SDL_GetTicksNS()) + ".png";
    if (!SDL_SaveFile((app.prefDir + name).c_str(), png.data(), png.size())) { showToast("Не удалось сохранить форму"); return; }
    if (mode == 0) { app.brushes[app.cur].tip = name; showToast("Форма кисти обновлена"); return; }
    Brush b;
    b.name = fileStem(path);
    b.tip = name;
    if (mode == 1) { b.size = 40; b.op = 1; b.flow = .8f; b.sp = .25f; b.ps = true; b.po = false; }
    else { b.size = 220; b.op = 1; b.flow = 1; b.sp = 1; b.ps = false; b.po = false; b.keep = true; b.single = true; }
    app.brushes.push_back(b);
    selectBrush((int)app.brushes.size() - 1);
    showToast(mode == 1 ? "Новая кисть из картинки" : "Новый штамп: один клик — один отпечаток");
}

// ---------------------------------------------------------------- вставка картинки с размещением
static bool placeBegin(uint8_t* img, int w, int h, const std::string& name) {
    if (!img || w < 1 || h < 1) return false;
    placeCancel();
    Place& p = app.place;
    p.rgba.assign(img, img + size_t(w) * h * 4);
    p.w = w; p.h = h; p.name = name; p.flip = false; p.drag = 0;
    Tex t = makeTex(w, h, false, p.rgba.data());
    glDeleteFramebuffers(1, &t.fbo);
    p.tex = t.tex;
    float cw = (float)app.cv.w, ch = (float)app.cv.h;
    p.sc = std::min(1.f, .8f * std::min(cw / w, ch / h));   // большая картинка — уменьшаем, чтобы влезла
    float sx = app.winW * .5f, sy = app.titleH + (app.winH - app.titleH) * .5f, dx, dy;   // центр — там, куда смотрим
    screenToDoc(sx, sy, dx, dy);
    p.cx = std::clamp(dx, 0.f, cw); p.cy = std::clamp(dy, 0.f, ch);
    p.active = true;
    app.tool = "draw";
    showToast("Тяните за середину или углы. Enter — применить, Esc — отмена");
    return true;
}

bool placeFromFile(const std::string& path) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) return false;
    int w, h, c;
    uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
    SDL_free(d);
    bool ok = placeBegin(img, w, h, fileStem(path));
    if (img) stbi_image_free(img);
    return ok;
}

bool placeFromClipboard() {
    for (const char* mt : {"image/png", "image/bmp", "image/jpeg"}) {
        if (!SDL_HasClipboardData(mt)) continue;
        size_t n = 0;
        void* d = SDL_GetClipboardData(mt, &n);
        if (!d) continue;
        int w, h, c;
        uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
        SDL_free(d);
        if (!img) continue;
        bool ok = placeBegin(img, w, h, "Вставка");
        stbi_image_free(img);
        if (ok) return true;
    }
    if (SDL_HasClipboardText()) {   // в буфере путь к файлу картинки
        char* t = SDL_GetClipboardText();
        std::string s = t ? t : "";
        SDL_free(t);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        if (s.size() > 1 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
        if (!s.empty() && placeFromFile(s)) return true;
    }
    showToast("В буфере обмена нет картинки");
    return false;
}

void placeCancel() {
    Place& p = app.place;
    if (p.tex) glDeleteTextures(1, &p.tex);
    p.tex = 0; p.active = false; p.rgba.clear(); p.drag = 0;
    if (app.mode == M_PLACE) app.mode = M_NONE;
}

void placeFitCanvas() {
    Place& p = app.place;
    if (!p.active) return;
    p.sc = std::min((float)app.cv.w / p.w, (float)app.cv.h / p.h);
    p.cx = app.cv.w * .5f; p.cy = app.cv.h * .5f;
}

// Растеризуем с усреднением (при уменьшении) и билинейно (при увеличении) в новый слой.
void placeCommit() {
    Place& p = app.place;
    if (!p.active) return;
    Canvas& cv = app.cv;
    float hw = p.w * p.sc / 2, hh = p.h * p.sc / 2;
    int x0 = std::max(0, (int)std::floor(p.cx - hw)), y0 = std::max(0, (int)std::floor(p.cy - hh));
    int x1 = std::min(cv.w, (int)std::ceil(p.cx + hw)), y1 = std::min(cv.h, (int)std::ceil(p.cy + hh));
    if (x1 <= x0 || y1 <= y0) { showToast("Картинка за пределами холста"); placeCancel(); return; }
    std::vector<float> src(size_t(p.w) * p.h * 4);   // premultiplied
    for (size_t i = 0; i < size_t(p.w) * p.h; ++i) {
        float a = p.rgba[i * 4 + 3] / 255.f;
        for (int k = 0; k < 3; ++k) src[i * 4 + k] = p.rgba[i * 4 + k] * a;
        src[i * 4 + 3] = p.rgba[i * 4 + 3];
    }
    auto at = [&](int x, int y, int k) { x = std::clamp(x, 0, p.w - 1); y = std::clamp(y, 0, p.h - 1); return src[(size_t(y) * p.w + x) * 4 + k]; };
    int sub = std::clamp((int)std::ceil(1.f / p.sc), 1, 8);
    Rect r{x0, y0, x1, y1};
    std::vector<uint8_t> out(size_t(r.w()) * r.h() * 4, 0);
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        float acc[4] = {0, 0, 0, 0};
        for (int j = 0; j < sub; ++j) for (int i = 0; i < sub; ++i) {
            float dx = x + (i + .5f) / sub, dy = y + (j + .5f) / sub;
            float u = (dx - (p.cx - hw)) / p.sc - .5f, v = (dy - (p.cy - hh)) / p.sc - .5f;
            if (u < -.5f || v < -.5f || u > p.w - .5f || v > p.h - .5f) continue;
            if (p.flip) u = p.w - 1 - u;
            int ux = (int)std::floor(u), vy = (int)std::floor(v);
            float fx = u - ux, fy = v - vy;
            for (int k = 0; k < 4; ++k)
                acc[k] += (at(ux, vy, k) * (1 - fx) + at(ux + 1, vy, k) * fx) * (1 - fy) + (at(ux, vy + 1, k) * (1 - fx) + at(ux + 1, vy + 1, k) * fx) * fy;
        }
        uint8_t* o = &out[(size_t(y - y0) * r.w() + (x - x0)) * 4];
        for (int k = 0; k < 4; ++k) o[k] = (uint8_t)std::clamp(std::lround(acc[k] / (sub * sub)), 0L, 255L);
    }
    auto L = cv.makeLayer(p.name.empty() ? "Картинка" : p.name);
    cv.putPixels(*L, r, out);
    cv.addLayer(L);
    placeCancel();
    showToast("Картинка добавлена новым слоем");
}

// ---------------------------------------------------------------- файлы
struct DlgResult { int kind; std::string path; };
static std::mutex dlgMx;
static std::vector<DlgResult> dlgQueue;

static void SDLCALL dlgCallback(void* ud, const char* const* list, int) {
    std::lock_guard<std::mutex> lk(dlgMx);   // пустой путь = окно закрыли без выбора
    dlgQueue.push_back({(int)(intptr_t)ud, (list && list[0]) ? list[0] : ""});
}

const char* kExportExt[5] = {"png", "jpg", "bmp", "tga", "psd"};
const char* kExportName[5] = {"PNG", "JPEG", "BMP", "TGA", "PSD (со слоями)"};

void openFileDialog(int kind) {
    static const SDL_DialogFileFilter fOpen[] = {{"Рисунки", "molbert;png;jpg;jpeg;bmp;tga;gif;psd"}, {"Все файлы", "*"}};
    static const SDL_DialogFileFilter fImg[] = {{"Картинки", "png;jpg;jpeg;bmp;tga;gif;psd"}};
    static const SDL_DialogFileFilter fProj[] = {{"Проект Molbert", "molbert"}};
    static SDL_DialogFileFilter fExp[1];
    void* ud = (void*)(intptr_t)kind;
    switch (kind) {
    case 0: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fOpen, 2, nullptr, false); break;
    case 1: case 4: case 5: case 6: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fImg, 1, nullptr, false); break;
    case 2: SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, fProj, 1, app.docPath.empty() ? nullptr : app.docPath.c_str()); break;
    case 3:
        fExp[0] = {kExportName[app.exportFmt], kExportExt[app.exportFmt]};
        SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, fExp, 1, nullptr);
        break;
    }
}

static bool hasExt(std::string p, const char* ext) {
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    std::string e = ext;
    return p.size() >= e.size() && p.compare(p.size() - e.size(), e.size(), e) == 0;
}

static bool isProject(const std::string& p) { return hasExt(p, ".molbert"); }

void addRecentFile(const std::string& p) {
    auto& r = app.recentFiles;
    r.erase(std::remove(r.begin(), r.end(), p), r.end());
    r.insert(r.begin(), p);
    if (r.size() > 8) r.resize(8);
    saveSettings();
}

void openPath(const std::string& p) {
    bool proj = isProject(p);
    bool ok = proj ? app.cv.loadProject(p) : app.cv.openImageAsDoc(p);
    if (ok) {
        app.docPath = proj ? p : "";
        fitView();
        showToast("Открыто");
        addRecentFile(p);
        app.showStart = false;
    } else {
        showToast("Не удалось открыть файл");
        SDL_PathInfo info;
        if (!SDL_GetPathInfo(p.c_str(), &info)) {   // файла больше нет — убираем из недавних
            auto& r = app.recentFiles;
            r.erase(std::remove(r.begin(), r.end(), p), r.end());
        }
    }
}

static void processDialogs() {
    std::vector<DlgResult> q;
    { std::lock_guard<std::mutex> lk(dlgMx); q.swap(dlgQueue); }
    for (auto& r : q) {
        std::string p = r.path;
        if (p.empty()) { if (r.kind == 2) app.afterSave.clear(); continue; }
        switch (r.kind) {
        case 0: openPath(p); break;
        case 1: if (!placeFromFile(p)) showToast("Не удалось открыть картинку"); break;
        case 2:
            if (!hasExt(p, ".molbert")) p += ".molbert";
            if (app.cv.saveProject(p)) {
                app.docPath = p; addRecentFile(p); showToast("Сохранено");
                if (!app.afterSave.empty()) runPending(app.afterSave);
            } else showToast("Не удалось сохранить");
            app.afterSave.clear();
            break;
        case 3: {
            std::string ext = std::string(".") + kExportExt[app.exportFmt];
            if (!hasExt(p, ext.c_str()) && !(app.exportFmt == 1 && hasExt(p, ".jpeg"))) p += ext;
            bool ok = app.cv.saveImage(p, app.exportFmt, app.jpgQ, app.exportBg);
            showToast(ok ? std::string("Экспортировано: ") + kExportName[app.exportFmt] : "Не удалось экспортировать");
            break;
        }
        case 4: loadTipFromImage(p, 0); break;
        case 5: loadTipFromImage(p, 1); break;
        case 6: loadTipFromImage(p, 2); break;
        }
    }
}

void saveProject(bool as) {
    if (as || app.docPath.empty()) { openFileDialog(2); return; }
    if (app.cv.saveProject(app.docPath)) { addRecentFile(app.docPath); showToast("Сохранено"); }
    else showToast("Не удалось сохранить");
}

// Заголовок для панели задач Windows (в самом окне рисуется своя строка заголовка).
void updateTitle() {
    static std::string last;
    std::string name = "без названия";
    if (!app.docPath.empty()) {
        auto s = app.docPath.find_last_of("/\\");
        name = s == std::string::npos ? app.docPath : app.docPath.substr(s + 1);
    }
    std::string t = name + (app.cv.modified ? " •" : "") + " — Molbert";
    if (t != last) { SDL_SetWindowTitle(app.win, t.c_str()); last = t; }
}

// ---------------------------------------------------------------- горячие клавиши
static std::string keyName(SDL_Scancode sc) {
    switch (sc) {
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT:
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: case SDL_SCANCODE_LGUI: case SDL_SCANCODE_RGUI: return "";
    default: break;
    }
    const char* n = SDL_GetScancodeName(sc);
    return n && *n ? n : "Key" + std::to_string((int)sc);
}
static std::string modStr(SDL_Keymod m) {
    std::string s;
    auto add = [&](const char* x) { if (!s.empty()) s += "+"; s += x; };
    if (m & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) add("Ctrl");
    if (m & SDL_KMOD_SHIFT) add("Shift");
    if (m & SDL_KMOD_ALT) add("Alt");
    return s;
}
static std::string combo(SDL_Scancode sc, SDL_Keymod m) {
    std::string s = modStr(m), k = keyName(sc);
    if (!k.empty()) { if (!s.empty()) s += "+"; s += k; }
    return s;
}
const char* comboHuman(const std::string& c) { return c.empty() ? "—" : c.c_str(); }

static const Action* findAction(const std::string& c) {
    if (c.empty()) return nullptr;
    for (auto& a : ACTS) if (app.binds[a.id] == c) return &a;
    return nullptr;
}

static std::string holdTool(const std::string& id) {
    if (id == "holdHand") return "hand";
    if (id == "holdPick") return "pick";
    if (id == "holdZoom") return "zoom";
    if (id == "holdSize") return "size";
    if (id == "holdRot") return "rot";
    if (id == "holdOp") return "opac";
    return "";
}
std::string curTool() { std::string t = holdTool(app.hold); return t.empty() ? app.tool : t; }
static bool isAdj(const std::string& t) { return t == "zoom" || t == "size" || t == "rot" || t == "opac"; }

std::string adjText(const std::string& t) {
    char b[64];
    const Brush& br = app.brushes[app.cur];
    if (t == "zoom") std::snprintf(b, sizeof b, "%d%%", (int)std::lround(app.v.z * 100));
    else if (t == "rot") std::snprintf(b, sizeof b, "%d°", (int)std::lround(app.v.r));
    else if (t == "size") std::snprintf(b, sizeof b, br.size < 10 ? "%.1f px" : "%.0f px", br.size);
    else std::snprintf(b, sizeof b, "%d%%", (int)std::lround(br.op * 100));
    return b;
}

static void adjEnd() { app.adj.on = false; saveSettings(); }
static void adjStart(const std::string& t, float x, float y) {
    Adjust& a = app.adj;
    a.on = true; a.t = t; a.sx = x; a.sy = y;
    screenToDoc(x, y, a.dx, a.dy);
    a.z0 = app.v.z; a.r0 = app.v.r; a.s0 = app.brushes[app.cur].size; a.o0 = app.brushes[app.cur].op;
    if (t == "size") { app.hx = x; app.hy = y; }
    showHud(x, y, adjText(t));
}
static void adjMove(float x, float y) {
    Adjust& a = app.adj;
    float dx = x - a.sx, dy = y - a.sy;
    Brush& b = app.brushes[app.cur];
    if (a.t == "zoom") { app.v.z = std::clamp(a.z0 * std::exp(-dy * .008f), .03f, 48.f); pinAt(a.dx, a.dy, a.sx, a.sy); }
    else if (a.t == "rot") { app.v.r = std::fmod(std::fmod(a.r0 + dx * .4f, 360.f) + 360.f, 360.f); pinAt(a.dx, a.dy, a.sx, a.sy); }
    else if (a.t == "size") b.size = std::clamp(a.s0 * std::exp(dx * .008f), 1.f, 2000.f);
    else b.op = std::clamp(a.o0 + dx * .003f, .01f, 1.f);
    showHud(a.sx, a.sy, adjText(a.t));
}

static void syncHold() {
    if (app.cv.drawing || app.mode == M_ADJ) return;
    std::string h;
    if (!app.keyHoldScancode.empty()) {
        for (auto& a : ACTS) if (a.hold && app.binds[a.id] == app.keyHoldScancode) h = a.id;
    }
    if (h.empty()) {
        std::string m = modStr(SDL_GetModState());
        if (!m.empty()) for (auto& a : ACTS) if (a.hold && app.binds[a.id] == m) { h = a.id; break; }
    }
    if (h == "holdColor" && app.hold != "holdColor") openWheel(app.hx, app.hy, false);
    if (app.hold == "holdColor" && h != "holdColor" && app.wheel.open && !app.wheel.sticky && app.mode != M_WHEEL) app.wheel.open = false;
    app.hold = h;
    if (app.adj.on && app.mode != M_ADJ && curTool() != app.adj.t) adjEnd();
}

static void bump(bool size, float f) {
    Brush& b = app.brushes[app.cur];
    if (size) b.size = std::clamp(b.size * f, 1.f, 2000.f);
    else b.op = std::clamp(b.op + f, .01f, 1.f);
    showHud(app.hx, app.hy - 30, adjText(size ? "size" : "opac"));
}

std::vector<std::string> radialChoices() {
    std::vector<std::string> v;
    for (auto& a : ACTS) if (!a.hold && std::string(a.id).size() > 2 && a.id[0] != 'p') v.push_back(a.id);
    for (auto& a : ACTS) if (a.id[0] == 'p' && std::string(a.id).size() == 2) v.push_back(a.id);
    for (auto& b : app.brushes) v.push_back("brush:" + b.name);
    return v;
}

std::string itemLabel(const std::string& id) {
    if (id.rfind("brush:", 0) == 0) return id.substr(6);
    if (id.size() == 2 && id[0] == 'p') {
        int i = id[1] - '1';
        return i < (int)app.brushes.size() ? app.brushes[i].name : "Кисть №" + id.substr(1);
    }
    for (auto& a : ACTS) if (id == a.id) return a.shortLabel ? a.shortLabel : a.label;
    return id;
}

void runItem(const std::string& id) {
    if (id.rfind("brush:", 0) == 0) {
        for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].name == id.substr(6)) { selectBrush(i); return; }
        showToast("Кисти «" + id.substr(6) + "» больше нет");
        return;
    }
    if (id == "colorWheel") { openWheel(app.radial.cx, app.radial.cy, true); return; }
    runAction(id);
}

void runAction(const std::string& id) {
    Canvas& cv = app.cv;
    float cx = app.winW * .5f, cy = app.winH * .5f;
    if (id == "brush") { if (app.brushes[app.cur].erase) selectBrush(app.prev); else app.tool = "draw"; }
    else if (id == "eraser") toggleEraser();
    else if (id == "pick") app.tool = "pick";
    else if (id == "fill") app.tool = "fill";
    else if (id == "hand") app.tool = "hand";
    else if (id == "undo") cv.undo();
    else if (id == "redo" || id == "redo2") cv.redo();
    else if (id == "smaller") bump(true, 1 / 1.12f);
    else if (id == "bigger") bump(true, 1.12f);
    else if (id == "opLess") bump(false, -.05f);
    else if (id == "opMore") bump(false, .05f);
    else if (id == "swap") { if (app.recent.size() > 1) { auto c = app.recent[1]; setColor(c.data()); addRecent(); } }
    else if (id == "zoomIn") zoomAt(cx, cy, app.v.z * 1.25f);
    else if (id == "zoomOut") zoomAt(cx, cy, app.v.z / 1.25f);
    else if (id == "fit") fitView();
    else if (id == "zoom100") zoomAt(cx, cy, 1.f);
    else if (id == "rotL") rotBy(-15);
    else if (id == "rotR") rotBy(15);
    else if (id == "rot0") rotBy(0, true);
    else if (id == "flip") flipView();
    else if (id == "lNew") cv.addLayer();
    else if (id == "lClear") cv.clearLayer();
    else if (id == "lMerge") cv.mergeDown();
    else if (id == "lUp") cv.selectLayer(cv.ai + 1);
    else if (id == "lDown") cv.selectLayer(cv.ai - 1);
    else if (id == "zen") app.zen = !app.zen;
    else if (id == "new") app.showStart = true;
    else if (id == "open") openFileDialog(0);
    else if (id == "save") saveProject(false);
    else if (id == "saveAs") saveProject(true);
    else if (id == "export") app.showExport = true;
    else if (id == "colorWheel") { if (app.wheel.open) app.wheel.open = false; else openWheel(app.hx, app.hy, true); }
    else if (id == "radialSetup") { app.showSettings = true; app.settingsTab = 3; }
    else if (id == "import") openFileDialog(1);
    else if (id == "paste") placeFromClipboard();
    else if (id == "keys") { app.showSettings = true; app.settingsTab = 2; }
    else if (id == "settings") app.showSettings = !app.showSettings;
    else if (id.size() == 2 && id[0] == 'p') selectBrush(id[1] - '1');
}

static void commitBind(const std::string& k) {
    for (auto& a : ACTS)
        if (a.id != app.capture && app.binds[a.id] == k) { app.binds[a.id] = ""; showToast(std::string("Снято с «") + a.label + "»"); }
    app.binds[app.capture] = k;
    app.capture.clear(); app.capturePend.clear();
    saveSettings();
}

static void onKey(const SDL_KeyboardEvent& e) {
    if (!app.capture.empty()) {
        const Action* a = nullptr;
        for (auto& x : ACTS) if (app.capture == x.id) a = &x;
        if (!e.down) { if (!app.capturePend.empty()) commitBind(app.capturePend); return; }
        if (e.scancode == SDL_SCANCODE_ESCAPE) { app.capture.clear(); app.capturePend.clear(); return; }
        if (e.scancode == SDL_SCANCODE_BACKSPACE) { app.binds[app.capture] = ""; app.capture.clear(); saveSettings(); return; }
        std::string k = combo(e.scancode, e.mod);
        if (keyName(e.scancode).empty()) { if (a && a->hold && k.size() >= app.capturePend.size()) app.capturePend = k; return; }
        commitBind(k);
        return;
    }
    if (e.down && app.place.active && !ImGui::GetIO().WantTextInput) {
        if (e.scancode == SDL_SCANCODE_ESCAPE) { placeCancel(); return; }
        if (e.scancode == SDL_SCANCODE_RETURN || e.scancode == SDL_SCANCODE_KP_ENTER) { placeCommit(); return; }
    }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && app.zen && !app.radial.open && !app.wheel.open && !ImGui::GetIO().WantCaptureKeyboard) {
        app.zen = false;
        return;
    }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && (app.radial.open || app.wheel.open)) {
        app.radial.open = false; app.wheel.open = false;
        if (app.mode == M_RADIAL || app.mode == M_WHEEL) app.mode = M_NONE;
        return;
    }
    if (!e.down) {
        if (!app.keyHoldScancode.empty() && combo(e.scancode, SDL_KMOD_NONE) == app.keyHoldScancode) app.keyHoldScancode.clear();
        syncHold();
        return;
    }
    if (ImGui::GetIO().WantTextInput || !app.confirmAction.empty()) return;
    if (keyName(e.scancode).empty()) { syncHold(); return; }
    std::string k = combo(e.scancode, e.mod);
    const Action* a = findAction(k);
    if (!a) return;
    if (a->hold) { if (!e.repeat) { app.keyHoldScancode = k; syncHold(); } return; }
    if (e.repeat && !a->rep) return;
    if (app.cv.drawing && a->id != std::string("smaller") && a->id != std::string("bigger")) return;
    runAction(a->id);
}

// ---------------------------------------------------------------- указатель
static float curveP(float p) { return std::pow(std::clamp(p, 0.f, 1.f), app.curve); }

static bool overUI() { return ImGui::GetIO().WantCaptureMouse; }

static void pickAt(float x, float y) {
    float px, py, c[3];
    screenToDoc(x, y, px, py);
    if (app.cv.pick(px, py, c)) setColor(c);
}

enum Btn { BL, BM, BR, BP1, BP2 };

static void openRadial(float x, float y) {
    if (app.wheel.open) app.wheel.open = false;
    if (app.adj.on) adjEnd();
    app.radial.open = true; app.radial.cx = x; app.radial.cy = y; app.radial.hover = -1;
    app.mode = M_RADIAL;
}

static void closeRadial(bool run) {
    if (!app.radial.open) return;
    int h = app.radial.hover;
    app.radial.open = false;
    if (app.mode == M_RADIAL) app.mode = M_NONE;
    if (run && h >= 0 && h < (int)app.radialItems.size()) runItem(app.radialItems[h]);
}

void openWheel(float x, float y, bool sticky) {
    app.wheel.open = true; app.wheel.sticky = sticky; app.wheel.drag = 0;
    float m = 180 * SDL_GetWindowDisplayScale(app.win);   // круг целиком в окне
    app.wheel.cx = std::clamp(x, m, std::max(m, app.winW - m));
    app.wheel.cy = std::clamp(y, m, std::max(m, app.winH - m));
}

static void pointerDown(float x, float y, Btn b, float p, bool eraser) {
    if (app.wheel.open) {   // цветовой круг перехватывает нажатия
        if (b == BL && wheelPointer(0, x, y)) { app.mode = M_WHEEL; return; }
        app.wheel.open = false;
        if (b == BL) return;
    }
    if (app.mode != M_NONE) return;
    if (app.place.active && b == BL) {   // размещение вставленной картинки
        Place& p = app.place;
        int hit = placeHit(x, y);
        if (hit == 0) { placeCommit(); return; }
        p.drag = hit; p.mx0 = x; p.my0 = y; p.cx0 = p.cx; p.cy0 = p.cy; p.sc0 = p.sc;
        float csx, csy; docToScreen(p.cx, p.cy, csx, csy);
        p.d0 = std::max(1.f, std::hypot(x - csx, y - csy));
        app.mode = M_PLACE;
        return;
    }
    syncHold();
    std::string t = curTool();
    app.hx = x; app.hy = y;
    if (b == BL && isAdj(t)) { app.mode = M_ADJ; adjStart(t, x, y); return; }
    if (t == "hand") { app.mode = M_PAN; app.panX = x; app.panY = y; return; }
    if (b != BL) {   // назначаемые кнопки мыши и пера
        const std::string& what = b == BR ? app.mouseRight : b == BM ? app.mouseMiddle : b == BP1 ? app.penBtn1 : app.penBtn2;
        if (what == "radial") openRadial(x, y);
        else if (what == "pick") { app.mode = M_PICK; pickAt(x, y); }
        else if (what == "hand") { app.mode = M_PAN; app.panX = x; app.panY = y; }
        else if (what == "wheel") openWheel(x, y, true);
        return;
    }
    if (t == "pick") { app.mode = M_PICK; pickAt(x, y); return; }
    if (t == "fill") {
        float px, py; screenToDoc(x, y, px, py);
        if (!app.cv.active().vis) { showToast("Слой скрыт — включите его, чтобы заливать"); return; }
        long n = app.cv.fill(px, py, app.color, app.fillTol, app.fillAll, app.fillGrow, app.fillOp);
        if (n > 0) addRecent(); else showToast("Щёлкните внутри холста");
        return;
    }
    Brush br = app.brushes[app.cur];
    if (eraser) {
        bool found = false;
        for (auto& e : app.brushes) if (e.erase) { br = e; found = true; break; }
        if (!found) br.erase = true;
    }
    float px, py; screenToDoc(x, y, px, py);
    app.cv.beginStroke(br, {px, py, p}, app.color, tipTexture(br.tip));
    if (app.cv.drawing) app.mode = M_DRAW;
    else showToast("Слой скрыт — включите его, чтобы рисовать");
}

static void pointerMove(float x, float y, float p) {
    app.hx = app.mode == M_ADJ || (app.adj.on && app.adj.t == "size") ? app.hx : x;
    app.hy = app.mode == M_ADJ || (app.adj.on && app.adj.t == "size") ? app.hy : y;
    app.hover = true;
    switch (app.mode) {
    case M_NONE: {
        std::string t = curTool();
        if (isAdj(t) && !overUI()) { if (!app.adj.on || app.adj.t != t) adjStart(t, x, y); adjMove(x, y); }
        else if (app.adj.on) adjEnd();
        break;
    }
    case M_PAN: app.v.x += x - app.panX; app.v.y += y - app.panY; app.panX = x; app.panY = y; break;
    case M_PICK: pickAt(x, y); break;
    case M_ADJ: adjMove(x, y); break;
    case M_RADIAL: app.radial.hover = radialHit(x, y); break;
    case M_WHEEL: wheelPointer(1, x, y); break;
    case M_PLACE: {
        Place& p = app.place;
        if (p.drag == 1) {
            float ax, ay, bx, by; screenToDoc(p.mx0, p.my0, ax, ay); screenToDoc(x, y, bx, by);
            p.cx = p.cx0 + bx - ax; p.cy = p.cy0 + by - ay;
        } else if (p.drag >= 2) {
            float csx, csy; docToScreen(p.cx, p.cy, csx, csy);
            p.sc = std::clamp(p.sc0 * std::hypot(x - csx, y - csy) / p.d0, .01f, 50.f);
        }
        break;
    }
    case M_DRAW: { float px, py; screenToDoc(x, y, px, py); app.cv.moveStroke({px, py, p}); break; }
    }
}

static void pointerUp() {
    if (app.mode == M_PLACE) { app.place.drag = 0; app.mode = M_NONE; return; }
    if (app.mode == M_RADIAL) { closeRadial(true); syncHold(); return; }
    if (app.mode == M_WHEEL) { wheelPointer(2, 0, 0); app.mode = M_NONE; return; }
    if (app.mode == M_DRAW) { app.cv.endStroke(); if (!app.brushes[app.cur].erase) addRecent(); }
    if (app.mode == M_ADJ) adjEnd();
    app.mode = M_NONE;
    syncHold();
}

void runPending(const std::string& a) {
    if (a == "quit") app.wantQuit = true;
    else if (a == "new") {
        app.cv.newDoc(app.newW, app.newH); app.docPath.clear(); fitView();
        app.showFile = app.showStart = false; saveSettings();
        showToast("Новый холст " + std::to_string(app.newW) + " × " + std::to_string(app.newH));
    } else if (a == "open") openFileDialog(0);
    else if (a.rfind("openPath:", 0) == 0) openPath(a.substr(9));
}

void guardAction(const std::string& a) {
    if (app.cv.modified) app.confirmAction = a;   // своё окно «сохранить?» (рисует ui.cpp)
    else runPending(a);
}

void confirmChoice(int c) {
    std::string a = app.confirmAction;
    app.confirmAction.clear();
    if (c == 2 || a.empty()) return;
    if (c == 1) { runPending(a); return; }
    if (app.docPath.empty()) { app.afterSave = a; openFileDialog(2); return; }
    if (app.cv.saveProject(app.docPath)) { addRecentFile(app.docPath); runPending(a); }
    else showToast("Не удалось сохранить");
}

static void requestQuit() { guardAction("quit"); }

// ---------------------------------------------------------------- окно без рамки: перетаскивание и края
static SDL_HitTestResult SDLCALL hitTest(SDL_Window* w, const SDL_Point* p, void*) {
    int W, H;
    SDL_GetWindowSize(w, &W, &H);
    bool maxd = SDL_GetWindowFlags(w) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN);
    if (!maxd) {
        const int m = 6;
        bool l = p->x < m, r = p->x >= W - m, t = p->y < m, b = p->y >= H - m;
        if (t && l) return SDL_HITTEST_RESIZE_TOPLEFT;
        if (t && r) return SDL_HITTEST_RESIZE_TOPRIGHT;
        if (b && l) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        if (b && r) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        if (t) return SDL_HITTEST_RESIZE_TOP;
        if (b) return SDL_HITTEST_RESIZE_BOTTOM;
        if (l) return SDL_HITTEST_RESIZE_LEFT;
        if (r) return SDL_HITTEST_RESIZE_RIGHT;
    }
    int kind = 0;
    if (titleBarHit((float)p->x, (float)p->y, &kind)) return SDL_HITTEST_DRAGGABLE;
    return SDL_HITTEST_NORMAL;
}

// ---------------------------------------------------------------- запуск

static ImFont* loadFont(const std::vector<const char*>& paths, float size) {
    for (auto p : paths) {
        SDL_IOStream* f = SDL_IOFromFile(p, "rb");
        if (!f) continue;
        SDL_CloseIO(f);
        if (ImFont* ft = ImGui::GetIO().Fonts->AddFontFromFileTTF(p, size)) return ft;
    }
    return nullptr;
}

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_APP_NAME, "Molbert");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Molbert", SDL_GetError(), nullptr); return 1; }
    char* pref = SDL_GetPrefPath("Molbert", "Molbert");
    app.prefDir = pref ? pref : "";
    SDL_free(pref);
    loadSettings();

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    int ww = 1400, wh = 900;
    if (const char* sz = getenv("MOLBERT_SIZE")) std::sscanf(sz, "%dx%d", &ww, &wh);
    SDL_WindowFlags wf = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    if (!getenv("MOLBERT_WINDOWED")) wf |= SDL_WINDOW_BORDERLESS;   // своя строка заголовка
    app.win = SDL_CreateWindow("Molbert", ww, wh, wf);
    if (!app.win) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Molbert", SDL_GetError(), nullptr); return 1; }
    SDL_GLContext gl = SDL_GL_CreateContext(app.win);
    if (!gl) SDL_Log("GL context: %s", SDL_GetError());
    if (!gl || !shLoadGL()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Molbert", "Нужна видеокарта с OpenGL 3.3. Обновите драйвер видеокарты.", app.win);
        return 1;
    }
    SDL_GL_MakeCurrent(app.win, gl);
    SDL_GL_SetSwapInterval(app.vsync ? 1 : 0);
    if (!getenv("MOLBERT_WINDOWED")) SDL_MaximizeWindow(app.win);
    SDL_SetWindowHitTest(app.win, hitTest, nullptr);
    SDL_ShowWindow(app.win);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigDebugHighlightIdConflicts = false;   // отладочные окна ImGui не показываем пользователю
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;   // клавиши — для рисования
    float scale = SDL_GetWindowDisplayScale(app.win);
    if (scale <= 0) scale = 1;
    ImFont* body = loadFont({"C:\\Windows\\Fonts\\segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                             "/usr/share/fonts/TTF/DejaVuSans.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf"}, 15.f);
    if (!body) io.Fonts->AddFontDefault();
    setupStyle(scale * app.uiScale);
    ImGui_ImplSDL3_InitForOpenGL(app.win, gl);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    if (!app.cv.init()) SDL_Log("Шейдеры не собрались");
    app.cv.newDoc(app.newW, app.newH);
    SDL_GetWindowSize(app.win, &app.winW, &app.winH);
    app.titleH = 36 * scale * app.uiScale;
    app.showStart = app.showStartup;
    if (argc > 1) openPath(argv[1]);
    if (getenv("MOLBERT_SELFTEST")) app.showStart = false;
    fitView();

    bool vs = app.vsync, dark = app.dark;
    float uis = app.uiScale;
    bool zen = app.zen;
    float acc[3] = {app.accent[0], app.accent[1], app.accent[2]};
    int busy = 4;
    const char* selftest = getenv("MOLBERT_SELFTEST");   // путь к PNG-снимку: проверка без участия человека
    int frame = 0;
    double lastSave = now();
    while (!app.wantQuit) {
        SDL_Event e;
        bool idle = busy <= 0 && app.mode == M_NONE && !app.uiAnimating && now() > app.toastUntil && now() > app.hudUntil;
        app.uiAnimating = false;   // интерфейс снова выставит, если анимация продолжается
        bool got = idle ? SDL_WaitEventTimeout(&e, 500) : SDL_PollEvent(&e);
        while (got) {
            busy = 3;
            ImGui_ImplSDL3_ProcessEvent(&e);
            switch (e.type) {
            case SDL_EVENT_QUIT: requestQuit(); break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: requestQuit(); break;
            case SDL_EVENT_WINDOW_RESIZED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                int ow = app.winW, oh = app.winH;
                SDL_GetWindowSize(app.win, &app.winW, &app.winH);
                app.v.x += (app.winW - ow) * .5f; app.v.y += (app.winH - oh) * .5f;
                break;
            }
            case SDL_EVENT_WINDOW_FOCUS_LOST: app.keyHoldScancode.clear(); app.hold.clear(); if (app.mode == M_DRAW || app.mode == M_ADJ) pointerUp(); break;
            case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: onKey(e.key); break;
            case SDL_EVENT_MOUSE_MOTION:
                if (e.motion.which == SDL_PEN_MOUSEID || e.motion.which == SDL_TOUCH_MOUSEID) break;
                pointerMove(e.motion.x, e.motion.y, 1.f);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (e.button.which == SDL_PEN_MOUSEID || e.button.which == SDL_TOUCH_MOUSEID || overUI()) break;
                pointerDown(e.button.x, e.button.y, e.button.button == SDL_BUTTON_MIDDLE ? BM : e.button.button == SDL_BUTTON_RIGHT ? BR : BL, 1.f, false);
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (e.button.which == SDL_PEN_MOUSEID || e.button.which == SDL_TOUCH_MOUSEID) break;
                pointerUp();
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (overUI()) break;
                if (SDL_GetModState() & SDL_KMOD_SHIFT) rotBy(e.wheel.y > 0 ? -5.f : 5.f);
                else zoomAt(e.wheel.mouse_x, e.wheel.mouse_y, app.v.z * std::pow(1.15f, e.wheel.y));
                break;
            case SDL_EVENT_PEN_PROXIMITY_IN: app.penIn = true; break;
            case SDL_EVENT_PEN_PROXIMITY_OUT: app.penIn = false; app.hover = false; break;
            case SDL_EVENT_PEN_AXIS:
                if (e.paxis.axis == SDL_PEN_AXIS_PRESSURE) app.penP = e.paxis.value;
                break;
            case SDL_EVENT_PEN_MOTION:
                pointerMove(e.pmotion.x, e.pmotion.y, curveP(app.penP));
                break;
            case SDL_EVENT_PEN_DOWN: {
                if (overUI()) break;
                Btn b = (e.ptouch.pen_state & SDL_PEN_INPUT_BUTTON_1) ? BP1 : (e.ptouch.pen_state & SDL_PEN_INPUT_BUTTON_2) ? BP2 : BL;
                pointerDown(e.ptouch.x, e.ptouch.y, b, curveP(app.penP), e.ptouch.eraser);
                break;
            }
            case SDL_EVENT_PEN_UP: pointerUp(); break;
            case SDL_EVENT_PEN_BUTTON_DOWN:   // кнопка на пере без касания — радиальное меню
                if (app.mode == M_NONE && !overUI() && (e.pbutton.button == 1 || e.pbutton.button == 2)) {
                    const std::string& what = e.pbutton.button == 1 ? app.penBtn1 : app.penBtn2;
                    if (what == "radial") openRadial(e.pbutton.x, e.pbutton.y);
                    else if (what == "wheel") openWheel(e.pbutton.x, e.pbutton.y, true);
                }
                break;
            case SDL_EVENT_PEN_BUTTON_UP:
                if (app.mode == M_RADIAL) { closeRadial(true); syncHold(); }
                break;
            case SDL_EVENT_DROP_FILE: {
                std::string p = e.drop.data ? e.drop.data : "";
                if (isProject(p)) guardAction("openPath:" + p);
                else if (!p.empty() && !placeFromFile(p)) showToast("Не удалось открыть картинку");
                break;
            }
            default: break;
            }
            got = SDL_PollEvent(&e);
        }
        processDialogs();
        if (app.wantQuit) break;
        if (zen != app.zen) {   // только холст: полный экран без заголовка и панелей
            zen = app.zen;
            SDL_SetWindowFullscreen(app.win, zen);
            app.titleH = zen ? 0 : 36 * scale * app.uiScale;
            if (zen) showToast("Только холст. Выход — " + (app.binds["zen"].empty() ? std::string("Esc") : app.binds["zen"]) + " или Esc");
        }
        if (vs != app.vsync) { vs = app.vsync; SDL_GL_SetSwapInterval(vs ? 1 : 0); }
        if (dark != app.dark || uis != app.uiScale || std::memcmp(acc, app.accent, sizeof acc) != 0) {
            dark = app.dark; uis = app.uiScale; std::memcpy(acc, app.accent, sizeof acc);
            setupStyle(scale * app.uiScale); app.titleH = app.zen ? 0 : 36 * scale * app.uiScale;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        drawUI();
        ImGui::Render();

        app.cv.update();
        int fbw, fbh;
        SDL_GetWindowSizeInPixels(app.win, &fbw, &fbh);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbw, fbh);
        glDisable(GL_SCISSOR_TEST);
        if (app.dark) glClearColor(.067f, .067f, .075f, 1); else glClearColor(.863f, .863f, .878f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        float c = std::cos(app.v.r * 3.14159265f / 180), s = std::sin(app.v.r * 3.14159265f / 180);
        float zx = app.v.z * (app.v.f ? -1 : 1), z = app.v.z, W = (float)app.winW, H = (float)app.winH;
        float m[9] = {2 * c * zx / W, -2 * s * z / W, 2 * app.v.x / W - 1,
                      -2 * s * zx / H, -2 * c * z / H, 1 - 2 * app.v.y / H,
                      0, 0, 1};
        app.cv.drawView(m, fbw, fbh, app.v.z, app.dark);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (selftest) {
            ++frame; busy = 3;
            if (frame == 3) {   // несколько мазков разными кистями, слой, отмена
                auto stroke = [](int bi, float y0, float amp) {
                    selectBrush(bi);
                    Brush b = app.brushes[bi];
                    app.cv.beginStroke(b, {200, y0, .1f}, app.color, tipTexture(b.tip));
                    for (int i = 1; i <= 120; ++i) { float t = i / 120.f; app.cv.moveStroke({200 + t * 1900, y0 + std::sin(t * 6.28f) * amp, std::sin(t * 3.14f)}); }
                    app.cv.endStroke();
                };
                float red[3] = {1, .35f, .21f}, blue[3] = {.18f, .44f, .93f}, ink[3] = {.1f, .1f, .12f};
                setColor(ink); stroke(0, 300, 80);
                setColor(red); stroke(1, 600, 120);
                app.cv.addLayer();
                setColor(blue); stroke(3, 900, 60);
                app.cv.active().blend = B_MULTIPLY; app.cv.touched();
                setColor(ink); stroke(2, 1200, 100);
                stroke(4, 700, 300);   // ластик
                stroke(2, 1400, 50); app.cv.undo();   // этот мазок отменён
                if (const char* tipf = getenv("MOLBERT_TIP")) {   // кисть и штамп из картинки
                    loadTipFromImage(tipf, 1);
                    Brush& tb = app.brushes.back(); tb.follow = true; tb.scatter = .3f; tb.size = 70;
                    float gold[3] = {.95f, .7f, .2f}; setColor(gold); stroke((int)app.brushes.size() - 1, 1450, 80);
                    loadTipFromImage(tipf, 2);
                    app.brushes.back().size = 300; stroke((int)app.brushes.size() - 1, 1000, 0);
                }
                app.v.r = 8; fitView(); app.v.r = 0;
                std::string ui = getenv("MOLBERT_UI") ? getenv("MOLBERT_UI") : "";
                if (ui == "start") app.showStart = true;
                if (ui == "radial") { openRadial(app.winW * .45f, app.winH * .5f); app.radial.hover = 2; }
                if (ui == "wheel") openWheel(app.winW * .45f, app.winH * .5f, true);
                if (ui == "export") app.showExport = true;
                if (ui == "keys") { app.showSettings = true; app.settingsTab = 2; }
                if (ui == "radialSetup") { app.showSettings = true; app.settingsTab = 3; }
                if (ui == "settings") { app.showSettings = true; app.settingsTab = 0; }
                if (ui == "penmouse") { app.showSettings = true; app.settingsTab = 1; }
                if (ui == "file") app.showFile = true;
                if (ui == "confirm") app.confirmAction = "quit";
                if (ui == "zen") app.zen = true;
                if (ui == "place" || ui == "placeCommit") {
                    placeFromFile("/tmp/star.png");
                    app.place.sc = 1.5f; app.place.cx = 1500; app.place.cy = 700;
                    if (ui == "placeCommit") placeCommit();
                }
                if (ui == "fill") {   // замкнутая рамка ручкой и заливка внутри
                    app.cv.selectLayer(1);
                    selectBrush(0); Brush b = app.brushes[0]; b.size = 12;
                    float ink[3] = {.1f, .1f, .12f};
                    app.cv.beginStroke(b, {300, 1100, 1}, ink, TipTex{});
                    float pts[][2] = {{900, 1100}, {900, 1500}, {300, 1500}, {300, 1100}};
                    for (auto& q : pts) for (int i = 1; i <= 40; ++i) { (void)i; }
                    float lx = 300, ly = 1100;
                    for (auto& q : pts) { for (int i = 1; i <= 40; ++i) app.cv.moveStroke({lx + (q[0] - lx) * i / 40, ly + (q[1] - ly) * i / 40, 1}); lx = q[0]; ly = q[1]; }
                    app.cv.endStroke();
                    float blue[3] = {.2f, .5f, .95f};
                    long n = app.cv.fill(450, 1450, blue, app.fillTol, true, 1, 1);
                    SDL_Log("fill px=%ld", n);
                    app.tool = "fill";
                }
                if (ui == "radialAll") {   // все действия сразу — проверить значки
                    app.radialItems = {"fit", "flip", "rot0", "zoomIn", "zoomOut", "lUp", "open", "save", "import", "bigger", "opMore", "zen"};
                    openRadial(app.winW * .45f, app.winH * .5f); app.radial.hover = 0;
                }
            }
            if (frame == 8) {
                std::vector<uint8_t> px(size_t(fbw) * fbh * 4);
                glReadPixels(0, 0, fbw, fbh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                stbi_flip_vertically_on_write(1);
                stbi_write_png(selftest, fbw, fbh, 4, px.data(), fbw * 4);
                stbi_flip_vertically_on_write(0);
                app.cv.savePNG(std::string(selftest) + ".export.png");
                app.cv.saveImage(std::string(selftest) + ".psd", 4, 90, false);
                app.cv.saveImage(std::string(selftest) + ".jpg", 1, 90, false);
                app.cv.saveProject(std::string(selftest) + ".molbert");
                bool ok = app.cv.loadProject(std::string(selftest) + ".molbert");
                SDL_Log("selftest: layers=%d hist=%d reload=%d", (int)app.cv.layers.size(), (int)app.cv.hist.size(), ok);
                app.wantQuit = true;
            }
        }
        SDL_GL_SwapWindow(app.win);
        updateTitle();
        busy--;
        if (now() - lastSave > 30) { saveSettings(); lastSave = now(); }
    }
    saveSettings();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(app.win);
    SDL_Quit();
    return 0;
}
