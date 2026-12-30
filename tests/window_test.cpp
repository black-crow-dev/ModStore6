#include "test.h"
#include "ui/window.h"

namespace {
HWND make(DWORD more, int x, int w, int h) {
    const HWND window = CreateWindowExW(more, L"STATIC", L"", WS_POPUP, x, -30000, w, h, nullptr, nullptr, nullptr, nullptr);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    return window;
}
}  // namespace

TEST("the game's window is not the black one behind it, which is bigger") {
    using namespace ms::ui;
    const HWND game = make(0, -30000, 640, 360);
    CHECK(gameWindow() == game && !blackBehind(game));
    const HWND black = make(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, -30100, 860, 360);
    CHECK(gameWindow() == game && blackBehind(game) == black);
    const HWND overlay = make(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED, -30200, 1060, 360);   // of another program's mod
    const HWND beside = make(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, -28000, 1200, 360);   // not behind the game
    CHECK(gameWindow() == game && blackBehind(game) == black);
    ShowWindow(black, SW_HIDE);
    CHECK(!blackBehind(game));
    for (const HWND w : {overlay, beside, black, game}) DestroyWindow(w);
}

namespace {
// A mod that puts itself in front of whichever window of the program has the focus (Native Controls does).
WNDPROC g_behindMod;
int g_modSaw;
LRESULT CALLBACK mod(HWND window, UINT message, WPARAM w, LPARAM l) {
    if ((message >= WM_KEYFIRST && message <= WM_KEYLAST) || (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) || message == WM_INPUT) g_modSaw++;
    return CallWindowProcW(g_behindMod, window, message, w, l);
}
}  // namespace

TEST("a mod in front of the store's window gets neither its mouse nor its keys") {
    using namespace ms::ui;
    const HWND game = make(0, -30000, 640, 360);
    Window store;
    CHECK(store.open(game));
    const HWND window = FindWindowW(L"ModStoreWindow", nullptr);
    CHECK(window != nullptr);
    g_behindMod = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(mod)));
    g_modSaw = 0;
    PostMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), 0);
    PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    PostMessageW(window, WM_LBUTTONUP, 0, 0);
    PostMessageW(window, WM_RBUTTONDOWN, MK_RBUTTON, 0);
    PostMessageW(window, WM_RBUTTONUP, 0, 0);
    PostMessageW(window, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), 0);
    PostMessageW(window, WM_KEYDOWN, VK_DOWN, 1);
    Input in;
    store.pump(in);
    CHECK(in.wheel == 1 && in.pressed && in.released && in.back && in.move == Move::Down);
    CHECK(g_modSaw == 0);
    store.close();
    DestroyWindow(game);
}
