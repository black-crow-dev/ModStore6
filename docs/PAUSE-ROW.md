# The pause menu row

Each time the pause menu opens, the game reads a layout (six rows and a hidden panel) and builds its widgets from it. Mod
Store copies the Settings row in that layout before it is read. The game then builds, places and animates the copy itself.

Once the widgets exist, the copy gets a text and an icon of its own (label `0x4D535452`), and none of the "selected" look a
copy may carry. Choosing the row opens the store, and the game never sees that press.

## The icon

`src/game/icon.cpp` draws it, as an outline for the plain row and filled for the selected one, in the size and the colours of
the game's icons. The first time the menu opens, the game is asked to make a set of two textures from it, named `ModStore`,
and the row's icon then names that set in place of the menu's own. The set stays until the game closes; at 64 x 64 it takes about 32 KB.
Nothing in the game's code is changed for it, and the icons of other rows stay as they are.

If the functions it needs aren't there, or the game refuses, the row shows the icon that the game has for its Store.

## Sharing the menu with other mods

Many mods add rows, take rows out or show texts of their own with the same functions of the game. Most of them read the first
bytes of a function to tell whether they know the game, and do nothing when those bytes changed. So Mod Store changes no
function's start. It changes six places instead (`src/game/hook.h`):

| Where | What for |
|---|---|
| `0x4062643`, inside the reader of layouts | adding the row |
| `0x57E575D`, the only call to the attach function | naming the row once its widget exists |
| `0x22BEDEA`, the only call to the input router | keeping the press that closed the store from the menu |
| `0x22BF15E`, the jump at the end of the function through which the router runs its actions | the press on the row |
| `0xC3F5FB`, `0x375D28C`, the two calls to the text lookup | the row's text |

On a port that has no GameInput there is a seventh, `0xA1C281`, see [Input](INPUT.md).

What follows from that:

- it doesn't matter which mod starts first, and a hook of another mod at the start of these functions always runs;
- the row is added after the rows of other mods, and goes last;
- the menu is known by the names of the game's rows, so a mod may put its own between them or take some out. Only when no
  name is known does the list need its usual shape;
- its name ends in `~MS`, because two rows with one name light up together;
- our row is found by its label, never by its place;
- whether our row is selected is asked of the game (`0xC80C60`, only called), and about our row alone. Up to 1.0.0 it was told
  from the look of the game's rows, so one that another mod left lit made our row open Settings;
- the press on it is taken after the router's start, where VISE and ViceHook hold the menu back. While a mod shows its own
  page over the menu, a click where our row lies under it does nothing, as on the other rows;
- it is given its text after the other mods are done with that step, and the rows of others are never touched.

A test loads the player's own game file and checks that these six places are all that changed, and that the first 48 bytes
of every function used stay as they were.

If any check fails, the pause menu stays as the game makes it, the log says why, and the hotkey still opens the store.
