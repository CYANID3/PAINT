// Molbert — быстрая минималистичная рисовалка.
#include "abr.h"
#include "app.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <atomic>
#include <functional>
#include <map>
#include <tuple>
#include <mutex>
#include <thread>
#include "gl.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "imgui_internal.h"
#include "imgui_freetype.h"
void molbertFontGamma(float g);   // third_party/imgui_freetype.cpp
extern std::string g_importNote;   // brushimport.cpp: что из последнего набора не перенесено
#include "stb_image.h"
#include "stb_image_write.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <urlmon.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#endif

App app;

static const std::vector<Action> ACTS = {
    {"brush", "Кисть", "B", false, false, "Кисть"},
    {"eraser", "Ластик / обратно к кисти", "E", false, false, "Ластик"},
    {"pick", "Пипетка", "I"},
    {"fill", "Заливка", "G", false, false, "Заливка"},
    {"vecEdit", "Правка линий (векторный слой)", "V", false, false, "Правка линий"},
    {"hand", "Рука", "H"},
    {"select", "Выделение", "S", false, false, "Выделение"},
    {"lasso", "Лассо", "L", false, false, "Лассо"},
    {"wand", "Волшебная палочка", "W", false, false, "Палочка"},
    {"holdLine", "Прямая линия, пока зажата", "Z", true},
    {"holdErase", "Ластик, пока зажата", "E удерж.", true},
    {"gradient", "Градиент", "Shift+G", false, false, "Градиент"},
    {"liquify", "Пластика", "Shift+W", false, false, "Пластика"},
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
    {"swap", "Поменять основной и второй цвет", "X", false, false, "Поменять цвета"},
    {"zoomIn", "Приблизить", "=", false, true},
    {"zoomOut", "Отдалить", "-", false, true},
    {"fit", "Вписать холст", "0", false, false, "Вписать"},
    {"zoom100", "Масштаб 100%", "Ctrl+1", false, false, "100%"},
    {"rotL", "Повернуть влево", ",", false, true, "Влево"},
    {"rotR", "Повернуть вправо", ".", false, true, "Вправо"},
    {"rot0", "Сбросить поворот", "/", false, false, "Поворот 0°"},
    {"flip", "Отразить вид по горизонтали", "M", false, false, "Отразить вид"},
    {"flipY", "Отразить вид по вертикали", "", false, false, "Перевернуть вид"},
    {"selAll", "Выделить всё", "Ctrl+A", false, false, "Выделить всё"},
    {"selNone", "Снять выделение", "Ctrl+D", false, false, "Снять выделение"},
    {"selInvert", "Инвертировать выделение", "Ctrl+I", false, false, "Инверсия"},
    {"copy", "Копировать", "Ctrl+C", false, false, "Копировать"},
    {"cut", "Вырезать", "Ctrl+X", false, false, "Вырезать"},
    {"transform", "Трансформировать: двигать, размер, поворот", "Ctrl+T", false, false, "Трансформ."},
    {"symmetry", "Зеркальное рисование (симметрия)", "Shift+M", false, false, "Зеркало"},
    {"grid", "Сетка", "Ctrl+'", false, false, "Сетка"},
    {"persp", "Перспективная сетка", "P", false, false, "Перспектива"},
    {"gray", "Просмотр в оттенках серого", "Y", false, false, "Ч/б"},
    {"selHatch", "Штриховка вне выделения", "", false, false, "Штриховка"},
    {"selGrow", "Расширить выделение", "", false, false, "Расширить"},
    {"selShrink", "Сузить выделение", "", false, false, "Сузить"},
    {"selFeather", "Растушевать выделение", "", false, false, "Растушевать"},
    {"reference", "Референс в панели", "Shift+R", false, false, "Референс"},
    {"minimap", "Миникарта", "", false, false, "Миникарта"},
    {"canvasSize", "Размер холста", "Ctrl+Alt+C", false, false, "Холст"},
    {"imageSize", "Размер изображения", "Ctrl+Alt+I", false, false, "Размер"},
    {"crop", "Обрезать по выделению", "", false, false, "Обрезать"},
    {"adjust", "Коррекция цвета слоя", "Ctrl+U", false, false, "Коррекция"},
    {"gradMap", "Карта градиента", "", false, false, "Карта градиента"},
    {"navigator", "Навигатор (отдельное окно)", "N", false, false, "Навигатор"},
    {"blurLayer", "Размыть слой", "", false, false, "Размыть слой"},
    {"sharpenLayer", "Резкость слоя", "", false, false, "Резкость"},
    {"noiseLayer", "Шум на слое", "", false, false, "Шум"},
    {"library", "Библиотека кистей", "", false, false, "Библиотека"},
    {"flipH", "Отразить слой по горизонтали", "", false, false, "Отразить слой"},
    {"flipV", "Отразить слой по вертикали", "", false, false, "Перевернуть слой"},
    {"lNew", "Новый слой", "Shift+N", false, false, "Новый слой"},
    {"lVec", "Новый векторный слой", "Ctrl+Shift+N", false, false, "Векторный слой"},
    {"lRaster", "Растеризовать векторный слой", "", false, false, "Растеризовать"},
    {"lDup", "Дублировать слой", "Ctrl+J", false, false, "Дубль"},
    {"lFolder", "Папка из выбранного слоя", "Ctrl+G", false, false, "В папку"},
    {"lLockA", "Закрепить прозрачность слоя", "Shift+L", false, false, "Прозрачность"},
    {"lClip", "Обтравочная маска", "Ctrl+Alt+G", false, false, "Обтравка"},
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
};
const std::vector<Action>& actions() { return ACTS; }

static double now() { return SDL_GetTicks() / 1000.0; }
void showToast(const std::string& s) { app.toast = s; app.toastUntil = now() + 2.0 + std::min(2.0, s.size() / 60.0); }
static std::mutex g_toastMx;            // подсказки из фоновых потоков
static std::string g_pendingToast;
void showHud(float x, float y, const std::string& s) { app.hud = s; app.hudX = x; app.hudY = y; app.hudUntil = now() + 0.7; }

// ---------------------------------------------------------------- вид
static void docToScreen(float px, float py, float& sx, float& sy) {
    float c = std::cos(app.v.r * 3.14159265f / 180), s = std::sin(app.v.r * 3.14159265f / 180);
    float zx = app.v.z * (app.v.f ? -1 : 1), z = app.v.z * (app.v.fy ? -1 : 1);
    sx = app.v.x + c * px * zx - s * py * z;
    sy = app.v.y + s * px * zx + c * py * z;
}
static void screenToDoc(float sx, float sy, float& px, float& py) {
    float c = std::cos(app.v.r * 3.14159265f / 180), s = std::sin(app.v.r * 3.14159265f / 180);
    float zx = app.v.z * (app.v.f ? -1 : 1), z = app.v.z * (app.v.fy ? -1 : 1);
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
void flipViewV() {   // отражение сверху вниз: так видно ошибки в рисунке, которые глаз уже «привык» не замечать
    float cx = app.winW * .5f, cy = app.winH * .5f, px, py;
    screenToDoc(cx, cy, px, py);
    app.v.fy = !app.v.fy;
    pinAt(px, py, cx, cy);
}
void windowLimits(int& maxW, int& maxH, bool usable) {
    SDL_Rect r{0, 0, 1280, 720};
    SDL_DisplayID d = SDL_GetDisplayForWindow(app.win);
    // usable — без панели задач (под это подгоняется окно); иначе весь экран (по нему решаем, доступен ли размер)
    if (d && !(usable && SDL_GetDisplayUsableBounds(d, &r))) SDL_GetDisplayBounds(d, &r);
    float pd = app.win ? SDL_GetWindowPixelDensity(app.win) : 1; if (pd <= 0) pd = 1;
    maxW = (int)std::lround(r.w * pd); maxH = (int)std::lround(r.h * pd);
}
void applyWindowMode() {
    if (!app.win) return;
    if (app.winMode == 2) { SDL_SetWindowFullscreen(app.win, true); return; }
    SDL_SetWindowFullscreen(app.win, false);
    if (app.winMode == 0) { SDL_MaximizeWindow(app.win); return; }
    SDL_RestoreWindow(app.win);
    int mw, mh; windowLimits(mw, mh, true);   // 1920×1080 на таком же мониторе — окно во всю высоту над панелью задач
    float pd = SDL_GetWindowPixelDensity(app.win); if (pd <= 0) pd = 1;   // размер задан в пикселях, окно меряется в точках
    int w = (int)std::lround(std::min(app.winPW, mw) / pd), h = (int)std::lround(std::min(app.winPH, mh) / pd);
    SDL_SetWindowSize(app.win, w, h);
    SDL_SetWindowPosition(app.win, SDL_WINDOWPOS_CENTERED_DISPLAY(SDL_GetDisplayForWindow(app.win)), SDL_WINDOWPOS_CENTERED_DISPLAY(SDL_GetDisplayForWindow(app.win)));
}
void fitView() {
    float sc = SDL_GetWindowDisplayScale(app.win) * app.uiScale;
    WorkArea wa = workArea();
    if (wa.x1 - wa.x0 < 300 * sc) { wa.x0 = 0; wa.x1 = (float)app.winW; }   // окно узкое — на всю ширину
    float l = wa.x0, r = wa.x1;
    float top = wa.y0, hh = wa.y1 - wa.y0;
    app.v.r = 0; app.v.f = false; app.v.fy = false;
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
    bool px = app.brushes[app.cur].pixel;   // с пиксельного пера — пиксельный ластик
    for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].erase && app.brushes[i].pixel == px) { e = i; break; }
    if (e < 0) for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].erase) { e = i; break; }
    if (e < 0) { app.brushes.push_back(defaultBrushes()[4]); e = (int)app.brushes.size() - 1; }
    selectBrush(e);
}

// Форма кисти хранится как RGBA 256×256. Из неё делаются две текстуры:
// маска (для обычной кисти, красится цветом кисти) и цветная (для штампа).
// Узор текстуры кисти (Brushes/Patterns): яркость поверх белого → один канал, повтор, уровни детализации.
static GLuint patternTexture(const std::string& name, int& w, int& h) {
    static std::map<std::string, std::tuple<GLuint, int, int>> cache;
    auto it = cache.find(name);
    if (it != cache.end()) { w = std::get<1>(it->second); h = std::get<2>(it->second); return std::get<0>(it->second); }
    GLuint tex = 0; w = h = 1;
    size_t n = 0;
    void* d = SDL_LoadFile((app.brushDir + "Patterns/" + name).c_str(), &n);
    int c = 0;
    uint8_t* img = d ? stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4) : nullptr;
    if (d) SDL_free(d);
    if (img) {
        std::vector<uint8_t> g(size_t(w) * h);
        for (size_t i = 0; i < g.size(); ++i) {
            const uint8_t* p = img + i * 4;
            float a = p[3] / 255.f, lum = (p[0] * .3f + p[1] * .59f + p[2] * .11f);
            g[i] = (uint8_t)std::lround(lum * a + 255 * (1 - a));
        }
        stbi_image_free(img);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, g.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
    } else w = h = 1;
    cache[name] = {tex, w, h};
    return tex;
}

// Те же форма и узор в памяти процессора — для смешивающих кистей (палец, смешивание, размытие).
// Правило маски — как в tipTexture и patternTexture: прозрачная картинка — по прозрачности, непрозрачная — тёмное = краска.
static std::shared_ptr<const GrayMip> grayFromFile(const std::string& path, bool pattern) {
    auto g = std::make_shared<GrayMip>();
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) return g;
    int w = 0, h = 0, c = 0;
    uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
    SDL_free(d);
    if (!img) return g;
    size_t N = size_t(w) * h;
    bool opaque = true;
    for (size_t i = 0; i < N && opaque; ++i) if (img[i * 4 + 3] < 250) opaque = false;
    std::vector<uint8_t> m(N);
    for (size_t i = 0; i < N; ++i) {
        const uint8_t* p = img + i * 4;
        float lum = p[0] * .3f + p[1] * .59f + p[2] * .11f, a = p[3] / 255.f;
        m[i] = pattern ? (uint8_t)std::lround(lum * a + 255 * (1 - a)) : opaque ? (uint8_t)std::lround(255 - lum) : p[3];
    }
    stbi_image_free(img);
    g->build(std::move(m), w, h);
    return g;
}
static std::shared_ptr<const GrayMip> tipGray(const std::string& name) {
    static std::map<std::string, std::shared_ptr<const GrayMip>> cache;
    auto& e = cache[name];
    if (!e) e = grayFromFile(app.shapeDir + name, false);
    return e;
}
static std::shared_ptr<const GrayMip> patternGray(const std::string& name) {
    static std::map<std::string, std::shared_ptr<const GrayMip>> cache;
    auto& e = cache[name];
    if (!e) e = grayFromFile(app.brushDir + "Patterns/" + name, true);
    return e;
}

TipTex tipTexture(const std::string& name) {
    if (name.empty()) return {};
    auto it = app.tips.find(name);
    if (it != app.tips.end()) return it->second;
    TipTex t;
    size_t n = 0;
    void* d = SDL_LoadFile((app.shapeDir + name).c_str(), &n);
    if (d) {
        int w, h, c;
        uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &w, &h, &c, 4);
        SDL_free(d);
        if (img) {
            // Отпечаток — в полном разрешении (до предела видеокарты и 4096 px), с уровнями детализации (mipmap):
            // маленькая кисть из большого отпечатка берёт усреднённый уровень, а не каждый N-й пиксель — без ряби и с фактурой.
            GLint maxTex = 4096; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
            int lim = std::min(4096, (int)maxTex);
            if (w > lim || h > lim) {   // уменьшение усреднением — только если не помещается в видеокарту
                float k = (float)lim / std::max(w, h);
                int nw = std::max(1, (int)(w * k)), nh = std::max(1, (int)(h * k));
                std::vector<uint8_t> o(size_t(nw) * nh * 4);
                for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) {
                    int x0 = x * w / nw, x1 = std::max(x0 + 1, (x + 1) * w / nw), y0 = y * h / nh, y1 = std::max(y0 + 1, (y + 1) * h / nh);
                    uint32_t acc[4] = {0, 0, 0, 0}, n = 0;
                    for (int yy = y0; yy < y1; ++yy) for (int xx = x0; xx < x1; ++xx) { for (int c = 0; c < 4; ++c) acc[c] += img[(size_t(yy) * w + xx) * 4 + c]; ++n; }
                    for (int c = 0; c < 4; ++c) o[(size_t(y) * nw + x) * 4 + c] = (uint8_t)(acc[c] / n);
                }
                stbi_image_free(img);
                img = (uint8_t*)malloc(o.size()); std::memcpy(img, o.data(), o.size());
                w = nw; h = nh;
            }
            size_t N = size_t(w) * h;
            bool opaque = true, gray = true;
            for (size_t i = 0; i < N; ++i) {
                const uint8_t* p = img + i * 4;
                if (p[3] < 250) opaque = false;
                if (p[3] > 8 && (p[0] < 245 || p[1] < 245 || p[2] < 245)) gray = false;   // не чистая белая форма
            }
            if (opaque) gray = false;   // картинка на фоне: её цвета нужны штампу «в своих цветах»
            std::vector<uint8_t> mask(N), col;
            if (!gray) col.resize(N * 4);   // картинка со своими цветами — для штампов «в своих цветах»; белой форме хватает маски
            for (size_t i = 0; i < N; ++i) {
                const uint8_t* p = img + i * 4;
                float lum = (p[0] * .3f + p[1] * .59f + p[2] * .11f) / 255.f;
                // непрозрачная картинка: тёмное = краска, белый фон уходит
                mask[i] = opaque ? (uint8_t)std::lround((1 - lum) * 255) : p[3];
                if (!gray) {
                    float a = opaque ? std::clamp((1.f - lum) / .06f, 0.f, 1.f) : p[3] / 255.f;
                    for (int k = 0; k < 3; ++k) col[i * 4 + k] = (uint8_t)std::lround(p[k] * a);
                    col[i * 4 + 3] = (uint8_t)std::lround(a * 255);
                }
            }
            free(img);
            auto upload = [&](GLenum ifmt, GLenum fmt, const void* data, bool alphaSwizzle) {
                GLuint tex = 0;
                glGenTextures(1, &tex);
                glBindTexture(GL_TEXTURE_2D, tex);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
                glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                if (alphaSwizzle) {   // маска в одном канале: читается как белый цвет с прозрачностью — для шейдера и для значков интерфейса
                    GLint sw[4] = {GL_ONE, GL_ONE, GL_ONE, GL_RED};
                    glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, sw);
                }
                glGenerateMipmap(GL_TEXTURE_2D);
                return tex;
            };
            t.mask = upload(GL_R8, GL_RED, mask.data(), true);
            if (!gray) t.color = upload(GL_RGBA8, GL_RGBA, col.data(), false);
            t.w = w; t.h = h;
        }
    }
    app.tips[name] = t;
    return t;
}

// Встроенные штампы: рисуем формы сами (звезда, сердце, лист, трава, облако, брызги, снежинка, мел, зерно).
// Прозрачный фон, форма — в альфе: кисть красит её текущим цветом.
static void generateStamps() {
    const int N = 256, SS = 3;
    auto make = [&](const char* name, const std::function<float(float, float)>& cover) {
        std::string path = app.shapeDir + name;
        SDL_PathInfo pi;
        if (SDL_GetPathInfo(path.c_str(), &pi)) return;
        std::vector<uint8_t> img(N * N * 4, 255);
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
            float acc = 0;
            for (int j = 0; j < SS; ++j) for (int i = 0; i < SS; ++i) {
                float u = (x + (i + .5f) / SS) / N * 2 - 1, v = (y + (j + .5f) / SS) / N * 2 - 1;
                acc += std::clamp(cover(u, v), 0.f, 1.f);
            }
            img[(y * N + x) * 4 + 3] = (uint8_t)std::lround(acc / (SS * SS) * 255);
        }
        stbi_write_png(path.c_str(), N, N, 4, img.data(), N * 4);
    };
    auto hash = [](int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f; };
    auto noise = [&](float u, float v, float sc) {   // плавный шум
        float x = (u + 1) * sc, y = (v + 1) * sc;
        int ix = (int)std::floor(x), iy = (int)std::floor(y);
        float fx = x - ix, fy = y - iy;
        fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
        float a = hash(ix, iy), b = hash(ix + 1, iy), c = hash(ix, iy + 1), d = hash(ix + 1, iy + 1);
        return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
    };
    make("stamp_star.png", [](float u, float v) {
        float a = std::atan2(v, u) + 3.14159265f / 2, r = std::hypot(u, v);
        float k = std::fmod(a + 100 * 3.14159265f, 2 * 3.14159265f / 5) / (2 * 3.14159265f / 5);   // 0..1 на луч
        float edge = .9f * (1 - .58f * std::fabs(k * 2 - 1) * 1.0f);
        return r < edge ? 1.f : 0.f;
    });
    make("stamp_heart.png", [](float u, float v) {
        float x = u * 1.25f, y = -v * 1.25f + .2f;
        float q = x * x + y * y - 1;
        return q * q * q - x * x * y * y * y <= 0 ? 1.f : 0.f;
    });
    make("stamp_leaf.png", [](float u, float v) {
        float t = (v + .95f) / 1.9f;   // вдоль листа
        if (t < 0 || t > 1) return 0.f;
        float wdt = .5f * std::sin(3.14159265f * std::pow(t, .8f));
        if (std::fabs(u) > wdt) return 0.f;
        return std::fabs(u) < .025f && t > .08f && t < .92f ? .45f : 1.f;   // прожилка
    });
    make("stamp_grass.png", [](float u, float v) {
        float best = 0;
        const float xs[5] = {-.45f, -.2f, .02f, .25f, .45f}, bend[5] = {-.35f, -.1f, .15f, .3f, .5f}, hgt[5] = {.75f, 1.f, .9f, .7f, .85f};
        for (int i = 0; i < 5; ++i) {
            float t = (1 - v) / 2 / hgt[i];   // 0 у основания, 1 — кончик
            if (t < 0 || t > 1) continue;
            float cx = xs[i] + bend[i] * t * t, wdt = .06f * (1 - t);
            if (std::fabs(u - cx) < wdt) best = 1;
        }
        return best;
    });
    make("stamp_cloud.png", [&](float u, float v) {
        const float cx[6] = {-.45f, -.15f, .2f, .5f, 0, -.05f}, cy[6] = {.2f, -.05f, -.15f, .15f, .25f, -.35f}, cr[6] = {.32f, .42f, .4f, .3f, .4f, .3f};
        float m = 0;
        for (int i = 0; i < 6; ++i) { float d = std::hypot(u - cx[i], v - cy[i]) / cr[i]; m = std::max(m, 1 - std::clamp((d - .6f) / .4f, 0.f, 1.f)); }
        return m * (.75f + .25f * noise(u, v, 6));
    });
    make("stamp_splatter.png", [&](float u, float v) {
        float m = 0;
        for (int i = 0; i < 40; ++i) {
            float a = hash(i, 1) * 6.2832f, r = std::pow(hash(i, 2), .7f) * .85f, s = .03f + .16f * std::pow(hash(i, 3), 3) * (1 - r);
            if (std::hypot(u - std::cos(a) * r, v - std::sin(a) * r) < s) m = 1;
        }
        if (std::hypot(u, v) < .3f + .05f * noise(u, v, 8)) m = 1;
        return m;
    });
    make("stamp_snow.png", [](float u, float v) {
        float r = std::hypot(u, v), a = std::atan2(v, u);
        float k = std::fmod(a + 100 * 3.14159265f, 3.14159265f / 3) - 3.14159265f / 6;   // к ближайшему лучу
        float along = r * std::cos(k), across = std::fabs(r * std::sin(k));
        if (along > .9f) return 0.f;
        if (across < .045f) return 1.f;
        for (float b : {.35f, .6f}) {   // веточки
            float d = along - b;
            if (d > 0 && d < .25f && std::fabs(across - d * .8f) < .04f) return 1.f;
        }
        return r < .1f ? 1.f : 0.f;
    });
    make("stamp_chalk.png", [&](float u, float v) {
        float r = std::hypot(u, v);
        if (r > .95f) return 0.f;
        float n = noise(u, v, 22) * .6f + noise(u, v, 60) * .4f;
        return n > .45f + r * .25f ? 1.f : 0.f;
    });
    make("stamp_bristle2.png", [&](float u, float v) {   // щетина: много перекрывающихся волосков разной силы — полосит, но без дыр
        if (std::fabs(u) > .35f || std::fabs(v) > .95f) return 0.f;
        float acc = 0;
        for (int k = 0; k < 17; ++k) {
            float cy = -.86f + 1.72f * k / 16 + (hash(k, 7) - .5f) * .06f, r = .1f + hash(k, 3) * .05f;
            float d = std::hypot(u * 1.4f, v - cy) / r;
            float m = std::max(0.f, 1 - d * d) * (.45f + .55f * hash(k, 11));
            acc = acc + m - acc * m;   // накладываются, как настоящие волоски
        }
        float edge = 1 - std::clamp((std::fabs(v) - .8f) / .15f, 0.f, 1.f);   // края кисти мягче
        return acc * edge;
    });
    make("stamp_grain.png", [&](float u, float v) {
        float r = std::hypot(u, v);
        if (r > .95f) return 0.f;
        return hash((int)((u + 1) * 70), (int)((v + 1) * 70)) > .55f + r * .3f ? 1.f : 0.f;
    });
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
    if (!SDL_SaveFile((app.shapeDir + name).c_str(), png.data(), png.size())) { showToast("Не удалось сохранить форму"); return; }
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

// ---------------------------------------------------------------- вставка картинки и трансформация
static LayerP layerById(int id) { for (auto& L : app.cv.layers) if (L->id == id) return L; return nullptr; }

static bool placeBegin(const uint8_t* img, int w, int h, const std::string& name) {
    if (!img || w < 1 || h < 1) return false;
    placeCommit();
    Place& p = app.place;
    p.rgba.assign(img, img + size_t(w) * h * 4);
    p.w = w; p.h = h; p.name = name; p.flip = false; p.flipV = false; p.drag = 0; p.rot = 0; p.kind = 0; p.layerId = 0; p.before.clear(); p.warp = 0; p.wp.clear();
    Tex t = makeTex(w, h, false, p.rgba.data());
    glDeleteFramebuffers(1, &t.fbo);
    p.tex = t.tex;
    float cw = (float)app.cv.w, ch = (float)app.cv.h;
    p.sc = std::min(1.f, .8f * std::min(cw / w, ch / h));   // большая картинка — уменьшаем, чтобы влезла
    float sx = app.winW * .5f, sy = app.titleH + (app.winH - app.titleH) * .5f, dx, dy;   // центр — там, куда смотрим
    screenToDoc(sx, sy, dx, dy);
    p.cx = std::clamp(dx, 0.f, cw); p.cy = std::clamp(dy, 0.f, ch);
    p.active = true;
    return true;
}

static uint8_t* decodeImage(const void* d, size_t n, int& w, int& h) {
    int c;
    uint8_t* img = stbi_load_from_memory((const uint8_t*)d, (int)n, &w, &h, &c, 4);
    if (!img) return nullptr;
    // Картинки из буфера Windows (32-битный DIB) часто приходят с нулевой прозрачностью — тогда считаем их непрозрачными.
    bool anyA = false;
    for (size_t i = 3; i < size_t(w) * h * 4; i += 4) if (img[i]) { anyA = true; break; }
    if (!anyA) for (size_t i = 3; i < size_t(w) * h * 4; i += 4) img[i] = 255;
    return img;
}

// Перетащили картинку: ставим её серединой туда, где отпустили (в пределах холста).
static void placeMoveTo(float sx, float sy) {
    if (!app.place.active || sx < 0) return;
    float dx, dy; screenToDoc(sx, sy, dx, dy);
    app.place.cx = std::clamp(dx, 0.f, (float)app.cv.w); app.place.cy = std::clamp(dy, 0.f, (float)app.cv.h);
}

bool placeFromFile(const std::string& path) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) return false;
    int w, h;
    uint8_t* img = decodeImage(d, n, w, h);
    SDL_free(d);
    bool ok = placeBegin(img, w, h, fileStem(path));
    if (img) stbi_image_free(img);
    if (ok) showToast("Тяните за середину, углы или кружок сверху. Enter — применить, Esc — отмена");
    return ok;
}

// Что скопировано из Molbert: при вставке кладём на то же место.
static std::vector<uint8_t> g_clipPng, g_clipBmp;
static int g_clipX = 0, g_clipY = 0, g_clipW = 0, g_clipH = 0;

static const void* SDLCALL clipData(void*, const char* mime, size_t* size) {
    const std::vector<uint8_t>* v = nullptr;
    if (mime && std::strcmp(mime, "image/png") == 0) v = &g_clipPng;
    if (mime && std::strcmp(mime, "image/bmp") == 0) v = &g_clipBmp;
    if (!v || v->empty()) { *size = 0; return nullptr; }
    *size = v->size();
    return v->data();
}

