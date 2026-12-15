#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <vector>
#include "engine.h"
#include "palette.h"

struct View {
    float x = 0, y = 0, z = 1, r = 0;   // сдвиг (экранные точки), масштаб, поворот в градусах
    bool f = false;                     // отражение слева направо
    bool fy = false;                    // отражение сверху вниз
};

struct Action {
    const char* id;
    const char* label;
    const char* def;
    bool hold = false;   // действует, пока зажато
    bool rep = false;    // повторяется при удержании клавиши
    const char* shortLabel = nullptr;   // подпись в радиальном меню
};

enum Mode { M_NONE, M_DRAW, M_PAN, M_PICK, M_ADJ, M_RADIAL, M_WHEEL, M_PLACE, M_SEL, M_VP, M_SYM, M_GRAD, M_LIQ, M_FILL, M_VEC };

struct Radial {
    bool open = false;
    bool sticky = false;   // открыто щелчком: остаётся, пока не выберут пункт
    float cx = 0, cy = 0;
    int hover = -1;
};

// Вставленная картинка, которую ещё двигают и масштабируют перед тем, как она станет слоем.
struct Place {
    bool active = false;
    std::vector<uint8_t> rgba;   // обычный (не premultiplied) RGBA
    int w = 0, h = 0;
    GLuint tex = 0;
    float cx = 0, cy = 0, sc = 1;   // центр в координатах холста и масштаб
    float rot = 0;                  // поворот, радианы
    bool flip = false, flipV = false;   // отражение слева-направо и сверху-вниз
    std::string name;
    int kind = 0;                   // 0 вставка новым слоем, 1 трансформация слоя
    int layerId = 0;
    std::vector<uint8_t> before;    // трансформация: слой до начала (premultiplied, весь холст)
    int drag = 0;                   // 0 нет, 1 перенос, 2..5 угол, 6 поворот, 10+k — точка искажения
    int warp = 0;                   // 0 свободно (сдвиг, размер, поворот), 1 перспектива (4 угла), 2 сетка (16 точек)
    std::vector<float> wp, wp0;     // точки искажения в координатах холста (x, y), wp0 — на начало перетаскивания
    float mx0 = 0, my0 = 0, cx0 = 0, cy0 = 0, sc0 = 1, d0 = 1, a0 = 0, rot0 = 0;
};

struct ColorWheel {
    bool open = false, sticky = false;
    float cx = 0, cy = 0;
    int drag = 0;        // 0 нет, 1 оттенок, 2 насыщенность/яркость
    float h = 0;         // запомненный оттенок (для серых цветов)
};

struct Adjust {
    bool on = false;
    std::string t;  // zoom / size / rot / opac
    float sx = 0, sy = 0, dx = 0, dy = 0, z0 = 1, r0 = 0, s0 = 10, o0 = 1;
};

struct App {
    SDL_Window* win = nullptr;
    Canvas cv;
    View v;
    int winW = 1280, winH = 800;

    std::vector<Brush> brushes;
    int cur = 0, prev = 0;
    float color[3] = {.11f, .11f, .13f};
    float color2[3] = {1, 1, 1};                  // второй цвет (как фон в SAI), X — поменять местами
    std::string brushSet = "Основные";           // открытая вкладка набора кистей
    std::vector<std::array<float, 3>> recent;
    std::vector<Palette> pals;                    // палитры пользователя; первая — «Мои цвета»
    int palIdx = 0;                               // открытая палитра
    std::vector<std::array<float, 3>>& palette() {
        if (pals.empty()) pals.push_back({"Мои цвета", {}});
        palIdx = std::clamp(palIdx, 0, (int)pals.size() - 1);
        return pals[palIdx].colors;
    }
    float curve = 1.f;
    float fillTol = .12f, fillOp = 1.f;
    int fillSrc = 1;   // границы заливки: 0 — этот слой, 1 — весь рисунок
    int fillGrow = 1;
    // правка линий векторного слоя
    std::vector<int> vecSel;         // выбранные линии активного слоя
    int vecSelLayer = -1;            // id слоя, к которому относится выбор
    int vecHover = -1;
    int vecDrag = 0;                 // 0 нет, 1 двигаем линии, 2 рамка выбора
    float vecX0 = 0, vecY0 = 0, vecX1 = 0, vecY1 = 0;
    std::vector<VStroke> vecOrig;    // линии на начало правки
    FRect vecArea;
    float vecWidth = 1;              // толщина выбранных: множитель во время перетаскивания ползунка
    bool vecWidthEdit = false;
    int fillGap = 0;                 // закрывать зазоры в линиях до стольких px (0 — нет)
    std::vector<float> fillPts;      // заливка лассо: обводка (координаты холста)
    float fillSX = 0, fillSY = 0;    // где нажали (экран)
    bool fillLasso = false;          // повели — значит обводят, а не щёлкают
    bool dark = false, vsync = true, zen = false, showPanel = true;
    int newW = 2400, newH = 1600;

