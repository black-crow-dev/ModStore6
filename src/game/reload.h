// Applies changes without a restart, where that can be done: ViceHook, when the player has it, can unload its .asi mods and
// load them again. Nothing here is needed for the store to work. See docs/APPLYING.md.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ms::reload {
bool possible();      // ViceHook is there and can do it, and nothing of ours leans on a mod that would go
void ask();           // it happens when the player is back in the game: ViceHook does nothing while the game is paused
bool asked();         // and it hasn't happened yet
bool finished();      // to be called now and then while asked; true once, when it has happened

struct Plugin { std::string file; uint32_t error; };   // error 0: it is loaded
std::vector<Plugin> plugins();   // what ViceHook loaded last
}
