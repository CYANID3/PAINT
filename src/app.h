#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <map>
#include <string>
#include <vector>
#include "engine.h"

struct View {
    float x = 0, y = 0, z = 1, r = 0;   // сдвиг (экранные точки), масштаб, поворот в градусах
    bool f = false;                     // отражение
};

struct Action {
    const char* id;
    const char* label;
    const char* def;
    bool hold = false;   // действует, пока зажато
    bool rep = false;    // повторяется при удержании клавиши
};

enum Mode { M_NONE, M_DRAW, M_PAN, M_PICK, M_ADJ };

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
    std::vector<std::array<float, 3>> recent;
    float curve = 1.f;
    bool dark = false, vsync = true, zen = false, showPanel = true;
    int newW = 2400, newH = 1600;

    std::map<std::string, std::string> binds;
    std::string tool = "draw";   // draw / pick / hand
    std::string hold;            // id удерживаемого действия
    std::string keyHoldScancode; // сканкод, которым зажат hold (не модификатор)

    // ввод
    Mode mode = M_NONE;
    Adjust adj;
    float hx = 0, hy = 0;
    bool hover = false;
    float penP = 1.f;
    bool penIn = false;
    float panX = 0, panY = 0;

    // окна
    bool showKeys = false, showFile = false, showAbout = false;
    std::string capture, capturePend;
    std::string docPath;
    std::string toast;
    double toastUntil = 0;
    std::string hud;
    float hudX = 0, hudY = 0;
    double hudUntil = 0;
    bool quitAfterSave = false, wantQuit = false;

    std::map<std::string, GLuint> tips;
    std::string prefDir;
};

extern App app;
extern const std::vector<Action>& actions();

// main.cpp
void runAction(const std::string& id);
std::string curTool();
void setColor(const float c[3]);
void addRecent();
void selectBrush(int i);
void toggleEraser();
void fitView();
void zoomAt(float sx, float sy, float z);
void rotBy(float deg, bool reset = false);
void flipView();
void showToast(const std::string& s);
void showHud(float x, float y, const std::string& s);
std::string adjText(const std::string& t);
GLuint tipTexture(const std::string& name);
void loadTipFromImage(const std::string& path);
void openFileDialog(int kind);   // 0 открыть, 1 импорт слоя, 2 сохранить проект, 3 экспорт png, 4 форма кисти
void saveProject(bool as);
void updateTitle();
const char* comboHuman(const std::string& c);

// settings.cpp
void loadSettings();
void saveSettings();
std::vector<Brush> defaultBrushes();

// ui.cpp
void setupStyle(float scale);
void drawUI();
