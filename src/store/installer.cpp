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
#include "core/pe.h"
#include "core/port.h"
#include "core/strings.h"
#include "core/text.h"
#include "core/zip.h"
#include "net/http.h"
#include "store/cars.h"
#include "store/library.h"
#include "store/list.h"
#include "store/official.h"
#include "store/plan.h"
#include "store/vise_check.h"
#include "store/vise_home.h"

namespace ms::store::installer {
namespace {
namespace fs = std::filesystem;

struct Task {
    std::string id;
    std::vector<Mod> mods;              // the version to install is the first of each
    std::map<std::string, std::string> held;   // by mod: the version that isn't offered again
    enum { Install, Remove, Switch, Fix } kind = Install;
    std::shared_ptr<const Catalogue> list;   // of Install
    std::vector<std::string> came;      // parts of the new base that this has put in, still asleep
    Agreed agreed;
    bool on = true;
    std::vector<std::string> wake;      // mods to switch: those needed, and for Switch the mod itself
    std::vector<std::string> rests;     // what is turned off once the mods are there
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

std::atomic<bool> g_fixed{false};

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

struct Problem { std::string text; std::vector<std::string> files; bool quiet = false; uint32_t lacks = 0; std::vector<std::string> same = {}; std::string changed = {}; };   // thrown within this file only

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
        const bool another = reply.ok() || reply.larger;
        log("install: %s: %s", m.id.c_str(), another ? "the file isn't the one the list describes" : reply.error.c_str());
        if (another) throw Problem{tr(S::ErrorFingerprint), {}, false, 0, {}, m.id};   // it would be the same again
        why = tr(S::ErrorDownload);
    }
    throw Problem{why, {}};
}

bool isHook(std::string_view place) { return placeKey(place.substr(place.rfind('/') + 1)) == "vicehook.dll"; }
bool bringsHook(const std::vector<std::string>& ids) {   // enabling these: mods from the store, or files put in by hand
    const auto have = library::now();
    return std::any_of(ids.begin(), ids.end(), [&](const std::string& id) {
        const Installed* is = have->find(id);
        return is ? std::any_of(is->files.begin(), is->files.end(), [](const PlacedFile& f) { return isHook(f.path); }) : isHook(id);
    });
}
bool bringsHook(const Mod& m) {
    return m.id != "vise" && (m.id == "vicehook" || std::any_of(m.newest().rules.begin(), m.newest().rules.end(), [](const Rule& r) {
        return isHook(r.to.empty() || r.to.back() == '/' ? r.to + r.from.substr(r.from.rfind('/') + 1) : r.to);
    }));
}
// The pages don't offer this. Here it is made sure of, also for "Update all" and for what is enabled along with something else.
void guard(const Task& t) {
    if (!vise::there() || t.agreed.base == Base::ViceHook || t.kind == Task::Remove || (t.kind == Task::Switch && !t.on)) return;
    if (bringsHook(t.wake) || std::any_of(t.mods.begin(), t.mods.end(), [](const Mod& m) { return bringsHook(m); })) throw Problem{tr(S::HookAndVise), {}};
}
void guardVise(const Task& t) {   // and the other way round
    if (t.agreed.base != Base::None || t.kind == Task::Remove || (t.kind == Task::Switch && !t.on) || base() != Base::ViceHook) return;
    const bool wakes = std::find(t.wake.begin(), t.wake.end(), "vise") != t.wake.end();
    if (wakes || std::any_of(t.mods.begin(), t.mods.end(), [](const Mod& m) { return m.id == "vise"; })) throw Problem{tr(S::BothHooks), {}};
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
    const auto bad = [&] {
        log("install: %s: %s", m.id.c_str(), error.c_str());
        if (!v.direct) throw Problem{tr(S::ErrorPackage), {}};
        official::refuse(v.sha256);   // the rules were those of the version before
        list::refresh();
        throw Problem{tr(S::ErrorDirect), {}};
    };
    p.packed = Zip::looksLikeOne(file);
    if (p.packed) {
        if (!p.zip.open(file, error)) bad();
        p.entries = p.zip.files();
    } else {
        std::string name = v.url.substr(v.url.rfind('/') + 1);
        for (size_t i; (i = name.find("%20")) != std::string::npos;) name.replace(i, 3, " ");
        p.entries.push_back({name, v.size, 0});
    }
    if (v.rules.front().whole) {
        if (!p.packed) { error = "it isn't a ZIP"; bad(); }
        p.packed = false;
        p.entries = {{v.rules.front().from, v.size, 0}};
    }
    if (!plan(v.rules, p.entries, p.places, error)) bad();
}

// What a mod made for ViceHook calls and the ViceHook of VISE hasn't got: it would not start.
uint32_t missing(std::string_view plugin, const std::unordered_set<std::string>& has) {
    uint32_t n = 0;
    for (const std::string& f : pe::imports(plugin, "ViceHook.dll")) n += !has.contains(f);
    return n;
}
// A mod made for the other one is looked at before it changes anything, so the player can still say no.
void check(Task& t) {
    if (!t.list || t.mods.empty() || t.mods.back().id != t.id || !t.mods.back().leans()) return;
    const Mod& m = t.mods.back();
    const bool onVise = t.list->vise;
    if (onVise == m.vise) return;
    std::unordered_set<std::string> has;
    if (onVise) {
        for (const char* tail : {"", ".disabled"})
            if (has.empty()) has = pe::exports(files::read(library::where(std::string("@vise/ViceHook.dll") + tail), 32u << 20).value_or(""));
        if (has.empty()) return;   // nothing to compare with
    }
    report(t, Phase::Downloading, m.name, t.before);
    const fs::path file = download(t, m, m.newest());
    Package p;
    read(p, m, file);
    uint32_t lacks = 0;
    for (const Placement& place : p.places) {
        const Zip::Entry& entry = p.entries[place.file];
        if (!(onVise ? isPlugin(place.to) : vise::matters(place.to)) || entry.size > (32u << 20)) continue;
        std::string data;
        if (!p.packed) data = files::read(file).value_or("");
        else if (!p.zip.extract(entry, [&](const void* part, size_t size) { data.append(static_cast<const char*>(part), size); return true; })) continue;
        if (onVise) lacks += missing(data, has);
        else lacks |= vise::inFile(place.to, data);
    }
    vise::remember(m.newest().sha256, onVise, lacks);
    if (lacks && !t.agreed.anyway && !library::now()->find(m.id)) throw Problem{{}, {}, false, lacks};
}

// VISE goes by the name of a model, whatever folder it is in, and by the whole place of a picture.
std::string shows(std::string_view place) {   // "" for what isn't one
    std::string s = placeKey(place);
    for (const std::string_view head : {vise::kHome, "mods/"}) if (s.starts_with(head)) s.erase(0, head.size());
    for (const char* e : {".txt", ".md", ".json", ".ini"}) if (s.ends_with(e)) return {};
    if (s.starts_with("stream/")) return "stream/" + s.substr(s.rfind('/') + 1);
    return s.starts_with("textures/") || s.starts_with("common/") || s.starts_with("platform/") ? s : "";
}
std::vector<std::string> sameAs(const Installed& mod, const std::vector<Mod>& along = {}) {   // along: they belong together
    std::set<std::string> mine;
    for (const PlacedFile& f : mod.files) if (std::string s = shows(f.path); !s.empty()) mine.insert(std::move(s));
    std::vector<std::string> out;
    const auto have = library::now();
    for (const Installed& m : have->mods)
        if (!mine.empty() && m.id != mod.id && !m.disabled && std::none_of(along.begin(), along.end(), [&](const Mod& a) { return a.id == m.id; }) &&
            std::any_of(m.files.begin(), m.files.end(), [&](const PlacedFile& f) { return mine.contains(shows(f.path)); })) out.push_back(m.id);
    return out;
}

// The loader of cars only finds a game whose folder is called "game" and lies near the port. Otherwise it reads this file.
void sayWhere(Installed& mod, const fs::path& staging) {
    const std::string place = std::string(kCarLoader) + "/" + kCarLoader + ".ini";
    const auto has = [&](const Installed& m) { return std::any_of(m.files.begin(), m.files.end(), [&](const PlacedFile& f) { return placeKey(f.path) == place; }); };
    const fs::path game = port::game(), to = staging / fs::path(wide(place)).make_preferred();
    const auto old = files::read(library::where(place), 1u << 16);
    const auto have = library::now();
    const Installed* had = have->find(kCarLoader);
    const bool ours = had && has(*had);
    if (has(mod) || (old && !ours) || (game.empty() && !old)) return;   // one the player wrote stays
    const std::string text = game.empty() ? *old : "game=" + narrow(game.wstring()) + "\r\n";
    std::error_code e;
    fs::create_directories(to.parent_path(), e);
    if (files::write(to, text)) mod.files.push_back({place, hash::sha256(std::string_view(text)), text.size()});
}

void one(Task& t, const Mod& m, bool asleep = false) {   // asleep: a part of the new base, which is turned on together with the change
    const Version& v = m.newest();
    report(t, Phase::Downloading, m.name, t.before);
    const fs::path file = download(t, m, v);
    report(t, Phase::Installing, m.name, t.before + v.size);

    Package package;
    read(package, m, file);
    auto& [zip, packed, entries, places] = package;
    if (vise::there() && !asleep && m.id != "vise" && std::any_of(places.begin(), places.end(), [](const Placement& p) { return isHook(p.to); })) throw Problem{tr(S::HookAndVise), {}};

    const fs::path staging = paths::data() / L"staging" / wide(m.id);
    std::error_code e;
    fs::remove_all(staging, e);
    Installed mod{m.id, m.name, m.author, v.name, v.released, m.id == t.id, t.held.contains(m.id) ? t.held.at(m.id) : "", asleep, asleep && m.id == "vise", false, (t.list ? t.list->vise : vise::reachable()) ? Base::Vise : Base::ViceHook, {}, {}};
    const auto have = library::now();
    const Installed* had = have->find(m.id);
    for (const Placement& p : places) {
        // Some bring copies of VISE's own files. Those that are there, with VISE or with ViceHook, stay as they are.
        if (!isPart(m.id) && (vise::own(p.to) || (m.vise && vise::own(vise::kHome + p.to))) && GetFileAttributesW(library::where(p.to).c_str()) != INVALID_FILE_ATTRIBUTES &&
            !(had && std::any_of(had->files.begin(), had->files.end(), [&](const PlacedFile& f) { return placeKey(f.path) == placeKey(p.to); }))) continue;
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
    if (m.id == kCarLoader) sayWhere(mod, staging);
    const std::vector<std::string> same = had || asleep ? std::vector<std::string>{} : sameAs(mod, t.mods);
    if (!same.empty() && !t.agreed.instead) { fs::remove_all(staging, e); throw Problem{{}, {}, false, 0, same}; }
    if (!same.empty())
        if (const library::Result off = library::enable(same, false); !off.ok) { fs::remove_all(staging, e); throw Problem{off.error, {}}; }
    const library::Result r = library::place(std::move(mod), {staging, v.keep, asleep || t.agreed.replace == Replace::All || (t.agreed.replace == Replace::Own && m.id == t.id) || (t.agreed.newHook && m.id == "vicehook")});
    fs::remove_all(staging, e);
    if (!r.ok && !same.empty()) library::enable(same, true);   // as it was
    if (!r.byHand.empty()) throw Problem{{}, r.byHand};
    // Two can come from one download, such as ViceHook and ViceLuau.
    const bool again = std::any_of(&m + 1, std::as_const(t.mods).data() + t.mods.size(), [&](const Mod& other) { return other.newest().sha256 == v.sha256; });
    if (!asleep && (!again || !r.ok)) DeleteFileW(file.c_str());   // of those asleep the player may yet be asked about the mod
    if (!r.ok) throw Problem{r.error, {}};
    if (asleep && !had) t.came.push_back(m.id);
    if (!again) t.before += v.size;
}

void drop(const Mod& m) { DeleteFileW((paths::data() / L"downloads" / wide(m.newest().sha256)).c_str()); }

// The change itself, once everything it takes is there: all of it at once.
void change(Task& t) {
    if (t.agreed.base == Base::None) return;
    Shift s = shift(*t.list);
    for (const std::string& id : t.came)   // also what only the mod that is still to come needs
        if (std::none_of(s.turns.begin(), s.turns.end(), [&](const library::Turn& x) { return x.id == id; })) s.turns.push_back({id, true});
    if (s.turns.empty()) return;
    const library::Result r = library::turn(s.turns);
    if (!r.ok) throw Problem{r.error, {}};
    log("install: mods run on %s from the next start; %zu go along, %zu sleep", idOf(t.agreed.base), s.carried, s.parked.size());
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
            guardVise(*t);
            if (t->kind == Task::Switch) {
                const library::Result r = library::enable(t->wake, t->on);
                done = r.ok;
                problem.text = r.error;
            } else if (t->kind == Task::Fix) {
                report(*t, Phase::Installing, "VISE", 0);
                const library::Result r = library::copyVise();
                done = r.ok;
                problem.text = r.error;
                if (done) g_fixed = true;
            } else if (t->kind == Task::Remove) {
                const library::Result r = library::remove(t->id);
                done = r.ok;
                problem.text = r.error;
            } else {
                const bool changes = t->agreed.base != Base::None;
                const bool onVise = t->list && t->list->vise;
                if (!onVise) check(*t);
                // What the new base brings comes first, and does nothing until the change.
                if (changes)
                    for (const Mod& m : t->mods)
                        if (isPart(m.id)) one(*t, m, true);
                if (onVise) check(*t);   // this one takes a look at the ViceHook that VISE brings
                change(*t);
                t->came.clear();
                for (const Mod& m : t->mods) {
                    if (changes && isPart(m.id)) { drop(m); continue; }
                    // Another task may have brought what this one needs in the meantime.
                    const auto have = library::now();
                    const Installed* is = m.id == t->id ? nullptr : have->find(m.id);
                    if (is && is->version == m.newest().name && !otherWay(m, *is)) t->before += m.newest().size;
                    else one(*t, m);
                }
                library::Result r = t->rests.empty() ? library::Result{true, {}, {}} : library::enable(t->rests, false);
                if (r.ok && !t->wake.empty()) r = library::enable(t->wake, true);
                done = r.ok;
                problem.text = r.error;
            }
        } catch (const Problem& p) {
            problem = p;
        } catch (const std::exception& e) {
            log("install: %s: %s", t->id.c_str(), e.what());
            problem.text = tr(S::ErrorWrite);
        }
        if (!done) for (const std::string& id : t->came) library::remove(id);   // nothing has changed yet, and nothing is left of it
        {
            std::lock_guard lock(s.lock);
            if (done || problem.quiet) s.progress.erase(t->id);
            else {
                Progress& p = s.progress[t->id];
                p.phase = problem.files.empty() && problem.same.empty() && !problem.lacks ? Phase::Failed : Phase::Asks;
                p.error = problem.text;
                p.files = problem.files;
                p.lacks = problem.lacks;
                p.same = problem.same;
                p.agreed = t->agreed;
                p.changed = problem.changed;
                for (const Mod& m : t->mods) if (m.id == problem.changed) p.agreed.changed.push_back(m.newest().sha256);
            }
        }
        if (!done) log("install: %s: %s", t->id.c_str(), problem.quiet ? "cancelled" : problem.lacks ? "not all it uses is there; asking" : !problem.same.empty() ? "another mod changes the same; asking" : problem.files.empty() ? "failed" : "files put there by hand are in the way; asking");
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

std::vector<std::string> sameAs(std::string_view id) {
    const auto have = library::now();
    const Installed* m = have->find(id);
    return m ? sameAs(*m) : std::vector<std::string>{};
}
Progress of(std::string_view id) {
    std::lock_guard lock(state().lock);
    const auto i = state().progress.find(id);
    return i == state().progress.end() ? Progress{} : i->second;
}
void fixVise() {
    auto t = std::make_shared<Task>();
    t->id = "vise";
    t->kind = Task::Fix;
    add(std::move(t));
}
bool fixed() { return g_fixed; }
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
bool there(const fs::path& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
}  // namespace

bool bothHooks() { return vise::there() && GetFileAttributesW(hookFile().c_str()) != INVALID_FILE_ATTRIBUTES; }
bool clashes(const Catalogue& list, const Mod& mod) {
    if (!vise::there()) return false;
    const Outline o = outline(list, mod);
    return bringsHook(o.asleep) || std::any_of(o.mods.begin(), o.mods.end(), [](const Mod* m) { return bringsHook(*m); });
}

std::string handVersion(const Mod& mod) {
    if (mod.id == "vicehook") return files::version(hookFile());
    for (const Rule& r : mod.newest().rules) {
        if (!isPlugin(r.from) || r.from.find_first_of("*?[{") != std::string::npos) continue;
        return files::version(library::where(r.to.empty() || r.to.back() == '/' ? r.to + r.from.substr(r.from.rfind('/') + 1) : r.to));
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
        if (GetFileAttributesW(library::where(to).c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        any = true;
    }
    return any;
}

namespace {
bool follows(const Version& v, const Installed& is) {
    return v.name != is.version && v.name != is.held && (v.released != is.released ? v.released > is.released : compareVersions(v.name, is.version) > 0);
}
bool changed(const Agreed& agreed, const Version& v) { return std::find(agreed.changed.begin(), agreed.changed.end(), v.sha256) != agreed.changed.end(); }
// By the file and not by the mod, as two can come from one download, such as ViceHook and ViceLuau.
void takeOlder(Task& t) {
    std::set<std::string> counted;
    for (Mod& m : t.mods) {
        const Version was = m.newest();
        while (m.versions.size() > 1 && changed(t.agreed, m.newest())) m.versions.erase(m.versions.begin());
        if (m.newest().sha256 == was.sha256) continue;
        t.held[m.id] = was.name;
        if (counted.insert(was.sha256).second) t.total = t.total - std::min(t.total, was.size) + m.newest().size;
    }
}
}  // namespace

bool hasUpdate(const Mod& mod, const Installed& is) { return follows(mod.newest(), is); }
bool otherWay(const Mod& mod, const Installed& is) { return addsCars(mod) && !isAutoport(mod) && mod.id != kCarLoader && mod.packed != cars::packed(is); }
Older older(const Catalogue& list, const Mod& mod, const Progress& failed) {
    const Mod* m = failed.phase == Phase::Failed && !failed.changed.empty() ? list.find(failed.changed) : nullptr;
    if (!m || !changed(failed.agreed, m->newest())) return {};
    const auto v = std::find_if(m->versions.begin(), m->versions.end(), [&](const Version& one) { return !changed(failed.agreed, one); });
    if (v == m->versions.end()) return {};
    const auto have = library::now();
    if (const Installed* is = have->find(m->id); is && !follows(*v, *is)) return {};
    for (const Mod* other : outline(list, mod).mods)
        for (const Need& n : other->needs)
            if (n.id == m->id && !n.least.empty() && compareVersions(v->name, n.least) < 0) return {};
    Older out{m, &*v, failed.agreed};
    out.agreed.anyway = false;   // that was about the other version
    if (out.agreed.base == base()) out.agreed.base = Base::None;   // the change itself was done
    return out;
}
std::vector<const Mod*> updates(const Catalogue& list) {
    std::vector<const Mod*> out;
    const auto have = library::now();
    for (const Installed& is : have->mods)
        if (const Mod* m = is.disabled ? nullptr : list.find(is.id); m && !m->elsewhere && hasUpdate(*m, is) && !clashes(list, *m)) out.push_back(m);
    return out;
}
const Version* earlier(const Mod& mod, const Installed& is) {
    if (otherWay(mod, is)) return nullptr;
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
    t->held[mod.id] = mod.newest().name;
    t->total = to->size;
    t->mods.push_back(mod);
    t->list = list::now().mods;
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
            if (!is && m.id == "vise" && (!vise::byHand(true).empty() || !vise::byHand(false).empty())) return;   // theirs, whatever its version
            fs::path hook = hookFile();
            if (m.id == "vicehook" && !there(hook)) hook += L".disabled";   // put in by hand, and off while VISE is on
            if (!is && (isByHand(m) || (m.id == "vicehook" && there(hook)))) {
                const std::string has = m.id == "vicehook" ? files::version(hook) : "";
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
    if (mod.packed) {   // s21carloader goes, so the cars it had come along
        for (const Installed& is : have->mods) {
            if (is.disabled || is.id == mod.id || is.id == kCarLoader || !cars::adds(is) || cars::packed(is) || cars::autoport(is)) continue;
            const Mod* m = list.find(is.id);
            if (!m || !m->packed) { o.stops.push_back(is.name); continue; }
            o.moved.push_back(m);
            o.mods.insert(o.mods.end() - 1, m);
            o.size += m->newest().size;
        }
        if (const Installed* is = have->find(kCarLoader); is && !is->disabled) o.rests.push_back(kCarLoader);
        for (const library::ByHand& h : library::byHand())
            if (!h.disabled && placeKey(h.file) == std::string(kCarLoader) + ".dll") o.rests.push_back(h.file);
        if (o.rests.empty()) o.stops.clear();   // they don't run now either
    }
    const auto comes = [&](std::string_view id) { return std::any_of(o.mods.begin(), o.mods.end(), [&](const Mod* m) { return m->id == id; }); };
    if (const Mod* hook = list.find("vicehook"); hook && !list.vise && leasts.contains("vicehook") && !comes("vicehook") && base() == Base::ViceHook) {
        const Installed* is = have->find("vicehook");
        o.hookHas = is ? is->version : isByHand(*hook) ? files::version(hookFile()) : "";
        if (!o.hookHas.empty() && compareVersions(hook->newest().name, o.hookHas) > 0) {
            o.hookNew = hook->newest().name;
            o.hookByHand = !is;
            std::set<std::string> counted;
            for (const Mod* m : o.mods) counted.insert(m->newest().sha256);
            for (const Mod* m : newHook(list))
                if (counted.insert(m->newest().sha256).second) o.hookSize += m->newest().size;
        }
    }
    if (mod.vise && !list.vise && !have->find(mod.id)) {
        int plugins = 1;
        for (const Installed& is : have->mods)
            if (const Mod* m = is.disabled ? nullptr : list.find(is.id); m && m->vise)
                plugins += std::any_of(is.files.begin(), is.files.end(), [](const PlacedFile& f) { return placeKey(f.path).ends_with(".asi"); });
        if (plugins > 16) o.vise = plugins;
    }
    for (const Installed& is : have->mods) {
        if (is.id == (list.vise ? "vicehook" : "vise")) continue;   // off on this side
        const Mod* other = list.find(is.id);
        const bool clash = std::any_of(o.mods.begin(), o.mods.end(), [&](const Mod* m) {
            return m->id != is.id && (std::find(m->conflicts.begin(), m->conflicts.end(), is.id) != m->conflicts.end() ||
                                      (other && std::find(other->conflicts.begin(), other->conflicts.end(), m->id) != other->conflicts.end()));
        });
        if (clash) o.conflicts.push_back(is.name);
    }
    return o;
}

namespace {
// Where a file of a mod goes on the other side: by the rule that brought it, which is the same one in both lists.
std::string carried(const std::vector<Rule>& from, const std::vector<Rule>& to, const std::string& place) {
    const std::string key = placeKey(place), name = key.substr(key.rfind('/') + 1);
    size_t best = 0, which = from.size();
    for (size_t i = 0; i < from.size() && i < to.size(); i++) {
        const std::string a = placeKey(from[i].to);
        const bool folder = a.empty() || a.back() == '/';
        if (folder ? !key.starts_with(a) : key != a) continue;
        const std::string last = from[i].from.substr(from[i].from.rfind('/') + 1);
        const size_t score = 1 + a.size() * 2 + (!folder ? 4000 : placeKey(last) == name ? 2000 : last.empty() || matches(last, name) ? 1 : 0);
        // Two rules can lead to one folder here and to two there: plugins go to the plugins.
        const bool plugin = score == best && name.ends_with(".asi") && to[i].to.starts_with("@vise/plugins/");
        if (score > best || plugin) { best = score; which = i; }
    }
    if (which == from.size()) {   // from a version the list no longer has: as almost all of them do it
        const std::string plugins = std::string(vise::kHome) + "plugins/";
        if (key.starts_with(plugins)) return place.substr(plugins.size());
        if (vise::isHome(place)) return key.starts_with("@vise/scripts/") || key.starts_with("@vise/packages/") ? vise::shown(place) : place;
        return (key.starts_with("scripts/") || key.starts_with("packages/") ? std::string(vise::kHome) : plugins) + place;
    }
    const std::string& a = from[which].to, &b = to[which].to;
    return a.empty() || a.back() == '/' ? b + (b.empty() || b.back() == '/' ? place.substr(a.size()) : "") : b;
}
const Version& versionOf(const Mod& m, const std::string& name) {
    for (const Version& v : m.versions)
        if (v.name == name) return v;
    return m.newest();
}
std::vector<std::string> placesOn(const Mod& from, const Mod& to, const Installed& is) {
    const Version &a = versionOf(from, is.version), &b = versionOf(to, is.version);
    std::vector<Placement> out;
    std::vector<std::string> places;
    for (const PlacedFile& f : is.files) {
        const std::string place = carried(a.rules, b.rules, f.path);
        out.push_back({0, place, vise::isHome(place) && !vise::isHome(f.path) && place.starts_with("@vise/plugins/") && !from.vise});
    }
    stays(out);
    for (Placement& p : out) places.push_back(std::move(p.to));
    return places;
}
bool leans(const Catalogue& list, const std::string& id) {
    const Mod* m = list.find(id);
    return m && m->leans();
}
}  // namespace

size_t behind(const Catalogue& list) {
    const Base now = base();
    if (now != Base::None && (now == Base::Vise) != list.vise) return 0;
    size_t n = 0;
    for (const Installed& is : library::now()->mods)
        n += !is.disabled && is.on != now && !isPart(is.id) && leans(list, is.id) && (now == Base::None || !list.find(is.id)->elsewhere);
    return n;
}

Shift shift(const Catalogue& to) {
    Shift s;
    if (!to.other) return s;
    const Catalogue& from = *to.other;
    const Base base = to.vise ? Base::Vise : Base::ViceHook;
    const auto have = library::now();
    std::vector<library::Turn> off, on, move, park;
    std::set<std::string> counted, wanted{idOf(base)};
    const auto part = [&](const Mod& m) {
        if (!counted.insert(m.id).second) return;
        s.parts.push_back(&m);
        if (counted.insert(m.newest().sha256).second) s.size += m.newest().size;
    };
    // The one it goes to, from the store or from the player's own hand.
    const bool hookFileOn = GetFileAttributesW(hookFile().c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool hookFileOff = GetFileAttributesW((hookFile().wstring() + L".disabled").c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool byStore = have->find(idOf(base)) != nullptr;
    const std::vector<std::string> viseOn = vise::byHand(true), viseOff = vise::byHand(false);
    const bool byHand = to.vise ? !viseOn.empty() || !viseOff.empty() : hookFileOn || hookFileOff;
    if (const Mod* m = to.find(idOf(base)); m && !byStore && !byHand) part(*m);
    if (to.vise) {
        if (hookFileOn && !have->find("vicehook")) off.push_back({"ViceHook.dll", false});
        if (!byStore && viseOn.empty()) for (const std::string& f : viseOff) on.push_back({f, true});
    } else {
        for (const std::string& f : viseOn) off.push_back({f, false});
        if (!byStore && !hookFileOn && hookFileOff) on.push_back({"ViceHook.dll", true});
    }
    for (const Installed& is : have->mods) {
        if (isPart(is.id)) continue;
        const Mod *there = to.find(is.id), *here = from.find(is.id);
        if (!there && !here) {
            if (is.on != base && !is.disabled && std::any_of(is.files.begin(), is.files.end(), [](const PlacedFile& f) { return placeKey(f.path).ends_with(".asi"); })) s.left.push_back(is.name);
            continue;
        }
        const bool hooks = bringsHook(std::vector<std::string>{is.id});   // one of its own, which can't be next to VISE
        const bool packed = cars::packed(is);   // for Autoport, so for VISE
        if (!leans(to, is.id) && !leans(from, is.id) && !hooks && !packed) continue;
        const bool runs = there && (packed ? to.vise : !there->elsewhere && !(hooks && to.vise)), wakes = is.disabled && is.parked;
        if (!runs) {
            if (!is.disabled) { park.push_back({is.id, false, true}); s.parked.push_back(is.name); }
            continue;
        }
        library::Turn t{is.id, !is.disabled || wakes, false, {}, base};
        if (is.on != base && here) t.places = placesOn(*here, *there, is);
        if (t.on) {
            if (is.on != base) s.carried++;
            if (wakes) s.woken.push_back(is.name);
            if (is.on != base && wantsNewer(to, *there)) s.doubtful.push_back(is.name);
            const Outline o = outline(to, *there);
            for (const Mod* m : o.mods)
                if (m != there && isPart(m->id)) part(*m);
            for (const Need& n : there->needs) {   // scripts need the part of ViceHook that runs them
                wanted.insert(n.id);
                if (const Mod* m = to.find(n.id)) for (const Need& also : m->needs) wanted.insert(also.id);
            }
        }
        if (is.on != base || wakes) move.push_back(std::move(t));
    }
    for (const Installed& is : have->mods) {
        if (!isPart(is.id)) continue;
        const bool mine = (is.id == "vise") == to.vise, wants = mine && (wanted.contains(is.id) || is.parked);
        if (wants && is.disabled) on.push_back({is.id, true});
        else if (!mine && !is.disabled) off.push_back({is.id, false, true});
    }
    if (to.vise)
        for (const library::ByHand& h : library::byHand())
            if (!h.disabled && placeKey(h.file).ends_with(".asi")) s.left.push_back(h.file);
    // First what goes, so that what comes finds its place free. Those that sleep are last: a file they share goes with the others.
    for (auto* group : {&off, &on, &move, &park}) for (library::Turn& t : *group) s.turns.push_back(std::move(t));
    return s;
}

void use(const Catalogue& to) {
    auto t = std::make_shared<Task>();
    t->list = side(to, to.vise);
    t->agreed.base = to.vise ? Base::Vise : Base::ViceHook;
    t->id = idOf(t->agreed.base);
    const Shift s = shift(to);
    t->total = s.size;
    for (const Mod* m : s.parts) t->mods.push_back(*m);
    add(std::move(t));
}

void install(const Catalogue& list, const Mod& mod, const Agreed& agreed) {
    auto t = std::make_shared<Task>();
    const Outline o = outline(list, mod);
    t->id = mod.id;
    t->list = side(list, list.vise);
    t->agreed = agreed;
    t->total = o.size;
    t->wake = o.asleep;
    t->rests = o.rests;
    if (agreed.base != Base::None)   // what the mods that are there already need on that side comes first
        for (const Mod* m : shift(list).parts)
            if (std::find(o.mods.begin(), o.mods.end(), m) == o.mods.end()) { t->mods.push_back(*m); t->total += m->newest().size; }
    if (agreed.newHook && !o.hookNew.empty()) {
        for (const Mod* m : newHook(list)) t->mods.push_back(*m);
        t->total += o.hookSize;
    }
    const auto have = library::now();
    const Installed* is = have->find(mod.id);
    const bool stays = agreed.base != Base::None && is && is->version == mod.newest().name;   // it only goes along
    for (const Mod* m : o.mods)
        if (m != &mod || !stays) t->mods.push_back(*m);
    if (stays) {
        t->total -= std::min(t->total, mod.newest().size);
        if (is->disabled) t->wake.push_back(mod.id);
    }
    if (is && is->disabled && otherWay(mod, *is)) t->wake.push_back(mod.id);   // how it is turned on again
    takeOlder(*t);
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
