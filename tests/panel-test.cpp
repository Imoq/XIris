// Offline test of the settings panel (src/native/panel): its tabs and rows, and on a stand-in renderer what it sends at
// login (only what is not so already), at a switch of character, what it saves and what it brings over from an add-on's
// folder. Every tab is drawn once with ImGui (no picture: its textures are only marked made).
#include "panel/panel.hpp"
#include "panel/panel_i18n.hpp"
#include "panel/panel_keys.hpp"
#include "panel/panel_rows.hpp"
#include "panel/report.hpp"
#include "look_settings.hpp"   // (DLSS 5's tops: the sliders stop where the renderer does)
#include "imgui.h"
#include "imgui_internal.h"   // (a button pressed by its name: ActivateItemByID)
#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

static std::vector<std::string> log_lines;
namespace xi12 {
void log(const char *fmt, ...) {
    char buf[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(buf, sizeof buf, fmt, a);
    va_end(a);
    log_lines.emplace_back(buf);
}
}
namespace xi12::native { void look_settings_panel(int (*)(const char *)) {} }
namespace xi12::panel {   // (update_check.cpp: never online here)
std::string this_version() { return "1.0.15"; }
void check_for_update() {}
std::string newer_release() { return {}; }
void open_download() {}
}

// The stand-in renderer: its values, and every line it is sent ("defaults" puts the start values back). Of the quality
// presets it has the sun's switch and one value they set (lamps_far), as look_preset does: Off only switches the sun off.
static std::map<std::string, std::string> start_values = { { "dlss", "0" }, { "sharpen", "0.500" }, { "aniso", "16" }, { "world", "1" },
    { "sun", "0" }, { "lamps_far", "2" }, { "preset_keys", "sun,lamps_far" } };
static std::map<std::string, std::string> renderer = start_values;
static std::vector<std::string> sent;
static const std::vector<std::string> preset_far = { "1", "2", "3", "5" }, preset_names = { "low", "medium", "high", "ultra" };
extern "C" int __cdecl xi12_look_command(const char *line) {
    sent.push_back(line);
    const std::string s = line;
    if (s == "defaults") renderer = start_values;
    for (size_t i = 0; i < preset_names.size(); ++i)
        if (s == "preset " + preset_names[i]) renderer["sun"] = "1", renderer["lamps_far"] = preset_far[i];
    if (s == "sun on" || s == "sun off" || s == "preset off") renderer["sun"] = s == "sun on" ? "1" : "0";
    if (s == "ambient on" || s == "ambient off") renderer["ambient"] = s == "ambient on" ? "1" : "0";
    return 1;
}
extern "C" unsigned __cdecl xi12_look_values(char *out, unsigned size) {
    const auto level = std::find(preset_far.begin(), preset_far.end(), renderer["lamps_far"]) - preset_far.begin() + 1;
    std::string s = "format=1\nready=1\npreset=" + std::to_string(int(level)) + "\n";
    for (const auto &[k, v] : renderer) s += k + "=" + v + "\n";
    const size_t n = (std::min)(s.size(), size_t(size) - 1);
    std::memcpy(out, s.data(), n);
    out[n] = 0;
    return unsigned(s.size());
}

static std::string read(const std::filesystem::path &p) {   // (without the line ends' \r: the panel writes text files)
    std::string s;
    if (FILE *f = _wfopen(p.c_str(), L"rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
        fclose(f);
    }
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    return s;
}
static void write(const std::filesystem::path &p, const char *s) {
    std::filesystem::create_directories(p.parent_path());
    if (FILE *f = _wfopen(p.c_str(), L"wb")) { fputs(s, f); fclose(f); }
}
// Every page of rows: the top's, and each page's.
static std::vector<std::string> page_words() {
    std::vector<std::string> list = { "top" };
    for (const xi12::panel::Tab &t : xi12::panel::pages()) list.push_back(t.word);
    return list;
}
static std::vector<xi12::panel::Row> every(const xi12::panel::Values &v) {
    std::vector<xi12::panel::Row> list;
    for (auto &page : xi12::panel::all_rows(v)) for (auto &r : page) list.push_back(std::move(r));
    return list;
}
static ImDrawData *frame() {
    ImDrawData *d = xi12::panel::frame(1920, 1080);
    if (d && d->Textures)   // (the device's part: made, or let go)
        for (ImTextureData *t : *d->Textures) {
            if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) { t->SetTexID(1); t->SetStatus(ImTextureStatus_OK); }
            else if (t->Status == ImTextureStatus_WantDestroy) { t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
        }
    return d;
}

int main() {
    using namespace xi12::panel;
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    // The pages: the words that open them, the old tabs' too.
    CHECK(pages().size() == 12 && pages()[0].word == "display" && pages().back().word == "vr" && pages()[0].group == "Picture" && pages()[1].group.empty());
    for (const auto &[word, page] : std::map<std::string, std::string>{ { "dlss", "image" }, { "upscaling", "image" }, { "sun", "light" }, { "pt", "light" },
             { "shadows", "light" }, { "quality", "light" }, { "effects", "effects" }, { "diagnostics", "checks" }, { "vr", "vr" }, { "brightness", "light" } })
        CHECK(page_of(word) >= 0 && pages()[size_t(page_of(word))].word == page);
    CHECK(page_of("nothing") == -1);
    // Every visible per-character setting stands on one page, once, and each of its labels is drawn once there.
    {
        const Values v = { { "ready", "1" } };
        std::map<std::string, int> times;
        for (const Row &r : every(v)) if (!r.key.empty()) ++times[r.key];
        for (const auto &[k, n] : times) CHECK(n == 1);
        for (const std::string &k : order()) {
            const bool top = k == "look" || k == "preset" || k == "sun" || k == "sun_maps" || k == "traced";   // (the line over the pages)
            // The living sky is unfinished. Background FPS owns render_background, and render_fps is chat/ini only.
            const bool hidden = k.rfind("sky_", 0) == 0 || k == "render_background" || k == "render_fps";
            if (times[k] != (top || hidden ? 0 : 1)) { std::printf("FAIL %d: %s is on %d pages\n", __LINE__, k.c_str(), times[k]); return 1; }
            ++checks;
        }
    }
    CHECK(remembered("render_fps") && remembered("render_background") && !shared("render_fps") && !shared("render_background"));
    CHECK(local("show_fps") && remembered("show_fps") && !remembered("headset_level") && command("nothing", "1").empty());
    CHECK(headset("headset_level") && headset_line("headset_level", "1") == "level 1" && headset_actions("headset_recenter"));
    CHECK(headset("headset_zoom") && headset_line("headset_zoom", "0") == "zoom 0");
    // A settings code: the look only, never this PC's own; a post's added spaces and line breaks are dropped.
    {
        const std::unordered_map<std::string, std::string> s = { { "sharpen", "0.1" }, { "dlss", "3" }, { "framegen", "1" },
            { "vsync", "1" }, { "panel_size", "120" }, { "preset", "4" } };
        const std::string code = to_code(s, 3);
        CHECK(code == "XIris:format=3;preset=4;sharpen=0.1");
        CHECK(from_code("Try this: " + code.substr(0, 20) + "\r\n " + code.substr(20)) == "format=3\npreset=4\nsharpen=0.1\n");
        CHECK(from_code("XIris:format=3;dlss=4;vsync=0;bogus=1;sharpen") == "format=3\n");
        CHECK(from_code("format=3;preset=4").empty() && from_code("XIris:preset=4").empty() && from_code("").empty());
        CHECK(shared("sharpen") && !shared("framegen_by") && !shared("show_fps") && !shared("headset_level"));
        // Copy From (and a code): the other character's look; this one's DLSS, frame generation and panel stay its own.
        const auto took = look_from({ { "sharpen", "0.1" }, { "dlss", "3" }, { "framegen", "1" }, { "preset", "4" } },
                                    { { "sharpen", "0.5" }, { "dlss", "1" }, { "panel_size", "120" } });
        CHECK(took == (std::unordered_map<std::string, std::string>{ { "sharpen", "0.1" }, { "preset", "4" }, { "dlss", "1" }, { "panel_size", "120" } }));
    }
    // Every trial's setting travels in a settings code (a check and a state line are no settings): a new
    // row whose setting is not remembered, or is left out of a code, fails here. A setting that is this PC's own on
    // purpose is named in `pc_only`: HDR's switch and its two brightness values, which describe the player's screen.
    // Those three stay out of a code made here and are dropped from one pasted in, so an import leaves them alone;
    // HDR's two look dials travel.
    {
        const std::vector<std::string> pc_only = { "hdr", "hdr_white", "hdr_peak" };
        CHECK(!shared("hdr") && !shared("hdr_white") && !shared("hdr_peak") && shared("hdr_sun") && shared("hdr_sky") &&
              remembered("hdr") && remembered("hdr_white") && remembered("hdr_peak"));
        CHECK(to_code({ { "hdr", "1" }, { "hdr_white", "300" }, { "hdr_peak", "1000" }, { "hdr_sun", "1.5" }, { "hdr_sky", "2" } }, 3) ==
              "XIris:format=3;hdr_sun=1.5;hdr_sky=2");
        CHECK(from_code("XIris:format=3;hdr=1;hdr_white=300;hdr_peak=1000;hdr_sun=1.5;dlss5=1;dlss5_passes=2") ==
              "format=3\nhdr_sun=1.5\ndlss5=1\ndlss5_passes=2\n");
        Values all;
        unsigned seen = 0;
        for (const Row &r : every(all)) {
            if (r.key.rfind("hdr", 0) != 0 && r.key.rfind("dlss5", 0) != 0 && r.key.rfind("sky_", 0) != 0 && r.key != "lamps_flames" && r.key != "water") continue;
            if (r.key.empty() || r.check || r.kind == Kind::State || r.kind == Kind::Heading || r.kind == Kind::Button) continue;
            ++seen;
            const bool own = std::find(pc_only.begin(), pc_only.end(), r.key) != pc_only.end();
            const std::string code = to_code({ { r.key, "1" } }, 3);
            const bool in_code = code.find(";" + r.key + "=1") != std::string::npos && from_code(code).find(r.key + "=1\n") != std::string::npos;
            if (shared(r.key) == own || in_code == own) {
                std::printf("FAIL %d: the trial setting %s is %s a settings code\n", __LINE__, r.key.c_str(), own ? "in" : "missing from");
                return 1;
            }
            ++checks;
        }
        CHECK(seen >= 27);   // HDR's five, Realistic Light Sources, Enhanced Water Rendering, DLSS 5 and its nineteen
    }
    // The Diagnostics page's box: the lines of xiris.ini it takes, read as the renderer reads the file (the last of a key counts, a
    // remark is not the value), and the file's other lines kept as they are.
    {
        using Lines = std::vector<std::pair<std::string, std::string>>;
        CHECK(start_lines_in("Please add this:\r\n  dred = 1 \r\nthen play.") == (Lines{ { "dred", "1" } }));
        CHECK(start_lines_in("native.fsr_framegen=3.1 ; older\nnative.leave_models = a b, c\nnative.smooth_text = 0") ==
              (Lines{ { "native.fsr_framegen", "3.1" }, { "native.leave_models", "a b, c" }, { "native.smooth_text", "0" } }));
        CHECK(start_lines_in("dred = 0\ndred = 1\n") == (Lines{ { "dred", "1" } }) && start_lines_in("dred = 1\ndred = maybe").empty());
        for (const char *no : { "", "\n", "dred", "dred =", "; dred = 1", "#dred = 1", "[dred = 1", "dred = 2", "add dred = 1", "backend = native",
                                "native.nvidia_dir = C:\\x", "native.fsr_framegen = new", "native.leave_models =", "native.bogus = 1" })
            CHECK(start_lines_in(no).empty());
        CHECK(start_lines_in("native.leave_models = " + std::string(2000, 'a')).empty());
        const std::string ini = "; mine\r\ndred = 0\r\nnative.vsync = 1\n#dred = 1\ndred=0 ; off\nlast = 2";
        CHECK(with_start_line(ini, "dred", "1") == "; mine\r\nnative.vsync = 1\n#dred = 1\nlast = 2\r\ndred = 1\r\n");
        CHECK(with_start_line(ini, "dred", "") == "; mine\r\nnative.vsync = 1\n#dred = 1\nlast = 2");
        CHECK(with_start_line("", "dred", "1") == "dred = 1\r\n" && with_start_line("", "dred", "").empty());
    }
    // Expanded Texture Memory: the line under it says what came of it at this start, and the switch is greyed where it cannot.
    {
        const auto says = [](const char *wanted, const char *got, const char *mb, bool &off) {
            std::string line;
            const auto list = every({ { "texture_memory", wanted }, { "state_texture_memory", got }, { "state_texture_memory_mb", mb } });
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i].key == "texture_memory") off = list[i].off, line = i + 1 < list.size() && list[i + 1].kind == Kind::State ? list[i + 1].label : "";
            return line;
        };
        bool off = true;
        CHECK(says("1", "on", "320", off) == "Current texture memory: 320 MB." && !off);
        CHECK(says("1", "on", "192", off) == "Not enough available address space to expand texture memory at startup. Current allocation: 192 MB." && !off);
        CHECK(says("0", "off", "192", off) == "Current texture memory: 192 MB." && !off);
        CHECK(says("1", "other", "320", off) == "Current texture memory: 320 MB." && !off);
        CHECK(says("1", "on", "0", off).empty() && says("1", "", "", off).empty());
        for (const char *got : { "on", "other" }) CHECK(says("0", got, "320", off) == "Requires a game restart." && !off);
        CHECK(says("1", "off", "192", off) == "Requires a game restart." && !off);
        CHECK(says("1", "small", "192", off).find("limited to 2 GB") != std::string::npos && off);
        CHECK(says("1", "unavailable", "0", off).find("could not locate") != std::string::npos && off);
    }
    for (const char *vr : { "0", "1" })
        for (const char *traced : { "0", "1" })
            for (const std::string &page : page_words()) {
                Values v = { { "ready", "1" }, { "state_vr", vr }, { "headset_ready", "1" }, { "sun", "1" }, { "traced", traced } };
                std::set<std::string> labels;
                for (const Row &r : rows(page, v))
                    if (r.kind != Kind::State && r.kind != Kind::Heading && r.kind != Kind::Modes && r.kind != Kind::View)
                        CHECK(labels.insert(r.label).second);
            }
    // The lighting chosen: from the switches, and the switches it sets.
    CHECK(lighting({}) == 0 && lighting({ { "sun", "1" } }) == 2 && lighting({ { "sun", "1" }, { "sun_maps", "1" } }) == 1);
    CHECK(lighting({ { "sun", "1" }, { "traced", "1" } }) == 3 && lighting({ { "traced", "1" } }) == 0 &&
          lighting({ { "sun", "1" }, { "sun_maps", "1" }, { "traced", "1" } }) == 1);
    for (int m = 0; m < 4; ++m) {
        Values v = { { "sun_maps", "1" }, { "traced", "1" }, { "sun", "1" } };
        for (const auto &[k, x] : lighting_keys(m)) v[k] = x;
        CHECK(lighting(v) == m);
    }

