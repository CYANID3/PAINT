// Окно настроек: общие, перо и мышь, клавиши, круговые меню.
#include "ui_common.h"

// Своя шапка, разделы слева, справа карточки со строками «название + пояснение — элемент».
static float g_rowY = 0, g_rowH = 0;
static bool g_rowFirst = true;

static void cardBegin(const char* id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(cardBg()));
    ImGui::PushStyleColor(ImGuiCol_Border, V(P.ln));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, R_LG * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * S, 4 * S));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    g_rowFirst = true;
}
static void cardEnd() {
    ImGui::Dummy(ImVec2(0, 2 * S));
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 8 * S));
}
static void cardTitle(const char* t) { ImGui::TextDisabled("%s", t); }

static void row(const char* title, const char* desc, float cw) {
    if (!g_rowFirst) {
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, a.y), ImVec2(a.x + ImGui::GetContentRegionAvail().x, a.y), P.ln, 1);
    }
    g_rowFirst = false;
    ImGui::Dummy(ImVec2(0, 6 * S));
    float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
    g_rowY = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(x0 + full - cw - 16 * S);
    if (!desc) ImGui::AlignTextToFramePadding();   // одна строка — по центру элемента справа
    ImGui::TextUnformatted(title);
    if (desc) { ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut)); ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * .9f); ImGui::TextWrapped("%s", desc); ImGui::PopFont(); ImGui::PopStyleColor(); }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    g_rowH = ImGui::GetItemRectSize().y;
    ImGui::SameLine(x0 + full - cw);
    ImGui::SetCursorPosY(g_rowY + std::max(0.f, (g_rowH - ImGui::GetFrameHeight()) / 2));
}
static void rowEnd() {
    float y = std::max(ImGui::GetCursorPosY(), g_rowY + g_rowH + ImGui::GetStyle().ItemSpacing.y);
    ImGui::SetCursorPosY(y);
    ImGui::Dummy(ImVec2(0, 2 * S));
}

static bool switchCtl(const char* id, bool* v) {
    float h = 20 * S, w = 34 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    a.y += (ImGui::GetFrameHeight() - h) / 2;
    ImGui::PushID(id);
    bool pr = ImGui::InvisibleButton("sw", ImVec2(w, ImGui::GetFrameHeight()));
    if (pr) { *v = !*v; saveSettings(); }
    float o = animItem("##k", *v ? 1.f : 0.f, 22);
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), lerpCol(P.fill, P.ac, o), h / 2);
    float kx = a.x + h / 2 + (w - h) * o;
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2 + .8f * S), h / 2 - 1.5f * S, IM_COL32(0, 0, 0, 40), 0);
    dl->AddCircleFilled(ImVec2(kx, a.y + h / 2), h / 2 - 2 * S, IM_COL32_WHITE, 0);
    return pr;
}


static bool valueSlider(const char* id, float* v, float lo, float hi, const char* fmt, float shown, float w) {
    char buf[32]; std::snprintf(buf, sizeof buf, fmt, shown);
    float vw = 52 * S;
    ImGui::PushID(id);
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + (ImGui::GetFrameHeight() - 22 * S) / 2));
    bool ch = track(v, lo, hi, w - vw, false, nullptr);
    float tw = ImGui::CalcTextSize(buf).x;
    ImGui::GetWindowDrawList()->AddText(ImVec2(a.x + w - tw, a.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) / 2), P.mut, buf);
    ImGui::PopID();
    return ch;
}

static const char* kMouseOpts[] = {"radial", "pick", "hand", "wheel", "none"};
static const char* kMouseNames[] = {"Радиальное меню", "Пипетка", "Рука", "Цветовой круг", "Ничего"};

