#include "panel_rows.hpp"
#define NOMINMAX
#include "../../rtworker/look_protocol.hpp"
#include "panel_i18n.hpp"
#include "../look_settings.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace xi12::panel {
namespace {
const std::string *find(const Values &v, const std::string &key) {
    const auto i = v.find(key);
    return i == v.end() ? nullptr : &i->second;
}
bool is(const Values &v, const std::string &key, const char *text) {
    const std::string *s = find(v, key);
    return s && *s == text;
}
// Lua's tonumber: the whole text as a number, spaces around it allowed; false for an empty text or one that is not a number.
bool tonumber(const std::string &text, double &n) {
    const char *s = text.c_str();
    char *end = nullptr;
    n = std::strtod(s, &end);
    if (end == s) return false;
    while (std::isspace((unsigned char)*end)) ++end;
    return !*end;
}
double number_or(const std::string &text, double fallback) {
    double n;
    return tonumber(text, n) ? n : fallback;
}
std::string f(const char *fmt, ...) {
    va_list a, b;
    va_start(a, fmt);
    va_copy(b, a);
    std::string s(std::max(0, vsnprintf(nullptr, 0, fmt, a)), '\0');
    vsnprintf(&s[0], s.size() + 1, fmt, b);
    va_end(b);
    va_end(a);
    return s;
}
std::string tostring(double n) { return f("%.14g", n); }   // Lua's own (a number joined to text, tostring)
// Lua's list[n]: the entry when n is a whole number from `first` (the list's first index) on, else nil.
const char *at(const std::vector<const char *> &list, int first, double n) {
    const double i = n - first;
    return i >= 0 && i < list.size() && i == std::floor(i) ? list[size_t(i)] : nullptr;
}

// Each setting: the command that sets it from the value as the renderer reports it.
using Form = std::function<std::string(const std::string &)>;
std::string onoff(const std::string &v) { return number_or(v, 0) != 0 ? "on" : "off"; }
std::string decimal(const std::string &v) { return f("%.3f", number_or(v, 0)); }
Form word(int first, std::vector<const char *> list, const char *fallback) {
    return [=](const std::string &v) { const char *w = at(list, first, number_or(v, 0)); return std::string(w ? w : fallback); };
}
Form cmd(const char *prefix, Form form) { return [=](const std::string &v) { return prefix + (" " + form(v)); }; }
Form cmd_switch(const char *prefix) { return cmd(prefix, onoff); }
Form cmd_number(const char *prefix) { return cmd(prefix, decimal); }
const std::vector<const char *> DLSS = { "off", "dlaa", "quality", "balanced", "performance" };   // from 0

// The settings with a choice of words, and the master (sent as the add-ons sent it: "on", "off"); every other one from its
// line in the settings' table (look_settings.hpp): a switch's words, or a number.
const std::unordered_map<std::string, Form> &commands() {
    static const std::unordered_map<std::string, Form> list = [] {
        std::unordered_map<std::string, Form> l = {
            { "look", onoff },
            { "preset", cmd("preset", word(1, { "low", "medium", "high", "ultra", "off" }, "off")) },
            { "world", [](const std::string &s) { const double v = number_or(s, 100); return "world " + (v == 0 ? "game" : v == 100 ? "screen" : tostring(v)); } },
            { "fps_limit", [](const std::string &s) { const double v = number_or(s, 1); return "fps " + (v == 0 ? "off" : v == 1 ? "screen" : tostring(v)); } },
            { "render_fps", [](const std::string &s) { const double v = number_or(s, 0); return "fps render " + (v == 0 ? "off" : tostring(v)); } },
            { "render_background", [](const std::string &s) { const double v = number_or(s, 0); return "fps renderbg " + (v == 0 ? "off" : tostring(v)); } },
            { "fps_background", [](const std::string &s) { const double v = number_or(s, 0); return "fps background " + (v == 0 ? "off" : tostring(v)); } },
            { "cutscene_speed", [](const std::string &s) { const double v = number_or(s, 1); return "cutscene " + (v <= 1 ? "off" : tostring(v)); } },
            { "dlss", cmd("dlss", word(0, DLSS, "off")) }, { "vr_dlss", cmd("dlss vr", word(0, DLSS, "quality")) },
            { "upscaler", cmd("upscaler", word(0, { "auto", "dlss", "fsr" }, "auto")) },
            { "framegen", [](const std::string &s) { const double n = number_or(s, 0); return "framegen " + (n >= 1 && n <= 3 ? tostring(n + 1) + "x" : "off"); } },
            { "framegen_by", cmd("framegen by", word(0, { "auto", "dlss", "fsr" }, "auto")) },
            { "dlss5_look", cmd("dlss5 look", word(0, { "default", "natural", "cinematic" }, "default")) },
            { "dlss5_preset", cmd("dlss5 preset", word(1, { "faithful", "balanced", "strong", "nvidia", "full" }, "full")) },
            { "dlss5_model", cmd("dlss5 model", word(0, { "default", "a", "b", "c", "d" }, "default")) },
            { "dlss5_size", cmd("dlss5 size", word(0, { "full", "high", "balanced", "performance" }, "full")) },
            { "traced_preset", cmd("traced preset", word(0, { "default", "d", "e", "f" }, "default")) },
            { "traced_view", cmd("traced view", word(0, { "off", "direct", "bounced", "least", "meters", "albedo", "normal" }, "off")) },
        };
        for (const native::LookSetting &k : native::kLookSettings) {
            if (!k.key || !k.command || l.count(k.key)) continue;
            if (k.off) l.emplace(k.key, cmd(k.command, [off = k.off, on = k.on](const std::string &v) { return std::string(number_or(v, 0) != 0 ? on : off); }));
            else if (k.lo < k.hi) l.emplace(k.key, cmd_number(k.command));
        }
        return l;
    }();
    return list;
}

// What the row makers read (the Lua's `c`): the values, and whether the headset and path tracing run.
struct C {
    const Values &v;
    bool vr, pt;          // pt: path tracing chosen, on a card that runs it
    int chosen, mode;     // the lighting chosen (lighting()), and the one this card runs (Shadow Maps in place of rays)
    const std::string *get(const char *k) const { return find(v, k); }
    bool has(const char *k) const { return get(k) != nullptr; }
    bool is(const char *k, const char *text) const { return panel::is(v, k, text); }
    std::string str(const char *k, const char *fallback) const { const std::string *s = get(k); return s ? *s : fallback; }   // `c.v.k or fallback`
    std::string said(const char *k, const char *fallback = "?") const { return trs(str(k, fallback)); }   // (a reason of the renderer's)
    double num(const char *k, double fallback = 0) const { const std::string *s = get(k); return s ? number_or(*s, fallback) : fallback; }
    bool on(const char *k) const { return num(k) != 0; }
    bool maps() const {
        const unsigned features = unsigned(num("state_sun_features"));
        return is("state_rt", "maps") || (on("sun_maps") && (!features || (features & look::SunMaps)));
    }
};

// The settings a check holds (look_check_holds: "A, B"), each by its name in the panel's language.
std::string names_said(const std::string &list) {
    std::string s;
    for (size_t at = 0; at < list.size();) {
        const size_t end = (std::min)(list.find(", ", at), list.size());
        s += (s.empty() ? "" : ", ") + trs(list.substr(at, end - at));
        at = end + 2;
    }
    return s;
}
// The material maps' state (MaterialMaps::state) in the panel's language.
std::string materials_said(const std::string &s) {
    unsigned known = 0, named = 0, without = 0;
    const std::string none = "no material pack found in ";
    if (!s.compare(0, none.size(), none)) return f(tr("no material pack found in %s"), s.substr(none.size()).c_str());
    if (std::sscanf(s.c_str(), "Active: %u textures with maps (%u matched by name), %u without", &known, &named, &without) != 3) return s;
    std::string out = f(tr("Active: %u textures with maps (%u matched by name), %u without"), known, named, without);
    for (const char *part : { " (no name mapping file for HD packs)", " (some maps could not be loaded)",
                              "; using XIris roughness values because the pack has none" })
        if (s.find(part) != std::string::npos) out += tr(part);
    return out;
}

// A row being made. Its setters are the Lua row makers' options (`o`), named after the fields they set.
struct R : Row {
    R &indent(int n) { Row::indent = n; return *this; }
    R &off(bool b) { Row::off = b; return *this; }
    R &needs(const std::string &s) { Row::needs = trs(s); return *this; }   // why its own `off` is so, where no setting above it says it
    R &why(const std::string &s) { Row::why = trs(s); return *this; }
    R &part(const std::string &s) { Row::part = trs(s); return *this; }
    R &vr_why(const std::string &s) { Row::vr_why = trs(s); return *this; }
    R &vr_note(const std::string &s) { Row::vr_note = trs(s); return *this; }
    R &none(const std::string &s) { Row::none = trs(s); return *this; }
    R &dlaa(const std::string &s) { Row::dlaa = trs(s); return *this; }
    R &first(int n) { Row::first = n; return *this; }
    R &headset() { Row::headset = true; return *this; }
    R &check() { Row::check = true; return *this; }
    R &rays() { Row::rays = true; return *this; }
    R &any_card() { Row::any_card = true; return *this; }
};
R row(Kind kind, const std::string &key, const std::string &label, const std::string &help) {
    R r;
    r.kind = kind, r.key = key, r.name = label, r.label = trs(label), r.help = trs(help);
    return r;
}
R toggle(const char *key, const char *label, const std::string &help) { return row(Kind::Toggle, key, label, help); }
// Sliders show value * scale through fmt.
R slider(const char *key, const char *label, double lo, double hi, const char *fmt, double scale, const std::string &help) {
    R r = row(Kind::Slider, key, label, help);
    r.lo = lo, r.hi = hi, r.fmt = fmt ? tr(fmt) : "", r.scale = scale;
    return r;
}
R choice(const char *key, const char *label, std::vector<Item> items, const std::string &help) {
    R r = row(Kind::Choice, key, label, help);
    for (Item &it : items) {
        it.label = trs(it.label);
        if (!it.group.empty()) it.group = trs(it.group);
    }
    r.items = std::move(items);
    return r;
}
R heading(const char *text) { return row(Kind::Heading, "", text, ""); }
R state(const std::string &text) { return row(Kind::State, "", text, ""); }   // without text: Lua's nil, left out by rows()
R button(const char *label, const char *help, std::function<void(const Set &, const Send &)> act) {
    R r = row(Kind::Button, "", label, help);
    r.act = std::move(act);
    return r;
}
const char *const PCT = "%.0f%%";
const char *const CEL_VR = "Unavailable in VR.";   // (Cel Shading is drawn in the flat window pass)

// Over the tabs: the master switch, the lighting and its quality preset.
std::vector<Row> top(const C &c) {
    const bool look_off = c.is("look", "0"), unavailable = c.is("state_rt", "no");
    const std::string *pt = c.get("state_traced");
    R mode = choice("lighting", "Lighting", { { 0, "Off (Game's Lighting)" }, { 1, "Shadow Maps" }, { 2, "Ray Tracing" }, { 3, "Path Tracing" } },
        "Choose the lighting method. Off uses the original game lighting, Shadow Maps adds sun and moon shadows, Ray Tracing "
            "adds realistic lighting and shadows, and Path Tracing offers the most detailed lighting at the highest "
            "performance cost. Your lighting adjustments are retained when switching modes; Path Tracing enables "
            "Quality upscaling if it was off.").off(look_off);
    const unsigned kinds = unsigned(c.num("state_sun_features"));
    for (Item &it : mode.items)
        it.off = it.value > 0 && (unavailable || (it.value >= 2 && c.is("state_rt", "maps")) || (it.value == 1 && kinds && !(kinds & look::SunMaps)));
    return {
        toggle("look", "XIris Graphics", "Enables XIris's visual enhancements. Turn off to compare with the original game; "
            "V-Sync, FPS limits, cutscene speed, HDR and Maximum LOD remain available."),
        mode,
        state(c.chosen > c.mode ? "Ray Tracing is not supported by this GPU. Using Shadow Maps instead; your selected mode is saved."
            : c.chosen < c.mode ? "Using Ray Tracing because Shadow Maps are unavailable." : ""),
        state(unavailable && c.chosen ? f(tr("Sun and moon shadows are unavailable. %s"), c.said("state_rt_why", "").c_str()) : ""),
        state(c.pt && pt && *pt == "failed" ? "Path Tracing failed to start. Using Ray Tracing instead. See xiris-helper.log for details."
            : c.pt && pt && *pt != "on" && *pt != "off" && *pt != "starting" ? f(tr("Not running: %s"), tr(pt->c_str())) : ""),
        choice("preset", "Quality Preset", { { 1, "Low" }, { 2, "Medium" }, { 3, "High" }, { 4, "Ultra" } },
            "Adjusts rendering quality and performance together, including lighting quality, lamp size and distance, volumetric "
                "lighting and VR lens optimization. Your brightness and color adjustments are preserved. Custom "
                "means a preset-controlled setting has changed.").none("Custom").off(look_off || !c.chosen),
    };
}

// What came of Expanded Texture Memory at this start (texture_memory.hpp), or that the switch waits for the next one.
std::string texture_memory_line(const C &c) {
    const std::string got = c.str("state_texture_memory", "");
    const double mb = c.num("state_texture_memory_mb");
    if (got.empty()) return "";
    if (got == "small") return "Unavailable: the game is limited to 2 GB of address space. See the XIris README for instructions to enable 4 GB support.";
    if (got == "unavailable") return "Unavailable: XIris could not locate the texture memory setting in this game build.";
    if (c.on("texture_memory_failed")) return "Could not update xiris.ini.";
    if (c.on("texture_memory") == (got == "off")) return "Requires a game restart.";
    if (got == "on" && mb && mb < 320) return f(tr("Not enough available address space to expand texture memory at startup. Current allocation: %.0f MB."), mb);
    return mb ? f(tr("Current texture memory: %.0f MB."), mb) : "";
}
// Describe selected ceilings in normal play. Measured rates belong to the counter.
std::string background_summary(const C &c) {
    if (c.is("state_timing", "off")) return {};
    if (c.vr || c.on("framegen")) return tr("Separate drawing limits pause in VR or with Frame Generation.");
    const int active = int(c.num("fps_limit", 1)), background = int(c.num("fps_background"));
    int updates = background;
    if (active >= 20 && (!updates || active < updates)) updates = active;
    const int pictures = int(c.num("render_background"));
    if (!pictures || (updates && pictures >= updates))
        return tr("In the background, the game draws a frame on every update.");
    if (!updates) return tr("The game keeps updating between frames. The active update setting still applies.");
    if (pictures == 1)
        return f(tr("In the background, the game updates up to %d times a second and draws one frame per second."), updates);
    return f(tr("In the background, the game runs up to %d updates and draws up to %d frames per second."), updates, pictures);
}

std::vector<Row> display(const C &c) {
    const bool memory_fixed = c.is("state_texture_memory", "small") || c.is("state_texture_memory", "unavailable");
    const bool upscaled = c.num("dlss") >= 2;
    const bool timing_off = c.is("state_timing", "off");
    return {
        toggle("vsync", "V-Sync", "Synchronizes frames with your display to reduce tearing. The active update limit still applies.").vr_why("In VR, the headset controls the refresh rate."),
        choice("fps_limit", "Active updates/sec", { { 0, "Unlimited" }, { 1, "Match Display" }, { 30, "30" }, { 60, "60" }, { 90, "90" },
            { 120, "120" }, { 144, "144" }, { 165, "165" }, { 240, "240" }, { 360, "360" } }, std::string("Limits game updates without changing game speed. Match "
                "Display follows the display's refresh rate with V-Sync, or stays slightly below it without V-Sync. "
                "Generated frames count toward this limit.")
            + (c.vr ? " In VR, the headset's refresh rate is used." : "")).off(timing_off),
        state(timing_off ? f(tr("XIris frame timing is unavailable: %s. FPS limits and Cutscene Speed are unavailable."), c.said("state_timing_why").c_str()) : ""),
        choice("render_fps", "Active frames/sec", { { 0, "Every update" }, { 5, "5" }, { 10, "10" }, { 15, "15" }, { 20, "20" }, { 30, "30" }, { 45, "45" }, { 60, "60" } },
            "How often the game draws a picture while active. Every update draws a frame each time the game updates.").off(timing_off || c.vr || c.num("framegen") > 0),
        choice("fps_background", "Background updates/sec", { { 0, "Same as active" }, { 5, "5" }, { 10, "10" }, { 15, "15" }, { 30, "30" }, { 60, "60" } },
            "How often the game processes events while inactive or minimized. With a background frame limit, "
            "low caps can rise to 60 at login or 30 during zoning, within the active limit.").off(timing_off),
        choice("render_background", "Background frames/sec", { { 0, "Every update" }, { 1, "1" }, { 2, "2" }, { 5, "5" }, { 10, "10" }, { 15, "15" }, { 20, "20" }, { 30, "30" }, { 45, "45" }, { 60, "60" } },
            "Drawing fewer frames reduces graphics work while the game keeps updating. With a background frame limit, "
            "XIris pauses your Look until you return, except with HDR, VR, Frame Generation or diagnostic views.").indent(1).off(timing_off || c.vr || c.num("framegen") > 0),
        state(background_summary(c)),
        toggle("show_fps", "FPS Counter", "The movable counter shows updates per second (FPS) and, when limited, pictures per second "
            "(Render). With Frame Generation or VR Spacewarp the second number is total displayed FPS. "
            "Toggle with /xiris fps (//xiris fps in Windower)."),
        toggle("show_times", "Frame Time Breakdown", "Shows how long each frame takes, which graphics features use the most GPU "
            "time, and what limits your frame rate. Measurements are collected only while the breakdown is visible.").indent(1).off(!c.on("show_fps")),
        choice("panel_size", "Panel Scale", { { 50, "50%" }, { 60, "60%" }, { 70, "70%" }, { 80, "80%" }, { 90, "90%" },
            { 100, "100%" }, { 110, "110%" }, { 125, "125%" }, { 150, "150%" }, { 175, "175%" }, { 200, "200%" } },
            "Adjusts the size of the XIris settings panel and FPS counter, not the game's interface. 100% follows Windows' display scaling."),
        choice("panel_lang", "Language", { { 0, "Auto (System)" }, { 1, "English" }, { 2, "Chinese (Simplified)" }, { 3, "Japanese" } },
            "Changes the panel language for all characters on this PC. Auto (System) follows Windows. Reset All Settings "
                "preserves this preference; resetting its group or page restores Auto (System)."),
        toggle("texture_memory", "Expanded Texture Memory", "Increases the game's texture and model memory from 192 MB to 320 "
            "MB, helping prevent crashes with HD texture packs. Applies to all characters after restarting the game; "
            "replaces the need for LimitBreak for this purpose.").off(memory_fixed),
        state(texture_memory_line(c)),
        toggle("update_check", "Check for Updates", "Checks GitHub for updates the first time you open the panel after logging "
            "in, once per game session. Skipped when XIris VR is installed. This is XIris's only network access; "
            "turn off to disable it."),
        choice("cutscene_speed", "Cutscene Speed", { { 1, "Normal Speed" }, { 2, "2x Speed" }, { 3, "3x Speed" },
            { 4, "4x Speed" }, { 5, "5x Speed" }, { 6, "6x Speed" } }, "Speeds up cutscene animations and dialogue. Choice menus remain at normal speed.").off(timing_off),
        choice("world", "Render Scale", { { 0, "Game Resolution" }, { 50, "50%" }, { 75, "75%" },
            { 100, "100% (Window)" }, { 125, "125%" }, { 150, "150%" }, { 200, "200%" } },
            "Sets the 3D rendering resolution relative to the game window. Lower values improve performance; higher values can "
                "improve detail at a performance cost. Menus and nameplates are unaffected.").off(upscaled).needs("Render Scale is controlled by the selected upscaling mode.").vr_why("In VR, resolution is controlled by VR Render Scale and VR "
                "upscaling."),
        state(!c.vr && c.has("state_world") && c.has("state_window")
            ? f(tr("Render resolution: %s | Window resolution: %s"), c.get("state_world")->c_str(), c.get("state_window")->c_str()) : ""),
        toggle("detail", "Maximum Level of Detail (LOD)", "Keeps scenery models at their highest available detail, reducing "
            "visible changes in their shape as you move. May increase rendering cost."),
        state(c.is("state_detail", "unavailable") ? "Maximum LOD applies only to XIris scenery because this game build's "
            "original detail setting could not be located."
            : c.is("state_detail", "changed") ? "Maximum LOD applies only to XIris scenery because another tool controls the game's original detail setting." : ""),
        toggle("aniso", "Anisotropic Filtering (16x)", "Keeps textures such as roads, floors and walls sharp when viewed at an angle."),
        slider("sharpen", "Sharpening", 0, 100, PCT, 100, "Adjusts how crisp edges and fine details appear after upscaling or at "
            "100% render scale. Menus and nameplates are unaffected."),
        slider("picture_brightness", "Brightness", -100, 100, "%+.0f%%", 100, "Makes the world brighter or darker. Black and white stay as they are. Menus, chat and nameplates are unaffected."),
        slider("picture_contrast", "Contrast", -100, 100, "%+.0f%%", 100, "Raises or lowers the difference between light and dark. High values make dark places darker. "
            "Menus, chat and nameplates are unaffected."),
        slider("picture_dark", "Dark Areas", -100, 100, "%+.0f%%", 100, "Brightens or darkens only the dark parts of the world, such as caves and shade, "
            "and leaves the rest as it is. Menus, chat and nameplates are unaffected."),
        slider("picture_color", "Color", -100, 100, "%+.0f%%", 100, "Makes colors richer or paler. Dull colors gain more than colors that are already vivid; "
            "-100% is black and white. Menus, chat and nameplates are unaffected."),
        slider("picture_warmth", "Warmth", -100, 100, "%+.0f%%", 100, "Makes colors warmer (more orange) or cooler (more blue). Black and white stay as they are. "
            "Menus, chat and nameplates are unaffected."),
        // (any lighting, Off and XIris Graphics off too: it gives back Windower's and Ashita's ambient light, which our drawing
        // of the world leaves out)
        toggle("ambient", "Ambient Light", "Gives everything at least a set amount of even light, day and night, indoors and out, "
            "so dark places stay visible. Use it in place of Windower's or Ashita's ambient light, which have no effect with XIris. "
            "Works with every lighting mode. /xiris ambient switches it on or off."),
        slider("ambient_level", "Ambient Intensity", 0, 100, PCT, 100, "Sets the least light anything receives. Higher values brighten "
            "dark places more but make lighting flatter; 100% lights everything fully and evenly.").off(!c.on("ambient")),
        slider("draw_distance", "Draw Distance", 0, 2000, "%.0f", 1, "Extends how far away scenery is drawn. Higher values "
            "reveal more of the zone but can reduce performance. Values from 0 to 100 retain the game's original "
            "draw distance; this setting cannot shorten it. Adjust distant fog and lighting on their respective "
            "pages."),
        toggle("draw_fog", "Distant Fog", "Preserves the original fog nearby when extending draw distance, while fading distant "
            "scenery into the fog. Turn off for clearer distant views and less nearby haze.").off(c.num("draw_distance") == 0).needs(f(tr("Requires %s"), tr("Draw Distance"))),
        toggle("draw_light", "Distant Lighting", "Extends shadows and global illumination across the visible scenery. When off, "
            "distant scenery loses these effects beyond roughly 350 game units, improving performance."),
    };
}

// The upscaler (the renderer's state_upscaler: the one in use) and its modes; mode 1 is DLSS's DLAA or FSR's Native AA
// (a modes row's `dlaa`: that mode's name).
struct Upscaler { bool fsr; const char *dlaa; bool blocked; };
Upscaler upscaler_of(const C &c) {
    const bool fsr = c.is("state_upscaler", "fsr");
    // (as the Lua's `fsr and a or b`: DLSS's availability also when FSR is in use but its own is not reported)
    return { fsr, fsr ? "Native AA" : "DLAA", c.is(fsr && c.has("state_fsr_available") ? "state_fsr_available" : "state_dlss_available", "no") };
}
std::vector<Row> dlss(const C &c) {
    const std::string s = c.str("state_dlss", "off");
    std::vector<Row> rows;
    const Upscaler u = upscaler_of(c);
    const double chosen = c.num("upscaler");
    rows.push_back(choice("upscaler", "Upscaler", { { 0, "Automatic" }, { 1, "NVIDIA DLSS" }, { 2, "AMD FSR" } }, "Choose the technology used for upscaling and anti-aliasing. "
        "Automatic uses NVIDIA DLSS on supported RTX GPUs, otherwise AMD FSR. FSR also works on non-AMD GPUs."));
    if (c.is("state_dlss_available", "no") && chosen != 2) rows.push_back(state(f(tr("DLSS unavailable: %s"), c.said("state_dlss_why").c_str())));
    if (c.is("state_fsr_available", "no") && chosen != 1) rows.push_back(state(f(tr("FSR unavailable: %s"), c.said("state_fsr_why").c_str())));
    rows.push_back(row(Kind::Modes, "dlss", u.fsr ? "AMD FSR / Native AA" : "NVIDIA DLSS / DLAA",
        f(tr("%s smooths edges at your selected Render Scale without upscaling. Quality, Balanced and Performance use progressively lower internal resolutions to improve FPS. Menus and nameplates remain sharp."), tr(u.dlaa))
        + (c.vr ? "" : std::string(" ") + tr("Path Tracing requires DLSS or FSR. If upscaling is off, enabling Path Tracing selects Quality automatically.")))
        .off(u.blocked).dlaa(u.dlaa).first(c.pt && !c.vr ? 1 : 0).vr_why("In VR, use the upscaling setting on the VR page."));
    if (c.pt && !c.vr) rows.push_back(state("Path Tracing requires DLSS or FSR."));
    double mode;
    const std::string *drawn = c.get("state_dlss_mode");
    if (!c.vr && c.str("state_fallback", "") != "" && c.num("dlss") >= 2 && !(drawn && tonumber(*drawn, mode) && mode == c.num("dlss")))
        rows.push_back(state(f(tr("Using %s instead because rendering at the selected resolution failed (%s)."),
            tr(u.dlaa), c.said("state_fallback").c_str())));
    rows.push_back(state(s == "on" ? "Active."
        : s == "making" ? "Initializing. First-time setup may take a few seconds." : s == "stalled"
        ? "Temporarily paused. Rendering normally until upscaling recovers." : s == "failed"
        ? f(tr("Upscaling failed (code %s)."), c.str("state_dlss_code", "?").c_str()) : ""));
    if (s == "failed") {
        const char *key = c.vr ? "vr_dlss" : "dlss";
        const std::string value = tostring(c.num(key));
        rows.push_back(button(u.fsr ? "Retry FSR" : "Retry DLSS", "", [key, value](const Set &set, const Send &) { set(key, value); }));
    }
    const std::string fg = c.str("state_framegen", "off");
    const bool fsr_fg = c.is("state_framegen_by", "fsr");
    rows.push_back(choice("framegen", "Frame Generation", { { 0, "Off" }, { 1, "2x" }, { 2, "3x" }, { 3, "4x" } }, "Creates extra frames between game-rendered frames for "
        "smoother motion. NVIDIA requires an RTX 40 or newer (RTX 50 for 3x or 4x); AMD FSR supports 2x on any GPU. "
        "NVIDIA Reflex is enabled automatically. With Unlimited or Match Display, displayed FPS follows the refresh "
        "rate, or stays slightly below it with G-Sync; the game itself renders fewer frames.").off(c.is("state_framegen_available", "no")).vr_why("Unavailable in VR. Use Spacewarp on the VR page instead."));
    rows.push_back(choice("framegen_by", "Frame Generator", { { 0, "Automatic" }, { 1, "NVIDIA DLSS" }, { 2, "AMD FSR" } },"Choose NVIDIA DLSS or AMD FSR to generate extra frames. "
        "Automatic selects NVIDIA when supported, otherwise AMD.")
        .indent(1).vr_why("Unavailable in VR. Use Spacewarp on the VR page instead."));
    if (!c.vr) {
        rows.push_back(state(c.is("state_framegen_available", "no") ? f(tr("Frame Generation unavailable: %s"), c.said("state_framegen_why").c_str()) : ""));
        const double most = c.num("state_framegen_most"), asked = c.num("framegen");
        std::string line;
        if (c.on("framegen")) {
            if (fg == "on") line = f(tr(fsr_fg ? "Active (%sx, AMD FSR)." : "Active (%sx)."), tostring(c.num("state_framegen_made", 1) + 1).c_str())
                + (most > 0 && asked > most ? (fsr_fg ? std::string(tr(" AMD FSR supports 2x Frame Generation.")) : f(tr(" This GPU supports up to %sx Frame Generation."), tostring(most + 1).c_str())) : "")
                + (c.is("state_framegen_vrr", "0") ? std::string(tr(" G-Sync is unavailable. Frame Generation follows the display's refresh rate.")) : "");
            else if (fg == "making") line = "Initializing. First-time setup may take a few seconds.";
            else if (fg == "waiting") line = "Temporarily paused while the game is outside the world, a diagnostic view is active, or the image is changing.";
            else if (fg == "failed") line = f(tr("Frame Generation failed (code %s). Showing game-rendered frames instead."), c.str("state_framegen_code", "?").c_str());
        }
        rows.push_back(state(line));
    }
    return rows;
}

std::vector<Row> sun(const C &c) {
    const bool on = c.on("sun"), own = c.on("sun") && c.on("sun_own");
    const bool maps = c.maps();
    const std::string s = c.str("state_sun", "off");
    const double over = c.num("state_sun_overflow");
    return {
        state(s == "on" ? f(tr(maps ? "Shadow Maps active: %s shadow-casting objects (%s shapes)."
                                    : "Shadows active: %s shadow-casting objects (%s shapes)."),
                c.str("state_sun_casters", "?").c_str(), c.str("state_sun_shapes", "?").c_str())
            : s == "waiting" ? f(tr("Temporarily paused: %s"), c.said("state_sun_why", "").c_str())
            : s == "stopped" ? f(tr("Shadow rendering stopped: %s"), c.said("state_sun_why", "").c_str())
            : s == "unavailable" ? f(tr("Shadow rendering unavailable (helper error %s)."), c.str("state_sun_code", "?").c_str())
            : s == "starting" ? "Initializing." : ""),
        state(s == "on" ? f(tr("Includes %s trees, plants and fences%s"), c.str("state_sun_cutouts", "?").c_str(),
            over > 0 ? f(tr(", %lld distant objects excluded (limit reached)"), (long long)over).c_str() : "") : ""),
        toggle("sun_own", "Enhanced Sun & Moon Lighting", "Uses XIris's directional sunlight and moonlight with realistic "
            "shadows. When off, the original sunlight is used with XIris shadows. Required by many other lighting "
            "features.").indent(1).off(!on),
        state(c.is("state_sun_own", "unavailable") ? "Enhanced lighting unavailable. Using original sunlight; see xiris.log for details." : ""),
        // (with our own light on, Shadow Darkness sets the shade: the renderer holds the strength at 100 %)
        slider("sun_strength", "Shadow Strength", 0, 100, PCT, 100, "Controls how much original sunlight is blocked by shadows "
            "in Shadow Maps mode when Enhanced Sun & Moon Lighting is off. With enhanced lighting enabled, use "
            "Shadow Darkness instead.")
            .indent(2).off(!on || c.on("sun_own")),
        slider("rock_soft", "Terrain Shadow Smoothing", 0, 100, PCT, 100, "Smooths lighting transitions across rocks and uneven "
            "ground. Lower values reveal individual polygon faces; higher values create smoother shading.").indent(1).off(!own),
        slider("sun_tilt", "Sun & Moon Light Angle", 0, 45, "%.0f°", 1, "Tilts the direction of sunlight and moonlight southward, "
            "changing the angle of shadows without moving the visible sun or moon.")
            .indent(1).off(!own),
        slider("night", "Night Darkness", 0, 100, PCT, 100, "Adjusts how dark outdoor areas become at night while preserving "
            "lamp lighting.").indent(1).off(!own),
        toggle("sun_soft", "Soft Shadows", "Makes shadows soften farther from the objects casting them, rather than retaining hard edges.").indent(1).off(!own),
        slider("sun_size", "Sun & Moon Shadow Softness", 0.1, 2, "%.2f°", 1, "Controls the apparent size of the sun and moon as light "
            "sources. Higher values soften shadow edges; 0.53° is approximately their real-world apparent size.").indent(2).off(!own || !c.on("sun_soft")),
        slider("material_maps", "Material Detail (Trial)", 0, 125, PCT, 100, "Adds surface detail from a compatible material pack "
            "so textures respond more naturally to lighting and reflections. By default, place the pack in the "
            "materials folder beside d3d8.dll.")
            .indent(1).off(!own),
        state(c.num("material_maps") > 0 && c.has("state_materials") && !c.is("state_materials", "off")
            ? f(tr("Material maps: %s"), materials_said(c.str("state_materials", "")).c_str()) : ""),
    };
}

// What XIris takes the zone's light to be (look_helper's state_zone_*): the game's own marker, or judged by the light
// where the marker was not found, and how far a weather blend between sunlight and a cave's light has come.
std::string zone_line(const C &c) {
    if (!c.on("sun") || !c.on("sun_own") || !c.has("state_zone_kind")) return "";
    const std::string kind = c.str("state_zone_kind", ""), done = c.str("state_zone_change", "0");
    const bool game = c.is("state_zone_by", "game");
    if (kind == "to_cave") return f(tr("Transitioning to sheltered lighting (%s%% complete)."), done.c_str());
    if (kind == "to_outdoors") return f(tr("Transitioning to outdoor lighting (%s%% complete)."), done.c_str());
    if (kind == "open_fixed") return "Al'Taieu: fixed outdoor lighting.";
    if (kind == "cave") return game ? "Zone lighting: cave (game-defined)."
                                    : "Zone lighting: cave (detected by XIris).";
    return game ? "Zone lighting: outdoors (game-defined)."
                : "Zone lighting: outdoors (detected by XIris).";
}

std::vector<Row> bounce(const C &c) {
    const bool b = !c.on("sun_bounce");
    const char *probes = "In Path Tracing, affects indirect lighting beyond the number of Light Bounces selected.";
    const std::string s = c.str("state_bounce", "off");
    return {
        toggle("sun_bounce", "Global Illumination (GI)", "Simulates light bouncing off surfaces and reaching nearby shaded "
            "areas, creating more natural lighting indoors and outdoors."),
        state(c.on("sun_bounce") && s != "on" && s != "off" ? f(tr("Global Illumination: %s"), tr(s.c_str())) : ""),
        slider("bounce_strength", "GI Intensity", 0, 300, PCT, 100, "Adjusts the brightness of indirect lighting. Higher values "
            "brighten areas that receive bounced light.").indent(1).off(b),
        slider("bounce_sky", "Skylight Intensity", 0, 300, PCT, 100, "Adjusts the amount of light received from the open sky. "
            "100% produces approximately the game's original brightness on open ground.").indent(1).off(b),
        slider("bounce_back", "Secondary Bounces", 0, 100, PCT, 100, "Controls how much indirect light continues to spread after "
            "its first bounce. Higher values brighten deep shade and enclosed spaces; in Path Tracing this affects "
            "light beyond the last traced bounce.").indent(1).off(b).part(probes),
        slider("bounce_colour", "Color Bleeding", 0, 100, PCT, 100, "Controls how much bounced light picks up the color of "
            "nearby surfaces.").indent(1).off(b),
        slider("bounce_lamp_strength", "Indirect Lamp Lighting", 0, 300, PCT, 100, "Adjusts how much light from nearby lamps bounces "
            "onto surrounding surfaces.").indent(1).off(b)
            .part("In Path Tracing, affects indirect lamp lighting on vegetation, in reflections and beyond the last traced "
                "bounce. Lamp Intensity controls directly traced lamp light."),
        state(c.on("sun_bounce") && c.num("bounce_lamp_strength") > 0 && s == "on"
            ? f(tr("%lld nearby lamps contribute to indirect lighting."), (long long)c.num("state_bounce_lamps")) : ""),
        slider("min_light", "Minimum Brightness", 0, 300, PCT, 100, "Adds a minimum level of ambient light to prevent caves, "
            "rooms and other shaded areas from becoming too dark. Does not change direct sunlight or lamp lighting.").indent(1).off(b),
        // (any card: without GI it sets how much of the game's light cave zones keep)
        slider("cave_light", "Cave Brightness", 0, 200, PCT, 100, "Adjusts brightness in caves and areas sheltered from the sky. Without GI, it adjusts original ambient lighting in "
            "cave zones.").indent(1).off(!c.on("sun") || !c.on("sun_own"))
            .any_card(),
        state(zone_line(c)),
        slider("glow_light", "Avatar & Monster Glow", 0, 100, PCT, 100, "Controls how much of the original glow is retained on "
            "avatars, certain trusts and monsters. At 0%, these creatures receive normal XIris lighting; other "
            "characters are unaffected."),
    };
}

std::vector<Row> shade(const C &c) {
    const bool ao = !c.on("ao");
    return {
        slider("sun_darkness", "Shadow Darkness", -100, 100, "%+.0f%%", 100, "Adjusts the darkness of shadows and shaded "
            "surfaces. Positive values darken them; negative values brighten them."),
        slider("sun_characters_shade", "Character Shadow Darkness", 0, 100, "%.0f%%", 100, "Controls how dark players, NPCs and monsters appear in "
            "shade. Around 50% brings their shadow brightness closer to that of the surrounding ground.").why("Unavailable in Path Tracing, which handles character lighting directly."),
        slider("paint_shade", "Original Surface Shading", 0, 100, PCT, 100, "Controls how much of the game's painted-in shadows remain. "
            "Lower values remove more of this shading so XIris's lighting can define the shadows instead."),
        heading("Ambient Occlusion"),
        toggle("ao", "Ambient Occlusion (AO)", "Adds natural contact shading in corners, creases and where objects meet. Direct "
            "sunlight and lamp light are unaffected.").rays(),
        slider("ao_strength", "AO Intensity", 0, 100, PCT, 100, "Controls how dark contact shadows appear in corners, creases and areas where objects meet.")
            .indent(1).off(ao).rays(),
        slider("ao_radius", "AO Radius", 0.25, 4, "%.2f", 1, "Controls how far contact shading extends. Smaller values emphasize "
            "fine creases; larger values create broader shading.").indent(1).off(ao).rays(),
    };
}

std::vector<Row> lamps(const C &c) {
    const bool off = !c.on("lamps_own"), fx_off = off || !c.on("effect_light");
    return {
        toggle("lamps_own", "Ray-Traced Lamps", "Adds realistic lighting and shadows to environmental lights such as lanterns "
            "and torches. When off, the original game lamp lighting is used, including light that passes through "
            "walls."),
        toggle("lamps_body", "Illuminated Lanterns", "Makes lantern glass glow evenly from within, including surfaces facing away from the light.").indent(1).off(off),
        toggle("lamps_crystals", "Crystal Lighting", "Allows glowing crystals, Home Points, Waypoints and similar objects to "
            "illuminate nearby surfaces in their own colors.").indent(1).off(off),
        toggle("lamps_all", "All Lamps in View", "Allows up to 512 lamps within range to illuminate the scene instead of the "
            "nearest 32. Useful in areas with many lights, but may reduce performance.").indent(1).off(off),
        slider("lamp_strength", "Lamp Intensity", 0, 300, PCT, 100, "Adjusts the brightness of environmental lights. 100% uses "
            "the original strength, or XIris's assigned strength for most lamps when Realistic Light Sources is "
            "enabled.").indent(1).off(off),
        slider("lamp_reach", "Lamp Range", 100, 400, PCT, 100, "Controls how far environmental lights reach. Higher values "
            "extend their illumination beyond the game's original range.").indent(1).off(off),
        slider("lamp_size", "Lamp Shadow Softness", 0, 1, "%.2f", 1, "Controls shadow softness by changing the effective size of "
            "environmental lights. 0 creates hard-edged lamp shadows, but crystals retain their own softness.").indent(1).off(off),
        slider("lamps_far", "Lamp Draw Distance", 100, 500, PCT, 100, "Controls how far away visible lamps, flames, glows and "
            "crystals are drawn.").any_card(),
        // Effect Lighting: its switch here, the rest in its own window (the "effect_lights" layout; panel.cpp's effects_window).
        toggle("effect_light", "Effect Lighting", "Allows spells, abilities, weapon glows and other effects to cast light and shadows on their surroundings.").indent(1).off(off),
        slider("spell_light", "Spells", 0, 300, PCT, 100, "Adjusts the brightness of light produced by spell effects.").off(fx_off),
        slider("ability_light", "Job Abilities", 0, 300, PCT, 100, "Adjusts the brightness of light produced by job ability "
            "effects, including Dancer and Rune Fencer abilities.")
            .off(fx_off),
        slider("skill_light", "Weapon Skills", 0, 300, PCT, 100, "Adjusts light from weapon skills and abilities the game "
            "handles as weapon skills, such as Jump, Steal and Shield Bash.").off(fx_off),
        slider("monster_light", "Monster Moves", 0, 300, PCT, 100, "Adjusts the brightness of light produced by monster abilities.").off(fx_off),
        slider("pet_light", "Pets, Summons & Trusts", 0, 300, PCT, 100, "Adjusts light from pet and avatar abilities, as well as "
            "pet, avatar and trust arrival effects.").off(fx_off),
        slider("item_light", "Items", 0, 300, PCT, 100, "Adjusts the brightness of light produced when using items with visual effects.").off(fx_off),
        slider("craft_light", "Crafting", 0, 300, PCT, 100, "Adjusts the brightness of light produced by crafting animations, "
            "including successful and failed syntheses.").off(fx_off),
        slider("weapon_light", "Weapon Glows", 0, 300, PCT, 100, "Adjusts the light cast onto nearby surfaces by glowing level "
            "119 Relic, Mythic and Empyrean weapons.").off(fx_off),
        slider("emote_light", "Job Emotes", 0, 300, PCT, 100, "Adjusts the light cast by job emote auras onto nearby surfaces.").off(fx_off),
        toggle("effect_mine", "Your Effects", "Allows your own effects to illuminate the surrounding area.").off(fx_off),
        toggle("effect_players", "Other Players' Effects", "Allows other players' effects to illuminate the surrounding area.").off(fx_off),
        toggle("effect_others", "Monsters' & NPCs' Effects", "Allows monsters' and NPCs' effects to illuminate the surrounding area, regardless of their target.").off(fx_off),
        slider("spell_reach", "Effect Light Range", 3, 15, "%.1f", 1, "Controls how far light from spells and other effects reaches, in game units.").off(fx_off),
        choice("spell_most", "Maximum Effect Lights", { { 64, "64" }, { 128, "128" }, { 256, "256" }, { 512, "512" } },
            "Limits the number of simultaneous effect lights. Lower values can improve performance in crowded battles; the farthest lights are removed first.").off(fx_off),
        slider("halos", "Light Halos", 0, 100, PCT, 100, "Adjusts the soft glow surrounding environmental lights, particularly when ground mist is present.").indent(1).off(off),
    };
}

std::vector<Row> traced(const C &c) {
    const bool off = !c.on("traced"), shine = c.num("traced_shine") > 0;
    // (reflections run with ray tracing too, there on bounce light: look_helper.inl's look_rt_mirrors)
    const bool rays = c.mode == 2, mirrors_off = rays ? !c.on("sun_bounce") : off;
    const Upscaler u = upscaler_of(c);
    return {
        choice("traced_bounces", "Light Bounces", { { 1, "1 Bounce (Least Noise)" }, { 2, "Up to 2 Bounces" }, { 3, "Up to 3 Bounces" } },
            "Sets the most light bounces Path Tracing calculates directly. Higher values improve indirect lighting detail "
                "but may reduce performance and increase visual noise.")
            .indent(1).off(off),
        slider("traced_bodies", "Character Brightness", 50, 300, PCT, 100, "Adjusts overall character brightness in Path "
            "Tracing. 100% matches their brightness without Path Tracing.").indent(1).off(off),
        choice("traced_lamps", "Lamp Sampling", { { 0, "Every Lamp in Range" }, { 1, "1 per Pixel" },
            { 2, "2 per Pixel" } }, "Limits how many lamps Path Tracing evaluates per pixel. Sampling fewer lights reduces the "
                "performance cost in areas with many lamps; evaluating every lamp is more demanding.").indent(1).off(off),
        choice("traced_preset", "Ray Reconstruction Model", { { 0, "NVIDIA Default" }, { 1, "Preset D" }, { 2, "Preset E" },
            { 3, "Preset F" } }, "Selects the NVIDIA Ray Reconstruction model used to reduce noise in path-traced lighting. "
                "Requires DLSS; switching models may take a moment.")
            .indent(1).off(off || u.fsr),
        toggle("traced_regen", "AMD Ray Regeneration", "Uses AMD's noise reduction technology instead of XIris's built-in filter "
            "with FSR. Requires a supported Radeon RX 9000-series or newer GPU and Windows 11; currently untested on "
            "that hardware.").indent(1).off(off || !u.fsr),
        state(c.on("traced") && u.fsr && c.on("traced_regen") && c.is("state_regen", "unavailable")
            ? "AMD Ray Regeneration is unavailable. Using XIris's built-in noise reduction." : ""),
        slider("traced_shine", "Reflection Strength", 0, 100, PCT, 100, "Adjusts how strongly scenery and characters reflect "
            "their surroundings. Polished surfaces reflect more than wood, soil or cloth.").indent(1).off(mirrors_off),
        slider("traced_rough", "Surface Roughness", 5, 100, PCT, 100, "Controls how sharp or blurred surface reflections appear. "
            "Lower values produce mirror-like reflections; higher values make surfaces more matte. Some polished "
            "surfaces remain sharp at any value.")
            .indent(2).off(mirrors_off || !shine),
        slider("traced_water", "Water Reflections", 0, 100, PCT, 100, "Adjusts reflection strength on water. Enhanced Water "
            "Rendering extends reflections to water that otherwise does not reflect, including in some zones.").indent(1).off(mirrors_off),
    };
}

// The air (shafts, mist, streaks) is the helper's sun pass: it needs the sun's switch, not our own light. The rest is
// any card's.
// The Experimental tab: trials, off at first, beside what they would replace.
std::vector<Row> experimental(const C &c) {
    const bool nr_no = c.is("state_dlss5_available", "no"), nr_off = nr_no || !c.on("dlss5");   // DLSS 5 cannot run here; its dials greyed
    const bool nr_mix_off = nr_off || !c.on("dlss5_mix");   // XIris's own mixing off: its tools greyed (they do nothing)
    return {
        toggle("lamps_flames", "Realistic Light Sources (Trial)", "Places lights at visible flames, adds light to lamps that the game "
            "leaves unlit, and adjusts brightness and range based on the type and size of each light source.").off(!c.on("lamps_own")).needs(f(tr("Requires %s"), tr("Ray-Traced Lamps"))).rays(),
        toggle("water", "Enhanced Water Rendering (Trial)", "Preserves the game's painted water when Original Surface Shading is reduced and "
            "extends reflection coverage, including open seas. Reflections require Water Reflections above 0%.").rays(),
        toggle("sky_living", "Living Sky (Trial)", "Enhances the original sky with richer colors, sunrise and sunset glows, and "
            "cooler moonlit nights while retaining the original moon, stars and weather character. Also adjusts "
            "sunlight and moonlight colors; disabling Living Sky or XIris lighting restores the original sky.").any_card(),
        slider("sky_colour", "Sky Color", 0, 200, PCT, 100, "Adjusts the richness of the sky's colors.").off(!c.on("sky_living")).any_card(),
        slider("sky_glow", "Sunset Glow", 0, 200, PCT, 100, "Adjusts the glow around the sun and moon, illuminated clouds and "
            "the twilight horizon.").off(!c.on("sky_living")).any_card(),
        slider("sky_sunlight", "Sunlight Color", 0, 200, PCT, 100, "Controls how warm sunlight becomes near sunrise and sunset "
            "and how cool moonlight appears.").off(!c.on("sky_living")).any_card(),
        slider("sky_tint", "Sky Tint", 0, 100, PCT, 100, "Allows sky colors to tint indirect skylight and moonlight without "
            "changing their brightness. Requires Ray Tracing or Path Tracing.")
            .off(!c.on("sky_living")).any_card(),
        // DLSS 5: any lighting, any upscaler; NVIDIA's file for it is the player's own to add (look_helper.inl's dlss5_why).
        toggle("dlss5", "DLSS 5 (Trial)", "Uses NVIDIA's neural rendering to change lighting and surface detail. Requires an RTX "
            "50 GPU and a separately obtained nvngx_dlssnr.dll in the xiris folder, followed by a game restart. "
            "Reduces FPS and uses about 1 GB of additional VRAM.")
            .off(nr_no).vr_why("Unavailable in VR.").any_card(),
        state(nr_no ? f(tr("DLSS 5 unavailable: %s"), c.said("state_dlss5_why").c_str())
            : !c.on("dlss5") ? "" : c.is("state_dlss5", "on") ? "Active." : c.is("state_dlss5", "making") ? "Initializing. First-time setup may take a few seconds."
            : c.is("state_dlss5", "stalled") ? "Temporarily paused. Showing normal rendering until DLSS 5 recovers." : ""),
        choice("dlss5_preset", "DLSS 5 Preset", { { 5, "Full" }, { 4, "NVIDIA's Own" }, { 1, "Faithful" }, { 2, "Balanced" }, { 3, "Strong" } }, "Full uses NVIDIA's model at 100% Light and Color and "
            "Detail; NVIDIA's Own uses its subtler 30% and 70% settings. Faithful, Balanced and Strong use Custom "
            "Blending, from preserving XIris's lighting to allowing stronger changes. Custom indicates a "
            "preset-controlled setting was changed.")
            .none("Custom").off(nr_off).vr_why("Unavailable in VR.").any_card(),
        choice("dlss5_model", "DLSS 5 Model", { { 0, "NVIDIA Default" }, { 1, "Model A" }, { 2, "Model B" }, { 3, "Model C" }, { 4, "Model D" } }, "Selects the NVIDIA model used to enhance the image. NVIDIA "
            "Default uses the installed DLL's preferred model; unavailable selections fall back to that default. "
            "Switching may take a moment.")
            .off(nr_off).vr_why("Unavailable in VR.").any_card(),
        choice("dlss5_size", "DLSS 5 Quality", { { 0, "Full" }, { 1, "High" }, { 2, "Balanced" }, { 3, "Performance" } }, "Controls the resolution at which DLSS 5 operates. Lower "
            "quality improves performance but softens the detail added by DLSS 5; XIris's original image remains "
            "sharp.")
            .off(nr_off).vr_why("Unavailable in VR.").any_card(),
        choice("dlss5_look", "DLSS 5 Look", { { 0, "Default" }, { 1, "Natural" }, { 2, "Cinematic" } }, "Selects NVIDIA's visual style. Try Default, Natural or "
            "Cinematic to see which appearance you prefer.").off(nr_off).vr_why("Unavailable in VR.").any_card(),
        choice("dlss5_passes", "DLSS 5 Passes", { { 1, "1 Pass" }, { 2, "2 Passes" }, { 3, "3 Passes" }, { 4, "4 Passes" } }, "Runs DLSS 5 repeatedly for a stronger effect. Each "
            "additional pass adds significant GPU time and about 1 GB of VRAM, and may darken the image or distort "
            "faces. One pass is recommended.")
            .off(nr_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_amount", "DLSS 5 Amount", 0, 800, PCT, 100, "Controls the overall strength of DLSS 5. Values above 100% exaggerate the changes and may "
            "amplify artifacts.")
            .off(nr_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_tone", "DLSS 5 Light and Color", 0, 300, PCT, 100, "Controls how strongly the model changes brightness and "
            "color. Values above 100% exceed NVIDIA's normal range and may introduce "
            "artifacts.").off(nr_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_detail", "DLSS 5 Detail", 0, 150, PCT, 100, "Controls how much fine shading and surface detail the model "
            "adds. Values above 100% exceed NVIDIA's normal range and may introduce artifacts.")
            .off(nr_off).vr_why("Unavailable in VR.").any_card(),
        toggle("dlss5_automask", "NVIDIA Skin Mask", "Lets DLSS 5 identify faces and skin so their detail can be adjusted "
            "separately. When off, skin uses the general Detail setting.").off(nr_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_skin", "DLSS 5 Faces and Skin", 0, 400, PCT, 100, "Adjusts the added detail on faces and skin. Higher "
            "values can make the game's painted faces look rougher or darker.").off(nr_off || !c.on("dlss5_automask")).vr_why("Unavailable in VR.").any_card(),
        toggle("dlss5_mix", "Custom Blending", "Allows XIris to blend DLSS 5's changes with its own rendering and control which "
            "changes are retained. When off, the blending controls have no effect.").off(nr_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_keep", "Preserve XIris Lighting", 0, 100, PCT, 100, "Controls how much of XIris's original lighting and "
            "shadows are preserved while retaining DLSS 5's fine detail. 0% uses DLSS 5's lighting.").off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_colors", "DLSS 5 Color Strength", 0, 100, PCT, 100, "Controls how much of DLSS 5's color changes are applied. 0% "
            "preserves XIris's colors while retaining DLSS 5's brightness changes.").off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_brighten", "Max Brightening", 0, 100, PCT, 100, "Limits how much DLSS 5 can brighten any area. 100% removes the limit.").off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_darken", "Max Darkening", 0, 100, PCT, 100, "Limits how much DLSS 5 can darken any area. 100% removes the limit.").off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_characters", "DLSS 5 on Characters", 0, 100, PCT, 100, "Controls how strongly DLSS 5 affects characters.")
            .off(nr_mix_off || !c.on("sun")).needs(nr_mix_off ? "" : "Requires XIris lighting. Select a lighting mode in the top bar.").vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_effects", "DLSS 5 on Spells and Effects", 0, 100, PCT, 100, "Controls how strongly DLSS 5 affects spells, glows and particles.")
            .off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        slider("dlss5_sky", "DLSS 5 on the Sky", 0, 100, PCT, 100, "Controls how strongly DLSS 5 affects the sky. Lower values "
            "preserve more of the original appearance.").off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        toggle("dlss5_lights", "Preserve Bright Lights", "Preserves the original XIris appearance of flames, glows and the bright centers of spells.").off(nr_mix_off).vr_why("Unavailable in VR.").any_card(),
        toggle("dlss5_compare", "Split-Screen Comparison", "Shows the left half of the image without DLSS 5 for direct "
            "comparison. This setting is not saved.").off(nr_off).check().vr_why("Unavailable in VR.").any_card(),
        // HDR: any card, any lighting, and with XIris graphics off too (rows() greys none of it for those).
        toggle("hdr", "HDR (Trial)", "Enables high dynamic range on HDR displays, allowing bright highlights to stand out while "
            "menus and chat stay comfortable to read. Requires HDR to be enabled in Windows.").any_card(),
        state(c.is("state_hdr", "sdr screen") ? "HDR is disabled in Windows for this display. Using SDR instead."
            : c.is("state_hdr", "failed") ? "HDR could not be enabled on this display. Using SDR instead." : ""),
        choice("hdr_white", "Paper White (Brightness)", { { 0, "Use Windows Setting" }, { 100, "100 nits" }, { 150, "150 nits" },
            { 200, "200 nits" }, { 250, "250 nits" }, { 300, "300 nits" }, { 400, "400 nits" } }, "Adjusts the brightness of normal white surfaces, menus and "
                "chat in HDR. Use Windows Setting uses the system's SDR content brightness setting, read at game "
                "startup or when changing displays.").indent(1).off(!c.on("hdr")).any_card(),
        choice("hdr_peak", "Peak Brightness", { { 0, "Use Display Default" }, { 400, "400 nits" }, { 600, "600 nits" }, { 800, "800 nits" },
            { 1000, "1000 nits" }, { 1500, "1500 nits" }, { 2000, "2000 nits" } }, "Sets the maximum brightness of HDR "
                "highlights in nits. Use Display Default uses the value reported by your display; use your display's "
                "calibrated peak if setting this manually.").indent(1).off(!c.on("hdr")).any_card(),
        slider("hdr_sun", "Sunlight Brightness", 100, 300, PCT, 100, "Adjusts the HDR brightness of surfaces lit by the sun or "
            "moon without changing shadows. Requires XIris lighting.").indent(1).off(!c.on("hdr")).any_card(),
        slider("hdr_sky", "Sky Brightness", 100, 300, PCT, 100, "Adjusts the sky's brightness in HDR. Requires XIris lighting.").indent(1).off(!c.on("hdr")).any_card(),
    };
}

