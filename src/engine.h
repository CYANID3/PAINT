#pragma once
// Холст: слои и папки на GPU, движок кисти, выделение, композитинг, история, файлы.
#include "gl.h"
#include "brush_dyn.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <string>
#include <vector>

struct Tex { GLuint tex = 0, fbo = 0; int w = 0, h = 0; bool mip = false; };

// Буфер без обнуления при выделении: большой холст не «прогревается» нулями, страницы памяти берутся по мере записи.
template <class T> struct RawBuf {
    std::unique_ptr<T[]> p; size_t n = 0;
    void resize(size_t k) { if (k != n) { p.reset(k ? new T[k] : nullptr); n = k; } }
    T& operator[](size_t i) { return p[i]; }
    const T& operator[](size_t i) const { return p[i]; }
    const T* data() const { return p.get(); }
    size_t size() const { return n; }
};

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int w() const { return x1 - x0; }
    int h() const { return y1 - y0; }
};

enum BlendMode { B_NORMAL, B_MULTIPLY, B_SCREEN, B_OVERLAY, B_SOFT, B_DODGE, B_BURN, B_LUM, B_COUNT };
extern const char* kBlendNames[B_COUNT];

static const int kThumbW = 96, kThumbH = 64;

// Линия векторного слоя: точки с радиусом (толщина с нажимом), цвет, непрозрачность, жёсткость края.
struct VPt { float x, y, r; };
struct VStroke { std::vector<VPt> pts; float col[3] = {0, 0, 0}; float op = 1, hard = .9f; };

struct Layer {
    int id = 0;
    std::string name;
    Tex t, thumb;          // у папки t — её содержимое, собранное из вложенных слоёв
    bool vis = true;
    float op = 1.f;
    int blend = B_NORMAL;
    bool lockA = false;    // закрепить прозрачность: краска ложится только на уже нарисованное
    bool clip = false;     // обтравочная маска: виден только там, где есть слой ниже
    bool locked = false;   // слой закрыт от изменений
    bool folder = false, open = true;
    int depth = 0;         // уровень вложенности в папки
    bool vec = false;      // векторный слой: рисунок собирается из линий vs (их можно двигать, менять толщину, стирать до пересечения)
    std::vector<VStroke> vs;
};
using LayerP = std::shared_ptr<Layer>;

enum BrushKind { K_NORMAL, K_MIX, K_SMUDGE, K_BLUR, K_PAINT, K_SELPEN, K_SELERASE, K_COUNT };

