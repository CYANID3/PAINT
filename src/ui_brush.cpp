// Кисти: превью, сетка наборов, настройки инструмента и редактор кисти.
#include "ui_common.h"
#include <functional>

// Превью кисти рисует тот же движок, что и холст: маленький отдельный холст, настоящий мазок с нажимом.
// Перерисовывается только когда меняются настройки кисти или цвет.
static Canvas* g_pv = nullptr;
// Пиксельное перо: волна из чётких квадратиков — увеличенно, как будет на сетке.
static void pixelPreview(const Brush& b) {
    float w = ImGui::GetContentRegionAvail().x, h = 62 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), app.dark ? COLRGB(0x1C, 0x1C, 0x1E) : COLRGB(0xFA, 0xFA, 0xFC), 10 * S);
    float cell = std::clamp(3.f * S + b.size * S, 3.f * S, 12.f * S);
    int n = std::max(1, (int)std::round(b.size));
    ImU32 col = b.erase ? P.mut : ImGui::ColorConvertFloat4ToU32(ImVec4(app.color[0], app.color[1], app.color[2], b.op));
    int cols = (int)((w - 24 * S) / cell), rows = (int)((h - 12 * S) / cell);
    float ox = a.x + (w - cols * cell) / 2, oy = a.y + (h - rows * cell) / 2;
    int lastY = -1;
    for (int i = 0; i < cols; ++i) {   // волна по Брезенхему: в каждом столбце — один ряд
        int y = (int)std::lround((rows - n) * (.5f + .4f * std::sin(i * 6.2831853f / std::max(1, cols - 1))));
        int y0 = lastY < 0 ? y : std::min(y, lastY + 1), y1 = lastY < 0 ? y : std::max(y, lastY - 1);
        if (app.pxPerfect) y0 = y1 = y;
        for (int yy = std::min(y0, y1); yy <= std::max(y0, y1); ++yy)
            for (int k = 0; k < n && yy + k < rows; ++k) for (int m = 0; m < std::min(n, 3); ++m)
                if (i + m < cols && !(b.pxRound && n >= 3 && (k == 0 || k == n - 1) && (m == 0 || m == std::min(n, 3) - 1)))
                    dl->AddRectFilled(ImVec2(ox + (i + m) * cell, oy + (yy + k) * cell), ImVec2(ox + (i + m + 1) * cell, oy + (yy + k + 1) * cell), col);
        lastY = y;
    }
    ImGui::Dummy(ImVec2(w, h));
}