static void mouseRow(const char* title, const char* desc, std::string* v) {
    row(title, desc, 200 * S);
    int cur = 4;
    for (int i = 0; i < 5; ++i) if (*v == kMouseOpts[i]) cur = i;
    ImGui::SetNextItemWidth(200 * S);
    ImGui::PushID(title);
    if (comboBegin("##m", kMouseNames[cur])) {
        for (int i = 0; i < 5; ++i) if (ImGui::Selectable(kMouseNames[i], i == cur)) { *v = kMouseOpts[i]; saveSettings(); }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    rowEnd();
}

static const char* kClickOpts[] = {"none", "radial", "wheel", "pickHere", "eraser", "undo", "redo", "swap", "selNone", "fit", "flip", "flipY"};
static const char* kClickNames[] = {"Ничего", "Радиальное меню", "Цветовой круг", "Взять цвет под пером", "Ластик ↔ кисть", "Отменить", "Вернуть",
                                    "Поменять цвета", "Снять выделение", "Вписать холст", "Отразить вид", "Перевернуть вид"};
static void clickRow(const char* title, const char* desc, std::string* v) {
    const int n = (int)(sizeof kClickOpts / sizeof *kClickOpts);
    row(title, desc, 200 * S);
    int cur = 0;
    for (int i = 0; i < n; ++i) if (*v == kClickOpts[i]) cur = i;
    ImGui::SetNextItemWidth(200 * S);
    ImGui::PushID(title);
    if (comboBegin("##c", kClickNames[cur])) {
        for (int i = 0; i < n; ++i) if (ImGui::Selectable(kClickNames[i], i == cur)) { *v = kClickOpts[i]; saveSettings(); }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    rowEnd();
}

static void generalPage() {
    cardTitle("Внешний вид");
    cardBegin("look");
    row("Тема", "Светлая или тёмная. Холст при этом не меняется.", 220 * S);
    const char* th[2] = {"Светлая", "Тёмная"};
    int t = app.dark ? 1 : 0;
    if (segmented("theme", th, 2, &t, 220 * S)) { app.dark = t == 1; saveSettings(); }
    rowEnd();
    row("Акцентный цвет", "Переключатели, выделение, радиальное меню, знак программы.", 262 * S);
    struct Ac { const char* n; float c[3]; } acs[] = {{"Киноварь", {1.f, .353f, .212f}}, {"Синий", {.18f, .44f, .93f}}, {"Фиолетовый", {.52f, .36f, .93f}},
                                                     {"Розовый", {.93f, .29f, .55f}}, {"Зелёный", {.16f, .66f, .42f}}, {"Янтарный", {.95f, .62f, .1f}}, {"Графит", {.35f, .37f, .42f}}};
    {   // кружки рисуем по точным координатам, чтобы ряд не переносился
        ImVec2 start = ImGui::GetCursorScreenPos();
        float d = 26 * S, gap = 6 * S;
        start.y += (ImGui::GetFrameHeight() - d) / 2;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < 7; ++i) {
            ImVec2 pos(start.x + i * (d + gap), start.y);
            ImGui::SetCursorScreenPos(pos);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("ac", ImVec2(d, d))) { std::memcpy(app.accent, acs[i].c, sizeof app.accent); saveSettings(); }
            tip(acs[i].n);
            ImGui::PopID();
            bool on = std::fabs(app.accent[0] - acs[i].c[0]) + std::fabs(app.accent[1] - acs[i].c[1]) + std::fabs(app.accent[2] - acs[i].c[2]) < .01f;
            ImVec2 cc(pos.x + d / 2, pos.y + d / 2);
            dl->AddCircleFilled(cc, d / 2 - 3 * S, ImGui::ColorConvertFloat4ToU32(ImVec4(acs[i].c[0], acs[i].c[1], acs[i].c[2], 1)), 0);
            if (on) dl->AddCircle(cc, d / 2 - .5f * S, P.ink, 0, 1.8f * S);
        }
        {   // свой цвет: радужный кружок того же размера, внутри — текущий акцент
            ImVec2 pos(start.x + 7 * (d + gap), start.y);
            ImGui::SetCursorScreenPos(pos);
            if (ImGui::InvisibleButton("acc", ImVec2(d, d))) ImGui::OpenPopup("##accpick");
            tip("Свой цвет");
            bool custom = true;
            for (auto& a : acs) if (std::fabs(app.accent[0] - a.c[0]) + std::fabs(app.accent[1] - a.c[1]) + std::fabs(app.accent[2] - a.c[2]) < .01f) custom = false;
            ImVec2 cc(pos.x + d / 2, pos.y + d / 2);
            float r = d / 2 - 3 * S;
            hueRing(dl, cc, r * .55f, r, .75f, .95f);
            dl->AddCircleFilled(cc, r * .5f, custom ? ImGui::ColorConvertFloat4ToU32(ImVec4(app.accent[0], app.accent[1], app.accent[2], 1)) : P.card, 0);
            if (custom) dl->AddCircle(cc, d / 2 - .5f * S, P.ink, 0, 1.8f * S);
            ImGui::SetNextWindowPos(ImVec2(pos.x + d / 2, pos.y + d + 6 * S), ImGuiCond_Appearing, ImVec2(.5f, 0));
            if (ImGui::BeginPopup("##accpick")) {
                ImGui::SetNextItemWidth(220 * S);
                if (ImGui::ColorPicker3("##accent", app.accent, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoInputs)) saveSettings();
                ImGui::EndPopup();
            }
        }
    }
    rowEnd();
    row("Масштаб интерфейса", "Размер панелей и текста — в дополнение к масштабу Windows.", 220 * S);
    {
        static const int sc[] = {75, 90, 100, 110, 125, 150, 175, 200};
        char cur[32]; std::snprintf(cur, sizeof cur, "%d %%", (int)std::lround(app.uiScale * 100));
        ImGui::SetNextItemWidth(220 * S);
        if (comboBegin("##uiscale", cur)) {
            for (int v : sc) {
                char lb[32]; std::snprintf(lb, sizeof lb, v == 100 ? "%d %%  — обычный" : "%d %%", v);
                if (ImGui::Selectable(lb, std::lround(app.uiScale * 100) == v)) { app.uiScale = v / 100.f; saveSettings(); }
            }
            ImGui::EndCombo();
        }
    }
    rowEnd();
    row("Шрифт", "Inter и JetBrains Mono встроены — на любом компьютере выглядят одинаково.", 220 * S);
    {
        static const char* fonts[] = {"Inter", "Segoe UI (Windows)", "Arial", "JetBrains Mono"};
        ImGui::SetNextItemWidth(220 * S);
        if (comboBegin("##uifont", fonts[std::clamp(app.uiFont, 0, 3)])) {
            for (int i = 0; i < 4; ++i) if (ImGui::Selectable(fonts[i], app.uiFont == i)) { app.uiFont = i; saveSettings(); }
            ImGui::EndCombo();
        }
    }
    rowEnd();
    row("Размер окна", "Каким открывать окно программы. Размеры больше монитора недоступны.", 220 * S);
    {
        int mw = 0, mh = 0; windowLimits(mw, mh);
        struct Pre { int w, h; const char* name; };
        static const Pre pre[] = {{1280, 720, "HD"}, {1600, 900, "HD+"}, {1920, 1080, "Full HD"}, {2560, 1440, "2K"}, {3840, 2160, "4K"}};
        char cur[64];
        if (app.winMode == 0) std::snprintf(cur, sizeof cur, "Развернуть");
        else if (app.winMode == 2) std::snprintf(cur, sizeof cur, "Во весь экран");
        else std::snprintf(cur, sizeof cur, "%d × %d", app.winPW, app.winPH);
        ImGui::SetNextItemWidth(220 * S);
        if (comboBegin("##winsize", cur)) {
            if (ImGui::Selectable("Развернуть", app.winMode == 0)) { app.winMode = 0; applyWindowMode(); saveSettings(); }
            if (ImGui::Selectable("Во весь экран", app.winMode == 2)) { app.winMode = 2; applyWindowMode(); saveSettings(); }
            ImGui::Separator();
            for (auto& p : pre) {
                bool fits = p.w <= mw && p.h <= mh;
                char lb[64]; std::snprintf(lb, sizeof lb, "%d × %d   %s", p.w, p.h, p.name);
                if (ImGui::Selectable(lb, app.winMode == 1 && app.winPW == p.w && app.winPH == p.h, fits ? 0 : ImGuiSelectableFlags_Disabled)) {
                    app.winMode = 1; app.winPW = p.w; app.winPH = p.h; applyWindowMode(); saveSettings();
                }
            }
            ImGui::EndCombo();
        }
    }
    rowEnd();
    cardEnd();

    cardTitle("Панели");
    cardBegin("panels");
    row("Боковая панель", "Цвет, кисти, слои, история. Разделы можно переставлять и выносить в окна, потянув за заголовок.", 220 * S);
    {
        static const char* ps[2] = {"Слева", "Справа"};
        if (segmented("pside", ps, 2, &app.panelSide, 220 * S)) { saveSettings(); fitView(); }
    }
    rowEnd();
    row("Панель инструментов", "Где стоят кнопки инструментов.", 260 * S);
    {
        static const char* ts[4] = {"Слева", "Справа", "Сверху", "Снизу"};
        if (segmented("tside", ts, 4, &app.toolbarSide, 260 * S)) { saveSettings(); fitView(); }
    }
    rowEnd();
    row("Кнопки панели инструментов", "Какие кнопки есть и в каком порядке. То же — правой кнопкой по панели.", 150 * S);
    if (ImGui::Button("Настроить…", ImVec2(150 * S, 0))) { app.showSettings = false; openToolbarEditor(); }
    rowEnd();
    row("Сбросить панели", "Исходные места, порядок, ширина и кнопки панелей; вынесенные окна вернутся. Кисти, цвета и рисунок не меняются.", 150 * S);
    if (ImGui::Button("Сбросить", ImVec2(150 * S, 0))) {
        app.panelOrder = {"color", "mixer", "brushes", "brush", "layers", "ref", "history"};
        app.panelCollapsed = {{"ref", true}};
        app.panelFloat.clear();
        app.panelW = 300;
        app.panelSide = 1; app.toolbarSide = 0;
        app.toolbarItems.clear();
        saveSettings(); fitView();
        showToast("Панели сброшены");
    }
    rowEnd();
    cardEnd();

    cardTitle("Производительность");
    cardBegin("perf");
    {   // какая видеокарта и что о ней думает программа: имя, вывод, цветная метка справа
        std::string desc = (app.gpuName.empty() ? std::string("Не удалось определить") : app.gpuName) + (app.gpuVerdict.empty() ? "" : "\n" + app.gpuVerdict);
        row("Видеокарта", desc.c_str(), 120 * S);
        const char* lab = app.gpuClass == 0 ? "Без ускорения" : app.gpuClass == 1 ? "Встроенная" : "Мощная";
        ImU32 col = app.gpuClass == 0 ? COLRGB(0xE5, 0x3B, 0x30) : app.gpuClass == 1 ? COLRGB(0xD9, 0x8A, 0x0B) : COLRGB(0x2E, 0x9E, 0x5B);
        ImVec2 p = ImGui::GetCursorScreenPos(), ts = ImGui::CalcTextSize(lab);
        float h = ImGui::GetFrameHeight(), w = ts.x + 30 * S, x = p.x + 120 * S - w;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(x, p.y), ImVec2(x + w, p.y + h), withA(col, .12f), h * .5f);
        dl->AddCircleFilled(ImVec2(x + 12 * S, p.y + h * .5f), 4 * S, col, 0);
        dl->AddText(ImVec2(x + 22 * S, p.y + (h - ts.y) * .5f), P.ink, lab);
        ImGui::Dummy(ImVec2(120 * S, h));
        rowEnd();
    }
    row("Режим производительности", app.gpuClass < 2 ? "Без анимаций и теней, холст при отдалении рисуется проще. Для вашей видеокарты — рекомендуется."
                                                      : "Без анимаций и теней, холст при отдалении рисуется проще. Для слабых компьютеров.", 36 * S);
    if (switchCtl("perf", &app.perfMode)) { app.perfModeSaved = true; saveSettings(); }
    rowEnd();
    {
        char d[128];
        if (app.fps > 0) std::snprintf(d, sizeof d, "Сейчас: %.0f кадров в секунду, %.1f мс на кадр. Замер — пока что-то движется.", app.fps, app.frameMs);
        else std::snprintf(d, sizeof d, "Подвигайте холст или порисуйте — здесь появится замер.");
        row("Плавность", d, 0);
        rowEnd();
    }
    row("Синхронизация кадров (VSync)", "Без разрывов картинки. Кадр, не успевший к обновлению экрана, выводится сразу.", 36 * S);
    switchCtl("vsync", &app.vsync);
    rowEnd();
    cardEnd();

    cardTitle("Работа");
    cardBegin("work");
    row("Стартовое окно", "При запуске предлагать создать холст или открыть файл.", 36 * S);
    switchCtl("start", &app.showStartup);
    rowEnd();

    row("Закрывать меню", "Меню «Вид», «Изображение», палитры: сразу после выбора пункта или только щелчком мимо меню — удобно переключить несколько пунктов подряд.", 250 * S);
    {
        static const char* mm[2] = {"После выбора", "Щелчком мимо"};
        int m = app.menuStay ? 1 : 0;
        if (segmented("menuclose", mm, 2, &m, 250 * S)) { app.menuStay = m == 1; saveSettings(); }
    }
    rowEnd();
    row("Автосохранение", "Копия на случай сбоя. После вылета программа предложит восстановить рисунок.", 220 * S);
    {
        float m = (float)app.autosaveMin;
        if (valueSlider("autos", &m, 0, 30, app.autosaveMin ? "%.0f мин" : "выкл", m, 220 * S)) { app.autosaveMin = (int)std::lround(m); saveSettings(); }
    }
    rowEnd();
    row("Записывать таймлапс", "Процесс рисования сохраняется в файл. Видео — «Файл → Таймлапс…».", 36 * S);
    if (switchCtl("tl", &app.timelapse)) saveSettings();
    rowEnd();
