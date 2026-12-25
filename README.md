# Mod Store

![Mod Store](images/cover.png)

Browse, install and manage mods from the game's pause menu. One DLL for the `mods` folder of
[Vodka](https://vodka.build) or [another port](docs/PORTS.md), and it needs no other mod.

**An early version.** So far it has been tried in the game on Vodka only, and not by many people: make a copy of your `mods`
folder and your saves first.

- **Discover, Categories, Search**: about 350 mods from [aVIary](https://github.com/CrumbleCode/aVIary)'s list, with pictures
- **Install** with one button; the mods it needs come along
- **Installed**: update, disable, remove, or go back a version. Mods you put in by hand are listed too, and left alone
- Mouse, keyboard and controller; English and Portuguese, following Windows

| In the pause menu | A mod's page |
|---|---|
| ![The Mod Store row in the pause menu](images/pause-menu.jpg) | ![The page of a mod](images/mod-page.jpg) |

More pictures are in [images](images).

## Install it

1. Close the game.
2. Put `ModStore.dll` into the `mods` folder that already has your mods. For Vodka it is the one beside `vodka.exe`; for the
   others, see [Ports](docs/PORTS.md#the-mods-folder).
3. Start the game and open the pause menu: "Mod Store" is the last row. While the pause menu is open, the End key opens it
   too (change it in `mods\ModStore\settings.ini`).

What you install, update, disable or remove takes effect when you restart the game. With ViceHook, its `.asi` mods and scripts
can also be applied without a restart: the store shows a button for it.

Many mods need VISE or ViceHook, which run them inside the game. If you have neither, the store asks which one you want with the
first mod that needs one, and gets it for you. You can change between them later in **Installed**, and your mods go along. See
[VISE and ViceHook](docs/VISE.md).

It only works with the Xbox Series build 1.0.2.1 of the game. On any other it does nothing. The mod contains no game files.

## Remove it

Remove the mods you don't want to keep first, in the store. Then close the game and delete `ModStore.dll` and the `ModStore`
folder. Mods that are still installed stay and go on working.

## When something goes wrong

`mods\ModStore\ModStore.log` says what the mod did, and `ModStore.previous.log` what it did the time before. If the game
doesn't start after installing a mod, add `.disabled` to the name of that mod's `.dll` or `.asi` file in `mods`.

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
[Installing](docs/INSTALLING.md) · [Applying changes without a restart](docs/APPLYING.md) · [VISE and ViceHook](docs/VISE.md) · [Ports](docs/PORTS.md) · [Updates and releases](docs/UPDATES.md) ·
[Third-party notices](THIRD-PARTY.md)

## License

[MIT](LICENSE). Code from other projects is listed in the [third-party notices](THIRD-PARTY.md).