static void brushPreview(const Brush& b) {
    if (b.pixel) { pixelPreview(b); return; }
    float w = ImGui::GetContentRegionAvail().x, h = 62 * S;
    ImVec2 a(std::floor(ImGui::GetCursorScreenPos().x), std::floor(ImGui::GetCursorScreenPos().y));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int W = std::max(16, (int)w), H = std::max(16, (int)h);
    bool selK = b.kind == K_SELPEN || b.kind == K_SELERASE;
    float lum = .3f * app.color[0] + .59f * app.color[1] + .11f * app.color[2];
    bool darkPaper = !b.erase && !selK && b.kind == K_NORMAL && lum > .72f;   // светлую кисть — на тёмной бумаге
    char ck[96];
    std::snprintf(ck, sizeof ck, "|%d|%d|%.3f|%.3f|%.3f|%d", W, H, app.color[0], app.color[1], app.color[2], darkPaper);
    std::string key = brushLine(b) + ck;
    static std::string lastKey;
    if (!g_pv) { g_pv = new Canvas(); if (!g_pv->init()) { delete g_pv; g_pv = nullptr; } else g_pv->speedOverride = .3f; }
    static Uint64 lastT = 0, cost = 0;
    // При перетаскивании ползунка: не чаще 30 раз в секунду, а для тяжёлых (смешивающих) кистей —
    // реже, по времени самой отрисовки: интерфейс остаётся свободным хотя бы 4/5 времени.
    bool due = SDL_GetTicks() - lastT >= std::max<Uint64>(33, cost * 5);
    if (g_pv && key != lastKey && !due) app.uiAnimating = true;
    if (g_pv && key != lastKey && due) {
        lastKey = key;
        lastT = SDL_GetTicks();
        struct Cost { Uint64 t0 = SDL_GetTicks(); Uint64& out; ~Cost() { out = SDL_GetTicks() - t0; } } costMeter{SDL_GetTicks(), cost};
        Canvas& c = *g_pv;
        c.newDoc(W, H, true);
        auto run = [&](const Brush& br, const float col[3], const std::vector<Pt>& pts) {
            c.beginStroke(br, pts[0], col, tipTexture(br.tip));
            for (size_t i = 1; i < pts.size(); ++i) c.moveStroke(pts[i]);
            c.endStroke();
        };
        Brush flat; flat.size = (float)H * 3; flat.hard = 1; flat.sp = .05f; flat.ps = flat.po = false; flat.stab = 0;
        if (darkPaper) { float dk[3] = {.16f, .16f, .17f}; run(flat, dk, {{-10.f, H * .5f, 1}, {W + 10.f, H * .5f, 1}}); }
        if (b.kind != K_NORMAL && !selK) {   // смешивающие кисти: зелёная и красная полосы, по ним — мазок
            Brush band = flat; band.size = H * .5f;
            float g[3] = {.16f, .78f, .24f}, r[3] = {.9f, .16f, .12f};
            run(band, g, {{-10.f, H * .82f, 1}, {W * .5f, H * .82f, 1}});
            run(band, r, {{W * .5f, H * .82f, 1}, {W + 10.f, H * .82f, 1}});
        }
        Brush br = b;
        br.stab = 0;
        if (selK) { br.kind = K_NORMAL; br.erase = false; }
        float base = std::min(b.size, H * .6f);
        if (!b.tip.empty() && b.sp > .5f) base = std::min(b.size, H * .5f);   // штампы — целиком
        br.size = base;
        std::vector<Pt> pts;
        if (b.single) pts = {{W * .5f, H * .5f, .9f}};
        else {
            int n = 120;
            float x0 = 14 * S + base * .3f, x1 = W - 14 * S - base * .3f;
            for (int i = 0; i <= n; ++i) {
                float t = i / (float)n;
                float pr = std::pow(std::sin(t * PI), .7f);   // нажим: плавно давим и отпускаем
                pts.push_back({x0 + (x1 - x0) * t, H * .5f + std::sin(t * 2 * PI) * H * .16f, std::max(.02f, pr)});
            }
        }
        float ink[3] = {app.color[0], app.color[1], app.color[2]};
        if (selK) { ink[0] = .25f; ink[1] = .45f; ink[2] = .9f; }
        if (b.erase) {   // ластик: сначала полоса, потом стираем её
            Brush band = flat; band.size = H * .45f;
            float gr[3] = {.55f, .55f, .6f};
            run(band, gr, {{-10.f, H * .5f, 1}, {W + 10.f, H * .5f, 1}});
        }
        run(br, ink, pts);
        c.update();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    if (g_pv) dl->AddImageRounded((ImTextureID)(intptr_t)g_pv->compTex(), a, ImVec2(a.x + W, a.y + H), ImVec2(0, 1), ImVec2(1, 0), IM_COL32_WHITE, 8 * S);
    else dl->AddRectFilled(a, ImVec2(a.x + W, a.y + H), IM_COL32(247, 247, 249, 255), 8 * S);
    dl->AddRect(a, ImVec2(a.x + W, a.y + H), P.sep, 8 * S);
    ImGui::Dummy(ImVec2(w, h));
}

static void fillOptions() {
    grpBegin("fill");
    if (slider("Допуск", &app.fillTol, 0, 1, "%.0f%%", app.fillTol * 100, "Насколько похожие по цвету пиксели захватывать.\n0% — только точно такой же цвет, больше — шире.")) saveSettings();
    if (slider("Непрозрачность", &app.fillOp, .01f, 1, "%.0f%%", app.fillOp * 100, "Прозрачность заливки")) saveSettings();
    float g = (float)app.fillGrow;
    if (slider("Расширить край", &g, 0, 4, app.fillGrow ? "%.0f px" : "нет", g, "Заливка заходит под линию на столько пикселей.\nУбирает светлую кайму у сглаженных краёв.")) { app.fillGrow = (int)std::lround(g); saveSettings(); }
    float gp = (float)app.fillGap;
    if (slider("Закрыть зазоры", &gp, 0, 20, app.fillGap ? "до %.0f px" : "нет", gp * 2,
               "Заливка не протекает через дырки в линии такого размера.\nЛиния нарисована не до конца — всё равно зальётся только внутри.")) { app.fillGap = (int)std::lround(gp); saveSettings(); }
    hairline();
    caption("Границы берутся с");
    static const char* srcs[2] = {"Этого слоя", "Всего рисунка"};
    static const char* stips[2] = {"Граница — только по рисунку на текущем слое", "Граница — по всему видимому рисунку (заливать под линиями на другом слое)"};
    if (segmentedEx("fsrc", srcs, nullptr, stips, 2, &app.fillSrc, ImGui::GetContentRegionAvail().x)) saveSettings();
    grpEnd();
    hint("Щёлкните внутри области — она зальётся основным цветом.\nОбведите пером или мышью — зальётся обведённое (заливка лассо).");
}

static void vecEraseMode() {
    caption("Ластик на векторном слое стирает");
    static const char* em[2] = {"До пересечения", "Линию целиком"};
    static const char* et[2] = {"Задетая линия стирается до ближайших пересечений с другими линиями —\nудобно убирать «хвосты» на стыках", "Задетая линия удаляется вся"};
    int m = app.cv.vecEraseWhole ? 1 : 0;
    if (segmentedEx("vem", em, nullptr, et, 2, &m, ImGui::GetContentRegionAvail().x)) { app.cv.vecEraseWhole = m == 1; saveSettings(); }
}

static void vecOptions() {
    Canvas& cv = app.cv;
    grpBegin("vec");
    if (cv.layers.empty() || !cv.active().vec) {
        caption("Выбран обычный слой");
        if (pushButton("Новый векторный слой", ImGui::GetContentRegionAvail().x, I_VLAYER, true)) runAction("lVec");
        grpEnd();
        hint("Правка линий работает на векторном слое: там каждая линия остаётся линией —\nеё можно сдвинуть, сделать толще или тоньше, перекрасить, стереть до пересечения.");
        return;
    }
    int n = vecSelValid() ? (int)app.vecSel.size() : 0;
    char cap[64];
    if (n) std::snprintf(cap, sizeof cap, "Выбрано линий: %d", n); else std::snprintf(cap, sizeof cap, "Линий на слое: %d", (int)cv.active().vs.size());
    caption(cap);
    ImGui::BeginDisabled(!n);
    if (slider("Толщина", &app.vecWidth, .1f, 4, "%.0f%%", app.vecWidth * 100, "Толщина выбранных линий относительно нынешней.\nОтпустите — изменение запишется в историю.", true)) vecWidthLive(app.vecWidth, false);
    float sp = 6 * S, bw = (ImGui::GetContentRegionAvail().x - sp) / 2;
    if (pushButton("Перекрасить", bw, I_PALETTE)) vecRecolorSel();
    tip("Выбранные линии — основным цветом");
    ImGui::SameLine(0, sp);
    if (pushButton("Удалить", bw, I_TRASH)) vecDeleteSel();
    tip("Удалить выбранные линии (Delete)");
    ImGui::EndDisabled();
    if (pushButton(n ? "Снять выбор" : "Выбрать все линии", ImGui::GetContentRegionAvail().x)) { if (n) vecSelClear(); else vecSelectAll(); }
    hairline();
    vecEraseMode();
    grpEnd();
    hint("Щёлкните линию — выбрать, с Shift — добавить. Тяните — двигать.\nРамка по пустому месту — выбрать несколько. Delete — удалить.");
}

static void smallButtons(std::initializer_list<std::pair<const char*, const char*>> items, int perRow) {
    float sp = 6 * S;
    float bw = (ImGui::GetContentRegionAvail().x - sp * (perRow - 1)) / perRow;
    int i = 0;
    for (auto& it : items) {
        if (i % perRow) ImGui::SameLine(0, sp);
        if (pushButton(it.first, bw)) runAction(it.second);
        std::string k = app.binds[it.second];
        if (!k.empty()) tip(comboHuman(k));
        ++i;
    }
}

static void selectOptions() {
    grpBegin("sel");
    static const Icon mi[4] = {I_SELECT, I_ELLIPSE, I_LASSO, I_WAND};
    static const char* mt[4] = {"Прямоугольник", "Овал", "Лассо", "Волшебная палочка"};
    caption("Форма");
    segmentedEx("selmode", nullptr, mi, mt, 4, &app.selMode, ImGui::GetContentRegionAvail().x);
    caption("Режим");
    static const char* ops[] = {"Заменить", "Добавить", "Вычесть"};
    static const char* opt[] = {"Новое выделение вместо старого", "Добавить к выделению (или держите Shift)", "Вычесть из выделения (или держите Alt)"};
    segmentedEx("selop", ops, nullptr, opt, 3, &app.selOp, ImGui::GetContentRegionAvail().x);
    if (app.selMode == 3) {
        hairline();
        if (slider("Допуск", &app.wandTol, 0, 1, "%.0f%%", app.wandTol * 100, "Насколько похожие по цвету пиксели захватывать")) saveSettings();
        if (toggle("По всем слоям", &app.wandAll, "Включено — граница по всему видимому рисунку, выключено — по текущему слою")) saveSettings();
    }
    grpEnd();
    ImGui::Dummy(ImVec2(0, 2 * S));
    grpBegin("selact");
    smallButtons({{"Выделить всё", "selAll"}}, 1);
    if (app.cv.hasSel()) {   // край выделения: шире, уже, мягче
        hairline();
        caption("Край выделения");
        if (slider("На сколько", &app.selEdge, 1, 300, "%.0f px", app.selEdge, "Сколько пикселей добавить, убрать или растушевать", true)) saveSettings();
        smallButtons({{"Шире", "selGrow"}, {"Уже", "selShrink"}, {"Мягче", "selFeather"}}, 3);
        hint("«Мягче» — растушёвка: у края выделения рисунок плавно сходит на нет, без резкой границы.");
    }
    if (app.cv.hasSel()) { const Rect& r = app.cv.selBox; char b[64]; std::snprintf(b, sizeof b, "Выделено %d × %d", r.w(), r.h()); hint(b); }
    grpEnd();
}

Icon brushKindIcon(const Brush& b) {
    if (b.pixel && !b.erase) return I_PIXEL;
    if (b.erase) return I_ERASER;
    if (b.kind == K_MIX) return I_OPACITY;
    if (b.kind == K_PAINT) return b.mix > .6f ? I_OPACITY : I_PAINT;   // акварель — капля, масло и гуашь — кисть с краской
    if (b.kind == K_SMUDGE) return I_SMUDGE;
    if (b.kind == K_SELPEN) return I_SELBRUSH;
    if (b.kind == K_SELERASE) return I_SELECT;
    if (b.kind == K_BLUR) return I_BLUR;
    bool stamp = !b.tip.empty() && (b.single || b.sp >= .4f);   // штамп — это отдельные отпечатки, а не сплошная линия
    if (stamp) return b.keep ? I_IMAGE : I_STAR;
    if (b.hard < .15f && b.size >= 60) return I_AIRBRUSH;          // мягкий широкий — аэрограф
    if (b.ratio < .3f) return b.op < .9f ? I_MARKER : I_FEATHER;    // скошенный: маркер или каллиграфическое перо
    if (b.grain >= .5f && b.size <= 12) return I_PENCIL;            // мелкое зерно — карандаш
    return b.size <= 16 ? I_PICKPEN : I_BRUSH;
}

bool g_showLibrary = false;   // окно библиотеки (рисуется в ui.cpp)
void openLibrary() { g_showLibrary = true; }

static std::string brushKey(int i) {
    const Brush& b = app.brushes[i];
    if (app.capture == "brush#" + std::to_string(i)) return "…";
    if (!b.key.empty()) return b.key;
    if (b.erase && b.name == "Ластик") return app.binds["eraser"];
    return "";
}

static std::vector<std::string> brushSets() {
    std::vector<std::string> v;
    for (auto& b : app.brushes) if (std::find(v.begin(), v.end(), b.set) == v.end()) v.push_back(b.set);
    return v;
}

static int g_renameBrush = -1;
static char g_brushName[64];

// Ячейка кисти как в SAI: название сверху, значок снизу справа; правая кнопка — меню.
static void brushCell(int i, float w, float h) {
    Brush& b = app.brushes[i];
    ImGui::PushID(i);
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool on = i == app.cur && curTool() == "draw";
    if (ImGui::InvisibleButton("c", ImVec2(w, h))) { if (app.place.active) placeCommit(); selectBrush(i); }
    bool hov = ImGui::IsItemHovered();
    if (hov && ImGui::IsMouseDoubleClicked(0)) { selectBrush(i); app.showStudio = true; ImGui::CloseCurrentPopup(); }   // двойной щелчок — редактор кисти
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26), o = anim(ImGui::GetItemID() + 7, on ? 1.f : 0.f, 22);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(lerpCol(P.fill, P.hv, hv), withA(P.ac, 1), o * .16f), 8 * S);
    if (o > 0) dl->AddRect(a, ImVec2(a.x + w, a.y + h), withA(P.ac, o), 8 * S, 0, 1.6f * S);
    float fs = ImGui::GetFontSize() * .86f;
    dl->PushClipRect(a, ImVec2(a.x + w - 2 * S, a.y + h), true);
    // название в две строки, если длинное
    std::string nm = b.name, l1 = nm, l2;
    if (ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, nm.c_str()).x > w - 10 * S) {
        size_t sp = nm.find(' ');
        if (sp != std::string::npos) { l1 = nm.substr(0, sp); l2 = nm.substr(sp + 1); }
    }
    ImU32 tc = lerpCol(P.ink, P.ac, o);
    ImFont* nf = on && g_bold ? g_bold : ImGui::GetFont();
    {   // длинное слово без пробела — чуть мельче, чтобы влезло целиком
        float lw = std::max(nf->CalcTextSizeA(fs, 1e9f, 0, l1.c_str()).x, l2.empty() ? 0.f : nf->CalcTextSizeA(fs, 1e9f, 0, l2.c_str()).x);
        if (lw > w - 12 * S) fs = std::max(fs * .72f, fs * (w - 12 * S) / lw);
    }
    dl->AddText(nf, fs, ImVec2(a.x + 7 * S, a.y + 5 * S), tc, l1.c_str());
    if (!l2.empty()) dl->AddText(nf, fs, ImVec2(a.x + 7 * S, a.y + 5 * S + fs), tc, l2.c_str());
    dl->PopClipRect();
    TipTex tt = b.tip.empty() ? TipTex{} : tipTexture(b.tip);
    ImVec2 ic(a.x + w - 14 * S, a.y + h - 13 * S);
    bool stampLook = !b.tip.empty() && (b.single || b.sp >= .4f);   // картинку отпечатка показываем только у штампов
    if (tt.mask && !b.erase && stampLook) dl->AddImage((ImTextureID)(intptr_t)(b.keep ? tt.color : tt.mask), ImVec2(ic.x - 10 * S, ic.y - 10 * S), ImVec2(ic.x + 10 * S, ic.y + 10 * S),
                                          ImVec2(0, 0), ImVec2(1, 1), b.keep ? IM_COL32_WHITE : tc);
    else drawIcon(dl, ic, 15 * S, brushKindIcon(b), tc);
    std::string k = brushKey(i);
    if (!k.empty()) dl->AddText(ImGui::GetFont(), fs * .9f, ImVec2(a.x + 7 * S, a.y + h - fs - 4 * S), P.mut, k.c_str());
    if (hov) tip((b.name + (k.empty() ? "" : "  —  клавиша " + k) + "\nДвойной щелчок — настроить. Правая кнопка — переименовать, клавиша, копия, удалить").c_str());
    if (app.testPop == "brushctx" && i == app.cur) { ImGui::OpenPopup("ctx"); app.testPop.clear(); }
    if (ImGui::BeginPopupContextItem("ctx")) {
        windowShadow();
        popHeader(b.name.c_str());
        if (popItem(I_PICKPEN, "Переименовать…")) { g_renameBrush = i; std::snprintf(g_brushName, sizeof g_brushName, "%s", b.name.c_str()); ImGui::CloseCurrentPopup(); }
        if (popItem(I_KEYS, "Назначить клавишу…", k.c_str())) { app.capture = "brush#" + std::to_string(i); app.capturePend.clear(); showToast("Нажмите клавишу для кисти «" + b.name + "». Esc — отмена, Backspace — убрать"); ImGui::CloseCurrentPopup(); }
        if (popItem(I_COPY, "Копия")) { Brush c = b; c.name += " 2"; c.key.clear(); app.brushes.insert(app.brushes.begin() + i + 1, c); selectBrush(i + 1); saveSettings(); ImGui::CloseCurrentPopup(); }
        auto sets = brushSets();
        if (sets.size() > 1) {
            popSep();
            popHeader("Перенести в набор");
            for (auto& st : sets) if (st != b.set && popItem(I_FOLDER, st.c_str())) { b.set = st; saveSettings(); ImGui::CloseCurrentPopup(); }
        }
        popSep();
        if (popItem(I_TRASH, "Удалить", nullptr, false, app.brushes.size() > 1)) {
            app.brushes.erase(app.brushes.begin() + i);
            app.cur = std::clamp(app.cur >= i ? app.cur - 1 : app.cur, 0, (int)app.brushes.size() - 1);
            if (app.prev >= (int)app.brushes.size() || app.brushes[app.prev].erase) app.prev = 0;
            saveSettings();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

// Набор кистей: вкладки наборов и сетка ячеек, как в SAI.
void brushesSection() {
    auto sets = brushSets();
    if (std::find(sets.begin(), sets.end(), app.brushSet) == sets.end()) app.brushSet = sets.empty() ? "Основные" : sets[0];
    grpBegin("brushes");
    {   // наборы — ровная сетка одинаковых сегментов (как сегментный переключатель macOS), справа «+»
        float fh = ImGui::GetFrameHeight() + 4 * S, full = ImGui::GetContentRegionAvail().x;
        float gw = full;
        int n = (int)sets.size(), cols = std::max(1, n);
        ImFont* bf = g_bold ? g_bold : ImGui::GetFont();
        float fs = ImGui::GetFontSize() * .93f, maxW = 0;
        for (auto& st : sets) maxW = std::max(maxW, bf->CalcTextSizeA(fs, 1e9f, 0, st.c_str()).x);
        while (cols > 1 && gw / cols < maxW * .8f + 10 * S) cols = cols > 2 ? (cols + 1) / 2 : 1;   // лучше чуть уменьшить шрифт, чем ставить в столбик
        int rows = (n + cols - 1) / cols;
        float cw = gw / cols, gh = rows * fh;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + gw, a.y + gh), P.fill, 9 * S);
        int cur = 0;
        for (int q = 0; q < n; ++q) if (sets[q] == app.brushSet) cur = q;
        float px = anim(ImGui::GetID("##setx"), (float)(cur % cols), 22), py = anim(ImGui::GetID("##sety"), (float)(cur / cols), 22);
        {   // белая «таблетка» выбранного набора плавно переезжает
            ImVec2 p0(a.x + px * cw + 2 * S, a.y + py * fh + 2 * S), p1(p0.x + cw - 4 * S, p0.y + fh - 4 * S);
            dl->AddRectFilled(ImVec2(p0.x, p0.y + 1 * S), ImVec2(p1.x, p1.y + 1 * S), IM_COL32(0, 0, 0, app.dark ? 70 : 22), 7 * S);
            dl->AddRectFilled(p0, p1, app.dark ? COLRGB(0x5A, 0x5A, 0x60) : IM_COL32_WHITE, 7 * S);
        }
        for (int q = 0; q < n; ++q) {
            int c = q % cols, r = q / cols;
            ImVec2 o(a.x + c * cw, a.y + r * fh);
            ImGui::SetCursorScreenPos(o);
            ImGui::PushID(q);
            if (ImGui::InvisibleButton("set", ImVec2(cw, fh)) && q != cur) { app.brushSet = sets[q]; saveSettings(); }
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            bool on = q == cur;
            ImFont* f = on ? bf : ImGui::GetFont();
            float tfs = fs;
            ImVec2 ts = f->CalcTextSizeA(tfs, 1e9f, 0, sets[q].c_str());
            if (ts.x > cw - 10 * S) { tfs *= (cw - 10 * S) / ts.x; ts = f->CalcTextSizeA(tfs, 1e9f, 0, sets[q].c_str()); }
            dl->AddText(f, tfs, ImVec2(std::floor(o.x + (cw - ts.x) / 2), std::floor(o.y + (fh - ts.y) / 2)), on || hov ? P.ink : lerpCol(P.ink, P.mut, .45f), sets[q].c_str());
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + gh));
        ImGui::Dummy(ImVec2(full, 2 * S));
    }
    float sp = 4 * S, fw = ImGui::GetContentRegionAvail().x;
    int cols = std::max(3, (int)(fw / (76 * S)));
    float cw = (fw - sp * (cols - 1)) / cols, ch = 46 * S;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, sp));
    int n = 0;
    for (int i = 0; i < (int)app.brushes.size(); ++i) {
        if (app.brushes[i].set != app.brushSet) continue;
        if (n % cols) ImGui::SameLine();
        brushCell(i, cw, ch);
        ++n;
    }
    {   // последняя плитка — «+»: новая кисть, библиотека, наборы
        if (n % cols) ImGui::SameLine();
        ImVec2 pb = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##add", ImVec2(cw, ch))) ImGui::OpenPopup("##newbrush");
        float h2 = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 lc = lerpCol(P.mut, P.ink, h2);
        if (h2 > 0) dl->AddRectFilled(pb, ImVec2(pb.x + cw, pb.y + ch), withA(P.fill, h2), 8 * S);
        dashRoundRect(dl, pb, ImVec2(pb.x + cw, pb.y + ch), 8 * S, withA(lc, .55f), 1.2f * S, 4 * S, 3.5f * S);   // пунктирная рамка
        drawIcon(dl, ImVec2(pb.x + cw / 2, pb.y + ch / 2), 18 * S, I_PLUS, lc);
        tip("Новая кисть или штамп, библиотека, наборы");
    }
    ImGui::PopStyleVar();
    if (app.testPop == "newbrush") { ImGui::OpenPopup("##newbrush"); app.testPop.clear(); }
    if (ImGui::BeginPopup("##newbrush")) {
        windowShadow();
        popHeader("Новая кисть");
        if (popItem(I_COPY, "Копия текущей")) { Brush c = app.brushes[app.cur]; c.name += " 2"; c.key.clear(); c.set = app.brushSet; app.brushes.push_back(c); selectBrush((int)app.brushes.size() - 1); saveSettings(); ImGui::CloseCurrentPopup(); }
        if (popItem(I_IMAGE, "Кисть из картинки…")) { openFileDialog(5); ImGui::CloseCurrentPopup(); }
        tip("Форма отпечатка — из вашей картинки: тёмное = краска. Рисует текущим цветом.");
        if (popItem(I_STAR, "Штамп из картинки…")) { openFileDialog(6); ImGui::CloseCurrentPopup(); }
        tip("Картинка ставится как есть, в своих цветах. Один клик — один отпечаток.");
        popSep();
        popHeader("Наборы");
        if (popItem(I_FOLDERPLUS, "Новый набор")) {
            std::string nm = "Набор";
            for (int k = 2; std::find(sets.begin(), sets.end(), nm) != sets.end(); ++k) nm = "Набор " + std::to_string(k);
            Brush c = app.brushes[app.cur]; c.name += " 2"; c.key.clear(); c.set = nm;
            app.brushes.push_back(c); app.brushSet = nm; selectBrush((int)app.brushes.size() - 1); saveSettings();
            showToast("Набор «" + nm + "» создан. Переносите в него кисти правой кнопкой");
            ImGui::CloseCurrentPopup();
        }
        if (popItem(I_LAYERS, "Библиотека кистей…")) { g_showLibrary = true; ImGui::CloseCurrentPopup(); }
        if (popItem(I_FOLDER, "Загрузить набор из файла…")) { openFileDialog(9); ImGui::CloseCurrentPopup(); }
        if (popItem(I_IMPORT, "Импорт кистей Photoshop (.abr)…")) { openFileDialog(11); ImGui::CloseCurrentPopup(); }
        tip("Кисти-отпечатки из Photoshop станут новым набором.\nМожно и просто перетащить .abr в окно.");
        if (popItem(I_SAVE, "Сохранить кисти в файл…")) { exportBrushes(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (g_renameBrush >= 0) { ImGui::OpenPopup("##rename"); }
    if (ImGui::BeginPopup("##rename")) {
        ImGui::TextDisabled("Название кисти");
        ImGui::SetNextItemWidth(220 * S);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool ok = ImGui::InputText("##nm", g_brushName, sizeof g_brushName, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ok && g_renameBrush < (int)app.brushes.size()) {
            std::string nm = g_brushName;
            for (auto& c : nm) if (c == '\t' || c == '\n' || c == '|') c = ' ';
            if (!nm.empty()) app.brushes[g_renameBrush].name = nm;
            saveSettings();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!ImGui::IsPopupOpen("##rename")) g_renameBrush = -1;
    grpEnd();
}

// Свойства выбранной кисти (или настройки заливки и выделения, когда выбраны они).
static void liquifyOptions() {
    grpBegin("liq");
    static const Icon mi[4] = {I_LQPUSH, I_LQBLOAT, I_LQPINCH, I_LQTWIRL};
    static const char* mt[4] = {"Сдвиг — тянуть рисунок за пером", "Раздуть — держите перо на месте", "Сжать — держите перо на месте", "Закрутить — держите на месте, Alt — в другую сторону"};
    static const char* mn[4] = {"Сдвиг", "Раздуть", "Сжать", "Закрутить"};
    caption("Режим");
    if (segmentedEx("liqmode", nullptr, mi, mt, 4, &app.liqMode, ImGui::GetContentRegionAvail().x)) saveSettings();
    {   // подпись выбранного режима — чтобы не гадать по значку
        float fw = ImGui::GetContentRegionAvail().x, cw = fw / 4;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float fs = ImGui::GetFontSize() * .82f;
        for (int i = 0; i < 4; ++i) {
            ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, mn[i]);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x + i * cw + (cw - ts.x) / 2, a.y), i == app.liqMode ? P.ink : P.mut, mn[i]);
        }
        ImGui::Dummy(ImVec2(fw, fs + 2 * S));
    }
    hairline();
    if (slider("Размер", &app.liqSize, 5, 2000, "%.0f px", app.liqSize, "Диаметр области, которую двигаем. Быстро: [ и ]", true)) saveSettings();
    if (slider("Сила", &app.liqStrength, .05f, 1, "%.0f%%", app.liqStrength * 100, "Как сильно и быстро меняется рисунок")) saveSettings();
    grpEnd();
    hint(app.liqMode == 0 ? "Ведите пером — рисунок плывёт следом. Один мазок — один шаг отмены, Esc — отменить мазок."
                          : "Прижмите перо и держите: эффект нарастает. Можно вести. Esc — отменить мазок.");
}

