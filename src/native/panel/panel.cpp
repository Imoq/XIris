// The settings panel (panel.hpp): what the add-ons' panels did, in the renderer. Each character's settings are kept in
// xiris\settings\characters\<name>.txt beside d3d8.dll and sent again when that character logs in (one with no file of
// their own starts from the look in settings.txt beside it); everything else is the renderer's own start values. Copy
// From takes another character's look (look_from: not their DLSS, frame rate or other settings of this PC's own). Reset
// All Settings puts every setting back to the start values (the renderer's "defaults"); a row's, a section's and a page's
// reset their own (default_<key> in the values). The Diagnostics page also keeps lines of xiris.ini, pasted from
// a reply to a report (start_lines_in). The headset's own settings are the renderer's (vr-settings.ini).
#include "panel.hpp"
#include "panel_i18n.hpp"
#include "panel_keys.hpp"
#include "panel_rows.hpp"
#include "report.hpp"
#include "update_check.hpp"
#include "../look_settings.hpp"
#include "../background_roster.hpp"
#include "../lamp_labels.hpp"
#include "../frame_cost.hpp"
#include "xi.hpp"
#include "file_layout.hpp"
#include "imgui.h"
#include "imgui_internal.h"   // (a slider's typed value, text cut with an ellipsis)
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace xi12::panel {
namespace {
using Saved = std::unordered_map<std::string, std::string>;

std::mutex queue_mutex;
std::vector<std::string> queue;   // commands, run at the next frame (on the render thread)

HWND window = nullptr;
std::wstring folder;   // ...\xiris\settings\ (with its backslash)
std::wstring ini;      // xiris.ini beside d3d8.dll (start_settings)
std::string layout;    // panel-layout.ini there (ImGui's window places), UTF-8
ImGuiContext *context = nullptr;
ImFont *font_en = nullptr, *font_zh = nullptr, *font_ja = nullptr;
float scale_now = 0;
LARGE_INTEGER ticks_per_second{}, last_tick{};

bool open = false;
int page = 0, page_drawn = -1;   // the page shown (pages()), and the one drawn last (another: scrolled to its top)
char query[96] = "";             // the search
bool stale = true;               // the values moved: the rows are made again (shown)
Values values, start_values;   // (start_values: a switch kept in xiris.ini, as it was set since the game started)
ULONGLONG values_at = 0;
Saved saved;
bool applied = false, save_failed = false;
ULONGLONG next_try = 0;
std::string character, copy_from;   // (the character logged in, empty before)
// The private pilot is independent of the look, shared settings codes and xiris.ini.
bool trial_offered = false, trial_checked = false, trial_revoked = false, trial_save_failed = false;
// A revoked offer is still shown for the roster, but it can no longer authorize the renderer.
bool trial_listed() { return (trial_offered || trial_revoked) && xi12::background_allowed(character.c_str()); }
bool trial_visible() { return trial_listed() && character_applied(); }
uint32_t here = 0, seen = 0;        // the character in the world now (in_world's id, 0: none), and the last one whose name was taken
bool told_early = false;            // an add-on named the next character before they were in the world
std::vector<std::string> others_list;
ULONGLONG others_at = 0;
double fps_since = -1;
int fps_frames = 0;
std::string fps_text;
char header_rate[64]{};
std::string addons;   // the launcher's add-ons in the game, as our Ashita add-on says (report.hpp)

// The game window's mouse, as FFXI's own message loop takes it off the queue (the game's thread): queued for ImGui while
// anything shows, and kept from the game while ImGui has it.
std::atomic<bool> active{false}, mouse_taken{false};
struct Event { int button; bool down; float wheel; };
std::mutex event_mutex;
std::vector<Event> events;
char swallowed[3] = {};   // a button whose press the game never saw (1) nor the add-ons (2): its release is kept from the same
// Under Windower the game gets its clicks ahead of the filter here: Windower's add-on keeps them from it instead, by
// this file beside the game's command file ("1" while the panel has the mouse), once it asks for it ("mouse-file").
std::wstring mouse_file_name, mouse_file;
int mouse_written = -1;
void tell_mouse(bool taken) {
    if (mouse_file.empty() || int(taken) == mouse_written) return;
    HANDLE f = CreateFileW(mouse_file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    if (WriteFile(f, taken ? "1" : "0", 1, &n, nullptr) && n == 1) mouse_written = taken;
    CloseHandle(f);
}

const char *const DLSS_NAMES[] = {"Off", "DLAA", "Quality", "Balanced", "Performance"};

std::string value(const std::string &key) { auto it = values.find(key); return it == values.end() ? std::string() : it->second; }
std::string text(double n) { char s[32]; snprintf(s, sizeof s, "%.6g", n); return s; }
bool number(const std::string &s, double &out) {
    if (s.empty()) return false;
    char *end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end && !*end;
}
bool same(const std::string &a, const std::string &b) {
    double x, y;
    return number(a, x) && number(b, y) ? std::fabs(x - y) <= 1e-6 * (std::max)(1.0, std::fabs(x)) : a == b;
}
bool valid_name(const std::string &name) {   // a character's name: it names their file
    if (name.empty() || name.size() > 32) return false;
    for (char c : name) if (!std::isalnum(static_cast<unsigned char>(c))) return false;
    return true;
}
std::wstring wide(const std::string &s, UINT page = CP_UTF8) {
    std::wstring w(s.size(), L'\0');
    w.resize(MultiByteToWideChar(page, 0, s.data(), int(s.size()), w.data(), int(w.size())));
    return w;
}
std::string narrow(const std::wstring &w) {
    std::string s(w.size() * 3, '\0');
    s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr));
    return s;
}

bool send(const std::string &line) { return !line.empty() && xi12_look_command(line.c_str()) != 0; }
bool read_values() {
    static std::vector<char> buffer(16384);
    const unsigned need = xi12_look_values(buffer.data(), unsigned(buffer.size()));
    if (need >= buffer.size()) { buffer.resize(need + 4096); xi12_look_values(buffer.data(), unsigned(buffer.size())); }
    Values v;
    for (const char *p = buffer.data(); *p;) {
        const char *end = std::strchr(p, '\n');
        if (!end) end = p + std::strlen(p);
        if (const char *eq = static_cast<const char *>(std::memchr(p, '=', end - p))) v.emplace(std::string(p, eq), std::string(eq + 1, end));
        p = *end ? end + 1 : end;
    }
    for (const auto &k : order())   // (the panel's own, beside the renderer's)
        if (local(k)) { auto it = saved.find(k); v[k] = it == saved.end() ? local_start(k) : it->second; }
    v["panel_lang"] = text(panel_lang_setting());   // PC-wide: independent of character settings
    v["lighting"] = text(lighting(v));               // (the Lighting choice: the sun's, shadow maps' and path tracing's switches)
    for (const auto &[k, x] : start_values) v[k] = x;
    values = std::move(v), stale = true;
    values_at = GetTickCount64();
    return value("ready") == "1";
}

// A name Windows keeps for a device, in any case: Windows 10 reads Con.txt as the console. Such a character's file is
// Con_.txt (no character's name has a "_", so no other file is named so).
bool device_name(std::string name) {
    for (char &c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
    return name == "CON" || name == "PRN" || name == "AUX" || name == "NUL" ||
           (name.size() == 4 && (!name.compare(0, 3, "COM") || !name.compare(0, 3, "LPT")) && std::isdigit(static_cast<unsigned char>(name[3])));
}
std::wstring character_file(const std::string &name) {
    return folder + L"characters\\" + wide(name) + (device_name(name) ? L"_" : L"") + L".txt";
}
// Like the Home layout, this lives beside the profile. Read only when the
// character or the offer changes. A missing or malformed file never opts in.
std::wstring trial_path() { return character_file(character) + L".30-1"; }
void load_trial() {
    trial_checked = trial_save_failed = false;
    if (!trial_listed()) return;
    HANDLE f = CreateFileW(trial_path().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char b[2]{};
    DWORD n = 0;
    trial_checked = ReadFile(f, b, sizeof b, &n, nullptr) && n == 1 && b[0] == '1';
    CloseHandle(f);
}
// Only the checkbox writes. Use a private temporary file so multiple clients
// never share a writer or expose partial settings. A failed save stays local.
bool save_trial() {
    const auto path = trial_path();
    const auto tmp = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    const bool wrote = WriteFile(f, trial_checked ? "1" : "0", 1, &n, nullptr) && n == 1;
    if (CloseHandle(f) && wrote && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}
// A file from before the lighting choice (no format line): what its values meant then.
void from_older(Saved &s) {
    // Sharpening started at 30 %, now 10 %: the old start moves with it, any other value stays.
    if (const auto it = s.find("sharpen"); it != s.end() && same(it->second, "0.3")) it->second = "0.1";
}
// A file from before one upscaling mode (format 2 or older): path tracing had a mode of its own (traced_dlss, 1 to 4; 0
// "the Upscaling tab's"). With path tracing chosen that mode becomes the Upscaling tab's, so the picture and speed stay.
void one_upscaling_mode(Saved &s, double traced_dlss) {
    const auto has = [&](const char *k) { return s.find(k) != s.end(); };
    const bool pt = num(s, "traced") != 0 && (!has("sun") || num(s, "sun") != 0) && num(s, "sun_maps") == 0;
    if (pt && traced_dlss >= 1 && traced_dlss <= 4) s["dlss"] = text(traced_dlss);
}
// A file from before Effect Lighting's groups (format 3 or older): Spell & Ability Lighting (spell_light) was the strength
// of every effect but weapon glows, so each group it covered keeps it.
void effect_groups(Saved &s) {
    if (const auto it = s.find("spell_light"); it != s.end())
        for (const char *k : { "ability_light", "skill_light", "monster_light", "pet_light", "craft_light" }) s.emplace(k, it->second);
}
// A file from before Volumetric Lighting's 0 % was its off (format 4 or older): it had a switch beside how strong it was
// (`shafts`; below 0: not in the file, so the preset's, on from High).
void volumetric_switch(Saved &s, double shafts) {
    if (shafts < 0) { if (num(s, "preset") < 3) s.erase("shaft_strength"); }
    else if (shafts == 0) s["shaft_strength"] = "0";
    else s.emplace("shaft_strength", "0.5");
}
constexpr int SAVED_FORMAT = 5;   // what a file or a settings code of this XIris means (read_text: what an older one meant)
// Settings as key=value lines (a file's, or a settings code's), into `into`: only remembered keys with numbers.
void read_text(const std::string &lines, Saved &into) {
    int format = 1;
    bool lamps_gi_off = false;   // the switch Lamps & Torches in GI, now Lamp GI Intensity's 0 %
    double traced_dlss = 0;      // path tracing's own upscaling mode, before format 3
    double shafts = -1;          // Volumetric Lighting's switch, before format 5
    for (size_t at = 0; at < lines.size();) {
        size_t end = lines.find('\n', at);
        if (end == std::string::npos) end = lines.size();
        const std::string line = lines.substr(at, end - at);
        at = end + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), v = line.substr(eq + 1);
        v.resize(std::strcspn(v.c_str(), " \t\r\n"));
        double n;
        if (key == "format" && number(v, n)) { format = int(n); continue; }
        // Path tracing's Character Brightness saved before it took in the sun's share (traced_characters): that 1.3 is
        // today's 1, so it comes over divided by 1.3 and the character looks as it did.
        if (key == "traced_characters" && number(v, n)) key = "traced_bodies", v = text(std::clamp(n / 1.3, 0.5, 3.0));
        if (key == "bounce_lamps" && number(v, n) && n == 0) lamps_gi_off = true;
        if (key == "traced_dlss" && number(v, n)) traced_dlss = n;
        if (key == "shafts" && number(v, n)) shafts = n;
        if (remembered(key) && number(v, n)) into[key] = v;
    }
    if (lamps_gi_off) into["bounce_lamp_strength"] = "0";
    if (format < 2) from_older(into);
    if (format < 3) one_upscaling_mode(into, traced_dlss);
    if (format < 4) effect_groups(into);
    if (format < 5) volumetric_switch(into, shafts);
}
bool read_into(const std::wstring &path, Saved &into) {
    FILE *f = _wfopen(path.c_str(), L"r");
    if (!f) return false;
    std::string body;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) body.append(b, n);
    fclose(f);
    read_text(body, into);
    return true;
}
void write_saved() {
    if (character.empty()) return;   // (before login: in use, not saved)
    const std::wstring path = character_file(character), aside = path + L".tmp";
    FILE *f = _wfopen(aside.c_str(), L"w");
    save_failed = !f;   // said in the panel
    if (!f) return;
    fprintf(f, "format=%d\n", SAVED_FORMAT);
    for (const auto &k : order())
        if (auto it = saved.find(k); it != saved.end()) fprintf(f, "%s=%s\n", k.c_str(), it->second.c_str());
    // written aside, then put in place: a game stopped halfway never leaves half a file
    save_failed = fclose(f) != 0 || !MoveFileExW(aside.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
void load_saved(const std::string &name) {
    saved.clear();
    // (a file saved before under the device's own name, where Windows allows one: moved to the name used now, kept if one is there)
    if (device_name(name)) MoveFileExW((folder + L"characters\\" + wide(name) + L".txt").c_str(), character_file(name).c_str(), 0);
    if (read_into(character_file(name), saved)) return;
    Saved old;   // (the look of whichever game wrote that file last, not its DLSS, frame rate or other own settings)
    read_into(folder + L"settings.txt", old);
    saved = look_from(std::move(old), {});
    if (!saved.empty()) write_saved();
}

// A change: sent at once; remembered unless it is a check or a slider still being dragged (remembered when let go).
bool change_ini(const std::vector<std::pair<std::string, std::string>> &lines);
void set(const std::string &key, const std::string &v, bool keep = true) {
    stale = true;
    if (key == "panel_lang") {
        set_panel_lang(int(std::strtod(v.c_str(), nullptr)), true);
        values[key] = text(panel_lang_setting());
        return;
    }
    if (key == "texture_memory") {   // (the game asks before any character is known: kept in xiris.ini, on without a line)
        const bool kept = change_ini({ { "native.texture_memory", v == "0" ? "0" : "" } });
        if (kept) start_values[key] = v;
        start_values["texture_memory_failed"] = kept ? "0" : "1";
        values_at = 0;   // (read again at once)
        return;
    }
    if (local(key)) { values[key] = saved[key] = v; write_saved(); return; }
    if (const auto *lines = headset_actions(key)) { for (const auto &line : *lines) send("headset " + line); return; }
    if (headset(key)) {   // the headset's own: the renderer keeps them (its 'save')
        if (send("headset " + headset_line(key, v))) values[key] = v;
        if (keep) send("headset save");
        return;
    }
    // The Lighting choice: the sun's, shadow maps' and path tracing's switches, each saved as itself.
    if (key == "lighting") {
        for (const auto &[k, x] : lighting_keys(int(std::strtod(v.c_str(), nullptr)))) set(k, x, keep);
        values[key] = text(lighting(values));
        return;
    }
    // A preset of Off (an older word for it) is the Lighting choice's Off: the preset saved before stays.
    if (key == "preset" && std::strtod(v.c_str(), nullptr) == native::LookPresetOff) { set("lighting", "0", keep); return; }
    if (send(command(key, v))) values[key] = v;
    if (key == "preset") after_preset(saved, values);
    if (keep && remembered(key)) { saved[key] = v; write_saved(); }
}
void remember(const std::string &key) {
    if (headset(key)) { send("headset save"); return; }
    if (remembered(key) && values.count(key)) { saved[key] = values[key]; write_saved(); }
}
// A pick in a list or of a mode: sent when it changes the value; the value in use is only remembered (sending a DLSS mode
// again would make DLSS anew). A preset is set either way: Off in use is the sun's switch, not a preset to remember.
void pick(const std::string &key, double v) { if (num(values, key) != v || key == "preset") set(key, text(v)); else remember(key); }
// One setting back to its start value, and no longer saved; the headset's own are left as they are.
void to_default(const std::string &key) {
    if (key == "panel_lang") { set("panel_lang", "0"); return; }
    if (headset(key) || headset_actions(key)) return;
    auto d = values.find("default_" + key);
    const std::string start = local(key) ? local_start(key) : d == values.end() ? std::string() : d->second;
    if (!start.empty() && start != value(key)) set(key, start);
    if (key != "preset" && saved.erase(key)) write_saved();   // (the saved preset stays under Off, as when Off is picked)
}
// Several settings back (a section's, a page's), the file written once.
void reset(const std::vector<std::string> &keys) {
    for (const auto &[k, v] : defaults_of(keys, values)) if (!local(k)) set(k, v, false);
    bool forgot = false;
    for (const std::string &k : keys) {
        if (!local(k) && k != "panel_lang") forgot |= saved.erase(k) > 0;
        else if (changed(values, k)) to_default(k);
    }
    if (forgot) write_saved();
}
void reset_all() {
    send("defaults");
    saved.clear();
    write_saved();
    values_at = 0;   // (read again at once)
}
// Home is separate from the look. A section can have both a whole-section pin
// and individual favourites that survive removing the whole-section pin.
struct Favourite {
    std::string id;
    int column = 0;
    std::vector<std::string> keys; // "*" for the entire section
    bool has(const std::string &key) const {
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }
};
std::vector<Favourite> home;
std::string dragging;
bool home_failed = false;
std::wstring home_path() { return character_file(character) + L".home"; }
void save_home() {
    if (character.empty()) return;
    const auto path = home_path(), tmp = path + L".tmp";
    FILE *f = _wfopen(tmp.c_str(), L"w");
    home_failed = !f;
    if (!f) return;
    for (const auto &card : home) {
        fprintf(f, "%s %d", card.id.c_str(), card.column);
        for (const auto &k : card.keys) fprintf(f, " %s", k.c_str());
        fprintf(f, "\n");
    }
    home_failed = fclose(f) != 0 || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
void load_home() {
    home.clear();
    dragging.clear();
    home_failed = false;
    if (character.empty()) return;
    FILE *f = _wfopen(home_path().c_str(), L"r");
    if (!f) return;
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        std::istringstream in(line);
        Favourite card;
        if (!(in >> card.id >> card.column) || unsigned(card.column) > 1) continue;
        for (std::string k; in >> k;) if (pinnable(card.id, k)) card.keys.push_back(k);   // (not a setting since removed: its card would be empty)
        if (!card.keys.empty()) home.push_back(std::move(card));
    }
    fclose(f);
}
auto favourite(const std::string &id) {
    return std::find_if(home.begin(), home.end(), [&](const Favourite &c) { return c.id == id; });
}
// Apply after drawing, so removing the last pin cannot invalidate the card being drawn.
std::string pin_group, pin_key;
void apply_pin() {
    auto it = favourite(pin_group);
    if (it == home.end()) {
        const auto left = std::count_if(home.begin(), home.end(), [](const Favourite &c) { return !c.column; });
        home.push_back({pin_group, size_t(left) * 2 > home.size() ? 1 : 0, {pin_key}});
    } else if (it->has(pin_key)) {
        it->keys.erase(std::find(it->keys.begin(), it->keys.end(), pin_key));
        if (it->keys.empty()) home.erase(it);
    } else it->keys.push_back(pin_key);
    pin_group.clear();
    save_home();
}

// The character logged in, from the game (in_world) or the add-ons. Every setting goes back to its start value before theirs are sent: what was
// changed before login, or by the character before, is not theirs.
void set_character(const std::string &name) {
    if (name == character) return;
    send("defaults"), values_at = 0;
    character = name, copy_from.clear(), others_at = 0;
    load_trial();
    load_saved(name);
    load_home();
    applied = false, next_try = 0;
    static bool told = false;   // (by now the launcher has loaded its plugins)
    if (!told) {
        told = true;
        const Loaded game = loaded_now();
        std::string plugins;
        for (const auto &p : game.plugins) plugins += (plugins.empty() ? "" : ", ") + p;
        xi12::log("native: launcher: %s; plugins: %s", game.launcher.empty() ? "none found" : game.launcher.c_str(), plugins.c_str());
    }
}
// Once the character is known and the renderer is ready: what they changed before, once, where it is not so already.
void apply_saved(ULONGLONG now) {
    if (applied || character.empty() || now < next_try) return;
    next_try = now + 500;
    if (!read_values()) return;
    for (const auto &k : order()) {
        auto it = saved.find(k);
        if (it == saved.end() || local(k)) continue;
        if (auto v = values.find(k); v != values.end() && same(v->second, it->second)) continue;
        if (send(command(k, it->second))) read_values();   // (a preset moves others)
    }
    applied = true;
}
// Copy From: the other characters with saved settings on this PC (looked at every 2 s while the panel is open).
const std::vector<std::string> &others(ULONGLONG now) {
    if (others_at && now - others_at < 2000) return others_list;
    others_at = now, others_list.clear();
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((folder + L"characters\\*.txt").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return others_list;
    do {
        std::wstring file = d.cFileName;
        std::string name = narrow(file.substr(0, file.size() - 4));
        if (!name.empty() && name.back() == '_' && device_name(name.substr(0, name.size() - 1))) name.pop_back();   // (character_file)
        if (valid_name(name) && name != character) others_list.push_back(name);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(others_list.begin(), others_list.end());
    return others_list;
}
void use_settings(Saved s) {
    saved = std::move(s);
    write_saved();
    send("defaults");
    applied = false, next_try = 0, values_at = 0;
}
// Copy From, and a settings code from someone else: their look, with this character's own settings (frame rate,
// upscaling, DLSS, frame generation, VR, the screen's HDR) kept.
void copy_settings(const std::string &name) {
    Saved s;
    if (read_into(character_file(name), s)) use_settings(look_from(std::move(s), saved));
}
bool import_code(const std::string &code) {
    const std::string lines = from_code(code);
    if (lines.empty()) return false;
    Saved s;
    read_text(lines, s);
    use_settings(look_from(std::move(s), saved));
    return true;
}
// The settings an older panel (an add-on's) kept in `from`: each file that is not here yet comes over, once.
void import_from(const std::wstring &from) {
    bool any = CopyFileW((from + L"\\settings.txt").c_str(), (folder + L"settings.txt").c_str(), TRUE) != 0;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((from + L"\\characters\\*.txt").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring file = d.cFileName;
            if (valid_name(narrow(file.substr(0, file.size() - 4))))
                any |= CopyFileW((from + L"\\characters\\" + file).c_str(), (folder + L"characters\\" + file).c_str(), TRUE) != 0;
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    if (any) xi12::log("native: panel: settings brought over from an add-on's folder");
    if (any && !character.empty() && saved.empty()) { load_saved(character); applied = false, next_try = 0; }
}

// A setting from the chat: "on" and "off" (or "graphics on|off") switch XIris Graphics, "cel on|off" Cel Shading, "hdr on|off" HDR, "pt
// on|off" Path Tracing (on: the Lighting choice's; off: back to ray tracing), "preset off|low|medium|high|ultra" the Quality
// Preset (off: the Lighting choice's Off). Set as its row in the panel sets it, so it is kept for the character. False for
// any other words.
bool chat_setting(const std::string &words) {
    char a[16]{}, b[16]{}, extra[2]{};
    const int n = std::sscanf(words.c_str(), "%15s %15s %1s", a, b, extra);
    const std::string name = n == 2 ? a : n == 1 ? "graphics" : "", word = n == 2 ? b : a;
    static const std::unordered_map<std::string, std::string> switches = { { "graphics", "look" }, { "cel", "cel" }, { "pt", "traced" }, { "hdr", "hdr" } };
    if (const auto s = switches.find(name); s != switches.end() && (word == "on" || word == "off")) {
        if (name == "pt" && word == "on") set("lighting", "3");
        else set(s->second, word == "on" ? "1" : "0");
        return true;
    }
    static const std::vector<std::string> presets = { "low", "medium", "high", "ultra", "off" };   // (the row's values from 1)
    const auto p = std::find(presets.begin(), presets.end(), word);
    if (name != "preset" || p == presets.end()) return false;
    set("preset", text(double(p - presets.begin() + 1)));
    return true;
}

void run(const std::string &words) {
    if (chat_setting(words)) return;
    if (words.empty() || words == "hide") {   // ("hide": shut, for /xirisvr hide)
        open = words.empty() && !open;
        if (open) values_at = 0;
    } else if (words == "fps") {
        auto it = saved.find("show_fps");
        set("show_fps", it != saved.end() && it->second == "1" ? "0" : "1");
    } else if (words == "home") {
        open = true, page = -1, query[0] = 0, values_at = 0;
    } else if (words == "lang") {
        open = true, page = page_of("preferences"), query[0] = 0, values_at = 0;
    } else if (!words.compare(0, 5, "find ")) {
        open = true, values_at = 0;
        snprintf(query, sizeof query, "%s", words.c_str() + 5);
    } else if (!words.compare(0, 5, "lang ")) {
        const std::string arg = words.substr(5);
        const int l = parse_lang_word(arg);
        if (l >= 0) set("panel_lang", text(l));
        else xi12::log("native: panel: unknown language '%s' (use auto, en, zh or ja)", arg.c_str());
    } else if (words == "recenter") {
        send("headset recenter");
    } else if (words == "mouse-file") {
        mouse_file = mouse_file_name, mouse_written = -1;
    } else if (!words.compare(0, 10, "character ")) {
        told_early = !here;
        set_character(words.substr(10));
    } else if (!words.compare(0, 7, "addons ")) {   // (our Ashita add-on's, whenever they change)
        addons = words.substr(7);
        xi12::log("native: add-ons: %s", addons.c_str());
    } else if (!words.compare(0, 7, "import ")) {
        import_from(wide(words.substr(7), CP_ACP));   // (the add-ons' paths are in the game's code page)
    } else if (const int p = page_of(words); p >= 0) {
        open = true, page = p, query[0] = 0, values_at = 0;
    } else {
        open = !open;   // (any other word: as the command alone)
    }
}

// FFXI reads its clicks, and its camera dragged with a button held, from the mouse messages as its message loop takes them
// (PeekMessageA), before they reach the window; it asks Windows nothing else about the mouse (no DirectInput mouse, no
// GetAsyncKeyState). Returns true when the game must not see the message: a press the panel takes, its release, and the
// wheel while the panel has the mouse. Until a press the panel took is let go, the game's mouse messages say that button
// is up (under Windower too, whose add-on keeps the press itself from here).
bool take_mouse(UINT m, short wheel, bool ahead) {   // ahead: before the add-ons too; what is not the panel's comes again, from the loop
    int button = -1;
    bool down = false;
    switch (m) {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: button = 0, down = true; break;
    case WM_LBUTTONUP: button = 0; break;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: button = 1, down = true; break;
    case WM_RBUTTONUP: button = 1; break;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: button = 2, down = true; break;
    case WM_MBUTTONUP: button = 2; break;
    case WM_MOUSEWHEEL: break;
    default: return false;
    }
    const bool kept = button < 0 || down ? mouse_taken.load() : swallowed[button] > char(ahead);
    if (ahead && !kept) return false;
    if (active.load()) { std::lock_guard<std::mutex> lock(event_mutex); events.push_back({button, down, button < 0 ? wheel / float(WHEEL_DELTA) : 0}); }
    if (button >= 0) swallowed[button] = down && kept ? char(1 + ahead) : 0;
    return kept;
}
bool keep_from_game(UINT m, WPARAM &w) {
    static WPARAM held = 0, hidden = 0;
    const WPARAM buttons = w & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON);
    if (mouse_taken.load()) hidden |= buttons & ~held;
    held = buttons, hidden &= buttons;
    w &= ~hidden;
    return take_mouse(m, m == WM_MOUSEWHEEL ? GET_WHEEL_DELTA_WPARAM(w) : 0, false);
}

// Ashita and its add-ons see a click or a key before the game's loop does: a click on the panel also pressed the add-on's
// window under it, and a search typed here opened an add-on's chat and was said in it. Windows asks the newest hook first,
// so the panel's are set anew each time it opens.
HHOOK mouse_hook = nullptr, key_hook = nullptr;
LRESULT CALLBACK first_mouse(int code, WPARAM m, LPARAM l) {
    const auto &e = *reinterpret_cast<const MOUSEHOOKSTRUCTEX *>(l);
    // (not the click that brings the game forward: taken here, Windows would leave the game behind)
    if (code == HC_ACTION && e.hwnd == window && GetForegroundWindow() == window && take_mouse(UINT(m), short(HIWORD(e.mouseData)), true)) return 1;
    return CallNextHookEx(nullptr, code, m, l);
}
LRESULT CALLBACK first_key(int code, WPARAM key, LPARAM l) {
    if (code == HC_ACTION && keep_key(unsigned(key), l)) return 1;
    return CallNextHookEx(nullptr, code, key, l);
}
void go_first(bool shows, bool opened) {
    static int now = 0;
    const int want = !window || !shows ? 0 : opened ? 2 : 1;
    if (want == now) return;
    now = want;
    if (mouse_hook) UnhookWindowsHookEx(mouse_hook);
    if (key_hook) UnhookWindowsHookEx(key_hook);
    mouse_hook = key_hook = nullptr;
    if (!want) return;
    const DWORD thread = GetWindowThreadProcessId(window, nullptr);
    mouse_hook = SetWindowsHookExW(WH_MOUSE, first_mouse, nullptr, thread);
    key_hook = SetWindowsHookExW(WH_KEYBOARD, first_key, nullptr, thread);
    if (!mouse_hook || !key_hook) xi12::log("native: panel: add-ons may see the panel's clicks and keys (error %lu)", GetLastError());
}
using Peek = BOOL(WINAPI *)(LPMSG, HWND, UINT, UINT, UINT);
Peek game_peek = nullptr;
void **peek_slot = nullptr;   // FFXiMain.dll's import of PeekMessageA
BOOL WINAPI peek(LPMSG msg, HWND h, UINT first, UINT last, UINT remove) {
    const BOOL got = game_peek(msg, h, first, last, remove);
    // shortcut: a message only looked at (PM_NOREMOVE) is passed as it is; FFXI takes each one off the queue as it reads it
    if (got && msg && (remove & PM_REMOVE) && msg->hwnd == window && msg->message >= WM_MOUSEFIRST && msg->message <= WM_MOUSELAST &&
        keep_from_game(msg->message, msg->wParam))
        msg->message = WM_NULL;
    return got;
}
void **import_slot(const wchar_t *module, const char *dll, const char *name) {
    auto *base = reinterpret_cast<BYTE *>(GetModuleHandleW(module));
    if (!base) return nullptr;
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imports.VirtualAddress) return nullptr;
    for (auto *d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports.VirtualAddress); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char *>(base + d->Name), dll) || !d->OriginalFirstThunk) continue;
        const auto *by_name = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + d->OriginalFirstThunk);
        auto *slot = reinterpret_cast<IMAGE_THUNK_DATA *>(base + d->FirstThunk);
        for (; by_name->u1.AddressOfData; ++by_name, ++slot)
            if (!IMAGE_SNAP_BY_ORDINAL(by_name->u1.Ordinal) &&
                !std::strcmp(reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + by_name->u1.AddressOfData)->Name, name))
                return reinterpret_cast<void **>(&slot->u1.Function);
    }
    return nullptr;
}
void follow_game_mouse() {
    void **slot = import_slot(L"FFXiMain.dll", "user32.dll", "PeekMessageA");
    if (slot && *slot != reinterpret_cast<void *>(&peek)) {
        game_peek = reinterpret_cast<Peek>(*slot);
        if (put_pointer(slot, reinterpret_cast<void *>(&peek))) peek_slot = slot;
    }
    if (!peek_slot) xi12::log("native: panel: the game's mouse could not be followed: clicks on the panel reach the game too");
}
void unfollow_game_mouse() {
    if (peek_slot && *peek_slot == reinterpret_cast<void *>(&peek)) put_pointer(peek_slot, reinterpret_cast<void *>(game_peek));
    peek_slot = nullptr;   // (game_peek stays: the game's thread may still be inside peek)
}