struct Brush {
    std::string name = "Кисть";
    float size = 10, op = 1, flow = 1, hard = .8f, sp = .08f;
    int stab = 0;
    int stabMode = 0;    // 0 — плавное догоняние (по времени), 1 — «верёвка»: линия стоит, пока перо не отойдёт на длину верёвки
    int pstab = -1;      // сглаживание нажима 0..15; -1 — как раньше: половина сглаживания линии
    bool ps = true, po = false, erase = false;
    std::string tip;   // имя файла формы в папке настроек; пусто = круг
    float angle = 0;     // поворот отпечатка, градусы
    bool flipX = false, flipY = false;   // отражение формы отпечатка
    float jitter = 0;    // случайный поворот, 0..1 (1 = ±180°)
    float scatter = 0;   // рассеивание, доли размера
    bool spray = false;  // разброс: поворот, рассеивание, размер, оттенок — у каждого отпечатка свои (иначе отпечатки одинаковые)
    int sprCount = 1;    // разброс: отпечатков за шаг
    float sprSize = 0;   // разброс размера, 0..1
    float sprHue = 0;    // разброс оттенка, 0..1 (1 = ±90°)
    float sprVal = 0;    // разброс яркости, 0..1
    bool follow = false; // поворачивать по направлению линии
    bool keep = false;   // штамп: цвета картинки вместо цвета кисти
    bool single = false; // один отпечаток за нажатие
    int kind = K_NORMAL; // смешивающая кисть, палец, размытие
    float mix = .5f;     // смешивание: доля своей краски; палец и размытие: сила
    float persist = .6f; // как долго кисть «помнит» подхваченный цвет
    std::string key;     // своя клавиша кисти
    std::string set = "Основные";   // набор (вкладка)
    bool pigment = true; // смешивать как настоящие краски (синий + жёлтый = зелёный)
    float minSize = 0;   // размер при самом слабом нажиме, доля (0 — до точки, 1 — нажим не влияет)
    float ratio = 1;     // сплющенность отпечатка: 1 — круг, 0.2 — плоское перо (стамеска)
    float pcurve = 1;    // своя кривая нажима: <1 — мягче (легко нажать сильно), >1 — жёстче
    float speedSize = 0; // скорость: >0 — быстрый штрих тоньше (тушь), <0 — толще
    float grain = 0;     // зерно бумаги в мазке: 0 — гладко, 1 — сильно
    float grainScale = 1;
    bool pixel = false;  // пиксель-арт: чёткие квадратные пиксели без сглаживания, по сетке
    bool pxRound = false; // пиксельное перо: круг из пикселей вместо квадрата
    // Текстура в каждом отпечатке: узор привязан к холсту (не «едет» за кистью) и вычитает или умножает плотность.
    std::string tex;     // файл узора в Brushes/Patterns; пусто — нет
    float texScale = 1, texDepth = 1, texBright = 0, texContrast = 1;
    bool texInvert = false;
    int texMode = 0;     // 0 — умножение, 1 — вычитание
    // Двойная кисть: вторая форма ставит свои отпечатки по тому же пути (свой размер, интервал, разброс),
    // и её мазок маскирует основной при сведении — режимом наложения (как Dual Brush в Photoshop, маскирующая кисть в Krita).
    std::string dualTip;   // форма в Shapes; пусто — круг
    bool dual = false;
    float dualSize = .5f;  // доля размера основной кисти
    float dualSp = .25f, dualScatter = 0;
    int dualCount = 1, dualMode = 0;   // режимы — как у текстуры (blendA): 0 умножение, 1 вычитание, 2 затемнение основы…
    // Влажные края: внутри мазка краска тоньше, по краю копится пигмент (как в акварели).
    bool wet = false;
    float wetAmount = .5f;
    Dynamics dyn;        // подробная динамика (dyn.custom); иначе она выводится из простых настроек выше — legacyDynamics()
    std::string unsupported;   // что из исходного файла кисти движок пока не умеет (показывается в редакторе кисти)
};

// Простые настройки кисти (нажим → толщина и плотность, скорость, по направлению, разброс) как связи динамики.
// Так старые и стандартные кисти рисуют ровно как раньше, а подробный редактор начинает с того же.
Dynamics legacyDynamics(const Brush& b);

struct TipTex { GLuint mask = 0, color = 0; int w = 0, h = 0; };

// Серая картинка с уровнями детализации — для кистей, которые считаются на процессоре (смешивание, палец, размытие):
// форма отпечатка и узор текстуры читаются так же, как в шейдере.
struct GrayMip {
    std::vector<std::vector<uint8_t>> lv; std::vector<int> lw, lh;
    void build(std::vector<uint8_t> base, int w, int h);
    // u, v — доли размера; tpp — сколько точек картинки приходится на пиксель холста (выбор уровня); wrap — узор повторяется
    float sample(float u, float v, float tpp, bool wrap) const;
    int w() const { return lw.empty() ? 0 : lw[0]; }
    int h() const { return lh.empty() ? 0 : lh[0]; }
};   // mask — один канал (R8, читается как белый с альфой), с уровнями детализации

struct FRect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool set = false;
    void add(float a0, float b0, float a1, float b1) {
        if (!set) { x0 = a0; y0 = b0; x1 = a1; y1 = b1; set = true; return; }
        x0 = std::min(x0, a0); y0 = std::min(y0, b0); x1 = std::max(x1, a1); y1 = std::max(y1, b1);
    }
};

struct Pt { float x, y, p; };
struct Dab { float x, y, s, a, r, cr, cg, cb, h, q, t; };   // cr..cb — цвет (у штампа «в своих цветах» — множитель яркости); h — жёсткость, q — сплющенность

