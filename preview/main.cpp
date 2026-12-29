// The store without the game.
//   modstore_preview [--mods <folder>] [--size 1920x1080] [--lang en|pt] [--offline yes]
//   modstore_preview --over 1280x720     over a window that stands in for the game's, then closes by itself: a check of the focus
//   modstore_preview --install 1/4 --under 3000000     installs a quarter of the mods below a size, then removes them: a check of the list
//   modstore_preview --ways 1/8 --mods <empty folder>     mods put in for ViceHook and changed to VISE, against those put in for VISE
//   modstore_preview --shot <file.bmp> [--keys "down down enter"]     draws once into a picture, then ends
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "core/log.h"
#include "core/paths.h"
#include "core/files.h"
#include "core/hash.h"
#include "core/jobs.h"
#include "core/port.h"
#include "core/settings.h"
#include "core/strings.h"
#include "core/text.h"
#include "net/http.h"
#include "screens/store.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/list.h"
#include "store/pictures.h"
#include "store/self.h"
#include "store/vise_home.h"
#include "ui/ui.h"
#include "ui/window.h"

using namespace ms;

namespace {
bool save(const std::wstring& file, const ui::Canvas& c) {
    BITMAPFILEHEADER head{0x4D42, 0, 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
    BITMAPINFOHEADER info{sizeof info, c.pixelWidth(), -c.pixelHeight(), 1, 32, BI_RGB};
    const size_t bytes = static_cast<size_t>(c.pixelWidth()) * c.pixelHeight() * 4;
    head.bfSize = static_cast<DWORD>(head.bfOffBits + bytes);
    FILE* f = _wfopen(file.c_str(), L"wb");
    if (!f) return false;
    fwrite(&head, sizeof head, 1, f);
    fwrite(&info, sizeof info, 1, f);
    fwrite(c.pixels(), 1, bytes, f);
    return fclose(f) == 0;
}

ui::Input step(const std::string& key) {
    ui::Input in;
    in.device = ui::Device::Pad;
    if (key == "up") in.move = ui::Move::Up;
    if (key == "down") in.move = ui::Move::Down;
    if (key == "left") in.move = ui::Move::Left;
    if (key == "right") in.move = ui::Move::Right;
    if (key == "enter") in.accept = true;
    if (key == "back") in.back = true;
    if (key == "next") in.nextTab = true;
    if (key == "previous") in.previousTab = true;
    if (key == "find") in.extra = true;
    if (key == "erase") { in.erase = true; in.typed = L"\b"; }
    if (key == "all") in.selectAll = true;
    if (key == "delete") in.typed = L"\x7F";
    if (key == "eraseheld") in.typed = L"\b";
    if (key.starts_with("type:")) in.typed = wide(key.substr(5));
    return in;
}

int shot(const std::wstring& file, int w, int h, const std::string& keys, int waitMs) {
    ui::Canvas canvas;
    if (!canvas.start() || !canvas.resize(w, h)) return 1;
    ui::Ui ui(canvas);
    store::Screens* screens = store::makeScreens();
    store::pictures::open(nullptr);
    store::list::open(nullptr);
    store::self::open(nullptr);
    LARGE_INTEGER rate, from, to;
    QueryPerformanceFrequency(&rate);
    double worst = 0, last = 0;
    bool stay = true;
    const auto frame = [&](const ui::Input& in) {
        QueryPerformanceCounter(&from);
        canvas.begin();
        ui.begin(in);
        stay = store::draw(*screens, ui) && stay;
        ui.end();
        canvas.end();
        QueryPerformanceCounter(&to);
        last = (to.QuadPart - from.QuadPart) * 1000.0 / rate.QuadPart;
        if (last > worst) worst = last;
    };
    const auto settle = [&](int ms) {
        ui::Input idle;
        idle.device = ui::Device::Pad;
        const ULONGLONG until = GetTickCount64() + ms;
        do { frame(idle); if (GetTickCount64() < until) Sleep(30); } while (GetTickCount64() < until || ui.again());
    };
    settle(waitMs);
    worst = 0;
    std::string key;
    for (const char ch : keys + " ") {
        if (ch != ' ') { key += ch == '_' ? ' ' : ch; continue; }
        if (key.empty()) continue;
        if (key.starts_with("wait:")) settle(atoi(key.c_str() + 5));
        else { frame(step(key)); settle(60); }
        key.clear();
    }
    printf("%dx%d: last drawing %.1f ms, slowest %.1f ms, %s\n", w, h, last, worst, stay ? "open" : "closed");
    store::freeScreens(screens);
    store::installer::finish(600000);
    return save(file, canvas) ? 0 : 1;
}
// Installs every mod of one part of the list for real, into --mods, and removes them all again.
int installAll(int part, int parts, uint64_t under, const std::string& only) {
    if (!store::library::now()->mods.empty()) { printf("this folder already has mods; use an empty one\n"); return 1; }
    store::list::open(nullptr);
    for (int i = 0; i < 600 && (store::list::now().loading || !store::list::now().mods); i++) Sleep(50);
    const auto list = store::list::now().mods;
    if (!list) return 1;
    int good = 0, bad = 0, n = 0;
    std::vector<std::string> done;
    for (const store::Mod& m : list->mods) {
        const bool scripts = std::any_of(m.needs.begin(), m.needs.end(), [](const store::Need& need) { return need.id == "viceluau"; });
        if ((only == "vise" && (!m.vise || scripts)) || (only == "scripts" && !scripts) || m.newest().size >= under || n++ % parts != part || store::installer::outline(*list, m).size >= 4 * under) continue;
        store::installer::install(*list, m);
        store::installer::finish(120000);
        const store::installer::Progress p = store::installer::of(m.id);
        if (store::library::now()->find(m.id)) { good++; done.push_back(m.id); continue; }
        bad++;
        printf("%s: %s", m.id.c_str(), p.error.c_str());
        for (const std::string& f : p.files) printf(" [%s]", f.c_str());
        printf("\n");
        store::installer::cancel(m.id);
    }
    // Off and on again: nothing of a mod may be left where something loads it, and all of it has to come back.
    for (const std::string& id : done) {
        const store::Installed is = *store::library::now()->find(id);
        const auto there = [&] { return std::count_if(is.files.begin(), is.files.end(), [](const store::PlacedFile& f) { return std::filesystem::exists(store::library::where(f.path)); }); };
        const auto before = there();
        const store::library::Result off = store::library::enable({id}, false);
        const auto left = there();
        const store::library::Result on = store::library::enable({id}, true);
        const bool quiet = left < before || !off.ok;
        if (!off.ok) printf("%s: not turned off: %s\n", id.c_str(), off.error.c_str());
        if (!quiet || !on.ok || there() != before) { bad++; printf("%s: %zu files, %lld with it on, %lld off, %lld on again\n", id.c_str(), is.files.size(), (long long)before, (long long)left, (long long)there()); }
    }
    while (!store::library::now()->mods.empty()) {
        const std::string id = store::library::now()->mods.back().id;
        if (!store::library::remove(id).ok) { printf("%s can't be removed\n", id.c_str()); return 1; }
    }
    int left = 0;
    for (const auto& f : std::filesystem::recursive_directory_iterator(paths::mods()))
        if (f.path().wstring().find(L"ModStore") == std::wstring::npos) { left++; printf("left: %s\n", narrow(f.path().filename().wstring()).c_str()); }
    printf("%d installed, %d not, %d files left after removing them\n", good, bad, left);
    return bad || left;
}
// A quarter of the list, say, put in for ViceHook and changed to VISE, against the same mods put in for VISE right away: both
// must come to the same files. Then back again, and all of it out.
int bothWays(const std::filesystem::path& root, int part, int parts, uint64_t under, const std::string& chosen) {
    using namespace store;
    namespace fs = std::filesystem;
    std::shared_ptr<const Catalogue> list;
    int bad = 0;
    const auto say = [&](const std::string& what) { bad++; printf("%s\n", what.c_str()); };
    const auto world = [&](const wchar_t* name) {
        fs::create_directories(root / name / L"mods");
        paths::initTo(root / name / L"mods");
        vise::look();
        library::start();
    };
    using Tree = std::map<std::string, std::string>;
    const auto tree = [&](const wchar_t* name) {
        Tree out;
        for (const auto& f : fs::recursive_directory_iterator(root / name)) {
            const std::string at = narrow(f.path().lexically_relative(root / name).generic_wstring());
            if (!f.is_directory() && !at.starts_with("mods/ModStore")) out[at] = hash::sha256(f.path());
        }
        return out;
    };
    const auto compare = [&](const char* what, const Tree& a, const Tree& b) {
        for (const auto& [f, sum] : a) if (!b.contains(f)) say(std::string(what) + ": only in the first: " + f); else if (b.at(f) != sum) say(std::string(what) + ": not the same: " + f);
        for (const auto& [f, sum] : b) if (!a.contains(f)) say(std::string(what) + ": only in the second: " + f);
    };
    const auto put = [&](const Mod& m, const Catalogue& in, Base base) {
        installer::install(in, m, {.anyway = true, .base = base});
        installer::finish(400000);
        const installer::Progress p = installer::of(m.id);
        if (library::now()->find(m.id)) return true;
        printf("%s on %s: %s\n", m.id.c_str(), in.vise ? "VISE" : "ViceHook", p.error.c_str());
        installer::cancel(m.id);
        return false;
    };
    world(L"a");
    list::open(nullptr);
    for (int i = 0; i < 600 && (list::now().loading || !list::now().mods); i++) Sleep(50);
    list = list::now().mods;
    if (!list) return 1;
    const auto hook = side(*list, false), vise = side(*list, true);
    std::vector<std::string> all, only;
    int n = 0;
    for (const Mod& m : hook->mods) {
        if (m.hidden || isPart(m.id) || m.newest().size >= under || (!chosen.empty() && (" " + chosen + " ").find(" " + m.id + " ") == std::string::npos) || n++ % parts != part) continue;
        const Mod* there = vise->find(m.id);
        if (m.elsewhere) continue;
        if (put(m, *hook, base() == Base::None ? Base::ViceHook : Base::None)) (there && !there->elsewhere ? all : only).push_back(m.id);
    }
    for (const Installed& m : library::now()->mods) if (m.disabled) say(m.id + " is off after installing it");
    const Tree before = tree(L"a");
    const auto use = [&](Base to) {
        installer::use(*side(*list, to == Base::Vise));
        installer::finish(400000);
        if (base() != to) { say("the change failed: " + installer::of(idOf(to)).error); installer::cancel(idOf(to)); }
    };
    const ULONGLONG began = GetTickCount64();
    use(Base::Vise);
    const ULONGLONG took = GetTickCount64() - began;
    Tree changed = tree(L"a");
    int asleep = 0;
    for (const Installed& m : library::now()->mods) {
        asleep += m.disabled;
        const bool hooks = std::any_of(m.files.begin(), m.files.end(), [](const PlacedFile& f) { return f.path.ends_with("ViceHook.dll"); });   // it can't be next to VISE
        if (m.disabled && !hooks && !isPart(m.id) && std::find(only.begin(), only.end(), m.id) == only.end()) say(m.id + " sleeps, but VISE runs it");
        if (!m.disabled) continue;
        for (const PlacedFile& f : m.files) changed.erase(vise::isHome(f.path) ? vise::shown(library::fileNow(m, f)) : "mods/" + library::fileNow(m, f));
    }
    world(L"b");
    for (const std::string& id : all) put(*vise->find(id), *vise, base() == Base::None ? Base::Vise : Base::None);
    compare("changed to VISE, and put in for VISE", changed, tree(L"b"));
    paths::initTo(root / L"a" / L"mods");
    vise::look();
    library::start();
    use(Base::ViceHook);
    Tree back = tree(L"a");
    if (const Installed* v = library::now()->find("vise")) for (const PlacedFile& f : v->files) back.erase(vise::shown(library::fileNow(*v, f)));
    compare("before, and there and back", before, back);
    for (const wchar_t* w : {L"a", L"b"}) {
        paths::initTo(root / w / L"mods");
        vise::look();
        library::start();
        while (!library::now()->mods.empty()) if (const std::string id = library::now()->mods.back().id; !library::remove(id).ok) { say(id + " can't be removed"); break; }
        for (const auto& [f, sum] : tree(w)) say("left: " + f);
    }
    printf("%zu mods both ways, %zu only for ViceHook, %d asleep on VISE, the change took %llu ms, %d problems\n", all.size(), only.size(), asleep, took, bad);
    return bad != 0;
}
// The window's life as in the game: opened over another window of this process, closed with Esc.
int over(int w, int h, bool bars) {
    static HWND game, black;   // the black one is as the ports have it when the picture has another shape than the screen
    static bool wantsBlack;
    wantsBlack = bars;
    static HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    static SIZE size;
    size = {w, h};
    HANDLE thread = CreateThread(nullptr, 0, [](void*) -> DWORD {
        WNDCLASSW c{};
        c.lpfnWndProc = DefWindowProcW;
        c.lpszClassName = L"StandIn";
        RegisterClassW(&c);
        game = CreateWindowW(L"StandIn", L"Stand-in", WS_POPUP | WS_VISIBLE, 100, 100, size.cx, size.cy, nullptr, nullptr, nullptr, nullptr);
        if (wantsBlack) {
            c.lpszClassName = L"StandInBars";
            c.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            RegisterClassW(&c);
            black = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"StandInBars", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
            SetWindowPos(black, game, 40, 100, size.cx + 120, size.cy, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        SetForegroundWindow(game);
        SetEvent(ready);
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
        return 0;
    }, nullptr, 0, nullptr);
    WaitForSingleObject(ready, 5000);
    Sleep(200);
    const bool hadFocus = GetForegroundWindow() == game;
    const bool found = ui::gameWindow() == game;
    static int ticks;
    static bool covered, focused;
    static ULONGLONG began;
    began = GetTickCount64();
    store::run(ui::gameWindow(), [] {
        ticks++;
        const HWND store = FindWindowW(L"ModStoreWindow", nullptr);
        if (GetTickCount64() - began < 700 || !store) return;
        RECT a, b;
        GetWindowRect(store, &a);
        GetWindowRect(black ? black : game, &b);
        covered = EqualRect(&a, &b) && IsWindowVisible(store);
        focused = GetForegroundWindow() == store;
        SetForegroundWindow(store);   // as a click in it does
        PostMessageW(store, WM_KEYDOWN, VK_ESCAPE, 0);
    });
    Sleep(200);
    const bool back = GetForegroundWindow() == game, gone = !FindWindowW(L"ModStoreWindow", nullptr);
    const POINT middle{100 + size.cx / 2, 100 + size.cy / 2};
    const bool seen = WindowFromPoint(middle) == game;
    printf("the game is seen %d, ", seen);
    printf("found the window %d, had focus %d, covered it %d, took focus %d, closed %d, gave focus back %d, %d ticks\n", found, hadFocus, covered, focused, gone, back, ticks);
    PostThreadMessageW(GetThreadId(thread), WM_QUIT, 0, 0);
    WaitForSingleObject(thread, 2000);
    return found && covered && gone && seen ? 0 : 1;
}
}  // namespace

int wmain(int count, wchar_t** args) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::filesystem::path mods = std::filesystem::temp_directory_path() / L"modstore-preview";
    std::wstring picture, beside;
    std::string keys;
    int w = 1920, h = 1080, waitMs = 0, part = 0, parts = 0;
    bool ways = false;
    uint64_t under = 3000000;
    bool stand = false, bars = false;
    std::string only;   // of the mods to install: those made for VISE, or those with scripts for it
    Lang language = systemLang();
    port::pretend("vodka.exe");
    for (int i = 1; i + 1 < count; i += 2) {
        const std::wstring name = args[i], value = args[i + 1];
        if (name == L"--mods") mods = value;
        if (name == L"--beside") beside = value;   // the folder of the port's program, when mods isn't in it
        if (name == L"--size") swscanf(value.c_str(), L"%dx%d", &w, &h);
        if (name == L"--over") stand = swscanf(value.c_str(), L"%dx%d", &w, &h) == 2;
        if (name == L"--bars") bars = value == L"1";
        if (name == L"--lang") language = value == L"pt" ? Lang::Portuguese : Lang::English;
        if (name == L"--shot") picture = value;
        if (name == L"--keys") keys = narrow(value);
        if (name == L"--offline") net::pretendOffline(value == L"yes");
        if (name == L"--install") swscanf(value.c_str(), L"%d/%d", &part, &parts);
        if (name == L"--ways") ways = swscanf(value.c_str(), L"%d/%d", &part, &parts) == 2;
        if (name == L"--only") only = narrow(value);
        if (name == L"--under") under = _wcstoui64(value.c_str(), nullptr, 10);
        if (name == L"--load") LoadLibraryW((mods / value).c_str());   // a stand-in for ViceHook in that folder: give --mods first
        if (name == L"--port") port::pretend(narrow(value));
        if (name == L"--vise") store::vise::pretend(value == L"yes");
        if (name == L"--self") {   // a release in a folder, instead of the one on the internet: update.json, its .sig, ModStore.dll and key.txt
            const std::filesystem::path from = value;
            store::self::pretend({files::read(from / L"key.txt").value_or(""), "0.0.1", [from](const net::Request& r, std::string& body) {
                net::Reply reply;
                const auto data = files::read(from / r.url.substr(r.url.rfind('/') + 1));
                body = data.value_or("");
                reply.status = data ? 200 : 404;
                if (!data) reply.error = "status 404";
                return reply;
            }});
        }
        if (name == L"--wait") waitMs = _wtoi(value.c_str());
    }
    paths::initTo(mods, beside);
    openLog();
    settings::load();
    store::self::begin(paths::dll());
    store::library::start();
    setLang(language);
    if (ways) return bothWays(mods, part, parts, under, only);
    if (parts > 0) return installAll(part, parts, under, only);
    if (!picture.empty()) {
        const int result = shot(picture, w, h, keys, waitMs);
        jobs::forget();
        while (!jobs::idle()) Sleep(10);   // what is still being fetched uses things that go away with the program
        return result;
    }
    if (stand) return over(w, h, bars);
    store::run(nullptr, nullptr, w, h);
    return 0;
}
