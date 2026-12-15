#include "app.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

// Стандартные кисти по наборам (как вкладки в SAI 2): основные, линии, художественные, штампы.
std::vector<Brush> defaultBrushes() {
    std::vector<Brush> v;
    auto mk = [&](const char* set, const char* n, float size, float op, float flow, float hard, float sp, int stab, bool ps, bool po) -> Brush& {
        Brush b; b.set = set; b.name = n; b.size = size; b.op = op; b.flow = flow; b.hard = hard; b.sp = sp; b.stab = stab; b.ps = ps; b.po = po;
        v.push_back(b);
        return v.back();
    };
    const char* B = "Основные";
    { Brush& b = mk(B, "Ручка", 5, 1, 1, .95f, .05f, 5, true, false); b.minSize = .45f; b.key = "1"; }                  // ровная линия, лёгкий нажим
    { Brush& b = mk(B, "Кисть", 30, 1, .35f, .55f, .05f, 2, true, true); b.minSize = .3f; b.grain = .2f; b.grainScale = 1; b.key = "2"; }   // мягкая, набирается нажимом, лёгкое зерно бумаги
    { Brush& b = mk(B, "Маркер", 24, .6f, 1, .9f, .04f, 3, false, false); b.ratio = .28f; b.angle = 40; b.key = "3"; }     // скошенный наконечник, полупрозрачный
    mk(B, "Аэрограф", 140, .5f, .05f, 0, .06f, 0, false, true).key = "4";
    { Brush& b = mk(B, "Ластик", 40, 1, 1, .8f, .06f, 0, true, false); b.erase = true; }
    { Brush& b = mk(B, "Палец", 50, 1, .95f, .15f, .04f, 0, true, true); b.kind = K_SMUDGE; b.mix = .85f; b.persist = .9f; b.key = "5"; }
    { Brush& b = mk(B, "Размытие", 80, 1, .6f, .1f, .08f, 0, false, true); b.kind = K_BLUR; b.mix = .5f; b.key = "6"; }
    { Brush& b = mk(B, "Выделение кистью", 40, 1, 1, .8f, .05f, 0, true, false); b.kind = K_SELPEN; }
    { Brush& b = mk(B, "Ластик выделения", 40, 1, 1, .8f, .05f, 0, true, false); b.kind = K_SELERASE; }
    const char* L = "Линии";
    { Brush& b = mk(L, "Карандаш", 5, 1, .8f, .75f, .05f, 2, true, true); b.minSize = .5f; b.grain = .75f; b.grainScale = .45f; }   // графит: мелкое зерно бумаги
    { Brush& b = mk(L, "Бинарное перо", 3, 1, 1, 1, .04f, 3, true, false); b.minSize = .3f; }
    { Brush& b = mk(L, "G-перо", 12, 1, 1, .95f, .04f, 5, true, false); b.minSize = 0; b.pcurve = 1.4f; b.speedSize = .35f; }                 // от волоска до жирной линии
    { Brush& b = mk(L, "Тушь", 16, 1, .95f, .85f, .05f, 7, true, true); b.minSize = .2f; b.ratio = .6f; b.angle = 30; b.speedSize = .45f; }
    { Brush& b = mk(L, "Каллиграфия", 26, 1, 1, .95f, .03f, 6, true, false); b.minSize = .6f; b.ratio = .18f; b.angle = 35; }
    { Brush& b = mk(L, "Ластик-перо", 8, 1, 1, .9f, .04f, 3, true, false); b.erase = true; }
    { Brush& b = mk(L, "Пиксель", 1, 1, 1, 1, .05f, 0, false, false); b.pixel = true; b.key = "7"; }                    // пиксель-арт: чёткие пиксели по сетке
    { Brush& b = mk(L, "Пикс. ластик", 1, 1, 1, 1, .05f, 0, false, false); b.pixel = true; b.erase = true; }
    const char* A = "Художественные";
    { Brush& b = mk(A, "Акварель", 50, 1, .45f, .2f, .06f, 2, true, true); b.kind = K_PAINT; b.mix = .65f; b.persist = .85f; }
    { Brush& b = mk(A, "Масло", 40, 1, .9f, .65f, .05f, 2, true, true); b.kind = K_PAINT; b.mix = .55f; b.persist = .8f; }
    { Brush& b = mk(A, "Гуашь", 32, 1, .95f, .8f, .05f, 2, true, false); b.kind = K_PAINT; b.mix = .2f; b.persist = .4f; }
    { Brush& b = mk(A, "Мел", 28, 1, .9f, .7f, .05f, 0, true, false); b.minSize = .6f; b.grain = .9f; b.grainScale = 1.3f; }   // крупное зерно, сухой край
    mk(A, "Мягкая кисть", 70, 1, .22f, 0, .06f, 0, false, true);
    { Brush& b = mk(A, "Жёсткая кисть", 40, 1, .9f, .85f, .02f, 0, true, false); b.tip = "stamp_bristle2.png"; b.follow = true; b.minSize = .5f; b.grain = .25f; }   // щетина
    { Brush& b = mk(A, "Мягкий палец", 90, 1, .9f, 0, .05f, 0, true, true); b.kind = K_SMUDGE; b.mix = .6f; b.persist = .8f; }
    const char* T = "Штампы";
    { Brush& b = mk(T, "Звёзды", 40, 1, 1, 1, 1.4f, 0, true, false); b.tip = "stamp_star.png"; b.spray = true; b.scatter = 1.2f; b.jitter = .3f; b.sprSize = .7f; b.sprHue = .35f; b.sprVal = .3f; }
    { Brush& b = mk(T, "Сердечки", 40, 1, 1, 1, 1.5f, 0, true, false); b.tip = "stamp_heart.png"; b.scatter = 1; b.jitter = .15f; }
    { Brush& b = mk(T, "Листья", 50, 1, 1, 1, .9f, 0, true, false); b.tip = "stamp_leaf.png"; b.spray = true; b.scatter = .8f; b.jitter = 1; }
    { Brush& b = mk(T, "Листва", 46, 1, 1, 1, 1.1f, 0, true, false); b.tip = "stamp_leaf.png"; b.spray = true; b.scatter = 1.3f; b.jitter = 1; b.sprCount = 3; b.sprSize = .6f; b.sprHue = .2f; b.sprVal = .45f; }
    { Brush& b = mk(T, "Трава", 60, 1, 1, 1, .35f, 0, true, false); b.tip = "stamp_grass.png"; b.jitter = .08f; b.scatter = .25f; }
    { Brush& b = mk(T, "Облака", 120, 1, .25f, 1, .25f, 0, false, true); b.tip = "stamp_cloud.png"; b.scatter = .5f; b.jitter = 1; }
    { Brush& b = mk(T, "Брызги", 70, 1, 1, 1, 1.2f, 0, true, false); b.tip = "stamp_splatter.png"; b.jitter = 1; b.scatter = .6f; }
    { Brush& b = mk(T, "Снежинки", 34, 1, 1, 1, 1.6f, 0, true, false); b.tip = "stamp_snow.png"; b.scatter = 1.5f; b.jitter = 1; }
    { Brush& b = mk(T, "Шум", 60, 1, .6f, 1, .3f, 0, false, true); b.tip = "stamp_grain.png"; b.jitter = 1; b.scatter = .3f; }
    for (auto& b : v) if (b.jitter > 0 || b.scatter > 0) b.spray = true;   // у штампов со случайным поворотом или рассеиванием разброс включён
    return v;
}

