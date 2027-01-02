#include "net/http.h"
#include "core/jobs.h"
#include <windows.h>
#include <filesystem>
#include <map>
#include "core/files.h"
#include "core/hash.h"
#include "core/paths.h"
#include "core/port.h"
#include "core/strings.h"
#include "core/text.h"
#include "core/zip.h"
#include "miniz/miniz.h"
#include "nlohmann/json.hpp"
#include "store/installer.h"
#include "store/library.h"
#include "store/plan.h"
#include "store/vise_home.h"
#include "test.h"

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;

namespace {
struct Mods {   // a mods folder of its own for each test
    fs::path root;
    Mods() {
        static int n;
        root = fs::temp_directory_path() / ("modstore-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++n)) / "mods";
        fs::create_directories(root);
        paths::initTo(root);
        library::start();
    }
    ~Mods() { test::removeAll(root.parent_path()); }
    void put(const char* place, std::string_view data) { files::write(root / place, data); }
    std::string get(const char* place) { return files::read(root / place).value_or("(none)"); }
    bool has(const char* place) { return fs::exists(root / place); }
};
using Content = std::vector<std::pair<std::string, std::string>>;

library::Result put(const Mods& m, const char* id, const char* version, const Content& content, bool replace = false, std::vector<std::string> keep = {}) {
    const fs::path from = m.root / "ModStore" / "staging" / id;
    Installed mod;
    mod.id = mod.name = id;
    mod.version = version;
    for (const auto& [path, data] : content) {
        files::write(from / wide(path), data);
        mod.files.push_back({path, hash::sha256(std::string_view(data)), data.size()});
    }
    return library::place(mod, {from, keep, replace});
}

std::string zipOf(const Content& content) {
    mz_zip_archive z{};
    mz_zip_writer_init_heap(&z, 0, 0);
    for (const auto& [path, data] : content) mz_zip_writer_add_mem(&z, path.c_str(), data.data(), data.size(), 6);
    void* data = nullptr;
    size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&z, &data, &size);
    std::string out(static_cast<char*>(data), size);
    mz_free(data);
    mz_zip_writer_end(&z);
    return out;
}
std::string placed(const std::vector<Rule>& rules, const std::vector<std::string>& in) {   // "from>to from>to", or the word error
    std::vector<Zip::Entry> files;
    for (const std::string& f : in) files.push_back({f, 1, 0});
    std::vector<Placement> out;
    std::string error, all;
    if (!plan(rules, files, out, error)) return "error";
    for (const Placement& p : out) all += (all.empty() ? "" : " ") + files[p.file].path + ">" + p.to;
    return all;
}
}  // namespace

TEST("install rules mean what they mean in aVIary") {
    CHECK(placed({{"mods/**", ""}}, {"README.md", "mods/K/k.asi", "Mods/a.dll"}) == "mods/K/k.asi>K/k.asi Mods/a.dll>a.dll");
    CHECK(placed({{"dist/a.asi", ""}}, {"dist/A.asi"}) == "dist/A.asi>A.asi");
    CHECK(placed({{"a.dll", "sub/b.dll"}}, {"a.dll"}) == "a.dll>sub/b.dll");
    CHECK(placed({{"x/fonts/", "x/"}}, {"x/fonts/a.ttf", "x/fonts/b/c.ttf"}) == "x/fonts/a.ttf>x/a.ttf x/fonts/b/c.ttf>x/b/c.ttf");
    CHECK(placed({{"nope.dll", ""}}, {"a.dll"}) == "error");
    CHECK(placed({{"i.bat", ""}}, {"i.bat"}) == "error");
    CHECK(placed({{"**", ""}}, {"i.bat"}) == "error");
    CHECK(placed({{"**", ""}}, {"i.exe", "a.dll"}) == "a.dll>a.dll");
    CHECK(placed({{"a/x.dll", ""}, {"b/x.dll", ""}}, {"a/x.dll", "b/x.dll"}) == "error");
    CHECK(placed({{"a/x.dll", ""}, {"a/**", ""}}, {"a/x.dll"}) == "a/x.dll>x.dll");
    CHECK(placed({{"**", ""}}, {"../x.dll"}) == "error" && placed({{"**", ""}}, {"C:/x.dll"}) == "error" && placed({{"**", ""}}, {"/x.dll"}) == "error");
    CHECK(placed({{"**", ""}}, {"ModStore.dll"}) == "error" && placed({{"**", ""}}, {"modstore/installed.json"}) == "error");
    CHECK(matches("a/*.t?t", "A/b.txt") && !matches("a/*.txt", "a/b/c.txt") && matches("a/**/c.txt", "a/c.txt") && matches("a/**/c.txt", "a/x/y/c.txt"));
    CHECK(matches("*.{dll,asi}", "x.ASI") && !matches("*.{dll,asi}", "x.ini") && matches("[a-c]x", "bx") && !matches("[!a-c]x", "bx") && !matches("a/**", "a"));
}

TEST("zip files are read, and damaged ones are refused") {
    const Mods m;
    const std::string big(300000, 'x'), data = zipOf({{"a/", ""}, {"a/b.txt", big}, {"\xC3\xA7.ini", "1"}});
    files::write(m.root / "t.zip", data);
    std::string error;
    {
        Zip z;
        CHECK(Zip::looksLikeOne(m.root / "t.zip") && z.open(m.root / "t.zip", error) && z.files().size() == 2 && z.files()[1].path == "\xC3\xA7.ini");
        std::string got;
        CHECK(z.extract(z.files()[0], [&](const void* d, size_t n) { got.append(static_cast<const char*>(d), n); return true; }) && got == big);
    }
    std::string bad = data;
    bad[60] ^= 0x55;
    files::write(m.root / "t.zip", bad);
    {
        Zip z;
        CHECK(!z.open(m.root / "t.zip", error) || !z.extract(z.files()[0], [](const void*, size_t) { return true; }));
    }
    files::write(m.root / "t.zip", data.substr(0, data.size() / 2));
    Zip z;
    CHECK(!z.open(m.root / "t.zip", error));
    files::write(m.root / "bomb.zip", zipOf({{"b", std::string(100u << 20, '\0')}}));
    CHECK(!z.open(m.root / "bomb.zip", error));
}

