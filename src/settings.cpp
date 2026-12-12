#include "app.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

std::vector<Brush> defaultBrushes() {
    std::vector<Brush> b(9);
    // Ручка — чёткая и непрозрачная; кисть — мягкая, набирается нажимом; маркер — ровный полупрозрачный.
    b[0].name = "Ручка";    b[0].size = 4;   b[0].op = 1;   b[0].flow = 1;   b[0].hard = .92f; b[0].sp = .05f; b[0].stab = 5; b[0].ps = true;  b[0].po = false;
    b[1].name = "Кисть";    b[1].size = 30;  b[1].op = 1;   b[1].flow = .12f; b[1].hard = .35f; b[1].sp = .12f; b[1].stab = 2; b[1].ps = true;  b[1].po = true;
    b[2].name = "Маркер";   b[2].size = 16;  b[2].op = .55f; b[2].flow = 1;  b[2].hard = .8f;  b[2].sp = .05f; b[2].stab = 3; b[2].ps = false; b[2].po = false;
    b[3].name = "Аэрограф"; b[3].size = 140; b[3].op = .5f; b[3].flow = .05f; b[3].hard = 0;   b[3].sp = .06f; b[3].stab = 0; b[3].ps = false; b[3].po = true;
    b[4].name = "Ластик";   b[4].size = 40;  b[4].op = 1;   b[4].flow = 1;   b[4].hard = .8f;  b[4].sp = .06f; b[4].stab = 0; b[4].ps = true;  b[4].po = false; b[4].erase = true;
    // Смешивающие: подхватывают краску с холста (как «Акварель» в SAI), палец размазывает, размытие смягчает.
    // «Смешивание» только смешивает краску на холсте (своего цвета не добавляет), палец размазывает, размытие смягчает.
    b[5].name = "Смешивание"; b[5].size = 90; b[5].op = 1; b[5].flow = .6f;  b[5].hard = 0;    b[5].sp = .1f; b[5].stab = 2; b[5].ps = true;  b[5].po = true; b[5].kind = K_MIX;    b[5].mix = 0;    b[5].persist = .5f;
    b[6].name = "Палец";      b[6].size = 50; b[6].op = 1; b[6].flow = .95f; b[6].hard = .15f; b[6].sp = .04f; b[6].stab = 0; b[6].ps = true;  b[6].po = true; b[6].kind = K_SMUDGE; b[6].mix = .85f; b[6].persist = .9f;
    b[7].name = "Размытие";   b[7].size = 80; b[7].op = 1; b[7].flow = .6f;  b[7].hard = .1f;  b[7].sp = .08f; b[7].stab = 0; b[7].ps = false; b[7].po = true; b[7].kind = K_BLUR;   b[7].mix = .5f;
    // «Краска» кладёт свой цвет и смешивается с краской холста как пигменты: жёлтый по синему — зелёный
    b[8].name = "Краска"; b[8].size = 36; b[8].op = 1; b[8].flow = .85f; b[8].hard = .55f; b[8].sp = .05f; b[8].stab = 2; b[8].ps = true; b[8].po = true;
    b[8].kind = K_PAINT; b[8].mix = .45f; b[8].persist = .7f;
    const char* keys[9] = {"1", "2", "3", "4", "", "5", "6", "7", "8"};   // у ластика — E
    for (int i = 0; i < 9; ++i) b[i].key = keys[i];
    return b;
}

