#include <windows.h>
#include <filesystem>
#include "core/files.h"
#include "core/hash.h"
#include "core/paths.h"
#include "game/hook.h"
#include "game/reload.h"
#include "store/library.h"
#include "test.h"

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;

namespace {
struct Folder {
    fs::path root = fs::temp_directory_path() / ("modstore-apply-" + std::to_string(GetCurrentProcessId())) / "mods";
    fs::path beside;   // where the stand-ins were built
    Folder() {
        wchar_t me[1024];
        GetModuleFileNameW(nullptr, me, 1024);
        beside = fs::path(me).parent_path();
        fs::create_directories(root);
        paths::initTo(root);
        library::start();
    }
    ~Folder() { std::error_code e; fs::remove_all(root.parent_path(), e); }
};
library::Result put(const Folder& m, const char* id, const char* version, const std::vector<std::pair<std::string, std::string>>& content) {
    const fs::path from = m.root / "ModStore" / "staging" / id;
    Installed mod;
    mod.id = mod.name = id;
    mod.version = version;
    for (const auto& [path, data] : content) {
        files::write(from / path, data);
        mod.files.push_back({path, hash::sha256(std::string_view(data)), data.size()});
    }
    return library::place(mod, {from, {}, false});
}
}  // namespace

TEST("only changes that ViceHook can load again are applied without a restart") {
    Folder m;
    CHECK(put(m, "asi", "1", {{"a.asi", "one"}, {"a/data.bin", "x"}}).ok && library::applies("asi"));
    CHECK(put(m, "script", "1", {{"scripts/s.luau", "one"}}).ok && library::applies("script"));
    CHECK(put(m, "dll", "1", {{"d.dll", "one"}}).ok && !library::applies("dll"));
    CHECK(put(m, "both", "1", {{"b.asi", "one"}, {"b.dll", "one"}}).ok && !library::applies("both"));
    CHECK(put(m, "helper", "1", {{"h.asi", "one"}, {"h/h.dll", "one"}}).ok && library::applies("helper"));
    CHECK(put(m, "data", "1", {{"stream/x.rpf", "one"}}).ok && !library::applies("data"));
    CHECK(put(m, "vicehook", "1", {{"ViceHook.dll", "one"}}).ok && !library::applies("asi"));   // the one that would do it is new itself
    CHECK(library::remove("vicehook").ok && library::applies("asi"));
    CHECK(library::waiting() == 6 && library::states().size() == 3);
    library::start();   // the next game: everything is loaded
    CHECK(library::waiting() == 0 && !library::applies("asi"));
    CHECK(put(m, "both", "2", {{"b.asi", "two"}, {"b.dll", "one"}}).ok && library::applies("both"));        // its .dll is the same
    CHECK(put(m, "helper", "2", {{"h.asi", "two"}, {"h/h.dll", "two"}}).ok && !library::applies("helper"));   // Windows may keep the old one
    CHECK(library::remove("asi").ok && library::applies("asi"));
    CHECK(library::enable({"dll"}, false).ok && !library::applies("dll"));
    const auto then = library::states();
    CHECK(library::enable({"script"}, false).ok);   // after the snapshot, so it goes on waiting
    library::applied(then, {"b.asi"});              // and this one did not load
    CHECK(!library::waits("asi") && library::waits("script") && library::waits("both"));
    library::applied(library::states(), {});
    CHECK(!library::waits("script") && !library::waits("both") && library::waits("dll") && library::waits("helper"));
}

TEST("a mod that the port loaded itself waits for a restart, and doesn't hold up the others") {
    Folder m;
    const std::string mod = files::read(m.beside / "standin_mod.asi").value_or("");
    CHECK(put(m, "mine", "1", {{"mine.asi", mod}}).ok);
    files::write(m.root / "hand2.asi", mod);
    const HMODULE a = LoadLibraryW((m.root / "mine.asi").c_str()), b = LoadLibraryW((m.root / "hand2.asi").c_str());   // as Larp does
    library::start();
    CHECK(a && b && put(m, "mine", "2", {{"mine.asi", mod + "2"}}).ok && library::waits("mine") && !library::applies("mine"));
    CHECK(library::enable({"hand2.asi"}, false).ok && library::waits("hand2.asi") && !library::applies("hand2.asi"));
    CHECK(put(m, "fresh", "1", {{"fresh.asi", mod}}).ok && library::applies("fresh"));
    FreeLibrary(a);
    FreeLibrary(b);
}

TEST("a new, a changed and a removed mod are applied by a reload") {
    Folder m;
    CHECK(!reload::possible());
    const std::string mod = files::read(m.beside / "standin_mod.asi").value_or("");
    fs::copy_file(m.beside / "standin_hook.dll", m.root / "ViceHook.dll");
    files::write(m.root / "hand.asi", mod);
    const HMODULE hook = LoadLibraryW((m.root / "ViceHook.dll").c_str());
    CHECK(hook && reload::possible());
    reinterpret_cast<void (*)()>(GetProcAddress(hook, "pluginsReload"))();
    library::start();
    CHECK(reload::plugins().size() == 1);
    CHECK(put(m, "new", "1", {{"new.asi", mod}}).ok && put(m, "bad", "1", {{"bad.asi", "not a program"}}).ok);
    CHECK(library::enable({"hand.asi"}, false).ok && library::applies("hand.asi"));
    const auto then = library::states();
    CHECK(then.size() == 3);
    reload::ask();
    CHECK(reload::asked() && !reload::started() && !reload::finished());   // nothing yet: the store is still open
    CHECK(reload::plugins().size() == 1 && reload::start() && !reload::finished());
    const ULONGLONG until = GetTickCount64() + 5000;
    bool done = false;
    while (!done && GetTickCount64() < until) { Sleep(50); done = reload::finished(); }
    CHECK(done && !reload::asked());
    std::vector<std::string> broken;
    for (const reload::Plugin& p : reload::plugins())
        if (p.error) broken.push_back(p.file);
    CHECK(broken == std::vector<std::string>{"bad.asi"});
    library::applied(then, broken);
    CHECK(!library::waits("new") && !library::waits("hand.asi") && library::waits("bad"));
    CHECK(!hook::inPlugin(reinterpret_cast<const void*>(&put)));
    CHECK(hook::inPlugin(reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"new.asi"), "number"))));
    for (const char* file : {"new.asi", "bad.asi"}) DeleteFileA((m.root / file).string().c_str());
    reinterpret_cast<void (*)()>(GetProcAddress(hook, "pluginsReload"))();
    FreeLibrary(hook);
}
