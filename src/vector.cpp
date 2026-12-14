// Векторный слой линий (как в SAI / Clip Studio): каждая линия хранится точками с толщиной,
// пиксели слоя собираются из линий. Линии можно двигать, менять им толщину и цвет, стирать до пересечения.
#include "engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
VPt lerpPt(const VPt& a, const VPt& b, float t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.r, b.r, t)}; }
VPt at(const VStroke& s, float u) {   // точка линии по параметру u (целая часть — номер отрезка)
    int n = (int)s.pts.size();
    if (u <= 0) return s.pts[0];
    if (u >= n - 1) return s.pts[n - 1];
    int k = (int)u;
    return lerpPt(s.pts[k], s.pts[k + 1], u - k);
}
// Расстояние от точки до отрезка и параметр ближайшей точки (0..1).
float segDist(float px, float py, const VPt& a, const VPt& b, float& t) {
    float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    t = l2 > 1e-9f ? std::clamp(((px - a.x) * dx + (py - a.y) * dy) / l2, 0.f, 1.f) : 0.f;
    return std::hypot(px - (a.x + dx * t), py - (a.y + dy * t));
}
// Пересечение отрезков ab и cd: параметры на обоих.
bool segX(const VPt& a, const VPt& b, const VPt& c, const VPt& d, float& t, float& u) {
    float rx = b.x - a.x, ry = b.y - a.y, sx = d.x - c.x, sy = d.y - c.y;
    float den = rx * sy - ry * sx;
    if (std::fabs(den) < 1e-9f) return false;
    float qx = c.x - a.x, qy = c.y - a.y;
    t = (qx * sy - qy * sx) / den;
    u = (qx * ry - qy * rx) / den;
    return t >= 0 && t <= 1 && u >= 0 && u <= 1;
}
// Упрощение (Дуглас — Пейкер по x, y и толщине): меньше точек, линия та же.
void simplify(const std::vector<VPt>& in, size_t a, size_t b, float eps, std::vector<char>& keep) {
    if (b <= a + 1) return;
    float best = -1; size_t bi = a;
    for (size_t i = a + 1; i < b; ++i) {
        float t;
        float d = segDist(in[i].x, in[i].y, in[a], in[b], t);
        d = std::max(d, std::fabs(in[i].r - lerp(in[a].r, in[b].r, t)) * 1.5f);
        if (d > best) { best = d; bi = i; }
    }
    if (best > eps) { keep[bi] = 1; simplify(in, a, bi, eps, keep); simplify(in, bi, b, eps, keep); }
}
VStroke part(const VStroke& s, float u0, float u1) {   // кусок линии между параметрами
    VStroke o = s; o.pts.clear();
    o.pts.push_back(at(s, u0));
    for (int k = (int)std::floor(u0) + 1; k < u1 && k < (int)s.pts.size(); ++k) o.pts.push_back(s.pts[k]);
    o.pts.push_back(at(s, u1));
    return o;
}
float lengthOf(const VStroke& s) { float l = 0; for (size_t i = 1; i < s.pts.size(); ++i) l += std::hypot(s.pts[i].x - s.pts[i - 1].x, s.pts[i].y - s.pts[i - 1].y); return l; }

