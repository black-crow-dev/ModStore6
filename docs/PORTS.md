# Ports of the game

All ports known so far run the same Xbox build of the game, so the pause menu row and everything else the store does inside
the game is the same on each. They differ in how the game gets its input and where the mods folder is.

**Tested** means that the store was used in the game there. **Supported** means that it is made to work, from the port's public
source or from what aVIary's list says, but it needs more tests: we haven't heard yet how it goes in the game.

| Port | Classic version | Native version |
|---|---|---|
| Vodka | **tested** | |
| TEQUILA | **tested** | **tested** |
| Vodka Continued | supported | supported (since its 1.1.4) |
| VIctory Bogdy, Darner, VIctory Suspect | supported | supported |
| larp-more-better | supported | supported (since its 0.9) |
| LarpCity, Bandaid, Anachronic | supported | |
| VIctory, ReVIve | supported | |
| Yotikz, LimberDev, Hyperport, VCRR, Flint-VI, VIvid, VDL-FSR, VIgilante, Omega | supported | |
| Jaxe, Palmline, Kelvaroq, Clancy, Coroq, MiamiVice, ctavi, delphinium | supported | |
| Ports that load no mods, such as Vesper | can't work | |
| CNF 2.0 | the store works, **support for mods is limited**: see [below](#cnf) | |
| PengVIn | can't work: it is for Linux, and so are its mods | |

An empty place means that we know of no such version. A native version makes a program of its own from the game; the port's
launcher or settings say which one you use.

On a port that isn't in this table the store tries the same, and says in its log that it doesn't know it. If it works or
doesn't on yours, please open an issue with `ModStore.log`. That goes for the supported ones too.

## What the store does differently

- **Marks.** The list says for each port whether a mod works. The store uses those of the port that runs it. LarpCity,
  larp-more-better, Bandaid and Anachronic have the same program name, so the marks of all count; when they disagree, the store
  says nothing. Vodka Continued goes by Vodka's marks too.
- **Input.** There are several ways to hold it back from the game, see [Input](INPUT.md).
- **`.asi` mods.** Larp loads these itself, also without ViceHook. ViceHook then leaves them alone, so a change to one that is
  loaded waits for a restart. A new one can still be [applied without a restart](APPLYING.md).
- **Native versions.** The game's addresses are the same, but its image is a little bigger. On most of them its controllers
  don't come through the [usual table](INPUT.md).
- **VISE next to a native version.** Most run it from the folder `native`. TEQUILA and Bogdy load VISE from
  beside `tequila.exe` or `bogdy.exe`, for both versions. Darner and Suspect load it from `native`, beside the game's program.
- **Vodka Continued's native version.** It runs the game as `larp.exe` from a folder in its cache, which is made anew now and then.
  Its mods and VISE stay beside `vodka-continued.exe`, so that folder counts, and the name is told by that program.
- **The pause menu.** Some ports add a row for their own settings after the game's. Ours comes after it.

## CNF

We tried CNF 2.0 on 2027-01-01. The store opens from the pause menu there, installs mods, and keeps keys and buttons to itself.
Support for mods is limited, though: with ViceHook and a few mods beside it, only ViceHook and its menu did anything in the
game. The store doesn't warn you when it installs one there, because the list says nothing about CNF yet.

VISE 1.3.0 is the first that says it supports CNF 2.0. We haven't tried it there. With older ones the game can stop when it saves.

CNF doesn't load mods by itself. Something else has to load the `.dll` files of the `mods` folder beside `cnf.exe`, and the
store doesn't bring that along.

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
