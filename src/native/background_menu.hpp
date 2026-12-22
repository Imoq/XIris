#pragma once
#include <cstdint>
#include <cstring>

namespace xi12::native {
// Only the base command strip while engaged can remain on screen during
// manual background pacing. No prefix matching, no user chat or item text.
struct BackgroundMenu {
    bool command = false;
    char blocked[9]{};

    bool permit(const char (&raw)[16], std::uint32_t status, bool manual) {
        if (!manual || std::memcmp(raw, "menu    ", 8)) return false;
        if (status == 1 && !std::memcmp(raw + 8, "playermo", 8)) {
            command = true;
            return true;
        }
        // Report only the fixed menu identifier. Reject malformed labels.
        for (unsigned i = 0; i < 8; ++i) {
            const char c = raw[8+i];
            if (c == ' ' || !c) break;
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_')) {
                blocked[0] = 0;
                return false;
            }
            blocked[i] = c;
        }
        return false;
    }
};
}