// Библиотека: готовые кисти (по мотивам стандартного набора SAI и привычных инструментов), их можно добавить к своим.
std::vector<LibBrush> libraryBrushes() {
    std::vector<LibBrush> v;
    auto add = [&](const char* group, const char* desc, Brush b) { v.push_back({group, desc, b}); };
    auto mk = [](const char* n, float size, float flow, float hard, float sp, int stab, bool ps, bool po) {
        Brush b; b.name = n; b.size = size; b.flow = flow; b.hard = hard; b.sp = sp; b.stab = stab; b.ps = ps; b.po = po; return b;
    };
    auto def = defaultBrushes();
    add("Линия", "Тонкая ровная линия для скетча и лайна", def[0]);
    { Brush b = mk("Карандаш", 4, .55f, .7f, .06f, 2, true, true); b.scatter = .12f; add("Линия", "Сухая зернистая линия, светлее при слабом нажиме", b); }
    add("Линия", "Твёрдый край без растушёвки, толщина от нажима — для чёткого лайна", mk("Бинарное перо", 3, 1, 1, .04f, 3, true, false));
    add("Линия", "Классическое перо: сильно меняет толщину от нажима", mk("G-перо", 9, 1, .95f, .04f, 5, true, false));
    add("Линия", "Мягкая тушь, плавные утолщения, линия сглаживается", mk("Тушь", 14, .95f, .85f, .05f, 7, true, true));
    add("Заливка цветом", "Мягкая кисть с подложкой краски", def[1]);
    add("Заливка цветом", "Полупрозрачный маркер, слои краски не набегают внутри мазка", def[2]);
    add("Заливка цветом", "Широкое мягкое напыление", def[3]);
    add("Заливка цветом", "Большая мягкая кисть для теней и света", mk("Мягкая кисть", 70, .22f, 0, .06f, 0, false, true));
    add("Заливка цветом", "Плотная кисть с чётким краем — заливать формы", mk("Жёсткая кисть", 30, .85f, .9f, .05f, 0, true, false));
    { Brush b = mk("Мел", 22, .45f, .55f, .14f, 0, true, true); b.scatter = .35f; b.jitter = 1; add("Заливка цветом", "Рыхлый, зернистый мазок", b); }
    { Brush b = mk("Акварель", 40, .5f, .25f, .06f, 2, true, true); b.kind = K_MIX; b.mix = .55f; b.persist = .55f;
      add("Смешивание", "Как «Акварель» в SAI: краска кисти смешивается с краской на холсте", b); }
    { Brush b = mk("Гуашь", 30, .85f, .6f, .05f, 2, true, true); b.kind = K_MIX; b.mix = .8f; b.persist = .35f;
      add("Смешивание", "Плотная краска, слегка подхватывает цвет под собой", b); }
    add("Краски", "Кладёт цвет и смешивается с краской на холсте как настоящие краски: жёлтый по синему — зелёный", def[8]);
    { Brush b = mk("Масло", 44, .9f, .65f, .05f, 2, true, true); b.kind = K_PAINT; b.mix = .6f; b.persist = .8f;
      add("Краски", "Густая краска: сильно смешивается и тянет за собой цвета холста", b); }
    { Brush b = mk("Акрил", 28, .95f, .8f, .05f, 2, true, false); b.kind = K_PAINT; b.mix = .2f; b.persist = .4f;
      add("Краски", "Плотная, кроющая краска: смешивается мало, быстро возвращается к своему цвету", b); }
    { Brush b = mk("Влажная кисть", 60, .45f, .2f, .05f, 2, true, true); b.kind = K_PAINT; b.mix = .7f; b.persist = .85f;
      add("Краски", "Мягкая влажная кисть для перетекающих цветов", b); }
    add("Смешивание", "Сливает краски на холсте в плавный переход, своего цвета не кладёт", def[5]);
    add("Смешивание", "Размазывает краску, как пальцем", def[6]);
    add("Смешивание", "Смягчает и размывает под кистью", def[7]);
    add("Ластики", "Обычный ластик", def[4]);
    { Brush b = mk("Мягкий ластик", 70, .3f, 0, .06f, 0, false, true); b.erase = true; add("Ластики", "Стирает мягко, слоями — подчищать свет и тени", b); }
    { Brush b = mk("Жёсткий ластик", 16, 1, .95f, .04f, 0, true, false); b.erase = true; add("Ластики", "Чёткий край — подчищать лайн", b); }
    for (auto& x : v) x.b.key.clear();
    return v;
}

