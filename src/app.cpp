#include "app.h"
#include <windows.h>
#include "core/log.h"
#include "core/settings.h"
#include "core/strings.h"
#include "game/game.h"
#include "game/input_block.h"
#include "game/pause_row.h"
#include "game/reload.h"
#include "game/text.h"
#include "screens/store.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/self.h"
#include "ui/window.h"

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
    const HWND window = ui::gameWindow();
    if (!window) return;
    log("store: opening from the %s", from);
    input_block::install();   // the first time only; by now every mod has set up its input
    input_block::set(true);
    pause_row::holdAccept(true);
    store::run(window, input_block::heartbeat);
    pause_row::holdAccept(false);
    input_block::set(false);
    ResetEvent(g_open);
}
// The player asked for changes to be applied. It is done once the game goes on and no files are being moved.
void watchReload() {
    static ULONGLONG next;
    static std::map<std::string, std::string> then;
    if (!reload::asked() || GetTickCount64() < next) return;
    next = GetTickCount64() + 250;
    if (!reload::started()) {
        if (game::pauseMenuOpen() || store::installer::busy()) return;
        then = store::library::states();   // what is in place now is what will be loaded
        if (!reload::start()) return;
    }
    if (!reload::finished()) return;
    std::vector<std::string> broken;
    for (const reload::Plugin& p : reload::plugins())
        if (p.error) { broken.push_back(p.file); log("reload: %s did not load (error %u)", p.file.c_str(), p.error); }
    store::library::applied(then, broken);
    then.clear();
}
}  // namespace

void run() {
    g_open = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    settings::load();
    setLang(settings::language());
    text::setRow("Mod Store");

    pause_row::State row = pause_row::State::Waiting;
    const ULONGLONG started = GetTickCount64();
    bool wasDown = true;   // a key held while the game starts doesn't count
    for (;;) {
        if (row == pause_row::State::Waiting) {
            row = pause_row::install(game::base(), askToOpen);
            if (row == pause_row::State::Waiting && GetTickCount64() - started > kRowPatience) row = pause_row::State::Off;
            if (row == pause_row::State::Ready) log("ready: a row in the pause menu, and %s while it is open", settings::openKeyName().c_str());
            if (row == pause_row::State::Off) log("ready: %s in the pause menu. Its code is not as expected, so it gets no row", settings::openKey() ? settings::openKeyName().c_str() : "End");
            if (row != pause_row::State::Waiting) store::self::started();
        }
        watchReload();
        input_block::settle();
        if (WaitForSingleObject(g_open, kTick) == WAIT_OBJECT_0) open("pause menu");
        // The player may have chosen no key. Without a row that would leave no way in, so then it is End.
        const int key = settings::openKey() || row != pause_row::State::Off ? settings::openKey() : VK_END;
        const bool down = key && (GetAsyncKeyState(key) & 0x8000);
        // Only in the pause menu: the game would go on behind the store.
        if (down && !wasDown && gameHasFocus() && game::pauseMenuOpen()) open("hotkey");
        wasDown = down;
    }
}
}  // namespace ms::app