// Библиотека: все стандартные кисти — можно вернуть удалённые.
std::vector<LibBrush> libraryBrushes() {
    std::vector<LibBrush> v;
    for (auto& b : defaultBrushes()) {
        const char* d = b.kind == K_SELPEN ? "Рисует выделение кистью" : b.kind == K_SELERASE ? "Стирает выделение кистью" : b.erase ? "Стирает" : b.kind == K_SMUDGE ? "Размазывает и смешивает краски, как пальцем"
                      : b.kind == K_BLUR ? "Размывает под кистью" : b.kind == K_PAINT ? "Краска смешивается с краской на холсте, как настоящая"
                      : !b.tip.empty() ? "Штамп или текстурная кисть" : "Рисует цветом";
        Brush c = b; c.key.clear();
        v.push_back({nullptr, d, c, b.set});
    }
    return v;
}

std::string brushLine(const Brush& b) {
    char buf[700];
    std::snprintf(buf, sizeof buf, "%s\t%g\t%g\t%g\t%g\t%g\t%d\t%d\t%d\t%d\t%s\t%g\t%g\t%g\t%d\t%d\t%d\t%d\t%g\t%g\t%s\t%d\t%s\t%g\t%g\t%g\t%g\t%g\t%g\t%d\t%d", b.name.c_str(), b.size, b.op,
                  b.flow, b.hard, b.sp, b.stab, b.ps, b.po, b.erase, b.tip.c_str(), b.angle, b.jitter, b.scatter, b.follow, b.keep, b.single,
                  b.kind, b.mix, b.persist, b.key.c_str(), b.pigment, b.set.c_str(), b.minSize, b.ratio, b.grain, b.grainScale, b.pcurve, b.speedSize, b.pixel, b.pxRound);
    char ext[96];
    std::snprintf(ext, sizeof ext, "\t%d\t%d\t%g\t%g\t%g", b.spray, b.sprCount, b.sprSize, b.sprHue, b.sprVal);
    return std::string(buf) + ext;
}

static std::vector<std::string> split(const std::string& s, char c);

// ---------------------------------------------------------------- Brushes/brushes.ini: каждая кисть — блок [brush] с понятными ключами
static std::string brushesIniPath() { return app.brushDir.empty() ? std::string() : app.brushDir + "brushes.ini"; }

// Расширенные настройки кисти (динамика, отражения, неподдерживаемое из файла) — строки «ключ=значение».
// Пишутся и в brushes.ini, и в .molbrush (после формы, строками ext.*: старые версии их просто пропускают).
std::string brushExtLines(const Brush& b) {
    std::string o;
    char buf[160];
    if (b.flipX) o += "flipX=1\n";
    if (b.flipY) o += "flipY=1\n";
    if (!b.unsupported.empty()) o += "unsupported=" + b.unsupported + "\n";
    if (!b.tex.empty()) {
        std::snprintf(buf, sizeof buf, "|%g|%g|%g|%g|%d|%d\n", b.texScale, b.texDepth, b.texBright, b.texContrast, (int)b.texInvert, b.texMode);
        o += "texture=" + b.tex + buf;
    }
    if (b.dual) {
        std::snprintf(buf, sizeof buf, "|%g|%g|%g|%d|%d\n", b.dualSize, b.dualSp, b.dualScatter, b.dualCount, b.dualMode);
        o += "dualBrush=" + b.dualTip + buf;
    }
    if (b.wet) { std::snprintf(buf, sizeof buf, "wetEdges=%g\n", b.wetAmount); o += buf; }
    if (b.stabMode) o += "stabilizerMode=" + std::to_string(b.stabMode) + "\n";
    if (b.pstab >= 0) o += "pressureSmoothing=" + std::to_string(b.pstab) + "\n";
    if (b.dyn.custom) {
        o += "dynamics=custom\n";
        for (int p = 0; p < DP_COUNT; ++p) for (int s = 0; s < DS_COUNT; ++s) {
            const DynLink& L = b.dyn.l[p][s];
            if (!L.on) continue;
            std::snprintf(buf, sizeof buf, "dyn.%s.%s=%g %g %g %g", dynParKey(p), dynSrcKey(s), L.lo, L.hi, L.curve, L.range);
            o += buf;
            if (L.np >= 2) {   // точки кривой: x,y;x,y;
                o += " ";
                for (int i = 0; i < L.np; ++i) { std::snprintf(buf, sizeof buf, "%g,%g;", L.cx[i], L.cy[i]); o += buf; }
            }
            o += "\n";
        }
    }
    return o;
}
bool applyBrushExt(Brush& b, const std::string& k, const std::string& v) {
    if (k == "flipX") b.flipX = std::atoi(v.c_str());
    else if (k == "flipY") b.flipY = std::atoi(v.c_str());
    else if (k == "unsupported") b.unsupported = v;
    else if (k == "texture") {   // имя|масштаб|сила|яркость|контраст|инверсия|режим
        size_t bar = v.find('|');
        b.tex = v.substr(0, bar);
        int inv = 0, mode = 0;
        if (bar != std::string::npos) std::sscanf(v.c_str() + bar, "|%f|%f|%f|%f|%d|%d", &b.texScale, &b.texDepth, &b.texBright, &b.texContrast, &inv, &mode);
        b.texInvert = inv; b.texMode = std::clamp(mode, 0, 7);
    }
    else if (k == "dualBrush") {   // форма|размер|интервал|разброс|количество|режим
        size_t bar = v.find('|');
        b.dual = true; b.dualTip = v.substr(0, bar);
        if (bar != std::string::npos) std::sscanf(v.c_str() + bar, "|%f|%f|%f|%d|%d", &b.dualSize, &b.dualSp, &b.dualScatter, &b.dualCount, &b.dualMode);
        b.dualMode = std::clamp(b.dualMode, 0, 7); b.dualCount = std::clamp(b.dualCount, 1, 16);
    }
    else if (k == "stabilizerMode") b.stabMode = std::clamp(std::atoi(v.c_str()), 0, 1);
    else if (k == "pressureSmoothing") b.pstab = std::clamp(std::atoi(v.c_str()), -1, 15);
    else if (k == "wetEdges") { b.wet = true; b.wetAmount = std::clamp((float)std::atof(v.c_str()), 0.f, 1.f); }
    else if (k == "dynamics") b.dyn.custom = v == "custom";
    else if (k.rfind("dyn.", 0) == 0) {
        size_t d = k.find('.', 4);
        if (d == std::string::npos) return true;
        std::string pk = k.substr(4, d - 4), sk = k.substr(d + 1);
        int p = -1, s = -1;
        for (int i = 0; i < DP_COUNT; ++i) if (pk == dynParKey(i)) p = i;
        for (int i = 0; i < DS_COUNT; ++i) if (sk == dynSrcKey(i)) s = i;
        if (p < 0 || s < 0) return true;   // неизвестная связь из более новой версии — пропускаем
        DynLink L; L.on = true;
        std::sscanf(v.c_str(), "%f %f %f %f", &L.lo, &L.hi, &L.curve, &L.range);
        {   // необязательные точки кривой пятым словом
            int sp = 0; size_t q = 0;
            while (sp < 4 && q != std::string::npos) { q = v.find(' ', q); if (q != std::string::npos) { ++q; ++sp; } }
            if (sp == 4 && q != std::string::npos) {
                const char* c = v.c_str() + q;
                float x, y; int used = 0;
                while (L.np < 8 && std::sscanf(c, "%f,%f;%n", &x, &y, &used) == 2 && used > 0) { L.cx[L.np] = x; L.cy[L.np] = y; ++L.np; c += used; }
                if (L.np < 2) L.np = 0;
            }
        }
        L.curve = std::clamp(L.curve, .1f, 10.f);
        b.dyn.l[p][s] = L;
    } else return false;
    return true;
}