std::vector<Row> effects(const C &c) {
    const bool sun = c.on("sun");
    return {
        slider("shaft_strength", "Volumetric Lighting", 0, 200, PCT, 100, "Adjusts visible shafts of sunlight and moonlight "
            "through trees, arches and openings. Unavailable in caves and fixed-light "
            "interiors.").off(!sun),
        slider("mist", "Ground Mist", 0, 100, PCT, 100, "Adds low-lying mist using the zone's original fog color.").off(!sun),
        slider("air_fog", "Weather-Based Fog", 0, 100, PCT, 100, "Controls how closely volumetric lighting and ground mist "
            "respond to the game's weather-related fog. At 0%, atmospheric density no longer varies with the game's "
            "fog.").off(!sun),
        slider("streaks", "God Rays", 0, 100, PCT, 100, "Adjusts the streaks of light around the sun when it is in front of the "
            "camera. This screen-space effect is separate from Volumetric Lighting.").off(!sun),
        heading("Cel Shading"),
        toggle("cel", "Cel Shading (Toon)", "Gives the game an illustrated look with outlines and flat shading. Menus and nameplates are unaffected.").vr_why(CEL_VR).any_card(),
        slider("cel_outline", "Outline Strength", 0, 100, PCT, 100, "Controls how dark and prominent outlines appear around "
            "characters and scenery.").vr_why(CEL_VR).off(!c.on("cel")).any_card(),
        slider("cel_width", "Outline Width", 0.5, 4, "%.1f", 1, "Adjusts outline thickness, scaled to the window resolution for "
            "a consistent appearance. Distant scenery and fine surface details use thinner lines.").vr_why(CEL_VR).off(!c.on("cel") || !c.on("cel_outline")).any_card(),
        slider("cel_detail", "Detail Lines", 0, 100, PCT, 100, "Adds outlines to smaller surface details such as ledges, armor "
            "plates and doorframes. At 0%, only outer shapes are outlined.")
            .vr_why(CEL_VR).off(!c.on("cel") || !c.on("cel_outline")).any_card(),
        slider("cel_fade", "Outline Fade Distance", 0, 200, "%.0f", 1, "Controls how far away outlines begin to fade. Lower values fade "
            "distant outlines sooner; 200 disables distance fading.")
            .vr_why(CEL_VR).off(!c.on("cel") || !c.on("cel_outline")).any_card(),
        slider("cel_shade", "Flat Shading", 0, 100, PCT, 100, "Adjusts the strength of the illustrated, stepped lighting effect. Textures and sky are unaffected.").vr_why(CEL_VR).off(!c.on("cel")).any_card(),
        slider("cel_tones", "Shading Tones", 2, 8, "%.0f", 1, "Sets the number of distinct lighting shades. Fewer tones create a "
            "bolder illustrated look; more tones look closer to normal shading.").vr_why(CEL_VR).off(!c.on("cel") || !c.on("cel_shade")).any_card(),
    };
}

