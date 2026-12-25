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

When `vise_core.dll` is beside the game, the player has VISE itself. These mods aren't installed then.

## Checked

127 of these mods were installed and removed again for real, with nothing left behind. That says the files are right. It
doesn't say that each mod works in the game.
