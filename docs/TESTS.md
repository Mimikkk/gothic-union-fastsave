# Tests in the real game

`tools\selftest.ps1` runs a script inside the game. It copies your saves and ini files first and puts them back afterwards.

`tools\quicktest` runs the same scripts in hidden copies of the game, and compares the plugin with the game alone by itself: [quicktest](QUICKTEST.md).

| Script in `tests\` | Checks |
|---|---|
| `defaults.txt` | Menu load, save, load, level change, F12 and quit with the default settings |
| `retry.txt` | Dies and loads the same save 14 times: load times must stay the same and memory must not grow |
| `inventory.txt` | Opening the inventory between two loads must not slow down the second one |
| `heap.txt` | Memory safety: looks for writes to freed blocks while dying, loading and changing levels |
| `verify.txt`, `levels.txt` | Compares fast and original results: menu load, F12, sewers, silver mine, Volfzacke's world |
| `loaded_state.txt` | Whether the loaded world is the same with options off and on; evaluate with `tools\savecmp.py` |
| `scripts.txt`, `scripts_levels.txt` | Whether the scripts are the same with the options off and on: all 234,000 variables, the byte code and the machine code of the game; compare with `tools\samescripts.py` |
| `marathon.txt` | 115 loads, saves and level changes in a row, with dying in between |
| `keep_state.txt` | Whether a world with kept objects is the same as one that was read completely; compare with `tools\sameobjects.py` |
| `keep_world.txt`, `keep_world_short.txt` | `FastKeepWorld`: the last save, older ones, another map, dying, and saves right after each other. The short one also plays in Gothic II. With `_verify` every load is compared with the snapshot. The scripts for other options switch it off, or their reloads would not do the work that they look at |
| `f12_ab.txt`, `levels_ab.txt`, `keep.txt` | Timings with options off and on |
| `save_verify.txt` | The save options against the original, and the same moment saved with the options off and on; compare with `tools\samesave.py` |
| `background.txt`, `background_stress.txt` | Saves in the background, with loads, level changes and quitting while a save is still running |
| `slots\` | Not in the game: the folders of the saves for `KeepPreviousSave`. Stops a save, and then the repair, at every single step, and lets every call of Windows fail once. Build it with `cmake -S tests\slots`, and give it an empty folder. `quick` leaves out the stops during the repair |
| `address_space\` | Not in the game: free address space walking, 32-bit wraparound, and wrapped `GlobalMemoryStatusEx` values (Wine WoW64). Build and run with `cmake -S tests\address_space` |
| `verify_all.txt` | Every option marked V against the original, also while playing |
| `stutter.txt`, `stutter_places.txt` | What makes single frames slow |
| `play_off.txt`, `play_on.txt`, `ab_new_load.txt`, `ab_loadcopy.txt` | Timings with options off and on |
| `bench.txt` | Menu load, F12, level changes and a save, to compare two versions |
| `rank.txt` | Profiles for `tools\rank.py`, which ranks where the time of a load goes |
| `verify_g1.txt`, `bench_g1.txt`, `marathon_g1.txt` | Gothic I: every option against the original, timings, 170 loads, saves and level changes in a row |
| `same_g1.txt` | Gothic I: saves of the same moment with the options off and on; compare with `toolsengine same` |
| `signs.txt` | The signs for loading and saving |
| `level_verify.txt`, `cache_verify.txt`, `heap17.txt` | World lists, the world cache file and the own heap against the original |
| `memory_off.txt` | Memory over several level changes with options off |
| `crash_main.txt`, `crash_thread.txt` | Crash reports (run with `-ExpectCrash`). The game's crash window overwrites the clipboard |

`toolsngine` (Rust, `cargo run --release`) looks into the two engines: the counterpart of an address or a field, machine code, profiles, and whether two saves of Gothic I have the same content.
