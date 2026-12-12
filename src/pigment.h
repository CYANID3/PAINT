#pragma once
// Смешивание как у настоящих красок: спектральная модель Кубелки — Мунка по образцу spectral.js
// (c) 2025 Ronald van Wijnen, лицензия MIT — см. res/LICENSE-spectral.js.txt.
//
// Цвет раскладывается в спектр отражения (19 полос 380–750 нм), из него — поглощение/рассеяние K/S.
// Смесь красок — это смесь K/S с весом «концентрация × яркость», обратно — отражение и цвет.
// Поэтому синий + жёлтый = зелёный, красный + жёлтый = оранжевый, красный + синий = тёмно-фиолетовый.
//
// Рабочий вектор пикселя (pig::W чисел): K/S·c по полосам, c = a·яркость, a — плотность краски (0..1).
// Смешивание — просто линейная смесь таких векторов.
#include <algorithm>
#include <cmath>
#include "spectral_data.h"

namespace pig {

constexpr int N = 19;      // полос спектра
constexpr int W = N + 2;   // + концентрация и плотность

struct Tables {
    float w[N], c[N], m[N], y[N], r[N], g[N], b[N], cmf[3][N];
    float lin[256];
    float srgb[4097];
    Tables() {
        for (int i = 0; i < N; ++i) {   // соседние полосы по 10 нм — в одну по 20 нм
            auto av = [&](const float* a) { return (a[2 * i] + a[2 * i + 1]) * .5f; };
            w[i] = av(kSpecW); c[i] = av(kSpecC); m[i] = av(kSpecM); y[i] = av(kSpecY); r[i] = av(kSpecR); g[i] = av(kSpecG); b[i] = av(kSpecB);
            for (int j = 0; j < 3; ++j) cmf[j][i] = kCMF[j][2 * i] + kCMF[j][2 * i + 1];
        }
        for (int i = 0; i < 256; ++i) { float v = i / 255.f; lin[i] = v > .04045f ? std::pow((v + .055f) / 1.055f, 2.4f) : v / 12.92f; }
        for (int i = 0; i <= 4096; ++i) { float v = i / 4096.f; srgb[i] = 255 * (v > .0031308f ? 1.055f * std::pow(v, 1 / 2.4f) - .055f : v * 12.92f); }
    }
};

inline const Tables& T() { static const Tables t; return t; }

inline float toLin(float s255) { return T().lin[std::clamp((int)(s255 + .5f), 0, 255)]; }
inline float toSrgb(float l) {
    float f = std::clamp(l, 0.f, 1.f) * 4096;
    int i = std::min((int)f, 4095);
    float t = f - i;
    return T().srgb[i] * (1 - t) + T().srgb[i + 1] * t;
}

// premultiplied RGBA (0..255) → рабочий вектор
inline void enc(const float* p, float* o) {
    float a = p[3] / 255;
    if (a <= 1e-4f) { for (int i = 0; i < W; ++i) o[i] = 0; return; }
    const Tables& t = T();
    float l0 = toLin(p[0] / a), l1 = toLin(p[1] / a), l2 = toLin(p[2] / a);
    float wv = std::min({l0, l1, l2});
    l0 -= wv; l1 -= wv; l2 -= wv;
    float cc = std::min(l1, l2), mm = std::min(l0, l2), yy = std::min(l0, l1);
    float rr = std::max(0.f, std::min(l0 - l2, l0 - l1)), gg = std::max(0.f, std::min(l1 - l2, l1 - l0)), bb = std::max(0.f, std::min(l2 - l1, l2 - l0));
    float Y = 0;
    for (int i = 0; i < N; ++i) {
        float R = std::max(1e-4f, wv * t.w[i] + cc * t.c[i] + mm * t.m[i] + yy * t.y[i] + rr * t.r[i] + gg * t.g[i] + bb * t.b[i]);
        o[i] = (1 - R) * (1 - R) / (2 * R);
        Y += t.cmf[1][i] * R;
    }
    float conc = a * std::max(1e-6f, Y);
    for (int i = 0; i < N; ++i) o[i] *= conc;
    o[N] = conc;
    o[N + 1] = a;
}

// рабочий вектор → premultiplied RGBA (0..255)
inline void dec(const float* v, float* p) {
    float a = std::clamp(v[N + 1], 0.f, 1.f), c = v[N];
    if (a <= 1e-4f) { p[0] = p[1] = p[2] = p[3] = 0; return; }
    if (c <= 1e-9f) { p[0] = p[1] = p[2] = 0; p[3] = a * 255; return; }
    const Tables& t = T();
    float X = 0, Y = 0, Z = 0, ic = 1 / c;
    for (int i = 0; i < N; ++i) {
        float k = std::max(0.f, v[i] * ic);
        float R = 1 + k - std::sqrt(k * k + 2 * k);
        X += t.cmf[0][i] * R; Y += t.cmf[1][i] * R; Z += t.cmf[2][i] * R;
    }
    for (int j = 0; j < 3; ++j) p[j] = toSrgb(kXYZtoRGB[j][0] * X + kXYZtoRGB[j][1] * Y + kXYZtoRGB[j][2] * Z) * a;
    p[3] = a * 255;
}

}  // namespace pig
