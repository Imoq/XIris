#include "report.hpp"
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <cstring>

namespace xi12::panel {
namespace {
std::string file_version(const wchar_t *path) {
    std::vector<char> info(GetFileVersionInfoSizeW(path, nullptr));
    VS_FIXEDFILEINFO *f = nullptr;
    UINT size = 0;
    if (info.empty() || !GetFileVersionInfoW(path, 0, DWORD(info.size()), info.data()) ||
        !VerQueryValueW(info.data(), L"\\", reinterpret_cast<void **>(&f), &size) || !f || !(f->dwFileVersionMS | f->dwFileVersionLS)) return "";
    char s[64];
    snprintf(s, sizeof s, " %u.%u.%u.%u", HIWORD(f->dwFileVersionMS), LOWORD(f->dwFileVersionMS), HIWORD(f->dwFileVersionLS), LOWORD(f->dwFileVersionLS));
    return s;
}
std::string narrow(const std::wstring &w) {
    std::string s(w.size() * 3, '\0');
    s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr));
    return s;
}
}

Loaded loaded_now() {
    Loaded out;
    static HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) return out;
    for (size_t i = 0, n = (std::min)(size_t(bytes) / sizeof(HMODULE), _countof(modules)); i < n; ++i) {
        wchar_t path[MAX_PATH];
        const DWORD length = GetModuleFileNameW(modules[i], path, MAX_PATH);
        if (!length || length >= MAX_PATH) continue;
        const std::wstring file = path;
        const size_t slash = file.find_last_of(L"\\/");
        if (slash == std::wstring::npos || !slash) continue;
        const std::wstring dir = file.substr(0, slash), name = file.substr(slash + 1);
        const std::wstring in = dir.substr(dir.find_last_of(L"\\/") + 1);
        if (!_wcsicmp(name.c_str(), L"Ashita.dll")) out.launcher = "Ashita" + file_version(path);
        else if (!_wcsicmp(name.c_str(), L"Hook.dll")) {   // (Windower's, as look_settings.cpp's find_windower)
            const std::wstring exe = dir + L"\\Windower.exe";
            if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) out.launcher = "Windower" + file_version(exe.c_str());
        } else if (!_wcsicmp(in.c_str(), L"plugins") || !_wcsicmp(in.c_str(), L"polplugins"))
            out.plugins.push_back(narrow(name.substr(0, name.find_last_of(L'.'))) + file_version(path));
    }
    std::sort(out.plugins.begin(), out.plugins.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    return out;
}

std::vector<Cost> frame_costs(const Values &v) {
    static const struct { const char *key; Cost cost; } kinds[] = {
        { "state_cost_light", { "Lighting", 0, 0xFFFF9BA7,
            "Sun and moon, lamps, spells, global illumination, ambient occlusion and path tracing." } }, { "state_cost_reflect", { "Reflections", 0, 0xFFC9B64F,
            "Ray-traced reflections on water and surfaces." } },
        { "state_cost_upscale", { "Upscaling", 0, 0xFF5BB8F2,
            "DLSS or FSR, with the grain remover where it is theirs." } }, { "state_cost_dlss5", { "DLSS 5", 0, 0xFF7BC96F,
            "DLSS 5's own pass." } },
        { "state_cost_framegen", { "Frame Generation", 0, 0xFFB48CE8,
            "Making the frames between the game's own." } }, { "state_cost_world", { "The Game", 0, 0xFFD0AA86,
            "Drawing the game itself: scenery, characters, effects, menus and text. XIris does not change the menus, but the graphics card still draws them." } },
        { "state_cost_other", { "Other", 0, 0xFF8A8A8A,
            "Small steps between the rest." } } };
    std::vector<Cost> out;
    for (const auto &k : kinds)
        if (const double ms = num(v, k.key); ms >= 0.05) out.push_back(k.cost), out.back().ms = ms;
    std::stable_sort(out.begin(), out.end(), [](const Cost &a, const Cost &b) { return a.ms > b.ms; });
    return out;
}
const char *frame_limit(const Values &v) {
    const auto it = v.find("state_cost_limit");
    const std::string by = it == v.end() ? "" : it->second;
    return by == "card" ? "Held back by the graphics card" : by == "fps" ? "Held by the FPS limit" : by == "framegen" ? "Held by Frame Generation" :
           by == "vsync" ? "Held by V-Sync" :
           by == "processor" ? "Held back by the processor" : "";
}

