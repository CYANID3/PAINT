// Динамика кисти: какой источник (нажим, наклон, скорость…) меняет какой параметр отпечатка (размер, поток, угол…).
// Каждая связь «источник → параметр» включается отдельно и задаёт: значение при входе 0 (lo), при входе 1 (hi),
// кривую отклика (степень) и, для расстояния и времени, длину шкалы (отпечатков / секунд).
//  · множители (размер, непрозрачность, поток, интервал, разброс, жёсткость, сплющенность, насыщенность, яркость):
//    итог = произведение lo + (hi − lo) · вход^кривая по всем включённым источникам;
//  · угол: направление, азимут и поворот пера прибавляют свой угол; остальные — lo…hi градусов;
//  · оттенок (доля круга) и переход к фоновому цвету (0…1) — сумма.
// Источника нет у устройства (перо без наклона или поворота) — связь просто не действует, значение не выдумывается.
#pragma once
#include <cmath>
#include <cstdint>

enum DynSrc : uint8_t { DS_PRESSURE, DS_TILT, DS_AZIMUTH, DS_ROTATION, DS_SPEED, DS_DIRECTION, DS_RANDOM, DS_DISTANCE, DS_TIME, DS_COUNT };
enum DynPar : uint8_t { DP_SIZE, DP_OPACITY, DP_FLOW, DP_ANGLE, DP_SPACING, DP_SCATTER, DP_HARD, DP_RATIO, DP_HUE, DP_SAT, DP_VAL, DP_BG, DP_TEXTURE, DP_COUNT };

struct DynLink {
    bool on = false;
    float lo = 0, hi = 1;   // значение при входе 0 и при входе 1
    float curve = 1;        // степень: <1 — быстрее растёт в начале, >1 — позже
    float range = 1;        // расстояние: отпечатков до входа 1; время: секунд
    uint8_t np = 0;         // точки кривой отклика (как в Krita): np ≥ 2 — сплайн по точкам вместо степени
    float cx[8] = {}, cy[8] = {};
};

// Естественный кубический сплайн по точкам (x по возрастанию, 0…1) — так кривые считает Krita; результат 0…1.
inline float dynSpline(const DynLink& L, float x) {
    int n = L.np;
    if (n < 2) return x;
    if (x <= L.cx[0]) return L.cy[0];
    if (x >= L.cx[n - 1]) return L.cy[n - 1];
    float m[8] = {}, c[8] = {}, d[8] = {};   // вторые производные: прогонка, на краях 0
    for (int i = 1; i < n - 1; ++i) {
        float h0 = L.cx[i] - L.cx[i - 1], h1 = L.cx[i + 1] - L.cx[i];
        float a = h0, b = 2 * (h0 + h1), cc = h1;
        float r = 6 * ((L.cy[i + 1] - L.cy[i]) / (h1 > 0 ? h1 : 1e-6f) - (L.cy[i] - L.cy[i - 1]) / (h0 > 0 ? h0 : 1e-6f));
        float den = b - a * c[i - 1];
        c[i] = cc / den; d[i] = (r - a * d[i - 1]) / den;
    }
    for (int i = n - 2; i >= 1; --i) m[i] = d[i] - c[i] * m[i + 1];
    int k = 0;
    while (k < n - 2 && x > L.cx[k + 1]) ++k;
    float h = L.cx[k + 1] - L.cx[k];
    if (h <= 0) return L.cy[k];
    float t = (x - L.cx[k]) / h, u = 1 - t;
    float y = u * L.cy[k] + t * L.cy[k + 1] + ((u * u * u - u) * m[k] + (t * t * t - t) * m[k + 1]) * h * h / 6;
    return y < 0 ? 0.f : y > 1 ? 1.f : y;
}

struct Dynamics {
    bool custom = false;    // true — связи заданы явно (импорт, подробный редактор); false — выводятся из простых настроек кисти
    DynLink l[DP_COUNT][DS_COUNT];
    bool any(DynPar p) const { for (int s = 0; s < DS_COUNT; ++s) if (l[p][s].on) return true; return false; }
};

