// Finds the game in this process and reads the little of its state the mod needs. Only one build of the game is known
// (Xbox Series 1.0.2.1); on any other the mod changes nothing.
#pragma once
#include <cstdint>

namespace ms::game {
uintptr_t find();     // where the game's image is now, 0 when it isn't mapped
bool attach();        // looks for the game's image once; false when it isn't mapped yet
uintptr_t base();     // 0 until attach() worked
void* input();        // the object the game asks for its input (IGameInput), nullptr while it has none
uintptr_t* inputCreate();   // where the game keeps the way to such an object, when the game is the program itself; else nullptr
bool pauseMenuOpen();
}
