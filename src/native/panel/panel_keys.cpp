#include "panel_keys.hpp"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include "xi.hpp"
#include "imgui.h"
#include <atomic>
#include <mutex>
#include <vector>

namespace xi12::panel {
namespace {
std::atomic<bool> typing{false};
struct Key { unsigned scan; bool down; };   // scan: DirectInput's number for the key (DIK_*)
std::mutex key_mutex;
std::vector<Key> typed;

// A key held from before typing began stays the game's until it is let go; one pressed while typing is hidden from the game
// until it is let go, also when typing has ended meanwhile (the Enter that ended it).
using GetState = HRESULT(STDMETHODCALLTYPE *)(IDirectInputDevice8A *, DWORD, LPVOID);
using GetData = HRESULT(STDMETHODCALLTYPE *)(IDirectInputDevice8A *, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
GetState game_state = nullptr;
GetData game_data = nullptr;
void **methods = nullptr;                // the device class's, in dinput8.dll
std::atomic<void *> keyboard{nullptr};   // the device last read as a keyboard (256 keys)
HRESULT STDMETHODCALLTYPE read_state(IDirectInputDevice8A *d, DWORD size, LPVOID out) {
    const HRESULT r = game_state(d, size, out);
    if (size != 256 || FAILED(r) || !out) return r;
    keyboard = d;
    static bool hidden[256] = {}, held[256] = {};
    const bool on = typing.load();
    BYTE *keys = static_cast<BYTE *>(out);
    for (int i = 0; i < 256; ++i) {
        if (!(keys[i] & 0x80)) { hidden[i] = held[i] = false; continue; }
        if (!hidden[i] && !held[i]) (on ? hidden : held)[i] = true;
        if (hidden[i]) keys[i] = 0;
    }
    return r;
}
HRESULT STDMETHODCALLTYPE read_data(IDirectInputDevice8A *d, DWORD size, LPDIDEVICEOBJECTDATA list, LPDWORD count, DWORD flags) {
    const HRESULT r = game_data(d, size, list, count, flags);
    // shortcut: a look that leaves the presses queued (DIGDD_PEEK) is passed as it is; FFXI takes them as it reads them
    if (d != keyboard.load() || FAILED(r) || !list || !count || size != sizeof *list || (flags & DIGDD_PEEK)) return r;
    static bool hidden[256] = {};
    const bool on = typing.load();
    DWORD left = 0;
    for (DWORD i = 0; i < *count; ++i) {
        const unsigned scan = list[i].dwOfs & 255;
        const bool down = (list[i].dwData & 0x80) != 0;
        if (down) hidden[scan] = on;   // (a new press each time: the release of the one before may have gone to another window)
        if (!hidden[scan]) { list[left++] = list[i]; continue; }
        hidden[scan] = down;
        std::lock_guard<std::mutex> lock(key_mutex);
        typed.push_back({ scan, down });
    }
    *count = left;
    return r;
}

void type(unsigned scan, bool shift) {
    if (scan >= DIK_NUMPAD7 && scan <= DIK_DECIMAL) { ImGui::GetIO().AddInputCharacter("789-456+1230."[scan - DIK_NUMPAD7]); return; }
    if ((scan & 0x80) && scan != DIK_DIVIDE) return;
    BYTE keys[256] = {};
    if (shift) keys[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1) keys[VK_CAPITAL] = 1;
    wchar_t w[4] = {};
    if (ToUnicode(MapVirtualKeyW(scan & 0x7F, MAPVK_VSC_TO_VK), scan, keys, w, 4, 0) == 1 && w[0] >= 32) ImGui::GetIO().AddInputCharacterUTF16(w[0]);
}
ImGuiKey named(unsigned scan) {
    switch (scan) {
    case DIK_BACK: return ImGuiKey_Backspace;
    case DIK_DELETE: return ImGuiKey_Delete;
    case DIK_LEFT: return ImGuiKey_LeftArrow;
    case DIK_RIGHT: return ImGuiKey_RightArrow;
    case DIK_UP: return ImGuiKey_UpArrow;
    case DIK_DOWN: return ImGuiKey_DownArrow;
    case DIK_HOME: return ImGuiKey_Home;
    case DIK_END: return ImGuiKey_End;
    case DIK_RETURN: case DIK_NUMPADENTER: return ImGuiKey_Enter;
    case DIK_ESCAPE: return ImGuiKey_Escape;
    default: return ImGuiKey_None;
    }
}
}

bool put_pointer(void **slot, void *value) {
    DWORD was = 0;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_EXECUTE_READWRITE, &was)) return false;
    *slot = value;
    VirtualProtect(slot, sizeof *slot, was, &was);
    return true;
}

