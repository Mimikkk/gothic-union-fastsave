# gothic-union-fastsave

A Union plugin, `zFastSaveLoad.dll`, that makes loading and saving faster in Gothic II: Night of the Raven 2.6, Archolos and Gothic I 1.08k_mod. It replaces slow
functions of the engine with ones that give the same result. The savegames stay the engine's own.

| Folder | What it is |
|---|---|
| `src\` | The plugin, C++20, 32-bit. Every file says at its top what it does. `Plugin.cpp` has the settings and the sessions, `Common.h` the list of options, `Engine.h` the two engines |
| `tests\` | Scripts for the test driver in `src\SelfTest.cpp` |
| `tools\` | `dev.ps1` builds and installs, `selftest.ps1` plays a script in your game, Python tools read crashes, profiles and savegames, `engine\` (Rust) looks into the engines |
| `tools\quicktest\` | Plays in hidden copies of the game and compares the plugin with the game alone. C#, and a C++ library for the game |
| `docs\` | Settings, tests, measurements, other plugins |
| `deps\` | Submodules `union-api` and `gothic-api` |

## Build

`tools\dev.ps1` builds the plugin **and installs it** into the game of `$Archolos` in `tools\common.ps1` or of `$env:GOTHIC_DIR`. Only to build, in a prompt of Visual Studio for
x86, as GitHub Actions does it:

```powershell
cmake -S . -B build -G Ninja -DENGINE=G2A -DCMAKE_BUILD_TYPE=Release     # Gothic II and Archolos
cmake --build build
cmake -S . -B build-g1 -G Ninja -DENGINE=G1 -DCMAKE_BUILD_TYPE=Release   # Gothic I
cmake --build build-g1
```

Build both before you are done with a change in `src\`.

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
