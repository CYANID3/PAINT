// Навигатор — отдельное окно Windows: можно унести на второй монитор.
// «Весь рисунок» — уменьшенная копия с рамкой того, что видно в главном окне (тянуть — перейти).
// «Свой вид» — второй вид холста со своим масштабом и отражением, обновляется вживую.
// Кадр рисуется в главном контексте OpenGL в свой буфер, затем показывается в окне через SDL_Renderer:
// у окна нет своего OpenGL — так надёжно на любых драйверах и мониторах с разным масштабом.
#include "ui_common.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include <cstring>

ImFont* loadUiFont(bool bold);   // main.cpp: шрифт интерфейса в текущий контекст ImGui

namespace {
struct Nav {
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_Texture* tex = nullptr;   // кадр для окна
    Tex fb;                       // буфер кадра в главном контексте
    std::vector<uint8_t> px, row;
    SDL_GLContext gl = nullptr;   // контекст главного окна: после показа кадра возвращаемся к нему
    double lastDraw = 0;
    bool inFrame = false, force = false;
    double liveUntil = 0;   // после событий окна — ещё немного кадров (наведение, анимации кнопок)
    std::string lastKey;
    ImGuiContext* ctx = nullptr;
    ImFont* bold = nullptr;
    int mode = 0;                 // 0 весь рисунок, 1 свой вид
    float x = 0, y = 0, z = 1;    // свой вид: сдвиг и масштаб
    bool flip = false;
    bool fitOwn = true;
    int dragging = 0;             // 1 — ведём рамку главного окна, 2 — двигаем свой вид
    float lmx = 0, lmy = 0;
    int w = 0, h = 0;
} N;

// Вид навигатора: в обзоре — весь холст с полями, в своём виде — свои масштаб и сдвиг.
void navView(float& vx, float& vy, float& vz, bool& vf) {
    Canvas& cv = app.cv;
    float top = 44 * S;
    if (N.mode == 0 || N.fitOwn) {
        float z = std::min((N.w - 24 * S) / cv.w, (N.h - top - 16 * S) / cv.h);
        float x = (N.w - cv.w * z) / 2, y = top + (N.h - top - cv.h * z) / 2;
        if (N.mode == 1) { N.z = z; N.x = x; N.y = y; N.fitOwn = false; }
        else { vx = x; vy = y; vz = z; vf = false; return; }
    }
    vz = N.z; vy = N.y; vf = N.flip;
    vx = N.flip ? N.x + cv.w * N.z : N.x;   // отражение — относительно середины рисунка
}

void navToScreen(float px, float py, float& sx, float& sy) {
    float vx, vy, vz; bool vf; navView(vx, vy, vz, vf);
    sx = vx + px * vz * (vf ? -1 : 1); sy = vy + py * vz;
}
void navToDoc(float sx, float sy, float& px, float& py) {
    float vx, vy, vz; bool vf; navView(vx, vy, vz, vf);
    px = (sx - vx) / (vz * (vf ? -1 : 1)); py = (sy - vy) / vz;
}

// Середина рабочей области главного окна (между инструментами и панелью).
void mainCenter(float& cx, float& cy) {
    WorkArea wa = workArea();
    cx = (wa.x0 + wa.x1) * .5f; cy = (wa.y0 + wa.y1) * .5f;
}

void centerMainOn(float px, float py) {
    float cx, cy, sx, sy; mainCenter(cx, cy);
    toScreen(px, py, sx, sy);
    app.v.x += cx - sx; app.v.y += cy - sy;
}

void saveGeom() {
    if (!N.win) return;
    SDL_GetWindowPosition(N.win, &app.navX, &app.navY);
    SDL_GetWindowSize(N.win, &app.navW, &app.navH);
}
}   // namespace

bool navIsOpen() { return N.win != nullptr; }

// Пока окно тянут за край, Windows крутит свой цикл и главный цикл программы стоит.
// Слушатель событий вызывается прямо оттуда — перерисовываем навигатор сразу, в реальном времени.
static bool SDLCALL navWatch(void*, SDL_Event* e) {
    if (!N.win || N.inFrame) return true;
    if (e->type != SDL_EVENT_WINDOW_EXPOSED) return true;   // «показать окно» приходит и во время перетаскивания края — уже с новым размером
    if (SDL_GetWindowFromEvent(e) != N.win) return true;
    N.force = true;
    navFrame();
    return true;
}