// The game's keyboard and one made here have the same methods: the two it reads by are followed there. Made by dinput8.dll's
// own class object: DirectInput8Create is also Ashita's, who takes the last keyboard made through it for the game's, and
// its key binds stop working.
bool follow_game_keyboard() {
    static bool failed = false;
    if (methods || failed) return methods != nullptr;
    const HMODULE dll = GetModuleHandleW(L"dinput8.dll");
    if (!dll) return false;   // (no game: an offline test)
    static const GUID input_class = { 0x25E609E4, 0xB259, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
    static const GUID input_8a = { 0xBF798030, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
    static const GUID system_keyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
    static const GUID class_factory = { 0x00000001, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    const auto classes = reinterpret_cast<HRESULT(WINAPI *)(REFCLSID, REFIID, LPVOID *)>(GetProcAddress(dll, "DllGetClassObject"));
    IClassFactory *factory = nullptr;
    IDirectInput8A *input = nullptr;
    IDirectInputDevice8A *device = nullptr;
    if (classes && SUCCEEDED(classes(input_class, class_factory, reinterpret_cast<void **>(&factory))) &&
        SUCCEEDED(factory->CreateInstance(nullptr, input_8a, reinterpret_cast<void **>(&input))) &&
        SUCCEEDED(input->Initialize(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION)) &&
        SUCCEEDED(input->CreateDevice(system_keyboard, &device, nullptr))) {
        void **table = *reinterpret_cast<void ***>(device);   // (9: GetDeviceState, 10: GetDeviceData)
        game_state = reinterpret_cast<GetState>(table[9]), game_data = reinterpret_cast<GetData>(table[10]);
        if (put_pointer(&table[9], reinterpret_cast<void *>(&read_state))) {
            if (put_pointer(&table[10], reinterpret_cast<void *>(&read_data))) methods = table;
            else put_pointer(&table[9], reinterpret_cast<void *>(game_state));
        }
    }
    if (device) device->Release();
    if (input) input->Release();
    if (factory) factory->Release();
    failed = !methods;
    if (failed) xi12::log("native: panel: the game's keyboard could not be followed: no typing in the panel");
    return methods != nullptr;
}
void unfollow_game_keyboard() {
    typing = false;
    if (!methods) return;
    if (methods[9] == reinterpret_cast<void *>(&read_state)) put_pointer(&methods[9], reinterpret_cast<void *>(game_state));
    if (methods[10] == reinterpret_cast<void *>(&read_data)) put_pointer(&methods[10], reinterpret_cast<void *>(game_data));
    methods = nullptr;   // (game_state and game_data stay: the game's thread may still be inside)
}

void set_typing(bool on) { typing = on; }

void keys_in() {
    static bool shift = false, ctrl = false;
    static unsigned held = 0;   // a letter held down: typed again
    static ULONGLONG again = 0;
    std::vector<Key> now;
    { std::lock_guard<std::mutex> lock(key_mutex); now.swap(typed); }
    ImGuiIO &io = ImGui::GetIO();
    static bool was = false;
    const bool on = typing.load();
    if (was && !on) io.ClearInputKeys(), shift = ctrl = false, held = 0;   // (also when another window takes the keyboard: the releases go there)
    was = on;
    if (!on) return;
    for (const Key &k : now) {
        if (k.scan == DIK_LSHIFT || k.scan == DIK_RSHIFT) { io.AddKeyEvent(ImGuiMod_Shift, shift = k.down); continue; }
        if (k.scan == DIK_LCONTROL || k.scan == DIK_RCONTROL) { io.AddKeyEvent(ImGuiMod_Ctrl, ctrl = k.down); continue; }
        if (!k.down && held == k.scan) held = 0;
        if (const ImGuiKey key = named(k.scan)) { io.AddKeyEvent(key, k.down); continue; }
        if (ctrl || (!k.down && !(k.scan & 0x80))) {   // (select all, copy, paste, cut, undo; a letter's release ends either)
            const UINT vk = MapVirtualKeyW(k.scan & 0x7F, MAPVK_VSC_TO_VK);
            if (vk == 'A' || vk == 'C' || vk == 'V' || vk == 'X' || vk == 'Z') io.AddKeyEvent(ImGuiKey(ImGuiKey_A + (vk - 'A')), k.down);
            continue;
        }
        if (!k.down) continue;
        type(k.scan, shift);
        held = k.scan, again = GetTickCount64() + 400;
    }
    if (held && GetTickCount64() >= again) type(held, shift), again = GetTickCount64() + 40;
}

bool keep_key_message(const MSG &msg) {
    static bool hidden[256] = {};
    const unsigned k = unsigned(msg.wParam) & 255;
    const bool on = typing.load();
    switch (msg.message) {
    case WM_KEYDOWN:
        if (!(msg.lParam & (1 << 30))) hidden[k] = on;   // (a new press, not a held key again)
        return hidden[k];
    case WM_KEYUP: { const bool was = hidden[k]; hidden[k] = false; return was; }
    case WM_CHAR: case WM_DEADCHAR: return on;
    default: return false;   // (Alt and what is pressed with it: as ever)
    }
}
}
