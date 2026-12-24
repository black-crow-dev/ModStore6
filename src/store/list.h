// The mod list as the store has it now: first the copy on disk, then the newest from the internet.
#pragma once
#include <memory>
#include <string>
#include "store/catalogue.h"

namespace ms::store::list {
struct State {
    std::shared_ptr<const Catalogue> mods;   // null until there is one
    bool loading = false;
    bool offline = false;                    // the newest couldn't be fetched; `mods` is the copy
    std::string problem;                     // for the log and the curious
    int change = 0;                          // goes up with every change
};
State now();
void open(void (*changed)());    // the store opened: read the copy, then ask for the newest if the copy was checked a while ago
void refresh();                  // ask now
void close();                    // frees the list
}
