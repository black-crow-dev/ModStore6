// Mod Store's own icon for its row in the pause menu, as two textures of the game: plain and selected. The drawing is made
// here, in code, in the line width and the colours of the game's icons.
#pragma once
#include <cstdint>

namespace ms::icon {
constexpr uint64_t kSet = 0x4D6F6453746F7265;                    // the name of our set of textures: "ModStore"
constexpr uint32_t kTextures[2] = {0x4D535031, 0x4D535032};      // the names in it: plain, selected

bool install(uintptr_t gameBase);   // false: this game has no such functions
// Call on the game's own thread, while it builds the menu. Makes the textures the first time. False: use an icon of the game.
bool ready();
// `size` x `size` pixels, R G B A.
void draw(uint8_t* pixels, int size, bool selected);
}