static void gradientOptions() {
    grpBegin("grad");
    static const char* modes[3] = {"Линейный", "Круговой", "Зеркальный"};
    caption("Тип");
    if (segmented("gmode", modes, 3, &app.gradMode, ImGui::GetContentRegionAvail().x)) saveSettings();
    caption("Переход");
    static const char* to[2] = {"Во второй цвет", "В прозрачный"};
    int t = app.gradToClear ? 1 : 0;
    if (segmented("gto", to, 2, &t, ImGui::GetContentRegionAvail().x)) { app.gradToClear = t == 1; saveSettings(); }
    hairline();
    slider("Непрозрачность", &app.gradOp, .01f, 1, "%.0f%%", app.gradOp * 100, "Насколько плотно ложится градиент");
    grpEnd();
    hint("Потяните по холсту от начала к концу. Цвета — основной и второй (X — поменять). Работает внутри выделения.");
}

// ── Настройки кисти по разделам: панель показывает главное, редактор кисти — всё ──
// Слово вместо чисел: выбор слова ставит ползунки под ним, движение ползунка подсвечивает ближайшее слово.
static void wordRow(const char* id, const char* label, const char* const* opts, int n, int cur, const std::function<void(int)>& set) {
    caption(label);
    int v = cur;
    if (segmented(id, opts, n, &v, ImGui::GetContentRegionAvail().x)) { set(v); saveSettings(); }
}
static void bsMain(Brush& b) {
    if (b.tip.empty() && b.kind == K_NORMAL) {
        static const char* edge[3] = {"Чёткий", "Обычный", "Мягкий"};
        wordRow("wedge", "Край", edge, 3, b.hard > .85f ? 0 : b.hard > .45f ? 1 : 2, [&](int i) { b.hard = i == 0 ? .95f : i == 1 ? .7f : .25f; });
    }
    if (!b.erase) {
        static const char* paint[3] = {"Плотно", "Прозрачно", "Слоями"};
        wordRow("wpaint", "Краска", paint, 3, b.flow < .5f ? 2 : b.op < .85f ? 1 : 0, [&](int i) {
            if (i == 0) { b.op = 1; b.flow = 1; } else if (i == 1) { b.op = .6f; b.flow = 1; } else { b.op = 1; b.flow = .25f; }
        });
    }
    hairline();
    slider("Размер", &b.size, 1, 2000, b.size < 10 ? "%.1f px" : "%.0f px", b.size, "Диаметр кисти в пикселях холста.\nБыстро: [ и ] или зажать Ctrl+Shift и вести влево-вправо.", true);
    slider("Непрозрачность", &b.op, .01f, 1, "%.0f%%", b.op * 100, "Насколько плотным получится весь мазок целиком.");
    if (b.kind == K_SMUDGE) {
        slider("Сила", &b.mix, 0, 1, "%.0f%%", b.mix * 100, "Насколько сильно палец сдвигает краску");
        slider("Длина мазка", &b.persist, 0, .98f, "%.0f%%", b.persist * 100, "Как далеко тянется краска");
    } else if (b.kind == K_PAINT) {
        slider("Смешивание", &b.mix, 0, 1, "%.0f%%", b.mix * 100, "Сколько краски с холста кисть подхватывает и смешивает со своей.\n0% — чистый цвет кисти.");
        slider("Длина смешивания", &b.persist, 0, .98f, "%.0f%%", b.persist * 100, "Как долго подхваченная краска остаётся в кисти");
    } else if (b.kind == K_BLUR) {
        slider("Сила размытия", &b.mix, 0, 1, "%.0f%%", b.mix * 100, "Радиус размытия относительно размера кисти");
    }
    slider("Плотность", &b.flow, .01f, 1, "%.0f%%", b.flow * 100, "Сколько краски даёт каждый отпечаток.\nМеньше — мазок мягкий и набирается, если водить по одному месту.");
}
static void bsEdge(Brush& b) {
    if (!b.tip.empty()) return;
    float soft = 1 - b.hard;
    if (slider("Размытие края", &soft, 0, 1, "%.0f%%", soft * 100, "0% — чёткий край, как у ручки.\n100% — мягкий, растушёванный, как у аэрографа.")) b.hard = 1 - soft;
}
// Кривая нажима: как сила нажатия превращается в толщину и плотность. Тянуть мышью вверх — мягче.
static void pressureCurve(Brush& b) {
    float w = ImGui::GetContentRegionAvail().x, h = std::min(w * .55f, 150 * S);
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("curve", ImVec2(w, h));
    if (ImGui::IsItemActive()) {
        float dy = ImGui::GetIO().MouseDelta.y;
        b.pcurve = std::clamp(b.pcurve * std::pow(1.01f, dy), .25f, 4.f);
    }
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    tip("Потяните вверх — мягче (легко получить толстую линию), вниз — жёстче.\nДвойной щелчок — прямая.");
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) b.pcurve = 1;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.fill, 8 * S);
    for (int i = 1; i < 4; ++i) {
        dl->AddLine(ImVec2(a.x + w * i / 4, a.y + 4 * S), ImVec2(a.x + w * i / 4, a.y + h - 4 * S), P.sep, 1);
        dl->AddLine(ImVec2(a.x + 4 * S, a.y + h * i / 4), ImVec2(a.x + w - 4 * S, a.y + h * i / 4), P.sep, 1);
    }
    dl->AddLine(ImVec2(a.x + 6 * S, a.y + h - 6 * S), ImVec2(a.x + w - 6 * S, a.y + 6 * S), withA(P.mut, .4f), 1);
    std::vector<ImVec2> pts;
    for (int i = 0; i <= 48; ++i) {
        float x = i / 48.f, y = std::pow(x, b.pcurve);
        pts.push_back(ImVec2(a.x + 6 * S + x * (w - 12 * S), a.y + h - 6 * S - y * (h - 12 * S)));
    }
    dl->AddPolyline(pts.data(), (int)pts.size(), P.ac, 0, 2.5f * S);
    if (app.penIn) {   // живая отметка: где сейчас нажим пера
        float x = std::clamp(app.penP, 0.f, 1.f), y = std::pow(x, b.pcurve);
        dl->AddCircleFilled(ImVec2(a.x + 6 * S + x * (w - 12 * S), a.y + h - 6 * S - y * (h - 12 * S)), 5 * S, P.ac, 16);
        app.uiAnimating = true;
    }
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * .8f, ImVec2(a.x + 8 * S, a.y + h - 6 * S - ImGui::GetFontSize()), P.mut, "слабо");
    float tw = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * .8f, 1e9f, 0, "сильно").x;
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * .8f, ImVec2(a.x + w - 8 * S - tw, a.y + h - 6 * S - ImGui::GetFontSize()), P.mut, "сильно");
}
static void bsPressure(Brush& b) {
    {
        static const char* pr[3] = {"Лёгкий", "Обычный", "Твёрдый"};
        wordRow("wpress", "Нажим", pr, 3, b.pcurve < .8f ? 0 : b.pcurve < 1.35f ? 1 : 2, [&](int i) { b.pcurve = i == 0 ? .6f : i == 1 ? 1.f : 1.7f; });
        hint("Лёгкий — толстая линия даже при слабом нажиме, твёрдый — надо нажимать сильнее.");
        hairline();
    }
    toggle("Нажим — толщина", &b.ps, "Толщина линии зависит от силы нажима пера");
    if (b.ps) slider("Толщина при слабом нажиме", &b.minSize, 0, 1, "%.0f%%", b.minSize * 100,
                     "Насколько тонкой становится линия, если едва касаться.\n0% — сходит на нет (как G-перо), 100% — нажим не влияет.");
    toggle("Нажим — плотность", &b.po, "Прозрачность линии зависит от силы нажима пера");
    if (b.ps || b.po) {
        caption("Кривая нажима этой кисти");
        pressureCurve(b);
        slider("Мягче — жёстче", &b.pcurve, .25f, 4, b.pcurve > .97f && b.pcurve < 1.03f ? "прямая" : "%.2f", b.pcurve,
               "Меньше 1 — мягче: толстую линию легко получить.\nБольше 1 — жёстче: нужен сильный нажим. Общая чувствительность пера — в настройках.", true);
    }
}
static void bsSpeed(Brush& b) {
    float st = (float)b.stab;
    if (slider("Сглаживание линии", &st, 0, 15, b.stab ? "%.0f" : "выкл", st, "Стабилизатор: линия догоняет перо с задержкой и выходит ровнее.")) b.stab = (int)std::lround(st);
    slider("Толщина от скорости", &b.speedSize, -1, 1, b.speedSize > .01f ? "тоньше на %.0f%%" : b.speedSize < -.01f ? "толще на %.0f%%" : "нет", std::fabs(b.speedSize) * 80,
           "Вправо — быстрый штрих тоньше, как у туши и пера.\nВлево — быстрый штрих толще, как у мягкой кисти.");
}
static void bsShape(Brush& b) {
    TipTex tt = tipTexture(b.tip);
    float s = 44 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + s, a.y + s), P.fill, 8 * S);
    if (tt.mask) dl->AddImage((ImTextureID)(intptr_t)(b.keep ? tt.color : tt.mask), ImVec2(a.x + 3 * S, a.y + 3 * S), ImVec2(a.x + s - 3 * S, a.y + s - 3 * S),
                              ImVec2(0, 0), ImVec2(1, 1), b.keep ? IM_COL32_WHITE : P.ink);
    else dl->AddCircleFilled(ImVec2(a.x + s / 2, a.y + s / 2), s * .32f, P.ink);
    ImGui::Dummy(ImVec2(s, s));
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (s - ImGui::GetFrameHeight() - 2 * S) / 2);
    float w2 = b.tip.empty() ? ImGui::GetContentRegionAvail().x : (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    float btnY = ImGui::GetCursorPosY();   // обе кнопки — на одной линии
    if (pushButton(b.tip.empty() ? "Форма из картинки…" : "Картинка…", w2)) openFileDialog(4);
    tip("Взять форму отпечатка из картинки: тёмное = краска");
    if (!b.tip.empty()) {
        ImGui::SameLine();
        ImGui::SetCursorPosY(btnY);
        if (pushButton("Круг", ImGui::GetContentRegionAvail().x)) { b.tip.clear(); b.keep = false; }
        tip("Вернуть обычный круглый отпечаток");
        toggle("Цвета картинки (штамп)", &b.keep, "Включено — отпечаток в цветах самой картинки.\nВыключено — картинка красится текущим цветом.");
        toggle("Один отпечаток за клик", &b.single, "Ставит картинку один раз в месте нажатия, без линии");
    }
    bsEdge(b);
    slider("Сплющенность", &b.ratio, .1f, 1, b.ratio > .99f ? "круг" : "%.0f%%", b.ratio * 100,
           "Плоский наконечник, как у маркера или пера для каллиграфии.\nЛиния толще поперёк наклона и тоньше вдоль.");
    slider("Поворот", &b.angle, -180, 180, "%.0f°", b.angle, "Постоянный наклон отпечатка");
    toggle("Поворачивать по линии", &b.follow, "Отпечаток разворачивается по направлению движения пера");
    toggle("Разброс", &b.spray, "Каждый отпечаток — со своим поворотом, местом, размером и цветом.\nДля листвы, звёзд, брызг, травы.");
    if (b.spray) {   // настройки разброса — только когда он включён; сдвинуты и отмечены чертой слева, чтобы было видно, к чему они
        float ind = 12 * S;
        ImVec2 g0 = ImGui::GetCursorScreenPos();
        ImGui::Indent(ind);
        slider("Случайный поворот", &b.jitter, 0, 1, "%.0f%%", b.jitter * 100, "Насколько случайно поворачивается каждый отпечаток.\n100% — в любую сторону");
        slider("Рассеивание", &b.scatter, 0, 2, "%.0f%%", b.scatter * 100, "Насколько отпечатки разлетаются от линии в стороны");
        slider("Разброс размера", &b.sprSize, 0, 1, "%.0f%%", b.sprSize * 100, "Отпечатки разной величины: от мелких до крупных");
        float cnt = (float)b.sprCount;
        if (slider("Отпечатков за шаг", &cnt, 1, 8, "%.0f", cnt, "Сколько отпечатков ставится сразу — гуще листва и брызги")) b.sprCount = (int)std::lround(cnt);
        if (b.keep) hint("Штамп в цветах картинки: меняется только яркость.");
        else slider("Разброс оттенка", &b.sprHue, 0, 1, "%.0f%%", b.sprHue * 100, "Оттенок гуляет вокруг основного цвета:\nлистья разной зелени, звёзды разных цветов");
        slider("Разброс яркости", &b.sprVal, 0, 1, "%.0f%%", b.sprVal * 100, "Одни отпечатки светлее, другие темнее");
        ImGui::Unindent(ind);
        float gy1 = ImGui::GetCursorScreenPos().y - 4 * S;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(g0.x + 2 * S, g0.y + 2 * S), ImVec2(g0.x + 2 * S, gy1), withA(P.ac, .45f), 2 * S);
    }
    slider("Шаг отпечатков", &b.sp, .02f, 2, "%.0f%%", b.sp * 100, "Расстояние между отпечатками: мало — сплошная линия, много — отдельные штампы");
}
static void bsGrain(Brush& b) {
    slider("Зерно бумаги", &b.grain, 0, 1, b.grain > .005f ? "%.0f%%" : "нет", b.grain * 100,
           "Текстура бумаги в мазке, как у карандаша или мела. Привязана к холсту — не «едет» за кистью.");
    if (b.grain > .005f) slider("Размер зерна", &b.grainScale, .2f, 4, "%.1f×", b.grainScale, "Мельче — графит, крупнее — мел и пастель", true);
    hint("Зерно видно, когда кисть касается бумаги слабо или плотность ниже 100%.");
}
static void bsType(Brush& b) {
    const int show[6] = {K_NORMAL, K_PAINT, K_SMUDGE, K_BLUR, K_SELPEN, K_SELERASE};
    const char* kinds[6] = {"Рисует цветом", "Краска смешивается с холстом", "Палец: размазывает", "Размывает", "Выделяет кистью", "Стирает выделение"};
    int cur = b.kind == K_PAINT ? 1 : b.kind == K_SMUDGE || b.kind == K_MIX ? 2 : b.kind == K_BLUR ? 3 : b.kind == K_SELPEN ? 4 : b.kind == K_SELERASE ? 5 : 0;
    caption("Что делает кисть");
    ImGui::SetNextItemWidth(-1);
    if (comboBegin("##kind", kinds[cur])) {
        for (int i = 0; i < 6; ++i) if (ImGui::Selectable(kinds[i], cur == i)) { b.kind = show[i]; if (show[i] != K_NORMAL) b.erase = false; }
        ImGui::EndCombo();
    }
    if (b.kind == K_SMUDGE || b.kind == K_PAINT || b.kind == K_MIX)
        toggle("Смешивать как краски", &b.pigment, "Включено — как настоящие краски: синий + жёлтый = зелёный.\nВыключено — как свет на экране: синий + жёлтый = серый.");
    if (b.kind == K_NORMAL) toggle("Работает как ластик", &b.erase, "Кисть стирает вместо рисования");
    if (b.kind == K_SELPEN && toggle("Выделять внутри контура", &app.selFill, "Обвели замкнутый контур — выделится и всё внутри него.\nВыключено — только сама линия, как в SAI.")) saveSettings();
}

