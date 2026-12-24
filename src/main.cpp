// Mod Store: browse, install and manage mods from the pause menu. One DLL for Vodka's mods folder; it needs no other mod.
#include <windows.h>
#include "app.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/version.h"
#include "game/game.h"
#include "store/library.h"

namespace {
DWORD WINAPI run(void* module) {
    ms::paths::init(module);
    ms::openLog();
    ms::log("Mod Store " MODSTORE_VERSION " started");
    ms::store::library::start();

    // The game is mapped a moment after the mods load. Look often at first, then rarely.
    const ULONGLONG started = GetTickCount64();
    bool told = false;
    while (!ms::game::attach()) {
        const ULONGLONG waited = GetTickCount64() - started;
        if (waited > 60000 && !told) {
            told = true;
            ms::log("game: no supported game found after a minute (Xbox Series 1.0.2.1 is needed); the mod stays off");
        }
        Sleep(waited < 60000 ? 250 : 5000);
    }
    ms::app::run();
    return 0;
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        // A thread, because nothing that waits may run while Windows is loading the DLL.
        if (HANDLE thread = CreateThread(nullptr, 0, run, module, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