#ifdef _WIN32
    row("Формат таймлапса", "MP4 — открывается везде, файл меньше. AVI — если MP4 не проигрывается.", 220 * S);
    {
        static const char* tf[2] = {"AVI", "MP4"};
        if (segmented("tlfmt", tf, 2, &app.tlFormat, 220 * S)) saveSettings();
    }
    rowEnd();
#endif
    row("Размер нового холста", "Предлагается в окне «Новый холст».", 220 * S);
    {   // два поля и знак между ними — на одной линии
        float y = ImGui::GetCursorPosY(), fh = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(98 * S); ImGui::InputInt("##dw", &app.newW, 0);
        ImGui::SameLine(0, 8 * S); ImGui::SetCursorPosY(y + (fh - ImGui::GetTextLineHeight()) * .5f); ImGui::TextDisabled("×");
        ImGui::SameLine(0, 8 * S); ImGui::SetCursorPosY(y);
        ImGui::SetNextItemWidth(98 * S); ImGui::InputInt("##dh", &app.newH, 0);
    }
    app.newW = std::clamp(app.newW, 16, app.cv.maxTex); app.newH = std::clamp(app.newH, 16, app.cv.maxTex);
    rowEnd();
    cardEnd();

    cardTitle("Сброс");
    cardBegin("reset");
    row("Кисти по умолчанию", "Вернуть стандартный набор. Ваши кисти будут удалены.", 150 * S);
    {   // удаляет пользовательские кисти — только вторым нажатием
        static double armed = 0;
        bool sure = ImGui::GetTime() - armed < 4;
        if (sure) ImGui::PushStyleColor(ImGuiCol_Text, COLRGB(0xE5, 0x3B, 0x30));
        if (ImGui::Button(sure ? "Да, сбросить" : "Сбросить кисти", ImVec2(150 * S, 0))) {
            if (!sure) armed = ImGui::GetTime();
            else { armed = 0; app.brushes = defaultBrushes(); app.cur = 0; app.prev = 0; saveSettings(); showToast("Кисти сброшены"); }
        }
        if (sure) { ImGui::PopStyleColor(); app.uiAnimating = true; }   // кадры идут, чтобы надпись вернулась сама
    }
    rowEnd();
    cardEnd();
}

