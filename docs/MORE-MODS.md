# The second list of mods

aVIary's list is reviewed by people, and comes first. Mods on GitHub that it doesn't have come from a second list, which a job
of this repository makes every hour. **Nobody reviews those**, and the store says so.

They are found through [awesome-gta6-mods](https://github.com/Zcc09/awesome-gta6-mods) (MIT), which has the address, size and
SHA-256 of each download but not where its files go. `tools/more/make.py` finds that out:

1. It leaves out what aVIary has, what aVIary refused, online co-op, and what fewer than 50 people have downloaded.
2. It reads the names of the files inside the ZIP, and the `.asi` in it, without downloading the rest. The program itself says
   whether it was made for VISE or for ViceHook.
3. `tools/more/places.py` tells from the names where the files go. In doubt the mod is left out: several downloads to choose
   from, an `.exe` that belongs to it, files of VISE, ViceHook, the game or a port, files it can't place.
4. The result has the format of aVIary's list, and is signed with a key of its own. It is on the branch `list`, with
   `left-out.json`, which says why each mod isn't there.

Tried on 209 mods that aVIary has too, the rules put every program and script where aVIary's do.

An author who wants their mod off the list, or in it, can open an issue.

## Checking it

`python tools/more/test.py` needs no internet. `python tools/more/make.py <folder>` makes the list for real, unsigned, in about
20 seconds.

## Once

1. Make the key outside any repository: `build\modstore_sign.exe new-key <key file>`. It isn't the key that signs releases:
   whoever has this one can change the list, but can't send an update of the store.
2. On GitHub, under Settings, Environments, make one named `list`. Allow only the branch `master` to use it, and add what is in
   the key file as its secret `MODSTORE_LIST_KEY`. Until then the job runs and publishes nothing.

GitHub turns scheduled jobs off when a repository has had no activity for 60 days. The store then keeps the last list; turn the
job on again on the Actions page.
