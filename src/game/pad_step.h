// The step in which the game reads its four controllers, once a frame. Whatever gives them to it has done so when the step ends,
// and the game looks at the result right after. That holds for every port, also for one that has no GameInput at all.
#pragma once
#include <cstdint>
#include "game/input_block.h"

namespace ms::pad_step {
// `pass` gets what the controllers do together. It takes away the buttons the game must not see; true hides everything.
bool install(uintptr_t gameBase, bool (*pass)(input_block::Pad&));
uintptr_t giver(uintptr_t gameBase);   // the port's own code for reading a controller, where it has replaced the game's; else 0
}