static void penCheck() {   // живая проверка: что приходит от пера
    cardTitle("Проверка пера");
    cardBegin("pencheck");
    hint("Проведите пером над планшетом и по нему, нажмите кнопки — здесь видно, что программа получает.");
    float fw = ImGui::GetContentRegionAvail().x, h = 70 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + fw, a.y + h), P.fill, R_MD * S);
    auto& tr = app.penTrace;
    if (tr.size() > 1) {   // график нажима за последние секунды
        std::vector<ImVec2> pts;
        for (size_t i = 0; i < tr.size(); ++i) pts.push_back(ImVec2(a.x + 6 * S + (fw - 12 * S) * i / 299.f, a.y + h - 6 * S - (h - 12 * S) * std::clamp(tr[i], 0.f, 1.f)));
        dl->AddPolyline(pts.data(), (int)pts.size(), P.ac, 0, 2 * S);
    } else dl->AddText(ImVec2(a.x + 10 * S, a.y + h / 2 - ImGui::GetFontSize() / 2), P.mut, "Здесь появится график нажима");
    ImGui::Dummy(ImVec2(fw, h));
    auto line = [&](const char* k, const std::string& v, bool good) {
        ImGui::TextUnformatted(k);
        ImGui::SameLine(fw * .45f);
        ImGui::TextColored(V(good ? COLRGB(0x2E, 0xA0, 0x43) : P.mut), "%s", v.c_str());
    };
    char b[64];
    std::snprintf(b, sizeof b, app.penIn ? "%.0f%%" : "перо не над планшетом", app.penP * 100);
    line("Нажим", b, app.penIn);
    if (app.penTiltSeen) { std::snprintf(b, sizeof b, "%.0f°, %.0f°", app.penTiltX, app.penTiltY); line("Наклон", b, true); }
    else line("Наклон", "нет — у многих планшетов его нет", false);
    if (app.penRotSeen) { std::snprintf(b, sizeof b, "%.0f°", app.penRot); line("Поворот пера", b, true); }
    else line("Поворот пера", "нет — его сообщают лишь некоторые перья (Art Pen и т. п.)", false);
    line("Кнопки", app.penLastBtn.empty() ? "пока не нажимали" : app.penLastBtn + (SDL_GetTicks() / 1000.0 - app.penLastBtnT < 2 ? "" : " (раньше)"), !app.penLastBtn.empty());
    line("Ластик на пере", app.penEraserSeen ? "работает" : "не замечен", app.penEraserSeen);
    if (app.penLastBtn.empty()) hint("Кнопки не видны? В драйвере планшета (XENX, XP-Pen, Huion, Wacom) оставьте им «Windows Ink» / «Кнопка мыши», а не клавиши.");
    cardEnd();
    if (app.penIn) app.uiAnimating = true;
}

static void penPage() {
    penCheck();
    cardTitle("Перо");
    cardBegin("pen");
    row("Чувствительность", "Меньше 1 — мягче, давить слабее. Больше 1 — жёстче, тонкие линии легче.", 220 * S);
    if (valueSlider("curve", &app.curve, .25f, 3.f, "%.2f", app.curve, 220 * S)) saveSettings();
    rowEnd();
    cardEnd();

    cardTitle("Жесты удержания (как в Procreate)");
    cardBegin("hold");
    row("Ровные фигуры", "Проведите линию, круг или угол и задержите перо в конце — фигура станет ровной. Прямую потом можно дотянуть.", 36 * S);
    if (switchCtl("qs", &app.quickShape)) saveSettings();
    rowEnd();
    row("Пипетка удержанием", "Нажмите пером и подержите на месте — возьмётся цвет; ведите, чтобы выбрать, отпустите.", 36 * S);
    if (switchCtl("hp", &app.holdPick)) saveSettings();
    rowEnd();
    row("Сколько держать", "Задержка перед срабатыванием.", 220 * S);
    if (valueSlider("hd", &app.holdDelay, .25f, 1.5f, "%.2f с", app.holdDelay, 220 * S)) saveSettings();
    rowEnd();
    cardEnd();

    static const char* trigName[4] = {"Нижняя кнопка пера", "Верхняя кнопка пера", "Правая кнопка мыши", "Средняя кнопка мыши"};
    static const char* trigDesc[4] = {"Работает и без касания. Не срабатывает — назначьте ей «Windows Ink» в драйвере планшета.", "Вторая кнопка на корпусе пера.", "", "Колесо мыши."};
    std::string* holdV[4] = {&app.penBtn1, &app.penBtn2, &app.mouseRight, &app.mouseMiddle};
    for (int i = 0; i < 4; ++i) {
        cardTitle(trigName[i]);
        if (trigDesc[i][0]) hint(trigDesc[i]);
        ImGui::PushID(i);
        cardBegin("btn");
        clickRow("Нажатие", "Быстро нажать и отпустить.", &app.btnClick[i]);
        clickRow("Двойное нажатие", "Два быстрых нажатия подряд.", &app.btnDbl[i]);
        mouseRow("Удержание", "Пока кнопка зажата. Если нажатие и двойное не назначены — срабатывает сразу.", holdV[i]);
        cardEnd();
        ImGui::PopID();
    }
}

