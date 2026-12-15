// Чтение наборов кистей Photoshop (.abr). Формат описан по исходникам GIMP и Krita:
//  v1/v2 — список кистей подряд; v6+ — секции 8BIM: 'samp' (картинки отпечатков) и 'desc' (имена и настройки).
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

// В 'desc' у каждой кисти: имя 'Nm  ', интервал 'Spcn' и ссылка на картинку 'sampledData' (uuid).
// Полностью разбирать дескрипторы не нужно: идём по байтам и запоминаем последнее имя и интервал перед ссылкой.
void readDesc(const uint8_t* d, size_t n, std::map<std::string, std::pair<std::string, float>>& meta) {
    std::string lastName;
    float lastSp = -1;
    auto at = [&](size_t p, const char* s) { size_t k = std::strlen(s); return p + k <= n && std::memcmp(d + p, s, k) == 0; };
    for (size_t p = 0; p + 12 < n; ++p) {
        if (at(p, "Nm  TEXT")) {
            Rd r{d, n, p + 8};
            std::string s = utf16be(r, r.u32());
            if (r.ok) lastName = s;
        } else if (at(p, "SpcnUntF#Prc")) {
            Rd r{d, n, p + 12};
            double v = r.f64();
            if (r.ok && v > 0 && v < 1000) lastSp = float(v / 100);
        } else if (at(p, "sampledDataTEXT")) {
            Rd r{d, n, p + 15};
            std::string id = utf16be(r, r.u32());
            if (r.ok && !id.empty()) { meta[id] = {lastName, lastSp}; lastSp = -1; }
        }
    }
}

bool loadV6(Rd& r, int sub, std::vector<AbrBrush>& out) {
    const uint8_t* samp = nullptr; size_t sampN = 0;
    const uint8_t* desc = nullptr; size_t descN = 0;
    while (r.p + 12 <= r.n) {
        if (std::memcmp(r.d + r.p, "8BIM", 4) != 0) break;
        char key[5] = {0};
        std::memcpy(key, r.d + r.p + 4, 4);
        r.p += 8;
        uint32_t sz = r.u32();
        if (!r.need(sz)) { sz = uint32_t(r.n - r.p); }
        if (!std::strcmp(key, "samp")) { samp = r.d + r.p; sampN = sz; }
        if (!std::strcmp(key, "desc")) { desc = r.d + r.p; descN = sz; }
        r.p += sz;
        while (r.p % 4 && r.p < r.n) ++r.p;   // выравнивание до 4
    }
    if (!samp) return false;
    std::map<std::string, std::pair<std::string, float>> meta;
    if (desc) readDesc(desc, descN, meta);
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
        if (readSample(s, b, true)) {
            auto it = meta.find(id);
            if (it != meta.end()) { b.name = it->second.first; b.spacing = it->second.second; }
            out.push_back(std::move(b));
        }
        s.ok = true;
        s.p = next;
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
    if (!ok) { err = "В файле нет кистей-картинок (круглые кисти Photoshop не переносятся)"; return false; }
    for (size_t i = 0; i < out.size(); ++i) if (out[i].name.empty()) out[i].name = "Кисть " + std::to_string(i + 1);
    return true;
}
