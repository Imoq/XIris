# Field testing independent frame limits

These observations come from one player on one PC in December 2026. The goal was to keep background clients responsive while using enhanced graphics on selected windows. The numbers describe the runs below. They are not performance targets.

## Setup

- Windows x64 build 26300.10251, AMD Ryzen 7 5800XT (8 cores, 16 threads), 32 GB RAM, NVIDIA GeForce RTX 3060 Ti (8 GB), driver 621.47.
- Windower 4, XIris Direct3D 12 renderer, original lighting, active limit of 60 updates/sec and a frame every update. HDR and Frame Generation off. Cutscene speed 6×.
- I took one party of six into Sortie and kept six other characters logged in outside the instance. Of the 12 windows on this PC, two were configured for XIris Graphics at 3440 × 1440. Both used DLSS Performance (1720 × 720 internal), V-Sync, Maximum LOD, draw distance 2,000 and sharpening 50%. Picture adjustments were brightness +5%, contrast +20%, dark areas +10%, color +100% and warmth +10%.
- The other ten windows ran at 1720 × 720 with XIris Graphics and V-Sync off. All twelve used XIris. Two profiles were configured for enhancements. In the integrated trials, a compatible enhanced window paused its Look while behind another window. Only the active one could show that enhanced Look at a given time.
- The 13-client trial used an earlier prototype and one additional 1720 × 720 window. No game files, character profiles or raw logs are needed for this feature.

## What ran in game

The 04.x labels below refer to local test builds. They are separate from XIris release numbers.

| Workload | Build and group size | Observations |
|---|---|---|
| Rabao, Port San d'Oria and Eastern/Western Adoulin | Town and travel checks during the trial series, including 04.9 with 12 | Checked launch, switching windows, camera and menu response, the pause and return of enhanced graphics, and zone transitions. |
| Limbus, Temenos | 04.6 with 13 characters in Temenos, then 04.7 and 04.8 with 12 | The player reported responsive followers and prompt floor updates in the later run. Combat could still reduce foreground FPS. |
| Limbus, Apollyon | 04.8 and a separate run of [bpellin's branch](https://github.com/bpellin/XIris/commit/35a0fa1f3edca4d72bbdaa6c2c9a4db2dbb34ac8), each with 12 characters in Apollyon | I tested 04.8 first and bpellin's build second, before integration. The group stayed responsive on both builds. Zone changes felt faster on bpellin's build. Both runs still slowed down later in the climb. |
| Sortie | Stock 5 FPS, then integrated 04.9 at 30/1 and 15/1, six participants per run | Six other clients stayed outside Sortie. Each party fought the same eight bosses. The two split-rate runs included repeated teleports, fights and focus changes. |

These were successive prototypes. The later panel, chat controls and integration with newer upstream fixes were outside these field runs.

## What the numbers support

### Same six characters, same jobs and subjobs, 12 clients open

The two runs took place on different days. The same party of six fought the same eight bosses. Combat and teleport observations cover the six participants. CPU measurements include all 12 game processes, including the six clients outside Sortie.

| Measurement | Stock background 5 FPS | 15 updates / 1 frame |
|---|---:|---:|
| Mean CPU used by the 12 game processes, as a share of the whole machine | 24.56% | 27.83% |
| Complete CPU sampling intervals | 85 | 78 |
| Matched damaging weapon skills with a two-second spread across the six local logs | 39 of 192 | 0 of 207 |

The game processes used **3.27 percentage points more CPU** in the 15/1 run. The player preferred the responsiveness. The six logs agreed more closely on when events appeared.

CPU was sampled about every 30 seconds from instance entry through the eighth common boss, Dhartok. Each weapon skill had to appear exactly once in each of the six Gnosis logs for the same actor, skill ID, boss and damage. The spread is the last local whole-second timestamp minus the first. All 207 matched events at 15/1 fell within one timestamp second. This method excludes ambiguous and unmatched events. It cannot measure input latency, packet delivery or missing actions. Encounter lengths, load and network conditions varied.

### 30/1 and 15/1 on the integrated build

The 30/1 party had an enhanced 3440 × 1440 window in front. The 15/1 party had an unenhanced 1720 × 720 window in front. The parties and route order differed, so these observations cannot isolate the effect of the rate change.

- Mean game-process CPU was 34.41% at 30/1 and 27.83% at 15/1 over the same entry-to-Dhartok definition. In a separate short check with the same 12 windows in Rabao, CPU went from 22.05% to 14.42% over three 30-second intervals per setting.
- For 31 comparable teleports, the median interval from the first warp command until all six clients reported the destination was six seconds in both runs. Position sampling was about once per second. This measures the group trip, including interaction and travel.
- All six characters acted in all eight fights in both runs. Five background clients recorded a brief cluster of long frames during Dhartok at 15/1, up to 601 ms. Actions from all six and continuous one-second position samples were still visible during that interval. Subsecond stalls remain possible.

## Repeating the comparison

Use the same party, jobs, foreground window, graphics, location and route. Keep the other clients and desktop workload steady. Try the existing 5 FPS setting, then 15/1 and 30/1 in alternating order. Record per-process CPU, the update and render counters, time to regroup, and any missed or late actions. Check focus return and a real zone change separately from an in-zone teleport. See [the settings guide](FRAME-RATE.md) for the controls.