static std::string brushIni(const Brush& b) {
    std::string o = "[brush]\n";
    char buf[96];
    auto s = [&](const char* k, const std::string& v) { o += k; o += "="; o += v; o += "\n"; };
    auto f = [&](const char* k, float v) { std::snprintf(buf, sizeof buf, "%g", v); s(k, buf); };
    auto i = [&](const char* k, int v) { s(k, std::to_string(v)); };
    s("name", b.name); s("set", b.set); s("key", b.key); s("tip", b.tip);
    f("size", b.size); f("opacity", b.op); f("flow", b.flow); f("hardness", b.hard); f("spacing", b.sp); i("stabilizer", b.stab);
    i("pressureSize", b.ps); i("pressureOpacity", b.po); f("minSize", b.minSize); f("pressureCurve", b.pcurve); f("speedSize", b.speedSize);
    i("eraser", b.erase); i("kind", b.kind); f("mix", b.mix); f("persist", b.persist); i("pigment", b.pigment);
    f("angle", b.angle); f("jitter", b.jitter); f("scatter", b.scatter);
    i("spray", b.spray); i("sprayCount", b.sprCount); f("spraySize", b.sprSize); f("sprayHue", b.sprHue); f("sprayValue", b.sprVal); i("followDirection", b.follow); i("keepColors", b.keep); i("singleStamp", b.single);
    f("ratio", b.ratio); f("grain", b.grain); f("grainScale", b.grainScale); i("pixel", b.pixel); i("pixelRound", b.pxRound);
    o += brushExtLines(b);
    return o;
}

static std::vector<Brush> parseBrushesIni(const std::string& text) {
    std::vector<Brush> out;
    std::istringstream in(text);
    std::string line;
    Brush* b = nullptr;
    std::vector<char> sprayKnown;   // в блоке был ключ spray (иначе — файл старше разброса)
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line == "[brush]") { out.push_back(Brush{}); b = &out.back(); b->set.clear(); sprayKnown.push_back(0); continue; }
        auto eq = line.find('=');
        if (!b || eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        float x = (float)std::atof(v.c_str());
        int n = std::atoi(v.c_str());
        if (k == "name") b->name = v; else if (k == "set") b->set = v; else if (k == "key") b->key = v; else if (k == "tip") b->tip = v;
        else if (k == "size") b->size = std::max(1.f, x); else if (k == "opacity") b->op = std::clamp(x, 0.f, 1.f); else if (k == "flow") b->flow = std::clamp(x, 0.f, 1.f);
        else if (k == "hardness") b->hard = std::clamp(x, 0.f, 1.f); else if (k == "spacing") b->sp = std::max(.01f, x); else if (k == "stabilizer") b->stab = std::clamp(n, 0, 15);
        else if (k == "pressureSize") b->ps = n; else if (k == "pressureOpacity") b->po = n; else if (k == "minSize") b->minSize = std::clamp(x, 0.f, 1.f);
        else if (k == "pressureCurve") b->pcurve = std::clamp(x, .2f, 5.f); else if (k == "speedSize") b->speedSize = std::clamp(x, -1.f, 1.f);
        else if (k == "eraser") b->erase = n; else if (k == "kind") b->kind = std::clamp(n, 0, K_COUNT - 1); else if (k == "mix") b->mix = std::clamp(x, 0.f, 1.f);
        else if (k == "persist") b->persist = std::clamp(x, 0.f, 1.f); else if (k == "pigment") b->pigment = n;
        else if (k == "spray") { b->spray = n; sprayKnown.back() = 1; }
        else if (k == "sprayCount") b->sprCount = std::clamp(n, 1, 8); else if (k == "spraySize") b->sprSize = std::clamp(x, 0.f, 1.f);
        else if (k == "sprayHue") b->sprHue = std::clamp(x, 0.f, 1.f); else if (k == "sprayValue") b->sprVal = std::clamp(x, 0.f, 1.f);
        else if (k == "angle") b->angle = x; else if (k == "jitter") b->jitter = x; else if (k == "scatter") b->scatter = x;
        else if (k == "followDirection") b->follow = n; else if (k == "keepColors") b->keep = n; else if (k == "singleStamp") b->single = n;
        else if (k == "ratio") b->ratio = std::clamp(x, .02f, 1.f); else if (k == "grain") b->grain = std::clamp(x, 0.f, 1.f); else if (k == "grainScale") b->grainScale = std::clamp(x, .1f, 8.f);
        else if (k == "pixel") b->pixel = n; else if (k == "pixelRound") b->pxRound = n;
        else applyBrushExt(*b, k, v);
    }
    for (size_t i = 0; i < out.size(); ++i) if (!sprayKnown[i]) out[i].spray = out[i].jitter > 0 || out[i].scatter > 0;
    for (auto& q : out) if (q.set.empty()) q.set = "Основные";
    out.erase(std::remove_if(out.begin(), out.end(), [](const Brush& q) { return q.name.empty(); }), out.end());
    return out;
}

