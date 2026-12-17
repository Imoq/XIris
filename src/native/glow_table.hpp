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
// blocks it), how near two pictures are one light, and whether it is lit by night alone.
struct GlowLight { const char *name; float reach, power, rise, width, apart; bool night; };
inline constexpr GlowLight kGlows[]{
    {"magic", 7, 1.5f, 1.2f, 2, 3, false}, {"crystal", 8, 4, 0, 3, 2, false}, {"window", 5, 1.5f, 0, 1.5f, 2.5f, true},
    {"glowing plant", 4, 1.5f, 0.3f, 1, 2.5f, false}, {"lava", 14, 5, 2.5f, 2, 12, false},
};
inline const GlowKindName *glow_kind_of(uint32_t shown, bool sheet, uint32_t folder) { return placed_kind_in(kGlowKinds, shown, sheet, folder); }
}
