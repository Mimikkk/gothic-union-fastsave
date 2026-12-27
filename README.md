# gothic-union-fastsave

A Union plugin that makes *The Chronicles of Myrtana: Archolos*, *Gothic II: Night of the Raven* and *Gothic I* load and save faster. The save format does not change.

[![Loading without the plugin (left) and with it (right)](docs/demo.webp)](docs/demo.mp4)

Archolos on a laptop (i5-12500H), real time:

| | Without | With |
|---|---|---|
| Load from the menu | 10.0 s | 2.3 s |
| Reload (F12, or after dying) | 7.5 s | 1.6 s |
| Enter the sewers | 3.3 s | 0.9 s |
| Game stands still while saving | 0.7 - 1.0 s | 0.05 - 0.14 s |

Gothic I on the same laptop:

| | Without | With |
|---|---|---|
| Load from the menu | 1.2 s | 0.45 s |
| Reload (F9, or after dying) | 1.0 - 1.1 s | 0.25 s |
| Into the Free Mine / back | 0.8 / 1.4 s | 0.4 / 0.5 s |
| Game stands still while saving | 0.65 s | 0.03 - 0.05 s |

The save itself is written in the background. Instead of the loading screen the last picture stays, with a small ring in the corner. [All measurements](docs/MEASUREMENTS.md)

## Install

Close the game and unpack the package from the [latest release](https://github.com/Mimikkk/gothic-union-fastsave/releases/latest) into its folder. The file ends up at `System\Autorun\zFastSaveLoad.dll`. Delete it to uninstall.

| Game | Package | |
|---|---|---|
| Archolos | `-Gothic2-Archolos.zip` | Union is already part of the game |
| Gothic II: Night of the Raven 2.6 | `-Gothic2-Archolos.zip` | needs [Union](https://worldofplayers.ru/threads/40376/). Works, but the gain was not measured |
| Gothic I 1.08k_mod | `-Gothic1.zip` | needs Union. The same plugin, built for the other engine |

Also on [Nexus Mods](https://www.nexusmods.com/gothic2/mods/193).

## Before you trust it with a long game

- It was tested on one PC. 115 loads, saves and level changes in a row went without a crash, and the script variables of the game were the same with and without it (some differ between any two loads). Keep an older save in another slot anyway.
- In 2 of about 80 early test runs the game got stuck while closing. The cause is unknown.
- Island, Ulryk and Endgame were not tested.
- Gothic I: 170 loads, saves and level changes in a row without a crash. A save written with the plugin and one written without it had the same content (378,341 values, 10 of them different: the falling player and two clocks). Tested with one save at the start of the game, so late saves may take longer than in the table.
- Loads much slower than in the table? Look at the `renderer:` lines in the log. An old GD3D11 made reloads four times slower for [one player](https://github.com/Mimikkk/gothic-union-fastsave/issues/1).

## Settings and logs

Every option can be switched off in `System\Gothic.ini`, section `[ZFASTSAVELOAD]`: [list of settings](docs/SETTINGS.md).

`System\zFastSaveLoad\` has a log with the time of each step, `metrics.csv`, and a report after a crash.

## Build

You need Git and Visual Studio 2022 (or its Build Tools) with *Desktop development with C++*.

```powershell
git clone --recurse-submodules https://github.com/Mimikkk/gothic-union-fastsave.git
cd gothic-union-fastsave
powershell -ExecutionPolicy Bypass -File tools\dev.ps1
```

This builds the plugin and copies it into Archolos. Is Steam not in its default folder? Change `$Archolos` in `tools\common.ps1`. For Gothic I set `$env:GOTHIC_DIR` to its folder first.

More: [tests in the running game](docs/TESTS.md), [how it was planned](PROPOSAL.md), [a script that sets up other plugins](docs/OTHER-PLUGINS.md).
