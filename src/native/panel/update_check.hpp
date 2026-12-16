// The panel's foot (panel.cpp): the XIris in use, and whether a newer one is out, from GitHub's newest release.
#pragma once
#include <string>

namespace xi12::panel {
std::string this_version();     // "1.0.15", from our version resource
void check_for_update();        // the first call asks GitHub once, in the background; later calls do nothing
std::string newer_release();    // the newest release's number ("1.0.16") once it is known to be newer than ours, else empty
void open_download();           // that release's page, in the player's browser
void open_issues();             // the page where problems are reported, likewise
}
