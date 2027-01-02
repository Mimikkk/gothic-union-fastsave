# gothic-union-fastsave

Faster loading and saving for *Gothic I*, *Gothic II: Night of the Raven* and *The Chronicles of Myrtana: Archolos*. A Union plugin; the save format does not change.

[![Loading without the plugin (left) and with it (right)](docs/demo.webp)](docs/demo.mp4)

| | Gothic I | Gothic II | Archolos |
|---|---|---|---|
| Load from the menu | 0.76 → **0.29 s** | 1.2 → **0.60 s** | 6.5 → **1.4 s** |
| Reload, or after dying | 0.69 → **0.15 s** | 1.3 → **0.09 s** | 3.9 → **0.24 s** |

Version 1.9.0 on a Ryzen 9 9950X3D with 64 GB RAM, a Radeon RX 7900 XTX and an NVMe SSD (Lexar NM1090). Loading now mostly depends on the disk and the processor, so it can be slower on weaker PCs. An earlier version on a laptop (i5-12500H), with other saves:

| | Gothic I | Gothic II | Archolos |
|---|---|---|---|
| Load from the menu | 1.2 → **0.45 s** | 3.0 → **0.68 s** | 10.0 → **2.3 s** |
| Reload, or after dying | 1.0 → **0.25 s** | 2.2 → **0.64 s** | 7.5 → **1.6 s** |
| Game stands still while saving, with `SaveWhilePlaying` | 0.65 → **0.03 - 0.05 s** | not measured | 0.7 - 1.0 → **0.05 - 0.14 s** |

- The game goes on when the save is complete, after about 0.05 to 0.25 seconds. If you want, it saves while you play (`SaveWhilePlaying`).
- The save that was in the slot before stays on the disk, and comes back if the game crashes or the power fails while it saves.
- Gothic II and Archolos: Quickload and older saves of the same map keep the world and only put back what changed. Quickload then takes 0.1 - 0.2 s on a Ryzen 5 5600.
- A small ring in the corner instead of the loading screen.
- After dying, **space** loads the newest save. The arrows choose an older one.

[All measurements](docs/MEASUREMENTS.md)

## Install

Close the game and unpack the package from the [latest release](https://github.com/Mimikkk/gothic-union-fastsave/releases/latest) or [Nexus Mods](https://www.nexusmods.com/gothic2/mods/193) into its folder.

| Game | Package |
|---|---|
| Archolos | `-Gothic2-Archolos.zip` |
| Gothic II: Night of the Raven 2.6 with [Union](https://worldofplayers.ru/threads/40376/) | `-Gothic2-Archolos.zip` |
| Gothic I 1.08k_mod with Union | `-Gothic1.zip` |

To uninstall, delete `zFastSaveLoad.dll` and `zFastSaveLoad.d` in `System\Autorun`, and `zMimikkk.d` if no other plugin of mine is there.

## Good to know

- Update from 1.8.0 or older: if saving in the background failed there and you loaded at that moment, the save lost some of its files. Archolos then shows `BR_OpenFile ... SCRPTSAVE.SAV`. To repair such a save, copy `SCRPTSAVE.SAV`, `SAVEINFO.SAV`, `THUMB.SAV` and, if it is there, `TRIGGERS.SAV` from the nearest older save of the same game into its folder.
- Works with DirectX 11 (GD3D11) and DXVK. With GD3D11 the first picture after a load from the menu comes a little later, because it reads its textures from the disk.
- Tested on one PC, with more than 100 loads, saves and level changes in a row in Archolos and in Gothic I. Keep an older save in another slot anyway.
- In 2 of about 80 early test runs the game got stuck while closing. The cause is unknown.
- Still slow? Look at the `renderer:` lines in the log. An old GD3D11 made reloads four times slower for [one player](https://github.com/Mimikkk/gothic-union-fastsave/issues/1).
- Each option can be switched off in the game, under "Union & Plugins" > "Mimikkk plugins" > "Fast Save", or in `System\Gothic.ini`: [settings](docs/SETTINGS.md). Logs are in `System\zFastSaveLoad\`.

## Build

Needs Visual Studio 2022 with *Desktop development with C++*, and [Rust](https://rustup.rs).

```
git clone --recurse-submodules https://github.com/Mimikkk/gothic-union-fastsave.git
cd gothic-union-fastsave
cargo xtask build
cargo xtask install archolos     or g2, g1, or the folder of a game
```

The same commands for all my plugins: [gothic-union-root](https://github.com/Mimikkk/gothic-union-root). More: [how it works](docs/HOW-IT-WORKS.md), [tests](docs/TESTS.md), [plan](PROPOSAL.md), [other plugins](docs/OTHER-PLUGINS.md).

## Credits

- [Mimikkk](https://github.com/Mimikkk): author
- [igorovh](https://github.com/igorovh): Quickload that keeps the world, the previous save kept in every slot, `FastKeepObjects` in Gothic II, the fix for lost maps, `quicktest`, and the description of how it works
- [Inesteem](https://github.com/Inesteem): no more false warnings about low memory with Wine on macOS

[All contributors](https://github.com/Mimikkk/gothic-union-fastsave/graphs/contributors)

## License

[MIT with one added condition](LICENSE): Anthropic may not train models on it. Parts made by others keep their own licenses.