static const char* actionGroup(const std::string& id) {
    if (id.rfind("hold", 0) == 0) return "Жесты и удержание";
    if (id == "brush" || id == "eraser" || id == "pick" || id == "hand" || id == "colorWheel" || id == "fill" || id == "select" || id == "lasso" || id == "wand") return "Инструменты";
    if (id == "selAll" || id == "selNone" || id == "selInvert" || id == "copy" || id == "cut" || id == "paste" || id == "transform") return "Выделение";
    if (id == "canvasSize" || id == "imageSize" || id == "crop" || id == "adjust" || id == "flipH" || id == "flipV") return "Изображение";
    if (id == "undo" || id == "redo" || id == "redo2") return "Правка";
    if (id == "smaller" || id == "bigger" || id == "opLess" || id == "opMore" || id == "swap") return "Кисть и цвет";
    if (id[0] == 'l' && id.size() > 2 && std::isupper((unsigned char)id[1])) return "Слои";
    if (id == "new" || id == "open" || id == "save" || id == "saveAs" || id == "export" || id == "import") return "Файл";
    if (id == "zen") return "Вид";
    if (id == "settings" || id == "keys" || id == "radialSetup") return "Окна";
    return "Вид";
}

// Сочетания клавиш: выбираете клавишу, тип нажатия (обычное, двойное, удержание) и действие — и всё в одном списке.
static const char* kDblS = " ×2";
static const char* kHoldS = " удерж.";
static void splitCombo(const std::string& c, std::string& base, int& type) {
    auto ends = [&](const char* sfx) { size_t n = std::strlen(sfx); return c.size() > n && c.compare(c.size() - n, n, sfx) == 0; };
    if (ends(kDblS)) { base = c.substr(0, c.size() - std::strlen(kDblS)); type = 1; }
    else if (ends(kHoldS)) { base = c.substr(0, c.size() - std::strlen(kHoldS)); type = 2; }
    else { base = c; type = 0; }
}
static std::string targetLabel(const std::string& t) {
    if (t.rfind("brush#", 0) == 0) {
        int i = std::atoi(t.c_str() + 6);
        return i >= 0 && i < (int)app.brushes.size() ? "Кисть «" + app.brushes[i].name + "»" : t;
    }
    for (auto& a : actions()) if (t == a.id) return a.label;
    return t;
}
static const Action* findAct(const std::string& id) {
    for (auto& a : actions()) if (id == a.id) return &a;
    return nullptr;
}
static std::string comboOwner(const std::string& c) {   // у кого сейчас это сочетание
    if (c.empty()) return "";
    for (auto& a : actions()) if (app.binds[a.id] == c) return a.id;
    for (int i = 0; i < (int)app.brushes.size(); ++i) if (app.brushes[i].key == c) return "brush#" + std::to_string(i);
    return "";
}
// Плашка клавиши: «Ctrl+E» и маленькая пометка типа
static float keyChip(ImDrawList* dl, ImVec2 a, const std::string& c, bool measureOnly = false) {
    std::string base; int type;
    splitCombo(c, base, type);
    ImVec2 ts = ImGui::CalcTextSize(base.c_str());
    float h = ImGui::GetFontSize() + 8 * S, w = ts.x + 16 * S;
    const char* tag = type == 1 ? "дважды" : type == 2 ? "удержание" : nullptr;
    float fs = ImGui::GetFontSize() * .8f;
    float tw = tag ? ImGui::GetFont()->CalcTextSizeA(fs, 1e9f, 0, tag).x + 12 * S : 0;
    if (measureOnly) return w + (tag ? tw + 4 * S : 0);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), P.fill, R_SM * S);
    dl->AddRect(a, ImVec2(a.x + w, a.y + h), P.edge, R_SM * S);
    dl->AddText(ImVec2(a.x + 8 * S, a.y + 4 * S), P.ink, base.c_str());
    if (tag) {
        ImVec2 b(a.x + w + 4 * S, a.y + 2 * S);
        dl->AddRectFilled(b, ImVec2(b.x + tw, b.y + h - 4 * S), withA(P.ac, .15f), (h - 4 * S) / 2);
        dl->AddText(ImGui::GetFont(), fs, ImVec2(b.x + 6 * S, b.y + (h - 4 * S - fs) / 2), P.ac, tag);
    }
    return w + (tag ? tw + 4 * S : 0);
}

