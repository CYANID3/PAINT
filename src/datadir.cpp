// Где живут данные Molbert и как они туда попадают.
//
// После установки всё лежит рядом с exe:
//   Molbert.exe
//   settings.ini          — настройки, кисти (их параметры), клавиши
//   Brushes/              — сюда можно класть файлы кистей (.abr, .molbrush): при запуске они добавятся сами
//   Brushes/Shapes/       — формы и штампы кистей (PNG)
//   Brushes/Imported/     — уже добавленные файлы кистей (чтобы не добавлять дважды)
//   Brushes/Patterns/     — узоры текстур кистей (картинки; узоры из наборов Krita кладутся сюда)
//   Palettes/             — палитры (.gpl), по файлу на палитру; можно класть и свои .gpl / .ase
//   Autosave/             — автосохранение, восстановление после сбоя, референс из буфера
//
// Раньше всё лежало в %APPDATA%\Molbert\Molbert — при установке оно переносится сюда.
#include "app.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <set>
#include <map>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

void importAbr(const std::string& path);
void loadBrushes(const std::string& path);

static bool exists(const std::string& p) { SDL_PathInfo i; return SDL_GetPathInfo(p.c_str(), &i); }
static bool isDir(const std::string& p) { SDL_PathInfo i; return SDL_GetPathInfo(p.c_str(), &i) && i.type == SDL_PATHTYPE_DIRECTORY; }
static Sint64 fileSize(const std::string& p) { SDL_PathInfo i; return SDL_GetPathInfo(p.c_str(), &i) ? (Sint64)i.size : -1; }
static std::string slash(std::string d) {
    if (!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
    return d;
}
static std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
static bool endsWith(const std::string& s, const char* e) { std::string l = lower(s); size_t n = std::strlen(e); return l.size() >= n && l.compare(l.size() - n, n, e) == 0; }

static std::vector<std::string> listDir(const std::string& dir) {   // имена файлов (без папок)
    std::vector<std::string> v;
    int n = 0;
    char** g = SDL_GlobDirectory(dir.c_str(), nullptr, 0, &n);
    for (int i = 0; g && i < n; ++i) {   // SDL_GlobDirectory заходит и во вложенные папки — их файлы пропускаем
        std::string f = g[i];
        if (f.find('/') != std::string::npos || f.find('\\') != std::string::npos) continue;
        if (!isDir(slash(dir) + f)) v.push_back(f);
    }
    SDL_free(g);
    std::sort(v.begin(), v.end());
    return v;
}

static void setRoot(const std::string& root) {
    app.prefDir = slash(root);
    app.brushDir = app.prefDir + "Brushes/";
    app.shapeDir = app.brushDir + "Shapes/";
    app.palDir = app.prefDir + "Palettes/";
    app.autoDir = app.prefDir + "Autosave/";
    for (auto* d : {&app.prefDir, &app.brushDir, &app.shapeDir, &app.palDir, &app.autoDir}) SDL_CreateDirectory(d->c_str());
    SDL_CreateDirectory((app.brushDir + "Imported/").c_str());
}

// Копия с проверкой размера; исходник удаляется, только если копия на месте.
static bool moveFile(const std::string& from, const std::string& to) {
    if (from == to) return true;
    Sint64 sz = fileSize(from);
    if (sz < 0) return false;
    if (exists(to) && fileSize(to) == sz) { SDL_RemovePath(from.c_str()); return true; }   // уже перенесено раньше
    if (!SDL_CopyFile(from.c_str(), to.c_str()) || fileSize(to) != sz) { SDL_RemovePath(to.c_str()); return false; }
    SDL_RemovePath(from.c_str());
    return true;
}

// Прежняя раскладка (всё в одной папке) → новая. old может совпадать с новым корнем.
static int migrateLegacy(const std::string& oldDir) {
    if (oldDir.empty() || !isDir(oldDir)) return 0;
    int moved = 0, failed = 0;
    for (auto& f : listDir(oldDir)) {
        std::string src = slash(oldDir) + f, dst;
        if (f == "settings.ini") dst = app.prefDir + f;
        else if (f == "reference.png" || f.rfind("autosave.", 0) == 0 || f.rfind("recovered.", 0) == 0) dst = app.autoDir + f;
        else if (endsWith(f, ".png")) dst = app.shapeDir + f;   // формы и штампы кистей
        else if (endsWith(f, ".molbrush") || endsWith(f, ".abr")) dst = app.brushDir + "Imported/" + f;
        else continue;   // чужое не трогаем
        if (slash(oldDir) == app.prefDir && f == "settings.ini") continue;
        if (moveFile(src, dst)) ++moved; else ++failed;
    }
    if (failed == 0 && slash(oldDir) != app.prefDir && listDir(oldDir).empty()) {   // всё переехало — убираем пустую старую папку
        SDL_RemovePath(oldDir.c_str());
        std::string parent = oldDir;
        while (!parent.empty() && (parent.back() == '/' || parent.back() == '\\')) parent.pop_back();
        size_t s = parent.find_last_of("/\\");
        if (s != std::string::npos) { parent = parent.substr(0, s); if (lower(parent).find("molbert") != std::string::npos && listDir(parent).empty()) SDL_RemovePath(parent.c_str()); }
    }
    return moved;
}

static std::string legacyPath() {
    char* pref = SDL_GetPrefPath("Molbert", "Molbert");
    std::string p = pref ? pref : "";
    SDL_free(pref);
    return p;
}

bool hasLegacyData() { return !app.legacyDir.empty() && slash(app.legacyDir) != app.prefDir && exists(slash(app.legacyDir) + "settings.ini"); }

void resolveDataDir() {
    const char* base = SDL_GetBasePath();
    app.exeDir = base ? slash(base) : "";
    const char* forced = getenv("MOLBERT_DATA");   // для проверки: свой корень данных
    const char* legacyEnv = getenv("MOLBERT_LEGACY");
    app.legacyDir = legacyEnv ? legacyEnv : legacyPath();
    if (forced) { setRoot(forced); migrateLegacy(app.legacyDir); return; }
    bool portable = !app.exeDir.empty() && (exists(app.exeDir + "settings.ini") || isDir(app.exeDir + "Brushes"));
    if (portable) { setRoot(app.exeDir); return; }
#ifdef _WIN32
    bool ask = true;
#else
    bool ask = getenv("MOLBERT_FORCE_INSTALL") != nullptr;
#endif
    if (ask) {   // первый запуск скачанного exe: пока окно установки открыто, работаем по-старому
        app.needInstall = true;
        setRoot(app.legacyDir);
        migrateLegacy(app.legacyDir);
        return;
    }
    setRoot(app.legacyDir);   // Linux, macOS: обычная папка настроек, раскладка — новая
    migrateLegacy(app.legacyDir);
}

std::string defaultInstallDir() {
#ifdef _WIN32
    wchar_t* p = nullptr;
    std::string r;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_UserProgramFiles, 0, nullptr, &p)) && p) {
        char u8[MAX_PATH * 4];
        WideCharToMultiByte(CP_UTF8, 0, p, -1, u8, sizeof u8, nullptr, nullptr);
        r = std::string(u8) + "\\Molbert";
    }
    CoTaskMemFree(p);
    if (!r.empty()) return r;