// Every check view the renderer has (its `view` words), one at a time, in groups: a fourth field starts a group.
const std::vector<Item> VIEWS = { { 0, "Normal", "off" },
    { 5, "Shadow Check", "sun", "Sun & Moon" }, { 6, "Sun & Moon Only", "sunonly" }, { 7, "Without Sun & Moon", "nosun" },
    { 8, "GI Only", "bounce", "Global Illumination" }, { 9, "GI Light Probes", "meters" }, { 10, "Probe's-Eye View", "rays" },
    { 11, "Where No Sky Is Seen", "closed" }, { 12, "Path-Traced Reference", "truth" },
    { 1, "Motion Vectors", "motion", "Motion & Depth" }, { 2, "Motion Error", "error" }, { 4, "Moving Objects", "kind" },
    { 3, "Depth", "depth" }, { 13, "Generated Frames Only", "between", "Frame Generation" } };
// What each view shows, by its colors: the line under the list while it is chosen. From view 1.
const std::vector<const char *> VIEW_KEYS = {
    "Motion Vectors: color shows movement direction; brightness shows speed (full intensity at 24 pixels per frame). Gray means no movement.",
    "Motion Error: red highlights pixels whose previous-frame position does not match their motion, which can cause smearing or ghosting.",
    "Depth: white is near, black is far, and dark blue is sky.",
    "Moving Objects: gray = camera motion only; orange = characters; cyan = moving scenery; green = wind.",
    "Shadow Check: green = lit, red = shadow (lighter shades indicate partial coverage). For surfaces facing away from the "
        "light: yellow = unobstructed, orange = blocked within 2 units, magenta = blocked at 2–20 units, purple = "
        "blocked farther away. Cyan/dark blue = lit/shaded trees, fences and characters; gray-violet = XIris scenery "
        "without sunlight contribution; dimmed image = pixels skipped by the sun pass.",
    "Sun & Moon Only: shows direct sunlight or moonlight. Black areas receive neither.",
    "Without Sun & Moon: shows lighting without direct sunlight or moonlight, including GI, lamps and skylight.",
    "GI Only: shows indirect lighting from light probes on a neutral white surface.",
    "GI Light Probes: each dot displays the light stored in a probe; dark red indicates no stored light.",
    "Probe's-Eye View: shows the surfaces sampled by GI probes in their diffuse colors and lighting. Violet indicates back-facing surfaces.",
    "Where No Sky Is Seen: violet indicates areas treated as sheltered from the sky; a stronger tint means more enclosed. Cave "
        "Brightness controls the original ambient light in these areas.",
    "Path-Traced Reference: shows a per-pixel path-traced reference image. Hold the camera still to reduce noise over time.",
    "Generated Frames Only: shows only the intermediate frames created by Frame Generation.",
};
std::vector<Row> checks(const C &c) {
    const std::string on = c.str("check_on", ""), off = c.str("check_off", "");
    // (what Turn All Diagnostics Off puts back, from the values as they are now)
    std::vector<const char *> to_off;
    for (const char *k : { "lamps_balls", "lamps_heat", "material_check", "sun_stage", "sun_run" }) if (c.on(k)) to_off.push_back(k);
    R view = row(Kind::View, "view", "Lighting View", "Displays a diagnostic view of part of the rendering process. Only one "
        "lighting, Path Tracing or AO view can be active at a time. Path Tracing pauses during these views except GI "
        "Only.");
    view.items = VIEWS;
    if (c.is("state_rt", "no") || c.maps())   // (the sun's views need the sun; GI's views and the path-traced reference need rays)
        view.items.erase(std::remove_if(view.items.begin(), view.items.end(), [&](const Item &i) {
            return i.value >= (c.is("state_rt", "no") ? 5 : 8) && i.value <= 12; }),
                         view.items.end());
    for (Item &it : view.items) {
        it.label = trs(it.label);
        if (!it.group.empty()) it.group = trs(it.group);
    }
    const char *shows = at(VIEW_KEYS, 1, c.num("view"));
    const std::string *stage = c.get("state_sun_stage");
    return {
        state("Diagnostic views temporarily enable the features they need without changing saved settings. They return to normal when disabled or the game restarts."),
        state(c.is("state_timing", "on") && c.has("state_smooth")
            ? f(tr("Frame-rate-independent timing: %s game routines adjusted."), c.str("state_smooth", "").c_str()) : ""),
        state(on != "" ? f(tr("Temporarily enabled: %s"), names_said(on).c_str()) : ""),
        state(off != "" ? f(tr("Temporarily disabled: %s"), names_said(off).c_str()) : ""),
        button("Turn All Diagnostics Off", "Restores normal rendering and disables diagnostic views, overlays and time-of-day "
            "overrides on this page. DLSS 5's split-screen comparison is unaffected.", [to_off](const Set &set, const Send &send) {
            send("view off");   // (the Path Tracing View and AO Only with it: one view at a time)
            for (const char *k : to_off) set(k, "0");
        }).any_card(),
        view.check().any_card().vr_note("Path-Traced Reference, Motion Error and Generated Frames Only are unavailable in VR."),
        state(shows ? shows : ""),
        choice("traced_view", "Path Tracing View", { { 0, "Normal Picture" }, { 1, "Direct Light" }, { 2, "Indirect Light" },
            { 3, "Minimum Brightness Share" }, { 4, "Probe Light per Pixel" }, { 5, "Albedo (Surface Color)" },
            { 6, "Surface Normals" } }, "Displays an individual component of path-traced lighting. Temporarily enables Path "
                "Tracing and its required features while active.").check().rays(),
        state(c.num("traced_view") == 6 ? "Surface Normals: color shows which direction each surface faces. Purple = floors; "
            "light green = ceilings; pink, teal, light blue and olive = wall directions." : ""),
        toggle("ao_view", "AO Only", "Displays only ambient occlusion on a white background. Path Tracing is temporarily disabled while this view is active.").check().rays(),
        toggle("lamps_balls", "Show Light Sources", "Displays nearby light sources, including lamps, spells, abilities and "
            "glowing weapons, as colored spheres visible through walls. Dark outlines mark original lights, white "
            "marks relocated lights and green marks added lights.")
            .check().rays(),
        toggle("lamps_heat", "Lights Only", "Visualizes the reach and intensity of XIris light sources without wall occlusion. "
            "Blue is weakest, red strongest and gray indicates no light; nearby lights are labeled with their type, "
            "range and strength.").check().rays(),
        toggle("material_check", "Material Map Coverage", "Shows material assignments and material-pack coverage. With "
            "Reflection Strength above 0%, colors identify materials and bright green marks active pack "
            "maps. Otherwise, green marks textures with pack maps and red marks textures without them.").check(),
        state(c.on("material_check") ? "Material view: gray = unassigned; blue-gray = stone; brown = wood; cyan = metal; gold = "
            "sand; dark brown = soil; white = snow; purple = fabric; beige = paper; green = plants; light blue = "
            "ice; terracotta = ceramic; deep blue = water. Bright green = active material-pack maps. Pack-only view: "
            "green = maps available; red = maps missing." : ""),
        heading("Time of Day"),
        toggle("sun_stage", "Set Time of Day", "Freezes the visual time of day at the selected hour, including "
            "lighting, fog, sky and lamps. The actual game clock and NPC schedules are unaffected.").check().any_card(),
        slider("sun_hour", "Time of Day", 0, 24, "%.2f h", 1, "Selects the hour for a fixed or accelerated day using a 24-hour clock. For example, 18.5 is 6:30 PM.").indent(1).off(!(c.on("sun_stage") || c.on("sun_run"))).check().any_card(),
        toggle("sun_run", "Accelerate Day Cycle", "Cycles through a full visual day at the selected speed, starting from the chosen "
            "hour. Useful for testing or recording; does not change the actual game clock.").check().any_card(),
        slider("sun_day_minutes", "Day Length", 0.25, 10, "%.2f min", 1, "Sets how many real-world minutes a full "
            "accelerated visual day takes. FFXI's normal day lasts 57.6 minutes.")
            .indent(1).off(!c.on("sun_run")).check().any_card(),
        state(stage && stage->compare(0, 11, "unavailable") == 0 ? f(tr("Unavailable %s"), stage->substr(std::min<size_t>(12, stage->size())).c_str()) : ""),
    };
}

