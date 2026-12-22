#pragma once
#include "client_discovery.hpp"
#include <cstdint>
#include <string>

namespace xi12::native {
// Smooth motion (game_smooth.cpp): the game's routines that read its tick, each given the step it needs so that it moves
// by a fraction of a 60th of a second, not in whole ones, at any frame rate. game_time.cpp answers the tick functions and
// calls smooth_tick for every reader; everything not listed gets whole 60ths with the rest carried (the game's speed).

// Finds every routine in the loaded client (`ticks`: the two tick functions) and puts its patches in, once for each copy of the game.
// Returns how many routines are in (`present`: how many this client has); `report` names any left out and why.
unsigned smooth_install(ClientText text, uintptr_t app_slot, const uintptr_t (&ticks)[2], unsigned &present, std::string &report);
// Everything found in a copy of the game that is no longer loaded, forgotten: smooth_install then does it anew.
void smooth_forget();
// Finding alone, nothing written (the offline tests): how many of the routines this client has were found.
unsigned smooth_find(ClientText text, const uintptr_t (&ticks)[2], unsigned &present, std::string &report);
// Once a frame, before the game's next frame: this frame's step (`s` in 60ths, a cutscene's speed-up in it; `whole` and the
// carry before it; `real`, the step without the speed-up, which the game's per-frame clocks follow), whether smooth motion is
// on, and `player`, the local player's entity index (-1 not known).
void smooth_frame(double s, double whole, double carry_before, double real, bool on, long player);
// What a reader of the tick gets, by its return address (`esi`: its ESI, which some routines' answers depend on).
float __cdecl smooth_tick(uintptr_t ret, uintptr_t esi);
// The game's calls of the tick function at `tick` go to `entry` from now on (game_time.cpp's jump after it, the function left
// as the game has it): the stubs that end in the game's tick go there too.
void smooth_tick_entry(uintptr_t tick, uintptr_t entry);
// Your character's movement on the frame's own step (only while the camera follows smoothly too), else whole 60ths.
bool smooth_move_real();
// How far a motion of two steps goes on this frame: the game moves it by one a drawn frame, here by one a native frame.
float smooth_pair_step();
// The routines in and on now, of those found.
unsigned smooth_routines_on();
}
