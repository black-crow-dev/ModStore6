# The pause menu row

Each time the pause menu opens, the game reads a layout (six rows and a hidden panel) and builds its widgets from it. Mod
Store copies the Settings row in that layout before it is read. The game then builds, places and animates the copy itself.

Once the widgets exist, the copy gets a text of its own (label `0x4D535452`), an icon the game already has, and none of the
"selected" look a copy may carry. Choosing the row opens the store, and the game never sees that press.

## Sharing the menu with other mods

Several mods add rows with the same functions of the game, so:

- a function that another mod already hooked is hooked on top of it, and its hook still runs;
- our row goes last, after the rows of other mods;
- its name ends in `~MS`, because two rows with one name light up together;
- our row is found by its label, never by its place;
- a mod may take out rows of the game (Remove Store does). Which row is selected is told from those that are left, known by
  their labels;
- it is given its text after the other mods are done, and the rows of others are never touched.

If any check fails, the pause menu stays as the game makes it, the log says why, and the hotkey still opens the store.
