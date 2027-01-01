#include "core/files.h"
#include "core/hash.h"
#include "core/jobs.h"
#include "core/paths.h"
#include "core/port.h"
#include "net/http.h"
#include "store/catalogue.h"
#include "test.h"
#include <windows.h>
#include <atomic>
#include <fstream>

using namespace ms;
using namespace ms::store;

namespace {
std::string version(const char* name, const char* released, const char* more = "", const char* to = "{mods}/", const char* url = "https://github.com/a/b/releases/download/v1/x.zip") {
    return std::string(R"({"version":")") + name + R"(","released":")" + released + R"(","asset":{"url":")" + url + R"(","sha256":")" + std::string(64, 'a') +
           R"(","size":10},"builds":{"vodka":"untested"},"install":[{"from":"x.dll","to":")" + to + R"("}],"keep_on_update":["{mods}/X.ini"])" + more + "}";
}
std::string mod(const char* id, const std::string& versions, const char* more = "") {
    return std::string(R"({"id":")") + id + R"(","name":"Câmera )" + id + R"(","author":"someone","kind":"mod","category":["camera"],"summary":{"en":"Text"},"versions":[)" + versions + "]" + more + "}";
}
std::shared_ptr<const Catalogue> list(std::initializer_list<std::string> mods) {
    std::string all, error;
    for (const auto& m : mods) all += (all.empty() ? "" : ",") + m;
    return parse(R"({"schema":1,"generated":"2026-12-23T00:00:00Z","mods":[)" + all + "]}", error);
}
}  // namespace