// Коррекция цвета слоя.
struct AdjP {
    float hue = 0, sat = 0, light = 0, contrast = 0;   // оттенок −0.5..0.5 оборота, остальное −1..1
    float black = 0, white = 1, gamma = 1;             // уровни
    bool invert = false;
    // Кривые: 0 — общая, 1–3 — R, G, B. Точки по возрастанию x, концы на x = 0 и x = 1.
    enum { kMaxPts = 12 };
    float cx[4][kMaxPts] = {}, cy[4][kMaxPts] = {};
    int cn[4] = {2, 2, 2, 2};
    float bal[3][3] = {};   // цветовой баланс: тени / средние / света × (голубой–красный, пурпурный–зелёный, жёлтый–синий), −1..1
    AdjP() { for (int c = 0; c < 4; ++c) { cx[c][1] = cy[c][1] = 1; } }
    bool curvesId() const {
        for (int c = 0; c < 4; ++c) for (int i = 0; i < cn[c]; ++i) if (std::fabs(cx[c][i] - cy[c][i]) > 1e-4f) return false;
        return true;
    }
    bool balId() const { for (auto& t : bal) for (float v : t) if (v != 0) return false; return true; }
    bool lutId() const { return curvesId() && balId(); }
    // Карта градиента: яркость пикселя → цвет с полосы (точки по возрастанию pos)
    enum { kMaxStops = 16 };
    bool gm = false, gmRev = false;
    int gn = 0;
    float gpos[kMaxStops] = {}, gcol[kMaxStops][3] = {};
    float gmAmt = 1;
    void gmColor(float t, float out[3]) const;   // цвет полосы в точке t (0..1)
    bool identity() const { return hue == 0 && sat == 0 && light == 0 && contrast == 0 && black == 0 && white == 1 && gamma == 1 && !invert && lutId() && !gm; }
};
float curveEval(const float* xs, const float* ys, int n, float x);   // монотонная кубическая кривая через точки

struct UndoE {
    enum { PX, ADD, DEL, MOVE, GROUP, ORDER, RESIZE, VEC } t = PX;
    int id = 0;
    Rect r;
    std::vector<uint8_t> b, a;
    LayerP L;
    int i = 0, from = 0, to = 0;
    std::vector<UndoE> items;
    std::vector<std::pair<LayerP, int>> ob, oa;   // порядок слоёв и уровни: до / после
    int aib = 0, aia = 0;
    mutable std::vector<std::pair<int, Tex>> texs; // RESIZE: текстуры слоёв другого размера
    mutable int w0 = 0, h0 = 0;
    std::vector<VStroke> vb, va;   // VEC: линии до / после (r — область перерисовки, пусто = весь слой)
    bool vecB = true, vecA = true; // VEC: был ли слой векторным до / после (растеризация)
    std::string label;   // для списка истории: «Кисть», «Заливка», «Новый слой»…
    size_t bytes() const;
};

// Снимок проекта для записи в файл (в том числе в фоне — без обращений к GPU).
struct ProjectSnap {
    int w = 0, h = 0, ai = 0;
    struct L { std::string name; bool vis; float op; int blend; uint8_t flags, depth; std::vector<uint8_t> px; bool vec = false; std::vector<VStroke> vs; };
    std::vector<L> layers;
    std::vector<std::vector<uint8_t>> tl;
};

struct Canvas {
    int w = 0, h = 0, maxTex = 8192;
    std::vector<LayerP> layers;
    int ai = 0, uid = 0, layerN = 1, folderN = 0;
    bool modified = false;
    int editCount = 0;   // растёт при каждом изменении (для таймлапса)

    bool init();
    void newDoc(int w, int h, bool whiteBg = true);

