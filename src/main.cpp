// Sketch — быстрая минималистичная рисовалка.
#include "app.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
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
    {"brush", "Кисть", "B"},
    {"eraser", "Ластик / обратно к кисти", "E"},
    {"pick", "Пипетка", "I"},
    {"hand", "Рука", "H"},
    {"holdHand", "Рука, пока зажата", "Space", true},
    {"holdPick", "Пипетка, пока зажата", "Alt", true},
    {"holdZoom", "Зум: зажать и вести вверх-вниз", "Shift", true},
    {"holdSize", "Размер кисти: зажать и вести влево-вправо", "Ctrl+Shift", true},
    {"holdRot", "Поворот: зажать и вести влево-вправо", "Shift+Alt", true},
    {"holdOp", "Непрозрачность: зажать и вести влево-вправо", "Ctrl+Alt", true},
    {"undo", "Отменить", "Ctrl+Z", false, true},
    {"redo", "Вернуть", "Ctrl+Shift+Z", false, true},
    {"redo2", "Вернуть (ещё)", "Ctrl+Y", false, true},
    {"smaller", "Кисть меньше", "[", false, true},
    {"bigger", "Кисть больше", "]", false, true},
    {"opLess", "Кисть прозрачнее", "Shift+[", false, true},
    {"opMore", "Кисть плотнее", "Shift+]", false, true},
    {"swap", "Предыдущий цвет", "X"},
    {"zoomIn", "Приблизить", "=", false, true},
    {"zoomOut", "Отдалить", "-", false, true},
    {"fit", "Вписать холст", "0"},
    {"zoom100", "Масштаб 100%", "Ctrl+1"},
    {"rotL", "Повернуть влево", ",", false, true},
    {"rotR", "Повернуть вправо", ".", false, true},
    {"rot0", "Сбросить поворот", "/"},
    {"flip", "Отразить вид", "M"},
    {"lNew", "Новый слой", "Shift+N"},
    {"lClear", "Очистить слой", "Delete"},
    {"lMerge", "Объединить с нижним", "Ctrl+E"},
    {"lUp", "Выбрать слой выше", "Shift+Up"},
    {"lDown", "Выбрать слой ниже", "Shift+Down"},
    {"zen", "Скрыть интерфейс", "Tab"},
    {"new", "Новый холст", "Ctrl+N"},
    {"open", "Открыть", "Ctrl+O"},
    {"save", "Сохранить", "Ctrl+S"},
    {"saveAs", "Сохранить как", "Ctrl+Shift+S"},
    {"export", "Экспорт PNG", "Ctrl+Shift+E"},
    {"import", "Импорт картинки слоем", "Ctrl+Shift+I"},
    {"keys", "Горячие клавиши", "F1"},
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
    float sc = SDL_GetWindowDisplayScale(app.win);
    bool wide = app.winW > 760 * sc && !app.zen;
    float l = wide ? 70 * sc : 0, r = wide ? app.winW - 306 * sc : (float)app.winW;
    app.v.r = 0; app.v.f = false;
    app.v.z = std::min({(r - l - 40 * sc) / app.cv.w, (app.winH - 80 * sc) / (float)app.cv.h, 4.f});
    app.v.x = l + (r - l - app.cv.w * app.v.z) / 2;
    app.v.y = (app.winH - app.cv.h * app.v.z) / 2;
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

GLuint tipTexture(const std::string& name) {
    if (name.empty()) return 0;
    auto it = app.tips.find(name);
    if (it != app.tips.end()) return it->second;
    GLuint t = 0;
    size_t n = 0;
    void* d = SDL_LoadFile((app.prefDir + name).c_str(), &n);
    if (d) {
        int w, h, c;
        uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
        SDL_free(d);
        if (img) {
            Tex tx = makeTex(w, h, false, img);
            t = tx.tex;   // FBO не нужен
            glDeleteFramebuffers(1, &tx.fbo);
            stbi_image_free(img);
        }
    }
    app.tips[name] = t;
    return t;
}

static void pngToVec(void* ctx, void* data, int size) {
    auto* v = (std::vector<uint8_t>*)ctx;
    v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
}