// The headset: its picture (the look's settings) and its own placement and camera (headset(): the renderer's VR settings).
// Greyed outside the headset.
std::vector<Row> vr(const C &c) {
    const Upscaler u = upscaler_of(c);
    return {
        heading("Image Quality"),
        row(Kind::Modes, "vr_dlss", c.is("state_upscaler", "fsr") ? "VR FSR / Native AA" : "VR DLSS / DLAA",
            "Sets the headset's upscaling or anti-aliasing mode independently of desktop rendering. Uses the upscaler selected on the Image Quality page.").off(u.blocked).dlaa(u.dlaa),
        slider("vr_edge", "Lens Edge Optimization", 0, 60, "%.0f°", 1, "Reduces lighting detail toward the outer edges of the "
            "headset's lenses to improve performance. The angle sets where optimization begins."),
        toggle("vr_spacewarp", "Spacewarp", "Updates each headset image to match your latest head position and fills in frames "
            "when the game falls behind, making head movement and in-game motion smoother."),
        toggle("vr_ahead", "Run One Frame Ahead", "Allows the game to prepare its next frame while the GPU finishes rendering "
            "the current one. Can improve FPS at the cost of one frame of additional latency."),
        slider("headset_scale", "VR Render Scale", 25, 150, PCT, 100, "Adjusts headset rendering resolution relative to "
            "SteamVR's recommended resolution. Requires restarting the headset program to apply.").headset(),
        button("Restart Headset Program", "Restarts XIris's headset program to apply VR Render Scale. The headset briefly goes "
            "black while the game continues running.", [](const Set &set, const Send &) { set("headset_restart", "1"); }).headset().indent(1),
        heading("Menu Panel"),
        slider("headset_ui_dist", "Menu Distance", 0.5, 5, "%.2f m", 1, "Adjusts how far in front of you the game menus appear in VR.")
            .headset().indent(1),
        slider("headset_ui_size", "Menu Size", 20, 140, "%.0f°", 1, "Adjusts how wide the menu panel appears in your field of view.")
            .headset().indent(1),
        slider("headset_ui_down", "Menu Vertical Offset", -60, 60, "%.0f°", 1, "Adjusts the menu panel's vertical position "
            "relative to straight ahead. Positive values move it down; negative values move it up.").headset().indent(1),
        slider("headset_menu_width", "Menu Resolution Width", 640, 7680, "%.0fpx", 1, "Sets the horizontal resolution of the "
            "game menus. Applies on the next game launch if supported by your launch profile.").headset().indent(1),
        slider("headset_menu_height", "Menu Resolution Height", 480, 4320, "%.0fpx", 1, "Sets the vertical resolution of the game menus. Applies on "
            "the next game launch if supported by your launch profile.")
            .headset().indent(1),
        heading("Names & Target"),
        slider("headset_labelscale", "Nameplate Size", 0.25, 3, "%.2f x", 1, "Adjusts the size of character nameplates in VR.").headset().indent(1),
        slider("headset_cursorscale", "Target Cursor Size", 0.25, 3, "%.2f x", 1, "Adjusts the size of the arrow above your target in VR.").headset().indent(1),
        heading("Camera & Comfort"),
        toggle("headset_level", "Keep Horizon Level", "Prevents the game's camera from tilting up or down, keeping the horizon level in VR.").headset(),
        toggle("headset_follow", "Camera Follows Head", "Turns the game's camera as you turn your head, allowing the game to "
            "draw scenery in the direction you're looking.").headset(),
        toggle("headset_zoom", "Zoom Moves You Closer", "Allows Page Up and Page Down to move you closer to your character. "
            "Zooming out remains limited by the game's camera.").headset(),
        button("Recenter View", "Sets your current facing direction as straight ahead. Also available with /xiris recenter.",
            [](const Set &set, const Send &) { set("headset_recenter", "1"); }).headset(),
    };
}

