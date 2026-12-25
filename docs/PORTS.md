# Ports of the game

The store was made on Vodka, which belongs to the Larp family. The other ports of that family run the same Xbox build of the
game and load mods the same way.

| Port | State |
|---|---|
| Vodka | tried in the game |
| LarpCity, larp-more-better (`larp.exe`, `larp-*.exe`) | made to work from what is known about them; **not tried in the game yet** |
| VIctory, Darner, Clancy, Jaxe and others | not supported; the store says so in its log |

## What the store does differently

- **Marks.** The list says for each port whether a mod works. The store uses those of the port that runs it. LarpCity and
  larp-more-better have the same program names, so the marks of both count; when they disagree, the store says nothing.
- **Input.** The Larp ports answer the game with the same table of functions as Vodka. It is also looked for in modules from
  the mods folders, which Larp can have outside its program's folder.
- **`.asi` mods.** Larp loads these itself, also without ViceHook. ViceHook then leaves them alone, so a change to one that is
  loaded waits for a restart. A new one can still be [applied without a restart](APPLYING.md).
- **The pause menu.** Some Larp builds add a row for their own settings after the game's. Ours comes after it.

## The mods folder

`ModStore.dll` manages the folder it is in. Larp looks for mods in three folders: `mods` beside the folder of `larp.exe`, `mods`
beside `larp.exe` itself, and `%LOCALAPPDATA%\larp\mods`. A file name that is in more than one of them is loaded from the
first. Keep all mods in one folder, because the store doesn't see the others.

After a crash, Larp may start in its safe mode, which loads no mods. The store is back at the next normal start.

What is known about larp-more-better comes from reading its public source. None of its code (GPL-3.0) is used here.