void copySelection(bool cut) {
    Canvas& cv = app.cv;
    if (app.place.active) placeCommit();
    if (cv.active().folder) { showToast("Выберите слой, а не папку"); return; }
    Rect r;
    auto img = cv.copySel(r);
    if (img.empty()) { showToast("Нечего копировать — слой пуст"); return; }
    g_clipPng.clear(); g_clipBmp.clear();
    stbi_write_png_compression_level = 3;
    stbi_write_png_to_func(pngToVec, &g_clipPng, r.w(), r.h(), 4, img.data(), r.w() * 4);
    std::vector<uint8_t> flat(size_t(r.w()) * r.h() * 3);   // BMP — на белом: многие программы не понимают прозрачность
    for (size_t i = 0; i < size_t(r.w()) * r.h(); ++i) {
        unsigned a = img[i * 4 + 3];
        for (int k = 0; k < 3; ++k) flat[i * 3 + k] = (uint8_t)((img[i * 4 + k] * a + 255 * (255 - a) + 127) / 255);
    }
    stbi_write_bmp_to_func(pngToVec, &g_clipBmp, r.w(), r.h(), 3, flat.data());
    const char* mimes[] = {"image/png", "image/bmp"};
    SDL_SetClipboardData(clipData, nullptr, nullptr, mimes, 2);
    g_clipX = r.x0; g_clipY = r.y0; g_clipW = r.w(); g_clipH = r.h();
    if (cut) {
        std::string why;
        if (!cv.canPaint(&why)) { showToast("Скопировано. Вырезать нельзя: " + why); return; }
        cv.clearLayer();
        showToast("Вырезано");
    } else showToast("Скопировано");
}

bool placeFromClipboard() {
    for (const char* mt : {"image/png", "image/bmp", "image/jpeg"}) {
        if (!SDL_HasClipboardData(mt)) continue;
        size_t n = 0;
        void* d = SDL_GetClipboardData(mt, &n);
        if (!d) continue;
        int w, h;
        uint8_t* img = decodeImage(d, n, w, h);
        SDL_free(d);
        if (!img) continue;
        bool ok = placeBegin(img, w, h, "Вставка");
        stbi_image_free(img);
        if (ok) {
            if (w == g_clipW && h == g_clipH) {   // своё — на прежнее место, в натуральную величину
                app.place.sc = 1; app.place.cx = g_clipX + w * .5f; app.place.cy = g_clipY + h * .5f;
            }
            showToast("Тяните за середину, углы или кружок сверху. Enter — применить, Esc — отмена");
            return true;
        }
    }
    if (SDL_HasClipboardText()) {   // в буфере путь к файлу картинки
        char* t = SDL_GetClipboardText();
        std::string s = t ? t : "";
        SDL_free(t);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        if (s.size() > 1 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
        if (!s.empty() && s.size() < 1024 && placeFromFile(s)) return true;
    }
    showToast("В буфере обмена нет картинки");
    return false;
}

// Ctrl+T: выделенное (или весь слой) поднимается в рамку — двигать, масштабировать, поворачивать.
void transformBegin() {
    Canvas& cv = app.cv;
    if (app.place.active) { placeCommit(); return; }
    std::string why;
    if (!cv.canPaint(&why)) { showToast(why); return; }
    Layer& L = cv.active();
    cv.update();
    Rect full{0, 0, cv.w, cv.h};
    std::vector<uint8_t> before = cv.read(L.t, full);
    Rect r;
    std::vector<uint8_t> img = cv.copySel(r);
    if (img.empty()) { showToast("Нечего трансформировать — слой пуст"); return; }
    std::vector<uint8_t> after = before;   // убираем поднятое со слоя
    for (int y = r.y0; y < r.y1; ++y) for (int x = r.x0; x < r.x1; ++x) {
        unsigned k = cv.hasSel() ? 255 - cv.sel[size_t(y) * cv.w + x] : 0;
        uint8_t* d = &after[(size_t(y) * cv.w + x) * 4];
        for (int c = 0; c < 4; ++c) d[c] = (uint8_t)((d[c] * k + 127) / 255);
    }
    cv.write(L.t, full, after);
    cv.markAll();
    std::string name = L.name;
    int id = L.id;
    if (!placeBegin(img.data(), r.w(), r.h(), name)) { cv.write(L.t, full, before); return; }
    Place& p = app.place;
    p.kind = 1; p.layerId = id; p.before = std::move(before);
    p.sc = 1; p.cx = r.x0 + r.w() * .5f; p.cy = r.y0 + r.h() * .5f;
    showToast("Трансформация: середина — двигать, углы — размер, кружок — поворот. Enter — готово");
}

void placeCancel() {
    Place& p = app.place;
    if (p.active && p.kind == 1) {   // вернуть слой как было
        if (auto L = layerById(p.layerId)) { app.cv.write(L->t, Rect{0, 0, app.cv.w, app.cv.h}, p.before); app.cv.markAll(); }
    }
    if (p.tex) glDeleteTextures(1, &p.tex);
    p.tex = 0; p.active = false; p.rgba.clear(); p.before.clear(); p.before.shrink_to_fit(); p.drag = 0;
    if (app.mode == M_PLACE) app.mode = M_NONE;
}

void placeFitCanvas() {
    Place& p = app.place;
    if (!p.active) return;
    float c = std::fabs(std::cos(p.rot)), s = std::fabs(std::sin(p.rot));
    float bw = p.w * c + p.h * s, bh = p.w * s + p.h * c;
    p.sc = std::min((float)app.cv.w / bw, (float)app.cv.h / bh);
    p.cx = app.cv.w * .5f; p.cy = app.cv.h * .5f;
}

static void placeFinish(const Rect& r, const std::vector<uint8_t>& out, LayerP target);

// ---------------------------------------------------------------- искажение: перспектива и сетка
// Углы рамки в координатах холста: 0 — левый верхний, дальше по часовой.
static void placeDocCorners(float q[8]) {
    Place& p = app.place;
    float hw = p.w * p.sc / 2, hh = p.h * p.sc / 2, cr = std::cos(p.rot), sr = std::sin(p.rot);
    float lx[4] = {-hw, hw, hw, -hw}, ly[4] = {-hh, -hh, hh, hh};
    for (int i = 0; i < 4; ++i) { q[i * 2] = p.cx + lx[i] * cr - ly[i] * sr; q[i * 2 + 1] = p.cy + lx[i] * sr + ly[i] * cr; }
}

// Перспектива: проективное отображение единичного квадрата на четырёхугольник (Хекберт).
static void homoMap(const float* q, float u, float v, float& x, float& y) {
    float x0 = q[0], y0 = q[1], x1 = q[2], y1 = q[3], x2 = q[4], y2 = q[5], x3 = q[6], y3 = q[7];
    float sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
    float a, b, c, d, e, f, g, h;
    if (std::fabs(sx) < 1e-6f && std::fabs(sy) < 1e-6f) { a = x1 - x0; b = x3 - x0; c = x0; d = y1 - y0; e = y3 - y0; f = y0; g = h = 0; }
    else {
        float dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2, den = dx1 * dy2 - dx2 * dy1;
        if (std::fabs(den) < 1e-9f) den = 1e-9f;
        g = (sx * dy2 - dx2 * sy) / den; h = (dx1 * sy - sx * dy1) / den;
        a = x1 - x0 + g * x1; b = x3 - x0 + h * x3; c = x0;
        d = y1 - y0 + g * y1; e = y3 - y0 + h * y3; f = y0;
    }
    float w = g * u + h * v + 1;
    if (std::fabs(w) < 1e-6f) w = 1e-6f;
    x = (a * u + b * v + c) / w; y = (d * u + e * v + f) / w;
}

// Сетка: поверхность Безье 4×4 (как «Деформация» в Photoshop): углы лежат на картинке, остальные точки тянут её, как магниты.
static void bezMap(const float* P, float u, float v, float& x, float& y) {
    float bu[4] = {(1 - u) * (1 - u) * (1 - u), 3 * u * (1 - u) * (1 - u), 3 * u * u * (1 - u), u * u * u};
    float bv[4] = {(1 - v) * (1 - v) * (1 - v), 3 * v * (1 - v) * (1 - v), 3 * v * v * (1 - v), v * v * v};
    x = y = 0;
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { float k = bu[i] * bv[j]; x += P[(j * 4 + i) * 2] * k; y += P[(j * 4 + i) * 2 + 1] * k; }
}

void placeMap(float u, float v, float& x, float& y) {
    Place& p = app.place;
    if (p.warp == 1 && p.wp.size() == 8) { homoMap(p.wp.data(), u, v, x, y); return; }
    if (p.warp == 2 && p.wp.size() == 32) { bezMap(p.wp.data(), u, v, x, y); return; }
    float q[8]; placeDocCorners(q);
    float tx = q[0] + (q[2] - q[0]) * u, ty = q[1] + (q[3] - q[1]) * u, bx = q[6] + (q[4] - q[6]) * u, by = q[7] + (q[5] - q[7]) * u;
    x = tx + (bx - tx) * v; y = ty + (by - ty) * v;
}

void placeSetWarp(int mode) {
    Place& p = app.place;
    if (!p.active || mode == p.warp) return;
    if (mode == 0) { p.warp = 0; p.wp.clear(); return; }   // «Свободно» — обратно к рамке без искажения
    std::vector<float> np;
    if (mode == 1) {   // углы — с текущей картинки
        np.resize(8);
        float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i = 0; i < 4; ++i) placeMap(uv[i][0], uv[i][1], np[i * 2], np[i * 2 + 1]);
    } else {           // сетка — точки ровно по третям текущего вида
        np.resize(32);
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) placeMap(i / 3.f, j / 3.f, np[(j * 4 + i) * 2], np[(j * 4 + i) * 2 + 1]);
    }
    p.wp = std::move(np);
    p.warp = mode;
}

// Искажённая картинка: мелкая сетка треугольников, в каждом — координаты картинки по барицентрам; 3×3 пробы на пиксель — ровные края.
static bool warpRaster(Rect& r, std::vector<uint8_t>& out) {
    Place& p = app.place;
    Canvas& cv = app.cv;
    const int N = 48;
    std::vector<float> gx((N + 1) * (N + 1)), gy(gx.size());
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int j = 0; j <= N; ++j) for (int i = 0; i <= N; ++i) {
        float x, y; placeMap(i / (float)N, j / (float)N, x, y);
        gx[j * (N + 1) + i] = x; gy[j * (N + 1) + i] = y;
        x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y);
    }
    r = Rect{std::max(0, (int)std::floor(x0)), std::max(0, (int)std::floor(y0)), std::min(cv.w, (int)std::ceil(x1) + 1), std::min(cv.h, (int)std::ceil(y1) + 1)};
    if (r.empty()) return false;
    std::vector<float> src(size_t(p.w) * p.h * 4);   // premultiplied
    for (size_t i = 0; i < size_t(p.w) * p.h; ++i) {
        float a = p.rgba[i * 4 + 3] / 255.f;
        for (int k = 0; k < 3; ++k) src[i * 4 + k] = p.rgba[i * 4 + k] * a;
        src[i * 4 + 3] = p.rgba[i * 4 + 3];
    }
    auto at = [&](int x, int y, int k) { return (x < 0 || y < 0 || x >= p.w || y >= p.h) ? 0.f : src[(size_t(y) * p.w + x) * 4 + k]; };
    const int SUB = 3;
    int W = r.w(), H = r.h();
    std::vector<float> acc(size_t(W) * H * 4, 0.f);
    std::vector<uint8_t> hit(size_t(W) * H * SUB * SUB, 0);   // проба уже закрашена (треугольники не наслаиваются)
    auto tri = [&](float ax, float ay, float au, float av, float bx, float by, float bu, float bv, float cx, float cy, float cu, float cv2) {
        float den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
        if (std::fabs(den) < 1e-9f) return;
        int tx0 = std::max(r.x0, (int)std::floor(std::min({ax, bx, cx}))), tx1 = std::min(r.x1 - 1, (int)std::ceil(std::max({ax, bx, cx})));
        int ty0 = std::max(r.y0, (int)std::floor(std::min({ay, by, cy}))), ty1 = std::min(r.y1 - 1, (int)std::ceil(std::max({ay, by, cy})));
        for (int y = ty0; y <= ty1; ++y) for (int x = tx0; x <= tx1; ++x) for (int sj = 0; sj < SUB; ++sj) for (int si = 0; si < SUB; ++si) {
            float px = x + (si + .5f) / SUB, py = y + (sj + .5f) / SUB;
            float l1 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den, l2 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den, l3 = 1 - l1 - l2;
            if (l1 < -1e-5f || l2 < -1e-5f || l3 < -1e-5f) continue;
            size_t hi = (size_t(y - r.y0) * W + (x - r.x0)) * SUB * SUB + sj * SUB + si;
            if (hit[hi]) continue;
            hit[hi] = 1;
            float u = (l1 * au + l2 * bu + l3 * cu) * p.w, v = (l1 * av + l2 * bv + l3 * cv2) * p.h;
            if (p.flip) u = p.w - u;
            if (p.flipV) v = p.h - v;
            u -= .5f; v -= .5f;
            int ux = (int)std::floor(u), vy = (int)std::floor(v);
            float fx = u - ux, fy = v - vy;
            float* o = &acc[(size_t(y - r.y0) * W + (x - r.x0)) * 4];
            for (int k = 0; k < 4; ++k)
                o[k] += (at(ux, vy, k) * (1 - fx) + at(ux + 1, vy, k) * fx) * (1 - fy) + (at(ux, vy + 1, k) * (1 - fx) + at(ux + 1, vy + 1, k) * fx) * fy;
        }
    };
    for (int j = 0; j < N; ++j) for (int i = 0; i < N; ++i) {
        int a = j * (N + 1) + i, b = a + 1, c = a + N + 1, d = c + 1;
        float ua = i / (float)N, ub = (i + 1) / (float)N, va = j / (float)N, vb = (j + 1) / (float)N;
        tri(gx[a], gy[a], ua, va, gx[b], gy[b], ub, va, gx[d], gy[d], ub, vb);
        tri(gx[a], gy[a], ua, va, gx[d], gy[d], ub, vb, gx[c], gy[c], ua, vb);
    }
    out.assign(size_t(W) * H * 4, 0);
    for (size_t i = 0; i < acc.size(); ++i) out[i] = (uint8_t)std::clamp(std::lround(acc[i] / (SUB * SUB)), 0L, 255L);
    return true;
}

// Растеризуем с поворотом: усреднение при уменьшении, билинейно при увеличении.
void placeCommit() {
    Place& p = app.place;
    if (!p.active) return;
    Canvas& cv = app.cv;
    cv.nextLabel = p.kind == 1 ? (p.warp ? "Искажение" : "Трансформация") : "Вставка картинки";
    struct ClearLabel { ~ClearLabel() { app.cv.nextLabel.clear(); } } clearLabel;
    if (p.warp) {   // искажённая: отдельная растеризация, дальше — как обычно
        LayerP target = p.kind == 1 ? layerById(p.layerId) : nullptr;
        if (p.kind == 1 && !target) { placeCancel(); return; }
        Rect r; std::vector<uint8_t> out;
        if (!warpRaster(r, out)) { if (p.kind == 1) showToast("Рамка за пределами холста — отменено"); placeCancel(); return; }
        placeFinish(r, out, target);
        return;
    }
    float hw = p.w * p.sc / 2, hh = p.h * p.sc / 2;
    float cr = std::cos(p.rot), sr = std::sin(p.rot);
    float ex = std::fabs(hw * cr) + std::fabs(hh * sr), ey = std::fabs(hw * sr) + std::fabs(hh * cr);
    int x0 = std::max(0, (int)std::floor(p.cx - ex)), y0 = std::max(0, (int)std::floor(p.cy - ey));
    int x1 = std::min(cv.w, (int)std::ceil(p.cx + ex)), y1 = std::min(cv.h, (int)std::ceil(p.cy + ey));
    LayerP target = p.kind == 1 ? layerById(p.layerId) : nullptr;
    if (p.kind == 1 && !target) { placeCancel(); return; }
    if (x1 <= x0 || y1 <= y0) {
        if (p.kind == 1) { placeCancel(); showToast("Рамка за пределами холста — отменено"); return; }
        showToast("Картинка за пределами холста"); placeCancel(); return;
    }
    std::vector<float> src(size_t(p.w) * p.h * 4);   // premultiplied
    for (size_t i = 0; i < size_t(p.w) * p.h; ++i) {
        float a = p.rgba[i * 4 + 3] / 255.f;
        for (int k = 0; k < 3; ++k) src[i * 4 + k] = p.rgba[i * 4 + k] * a;
        src[i * 4 + 3] = p.rgba[i * 4 + 3];
    }
    auto at = [&](int x, int y, int k) {
        if (x < 0 || y < 0 || x >= p.w || y >= p.h) return 0.f;   // за краем — прозрачно: края сглаживаются
        return src[(size_t(y) * p.w + x) * 4 + k];
    };
    int sub = std::clamp((int)std::ceil(1.f / p.sc), 2, 8);
    Rect r{x0, y0, x1, y1};
    std::vector<uint8_t> out(size_t(r.w()) * r.h() * 4, 0);
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        float acc[4] = {0, 0, 0, 0};
        for (int j = 0; j < sub; ++j) for (int i = 0; i < sub; ++i) {
            float dx = x + (i + .5f) / sub - p.cx, dy = y + (j + .5f) / sub - p.cy;
            float lx = (dx * cr + dy * sr) / p.sc + p.w * .5f, ly = (-dx * sr + dy * cr) / p.sc + p.h * .5f;
            if (lx < 0 || ly < 0 || lx > p.w || ly > p.h) continue;
            if (p.flip) lx = p.w - lx;
            if (p.flipV) ly = p.h - ly;
            float u = lx - .5f, v = ly - .5f;
            int ux = (int)std::floor(u), vy = (int)std::floor(v);
            float fx = u - ux, fy = v - vy;
            for (int k = 0; k < 4; ++k)
                acc[k] += (at(ux, vy, k) * (1 - fx) + at(ux + 1, vy, k) * fx) * (1 - fy) + (at(ux, vy + 1, k) * (1 - fx) + at(ux + 1, vy + 1, k) * fx) * fy;
        }
        uint8_t* o = &out[(size_t(y - y0) * r.w() + (x - x0)) * 4];
        for (int k = 0; k < 4; ++k) o[k] = (uint8_t)std::clamp(std::lround(acc[k] / (sub * sub)), 0L, 255L);
    }
    placeFinish(r, out, target);
}

// Готовые пиксели рамки — в слой (трансформация) или новым слоем (вставка).
static void placeFinish(const Rect& r, const std::vector<uint8_t>& out, LayerP target) {
    Place& p = app.place;
    Canvas& cv = app.cv;
    int x0 = r.x0, y0 = r.y0, x1 = r.x1, y1 = r.y1;
    if (p.kind == 1) {   // обратно в тот же слой, поверх оставшегося
        Rect full{0, 0, cv.w, cv.h};
        std::vector<uint8_t> cur = cv.read(target->t, full);
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            const uint8_t* s = &out[(size_t(y - y0) * r.w() + (x - x0)) * 4];
            uint8_t* d = &cur[(size_t(y) * cv.w + x) * 4];
            unsigned ia = 255 - s[3];
            for (int c = 0; c < 4; ++c) d[c] = (uint8_t)std::min(255u, s[c] + (d[c] * ia + 127) / 255);
        }
        cv.write(target->t, full, cur);
        std::vector<uint8_t> before = std::move(p.before);
        cv.pushPixels(*target, full, std::move(before), std::move(cur));
        cv.selNone();
        p.before.clear();
        p.kind = 0;   // чтобы placeCancel не вернул старое
        placeCancel();
        cv.markAll();
        return;
    }
    auto L = cv.makeLayer(p.name.empty() ? "Картинка" : p.name);
    cv.putPixels(*L, r, out);
    cv.addLayer(L);
    placeCancel();
    showToast("Картинка добавлена новым слоем");
}

// ---------------------------------------------------------------- референс
static void refSet(const uint8_t* img, int w, int h, const std::string& path) {
    if (app.refTex) glDeleteTextures(1, &app.refTex);
    Tex t = makeTex(w, h, false, img);
    glDeleteFramebuffers(1, &t.fbo);
    app.refTex = t.tex; app.refW = w; app.refH = h;
    app.refPx.assign(img, img + size_t(w) * h * 4);
    if (path.empty()) {   // из буфера — сохраняем копию, чтобы референс остался и после перезапуска
        std::string keep = app.autoDir + "reference.png";
        stbi_write_png_compression_level = 3;
        if (stbi_write_png(keep.c_str(), w, h, 4, img, w * 4)) app.refPath = keep;
        else app.refPath.clear();
    } else app.refPath = path;
    app.showRef = true;
    app.panelCollapsed["ref"] = false;
}

void refLoad(const std::string& path) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) { showToast("Не удалось открыть картинку"); return; }
    int w, h;
    uint8_t* img = decodeImage(d, n, w, h);
    if (img && (w > 8192 || h > 8192)) { stbi_image_free(img); img = nullptr; }
    SDL_free(d);
    if (!img) { showToast("Формат картинки не поддерживается"); return; }
    refSet(img, w, h, path);
    stbi_image_free(img);
}

void refFromClipboard() {
    for (const char* mt : {"image/png", "image/bmp", "image/jpeg"}) {
        if (!SDL_HasClipboardData(mt)) continue;
        size_t n = 0;
        void* d = SDL_GetClipboardData(mt, &n);
        if (!d) continue;
        int w, h;
        uint8_t* img = decodeImage(d, n, w, h);
        SDL_free(d);
        if (!img) continue;
        refSet(img, w, h, "");
        stbi_image_free(img);
        return;
    }
    showToast("В буфере обмена нет картинки");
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
    static const SDL_DialogFileFilter fBrush[] = {{"Набор кистей Molbert", "molbrush"}};
    static const SDL_DialogFileFilter fAvi[] = {{"Видео AVI", "avi"}};
    static const SDL_DialogFileFilter fMp4[] = {{"Видео MP4", "mp4"}};
    static const SDL_DialogFileFilter fAbr[] = {{"Кисти (Photoshop, GIMP, Krita, Procreate, Molbert)", "abr;gbr;gih;bundle;brushset;brush;molbrush"}};
    static const SDL_DialogFileFilter fPal[] = {{"Палитры GIMP и Adobe", "gpl;ase"}};
    static const SDL_DialogFileFilter fGpl[] = {{"Палитра GIMP", "gpl"}};
    static SDL_DialogFileFilter fExp[1];
    void* ud = (void*)(intptr_t)kind;
    switch (kind) {
    case 0: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fOpen, 2, nullptr, false); break;
    case 8: SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, fBrush, 1, nullptr); break;
    case 9: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fBrush, 1, nullptr, false); break;
    case 11: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fAbr, 1, nullptr, false); break;
    case 12: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fPal, 1, nullptr, false); break;
    case 13: SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, fGpl, 1, nullptr); break;
    case 10: SDL_ShowSaveFileDialog(dlgCallback, ud, app.win, app.tlFormat == 1 ? fMp4 : fAvi, 1, nullptr); break;
    case 1: case 4: case 5: case 6: case 7: SDL_ShowOpenFileDialog(dlgCallback, ud, app.win, fImg, 1, nullptr, false); break;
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

static std::atomic<int> g_workers{0};   // фоновые задачи (сохранение, видео, загрузка картинок)

// ---------------------------------------------------------------- перетаскивание файлов, картинок и ссылок
void importAbr(const std::string& path);
void loadBrushes(const std::string& path);
extern float S;   // масштаб интерфейса (ui.cpp)
static bool isImageFile(const std::string& p) {
    for (const char* e : {".png", ".jpg", ".jpeg", ".jpe", ".bmp", ".tga", ".gif", ".psd", ".pnm", ".ppm", ".pgm", ".hdr", ".pic"}) if (hasExt(p, e)) return true;
    return false;
}
static std::string extOf(const std::string& p) {
    size_t s = p.find_last_of("/\\"), d = p.find_last_of('.');
    if (d == std::string::npos || (s != std::string::npos && d < s)) return "";
    std::string e = p.substr(d);
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}
static bool docUntouched() { return app.showStart || (!app.cv.modified && app.cv.layers.size() <= 2 && app.docPath.empty()); }

// Закрываем незаконченное (фильтр, пластика, градиент, рамка), чтобы новое не смешалось со старым.
static void dropPrepare() {
    Canvas& cv = app.cv;
    if (app.mode == M_GRAD || app.mode == M_LIQ) { cv.liqCancel(); app.mode = M_NONE; }
    if (app.showBlur || app.showAdjust || app.showGradMap) { cv.filterCancel(); app.showBlur = false; app.showAdjust = false; app.showGradMap = false; }
    if (cv.drawing) cv.endStroke();
}

static int g_dropIdx = 0;          // какая по счёту картинка в одном перетаскивании (их сдвигаем лесенкой)
static float g_dropX = -1, g_dropY = -1;
static bool g_dropOpened = false;  // в этом перетаскивании уже открыт рисунок

// Один файл. x, y — куда отпустили (в окне).
static void dropFile(const std::string& p, float x, float y) {
    SDL_PathInfo info;
    if (SDL_GetPathInfo(p.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY) {   // папка картинок (например, brushtex или elemap из SAI) — набор кистей
        std::string err;
        int n = importBrushFolder(p, err);
        showToast(n ? "Добавлено кистей из папки: " + std::to_string(n) : err + " — перетащите сами файлы");
        return;
    }
    std::string ext = extOf(p);
    if (isProject(p)) {
        if (g_dropOpened) { showToast("Molbert открывает один рисунок за раз — открыт первый"); return; }
        g_dropOpened = true; dropPrepare(); guardAction("openPath:" + p); return;
    }
    if (ext == ".abr" || ext == ".molbrush") {   // кисти: добавляем и кладём копию файла в Brushes/Imported
        if (ext == ".abr") importAbr(p); else loadBrushes(p);
        std::string keep = app.brushDir + "Imported/" + fileStem(p) + ext;
        if (!app.brushDir.empty() && keep != p) SDL_CopyFile(p.c_str(), keep.c_str());
        return;
    }
    if (isBrushFile(p)) {   // GIMP, Krita, Procreate
        std::string err;
        int n = importBrushFile(p, err);
        showToast(n ? "Добавлено кистей: " + std::to_string(n) + " — набор «" + app.brushSet + "»" + (g_importNote.empty() ? "" : "\n" + g_importNote) : err);
        std::string keep = app.brushDir + "Imported/" + fileStem(p) + ext;
        if (n && !app.brushDir.empty() && keep != p) SDL_CopyFile(p.c_str(), keep.c_str());
        return;
    }
    if (ext == ".gpl" || ext == ".ase") { importPalette(p); return; }   // палитра сохранится в Palettes
    if (isImageFile(p)) {
        dropPrepare();
        if (refHit(x, y)) { refLoad(p); return; }   // на панель референса — референсом
        if (docUntouched() && !g_dropOpened && g_dropIdx == 0) {   // пустой новый холст — картинка открывается рисунком своего размера
            g_dropOpened = true;
            openPath(p);
            if (ext == ".psd") showToast("PSD открыт одной картинкой: слои PSD пока не переносятся");
            return;
        }
        if (!placeFromFile(p)) { showToast("Не удалось прочитать картинку " + fileStem(p) + ext); return; }
        placeMoveTo(x + g_dropIdx * 24 * S, y + g_dropIdx * 24 * S);
        ++g_dropIdx;
        if (ext == ".psd") showToast("PSD вставлен одной картинкой: слои PSD пока не переносятся");
        return;
    }
    showToast("Формат «" + (ext.empty() ? fileStem(p) : ext) + "» не поддерживается. Подойдут: картинки PNG, JPG, BMP, GIF, TGA, PSD, рисунки .molbert, кисти .abr .gbr .gih .bundle .brushset, палитры .gpl .ase");
}

static std::string pctDecode(const std::string& u) {
    std::string o;
    for (size_t i = 0; i < u.size(); ++i) {
        if (u[i] == '%' && i + 2 < u.size() && std::isxdigit((unsigned char)u[i + 1]) && std::isxdigit((unsigned char)u[i + 2])) { o += (char)std::stoi(u.substr(i + 1, 2), nullptr, 16); i += 2; }
        else o += u[i];
    }
    return o;
}
static bool b64decode(const std::string& in, std::vector<uint8_t>& out) {
    auto val = [](char c) -> int { if (c >= 'A' && c <= 'Z') return c - 'A'; if (c >= 'a' && c <= 'z') return c - 'a' + 26; if (c >= '0' && c <= '9') return c - '0' + 52; if (c == '+' || c == '-') return 62; if (c == '/' || c == '_') return 63; return -1; };
    uint32_t acc = 0; int bits = 0;
    for (char c : in) {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
        int v = val(c); if (v < 0) return false;
        acc = (acc << 6) | (uint32_t)v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((uint8_t)(acc >> bits)); }
    }
    return !out.empty();
}