// Строки «ключ=значение» раскладываем по разделам, чтобы файл читался глазами.
static const char* iniSection(const std::string& k) {
    auto pre = [&](const char* p) { return k.rfind(p, 0) == 0; };
    if (pre("bind.") || pre("btnClick") || pre("btnDbl") || pre("mouse") || pre("penBtn") || k == "radial" || pre("radial") || pre("wheel") || k == "curve" || k == "holdPick" || k == "holdDelay") return "Keys";
    if (pre("panel") || pre("collapsed.") || k == "float" || k == "layout" || pre("toolbar") || k == "showMap" || pre("nav")) return "Panels";
    if (k == "recentFile" || k == "recent" || k == "refPath" || k == "palIdx" || k == "gmPreset") return "Recent";
    if (pre("fill") || pre("liq") || pre("grad") || pre("sel") || pre("wand") || pre("sym") || pre("px") || pre("grid") || pre("persp") || k == "quickShape" ||
        k == "vecEraseWhole" || k == "brushSet" || k == "cur" || k == "prev" || k == "color" || k == "color2" || k == "crispZoom" || k == "brushVer") return "Tools";
    return "General";
}
static std::string iniArrange(const std::string& flat) {
    static const char* order[] = {"General", "Panels", "Tools", "Keys", "Recent"};
    std::map<std::string, std::string> sec;
    std::istringstream in(flat);
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        sec[iniSection(line.substr(0, eq))] += line + "\n";
    }
    std::string o = "; Molbert — настройки. Можно править вручную, пока программа закрыта.\n; Кисти — в Brushes/brushes.ini, палитры — в Palettes.\n";
    for (auto* n : order) if (sec.count(n)) o += std::string("\n[") + n + "]\n" + sec[n];
    return o;
}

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
    if (p.size() > 22) b.set = p[22];
    if (p.size() > 24) { b.minSize = std::clamp((float)std::atof(p[23].c_str()), 0.f, 1.f); b.ratio = std::clamp((float)std::atof(p[24].c_str()), .1f, 1.f); }
    if (p.size() > 28) { b.pcurve = std::clamp((float)std::atof(p[27].c_str()), .2f, 5.f); b.speedSize = std::clamp((float)std::atof(p[28].c_str()), -1.f, 1.f); }
    if (p.size() > 26) { b.grain = std::clamp((float)std::atof(p[25].c_str()), 0.f, 1.f); b.grainScale = std::clamp((float)std::atof(p[26].c_str()), .1f, 8.f); }
    if (p.size() > 30) { b.pixel = p[29] == "1"; b.pxRound = p[30] == "1"; }
    if (p.size() > 35) {
        b.spray = p[31] == "1"; b.sprCount = std::clamp(std::atoi(p[32].c_str()), 1, 8);
        b.sprSize = std::clamp((float)std::atof(p[33].c_str()), 0.f, 1.f); b.sprHue = std::clamp((float)std::atof(p[34].c_str()), 0.f, 1.f);
        b.sprVal = std::clamp((float)std::atof(p[35].c_str()), 0.f, 1.f);
    } else b.spray = b.jitter > 0 || b.scatter > 0;   // старый файл: разброс был, если были поворот или рассеивание
    if (b.set.empty()) b.set = "Основные";
    if (b.size < 1) b.size = 1;
    if (b.sp < .01f) b.sp = .01f;
    return true;
}

std::vector<std::string> g_explicitBinds;
std::vector<std::string> defaultToolbar();   // ui.cpp

