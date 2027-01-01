# Mod Store

![Mod Store](images/cover.png)

Browse, install and manage mods inside the game, from the pause menu. One DLL for the `mods` folder of
your port, and it needs no other mod.

Tested in the game on **Vodka** and **TEQUILA** (classic and native). Vodka Continued, Larp, VIctory, Darner,
Suspect and [others](docs/PORTS.md) are supported, but need more tests: tell us how it goes on yours. On CNF 2.0 the store works,
but [support for mods is limited](docs/PORTS.md#cnf). As with any mod, make a copy of your `mods` folder and your saves first.

- **Discover, Categories, Search**: more than 450 mods from [aVIary](https://github.com/CrumbleCode/aVIary)'s list, with pictures,
  and some more [from GitHub](docs/MORE-MODS.md) that nobody has reviewed, marked as such
- **VISE and ViceHook stay current**: a new version straight from its author, also while the list doesn't have it yet
- **Install** with one button; the mods it needs come along
- **Installed**: update, disable, remove, or go back a version. Mods you put in by hand are
  listed too; the store only touches them if you ask it to
- **Doesn't slow the game down**: the store only exists while it is open. While you play, the mod uses about 0.1% of one
  processor core and 1 MB of memory
- Mouse, keyboard and controller; English and Portuguese, following Windows

| In the pause menu | A mod's page |
|---|---|
| ![The Mod Store row in the pause menu](images/pause-menu.jpg) | ![The page of a mod](images/mod-page.jpg) |

More pictures are in [images](images).

## VISE or ViceHook? You choose

Most mods need one of these two to run, and the two together can crash the game. Mod Store sorts that out for you:

- **Pick one, once.** If you have neither, the store asks with the first mod that needs one, and gets it for you.
- **Many mods run on both.** You aren't limited to those made for the one you picked. For the others, the store looks at the
  mod's files before installing and tells you what may not work.
- **Change with one button.** Your mods and their settings move along. If anything fails on the way, all goes back as it was.
- **Never both at once.** The store doesn't turn on one next to the other, and warns you if both were put in by hand.

How it works, and what was checked: [VISE and ViceHook](docs/VISE.md).

## Install it

1. Close the game.
2. Put `ModStore.dll` into the `mods` folder that already has your mods. For Vodka and TEQUILA it is the one
   beside the program; for the others, see [Ports](docs/PORTS.md#the-mods-folder).
3. Start the game and open the pause menu: "Mod Store" is the last row. While the pause menu is open, the End key opens it
   too (the gear at the top of the store changes it).

What you install, update, disable or remove takes effect when you restart the game. With ViceHook, its `.asi` mods and scripts
can also be applied without a restart: the store shows a button for it.

When there is a new version of the store, a button at the top offers it. It is never put in without your yes, unless you
[choose that](docs/UPDATES.md#for-players).

It only works with the Xbox Series build 1.0.2.1 of the game. On any other it does nothing. The mod contains no game files.

## Remove it

Remove the mods you don't want to keep first, in the store. Then close the game and delete `ModStore.dll` and the `ModStore`
folder. Mods that are still installed stay and go on working.

## When something goes wrong

`mods\ModStore\ModStore.log` says what the mod did, and `ModStore.previous.log` what it did the time before. If the game
doesn't start after installing a mod, add `.disabled` to the name of that mod's `.dll` or `.asi` file in `mods`.

Some browsers and antivirus programs warn about the download, because the file is new and has no paid signature. Get it only from
the [releases](https://github.com/black-crow-dev/ModStore6/releases) here, or from Mod Store's pages on gta6-mods.fr and
PortWatch. If yours says it is a virus, please open an issue with the name it gives.

If the store doesn't show up or something else goes wrong, open an issue with `ModStore.log` and the name of your port. The
store's version is next to its name.

## Build it

Visual Studio 2022 or its Build Tools, with the C++ workload:

```powershell
.\build.ps1
```

`build\modstore_preview.exe` shows the store in an ordinary window, without the game.

## What it does to the game

While you play, the mod only looks at its hotkey about 30 times a second. The store's window is made when you open the store
and gone when you close it. It is drawn by the processor in a window of its own, so the game's drawing, upscaling and frame
generation are not touched. The internet is used only while the store is open, or to finish a download you started.

## How it works

[The plan](docs/PLAN.md) · [The pause menu row](docs/PAUSE-ROW.md) · [Input](docs/INPUT.md) · [The store](docs/STORE.md) ·
[More mods](docs/MORE-MODS.md) · [Installing](docs/INSTALLING.md) · [Applying changes without a restart](docs/APPLYING.md) · [VISE and ViceHook](docs/VISE.md) · [Ports](docs/PORTS.md) · [Updates and releases](docs/UPDATES.md) ·
[Third-party notices](THIRD-PARTY.md)

## License

[MIT](LICENSE). Code from other projects is listed in the [third-party notices](THIRD-PARTY.md).
