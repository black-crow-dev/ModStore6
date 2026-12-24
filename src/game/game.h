// Finds the game in this process and reads the little of its state the mod needs. Only one build of the game is known
// (Xbox Series 1.0.2.1); on any other the mod changes nothing.
#pragma once
#include <cstdint>

namespace ms::game {
bool attach();        // looks for the game's image once; false when it isn't mapped yet
uintptr_t base();     // 0 until attach() worked
bool pauseMenuOpen();
}
