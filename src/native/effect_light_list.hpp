// This frame's light from the game's effects (effect_lights.inl), kept as a list: each counted draw joins a light or
// starts one; then each takes the colour the effects add round it on the screen. Apart from the game, so the rules are
// checked offline (tests/effect-lights-test.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace xi12::native {

// `source`: 0 for a spell's (an action's) light; for a glow's, the game's script that runs it (one a character).
// `actors`: its script's caster and target (the first draw's), whose body nearest the light lets it through.
struct EffectLight { float at[3]{}, colour[3]{}, weight = 0; uint32_t kind = 0; uintptr_t source = 0; uintptr_t actors[2]{}; };

inline float effect_light_distance2(const EffectLight &l, const float eye[3]) {
    float d = 0;
    for (int i = 0; i < 3; ++i) d += (l.at[i] - eye[i]) * (l.at[i] - eye[i]);
    return d;
}

// One draw at `at`, its colour times `amount`. A spell's draw joins a spell's light within 1.5 units of it (one effect's
// pieces as one light, where they were drawn); a glow's joins only its own glow's light, wherever it is, so two
// characters side by side keep a light each, and a glow and a spell never become one. A new light past `most` takes the
// place of the light farthest from the eye when it is nearer than that one, else it is left out: what is near the
// camera keeps its light, whatever was drawn first.
inline void effect_light_add(std::vector<EffectLight> &lights, const float at[3], const float colour[3], float amount,
                             uint32_t kind, uintptr_t source, const float eye[3], size_t most, const uintptr_t *actors = nullptr) {
    for (auto &l : lights) {
        if (l.source != source) continue;
        const float dx = l.at[0] - at[0], dy = l.at[1] - at[1], dz = l.at[2] - at[2];
        if (!source && dx * dx + dy * dy + dz * dz > 1.5f * 1.5f) continue;
        const float w = l.weight + amount;
        for (int i = 0; i < 3; ++i) {
            l.at[i] = (l.at[i] * l.weight + at[i] * amount) / w;
            l.colour[i] += colour[i] * amount;
        }
        l.weight = w;
        return;
    }
    EffectLight added;
    for (int i = 0; i < 3; ++i) added.at[i] = at[i], added.colour[i] = colour[i] * amount;
    added.weight = amount, added.kind = kind, added.source = source;
    if (actors) added.actors[0] = actors[0], added.actors[1] = actors[1];
    if (lights.size() < most) { lights.push_back(added); return; }
    if (lights.empty()) return;
    size_t farthest = 0;
    for (size_t i = 1; i < lights.size(); ++i)
        if (effect_light_distance2(lights[i], eye) > effect_light_distance2(lights[farthest], eye)) farthest = i;
    if (effect_light_distance2(added, eye) < effect_light_distance2(lights[farthest], eye)) lights[farthest] = added;
}

// What the game's effects added to the picture round a light, measured on the screen (LookPasses::tint, a few frames
// late): where in the world, the sum of what they added over `samples` pixels.
struct EffectScreenColour { float at[3]{}, rgb[3]{}, samples = 0; };

// Each light's colour turned toward what was measured nearest it (within 1.5 units): the colour the player sees there,
// not the mean of the pieces' textures, where a spell's casting effect (black magic's violet haze) outweighed what the
// spell itself shows. Below 0.01 added it keeps its own colour; from 0.07 it takes the screen's; between, a mix. Its
// brightest channel is kept, so its strength (effect_lights_slot) stays as it was.
inline void effect_light_screen_colour(std::vector<EffectLight> &lights, const std::vector<EffectScreenColour> &seen) {
    for (auto &l : lights) {
        if (l.source & 1) continue;   // (a body's second light, effect_body_part: what is seen there is the first's too)
        const EffectScreenColour *best = nullptr;
        float near2 = 1.5f * 1.5f;
        for (const auto &t : seen) {
            const float dx = t.at[0] - l.at[0], dy = t.at[1] - l.at[1], dz = t.at[2] - l.at[2], d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < near2) near2 = d2, best = &t;
        }
        if (!best || !(best->samples > 0)) continue;
        float avg[3], seen_most = 0, most = 0;
        for (int i = 0; i < 3; ++i) {
            avg[i] = best->rgb[i] / best->samples;
            seen_most = avg[i] > seen_most ? avg[i] : seen_most;
            most = l.colour[i] > most ? l.colour[i] : most;
        }
        if (!(seen_most > 0.01f) || !(most > 0)) continue;
        float k = (seen_most - 0.01f) / 0.06f;
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        float c[3], c_most = 0;
        for (int i = 0; i < 3; ++i) {
            c[i] = l.colour[i] / most * (1 - k) + avg[i] / seen_most * k;
            c_most = c[i] > c_most ? c[i] : c_most;
        }
        if (!(c_most > 0)) continue;
        for (int i = 0; i < 3; ++i) l.colour[i] = c[i] / c_most * most;
    }
}

}  // namespace xi12::native