// Rows that need ray tracing: marked so, or on the tabs of light that needs rays (GI, lamps, path tracing), but for
// what works on any card.
bool needs_rays(const Row &r, const std::string &from) {
    return r.rays || ((from == "bounce" || from == "lamps" || from == "traced") && !r.any_card);
}

// The pages (the sidebar) and their sections: each section's settings by key, in order (">" before a key: under the one
// before it; "@<maker>": that row maker's lines before its first setting). `head`: the switch the section is, on its
// heading. Every setting is on one page, but the living sky's (not finished: look_effective holds it off).
struct Section { const char *title, *head; std::vector<const char *> keys; const char *note = nullptr; };
struct Page { const char *word, *title, *group; std::vector<Section> sections; };   // group: on the first page of one
const std::vector<Page> &layout() {
    static const std::vector<Page> list = {
        { "display", "Display", "Picture", {
            { "Frame Rate", nullptr, { "vsync", "fps_limit", ">render_fps", "fps_background", ">render_background", "show_fps", ">show_times" } },
            { "Frame Generation", nullptr, { "framegen", ">framegen_by" } },
            { "HDR", "hdr", { "hdr_white", "hdr_peak", "hdr_sun", "hdr_sky" } },
            { "Cutscenes", nullptr, { "cutscene_speed" } } } },
        { "image", "Image Quality", nullptr, {
            { "Resolution & Upscaling", nullptr, { "@dlss", "upscaler", "dlss", "world" } },
            { "Detail & Distance", nullptr, { "sharpen", "detail", "aniso", "draw_distance" } },
            { "Picture Adjustment", nullptr, { "picture_brightness", "picture_contrast", "picture_dark", "picture_color", "picture_warmth" } } } },
        { "light", "Light & Shadow", "The World", {
            { "Sun & Moon", "sun_own", { "@sun", "sun_strength", "sun_tilt", "sun_soft", ">sun_size", "rock_soft" } },
            { "Shadows", nullptr, { "sun_darkness", "sun_characters_shade", "paint_shade" } },
            { "Ambient Light", "ambient", { "ambient_level" } },
            { "Night & Dark Places", nullptr, { "night", "min_light", "cave_light" } },
            { "Global Illumination", "sun_bounce", { "bounce_strength", "bounce_sky", "bounce_back", "bounce_colour" } },
            { "Ambient Occlusion", "ao", { "ao_strength", "ao_radius" } },
            { "Path Tracing", nullptr, { "traced_bounces", "traced_lamps", "traced_preset", "traced_regen" } },
            { "Distance", nullptr, { "draw_light" } } } },
        { "lamps", "Environmental Lighting", nullptr, {
            { "Lamps", "lamps_own", { "lamp_strength", "bounce_lamp_strength", "lamp_reach", "lamp_size", "lamps_all" } },
            { "Light Sources", nullptr, { "lamps_crystals", "lamps_flames" } },
            { "Glows", nullptr, { "lamps_body", "halos" } },
            { "Characters", nullptr, { "traced_bodies", "glow_light" } },
            { "Distance", nullptr, { "lamps_far" } } } },
        { "effects", "Effect Lighting", nullptr, {
            { "Effect Lighting", "effect_light", {} },
            { "Effect Light Intensity", nullptr, { "spell_light", "ability_light", "skill_light", "monster_light", "pet_light", "item_light",
                                                  "craft_light", "weapon_light", "emote_light" }, "Set an intensity to 0% to disable lighting for that effect type." },
            { "Whose Effects", nullptr, { "effect_mine", "effect_players", "effect_others" },
              "Pet and trust effects produce light if either Your Effects or Other Players' Effects is enabled." },
            { "Range & Performance", nullptr, { "spell_reach", "spell_most" } } } },
        { "sky", "Atmosphere", nullptr, {
            { "Atmospheric Lighting", nullptr, { "shaft_strength", "streaks" } },
            { "Fog & Mist", nullptr, { "mist", "air_fog", "draw_fog" } } } },
        { "surfaces", "Surfaces & Water", nullptr, {
            { "Materials", nullptr, { "material_maps" } },
            { "Reflections", nullptr, { "traced_shine", ">traced_rough" } },
            { "Water", nullptr, { "traced_water", "water" } } } },
        { "cel", "Cel Shading", "Style", {
            { "Cel Shading", "cel", { "cel_outline", "cel_width", "cel_detail", "cel_fade", "cel_shade", "cel_tones" } } } },
        { "dlss5", "DLSS 5", nullptr, {
            { "DLSS 5", "dlss5", { "dlss5_preset", "dlss5_model", "dlss5_size", "dlss5_look", "dlss5_passes", "dlss5_amount", "dlss5_tone", "dlss5_detail",
                                   "dlss5_automask", ">dlss5_skin", "dlss5_mix", ">dlss5_keep", ">dlss5_colors", ">dlss5_brighten", ">dlss5_darken",
                                   ">dlss5_characters", ">dlss5_effects", ">dlss5_sky", ">dlss5_lights", "dlss5_compare" } } } },
        { "preferences", "Preferences", "XIris", {
            { "Panel", nullptr, { "panel_size", "panel_lang", "update_check" } },
            { "Game", nullptr, { "texture_memory" } } } },
        { "checks", "Diagnostics", nullptr, {
            { "Views", nullptr, { "@checks", "view", "traced_view", "ao_view", "lamps_balls", "lamps_heat", "material_check" } },
            { "Time of Day", nullptr, { "sun_stage", ">sun_hour", "sun_run", ">sun_day_minutes" } } } },
        { "vr", "VR", nullptr, {
            { "Image Quality", nullptr, { "vr_dlss", "vr_edge", "vr_spacewarp", "vr_ahead", "headset_scale" } },
            { "Menu Panel", nullptr, { "headset_ui_dist", "headset_ui_size", "headset_ui_down", "headset_menu_width", "headset_menu_height" } },
            { "Names & Target", nullptr, { "headset_labelscale", "headset_cursorscale" } },
            { "Camera & Comfort", nullptr, { "headset_level", "headset_follow", "headset_zoom" } } } },
    };
    return list;
}
std::string group_id(const Page &p, const Section &s) { return std::string(p.word) + "." + (s.head ? s.head : s.keys.front()); }
}