// Что известно об отпечатке в момент его постановки.
struct DynIn {
    float pressure = 1;
    float tilt = 0, azimuth = 0, rotation = 0;   // наклон 0…1 (1 = 60° от вертикали), азимут и поворот — радианы
    bool hasTilt = false, hasRot = false;
    float speed = 0;          // 0…1
    float direction = 0;      // радианы
    float distance = 0;       // отпечатков с начала мазка
    float time = 0;           // секунд с начала мазка
};

inline const char* dynSrcName(int s) {
    static const char* n[DS_COUNT] = {"Нажим", "Наклон пера", "Азимут пера", "Поворот пера", "Скорость", "Направление штриха", "Случайно", "Расстояние", "Время"};
    return n[s];
}
inline const char* dynParName(int p) {
    static const char* n[DP_COUNT] = {"Размер", "Непрозрачность", "Поток", "Угол", "Интервал", "Разброс", "Жёсткость", "Сплющенность", "Оттенок", "Насыщенность", "Яркость", "К фоновому цвету", "Сила текстуры"};
    return n[p];
}
inline const char* dynParKey(int p) {
    static const char* n[DP_COUNT] = {"size", "opacity", "flow", "angle", "spacing", "scatter", "hardness", "ratio", "hue", "saturation", "value", "background", "texture"};
    return n[p];
}
inline const char* dynSrcKey(int s) {
    static const char* n[DS_COUNT] = {"pressure", "tilt", "azimuth", "rotation", "speed", "direction", "random", "distance", "time"};
    return n[s];
}
inline bool dynIsAngleSrc(int s) { return s == DS_AZIMUTH || s == DS_ROTATION || s == DS_DIRECTION; }
inline bool dynIsAdditive(int p) { return p == DP_ANGLE || p == DP_HUE || p == DP_BG; }

// Вход источника 0…1 (для угловых источников в угол не идёт — см. dynEval). rnd вызывается только для «Случайно».
template <class R>
inline bool dynInput(int s, const DynIn& in, const DynLink& L, R&& rnd, float& out) {
    switch (s) {
    case DS_PRESSURE: out = in.pressure; return true;
    case DS_TILT: if (!in.hasTilt) return false; out = in.tilt; return true;
    case DS_AZIMUTH: if (!in.hasTilt) return false; out = std::fmod(in.azimuth / 6.2831853f + 1.f, 1.f); return true;
    case DS_ROTATION: if (!in.hasRot) return false; out = std::fmod(in.rotation / 6.2831853f + 1.f, 1.f); return true;
    case DS_SPEED: out = in.speed; return true;
    case DS_DIRECTION: out = std::fmod(in.direction / 6.2831853f + 1.f, 1.f); return true;
    case DS_RANDOM: out = rnd(); return true;
    case DS_DISTANCE: out = L.range > 0 ? in.distance / L.range : 1.f; return true;
    case DS_TIME: out = L.range > 0 ? in.time / L.range : 1.f; return true;
    }
    return false;
}

// Значение параметра p: множитель (1 без связей) или добавка (0 без связей; угол — в радианах).
// Порядок вызова rnd стабилен: источники перебираются по порядку, «Случайно» тянет число, только если связь включена.
template <class R>
inline float dynEval(const Dynamics& d, int p, const DynIn& in, R&& rnd, bool skipRandom = false) {
    bool add = dynIsAdditive(p);
    float v = add ? 0.f : 1.f;
    for (int s = 0; s < DS_COUNT; ++s) {
        const DynLink& L = d.l[p][s];
        if (!L.on) continue;
        if (skipRandom && s == DS_RANDOM) continue;
        if (p == DP_ANGLE && dynIsAngleSrc(s)) {   // угол следует за источником: направлением, азимутом, поворотом пера
            if (s == DS_DIRECTION) v += in.direction;
            else if (s == DS_AZIMUTH) { if (in.hasTilt) v += in.azimuth; }
            else if (in.hasRot) v += in.rotation;
            continue;
        }
        float x;
        if (!dynInput(s, in, L, rnd, x)) continue;
        x = x < 0 ? 0.f : x > 1 ? 1.f : x;
        float cv = L.np >= 2 ? dynSpline(L, x) : L.curve == 1 ? x : std::pow(x, L.curve);
        float y = L.lo + (L.hi - L.lo) * cv;
        if (p == DP_ANGLE) v += y * 3.14159265f / 180.f;
        else if (add) v += y;
        else v *= y;
    }
    return v;
}
