// Общее для частей интерфейса (ui.cpp, ui_brush.cpp, ui_settings.cpp): палитра, масштаб, значки и простые элементы.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "app.h"
#include "imgui.h"
#include "imgui_internal.h"

static const float PI = 3.14159265f;
#define COLRGB(r, g, b) IM_COL32(r, g, b, 255)

// Палитра в духе macOS: серая «подложка» панелей, белые карточки, заливка контролов, тонкие линии.
struct Pal { ImU32 pn, ws, ink, mut, ln, edge, hv, ac, card, fill, sep; };
extern Pal P;
extern float S;            // масштаб интерфейса
// Радиусы скругления — единая шкала (умножаются на S): мелкие метки и клавиши, элементы управления и строки,
// карточки и всплывающие меню, панели и окна. Вложенная фигура с отступом g — радиус внешней минус g.
constexpr float R_SM = 6, R_MD = 8, R_LG = 12, R_XL = 16;
extern ImFont* g_bold;     // полужирный шрифт

enum Icon { I_BRUSH, I_ERASER, I_PICK, I_HAND, I_UNDO, I_REDO, I_FILE, I_KEYS, I_PLUS, I_COPY, I_MERGE, I_UP, I_DOWN, I_TRASH,
            I_EYE, I_EYEOFF, I_SUN, I_RADIAL, I_PALETTE, I_EXPORT, I_SWAP, I_FIT, I_FLIP, I_ROTATE, I_ZOOMIN, I_ZOOMOUT, I_ZOOM,
            I_LAYERS, I_SAVE, I_FOLDER, I_IMAGE, I_SIZE, I_OPACITY, I_NEW, I_SETTINGS, I_BUCKET, I_SELECT, I_ELLIPSE, I_LASSO, I_WAND,
            I_MOVE, I_SYM, I_GRID, I_PERSP, I_CROP, I_ADJUST, I_LOCK, I_ALPHA, I_CLIP, I_VIEW, I_SMUDGE, I_CUT, I_PASTE, I_FOLDERPLUS, I_OUT,
            I_VIDEO, I_BLUR, I_STAR, I_PICKPEN, I_GRADIENT, I_SELBRUSH, I_CHEVRON, I_CHEVRIGHT, I_MORE, I_FLIPV, I_CANVAS, I_MAP, I_ROTL, I_GRAY, I_MIRROR, I_LIQUIFY, I_LQPUSH, I_LQBLOAT, I_LQPINCH, I_LQTWIRL, I_SHARPEN, I_NOISE, I_NAV, I_SWATCH, I_PIXEL, I_QUAD, I_WARP, I_IMPORT, I_AIRBRUSH, I_MARKER, I_PENCIL, I_FEATHER, I_PAINT, I_FILEOUT, I_SELNONE, I_PEN, I_GAUGE, I_HATCH, I_DOCK, I_WINDOW, I_LAYOUT, I_VECTOR, I_VLAYER, I_NONE };

// ── элементы (ui.cpp) ──
float anim(ImGuiID id, float target, float speed = 20.f);
float animItem(const char* key, float target, float speed = 20.f);
void caption(const char* t);
bool comboBegin(const char* id, const char* preview);
void drawIcon(ImDrawList* dl, ImVec2 c, float size, Icon id, ImU32 col);
void grpBegin(const char* id, float padY = 10);
void grpEnd();
void hairline();
void hint(const char* t);
Icon itemIcon(const std::string& id);
bool pushButton(const char* label, float w, Icon ic = I_NONE, bool primary = false);
bool segmented(const char* id, const char* const* opts, int n, int* v, float w);
bool segmentedEx(const char* id, const char* const* opts, const Icon* icons, const char* const* tips, int n, int* v, float w);
bool slider(const char* label, float* v, float lo, float hi, const char* valfmt, float shown, const char* help, bool log = false);
void tip(const char* t);
bool toggle(const char* label, bool* v, const char* help = nullptr);
bool track(float* v, float lo, float hi, float full, bool log, const char* help);
void windowShadow();
void mutedWrapped(const char* t);   // пояснение серым с переносом строк по ширине окна
ImVec2 dialogCenter(float W, float H);   // центр для окна W×H: над холстом между панелями, не влезает — по центру окна
void openToolbarEditor();   // окно «Панель инструментов»: состав и порядок кнопок
void hueRing(ImDrawList* dl, ImVec2 c, float ri, float ro, float sat = 1, float val = 1);   // плавное кольцо оттенков со сглаженными краями
ImVec4 V(ImU32 c);
ImU32 withA(ImU32 c, float a);
ImU32 cardBg();
ImU32 lerpCol(ImU32 a, ImU32 b, float t);
void softShadow(ImVec2 a, ImVec2 b, float r, ImDrawList* dl = nullptr);

bool popItem(Icon ic, const char* label, const char* right = nullptr, bool checked = false, bool enabled = true, float w = 0);   // строка меню
void popSep(float w = 0);
void dashRoundRect(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, ImU32 col, float thick, float dash, float gap);
void popHeader(const char* t);

// ── части интерфейса ──
Icon brushKindIcon(const Brush& b);   // ui_brush.cpp
// Превью кисти настоящим мазком (тот же движок, что и холст), W×H точек. Готовые — из кэша;
// новые рисуются не дольше ~6 мс за кадр, пока не готово — 0 (и кадр перерисуется).
GLuint brushThumb(const Brush& b, int W, int H);
void brushesSection();
void brushSection();
void brushStudio();
void settingsWindow();                 // ui_settings.cpp
extern bool g_showLibrary;            // ui_brush.cpp
