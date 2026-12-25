#include "store/installer.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include "core/files.h"
#include "core/hash.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/port.h"
#include "core/strings.h"
#include "core/text.h"
#include "core/zip.h"
#include "net/http.h"
#include "store/library.h"
#include "store/plan.h"
#include "store/vise_check.h"

namespace ms::store::installer {
namespace {
namespace fs = std::filesystem;

struct Task {
    std::string id;
    std::vector<Mod> mods;              // the version to install is the first of each
    std::string held;
    enum { Install, Remove, Switch } kind = Install;
    Agreed agreed;
    bool on = true;
    std::vector<std::string> wake;      // mods to switch: those needed, and for Switch the mod itself
    uint64_t total = 0, before = 0;     // before: bytes of the mods that are done
    std::atomic<bool> cancelled{false};
};
struct State {
    std::mutex lock;
    std::condition_variable rest;
    std::deque<std::shared_ptr<Task>> waiting;
    std::shared_ptr<Task> current;
    std::map<std::string, Progress, std::less<>> progress;
    bool running = false;
    void (*changed)() = nullptr;
};
State& state() { static State& s = *new State; return s; }   // never freed: the thread may outlive the statics

void tell() {
    void (*changed)();
    { std::lock_guard lock(state().lock); changed = state().changed; }
    if (changed) changed();
}
void report(const Task& t, Phase phase, const std::string& mod, uint64_t done) {
    {
        std::lock_guard lock(state().lock);
        Progress& p = state().progress[t.id];
        p.phase = phase;
        p.mod = mod;
        p.done = done;
        p.total = t.total;
    }
    tell();
}

struct Problem { std::string text; std::vector<std::string> files; bool quiet = false; uint32_t lacks = 0; };   // thrown within this file only

fs::path download(Task& t, const Mod& m, const Version& v) {
    const fs::path folder = paths::data() / L"downloads", file = folder / wide(v.sha256);
    std::error_code e;
    fs::create_directories(folder, e);
    if (fs::file_size(file, e) == v.size && !e && hash::sha256(file) == v.sha256) return file;   // from before a question
    ULARGE_INTEGER space{};
    if (GetDiskFreeSpaceExW(folder.c_str(), &space, nullptr, nullptr) && space.QuadPart < v.size * 4 + (100u << 20)) throw Problem{tr(S::ErrorSpace), {}};
    fs::path part = file;
    part += L".part";
    std::string why;
    for (int attempt = 0; attempt < 4; attempt++) {
        for (int i = 0; i < attempt * 20 && !t.cancelled; i++) Sleep(100);   // 2, 4 and 6 seconds: a hiccup of the internet passes
        FILE* f = _wfopen(part.c_str(), L"wb");
        if (!f) throw Problem{tr(S::ErrorWrite), {}};
        hash::Sha256 sum;
        uint64_t got = 0;
        ULONGLONG shown = 0;
        bool written = true;
        net::Request r;
        r.url = v.url;
        r.most = v.size;
        r.cancel = &t.cancelled;
        r.part = [&](const char* data, size_t size, uint64_t) {
            written = fwrite(data, 1, size, f) == size;
            sum.add(data, size);
            got += size;
            if (GetTickCount64() - shown > 100) { shown = GetTickCount64(); report(t, Phase::Downloading, m.name, t.before + got); }
            return written;
        };
        const net::Reply reply = net::get(r);
        written = fclose(f) == 0 && written;
        if (t.cancelled) { DeleteFileW(part.c_str()); throw Problem{{}, {}, true}; }
        if (!written) { DeleteFileW(part.c_str()); throw Problem{tr(S::ErrorWrite), {}}; }
        if (reply.ok() && got == v.size && sum.done() == v.sha256) {
            MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
            return file;
        }
        DeleteFileW(part.c_str());
        log("install: %s: %s", m.id.c_str(), reply.ok() ? "the file isn't the one the list describes" : reply.error.c_str());
        why = tr(reply.ok() ? S::ErrorFingerprint : S::ErrorDownload);
        if (reply.ok()) break;   // it would be the same again
    }
    throw Problem{why, {}};
}

bool isHook(std::string_view place) { return placeKey(place) == "vicehook.dll"; }
bool bringsHook(const std::vector<std::string>& ids) {   // enabling these: mods from the store, or files put in by hand
    const auto have = library::now();
    return std::any_of(ids.begin(), ids.end(), [&](const std::string& id) {
        const Installed* is = have->find(id);
        return is ? std::any_of(is->files.begin(), is->files.end(), [](const PlacedFile& f) { return isHook(f.path); }) : isHook(id);
    });
}
bool bringsHook(const Mod& m) {
    return m.id == "vicehook" || std::any_of(m.newest().rules.begin(), m.newest().rules.end(), [](const Rule& r) {
        return isHook(r.to.empty() || r.to.back() == '/' ? r.to + r.from.substr(r.from.rfind('/') + 1) : r.to);
    });
}
// The pages don't offer this. Here it is made sure of, also for "Update all" and for what is enabled along with something else.
void guard(const Task& t) {
    if (!viseThere() || t.kind == Task::Remove || (t.kind == Task::Switch && !t.on)) return;
    if (bringsHook(t.wake) || std::any_of(t.mods.begin(), t.mods.end(), [](const Mod& m) { return bringsHook(m); })) throw Problem{tr(S::HookAndVise), {}};
}

struct Package {
    Zip zip;
    bool packed = false;
    std::vector<Zip::Entry> entries;
    std::vector<Placement> places;
};
void read(Package& p, const Mod& m, const fs::path& file) {
    const Version& v = m.newest();
    std::string error;
    const auto bad = [&] { log("install: %s: %s", m.id.c_str(), error.c_str()); throw Problem{tr(S::ErrorPackage), {}}; };
    p.packed = Zip::looksLikeOne(file);
    if (p.packed) {
        if (!p.zip.open(file, error)) bad();
        p.entries = p.zip.files();
    } else {
        std::string name = v.url.substr(v.url.rfind('/') + 1);
        for (size_t i; (i = name.find("%20")) != std::string::npos;) name.replace(i, 3, " ");
        p.entries.push_back({name, v.size, 0});
    }
    if (!plan(v.rules, p.entries, p.places, error)) bad();
}

// A mod made for VISE is looked at before anything else is downloaded, so the player can still say no.
void check(Task& t) {
    const Mod& m = t.mods.back();
    if (!m.vise || m.id != t.id) return;
    report(t, Phase::Downloading, m.name, 0);
    const fs::path file = download(t, m, m.newest());
    Package p;
    read(p, m, file);
    uint32_t lacks = 0;
    for (const Placement& place : p.places) {
        const Zip::Entry& entry = p.entries[place.file];
        if (!vise::matters(place.to) || entry.size > (32u << 20)) continue;
        std::string data;
        if (!p.packed) data = files::read(file).value_or("");
        else if (!p.zip.extract(entry, [&](const void* part, size_t size) { data.append(static_cast<const char*>(part), size); return true; })) continue;
        lacks |= vise::inFile(place.to, data);
    }
    vise::remember(m.newest().sha256, lacks);
    if (lacks && !t.agreed.anyway && !library::now()->find(m.id)) throw Problem{{}, {}, false, lacks};
}

void one(Task& t, const Mod& m) {
    const Version& v = m.newest();
    report(t, Phase::Downloading, m.name, t.before);
    const fs::path file = download(t, m, v);
    report(t, Phase::Installing, m.name, t.before + v.size);

    Package package;
    read(package, m, file);
    auto& [zip, packed, entries, places] = package;
    if (viseThere() && std::any_of(places.begin(), places.end(), [](const Placement& p) { return isHook(p.to); })) throw Problem{tr(S::HookAndVise), {}};

    const fs::path staging = paths::data() / L"staging" / wide(m.id);
    std::error_code e;
    fs::remove_all(staging, e);
    Installed mod{m.id, m.name, m.author, v.name, v.released, m.id == t.id, m.id == t.id ? t.held : "", false, {}, {}};
    for (const Placement& p : places) {
        if (t.cancelled) { fs::remove_all(staging, e); throw Problem{{}, {}, true}; }
        const fs::path to = staging / fs::path(wide(p.to)).make_preferred();
        fs::create_directories(to.parent_path(), e);
        hash::Sha256 sum;
        bool ok;
        if (packed) {
            FILE* f = _wfopen(to.c_str(), L"wb");
            ok = f && zip.extract(entries[p.file], [&](const void* data, size_t size) { sum.add(data, size); return fwrite(data, 1, size, f) == size; });
            if (f && fclose(f) != 0) ok = false;
        } else {
            ok = CopyFileW(file.c_str(), to.c_str(), FALSE) != 0;
        }
        if (!ok) { fs::remove_all(staging, e); throw Problem{tr(S::ErrorUnpack), {}}; }
        mod.files.push_back({p.to, packed ? sum.done() : v.sha256, entries[p.file].size});
    }
    const library::Result r = library::place(std::move(mod), {staging, v.keep, t.agreed.replace == Replace::All || (t.agreed.replace == Replace::Own && m.id == t.id) || (t.agreed.newHook && m.id == "vicehook")});
    fs::remove_all(staging, e);
    if (!r.byHand.empty()) throw Problem{{}, r.byHand};
    // Two can come from one download, such as ViceHook and ViceLuau.
    const bool again = std::any_of(&m + 1, std::as_const(t.mods).data() + t.mods.size(), [&](const Mod& other) { return other.newest().sha256 == v.sha256; });
    if (!again || !r.ok) DeleteFileW(file.c_str());
    if (!r.ok) throw Problem{r.error, {}};
    if (!again) t.before += v.size;
}

void work() {
    State& s = state();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        std::shared_ptr<Task> t;
        {
            std::lock_guard lock(s.lock);
            s.current = nullptr;
            if (s.waiting.empty()) {
                s.running = false;
                s.rest.notify_all();
                return;
            }
            t = s.current = s.waiting.front();
            s.waiting.pop_front();
        }
        Problem problem;
        bool done = false;
        try {
            guard(*t);
            if (t->kind == Task::Switch) {
                const library::Result r = library::enable(t->wake, t->on);
                done = r.ok;
                problem.text = r.error;
            } else if (t->kind == Task::Remove) {
                const library::Result r = library::remove(t->id);
                done = r.ok;
                problem.text = r.error;
            } else {
                check(*t);
                for (const Mod& m : t->mods) {
                    // Another task may have brought what this one needs in the meantime.
                    const auto have = library::now();
                    const Installed* is = m.id == t->id ? nullptr : have->find(m.id);
                    if (is && is->version == m.newest().name) t->before += m.newest().size;
                    else one(*t, m);
                }
                const library::Result r = t->wake.empty() ? library::Result{true, {}, {}} : library::enable(t->wake, true);
                done = r.ok;
                problem.text = r.error;
            }
        } catch (const Problem& p) {
            problem = p;
        } catch (const std::exception& e) {
            log("install: %s: %s", t->id.c_str(), e.what());
            problem.text = tr(S::ErrorWrite);
        }
        {
            std::lock_guard lock(s.lock);
            if (done || problem.quiet) s.progress.erase(t->id);
            else {
                Progress& p = s.progress[t->id];
                p.phase = problem.files.empty() && !problem.lacks ? Phase::Failed : Phase::Asks;
                p.error = problem.text;
                p.files = problem.files;
                p.lacks = problem.lacks;
                p.agreed = t->agreed;
            }
        }
        if (!done) log("install: %s: %s", t->id.c_str(), problem.quiet ? "cancelled" : problem.lacks ? "ViceHook doesn't have all it uses; asking" : problem.files.empty() ? "failed" : "files put there by hand are in the way; asking");
        tell();
    }
}

void add(std::shared_ptr<Task> t) {
    State& s = state();
    {
        std::lock_guard lock(s.lock);
        Progress& p = s.progress[t->id];
        if (p.phase == Phase::Waiting || p.phase == Phase::Downloading || p.phase == Phase::Installing) return;
        p = {};
        p.phase = Phase::Waiting;
        p.total = t->total;
        s.waiting.push_back(std::move(t));
        if (!s.running) {
            s.running = true;
            std::thread(work).detach();
        }
    }
    tell();
}
}  // namespace

