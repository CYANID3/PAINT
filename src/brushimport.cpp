// Импорт кистей из других программ. Переносится форма отпечатка; поведение (нажим, интервал) подбирается похожим.
//   GIMP .gbr / .gih            — формы кистей
//   Krita .bundle               — ZIP: пресеты paintoppresets/*.kpp (движок pixel/paintbrush) с формами из brushes/;
//                                  без пресетов — только формы
//   Krita .kpp                  — один пресет (формы-картинки берутся из папки рядом, если есть)
//   Procreate .brushset / .brush — ZIP: Shape.png каждой кисти (белое — краска)
//   Картинки и папки картинок   — например, SAI: brushtex / elemap (.bmp) — каждая картинка становится кистью
#include "app.h"
#include "stb_image.h"
#include "stb_image_write.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <map>

void selectBrush(int i);
std::string g_importNote;   // что из последнего набора не перенесено целиком (пресеты чужих движков и т. п.)

namespace {
struct Tip {
    std::string name; int w = 0, h = 0; std::vector<uint8_t> a; float spacing = -1; bool color = false; std::vector<uint8_t> rgba;
    bool hasBrush = false; Brush brush;   // настройки кисти из файла (пресет Krita) — без своих добавок
};

std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
bool ends(const std::string& s, const char* e) { std::string l = lower(s); size_t n = std::strlen(e); return l.size() >= n && l.compare(l.size() - n, n, e) == 0; }
std::string stemOf(std::string p) {
    while (!p.empty() && (p.back() == '/' || p.back() == '\\')) p.pop_back();
    size_t s = p.find_last_of("/\\");
    if (s != std::string::npos) p = p.substr(s + 1);
    size_t d = p.find_last_of('.');
    return d == std::string::npos || d == 0 ? p : p.substr(0, d);
}
uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

// GIMP .gbr: заголовок (big-endian): размер заголовка, версия, ширина, высота, байт на пиксель, «GIMP», интервал %, имя.
bool parseGbr(const uint8_t* d, size_t n, Tip& t, size_t* used = nullptr) {
    if (n < 20) return false;
    uint32_t hs = be32(d), ver = be32(d + 4), w = be32(d + 8), h = be32(d + 12), bpp = be32(d + 16);
    if (hs < 20 || hs > n || w == 0 || h == 0 || w > 8192 || h > 8192 || (bpp != 1 && bpp != 4)) return false;
    size_t px = size_t(w) * h * bpp;
    if (hs + px > n) return false;
    if (ver >= 2 && hs >= 28 && std::memcmp(d + 20, "GIMP", 4) == 0) {
        t.spacing = be32(d + 24) / 100.f;
        std::string nm((const char*)d + 28, hs - 28);
        nm = nm.c_str();
        if (!nm.empty()) t.name = nm;
    } else if (hs > 20) { std::string nm((const char*)d + 20, hs - 20); nm = nm.c_str(); if (!nm.empty()) t.name = nm; }
    t.w = (int)w; t.h = (int)h;
    const uint8_t* p = d + hs;
    if (bpp == 1) t.a.assign(p, p + px);   // 255 — краска
    else { t.color = true; t.rgba.assign(p, p + px); t.a.resize(size_t(w) * h); for (size_t i = 0; i < size_t(w) * h; ++i) t.a[i] = p[i * 4 + 3]; }
    if (used) *used = hs + px;
    return true;
}

// GIMP .gih: текстовый заголовок (имя, число кистей и параметры), затем кисти .gbr подряд. Берём первые несколько разных.
bool parseGih(const uint8_t* d, size_t n, std::vector<Tip>& out, const std::string& fallback) {
    size_t p = 0;
    auto line = [&]() { std::string s; while (p < n && d[p] != '\n') s += (char)d[p++]; if (p < n) ++p; return s; };
    std::string name = line();
    std::string params = line();
    int cnt = std::atoi(params.c_str());
    if (cnt <= 0) return false;
    for (int i = 0; i < cnt && p < n; ++i) {
        Tip t; size_t used = 0;
        if (!parseGbr(d + p, n - p, t, &used)) break;
        p += used;
        if (i < 4) { t.name = (name.empty() ? fallback : name) + (cnt > 1 ? " " + std::to_string(i + 1) : ""); out.push_back(std::move(t)); }
    }
    return !out.empty();
}

// Картинка: прозрачная — форма в альфе; непрозрачная — тёмное = краска (или светлое, если так принято в программе).
bool fromImage(const uint8_t* d, size_t n, Tip& t, bool whiteIsPaint) {
    int w, h, c;
    uint8_t* img = stbi_load_from_memory(d, (int)n, &w, &h, &c, 4);
    if (!img) return false;
    size_t N = size_t(w) * h;
    bool opaque = true;
    for (size_t i = 0; i < N; ++i) if (img[i * 4 + 3] < 250) { opaque = false; break; }
    t.w = w; t.h = h; t.a.resize(N);
    for (size_t i = 0; i < N; ++i) {
        const uint8_t* p = img + i * 4;
        int lum = (p[0] * 30 + p[1] * 59 + p[2] * 11) / 100;
        t.a[i] = opaque ? (uint8_t)(whiteIsPaint ? lum : 255 - lum) : p[3];
    }
    stbi_image_free(img);
    return true;
}

// ---------------------------------------------------------------- Krita: пресеты .kpp
// .kpp — PNG-превью, в текстовом фрагменте «preset» — XML: <Preset paintopid="…"><param name="…"><![CDATA[…]]></param>…
// Движок pixel (paintbrush): форма в brush_definition (auto_brush — круг с затуханием, png/gbr_brush — картинка),
// опции «Pressure<Опция>» = включена, <Опция>Sensor — источники с кривыми, <Опция>Value — сила, curveMode 0 — умножение.
std::string pngText(const std::vector<uint8_t>& png, const char* key) {
    size_t p = 8;
    while (p + 12 <= png.size()) {
        uint32_t len = uint32_t(png[p]) << 24 | uint32_t(png[p + 1]) << 16 | uint32_t(png[p + 2]) << 8 | png[p + 3];
        if (p + 12 + len > png.size()) break;
        const char* t = (const char*)&png[p + 4];
        const char* c = (const char*)&png[p + 8];
        std::string k(c, strnlen(c, len));
        if (k == key && len > k.size() + 1) {
            const char* v = c + k.size() + 1;
            size_t vn = len - k.size() - 1;
            if (!std::memcmp(t, "tEXt", 4)) return std::string(v, vn);
            bool z = !std::memcmp(t, "zTXt", 4);
            if (!std::memcmp(t, "iTXt", 4)) {   // флаг сжатия, метод, язык\0, перевод ключа\0, текст
                bool comp = vn > 0 && v[0];
                size_t q = 2;
                while (q < vn && v[q]) ++q;
                ++q;
                while (q < vn && v[q]) ++q;
                ++q;
                if (q > vn) return {};
                if (!comp) return std::string(v + q, vn - q);
                v += q; vn -= q; z = true;
                int outn = 0;
                char* o = stbi_zlib_decode_malloc(v, (int)vn, &outn);
                std::string s = o ? std::string(o, outn) : std::string();
                free(o);
                return s;
            }
            if (z && vn > 1) {
                int outn = 0;
                char* o = stbi_zlib_decode_malloc(v + 1, (int)vn - 1, &outn);
                std::string s = o ? std::string(o, outn) : std::string();
                free(o);
                return s;
            }
        }
        p += 12 + len;
    }
    return {};
}
std::string xmlParam(const std::string& xml, const std::string& name) {
    std::string tag = "name=\"" + name + "\"";
    size_t p = xml.find(tag);
    if (p == std::string::npos) return {};
    size_t a = xml.find("<![CDATA[", p), e = xml.find("</param>", p);
    if (a == std::string::npos || e == std::string::npos || a > e) return {};
    a += 9;
    size_t b = xml.rfind("]]>", e);
    std::string v = b != std::string::npos && b >= a ? xml.substr(a, b - a) : std::string();
    while (!v.empty() && (v.back() == ' ' || v.back() == '\n' || v.back() == '\r')) v.pop_back();
    while (!v.empty() && (v[0] == ' ' || v[0] == '\n')) v.erase(0, 1);
    return v;
}
std::string xmlAttr(const std::string& s, const char* a, size_t from = 0, size_t to = std::string::npos) {
    std::string k = std::string(" ") + a + "=\"";
    size_t p = s.find(k, from);
    if (p == std::string::npos || p >= to) return {};
    p += k.size();
    size_t e = s.find('"', p);
    return e == std::string::npos ? std::string() : s.substr(p, e - p);
}
bool xmlTrue(const std::string& v) { return v == "true" || v == "1"; }
float xmlNum(const std::string& v, float d) { return v.empty() ? d : (float)std::atof(v.c_str()); }

// Кривая Krita «x,y;x,y;» → точки связи (не больше 8: лишние прореживаются равномерно).
void kCurve(const std::string& s, DynLink& L) {
    std::vector<std::pair<float, float>> pts;
    const char* c = s.c_str();
    float x, y; int used = 0;
    while (std::sscanf(c, "%f,%f;%n", &x, &y, &used) == 2 && used > 0) { pts.push_back({x, y}); c += used; }
    if (pts.size() < 2) { L.np = 0; return; }
    bool linear = pts.size() == 2 && pts[0].first == 0 && pts[0].second == 0 && pts[1].first == 1 && pts[1].second == 1;
    if (linear) { L.np = 0; return; }
    int n = (int)std::min<size_t>(8, pts.size());
    for (int i = 0; i < n; ++i) {
        size_t k = n == (int)pts.size() ? i : (size_t)std::lround(i * (pts.size() - 1) / double(n - 1));
        L.cx[i] = pts[k].first; L.cy[i] = pts[k].second;
    }
    L.np = (uint8_t)n;
}

struct KSensor { std::string id, curve; float length = 0, offset = 0; };
std::vector<KSensor> kSensors(const std::string& sx) {
    std::vector<KSensor> out;
    auto one = [&](size_t from, size_t to) {
        KSensor s;
        s.id = xmlAttr(sx, "id", from, to);
        size_t c = sx.find("<curve>", from);
        if (c != std::string::npos && c < to) { size_t e = sx.find("</curve>", c); if (e != std::string::npos) s.curve = sx.substr(c + 7, e - c - 7); }
        s.length = xmlNum(xmlAttr(sx, "length", from, to), 0);
        s.offset = xmlNum(xmlAttr(sx, "angleOffset", from, to), 0);
        out.push_back(s);
    };
    std::string id = xmlAttr(sx, "id");
    if (id == "sensorslist") {
        for (size_t p = sx.find("<ChildSensor"); p != std::string::npos; p = sx.find("<ChildSensor", p + 1)) {
            size_t e = sx.find("</ChildSensor>", p), e2 = sx.find("/>", p);
            size_t end = e != std::string::npos ? e : e2;
            one(p, end == std::string::npos ? sx.size() : end + 1);
        }
    } else if (!id.empty()) one(0, sx.size());
    return out;
}

// Картинка формы из brush_definition (png/gbr/gih из набора).
template <class U>
bool kppShape(const std::string& bd, const std::map<std::string, std::vector<uint8_t>>& files, Tip& img, std::string& why, U&& unsup) {
    std::string fn = xmlAttr(bd, "filename");
    auto it = files.find(lower(fn));
    if (it == files.end()) { why = "нет формы " + fn; return false; }
    const auto& f = it->second;
    bool ok = false;
    if (ends(fn, ".png")) ok = fromImage(f.data(), f.size(), img, false);
    else if (ends(fn, ".gbr")) ok = parseGbr(f.data(), f.size(), img);
    else if (ends(fn, ".gih")) { std::vector<Tip> fr; if (parseGih(f.data(), f.size(), fr, fn) && !fr.empty()) { img = std::move(fr[0]); ok = true; } unsup("анимированная форма (.gih): только первый кадр"); }
    if (!ok) why = "форма " + fn + " не читается";
    return ok;
}

// Пресет Krita → кисть. Ничего не добавляется сверх пресета; чего движок не умеет — в unsupported.
bool kppToTip(const std::string& xml, const std::map<std::string, std::vector<uint8_t>>& files, Tip& t, std::string& why,
              const std::map<std::string, std::vector<uint8_t>>* pats = nullptr) {
    std::string op = xmlAttr(xml, "paintopid");
    Brush& b = t.brush;
    std::vector<std::string> uns;
    auto unsup = [&](const std::string& s) { if (std::find(uns.begin(), uns.end(), s) == uns.end()) uns.push_back(s); };
    bool smudge = op == "colorsmudge";
    if (op != "paintbrush" && !smudge) { why = op; return false; }
    t.name = xmlAttr(xml, "name");
    b.flow = 1; b.op = 1; b.stab = 0; b.dyn = Dynamics{}; b.dyn.custom = true; b.ps = b.po = false; b.minSize = 0;
    // форма
    std::string bd = xmlParam(xml, "brush_definition");
    std::string type = xmlAttr(bd, "type");
    float rad2deg = 57.29578f;
    b.sp = std::clamp(xmlNum(xmlAttr(bd, "spacing"), .1f), .005f, 10.f);
    if (xmlTrue(xmlAttr(bd, "useAutoSpacing"))) unsup("автоинтервал");
    b.angle = -xmlNum(xmlAttr(bd, "angle"), 0) * rad2deg;   // Krita: радианы, против часовой
    if (type == "auto_brush") {
        size_t mg = bd.find("<MaskGenerator");
        float d = xmlNum(xmlAttr(bd, "diameter", mg), 40);
        b.size = std::clamp(d, 1.f, 120.f);
        b.ratio = std::clamp(xmlNum(xmlAttr(bd, "ratio", mg), 1), .02f, 1.f);
        float hf = xmlNum(xmlAttr(bd, "hfade", mg), 1), vf = xmlNum(xmlAttr(bd, "vfade", mg), 1);
        b.hard = std::clamp((hf + vf) * .5f, 0.f, .99f);
        if (xmlAttr(bd, "type", mg) == "rect") unsup("прямоугольная форма");
        if (xmlNum(xmlAttr(bd, "spikes", mg), 2) > 2) unsup("лучи формы (spikes)");
        std::string mid = xmlAttr(bd, "id", mg);
        if (!mid.empty() && mid != "default" && mid != "gauss") unsup("профиль края «" + mid + "»");
        if (xmlNum(xmlAttr(bd, "density"), 1) < 1) unsup("плотность формы");
        if (xmlNum(xmlAttr(bd, "randomness"), 0) > 0) unsup("случайность формы");
    } else if (type == "png_brush" || type == "gbr_brush") {
        std::string fn = xmlAttr(bd, "filename");
        Tip img;
        if (!kppShape(bd, files, img, why, unsup)) return false;
        t.w = img.w; t.h = img.h; t.a = std::move(img.a); t.color = img.color; t.rgba = std::move(img.rgba);
        float scale = xmlNum(xmlAttr(bd, "scale"), 1);
        b.size = std::clamp(std::max(t.w, t.h) * scale, 1.f, 120.f);
        if (xmlAttr(bd, "ColorAsMask") == "0" && t.color) b.keep = true;   // цветная картинка без маски — штамп в своих цветах
        if (xmlNum(xmlAttr(bd, "BrightnessAdjustment"), 0) != 0 || xmlNum(xmlAttr(bd, "ContrastAdjustment"), 0) != 0) unsup("яркость/контраст формы");
    } else { why = "форма «" + type + "»"; return false; }
    // опции с датчиками
    auto option = [&](const std::string& name, int par, bool angleLike) {
        if (!xmlTrue(xmlParam(xml, "Pressure" + name))) return;
        float v = std::clamp(xmlNum(xmlParam(xml, name + "Value"), 1), 0.f, 1.f);
        bool same = xmlParam(xml, name + "UseSameCurve") != "false";
        std::string common = xmlParam(xml, name + "commonCurve");
        if (xmlNum(xmlParam(xml, name + "curveMode"), 0) != 0) unsup(name + ": сложение датчиков не умножением");
        for (auto& s : kSensors(xmlParam(xml, name + "Sensor"))) {
            int src = -1;
            if (s.id == "pressure" || s.id == "pressurein") src = DS_PRESSURE;
            else if (s.id == "fuzzy") src = DS_RANDOM;
            else if (s.id == "speed") src = DS_SPEED;
            else if (s.id == "distance" || s.id == "fade") src = DS_DISTANCE;
            else if (s.id == "time") src = DS_TIME;
            else if (s.id == "drawingangle") src = DS_DIRECTION;
            else if (s.id == "rotation") src = DS_ROTATION;
            else if (s.id == "ascension" || s.id == "tiltdirection") src = DS_AZIMUTH;
            else if (s.id == "declination" || s.id == "tiltelevation") src = DS_TILT;
            if (src < 0) { unsup(name + ": датчик «" + s.id + "»"); continue; }
            DynLink L; L.on = true;
            kCurve(same ? common : s.curve, L);
            if (angleLike) {
                if (dynIsAngleSrc(src)) { b.dyn.l[par][src].on = true; b.angle -= s.offset; continue; }   // следовать за направлением / пером
                L.lo = 0; L.hi = -360 * v;
            } else { L.lo = 1 - v; L.hi = 1; }
            if (src == DS_DISTANCE) L.range = s.length > 0 ? s.length / std::max(1.f, b.size * b.sp) : 50;   // длина в пикселях → в отпечатках
            if (src == DS_TIME) L.range = s.length > 0 ? s.length / 1000.f : 2;
            b.dyn.l[par][src] = L;
        }
    };
    option("Size", DP_SIZE, false);
    option("Opacity", DP_OPACITY, false);
    option("Flow", DP_FLOW, false);
    if (smudge) {   // Krita Color Smudge: размазывание (smearing) — палец, размывание (dulling) — смешивание с краской кисти
        int mode = (int)xmlNum(xmlParam(xml, "SmudgeRateMode"), 0);
        bool colorOn = xmlTrue(xmlParam(xml, "PressureColorRate"));
        float cr = colorOn ? std::clamp(xmlNum(xmlParam(xml, "ColorRateValue"), 1), 0.f, 1.f) : 0.f;
        b.pigment = false;   // смешивание Krita — по цвету, без модели красок
        if (mode == 0) {
            b.kind = K_SMUDGE; b.mix = 1; b.persist = 0;   // каждый отпечаток тянет краску с места предыдущего
            if (cr > 0) unsup("Color Smudge: подмешивание цвета кисти при размазывании");
        } else {
            b.kind = K_MIX; b.mix = cr; b.persist = 0;     // размывание: средний цвет под кистью + доля цвета кисти
            unsup("Color Smudge: радиус пробы цвета (в Molbert — по размеру кисти)");
        }
        if (xmlTrue(xmlParam(xml, "PressureSmudgeRate"))) {   // сила размазывания → плотность отпечатка, с теми же датчиками
            if (b.dyn.any(DP_FLOW)) unsup("Color Smudge: сила размазывания и поток вместе (взят поток)");
            else option("SmudgeRate", DP_FLOW, false);
        }
        if (colorOn && xmlParam(xml, "ColorRateUseCurve") == "true" && !xmlParam(xml, "ColorRateSensor").empty())
            unsup("Color Smudge: доля цвета кисти по датчикам (взято постоянное значение)");
        if (xmlTrue(xmlParam(xml, "PressurePaintThickness")) || xmlTrue(xmlParam(xml, "PressureOverlay")))
            unsup("Color Smudge: толщина краски / режим наложения поверх");
        if (xmlTrue(xmlParam(xml, "PressureGradient"))) unsup("Color Smudge: цвет из градиента");
        if (xmlTrue(xmlParam(xml, "PressureSmudgeRadius")) && mode == 0) unsup("Color Smudge: радиус размазывания");
    }
    option("Rotation", DP_ANGLE, true);
    option("Ratio", DP_RATIO, false);
    if (xmlTrue(xmlParam(xml, "PressureScatter"))) {
        b.scatter = std::clamp(xmlNum(xmlParam(xml, "ScatterValue"), 1), 0.f, 10.f);
        unsup("разброс: в Krita — по осям X/Y, в Molbert — по кругу");
        option("Scatter", DP_SCATTER, false);
    }
    if (xmlTrue(xmlParam(xml, "PressureSpacing"))) option("Spacing", DP_SPACING, false);
    for (const char* o : {"Mirror", "Sharpness", "Softness", "h", "s", "v", "Darken", "Mix", "Rate"})
        if (xmlTrue(xmlParam(xml, std::string("Pressure") + o))) {
            std::string n = o;
            unsup(n == "Mirror" ? "случайное отражение" : n == "Texture/Strength/" ? "текстура" : n == "h" || n == "s" || n == "v" ? "оттенок/насыщенность/яркость (HSV)" : n == "Darken" ? "затемнение" : n == "Rate" ? "скорость аэрографа" : n == "Mix" ? "смешивание цвета" : "резкость/мягкость");
        }
    if (xmlTrue(xmlParam(xml, "Texture/Pattern/Enabled"))) {   // текстура: узор из patterns/ набора
        std::string pf = xmlParam(xml, "Texture/Pattern/PatternFileName");
        if (pf.empty()) pf = xmlParam(xml, "Texture/Pattern/Name");
        const std::vector<uint8_t>* pd = nullptr;
        if (pats) { auto it = pats->find(lower(pf)); if (it != pats->end()) pd = &it->second; }
        if (!pd) unsup("текстура (узора «" + pf + "» нет в наборе)");
        else {
            std::string dir = app.brushDir + "Patterns/";
            SDL_CreateDirectory(dir.c_str());
            SDL_PathInfo pi;
            if (!SDL_GetPathInfo((dir + pf).c_str(), &pi)) SDL_SaveFile((dir + pf).c_str(), pd->data(), pd->size());
            b.tex = pf;
            b.texScale = std::clamp(xmlNum(xmlParam(xml, "Texture/Pattern/Scale"), 1), .05f, 20.f);
            b.texBright = std::clamp(xmlNum(xmlParam(xml, "Texture/Pattern/Brightness"), 0), -1.f, 1.f);
            b.texContrast = std::clamp(xmlNum(xmlParam(xml, "Texture/Pattern/Contrast"), 1), 0.f, 10.f);
            b.texInvert = xmlTrue(xmlParam(xml, "Texture/Pattern/Invert"));
            int mode = (int)xmlNum(xmlParam(xml, "Texture/Pattern/TexturingMode"), 0);
            // Krita: 0 умножение, 1 вычитание, 2 карта яркости, 3 карта градиента, 4 затемнение, 5 перекрытие, 6 осветление основы,
            // 7 затемнение основы, 8 линейный осветлитель, 9 линейный затемнитель, 10 жёсткое смешение, 11+ мягкое смешение и «высота»
            static const int km[] = {0, 1, -1, -1, 3, 4, 5, 2, -1, 6, 7};
            int em = mode >= 0 && mode < 11 ? km[mode] : -1;
            if (em < 0) { unsup("режим текстуры Krita №" + std::to_string(mode) + " (взято умножение)"); em = 0; }
            b.texMode = em;
            b.texDepth = 1;
            if (xmlTrue(xmlParam(xml, "PressureTexture/Strength/"))) {
                b.texDepth = std::clamp(xmlNum(xmlParam(xml, "Texture/Strength/Value"), 1), 0.f, 1.f);
                bool same = xmlParam(xml, "Texture/Strength/UseSameCurve") != "false";
                std::string common = xmlParam(xml, "Texture/Strength/commonCurve");
                for (auto& s : kSensors(xmlParam(xml, "Texture/Strength/Sensor"))) {
                    int src = s.id == "pressure" ? DS_PRESSURE : s.id == "fuzzy" ? DS_RANDOM : s.id == "speed" ? DS_SPEED : -1;
                    if (src < 0) { unsup("сила текстуры: датчик «" + s.id + "»"); continue; }
                    DynLink L; L.on = true; L.lo = 0; L.hi = 1;
                    kCurve(same ? common : s.curve, L);
                    b.dyn.l[DP_TEXTURE][src] = L;
                }
            }
            if (xmlTrue(xmlParam(xml, "Texture/Pattern/isRandomOffsetX")) || xmlTrue(xmlParam(xml, "Texture/Pattern/isRandomOffsetY"))) unsup("случайный сдвиг текстуры");
            if (xmlNum(xmlParam(xml, "Texture/Pattern/CutoffPolicy"), 0) != 0) unsup("отсечка текстуры");
        }
    }
    if (xmlTrue(xmlParam(xml, "MaskingBrush/Enabled"))) {   // маскирующая кисть Krita → двойная кисть: отпечаток маски на каждый отпечаток кисти
        std::string mbd = xmlParam(xml, "MaskingBrush/Preset/brush_definition");
        std::string mtype = xmlAttr(mbd, "type");
        std::string mop = xmlParam(xml, "MaskingBrush/MaskingCompositeOp");
        int mode = mop == "multiply" ? 0 : mop == "subtract" ? 1 : mop == "burn" ? 2 : mop == "darken" ? 3 : mop == "overlay" ? 4 :
                   mop == "dodge" ? 5 : mop == "linear_burn" ? 6 : (mop == "hard mix" || mop == "hard_mix_photoshop") ? 7 : -1;
        if (mode < 0) { unsup("маскирующая кисть: режим «" + mop + "» (взято умножение)"); mode = 0; }
        float coeff = 1;
        if (xmlParam(xml, "MaskingBrush/UseMasterSize") != "false") coeff = xmlNum(xmlParam(xml, "MaskingBrush/MasterSizeCoeff"), 1);
        else unsup("маскирующая кисть: свой размер (взят размер основной)");
        Tip mimg; std::string mwhy;
        bool shapeOk = true;
        if (mtype == "png_brush" || mtype == "gbr_brush") {
            shapeOk = kppShape(mbd, files, mimg, mwhy, unsup) && !mimg.a.empty();
            if (shapeOk) {
                int N = std::max(mimg.w, mimg.h);
                std::vector<uint8_t> img(size_t(N) * N * 4, 255);
                for (size_t k = 3; k < img.size(); k += 4) img[k] = 0;
                int ox = (N - mimg.w) / 2, oy = (N - mimg.h) / 2;
                for (int y = 0; y < mimg.h; ++y) for (int x = 0; x < mimg.w; ++x) img[(size_t(y + oy) * N + x + ox) * 4 + 3] = mimg.a[size_t(y) * mimg.w + x];
                uint32_t hh = 2166136261u;
                for (char c : xmlAttr(mbd, "filename")) hh = (hh ^ (uint8_t)c) * 16777619u;
                char fn[64]; std::snprintf(fn, sizeof fn, "kpp_mask_%08x.png", hh);
                shapeOk = stbi_write_png((app.shapeDir + fn).c_str(), N, N, 4, img.data(), N * 4) != 0;
                if (shapeOk) b.dualTip = fn;
            }
        } else if (mtype == "auto_brush") {
            size_t mg = mbd.find("<MaskGenerator");
            if (xmlAttr(mbd, "type", mg) == "rect") unsup("маскирующая кисть: прямоугольная форма");
        } else shapeOk = false;
        if (!shapeOk) unsup("маскирующая (двойная) кисть: форма «" + (mwhy.empty() ? mtype : mwhy) + "»");
        else {
            b.dual = true; b.dualMode = mode; b.dualCount = 1;
            b.dualSize = std::clamp(coeff, .02f, 5.f);
            b.dualSp = std::clamp(b.sp / b.dualSize, .01f, 10.f);   // в Krita маска ставится на каждый отпечаток кисти
            b.dualScatter = 0;
            if (xmlTrue(xmlParam(xml, "MaskingBrush/Preset/PressureScatter")))
                b.dualScatter = std::clamp(xmlNum(xmlParam(xml, "MaskingBrush/Preset/ScatterValue"), 1), 0.f, 10.f);
            for (const char* o : {"Size", "Opacity", "Flow", "Rotation", "Ratio", "Mirror"})
                if (xmlTrue(xmlParam(xml, std::string("MaskingBrush/Preset/Pressure") + o)) && xmlNum(xmlParam(xml, std::string("MaskingBrush/Preset/") + o + "Value"), 1) != 0)
                    unsup(std::string("маскирующая кисть: динамика «") + o + "»");
        }
    }
    if (xmlTrue(xmlParam(xml, "PaintOpSettings/isAirbrushing"))) unsup("аэрограф (накопление при удержании)");
    std::string comp = xmlParam(xml, "CompositeOp");
    if (comp == "erase" || xmlTrue(xmlParam(xml, "EraserMode"))) b.erase = true;
    else if (!comp.empty() && comp != "normal") unsup("режим наложения «" + comp + "»");
    std::string cs = xmlParam(xml, "ColorSource/Type");
    if (!cs.empty() && cs != "plain") unsup("источник цвета «" + cs + "»");
    b.ps = b.dyn.l[DP_SIZE][DS_PRESSURE].on;
    b.po = b.dyn.l[DP_OPACITY][DS_PRESSURE].on || b.dyn.l[DP_FLOW][DS_PRESSURE].on;
    for (auto& u : uns) b.unsupported += (b.unsupported.empty() ? "" : "; ") + u;
    t.hasBrush = true;
    return true;
}

// ---------------------------------------------------------------- ZIP (Krita .bundle, Procreate .brushset)
struct ZipEntry { std::string name; uint32_t off = 0, csize = 0, usize = 0; uint16_t method = 0; };
bool zipList(const std::vector<uint8_t>& z, std::vector<ZipEntry>& out) {
    if (z.size() < 22) return false;
    size_t e = std::string::npos;
    size_t lowest = z.size() > 22 + 65535 ? z.size() - 22 - 65535 : 0;   // конец архива с комментарием до 64 КБ
    for (size_t i = z.size() - 22;; --i) {
        if (le32(&z[i]) == 0x06054b50) { e = i; break; }
        if (i == lowest) break;
    }
    if (e == std::string::npos) return false;
    uint16_t count = le16(&z[e + 10]);
    uint32_t cd = le32(&z[e + 16]);
    size_t p = cd;
    for (int i = 0; i < count; ++i) {
        if (p + 46 > z.size() || le32(&z[p]) != 0x02014b50) return false;
        ZipEntry ze;
        ze.method = le16(&z[p + 10]);
        ze.csize = le32(&z[p + 20]); ze.usize = le32(&z[p + 24]);
        uint16_t nl = le16(&z[p + 28]), xl = le16(&z[p + 30]), cl = le16(&z[p + 32]);
        ze.off = le32(&z[p + 42]);
        if (p + 46 + nl > z.size()) return false;
        ze.name.assign((const char*)&z[p + 46], nl);
        out.push_back(ze);
        p += 46 + nl + xl + cl;
    }
    return true;
}
bool zipRead(const std::vector<uint8_t>& z, const ZipEntry& ze, std::vector<uint8_t>& out) {
    size_t p = ze.off;
    if (p + 30 > z.size() || le32(&z[p]) != 0x04034b50) return false;
    size_t data = p + 30 + le16(&z[p + 26]) + le16(&z[p + 28]);
    if (data + ze.csize > z.size() || ze.usize > (64u << 20)) return false;
    if (ze.method == 0) { out.assign(z.begin() + data, z.begin() + data + ze.csize); return true; }
    if (ze.method != 8) return false;
    int len = 0;
    char* u = stbi_zlib_decode_noheader_malloc((const char*)&z[data], (int)ze.csize, &len);
    if (!u) return false;
    out.assign((uint8_t*)u, (uint8_t*)u + len);
    free(u);
    return true;
}

// Найденные формы → кисти нового набора (формы — в Brushes/Shapes).
}  // namespace
std::string niceSetName(std::string s) {
    for (char& c : s) if (c == '_' || c == '-' || c == '.') c = ' ';
    std::string o;
    for (char c : s) if (!(c == ' ' && (o.empty() || o.back() == ' '))) o += c;
    while (!o.empty() && o.back() == ' ') o.pop_back();
    if (o.empty()) o = "Импорт";
    // не длиннее 40 знаков (UTF-8: режем по границе символа), с многоточием
    size_t chars = 0, cut = std::string::npos;
    for (size_t i = 0; i < o.size(); ++i) if (((unsigned char)o[i] & 0xC0) != 0x80) { if (chars == 39) cut = i; ++chars; }
    if (chars > 40 && cut != std::string::npos) { o.resize(cut); while (!o.empty() && o.back() == ' ') o.pop_back(); o += "…"; }
    return o;
}
namespace {

int addTips(std::vector<Tip>& tips, const std::string& setBase0) {
    if (tips.empty()) return 0;
    const std::string setBase = niceSetName(setBase0);
    std::string setName = setBase;
    auto setExists = [&](const std::string& n) { return std::any_of(app.brushes.begin(), app.brushes.end(), [&](const Brush& b) { return b.set == n; }); };
    for (int k = 2; setExists(setName); ++k) setName = setBase + " " + std::to_string(k);
    uint32_t hh = 2166136261u;
    for (char c : setName) hh = (hh ^ (uint8_t)c) * 16777619u;
    int first = (int)app.brushes.size();
    for (size_t i = 0; i < tips.size() && i < 200; ++i) {
        Tip& t = tips[i];
        int W = t.w, H = t.h;
        if (t.hasBrush && (W <= 0 || H <= 0)) {   // круглая кисть из пресета — без картинки
            Brush b = t.brush;
            b.name = t.name.empty() ? setName + " " + std::to_string(i + 1) : t.name;
            b.set = setName; b.tip.clear();
            app.brushes.push_back(b);
            continue;
        }
        float sc = std::min(1.f, 4096.f / std::max(W, H));   // форма — в исходном разрешении
        int w2 = std::max(1, (int)std::lround(W * sc)), h2 = std::max(1, (int)std::lround(H * sc)), N = std::max(w2, h2);
        std::vector<uint8_t> img(size_t(N) * N * 4, 0);
        int ox = (N - w2) / 2, oy = (N - h2) / 2;
        for (int y = 0; y < h2; ++y) for (int x = 0; x < w2; ++x) {   // квадрат, форма по центру; уменьшение усреднением
            int x0 = x * W / w2, x1 = std::max(x0 + 1, (x + 1) * W / w2), y0 = y * H / h2, y1 = std::max(y0 + 1, (y + 1) * H / h2);
            uint32_t acc = 0, cnt = 0, cr = 0, cg = 0, cb = 0;
            for (int yy = y0; yy < y1; ++yy) for (int xx = x0; xx < x1; ++xx) {
                size_t k = size_t(yy) * W + xx;
                acc += t.a[k]; ++cnt;
                if (t.color) { cr += t.rgba[k * 4]; cg += t.rgba[k * 4 + 1]; cb += t.rgba[k * 4 + 2]; }
            }
            uint8_t* o = &img[(size_t(y + oy) * N + x + ox) * 4];
            o[0] = t.color ? uint8_t(cr / cnt) : 255; o[1] = t.color ? uint8_t(cg / cnt) : 255; o[2] = t.color ? uint8_t(cb / cnt) : 255;
            o[3] = uint8_t(acc / std::max(1u, cnt));
        }
        char fn[96];
        std::snprintf(fn, sizeof fn, "imp_%08x_%zu.png", hh, i);
        if (!stbi_write_png((app.shapeDir + fn).c_str(), N, N, 4, img.data(), N * 4)) continue;
        if (t.hasBrush) {   // пресет: настройки — ровно из файла
            Brush b = t.brush;
            b.name = t.name.empty() ? setName + " " + std::to_string(i + 1) : t.name;
            b.set = setName; b.tip = fn;
            app.brushes.push_back(b);
            continue;
        }
        Brush b;
        b.name = t.name.empty() ? setName + " " + std::to_string(i + 1) : t.name;
        b.set = setName; b.tip = fn;
        b.size = std::clamp((float)std::max(W, H), 8.f, 120.f);   // начальный размер удобный, а не во весь отпечаток
        b.sp = t.spacing > 0 ? std::clamp(t.spacing, .02f, 3.f) : .2f;
        b.hard = 1; b.flow = 1; b.op = 1; b.stab = 0;
        b.keep = t.color;   // цветная форма — штамп в своих цветах
        if (!b.keep) importedBrushFeel(b);   // одноцветная форма — кисть: нажим, поворот по штриху, сплошной мазок
        app.brushes.push_back(b);
    }
    int added = (int)app.brushes.size() - first;
    if (added) { app.brushSet = setName; selectBrush(first); saveSettings(); }
    return added;
}

// Что из файла не перенесено: «что — у скольких кистей», и пресеты, которые пропущены целиком.
std::string unsupportedReport(int first, const std::map<std::string, int>& skipped) {
    std::map<std::string, int> cnt;
    for (int i = first; i < (int)app.brushes.size(); ++i) {
        const std::string& u = app.brushes[i].unsupported;
        for (size_t a = 0; a < u.size();) {
            size_t e = u.find("; ", a);
            std::string item = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
            if (!item.empty()) ++cnt[item];
            if (e == std::string::npos) break;
            a = e + 2;
        }
    }
    std::string o;
    int k = 0;
    for (auto& c : cnt) { if (k++ == 5) { o += "…"; break; } o += (o.empty() ? "" : "; ") + c.first + " (" + std::to_string(c.second) + ")"; }
    std::string sk;
    for (auto& s : skipped) sk += (sk.empty() ? "" : "; ") + s.first + " (" + std::to_string(s.second) + ")";
    std::string r;
    if (!o.empty()) r += "Не перенесено (движок пока не умеет): " + o + ".";
    if (!sk.empty()) r += (r.empty() ? "" : "\n") + std::string("Пропущены пресеты других движков: ") + sk + ".";
    return r;
}

bool isImage(const std::string& f) {
    for (const char* e : {".png", ".bmp", ".jpg", ".jpeg", ".tga", ".gif", ".psd"}) if (ends(f, e)) return true;
    return false;
}
}   // namespace

