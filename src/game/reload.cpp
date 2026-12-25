#include "game/reload.h"
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <set>
#include "core/log.h"
#include "core/paths.h"
#include "core/text.h"
#include "game/game.h"
#include "game/hook.h"
#include "game/input_block.h"

// ViceHook (0x000NULL, MIT) gives other mods these functions; they are looked up while the game runs, so it stays optional.
namespace ms::reload {
namespace {
constexpr ULONGLONG kSettled = 700, kPatience = 20000;
using ReloadFn = void (*)();
using CountFn = int (*)();
using InfoFn = int (*)(int, char*, int, uint32_t*);

std::atomic<bool> g_asked, g_started;
std::set<std::wstring> g_before, g_seen;   // the loaded .asi modules: when it was asked, and at the last look
ULONGLONG g_same, g_playing;

// The one in our mods folder. VISE has one of its own beside the game, which doesn't load what is in the mods folder.
HMODULE host() {
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    wchar_t path[1024];
    if (!m || !GetModuleFileNameW(m, path, 1024)) return nullptr;
    std::error_code e;
    return std::filesystem::equivalent(std::filesystem::path(path).parent_path(), paths::mods(), e) ? m : nullptr;
}
template <class F> F function(const char* name) {
    const HMODULE m = host();
    return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}

// ViceHook loads copies from a folder that is new each time, so after a reload none of the paths from before is left. It makes
// GetModuleFileName say that a copy is the file in mods, so Windows is asked which file is behind the module's memory.
std::set<std::wstring> loaded() {
    std::set<std::wstring> out;
    std::vector<HMODULE> modules(2048);
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &bytes)) return out;
    modules.resize(std::min<size_t>(modules.size(), bytes / sizeof(HMODULE)));
    for (const HMODULE m : modules) {
        wchar_t path[1024];
        const DWORD n = K32GetMappedFileNameW(GetCurrentProcess(), m, path, 1024);
        if (n <= 4 || n >= 1024 || _wcsicmp(path + n - 4, L".asi") != 0) continue;
        if (GetModuleHandleW((paths::mods() / (wcsrchr(path, L'\\') + 1)).c_str()) != m) out.insert(path);   // else the port loaded it, and it stays
    }
    return out;
}
}  // namespace

bool possible() { return function<ReloadFn>("pluginsReload") && function<CountFn>("getPluginCount") && function<InfoFn>("getPluginInfo") && !hook::onPlugin() && !input_block::onPlugin(); }

void ask() { g_asked = g_asked || possible(); }
bool asked() { return g_asked; }
bool started() { return g_started; }

bool start() {
    if (!g_asked || g_started) return g_started;
    if (!possible()) { log("reload: it can't be done any more"); g_asked = false; return false; }
    g_before = loaded();
    g_seen.clear();
    g_same = g_playing = 0;
    g_started = true;
    log("reload: asked ViceHook to load its mods again, %zu now", g_before.size());
    function<ReloadFn>("pluginsReload")();
    return true;
}

bool finished() {
    if (!g_started) return false;
    if (game::pauseMenuOpen()) { g_playing = 0; return false; }
    const ULONGLONG now = GetTickCount64();
    if (!g_playing) g_playing = now;
    std::set<std::wstring> is = loaded();
    if (is != g_seen) { g_seen = std::move(is); g_same = now; }
    const bool fresh = std::none_of(g_before.begin(), g_before.end(), [](const std::wstring& p) { return g_seen.contains(p); }) && !(g_before.empty() && g_seen.empty());
    const bool late = now - g_playing > kPatience;   // it loads from the mods folder itself, or there was nothing to load
    if (!(fresh && now - g_same > kSettled) && !late) return false;
    g_asked = g_started = false;
    hook::repair();
    log("reload: %s, %zu mods", fresh ? "done" : "no sign of it after 20 seconds of play", g_seen.size());
    return true;
}

std::vector<Plugin> plugins() {
    std::vector<Plugin> out;
    const auto count = function<CountFn>("getPluginCount");
    const auto info = function<InfoFn>("getPluginInfo");
    for (int i = 0, n = count && info ? count() : 0; i < n && i < 1000; i++) {
        char name[512] = "";
        uint32_t error = 0;
        if (info(i, name, sizeof name, &error) >= 0) out.push_back({name, error});
    }
    return out;
}
}  // namespace ms::reload
