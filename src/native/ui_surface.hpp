#pragma once
#include <cstdint>

namespace xi12::native {
// A picture must establish a single world -> UI -> backbuffer chain in order.
// Only lifetime IDs survive Present. Never retain an Image or match by size.
struct UiSurface {
    uint64_t confirmed = 0, candidate = 0;
    bool overlay = false, composite = false, ambiguous = false;

    void world_copy(uint64_t id) {
        if (candidate && candidate != id) ambiguous = true;
        candidate = id;
        overlay = composite = false;
    }
    void quad(uint64_t id) {
        if (candidate && candidate == id) overlay = true;
    }
    void backbuffer_draw(uint64_t source) {
        if (overlay && candidate == source) composite = true;
    }
    void other_use(uint64_t id) {
        if (!id) return;
        if (id == candidate) ambiguous = true;
        if (id == confirmed) confirmed = 0;
    }
    void finish_picture() {
        const auto next = composite && !ambiguous ? candidate : 0;
        *this = {};
        confirmed = next;
    }
    bool matches(uint64_t id) const { return confirmed && id == confirmed; }
};
}
