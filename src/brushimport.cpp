// Импорт кистей из других программ. Переносится форма отпечатка; поведение (нажим, интервал) подбирается похожим.
//   GIMP .gbr / .gih            — формы кистей
//   Krita .bundle               — ZIP: формы из brushes/ (.gbr, .gih, .png)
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

namespace {
struct Tip { std::string name; int w = 0, h = 0; std::vector<uint8_t> a; float spacing = -1; bool color = false; std::vector<uint8_t> rgba; };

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

bool isImage(const std::string& f) {
    for (const char* e : {".png", ".bmp", ".jpg", ".jpeg", ".tga", ".gif", ".psd"}) if (ends(f, e)) return true;
    return false;
}
}   // namespace

bool isBrushFile(const std::string& p) {
    for (const char* e : {".gbr", ".gih", ".bundle", ".brushset", ".brush"}) if (ends(p, e)) return true;
    return false;
}

// Файл кистей (не .abr и не .molbrush — те отдельно). Возвращает число добавленных кистей; err — понятная причина.
int importBrushFile(const std::string& path, std::string& err) {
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