    std::map<std::string, std::string> binds;
    std::string tool = "draw";   // draw / pick / hand
    std::string hold;            // id удерживаемого действия
    int holdEraseFrom = -1;      // «ластик, пока зажата»: к какой кисти вернуться
    std::string keyHoldScancode; // сканкод, которым зажат hold (не модификатор)

    // ввод
    Mode mode = M_NONE;
    Adjust adj;
    float hx = 0, hy = 0;
    bool hover = false;
    float penP = 1.f;
    bool penPSeen = false;   // перо сообщало нажим (у пера без нажима penP остаётся 1)
    float penTiltX = 0, penTiltY = 0;   // наклон пера, градусы (если планшет сообщает)
    bool penTiltSeen = false, penEraserSeen = false;
    float penRot = 0; bool penRotSeen = false;   // поворот пера вокруг оси, градусы (только у перьев, которые его сообщают)
    std::string penLastBtn;             // для проверки пера: последнее событие кнопки
    double penLastBtnT = 0;
    std::vector<float> penTrace;        // для проверки пера: нажим за последние секунды
    bool penIn = false;
    float panX = 0, panY = 0;

    // окна
    bool showKeys = false, showFile = false, showAbout = false;
    std::string capture, capturePend;
    std::string editKey;   // редактор сочетаний: записанная клавиша (без типа нажатия)
    std::string docPath;
    std::string toast;
    double toastUntil = 0;
    std::string hud;
    float hudX = 0, hudY = 0;
    double hudUntil = 0;
    bool quitAfterSave = false, wantQuit = false;
    std::string confirmAction, afterSave;   // действие, ждущее ответа «сохранить?»

    // выделение
    int selMode = 0;      // 0 прямоугольник, 1 овал, 2 лассо, 3 волшебная палочка
    int selOp = 0;        // 0 заменить, 1 добавить, 2 вычесть
    int selOpNow = 0;
    float wandTol = .12f;
    bool wandAll = true;
    std::vector<float> selPts;   // точки рисуемого выделения (координаты холста)

    // вид и помощники
    bool grid = false, gray = false;
    float gridSize = 64;
    int persp = 0;                         // 0 выкл, 1 одна точка схода, 2 две
    float vp[2][2] = {{0, 0}, {0, 0}};     // точки схода (координаты холста)
    bool perspSnap = false;                // вести линии по перспективе
    int vpDrag = -1;
    bool lineOn = false;                   // рисуется прямая
    Pt lineA{0, 0, 1};
    int snapDir = -1;                      // выбранная направляющая перспективы
    float snapX = 0, snapY = 0, snapDx = 0, snapDy = 0;

    // окна
    bool showCanvasSize = false, showImageSize = false, showAdjust = false, showGradMap = false, showRef = false, showBlur = false, showStudio = false;
    GLuint refTex = 0;
    int refW = 0, refH = 0;
    std::vector<uint8_t> refPx;   // для пипетки в референсе
    std::string refPath;

    // автосохранение, восстановление, таймлапс
    int autosaveMin = 3;
    std::string recoveryPath;      // найденный после сбоя файл
    std::string recoveryDoc;
    bool timelapse = true;
#ifdef _WIN32
    int tlFormat = 1;               // таймлапс: 0 — AVI (MJPEG), 1 — MP4 (H.264, через Windows)
#else
    int tlFormat = 0;
#endif

