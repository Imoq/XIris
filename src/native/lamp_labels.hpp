#pragma once
// Lights Only's labels (look_helper.inl writes them each frame, the panel draws them): each of our own lights near the
// camera (lamps, crystals, spells and abilities), at its light's place on the screen (x, y: shares of the width and
// height, 0 to 1), with what it is, its reach and its strength.
#include <mutex>
#include <string>
#include <vector>

namespace xi12::native {
struct LampLabel { float x, y; std::string text; };
inline std::mutex lamp_labels_mutex;
inline std::vector<LampLabel> lamp_labels;
inline unsigned long long lamp_labels_at = 0;   // GetTickCount64 when written: older than half a second, none drawn
}
