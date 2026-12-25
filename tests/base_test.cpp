// VISE or ViceHook: choosing one, mixing mods of both, and going from one to the other. The downloads are there already.
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <map>
#include <random>
#include <set>
#include "core/files.h"
#include "core/hash.h"
#include "core/paths.h"
#include "core/pe.h"
#include "core/strings.h"
#include "core/text.h"
#include "miniz/miniz.h"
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
using json = nlohmann::json;

namespace {
using Content = std::vector<std::pair<std::string, std::string>>;
std::string zipOf(const Content& content) {
    mz_zip_archive z{};
    mz_zip_writer_init_heap(&z, 0, 0);
    for (const auto& [path, data] : content) mz_zip_writer_add_mem(&z, path.c_str(), data.data(), data.size(), 1);
    void* data = nullptr;
    size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&z, &data, &size);
    std::string out(static_cast<char*>(data), size);
    mz_free(data);
    mz_zip_writer_end(&z);
    return out;
}
struct Entry {
    std::string id;
    std::vector<std::pair<std::string, std::string>> needs;   // id, and the oldest
    std::vector<std::pair<std::string, std::string>> rules;
    Content content;
    std::string version = "1.0";
};
const std::vector<Entry>& all() {
    static const std::vector<Entry> list{
        {"vise", {}, {{"v/xinput1_4.dll", "{exe}/"}, {"v/vise_core.dll", "{exe}/"}, {"v/ViceHook.dll", "{exe}/"}, {"v/vise.ini", "{exe}/"}, {"v/vise-bundle.json", "{exe}/"}, {"v/plugins/*.asi", "{exe}/plugins/"},
            {"v/scripts/lib/**", "{exe}/scripts/lib/"}, {"v/profiles/**", "{exe}/profiles/"}},
            {{"v/xinput1_4.dll", "loads vise_core"}, {"v/vise_core.dll", "core"}, {"v/ViceHook.dll", "vise's hook"}, {"v/vise.ini", "[vise]"}, {"v/vise-bundle.json", R"({"version":"0.9.10"})"}, {"v/plugins/vise-luau.asi", "luau"},
             {"v/plugins/vise-menu.asi", "menu"}, {"v/scripts/lib/ui_kit.luau", "kit"}, {"v/scripts/lib/shop.luau", "shop"}, {"v/profiles/a.json", "{}"}}, "0.9.10"},
        {"vicehook", {}, {{"bin/ViceHook.dll", "{mods}/"}, {"bin/ViceMenu.asi", "{mods}/"}}, {{"bin/ViceHook.dll", "the hook"}, {"bin/ViceMenu.asi", "its menu"}, {"bin/ViceLuau.asi", "its luau"}}, "0.33.2"},
        {"plain", {}, {{"p.dll", "{mods}/"}, {"p/**", "{mods}/p/"}}, {{"p.dll", "p"}, {"p/a.txt", "a"}}},
        {"hud", {{"vicehook", "0.10.0"}}, {{"Hud.asi", "{mods}/"}, {"Hud.ini", "{mods}/"}}, {{"Hud.asi", "hud"}, {"Hud.ini", "size=1"}}},
        {"trainer", {{"vicehook", ""}}, {{"T.asi", "{mods}/"}, {"T/**", "{mods}/T/"}}, {{"T.asi", "trainer"}, {"T/menu.json", "{}"}, {"T/img/a.png", "png"}}},
        {"addon", {{"trainer", ""}}, {{"add/**", "{mods}/T/add/"}}, {{"add/x.json", "x"}}},                      // for the trainer: goes where that goes
        {"direct", {{"vicehook", ""}}, {{"mods/**", "{mods}/"}}, {{"mods/Direct.dll", "loaded by the game"}, {"mods/Direct/a.bin", "d"}}},   // stays in mods
        {"newer", {{"vicehook", "0.31.0"}}, {{"N.asi", "{mods}/"}}, {{"N.asi", "newer"}}},
        {"lua", {{"vicehook", ""}}, {{"s/**", "{mods}/scripts/s/"}}, {{"s/main.lua", "lua"}}},                  // only on ViceHook
        {"cam", {{"vise", "0.8.0"}}, {{"Cam.asi", "{exe}/plugins/"}, {"cam/**", "{exe}/plugins/cam/"}}, {{"Cam.asi", "cam"}, {"cam/set.ini", "a=1"}}},
        {"jobs", {{"vise", "0.9.5"}}, {{"jobs.luau", "{exe}/scripts/"}, {"lib/**", "{exe}/scripts/lib/jobs/"}}, {{"jobs.luau", "print(1)"}, {"lib/j.luau", "return 1"}}},
        {"city", {{"vise", ""}}, {{"stream/**", "{exe}/mods/stream/"}, {"c.luau", "{exe}/scripts/"}}, {{"stream/a.ytyp", "map"}, {"c.luau", "return 2"}}},   // only on VISE
        {"mixed", {{"vise", ""}}, {{"M.asi", "{exe}/plugins/"}, {"M.dll", "{mods}/"}}, {{"M.asi", "mixed"}, {"M.dll", "its dll"}}},
        {"both", {{"vise", ""}, {"vicehook", ""}}, {{"B.asi", "{mods}/"}, {"BP.asi", "{exe}/plugins/"}}, {{"B.asi", "b"}, {"BP.asi", "bp"}}},
        {"kit", {{"vise", ""}}, {{"kit.luau", "{exe}/scripts/"}, {"lib/ui_kit.luau", "{exe}/scripts/lib/"}}, {{"kit.luau", "return 3"}, {"lib/ui_kit.luau", "its own copy"}}},
    };
    return list;
}
struct World {
    fs::path root, mods;
    std::shared_ptr<const Catalogue> any;
    explicit World(bool apart = false) {
        static int n;
        root = fs::temp_directory_path() / ("modstore-base-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++n));
        mods = root / (apart ? "elsewhere/mods" : "mods");
        fs::create_directories(mods);
        paths::initTo(mods, root);
        vise::look();
        library::start();
        json list = json::array();
        for (const Entry& e : all()) {
            json needs = json::array(), rules = json::array();
            for (const auto& [id, least] : e.needs) needs.push_back(least.empty() ? json{{"id", id}} : json{{"id", id}, {"min", least}});
            for (const auto& [from, to] : e.rules) rules.push_back({{"from", from}, {"to", to}});
            const std::string data = zipOf(e.content), sha = hash::sha256(std::string_view(data));
            m_data[e.id] = {sha, data};
            json version{{"version", e.version}, {"released", "2026-12-20"}, {"install", rules}, {"asset", {{"url", "https://github.com/a/b/" + e.id + ".zip"}, {"sha256", sha}, {"size", data.size()}}}};
            if (e.id == "vise") version["provides"] = {{{"id", "vicehook"}, {"version", "0.20.0"}}};
            list.push_back({{"id", e.id}, {"name", e.id}, {"requires", needs}, {"versions", {version}}});
        }
        std::string error;
        any = parse(json{{"schema", 1}, {"mods", list}}.dump(), error);
        fill();
    }
    ~World() { installer::finish(10000); vise::look(); test::removeAll(root); }
    void fill() const { for (const auto& [id, one] : m_data) if (const fs::path f = mods / "ModStore" / "downloads" / one.first; !fs::exists(f)) files::write(f, one.second); }
    void lose(const char* id) const { fs::remove(mods / "ModStore" / "downloads" / m_data.at(id).first); }
    std::shared_ptr<const Catalogue> list() const { return side(*any, vise::reachable()); }
    std::shared_ptr<const Catalogue> list(Base b) const { return side(*any, b == Base::Vise); }
    void put(const std::string& place, std::string_view data) const { files::write(root / fs::path(wide(place)), data); }
    std::string get(const std::string& place) const { return files::read(root / fs::path(wide(place))).value_or("(none)"); }
    bool has(const std::string& place) const { return fs::exists(root / fs::path(wide(place))); }
    // As the pages do it: the first mod that needs one of the two comes with a choice, and one that runs only there with a change.
    bool install(const char* id, Base choice = Base::None, bool anyway = true) const {
        fill();
        const auto from = choice == Base::None ? list() : list(choice);
        const Mod* m = from->find(id);
        installer::install(*from, *m, {.anyway = anyway, .base = choice});
        return installer::finish(20000) && installer::of(id).phase == installer::Phase::None;
    }
    bool use(Base to) const {
        fill();
        installer::use(*list(to));
        return installer::finish(20000) && installer::of(idOf(to)).phase == installer::Phase::None;
    }
    std::map<std::string, std::string> files() const {   // all but the store's own
        std::map<std::string, std::string> out;
        for (const auto& f : fs::recursive_directory_iterator(root)) {
            const std::string name = narrow(f.path().lexically_relative(root).generic_wstring());
            if (name.find("ModStore") != std::string::npos) continue;
            out[name] = f.is_directory() ? "(folder)" : ms::files::read(f.path()).value_or("(unreadable)");
        }
        return out;
    }
private:
    std::map<std::string, std::pair<std::string, std::string>> m_data;
};
const Installed* is(const char* id) { static std::shared_ptr<const Library> l; l = library::now(); return l->find(id); }

// What has to hold at any time, whatever the player did. "" when it does.
std::string wrong(const World& w) {
    const auto l = library::now();
    std::set<std::string> known;
    for (const Installed& m : l->mods)
        for (const PlacedFile& f : m.files) {
            const std::string now = library::fileNow(m, f);
            if (!fs::exists(library::where(now)) && !now.ends_with(".ini")) return m.id + " has lost " + now;
            known.insert(placeKey(now));
        }
    if (w.has("vise_core.dll") && fs::exists(w.mods / "ViceHook.dll")) return "both are on";
    const Base now = base();
    for (const Installed& m : l->mods) {
        const Mod* x = w.list()->find(m.id);
        if (m.disabled || !x || !x->leans() || isPart(m.id) || now == Base::None) continue;
        if (x->elsewhere) return m.id + " is on and can't run";
        if (m.on != now) return m.id + " is in the wrong place";
        for (const Need& n : x->needs)
            if (const Installed* other = l->find(n.id); n.id != "vise" && n.id != "vicehook" && other && other->disabled && other->parked) return m.id + " runs without " + n.id;
        if ((m.id == "jobs" || m.id == "kit") && now == Base::ViceHook && (!l->find("viceluau") || l->find("viceluau")->disabled || !l->find("vise-modules") || l->find("vise-modules")->disabled)) return m.id + " has nothing to run its scripts";
    }
    return "";
}
}  // namespace