std::wstring windows_fonts_dir() {
    wchar_t fonts[MAX_PATH]{};
    const UINT n = GetWindowsDirectoryW(fonts, MAX_PATH);
    return std::wstring(fonts, n < MAX_PATH ? n : 0) + L"\\Fonts\\";
}
ImFont *load_base_font() {
    ImGuiIO &io = ImGui::GetIO();
    const std::wstring segoe = windows_fonts_dir() + L"segoeui.ttf";
    ImFont *f = GetFileAttributesW(segoe.c_str()) != INVALID_FILE_ATTRIBUTES
                    ? io.Fonts->AddFontFromFileTTF(narrow(segoe).c_str(), 16.0f)
                    : nullptr;
    return f ? f : io.Fonts->AddFontDefault();
}
ImFont *load_cjk_font(std::initializer_list<const wchar_t *> cjk_fonts) {
    ImGuiIO &io = ImGui::GetIO();
    ImFont *f = load_base_font();
    const std::wstring dir = windows_fonts_dir();
    ImFontConfig merge{};
    merge.MergeMode = true;
    for (const wchar_t *name : cjk_fonts) {
        const std::wstring path = dir + name;
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES &&
            io.Fonts->AddFontFromFileTTF(narrow(path).c_str(), 16.0f, &merge) != nullptr)
            break;
    }
    return f;
}
void select_locale_font() {
    ImGuiIO &io = ImGui::GetIO();
    const Lang lang = active_lang();
    if (lang == Lang::ZhCN) {
        if (!font_zh) font_zh = load_cjk_font({L"msyh.ttc", L"simhei.ttf", L"Deng.ttf"});
        io.FontDefault = font_zh ? font_zh : font_en;
    } else if (lang == Lang::Ja) {
        if (!font_ja) font_ja = load_cjk_font({L"YuGothM.ttc", L"YuGothR.ttc", L"meiryo.ttc", L"msgothic.ttc", L"msyh.ttc"});
        io.FontDefault = font_ja ? font_ja : font_en;
    } else {
        io.FontDefault = font_en;
    }
}
constexpr unsigned ACCENT = 0x8B7CF6;
void make_context() {
    IMGUI_CHECKVERSION();
    context = ImGui::CreateContext();
    page_drawn = -1;
    ImGuiIO &io = ImGui::GetIO();
    layout = narrow(folder + L"panel-layout.ini");
    io.IniFilename = layout.c_str();
    io.LogFilename = nullptr;
    io.BackendRendererName = "xiris_d3d8";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_HasMouseCursors;   // (the second: resized at every edge)
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    font_en = load_base_font();
    font_zh = font_ja = nullptr;
    io.FontDefault = font_en;
    QueryPerformanceFrequency(&ticks_per_second);
    QueryPerformanceCounter(&last_tick);
}
// As big as Windows' display scaling for the game's screen makes other programs, times Panel Scale. The window's DPI is
// that scaling where the game knows of it, and 96 where Windows itself stretches the game's window by it. Drawn in the
// interface's pixels: by their size against the window's.
void scale_to(unsigned height) {
    static const auto dpi_of = reinterpret_cast<UINT(WINAPI *)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    LONG lines = LONG(height);   // the window's height in its own pixels
    if (window) {
        RECT client{};
        if (GetClientRect(window, &client) && client.bottom > 0) lines = client.bottom;
        else if (scale_now) return;   // (minimized: as it was)
    }
    const UINT dpi = dpi_of && window ? dpi_of(window) : 0;
    // (as the FPS counter: the panel's own, at once; held to the row's 50% to 200%, whatever the file says)
    const double saved_size = num(saved, "panel_size"), size = saved_size > 0 ? std::clamp(saved_size, 50.0, 200.0) : 100;
    const float s = (std::max)(0.25f, (dpi ? dpi : 96) / 96.0f * float(height) / float(lines) * float(size) / 100.0f);
    if (std::fabs(s - scale_now) < 0.01f) return;
    scale_now = s;
    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    const auto colour = [&](std::initializer_list<ImGuiCol> which, unsigned rgb, float alpha) {
        for (ImGuiCol c : which) style.Colors[c] = ImVec4((rgb >> 16 & 255) / 255.f, (rgb >> 8 & 255) / 255.f, (rgb & 255) / 255.f, alpha);
    };
    colour({ ImGuiCol_WindowBg, ImGuiCol_PopupBg }, 0x0C0F1A, 0.97f);
    colour({ ImGuiCol_ChildBg }, 0, 0);
    colour({ ImGuiCol_Border }, 0x3A3F62, 1);
    colour({ ImGuiCol_Separator }, 0xFFFFFF, 0.08f);
    colour({ ImGuiCol_Text }, 0xE4E6F0, 1);
    colour({ ImGuiCol_TextDisabled }, 0x9298B4, 1);
    colour({ ImGuiCol_FrameBg }, 0x232845, 1);
    colour({ ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive }, 0x2A2F4C, 0.8f);
    colour({ ImGuiCol_Button }, 0x2A2F4C, 1);
    colour({ ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered }, 0x3C4470, 1);
    colour({ ImGuiCol_ButtonActive, ImGuiCol_Header, ImGuiCol_HeaderActive }, 0x373765, 1);
    colour({ ImGuiCol_SliderGrab, ImGuiCol_CheckMark, ImGuiCol_ResizeGripHovered, ImGuiCol_ResizeGripActive, ImGuiCol_SeparatorHovered, ImGuiCol_SeparatorActive }, ACCENT, 1);
    colour({ ImGuiCol_ResizeGrip }, ACCENT, 0.35f);
    colour({ ImGuiCol_ScrollbarBg }, 0, 0);
    colour({ ImGuiCol_ScrollbarGrab }, 0x2A2F4C, 1);
    colour({ ImGuiCol_ScrollbarGrabHovered, ImGuiCol_ScrollbarGrabActive }, 0x373765, 1);
    colour({ ImGuiCol_PlotLines }, 0xC5CCFF, 1);   // (the headings)
    colour({ ImGuiCol_TextSelectedBg }, 0x373765, 0.8f);
    style.WindowRounding = 10, style.PopupRounding = style.FrameRounding = 6, style.ScrollbarRounding = 6;
    style.WindowPadding = ImVec2(14, 10), style.FramePadding = ImVec2(8, 4), style.ItemSpacing = ImVec2(8, 5), style.GrabMinSize = 12, style.ScrollbarSize = 11;
    style.WindowBorderSize = style.PopupBorderSize = 1;
    style.ScaleAllSizes(s);
    style.FontSizeBase = 16.0f;
    style.FontScaleMain = s;
    ImGui::GetStyle() = style;
}
void mouse_in(unsigned width, unsigned height) {
    ImGuiIO &io = ImGui::GetIO();
    POINT at{};
    RECT client{};
    // (over the game's window even while it is behind another: the click that brings it forward is the panel's too)
    if (GetCursorPos(&at) && WindowFromPoint(at) == window && ScreenToClient(window, &at) && GetClientRect(window, &client) &&
        client.right > 0 && client.bottom > 0 && PtInRect(&client, at))
        io.AddMousePosEvent(at.x * float(width) / client.right, at.y * float(height) / client.bottom);   // (the interface's pixels)
    else
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    std::vector<Event> now;
    { std::lock_guard<std::mutex> lock(event_mutex); now.swap(events); }
    // Under Windower its add-on keeps clicks on the panel from the game, and so from the game's message loop here too
    // (Windower sees them first): the buttons are read as they are instead, a press and release between two frames included.
    const bool read_buttons = !mouse_file.empty();
    for (const Event &e : now) {
        if (e.button < 0) io.AddMouseWheelEvent(0, e.wheel);
        else if (!read_buttons) io.AddMouseButtonEvent(e.button, e.down);
    }
    if (read_buttons) {
        const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;   // (the keys are the physical buttons)
        const int keys[3] = {swapped ? VK_RBUTTON : VK_LBUTTON, swapped ? VK_LBUTTON : VK_RBUTTON, VK_MBUTTON};
        for (int b = 0; b < 3; ++b) {
            const SHORT state = GetAsyncKeyState(keys[b]);
            if ((state & 1) && !(state & 0x8000)) io.AddMouseButtonEvent(b, true);
            io.AddMouseButtonEvent(b, (state & 0x8000) != 0);
        }
    }
}

