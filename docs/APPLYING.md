# Applying changes without a restart

The game's port loads the `.dll` files in the mods folder once, when it starts. Windows can't swap a loaded DLL safely, so a
new, updated or removed `.dll` waits for a restart.

`.asi` files and Lua scripts are different when the player has ViceHook. It loads them itself, as copies, and can unload them
all and load them again while the game runs. The store looks up ViceHook's functions (`pluginsReload`, `getPluginCount`,
`getPluginInfo`) while the game runs. Without ViceHook, or with one that lacks them, the store says to restart, as before.

## What can be applied

| Change | Restart |
|---|---|
| An `.asi`, `.lua` or `.luau` is new, changed, gone, disabled or enabled | no |
| A `.dll` directly in the mods folder is | yes |
| A `.dll` in a mod's own folder has changed | yes: Windows may keep the old one |
| Only data files changed | yes: nothing says when the game reads them |

A mod that is both waits for a restart.

## When it happens

The player presses the button in the store, and the store tells ViceHook when they are back in the game and no files are
being moved any more. What is in place at that moment is what gets loaded, also what was installed after the button.

The store sees that it is done because none of the copies from before is loaded any more. It then asks ViceHook what loaded.
A mod that did not goes on waiting for a restart, and `ModStore.log` has the error.

## Staying safe

- All `.asi` mods are loaded again, not just the changed one. What they were doing starts over. That is why it takes a
  button, and doesn't happen by itself after each install.
- If one of our hooks calls into an `.asi` mod, unloading it would crash the game. The button isn't offered then.
- A mod that leaves may put back the game's code as it found it, over our hook. Our hooks are checked afterwards, and put
  back.