static void pixelOptions(Brush& b) {   // пиксель-арт: свои настройки
        float sz = std::round(b.size);
        if (slider("Размер", &sz, 1, 32, "%.0f px", sz, "Сторона пера в пикселях холста")) { b.size = std::max(1.f, std::round(sz)); saveSettings(); }
        if (slider("Непрозрачность", &b.op, .05f, 1, "%.0f%%", b.op * 100, "Прозрачность всей линии")) saveSettings();
        hairline();
        if (toggle("Pixel-perfect углы", &app.pxPerfect, "Убирает «двойные» пиксели на изгибах линии —\nлиния в один пиксель получается ровной лесенкой.")) saveSettings();
        if (toggle("Сетка пикселей", &app.pxGrid, "Тонкая сетка по пикселям при масштабе от 600%")) saveSettings();
        if (toggle("Чёткий масштаб", &app.crispZoom, "При увеличении пиксели остаются квадратами, без размытия")) saveSettings();
        caption("Форма пера");
        static const char* shp[2] = {"Квадрат", "Круг"};
        int sh = b.pxRound ? 1 : 0;
        if (segmented("pxshape", shp, 2, &sh, ImGui::GetContentRegionAvail().x)) { b.pxRound = sh == 1; saveSettings(); }
        hint(b.erase ? "Стирает целыми пикселями." : "Ластик в этом режиме тоже стирает по пикселю: клавиша E — «Пикс. ластик».");
}

