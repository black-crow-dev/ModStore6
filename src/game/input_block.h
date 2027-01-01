// Keeps the keyboard, the mouse buttons and the controllers from the game while the store is open. The store still sees
// what the controllers do.
#pragma once
#include <cstdint>

namespace ms::input_block {
struct Pad { uint32_t buttons; float leftTrigger, rightTrigger, leftX, leftY, rightX, rightY; };   // as GameInput gives it
enum Button : uint32_t { Menu = 0x1, View = 0x2, A = 0x4, B = 0x8, X = 0x10, Y = 0x20, Up = 0x40, Down = 0x80, Left = 0x100, Right = 0x200, LB = 0x400, RB = 0x800 };

int install();              // once the game's window is up; how many sources of input were found. Again after 0: it looks again
bool follow(void* input);   // the other way in, from the game's own IGameInput: install() does this when it finds nothing, or:
bool elsewhere(void* input);   // that object is not of a module that is held back already, so what was found is not what the game asks
// For a port where the game is the program itself (TEQUILA's native version). It gives the game its controllers directly, and
// asks its own IGameInput only when somebody else has answered for it. `create` is where the game keeps GameInputCreate: while
// the store is open an answer of ours stands there, which gives out the port's object.
bool stepIn(uintptr_t* create);
// For a port without any GameInput: where the game itself reads its controllers. install() does this when nothing else is found.
bool atStep(uintptr_t gameBase);
void settle();              // now and then while the store is closed: takes that back once no button is held any more
void set(bool on);          // what is held when it goes off stays hidden from the game until it is let go
void heartbeat();           // while on, at least once a second: if the store hangs, the game gets its input back
bool lastPad(Pad& out);     // what the controllers really do, as last read by the game
bool onPlugin();             // what we call lies in an .asi mod, so that one must not be unloaded
int tablesIn(void* module); // for the tests: how many places in a module look like a source of input
}
