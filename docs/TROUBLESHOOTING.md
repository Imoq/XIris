# Troubleshooting

Check [Known limits](https://github.com/KraturLabs/XIris/issues/62) too: it covers multiboxing, other programs that clash
with XIris, and hardware we have not tested.

## Zones that stay black, or crashes on zone change

FFXI is a 32-bit program and can run out of memory, most often with HD texture packs. Once that happens the game cannot
load the next zone, and only characters are drawn until a restart. The usual cause is a game limited to 2 GB.

### 4 GB support

With XIris and HD texture packs, the game needs the 4 GB of memory Windows gives a program marked *large-address-aware*.
Unmarked, it has 2 GB.

- **Ashita:** its own `pol.exe`, in its `bootloader` folder, is already marked.
- **Windower:** it starts Square Enix's `pol.exe`, which is not marked.

XIris tells you when the game is limited to 2 GB, at start in `xiris.log` and in the settings panel, and says on the
screen when a zone could not be loaded.

To fix it:

1. Close the game.
2. Back up `pol.exe`.
3. Set its large-address-aware flag with a 4 GB patch tool. Visual Studio's `editbin /LARGEADDRESSAWARE pol.exe` does it
   too.

A PlayOnline update can put an unmarked copy back. If the warning returns after one, do it again.

## Random crashes

If the game closes at random:

1. **Update your graphics driver** to the latest version from NVIDIA, AMD or Intel.
2. **Update your BIOS and chipset drivers** from your PC or motherboard maker's support page. This matters most with
   Intel's 13th and 14th gen desktop processors (such as the i5-13600K or i9-14900K), which have a known fault that can
   make games crash.
3. **Turn off any overclock,** including XMP or EXPO memory profiles, to see if the crashes stop.

## HD texture packs

FFXI keeps its textures and models in one block of 192 MB and crashes when an HD pack fills it. XIris has the game take
320 MB instead, where the game has [4 GB to work with](#4-gb-support). This is **Expanded Texture Memory** on the panel's
Preferences page, and it is on at first.

The LimitBreak plugin did the same and is no longer needed. Left installed, it finds the work done and does nothing.

If you use NextHD, see [NextHD textures](GRAPHICS.md#nexthd-textures) for its material table.

## Antivirus warnings

XIris is a new, unsigned `d3d8.dll` that a game loader puts inside FFXI, and every release is a file the antivirus has
never seen. Some then block the download or remove the DLL on a guess rather than on a match with known malware. Microsoft
Defender's names for such a guess end in `!ml`.

To check that your download is the file published here:

1. Run `Get-FileHash XIris-<version>.zip` in PowerShell.
2. Compare the result with the SHA-256 in that version's [release notes](https://github.com/KraturLabs/XIris/releases).

If it matches and the files are still removed, restore them from your antivirus's quarantine and allow them there. If it
does not match, do not use the file: download it again from the release page.

The whole source is in this repository, and [Building from source](BUILDING.md) says how to build it yourself.

## Logs

Check `xiris.log` beside `d3d8.dll`. With several games open from one folder, the second writes `xiris-2.log`, the third
`xiris-3.log`, and so on. `xiris-helper.log`, beside it, covers lighting, DLSS and FSR.

XIris locates the game code it needs at startup rather than relying on a specific client version. If a required part
cannot be found, the affected feature may be unavailable, and the log says which.

For settings that change how XIris starts, see [The settings file](SETTINGS.md#the-settings-file).

## Report a problem

1. In the panel, open **Help & Diagnostics** and press **Copy Report Info**. It holds no character or folder names.
2. Keep `xiris.log` as it is after the problem happened, before starting the game again.
3. [Open an issue](https://github.com/KraturLabs/XIris/issues/new/choose) with both, or ask on
   [Discord](https://discord.gg/BWa8JWFbDD).