// The strip under the pages: what the thing last pointed at does. It stays while a control is held, so nothing moves.
std::string strip_title, strip_text;
void tell(const std::string &title, const std::string &text) {
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
    strip_title = title, strip_text = text;
}
void tell_item(const char *title, const char *text) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) tell(title, text); }
// A value as its row shows it: a slider's through its format, a switch's on or off, a choice's or a mode's name.
std::string shown(const Row &r, const std::string &v) {
    double n = 0;
    if (!number(v, n)) return v;
    char s[96];
    switch (r.kind) {
    case Kind::Toggle: return tr(n != 0 ? "On" : "Off");
    case Kind::Slider: snprintf(s, sizeof s, r.fmt.empty() ? "%.3g" : r.fmt.c_str(), n * r.scale); return s;
    case Kind::Modes: return n == 1 && !r.dlaa.empty() ? r.dlaa : n >= 0 && n <= 4 ? tr(DLSS_NAMES[int(n)]) : v;
    case Kind::Choice:
        for (const Item &it : r.items) if (it.value == n) return it.label;
        return v;
    default: return v;
    }
}
// A setting's start value as its row shows it.
std::string start_shown(const Row &r) {
    return shown(r, local(r.key) ? local_start(r.key) : r.key == "panel_lang" ? "0" : value("default_" + r.key));
}
// What the renderer says the game itself lacks, in the panel's language: whole, or around the program's name.
std::string notice_said(const std::string &s) {
    const std::string fmt = "The game is limited to 2 GB of address space: %s is not Large Address Aware. This can cause zones to fail to load. See the XIris README for instructions to enable 4 GB support.";
    const size_t at = fmt.find("%s"), after = fmt.size() - at - 2;
    if (s.size() <= at + after || s.compare(0, at, fmt, 0, at) || s.compare(s.size() - after, after, fmt, at + 2, after)) return trs(s);
    char out[1024];
    snprintf(out, sizeof out, tr(fmt.c_str()), s.substr(at, s.size() - after - at).c_str());
    return out;
}
// A question over its buttons (a popup), wrapped.
void ask(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32);
    ImGui::TextV(fmt, args);
    ImGui::PopTextWrapPos();
    va_end(args);
}
// The reset mark: a small circling arrow. True when pressed.
bool reset_mark(const std::string &key) {
    const float size = ImGui::GetTextLineHeight(), height = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool hit = ImGui::InvisibleButton(("##reset_" + key).c_str(), ImVec2(size, height));
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImU32 colour = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_SliderGrab);
    const ImVec2 mid(at.x + size * 0.5f, at.y + height * 0.5f);
    const float pi = 3.14159265f, radius = size * 0.3f, from = -pi * 0.5f + 0.7f, line = (std::max)(1.0f, size * 0.09f);
    draw->PathArcTo(mid, radius, from, from + pi * 1.6f, 16);
    draw->PathStroke(colour, 0, line);
    // the arrow at the arc's start, pointing back along it (anticlockwise)
    const ImVec2 tip(mid.x + radius * std::cos(from), mid.y + radius * std::sin(from));
    const ImVec2 along(std::sin(from), -std::cos(from)), out(std::cos(from), std::sin(from));
    const float a = size * 0.22f;
    draw->AddTriangleFilled(ImVec2(tip.x + along.x * a, tip.y + along.y * a), ImVec2(tip.x + out.x * a * 0.7f, tip.y + out.y * a * 0.7f),
                            ImVec2(tip.x - out.x * a * 0.7f, tip.y - out.y * a * 0.7f), colour);
    return hit;
}
const Set set_fn = [](const std::string &key, const std::string &v) { set(key, v); };
const Send send_fn = [](const std::string &line) { send(line); };