void loadTipFromImage(const std::string& path) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) { showToast("Не удалось открыть картинку"); return; }
    int w, h, c;
    uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
    SDL_free(d);
    if (!img) { showToast("Формат картинки не поддерживается"); return; }
    bool opaque = true;
    for (size_t i = 3; i < size_t(w) * h * 4; i += 4) if (img[i] < 250) { opaque = false; break; }
    const int N = 128;
    std::vector<uint8_t> out(N * N * 4, 0);
    float s = std::min((float)N / w, (float)N / h);
    int ox = (int)((N - w * s) / 2), oy = (int)((N - h * s) / 2);
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
        float sx = (x - ox + .5f) / s, sy = (y - oy + .5f) / s;
        uint8_t a = 0;
        if (sx >= 0 && sy >= 0 && sx < w && sy < h) {
            const uint8_t* p = img + (size_t(sy) * w + size_t(sx)) * 4;
            a = opaque ? (uint8_t)(255 - (p[0] * .3f + p[1] * .59f + p[2] * .11f)) : p[3];
        }
        out[(size_t(y) * N + x) * 4 + 3] = a;
    }
    stbi_image_free(img);
    std::vector<uint8_t> png;
    stbi_write_png_to_func(pngToVec, &png, N, N, 4, out.data(), N * 4);
    std::string name = "tip_" + std::to_string(SDL_GetTicksNS()) + ".png";
    if (!SDL_SaveFile((app.prefDir + name).c_str(), png.data(), png.size())) { showToast("Не удалось сохранить форму"); return; }
    app.brushes[app.cur].tip = name;
    showToast("Форма кисти обновлена");
}

// ---------------------------------------------------------------- файлы
struct DlgResult { int kind; std::string path; };
static std::mutex dlgMx;
static std::vector<DlgResult> dlgQueue;

static void SDLCALL dlgCallback(void* ud, const char* const* list, int) {
    if (!list || !list[0]) return;
    std::lock_guard<std::mutex> lk(dlgMx);
    dlgQueue.push_back({(int)(intptr_t)ud, list[0]});
}

void openFileDialog(int kind) {
    static const SDL_DialogFileFilter fOpen[] = {{"Рисунки", "sketch;png;jpg;jpeg;bmp;tga;gif;psd"}, {"Все файлы", "*"}};
    static const SDL_DialogFileFilter fImg[] = {{"Картинки", "png;jpg;jpeg;bmp;tga;gif;psd"}};
    static const SDL_DialogFileFilter fProj[] = {{"Проект Sketch", "sketch"}};
    static const SDL_DialogFileFilter fPng[] = {{"PNG", "png"}};
    void* ud = (void*)(intptr_t)kind;
    switch (kind) {
    case 0: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fOpen, 2, nullptr, false); break;
    case 1: case 4: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fImg, 1, nullptr, false); break;
    case 2: SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, fProj, 1, app.docPath.empty() ? nullptr : app.docPath.c_str()); break;
    case 3: SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, fPng, 1, nullptr); break;
    }
}

static bool hasExt(std::string p, const char* ext) {
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    std::string e = ext;
    return p.size() >= e.size() && p.compare(p.size() - e.size(), e.size(), e) == 0;
}

// Проект: .sketch (старые .strk и .shtrih тоже открываются)
static bool isProject(const std::string& p) { return hasExt(p, ".sketch") || hasExt(p, ".strk") || hasExt(p, ".shtrih"); }

static void openPath(const std::string& p) {
    bool proj = isProject(p);
    bool ok = proj ? app.cv.loadProject(p) : app.cv.openImageAsDoc(p);
    if (ok) { app.docPath = hasExt(p, ".sketch") ? p : ""; fitView(); showToast("Открыто"); }
    else showToast("Не удалось открыть файл");
}

static void processDialogs() {
    std::vector<DlgResult> q;
    { std::lock_guard<std::mutex> lk(dlgMx); q.swap(dlgQueue); }
    for (auto& r : q) {
        std::string p = r.path;
        switch (r.kind) {
        case 0: openPath(p); break;
        case 1: if (app.cv.importImage(p)) showToast("Картинка добавлена слоем"); else showToast("Не удалось открыть картинку"); break;
        case 2:
            if (!hasExt(p, ".sketch")) p += ".sketch";
            if (app.cv.saveProject(p)) { app.docPath = p; showToast("Сохранено"); if (app.quitAfterSave) app.wantQuit = true; }
            else showToast("Не удалось сохранить");
            app.quitAfterSave = false;
            break;
        case 3:
            if (!hasExt(p, ".png")) p += ".png";
            showToast(app.cv.savePNG(p) ? "PNG сохранён" : "Не удалось сохранить PNG");
            break;
        case 4: loadTipFromImage(p); break;
        }
    }
}

