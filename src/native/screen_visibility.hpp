#pragma once
#include <cstdint>
#include <d3d12.h>

namespace xi12::native {
class Device;
struct Image;

// The game's screen-rectangle visibility test answered without waiting. The game's own test still
// draws as it always did; only its wait is removed. Its 16 x 16 result picture is copied on the graphics card at each
// test and read back once that frame is done; an asker tested in the previous frame is answered with its latest such
// result (at most 3 frames old) instead of waiting for this frame's. A new asker, an asker not tested in the previous
// frame and every test in a frame where the camera jumped (a cut, never a turn) wait as the game does. Because the game's own drawing makes
// the result, the answer is the game's at any picture size and on any graphics card; it is only one to three frames old.
// Mode 1 answers; mode 2 (audit) always waits, keeps the game's answer and logs how the earlier result compares.
bool install_screen_visibility(Device *device, unsigned mode, bool every_frame);
void remove_screen_visibility(Device *device);
void screen_visibility_frame_end(Device *device);
// Private trial, game thread only. Start a new answer set before each full draw,
// close it in screen_visibility_frame_end, and drop it on every scope exit.
bool background_visibility_ready(Device *device);
void background_visibility_begin(Device *device);
void background_visibility_reset(Device *device);
// The world picture changed size: no result from before this frame is served, as after a camera jump.
void screen_visibility_jump(uint64_t from_frame);
// The test whose own drawing is running now: its rectangle in the scratch picture's pixels (x0, y0, x1, y1, as the game
// passed it). The game tests depth nowhere outside it. False outside a test of ours.
bool screen_visibility_test_rect(const Device *device, float rect[4]);
// Writes the running answer totals per kind to the log (one line set at every look change, so phases compare).
void screen_visibility_log(const char *when);

// A separately scoped visual test may consume its current GPU image without a CPU wait.
// Its rectangle query bypasses the flat answer stream; no eye result enters a native actor word.
using VisualVisibilityReadback = bool (*)(void *, Image &, unsigned);
void visual_visibility_readback(Device *device, VisualVisibilityReadback read, void *context);
// Restoring a query's binding must not reload declaration constants over the
// caller's live shader constants, as an ordinary SetVertexShader would.
void restore_visibility_shader(Device *device,uint32_t shader);

// Image::readback (resources.cpp) of a 16 x 16 picture while a test runs. begin: true when the picture's CPU copy was
// filled with an earlier result and the wait is to be skipped. end: after the waited readback.
bool visibility_readback_begin(Device *device, Image &image, unsigned subresource);
void visibility_readback_end(Device *device, Image &image, unsigned subresource);
}