bool isBrushFile(const std::string& p) {
    for (const char* e : {".gbr", ".gih", ".bundle", ".brushset", ".brush", ".kpp"}) if (ends(p, e)) return true;
    return false;
}

// Файл кистей (не .abr и не .molbrush — те отдельно). Возвращает число добавленных кистей; err — понятная причина.
int importBrushFile(const std::string& path, std::string& err) {
    g_importNote.clear();
    size_t n = 0;
    void* raw = SDL_LoadFile(path.c_str(), &n);
    if (!raw) { err = "Не удалось открыть файл"; return 0; }
    std::vector<uint8_t> d((uint8_t*)raw, (uint8_t*)raw + n);
    SDL_free(raw);
    std::vector<Tip> tips;
    std::string set = stemOf(path);
    if (ends(path, ".gbr")) {
        Tip t;
        if (!parseGbr(d.data(), d.size(), t)) { err = "Это не кисть GIMP (.gbr)"; return 0; }
        if (t.name.empty()) t.name = set;
        tips.push_back(std::move(t));
        set = "GIMP";
    } else if (ends(path, ".gih")) {
        if (!parseGih(d.data(), d.size(), tips, set)) { err = "Это не кисть GIMP (.gih)"; return 0; }
    } else if (ends(path, ".bundle") || ends(path, ".brushset") || ends(path, ".brush")) {
        std::vector<ZipEntry> es;
        if (!zipList(d, es)) { err = "Файл повреждён или это не архив кистей"; return 0; }
        bool procreate = !ends(path, ".bundle");
        if (!procreate) {   // Krita: сначала пресеты (настройки + форма), формы без пресетов — только если пресетов нет
            std::map<std::string, std::vector<uint8_t>> files, pats;
            for (auto& e : es) {
                std::string ln = lower(e.name);
                bool br = ln.rfind("brushes/", 0) == 0, pt = ln.rfind("patterns/", 0) == 0;
                if (!br && !pt) continue;
                std::vector<uint8_t> f;
                if (!zipRead(d, e, f)) continue;
                if (br) files[lower(e.name.substr(8))] = std::move(f);
                else pats[lower(e.name.substr(9))] = std::move(f);
            }
            std::map<std::string, int> skipped;
            for (auto& e : es) {
                std::string ln = lower(e.name);
                if (ln.rfind("paintoppresets/", 0) != 0 || !ends(ln, ".kpp")) continue;
                std::vector<uint8_t> f;
                if (!zipRead(d, e, f)) continue;
                std::string xml = pngText(f, "preset");
                if (xml.empty()) { ++skipped["пресет не читается"]; continue; }
                Tip t; std::string why;
                if (kppToTip(xml, files, t, why, &pats)) tips.push_back(std::move(t));
                else ++skipped[why];
            }
            if (!tips.empty()) {
                int first = (int)app.brushes.size();
                int added = addTips(tips, set);
                if (!added) err = "Не удалось добавить кисти";
                g_importNote = unsupportedReport(first, skipped);
                return added;
            }
        }
        for (auto& e : es) {
            std::string ln = lower(e.name);
            std::vector<uint8_t> f;
            if (procreate) {   // папка_кисти/Shape.png — форма, белое = краска
                if (!ends(ln, "shape.png")) continue;
                Tip t;
                if (!zipRead(d, e, f) || !fromImage(f.data(), f.size(), t, true)) continue;
                t.spacing = .1f;
                tips.push_back(std::move(t));
            } else {   // Krita: brushes/*.gbr|*.gih|*.png
                if (ln.rfind("brushes/", 0) != 0) continue;
                if (!zipRead(d, e, f)) continue;
                std::string nm = stemOf(e.name);
                if (ends(ln, ".gbr")) { Tip t; if (parseGbr(f.data(), f.size(), t)) { if (t.name.empty()) t.name = nm; tips.push_back(std::move(t)); } }
                else if (ends(ln, ".gih")) parseGih(f.data(), f.size(), tips, nm);
                else if (ends(ln, ".png")) { Tip t; if (fromImage(f.data(), f.size(), t, false)) { t.name = nm; tips.push_back(std::move(t)); } }
            }
        }
        if (tips.empty()) { err = procreate ? "В архиве Procreate не нашлось форм кистей" : "В наборе Krita нет форм кистей (кисти-формулы не переносятся)"; return 0; }
    } else if (ends(path, ".kpp")) {   // один пресет Krita: форма-картинка в нём не хранится — подходит круглая кисть
        std::string xml = pngText(d, "preset");
        if (xml.empty()) { err = "Это не пресет Krita (.kpp)"; return 0; }
        Tip t; std::string why;
        std::map<std::string, std::vector<uint8_t>> none;
        if (!kppToTip(xml, none, t, why)) { err = "Пресет Krita не перенесён: " + why + ". Перетащите весь набор .bundle"; return 0; }
        int first = (int)app.brushes.size();
        tips.push_back(std::move(t));
        int added = addTips(tips, "Krita");
        g_importNote = unsupportedReport(first, {});
        return added;
    } else { err = "Этот формат кистей не поддерживается"; return 0; }
    int added = addTips(tips, set);
    if (!added) err = "Не удалось добавить кисти";
    return added;
}