void navClose(bool remember) {
    if (!N.win) return;
    saveGeom();
    ImGuiContext* mainCtx = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(N.ctx);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(N.ctx);
    ImGui::SetCurrentContext(mainCtx);
    SDL_GLContext gl = SDL_GL_GetCurrentContext();
    if (N.fb.tex) { glDeleteFramebuffers(1, &N.fb.fbo); glDeleteTextures(1, &N.fb.tex); N.fb = Tex{}; }
    SDL_RemoveEventWatch(navWatch, nullptr);
    if (N.tex) SDL_DestroyTexture(N.tex);
    if (N.ren) SDL_DestroyRenderer(N.ren);
    SDL_DestroyWindow(N.win);
    SDL_GL_MakeCurrent(app.win, gl);
    N.win = nullptr; N.ctx = nullptr; N.ren = nullptr; N.tex = nullptr;
    if (remember) app.navOpen = false;
    saveSettings();
}

void navOpen() {
    if (N.win) { SDL_RaiseWindow(N.win); return; }
    int w = app.navW > 120 ? app.navW : 420, h = app.navH > 120 ? app.navH : 320;
    SDL_GLContext gl0 = SDL_GL_GetCurrentContext();
    N.win = SDL_CreateWindow("Molbert — навигатор", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!N.win) { showToast("Не удалось открыть окно навигатора"); return; }
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");   // поверхность окна — без своего OpenGL
    N.ren = SDL_CreateRenderer(N.win, "software");   // показ готового кадра: без своего OpenGL у окна
    N.gl = gl0;
    SDL_GL_MakeCurrent(app.win, gl0);
    if (!N.ren) { SDL_DestroyWindow(N.win); N.win = nullptr; showToast("Не удалось открыть окно навигатора"); return; }
    {   // прошлое место — если тот монитор ещё подключён
        bool ok = false;
        int n = 0;
        SDL_DisplayID* ds = SDL_GetDisplays(&n);
        SDL_Rect wr{app.navX, app.navY, w, h};
        for (int i = 0; ds && i < n; ++i) { SDL_Rect b, o; if (SDL_GetDisplayBounds(ds[i], &b) && SDL_GetRectIntersection(&wr, &b, &o) && o.w > 60 && o.h > 40) ok = true; }
        SDL_free(ds);
        if (ok && (app.navX || app.navY)) SDL_SetWindowPosition(N.win, app.navX, app.navY);
    }
    SDL_GLContext gl = SDL_GL_GetCurrentContext();
    ImGuiContext* mainCtx = ImGui::GetCurrentContext();
    N.ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(N.ctx);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;   // курсор общий для всех окон — ставим его сами, только над своим окном
    if (!loadUiFont(false)) ImGui::GetIO().Fonts->AddFontDefault();
    N.bold = loadUiFont(true);
    float sc = SDL_GetWindowDisplayScale(app.win);
    setupStyle((sc > 0 ? sc : 1) * app.uiScale);
    ImGui_ImplSDL3_InitForOther(N.win);
    ImGui_ImplOpenGL3_Init("#version 330 core");
    ImGui::SetCurrentContext(mainCtx);
    SDL_GL_MakeCurrent(app.win, gl);
    SDL_ShowWindow(N.win);
    SDL_AddEventWatch(navWatch, nullptr);   // после рендерера: он первым узнаёт о новом размере
    N.fitOwn = true;
    app.navOpen = true;
    saveSettings();
}

void navToggle() { if (N.win) navClose(true); else navOpen(); }

