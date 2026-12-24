// The "Mod Store" row in the game's pause menu. It is a copy of the Settings row that the game itself builds, places and
// animates, so it looks and moves like the others. See docs/PAUSE-ROW.md.
#pragma once
#include <cstdint>

namespace ms::pause_row {
enum class State { Waiting, Ready, Off };

// Call until it isn't Waiting. `pressed` runs on a thread of the game each time the row is chosen; it must return at once.
State install(uintptr_t gameBase, void (*pressed)());
void holdAccept(bool on);   // while the store is open, no press reaches the menu behind it
}