TEST("base: with neither, both can be chosen, and the list shows what runs on each") {
    World w;
    CHECK(base() == Base::None && vise::canBe() && w.any && !w.any->vise);
    const auto hook = w.list(Base::ViceHook), vise = w.list(Base::Vise);
    CHECK(vise->vise && vise->other == hook.get() && hook->other == vise.get() && vise->bridge == "0.20.0");
    CHECK(hook->mods.size() - 2 == vise->mods.size());   // ViceLuau and the modules are only on one side
    std::string there, here;
    for (const Mod& m : hook->mods) if (m.elsewhere) here += m.id + " ";
    for (const Mod& m : vise->mods) if (m.elsewhere) there += m.id + " ";
    CHECK(here == "vise city " && there == "vicehook lua ");
    CHECK(hook->find("addon")->hook && hook->find("trainer")->hook && !hook->find("plain")->leans() && hook->find("both")->vise && !hook->find("both")->hook);
    CHECK(vise->find("hud")->newest().rules[0].to == "@vise/plugins/" && vise->find("addon")->newest().rules[0].to == "@vise/plugins/T/add/" && vise->find("plain")->newest().rules[0].to.empty());
    CHECK(vise->find("mixed")->newest().rules[1].to.empty() && vise->find("both")->newest().rules[0].to == "@vise/plugins/");
    CHECK(wantsNewer(*vise, *vise->find("newer")) && !wantsNewer(*vise, *vise->find("hud")) && wantsNewer(*hook, *hook->find("jobs")) && !wantsNewer(*hook, *hook->find("newer")));
    CHECK(w.install("plain") && base() == Base::None && wrong(w).empty());   // a mod that needs neither brings neither
    CHECK(!w.has("vise_core.dll") && !w.has("mods/ViceHook.dll"));
}