#endif
    const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    return std::string(home ? home : "") + "Molbert";
}

#ifdef _WIN32
static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    for (auto& c : w) if (c == L'/') c = L'\\';
    return w;
}
static bool makeShortcut(const std::wstring& lnk, const std::wstring& target, const std::wstring& workDir) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&sl))) return false;
    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(workDir.c_str());
    sl->SetIconLocation(target.c_str(), 0);
    sl->SetDescription(L"Molbert — рисование");
    IPersistFile* pf = nullptr;
    bool ok = SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf)) && SUCCEEDED(pf->Save(lnk.c_str(), TRUE));
    if (pf) pf->Release();
    sl->Release();
    return ok;
}
static std::wstring knownFolder(REFKNOWNFOLDERID id) {
    wchar_t* p = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) r = p;
    CoTaskMemFree(p);
    return r;
}
static std::string curExePath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    char u8[MAX_PATH * 8];
    WideCharToMultiByte(CP_UTF8, 0, buf, (int)n, u8, sizeof u8, nullptr, nullptr);
    u8[std::min<size_t>(sizeof u8 - 1, (size_t)WideCharToMultiByte(CP_UTF8, 0, buf, (int)n, nullptr, 0, nullptr, nullptr))] = 0;
    return u8;
}
#endif

// Установка: папка, копия exe, папки, перенос старых данных, ярлыки, запуск оттуда.
bool installTo(const std::string& dirIn, bool desktop, bool startMenu, bool move, std::string& err) {
    std::string dir = slash(dirIn);
    if (dirIn.empty()) { err = "Выберите папку"; return false; }
    if (!SDL_CreateDirectory(dir.c_str()) && !isDir(dir)) { err = "Не удалось создать папку — выберите другую (например, на диске D:)"; return false; }
    {   // можно ли туда писать
        std::string probe = dir + ".molbert_probe";
        if (!SDL_SaveFile(probe.c_str(), "1", 1)) { err = "В эту папку нельзя записывать — выберите другую"; return false; }
        SDL_RemovePath(probe.c_str());
    }
    std::string oldRoot = app.prefDir;
    setRoot(dir);
    migrateLegacy(oldRoot);
    if (slash(app.legacyDir) != slash(oldRoot)) migrateLegacy(app.legacyDir);
    saveSettingsNow();   // settings.ini рядом с exe — по нему программа узнаёт, что установлена
    app.needInstall = false;
#ifdef _WIN32
    std::string self = curExePath();
    std::string target = dir + "Molbert.exe";
    bool same = lower(wide(self).size() ? self : "") == lower(target) || slash(app.exeDir) == dir;
    if (!same) {
        if (!SDL_CopyFile(self.c_str(), target.c_str())) { err = "Не удалось скопировать Molbert.exe в эту папку"; return false; }
    } else target = self;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring wt = wide(target), wd = wide(dir);
    if (desktop) { std::wstring d = knownFolder(FOLDERID_Desktop); if (!d.empty()) makeShortcut(d + L"\\Molbert.lnk", wt, wd); }
    if (startMenu) { std::wstring d = knownFolder(FOLDERID_Programs); if (!d.empty()) makeShortcut(d + L"\\Molbert.lnk", wt, wd); }
    if (!same) {
        STARTUPINFOW si{}; si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + wt + L"\"";
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, wd.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
        if (move) {   // «переносим» exe: старый файл удалится, как только эта копия закроется
            std::wstring del = L"cmd.exe /c ping 127.0.0.1 -n 4 >nul & del /f /q \"" + wide(self) + L"\"";
            STARTUPINFOW s2{}; s2.cb = sizeof s2;
            PROCESS_INFORMATION p2{};
            if (CreateProcessW(nullptr, del.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &s2, &p2)) { CloseHandle(p2.hThread); CloseHandle(p2.hProcess); }
        }
        return true;   // эта копия закрывается, работает установленная
    }
#else
    (void)desktop; (void)startMenu; (void)move;
#endif
    return false;
}