void brushSection() {
    if (curTool() == "fill") { fillOptions(); return; }
    if (curTool() == "gradient") { gradientOptions(); return; }
    if (curTool() == "liquify") { liquifyOptions(); return; }
    if (curTool() == "select") { selectOptions(); return; }
    if (curTool() == "vecEdit") { vecOptions(); return; }
    Brush& b = app.brushes[app.cur];
    if (!app.cv.layers.empty() && app.cv.active().vec && (b.erase || app.hold == "holdErase")) { grpBegin("vecer"); vecEraseMode(); grpEnd(); ImGui::Dummy(ImVec2(0, 2 * S)); }
    grpBegin("bp");
    brushPreview(b);
    ImGui::Dummy(ImVec2(0, 2 * S));
    if (b.pixel) { pixelOptions(b); grpEnd(); return; }
    bsMain(b);
    bsEdge(b);
    if (b.kind == K_SELPEN && toggle("Выделять внутри контура", &app.selFill, "Обвели замкнутый контур — выделится и всё внутри него.\nВыключено — только сама линия, как в SAI.")) saveSettings();
    ImGui::Dummy(ImVec2(0, 2 * S));
    if (pushButton("Настроить кисть…", ImGui::GetContentRegionAvail().x, I_SETTINGS)) app.showStudio = true;
    tip("Редактор кисти: форма, нажим, скорость, зерно, тип — и холст для проб");
    grpEnd();
}