// Одно сочетание — одно действие. Сочетание, заданное пользователем, важнее стандартного.
void fixBindConflicts() {
    for (size_t i = 0; i < app.brushes.size(); ++i) {   // клавиши кистей: одна клавиша — одна кисть, действия важнее
        std::string& k = app.brushes[i].key;
        if (k.empty()) continue;
        for (size_t j = 0; j < i; ++j) if (app.brushes[j].key == k) { k.clear(); break; }
    }
    auto isExplicit = [](const std::string& id) { return std::find(g_explicitBinds.begin(), g_explicitBinds.end(), id) != g_explicitBinds.end(); };
    for (auto& b : app.brushes) {   // клавиша кисти, назначенная пользователем, важнее стандартной клавиши нового действия
        if (b.key.empty()) continue;
        for (auto& a : actions()) if (app.binds[a.id] == b.key) { if (isExplicit(a.id)) b.key.clear(); else app.binds[a.id].clear(); break; }
    }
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
    app.panelOrder = {"color", "mixer", "brushes", "brush", "layers", "ref", "history"};
    app.panelCollapsed = {{"ref", true}};
    g_explicitBinds.clear();
    app.recent = {{.11f, .11f, .13f}, {1, 1, 1}, {1, .35f, .21f}, {.18f, .44f, .93f}, {.95f, .76f, .31f}, {.23f, .62f, .36f}};
    app.pals.clear(); app.palIdx = 0; app.gmUser.clear(); app.layouts.clear(); app.panelFloat.clear();
    size_t n = 0;
    char* data = (char*)SDL_LoadFile(path().c_str(), &n);
    if (!data) { app.palette(); fixBindConflicts(); return; }
    std::string all(data, n);
    SDL_free(data);
    std::vector<Brush> br;
    int brushVer = 1;
    std::istringstream in(all);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;   // комментарии и заголовки разделов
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
        else if (k == "color2") std::sscanf(v.c_str(), "%f %f %f", &app.color2[0], &app.color2[1], &app.color2[2]);
        else if (k == "recent") {
            app.recent.clear();
            for (auto& s : split(v, ';')) { std::array<float, 3> c{}; if (std::sscanf(s.c_str(), "%f %f %f", &c[0], &c[1], &c[2]) == 3) app.recent.push_back(c); }
        } else if (k == "curve") f(app.curve);
        else if (k == "fillTol") { f(app.fillTol); app.fillTol = std::clamp(app.fillTol, 0.f, 1.f); }
        else if (k == "fillOp") { f(app.fillOp); app.fillOp = std::clamp(app.fillOp, .01f, 1.f); }
        else if (k == "fillAll") app.fillSrc = std::clamp(std::atoi(v.c_str()), 0, 1);
        else if (k == "fillGrow") app.fillGrow = std::clamp(std::atoi(v.c_str()), 0, 4);
        else if (k == "fillGap") app.fillGap = std::clamp(std::atoi(v.c_str()), 0, 20);
        else if (k == "vecEraseWhole") app.cv.vecEraseWhole = v == "1";
        else if (k == "palette" || k == "palset") {   // palette= — старый формат (одна палитра), palset=имя|цвета
            Palette pl;
            std::string cols = v;
            if (k == "palset") { size_t bar = v.find('|'); pl.name = v.substr(0, bar); cols = bar == std::string::npos ? "" : v.substr(bar + 1); }
            else pl.name = "Мои цвета";
            for (auto& s : split(cols, ';')) { std::array<float, 3> c{}; if (std::sscanf(s.c_str(), "%f %f %f", &c[0], &c[1], &c[2]) == 3) pl.colors.push_back(c); }
            if (pl.name.empty()) pl.name = "Палитра";
            app.pals.push_back(std::move(pl));
        }
        else if (k == "gmPreset") {   // имя|pos r g b;…
            App::GmPreset g; size_t bar = v.find('|'); g.name = v.substr(0, bar);
            if (bar != std::string::npos) for (auto& x : split(v.substr(bar + 1), ';')) { std::array<float, 4> st{}; if (std::sscanf(x.c_str(), "%f %f %f %f", &st[0], &st[1], &st[2], &st[3]) == 4) g.stops.push_back(st); }
            if (g.stops.size() >= 2 && app.gmUser.size() < 24) app.gmUser.push_back(g);
        }
        else if (k == "palIdx") app.palIdx = std::atoi(v.c_str());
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
        else if (k == "brushSet") app.brushSet = v;
        else if (k == "quickShape") app.quickShape = v == "1";
        else if (k == "holdPick") app.holdPick = v == "1";
        else if (k == "holdDelay") { f(app.holdDelay); app.holdDelay = std::clamp(app.holdDelay, .2f, 2.f); }
        else if (k == "gradMode") app.gradMode = std::clamp(std::atoi(v.c_str()), 0, 2);
        else if (k == "gradToClear") app.gradToClear = v == "1";
        else if (k == "selFill") app.selFill = v == "1";
        else if (k == "selHatch") app.selHatch = v == "1";
        else if (k == "nav") std::sscanf(v.c_str(), "%d %d %d %d", &app.navX, &app.navY, &app.navW, &app.navH);
        else if (k == "navOpen") app.navOpen = v == "1";
        else if (k == "menuStay") app.menuStay = v == "1";
        else if (k == "pxPerfect") app.pxPerfect = v == "1";
        else if (k == "pxGrid") app.pxGrid = v == "1";
        else if (k == "crispZoom") app.crispZoom = v == "1";
        else if (k == "symRays") app.symRays = std::clamp(std::atoi(v.c_str()), 3, 12);
        else if (k == "symKaleido") app.symKaleido = v == "1";
        else if (k == "selEdge") app.selEdge = std::clamp((float)std::atof(v.c_str()), 1.f, 300.f);
        else if (k == "liqMode") app.liqMode = std::clamp(std::atoi(v.c_str()), 0, 3);
        else if (k == "liqSize") app.liqSize = std::clamp((float)std::atof(v.c_str()), 5.f, 2000.f);
        else if (k == "liqStrength") app.liqStrength = std::clamp((float)std::atof(v.c_str()), .05f, 1.f);
        else if (k == "gridSize") { f(app.gridSize); app.gridSize = std::clamp(app.gridSize, 4.f, 1000.f); }
        else if (k == "wandTol") { f(app.wandTol); app.wandTol = std::clamp(app.wandTol, 0.f, 1.f); }
        else if (k == "wandAll") app.wandAll = v == "1";
        else if (k == "autosaveMin") app.autosaveMin = std::clamp(std::atoi(v.c_str()), 0, 60);
        else if (k == "timelapse") app.timelapse = v == "1";
        else if (k == "tlFormat") app.tlFormat = std::clamp(std::atoi(v.c_str()), 0, 1);
        else if (k == "perspSnap") app.perspSnap = v == "1";
        else if (k == "uiFont") { app.uiFont = std::clamp(std::atoi(v.c_str()), 0, 3); }
        else if (k == "uiScale") { f(app.uiScale); app.uiScale = std::clamp(app.uiScale, .75f, 2.f); }
        else if (k == "window") {
            if (v == "max") app.winMode = 0; else if (v == "full") app.winMode = 2;
            else if (std::sscanf(v.c_str(), "%dx%d", &app.winPW, &app.winPH) == 2) { app.winMode = 1; app.winPW = std::clamp(app.winPW, 640, 8192); app.winPH = std::clamp(app.winPH, 480, 8192); }
        }
        else if (k == "showStartup") app.showStartup = v == "1";
        else if (k == "accent") std::sscanf(v.c_str(), "%f %f %f", &app.accent[0], &app.accent[1], &app.accent[2]);
        else if (k == "mouseRight") app.mouseRight = v;
        else if (k == "mouseMiddle") app.mouseMiddle = v;
        else if (k == "penBtn1") app.penBtn1 = v;
        else if (k == "penBtn2") app.penBtn2 = v;
        else if (k.size() == 9 && k.rfind("btnClick", 0) == 0 && k[8] >= '0' && k[8] <= '3') app.btnClick[k[8] - '0'] = v;
        else if (k.size() == 7 && k.rfind("btnDbl", 0) == 0 && k[6] >= '0' && k[6] <= '3') app.btnDbl[k[6] - '0'] = v;
        else if (k == "exportFmt") app.exportFmt = std::clamp(std::atoi(v.c_str()), 0, 4);
        else if (k == "jpgQ") app.jpgQ = std::clamp(std::atoi(v.c_str()), 1, 100);
        else if (k == "perfMode") { app.perfMode = v == "1"; app.perfModeSaved = true; }
        else if (k == "panelSide") app.panelSide = std::clamp(std::atoi(v.c_str()), 0, 1);
        else if (k == "toolbarSide") app.toolbarSide = std::clamp(std::atoi(v.c_str()), 0, 3);
        else if (k == "toolbar") { app.toolbarItems.clear(); for (auto& s : split(v, ',')) if (!s.empty()) app.toolbarItems.push_back(s); }
        else if (k == "radial") { app.radialItems.clear(); for (auto& s : split(v, '|')) if (!s.empty()) app.radialItems.push_back(s); }
        else if (k == "recentFile") { if (app.recentFiles.size() < 10) app.recentFiles.push_back(v); }
        else if (k == "panelOrder") {
            std::vector<std::string> o;
            static const char* known[] = {"color", "mixer", "brushes", "brush", "layers", "ref", "history"};   // «Перо» живёт в настройках; история — в самом низу
            for (auto& x : split(v, '|')) for (auto* kn : known) if (x == kn && std::find(o.begin(), o.end(), x) == o.end()) o.push_back(x);
            auto ins = [&](const char* id, const char* before) {   // новые разделы — на разумное место
                if (std::find(o.begin(), o.end(), id) != o.end()) return;
                auto it = std::find(o.begin(), o.end(), before);
                o.insert(it, id);
            };
            ins("brushes", "brush");
            if (std::find(o.begin(), o.end(), "mixer") == o.end()) {   // смеситель появился позже — сразу под «Цветом», свёрнутым
                auto it = std::find(o.begin(), o.end(), "color");
                o.insert(it == o.end() ? o.begin() : it + 1, "mixer");
                if (!app.panelCollapsed.count("mixer")) app.panelCollapsed["mixer"] = true;
            }
            for (auto* kn : known) if (std::find(o.begin(), o.end(), kn) == o.end()) o.push_back(kn);
            app.panelOrder = o;
        } else if (k.rfind("collapsed.", 0) == 0) app.panelCollapsed[k.substr(10)] = v == "1";
        else if (k == "float") {   // id x y|…
            app.panelFloat.clear();
            for (auto& x : split(v, '|')) { char id[32]; float fx, fy; if (std::sscanf(x.c_str(), "%31s %f %f", id, &fx, &fy) == 3) app.panelFloat[id] = {fx, fy}; }
        }
        else if (k == "layout") { size_t bar = v.find('|'); if (bar != std::string::npos && app.layouts.size() < 16) app.layouts.push_back({v.substr(0, bar), v.substr(bar + 1)}); }
    }
    if (br.empty()) {   // кисти — в отдельном файле (старые версии держали их в settings.ini)
        std::string bp = brushesIniPath();
        size_t bn = 0;
        if (char* bd = bp.empty() ? nullptr : (char*)SDL_LoadFile(bp.c_str(), &bn)) { br = parseBrushesIni(std::string(bd, bn)); SDL_free(bd); }
    }
    if (!br.empty()) app.brushes = br;
    else brushVer = 1000;   // кистей в настройках нет — стандартные уже новые, переносить нечего
    if (brushVer < 2) {   // старые стандартные пресеты (если их не меняли) — на новые
        auto def = defaultBrushes();
        for (auto& b : app.brushes) for (int i = 0; i < 3; ++i)
            if (b.name == def[i].name && b.tip.empty() && ((i == 0 && b.hard > .94f) || (i == 1 && b.flow > .34f && b.flow < .36f) || (i == 2 && b.op > .64f && b.op < .66f))) {
                std::string n = b.name; b = def[i]; b.name = n;
            }
    }
    if (brushVer < 7) {   // убраны «Смешивание» и «Краска»: смешивает палец
        app.brushes.erase(std::remove_if(app.brushes.begin(), app.brushes.end(), [](const Brush& x) {
            return (x.name == "Смешивание" && x.kind == K_MIX) || (x.name == "Краска" && x.kind == K_PAINT);
        }), app.brushes.end());
        for (auto& x : app.brushes) { if (x.kind == K_MIX || x.kind == K_PAINT) x.kind = K_SMUDGE; x.pigment = true; }
    }
    if (brushVer >= 8 && brushVer < 9) {   // кисть выделения и её ластик
        for (auto& d : defaultBrushes())
            if ((d.kind == K_SELPEN || d.kind == K_SELERASE) && std::none_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == d.name; }))
                app.brushes.push_back(d);
    }
    if (brushVer < 8) {   // наборы кистей: добавляем недостающие стандартные, ключи — как у стандартных
        auto def = defaultBrushes();
        for (auto& d : def) {
            auto it = std::find_if(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == d.name; });
            if (it == app.brushes.end()) app.brushes.push_back(d);
            else { it->set = d.set; it->key = d.key; }
        }
        for (auto& x : app.brushes) {   // одна клавиша — одна кисть
            if (x.key.empty()) continue;
            for (auto& d : def) if (d.key == x.key && d.name != x.name) x.key.clear();
        }
    }
    if (brushVer < 17) {   // кисти .abr — снова как в Photoshop (16 делала из них «кисти» своими настройками)
        for (auto& x : app.brushes)
            if (x.tip.rfind("abr_", 0) == 0 && x.follow && x.angle == 90 && x.flow == .75f) {
                x.ps = false; x.po = false; x.follow = false; x.angle = 0; x.jitter = 0; x.flow = 1; x.minSize = 0;
                x.sp = .25f;   // исходный интервал не сохранился; 25 % — обычный для таких наборов (точно — повторным импортом)
            }
    }
    if (brushVer < 16) {   // кисти из файлов без динамики вели себя как штампы — теперь как кисти
        for (auto& x : app.brushes)
            if (x.tip.rfind("imp_", 0) == 0 && !x.keep && !x.follow && x.minSize >= .5f) importedBrushFeel(x);
    }
    if (brushVer < 15) {   // кисти из файлов (.abr, GIMP, Krita…) раньше начинали с размера во весь отпечаток (до 1000 px)
        for (auto& x : app.brushes)
            if ((x.tip.rfind("abr_", 0) == 0 || x.tip.rfind("imp_", 0) == 0) && x.size >= 600) x.size = 120;
    }
    if (brushVer < 14) {   // разброс у штампов: «Звёзды» с разным размером и цветом, новая «Листва»
        auto def = defaultBrushes();
        for (auto& x : app.brushes) for (auto& d : def)
            if (x.name == "Звёзды" && d.name == "Звёзды" && x.tip == d.tip) { x.spray = true; x.sprSize = d.sprSize; x.sprHue = d.sprHue; x.sprVal = d.sprVal; }
        for (auto& d : def) if (d.name == "Листва" && std::none_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == d.name; }))
            app.brushes.push_back(d);
    }
    if (brushVer < 13) {   // пиксель-арт: «Пиксель» и «Пикс. ластик» в наборе «Линии»
        for (auto& d : defaultBrushes()) if (d.pixel && std::none_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == d.name; })) {
            Brush c = d;
            if (std::any_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.key == c.key; })) c.key.clear();
            app.brushes.push_back(c);
        }
    }
    if (brushVer < 12) {   // тушь и G-перо: тоньше на быстром штрихе, как настоящие
        auto def = defaultBrushes();
        for (auto& x : app.brushes) for (auto& d : def)
            if (x.name == d.name && (d.name == "G-перо" || d.name == "Тушь")) { x.speedSize = d.speedSize; x.pcurve = d.pcurve; }
    }
    if (brushVer < 11) {   // кисти на зерне бумаги вместо отпечатков-картинок: ровнее и без полос
        auto def = defaultBrushes();
        static const char* upd[] = {"Кисть", "Карандаш", "Мел", "Жёсткая кисть"};
        for (auto& x : app.brushes) for (auto* n : upd) if (x.name == n)
            for (auto& d : def) if (d.name == n) { std::string k = x.key, st = x.set; x = d; x.key = k; x.set = st; }
    }
    if (brushVer < 10) {   // у стандартных кистей появился характер: щетина, скошенный маркер, нажим с сужением
        auto def = defaultBrushes();
        static const char* upd[] = {"Ручка", "Кисть", "Маркер", "Бинарное перо", "G-перо", "Тушь", "Жёсткая кисть"};
        for (auto& x : app.brushes) for (auto* n : upd) if (x.name == n)
            for (auto& d : def) if (d.name == n) { std::string k = x.key, st = x.set; x = d; x.key = k; x.set = st; }
        for (auto& d : def) if (d.name == std::string("Каллиграфия") && std::none_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& x) { return x.name == d.name; }))
            app.brushes.push_back(d);
    }
    if (app.brushes.empty()) app.brushes = defaultBrushes();
    app.palette();   // хотя бы одна палитра есть всегда
    fixBindConflicts();
    if (app.radialItems.size() < 2) app.radialItems = defaultRadial();
    if (app.cur < 0 || app.cur >= (int)app.brushes.size()) app.cur = 0;
    if (app.prev < 0 || app.prev >= (int)app.brushes.size() || app.brushes[app.prev].erase) app.prev = 0;
    if (app.curve < .2f || app.curve > 4.f) app.curve = 1;
}

