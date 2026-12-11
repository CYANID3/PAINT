#pragma once
// Холст: слои на GPU, движок кисти, композитинг, история, файлы.
#include "gl.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct Tex { GLuint tex = 0, fbo = 0; int w = 0, h = 0; bool mip = false; };

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int w() const { return x1 - x0; }
    int h() const { return y1 - y0; }
};

enum BlendMode { B_NORMAL, B_MULTIPLY, B_SCREEN, B_OVERLAY, B_SOFT, B_DODGE, B_BURN, B_LUM, B_COUNT };
extern const char* kBlendNames[B_COUNT];

static const int kThumbW = 96, kThumbH = 64;

struct Layer {
    int id = 0;
    std::string name;
    Tex t, thumb;
    bool vis = true;
    float op = 1.f;
    int blend = B_NORMAL;
};
using LayerP = std::shared_ptr<Layer>;

struct Brush {
    std::string name = "Кисть";
    float size = 10, op = 1, flow = 1, hard = .8f, sp = .08f;
    int stab = 0;
    bool ps = true, po = false, erase = false;
    std::string tip;   // имя файла формы в папке настроек; пусто = круг
    float angle = 0;     // поворот отпечатка, градусы
    float jitter = 0;    // случайный поворот, 0..1 (1 = ±180°)
    float scatter = 0;   // рассеивание, доли размера
    bool follow = false; // поворачивать по направлению линии
    bool keep = false;   // штамп: цвета картинки вместо цвета кисти
    bool single = false; // один отпечаток за нажатие
};

struct TipTex { GLuint mask = 0, color = 0; };

struct FRect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool set = false;
    void add(float a0, float b0, float a1, float b1) {
        if (!set) { x0 = a0; y0 = b0; x1 = a1; y1 = b1; set = true; return; }
        if (a0 < x0) x0 = a0; if (b0 < y0) y0 = b0; if (a1 > x1) x1 = a1; if (b1 > y1) y1 = b1;
    }
};

struct Pt { float x, y, p; };
struct Dab { float x, y, s, a, r; };

struct UndoE {
    enum { PX, ADD, DEL, MOVE, GROUP } t = PX;
    int id = 0;
    Rect r;
    std::vector<uint8_t> b, a;
    LayerP L;
    int i = 0, from = 0, to = 0;
    std::vector<UndoE> items;
    size_t bytes() const;
};

struct Canvas {
    int w = 0, h = 0, maxTex = 8192;
    std::vector<LayerP> layers;
    int ai = 0, uid = 0, layerN = 1;
    bool modified = false;

    bool init();
    void newDoc(int w, int h, bool whiteBg = true);

    // кисть
    bool drawing = false;
    void beginStroke(const Brush& b, Pt p, const float col[3], TipTex tip);
    void moveStroke(Pt raw);
    void endStroke();
    void cancelStroke();

    // слои
    Layer& active() { return *layers[ai]; }
    LayerP makeLayer(const std::string& name, bool white = false);
    void putPixels(Layer& L, const Rect& r, const std::vector<uint8_t>& premulRGBA) { write(L.t, r, premulRGBA); thumbsDirty = true; }
    void addLayer(LayerP L = nullptr);
    void duplicateLayer();
    void deleteLayer();
    void moveLayer(int d);
    void mergeDown();
    void clearLayer();
    void selectLayer(int i) { if (i >= 0 && i < (int)layers.size() && i != ai) { ai = i; markAll(); } }
    void markAll() { fullDirty = true; }
    void touched() { markAll(); modified = true; }

    // история
    std::vector<UndoE> hist, redoS;
    void undo();
    void redo();

    // вывод
    void update();  // композит, если что-то изменилось
    void drawView(const float m[9], int fbw, int fbh, float zoom, bool dark);
    bool pick(float x, float y, float rgb[3]);
    // Заливка: tol 0..1 — допуск по цвету, all — смотреть на все видимые слои, grow — расширить край на N px.
    // Возвращает число залитых пикселей.
    long fill(float x, float y, const float rgb[3], float tol, bool all, int grow, float opacity);
    GLuint thumb(const Layer& L) const { return L.thumb.tex; }

    // файлы
    std::vector<uint8_t> exportRGBA();   // обычный (не premultiplied) RGBA
    bool savePNG(const std::string& path);
    bool saveImage(const std::string& path, int fmt, int quality, bool whiteBg);   // 0 png, 1 jpg, 2 bmp, 3 tga, 4 psd
    bool saveProject(const std::string& path);
    bool loadProject(const std::string& path);
    bool importImage(const std::string& path);   // как новый слой
    bool openImageAsDoc(const std::string& path);

private:
    Tex stroke, below, comp, scratch[2];
    GLuint progThumb = 0, progDab = 0, progLayer = 0, progCommit = 0, progView = 0, progCopy = 0;
    GLuint vaoQuad = 0, vboQuad = 0, vaoDab = 0, vboDab = 0;
    bool fullDirty = true, thumbsDirty = true;
    FRect dirty;

    // состояние мазка
    Brush sb;
    bool serase = false;
    float scol[3] = {0, 0, 0};
    TipTex stip;
    float dir = 0;
    uint32_t rng = 0x9E3779B9u;
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / float(0xFFFFFF); }
    Pt last{}, sm{}, raw{};
    float acc = 0;
    FRect box;
    std::vector<Dab> pending;

    void dab(float x, float y, float pr);
    void seg(Pt to);
    void flushDabs();
    void compose(int lo, int hi, Tex& dst, const Rect& r);
    void composeTop(const Rect& r);
    Rect clampR(const FRect& f) const;
    void layerPass(const Tex* back, const Layer& L, Tex& dst, bool withStroke);
    void copyPass(const Tex& src, Tex& dst);
    std::vector<uint8_t> read(const Tex& t, const Rect& r);
    void write(Tex& t, const Rect& r, const std::vector<uint8_t>& px);
    void push(UndoE&& e);
    void apply(const UndoE& e, bool undo);
    void insLayer(LayerP L, int i);
    void rmLayer(const LayerP& L);
    LayerP byId(int id);
    void freeAll();
};

Tex makeTex(int w, int h, bool mip, const void* rgba = nullptr);
void freeTex(Tex& t);
GLuint makeProgram(const char* vs, const char* fs);
