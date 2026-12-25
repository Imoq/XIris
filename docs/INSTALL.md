# Installation guide

The short version is in the [README](../README.md#installation). This page has the details.

## Before you start

XIris replaces dgVoodoo rather than running alongside it. It is not compatible with other graphics wrappers or renderers
that replace FFXI's Direct3D 8 renderer. Back up and remove any existing renderer before installing XIris.

On Linux, see [XIris on Linux](LINUX.md) as well.

## Install XIris

1. Close FFXI and extract the [release archive](https://github.com/KraturLabs/XIris/releases/latest).
2. Copy `d3d8.dll` and the `xiris` folder into the folder containing `pol.exe` or your usual game loader, such as
   `xiloader.exe`.
3. Copy the settings addon for your launcher. For Ashita, copy `addons\xiris` into Ashita's `addons` folder. For Windower,
   copy `windower\xiris` into Windower's `addons` folder.
4. Launch the game as usual and log in.
5. Load the addon and open the panel, as [below](#the-settings-addon).

The `xiris` folder holds XIris's helper, NVIDIA's and AMD's upscaling and frame generation files, the scenery material
tables and XIris's shaders already compiled (`xiris\cache\shader-cache.bin`), so the first zones do not freeze while they
compile.

Everything XIris keeps for itself is in that folder. Beside `d3d8.dll` it only writes its logs, `xiris.log` and
`xiris-helper.log`.

## The settings addon

XIris runs without it, but you need it to open the settings panel.

| | Ashita | Windower |
| --- | --- | --- |
| Copy from the archive | `addons\xiris` | `windower\xiris` |
| Copy into | Ashita's `addons` folder | Windower's `addons` folder |
| Load in-game | `/addon load xiris` | `//lua load xiris` |
| Open settings | `/xiris` | `//xiris` |
| Switch XIris's graphics off or on | `/xiris off`, `/xiris on` | `//xiris off`, `//xiris on` |
| Load automatically | Add `/addon load xiris` to your startup script | Add `lua load xiris` to `scripts\init.txt` |

XIris draws the settings panel itself, the same under Ashita and Windower; the addon opens it and passes on commands.
Each character keeps their own settings, in the `xiris\settings` folder beside `d3d8.dll`, and XIris applies them at login
by itself. Once you are happy with them you can leave the addon unloaded, and load it again to change something.

## Update

Close the game and copy the new `d3d8.dll`, `xiris` folder and addon over the old ones. Your settings, in
`xiris\settings`, are kept.

If you use NextHD textures, copy the [NextHD material table](GRAPHICS.md#nexthd-textures) over the standard one again
after each update.

### From 1.0.14 or before

XIris used to keep its shader cache (`shader-cache.bin`), the lamps it has learned (`lamp-places.txt`) and the headset's
settings (`vr-settings.ini`) beside `d3d8.dll`. The first time the new version starts, it moves them into the `xiris`
folder by itself. The old `material-labels.bin` and `material-labels-NextHD.bin` beside `d3d8.dll` are no longer used and
can be deleted: the ones in the `xiris` folder are.

### From 1.0.8 or before

The helper and NVIDIA's and AMD's files used to sit beside `d3d8.dll`. Once the `xiris` folder is there, you can delete
the old `xiris-helper.exe`, `nvngx_*.dll` and `amd_fidelityfx_*.dll` beside `d3d8.dll`.

### From a version where the addon drew the panel

Copy the new `xiris.lua` over the old one and keep the folder: under Windower, the settings the old panel saved are in its
`data` folder. `xiris_rows.lua` is no longer used and can go. The old panel's settings come over by themselves the first
time the new addon loads.

## Remove XIris

Close the game and delete:

- `d3d8.dll` and the `xiris` folder. Your saved settings are in `xiris\settings`, so copy that first if you want to keep
  them.
- The logs: `xiris.log` and `xiris-helper.log`. With several games open from one folder there are also `xiris-2.log`,
  `xiris-helper-2.log` and so on.
- `xiris.ini`, if you made one.
- The `xiris` addon, if you installed it.

Then restore your previous renderer if you need it.
