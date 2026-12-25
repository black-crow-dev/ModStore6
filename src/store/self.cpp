#include "store/self.h"
#include <windows.h>
#include <algorithm>
#include <ctime>
#include <mutex>
#include <nlohmann/json.hpp>
#include "core/files.h"
#include "core/hash.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/settings.h"
#include "core/version.h"
#include "store/self_key.h"

namespace ms::store::self {
namespace {
using nlohmann::json;
namespace fs = std::filesystem;
constexpr char kAbout[] = "https://github.com/black-crow-dev/ModStore6/releases/latest/download/update.json";
constexpr char kFiles[] = "https://github.com/black-crow-dev/ModStore6/releases/download/";   // where a release's file has to be
constexpr int64_t kDay = 24 * 60 * 60;
constexpr ULONGLONG kAgain = 60 * 60 * 1000;   // after a try that failed
constexpr uint64_t kMost = 32u << 20;
constexpr int kStarts = 2;                     // an update gets this many starts to show that it works

// What is remembered from one start of the game to the next.
struct Memory {
    int64_t checked = 0;
    std::string trying, refused;   // the version that was put in and has yet to work; the last that didn't
    int starts = 0;
};

std::mutex g_lock;
State g_state;
void (*g_changed)();
bool g_looking;
ULONGLONG g_triedAt;
fs::path g_dll;
Pretend g_as{kOurKey, MODSTORE_VERSION, [](const net::Request& r, std::string& body) { return net::get(r, body); }};

fs::path memoryFile() { return paths::data() / L"update.json"; }
fs::path about() { return paths::data() / L"cache" / L"update.json"; }
fs::path aboutSignature() { return paths::data() / L"cache" / L"update.json.sig"; }
fs::path previous() { return paths::data() / L"previous" / L"ModStore.dll.old"; }

std::string text(const json& j, const char* key) { const auto i = j.find(key); return i != j.end() && i->is_string() ? i->get<std::string>() : ""; }
int64_t number(const json& j, const char* key) { const auto i = j.find(key); return i != j.end() && i->is_number_integer() ? i->get<int64_t>() : 0; }

Memory remember() {
    const json j = json::parse(files::read(memoryFile(), 65536).value_or(""), nullptr, false);
    if (!j.is_object()) return {};
    return {number(j, "checked"), text(j, "trying"), text(j, "refused"), static_cast<int>(number(j, "starts"))};
}
template <class With> bool revise(With with) {   // looking and installing can happen at the same time
    static std::mutex one;
    std::lock_guard lock(one);
    Memory m = remember();
    with(m);
    return files::write(memoryFile(), json{{"checked", m.checked}, {"trying", m.trying}, {"refused", m.refused}, {"starts", m.starts}}.dump(1));
}

void change(Phase phase, const Release* next = nullptr) {
    void (*tell)();
    {
        std::lock_guard lock(g_lock);
        if (phase == Phase::Found && (g_state.phase == Phase::Working || g_state.phase == Phase::Ready)) return;
        g_state.phase = phase;
        if (next) g_state.next = *next;
        tell = g_changed;
    }
    if (tell) tell();
}

bool move(const fs::path& from, const fs::path& to) {
    std::error_code ignored;
    fs::create_directories(to.parent_path(), ignored);
    return files::move(from, to);
}

// Windows lets a DLL that is loaded be renamed, but not deleted or written to. So the running one moves aside.
bool put(const Release& r, const std::string& dll) {
    const fs::path fresh = paths::data() / L"update" / L"ModStore.dll.new";
    if (!files::write(fresh, dll)) return false;
    if (!revise([&](Memory& m) { m.trying = r.version; m.starts = 0; })) return false;
    if (!move(g_dll, previous())) log("update: this version could not be moved aside (error %lu)", GetLastError());
    else if (move(fresh, g_dll)) return true;
    else {
        log("update: the new version could not be put in (error %lu)", GetLastError());
        if (!move(previous(), g_dll)) log("update: ModStore.dll is now %ls; move it back by hand (error %lu)", previous().c_str(), GetLastError());
    }
    revise([](Memory& m) { m.trying.clear(); });
    return false;
}

void work(const Release r) {
    net::Request q;
    q.url = r.url;
    q.most = kMost;
    std::string dll;
    const net::Reply reply = g_as.get(q, dll);
    std::string problem = reply.ok() ? "" : reply.error;
    if (problem.empty() && (dll.size() != r.size || hash::sha256(std::string_view(dll)) != r.sha256)) problem = "the file isn't the one that was signed for";
    if (problem.empty() && !put(r, dll)) problem = "the files could not be written";
    if (problem.empty()) log("update: %s is in place of %s; it is used from the next start", r.version.c_str(), g_as.version.c_str());
    else log("update: %s was not installed: %s", r.version.c_str(), problem.c_str());
    change(problem.empty() ? Phase::Ready : Phase::Failed);
}

void offer(const Release& r) {
    if (!newer(r.version, g_as.version) || r.version == now().next.version) return;
    log("update: Mod Store %s is out", r.version.c_str());
    change(Phase::Found, &r);
}

void ask() {
    const Memory m = remember();
    const int64_t today = time(nullptr);
    const bool due = m.checked > today || today - m.checked >= kDay;
    if (!due || (g_triedAt && GetTickCount64() - g_triedAt < kAgain) || now().phase == Phase::Working || now().phase == Phase::Ready) return;
    g_triedAt = GetTickCount64();
    net::Request q;
    q.url = kAbout;
    q.most = 65536;
    std::string json, signature;
    net::Reply reply = g_as.get(q, json);
    q.url += ".sig";
    if (reply.ok()) reply = g_as.get(q, signature);
    const auto found = reply.ok() ? read(json, signature, g_as.key) : std::nullopt;
    if (!found) { log("update: could not look for a new version: %s", reply.ok() ? "the signature or the file isn't right" : reply.error.c_str()); return; }
    files::write(about(), json);
    files::write(aboutSignature(), signature);
    revise([&](Memory& was) { was.checked = today; });
    offer(*found);
}

void look() {
    if (const auto json = files::read(about(), 65536), signature = files::read(aboutSignature(), 4096); json && signature)
        if (const auto known = read(*json, *signature, g_as.key)) offer(*known);
    ask();
    // Only now: what was known may not be the newest any more.
    if (const State is = now(); is.phase == Phase::Found && settings::updatesAlone() && remember().refused != is.next.version) install();
}
}  // namespace

bool newer(std::string_view a, std::string_view b) {
    while (!a.empty() || !b.empty()) {
        const auto part = [](std::string_view& s) {
            unsigned n = 0;
            size_t i = 0;
            for (; i < s.size() && s[i] != '.'; i++)
                if (s[i] >= '0' && s[i] <= '9' && n < 100000000) n = n * 10 + (s[i] - '0');
            s.remove_prefix(std::min(s.size(), i + 1));
            return n;
        };
        const unsigned x = part(a), y = part(b);
        if (x != y) return x > y;
    }
    return false;
}

std::optional<Release> read(const std::string& about, const std::string& signature, const std::string& key) {
    if (key.empty() || !hash::ed25519(about, signature, key)) return std::nullopt;
    const json j = json::parse(about, nullptr, false);
    if (!j.is_object() || number(j, "format") != 1) return std::nullopt;
    Release r{text(j, "version"), text(j, "released"), text(j, "url"), text(j, "sha256"), static_cast<uint64_t>(std::max<int64_t>(0, number(j, "size"))), {}, {}};
    if (const auto notes = j.find("notes"); notes != j.end() && notes->is_object()) {
        r.english = text(*notes, "en");
        r.portuguese = text(*notes, "pt");
    }
    const bool plain = !r.version.empty() && r.version.size() < 20 && r.version.find_first_not_of("0123456789.") == std::string::npos;
    if (!plain || !r.url.starts_with(kFiles) || r.sha256.size() != 64 || !r.size || r.size > kMost) return std::nullopt;
    return r;
}

bool begin(const fs::path& dll) {
    g_dll = dll;
    const Memory m = remember();
    if (m.trying.empty()) return true;
    if (m.trying != g_as.version) {   // another one was put in by hand
        revise([](Memory& was) { was.trying.clear(); });
        return true;
    }
    if (m.starts < kStarts) { revise([](Memory& was) { was.starts++; }); return true; }
    log("update: %s did not start properly %d times", m.trying.c_str(), kStarts);
    std::error_code e;
    const fs::path aside = paths::data() / L"trash" / L"ModStore.dll.old";
    revise([](Memory& was) { was.refused = was.trying; was.trying.clear(); });
    if (!fs::exists(previous(), e) || !move(dll, aside)) { log("update: the version from before could not be put back"); return true; }
    if (!move(previous(), dll)) { move(aside, dll); log("update: the version from before could not be put back"); return true; }
    log("update: the version from before is back; it is used from the next start");
    return false;
}

void started() {
    const Memory m = remember();
    if (m.trying.empty() || m.trying != g_as.version) return;
    log("update: %s works", m.trying.c_str());
    revise([](Memory& was) { was.trying.clear(); was.starts = 0; });
}

State now() {
    std::lock_guard lock(g_lock);
    return g_state;
}

void open(void (*changed)()) {
    {
        std::lock_guard lock(g_lock);
        g_changed = changed;
        if (g_looking || g_as.key.empty() || g_dll.empty() || !settings::lookForUpdates() || g_state.phase != Phase::None) return;
        g_looking = true;
    }
    jobs::post([] {
        look();
        std::lock_guard lock(g_lock);
        g_looking = false;
    }, true);
}
void close() {
    std::lock_guard lock(g_lock);
    g_changed = nullptr;
}

void install() {
    Release r;
    {
        std::lock_guard lock(g_lock);
        if (g_state.phase != Phase::Found && g_state.phase != Phase::Failed) return;
        g_state.phase = Phase::Working;
        r = g_state.next;
    }
    jobs::post([r] { work(r); }, true);
}

void pretend(Pretend with) {
    std::lock_guard lock(g_lock);
    g_as = std::move(with);
    g_state = {};
    g_triedAt = 0;
}
}  // namespace ms::store::self
