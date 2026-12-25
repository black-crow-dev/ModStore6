# Mods made for VISE

VISE is another way of loading mods, with folders of its own beside the game. The store doesn't install VISE. ViceHook can
run many mods made for it, so the store installs those for ViceHook. On 25 December 2026 that made 355 of the list's 412 mods
installable, up from 215.

## Where the files go

| In the list | Here |
|---|---|
| `{exe}/plugins/` | `mods\` |
| `{exe}/scripts/` | `mods\scripts\` |
| `{exe}/packages/` | `mods\packages\` |

A mod isn't offered when it puts anything elsewhere beside the game, brings a program, changes VISE's settings, or puts a
`.dll` directly in VISE's plugins folder. In `mods`, the game would load such a `.dll` by itself.

## What they need

- **ViceHook 0.13.0 or newer**, which loads VISE's plugins. It runs at most 16 of them; the store warns above that.
- For scripts, **ViceLuau.asi**, a part of ViceHook that aVIary's list doesn't install, and **the script modules that come
  with VISE**. The store makes entries for these two from what the signed list says about ViceHook and VISE: the same
  downloads and fingerprints, but only those files. They aren't shown in Discover or Search.

## Versions

ViceHook 0.31 offers what VISE 0.8 did (its plugin interface 1.8). The page of a mod, and the question before installing, say:

- that ViceHook runs it and parts may not work, for every mod made for VISE;
- in yellow, which VISE it asks for, when that is 0.9 or newer. It can still be installed;
- that a ViceHook put in by hand is too old. The store reads the version from the file, and asks before it replaces it.

The limit is `wantsNewerVise` in `src/store/catalogue.cpp`. Raise it when ViceHook catches up.

## What a mod really uses

The version says little: some mods ask for VISE 0.9 and use nothing that ViceHook lacks, others are the other way round. So the
store downloads the mod first and looks at its files, before it downloads anything else or puts a file in place:

- in scripts, which of VISE's functions are named, also through a local (`local ui = vise.gameui`). Comments don't count;
- in scripts and plugins, VISE's built-in natives (`VISE::_ADD_CASH`), and whether a plugin asks for VISE's own program.

If ViceHook lacks something, the store names it ("the phone", "money and the bank") and asks before going on. Otherwise it
installs the mod, and the page says that ViceHook has everything it uses. The answer is kept in `ModStore\cache`, so the page
shows it from then on.

It is a hint and not a promise. A mod can check first whether a function is there and do without it, or build a name while it
runs. The rules are in `src/store/vise_check.cpp`, made from ViceHook 0.31 and VISE 0.9.10. When ViceHook gets more: change
them, `kComparedWith` and `kRules`. Until then the question says that the player's ViceHook is newer than the comparison.

## A newer ViceHook

When a mod runs on ViceHook and the list has a newer one than the player's, the question before installing has a switch to
update it too. It is on for mods made for VISE. One that was put in by hand is replaced only with that yes, and a copy is kept.

When `vise_core.dll` is beside the game, the player has VISE itself. These mods aren't installed then.

## Checked

127 of these mods were installed and removed again for real, with nothing left behind. That says the files are right. It
doesn't say that each mod works in the game.
