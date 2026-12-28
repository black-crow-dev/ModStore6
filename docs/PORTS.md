# Ports of the game

All ports known so far run the same Xbox build of the game, so the pause menu row and everything else the store does inside
the game is the same on each. They differ in how the game gets its input and where the mods folder is.

| Port | State |
|---|---|
| Vodka | tried in the game |
| Larp (LarpCity, larp-more-better, Bandaid), TEQUILA, Yotikz, LimberDev, Hyperport, VCRR, Flint-VI, VIvid, VDL-FSR, VIgilante, Omega | made to work, **not tried in the game yet** |
| VIctory, VIctory Bogdy, VIctory Suspect, ReVIve, Darner | made to work, **not tried in the game yet** |
| Jaxe, Palmline, Kelvaroq, Clancy, MiamiVice, ctavi, delphinium | made to work, **not tried in the game yet** |
| Ports that load no mods, such as Vesper | can't work |

On a port that isn't in this table the store tries the same, and says in its log that it doesn't know it. If it works or
doesn't on yours, please open an issue with `ModStore.log`.

## What the store does differently

- **Marks.** The list says for each port whether a mod works. The store uses those of the port that runs it. LarpCity,
  larp-more-better and Bandaid have the same program name, so the marks of all three count; when they disagree, the store says
  nothing.
- **Input.** There are two ways to hold it back from the game, see [Input](INPUT.md).
- **`.asi` mods.** Larp loads these itself, also without ViceHook. ViceHook then leaves them alone, so a change to one that is
  loaded waits for a restart. A new one can still be [applied without a restart](APPLYING.md).
- **TEQUILA's native version.** It makes a program of its own from the game and runs it from the folder `native`. The game's
  addresses are the same, but its image is a little bigger, and its controllers don't come through the
  [usual table](INPUT.md). Mods and VISE stay beside `tequila.exe`, for both versions.
- **The pause menu.** Some ports add a row for their own settings after the game's. Ours comes after it.

## The mods folder

`ModStore.dll` manages the folder it is in. Put it into the one that has your mods already:

| Port | Folders it looks in |
|---|---|
| Vodka, TEQUILA, VIctory Bogdy, LimberDev, Hyperport, Flint-VI, VDL-FSR, Omega | `mods` beside the program |
| Larp, Bandaid, VIvid | `mods` beside the program or beside its folder, or `%LOCALAPPDATA%\larp\mods` |
| Jaxe | `mods` beside the program's folder |
| VIctory | `%LOCALAPPDATA%\victory\mods` |
| VIctory Suspect | the first two, or `%LOCALAPPDATA%\VIctorySuspect\mods` |
| ReVIve | `mods` beside the program, or `%LOCALAPPDATA%\VictoryX\mods` |
| Kelvaroq | `%LOCALAPPDATA%\Kelvaroq\mods`; a new `.dll` has to be turned on in its Mods page |
| The others | `mods` beside the program or its folder, or in `%LOCALAPPDATA%` under the port's name |

A file name that is in more than one of them is usually loaded from the first. Keep all mods in one folder, because the store
doesn't see the others.

After a crash, some ports start in a safe mode, which loads no mods. The store is back at the next normal start.

What is known about these ports comes from aVIary's list and from reading the public source of some. None of their code (much of
it GPL-3.0) is used here.