// «Без установки»: данные — рядом с этим exe.
void usePortableHere() {
    std::string oldRoot = app.prefDir;
    setRoot(app.exeDir);
    migrateLegacy(oldRoot);
    saveSettingsNow();
    app.needInstall = false;
}

// Папка Brushes: положили файлы кистей — добавляем и убираем в Imported, чтобы не добавлять второй раз.
int scanBrushInbox() {
    if (app.brushDir.empty()) return 0;
    int n = 0;
    {   // папки с картинками (например, brushtex из SAI): каждая — набор кистей, потом уезжает в Imported
        int cnt = 0;
        char** g = SDL_GlobDirectory(app.brushDir.c_str(), nullptr, 0, &cnt);
        std::vector<std::string> dirs;
        for (int i = 0; g && i < cnt; ++i) {
            std::string f = g[i];
            if (f.find('/') != std::string::npos || f.find('\\') != std::string::npos || f == "Shapes" || f == "Imported" || f == "Patterns") continue;
            if (isDir(app.brushDir + f)) dirs.push_back(f);
        }
        SDL_free(g);
        for (auto& dname : dirs) {
            std::string err;
            int got = importBrushFolder(app.brushDir + dname, err);
            n += got;
            std::string dst = app.brushDir + "Imported/" + dname;
            if (got && !exists(dst)) SDL_RenamePath((app.brushDir + dname).c_str(), dst.c_str());
        }
    }
    for (auto& f : listDir(app.brushDir)) {
        std::string p = app.brushDir + f;
        size_t before = app.brushes.size();
        if (endsWith(f, ".abr")) importAbr(p);
        else if (endsWith(f, ".molbrush")) loadBrushes(p);
        else if (isBrushFile(f)) { std::string err; importBrushFile(p, err); }
        else continue;
        n += (int)(app.brushes.size() - before);
        std::string dst = app.brushDir + "Imported/" + f;
        if (exists(dst)) SDL_RemovePath(dst.c_str());
        moveFile(p, dst);
    }
    return n;
}

