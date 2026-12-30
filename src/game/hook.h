// Takes over calls that the game makes, and one place inside a function. The start of a function is never changed: many mods
// look there to tell whether they know the game, and do nothing when it isn't what they expect. A hook that another mod has
// at the start of the same function goes on working, whichever of the two came first.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ms::hook {
enum class Result { Installed, Unexpected, Failed };   // Unexpected: not the game's code, nor a change that another mod made

// `at`: a call instruction (E8), which goes to `usual` in the known build. `original` gets where it went before.
Result call(uintptr_t at, uintptr_t usual, void* detour, void** original);
// The same for a jump (E9) that a function ends with.
Result lastJump(uintptr_t at, uintptr_t usual, void* detour, void** original);

// Before the 8 bytes at `at` run, `visit` gets what is in the register rdi. `code`: these bytes in the known build; they must
// be whole instructions that don't depend on their address, at a place where the stack is aligned to 16.
Result inside(uintptr_t at, const uint8_t (&code)[8], void (*visit)(void*));

// A function of the game that is only called: it starts as expected, or with another mod's jump.
bool callable(uintptr_t at, const uint8_t* code, size_t size);

// Where the jump at the start of a function leads, 0 when there is none.
uintptr_t leadsTo(uintptr_t at);

// ViceHook can unload .asi mods while the game runs.
bool inPlugin(const void* code);   // it is part of an .asi mod
bool onPlugin();                   // one of our hooks calls into one, so it must not go
void repair();                     // puts back a hook of ours that a mod wrote over when it left
}
