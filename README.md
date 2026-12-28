# gothic-union-fastsave

Faster loading and saving for *Gothic I*, *Gothic II: Night of the Raven* and *The Chronicles of Myrtana: Archolos*. A Union plugin; the save format does not change.

[![Loading without the plugin (left) and with it (right)](docs/demo.webp)](docs/demo.mp4)

| On one laptop (i5-12500H) | Archolos | Gothic I |
|---|---|---|
| Load from the menu | 10.0 → **2.3 s** | 1.2 → **0.45 s** |
| Reload, or after dying | 7.5 → **1.6 s** | 1.0 → **0.25 s** |
| Game stands still while saving | 0.7 - 1.0 → **0.05 - 0.14 s** | 0.65 → **0.03 - 0.05 s** |

- Saves are written in the background.
- A small ring in the corner instead of the loading screen.
- After dying, **space** loads the newest save. The arrows choose an older one.

Gothic II works too, but was not measured. [All measurements](docs/MEASUREMENTS.md)

## Install

Close the game and unpack the package from the [latest release](https://github.com/Mimikkk/gothic-union-fastsave/releases/latest) or [Nexus Mods](https://www.nexusmods.com/gothic2/mods/193) into its folder.

| Game | Package |
|---|---|
| Archolos | `-Gothic2-Archolos.zip` |
| Gothic II: Night of the Raven 2.6 with [Union](https://worldofplayers.ru/threads/40376/) | `-Gothic2-Archolos.zip` |
| Gothic I 1.08k_mod with Union | `-Gothic1.zip` |

To uninstall, delete `System\Autorun\zFastSaveLoad.dll`.

## Good to know

- Tested on one PC, with more than 100 loads, saves and level changes in a row in Archolos and in Gothic I. Keep an older save in another slot anyway.
- In 2 of about 80 early test runs the game got stuck while closing. The cause is unknown.
- Still slow? Look at the `renderer:` lines in the log. An old GD3D11 made reloads four times slower for [one player](https://github.com/Mimikkk/gothic-union-fastsave/issues/1).
- Each option can be switched off in `System\Gothic.ini`, section `[ZFASTSAVELOAD]`: [settings](docs/SETTINGS.md). Logs are in `System\zFastSaveLoad\`.

## Build

You need Visual Studio 2022 with *Desktop development with C++*.

```powershell
git clone --recurse-submodules https://github.com/Mimikkk/gothic-union-fastsave.git
cd gothic-union-fastsave
powershell -ExecutionPolicy Bypass -File tools\dev.ps1
```

This builds the plugin and copies it into Archolos (`$Archolos` in `tools\common.ps1`). For another game set `$env:GOTHIC_DIR` to its folder.

More: [tests](docs/TESTS.md), [plan](PROPOSAL.md), [other plugins](docs/OTHER-PLUGINS.md).
