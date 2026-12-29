---
name: test-plugin
description: Test zFastSaveLoad in the real game. Use before and after every change in src, before a release, for any claim about time, when a player reports something wrong after a load or a save, and to add a test for a bug. Covers quicktest (hidden copies of the game, compared by itself with the game alone) and tools\selftest.ps1 with the scripts of tests\.
---

# Testing the plugin

Two ways into the game, for different questions:

| Question | Use |
|---|---|
| Is the game after a load, and every file of a save, the same as without the plugin? | `quicktest check` |
| Does an option give the result of the original function, call by call (option = 3)? Does a long series hold? Are crash reports written? | the scripts of `tests\`, with `quicktest script <name>` |
| How long does a load take, and where does the time go? | the scripts `ab_*`, `bench`, `rank`, `profile`, one at a time, or `quicktest time` for a table |
| Anything in Gothic I, or in your own game with your own settings and a window to look at | `tools\selftest.ps1 -Script tests\<name>.txt` |

`quicktest` plays in copies that nobody sees or hears, and never touches the saves of the player. Prefer it. How to prepare a copy, the
options and the parts of the output are in `docs\QUICKTEST.md`; what each script is for is in `docs\TESTS.md`.

## What to run

```powershell
tools\quicktest\build.ps1    # once, and after a change in tools\quicktest
```

| Command | When |
|---|---|
| `tools\quicktest\test.ps1` | after a change in `tools\quicktest`. No game, some seconds, also in GitHub Actions |
| `quicktest check --quick` | after every change in `src\` |
| `quicktest script verify_all` | after a change to an option marked V in `docs\SETTINGS.md`: every such option against the original |
| `quicktest script background background_stress` | after a change to saving |
| `quicktest check damage clone-dies after-loads` | after a change to saving as well: a full disk, a clone that dies, a save right after a load |
| `quicktest check <scenario>...` | while you work on one thing. `quicktest check x` lists the names |
| `quicktest check`, then `quicktest script all` | before a release. Hours, so leave it alone with the computer |
| `quicktest check --again <scenario>` | compares the last failed run again without the game, for work on `Rules.cs` |
| `quicktest try <step>...` | plays steps without comparing anything, to find the right ones for a new scenario |
| `quicktest compare <a> <b>` | two folders of savegames or two dumps by hand |

`quicktest` is `tools\quicktest\bin\quicktest.exe`. It takes `build\zFastSaveLoad.dll`; `--plugin <file>` takes another one, whose `.map` has to lie next to
it. The build makes both.

Compare with a run without the change. `--plugin none` plays the game against itself and shows what is chance.

`tools\selftest.ps1` puts the plugin into the game of `$Archolos` in `tools\common.ps1` or of `$env:GOTHIC_DIR`, opens a window, and copies the
saves back afterwards. It refuses to start while any Gothic runs, also a hidden copy. Never start it without asking whoever sits at the computer.

## Reading a FAIL

Read [TRAPS.md](TRAPS.md) first, also after a `note`, a crash or a hang: it lists what the engine, GD3D11 and Archolos do without the plugin as well.

The line names the file with the whole verdict. For every difference: kind of object, field, how many, then examples with the value of the game
alone and the plugin's.

- **"as when it was saved, but a normal load changes it"**: nothing leaked from the play in between, but the engine does something that the
  plugin leaves out. Find out what it is for.
- **Without these words**: neither the value of the game alone nor the saved one. That is a bug.
- `EXTRA`, `MISSING`: an object that only one side has.
- "Chance" lists what differs between two games without the plugin as well. For scripts, quests and dialogs that counts name by name: one wrong
  variable is never chance.
- A crash leaves the report of the plugin, `tools\crash.py` reads it. A game that stands still leaves `hang.dmp`.

To find the option behind it, switch them off by halves: `quicktest check <scenario> --set FastKeepObjects=0 --set FastItemScripts=0`. Then compare that
one with the original: `--set FastItemScripts=3`.

**A rule in `Rules.cs` is the last resort.** It needs a reason that was measured or read in the machine code, as narrow as possible. `Every(...)` is for
what two games without the plugin do not agree on either. All other rules are only for a load that keeps the living world instead of building it
again, and hide nothing of any other load. Never excuse what a player can see or what a savegame holds: `NeverExcused` in `unit\Tests.cs` guards that.

## A new test

Every bug that was fixed gets one that fails without the fix.

- **A new option**: give it mode 3, and add it to `tests\verify_all.txt`. Add its number in the log to `Proofs` in `LoadLog.cs`, so that quicktest can tell whether
  it was at work.
- **A new scenario**: add a line to `Scenarios.cs`. `Before` leads to the moment of the save, `Play` is what happens before each load. A new step is an order in
  `quicklab\`, between two frames. Try the steps first: `quicktest try market "mess 5" save "wait 5" load "dump a"`.
- Run it against the plugin without the fix. It has to fail, and for the right reason. Then run it with the fix.

## Rules for every run

- **The plugin has to be in the game, and the option has to have worked.** `quicktest` checks the module, the switches and the numbers in the log. In a
  script look at them yourself: `fast=0` proves nothing.
- **A random scenario proves little when it passes.** Once you know the cause, add a step that hits it every time.
- **Times only from one series on one computer**, with nothing else running, no hidden copy either. Name the hardware.
- Several games at once are fine for everything else: at most five, with 4 GB of memory free. quicktest waits for that by itself.
- A copy shares its large files with the player's game (hard links). Never write to `Data` in a copy.
- Dumps, logs and savegames are private. They stay in `<copy>\.quicktest\results` and `results\`, never in the repository or an issue.
