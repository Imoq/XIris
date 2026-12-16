# For plugin authors

- [Outlines around characters](#outlines-around-characters)
- [Clicks on the settings panel](#clicks-on-the-settings-panel)
- [Typing in the settings panel](#typing-in-the-settings-panel)

## Outlines around characters

XIris draws characters itself, so a plugin that outlines characters by hooking the game's own drawing finds nothing to
hook. Instead it can hand XIris a list each frame, and XIris draws the outlines.

`d3d8.dll` exports one function. The header is [`src/native/xiris_outline_api.h`](../src/native/xiris_outline_api.h):

```cpp
struct XIrisActorOutline {
    uint32_t actor;      // the character's actor pointer, as a number (XIris never reads through it)
    uint32_t serverId;   // its server id; both must match
    uint32_t argb;       // the outline's colour; alpha is its opacity
    float pixels;        // how far out it reaches, in pixels of the game's window (0 to 16)
    uint32_t samples;    // how many copies round the circle (1 to 16): more is rounder
};
void __cdecl XIrisSetActorOutlinesV1(const char *source, const XIrisActorOutline *entries, uint32_t count);
```

- Find it with `GetProcAddress(GetModuleHandleW(L"d3d8.dll"), "XIrisSetActorOutlinesV1")`. Without XIris it is not there.
- Each frame, call it with your name as `source` and every character you want outlined. XIris copies the list.
- Each caller's list is kept apart, so several plugins can use it at once. A count of 0 clears your list. A list that is
  not sent again goes away after two frames.
- XIris draws the outline as a plugin would on the game's own renderer: the body copied `pixels` away in `samples`
  directions, never over the body itself or over anything in front of it. It goes under names and the game's interface.

Limits:
- Only characters XIris draws itself, only on the screen (not in the headset), and only with XIris Graphics on.
- Every outline in a frame uses the largest `pixels` and `samples` any entry asks for. Colours and opacity are per
  character.
- If two plugins outline the same character, the one that sent its list first is used.
- Up to 8 callers, and up to 4096 entries in a list.

An Ashita add-on can call it too, through LuaJIT's `ffi` (`ffi.load('d3d8')` returns the loaded `d3d8.dll`).

The interface comes from benjaminrclayton's [pull request #137](https://github.com/KraturLabs/XIris/pull/137), written
for HeadsUp.

## Clicks on the settings panel

XIris draws its settings panel itself, so Ashita's ImGui does not know when the mouse is over it
(`io.WantCaptureMouse` stays false). An add-on that acts on clicks in the world, or keeps them from the game, can ask
XIris instead. This works with XIris 1.0.9 and later, whether or not XIris's own add-on is loaded, and stays as it is
here: other add-ons use it.

1. `d3d8.dll` exports `int __cdecl xi12_look_command(const char *line)`. Find it with `GetProcAddress`; without XIris it
   is not there.
2. Call it with `"panel mouse-file"`. 0 means there is no panel (XIris 1.0.8 and before, or the game is still starting):
   ask again later.
3. From the next frame XIris keeps a file, `look-command-<process id>.txt.mouse`, holding one character: `1` while the
   panel has the mouse, `0` while it does not. It is in `xiris\commands\` beside `d3d8.dll` (up to 1.0.14: beside
   `d3d8.dll` itself). The environment variable `XIRIS_DIR` holds that folder, with its last backslash.
4. While it says `1`, leave presses and the wheel alone: neither act on them nor block them. The release of a press the
   panel had is the panel's too, wherever the mouse is by then.

XIris removes the file when the game closes its graphics device. If it is gone, ask again.

After 1.0.17, under Ashita, most add-ons need none of this: XIris takes the panel's presses, their releases and the wheel
before Ashita's `mouse` event and its ImGui see them. The file still works as above.

## Typing in the settings panel

After 1.0.17 the panel has text boxes. While one is being typed in, XIris takes the keys before Ashita does: your `key`,
`key_data` and `key_state` events and Ashita's ImGui see none of them, so there is nothing to do. A key held from before
stays yours until it is let go, and Alt with another key is passed on as always.

Only the keyboard itself still shows them: an add-on that starts something from `GetAsyncKeyState` acts while the player
types. Start it from Ashita's key events instead.
