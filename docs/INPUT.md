# Input while the store is open

The store's window has the focus, so the keyboard and the mouse go to it. Vodka still reads the keys and the controllers
for the game, though, because the window belongs to the same program. So three things are held back while the store is open:

- the keys and controllers that Vodka hands to the game, found by the shape of its table of functions;
- the mouse buttons and hotkeys that the same module asks Windows for;
- the pause menu's own "accept", as a last guard.

A mod can answer for the game's input in Vodka's place, with a copy of the same code (Native Input does). Every module in
the game's folder is therefore searched, not only `vodka.exe`.

A button that is still held when the store closes stays hidden from the game until it is let go. If the store stops
answering for two seconds, the game gets its input back.
