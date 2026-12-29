# How zFastSaveLoad works

A load is a very large number of small jobs, and the engine does many of them more often than it has to. The plugin replaces those functions of the engine with faster ones that give the same result. The format of the saves does not change.

Each part is an [option](SETTINGS.md) that can be switched off. Numbers without a name of a game are from Archolos, times always come with their computer. More times are in [Results](MEASUREMENTS.md).

## What a load can keep

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/who-loads-dark.svg">
  <img src="graphs/who-loads-light.svg" width="440" alt="A save from another world: everything is read. No save or load in this world before: every object is read. The save you used last: the whole world stays. Another save: its file is read. If it fits, the whole world stays. Otherwise the engine loads, and in Archolos 53,000 objects stay.">
</picture>

Grey is the engine, blue is zFastSaveLoad. "Used" means that you made or loaded the save. Gothic I cannot keep the whole world. There, and without `FastKeepWorld`, every reload ends at the bottom right.

The less has to be read again, the faster the load is. Meanwhile the last picture stays on the screen, with a turning ring in the corner.

## From the menu, or into another world

These loads take the longest, because the world file is read as well: ground, walls and paths. Some of the jobs that are faster now:

- **Reading.** The world file of the mainland was read in 147 million tiny pieces. Now they come from a buffer of 64 KB in memory.
- **Skipping.** A load leaves out 72 MB of text, the objects of the original world. The engine read them line by line only to find the end. Now the end is searched for directly.
- **Missing files.** A load from the menu looks for 8,000 textures that do not exist. Now a list of names answers that.
- **The first picture.** After a load the engine calculated half a second of the world without showing it. Now it only takes the first steps.

### Answers that stay on the disk