// Папка с картинками (например, brushtex или elemap из SAI) — каждая картинка становится кистью одного набора.
int importBrushFolder(const std::string& dir, std::string& err) {
    std::vector<Tip> tips;
    int n = 0;
    char** g = SDL_GlobDirectory(dir.c_str(), nullptr, 0, &n);
    std::vector<std::string> files;
    for (int i = 0; g && i < n; ++i) if (isImage(g[i])) files.push_back(g[i]);
    SDL_free(g);
    std::sort(files.begin(), files.end());
    if (files.size() > 200) { err = "В папке слишком много картинок для набора кистей"; return 0; }
    for (auto& f : files) {
        size_t sz = 0;
        void* d = SDL_LoadFile((dir + "/" + f).c_str(), &sz);
        if (!d) continue;
        int iw = 0, ih = 0, ic = 0;
        if (stbi_info_from_memory((uint8_t*)d, (int)sz, &iw, &ih, &ic) && std::max(iw, ih) > 2048) {   // фотографии, а не формы кистей
            SDL_free(d);
            err = "Похоже, это папка с картинками, а не с кистями";
            return 0;
        }
        Tip t;
        if (fromImage((uint8_t*)d, sz, t, false)) { t.name = stemOf(f); tips.push_back(std::move(t)); }
        SDL_free(d);
    }
    if (tips.empty()) { err = "В папке нет картинок для кистей"; return 0; }
    return addTips(tips, stemOf(dir));
}
