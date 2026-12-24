// Redirects a function of the game to one of ours. Other mods hook the same functions, so an existing jump is kept and
// called, and nothing is written unless the bytes there are still the ones that were looked at.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ms::hook {
enum class Result { Installed, Unexpected, Failed };   // Unexpected: neither the game's code nor another mod's jump (yet)

// `code`: the function's first bytes in the known build, at least 8. `whole`: how many of them are whole instructions (5 or
// more) that don't depend on their address; they run from a copy. `original` gets the way to call what was there before.
Result install(uintptr_t target, const uint8_t* code, size_t whole, void* detour, void** original);
}
