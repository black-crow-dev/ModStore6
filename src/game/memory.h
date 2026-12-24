// Guarded reads of the game's memory. A bad address gives false, never a crash.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ms::memory {
// Asks Windows first, so an unmapped address raises no exception at all (Vodka logs every one, even a caught one).
bool copy(void* to, uintptr_t from, size_t size);
bool plausible(uint64_t pointer);   // could be an aligned address of this process

template <class T> bool read(uintptr_t from, T& to) { return copy(&to, from, sizeof to); }
}