static void keysPage() {
    static std::string edTarget;
    static int edType = 0;
    static std::string edFrom;   // какое сочетание редактируем (чтобы убрать старое)
    const char* groups[] = {"Инструменты", "Жесты и удержание", "Правка", "Выделение", "Кисть и цвет", "Вид", "Слои", "Изображение", "Файл", "Окна"};

    // ── редактор ──
    cardTitle(edFrom.empty() ? "Новое сочетание" : "Изменить сочетание");
    cardBegin("editor");
    {
        float fw = ImGui::GetContentRegionAvail().x;
        caption("1. Клавиша или сочетание");
        bool cap = app.capture == "#editor";
        std::string kt = cap ? (app.capturePend.empty() ? "Нажмите клавишу…  (Esc — отмена)" : app.capturePend + "…") : app.editKey.empty() ? "Нажмите, чтобы записать" : app.editKey;
        ImGui::PushID("cap");
        if (pushButton(kt.c_str(), fw, I_KEYS, cap)) { app.capture = "#editor"; app.capturePend.clear(); }
        ImGui::PopID();
        tip("Например E, Ctrl+Shift+S или F13 (кнопка планшета). Для «зажать и вести» можно записать одни модификаторы — Ctrl+Shift.");
        caption("2. Как нажимать");
        const Action* ta = findAct(edTarget);
        bool holdAct = ta && ta->hold;
        static const char* types[3] = {"Нажатие", "Двойное", "Удержание"};
        static const char* ttips[3] = {"Один раз нажать", "Два быстрых нажатия подряд", "Зажать и подержать (дольше 0,4 с)"};
        if (holdAct) edType = 0;
        ImGui::BeginDisabled(holdAct);
        segmentedEx("type", types, nullptr, ttips, 3, &edType, fw);
        ImGui::EndDisabled();
        if (holdAct) hint("Это действие работает, пока клавиша зажата, — только обычное нажатие.");
        caption("3. Что делать");
        ImGui::SetNextItemWidth(fw);
        std::string cur = edTarget.empty() ? "Выберите действие…" : targetLabel(edTarget);
        if (comboBegin("##act", cur.c_str())) {
            static char af[64] = "";
            if (ImGui::IsWindowAppearing()) { af[0] = 0; ImGui::SetKeyboardFocusHere(); }
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##af", "Поиск…", af, sizeof af);
            std::string f = af;
            for (const char* g : groups) {
                bool head = false;
                for (auto& a : actions()) {
                    if (std::string(actionGroup(a.id)) != g) continue;
                    if (!f.empty() && std::string(a.label).find(f) == std::string::npos) continue;
                    if (!head) { ImGui::TextDisabled("%s", g); head = true; }
                    if (ImGui::Selectable(a.label, edTarget == a.id)) edTarget = a.id;
                }
            }
            bool head = false;
            for (int i = 0; i < (int)app.brushes.size(); ++i) {
                if (!f.empty() && app.brushes[i].name.find(f) == std::string::npos) continue;
                if (!head) { ImGui::TextDisabled("Кисти"); head = true; }
                std::string id = "brush#" + std::to_string(i);
                ImGui::PushID(i);
                if (ImGui::Selectable(app.brushes[i].name.c_str(), edTarget == id)) edTarget = id;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        std::string full = app.editKey.empty() ? "" : app.editKey + (edType == 1 ? kDblS : edType == 2 ? kHoldS : "");
        std::string owner = comboOwner(full);
        if (!full.empty() && !owner.empty() && owner != edTarget && full != edFrom)
            hint(("Сейчас это сочетание у «" + targetLabel(owner) + "» — оно перейдёт сюда.").c_str());
        ImGui::Dummy(ImVec2(0, 2 * S));
        bool ok = !full.empty() && !edTarget.empty();
        float bw = edFrom.empty() ? fw : (fw - 6 * S) / 2;
        ImGui::BeginDisabled(!ok);
        if (pushButton(edFrom.empty() ? "Назначить" : "Сохранить", bw, I_NONE, true)) {
            if (!edFrom.empty() && edFrom != full) { std::string o = comboOwner(edFrom); if (!o.empty()) assignBind(o, ""); }
            assignBind(edTarget, full);
            showToast(full + " — " + targetLabel(edTarget));
            app.editKey.clear(); edTarget.clear(); edType = 0; edFrom.clear();
        }
        ImGui::EndDisabled();
        if (!edFrom.empty()) {
            ImGui::SameLine(0, 6 * S);
            if (pushButton("Отмена", bw)) { app.editKey.clear(); edTarget.clear(); edType = 0; edFrom.clear(); }
        }
    }
    cardEnd();

    // ── все назначенные сочетания ──
    struct Row { std::string combo, target, label; int g; };
    std::vector<Row> rows;
    for (auto& a : actions()) {
        const std::string& c = app.binds[a.id];
        if (c.empty()) continue;
        int gi = 0;
        for (int k = 0; k < (int)(sizeof groups / sizeof *groups); ++k) if (std::string(actionGroup(a.id)) == groups[k]) gi = k;
        rows.push_back({c, a.id, a.label, gi});
    }
    for (int i = 0; i < (int)app.brushes.size(); ++i)
        if (!app.brushes[i].key.empty()) rows.push_back({app.brushes[i].key, "brush#" + std::to_string(i), "Кисть «" + app.brushes[i].name + "»", 99});
    std::stable_sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) { return x.g < y.g; });
    cardTitle("Назначенные сочетания");
    static char filter[64] = "";
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10 * S, 6 * S));
    ImGui::InputTextWithHint("##flt", "Поиск по действию или клавише…", filter, sizeof filter);
    ImGui::PopStyleVar();
    std::string fl = filter;
    // Щелчок по строке — сразу записать новую клавишу для этого действия (тип нажатия сохраняется).
    // Правая кнопка — открыть строку в редакторе сверху (сменить тип или действие).
    static std::string rowTarget, rowFrom, stash;
    static int rowType = 0;
    if (!rowTarget.empty() && app.capture != "#row") {   // запись закончилась
        std::string k = app.editKey;
        app.editKey = stash;
        if (!k.empty()) {
            std::string full = k + (rowType == 1 ? kDblS : rowType == 2 ? kHoldS : "");
            if (full != rowFrom) { assignBind(rowTarget, ""); assignBind(rowTarget, full); }
            showToast(full + " — " + targetLabel(rowTarget));
        }
        rowTarget.clear(); rowFrom.clear();
    }
    bool toEditor = false;
    cardBegin("list");
    int shown = 0;
    for (auto& r : rows) {
        if (!fl.empty() && r.label.find(fl) == std::string::npos && r.combo.find(fl) == std::string::npos) continue;
        ++shown;
        ImGui::PushID((r.target + r.combo).c_str());
        float fw = ImGui::GetContentRegionAvail().x, h = ImGui::GetFontSize() + 16 * S;
        ImVec2 a = ImGui::GetCursorScreenPos();
        bool click = ImGui::InvisibleButton("row", ImVec2(fw - 34 * S, h));
        bool hov = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 26);
        if (hv > 0) dl->AddRectFilled(a, ImVec2(a.x + fw, a.y + h), withA(P.fill, hv), R_MD * S);
        dl->AddText(ImVec2(a.x + 8 * S, a.y + (h - ImGui::GetFontSize()) / 2), P.ink, r.label.c_str());
        bool rec = app.capture == "#row" && rowTarget == r.target && rowFrom == r.combo;
        if (rec) {   // ждём клавишу — подсказка вместо значка
            const char* w = app.capturePend.empty() ? "Нажмите клавишу…  Esc — отмена" : app.capturePend.c_str();
            ImVec2 ts = ImGui::CalcTextSize(w);
            ImVec2 c0(a.x + fw - 40 * S - ts.x - 16 * S, a.y + 4 * S), c1(a.x + fw - 40 * S, a.y + h - 4 * S);
            dl->AddRectFilled(c0, c1, withA(P.ac, .16f), R_SM * S);
            dl->AddRect(c0, c1, P.ac, R_SM * S, 0, 1.5f * S);
            dl->AddText(ImVec2(c0.x + 8 * S, a.y + (h - ts.y) / 2), P.ac, w);
            app.uiAnimating = true;
        } else {
            float cw = keyChip(dl, a, r.combo, true);
            keyChip(dl, ImVec2(a.x + fw - 40 * S - cw, a.y + 4 * S), r.combo);
        }
        if (hov && !rec) tip("Щёлкните и нажмите новую клавишу.\nПравая кнопка — открыть в редакторе сверху (тип нажатия, действие).");
        if (click && !rec) {   // записать новую клавишу прямо здесь
            std::string base;
            splitCombo(r.combo, base, rowType);
            rowTarget = r.target; rowFrom = r.combo;
            stash = app.editKey; app.editKey.clear();
            app.capture = "#row"; app.capturePend.clear();
        }
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {   // загрузить в редактор
            std::string base; int type;
            splitCombo(r.combo, base, type);
            app.editKey = base; edType = type; edTarget = r.target; edFrom = r.combo;
            toEditor = true;
        }
        ImGui::SameLine(0, 0);
        ImVec2 xb = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("del", ImVec2(34 * S, h))) assignBind(r.target, "");
        float dh = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 26);
        drawIcon(dl, ImVec2(xb.x + 17 * S, xb.y + h / 2), 15 * S, I_TRASH, lerpCol(P.mut, COLRGB(0xE5, 0x3B, 0x30), dh));
        tip("Убрать сочетание");
        ImGui::PopID();
    }
    if (!shown) hint(fl.empty() ? "Пока ничего не назначено." : "Ничего не найдено.");
    cardEnd();
    if (toEditor) ImGui::SetScrollY(0);   // прокрутка страницы, а не карточки — редактор окажется на виду
    ImGui::Dummy(ImVec2(0, 4 * S));
    if (pushButton("Вернуть все клавиши по умолчанию", 0)) {
        for (auto& a : actions()) app.binds[a.id] = a.def;
        g_explicitBinds.clear();
        auto def = defaultBrushes();
        for (auto& b : app.brushes) { b.key.clear(); for (auto& d : def) if (d.name == b.name) b.key = d.key; }
        saveSettings();
    }
}

