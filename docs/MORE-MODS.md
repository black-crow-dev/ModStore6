# The second list of mods

aVIary's list is reviewed by people, and comes first. Mods on GitHub that it doesn't have come from a second list, which a job
of this repository makes every hour. **Nobody reviews those**, and the store says so.

They are found with GitHub's own search (`tools/more/hub.py`) and in [awesome-gta6-mods](https://github.com/Zcc09/awesome-gta6-mods)
(MIT). GitHub has the address, size and SHA-256 of each download, but not where its files go. `tools/more/make.py` finds that out:

1. It leaves out what aVIary has or refused, copies and forks of those, online co-op, launchers and managers, things for other games
   or systems, adult content, and what is younger than 3 days or has fewer than 25 downloads (50 when the project has no source
   code). A pack with nothing but models and textures in it, such as clothes or a car, only needs 5: there is no program to worry
   about.
2. It reads the names of the files inside the ZIP, and the `.asi` in it, without downloading the rest. The program itself says
   whether it was made for VISE or for ViceHook.
3. `tools/more/places.py` tells from the names where the files go. In doubt the mod is left out: several downloads to choose
   from, an `.exe` that belongs to it, files of the game or a port, files it can't place, an installer that changes the game's
   files or downloads the rest.
   Models and textures in `mods/stream`, `mods/textures`, `mods/common` or `mods/platform` are for VISE. A car made for
   `s21carloader` asks for that one, which is in aVIary's list. With VISE 1.3 the store [uses Autoport](CARS.md) for it.
4. The result has the format of aVIary's list, and is signed with a key of its own. It is on the branch `list`, with
   `left-out.json`, which says why each mod isn't there, and `found.json`, all projects found so far.

Downloads and source code say little about whether a mod is safe. Nothing here looks for malware.

Tried on 223 mods that aVIary has too, the rules put every program and script where aVIary's do.

An author who wants their mod off the list, or in it, can open an issue.

To take a mod out, add its project or its owner to `tools/more/blocked.txt` and start the workflow by hand on the Actions page.
The store shows it no longer once it has fetched the new list. Copies that players already installed stay where they are.

## Checking it

`python tools/more/test.py` needs no internet. `python tools/more/make.py <folder>` makes the list for real, unsigned. It uses
the sign-in of the `gh` program. The first time takes about 6 minutes, because GitHub allows 30 searches a minute; later ones, which
only look for what changed lately, about 3.

## Once

1. Make the key outside any repository: `build\modstore_sign.exe new-key <key file>`. It isn't the key that signs releases:
   whoever has this one can change the list, but can't send an update of the store.
2. On GitHub, under Settings, Environments, make one named `list`. Allow only the branch `master` to use it, and add what is in
   the key file as its secret `MODSTORE_LIST_KEY`. Until then the job runs and publishes nothing.

GitHub turns scheduled jobs off when a repository has had no activity for 60 days. The store then keeps the last list; turn the
job on again on the Actions page.