// ── Редактор кисти (как Brush Studio в Procreate): разделы слева, настройки в середине, холст для проб справа ──
static Canvas* g_pad = nullptr;
void brushStudio() {
    static Brush backup;
    static int backupIdx = -1, section = 0;
    if (!app.showStudio) { backupIdx = -1; return; }
    if (app.testPop == "studioShape") { section = 1; app.testPop.clear(); }
    Brush& b = app.brushes[app.cur];
    if (backupIdx != app.cur) { backup = b; backupIdx = app.cur; }
    ImGui::SetNextWindowSize(ImVec2(940 * S, 600 * S), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(app.winW * .5f, app.winH * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = true;
    bool vis = ImGui::Begin("##studio", &open, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    if (vis) {
        windowShadow();
        ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float sideW = 190 * S, padW = std::max(260 * S, ws.x * .4f);
        // боковая колонка разделов
        dl->AddRectFilled(wp, ImVec2(wp.x + sideW, wp.y + ws.y), P.pn, ImGui::GetStyle().WindowRounding, ImDrawFlags_RoundCornersLeft);
        dl->AddLine(ImVec2(wp.x + sideW, wp.y), ImVec2(wp.x + sideW, wp.y + ws.y), P.sep, 1);
        ImGui::SetCursorPos(ImVec2(16 * S, 16 * S));
        ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.15f);
        ImGui::TextUnformatted("Редактор кисти");
        ImGui::PopFont();
        ImGui::SetCursorPosX(16 * S);
        ImGui::TextDisabled("%s", b.name.c_str());
        ImGui::Dummy(ImVec2(0, 6 * S));
        static const char* secs[] = {"Основное", "Форма", "Нажим", "Скорость и линия", "Зерно бумаги", "Тип кисти"};
        static const Icon sic[] = {I_BRUSH, I_ELLIPSE, I_PEN, I_GAUGE, I_NOISE, I_SETTINGS};
        for (int i = 0; i < 6; ++i) {
            ImGui::SetCursorPosX(8 * S);
            ImVec2 a = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("sec", ImVec2(sideW - 16 * S, 34 * S))) section = i;
            float hv = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26), on = anim(ImGui::GetItemID() + 1, section == i ? 1.f : 0.f, 22);
            ImGui::PopID();
            if (on > 0) dl->AddRectFilled(a, ImVec2(a.x + sideW - 16 * S, a.y + 34 * S), withA(P.ac, .15f * on), 8 * S);
            else if (hv > 0) dl->AddRectFilled(a, ImVec2(a.x + sideW - 16 * S, a.y + 34 * S), withA(P.hv, hv), 8 * S);
            ImU32 c = lerpCol(P.ink, P.ac, on);
            drawIcon(dl, ImVec2(a.x + 18 * S, a.y + 17 * S), 16 * S, sic[i], c);
            dl->AddText(ImVec2(a.x + 34 * S, a.y + (34 * S - ImGui::GetFontSize()) / 2), c, secs[i]);
        }
        // кнопки внизу колонки
        ImGui::SetCursorPos(ImVec2(12 * S, ws.y - 2 * (ImGui::GetFrameHeight() + 2 * S) - 22 * S));
        if (pushButton("Вернуть как было", sideW - 24 * S)) b = backup;
        tip("Отменить все изменения, сделанные в этом окне");
        ImGui::SetCursorPosX(12 * S);
        if (pushButton("Готово", sideW - 24 * S, I_NONE, true)) open = false;
        // середина: настройки раздела
        ImGui::SetCursorPos(ImVec2(sideW + 1, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * S, 16 * S));
        ImGui::BeginChild("settings", ImVec2(ws.x - sideW - padW - 1, ws.y), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        ImGui::PushFont(g_bold, 0);
        ImGui::TextUnformatted(secs[section]);
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 4 * S));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 6 * S));
        grpBegin("sect");
        switch (section) {
        case 0: bsMain(b); bsEdge(b); break;
        case 1: bsShape(b); break;
        case 2: bsPressure(b); break;
        case 3: bsSpeed(b); break;
        case 4: bsGrain(b); break;
        default: bsType(b); break;
        }
        grpEnd();
        ImGui::PopStyleVar();
        ImGui::EndChild();
        // справа: холст для проб
        ImGui::SetCursorPos(ImVec2(ws.x - padW, 0));
        ImGui::BeginChild("padside", ImVec2(padW, ws.y), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImVec2 cp = ImGui::GetCursorScreenPos();
        float m = 14 * S;
        ImVec2 pa(std::floor(cp.x + m), std::floor(cp.y + 46 * S)), pb(std::floor(cp.x + padW - m), std::floor(cp.y + ws.y - m));
        ImGui::SetCursorScreenPos(ImVec2(cp.x + m, cp.y + 12 * S));
        ImGui::TextDisabled("Холст для проб");
        ImGui::SameLine(padW - m - 90 * S);
        static bool clearPad = true, padUsed = false;
        if (pushButton("Очистить", 90 * S - m)) clearPad = true;
        int PW = std::max(32, (int)(pb.x - pa.x)), PH = std::max(32, (int)(pb.y - pa.y));
        static int lastW = 0, lastH = 0;
        if (!g_pad) { g_pad = new Canvas(); if (!g_pad->init()) { delete g_pad; g_pad = nullptr; } }
        if (g_pad && (clearPad || PW != lastW || PH != lastH)) { g_pad->newDoc(PW, PH, true); lastW = PW; lastH = PH; clearPad = false; padUsed = false; }
        ImGui::SetCursorScreenPos(pa);
        ImGui::InvisibleButton("pad", ImVec2((float)PW, (float)PH));
        if (g_pad) {
            ImVec2 mp = ImGui::GetIO().MousePos;
            float pr = app.penIn ? std::pow(std::clamp(app.penP, 0.f, 1.f), app.curve) : 1.f;
            Pt q{mp.x - pa.x, mp.y - pa.y, std::max(.02f, pr)};
            if (ImGui::IsItemActivated()) {
                padUsed = true;
                Brush br = b;
                g_pad->beginStroke(br, q, app.color, tipTexture(br.tip));
            } else if (ImGui::IsItemActive()) g_pad->moveStroke(q);
            else if (ImGui::IsItemDeactivated()) g_pad->endStroke();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_None);
            g_pad->update();
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            dl = ImGui::GetWindowDrawList();
            dl->AddImageRounded((ImTextureID)(intptr_t)g_pad->compTex(), pa, ImVec2(pa.x + PW, pa.y + PH), ImVec2(0, 1), ImVec2(1, 0), IM_COL32_WHITE, 10 * S);
            dl->AddRect(pa, ImVec2(pa.x + PW, pa.y + PH), P.sep, 10 * S);
            if (!padUsed) {
                const char* t = "Попробуйте кисть здесь — изменения\nв настройках видны сразу";
                ImVec2 ts = ImGui::CalcTextSize(t);
                dl->AddText(ImVec2(pa.x + (PW - ts.x) / 2, pa.y + (PH - ts.y) / 2), IM_COL32(150, 150, 158, 255), t);
            }
            if (ImGui::IsItemHovered()) {   // круг размера кисти
                float r = std::max(1.5f, b.size * .5f);
                dl->AddCircle(mp, r + 1, IM_COL32(255, 255, 255, 200), 48, 1.f);
                dl->AddCircle(mp, r, IM_COL32(0, 0, 0, 160), 48, 1.f);
            }
            if (ImGui::IsItemActive() || ImGui::IsItemHovered()) app.uiAnimating = true;
        }
        ImGui::EndChild();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape) && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) open = false;
    }
    ImGui::End();
    if (!open) { app.showStudio = false; saveSettings(); }
}