TEST("base: nothing installed, a mod made for VISE") {
    for (const bool apart : {false, true}) {
        World w(apart);
        CHECK(w.install("cam", Base::Vise) && base() == Base::Vise && wrong(w).empty());
        CHECK(w.get("vise_core.dll") == "core" && w.get("xinput1_4.dll") == "loads vise_core" && w.get("ViceHook.dll") == "vise's hook" && w.get("plugins/Cam.asi") == "cam" && w.get("plugins/cam/set.ini") == "a=1" && w.get("scripts/lib/shop.luau") == "shop");
        CHECK(!fs::exists(w.mods / "ViceHook.dll") && is("vise") && !is("vise")->asked && !is("vise")->disabled && is("cam")->asked && !is("vicehook"));
        CHECK(vise::version() == "0.9.10" && library::waits("cam") && library::waits("vise") && !library::applies("cam"));
        library::start();
        CHECK(is("vise") && is("vise")->files.size() == 10 && is("cam")->on == Base::Vise && !library::waits("cam") && w.list()->vise);
    }
    World w;   // the same one on ViceHook
    CHECK(w.install("jobs", Base::ViceHook) && base() == Base::ViceHook && wrong(w).empty());
    CHECK(w.get("mods/ViceHook.dll") == "the hook" && w.get("mods/ViceLuau.asi") == "its luau" && w.get("mods/scripts/jobs.luau") == "print(1)" && w.get("mods/scripts/lib/jobs/j.luau") == "return 1" && w.get("mods/scripts/lib/shop.luau") == "shop" && !w.has("vise_core.dll"));
}

