# Installing and removing

A mod is downloaded from its author's own page. Its size and SHA-256 fingerprint must be the ones in the signed list, or it
isn't installed. (Only VISE and ViceHook can be [newer than the list](VISE.md#new-versions-straight-from-the-authors).) Then it is unpacked in `ModStore\staging`, and only when every file is ready are they moved into place.

- The mods it needs are installed first. The store says which ones before it starts.
- Changes apply when the game is restarted, or sooner [through ViceHook](APPLYING.md). Windows lets a loaded DLL be moved but not deleted, so old files go to
  `ModStore\trash`, which is emptied at the next start.
- Every change is written to `ModStore\journal.json` before it is made. If the game or the computer stops halfway, the next
  start puts everything back. While another program holds the store's own list, nothing is changed.
- Files the player put there are never replaced without asking, and a copy is kept in `ModStore\backup`.
- When mods is on another drive than the game, a file for VISE's folders can't just be moved there. It is copied to
  `ModStore\staging` beside the game first and moved from there, so a change is still made as a whole or not at all. The
  files it replaces go to `trash` and `backup` in that same folder.
- Settings the player changed are kept, both by an update and when a mod is removed.
- An `.exe` is only put in place when aVIary's list names it as a part of a reviewed mod, and the store never runs one: the mod does.
  The mod's page names it, also when it belongs to a mod that comes along, and asks for extra care.
  Mods for playing together with a program of their own stay out, since they are started from aVIary.
- `s21carloader` gets a small `s21carloader.ini` with the folder of the game, unless the player has written one.
  Add-on cars are marked as experimental, because that mod doesn't work on every port yet. With VISE 1.3 the store uses
  [Autoport](CARS.md) for them.
- Mods of one author can share a file that loads them (`.dll`, `.asi`). The one from the latest release is used for all, and it stays
  until the last of them is removed.
- Of two mods that change the same models (files of one name under `stream`) or pictures, only one shows. The store asks, and turns the
  other one off when the player wants the new one.
- Before a mod with cars is turned off or removed, the store says to sell or leave its cars and save first.
- A mod can't place other programs, write outside the mods folder (or [VISE's folders](VISE.md#a-player-who-has-vise-itself), for
  mods made for it), or touch the store itself.

`ModStore\installed.json` lists what the store installed. The rules that say which file goes where are those of aVIary.

## Checking it

`modstore_tests` covers all of this without the internet. `modstore_preview --mods <empty folder> --install 1/4` installs a
quarter of the list for real, removes it again, and reports anything left behind.

## The Installed tab

It lists what the store installed and, apart from that, the `.dll` and `.asi` files that were put in by hand. Disabling a mod
adds `.disabled` to the names of its `.dll` and `.asi` files, which is how Vodka and other managers do it too. With scripts, all
of its files get it. A file put in by hand can be disabled as well, after a question. The store does nothing else with it,
unless the player lets the store [take it over](#mods-that-were-put-in-by-hand).

## Updates

The store looks for updates when it is opened, never while you play. A number on the Installed tab says how many there are; they
can be installed one by one or all at once. Disabled mods aren't updated with the rest.

- An update that fails leaves the old version as it was.
- Settings the player changed stay. If any other file was changed, a copy of it goes to `ModStore\backup`.
- *Go back* installs the version before, as long as the list still has it. The version left behind isn't offered again.
- When an author changes a file after it was checked, that version isn't installed. The store then offers the version before it, if
  the list has one that is new enough for the mods that need it. That one is checked the same way.
- A mod that keeps one of its data files open can't be updated while the game runs. Disable it, restart, then update.

## Mods that were put in by hand

The store recognises many of them by their main file. Their page then says **Replace with** a version instead of Install, and
Installed has **Let the store manage it**. Both ask first, before anything is downloaded, and say which version is there when
the file tells.

- The store's files take the place of the old ones, which are kept in `ModStore\backup`.
- Settings stay: `.ini`, `.cfg`, `.conf` and `.toml` files, and what the list says an update must leave alone. Other files that
  the mod doesn't bring stay too.
- `.json` and `.xml` files are replaced, because many mods keep data in them that has to fit the version.

For some mods the list doesn't say which files they bring. The store finds out after the download, and asks then.
