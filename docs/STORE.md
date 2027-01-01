# The store's pages

- **Discover** shows three featured mods, then the most downloaded, the new ones and those updated lately. The featured ones
  are taken from the fifteen most downloaded that have a picture, and change every day.
- **Categories** shows the categories of the list, and each opens its mods.
- **Search** looks for all the words in the names, authors, summaries and descriptions, whatever the case or accents. Mods
  with the word in their name come first. Four buttons under
  the field open the categories, the order, what the mods were made for (ViceHook, VISE, or neither) and the filters; they turn pink when they narrow the list, and **Clear** undoes it.
  Ctrl+A selects what was typed, to replace or delete it.
  With a controller, A on the search box opens keys on the screen. X or Ctrl+F opens Search from anywhere.
- A mod's page has its pictures, what it does, how to use it, what changed, and the facts: version, size, hotkeys, needs.
- **Settings**, the gear at the top, has what a player chooses once: whether to show mods nobody has reviewed, hide those
  marked 18+, the language, the key that opens the store, its updates, and the pictures it keeps. All of it is in
  `ModStore\settings.ini`.

Mods marked 18+ are left off Discover. They are still in their category, unless Settings hides them.

Mods from [the second list](MORE-MODS.md), which nobody has reviewed, are hidden until the player
asks for them: in Settings, at the end of Discover, or in Search, which says how many it left out. Installed ones stay in
Installed and get their updates either way. In the lists they are marked **Not reviewed**. In Discover they are only on the last
shelf, the store asks before it installs one, and a filter in Search hides them.

## Pictures

Pictures are fetched from the mod's own project, only when they come on screen. They are cut to size in the background and
kept in `ModStore\cache` (at most 250 MB, the oldest go first). Only the four addresses the list uses are allowed.

## The code

`src/screens` has one function for each page. A page draws itself from top to bottom and asks for each item whether it was
chosen; `src/ui` moves the focus and scrolls. Nothing is drawn while nothing changes.

The signs of the categories are thin lines drawn by the store (`src/ui/icons.h`). The one that is chosen lights up like a neon
tube. None of them comes from the game.
