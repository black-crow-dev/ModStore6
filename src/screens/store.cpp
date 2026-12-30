#include "screens/store.h"
#include "core/log.h"
#include "game/pad.h"
#include "store/installer.h"
#include "store/list.h"
#include "store/pictures.h"
#include "store/self.h"
#include "ui/window.h"

namespace ms::store {
namespace {
HANDLE wakeEvent() {
    static const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    return event;
}
}  // namespace

void wake() { SetEvent(wakeEvent()); }

void run(HWND game, void (*tick)(), int width, int height) {
    const ULONGLONG started = GetTickCount64();
    ui::Canvas canvas;
    ui::Window window;
    if (!canvas.start() || !window.open(game, width, height)) {
        log("store: the window could not be made (error %lu)", GetLastError());
        return;
    }
    ui::Ui ui(canvas);
    Screens* screens = makeScreens();
    pad::reset();
    pictures::open(wake);
    installer::open(wake);
    list::open(wake);
    self::open(wake);
    const HANDLE woken = wakeEvent();
    ui::Device device = ui::Device::Mouse;
    bool drawn = false;
    int slowest = 0;
    for (;;) {
        // Nothing is drawn while nothing changes. The short wait is for the controllers, which have to be asked.
        const DWORD why = MsgWaitForMultipleObjects(1, &woken, FALSE, ui.again() ? 8 : 16, QS_ALLINPUT);
        if (tick) tick();
        ui::Input in;
        in.device = device;
        window.pump(in);
        if (window.closing()) break;
        const bool pads = window.shown() && pad::poll(in, in.keys || pad::keysDown());
        const bool acted = pads || in.moved || in.pressed || in.released || in.wheel != 0 || in.move != ui::Move::None || in.accept || in.back || in.erase ||
                           in.previousTab || in.nextTab || in.extra || in.selectAll || !in.typed.empty();
        device = in.device;
        window.pointer(device == ui::Device::Mouse);
        if (!window.shown()) continue;
        if (!window.changed() && !acted && !ui.again() && why != WAIT_OBJECT_0 && drawn) continue;

        if (!canvas.resize(window.width(), window.height())) continue;
        in.x /= canvas.scale();
        in.y /= canvas.scale();
        const ULONGLONG began = GetTickCount64();
        canvas.begin();
        ui.begin(in);
        const bool stay = draw(*screens, ui);
        ui.end();
        if (!canvas.end()) { wake(); continue; }
        if (!stay) break;
        window.show(canvas);
        const int took = static_cast<int>(GetTickCount64() - began);
        if (!drawn) {
            log("store: open after %llu ms, %dx%d", GetTickCount64() - started, window.width(), window.height());
            log("vise: %s", vise::told().c_str());
        }
        else if (took > slowest) slowest = took;
        drawn = true;
    }
    freeScreens(screens);
    window.close();
    pictures::close();
    installer::close();   // what is being installed goes on
    list::close();
    self::close();
    log("store: closed (slowest drawing: %d ms)", slowest);
}
}  // namespace ms::store