    // Shadow maps (a card without ray tracing, or chosen on one with it): what needs rays is not on the lighting tab, or
    // greyed on the others; GI's views and the path-traced reference gone from the list. Path tracing's own only with it.
    {
        const auto find = [](const std::vector<Row> &rs, const char *key) -> Row { for (const Row &r : rs) if (r.key == key) return r; return Row{}; };
        const auto has = [&](const char *, const Values &v, const char *key) { return !find(every(v), key).key.empty(); };
        const auto shows = [&](const char *, const Values &v, const char *key) {
            for (const auto &page : all_rows(v)) if (!find(usable(page), key).key.empty()) return true;
            return false;
        };
        for (const std::string rt : { "maps", "yes" }) {
            const Values v = { { "ready", "1" }, { "sun", "1" }, { "sun_own", "1" }, { "state_rt", rt },
                               { "sun_maps", rt == "yes" ? "1" : "0" }, { "sun_bounce", "1" }, { "lamps_own", "1" }, { "ao", "1" }, { "traced", "1" } };
            CHECK(!shows("light", v, "sun_bounce") && !shows("brightness", v, "glow_light") && !shows("light", v, "lamps_own"));
            CHECK(has("light", v, "lamps_far") && !find(every(v), "lamps_far").off && has("light", v, "sun_own"));
            CHECK(!shows("brightness", v, "traced_bodies") && !shows("shadows", v, "ao"));
            CHECK(has("shadows", v, "sun_darkness") && !find(every(v), "sun_darkness").off);
            CHECK(find(every(v), "ao_view").off && find(every(v), "view").items.size() == 9);
            CHECK(has("brightness", v, "cave_light") && !find(every(v), "cave_light").off && !find(every(v), "shaft_strength").off);
            // (the choice says so when it is not what the card runs)
            bool told = false;
            for (const Row &r : rows("top", v)) told |= r.kind == Kind::State && r.label.find("not supported by this GPU") != std::string::npos;
            CHECK(told == (rt == "maps"));
        }
        for (const char *rt : {"yes", "maps", "no"}) {
            const Values off = { {"state_rt", rt}, {"sun", "0"}, {"cel", "1"}, {"lamps_own", "1"} };
            CHECK(!find(every(off), "cel").off && !find(every(off), "cel_outline").off);
            CHECK(!shows("effects", off, "gear_shine"));
            CHECK(find(every(off), "lamps_far").off);
            CHECK(find(every(off), "shaft_strength").off && find(every(off), "cave_light").off);
            CHECK(find(rows("top", off), "preset").off && !find(rows("top", off), "lighting").off);
        }
        const Values v = { { "ready", "1" }, { "sun", "1" }, { "sun_own", "1" }, { "sun_cutouts", "1" }, { "state_rt", "yes" },
                           { "sun_bounce", "1" }, { "lamps_own", "1" } };
        CHECK(!find(every(v), "sun_bounce").off && !find(every(v), "sun_soft").off);
        CHECK(has("shadows", v, "ao") && !shows("quality", v, "traced_dlss") && has("surfaces", v, "material_maps"));
        // Reflections run with ray tracing too: their rows there, greyed without bounce light, and none
        // under Shadow Maps. Roughness greyed while nothing mirrors.
        for (const char *key : { "traced_shine", "traced_rough", "traced_water" })
            CHECK(has("surfaces", v, key));
        CHECK(!find(every(v), "traced_shine").off && !find(every(v), "traced_water").off);
        CHECK(find(every(v), "traced_rough").off);
        {
            Values shiny = v;
            shiny["traced_shine"] = "0.500";
            CHECK(!find(every(shiny), "traced_rough").off);
        }
        {
            Values without = v;
            without["sun_bounce"] = "0";
            CHECK(find(every(without), "traced_water").off && find(every(without), "traced_shine").off);
            without = v, without["lamps_own"] = "0";   // (no lamp's light is needed to reflect)
            CHECK(!find(every(without), "traced_water").off && !find(every(without), "traced_shine").off);
        }
        {
            Values maps = v;
            maps["sun_maps"] = "1";
            for (const char *key : { "traced_shine", "traced_rough", "traced_water" })
                CHECK(!shows("surfaces", maps, key));
        }
        // Path tracing: what it turns on itself and what it does itself are not there; its own are, and its GI rows are not
        // greyed for a GI switch left off.
        Values pt = v;
        pt["traced"] = "1", pt["sun_bounce"] = "0", pt["lamps_own"] = "0";
        CHECK(!shows("light", pt, "sun_own") && !shows("light", pt, "sun_bounce") && !shows("light", pt, "lamps_own"));
        // (contact shading darkens path tracing's shortcut light: its switch and dials are there and not greyed)
        pt["ao"] = "1";
        for (const char *key : { "ao", "ao_strength", "ao_radius" })
            CHECK(has("shadows", pt, key) && !find(every(pt), key).off);
        CHECK(has("light", pt, "bounce_strength") && !find(every(pt), "bounce_strength").off && !find(every(pt), "lamp_strength").off);
        CHECK(!shows("quality", pt, "traced_dlss") && has("surfaces", pt, "traced_shine"));
        // One upscaling mode: with path tracing the Upscaling tab's modes have no Off (path tracing needs one).
        CHECK(find(every(pt), "dlss").first == 1 && find(every(v), "dlss").first == 0);
        const auto noted = [](const std::vector<Row> &list, const std::string &text) {
            return std::any_of(list.begin(), list.end(), [&](const Row &r) { return r.kind == Kind::State && r.label == text; });
        };
        CHECK(noted(every(pt), "Path Tracing requires DLSS or FSR.") && !noted(every(v), "Path Tracing requires DLSS or FSR."));
        // Path tracing that could not start (the helper's own state): said so, and the lighting that runs instead; nothing
        // while its parts are being made; on a card without rays only the choice's own line (Shadow Maps run there).
        const std::string failed = "Path Tracing failed to start. Using Ray Tracing instead. See xiris-helper.log for details.";
        Values told = pt;
        told["state_rt"] = "yes", told["state_traced"] = "failed";
        CHECK(noted(rows("top", told), failed));
        told["state_traced"] = "starting";
        CHECK(!noted(rows("top", told), failed));
        told["state_rt"] = "maps", told["state_traced"] = "no ray tracing on this graphics card";
        for (const Row &r : rows("top", told))
            CHECK(r.kind != Kind::State || (r.label.find("Path Tracing") == std::string::npos && r.label.find("Not running") == std::string::npos));
        // Soft Shadows and its size side by side in the list.
        const std::vector<Row> shadows = every(v);
        for (size_t i = 0; i + 1 < shadows.size(); ++i)
            if (shadows[i].key == "sun_soft") CHECK(shadows[i + 1].key == "sun_size" && shadows[i + 1].indent == 1);
        // Every setting in view: those once in Fine-tune folds are on their tabs.
        CHECK(has("light", v, "sun_tilt") && has("light", v, "lamps_crystals") && has("display", v, "cutscene_speed"));
        // Shadow maps chosen where the card has none: ray tracing runs, and its rows are there.
        Values ray_only = v;
        ray_only["sun_maps"] = "1";
        ray_only["state_sun_features"] = "1";
        CHECK(has("light", ray_only, "sun_bounce") && !find(every(ray_only), "sun_bounce").off);
        CHECK(find(every(ray_only), "sun_soft").off && find(every(ray_only), "shaft_strength").off);
        CHECK(find(rows("top", ray_only), "lighting").items[1].off && !find(rows("top", ray_only), "lighting").items[2].off);
        CHECK(find(every(v), "view").items.size() == 14 && command("sun_maps", "1") == "sun maps on" && remembered("sun_maps"));
        // The reset mark: a setting away from its default; never on the preset or a check.
        Values moved = v;
        moved["default_sun_darkness"] = "0.300", moved["default_preset"] = "2", moved["preset"] = "3", moved["default_view"] = "0", moved["view"] = "5";
        CHECK(find(every(moved), "sun_darkness").reset && !find(every(v), "sun_darkness").reset);
        CHECK(!find(rows("top", moved), "preset").reset && !find(every(moved), "view").reset);
        CHECK(changed({ { "panel_size", "150" } }, "panel_size") && !changed({ { "panel_size", "100" } }, "panel_size"));
        // The resets: a setting's own; a section's, every setting of it with its own switch, greyed ones too, checks left out.
        using Defaults = std::vector<std::pair<std::string, std::string>>;
        const auto section = [&](const Values &with, const char *title) {
            for (const Row &r : every(with)) if ((r.kind == Kind::Heading || r.head) && r.label == title) return r;
            return Row{};
        };
        {
            Values hdr = v;
            hdr["hdr"] = "0", hdr["hdr_white"] = "300", hdr["default_hdr_white"] = "0", hdr["hdr_sky"] = "2.00", hdr["default_hdr_sky"] = "1.00";
            hdr["sharpen"] = "0.300", hdr["default_sharpen"] = "0.100";   // (outside it)
            const Row h = section(hdr, "HDR (Trial)");
            CHECK(h.head && h.key == "hdr" && !h.reset && h.resets == (std::vector<std::string>{ "hdr", "hdr_white", "hdr_peak", "hdr_sun", "hdr_sky" }));
            CHECK(find(every(hdr), "hdr_white").off && find(every(hdr), "hdr_white").reset && find(every(hdr), "hdr_white").needs == "Requires HDR (Trial)");
            CHECK(defaults_of(h.resets, hdr) == (Defaults{ { "hdr_white", "0" }, { "hdr_sky", "1.00" } }));
        }
        // DLSS 5 holds a preset that moves others: it is not sent, and follows the dials back to its own default.
        {
            Values d = v;
            d["dlss5"] = "1", d["default_dlss5"] = "0", d["dlss5_preset"] = "2", d["default_dlss5_preset"] = "5", d["dlss5_mix"] = "1", d["default_dlss5_mix"] = "0";
            d["dlss5_tone"] = "0.300", d["default_dlss5_tone"] = "1.000", d["dlss5_keep"] = "0.200", d["default_dlss5_keep"] = "0.500";
            d["dlss5_compare"] = "1", d["default_dlss5_compare"] = "0", d["hdr_sky"] = "2.00", d["default_hdr_sky"] = "1.00";
            const Row r = section(d, "DLSS 5 (Trial)");
            CHECK(r.resets.front() == "dlss5" && std::count(r.resets.begin(), r.resets.end(), "dlss5_compare") == 0);
            CHECK(defaults_of(r.resets, d) == (Defaults{ { "dlss5", "0" }, { "dlss5_tone", "1.000" }, { "dlss5_mix", "0" }, { "dlss5_keep", "0.500" } }));
        }
        // A section's own switch is its heading; where the lighting has it always on, the heading is a plain one and the
        // settings stay. Off, the settings under it are not shown, and a section nothing can act on is not there at all.
        {
            Values gi_off = v;
            gi_off["sun_bounce"] = "0";
            const auto light = [&](const Values &with) { return usable(rows("light", with)); };
            CHECK(section(v, "Global Illumination (GI)").head && !find(light(v), "bounce_strength").key.empty());
            CHECK(!find(light(gi_off), "sun_bounce").key.empty() && find(light(gi_off), "bounce_strength").key.empty());
            CHECK(find(every(gi_off), "bounce_strength").needs == "Requires Global Illumination (GI)");
            Values traced = gi_off;
            traced["traced"] = "1";
            CHECK(section(traced, "Global Illumination").kind == Kind::Heading && !find(light(traced), "bounce_strength").key.empty());
            CHECK(find(light(v), "traced_bounces").key.empty() && find(every(v), "traced_bounces").needs == "Requires Path Tracing");
            for (const Row &r : light(v)) CHECK(r.label != "Path Tracing" && !r.off);
            Values maps = v;   // (no ray-traced lamps there: what is left of the page is how far lamps show)
            maps["sun_maps"] = "1";
            const std::vector<Row> lamps = usable(rows("lamps", maps));
            CHECK(!lamps.empty() && lamps[0].kind == Kind::Heading && lamps[0].label == "Distance" && !find(lamps, "lamps_far").key.empty());
            Values off = v;
            off["sun"] = "0";
            // (Lighting Off leaves only Ambient Light on its page: it works with every lighting, the game's own too)
            CHECK(light(off).size() == 1 && light(off)[0].key == "ambient");
            CHECK(usable(rows("sky", off)).empty() && usable(rows("vr", v)).empty() && !usable(rows("preferences", off)).empty());
            off["ambient"] = "1";
            CHECK(!find(light(off), "ambient_level").key.empty());
            off["look"] = "0";   // (and with XIris Graphics off)
            CHECK(!find(light(off), "ambient_level").key.empty() && !find(every(off), "ambient").off);
            off = v, off["sun"] = "0";
            CHECK(find(every(off), "sun_tilt").needs == "Requires XIris lighting. Select a lighting mode in the top bar.");
            off = v, off["look"] = "0";
            CHECK(find(every(off), "sun_tilt").needs == "Requires XIris Graphics" && !usable(rows("display", off)).empty());
            CHECK(find(every(off), "detail").needs == "Requires XIris Graphics" && find(every(off), "hdr").needs == "Requires XIris Graphics" && !find(every(off), "vsync").off);   // (V-Sync stays)
            for (const Row &r : every(off)) CHECK(r.off ? !r.needs.empty() : r.needs.empty());
            off = v, off["dlss"] = "2";
            CHECK(find(every(off), "world").needs.find("Render Scale is controlled") == 0 && find(every(v), "world").needs.empty());
        }
        // The search: by name first, then by help, section and page; every word; greyed settings too; English names in
        // every language; nothing for no words.
        {
            const auto names = [&](const char *words) {
                std::vector<std::string> keys;
                for (const Found &x : search(words, all_rows(v))) keys.push_back(x.row.key);
                return keys;
            };
            const auto lamp = names("Lamp intensity"), dark = names("dark"), bounces = names("  light   BOUNCES ");
            CHECK(!lamp.empty() && lamp[0] == "lamp_strength" && std::count(dark.begin(), dark.end(), "min_light") == 1 && dark[0] == "picture_dark" && dark[1] == "sun_darkness");
            CHECK(!bounces.empty() && bounces[0] == "traced_bounces" && names("").empty() && names("   ").empty() && names("zzzz").empty());
            CHECK(search("water", all_rows(v))[0].page == page_of("surfaces"));
            // ... and by the name a setting had before.
            for (const auto &[old, key] : std::map<std::string, std::string>{ { "Brightness (Paper White)", "hdr_white" }, { "Sun & Moon Path Tilt", "sun_tilt" },
                     { "Sun & Moon Size", "sun_size" }, { "Baked Shading", "paint_shade" }, { "Lamp GI Intensity", "bounce_lamp_strength" }, { "lamp size", "lamp_size" },
                     { "Crystals Give Light", "lamps_crystals" }, { "Flame-First Lamps", "lamps_flames" },
                     { "Lanterns Glow From Within", "lamps_body" }, { "Most Effect Lights", "spell_most" }, { "Material Maps", "material_maps" },
                     { "Water (Trial)", "water" }, { "Line Distance", "cel_fade" }, { "NVIDIA's Skin Mask", "dlss5_automask" },
                     { "XIris's Mixing", "dlss5_mix" }, { "Keep XIris's Lighting", "dlss5_keep" }, { "DLSS 5 Colors", "dlss5_colors" }, { "Keep Bright Lights", "dlss5_lights" },
                     { "Compare: Left Half", "dlss5_compare" }, { "Panel Size", "panel_size" }, { "Hold Sun & Moon", "sun_stage" }, { "Hour", "sun_hour" },
                     { "Speed Up the Day", "sun_run" }, { "Minutes for a Whole Day", "sun_day_minutes" } }) {
                const auto found = names(old.c_str());
                const auto end = found.begin() + (std::min)(found.size(), size_t(2));   // (two: "Hour" is in both held-sun names)
                if (std::find(found.begin(), end, key) == end) { std::printf("FAIL: the search for \"%s\" starts with %s\n", old.c_str(), found.empty() ? "nothing" : found[0].c_str()); return 1; }
                ++checks;
            }
            for (const Found &x : search("a", all_rows(v))) CHECK(x.row.kind != Kind::Heading && x.row.kind != Kind::State && !x.row.head);
        }
        // Cave Brightness, with a line saying what XIris takes the zone to be; path tracing runs in
        // caves too, so its Character Brightness is never greyed for one. The old indoor switch and sliders are gone.
        Values cave = v;
        cave["traced"] = "1", cave["state_zone_kind"] = "cave", cave["state_zone_by"] = "game", cave["state_zone_change"] = "100";
        const auto zone_said = [&](const Values &z, const char *text) {
            for (const Row &r : every(z)) if (r.kind == Kind::State && r.label.find(text) != std::string::npos) return true;
            return false;
        };
        CHECK(!find(every(cave), "traced_bodies").off && !find(every(cave), "cave_light").off &&
              zone_said(cave, "cave (game-defined)"));
        Values turning = cave;
        turning["state_zone_kind"] = "to_outdoors", turning["state_zone_change"] = "40";
        CHECK(zone_said(turning, "Transitioning to outdoor lighting (40% complete)") && !zone_said(turning, "cave ("));
        Values judged = cave;
        judged["state_zone_kind"] = "outdoors", judged["state_zone_by"] = "light";
        CHECK(zone_said(judged, "outdoors (detected by XIris)"));
        Values open_fixed = cave;   // (Al'Taieu: marked fixed, lit as a held sun)
        open_fixed["state_zone_kind"] = "open_fixed";
        CHECK(zone_said(open_fixed, "Al'Taieu") && !zone_said(open_fixed, "cave ("));
        Values dark = cave;
        dark["sun_own"] = "0", dark["state_rt"] = "maps";   // (shadow maps without our own light: nothing for it to keep)
        CHECK(find(every(dark), "cave_light").off && !zone_said(dark, "Zone lighting"));
        CHECK(command("cave_light", "1.5") == "cave light 1.500" && remembered("cave_light") && !remembered("bounce_fill"));
        for (const char *gone : { "lamps_indoors", "lamps_indoor_light", "lamps_indoor_characters" })
            CHECK(!remembered(gone) && command(gone, "1").empty() && !shows("light", v, gone));
        CHECK(!remembered("gear_shine") && !remembered("bounce_ours") && !remembered("bounce_floor") && !remembered("bounce_caves"));
        // Always on now (look_always_on): no row, command or saved value for them; Character AO goes with AO, Lamps &
        // Torches in GI with Indirect Lamp Lighting at 0 %, Show Baked Shading with Original Surface Shading at 0 %.
        // So are the ones kept at their starting values (foliage shadows, covered areas, the lamp fixes, GI's speed, path
        // tracing's sky) and the game's daylight layers (by the lighting). The Experimental tab, which held only those, now
        // holds the trials: Realistic Light Sources, there and not on the Light tab, greyed without Ray-Traced Lamps.
        for (const char *k : { "sun_characters", "bodies_pixel", "lamps_marked", "sun_layers", "bounce_lamps", "ao_bodies",
                               "sun_cutouts", "plant_self", "sun_all", "bounce_speed", "lamps_place", "lamps_add", "lamps_single",
                               "lamps_models", "traced_sky", "traced_dome", "sun_layers_drawn" }) {
            CHECK(!remembered(k) && command(k, "1").empty());
            for (const char *page : { "light", "shadows", "surfaces", "quality", "checks", "effects" })
                CHECK(!shows(page, v, k) && !shows(page, pt, k));
        }
        // Show Baked Shading is still a typed check ("sun paint off"): the panel knows its command from the settings' table,
        // and has no row for it and saves nothing (Baked Shading at 0 % is the panel's way to it).
        CHECK(!remembered("scenery_paint") && command("scenery_paint", "0") == "sun paint off");
        for (const char *page : { "light", "shadows", "surfaces", "quality", "checks", "effects" })
            CHECK(!shows(page, v, "scenery_paint") && !shows(page, pt, "scenery_paint"));
        CHECK(has("lamps", v, "lamps_flames"));
        {
            Values no_lamps = v;
            no_lamps["lamps_own"] = "0";
            CHECK(find(every(no_lamps), "lamps_flames").off && find(every(no_lamps), "lamps_flames").needs == "Requires Ray-Traced Lamps" && command("lamps_flames", "1") == "lamps flames on");
        }
        // DLSS 5, a trial: its switch and five dials on the Experimental tab, remembered, each with its command; never greyed
        // for the lighting (any card's rule), greyed with its reason where it cannot run, its dials greyed while it is off.
        for (const char *k : { "dlss5", "dlss5_look", "dlss5_amount", "dlss5_tone", "dlss5_detail", "dlss5_skin", "dlss5_size", "dlss5_keep",
                               "dlss5_colors", "dlss5_lights", "dlss5_brighten", "dlss5_darken", "dlss5_characters", "dlss5_effects", "dlss5_sky",
                               "dlss5_mix", "dlss5_automask", "dlss5_model", "dlss5_passes" })
            CHECK(has("dlss5", v, k) && remembered(k));
        // NVIDIA's own four dials stop where the renderer does: Amount at 800 % (as far as its file gives a picture), Light
        // and Color at 300 %, Detail at 150 %, Faces and Skin at 400 %; our own tools are shares, to 100 %.
        CHECK(find(every(v), "dlss5_amount").hi == 800 && find(every(v), "dlss5_tone").hi == 300 &&
              find(every(v), "dlss5_detail").hi == 150 && find(every(v), "dlss5_skin").hi == 400 &&
              find(every(v), "dlss5_amount").hi == xi12::native::look_dlss5_top * 100 &&
              find(every(v), "dlss5_tone").hi == xi12::native::look_dlss5_tone_top * 100 &&
              find(every(v), "dlss5_detail").hi == xi12::native::look_dlss5_detail_top * 100 &&
              find(every(v), "dlss5_skin").hi == xi12::native::look_dlss5_skin_top * 100 &&
              find(every(v), "dlss5_keep").hi == 100 && command("dlss5_amount", "8") == "dlss5 amount 8.000");
        // Its model, NVIDIA's own skin mask and our own mixing: each a setting with its command; the preset NVIDIA's Own.
        CHECK(command("dlss5_model", "0") == "dlss5 model default" && command("dlss5_model", "1") == "dlss5 model a" &&
              command("dlss5_model", "4") == "dlss5 model d" && command("dlss5_automask", "0") == "dlss5 automask off" &&
              command("dlss5_mix", "1") == "dlss5 mix on" && command("dlss5_mix", "0") == "dlss5 mix off" &&
              command("dlss5_preset", "4") == "dlss5 preset nvidia" && command("dlss5_preset", "2") == "dlss5 preset balanced" &&
              command("dlss5_preset", "5") == "dlss5 preset full" && command("dlss5_passes", "2") == "dlss5 passes 2.000" &&
              find(every(v), "dlss5_passes").items.size() == 4 && find(every(v), "dlss5_preset").items.size() == 5);
        // ... its preset (remembered before the three dials it sets, which then say what they were) and the compare view (a check) too.
        CHECK(has("experimental", v, "dlss5_preset") && remembered("dlss5_preset") && has("experimental", v, "dlss5_compare") &&
              !remembered("dlss5_compare") && find(every(v), "dlss5_compare").check);
        CHECK(command("dlss5_preset", "1") == "dlss5 preset faithful" && command("dlss5_preset", "3") == "dlss5 preset strong" &&
              command("dlss5_size", "0") == "dlss5 size full" && command("dlss5_size", "3") == "dlss5 size performance" &&
              command("dlss5_keep", "0.5") == "dlss5 keep 0.500" && command("dlss5_colors", "1") == "dlss5 colors 1.000" &&
              command("dlss5_lights", "0") == "dlss5 lights off" && command("dlss5_brighten", "0.25") == "dlss5 brighten 0.250" &&
              command("dlss5_darken", "1") == "dlss5 darken 1.000" && command("dlss5_characters", "0") == "dlss5 characters 0.000" &&
              command("dlss5_effects", "0.5") == "dlss5 effects 0.500" && command("dlss5_sky", "0.5") == "dlss5 sky 0.500" &&
              command("dlss5_compare", "1") == "dlss5 compare on");
        CHECK(command("dlss5", "1") == "dlss5 on" && command("dlss5", "0") == "dlss5 off" && command("dlss5_look", "2") == "dlss5 look cinematic" &&
              command("dlss5_amount", "0.5") == "dlss5 amount 0.500" && command("dlss5_tone", "0.3") == "dlss5 tone 0.300" &&
              command("dlss5_detail", "0.7") == "dlss5 detail 0.700" && command("dlss5_skin", "0") == "dlss5 skin 0.000");
        {
            Values n = v;
            n["sun"] = "0", n["dlss5"] = "0";
            CHECK(!find(every(n), "dlss5").off && find(every(n), "dlss5_skin").off);
            n["dlss5"] = "1", n["state_dlss5"] = "on", n["dlss5_automask"] = "1", n["dlss5_mix"] = "0";
            CHECK(!find(every(n), "dlss5_skin").off && !find(every(n), "dlss5_amount").off);
            // Faces and Skin works only through NVIDIA's own skin mask (in NVIDIA's file itself); our own tools only with
            // our own mixing on, and none of NVIDIA's dials waits for it.
            n["dlss5_automask"] = "0";
            CHECK(find(every(n), "dlss5_skin").off && !find(every(n), "dlss5_detail").off);
            CHECK(find(every(n), "dlss5_skin").needs == "Requires NVIDIA Skin Mask");
            n["dlss5_automask"] = "1";
            for (const char *k : { "dlss5_keep", "dlss5_colors", "dlss5_brighten", "dlss5_darken", "dlss5_characters", "dlss5_effects", "dlss5_sky", "dlss5_lights" })
                CHECK(find(every(n), k).off && find(every(n), k).indent == 1);
            for (const char *k : { "dlss5_amount", "dlss5_tone", "dlss5_detail", "dlss5_look", "dlss5_model", "dlss5_size", "dlss5_preset", "dlss5_mix", "dlss5_compare" })
                CHECK(!find(every(n), k).off);
            CHECK(find(every(n), "dlss5_characters").needs == "Requires Custom Blending");
            n["dlss5_mix"] = "1";
            // The share characters take is told only where our own lighting draws.
            CHECK(find(every(n), "dlss5_characters").needs == "Requires XIris lighting. Select a lighting mode in the top bar.");
            CHECK(find(every(n), "dlss5_characters").off && !find(every(n), "dlss5_effects").off &&
                  !find(every(n), "dlss5_sky").off && !find(every(n), "dlss5_keep").off);
            n["sun"] = "1";
            CHECK(!find(every(n), "dlss5_characters").off);
            n["sun"] = "0";
            bool active = false, why = false;
            for (const Row &r : every(n)) active = active || (r.kind == Kind::State && r.label == "Active.");
            n["state_dlss5_available"] = "no", n["state_dlss5_why"] = "no file";
            for (const Row &r : every(n))
                why = why || (r.kind == Kind::State && r.label == "DLSS 5 unavailable: no file");
            CHECK(active && why && find(every(n), "dlss5").off && find(every(n), "dlss5_amount").off);
            // (its page says why, so the missing file can be added; on another maker's card there is no such page)
            CHECK(!usable(rows("dlss5", n)).empty());
            n["state_dlss5_why"] = "NVIDIA GPU required";
            CHECK(usable(rows("dlss5", n)).empty());
            for (const Found &x : search("dlss 5", all_rows(n))) CHECK(x.row.key.rfind("dlss5", 0) != 0);   // (nor does the search find it)
            n["state_dlss5_why"] = "no file", n["state_vr"] = "1";
            CHECK(find(every(n), "dlss5").off);
        }
        CHECK(has("surfaces", v, "water") && command("water", "1") == "water on" &&
              command("water", "0") == "water off" && remembered("water"));
        // The living sky, not finished: on no page; what was picked stays kept.
        for (const char *key : { "sky_living", "sky_colour", "sky_glow", "sky_sunlight", "sky_tint" })
        {
            const std::vector<Row> all = every(v);
            CHECK(remembered(key) && std::none_of(all.begin(), all.end(), [&](const Row &r) { return r.key == key; }));
        }
        CHECK(command("sky_colour", "1.5") == "sky colour 1.500" && command("sky_glow", "0") == "sky glow 0.000" &&
              command("sky_sunlight", "2") == "sky sunlight 2.000" &&
              command("sky_tint", "0.5") == "sky tint 0.500");
        CHECK(has("light", v, "bounce_lamp_strength") && find(every(v), "bounce_lamp_strength").indent == 0);
        // Effect Lighting: its switch and the button to its window on the Light tab; each group's strength, whose effects
        // light, its range and most lights in the window, greyed with the switch off.
        {
            const Values v = { { "ready", "1" }, { "sun", "1" }, { "sun_own", "1" }, { "state_rt", "yes" }, { "lamps_own", "1" },
                               { "effect_light", "1" } };
            CHECK(has("effects", v, "effect_light"));
            Values fx_off = v;
            fx_off["effect_light"] = "0";
            for (const char *k : { "spell_light", "ability_light", "skill_light", "monster_light", "pet_light", "item_light", "craft_light",
                                   "weapon_light", "emote_light", "effect_mine", "effect_players", "effect_others", "spell_reach", "spell_most" }) {
                CHECK(has("effect_lights", v, k) && !find(every(v), k).off && find(every(fx_off), k).off);
                CHECK(remembered(k) && !command(k, "1").empty());
            }
            CHECK(command("effect_light", "0") == "lamps effects off" && command("ability_light", "0.5") == "lamps abilities 0.500" &&
                  command("effect_others", "0") == "lamps fromothers off");
        }
        // Enhanced Sun & Moon Lighting: a switch under shadow maps alone, on under ray tracing whatever was saved (nothing
        // greyed for it there); Shadow Strength only under shadow maps with it off.
        CHECK(!shows("light", v, "sun_own") && !shows("light", v, "sun_strength"));
        Values own_off = v;
        own_off["sun_own"] = "0";
        CHECK(!shows("light", own_off, "sun_own") && !find(every(own_off), "lamps_far").off && !find(every(own_off), "sun_darkness").off);
        Values maps = v;
        maps["sun_maps"] = "1";
        CHECK(has("light", maps, "sun_own") && !shows("light", maps, "sun_strength"));
        maps["sun_own"] = "0";
        CHECK(has("light", maps, "sun_own") && has("light", maps, "sun_strength") && !find(every(maps), "sun_strength").off);
        // The legends: Surface Normals' colors and the material classes' under Material Map Coverage.
        const auto said = [&](const char *page, const Values &with, const char *text) {
            bool there = false;
            for (const Row &r : rows(page, with)) there |= r.kind == Kind::State && r.label.find(text) != std::string::npos;
            return there;
        };
        // The panel pairs the background limits. No dropdown index goes into a character file or renderer command.
        Values rates = { { "state_timing", "on" }, { "state_smooth", "53 of 53" }, { "fps_limit", "60" },
                         { "fps_background", "15" }, { "render_fps", "20" }, { "render_background", "1" } };
        const auto display_rows = rows("display", rates);
        const Row bg = find(display_rows, "fps_background");
        CHECK(find(display_rows, "fps_limit").label == "Max FPS" && bg.label == "Background FPS");
        CHECK(!has("display", rates, "render_fps") && !has("display", rates, "render_background"));
        CHECK(said("display", rates, "53 of 53") && bg.help.find("pause XIris Graphics") != std::string::npos);
        CHECK(bg.none == "Custom" && bg.items.size() == 8 && !bg.reset);
        const auto selected = [&](bool start = false) {
            const int i = background_choice(rates, start);
            return i < 0 ? bg.none : bg.items.at(i).label;
        };
        CHECK(selected() == "Multibox");
        const std::vector<std::string> labels = { "Same as Max FPS", "5 FPS", "10 FPS", "15 FPS", "30 FPS", "60 FPS",
                                                 "Multibox", "Multibox (Faster Response)" };
        const int updates[] = { 0, 5, 10, 15, 30, 60, 15, 30 };
        for (size_t i = 0; i < labels.size(); ++i) {
            const auto pair = background_keys(int(bg.items.at(i).value));
            CHECK(pair == (Defaults{ { "fps_background", std::to_string(updates[i]) }, { "render_background", i < 6 ? "0" : "1" } }));
            for (const auto &[k, x] : pair) rates[k] = x;
            CHECK(selected() == labels[i] && rates.at("render_fps") == "20");
        }
        rates["default_render_background"] = "0", rates["default_render_fps"] = "0";
        CHECK(selected(true) == "30 FPS" && find(rows("display", rates), "fps_background").reset);
        const auto keys = section(rates, "Frame Rate").resets;
        CHECK(defaults_of(keys, rates) == (Defaults{ { "render_background", "0" } }));
        rates.erase("default_render_background");
        rates["default_fps_background"] = "15";
        CHECK(selected(true) == "Multibox" && selected() == "Multibox (Faster Response)");
        rates["render_background"] = "2";
        CHECK(selected() == "Custom" && selected(true) == "Custom" && background_keys(background_choice(rates)).empty());
        rates["default_render_background"] = "1";
        CHECK(selected(true) == "Multibox" && defaults_of(keys, rates) == (Defaults{ { "fps_background", "15" }, { "render_background", "1" } }));
        rates["fps_background"] = "22", rates["render_background"] = "0";
        CHECK(selected() == "Custom");
        rates["fps_background"] = "0", rates["render_background"] = "1";
        CHECK(selected() == "Custom");
        rates["state_timing"] = "off";
        CHECK(said("display", rates, "timing is unavailable") && find(rows("display", rates), "fps_background").off);
        Values normals = pt, classes = v;
        normals["traced_view"] = "6", classes["material_check"] = "1";
        CHECK(said("checks", normals, "Purple = floors") && !said("checks", pt, "Purple = floors"));
        CHECK(said("checks", classes, "terracotta = ceramic") && !said("checks", v, "terracotta = ceramic"));
    }

