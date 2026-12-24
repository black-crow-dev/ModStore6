# The store's pages

- **Discover** shows three featured mods, then the most downloaded, the new ones and those updated lately. The featured ones
  are taken from the fifteen most downloaded that have a picture, and change every day.
- **Categories** shows the categories of the list, and each opens its mods.
- A mod's page has its pictures, what it does, how to use it, what changed, and the facts: version, size, hotkeys, needs.

Mods marked 18+ are left off Discover. They are still in their category.

## Pictures

Pictures are fetched from the mod's own project, only when they come on screen. They are cut to size in the background and
kept in `ModStore\cache` (at most 250 MB, the oldest go first). Only the four addresses the list uses are allowed.

## The code

`src/screens` has one function for each page. A page draws itself from top to bottom and asks for each item whether it was
chosen; `src/ui` moves the focus and scrolls. Nothing is drawn while nothing changes.