// Событие окна навигатора: забираем себе (true) — главное окно его не видит. Клавиши идут дальше, в главное.
bool navEvent(const SDL_Event& e) {
    if (!N.win) return false;
    SDL_Window* w = SDL_GetWindowFromEvent(&e);
    if (w != N.win) return false;
    if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) { navClose(true); return true; }
    if (e.type == SDL_EVENT_WINDOW_MOVED || e.type == SDL_EVENT_WINDOW_RESIZED) saveGeom();
    N.liveUntil = SDL_GetTicks() / 1000.0 + .5;   // мышь или окно: дорисовать наведение и анимации
    ImGuiContext* mainCtx = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(N.ctx);
    ImGui_ImplSDL3_ProcessEvent(&e);
    ImGui::SetCurrentContext(mainCtx);
    return e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP;
}

// Кадр навигатора (snap — снимок для самопроверки): холст тем же шейдером, что и в главном окне, поверх — рамка вида и кнопки.
void navFrame(std::vector<uint8_t>* snap, int* sw, int* sh) {
    if (!N.win) return;
    double t = SDL_GetTicks() / 1000.0;
    static const bool test = getenv("MOLBERT_SELFTEST") != nullptr;
    if (!snap && !test && !N.force && t - N.lastDraw < 1 / 40.0) return;   // до 40 кадров в секунду — главному окну не мешает
    if (N.inFrame) return;
    {   // ничего не поменялось — кадр не рисуем: чтение кадра с видеокарты не тормозит главное окно
        char k[256];
        int ww, hh; SDL_GetWindowSize(N.win, &ww, &hh);
        std::snprintf(k, sizeof k, "%llu|%g|%g|%g|%g|%d|%d|%d|%d|%d|%d|%g|%g|%g|%d|%d|%g|%d|%d", (unsigned long long)app.cv.version, app.v.x, app.v.y, app.v.z, app.v.r,
                      (int)app.v.f * 2 + (int)app.v.fy, app.winW, app.winH, app.dark, app.gray, N.mode, N.x, N.y, N.z, (int)N.flip, (int)N.fitOwn, app.panelW, ww, hh);
        bool same = N.lastKey == k;
        if (same && !snap && !test && !N.force && t > N.liveUntil) return;
        N.lastKey = k;
    }
    N.force = false; N.inFrame = true;
    N.lastDraw = t;
    if (N.gl && SDL_GL_GetCurrentContext() != N.gl) SDL_GL_MakeCurrent(app.win, N.gl);
    ImGuiContext* mainCtx = ImGui::GetCurrentContext();
    ImFont* mainBold = g_bold;
    ImGui::SetCurrentContext(N.ctx);
    g_bold = N.bold;
    {   // тема, акцент или масштаб интерфейса поменялись — обновить стиль и здесь
        static float key = -1;
        static int font = app.uiFont;
        if (font != app.uiFont) {   // шрифт сменили — и здесь тот же
            font = app.uiFont;
            ImGui::GetIO().Fonts->Clear();
            ImFont* body = loadUiFont(false);
            ImGui::GetIO().FontDefault = body ? body : ImGui::GetIO().Fonts->AddFontDefault();
            N.bold = g_bold = loadUiFont(true);
        }
        float k = (app.dark ? 1000.f : 0.f) + app.uiScale * 10 + app.accent[0] + app.accent[1] * 3 + app.accent[2] * 7;
        if (k != key) { key = k; float sc = SDL_GetWindowDisplayScale(app.win); setupStyle((sc > 0 ? sc : 1) * app.uiScale); }
    }
    {   // окно поменяло размер: свой вид остаётся по центру (обзор и так вписывается сам)
        int ow = N.w, oh = N.h;
        SDL_GetWindowSize(N.win, &N.w, &N.h);
        if (ow > 0 && (ow != N.w || oh != N.h)) { N.x += (N.w - ow) * .5f; N.y += (N.h - oh) * .5f; }
    }
    int fbw, fbh; SDL_GetWindowSizeInPixels(N.win, &fbw, &fbh);
    fbw = std::max(1, fbw); fbh = std::max(1, fbh);
    Canvas& cv = app.cv;
    bool broken = false;
    if (N.fb.fbo) {   // буфер мог пропасть (пересоздание холста) — тогда заводим заново
        glBindFramebuffer(GL_FRAMEBUFFER, N.fb.fbo);
        broken = glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
    }
    if (broken || N.fb.w != fbw || N.fb.h != fbh) {   // буфер и текстура окна — под размер окна в пикселях
        if (N.fb.tex) { glDeleteFramebuffers(1, &N.fb.fbo); glDeleteTextures(1, &N.fb.tex); }
        N.fb = makeTex(fbw, fbh, false);
        if (N.tex) SDL_DestroyTexture(N.tex);
        N.tex = SDL_CreateTexture(N.ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, fbw, fbh);
        if (N.tex) SDL_SetTextureBlendMode(N.tex, SDL_BLENDMODE_NONE);   // кадр целиком, без смешивания с тем, что было в окне
    }

    glBindFramebuffer(GL_FRAMEBUFFER, N.fb.fbo);
    glViewport(0, 0, fbw, fbh);
    glDisable(GL_SCISSOR_TEST);
    if (app.dark) glClearColor(.067f, .067f, .075f, 1); else glClearColor(.863f, .863f, .878f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    cv.update();   // холст мог измениться после кадра главного окна
    float vx, vy, vz; bool vf; navView(vx, vy, vz, vf);
    float zx = vz * (vf ? -1 : 1), W = (float)N.w, H = (float)N.h;
    float m[9] = {2 * zx / W, 0, 2 * vx / W - 1, 0, -2 * vz / H, 1 - 2 * vy / H, 0, 0, 1};
    cv.drawView(m, fbw, fbh, vz, app.dark, app.gray, N.fb.fbo);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    {   // рамка того, что видно в главном окне
        WorkArea wa = workArea();
        float pts[4][2] = {{wa.x0, wa.y0}, {wa.x1, wa.y0}, {wa.x1, wa.y1}, {wa.x0, wa.y1}};
        ImVec2 q[4];
        for (int i = 0; i < 4; ++i) { float px, py; toDoc(pts[i][0], pts[i][1], px, py); navToScreen(px, py, q[i].x, q[i].y); }
        for (int i = 0; i < 4; ++i) bg->AddLine(q[i], q[(i + 1) % 4], IM_COL32(255, 255, 255, 220), 3.5f * S);
        for (int i = 0; i < 4; ++i) bg->AddLine(q[i], q[(i + 1) % 4], P.ac, 1.8f * S);
    }
    // мышь по холсту навигатора
    bool overUi = io.WantCaptureMouse;
    ImVec2 mp = io.MousePos;
    if (!overUi && ImGui::IsMouseClicked(0)) { N.dragging = N.mode == 0 ? 1 : 2; N.lmx = mp.x; N.lmy = mp.y; }
    if (!ImGui::IsMouseDown(0)) N.dragging = 0;
    if (N.dragging == 1) { float px, py; navToDoc(mp.x, mp.y, px, py); centerMainOn(px, py); app.uiAnimating = true; }
    if (N.dragging == 2) { N.x += mp.x - N.lmx; N.y += mp.y - N.lmy; N.lmx = mp.x; N.lmy = mp.y; }
    if (!overUi && io.MouseWheel != 0 && mp.x >= 0 && mp.y >= 0 && mp.x < W && mp.y < H) {
        float f = io.MouseWheel > 0 ? 1.2f : 1 / 1.2f;
        if (N.mode == 0) { float cx, cy; mainCenter(cx, cy); zoomAt(cx, cy, app.v.z * f); }
        else {   // свой вид: масштаб вокруг курсора
            float px, py; navToDoc(mp.x, mp.y, px, py);
            N.z = std::clamp(N.z * f, .02f, 32.f);
            float sx, sy; navToScreen(px, py, sx, sy);
            N.x += mp.x - sx; N.y += mp.y - sy;
        }
        app.uiAnimating = true;
    }
    if (!overUi && N.mode == 1 && ImGui::IsMouseDoubleClicked(0)) N.fitOwn = true;
    if (!overUi) ImGui::SetMouseCursor(N.mode == 0 ? ImGuiMouseCursor_Hand : N.dragging ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Arrow);

    // плашка сверху
    ImGui::SetNextWindowPos(ImVec2(W * .5f, 8 * S), ImGuiCond_Always, ImVec2(.5f, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6 * S, 5 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 0));
    ImGui::Begin("##navbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    static const char* modes[2] = {"Весь рисунок", "Свой вид"};
    static const char* tips[2] = {"Уменьшенная копия: рамка — то, что видно в главном окне.\nТяните по картинке — перейти, колесо — масштаб главного окна.",
                                  "Второй вид холста со своим масштабом и отражением.\nТяните — сдвинуть, колесо — масштаб, двойной щелчок — вписать."};
    float segW = std::min(W - 24 * S - (N.mode == 1 ? 80 * S : 0), 300 * S);
    int m0 = N.mode;
    ImGui::BeginGroup();
    if (segmentedEx("navmode", modes, nullptr, tips, 2, &N.mode, std::max(160 * S, segW))) { if (N.mode == 1 && m0 == 0) N.fitOwn = true; }
    ImGui::EndGroup();
    if (N.mode == 1) {
        ImGui::SameLine();
        float bh = ImGui::GetFrameHeight() + 2 * S;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        auto ib = [&](const char* id, Icon ic, bool on, const char* help) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            bool pr = ImGui::InvisibleButton(id, ImVec2(bh, bh));
            float hv = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26);
            dl->AddRectFilled(p, ImVec2(p.x + bh, p.y + bh), on ? withA(P.ac, .18f) : lerpCol(P.fill, P.hv, hv), 8 * S);
            drawIcon(dl, ImVec2(p.x + bh / 2, p.y + bh / 2), 16 * S, ic, on ? P.ac : P.ink);
            tip(help);
            return pr;
        };
        if (ib("nflip", I_FLIP, N.flip, "Отразить второй вид — сразу видно кривизну")) N.flip = !N.flip;
        ImGui::SameLine();
        if (ib("nfit", I_FIT, false, "Вписать весь рисунок")) N.fitOwn = true;
    }
    windowShadow();
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::Render();
    glBindFramebuffer(GL_FRAMEBUFFER, N.fb.fbo);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    N.px.resize(size_t(fbw) * fbh * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, N.fb.fbo);
    glReadPixels(0, 0, fbw, fbh, GL_RGBA, GL_UNSIGNED_BYTE, N.px.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    {   // строки снизу вверх → сверху вниз
        size_t rs = size_t(fbw) * 4;
        N.row.resize(rs);
        for (int y = 0; y < fbh / 2; ++y) {
            uint8_t* a = &N.px[size_t(y) * rs]; uint8_t* b = &N.px[size_t(fbh - 1 - y) * rs];
            std::memcpy(N.row.data(), a, rs); std::memcpy(a, b, rs); std::memcpy(b, N.row.data(), rs);
        }
    }
    if (snap) { *snap = N.px; *sw = fbw; *sh = fbh; }
    if (N.tex) {
        SDL_UpdateTexture(N.tex, nullptr, N.px.data(), fbw * 4);
        SDL_RenderTexture(N.ren, N.tex, nullptr, nullptr);
        SDL_RenderPresent(N.ren);
        if (N.gl) SDL_GL_MakeCurrent(app.win, N.gl);   // показ мог переключить контекст
    }
    {   // курсор — только пока мышь над окном навигатора (он общий для всех окон)
        static SDL_Cursor* cur[3] = {nullptr, nullptr, nullptr};
        if (!cur[0]) { cur[0] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT); cur[1] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER); cur[2] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_MOVE); }
        if (SDL_GetMouseFocus() == N.win) {
            ImGuiMouseCursor mc = ImGui::GetMouseCursor();
            SDL_SetCursor(mc == ImGuiMouseCursor_Hand ? cur[1] : mc == ImGuiMouseCursor_ResizeAll ? cur[2] : cur[0]);
            SDL_ShowCursor();
        }
    }

    g_bold = mainBold;
    ImGui::SetCurrentContext(mainCtx);
    N.inFrame = false;
}

void navSetModeForTest(int m, bool flip) { N.mode = m; N.flip = flip; N.fitOwn = true; if (N.win && flip) SDL_SetWindowSize(N.win, 520, 380); }