// Настройки пишутся не на каждое движение ползунка, а через полсекунды тишины (flushSettings в главном цикле),
// и атомарно: сначала во временный файл, потом подмена — при сбое старые настройки целы.
static bool g_setDirty = false;
static Uint64 g_setT = 0;
void saveSettings() { g_setDirty = true; g_setT = SDL_GetTicks(); }
void flushSettings(bool force) {
    if (!g_setDirty || (!force && SDL_GetTicks() - g_setT < 500)) return;
    g_setDirty = false;
    saveSettingsNow();
}

void saveSettingsNow() {
    savePalettesToFolder();
    mixerSave();   // палитры — отдельными .gpl в Palettes
    std::string o;
    char buf[512];
    std::string bp = brushesIniPath();
    if (bp.empty()) for (auto& b : app.brushes) o += "brush=" + brushLine(b) + "\n";
    else {
        std::string bo = "; Кисти Molbert. Каждая кисть — блок [brush]. Формы отпечатков — в папке Shapes.\n";
        for (auto& b : app.brushes) bo += "\n" + brushIni(b);
        std::string btmp = bp + ".tmp";
        if (SDL_SaveFile(btmp.c_str(), bo.data(), bo.size()) && !SDL_RenamePath(btmp.c_str(), bp.c_str())) { SDL_RemovePath(bp.c_str()); SDL_RenamePath(btmp.c_str(), bp.c_str()); }
    }
    std::snprintf(buf, sizeof buf, "cur=%d\nprev=%d\ncolor=%g %g %g\ncurve=%g\ndark=%d\nvsync=%d\nnewW=%d\nnewH=%d\n", app.cur, app.prev,
                  app.color[0], app.color[1], app.color[2], app.curve, app.dark, app.vsync, app.newW, app.newH);
    o += buf;
    o += "palIdx=" + std::to_string(app.palIdx) + "\n";
    for (auto& g : app.gmUser) {
        o += "gmPreset=" + g.name + "|";
        for (auto& st : g.stops) { std::snprintf(buf, sizeof buf, "%g %g %g %g;", st[0], st[1], st[2], st[3]); o += buf; }
        o += "\n";
    }
    o += "recent=";
    for (auto& c : app.recent) { std::snprintf(buf, sizeof buf, "%g %g %g;", c[0], c[1], c[2]); o += buf; }
    o += "\n";
    for (auto& [k, v] : app.binds) o += "bind." + k + "=" + v + "\n";
    o += "brushVer=17\n";
    o += "selEdge=" + std::to_string(app.selEdge) + "\n";
    o += "nav=" + std::to_string(app.navX) + " " + std::to_string(app.navY) + " " + std::to_string(app.navW) + " " + std::to_string(app.navH) + "\nnavOpen=" + std::string(app.navOpen ? "1" : "0") + "\n";
    o += "tlFormat=" + std::to_string(app.tlFormat) + "\n";
    o += std::string("menuStay=") + (app.menuStay ? "1" : "0") + "\n";
    o += std::string("pxPerfect=") + (app.pxPerfect ? "1" : "0") + "\npxGrid=" + (app.pxGrid ? "1" : "0") + "\ncrispZoom=" + (app.crispZoom ? "1" : "0") + "\n";
    o += "symRays=" + std::to_string(app.symRays) + "\nsymKaleido=" + std::string(app.symKaleido ? "1" : "0") + "\n";
    o += "liqMode=" + std::to_string(app.liqMode) + "\nliqSize=" + std::to_string(app.liqSize) + "\nliqStrength=" + std::to_string(app.liqStrength) + "\n";
    std::snprintf(buf, sizeof buf, "panelW=%g\nradialScale=%g\nwheelScale=%g\nwheelRecent=%d\nradialLabels=%d\n", app.panelW, app.radialScale, app.wheelScale,
                  app.wheelRecent, app.radialLabels);
    o += buf;
    o += "refPath=" + app.refPath + "\n";
    std::snprintf(buf, sizeof buf, "color2=%g %g %g\nbrushSet=", app.color2[0], app.color2[1], app.color2[2]);
    o += buf + app.brushSet + "\n";
    std::snprintf(buf, sizeof buf, "quickShape=%d\nholdPick=%d\nholdDelay=%g\ngradMode=%d\ngradToClear=%d\nselFill=%d\nselHatch=%d\n", app.quickShape, app.holdPick, app.holdDelay, app.gradMode, app.gradToClear, app.selFill, app.selHatch);
    o += buf;
    o += std::string("showMap=") + (app.showMap ? "1" : "0") + "\n";
    std::snprintf(buf, sizeof buf, "gridSize=%g\nwandTol=%g\nwandAll=%d\nautosaveMin=%d\ntimelapse=%d\nperspSnap=%d\n", app.gridSize, app.wandTol, app.wandAll,
                  app.autosaveMin, app.timelapse, app.perspSnap);
    o += buf;
    std::snprintf(buf, sizeof buf, "fillTol=%g\nfillOp=%g\nfillAll=%d\nfillGrow=%d\nfillGap=%d\nvecEraseWhole=%d\n", app.fillTol, app.fillOp, app.fillSrc, app.fillGrow, app.fillGap, app.cv.vecEraseWhole ? 1 : 0);
    o += buf;
    o += "window=" + (app.winMode == 0 ? std::string("max") : app.winMode == 2 ? std::string("full") : std::to_string(app.winPW) + "x" + std::to_string(app.winPH)) + "\n";
    o += "uiFont=" + std::to_string(app.uiFont) + "\n";
    std::snprintf(buf, sizeof buf, "uiScale=%g\nshowStartup=%d\naccent=%g %g %g\n", app.uiScale, app.showStartup, app.accent[0], app.accent[1], app.accent[2]);
    o += buf;
    o += "mouseRight=" + app.mouseRight + "\nmouseMiddle=" + app.mouseMiddle + "\npenBtn1=" + app.penBtn1 + "\npenBtn2=" + app.penBtn2 + "\n";
    for (int i = 0; i < 4; ++i) o += "btnClick" + std::to_string(i) + "=" + app.btnClick[i] + "\nbtnDbl" + std::to_string(i) + "=" + app.btnDbl[i] + "\n";
    o += "exportFmt=" + std::to_string(app.exportFmt) + "\njpgQ=" + std::to_string(app.jpgQ) + "\n";
    o += std::string("perfMode=") + (app.perfMode ? "1" : "0") + "\n";
    o += "panelSide=" + std::to_string(app.panelSide) + "\ntoolbarSide=" + std::to_string(app.toolbarSide) + "\n";
    if (!app.toolbarItems.empty() && app.toolbarItems != defaultToolbar()) {   // свой состав панели инструментов (стандартный не пишем — обновится вместе с программой)
        o += "toolbar=";
        for (auto& t : app.toolbarItems) o += t + ",";
        o += "\n";
    }
    o += "radial=";
    for (auto& r : app.radialItems) o += r + "|";
    o += "\nfloat=";
    for (auto& [id, pos] : app.panelFloat) { std::snprintf(buf, sizeof buf, "%s %g %g|", id.c_str(), pos[0], pos[1]); o += buf; }
    for (auto& l : app.layouts) o += "\nlayout=" + l.name + "|" + l.data;
    o += "\npanelOrder=";
    for (auto& r : app.panelOrder) o += r + "|";
    o += "\n";
    for (auto& [k, v] : app.panelCollapsed) o += "collapsed." + k + "=" + (v ? "1\n" : "0\n");
    for (auto& f : app.recentFiles) o += "recentFile=" + f + "\n";
    o = iniArrange(o);
    std::string tmp = path() + ".tmp";
    if (!SDL_SaveFile(tmp.c_str(), o.data(), o.size())) return;
    if (!SDL_RenamePath(tmp.c_str(), path().c_str())) { SDL_RemovePath(path().c_str()); SDL_RenamePath(tmp.c_str(), path().c_str()); }
}

