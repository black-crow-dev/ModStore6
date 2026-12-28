#include "store/official.h"
#include <algorithm>
#include <mutex>
#include <nlohmann/json.hpp>
#include "core/files.h"
#include "core/hash.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/text.h"
#include "store/catalogue.h"

namespace ms::store::official {
namespace {
using nlohmann::json;
constexpr char kViseKey[] = "RWQoFIylBEuwfoV37G1wCAoikk04TaMTY/gDsJ5B3RpomEAVrfy+nsSL";   // printed with VISE 1.2.0, the first signed one
constexpr uint64_t kLargest = 256u << 20;

struct Source {
    const char *id, *repository;
    std::vector<const char*> proofs;   // files of the release that say what the download has to be
};
const Source kSources[] = {{"vise", "letilav0/VISE", {"SHA256SUMS.txt", "SHA256SUMS.txt.minisig"}},
                           {"vicehook", "0x000NULL/vicehook", {"vicehook-bundle.json"}}};

std::mutex g_lock;   // for the file
Get g_get = [](const net::Request& r, std::string& body) { return net::get(r, body); };

std::filesystem::path file() { return paths::data() / L"cache" / L"official.json"; }

std::string text(const json& j, const char* key) {
    if (!j.is_object()) return "";
    const auto i = j.find(key);
    return i != j.end() && i->is_string() ? i->get<std::string>() : "";
}
uint64_t number(const json& j, const char* key) {
    const auto i = j.find(key);
    return i != j.end() && i->is_number_unsigned() ? i->get<uint64_t>() : 0;
}
bool isSum(const std::string& s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }

// "v1.2.0" to "1.2.0". It becomes part of addresses and file names, so nothing else is let through.
std::string versionOf(const json& release) {
    std::string tag = text(release, "tag_name");
    if (tag.size() < 4 || tag.size() > 24 || tag[0] != 'v') return "";
    tag.erase(0, 1);
    const bool plain = tag.find_first_not_of("0123456789.") == std::string::npos && tag.front() != '.' && tag.back() != '.' && tag.find("..") == std::string::npos;
    return plain ? tag : "";
}
std::string address(const Source& of, const std::string& version, const std::string& name) {
    return std::string("https://github.com/") + of.repository + "/releases/download/v" + version + "/" + name;
}

// They say which download is for whom, and the store has chosen.
std::string withoutTables(const std::string& notes) {
    std::string out;
    for (size_t at = 0; at < notes.size();) {
        const size_t end = std::min(notes.find('\n', at), notes.size() - 1) + 1;
        if (notes[at] != '|') out.append(notes, at, end - at);
        at = end;
    }
    return out;
}

// What both have in common: the release is out, and has the download.
bool begin(const Source& of, const json& about, const std::string& before, Release& r, std::string& error) {
    r.id = of.id;
    r.version = versionOf(about);
    if (r.version.empty()) { error = "it has no version that is understood"; return false; }
    if (about.value("draft", json()) != false || about.value("prerelease", json()) != false) { error = "it is not out yet"; return false; }
    r.released = text(about, "published_at").substr(0, 10);
    if (r.released.size() != 10) { error = "it has no date"; return false; }
    r.changes = withoutTables(text(about, "body"));
    const std::string name = before + r.version + "-windows-x64.zip";
    r.url = address(of, r.version, name);
    if (const auto assets = about.find("assets"); assets != about.end() && assets->is_array())
        for (const json& a : *assets)
            if (a.is_object() && text(a, "name") == name) {
                r.size = number(a, "size");
                r.sha256 = text(a, "digest");   // "sha256:...", as GitHub worked it out
                if (r.sha256.starts_with("sha256:")) r.sha256.erase(0, 7);
            }
    if (!r.size || r.size > kLargest || !isSum(r.sha256)) { error = "it has no " + name; return false; }
    return true;
}

json stored() {
    json j = json::parse(files::read(file(), 4u << 20).value_or(""), nullptr, false);
    return j.is_object() ? j : json::object();
}

std::optional<Release> read(const Source& of, const json& kept, std::string& error) {
    if (!kept.is_object()) { error = "nothing yet"; return std::nullopt; }
    const std::string release = text(kept, "release");
    const auto proof = [&](size_t i) { return text(kept, of.proofs[i]); };
    return of.proofs.size() == 2 ? vise(release, proof(0), proof(1), error) : viceHook(release, proof(0), error);
}

net::Reply ask(const std::string& url, uint64_t most, std::string& body, const std::string& etag = "", const char* accept = "") {
    net::Request r;
    r.url = url;
    r.most = most;
    r.etag = etag;
    r.accept = accept;
    body.clear();
    return g_get(r, body);
}

// True when `kept` is to be saved.
bool lookAt(const Source& of, json& kept) {
    std::string body, error;
    const auto had = read(of, kept, error);
    const net::Reply reply = ask(std::string("https://api.github.com/repos/") + of.repository + "/releases/latest", 2u << 20, body, had ? text(kept, "etag") : "", "application/vnd.github+json");
    if (reply.status == 304) return false;
    if (reply.status == 404) { kept = nullptr; log("official: %s has no release", of.id); return true; }
    if (!reply.ok()) { log("official: %s: %s", of.id, reply.error.c_str()); return false; }   // what is known stays
    const std::string version = versionOf(json::parse(body, nullptr, false));
    json next{{"release", body}, {"etag", reply.etag}};
    if (version.empty()) error = "it has no version that is understood";
    else {
        error.clear();
        for (const char* name : of.proofs) {
            std::string proof;
            const net::Reply got = ask(address(of, version, name), 256u << 10, proof);
            if (got.status == 0 || got.status >= 500 || got.status == 429) { log("official: %s %s: %s: %s", of.id, version.c_str(), name, got.error.c_str()); return false; }
            next[name] = proof;
        }
        if (read(of, next, error)) {
            if (!had || had->version != version) log("official: %s %s is out", of.id, version.c_str());
            kept = std::move(next);
            return true;
        }
    }
    log("official: %s %s is left to the list: %s", of.id, version.c_str(), error.c_str());
    // An older one than we know means that the author took that back.
    if (had && !version.empty() && compareVersions(version, had->version) < 0) { kept = nullptr; return true; }
    return false;
}
}  // namespace

std::optional<Release> vise(std::string_view release, std::string_view sums, std::string_view signature, std::string& error) {
    Release r;
    const json about = json::parse(release, nullptr, false);
    if (!begin(kSources[0], about, "VISE-Runner-Bundle-", r, error)) return std::nullopt;
    std::string said;
    if (!hash::minisign(sums, signature, kViseKey, said)) { error = "the signature doesn't fit"; return std::nullopt; }
    if (said != "VISE release v" + r.version) { error = "the signature is for something else"; return std::nullopt; }
    const std::string line = r.sha256 + "  " + r.url.substr(r.url.rfind('/') + 1);
    for (size_t at = 0; at < sums.size();) {
        const size_t end = std::min(sums.find('\n', at), sums.size());
        std::string_view one = sums.substr(at, end - at);
        if (one.ends_with('\r')) one.remove_suffix(1);
        if (one == line) return r;
        at = end + 1;
    }
    error = "the download isn't the signed one";
    return std::nullopt;
}

// The file that ViceHook makes for mod managers: https://github.com/0x000NULL/vicehook/blob/main/docs/LAUNCHERS.md
std::optional<Release> viceHook(std::string_view release, std::string_view bundle, std::string& error) {
    Release r;
    const json about = json::parse(release, nullptr, false), b = json::parse(bundle, nullptr, false);
    if (!begin(kSources[1], about, "ViceHook-", r, error)) return std::nullopt;
    const json none = json::object();
    if (!b.is_object() || b.value("schema", json()) != 1 || text(b, "name") != "ViceHook") { error = "its bundle is in a format that isn't known"; return std::nullopt; }
    const json& zip = b.contains("zip") && b["zip"].is_object() ? b["zip"] : none;
    if (text(b, "version") != r.version || text(zip, "url") != r.url || text(zip, "sha256") != r.sha256 || number(zip, "size") != r.size) {
        error = "its bundle is about another download";
        return std::nullopt;
    }
    const json& games = b.contains("game_builds") ? b["game_builds"] : none;
    if (!games.is_array() || std::find(games.begin(), games.end(), "1.0.2.1") == games.end()) { error = "it is for another version of the game"; return std::nullopt; }
    if (const auto files = b.find("files"); files != b.end() && files->is_array())
        for (const json& f : *files) {
            const std::string from = text(f, "path"), to = text(f, "to"), end = lower(to);
            if (!safePath(from) || !to.starts_with("mods/") || !safePath(to.substr(5)) || to.find_first_of("[]{}") != std::string::npos ||
                !(end.ends_with(".asi") || end.ends_with(".dll"))) { error = "it has a file that goes somewhere unknown"; return std::nullopt; }
            r.files.emplace_back(from, to.substr(5));
        }
    if (r.files.empty()) { error = "its bundle names no files"; return std::nullopt; }
    return r;
}

std::vector<Release> known() {
    json kept;
    {
        std::lock_guard lock(g_lock);
        kept = stored();
    }
    std::vector<Release> out;
    std::string error;
    for (const Source& s : kSources)
        if (auto r = read(s, kept.value(s.id, json()), error); r && text(kept, "refused").find(r->sha256) == std::string::npos) out.push_back(std::move(*r));
    return out;
}

void look() {
    json kept;
    {
        std::lock_guard lock(g_lock);
        kept = stored();
    }
    for (const Source& s : kSources) {
        json one = kept.value(s.id, json());
        if (!lookAt(s, one)) continue;
        std::lock_guard lock(g_lock);
        json now = stored();   // something may have been refused meanwhile
        now[s.id] = std::move(one);
        if (!files::write(file(), now.dump(1, ' ', false, json::error_handler_t::replace))) log("official: it could not be saved");
    }
}

void refuse(std::string_view sha256) {
    std::lock_guard lock(g_lock);
    json now = stored();
    std::string all = text(now, "refused");
    if (all.find(sha256) != std::string::npos) return;
    if (all.size() > 1000) all.clear();
    now["refused"] = all + std::string(sha256) + " ";
    files::write(file(), now.dump(1, ' ', false, json::error_handler_t::replace));
}

void pretend(Get get) { g_get = std::move(get); }
}  // namespace ms::store::official