std::string system_name() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (const auto wine = reinterpret_cast<const char *(__cdecl *)()>(GetProcAddress(ntdll, "wine_get_version"))) return std::string("Wine ") + wine();
    OSVERSIONINFOW v{ sizeof v };
    const auto get = reinterpret_cast<LONG(WINAPI *)(OSVERSIONINFOW *)>(GetProcAddress(ntdll, "RtlGetVersion"));   // (GetVersionEx names the version the game was made for)
    if (!get || get(&v)) return "Windows";
    char s[64];
    if (v.dwMajorVersion == 10) snprintf(s, sizeof s, "Windows %d (build %lu)", v.dwBuildNumber >= 22000 ? 11 : 10, v.dwBuildNumber);
    else snprintf(s, sizeof s, "Windows %lu.%lu (build %lu)", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    return s;
}

std::string report_text(const std::string &version, const std::string &system, const Loaded &game, const std::string &addons,
                        const std::vector<std::pair<std::string, std::string>> &start, const Values &v) {
    const auto get = [&](const std::string &k) { const auto it = v.find(k); return it == v.end() ? std::string() : it->second; };
    const auto list = [](const std::vector<std::string> &all) {
        std::string s;
        for (const auto &x : all) s += (s.empty() ? "" : ", ") + x;
        return s.empty() ? std::string("none") : s;
    };
    const auto count = [](const std::vector<std::string> &all) { return " (" + std::to_string(all.size()) + "): "; };
    static const char *const LIGHT[] = { "Off", "Shadow Maps", "Ray Tracing", "Path Tracing" };
    static const char *const PRESET[] = { "Custom", "Low", "Medium", "High", "Ultra" };
    const int preset = int(num(v, "preset"));
    std::string s = "XIris " + version + "\n";
    s += "Launcher: " + (game.launcher.empty() ? std::string("none found") : game.launcher) + "\n";
    s += "System: " + system + "\n";
    s += "Graphics card: " + get("state_card") + "\n";
    s += "Picture: window " + get("state_window") + ", world " + get("state_world") + ", HDR " + (num(v, "hdr") ? "on" : "off") +
         (num(v, "state_vr") ? ", in the headset" : "") + "\n";
    s += std::string("Lighting: ") + (num(v, "look") ? LIGHT[std::clamp(lighting(v), 0, 3)] : "XIris Graphics off") +
         ", preset " + PRESET[preset >= 1 && preset <= 4 ? preset : 0] + "\n";
    if (const std::string zone = get("state_zone"); !zone.empty()) s += "Zone number: " + zone + "\n";

    std::vector<std::string> all;
    char ms[64];
    for (const Cost &c : frame_costs(v)) snprintf(ms, sizeof ms, "%s %.1f", c.name, c.ms), all.push_back(ms);
    if (!all.empty()) {
        snprintf(ms, sizeof ms, "Frame time: %.1f ms, graphics card %.1f ms (", num(v, "state_cost_frame"), num(v, "state_cost_card"));
        s += ms + list(all) + ")" + (*frame_limit(v) ? std::string(", ") + frame_limit(v) : "") + "\n";
        all.clear();
    }
    for (const auto &k : order())
        if (changed(v, k)) all.push_back(k + "=" + get(k));
    s += "Changed settings" + count(all) + list(all) + "\n";
    all.clear();
    for (const auto &[k, x] : start) all.push_back(k + "=" + x);
    if (!all.empty()) s += "In xiris.ini: " + list(all) + "\n";
    all.clear();
    for (const char *k : { "look_reason", "fallback", "helper_why", "rt_why", "dlss_why", "fsr_why", "framegen_why", "dlss5_why", "timing_why", "zone_notice", "memory_notice" })
        if (const std::string why = get(std::string("state_") + k); !why.empty()) all.push_back(std::string(k) + ": " + why);
    if (!all.empty()) s += "XIris says: " + list(all) + "\n";

    if (!game.launcher.empty()) s += "Plugins" + count(game.plugins) + list(game.plugins) + "\n";
    all.clear();
    for (size_t at = 0; at < addons.size();) {
        const size_t end = (std::min)(addons.find('|', at), addons.size());
        if (end > at) all.push_back(addons.substr(at, end - at));
        at = end + 1;
    }
    if (!all.empty()) s += "Add-ons" + count(all) + list(all) + "\n";
    else if (!game.launcher.compare(0, 8, "Windower")) s += "Add-ons: not known (type //lua list in the game and add a picture of it)\n";
    else if (!game.launcher.empty()) s += "Add-ons: not known (type /addon list in the game and add a picture of it)\n";
    return s;
}
}
