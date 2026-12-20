#pragma once
// Every lamp of the game's zones, by its place: its light's full strength by how high it stands over the floor (Mamook's
// torches: near the game's own, over three times that; look's lamps_flames), and the lamps no data file places a picture of, a lantern's or a crystal's model alone, which the game
// leaves dark. Made by a tool from the zone files (lamp_places.inl); coordinates as the game has them (+y down).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
namespace xi12::native {
// A place in tenths of a unit, the strength in tenths (0: a spare on a shelf, never lit), and what stands there: 0 a lamp
// the zone places a picture of (LampFlame), kInHearth such a fire in a fireplace (strength 0 there: its kind's), else
// kLampModels[model - 1], a model alone.
inline constexpr uint8_t kInHearth = 255;
struct LampPlace {
    int16_t x, y, z; uint8_t strength, model;
    bool alone() const { return model && model != kInHearth; }
};
inline constexpr LampPlace kLampPlaces[]{
#define LAMP_PLACE_ROWS
#include "lamp_places.inl"
#undef LAMP_PLACE_ROWS
};
struct LampPlaceZone { int16_t zone; uint16_t first, count; };
inline constexpr LampPlaceZone kLampPlaceZones[]{
#define LAMP_PLACE_ZONES
#include "lamp_places.inl"
#undef LAMP_PLACE_ZONES
};
// A lamp that is a model alone: its name in the zone files, what it is called, how wide it is (nothing in that ball blocks
// its light) and its light's colour where the game has none there.
struct LampModel { char name[17]; const char *kind; float width, colour[3]; };
inline constexpr LampModel kLampModels[]{
#define LAMP_PLACE_MODELS
#include "lamp_places.inl"
#undef LAMP_PLACE_MODELS
};
// (a zone's rows)
struct LampPlaces {
    const LampPlace *first = nullptr; size_t count = 0;
    const LampPlace *begin() const { return first; }
    const LampPlace *end() const { return first + count; }
    size_t size() const { return count; }
    bool empty() const { return !count; }
};
inline LampPlaces lamp_places_in(int zone) {
    for (const LampPlaceZone &z : kLampPlaceZones) if (z.zone == zone) return {kLampPlaces + z.first, z.count};
    return {};
}
// The zone's lamp with a picture nearest to a flame, within 2 units; null: none.
inline const LampPlace *lamp_place_at(const LampPlaces & zone, float x, float y, float z) {
    const LampPlace *best = nullptr; float least = 4.f;
    for (const LampPlace &p : zone) {
        if (p.alone()) continue;
        const float dx = p.x * .1f - x, dy = p.y * .1f - y, dz = p.z * .1f - z, d = dx * dx + dy * dy + dz * dz;
        if (d <= least) { least = d; best = &p; }
    }
    return best;
}
// (a listed lamp's light reaches two units more than it is strong)
inline float lamp_place_reach(float strength) { return strength + 2.f; }
// A model's name as the game holds it: 16 characters, spaces after it.
inline bool lamp_model_named(const char *name, const char *held) {
    const size_t n = std::strlen(name);
    return !std::strncmp(name, held, n) && (n == 16 || held[n] == ' ' || held[n] == 0);
}
}
