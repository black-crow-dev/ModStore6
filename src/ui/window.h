// The store's window: it lies over the game's and takes the keyboard and the mouse. It exists only while the store is open.
#pragma once
#include <windows.h>
#include "ui/canvas.h"
#include "ui/ui.h"

namespace ms::ui {
class Window {
public:
    // Over `game`, or an ordinary window of this size when there is no game (the preview).
    bool open(HWND game, int width = 0, int height = 0);
    void close();
    ~Window() { close(); }

    void pump(Input& input);        // the messages that waited; adds what the player did
    bool changed();                 // it was resized or covered: draw again
    bool closing() const { return m_closing; }
    bool shown() const { return m_shown; }
    void show(const Canvas& canvas);
    void pointer(bool visible);
    int width() const { return m_w; }
    int height() const { return m_h; }

private:
    static LRESULT CALLBACK handle(HWND, UINT, WPARAM, LPARAM);
    LRESULT on(UINT, WPARAM, LPARAM);
    void follow();

    HWND m_window = nullptr, m_game = nullptr, m_behind = nullptr;
    Input* m_input = nullptr;
    const Canvas* m_canvas = nullptr;
    int m_w = 0, m_h = 0;
    POINT m_pointer{-1, -1};
    bool m_changed = true, m_closing = false, m_shown = false, m_pointerVisible = true;
};
HWND gameWindow();             // the biggest window of this process that can have the focus
HWND blackBehind(HWND game);   // the ports' black window over the whole screen, when the picture has another shape. In front it would hide the game
}  // namespace ms::ui