std::string brushLine(const Brush& b) {
    char buf[700];
    std::snprintf(buf, sizeof buf, "%s\t%g\t%g\t%g\t%g\t%g\t%d\t%d\t%d\t%d\t%s\t%g\t%g\t%g\t%d\t%d\t%d\t%d\t%g\t%g\t%s\t%d", b.name.c_str(), b.size, b.op,
                  b.flow, b.hard, b.sp, b.stab, b.ps, b.po, b.erase, b.tip.c_str(), b.angle, b.jitter, b.scatter, b.follow, b.keep, b.single,
                  b.kind, b.mix, b.persist, b.key.c_str(), b.pigment);
    return buf;
}

static std::vector<std::string> split(const std::string& s, char c);

bool parseBrushLine(const std::string& v, Brush& b) {
    auto p = split(v, '\t');
    if (p.size() < 10) return false;
    b = Brush{}; b.name = p[0];
    b.size = (float)std::atof(p[1].c_str()); b.op = (float)std::atof(p[2].c_str()); b.flow = (float)std::atof(p[3].c_str());
    b.hard = (float)std::atof(p[4].c_str()); b.sp = (float)std::atof(p[5].c_str()); b.stab = std::atoi(p[6].c_str());
    b.ps = p[7] == "1"; b.po = p[8] == "1"; b.erase = p[9] == "1";
    if (p.size() > 10) b.tip = p[10];
    if (p.size() > 16) {
        b.angle = (float)std::atof(p[11].c_str()); b.jitter = (float)std::atof(p[12].c_str());
        b.scatter = (float)std::atof(p[13].c_str()); b.follow = p[14] == "1"; b.keep = p[15] == "1"; b.single = p[16] == "1";
    }
    if (p.size() > 19) {
        b.kind = std::clamp(std::atoi(p[17].c_str()), 0, K_COUNT - 1);
        b.mix = std::clamp((float)std::atof(p[18].c_str()), 0.f, 1.f); b.persist = std::clamp((float)std::atof(p[19].c_str()), 0.f, 1.f);
    }
    if (p.size() > 20) b.key = p[20];
    if (p.size() > 21) b.pigment = p[21] == "1";
    if (b.size < 1) b.size = 1;
    if (b.sp < .01f) b.sp = .01f;
    return true;
}

std::vector<std::string> g_explicitBinds;

// Одно сочетание — одно действие. Сочетание, заданное пользователем, важнее стандартного.
void fixBindConflicts() {
    for (size_t i = 0; i < app.brushes.size(); ++i) {   // клавиши кистей: одна клавиша — одна кисть, действия важнее
        std::string& k = app.brushes[i].key;
        if (k.empty()) continue;
        for (size_t j = 0; j < i; ++j) if (app.brushes[j].key == k) { k.clear(); break; }
        for (auto& a : actions()) if (!k.empty() && app.binds[a.id] == k) { k.clear(); break; }
    }
    auto isExplicit = [](const std::string& id) { return std::find(g_explicitBinds.begin(), g_explicitBinds.end(), id) != g_explicitBinds.end(); };
    const auto& A = actions();
    for (size_t i = 0; i < A.size(); ++i) {
        std::string k = app.binds[A[i].id];
        if (k.empty()) continue;
        for (size_t j = i + 1; j < A.size(); ++j) {
            if (app.binds[A[j].id] != k) continue;
            bool ei = isExplicit(A[i].id), ej = isExplicit(A[j].id);
            if (ej && !ei) { app.binds[A[i].id] = ""; break; }
            app.binds[A[j].id] = "";
        }
    }
}

std::vector<std::string> defaultRadial() {
    return {"p1", "p2", "eraser", "colorWheel", "undo", "redo", "fit", "flip"};
}

static std::string path() { return app.prefDir + "settings.ini"; }

static std::vector<std::string> split(const std::string& s, char c) {
    std::vector<std::string> out; std::string cur;
    for (char ch : s) { if (ch == c) { out.push_back(cur); cur.clear(); } else cur += ch; }
    out.push_back(cur);
    return out;
}

