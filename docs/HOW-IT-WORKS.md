# How zFastSaveLoad works

A load is a very large number of small jobs, and the engine does many of them more often than it has to. The plugin replaces those functions of the engine with faster ones that give the same result. The format of the saves does not change.

Each part is an [option](SETTINGS.md) that can be switched off. Numbers without a name of a game are from Archolos, times always come with their computer. More times are in [Results](MEASUREMENTS.md).

## What a load can keep

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/who-loads-dark.svg">
  <img src="graphs/who-loads-light.svg" width="440" alt="A save from another world: the world file and every object are read. The first load in a world: every object is read. After that objects can stay, in Archolos 53,000.">
</picture>

The engine itself always does the loading, with the faster functions. The less it has to read again, the faster it is. Meanwhile the last picture stays on the screen, with a turning ring in the corner.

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

## Saving

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="graphs/background-save-dark.svg">
  <img src="graphs/background-save-light.svg" width="440" alt="The game frees the slot, copies the files of other worlds, copies itself and goes on. Its copy writes the save with the functions of the engine, reports and ends. Then the game shows Game saved.">
</picture>

Windows can copy a running program. That is quick, because both share their memory until one of them changes something. So the copy has the world exactly as it was when you saved, and you play on while it writes.

- "Game saved" appears only after the copy has reported that the save is complete.
- When the copy fails or needs more than 30 seconds, the game saves again in the normal way.
- When Windows cannot copy the game, it saves in the normal way at once.
- The next save, a load, a level change and closing the game wait for the copy.

## Gothic I

The plugin is built from the same source and does the same, with these differences:

- **More work to save.** The names of about 600 animations were put together again for every character. Now that happens once for each kind of model. New objects also find their place in the lists of the world at once.
- **Less work to save.** Some of the jobs above do not exist there, such as the half second before the first picture. [Settings](SETTINGS.md#gothic-i) lists them.
- **The normal loading screen.** The game runs in exclusive full screen by default, where the sign in the corner could not be seen.

## How we know that the result is the same

Options marked V in the [settings](SETTINGS.md) have a mode `3`. It does the work in both ways and logs every difference. The [tests](TESTS.md) also save the same moment with the options off and on and compare the files, and they compare loaded worlds and script variables in the same way.