// A dim line that wraps at the panel's edge rather than widening it (the panel sizes itself to its settings).
void dim_line(const std::string &text) {
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextDisabled("%s", text.c_str());
    ImGui::PopTextWrapPos();
}
// Every page's rows, and what of them the panel shows; made again when the values moved. With the widths of the column
// the controls stand in: the longest choice of any list, the longest value of any slider.
struct Shown {
    std::vector<std::vector<Row>> all, use;
    float list = 0, font = 0;
    unsigned lang = 0;
} pages_shown;
const Shown &pages_now() {   // (once a frame, before any row is drawn: a row drawn may move the values)
    Shown &s = pages_shown;
    if (!stale && s.lang == lang_generation() && s.font == ImGui::GetFontSize()) return s;
    if (s.lang != lang_generation()) strip_title.clear(), strip_text.clear();
    stale = false, s.lang = lang_generation(), s.font = ImGui::GetFontSize();
    s.all = all_rows(values);
    s.use.clear(), s.list = 0;
    const auto width = [](const std::string &t) { return ImGui::CalcTextSize(t.c_str()).x; };
    for (auto &rows : s.all) {
        for (Row &r : rows) {
            s.list = (std::max)(s.list, width(r.none));
            for (const Item &it : r.items) s.list = (std::max)(s.list, width(it.label));
            if (r.kind == Kind::Slider) r.number_width = (std::max)(width(shown(r, text(r.lo / r.scale))), width(shown(r, text(r.hi / r.scale))));
        }
        s.use.push_back(usable(rows));
    }
    s.list += 2 * ImGui::GetStyle().FramePadding.x + ImGui::GetFrameHeight();
    return s;
}

// A switch drawn over the last item, at its right edge.
void draw_switch(bool on, bool hot) {
    const float h = std::floor(ImGui::GetTextLineHeight() * 1.1f), w = std::floor(h * 1.9f);
    const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax(), at(hi.x - w, std::floor((lo.y + hi.y - h) * 0.5f));
    ImDrawList *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(on ? ImGuiCol_SliderGrab : ImGuiCol_Button), h * 0.5f);
    if (hot) d->AddRect(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(ImGuiCol_SliderGrab), h * 0.5f);
    d->AddCircleFilled(ImVec2(on ? at.x + w - h * 0.5f : at.x + h * 0.5f, at.y + h * 0.5f), h * 0.5f - 2 * scale_now, ImGui::GetColorU32(ImGuiCol_Text));
}
// Text on a row that starts at `y`, cut with an ellipsis at `to`.
void text_cut(const std::string &t, float from, float to, float y, ImGuiCol colour = ImGuiCol_Text) {
    y += ImGui::GetStyle().FramePadding.y;
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(colour));
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), ImVec2(from, y), ImVec2(to, y + ImGui::GetTextLineHeight()), to, t.c_str(), nullptr, nullptr);
    ImGui::PopStyleColor();
}
// A row's name. A trial's "(Trial)" is an amber tag after it, so nobody takes it for a finished setting.
constexpr ImU32 AMBER = IM_COL32(0xFF, 0xC4, 0x5C, 0xFF);
size_t trial_at(const Row &r) {   // where the label's bracket begins (the full-width one in Japanese and Chinese); npos: no trial
    static const std::string end = "(Trial)";
    if (r.name.size() < end.size() || r.name.compare(r.name.size() - end.size(), end.size(), end)) return std::string::npos;
    const size_t round = r.label.rfind('('), wide = r.label.rfind("\xEF\xBC\x88");
    return round == std::string::npos ? wide : wide == std::string::npos ? round : (std::max)(round, wide);
}
float name_cut(const Row &r, float from, float to, float y, ImGuiCol colour = ImGuiCol_Text) {   // returns where it ends
    const size_t at = trial_at(r);
    std::string name = r.label.substr(0, at), tag;
    if (at != std::string::npos) {
        const size_t open = r.label[at] == '(' ? 1 : 3;
        tag = r.label.substr(at + open, r.label.size() - at - 2 * open);
        while (!name.empty() && name.back() == ' ') name.pop_back();
    }
    const float pad = 6 * scale_now, tag_wide = tag.empty() ? 0 : ImGui::CalcTextSize(tag.c_str()).x + 2 * pad, room = to - (tag.empty() ? 0 : tag_wide + pad);
    text_cut(name, from, room, y, colour);
    const float end = (std::min)(from + ImGui::CalcTextSize(name.c_str()).x, room);
    if (tag.empty()) return end;
    const float left = end + pad, top = y + ImGui::GetStyle().FramePadding.y;
    ImDrawList *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(ImVec2(left, top - scale_now), ImVec2(left + tag_wide, top + ImGui::GetTextLineHeight() + scale_now), ImGui::GetColorU32(AMBER), 4 * scale_now);
    d->AddText(ImVec2(left + pad, top), ImGui::GetColorU32(IM_COL32(0x20, 0x18, 0x06, 0xFF)), tag.c_str());
    return left + tag_wide;
}
// The cursor put at a place and left there (ImGui wants an item after it, or the window would not grow to it).
void go_to(const ImVec2 &at) {
    const ImVec2 pixel(std::floor(at.x), std::floor(at.y));
    ImGui::SetCursorScreenPos(pixel);
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::SetCursorScreenPos(pixel);
}
// ImGui's own slider, drawn as a line and a knob: it keeps the pointer, the steps and a typed value (its number clicked).
ImGuiID type_value = 0;   // the slider whose number was clicked
void slider(const Row &r, double current, float width, float number) {
    const std::string id = "##" + r.key;
    const ImGuiID item = ImGui::GetID(id.c_str());
    ImGuiContext &g = *ImGui::GetCurrentContext();
    const bool asked = type_value == item;
    if (asked) g.NavActivateId = item, g.NavActivateFlags = ImGuiActivateFlags_PreferInput, type_value = 0;
    const bool typed = asked || ImGui::TempInputIsActive(item);
    float t = float(current * r.scale);
    ImGui::SetNextItemWidth(width - number);
    if (!typed)
        for (ImGuiCol c : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive, ImGuiCol_Text })
            ImGui::PushStyleColor(c, ImVec4(0, 0, 0, 0));
    const bool moved = ImGui::SliderFloat(id.c_str(), &t, float(r.lo), float(r.hi), r.fmt.empty() ? "%.3f" : r.fmt.c_str(), ImGuiSliderFlags_AlwaysClamp);
    if (!typed) ImGui::PopStyleColor(6);
    if (moved) set(r.key, text(t / r.scale), false);
    if (ImGui::IsItemDeactivatedAfterEdit()) remember(r.key);
    const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
    ImDrawList *d = ImGui::GetWindowDrawList();
    if (!typed) {   // (the knob where ImGui has its own: SliderBehavior)
        const float grab = ImGui::GetStyle().GrabMinSize, left = lo.x + 2 + grab * 0.5f, right = hi.x - 2 - grab * 0.5f, y = std::floor((lo.y + hi.y) * 0.5f);
        const float share = r.hi > r.lo ? std::clamp((t - float(r.lo)) / float(r.hi - r.lo), 0.f, 1.f) : 0, x = left + (right - left) * share, thin = 2 * scale_now;
        d->AddRectFilled(ImVec2(left, y - thin), ImVec2(right, y + thin), ImGui::GetColorU32(ImGuiCol_Button), thin);
        d->AddRectFilled(ImVec2(left, y - thin), ImVec2(x, y + thin), ImGui::GetColorU32(ImGuiCol_SliderGrab), thin);
        d->AddCircleFilled(ImVec2(x, y), grab * 0.5f, ImGui::GetColorU32(ImGuiCol_Text));
    }
    const std::string says = shown(r, text(t / r.scale));
    ImGui::SameLine(0, 0);
    if (ImGui::InvisibleButton(("##type_" + r.key).c_str(), ImVec2(number, hi.y - lo.y)) && follow_game_keyboard()) type_value = item;
    d->AddText(ImVec2(ImGui::GetItemRectMax().x - ImGui::CalcTextSize(says.c_str()).x, lo.y + ImGui::GetStyle().FramePadding.y), ImGui::GetColorU32(ImGuiCol_Text), says.c_str());
}
void list(const Row &r, double current) {
    std::vector<Item> items = r.items;
    if (r.kind == Kind::Modes)   // (FSR's Native AA in DLAA's place)
        for (int i = r.first; i < 5; ++i) {
            Item it;
            it.value = i, it.label = i == 1 && !r.dlaa.empty() ? r.dlaa : std::string(tr(DLSS_NAMES[i]));
            items.push_back(std::move(it));
        }
    std::string preview = r.none.empty() ? shown(r, text(current)) : r.none;
    for (const Item &it : items) if (it.value == current) preview = it.label;
    if (!ImGui::BeginCombo(("##" + r.key).c_str(), preview.c_str(), ImGuiComboFlags_HeightLargest)) return;
    for (const Item &it : items) {
        if (!it.group.empty()) ImGui::SeparatorText(it.group.c_str());
        if (!ImGui::Selectable(it.label.c_str(), it.value == current, it.off ? ImGuiSelectableFlags_Disabled : 0)) continue;
        if (r.kind != Kind::View) pick(r.key, it.value);
        else if (it.value != current) send("view " + it.word), values_at = 0;
    }
    ImGui::EndCombo();
}

