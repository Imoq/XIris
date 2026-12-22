#pragma once
#include <cstring>
namespace xi12 {
// Review build with placeholder names. A recognized character still needs an individual opt-in.
// Keep the names independent of the file system and the UI.
inline constexpr const char *background_roster[] = {
    "Testalpha", "Testbravo", "Testcharlie", "Testdelta", "Testecho", "Testfoxtrot",
    "Testgolf", "Testhotel", "Testindia", "Testjuliet", "Testkilo", "Testlima", "Testmike"
};
inline bool background_allowed(const char *name) {
    if (!name || !*name) return false;
    for (const char *allowed : background_roster)
        if (!std::strcmp(name, allowed)) return true;
    return false;
}
}