// Покрытие одного отрезка-капсулы в буфер (максимум, чтобы отрезки одной линии не накладывались).
void capsule(uint8_t* cov, int W, const Rect& clip, const VPt& a, const VPt& b, float hard) {
    float rmax = std::max(a.r, b.r) + 1.5f;
    int x0 = std::max(clip.x0, (int)std::floor(std::min(a.x, b.x) - rmax)), x1 = std::min(clip.x1, (int)std::ceil(std::max(a.x, b.x) + rmax));
    int y0 = std::max(clip.y0, (int)std::floor(std::min(a.y, b.y) - rmax)), y1 = std::min(clip.y1, (int)std::ceil(std::max(a.y, b.y) + rmax));
    if (x0 >= x1 || y0 >= y1) return;
    float hk = std::clamp(hard, 0.f, 1.f);
    for (int y = y0; y < y1; ++y) {
        uint8_t* row = cov + size_t(y - clip.y0) * W;
        for (int x = x0; x < x1; ++x) {
            float t, d = segDist(x + .5f, y + .5f, a, b, t);
            float r = lerp(a.r, b.r, t), k = 1;
            if (r < .7f) { k = r / .7f; r = .7f; }   // тоньше пикселя — светлее, а не рвётся
            float fw = std::max(1.f, r * (1 - hk) * 1.6f);
            float c = std::clamp((r - d) / fw + .5f, 0.f, 1.f) * k;
            if (c <= 0) continue;
            uint8_t v = (uint8_t)std::lround(c * 255);
            uint8_t& o = row[x - clip.x0];
            if (v > o) o = v;
        }
    }
}
// Линия поверх премультиплицированных пикселей по покрытию.
void blendCov(uint8_t* px, const uint8_t* cov, size_t n, const VStroke& s) {
    for (size_t i = 0; i < n; ++i) {
        if (!cov[i]) continue;
        float a = cov[i] / 255.f * s.op, ia = 1 - a;
        uint8_t* d = px + i * 4;
        for (int c = 0; c < 3; ++c) d[c] = (uint8_t)std::lround(s.col[c] * 255 * a + d[c] * ia);
        d[3] = (uint8_t)std::lround(255 * a + d[3] * ia);
    }
}
}   // namespace

int Canvas::symPoints(float x, float y, float* xs, float* ys) const {
    xs[0] = x; ys[0] = y;
    int n = 1;
    if (symRad >= 2) {
        int N = std::min(symRad, 12);
        float dx = x - symCx, dy = y - symCy;
        n = 0;
        for (int k = 0; k < N; ++k) {
            float t = k * 6.2831853f / N, c = std::cos(t), sn = std::sin(t);
            xs[n] = symCx + dx * c - dy * sn; ys[n] = symCy + dx * sn + dy * c; ++n;
            if (symKaleido) { xs[n] = symCx - dx * c - dy * sn; ys[n] = symCy - dx * sn + dy * c; ++n; }
        }
        return n;
    }
    if (symX) { xs[n] = 2 * symCx - x; ys[n] = y; ++n; }
    if (symY) { xs[n] = x; ys[n] = 2 * symCy - y; ++n; }
    if (symX && symY) { xs[n] = 2 * symCx - x; ys[n] = 2 * symCy - y; ++n; }
    return n;
}

FRect Canvas::vecBox(const VStroke& s) const {
    FRect f;
    for (auto& p : s.pts) f.add(p.x - p.r - 2, p.y - p.r - 2, p.x + p.r + 2, p.y + p.r + 2);
    return f;
}

