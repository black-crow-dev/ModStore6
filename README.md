# Mod Store

Browse, install and manage mods from the game's pause menu. One DLL for [Vodka](https://vodka.build)'s `mods` folder, and
it needs no other mod.

**Work in progress.** See [the plan](docs/PLAN.md) for what works so far.

## Try it

1. Close the game.
2. Put `ModStore.dll` into the `mods` folder beside `vodka.exe`.
3. Start the game and open the pause menu: "Mod Store" is the last row. The End key opens it too (change it in
   `mods\ModStore\settings.ini`).
4. `mods\ModStore\ModStore.log` says what the mod did.

To remove it, delete `ModStore.dll` and the `ModStore` folder.

It only works with the Xbox Series build 1.0.2.1 of the game. On any other it does nothing. The mod contains no game files.

## Build it

Visual Studio 2022 or its Build Tools, with the C++ workload:

```powershell
.\build.ps1
```

`build\modstore_preview.exe` shows the store in an ordinary window, without the game.

## What it does to the game

While you play, the mod only looks at its hotkey about 30 times a second. The store's window is made when you open the store
and gone when you close it. It is drawn by the processor in a window of its own, so the game's drawing, upscaling and frame
generation are not touched.
