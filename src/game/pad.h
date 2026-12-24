#pragma once
#include "ui/ui.h"

namespace ms::pad {
void reset();                  // the store opened: what is held now doesn't count until it is let go
bool poll(ui::Input& input);   // adds what the controllers did since the last call; true when they did something
}