TEST("base: nothing installed, a mod made for ViceHook") {
    World w;
    CHECK(w.install("hud", Base::ViceHook) && base() == Base::ViceHook && wrong(w).empty());
    CHECK(w.get("mods/ViceHook.dll") == "the hook" && w.get("mods/Hud.asi") == "hud" && !w.has("plugins") && !is("hud")->disabled && !is("vicehook")->disabled);
    World v;   // and the same one on VISE
    CHECK(v.install("hud", Base::Vise) && base() == Base::Vise && wrong(v).empty() && v.get("plugins/Hud.asi") == "hud" && v.get("plugins/Hud.ini") == "size=1" && !v.has("mods/Hud.asi") && !v.has("mods/ViceHook.dll"));
    CHECK(v.install("trainer") && v.install("addon") && v.get("plugins/T/img/a.png") == "png" && v.get("plugins/T/add/x.json") == "x" && wrong(v).empty());
    CHECK(v.install("direct") && v.get("mods/Direct.dll") == "loaded by the game" && v.get("mods/Direct/a.bin") == "d" && !v.has("plugins/Direct.dll"));   // the game loads that one itself
}

TEST("base: a mod of the other one is installed on the one that is there, never beside it") {
    World w;
    CHECK(w.install("cam", Base::Vise) && w.install("hud") && w.get("plugins/Hud.asi") == "hud" && !w.has("mods/ViceHook.dll") && wrong(w).empty());
    CHECK(w.list()->find("lua")->elsewhere && w.list()->find("vicehook")->elsewhere && installer::outline(*w.list(), *w.list()->find("hud")).mods.size() == 1);
    installer::install(*w.list(Base::ViceHook), *w.list(Base::ViceHook)->find("vicehook"));   // without a change: refused
    CHECK(installer::finish(5000) && installer::of("vicehook").phase == installer::Phase::Failed && !w.has("mods/ViceHook.dll"));
    installer::cancel("vicehook");
    World h;
    CHECK(h.install("hud", Base::ViceHook) && h.install("cam") && h.get("mods/Cam.asi") == "cam" && !h.has("vise_core.dll") && wrong(h).empty());
    installer::install(*h.list(Base::Vise), *h.list(Base::Vise)->find("vise"));
    CHECK(installer::finish(5000) && installer::of("vise").phase == installer::Phase::Failed && !h.has("vise_core.dll") && !is("vise"));
    installer::cancel("vise");
}

TEST("base: there and back again, everything goes along") {
    for (const bool apart : {false, true}) {
        World w(apart);
        w.put("xinput1_4.dll", "the loader of ViceHook");   // as Kerosene's installer leaves it beside Vodka
        for (const char* id : {"plain", "hud", "trainer", "addon", "direct", "newer", "lua", "cam", "jobs", "mixed", "both"}) CHECK(w.install(id, base() == Base::None ? Base::ViceHook : Base::None));
        CHECK(wrong(w).empty());
        files::write(w.mods / "Hud.ini", "size=9");              // settings of the player
        files::write(w.mods / "T/saved/outfit.json", "mine");    // what the mod wrote itself
        files::write(w.mods / "Cam.ini", "zoom=3");
        CHECK(library::enable({"cam"}, false).ok);               // by the player: stays off
        auto before = w.files();
        const installer::Shift s = installer::shift(*w.list(Base::Vise));
        CHECK(s.parts.size() == 1 && s.parts[0]->id == "vise" && s.carried == 8 && s.parked == std::vector<std::string>{"lua"} && s.doubtful == std::vector<std::string>{"newer"} && s.woken.empty() && s.left.empty());
        CHECK(w.use(Base::Vise) && base() == Base::Vise && wrong(w).empty());
        CHECK(w.get("xinput1_4.dll") == "loads vise_core" && w.get("xinput1_4.dll.aside") == "the loader of ViceHook");
        CHECK(w.get("plugins/Hud.ini") == "size=9" && w.get("plugins/T/saved/outfit.json") == "mine" && w.get("plugins/Cam.ini") == "zoom=3" && w.get("plugins/Cam.asi.disabled") == "cam" && w.get("scripts/jobs.luau") == "print(1)");
        CHECK(!fs::exists(w.mods / "T") && !fs::exists(w.mods / "ViceHook.dll") && !fs::exists(w.mods / "ViceLuau.asi") && !fs::exists(w.mods / "scripts/s/main.lua") && fs::exists(w.mods / "Direct.dll") && fs::exists(w.mods / "M.dll"));
        CHECK(is("lua")->disabled && is("lua")->parked && is("cam")->disabled && !is("cam")->parked && library::waits("hud") && !library::applies("hud"));
        library::start();
        CHECK(is("lua")->parked && installer::updates(*w.list()).empty() && installer::behind(*w.list()) == 0);
        const installer::Shift back = installer::shift(*w.list(Base::ViceHook));
        CHECK(back.parts.empty() && back.carried == 8 && back.woken == std::vector<std::string>{"lua"} && back.parked.empty() && back.doubtful == std::vector<std::string>{"jobs"});
        CHECK(w.use(Base::ViceHook) && base() == Base::ViceHook && wrong(w).empty());
        auto after = w.files();
        for (auto i = after.begin(); i != after.end();) i = i->first.ends_with(".disabled") && !before.contains(i->first) ? after.erase(i) : i->second == "(folder)" ? after.erase(i) : std::next(i);
        std::erase_if(before, [](const auto& f) { return f.second == "(folder)"; });
        CHECK(after == before);   // VISE sleeps beside the game, and all the rest is as it was
        // Without anything of the store it is as before the store came.
        for (const auto l = library::now(); const Installed& m : l->mods) CHECK(library::remove(m.id).ok);
        auto left = w.files();
        std::erase_if(left, [](const auto& f) { return f.second == "(folder)"; });
        const std::string at = apart ? "elsewhere/mods/" : "mods/";
        CHECK((left == std::map<std::string, std::string>{{"xinput1_4.dll", "the loader of ViceHook"}, {at + "Hud.ini", "size=9"}, {at + "Cam.ini", "zoom=3"}, {at + "T/saved/outfit.json", "mine"}}));
    }
}