// ---------------------------------------------------------------- палитры — файлами в Palettes
static std::string safeName(const std::string& n) {
    std::string o;
    for (char c : n) o += (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') ? '_' : c;
    while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
    return o.empty() ? "Палитра" : o;
}
static std::set<std::string> g_palFiles;   // файлы, которые мы сами пишем (лишние после удаления палитры — убираем)
static std::map<std::string, std::vector<std::array<float, 3>>> g_palSaved;   // что уже лежит в файле — пишем только изменённые

void savePalettesToFolder() {
    if (app.palDir.empty()) return;
    std::set<std::string> now;
    for (auto& pl : app.pals) {
        std::string f = safeName(pl.name) + ".gpl";
        if (now.count(f)) continue;
        now.insert(f);
        auto it = g_palSaved.find(f);
        if (it != g_palSaved.end() && it->second == pl.colors) continue;
        if (savePaletteGpl(app.palDir + f, pl)) g_palSaved[f] = pl.colors;
    }
    for (auto& f : g_palFiles) if (!now.count(f)) { SDL_RemovePath((app.palDir + f).c_str()); g_palSaved.erase(f); }   // палитру удалили или переименовали
    g_palFiles = now;
}

void loadPalettesFromFolder() {
    if (app.palDir.empty()) return;
    std::vector<Palette> got;
    auto files = listDir(app.palDir);
    auto have = [&](const std::string& n) { return std::any_of(got.begin(), got.end(), [&](const Palette& q) { return q.name == n; }); };
    for (int pass = 0; pass < 2; ++pass)   // сначала .gpl (их пишем мы), потом .ase — та же палитра дважды не появится
        for (auto& f : files) {
            if (!endsWith(f, pass == 0 ? ".gpl" : ".ase")) continue;
            Palette p; std::string err;
            if (loadPaletteFile(app.palDir + f, p, err)) {
                if (have(p.name)) continue;
                got.push_back(p);
                if (pass == 0) { g_palFiles.insert(f); if (safeName(p.name) + ".gpl" == f) g_palSaved[f] = p.colors; }
            } else if (pass == 0 && err == "В палитре нет цветов") {   // пустая палитра — тоже палитра
                p = Palette{}; p.name = f.substr(0, f.size() - 4);
                if (have(p.name)) continue;
                got.push_back(p); g_palFiles.insert(f);
            }
        }
    if (got.empty()) return;   // папка пуста — остаются палитры из settings.ini (старый формат), их запишем файлами
    std::sort(got.begin(), got.end(), [](const Palette& a, const Palette& b) { return a.name == "Мои цвета" ? b.name != "Мои цвета" : (b.name == "Мои цвета" ? false : a.name < b.name); });
    app.pals = got;
    app.palIdx = std::clamp(app.palIdx, 0, (int)app.pals.size() - 1);
}