static void radialPage() {
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::TextWrapped("Зажмите правую кнопку мыши или кнопку на пере, наведите на пункт и отпустите. "
                       "Пункты идут по часовой стрелке, первый — сверху. Кнопку для меню можно сменить в разделе «Перо и мышь».");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4 * S));
    auto choices = radialChoices();
    auto& items = app.radialItems;
    int del = -1, up = -1;
    cardTitle("Пункты меню");
    cardBegin("items");
    for (int i = 0; i < (int)items.size(); ++i) {
        ImGui::PushID(i);
        if (i) { ImVec2 a = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddLine(a, ImVec2(a.x + ImGui::GetContentRegionAvail().x, a.y), P.ln, 1); }
        ImGui::Dummy(ImVec2(0, 4 * S));
        ImVec2 p = ImGui::GetCursorScreenPos();
        float fh = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + fh / 2, p.y + fh / 2), fh / 2, P.pn, 0);
        ImGui::GetWindowDrawList()->AddCircle(ImVec2(p.x + fh / 2, p.y + fh / 2), fh / 2, P.edge, 0, 1.f);
        drawIcon(ImGui::GetWindowDrawList(), ImVec2(p.x + fh / 2, p.y + fh / 2), 16 * S, itemIcon(items[i]), P.ink);
        ImGui::Dummy(ImVec2(fh, fh));
        ImGui::SameLine(0, 10 * S);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 2 * (fh + 6 * S));
        if (comboBegin("##it", itemLabel(items[i]).c_str())) {
            for (auto& c : choices) {
                std::string lab = itemLabel(c);
                if (c.rfind("brush:", 0) == 0) lab = "Кисть: " + lab;
                if (ImGui::Selectable(lab.c_str(), c == items[i])) { items[i] = c; saveSettings(); }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0, 6 * S);
        ImVec2 b = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("up", ImVec2(fh, fh)) && i > 0) up = i;
        tip("Выше");
        if (ImGui::IsItemHovered()) ImGui::GetWindowDrawList()->AddRectFilled(b, ImVec2(b.x + fh, b.y + fh), P.hv, R_MD * S);
        drawIcon(ImGui::GetWindowDrawList(), ImVec2(b.x + fh / 2, b.y + fh / 2), 16 * S, I_UP, i > 0 ? P.ink : P.ln);
        ImGui::SameLine(0, 6 * S);
        b = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("del", ImVec2(fh, fh))) del = i;
        tip("Убрать пункт");
        if (ImGui::IsItemHovered()) ImGui::GetWindowDrawList()->AddRectFilled(b, ImVec2(b.x + fh, b.y + fh), P.hv, R_MD * S);
        drawIcon(ImGui::GetWindowDrawList(), ImVec2(b.x + fh / 2, b.y + fh / 2), 16 * S, I_TRASH, items.size() > 2 ? P.ink : P.ln);
        ImGui::Dummy(ImVec2(0, 2 * S));
        ImGui::PopID();
    }
    cardEnd();
    if (up > 0) { std::swap(items[up], items[up - 1]); saveSettings(); }
    if (del >= 0 && items.size() > 2) { items.erase(items.begin() + del); saveSettings(); }
    ImGui::BeginDisabled(items.size() >= 12);
    if (ImGui::Button("+ Добавить пункт")) { items.push_back("undo"); saveSettings(); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Вернуть по умолчанию")) { items = defaultRadial(); saveSettings(); }
    ImGui::Dummy(ImVec2(0, 8 * S));
    cardTitle("Вид меню действий");
    cardBegin("rlook");
    row("Размер", "Насколько крупно меню на экране.", 220 * S);
    { float v = app.radialScale; if (valueSlider("rsc", &v, .7f, 1.6f, "%.0f%%", v * 100, 220 * S)) { app.radialScale = v; saveSettings(); } }
    rowEnd();
    row("Подпись в центре", "Название пункта под курсором.", 36 * S);
    if (switchCtl("rlab", &app.radialLabels)) saveSettings();
    rowEnd();
    cardEnd();
    ImGui::Dummy(ImVec2(0, 8 * S));
    cardTitle("Цветовой круг");
    ImGui::PushStyleColor(ImGuiCol_Text, V(P.mut));
    ImGui::TextWrapped("Открывается клавишей %s (зажать — пока держите) или кнопкой мыши и пера — это задаётся в «Перо и мышь».",
                       comboHuman(app.binds["holdColor"]));
    ImGui::PopStyleColor();
    cardBegin("wlook");
    row("Размер", "Насколько крупно круг на экране.", 220 * S);
    { float v = app.wheelScale; if (valueSlider("wsc", &v, .7f, 1.6f, "%.0f%%", v * 100, 220 * S)) { app.wheelScale = v; saveSettings(); } }
    rowEnd();
    row("Недавние цвета вокруг", "Сколько последних цветов показывать по краю. 0 — не показывать.", 220 * S);
    { float v = (float)app.wheelRecent; if (valueSlider("wrc", &v, 0, 16, "%.0f", v, 220 * S)) { app.wheelRecent = (int)std::lround(v); saveSettings(); } }
    rowEnd();
    cardEnd();
}

