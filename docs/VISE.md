# Mods made for VISE

VISE is another way of loading mods, with folders of its own beside the game. The store doesn't install VISE. For a player who
has it, mods made for it go [into its own folders](#a-player-who-has-vise-itself). For everybody else, ViceHook can run many of
them, so the store installs those for ViceHook. On 25 December 2026 that made 355 of the list's 412 mods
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

## A player who has VISE itself

When `vise_core.dll` is beside the program that runs the game, mods made for VISE go where the list says, and VISE runs them:

| In the list | Here |
|---|---|
| `{exe}/plugins/`, `{exe}/scripts/`, `{exe}/packages/` | the same folder of VISE |
| `{exe}/mods/` | the same; with ports such as Vodka that is `mods` itself |

- In `installed.json` a place in VISE's folders starts with `@vise/`. Updating, turning off, removing and undoing work there as
  they do in `mods`. Only a rule of the signed list can lead there, never a name inside a download, and only into those four
  folders: a mod that wants to be anywhere else beside the game, or to change VISE's settings, still isn't offered.
- Many of these mods are scripts and data without a plugin. Turning one off adds `.disabled` to all of its files.
- VISE's own plugins and script modules are never replaced or removed. Some mods bring copies; the player's stay.
- The page warns when the mod asks for a newer VISE (`vise-bundle.json` says which one is there), or when it has scripts and
  `plugins\vise-luau.asi` is missing.
- A mod that was installed for ViceHook before the player got VISE is offered as an update, which moves it over. The same goes
  for the other way round.
- When `vise_core.dll` is somewhere else, or on another drive than `mods`, these mods have to be installed by hand.

VISE brings a ViceHook of its own, and two of them in one game crash it or stop each other's mods. So with VISE:

- ViceHook isn't installed, updated or enabled, and neither is a mod that would bring it along or has one in its package. The
  page of such a mod says why. A mod that asks for both VISE and ViceHook is fine: VISE does the work of both;
- when both are there already, the Installed tab says so and offers to turn ViceHook off.

`guard` in `src/store/installer.cpp` makes sure of it, whichever button was pressed. All other mods work as always.

## Checked

127 of these mods were installed for ViceHook and 137 into VISE's folders, and removed again for real, with nothing left behind. That says the files are right. It
doesn't say that each mod works in the game.