void loadSettings() {
    for (auto& a : actions()) app.binds[a.id] = a.def;
    app.brushes = defaultBrushes();
    app.radialItems = defaultRadial();
    app.panelOrder = {"color", "brushes", "brush", "layers", "ref", "pen"};
    app.panelCollapsed = {{"ref", true}, {"pen", true}};
    g_explicitBinds.clear();
    app.recent = {{.11f, .11f, .13f}, {1, 1, 1}, {1, .35f, .21f}, {.18f, .44f, .93f}, {.95f, .76f, .31f}, {.23f, .62f, .36f}};
    size_t n = 0;
    char* data = (char*)SDL_LoadFile(path().c_str(), &n);
    if (!data) { fixBindConflicts(); return; }
    std::string all(data, n);
    SDL_free(data);
    std::vector<Brush> br;
    int brushVer = 1;
    std::istringstream in(all);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        auto f = [&](float& x) { x = (float)std::atof(v.c_str()); };
        if (k == "brush") {
            Brush b;
            if (parseBrushLine(v, b)) br.push_back(b);
        } else if (k == "cur") app.cur = std::atoi(v.c_str());
        else if (k == "brushVer") brushVer = std::atoi(v.c_str());
        else if (k == "prev") app.prev = std::atoi(v.c_str());
        else if (k == "color") std::sscanf(v.c_str(), "%f %f %f", &app.color[0], &app.color[1], &app.color[2]);
        else if (k == "recent") {
            app.recent.clear();
            for (auto& s : split(v, ';')) { std::array<float, 3> c{}; if (std::sscanf(s.c_str(), "%f %f %f", &c[0], &c[1], &c[2]) == 3) app.recent.push_back(c); }
        } else if (k == "curve") f(app.curve);
        else if (k == "fillTol") { f(app.fillTol); app.fillTol = std::clamp(app.fillTol, 0.f, 1.f); }
        else if (k == "fillOp") { f(app.fillOp); app.fillOp = std::clamp(app.fillOp, .01f, 1.f); }
        else if (k == "fillAll") app.fillAll = v == "1";
        else if (k == "fillGrow") app.fillGrow = std::clamp(std::atoi(v.c_str()), 0, 4);
        else if (k == "palette") {
            app.palette.clear();
            for (auto& s : split(v, ';')) { std::array<float, 3> c{}; if (std::sscanf(s.c_str(), "%f %f %f", &c[0], &c[1], &c[2]) == 3) app.palette.push_back(c); }
        }
        else if (k == "dark") app.dark = v == "1";
        else if (k == "vsync") app.vsync = v == "1";
        else if (k == "newW") app.newW = std::atoi(v.c_str());
        else if (k == "newH") app.newH = std::atoi(v.c_str());
        else if (k.rfind("bind.", 0) == 0) {
            std::string id = k.substr(5);
            bool known = false;
            for (auto& a : actions()) if (id == a.id) known = true;
            // сохранённое совпадает со стандартным — значит, пользователь его не менял
            for (auto& a : actions()) if (id == a.id && v != a.def) g_explicitBinds.push_back(id);
            if (known) app.binds[id] = v;
        }
        else if (k == "panelW") { f(app.panelW); app.panelW = std::clamp(app.panelW, 240.f, 600.f); }
        else if (k == "radialScale") { f(app.radialScale); app.radialScale = std::clamp(app.radialScale, .7f, 1.6f); }
        else if (k == "wheelScale") { f(app.wheelScale); app.wheelScale = std::clamp(app.wheelScale, .7f, 1.6f); }
        else if (k == "wheelRecent") app.wheelRecent = std::clamp(std::atoi(v.c_str()), 0, 16);
        else if (k == "radialLabels") app.radialLabels = v == "1";
        else if (k == "refPath") app.refPath = v;
        else if (k == "showMap") app.showMap = v == "1";
        else if (k == "gridSize") { f(app.gridSize); app.gridSize = std::clamp(app.gridSize, 4.f, 1000.f); }
        else if (k == "wandTol") { f(app.wandTol); app.wandTol = std::clamp(app.wandTol, 0.f, 1.f); }
        else if (k == "wandAll") app.wandAll = v == "1";
        else if (k == "autosaveMin") app.autosaveMin = std::clamp(std::atoi(v.c_str()), 0, 60);
        else if (k == "timelapse") app.timelapse = v == "1";
        else if (k == "perspSnap") app.perspSnap = v == "1";
        else if (k == "uiScale") { f(app.uiScale); app.uiScale = std::clamp(app.uiScale, .75f, 1.75f); }
        else if (k == "showStartup") app.showStartup = v == "1";
        else if (k == "accent") std::sscanf(v.c_str(), "%f %f %f", &app.accent[0], &app.accent[1], &app.accent[2]);
        else if (k == "mouseRight") app.mouseRight = v;
        else if (k == "mouseMiddle") app.mouseMiddle = v;
        else if (k == "penBtn1") app.penBtn1 = v;
        else if (k == "penBtn2") app.penBtn2 = v;
        else if (k == "exportFmt") app.exportFmt = std::clamp(std::atoi(v.c_str()), 0, 4);
        else if (k == "jpgQ") app.jpgQ = std::clamp(std::atoi(v.c_str()), 1, 100);
        else if (k == "radial") { app.radialItems.clear(); for (auto& s : split(v, '|')) if (!s.empty()) app.radialItems.push_back(s); }
        else if (k == "recentFile") { if (app.recentFiles.size() < 10) app.recentFiles.push_back(v); }
        else if (k == "panelOrder") {
            std::vector<std::string> o;
            static const char* known[] = {"color", "brushes", "brush", "layers", "ref", "pen"};
            for (auto& x : split(v, '|')) for (auto* kn : known) if (x == kn && std::find(o.begin(), o.end(), x) == o.end()) o.push_back(x);
            auto ins = [&](const char* id, const char* before) {   // новые разделы — на разумное место
                if (std::find(o.begin(), o.end(), id) != o.end()) return;
                auto it = std::find(o.begin(), o.end(), before);
                o.insert(it, id);
            };
            ins("brushes", "brush"); ins("ref", "pen");
            for (auto* kn : known) if (std::find(o.begin(), o.end(), kn) == o.end()) o.push_back(kn);
            app.panelOrder = o;
        } else if (k.rfind("collapsed.", 0) == 0) app.panelCollapsed[k.substr(10)] = v == "1";
    }
    if (!br.empty()) app.brushes = br;
    if (brushVer < 2) {   // старые стандартные пресеты (если их не меняли) — на новые
        auto def = defaultBrushes();
        for (auto& b : app.brushes) for (int i = 0; i < 3; ++i)
            if (b.name == def[i].name && b.tip.empty() && ((i == 0 && b.hard > .94f) || (i == 1 && b.flow > .34f && b.flow < .36f) || (i == 2 && b.op > .64f && b.op < .66f))) {
                std::string n = b.name; b = def[i]; b.name = n;
            }
    }
    if (brushVer < 3) {   // новые стандартные кисти: смешивание, палец, размытие
        auto def = defaultBrushes();
        for (int i = 5; i < 8; ++i) {
            bool has = false;
            for (auto& b : app.brushes) if (b.name == def[i].name) has = true;
            if (!has) app.brushes.push_back(def[i]);
        }
    }
    if (brushVer < 4) {   // у каждой кисти своя клавиша; новые настройки смешивающих кистей
        auto def = defaultBrushes();
        for (auto& b : app.brushes) {
            for (auto& d : def) if (b.name == d.name) {
                b.key = d.key;
                if (b.kind != K_NORMAL && b.kind == d.kind) { std::string k = b.key; b = d; b.key = k; }
            }
        }
        const char* spare[] = {"8", "9", "0"};
        int si = 0;
        for (auto& b : app.brushes) if (b.key.empty() && !b.erase && si < 3) b.key = spare[si++];
    }
    if (brushVer < 5) {   // новая кисть «Краска» и смешивание как у настоящих красок
        auto def = defaultBrushes();
        if (std::none_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == def[8].name; })) {
            Brush k = def[8];
            for (auto& x : app.brushes) if (x.key == k.key) k.key.clear();
            app.brushes.push_back(k);
        }
        for (auto& x : app.brushes) x.pigment = true;
    }
    if (brushVer < 6)   // смешивание стало спектральным и тяжелее: отпечатки чуть реже, мазок так же плавный
        for (auto& x : app.brushes) if (x.name == "Смешивание" && x.kind == K_MIX && x.sp < .1f) x.sp = .1f;
    fixBindConflicts();
    if (app.radialItems.size() < 2) app.radialItems = defaultRadial();
    if (app.cur < 0 || app.cur >= (int)app.brushes.size()) app.cur = 0;
    if (app.prev < 0 || app.prev >= (int)app.brushes.size() || app.brushes[app.prev].erase) app.prev = 0;
    if (app.curve < .2f || app.curve > 4.f) app.curve = 1;
}

