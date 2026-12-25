# XIris

![XIris](docs/images/xiris-banner.jpg)

**A modern graphics engine for Final Fantasy XI.**

XIris replaces FFXI's original Direct3D 8 renderer with a custom Direct3D 12 engine. It makes the game run more smoothly, sharpens the picture and fixes old graphics problems, while keeping the original artwork and gameplay.

**By default, XIris keeps FFXI's original lighting.** Modern lighting, shadows, reflections and upscaling are there if you want them.

**[Download](https://github.com/KraturLabs/XIris/releases/latest)** · **[Installation](#installation)** · **[Documentation](#documentation)** · **[Discord](https://discord.gg/BWa8JWFbDD)**

https://github.com/user-attachments/assets/87198953-4ee7-4923-b700-89a013d892e6

XIris works with Ashita and Windower, with no separate launcher or custom game client. For virtual reality, download [XIris VR](https://github.com/KraturLabs/XIris-VR) instead. It includes XIris.

## What you get right away

These work without enhanced lighting, a ray-tracing graphics card or the settings addon.

- **High refresh rates.** Play above 60 FPS without speeding up the game. XIris also corrects the slowdown that normally occurs between 30 and 60 FPS. The frame rate limit matches your display by default, with G-Sync-friendly frame pacing.
- **Smoother movement.** The camera, characters, mounts, animations, weapon trails and spell effects update more often at higher frame rates. Map transitions and sliding menus keep their intended speed.
- **Less waiting on the CPU.** XIris cuts CPU overhead and unnecessary GPU synchronization, which helps most in crowded areas. It also removes the regular stutter caused by FFXI searching for a controller when none is connected, and still notices when you plug one in. Results depend on your hardware.
- **Characters that stay visible.** At higher resolutions, FFXI can hide characters and NPCs standing in plain sight, and you may be unable to target them. XIris fixes the check behind it.
- **Full-detail scenery.** Buildings and trees no longer switch to simpler models as you move away, within the game's existing draw distance.
- **A sharper picture.** The world is drawn at your window's full resolution with 16x anisotropic filtering and adjustable sharpening. Names and menus are drawn separately, so they stay crisp.
- **Better-looking effects.** Heat haze, water shimmer, spell distortion, magic circles and avatar glows are adapted for modern resolutions and widescreen displays.
- **Room for HD texture packs.** XIris gives the game more texture and model memory, which helps prevent crashes with HD packs. This needs [4 GB support](docs/TROUBLESHOOTING.md#4-gb-support).

## Optional graphics

With Ray Tracing or Path Tracing, a tree behind the camera can still cast a shadow in front of you, and a lantern out of view can still light the street. XIris works from the game's own scene, [not just what's on screen](docs/GRAPHICS.md#why-xiris-uses-its-own-renderer).

Open the settings panel with `/xiris` in Ashita or `//xiris` in Windower. Switch **XIris Graphics** off at any time to compare with the game's original look.

### Lighting

| Mode | What it does | Needs |
| --- | --- | --- |
| [Off](docs/GRAPHICS.md#off) | FFXI's original lighting and shadows. The default. | Any Direct3D 12 card |
| [Shadow Maps](docs/GRAPHICS.md#shadow-maps) | Sun and moon shadows from scenery and characters. | Any Direct3D 12 card |
| [Ray Tracing](docs/GRAPHICS.md#ray-tracing) | More accurate shadows, bounced light, ambient occlusion, and lamps that light their surroundings. | A card with [DirectX Raytracing Tier 1.1](#requirements) |
| [Path Tracing](docs/GRAPHICS.md#path-tracing) | Follows light bounce by bounce for more detailed lighting and optional surface reflections. The most demanding mode. | The same, plus an upscaler (DLSS or FSR) |

**Quality Preset** (Low, Medium, High or Ultra) sets how much the chosen lighting costs, and you can adjust each feature yourself.

### More features

- **[Lamps, windows and crystals](docs/GRAPHICS.md#environmental-lighting)** light the streets and rooms around them.
- **[Spells, abilities and glowing weapons](docs/GRAPHICS.md#effect-lighting)** cast colored light. This works, but is still being refined.
- **[Day and night](docs/GRAPHICS.md#day-night-and-caves)** bring smooth sunrises and sunsets, shadows that move with the time of day, and adjustable night darkness.
- **[Light shafts, god rays, mist and fog](docs/GRAPHICS.md#atmosphere)** follow the time of day and the weather.
- **[Reflections](docs/GRAPHICS.md#reflections-and-materials)** on shiny armor and selected scenery, and on [water](docs/GRAPHICS.md#water) in supported areas.
- **[NVIDIA DLSS and AMD FSR](docs/GRAPHICS.md#upscaling-and-anti-aliasing)** for smoother edges or more performance. FSR works on any Direct3D 12 card.
- **[Frame generation](docs/GRAPHICS.md#frame-generation)** from NVIDIA on RTX 40 and 50 cards, or from AMD on any Direct3D 12 card.
- **[HDR](docs/GRAPHICS.md#hdr) (Trial)** and **[DLSS 5](docs/GRAPHICS.md#dlss-5) (Trial).** DLSS 5 needs an RTX 50 card and a file from NVIDIA that XIris doesn't include.

The panel also has picture adjustment, cel shading, foreground and background FPS limits, faster cutscenes and a frame time breakdown. The panel is searchable, lets you pin your favorite settings to a Home page, and can share your look with a code. Settings are saved for each character. See [Settings](docs/SETTINGS.md) for all of them.

Running several characters? In **Display → Frame Rate → Background FPS**, choose **Multibox** to keep the game updating up to 15 times a second while drawing one frame a second. **Multibox (Faster Response)** raises that to 30 updates. Both pause XIris Graphics in the background and resume it when you switch back. See [frame rate settings](docs/FRAME-RATE.md) for details.

## Requirements

- Windows 10 or 11 and a Direct3D 12-compatible graphics card, or Linux with Proton ([guide](docs/LINUX.md)). Windows 10 should work, but we have not tested it ourselves.
- [Ashita v4](https://www.ashitaxi.com/) or [Windower 4](https://www.windower.net/). Windower support is newer and less extensively tested.
- For Ray Tracing and Path Tracing: a card with DirectX Raytracing Tier 1.1. That means GeForce RTX 20 series, Radeon RX 6000 series, Intel Arc, or newer.
- For DLSS and NVIDIA Frame Generation: a compatible NVIDIA card.

**What we test on:** mainly an NVIDIA RTX 5090. Players also run XIris on AMD Radeon cards, but we can't check most AMD fixes ourselves. Intel cards have not been tested. [More about testing](docs/GRAPHICS.md#what-has-been-tested).

**Before you multibox,** see [Known limits](https://github.com/KraturLabs/XIris/issues/62).

## Installation

**XIris replaces dgVoodoo and other Direct3D 8 renderers.** It can't run alongside them, so back up and remove any you have first.

1. Close FFXI, then download and extract the latest `XIris-<version>.zip` from [Releases](https://github.com/KraturLabs/XIris/releases/latest).
2. Copy `d3d8.dll` and the `xiris` folder into the folder containing `pol.exe` or your usual game loader, such as `xiloader.exe`.
3. Copy the settings addon for your launcher:
   - **Ashita:** copy `addons\xiris` into Ashita's `addons` folder.
   - **Windower:** copy `windower\xiris` into Windower's `addons` folder.
4. Launch the game as usual and log in.
5. Load the addon and open the settings panel:
   - **Ashita:** `/addon load xiris`, then `/xiris`
   - **Windower:** `//lua load xiris`, then `//xiris`

XIris runs without the addon too, but you need it to open the settings panel.

**To update,** close the game and copy the new files over the old ones. Your settings are kept.

The [installation guide](docs/INSTALL.md) covers loading the addon automatically, updating from old versions and removing XIris.

### If something goes wrong

- **Zones stay black, or the game crashes when changing zones:** the game may be limited to 2 GB of memory. This mostly affects Windower. See [4 GB support](docs/TROUBLESHOOTING.md#4-gb-support) for the fix.
- **The game crashes at random:** update your graphics driver, BIOS and chipset drivers. See [Random crashes](docs/TROUBLESHOOTING.md#random-crashes).
- **Your antivirus flags XIris:** see [how to check your download](docs/TROUBLESHOOTING.md#antivirus-warnings).
- **Anything else:** see [Troubleshooting](docs/TROUBLESHOOTING.md) and [Known limits](https://github.com/KraturLabs/XIris/issues/62), ask on [Discord](https://discord.gg/BWa8JWFbDD), or [report an issue](https://github.com/KraturLabs/XIris/issues).

## Documentation

- [Installation guide](docs/INSTALL.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [Graphics guide](docs/GRAPHICS.md)
- [Settings and commands](docs/SETTINGS.md)
- [XIris on Linux](docs/LINUX.md)
- [Known limits](https://github.com/KraturLabs/XIris/issues/62)
- [Changelog](CHANGELOG.md)

For developers: [How it works](docs/HOW-IT-WORKS.md) · [Building from source](docs/BUILDING.md) · [Plugin authors](docs/PLUGINS.md) · [Contributing](CONTRIBUTING.md)

## License and credits

XIris is developed by KraturLabs, together with AI, and is free and open-source software under the [GNU General Public License, version 3 or later](LICENSE), with the additional permissions described in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md#xiriss-licence).

**If you use XIris in your own project, please credit XIris by KraturLabs and link back to this repository.**

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the projects and contributors whose work helped make XIris possible, and for third-party licenses and notices.

XIris contains no game files and is not affiliated with Square Enix, NVIDIA or AMD. Check your server's rules before using it.
