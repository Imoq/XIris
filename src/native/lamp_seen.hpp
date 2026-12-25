#pragma once
// Whether something you can see stands where one of the game's scenery lights is lit from (Light Halos: a glow in the air
// belongs round a lamp). Over half of the game's lights stand in the open with nothing drawn at them, to light a room or a
// cave (Tavnazian Safehold's red light in the middle of its hall, all 99 of Kuftal Tunnel's): they light as before and
// have no halo. No distance alone tells them apart: a lamp's light hangs 0 to 4 units from it, and a second light can too.
#include <DirectXMath.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace xi12::native {
enum class SeenAs : uint8_t { Lamp, Glow, Other };   // a flame or lamp; a crystal, window, lava and their like; any other picture
struct SeenPicture { DirectX::XMFLOAT3 at; SeenAs as; };
// Smoke, haze and spray by what they show (four characters): drawn, but they do not glow.
inline bool seen_haze(uint32_t shown) {
    for (const char *name : {"kem1", "une1", "utu2", "suih"}) if (!std::memcmp(&shown, name, 4)) return true;
    return false;
}
// `lights`: the zone's scenery lights (this one may be among them). True where the light is a lamp's own (the lamp within 4
// units, and no other light nearer to it), or a lamp or other picture stands within a unit of it, or a glow within 3.
inline bool light_seen(const DirectX::XMFLOAT3 &at, const std::vector<DirectX::XMFLOAT3> &lights, const std::vector<SeenPicture> &pictures) {
    const auto d2 = [](const DirectX::XMFLOAT3 &a, const DirectX::XMFLOAT3 &b) {
        const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z; return x * x + y * y + z * z;
    };
    const SeenPicture *lamp = nullptr; float least = 4.f * 4.f;
    for (const SeenPicture &p : pictures) {
        const float d = d2(p.at, at);
        if (d <= 1.f || (p.as == SeenAs::Glow && d <= 3.f * 3.f)) return true;
        if (p.as == SeenAs::Lamp && d <= least) { least = d; lamp = &p; }
    }
    if (!lamp) return false;
    // (a lamp is several pictures, a flame and its glow, within 2 units of each other: nearer to any of them is nearer to it)
    for (const DirectX::XMFLOAT3 &other : lights) {
        if (d2(other, lamp->at) > 6.f * 6.f || d2(other, at) < 0.01f) continue;
        for (const SeenPicture &p : pictures)
            if (p.as == SeenAs::Lamp && d2(p.at, lamp->at) <= 2.f * 2.f && d2(other, p.at) < least - 0.01f) return false;
    }
    return true;
}
}