void saveSettings() {
    std::string o;
    char buf[512];
    for (auto& b : app.brushes) o += "brush=" + brushLine(b) + "\n";
    std::snprintf(buf, sizeof buf, "cur=%d\nprev=%d\ncolor=%g %g %g\ncurve=%g\ndark=%d\nvsync=%d\nnewW=%d\nnewH=%d\n", app.cur, app.prev,
                  app.color[0], app.color[1], app.color[2], app.curve, app.dark, app.vsync, app.newW, app.newH);
    o += buf;
    o += "palette=";
    for (auto& c : app.palette) { std::snprintf(buf, sizeof buf, "%g %g %g;", c[0], c[1], c[2]); o += buf; }
    o += "\n";
    o += "recent=";
    for (auto& c : app.recent) { std::snprintf(buf, sizeof buf, "%g %g %g;", c[0], c[1], c[2]); o += buf; }
    o += "\n";
    for (auto& [k, v] : app.binds) o += "bind." + k + "=" + v + "\n";
    o += "brushVer=6\n";
    std::snprintf(buf, sizeof buf, "panelW=%g\nradialScale=%g\nwheelScale=%g\nwheelRecent=%d\nradialLabels=%d\n", app.panelW, app.radialScale, app.wheelScale,
                  app.wheelRecent, app.radialLabels);
    o += buf;
    o += "refPath=" + app.refPath + "\n";
    o += std::string("showMap=") + (app.showMap ? "1" : "0") + "\n";
    std::snprintf(buf, sizeof buf, "gridSize=%g\nwandTol=%g\nwandAll=%d\nautosaveMin=%d\ntimelapse=%d\nperspSnap=%d\n", app.gridSize, app.wandTol, app.wandAll,
                  app.autosaveMin, app.timelapse, app.perspSnap);
    o += buf;
    std::snprintf(buf, sizeof buf, "fillTol=%g\nfillOp=%g\nfillAll=%d\nfillGrow=%d\n", app.fillTol, app.fillOp, app.fillAll, app.fillGrow);
    o += buf;
    std::snprintf(buf, sizeof buf, "uiScale=%g\nshowStartup=%d\naccent=%g %g %g\n", app.uiScale, app.showStartup, app.accent[0], app.accent[1], app.accent[2]);
    o += buf;
    o += "mouseRight=" + app.mouseRight + "\nmouseMiddle=" + app.mouseMiddle + "\npenBtn1=" + app.penBtn1 + "\npenBtn2=" + app.penBtn2 + "\n";
    o += "exportFmt=" + std::to_string(app.exportFmt) + "\njpgQ=" + std::to_string(app.jpgQ) + "\n";
    o += "radial=";
    for (auto& r : app.radialItems) o += r + "|";
    o += "\npanelOrder=";
    for (auto& r : app.panelOrder) o += r + "|";
    o += "\n";
    for (auto& [k, v] : app.panelCollapsed) o += "collapsed." + k + "=" + (v ? "1\n" : "0\n");
    for (auto& f : app.recentFiles) o += "recentFile=" + f + "\n";
    SDL_SaveFile(path().c_str(), o.data(), o.size());
}