// What a reset of several settings puts back, for the strip: each changed one with its start value.
std::string put_back(const std::vector<Row> &rows, const std::vector<std::string> &keys) {
    std::string s;
    for (const Row &r : rows)
        if (r.reset && std::find(keys.begin(), keys.end(), r.key) != keys.end()) s += (s.empty() ? "" : ", ") + r.label + " " + start_shown(r);
    return s;
}
// Its small button, its right edge at `to`, on the row that starts at `y`.
float reset_width(const char *label) { return ImGui::CalcTextSize(label).x + 2 * ImGui::GetStyle().FramePadding.x; }
bool reset_button(const char *label, const std::string &id, float to, float y, const std::string &what) {
    ImGui::SetCursorScreenPos(ImVec2(to - reset_width(label), y));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab));
    const bool hit = ImGui::Button((std::string(label) + "##" + id).c_str());
    ImGui::PopStyleColor(2);
    tell_item(label, what.c_str());
    return hit;
}
void rule() {   // the line under a heading
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float y = std::floor(at.y - ImGui::GetStyle().ItemSpacing.y * 0.5f);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(at.x, y), ImVec2(at.x + ImGui::GetContentRegionAvail().x, y), ImGui::GetColorU32(ImGuiCol_Separator));
}
void heading(const char *title) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    text_cut(title, at.x, at.x + ImGui::GetContentRegionAvail().x, at.y, ImGuiCol_PlotLines);
    go_to(ImVec2(at.x, at.y + ImGui::GetFrameHeightWithSpacing()));
    rule();
}

// One row: its name at the left, its control in the column at the right, then room for the reset mark. `where`: the page it
// is on, in the search's results (a click on it goes there).
// Only the icon takes the click. The rest of the label still operates its switch.
void pin(const Row &r, float x, float y, bool section, bool hot) {
    const std::string key = section ? "*" : r.key;
    if (r.group_id.empty() || key.empty()) return;
    const auto it = favourite(r.group_id);
    const bool on = it != home.end() && it->has(key);
    if (!on && !hot) return;
    const float h = ImGui::GetFrameHeight(), u = ImGui::GetTextLineHeight() / 16;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (ImGui::InvisibleButton(("##pin_" + key).c_str(), ImVec2(18*u, h))) {
        pin_group = r.group_id;
        pin_key = key;
    }
    const bool hover = ImGui::IsItemHovered();
    if (hover) tell(r.label, on ? tr("Unpin from Home") : tr("Pin to Home"));
    auto *d = ImGui::GetWindowDrawList();
    const ImU32 c = ImGui::GetColorU32(hover ? ImGuiCol_Text : on ? ImGuiCol_SliderGrab : ImGuiCol_TextDisabled);
    auto pt = [&](float a, float b) { return ImVec2(x + (9 + .8f*a - .6f*b)*u, y + h/2 + (.6f*a + .8f*b)*u); };
    ImVec2 body[]{pt(-4,2),pt(-2,-1),pt(-2,-5),pt(2,-5),pt(2,-1),pt(4,2)};
    if (on) d->AddConvexPolyFilled(body, 6, c);
    d->AddPolyline(body, 6, c, ImDrawFlags_Closed, 1.3f*u);
    d->AddLine(pt(-3,-5), pt(3,-5), c, 2*u);
    d->AddLine(pt(0,2), pt(0,7), c, 1.3f*u);
}

// `alone`: a heading with nothing under it, in a card of its own. `held`: its title drags the card, so only the switch itself switches.
void row(const Row &r, const std::vector<Row> &page_rows, int where = -1, bool alone = false, bool held = false) {
    if (r.kind == Kind::State) { dim_line(r.label); return; }
    const ImGuiStyle &style = ImGui::GetStyle();
    const bool title = r.kind == Kind::Heading || r.head;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float wide = ImGui::GetContentRegionAvail().x, high = ImGui::GetFrameHeight(), mark = ImGui::GetTextLineHeight();
    const float edge = at.x + wide - mark - style.ItemInnerSpacing.x;   // where the controls end
    ImVec2 next(at.x, at.y + high + style.ItemSpacing.y);
    const float space = ImGui::GetTextLineHeight() * 1.2f;
    const double current = num(values, r.key);
    if (title) {
        const std::string changes = put_back(page_rows, r.resets);
        const float to = edge - (r.head ? high * 1.6f + style.ItemSpacing.x : 0);
        const float end = name_cut(r, at.x, to - space - (changes.empty() ? 0 : reset_width(tr("Reset Group"))), at.y, ImGuiCol_PlotLines);
        if (r.head) {
            ImGui::BeginDisabled(r.off);
            ImGui::SetNextItemAllowOverlap();
            if (held) ImGui::SetCursorScreenPos(ImVec2(to, at.y));
            if (ImGui::InvisibleButton(r.label.c_str(), ImVec2(edge - (held ? to : at.x), high))) set(r.key, current != 0 ? "0" : "1");
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) tell(r.label, r.off ? r.needs : r.help);
            draw_switch(current != 0, ImGui::IsItemHovered());
            ImGui::EndDisabled();
        }
        pin(r, end, at.y, true, ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem));
        if (!changes.empty() && reset_button(tr("Reset Group"), "group_" + r.label, to, at.y, changes)) reset(r.resets);
        if (alone && r.note.empty()) { go_to(ImVec2(at.x, at.y + high)); return; }   // (no space under it: centred in its card)
        go_to(next);
        rule();
        if (!r.note.empty()) dim_line(r.note);
        return;
    }
    const float in = r.indent * 10 * scale_now;
    if (r.kind == Kind::Button) {
        ImGui::SetCursorScreenPos(ImVec2(at.x + in, at.y));
        ImGui::BeginDisabled(r.off);
        if (ImGui::Button(r.label.c_str()) && r.act) r.act(set_fn, send_fn);
        ImGui::EndDisabled();
        tell_item(r.label.c_str(), (r.off ? r.needs + "\n" + r.help : r.help).c_str());
        return;
    }
    const Shown &s = pages_shown;
    const float number = (std::min)(r.number_width + style.ItemSpacing.x, wide * .28f);
    float column = (std::min)((std::max)({ s.list, number + 130 * scale_now, (std::min)(wide * 0.38f, 480 * scale_now) }), wide * (r.kind == Kind::Slider ? .53f : .48f));
    const bool trial = trial_at(r) != std::string::npos;
    if (trial && r.kind == Kind::Slider)   // (a shorter slider, so the tag stays beside the name)
        column = (std::max)(number + 60 * scale_now, (std::min)(column, edge - space - style.ItemSpacing.x - at.x - in - ImGui::CalcTextSize(r.label.c_str()).x - 18 * scale_now));
    const float taken = r.kind == Kind::Toggle ? high * 2 : column + style.ItemSpacing.x;
    const float label_width = edge - taken - space - at.x - in;
    const bool wrap = !trial && where < 0 && label_width > mark * 3 && ImGui::CalcTextSize(r.label.c_str()).x > label_width;
    const float row_height = wrap ? ImGui::CalcTextSize(r.label.c_str(), nullptr, false, label_width).y + 2 * style.FramePadding.y : high;
    next.y = at.y + row_height + style.ItemSpacing.y;
    const bool hot = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(at, ImVec2(at.x + wide, at.y + row_height));
    if (hot) {
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x - 4 * scale_now, at.y), ImVec2(at.x + wide, at.y + row_height), ImGui::GetColorU32(ImGuiCol_Text, 0.05f), style.FrameRounding);
        tell(r.label, (r.off ? r.needs + "\n" : std::string()) + r.help);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && r.reset) to_default(r.key);
    }
    ImGui::BeginDisabled(r.off);
    float name_end;
    if (wrap) {
        const ImVec2 pos(at.x + in, at.y + style.FramePadding.y);
        ImGui::GetWindowDrawList()->AddText(nullptr, 0, pos, ImGui::GetColorU32(ImGuiCol_Text), r.label.c_str(), nullptr, label_width);
        name_end = pos.x + label_width;
    } else name_end = name_cut(r, at.x + in, edge - taken - space, at.y);
    if (r.kind == Kind::Toggle) {   // (its whole line)
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::InvisibleButton(r.label.c_str(), ImVec2(edge - at.x, row_height))) set(r.key, current != 0 ? "0" : "1");
        draw_switch(current != 0, hot);
    } else {
        ImGui::SetCursorScreenPos(ImVec2(edge - column, at.y));
        if (r.kind == Kind::Slider) slider(r, current, column, number);
        else ImGui::SetNextItemWidth(column), list(r, current);
    }
    ImGui::EndDisabled();
    pin(r, name_end, at.y, false, hot);
    if (where >= 0) {
        const std::string &name = pages()[size_t(where)].title;
        const float from = name_end + space + style.ItemSpacing.x, room = edge - taken - from;
        if (room > 30 * scale_now) {
            ImGui::SetCursorScreenPos(ImVec2(from, at.y));
            if (ImGui::InvisibleButton(("##page_" + r.key).c_str(), ImVec2((std::min)(ImGui::CalcTextSize(name.c_str()).x, room), high))) page = where, query[0] = 0;
            text_cut(name, from, from + room, at.y, ImGui::IsItemHovered() ? ImGuiCol_SliderGrab : ImGuiCol_TextDisabled);
        }
    }
    if (r.reset && !r.off) {
        ImGui::SetCursorScreenPos(ImVec2(at.x + wide - mark, at.y));
        if (reset_mark(r.key)) to_default(r.key);
    }
    go_to(next);
    if (!r.note.empty() && !r.off) {
        ImGui::Indent(in + 16 * scale_now);
        dim_line(r.note);
        ImGui::Unindent(in + 16 * scale_now);
    }
}

