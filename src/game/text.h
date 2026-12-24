// A text of ours in the game's own labels. A label holds a hash, and the game asks its text tables for the words; a hash of
// ours is answered before the tables are asked.
#pragma once
#include <cstdint>
#include "game/hook.h"

namespace ms::text {
constexpr uint32_t kRow = 0x4D535452;   // the label of the pause menu's row
hook::Result install(uintptr_t gameBase);
void setRow(const char* utf8);
}
