# VISE and ViceHook

Most mods need one of two programs that run mods inside the game: VISE or ViceHook. Only one can be on, and each runs most of
what was made for the other. The store takes no side. It shows all mods, asks once, and lets the player change later.

## The choice

- A player who has neither is asked with the first mod that needs one. The question shows both side by side: which one the mod
  was made for, how many mods each runs, and how much there is to download. Neither is chosen beforehand.
- After that, every mod goes to the one they use. For a mod made for the other one the store says so in yellow, before
  installing, and offers to change instead.
- A mod that runs only on the other one says that, and its button makes the change.
- **Installed** says what the mods run on, with a button to change. It also says when both are on, when both are off, when mods
  are still set up for the other one, and when the game didn't load VISE.

VISE and ViceHook are the ones from aVIary's list, or [newer ones from their authors](#new-versions-straight-from-the-authors).
A VISE that the player put in by hand is used as it is, and never replaced.

## Changing

The new one is downloaded first and put in place turned off. Then everything happens in one step that is undone as a whole when
any of it fails, also after a power cut (`library::turn`):

1. the old one is turned off: its files get `.disabled` at the end;
2. what lies in the way of VISE beside the game, such as another `xinput1_4.dll`, becomes `xinput1_4.dll.aside`, and comes back
   when VISE is turned off or removed;
3. the mods move to where the new one looks for them, with their settings and what they wrote into their own folders. Settings
   that the player had put there by hand stay, unless those of the mod were changed too: then a copy is kept;
4. mods that run only on the old one, or bring a ViceHook of their own, are turned off. Changing back turns them on again.

Mods put in by hand stay where they are; the question names those that will stop. It all applies at the next start of the game.

| A mod made for | On ViceHook | On VISE |
|---|---|---|
| ViceHook, `{mods}/` | `mods\` | `plugins\` beside the game, except mods with a `.dll` that the game loads itself |
| ViceHook, `{mods}/scripts/` | `mods\scripts\` | not offered: these are written for ViceHook's own scripting |
| VISE | [the table below](#where-the-files-go) | where the list says |

The rule for ViceHook mods on VISE is aVIary's. Before it installs one, the store reads which functions the mod takes from
`ViceHook.dll` and compares them with those of the `ViceHook.dll` that VISE brings (`src/core/pe.cpp`). If some are missing, it
says how many and asks.

`preview --ways` checks all of this with real mods: it puts them in for ViceHook, changes to VISE, and compares every file with
the same mods put in for VISE right away; then it goes back.

# Mods made for VISE, on ViceHook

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

ViceHook 0.36 runs plugins made for VISE 0.9 to 1.1 (plugin interface 1.10). Older ones have interface 1.8, that of VISE 0.8,
and a plugin that asks for more doesn't start there. For scripts, ViceHook still offers what VISE 0.8 did. The page of a mod, and
the question before installing, say:

- that ViceHook runs it and parts may not work, for every mod made for VISE;
- in yellow, which VISE it asks for, when that is newer than what ViceHook offers. It can still be installed;
- that a ViceHook put in by hand is too old. The store reads the version from the file, and asks before it replaces it.

Once the list has ViceHook 0.36, a plugin that asks for VISE 0.9 or newer brings it along. The limits are in `viseOn` in
`src/store/catalogue.cpp`. Raise them when ViceHook catches up.

## What a mod really uses

The version says little: some mods ask for VISE 0.9 and use nothing that ViceHook lacks, others are the other way round. So the
store downloads the mod first and looks at its files, before it downloads anything else or puts a file in place:

- in scripts, which of VISE's functions are named, also through a local (`local ui = vise.gameui`). Comments don't count;
- in scripts and plugins, VISE's built-in natives (`VISE::_ADD_CASH`), and whether a plugin asks for VISE's own program.

If ViceHook lacks something, the store names it ("the phone", "money and the bank") and asks before going on. Otherwise it
installs the mod, and the page says that ViceHook has everything it uses. The answer is kept in `ModStore\cache`, so the page
shows it from then on.

It is a hint and not a promise. A mod can check first whether a function is there and do without it, or build a name while it
runs. The rules are in `src/store/vise_check.cpp`, made from ViceHook 0.36 and VISE 1.2. When ViceHook gets more: change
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
- When VISE came or went without the store, **Installed** offers to move the mods over.
- `mods` may be on another drive than the game. [Installing](INSTALLING.md) says how files get across.
- When `vise_core.dll` isn't beside the program, the store can't install these mods. That happens on ports whose native version
  runs from a folder of its own. The store says where VISE is, and **Fix** puts a copy of it beside the program, with its mods and
  settings. The old one stays, for the classic version. From then on the store looks after the copy beside the program that runs.
- **Fix** isn't there when the game has loaded that VISE after all, when `mods` has a ViceHook, or when something of the same name
  is beside the program already. Then the store says what to move.

VISE brings a ViceHook of its own, and two of them in one game crash it or stop each other's mods. So only a change from one to the
other turns ViceHook on where VISE is, or VISE where ViceHook is. `guard` in `src/store/installer.cpp` makes sure of it,
whichever button was pressed. A mod that brings its own `ViceHook.dll` isn't installed next to VISE.

## Checked

For 0.20.0, about 350 mods of the list, all but the largest, were installed for ViceHook, changed to VISE, compared with the same mods
installed for VISE right away, changed back and removed, with nothing left behind. That says the files are right. It doesn't
say that each mod works in the game.

## New versions straight from the authors

Both change often, and it takes some hours until a new version is in the list. So after the list, the store asks GitHub for the
latest release of these two, and offers the newer one of the two answers. It takes a few KB, only while the store is open.
All other mods come from the list alone.

| | Where | What has to fit |
|---|---|---|
| VISE | `letilav0/VISE` | `SHA256SUMS.txt`, signed by its author (minisign). Its key is in the store |
| ViceHook | `0x000NULL/vicehook` | `vicehook-bundle.json`, its file for mod managers, and the fingerprint GitHub gives. There is no signature |

- The store says that the version comes straight from its author and that aVIary hasn't checked it, and asks. Nothing is
  updated by itself.
- The files go where the list's rules for the version before say. If one of them isn't in the download, nothing is
  changed, and the store goes back to the list's version.
- Once the list has that version, or a newer one, the list counts. A version that the list has taken out isn't offered.
- Without an answer from GitHub, or when something doesn't fit, it is the list's version, as for any mod.

The code is in `src/store/official.cpp`.
