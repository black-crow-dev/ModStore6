#include "store/vise_home.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include "core/files.h"
#include "core/paths.h"
#include "core/text.h"
#include "nlohmann/json.hpp"
#include "store/cars.h"
#include "store/catalogue.h"
#include "store/library.h"
#include "store/plan.h"

namespace ms::store::vise {
namespace {
namespace fs = std::filesystem;
std::atomic<int> g_pretend{-1};
std::atomic<bool> g_look{true}, g_began{false}, g_apart{false};
bool present(const fs::path& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
constexpr const char* kProgram[] = {"xinput1_4.dll", "vise_core.dll", "vicehook.dll", "vise.ini", "vise-bundle.json"};

struct Found { fs::path mods; bool there = false, beside = false, sameMods = false, apart = false; TakesCars cars = TakesCars::No; std::string version; };
// By the drive itself and not by its letter: mods can be a link to a folder on another one.
DWORD drive(const fs::path& folder) {   // 0: not known
    BY_HANDLE_FILE_INFORMATION is{};
    const HANDLE h = CreateFileW(folder.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!GetFileInformationByHandle(h, &is)) is.dwVolumeSerialNumber = 0;
    CloseHandle(h);
    return is.dwVolumeSerialNumber;
}
// Looked up again only when the store has changed something. The tests change folders, so it is kept for one.
Found found() {
    static std::mutex lock;
    static Found f;
    std::lock_guard guard(lock);
    if (!g_look.exchange(false) && f.mods == paths::mods()) return f;
    f = {};
    f.mods = paths::mods();
    const fs::path at = paths::port(), core = at / L"vise_core.dll";
    std::error_code e;
    f.sameMods = fs::equivalent(at / L"mods", f.mods, e) && !e;
    f.beside = !at.empty() && present(core);
    f.there = f.beside || present(f.mods.parent_path() / L"vise_core.dll");
    const DWORD a = at.empty() ? 0 : drive(at), b = drive(f.mods);
    f.apart = g_apart || (a && b && a != b);
    if (!f.beside) return f;
    const auto j = nlohmann::json::parse(files::read(at / L"vise-bundle.json", 1u << 20).value_or(""), nullptr, false);
    if (j.is_object() && j.contains("version") && j["version"].is_string()) f.version = j["version"];
    if (f.version.empty()) f.version = files::version(core);
    if (!f.version.empty() && compareVersions(f.version, cars::kViseLeast) >= 0) {
        const auto have = library::now();
        const bool ours = std::any_of(have->mods.begin(), have->mods.end(), cars::autoport);
        f.cars = !ours && present(at / L"plugins" / L"autoport.asi") ? TakesCars::ByHand : TakesCars::Yes;
    }
    return f;
}
}  // namespace

bool isHome(std::string_view place) { return placeKey(place.substr(0, 6)) == kHome; }
bool portFolder(std::string_view name) {
    static constexpr std::string_view kFolders[] = {"d3d12", "dlss", "dlss-int8", "dlssg-to-xefg", "fsr", "licenses", "linux", "mfg", "mfg-unlocker", "modlibrary", "modstore", "native",
                                                    "optiscaler-runtime", "profiles", "shader-replace", "streamline", "ultrawide", "xess"};
    return std::find(std::begin(kFolders), std::end(kFolders), placeKey(name)) != std::end(kFolders);
}
std::string home(std::string_view place) {
    if (placeKey(place.substr(0, 5)) == "mods/" && found().sameMods) return std::string(place.substr(5));
    return kHome + std::string(place);
}
std::string shown(std::string_view place) { return std::string(isHome(place) ? place.substr(6) : place); }

void pretend(bool there) { g_pretend = there; }
void pretendApart(bool apart) { g_apart = apart; g_look = true; }
namespace {
// The game may have loaded one from a folder the store doesn't know. One from beside the game stays loaded after it was turned
// off; there only the file counts.
fs::path elsewhere() {
    const HMODULE m = GetModuleHandleW(L"vise_core.dll");
    wchar_t name[MAX_PATH * 2];
    if (!m || !GetModuleFileNameW(m, name, static_cast<DWORD>(std::size(name)))) return {};
    std::error_code e;
    const fs::path in = fs::path(name).parent_path();
    return fs::equivalent(in, paths::port(), e) || fs::equivalent(in, paths::mods().parent_path(), e) ? fs::path() : in;
}
}  // namespace
bool there() { return g_pretend >= 0 ? g_pretend == 1 : found().there || !elsewhere().empty(); }
bool canBe() { return !paths::port().empty() && (!there() || reachable()); }
bool apart() { return found().apart; }
fs::path lies() {
    if (!there() || reachable()) return {};
    if (const fs::path in = elsewhere(); !in.empty()) return in;
    return found().there ? paths::mods().parent_path() : fs::path();
}
std::string told() {
    std::string s = !there() ? "not there" : reachable() ? version() + " beside the game's program" : "not beside the game's program";
    if (const fs::path in = lies(); !in.empty()) {
        const std::string way = narrow(in.lexically_relative(paths::port()).generic_wstring());
        s += way == ".." || (!way.empty() && way.find("..") == std::string::npos && way.find(':') == std::string::npos) ? " but in " + way : " but in another folder";
    }
    return s + (apart() ? "; mods is on another drive" : "");
}
void look() { g_look = true; }
void started() { g_began = reachable(); }
bool sleeps() { return g_began && reachable() && GetModuleHandleW(L"xinput1_4.dll") && !GetModuleHandleW(L"vise_core.dll") && !library::waits("vise"); }

namespace {
bool loads(const fs::path& file) {   // other things load themselves as xinput1_4.dll too. VISE's names what it loads
    const std::string data = files::read(file, 32u << 20).value_or("");
    return data.find("vise_core") != std::string::npos || data.find(std::string("v\0i\0s\0e\0_\0c\0o\0r\0e\0", 18)) != std::string::npos;
}
}  // namespace
bool fixable() {
    const fs::path from = lies(), to = paths::port();
    // With a ViceHook in mods there would be two of them in the game.
    if (from.empty() || to.empty() || GetModuleHandleW(L"vise_core.dll") || present(paths::mods() / L"ViceHook.dll")) return false;
    for (const char* f : kProgram)
        if (present(to / f)) return false;   // something is there already
    static std::mutex lock;   // asked for with every drawing
    static fs::path last;
    static bool is;
    std::lock_guard guard(lock);
    if (last != from) { is = loads(from / L"xinput1_4.dll"); last = from; }
    return is;
}
std::vector<std::string> parts(const fs::path& folder) {
    std::vector<std::string> out;
    for (const char* f : kProgram)
        if (present(folder / f)) out.push_back(f == std::string_view("vicehook.dll") ? "ViceHook.dll" : f);
    std::error_code e;
    for (const wchar_t* in : {L"plugins", L"scripts", L"packages"})
        for (fs::recursive_directory_iterator i(folder / in, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) {
            std::error_code ignored;
            if (i->is_regular_file(ignored) && i->path().extension() != L".log") out.push_back(narrow(i->path().lexically_relative(folder).generic_wstring()));
        }
    for (fs::directory_iterator i(folder / L"profiles", e), end; !e && i != end; i.increment(e)) {   // what VISE knows about the game; the rest is the port's
        std::error_code ignored;
        if (i->is_regular_file(ignored) && i->path().extension() == L".json") out.push_back("profiles/" + narrow(i->path().filename().wstring()));
    }
    return out;
}

bool program(std::string_view place) {
    if (!isHome(place)) return false;
    const std::string s = placeKey(place.substr(6));
    return std::any_of(std::begin(kProgram), std::end(kProgram), [&](std::string_view f) { return s == f || s == std::string(f) + ".disabled" || s == std::string(f) + ".aside"; });
}
std::vector<std::string> byHand(bool on) {
    std::vector<std::string> out;
    const fs::path at = paths::port();
    const wchar_t* tail = on ? L"" : L".disabled";
    if (at.empty() || library::now()->find("vise") || !present(at / (std::wstring(L"vise_core.dll") + tail))) return out;
    for (const char* f : {"xinput1_4.dll", "vise_core.dll", "ViceHook.dll"}) {
        const fs::path file = at / (wide(f) + tail);
        if (!present(file)) continue;
        if (f[0] == 'x' && !loads(file)) continue;
        out.push_back(std::string(kHome) + f);
    }
    return out;
}
bool reachable() { return g_pretend != 0 && found().beside; }
std::string version() { return found().version; }
TakesCars takesCars() { return reachable() ? found().cars : TakesCars::No; }
bool runsScripts() { return present(paths::port() / L"plugins" / L"vise-luau.asi"); }

bool own(std::string_view place) {
    if (!isHome(place)) return false;
    const std::string s = placeKey(place.substr(6));
    for (const char* f : {"hello.asi", "vise-console.asi", "vise-luau.asi", "vise-menu.asi", "vise-mnk.asi", "vise-textures.asi", "vise-vfs.asi", "vicehook.dll"})
        if (s == std::string("plugins/") + f) return true;
    if (!s.starts_with("scripts/lib/")) return false;
    const std::string name = s.substr(12);
    static constexpr std::string_view kModules[] = {   // of VISE 1.2.0, without ui_kit*
        "anim_graph", "anim_visualizer", "audio", "body_prop", "body_rig", "debug_draw", "debug_inspect", "door_helpers", "entity_meta", "game_ui", "game_ui_icons",
        "game_ui_native", "game_ui_sprites", "game_ui_styles", "list_menu_helpers", "math_helpers", "menu_bridge", "mission_flow", "npc_director",
        "phone_app", "phone_comms", "pose_helpers", "prompt_helpers", "prompt_hub", "shop", "social_feed", "spawn_hooks", "vehicle_helpers", "vise_helpers",
        "vise_test", "wardrobe_shop", "weapon_helpers", "world_helpers", "world_nav", "xml_patch"};
    return name.starts_with("ui_kit") || (name.ends_with(".luau") && std::find(std::begin(kModules), std::end(kModules), std::string_view(name).substr(0, name.size() - 5)) != std::end(kModules));
}
}  // namespace ms::store::vise

namespace ms::store {
Base base() {
    if (vise::there()) return Base::Vise;
    return GetFileAttributesW((paths::mods() / L"ViceHook.dll").c_str()) != INVALID_FILE_ATTRIBUTES ? Base::ViceHook : Base::None;
}
const char* idOf(Base base) { return base == Base::Vise ? "vise" : base == Base::ViceHook ? "vicehook" : ""; }
bool isPart(std::string_view id) { return id == "vise" || id == "vicehook" || id == "viceluau" || id == "vise-modules"; }
}  // namespace ms::store