    wchar_t temp[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, temp));
    const std::filesystem::path root = std::filesystem::path(temp) / (L"xi12-panel-" + std::to_wstring(GetCurrentProcessId()));
    const auto settings = root / L"xiris" / L"settings", characters = settings / L"characters";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    init(nullptr, root.wstring());
    CHECK(std::filesystem::is_directory(characters));
    // Nothing shows and nothing is sent before anyone logs in.
    CHECK(frame() == nullptr && sent.empty());
    CHECK(!character_applied());   // (the look is XIris's start look until someone has)
    // A change before login applies, and is not the character's. At login: the start values first (so that change is
    // gone, as it is at the next start), then only what is not so already (sharpen 0.5 is; the renderer reports 0.500),
    // never what is not a setting.
    CHECK(command("cel on") == 1);
    write(characters / L"Zulu.txt", "dlss=2\nsharpen=0.5\nbogus=1\nworld=abc\n");
    CHECK(command("character Zulu") == 1);
    CHECK(!character_applied());   // (named, their settings not sent yet)
    CHECK(frame() == nullptr);
    CHECK(character_applied());
    CHECK(sent == (std::vector<std::string>{ "cel on", "defaults", command("dlss", "2") }));
    // A name that cannot be a file's is refused.
    CHECK(command("character ../Zulu") == 0 && command("character ") == 0);
    // A name Windows keeps for a device (Con, Aux, Nul, Prn, Com1 ... in any case; Windows 10 reads Con.txt as the console):
    // the file is Con_.txt, read and written as Con's. A Nul.txt that Windows 11 let be saved before is moved to Nul_.txt.
    const auto listed = [&](const wchar_t *file) {   // (a file really there: Windows 10 answers for Con.txt too)
        for (const auto &e : std::filesystem::directory_iterator(characters)) if (e.path().filename() == file) return true;
        return false;
    };
    write(characters / L"Con_.txt", "dlss=3\n");
    sent.clear();
    CHECK(command("character cON") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("dlss", "3") }));
    command("fps");
    CHECK(xi12::panel::frame(1920, 1080, false) == nullptr);
    command("fps"), frame();
    CHECK(read(characters / L"Con_.txt").find("show_fps=0") != std::string::npos && !listed(L"cON.txt") && !listed(L"Con.txt"));
    write(characters / L"Nul.txt", "dlss=1\n");
    if (listed(L"Nul.txt")) {   // (Windows 11)
        sent.clear();
        CHECK(command("character Nul") == 1);
        frame();
        CHECK(sent == (std::vector<std::string>{ "defaults", command("dlss", "1") }) && listed(L"Nul_.txt") && !listed(L"Nul.txt"));
    }
    // With no add-on the game's own word names the character (in_world), each with their own settings.
    write(characters / L"Anna.txt", "dlss=2\n");
    write(characters / L"Bert.txt", "dlss=3\n");
    const auto world = [&](uint32_t id, const char *name) { sent.clear(); in_world(id, name); frame(); };
    const std::vector<std::string> anna{ "defaults", command("dlss", "2") }, bert{ "defaults", command("dlss", "3") };
    world(9, "Nul"), world(0, "");   // (whom the commands above named: in the world, then gone)
    CHECK(sent.empty());
    world(1, "");      // (in the world, the name not there yet)
    CHECK(sent.empty());
    world(1, "Anna");
    CHECK(sent == anna);
    world(1, "Anna");
    CHECK(sent.empty());
    world(0, ""), world(1, "Anna");   // zoning: nothing sent again
    CHECK(sent.empty());
    world(0, ""), world(2, "Bert");   // another character: theirs, and a change is kept for them alone
    CHECK(sent == bert);
    command("cel on"), frame();
    CHECK(read(characters / L"Bert.txt").find("cel=1") != std::string::npos && read(characters / L"Anna.txt") == "dlss=2\n");
    write(characters / L"Bert.txt", "dlss=3\n");
    world(0, ""), world(1, "Anna");   // and back
    CHECK(sent == anna);
    // An add-on's name goes before the game's (one changed on the screen, say), given before the world or in it ...
    world(0, ""), command("character Bert"), frame();
    CHECK(sent == bert);
    world(2, "Someone");
    CHECK(sent.empty());
    world(0, ""), world(1, "Someone"), sent.clear();
    command("character Anna"), frame();
    CHECK(sent == anna);
    world(1, "Someone");
    CHECK(sent.empty());
    // ... for that character only: with the add-on unloaded since, the next one is named by the game.
    world(0, ""), world(2, "Bert");
    CHECK(sent == bert);
    in_world(0, "");
    // Path tracing's Character Brightness saved under its older name, before it took in the sun's share: that 1.3 is
    // today's 1, so a saved 1.5 comes over as 1.5 / 1.3 and the character looks as it did.
    sent.clear();
    write(characters / L"Tora.txt", "traced_characters=1.5\n");
    CHECK(command("character Tora") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", "traced characters 1.154" }));
    // Older files: Sharpening's old start (30 %) moves to the new one (before format 2). Path tracing's own upscaling mode
    // (before format 3) becomes the Upscaling tab's where path tracing is chosen, and is read no more elsewhere.
    sent.clear();
    write(characters / L"Iris.txt", "sharpen=0.3\ntraced_dlss=0\n");
    CHECK(command("character Iris") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("sharpen", "0.1") }));
    sent.clear();
    write(characters / L"Iris.txt", "format=2\nsharpen=0.3\ntraced_dlss=1\n");
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Iris") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("sharpen", "0.3") }));
    write(characters / L"Iris.txt", "format=2\ntraced=1\ndlss=1\ntraced_dlss=3\n");
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Iris") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("traced", "1"), command("dlss", "3") }));
    write(characters / L"Iris.txt", "format=2\ntraced=1\nsun_maps=1\ndlss=1\ntraced_dlss=3\n");   // (Shadow Maps chosen: kept)
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Iris") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("sun_maps", "1"), command("traced", "1"), command("dlss", "1") }));
    // Lamps & Torches in GI saved off comes over as Indirect Lamp Lighting at 0 %; the settings the lighting always has now
    // (look_always_on), saved by 1.0.13 away from what it has, are read no more and change nothing else.
    write(characters / L"Juno.txt", "format=2\nbounce_lamps=0\nbounce_lamp_strength=1.5\nsun_characters=0\nao_bodies=0\n");
    sent.clear();
    CHECK(command("character Juno") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("bounce_lamp_strength", "0") }));
    const char *gone = "sun_cutouts=0\nsun_characters=0\nsun_layers=0\nsun_layers_drawn=1\nsun_all=0\nplant_self=0.25\nbodies_pixel=0\n"
                       "ao_bodies=0\nbounce_lamps=1\nbounce_speed=0.05\nlamps_marked=0\nlamps_place=0\nlamps_add=0\nlamps_single=0\n"
                       "lamps_models=0\ntraced_sky=0.25\ntraced_dome=0\n";
    const std::string look = "format=2\nsharpen=0.25\ntraced=1\nbounce_lamp_strength=0.93\nlamp_reach=1.5\nao_strength=0.5\n";
    std::vector<std::string> with, without;
    write(characters / L"Juno.txt", (look + gone).c_str());
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Juno") == 1);
    frame();
    with = sent;
    write(characters / L"Juno.txt", look.c_str());
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Juno") == 1);
    frame();
    without = sent;
    CHECK(with == without && with.size() > 4);
    // ... nor from a settings code.
    CHECK(from_code(to_code({ { "sharpen", "0.25" } }, 3) + ";sun_cutouts=0;plant_self=0.25;traced_sky=0.25;ao_bodies=0;bounce_speed=0.05") ==
          "format=3\nsharpen=0.25\n");
    // Spell & Ability Lighting saved before Effect Lighting's groups (format 3) stays the strength of each group it covered;
    // Weapon Glow Lighting stays its own. From format 4 Spells is Spells alone.
    write(characters / L"Juno.txt", "format=3\nspell_light=0.5\nweapon_light=2\n");
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Juno") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("spell_light", "0.5"), command("ability_light", "0.5"),
        command("skill_light", "0.5"), command("monster_light", "0.5"), command("pet_light", "0.5"), command("craft_light", "0.5"),
        command("weapon_light", "2") }));
    write(characters / L"Juno.txt", "format=4\nspell_light=0.5\n");
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Juno") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", command("spell_light", "0.5") }));
    // Volumetric Lighting's switch, saved before its 0 % was its off (format 4): off is 0 %, on keeps its strength, and
    // without the switch the preset says (off below High). A settings code of then is read the same way.
    for (const auto &[older, strength] : std::vector<std::pair<std::string, std::string>>{ { "shafts=0\nshaft_strength=0.7\n", "0" },
             { "shafts=1\nshaft_strength=0.7\n", "0.7" }, { "shafts=1\n", "0.5" }, { "shaft_strength=0.7\n", "" },
             { "preset=2\nshaft_strength=0.7\n", "" }, { "preset=3\nshaft_strength=0.7\n", "0.7" } }) {
        write(characters / L"Juno.txt", ("format=4\n" + older).c_str());
        command("character Zulu"), frame(), sent.clear();
        CHECK(command("character Juno") == 1);
        frame();
        std::string was;
        for (const std::string &line : sent) if (line.rfind("shafts strength", 0) == 0) was = line;
        CHECK(was == (strength.empty() ? "" : command("shaft_strength", strength)));
    }
    CHECK(from_code("XIris:format=4;shafts=0") == "format=4\nshafts=0\n" && !remembered("shafts"));
    // DLSS 5's dials saved at 800 % (before their tops): sent as saved, never dropped, so the renderer takes each at its
    // top (look-settings-test) with the rest of the look; a settings code carries them the same way.
    write(characters / L"Juno.txt", "format=4\ndlss5_tone=8.000\ndlss5_detail=8.000\ndlss5_skin=8.000\n");
    command("character Zulu"), frame(), sent.clear();
    CHECK(command("character Juno") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "defaults", "dlss5 tone 8.000", "dlss5 detail 8.000", "dlss5 skin 8.000" }));
    CHECK(from_code("XIris:format=3;dlss5_tone=8;dlss5_detail=8;dlss5_skin=8") == "format=3\ndlss5_tone=8\ndlss5_detail=8\ndlss5_skin=8\n");
    // Every setting shown can be kept on Home.
    for (const auto &page : all_rows(Values(start_values.begin(), start_values.end()))) for (const Row &r : page)
        if (!r.key.empty()) CHECK(pinnable(r.group_id, r.head ? "*" : r.key));
    // Another character: the start values first, then theirs.
    sent.clear();
    write(characters / L"Yuki.txt", "aniso=4\n");
    write(characters / L"Yuki.txt.home", "display.vsync 1 vsync\nlight.sun_darkness 0 *\nlamps.lamps_crystals 0 lamps_plants\nvr.vr_dlss 1 gone vr_edge\n");
    CHECK(command("character Yuki") == 1);
    frame();
    CHECK(sent.size() == 2 && sent[0] == "defaults" && sent[1] == command("aniso", "4"));
    // The game makes its graphics device again: the renderer is back at its start values, and the character's are sent again.
    sent.clear();
    renderer = start_values;
    shutdown();
    init(nullptr, root.wstring());
    frame();
    CHECK(sent == std::vector<std::string>{ command("aniso", "4") });
    // The panel's size is the player's: made larger it stays so, page after page, and another Panel Scale takes it along.
    {
        const auto size = [] { ImGuiWindow *w = ImGui::FindWindowByName("###xiris_panel"); return w ? w->Size : ImVec2(); };
        CHECK(command("") == 1);
        frame(), frame();
        CHECK(size().x == 1100 && size().y == 730);
        ImGui::SetWindowSize("###xiris_panel", ImVec2(1000, 800));
        for (const Tab &t : pages()) command(t.word.c_str()), frame(), frame();
        CHECK(size().x == 1000 && size().y == 800);
        // /xiris find: the search from the chat (the only way in where the keyboard cannot be followed, as here).
        CHECK(command("find lamp intensity") == 1);
        frame(), frame();
        bool found = false;
        for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows) found |= w->WasActive && std::strstr(w->Name, "##xiris_page") && w->ContentSize.y > 0;
        CHECK(found);
        // A switched-off section's card is its title line alone, with the same space above and under it.
        command("cel"), frame(), frame(), frame();
        bool centred = false;
        for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows)
            centred |= w->WasActive && std::strstr(w->Name, "/cel.") && w->ContentSize.y == ImGui::GetFrameHeight();
        CHECK(centred);
        // Home opens on its own, outside the numbered settings pages.
        command("home"), frame(), frame();
        ImGuiWindow *left = nullptr, *right = nullptr, *empty = nullptr, *partly = nullptr;
        for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows) {
            if (!w->WasActive) continue;
            if (std::strstr(w->Name, "/light.sun_darkness")) left = w;
            if (std::strstr(w->Name, "/display.vsync")) right = w;
            if (std::strstr(w->Name, "/lamps.lamps_crystals")) empty = w;
            if (std::strstr(w->Name, "/vr.vr_dlss")) partly = w;
        }
        CHECK(left && right && left->Pos.x < right->Pos.x);
        CHECK(!empty && partly);   // (a card whose only setting was removed is gone; one with a setting left stays)
        ImGui::SetWindowSize("###xiris_panel", ImVec2(560, 600));
        frame(), frame(), frame();
        CHECK(left && right && left->Pos.x == right->Pos.x && left->Pos.y > right->Pos.y);
        ImGui::SetWindowSize("###xiris_panel", ImVec2(1000, 800));
        command("display"), frame();
        command("hide");
        CHECK(frame() == nullptr);
    }
    // The FPS counter: the panel's own (never sent), saved with the character's settings.
    sent.clear();
    CHECK(command("fps") == 1);
    CHECK(frame() != nullptr);
    CHECK(read(characters / L"Yuki.txt") == "format=5\naniso=4\nshow_fps=1\n" && sent.empty());
    command("fps");
    CHECK(frame() == nullptr && read(characters / L"Yuki.txt") == "format=5\naniso=4\nshow_fps=0\n");
    // Windower forwards the text after //xiris as a panel command. All four limits
    // use the native setting, persist separately, and never toggle the panel.
    {
        CHECK(command("character Robin") == 1);
        CHECK(frame() == nullptr);
        sent.clear();
        const std::vector<std::string> expected = {"fps 60", "fps render 20", "fps renderbg 1", "fps background 15"};
        for (const auto &line : expected) CHECK(command(line.c_str()) == 1);
        CHECK(frame() == nullptr && sent == expected);
        const auto saved_rates = read(characters / L"Robin.txt");
        for (const char *key : {"fps_limit=60\n", "render_fps=20\n", "fps_background=15\n", "render_background=1\n"})
            CHECK(saved_rates.find(key) != std::string::npos);
        sent.clear();
        for (const char *bad : {"fps background", "fps render", "fps renderbg", "fps background 4", "fps 19",
                                "fps 1001", "fps unknown", "fps background screen", "fps renderbg -1", "fps render 1",
                                "fps background 15 extra", "fps background 15x", "fps 0", "fps renderbg 1.2"})
            CHECK(command(bad) == 1);
        CHECK(frame() == nullptr && sent.empty() && read(characters / L"Robin.txt") == saved_rates);
        command("character Yuki"), frame();
        sent.clear();
        command("character Robin"), frame();
        for (const auto &line : expected) CHECK(std::find(sent.begin(), sent.end(), line) != sent.end());
        sent.clear();
        for (const char *line : {"fps screen", "fps render off", "fps renderbg 0", "fps background off",
                                 "fps background 30", "fps off"}) command(line);
        CHECK(frame() == nullptr && sent == (std::vector<std::string>{
            "fps screen", "fps render off", "fps renderbg off", "fps background off", "fps background 30", "fps off"}));
        command("character Yuki"), frame();
        CHECK(read(characters / L"Yuki.txt") == "format=5\naniso=4\nshow_fps=0\n");
    }
    // Settings from the chat (issue 80): sent as their rows send them and kept for the character, the panel left shut. A
    // tab's word alone still opens the panel on it; anything else after a setting's word is no setting.
    sent.clear();
    for (const char *w : { "off", "graphics on", "cel on", "pt off", "preset low", "preset off", "hdr on" }) CHECK(command(w) == 1);
    CHECK(frame() == nullptr);
    // Off is the Lighting choice's, sent and kept as its switches: the preset before it stays saved, for when the lighting is
    // switched on again.
    CHECK(sent == (std::vector<std::string>{ "off", "on", "cel on", "traced off", "preset low", "traced off", "sun off", "hdr on" }));
    for (const char *kept : { "look=1\n", "cel=1\n", "traced=0\n", "preset=1\n", "sun=0\n", "hdr=1\n" }) CHECK(read(characters / L"Yuki.txt").find(kept) != std::string::npos);
    // What the presets leave is the same after a restart (here another character and back: the file is read again, and
    // sent over the start values). Under Off the last preset's values stay: Sun & Moon Shadows switched on brings it back.
    const auto restarted = [&](const char *who, std::initializer_list<const char *> picks) {
        for (const char *w : picks) command(w);
        frame();
        const auto before = renderer;
        command("character Zulu");
        frame();
        command((std::string("character ") + who).c_str());
        frame();
        return renderer == before;
    };
    CHECK(restarted("Yuki", { "preset high", "preset off" }) && renderer["sun"] == "0" && renderer["lamps_far"] == "3");
    CHECK(restarted("Yuki", { "preset low", "preset off", "preset ultra" }) && renderer["sun"] == "1" && renderer["lamps_far"] == "5");
    CHECK(command("character Vega") == 1);   // (no settings yet: Off alone leaves the start values under it)
    CHECK(restarted("Vega", { "preset off" }) && read(characters / L"Vega.txt") == "format=5\ntraced=0\nsun=0\n" && renderer["lamps_far"] == "2");
    // Path tracing from the chat is the Lighting choice's: the sun on, shadow maps off, path tracing on.
    sent.clear();
    CHECK(command("pt on") == 1);
    frame();
    CHECK(sent == (std::vector<std::string>{ "sun maps off", "sun on", "traced on" }));
    command("pt off"), frame();
    write(characters / L"Uma.txt", "preset=3\nsun=1\n");   // (the file as High, Off, then Sun & Moon Shadows ticked leave it)
    CHECK(command("character Uma") == 1);
    frame();
    CHECK(renderer["sun"] == "1" && renderer["lamps_far"] == "3");
    CHECK(command("character Yuki") == 1);
    frame();
    sent.clear();
    command("pt");
    CHECK(frame() != nullptr && sent.empty());
    command("cel maybe");
    CHECK(frame() == nullptr && sent.empty());
    // Ambient Light from the chat: "ambient" alone flips what the renderer has now (one key bind switches it), "ambient on"
    // and "off" set it; kept for the character, the panel left shut.
    sent.clear();
    for (const char *w : { "ambient", "ambient", "ambient on", "ambient off", "ambient" }) CHECK(command(w) == 1);
    CHECK(frame() == nullptr);
    CHECK(sent == (std::vector<std::string>{ "ambient on", "ambient off", "ambient on", "ambient off", "ambient on" }));
    CHECK(read(characters / L"Yuki.txt").find("ambient=1\n") != std::string::npos);
    command("ambient off"), frame();
    sent.clear();
    // An add-on's folder: each file not here yet comes over; one here already stays as it is.
    write(root / L"old" / L"settings.txt", "dlss=3\nframegen=1\nsharpen=0.25\n");
    write(root / L"old" / L"characters" / L"Xan.txt", "dlss=1\n");
    write(root / L"old" / L"characters" / L"Zulu.txt", "dlss=4\n");
    write(root / L"old" / L"characters" / L"not a name.txt", "dlss=4\n");
    CHECK(command(("import " + (root / L"old").string()).c_str()) == 1);
    frame();
    CHECK(read(settings / L"settings.txt") == "dlss=3\nframegen=1\nsharpen=0.25\n" && read(characters / L"Xan.txt") == "dlss=1\n");
    CHECK(read(characters / L"Zulu.txt") == "dlss=2\nsharpen=0.5\nbogus=1\nworld=abc\n" && !std::filesystem::exists(characters / L"not a name.txt"));
    // A character with no file of their own starts from that shared file's look only: not its DLSS or frame generation,
    // which are whichever game's wrote it last (with several games, a main's).
    sent.clear();
    CHECK(command("character Nova") == 1);
    frame();
    CHECK(read(characters / L"Nova.txt") == "format=5\nsharpen=0.25\n");
    CHECK(sent == (std::vector<std::string>{ "defaults", command("sharpen", "0.25") }));
    command("character Yuki"), frame();
    // Every tab drawn (in flat; the VR tab greyed), then closed again, and the lighting tab's own with path tracing on.
    // (A window that sizes itself to what it holds is hidden on its first frame, while ImGui measures it.)
    command("pt on");
    for (const Tab &t : pages()) {
        CHECK(command(t.word.c_str()) == 1);
        frame();
        ImDrawData *d = frame();
        CHECK(d && d->TotalVtxCount > 0);
    }
    command("pt off");
    command("hide");
    CHECK(frame() == nullptr);
    // What the renderer has to say, in its own words (its values): each line is drawn, a quad for every letter. A zone the
    // game could not load: at the top of the panel, and on the screen with the panel shut. A game with 2 GB of memory: in
    // the panel. The renderer's second program stopped: in the panel, with its Restart button unless the game has to be
    // restarted, and its missing file named (issues 26 and 31).
    const auto quads = [](const std::string &s) { return 4 * int(std::count_if(s.begin(), s.end(), [](char c) { return c != ' '; })); };
    const auto drawn = [&] { frame(); ImDrawData *d = frame(); return d ? d->TotalVtxCount : 0; };   // (the second frame: sized)
    const auto opened = [&] { command("hide"); command(""); return drawn(); };   // (opening reads the values again at once)
    const int plain = opened();
    CHECK(plain > 0 && opened() == plain);
    const std::string zone = "The zone could not load, likely due to insufficient game memory. Only characters will be visible until "
        "you restart the game.", memory = "The game is limited to 2 GB of address space: pol.exe is not Large Address Aware.";
    renderer["state_zone_notice"] = zone;
    CHECK(opened() >= plain + quads(zone));
    command("hide");
    CHECK(drawn() >= quads(zone));
    renderer.erase("state_zone_notice");
    renderer["state_memory_notice"] = memory;
    CHECK(opened() >= plain + quads(memory));
    command("hide");
    CHECK(frame() == nullptr);
    renderer.erase("state_memory_notice");
    renderer["state_helper"] = "stopped";
    bool restart = false;
    for (const char *why : { "", "missing", "other version" }) {
        renderer["state_helper_why"] = why;
        const std::string said = helper_stopped({ { "state_helper_why", why } }, restart);
        CHECK(restart == (std::strcmp(why, "other version") != 0) && (said.find("xiris-helper.exe is missing") != std::string::npos) == !std::strcmp(why, "missing"));
        CHECK(opened() >= plain + quads(said) + (restart ? quads("Restart Lighting & Upscaling") : 0));
    }
    renderer.erase("state_helper");
    renderer.erase("state_helper_why");
    CHECK(opened() == plain);
    command("hide");
    CHECK(frame() == nullptr);
    // A setting pasted into the Diagnostics page's box as a player does: nothing is saved before Save, what the file held stays, Remove takes the
    // line out again, and a file that is no plain text is left alone.
    {
        static std::string clip;
        const auto ini = root / L"xiris.ini";
        const auto press = [](const char *where, const char *name) {
            for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows) {
                const char *match = std::strstr(w->Name, where);
                if (!w->WasActive || !match || std::strchr(match + 1, '/')) continue;
                ImGui::ActivateItemByID(ImHashStr(name, 0, w->ID));
            }
            frame(), frame(), frame();
        };
        // Exercise the actual combo, including a switch between two choices with the same update limit.
        {
            const auto file = characters / L"Robin.txt";
            command("character Robin"), frame();
            command("fps render 20"), frame();
            const auto choose = [&](const char *label) {
                press("/display.vsync", "##fps_background");
                press("##Combo_", label);
                return read(file);
            };
            renderer["fps_background"] = "15", renderer["render_background"] = "0";
            command("display"), frame(), frame();
            sent.clear();
            CHECK(choose("Multibox").find("fps_background=15\nrender_fps=20\nrender_background=1\n") != std::string::npos);
            CHECK(sent == (std::vector<std::string>{ "fps renderbg 1" }));
            renderer["render_background"] = "1";
            CHECK(choose("Multibox (Faster Response)").find("fps_background=30\nrender_fps=20\nrender_background=1\n") != std::string::npos);
            renderer["fps_background"] = "30";
            sent.clear();
            CHECK(choose("30 FPS").find("fps_background=30\nrender_fps=20\nrender_background=0\n") != std::string::npos);
            CHECK(sent == (std::vector<std::string>{ "fps renderbg off" }));
            renderer["render_background"] = "0", renderer["default_render_background"] = "1";
            command("display"), frame(), frame();
            sent.clear();
            press("/display.vsync", "##reset_fps_background");
            CHECK(sent == (std::vector<std::string>{ "fps renderbg 1" }));
            CHECK(read(file).find("background=") == std::string::npos && read(file).find("render_fps=20\n") != std::string::npos);
            command("character Yuki"), frame();
        }
        CHECK(command("diagnostics") == 1);
        frame(), frame();
        ImGui::GetPlatformIO().Platform_GetClipboardTextFn = [](ImGuiContext *) { return clip.c_str(); };
        // Copy Report Info: what was copied scrolls in its own box, and the page stays as it was.
        {
            ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext *, const char *t) { clip = t; };
            const auto window = [](const char *name) -> ImGuiWindow * {
                for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows) {
                    const char *match = std::strstr(w->Name, name);
                    if (w->WasActive && match && !std::strchr(match + 1, '/')) return w;
                }
                return nullptr;
            };
            ImGuiWindow *on = window("##xiris_page"), *box = window("##xiris_copied");
            CHECK(on && box);
            if (on && box) {
                const ImVec2 whole = on->ContentSize, size = box->Size;
                ImGui::ActivateItemByID(ImHashStr("Copy Report Info##xiris_report", 0, on->GetID("##support")));
                frame(), frame(), frame();
                CHECK(clip.find("1.0.15") != std::string::npos && box->ScrollMax.y > 0);
                CHECK(on->ContentSize.y == whole.y && box->Size.y == size.y);
            }
        }
        // Share copies the look and shows it; Import takes only a code, and only once it is confirmed.
        {
            const auto yuki = characters / L"Yuki.txt";
            const std::string before = read(yuki);
            command("preferences"), frame(), frame(), frame();
            press("##xiris_page", "Share##xiris_share");
            CHECK(clip.rfind("XIris:format=5", 0) == 0);
            clip = "nothing for XIris";
            press("##xiris_page", "Paste##xiris_code"), press("##xiris_page", "Import##xiris_import");
            CHECK(read(yuki) == before);
            clip = "XIris:format=5;sharpen=0.75;cel=1";
            press("##xiris_page", "Paste##xiris_code"), press("##xiris_page", "Import##xiris_import");
            CHECK(read(yuki) == before);
            press("##Popup", "Apply##xiris_import");
            CHECK(read(yuki).find("sharpen=0.75\n") != std::string::npos && read(yuki).find("cel=1\n") != std::string::npos);
            write(yuki, before.c_str());
            command("character Zulu"), frame(), command("character Yuki"), frame();
            command("diagnostics"), frame(), frame(), frame();
        }
        clip = "nothing for XIris";
        press("##xiris_page", "Paste##xiris_start"), press("##xiris_page", "Save##xiris_start");
        CHECK(!std::filesystem::exists(ini));
        clip = "`dred = 1`\nnative.smooth_text = 0\nbackend = native";
        press("##xiris_page", "Paste##xiris_start");
        CHECK(!std::filesystem::exists(ini));
        press("##xiris_page", "Paste##xiris_start"), press("##xiris_page", "Save##xiris_start");
        CHECK(read(ini) == "dred = 1\nnative.smooth_text = 0\n");
        press("##xiris_page", "Remove##dred");
        CHECK(read(ini) == "native.smooth_text = 0\n" && !std::filesystem::exists(root / L"xiris.ini.tmp"));
        // Expanded Texture Memory is kept there too: off writes its line, on takes it out, and the other lines stay.
        renderer["texture_memory"] = "1", renderer["state_texture_memory"] = "on", renderer["state_texture_memory_mb"] = "320";
        command("preferences"), frame(), frame(), frame();
        press("/preferences.texture_memory", "Expanded Texture Memory");
        CHECK(read(ini) == "native.smooth_text = 0\nnative.texture_memory = 0\n");
        press("/preferences.texture_memory", "Expanded Texture Memory");
        CHECK(read(ini) == "native.smooth_text = 0\n");
        for (const char *key : { "texture_memory", "state_texture_memory", "state_texture_memory_mb" }) renderer.erase(key);
        command("diagnostics"), frame(), frame(), frame();
        if (FILE *f = _wfopen(ini.c_str(), L"wb")) { fwrite("\xff\xfe;\0", 1, 4, f); fclose(f); }
        const std::string wide_text = read(ini);
        press("##xiris_page", "Paste##xiris_start"), press("##xiris_page", "Save##xiris_start");
        CHECK(read(ini) == wide_text && wide_text.size() == 4);
        std::filesystem::remove(ini);
        command("hide"), frame();
    }
    // Keys while a text box has the keyboard, as a keyboard hook has them (bit 30: was down, 31: let go, 29: with Alt).
    {
        const LPARAM again = 1 << 30, up = LPARAM(0xC0000000), alt = 1 << 29;
        CHECK(!keep_key('W', 0));                                    // held from before typing: the game's until let go
        set_typing(true);
        CHECK(!keep_key('W', again) && !keep_key('W', up));
        CHECK(keep_key(VK_RETURN, 0) && !keep_key(VK_MENU, alt) && !keep_key(VK_F4, alt) && !keep_key(VK_F4, up));
        set_typing(false);                                           // (the Enter that ended it: hidden until let go)
        CHECK(keep_key(VK_RETURN, again) && keep_key(VK_RETURN, up) && !keep_key(VK_RETURN, 0) && !keep_key(VK_RETURN, up));
    }
    // Windower's add-on and other authors' (docs/PLUGINS.md) ask for the panel's hold on the mouse in a file beside the
    // game's command file: "1" while the panel has it, "0" while it does not; gone when the game closes.
    const auto mouse = root / L"xiris" / L"commands" / (L"look-command-" + std::to_wstring(GetCurrentProcessId()) + L".txt.mouse");
    CHECK(!std::filesystem::exists(mouse) && command("mouse-file") == 1);
    frame();
    CHECK(read(mouse) == "0");
    command(""), frame();
    ImGui::SetNextFrameWantCaptureMouse(true);   // (as with the mouse over the panel: there is no window here)
    CHECK(frame() != nullptr && read(mouse) == "1");
    ImGui::SetNextFrameWantCaptureMouse(true);
    command("hide");
    CHECK(frame() == nullptr && read(mouse) == "0");
    // Panel Scale: the panel's own (never sent), 100% at start, saved with the character's settings; with no window, the
    // panel's size is the interface's own times it.
    CHECK(local("panel_size") && local_start("panel_size") == "100" && local_start("show_fps") == "0" && command("panel_size", "150").empty());
    // Check for Updates: the panel's own, on at start, never in a settings code. A release is newer part by part, as numbers.
    CHECK(local("update_check") && remembered("update_check") && local_start("update_check") == "1" && !shared("update_check"));
    CHECK(newer("v1.0.16", "1.0.15") && newer("v1.0.10", "1.0.9") && newer("v2.0.0", "1.9.9") && newer("v1.1.0", "1.0.15"));
    CHECK(!newer("v1.0.15", "1.0.15") && !newer("v1.0.9", "1.0.10") && !newer("", "1.0.15") && !newer("1.0.16", "1.0.15") &&
          !newer("v1.0.16", "(version unknown)"));
    write(characters / L"Vast.txt", "show_fps=1\npanel_size=1000\n");   // (a size beyond the row's 200% is held to it)
    CHECK(command("character Vast") == 1);
    CHECK(frame() != nullptr && ImGui::GetStyle().FontScaleMain == 2.0f);
    write(characters / L"Wren.txt", "show_fps=1\npanel_size=150\n");
    sent.clear();
    CHECK(command("character Wren") == 1);
    CHECK(frame() != nullptr && ImGui::GetStyle().FontScaleMain == 1.5f);
    CHECK(std::find(sent.begin(), sent.end(), "panel_size=150") == sent.end());
    shutdown();
    CHECK(!std::filesystem::exists(mouse));

    // i18n: strict format_safe checks (including field width/precision, flags, lone `%`, and mismatched specifiers).
    CHECK(format_safe("Settings for %s", "当前角色配置：%s"));
    CHECK(format_safe("%.0f%% darker", "变暗 %.0f%%"));
    CHECK(format_safe("0%: off.", "0% 为关闭。"));
    CHECK(format_safe("0% disables it.", "0% 关闭。"));
    CHECK(!format_safe("Settings for %s", "缺少占位符"));
    CHECK(!format_safe("Settings for %s", "%s 多一个 %s"));
    CHECK(!format_safe("Settings for %s", "类型不对 %d"));
    CHECK(!format_safe("Settings for %s", "%999999999s"));
    CHECK(!format_safe("%.2f units", "%.999f 单位"));
    CHECK(!format_safe("%+.0f%%", "%.0f%%"));
    CHECK(!format_safe("Settings for %s", "%s 孤立百分号 %"));
    CHECK(!format_safe("%.0f%% darker", "未转义 %.0f%"));
    CHECK(!format_safe("Display", "孤立百分号 %"));
    CHECK(!format_safe("Display", "多出格式符 %s"));
    CHECK(parse_lang_word("auto") == 0 && parse_lang_word("en") == 1 && parse_lang_word("zh-CN") == 2 && parse_lang_word("ja") == 3 && parse_lang_word("bogus") == -1);

    // Stage the repository's shipped lang/*.txt into root\xiris\lang for realistic runtime loading.
    const std::filesystem::path repo_lang = XI12_LANG_DIR;
    const std::filesystem::path shipped = root / L"xiris" / L"lang";
    std::filesystem::create_directories(shipped);
    for (const wchar_t *name : { L"zh-CN.txt", L"ja.txt" }) {
        CHECK(std::filesystem::exists(repo_lang / name));
        std::filesystem::copy_file(repo_lang / name, shipped / name, std::filesystem::copy_options::overwrite_existing);
    }

    // Verify every shipped line in zh-CN.txt and ja.txt is format_safe (0 silently dropped lines).
    for (const wchar_t *name : { L"zh-CN.txt", L"ja.txt" }) {
        const std::string body = read(repo_lang / name);
        size_t pos = 0;
        while (pos < body.size()) {
            size_t end = body.find('\n', pos);
            if (end == std::string::npos) end = body.size();
            const std::string line = body.substr(pos, end - pos);
            pos = end < body.size() ? end + 1 : end;
            if (line.empty() || line[0] == '#') continue;
            const size_t eq = line.find('=');
            CHECK(eq != std::string::npos && eq > 0);
            const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (!format_safe(k.c_str(), v.c_str())) {
                std::printf("UNSAFE FORMAT in %ls: %s => %s\n", name, k.c_str(), v.c_str());
                return 1;
            }
            ++checks;
        }
    }

    // PC-wide language persistence, lazy CJK font loading, /xiris lang edge cases, and malformed override rejection.
    write(settings / L"lang" / L"zh-CN.txt",
        "# override test\n"
        "Display=自定义显示\n"
        "dred \\= 1 \\= on=等号 = 键\n"
        "Settings for %s.=%999999999s\n"
        "%.0f%% darker=未转义 %.0f%\n"
        "V-Sync=带格式符 %s\n");
    log_lines.clear();
    init(nullptr, root.wstring());
    // Explicit English: NO CJK font loaded (Fonts.Size == 1).
    CHECK(command("lang en") == 1);
    CHECK(command("display") == 1);
    frame(), frame(), frame();   // (a panel made new is measured on three hidden frames)
    {
        ImDrawData *d = frame();
        CHECK(d && d->TotalVtxCount > 0);
        CHECK(ImGui::GetIO().Fonts->Fonts.Size == 1);
        CHECK(pages()[0].title == "Display");
    }
    // Language persists PC-wide before login, across character login, and across Reset to Defaults (never in character file).
    sent.clear();
    log_lines.clear();
    CHECK(command("lang zh") == 1);
    frame();
    CHECK(read(settings / L"language.txt") == "2\n");
    CHECK(pages()[0].title == "自定义显示" && std::string(tr("dred = 1 = on")) == "等号 = 键");   // (an equals sign in the English)
    CHECK(std::string(tr("Settings for %s")) == "%s 的设置");   // field-width override dropped
    CHECK(std::string(tr("%.0f%% darker")) == "变暗 %.0f%%");          // lone-% override dropped
    CHECK(std::string(tr("V-Sync")) == "垂直同步 (V-Sync)");            // stray-%s override dropped
    // Dropped override log names both the file and the offending key.
    CHECK(std::any_of(log_lines.begin(), log_lines.end(), [](const std::string &l) {
        return l.find("zh-CN.txt") != std::string::npos && l.find("Settings for %s") != std::string::npos;
    }));
    CHECK(ImGui::GetIO().Fonts->Fonts.Size == 2);                       // lazy Chinese font loaded once
    CHECK(command("character Wren") == 1);
    frame();
    CHECK(panel_lang_setting() == 2 && active_lang() == Lang::ZhCN);
    CHECK(read(characters / L"Wren.txt").find("panel_lang") == std::string::npos);
    // /xiris lang (no word) opens Display tab without closing; unknown word keeps panel open and language unchanged.
    CHECK(command("lang") == 1);
    CHECK(command("lang bogus") == 1);
    frame();
    CHECK(panel_lang_setting() == 2 && active_lang() == Lang::ZhCN);
    // Switch to Japanese: loads native Japanese font separately and renders every tab cleanly.
    CHECK(command("lang ja") == 1);
    for (const Tab &t : pages()) {
        CHECK(command(t.word.c_str()) == 1);
        frame();
        ImDrawData *d = frame();
        CHECK(d && d->TotalVtxCount > 0);
    }
    CHECK(ImGui::GetIO().Fonts->Fonts.Size == 3);
    CHECK(pages()[0].title == "表示");
    shutdown();

    // Remove test override so full coverage check tests the real shipped zh-CN.txt and ja.txt verbatim.
    std::filesystem::remove(settings / L"lang" / L"zh-CN.txt");
    init(nullptr, root.wstring());

    // Full-panel translation coverage check across ALL 11 tabs (flat & VR) in zh-CN and ja:
    // fails immediately if any English edit silently drops a translation.
    auto allow_same = [](const std::string &s, int lang) {
        if (s.empty()) return true;
        static const std::set<std::string> exact = {
            "VR", "XIris", "English", "DLAA", "NVIDIA DLSS", "AMD FSR", "NVIDIA DLSS / DLAA", "VR DLSS / DLAA", "AMD Ray Regeneration", "DLSS 5",
            "2x", "3x", "4x", "30", "60", "90", "120", "144", "165", "240", "360", "64", "128", "256", "512",
            "5 FPS", "10 FPS", "15 FPS", "30 FPS", "60 FPS", "HDR", "100 nits", "150 nits", "200 nits", "250 nits", "300 nits", "400 nits", "600 nits", "800 nits", "1000 nits", "1500 nits", "2000 nits",
            "50%", "60%", "70%", "75%", "80%", "90%", "100%", "110%", "125%", "150%", "175%", "200%",
            "%.0f%%", "%+.0f%%", "%.1f", "%.0f", "%.2f", "%.0f°", "%.2f°", "%.0fpx"
        };
        if (exact.count(s)) return true;
        if (lang == 3 && (s == "%.2f m" || s == "GPU")) return true;   // the same in Japanese
        return false;
    };
    // Extract every `tr("...")` string literal directly from src/native/panel/panel.cpp so rewording panel.cpp
    // cannot silently pass with a stale copied list.
    const std::string panel_src = read(XI12_PANEL_CPP);
    CHECK(!panel_src.empty());
    std::vector<std::string> panel_chrome = { "Off", "On", "Quality", "Balanced", "Performance" };
    for (size_t pos = 0; (pos = panel_src.find("tr(\"", pos)) != std::string::npos;) {
        pos += 4;
        std::string s;
        for (; pos < panel_src.size() && panel_src[pos] != '"'; ++pos) {
            if (panel_src[pos] == '\\' && pos + 1 < panel_src.size()) {
                ++pos;
                s.push_back(panel_src[pos] == 'n' ? '\n' : panel_src[pos]);
            } else {
                s.push_back(panel_src[pos]);
            }
        }
        if (!s.empty()) panel_chrome.push_back(std::move(s));
    }
    CHECK(panel_chrome.size() >= 18);

    // Greyed only where it cannot work: without ray tracing (and with the sun off on a card that has it), what needs
    // neither stays usable, and what needs rays or the sun is greyed.
    {
        set_panel_lang(1, false);
        const auto greyed = [](const char *, const Values &v, const char *key) {
            for (const Row &r : every(v)) if (r.key == key) return r.off ? 1 : 0;
            return -1;   // (not on the tab)
        };
        const Values no_rt = { { "ready", "1" }, { "state_rt", "no" }, { "state_rt_why", "test" }, { "sun", "1" }, { "sun_own", "1" },
            { "lamps_own", "1" }, { "cel", "1" }, { "cel_outline", "0.8" }, { "cel_shade", "0.5" }, { "shaft_strength", "0.5" } };
        const Values sun_off = { { "ready", "1" }, { "state_rt", "yes" }, { "sun", "0" }, { "lamps_own", "1" }, { "cel", "1" },
            { "cel_outline", "0.8" }, { "shaft_strength", "0.5" } };
        for (const Values *v : { &no_rt, &sun_off }) {
            for (const char *key : { "cel", "cel_outline", "cel_width", "cel_shade" })
                CHECK(greyed("effects", *v, key) == 0);
            for (const char *key : { "shaft_strength", "mist", "streaks" }) CHECK(greyed("effects", *v, key) == 1);
            CHECK(greyed("light", *v, "lamps_far") == (v == &sun_off ? 1 : 0));
            CHECK(greyed("light", *v, "lamps_own") == 1);
            CHECK(greyed("checks", *v, "view") == 0 && greyed("checks", *v, "sun_stage") == 0);
            CHECK(greyed("checks", *v, "lamps_balls") == (v == &no_rt ? 1 : 0));
        }
        size_t sun_views = 0;   // (without rays, the sun's and GI's views are not offered)
        for (const Row &r : every(no_rt))
            if (r.key == "view") for (const Item &i : r.items) sun_views += i.value >= 5 && i.value <= 12;
        CHECK(sun_views == 0);
        const Values lit = { { "ready", "1" }, { "state_rt", "yes" }, { "sun", "1" }, { "sun_own", "1" }, { "lamps_own", "1" }, { "shaft_strength", "0.5" } };
        for (const char *key : { "shaft_strength", "mist", "cel" }) CHECK(greyed("effects", lit, key) == 0);
    }

    // Multiple value scenarios so state lines, failure notices, diagnostic view keys and notes are all exercised.
    const std::vector<Values> scenarios = {
        { { "ready", "1" }, { "fps_limit", "60" }, { "fps_background", "15" }, { "render_background", "1" } },
        { { "ready", "1" }, { "fps_limit", "60" }, { "fps_background", "30" }, { "render_background", "5" } },
        { { "ready", "1" }, { "fps_limit", "1" }, { "fps_background", "0" }, { "render_background", "1" } },
        { { "ready", "1" }, { "texture_memory", "1" }, { "state_texture_memory", "on" }, { "state_texture_memory_mb", "320" } },
        { { "ready", "1" }, { "texture_memory", "1" }, { "state_texture_memory", "on" }, { "state_texture_memory_mb", "192" } },
        { { "ready", "1" }, { "texture_memory", "0" }, { "state_texture_memory", "on" }, { "state_texture_memory_mb", "320" } },
        { { "ready", "1" }, { "texture_memory", "1" }, { "state_texture_memory", "small" }, { "state_texture_memory_mb", "192" } },
        { { "ready", "1" }, { "texture_memory", "1" }, { "state_texture_memory", "unavailable" }, { "state_texture_memory_mb", "0" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "headset_ready", "1" }, { "state_upscaler", "dlss" },
          { "state_timing", "on" }, { "state_smooth", "51 of 51" }, { "state_world", "1600x900" }, { "state_window", "1600x900" },
          { "dlss", "2" }, { "state_dlss", "on" }, { "framegen", "1" }, { "state_framegen", "on" }, { "state_framegen_made", "1" }, { "state_framegen_vrr", "0" },
          { "sun", "1" }, { "sun_own", "1" }, { "sun_cutouts", "1" }, { "state_sun", "on" }, { "state_sun_casters", "12" }, { "state_sun_shapes", "8" },
          { "state_sun_cutouts", "4" }, { "state_sun_overflow", "2" }, { "material_maps", "1" }, { "state_materials", "10 of 20" },
          { "sun_bounce", "1" }, { "bounce_lamps", "1" }, { "state_bounce", "on" }, { "state_bounce_lamps", "5" },
          { "lamps_own", "1" }, { "state_zone_kind", "to_cave" }, { "state_zone_by", "game" }, { "state_zone_change", "25" }, { "traced", "1" }, { "state_traced", "on" }, { "view", "5" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_rt", "yes" }, { "sun", "1" }, { "sun_own", "1" }, { "sun_bounce", "1" }, { "lamps_own", "1" },
          { "state_zone_kind", "cave" }, { "state_zone_by", "light" }, { "traced", "1" }, { "state_traced", "not in caves and indoor zones that keep the game's light" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_rt", "yes" }, { "sun", "1" }, { "sun_own", "1" }, { "sun_bounce", "1" }, { "lamps_own", "1" },
          { "traced", "1" }, { "state_traced", "failed" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_rt", "yes" }, { "sun", "1" }, { "sun_own", "1" }, { "state_zone_kind", "to_outdoors" },
          { "state_zone_by", "game" }, { "state_zone_change", "60" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_rt", "maps" }, { "sun", "1" }, { "sun_own", "1" }, { "state_zone_kind", "cave" }, { "state_zone_by", "game" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_rt", "yes" }, { "sun", "1" }, { "sun_own", "1" }, { "state_zone_kind", "outdoors" }, { "state_zone_by", "game" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_rt", "yes" }, { "sun", "1" }, { "sun_own", "1" }, { "state_zone_kind", "outdoors" }, { "state_zone_by", "light" } },
        { { "ready", "1" }, { "state_vr", "1" }, { "headset_ready", "1" }, { "state_upscaler", "fsr" },
          { "sun", "1" }, { "sun_own", "1" }, { "sun_bounce", "1" }, { "lamps_own", "1" }, { "traced", "1" }, { "traced_regen", "1" },
          { "state_regen", "unavailable" }, { "state_traced", "on" }, { "view", "11" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_upscaler", "dlss" }, { "state_timing", "off" }, { "state_timing_why", "test" },
          { "state_detail", "unavailable" }, { "state_dlss_available", "no" }, { "state_dlss_why", "test" }, { "state_fsr_available", "no" }, { "state_fsr_why", "test" },
          { "dlss", "2" }, { "state_dlss", "failed" }, { "state_dlss_code", "1" }, { "state_fallback", "test" },
          { "framegen", "2" }, { "state_framegen_available", "no" }, { "state_framegen_why", "test" }, { "state_framegen", "failed" }, { "state_framegen_code", "2" },
          { "sun", "1" }, { "sun_own", "1" }, { "state_sun", "waiting" }, { "state_sun_why", "test" }, { "state_sun_own", "unavailable" },
          { "sun_bounce", "1" }, { "state_bounce", "starting" }, { "traced", "1" }, { "state_traced", "waiting" },
          { "state_sun_stage", "unavailable test" }, { "check_on", "sun" }, { "check_off", "traced" }, { "view", "13" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_upscaler", "fsr" }, { "state_rt", "no" }, { "state_rt_why", "test" },
          { "state_detail", "changed" }, { "dlss", "0" }, { "state_dlss", "making" },
          { "framegen", "2" }, { "state_framegen", "on" }, { "state_framegen_by", "fsr" }, { "state_framegen_most", "1" },
          { "sun", "1" }, { "state_sun", "unavailable" }, { "state_sun_code", "3" }, { "view", "1" } },
        { { "ready", "1" }, { "state_vr", "0" }, { "state_upscaler", "dlss" }, { "state_dlss", "stalled" },
          { "framegen", "1" }, { "state_framegen", "waiting" }, { "sun", "0" }, { "sun_own", "0" }, { "state_sun", "starting" }, { "view", "9" } },
    };

    log_lines.clear();
    for (int lang : { 2, 3 }) {
        set_panel_lang(lang, false);
        for (const std::string &s : panel_chrome) {
            if (!allow_same(s, lang) && std::string(tr(s.c_str())) == s) {
                std::printf("UNTRANSLATED panel chrome (lang=%d): %s\n", lang, s.c_str());
                return 1;
            }
            ++checks;
        }
        for (const StartLine &l : start_lines()) CHECK(std::string(tr(l.says)) != l.says);
        for (const std::string &l : log_lines) CHECK(l.find("dropped unsafe") == std::string::npos);   // (every shipped translation is taken)
        // The renderer's reasons inside a message too, one by one where it gives a list.
        {
            const auto said = [](const Values &v, const std::string &text) {
                for (const Row &r : every(v)) if (r.kind == Kind::State && r.label.find(text) != std::string::npos) return true;
                return false;
            };
            const std::string nvidia = "NVIDIA GPU required", sun_on = "Sun & Moon Shadow Rendering", pack = "some maps could not be loaded";
            CHECK(tr(nvidia.c_str()) != nvidia && said({ { "state_dlss_available", "no" }, { "state_dlss_why", nvidia } }, tr(nvidia.c_str())));
            const Values holds = { { "check_on", sun_on + ", Path Tracing" } };
            CHECK(said(holds, std::string(tr(sun_on.c_str())) + ", " + tr("Path Tracing")) && !said(holds, sun_on));
            const Values maps = { { "sun", "1" }, { "sun_own", "1" }, { "material_maps", "1" }, { "state_materials",
                "Active: 12 textures with maps (3 matched by name), 4 without (" + pack + "); using XIris roughness values because the pack has none" } };
            CHECK(said(maps, "12") && !said(maps, "Active") && !said(maps, pack) && !said(maps, "roughness"));
        }
        // Check all three helper_stopped() messages translate in zh-CN and ja.
        for (const char *why : { "", "missing", "other version" }) {
            bool r1 = false, r2 = false;
            set_panel_lang(1, false);
            const std::string en_msg = helper_stopped({ { "state_helper_why", why } }, r1);
            set_panel_lang(lang, false);
            const std::string loc_msg = helper_stopped({ { "state_helper_why", why } }, r2);
            CHECK(r1 == r2 && loc_msg != en_msg);
        }
        // Snapshot English first so we can assert every row/item/help/state/note changed in zh-CN and ja.
        // The pages' titles and groups.
        set_panel_lang(1, false);
        std::vector<std::string> en_titles;
        for (const Tab &t : pages()) en_titles.push_back(t.title), en_titles.push_back(t.group);
        set_panel_lang(lang, false);
        std::vector<std::string> loc_titles;
        for (const Tab &t : pages()) loc_titles.push_back(t.title), loc_titles.push_back(t.group);
        for (size_t i = 0; i < en_titles.size(); ++i)
            if (!allow_same(en_titles[i], lang) && loc_titles[i] == en_titles[i]) {
                std::printf("UNTRANSLATED tab (lang=%d): %s\n", lang, en_titles[i].c_str());
                return 1;
            }
        for (const Values &v : scenarios) {
            set_panel_lang(1, false);
            const std::vector<std::string> words = page_words();
            std::map<std::string, std::vector<Row>> en_rows;
            for (const std::string &w : words) en_rows[w] = rows(w, v);

            set_panel_lang(lang, false);
            for (size_t ti = 0; ti < words.size(); ++ti) {
                const std::vector<Row> lr = rows(words[ti], v);
                const std::vector<Row> &er = en_rows[words[ti]];
                CHECK(lr.size() == er.size());
                std::set<std::string> unique_labels;
                for (size_t ri = 0; ri < lr.size(); ++ri) {
                    if (lr[ri].kind != Kind::State && lr[ri].kind != Kind::Heading && lr[ri].kind != Kind::Modes && lr[ri].kind != Kind::View)
                        CHECK(unique_labels.insert(lr[ri].label).second);
                    auto check_field = [&](const char *kind_name, const std::string &en_s, const std::string &loc_s) {
                        if (en_s.empty() || allow_same(en_s, lang)) return;
                        ++checks;
                        if (loc_s == en_s) {
                            std::printf("UNTRANSLATED %s (lang=%d, tab=%s): %s\n",
                                kind_name, lang, words[ti].c_str(), en_s.c_str());
                            std::exit(1);
                        }
                    };
                    check_field("label", er[ri].label, lr[ri].label);
                    check_field("help", er[ri].help, lr[ri].help);
                    check_field("fmt", er[ri].fmt, lr[ri].fmt);
                    check_field("none", er[ri].none, lr[ri].none);
                    check_field("note", er[ri].note, lr[ri].note);
                    check_field("needs", er[ri].needs, lr[ri].needs);
                    CHECK(lr[ri].kind == Kind::State || lr[ri].name == er[ri].name);   // (the search finds it by its English name too)
                    CHECK(lr[ri].items.size() == er[ri].items.size());
                    for (size_t ii = 0; ii < lr[ri].items.size(); ++ii) {
                        check_field("item", er[ri].items[ii].label, lr[ri].items[ii].label);
                        check_field("group", er[ri].items[ii].group, lr[ri].items[ii].group);
                    }
                }
            }
        }
    }
    // Copy Report Info's text: what was changed, and what is loaded in the game as each launcher lets us know it.
    {
        const Values v = { { "look", "1" }, { "sun", "1" }, { "sun_maps", "0" }, { "traced", "0" }, { "preset", "3" }, { "state_card", "Card X, driver 1.2.3.4" },
            { "state_window", "1600x900" }, { "state_world", "1600x900" }, { "state_zone", "246" }, { "sharpen", "0.500" }, { "default_sharpen", "0.100" },
            { "aniso", "16" }, { "panel_size", "100" }, { "update_check", "1" }, { "state_dlss_why", "NVIDIA GPU required" } };
        const auto has = [](const std::string &s, const char *part) { return s.find(part) != std::string::npos; };
        const Loaded ashita{ "Ashita 4.3.0.2", { "Addons 4.3", "thirdparty" } }, windower{ "Windower 4.7", { "LuaCore" } };
        const std::string a = report_text("1.0.15", "Windows 11 (build 26300)", ashita, "xiris 1.0|fps 1.1", { { "d3d12_debug", "1" } }, v);
        for (const char *part : { "XIris 1.0.15\n", "Launcher: Ashita 4.3.0.2\n", "Windows 11 (build 26300)", "Card X, driver 1.2.3.4", "Ray Tracing, preset High",
                                  "Zone number: 246", "Changed settings (1): sharpen=0.500\n", "In xiris.ini: d3d12_debug=1", "dlss_why: NVIDIA GPU required",
                                  "Plugins (2): Addons 4.3, thirdparty\n", "Add-ons (2): xiris 1.0, fps 1.1\n" }) {
            CHECK(has(a, part));
        }
        CHECK(has(report_text("1", "", ashita, "", {}, v), "Add-ons: not known (type /addon list"));
        const std::string w = report_text("1", "", windower, "", {}, v);
        CHECK(has(w, "Plugins (1): LuaCore\n") && has(w, "Add-ons: not known (type //lua list"));
        const std::string none = report_text("1", "", {}, "", {}, {});   // (before anything is known)
        CHECK(has(none, "Launcher: none found") && !has(none, "Plugins") && !has(none, "Add-ons") && has(none, "XIris Graphics off, preset Custom"));
        Values timed = v;
        for (const auto &[k, x] : Values{ { "state_cost_frame", "8.30" }, { "state_cost_card", "7.90" }, { "state_cost_light", "3.10" }, { "state_cost_world", "4.80" },
                                          { "state_cost_dlss5", "0.00" }, { "state_cost_limit", "card" } }) timed[k] = x;
        CHECK(frame_costs(v).empty() && frame_costs(timed).size() == 2 && !std::strcmp(frame_costs(timed)[0].name, "The Game"));
        CHECK(has(report_text("1", "", {}, "", {}, timed),
            "Frame time: 8.3 ms, graphics card 7.9 ms (The Game 4.8, Lighting 3.1), GPU limited\n"));
        timed["state_cost_limit"] = "framegen";
        CHECK(!std::strcmp(frame_limit(timed), "Limited by Frame Generation"));
        CHECK(!has(a, "Frame time"));
        CHECK(loaded_now().launcher.empty() && !system_name().empty());
    }
    shutdown();
    set_panel_lang(0, false);
    std::filesystem::remove_all(root);
    std::printf("settings panel: %u checks passed\n", checks);
    return 0;
}
