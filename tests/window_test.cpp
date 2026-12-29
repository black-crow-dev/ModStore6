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