// xiris.ini whole; false when it is there but cannot be read, or is no plain text (Notepad's UTF-16): then it is left alone.
bool read_ini(std::string &body) {
    body.clear();
    FILE *f = _wfopen(ini.c_str(), L"rb");
    if (!f) return GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) body.append(b, n);
    const bool whole = !ferror(f);
    fclose(f);
    return whole && body.find('\0') == std::string::npos;
}
using Lines = std::vector<std::pair<std::string, std::string>>;
bool change_ini(const Lines &lines) {   // each key to its value, "" to take its line out
    std::string body;
    if (!read_ini(body)) return false;
    for (const auto &[key, v] : lines) body = with_start_line(body, key, v);
    const std::wstring aside = ini + L".tmp";   // (then put in place, as write_saved)
    FILE *f = _wfopen(aside.c_str(), L"wb");
    if (!f) return false;
    const bool wrote = fwrite(body.data(), 1, body.size(), f) == body.size();
    if (fclose(f) == 0 && wrote && MoveFileExW(aside.c_str(), ini.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(aside.c_str());
    return false;
}
void frame_times(bool bar);
// What a button put on the clipboard, in a box that is always there and scrolls: nothing moves.
void copied_box(const char *id, const std::string &copied, const char *empty, float height) {
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab));   // (the usual one is lost on the box's colour)
    if (ImGui::BeginChild(id, ImVec2(0, height), ImGuiChildFlags_FrameStyle)) {
        if (copied.empty()) dim_line(empty);
        else dim_line(tr("Copied to clipboard:")), dim_line(copied);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}
// At the top of the Diagnostics page: what a report needs, onto the clipboard. Shown once copied, so it is seen before it is
// posted. The box ends at `bottom` (the Frame Time beside it); 0: none beside.
void report_info(float bottom) {
    static std::string copied;
    heading(tr("Report a Problem"));
    dim_line(tr("Copy system, XIris and game details for a bug report, including Windows version, GPU and driver, launcher, resolution, lighting mode, zone number, frame times, changed settings, plugins, add-ons and saved troubleshooting settings. Character and folder names are excluded."));
    if (ImGui::Button((std::string(tr("Copy Report Info")) + "##xiris_report").c_str())) {
        std::string body;
        copied = report_text(this_version(), system_name(), loaded_now(), addons, read_ini(body) ? start_lines_in(body) : Lines(), values);
        ImGui::SetClipboardText(copied.c_str());
        ImGui::SetNextWindowScroll(ImVec2(0, 0));
    }
    const float line = ImGui::GetTextLineHeight(), least = 3 * line + 2 * ImGui::GetStyle().FramePadding.y;
    copied_box("##xiris_copied", copied, tr("Copied report information will appear here."), bottom ? (std::max)(least, bottom - ImGui::GetCursorScreenPos().y) : least + 3 * line);
}
// Under that, over the page's rows: the lines of xiris.ini a reply to a report asks for, and any of them at will, typed
// or pasted here rather than into the file. What they do is shown before anything is saved. The renderer reads the file
// only as the game starts.
void start_settings() {
    static Lines kept;
    static ULONGLONG kept_at = 0;
    static bool changed = false, failed = false;
    const auto change = [](const Lines &lines) {
        failed = !change_ini(lines), kept_at = 0;
        if (!failed) changed = true;
    };
    if (const ULONGLONG now = GetTickCount64(); !kept_at || now - kept_at >= 2000) {   // (edited by hand meanwhile too)
        std::string body;
        kept = read_ini(body) ? start_lines_in(body) : Lines();
        kept_at = now;
    }
    const auto says = [](const std::string &key) {
        const auto &all = start_lines();
        return tr(std::find_if(all.begin(), all.end(), [&](const StartLine &l) { return key == l.key; })->says);
    };
    heading(tr("Troubleshooting Settings"));
    dim_line(tr("Enter or paste a troubleshooting setting. Changes are saved to xiris.ini for all characters and apply after restarting the game."));
    static char wanted[2048] = "";
    const bool keys = follow_game_keyboard();
    ImGui::InputTextMultiline("##xiris_start", wanted, sizeof wanted, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3 + 2 * ImGui::GetStyle().FramePadding.y),
                              ImGuiInputTextFlags_WordWrap | (keys ? 0 : ImGuiInputTextFlags_ReadOnly));
    tell_item(tr("Troubleshooting Settings"), tr("Enter one setting per line in name=value format. Use Ctrl+V or the Paste button to paste."));
    std::string text = wanted;
    text.erase(std::remove(text.begin(), text.end(), '`'), text.end());   // (a post's marks round a line of code)
    const Lines lines = start_lines_in(text);
    ImGui::BeginDisabled(lines.empty());
    const bool save = ImGui::Button((std::string(tr("Save")) + "##xiris_start").c_str());
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button((std::string(tr("Paste")) + "##xiris_start").c_str())) {
        const char *clip = ImGui::GetClipboardText();
        snprintf(wanted, sizeof wanted, "%s", clip ? clip : "");
        ImGui::ClearActiveID();   // (the box, if it has the keyboard, would put its own text back)
    }
    for (const auto &[key, v] : lines) {
        ImGui::TextUnformatted((key + " = " + v).c_str());
        dim_line(says(key));
    }
    if (save && !lines.empty()) change(lines), wanted[0] = failed ? wanted[0] : '\0';
    for (const auto &[key, v] : Lines(kept)) {   // (a copy: Remove reads the file again)
        if (ImGui::SmallButton((std::string(tr("Remove")) + "##" + key).c_str())) change({ { key, "" } });
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted((key + " = " + v).c_str());
        ImGui::PopTextWrapPos();
        dim_line(says(key));
    }
    if (failed) dim_line(tr("Could not save changes to xiris.ini."));
    else if (changed) dim_line(tr("Saved. Restart the game to apply your changes."));
    // Every setting it takes, shut at first; opened by itself when what was typed is none of them.
    const bool unknown = lines.empty() && text.find_first_not_of(" \t\r\n") != std::string::npos;
    static bool was_unknown = false;
    if (unknown && !was_unknown) ImGui::SetNextItemOpen(true);
    was_unknown = unknown;
    if (!ImGui::TreeNodeEx((std::string(tr("Available Troubleshooting Settings")) + "##xiris_start_list").c_str(), ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen)) return;
    dim_line(tr("Select a setting to insert its name, then enter a value."));
    if (!ImGui::BeginTable("##xiris_start_keys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) return;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
    for (const StartLine &l : start_lines()) {
        ImGui::TableNextColumn();
        if (ImGui::SmallButton(l.key)) snprintf(wanted, sizeof wanted, "%s = ", l.key), ImGui::ClearActiveID();
        ImGui::TableNextColumn();
        dim_line(tr(l.says));
    }
    ImGui::EndTable();
}

// Under the Preferences page's rows: the character's settings as a whole.
void your_settings(ULONGLONG now) {
    if (!character.empty()) {
        // A settings code to post online, and one from someone else.
        static std::string copied;
        heading(tr("Share Your Look"));
        if (ImGui::Button((std::string(tr("Share")) + "##xiris_share").c_str())) {
            copied = to_code(saved, SAVED_FORMAT);
            ImGui::SetClipboardText(copied.c_str());
            ImGui::SetNextWindowScroll(ImVec2(0, 0));
        }
        tell_item(tr("Share"), tr("Copies a shareable code containing your visual settings, including Render Scale, Draw Distance, Cutscene Speed and DLSS 5. FPS controls, upscaler selection and upscaling mode, frame generation, VR settings, HDR on/off, Paper White and Peak Brightness are excluded."));
        const float box = ImGui::GetTextLineHeight() * 3 + 2 * ImGui::GetStyle().FramePadding.y;
        copied_box("##xiris_shared", copied, tr("Copied settings code will appear here."), box);
        // Only the code's own settings are kept, never other text, and nothing changes before Import is confirmed.
        heading(tr("Import a Look"));
        dim_line(tr("Paste or enter a shared XIris settings code."));
        static char wanted[16384] = "";
        ImGui::InputTextMultiline("##xiris_code", wanted, sizeof wanted, ImVec2(-FLT_MIN, box),
                                  ImGuiInputTextFlags_WordWrap | (follow_game_keyboard() ? 0 : ImGuiInputTextFlags_ReadOnly));
        const char *const help = tr("Replaces your visual settings with a shared look, including Render Scale, Draw Distance, Cutscene Speed and DLSS 5. FPS controls, upscaler selection and upscaling mode, frame generation, VR settings, HDR on/off, Paper White and Peak Brightness are preserved.");
        tell_item(tr("Import"), help);
        const bool code = !from_code(wanted).empty();
        ImGui::BeginDisabled(!code);
        if (ImGui::Button((std::string(tr("Import")) + "##xiris_import").c_str())) ImGui::OpenPopup("##xiris_import");
        ImGui::EndDisabled();
        tell_item(tr("Import"), help);
        if (ImGui::BeginPopup("##xiris_import")) {
            ask(tr("Replace %s's current look? Included settings will be replaced, and any shareable settings missing from the code will return to their defaults."), character.c_str());
            if (ImGui::Button((std::string(tr("Apply")) + "##xiris_import").c_str())) {
                import_code(wanted);
                wanted[0] = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button((std::string(tr("Cancel")) + "##xiris_import").c_str())) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button((std::string(tr("Paste")) + "##xiris_code").c_str())) {
            const char *clip = ImGui::GetClipboardText();
            snprintf(wanted, sizeof wanted, "%s", clip ? clip : "");
            ImGui::ClearActiveID();   // (the box, if it has the keyboard, would put its own text back)
        }
        if (!code && std::strspn(wanted, " \t\r\n") != std::strlen(wanted)) dim_line(tr("Invalid XIris settings code."));
    }
    heading(tr("Your Settings"));
    if (!character.empty()) {
        const auto &list = others(now);
        if (!list.empty()) {
            if (std::find(list.begin(), list.end(), copy_from) == list.end()) copy_from = list[0];
            char tip[1024];
            snprintf(tip, sizeof tip, tr("Replaces %s's visual settings with those of the selected character. %s's FPS controls, upscaler selection and upscaling mode, frame generation, VR settings, HDR on/off, Paper White and Peak Brightness are preserved. Render Scale, Draw Distance, Cutscene Speed and DLSS 5 settings are copied."), character.c_str(), character.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(tr("Copy From"));
            ImGui::SameLine();
            const float copy_room = ImGui::CalcTextSize(tr("Copy")).x + 2 * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth((std::min)(180 * scale_now, ImGui::GetContentRegionAvail().x - copy_room));
            if (ImGui::BeginCombo("##xiris_copy_from", copy_from.c_str())) {
                for (const auto &n : list) if (ImGui::Selectable(n.c_str(), n == copy_from)) copy_from = n;
                ImGui::EndCombo();
            }
            tell_item(tr("Copy From"), tr("Choose another character with saved XIris settings on this PC."));
            ImGui::SameLine();
            if (ImGui::Button((std::string(tr("Copy")) + "##xiris_copy").c_str())) ImGui::OpenPopup("##xiris_copy");
            tell_item(tr("Copy From"), tip);
            if (ImGui::BeginPopup("##xiris_copy")) {
                ask(tr("Replace %s's settings with %s's?"), character.c_str(), copy_from.c_str());
                if (ImGui::Button((std::string(tr("Copy Settings")) + "##xiris_copy").c_str())) { copy_settings(copy_from); ImGui::CloseCurrentPopup(); }
                ImGui::SameLine();
                if (ImGui::Button((std::string(tr("Cancel")) + "##xiris_copy").c_str())) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
        }
    }
    if (ImGui::Button(tr("Reset All Settings"))) ImGui::OpenPopup("##xiris_reset");
    tell_item(tr("Reset All Settings"), tr("Restores default settings now and for future sessions, including setting Lighting to Off. VR headset placement, language, Expanded Texture Memory, Home pins and saved troubleshooting settings are preserved."));
    if (ImGui::BeginPopup("##xiris_reset")) {
        ask("%s", tr("Restore default settings? Lighting will be turned off and saved adjustments reset. VR headset placement, language, Expanded Texture Memory, Home pins and troubleshooting settings will be kept."));
        if (ImGui::Button((std::string(tr("Reset Everything")) + "##xiris_reset").c_str())) { reset_all(); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button((std::string(tr("Cancel")) + "##xiris_reset").c_str())) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// The panel's last line: whose settings these are and whether they are kept; the XIris in use, and a newer one's number when
// GitHub has one (update_check.hpp), asked once a character is in (their Check for Updates decides) and the panel is open.
void last_line() {
    const bool check = !character.empty() && value("update_check") != "0";
    if (check) check_for_update();
    const std::string latest = check ? newer_release() : std::string();
    char out[128] = "", whose[160];
    if (!latest.empty()) snprintf(out, sizeof out, tr("XIris %s is available."), latest.c_str());
    snprintf(whose, sizeof whose, tr("Settings for %s"), character.c_str());
    const std::string says = save_failed || home_failed || trial_save_failed ? std::string(tr("Changes applied, but could not be saved for the next session."))
        : character.empty() ? std::string(tr("Changes apply immediately. Your character's saved settings will load when you log in."))
        : std::string(whose) + " | " + tr("Changes apply immediately and are saved.");
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const auto width = [](const char *s) { return ImGui::CalcTextSize(s).x; };
    float x = at.x + ImGui::GetContentRegionAvail().x - 12 * scale_now;   // (12: the corner that resizes the window)
    if (!latest.empty()) x -= width(out) + width(tr("Download")) + 2 * style.ItemSpacing.x + 2 * style.FramePadding.x;
    text_cut(says, at.x, x - style.ItemSpacing.x, at.y - style.FramePadding.y, ImGuiCol_TextDisabled);
    ImGui::SetCursorScreenPos(ImVec2(x, at.y));
    if (latest.empty()) { ImGui::Dummy(ImVec2()); return; }
    ImGui::TextUnformatted(out);
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("Download"))) open_download();
}

// The top: XIris Graphics, the lighting drawn and its quality preset, and the cross that closes the panel.
void top_line() {
    const std::vector<Row> top = rows("top", values);
    const auto find = [&](const char *key) -> const Row & { return *std::find_if(top.begin(), top.end(), [&](const Row &r) { return r.key == key; }); };
    const Row &look = find("look"), &mode = find("lighting"), &preset = find("preset");
    const ImGuiStyle &style = ImGui::GetStyle();
    const float high = ImGui::GetFrameHeight(), pad = style.FramePadding.x;
    ImVec2 at = ImGui::GetCursorScreenPos();
    const float right = at.x + ImGui::GetContentRegionAvail().x;
    ImGui::PushFont(nullptr, style.FontSizeBase * 1.15f);
    ImGui::TextUnformatted("XIris");
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, at.y));
    if (ImGui::InvisibleButton(look.label.c_str(), ImVec2(high * 1.6f, high))) set("look", num(values, "look") != 0 ? "0" : "1");
    draw_switch(num(values, "look") != 0, ImGui::IsItemHovered());
    tell_item(look.label.c_str(), look.help.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%s    %s", this_version().c_str(), header_rate);
    const float left = ImGui::GetItemRectMax().x + style.ItemSpacing.x;
    const auto name = [&](const Item &it) { return it.value == 0 ? std::string(tr("Off")) : it.label; };   // (short: not "Off (Game's Lighting)")
    float modes = 0, presets = ImGui::CalcTextSize(preset.none.c_str()).x;
    for (const Item &it : mode.items) modes += ImGui::CalcTextSize(name(it).c_str()).x + 2 * pad;
    for (const Item &it : preset.items) presets = (std::max)(presets, ImGui::CalcTextSize(it.label.c_str()).x);
    presets += 2 * pad + high;
    ImDrawList *d = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(ImVec2(right - high, at.y));
    if (ImGui::InvisibleButton("##xiris_close", ImVec2(high, high))) open = false;
    {
        const ImVec2 mid(right - high * 0.5f, at.y + high * 0.5f);
        const float a = high * 0.2f;
        const ImU32 colour = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        d->AddLine(ImVec2(mid.x - a, mid.y - a), ImVec2(mid.x + a, mid.y + a), colour, 1.5f * scale_now);
        d->AddLine(ImVec2(mid.x + a, mid.y - a), ImVec2(mid.x - a, mid.y + a), colour, 1.5f * scale_now);
    }
    const float need = modes + style.ItemSpacing.x + presets, cross = high + style.ItemSpacing.x;
    if (left + need + cross <= right) at.x = right - cross - need;
    else at.y += high + style.ItemSpacing.y;   // (a narrow window: on a line of their own)
    d->AddRectFilled(at, ImVec2(at.x + modes, at.y + high), ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
    const int now = lighting(values);
    float x = at.x;
    for (const Item &it : mode.items) {
        const std::string s = name(it);
        const float w = ImGui::CalcTextSize(s.c_str()).x + 2 * pad;
        ImGui::SetCursorScreenPos(ImVec2(x, at.y));
        ImGui::BeginDisabled(mode.off || it.off);
        if (ImGui::InvisibleButton(("##lighting_" + text(it.value)).c_str(), ImVec2(w, high))) pick("lighting", it.value);
        const bool on = int(it.value) == now, hot = ImGui::IsItemHovered();
        tell_item(mode.label.c_str(), mode.help.c_str());
        if (on || hot) d->AddRectFilled(ImVec2(x, at.y), ImVec2(x + w, at.y + high), ImGui::GetColorU32(on ? ImGuiCol_Header : ImGuiCol_FrameBgHovered), style.FrameRounding);
        d->AddText(ImVec2(x + pad, at.y + style.FramePadding.y), ImGui::GetColorU32(on || hot ? ImGuiCol_Text : ImGuiCol_TextDisabled), s.c_str());
        ImGui::EndDisabled();
        x += w;
    }
    if (at.x + need > right) at.y += high + style.ItemSpacing.y, x = at.x - style.ItemSpacing.x;   // (too long a language for that line: the preset under it)
    ImGui::SetCursorScreenPos(ImVec2(x + style.ItemSpacing.x, at.y));
    ImGui::SetNextItemWidth(presets);
    ImGui::BeginDisabled(preset.off);
    list(preset, num(values, "preset"));
    ImGui::EndDisabled();
    tell_item(preset.label.c_str(), preset.help.c_str());
    for (const Row &r : top) if (r.kind == Kind::State) dim_line(r.label);
}

// The pages down the left side, under the search. A page nothing on it can act now is left out (the one shown stays).
void side(const Shown &s) {
    if (follow_game_keyboard() || query[0]) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##xiris_find", tr("Search settings"), query, sizeof query, ImGuiInputTextFlags_EscapeClearsAll);
        tell_item(tr("Search settings"), tr("Search by setting name or description. Press Enter or click outside the search box to return keyboard control to the game."));
    }
    const auto entry = [](int i, const std::string &title, bool waits = false) {
        ImGui::PushID(i);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float wide = ImGui::GetContentRegionAvail().x, high = ImGui::GetFrameHeight();
        const bool here = i == page && !query[0];
        if (ImGui::InvisibleButton("##page", ImVec2(wide, high))) page = i, query[0] = 0;
        if (here || ImGui::IsItemHovered())
            ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + wide, at.y + high), ImGui::GetColorU32(here ? ImGuiCol_Header : ImGuiCol_FrameBgHovered), ImGui::GetStyle().FrameRounding);
        text_cut(title, at.x + ImGui::GetStyle().FramePadding.x, at.x + wide - ImGui::GetStyle().FramePadding.x, at.y, waits ? ImGuiCol_TextDisabled : ImGuiCol_Text);
        ImGui::PopID();
    };
    entry(-1, tr("Home"));
    const auto &list = pages();
    std::string group;
    // Keep headset controls above the two utility pages.
    const int prefs = page_of("preferences"), vr = page_of("vr");
    for (int n = 0; n < int(list.size()); ++n) {
        const int i = n == prefs ? vr : n == vr ? prefs : n;
        if (n == prefs) group = list[prefs].group;
        else if (i != prefs && !list[i].group.empty()) group = list[i].group;
        // A page with nothing to set now is dimmed and says what it needs; one that can have nothing here is not there.
        if (s.use[i].empty() && i != page && (i == vr || s.all[i].empty())) continue;
        if (!group.empty()) {
            ImGui::Dummy(ImVec2(0, 2 * scale_now));
            ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 0.8f);
            ImGui::SetCursorPosX(ImGui::GetStyle().FramePadding.x);
            ImGui::TextDisabled("%s", group.c_str());
            ImGui::PopFont();
            group.clear();
        }
        entry(i, list[i].word == "checks" ? tr("Help & Diagnostics") : list[i].title, s.use[i].empty());
    }
}
void page_title(const std::string &title) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
}
// Reuse the original rows, including their availability and reset logic.
void cards(const Shown &s, bool on_home) {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float gap = 12 * scale_now, room = ImGui::GetContentRegionAvail().x;
    const bool two = room >= ImGui::GetFontSize() * 42;
    const float width = two ? (room - gap) / 2 : room;
    float bottom[2]{start.y, start.y};
    int count = 0, target = -1;
    std::string before;
    const ImVec2 mouse = ImGui::GetMousePos();
    const bool moving = on_home && !dragging.empty();
    const int dest = two && mouse.x > start.x + room/2 ? 1 : 0;
    const bool inside = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(21,25,48,255));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, gap);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(gap, std::floor(gap * .4f)));
    auto draw = [&](size_t p, const std::vector<Row> &rows, size_t first, const Favourite *fav) {
        const Row &head = rows[first];
        const auto &id = head.group_id;
        const std::string &name = head.head ? head.section : head.label;
        const int col = !two ? 0 : fav ? fav->column : count % 2;
        ++count;
        const float x = start.x + col*(width+gap), y = bottom[col];
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::BeginChild(id.c_str(), ImVec2(width, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
            ImGuiChildFlags_AlwaysAutoResize, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (fav) {
            // The title line is the handle; the pin, the switch and Reset Group drawn over it keep their own clicks.
            const auto a = ImGui::GetCursorScreenPos();
            const ImVec2 size(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight());
            ImGui::SetNextItemAllowOverlap();
            ImGui::InvisibleButton("##move", size);
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0)) dragging = id;
            if (ImGui::IsItemHovered()) tell(pages()[p].title + ": " + name, tr("Drag groups by their titles to rearrange your Home page."));
            if (ImGui::IsItemHovered() || dragging == id)
                ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x - 4*scale_now, a.y), ImVec2(a.x + size.x, a.y + size.y), ImGui::GetColorU32(ImGuiCol_FrameBgHovered), ImGui::GetStyle().FrameRounding);
            ImGui::SetCursorScreenPos(a);
        }
        const bool whole = !fav || fav->has("*");
        const bool has_body = first + 1 < rows.size() && rows[first + 1].group_id == id;
        if (whole) row(head, s.all[p], -1, !has_body, fav != nullptr);
        else heading(name.c_str());
        for (size_t j = first+1; j < rows.size() && rows[j].group_id == id; ++j) {
            const Row &r = rows[j];
            if (whole || fav->has(r.key)) row(r, s.all[p]);
            if (!on_home && r.key == "fps_background" && trial_visible()) {
                bool choice = trial_checked;
                ImGui::BeginDisabled(!trial_offered);
                const bool changed = ImGui::Checkbox("Experimental 30/1 (per character)", &choice);
                ImGui::EndDisabled();
                if (!trial_offered) {
                    ImGui::TextWrapped("30/1 stopped for safety. Restart this client to try again.");
                    continue;
                }
                if (changed) {
                    trial_checked = choice;
                    trial_save_failed = !save_trial();
                    if (trial_save_failed) xi12::log("native: panel: could not save 30/1 preference, using it in this session");
                }
                ImGui::SetItemTooltip("Targets 30 updates and 1 redraw per second in the background.\n"
                                      "Pauses when the game has focus or a menu is open.\n"
                                      "The choice is saved for this character only.");
                if (trial_save_failed) ImGui::TextWrapped("30/1 changed for this session only. Could not save the new choice.");
            }
        }
        ImGui::EndChild();
        bottom[col] = ImGui::GetItemRectMax().y + gap;
        if (moving && id == dragging)
            ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_SliderGrab), gap, 0, 2*scale_now);
        if (moving && dest == col && id != dragging && target < 0 && mouse.y < (y+bottom[col])/2) {
            target = col;
            before = id;
            ImGui::GetWindowDrawList()->AddLine(ImVec2(x,y-gap/2),ImVec2(x+width,y-gap/2),ImGui::GetColorU32(ImGuiCol_SliderGrab),3);
        }
    };
    if (on_home) {
        for (const auto &fav : home) {
            for (size_t p = 0; p < s.all.size(); ++p) {
                const auto &rows = s.all[p];
                auto it = std::find_if(rows.begin(), rows.end(), [&](const Row &r){ return r.group_id == fav.id; });
                if (it != rows.end()) { draw(p, rows, size_t(it-rows.begin()), &fav); break; }
            }
        }
    } else {
        const auto &rows = s.use[page];
        for (size_t j = 0; j < rows.size(); ++j)
            if (rows[j].head || rows[j].kind == Kind::Heading) draw(page, rows, j, nullptr);
    }
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    if (moving && inside && favourite(dragging) != home.end()) {
        if (target < 0) {
            const float x = start.x + dest*(width+gap), y = bottom[dest]-gap/2;
            ImGui::GetWindowDrawList()->AddLine(ImVec2(x,y),ImVec2(x+width,y),ImGui::GetColorU32(ImGuiCol_SliderGrab),3);
        }
        if (ImGui::IsMouseReleased(0)) {
            auto from = favourite(dragging);
            Favourite card = *from;
            home.erase(from);
            if (two) card.column = dest;
            home.insert(favourite(before), std::move(card));
            save_home();
        }
    }
    if (!ImGui::IsMouseDown(0)) dragging.clear();
    ImGui::SetCursorScreenPos(ImVec2(start.x, (std::max)(bottom[0], bottom[1])));
    ImGui::Dummy(ImVec2(0, 0));
    if (on_home && !count) dim_line(tr("Pin your favorite settings or groups to build your own Home page. Hover over a setting or group to find its pin."));
}

