// Add-on cars, through s21carloader or through VISE and Autoport. The downloads are there already, and Autoport's work is made up.
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <map>
#include "core/files.h"
#include "core/hash.h"
#include "core/paths.h"
#include "core/text.h"
#include "miniz/miniz.h"
#include "nlohmann/json.hpp"
#include "store/cars.h"
#include "store/catalogue.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/vise_home.h"
#include "test.h"

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {
using Content = std::vector<std::pair<std::string, std::string>>;
constexpr char kAutoport[] = "gh-alphajack-autoport";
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
struct Road {   // a game with a VISE of some version beside it, put in by hand
    fs::path root;
    std::map<std::string, std::string> zips;   // by id
    std::string first, second;
    explicit Road(const char* vise, const char* autoport = "0.0.3") {
        static int n;
        root = fs::temp_directory_path() / ("modstore-cars-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++n));
        fs::create_directories(root / "mods");
        SetEnvironmentVariableW(L"LOCALAPPDATA", (root / "local").c_str());
        if (*vise) {
            put("vise_core.dll", "core");
            put("xinput1_4.dll", "loads vise_core");
            put("vise-bundle.json", json{{"version", vise}}.dump());
        }
        paths::initTo(root / "mods", root);
        vise::look();
        library::start();
        const auto entry = [&](const std::string& id, const std::string& home, const std::string& version, const json& needs, const json& rules, const Content& content) {
            const std::string data = zips[id] = zipOf(content), sha = hash::sha256(std::string_view(data));
            files::write(root / "mods/ModStore/downloads" / sha, data);
            return json{{"id", id}, {"name", id}, {"homepage", home}, {"requires", needs}, {"category", json::array({"vehicles"})},
                        {"versions", json::array({json{{"version", version}, {"released", "2026-12-20"}, {"install", rules}, {"asset", {{"url", home + "/releases/download/v1/" + id + ".zip"}, {"sha256", sha}, {"size", data.size()}}}}})}};
        };
        const auto only = [](json one) { return json::array({std::move(one)}); };   // braces around one thing are taken for the thing itself
        const auto rule = [&](const char* from, const char* to) { return only({{"from", from}, {"to", to}}); };
        const json loader = only({{"id", kCarLoader}}), mods = rule("mods/**", "{mods}/");
        const auto car = [&](const std::string& id, const std::string& model) {
            return entry(id, "https://github.com/cars/" + id, "1", loader, mods, {{"mods/" + model + ".dll", model + " switch"}, {"mods/" + model + "/s21car.json", "{}"}, {"mods/" + model + "/x.s21reg", model}});
        };
        json a = {entry("vise", "https://github.com/v/vise", vise && *vise ? vise : "1.3.0", json::array(), rule("v/*", "{exe}/"), {{"v/vise_core.dll", "core"}, {"v/xinput1_4.dll", "loads vise_core"}, {"v/vise-bundle.json", R"({"version":"1.3.0"})"}}),
                  entry("vicehook", "https://github.com/v/hook", "0.36.0", json::array(), rule("ViceHook.dll", "{mods}/"), {{"ViceHook.dll", "the hook"}}),
                  entry(kCarLoader, "https://github.com/p/loader", "1", json::array(), mods, {{"mods/s21carloader.dll", "loader"}}), car("one", "gol"), car("two", "fusca")};
        json b = only(entry(kAutoport, "https://github.com/AlphaJack/autoport", autoport, only({{"id", "vise"}}), rule("plugins/**", "{exe}/plugins/"), {{"plugins/autoport.asi", "autoport"}, {"autoport/licenses/a.txt", "x"}}));
        first = json{{"schema", 1}, {"generated", "2027-01-02T00:00:00Z"}, {"mods", a}}.dump();
        second = json{{"schema", 1}, {"generated", "2027-01-02T00:00:00Z"}, {"mods", b}}.dump();
    }
    ~Road() { installer::finish(10000); vise::look(); test::removeAll(root); }
    std::shared_ptr<const Catalogue> list() const { std::string error; return parse(first, error, {}, second); }   // as the store reads it now
    void fill() const { for (const auto& [id, data] : zips) files::write(root / "mods/ModStore/downloads" / hash::sha256(std::string_view(data)), data); }
    void put(const std::string& place, std::string_view data) const { files::write(root / fs::path(wide(place)), data); }
    std::string get(const std::string& place) const { return files::read(root / fs::path(wide(place))).value_or("(none)"); }
    bool has(const std::string& place) const { return fs::exists(root / fs::path(wide(place))); }
    bool install(const char* id) const {
        fill();
        const auto l = list();
        installer::install(*l, *l->find(id));
        return installer::finish(20000) && installer::of(id).phase == installer::Phase::None;
    }
    bool turn(Base to) const {
        fill();
        const auto l = list();
        installer::use(*side(*l, to == Base::Vise));
        return installer::finish(20000) && installer::of(idOf(to)).phase == installer::Phase::None;
    }
    void start() const {   // what Autoport does when the game starts, for the cars that are there
        put("autoport/cars/README.txt", "drop cars here");
        put("autoport/autoport.log", "log");
        put("autoport/cars-metadata.json", "{}");
        put("autoport/addons-written.txt", "gol\nfusca\n");
        put("autoport/cache/one.zip-1a-2b/mods/gol/a.zft", "model");
        put("autoport/cache/one.zip.more-1a-2b/b.zft", "another");
        put("autoport/cache/merged/m.bin", "table");
        for (const char* id : {"autoport", "autoport-2"}) {
            put(std::string("packages/") + id + "/vise.mod.json", json{{"id", id}, {"name", id == std::string("autoport") ? "Autoport" : "Autoport 2"}}.dump());
            put(std::string("packages/") + id + "/stream/gol.zft", "model");
        }
        put("packages/autoport-3/vise.mod.json", R"({"id":"autoport-3","name":"Someone's own"})");
        put("local/VehicleForge/addons.tsv", "gol\t01\tGol G4\ntheirs\t02\tTheirs\nfusca\t03\tFusca\n");
    }
};
const Installed* is(const char* id) { static std::shared_ptr<const Library> l; l = library::now(); return l->find(id); }
}  // namespace

TEST("cars: what adds them depends on VISE, its version and the list") {
    const auto way = [](const char* vise, const char* autoport) {
        Road r(vise, autoport);
        const auto l = r.list();
        const Mod* m = l->find("one");
        return !m ? "none" : m->packed ? "autoport" : "loader";
    };
    CHECK(way("1.3.0", "0.0.3") == std::string("autoport") && way("1.4.1", "0.1") == std::string("autoport"));
    CHECK(way("1.2.1", "0.0.3") == std::string("loader") && way("", "0.0.3") == std::string("loader"));
    CHECK(way("1.3.0", "0.0.2") == std::string("loader"));   // that one turns a check of the game off
    Road r("1.3.0");
    const auto l = r.list();
    const Mod *car = l->find("one"), *there = side(*l, false)->find("one"), *autoport = side(*l, false)->find(kAutoport);
    CHECK(l->vise && addsCars(*car) && !car->leans() && !there->packed && there->needs[0].id == kCarLoader && autoport && autoport->elsewhere);
    CHECK(car->categories.front() == kCars && l->find(kAutoport)->categories.front() == kCars && programs(*l, *car).empty());
    const installer::Outline o = installer::outline(*l, *car);
    CHECK(o.mods.size() == 2 && o.mods[0]->id == kAutoport && o.mods[1] == car && o.rests.empty() && o.moved.empty());   // the VISE that is there will do
}

TEST("cars: with VISE the download goes to Autoport as it is") {
    Road r("1.3.0");
    CHECK(r.install("one") && r.get("autoport/cars/one.zip") == r.zips["one"] && r.get("plugins/autoport.asi") == "autoport");
    CHECK(!r.has("mods/gol") && !r.has("mods/gol.dll") && !r.has("mods/s21carloader.dll") && !is(kCarLoader) && is(kAutoport) && !is(kAutoport)->asked && cars::packed(*is("one")) && cars::adds(*is("one")));
    CHECK(r.install("two") && r.get("autoport/cars/two.zip") == r.zips["two"]);
    // Autoport reads every archive there but those whose name begins with a dot.
    CHECK(library::enable({"one"}, false).ok && !r.has("autoport/cars/one.zip") && r.has("autoport/cars/.one.zip.disabled") && r.has("autoport/cars/two.zip") && library::waits("one"));
    library::start();
    CHECK(is("one") && is("one")->disabled && library::enable({"one"}, true).ok && r.get("autoport/cars/one.zip") == r.zips["one"]);
    r.start();
    CHECK(library::remove("one").ok && !r.has("autoport/cars/one.zip") && !r.has("autoport/cache/one.zip-1a-2b") && r.has("autoport/cache/one.zip.more-1a-2b/b.zft") && r.has("packages/autoport/stream/gol.zft"));
    CHECK(library::enable({"two"}, false).ok && library::remove("two").ok && !r.has("autoport/cars/.two.zip.disabled"));
}

TEST("cars: nothing of Autoport's stays when it goes") {
    for (const bool off : {true, false}) {
        Road r("1.3.0");
        CHECK(r.install("one"));
        r.start();
        r.put("autoport/cars/mine.zip", "the player's own");
        CHECK((off ? library::enable({kAutoport}, false) : library::remove(kAutoport)).ok);
        CHECK(!r.has("packages/autoport") && !r.has("packages/autoport-2") && r.has("packages/autoport-3/vise.mod.json") && !r.has("autoport/cache") && !r.has("autoport/autoport.log") && !r.has("autoport/cars/README.txt"));
        CHECK(r.get("autoport/cars/mine.zip") == "the player's own" && r.has("autoport/cars/one.zip") && r.get("local/VehicleForge/addons.tsv") == "theirs\t02\tTheirs\n");
        if (off) CHECK(library::enable({kAutoport}, true).ok && r.has("plugins/autoport.asi"));
    }
    Road r("1.3.0");   // what the game holds open goes at the next start, and the rest is no package without its first file
    CHECK(r.install("one"));
    r.start();
    const HANDLE held = CreateFileW((r.root / "packages/autoport/stream/gol.zft").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(library::remove(kAutoport).ok && r.has("packages/autoport/stream/gol.zft") && !r.has("packages/autoport/vise.mod.json"));
    CloseHandle(held);
    library::start();
    CHECK(!r.has("packages/autoport/stream/gol.zft"));
}

TEST("cars: those of s21carloader go along when VISE can take them") {
    Road r("1.2.1");
    CHECK(r.install("one") && r.install("two") && r.has("mods/gol/x.s21reg") && r.has("mods/fusca.dll") && r.has("mods/s21carloader.dll") && !cars::packed(*is("one")));
    CHECK(library::enable({"two"}, false).ok);
    r.put("vise-bundle.json", R"({"version":"1.3.0"})");
    vise::look();
    const auto l = r.list();
    CHECK(l->find("one")->packed && installer::otherWay(*l->find("one"), *is("one")) && !installer::otherWay(*l->find(kCarLoader), *is(kCarLoader)) && !installer::earlier(*l->find("one"), *is("one")));
    const installer::Outline o = installer::outline(*l, *l->find("two"));
    CHECK(o.moved.size() == 1 && o.moved[0]->id == "one" && o.rests == std::vector<std::string>{kCarLoader} && o.mods.back()->id == "two" && o.stops.empty());
    CHECK(r.install("two"));   // the one that was off: this is how it is turned on
    CHECK(r.has("autoport/cars/one.zip") && r.has("autoport/cars/two.zip") && !is("two")->disabled && !r.has("mods/gol") && !r.has("mods/fusca") && !r.has("mods/fusca.dll") && !r.has("mods/fusca.dll.disabled"));
    CHECK(is(kCarLoader)->disabled && !r.has("mods/s21carloader.dll") && r.has("mods/s21carloader.dll.disabled"));
    // And back, without VISE
    r.put("vise-bundle.json", R"({"version":"1.2.1"})");
    vise::look();
    CHECK(r.install("one") && r.has("mods/gol/x.s21reg") && !r.has("autoport/cars/one.zip") && !is(kCarLoader)->disabled && r.has("mods/s21carloader.dll"));
}

TEST("cars: a loader put in by hand is turned off, and an Autoport put in by hand is used as it is") {
    Road r("1.3.0");
    r.put("mods/s21carloader.dll", "theirs");
    Sleep(1100);   // the folder is read once a second
    CHECK(installer::outline(*r.list(), *r.list()->find("one")).rests == std::vector<std::string>{"s21carloader.dll"});
    CHECK(r.install("one") && r.get("mods/s21carloader.dll.disabled") == "theirs" && !r.has("mods/s21carloader.dll"));
    for (const char* listed : {"0.0.2", "0.0.3"}) {
        Road own("1.3.0", listed);
        CHECK(own.list()->find("one")->packed == (listed == std::string("0.0.3")));
        own.put("plugins/autoport.asi", "built by the player");
        vise::look();
        const auto l = own.list();
        CHECK(l->carsOnVise == vise::TakesCars::ByHand && l->find("one")->packed && installer::outline(*l, *l->find("one")).mods.size() == 1);
        CHECK(own.install("one") && own.install("two") && own.has("autoport/cars/one.zip") && own.get("plugins/autoport.asi") == "built by the player" && !is(kAutoport) && !is(kCarLoader));
        own.start();
        CHECK(library::remove("one").ok && !own.has("autoport/cache/one.zip-1a-2b") && own.has("packages/autoport/vise.mod.json"));
    }
}

TEST("cars: they sleep with ViceHook and wake with VISE") {
    Road r("1.3.0");
    for (const char* f : {"vise_core.dll", "xinput1_4.dll", "vise-bundle.json"}) fs::remove(r.root / f);
    vise::look();
    CHECK(r.turn(Base::Vise) && is("vise") && r.install("one") && cars::packed(*is("one")));
    r.start();
    CHECK(r.turn(Base::ViceHook) && base() == Base::ViceHook && is("one")->disabled && is("one")->parked && is(kAutoport)->disabled && !r.has("autoport/cars/one.zip") && !r.has("packages/autoport"));
    const auto l = r.list();
    CHECK(!l->find("one")->packed && installer::otherWay(*l->find("one"), *is("one")));
    CHECK(r.turn(Base::Vise) && !is("one")->disabled && !is(kAutoport)->disabled && r.has("autoport/cars/one.zip") && r.has("plugins/autoport.asi"));
    CHECK(r.turn(Base::ViceHook) && r.install("one") && !is("one")->disabled && r.has("mods/gol/x.s21reg") && r.has("mods/s21carloader.dll") && !r.has("autoport/cars/.one.zip.disabled"));
}