TEST("base: a mod that runs only on the other one takes the change with it") {
    World w;
    CHECK(w.install("hud", Base::ViceHook) && w.install("city", Base::Vise) && base() == Base::Vise && wrong(w).empty());
    CHECK(w.get("mods/stream/a.ytyp") == "map" && w.get("scripts/c.luau") == "return 2" && w.get("plugins/Hud.asi") == "hud");
    CHECK(w.install("lua", Base::ViceHook) && base() == Base::ViceHook && wrong(w).empty() && is("city")->parked && !w.has("mods/stream/a.ytyp") && w.has("mods/stream/a.ytyp.disabled") && w.get("mods/scripts/s/main.lua") == "lua");
    CHECK(w.use(Base::Vise) && w.get("mods/stream/a.ytyp") == "map" && !is("city")->disabled && is("lua")->parked && wrong(w).empty());
    CHECK(library::remove("vise").ok && base() == Base::None && !w.has("vise_core.dll") && !w.has("scripts/lib"));
    CHECK(w.install("cam", Base::ViceHook) && base() == Base::ViceHook && is("city")->parked && w.has("mods/Hud.asi") && wrong(w).empty());
}

TEST("base: a change that fails leaves everything as it was") {
    World w;
    w.put("xinput1_4.dll", "the loader of ViceHook");
    CHECK(w.install("hud", Base::ViceHook) && w.install("trainer") && w.install("jobs"));
    const auto before = w.files();
    const auto same = [&] { return w.files() == before && base() == Base::ViceHook && !is("vise") && !is("hud")->disabled && wrong(w).empty(); };
    // A file the game holds on to.
    for (const char* held : {"mods/T.asi", "mods/T/img/a.png", "mods/ViceHook.dll", "xinput1_4.dll"}) {
        const HANDLE h = CreateFileW((w.root / held).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(!w.use(Base::Vise) && installer::of("vise").phase == installer::Phase::Failed && !installer::of("vise").error.empty());
        CloseHandle(h);
        installer::cancel("vise");
        CHECK(same());
    }
    // A download that isn't the one of the list, and a zip that is cut off.
    w.fill();
    w.put("mods/ModStore/downloads/" + w.list(Base::Vise)->find("cam")->newest().sha256, "x");
    // The power goes in the middle: the journal is there, half of the moves are done.
    CHECK(w.use(Base::Vise) && base() == Base::Vise);
    CHECK(w.use(Base::ViceHook) && base() == Base::ViceHook && wrong(w).empty() && w.get("xinput1_4.dll") == "the loader of ViceHook");
}

TEST("base: the power goes in the middle of a change") {
    for (int cut = 0; cut < 14; cut++) {
        World w;
        w.put("xinput1_4.dll", "the loader of ViceHook");
        CHECK(w.install("hud", Base::ViceHook) && w.install("jobs") && w.use(Base::Vise) && w.use(Base::ViceHook));
        const auto before = w.files();
        const std::string record = w.get("mods/ModStore/installed.json");
        CHECK(w.use(Base::Vise));
        const auto after = w.files();
        // Written down as it would have been, with the first `cut` moves done: the files that differ, moved by hand.
        json moves = json::array();
        std::vector<std::pair<std::string, std::string>> pairs{{"mods/ViceHook.dll", "mods/ViceHook.dll.disabled"}, {"mods/ViceMenu.asi", "mods/ViceMenu.asi.disabled"}, {"mods/ViceLuau.asi", "mods/ViceLuau.asi.disabled"}, {"xinput1_4.dll", "xinput1_4.dll.aside"},
            {"xinput1_4.dll.disabled", "xinput1_4.dll"}, {"vise_core.dll.disabled", "vise_core.dll"}, {"ViceHook.dll.disabled", "ViceHook.dll"}, {"plugins/vise-luau.asi.disabled", "plugins/vise-luau.asi"}, {"plugins/vise-menu.asi.disabled", "plugins/vise-menu.asi"},
            {"mods/Hud.asi", "plugins/Hud.asi"}, {"mods/Hud.ini", "plugins/Hud.ini"}, {"mods/scripts/jobs.luau", "scripts/jobs.luau"}, {"mods/scripts/lib/jobs/j.luau", "scripts/lib/jobs/j.luau"}};
        CHECK(w.use(Base::ViceHook) && w.files() == before);
        const auto full = [&](const std::string& f) { return narrow((w.root / fs::path(wide(f))).make_preferred().wstring()); };
        for (const auto& [from, to] : pairs) moves.push_back(json::array({full(from), full(to)}));
        for (int i = 0; i < cut && i < static_cast<int>(pairs.size()); i++) {
            fs::create_directories((w.root / pairs[i].second).parent_path());
            CHECK(MoveFileExW((w.root / pairs[i].first).c_str(), (w.root / pairs[i].second).c_str(), 0));
        }
        w.put("mods/ModStore/journal.json", json{{"change", "cut"}, {"moves", moves}}.dump());
        vise::look();
        library::start();
        vise::look();
        auto now = w.files();
        for (auto i = now.begin(); i != now.end();) i = i->second == "(folder)" && !before.contains(i->first) ? now.erase(i) : std::next(i);
        CHECK(now == before && base() == Base::ViceHook && wrong(w).empty());
        CHECK(w.use(Base::Vise) && base() == Base::Vise && wrong(w).empty());
    }
}

TEST("base: what was put in by hand is used, turned off and given back, never replaced") {
    World w;   // VISE by hand
    for (const auto& [place, data] : Content{{"xinput1_4.dll", "loads vise_core"}, {"vise_core.dll", "my core"}, {"ViceHook.dll", "my bridge"}, {"vise-bundle.json", R"({"version":"0.9.8"})"}, {"vise.ini", "mine"}, {"plugins/vise-luau.asi", "l"}, {"plugins/Own.asi", "own"}}) w.put(place, data);
    vise::look();
    CHECK(base() == Base::Vise && vise::byHand(true).size() == 3 && vise::byHand(false).empty() && vise::version() == "0.9.8" && w.list()->vise);
    CHECK(w.install("cam") && w.install("hud") && !is("vise") && w.get("vise_core.dll") == "my core" && w.get("plugins/Cam.asi") == "cam" && wrong(w).empty());
    CHECK(w.use(Base::ViceHook) && base() == Base::ViceHook && w.get("vise_core.dll.disabled") == "my core" && w.get("xinput1_4.dll.disabled") == "loads vise_core" && !w.has("ViceHook.dll") && w.get("vise.ini") == "mine" && w.get("mods/Hud.asi") == "hud" && w.get("plugins/Own.asi") == "own" && wrong(w).empty());
    CHECK(vise::byHand(false).size() == 3 && installer::shift(*w.list(Base::Vise)).parts.empty());
    CHECK(w.use(Base::Vise) && !is("vise") && w.get("vise_core.dll") == "my core" && w.get("ViceHook.dll") == "my bridge" && w.get("plugins/Hud.asi") == "hud" && wrong(w).empty());
    CHECK(library::remove("cam").ok && library::remove("hud").ok && w.get("vise_core.dll") == "my core" && w.get("plugins/Own.asi") == "own");

    World h;   // ViceHook by hand, with a mod by hand
    h.put("mods/ViceHook.dll", "my hook");
    h.put("mods/Mine.asi", "mine");
    h.put("mods/Kerosene/set.json", "x");
    library::start();
    CHECK(base() == Base::ViceHook && h.install("hud") && !is("vicehook"));
    const installer::Shift s = installer::shift(*h.list(Base::Vise));
    CHECK(s.left == std::vector<std::string>{"Mine.asi"} && s.carried == 1);
    CHECK(h.use(Base::Vise) && h.get("mods/ViceHook.dll.disabled") == "my hook" && h.get("mods/Mine.asi") == "mine" && h.get("mods/Kerosene/set.json") == "x" && wrong(h).empty());
    CHECK(h.use(Base::ViceHook) && h.get("mods/ViceHook.dll") == "my hook" && !is("vicehook") && h.get("mods/Hud.asi") == "hud" && wrong(h).empty());

    World b;   // both by hand, which crashes: either can be kept
    b.put("mods/ViceHook.dll", "my hook");
    b.put("vise_core.dll", "my core");
    b.put("xinput1_4.dll", "something else");   // not VISE's: stays
    vise::look();
    library::start();
    CHECK(installer::bothHooks() && base() == Base::Vise && vise::byHand(true).size() == 1);
    CHECK(b.use(Base::ViceHook) && !installer::bothHooks() && base() == Base::ViceHook && b.get("xinput1_4.dll") == "something else" && b.get("vise_core.dll.disabled") == "my core");
    CHECK(b.use(Base::Vise) && !installer::bothHooks() && b.get("vise_core.dll") == "my core" && b.has("mods/ViceHook.dll.disabled"));
}

TEST("base: an older store's mods, and a VISE that came or went without the store") {
    World w;
    CHECK(w.install("hud", Base::ViceHook) && w.install("jobs"));
    json j = json::parse(w.get("mods/ModStore/installed.json"));   // as 0.19.3 wrote it
    for (auto& m : j["mods"]) { m.erase("on"); m.erase("parked"); m.erase("all"); }
    w.put("mods/ModStore/installed.json", j.dump());
    library::start();
    CHECK(is("hud")->on == Base::ViceHook && installer::behind(*w.list()) == 0 && wrong(w).empty());
    w.put("vise_core.dll", "core");      // by its own installer, next to ViceHook
    w.put("xinput1_4.dll", "loads vise_core");
    vise::look();
    library::start();
    CHECK(base() == Base::Vise && installer::bothHooks() && installer::behind(*w.list()) == 2);
    CHECK(w.use(Base::Vise) && installer::behind(*w.list()) == 0 && !installer::bothHooks() && !w.has("mods/ViceHook.dll") && w.get("plugins/Hud.asi") == "hud" && w.get("scripts/jobs.luau") == "print(1)" && wrong(w).empty());
    fs::remove(w.root / "vise_core.dll");   // and taken away by hand
    fs::remove(w.root / "xinput1_4.dll");
    vise::look();
    library::start();
    CHECK(base() == Base::None && installer::updates(*w.list()).empty() && w.install("cam", Base::ViceHook) && base() == Base::ViceHook && w.get("mods/Hud.asi") == "hud" && w.has("mods/ViceHook.dll") && wrong(w).empty());
}

TEST("base: turning one of the two off, updating and going back work on either side") {
    World w;
    CHECK(w.install("cam", Base::Vise) && library::enable({"vise"}, false).ok && base() == Base::None && !w.has("xinput1_4.dll") && !w.has("plugins/vise-luau.asi"));
    CHECK(w.install("hud", Base::Vise) && base() == Base::Vise && !is("vise")->disabled && w.get("scripts/lib/shop.luau") == "shop" && wrong(w).empty());
    json j = json::parse(w.get("mods/ModStore/installed.json"));   // as if they were older
    for (auto& m : j["mods"]) if (m["id"] == "hud" || m["id"] == "vise") { m["version"] = "0.1"; m["released"] = "2026-12-01"; }
    w.put("mods/ModStore/installed.json", j.dump());
    library::start();
    CHECK(installer::updates(*w.list()).size() == 2);
    CHECK(w.install("hud") && w.install("vise") && is("hud")->version == "1.0" && is("vise")->version == "0.9.10" && installer::updates(*w.list()).empty() && base() == Base::Vise && wrong(w).empty());
    CHECK(is("hud")->on == Base::Vise);
}

TEST("base: a mod's own copy of a part of VISE doesn't replace that part") {
    World w;
    CHECK(w.install("kit", Base::Vise) && w.get("scripts/lib/ui_kit.luau") == "kit" && w.get("scripts/kit.luau") == "return 3" && is("kit")->files.size() == 1 && wrong(w).empty());
    CHECK(w.use(Base::ViceHook) && w.get("mods/scripts/kit.luau") == "return 3" && w.get("mods/scripts/lib/ui_kit.luau") == "kit" && wrong(w).empty());
    CHECK(w.use(Base::Vise) && library::remove("kit").ok && w.get("scripts/lib/ui_kit.luau") == "kit");
}

TEST("base: the functions a plugin takes are read from its file") {
    const std::string kernel = files::read(L"C:\\Windows\\System32\\kernel32.dll", 32u << 20).value_or("");
    wchar_t me[MAX_PATH];
    GetModuleFileNameW(nullptr, me, MAX_PATH);
    const std::string self = files::read(me, 64u << 20).value_or("");
    const auto gives = pe::exports(kernel);
    const auto takes = pe::imports(self, "kernel32.DLL");
    CHECK(gives.contains("CreateFileW") && gives.size() > 1000 && takes.size() > 50 && std::find(takes.begin(), takes.end(), "MoveFileExW") != takes.end() && pe::imports(self, "ViceHook.dll").empty());
    CHECK(pe::exports("").empty() && pe::exports("MZ").empty() && pe::imports("nothing", "a").empty());
    std::mt19937 random(7);
    for (size_t i = 0; i < 60; i++) {   // damaged files are only read, never believed
        std::string bad = i % 2 ? self.substr(0, random() % self.size()) : self;
        for (int k = 0; k < 40 && !bad.empty(); k++) bad[random() % std::min<size_t>(bad.size(), 4096)] = static_cast<char>(random());
        pe::exports(bad);
        pe::imports(bad, "kernel32.dll");
    }
}

// Anything a player could do, in any order, for as long as asked; after each step everything has to hold.
TEST("base: random steps never break anything") {
    const char* ids[] = {"plain", "hud", "trainer", "addon", "direct", "newer", "lua", "cam", "jobs", "city", "mixed", "both", "kit"};
    for (int round = 0; round < test::rounds; round++) {
        const int seed = test::seed + round;
        std::mt19937 random(static_cast<unsigned>(seed));
        const auto any = [&](size_t n) { return static_cast<size_t>(random() % n); };
        World w(any(3) == 0);
        std::map<std::string, std::string> hand;
        if (any(2)) hand["xinput1_4.dll"] = "somebody else's";
        if (any(4) == 0) hand["scripts/lib/shop.luau"] = "an older one";
        if (any(4) == 0) hand["vise.ini"] = "from before";
        for (const auto& [place, data] : hand) w.put(place, data);
        std::string story = "seed " + std::to_string(seed) + ":";
        for (int step = 0; step < 14; step++) {
            const char* id = ids[any(std::size(ids))];
            const Installed* m = library::now()->find(id);
            const Mod* x = w.list()->find(id);
            const Base now = base(), other = now == Base::None ? (any(2) ? Base::Vise : Base::ViceHook) : now == Base::Vise ? Base::ViceHook : Base::Vise;
            bool right = true;
            HANDLE held = INVALID_HANDLE_VALUE;
            switch (any(10)) {
            case 0: case 1: case 2: case 3: {   // install
                Base choice = now == Base::None && x->leans() ? other : x->elsewhere ? other : any(6) == 0 && x->leans() ? other : Base::None;
                if (choice != Base::None && w.list(choice)->find(id)->elsewhere) choice = other == Base::Vise ? Base::ViceHook : Base::Vise;
                story += std::string(" install ") + id + (choice == Base::Vise ? "/vise" : choice == Base::ViceHook ? "/hook" : "");
                right = w.install(id, choice);
                break;
            }
            case 4: case 5:
                story += std::string(" change to ") + idOf(other);
                right = w.use(other);
                break;
            case 6:   // one that fails, because a file is held
                if (const auto l = library::now(); !l->mods.empty()) {
                    const Installed& one = l->mods[any(l->mods.size())];
                    const PlacedFile& f = one.files[any(one.files.size())];
                    held = CreateFileW(library::where(library::fileNow(one, f)).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
                    story += " change while " + f.path + " is held,";
                    w.use(other);
                    installer::cancel(idOf(other));
                }
                break;
            case 7:
                if (m) { story += std::string(" remove ") + id; right = library::remove(id).ok; }
                break;
            case 8:
                if (m && x && !x->elsewhere && (m->on == now || !x->leans())) {
                    story += std::string(m->disabled ? " turn on " : " turn off ") + id;
                    installer::enable(w.list().get(), id, m->disabled);
                    right = installer::finish(5000) && installer::of(id).phase == installer::Phase::None;
                }
                break;
            case 9:
                if (any(3)) { story += " restart"; library::start(); }
                else if (now != Base::None && is(idOf(now))) { story += std::string(" turn off ") + idOf(now); right = library::enable({idOf(now)}, false).ok; }
                break;
            }
            if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
            std::string bad = wrong(w);
            if (!right) {
                bad = "it was refused:";
                for (const char* one : ids) if (!installer::of(one).error.empty()) bad += " " + installer::of(one).error;
                bad += " " + installer::of("vise").error + installer::of("vicehook").error;
                for (const char* one : ids) installer::cancel(one);
            }
            if (!bad.empty()) { printf("  %s\n   -> %s\n", story.c_str(), bad.c_str()); CHECK(!"random steps"); break; }
        }
        // And at the end all of it can go, and only what was there before is left.
        while (!library::now()->mods.empty()) {
            const std::string id = library::now()->mods.back().id;
            if (!library::remove(id).ok) { printf("  %s\n   -> %s can't be removed\n", story.c_str(), id.c_str()); CHECK(!"random steps"); break; }
        }
        library::start();
        auto left = w.files();
        std::erase_if(left, [](const auto& f) { return f.second == "(folder)"; });
        if (left != hand) {
            printf("  %s\n   -> left:", story.c_str());
            for (const auto& [f, data] : left) if (!hand.contains(f) || hand.at(f) != data) printf(" [%s = %s]", f.c_str(), data.c_str());
            for (const auto& [f, data] : hand) if (!left.contains(f)) printf(" [gone: %s]", f.c_str());
            printf("\n");
            CHECK(!"random steps");
        }
    }
}