bool pinnable(const std::string &group, const std::string &key) {
    for (const Page &p : layout())
        for (const Section &s : p.sections)
            if (group_id(p, s) == group)
                return key == "*" || std::any_of(s.keys.begin(), s.keys.end(), [&](const char *k) { return key == k + std::strspn(k, ">"); });
    return false;
}

double num(const Values &v, const std::string &key) {
    const std::string *s = find(v, key);
    return s ? number_or(*s, 0) : 0;
}

// The pages: the word that opens each (/xiris <word>), its title and, on the first of a group, the group's. The words of
// the tabs there were open the page their settings are on now (page_of).
const std::vector<Tab> &pages() {
    static std::vector<Tab> list;
    static unsigned gen = 0;
    if (gen != lang_generation()) {
        list.clear(), gen = lang_generation();
        for (const Page &p : layout()) list.push_back({ p.word, tr(p.title), p.title, p.group ? tr(p.group) : "" });
    }
    return list;
}
int page_of(const std::string &word) {
    static const std::unordered_map<std::string, std::string> words = { { "dlss", "image" }, { "upscaling", "image" }, { "fsr", "image" },
        { "graphics", "image" }, { "diagnostics", "checks" }, { "sun", "light" }, { "bounce", "light" }, { "gi", "light" }, { "lighting", "light" },
        { "shadows", "light" }, { "ao", "light" }, { "traced", "light" }, { "pt", "light" }, { "pathtracing", "light" }, { "quality", "light" },
        { "shade", "light" }, { "brightness", "light" }, { "lights", "lamps" }, { "water", "surfaces" }, { "hdr", "display" }, { "experimental", "display" },
        { "settings", "preferences" } };
    const auto w = words.find(word);
    const std::string &name = w == words.end() ? word : w->second;
    for (size_t i = 0; i < layout().size(); ++i)
        if (layout()[i].word == name) return int(i);
    return -1;
}