    // кисть
    bool drawing = false;
    void beginStroke(const Brush& b, Pt p, const float col[3], TipTex tip);
    void moveStroke(Pt raw);
    void strokeLine(Pt a, Pt b);   // заменить текущий мазок прямой линией
    void strokePath(const std::vector<Pt>& pts);   // заменить текущий мазок ломаной (ровные фигуры)
    bool selStroke = false;        // кисть рисует выделение, а не краску
    bool selFillInside = true;
    bool selHatch = true;          // штриховать холст вне выделения     // кисть выделения: замкнутый контур выделяет и всё внутри
    void selFillHoles(const Rect& r);
    void selGrow(float r);      // r > 0 — расширить, r < 0 — сузить (в пикселях, с гладким краем)
    void selFeather(float r);   // растушевать край
    void endStroke();
    void cancelStroke();
    bool symX = false, symY = false;   // симметрия: зеркало по вертикальной / горизонтальной оси
    float symCx = 0, symCy = 0;
    bool crisp = false;        // чёткий масштаб: пиксели без размытия уже со 100%
    bool pxPerfect = true;     // пиксель-арт: убирать «двойные» пиксели на углах линии
    int symRad = 0;            // радиальная симметрия: число лучей (3–12), 0 — выключена
    bool symKaleido = true;    // калейдоскоп: в каждом луче ещё и зеркальная копия
    bool symOn() const { return symX || symY || symRad > 0; }

    // слои
    Layer& active() { return *layers[ai]; }
    bool canPaint(std::string* why = nullptr, bool vecOk = false);   // можно ли рисовать на активном слое (vecOk — действие умеет работать с векторным)
    LayerP makeLayer(const std::string& name, bool white = false);
    void addLayer(LayerP L = nullptr);
    void addFolder();            // папка с активным слоем внутри
    void duplicateLayer();
    void deleteLayer();
    void moveLayer(int d);       // вверх/вниз с входом в папки и выходом из них
    void moveBlockTo(int target, int where);   // перетаскивание: 0 — над target, 1 — под ним, 2 — внутрь папки
    void outOfFolder();
    void mergeDown();
    void clearLayer();           // с выделением — только выделенное
    void flipLayer(bool horiz);
    void selectLayer(int i) { if (i >= 0 && i < (int)layers.size() && i != ai) { ai = i; markAll(); } }
    void markAll() { fullDirty = true; }
    void touched() { markAll(); modified = true; ++editCount; }
    bool hiddenByParent(int i) const;   // скрыт ли слой из-за свёрнутой/скрытой папки
    int parentOf(int i) const;
    int blockStart(int i) const;        // нижний индекс блока (папка вместе с содержимым)

    // выделение: маска w×h (0..255), пусто — выделения нет
    std::vector<uint8_t> sel;
    Rect selBox;
    std::vector<float> selEdges;   // отрезки границы x0,y0,x1,y1 в координатах холста
    bool hasSel() const { return !sel.empty(); }
    void selShape(const std::vector<float>& xy, int mode);   // многоугольник; mode 0 заменить, 1 добавить, 2 вычесть
    void selRect(float x0, float y0, float x1, float y1, int mode, bool ellipse);
    long selWand(float x, float y, float tol, bool all, int mode);
    void selAll();
    void selNone();
    void selInvert();
    std::vector<uint8_t> copySel(Rect& r);   // обычный RGBA активного слоя под выделением (или весь слой)

    // пиксели
    std::vector<uint8_t> read(const Tex& t, const Rect& r);
    void write(Tex& t, const Rect& r, const std::vector<uint8_t>& px);
    void putPixels(Layer& L, const Rect& r, const std::vector<uint8_t>& premulRGBA) { write(L.t, r, premulRGBA); thumbsDirty = true; }
    void pushPixels(Layer& L, const Rect& r, std::vector<uint8_t>&& before, std::vector<uint8_t>&& after);
    Rect contentBox(const Layer& L);

    // изображение
    void resizeCanvas(int nw, int nh, int ox, int oy);   // ox, oy — где окажется старый левый верхний угол
    void scaleImage(int nw, int nh);
    bool cropToSel();