void settingsWindow() {
    if (!app.showSettings) { app.capture.clear(); return; }
    static int page = 0;
    if (app.settingsTab >= 0) { page = app.settingsTab; app.settingsTab = -1; }
    // по центру холста — между панелью инструментов и боковой панелью; не влезает — по центру окна
    float W = std::min(780 * S, app.winW - 40 * S), H = std::min(600 * S, app.winH - app.titleH - 32 * S);
    ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
    {   // место выбирается при открытии и при смене размера окна; смена мест панелей окно настроек не двигает — кнопка остаётся под пером
        static int placedFrame = -2; static float pw = 0, ph = 0, pS = 0;
        int fr = ImGui::GetFrameCount();
        bool again = placedFrame < fr - 1 || pw != (float)app.winW || ph != (float)app.winH || pS != S;
        placedFrame = fr; pw = (float)app.winW; ph = (float)app.winH; pS = S;
        if (again) ImGui::SetNextWindowPos(dialogCenter(W, H), ImGuiCond_Always, ImVec2(.5f, .5f));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, R_XL * S);
    bool open = ImGui::Begin("##settings", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    if (open) windowShadow();
    if (open) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetWindowPos();
        float navW = 200 * S, head = 56 * S;
        // слева — подложка навигации
        dl->AddRectFilled(o, ImVec2(o.x + navW, o.y + H), cardBg(), R_XL * S, ImDrawFlags_RoundCornersLeft);
        dl->AddLine(ImVec2(o.x + navW, o.y), ImVec2(o.x + navW, o.y + H), P.ln, 1);
        // заголовок раздела навигации
        ImGui::SetCursorPos(ImVec2(20 * S, 18 * S));
        ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.3f);
        ImGui::TextUnformatted("Настройки");
        ImGui::PopFont();
        struct Pg { const char* n; Icon ic; } pages[4] = {{"Общие", I_SETTINGS}, {"Перо и мышь", I_PEN}, {"Клавиши", I_KEYS}, {"Круговые меню", I_RADIAL}};
        float y = head + 8 * S;
        for (int i = 0; i < 4; ++i) {
            ImGui::SetCursorPos(ImVec2(10 * S, y));
            ImGui::PushID(i);
            ImVec2 a = ImGui::GetCursorScreenPos();
            float iw = navW - 20 * S, ih = 38 * S;
            if (ImGui::InvisibleButton("nav", ImVec2(iw, ih))) { page = i; app.capture.clear(); }
            bool hov = ImGui::IsItemHovered(), sel = page == i;
            float hv = anim(ImGui::GetItemID(), sel ? 0.f : hov ? 1.f : 0.f, 24);
            if (sel) dl->AddRectFilled(a, ImVec2(a.x + iw, a.y + ih), withA(P.ac, .13f), R_LG * S);
            else if (hv > 0) dl->AddRectFilled(a, ImVec2(a.x + iw, a.y + ih), withA(P.hv, hv), R_LG * S);
            drawIcon(dl, ImVec2(a.x + 20 * S, a.y + ih / 2), 18 * S, pages[i].ic, sel ? P.ac : P.ink);
            ImFont* nf = sel && g_bold ? g_bold : ImGui::GetFont();
            dl->AddText(nf, ImGui::GetFontSize(), ImVec2(a.x + 38 * S, a.y + (ih - ImGui::GetFontSize()) / 2), P.ink, pages[i].n);
            ImGui::PopID();
            y += ih + 4 * S;
        }
        // справа — шапка страницы и закрыть
        ImGui::SetCursorPos(ImVec2(navW + 24 * S, 18 * S));
        ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.3f);
        ImGui::TextUnformatted(pages[page].n);
        ImGui::PopFont();
        {
            float cb = 32 * S;
            ImGui::SetCursorPos(ImVec2(W - cb - 14 * S, 14 * S));
            ImVec2 a = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("close", ImVec2(cb, cb))) app.showSettings = false;
            if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + cb, a.y + cb), P.hv, R_MD * S);
            float r = 6 * S; ImVec2 c(a.x + cb / 2, a.y + cb / 2);
            dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), P.ink, 1.6f * S);
            dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), P.ink, 1.6f * S);
            tip("Закрыть (Esc)");
        }
        ImGui::SetCursorPos(ImVec2(navW + 1, head));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * S, 8 * S));
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6 * S);
        ImGui::BeginChild("page", ImVec2(W - navW - 2, H - head - 14 * S), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar(2);
        ImVec2 cp = ImGui::GetWindowPos(), cs = ImGui::GetWindowSize();
        float sy = ImGui::GetScrollY(), smax = ImGui::GetScrollMaxY();
        switch (page) {
        case 0: generalPage(); break;
        case 1: penPage(); break;
        case 2: keysPage(); break;
        case 3: radialPage(); break;
        }
        ImGui::Dummy(ImVec2(0, 12 * S));
        {   // край прокрутки — мягкое затухание вместо резкого обреза
            ImDrawList* cdl = ImGui::GetWindowDrawList();
            ImU32 bg = ImGui::GetColorU32(ImGuiCol_WindowBg), clr = bg & 0x00FFFFFF;
            float fh = 18 * S, sw = 10 * S;
            cdl->PushClipRect(cp, ImVec2(cp.x + cs.x, cp.y + cs.y), false);
            if (sy > 1) cdl->AddRectFilledMultiColor(cp, ImVec2(cp.x + cs.x - sw, cp.y + fh), bg, bg, clr, clr);
            if (sy < smax - 1) cdl->AddRectFilledMultiColor(ImVec2(cp.x, cp.y + cs.y - fh), ImVec2(cp.x + cs.x - sw, cp.y + cs.y), clr, clr, bg, bg);
            cdl->PopClipRect();
        }
        ImGui::EndChild();
        if (app.capture.empty() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)) app.showSettings = false;
    }
    ImGui::End();
    if (!app.showSettings) { app.capture.clear(); saveSettings(); }
}

// ---------------------------------------------------------------- радиальное меню
