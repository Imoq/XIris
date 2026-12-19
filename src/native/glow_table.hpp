#pragma once
// Glowing things that are no lamp (look's lamps_flames): which placed pictures of the zones' scenery are a magic device, a crystal,
// a lit window, a glowing plant or lava, sorted by eye from photographs in the game, and the soft light each gives, in the colour and
// at the place the game draws it.
#include "flame_table.hpp"
namespace xi12::native {
// (as FlameKindName: what it shows and its folder, whether a sheet; then its kind in kGlows)
struct GlowKindName { char name[9]; uint8_t sheet, kind; };
inline constexpr GlowKindName kGlowKinds[]{
#include "glow_table.inl"
};
// Each kind's light: its reach and strength, how far over its picture's place it hangs, how wide it is (nothing in that ball
// blocks it; below 0: on a wall, whose sides do, look_lamps.hlsli's lamp_stop), how near two pictures
// are one light, and whether it is lit by night alone.
struct GlowLight { const char *name; float reach, power, rise, width, apart; bool night; };
inline constexpr GlowLight kGlows[]{
    {"magic", 7, 1.5f, 1.2f, 2, 3, false}, {"crystal", 8, 4, 0, 3, 2, false}, {"window", 5, 1.5f, 0, -1.5f, 2.5f, true},
    {"glowing plant", 4, 1.5f, 0.3f, 1, 2.5f, false}, {"lava", 14, 5, 2.5f, 2, 12, false},
    {"tall glowing plant", 10, 5, 0.3f, 1, 2.5f, false},   // (its flower some 5 units up: its light still reaches the ground)
    {"portal", 16, 10, 0, 3, 4, false}, {"tall glowing flower", 8, 1.5f, 0.3f, 1, 2.5f, false}, {"soft flower", 4, 0.6f, 0.3f, 1, 2.5f, false},
};
// The game's own lights at lava, by eye (December 17, 2026): strengths of 10 and more looked too strong once real. All of
// Ifrit's Cauldron's are lava's and go to 7 at most; one that fills a cavern there (a reach of 40 and more), and those by
// the lava of Halvung and Mount Zhayolm, keep seven tenths of theirs.
inline constexpr int kLavaZone = 205;
inline constexpr float kLavaMost = 7.f;
inline float lava_share(float strength, float reach, int zone) {
    if (!(strength > kLavaMost)) return 1.f;
    return zone == kLavaZone && reach < 40.f ? kLavaMost / strength : strength * .7f < kLavaMost ? kLavaMost / strength : .7f;
}
// The way out from a lit window's wall, by its place in the zone's file; x and z 0 for any other picture. A light in the glass
// itself lights it edge-on, and it half shadows itself, changing with every turn of the camera: kWindowOut stands it clear.
struct WindowSide { int16_t zone, x, y, z, faces; };
inline constexpr WindowSide kWindowSides[]{
#include "window_sides.inl"
};
inline constexpr float kWindowOut = .7f;
inline void window_out(int zone, float x, float y, float z, float &out_x, float &out_z) {
    out_x = out_z = 0;
    for (const WindowSide &w : kWindowSides)
        if (w.zone == zone && std::fabs(w.x * .1f - x) < .11f && std::fabs(w.y * .1f - y) < .11f && std::fabs(w.z * .1f - z) < .11f) {
            out_x = kWindowOut * std::cos(w.faces * .0174533f); out_z = kWindowOut * std::sin(w.faces * .0174533f); return;
        }
}
inline const GlowKindName *glow_kind_of(uint32_t shown, bool sheet, uint32_t folder) { return placed_kind_in(kGlowKinds, shown, sheet, folder); }
}