// Скачанные из браузера картинки: поток кладёт путь сюда, главный цикл вставляет.
static std::mutex g_dlMx;
static std::vector<std::string> g_dlDone;

// Перетащили текст: путь, file://-ссылку, data:-картинку или ссылку на картинку из браузера.
static void dropText(const std::string& text, float x, float y) {
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find_first_of("\r\n", p);
        std::string l = text.substr(p, e == std::string::npos ? std::string::npos : e - p);
        p = e == std::string::npos ? text.size() : e + 1;
        while (!l.empty() && (l.back() == ' ' || l.back() == '\t')) l.pop_back();
        while (!l.empty() && (l[0] == ' ' || l[0] == '\t')) l.erase(0, 1);
        if (l.empty() || l[0] == '#') continue;
        if (l.rfind("file://", 0) == 0) {   // file:///C:/… или file:///home/…
            std::string path = pctDecode(l.substr(7));
            if (path.rfind("localhost/", 0) == 0) path = path.substr(9);
#ifdef _WIN32
            if (path.size() > 2 && path[0] == '/' && path[2] == ':') path = path.substr(1);
#endif
            dropFile(path, x, y);
        } else if (l.rfind("data:image/", 0) == 0) {   // картинка прямо в ссылке
            size_t c = l.find(";base64,");
            std::vector<uint8_t> bytes; int w = 0, h = 0;
            uint8_t* img = c != std::string::npos && b64decode(l.substr(c + 8), bytes) ? decodeImage(bytes.data(), bytes.size(), w, h) : nullptr;
            if (!img) { showToast("Не удалось прочитать картинку из ссылки"); continue; }
            dropPrepare();
            bool ok = placeBegin(img, w, h, "Картинка");
            stbi_image_free(img);
            if (ok) { placeMoveTo(x, y); showToast("Тяните за середину, углы или кружок сверху. Enter — применить, Esc — отмена"); }
        } else if (l.rfind("http://", 0) == 0 || l.rfind("https://", 0) == 0) {
#ifdef _WIN32
            showToast("Загружаю картинку…");
            g_dropX = x; g_dropY = y;
            ++g_workers;
            std::thread([l] {   // скачиваем во временный файл, в фоне — окно не замирает
                std::wstring url, tmp;
                int n = MultiByteToWideChar(CP_UTF8, 0, l.c_str(), -1, nullptr, 0);
                url.resize(n); MultiByteToWideChar(CP_UTF8, 0, l.c_str(), -1, url.data(), n);
                wchar_t dir[MAX_PATH], file[MAX_PATH];
                GetTempPathW(MAX_PATH, dir); GetTempFileNameW(dir, L"mol", 0, file);
                bool ok = URLDownloadToFileW(nullptr, url.c_str(), file, 0, nullptr) == S_OK;
                char u8[MAX_PATH * 4];
                WideCharToMultiByte(CP_UTF8, 0, file, -1, u8, sizeof u8, nullptr, nullptr);
                { std::lock_guard<std::mutex> lk(g_dlMx); g_dlDone.push_back(ok ? std::string(u8) : std::string()); }
                --g_workers;
                SDL_Event ev{}; ev.type = SDL_EVENT_USER; SDL_PushEvent(&ev);   // разбудить главный цикл
            }).detach();
#else
            showToast("Перетащите саму картинку из папки или сохраните её из браузера");
#endif
        } else dropFile(l, x, y);
    }
}

// Главный цикл: картинки, скачанные по ссылке, — вставить.
static void dropTick() {
    std::vector<std::string> done;
    { std::lock_guard<std::mutex> lk(g_dlMx); done.swap(g_dlDone); }
    for (auto& f : done) {
        if (f.empty()) { showToast("Не удалось скачать картинку — сохраните её и перетащите файлом"); continue; }
        size_t n = 0; void* d = SDL_LoadFile(f.c_str(), &n);
        int w = 0, h = 0;
        uint8_t* img = d ? decodeImage(d, n, w, h) : nullptr;
        if (d) SDL_free(d);
        if (img) SDL_RemovePath(f.c_str());   // временный файл больше не нужен
        if (!img) {   // не картинка: может быть набор кистей или палитра (перетащили из загрузок браузера)
            std::string ext;   // у временного файла расширение .tmp — тип узнаём по содержимому
            if (n >= 8) {
                d = SDL_LoadFile(f.c_str(), &n);
                const uint8_t* b = (const uint8_t*)d;
                if (b && n >= 8 && (std::memcmp(b + 4, "8BIM", 4) == 0)) ext = ".abr";
                else if (b && n >= 4 && std::memcmp(b, "GIMP", 4) == 0) ext = ".gpl";
                else if (b && n >= 4 && std::memcmp(b, "ASEF", 4) == 0) ext = ".ase";
                if (d) SDL_free(d);
            }
            if (!ext.empty()) {
                std::string named = f + ext;
                if (SDL_RenamePath(f.c_str(), named.c_str())) { dropFile(named, g_dropX, g_dropY); SDL_RemovePath(named.c_str()); continue; }
            }
            SDL_RemovePath(f.c_str());
            showToast("По ссылке не картинка и не кисти — сохраните файл и перетащите его из папки");
            continue;
        }
        dropPrepare();
        bool ok = placeBegin(img, w, h, "Картинка");
        stbi_image_free(img);
        if (ok) { placeMoveTo(g_dropX, g_dropY); showToast("Тяните за середину, углы или кружок сверху. Enter — применить, Esc — отмена"); }
    }
}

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

// Палитра из файла: новой вкладкой (одноимённая — заменяется).
void importPalette(const std::string& p) {
    Palette pl; std::string err;
    if (!loadPaletteFile(p, pl, err)) { showToast(err); return; }
    app.palette();
    int at = -1;
    for (size_t i = 0; i < app.pals.size(); ++i) if (app.pals[i].name == pl.name) at = (int)i;
    for (char& c : pl.name) if (c == '|' || c == '\n' || c == '\r') c = ' ';
    size_t n = pl.colors.size();
    if (at >= 0) app.pals[at] = std::move(pl); else { app.pals.push_back(std::move(pl)); at = (int)app.pals.size() - 1; }
    app.palIdx = at;
    saveSettings();
    showToast("Палитра «" + app.pals[at].name + "»: " + std::to_string(n) + " цв.");
}

static bool saveBrushes(const std::string& path);
void loadBrushes(const std::string& path);
void importAbr(const std::string& path);
static void commitBind(const std::string& k);
void requestImageMenu();
int checkIcons();
static void saveTimelapse(const std::string& path);
static void removeAutosave();

static bool saveTo(const std::string& p) {
    if (app.place.active) placeCommit();
    if (!app.cv.saveProject(p)) return false;
    removeAutosave();
    return true;
}

static bool processDialogs() {
    std::vector<DlgResult> q;
    { std::lock_guard<std::mutex> lk(dlgMx); q.swap(dlgQueue); }
    if (q.empty()) return false;
    for (auto& r : q) {
        std::string p = r.path;
        if (p.empty()) { if (r.kind == 2) app.afterSave.clear(); continue; }
        switch (r.kind) {
        case 0: openPath(p); break;
        case 1: if (!placeFromFile(p)) showToast("Не удалось открыть картинку"); break;
        case 2:
            if (!hasExt(p, ".molbert")) p += ".molbert";
            if (saveTo(p)) {
                app.docPath = p; addRecentFile(p); showToast("Сохранено");
                if (!app.afterSave.empty()) runPending(app.afterSave);
            } else showToast("Не удалось сохранить");
            app.afterSave.clear();
            break;
        case 3: {
            std::string ext = std::string(".") + kExportExt[app.exportFmt];
            if (!hasExt(p, ext.c_str()) && !(app.exportFmt == 1 && hasExt(p, ".jpeg"))) p += ext;
            if (app.place.active) placeCommit();
            bool ok = app.cv.saveImage(p, app.exportFmt, app.jpgQ, app.exportBg);
            showToast(ok ? std::string("Экспортировано: ") + kExportName[app.exportFmt] : "Не удалось экспортировать");
            break;
        }
        case 7: refLoad(p); break;
        case 8: if (!hasExt(p, ".molbrush")) p += ".molbrush"; showToast(saveBrushes(p) ? "Набор кистей сохранён" : "Не удалось сохранить"); break;
        case 9: loadBrushes(p); break;
        case 11: {
            if (hasExt(p, ".abr")) importAbr(p);
            else if (hasExt(p, ".molbrush")) loadBrushes(p);
            else { std::string err; int n = importBrushFile(p, err); showToast(n ? "Добавлено кистей: " + std::to_string(n) + " — набор «" + app.brushSet + "»" + (g_importNote.empty() ? "" : "\n" + g_importNote) : err); }
            break;
        }
        case 12: importPalette(p); break;
        case 13: if (!hasExt(p, ".gpl")) p += ".gpl"; showToast(savePaletteGpl(p, app.pals[app.palIdx]) ? "Палитра сохранена" : "Не удалось сохранить палитру"); break;
        case 10: {
            const char* ext = app.tlFormat == 1 ? ".mp4" : ".avi";
            if (!hasExt(p, ext)) p += ext;
            saveTimelapse(p);
            break;
        }
        case 4: loadTipFromImage(p, 0); break;
        case 5: loadTipFromImage(p, 1); break;
        case 6: loadTipFromImage(p, 2); break;
        }
    }
    return true;
}

void saveProject(bool as) {
    if (as || app.docPath.empty()) { openFileDialog(2); return; }
    if (saveTo(app.docPath)) { addRecentFile(app.docPath); showToast("Сохранено"); }
    else showToast("Не удалось сохранить");
}

// ---------------------------------------------------------------- фоновые задачи
static std::atomic<bool> g_autosaving{false};

static std::string autosavePath() { return app.autoDir + "autosave.molbert"; }
static std::string recoveredPath() { return app.autoDir + "recovered.molbert"; }

static void removeAutosave() {
    SDL_RemovePath(autosavePath().c_str());
    SDL_RemovePath((app.autoDir + "autosave.txt").c_str());
}

// После сбоя: прошлый автосейв откладываем отдельно и предлагаем восстановить.
static void checkRecovery() {
    SDL_PathInfo info;
    if (SDL_GetPathInfo(autosavePath().c_str(), &info)) {
        SDL_RemovePath(recoveredPath().c_str());
        SDL_RenamePath(autosavePath().c_str(), recoveredPath().c_str());
        size_t n = 0;
        char* t = (char*)SDL_LoadFile((app.autoDir + "autosave.txt").c_str(), &n);
        std::string doc = t ? std::string(t, n) : "";
        SDL_free(t);
        SDL_SaveFile((app.autoDir + "recovered.txt").c_str(), doc.data(), doc.size());
        SDL_RemovePath((app.autoDir + "autosave.txt").c_str());
    }
    if (SDL_GetPathInfo(recoveredPath().c_str(), &info)) {
        app.recoveryPath = recoveredPath();
        size_t n = 0;
        char* t = (char*)SDL_LoadFile((app.autoDir + "recovered.txt").c_str(), &n);
        app.recoveryDoc = t ? std::string(t, n) : "";
        SDL_free(t);
    }
}

void dropRecovery() {
    SDL_RemovePath(recoveredPath().c_str());
    SDL_RemovePath((app.autoDir + "recovered.txt").c_str());
    app.recoveryPath.clear(); app.recoveryDoc.clear();
}

void recoverAutosave() {
    if (app.recoveryPath.empty()) return;
    if (app.cv.loadProject(app.recoveryPath)) {
        app.docPath = app.recoveryDoc;
        app.cv.modified = true;   // ещё не сохранено туда, где лежал рисунок
        fitView();
        app.showStart = app.showFile = false;
        showToast("Рисунок восстановлен — сохраните его");
        dropRecovery();
    } else showToast("Не удалось восстановить");
}

static void autosaveTick() {
    static double last = now();
    static int lastEdit = -1;
    Canvas& cv = app.cv;
    if (app.autosaveMin <= 0 || !cv.modified || cv.drawing || app.place.active || g_autosaving) return;
    static double period = getenv("MOLBERT_AUTOSAVE_SEC") ? std::atof(getenv("MOLBERT_AUTOSAVE_SEC")) : 0;   // для проверки
    if (cv.editCount == lastEdit || now() - last < (period > 0 ? period : app.autosaveMin * 60.0)) return;
    last = now(); lastEdit = cv.editCount;
    auto snap = cv.snapshot(true);
    std::string doc = app.docPath, path = autosavePath(), info = app.autoDir + "autosave.txt";
    g_autosaving = true; ++g_workers;
    std::thread([snap, doc, path, info] {
        if (Canvas::writeProject(*snap, path)) SDL_SaveFile(info.c_str(), doc.data(), doc.size());
        g_autosaving = false; --g_workers;
    }).detach();
}

// ---------------------------------------------------------------- таймлапс
static void timelapseTick() {
    static int last = -1;
    static double lastT = 0;
    Canvas& cv = app.cv;
    if (!app.timelapse || cv.drawing || app.place.active || cv.editCount == last || now() - lastT < .35) return;
    if (g_workers > 3) return;
    last = cv.editCount; lastT = now();
    int w, h;
    auto px = cv.smallRGBA(960, w, h);
    ++g_workers;
    std::thread([px = std::move(px), w, h] {
        std::vector<uint8_t> jpg;
        stbi_write_jpg_to_func(pngToVec, &jpg, w, h, 4, px.data(), 82);
        {
            std::lock_guard<std::mutex> lk(app.cv.tlMx);
            auto& tl = app.cv.tl;
            tl.push_back(std::move(jpg));
            if (tl.size() > 1600) {   // слишком длинно — оставляем каждый второй кадр
                std::vector<std::vector<uint8_t>> t2;
                bool even = tl.size() % 2 == 0;
                for (size_t i = 0; i < tl.size(); i += 2) t2.push_back(std::move(tl[i]));
                if (even) t2.push_back(std::move(tl.back()));
                tl.swap(t2);
            }
        }
        --g_workers;
    }).detach();
}

// Видео MJPEG в AVI: открывается в VLC, браузерах, большинстве плееров и видеоредакторов.
static bool writeAvi(const std::string& path, const std::vector<std::vector<uint8_t>>& frames, int w, int h, int fps) {
    std::vector<uint8_t> o;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back((v >> (i * 8)) & 255); };
    auto u16 = [&](uint16_t v) { o.push_back(v & 255); o.push_back(v >> 8); };
    auto cc = [&](const char* s) { o.insert(o.end(), s, s + 4); };
    auto at = [&](size_t pos, uint32_t v) { for (int i = 0; i < 4; ++i) o[pos + i] = (v >> (i * 8)) & 255; };
    uint32_t maxSz = 0;
    for (auto& f : frames) maxSz = std::max(maxSz, (uint32_t)f.size());
    cc("RIFF"); size_t riff = o.size(); u32(0); cc("AVI ");
    cc("LIST"); size_t hdrl = o.size(); u32(0); cc("hdrl");
    cc("avih"); u32(56);
    u32(1000000 / fps); u32(maxSz * fps); u32(0); u32(0x10); u32((uint32_t)frames.size()); u32(0); u32(1); u32(maxSz + 8);
    u32(w); u32(h); u32(0); u32(0); u32(0); u32(0);
    cc("LIST"); size_t strl = o.size(); u32(0); cc("strl");
    cc("strh"); u32(56);
    cc("vids"); cc("MJPG"); u32(0); u16(0); u16(0); u32(0); u32(1); u32(fps); u32(0); u32((uint32_t)frames.size()); u32(maxSz + 8);
    u32(0xFFFFFFFF); u32(0); u16(0); u16(0); u16((uint16_t)w); u16((uint16_t)h);
    cc("strf"); u32(40);
    u32(40); u32(w); u32(h); u16(1); u16(24); cc("MJPG"); u32(w * h * 3); u32(0); u32(0); u32(0); u32(0);
    at(strl, (uint32_t)(o.size() - strl - 4));
    at(hdrl, (uint32_t)(o.size() - hdrl - 4));
    cc("LIST"); size_t movi = o.size(); u32(0); cc("movi");
    size_t moviStart = movi + 4;
    std::vector<std::pair<uint32_t, uint32_t>> idx;
    for (auto& f : frames) {
        idx.push_back({(uint32_t)(o.size() - moviStart), (uint32_t)f.size()});
        cc("00dc"); u32((uint32_t)f.size());
        o.insert(o.end(), f.begin(), f.end());
        if (f.size() & 1) o.push_back(0);
    }
    at(movi, (uint32_t)(o.size() - movi - 4));
    cc("idx1"); u32((uint32_t)(idx.size() * 16));
    for (auto& e : idx) { cc("00dc"); u32(0x10); u32(e.first); u32(e.second); }
    at(riff, (uint32_t)(o.size() - riff - 4));
    return SDL_SaveFile(path.c_str(), o.data(), o.size());
}

#ifdef _WIN32
// MP4 (H.264) через Media Foundation — кодировщик есть в Windows 10 и 11.
static bool writeMp4(const std::string& path, const std::vector<std::vector<uint8_t>>& frames, int w, int h, int fps) {
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // фоновый поток: COM нужен Media Foundation
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL))) { if (SUCCEEDED(com)) CoUninitialize(); return false; }
    bool ok = false;
    IMFSinkWriter* sw = nullptr;
    IMFMediaType *out = nullptr, *in = nullptr;
    DWORD si = 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wp(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wp.data(), n);
    do {
        if (FAILED(MFCreateSinkWriterFromURL(wp.c_str(), nullptr, nullptr, &sw))) break;
        MFCreateMediaType(&out);
        out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        out->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)std::clamp(w * h * fps / 3, 800000, 12000000));
        out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeSize(out, MF_MT_FRAME_SIZE, w, h);
        MFSetAttributeRatio(out, MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(out, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (FAILED(sw->AddStream(out, &si))) break;
        MFCreateMediaType(&in);
        in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        in->SetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32)(w * 4));   // строки сверху вниз
        MFSetAttributeSize(in, MF_MT_FRAME_SIZE, w, h);
        MFSetAttributeRatio(in, MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(in, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (FAILED(sw->SetInputMediaType(si, in, nullptr))) break;
        if (FAILED(sw->BeginWriting())) break;
        const LONGLONG dur = 10000000LL / fps;
        bool good = true;
        for (size_t i = 0; i < frames.size() && good; ++i) {
            int iw, ih, c;
            uint8_t* img = stbi_load_from_memory(frames[i].data(), (int)frames[i].size(), &iw, &ih, &c, 3);
            if (!img || iw != w || ih != h) { if (img) stbi_image_free(img); continue; }
            IMFMediaBuffer* buf = nullptr; IMFSample* smp = nullptr;
            good = SUCCEEDED(MFCreateMemoryBuffer(DWORD(w * h * 4), &buf));
            BYTE* d = nullptr;
            if (good && SUCCEEDED(buf->Lock(&d, nullptr, nullptr))) {
                for (size_t k = 0; k < size_t(w) * h; ++k) { d[k * 4] = img[k * 3 + 2]; d[k * 4 + 1] = img[k * 3 + 1]; d[k * 4 + 2] = img[k * 3]; d[k * 4 + 3] = 255; }
                buf->Unlock();
                buf->SetCurrentLength(DWORD(w * h * 4));
                good = SUCCEEDED(MFCreateSample(&smp)) && SUCCEEDED(smp->AddBuffer(buf)) && SUCCEEDED(smp->SetSampleTime(LONGLONG(i) * dur)) &&
                       SUCCEEDED(smp->SetSampleDuration(dur)) && SUCCEEDED(sw->WriteSample(si, smp));
            } else good = false;
            if (smp) smp->Release();
            if (buf) buf->Release();
            stbi_image_free(img);
        }
        ok = good && SUCCEEDED(sw->Finalize());
    } while (false);
    if (in) in->Release();
    if (out) out->Release();
    if (sw) sw->Release();
    MFShutdown();
    if (SUCCEEDED(com)) CoUninitialize();
    return ok;
}
#endif

static void saveTimelapse(const std::string& path) {
    std::vector<std::vector<uint8_t>> frames;
    { std::lock_guard<std::mutex> lk(app.cv.tlMx); frames = app.cv.tl; }
    if (frames.size() < 2) { showToast("Таймлапс пуст — порисуйте немного"); return; }
    int w, h;
    auto pin = [&](const std::vector<uint8_t>& f, int& iw, int& ih) { int c; return stbi_load_from_memory(f.data(), (int)f.size(), &iw, &ih, &c, 3); };
    { uint8_t* l = pin(frames.back(), w, h); if (!l) { showToast("Не удалось собрать видео"); return; } stbi_image_free(l); }
    showToast("Собираю видео…");
    ++g_workers;
    std::thread([frames = std::move(frames), w, h, path, pin]() mutable {
        for (auto& f : frames) {   // кадры другого размера (холст меняли) — вписываем на белое поле
            int iw, ih, c;
            if (!stbi_info_from_memory(f.data(), (int)f.size(), &iw, &ih, &c) || (iw == w && ih == h)) continue;
            uint8_t* img = pin(f, iw, ih);
            if (!img) continue;
            std::vector<uint8_t> out(size_t(w) * h * 3, 255);
            float s = std::min((float)w / iw, (float)h / ih);
            int ow = (int)(iw * s), oh = (int)(ih * s), ox = (w - ow) / 2, oy = (h - oh) / 2;
            for (int y = 0; y < oh; ++y) for (int x = 0; x < ow; ++x) {
                int sx = std::min(iw - 1, (int)(x / s)), sy = std::min(ih - 1, (int)(y / s));
                std::memcpy(&out[(size_t(y + oy) * w + x + ox) * 3], &img[(size_t(sy) * iw + sx) * 3], 3);
            }
            stbi_image_free(img);
            f.clear();
            stbi_write_jpg_to_func(pngToVec, &f, w, h, 3, out.data(), 85);
        }
        int fps = std::clamp((int)frames.size() / 15, 6, 30);
        for (int i = 0; i < fps * 2; ++i) frames.push_back(frames.back());   // готовый рисунок пару секунд
        bool ok = false;
        std::string msg;
#ifdef _WIN32
        if (hasExt(path, ".mp4")) {
            ok = writeMp4(path, frames, w, h, fps);
            if (!ok) {   // кодировщика нет (например, Windows N без медиа-компонентов) — сохраняем AVI рядом
                std::string avi = path.substr(0, path.size() - 4) + ".avi";
                ok = writeAvi(avi, frames, w, h, fps);
                msg = ok ? "MP4 не получилось — сохранено в AVI рядом" : "";
            }
        } else
#endif
        ok = writeAvi(path, frames, w, h, fps);
        if (msg.empty()) msg = ok ? "Таймлапс сохранён" : "Не удалось сохранить видео";
        { std::lock_guard<std::mutex> lk(g_toastMx); g_pendingToast = msg; }
        --g_workers;
    }).detach();
}

void exportTimelapse() {
    size_t n;
    { std::lock_guard<std::mutex> lk(app.cv.tlMx); n = app.cv.tl.size(); }
    if (n < 2) { showToast("Таймлапс пуст — он пишется, пока вы рисуете"); return; }
    openFileDialog(10);
}

// ---------------------------------------------------------------- наборы кистей
// .molbrush: строка «MOLBRUSH1», затем для каждой кисти строка параметров и PNG формы (если есть).
static bool saveBrushes(const std::string& path) {
    std::vector<uint8_t> o;
    auto put = [&](const std::string& s) { o.insert(o.end(), s.begin(), s.end()); };
    put("MOLBRUSH1\n");
    for (auto& b : app.brushes) {
        put("brush=" + brushLine(b) + "\n");
        size_t n = 0;
        void* d = b.tip.empty() ? nullptr : SDL_LoadFile((app.shapeDir + b.tip).c_str(), &n);
        put("tip=" + std::to_string(d ? n : 0) + "\n");
        if (d) { o.insert(o.end(), (uint8_t*)d, (uint8_t*)d + n); SDL_free(d); }
        put("\n");
        std::string ext = brushExtLines(b);   // динамика и пр.: строки ext.* (старые версии их пропускают)
        for (size_t a = 0, e; a < ext.size(); a = e + 1) { e = ext.find('\n', a); if (e == std::string::npos) e = ext.size(); put("ext." + ext.substr(a, e - a) + "\n"); }
    }
    return SDL_SaveFile(path.c_str(), o.data(), o.size());
}

// Импорт кистей Photoshop: каждая картинка-отпечаток становится кистью с формой из картинки,
// все — в новый набор с именем файла. Форма хранится в исходном разрешении; видеокарта рисует её через mipmap.
// Наборы кистей из Photoshop, GIMP и т. п. часто сохранены без динамики: отпечаток одного размера, не поворачивается,
// с большим интервалом — на деле это штамп. Чтобы рисовать ими как кистью:
//  размер и плотность от нажима пера; отпечаток поворачивается по ходу штриха (ворс ложится вдоль мазка);
//  отпечатки идут часто — мазок сплошной, без «бусин»; краска набирается от повторных проходов.
void importedBrushFeel(Brush& b) {
    b.ps = true; b.minSize = .3f; b.pcurve = 1;
    b.po = true;
    b.follow = true;
    b.angle = 90;   // длинная сторона отпечатка — поперёк штриха (как плоская кисть): полосы ворса тянутся вдоль мазка
    b.sp = std::min(b.sp, .1f);
    b.flow = .75f;  // не сплошь с первого касания — фактура отпечатка видна
    b.jitter = std::max(b.jitter, .03f);   // лёгкое дрожание угла (±5°) — без ровной «ряби» от одинаковых отпечатков
    b.single = false;
}

