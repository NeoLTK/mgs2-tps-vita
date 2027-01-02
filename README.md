# mgs2-tps-vita

A third-person camera for **Metal Gear Solid 2** in the *Metal Gear Solid HD Collection* on PS Vita. It is a taiHEN plugin; the game's files are not modified.

**Experimental:** played so far in the Tanker chapter only. The Plant chapter, the VR Missions and the Snake Tales are untested.

- The camera stays behind Snake or Raiden, follows his path and comes back behind him as he moves.
- The right stick turns and tilts it. The left stick moves him relative to it.
- It stays in front of the walls and under the ceilings, and keeps him in the picture in narrow places.
- First person, the views around corners and the cutscenes are the game's own. First person starts where the camera looks, and the camera comes back where the player looked.

## Supported version

`PCSE00020`, version 1.00 (US). On any other version the plugin does nothing.

## Installation

1. Copy `mgs2tps.suprx`, from the [releases](https://github.com/NeoLTK/mgs2-tps-vita/releases), to `ur0:tai/`.
2. Add these two lines to `ur0:tai/config.txt`:

   ```
   *PCSE00020
   ur0:tai/mgs2tps.suprx
   ```

3. Reload taiHEN's config from the HENkaku settings, or restart the console.

## Controls

| | |
|---|---|
| Right stick | Turns and tilts the camera |
| Double tap in the middle of the screen | Next view: the game's cameras, near, far |
| Triangle + right stick, with the blade | Slashes, as the right stick does in the original game |

## Settings

`ux0:data/mgs2tps/config.txt` is written the first time the game starts. It needs a plugin that lets games write there, such as ioPlus; without one, the defaults are used. A setting that is not in the file has its default value, and can be added to it as a line of its own.

| Name | Values | Default |
|---|---|---|
| `view` | 0 the game's cameras, 1 near, 2 far; the last view chosen in the game is kept here | 2 |
| `double_tap` | 1 a double tap changes the view | 1 |
| `stick_speed` | 1 to 4 | 2 |
| `invert_x`, `invert_y` | 1 inverts the right stick | 0 |
| `height` | 0 follows his head, 1 smoothed | 1 |
| `follow` | 1 comes back behind him, 0 only the right stick turns the camera | 1 |
| `distance` | 0 the view's own (near 2400, far 3300), else in millimetres | 0 |
| `swell` | 1 on the Tanker, the view rises and falls with the sea, as the game's cameras do; 0 it does not | 1 |
| `fps60` | 1 up to 60 frames a second in every area, 0 as the game chooses; see below | 1 |
| `fps_min` | with `fps60`: where the game would run slower than that many frames a second, a steady 30 instead; 0 never | 50 |
| `blade_triangle` | 1 the right stick slashes only with Triangle held, 0 always | 1 |
| `log` | 1 writes `ux0:data/mgs2tps/log.txt` | 1 |

With `view`, `double_tap` and `fps60` all at 0, the plugin leaves the game alone.

## Frame rate

The game runs at 60 frames a second only in the areas of a list of its own, most of them indoors, and holds the others, such as the Tanker's outside decks, at 30, whatever the resolution. Even on its list it can go down to 30 with time to spare: it judges its load by comparing two threads, one of which may not have finished.

With `fps60 = 1` the plugin makes that choice instead, in every area he is played in: 60, and a steady 30 where the game would run slower than `fps_min` frames a second. There, it follows how much work each picture takes, and goes back to 60 when that gets lighter. The cutscenes and the menus stay as they are.

**For a good experience, overclock the console with a plugin of your choice, such as PSVshell.** The figures to set are 500 MHz for the processor and 222 MHz for the graphics chip: outdoors, either of them can hold the game back. This plugin changes no clock itself.

Tested so far on the Tanker with Snake, at 960x544 (VitaGrafix), with the processor at 500 MHz and the graphics chip at 222 MHz: 60 frames a second indoors and on the bridge's wing, 50 to 60 in the fight on the navigational deck, and a steady 30 on the aft deck, where the rain is too much work for the processor. Not tested yet at the game's original resolution, nor in the areas played as Raiden.

## Building

With [VitaSDK](https://vitasdk.org/) installed:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The plugin is `build/mgs2tps.suprx`.

## How it works

The game picks one of its cameras each frame and shows it. When that camera belongs to the level, the plugin lends it the third-person view for that frame, then puts it back as it was. Every other camera stays the game's, with its own transitions.

## Credits

- [MGSHDFix](https://github.com/ShizCalev/MGSHDFix) (MIT), for what it documents of the HD versions: cameras, game and player states.
- [mgs2sos](https://github.com/oct0xor/mgs2sos) by oct0xor, the first third-person mod of the PC version.

This project is not affiliated with Konami, Bluepoint Games, Armature Studio or Sony. It contains nothing of the game; you need your own copy.

## License

MIT, see [LICENSE](LICENSE). The built plugin also contains functions of newlib's math library, see [LICENSE-newlib.txt](LICENSE-newlib.txt).
