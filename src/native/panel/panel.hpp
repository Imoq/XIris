#pragma once
// The settings panel, drawn by the renderer itself over the game: the same panel under Ashita, under Windower and with
// neither. Its pages and rows are panel_rows.cpp's; it changes settings through the renderer's own commands
// (xi12_look_command) and reads them back from its values (xi12_look_values), as the add-ons did. The add-ons only pass
// "/xiris" on ("panel ..." commands) and say which character is logged in, so each keeps their own settings; without
// them the renderer finds the character in the game itself (in_world).
//
// Drawing: ImGui, through the device's own Direct3D 8 calls at the start of Present (device.cpp draw_panel), so it lands
// where Ashita's and Windower's own overlays do, the headset's menu panel included. Input: the game window's mouse
// messages as FFXI's own message loop takes them (its import of PeekMessageA), where those for the panel are kept from
// the game; what is typed in it, off the game's own keyboard (panel_keys.hpp).
#include <windows.h>
#include <string>

struct ImDrawData;

namespace xi12::panel {
// At CreateDevice: the game's window and the folder beside d3d8.dll (settings in its xiris\settings\).
void init(HWND window, const std::wstring &dll_folder);
void shutdown();
// Once a frame at Present, the interface `width` x `height` pixels (the back buffer): this frame's windows, or nullptr when
// none shows (nothing is drawn or read then).
// The private pilot passes a counter on held updates only. Set to one if an otherwise visible
// overlay needed no ImGui frame, zero when nothing showed or input or the panel needed a full frame.
ImDrawData *frame(unsigned width, unsigned height, unsigned *skipped_overlay = nullptr);
// "panel ..." (xi12_look_command, without "panel"): 1 when understood. Done at the next frame, whatever thread asks.
//   ""  open or close         "hide"  close          "<page word>"  open on a page ("light", "lamps", "vr", ...)
//   "find <words>"  open on the settings they find
//   "on", "off" (or "graphics on|off"), "cel on|off", "pt on|off", "preset off|low|medium|high|ultra": that setting, kept
//   "fps"  the FPS counter    "character <name>"     the character logged in (their saved settings)
//   "mouse-file"  keep the file that says whether the panel has the mouse (docs/PLUGINS.md: other add-ons use it)
//   "addons <name version>|<name version>|..."  the add-ons loaded in the game (for Copy Report Info)
//   "import <folder>"  the settings an older add-on saved there (settings.txt, characters\*.txt), where none are here yet
int command(const char *words);
// Each frame before frame(), on its thread: your character in the game, by server id (0: not in the world) and name. A
// character not seen before gets their saved settings here, with no add-on; a name an add-on gave for them goes first.
void in_world(uint32_t id, const char *name);
// A character has logged in and what they saved has been sent to the renderer: from then the look in use is a
// player's (before the first login it is XIris's start look).
bool character_applied();
// Renderer thread only, before deciding whether to present the background window.
bool is_open();
// Private pilot, renderer thread only. Revocation disarms the current device
// without changing the saved choice. A previously offered control stays visible
// but disabled until the next device. Check the real player before arming.
void background_trial_available(bool allowed);
bool background_trial_matches(const char *name);
bool background_trial_enabled();
}
