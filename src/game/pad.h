#pragma once
#include "ui/ui.h"

namespace ms::pad {
void reset();                  // the store opened: what is held now doesn't count until it is let go
// Adds what the controllers did since the last call; true when they did something. `keys`: the keyboard or a mouse button is
// in use. Vodka and Native Input turn keys into controller buttons for the game (Backspace is B, W is the stick), so what the
// controller seems to do then is the player typing.
bool poll(ui::Input& input, bool keys);
bool keysDown();               // any key or mouse button is held now
}
