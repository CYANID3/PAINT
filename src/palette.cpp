#include "palette.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

// GIMP: «GIMP Palette», «Name: …», затем строки «R G B имя» (0–255); # — комментарии.
bool parseGpl(const std::string& text, Palette& out) {
    if (text.compare(0, 12, "GIMP Palette") != 0) return false;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        std::string l = text.substr(p, e == std::string::npos ? std::string::npos : e - p);
        p = e == std::string::npos ? text.size() : e + 1;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.compare(0, 5, "Name:") == 0) {
            size_t s = l.find_first_not_of(" \t", 5);
            if (s != std::string::npos) out.name = l.substr(s);
            continue;
        }
        int r, g, b;
        if (l.empty() || l[0] == '#' || l.compare(0, 8, "Columns:") == 0) continue;
        if (std::sscanf(l.c_str(), "%d %d %d", &r, &g, &b) == 3)
            out.colors.push_back({std::clamp(r, 0, 255) / 255.f, std::clamp(g, 0, 255) / 255.f, std::clamp(b, 0, 255) / 255.f});
    }
    return true;
}

static uint32_t be32(const unsigned char* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
static uint16_t be16(const unsigned char* p) { return uint16_t((p[0] << 8) | p[1]); }
static float bef(const unsigned char* p) { uint32_t u = be32(p); float f; std::memcpy(&f, &u, 4); return f; }

static void labToRgb(float L, float a, float b, float rgb[3]) {   // Lab (D50) → sRGB
    float fy = (L + 16) / 116, fx = fy + a / 500, fz = fy - b / 200;
    auto inv = [](float t) { return t > 6.f / 29 ? t * t * t : 3 * (6.f / 29) * (6.f / 29) * (t - 4.f / 29); };
    float X = .9642f * inv(fx), Y = inv(fy), Z = .8249f * inv(fz);
    float r = 3.1339f * X - 1.6169f * Y - .4906f * Z, g = -.9788f * X + 1.9161f * Y + .0335f * Z, bb = .0719f * X - .2290f * Y + 1.4052f * Z;
    auto gam = [](float v) { v = std::clamp(v, 0.f, 1.f); return v <= .0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - .055f; };
    rgb[0] = gam(r); rgb[1] = gam(g); rgb[2] = gam(bb);
}

// Adobe Swatch Exchange: «ASEF», версия, число блоков; блок цвета — имя UTF-16, модель (RGB/CMYK/LAB/Gray), числа float big-endian.
bool parseAse(const unsigned char* d, size_t n, Palette& out) {
    if (n < 12 || std::memcmp(d, "ASEF", 4) != 0) return false;
    uint32_t blocks = be32(d + 8);
    size_t p = 12;
    for (uint32_t k = 0; k < blocks && p + 6 <= n; ++k) {
        uint16_t type = be16(d + p);
        uint32_t len = be32(d + p + 2);
        size_t b = p + 6, end = b + len;
        if (end > n) return !out.colors.empty();
        if (type == 0xC001 && out.name.empty() && b + 2 <= end) {   // начало группы — её имя берём как имя палитры
            uint16_t nl = be16(d + b);
            std::string nm;
            for (uint16_t i = 0; i + 1 < nl && b + 2 + i * 2 + 1 < end; ++i) {
                uint16_t c = be16(d + b + 2 + i * 2);
                if (c < 0x80) nm += char(c);
                else if (c < 0x800) { nm += char(0xC0 | (c >> 6)); nm += char(0x80 | (c & 63)); }
                else { nm += char(0xE0 | (c >> 12)); nm += char(0x80 | ((c >> 6) & 63)); nm += char(0x80 | (c & 63)); }
            }
            out.name = nm;
        }
        if (type == 0x0001 && b + 2 <= end) {
            size_t q = b + 2 + size_t(be16(d + b)) * 2;
            if (q + 4 > end) { p = end; continue; }
            char model[5] = {0}; std::memcpy(model, d + q, 4); q += 4;
            float rgb[3] = {0, 0, 0};
            bool ok = true;
            if (!std::strncmp(model, "RGB", 3) && q + 12 <= end) { for (int c = 0; c < 3; ++c) rgb[c] = bef(d + q + c * 4); }
            else if (!std::strncmp(model, "CMYK", 4) && q + 16 <= end) {
                float C = bef(d + q), M = bef(d + q + 4), Y = bef(d + q + 8), K = bef(d + q + 12);
                rgb[0] = (1 - C) * (1 - K); rgb[1] = (1 - M) * (1 - K); rgb[2] = (1 - Y) * (1 - K);
            } else if (!std::strncmp(model, "LAB", 3) && q + 12 <= end) labToRgb(bef(d + q) * 100, bef(d + q + 4), bef(d + q + 8), rgb);
            else if (!std::strncmp(model, "Gray", 4) && q + 4 <= end) rgb[0] = rgb[1] = rgb[2] = bef(d + q);
            else ok = false;
            if (ok) out.colors.push_back({std::clamp(rgb[0], 0.f, 1.f), std::clamp(rgb[1], 0.f, 1.f), std::clamp(rgb[2], 0.f, 1.f)});
        }
        p = end;
    }
    return true;
}

static std::string stemOf(const std::string& path) {
    size_t s = path.find_last_of("/\\");
    std::string f = s == std::string::npos ? path : path.substr(s + 1);
    size_t dot = f.find_last_of('.');
    return dot == std::string::npos ? f : f.substr(0, dot);
}

bool loadPaletteFile(const std::string& path, Palette& out, std::string& err) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) { err = "Не удалось открыть файл"; return false; }
    const unsigned char* u = (const unsigned char*)d;
    out = Palette{};
    bool ok = false;
    if (n >= 4 && std::memcmp(u, "ASEF", 4) == 0) ok = parseAse(u, n, out);
    else ok = parseGpl(std::string((const char*)u, n), out);
    SDL_free(d);
    if (!ok) { err = "Это не палитра GIMP (.gpl) или Adobe (.ase)"; return false; }
    if (out.colors.empty()) { err = "В палитре нет цветов"; return false; }
    if (out.colors.size() > 512) out.colors.resize(512);
    if (out.name.empty()) out.name = stemOf(path);
    return true;
}

bool savePaletteGpl(const std::string& path, const Palette& p) {
    std::string o = "GIMP Palette\nName: " + p.name + "\nColumns: 8\n#\n";
    char buf[64];
    for (auto& c : p.colors) {
        int r = (int)std::lround(c[0] * 255), g = (int)std::lround(c[1] * 255), b = (int)std::lround(c[2] * 255);
        std::snprintf(buf, sizeof buf, "%3d %3d %3d\t#%02X%02X%02X\n", r, g, b, r, g, b);
        o += buf;
    }
    return SDL_SaveFile(path.c_str(), o.data(), o.size());
}
