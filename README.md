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