void saveProject(bool as) {
    if (as || app.docPath.empty()) { openFileDialog(2); return; }
    showToast(app.cv.saveProject(app.docPath) ? "Сохранено" : "Не удалось сохранить");
}

void updateTitle() {
    static std::string last;
    std::string name = "без названия";
    if (!app.docPath.empty()) {
        auto s = app.docPath.find_last_of("/\\");
        name = s == std::string::npos ? app.docPath : app.docPath.substr(s + 1);
    }
    std::string t = (app.cv.modified ? "• " : "") + name + " — Sketch";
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
    app.hold = h;
    if (app.adj.on && app.mode != M_ADJ && curTool() != app.adj.t) adjEnd();
}

static void bump(bool size, float f) {
    Brush& b = app.brushes[app.cur];
    if (size) b.size = std::clamp(b.size * f, 1.f, 2000.f);
    else b.op = std::clamp(b.op + f, .01f, 1.f);
    showHud(app.hx, app.hy - 30, adjText(size ? "size" : "opac"));
}

void runAction(const std::string& id) {
    Canvas& cv = app.cv;
    float cx = app.winW * .5f, cy = app.winH * .5f;
    if (id == "brush") { if (app.brushes[app.cur].erase) selectBrush(app.prev); else app.tool = "draw"; }
    else if (id == "eraser") toggleEraser();
    else if (id == "pick") app.tool = "pick";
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
    else if (id == "new") app.showFile = true;
    else if (id == "open") openFileDialog(0);
    else if (id == "save") saveProject(false);
    else if (id == "saveAs") saveProject(true);
    else if (id == "export") openFileDialog(3);
    else if (id == "import") openFileDialog(1);
    else if (id == "keys") app.showKeys = !app.showKeys;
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
    if (!e.down) {
        if (!app.keyHoldScancode.empty() && combo(e.scancode, SDL_KMOD_NONE) == app.keyHoldScancode) app.keyHoldScancode.clear();
        syncHold();
        return;
    }
    if (ImGui::GetIO().WantTextInput) return;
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

enum Btn { BL, BM, BR };

static void pointerDown(float x, float y, Btn b, float p, bool eraser) {
    if (app.mode != M_NONE) return;
    syncHold();
    std::string t = curTool();
    app.hx = x; app.hy = y;
    if (b == BL && isAdj(t)) { app.mode = M_ADJ; adjStart(t, x, y); return; }
    if (b == BM || t == "hand") { app.mode = M_PAN; app.panX = x; app.panY = y; return; }
    if (b == BR || t == "pick") { app.mode = M_PICK; pickAt(x, y); return; }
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
    case M_DRAW: { float px, py; screenToDoc(x, y, px, py); app.cv.moveStroke({px, py, p}); break; }
    }
}

static void pointerUp() {
    if (app.mode == M_DRAW) { app.cv.endStroke(); if (!app.brushes[app.cur].erase) addRecent(); }
    if (app.mode == M_ADJ) adjEnd();
    app.mode = M_NONE;
    syncHold();
}

static void requestQuit() {
    if (!app.cv.modified) { app.wantQuit = true; return; }
    const SDL_MessageBoxButtonData btns[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Сохранить"},
        {0, 1, "Не сохранять"},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, "Отмена"}};
    SDL_MessageBoxData d{SDL_MESSAGEBOX_WARNING, app.win, "Sketch", "Сохранить изменения перед выходом?", 3, btns, nullptr};
    int r = 2;
    SDL_ShowMessageBox(&d, &r);
    if (r == 1) app.wantQuit = true;
    else if (r == 0) {
        if (app.docPath.empty()) { app.quitAfterSave = true; openFileDialog(2); }
        else if (app.cv.saveProject(app.docPath)) app.wantQuit = true;
    }
}