    std::map<std::string, TipTex> tips;
    std::string prefDir;    // корень данных: settings.ini (рядом с exe после установки)
    std::string brushDir, shapeDir, palDir, autoDir;   // Brushes/, Brushes/Shapes/, Palettes/, Autosave/
    std::string exeDir, legacyDir;                     // папка exe; прежнее место данных (%APPDATA%\Molbert\Molbert)
    bool needInstall = false;                          // первый запуск без установки — показать окно установки

    Radial radial;
    Place place;
    ColorWheel wheel;
    std::vector<std::string> radialItems;
    std::vector<std::string> toolbarItems;
    bool perfMode = false;
    float fps = 0, frameMs = 0;   // замер на ходу: кадров в секунду и время кадра (только пока что-то движется)
    bool perfModeSaved = false;   // пользователь уже выбирал (иначе — по видеокарте)
    std::string gpuName, gpuVendor, gpuVerdict;   // что за видеокарта и что о ней думает программа
    int gpuClass = 2;             // 0 программная отрисовка, 1 встроенная/слабая, 2 нормальная // режим производительности: без анимаций и теней, проще отрисовка холста
    int panelSide = 1;     // боковая панель: 0 слева, 1 справа
    int toolbarSide = 0;   // панель инструментов: 0 слева, 1 справа, 2 сверху, 3 снизу   // кнопки левой панели по порядку; «|» — разделитель
    std::vector<std::string> recentFiles;
    std::vector<std::string> panelOrder;          // порядок разделов боковой панели
    float panelW = 300;                           // ширина боковой панели (без масштаба)
    float radialScale = 1, wheelScale = 1;        // размер круговых меню
    int wheelRecent = 12;                         // сколько недавних цветов вокруг круга
    bool radialLabels = true;                     // подпись пункта в центре меню
    bool showMap = true;                          // миникарта в правом нижнем углу
    // жесты удержания пера (как в Procreate)
    bool quickShape = true;                       // задержать перо в конце линии — ровная фигура
    bool holdPick = true;                         // задержать перо на месте — пипетка
    float holdDelay = .5f;                        // сколько держать, секунд
    std::vector<Pt> strokePts;                    // точки текущего мазка (координаты холста)
    double lastMoveT = 0;
    float lastMx = 0, lastMy = 0, strokeLenScr = 0;
    bool shapeDone = false, shapeLine = false;
    // градиент
    int liqMode = 0;                              // пластика: 0 сдвиг, 1 раздуть, 2 сжать, 3 закрутить
    float liqSize = 160, liqStrength = .6f;
    float liqX = 0, liqY = 0;                     // где перо в документе (для пластики)
    int gradMode = 0;                             // 0 линейный, 1 круговой, 2 зеркальный
    bool gradToClear = false;                     // к прозрачному вместо второго цвета
    bool selFill = true;
    int fltKind = 0;                              // фильтр в окне: 0 размытие, 1 резкость, 2 шум
    int adjTabTest = -1;                          // самопроверка: открыть вкладку коррекции
    int navX = 0, navY = 0, navW = 0, navH = 0;   // окно навигатора: где стояло
    bool navOpen = false;                         // было открыто — откроется при запуске
    std::string testPop;                          // самопроверка: какое меню открыть (pal, newbrush, brushctx)
    bool dropping = false; float dropX = 0, dropY = 0;   // сейчас над окном тащат файл
    struct GmPreset { std::string name; std::vector<std::array<float, 4>> stops; };   // pos, r, g, b
    std::vector<GmPreset> gmUser;                 // свои наборы карты градиента
    bool testViewMenu = false;                    // самопроверка: открыть меню «Вид»
    bool menuStay = false;                        // меню закрываются только щелчком мимо (иначе — сразу после выбора)
    bool pxPerfect = true, pxGrid = true, crispZoom = true;   // пиксель-арт: углы без «двойных» пикселей, сетка с 600%, чёткий масштаб
    int symRays = 6;                              // лучей в радиальной симметрии
    bool symKaleido = true;                       // калейдоскоп: лучи с отражением
    float selEdge = 8;                            // на сколько пикселей расширять, сужать, растушёвывать выделение
    bool selHatch = true;                         // штриховка вне выделения                          // кисть выделения: замкнутый контур выделяет и внутри
    float gradOp = 1;
    float gradA[2] = {0, 0}, gradB[2] = {0, 0};
    std::map<std::string, bool> panelCollapsed;
    std::map<std::string, std::array<float, 2>> panelFloat;   // разделы отдельными окнами: где стоят (в точках интерфейса, без масштаба)
    struct Layout { std::string name, data; };                // сохранённые раскладки панелей (data — как в settings.ini)
    std::vector<Layout> layouts;
    bool showStart = true, showRadialSetup = false, showExport = false, showSettings = false;
    int settingsTab = -1;       // какую вкладку открыть (-1 — не менять)
    float uiScale = 1.f;        // масштаб интерфейса
    int uiFont = 0;             // шрифт интерфейса: 0 Inter (встроен), 1 Segoe UI, 2 Arial, 3 JetBrains Mono (встроен)
    int winMode = 0;            // окно при запуске: 0 — развёрнуто, 1 — заданный размер, 2 — во весь экран
    int winPW = 1600, winPH = 900;   // заданный размер окна в пикселях экрана
    float accent[3] = {1.f, .353f, .212f};   // акцентный цвет интерфейса
    bool showStartup = true;    // показывать стартовое окно при запуске
    int exportFmt = 0, jpgQ = 92;
    bool exportBg = false;
    std::string mouseRight = "radial", mouseMiddle = "hand", penBtn1 = "radial", penBtn2 = "hand";   // удержание
    std::string btnClick[4] = {"none", "none", "none", "none"}, btnDbl[4] = {"none", "none", "none", "none"};   // перо 1, перо 2, правая, средняя: нажатие и двойное   // залить прозрачное белым (для PNG/TGA/PSD)
    float titleH = 0;
    bool uiAnimating = false;   // интерфейс что-то двигает — рисовать кадры без пауз   // высота своей строки заголовка (в точках окна)
};

