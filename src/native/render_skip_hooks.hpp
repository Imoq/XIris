#pragma once

namespace xi12::native {
struct ClientText;
class Device;

// Installed at device creation. Only the owning game thread can suppress draws.
void install_render_skip(Device *device, ClientText text, bool scene, bool models);
void remove_render_skip(Device *device);
void render_skip_tick(Device *device, bool draw, bool world_picture);
bool scene_was_skipped(Device *device);
}