void importAbr(const std::string& path) {
    std::vector<AbrBrush> list;
    std::string err;
    if (!loadAbr(path, list, err)) { showToast(err); return; }
    std::string stem = path;
    size_t sl = stem.find_last_of("/\\");
    if (sl != std::string::npos) stem = stem.substr(sl + 1);
    if (stem.size() > 4) stem.resize(stem.size() - 4);
    stem = niceSetName(stem);
    std::string setName = stem;
    auto setExists = [&](const std::string& n) { return std::any_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& b) { return b.set == n; }); };
    for (int k = 2; setExists(setName); ++k) setName = stem + " " + std::to_string(k);
    uint32_t h = 2166136261u;
    for (char c : setName) h = (h ^ (uint8_t)c) * 16777619u;
    int first = (int)app.brushes.size();
    std::map<std::string, int> missing;   // что из файла движок не умеет → у скольких кистей
    for (size_t i = 0; i < list.size(); ++i) {
        AbrBrush& a = list[i];
        Brush b;
        b.name = a.name; b.set = setName;
        int W = a.w, H = a.h;
        if (!a.computed && W > 0 && H > 0) {
            float sc = std::min(1.f, 4096.f / std::max(W, H));   // форма — в исходном разрешении (предел видеокарты учитывает загрузка)
            int w2 = std::max(1, (int)std::lround(W * sc)), h2 = std::max(1, (int)std::lround(H * sc));
            // квадратная картинка: отпечаток по центру, чтобы не растягивался при повороте
            int N = std::max(w2, h2);
            std::vector<uint8_t> img(size_t(N) * N * 4, 255);
            for (size_t k = 0; k < img.size(); k += 4) img[k + 3] = 0;
            int ox = (N - w2) / 2, oy = (N - h2) / 2;
            for (int y = 0; y < h2; ++y) for (int x = 0; x < w2; ++x) {   // уменьшение усреднением
                int x0 = x * W / w2, x1 = std::max(x0 + 1, (x + 1) * W / w2), y0 = y * H / h2, y1 = std::max(y0 + 1, (y + 1) * H / h2);
                uint32_t acc = 0, n = 0;
                for (int yy = y0; yy < y1; ++yy) for (int xx = x0; xx < x1; ++xx) { acc += a.gray[size_t(yy) * W + xx]; ++n; }
                img[(size_t(y + oy) * N + x + ox) * 4 + 3] = (uint8_t)(acc / std::max(1u, n));
            }
            char fn[96];
            std::snprintf(fn, sizeof fn, "abr_%08x_%zu.png", h, i);
            stbi_write_png((app.shapeDir + fn).c_str(), N, N, 4, img.data(), N * 4);
            b.tip = fn;
            b.hard = 1;
        } else b.hard = std::clamp(a.hardness, 0.f, .99f);   // круглая кисть Photoshop: круг с её жёсткостью
        float d = a.diameter > 0 ? a.diameter : (float)std::max(W, H);
        b.size = std::clamp(d, 1.f, 120.f);   // начальный размер не больше 120 px (в наборах до 2500) — дальше клавишами
        // Всё остальное — ровно из файла: интервал, угол, сплющенность, отражения и динамика пресета.
        // Чего в пресете нет — того нет и в Photoshop: нажим, поворот, разброс не добавляются.
        b.sp = a.spacing > 0 ? std::clamp(a.spacing, .01f, 10.f) : .25f;
        b.flow = 1; b.op = 1; b.stab = 0;
        b.angle = a.angle != 0 ? -a.angle : 0.f;   // в Photoshop угол — против часовой стрелки
        b.ratio = std::clamp(a.roundness, .02f, 1.f);
        b.flipX = a.flipX; b.flipY = a.flipY;
        b.dyn = a.dyn; b.dyn.custom = true;
        b.ps = b.dyn.l[DP_SIZE][DS_PRESSURE].on; b.po = b.dyn.l[DP_OPACITY][DS_PRESSURE].on || b.dyn.l[DP_FLOW][DS_PRESSURE].on;   // для подписи «реагирует на нажим»
        b.minSize = 0;
        b.scatter = a.scatter;
        b.wet = a.wet;
        auto grayPng = [&](const std::vector<uint8_t>& g, int W2, int H2, const std::string& path, bool square) {   // серое: 255 — краска
            int N = square ? std::max(W2, H2) : 0, PW = square ? N : W2, PH = square ? N : H2;
            std::vector<uint8_t> img(size_t(PW) * PH * 4, 255);
            for (size_t k = 0; k < img.size(); k += 4) img[k + 3] = square ? 0 : 255;
            int ox = (PW - W2) / 2, oy = (PH - H2) / 2;
            for (int y = 0; y < H2; ++y) for (int x = 0; x < W2; ++x) {
                uint8_t v = g[size_t(y) * W2 + x];
                uint8_t* o = &img[(size_t(y + oy) * PW + x + ox) * 4];
                if (square) o[3] = v; else o[0] = o[1] = o[2] = v;   // узор — яркость, форма — прозрачность
            }
            return stbi_write_png(path.c_str(), PW, PH, 4, img.data(), PW * 4) != 0;
        };
        if (a.dual) {   // двойная кисть: своя форма (или круг), размер — относительно основной
            b.dual = true;
            if (!a.dualGray.empty()) {
                char fn2[96]; std::snprintf(fn2, sizeof fn2, "abr_%08x_%zu_dual.png", h, i);
                if (grayPng(a.dualGray, a.dualW, a.dualH, app.shapeDir + fn2, true)) b.dualTip = fn2;
            }
            float md = a.diameter > 0 ? a.diameter : (float)std::max(W, H);
            b.dualSize = (a.dualDiam > 0 && md > 0) ? std::clamp(a.dualDiam / md, .02f, 5.f) : .5f;
            b.dualSp = a.dualSp; b.dualScatter = a.dualScatter; b.dualCount = a.dualCount; b.dualMode = a.dualMode;
        }
        if (!a.texGray.empty()) {   // текстура: узор из файла — в Brushes/Patterns
            std::string dir = app.brushDir + "Patterns/";
            SDL_CreateDirectory(dir.c_str());
            uint32_t ph = 2166136261u;
            for (char c : a.texId) ph = (ph ^ (uint8_t)c) * 16777619u;
            char pn[64]; std::snprintf(pn, sizeof pn, "abr_%08x.png", ph);
            SDL_PathInfo pi;
            if (SDL_GetPathInfo((dir + pn).c_str(), &pi) || grayPng(a.texGray, a.texW, a.texH, dir + pn, false)) {
                b.tex = pn; b.texScale = a.texScale; b.texDepth = a.texDepth; b.texInvert = a.texInvert; b.texMode = a.texMode;
                b.texBright = 0; b.texContrast = 1;
            }
        }
        if (a.count > 1) { b.spray = true; b.sprCount = std::min(8, a.count); }
        for (auto& u : a.unsupported) { b.unsupported += (b.unsupported.empty() ? "" : "; ") + u; ++missing[u]; }
        app.brushes.push_back(b);
    }
    app.brushSet = setName;
    selectBrush(first);
    saveSettings();
    std::string msg = "Добавлено кистей: " + std::to_string(list.size()) + " — набор «" + setName + "»";
    if (!missing.empty()) {   // честно: что из файла не перенесено
        msg += "\nНе перенесено (движок пока не умеет): ";
        int k = 0;
        for (auto& m : missing) { if (k++) msg += "; "; msg += m.first + " (" + std::to_string(m.second) + ")"; if (k >= 4 && missing.size() > 4) { msg += "…"; break; } }
        msg += ". Подробно — в редакторе кисти, раздел «Динамика».";
    }
    showToast(msg);
}

void loadBrushes(const std::string& path) {
    size_t n = 0;
    char* d = (char*)SDL_LoadFile(path.c_str(), &n);
    if (!d) { showToast("Не удалось открыть набор"); return; }
    std::string all(d, n);
    SDL_free(d);
    if (all.rfind("MOLBRUSH1\n", 0) != 0) { showToast("Это не набор кистей Molbert"); return; }
    size_t p = 10;
    int added = 0;
    auto line = [&](std::string& out) {
        size_t e = all.find('\n', p);
        if (e == std::string::npos) return false;
        out = all.substr(p, e - p); p = e + 1;
        return true;
    };
    std::string l;
    while (line(l)) {
        if (l.rfind("brush=", 0) != 0) continue;
        Brush b;
        if (!parseBrushLine(l.substr(6), b)) continue;
        std::string t;
        if (!line(t) || t.rfind("tip=", 0) != 0) break;
        size_t sz = (size_t)std::strtoull(t.c_str() + 4, nullptr, 10);
        if (p + sz > all.size()) break;
        b.tip.clear();
        if (sz) {
            std::string name = "tip_" + std::to_string(SDL_GetTicksNS()) + "_" + std::to_string(added) + ".png";
            if (SDL_SaveFile((app.shapeDir + name).c_str(), all.data() + p, sz)) b.tip = name;
        }
        p += sz;
        if (p < all.size() && all[p] == '\n') ++p;
        while (all.compare(p, 4, "ext.") == 0) {   // расширенные настройки этой кисти
            std::string x;
            if (!line(x)) break;
            size_t eq = x.find('=');
            if (eq != std::string::npos) applyBrushExt(b, x.substr(4, eq - 4), x.substr(eq + 1));
        }
        std::string base = b.name;
        for (int k = 2; std::any_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == b.name; }); ++k)
            b.name = base + " " + std::to_string(k);
        app.brushes.push_back(b);
        ++added;
    }
    saveSettings();
    showToast(added ? "Добавлено кистей: " + std::to_string(added) : "В наборе нет кистей");
}

void exportBrushes() { openFileDialog(8); }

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
    if (id == "holdLine") return "line";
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
        // с инструментом выделения Shift и Alt — добавить и вычесть, а не удержание
        // у выделения и правки линий Shift — добавить к выбору, Alt — вычесть: жесты на этих клавишах тут не включаются
        bool selMods = (app.tool == "select" && (m == "Shift" || m == "Alt")) || (app.tool == "vecEdit" && m == "Shift");
        if (!m.empty() && !selMods) for (auto& a : ACTS) if (a.hold && app.binds[a.id] == m) { h = a.id; break; }
    }
    if (h == "holdErase" && app.hold != "holdErase") {   // ластик на время: запоминаем кисть и вернёмся к ней
        app.holdEraseFrom = app.tool == "draw" && !app.brushes[app.cur].erase ? app.cur : -1;
        if (!(app.tool == "draw" && app.brushes[app.cur].erase)) toggleEraser();
    }
    if (app.hold == "holdErase" && h != "holdErase" && app.holdEraseFrom >= 0) { selectBrush(app.holdEraseFrom); app.holdEraseFrom = -1; }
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
    for (auto& a : ACTS) if (!a.hold) v.push_back(a.id);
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

// ---------------------------------------------------------------- правка линий векторного слоя
bool vecSelValid() {
    Canvas& cv = app.cv;
    if (cv.layers.empty() || !cv.active().vec || app.vecSelLayer != cv.active().id) return false;
    auto& vs = cv.active().vs;
    app.vecSel.erase(std::remove_if(app.vecSel.begin(), app.vecSel.end(), [&](int i) { return i < 0 || i >= (int)vs.size(); }), app.vecSel.end());
    return !app.vecSel.empty();
}
void vecSelClear() { app.vecSel.clear(); app.vecSelLayer = -1; }
static FRect vecSelBox() {
    FRect f;
    auto& vs = app.cv.active().vs;
    for (int i : app.vecSel) { FRect b = app.cv.vecBox(vs[i]); f.add(b.x0, b.y0, b.x1, b.y1); }
    return f;
}
// Изменить выбранные линии: fn(линия, исходная) для каждой; один шаг истории.
template <class F> static void vecEditSel(const char* label, F fn) {
    if (!vecSelValid()) return;
    Canvas& cv = app.cv;
    Layer& L = cv.active();
    std::vector<VStroke> before = L.vs;
    FRect area = vecSelBox();
    for (int i : app.vecSel) fn(L.vs[i], before[i]);
    FRect a2 = vecSelBox(); area.add(a2.x0, a2.y0, a2.x1, a2.y1);
    cv.vecRedraw(L, Rect{(int)std::floor(area.x0), (int)std::floor(area.y0), (int)std::ceil(area.x1), (int)std::ceil(area.y1)});
    cv.vecCommit(L, std::move(before), area, label);
}
void vecDeleteSel() {
    if (!vecSelValid()) return;
    Canvas& cv = app.cv;
    Layer& L = cv.active();
    std::vector<VStroke> before = L.vs;
    FRect area = vecSelBox();
    std::vector<int> idx = app.vecSel;
    std::sort(idx.rbegin(), idx.rend());
    for (int i : idx) L.vs.erase(L.vs.begin() + i);
    cv.vecRedraw(L, Rect{(int)std::floor(area.x0), (int)std::floor(area.y0), (int)std::ceil(area.x1), (int)std::ceil(area.y1)});
    cv.vecCommit(L, std::move(before), area, "Удалить линии");
    vecSelClear();
}
void vecRecolorSel() { vecEditSel("Цвет линий", [](VStroke& s, const VStroke&) { std::memcpy(s.col, app.color, sizeof s.col); }); }
void vecSelectAll() {
    Canvas& cv = app.cv;
    if (cv.layers.empty() || !cv.active().vec) return;
    app.vecSel.clear();
    for (int i = 0; i < (int)cv.active().vs.size(); ++i) app.vecSel.push_back(i);
    app.vecSelLayer = cv.active().id;
}
// Ползунок толщины: во время перетаскивания линии перерисовываются, шаг истории — при отпускании.
void vecWidthLive(float k, bool done) {
    Canvas& cv = app.cv;
    if (!vecSelValid()) { app.vecWidthEdit = false; return; }
    Layer& L = cv.active();
    if (!app.vecWidthEdit) { app.vecWidthEdit = true; app.vecOrig = L.vs; app.vecArea = vecSelBox(); }
    for (int i : app.vecSel) { L.vs[i] = app.vecOrig[i]; for (auto& q : L.vs[i].pts) q.r = std::max(.3f, q.r * k); }
    FRect b = vecSelBox(); app.vecArea.add(b.x0, b.y0, b.x1, b.y1);
    FRect& a = app.vecArea;
    cv.vecRedraw(L, Rect{(int)std::floor(a.x0), (int)std::floor(a.y0), (int)std::ceil(a.x1), (int)std::ceil(a.y1)});
    if (done) {
        cv.vecCommit(L, std::move(app.vecOrig), app.vecArea, "Толщина линий");
        app.vecOrig.clear(); app.vecWidthEdit = false; app.vecWidth = 1;
    }
}

void runAction(const std::string& id) {
    Canvas& cv = app.cv;
    for (auto& a : ACTS) if (id == a.id) { cv.nextLabel = a.shortLabel ? a.shortLabel : a.label; break; }   // подпись для списка истории
    struct ClearLabel { ~ClearLabel() { app.cv.nextLabel.clear(); } } clearLabel;
    float cx = app.winW * .5f, cy = app.winH * .5f;
    if (id == "brush") { if (app.brushes[app.cur].erase) selectBrush(app.prev); else app.tool = "draw"; }
    else if (id == "eraser") toggleEraser();
    else if (id == "pick") app.tool = "pick";
    else if (id == "fill") app.tool = "fill";
    else if (id == "vecEdit") { app.tool = "vecEdit"; if (!cv.layers.empty() && !cv.active().vec) showToast("Правка линий работает на векторном слое — создайте его: Слои → «+» правой кнопкой"); }
    else if (id == "hand") app.tool = "hand";
    else if (id == "gradient") app.tool = "gradient";
    else if (id == "liquify") app.tool = "liquify";
    else if (id == "select") { app.tool = "select"; if (app.selMode > 1) app.selMode = 0; }
    else if (id == "lasso") { app.tool = "select"; app.selMode = 2; }
    else if (id == "wand") { app.tool = "select"; app.selMode = 3; }
    else if ((id == "undo" || id == "redo" || id == "redo2") && (app.mode == M_GRAD || app.mode == M_LIQ || app.showBlur)) {
        cv.liqCancel(); cv.filterCancel(); app.showBlur = false;   // сначала закрываем незаконченное действие
        if (app.mode == M_GRAD || app.mode == M_LIQ) app.mode = M_NONE;
        if (id == "undo") cv.undo(); else cv.redo();
    }
    else if (id == "undo") { if (app.place.active) placeCancel(); else cv.undo(); }
    else if (id == "redo" || id == "redo2") { if (!app.place.active) cv.redo(); }
    else if (id == "selAll") cv.selAll();
    else if (id == "selNone") cv.selNone();
    else if (id == "selInvert") cv.selInvert();
    else if (id == "copy") copySelection(false);
    else if (id == "cut") copySelection(true);
    else if (id == "transform") transformBegin();
    else if (id == "navigator") navToggle();
    else if (id == "symmetry") { if (cv.symOn()) { cv.symX = cv.symY = false; cv.symRad = 0; } else cv.symX = true; showToast(cv.symOn() ? "Симметрия включена: ось можно перетащить за кружок" : "Симметрия выключена"); }
    else if (id == "grid") app.grid = !app.grid;
    else if (id == "persp") { app.persp = app.persp ? 0 : 2; if (app.persp) { perspReset(); showToast("Перспектива: перетаскивайте точки схода. Прямые — по линиям (зажмите Z)"); } }
    else if (id == "selGrow" || id == "selShrink" || id == "selFeather") {
        if (!cv.hasSel()) showToast("Сначала выделите область");
        else {
            if (id == "selGrow") cv.selGrow(app.selEdge);
            else if (id == "selShrink") cv.selGrow(-app.selEdge);
            else cv.selFeather(app.selEdge);
            showToast(std::string(id == "selGrow" ? "Расширено" : id == "selShrink" ? "Сужено" : "Растушёвано") + " на " + std::to_string((int)app.selEdge) + " px");
        }
    }
    else if (id == "selHatch") { app.selHatch = !app.selHatch; saveSettings(); }
    else if (id == "gray") { app.gray = !app.gray; showToast(app.gray ? "Оттенки серого — проверка тона" : "Цветной просмотр"); }
    else if (id == "blurLayer" || id == "sharpenLayer" || id == "noiseLayer") {
        std::string why;
        if (app.showBlur && cv.filtering()) cv.filterCancel();   // другой фильтр — с чистого снимка
        if (cv.canPaint(&why) && cv.filterBegin()) { app.showBlur = true; app.fltKind = id == "blurLayer" ? 0 : id == "sharpenLayer" ? 1 : 2; }
        else showToast(why);
    }
    else if (id == "library") openLibrary();
    else if (id == "minimap") { app.showMap = !app.showMap; saveSettings(); }
    else if (id == "reference") { bool c = app.panelCollapsed["ref"]; app.panelCollapsed["ref"] = !c; if (c && app.zen) runAction("zen"); saveSettings(); }
    else if (id == "canvasSize") app.showCanvasSize = true;
    else if (id == "imageSize") app.showImageSize = true;
    else if (id == "crop") { if (app.place.active) placeCommit(); if (cv.cropToSel()) fitView(); else showToast("Сначала выделите область"); }
    else if (id == "gradMap") { std::string why; if (cv.canPaint(&why)) { cv.adj = AdjP{}; cv.adjPreview = true; app.showGradMap = true; app.showAdjust = false; } else showToast(why); }
    else if (id == "adjust") { std::string why; if (cv.canPaint(&why)) { cv.adj = AdjP{}; cv.adjPreview = true; app.showAdjust = true; } else showToast(why); }
    else if (id == "flipH" || id == "flipV") { std::string why; if (cv.canPaint(&why, true)) cv.flipLayer(id == "flipH"); else showToast(why); }
    else if (id == "lDup") cv.duplicateLayer();
    else if (id == "lFolder") cv.addFolder();
    else if (id == "lLockA") { Layer& L = cv.active(); if (!L.folder) { L.lockA = !L.lockA; cv.touched(); showToast(L.lockA ? "Прозрачность закреплена: краска только поверх нарисованного" : "Прозрачность свободна"); } }
    else if (id == "lClip") { Layer& L = cv.active(); if (!L.folder) { L.clip = !L.clip; cv.touched(); showToast(L.clip ? "Обтравочная маска: слой виден только поверх нижнего" : "Обтравочная маска снята"); } }
    else if ((id == "smaller" || id == "bigger") && app.tool == "liquify") {
        app.liqSize = std::clamp(app.liqSize * (id == "bigger" ? 1.12f : 1 / 1.12f), 5.f, 2000.f);
        showHud(app.hx, app.hy - 40, std::to_string((int)app.liqSize) + " px");
        saveSettings();
    }
    else if (id == "smaller") bump(true, 1 / 1.12f);
    else if (id == "bigger") bump(true, 1.12f);
    else if (id == "opLess") bump(false, -.05f);
    else if (id == "opMore") bump(false, .05f);
    else if (id == "swap") { for (int i = 0; i < 3; ++i) std::swap(app.color[i], app.color2[i]); }
    else if (id == "zoomIn") zoomAt(cx, cy, app.v.z * 1.25f);
    else if (id == "zoomOut") zoomAt(cx, cy, app.v.z / 1.25f);
    else if (id == "fit") fitView();
    else if (id == "zoom100") zoomAt(cx, cy, 1.f);
    else if (id == "rotL") rotBy(-15);
    else if (id == "rotR") rotBy(15);
    else if (id == "rot0") rotBy(0, true);
    else if (id == "flip") flipView();
    else if (id == "flipY") flipViewV();
    else if (id == "lNew") cv.addLayer();
    else if (id == "lVec") { if (app.place.active) placeCommit(); cv.addVectorLayer(); }
    else if (id == "lRaster") { if (cv.active().vec) { cv.rasterizeLayer(); vecSelClear(); } else showToast("Выбран не векторный слой"); }
    else if (id == "lClear" && curTool() == "vecEdit" && vecSelValid()) vecDeleteSel();
    else if (id == "selAll" && curTool() == "vecEdit" && !cv.layers.empty() && cv.active().vec) vecSelectAll();   // в правке линий Ctrl+A выбирает все линии
    else if (id == "selNone" && curTool() == "vecEdit" && !app.vecSel.empty()) vecSelClear();
    else if (id == "lClear") { std::string why; if (cv.canPaint(&why, true)) cv.clearLayer(); else showToast(why); }
    else if (id == "lMerge") { if (!cv.active().folder && cv.ai > 0 && cv.layers[cv.ai - 1]->vec) showToast("Нижний слой векторный — сначала растеризуйте его (правая кнопка по слою)"); else cv.mergeDown(); }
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
    else if (id == "paste") { if (refHit(app.hx, app.hy)) refFromClipboard(); else placeFromClipboard(); }
    else if (id == "keys") { app.showSettings = true; app.settingsTab = 2; }
    else if (id == "settings") app.showSettings = !app.showSettings;
    else if (id.size() == 2 && id[0] == 'p') selectBrush(id[1] - '1');
}

static int captureBrush() { return app.capture.rfind("brush#", 0) == 0 ? std::atoi(app.capture.c_str() + 6) : -1; }

std::vector<std::string> bindConflicts(const std::string& id) {
    std::vector<std::string> r;
    std::string k = app.binds[id];
    if (k.empty()) return r;
    for (auto& a : ACTS) if (id != a.id && app.binds[a.id] == k) r.push_back(a.label);
    for (auto& b : app.brushes) if (b.key == k) r.push_back("кисть «" + b.name + "»");
    return r;
}

void assignBind(const std::string& target, const std::string& combo) {
    std::string keep = app.capture;
    app.capture = target;
    if (combo.empty()) {   // убрать сочетание
        int bi = captureBrush();
        if (bi >= 0) { if (bi < (int)app.brushes.size()) app.brushes[bi].key.clear(); }
        else { app.binds[target] = ""; g_explicitBinds.push_back(target); }
        app.capture.clear();
        saveSettings();
    } else commitBind(combo);
    app.capture = keep == target ? "" : keep;
}

static void commitBind(const std::string& k) {
    int bi = captureBrush();
    std::string who = bi >= 0 && bi < (int)app.brushes.size() ? "кисть «" + app.brushes[bi].name + "»" : "«" + itemLabel(app.capture) + "»";
    for (auto& a : ACTS)
        if (a.id != app.capture && app.binds[a.id] == k) {
            app.binds[a.id] = "";
            g_explicitBinds.push_back(a.id);
            showToast(k + " теперь — " + who + ". У «" + a.label + "» клавиши больше нет");
        }
    for (int i = 0; i < (int)app.brushes.size(); ++i)
        if (i != bi && app.brushes[i].key == k) { app.brushes[i].key.clear(); showToast(k + " теперь — " + who + ". У кисти «" + app.brushes[i].name + "» клавиши больше нет"); }
    if (bi >= 0) {
        if (bi < (int)app.brushes.size()) app.brushes[bi].key = k;
        app.capture.clear(); app.capturePend.clear();
        saveSettings();
        return;
    }
    app.binds[app.capture] = k;
    g_explicitBinds.push_back(app.capture);
    app.capture.clear(); app.capturePend.clear();
    saveSettings();
}

// ── Клавиши: нажатие, двойное нажатие («E ×2») и удержание («E удерж.») ──
// Кнопки на планшете обычно присылают клавиши, так что одна кнопка может делать три разных дела.
static const char* kDblSfx = " ×2";
static const char* kHoldSfx = " удерж.";
static const double kHoldSec = .4, kDblSec = .3;
struct KeySeq { std::string k; SDL_Scancode sc = SDL_SCANCODE_UNKNOWN; double t0 = 0, tRel = 0; bool down = false, waiting = false, holdFired = false; };
static KeySeq g_ks, g_cap;
static bool keyBound(const std::string& c) {
    if (findAction(c)) return true;
    for (auto& b : app.brushes) if (b.key == c) return true;
    return false;
}
static void fireKey(const std::string& k, bool repeat) {
    const Action* a = findAction(k);
    if (!a) {   // своя клавиша кисти
        if (repeat || app.cv.drawing) return;
        for (int i = 0; i < (int)app.brushes.size(); ++i)
            if (app.brushes[i].key == k) {
                if (app.place.active) placeCommit();
                selectBrush(i); showHud(app.hx, app.hy - 30, app.brushes[i].name); return;
            }
        return;
    }
    if (a->hold) return;
    if (repeat && !a->rep) return;
    if (app.cv.drawing && a->id != std::string("smaller") && a->id != std::string("bigger")) return;
    if (app.place.active && a->id != std::string("undo") && a->id != std::string("fit") && a->id != std::string("zoomIn") &&
        a->id != std::string("zoomOut") && a->id != std::string("transform") && std::strncmp(a->id, "rot", 3) != 0) placeCommit();
    runAction(a->id);
}
static void keyTick() {
    if (g_ks.down && !g_ks.holdFired && now() - g_ks.t0 >= kHoldSec && keyBound(g_ks.k + kHoldSfx)) {
        g_ks.holdFired = true;
        const Action* ha = findAction(g_ks.k + kHoldSfx);
        if (ha && ha->hold) { app.keyHoldScancode = g_ks.k + kHoldSfx; syncHold(); }   // «пока зажата» на удержании: действует до отпускания
        else fireKey(g_ks.k + kHoldSfx, false);
    }
    if (g_ks.waiting && now() - g_ks.tRel >= kDblSec) { std::string k = g_ks.k; g_ks = KeySeq{}; fireKey(k, false); }
    if (g_cap.waiting && now() - g_cap.tRel >= kDblSec) { std::string k = g_cap.k; g_cap = KeySeq{}; if (!app.capture.empty()) commitBind(k); }
    if (g_cap.down && now() - g_cap.t0 >= kHoldSec) app.capturePend = g_cap.k + kHoldSfx;   // показываем, что засчитается удержание
    if (g_ks.down || g_ks.waiting || g_cap.down || g_cap.waiting) app.uiAnimating = true;
}