extern App app;
extern const std::vector<Action>& actions();

// main.cpp
void runAction(const std::string& id);
std::string curTool();
void setColor(const float c[3]);
void addRecent();
void selectBrush(int i);
void mixerSection();                   // смеситель красок (mixer.cpp)
void mixerSave();                      // сохранить смеситель в Palettes/mixer.png, если менялся
struct WorkArea { float x0, y0, x1, y1; };
WorkArea workArea();                   // свободная для холста часть окна: без панели инструментов и боковой панели (ui.cpp)
bool vecSelValid();                    // правка линий (main.cpp)
void vecSelClear();
void vecDeleteSel();
void vecRecolorSel();
void vecSelectAll();
void vecWidthLive(float k, bool done);
void toggleEraser();
void fitView();
void zoomAt(float sx, float sy, float z);
void rotBy(float deg, bool reset = false);
void flipView();
void flipViewV();
void importedBrushFeel(Brush& b);   // кисть из файла без своей динамики — ведёт себя как кисть, а не штамп
std::string niceSetName(std::string s);   // имя набора из имени файла: без «_», «-», лишних пробелов, не длиннее 40 знаков
void applyWindowMode();   // применить app.winMode / winPW×winPH к окну (с учётом рабочей области монитора)
void windowLimits(int& maxW, int& maxH, bool usable = false);   // размер монитора окна в пикселях (usable — без панели задач)
void showToast(const std::string& s);
void showHud(float x, float y, const std::string& s);
std::string adjText(const std::string& t);
TipTex tipTexture(const std::string& name);
void loadTipFromImage(const std::string& path, int mode);   // 0 форма текущей кисти, 1 новая кисть, 2 новый штамп
void openFileDialog(int kind);   // 0 открыть, 1 импорт слоя, 2 сохранить проект, 3 экспорт png, 4 форма кисти, 5 новая кисть, 6 новый штамп, 12/13 импорт/экспорт палитры
void importPalette(const std::string& path);
std::string layoutString();                 // текущая раскладка панелей одной строкой
void applyLayoutString(const std::string& s);
// данные рядом с exe, установка, папки кистей и палитр (datadir.cpp)
void resolveDataDir();
bool installTo(const std::string& dir, bool desktop, bool startMenu, bool move, std::string& err);   // true — программа перезапускается оттуда
void usePortableHere();
bool hasLegacyData();
int scanBrushInbox();
bool isBrushFile(const std::string& p);                                  // .gbr .gih .bundle .brushset .brush (brushimport.cpp)
int importBrushFile(const std::string& path, std::string& err);          // сколько кистей добавлено
int importBrushFolder(const std::string& dir, std::string& err);         // папка картинок (SAI brushtex, elemap…) — набор кистей                 // новые файлы кистей в папке Brushes — импорт; сколько добавлено
void savePalettesToFolder();
void loadPalettesFromFolder();
std::string defaultInstallDir();
// навигатор — отдельное окно (navigator.cpp)
void navOpen();
void navClose(bool remember);
void navToggle();
bool navIsOpen();
bool navEvent(const SDL_Event& e);
void navFrame(std::vector<uint8_t>* snap = nullptr, int* sw = nullptr, int* sh = nullptr);
void navSetModeForTest(int m, bool flip);   // .gpl / .ase → новая палитра
void openPath(const std::string& p);
void guardAction(const std::string& a);   // quit / new / open / openPath:<путь> — спросит про сохранение
void runPending(const std::string& a);
void confirmChoice(int c);                // 0 сохранить, 1 не сохранять, 2 отмена
extern const char* kExportExt[5];
extern const char* kExportName[5];
void addRecentFile(const std::string& p);
std::vector<std::string> radialChoices();
std::string itemLabel(const std::string& id);
void runItem(const std::string& id);
void openWheel(float x, float y, bool sticky);
void toScreen(float px, float py, float& sx, float& sy);
void toDoc(float sx, float sy, float& px, float& py);
bool placeFromFile(const std::string& path);
void transformBegin();
void copySelection(bool cut);
void refLoad(const std::string& path);
void refFromClipboard();
void recoverAutosave();
void dropRecovery();
void exportTimelapse();
void exportBrushes();
std::vector<std::string> bindConflicts(const std::string& id);
void perspReset();
void openLibrary();
bool placeFromClipboard();
void placeCommit();
void placeCancel();
void placeFitCanvas();
void placeSetWarp(int mode);                         // перейти в режим искажения (точки — из текущей рамки)
void placeMap(float u, float v, float& x, float& y); // точка картинки (0..1) → холст, с учётом искажения
void saveProject(bool as);
void updateTitle();
const char* comboHuman(const std::string& c);
void assignBind(const std::string& target, const std::string& combo);   // target: id действия или "brush#N"

