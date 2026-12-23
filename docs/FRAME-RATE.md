# Game updates and frames

In **Display → Frame Rate**, **updates** control how often the game runs. **Frames** control how often it draws a new picture. A window can update the game many times between pictures.

For example, if you switch to a browser with **15/1** selected, the game can update up to 15 times a second while the picture behind the browser changes once a second. Switching back requests a new picture on the next update. Minimized windows use the background settings too.

## Choose a starting point

| Setting | One picture per update | 15/1 | 30/1 |
|---|---:|---:|---:|
| Active updates/sec | 60 | 60 | 60 |
| Active frames/sec | Every update | Every update | Every update |
| Background updates/sec | 5 | 15 | 30 |
| Background frames/sec | Every update | 1 | 1 |

These are examples. Both drawing limits default to **Every update**. Active updates default to **Match Display**, and background updates to **Same as active**. Existing settings keep their values. The active update limit is also a ceiling for the background window.

- For less frequent pictures behind other windows, try 15/1. If you need more frequent game updates and have CPU time to spare, try 30/1.
- For a smoother background picture, raise **Background frames/sec**. The game cannot draw more often than it updates.
- To limit drawing only while playing, lower **Active frames/sec** and leave **Background frames/sec** at **Every update**.
- To undo the split, set both frame controls to **Every update**. Set **Background updates/sec** to **Same as active** to remove the separate background update limit too.

The text under the controls describes the selected limits. The counter reports measured rates. **FPS** counts game updates. **Render** counts pictures when drawing is limited. If it reads 15 and 1, both settings are working. Actual rates can fall below the selected ceilings under load.

### What happens to graphics and loading?

Choosing a numeric background drawing limit also pauses compatible **XIris Graphics** while the window is in the background. The game's original appearance may be visible there. Returning to the window uses the latest graphics settings. The pause leaves the saved Look and helper startup preference intact. HDR and diagnostic views can prevent the pause.

With XIris timing active, drawing limits apply in the game world. VR and Frame Generation suspend them. XIris defers to supported external timing tools when they take over. The panel reports when XIris timing is unavailable.

Outside the world, XIris draws every update. When **both** background limits are numeric, a low background update limit can rise temporarily while loading.

- On the first login, it can rise to 60 until the first player or world detection, for at most 90 seconds.
- Once a player or world has been seen, the limit can rise to 30 while outside the world, including zone transitions and character selection. A zone change does not restart the login window.

The active update ceiling still applies. These adjustments leave the saved values unchanged. A teleport that stays in the world may never use the loading behavior.

### Troubleshooting missing graphics

The scene and model optimizations are set up at device creation so you can switch limits later. They act only on updates that skip a picture. If XIris cannot identify a supported path, it leaves that work to the game. The UI optimization applies to an intermediate UI surface only after XIris identifies its role.

If a layer is missing on the next visible frame, try **Every update** first. To narrow it down, set one of `native.render_skip_scene`, `native.render_skip_models` or `native.render_skip_ui` to `0` in `xiris.ini` and restart. Each defaults to `1`. Report the setting that made a difference, the active and background limits, and whether the window was minimized.

## Set it from chat

With the XIris addon loaded in Windower, use the following commands for the current character. Ashita uses a single slash.

```text
//xiris fps background 15
//xiris fps renderbg 1
```

The panel saves each setting for the current character. With Windower's Send and XIris addons loaded on each client, use `//send @all xiris fps background 15` and `//send @all xiris fps renderbg 1`. This reaches all clients receiving Send messages, including the sender. For 30/1, change only the first value to 30.

`//xiris fps` still toggles the counter. `//xiris fps background off` selects **Same as active**. `//xiris fps renderbg off` selects **Every update**. See [Settings](SETTINGS.md) for accepted values, foreground commands and the switches for individual drawing optimizations.

## Set defaults at startup

For the 15/1 example, set the following entries in `xiris.ini`. A character's saved values take precedence once loaded.

```ini
native.fps_limit = 60
native.render_fps = off
native.fps_background = 15
native.render_background = 1
```

To check the change, switch windows with the counter visible, return, move the camera and open a menu. Repeat after zoning and after restarting. Compare CPU, GPU and the response of the other clients separately. A higher game update limit can cost more CPU even when it draws fewer pictures.

See [field tests and limitations](FRAME-RATE-TESTS.md) and [credits](../THIRD_PARTY_NOTICES.md#contributed).