// ---------------------------------------------------------------- окошки инструментов (ветка soft)
// Повторный щелчок по инструменту на панели открывает рядом с ним окошко: самое нужное — сразу,
// словами и картинками вместо чисел; точные числа — в редакторе кисти.
static const float kSizeMul[5] = {.35f, .6f, 1.f, 1.7f, 3.f};

static float sizeBase(Brush& b) {   // «средний» размер кисти — от него пять размеров
    if (b.sizeBase <= 0) {
        b.sizeBase = b.size;
        for (auto& d : defaultBrushes()) if (d.name == b.name) { b.sizeBase = d.size; break; }
    }
    return b.sizeBase;
}

static void labelRow(const char* l, const char* r) {
    ImVec2 a = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(a, P.mut, l);
    if (r) { ImVec2 ts = ImGui::CalcTextSize(r); dl->AddText(ImVec2(a.x + w - ts.x, a.y), P.mut, r); }
    ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeight()));
}

static void sizeDots(Brush& b) {
    float base = sizeBase(b);
    char px[32];
    std::snprintf(px, sizeof px, b.size < 10 ? "%.1f px" : "%.0f px", b.size);
    labelRow("Толщина", px);
    float w = ImGui::GetContentRegionAvail().x, h = 44 * S, cw = (w - 8 * S) / 5;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.fill, 12 * S);
    for (int i = 0; i < 5; ++i) {
        float target = std::max(1.f, std::round(base * kSizeMul[i]));
        bool on = std::fabs(b.size - target) <= target * .08f + .5f;
        ImVec2 c0(a.x + 4 * S + i * cw, a.y + 4 * S), c1(c0.x + cw, a.y + h - 4 * S);
        ImGui::SetCursorScreenPos(c0);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("sz", ImVec2(cw, h - 8 * S))) { b.size = target; saveSettings(); }
        bool hv = ImGui::IsItemHovered();
        ImGui::PopID();
        if (on) {
            dl->AddRectFilled(ImVec2(c0.x, c0.y + 1 * S), ImVec2(c1.x, c1.y + 1 * S), IM_COL32(0, 0, 0, app.dark ? 70 : 24), 9 * S);
            dl->AddRectFilled(c0, c1, app.dark ? COLRGB(0x5A, 0x5A, 0x60) : IM_COL32_WHITE, 9 * S);
        } else if (hv) dl->AddRectFilled(c0, c1, P.hv, 9 * S);
        float d = (4 + i * 4.5f) * S;
        dl->AddCircleFilled(ImVec2((c0.x + c1.x) / 2, (c0.y + c1.y) / 2), d / 2, P.ink, 24);
        if (hv) { char t[48]; std::snprintf(t, sizeof t, "%.0f px", target); ImGui::SetTooltip("%s", t); }
    }
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + h));
    ImGui::Dummy(ImVec2(w, 2 * S));
}

// Ряд кнопок-картинок: картинка сверху, подпись снизу; выбранная — в цвете акцента.
template <class Draw> static bool pictRow(const char* id, const char* const* labels, int n, int* v, Draw drawPic, const char* const* tips = nullptr) {
    float w = ImGui::GetContentRegionAvail().x, gap = 6 * S, bw = (w - gap * (n - 1)) / n, bh = 70 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < n; ++i) {
        ImVec2 p(a.x + i * (bw + gap), a.y);
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("p", ImVec2(bw, bh)) && *v != i) { *v = i; changed = true; }
        bool hv = ImGui::IsItemHovered();
        if (hv && tips) tip(tips[i]);
        ImGui::PopID();
        bool on = *v == i;
        if (on) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + bh), withA(P.ac, .14f), 12 * S);
        else if (hv) dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + bh), P.hv, 12 * S);
        drawPic(dl, i, ImVec2(p.x + bw / 2 - 24 * S, p.y + 8 * S), ImVec2(p.x + bw / 2 + 24 * S, p.y + 42 * S));
        ImFont* f = on && g_bold ? g_bold : ImGui::GetFont();
        float fs = ImGui::GetFontSize() * .9f;
        ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, labels[i]);
        dl->AddText(f, fs, ImVec2(p.x + (bw - ts.x) / 2, p.y + bh - ts.y - 8 * S), on ? P.ac : P.mut, labels[i]);
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + bh));
    ImGui::Dummy(ImVec2(w, 2 * S));
    return changed;
}

static void popTitle(const char* t) {
    ImGui::PushFont(g_bold, 0);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
}