// Раскладка одной строкой: порядок; свёрнутые; отдельные окна; ширина панели; панель видна.
// Пример: order=color,brushes,…;col=ref,history;float=layers 40 200,…;w=300;panel=1
std::string layoutString() {
    std::string o = "order=";
    for (auto& id : app.panelOrder) o += id + ",";
    o += ";col=";
    for (auto& [id, c] : app.panelCollapsed) if (c) o += id + ",";
    o += ";float=";
    char b[96];
    for (auto& [id, p] : app.panelFloat) { std::snprintf(b, sizeof b, "%s %g %g,", id.c_str(), p[0], p[1]); o += b; }
    std::snprintf(b, sizeof b, ";w=%g;panel=%d;side=%d;tb=%d", app.panelW, app.showPanel ? 1 : 0, app.panelSide, app.toolbarSide);
    return o + b;
}
void applyLayoutString(const std::string& str) {
    for (auto& part : split(str, ';')) {
        size_t eq = part.find('=');
        if (eq == std::string::npos) continue;
        std::string k = part.substr(0, eq), v = part.substr(eq + 1);
        if (k == "order") {
            std::vector<std::string> o;
            for (auto& x : split(v, ',')) if (!x.empty() && std::find(app.panelOrder.begin(), app.panelOrder.end(), x) != app.panelOrder.end()) o.push_back(x);
            for (auto& x : app.panelOrder) if (std::find(o.begin(), o.end(), x) == o.end()) o.push_back(x);   // разделы, которых тогда не было
            app.panelOrder = o;
        } else if (k == "col") {
            for (auto& [id, c] : app.panelCollapsed) c = false;
            for (auto& x : split(v, ',')) if (!x.empty()) app.panelCollapsed[x] = true;
        } else if (k == "float") {
            app.panelFloat.clear();
            for (auto& x : split(v, ',')) { char id[32]; float fx, fy; if (std::sscanf(x.c_str(), "%31s %f %f", id, &fx, &fy) == 3) app.panelFloat[id] = {fx, fy}; }
        } else if (k == "w") app.panelW = std::clamp((float)std::atof(v.c_str()), 240.f, 600.f);
        else if (k == "panel") app.showPanel = v == "1";
        else if (k == "side") app.panelSide = std::clamp(std::atoi(v.c_str()), 0, 1);
        else if (k == "tb") app.toolbarSide = std::clamp(std::atoi(v.c_str()), 0, 3);
    }
    saveSettings();
}
