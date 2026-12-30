#include <windows.h>
#include <filesystem>
#include "core/files.h"
#include "core/hash.h"
#include "core/paths.h"
#include "core/text.h"
#include "nlohmann/json.hpp"
#include "store/catalogue.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/plan.h"
#include "store/vise_check.h"
#include "store/vise_home.h"
#include "test.h"

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;

namespace {
struct Port {   // a port with VISE beside its program; mods is in there too, as with Vodka, or somewhere else, as with Larp
    fs::path root, mods;
    explicit Port(bool apart = false, bool vise = true, const char* version = "0.9.5", const fs::path& drive = {}) {
        static int n;
        root = fs::temp_directory_path() / ("modstore-vise-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++n));
        mods = drive.empty() ? root / (apart ? "elsewhere/mods" : "mods") : drive / root.filename() / "mods";
        fs::create_directories(mods);
        if (vise) {
            put("vise_core.dll", "core");
            put("vise-bundle.json", std::string(R"({"version":")") + version + "\"}");
            put("plugins/vise-luau.asi", "luau");
            put("scripts/lib/ui_kit.luau", "VISE's own");
        }
        vise::pretend(vise);
        paths::initTo(mods, root);
        library::start();
    }
    ~Port() {
        vise::pretend(false);
        vise::pretendApart(false);
        test::removeAll(root);
        if (!inside()) test::removeAll(mods.parent_path());
    }
    bool inside() const { return mods.root_name() == root.root_name(); }
    size_t left(const char* folder) const {   // files in one of the store's own folders, on both sides
        size_t n = 0;
        for (const fs::path& at : {mods / "ModStore" / folder, root / "ModStore" / folder})
            if (fs::exists(at)) for (const auto& f : fs::recursive_directory_iterator(at)) n += f.is_regular_file();
        return n;
    }
    void put(const char* place, std::string_view data) { files::write(root / place, data); }
    std::string get(const char* place) { return files::read(root / place).value_or("(none)"); }
    bool has(const char* place) { return fs::exists(root / place); }
};
using Content = std::vector<std::pair<std::string, std::string>>;
library::Result put(const char* id, const char* version, const Content& content, bool replace = false) {
    const fs::path from = paths::data() / "staging" / id;
    Installed mod;
    mod.id = mod.name = id;
    mod.version = version;
    for (const auto& [path, data] : content) {
        files::write(from / wide(path), data);
        mod.files.push_back({path, hash::sha256(std::string_view(data)), data.size()});
    }
    return library::place(mod, {from, {}, replace});
}
std::shared_ptr<const Catalogue> list(const std::vector<std::pair<std::string, std::vector<std::string>>>& mods, const char* least = "0.9.0") {   // id, and where its files go
    nlohmann::json all = nlohmann::json::array();
    for (const auto& [id, places] : mods) {
        nlohmann::json install = nlohmann::json::array();
        for (const std::string& to : places) install.push_back({{"from", "x/**"}, {"to", to}});
        nlohmann::json needs = nlohmann::json::array();
        if (id != "vicehook" && id != "plain") needs.push_back({{"id", "vise"}, {"min", least}});
        if (id == "both") needs.push_back({{"id", "vicehook"}});
        all.push_back({{"id", id}, {"name", id}, {"requires", needs}, {"versions", {{{"version", "1.0"}, {"released", "2026-12-20"}, {"install", install},
            {"asset", {{"url", "https://github.com/a/b/x.zip"}, {"sha256", std::string(64, 'a')}, {"size", 5}}}}}}});
    }
    std::string error;
    return parse(nlohmann::json{{"schema", 1}, {"mods", all}}.dump(), error);
}
std::string to(const std::shared_ptr<const Catalogue>& l, const char* id) { const Mod* m = l ? l->find(id) : nullptr; return m ? m->newest().rules[0].to : "(none)"; }
}  // namespace

TEST("with VISE, mods made for it go into its folders and need no ViceHook") {
    const std::vector<std::pair<std::string, std::vector<std::string>>> all{{"vicehook", {"{mods}/"}}, {"plain", {"{mods}/"}}, {"plugin", {"{exe}/plugins/"}}, {"script", {"{exe}/scripts/", "{exe}/mods/"}},
        {"package", {"{exe}/packages/a/"}}, {"data", {"{exe}/mods/stream/"}}, {"both", {"{exe}/plugins/"}}, {"settings", {"{exe}/"}}, {"other", {"{exe}/profiles/"}}, {"up", {"{exe}/plugins/../"}}, {"sly", {"{mods}/@vise/plugins/"}}};
    {
        Port p;
        const auto l = list(all);
        CHECK(vise::there() && vise::reachable() && vise::version() == "0.9.5" && vise::runsScripts());
        CHECK(to(l, "plain") == "" && to(l, "plugin") == "@vise/plugins/" && to(l, "script") == "@vise/scripts/" && to(l, "package") == "@vise/packages/a/");
        CHECK(to(l, "data") == "stream/" && l->find("script")->newest().rules[1].to == "");   // VISE reads the same mods folder
        CHECK(l->vise && l->find("plugin")->needs.size() == 1 && l->find("plugin")->needs[0].id == "vise" && l->find("script")->needs.size() == 1 && l->find("both") && l->find("both")->needs.size() == 1);
        CHECK(!l->find("settings") && !l->find("other") && !l->find("up") && !l->find("sly"));
        CHECK(!wantsNewer(*l, *l->find("plugin")) && [&] { const auto n = list(all, "0.9.10"); return wantsNewer(*n, *n->find("plugin")); }() && !installer::clashes(*l, *l->find("script")));
        CHECK(!vise::known(std::string(64, 'a')));
    }
    {
        Port p(true);
        CHECK(to(list(all), "data") == "@vise/mods/stream/" && library::where("@vise/mods/stream/a") == p.root / "mods" / "stream" / "a" && library::where("a") == p.mods / "a");
    }
    {
        Port p(false, false);   // and without VISE as before
        const auto l = list(all);
        CHECK(!vise::there() && !vise::reachable() && to(l, "data") == "(none)" && to(l, "sly") == "(none)");
    }
}

TEST("only a rule leads to VISE's folders, never a name in the archive") {
    Port p;
    std::vector<Placement> out;
    std::string error;
    const auto works = [&](const char* from, const char* to, const char* file) { return plan({{from, to}}, {{file, 1, 0}}, out, error); };
    CHECK(works("x/**", "@vise/plugins/", "x/a.asi") && out[0].to == "@vise/plugins/a.asi");
    CHECK(!works("**", "", "@vise/plugins/a.asi") && !works("**", "", "@VISE/plugins/a.asi") && !works("**", "", "@vise/a.dll"));
    CHECK(works("vi_emotes/**", "@vise/vi_emotes/", "vi_emotes/ui/a.ttf") && !works("a/**", "@vise/dlss/", "a/x.bin"));
    CHECK(!works("**", "@vise/plugins/", "../a.asi") && !works("**", "@vise/", "a.dll") && !works("**", "@vise/", "other/a.json") && !works("**", "@vise/mods/", "ModStore/x.json"));
    CHECK(works("**", "@vise/mods/", "stream/a.ytyp") && !works("**", "@vise/plugins/", "a.exe"));
}

TEST("a mod in VISE's folders is installed, updated, turned off and removed as a whole") {
    for (const bool apart : {false, true}) {
        Port p(apart);
        p.put("scripts/mine.luau", "the player's");
        CHECK(put("big", "1", {{"@vise/plugins/big.asi", "a1"}, {"@vise/plugins/big.ini", "x=1"}, {"@vise/scripts/big.luau", "s1"}, {"@vise/scripts/lib/big/z\xC3\xA3o.luau", "l"}, {"stream/big/a.bin", "d1"}, {"stream/big/b.bin", "d2"}}).ok);
        CHECK(p.get("plugins/big.asi") == "a1" && p.get("scripts/big.luau") == "s1" && fs::exists(p.mods / "stream/big/a.bin"));
        const Installed* m = library::now()->find("big");
        CHECK(m && library::whole(*m) && library::waits("big") && !library::applies("big") && library::byHand().empty());
        library::start();   // the next start of the game reads the same back
        m = library::now()->find("big");
        CHECK(m && m->files.size() == 6 && m->files[0].path == "@vise/plugins/big.asi" && !library::waits("big"));

        CHECK(put("big", "2", {{"@vise/plugins/big.asi", "a2"}, {"@vise/plugins/big.ini", "x=1"}, {"@vise/scripts/big.luau", "s2"}, {"stream/big/a.bin", "d1"}}).ok);
        CHECK(p.get("plugins/big.asi") == "a2" && p.get("scripts/big.luau") == "s2" && !p.has("scripts/lib/big") && !fs::exists(p.mods / "stream/big/b.bin"));
        p.put("plugins/big.ini", "x=changed");

        CHECK(library::enable({"big"}, false).ok && !p.has("scripts/big.luau") && !p.has("plugins/big.asi") && !fs::exists(p.mods / "stream/big/a.bin"));   // scripts and data too
        CHECK(p.get("scripts/big.luau.disabled") == "s2" && fs::exists(p.mods / "stream/big/a.bin.disabled"));
        library::start();
        CHECK(put("big", "3", {{"@vise/plugins/big.asi", "a3"}, {"@vise/plugins/big.ini", "x=1"}, {"@vise/scripts/big.luau", "s3"}, {"stream/big/a.bin", "d1"}}).ok && !p.has("scripts/big.luau") && p.get("scripts/big.luau.disabled") == "s3");
        CHECK(library::enable({"big"}, true).ok && p.get("scripts/big.luau") == "s3" && p.get("plugins/big.ini") == "x=changed" && !p.has("scripts/big.luau.disabled"));

        CHECK(library::enable({"big"}, false).ok && library::keptBy("big").size() == 1 && library::remove("big").ok);
        CHECK(p.get("plugins/big.ini") == "x=changed" && !p.has("plugins/big.ini.disabled") && !p.has("scripts/big.luau.disabled") && !fs::exists(p.mods / "stream"));
        CHECK(p.get("scripts/mine.luau") == "the player's" && p.get("plugins/vise-luau.asi") == "luau" && p.get("scripts/lib/ui_kit.luau") == "VISE's own" && p.has("vise_core.dll"));
    }
}

// Two drives, or two folders that count as such. MODSTORE_OTHER_DRIVE names a folder on another drive to try it for real.
std::vector<fs::path> drives() {
    std::vector<fs::path> out{{}};
    wchar_t other[MAX_PATH];
    if (GetEnvironmentVariableW(L"MODSTORE_OTHER_DRIVE", other, MAX_PATH) && towlower(other[0]) != towlower(fs::temp_directory_path().c_str()[0])) out.push_back(other);
    return out;
}

TEST("with mods on another drive than the game, mods still go into VISE's folders") {
    for (const fs::path& drive : drives()) {
        Port p(true, true, "0.9.5", drive);
        if (drive.empty()) vise::pretendApart(true);
        CHECK(vise::reachable() && vise::apart() && vise::canBe() && vise::lies().empty() && vise::told() == "0.9.5 beside the game's program; mods is on another drive");
        p.put("plugins/big.asi", "by hand");
        const Content first{{"@vise/plugins/big.asi", "a1"}, {"@vise/plugins/big.ini", "x=1"}, {"@vise/scripts/big.luau", "s1"}, {"big/a.bin", "d1"}};
        const auto refused = put("big", "1", first);
        CHECK(!refused.ok && refused.byHand.size() == 1 && p.get("plugins/big.asi") == "by hand");
        CHECK(put("big", "1", first, true).ok && p.get("plugins/big.asi") == "a1" && p.get("scripts/big.luau") == "s1" && fs::exists(p.mods / "big/a.bin"));
        CHECK(p.left("backup") == 1 && fs::exists(p.root / "ModStore/backup"));
        CHECK(put("big", "2", {{"@vise/plugins/big.asi", "a2"}, {"@vise/plugins/big.ini", "x=1"}, {"big/a.bin", "d2"}}).ok);
        CHECK(p.get("plugins/big.asi") == "a2" && !p.has("scripts/big.luau") && files::read(p.mods / "big/a.bin") == "d2");
        CHECK(library::enable({"big"}, false).ok && p.has("plugins/big.asi.disabled") && library::enable({"big"}, true).ok && p.get("plugins/big.asi") == "a2");

        // One file is held: nothing changes, on either drive.
        const HANDLE held = CreateFileW((p.root / "plugins/big.asi").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(!put("big", "3", {{"big/a.bin", "d3"}, {"@vise/plugins/big.asi", "a3"}}).ok && p.get("plugins/big.asi") == "a2" && files::read(p.mods / "big/a.bin") == "d2" && !fs::exists(p.mods / "ModStore/journal.json"));
        CloseHandle(held);
        CHECK(library::remove("big").ok && !p.has("plugins/big.asi") && !fs::exists(p.mods / "big"));
        library::start();
        CHECK(p.left("trash") == 0 && !p.has("ModStore/trash") && !p.has("ModStore/staging") && p.left("backup") == 1);
    }
}

TEST("two cars of one author share their loader, also with mods on another drive") {
    for (const fs::path& drive : drives()) {
        Port p(true, true, "0.9.5", drive);
        if (drive.empty()) vise::pretendApart(true);
        const auto car = [](const char* id, const char* released, const char* loader) {
            const fs::path from = paths::data() / "staging" / id;
            Installed mod;
            mod.id = mod.name = id;
            mod.version = mod.released = released;
            mod.author = "z";
            const std::string own = std::string("@vise/plugins/") + id + ".asi", model = std::string("cars/") + id + ".bin";
            for (const auto& [path, data] : Content{{"@vise/plugins/loader.asi", loader}, {own, id}, {model, id}}) {
                files::write(from / wide(path), data);
                mod.files.push_back({path, hash::sha256(std::string_view(data)), data.size()});
            }
            return library::place(mod, {from, {}, false});
        };
        const auto whole = [] { for (const Installed& x : library::now()->mods) if (!library::whole(x)) return false; return true; };
        CHECK(car("a", "2026-12-01", "one").ok && car("b", "2026-12-02", "two").ok && p.get("plugins/loader.asi") == "two" && whole());
        CHECK(library::enable({"a"}, false).ok && p.get("plugins/loader.asi") == "two" && p.has("plugins/a.asi.disabled") && whole());
        CHECK(library::remove("b").ok && p.get("plugins/loader.asi.disabled") == "two" && !p.has("plugins/b.asi") && !fs::exists(p.mods / "cars/b.bin") && whole());
        CHECK(library::enable({"a"}, true).ok && p.get("plugins/loader.asi") == "two" && p.get("plugins/a.asi") == "a" && whole());
        CHECK(library::remove("a").ok && !p.has("plugins/loader.asi") && !fs::exists(p.mods / "cars"));
        library::start();
        CHECK(p.left("trash") == 0 && p.left("staging") == 0);
    }
}
TEST("mods change sides between two drives, there and back, and a change that is cut short is undone") {
    for (const fs::path& drive : drives()) {
        Port p(true, true, "0.9.5", drive);
        if (drive.empty()) vise::pretendApart(true);
        CHECK(put("m", "1", {{"m.asi", "1"}, {"m/data.bin", "d"}, {"m.ini", "x=1"}}).ok);
        files::write(p.mods / "m/wrote.json", "its own");
        files::write(p.mods / "m.ini", "x=mine");
        const auto turn = [&](Base base, std::vector<std::string> places) { return library::turn({{.id = "m", .places = std::move(places), .base = base}}); };
        const std::vector<std::string> there{"@vise/plugins/m.asi", "@vise/plugins/m/data.bin", "@vise/plugins/m.ini"}, back{"m.asi", "m/data.bin", "m.ini"};
        CHECK(turn(Base::Vise, there).ok && p.get("plugins/m.asi") == "1" && p.get("plugins/m/data.bin") == "d" && p.get("plugins/m/wrote.json") == "its own" && p.get("plugins/m.ini") == "x=mine");
        CHECK(!fs::exists(p.mods / "m.asi") && !fs::exists(p.mods / "m") && p.left("staging") == 0);

        // As a program holds the last one: those before it go back over to the first drive.
        const HANDLE held = CreateFileW((p.root / "plugins/m.ini").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(!turn(Base::ViceHook, back).ok && p.get("plugins/m.asi") == "1" && p.get("plugins/m/data.bin") == "d" && !fs::exists(p.mods / "m.asi") && !fs::exists(p.mods / "m") && p.left("staging") == 0);
        CloseHandle(held);

        // The power goes after each of the steps in turn. The next start finds what a change to ViceHook had written down.
        const auto full = [&](const fs::path& f) { return narrow(fs::path(f).make_preferred().wstring()); };
        const fs::path asi = p.root / "plugins/m.asi", old = p.root / "ModStore/trash/cut/moved/0.old", copy = p.mods / "ModStore/staging/cut/0", to = p.mods / "m.asi";
        for (int steps = 0; steps <= 2; steps++) {
            for (const fs::path& f : {old, copy}) fs::create_directories(f.parent_path());
            files::write(copy, "1");
            files::write(p.mods / "ModStore/journal.json", nlohmann::json{{"change", "cut"}, {"moves", nlohmann::json::array({nlohmann::json::array({full(asi), full(old)}), nlohmann::json::array({full(copy), full(to)})})}}.dump());
            if (steps > 0) fs::rename(asi, old);
            if (steps > 1) fs::rename(copy, to);
            library::start();
            CHECK(p.get("plugins/m.asi") == "1" && !fs::exists(to) && !fs::exists(p.mods / "ModStore/journal.json") && p.left("staging") == 0 && p.left("trash") == 0);
        }
        CHECK(turn(Base::ViceHook, back).ok && files::read(p.mods / "m.asi") == "1" && files::read(p.mods / "m.ini") == "x=mine" && files::read(p.mods / "m/wrote.json") == "its own" && !p.has("plugins/m.asi") && !p.has("plugins/m"));
    }
}

TEST("a VISE that isn't beside the game's program is told apart from one that can be used") {
    Port p(false, false);
    p.put("vise_core.dll", "core");
    vise::pretend(true);
    paths::initTo(p.mods, p.root / "native");
    vise::look();
    CHECK(vise::there() && !vise::reachable() && !vise::canBe() && vise::lies() == p.root && vise::told() == "not beside the game's program but in ..");
    p.put("native/vise_core.dll", "core");
    vise::look();
    CHECK(vise::reachable() && vise::lies().empty());
}

TEST("a VISE in the wrong folder is copied to the right one, with its mods, and the old one stays") {
    for (const fs::path& drive : drives()) {
        Port p(true, true, "0.9.5", drive);
        const auto away = [&] { paths::initTo(p.mods, p.root / "native"); vise::look(); };   // the classic version was used first, now the native one
        if (drive.empty()) vise::pretendApart(true);
        p.put("xinput1_4.dll", "loads vise_core");
        p.put("vise.ini", "[vise] mine");
        p.put("ViceHook.dll", "VISE's own hook");
        p.put("profiles/1.0.2.1.json", "profile");
        p.put("profiles/shaders/x.bin", "the port's");
        p.put("plugins/hand.asi", "by hand");
        p.put("plugins/hand.log", "noise");
        p.put("scripts/get.ps1", "a program");
        p.put("packages/a/b.bin", "b");
        p.put("tequila.exe", "the port's");
        p.put("native/other.dll", "the port's");
        CHECK(put("m", "1", {{"@vise/plugins/m.asi", "m1"}, {"@vise/own_folder/m.bin", "m2"}}).ok);
        away();
        // Loaded by something the store can't see: VISE lies beside the folder of mods, and only then the store knows where.
        const bool known = fs::exists(p.mods.parent_path() / "vise_core.dll");
        CHECK(!known && vise::lies().empty() && !vise::fixable());
        for (const auto& f : fs::directory_iterator(p.root))
            if (f.path().filename() != "native" && f.path().filename() != "elsewhere") fs::copy(f.path(), p.mods.parent_path() / f.path().filename(), fs::copy_options::recursive);
        away();
        CHECK(vise::lies() == p.mods.parent_path() && vise::fixable() && !vise::reachable());

        files::write(p.mods / "ViceHook.dll", "another hook");
        CHECK(!vise::fixable() && !library::copyVise().ok);
        fs::remove(p.mods / "ViceHook.dll");
        p.put("native/xinput1_4.dll", "something else");
        CHECK(!vise::fixable());
        fs::remove(p.root / "native/xinput1_4.dll");

        p.put("native/plugins/hand.asi", "not the same");
        p.put("native/plugins/vise-menu-settings.json", "settings that are there");
        files::write(p.mods.parent_path() / "plugins/vise-menu-settings.json", "older settings");
        const auto refused = library::copyVise();
        CHECK(!refused.ok && refused.error.find("hand.asi") != std::string::npos && p.get("native/plugins/hand.asi") == "not the same" && !p.has("native/vise_core.dll") && !p.has("native/scripts") && !p.has("native/ModStore/staging/x"));
        fs::remove(p.root / "native/plugins/hand.asi");

        installer::fixVise();
        CHECK(installer::finish(10000) && installer::of("vise").phase == installer::Phase::None && installer::fixed());
        CHECK(vise::reachable() && vise::lies().empty() && !vise::fixable() && vise::version() == "0.9.5" && vise::runsScripts());
        CHECK(p.get("native/xinput1_4.dll") == "loads vise_core" && p.get("native/vise.ini") == "[vise] mine" && p.get("native/plugins/hand.asi") == "by hand" && p.get("native/packages/a/b.bin") == "b" && p.get("native/profiles/1.0.2.1.json") == "profile");
        CHECK(p.get("native/plugins/m.asi") == "m1" && p.get("native/own_folder/m.bin") == "m2" && p.get("native/scripts/lib/ui_kit.luau") == "VISE's own" && p.get("native/plugins/vise-menu-settings.json") == "settings that are there");
        bool named = false;
        for (const auto& f : fs::directory_iterator(p.root / "native")) named = named || f.path().filename() == "ViceHook.dll";
        CHECK(named && p.get("native/ViceHook.dll") == "VISE's own hook");
        CHECK(!p.has("native/plugins/hand.log") && !p.has("native/scripts/get.ps1") && !p.has("native/profiles/shaders") && !p.has("native/tequila.exe") && p.get("native/other.dll") == "the port's");
        CHECK(files::read(p.mods.parent_path() / "vise_core.dll") == "core" && files::read(p.mods.parent_path() / "plugins/hand.asi") == "by hand" && !fs::exists(p.mods / "ModStore/journal.json"));
        library::start();
        CHECK(library::whole(*library::now()->find("m")) && !p.has("native/ModStore") && put("new", "1", {{"@vise/plugins/new.asi", "n"}}).ok && p.get("native/plugins/new.asi") == "n" && library::remove("m").ok && !p.has("native/own_folder"));
    }
}

TEST("no mod may put anything into the store's own folder beside the game") {
    CHECK(!allowed("@vise/ModStore/trash/a.txt") && !allowed("@vise/modstore/a.asi") && allowed("@vise/plugins/a.asi"));
}

TEST("scripts that ViceHook runs are turned off too, also those from an older store") {
    Port p(false, false);
    CHECK(put("s", "1", {{"scripts/s.luau", "s"}, {"scripts/lib/s.luau", "l"}}).ok && put("lone", "1", {{"lone.asi", "a"}, {"lone.txt", "t"}}).ok);
    CHECK(library::enable({"s", "lone"}, false).ok && !p.has("mods/scripts/s.luau") && p.has("mods/scripts/s.luau.disabled") && p.has("mods/lone.asi.disabled") && p.has("mods/lone.txt"));
    CHECK(library::enable({"s", "lone"}, true).ok && p.get("mods/scripts/s.luau") == "s" && p.get("mods/lone.asi") == "a");
    // 0.19 wrote it down as off without having touched the scripts.
    auto j = nlohmann::json::parse(p.get("mods/ModStore/installed.json"));
    for (auto& m : j["mods"]) { m.erase("all"); if (m["id"] == "s") m["disabled"] = true; }
    p.put("mods/ModStore/installed.json", j.dump());
    library::start();
    CHECK(library::enable({"s"}, true).ok && p.get("mods/scripts/s.luau") == "s" && library::enable({"s"}, false).ok && !p.has("mods/scripts/s.luau"));
    CHECK(library::remove("s").ok && !p.has("mods/scripts"));
}

TEST("a change in VISE's folders that is cut short is undone, and nothing else beside the game is touched") {
    Port p;
    p.put("vodka.exe.moved", "a program");
    p.put("mods/ModStore/trash/1/@vise/scripts/a.luau.old", "old");
    const auto path = [&](const char* f) { return narrow((p.root / f).make_preferred().wstring()); };
    p.put("scripts/b.luau", "new");
    nlohmann::json moves = nlohmann::json::array();
    for (const auto& [from, to] : std::vector<std::pair<const char*, const char*>>{{"scripts/a.luau", "mods/ModStore/trash/1/@vise/scripts/a.luau.old"}, {"mods/ModStore/staging/b/@vise/scripts/b.luau", "scripts/b.luau"}, {"vodka.exe", "vodka.exe.moved"}})
        moves.push_back(nlohmann::json::array({path(from), path(to)}));
    p.put("mods/ModStore/journal.json", nlohmann::json{{"change", "1"}, {"moves", moves}}.dump());
    library::start();
    CHECK(p.get("scripts/a.luau") == "old" && !p.has("scripts/b.luau") && !p.has("vodka.exe") && p.has("vodka.exe.moved") && !p.has("mods/ModStore/journal.json"));

    // A file that can't be moved: all of it stays as it was, on both sides.
    CHECK(put("m", "1", {{"m.asi", "1"}, {"@vise/plugins/m.asi", "1"}}).ok);
    const HANDLE held = CreateFileW((p.root / "plugins/m.asi").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(!put("m", "2", {{"m.asi", "2"}, {"@vise/plugins/m.asi", "2"}}).ok && p.get("mods/m.asi") == "1" && p.get("plugins/m.asi") == "1" && library::now()->find("m")->version == "1");
    CHECK(!library::enable({"m"}, false).ok && p.has("mods/m.asi"));
    CloseHandle(held);
    CHECK(library::remove("m").ok && !p.has("plugins/m.asi"));
}

TEST("VISE's own files are never replaced or taken away") {
    Port p;
    CHECK(vise::own("@vise/scripts/lib/ui_kit.luau") && vise::own("@vise/Plugins/VISE-luau.asi") && !vise::own("@vise/plugins/vise-tobii.asi") && !vise::own("@vise/scripts/lib/big_w.luau") && !vise::own("scripts/lib/ui_kit.luau"));
    CHECK(!put("a", "1", {{"@vise/scripts/a.luau", "a"}, {"@vise/scripts/lib/ui_kit.luau", "its copy"}}).ok && p.get("scripts/lib/ui_kit.luau") == "VISE's own");   // not without asking even here
    CHECK(put("b", "1", {{"@vise/scripts/lib/shop.luau", "brought along"}, {"@vise/scripts/b.luau", "b"}}).ok);   // an old VISE didn't have it
    p.put("scripts/lib/shop.luau", "from a new VISE");
    CHECK(library::remove("b").ok && p.get("scripts/lib/shop.luau") == "from a new VISE" && !p.has("scripts/b.luau"));
}

TEST("mods set up for ViceHook are noticed when the player gets VISE") {
    Port p;
    CHECK(put("plugin", "1.0", {{"plugin.asi", "a"}, {"plugin.ini", "i"}}).ok);   // as it was put in for ViceHook
    const auto l = list({{"vicehook", {"{mods}/"}}, {"plugin", {"{exe}/plugins/"}}, {"plain", {"{mods}/"}}});
    CHECK(put("plain", "1.0", {{"p.asi", "p"}}).ok && installer::updates(*l).empty() && installer::behind(*l) == 1);
    installer::use(*l);
    CHECK(installer::finish(5000) && installer::behind(*l) == 0);
    CHECK(!p.has("mods/plugin.asi") && !p.has("mods/plugin.ini") && p.get("plugins/plugin.asi") == "a" && p.get("plugins/plugin.ini") == "i" && p.has("mods/p.asi"));
}
