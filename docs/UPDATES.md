# Updates of the store itself

When the store opens, and at most once a day, it asks GitHub for the newest release. If that is newer, a button with its version
appears at the top. The player reads what is new and chooses **Update**; the new version is used from the next start of the game.

## For players

On the Settings page, or in `ModStore\settings.ini` under `[Updates]`:

- `Look=Off`: never look for a new version.
- `Alone=On`: put new versions in without asking. The question about an update has a switch for this too.

The version from before is kept as `ModStore\previous\ModStore.dll.old`. If the new one doesn't get as far as being ready in two
starts of the game, the third start puts the old one back, and the store is there again at the start after that. A new version
that Windows can't load at all can't do this: then rename the old file to `ModStore.dll` and move it into the mods folder.

## How it is kept safe

- `update.json` says which version is out, and has the size and SHA-256 of its `ModStore.dll`. It is signed (Ed25519). The store
  has the public half of the key and refuses a file that anyone else signed.
- The key is a secret of this repository, and only the job that signs and publishes gets it.
  **Whoever can push to `master` can send players an update**, so the account needs two-factor sign-in.
- The download has to be on this repository's release page, and be the exact file that was signed for.
- An older version is never put in.
- Only the address is asked for. Nothing about the player is sent.

## Making a release

`master` is what players have. Every merge into it that brings a new version is released by GitHub
(`.github/workflows/release.yml`): it builds, runs the tests, packs, signs and publishes. The stores see it within a day.

In the pull request, change the version in `src/core/version.h` and write `release-notes/<version>.en.txt` and `.pt.txt`. The
check of the pull request fails when the mod changes without that. A merge that changes only docs, pictures or tests releases
nothing.

GitHub doesn't have the game, so it can't check the addresses. After a change in `src/game`, run `.\build.ps1 -Game <game exe>`
yourself before the merge.

If a release fails, players get nothing. Fix the cause and run it again from the Actions page.

### Once

1. Build, then make the key in a folder outside any repository: `build\modstore_sign.exe new-key <key file>`.
2. Put the line it prints into `src/store/self_key.h`. While that is empty, the store never looks for updates.
3. Keep copies of the key file in safe places. **Whoever has it can send an update to every player. If it is lost, players have
   to install the next version by hand.**
4. On GitHub, under Settings, Environments, make one named `release`. Allow only the branch `master` to use it, and add what is
   in the key file as its secret `MODSTORE_SIGNING_KEY`. To look at each release before it goes out, make yourself a required
   reviewer there.

The releases have to be public, or the stores of the players can't see them.

### By hand

From the merged commit, `.\release.ps1 -Key <key file>` does the same on your own computer, and ends with the command that
publishes the release.
