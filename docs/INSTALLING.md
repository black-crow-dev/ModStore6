# Installing and removing

A mod is downloaded from its author's own page. Its size and SHA-256 fingerprint must be the ones in the signed list, or it
isn't installed. Then it is unpacked in `ModStore\staging`, and only when every file is ready are they moved into place.

- The mods it needs are installed first. The store says which ones before it starts.
- Changes apply when the game is restarted, or sooner [through ViceHook](APPLYING.md). Windows lets a loaded DLL be moved but not deleted, so old files go to
  `ModStore\trash`, which is emptied at the next start.
- Every change is written to `ModStore\journal.json` before it is made. If the game or the computer stops halfway, the next
  start puts everything back.
- Files the player put there are never replaced without asking, and a copy is kept in `ModStore\backup`.
- Settings the player changed are kept, both by an update and when a mod is removed.
- A mod can't place programs or scripts, write outside the mods folder, or touch the store itself.

`ModStore\installed.json` lists what the store installed. The rules that say which file goes where are those of aVIary.

## Checking it

`modstore_tests` covers all of this without the internet. `modstore_preview --mods <empty folder> --install 1/4` installs a
quarter of the list for real, removes it again, and reports anything left behind.

## The Installed tab

It lists what the store installed and, apart from that, the `.dll` and `.asi` files that were put in by hand. Disabling a mod
adds `.disabled` to the names of its `.dll` and `.asi` files, which is how Vodka and other managers do it too. A file put in by
hand can be disabled as well, after a question; the store does nothing else with it.

## Updates

The store looks for updates when it is opened, never while you play. A number on the Installed tab says how many there are; they
can be installed one by one or all at once. Disabled mods aren't updated with the rest.

- An update that fails leaves the old version as it was.
- Settings the player changed stay. If any other file was changed, a copy of it goes to `ModStore\backup`.
- *Go back* installs the version before, as long as the list still has it. The version left behind isn't offered again.
- A mod that keeps one of its data files open can't be updated while the game runs. Disable it, restart, then update.
