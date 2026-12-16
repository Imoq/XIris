#pragma once
// Copy Report Info (the Diagnostics page): what a report needs about this PC and game, as text to paste into it. Names,
// numbers and versions only: no folder (it can hold the player's name), no character and no server.
#include "panel_rows.hpp"
#include <string>
#include <vector>

namespace xi12::panel {
struct Loaded {
    std::string launcher;                // "Ashita 4.3.0.2", "Windower 4.7.2.0"; empty: neither is in the game
    std::vector<std::string> plugins;    // the launcher's plugins in the game, "Name version"
};
Loaded loaded_now();                     // walks the files loaded in the game (a millisecond or so: never each frame)
std::string system_name();               // "Windows 11 (build 26300)", or Wine's version
// `addons`: what our Ashita add-on says is loaded, separated by "|" (its "addons" command); empty: not known.
// `start`: xiris.ini's lines for problem solving.
std::string report_text(const std::string &version, const std::string &system, const Loaded &game, const std::string &addons,
                        const std::vector<std::pair<std::string, std::string>> &start, const Values &v);
}