static void popBrush() {
    Brush& b = app.brushes[app.cur];
    {   // кисти этого набора — в ряд, выбранная выделена; прокручивается колесом
        float rowH = 48 * S;
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 4 * S);
        ImGui::BeginChild("pens", ImVec2(ImGui::GetContentRegionAvail().x, rowH + 8 * S), 0, ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::PopStyleVar();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 0));
        bool first = true;
        for (int i = 0; i < (int)app.brushes.size(); ++i) {
            const Brush& x = app.brushes[i];
            if (x.set != app.brushSet || x.erase || x.kind == K_SELERASE) continue;
            if (!first) ImGui::SameLine();
            first = false;
            brushCell(i, 76 * S, rowH);
            if (i == app.cur && ImGui::IsWindowAppearing()) ImGui::SetScrollHereX(.5f);
        }
        if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel != 0) ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseWheel * 60 * S);
        ImGui::PopStyleVar();
        ImGui::EndChild();
    }
    Brush& c = app.brushes[app.cur];   // могли выбрать другую
    (void)b;
    if (c.pixel) { pixelOptions(c); }
    else {
        sizeDots(c);
        slider("Непрозрачность", &c.op, .01f, 1, "%.0f%%", c.op * 100, "Насколько плотным получится весь мазок");
        if (c.kind == K_SMUDGE) slider("Сила", &c.mix, 0, 1, "%.0f%%", c.mix * 100, "Насколько сильно палец сдвигает краску");
        else if (c.kind == K_PAINT) slider("Смешивание", &c.mix, 0, 1, "%.0f%%", c.mix * 100, "Сколько краски с холста кисть подхватывает");
        else if (c.kind == K_BLUR) slider("Сила размытия", &c.mix, 0, 1, "%.0f%%", c.mix * 100, "Насколько сильно размывает");
        brushPreview(c);
    }
    if (c.kind == K_SELPEN && toggle("Выделять внутри контура", &app.selFill, "Обвели замкнутый контур — выделится и всё внутри него")) saveSettings();
    if (pushButton("Настроить кисть…", ImGui::GetContentRegionAvail().x, I_SETTINGS)) { app.showStudio = true; ImGui::CloseCurrentPopup(); }
}

static void popEraser() {
    Brush& b = app.brushes[app.cur];
    popTitle(b.name.c_str());
    if (b.pixel) { pixelOptions(b); return; }
    sizeDots(b);
    static const char* edge[2] = {"Чёткий", "Мягкий"};
    int e = b.hard >= .5f ? 0 : 1;
    if (b.tip.empty() && segmented("eedge", edge, 2, &e, ImGui::GetContentRegionAvail().x)) { b.hard = e == 0 ? .9f : .2f; saveSettings(); }
    slider("Сила", &b.op, .01f, 1, "%.0f%%", b.op * 100, "100% — стирает до конца, меньше — делает прозрачнее");
}

static void popFill() {
    popTitle("Заливка");
    static const char* names[3] = {"Точно", "Обычно", "Без щелей"};
    static const char* hints[3] = {"Строго до линий", "Чуть заходит под линии", "Не протекает в разрывы"};
    int cur = app.fillGap > 0 ? 2 : (app.fillGrow == 0 && app.fillTol < .1f ? 0 : 1);
    auto pic = [&](ImDrawList* dl, int i, ImVec2 a, ImVec2 b) {
        ImU32 fillC = COLRGB(0x85, 0xB7, 0xEB), line = P.ink;
        float r = 5 * S, lw = 2.2f * S;
        if (i == 1) dl->AddRectFilled(ImVec2(a.x - 2 * S, a.y - 2 * S), ImVec2(b.x + 2 * S, b.y + 2 * S), fillC, r);
        else dl->AddRectFilled(a, b, fillC, r);
        if (i == 2) {   // контур с разрывом снизу, заливка не вытекла
            float mx = (a.x + b.x) / 2;
            dl->PathLineTo(ImVec2(mx - 5 * S, b.y)); dl->PathLineTo(ImVec2(a.x + r, b.y)); dl->PathArcTo(ImVec2(a.x + r, b.y - r), r, IM_PI * .5f, IM_PI);
            dl->PathLineTo(ImVec2(a.x, a.y + r)); dl->PathArcTo(ImVec2(a.x + r, a.y + r), r, IM_PI, IM_PI * 1.5f);
            dl->PathLineTo(ImVec2(b.x - r, a.y)); dl->PathArcTo(ImVec2(b.x - r, a.y + r), r, IM_PI * 1.5f, IM_PI * 2);
            dl->PathLineTo(ImVec2(b.x, b.y - r)); dl->PathArcTo(ImVec2(b.x - r, b.y - r), r, 0, IM_PI * .5f);
            dl->PathLineTo(ImVec2(mx + 5 * S, b.y));
            dl->PathStroke(line, 0, lw);
        } else dl->AddRect(a, b, line, r, 0, lw);
    };
    if (pictRow("fillp", names, 3, &cur, pic, hints)) {
        if (cur == 0) { app.fillTol = .06f; app.fillGrow = 0; app.fillGap = 0; }
        else if (cur == 1) { app.fillTol = .12f; app.fillGrow = 1; app.fillGap = 0; }
        else { app.fillTol = .12f; app.fillGrow = 1; app.fillGap = 4; }
        saveSettings();
    }
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 ts = ImGui::CalcTextSize(hints[cur]);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (w - ts.x) / 2));
    ImGui::TextDisabled("%s", hints[cur]);
}

static void popGradient() {
    popTitle("Градиент");
    static const char* types[3] = {"Линейный", "Круговой", "Зеркальный"};
    ImU32 c1 = ImGui::ColorConvertFloat4ToU32(ImVec4(app.color[0], app.color[1], app.color[2], 1));
    ImU32 c2 = ImGui::ColorConvertFloat4ToU32(ImVec4(app.color2[0], app.color2[1], app.color2[2], 1));
    auto pic = [&](ImDrawList* dl, int i, ImVec2 a, ImVec2 b) {
        if (i == 0) dl->AddRectFilledMultiColor(a, b, c1, c2, c2, c1);
        else if (i == 2) { float m = (a.x + b.x) / 2; dl->AddRectFilledMultiColor(a, ImVec2(m, b.y), c2, c1, c1, c2); dl->AddRectFilledMultiColor(ImVec2(m, a.y), b, c1, c2, c2, c1); }
        else {
            dl->AddRectFilled(a, b, c2);
            ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2);
            for (int k = 12; k >= 1; --k) { float t = k / 12.f; dl->AddCircleFilled(c, 20 * S * t, lerpCol(c1, c2, t), 24); }
        }
        dl->AddRect(a, b, P.edge, 0.f, 0, 1.f);
    };
    if (pictRow("gtype", types, 3, &app.gradMode, pic)) saveSettings();
    static const char* to[2] = {"Во второй цвет", "В прозрачный"};
    int t = app.gradToClear ? 1 : 0;
    if (segmented("gto", to, 2, &t, ImGui::GetContentRegionAvail().x)) { app.gradToClear = t == 1; saveSettings(); }
    ImGui::TextDisabled("Потяните по холсту от начала к концу");
}

static void popSelect() {
    popTitle("Выделение");
    static const char* names[4] = {"Прямоуг.", "Овал", "Лассо", "Палочка"};
    static const char* tips[4] = {"Прямоугольник", "Овал", "Лассо: обвести от руки", "Волшебная палочка: щелчок по цвету"};
    static const Icon ic[4] = {I_SELECT, I_ELLIPSE, I_LASSO, I_WAND};
    auto pic = [&](ImDrawList* dl, int i, ImVec2 a, ImVec2 b) { drawIcon(dl, ImVec2((a.x + b.x) / 2, (a.y + b.y) / 2), 26 * S, ic[i], app.selMode == i ? P.ac : P.ink); };
    if (pictRow("sshape", names, 4, &app.selMode, pic, tips)) saveSettings();
    static const char* edge[2] = {"Чёткий край", "Мягкий край"};
    int e = app.selSoft ? 1 : 0;
    if (segmented("sedge", edge, 2, &e, ImGui::GetContentRegionAvail().x)) { app.selSoft = e == 1; saveSettings(); }
    if (app.cv.hasSel()) {
        float bw = (ImGui::GetContentRegionAvail().x - 12 * S) / 3;
        if (pushButton("Шире", bw)) runAction("selGrow");
        ImGui::SameLine(0, 6 * S);
        if (pushButton("Уже", bw)) runAction("selShrink");
        ImGui::SameLine(0, 6 * S);
        if (pushButton("Мягче", bw)) runAction("selFeather");
    }
    ImGui::TextDisabled("Shift — добавить, Alt — вычесть");
}

void toolPopover(const std::string& t) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * S, 8 * S));
    if (t == "draw") popBrush();
    else if (t == "erase") popEraser();
    else if (t == "fill") popFill();
    else if (t == "grad") popGradient();
    else if (t == "select") popSelect();
    else if (t == "vecEdit") { popTitle("Правка линий"); vecOptions(); }
    else if (t == "liq") { popTitle("Пластика"); liquifyOptions(); }
    ImGui::PopStyleVar();
}
