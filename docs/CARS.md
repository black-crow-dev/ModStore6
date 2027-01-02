# Add-on cars

Two mods can add new cars to the game, and both read the same kind of download:

| | With | Where a car goes |
|---|---|---|
| [s21carloader](https://github.com/Parricidium/s21carloader) | ViceHook, an older VISE, or neither | unpacked in `mods\`, as aVIary's list says |
| [Autoport](https://github.com/AlphaJack/autoport) | VISE 1.3.0 or newer | `autoport\cars\<id>.zip` beside the game, as it was downloaded |

The player doesn't choose. The store looks at the VISE that is there, and brings the right one along (`pack` in
`src/store/catalogue.cpp`, `src/store/cars.cpp`). VISE itself is never installed or updated for a car.

- Autoport has to be 0.0.3 or newer. Older ones turn off the game's check of its own files. While the lists have no newer one,
  every car goes through s21carloader.
- An Autoport that the player put in by hand is used as it is, whatever its version, and never replaced.
- Autoport comes from the [second list](MORE-MODS.md), so the question before installing says that nobody has reviewed it.
- Only one of the two is on, since both write the game's table of vehicles. When the first car goes to Autoport, the cars that
  s21carloader had are downloaded again for Autoport, and s21carloader is turned off. The question says so first.
- After VISE is updated to 1.3, or taken away, a car's page offers to set it up for the other one.
- Changing to ViceHook turns Autoport and its cars off, and changing back turns them on. In between, enabling one of those cars
  sets it up for s21carloader.

## What Autoport makes

At every start it writes the folders `packages\autoport`, `packages\autoport-2` and so on, a cache in `autoport\`, and rows in
`%LOCALAPPDATA%\VehicleForge\addons.tsv`, the list of VISE's menu. VISE loads those packages whether Autoport is there or not, so
the store deletes all of it when Autoport is turned off or removed. Cars that the player put into `autoport\cars` stay. A
package with that name that isn't Autoport's stays too.

When a car is removed, the store deletes what was unpacked from it. Autoport makes the rest anew at the next start.

Autoport reads any archive in `autoport\cars`, whatever its ending, except when the name begins with a dot. So a car that is
turned off is called `.<id>.zip.disabled`.

Both ways are experimental. `tests/cars_test.cpp` covers them without the game.
