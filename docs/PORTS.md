# Ports of the game

All ports known so far run the same Xbox build of the game, so the pause menu row and everything else the store does inside
the game is the same on each. They differ in how the game gets its input and where the mods folder is.

| Port | State |
|---|---|
| Vodka | tried in the game |
| Vodka Continued | made to work, **not tried in the game yet**. Its native version, which is off by default, loads no mods |
| Larp (LarpCity, larp-more-better, Bandaid, Anachronic), TEQUILA, Yotikz, LimberDev, Hyperport, VCRR, Flint-VI, VIvid, VDL-FSR, VIgilante, Omega | made to work, **not tried in the game yet** |
| VIctory, VIctory Bogdy, VIctory Suspect, ReVIve, Darner | made to work, **not tried in the game yet** |
| Jaxe, Palmline, Kelvaroq, Clancy, Coroq, MiamiVice, ctavi, delphinium | made to work, **not tried in the game yet** |
| Ports that load no mods, such as Vesper | can't work |
| PengVIn | can't work: it is for Linux, and so are its mods |

On a port that isn't in this table the store tries the same, and says in its log that it doesn't know it. If it works or
doesn't on yours, please open an issue with `ModStore.log`.

## What the store does differently

- **Marks.** The list says for each port whether a mod works. The store uses those of the port that runs it. LarpCity,
  larp-more-better, Bandaid and Anachronic have the same program name, so the marks of all count; when they disagree, the store
  says nothing. Vodka Continued goes by Vodka's marks too.
- **Input.** There are several ways to hold it back from the game, see [Input](INPUT.md).
- **`.asi` mods.** Larp loads these itself, also without ViceHook. ViceHook then leaves them alone, so a change to one that is
  loaded waits for a restart. A new one can still be [applied without a restart](APPLYING.md).
- **Native versions.** TEQUILA, VIctory Bogdy, Darner, Suspect and larp-more-better (since 0.9) can make a program of their own
  from the game. The game's addresses are the same, but its image is a little bigger. On most of them its controllers don't come
  through the [usual table](INPUT.md).
- **VISE next to a native version.** All but larp-more-better run it from the folder `native`. TEQUILA and Bogdy load VISE from
  beside `tequila.exe` or `bogdy.exe`, for both versions. Darner and Suspect load it from `native`, beside the game's program.
- **The pause menu.** Some ports add a row for their own settings after the game's. Ours comes after it.

## The mods folder

`ModStore.dll` manages the folder it is in. Put it into the one that has your mods already:

| Port | Folders it looks in |
|---|---|
| Vodka, TEQUILA, LimberDev, Hyperport, Flint-VI, VDL-FSR, Omega | `mods` beside the program |
| Vodka Continued | `mods` beside the program, or the folder that `LARP_MODS_DIR` names |
| Larp, Bandaid, VIvid | `mods` beside the program or beside its folder, or `%LOCALAPPDATA%\larp\mods` |
| VIctory Bogdy, Darner | `mods` beside `bogdy.exe` or `darner.exe`, or beside its folder, or in `%LOCALAPPDATA%` under `bogdy` or `darner` |
| Jaxe | `mods` beside the program's folder |
| VIctory | `%LOCALAPPDATA%\victory\mods` |
| VIctory Suspect | the one its launcher's Mods page shows: `%LOCALAPPDATA%\Suspect\mods`, or `mods` in the folder you chose. Before 3.0: `%LOCALAPPDATA%\VIctorySuspect\mods` |
| Coroq | `%LOCALAPPDATA%\Coroq\mods`; only `.dll` files, and only those that `COROQ_MODS` names (`all` for every one) |
| ReVIve | `mods` beside the program, or `%LOCALAPPDATA%\VictoryX\mods` |
| Kelvaroq | `%LOCALAPPDATA%\Kelvaroq\mods`; a new `.dll` has to be turned on in its Mods page |
| The others | `mods` beside the program or its folder, or in `%LOCALAPPDATA%` under the port's name |

A file name that is in more than one of them is usually loaded from the first. Keep all mods in one folder, because the store
doesn't see the others.

After a crash, some ports start in a safe mode, which loads no mods. The store is back at the next normal start.

What is known about these ports comes from aVIary's list and from reading the public source of some. None of their code (much of
it GPL-3.0) is used here.
