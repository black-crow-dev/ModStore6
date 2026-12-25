#include "store/vise_home.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include "core/files.h"
#include "core/paths.h"
#include "core/text.h"
#include "nlohmann/json.hpp"
#include "store/plan.h"

namespace ms::store::vise {
namespace {
namespace fs = std::filesystem;
std::atomic<int> g_pretend{-1};
bool present(const fs::path& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

struct Found { fs::path mods; bool there = false, beside = false, sameMods = false; std::string version; };
// Looked up once: it can't come or go while the game runs. The tests change folders, so it is kept for one.
Found found() {
    static std::mutex lock;
    static Found f;
    std::lock_guard guard(lock);
    if (f.mods == paths::mods()) return f;
    f = {};
    f.mods = paths::mods();
    const fs::path at = paths::port(), core = at / L"vise_core.dll";
    std::error_code e;
    f.sameMods = fs::equivalent(at / L"mods", f.mods, e) && !e;
    f.beside = !at.empty() && present(core);
    f.there = f.beside || present(f.mods.parent_path() / L"vise_core.dll");
    if (!f.beside) return f;
    // Files are moved into place, which works only within one drive.
    wchar_t a[MAX_PATH], b[MAX_PATH];
    f.beside = GetVolumePathNameW(at.c_str(), a, MAX_PATH) && GetVolumePathNameW(f.mods.c_str(), b, MAX_PATH) && _wcsicmp(a, b) == 0;
    const auto j = nlohmann::json::parse(files::read(at / L"vise-bundle.json", 1u << 20).value_or(""), nullptr, false);
    if (j.is_object() && j.contains("version") && j["version"].is_string()) f.version = j["version"];
    if (f.version.empty()) f.version = files::version(core);
    return f;
}
}  // namespace

bool isHome(std::string_view place) { return placeKey(place.substr(0, 6)) == kHome; }
std::string home(std::string_view place) {
    if (placeKey(place.substr(0, 5)) == "mods/" && found().sameMods) return std::string(place.substr(5));
    return kHome + std::string(place);
}
std::string shown(std::string_view place) { return std::string(isHome(place) ? place.substr(6) : place); }

void pretend(bool there) { g_pretend = there; }
bool there() { return g_pretend >= 0 ? g_pretend == 1 : found().there || GetModuleHandleW(L"vise_core.dll"); }
bool reachable() { return g_pretend != 0 && found().beside; }
std::string version() { return found().version; }
bool runsScripts() { return present(paths::port() / L"plugins" / L"vise-luau.asi"); }

bool own(std::string_view place) {
    if (!isHome(place)) return false;
    const std::string s = placeKey(place.substr(6));
    for (const char* f : {"hello.asi", "vise-console.asi", "vise-luau.asi", "vise-menu.asi", "vise-mnk.asi", "vise-textures.asi", "vise-vfs.asi", "vicehook.dll"})
        if (s == std::string("plugins/") + f) return true;
    if (!s.starts_with("scripts/lib/")) return false;
    const std::string name = s.substr(12);
    static constexpr std::string_view kModules[] = {   // of VISE 0.9.10, without ui_kit*
        "anim_graph", "anim_visualizer", "audio", "body_prop", "debug_draw", "debug_inspect", "entity_meta", "game_ui", "game_ui_icons",
        "game_ui_native", "game_ui_sprites", "game_ui_styles", "list_menu_helpers", "math_helpers", "menu_bridge", "mission_flow", "npc_director",
        "phone_app", "phone_comms", "prompt_helpers", "prompt_hub", "shop", "social_feed", "spawn_hooks", "vehicle_helpers", "vise_helpers",
        "vise_test", "wardrobe_shop", "world_helpers", "world_nav", "xml_patch"};
    return name.starts_with("ui_kit") || (name.ends_with(".luau") && std::find(std::begin(kModules), std::end(kModules), std::string_view(name).substr(0, name.size() - 5)) != std::end(kModules));
}
}  // namespace ms::store::vise