Progress of(std::string_view id) {
    std::lock_guard lock(state().lock);
    const auto i = state().progress.find(id);
    return i == state().progress.end() ? Progress{} : i->second;
}
bool busy() {
    std::lock_guard lock(state().lock);
    return state().running;
}
bool finish(unsigned ms) {
    std::unique_lock lock(state().lock);
    return state().rest.wait_for(lock, std::chrono::milliseconds(ms), [] { return !state().running; });
}

namespace {
fs::path hookFile() { return paths::mods() / L"ViceHook.dll"; }
// The version a program file gives for itself; "" when it doesn't.
std::string fileVersion(const fs::path& file) {
    static std::mutex lock;
    static fs::path last;
    static fs::file_time_type when;
    static std::string is;
    std::error_code e;
    const auto now = fs::last_write_time(file, e);
    if (e) return {};
    std::lock_guard guard(lock);
    if (file == last && now == when) return is;
    last = file;
    when = now;
    is.clear();
    const HMODULE m = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!m) return is;
    const HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(VS_VERSION_INFO), RT_VERSION);
    const HGLOBAL g = r ? LoadResource(m, r) : nullptr;
    const auto* data = g ? static_cast<const uint8_t*>(LockResource(g)) : nullptr;
    for (size_t i = 0, n = data ? SizeofResource(m, r) : 0; i + sizeof(VS_FIXEDFILEINFO) <= n; i += 4) {
        VS_FIXEDFILEINFO info;
        memcpy(&info, data + i, sizeof info);
        if (info.dwSignature != VS_FFI_SIGNATURE) continue;
        is = std::to_string(HIWORD(info.dwFileVersionMS)) + "." + std::to_string(LOWORD(info.dwFileVersionMS)) + "." + std::to_string(HIWORD(info.dwFileVersionLS));
        break;
    }
    FreeLibrary(m);
    return is == "0.0.0" ? is = "" : is;
}
}  // namespace