void page_now(const Shown &s, ULONGLONG now) {
    if (query[0]) {
        const std::vector<Found> found = search(query, s.all);
        char title[64];
        snprintf(title, sizeof title, tr("%d results"), int(found.size()));
        page_title(title);
        for (const Found &x : found) row(x.row, s.all[size_t(x.page)], x.page);
        return;
    }
    if (page != page_drawn) page_drawn = page, ImGui::SetScrollY(0);
    if (page == -1) {
        page_title(tr("Home"));
        if (home.size() > 1) dim_line(tr("Drag groups by their titles to rearrange your Home page."));
        cards(s, true);
        return;
    }
    const Tab shown_page = pages()[size_t(page)];
    const std::vector<Row> &all = s.all[size_t(page)], &use = s.use[size_t(page)];
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float right = at.x + ImGui::GetContentRegionAvail().x;
    page_title(shown_page.word == "checks" ? tr("Help & Diagnostics") : shown_page.title);
    const ImVec2 next = ImGui::GetCursorScreenPos();
    std::vector<std::string> keys;
    for (const Row &r : all) keys.insert(keys.end(), r.resets.begin(), r.resets.end());
    if (const std::string changes = put_back(all, keys); !changes.empty()) {
        if (reset_button(tr("Reset Page"), "page", right, at.y, changes)) reset(keys);
        go_to(next);
    }
    if (shown_page.word == "checks") {
        const bool split = ImGui::GetContentRegionAvail().x >= 42 * ImGui::GetFontSize() &&
            ImGui::BeginTable("##support", 2, ImGuiTableFlags_SizingStretchSame);
        static float beside = 0;   // Frame Time's height, as last drawn
        if (split) ImGui::TableNextColumn();
        const float top = ImGui::GetCursorScreenPos().y;
        report_info(split ? top + beside : 0);
        if (split) ImGui::TableNextColumn();
        heading(tr("Frame Time"));
        dim_line(tr("Shows where GPU rendering time is spent. The largest contributors are good places to start when improving performance."));
        frame_times(true);
        beside = ImGui::GetItemRectMax().y - top;
        if (split) ImGui::EndTable();
        start_settings();
    }
    cards(s, false);
    if (use.empty())   // (what the page waits for)
        for (const Row &r : all) if (!r.needs.empty()) { dim_line(r.needs); break; }
    if (shown_page.word == "preferences") your_settings(now);
}
// The strip's height: the longest help in this window's width and language, so it never changes while the panel is used;
// held to a quarter of the window (then it scrolls).
float strip_height(const Shown &s, float wide) {
    static float height = 0, for_wide = 0, font = 0;
    static unsigned lang = 0;
    if (for_wide != wide || font != ImGui::GetFontSize() || lang != lang_generation()) {
        for_wide = wide, font = ImGui::GetFontSize(), lang = lang_generation(), height = 0;
        for (const auto &rows : s.all)
            for (const Row &r : rows) height = (std::max)(height, ImGui::CalcTextSize(r.help.c_str(), nullptr, false, wide).y);
        height += 2 * ImGui::GetTextLineHeightWithSpacing();   // (the name, and what the row needs or goes back to)
    }
    return (std::min)(height, ImGui::GetWindowSize().y * 0.25f);
}
void strip(float height) {
    if (ImGui::BeginChild("##xiris_strip", ImVec2(0, height))) {
        if (strip_title.empty()) dim_line(tr("Hover over a setting for more information."));
        else ImGui::TextUnformatted(strip_title.c_str()), dim_line(strip_text);
    }
    ImGui::EndChild();
}