For the objects of a world the engine asks 165,000 times where the ground is. For every light it searches the polygons in its reach. Ground and walls never change, so the answers are always the same. The plugin keeps them in `System\zFastSaveLoad\world\`, 8.5 MB for the mainland.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/world-file-dark.svg">
  <img src="graphs/world-file-light.svg" width="440" alt="Is there a file for this world? No: the engine works out every answer, the plugin remembers them and another thread writes the file. Yes: the answers come from the file.">
</picture>

- The first load of a world after installing takes about 1 s longer, because it fills the file.
- The name of the file depends on the shape of the world. A changed world gets a new file.
- A damaged file is ignored. You can delete the folder at any time.

## The same world again

When you reload, or load after dying, ground and walls stay. The engine deletes every object and creates it again from the save. `FastKeepObjects` lets some of them stay where they are. In Archolos that is about half:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/kept-objects-dark.svg">
  <img src="graphs/kept-objects-light.svg" width="440" alt="Archolos: of about 100,000 objects 53,000 stay: decoration, lights and spots. Characters, items, chests, doors, fires and all that changed are deleted and read again.">
</picture>

How many stay depends on the game and on the save. The log has the number after each load, as `objects kept`.

An object stays only if all of this is true:

- It is decoration, a light or a spot, which is a marked place for characters.
- It came from a save that you loaded since you entered this world.
- Its data in the save are the same as then, and it has not changed since.
- Nothing else in the game uses it.

Items are always created again, because their scripts look at the state of the game. In a game with the hard settings the same food heals 15 points after a load from the menu and none after a reload.

The rest is faster too. For example, the engine loaded the models of 5,700 sleeping characters only to delete them. That is left out now.

After dying, **space** loads the newest save and the arrows choose an older one. It is the same load as from the menu of the game.

## Keeping the whole world

`FastKeepWorld` goes one step further, in Gothic II and Archolos: the whole world stays, with its characters and items. Only what differs from the save changes.

How long the picture stands still, rounded:

| | 1.8.0 | With `FastKeepWorld` |
|---|---|---|
| Archolos, the save you used last | 5.2 s | 0.2 s |
| Archolos, a save from 14 minutes earlier | 5.3 s | 0.8 s |
| Gothic II, the save you used last | 1.6 s | 0.1 s |
| Gothic II, a save from 18 minutes earlier | 1.5 s | 0.15 s |

Median of 5 loads on a Ryzen 5 5600 with 32 GB RAM, a GeForce RTX 4060, Windows 11 and GD3D11 of 21 December 2026 with D3D11. **This is another computer than in the README and in [Results](MEASUREMENTS.md), with other saves, so do not compare the times.** They are from a build shortly before 1.9.0. A run with 1.9.0 itself gave 0.27 s in Archolos and 0.10 s in Gothic II for the save you used last. 2.8 of the 5.2 s are GD3D11: after a load of the engine it works out the lights far away again.

For that the plugin needs a snapshot: the data of every object, kept in memory. It takes one when you save from the menu or with the key, and after a load that the engine did. It needs about 22 MB in Archolos and 6 MB in Gothic II. During the next load it compares every object of the world with it:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/changes-dark.svg">
  <img src="graphs/changes-light.svg" width="440" alt="An object that is as in the save stays. One with other data gets them back. One that is gone or too different is made again. One that was not there yet is removed.">
</picture>

- Characters that are awake, the ones around you, are always made again.
- When an object is made again, so are the objects that refer to it.

Other parts of the load only do what is needed as well:

- **Dialogs** stay. A save only holds which of them were told.
- **Script variables** come from memory, where the engine looks up each one by its name.
- **Fires and lamps** go straight to their state at this hour. The engine plays their whole day from midnight.
- **GD3D11** only hears of the objects that changed, and does not collect the whole world again.

Everything else is still the load of the engine, with its quests, scripts and other plugins.

### An older save

The snapshot belongs to the save you made or loaded last. For another save of the same world the plugin reads the file, cuts it into the data of each object and looks for the same object in the world. Then this is the snapshot, and the load goes on as above.

The file always decides. If the plugin takes two objects for the same by mistake, their data differ, and the object is made again. That costs a little time and nothing else.

**After a change of the world** the first load of an older save takes longer. The plugin has not seen how the sleeping characters were read, so it does not trust them. In Archolos it makes all of them again. In Gothic II that was more than 1 of 24 objects in the tests, so the engine loaded. The save you used last does not have this problem.

### When the engine loads

- The save is from another world.
- You have not saved or loaded in this world since you came in.
- It is an older save, and more than 1 of 24 objects would have to be made again.
- The save has trigger scripts of zParserExtender.
- The console or a script loads.
- An object cannot be read back from the snapshot. Then the engine takes over in the middle of the load.
- Something is not as the plugin expects it: in the file, in the world, or in the engine after another plugin has changed it.

Then `FastKeepObjects` keeps what it can, as described above.

## Saving

The game stands still until the save is complete, and then "Game saved" appears in the corner. Meanwhile the last picture stays, without the save screen. With `SaveWhilePlaying` you play on earlier, while the save is still written.

### With a snapshot

This is the way in Gothic II and Archolos when you save from the menu or with the key. The game writes every object into memory. That is the snapshot for the next load, and another thread makes the file from it. The file has the format of the engine and also loads without the plugin.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/snapshot-save-dark.svg">
  <img src="graphs/snapshot-save-light.svg" width="440" alt="The game puts the older save aside, writes every object into memory and waits. Another thread makes the file of the world, copies the files of other worlds and waits until all of it is on the disk. Then the game shows Game saved. With SaveWhilePlaying you play on instead of waiting.">
</picture>

How long the picture stood still for a save, median of 5 with 1.9.0 on the Ryzen 5 5600 from above:

| | The game alone | 1.9.0 | 1.9.0 with `SaveWhilePlaying` |
|---|---|---|---|
| Archolos | 1.4 s | 0.24 s | 0.21 s |
| Gothic II | 0.30 s | 0.09 s | 0.06 s |

### With a copy of the game

All other saves are written by the engine, with its faster functions: in Gothic I, by the console, by scripts and before a change of the world, and every save when `FastKeepWorld` or `KeepPreviousSave` is off. With `SaveWhilePlaying` a copy of the game does that:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/background-save-dark.svg">
  <img src="graphs/background-save-light.svg" width="440" alt="The game frees the slot, copies the files of other worlds, copies itself and goes on. Its copy writes the save with the functions of the engine, reports and ends. Then the game shows Game saved.">
</picture>

Windows can copy a running program. That is usually quick, because both share their memory until one of them changes something. So the copy has the world exactly as it was when you saved, and you play on while it writes.

- "Game saved" appears only after the copy has reported that the save is complete.
- When the copy fails or needs more than 30 seconds, the game saves again in the normal way. The files that scripts and other plugins have already added to the save are kept.
- When Windows cannot copy the game, it saves in the normal way at once.
- The next save, a load, a level change and closing the game wait for the copy.
- A load or a new game waits before it empties the folder `current`. If the copy fails, the second save needs the files of the other worlds from there.

### The previous save

The engine empties the slot before it saves. When the game stops in the middle, the older save is gone and the new one is not complete. With `KeepPreviousSave` the older one steps aside until all of the new one is on the disk. This works for every way to save:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/previous-save-dark.svg">
  <img src="graphs/previous-save-light.svg" width="440" alt="Before a save the slot holds the older one. While the game saves, the older one is in savegame5.old. After it, it is in previous-savegame5. When the save was cut short, the older one is back in the slot.">
</picture>

- Folders only get another name, nothing is copied.
- Each slot has one previous save. It stays until the next save in that slot. So the saves take up to twice as much space, and for a moment there is a third one.
- To go back to it, close the game, delete `savegame5` and rename `previous-savegame5` to `savegame5`.
- When the game or the computer stopped in the middle, the next start of the game brings the older save back.
- When the new save cannot be written, for example because the disk is full, the older one goes back to its slot and the game tells you.
- When another program holds the folder, or you have a folder of your own called `savegame5.old`, the game saves without this protection.

## Gothic I

The plugin is built from the same source and does the same, with these differences:

- **More work to save.** The names of about 600 animations were put together again for every character. Now that happens once for each kind of model. New objects also find their place in the lists of the world at once.
- **Less work to save.** Some of the jobs above do not exist there, such as the half second before the first picture. [Settings](SETTINGS.md#gothic-i) lists them.
- **Not there.** `FastKeepWorld` is only for Gothic II and Archolos.
- **The normal loading screen.** The game runs in exclusive full screen by default, where the sign in the corner could not be seen.

## How we know that the result is the same

Options marked V in the [settings](SETTINGS.md) have a mode `3`. It does the work in both ways and logs every difference. The [tests](TESTS.md) also save the same moment with the options off and on and compare the files, and they compare loaded worlds and script variables in the same way.