TEST("a mod is installed, updated and removed; the player's settings stay") {
    Mods m;
    m.put("other.txt", "mine");
    CHECK(put(m, "a", "1", {{"A.dll", "one"}, {"A/set.ini", "x=1"}, {"A/data/d.bin", "d"}, {"A/same.json", "{}"}}).ok);
    CHECK(m.get("A.dll") == "one" && library::now()->find("a")->folders.size() == 2 && library::waits("a") && library::waiting() == 1);
    fs::rename(m.root / "A.dll", m.root / "A.dll.off");
    CHECK(!library::whole(*library::now()->find("a")));
    fs::rename(m.root / "A.dll.off", m.root / "A.dll");
    CHECK(library::whole(*library::now()->find("a")));
    library::start();   // the game was restarted
    CHECK(!library::waits("a") && library::now()->find("a")->files.size() == 4);
    m.put("A/set.ini", "x=5");
    m.put("A/own.save", "s");
    CHECK(put(m, "a", "2", {{"A.dll", "two"}, {"A/set.ini", "x=2"}, {"A/same.json", "[]"}}).ok);
    CHECK(m.get("A.dll") == "two" && m.get("A/set.ini") == "x=5" && m.get("A/same.json") == "[]" && !m.has("A/data") && library::waits("a"));
    CHECK(library::keptBy("a") == std::vector<std::string>{"A/set.ini"});
    CHECK(library::remove("a").ok && !m.has("A.dll") && !m.has("A/same.json") && m.get("A/set.ini") == "x=5" && m.get("A/own.save") == "s" && m.get("other.txt") == "mine");
    CHECK(library::waits("a") && library::now()->mods.empty());
    library::start();
    CHECK(library::waiting() == 0 && !m.has("ModStore/trash"));
}

TEST("taking over a mod that was put in by hand keeps its settings and a copy of the rest") {
    Mods m;
    m.put("A.dll", "by hand");
    m.put("A/a.ini", "volume=11");
    m.put("A/data.json", "old data");
    m.put("A/my.txt", "mine");
    const Content fresh = {{"A.dll", "one"}, {"A/a.ini", "volume=5"}, {"A/data.json", "new data"}, {"A/keep.dat", "x"}};
    library::Result r = put(m, "a", "1", fresh);
    CHECK(!r.ok && r.byHand == (std::vector<std::string>{"A.dll", "A/data.json"}) && m.get("A.dll") == "by hand");   // settings aren't asked about
    r = put(m, "a", "1", fresh, true);
    CHECK(r.ok && m.get("A.dll") == "one" && m.get("A/a.ini") == "volume=11" && m.get("A/data.json") == "new data" && m.get("A/my.txt") == "mine");
    size_t copies = 0;
    for (const auto& f : fs::recursive_directory_iterator(m.root / "ModStore" / "backup")) copies += f.is_regular_file();
    CHECK(copies == 2);
    CHECK(put(m, "a", "2", {{"A.dll", "two"}, {"A/a.ini", "volume=6"}, {"A/data.json", "new data"}}).ok && m.get("A/a.ini") == "volume=11");
    CHECK(library::remove("a").ok && !m.has("A.dll") && m.get("A/a.ini") == "volume=11" && m.get("A/my.txt") == "mine");
}

TEST("files put in by hand are never replaced without a yes, and a copy is kept") {
    Mods m;
    m.put("A.dll", "by hand");
    library::Result r = put(m, "a", "1", {{"A.dll", "store"}, {"B.dll", "b"}});
    CHECK(!r.ok && r.byHand == std::vector<std::string>{"A.dll"} && m.get("A.dll") == "by hand" && !m.has("B.dll") && library::now()->mods.empty());
    r = put(m, "a", "1", {{"A.dll", "store"}, {"B.dll", "b"}}, true);
    CHECK(r.ok && m.get("A.dll") == "store");
    int copies = 0;
    for (const auto& f : fs::recursive_directory_iterator(m.root / "ModStore" / "backup")) copies += f.path().filename() == "A.dll.old" && files::read(f.path()) == "by hand";
    CHECK(copies == 1);
    CHECK(put(m, "b", "1", {{"B.dll", "b"}}).ok);              // the same file: shared
    CHECK(!put(m, "c", "1", {{"b.DLL", "another"}}).ok);       // another one: refused
    CHECK(library::remove("a").ok && m.get("B.dll") == "b" && library::remove("b").ok && !m.has("B.dll"));
}

TEST("a change that can't be finished leaves everything as it was") {
    Mods m;
    CHECK(put(m, "a", "1", {{"A.dll", "one"}, {"Z.bin", "z1"}}).ok);
    const HANDLE held = CreateFileW((m.root / "Z.bin").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);
    const library::Result r = put(m, "a", "2", {{"A.dll", "two"}, {"Z.bin", "z2"}});
    CHECK(!r.ok && r.error.find("Z.bin") != std::string::npos && m.get("A.dll") == "one" && library::now()->find("a")->version == "1" && !m.has("ModStore/journal.json"));
    CHECK(library::remove("a").ok && !m.has("A.dll") && m.has("Z.bin"));   // it goes at the next start
    CloseHandle(held);
    library::start();
    CHECK(!m.has("Z.bin"));
}