TEST("SHA-256, base64 and signatures") {
    CHECK(hash::sha256(std::string_view("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hash::base64("aGk=") && hash::base64("aGk=")->size() == 2 && !hash::base64("a*b"));
    // The first test of RFC 8032: an empty message.
    const char* key = "11qYAYKxCrfVS/7TyWQHOg7hcvPapiMlrwIaaPcHURo=";
    const char* signature = "5VZDAMNgrHKQhuLMgG6CioSHfx64KYEVxZgJJBl/bkdS1UePijiEHrFbXFsXhxRM6CNzYcSUMbUIIZtlnzsnCw==";
    CHECK(!hash::ed25519("x", signature, key));
    CHECK(!hash::ed25519("", "AAAA", key));
    CHECK(!signedByAviary("{}", signature));
}

TEST("versions compare as people read them") {
    CHECK(compareVersions("1.10", "1.9") > 0 && compareVersions("v1.2", "1.2.0") == 0 && compareVersions("0.14.5-alpha", "0.14.5") < 0);
    CHECK(compareVersions("0.10.1-alpha", "0.14.5-alpha") < 0 && compareVersions("1.0-rc2", "1.0-rc10") < 0 && compareVersions("build-3.1", "build-3") > 0);
}

TEST("only plain paths inside the mods folder are accepted") {
    for (const char* good : {"a.dll", "Folder/file.ini", "a b/c-d_e.1.txt", ".hidden"}) CHECK(safePath(good));
    for (const char* bad : {"", "/a", "a/", "../a", "a/../b", "a//b", "a\\b", "C:/x", "a:b", "nul", "CON.txt", "com1.dll", "a.", "a ", "x/lpt9", "a*"}) CHECK(!safePath(bad));
}

TEST("the list keeps what the store can install, the newest version first") {
    const auto l = list({mod("one", version("1.0", "2026-12-01") + "," + version("1.10", "2026-12-05") + "," + version("1.9", "2026-12-05")),
                         mod("outside", version("1", "2026-12-01", "", "{exe}/")), mod("up", version("1", "2026-12-01", "", "{mods}/../")),
                         mod("setup", version("1", "2026-12-01", R"(,"installer":{"file":"a.exe"})")),
                         mod("elsewhere", version("1", "2026-12-01", "", "{mods}/", "https://example.com/x.zip")),
                         mod("needs-gone", version("1", "2026-12-01"), R"(,"requires":[{"id":"missing"}])"),
                         mod("needs-needs-gone", version("1", "2026-12-01"), R"(,"requires":[{"id":"needs-gone"}])"),
                         mod("needs-one", version("1", "2026-12-01"), R"(,"requires":[{"id":"one","min":"1.5"}],"claims":{"files":["{mods}/Known.dll","{exe}/no.dll"],"hotkeys":["F4"]})"),
                         mod("../bad", version("1", "2026-12-01"))});
    CHECK(l && l->mods.size() == 2 && l->listed == 9);
    if (!l || l->mods.size() != 2) return;
    const Mod* one = l->find("one");
    CHECK(one && one->versions.size() == 3 && one->newest().name == "1.10" && one->versions[2].name == "1.0");
    CHECK(one && one->newest().keep.size() == 1 && one->newest().keep[0] == "x.ini" && one->newest().rules[0].to.empty());
    CHECK(one && one->search.find("camera one") != std::string::npos);
    const Mod* needs = l->find("needs-one");
    CHECK(needs && needs->needs[0].least == "1.5" && needs->claims == std::vector<std::string>{"known.dll"} && needs->hotkeys.size() == 1);
    CHECK(!l->find("setup"));
    // A newest version that can't be installed hides the mod; an unavailable one is skipped.
    CHECK(!list({mod("moved", version("2", "2026-12-05", "", "{exe}/") + "," + version("1", "2026-12-01"))}));
    const auto gone = list({mod("gone", version("2", "2026-12-05", R"(,"available":false)") + "," + version("1", "2026-12-01"))});
    CHECK(gone && gone->mods[0].newest().name == "1");
}

TEST("a program comes along only when aVIary's list says so") {
    const auto with = [](const char* rule, const char* more = "") {
        std::string one = mod("s21carloader", version("1", "2026-12-01"));
        const std::string last = R"("to":"{mods}/"})";
        return one.replace(one.find(last), last.size(), last + "," + rule) .insert(one.size() - 1, more);
    };
    const char build[] = R"({"from":"x/build.exe","to":"{mods}/x/","program":true})";
    const auto l = list({with(build), mod("car", version("1", "2026-12-01"), R"(,"requires":[{"id":"s21carloader"}])")});
    const Mod *loader = l ? l->find(kCarLoader) : nullptr, *car = l ? l->find("car") : nullptr;
    CHECK(loader && !loader->newest().rules[0].program && loader->newest().rules[1].program);
    CHECK(loader && car && loader->categories.front() == kCars && car->categories.front() == kCars);
    CHECK(loader && car && addsCars(*loader) && addsCars(*car) && programs(*l, *loader) == std::vector<std::string>{"build.exe"} && programs(*l, *car) == programs(*l, *loader));
    const auto plain = list({mod("plain", version("1", "2026-12-01"))});
    CHECK(plain && !addsCars(*plain->find("plain")) && programs(*plain, *plain->find("plain")).empty());
    for (const char* no : {R"({"from":"x/**","to":"{mods}/x/","program":true})", R"({"from":"x/run.bat","to":"{mods}/x/","program":true})"}) CHECK(!list({with(no)}));
    CHECK(list({with(R"({"from":"x/a.png","to":"{mods}/x/","program":false})")}));
    CHECK(!list({with(build, R"(,"requires":[{"id":"vise"}])")}) || !list({with(build, R"(,"requires":[{"id":"vise"}])")})->find(kCarLoader));   // not through ViceHook

    std::string together = with(build);
    together.replace(together.find("\"camera\""), 8, "\"coop\"");
    CHECK(!list({together}));

    // The second list can ask for the loader, but not bring programs.
    const auto extra = [](const char* name, const char* rules) {
        const std::string home = std::string("https://github.com/new/") + name;
        return std::string(R"({"id":"gh-)") + name + R"(","name":")" + name + R"(","homepage":")" + home + R"(","category":["cars"],"requires":[{"id":"s21carloader"}],"versions":[{"version":"1","released":"2026-12-01","asset":{"url":")" +
               home + R"(/releases/download/v1/x.zip","sha256":")" + std::string(64, name[0]) + R"(","size":10},"install":[)" + rules + "]}]}";
    };
    std::string error;
    const auto both = parse(R"({"schema":1,"generated":"2026-12-23T00:00:00Z","mods":[)" + with(build) + "]}", error, {},
                            R"({"schema":1,"generated":"2026-12-29T00:00:00Z","mods":[)" + extra("b", R"({"from":"mods/**","to":"{mods}/"})") + "," + extra("c", build) + "]}");
    CHECK(both && both->find("gh-b") && !both->find("gh-c"));
    CHECK(both && both->find("gh-b") && both->find("gh-b")->categories == std::vector<std::string>({kCars, kUnreviewed}));
}

TEST("clothes are told from the words") {
    const auto kinds = [](const char* name, const char* kind, const char* summary) {
        std::string one = mod("x", version("1", "2026-12-01"));
        const auto put = [&](const std::string& from, const std::string& to) { one.replace(one.find(from), from.size(), to); };
        put("C\u00e2mera x", name);
        put("\"camera\"", std::string("\"") + kind + "\"");
        put("\"en\":\"Text\"", std::string("\"en\":\"") + summary + "\"");
        const auto l = list({one});
        return l && !l->mods.empty() ? l->mods[0].categories : std::vector<std::string>{};
    };
    using Kinds = std::vector<std::string>;
    CHECK(kinds("Hair Control", "gameplay", "x") == Kinds({kClothes, "gameplay"}));
    CHECK(kinds("Glove Box", "characters", "Over 100 pairs of Gloves.") == Kinds({kClothes, "characters"}));
    CHECK(kinds("Shops", "gameplay", "More hairstyles, tattoos and nails.") == Kinds({kClothes, "gameplay"}));
    CHECK(kinds("Motels", "gameplay", "Rooms with a bed and a wardrobe.") == Kinds({"gameplay"}));
    CHECK(kinds("Trainer", "menus", "Clothes, hair and cars.") == Kinds({"menus"}));
    const auto found = list({mod("haircut", version("1", "2026-12-01")), mod("hat", version("1", "2026-12-01"))});
    CHECK(found && found->find("hat") && found->find("hat")->search.find("roupas") != std::string::npos);
    CHECK(kinds("Chairs", "characters", "Sit down on chairs, shatter glass.") == Kinds({"characters"}));   // hair, hat and glass are parts of words
}

TEST("a script that is downloaded by itself can be installed") {
    const auto script = [](const char* url) { return version("1", "2026-12-01", "", "{mods}/scripts/", url); };
    CHECK(list({mod("script", script("https://github.com/a/b/releases/download/v1/x.luau"))}));
    CHECK(!list({mod("script", script("https://github.com/a/b/releases/download/v1/x.exe"))}));
}

TEST("mods from the second list come after aVIary's, and can't take their place") {
    const auto extra = [](const char* id, const char* home, const char* url, const char* sha, const char* more = "", const char* place = "{mods}/") {
        return std::string(R"({"id":")") + id + R"(","name":")" + id + R"(","homepage":")" + home + R"(","kind":"framework","category":["camera"],"versions":[{"version":"1","released":"2026-12-01","direct":true,"asset":{"url":")" + url +
               R"(","sha256":")" + std::string(64, *sha) + R"(","size":10},"install":[{"from":"x.asi","to":")" + place + R"("}]}])" + more + "}";
    };
    const std::string good = "https://github.com/New/One/releases/download/v1/x.zip";
    std::string all;
    for (const std::string& m : {
             extra("gh-good", "https://github.com/New/One", good.c_str(), "b"),
             extra("gh-twice", "https://github.com/new/one", good.c_str(), "c"),                                             // the same project
             extra("one", "https://github.com/new/two", "https://github.com/new/two/releases/download/v1/x.zip", "d"),         // not an id of this list
             extra("gh-theirs", "https://github.com/a/B", "https://github.com/a/b/releases/download/v1/x.zip", "e"),           // aVIary has it
             extra("gh-same", "https://github.com/new/three", "https://github.com/new/three/releases/download/v1/x.zip", "a"),  // the same file
             extra("gh-far", "https://github.com/new/four", good.c_str(), "f"),                                              // from another project
             extra("gh-prefix", "https://github.com/new/fo", "https://github.com/new/four/releases/download/v1/x.zip", "1"),
             extra("gh-needs", "https://github.com/new/five", "https://github.com/new/five/releases/download/v1/x.zip", "2", R"(,"requires":[{"id":"one"}])"),
             extra("gh-out", "https://github.com/new/six", "https://github.com/new/six/releases/download/v1/x.zip", "3", "", "{exe}/")})
        all += (all.empty() ? "" : ",") + m;
    const std::string first = R"({"schema":1,"generated":"2026-12-23T00:00:00Z","mods":[)" + mod("one", version("1", "2026-12-01")) + "]}";
    const std::string second = R"({"schema":1,"generated":"2026-12-29T00:00:00Z","mods":[)" + all + "]}";
    std::string error;
    const auto l = parse(first, error, {}, second);
    CHECK(l && l->mods.size() == 2 && l->generated == "2026-12-23T00:00:00Z");
    const Mod* m = l ? l->find("gh-good") : nullptr;
    CHECK(m && m->unreviewed && !m->framework && !m->newest().direct && m->categories == std::vector<std::string>({"camera", kUnreviewed}));
    CHECK(l && l->find("one") && !l->find("one")->unreviewed);
    for (const char* broken : {"", "{", "[]", R"({"schema":2,"mods":[]})", R"({"schema":1,"mods":[1,{},{"id":"gh-x","homepage":"https://github.com/x/y"},{"id":"gh-z","homepage":"https://github.com/x/z","versions":[1,{"asset":2}]}]})"}) {
        const auto same = parse(first, error, {}, broken);
        CHECK(same && same->mods.size() == 1);
    }
    CHECK(madeAt(second) == "2026-12-29T00:00:00Z" && madeAt("x").empty());
    CHECK(!signedByUs(second, "AAAA"));
}

TEST("the native version of a port has the folder of the classic one") {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("ms-port-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(root / "native");
    CHECK(port::home(root / "native" / "tequila.exe") == root / "native");   // some folder of that name
    std::ofstream(root / "tequila.exe") << "x";
    CHECK(port::home(root / "native" / "tequila.exe") == root && port::home(root / "Native" / "tequila-native.exe") == root);
    CHECK(port::home(root / "tequila.exe") == root && port::home(root / "mods" / "x.exe") == root / "mods");
    CHECK(port::of("tequila.exe").name == "TEQUILA" && port::of("tequila-native.exe").name == "TEQUILA");
    fs::remove(root / "tequila.exe");
    std::ofstream(root / "darner.exe") << "x";
    CHECK(port::home(root / "native" / "darner.exe") == root / "native");   // Darner loads VISE from there
    std::ofstream(root / "bogdy.exe") << "x";
    CHECK(port::home(root / "native" / "victory-amd.exe") == root);
    fs::remove_all(root);
}

TEST("the native version of Vodka Continued runs from its cache, and its mods and VISE don't") {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("ms-continued-" + std::to_string(GetCurrentProcessId()));
    const fs::path own = root / "Vodka Continued", mods = own / "mods", made = root / "app.skuza.vodka/cache/native/000000000000000018f605df01309234/larp.exe";
    fs::create_directories(mods);
    fs::create_directories(made.parent_path());
    CHECK(port::home(made, mods) == own && port::of(made, mods).name == "Larp");   // whose it is can't be told
    std::ofstream(own / "vodka-continued.exe") << "x";
    CHECK(port::home(made, mods) == own && port::of(made, mods).name == "Vodka Continued");
    CHECK(port::home(own / "vodka-continued.exe", mods) == own && port::of(own / "vodka-continued.exe", mods).name == "Vodka Continued");
    // Larp itself, whatever lies beside its mods.
    CHECK(port::home(root / "larp/bin/larp.exe", mods) == root / "larp/bin" && port::of(root / "larp/bin/larp.exe", mods).name == "Larp");
    CHECK(port::home(own / "larp.exe", mods) == own && port::of(own / "larp.exe", mods).name == "Larp");
    CHECK(port::home(made) == made.parent_path());
    fs::remove(own / "vodka-continued.exe");
    std::ofstream(own / "vodka.exe") << "x";
    CHECK(port::of(made, mods).name == "Vodka Continued");
    fs::remove_all(root);
}

TEST("the marks of the port that runs the game count") {
    const auto marked = [](const char* id, const char* builds) {
        std::string v = version("1", "2026-12-01");
        const std::string from = R"({"vodka":"untested"})";
        return mod(id, v.replace(v.find(from), from.size(), builds));
    };
    const auto look = [&](const char* program) {
        port::pretend(program);
        std::string out;
        const auto l = list({marked("a", R"({"vodka":"works","larpcity":"broken"})"), marked("b", R"({"vodka":"broken","larp-more-better":"works"})"),
                                  marked("c", R"({"larpcity":"broken","larp-more-better":"works"})"), marked("d", "{}")});
        for (const Mod& m : l->mods)
            out += m.id + (m.newest().works ? "+ " : " ");
        return out;
    };
    CHECK(look("VODKA.exe") == "a+ c d ");
    CHECK(look("larp.exe") == "b+ c d " && port::now().name == "Larp");
    CHECK(look("larp-znver5.exe") == "b+ c d ");
    CHECK(look("victory.exe") == "a b c d " && port::now().name == "VIctory");
    CHECK(look("vodka-launcher.exe") == "a b c d " && port::now().name.empty());
    for (const auto& [program, id] : std::initializer_list<std::pair<const char*, const char*>>{
             {"victory-amd.exe", "victory-bogdy"}, {"victory-suspect-znver5.exe", "victory-suspect"}, {"darner.exe", "darner"}, {"Clancy.exe", "clancy"},
             {"jaxe.exe", "jaxe"}, {"revive-runtime.exe", "revive"}, {"kelvaroq-engine.exe", "kelvaroq"}, {"LimberDev.exe", "limberdev"}, {"VIvid.exe", "vivid"},
             {"MiamiViceRuntime.exe", "miamivice"}, {"bogdy.exe", "victory-bogdy"}, {"suspect-classic-znver5.exe", "victory-suspect"},
             {"suspect-native.exe", "victory-suspect"}, {"coroq-engine.exe", "coroq"}})
        CHECK(port::of(program).ids == std::vector<std::string>{id});
    CHECK(port::of("vodka-continued.exe").name == "Vodka Continued" && port::of("vodka-znver5.exe").name == "Vodka");
    CHECK(look("vodka-continued.exe") == "a+ c d ");   // Vodka's marks, until it has its own
    CHECK(port::of("suspect-launcher.exe").name.empty());
    CHECK(port::of("victoryx.exe").name.empty() && port::of("").name.empty() && port::program().filename() == "modstore_tests.exe");
    CHECK(look("larp-launcher.txt") == "a b c d " && port::now().name.empty());
    port::pretend("vodka.exe");
}

TEST("mods made for VISE go where ViceHook looks for them, with what they need") {
    const std::string hook = mod("vicehook", version("0.13.0", "2026-12-01") + "," + version("0.30.0", "2026-12-20") + "," + version("0.31.0", "2026-12-20"));
    const std::string vise = mod("vise", version("0.9.10", "2026-12-24", R"(,"launch":{"program":"x.exe"})", "{exe}/scripts/lib/"));
    const auto l = list({hook, vise, mod("plugin", version("1", "2026-12-02", "", "{exe}/plugins/x.asi"), R"(,"requires":[{"id":"vise","min":"0.8.0"}])"),
                         mod("script", version("1", "2026-12-02", "", "{exe}/scripts/"), R"(,"requires":[{"id":"vise","min":"0.9.5"}])"),
                         mod("unknown", version("1", "2026-12-02", "", "{exe}/packages/a/"), R"(,"requires":[{"id":"vise"}])"),
                         mod("loose", version("1", "2026-12-02", "", "{exe}/plugins/"), R"(,"requires":[{"id":"vise"}])"),     // x.dll: the game would load it
                         mod("beside", version("1", "2026-12-02", "", "{exe}/"), R"(,"requires":[{"id":"vise"}])"),
                         mod("other", version("1", "2026-12-02"), R"(,"requires":[{"id":"vise"}])"),                             // it works some other way
                         mod("not-vise", version("1", "2026-12-02", "", "{exe}/scripts/"))});
    CHECK(l && l->mods.size() == 6 && l->listed == 9);
    if (!l || l->mods.size() != 6) return;
    const Mod *plugin = l->find("plugin"), *script = l->find("script"), *luau = l->find("viceluau"), *modules = l->find("vise-modules");
    CHECK(plugin && plugin->vise && !wantsNewer(*l, *plugin) && plugin->newest().rules[0].to == "x.asi" && plugin->needs.size() == 1 && plugin->needs[0].id == "vicehook");
    CHECK(script && wantsNewer(*l, *script) && script->newest().rules[0].to == "scripts/" && script->needs.size() == 3);
    CHECK(l->find("unknown") && !wantsNewer(*l, *l->find("unknown")) && l->find("unknown")->newest().rules[0].to == "packages/a/");
    CHECK(luau && luau->hidden && luau->versions.size() == 2 && luau->newest().name == "0.31.0" && luau->needs[0].least == "0.31.0");
    CHECK(luau && luau->newest().rules[0].from == "bin/ViceLuau.asi" && luau->newest().sha256 == l->find("vicehook")->newest().sha256);
    CHECK(modules && modules->hidden && modules->newest().rules[0].to == "scripts/lib/" && modules->needs[0].id == "viceluau");
}

TEST("plugins made for VISE 0.9 to 1.1 run on ViceHook 0.36, and only from there on") {
    const auto with = [](const char* hook) {
        const auto asks = [](const char* id, const char* least, const char* to) {
            return mod(id, version("1", "2026-12-02", "", to), (std::string(R"(,"requires":[{"id":"vise","min":")") + least + "\"}]").c_str());
        };
        return list({mod("vicehook", version(hook, "2026-12-20")), mod("vise", version("1.1.0", "2026-12-27", R"(,"launch":{"program":"x.exe"})", "{exe}/scripts/lib/")),
                     asks("old", "0.8.0", "{exe}/plugins/x.asi"), asks("plugin", "0.9.5", "{exe}/plugins/x.asi"), asks("latest", "1.1.0", "{exe}/plugins/x.asi"),
                     asks("next", "1.2.0", "{exe}/plugins/x.asi"), asks("script", "0.9.5", "{exe}/scripts/")});
    };
    const auto before = with("0.35.0"), after = with("0.36.0");
    const auto say = [](const Catalogue& l) {
        std::string out;
        for (const char* id : {"old", "plugin", "latest", "next", "script"}) {
            const Mod* m = l.find(id);
            out += m ? std::string(wantsNewer(l, *m) ? "newer " : "fine ") + viseOn(l, *m) + " " + m->needs[0].least + ", " : "none, ";
        }
        return out;
    };
    CHECK(before && say(*before) == "fine 0.8 0.13.0, newer 0.8 0.13.0, newer 0.8 0.13.0, newer 0.8 0.13.0, newer 0.8 0.13.0, ");
    CHECK(after && say(*after) == "fine 1.1 0.13.0, fine 1.1 0.36.0, fine 1.1 0.36.0, newer 1.1 0.36.0, newer 0.8 0.13.0, ");
}

TEST("a mod for VISE may have a folder of its own beside the game") {
    const auto asks = [](const char* id, const char* to) { return mod(id, version("1", "2026-12-02", "", to), R"(,"requires":[{"id":"vise"}])"); };
    const auto l = list({mod("vicehook", version("0.36.0", "2026-12-20")), mod("vise", version("1.1.0", "2026-12-27", "", "{exe}/scripts/lib/")),
                         asks("emotes", "{exe}/vi_emotes/"), asks("models", "{exe}/mods/x/"), asks("file", "{exe}/x.ini"), asks("port", "{exe}/DLSS/"), asks("up", "{exe}/a/../../")});
    CHECK(l);
    const auto on = side(*l, true);
    const Mod* m = on->find("emotes");
    CHECK(m && m->newest().rules[0].to == "@vise/vi_emotes/");
    CHECK(on->find("models") && !on->find("file") && !on->find("port") && !on->find("up"));
}

TEST("a broken or newer list is refused") {
    std::string error;
    CHECK(!parse("", error) && !parse("[]", error) && !parse("{\"mods\":1}", error) && !parse("{\"schema\":2,\"mods\":[]}", error));
    CHECK(!parse(R"({"schema":1,"mods":[1,"x",null,{"id":5},{"id":"a","name":"b","versions":{}}]})", error));
}

TEST("only https addresses are followed") {
    CHECK(net::hostOf("https://GitHub.com/a") == "github.com" && net::hostOf("http://github.com/").empty() && net::hostOf("https://github.com@evil.example/").empty());
    CHECK(!net::get({.url = "http://example.com/"}).ok() && !net::get({.url = "file:///c:/x"}).ok());
}

TEST("files are replaced whole, and jobs run") {
    const auto file = paths::data() / L"sub" / L"a.txt";
    CHECK(files::write(file, "one") && files::write(file, "two") && files::read(file) == "two" && !files::read(paths::data() / L"none"));
    CHECK(hash::sha256(file) == hash::sha256(std::string_view("two")));
    std::atomic<int> n = 0;
    for (int i = 0; i < 50; i++) jobs::post([&] { n++; if (n == 7) throw std::runtime_error("a job that fails"); });
    for (int i = 0; i < 300 && !jobs::idle(); i++) Sleep(10);
    CHECK(n == 50);
}

TEST("the list still names the mods that the store can't install") {
    const auto l = list({mod("fine", version("1", "2026-12-01")), mod("setup", version("1", "2026-12-01", R"(,"installer":{"file":"a.exe"})")),
                         mod("program", version("1", "2026-12-01") + "," + version("2", "2026-12-02", R"(,"installer":{"file":"a.exe"})")),
                         mod("needs-setup", version("1", "2026-12-01"), R"(,"requires":[{"id":"setup"}])"),
                         mod("retired", version("1", "2026-12-01", R"(,"available":false)"))});
    CHECK(l && l->mods.size() == 1 && l->others == std::unordered_set<std::string>({"setup", "program", "needs-setup"}));
    CHECK(l && side(*l, true)->others == l->others);
}