static void onKey(const SDL_KeyboardEvent& e) {
    if (!app.capture.empty()) {
        const Action* a = nullptr;
        for (auto& x : ACTS) if (app.capture == x.id) a = &x;
        if (!e.down && g_cap.down && e.scancode == g_cap.sc) {   // отпустили: долго держали — удержание, иначе ждём второе нажатие
            g_cap.down = false;
            if (now() - g_cap.t0 >= kHoldSec) { std::string k = g_cap.k; g_cap = KeySeq{}; commitBind(k + kHoldSfx); }
            else { g_cap.waiting = true; g_cap.tRel = now(); }
            return;
        }
        if (!e.down) { if (!app.capturePend.empty() && g_cap.k.empty()) commitBind(app.capturePend); return; }
        if (e.repeat) return;
        if (app.capture == "#editor" || app.capture == "#row") {   // редактор и строка списка: записываем только клавишу, тип нажатия — свой
            if (!e.down) { if (!app.capturePend.empty()) { app.editKey = app.capturePend; app.capture.clear(); app.capturePend.clear(); } return; }
            if (e.repeat) return;
            if (e.scancode == SDL_SCANCODE_ESCAPE) { app.capture.clear(); app.capturePend.clear(); return; }
            std::string k = combo(e.scancode, e.mod);
            if (keyName(e.scancode).empty()) { if (k.size() >= app.capturePend.size()) app.capturePend = k; return; }   // одни модификаторы — для «зажать и вести»
            app.editKey = k; app.capture.clear(); app.capturePend.clear();
            return;
        }
        if (e.scancode == SDL_SCANCODE_ESCAPE) { app.capture.clear(); app.capturePend.clear(); g_cap = KeySeq{}; return; }
        if (e.scancode == SDL_SCANCODE_BACKSPACE) {
            int bi = captureBrush();
            if (bi >= 0) { if (bi < (int)app.brushes.size()) app.brushes[bi].key.clear(); }
            else app.binds[app.capture] = "";
            app.capture.clear(); saveSettings(); return;
        }
        std::string k = combo(e.scancode, e.mod);
        if (keyName(e.scancode).empty()) { if (a && a->hold && k.size() >= app.capturePend.size()) app.capturePend = k; return; }
        if (a && a->hold) { commitBind(k); return; }   // «пока зажата» — только обычное нажатие
        if (g_cap.waiting && g_cap.k == k) { g_cap = KeySeq{}; commitBind(k + kDblSfx); return; }
        if (g_cap.waiting) { std::string pk = g_cap.k; g_cap = KeySeq{}; commitBind(pk); return; }
        g_cap = KeySeq{k, e.scancode, now(), 0, true, false, false};
        app.capturePend = k;
        return;
    }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && app.mode == M_SEL) { app.mode = M_NONE; app.selPts.clear(); return; }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && app.mode == M_GRAD) { app.cv.filterCancel(); app.mode = M_NONE; return; }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && app.mode == M_LIQ) { app.cv.liqCancel(); app.mode = M_NONE; return; }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && app.mode == M_VEC) {   // передумали двигать линии
        if (app.vecDrag == 1 && vecSelValid()) { Layer& L = app.cv.active(); FRect ar = app.vecArea; L.vs = app.vecOrig; app.cv.vecRedraw(L, Rect{(int)std::floor(ar.x0), (int)std::floor(ar.y0), (int)std::ceil(ar.x1), (int)std::ceil(ar.y1)}); }
        app.vecOrig.clear(); app.vecDrag = 0; app.mode = M_NONE; return;
    }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && curTool() == "vecEdit" && !app.vecSel.empty()) { vecSelClear(); return; }
    if (e.down && e.scancode == SDL_SCANCODE_ESCAPE && app.mode == M_FILL) { app.fillPts.clear(); app.fillLasso = false; app.mode = M_NONE; return; }   // передумали обводить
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
    if (!e.down && g_ks.down && e.scancode == g_ks.sc) {
        g_ks.down = false;
        if (g_ks.holdFired && app.keyHoldScancode == g_ks.k + kHoldSfx) app.keyHoldScancode.clear();   // отпустили — удержание кончилось
        if (g_ks.holdFired) g_ks = KeySeq{};
        else if (keyBound(g_ks.k + kDblSfx)) { g_ks.waiting = true; g_ks.tRel = now(); }
        else { std::string k = g_ks.k; g_ks = KeySeq{}; fireKey(k, false); }
    }
    if (!e.down) {
        if (!app.keyHoldScancode.empty() && combo(e.scancode, SDL_KMOD_NONE) == app.keyHoldScancode) app.keyHoldScancode.clear();
        syncHold();
        return;
    }
    if (ImGui::GetIO().WantTextInput || !app.confirmAction.empty()) return;
    if (keyName(e.scancode).empty()) { syncHold(); return; }
    std::string k = combo(e.scancode, e.mod);
    const Action* pa = findAction(k);
    bool seq = !(pa && pa->hold) && (keyBound(k + kDblSfx) || keyBound(k + kHoldSfx));
    if (seq) {   // у клавиши есть двойное нажатие или удержание — распознаём, что именно сделали
        if (e.repeat) return;
        if (g_ks.waiting && g_ks.k == k) { g_ks = KeySeq{}; fireKey(k + kDblSfx, false); return; }
        if (g_ks.waiting) { std::string pk = g_ks.k; g_ks = KeySeq{}; fireKey(pk, false); }
        g_ks = KeySeq{k, e.scancode, now(), 0, true, false, false};
        return;
    }
    if (const Action* a = findAction(k); a && a->hold) { if (!e.repeat) { app.keyHoldScancode = k; syncHold(); } return; }
    fireKey(k, e.repeat);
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

// ── Кнопки мыши и пера: нажатие, двойное нажатие и удержание ──
// Если на кнопке только «удержание» — срабатывает сразу, как раньше. Если назначено нажатие или двойное —
// ждём: отпустили быстро — нажатие (или ждём второе), держат дольше 0,3 с или ведут пером — удержание.
struct BtnPress { int trig = -1; double t0 = 0; float x = 0, y = 0; bool touching = false, second = false, holdFired = false; };
static BtnPress g_bp;
static int g_pendTrig = -1;
static double g_pendT = 0;
static float g_pendX = 0, g_pendY = 0;
static int trigOf(Btn b) { return b == BP1 ? 0 : b == BP2 ? 1 : b == BR ? 2 : b == BM ? 3 : -1; }
static const std::string& holdOf(int i) { return i == 0 ? app.penBtn1 : i == 1 ? app.penBtn2 : i == 2 ? app.mouseRight : app.mouseMiddle; }
static bool isSet(const std::string& a) { return !a.empty() && a != "none"; }
void openWheel(float x, float y, bool sticky);
static void startHold(const std::string& what, float x, float y, bool touching) {
    if (what == "radial") { openRadial(x, y); app.radial.sticky = false; }
    else if (what == "wheel") openWheel(x, y, true);
    else if (!touching) return;   // пипетка и рука — только при касании
    else if (what == "pick") { app.mode = M_PICK; pickAt(x, y); }
    else if (what == "hand") { app.mode = M_PAN; app.panX = x; app.panY = y; }
}
static void runBtnAction(const std::string& a, float x, float y) {
    if (!isSet(a)) return;
    if (a == "radial") { openRadial(x, y); app.radial.sticky = true; return; }
    if (a == "wheel") { openWheel(x, y, true); return; }
    if (a == "pickHere") { pickAt(x, y); showHud(x, y - 40, "Пипетка"); return; }
    runAction(a);
}
// true — нажатие взято на распознавание (обычную обработку пропустить)
static bool btnPress(Btn b, float x, float y, bool touching) {
    int i = trigOf(b);
    if (i < 0) return false;
    if (g_bp.trig == i && !touching) return true;
    if (g_bp.trig == i && touching) {   // кнопку зажали в воздухе, а потом коснулись — это удержание
        g_bp.touching = true;
        if (!g_bp.holdFired) { g_bp.holdFired = true; startHold(holdOf(i), x, y, true); }
        return true;
    }
    if (!isSet(app.btnClick[i]) && !isSet(app.btnDbl[i])) return false;
    bool second = g_pendTrig == i && now() - g_pendT < .3;
    if (second) g_pendTrig = -1;
    g_bp = BtnPress{i, now(), x, y, touching, second, false};
    return true;
}
static bool btnRelease() {
    if (g_bp.trig < 0) return false;
    BtnPress p = g_bp;
    g_bp.trig = -1;
    if (p.holdFired) return false;   // удержание отпускается как обычно
    if (p.second) { runBtnAction(app.btnDbl[p.trig], p.x, p.y); return true; }
    if (!isSet(app.btnDbl[p.trig])) { runBtnAction(app.btnClick[p.trig], p.x, p.y); return true; }
    g_pendTrig = p.trig; g_pendT = now(); g_pendX = p.x; g_pendY = p.y;
    return true;
}
static void btnTick() {
    if (g_bp.trig >= 0 && !g_bp.holdFired && !g_bp.second) {
        bool moved = g_bp.touching && std::hypot(app.hx - g_bp.x, app.hy - g_bp.y) > 6;
        if (now() - g_bp.t0 >= .3 || moved) { g_bp.holdFired = true; startHold(holdOf(g_bp.trig), g_bp.touching ? app.hx : g_bp.x, g_bp.touching ? app.hy : g_bp.y, g_bp.touching); }
    }
    if (g_pendTrig >= 0 && now() - g_pendT >= .3) { int i = g_pendTrig; g_pendTrig = -1; if (isSet(app.btnClick[i])) runBtnAction(app.btnClick[i], g_pendX, g_pendY); }
    if (g_bp.trig >= 0 || g_pendTrig >= 0) app.uiAnimating = true;
}

void openWheel(float x, float y, bool sticky) {
    app.wheel.open = true; app.wheel.sticky = sticky; app.wheel.drag = 0;
    float m = 180 * SDL_GetWindowDisplayScale(app.win);   // круг целиком в окне
    app.wheel.cx = std::clamp(x, m, std::max(m, app.winW - m));
    app.wheel.cy = std::clamp(y, m, std::max(m, app.winH - m));
}

void perspReset() {
    float w = (float)app.cv.w, h = (float)app.cv.h;
    if (app.persp == 1) { app.vp[0][0] = w * .5f; app.vp[0][1] = h * .42f; }
    else { app.vp[0][0] = w * .04f; app.vp[0][1] = h * .42f; app.vp[1][0] = w * .96f; app.vp[1][1] = h * .42f; }
}

// Направляющие перспективы из точки: к точкам схода, вертикаль и (для одной точки) горизонталь.
static void perspGuides(float x, float y, std::vector<std::pair<float, float>>& dirs) {
    dirs.clear();
    for (int i = 0; i < app.persp; ++i) {
        float dx = app.vp[i][0] - x, dy = app.vp[i][1] - y, l = std::hypot(dx, dy);
        if (l > 1e-3f) dirs.push_back({dx / l, dy / l});
    }
    dirs.push_back({0, 1});
    if (app.persp == 1) dirs.push_back({1, 0});
}

// Точку мазка — на выбранную направляющую (решаем по первым пикселям движения).
static void snapPoint(float& px, float& py) {
    if (app.snapDir == -2) return;
    float dx = px - app.snapX, dy = py - app.snapY;
    if (app.snapDir < 0) {
        if (std::hypot(dx, dy) * app.v.z < 8) { px = app.snapX; py = app.snapY; return; }
        std::vector<std::pair<float, float>> dirs;
        perspGuides(app.snapX, app.snapY, dirs);
        float best = -1;
        for (size_t i = 0; i < dirs.size(); ++i) {
            float c = std::fabs(dx * dirs[i].first + dy * dirs[i].second) / std::hypot(dx, dy);
            if (c > best) { best = c; app.snapDir = (int)i; app.snapDx = dirs[i].first; app.snapDy = dirs[i].second; }
        }
    }
    float t = dx * app.snapDx + dy * app.snapDy;
    px = app.snapX + app.snapDx * t; py = app.snapY + app.snapDy * t;
}

// ---------------------------------------------------------------- ровные фигуры (QuickShape)
// Мазок, задержанный в конце, превращается в ровную фигуру: прямую, ломаную, окружность/эллипс или многоугольник.
static float segDist(Pt p, Pt a, Pt b) {
    float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    float t = l2 > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0.f, 1.f) : 0;
    return std::hypot(p.x - a.x - dx * t, p.y - a.y - dy * t);
}
static void simplify(const std::vector<Pt>& v, int i0, int i1, float eps, std::vector<int>& keep) {   // Дуглас — Пейкер
    float dm = 0; int im = -1;
    for (int i = i0 + 1; i < i1; ++i) { float d = segDist(v[i], v[i0], v[i1]); if (d > dm) { dm = d; im = i; } }
    if (im >= 0 && dm > eps) { simplify(v, i0, im, eps, keep); keep.push_back(im); simplify(v, im, i1, eps, keep); }
}
static const char* g_shapeName = "Фигура";
static bool fitShape(std::vector<Pt>& out, bool& isLine) {
    g_shapeName = "Фигура";
    const auto& P = app.strokePts;
    if (P.size() < 4) return false;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, L = 0, pr = 0;
    for (size_t i = 0; i < P.size(); ++i) {
        x0 = std::min(x0, P[i].x); y0 = std::min(y0, P[i].y); x1 = std::max(x1, P[i].x); y1 = std::max(y1, P[i].y);
        if (i) L += std::hypot(P[i].x - P[i - 1].x, P[i].y - P[i - 1].y);
        pr += P[i].p;
    }
    pr /= P.size();
    float D = std::hypot(x1 - x0, y1 - y0);
    if (D * app.v.z < 20) return false;
    Pt a = P.front(), b = P.back();
    a.p = b.p = pr;
    float chord = std::hypot(b.x - a.x, b.y - a.y), dmax = 0;
    for (auto& q : P) dmax = std::max(dmax, segDist(q, a, b));
    isLine = false;
    if (chord > .5f * L && dmax < std::max(4 / app.v.z, .06f * chord)) { out = {a, b}; isLine = true; return true; }   // прямая
    bool closed = std::hypot(b.x - a.x, b.y - a.y) < .2f * L;
    if (closed) {
        float cx = 0, cy = 0;
        for (auto& q : P) { cx += q.x; cy += q.y; }
        cx /= P.size(); cy /= P.size();
        float sxx = 0, syy = 0, sxy = 0;
        for (auto& q : P) { float dx = q.x - cx, dy = q.y - cy; sxx += dx * dx; syy += dy * dy; sxy += dx * dy; }
        sxx /= P.size(); syy /= P.size(); sxy /= P.size();
        float tr = sxx + syy, det = sxx * syy - sxy * sxy, disc = std::sqrt(std::max(0.f, tr * tr / 4 - det));
        float l1 = tr / 2 + disc, l2 = std::max(1e-3f, tr / 2 - disc);
        float ang = .5f * std::atan2(2 * sxy, sxx - syy);
        float ra = std::sqrt(2 * l1), rb = std::sqrt(2 * l2);
        g_shapeName = "Овал";
        if (ra / rb < 1.2f) { ra = rb = (ra + rb) / 2; g_shapeName = "Круг"; }   // почти круг — ровный круг
        float ca = std::cos(ang), sa = std::sin(ang), err = 0;
        for (auto& q : P) {
            float dx = q.x - cx, dy = q.y - cy, u = (dx * ca + dy * sa) / ra, v = (-dx * sa + dy * ca) / rb;
            err += std::fabs(std::sqrt(u * u + v * v) - 1);
        }
        err /= P.size();
        // Многоугольник или овал? Ищем углы по кривизне: равномерно ведём точки по контуру и смотрим поворот
        // направления на коротком окне. У круга поворот распределён ровно, у многоугольника — собран в углах.
        const int N = 72, K = 3;
        std::vector<Pt> rs;
        {
            std::vector<Pt> cl = P;
            cl.push_back(P.front());
            float per = 0;
            for (size_t i = 1; i < cl.size(); ++i) per += std::hypot(cl[i].x - cl[i - 1].x, cl[i].y - cl[i - 1].y);
            float step = per / N, acc = 0;
            rs.push_back(cl[0]);
            for (size_t i = 1; i < cl.size() && (int)rs.size() < N; ++i) {
                float sl = std::hypot(cl[i].x - cl[i - 1].x, cl[i].y - cl[i - 1].y);
                while (acc + sl >= step && (int)rs.size() < N) {
                    float t = (step - acc) / std::max(1e-4f, sl);
                    Pt q{cl[i - 1].x + (cl[i].x - cl[i - 1].x) * t, cl[i - 1].y + (cl[i].y - cl[i - 1].y) * t, pr};
                    rs.push_back(q);
                    sl -= step - acc; acc = 0;
                    cl[i - 1] = q;
                }
                acc += sl;
            }
        }
        int M = (int)rs.size();
        std::vector<float> turn(M);
        float base = 6.2831853f * 2 * K / M;   // средний поворот на окне у идеального круга
        for (int i = 0; i < M; ++i) {
            const Pt &p0 = rs[(i - K + M) % M], &p1 = rs[i], &p2 = rs[(i + K) % M];
            float a1 = std::atan2(p1.y - p0.y, p1.x - p0.x), a2 = std::atan2(p2.y - p1.y, p2.x - p1.x);
            float d = std::fabs(std::remainder(a2 - a1, 6.2831853f));
            turn[i] = d - base;
        }
        std::vector<int> corners;
        for (int i = 0; i < M; ++i) {
            if (turn[i] < .55f) continue;   // ~32° сверх «кругового» поворота
            bool mx = true;
            for (int j = -K - 1; j <= K + 1 && mx; ++j) if (j && (turn[(i + j + M) % M] > turn[i] || (turn[(i + j + M) % M] == turn[i] && j < 0))) mx = false;
            if (mx) corners.push_back(i);
        }
        int nv = (int)corners.size();
        if (nv >= 3 && nv <= 5) {
            float perr = 0;
            for (int i = 0; i < M; ++i) {
                float best = 1e9f;
                for (int k = 0; k < nv; ++k) best = std::min(best, segDist(rs[i], rs[corners[k]], rs[corners[(k + 1) % nv]]));
                perr += best;
            }
            perr /= M * D;
            if (perr < .045f) {
                static const char* pn[] = {"", "", "", "Треугольник", "Четырёхугольник", "Пятиугольник"};
                g_shapeName = pn[nv];
                out.clear();
                for (int k = 0; k < nv; ++k) out.push_back(rs[corners[k]]);
                out.push_back(out.front());
                return true;
            }
        }
        if (err > .3f) return false;   // слишком непохоже ни на что — оставляем как нарисовано
        out.clear();
        for (int i = 0; i <= 96; ++i) {
            float t = i * 6.2831853f / 96, u = std::cos(t) * ra, v = std::sin(t) * rb;
            out.push_back({cx + u * ca - v * sa, cy + u * sa + v * ca, pr});
        }
        return true;
    }
    std::vector<int> keep = {0};   // открытая ломаная
    simplify(P, 0, (int)P.size() - 1, .05f * D, keep);
    keep.push_back((int)P.size() - 1);
    std::sort(keep.begin(), keep.end());
    if (keep.size() > 6) return false;
    g_shapeName = "Ломаная";
    out.clear();
    for (int k : keep) { Pt q = P[k]; q.p = pr; out.push_back(q); }
    return true;
}

static bool g_shapeSnapped = false;

// Каждый кадр: перо задержано — пипетка (в начале) или ровная фигура (в конце линии).
static void holdTick() {
    if (app.mode != M_DRAW || app.lineOn || app.shapeDone) return;
    if (now() - app.lastMoveT < app.holdDelay) return;
    int bk = app.brushes[app.cur].kind;
    if (bk == K_SELPEN || bk == K_SELERASE) { app.shapeDone = true; return; }   // выделение кистью — без жестов удержания, паузы не портят мазок
    if (app.strokeLenScr < 4) {
        if (!app.holdPick || app.brushes[app.cur].single) { app.shapeDone = true; return; }
        app.cv.cancelStroke();
        app.mode = M_PICK;
        pickAt(app.hx, app.hy);
        showHud(app.hx, app.hy - 40, "Пипетка");
        return;
    }
    app.shapeDone = true;
    if (!app.quickShape || app.brushes[app.cur].single) return;
    std::vector<Pt> out;
    bool line = false;
    if (!fitShape(out, line)) return;
    app.cv.strokePath(out);
    g_shapeSnapped = true;
    app.shapeLine = line;
    if (line) app.lineA = out[0];
    showHud(app.hx, app.hy - 40, line ? "Прямая" : g_shapeName);
}

static void gradUpdate() {
    Canvas::GradP g;
    g.x0 = app.gradA[0]; g.y0 = app.gradA[1]; g.x1 = app.gradB[0]; g.y1 = app.gradB[1];
    g.mode = app.gradMode; g.op = app.gradOp;
    for (int i = 0; i < 3; ++i) { g.c1[i] = app.color[i] * 255; g.c2[i] = app.gradToClear ? 0 : app.color2[i] * 255; }
    g.c1[3] = 255; g.c2[3] = app.gradToClear ? 0 : 255;
    app.cv.gradPreview(g);
}

static void vecDown(float x, float y) {
    Canvas& cv = app.cv;
    std::string why;
    if (!cv.canPaint(&why, true)) { showToast(why); return; }
    if (!cv.active().vec) { showToast("Правка линий работает на векторном слое — выберите его или создайте: Слои → «+» правой кнопкой"); return; }
    float px, py; screenToDoc(x, y, px, py);
    if (app.vecSelLayer != cv.active().id) vecSelClear();
    bool shift = SDL_GetModState() & SDL_KMOD_SHIFT;
    int hit = cv.vecHit(px, py, 6 * S / app.v.z);
    app.vecX0 = app.vecX1 = px; app.vecY0 = app.vecY1 = py;
    app.vecSelLayer = cv.active().id;
    if (hit >= 0) {
        bool in = std::find(app.vecSel.begin(), app.vecSel.end(), hit) != app.vecSel.end();
        if (shift) { if (in) app.vecSel.erase(std::find(app.vecSel.begin(), app.vecSel.end(), hit)); else app.vecSel.push_back(hit); }
        else if (!in) app.vecSel = {hit};
        if (app.vecSel.empty()) { app.vecDrag = 0; return; }
        app.vecDrag = 1;
        app.vecOrig = cv.active().vs;
        app.vecArea = vecSelBox();
    } else {
        if (!shift) app.vecSel.clear();
        app.vecDrag = 2;
    }
    app.mode = M_VEC;
}
static void vecMove(float x, float y) {
    Canvas& cv = app.cv;
    float px, py; screenToDoc(x, y, px, py);
    app.vecX1 = px; app.vecY1 = py;
    if (app.vecDrag != 1 || !vecSelValid()) return;
    Layer& L = cv.active();
    float dx = px - app.vecX0, dy = py - app.vecY0;
    for (int i : app.vecSel) { L.vs[i] = app.vecOrig[i]; for (auto& q : L.vs[i].pts) { q.x += dx; q.y += dy; } }
    FRect b = vecSelBox(); app.vecArea.add(b.x0, b.y0, b.x1, b.y1);
    FRect& a = app.vecArea;   // старое и новое место — вместе
    cv.vecRedraw(L, Rect{(int)std::floor(a.x0), (int)std::floor(a.y0), (int)std::ceil(a.x1), (int)std::ceil(a.y1)});
    a = b;
    for (int i : app.vecSel) { FRect o = cv.vecBox(app.vecOrig[i]); a.add(o.x0, o.y0, o.x1, o.y1); }
}
static void vecUp() {
    Canvas& cv = app.cv;
    if (app.vecDrag == 1 && vecSelValid()) {
        if (std::hypot(app.vecX1 - app.vecX0, app.vecY1 - app.vecY0) > 1e-3f) cv.vecCommit(cv.active(), std::move(app.vecOrig), app.vecArea, "Сдвиг линий");
    } else if (app.vecDrag == 2 && !cv.layers.empty() && cv.active().vec) {   // рамка: выбрать линии, задетые ею
        float x0 = std::min(app.vecX0, app.vecX1), x1 = std::max(app.vecX0, app.vecX1), y0 = std::min(app.vecY0, app.vecY1), y1 = std::max(app.vecY0, app.vecY1);
        if ((x1 - x0) * app.v.z > 3 || (y1 - y0) * app.v.z > 3) {
            auto& vs = cv.active().vs;
            for (int i = 0; i < (int)vs.size(); ++i) {
                bool in = false;
                for (auto& q : vs[i].pts) if (q.x >= x0 && q.x <= x1 && q.y >= y0 && q.y <= y1) { in = true; break; }
                if (in && std::find(app.vecSel.begin(), app.vecSel.end(), i) == app.vecSel.end()) app.vecSel.push_back(i);
            }
        }
    }
    app.vecOrig.clear();
    app.vecDrag = 0;
}

static void pointerDown(float x, float y, Btn b, float p, bool eraser) {
    if (app.wheel.open) {   // цветовой круг перехватывает нажатия
        if (b == BL && wheelPointer(0, x, y)) { app.mode = M_WHEEL; return; }
        app.wheel.open = false;
        if (b == BL) return;
    }
    if (app.radial.open && app.radial.sticky) { closeRadial(true); syncHold(); return; }   // меню, открытое щелчком: выбор пункта
    if (app.mode != M_NONE) return;
    if (app.place.active && b == BL) {   // размещение вставленной картинки
        Place& p = app.place;
        int hit = placeHit(x, y);
        if (hit == 0) { placeCommit(); return; }
        p.drag = hit; p.mx0 = x; p.my0 = y; p.cx0 = p.cx; p.cy0 = p.cy; p.sc0 = p.sc; p.rot0 = p.rot; p.wp0 = p.wp;
        float csx, csy; docToScreen(p.cx, p.cy, csx, csy);
        p.d0 = std::max(1.f, std::hypot(x - csx, y - csy));
        p.a0 = std::atan2(y - csy, x - csx);
        app.mode = M_PLACE;
        return;
    }
    if (b == BL && app.persp) { int v = vpHit(x, y); if (v >= 0) { app.vpDrag = v; app.mode = M_VP; return; } }
    if (b == BL && app.cv.symOn() && symHit(x, y)) { app.mode = M_SYM; return; }
    syncHold();
    std::string t = curTool();
    app.hx = x; app.hy = y;
    if (b == BL && isAdj(t)) { app.mode = M_ADJ; adjStart(t, x, y); return; }
    if (t == "hand") { app.mode = M_PAN; app.panX = x; app.panY = y; return; }
    if (b != BL) {   // назначаемые кнопки мыши и пера: нажатие, двойное, удержание
        if (btnPress(b, x, y, true)) return;
        startHold(holdOf(trigOf(b)), x, y, true);
        return;
    }
    if (t == "pick") { app.mode = M_PICK; pickAt(x, y); return; }
    if (t == "select") {
        float px, py; screenToDoc(x, y, px, py);
        SDL_Keymod km = SDL_GetModState();
        app.selOpNow = (km & SDL_KMOD_SHIFT) ? 1 : (km & SDL_KMOD_ALT) ? 2 : app.selOp;
        if (app.selMode == 3) {
            if (!app.cv.selWand(px, py, app.wandTol, app.wandAll, app.selOpNow) && app.selOpNow == 0) app.cv.selNone();
            return;
        }
        app.selPts = {px, py, px, py};
        app.mode = M_SEL;
        return;
    }
    if (t == "gradient") {
        float px, py; screenToDoc(x, y, px, py);
        std::string why;
        if (!app.cv.canPaint(&why)) { showToast(why); return; }
        if (!app.cv.filterBegin()) return;
        app.gradA[0] = app.gradB[0] = px; app.gradA[1] = app.gradB[1] = py;
        app.mode = M_GRAD;
        return;
    }
    if (t == "liquify") {   // пластика: один мазок — один шаг отмены
        float px, py; screenToDoc(x, y, px, py);
        std::string why;
        if (!app.cv.canPaint(&why)) { showToast(why); return; }
        if (!app.cv.liqBegin()) return;
        app.liqX = px; app.liqY = py;
        app.mode = M_LIQ;
        return;
    }
    if (t == "vecEdit") { vecDown(x, y); return; }
    if (t == "fill") {   // щелчок — заливка области; повели — обводка (заливка лассо), решаем по движению
        float px, py; screenToDoc(x, y, px, py);
        std::string why;
        if (!app.cv.canPaint(&why)) { showToast(why); return; }
        app.fillPts = {px, py};
        app.fillSX = x; app.fillSY = y; app.fillLasso = false;
        app.mode = M_FILL;
        return;
    }
    Brush br = app.brushes[app.cur];
    if (eraser) {
        bool found = false;
        for (auto& e : app.brushes) if (e.erase) { br = e; found = true; break; }
        if (!found) br.erase = true;
    }
    float px, py; screenToDoc(x, y, px, py);
    std::string why;
    bool selBrush = br.kind == K_SELPEN || br.kind == K_SELERASE;
    if (!selBrush && !app.cv.canPaint(&why, true)) { showToast(why); return; }
    app.lineOn = t == "line";
    app.strokePts.assign(1, Pt{px, py, p});
    app.lastMoveT = now(); app.lastMx = x; app.lastMy = y; app.strokeLenScr = 0;
    app.shapeDone = false; app.shapeLine = false;
    app.snapDir = (app.persp && (app.perspSnap || app.lineOn)) ? -1 : -2;
    app.snapX = px; app.snapY = py;
    app.lineA = {px, py, p};
    app.cv.selFillInside = app.selFill;
    app.cv.beginStroke(br, {px, py, p}, app.color, tipTexture(br.tip));
    if (app.cv.drawing) app.mode = M_DRAW;
}

