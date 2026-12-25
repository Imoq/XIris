# Game updates and frames

In **Display → Frame Rate**, **Max FPS** sets the overall limit. **Background FPS** takes effect when you switch away from the game or minimize it. To keep several characters responsive, try **Multibox** first.

## Choose Background FPS

A game update lets the game process events. A frame is a new picture. Multibox lets the game run several updates between pictures.

| Background FPS | Game updates per second | Pictures drawn |
|---|---|---|
| Same as Max FPS (default) | Follows Max FPS | One per update |
| 5, 10, 15, 30 or 60 FPS | Up to the selected rate | One per update |
| Multibox | Up to 15 | One per second |
| Multibox (Faster Response) | Up to 30 | One per second |

Both Multibox choices pause **XIris Graphics** in the background. Switch back and XIris requests a new picture on the next update with your graphics settings restored. For more frequent game updates in the background, try **Multibox (Faster Response)**. It can use more CPU.

To draw every background update again, choose a number or **Same as Max FPS**. For example, **15 FPS** draws up to 15 pictures a second, while **Multibox** draws just one at the same update rate. Neither changes the active window's drawing limit.

**Custom** appears when the background update and drawing limits don't match any choice in the table. It only describes your settings. Use [chat](#set-it-from-chat) or [`xiris.ini`](#set-defaults-at-startup) to set other combinations.

**Max FPS** defaults to **Match Display** and also caps background updates. Existing settings keep their values. The FPS counter shows measured rates. **FPS** counts game updates and **Render** counts pictures when drawing is limited. With Multibox you might see **FPS 15** and **Render 1**. Actual rates can fall below the limits under load.

## What happens to graphics and loading?

When you limit background drawing with either Multibox choice, chat or `xiris.ini`, XIris pauses its graphics while the game is in the background. You may see the game's original graphics there. The pause leaves the saved Look and helper startup preference intact. HDR and diagnostic views can prevent the pause.

With XIris timing active, drawing limits apply in the game world. VR and Frame Generation suspend them. XIris defers to supported external timing tools when they take over. The panel reports when XIris timing is unavailable.

Outside the world, XIris draws every update. When **both** background limits are numeric, a low background update limit can rise temporarily while loading.

- On the first login, it can rise to 60 until the first player or world detection, for at most 90 seconds.
- Once a player or world has been seen, the limit can rise to 30 while outside the world, including zone transitions and character selection. A zone change does not restart the login window.

**Max FPS** still applies. These adjustments leave the saved values unchanged. A teleport that stays in the world may never use the loading behavior.

### Troubleshooting missing graphics

The scene and model optimizations are set up at device creation so you can switch limits later. They act only on updates that skip a picture. If XIris cannot identify a supported path, it leaves that work to the game. The UI optimization applies to an intermediate UI surface only after XIris identifies its role.

If a layer is missing on the next visible frame, try **Same as Max FPS** first. If you also limited drawing in the active window, use `//xiris fps render off` to clear that limit. To narrow it down, set one of `native.render_skip_scene`, `native.render_skip_models` or `native.render_skip_ui` to `0` in `xiris.ini` and restart. Each defaults to `1`. Report the setting that made a difference, the active and background limits, and whether the window was minimized.

## Set it from chat

Each command changes just one limit. With the XIris add-on loaded in Windower, these two commands together select **Multibox** for the current character. Ashita uses a single slash.

```text
//xiris fps background 15
//xiris fps renderbg 1
```

With Windower's Send and XIris add-ons loaded on each client, use `//send @all xiris fps background 15` and `//send @all xiris fps renderbg 1`. This reaches all clients receiving Send messages, including the sender. For 30/1, change only the first value to 30.

For a custom pair, try `//xiris fps background 15` and `//xiris fps renderbg 5`. The game can now update 15 times and draw five pictures a second in the background. **Background FPS** shows **Custom**.

- `//xiris fps renderbg off` draws every background update. `//xiris fps background off` removes the separate background update limit. Together they restore **Same as Max FPS**.
- `//xiris fps render 30` limits drawing in the active window to 30 frames per second. `//xiris fps render off` restores drawing on every active update.
- `//xiris fps` toggles the counter. See [Settings](SETTINGS.md) for accepted values and the switches for individual drawing optimizations.

## Set defaults at startup

For **Multibox** with **Max FPS** set to 60 and a picture on every active update, set these entries in `xiris.ini`. A character's saved values take precedence once loaded.

```ini
native.fps_limit = 60
native.render_fps = off
native.fps_background = 15
native.render_background = 1
```

To check the change, switch windows with the counter visible, return, move the camera and open a menu. Repeat after zoning and after restarting. Compare CPU, GPU and the response of the other clients separately. A higher game update limit can cost more CPU even when it draws fewer pictures.

See [field tests and limitations](FRAME-RATE-TESTS.md) and [credits](../THIRD_PARTY_NOTICES.md#contributed).
