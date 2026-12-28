# Plan

Small parts, each its own pull request on top of the one before. This is how
the store got to 1.0.0. It was tested in the game on Vodka and on TEQUILA's classic version.

| Stage | Part | What it adds |
|---|---|---|
| 1. In the game | 1 | The mod loads, finds the game and writes a log |
| | 2 | A "Mod Store" row in the pause menu, and a hotkey |
| | 3 | An empty screen that takes the input while it is open |
| 2. The store | 4 | The list of mods, checked and kept for offline use |
| | 5 | The store's design: Discover, Categories, details, pictures |
| | 6 | Search, sorting and filters |
| 3. Managing mods | 7 | Install and remove |
| | 8 | Installed: turn mods on and off, see the ones added by hand |
| | 9 | Updates |
| | 10 | Languages, messages and the last checks |
| 4. After the first test | 11 | Typing no longer presses the controller's buttons |
| | 12 | Changes to `.asi` mods without restarting, through ViceHook |
| | 13 | Mods made for VISE, run by ViceHook, with a warning about versions |
| | 14 | The other ports of the Larp family |
| | 15 | Updates of the store itself |
| | 16 | Simpler filters, and signs of its own for the categories |
| | 17 | Taking over mods that were put in by hand |
| | 18 | Lighter signs for the categories |
| | 19 | A look at what each VISE mod uses, and a newer ViceHook in the same question |
| | 20 | The other ports of the game |
| 5. After the first release | 21 | Sharing the pause menu with other mods that add rows |
| | 22 | The choice between VISE and ViceHook, and changing later |
| | 23 | Releases made by GitHub |
| | 24 | The native versions of the ports |
| | 25 | The store's version next to its name |

## Not in it

- Mods with an installer of their own, or with files outside the `mods` folder and [VISE's folders](VISE.md)
- Online co-op mods
- A list of our own for mod authors, ratings and comments
- Changes to `.dll` mods without restarting the game