    // фильтры с предпросмотром (размытие слоя)
    bool filterBegin();
    void blurPreview(float radius);
    void sharpenPreview(float radius, float amount);   // нерезкая маска: радиус в px, сила 0..3
    void noisePreview(float amount, bool mono);        // шум: сила 0..1, mono — без цветных крапинок
    void filterApply();
    void filterCancel();
    bool filtering() const { return fltId != 0; }
    struct GradP { float x0, y0, x1, y1; int mode; float c1[4], c2[4]; float op; };   // mode: 0 линейный, 1 круговой, 2 зеркальный
    void gradPreview(const GradP& g);
    // Пластика: поле смещений поверх снимка слоя на время мазка; рисунок пересэмплируется из снимка — без мыла.
    bool liqBegin();
    void liqDab(float cx, float cy, float r, int mode, float k, float dx, float dy);   // 0 сдвиг, 1 раздуть, 2 сжать, 3 закрутить (k<0 — в другую сторону)
    void liqFlush();
    float dabSize(float pr) const;   // размер отпечатка с учётом нажима, кривой и скорости
    float speedN = 0;                // скорость пера, 0..1 (сглаженная)
    float bgColor[3] = {1, 1, 1};    // фоновый цвет — для динамики «К фоновому цвету» (задаёт ввод)
    struct PenState { float tiltX = 0, tiltY = 0, rot = 0; bool hasTilt = false, hasRot = false; } pen;   // наклон (°) и поворот (°) пера сейчас — задаёт ввод
    uint64_t lastMoveMs = 0;         // (не используется — время берётся из событий)
    double evMs = -1;                // время события пера/мыши, мс (часы SDL); < 0 — текущее время
    double lastT = 0;                // время предыдущей точки мазка
    float viewScale = 1;             // масштаб вида: длина «верёвки» задаётся в точках экрана
    void stabStep(float dt);         // сглаживание: позиция и нажим — независимо
    void stabTick(double nowMs);     // перо стоит: линия плавно догоняет его без новых событий
    float speedOverride = -1;        // превью: постоянная «средняя» скорость   // накопленное за кадр — на текстуру слоя
    void liqEnd();
    void liqCancel();
    bool liquifying() const { return liqSrc.tex != 0; }
    void liqFree();

    // векторные слои (vector.cpp)
    bool vecEraseWhole = false;   // ластик на векторном слое: true — вся линия, false — до пересечения с другими
    void addVectorLayer();
    void rasterizeLayer();                                   // векторный → обычный (рисунок остаётся)
    void vecRedraw(Layer& L, Rect r);                        // собрать пиксели области из линий
    void vecRedrawAll(Layer& L) { vecRedraw(L, Rect{0, 0, w, h}); }
    FRect vecBox(const VStroke& s) const;
    int vecHit(float x, float y, float tol) const;           // ближайшая линия активного слоя или -1
    void vecCommit(Layer& L, std::vector<VStroke>&& before, const FRect& area, const char* label);   // шаг истории для изменённых линий
    void vecFlip(bool horiz);
    void vecClear();

    // коррекция
    AdjP adj;
    bool adjPreview = false;
    void applyAdjust();

    // история
    std::vector<UndoE> hist, redoS;
    std::string nextLabel;   // подпись для следующих шагов истории (ставит тот, кто выполняет действие)
    bool histTrimmed = false; // старые шаги уже удалены (не хватило памяти)
    void undo();
    void redo();

    // вывод
    void update();  // композит, если что-то изменилось
    uint64_t version = 0;   // растёт при каждом изменении рисунка (для навигатора: перерисовать, только если есть что)
    GLuint compTex() const { return comp.tex; }
    // Скопировать готовое изображение холста в текстуру того же размера (на видеокарте, без чтения в память)
    void copyCompTo(GLuint tex) const;
    double benchFullRead();   // замер: чтение всего слоя в память, как раньше в начале мазка смешивающей кистью, мс
    void drawView(const float m[9], int fbw, int fbh, float zoom, bool dark, bool gray, GLuint fbo = 0);
    int viewTaps = 6;   // уменьшение холста: до viewTaps×viewTaps выборок на пиксель экрана (режим производительности — 2)   // fbo — свой буфер (окно навигатора)
    bool pick(float x, float y, float rgb[3]);
    long fill(float x, float y, const float rgb[3], float tol, int all, int grow, float opacity, int gap = 0);   // gap — закрывать зазоры в линиях до стольких px
    long fillPoly(const std::vector<float>& xy, const float rgb[3], float opacity);   // заливка лассо: обведённая область, сглаженный край
    GLuint thumb(const Layer& L) const { return L.thumb.tex; }
    GLuint navTex(int& nw, int& nh) const { nw = nav.w; nh = nav.h; return nav.tex; }
    std::vector<uint8_t> smallRGBA(int maxSide, int& ow, int& oh);   // уменьшенный рисунок на белом (для таймлапса)

