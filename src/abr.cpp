// Чтение наборов кистей Photoshop (.abr). Формат описан по исходникам GIMP и Krita:
//  v1/v2 — список кистей подряд; v6+ — секции 8BIM: 'samp' (картинки отпечатков) и 'desc' (дерево дескрипторов пресетов).
#include "abr.h"

#include <algorithm>
#include <cstring>
#include <SDL3/SDL.h>
#include <iterator>
#include <map>

namespace {

struct Rd {
    const uint8_t* d; size_t n, p = 0;
    bool ok = true;
    bool need(size_t k) { if (p + k > n) { ok = false; return false; } return true; }
    uint8_t u8() { if (!need(1)) return 0; return d[p++]; }
    uint16_t u16() { if (!need(2)) return 0; uint16_t v = uint16_t(d[p] << 8 | d[p + 1]); p += 2; return v; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t v = uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3]; p += 4; return v; }
    int32_t i32() { return (int32_t)u32(); }
    double f64() {
        if (!need(8)) return 0;
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v = v << 8 | d[p + i];
        p += 8;
        double r; std::memcpy(&r, &v, 8); return r;
    }
    void skip(size_t k) { if (need(k)) p += k; }
};

std::string utf16be(Rd& r, uint32_t len) {   // строка UCS-2 → UTF-8
    std::string s;
    if (len > 4096 || !r.need(size_t(len) * 2)) { r.ok = false; return s; }
    for (uint32_t i = 0; i < len; ++i) {
        uint32_t c = r.u16();
        if (c == 0) continue;
        if (c < 0x80) s += char(c);
        else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
        else { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
    }
    return s;
}

// Картинка отпечатка: границы, глубина, сжатие (0 — как есть, 1 — PackBits по строкам).
bool readSample(Rd& r, AbrBrush& b, bool longBounds) {
    int top, left, bottom, right;
    if (longBounds) { top = r.i32(); left = r.i32(); bottom = r.i32(); right = r.i32(); }
    else { top = (int16_t)r.u16(); left = (int16_t)r.u16(); bottom = (int16_t)r.u16(); right = (int16_t)r.u16(); }
    int depth = r.u16(), comp = r.u8();
    int w = right - left, h = bottom - top;
    if (!r.ok || w <= 0 || h <= 0 || w > 8192 || h > 8192 || (depth != 8 && depth != 16)) return false;
    int bpp = depth / 8;
    size_t rowB = size_t(w) * bpp;
    std::vector<uint8_t> raw(rowB * h);
    if (comp == 0) {
        if (!r.need(raw.size())) return false;
        std::memcpy(raw.data(), r.d + r.p, raw.size());
        r.p += raw.size();
    } else {
        std::vector<uint16_t> lens(h);   // длины сжатых строк
        for (auto& l : lens) l = r.u16();
        size_t o = 0;
        for (size_t row = 0; row < lens.size() && r.ok; ++row) {
            size_t end = r.p + lens[row], rowEnd = (row + 1) * rowB;
            while (r.p < end && r.ok && o < rowEnd) {
                int8_t c = (int8_t)r.u8();
                if (c >= 0) { int k = c + 1; while (k-- && r.p < end && o < rowEnd) raw[o++] = r.u8(); }
                else if (c != -128) { int k = 1 - c; uint8_t v = r.u8(); while (k-- && o < rowEnd) raw[o++] = v; }
            }
            r.p = end;
            o = rowEnd;
        }
        if (!r.ok) return false;
    }
    b.w = w; b.h = h;
    b.gray.resize(size_t(w) * h);
    for (size_t i = 0; i < b.gray.size(); ++i) b.gray[i] = raw[i * bpp];   // у 16 бит — старший байт
    return true;
}

bool loadV12(Rd& r, int ver, std::vector<AbrBrush>& out) {
    int count = r.u16();
    for (int i = 0; i < count && r.ok; ++i) {
        int type = r.u16();
        uint32_t size = r.u32();
        size_t next = r.p + size;
        if (type == 1) {   // вычисляемая круглая кисть: интервал, диаметр, сплющенность, угол, жёсткость
            AbrBrush b;
            r.u32();
            b.computed = true;
            b.spacing = r.u16() / 100.f;
            b.diameter = r.u16();
            b.roundness = std::clamp(r.u16() / 100.f, .01f, 1.f);
            b.angle = (float)(int16_t)r.u16();
            b.hardness = std::clamp(r.u16() / 100.f, 0.f, 1.f);
            b.name = "Круглая " + std::to_string((int)b.diameter);
            if (r.ok) out.push_back(std::move(b));
        }
        if (type == 2) {
            AbrBrush b;
            r.u32();                      // прочее
            int sp = r.u16();
            if (ver == 2) b.name = utf16be(r, r.u32());
            r.u8();                       // сглаживание
            r.skip(8);                    // короткие границы
            if (readSample(r, b, true)) { b.spacing = sp / 100.f; out.push_back(std::move(b)); }
        }
        r.p = next;
        if (r.p > r.n) break;
    }
    return !out.empty();
}

// ---------------------------------------------------------------- дескрипторы Photoshop (раздел desc)
// Дерево: объект = имя класса (строка UTF-16) + ID класса (ключ) + N пар «ключ → значение».
// Ключ: длина (u32) и байты; длина 0 — ровно 4 байта. Типы значений: Objc/GlbO — объект, VlLs — список,
// doub, UntF (единица + double), long, comp, bool, TEXT (UTF-16), enum (тип + значение), type/GlbC (класс), tdta/alis — данные.
struct DVal {
    std::string type, unit, text, cls, enumType, enumVal;
    double num = 0;
    int64_t l = 0;
    bool b = false;
    std::vector<std::pair<std::string, DVal>> items;   // объект
    std::vector<DVal> list;                             // список
    const DVal* get(const char* k) const { for (auto& it : items) if (it.first == k) return &it.second; return nullptr; }
    double numOr(const char* k, double d) const {
        const DVal* v = get(k);
        if (!v) return d;
        if (v->type == "doub" || v->type == "UntF") return v->num;
        if (v->type == "long" || v->type == "comp") return (double)v->l;
        return d;
    }
    bool has(const char* k) const { return get(k) != nullptr; }
    bool flag(const char* k) const { const DVal* v = get(k); return v && v->type == "bool" && v->b; }
};

std::string dKey(Rd& r) {
    uint32_t n = r.u32();
    if (n == 0) n = 4;
    if (n > 256 || !r.need(n)) { r.ok = false; return {}; }
    std::string k((const char*)r.d + r.p, n);
    r.p += n;
    return k;
}
std::string dStr(Rd& r) { return utf16be(r, r.u32()); }
bool dValue(Rd& r, const std::string& type, DVal& v, int depth);
bool dObject(Rd& r, DVal& o, int depth) {
    if (depth > 24) return false;
    o.type = "Objc";
    dStr(r);                 // имя класса для людей
    o.cls = dKey(r);
    uint32_t n = r.u32();
    if (!r.ok || n > 100000) return false;
    for (uint32_t i = 0; i < n && r.ok; ++i) {
        std::string k = dKey(r);
        if (!r.need(4)) return false;
        std::string t((const char*)r.d + r.p, 4);
        r.p += 4;
        DVal v;
        if (!dValue(r, t, v, depth + 1)) return false;
        o.items.emplace_back(k, std::move(v));
    }
    return r.ok;
}
bool dValue(Rd& r, const std::string& t, DVal& v, int depth) {
    v.type = t;
    if (t == "Objc" || t == "GlbO") return dObject(r, v, depth);
    if (t == "VlLs") {
        uint32_t n = r.u32();
        if (n > 100000) return false;
        for (uint32_t i = 0; i < n && r.ok; ++i) {
            if (!r.need(4)) return false;
            std::string et((const char*)r.d + r.p, 4);
            r.p += 4;
            DVal e;
            if (!dValue(r, et, e, depth + 1)) return false;
            v.list.push_back(std::move(e));
        }
        return r.ok;
    }
    if (t == "doub") { v.num = r.f64(); return r.ok; }
    if (t == "UntF") { if (!r.need(4)) return false; v.unit.assign((const char*)r.d + r.p, 4); r.p += 4; v.num = r.f64(); return r.ok; }
    if (t == "UnFl") { if (!r.need(4)) return false; v.unit.assign((const char*)r.d + r.p, 4); r.p += 4; uint32_t n = r.u32(); for (uint32_t i = 0; i < n && r.ok; ++i) v.num = r.f64(); return r.ok; }
    if (t == "long") { v.l = r.i32(); return r.ok; }
    if (t == "comp") { int64_t hi = r.i32(); uint32_t lo = r.u32(); v.l = hi << 32 | lo; return r.ok; }
    if (t == "bool") { v.b = r.u8() != 0; return r.ok; }
    if (t == "TEXT") { v.text = dStr(r); return r.ok; }
    if (t == "enum") { v.enumType = dKey(r); v.enumVal = dKey(r); return r.ok; }
    if (t == "type" || t == "GlbC") { dStr(r); v.cls = dKey(r); return r.ok; }
    if (t == "tdta" || t == "alis" || t == "Pth ") { uint32_t n = r.u32(); r.skip(n); return r.ok; }
    return false;   // ссылки (obj ) и прочее в пресетах кистей не встречаются — дальше разбирать нельзя
}

// Связь динамики Photoshop (объект brVr): bVTy — источник, fStp — шаги затухания, jitter — случайная доля, %.
struct PsCtl { int ctl = 0; int steps = 25; float jitter = 0; bool present = false; };
PsCtl psCtl(const DVal* o) {
    PsCtl c;
    if (!o || o->type != "Objc") return c;
    c.present = true;
    c.ctl = (int)o->numOr("bVTy", 0);
    c.steps = std::max(1, (int)o->numOr("fStp", 25));
    c.jitter = float(o->numOr("jitter", 0) / 100.0);
    return c;
}

// Пресет → кисть. Каждая группа Photoshop переводится, только если она включена в пресете (use…).
// Режимы наложения Photoshop (для двойной кисти и текстуры) → режимы маски движка (blendA в шейдерах).
int psBlend(const DVal* e, std::vector<std::string>* uns, const char* what) {
    if (!e) return 2;   // по умолчанию в Photoshop — «Затемнение основы»
    const std::string& v = e->enumVal;
    if (v == "Mltp") return 0; if (v == "Sbtr") return 1; if (v == "CBrn") return 2; if (v == "Drkn") return 3;
    if (v == "Ovrl") return 4; if (v == "CDdg") return 5; if (v == "LBrn") return 6; if (v == "HrdM") return 7;
    if (uns) uns->push_back(std::string(what) + ": режим «" + v + "» (взято умножение)");
    return 0;
}

void presetToBrush(const DVal& pr, AbrBrush& b) {
    b.hasPreset = true;
    auto unsup = [&](const std::string& s) { if (std::find(b.unsupported.begin(), b.unsupported.end(), s) == b.unsupported.end()) b.unsupported.push_back(s); };
    if (const DVal* nm = pr.get("Nm  ")) b.name = nm->text;
    if (const DVal* br = pr.get("Brsh")) {
        b.computed = br->cls == "computedBrush";
        b.diameter = (float)br->numOr("Dmtr", 0);
        b.hardness = float(std::clamp(br->numOr("Hrdn", 100), 0.0, 100.0) / 100);
        b.angle = (float)br->numOr("Angl", 0);
        b.roundness = float(std::clamp(br->numOr("Rndn", 100), 1.0, 100.0) / 100);
        double sp = br->numOr("Spcn", -1);
        if (sp > 0) b.spacing = float(sp / 100);
        if (br->has("Intr") && !br->flag("Intr")) { b.spacingOff = true; unsup("интервал выключен (отпечатки по скорости)"); }
        b.flipX = br->flag("flipX"); b.flipY = br->flag("flipY");
    }
    Dynamics& d = b.dyn;
    d.custom = true;
    auto setL = [&](int p, int s, float lo, float hi, float range = 1) { d.l[p][s] = {true, lo, hi, 1, range}; };
    // Источник управления Photoshop → источник движка. 0 — выкл, 1 — затухание, 2 — нажим, 3 — наклон, 4 — колёсико пера,
    // 5 — начальное направление, 6 — направление, 7/8 — поворот пера.
    auto control = [&](int p, const PsCtl& c, float lo, float hi, const char* what) {
        switch (c.ctl) {
        case 0: break;
        case 1: setL(p, DS_DISTANCE, hi, lo, (float)c.steps); break;   // затухание: от полного значения к минимуму за N отпечатков
        case 2: setL(p, DS_PRESSURE, lo, hi); break;
        case 3: setL(p, DS_TILT, hi, lo); break;                       // наклон: прямо — полное значение, наклонено — минимум
        case 4: unsup(std::string(what) + ": колёсико пера"); break;
        default: unsup(std::string(what) + ": источник " + std::to_string(c.ctl)); break;
        }
    };
    if (pr.flag("useTipDynamics")) {   // Shape Dynamics
        PsCtl sz = psCtl(pr.get("szVr"));
        float mn = float(std::clamp(pr.numOr("minimumDiameter", 0), 0.0, 100.0) / 100);
        if (sz.jitter > 0) setL(DP_SIZE, DS_RANDOM, 1 - sz.jitter, 1);
        control(DP_SIZE, sz, mn, 1, "размер");
        if (sz.ctl == 3 && pr.has("tiltScale")) unsup("размер: масштаб наклона");
        PsCtl an = psCtl(pr.get("angleDynamics"));
        if (an.jitter > 0) setL(DP_ANGLE, DS_RANDOM, -an.jitter * 180, an.jitter * 180);
        switch (an.ctl) {
        case 0: break;
        case 1: setL(DP_ANGLE, DS_DISTANCE, 0, -360, (float)an.steps); break;   // угол в движке — по часовой, в Photoshop — против
        case 2: setL(DP_ANGLE, DS_PRESSURE, 0, -360); break;
        case 3: d.l[DP_ANGLE][DS_AZIMUTH].on = true; break;
        case 5: unsup("угол: начальное направление"); break;
        case 6: d.l[DP_ANGLE][DS_DIRECTION].on = true; break;
        case 7: case 8: d.l[DP_ANGLE][DS_ROTATION].on = true; break;
        default: unsup("угол: источник " + std::to_string(an.ctl)); break;
        }
        PsCtl rn = psCtl(pr.get("roundnessDynamics"));
        float mr = float(std::clamp(pr.numOr("minimumRoundness", 25), 1.0, 100.0) / 100);
        if (rn.jitter > 0) setL(DP_RATIO, DS_RANDOM, std::max(mr, 1 - rn.jitter), 1);
        control(DP_RATIO, rn, mr, 1, "сплющенность");
        if (pr.flag("flipX") || pr.flag("flipY")) unsup("случайное отражение отпечатка");
        if (pr.flag("brushProjection")) unsup("проекция кисти");
    }
    if (pr.flag("useScatter")) {
        PsCtl sc = psCtl(pr.get("scatterDynamics"));
        b.scatter = sc.jitter;   // разброс задан в процентах диаметра: 100% → на диаметр
        if (sc.ctl == 2) setL(DP_SCATTER, DS_PRESSURE, 0, 1); else control(DP_SCATTER, sc, 0, 1, "разброс");
        if (b.scatter > 0 && !pr.flag("bothAxes")) unsup("разброс только поперёк штриха (в движке — во все стороны)");
        double cnt = pr.numOr("Cnt ", 1);
        b.count = std::clamp((int)std::lround(cnt), 1, 16);
        if (cnt > 8) unsup("больше 8 отпечатков за шаг");
        PsCtl cn = psCtl(pr.get("countDynamics"));
        if (cn.jitter > 0 || cn.ctl) unsup("разброс количества отпечатков");
    }
    if (pr.flag("usePaintDynamics")) {   // Transfer
        PsCtl op = psCtl(pr.get("opVr")), fl = psCtl(pr.get("prVr"));
        if (op.jitter > 0) setL(DP_OPACITY, DS_RANDOM, 1 - op.jitter, 1);
        control(DP_OPACITY, op, 0, 1, "непрозрачность");
        if (fl.jitter > 0) setL(DP_FLOW, DS_RANDOM, 1 - fl.jitter, 1);
        control(DP_FLOW, fl, 0, 1, "поток");
        if (psCtl(pr.get("wtVr")).present || psCtl(pr.get("mxVr")).present) unsup("влажность и смешивание (Mixer Brush)");
    }
    if (pr.flag("useColorDynamics")) {
        PsCtl cv = psCtl(pr.get("clVr"));
        if (cv.jitter > 0) setL(DP_BG, DS_RANDOM, 0, cv.jitter);
        control(DP_BG, cv, 0, 1, "основной/фоновый цвет");
        float h = float(pr.numOr("H   ", 0) / 100), st = float(pr.numOr("Strt", 0) / 100), br2 = float(pr.numOr("Brgh", 0) / 100);
        if (h > 0) setL(DP_HUE, DS_RANDOM, -h / 2, h / 2);
        if (st > 0) setL(DP_SAT, DS_RANDOM, 1 - st, 1 + st);
        if (br2 > 0) setL(DP_VAL, DS_RANDOM, 1 - br2, 1 + br2);
        if (pr.numOr("purity", 0) != 0) unsup("чистота цвета");
        if (pr.has("colorDynamicsPerTip") && !pr.flag("colorDynamicsPerTip")) unsup("цвет один на весь мазок (не на каждый отпечаток)");
    }
    if (pr.flag("useTexture")) {
        const DVal* tx = pr.get("Txtr");
        if (tx) { if (const DVal* id = tx->get("Idnt")) b.texId = id->text; if (const DVal* nm = tx->get("Nm  ")) b.texName = nm->text; }
        b.texScale = float(std::clamp(pr.numOr("textureScale", 100), 1.0, 1000.0) / 100);
        b.texDepth = float(std::clamp(pr.numOr("textureDepth", 100), 0.0, 100.0) / 100);
        b.texInvert = pr.flag("InvT");
        b.texMode = psBlend(pr.get("textureBlendMode"), &b.unsupported, "текстура");
        if (pr.has("TxtC") && !pr.flag("TxtC")) unsup("текстура на весь мазок (в Molbert — на каждый отпечаток)");
        PsCtl td = psCtl(pr.get("textureDepthDynamics"));
        float mnd = float(std::clamp(pr.numOr("minimumDepth", 0), 0.0, 100.0) / 100);
        if (td.jitter > 0) setL(DP_TEXTURE, DS_RANDOM, 1 - td.jitter, 1);
        control(DP_TEXTURE, td, mnd, 1, "глубина текстуры");
        if (b.texId.empty()) unsup("текстура (узор не указан)");
    }
    if (pr.flag("useDualBrush")) {
        const DVal* du = pr.get("dualBrush");
        const DVal* br = du ? du->get("Brsh") : nullptr;
        if (!br) unsup("двойная кисть (настройки не прочитаны)");
        else {
            b.dual = true;
            if (const DVal* sd = br->get("sampledData")) b.dualUuid = sd->text;
            b.dualDiam = (float)br->numOr("Dmtr", 0);
            double sp = br->numOr("Spcn", 25);
            b.dualSp = float(std::max(1.0, sp) / 100);
            b.dualMode = psBlend(du->get("BlnM"), &b.unsupported, "двойная кисть");
            if (du->flag("useScatter")) b.dualScatter = psCtl(du->get("scatterDynamics")).jitter;
            b.dualCount = std::clamp((int)std::lround(du->numOr("Cnt ", 1)), 1, 16);
            if (br->cls == "computedBrush") b.dualUuid.clear();
            if (du->flag("Flip")) unsup("двойная кисть: случайное отражение");
        }
    }
    b.wet = pr.flag("Wtdg");
    if (pr.flag("Nose")) unsup("шум");
    if (pr.flag("Rpt ")) unsup("аэрограф (накопление при удержании)");
}

// Все пресеты раздела desc по порядку; uuid картинки — в sampledData.
struct Preset { AbrBrush meta; std::string uuid; };
bool readPresets(const uint8_t* d, size_t n, std::vector<Preset>& out) {
    Rd r{d, n};
    r.u32();   // версия дескриптора (16)
    DVal root;
    if (!dObject(r, root, 0)) return false;
    const DVal* list = root.get("Brsh");
    if (!list) return false;
    for (const DVal& pr : list->list) {
        if (pr.type != "Objc") continue;
        Preset p;
        presetToBrush(pr, p.meta);
        if (const DVal* br = pr.get("Brsh")) if (const DVal* sd = br->get("sampledData")) p.uuid = sd->text;
        out.push_back(std::move(p));
    }
    return true;
}

// ---------------------------------------------------------------- узоры (раздел patt): массив «виртуальной памяти» Photoshop
struct Pattern { std::string id, name; int w = 0, h = 0; std::vector<uint8_t> gray; };
bool readChannel(Rd& r, int w, int h, std::vector<uint8_t>& out) {   // один канал: глубина, сжатие, данные
    uint32_t written = r.u32();
    if (!written) return false;
    uint32_t len = r.u32();
    if (!len) return false;
    size_t end = r.p + len;
    r.u32();                                     // глубина в битах
    int t = r.i32(), l = r.i32(), b = r.i32(), rr = r.i32();
    int depth = r.u16(), comp = r.u8();
    int cw = rr - l, ch = b - t;
    if (!r.ok || cw != w || ch != h || (depth != 8 && depth != 16)) { r.p = std::min(end, r.n); return false; }
    int bpp = depth / 8;
    size_t rowB = size_t(w) * bpp;
    std::vector<uint8_t> raw(rowB * h);
    if (comp == 0) { if (!r.need(raw.size())) return false; std::memcpy(raw.data(), r.d + r.p, raw.size()); r.p += raw.size(); }
    else {
        std::vector<uint16_t> lens(h);
        for (auto& x : lens) x = r.u16();
        size_t o = 0;
        for (int row = 0; row < h && r.ok; ++row) {
            size_t re = r.p + lens[row], rowEnd = (row + 1) * rowB;
            while (r.p < re && r.ok && o < rowEnd) {
                int8_t c = (int8_t)r.u8();
                if (c >= 0) { int k = c + 1; while (k-- && r.p < re && o < rowEnd) raw[o++] = r.u8(); }
                else if (c != -128) { int k = 1 - c; uint8_t v = r.u8(); while (k-- && o < rowEnd) raw[o++] = v; }
            }
            r.p = re; o = rowEnd;
        }
    }
    r.p = std::min(end, r.n);
    out.resize(size_t(w) * h);
    for (size_t i = 0; i < out.size(); ++i) out[i] = raw[i * bpp];
    return r.ok;
}
void readPatterns(const uint8_t* d, size_t n, std::vector<Pattern>& out) {
    Rd r{d, n};
    while (r.p + 4 <= r.n) {
        uint32_t len = r.u32();
        size_t next = r.p + len;
        while (next % 4) ++next;
        if (!len || next > r.n + 3) break;
        Rd q{d, std::min(r.n, r.p + len), r.p};
        Pattern p;
        q.u32();                                 // версия
        uint32_t mode = q.u32();
        p.h = q.u16(); p.w = q.u16();
        p.name = utf16be(q, q.u32());
        int il = q.u8();
        if (q.need(il)) { p.id.assign((const char*)d + q.p, il); q.p += il; }
        if (mode == 2) q.skip(256 * 3);          // таблица цветов
        q.u32(); q.u32();                        // версия массива, длина
        q.skip(16);                              // общий прямоугольник
        uint32_t nch = q.u32();
        std::vector<std::vector<uint8_t>> ch;
        for (uint32_t c = 0; c < nch + 2 && q.ok && c < 8; ++c) {
            std::vector<uint8_t> v;
            if (readChannel(q, p.w, p.h, v)) ch.push_back(std::move(v));
        }
        if (q.ok && p.w > 0 && p.h > 0 && !ch.empty()) {
            p.gray.resize(size_t(p.w) * p.h);
            bool rgb = mode == 3 && ch.size() >= 3;
            for (size_t i = 0; i < p.gray.size(); ++i)
                p.gray[i] = rgb ? uint8_t((ch[0][i] * 30 + ch[1][i] * 59 + ch[2][i] * 11) / 100) : ch[0][i];
            out.push_back(std::move(p));
        }
        r.p = next;
    }
}

bool loadV6(Rd& r, int sub, std::vector<AbrBrush>& out) {
    const uint8_t* samp = nullptr; size_t sampN = 0;
    const uint8_t* desc = nullptr; size_t descN = 0;
    const uint8_t* patt = nullptr; size_t pattN = 0;
    while (r.p + 12 <= r.n) {
        if (std::memcmp(r.d + r.p, "8BIM", 4) != 0) break;
        char key[5] = {0};
        std::memcpy(key, r.d + r.p + 4, 4);
        r.p += 8;
        uint32_t sz = r.u32();
        if (!r.need(sz)) { sz = uint32_t(r.n - r.p); }
        if (!std::strcmp(key, "samp")) { samp = r.d + r.p; sampN = sz; }
        if (!std::strcmp(key, "desc")) { desc = r.d + r.p; descN = sz; }
        if (!std::strcmp(key, "patt")) { patt = r.d + r.p; pattN = sz; }
        r.p += sz;
        while (r.p % 4 && r.p < r.n) ++r.p;   // выравнивание до 4
    }
    // картинки отпечатков по uuid
    std::map<std::string, AbrBrush> samples;
    std::vector<std::string> order;
    if (samp) {
        Rd s{samp, sampN};
        while (s.p + 4 <= s.n) {
            uint32_t len = s.u32();
            size_t start = s.p, next = start + len;
            while (next % 4) ++next;
            if (next > s.n + 3) break;
            AbrBrush b;
            std::string id;
            {   // uuid в начале — строка Паскаля
                Rd q{samp, std::min(s.n, start + len), start};
                int l = q.u8();
                if (l > 0 && l < 64 && q.need(size_t(l))) id.assign((const char*)samp + q.p, l);
            }
            s.p = start + (sub == 1 ? 47 : 301);
            if (readSample(s, b, true)) { order.push_back(id); samples[id] = std::move(b); }
            s.ok = true;
            s.p = next;
        }
    }
    std::vector<Preset> presets;
    bool descOk = desc && readPresets(desc, descN, presets);
    if (descOk) {   // порядок и настройки — из пресетов; картинка — по uuid
        std::vector<Pattern> pats;
        if (patt) readPatterns(patt, pattN, pats);
        for (auto& p : presets) {
            AbrBrush b = std::move(p.meta);
            if (!b.computed) {
                auto it = samples.find(p.uuid);
                if (it == samples.end()) continue;   // картинки нет в файле
                b.w = it->second.w; b.h = it->second.h; b.gray = it->second.gray;   // копия: та же форма может быть второй кистью
            }
            if (b.dual && !b.dualUuid.empty()) {
                auto it = samples.find(b.dualUuid);
                if (it != samples.end()) { b.dualW = it->second.w; b.dualH = it->second.h; b.dualGray = it->second.gray; }
                else { b.unsupported.push_back("двойная кисть: форма не найдена в файле"); b.dual = false; }
            }
            if (!b.texId.empty()) {
                bool found = false;
                for (auto& pt : pats) if (pt.id == b.texId) { b.texW = pt.w; b.texH = pt.h; b.texGray = pt.gray; if (b.texName.empty()) b.texName = pt.name; found = true; break; }
                if (!found) { b.unsupported.push_back("текстура (узора «" + b.texName + "» нет в файле)"); b.texId.clear(); }
            }
            out.push_back(std::move(b));
        }
    } else {   // описаний нет или их не прочитать — только формы, без настроек
        for (auto& id : order) out.push_back(std::move(samples[id]));
    }
    return !out.empty();
}

}  // namespace

bool loadAbr(const std::string& path, std::vector<AbrBrush>& out, std::string& err) {
    // SDL_LoadFile понимает пути UTF-8 и на Windows (кириллица в имени папки) и читает файл целиком сразу
    size_t n = 0;
    void* raw = SDL_LoadFile(path.c_str(), &n);
    if (!raw) { err = "Не удалось открыть файл кистей: " + path; return false; }
    std::vector<uint8_t> data((uint8_t*)raw, (uint8_t*)raw + n);
    SDL_free(raw);
    if (data.size() < 4) { err = "Файл кистей пустой или повреждён"; return false; }
    Rd r{data.data(), data.size()};
    int ver = r.u16();
    bool ok = false;
    if (ver == 1 || ver == 2) ok = loadV12(r, ver, out);
    else if (ver >= 6 && ver <= 10) { int sub = r.u16(); ok = loadV6(r, sub, out); }
    else { err = "Неизвестная версия файла кистей (" + std::to_string(ver) + ")"; return false; }
    if (!ok) { err = "В файле не найдено кистей"; return false; }
    for (size_t i = 0; i < out.size(); ++i) if (out[i].name.empty()) out[i].name = "Кисть " + std::to_string(i + 1);
    return true;
}
