---
name: engine-part
description: Write, change or repair code in src that replaces work of the engine while the game loads or saves. Use when adding an option or a shortcut, when FastKeepWorld or FastKeepObjects gives another world than a normal load, when the log says BAD= or WRONG, when a new version of GD3D11, Union or KmLib breaks something, or when a player's game is wrong after a load.
---

# Changing what the engine does

The standard is **the same game**: after a load everything is as after the engine's own load of the same file. A state that is almost right shows
up hours later, as a quest that cannot be finished.

## Two ways to load

| | `FastKeepObjects` | `FastKeepWorld` |
|---|---|---|
| Where | `src\KeepVobs.cpp` | `src\KeepWorld.cpp` and `src\keepworld\` |
| Engines | Gothic I and II | Gothic II |
| When | every reload in the same world | the save is of the map where the hero is, and there is a snapshot |
| What stays | decoration, lights and spots that are the same in the file | everything that is the same as in the snapshot, characters and items too |
| What the engine does | reads the file and creates the rest | neither destroys the world nor reads it, all the rest of the load runs |

`FastKeepWorld` decides first. When it gives a load up, also half way, `DisposeVobs` and `LoadWorld` of the engine run, and `FastKeepObjects`
does its part as if the other one did not exist. All other options work inside both.

How `FastKeepWorld` works, in `keepworld\quickload.cpp`:

1. **Save** (`take`): every object becomes a block of bytes, written by the engine's own `Archive` (`blocks.cpp`). A number (`Print`) made of the same
   fields tells later, without writing, whether the object is still the same. The file of the world is put together from the blocks on another thread
   (`writing.cpp`). That thread touches no object of the game.
2. **Load** (`clean`): an object stays when it is the same object, under the same parent, with the same number or the same bytes. Plain values go back
   into the living object (`putBack`). Everything else is destroyed, with whatever refers to it.
3. **Load** (`restore`): what is missing is read back from its block with the engine's own `Unarchive`.

A `Part` (`common.hpp`) saves work around that: `fires`, `ways`, `globals`, `talks`, `view`. Each can fail on its own, and then the engine does that work.

## Who runs first

- Most options hook the **beginning** of a function (`HOOK`, Detours). `keepworld\` changes **calls** inside a function (`call(site, ...)`), because it wants
  only that one way: the console, scripts and a change of the map use the same functions and must not get there.
- So where both work on one function, `keepworld\` runs first and then calls the hook of the option.
- A function that both have to watch gets **one** hook, which tells both: `ObjectDeleted_h` and `ClearCurrent_h` in `Plugin.cpp`.
- A check whether a function is still the engine's sees our own hooks as well. `Diag::BeforeHook` has the bytes from before them, `beneath()` uses it.
- **In the clone** of `SaveWhilePlaying` there is one thread and no window. `KeepWorld_EnterClone` switches everything off there. A save that `keepworld\`
  writes needs no clone.
- `FastRoutines`, `FastListRemove` and `FastVarReset` remember what is in the lists of the world. Whoever cuts a list short puts a `ListsCutShort` around it.

## Steps

1. **Prove the cost.** The log has the time of every step, `Profiler = 1` the rest. No number, no shortcut.
2. **Read the machine code** (`tools\dis.py`), not only the headers of the Gothic API. Write down every side effect, globals and order included.
3. **Find what the savegame does not hold**: the hour's routine of somebody asleep, whether a lamp burns, transparency, whom a character fights, which
   door a way leads through. The engine creates these while it loads, so an object that stays has to get them too. Most bugs came from here.
4. **Find who else is there.** GD3D11, Union, KmLib, zUtilities and zParserExtender patch the same functions. The lines "is also hooked by" in the log
   tell who. Check the bytes with `same()` before every patch, and leave the engine alone when they differ.
5. **One option for each change**, with a key, a letter, a row in `docs\SETTINGS.md`, and 0 for exactly the engine's way.
6. **Write the check first**: with 3 the option does the engine's work as well, compares, and logs every difference with `!!!` or `WRONG`.
7. **Break it on purpose once** and see the check fail. Otherwise the check proves nothing.
8. **Test** in the game with the scripts of `docs\TESTS.md` (`keep_world*.txt` for `FastKeepWorld`), and with `quicktest check` if `tools\quicktest` is there.
   Read in the log that the shortcut ran. A pass on the engine's way is no pass.

## Leave Gothic I alone

- What only Gothic II has goes into a file that `CMakeLists.txt` adds in the `else()` of the check for G1, or under `#if !ENGINE_G1`.
- Build both. For a change that is only for Gothic II, the machine code of the G1 build stays the same as before: only the date may differ. Declarations in
  `Common.h` can already change it, so they go into a header of their own, such as `KeepWorld.h`.

## Traps

- **What no savegame holds** is compared twice: when the game is saved and again when it is loaded.
- **Writing changes the object.** `Archive` takes the visual off and puts it back, and a character is measured again: its box is another one afterwards.
  Compute numbers before writing, or put the box back.
- **Lists of the world.** KmLib does not sort them, the plain game does. An object that is listed twice, or not at all, crashes later. Taking an object off
  a list also takes it from GD3D11.
- **Two objects that name each other** cannot both be read first. One starts empty, and an empty character counts as dead.
- **Meshes.** When the last object with a mesh goes, its materials are freed while the D3D12 renderer may still draw from them. `hold` keeps them until the
  new object is there.
- **Script variables** that hold an object point to the freed one after a load. The engine does the same, so compare with the engine before you repair it.
- **After a load that was given up** (`Part::forget` instead of `Part::end`) everything has to be as if it had never begun. `QuickloadMode(5, 0)`, an export
  for tests, makes every fast load fail half way.
- **One flag bit of every object is garbage** in the engine's savegames: `zCVob::ArchivePacked` fills 15 of 16 bits. `keepworld\` writes 0 there.
- **Address space is scarce.** The process has 4 GB for everything, and the blocks of an Archolos snapshot take more than 20 MB of it.
- **Known versions of GD3D11** are recognised by the time stamp of the DLL and by bytes. For any other version `view.cpp` uses only what does not depend on
  addresses in that DLL.