static void pointerMove(float x, float y, float p) {
    app.hx = app.mode == M_ADJ || (app.adj.on && app.adj.t == "size") ? app.hx : x;
    app.hy = app.mode == M_ADJ || (app.adj.on && app.adj.t == "size") ? app.hy : y;
    app.hover = true;
    switch (app.mode) {
    case M_NONE: {
        std::string t = curTool();
        if (t == "vecEdit" && !app.cv.layers.empty() && app.cv.active().vec) { float px, py; screenToDoc(x, y, px, py); app.vecHover = overUI() ? -1 : app.cv.vecHit(px, py, 6 * S / app.v.z); }
        else app.vecHover = -1;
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
        if (p.warp && (p.drag == 1 || p.drag >= 10)) {   // искажение: тянем одну точку или всё сразу
            float ax, ay, bx, by; screenToDoc(p.mx0, p.my0, ax, ay); screenToDoc(x, y, bx, by);
            p.wp = p.wp0;
            if (p.drag == 1) for (size_t i = 0; i + 1 < p.wp.size(); i += 2) { p.wp[i] += bx - ax; p.wp[i + 1] += by - ay; }
            else { size_t k = size_t(p.drag - 10) * 2; if (k + 1 < p.wp.size()) { p.wp[k] += bx - ax; p.wp[k + 1] += by - ay; } }
        } else if (p.drag == 1) {
            float ax, ay, bx, by; screenToDoc(p.mx0, p.my0, ax, ay); screenToDoc(x, y, bx, by);
            p.cx = p.cx0 + bx - ax; p.cy = p.cy0 + by - ay;
        } else if (p.drag == 6) {   // поворот; с Shift — шагами по 15°
            float csx, csy; docToScreen(p.cx, p.cy, csx, csy);
            float r = p.rot0 + (std::atan2(y - csy, x - csx) - p.a0) * (app.v.f != app.v.fy ? -1.f : 1.f);
            if (SDL_GetModState() & SDL_KMOD_SHIFT) { float st = 3.14159265f / 12; r = std::round(r / st) * st; }
            p.rot = r;
        } else if (p.drag >= 2) {
            float csx, csy; docToScreen(p.cx, p.cy, csx, csy);
            p.sc = std::clamp(p.sc0 * std::hypot(x - csx, y - csy) / p.d0, .01f, 50.f);
        }
        break;
    }
    case M_SEL: {
        float px, py; screenToDoc(x, y, px, py);
        auto& v = app.selPts;
        if (app.selMode == 2) {
            float lx = v[v.size() - 2], ly = v.back();
            if (std::hypot(px - lx, py - ly) * app.v.z > 2) { v.push_back(px); v.push_back(py); }
        } else { v[2] = px; v[3] = py; }
        break;
    }
    case M_VP: { float px, py; screenToDoc(x, y, px, py); app.vp[app.vpDrag][0] = px; app.vp[app.vpDrag][1] = py; break; }
    case M_SYM: { float px, py; screenToDoc(x, y, px, py); bool r = app.cv.symRad > 0; if (app.cv.symX || r) app.cv.symCx = std::round(px); if (app.cv.symY || r) app.cv.symCy = std::round(py); break; }
    case M_DRAW: {
        float px, py; screenToDoc(x, y, px, py);
        float mv = std::hypot(x - app.lastMx, y - app.lastMy);
        if (mv > 3) { app.strokeLenScr += mv; app.lastMx = x; app.lastMy = y; app.lastMoveT = now(); }   // дрожание пера — не движение
        if (g_shapeSnapped) {   // фигура выровнена: прямую можно дотянуть, остальное ждёт отпускания
            if (app.shapeLine) app.cv.strokeLine(app.lineA, {px, py, app.lineA.p});
            break;
        }
        snapPoint(px, py);
        app.strokePts.push_back({px, py, p});
        if (app.lineOn) app.cv.strokeLine(app.lineA, {px, py, p});
        else app.cv.moveStroke({px, py, p});
        break;
    }
    case M_VEC: vecMove(x, y); break;
    case M_FILL: {
        if (!app.fillLasso && std::hypot(x - app.fillSX, y - app.fillSY) > 6 * S) app.fillLasso = true;   // повели — обводка
        float px, py; screenToDoc(x, y, px, py);
        size_t n = app.fillPts.size();
        if (std::hypot(px - app.fillPts[n - 2], py - app.fillPts[n - 1]) * app.v.z >= 2) { app.fillPts.push_back(px); app.fillPts.push_back(py); }
        break;
    }
    case M_LIQ: {
        float px, py; screenToDoc(x, y, px, py);
        if (app.liqMode == 0) {   // сдвиг: рисунок плывёт за пером, большие шаги делим на мелкие
            float ddx = px - app.liqX, ddy = py - app.liqY, len = std::hypot(ddx, ddy);
            float r = app.liqSize * .5f, step = std::max(1.f, r * .2f);
            int n = std::max(1, (int)std::ceil(len / step));
            float k = .35f + .65f * app.liqStrength;
            for (int i = 0; i < n; ++i) {
                float cx = app.liqX + ddx * (i + .5f) / n, cy = app.liqY + ddy * (i + .5f) / n;
                app.cv.liqDab(cx, cy, r, 0, 1, ddx / n * k, ddy / n * k);
            }
        }
        app.liqX = px; app.liqY = py;
        break;
    }
    case M_GRAD: {
        float px, py; screenToDoc(x, y, px, py);
        app.gradB[0] = px; app.gradB[1] = py;
        static double lastG = 0;
        if (now() - lastG > .03) { gradUpdate(); lastG = now(); }
        break;
    }
    }
}

static void pointerUp() {
    if (btnRelease()) return;
    if (app.mode == M_PLACE) { app.place.drag = 0; app.mode = M_NONE; return; }
    if (app.mode == M_VP || app.mode == M_SYM) { app.mode = M_NONE; app.vpDrag = -1; return; }
    if (app.mode == M_SEL) {
        app.mode = M_NONE;
        auto& v = app.selPts;
        Canvas& cv = app.cv;
        if (app.selMode == 2) {
            if (v.size() >= 6) cv.selShape(v, app.selOpNow);
            else if (app.selOpNow == 0) cv.selNone();
        } else {
            bool tiny = std::hypot(v[2] - v[0], v[3] - v[1]) * app.v.z < 3;
            if (tiny) { if (app.selOpNow == 0) cv.selNone(); }
            else cv.selRect(v[0], v[1], v[2], v[3], app.selOpNow, app.selMode == 1);
        }
        v.clear();
        syncHold();
        return;
    }
    if (app.mode == M_RADIAL) { if (!app.radial.sticky) { closeRadial(true); syncHold(); } return; }
    if (app.mode == M_WHEEL) { wheelPointer(2, 0, 0); app.mode = M_NONE; return; }
    if (app.mode == M_DRAW) { app.cv.endStroke(); app.lineOn = false; app.shapeLine = false; g_shapeSnapped = false; if (!app.brushes[app.cur].erase) addRecent(); }
    if (app.mode == M_GRAD) { gradUpdate(); app.cv.nextLabel = "Градиент"; app.cv.filterApply(); app.cv.nextLabel.clear(); app.mode = M_NONE; return; }
    if (app.mode == M_VEC) { vecUp(); app.mode = M_NONE; return; }
    if (app.mode == M_FILL) {
        app.mode = M_NONE;
        long n = 0;
        if (app.fillLasso && app.fillPts.size() >= 6) {
            app.cv.nextLabel = "Заливка лассо";
            n = app.cv.fillPoly(app.fillPts, app.color, app.fillOp);
            if (n <= 0) showToast("Обведите область на холсте");
        } else {
            app.cv.nextLabel = "Заливка";
            n = app.cv.fill(app.fillPts[0], app.fillPts[1], app.color, app.fillTol, app.fillSrc, app.fillGrow, app.fillOp, app.fillGap);
            if (n <= 0) showToast("Щёлкните внутри холста");
        }
        app.cv.nextLabel.clear();
        if (n > 0) addRecent();
        app.fillPts.clear(); app.fillLasso = false;
        return;
    }
    if (app.mode == M_LIQ) { app.cv.nextLabel = "Пластика"; app.cv.liqEnd(); app.cv.nextLabel.clear(); app.mode = M_NONE; return; }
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
    if (saveTo(app.docPath)) { addRecentFile(app.docPath); runPending(a); }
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

extern ImFont* g_bold;

struct EmbeddedFont { const char* name; const unsigned char* data; size_t size; };
extern const EmbeddedFont g_embeddedFonts[];   // fonts_embed.cpp (собирается из res/fonts)

// Чёткость как в браузере: хинтинг только по вертикали (форма и ширина букв — как у шрифта),
// по горизонтали — точность 1/3 пикселя (см. third_party/imgui_freetype.cpp), без округления шага до целых пикселей.
static ImFontConfig uiFontCfg() {
    ImFontConfig cfg;
    cfg.PixelSnapH = false;
    cfg.PixelSnapV = true;
    cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
    return cfg;
}
static ImFont* loadEmbedded(const char* name, float size) {
    for (const EmbeddedFont* f = g_embeddedFonts; f->name; ++f)
        if (std::strcmp(f->name, name) == 0) {
            ImFontConfig cfg = uiFontCfg();
            cfg.FontDataOwnedByAtlas = false;   // данные лежат в exe, освобождать нечего
            return ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void*)f->data, (int)f->size, size, &cfg);
        }
    return nullptr;
}
static ImFont* loadFont(const std::vector<const char*>& paths, float size) {
    for (auto p : paths) {
        SDL_IOStream* f = SDL_IOFromFile(p, "rb");
        if (!f) continue;
        SDL_CloseIO(f);
        ImFontConfig cfg = uiFontCfg();
        if (ImFont* ft = ImGui::GetIO().Fonts->AddFontFromFileTTF(p, size, &cfg)) return ft;
    }
    return nullptr;
}

// Шрифт интерфейса в текущий контекст ImGui (главное окно, окно навигатора). Системного нет — встроенный Inter.
ImFont* loadUiFont(bool bold) {
    ImFont* f = nullptr;
    switch (app.uiFont) {
    case 1: f = bold ? loadFont({"C:\\Windows\\Fonts\\seguisb.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf"}, 15.f) : loadFont({"C:\\Windows\\Fonts\\segoeui.ttf"}, 15.f); break;
    case 2: f = bold ? loadFont({"C:\\Windows\\Fonts\\arialbd.ttf", "/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/usr/share/fonts/truetype/msttcorefonts/Arial_Bold.ttf"}, 15.f)
                     : loadFont({"C:\\Windows\\Fonts\\arial.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf", "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf"}, 15.f); break;
    case 3: f = loadEmbedded(bold ? "JetBrainsMono-Bold" : "JetBrainsMono-Regular", 14.f); break;   // моноширинный крупнее на вид — на пункт меньше
    default: break;
    }
    if (!f) f = loadEmbedded(bold ? "Inter-SemiBold" : "Inter-Regular", 15.f);
    return f;
}