int lighting(const Values &v) {
    const bool sun = num(v, "sun") != 0, maps = num(v, "sun_maps") != 0, traced = num(v, "traced") != 0;
    return !sun ? 0 : traced && !maps ? 3 : maps ? 1 : 2;   // (the sun's switch is the lighting's: look_effective)
}
std::vector<std::pair<std::string, std::string>> lighting_keys(int mode) {
    switch (mode) {
    case 0: return { { "traced", "0" }, { "sun", "0" } };
    case 1: return { { "traced", "0" }, { "sun_maps", "1" }, { "sun", "1" } };
    case 2: return { { "traced", "0" }, { "sun_maps", "0" }, { "sun", "1" } };
    default: return { { "sun_maps", "0" }, { "sun", "1" }, { "traced", "1" } };
    }
}
bool changed(const Values &v, const std::string &key) {
    if (key == "panel_lang") return num(v, key) != 0;
    if (local(key)) return num(v, key) != number_or(local_start(key), 0);
    return find(v, "default_" + key) != nullptr;
}

std::vector<std::pair<std::string, std::string>> defaults_of(const std::vector<std::string> &keys, const Values &v) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string &k : keys)
        if (const std::string *d = find(v, "default_" + k); d && k != "dlss5_preset") out.emplace_back(k, *d);
    return out;
}

std::vector<std::vector<Row>> all_rows(const Values &v) {
    // (the one this card runs: shadow maps in place of rays without them, rays in place of shadow maps without those)
    const unsigned kinds = unsigned(num(v, "state_sun_features"));
    const bool no_maps = kinds && !(kinds & look::SunMaps), no_rays = is(v, "state_rt", "maps");
    const int chosen = lighting(v), mode = chosen == 1 && no_maps ? 2 : chosen >= 2 && no_rays ? 1 : chosen;
    // Ray and path tracing have our own sun and moon light (look_always_on), path tracing what it starts from
    // (look_effective): those read as on in every row.
    Values forced = v;
    if (mode >= 2) forced["sun_own"] = "1";
    if (mode == 3)
        for (const char *k : { "sun_bounce", "bounce_ours", "lamps_own" }) forced[k] = "1";
    const C c{ forced, is(v, "state_vr", "1"), mode == 3, chosen, mode };
    const bool lit = c.on("sun") && c.on("sun_own"), unavailable = c.is("state_rt", "no"), maps = c.maps();
    const unsigned features = unsigned(c.num("state_sun_features"));

    // Each setting's row with the lines and buttons after it, and its maker; a maker's lines before its first setting
    // under "@<maker>".
    struct Entry { std::string from; std::vector<Row> rows; };
    std::unordered_map<std::string, Entry> by_key;
    using Make = std::vector<Row> (*)(const C &);
    static const std::pair<const char *, Make> makers[] = { { "display", display }, { "dlss", dlss }, { "sun", sun }, { "bounce", bounce },
        { "shade", shade }, { "lamps", lamps }, { "traced", traced }, { "effects", effects }, { "checks", checks },
        { "experimental", experimental }, { "vr", vr } };
    for (const auto &[from, make] : makers) {
        std::string last = std::string("@") + from;
        for (Row &r : make(c)) {
            if (r.kind == Kind::Heading) continue;   // (the sections are the headings)
            if (!r.key.empty()) last = r.key;
            Entry &e = by_key[last];
            e.from = from, e.rows.push_back(std::move(r));
        }
    }
    const bool other_card = c.is("state_dlss5_why", "NVIDIA GPU required");   // (no DLSS 5 page there at all)
    // What the lighting chosen has no switch for: it is always on there.
    const auto fixed = [&](const std::string &key) {
        return (key == "sun_own" && mode >= 2) || (mode == 3 && (key == "sun_bounce" || key == "lamps_own"));
    };
    // Greyed where it cannot act, with why. `under`: the setting it is under (its own switch, its section's), if any.
    const auto settle = [&](Row &r, const std::string &from, const Row *under) {
        const bool lighting_own = from == "sun" || from == "bounce" || from == "shade" || from == "lamps" || from == "traced";
        const bool needs_own = (lighting_own && from != "sun") || from == "experimental";
        const bool air = r.key == "shaft_strength" || r.key == "mist" || r.key == "air_fog" || r.key == "streaks";
        const bool soft = r.key == "sun_soft" || r.key == "sun_size";
        const bool missing = features && ((soft && !(features & look::SunSoft))
            || (air && !(features & (maps ? look::MapShafts : look::RayShafts))));
        const bool hdr = r.key.rfind("hdr", 0) == 0;   // (HDR works with XIris graphics off too)
        const bool look = r.key.rfind("sky_", 0) == 0 || r.key == "lamps_far" || r.key == "draw_light";   // (any card, but Lighting Off has the game's own)
        const bool graphics_off = c.is("look", "0") && !hdr && (lighting_own || needs_own || look || from == "effects");
        const bool away = from == "vr" && !c.vr, rays = needs_rays(r, from);
        const bool reflections = r.key == "traced_shine" || r.key == "traced_rough" ||
                                 r.key == "traced_water";
        const bool needs_pt = from == "traced" && !reflections && mode != 3;
        const bool no_lighting = !chosen && ((lighting_own && !r.any_card) || air || look);
        const bool strength = r.key == "sun_strength" && !(mode == 1 && !c.on("sun_own"));
        const bool own_off = r.off;   // (the maker's: what it is under is off, or cannot run)
        r.off = own_off || graphics_off || missing || away || needs_pt || no_lighting || strength ||
            (unavailable && from == "sun") || ((maps || unavailable) && rays) ||
            (needs_own && !r.any_card && (!lit || unavailable)) || (air && unavailable) || (c.pt && !r.why.empty()) ||
            (r.headset && !c.is("headset_ready", "1")) || (c.vr && !r.vr_why.empty());
        if (c.vr && !r.vr_why.empty()) r.note = r.vr_why;
        else if (c.pt && !r.why.empty()) r.note = r.why;
        else if (c.pt && !r.part.empty()) r.note = r.part;
        if (c.vr && !r.vr_note.empty()) r.note = r.vr_note;
        if (r.off) {
            // (the setting its own rule waits for: the one it is under, else the switch its kind of light has)
            const bool effect = r.key == "spell_reach" || r.key == "spell_most" || r.key.rfind("effect_", 0) == 0 ||
                (from == "lamps" && r.key.size() > 6 && !r.key.compare(r.key.size() - 6, 6, "_light"));
            const std::string up = under && (under->off || c.num(under->key.c_str()) == 0) ? under->label
                : (from == "bounce" || reflections) && !c.on("sun_bounce") ? std::string(tr("Global Illumination (GI)"))
                : from == "lamps" && !c.on("lamps_own") ? std::string(tr("Ray-Traced Lamps"))
                : effect && !c.on("effect_light") ? std::string(tr("Effect Lighting")) : std::string();
            r.needs = c.vr && !r.vr_why.empty() ? r.vr_why
                : away ? tr("Requires XIris VR.")
                : graphics_off ? f(tr("Requires %s"), tr("XIris Graphics"))
                : no_lighting ? std::string(tr("Requires XIris lighting. Select a lighting mode in the top bar."))
                : needs_pt ? f(tr("Requires %s"), tr("Path Tracing"))
                : c.pt && !r.why.empty() ? r.why
                : unavailable && (rays || needs_own || air || from == "sun") ? std::string(tr("Requires a GPU with ray tracing support."))
                : maps && rays ? std::string(tr("Requires Ray Tracing or Path Tracing."))
                : strength ? std::string(tr("Available only in Shadow Maps mode with Enhanced Sun & Moon Lighting disabled."))
                : needs_own && !r.any_card && !lit ? f(tr("Requires %s"), tr("Enhanced Sun & Moon Lighting"))
                : own_off && !r.needs.empty() ? r.needs
                : own_off && !up.empty() ? f(tr("Requires %s"), up.c_str())
                : std::string(tr("Unavailable with the current settings or hardware."));
        }
        else r.needs.clear();
        r.reset = !r.check && r.key != "preset" && (remembered(r.key) || r.key == "panel_lang") && changed(v, r.key);
    };

    std::vector<std::vector<Row>> out;
    for (const Page &p : layout()) {
        std::vector<Row> page;
        if (other_card && !std::strcmp(p.word, "dlss5")) { out.push_back(page); continue; }   // (not in the search or on Home either)
        for (const Section &s : p.sections) {
            const size_t first = page.size();
            page.push_back(heading(s.title));
            std::vector<Row> under;   // the settings the next one can be under, by depth
            const auto add = [&](const std::string &key, int depth, bool head) {
                const auto e = by_key.find(key);
                if (e == by_key.end()) return;
                const bool own = key[0] != '@' && !fixed(key);
                under.resize((std::min)(under.size(), size_t(depth)));
                for (Row &r : e->second.rows) {
                    if (r.kind == Kind::State && r.label.empty()) continue;
                    if (!r.key.empty() && !own) continue;   // (always on here: its lines alone)
                    r.indent = head ? 0 : depth - (s.head != nullptr);
                    if (r.kind != Kind::State) settle(r, e->second.from, under.empty() || under.back().key.empty() ? nullptr : &under.back());
                    if (head && !r.key.empty()) r.head = true, r.section = page[first].label, page[first] = r;
                    else page.push_back(r);
                    if (!r.key.empty()) under.push_back(std::move(r));
                }
            };
            if (s.head) {
                add(s.head, 0, true);
                if (under.empty()) under.emplace_back();   // (always on here: nothing to be under)
            }
            if (s.note) page.push_back(state(s.note)), page.back().aside = true;
            for (const char *k : s.keys) {
                int n = s.head != nullptr;
                for (; *k == '>'; ++k) ++n;
                add(k, n, false);
            }
            const std::string id = group_id(p, s);
            for (size_t i = first; i < page.size(); ++i) page[i].group_id = id;
            // The section's reset: every setting in it, its own switch too.
            for (size_t i = first; i < page.size(); ++i)
                if (const Row &r = page[i]; !r.check && (remembered(r.key) || r.key == "panel_lang")) page[first].resets.push_back(r.key);
        }
        out.push_back(std::move(page));
    }
    return out;
}
std::vector<Row> rows(const std::string &page, const Values &v) {
    if (page == "top") {
        const unsigned kinds = unsigned(num(v, "state_sun_features"));
        const int chosen = lighting(v), mode = chosen == 1 && kinds && !(kinds & look::SunMaps) ? 2 : chosen >= 2 && is(v, "state_rt", "maps") ? 1 : chosen;
        std::vector<Row> out;
        for (Row &r : top(C{ v, is(v, "state_vr", "1"), mode == 3, chosen, mode }))
            if (r.kind != Kind::State || !r.label.empty()) out.push_back(std::move(r));
        return out;
    }
    const int i = page_of(page);
    return i < 0 ? std::vector<Row>() : all_rows(v)[size_t(i)];
}

std::vector<Row> usable(const std::vector<Row> &page) {
    std::vector<Row> out;
    for (size_t i = 0; i < page.size();) {
        if (page[i].kind != Kind::Heading && !page[i].head) { out.push_back(page[i++]); continue; }   // (a line before the sections)
        size_t end = i + 1;
        while (end < page.size() && page[end].kind != Kind::Heading && !page[end].head) ++end;
        std::vector<Row> in;
        bool any = page[i].head && !page[i].off, said = false;
        for (size_t j = i + 1; j < end; ++j) {
            const Row &r = page[j];
            if (r.off) continue;
            any |= r.kind != Kind::State;
            said |= r.kind == Kind::State && !r.aside;
            in.push_back(r);
        }
        if (any || said) {
            Row h = page[i];
            if (h.head && h.off) { h.kind = Kind::Heading, h.head = false, h.label = h.section, h.key.clear(); }   // (why it cannot run is under it)
            out.push_back(std::move(h));
            for (Row &r : in) if (any || !r.aside) out.push_back(std::move(r));
        }
        i = end;
    }
    return out;
}

