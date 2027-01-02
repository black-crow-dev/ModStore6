#include "store/list.h"
#include <windows.h>
#include <mutex>
#include "core/files.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/paths.h"
#include "net/http.h"
#include "store/official.h"
#include "store/vise_home.h"

namespace ms::store::list {
namespace {
constexpr char kMain[] = "https://raw.githubusercontent.com/CrumbleCode/aVIary-registry/published/index.json";
constexpr char kMainSignature[] = "https://raw.githubusercontent.com/CrumbleCode/aVIary-registry/published/index.json.sig";
constexpr char kSpare[] = "https://api.github.com/repos/CrumbleCode/aVIary-registry/contents/index.json?ref=published";
constexpr char kSpareSignature[] = "https://api.github.com/repos/CrumbleCode/aVIary-registry/contents/index.json.sig?ref=published";
constexpr char kMore[] = "https://raw.githubusercontent.com/black-crow-dev/ModStore6/list/list.json";
constexpr char kMoreSignature[] = "https://raw.githubusercontent.com/black-crow-dev/ModStore6/list/list.json.sig";
constexpr ULONGLONG kFreshFor = 10 * 60 * 1000;
constexpr uint64_t kMost = 32u << 20;

std::mutex g_lock;
State g_state;
void (*g_changed)();
ULONGLONG g_checkedAt;   // when the newest was last fetched, in this run of the game
bool g_open;
bool g_again;            // it is being read again for another VISE
std::string g_newer;     // the versions straight from their authors that the list was read with

std::filesystem::path file(const wchar_t* name) { return paths::data() / L"cache" / name; }

template <class Change> void change(Change with) {
    void (*tell)();
    {
        std::lock_guard lock(g_lock);
        with(g_state);
        g_state.change++;
        tell = g_changed;
    }
    if (tell) tell();
}

std::string nameOf(const std::vector<official::Release>& all) {
    std::string out;
    for (const official::Release& r : all) out += r.sha256 + " ";
    return out;
}
// The second list, "" when there is none or it was changed on the disk.
std::string second() {
    const auto json = files::read(file(L"more.json"), kMost), signature = files::read(file(L"more.json.sig"), 4096);
    return json && signature && signedByUs(*json, *signature) ? *json : "";
}
std::shared_ptr<const Catalogue> check(const std::string& json, const std::string& signature, std::string& problem) {
    if (!signedByAviary(json, signature)) { problem = "the signature doesn't fit"; return nullptr; }
    const auto newer = official::known();
    auto mods = parse(json, problem, newer, second());
    if (mods) g_newer = nameOf(newer);
    return mods;
}
std::shared_ptr<const Catalogue> copy(std::string& problem) {
    const auto json = files::read(file(L"index.json"), kMost), signature = files::read(file(L"index.json.sig"), 4096);
    problem = "there is no copy yet";
    return json && signature ? check(*json, *signature, problem) : nullptr;
}

struct Fetched { std::string json, signature, etag, problem; bool same = false; };

Fetched fetch(const char* url, const char* signatureUrl, const std::string& etag, const char* accept, bool (*fits)(std::string_view, std::string_view)) {
    Fetched f;
    // The list and its signature are two files. Right after a new list appears they can be one apart, so try twice.
    for (int attempt = 0; attempt < 2; attempt++) {
        if (attempt) Sleep(1500);
        net::Request r;
        r.url = url;
        r.accept = accept;
        r.most = kMost;
        r.etag = etag;
        const net::Reply reply = net::get(r, f.json);
        if (reply.status == 304) { f.same = true; return f; }
        if (!reply.ok()) { f.problem = reply.error; return f; }
        f.etag = reply.etag;
        r.url = signatureUrl;
        r.etag.clear();
        r.most = 4096;
        const net::Reply second = net::get(r, f.signature);
        if (!second.ok()) { f.problem = "signature: " + second.error; return f; }
        f.problem.clear();
        if (fits(f.json, f.signature)) return f;
        f.problem = "the signature doesn't fit";
    }
    return f;
}

void load() {
    std::string problem;
    const auto mods = copy(problem);
    if (mods) log("list: the copy of %s, %zu of %d mods can be installed", mods->generated.c_str(), mods->mods.size(), mods->listed);
    else log("list: %s", problem.c_str());
    if (mods) change([&](State& s) { if (g_open && !s.mods) s.mods = mods; });
}

// Fetches the second list. True: there is a newer one on the disk. Whatever goes wrong here, the first list stays as it is.
bool more() {
    const std::string had = second();
    const Fetched f = fetch(kMore, kMoreSignature, had.empty() ? "" : files::read(file(L"more.etag"), 1024).value_or(""), "", signedByUs);
    const bool newer = f.problem.empty() && !f.same && madeAt(f.json) > madeAt(had);
    log("list: the second one: %s", !f.problem.empty() ? f.problem.c_str() : newer ? "a newer one" : "still the newest");
    if (!newer) return false;
    if (files::write(file(L"more.json"), f.json) && files::write(file(L"more.json.sig"), f.signature)) return files::write(file(L"more.etag"), f.etag);
    log("list: the copy of the second one could not be saved");
    return false;
}

void update() {
    const ULONGLONG began = GetTickCount64();
    std::shared_ptr<const Catalogue> had = now().mods;
    const std::string etag = had ? files::read(file(L"index.etag"), 1024).value_or("") : "";
    Fetched f = fetch(kMain, kMainSignature, etag, "", signedByAviary);
    if (!f.problem.empty()) {
        log("list: %s; trying the other address", f.problem.c_str());
        f = fetch(kSpare, kSpareSignature, "", "application/vnd.github.raw+json", signedByAviary);
        f.etag.clear();   // belongs to the other address
    }
    std::shared_ptr<const Catalogue> mods;
    if (f.problem.empty() && !f.same) mods = check(f.json, f.signature, f.problem);
    // A signed list stays valid for ever. An older one than we have must not come back, or a mod taken out could return.
    if (mods && had && mods->generated < had->generated) { mods = nullptr; f.same = true; }
    if (mods) {
        if (files::write(file(L"index.json"), f.json) && files::write(file(L"index.json.sig"), f.signature)) files::write(file(L"index.etag"), f.etag);
        else log("list: the copy could not be saved");
    }
    log("list: %s after %llu ms", f.same ? "still the newest" : mods ? "a newer one" : f.problem.c_str(), GetTickCount64() - began);
    const bool failed = !mods && !f.same;
    if (!failed) g_checkedAt = GetTickCount64();
    change([&](State& s) {
        s.offline = failed;
        s.problem = f.problem;
        if (mods && g_open) s.mods = mods;
    });
    // VISE and ViceHook may be further than the list, and the second list may have more. It is read again only when that changed something.
    if (!failed) official::look();
    const bool fuller = !failed && more();
    std::shared_ptr<const Catalogue> again;
    if (fuller || nameOf(official::known()) != g_newer) again = copy(f.problem);
    change([&](State& s) {
        s.loading = false;
        if (again && g_open && s.mods && again->generated >= s.mods->generated) s.mods = again;
    });
}

void begin(bool withCopy) {
    {
        std::lock_guard lock(g_lock);
        if (g_state.loading) return;
        g_state.loading = true;
        g_state.change++;
    }
    jobs::post([withCopy] {
        if (withCopy) load();
        const bool fresh = withCopy && g_checkedAt && GetTickCount64() - g_checkedAt < kFreshFor && now().mods;
        if (fresh) change([](State& s) { s.loading = false; });
        else update();
    }, true);
}
}  // namespace

State now() {   // the side changes with what the player uses, and what adds cars with the version of VISE
    const bool vise = vise::reachable();
    const vise::TakesCars cars = vise::takesCars();
    std::lock_guard lock(g_lock);
    if (g_state.mods && g_state.mods->carsOnVise != cars && !g_again) {
        g_again = true;
        jobs::post([] {
            std::string problem;
            const auto mods = copy(problem);
            change([&](State& s) { if (mods && g_open && s.mods) { s.mods = mods; g_again = false; } });   // without a copy it isn't tried again
        });
    }
    if (g_state.mods && g_state.mods->vise != vise) g_state.mods = side(*g_state.mods, vise);
    return g_state;
}
void open(void (*changed)()) {
    {
        std::lock_guard lock(g_lock);
        g_changed = changed;
        g_open = true;
    }
    begin(true);
}
void refresh() { begin(false); }
void close() {
    std::lock_guard lock(g_lock);
    g_open = g_again = false;
    g_state.mods = nullptr;
}
}  // namespace ms::store::list
