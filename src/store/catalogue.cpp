#include "store/catalogue.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <unordered_set>
#include "core/hash.h"
#include "core/port.h"
#include "core/text.h"
#include "net/http.h"
#include "nlohmann/json.hpp"
#include "store/cars.h"
#include "store/vise_home.h"

namespace ms::store {
namespace {
using json = nlohmann::json;
constexpr char kAviaryKey[] = "KKw72u6HhVBbzhwQ3R2Joe+0QqtFpDpha4jct1qmIPM=";
constexpr char kMoreKey[] = "1QiyxSPl0fTd4EKNtauGGwQYONv4z1LP1WkF2SZYn4g=";   // the private half is with whoever runs docs/MORE-MODS.md

std::string str(const json& o, const char* key) {
    const auto i = o.find(key);
    return i != o.end() && i->is_string() ? i->get<std::string>() : std::string();
}
std::string english(const json& o, const char* key) {   // a text in several languages: the list has English and Dutch
    const auto i = o.find(key);
    return i != o.end() && i->is_object() ? str(*i, "en") : std::string();
}
std::vector<std::string> strings(const json& o, const char* key, size_t most = 100) {
    std::vector<std::string> out;
    if (const auto i = o.find(key); i != o.end() && i->is_array())
        for (const json& s : *i)
            if (s.is_string() && out.size() < most) out.push_back(s.get<std::string>());
    return out;
}
int64_t number(const json& o, const char* key) {
    const auto i = o.find(key);
    return i != o.end() && i->is_number_integer() ? i->get<int64_t>() : 0;
}
bool has(const json& o, const char* key) {
    const auto i = o.find(key);
    return i != o.end() && !i->is_null() && !(i->is_array() && i->empty());
}
bool ends(const std::string& s, const char* with) { return s.ends_with(with); }

// "{mods}/x" to "x". Anything else is outside the mods folder, but VISE's own folders have a counterpart there for ViceHook.
struct Reads { bool onVise = false, vise = false, hook = false, itself = false, programs = false; };   // the side; made for one of the two; it is VISE; may bring programs
bool inMods(const std::string& place, std::string& out, const Reads& how) {
    const bool vise = how.vise;
    if (place.starts_with("{mods}/")) {
        out = place.substr(7);
        if (vise::isHome(out)) return false;
        // The scripts of ViceHook are not those of VISE.
        if (how.onVise && how.hook) {
            if (lower(out).starts_with("scripts/")) return false;
            out = std::string(vise::kHome) + "plugins/" + out;
        }
    } else if (how.itself && place.starts_with("{exe}/")) {
        out = vise::kHome + place.substr(6);
        if (out == vise::kHome) return true;
    } else if (vise && place.starts_with("{exe}/") && how.onVise) {   // right there
        const std::string in = place.substr(6), folder = in.substr(0, in.find('/') + 1);
        if (folder.size() < 2 || vise::portFolder(folder.substr(0, folder.size() - 1))) return false;   // a folder of its own is fine, a file beside the game isn't
        out = vise::home(in);
    }
    else if (vise && place.starts_with("{exe}/plugins/")) out = place.substr(14);
    else if (vise && (place.starts_with("{exe}/scripts/") || place.starts_with("{exe}/packages/"))) out = place.substr(6);
    else return false;
    std::string plain = out;
    if (!plain.empty() && plain.back() == '/') plain.pop_back();
    return plain.empty() || safePath(plain);
}

bool readVersion(const json& j, Version& v, const Reads& how) {
    if (!j.is_object() || has(j, "installer") || has(j, "launch") || has(j, "ini")) return false;
    if (const auto a = j.find("available"); a != j.end() && a->is_boolean() && !a->get<bool>()) return false;
    v.name = str(j, "version");
    v.released = str(j, "released");
    const auto asset = j.find("asset");
    if (v.name.empty() || asset == j.end() || !asset->is_object()) return false;
    v.url = str(*asset, "url");
    v.sha256 = lower(str(*asset, "sha256"));
    v.size = static_cast<uint64_t>(std::max<int64_t>(0, number(*asset, "size")));
    const std::string host = net::hostOf(v.url), name = lower(v.url);
    if ((host != "github.com" && host != "git.gtahub.st") || !(ends(name, ".zip") || ends(name, ".dll") || ends(name, ".asi") || ends(name, ".luau")) || v.size == 0 ||
        v.sha256.size() != 64 || v.sha256.find_first_not_of("0123456789abcdef") != std::string::npos)
        return false;
    if (const auto b = j.find("builds"); b != j.end() && b->is_object()) {
        bool works = false, broken = false;
        for (const std::string& id : port::now().ids) {
            const std::string mark = str(*b, id.c_str());
            works = works || mark == "works";
            broken = broken || mark == "broken";
        }
        if (broken && !works) return false;
        v.works = works && !broken;   // two marks that disagree say nothing
    }
    const auto install = j.find("install");
    if (install == j.end() || !install->is_array() || install->empty()) return false;
    for (const json& r : *install) {
        if (!r.is_object() || has(r, "web")) return false;
        Rule rule{str(r, "from"), {}};
        rule.program = has(r, "program") && r["program"] != false;
        if (rule.program && (!how.programs || !ends(lower(rule.from), ".exe") || rule.from.find_first_of("*?[{") != std::string::npos)) return false;
        const std::string to = str(r, "to");
        if (rule.from.empty() || !inMods(to, rule.to, how)) return false;
        rule.follows = how.onVise && how.hook && to.starts_with("{mods}/");
        rule.plugins = to.starts_with("{exe}/plugins/") && !vise::isHome(rule.to);
        if (rule.plugins && rule.to.find('/') == std::string::npos && ends(lower(rule.to.empty() ? rule.from : rule.to), ".dll")) return false;
        v.rules.push_back(std::move(rule));
    }
    for (const std::string& k : strings(j, "keep_on_update"))
        if (std::string in; inMods(k, in, how) && !in.empty()) {
            v.keep.push_back(lower(in));
            if (how.onVise && how.hook && k.starts_with("{mods}/")) v.keep.push_back(lower(k.substr(7)));   // where it stays in mods
        }
    v.changes = english(j, "changelog");
    v.direct = j.value("direct", json()) == true;
    if (v.direct) v.works = false;   // that was said of the version before
    return true;
}

// ViceHook runs VISE's plugins since 0.13.0. Its ViceLuau.asi runs VISE's scripts, which may use the modules that come with VISE.
constexpr char kLuau[] = "viceluau", kModules[] = "vise-modules";
constexpr char kPluginHook[] = "0.36.0";   // the first that runs plugins made for VISE 0.9 to 1.1
bool throughHook(Mod& m, const json& newest) {
    if (isAutoport(m)) return false;   // what it makes is read by other parts of VISE
    bool any = false, scripts = false;
    for (const json& r : newest["install"]) {
        if (has(r, "program") && r["program"] != false) return false;   // it looks for that one where VISE is
        any = any || str(r, "to").starts_with("{exe}/");
        scripts = scripts || str(r, "to").starts_with("{exe}/scripts/") || str(r, "to").starts_with("{exe}/packages/");
    }
    if (!any || std::find(m.conflicts.begin(), m.conflicts.end(), "vicehook") != m.conflicts.end()) return false;   // it works some other way
    const auto hook = std::find_if(m.needs.begin(), m.needs.end(), [](const Need& n) { return n.id == "vicehook"; });
    if (hook == m.needs.end()) m.needs.push_back({"vicehook", "0.13.0"});
    else if (compareVersions(hook->least, "0.13.0") < 0) hook->least = "0.13.0";
    if (scripts) { m.needs.push_back({kLuau, ""}); m.needs.push_back({kModules, ""}); }
    return true;
}

// The list has ViceHook without ViceLuau.asi, and VISE only as a whole. These are entries for those two parts, made from what
// the signed list says about the same downloads.
json part(const json& whole, const char* id, const char* name, const char* summary) {
    json out;
    for (const char* key : {"author", "homepage", "license"})
        if (whole.contains(key)) out[key] = whole[key];
    out["id"] = id;
    out["name"] = name;
    out["kind"] = "framework";
    out["summary"] = {{"en", summary}};
    out["versions"] = json::array();
    const bool luau = id == std::string_view(kLuau);
    std::string newest, date;
    if (const auto all = whole.find("versions"); all != whole.end() && all->is_array())
        for (const json& v : *all) {
            if (!v.is_object() || (luau && compareVersions(str(v, "version"), "0.17.0") < 0)) continue;
            json rules = json::array();
            if (luau) rules.push_back({{"from", "bin/ViceLuau.asi"}, {"to", "{mods}/"}});
            else if (const auto install = v.find("install"); install != v.end() && install->is_array())
                for (const json& r : *install)
                    if (r.is_object() && str(r, "to") == "{exe}/scripts/lib/") rules.push_back({{"from", str(r, "from")}, {"to", "{mods}/scripts/lib/"}});
            if (rules.empty()) continue;
            json one{{"version", str(v, "version")}, {"released", str(v, "released")}, {"install", rules}};
            for (const char* key : {"asset", "available", "direct"})
                if (v.contains(key)) one[key] = v[key];
            if (const auto a = v.find("available"); (a == v.end() || *a != false) && str(v, "released") >= date) {
                if (str(v, "released") > date || compareVersions(str(v, "version"), newest) > 0) newest = str(v, "version");
                date = str(v, "released");
            }
            out["versions"].push_back(std::move(one));
        }
    out["requires"] = json::array({luau ? json{{"id", "vicehook"}, {"min", newest}} : json{{"id", kLuau}}});
    return out;
}

// Clothes, hair and what else a character wears. The list has no kind for that, so the words say it: one in the name, one about
// a mod for characters, or two about one for the game itself.
bool aboutLooks(const Mod& m) {
    static const std::unordered_set<std::string_view> kWords = {
        "clothes", "clothing", "outfit", "outfits", "wardrobe", "wardrobes", "jersey", "jerseys", "shirt", "shirts", "tee", "sneakers", "shoes", "hair", "hairstyle", "hairstyles",
        "haircut", "tattoo", "tattoos", "glasses", "sunglasses", "helmet", "helmets", "mask", "masks", "jewelry", "gloves", "hat", "hats", "airpods", "makeup", "nails", "piercings",
        "fashion", "streetwear", "tracksuit", "tracksuits", "dress", "dresses", "jacket", "jackets", "hoodie", "hoodies", "bikini", "bikinis", "costume", "costumes"};
    const auto count = [](const std::string& text) {
        std::unordered_set<std::string> found;
        std::string word;
        for (const char c : text + ' ') {
            if (isalpha(static_cast<unsigned char>(c))) { word += c; continue; }
            if (kWords.contains(word)) found.insert(word);
            word.clear();
        }
        return found.size();
    };
    const auto is = [&](const char* kind) { return std::find(m.categories.begin(), m.categories.end(), kind) != m.categories.end(); };
    const size_t name = count(lower(m.name)), all = count(lower(m.name + " " + m.summary));
    return name || (all && is("characters")) || (all > 1 && is("gameplay"));
}
void shelve(Mod& m) {
    const auto has = [&](const char* kind) { return std::find(m.categories.begin(), m.categories.end(), kind) != m.categories.end(); };
    const bool car = addsCars(m);
    if (car && !has(kCars)) m.categories.insert(m.categories.begin(), kCars);
    if (!car && !has(kCars) && !has(kClothes) && aboutLooks(m)) m.categories.insert(m.categories.begin(), kClothes);
}

bool readMod(const json& j, Mod& m, bool onVise, const std::unordered_set<std::string>& hooked) {
    if (!j.is_object()) return false;
    m.id = str(j, "id");
    m.name = str(j, "name");
    // The id becomes part of file names.
    if (m.id.empty() || m.id.size() > 100 || m.name.empty() || m.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") != std::string::npos) return false;
    m.categories = strings(j, "category");
    if (std::find(m.categories.begin(), m.categories.end(), "coop") != m.categories.end()) return false;   // online co-op
    m.author = str(j, "author");
    m.homepage = str(j, "homepage");
    if (!net::isHttps(m.homepage)) m.homepage.clear();
    m.licence = str(j, "license");
    m.framework = str(j, "kind") == "framework";
    m.unreviewed = std::find(m.categories.begin(), m.categories.end(), kUnreviewed) != m.categories.end();
    m.summary = english(j, "summary");
    m.description = english(j, "description");
    m.howTo = english(j, "how_to_use");
    m.created = str(j, "repo_created");
    for (std::string& url : strings(j, "images", 12))
        if (net::isHttps(url)) m.images.push_back(std::move(url));
    if (const auto r = j.find("requires"); r != j.end() && r->is_array())
        for (const json& n : *r) {
            if (!n.is_object()) continue;
            if (str(n, "id") == "vise") { m.vise = true; m.viseLeast = str(n, "min"); }
            else m.needs.push_back({str(n, "id"), str(n, "min")});
        }
    const bool itself = m.id == "vise", hooks = hooked.contains(m.id);
    if ((itself && !onVise) || (m.id == "vicehook" && onVise)) return false;   // each belongs to its own side
    m.hook = hooks && !m.vise;
    // Those to play together are started from aVIary with their program, and this one by hand.
    const bool programs = !m.unreviewed && std::find(m.categories.begin(), m.categories.end(), "coop") == m.categories.end() && m.id != "vice-real-phone";
    const Reads how{onVise, m.vise, hooks, itself, programs};
    if (const auto c = j.find("claims"); c != j.end() && c->is_object()) {
        m.hotkeys = strings(*c, "hotkeys");
        for (const std::string& f : strings(*c, "files"))
            if (std::string in; inMods(f, in, how) && !in.empty()) m.claims.push_back(lower(in));
    }
    m.conflicts = strings(j, "conflicts");
    m.downloads = number(j, "downloads");
    m.stars = number(j, "stars");

    // The list isn't in order, and only the newest version counts: if that one can't be installed here, the mod has moved
    // on to something the store doesn't do, and an old version isn't offered in its place.
    const auto versions = j.find("versions");
    if (versions == j.end() || !versions->is_array()) return false;
    std::vector<const json*> order;
    for (const json& v : *versions)
        if (v.is_object() && !(v.contains("available") && v["available"] == false)) order.push_back(&v);
    std::stable_sort(order.begin(), order.end(), [](const json* a, const json* b) {
        const std::string x = str(*a, "released"), y = str(*b, "released");
        return x != y ? x > y : compareVersions(str(*a, "version"), str(*b, "version")) > 0;
    });
    for (size_t i = 0; i < order.size() && m.versions.size() < 5; i++) {
        Version v;
        if (readVersion(*order[i], v, how)) m.versions.push_back(std::move(v));
        else if (m.versions.empty() && order[i]->value("direct", json()) != true) return false;
    }
    if (m.versions.empty() || (m.vise && !onVise && !throughHook(m, *order[0]))) return false;
    if (onVise && !itself) {   // VISE has a ViceHook of its own for those that ask for that
        std::erase_if(m.needs, [](const Need& n) { return n.id == "vicehook"; });
        if (m.vise || hooks) m.needs.insert(m.needs.begin(), {"vise", m.viseLeast});
    }
    const std::string said = lower(m.name + " " + m.summary + " " + m.description);
    for (const char* word : {"18+", "nude", "nudity", "nsfw", "naked"}) m.adult = m.adult || said.find(word) != std::string::npos;
    shelve(m);
    m.sortName = lower(m.name);
    m.search = lower(m.name + "\n" + m.author + "\n" + m.summary + "\n" + m.id);
    for (const std::string& c : m.categories) m.search += "\n" + c + (c == kClothes ? " roupas" : c == kCars ? " carros" : "");
    return true;
}
}  // namespace

const Mod* Catalogue::find(std::string_view id) const {
    const auto i = index.find(std::string(id));
    return i == index.end() ? nullptr : &mods[i->second];
}

bool isAutoport(const Mod& m) {
    const std::string at = lower(m.homepage) + "/", is = "https://github.com/alphajack/autoport/";
    return at.starts_with(is);
}
bool addsCars(const Mod& m) { return m.packed || m.id == kCarLoader || isAutoport(m) || std::any_of(m.needs.begin(), m.needs.end(), [](const Need& n) { return n.id == kCarLoader; }); }
std::vector<std::string> programs(const Catalogue& list, const Mod& mod) {
    std::vector<std::string> out;
    const auto add = [&](const Mod* m) {
        if (m)
            for (const Rule& r : m->newest().rules)
                if (const std::string name = r.from.substr(r.from.rfind('/') + 1); r.program && std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
    };
    add(&mod);
    for (const Need& n : mod.needs) add(list.find(n.id));
    return out;
}

bool wantsNewer(const Catalogue& list, const Mod& mod) {
    if (list.vise && mod.vise) return !mod.viseLeast.empty() && !vise::version().empty() && compareVersions(mod.viseLeast, vise::version()) > 0;
    if (list.vise) return mod.hook && !mod.hookLeast.empty() && !list.bridge.empty() && compareVersions(mod.hookLeast, list.bridge) > 0;
    return mod.vise && compareVersions(mod.viseLeast, std::string(viseOn(list, mod)) + ".99") > 0;
}
// ViceHook 0.36 has VISE's plugin interface 1.10. It had 1.8, and a plugin that asks for a newer one doesn't start. What scripts
// can use is still that of VISE 0.8.
const char* viseOn(const Catalogue& hook, const Mod& mod) {
    const Mod* there = hook.find("vicehook");
    const bool scripts = std::any_of(mod.needs.begin(), mod.needs.end(), [](const Need& n) { return n.id == kLuau; });
    return !scripts && there && compareVersions(there->newest().name, kPluginHook) >= 0 ? "1.1" : "0.8";
}
std::shared_ptr<const Catalogue> side(const Catalogue& list, bool vise) {
    const Catalogue* is = list.vise == vise || !list.other ? &list : list.other;
    return {list.both.lock(), is};
}

bool signedByAviary(std::string_view json, std::string_view signature) { return hash::ed25519(json, signature, kAviaryKey); }
bool signedByUs(std::string_view more, std::string_view signature) { return hash::ed25519(more, signature, kMoreKey); }
std::string madeAt(std::string_view text) {
    const json j = json::parse(text, nullptr, false);
    return j.is_object() ? str(j, "generated") : "";
}

bool safePath(std::string_view path) {
    if (path.empty() || path.size() > 200) return false;
    size_t from = 0;
    while (from <= path.size()) {
        const size_t to = std::min(path.find('/', from), path.size());
        const std::string part = lower(path.substr(from, to - from));
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ' || part.front() == ' ') return false;
        for (const char c : part)
            if (static_cast<unsigned char>(c) < 32 || strchr("<>:\"\\|?*", c)) return false;
        const std::string stem = part.substr(0, part.find('.'));   // names Windows keeps for devices
        for (const char* device : {"con", "prn", "aux", "nul", "conin$", "conout$"})
            if (stem == device) return false;
        if (stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && isdigit(static_cast<unsigned char>(stem[3]))) return false;
        from = to + 1;
    }
    return true;
}

// Numbers as numbers, the rest as text; "1.2-beta" comes before "1.2".
int compareVersions(std::string_view a, std::string_view b) {
    const auto split = [](std::string_view v) {
        std::vector<std::string> out;
        if (v.size() > 1 && (v[0] == 'v' || v[0] == 'V') && isdigit(static_cast<unsigned char>(v[1]))) v.remove_prefix(1);
        for (size_t i = 0; i < v.size();) {
            const bool digit = isdigit(static_cast<unsigned char>(v[i])) != 0;
            const bool letter = isalpha(static_cast<unsigned char>(v[i])) != 0;
            size_t n = i;
            while (n < v.size() && (digit ? isdigit(static_cast<unsigned char>(v[n])) : letter ? isalpha(static_cast<unsigned char>(v[n])) : n == i)) n++;
            if (digit || letter) out.push_back(lower(v.substr(i, n - i)));
            i = n;
        }
        return out;
    };
    const auto x = split(a), y = split(b);
    for (size_t i = 0; i < std::max(x.size(), y.size()); i++) {
        const std::string p = i < x.size() ? x[i] : "", q = i < y.size() ? y[i] : "";
        const auto isNumber = [](const std::string& s) { return s.empty() || isdigit(static_cast<unsigned char>(s[0])); };
        if (isNumber(p) && isNumber(q)) {
            const unsigned long long m = strtoull(p.c_str(), nullptr, 10), n = strtoull(q.c_str(), nullptr, 10);
            if (m != n) return m < n ? -1 : 1;
        } else if (p != q) {
            if (isNumber(p)) return 1;    // a number, or nothing, beats a word such as "beta"
            if (isNumber(q)) return -1;
            return p < q ? -1 : 1;
        }
    }
    return 0;
}

namespace {
struct Both { Catalogue hook, vise; };

// The mods that need ViceHook, or a mod that does, and the newest ViceHook that takes.
std::unordered_set<std::string> onHook(const json& mods, std::unordered_map<std::string, std::string>& least) {
    std::unordered_set<std::string> out;
    for (bool more = true; more;) {
        more = false;
        for (const json& m : mods) {
            if (!m.is_object()) continue;
            const auto needs = m.find("requires");
            if (needs == m.end() || !needs->is_array()) continue;
            const std::string id = str(m, "id");
            for (const json& n : *needs) {
                if (!n.is_object()) continue;
                const std::string of = str(n, "id"), min = of == "vicehook" ? str(n, "min") : least[of];
                if (of != "vicehook" && !out.contains(of)) continue;
                more = out.insert(id).second || more;
                if (std::string& has = least[id]; !min.empty() && (has.empty() || compareVersions(min, has) > 0)) { has = min; more = true; }
            }
        }
    }
    return out;
}

// With this VISE Autoport adds the cars, out of their downloads. Those that need more than the loader stay as they are.
bool pack(Mod& m, const std::string& autoport) {   // "": the player has put it in, and it is used as it is
    const std::string file = m.newest().url.substr(m.newest().url.rfind('/') + 1);
    if (m.leans() || m.needs.size() != 1 || m.needs[0].id != kCarLoader || !lower(file).ends_with(".zip")) return false;
    std::erase_if(m.versions, [](const Version& v) { return !lower(v.url).ends_with(".zip"); });
    for (Version& v : m.versions) {
        Rule whole{"car.zip", cars::kFolder + m.id + ".zip"};
        whole.whole = true;
        v.rules = {whole};
        v.keep.clear();
    }
    m.needs = {{"vise", cars::kViseLeast}};
    if (!autoport.empty()) m.needs.push_back({autoport, cars::kLeast});
    return m.packed = true;
}

void fill(Catalogue& list, const json& mods, const std::unordered_set<std::string>& hooked, const std::unordered_map<std::string, std::string>& least) {
    std::vector<Mod> all;
    std::unordered_map<std::string, size_t> at;
    const auto add = [&](const json& entry, bool hidden) {
        Mod m;
        if (!readMod(entry, m, list.vise, hooked) || at.contains(m.id)) return;
        m.hidden = hidden;
        if (const auto i = least.find(m.id); i != least.end()) m.hookLeast = i->second;
        at.emplace(m.id, all.size());
        all.push_back(std::move(m));
    };
    for (const json& entry : mods) {
        list.listed++;
        add(entry, false);
    }
    for (const json& entry : mods) {
        if (!entry.is_object() || list.vise) continue;
        if (str(entry, "id") == "vicehook") add(part(entry, kLuau, "ViceLuau", "The part of ViceHook that runs scripts made for VISE."), true);
        if (str(entry, "id") == "vise") add(part(entry, kModules, "VISE script modules", "Modules from VISE that scripts made for it can use."), true);
    }
    if (const auto hook = at.find("vicehook"); !list.vise && hook != at.end() && compareVersions(all[hook->second].newest().name, kPluginHook) >= 0)
        for (Mod& m : all)
            if (m.vise && compareVersions(m.viseLeast, "0.9") >= 0 && std::any_of(m.newest().rules.begin(), m.newest().rules.end(), [](const Rule& r) { return r.plugins; }))
                for (Need& n : m.needs)
                    if (n.id == "vicehook" && compareVersions(n.least, kPluginHook) < 0) n.least = kPluginHook;
    // A mod whose needs can't be installed here, or their needs in turn, isn't offered.
    std::unordered_map<std::string, int> known;   // 1: being looked at, 2: fine, 3: not
    const std::function<bool(const std::string&)> fine = [&](const std::string& id) {
        int& state = known[id];
        if (state) return state != 3;
        const auto i = at.find(id);
        if (i == at.end()) {   // a player who has VISE needs no list for that
            state = list.vise && id == "vise" && vise::reachable() ? 2 : 3;
            return state == 2;
        }
        state = 1;
        bool ok = true;
        for (const Need& n : all[i->second].needs) ok = fine(n.id) && ok;
        known[id] = ok ? 2 : 3;
        return ok;
    };
    if (list.vise && list.carsOnVise != vise::TakesCars::No) {
        const bool byHand = list.carsOnVise == vise::TakesCars::ByHand;
        const auto i = std::find_if(all.begin(), all.end(), isAutoport);
        if (byHand || (i != all.end() && compareVersions(i->newest().name, cars::kLeast) >= 0 && fine(i->id)))
            for (Mod& m : all) pack(m, byHand ? "" : i->id);
        known.clear();
    }
    for (Mod& m : all)
        if (fine(m.id)) list.mods.push_back(m);
}
// A version that its author has and the list hasn't, as the list would say it: like the newest one there, whose rules it follows.
void addNewer(json& mods, const official::Release& r) {
    for (json& m : mods) {
        if (!m.is_object() || str(m, "id") != r.id || !m.contains("versions") || !m["versions"].is_array()) continue;
        const json* last = nullptr;
        for (const json& v : m["versions"]) {
            if (!v.is_object()) continue;
            if (compareVersions(str(v, "version"), r.version) >= 0) return;   // the list knows it, or has taken it out
            if (v.contains("available") && v["available"] == false) continue;
            if (!last || compareVersions(str(v, "version"), str(*last, "version")) > 0) last = &v;
        }
        if (!last || !last->contains("install") || !(*last)["install"].is_array()) return;
        json next = *last;
        const std::string old = str(*last, "version");
        if (old.empty()) return;
        for (json& rule : next["install"]) {
            if (!rule.is_object()) return;
            std::string from = str(rule, "from");
            for (size_t i = 0; (i = from.find(old, i)) != std::string::npos; i += r.version.size()) from.replace(i, old.size(), r.version);
            rule["from"] = from;
        }
        for (const auto& [from, to] : r.files)
            if (std::none_of(next["install"].begin(), next["install"].end(), [&](const json& rule) { return lower(str(rule, "from")) == lower(from); }))
                next["install"].push_back({{"from", from}, {"to", "{mods}/" + to}});
        next["version"] = r.version;
        next["released"] = std::max(r.released, str(*last, "released"));   // the order goes by date first
        next["asset"] = {{"url", r.url}, {"sha256", r.sha256}, {"size", r.size}};
        next["changelog"] = {{"en", r.changes}};
        next["direct"] = true;
        m["versions"].push_back(std::move(next));
        return;
    }
}
// "https://github.com/A/B/releases/..." to "https://github.com/a/b/", "" for an address elsewhere
std::string project(const std::string& url) {
    const std::string s = lower(url) + "/";
    if (!s.starts_with("https://github.com/")) return "";
    const size_t owner = s.find('/', 19), end = owner == std::string::npos ? owner : s.find('/', owner + 1);
    return end == std::string::npos ? "" : s.substr(0, end + 1);
}
// What the second list has and aVIary's hasn't. It can only bring ordinary mods from their own project's releases: nothing in it
// can take the place of a mod of the first list, or be something that other mods need.
void addMore(json& mods, std::string_view text) {
    json more = json::parse(text, nullptr, false);
    if (!more.is_object() || number(more, "schema") != 1 || !more.contains("mods") || !more["mods"].is_array()) return;
    std::unordered_set<std::string> there;   // projects, downloads and ids
    const auto each = [](const json& m, const auto& with) {
        if (const auto all = m.find("versions"); all != m.end() && all->is_array())
            for (const json& v : *all)
                if (const auto a = v.is_object() ? v.find("asset") : v.end(); v.is_object() && a != v.end() && a->is_object()) with(*a);
    };
    for (const json& m : mods) {
        if (!m.is_object()) continue;
        there.insert(project(str(m, "homepage")));
        there.insert(str(m, "id"));
        each(m, [&](const json& asset) { there.insert(project(str(asset, "url"))); there.insert(lower(str(asset, "sha256"))); });
    }
    there.erase("");
    for (json& m : more["mods"]) {
        if (!m.is_object() || !str(m, "id").starts_with("gh-") || there.contains(str(m, "id"))) continue;
        const std::string home = project(str(m, "homepage"));
        bool good = !home.empty() && !there.contains(home);
        each(m, [&](const json& asset) { good = good && lower(str(asset, "url")).starts_with(home + "releases/download/") && !there.contains(lower(str(asset, "sha256"))); });
        if (const auto needs = m.find("requires"); needs != m.end() && needs->is_array())
            for (const json& n : *needs) good = good && n.is_object() && (str(n, "id") == "vise" || str(n, "id") == "vicehook" || str(n, "id") == kCarLoader);
        if (!good) continue;
        there.insert(home);
        there.insert(str(m, "id"));
        m["kind"] = "mod";
        for (json& v : m["versions"])
            if (v.is_object()) v.erase("direct");
        json categories = json::array();
        for (const std::string& c : strings(m, "category", 3)) categories.push_back(c);
        categories.push_back(kUnreviewed);
        m["category"] = std::move(categories);
        mods.push_back(std::move(m));
    }
}
void nameOthers(Catalogue& list, const json& mods) {
    for (const json& m : mods) {
        const auto all = m.is_object() ? m.find("versions") : m.end();
        if (!m.is_object() || all == m.end() || !all->is_array() || list.find(str(m, "id"))) continue;
        if (std::any_of(all->begin(), all->end(), [](const json& v) { return v.is_object() && !(v.contains("available") && v["available"] == false); })) list.others.insert(str(m, "id"));
    }
}
void index(Catalogue& list) {
    for (size_t i = 0; i < list.mods.size(); i++) list.index.emplace(list.mods[i].id, i);
}
void lend(Catalogue& to, const Catalogue& from, size_t count) {   // what only runs on the other one is shown too
    for (size_t i = 0; i < count; i++) {
        if (from.mods[i].hidden || to.find(from.mods[i].id)) continue;
        to.mods.push_back(from.mods[i]);
        to.mods.back().elsewhere = true;
    }
}
}  // namespace

std::shared_ptr<const Catalogue> parse(std::string_view text, std::string& error, const std::vector<official::Release>& newer, std::string_view more) {
    json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("mods") || !j["mods"].is_array()) { error = "it is not a list of mods"; return nullptr; }
    if (number(j, "schema") != 1) { error = "it is in a newer format; the store needs an update"; return nullptr; }
    for (const official::Release& r : newer) addNewer(j["mods"], r);
    addMore(j["mods"], more);
    std::unordered_map<std::string, std::string> least;
    const std::unordered_set<std::string> hooked = onHook(j["mods"], least);
    auto both = std::make_shared<Both>();
    both->vise.vise = true;
    both->vise.other = &both->hook;
    both->hook.other = &both->vise;
    for (const json& m : j["mods"])
        if (m.is_object() && str(m, "id") == "vise")
            if (const auto all = m.find("versions"); all != m.end() && all->is_array())
                for (const json& v : *all)
                    if (const auto p = v.is_object() ? v.find("provides") : v.end(); v.is_object() && p != v.end() && p->is_array())
                        for (const json& one : *p)
                            if (one.is_object() && str(one, "id") == "vicehook" && compareVersions(str(one, "version"), both->vise.bridge) > 0) both->vise.bridge = str(one, "version");
    for (Catalogue* list : {&both->hook, &both->vise}) {
        list->generated = str(j, "generated");
        list->both = both;
        list->carsOnVise = vise::takesCars();
        fill(*list, j["mods"], hooked, least);
        index(*list);
    }
    const size_t hooks = both->hook.mods.size(), vises = both->vise.mods.size();
    lend(both->hook, both->vise, vises);
    lend(both->vise, both->hook, hooks);
    index(both->hook);
    index(both->vise);
    nameOthers(both->hook, j["mods"]);
    nameOthers(both->vise, j["mods"]);
    if (both->hook.mods.empty()) { error = "none of its mods can be installed"; return nullptr; }
    return {both, vise::reachable() ? &both->vise : &both->hook};
}
}  // namespace ms::store
