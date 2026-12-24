# Graphics guide

What XIris's optional graphics do, what they need and how to set them up. For every setting and its values, see
[Settings](SETTINGS.md).

- [Lighting modes](#lighting-modes): [Off](#off) · [Shadow Maps](#shadow-maps) · [Ray Tracing](#ray-tracing) ·
  [Path Tracing](#path-tracing)
- [Environmental lighting](#environmental-lighting)
- [Effect Lighting](#effect-lighting)
- [Day, night and caves](#day-night-and-caves)
- [Atmosphere](#atmosphere)
- [Reflections and materials](#reflections-and-materials), with [NextHD textures](#nexthd-textures)
- [Water](#water)
- [Upscaling and anti-aliasing](#upscaling-and-anti-aliasing)
- [Frame generation](#frame-generation)
- [HDR (Trial)](#hdr)
- [DLSS 5 (Trial)](#dlss-5)
- [Why XIris uses its own renderer](#why-xiris-uses-its-own-renderer)
- [What has been tested](#what-has-been-tested)

## Lighting modes

Open the panel with `/xiris` in Ashita or `//xiris` in Windower and choose a mode under **Lighting**. **Quality Preset**
(Low, Medium, High or Ultra) sets how much it costs; [the preset table](SETTINGS.md#lighting-and-quality-presets) lists
what each one turns on.

### Off

The game's own lighting, and the default. Characters keep the game's own shadows. XIris's sharper picture and frame rates
still apply.

### Shadow Maps

Sun and moon shadows for graphics cards without ray tracing. Buildings, foliage, fences and on-screen characters cast
shadows that follow the time of day, with soft edges and light shafts.

XIris draws them from the sun's or moon's side into four maps that follow the camera, and checks each point against those
maps instead of tracing a ray. Global illumination, ambient occlusion, ray-traced lamps and path tracing still need ray
tracing, and the panel greys them.

XIris picks shadow maps on its own when the card cannot ray-trace. On a card that can, choose **Shadow Maps** under
**Lighting**.

### Ray Tracing

XIris checks whether light from the sun, moon and lamps reaches a surface, which gives accurate shadows. Indirect light
bouncing between surfaces is estimated.

- **Sun and moon shadows,** with crisp or soft edges.
- **Global illumination (GI):** light bounces off walls and ground, brightens shaded areas and carries the colors of
  nearby surfaces. Skylight adds natural ambient lighting.
- **Ambient occlusion (AO):** subtle shading where surfaces meet, such as corners, underneath objects and around character
  equipment.
- **Ray-traced lamps:** see [Environmental lighting](#environmental-lighting).

It needs a card with DirectX Raytracing Tier 1.1: GeForce RTX 20 series, Radeon RX 6000 series, Intel Arc, or newer.

### Path Tracing

Path tracing follows light bounce by bounce, for more detailed indirect lighting and reflections. It is the most demanding
mode, and needs the same ray-tracing support.

It always runs with an [upscaler](#upscaling-and-anti-aliasing), using the same upscaling mode as every other lighting.
Choosing it with upscaling off sets Quality. The upscaler decides how its grain is removed:

| Upscaler | What removes the grain |
| --- | --- |
| DLSS | NVIDIA Ray Reconstruction |
| FSR | XIris's own filter, so path tracing is not limited to NVIDIA |
| FSR on Radeon RX 9000 and newer | AMD's FSR Ray Regeneration can do it instead: an option, off by default, not yet tested on such a card |

[Surface reflections](#reflections-and-materials) and [water reflections](#water) are optional.

## Environmental lighting

With Ray Tracing or Path Tracing, lamps, lanterns and torches illuminate their surroundings and cast shadows instead of
shining through walls.

- Lamps the game leaves without a light get one.
- Glowing crystals can give off light in their own color. These include Home Points, Waypoints, Ethereal Ingresses and
  Veridical Confluxes.
- The game's lit windows are supported too.
- **Extended draw distance** keeps lantern flames, glows and their fixtures visible farther away, rather than disappearing
  partway across a room or street. This works in every lighting mode.
- **Realistic Light Sources (Trial),** off at first, sets a lamp's strength by its height and lets many more things give
  light, such as dark lamps, glowing plants and glowing creatures.

## Effect Lighting

Spells, job abilities, weapon skills, monster attacks, pets, items, crafting and glowing weapons cast colored light and
shadows on nearby surfaces. It needs Ray Tracing or Path Tracing.

Its page in the panel sets each kind's strength and whose effects give light: yours, other players', monsters' and NPCs'.
This feature works, but is still being refined to look more natural.

## Day, night and caves

Sunrises and sunsets are smooth, shadows move with the time, and nighttime darkness is adjustable while lamps keep their
light.

Caves have their own setting, **Cave Brightness.** XIris reads the game's own marker for which zones are caves, and path
tracing runs in them too.

## Atmosphere

Volumetric lighting (light shafts), god rays, optional ground mist, weather-based fog and light halos. Volumetric lighting
works in sunlit zones. These need a lighting mode other than Off.

## Reflections and materials

With Path Tracing and its surface reflections on:

- **Shiny gear:** armor and helmets that the game makes shiny mirror their surroundings, tinted by the metal's own color.
  Reflection Strength sets how much. Other clothing stays matte.
- **Scenery:** XIris uses a built-in material table for the opaque scenery it knows. The game's original bump maps still
  provide surface detail. Scenery the table does not name stays matte.

Some textures mix several materials. For the ones we have reviewed, a built-in 32 × 32 grid gives each part its own
finish. XIris matches the grid to the loaded artwork, including supported NextHD repaints. Cells without an assignment
stay matte.

### NextHD textures

The standard table is made for the game's own textures. For NextHD:

1. Close the game.
2. In the `xiris` folder, copy `material-labels-NextHD.bin` over `material-labels.bin`.
3. Do it again after each XIris update.

To go back to the game's own textures, restore `material-labels.bin` from the download.

### Material maps

Normal and roughness maps give surfaces such as stone, sand and wood more detail in how they respond to light and
reflections. They work with enhanced lighting, with or without path tracing. A material pack that has its own roughness
uses that instead of the table's.

XIris doesn't include material maps yet: for now, you provide your own.

## Water

Water reflects its surroundings in supported areas, with Ray Tracing or Path Tracing. **Enhanced Water Rendering (Trial)**
is a separate switch on the same page, Surfaces & Water.

## Upscaling and anti-aliasing

XIris supports NVIDIA DLSS and AMD FSR. It uses DLSS where your graphics card supports it and FSR otherwise, and you can
choose either one. Upscaling is off by default.

- **DLAA (DLSS) or Native AA (FSR)** smooths edges without lowering the resolution.
- **Quality, Balanced and Performance** draw the world at a lower resolution and rebuild it at full size, for more
  performance.

FSR works on any Direct3D 12 graphics card, including NVIDIA, AMD and Intel. Names and menus stay crisp with both, because
they are drawn separately.

XIris also helps prevent moving spells, glows and particles from leaving trails. This is not used while Ray Reconstruction
is removing path tracing's grain.

## Frame generation

Frame generation creates extra frames between the drawn ones. It is off by default, and is chosen separately from the
upscaler.

| | Works on | Frames |
| --- | --- | --- |
| NVIDIA | RTX 40 and newer | 2x, and 3x or 4x on RTX 50. NVIDIA Reflex is on while it runs, to reduce latency |
| AMD FSR | Any Direct3D 12 card, including older NVIDIA cards and Intel | 2x |

## HDR

*A trial, off at first.*

HDR output works while Windows' HDR is on for your screen. You can set the brightness of menus, chat and names, the peak
brightness, and how bright sunlight and the sky are. [The settings](SETTINGS.md#the-pages) are on the Display page.

## DLSS 5

*A trial, off at first, on its own page in the panel. Not available in VR.*

NVIDIA's DLSS 5 redoes the light and surfaces of the finished picture, after upscaling and before frame generation.

### What it needs

- An RTX 50 card and a recent NVIDIA driver.
- NVIDIA's original file, `nvngx_dlssnr.dll`. XIris does not include it, because NVIDIA has not released DLSS 5 to
  developers outside its partners. The driver refuses the patched copies made for older cards.

If you have that file, put it in the `xiris` folder beside `nvngx_dlss.dll` and restart the game. Where DLSS 5 cannot run,
its page says why.

### Tuning it

It starts as NVIDIA's model makes it: the preset **Full**, with Light and Color and Detail at 100 %, where most DLSS 5
tools start. The preset **NVIDIA's Own** sets them to 30 % and 70 %, as NVIDIA's own renderer does, for a subtler change.

| Setting | What to know |
| --- | --- |
| Amount | Up to 800 %. Above 100 %, XIris lays DLSS 5's change on again |
| Light and Color | Up to 300 % |
| Detail | Up to 150 % |
| Faces and Skin | Up to 400 %. Starts at 0 %, because skin detail looks rough up close on the game's small painted faces. Needs NVIDIA Skin Mask |
| DLSS 5 Model | NVIDIA's default, so a newer file brings its newer model, or A, B, C or D |
| DLSS 5 Passes | Runs the model up to four times, each on the picture it just made. One is the usual advice: each pass costs the whole time and about 1 GB of video memory again |
| DLSS 5 Quality | Lets it work on a smaller picture, which is faster |
| Split-Screen Comparison | Shows the left half of the picture without it |

NVIDIA's own range is 0 to 100 %. The further past it you go, the more the picture comes apart, and past the limits above
it breaks up. There are also NVIDIA's three looks to choose from.

**Custom Blending,** off at first, is a set of tools for holding DLSS 5 back:

- The presets Faithful, Balanced and Strong.
- Preserve XIris Lighting: shadows and lamp light stay as XIris lit them.
- Its colors, and limits on brightening and darkening.
- How much characters, spells and the sky take.
- Preserve Bright Lights.

## Why XIris uses its own renderer

A tree behind the camera can still cast a shadow in front of you. A lantern outside your view can still light the street.
XIris renders scenery and characters from the game's own scene data and can account for scenery beyond the camera's view,
rather than relying only on what's visible on screen. FFXI still controls the world, movement and gameplay.

[How it works](HOW-IT-WORKS.md) has more.

## What has been tested

- **NVIDIA:** RTX 5090 with Ashita v4, including FSR, FSR Frame Generation and path tracing with FSR.
- **Shadow maps:** also on integrated AMD Radeon graphics, with ray tracing switched off as on a card without it.
- **AMD:** players run XIris on Radeon cards, but we can't check most AMD fixes ourselves.
- **Intel:** not tested.
- **Linux:** [XIris on Linux](LINUX.md) lists what was tested there.

[Known limits](https://github.com/KraturLabs/XIris/issues/62) has what is known not to work.
