# Results

Version 1.9.0, measured on 2026-12-29 on a desktop PC (Ryzen 9 9950X3D, 64 GB RAM, Radeon RX 7900 XTX, NVMe SSD Lexar NM1090), one save for
each game. "Without" is the plugin with all options off, the others run with the default settings. Median of 5 loads (without: 3 - 4) and 3 saves
(without: 2). Loads from the main menu are single runs. The time goes until the end of the load; the first picture comes 5 - 30 ms later on a reload.

| | Without | 1.8.1 (not released) | 1.9.0 |
|---|---|---|---|
| Gothic I, from the main menu | 0.76 s | 0.28 s | 0.29 s |
| Gothic I, the same save again | 0.69 s | 0.15 s | 0.15 s |
| Gothic I, the game stands still while saving | 0.40 s | 0.03 s | 0.03 s |
| Gothic II, from the main menu | 1.2 s | 0.56 s | 0.60 s |
| Gothic II, the same save again | 1.3 s | 0.68 s | **0.09 s** |
| Gothic II, the game stands still while saving | 0.72 s | 0.03 s | 0.02 s |
| Archolos, from the main menu | 6.5 s | 1.2 s | 1.4 s |
| Archolos, an older save again | 3.9 s | 0.81 s | **0.24 s** |
| Archolos, a save of this session again | 4.1 s | 0.84 s | **0.15 s** |
| Archolos, the game stands still while saving | 0.51 s | 0.02 s | 0.05 s |

Gothic I has no `FastKeepWorld`, so its loads take as long as before.

## Version 1.8.0

Version 1.8.0, measured on 2026-12-28 on a desktop PC (Ryzen 9 9950X3D, 64 GB RAM, Radeon RX 7900 XTX, NVMe SSD Lexar NM1090), one save for
each game. "Without" is the same build with all options off. With the options on the time goes until the first picture of the world; without
them, in Gothic II and Archolos, only until the end of the load, so the real difference is a little larger there.

| | Without | With |
|---|---|---|
| Gothic I, from the main menu (one run) | 0.79 s | 0.31 s |
| Gothic I, the same save again (median) | 0.67 s | 0.15 s |
| Gothic II, from the main menu (without: measured by the author; one test run gave 1.2 s) | 1.7 s | 0.58 s |
| Gothic II, the same save again (median) | 1.3 s | 0.54 s |
| Archolos, from the main menu (one run) | 6.9 s | 1.4 s |
| Archolos, the same save again (median) | 3.9 s | 0.7 s |

Gothic II on a laptop (i5-12500H), measured by the author: from the main menu 3.0 s without and 0.68 s with, the same save again 2.2 s and 0.64 s.

## Earlier versions

All numbers below are from Archolos. Measured on 2026-12-21 with one mid-game mainland save. The PC was busy with other programs, so single loads can take
twice as long:

| | Options off | Options on |
|---|---|---|
| Reload the same save (F12, or after dying) | 3.8 - 5.3 s | 1.2 - 1.6 s |
| Load from the main menu | 6.7 - 10.0 s | 2.4 - 3.5 s |
| Level change to the mainland | 6.0 / 6.7 s | 3.0 / 3.6 s |
| Level change to the sewers | 1.9 / 2.1 s | 1.1 / 1.1 s |
| Save | 0.45 - 0.49 s | 0.41 - 0.42 s (with `FastFileWrite` on as well) |

Version 1.2, measured on 2026-12-24 on a laptop (i5-12500H) with an early mainland save:

| | Version 1.1 | Version 1.2 |
|---|---|---|
| Save: how long the game stands still | 0.72 - 1.04 s | 0.05 - 0.14 s, the rest is written in the background in 0.5 - 1.5 s |
| Reload the same save, new load options off / on | 2.23 s | 2.08 s (median of 8 each) |
| CPU time of the main thread while playing | 28.4 s | 27.2 s (the same tour through five places) |

Version 1.3 against 1.2 on the same laptop, both run alternately three times (median):

| | Version 1.2 | Version 1.3 |
|---|---|---|
| Load from the main menu | 3.6 s | 2.0 s |
| Reload the same save (F12) | 1.60 s | 1.49 s |
| Level change to the mainland | 4.6 s | 2.2 s |
| Level change to the sewers | 0.86 s | 0.80 s |

Version 1.4: time from the start of the load until the first picture of the world. "Without" is the same build
with `FastFirstPicture`, `FastKeepObjects` and `FastConcat` switched off. Run alternately three times (median):

| | Without | With |
|---|---|---|
| Reload the same save (F12) | 1.91 s | 1.28 s |
| Level change to the mainland | 2.86 s | 2.43 s |
| Level change to the sewers | 1.12 s | 0.66 s |

Version 1.5 against 1.4, measured in the same way:

| | 1.4 | 1.5 |
|---|---|---|
| Reload the same save (F12) | 1.26 s | 1.11 s |
| Level change to the mainland | 2.37 s | 2.23 s |
| Level change to the sewers, load from the main menu | 0.68 s, 2.04 s | no difference |

There is no loading screen any more, but the game still stands still during that time: the last picture stays, with a turning
ring and "Loading..." in the corner.

The first load of a world after installing takes about 1 s longer: it fills the file of `WorldCacheFile`.

Dying and reloading 40 times in a row: 1.25 s per load at the start, 1.37 s at the end. Memory grows by 1 - 2 MB per load,
also with all options off. In most runs it also jumps once by 70 - 110 MB, seen only with the options on; it does not add up.

Not tested: the worlds Island, Ulryk and Endgame.

**The renderer matters:** one player measured 14 s per reload with the GD3D11 version `X17.8-dev3` (2021) and 3.7 s with
`X17.8-rev'SK9` (2025), see [issue #1](https://github.com/Mimikkk/gothic-union-fastsave/issues/1). If your loads are much slower
than the table, look at the `renderer:` lines in the log and try a newer GD3D11 or another renderer.

**Known problem:** in 2 of about 80 test runs the game got stuck while closing (once for 22 s, once until it was killed after
75 s). The cause is unknown and the last 30 runs closed normally. The next start logs what the stuck run did last.

## 1.9.0: DirectX 11 and DXVK, without other plugins

The same PC, one run each, several games at the same time, so only roughly comparable with the tables above. GD3D11 X17.8 and DXVK, a window of 800 x 600.

| | Gothic I | Gothic II | Archolos |
|---|---|---|---|
| First picture after a load from the menu, DXVK | 7 ms | 11 ms | 43 ms |
| First picture after a load from the menu, GD3D11 | 83 ms | 370 ms | 679 ms |
| The game stands still for a save (default) | 226 - 250 ms | 45 - 87 ms | 93 - 153 ms |

With GD3D11 the first picture reads all visible textures from the disk (68 MB in Gothic II, 198 MB in Archolos). That is the wait at the end of a load, and a slow
disk makes it longer. The sign in the corner now stays at "Loading..." until that is over.
