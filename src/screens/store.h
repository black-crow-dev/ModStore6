#pragma once
#include <windows.h>

namespace ms::ui { class Ui; }
namespace ms::store {
// Shows the store over `game` and returns when the player closes it. `tick` runs often, for as long as it is open.
void run(HWND game, void (*tick)() = nullptr, int width = 0, int height = 0);
void wake();                 // something changed on another thread: draw again

// One drawing of the store, wherever it is shown. False: the player closed it.
struct Screens;
Screens* makeScreens();
void freeScreens(Screens* screens);
bool draw(Screens& screens, ui::Ui& ui);
}
