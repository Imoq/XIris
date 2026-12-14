#pragma once
// The lamp reach check's labels (look_helper.inl writes them each frame, the panel draws them): each flame-first lamp lit
// near the camera, at its flame's place on the screen (x, y: shares of the width and height, 0 to 1), with its kind,
// size, reach and strength.
#include <mutex>
#include <string>
#include <vector>

namespace xi12::native {
struct LampLabel { float x, y; std::string text; };
inline std::mutex lamp_labels_mutex;
inline std::vector<LampLabel> lamp_labels;
inline unsigned long long lamp_labels_at = 0;   // GetTickCount64 when written: older than half a second, none drawn
}
