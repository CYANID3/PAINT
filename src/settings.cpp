#include "app.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>

std::vector<Brush> defaultBrushes() {
    std::vector<Brush> b(5);
    b[0].name = "Ручка";    b[0].size = 5;   b[0].op = 1;   b[0].flow = 1;   b[0].hard = .95f; b[0].sp = .06f; b[0].stab = 4; b[0].ps = true;  b[0].po = false;
    b[1].name = "Кисть";    b[1].size = 26;  b[1].op = .9f; b[1].flow = .35f; b[1].hard = .6f; b[1].sp = .08f; b[1].stab = 2; b[1].ps = true;  b[1].po = true;
    b[2].name = "Маркер";   b[2].size = 14;  b[2].op = .65f; b[2].flow = 1;  b[2].hard = .85f; b[2].sp = .05f; b[2].stab = 3; b[2].ps = true;  b[2].po = false;
    b[3].name = "Аэрограф"; b[3].size = 140; b[3].op = .5f; b[3].flow = .05f; b[3].hard = 0;   b[3].sp = .06f; b[3].stab = 0; b[3].ps = false; b[3].po = true;
    b[4].name = "Ластик";   b[4].size = 40;  b[4].op = 1;   b[4].flow = 1;   b[4].hard = .8f;  b[4].sp = .06f; b[4].stab = 0; b[4].ps = true;  b[4].po = false; b[4].erase = true;
    return b;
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
    app.recent = {{.11f, .11f, .13f}, {1, 1, 1}, {1, .35f, .21f}, {.18f, .44f, .93f}, {.95f, .76f, .31f}, {.23f, .62f, .36f}};
    size_t n = 0;
    char* data = (char*)SDL_LoadFile(path().c_str(), &n);
    if (!data) return;
    std::string all(data, n);
    SDL_free(data);
    std::vector<Brush> br;
    std::istringstream in(all);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        auto f = [&](float& x) { x = (float)std::atof(v.c_str()); };
        if (k == "brush") {
            auto p = split(v, '\t');
            if (p.size() < 10) continue;
            Brush b; b.name = p[0];
            b.size = (float)std::atof(p[1].c_str()); b.op = (float)std::atof(p[2].c_str()); b.flow = (float)std::atof(p[3].c_str());
            b.hard = (float)std::atof(p[4].c_str()); b.sp = (float)std::atof(p[5].c_str()); b.stab = std::atoi(p[6].c_str());
            b.ps = p[7] == "1"; b.po = p[8] == "1"; b.erase = p[9] == "1";
            if (p.size() > 10) b.tip = p[10];
            if (b.size < 1) b.size = 1; if (b.sp < .01f) b.sp = .01f;
            br.push_back(b);
        } else if (k == "cur") app.cur = std::atoi(v.c_str());
        else if (k == "prev") app.prev = std::atoi(v.c_str());
        else if (k == "color") std::sscanf(v.c_str(), "%f %f %f", &app.color[0], &app.color[1], &app.color[2]);
        else if (k == "recent") {
            app.recent.clear();
            for (auto& s : split(v, ';')) { std::array<float, 3> c{}; if (std::sscanf(s.c_str(), "%f %f %f", &c[0], &c[1], &c[2]) == 3) app.recent.push_back(c); }
        } else if (k == "curve") f(app.curve);
        else if (k == "dark") app.dark = v == "1";
        else if (k == "vsync") app.vsync = v == "1";
        else if (k == "newW") app.newW = std::atoi(v.c_str());
        else if (k == "newH") app.newH = std::atoi(v.c_str());
        else if (k.rfind("bind.", 0) == 0) app.binds[k.substr(5)] = v;
    }
    if (!br.empty()) app.brushes = br;
    if (app.cur < 0 || app.cur >= (int)app.brushes.size()) app.cur = 0;
    if (app.prev < 0 || app.prev >= (int)app.brushes.size() || app.brushes[app.prev].erase) app.prev = 0;
    if (app.curve < .2f || app.curve > 4.f) app.curve = 1;
}

void saveSettings() {
    std::string o;
    char buf[512];
    for (auto& b : app.brushes) {
        std::snprintf(buf, sizeof buf, "brush=%s\t%g\t%g\t%g\t%g\t%g\t%d\t%d\t%d\t%d\t%s\n", b.name.c_str(), b.size, b.op, b.flow, b.hard, b.sp,
                      b.stab, b.ps, b.po, b.erase, b.tip.c_str());
        o += buf;
    }
    std::snprintf(buf, sizeof buf, "cur=%d\nprev=%d\ncolor=%g %g %g\ncurve=%g\ndark=%d\nvsync=%d\nnewW=%d\nnewH=%d\n", app.cur, app.prev,
                  app.color[0], app.color[1], app.color[2], app.curve, app.dark, app.vsync, app.newW, app.newH);
    o += buf;
    o += "recent=";
    for (auto& c : app.recent) { std::snprintf(buf, sizeof buf, "%g %g %g;", c[0], c[1], c[2]); o += buf; }
    o += "\n";
    for (auto& [k, v] : app.binds) o += "bind." + k + "=" + v + "\n";
    SDL_SaveFile(path().c_str(), o.data(), o.size());
}