    // таймлапс: кадры JPEG (пишутся из фоновых потоков)
    std::mutex tlMx;
    std::vector<std::vector<uint8_t>> tl;

    // файлы
    std::vector<uint8_t> exportRGBA();   // обычный (не premultiplied) RGBA
    bool savePNG(const std::string& path);
    bool saveImage(const std::string& path, int fmt, int quality, bool whiteBg);   // 0 png, 1 jpg, 2 bmp, 3 tga, 4 psd
    std::shared_ptr<ProjectSnap> snapshot(bool withTimelapse);
    static bool writeProject(const ProjectSnap& s, const std::string& path);
    bool saveProject(const std::string& path);
    bool loadProject(const std::string& path);
    bool openImageAsDoc(const std::string& path);

private:
    Tex stroke, comp, nav, tlTex;
    std::vector<Tex> levels;   // по паре на уровень вложенности
    Tex selTex;
    GLuint whiteTex = 0, grainTex = 0;
    Tex lutTex; AdjP lutFor; bool lutReady = false;
    Tex gmTex; AdjP gmFor; bool gmReady = false;   // полоса карты градиента
    struct PxQ { int x, y; float p; };
    std::vector<PxQ> pxq;                 // пиксели мазка, ещё не нарисованные (ждём, не уберёт ли их pixel-perfect)
    void pxPush(int x, int y, float pr);
    void pxEmit(const PxQ& q);
    void pxFlush();   // таблица кривых и баланса для коррекции
    void fltCommit(LayerP L, const std::vector<float>& a, const Rect& r);   // результат фильтра по области r → в слой (с выделением)
    GLuint progThumb = 0, progDab = 0, progLayer = 0, progView = 0, progCopy = 0;
    GLuint vaoQuad = 0, vboQuad = 0, vaoDab = 0, vboDab = 0;
    bool fullDirty = true, thumbsDirty = true;
    FRect dirty;

    // состояние мазка
    Brush sb;
    bool serase = false;
    float scol[3] = {0, 0, 0}, scol2[3] = {1, 1, 1};
    TipTex stip;
    float dir = 0;
    uint32_t rng = 0x9E3779B9u;
public:
    void seedRandom(uint32_t s) { rng = s ? s : 0x9E3779B9u; }   // тесты: одинаковая «случайность» в каждом прогоне
private:
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / float(0xFFFFFF); }
    Pt last{}, sm{}, raw{};
    float acc = 0;
    FRect box;
    std::vector<Dab> pending;
    float dcol[3] = {0, 0, 0};   // цвет отпечатков, которые сейчас уходят в emit
    // смешивающие кисти считаются на процессоре
    bool cpu = false;
    RawBuf<uint8_t> corig;           // смешивающие кисти: слой до мазка (только прочитанные плитки)
    RawBuf<float> fbuf;              // и он же в работе, в float
    std::vector<uint8_t> cTileOk;    // смешивающие кисти: какие плитки 64×64 слоя уже прочитаны с видеокарты
    int cTilesW = 0;
    void cpuLoad(int x0, int y0, int x1, int y1);   // прочитать слой под отпечатком — только недостающие плитки
    FRect upd;
    std::vector<float> carriedW;
    bool pigOn = false;                                   // мазок в режиме «как краски»
    std::unordered_map<int, std::vector<float>> wt;       // плитки рабочего пространства красок
    float* wpx(int x, int y);
    void ensureTiles(int x0, int y0, int x1, int y1);
    bool hasCarried = false;
    std::vector<float> patch;
    int patchN = 0;
    std::vector<uint8_t> fltBefore;   // слой до фильтра
    Tex liqSrc, liqDA, liqDB;          // пластика: снимок слоя и поле смещений (два буфера)
    GLuint progLiqD = 0, progLiqR = 0;
    std::vector<uint8_t> selOrig;     // выделение до мазка кистью выделения
    uint64_t selSyncT = 0;
    void selDab(float x, float y, float s, float a);
    void selRefresh(bool full);
    int fltId = 0;

    // мазок на векторном слое
    bool vdraw = false, verase = false;
    VStroke vcur;                 // свойства линии; точки — в vcopies (первая — сама линия, остальные — симметрия)
    std::vector<VStroke> vcopies;
    int symPoints(float x, float y, float* xs, float* ys) const;   // точка и её отражения при симметрии
    std::vector<VStroke> vorig;
    struct VTile { Rect r; std::vector<uint8_t> base, cov; };   // кусок слоя 256×256 под линией: пиксели до линии и покрытие
    std::unordered_map<int, VTile> vtiles;                         // читаются с видеокарты, только когда линия до них дошла
    VTile& vtile(int tx, int ty);
    void vecRestoreTiles(bool clearCov);                           // вернуть слой как до линии
    FRect vbox;
    void vecBegin(const Brush& b, Pt p, const float col[3]);
    void vecAdd(Pt p);
    void vecEnd(bool cancel);
    void vecPath(const std::vector<Pt>& pts);
    void vecEraseAt(float x, float y, float r, FRect& area);
    void vecPaintSeg(const VPt& a, const VPt& b);

    void dab(float x, float y, float pr);
    void emit(float x, float y, float s, float a, float r, float h = -1, float q = -1, float t = -1);