TEST("a change cut short by a crash is undone at the next start") {
    Mods m;
    CHECK(put(m, "a", "1", {{"A.dll", "one"}}).ok);
    const auto full = [&](const char* p) { std::string s = narrow((m.root / p).make_preferred().wstring()), o; for (char c : s) { if (c == '\\') o += '\\'; o += c; } return o; };
    m.put("ModStore/trash/x/A.dll", "one");
    m.put("A.dll", "two");
    m.put("ModStore/journal.json", "{\"change\":\"x\",\"moves\":[[\"" + full("A.dll") + "\",\"" + full("ModStore/trash/x/A.dll") + "\"],[\"" + full("ModStore/staging/a/A.dll") + "\",\"" +
                                       full("A.dll") + "\"],[\"C:\\\\Windows\\\\nothing\",\"C:\\\\Windows\\\\win.ini\"]]}");
    library::start();
    CHECK(m.get("A.dll") == "one" && !m.has("ModStore/journal.json") && fs::exists("C:\\Windows\\win.ini"));
    m.put("ModStore/installed.json", "{broken");
    library::start();
    CHECK(library::now()->mods.empty() && m.get("A.dll") == "one" && m.has("ModStore/installed.json.damaged"));
}

TEST("a change never has the name of the last one, also when the game is started again within a second") {
    Mods m;
    const fs::path record = paths::data() / "installed.json";
    const auto last = [&] { return nlohmann::json::parse(files::read(record).value_or("")).value("last", ""); };
    CHECK(put(m, "a", "1", {{"A.dll", "1"}}).ok);
    for (int i = 0; i < 3; i++) {
        SYSTEMTIME t;
        do { Sleep(1); GetSystemTime(&t); } while (t.wMilliseconds > 200);   // what follows is over before the second is
        const std::string was = last();
        const size_t cut = was.rfind('-') + 1;
        const int next = std::stoi(was.substr(cut)) + 1;
        char now[40];
        snprintf(now, sizeof now, "%04d%02d%02d-%02d%02d%02d-", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        auto j = nlohmann::json::parse(files::read(record).value_or(""));
        j["last"] = now + std::to_string(next);   // the name the next one would have
        files::write(record, j.dump());
        library::start();
        CHECK(put(m, "a", std::to_string(i + 2).c_str(), {{"A.dll", std::to_string(i + 2)}}).ok && last().substr(last().rfind('-') + 1) == std::to_string(next + 1));
    }
}
TEST("a DLL the game has loaded can be updated and removed") {
    Mods m;
    wchar_t system[MAX_PATH];
    GetSystemDirectoryW(system, MAX_PATH);
    const std::string dll = files::read(fs::path(system) / "version.dll").value_or("");
    CHECK(put(m, "a", "1", {{"Loaded.dll", dll}, {"Loaded/x.txt", "x"}}).ok);
    const HMODULE loaded = LoadLibraryW((m.root / "Loaded.dll").c_str());
    CHECK(loaded && !DeleteFileW((m.root / "Loaded.dll").c_str()));   // Windows doesn't let it be deleted...
    CHECK(put(m, "a", "2", {{"Loaded.dll", "new"}}).ok && m.get("Loaded.dll") == "new");   // ...but it can move
    CHECK(library::remove("a").ok && !m.has("Loaded.dll") && !m.has("Loaded"));
    FreeLibrary(loaded);
    library::start();
    CHECK(!m.has("ModStore/trash"));
}

TEST("the newest version that any mod asks for counts, and one download is counted once") {
    Mods m;
    Catalogue l;
    const auto add = [&](const char* id, const char* version, const char* sum, std::vector<Need> needs) {
        Mod mod;
        mod.id = mod.name = id;
        mod.needs = std::move(needs);
        Version v;
        v.name = version;
        v.sha256 = sum;
        v.size = 10;
        v.rules = {{std::string(id) + ".asi", ""}};
        mod.versions.push_back(v);
        l.index.emplace(id, l.mods.size());
        l.mods.push_back(mod);
    };
    add("vicehook", "0.31.0", "same", {});
    add("viceluau", "0.31.0", "same", {{"vicehook", "0.31.0"}});
    add("script", "1.0", "one", {{"vicehook", "0.13.0"}, {"viceluau", ""}});
    add("plugin", "1.0", "two", {{"vicehook", "0.13.0"}});
    CHECK(installer::outline(l, *l.find("script")).size == 20);
    CHECK(put(m, "vicehook", "0.20.0", {{"ViceHook.dll", "1"}}).ok);
    CHECK(installer::outline(l, *l.find("script")).mods.size() == 3 && installer::outline(l, *l.find("plugin")).mods.size() == 1);
    {   // good enough for the plugin, but there is a newer one: a choice, and nobody is asked twice about one that comes anyway
        const installer::Outline p = installer::outline(l, *l.find("plugin")), s = installer::outline(l, *l.find("script"));
        CHECK(p.hookHas == "0.20.0" && p.hookNew == "0.31.0" && !p.hookByHand && p.hookSize == 10 && p.size == 10);
        CHECK(s.hookNew.empty() && installer::outline(l, *l.find("vicehook")).hookNew.empty());
        CHECK(put(m, "vicehook", "0.31.0", {{"ViceHook.dll", "2"}}).ok && installer::outline(l, *l.find("plugin")).hookNew.empty());
    }
    CHECK(library::remove("vicehook").ok);
    // By hand: the file says how new it is. One of Windows' own files stands in for it.
    wchar_t windows[MAX_PATH];
    GetWindowsDirectoryW(windows, MAX_PATH);
    fs::copy_file(fs::path(windows) / "System32" / "version.dll", m.root / "ViceHook.dll");   // 10.0 or 6.2
    installer::Outline o = installer::outline(l, *l.find("script"));
    CHECK(o.mods.size() == 2 && o.byHand.empty() && o.older.empty());
    l.mods[1].needs[0].least = "99.0";
    o = installer::outline(l, *l.find("script"));
    CHECK(o.mods.size() == 3 && o.older.size() == 1 && o.older[0].starts_with("vicehook "));
    m.put("ViceHook.dll", "no version");
    o = installer::outline(l, *l.find("script"));
    CHECK(o.byHand == std::vector<std::string>{"vicehook 99.0"} && o.older.empty() && o.mods.size() == 2);
}

TEST("what a mod needs comes first; what is there by hand is left alone") {
    Mods m;
    Catalogue l;
    const auto add = [&](const char* id, const char* version, const char* dll, std::vector<Need> needs, std::vector<std::string> conflicts = {}) {
        Mod mod;
        mod.id = mod.name = id;
        mod.needs = std::move(needs);
        mod.conflicts = std::move(conflicts);
        Version v;
        v.name = version;
        v.size = 10;
        v.rules = {{std::string("bin/") + dll, ""}};
        mod.versions.push_back(v);
        l.index.emplace(id, l.mods.size());
        l.mods.push_back(mod);
    };
    add("hook", "2.0", "Hook.dll", {});
    add("menu", "1.0", "Menu.asi", {{"hook", "1.5"}});
    add("cam", "1.0", "Cam.asi", {{"menu", ""}, {"hook", "2.0"}}, {"old"});
    add("old", "1.0", "Old.asi", {});
    const auto ids = [](const installer::Outline& o) { std::string s; for (const Mod* x : o.mods) s += x->id + " "; return s; };
    installer::Outline o = installer::outline(l, *l.find("cam"));
    CHECK(ids(o) == "hook menu cam " && o.size == 30 && o.byHand.empty() && o.conflicts.empty());
    m.put("hook.dll", "hand");
    o = installer::outline(l, *l.find("cam"));
    CHECK(ids(o) == "menu cam " && o.byHand == std::vector<std::string>{"hook 2.0"} && installer::isByHand(*l.find("hook")) && !installer::isByHand(*l.find("cam")));
    fs::remove(m.root / "hook.dll");
    CHECK(put(m, "hook", "1.0", {{"Hook.dll", "1"}}).ok && put(m, "old", "1.0", {{"Old.asi", "1"}}).ok);
    o = installer::outline(l, *l.find("cam"));
    CHECK(ids(o) == "hook menu cam " && o.conflicts == std::vector<std::string>{"old"});   // too old: it is updated along
    CHECK(put(m, "hook", "2.0", {{"Hook.dll", "2"}}).ok);
    CHECK(ids(installer::outline(l, *l.find("cam"))) == "menu cam ");
}

TEST("mods are disabled and enabled by the names of their files") {
    Mods m;
    m.put("Hand.asi", "h");   // the folder is read again: installing changes the library
    m.put("notes.txt", "n");
    m.put("ModStore.dll", "the store");
    CHECK(put(m, "a", "1", {{"A.dll", "one"}, {"A/extra.asi", "e"}, {"A/x.ini", "x"}}).ok);
    library::start();
    CHECK(library::byHand().size() == 1 && library::byHand()[0].file == "Hand.asi" && library::waiting() == 0);
    CHECK(library::enable({"a", "Hand.asi"}, false).ok && !m.has("A.dll") && m.get("A.dll.disabled") == "one" && m.has("A/extra.asi.disabled") && m.has("A/x.ini"));
    CHECK(m.get("Hand.asi.disabled") == "h" && library::byHand().size() == 1 && library::byHand()[0].disabled && library::waiting() == 2 && library::waits("Hand.asi"));
    CHECK(put(m, "a", "2", {{"A.dll", "two"}, {"A/x.ini", "x"}}).ok && m.get("A.dll.disabled") == "two" && !m.has("A.dll") && !m.has("A/extra.asi.disabled"));   // an update leaves it off
    CHECK(library::enable({"a", "Hand.asi"}, true).ok && m.get("A.dll") == "two" && m.get("Hand.asi") == "h" && !library::waits("Hand.asi") && library::waits("a"));
    CHECK(library::enable({"a"}, false).ok);
    m.put("A.dll", "someone else's");
    CHECK(!library::enable({"a"}, true).ok && m.get("A.dll.disabled") == "two" && m.get("A.dll") == "someone else's");
    CHECK(library::remove("a").ok && !m.has("A.dll.disabled") && m.get("A.dll") == "someone else's");
    CHECK(!library::enable({"ModStore.dll"}, false).ok && !library::enable({"..\\x.dll"}, false).ok && !library::enable({"notes.txt"}, false).ok);
    CHECK(put(m, "b", "1", {{"S.dll", "s"}}).ok && put(m, "c", "1", {{"S.dll", "s"}}).ok && !library::enable({"b"}, false).ok);   // shared
    CHECK(library::enable({"b", "c"}, true).ok);
}

TEST("mods of one author can share a file") {
    Mods m;
    const auto car = [&](const char* id, const char* released, const char* shared, const char* author = "z", const char* name = "0-shared.dll") {
        const fs::path from = m.root / "ModStore" / "staging" / id;
        Installed mod;
        mod.id = mod.name = id;
        mod.version = released;
        mod.released = released;
        mod.author = author;
        for (const auto& [path, data] : Content{{name, shared}, {std::string(id) + ".dll", id}}) {
            files::write(from / wide(path), data);
            mod.files.push_back({path, hash::sha256(std::string_view(data)), data.size()});
        }
        return library::place(mod, {from, {}, false});
    };
    const auto whole = [] { for (const Installed& x : library::now()->mods) if (!library::whole(x)) return false; return true; };
    CHECK(car("a", "2026-12-01", "one").ok && car("b", "2026-12-02", "one").ok && !car("c", "2026-12-03", "two", "somebody else").ok);
    CHECK(car("b", "2026-12-05", "two").ok && m.get("0-shared.dll") == "two");   // the newer one is for both
    CHECK(car("a", "2026-12-04", "one").ok && m.get("0-shared.dll") == "two" && whole());
    CHECK(library::enable({"a"}, false).ok && m.has("a.dll.disabled") && m.has("0-shared.dll") && whole());
    CHECK(library::enable({"b"}, false).ok && !m.has("0-shared.dll") && m.has("0-shared.dll.disabled") && whole());
    CHECK(library::enable({"a"}, true).ok && m.get("0-shared.dll") == "two" && m.has("a.dll") && whole());
    CHECK(library::remove("a").ok && !m.has("a.dll") && m.has("0-shared.dll.disabled") && whole());
    CHECK(library::enable({"b"}, true).ok && m.get("0-shared.dll") == "two" && whole());
    CHECK(car("a", "2026-12-04", "two").ok && library::enable({"a"}, false).ok && library::remove("b").ok && !m.has("0-shared.dll") && m.has("0-shared.dll.disabled") && whole());
    CHECK(library::enable({"a"}, true).ok && m.get("0-shared.dll") == "two" && whole());
    CHECK(library::remove("a").ok && !m.has("0-shared.dll") && !m.has("0-shared.dll.disabled"));
    // Only what loads them: two colours of one thing are two files.
    CHECK(car("red", "2026-12-01", "red", "z", "stream/shoes.zdd").ok && !car("blue", "2026-12-02", "blue", "z", "stream/shoes.zdd").ok && m.get("stream/shoes.zdd") == "red");
}

TEST("of two mods that change the same clothes only one is on") {
    Mods m;
    Catalogue l;
    const auto offer = [&](const char* id, const Content& content) {
        const std::string package = zipOf(content);
        Mod mod;
        mod.id = mod.name = id;
        Version v;
        v.name = "1";
        v.rules = {{"**", ""}};
        v.sha256 = hash::sha256(std::string_view(package));
        v.size = package.size();
        mod.versions = {v};
        l.index.emplace(id, l.mods.size());
        l.mods.push_back(mod);
        files::write(m.root / "ModStore" / "downloads" / v.sha256, package);
    };
    offer("white", {{"stream/white/Headphones.zdd", "white"}, {"stream/readme.txt", "1"}});
    offer("black", {{"stream/headphones.zdd", "black"}});
    offer("hat", {{"stream/hat.zdd", "hat"}, {"stream/hat/readme.txt", "2"}, {"textures/a/headphones.zdd", "not the same place"}});
    const auto install = [&](const char* id, installer::Agreed how = {}) {
        installer::install(l, *l.find(id), how);
        CHECK(installer::finish(5000));
        return installer::of(id);
    };
    using Ids = std::vector<std::string>;
    const auto off = [](const char* id) { const auto now = library::now(); return now->find(id) && now->find(id)->disabled; };
    CHECK(install("white").phase == installer::Phase::None && install("hat").phase == installer::Phase::None);
    const installer::Progress asks = install("black");
    CHECK(asks.phase == installer::Phase::Asks && asks.same == Ids({"white"}) && !library::now()->find("black") && !off("white"));
    installer::cancel("black");
    CHECK(install("black", {.instead = true}).phase == installer::Phase::None && m.get("stream/headphones.zdd") == "black");
    CHECK(off("white") && !off("hat") && !off("black") && !m.has("stream/white/Headphones.zdd"));
    CHECK(installer::sameAs("white") == Ids({"black"}) && installer::sameAs("black").empty() && installer::sameAs("hat").empty() && installer::sameAs("nothing").empty());

    // One that can't be put in place leaves the other one on.
    CHECK(library::remove("black").ok && library::enable({"white"}, true).ok);
    m.put("stream/headphones.zdd", "put there by hand");
    offer("black2", {{"stream/headphones.zdd", "black"}});
    CHECK(install("black2", {.instead = true}).phase == installer::Phase::Asks && !off("white") && m.has("stream/white/Headphones.zdd"));
    installer::cancel("black2");
}

TEST("enabling a mod wakes the ones it needs") {
    Mods m;
    Catalogue l;
    for (const auto& [name, need] : std::vector<std::pair<std::string, std::string>>{{"hook", ""}, {"menu", "hook"}, {"cam", "menu"}}) {
        Mod mod;
        mod.id = mod.name = name;
        if (!need.empty()) mod.needs = {{need, ""}};
        mod.versions.push_back({"1", ""});
        l.index.emplace(name, l.mods.size());
        l.mods.push_back(mod);
        if (name != "cam") CHECK(put(m, name.c_str(), "1", {{name + ".dll", name}}).ok);
    }
    CHECK(library::enable({"hook", "menu"}, false).ok);
    CHECK((installer::asleep(&l, "menu") == std::vector<std::string>{"hook", "menu"}) && installer::asleep(nullptr, "menu").size() == 1);
    const installer::Outline o = installer::outline(l, *l.find("cam"));
    CHECK(o.mods.size() == 1 && o.asleep.size() == 2);
    installer::enable(&l, "menu", true);
    CHECK(installer::finish(5000) && m.has("hook.dll") && m.has("menu.dll") && installer::of("menu").phase == installer::Phase::None);
}

TEST("a program is only put in place where a rule names it as one") {
    const std::vector<std::string> in = {"mods/a.dll", "mods/a/build.exe", "mods/a/other.exe", "mods/a/run.bat"};
    const Rule all{"mods/**", ""};
    CHECK(placed({all}, in) == "mods/a.dll>a.dll" && placed({all, {"mods/a/build.exe", "a/"}}, in) == "error");
    CHECK(placed({all, {"mods/a/build.exe", "a/", false, false, true}}, in) == "mods/a.dll>a.dll mods/a/build.exe>a/build.exe");
    CHECK(placed({all, {"mods/a/run.bat", "a/", false, false, true}}, in) == "error");
}

TEST("the loader of cars is told where the game is") {
    struct Said {   // the way a port says it
        explicit Said(const fs::path& dir) { SetEnvironmentVariableW(L"LARP_GAME_DIR", dir.c_str()); }
        ~Said() { SetEnvironmentVariableW(L"LARP_GAME_DIR", nullptr); }
    };
    Mods m;
    const fs::path game = m.root.parent_path() / L"Meu jogo \u00e7";
    files::write(game / "game_scarlett_master.exe", "x");
    const auto install = [&](const char* version) {
        const std::string package = zipOf({{"mods/s21carloader.dll", version}, {"mods/s21carloader/s21build.exe", "build"}});
        Catalogue l;
        Mod mod;
        mod.id = mod.name = kCarLoader;
        Version v;
        v.name = version;
        v.rules = {{"mods/**", ""}, {"mods/s21carloader/s21build.exe", "s21carloader/", false, false, true}};
        v.sha256 = hash::sha256(std::string_view(package));
        v.size = package.size();
        mod.versions = {v};
        l.index.emplace(mod.id, 0);
        l.mods.push_back(mod);
        files::write(m.root / "ModStore" / "downloads" / v.sha256, package);
        installer::install(l, l.mods[0]);
        return installer::finish(5000) && installer::of(mod.id).phase == installer::Phase::None;
    };
    const Said said(game);
    CHECK(port::game() == game);
    CHECK(install("1") && m.get("s21carloader/s21build.exe") == "build");
    CHECK(m.get("s21carloader/s21carloader.ini") == "game=" + narrow(game.wstring()) + "\r\n");
    m.put("s21carloader/s21carloader.ini", "game=D:\\other");   // the player knows better
    CHECK(install("2") && m.get("s21carloader.dll") == "2" && m.get("s21carloader/s21carloader.ini") == "game=D:\\other");
    CHECK(library::remove(kCarLoader).ok && !m.has("s21carloader.dll") && !m.has("s21carloader/s21build.exe"));
    CHECK(m.get("s21carloader/s21carloader.ini") == "game=D:\\other");
    CHECK(install("3") && m.get("s21carloader/s21carloader.ini") == "game=D:\\other");   // theirs, and no question about it
}

TEST("updates are offered for newer versions only, and not again after going back") {
    Mods m;
    Mod mod;
    mod.id = mod.name = "a";
    mod.versions = {{"2.0", "2026-12-20"}, {"1.5", "2026-12-10"}, {"1.0", "2026-12-01"}};
    Catalogue l;
    l.index.emplace("a", 0);
    l.mods.push_back(mod);
    Installed is;
    is.id = "a";
    is.version = "1.5";
    is.released = "2026-12-10";
    CHECK(installer::hasUpdate(mod, is) && installer::earlier(mod, is)->name == "1.0");
    is.held = "2.0";
    CHECK(!installer::hasUpdate(mod, is));
    is = {};
    is.version = "2.0";
    is.released = "2026-12-20";
    CHECK(!installer::hasUpdate(mod, is) && installer::earlier(mod, is)->name == "1.5");
    is.version = "3.0-test";   // newer than the list
    is.released = "2026-12-22";
    CHECK(!installer::hasUpdate(mod, is) && !installer::earlier(mod, is));
    CHECK(put(m, "a", "1.0", {{"A.dll", "1"}}).ok && installer::updates(l).size() == 1);
    CHECK(library::now()->find("a")->asked);
    CHECK(library::enable({"a"}, false).ok && installer::updates(l).empty());
}

TEST("next to VISE the store never adds, updates or enables ViceHook") {
    struct Vise { Vise() { vise::pretend(true); } ~Vise() { vise::pretend(false); } } vise;
    Mods m;
    Catalogue l;
    const auto add = [&](const char* id, const char* version, const char* file, std::vector<Need> needs, const std::string& package = "") {
        Mod mod;
        mod.id = mod.name = id;
        mod.needs = std::move(needs);
        Version v;
        v.name = version;
        v.released = "2026-12-20";
        v.rules = {{file, ""}};
        if (!package.empty()) {   // as if it had been downloaded already
            v.sha256 = hash::sha256(std::string_view(package));
            v.size = package.size();
            files::write(m.root / "ModStore" / "downloads" / v.sha256, package);
        }
        mod.versions = {v, v};
        mod.versions[1].name = "0.1";
        l.index.emplace(id, l.mods.size());
        l.mods.push_back(mod);
    };
    add("vicehook", "0.33.0", "bin/ViceHook.dll", {}, zipOf({{"bin/ViceHook.dll", "new hook"}}));
    add("trainer", "1.0", "Trainer.asi", {{"vicehook", ""}}, zipOf({{"Trainer.asi", "t"}}));
    add("above", "1.0", "Above.asi", {{"trainer", ""}}, zipOf({{"Above.asi", "a"}}));
    add("plain", "1.0", "Plain.asi", {}, zipOf({{"Plain.asi", "p"}}));
    add("own", "1.0", "x/**", {}, zipOf({{"x/ViceHook.dll", "its own hook"}, {"x/own.dll", "o"}}));   // seen only in the package
    add("named", "1.0", "x/ViceHook.dll", {});
    const auto refused = [&](const char* id) {
        const bool is = installer::finish(5000) && installer::of(id).phase == installer::Phase::Failed && installer::of(id).error == tr(S::HookAndVise);
        installer::cancel(id);
        return is;
    };
    for (const char* id : {"vicehook", "trainer", "above", "named"}) {
        CHECK(installer::clashes(l, *l.find(id)));
        installer::install(l, *l.find(id), {installer::Replace::All, true, true});
        CHECK(refused(id));
    }
    installer::install(l, *l.find("own"));
    CHECK(refused("own"));
    CHECK(library::now()->mods.empty() && !m.has("ViceHook.dll") && !m.has("Trainer.asi") && !m.has("own.dll") && !installer::bothHooks());
    CHECK(!installer::clashes(l, *l.find("plain")));
    installer::install(l, *l.find("plain"));   // what has nothing to do with it goes on as before
    CHECK(installer::finish(5000) && m.get("Plain.asi") == "p");

    // Both are there already, from an older store: nothing new comes, and it can be turned off, but not on again.
    CHECK(put(m, "vicehook", "0.31.0", {{"ViceHook.dll", "old hook"}}).ok && put(m, "above", "0.1", {{"Above.asi", "old"}}).ok);
    CHECK(installer::bothHooks() && installer::hasUpdate(*l.find("vicehook"), *library::now()->find("vicehook")));
    CHECK(installer::outline(l, *l.find("trainer")).hookNew.empty() && !installer::clashes(l, *l.find("trainer")));
    CHECK(installer::updates(l).size() == 1 && installer::updates(l)[0]->id == "above");
    installer::install(l, *l.find("vicehook"));
    CHECK(refused("vicehook") && m.get("ViceHook.dll") == "old hook");
    installer::goBack(*l.find("vicehook"));
    CHECK(installer::finish(5000) && m.get("ViceHook.dll") == "old hook");
    installer::enable(&l, "vicehook", false);
    CHECK(installer::finish(5000) && !m.has("ViceHook.dll") && m.get("ViceHook.dll.disabled") == "old hook" && !installer::bothHooks());
    CHECK(put(m, "trainer", "1.0", {{"Trainer.asi", "t"}}).ok && library::enable({"trainer"}, false).ok);
    installer::enable(&l, "vicehook", true);
    CHECK(refused("vicehook"));
    installer::enable(&l, "trainer", true);   // would wake it along
    CHECK(refused("trainer") && !m.has("ViceHook.dll") && m.has("Trainer.asi.disabled"));
    installer::remove("vicehook");
    CHECK(installer::finish(5000) && !m.has("ViceHook.dll.disabled"));

    m.put("ViceHook.dll", "by hand");
    library::start();
    CHECK(installer::bothHooks());
    installer::enable(&l, "ViceHook.dll", false);
    CHECK(installer::finish(5000) && m.has("ViceHook.dll.disabled") && !installer::bothHooks());
    installer::enable(&l, "ViceHook.dll", true);
    CHECK(refused("ViceHook.dll") && !m.has("ViceHook.dll"));

    vise::pretend(false);   // without VISE all of it works as always
    CHECK(!installer::clashes(l, *l.find("vicehook")));
    installer::enable(&l, "ViceHook.dll", true);
    CHECK(installer::finish(5000) && m.get("ViceHook.dll") == "by hand");
}

TEST("a version straight from its author that is packed otherwise changes nothing") {
    struct Offline { Offline() { net::pretendOffline(true); } ~Offline() { net::pretendOffline(false); } } offline;
    Mods m;
    CHECK(put(m, "vicehook", "0.35.0", {{"ViceHook.dll", "old hook"}, {"ViceLua.asi", "old lua"}}).ok);
    const std::string package = zipOf({{"bin/ViceHook.dll", "new hook"}, {"plugins/ViceLua.asi", "new lua"}});
    Catalogue l;
    Mod mod;
    mod.id = mod.name = "vicehook";
    Version v;
    v.name = "0.36.0";
    v.released = "2026-12-27";
    v.rules = {{"bin/ViceHook.dll", ""}, {"bin/ViceLua.asi", ""}};
    v.sha256 = hash::sha256(std::string_view(package));
    v.size = package.size();
    v.direct = true;
    mod.versions = {v};
    l.index.emplace("vicehook", 0);
    l.mods.push_back(mod);
    files::write(m.root / "ModStore" / "downloads" / v.sha256, package);
    CHECK(installer::updates(l).size() == 1);
    installer::install(l, *l.find("vicehook"));
    CHECK(installer::finish(5000) && installer::of("vicehook").phase == installer::Phase::Failed && installer::of("vicehook").error == tr(S::ErrorDirect));
    installer::cancel("vicehook");
    CHECK(m.get("ViceHook.dll") == "old hook" && m.get("ViceLua.asi") == "old lua" && library::now()->find("vicehook")->version == "0.35.0");
    CHECK(files::read(paths::data() / "cache" / "official.json", 1000).value_or("").find(v.sha256) != std::string::npos);
    for (int i = 0; i < 500 && !jobs::idle(); i++) Sleep(10);   // the list is read again
    CHECK(jobs::idle());
}

TEST("a version whose file was changed isn't installed, and the one before it is offered") {
    std::map<std::string, std::string> web;   // what there is at each address now
    struct Web { ~Web() { net::pretend({}); } } stop;
    net::pretend([&web](const std::string& url) { return web[url]; });
    Mods m;
    Catalogue l;
    const auto version = [&](Mod& mod, const char* name, const char* released, const std::string& checked, const std::string* now = nullptr) {
        Version v;
        v.name = name;
        v.released = released;
        v.url = "https://github.com/" + hash::sha256(std::string_view(checked));
        v.sha256 = hash::sha256(std::string_view(checked));
        v.size = checked.size();
        v.rules = {{mod.id == "lua" ? "Lua.asi" : mod.id == "vicehook" ? "Hook.asi" : mod.id + ".asi", ""}};
        web[v.url] = now ? *now : checked;
        mod.versions.push_back(v);
    };
    const auto add = [&](Mod mod) { l.index.emplace(mod.id, l.mods.size()); l.mods.push_back(std::move(mod)); };
    const auto named = [](const char* id, std::vector<Need> needs = {}) { Mod mod; mod.id = mod.name = id; mod.needs = std::move(needs); return mod; };
    const auto file = [](const std::string& name, const std::string& text) { return zipOf({{name, text}}); };
    const std::string smaller = "changed", larger = std::string(5000, 'x');

    Mod one = named("one"), both = named("both"), single = named("single");
    version(one, "2", "2026-12-20", file("one.asi", "two"), &smaller);
    version(one, "1", "2026-12-10", file("one.asi", "first"));
    version(both, "3", "2026-12-20", file("both.asi", "three"), &larger);
    version(both, "2", "2026-12-15", file("both.asi", "two"), &smaller);
    version(both, "1", "2026-12-10", file("both.asi", "first"));
    version(single, "1", "2026-12-10", file("single.asi", "only"), &smaller);
    Mod hook = named("vicehook"), lua = named("lua");   // two from one download
    const std::string pack2 = zipOf({{"Hook.asi", "hook 2"}, {"Lua.asi", "lua 2"}}), pack1 = zipOf({{"Hook.asi", "hook 1"}, {"Lua.asi", "lua 1"}});
    for (Mod* mod : {&hook, &lua}) { version(*mod, "2", "2026-12-20", pack2, &smaller); version(*mod, "1", "2026-12-10", pack1); }
    Mod uses = named("uses", {{"vicehook", ""}, {"lua", ""}}), wants = named("wants", {{"vicehook", "2"}});
    version(uses, "1", "2026-12-10", file("uses.asi", "u"));
    version(wants, "1", "2026-12-10", file("wants.asi", "w"));
    for (Mod* mod : {&one, &both, &single, &hook, &lua, &uses, &wants}) add(*mod);

    const auto fails = [&](const char* id, const installer::Agreed& agreed = {}) {   // what is offered then: "mod version"
        installer::cancel(id);
        installer::install(l, *l.find(id), agreed);
        CHECK(installer::finish(8000));
        const installer::Progress p = installer::of(id);
        CHECK(p.phase == installer::Phase::Failed && p.error == tr(S::ErrorFingerprint));
        return installer::older(l, *l.find(id), p);
    };
    const auto said = [](const installer::Older& o) { return o.mod ? o.mod->id + " " + o.version->name : std::string("none"); };
    const auto works = [&](const char* id, const installer::Agreed& agreed) {
        installer::cancel(id);
        installer::install(l, *l.find(id), agreed);
        return installer::finish(8000) && installer::of(id).phase == installer::Phase::None;
    };

    installer::Older o = fails("one");
    CHECK(said(o) == "one 1" && !m.has("one.asi") && library::now()->mods.empty());
    CHECK(works("one", o.agreed) && m.get("one.asi") == "first");
    const Installed is = *library::now()->find("one");
    CHECK(is.version == "1" && is.held == "2" && !installer::hasUpdate(*l.find("one"), is));   // not offered over and over
    Mod next = *l.find("one");
    next.versions.insert(next.versions.begin(), next.versions[0]);
    next.versions[0].name = "3";
    next.versions[0].released = "2026-12-25";
    CHECK(installer::hasUpdate(next, is));

    o = fails("both");   // the file is larger now, and the one before it was changed too
    CHECK(said(o) == "both 2");
    o = fails("both", o.agreed);
    CHECK(said(o) == "both 1" && works("both", o.agreed) && m.get("both.asi") == "first" && library::now()->find("both")->held == "3");
    CHECK(said(fails("single")) == "none" && !m.has("single.asi"));

    CHECK(said(fails("wants")) == "none");   // the one before is too old for it
    o = fails("uses");
    CHECK(said(o) == "vicehook 1" && works("uses", o.agreed) && m.get("Hook.asi") == "hook 1" && m.get("Lua.asi") == "lua 1" && m.get("uses.asi") == "u");

    // An update whose file was changed: what is there stays, and there is nothing older to offer.
    installer::remove("one");
    CHECK(installer::finish(5000) && put(m, "one", "1", {{"one.asi", "first"}}).ok);
    CHECK(said(fails("one")) == "none" && m.get("one.asi") == "first");

    // A question in between doesn't bring the changed one back.
    installer::remove("one");
    CHECK(installer::finish(5000));
    m.put("one.asi", "by hand");
    o = fails("one");
    CHECK(said(o) == "one 1" && !works("one", o.agreed));
    const installer::Progress asks = installer::of("one");
    CHECK(asks.phase == installer::Phase::Asks && asks.files.size() == 1 && asks.agreed.changed == o.agreed.changed && m.get("one.asi") == "by hand");
    installer::Agreed yes = asks.agreed;
    yes.replace = installer::Replace::All;
    CHECK(works("one", yes) && m.get("one.asi") == "first");

    // Without internet it isn't the file.
    struct Offline { Offline() { net::pretendOffline(true); } ~Offline() { net::pretendOffline(false); } } offline;
    installer::install(l, *l.find("both"), {});
    CHECK(installer::finish(15000) && installer::of("both").error == tr(S::ErrorDownload) && !installer::older(l, *l.find("both"), installer::of("both")).mod);
    installer::cancel("both");
}