void Canvas::vecRedraw(Layer& L, Rect r) {
    r.x0 = std::max(r.x0, 0); r.y0 = std::max(r.y0, 0); r.x1 = std::min(r.x1, w); r.y1 = std::min(r.y1, h);
    if (r.empty()) return;
    int W = r.w(), H = r.h();
    std::vector<uint8_t> px(size_t(W) * H * 4, 0), cov(size_t(W) * H);
    for (auto& s : L.vs) {
        if (s.pts.empty()) continue;
        FRect b = vecBox(s);
        if (b.x1 < r.x0 || b.y1 < r.y0 || b.x0 > r.x1 || b.y0 > r.y1) continue;
        std::fill(cov.begin(), cov.end(), 0);
        if (s.pts.size() == 1) capsule(cov.data(), W, r, s.pts[0], s.pts[0], s.hard);
        for (size_t i = 1; i < s.pts.size(); ++i) capsule(cov.data(), W, r, s.pts[i - 1], s.pts[i], s.hard);
        blendCov(px.data(), cov.data(), cov.size(), s);
    }
    write(L.t, r, px);
    dirty.add((float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1);
    thumbsDirty = true;
}

void Canvas::addVectorLayer() {
    auto L = makeLayer("Линии " + std::to_string(++layerN));
    L->vec = true;
    addLayer(L);
    if (!hist.empty()) hist.back().label = "Векторный слой";
}

void Canvas::vecCommit(Layer& L, std::vector<VStroke>&& before, const FRect& area, const char* label) {
    UndoE e; e.t = UndoE::VEC; e.id = L.id;
    e.r = area.set ? clampR(area) : Rect{};
    e.vb = std::move(before); e.va = L.vs;
    e.label = nextLabel.empty() ? label : nextLabel;
    push(std::move(e));
    modified = true;
}

void Canvas::rasterizeLayer() {
    if (layers.empty() || !active().vec) return;
    Layer& L = active();
    UndoE e; e.t = UndoE::VEC; e.id = L.id; e.vb = L.vs; e.vecB = true; e.vecA = false; e.label = "Растеризовать";
    L.vec = false; L.vs.clear();
    push(std::move(e));
    touched();
}

int Canvas::vecHit(float x, float y, float tol) const {
    if (layers.empty() || !layers[ai]->vec) return -1;
    const auto& vs = layers[ai]->vs;
    int best = -1; float bd = 1e9f;
    for (int i = (int)vs.size() - 1; i >= 0; --i) {
        const auto& s = vs[i];
        for (size_t k = 0; k < s.pts.size(); ++k) {
            float t;
            const VPt& a = s.pts[k];
            const VPt& b = s.pts[std::min(k + 1, s.pts.size() - 1)];
            float d = segDist(x, y, a, b, t) - lerp(a.r, b.r, t);
            if (d < bd) { bd = d; best = i; }
        }
    }
    return bd <= tol ? best : -1;
}

// ---------------------------------------------------------------- рисование
void Canvas::vecBegin(const Brush& b, Pt p, const float col[3]) {
    sb = b;
    Layer& L = active();
    last = sm = raw = p; box = FRect{}; vbox = FRect{};
    drawing = true;
    if (b.erase) {   // ластик: стирает линии целиком или до пересечения
        verase = true;
        vorig = L.vs;
        float xs[24], ys[24];
        int n = symPoints(p.x, p.y, xs, ys);
        for (int i = 0; i < n; ++i) vecEraseAt(xs[i], ys[i], dabSize(p.p) * .5f, vbox);
        return;
    }
    vdraw = true;
    vcur = VStroke{};
    std::memcpy(vcur.col, col, sizeof vcur.col);
    vcur.op = std::clamp(b.op, .05f, 1.f);
    vcur.hard = std::clamp(b.hard, 0.f, 1.f);
    vtiles.clear();
    vcopies.clear();
    vecAdd(p);
}

static const int kVT = 256;

Canvas::VTile& Canvas::vtile(int tx, int ty) {
    int key = ty * 4096 + tx;
    auto it = vtiles.find(key);
    if (it != vtiles.end()) return it->second;
    VTile& t = vtiles[key];
    t.r = Rect{tx * kVT, ty * kVT, std::min(w, (tx + 1) * kVT), std::min(h, (ty + 1) * kVT)};
    t.base = read(active().t, t.r);
    t.cov.assign(size_t(t.r.w()) * t.r.h(), 0);
    return t;
}

void Canvas::vecRestoreTiles(bool clearCov) {
    for (auto& kv : vtiles) {
        VTile& t = kv.second;
        write(active().t, t.r, t.base);
        dirty.add((float)t.r.x0, (float)t.r.y0, (float)t.r.x1, (float)t.r.y1);
        if (clearCov) std::fill(t.cov.begin(), t.cov.end(), 0);
    }
}

void Canvas::vecPaintSeg(const VPt& a, const VPt& b) {
    FRect f; f.add(std::min(a.x, b.x) - std::max(a.r, b.r) - 2, std::min(a.y, b.y) - std::max(a.r, b.r) - 2, std::max(a.x, b.x) + std::max(a.r, b.r) + 2, std::max(a.y, b.y) + std::max(a.r, b.r) + 2);
    Rect r = clampR(f);
    if (r.empty()) return;
    vbox.add(f.x0, f.y0, f.x1, f.y1);
    for (int ty = r.y0 / kVT; ty <= (r.y1 - 1) / kVT; ++ty)
        for (int tx = r.x0 / kVT; tx <= (r.x1 - 1) / kVT; ++tx) {
            VTile& t = vtile(tx, ty);
            int TW = t.r.w();
            capsule(t.cov.data(), TW, t.r, a, b, vcur.hard);
            Rect q{std::max(r.x0, t.r.x0), std::max(r.y0, t.r.y0), std::min(r.x1, t.r.x1), std::min(r.y1, t.r.y1)};
            if (q.empty()) continue;
            std::vector<uint8_t> px(size_t(q.w()) * q.h() * 4), cv(size_t(q.w()) * q.h());
            for (int y = q.y0; y < q.y1; ++y) {
                size_t o = size_t(y - t.r.y0) * TW + (q.x0 - t.r.x0);
                std::memcpy(&px[size_t(y - q.y0) * q.w() * 4], &t.base[o * 4], size_t(q.w()) * 4);
                std::memcpy(&cv[size_t(y - q.y0) * q.w()], &t.cov[o], q.w());
            }
            blendCov(px.data(), cv.data(), cv.size(), vcur);
            write(active().t, q, px);
        }
    dirty.add((float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1);
}

void Canvas::vecAdd(Pt p) {
    if (verase) {   // ластик ведём с шагом в треть радиуса, чтобы не перескочить тонкую линию
        float r = dabSize(p.p) * .5f;
        float d = std::hypot(p.x - last.x, p.y - last.y);
        int n = std::max(1, (int)std::ceil(d / std::max(1.f, r * .33f)));
        for (int i = 1; i <= n; ++i) {
            float xs[24], ys[24];
            int m = symPoints(lerp(last.x, p.x, i / (float)n), lerp(last.y, p.y, i / (float)n), xs, ys);
            for (int k = 0; k < m; ++k) vecEraseAt(xs[k], ys[k], r, vbox);
        }
        last = p;
        return;
    }
    float rad = dabSize(p.p) * .5f, xs[24], ys[24];
    int n = symPoints(p.x, p.y, xs, ys);
    if (vcopies.size() != (size_t)n) { vcopies.assign(n, vcur); for (auto& c : vcopies) c.pts.clear(); }   // симметрию включили — линии заново
    if (!vcopies[0].pts.empty()) {
        const VPt& b = vcopies[0].pts.back();
        if (std::hypot(p.x - b.x, p.y - b.y) < .5f) return;
    }
    for (int k = 0; k < n; ++k) {
        VPt q{xs[k], ys[k], rad};
        auto& c = vcopies[k].pts;
        vecPaintSeg(c.empty() ? q : c.back(), q);
        c.push_back(q);
    }
    last = p;
}

void Canvas::vecPath(const std::vector<Pt>& pts) {   // прямая и фигуры: линия заново по точкам
    if (pts.empty()) return;
    if (verase) {
        active().vs = vorig;
        if (vbox.set) vecRedraw(active(), clampR(vbox));
        last = pts[0];
        float xs[24], ys[24];
        int m = symPoints(pts[0].x, pts[0].y, xs, ys);
        for (int k = 0; k < m; ++k) vecEraseAt(xs[k], ys[k], dabSize(pts[0].p) * .5f, vbox);
        for (size_t i = 1; i < pts.size(); ++i) vecAdd(pts[i]);
        return;
    }
    vecRestoreTiles(true);
    vbox = FRect{};
    vcopies.clear();
    for (auto& p : pts) vecAdd(p);
}

void Canvas::vecEnd(bool cancel) {
    Layer& L = active();
    drawing = false;
    if (verase) {
        verase = false;
        if (cancel) { L.vs = std::move(vorig); if (vbox.set) vecRedraw(L, clampR(vbox)); }
        else if (vbox.set) vecCommit(L, std::move(vorig), vbox, "Ластик (линии)");
        vorig.clear();
        return;
    }
    vdraw = false;
    if (cancel || vcopies.empty() || vcopies[0].pts.empty()) {
        vecRestoreTiles(false);
    } else {
        std::vector<VStroke> before = L.vs;
        for (auto& c : vcopies) {
            if (c.pts.size() > 2) {
                std::vector<char> keep(c.pts.size(), 0);
                keep.front() = keep.back() = 1;
                simplify(c.pts, 0, c.pts.size() - 1, .3f, keep);
                std::vector<VPt> o;
                for (size_t i = 0; i < keep.size(); ++i) if (keep[i]) o.push_back(c.pts[i]);
                c.pts.swap(o);
            }
            L.vs.push_back(std::move(c));
        }
        vecRedraw(L, clampR(vbox));   // ровно так, как линия будет выглядеть потом
        vecCommit(L, std::move(before), vbox, sb.name.empty() ? "Линия" : sb.name.c_str());
    }
    vcur = VStroke{}; vcopies.clear();
    vtiles.clear();
}

// Ластик: задетая линия убирается целиком или от ближайшего пересечения до ближайшего пересечения.
void Canvas::vecEraseAt(float x, float y, float r, FRect& area) {
    Layer& L = active();
    auto& vs = L.vs;
    bool changed = false;
    for (int i = (int)vs.size() - 1; i >= 0; --i) {
        VStroke& s = vs[i];
        if (s.pts.empty()) continue;
        FRect b = vecBox(s);
        if (x + r < b.x0 || x - r > b.x1 || y + r < b.y0 || y - r > b.y1) continue;
        float hitU = -1, bestD = 1e9f;
        size_t n = s.pts.size();
        for (size_t k = 0; k + 1 < n || (n == 1 && k == 0); ++k) {
            const VPt& a = s.pts[k];
            const VPt& c = s.pts[std::min(k + 1, n - 1)];
            float t, d = segDist(x, y, a, c, t) - lerp(a.r, c.r, t);
            if (d <= r && d < bestD) { bestD = d; hitU = k + t; }
        }
        if (hitU < 0) continue;
        area.add(b.x0, b.y0, b.x1, b.y1);
        changed = true;
        if (vecEraseWhole || n < 2) { vs.erase(vs.begin() + i); continue; }
        // пересечения этой линии с другими (и с собой, не соседними отрезками)
        float lo = 0, hi = (float)(n - 1);
        for (size_t j = 0; j < vs.size(); ++j) {
            const VStroke& o = vs[j];
            if (o.pts.size() < 2) continue;
            FRect ob = vecBox(o);
            if (ob.x1 < b.x0 || ob.y1 < b.y0 || ob.x0 > b.x1 || ob.y0 > b.y1) continue;
            for (size_t k = 0; k + 1 < n; ++k) {
                const VPt& a = s.pts[k]; const VPt& c = s.pts[k + 1];
                for (size_t m = 0; m + 1 < o.pts.size(); ++m) {
                    if (j == (size_t)i && (m + 1 >= k && m <= k + 1)) continue;
                    float t, u;
                    if (!segX(a, c, o.pts[m], o.pts[m + 1], t, u)) continue;
                    float pu = k + t;
                    if (pu < hitU - 1e-3f) lo = std::max(lo, pu);
                    else if (pu > hitU + 1e-3f) hi = std::min(hi, pu);
                }
            }
        }
        VStroke s0 = s;
        vs.erase(vs.begin() + i);
        int ins = i;
        if (lo > 0) { VStroke a = part(s0, 0, lo); if (lengthOf(a) > .75f) vs.insert(vs.begin() + ins++, std::move(a)); }
        if (hi < n - 1) { VStroke c = part(s0, hi, (float)(n - 1)); if (lengthOf(c) > .75f) vs.insert(vs.begin() + ins, std::move(c)); }
    }
    if (changed) vecRedraw(L, clampR(area));
}

void Canvas::vecFlip(bool horiz) {
    Layer& L = active();
    std::vector<VStroke> before = L.vs;
    for (auto& s : L.vs) for (auto& p : s.pts) { if (horiz) p.x = w - p.x; else p.y = h - p.y; }
    vecRedrawAll(L);
    vecCommit(L, std::move(before), FRect{}, "Отразить слой");
    touched();
}

void Canvas::vecClear() {   // с выделением — только линии, задевающие выделенное
    Layer& L = active();
    std::vector<VStroke> before = L.vs;
    FRect area;
    if (sel.empty()) L.vs.clear();
    else {
        std::vector<VStroke> keep;
        for (auto& s : L.vs) {
            bool in = false;
            for (auto& p : s.pts) {
                int px = (int)p.x, py = (int)p.y;
                if (px >= 0 && py >= 0 && px < w && py < h && sel[size_t(py) * w + px] > 127) { in = true; break; }
            }
            if (in) { FRect b = vecBox(s); area.add(b.x0, b.y0, b.x1, b.y1); }
            else keep.push_back(s);
        }
        if (!area.set) return;
        L.vs.swap(keep);
    }
    if (area.set) vecRedraw(L, clampR(area)); else vecRedrawAll(L);
    vecCommit(L, std::move(before), area, "Очистить слой");
    touched();
}
