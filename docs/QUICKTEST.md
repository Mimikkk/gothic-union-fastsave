# quicktest: does the plugin load and save the same game?

`cargo xtask quicktest` plays in copies of Gothic II and Archolos that nobody sees or hears. It compares the plugin with the game alone, by itself:
every field of the savegames, and the whole state of the game after a load. Your own game and your saves are only read, once, for the copy.

It tests the `zFastSaveLoad.dll` that players get. Gothic I is not supported, use [`cargo xtask play`](TESTS.md) there.

## Prepare

You need what the plugin needs, and some hundred MB of disk for each copy when it is on the disk of the game.

```
cargo xtask quicktest prepare "<folder of the game>" "<new folder>"
```

- Large files are shared with your game (hard links), so nothing may write to `Data` in the copy.
- The copy starts from your newest savegame of every map. `--save <folder of a savegame>` takes others.
- The plugin needs Union in the game. `--add <folder>` puts Union or GD3D11 on top of a game without it.
- The savegames have to be from the version of the game that you copy. For Archolos one from the mainland is needed.
- Gothic II needs `useQuickSaveKeys=1` in `<copy>\.quicktest\ini\Gothic.ini`, or the keys for quick saves do nothing.

## Run

```
cargo xtask quicktest check --quick             # after a change
cargo xtask quicktest check                     # everything, takes hours
cargo xtask quicktest check chaos night         # some scenarios. "check x" lists the names
cargo xtask quicktest script all                # the scripts of tests\ in the copies
cargo xtask quicktest script verify_all retry
```

| Option | |
|---|---|
| `--plugin <file>` | Another `zFastSaveLoad.dll` than `build\zFastSaveLoad.dll`, with its `.map` next to it. `none`: the game against itself |
| `--set FastHeap=0` | A setting for `[ZFASTSAVELOAD]`. All others have their defaults, whatever your `Gothic.ini` says |
| `--copy <folder>` | Only this copy. Without it all of them are tested at the same time |
| `--renderer D3D11`, `D3D12` or `none` | One renderer instead of each one that the copy has. `none` is the game's own |

Exit code 0 means that everything passed. A test waits while you play, while five test games run, or while less than 4 GB of memory are free.

## What `check` compares

Each scenario has a moment to save, and something that is played before every load.

1. **Save.** At one moment the game alone writes two savegames, with every option of the plugin switched off, and then the plugin writes one.
   All files are compared field by field.
2. **Load.** The plugin loads its savegame several times. Two games **without the plugin** load the same files after the same play. The whole
   state is compared at the end of each load: objects, characters, items, scripts, dialogs, quests, sky, daily routines.
3. **Save right after a load.** The files after a load with the plugin against those of the games without it.
4. **The savegame without the plugin.** It has to give the same game there as a savegame that the game wrote alone.

What the two games without the plugin do not agree on is chance and does not count. A few more differences have a rule with its reason in
`tools\quicktest\src\rules.rs` of [gothic-union-root](https://github.com/Mimikkk/gothic-union-root). A test never passes when the plugin was not in the game, when its options were off, or when none of them did anything.

There are also tests for savegames that were replaced, a full disk, a clone of `SaveWhilePlaying` that dies, also with a load right after it (`clone-dies`),
the first load after the start with and without the file of `WorldCacheFile`, savegames loaded in turn, thirty saves in the background right after a load,
and the memory over twenty loads.

`previous-...` tests `KeepPreviousSave`: saves that are cut short by the clone, a power cut, a full disk or another program. `check x` lists them.

Tests that need `SaveWhilePlaying` switch it on by themselves. The others use the default, where the game waits for its save. To run them with it as well, add
`--set SaveWhilePlaying=1`.

## Read the result

```
  ok    Quicksave: 5 files, 1057 characters, 3736 items, 2985 script values, 4139 dialogs, 0 quests, 0 differences
  FAIL  Quickload: 2 loads, each 1057 characters, 3833 items, 68566 script variables, 4139 dialogs, 3 differences, all of them in ...\verdict-load.txt
```

`FAIL` names the file with every difference: the kind of object, the field, and the value without and with the plugin. `note` is something
to know, `-` a test that was left out, with the reason. Logs, savegames and dumps are in `<copy>\.quicktest\results`. They hold your
savegames, so do not publish them.

`script` calls it a fault when the game crashes, stands still or ends early, and when the log has `!!!` or `BAD=` above 0. `crash_*` have to crash
and to leave a report. For `save_verify`, `background`, `keep_state` and `items_state` it also compares the savegames that they
wrote. Scripts that measure times run alone in the end, and you read the times in their logs. Every slot that a script loads gets the savegame of the
main map that the copy starts from. Scripts for Gothic I are left out, those with places of Archolos need a copy of Archolos.
`loaded_state` is left out: it loads a slot that it wrote in the frame of a load, and the game crashes from that with every option off as well.

## Without a game

`cargo test -p quicktest` in gothic-union-root tests the comparison itself, the rules and the reading of logs and savegames in some seconds. GitHub Actions runs it for
every pull request and builds the plugin for both engines.
