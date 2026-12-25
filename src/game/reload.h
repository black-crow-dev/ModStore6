// Applies changes without a restart, where that can be done: ViceHook, when the player has it, can unload its .asi mods and
// load them again. Nothing here is needed for the store to work. See docs/APPLYING.md.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ms::reload {
bool possible();      // ViceHook is there and can do it, and nothing of ours leans on a mod that would go
void ask();           // the player wants it; it begins with start(), back in the game
bool asked();         // and it hasn't happened yet
bool start();         // tells ViceHook; false when that can't be done any more, and then it is no longer asked for
bool started();
bool finished();      // to be called now and then once started; true once, when it has happened

struct Plugin { std::string file; uint32_t error; };   // error 0: it is loaded
std::vector<Plugin> plugins();   // what ViceHook loaded last
}
