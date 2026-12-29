# Traps of the test

What looks like a bug of the plugin and is none, and what a scenario has to avoid.

- **A crash at `0x79249D`** comes from the scripts of Archolos: `STR_TOINT` reads past the end of a page of memory, without the plugin as well. Repeat the test.
- **A key can get lost.** The engine drops Quicksave in the middle of a very long frame, with the plugin and without. quicktest waits for smooth frames,
  presses again, and writes a `note`.
- **Without GD3D11** the game sometimes crashes while it starts. That says nothing about the plugin, so quicktest tries again.
- **The first start of a new copy**: Union changes settings of Windows for it and asks for another start. `prepare` does that.
- **The first start with D3D12** builds shaders for minutes. That is no hang.
- **D3D12 needs a GD3D11 of 22 December 2026 or newer.** Older ones can crash in the sky while the game saves, without the plugin as well.
- **A change to the map you are on** (`level` in a script) can crash at `0x64BA2A` in the first picture of GD3D11, also with `opts 0`. Go to another map first.
- **With `SaveWhilePlaying=1` a save is not on the disk when the game goes on.** A clone of the process or another thread writes it. Wait for `save slot N was written in the background`
  in the log before you look at the files.
- **`!!! BackgroundSave: the save of slot N hung`**: the clone stood still for 30 seconds, and the game saved again by itself. Seen once in about 440 saves, on 1.8.0, and
  not again in thirty tries (`quicktest check after-loads`), so the reason is not known. `hang-clone.dmp` next to the log shows where it stood. The second save
  is of a later moment, so the comparison after it says nothing.
- **`!!! The previous run did not exit cleanly`** is about the run before. quicktest deletes the log and `state.bin` before each start.
- **`!!! low memory`** is about the address space of the game, not about the plugin.
- **`zFastSaveLoad_dev.dll` in `System\Autorun`** switches the normal plugin off. The library is in the game then and does nothing.
- **The clone has its own memory.** What a test changes in the game after the clone was made does not reach it, and the other way round.
- **A new game** (`newgame`) begins with a film, so `quicklab` takes the film player away. The first load after the first new game gives potions other numbers
  than all later ones, also without the plugin.
- **An empty slot**: the engine loads nothing and says nothing. `quicklab` asks for the savegame and answers with an error.
- **A slot that was made while the game ran**: the engine looks only at its start which slots there are.
- **Every copy plays at 30 frames**, so the graphics card stays quiet. Only `quicktest time` and the scripts that measure get all of them.
- **The engine is not exact either.** Archolos gives locks a new combination with every load, zombies draw a skin by lot, bodies fall down once more, and many
  fields hold whatever was in memory. Compare with two games without the plugin, never with one.
- **Play the same before every load.** Some things of the play before outlive a load, also in the game alone: the music zone, the bars on the screen, the last
  buffer of a script. quicktest plays the same steps in the games without the plugin.
- **Steps before the save can kill the hero**: six wolves on the road need four seconds. A run on another map can end on the way back.
- **Every savegame draws a frame**, in which people walk on. `Still` in `saves.cpp` stops the world while the game and the plugin write the same moment.
- **Swimming in Archolos** the Quicksave key does nothing, with the plugin and without: zUtilities wants a hero who stands. quicktest saves as from the menu
  then and writes a `note`.
- **In a talk in Archolos** the Quickload key loads slot 0 and not the last Quicksave, or does nothing, with the plugin and without. quicktest loads the right slot
  itself then and writes a `note`.
- **A computer without free memory** makes a game stand still for minutes, and that looks like a hang. Look at the free memory before you believe "did not answer",
  and let one copy play at a time: `--copy <folder>`.
- **A load that never ends, a hang of the engine**: the main thread waits in `zCResourceManager::CacheIn` (`0x5DD0F5`) and the thread that reads models sleeps.
  `zCThread::SuspendThread` counts up (`0x5F937B`) before it really stops the thread (`0x5F9382`), and the other one can come in between. Seen once in hundreds of
  loads. It stays a FAIL: look at the stacks in `hang.dmp`, then repeat the scenario.
- **A hero who is beaten down** leaks everybody around, with the plugin and without: `oCNpc::DropUnconscious` (`0x735EB0`) loses his `vobList`. `quicklab` empties the
  list first, so every leak that is left is a FAIL.
- **A leak of some hundred bytes** for each load is a `note`, from 1000 bytes above the game alone on it is a FAIL.
- **A thing that a script takes out of a bag** is on the lists of the world and belongs to nobody else (`0x70CFB2`). An order in `quicklab` that releases it as well
  crashes a later load, without the plugin too: use `world->RemoveVob(item)`.
- **`loaded_state` crashes both games at `0x4A437C`**, with `opts 0` as well. It writes slot 17 in the frame of a load and loads that slot later. `quicktest script`
  leaves it out.
- **`twenty` keeps one character with every second load**: the hero of the game before, `lost npc:PC_HERO` in a dump. The game alone does it too, in five sessions of
  seven, so two runs without the plugin that are clean prove nothing.
