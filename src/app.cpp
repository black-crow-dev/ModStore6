#include "app.h"
#include <windows.h>
#include "core/log.h"
#include "core/settings.h"
#include "game/game.h"
#include "game/pause_row.h"
#include "game/text.h"

namespace ms::app {
namespace {
constexpr DWORD kTick = 30;             // ms between two looks at the hotkey
constexpr ULONGLONG kRowPatience = 60000;
HANDLE g_open;                          // set when the store is asked for

void askToOpen() { SetEvent(g_open); }   // runs on a thread of the game

bool gameHasFocus() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

void open(const char* from) {
    log("store: asked for, from the %s", from);   // the screen comes with part 3
}
}  // namespace

void run() {
    g_open = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    settings::load();
    text::setRow("Mod Store");

    pause_row::State row = pause_row::State::Waiting;
    const ULONGLONG started = GetTickCount64();
    bool wasDown = true;   // a key held while the game starts doesn't count
    for (;;) {
        if (row == pause_row::State::Waiting) {
            row = pause_row::install(game::base(), askToOpen);
            if (row == pause_row::State::Waiting && GetTickCount64() - started > kRowPatience) row = pause_row::State::Off;
            if (row == pause_row::State::Ready) log("ready: a row in the pause menu, and %s", settings::openKeyName());
            if (row == pause_row::State::Off) log("ready: %s only. The pause menu's code is not as expected, so it gets no row", settings::openKeyName());
        }
        if (WaitForSingleObject(g_open, kTick) == WAIT_OBJECT_0) open("pause menu");
        const bool down = settings::openKey() && (GetAsyncKeyState(settings::openKey()) & 0x8000);
        if (down && !wasDown && gameHasFocus()) open("hotkey");
        wasDown = down;
    }
}
}  // namespace ms::app
