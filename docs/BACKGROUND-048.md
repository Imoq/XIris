# Background 30/1 experiment · 04.8

This branch is a source snapshot for review. It is based on [XIris 1.0.19, 0d14452](https://github.com/KraturLabs/XIris/commit/0d14452360dc588c31fdb5b0e899957ff2928de4). The private pilot used real character names. The public copy uses fictional names in the allowlist, comparison path and tests. It includes earlier diagnostic modes so reviewers can follow the experiment. A smaller upstream change would need a general opt-in policy.

## What 30/1 means

A background client targets up to 30 game updates and one full scene redraw per second. Between redraws it skips selected scene and model work early and reuses a verified picture. Under load, fewer updates can complete. A game's FPS counter alone cannot tell you how often it drew the scene.

- The first login can use the foreground ceiling in an eligible background window until the first player or world appears, for at most 90 seconds. This happens before character selection is known and does not opt anyone in.
- The per-character option is saved separately. In the tested configuration, the renderer temporarily suspends compatible Look effects in the background and restores the chosen settings on focus. The profile retains its colors.
- The session needs five verified full draws over at least 500 ms. It rechecks the player, scene, device, focus and visibility. A late cycle alone preserves that progress. If the held picture expires, the next eligible cycle needs a fresh draw.

## Reviewing the code

Start with [session decisions](../src/native/background_session.hpp), [renderer integration](../src/native/background_session.inl), [early draw handling](../src/native/background_early.inl), [login](../src/native/background_startup.hpp) and [Look](../src/native/background_look.hpp). The client draw adaptations originate in AlgarDude's FrameTamer 1.02. See [credits and license scope](../THIRD_PARTY_NOTICES.md).

The pilot used the following settings with the official helper and no competing limiter. The `roster045` value is the original configuration key for this experiment. Only matching [placeholder names](../src/native/background_roster.hpp) can opt in through the panel. Run the tests with the placeholders intact. Anyone evaluating the pilot in-game would need to substitute their own names locally and rebuild the renderer. Keep personal names out of public commits.

```ini
native.fps_limit = 60
native.fps_background = 5
native.background_trial = roster045
native.background_mode = earlymanual
native.background_profile = 0
```

## Evidence and limits

We tried the private build with 12 clients in Temenos. The player reported responsive characters and prompt addon notifications. We did not isolate the cause or measure end-to-end addon latency. Results on other machines, zones and graphics settings remain open.

For general build instructions see [BUILDING.md](BUILDING.md). The review copy passed 27 focused Win32 tests and a separate 13-process simulation with synthetic timing. The simulation does not run FFXI or measure GPU performance. Run these from the repository root with VS 2022, CMake and PowerShell 7.

```powershell
cmake -S tests/early -B build/early -G "Visual Studio 17 2022" -A Win32
cmake --build build/early --config Release
ctest --test-dir build/early -C Release --output-on-failure
./tests/early/Test-Workers.ps1 -Executable ./build/early/Release/manual-device-check.exe
```
