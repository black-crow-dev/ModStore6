#include "store/library.h"
#include <windows.h>
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include "core/files.h"
#include "core/hash.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/strings.h"
#include "core/text.h"
#include "nlohmann/json.hpp"
#include "store/cars.h"
#include "store/catalogue.h"
#include "store/plan.h"
#include "store/vise_home.h"

namespace ms::store {
const Installed* Library::find(std::string_view id) const {
    for (const Installed& m : mods)
        if (m.id == id) return &m;
    return nullptr;
}

namespace library {
namespace {
using json = nlohmann::json;
namespace fs = std::filesystem;

std::mutex g_lock;                            // the pointer below
std::mutex g_change;                          // one change at a time
std::shared_ptr<const Library> g_now = std::make_shared<Library>();
struct Loaded { std::string state; std::map<std::string, std::string> files; };   // files: its place -> fingerprint, those in use
std::map<std::string, Loaded, std::less<>> g_atStart;   // what the game has loaded, by id; guarded by g_lock
std::vector<std::string> g_later;             // files of removed mods that were in use
std::string g_last;                           // the last change that was finished
int g_count;
std::map<std::string, bool, std::less<>> g_handAtStart;     // files put in by hand -> disabled; guarded by g_lock

fs::path at(std::string_view place) {
    const bool home = vise::isHome(place);
    return ((home ? paths::port() : paths::mods()) / wide(home ? place.substr(6) : place)).make_preferred();
}
bool inside(fs::path file, fs::path folder) { return placeKey(narrow(file.make_preferred().wstring())).starts_with(placeKey(narrow(folder.make_preferred().wstring() + L"\\"))); }
std::string placeOf(const fs::path& file) {   // the other way round
    const bool mods = inside(file, paths::mods());
    return (mods ? "" : vise::kHome) + narrow(file.lexically_relative(mods ? paths::mods() : paths::port()).generic_wstring());
}
fs::path record() { return paths::data() / L"installed.json"; }
fs::path journal() { return paths::data() / L"journal.json"; }
bool there(const fs::path& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
std::string state(const Installed& m) { return m.version + (m.disabled ? " off" : "") + (m.on == Base::Vise ? " vise" : ""); }
bool isScript(std::string_view path) { const std::string s = placeKey(path); return s.ends_with(".lua") || s.ends_with(".luau"); }
Loaded loadedNow(const Installed& m) {
    Loaded l{state(m), {}};
    if (!m.disabled)
        for (const PlacedFile& f : m.files)
            if (isPlugin(f.path) || isScript(f.path)) l.files.emplace(placeKey(f.path), f.sha256);
    return l;
}
bool isSettings(std::string_view path) {
    const std::string s = placeKey(path);
    for (const char* e : {".ini", ".json", ".cfg", ".conf", ".toml", ".yaml", ".yml", ".xml"})
        if (s.ends_with(e)) return true;
    return false;
}
bool isPlayers(std::string_view path) {   // only ever settings, never a mod's own data
    const std::string s = placeKey(path);
    return s.ends_with(".ini") || s.ends_with(".cfg") || s.ends_with(".conf") || s.ends_with(".toml");
}
bool g_blind = false;   // installed.json is there and can't be read: nothing is changed, or it would be written over
bool changed(const Installed& m, const PlacedFile& f) { return hash::sha256(at(fileNow(m, f))) != f.sha256; }

std::string text(const json& j, const char* key) { const auto i = j.find(key); return i != j.end() && i->is_string() ? i->get<std::string>() : ""; }
bool yes(const json& j, const char* key, bool otherwise) { const auto i = j.find(key); return i != j.end() && i->is_boolean() ? i->get<bool>() : otherwise; }

bool save(const Library& l, const std::string& last) {
    json mods = json::array();
    for (const Installed& m : l.mods) {
        json files = json::array();
        for (const PlacedFile& f : m.files) files.push_back({{"path", f.path}, {"sha256", f.sha256}, {"size", f.size}});
        mods.push_back({{"id", m.id}, {"name", m.name}, {"author", m.author}, {"version", m.version}, {"released", m.released}, {"asked", m.asked},
                        {"disabled", m.disabled}, {"all", m.all}, {"parked", m.parked}, {"on", m.on == Base::Vise ? "vise" : "vicehook"}, {"held", m.held}, {"files", files}, {"folders", m.folders}});
    }
    const json all = {{"format", 1}, {"last", last}, {"later", g_later}, {"mods", mods}};
    return files::write(record(), all.dump(1, ' ', false, json::error_handler_t::replace));
}

std::shared_ptr<Library> load() {
    auto l = std::make_shared<Library>();
    const auto data = files::read(record());
    g_blind = !data && there(record());
    if (g_blind) log("library: installed.json is held by another program; nothing can be changed until the next start");
    if (!data) return l;
    const json j = json::parse(*data, nullptr, false);
    if (!j.is_object() || !j.contains("mods") || !j["mods"].is_array()) {
        auto aside = record();
        aside += L".damaged";
        MoveFileExW(record().c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING);
        log("library: installed.json can't be read; it is now installed.json.damaged, and its mods count as put in by hand");
        return l;
    }
    g_last = text(j, "last");
    if (const auto later = j.find("later"); later != j.end() && later->is_array())
        for (const json& f : *later)
            if (f.is_string() && allowed(f.get<std::string>())) g_later.push_back(f);
    for (const json& o : j["mods"]) {
        if (!o.is_object()) continue;
        Installed m{text(o, "id"), text(o, "name"), text(o, "author"), text(o, "version"), text(o, "released"), yes(o, "asked", true), text(o, "held"), yes(o, "disabled", false), yes(o, "all", false), yes(o, "parked", false),
                    text(o, "on") == "vise" ? Base::Vise : Base::ViceHook, {}, {}};
        if (const auto files = o.find("files"); files != o.end() && files->is_array())
            for (const json& f : *files)
                if (f.is_object() && allowed(text(f, "path"))) m.files.push_back({text(f, "path"), text(f, "sha256"), f.value("size", uint64_t{0})});
        if (const auto folders = o.find("folders"); folders != o.end() && folders->is_array())
            for (const json& f : *folders)
                if (f.is_string() && allowed(f.get<std::string>() + "/x")) m.folders.push_back(f);
        if (!m.id.empty() && !m.files.empty()) l->mods.push_back(std::move(m));
    }
    return l;
}

void show(std::shared_ptr<const Library> l) {
    std::lock_guard lock(g_lock);
    g_now = std::move(l);
    vise::look();
}

bool recover();

bool isWork(std::string_view place) { return placeKey(place).starts_with(placeKey(vise::kWork)); }
bool inMods(const fs::path& file) { return inside(file, paths::mods()); }

// A group of moves within the mods folder that happens as a whole or not at all.
class Change {
public:
    Change() {
        SYSTEMTIME t;
        GetSystemTime(&t);
        char name[40];
        do snprintf(name, sizeof name, "%04d%02d%02d-%02d%02d%02d-%d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, ++g_count);
        while (g_last == name);   // the count begins again with every start. A change named as the last one would count as done
        m_name = name;
    }
    const std::string& name() const { return m_name; }
    void move(const fs::path& from, const fs::path& to, bool mayFail = false) { m_moves.push_back({from, to, mayFail}); }
    // The ending keeps every mod loader away from them, wherever it looks.
    std::string trash(std::string_view place) const { return own(!across(place)) + "trash/" + m_name + "/" + std::string(place) + ".old"; }
    std::string backup(std::string_view place) const { return own(!across(place)) + "backup/" + m_name + "/" + (across(place) ? vise::shown(place) : std::string(place)) + ".old"; }
    std::vector<fs::path> stuck;       // those that could fail, and did
    std::string why(const fs::path& blocked) const { return m_full ? tr(S::ErrorCopy) : tr(S::ErrorInUse, {narrow(blocked.filename().wstring())}); }

    // On failure everything is as before, and `blocked` names the file.
    bool make(const Library& after, fs::path& blocked) {
        blocked = record();
        if (g_blind) return false;
        blocked = journal();
        if (!recover()) return false;   // files of an earlier change were only now put back: this one was planned without them
        if (vise::apart() && !bring(blocked)) { clean(); return false; }
        json moves = json::array();
        for (const Move& m : m_moves) moves.push_back({narrow(m.from.wstring()), narrow(m.to.wstring())});
        if (!files::write(journal(), json{{"change", m_name}, {"moves", moves}}.dump(1, ' ', false, json::error_handler_t::replace))) { clean(); return false; }
        std::vector<fs::path> made;
        const auto back = [&](size_t count) {
            const bool all = undo(m_moves, count);
            for (size_t i = made.size(); i-- > 0;) RemoveDirectoryW(made[i].c_str());
            if (!all) return;   // the rest comes with the next change, or the next start
            DeleteFileW(journal().c_str());
            clean();
        };
        for (size_t i = 0; i < m_moves.size(); i++) {
            const Move& m = m_moves[i];
            std::error_code e;
            std::vector<fs::path> missing;
            for (fs::path p = m.to.parent_path(); !p.empty() && p != p.parent_path() && !there(p); p = p.parent_path()) missing.push_back(p);
            made.insert(made.end(), missing.rbegin(), missing.rend());
            fs::create_directories(m.to.parent_path(), e);
            if (moved(m.from, m.to, m.mayFail && stuck.size() > 2 ? 1 : 4)) continue;   // waiting for every one of many would take minutes
            log("library: %s can't be moved (error %lu)", narrow(m.from.filename().wstring()).c_str(), GetLastError());
            if (m.mayFail) { stuck.push_back(m.from); continue; }
            blocked = m.from;
            back(i);
            return false;
        }
        for (const fs::path& s : stuck) g_later.push_back(placeOf(s));
        if (!save(after, m_name)) {
            blocked = record();
            for (size_t i = 0; i < stuck.size(); i++) g_later.pop_back();
            back(m_moves.size());
            return false;
        }
        g_last = m_name;
        DeleteFileW(journal().c_str());
        clean();
        return true;
    }
    struct Move { fs::path from, to; bool mayFail = false; };
    static bool moved(const fs::path& from, const fs::path& to, int attempts) {
        for (int attempt = 0; attempt < attempts; attempt++) {   // a virus scanner may hold a new file for a moment
            if (attempt) Sleep(100 * attempt);
            if (vise::apart() && inMods(from) != inMods(to)) { SetLastError(ERROR_NOT_SAME_DEVICE); break; }
            if (MoveFileExW(from.c_str(), to.c_str(), 0)) return true;
            if (GetLastError() != ERROR_SHARING_VIOLATION && GetLastError() != ERROR_ACCESS_DENIED) break;
        }
        return false;
    }
    static bool undo(const std::vector<Move>& moves, size_t count) {   // whether all is back
        int held = 0;
        while (count-- > 0) {
            const Move& m = moves[count];
            if (there(m.to) && !there(m.from)) {
                std::error_code e;
                fs::create_directories(m.from.parent_path(), e);
                if (moved(m.to, m.from, held < 3 ? 5 : 1)) continue;   // waiting for every one of many would take minutes
                log("library: %s can't be put back (error %lu)", narrow(m.from.filename().wstring()).c_str(), GetLastError());
                held++;
            }
        }
        return held == 0;
    }
private:
    std::string m_name;
    std::vector<Move> m_moves;
    bool m_full = false;               // a copy could not be made

    static bool across(std::string_view place) { return vise::isHome(place) && vise::apart(); }
    static std::string own(bool mods) { return mods ? "ModStore/" : vise::kWork; }
    // Between two drives nothing can be moved in one go, and a copy that is cut short leaves half a file. So the copies are
    // made first, out of the way. Then the old file goes and the copy takes its place, each within its own drive.
    bool bring(fs::path& blocked) {
        std::vector<Move> moves;
        std::map<std::string, fs::path> after;   // where the content of a place is now, when a move before this one brings it
        const auto key = [](const fs::path& p) { return placeKey(narrow(p.wstring())); };
        for (const Move& m : m_moves) {
            const auto before = after.find(key(m.from));
            const fs::path content = before == after.end() ? m.from : before->second;
            after[key(m.to)] = content;
            const bool mods = inMods(m.to);
            if (inMods(m.from) == mods) { moves.push_back(m); continue; }
            const std::string number = std::to_string(moves.size());
            const fs::path copy = at(own(mods) + "staging/" + m_name + "/" + number);
            std::error_code e;
            fs::create_directories(copy.parent_path(), e);
            if (!CopyFileW(content.c_str(), copy.c_str(), TRUE)) {
                log("library: %s can't be copied to the other drive (error %lu)", narrow(m.from.filename().wstring()).c_str(), GetLastError());
                blocked = m.from;
                m_full = true;
                return false;
            }
            if (!inside(m.from, paths::data() / L"staging")) moves.push_back({m.from, at(own(!mods) + "trash/" + m_name + "/moved/" + number + ".old")});
            moves.push_back({copy, m.to});
        }
        m_moves = std::move(moves);
        return true;
    }
public:
    std::string spare(std::string_view place, size_t number) const { return own(!across(place)) + "staging/" + m_name + "/new" + std::to_string(number); }
    void clean() const {   // what is left of the copies
        std::error_code e;
        for (const bool mods : {true, false}) fs::remove_all(at(own(mods) + "staging/" + m_name), e);
    }
};

// True when there was nothing to put back. What can't be put back yet stays written down.
bool recover() {
    const auto data = files::read(journal());
    if (!data) return !there(journal());
    bool nothing = true;
    const json j = json::parse(*data, nullptr, false);
    if (j.is_object() && text(j, "change") != g_last && j.contains("moves") && j["moves"].is_array()) {
        const auto fits = [](const fs::path& p) { return inside(p, paths::mods()) || (inside(p, paths::port()) && (allowed(placeOf(p)) || isWork(placeOf(p)))); };
        std::vector<Change::Move> moves;
        for (const json& m : j["moves"]) {
            if (!m.is_array() || m.size() != 2 || !m[0].is_string() || !m[1].is_string()) continue;
            const fs::path from = fs::path(wide(m[0].get<std::string>())).lexically_normal(), to = fs::path(wide(m[1].get<std::string>())).lexically_normal();
            if (fits(from) && fits(to)) moves.push_back({from, to});
        }
        nothing = false;
        if (!Change::undo(moves, moves.size())) return false;
        log("library: the last change was cut short; it has been undone");
    }
    DeleteFileW(journal().c_str());
    return nothing;
}

void dropFolders(const std::vector<std::string>& folders) {   // only empty ones: RemoveDirectory takes no others
    std::vector<std::string> deepest = folders;
    std::sort(deepest.begin(), deepest.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
    for (const std::string& f : deepest) RemoveDirectoryW(at(f).c_str());
}

// Whose file is there now. Some mods have thousands, so they are put in order once for each change.
class Owners {
public:
    explicit Owners(const Library& l) {
        for (const Installed& m : l.mods)
            for (const PlacedFile& f : m.files) m_all.emplace(placeKey(fileNow(m, f)), &m);
    }
    const Installed* of(std::string_view place, std::string_view but = {}) const {
        for (auto [i, end] = m_all.equal_range(placeKey(place)); i != end; ++i)
            if (i->second->id != but) return i->second;
        return nullptr;
    }
private:
    std::unordered_multimap<std::string, const Installed*> m_all;
};
void addFolders(Installed& m, const std::string& place) {   // those that have to be made for it
    for (size_t cut = place.rfind('/'); cut != std::string::npos; cut = cut ? place.rfind('/', cut - 1) : std::string::npos) {
        const std::string name = place.substr(0, cut);
        if (!allowed(name + "/x")) break;
        if (!there(at(name)) && std::find(m.folders.begin(), m.folders.end(), name) == m.folders.end()) m.folders.push_back(name);
    }
}
void spareMade() {   // it makes those again, so the next start must not delete them
    std::erase_if(g_later, [](const std::string& f) { return placeKey(f).starts_with("@vise/packages/autoport") || placeKey(f).starts_with("@vise/autoport/"); });
}
// What loads the mods of one author can be one file that they all bring. With models and pictures each has its own.
bool share(const Installed& a, const Installed& b, std::string_view place) {
    if (placeKey(place).ends_with(".disabled")) place.remove_suffix(9);
    return !a.author.empty() && a.author == b.author && isPlugin(place);
}
}  // namespace

fs::path where(std::string_view place) { return at(place); }
std::string fileNow(const Installed& mod, const PlacedFile& file) {
    if (!mod.disabled || (!mod.all && !isPlugin(file.path))) return file.path;
    return placeKey(file.path).starts_with(cars::kFolder) ? cars::asleep(file.path) : file.path + ".disabled";
}

bool whole(const Installed& mod) {
    const auto l = now();
    const auto shared = [&](const PlacedFile& f) {   // on for another mod while this one is off, or the other way round
        return std::any_of(l->mods.begin(), l->mods.end(), [&](const Installed& m) {
            return m.id != mod.id && m.disabled != mod.disabled && std::any_of(m.files.begin(), m.files.end(), [&](const PlacedFile& x) { return placeKey(x.path) == placeKey(f.path); });
        });
    };
    return std::all_of(mod.files.begin(), mod.files.end(), [&](const PlacedFile& f) { return !isPlugin(f.path) || there(at(fileNow(mod, f))) || shared(f); });
}

void start() {
    std::lock_guard change(g_change);
    g_later.clear();
    g_last.clear();
    auto l = load();
    if (!g_blind) recover();
    std::error_code e;
    if (!g_blind && !there(journal())) {   // they may hold what has still to be put back
        for (const wchar_t* folder : {L"trash", L"staging", L"downloads"}) fs::remove_all(paths::data() / folder, e);
        if (const fs::path beside = paths::port() / L"ModStore"; !paths::port().empty() && there(beside)) {
            for (const wchar_t* folder : {L"trash", L"staging"}) fs::remove_all(beside / folder, e);
            RemoveDirectoryW(beside.c_str());   // only when it is empty
        }
    }
    const Owners owners(*l);
    std::erase_if(g_later, [&](const std::string& f) { return owners.of(f) || !there(at(f)) || DeleteFileW(at(f).c_str()); });
    show(l);
    const std::vector<ByHand> hand = byHand();
    vise::started();
    std::lock_guard lock(g_lock);
    g_atStart.clear();
    for (const Installed& m : l->mods) g_atStart.emplace(m.id, loadedNow(m));
    g_handAtStart.clear();
    for (const ByHand& h : hand) g_handAtStart.emplace(placeKey(h.file), h.disabled);
    log("library: %zu mods installed by the store, %zu files put in by hand", l->mods.size(), g_handAtStart.size());
}

std::shared_ptr<const Library> now() {
    std::lock_guard lock(g_lock);
    return g_now;
}
bool waits(std::string_view id) {
    const auto l = now();
    const Installed* m = l->find(id);
    if (!m && isPlugin(id)) {
        const std::string key = placeKey(id);
        const bool is = there(at(id)), off = !is && there(at(std::string(id) + ".disabled"));
        std::lock_guard lock(g_lock);
        const auto was = g_handAtStart.find(key);
        return was == g_handAtStart.end() ? is : !(is || off) || was->second != off;
    }
    std::lock_guard lock(g_lock);
    const auto then = g_atStart.find(id);
    return m ? then == g_atStart.end() || then->second.state != state(*m) : then != g_atStart.end();
}
std::vector<std::string> pending() {
    const auto l = now();
    std::vector<std::string> out;
    for (const Installed& m : l->mods)
        if (waits(m.id)) out.push_back(m.id);
    for (const ByHand& h : byHand())
        if (waits(h.file)) out.push_back(h.file);
    std::lock_guard lock(g_lock);
    for (const auto& [id, was] : g_atStart)
        if (!l->find(id)) out.push_back(id);
    return out;
}
int waiting() { return static_cast<int>(pending().size()); }

// The port itself has loaded this .asi, not ViceHook: only a restart changes it. The Larp ports do that.
bool inPlace(std::string_view place) { return placeKey(place).ends_with(".asi") && GetModuleHandleW(at(place).c_str()); }

bool applies(std::string_view id) {
    if (!waits(id) || waits("vicehook") || waits("ViceHook.dll") || vise::there()) return false;   // with another ViceHook, all of it waits for the restart
    const auto l = now();
    const Installed* m = l->find(id);
    Loaded was;
    {
        std::lock_guard lock(g_lock);
        if (const auto then = g_atStart.find(id); then != g_atStart.end()) was = then->second;
        else if (!m) return placeKey(id).ends_with(".asi") && !inPlace(id);   // put in by hand
    }
    const Loaded is = m ? loadedNow(*m) : Loaded{};
    bool any = false;
    for (const std::map<std::string, std::string>* side : {&std::as_const(was.files), &is.files})
        for (const auto& [place, sum] : *side) {
            if (vise::isHome(place)) return false;   // VISE's, not ViceHook's
            const bool direct = place.find('/') == std::string::npos;   // the game's port and ViceHook load only these
            const auto a = std::as_const(was.files).find(place), b = is.files.find(place);
            const bool same = a != was.files.end() && b != is.files.end() && a->second == b->second, both = a != was.files.end() && b != is.files.end();
            // One of a mod's own folder comes and goes with its .asi, but Windows keeps the old one while anything uses it.
            if (place.ends_with(".dll") && !same && (direct || both)) return false;
            if (!same && direct && inPlace(place)) return false;
            any = any || (direct && place.ends_with(".asi")) || isScript(place);
        }
    return any;
}
std::map<std::string, std::string> states() {
    const auto l = now();
    std::map<std::string, std::string> out;
    for (const std::string& id : pending()) {
        const Installed* m = l->find(id);
        if (applies(id)) out.emplace(id, m ? state(*m) : there(at(id)) ? "on" : "");
    }
    return out;
}
void applied(const std::map<std::string, std::string>& then, const std::vector<std::string>& broken) {
    const auto l = now();
    for (const auto& [id, was] : then) {
        const Installed* m = l->find(id);
        const Loaded is = m ? loadedNow(*m) : Loaded{};
        if (m ? is.state != was : was != (there(at(id)) ? "on" : "")) continue;   // changed again since
        const bool bad = std::any_of(broken.begin(), broken.end(), [&](const std::string& f) { return m ? is.files.contains(placeKey(f)) : placeKey(f) == placeKey(id); });
        if (bad) { log("library: %s did not load; it waits for a restart", id.c_str()); continue; }
        std::lock_guard lock(g_lock);
        if (m) g_atStart[id] = is;
        else if (const auto i = g_atStart.find(id); i != g_atStart.end()) g_atStart.erase(i);
        else g_handAtStart[placeKey(id)] = !there(at(id));
        log("library: %s is applied without a restart", id.c_str());
    }
}

std::vector<std::string> keptBy(std::string_view id) {
    std::vector<std::string> out;
    const auto l = now();
    if (const Installed* m = l->find(id))
        for (const PlacedFile& f : m->files)
            if (isSettings(f.path) && there(at(fileNow(*m, f))) && changed(*m, f)) out.push_back(f.path);
    return out;
}

Result place(Installed mod, const Placing& how) {
    std::lock_guard one(g_change);
    const auto before = now();
    const Installed* had = before->find(mod.id);
    std::unordered_map<std::string, const PlacedFile*> old;
    if (had) {
        mod.asked = had->asked;
        mod.disabled = had->disabled;
        mod.all = had->all;
        mod.parked = had->parked;
        mod.folders = had->folders;
        for (const PlacedFile& f : had->files) old.emplace(placeKey(f.path), &f);
    }
    if (cars::autoport(mod)) spareMade();
    Result r;
    Change change;
    const Owners owners(*before);
    const auto kept = [&how](const std::string& path) {
        return std::any_of(how.keep.begin(), how.keep.end(), [&](const std::string& p) { return matches(p.ends_with('/') ? p + "**" : p, path); });
    };
    std::set<std::string> stays;
    std::vector<PlacedFile> newer;   // of what this mod shares with others of its author
    for (PlacedFile& f : mod.files) {
        const std::string key = placeKey(f.path), place = fileNow(mod, f);
        const fs::path target = at(place), fresh = how.from / fs::path(wide(f.path)).make_preferred();
        stays.insert(key);
        const DWORD attributes = GetFileAttributesW(target.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES) {
            if (attributes & FILE_ATTRIBUTE_DIRECTORY) { r.error = tr(S::ErrorPlace, {vise::shown(f.path)}); return r; }
            const std::string is = hash::sha256(target);
            if (is == f.sha256) continue;   // already there
            const auto mine = old.find(key);
            if (const Installed* other = owners.of(place, mod.id); other && share(*other, mod, place)) {
                if (mod.released < other->released) { f.sha256 = is; continue; }   // the one from the later release stays
                newer.push_back(f);
                change.move(target, at(change.trash(place)));
                change.move(fresh, target);
                continue;
            } else if (other) { r.error = tr(S::ErrorShared, {other->name, vise::shown(f.path)}); return r; }
            if (mine == old.end()) {
                // What the player set up before the store came stays as it is. Data such as .json has to fit the new version.
                if (kept(f.path) || isPlayers(f.path)) continue;
                if (!how.replace) { r.byHand.push_back(vise::shown(place)); continue; }
                change.move(target, at(change.backup(place)));
            } else {
                const bool touched = is != mine->second->sha256;
                if (kept(f.path) || (touched && isSettings(f.path))) continue;   // the player's settings
                change.move(target, at(touched ? change.backup(place) : change.trash(place)));
            }
        }
        change.move(fresh, target);
        addFolders(mod, f.path);
    }
    if (!r.byHand.empty()) return r;
    if (had)
        for (const PlacedFile& f : had->files) {   // what the new version no longer has
            const std::string place = fileNow(*had, f);
            if (stays.contains(placeKey(f.path)) || !there(at(place)) || owners.of(place, mod.id) || (mod.id != "vise" && vise::own(f.path) && changed(*had, f))) continue;
            const bool touched = changed(*had, f);
            if (!(touched && isSettings(f.path))) change.move(at(place), at(touched ? change.backup(place) : change.trash(place)));
        }
    auto after = std::make_shared<Library>(*before);
    std::erase_if(after->mods, [&](const Installed& m) { return m.id == mod.id; });
    for (Installed& m : after->mods)
        for (PlacedFile& f : m.files)
            for (const PlacedFile& now : newer)
                if (placeKey(f.path) == placeKey(now.path)) f = now;
    after->mods.push_back(mod);
    fs::path blocked;
    if (!change.make(*after, blocked)) { r.error = change.why(blocked); return r; }
    dropFolders(mod.folders);
    log("library: %s %s is in place (%zu files)", mod.id.c_str(), mod.version.c_str(), mod.files.size());
    show(after);
    r.ok = true;
    return r;
}

std::vector<ByHand> byHand() {
    // Asked for with every drawing, so the folder is read once a second, or when the store has changed something.
    static std::mutex lock;
    static std::vector<ByHand> known;
    static std::shared_ptr<const Library> with;
    static fs::path where;
    static ULONGLONG read;
    std::lock_guard hold(lock);
    const auto l = now();
    if (with == l && where == paths::mods() && GetTickCount64() - read < 1000) return known;
    std::vector<ByHand> out;
    std::error_code e;
    const Owners owners(*l);
    for (fs::directory_iterator i(paths::mods(), e), end; !e && i != end; i.increment(e)) {
        std::error_code ignored;
        if (i->is_directory(ignored)) continue;
        std::string name = narrow(i->path().filename().wstring());
        const bool off = placeKey(name).ends_with(".disabled");
        if (owners.of(name) || ours(name)) continue;
        if (off) name.resize(name.size() - 9);
        if (isPlugin(name)) out.push_back({name, off});
    }
    std::sort(out.begin(), out.end(), [](const ByHand& a, const ByHand& b) { return placeKey(a.file) < placeKey(b.file); });
    known = out;
    with = l;
    where = paths::mods();
    read = GetTickCount64();
    return out;
}

namespace {
// Moves that build on each other: what is where after those before.
class Scene {
public:
    explicit Scene(Change& change) : m_change(change) {}
    bool has(const std::string& place) const {
        const auto i = m_after.find(placeKey(place));
        return i == m_after.end() ? there(at(place)) : !i->second.empty();
    }
    fs::path now(const std::string& place) const {   // where its content is while nothing has moved yet
        const auto i = m_after.find(placeKey(place));
        return i == m_after.end() ? at(place) : i->second;
    }
    void move(const std::string& from, const std::string& to, bool mayFail = false) {
        const fs::path content = now(from);
        m_change.move(at(from), at(to), mayFail);
        m_after[placeKey(from)] = fs::path();
        m_after[placeKey(to)] = content;
    }
private:
    Change& m_change;
    std::map<std::string, fs::path> m_after;   // empty: nothing is there
};
const char kAside[] = ".aside";

// What lay beside the game before VISE came, such as the loader of a ViceHook, comes back when VISE goes.
void giveBack(Scene& scene, const Installed& m) {
    if (m.id != "vise") return;
    for (const PlacedFile& f : m.files)
        if (scene.has(f.path + kAside) && !scene.has(f.path)) scene.move(f.path + kAside, f.path);
}

// What was made from the cars goes too, each file as far as nothing uses it: the rest at the next start.
void clear(Change& change, const cars::Made& made, const Owners& owners, std::vector<std::string>& folders) {
    for (const std::string& f : made.files)
        if (allowed(f) && !owners.of(f)) change.move(at(f), at(change.trash(f)), true);
    folders.insert(folders.end(), made.folders.begin(), made.folders.end());
}

// Folders of a mod may hold more than came with it: what it wrote itself while it ran. That goes along.
bool shared(std::string_view folder) {
    const std::string s = placeKey(vise::isHome(folder) ? folder.substr(6) : folder);
    for (const char* f : {"plugins", "scripts", "scripts/lib", "packages", "mods", "stream", "textures", "profiles", "locales", "plugins/locales"})
        if (s == f) return true;
    return s.empty();
}
std::vector<std::pair<std::string, std::string>> written(const Installed& m, const std::vector<std::string>& places, const Owners& owners) {
    std::vector<std::pair<std::string, std::string>> out;
    std::set<std::string> looked, folders;
    for (size_t i = 0; i < m.files.size(); i++) {
        const std::string& from = m.files[i].path;
        if (placeKey(from) == placeKey(places[i])) continue;
        for (size_t cut = from.rfind('/'); cut != std::string::npos && cut > 0; cut = from.rfind('/', cut - 1)) {
            const std::string folder = from.substr(0, cut), rest = from.substr(cut);
            if (shared(folder) || !allowed(folder + "/x")) break;
            if (!places[i].ends_with(rest) || !folders.insert(placeKey(folder)).second) continue;
            const std::string to = places[i].substr(0, places[i].size() - rest.size());
            if (to.empty() || shared(to)) continue;
            std::error_code e;
            for (fs::recursive_directory_iterator f(at(folder), fs::directory_options::skip_permission_denied, e), end; !e && f != end; f.increment(e)) {
                std::error_code ignored;
                if (!f->is_regular_file(ignored)) continue;
                const std::string tail = narrow(f->path().lexically_relative(at(folder)).generic_wstring()), file = folder + "/" + tail;
                if (!owners.of(file) && allowed(to + "/" + tail) && looked.insert(placeKey(file)).second) out.push_back({file, to + "/" + tail});
            }
        }
        // Settings a plugin wrote beside itself: x.ini for x.asi.
        if (!placeKey(from).ends_with(".asi")) continue;
        for (const char* e : {".ini", ".json", ".cfg", ".toml"}) {
            const std::string file = from.substr(0, from.size() - 4) + e;
            if (there(at(file)) && !owners.of(file) && looked.insert(placeKey(file)).second) out.push_back({file, places[i].substr(0, places[i].size() - 4) + e});
        }
    }
    return out;
}
}  // namespace

Result turn(const std::vector<Turn>& turns) {
    std::lock_guard one(g_change);
    const auto before = now();
    auto after = std::make_shared<Library>(*before);
    Result r;
    Change change;
    Scene scene(change);
    const Owners owners(*before);
    std::vector<std::string> old, names;
    std::set<std::string> spare;
    // A file changes places by its name only. When it is already there under the new name, that one stays if it is the same.
    const auto carry = [&](const std::string& from, const std::string& to, const Installed* mod, bool moved, std::string_view untouched = {}) {
        if (placeKey(from) == placeKey(to) || !scene.has(from)) return true;
        if (!scene.has(to)) { scene.move(from, to); return true; }
        if (hash::sha256(scene.now(from)) == hash::sha256(scene.now(to))) { scene.move(from, change.trash(from)); return true; }
        const Installed* other = mod ? owners.of(to, mod->id) : nullptr;
        const bool part = std::any_of(after->mods.begin(), after->mods.end(), [&](const Installed& x) {   // also one that this change turns on
            return isPart(x.id) && !x.disabled && std::any_of(x.files.begin(), x.files.end(), [&](const PlacedFile& f) { return placeKey(f.path) == placeKey(to); });
        });
        if (mod && !isPart(mod->id) && (part || (other && isPart(other->id)) || vise::own(to))) {   // its own copy of a part of VISE: that part stays
            scene.move(from, change.trash(from));
            spare.insert(placeKey(to));
            return true;
        }
        if (other && share(*other, *mod, to)) { scene.move(from, change.trash(from)); return true; }
        if (other) { r.error = tr(S::ErrorShared, {other->name, vise::shown(to)}); return false; }
        if (mod && mod->id == "vise" && !to.ends_with(".disabled")) {
            if (isPlayers(to)) { scene.move(from, change.trash(from)); return true; }   // the settings of a VISE they had
            if (scene.has(to + kAside)) scene.move(to + kAside, change.backup(to + kAside));
            scene.move(to, to + kAside);
        } else if (moved) {
            if (isSettings(to) && hash::sha256(scene.now(from)) == untouched) {   // settings they had there themselves, and these were never changed
                scene.move(from, change.trash(from));
                return true;
            }
            scene.move(to, change.backup(to));
        } else {
            r.error = tr(S::ErrorBoth, {vise::shown(from), vise::shown(to)});
            return false;
        }
        scene.move(from, to);
        return true;
    };
    const auto leaves = [&](const std::string& id) {   // it takes a file they share along
        return std::any_of(turns.begin(), turns.end(), [&](const Turn& t) { return t.id == id && (!t.on || !t.places.empty()); });
    };
    for (const Turn& t : turns) {
        const auto m = std::find_if(after->mods.begin(), after->mods.end(), [&](const Installed& x) { return x.id == t.id; });
        if (m == after->mods.end()) {
            if (!isPlugin(t.id) || !allowed(t.id) || (vise::isHome(t.id) && !vise::program(t.id))) { r.error = tr(S::ErrorWrite); return r; }
            if (!carry(t.on ? t.id + ".disabled" : t.id, t.on ? t.id : t.id + ".disabled", nullptr, false)) return r;
            continue;
        }
        const bool moves = t.places.size() == m->files.size() && !t.places.empty();
        Installed next = *m;
        if (t.base != Base::None) next.on = t.base;
        next.parked = !t.on && (t.parked || (m->parked && m->disabled));
        next.disabled = !t.on;
        if (moves) {
            next.folders.clear();
            for (size_t i = 0; i < next.files.size(); i++) {
                if (!allowed(t.places[i])) { r.error = tr(S::ErrorWrite); return r; }
                if (placeKey(next.files[i].path) != placeKey(t.places[i])) addFolders(next, t.places[i]);
                next.files[i].path = t.places[i];
            }
            for (const std::string& f : m->folders)   // one that some of its files stay in
                if (std::any_of(next.files.begin(), next.files.end(), [&](const PlacedFile& x) { return placeKey(x.path).starts_with(placeKey(f) + "/"); }) &&
                    std::find(next.folders.begin(), next.folders.end(), f) == next.folders.end()) next.folders.push_back(f);
                else old.push_back(f);
        }
        // Without a plugin of its own there is nothing else to rename: scripts and data are loaded by themselves.
        if (next.disabled && (!m->disabled || moves)) next.all = std::any_of(next.files.begin(), next.files.end(), [](const PlacedFile& f) { return isScript(f.path) || (vise::isHome(f.path) && !isPlugin(f.path) && !isSettings(f.path)); }) ||
                            std::none_of(next.files.begin(), next.files.end(), [](const PlacedFile& f) { return isPlugin(f.path); });
        const bool goes = !m->disabled && next.disabled;
        if (cars::autoport(*m)) {
            if (goes) { names = cars::named(); clear(change, cars::made(*m), owners, old); }
            else if (!next.disabled) spareMade();
        }
        for (size_t i = 0; i < m->files.size(); i++) {
            const PlacedFile &was = m->files[i], &is = next.files[i];
            if (fileNow(*m, was) == fileNow(next, is)) continue;
            if (const Installed* other = goes ? owners.of(was.path, t.id) : nullptr; other && !leaves(other->id)) {
                // It stays on for that one, as long as something else of this mod goes off.
                if (share(*other, *m, was.path) && std::any_of(m->files.begin(), m->files.end(), [&](const PlacedFile& f) { return isPlugin(f.path) && !owners.of(f.path, t.id); })) continue;
                r.error = tr(S::ErrorSharedOff, {other->name});
                return r;
            }
            if (!carry(fileNow(*m, was), fileNow(next, is), &*m, moves, was.sha256)) return r;
        }
        if (moves)
            for (const auto& [from, to] : written(*m, t.places, owners)) {
                addFolders(next, to);
                if (!carry(from, to, &*m, true)) return r;
                for (size_t cut = from.rfind('/'); cut != std::string::npos && cut > 0 && !shared(from.substr(0, cut)); cut = from.rfind('/', cut - 1)) old.push_back(from.substr(0, cut));
            }
        if (!spare.empty()) std::erase_if(next.files, [&](const PlacedFile& f) { return spare.contains(placeKey(fileNow(next, f))); });
        spare.clear();
        if (goes) giveBack(scene, *m);
        *m = next;
    }
    fs::path blocked;
    if (!change.make(*after, blocked)) { r.error = change.why(blocked); return r; }
    dropFolders(old);
    cars::unname(names);
    for (const Turn& t : turns) log("library: %s is %s%s", t.id.c_str(), t.on ? "on" : "off", t.places.empty() ? "" : t.base == Base::Vise ? ", for VISE" : ", for ViceHook");
    show(after);
    r.ok = true;
    return r;
}
Result copyVise() {
    std::lock_guard one(g_change);
    Result r;
    const fs::path from = vise::lies();
    if (!vise::fixable()) { r.error = tr(S::ErrorWrite); return r; }
    const auto have = now();
    std::vector<std::string> parts = vise::parts(from);
    for (const Installed& m : have->mods)   // some have a folder of their own there
        for (const PlacedFile& f : m.files)
            if (vise::isHome(f.path)) parts.push_back(vise::shown(fileNow(m, f)));
    Change change;
    std::set<std::string> seen;
    size_t copied = 0;
    for (const std::string& part : parts) {
        const std::string place = vise::kHome + part;
        const fs::path source = (from / wide(part)).make_preferred(), target = at(place);
        if (!seen.insert(placeKey(part)).second || !allowed(place) || isProgram(part) || !there(source)) continue;
        if (there(target)) {
            if (isSettings(part) || hash::sha256(source) == hash::sha256(target)) continue;   // settings that are there stay
            change.clean();
            r.error = tr(S::ViseInWay, {part});
            return r;
        }
        const fs::path copy = at(change.spare(place, copied++));
        std::error_code e;
        fs::create_directories(copy.parent_path(), e);
        if (!CopyFileW(source.c_str(), copy.c_str(), TRUE)) {
            log("library: %s can't be copied (error %lu)", part.c_str(), GetLastError());
            change.clean();
            r.error = tr(S::ErrorCopy);
            return r;
        }
        change.move(copy, target);
    }
    fs::path blocked;
    if (!change.make(*have, blocked)) { r.error = change.why(blocked); return r; }
    log("library: VISE is copied to beside the game's program (%zu files)", copied);
    show(have);
    r.ok = true;
    return r;
}
Result enable(const std::vector<std::string>& ids, bool on) {
    std::vector<Turn> turns;
    const auto have = now();
    for (const std::string& id : ids)
        if (const Installed* m = have->find(id); !m || m->disabled == on) turns.push_back({id, on});
    if (turns.empty()) return {true, {}, {}};
    return turn(turns);
}

Result remove(std::string_view id) {
    std::lock_guard one(g_change);
    const auto before = now();
    const Installed* m = before->find(id);
    Result r;
    if (!m) { r.ok = true; return r; }
    Change change;
    Scene scene(change);
    const Owners owners(*before);
    const auto leftTo = [&](const PlacedFile& f) -> std::string {   // where another mod that has the same file, and is off, expects it
        for (const Installed& x : before->mods)
            if (x.id != id && x.disabled != m->disabled)
                for (const PlacedFile& own : x.files)
                    if (placeKey(own.path) == placeKey(f.path)) return fileNow(x, own);
        return {};
    };
    for (const PlacedFile& f : m->files) {
        const std::string place = fileNow(*m, f);
        if (!there(at(place)) || owners.of(place, id)) continue;
        if (const std::string left = leftTo(f); !left.empty()) { if (!there(at(left))) scene.move(place, left); continue; }
        if (isSettings(f.path) && changed(*m, f)) {   // the player's settings stay
            if (place != f.path && !there(at(f.path))) scene.move(place, f.path);
            continue;
        }
        if (id != "vise" && vise::own(f.path) && changed(*m, f)) continue;   // VISE has brought a newer one since
        // What loads the mod has to go now. Something it holds open can go at the next start.
        scene.move(place, change.trash(place), !isPlugin(f.path));
    }
    giveBack(scene, *m);
    std::vector<std::string> folders = m->folders;
    const std::vector<std::string> names = cars::autoport(*m) ? cars::named() : std::vector<std::string>{};
    clear(change, cars::made(*m), owners, folders);
    auto after = std::make_shared<Library>(*before);
    const std::string name = m->id;
    std::erase_if(after->mods, [&](const Installed& x) { return x.id == id; });
    fs::path blocked;
    if (!change.make(*after, blocked)) { r.error = change.why(blocked); return r; }
    dropFolders(folders);
    cars::unname(names);
    log("library: %s removed (%zu files in use go at the next start)", name.c_str(), change.stuck.size());
    show(after);
    r.ok = true;
    return r;
}
}  // namespace library
}  // namespace ms::store
