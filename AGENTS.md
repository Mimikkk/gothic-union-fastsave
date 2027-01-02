# gothic-union-fastsave

A Union plugin, `zFastSaveLoad.dll`, that makes loading and saving faster in Gothic II: Night of the Raven 2.6, Archolos and Gothic I 1.08k_mod. It replaces slow
functions of the engine with ones that give the same result. The savegames stay the engine's own.

| Folder | What it is |
|---|---|
| `src\` | The plugin, C++20, 32-bit. Every file says at its top what it does. `Plugin.cpp` has the settings and the sessions, `Common.h` the list of options, `Engine.h` the two engines |
| `tests\` | Scripts for the test driver in `src\SelfTest.cpp`, for `cargo xtask play` and `quicktest`. `*.cpp`: tests without the game |
| `menu\menu.toml` | The menu of Union. `cargo xtask menu` makes the `.d` files, never change these by hand |
| `docs\` | Settings, tests, measurements, other plugins |
| `deps\` | Submodules `union-api` and `gothic-api` |

## How the code works

- **Every change of the engine is an option** in `[ZFASTSAVELOAD]` of `Gothic.ini`, with a key, a letter in the log and a row in `docs\SETTINGS.md`: 0 off, 1 on, 2 every other load, 3 on and
  compared with the original. A difference goes to the log with `!!!` and counts as `BAD=`.
- **The same result as the original function**, read from its machine code, also where the original is odd. With an option at 0 the original runs.
- **One source for both engines.** `ENG(a, b)` takes the address or the field of Gothic II or Gothic I. What only one of them has says so in `OptSupported`.
- **The save format does not change.** A save loads without the plugin, and the other way round.
- `SaveWhilePlaying` writes in a clone of the process: one thread, no window, no graphics. Code that runs while a save is written asks `InClone()`.
- Player texts are in English and Polish.

## Skills

- `.claude\skills\test-plugin\SKILL.md`: which test to run after a change, how to read a failure, how to add a test. Read it before you start the game.

## Tools

They are commands of [gothic-union-root](https://github.com/Mimikkk/gothic-union-root), also in this folder alone:

| Command | |
|---|---|
| `cargo xtask build`, `check`, `lint` | both engines, the tests without the game, style and warnings |
| `cargo xtask play tests\defaults.txt --game archolos` | a script in hidden test copies of a game |
| `cargo xtask quicktest` | the game with the plugin against the game alone, see `docs\QUICKTEST.md` |
| `cargo xtask crash newest` | the last crash report with names |
| `cargo xtask profile`, `rank` | where the time goes |
| `cargo xtask engine`, `dis` | the counterpart of an address in the other engine, machine code |
| `cargo xtask saves` | compares savegames |

## Rules

They are the same for all plugins and stand in [gothic-union-root](https://github.com/Mimikkk/gothic-union-root): `AGENTS.md`, `.claude\rules\` (languages of the players, renderers, Rust, C++, tests) and
`.claude\skills\`. Work there when you can, this repository is its `addons\gothic-union-fastsave`. The most important ones:

- Every text for players in **Polish and English**, in the same commit.
- It has to work with **GD3D11 of SaiyansKing** (the default of Archolos) and with **DXVK**.
- Only Rust, C++ and HLSL. What a script would do is a command of `cargo xtask`, which also works in this folder alone.
- `cargo xtask lint`, `build --strict` (every engine) and `check` before a commit. The game only in test copies, `cargo xtask play`.
