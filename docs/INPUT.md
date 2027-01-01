# Input while the store is open

The store's window has the focus, so the keyboard and the mouse go to it. The port still reads the keys and the
controllers for the game, though, because the window belongs to the same program. So three things are held back while the store is open:

- the keys and controllers that the port hands to the game, found by the shape of its table of functions;
- the mouse buttons and hotkeys that the same module asks Windows for;
- the pause menu's own "accept", as a last guard.

A mod can also put itself in front of the window that has the focus, to hear of its mouse and keys (Native Input does, for any
window of the program). It takes the store's window for the game's then, and the wheel and the right button would work the pause
menu behind the store. So the store reads its own messages itself, without passing them on to whoever stands in front.

A mod can answer for the game's input in Vodka's place, with a copy of the same code (Native Input does). Every module in
the game's folder and the mods folders is therefore searched, not only `vodka.exe`. The classic versions of the other ports
whose source is public answer with the same table.

When no module has such a table, the store follows the object the game itself asks for its input. The readings it gives out have
the same functions in the same places, because the game calls them there. The store takes hold of the first one it sees.

Finding a table doesn't mean that the game uses it. JF PC Native Controls carries one, but doesn't know CNF, so there the game
goes on asking CNF. So when the game's own object comes from a module that isn't held back yet, the store follows that one too.

The native versions of TEQUILA and VIctory Bogdy have the table too, but give the game its controllers without it. They use the
table only when a mod has put its own function where the game keeps `GameInputCreate`. So the store puts one there while it is
open, which gives out the port's own object, and takes it back once no button is held any more. When a mod answers there
already, it is left alone.

Darner's native version, and Suspect's, which is made from it, have no GameInput at all: they write what the controllers do
straight into the game. When neither a table nor the game's own object is found, the store looks at the controllers where the
game has just read them (the call at `0xA1C281`, once a frame), and takes from there what the game must not see. The port is
told meanwhile that no window is in front, so it reads neither the keyboard nor the mouse. The same place would do for every
port, but where the other ways work, this one is left out.

Vodka also turns keys into controller buttons for the game: Backspace is B, W moves the stick. Native Input does the same with
the player's own bindings. The store reads the controller from the same place, so while a key or a mouse button is down, and a
quarter of a second after, it pays no attention to the controller. Otherwise typing would press its buttons.

Backspace takes a letter away in Search and goes back everywhere else.

A button that is still held when the store closes stays hidden from the game until it is let go. If the store stops
answering for two seconds, the game gets its input back.