void panel_window(ULONGLONG now) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const auto at_most = [&](float w, float h, float share) { return ImVec2((std::min)(w * scale_now, screen.x * share), (std::min)(h * scale_now, screen.y * share)); };
    static float drawn_scale = 0;   // (another Panel Scale or screen: the window's own size goes with it)
    const ImGuiWindow *was = ImGui::FindWindowByName("###xiris_panel");
    if (was && drawn_scale && drawn_scale != scale_now)
        ImGui::SetNextWindowSize(ImVec2(was->SizeFull.x * scale_now / drawn_scale, was->SizeFull.y * scale_now / drawn_scale));
    else ImGui::SetNextWindowSize(at_most(1100, 730, 0.9f), ImGuiCond_FirstUseEver);
    drawn_scale = scale_now;
    ImGui::SetNextWindowPos(ImVec2(40 * scale_now, 40 * scale_now), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(at_most(520, 360, 1), screen);
    if (ImGui::Begin("XIris###xiris_panel", &open, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (value("ready") != "1") {
            ImGui::TextUnformatted(tr("Starting XIris…"));
        } else {
            top_line();
            // What the game itself lacks, in the renderer's words: a zone it could not load, a game with 2 GB of memory.
            for (const char *k : {"state_zone_notice", "state_memory_notice"})
                if (const auto t = notice_said(value(k)); !t.empty()) ImGui::TextWrapped("%s", t.c_str());
            // The renderer's second program (lighting and upscaling) stopped: it starts again by itself, three times at most.
            if (value("state_helper") == "stopped") {
                bool restart = false;
                const std::string t = helper_stopped(values, restart);
                ImGui::TextWrapped("%s", t.c_str());
                if (restart && ImGui::Button(tr("Restart Lighting & Upscaling"))) send("helper on");
            }
            ImGui::Separator();
            const Shown &s = pages_now();
            const float gap = ImGui::GetStyle().ItemSpacing.y, wide = ImGui::GetContentRegionAvail().x, help = strip_height(s, wide);
            const float high = (std::max)(60 * scale_now, ImGui::GetContentRegionAvail().y - help - ImGui::GetTextLineHeight() - 3 * gap - 2);   // (the strip, the last line)
            float left = 0;
            for (const Tab &t : pages()) left = (std::max)(left, ImGui::CalcTextSize(t.title.c_str()).x);
            left = (std::min)((std::max)(left + 24 * scale_now, 150 * scale_now), wide * 0.35f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 2 * scale_now));   // (every page in view)
            if (ImGui::BeginChild("##xiris_side", ImVec2(left, high))) side(s);
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::SameLine(0, 18 * scale_now);
            // (the scroll bar's room is always there, so nothing moves when a page grows; the bar only where there is more to see)
            static bool more = false;
            if (!more) ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0, 0, 0, 0));
            const bool drawn = ImGui::BeginChild("##xiris_page", ImVec2(0, high), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
            if (!more) ImGui::PopStyleColor();
            if (drawn) page_now(s, now), more = ImGui::GetScrollMaxY() > 0;
            ImGui::EndChild();
            ImGui::Separator();
            if (!pin_group.empty()) apply_pin();
            strip(help);
            last_line();
        }
    }
    ImGui::End();
}

constexpr ImGuiWindowFlags CORNER = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
// The FPS counter (panel fps): the game's frames over each half second, and under them what reaches the eye beside them,
// as the renderer counts it: frame generation's frames (FG) or the headset's moved pictures (SW, spacewarp).
// Lights Only's labels (lamp_labels.hpp), behind every window: a dark box above each lamp's flame, a line down
// to it. Only while the helper writes them (it stops when the check is off or no lamp is near).
bool lamp_labels_fresh(ULONGLONG now) {
    std::lock_guard<std::mutex> lock(native::lamp_labels_mutex);
    return !native::lamp_labels.empty() && now - native::lamp_labels_at < 500;
}
void lamp_labels_window(unsigned width, unsigned height) {
    std::lock_guard<std::mutex> lock(native::lamp_labels_mutex);
    ImDrawList *d = ImGui::GetBackgroundDrawList();
    for (const native::LampLabel &l : native::lamp_labels) {
        const ImVec2 at(l.x * float(width), l.y * float(height)), size = ImGui::CalcTextSize(l.text.c_str());
        const ImVec2 a(at.x - size.x * .5f - 4, at.y - size.y - 16), b(at.x + size.x * .5f + 4, at.y - 12);
        d->AddLine(ImVec2(at.x, at.y - 12), at, IM_COL32(255, 255, 255, 200));
        d->AddRectFilled(a, b, IM_COL32(0, 0, 0, 170), 3);
        d->AddText(ImVec2(a.x + 4, a.y + 2), IM_COL32(255, 255, 255, 255), l.text.c_str());
    }
}
void ms_line(const char *name, double ms, const char *says = nullptr) {   // (the numbers in a column of their own)
    const float start = ImGui::GetCursorPosX();
    ImGui::TextUnformatted(name);
    if (says) tell_item(name, says);
    char s[32];
    snprintf(s, sizeof s, "%.1f ms", ms);
    ImGui::SameLine();
    ImGui::SetCursorPosX((std::max)(ImGui::GetCursorPosX(), start + ImGui::GetFontSize() * 11 - ImGui::CalcTextSize(s).x));
    ImGui::TextUnformatted(s);
    if (says) tell_item(name, says);
}
// Where the frame's time goes (the Diagnostics page and under the FPS counter): nothing until a second is measured.
void frame_times(bool bar) {
    const std::vector<Cost> costs = frame_costs(values);
    if (costs.empty()) { dim_line(tr("Measuring…")); return; }
    const double card = num(values, "state_cost_card");
    if (bar) {
        ImDrawList *d = ImGui::GetWindowDrawList();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float wide = ImGui::GetContentRegionAvail().x, high = ImGui::GetFontSize() * 0.8f;
        double shown = 0;   // (the parts listed: one too small for a line is in none)
        for (const Cost &c : costs) shown += c.ms;
        float x = at.x;
        for (const Cost &c : costs) {
            const float next = (std::min)(at.x + wide, x + wide * float(c.ms / shown));
            d->AddRectFilled(ImVec2(x, at.y), ImVec2(next, at.y + high), c.colour);
            x = next;
        }
        ImGui::Dummy(ImVec2(wide, high));
    }
    ms_line(tr("Frame"), num(values, "state_cost_frame"));
    ms_line(tr("GPU"), card);
    for (const Cost &c : costs) {
        ImGui::PushStyleColor(ImGuiCol_Text, c.colour);
        ms_line(tr(c.name), c.ms, bar ? tr(c.says) : nullptr);
        ImGui::PopStyleColor();
    }
    if (const char *by = frame_limit(values); *by) ImGui::TextUnformatted(tr(by));
}
void fps_window(bool overlay) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    const double s = double(t.QuadPart) / ticks_per_second.QuadPart;
    if (fps_since < 0) fps_since = s, fps_frames = 0;
    ++fps_frames;
    if (s - fps_since >= 0.5) {
        snprintf(header_rate, sizeof header_rate, "%.0f FPS    %.1f ms", fps_frames / (s - fps_since), 1000 * (s - fps_since) / fps_frames);
        char line[64];
        int n = snprintf(line, sizeof line, "FPS %.0f", fps_frames / (s - fps_since));
        const std::string kind = value("state_shown");
        const double shown = num(values, "state_shown_fps");
        if ((kind == "fg" || kind == "sw") && shown > 0) snprintf(line + n, sizeof line - n, "\n%s %.0f", kind == "fg" ? "FG" : "SW", shown);
        fps_text = line, fps_since = s, fps_frames = 0;
    }
    if (!overlay || fps_text.empty()) return;
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("##xiris_fps", nullptr, CORNER | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(fps_text.c_str());
        if (value("show_times") == "1") frame_times(false);
    }
    ImGui::End();
}
// A zone the game could not load is said on the screen too, with the panel shut.
void notice_window(const std::string &notice) {
    ImGui::SetNextWindowPos(ImVec2(10, 60 * scale_now), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(420 * scale_now, 0), ImGuiCond_Always);
    if (ImGui::Begin("##xiris_notice", nullptr, CORNER)) ImGui::TextWrapped("%s", notice.c_str());
    ImGui::End();
}
}

void init(HWND w, const std::wstring &dll_folder) {
    trial_offered = trial_checked = trial_revoked = trial_save_failed = false;
    window = w;
    folder = dll_folder + L"\\xiris\\settings\\";
    ini = dll_folder + L"\\xiris.ini";
    CreateDirectoryW((dll_folder + L"\\xiris").c_str(), nullptr);
    CreateDirectoryW(folder.c_str(), nullptr);
    CreateDirectoryW((folder + L"characters").c_str(), nullptr);
    init_i18n(dll_folder);
    mouse_file_name = xi12::layout::folder(dll_folder, L"commands") + L"look-command-" + std::to_wstring(GetCurrentProcessId()) + L".txt.mouse";   // (look_settings.cpp's own_file)
    follow_game_mouse();
    xi12::native::look_settings_panel(&command);
    applied = false, next_try = 0;   // a new graphics device starts from the start values: the character's are sent again
}

void shutdown() {
    background_trial_available(false);
    xi12::native::look_settings_panel(nullptr);
    active = false, mouse_taken = false;
    go_first(false, false);
    unfollow_game_mouse();
    if (!mouse_file.empty()) DeleteFileW(mouse_file.c_str());
    mouse_file.clear(), mouse_written = -1;
    unfollow_game_keyboard();
    if (context) ImGui::DestroyContext(context);
    context = nullptr, font_en = font_zh = font_ja = nullptr, scale_now = 0, window = nullptr;
}

bool character_applied() { return applied && !character.empty(); }
bool is_open() { return open; }
void background_trial_available(bool allowed) {
    if (trial_revoked || allowed == trial_offered) return;
    trial_offered = allowed;
    if (!allowed) { trial_revoked = true; return; }
    load_trial();
}
bool background_trial_matches(const char *name) {
    return trial_offered && name && trial_visible() && character == name;
}
bool background_trial_enabled() { return trial_offered && trial_checked && trial_visible(); }

int command(const char *words) {
    std::string w = words ? words : "";
    while (!w.empty() && (w.back() == ' ' || w.back() == '\r' || w.back() == '\n')) w.pop_back();
    if (!w.compare(0, 9, "character") && (w.size() == 9 || w[9] == ' ') && !valid_name(w.size() > 10 ? w.substr(10) : "")) return 0;
    std::lock_guard<std::mutex> lock(queue_mutex);
    queue.push_back(std::move(w));
    return 1;
}

void in_world(uint32_t id, const char *name) {
    here = id;
    if (!id) return;
    if (id != seen && !told_early) {
        if (!valid_name(name)) return;   // (not there yet: looked at again next frame)
        set_character(name);
        xi12::log("native: panel: the character's settings, by the name in the game");   // (never the name itself)
    }
    seen = id, told_early = false;
}

ImDrawData *frame(unsigned width, unsigned height, unsigned *skipped_overlay) {
    if (skipped_overlay) *skipped_overlay = 0;
    std::vector<std::string> now_queue;
    { std::lock_guard<std::mutex> lock(queue_mutex); now_queue.swap(queue); }
    for (const auto &words : now_queue) run(words);
    const ULONGLONG now = GetTickCount64();
    apply_saved(now);
    auto fps = saved.find("show_fps");
    const bool fps_on = fps != saved.end() && fps->second == "1";
    if (!values_at || now - values_at >= (open ? 250u : fps_on ? 500u : 1000u)) read_values();
    const std::string notice = open ? std::string() : value("state_zone_notice");
    const bool labels = lamp_labels_fresh(now);
    const bool shows = open || fps_on || !notice.empty() || labels;
    const bool on_checks = open && !query[0] && page >= 0 && size_t(page) < pages().size() && pages()[size_t(page)].word == "checks";
    xi12::native::frame_cost_wanted = on_checks || (fps_on && value("show_times") == "1");
    active = shows;
    go_first(shows, open);
    if (!shows || !width || !height) {
        mouse_taken = false, fps_since = -1;
        tell_mouse(false);
        set_typing(false);
        return nullptr;
    }
    if (!context) make_context();
    ImGui::SetCurrentContext(context);
    select_locale_font();
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(width), float(height));
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    io.DeltaTime = (std::max)(1e-4f, float(double(t.QuadPart - last_tick.QuadPart) / ticks_per_second.QuadPart));
    scale_to(height);
    mouse_in(width, height);
    keys_in();
    // Held picture, passive overlays only. Keep the input pumps and every game tick for FPS.
    // Do not open an empty ImGui frame. The next visible FPS window should keep its layout,
    // with DeltaTime measured from the last actual frame. Any input or capture wins.
    if (skipped_overlay && !open && (!window || GetForegroundWindow() != window) &&
        context->InputEventsQueue.empty() && !ImGui::IsMousePosValid() && !ImGui::IsAnyMouseDown() &&
        !ImGui::IsAnyItemActive() && !io.WantCaptureMouse && !io.WantCaptureKeyboard && !io.WantTextInput &&
        context->WantCaptureMouseNextFrame < 0 && context->WantCaptureKeyboardNextFrame < 0 &&
        context->WantTextInputNextFrame <= 0) {
        if (fps_on) fps_window(false);
        else fps_since = -1;
        mouse_taken = false;
        tell_mouse(false);
        set_typing(false);
        *skipped_overlay = 1;
        return nullptr;
    }
    last_tick = t;
    ImGui::NewFrame();
    if (labels) lamp_labels_window(width, height);
    if (open || fps_on) fps_window(fps_on);
    else fps_since = -1;
    if (open) panel_window(now);
    if (!notice.empty()) notice_window(notice_said(notice));
    ImGui::Render();
    mouse_taken = io.WantCaptureMouse;
    tell_mouse(mouse_taken);
    set_typing(open && io.WantTextInput && GetForegroundWindow() == window);
    return ImGui::GetDrawData();
}
}
