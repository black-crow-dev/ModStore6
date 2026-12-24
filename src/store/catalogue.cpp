#include "store/catalogue.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <unordered_set>
#include "core/hash.h"
#include "core/text.h"
#include "net/http.h"
#include "nlohmann/json.hpp"

namespace ms::store {
namespace {
using json = nlohmann::json;
constexpr char kAviaryKey[] = "KKw72u6HhVBbzhwQ3R2Joe+0QqtFpDpha4jct1qmIPM=";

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

// "{mods}/x" to "x". Anything else is outside the mods folder.
bool inMods(const std::string& place, std::string& out) {
    if (!place.starts_with("{mods}/")) return false;
    out = place.substr(7);
    std::string plain = out;
    if (!plain.empty() && plain.back() == '/') plain.pop_back();
    return plain.empty() || safePath(plain);
}

bool readVersion(const json& j, Version& v) {
    if (!j.is_object() || has(j, "installer") || has(j, "launch")) return false;
    if (const auto a = j.find("available"); a != j.end() && a->is_boolean() && !a->get<bool>()) return false;
    v.name = str(j, "version");
    v.released = str(j, "released");
    const auto asset = j.find("asset");
    if (v.name.empty() || asset == j.end() || !asset->is_object()) return false;
    v.url = str(*asset, "url");
    v.sha256 = lower(str(*asset, "sha256"));
    v.size = static_cast<uint64_t>(std::max<int64_t>(0, number(*asset, "size")));
    const std::string host = net::hostOf(v.url), name = lower(v.url);
    if ((host != "github.com" && host != "git.gtahub.st") || !(ends(name, ".zip") || ends(name, ".dll") || ends(name, ".asi")) || v.size == 0 ||
        v.sha256.size() != 64 || v.sha256.find_first_not_of("0123456789abcdef") != std::string::npos)
        return false;
    if (const auto b = j.find("builds"); b != j.end() && b->is_object()) {
        const std::string vodka = str(*b, "vodka");
        if (vodka == "broken") return false;
        v.works = vodka == "works";
    }
    const auto install = j.find("install");
    if (install == j.end() || !install->is_array() || install->empty()) return false;
    for (const json& r : *install) {
        if (!r.is_object() || has(r, "program") || has(r, "web")) return false;   // programs of their own
        Rule rule{str(r, "from"), {}};
        if (rule.from.empty() || !inMods(str(r, "to"), rule.to)) return false;
        v.rules.push_back(std::move(rule));
    }
    for (const std::string& k : strings(j, "keep_on_update"))
        if (std::string in; inMods(k, in) && !in.empty()) v.keep.push_back(lower(in));
    v.changes = english(j, "changelog");
    return true;
}

bool readMod(const json& j, Mod& m) {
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
    m.summary = english(j, "summary");
    m.description = english(j, "description");
    m.howTo = english(j, "how_to_use");
    m.created = str(j, "repo_created");
    for (std::string& url : strings(j, "images", 12))
        if (net::isHttps(url)) m.images.push_back(std::move(url));
    if (const auto c = j.find("claims"); c != j.end() && c->is_object()) {
        m.hotkeys = strings(*c, "hotkeys");
        for (const std::string& f : strings(*c, "files"))
            if (std::string in; inMods(f, in) && !in.empty()) m.claims.push_back(lower(in));
    }
    if (const auto r = j.find("requires"); r != j.end() && r->is_array())
        for (const json& n : *r)
            if (n.is_object()) m.needs.push_back({str(n, "id"), str(n, "min")});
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
        if (readVersion(*order[i], v)) m.versions.push_back(std::move(v));
        else if (i == 0) return false;
    }
    if (m.versions.empty()) return false;
    const std::string said = lower(m.name + " " + m.summary + " " + m.description);
    for (const char* word : {"18+", "nude", "nudity", "nsfw", "naked"}) m.adult = m.adult || said.find(word) != std::string::npos;
    m.sortName = lower(m.name);
    m.search = lower(m.name + "\n" + m.author + "\n" + m.summary + "\n" + m.id);
    for (const std::string& c : m.categories) m.search += "\n" + c;
    return true;
}
}  // namespace

const Mod* Catalogue::find(std::string_view id) const {
    const auto i = index.find(std::string(id));
    return i == index.end() ? nullptr : &mods[i->second];
}

bool signedByAviary(std::string_view json, std::string_view signature) { return hash::ed25519(json, signature, kAviaryKey); }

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

std::shared_ptr<const Catalogue> parse(std::string_view text, std::string& error) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("mods") || !j["mods"].is_array()) { error = "it is not a list of mods"; return nullptr; }
    if (number(j, "schema") != 1) { error = "it is in a newer format; the store needs an update"; return nullptr; }
    auto list = std::make_shared<Catalogue>();
    list->generated = str(j, "generated");
    std::vector<Mod> all;
    std::unordered_map<std::string, size_t> at;
    for (const json& entry : j["mods"]) {
        list->listed++;
        Mod m;
        if (!readMod(entry, m) || at.contains(m.id)) continue;
        at.emplace(m.id, all.size());
        all.push_back(std::move(m));
    }
    // A mod whose needs can't be installed here, or their needs in turn, isn't offered.
    std::unordered_map<std::string, int> known;   // 1: being looked at, 2: fine, 3: not
    const std::function<bool(const std::string&)> fine = [&](const std::string& id) {
        int& state = known[id];
        if (state) return state != 3;
        const auto i = at.find(id);
        if (i == at.end()) { state = 3; return false; }
        state = 1;
        bool ok = true;
        for (const Need& n : all[i->second].needs) ok = fine(n.id) && ok;
        known[id] = ok ? 2 : 3;
        return ok;
    };
    for (Mod& m : all)
        if (fine(m.id)) list->mods.push_back(m);
    for (size_t i = 0; i < list->mods.size(); i++) list->index.emplace(list->mods[i].id, i);
    if (list->mods.empty()) { error = "none of its mods can be installed"; return nullptr; }
    return list;
}
}  // namespace ms::store
