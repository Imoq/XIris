#include "render_skip_hooks.hpp"
#include "client_discovery.hpp"
#include "game.hpp"
#include "xi.hpp"

namespace xi12::native {
namespace {
using Scene = void (__fastcall *)(void *, void *, int);
using Model = int (__fastcall *)(void *, void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t *, uint32_t *);
Device *owner = nullptr;
SceneDrawSite site{};
game::Detour model;
DWORD game_thread = 0;
bool scene_enabled = false, models_enabled = false;
bool skip_scene = false, skip_models = false, omitted = false;

void __fastcall scene_draw(void *self, void *edx, int draw) {
    if (GetCurrentThreadId() == game_thread && skip_scene && draw) {
        omitted = true;
        draw = 0;
    }
    reinterpret_cast<Scene>(site.entry)(self, edx, draw);
}

int __fastcall model_draw(void *self, void *edx, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
                          uint32_t *vertices, uint32_t *indices) {
    if (GetCurrentThreadId() == game_thread && skip_models && vertices && indices) {
        *vertices = *indices = 0;
        return 0;
    }
    return reinterpret_cast<Model>(model.trampoline)(self, edx, a, b, c, d, vertices, indices);
}

// A rel32 operand need not be aligned. On x86 use one locked compare/exchange,
// refusing a split cache line and leaving any intervening third-party redirect alone.
bool redirect(uintptr_t from, uintptr_t to) {
    const auto call = site.call;
    if (!call || *reinterpret_cast<const uint8_t *>(call) != 0xe8 || ((call + 1) & 63) > 60) return false;
    auto *operand = reinterpret_cast<uint32_t *>(call + 1);
    const uint32_t expected = from - call - 5, replacement = to - call - 5;
    DWORD old;
    if (!VirtualProtect(operand, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    uint32_t found;
    __asm {
        mov ecx, operand
        mov eax, expected
        mov edx, replacement
        lock cmpxchg [ecx], edx
        mov found, eax
    }
    VirtualProtect(operand, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), operand, 4);
    return found == expected;
}
}

void install_render_skip(Device *device, ClientText text, bool scene, bool models) {
    if (!device || owner || (!scene && !models)) return;
    owner = device;
    game_thread = GetCurrentThreadId();
    // A redirect covered by another tool must keep its original destination forever.
    if (scene) {
        if (!site.call) {
            site = discover_scene_draw(text);
            scene_enabled = redirect(site.entry, uintptr_t(&scene_draw));
            if (!scene_enabled) site = {};
        }
        if (scene_enabled) log("native: render skip scene enabled");
        else log("native: render skip scene unavailable, leaving the game in control");
    }
    if (models) {
        const auto entry = discover_model_draw(text);
        models_enabled = !model.installed && entry && game::install(model, entry, reinterpret_cast<void *>(&model_draw), 5);
        if (models_enabled)
            log("native: render skip models enabled");
        else log("native: render skip models unavailable, leaving the game in control");
    }
}

void render_skip_tick(Device *device, bool draw, bool world_picture) {
    if (device != owner) return;
    omitted = false;
    skip_scene = !draw && world_picture && scene_enabled;
    skip_models = !draw && models_enabled;
}

bool scene_was_skipped(Device *device) { return owner == device && omitted; }

void remove_render_skip(Device *device) {
    if (device != owner) return;
    skip_scene = skip_models = omitted = false;
    game_thread = 0;
    owner = nullptr;
    if (scene_enabled && redirect(uintptr_t(&scene_draw), site.entry)) site = {};
    if (models_enabled) game::remove(model);
    scene_enabled = models_enabled = false;
}
}