// ---------------------------------------------------------------- запуск
// Программа раньше называлась «Штрих»: один раз переносим настройки и формы кистей из старой папки.
static void migrateOldSettings() {
    if (app.prefDir.empty()) return;
    SDL_PathInfo info;
    if (SDL_GetPathInfo((app.prefDir + "settings.ini").c_str(), &info)) return;
    char* old = SDL_GetPrefPath("Shtrih", "Shtrih");
    if (!old) return;
    std::string od = old;
    SDL_free(old);
    int n = 0;
    char** files = SDL_GlobDirectory(od.c_str(), nullptr, 0, &n);
    for (int i = 0; files && i < n; ++i) SDL_CopyFile((od + files[i]).c_str(), (app.prefDir + files[i]).c_str());
    SDL_free(files);
    SDL_RemovePath(od.c_str());   // удалится, только если папка пуста
}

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
    SDL_SetHint(SDL_HINT_APP_NAME, "Sketch");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Sketch", SDL_GetError(), nullptr); return 1; }
    char* pref = SDL_GetPrefPath("Sketch", "Sketch");
    app.prefDir = pref ? pref : "";
    SDL_free(pref);
    migrateOldSettings();
    loadSettings();

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    int ww = 1400, wh = 900;
    if (const char* sz = getenv("SKETCH_SIZE")) std::sscanf(sz, "%dx%d", &ww, &wh);
    app.win = SDL_CreateWindow("Sketch", ww, wh, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!app.win) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Sketch", SDL_GetError(), nullptr); return 1; }
    SDL_GLContext gl = SDL_GL_CreateContext(app.win);
    if (!gl) SDL_Log("GL context: %s", SDL_GetError());
    if (!gl || !shLoadGL()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Sketch", "Нужна видеокарта с OpenGL 3.3. Обновите драйвер видеокарты.", app.win);
        return 1;
    }
    SDL_GL_MakeCurrent(app.win, gl);
    SDL_GL_SetSwapInterval(app.vsync ? 1 : 0);
    if (!getenv("SKETCH_WINDOWED")) SDL_MaximizeWindow(app.win);
    SDL_ShowWindow(app.win);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;   // клавиши — для рисования
    float scale = SDL_GetWindowDisplayScale(app.win);
    if (scale <= 0) scale = 1;
    ImFont* body = loadFont({"C:\\Windows\\Fonts\\segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                             "/usr/share/fonts/TTF/DejaVuSans.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf"}, 15.f);
    if (!body) io.Fonts->AddFontDefault();
    setupStyle(scale);
    ImGui_ImplSDL3_InitForOpenGL(app.win, gl);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    if (!app.cv.init()) SDL_Log("Шейдеры не собрались");
    app.cv.newDoc(app.newW, app.newH);
    SDL_GetWindowSize(app.win, &app.winW, &app.winH);
    if (argc > 1) openPath(argv[1]);
    fitView();

    bool vs = app.vsync, dark = app.dark;
    int busy = 4;
    const char* selftest = getenv("SKETCH_SELFTEST");   // путь к PNG-снимку: проверка без участия человека
    int frame = 0;
    double lastSave = now();
    while (!app.wantQuit) {
        SDL_Event e;
        bool idle = busy <= 0 && app.mode == M_NONE && now() > app.toastUntil && now() > app.hudUntil;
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
                Btn b = (e.ptouch.pen_state & SDL_PEN_INPUT_BUTTON_1) ? BR : (e.ptouch.pen_state & SDL_PEN_INPUT_BUTTON_2) ? BM : BL;
                pointerDown(e.ptouch.x, e.ptouch.y, b, curveP(app.penP), e.ptouch.eraser);
                break;
            }
            case SDL_EVENT_PEN_UP: pointerUp(); break;
            case SDL_EVENT_DROP_FILE: {
                std::string p = e.drop.data ? e.drop.data : "";
                if (isProject(p)) openPath(p);
                else if (!p.empty()) showToast(app.cv.importImage(p) ? "Картинка добавлена слоем" : "Не удалось открыть картинку");
                break;
            }
            default: break;
            }
            got = SDL_PollEvent(&e);
        }
        processDialogs();
        if (app.wantQuit) break;
        if (vs != app.vsync) { vs = app.vsync; SDL_GL_SetSwapInterval(vs ? 1 : 0); }
        if (dark != app.dark) { dark = app.dark; setupStyle(scale); }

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
                    app.cv.beginStroke(b, {200, y0, .1f}, app.color, 0);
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
                app.v.r = 8; fitView(); app.v.r = 0;
            }
            if (frame == 8) {
                std::vector<uint8_t> px(size_t(fbw) * fbh * 4);
                glReadPixels(0, 0, fbw, fbh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                stbi_flip_vertically_on_write(1);
                stbi_write_png(selftest, fbw, fbh, 4, px.data(), fbw * 4);
                stbi_flip_vertically_on_write(0);
                app.cv.savePNG(std::string(selftest) + ".export.png");
                app.cv.saveProject(std::string(selftest) + ".sketch");
                bool ok = app.cv.loadProject(std::string(selftest) + ".sketch");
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