// Смена шрифта на ходу: атлас главного окна пересобирается между кадрами.
void reloadUiFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFont* body = loadUiFont(false);
    if (!body) body = io.Fonts->AddFontDefault();
    io.FontDefault = body;
    g_bold = loadUiFont(true);
}

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_APP_NAME, "Molbert");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Molbert", SDL_GetError(), nullptr); return 1; }
    resolveDataDir();   // где живут настройки, кисти, палитры (рядом с exe или прежнее место)
    loadSettings();
    loadPalettesFromFolder();   // палитры — файлами в Palettes (свои .gpl / .ase туда тоже можно класть)
    app.cv.symKaleido = app.symKaleido;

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
    // Адаптивная синхронизация: кадр, не успевший к обновлению экрана, выводится сразу, а не ждёт следующего —
    // при обычной VSync один такой кадр роняет частоту с 60 до 30. Нет поддержки — обычная.
    auto setVsync = [](bool on) { if (!on) SDL_GL_SetSwapInterval(0); else if (!SDL_GL_SetSwapInterval(-1)) SDL_GL_SetSwapInterval(1); };
    setVsync(app.vsync);
    {   // какая видеокарта: слабой сразу включаем режим производительности (если пользователь его ещё не трогал)
        typedef const unsigned char*(GLAPIENTRY * GetStr)(unsigned);
        auto gs = (GetStr)SDL_GL_GetProcAddress("glGetString");
        auto str = [&](unsigned e) { const unsigned char* p = gs ? gs(e) : nullptr; return p ? std::string((const char*)p) : std::string(); };
        app.gpuName = str(0x1F01); app.gpuVendor = str(0x1F00);
        std::string l = app.gpuName + " " + app.gpuVendor;
        for (char& c : l) c = (char)std::tolower((unsigned char)c);
        auto has = [&](const char* k) { return l.find(k) != std::string::npos; };
        if (has("llvmpipe") || has("softpipe") || has("swiftshader") || has("microsoft basic") || has("gdi generic") || has("software")) {
            app.gpuClass = 0; app.gpuVerdict = "Программная отрисовка — видеокарта не используется. Обновите драйвер видеокарты.";
        } else if (has("intel") || has("mali") || has("adreno") || has("powervr") || (has("radeon") && (has("vega 3") || has("vega 6") || has("vega 8") || has("r5") || has("r7")))) {
            app.gpuClass = 1; app.gpuVerdict = "Встроенная видеокарта — режим производительности сделает работу плавнее.";
        } else { app.gpuClass = 2; app.gpuVerdict = "Видеокарта справится и с полной красотой интерфейса."; }
        if (!app.perfModeSaved) app.perfMode = app.gpuClass < 2;
        SDL_Log("GPU: %s / %s (класс %d)", app.gpuName.c_str(), app.gpuVendor.c_str(), app.gpuClass);
    }
    {   // наименьший размер окна: панели, строка состояния и холст ещё помещаются без наложений
        float ds = SDL_GetWindowDisplayScale(app.win); if (ds <= 0) ds = 1;
        int mw, mh; windowLimits(mw, mh, true);
        float pd = SDL_GetWindowPixelDensity(app.win); if (pd <= 0) pd = 1;
        SDL_SetWindowMinimumSize(app.win, std::min((int)(960 * ds / pd), (int)(mw / pd)), std::min((int)(600 * ds / pd), (int)(mh / pd)));
    }
    if (!getenv("MOLBERT_WINDOWED")) applyWindowMode();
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
    ImFont* body = loadUiFont(false);
    if (!body) io.Fonts->AddFontDefault();
    g_bold = loadUiFont(true);
    setupStyle(scale * app.uiScale);
    ImGui_ImplSDL3_InitForOpenGL(app.win, gl);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    if (!app.cv.init()) SDL_Log("Шейдеры не собрались");
    app.cv.patternLoader = patternTexture;
    app.cv.tipLoader = tipTexture;
    app.cv.tipGrayLoader = tipGray;
    app.cv.patternGrayLoader = patternGray;
    app.cv.newDoc(app.newW, app.newH);
    generateStamps();
    checkRecovery();
    SDL_GetWindowSize(app.win, &app.winW, &app.winH);
    app.titleH = 36 * scale * app.uiScale;
    app.showStart = app.showStartup;
    if (argc > 1) openPath(argv[1]);
    if (getenv("MOLBERT_SELFTEST")) app.showStart = false;
    if (const char* rp = getenv("MOLBERT_REF")) refLoad(rp);   // для проверки окна-референса
    if (const char* pp = getenv("MOLBERT_PAL")) importPalette(pp);   // для проверки импорта палитр
    if (const char* ap = getenv("MOLBERT_ABR")) importAbr(ap);   // для проверки импорта кистей Photoshop
    if (const char* ip = getenv("MOLBERT_IMPORT")) {   // для проверки импорта наборов Krita и др.
        std::string err; int n = importBrushFile(ip, err);
        SDL_Log("import: %d brushes%s%s", n, n ? "" : " — ", n ? "" : err.c_str());
        if (!g_importNote.empty()) SDL_Log("import note: %s", g_importNote.c_str());
    }
    else if (!app.refPath.empty()) {   // референс с прошлого раза
        SDL_PathInfo pi;
        bool col = app.panelCollapsed["ref"];
        if (SDL_GetPathInfo(app.refPath.c_str(), &pi)) refLoad(app.refPath);
        app.panelCollapsed["ref"] = col;
    }
    fitView();
    if (app.navOpen && !getenv("MOLBERT_SELFTEST")) navOpen();   // навигатор был открыт — на прежнее место
    if (int nb = scanBrushInbox()) showToast("Добавлены кисти из папки Brushes: " + std::to_string(nb));

    bool vs = app.vsync, dark = app.dark;
    molbertFontGamma(app.dark ? .9f : .75f);
    float uis = app.uiScale;
    bool zen = app.zen;
    float acc[3] = {app.accent[0], app.accent[1], app.accent[2]};
    int busy = 4;
    const char* selftest = getenv("MOLBERT_SELFTEST");
    const int profN = getenv("MOLBERT_PROF") ? std::atoi(getenv("MOLBERT_PROF")) : 0;   // замер: столько кадров после сценария
    double profUi = 0, profGl = 0, profNav = 0, profT0 = 0; int profK = 0;   // путь к PNG-снимку: проверка без участия человека
    int frame = 0;
    double lastSave = now();
    bool idleDrawn = false;
    while (!app.wantQuit) {
        SDL_Event e;
        bool idle = busy <= 0 && app.mode == M_NONE && !app.uiAnimating && now() > app.toastUntil && now() > app.hudUntil;
        app.uiAnimating = false;   // интерфейс снова выставит, если анимация продолжается
        bool got = idle ? SDL_WaitEventTimeout(&e, 500) : SDL_PollEvent(&e);
        bool hadEvent = got;
        while (got) {
            busy = 6;   // несколько кадров после события: новым окнам ImGui нужно 2–3 кадра, чтобы встать по размеру
            if (navEvent(e)) { got = SDL_PollEvent(&e); continue; }   // событие окна навигатора
            ImGui_ImplSDL3_ProcessEvent(&e);
            app.cv.evMs = e.common.timestamp ? (double)e.common.timestamp / 1e6 : -1;   // точное время события — для скорости и сглаживания
            switch (e.type) {
            case SDL_EVENT_QUIT: requestQuit(); break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: requestQuit(); break;
            case SDL_EVENT_WINDOW_RESIZED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                int ow = app.winW, oh = app.winH;
                SDL_GetWindowSize(app.win, &app.winW, &app.winH);
                app.v.x += (app.winW - ow) * .5f; app.v.y += (app.winH - oh) * .5f;
                break;
            }
            case SDL_EVENT_WINDOW_FOCUS_GAINED:   // вернулись в программу — вдруг в папку Brushes положили новые кисти
                if (int nb = scanBrushInbox()) showToast("Добавлены кисти из папки Brushes: " + std::to_string(nb));
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: app.keyHoldScancode.clear(); app.hold.clear(); g_ks = KeySeq{}; g_cap = KeySeq{}; g_bp = BtnPress{}; g_pendTrig = -1; if (app.mode == M_DRAW || app.mode == M_ADJ) pointerUp(); break;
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
            case SDL_EVENT_PEN_PROXIMITY_IN: app.penIn = true; app.cv.pen.hasTilt = app.penTiltSeen; app.cv.pen.hasRot = app.penRotSeen; break;
            case SDL_EVENT_PEN_PROXIMITY_OUT:   // перо ушло из зоны планшета, не подняв кончик (бывает при резком отрыве) — мазок закрываем
                app.penIn = false; app.hover = false; app.cv.pen.hasTilt = app.cv.pen.hasRot = false; if (app.penPSeen) app.penP = 0;
                if (app.mode == M_DRAW || app.mode == M_ADJ) pointerUp();
                break;
            case SDL_EVENT_PEN_AXIS:
                if (e.paxis.axis == SDL_PEN_AXIS_PRESSURE) {
                    app.penP = e.paxis.value; app.penPSeen = true;
                    if (app.showSettings) { app.penTrace.push_back(app.penP); if (app.penTrace.size() > 300) app.penTrace.erase(app.penTrace.begin()); }
                }
                else if (e.paxis.axis == SDL_PEN_AXIS_XTILT) { app.penTiltX = e.paxis.value; app.penTiltSeen = true; }
                else if (e.paxis.axis == SDL_PEN_AXIS_YTILT) { app.penTiltY = e.paxis.value; app.penTiltSeen = true; }
                else if (e.paxis.axis == SDL_PEN_AXIS_ROTATION) { app.penRot = e.paxis.value; app.penRotSeen = true; }
                // кисти получают наклон и поворот только от пера, которое их действительно сообщает
                app.cv.pen.tiltX = app.penTiltX; app.cv.pen.tiltY = app.penTiltY; app.cv.pen.rot = app.penRot;
                app.cv.pen.hasTilt = app.penTiltSeen && app.penIn; app.cv.pen.hasRot = app.penRotSeen && app.penIn;
                break;
            case SDL_EVENT_PEN_MOTION:
                pointerMove(e.pmotion.x, e.pmotion.y, curveP(app.penP));
                break;
            case SDL_EVENT_PEN_DOWN: {
                if (e.ptouch.eraser) app.penEraserSeen = true;
                if (overUI()) break;
                Btn b = (e.ptouch.pen_state & SDL_PEN_INPUT_BUTTON_1) ? BP1 : (e.ptouch.pen_state & SDL_PEN_INPUT_BUTTON_2) ? BP2 : BL;
                pointerDown(e.ptouch.x, e.ptouch.y, b, curveP(app.penP), e.ptouch.eraser);
                break;
            }
            case SDL_EVENT_PEN_UP: pointerUp(); if (app.penPSeen) app.penP = 0; break;   // следующий мазок не начнётся с давления прошлого
            case SDL_EVENT_PEN_BUTTON_DOWN:   // кнопка на пере без касания: нажатие, двойное, удержание
                app.penLastBtn = e.pbutton.button == 1 ? "Нижняя кнопка пера — нажата" : e.pbutton.button == 2 ? "Верхняя кнопка пера — нажата" : "Кнопка пера " + std::to_string(e.pbutton.button) + " — нажата";
                app.penLastBtnT = now();
                if (app.mode == M_RADIAL && app.radial.sticky) { closeRadial(true); syncHold(); break; }
                if (app.mode == M_NONE && !overUI() && (e.pbutton.button == 1 || e.pbutton.button == 2)) {
                    Btn b = e.pbutton.button == 1 ? BP1 : BP2;
                    app.hx = e.pbutton.x; app.hy = e.pbutton.y;
                    if (!btnPress(b, e.pbutton.x, e.pbutton.y, false)) startHold(holdOf(trigOf(b)), e.pbutton.x, e.pbutton.y, false);
                }
                break;
            case SDL_EVENT_PEN_BUTTON_UP:
                if (btnRelease()) break;
                if (app.mode == M_RADIAL && !app.radial.sticky) { closeRadial(true); syncHold(); }
                break;
            case SDL_EVENT_DROP_BEGIN: app.dropping = true; g_dropIdx = 0; g_dropOpened = false; break;
            case SDL_EVENT_DROP_POSITION: app.dropping = true; app.dropX = e.drop.x; app.dropY = e.drop.y; break;
            case SDL_EVENT_DROP_COMPLETE: app.dropping = false; break;
            case SDL_EVENT_DROP_FILE: {   // файл: рисунок, картинка, кисти, палитра
                std::string p = e.drop.data ? e.drop.data : "";
                if (!p.empty()) dropFile(p, e.drop.x, e.drop.y);
                app.dropping = false;
                break;
            }
            case SDL_EVENT_DROP_TEXT: {   // из браузера: ссылка или картинка в ссылке
                std::string t = e.drop.data ? e.drop.data : "";
                if (!t.empty()) dropText(t, e.drop.x, e.drop.y);
                app.dropping = false;
                break;
            }
            default: break;
            }
            got = SDL_PollEvent(&e);
        }
        app.cv.evMs = -1;
        app.cv.viewScale = app.v.z;
        app.cv.stabTick((double)SDL_GetTicksNS() / 1e6);   // перо замерло — сглаженная линия доходит до него
        if (processDialogs()) hadEvent = true;
        dropTick();
        {
            std::lock_guard<std::mutex> lk(g_toastMx);
            if (!g_pendingToast.empty()) { showToast(g_pendingToast); g_pendingToast.clear(); hadEvent = true; }
        }
        if (app.wantQuit) break;
        if (zen != app.zen) {   // только холст: полный экран без заголовка и панелей
            zen = app.zen;
            SDL_SetWindowFullscreen(app.win, zen || app.winMode == 2);   // из «только холста» — обратно в выбранный режим окна
            app.titleH = zen ? 0 : 36 * scale * app.uiScale;
            if (zen) showToast("Только холст. Выход — " + (app.binds["zen"].empty() ? std::string("Esc") : app.binds["zen"]) + " или Esc");
        }
        if (vs != app.vsync) { vs = app.vsync; setVsync(vs); }
        std::memcpy(app.cv.bgColor, app.color2, sizeof app.cv.bgColor);   // для динамики «К фоновому цвету»
        if (float ds = SDL_GetWindowDisplayScale(app.win); ds > 0 && std::fabs(ds - scale) > .001f) {
            scale = ds; uis = -1;   // окно перенесли на монитор с другим масштабом Windows — пересобрать стиль под него
        }
        {   // шрифт интерфейса сменили в настройках
            static int font = app.uiFont;
            if (font != app.uiFont) { font = app.uiFont; reloadUiFonts(); }
        }
        if (dark != app.dark) {   // тёмный текст на светлом нужно плотнее, светлый на тёмном — почти без поправки
            molbertFontGamma(app.dark ? .9f : .75f);
            ImFontAtlasBuildDiscardBakes(ImGui::GetIO().Fonts, 0);
        }
        if (dark != app.dark || uis != app.uiScale || std::memcmp(acc, app.accent, sizeof acc) != 0) {
            dark = app.dark; uis = app.uiScale; std::memcpy(acc, app.accent, sizeof acc);
            setupStyle(scale * app.uiScale); app.titleH = app.zen ? 0 : 36 * scale * app.uiScale;
        }

        // В покое (ничего не произошло, ничего не анимируется) кадр не рисуем — только фоновые дела.
        // Исключения: курсор в поле ввода мигает, фоновое сохранение показывает ход.
        bool quiet = idle && !hadEvent && !selftest && !ImGui::GetIO().WantTextInput && g_workers == 0;
        if (quiet && idleDrawn) {   // один кадр после затишья рисуем (убрать подсказки), дальше — нет
            autosaveTick(); timelapseTick();
            if (now() - lastSave > 30) { saveSettings(); lastSave = now(); }
            flushSettings();
            continue;
        }
        idleDrawn = quiet;
        {   // курсор общий для всех окон: пока мышь над навигатором, главное окно его не трогает
            ImGuiIO& mio = ImGui::GetIO();
            if (navIsOpen() && SDL_GetMouseFocus() != app.win) mio.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            else mio.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
        }
        double pf0 = now();
        if (profN && frame >= 8 && getenv("MOLBERT_PROF_BRUSH")) {   // замер: ползунок кисти двигают каждый кадр
            static int bi = -1; if (bi < 0) { for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].name == getenv("MOLBERT_PROF_BRUSH")) bi = i; if (bi >= 0) selectBrush(bi); }
            if (bi >= 0) app.brushes[bi].size = 20 + (frame % 20);
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        drawUI();
        ImGui::Render();
        double pf1 = now();

        app.cv.liqFlush();
        app.cv.update();
        holdTick();
        btnTick();
        if (app.mode == M_LIQ && app.liqMode != 0) {   // раздуть, сжать, закрутить — пока перо прижато, даже на месте
            static double lt = 0;
            double tn = now();
            float dt = (float)std::clamp(tn - lt, 0.0, .05);
            lt = tn;
            float k = dt * (.4f + 2.2f * app.liqStrength);
            if (app.liqMode == 3) k *= (SDL_GetModState() & SDL_KMOD_ALT) ? -3.f : 3.f;
            if (dt > 0) app.cv.liqDab(app.liqX, app.liqY, app.liqSize * .5f, app.liqMode, k, 0, 0);
            app.uiAnimating = true;
        }
        keyTick();
        if (!selftest) { autosaveTick(); timelapseTick(); }
        int fbw, fbh;
        SDL_GetWindowSizeInPixels(app.win, &fbw, &fbh);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbw, fbh);
        glDisable(GL_SCISSOR_TEST);
        if (app.dark) glClearColor(.067f, .067f, .075f, 1); else glClearColor(.863f, .863f, .878f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        float c = std::cos(app.v.r * 3.14159265f / 180), s = std::sin(app.v.r * 3.14159265f / 180);
        float zx = app.v.z * (app.v.f ? -1 : 1), z = app.v.z * (app.v.fy ? -1 : 1), W = (float)app.winW, H = (float)app.winH;
        float m[9] = {2 * c * zx / W, -2 * s * z / W, 2 * app.v.x / W - 1,
                      -2 * s * zx / H, -2 * c * z / H, 1 - 2 * app.v.y / H,
                      0, 0, 1};
        app.cv.selHatch = app.selHatch;
        app.cv.crisp = app.crispZoom; app.cv.pxPerfect = app.pxPerfect;
        app.cv.viewTaps = app.perfMode ? 2 : 6;
        app.cv.drawView(m, fbw, fbh, app.v.z, app.dark, app.gray);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (profN) glFinish();
        double pf2 = now();
        if (profN && frame >= 8 && frame < 8 + profN) { profUi += pf1 - pf0; profGl += pf2 - pf1; ++profK; }
        if (selftest) {
            ++frame; busy = 3;
            if (frame == 2 && getenv("MOLBERT_UI") && std::strcmp(getenv("MOLBERT_UI"), "fontSwitch") == 0) { app.uiFont = 3; app.showSettings = true; }   // смена шрифта на ходу
            if (frame == 3 && getenv("MOLBERT_PERF")) {   // замер: начало мазка смешивающей кистью на большом холсте и превью кистей
                app.cv.newDoc(4000, 3000, true);
                Brush bb; bb.kind = K_SMUDGE; bb.size = 60; bb.sp = .08f; bb.stab = 0; bb.ps = false;
                float ink[3] = {0, 0, 0};
                app.cv.update(); glFinish();   // новый холст уже на видеокарте — меряем только мазок
                double worst = 0, sum = 0, first = 0;
                for (int k = 0; k < 20; ++k) {
                    Uint64 t0 = SDL_GetTicksNS();
                    app.cv.beginStroke(bb, {200.f + k * 150, 1500, 1}, ink, TipTex{});
                    app.cv.moveStroke({210.f + k * 150, 1500, 1});
                    app.cv.update();
                    glFinish();
                    double ms = (SDL_GetTicksNS() - t0) / 1e6;
                    worst = std::max(worst, ms); sum += ms; if (k == 0) first = ms;
                    for (int j = 2; j < 20; ++j) app.cv.moveStroke({200.f + k * 150 + j * 10, 1500, 1});
                    app.cv.endStroke();
                }
                SDL_Log("perf: начало мазка пальцем на 4000×3000: первый %.1f мс, дальше в среднем %.1f мс", first, (sum - first) / 19);
                double fr = 0;
                for (int k = 0; k < 3; ++k) fr += app.cv.benchFullRead();
                SDL_Log("perf: для сравнения — чтение всего слоя, как было до этапа G: %.1f мс на мазок", fr / 3);
                Uint64 t0 = SDL_GetTicksNS();
                extern int brushThumbsRenderAll(int W, int H);
                int n = brushThumbsRenderAll(160, 40);
                SDL_Log("perf: превью %d кистей настоящим мазком: %.0f мс", n, (SDL_GetTicksNS() - t0) / 1e6);
                app.wantQuit = true;
            } else
            if (frame == 3 && getenv("MOLBERT_MIXREF")) {   // эталон смешивающих кистей: форма, сплющивание, поворот и текстура
                const char* out = getenv("MOLBERT_MIXREF");
                {   // узор для теста: крупные пятна, 32×32
                    std::vector<uint8_t> pat(32 * 32 * 4);
                    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
                        uint8_t v = ((x / 8 + y / 8) % 2) ? 255 : 40;
                        uint8_t* o = &pat[(y * 32 + x) * 4]; o[0] = o[1] = o[2] = v; o[3] = 255;
                    }
                    SDL_CreateDirectory((app.brushDir + "Patterns").c_str());
                    stbi_write_png((app.brushDir + "Patterns/test_checker.png").c_str(), 32, 32, 4, pat.data(), 32 * 4);
                }
                struct Row { int kind; const char* tip; float ratio, angle; bool tex; bool pigment; float mix; };
                const Row rows[] = {{K_SMUDGE, "", 1, 0, false, false, .9f}, {K_SMUDGE, "", .25f, 45, false, false, .9f},
                                    {K_SMUDGE, "stamp_leaf.png", 1, 0, false, false, .9f}, {K_SMUDGE, "", 1, 0, true, false, .9f},
                                    {K_MIX, "stamp_leaf.png", 1, 0, false, true, .3f}, {K_MIX, "", .3f, -30, true, true, .3f},
                                    {K_BLUR, "stamp_leaf.png", 1, 0, false, false, 1}, {K_PAINT, "", .3f, 60, false, true, .5f}};
                int n = (int)(sizeof rows / sizeof rows[0]);
                int H = n * 110 + 40;
                app.cv.newDoc(1400, H, true);
                const float cols[4][3] = {{.85f, .2f, .15f}, {.95f, .8f, .1f}, {.15f, .35f, .85f}, {.1f, .6f, .3f}};
                Brush st; st.size = 70; st.hard = 1; st.sp = .05f; st.flow = 1; st.op = 1; st.ps = false; st.stab = 0;
                for (int k = 0; k < 14; ++k) {   // цветные полосы — что размазывать
                    float x = 80 + k * 90.f;
                    app.cv.beginStroke(st, {x, 10, 1}, cols[k % 4], TipTex{});
                    app.cv.moveStroke({x, (float)H - 10, 1});
                    app.cv.endStroke();
                }
                std::string undoChk = getenv("MOLBERT_MIXUNDO") ? getenv("MOLBERT_MIXUNDO") : "";
                if (!undoChk.empty()) { app.cv.update(); app.cv.saveImage(undoChk + ".base.png", 0, 90, false); }
                float ink[3] = {.95f, .95f, .95f};
                for (int r = 0; r < n; ++r) {
                    Brush bb; bb.kind = rows[r].kind; bb.size = 60; bb.hard = .6f; bb.sp = .08f; bb.flow = 1; bb.op = 1;
                    bb.ps = false; bb.po = false; bb.stab = 0; bb.tip = rows[r].tip; bb.ratio = rows[r].ratio; bb.angle = rows[r].angle;
                    bb.pigment = rows[r].pigment; bb.mix = rows[r].mix; bb.persist = .7f;
                    if (rows[r].tex) { bb.tex = "test_checker.png"; bb.texScale = 1; bb.texDepth = 1; bb.texMode = 0; }
                    float y = 75 + r * 110.f;
                    app.cv.beginStroke(bb, {60, y, 1}, ink, TipTex{});
                    for (int j = 1; j <= 60; ++j) app.cv.moveStroke({60 + j * 21.f, y + std::sin(j * .1f) * 12, 1});
                    app.cv.endStroke();
                }
                app.cv.update();
                app.cv.saveImage(out, 0, 90, false);
                SDL_Log("mixref: %d rows -> %s", n, out);
                if (!undoChk.empty()) {   // отмена всех мазков смешивающими кистями — холст как до них
                    for (int r = 0; r < n; ++r) app.cv.undo();
                    app.cv.update();
                    app.cv.saveImage(undoChk + ".undo.png", 0, 90, false);
                }
                app.wantQuit = true;
            } else
            if (frame == 3 && getenv("MOLBERT_STABREF")) {   // эталон пера: сглаживание линии и нажима, независимость от частоты событий
                const char* out = getenv("MOLBERT_STABREF");
                struct Row { int stab, mode, pstab; float hz; bool speed; };
                const Row rows[] = {{0, 0, 0, 200, false}, {5, 0, 0, 200, false}, {12, 0, 0, 200, false}, {5, 1, 0, 200, false}, {12, 1, 0, 200, false},
                                    {0, 0, 10, 200, false}, {12, 0, 0, 100, false}, {12, 0, 0, 500, false},
                                    {0, 0, 0, 100, true}, {0, 0, 0, 500, true}};   // одна и та же рука при 100 и 500 Гц — одинаковые линии
                int n = (int)(sizeof rows / sizeof rows[0]);
                app.cv.newDoc(1400, n * 90 + 40, true);
                float ink[3] = {.15f, .2f, .6f};
                app.cv.viewScale = 1;
                for (int r = 0; r < n; ++r) {
                    Brush bb; bb.size = 14; bb.hard = .9f; bb.sp = .05f; bb.flow = 1; bb.op = 1; bb.ps = true; bb.minSize = .1f;
                    bb.stab = rows[r].stab; bb.stabMode = rows[r].mode; bb.pstab = rows[r].pstab;
                    if (rows[r].speed) { bb.ps = false; bb.speedSize = .8f; }
                    float y0 = 60 + r * 90.f;
                    double T = 1000;   // рука: 1.2 с, дрожь по высоте и скачки нажима; точки — с частотой пера
                    int N = (int)(1.2f * rows[r].hz);
                    uint32_t seed = 7;
                    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.f; };
                    for (int j = 0; j <= N; ++j) {
                        float t = j / (float)N;
                        float sp = rows[r].speed ? t * t : t;   // строки скорости: разгон
                        float x = 60 + sp * 1280, y = y0 + std::sin(t * 6.283f) * 25 + (rows[r].speed ? 0 : (rnd() - .5f) * 6);
                        float pr = std::sin(t * 3.1416f) * (rows[r].speed ? 1 : .8f + .2f * ((int)(t * 40) % 2));
                        app.cv.evMs = T + t * 1200;
                        if (j == 0) app.cv.beginStroke(bb, {x, y, pr}, ink, TipTex{});
                        else app.cv.moveStroke({x, y, pr});
                    }
                    app.cv.evMs = -1;
                    app.cv.stabTick(T + 1200 + 200);   // перо стоит 200 мс — линия доходит сама
                    app.cv.endStroke();
                }
                app.cv.update();
                app.cv.saveImage(out, 0, 90, false);
                SDL_Log("stabref: %d rows -> %s", n, out);
                app.wantQuit = true;
            } else
            if (frame == 3 && getenv("MOLBERT_DYNREF")) {   // эталон динамики: каждая строка — один источник → один параметр
                const char* out = getenv("MOLBERT_DYNREF");
                struct Row { int par, src; float lo, hi; bool flat; bool wet = false; bool dual = false; };
                const Row rows[] = {
                    {DP_SIZE, DS_PRESSURE, .1f, 1, false}, {DP_SIZE, DS_TILT, .1f, 1, false}, {DP_ANGLE, DS_AZIMUTH, 0, 0, true},
                    {DP_ANGLE, DS_ROTATION, 0, 0, true}, {DP_FLOW, DS_SPEED, 1, .1f, false}, {DP_ANGLE, DS_DIRECTION, 0, 0, true},
                    {DP_SIZE, DS_RANDOM, .2f, 1, false}, {DP_SIZE, DS_DISTANCE, 1, .1f, false}, {DP_HUE, DS_RANDOM, -.15f, .15f, false},
                    {DP_BG, DS_PRESSURE, 0, 1, false}, {DP_SPACING, DS_PRESSURE, 4, .3f, false}, {DP_HARD, DS_PRESSURE, .05f, 1, false},
                    {DP_SCATTER, DS_PRESSURE, 0, 1, false}, {DP_RATIO, DS_TILT, 1, .15f, false}, {DP_OPACITY, DS_PRESSURE, .05f, 1, false},
                    {DP_SIZE, DS_PRESSURE, .5f, 1, false, true},   // влажные края
                    {DP_SIZE, DS_PRESSURE, 1, 1, false, false, true}};   // двойная кисть
                int n = (int)(sizeof rows / sizeof rows[0]);
                app.cv.newDoc(1400, n * 90 + 40, true);
                float ink[3] = {.15f, .55f, .25f};
                float bg[3] = {.15f, .3f, .9f};
                std::memcpy(app.cv.bgColor, bg, sizeof bg);
                for (int r = 0; r < n; ++r) {
                    Brush bb; bb.size = 40; bb.hard = .8f; bb.sp = .12f; bb.flow = 1; bb.op = 1; bb.ps = false; bb.stab = 0;
                    if (rows[r].flat) { bb.ratio = .25f; bb.sp = .05f; }
                    if (rows[r].par == DP_SCATTER) bb.scatter = 1.5f;
                    if (rows[r].dual) { bb.dual = true; bb.size = 70; bb.dualSize = .25f; bb.dualSp = .6f; bb.dualScatter = 1.2f; bb.dualCount = 3; bb.sp = .05f; }
                    if (rows[r].wet) { bb.wet = true; bb.wetAmount = .8f; bb.size = 70; bb.sp = .05f; bb.flow = .9f; }
                    bb.dyn.custom = true;
                    bb.dyn.l[rows[r].par][rows[r].src] = {true, rows[r].lo, rows[r].hi, 1, 60};
                    float y0 = 60 + r * 90.f;
                    app.cv.seedRandom(2463534242u);
                    std::vector<Pt> pts;
                    for (int j = 0; j <= 120; ++j) {
                        float t = j / 120.f;
                        float y = rows[r].src == DS_DIRECTION ? y0 + std::sin(t * 12.6f) * 30 : y0;
                        pts.push_back({60 + t * 1280, y, t});
                    }
                    for (size_t j = 0; j < pts.size(); ++j) {
                        float t = j / 120.f;
                        app.cv.pen.hasTilt = true; app.cv.pen.tiltX = 60 * t; app.cv.pen.tiltY = 0;
                        if (rows[r].src == DS_AZIMUTH) { app.cv.pen.tiltX = 45 * std::cos(t * 6.283f); app.cv.pen.tiltY = 45 * std::sin(t * 6.283f); }
                        app.cv.pen.hasRot = true; app.cv.pen.rot = 360 * t - 180;
                        app.cv.speedOverride = t;
                        if (j == 0) app.cv.beginStroke(bb, pts[0], ink, TipTex{});
                        else app.cv.moveStroke(pts[j]);
                    }
                    app.cv.endStroke();
                }
                app.cv.pen = {};
                app.cv.update();
                app.cv.saveImage(out, 0, 90, false);
                SDL_Log("dynref: %d rows -> %s", n, out);
                app.wantQuit = true;
            } else
            if (frame == 3 && getenv("MOLBERT_BRUSHREF")) {   // эталонный лист кистей: каждая кисть — одни и те же мазки (тесты регрессий)
                const char* out = getenv("MOLBERT_BRUSHREF");
                const int cols = 4, cw = 600, ch = 220;
                int n = (int)app.brushes.size(), rows = (n + cols - 1) / cols;
                app.cv.newDoc(cols * cw, rows * ch, true);
                app.cv.speedOverride = .3f;
                float ink[3] = {.1f, .1f, .12f}, red[3] = {.9f, .25f, .15f}, blue[3] = {.15f, .4f, .9f};
                auto run = [&](const Brush& bb, const std::vector<Pt>& pts, const float* col) {
                    app.cv.seedRandom(2463534242u);   // одна и та же «случайность» в каждом прогоне
                    app.cv.beginStroke(bb, pts[0], col, tipTexture(bb.tip));
                    for (size_t j = 1; j < pts.size(); ++j) app.cv.moveStroke(pts[j]);
                    app.cv.endStroke();
                };
                for (int i = 0; i < n; ++i) {
                    Brush bb = app.brushes[i];
                    if (bb.kind == K_SELPEN || bb.kind == K_SELERASE) continue;
                    bb.stab = 0;
                    bb.size = std::min(bb.size, 60.f);
                    float x0 = (i % cols) * cw + 40.f, y0 = (i / cols) * ch + 40.f;
                    Brush pen; pen.size = 26; pen.hard = .9f; pen.sp = .05f; pen.ps = false; pen.stab = 0; pen.op = 1; pen.flow = 1;
                    std::vector<Pt> b1, b2, w1, w2;
                    for (int j = 0; j <= 40; ++j) { float t = j / 40.f; b1.push_back({x0 + t * 520, y0 + 40, 1}); b2.push_back({x0 + t * 520, y0 + 110, 1}); }
                    run(pen, b1, red); run(pen, b2, blue);   // подложка: по ней видно смешивание и ластик
                    for (int j = 0; j <= 120; ++j) { float t = j / 120.f; w1.push_back({x0 + t * 520, y0 + 75 + std::sin(t * 9.4f) * 45, std::sin(t * 3.1416f)}); }
                    for (int j = 0; j <= 30; ++j) { float t = j / 30.f; w2.push_back({x0 + 30 + t * 120, y0 + 150, t}); }   // нажим 0 → 1
                    run(bb, w1, ink); run(bb, w2, ink);
                }
                app.cv.update();
                app.cv.saveImage(out, 0, 90, false);
                SDL_Log("brushref: %d brushes -> %s", n, out);
                app.wantQuit = true;
            } else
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
                if (const char* setp = getenv("MOLBERT_SETTEST")) {   // кисти набора: по мазку каждой (нажим 0→1→0, волна)
                    app.cv.newDoc(2400, 1600, true);
                    std::vector<int> ids;
                    for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].set.rfind(setp, 0) == 0) ids.push_back(i);
                    int rows = 16, cols = std::max(1, ((int)ids.size() + rows - 1) / rows);
                    float cw = 2400.f / cols;
                    for (size_t k = 0; k < ids.size(); ++k) {
                        selectBrush(ids[k]);
                        Brush bb = app.brushes[ids[k]];
                        bb.size = std::min(bb.size, 46.f);
                        float x0 = (k / rows) * cw + 30, y0 = 60 + (k % rows) * 96.f;
                        app.cv.seedRandom(99u);
                        app.cv.speedOverride = .3f;
                        app.cv.beginStroke(bb, {x0, y0, .05f}, ink, tipTexture(bb.tip));
                        for (int j = 1; j <= 120; ++j) { float t = j / 120.f; app.cv.moveStroke({x0 + t * (cw - 80), y0 + std::sin(t * 9.f) * 22, std::sin(t * 3.14f)}); }
                        app.cv.endStroke();
                    }
                }
                if (getenv("MOLBERT_ABRTEST")) {   // кисти из .abr: чистый холст, мазки разным нажимом и направлением
                    app.cv.addLayer();
                    int k = 0;
                    for (int i = 0; i < (int)app.brushes.size() && k < 4; ++i) {
                        if (app.brushes[i].tip.rfind("abr_", 0) != 0) continue;
                        selectBrush(i);
                        Brush bb = app.brushes[i];
                        setColor(ink);
                        float y0 = 250 + k * 330.f;
                        app.cv.beginStroke(bb, {150, y0, .05f}, app.color, tipTexture(bb.tip));   // слабо → сильно → слабо, волной
                        for (int j = 1; j <= 160; ++j) { float t = j / 160.f; app.cv.moveStroke({150 + t * 1300, y0 + std::sin(t * 9.f) * 90, std::sin(t * 3.14f)}); }
                        app.cv.endStroke();
                        app.cv.beginStroke(bb, {1700 + k * 160.f, 150, .2f}, app.color, tipTexture(bb.tip));   // вертикальный
                        for (int j = 1; j <= 80; ++j) app.cv.moveStroke({1700 + k * 160.f, 150 + j * 16.f, .2f + .8f * j / 80.f});
                        app.cv.endStroke();
                        ++k; i += 3;
                    }
                }
                if (const char* tipf = getenv("MOLBERT_TIP")) {   // кисть и штамп из картинки
                    loadTipFromImage(tipf, 1);
                    Brush& tb = app.brushes.back(); tb.follow = true; tb.scatter = .3f; tb.spray = true; tb.size = 70;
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
                    float lx = 300, ly = 1100;
                    for (auto& q : pts) { for (int i = 1; i <= 40; ++i) app.cv.moveStroke({lx + (q[0] - lx) * i / 40, ly + (q[1] - ly) * i / 40, 1}); lx = q[0]; ly = q[1]; }
                    app.cv.endStroke();
                    float blue[3] = {.2f, .5f, .95f};
                    long n = app.cv.fill(450, 1450, blue, app.fillTol, true, 1, 1);
                    SDL_Log("fill px=%ld", n);
                    app.tool = "fill";
                }
                auto line = [](int bi, float x0, float y0, float x1, float y1) {
                    selectBrush(bi); Brush b = app.brushes[bi];
                    app.cv.beginStroke(b, {x0, y0, .9f}, app.color, tipTexture(b.tip));
                    for (int i = 1; i <= 60; ++i) { float t = i / 60.f; app.cv.moveStroke({x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, .9f}); }
                    app.cv.endStroke();
                };
                auto brushIdx = [](const char* n) { for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].name == n) return i; return 0; };
                if (ui == "warpPersp" || ui == "warpMesh" || ui == "warpPerspDone" || ui == "warpMeshDone") {   // картинка в перспективу / изгиб сеткой
                    app.cv.selectLayer(1);   // клетчатая картинка: видно, как ложится перспектива
                    float c1[3] = {.9f, .3f, .25f}, c2[3] = {.98f, .85f, .3f};
                    for (int j = 0; j < 4; ++j) for (int i = 0; i < 6; ++i) {
                        app.cv.selRect(600 + i * 200.f, 400 + j * 200.f, 800 + i * 200.f, 600 + j * 200.f, 0, false);
                        app.cv.fill(700 + i * 200, 500 + j * 200, (i + j) % 2 ? c1 : c2, 1.f, 0, 0, 1);
                    }
                    app.cv.selNone();
                    transformBegin();
                    Place& p = app.place;
                    bool mesh = ui.find("Mesh") != std::string::npos;
                    placeSetWarp(mesh ? 2 : 1);
                    if (!mesh && p.wp.size() == 8) { p.wp[0] += 180; p.wp[1] += 120; p.wp[6] += 120; p.wp[7] -= 60; }
                    if (mesh && p.wp.size() == 32) { p.wp[5 * 2 + 1] -= 200; p.wp[6 * 2 + 1] -= 200; p.wp[9 * 2 + 1] += 150; p.wp[10 * 2 + 1] += 150; }
                    if (ui.find("Done") != std::string::npos) placeCommit();
                }
                if (ui == "sel" || ui == "transform" || ui == "transformDone") {
                    app.tool = "select";
                    app.cv.selRect(300, 250, 1100, 900, 0, false);
                    app.cv.selRect(900, 700, 1500, 1300, 1, true);
                    std::vector<float> lasso = {1700, 200, 2200, 300, 2100, 800, 1800, 700};
                    app.cv.selShape(lasso, 1);
                    float green[3] = {.2f, .7f, .35f}; setColor(green);
                    Brush b = app.brushes[0]; b.size = 160; b.erase = false; b.kind = K_NORMAL;
                    app.cv.beginStroke(b, {100, 600, 1}, app.color, TipTex{});
                    for (int i = 1; i <= 80; ++i) app.cv.moveStroke({100 + i * 28.f, 600 + std::sin(i * .15f) * 300, 1});
                    app.cv.endStroke();
                    if (ui != "sel") {
                        app.cv.selRect(300, 250, 1100, 900, 0, false);
                        transformBegin();
                        app.place.rot = .5f; app.place.sc = .8f; app.place.cx += 300;
                        if (ui == "transformDone") placeCommit();
                    }
                }
                if (ui == "mix") {
                    float c1[3] = {.9f, .2f, .2f}, c2[3] = {.15f, .35f, .95f}, c3[3] = {.95f, .85f, .1f};
                    setColor(c1); Brush b = app.brushes[0]; b.size = 220; b.stab = 0;
                    app.cv.beginStroke(b, {300, 300, 1}, c1, TipTex{}); app.cv.moveStroke({2100, 300, 1}); app.cv.endStroke();
                    app.cv.beginStroke(b, {300, 520, 1}, c2, TipTex{}); app.cv.moveStroke({2100, 520, 1}); app.cv.endStroke();
                    app.cv.beginStroke(b, {300, 740, 1}, c3, TipTex{}); app.cv.moveStroke({2100, 740, 1}); app.cv.endStroke();
                    float white[3] = {1, 1, 1}; setColor(white);
                    int mi = brushIdx("Смешивание"); app.brushes[mi].size = 90;
                    for (int k = 0; k < 4; ++k) line(mi, 500 + k * 120, 200, 500 + k * 120, 900);
                    int si = brushIdx("Палец"); app.brushes[si].size = 80;
                    for (int k = 0; k < 4; ++k) line(si, 1100 + k * 110, 200, 1100 + k * 110, 900);
                    int bi = brushIdx("Размытие"); app.brushes[bi].size = 160;
                    for (int k = 0; k < 3; ++k) line(bi, 1650 + k * 140, 200, 1650 + k * 140, 900);
                    app.cv.symX = true;
                    float ink2[3] = {.1f, .1f, .12f}; setColor(ink2);
                    line(0, 200, 1100, 900, 1500);
                    app.cv.symX = false;
                    selectBrush(mi);
                }
                if (ui == "layers") {
                    Canvas& cv = app.cv;
                    cv.selectLayer(1);
                    float red[3] = {.9f, .2f, .2f};
                    Brush b = app.brushes[0]; b.size = 300; b.stab = 0;
                    cv.beginStroke(b, {600, 800, 1}, red, TipTex{}); cv.moveStroke({1500, 800, 1}); cv.endStroke();   // основа
                    cv.addLayer();
                    cv.active().clip = true; cv.active().name = "Тень (обтравка)";
                    float blue[3] = {.1f, .2f, .8f}; b.size = 200;
                    cv.beginStroke(b, {500, 650, 1}, blue, TipTex{}); cv.moveStroke({1700, 950, 1}); cv.endStroke();
                    cv.selectLayer(1);
                    cv.active().lockA = true;
                    float yel[3] = {1, .85f, .1f}; b.size = 120;
                    cv.beginStroke(b, {500, 800, 1}, yel, TipTex{}); cv.moveStroke({1800, 800, 1}); cv.endStroke();
                    cv.addFolder();
                    cv.addLayer();
                    cv.active().name = "В папке";
                    cv.selectLayer((int)cv.layers.size() - 1);
                    cv.addLayer();
                    cv.active().name = "Сверху";
                    cv.moveLayer(-1);   // в папку сверху
                    cv.active().locked = true;
                    SDL_Log("layers: %d, folder depth ok=%d", (int)cv.layers.size(), cv.layers[cv.ai]->depth == 1);
                    cv.undo(); cv.redo();
                }
                if (ui == "kaleido") {   // калейдоскоп на 8 лучей: дуга и линия повторяются по кругу
                    app.cv.symRad = 8; app.cv.symKaleido = true; app.symRays = 8;
                    float ink[3] = {.15f, .25f, .6f}; setColor(ink);
                    Brush b = app.brushes[0]; b.size = 14;
                    app.cv.beginStroke(b, {1300, 700, 1}, app.color, TipTex{});
                    for (int i = 1; i <= 80; ++i) { float t = i / 80.f; app.cv.moveStroke({1300 + 350 * t, 700 - 200 * std::sin(t * 3.14159f), 1}); }
                    app.cv.endStroke();
                    line(0, 1350, 800, 1750, 800);
                    app.testViewMenu = true;
                }
                if (ui == "guides") {
                    app.grid = true; app.persp = 2; perspReset(); app.cv.symX = true;
                    app.perspSnap = true;
                }
                if (ui == "canvas") {
                    app.cv.resizeCanvas(3000, 1600, 300, 0);
                    app.cv.scaleImage(1500, 800);
                    app.cv.undo();
                    SDL_Log("canvas after undo: %dx%d", app.cv.w, app.cv.h);
                    fitView();
                }
                if (ui == "adjust") { app.cv.selectLayer(1); runAction("adjust"); app.cv.adj.hue = .35f; app.cv.adj.sat = .4f; app.cv.markAll(); }
                if (ui == "studio") { app.showStudio = true; }
                if (ui == "studioDyn") {   // подробная динамика: кисть с нажимом → размер, наклоном → сплющенность
                    selectBrush(0); Brush& tb = app.brushes[0]; tb.dyn = legacyDynamics(tb); tb.dyn.custom = true;
                    tb.dyn.l[DP_RATIO][DS_TILT] = {true, 1, .3f, 1, 1};
                    app.showStudio = true; app.testPop = "studioDyn";
                }
                if (ui == "studioPen") { selectBrush(0); app.brushes[0].stab = 6; app.brushes[0].stabMode = 1; app.showStudio = true; app.testPop = "studioPen"; }
                if (ui == "sprayStudio") { selectBrush(brushIdx("Листва")); app.showStudio = true; app.testPop = "studioShape"; }
                if (ui == "liq") {   // пластика на видеокарте: закрутить полосы
                    app.cv.selectLayer(1);
                    Brush pen; pen.size = 14; pen.hard = 1; pen.sp = .05f; pen.ps = false; pen.stab = 0;
                    float ink[3] = {0, 0, 0};
                    for (int y = 200; y < 1500; y += 60) { app.cv.beginStroke(pen, {100.f, (float)y, 1}, ink, TipTex{}); app.cv.moveStroke({2300.f, (float)y, 1}); app.cv.endStroke(); }
                    app.cv.liqBegin();
                    for (int i = 0; i < 10; ++i) app.cv.liqDab(1200, 800, 400, 3, .3f, 0, 0);
                    for (int i = 0; i < 10; ++i) app.cv.liqDab(500, 500, 250, 1, .05f, 0, 0);
                    app.cv.liqDab(1900, 1100, 250, 0, 1, 150, 0);
                    app.cv.liqEnd();
                }
                if (const char* doc = getenv("MOLBERT_DOC")) app.cv.openImageAsDoc(doc);   // своя картинка для проверки фильтров
                auto testLayer = [&] { if (!getenv("MOLBERT_DOC")) app.cv.selectLayer(2); };
                if (ui == "oldMask") {   // файл из версии с масками слоёв: маска должна впечататься в слой
                    const char* f = getenv("MOLBERT_LOAD");
                    SDL_Log("oldMask: load=%d", f && app.cv.loadProject(f) ? 1 : 0);
                }
                if (ui == "studio2") { app.cur = 1; app.showStudio = true; }
                if (ui == "adjustApply") { app.cv.selectLayer(1); app.cv.adj.hue = .35f; app.cv.adjPreview = true; app.cv.applyAdjust(); }
                if (ui == "ref") { refLoad("/tmp/star.png"); app.panelCollapsed["color"] = app.panelCollapsed["brushes"] = app.panelCollapsed["brush"] = true; }
                if (ui == "layersPanel") app.panelCollapsed["color"] = app.panelCollapsed["brushes"] = app.panelCollapsed["brush"] = true;
                if (ui == "library") runAction("library");
                if (ui == "brushHover") app.testPop = "brushhover";
                if (ui == "blur") { app.cv.selectLayer(2); runAction("blurLayer"); }
                if (ui == "sharpen") { testLayer(); runAction("sharpenLayer"); }
                if (ui == "noise") { testLayer(); runAction("noiseLayer"); }
                if (ui == "curves" || ui == "balance") {   // S-кривая и тёплый баланс с предпросмотром
                    testLayer(); runAction("adjust");
                    AdjP& a = app.cv.adj;
                    a.cn[0] = 4; a.cx[0][1] = .25f; a.cy[0][1] = .15f; a.cx[0][2] = .75f; a.cy[0][2] = .88f; a.cx[0][3] = 1; a.cy[0][3] = 1;
                    a.bal[0][2] = .6f; a.bal[2][0] = .5f; a.bal[2][2] = -.5f;
                    app.adjTabTest = ui == "curves" ? 1 : 2;
                }
                if (ui == "imgmenu") requestImageMenu();   // откроется внутри кадра интерфейса
                if (ui == "timelapse") {
                    for (int i = 0; i < 12; ++i) {
                        float c[3] = {i / 12.f, .3f, 1 - i / 12.f}; setColor(c);
                        line(0, 200 + i * 150.f, 200, 400 + i * 150.f, 1400);
                        int tw, th; auto px = app.cv.smallRGBA(960, tw, th);
                        std::vector<uint8_t> jpg; stbi_write_jpg_to_func(pngToVec, &jpg, tw, th, 4, px.data(), 82);
                        std::lock_guard<std::mutex> lk(app.cv.tlMx); app.cv.tl.push_back(jpg);
                    }
                    saveTimelapse(std::string(selftest) + ".avi");
                }
                if (ui == "recovery") {
                    Canvas::writeProject(*app.cv.snapshot(true), app.autoDir + "recovered.molbert");
                    app.recoveryPath = app.autoDir + "recovered.molbert"; app.recoveryDoc = "C:/Рисунки/кот.molbert";
                    app.showStart = true;
                }
                if (ui == "blend") {   // два пятна и смешивание по границе, как вручную
                    Canvas& cv = app.cv;
                    cv.selectLayer(1); cv.clearLayer();
                    cv.layers[2]->vis = false; cv.touched();
                    Brush b = app.brushes[0]; b.size = 420; b.stab = 0; b.hard = .9f;
                    float red[3] = {.9f, .15f, .15f}, blue[3] = {.15f, .3f, .95f};
                    cv.beginStroke(b, {800, 800, 1}, red, TipTex{}); cv.moveStroke({820, 810, 1}); cv.endStroke();
                    cv.beginStroke(b, {1150, 820, 1}, blue, TipTex{}); cv.moveStroke({1170, 800, 1}); cv.endStroke();
                    cv.beginStroke(b, {1500, 800, 1}, red, TipTex{}); cv.moveStroke({1520, 810, 1}); cv.endStroke();
                    int mi = brushIdx("Смешивание"), si = brushIdx("Палец");
                    auto zig = [&](int bi, float cx) {
                        selectBrush(bi); Brush mb = app.brushes[bi]; mb.stab = 0;
                        cv.beginStroke(mb, {cx - 110, 640, .8f}, app.color, TipTex{});
                        for (int i = 1; i <= 600; ++i) { float t = i / 600.f; cv.moveStroke({cx - 110 + 220 * (0.5f + 0.5f * std::sin(t * 6.28f * 6)), 640 + t * 320, .8f}); }
                        cv.endStroke();
                    };
                    zig(mi, 975);
                    zig(si, 1325);
                    selectBrush(mi);
                }
                if (ui == "pigment") {   // жёлтое и синее пятна; смешивание по границе, краской — жёлтым по синему
                    Canvas& cv = app.cv;
                    cv.selectLayer(1); cv.clearLayer();
                    cv.layers[2]->vis = false; cv.touched();
                    Brush b = app.brushes[0]; b.size = 420; b.stab = 0; b.hard = .9f; b.kind = K_NORMAL;
                    float yel[3] = {.98f, .85f, .1f}, blue[3] = {.1f, .3f, .9f}, red[3] = {.9f, .12f, .12f}, white[3] = {1, 1, 1};
                    cv.beginStroke(b, {600, 700, 1}, yel, TipTex{}); cv.moveStroke({620, 710, 1}); cv.endStroke();
                    cv.beginStroke(b, {950, 700, 1}, blue, TipTex{}); cv.moveStroke({970, 710, 1}); cv.endStroke();
                    cv.beginStroke(b, {1500, 700, 1}, red, TipTex{}); cv.moveStroke({1520, 710, 1}); cv.endStroke();
                    cv.beginStroke(b, {1850, 700, 1}, yel, TipTex{}); cv.moveStroke({1870, 710, 1}); cv.endStroke();
                    int mi = brushIdx("Палец"), pi = brushIdx("Палец");
                    selectBrush(mi); Brush mb = app.brushes[mi]; mb.stab = 0;
                    Uint64 tb0 = SDL_GetTicksNS();
                    cv.beginStroke(mb, {670, 540, .8f}, app.color, TipTex{});
                    for (int i = 1; i <= 600; ++i) { float t = i / 600.f; cv.moveStroke({670 + 220 * (0.5f + 0.5f * std::sin(t * 6.28f * 6)), 540 + t * 320, .8f}); }
                    cv.endStroke();
                    SDL_Log("blender stroke: %.0f ms", (SDL_GetTicksNS() - tb0) / 1e6);
                    cv.beginStroke(mb, {1570, 540, .8f}, app.color, TipTex{});
                    for (int i = 1; i <= 600; ++i) { float t = i / 600.f; cv.moveStroke({1570 + 220 * (0.5f + 0.5f * std::sin(t * 6.28f * 6)), 540 + t * 320, .8f}); }
                    cv.endStroke();
                    Brush pb = app.brushes[pi]; pb.stab = 0; pb.size = 60;
                    cv.beginStroke(pb, {500, 1150, 1}, yel, TipTex{}); for (int i = 1; i <= 100; ++i) cv.moveStroke({500 + i * 9.f, 1150, 1}); cv.endStroke();
                    cv.beginStroke(pb, {500, 1250, 1}, blue, TipTex{}); for (int i = 1; i <= 100; ++i) cv.moveStroke({500 + i * 9.f, 1250, 1}); cv.endStroke();
                    cv.beginStroke(pb, {700, 1050, 1}, yel, TipTex{}); for (int i = 1; i <= 50; ++i) cv.moveStroke({700, 1050 + i * 6.f, 1}); cv.endStroke();
                    cv.beginStroke(pb, {1500, 1080, 1}, white, TipTex{}); for (int i = 1; i <= 80; ++i) cv.moveStroke({1500 + i * 6.f, 1080, 1}); cv.endStroke();
                    cv.beginStroke(pb, {1500, 1180, 1}, red, TipTex{}); for (int i = 1; i <= 80; ++i) cv.moveStroke({1500 + i * 6.f, 1180, 1}); cv.endStroke();
                    cv.beginStroke(pb, {1700, 1000, 1}, white, TipTex{}); for (int i = 1; i <= 50; ++i) cv.moveStroke({1700, 1000 + i * 6.f, 1}); cv.endStroke();
                    selectBrush(pi);
                }
                if (ui == "gradient") {
                    app.cv.selectLayer(1);
                    bool ok = app.cv.filterBegin();
                    app.gradA[0] = 100; app.gradA[1] = 800; app.gradB[0] = 2300; app.gradB[1] = 800;
                    float red[3] = {.9f, .1f, .1f}; setColor(red);
                    gradUpdate(); app.cv.filterApply();
                    SDL_Log("gradient: begin=%d hist=%d", ok, (int)app.cv.hist.size());
                }
                if (ui == "brushes") {
                    size_t n0 = app.brushes.size();
                    bool ok = saveBrushes(std::string(selftest) + ".molbrush");
                    loadBrushes(std::string(selftest) + ".molbrush");
                    SDL_Log("brushes: saved=%d before=%d after=%d last=%s tip=%d", ok, (int)n0, (int)app.brushes.size(), app.brushes.back().name.c_str(), !app.brushes.back().tip.empty());
                }
                if (ui == "pixelPanel") { app.panelCollapsed["color"] = true; app.brushSet = "Линии"; selectBrush(brushIdx("Пиксель")); }
                if (ui == "pixel") {   // пиксель-арт: линия в 1 пиксель (pixel-perfect), круглое перо 3 px, сетка и курсор на 1000%
                    app.cv.selectLayer(1);
                    int pi = brushIdx("Пиксель"); selectBrush(pi);
                    Brush b = app.brushes[pi];
                    float ink[3] = {.1f, .1f, .15f}; setColor(ink);
                    app.cv.beginStroke(b, {100.3f, 100.6f, 1}, app.color, TipTex{});
                    for (int i = 1; i <= 120; ++i) app.cv.moveStroke({100.3f + i * .5f, 100.6f + 25 * std::sin(i * .05f), 1});
                    app.cv.endStroke();
                    b.size = 3; b.pxRound = true;
                    float red[3] = {.9f, .25f, .2f}; setColor(red);
                    app.cv.beginStroke(b, {100.5f, 140.5f, 1}, app.color, TipTex{});
                    for (int i = 1; i <= 60; ++i) app.cv.moveStroke({100.5f + i, 140.5f - i * .4f, 1});
                    app.cv.endStroke();
                    app.v.z = 10; app.v.r = 0; app.v.f = false;
                    float sx, sy; toScreen(130, 120, sx, sy); app.v.x += app.winW * .4f - sx; app.v.y += app.winH * .5f - sy;
                    app.hx = app.winW * .4f + 3; app.hy = app.winH * .5f + 3; app.hover = true;
                }
                if (ui == "drop" || ui == "dropOv") {   // перетаскивание: файлы, ссылки, картинка в ссылке, неподдерживаемое, палитра, папка
                    static std::string data = [] { size_t n = 0; void* d = SDL_LoadFile("/tmp/droptest/datauri.txt", &n); std::string r = d ? std::string((char*)d, n) : ""; SDL_free(d); return r; }();
                    static const char* files[] = {"/tmp/droptest/green.png", "/tmp/droptest/x.webp", "/tmp/droptest/pastel.gpl", "/tmp/droptest"};
                    static const char* fileUri = "file:///tmp/droptest/red%20file.jpg";
                    auto push = [](Uint32 t, const char* d, float x, float y) { SDL_Event ev{}; ev.type = t; ev.drop.windowID = SDL_GetWindowID(app.win); ev.drop.data = d; ev.drop.x = x; ev.drop.y = y; SDL_PushEvent(&ev); };
                    push(SDL_EVENT_DROP_BEGIN, nullptr, 0, 0);
                    push(SDL_EVENT_DROP_POSITION, nullptr, 500, 400);
                    if (ui == "drop") {
                        for (auto f : files) push(SDL_EVENT_DROP_FILE, f, 500, 400);
                        push(SDL_EVENT_DROP_TEXT, fileUri, 700, 300);
                        push(SDL_EVENT_DROP_TEXT, data.c_str(), 300, 600);
                        push(SDL_EVENT_DROP_COMPLETE, nullptr, 0, 0);
                    }
                }
                if (ui == "history") {   // несколько шагов, два отменены — видно и сделанное, и что можно вернуть
                    for (auto k : {"color", "brushes", "brush", "ref"}) app.panelCollapsed[k] = true;
                    float c1[3] = {.2f, .5f, .9f}; app.cv.nextLabel = "Заливка"; app.cv.fill(100, 100, c1, .1f, 0, 0, 1); app.cv.nextLabel.clear();
                    runAction("lNew"); runAction("lDup");
                    app.cv.undo();
                }
                if (ui == "fillGap") {   // круг с разрывом 8 px: без «зазоров» заливка вытекает, с ними — только внутри; рядом — заливка лассо
                    app.cv.selectLayer(1);
                    float ink[3] = {.1f, .1f, .12f}; setColor(ink);
                    Brush b = app.brushes[0]; b.size = 6; b.ps = false; b.minSize = 1; b.stab = 0;
                    app.cv.beginStroke(b, {1200 + 300.f, 800, 1}, app.color, TipTex{});
                    for (int i = 1; i <= 357; ++i) { float a = i * 3.14159f / 180; app.cv.moveStroke({1200 + 300 * std::cos(a), 800 + 300 * std::sin(a), 1}); }
                    app.cv.endStroke();
                    float red[3] = {.9f, .3f, .2f};
                    long leak = app.cv.fill(1200, 800, red, .12f, 0, 1, 1, 0); app.cv.undo();
                    long tight = app.cv.fill(1200, 800, red, .12f, 0, 1, 1, 6);
                    std::vector<float> poly = {200, 200, 600, 220, 520, 600, 250, 450};
                    float blue[3] = {.2f, .4f, .9f};
                    long lasso = app.cv.fillPoly(poly, blue, 1);
                    SDL_Log("fillGap: leak=%ld tight=%ld lasso=%ld", leak, tight, lasso);
                }
                if (ui == "vectorBig") {   // начало линии на холсте 8000×8000 не должно ждать копирования слоя
                    Canvas& cv = app.cv;
                    cv.newDoc(8000, 8000); cv.addVectorLayer();
                    Brush b = app.brushes[0]; b.size = 20; b.erase = false; b.kind = K_NORMAL; b.pixel = false; b.stab = 0;
                    cv.update(); glFinish();
                    double t0 = now();
                    cv.beginStroke(b, {4000, 4000, 1}, app.color, TipTex{});
                    glFinish();
                    double t1 = now();
                    for (int i = 1; i <= 200; ++i) cv.moveStroke({4000.f + i * 15, 4000.f + i * 5, 1});
                    glFinish();
                    double t2 = now();
                    cv.endStroke(); glFinish();
                    SDL_Log("vectorBig: begin %.1f ms, 200 moves %.1f ms, end %.1f ms, strokes=%zu", (t1 - t0) * 1000, (t2 - t1) * 1000, (now() - t2) * 1000, cv.active().vs.size());
                }
                if (ui == "vector") {   // векторный слой: три линии, ластик до пересечения, сдвиг, толщина, отмена, файл
                    Canvas& cv = app.cv;
                    cv.addVectorLayer();
                    float ink[3] = {.1f, .1f, .12f}; setColor(ink);
                    Brush b = app.brushes[0]; b.size = 14; b.ps = true; b.minSize = .3f; b.stab = 0; b.erase = false; b.kind = K_NORMAL; b.pixel = false; b.hard = .9f;
                    auto stroke = [&](float x0, float y0, float x1, float y1) {
                        cv.beginStroke(b, {x0, y0, .3f}, app.color, TipTex{});
                        for (int i = 1; i <= 40; ++i) { float t = i / 40.f; cv.moveStroke({x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, .3f + .7f * std::sin(t * 3.14159f)}); }
                        cv.endStroke();
                    };
                    stroke(400, 600, 2000, 600);
                    stroke(900, 300, 900, 1000);
                    stroke(1500, 300, 1500, 1000);
                    size_t n0 = cv.active().vs.size(), pts0 = cv.active().vs[0].pts.size();
                    cv.symX = true; stroke(300, 1300, 800, 1400); cv.symX = false;
                    size_t nSym = cv.active().vs.size() - n0;
                    cv.undo();
                    Brush e = b; e.erase = true; e.size = 20;
                    cv.beginStroke(e, {1200, 560, 1}, app.color, TipTex{}); cv.moveStroke({1200, 640, 1}); cv.endStroke();
                    size_t n1 = cv.active().vs.size();
                    float l0x1 = n1 > 2 ? cv.active().vs[0].pts.back().x : -1;   // левый кусок кончается на 900 (пересечение)
                    std::vector<uint8_t> mid = cv.exportRGBA();
                    int midA = mid[(size_t(600) * cv.w + 1200) * 4 + 3], keepA = mid[(size_t(600) * cv.w + 700) * 4 + 3];
                    app.vecSel = {1}; app.vecSelLayer = cv.active().id;
                    vecEditSel("Сдвиг линий", [](VStroke& s, const VStroke&) { for (auto& q : s.pts) q.x += 100; });
                    vecWidthLive(2.f, false); vecWidthLive(2.f, true);
                    float r2 = cv.active().vs[1].pts[20 < cv.active().vs[1].pts.size() ? 1 : 0].r;
                    cv.saveProject("/tmp/vec_test.molbert");
                    int undoOk = 0;
                    cv.undo(); cv.undo(); cv.undo();
                    undoOk = cv.active().vs.size() == n0;
                    cv.redo(); cv.redo(); cv.redo();
                    bool loaded = cv.loadProject("/tmp/vec_test.molbert");
                    int vecL = -1; for (int i = 0; i < (int)cv.layers.size(); ++i) if (cv.layers[i]->vec) vecL = i;
                    SDL_Log("vector: sym=%zu n0=%zu pts0=%zu afterErase=%zu leftEnd=%.1f midA=%d keepA=%d r=%.2f undoOk=%d loaded=%d vecLayer=%d strokes=%zu",
                            nSym, n0, pts0, n1, l0x1, midA, keepA, r2, undoOk, loaded, vecL, vecL >= 0 ? cv.layers[vecL]->vs.size() : 0);
                    if (vecL >= 0) { cv.selectLayer(vecL); app.tool = "vecEdit"; app.vecSel = {0, 2}; app.vecSelLayer = cv.active().id; }
                    if (getenv("MOLBERT_MENU")) app.panelCollapsed["color"] = app.panelCollapsed["brushes"] = true;
                }
                if (ui == "gradMap" || ui == "gradMapApply") {
                    app.cv.selectLayer(1);
                    runAction("gradMap");
                }
                if (ui == "floatPanels") { app.panelFloat["layers"] = {90, 110}; app.panelFloat["history"] = {420, 110}; app.layouts.push_back({"Работа", layoutString()}); app.testViewMenu = getenv("MOLBERT_MENU") != nullptr; }
                if (ui == "viewMenu") { app.grid = true; app.persp = 2; perspReset(); app.cv.symRad = 8; app.testViewMenu = true; }
                if (ui == "tbEdit") app.testPop = "tbedit";
                if (ui == "flipY" || ui == "flipXY") {   // отражение вида: верх холста уходит вниз (и вправо при ↔)
                    float ax, ay, bx, by;
                    docToScreen(0, 0, ax, ay); docToScreen((float)app.cv.w, (float)app.cv.h, bx, by);
                    SDL_Log("flip before: top-left %.0f,%.0f bottom-right %.0f,%.0f", ax, ay, bx, by);
                    runAction("flipY"); if (ui == "flipXY") runAction("flip");
                    docToScreen(0, 0, ax, ay); docToScreen((float)app.cv.w, (float)app.cv.h, bx, by);
                    float qx, qy; screenToDoc(ax, ay, qx, qy);
                    SDL_Log("flip after: top-left %.0f,%.0f bottom-right %.0f,%.0f back %.1f,%.1f", ax, ay, bx, by, qx, qy);
                }
                if (ui == "spray") {   // разброс у штампов: «Листва» зелёным, «Звёзды» жёлтым, «Листья» без разброса для сравнения
                    auto strokeWith = [&](const char* name, float y, const float* c, bool spray) {
                        int bi = brushIdx(name);
                        selectBrush(bi); setColor(c);
                        Brush b = app.brushes[bi]; b.spray = spray;
                        app.cv.beginStroke(b, {200, y, .8f}, app.color, tipTexture(b.tip));
                        for (int i = 1; i <= 60; ++i) app.cv.moveStroke({200 + i * 30.f, y + std::sin(i * .2f) * 40, .8f});
                        app.cv.endStroke();
                    };
                    float green[3] = {.25f, .55f, .2f}, yellow[3] = {.95f, .75f, .15f};
                    strokeWith("Листва", 350, green, true);
                    strokeWith("Звёзды", 800, yellow, true);
                    strokeWith("Листья", 1250, green, false);
                    SDL_Log("spray: Листва spray=%d count=%d", app.brushes[brushIdx("Листва")].spray, app.brushes[brushIdx("Листва")].sprCount);
                }
                if (ui == "mixer") { void mixerTest(); mixerTest(); app.panelCollapsed["mixer"] = false; app.panelCollapsed["brushes"] = app.panelCollapsed["brush"] = true; }
                if (ui == "popPal" || ui == "popNewBrush" || ui == "popBrush") app.testPop = ui == "popPal" ? "pal" : ui == "popNewBrush" ? "newbrush" : "brushctx";
                if (ui == "nav" || ui == "navOwn") { navOpen(); navSetModeForTest(ui == "nav" ? 0 : 1, ui == "navOwn"); app.v.z *= 2.5f; }
                if (ui == "radialAll") {   // все действия сразу — проверить значки
                    app.radialItems = {"fit", "flip", "flipY", "rot0", "zoomIn", "zoomOut", "lUp", "open", "save", "import", "bigger", "opMore"};
                    openRadial(app.winW * .45f, app.winH * .5f); app.radial.hover = 2;
                }
            }
            if (profN && frame > 3 && frame < 8 + profN) { app.uiAnimating = true; if (frame == 8) profT0 = now(); }
            if (profN && frame == 8 + profN) SDL_Log("prof: ui %.2f ms, gl %.2f ms, nav %.2f ms, frame %.2f ms (%d кадров)", profUi / profK * 1000, profGl / profK * 1000, profNav / profK * 1000, (now() - profT0) / profK * 1000, profK);
            if (frame == 7 && std::string(getenv("MOLBERT_UI") ? getenv("MOLBERT_UI") : "") == "gradMapApply") { app.cv.nextLabel = "Карта градиента"; app.cv.applyAdjust(); app.cv.nextLabel.clear(); app.showGradMap = false; }
            if (frame == 8 + profN) {
                std::vector<uint8_t> px(size_t(fbw) * fbh * 4);
                glReadPixels(0, 0, fbw, fbh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                stbi_flip_vertically_on_write(1);
                stbi_write_png(selftest, fbw, fbh, 4, px.data(), fbw * 4);
                if (int bi = checkIcons()) SDL_Log("selftest: %d icons failed", bi);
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
        // Задержка ввода: драйвер копит до 3 готовых кадров, и линия отстаёт от пера на 50 мс и больше.
        // Ждём, пока кадр уйдёт на экран, — в очереди не больше одного кадра. На слабой видеокарте не ждём.
        if (!app.perfMode) glFinish();
        {   // замер частоты кадров — только пока кадры идут подряд
            static double t0 = 0, last = 0; static int n = 0;
            double t = now();
            if (t - last > .25) { t0 = t; n = 0; }
            else if (++n >= 20) { app.fps = n / float(t - t0); app.frameMs = 1000.f / std::max(1.f, app.fps); t0 = t; n = 0; }
            last = t;
        }
        double pn0 = now();
        if (selftest && frame == 8 + profN && navIsOpen()) {   // самопроверка навигатора: его кадр рядом со снимком
            std::vector<uint8_t> np; int nw = 0, nh = 0;
            navFrame(&np, &nw, &nh);
            stbi_write_png((std::string(selftest) + ".nav.png").c_str(), nw, nh, 4, np.data(), nw * 4);   // уже сверху вниз
        } else navFrame();
        if (profN && navIsOpen()) { glFinish(); if (frame > 8 && frame <= 8 + profN) profNav += now() - pn0; }
        updateTitle();
        busy--;
        if (now() - lastSave > 30) { saveSettings(); lastSave = now(); }
        flushSettings();
    }
    navClose(false);   // место окна навигатора запомнится, откроется при следующем запуске
    saveSettingsNow();
    for (int i = 0; i < 400 && g_workers > 0; ++i) SDL_Delay(50);   // дописать фоновые файлы
    removeAutosave();   // обычный выход: восстанавливать нечего
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(app.win);
    SDL_Quit();
    return 0;
}