namespace { std::atomic<int> g_pretend{-1}; }
void pretendVise(bool there) { g_pretend = there; }
bool viseThere() {
    if (g_pretend >= 0) return g_pretend == 1;
    static const bool there = [] {
        const auto in = [](const fs::path& folder) { return GetFileAttributesW((folder / L"vise_core.dll").c_str()) != INVALID_FILE_ATTRIBUTES; };
        const fs::path exe = port::program();
        return (!exe.empty() && in(exe.parent_path())) || in(paths::mods().parent_path());   // some ports are in a folder of their own
    }();
    return there || GetModuleHandleW(L"vise_core.dll");
}
bool bothHooks() { return viseThere() && GetFileAttributesW(hookFile().c_str()) != INVALID_FILE_ATTRIBUTES; }
bool clashes(const Catalogue& list, const Mod& mod) {
    if (!viseThere()) return false;
    const Outline o = outline(list, mod);
    return bringsHook(o.asleep) || std::any_of(o.mods.begin(), o.mods.end(), [](const Mod* m) { return bringsHook(*m); });
}

std::string handVersion(const Mod& mod) {
    if (mod.id == "vicehook") return fileVersion(hookFile());
    for (const Rule& r : mod.newest().rules) {
        if (!isPlugin(r.from) || r.from.find_first_of("*?[{") != std::string::npos) continue;
        return fileVersion(paths::mods() / wide(r.to.empty() || r.to.back() == '/' ? r.to + r.from.substr(r.from.rfind('/') + 1) : r.to));
    }
    return {};
}