namespace {
// What settings were called before: the search still finds them by it.
const std::unordered_map<std::string, const char *> OLD_NAMES = {
    { "fps_limit", "Max FPS\nForeground Engine FPS" }, { "fps_background", "Background Engine FPS" },
    { "render_fps", "Foreground Render FPS" }, { "render_background", "Background Render FPS" },
    { "hdr_white", "Brightness (Paper White)" }, { "sun_tilt", "Sun & Moon Path Tilt" }, { "sun_size", "Sun & Moon Size" },
    { "paint_shade", "Baked Shading" }, { "bounce_lamp_strength", "Lamp GI Intensity" }, { "lamp_size", "Lamp Size" },
    { "lamps_crystals", "Crystals Give Light" },
    { "lamps_flames", "Flame-First Lamps (Trial)" }, { "lamps_body", "Lanterns Glow From Within" }, { "spell_most", "Most Effect Lights" },
    { "material_maps", "Material Maps (Trial)" }, { "water", "Water (Trial)" },
    { "cel_fade", "Line Distance" }, { "dlss5_automask", "NVIDIA's Skin Mask" }, { "dlss5_mix", "XIris's Mixing" },
    { "dlss5_keep", "Keep XIris's Lighting" }, { "dlss5_colors", "DLSS 5 Colors" }, { "dlss5_lights", "Keep Bright Lights" },
    { "dlss5_compare", "Compare: Left Half Without DLSS 5" }, { "panel_size", "Panel Size" },
    { "sun_stage", "Hold Sun & Moon at an Hour" }, { "sun_hour", "Hour" }, { "sun_run", "Speed Up the Day" },
    { "sun_day_minutes", "Minutes for a Whole Day" } };
std::string lower(std::string s) {
    for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}
}
std::vector<Found> search(const std::string &words, const std::vector<std::vector<Row>> &all) {
    std::vector<std::string> want;
    const std::string low = lower(words);
    for (size_t at = 0; (at = low.find_first_not_of(' ', at)) != std::string::npos;) {
        const size_t end = (std::min)(low.find(' ', at), low.size());
        want.push_back(low.substr(at, end - at));
        at = end;
    }
    std::vector<Found> named, told;   // (by its name first, then by what its page, section or help says)
    if (want.empty()) return named;
    for (size_t p = 0; p < all.size(); ++p) {
        std::string section;
        for (const Row &r : all[p]) {
            if (r.kind == Kind::Heading || r.head) section = r.label;
            if (r.kind == Kind::Heading || r.kind == Kind::State) continue;
            const auto old = OLD_NAMES.find(r.key);
            const std::string name = lower(r.label + "\n" + r.name + (old == OLD_NAMES.end() ? "" : std::string("\n") + old->second));
            const std::string rest = name + lower("\n" + section + "\n" + pages()[p].title + "\n" + pages()[p].name + "\n" + r.help);
            const auto has_all = [&](const std::string &in) {
                return std::all_of(want.begin(), want.end(), [&](const std::string &w) { return in.find(w) != std::string::npos; });
            };
            if (has_all(name)) named.push_back({ int(p), r });
            else if (has_all(rest)) told.push_back({ int(p), r });
        }
    }
    named.insert(named.end(), told.begin(), told.end());
    for (Found &x : named) x.row.head = false, x.row.indent = 0;
    return named;
}

std::string command(const std::string &key, const std::string &value) {
    const auto i = commands().find(key);
    return i == commands().end() ? std::string() : i->second(value);
}
// What is remembered, in the order it is sent at start: the quality preset first (a setting changed after it is sent
// after it), what shapes the sun (its cut-outs, its characters, the tuning) before the sun, what path tracing needs before
// path tracing, DLSS last.
const std::vector<std::string> &order() {
    static const std::vector<std::string> list = { "look", "preset", "world", "vsync", "hdr", "hdr_white", "hdr_peak", "hdr_sun", "hdr_sky", "fps_limit", "fps_background", "render_fps", "render_background", "cutscene_speed",
        "detail", "aniso", "sharpen", "picture_brightness", "picture_contrast", "picture_dark", "picture_color", "picture_warmth", "ambient", "ambient_level", "cel", "cel_outline", "cel_width", "cel_detail", "cel_fade", "cel_shade", "cel_tones",
        "rock_soft", "sun_size", "sun_soft", "sun_maps", "sun_tilt", "night",
        "bounce_strength", "bounce_sky", "bounce_back", "bounce_colour", "bounce_lamp_strength",
        "cave_light", "min_light", "glow_light", "sun_bounce", "lamp_strength", "lamp_reach", "lamp_size", "lamps_far",
        "lamps_body", "lamps_crystals", "lamps_all", "lamps_flames", "water", "sky_living", "sky_colour", "sky_glow", "sky_sunlight", "sky_tint", "draw_distance", "draw_fog", "draw_light",
        "lamps_own", "ao_strength", "ao_radius",
        "traced_bounces", "traced_bodies", "traced_lamps", "traced_preset", "traced_shine", "traced_rough",
        "traced", "effect_light", "spell_light", "ability_light", "skill_light", "monster_light", "pet_light", "item_light",
        "craft_light", "weapon_light", "emote_light", "effect_mine", "effect_players", "effect_others", "spell_reach", "spell_most", "paint_shade", "air_fog", "streaks", "halos", "mist",
        "traced_water", "traced_regen", "material_maps", "ao", "shaft_strength",
        "sun_own",
        "sun_strength", "sun_darkness", "sun_characters_shade", "sun", "upscaler", "dlss", "vr_dlss", "vr_edge", "vr_spacewarp", "vr_ahead", "framegen_by",
        "framegen", "dlss5_preset", "dlss5_mix", "dlss5_model", "dlss5_passes", "dlss5_size", "dlss5_look", "dlss5_amount", "dlss5_tone", "dlss5_detail", "dlss5_automask", "dlss5_skin", "dlss5_keep", "dlss5_colors",
        "dlss5_lights", "dlss5_brighten", "dlss5_darken", "dlss5_characters", "dlss5_effects", "dlss5_sky", "dlss5", "show_fps", "show_times", "panel_size", "update_check" };
    return list;
}
bool remembered(const std::string &key) { return std::find(order().begin(), order().end(), key) != order().end(); }
bool local(const std::string &key) { return key == "show_fps" || key == "show_times" || key == "panel_size" || key == "update_check"; }   // the FPS counter (/xiris fps) and its breakdown, the panel's size and update note
// What a settings code carries: the look. Left out: this PC's own (`own`: its frame rate, upscaling and VR settings, and
// HDR's switch and two brightness values, which describe the player's screen; the two HDR look dials are shared).
bool shared(const std::string &key) {
    static const std::vector<std::string> own = { "vsync", "hdr", "hdr_white", "hdr_peak", "fps_limit", "fps_background", "render_fps", "render_background", "upscaler", "dlss",
        "vr_dlss", "vr_edge", "vr_spacewarp", "vr_ahead", "framegen_by", "framegen" };
    return remembered(key) && !local(key) && std::find(own.begin(), own.end(), key) == own.end();
}
std::string to_code(const std::unordered_map<std::string, std::string> &saved, int format) {
    std::string s = "XIris:format=" + std::to_string(format);
    for (const auto &k : order())
        if (auto it = saved.find(k); it != saved.end() && shared(k)) s += ";" + k + "=" + it->second;
    return s;
}
std::unordered_map<std::string, std::string> look_from(std::unordered_map<std::string, std::string> theirs,
                                                       const std::unordered_map<std::string, std::string> &mine) {
    for (auto it = theirs.begin(); it != theirs.end();) it = shared(it->first) ? std::next(it) : theirs.erase(it);
    for (const auto &[k, v] : mine) if (!shared(k)) theirs[k] = v;
    return theirs;
}
std::string from_code(const std::string &code) {
    std::string s;
    for (char c : code) if (!std::isspace(static_cast<unsigned char>(c))) s += c;
    const size_t at = s.find("XIris:");
    if (at == std::string::npos) return {};
    std::string out;
    for (size_t i = at + 6; i < s.size();) {
        size_t end = s.find(';', i);
        if (end == std::string::npos) end = s.size();
        const std::string part = s.substr(i, end - i);
        const size_t eq = part.find('=');
        if (eq != std::string::npos && (part.compare(0, eq, "format") == 0 || part.compare(0, eq, "shafts") == 0 || shared(part.substr(0, eq)))) out += part + "\n";
        i = end + 1;
    }
    return out.rfind("format=", 0) == 0 ? out : std::string();
}
const std::vector<StartLine> &start_lines() {
    static const std::vector<StartLine> list = {
        { "dred", "Records additional GPU failure details in xiris.log. 1 = enabled; 0 = disabled.", Takes::Switch },
        { "d3d12_debug", "Enables Direct3D diagnostic checks and logging. May significantly reduce performance. 1 = enabled; 0 = disabled.", Takes::Switch },
        { "native.fsr_framegen", "Selects the AMD Frame Generation version. auto = automatic; 3.1 = older, broadly compatible version.", Takes::Version },
        { "native.leave_models", "Comma-separated model names to leave to the game's original renderer.", Takes::Names },
        { "native.smooth_text", "Controls text and icon filtering. 1 = smoothed; 0 = original game filtering with thinner, sharper edges.", Takes::Switch },
        { "native.distortion_replay", "Controls rendering of spell heat haze. 1 = XIris's optimized method; 0 = original game method for comparison.", Takes::Switch },
        { "native.helper_with_game", "Controls when the lighting and upscaling helper starts. 1 = at game launch; 0 = when first needed.", Takes::Switch },
    };
    return list;
}
namespace {
std::string trimmed(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r\n") + 1 - a);
}
// A line as the renderer reads it (host.cpp's load_config): its key and value, both empty when it holds no setting.
std::pair<std::string, std::string> start_line(const std::string &line) {
    const std::string s = trimmed(line);
    const size_t eq = s.find('=');
    if (s.empty() || s[0] == ';' || s[0] == '#' || s[0] == '[' || eq == std::string::npos) return {};
    const std::string v = s.substr(eq + 1);
    return { trimmed(s.substr(0, eq)), trimmed(v.substr(0, v.find_first_of(";#"))) };
}
bool takes(const StartLine &l, const std::string &v) {
    if (l.takes == Takes::Switch) return v == "0" || v == "1";
    if (l.takes == Takes::Version) return v == "auto" || (!v.empty() && v.size() < 16 && v.find_first_not_of("0123456789.") == std::string::npos);
    return !v.empty() && v.size() < 900;   // (the renderer reads lines of up to 1023 characters)
}
template <class F> void each_line(const std::string &text, F f) {   // (each with its line end)
    for (size_t at = 0; at < text.size();) {
        const size_t end = (std::min)(text.find('\n', at), text.size() - 1) + 1;
        f(text.substr(at, end - at));
        at = end;
    }
}
}
std::vector<std::pair<std::string, std::string>> start_lines_in(const std::string &text) {
    std::vector<std::pair<std::string, std::string>> out;
    each_line(text, [&](const std::string &line) {
        const auto [key, v] = start_line(line);
        for (const StartLine &l : start_lines()) {
            if (key != l.key) continue;
            out.erase(std::remove_if(out.begin(), out.end(), [&](const auto &o) { return o.first == l.key; }), out.end());
            if (takes(l, v)) out.emplace_back(l.key, v);
        }
    });
    return out;
}
std::string with_start_line(const std::string &ini, const std::string &key, const std::string &value) {
    std::string out;
    each_line(ini, [&](const std::string &line) { if (start_line(line).first != key) out += line; });
    if (value.empty()) return out;
    if (!out.empty() && out.back() != '\n') out += "\r\n";
    return out + key + " = " + value + "\r\n";
}
std::string local_start(const std::string &key) { return key == "panel_size" ? "100" : key == "update_check" ? "1" : "0"; }
bool newer(const std::string &tag, const std::string &mine) {
    int a[3]{}, b[3]{};
    if (std::sscanf(tag.c_str(), "v%d.%d.%d", &a[0], &a[1], &a[2]) != 3 || std::sscanf(mine.c_str(), "%d.%d.%d", &b[0], &b[1], &b[2]) != 3) return false;
    return std::lexicographical_compare(b, b + 3, a, a + 3);
}

const Headset *headset(const std::string &key) {
    static const std::unordered_map<std::string, Headset> list = { { "headset_ui_dist", { "ui_dist", false } },
        { "headset_ui_size", { "ui_size", false } }, { "headset_ui_down", { "ui_down", false } },
        { "headset_labelscale", { "labelscale", false } }, { "headset_cursorscale", { "cursorscale", false } },
        { "headset_level", { "level", true } }, { "headset_follow", { "follow", true } }, { "headset_zoom", { "zoom", true } },
        { "headset_scale", { "scale", false } },
        { "headset_menu_width", { "menu_width", true } }, { "headset_menu_height", { "menu_height", true } } };
    const auto h = list.find(key);
    return h == list.end() ? nullptr : &h->second;
}
std::string headset_line(const std::string &key, const std::string &value) {
    const Headset *h = headset(key);
    if (!h) return {};
    const double n = number_or(value, 0);
    return h->whole ? f("%s %lld", h->name, (long long)std::floor(n + 0.5)) : f("%s %.4g", h->name, n);
}
const std::vector<std::string> *headset_actions(const std::string &key) {
    static const std::unordered_map<std::string, std::vector<std::string>> list = { { "headset_recenter", { "recenter" } },
        { "headset_restart", { "save", "restart" } } };
    const auto a = list.find(key);
    return a == list.end() ? nullptr : &a->second;
}

// A missing file can be copied in and restarted; another version's refuses until the game restarts.
std::string helper_stopped(const Values &v, bool &restart) {
    restart = true;
    if (is(v, "state_helper_why", "missing"))
        return tr("Ray-traced lighting and upscaling have stopped because xiris-helper.exe is missing. Restore the xiris folder "
            "from your XIris download beside d3d8.dll, then select Restart Lighting & Upscaling. Check your "
            "antivirus quarantine if the file disappeared.");
    if (is(v, "state_helper_why", "other version")) {
        restart = false;
        return tr("Ray-traced lighting and upscaling have stopped because xiris-helper.exe and d3d8.dll are from different XIris "
            "versions. Close the game, reinstall both from the same release, and restart the game.");
    }
    return tr("Ray-traced lighting and upscaling have stopped. XIris will attempt to restart them automatically within one minute, up to three times.");
}
// So the next start gives the preset, then only what is changed after it.
void after_preset(std::unordered_map<std::string, std::string> &saved, const Values &v) {
    const std::string *keys = find(v, "preset_keys");
    if (!keys) return;
    for (size_t a = 0; a < keys->size();) {
        const size_t b = std::min(keys->find(',', a), keys->size());
        if (b > a) saved.erase(keys->substr(a, b - a));
        a = b + 1;
    }
}
}