public:
    // Узор текстуры кисти: имя файла → текстура (задаёт программа: где лежат узоры и как их грузить)
    std::function<GLuint(const std::string&, int&, int&)> patternLoader;
    std::function<TipTex(const std::string&)> tipLoader;   // форма второй кисти
    std::function<std::shared_ptr<const GrayMip>(const std::string&)> tipGrayLoader, patternGrayLoader;   // те же форма и узор — для процессора
private:
    GLuint spat = 0; int spatW = 1, spatH = 1;
    Tex dualTex; TipTex sdual; std::vector<Dab> pendingDual; float acc2 = 0;
    void dualDabs(float x, float y, float pr);
    bool dualActive() const { return sb.dual && sb.kind == K_NORMAL && dualTex.tex && !selStroke && !cpu; }
    void drawDabs(std::vector<Dab>& v, const TipTex& tip, bool main);
    DynIn dynIn(float pr) const;
    Dynamics sd;                     // динамика текущего мазка
    int dabN = 0;                    // отпечатков с начала мазка
    uint64_t strokeMs = 0;
    void cpuDab(float x, float y, float s, float a, float rot, float hd, float rq, float td);
    std::shared_ptr<const GrayMip> ctip, cpat;   // форма и узор кисти для смешивающих кистей
    void seg(Pt to);
    void flushDabs();
    void composeLevel(int lo, int hi, int depth, Tex& dst, const Rect& r);
    Tex* levelTex(int depth);
    Rect clampR(const FRect& f) const;
    void layerPass(const Tex* back, const Layer& L, Tex& dst, bool withStroke, const Tex* clip, bool adjust, bool raw);
    void copyPass(const Tex& src, Tex& dst);
    void push(UndoE&& e);
    void apply(const UndoE& e, bool undo);
    void insLayer(LayerP L, int i);
    void rmLayer(const LayerP& L);
    LayerP byId(int id);
    void freeAll();
    void reallocBuffers();
    void setSel(std::vector<uint8_t>&& m, int mode, bool makeTexture = true);
    bool flood(int sx, int sy, float tol, int src, std::vector<uint8_t>& mask, Rect& bb, int gap = 0);
    long applyFill(Layer& L, const std::vector<uint8_t>& mask, Rect r, const float rgb[3], float opacity);   // маска (0..255, во весь холст) → краска в слой
    UndoE orderSnapshot();
    void orderCommit(UndoE&& e);
};

Tex makeTex(int w, int h, bool mip, const void* rgba = nullptr);
void freeTex(Tex& t);
GLuint makeProgram(const char* vs, const char* fs);