bool isByHand(const Mod& mod) {
    if (library::now()->find(mod.id)) return false;
    if (mod.id == "vicehook") return GetFileAttributesW(hookFile().c_str()) != INVALID_FILE_ATTRIBUTES;   // its menu is a choice
    bool any = false;
    for (const Rule& r : mod.newest().rules) {
        if (!isPlugin(r.from) || r.from.find_first_of("*?[{") != std::string::npos) continue;
        const std::string to = r.to.empty() || r.to.back() == '/' ? r.to + r.from.substr(r.from.rfind('/') + 1) : r.to;
        if (GetFileAttributesW((paths::mods() / wide(to)).c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        any = true;
    }
    return any;
}

bool hasUpdate(const Mod& mod, const Installed& is) {
    const Version& v = mod.newest();
    return v.name != is.version && v.name != is.held && (v.released != is.released ? v.released > is.released : compareVersions(v.name, is.version) > 0);
}
std::vector<const Mod*> updates(const Catalogue& list) {
    std::vector<const Mod*> out;
    const auto have = library::now();
    for (const Installed& is : have->mods)
        if (const Mod* m = is.disabled ? nullptr : list.find(is.id); m && hasUpdate(*m, is) && !clashes(list, *m)) out.push_back(m);
    return out;
}
const Version* earlier(const Mod& mod, const Installed& is) {
    for (size_t i = 0; i + 1 < mod.versions.size(); i++)
        if (mod.versions[i].name == is.version) return &mod.versions[i + 1];
    return nullptr;
}
void goBack(const Mod& mod) {
    const auto have = library::now();
    const Installed* is = have->find(mod.id);
    const Version* to = is ? earlier(mod, *is) : nullptr;
    if (!to) return;
    auto t = std::make_shared<Task>();
    t->id = mod.id;
    t->held = mod.newest().name;
    t->total = to->size;
    t->mods.push_back(mod);
    t->mods[0].versions = {*to};
    add(std::move(t));
}

std::vector<std::string> asleep(const Catalogue* list, const std::string& id) {
    std::vector<std::string> out;
    const auto have = library::now();
    std::set<std::string> seen;
    const std::function<void(const std::string&)> visit = [&](const std::string& one) {
        const Installed* is = have->find(one);
        if (!is || !seen.insert(one).second) return;
        if (const Mod* m = list ? list->find(one) : nullptr)
            for (const Need& n : m->needs) visit(n.id);
        if (is->disabled) out.push_back(one);
    };
    visit(id);
    return out;
}

namespace {
// ViceHook, and the part of it that runs scripts where the store has put that in: the two belong to one version.
std::vector<const Mod*> newHook(const Catalogue& list) {
    std::vector<const Mod*> out;
    const auto have = library::now();
    if (const Mod* hook = list.find("vicehook")) out.push_back(hook);
    const Installed* luau = have->find("viceluau");
    if (const Mod* m = luau ? list.find("viceluau") : nullptr; m && !out.empty() && compareVersions(m->newest().name, luau->version) > 0) out.push_back(m);
    return out;
}
}  // namespace

Outline outline(const Catalogue& list, const Mod& mod) {
    Outline o;
    const auto have = library::now();
    std::set<std::string> seen;
    std::map<std::string, std::string> leasts;   // the newest that any of them asks for
    const std::function<void(const Mod&)> ask = [&](const Mod& m) {
        if (!seen.insert(m.id).second) return;
        for (const Need& n : m.needs) {
            std::string& least = leasts[n.id];
            if (least.empty() || compareVersions(n.least, least) > 0) least = n.least;
            if (const Mod* other = list.find(n.id)) ask(*other);
        }
    };
    ask(mod);
    seen.clear();
    const std::function<void(const Mod&)> visit = [&](const Mod& m) {
        if (!seen.insert(m.id).second) return;
        const std::string least = leasts[m.id];
        if (&m != &mod) {
            const Installed* is = have->find(m.id);
            if (is && is->disabled) o.asleep.push_back(m.id);
            if (is && (least.empty() || compareVersions(is->version, least) >= 0)) {
                for (const std::string& id : asleep(&list, m.id))
                    if (id != m.id && std::find(o.asleep.begin(), o.asleep.end(), id) == o.asleep.end()) o.asleep.push_back(id);
                return;
            }
            if (!is && isByHand(m)) {
                const std::string has = m.id == "vicehook" ? fileVersion(hookFile()) : "";
                if (has.empty()) o.byHand.push_back(least.empty() ? m.name : m.name + " " + least);
                if (has.empty() || compareVersions(has, least) >= 0) return;
                o.older.push_back(m.name + " " + has);
            }
        }
        for (const Need& n : m.needs)
            if (const Mod* other = list.find(n.id)) visit(*other);
        if (std::none_of(o.mods.begin(), o.mods.end(), [&](const Mod* other) { return other->newest().sha256 == m.newest().sha256 && !m.newest().sha256.empty(); })) o.size += m.newest().size;
        o.mods.push_back(&m);
    };
    visit(mod);
    const auto comes = [&](std::string_view id) { return std::any_of(o.mods.begin(), o.mods.end(), [&](const Mod* m) { return m->id == id; }); };
    if (const Mod* hook = list.find("vicehook"); hook && leasts.contains("vicehook") && !comes("vicehook") && !viseThere()) {
        const Installed* is = have->find("vicehook");
        o.hookHas = is ? is->version : isByHand(*hook) ? fileVersion(hookFile()) : "";
        if (!o.hookHas.empty() && compareVersions(hook->newest().name, o.hookHas) > 0) {
            o.hookNew = hook->newest().name;
            o.hookByHand = !is;
            std::set<std::string> counted;
            for (const Mod* m : o.mods) counted.insert(m->newest().sha256);
            for (const Mod* m : newHook(list))
                if (counted.insert(m->newest().sha256).second) o.hookSize += m->newest().size;
        }
    }
    if (mod.vise && !have->find(mod.id)) {
        int plugins = 1;
        for (const Installed& is : have->mods)
            if (const Mod* m = is.disabled ? nullptr : list.find(is.id); m && m->vise)
                plugins += std::any_of(is.files.begin(), is.files.end(), [](const PlacedFile& f) { return placeKey(f.path).ends_with(".asi"); });
        if (plugins > 16) o.vise = plugins;
    }
    for (const Installed& is : have->mods) {
        const Mod* other = list.find(is.id);
        const bool clash = std::any_of(o.mods.begin(), o.mods.end(), [&](const Mod* m) {
            return m->id != is.id && (std::find(m->conflicts.begin(), m->conflicts.end(), is.id) != m->conflicts.end() ||
                                      (other && std::find(other->conflicts.begin(), other->conflicts.end(), m->id) != other->conflicts.end()));
        });
        if (clash) o.conflicts.push_back(is.name);
    }
    return o;
}

void install(const Catalogue& list, const Mod& mod, const Agreed& agreed) {
    auto t = std::make_shared<Task>();
    const Outline o = outline(list, mod);
    t->id = mod.id;
    t->agreed = agreed;
    t->total = o.size;
    t->wake = o.asleep;
    if (agreed.newHook && !o.hookNew.empty()) {
        for (const Mod* m : newHook(list)) t->mods.push_back(*m);
        t->total += o.hookSize;
    }
    for (const Mod* m : o.mods) t->mods.push_back(*m);
    add(std::move(t));
}
void remove(const std::string& id) {
    auto t = std::make_shared<Task>();
    t->id = id;
    t->kind = Task::Remove;
    add(std::move(t));
}
void enable(const Catalogue* list, const std::string& id, bool on) {
    auto t = std::make_shared<Task>();
    t->id = id;
    t->kind = Task::Switch;
    t->on = on;
    if (on) t->wake = asleep(list, id);
    if (std::find(t->wake.begin(), t->wake.end(), id) == t->wake.end()) t->wake.push_back(id);
    add(std::move(t));
}
void cancel(std::string_view id) {
    {
        State& s = state();
        std::lock_guard lock(s.lock);
        if (s.current && s.current->id == id) s.current->cancelled = true;
        else {
            std::erase_if(s.waiting, [&](const auto& t) { return t->id == id; });
            if (const auto i = s.progress.find(id); i != s.progress.end()) s.progress.erase(i);
        }
    }
    tell();
}
void open(void (*changed)()) {
    std::lock_guard lock(state().lock);
    state().changed = changed;
}
void close() { open(nullptr); }
}  // namespace ms::store::installer
