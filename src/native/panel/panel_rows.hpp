#pragma once
// The settings panel's pages and rows: what is on each page, what each row needs, and what it does under path tracing and in
// VR. The panel (panel.cpp) draws them; the commands are the renderer's (look_settings.cpp). Labels use the usual names for
// graphics settings; every label is drawn once (ImGui tells rows apart by it). Plain logic, no ImGui and no Windows, so the
// offline test (tests/panel-test.cpp) runs it.
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace xi12::panel {
// The renderer's values (xi12_look_values: key=value lines, the headset's own among them), plus the panel's own (show_fps).
// A key that is not there is "nil": absent, not empty.
using Values = std::unordered_map<std::string, std::string>;
double num(const Values &v, const std::string &key);   // the value as a number, 0 when absent or not a number

// A choice's or a view's entry: its value and label; a view's also its `view` word and, on the first of a group, the group's
// name. `off`: shown, not to be picked (a lighting mode this card cannot run).
struct Item { double value; std::string label, word, group; bool off = false; };
enum class Kind { Toggle, Slider, Choice, Heading, State, Modes, View, Button };
using Set = std::function<void(const std::string &key, const std::string &value)>;   // a change, as the player's (sent, saved)
using Send = std::function<void(const std::string &line)>;                           // a renderer command, as it is
struct Row {
    Kind kind = Kind::State;
    std::string key, label, help;
    std::string name;          // the label in English: the search finds it in every language
    double lo = 0, hi = 0, scale = 1;   // Slider: the value times scale, lo to hi, shown through fmt
    std::string fmt;
    float number_width = 0;   // Space for this slider value.
    std::vector<Item> items;   // Choice, View
    std::string none;          // Choice: shown when no item has the value (the preset's "Custom")
    std::string dlaa;          // Modes: mode 1's name when not DLAA (FSR's Native AA)
    int first = 0;             // Modes: the first mode offered (1: no Off, while path tracing needs the upscaler)
    int indent = 0;            // under the row it needs
    bool off = false;          // greyed: what it needs is off (worked out in full by rows())
    std::string why;           // greyed while path tracing runs, and why
    std::string part;          // a note while path tracing runs: it acts only in part
    std::string vr_why;        // greyed in the headset, and why
    std::string vr_note;       // a note in the headset
    bool headset = false;      // one of the headset's own settings (needs headset_ready)
    bool check = false;        // a diagnostic: sent, never saved
    bool rays = false;         // needs ray tracing: greyed while shadow maps stand in for it
    bool any_card = false;     // works without ray tracing and our own light: never greyed for them by all_rows()
    std::string note;          // the line under it, worked out by all_rows()
    std::string needs;         // greyed: what it needs
    bool head = false;         // its section's own switch, drawn as the heading
    std::string group_id;     // Stable across languages and lighting modes.
    std::string section;       // such a switch: the section's name, its heading where the switch cannot act
    bool aside = false;        // a line that only goes with the settings under it
    bool reset = false;        // changed from its default: the reset mark beside it
    std::vector<std::string> resets;   // a heading: every setting of its section, for the section's reset
    std::function<void(const Set &, const Send &)> act;   // Button
};

struct Tab { std::string word, title, name, group; };   // name: the title in English; group: on the first page of one
const std::vector<Tab> &pages();          // the sidebar, in order
int page_of(const std::string &word);     // -1: no page opens by that word
bool pinnable(const std::string &group, const std::string &key);   // a section there is, and a setting in it ("*": all of it)
// A page's rows under a heading or a section's own switch (`head`), everything on it: what cannot act now is `off`, with
// what it needs. "top": the line over the pages (XIris Graphics, Lighting, Quality Preset).
std::vector<Row> rows(const std::string &page, const Values &v);
std::vector<std::vector<Row>> all_rows(const Values &v);   // every page's, in pages()' order
std::vector<Row> usable(const std::vector<Row> &page);     // what the panel shows of them: nothing that cannot act now (none: no such page in the sidebar)
// The settings every word of a search is in, those named so first: the label (in English too), section, page and help.
struct Found { int page; Row row; };
std::vector<Found> search(const std::string &words, const std::vector<std::vector<Row>> &all);
// The lighting chosen at the top: 0 Off, 1 Shadow Maps, 2 Ray Tracing, 3 Path Tracing; and the switches that choice sets.
int lighting(const Values &v);
std::vector<std::pair<std::string, std::string>> lighting_keys(int mode);
// Background FPS pairs two limits. A value outside the menu has no selection (Custom).
int background_choice(const Values &v, bool start = false);
std::vector<std::pair<std::string, std::string>> background_keys(int choice);
bool changed(const Values &v, const std::string &key);   // a remembered setting away from its default (default_<key>)
// What resetting these settings sets: each one changed, with its default (default_<key>). DLSS 5 Preset is not among them:
// it would move the dials under DLSS 5 again, and follows them back.
std::vector<std::pair<std::string, std::string>> defaults_of(const std::vector<std::string> &keys, const Values &v);

// The renderer command that sets a setting to a value (as the renderer reports it: "1", "0.500"); empty for a key without one.
std::string command(const std::string &key, const std::string &value);
const std::vector<std::string> &order();   // what is saved, in the order it is sent at start
bool remembered(const std::string &key);   // in order()
bool local(const std::string &key);        // kept by the panel, never sent to the renderer (show_fps, show_times, panel_size, update_check)
// A settings code to post online: "XIris:format=3;key=value;..." with the look only, never this PC's own (frame rate,
// upscaling, DLSS, frame generation, VR, the panel's). from_code gives its key=value lines (whitespace a post added
// dropped), or "" when it is no code; only shared keys pass.
bool shared(const std::string &key);
std::string to_code(const std::unordered_map<std::string, std::string> &saved, int format);
std::string from_code(const std::string &code);
// Another's settings for a character (Copy From, a settings code, the shared file an older add-on kept): the look from
// `theirs`, everything that is not shared from `mine`. So a multiboxer's alts never take the main's DLSS that way.
std::unordered_map<std::string, std::string> look_from(std::unordered_map<std::string, std::string> theirs,
                                                       const std::unordered_map<std::string, std::string> &mine);
std::string local_start(const std::string &key);   // such a setting's start value
// The lines of xiris.ini the Diagnostics page takes, typed or pasted: what we ask for in a reply to a
// report, and choices too rare for a row. Each with what it does, in a player's words. Never `backend` (the game's own
// renderer has no panel to undo it in) nor `native.nvidia_dir` (a folder to load DLLs from).
enum class Takes { Switch, Version, Names };   // 0 or 1; "auto" or a number such as 3.1; names separated by commas
struct StartLine { const char *key, *says; Takes takes; };
const std::vector<StartLine> &start_lines();
// Those lines in a text (xiris.ini's, or one copied from a post), read as the renderer reads the file: the last of a key
// counts. Anything else in the text, and a value the key does not take, is left out.
std::vector<std::pair<std::string, std::string>> start_lines_in(const std::string &text);
// xiris.ini's text with that key set to the value, or without it ("" as the value); every other line as it was.
std::string with_start_line(const std::string &ini, const std::string &key, const std::string &value);
// A release's tag ("v1.0.16") newer than this build's number ("1.0.15"): part by part, as numbers (1.0.10 after 1.0.9).
bool newer(const std::string &tag, const std::string &mine);
// The headset's own settings (the renderer's VR settings, kept in its vr-settings.ini): their name there and whether they
// take whole numbers; nullptr for any other key.
struct Headset { const char *name; bool whole; };
const Headset *headset(const std::string &key);
std::string headset_line(const std::string &key, const std::string &value);   // e.g. "ui_dist 1.5", "level 1"
const std::vector<std::string> *headset_actions(const std::string &key);      // the headset buttons' lines, in order; else nullptr
// The line over the tabs when the renderer's second program (lighting and upscaling) has stopped, and whether its Restart
// button can help.
std::string helper_stopped(const Values &v, bool &restart);
// A quality preset picked: the saved copies of what it sets (the renderer's preset_keys) are forgotten.
void after_preset(std::unordered_map<std::string, std::string> &saved, const Values &v);
}