// settings.cpp
void loadSettings();
void saveSettings();                 // отложенно (через flushSettings)
void saveSettingsNow();
void flushSettings(bool force = false);
std::vector<Brush> defaultBrushes();
struct LibBrush { const char* setName; const char* desc; Brush b; std::string group; };
std::vector<LibBrush> libraryBrushes();
std::string brushLine(const Brush& b);
std::string brushExtLines(const Brush& b);   // динамика и прочие расширенные настройки — строками ключ=значение
bool applyBrushExt(Brush& b, const std::string& k, const std::string& v);
bool parseBrushLine(const std::string& v, Brush& b);
extern std::vector<std::string> g_explicitBinds;
void fixBindConflicts();
std::vector<std::string> defaultRadial();

// ui.cpp: геометрия меню (общая для рисования и попаданий)
int radialHit(float x, float y);                    // номер пункта или -1
int placeHit(float x, float y);                     // 0 мимо, 1 внутри, 2..5 угол, 6 поворот, 10+k — точка искажения
int vpHit(float x, float y);                        // точка схода под курсором или -1
bool symHit(float x, float y);                      // ручка оси симметрии
bool refHit(float x, float y);                      // курсор над окном-референсом
bool wheelPointer(int ev, float x, float y);        // ev: 0 нажатие, 1 движение, 2 отпускание; true = событие съедено
bool titleBarHit(float x, float y, int* kind);      // для перетаскивания окна

// ui.cpp
void setupStyle(float scale);
void drawUI();
