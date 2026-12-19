// Which of the game's effects give light, in which group, and whose (src/native/effect_kinds.hpp), offline.
#include "effect_kinds.hpp"
#include <cstdio>
#include <initializer_list>
#include <map>

using namespace xi12::native;
int main() {
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    CHECK(effect_tag("cris") == 0x73697263u);   // as the game's memory holds it: 'c' 'r' 'i' 's'
    const uint32_t spell[]{ effect_tag("main"), effect_tag("bers"), effect_tag("2850") };
    const auto group = [&](uint32_t action, std::initializer_list<uint32_t> chain, bool glow = false, bool pet = false) {
        return effect_group(action, chain.begin(), chain.size(), glow, pet);
    };
    // Each action kind's group, wherever it came from; Dancer and Rune Fencer with job abilities.
    const struct { uint32_t action; EffectGroup group; } actions[]{ { 4, EffectSpells }, { 6, EffectAbilities }, { 14, EffectAbilities },
        { 15, EffectAbilities }, { 3, EffectSkills }, { 11, EffectMonsters }, { 13, EffectPets }, { 5, EffectItems } };
    for (const auto &a : actions) {
        CHECK(effect_group(a.action, spell, 3, false, false) == a.group);
        CHECK(effect_group(a.action, spell, 3, true, a.action != 11) == a.group);   // (an action's own group, glow or pet aside)
    }
    // A jug pet's or automaton's move comes as a monster's: cast by a pet, it is a pet's.
    CHECK(effect_group(11, spell, 3, false, true) == EffectPets);
    // Melee and ranged give none; neither does a kind the game has not used.
    for (const uint32_t action : { 1u, 2u, 7u, 12u, 16u }) CHECK(effect_group(action, spell, 3, false, true) == EffectNone);
    // A synthesis, every outcome: the crystal effect's top, with no action or the item's.
    CHECK(group(0, { effect_tag("ednn"), effect_tag("cris") }) == EffectCrafting);
    CHECK(group(5, { effect_tag("loop"), effect_tag("cris") }) == EffectCrafting);
    CHECK(group(4, { effect_tag("loop"), effect_tag("cris") }) == EffectSpells);
    // A glow on gear; a casting circle, also a trust's; a pet's or trust's arrival.
    CHECK(group(0, { effect_tag("lop0"), effect_tag("aura"), effect_tag("60hm") }, true) == EffectGlows);
    CHECK(group(0, { effect_tag("ner2"), effect_tag("neri"), effect_tag("effe"), effect_tag("syst") }) == EffectSpells);
    CHECK(group(0, { effect_tag("nefa"), effect_tag("fath"), effect_tag("effe"), effect_tag("syst") }, false, true) == EffectSpells);
    CHECK(group(0, { effect_tag("cst0"), effect_tag("ban_") }, false, true) == EffectPets);
    // Everything else with no action stays dark: hits in `syst`, a cure's sparkles and numbers, scenery, a placeholder.
    CHECK(group(0, { effect_tag("hit0"), effect_tag("effe"), effect_tag("syst") }) == EffectNone);
    CHECK(group(0, { effect_tag("p001"), effect_tag("damv") }) == EffectNone);
    CHECK(group(0, { effect_tag("umi1"), effect_tag("effe") }) == EffectNone);
    CHECK(effect_group(0, nullptr, 0, false, false) == EffectNone);
    // A job emote (issue 221): a job's folder right under a race's emote file; nothing else in those files, and no job
    // folder elsewhere.
    const uint32_t war[]{ effect_tag("fl01"), effect_tag("war0"), effect_tag("hm_e") };
    const uint32_t run[]{ effect_tag("cir1"), effect_tag("run0"), effect_tag("gl_e") };
    const uint32_t bow[]{ effect_tag("p001"), effect_tag("bow0"), effect_tag("hm_e") };
    const uint32_t elsewhere[]{ effect_tag("fl01"), effect_tag("war0"), effect_tag("syst") };
    CHECK(effect_job_emote(war, 3) && effect_job_emote(run, 3));
    CHECK(!effect_job_emote(bow, 3) && !effect_job_emote(elsewhere, 3) && !effect_job_emote(war, 1) && !effect_job_emote(nullptr, 0));
    CHECK(effect_group(0, war, 3, false, false) == EffectEmotes && effect_group(0, bow, 3, false, false) == EffectNone);
    CHECK(effect_group(4, war, 3, false, false) == EffectSpells);   // (an action decides first)

    // A glow a body always wears: an elemental's (file 1736, model 436), a snoll of the later files (model 2244), a
    // cluster's fuse run by a script of its own file; not a cure's sparkles on it, an ended script's pieces, a player's.
    const auto body = [](bool script, bool status, bool ended, uint32_t index, uint32_t file, uint32_t model) {
        return effect_body_glow(script, status, ended, index, 0x400, 0x700, file, model); };
    CHECK(body(false, false, false, 0x123, 1736, 436) && body(false, false, false, 0x70c, 1736, 436));
    CHECK(body(true, false, false, 0x123, 1590, 290) && body(false, false, true, 0x123, 1590, 290) && body(true, false, false, 0x123, 52539, 2244));
    CHECK(!body(true, false, false, 0x123, 1400, 290) && !body(true, true, false, 0x123, 1590, 290));
    CHECK(!body(false, false, true, 0x123, 1400, 436) && !body(false, false, false, 0x412, 1736, 436));
    CHECK(!body(false, false, false, UINT32_MAX, 1736, 436) && !effect_body_glow(false, false, false, 0x123, 0, 0, 1736, 436));
    CHECK(effect_body_part(2421, effect_tag("uz00")) == 0 && effect_body_part(2421, effect_tag("gl02")) == 1 && effect_body_part(2417, effect_tag("gl02")) == 0);

    // Whose: you at 0x412, players 0x400 to 0x6ff.
    CHECK(effect_who(0x412, 0x412, 0x400, 0x700) == WhoMine);
    CHECK(effect_who(0x413, 0x412, 0x400, 0x700) == WhoPlayers);
    CHECK(effect_who(0x123, 0x412, 0x400, 0x700) == WhoOthers);
    CHECK(effect_who(0x712, 0x412, 0x400, 0x700) == WhoPets);
    CHECK(effect_who(UINT32_MAX, 0x412, 0x400, 0x700) == WhoUnknown);
    CHECK(effect_who(0x412, 0x412, 0, 0) == WhoUnknown);   // (the client's ranges not found)
    for (const bool mine : { false, true })
        for (const bool players : { false, true })
            for (const bool others : { false, true }) {
                CHECK(effect_who_lights(WhoMine, mine, players, others) == mine);
                CHECK(effect_who_lights(WhoPlayers, mine, players, others) == players);
                CHECK(effect_who_lights(WhoOthers, mine, players, others) == others);
                CHECK(effect_who_lights(WhoPets, mine, players, others) == (mine || players));
                CHECK(effect_who_lights(WhoUnknown, mine, players, others));
            }
    // A doll's owner (the census's owner-less lights): a doll (table 0xd011) owned by the player's actor 0x500, whose
    // entity 0x900 has the id 0x1234 the doll's holder keeps and points back to it.
    std::map<uintptr_t, uintptr_t> mem{ { 0x100, 0xd011 }, { 0x100 + 0xd0, 0x500 }, { 0x100 + 0xe0, 0x1234 }, { 0x500, 0xb0d1 },
        { 0x500 + 0x70, 0x900 }, { 0x900 + 0x78, 0x1234 }, { 0x900 + 0xa0, 0x500 } };
    const auto read = [&](uintptr_t at) { const auto i = mem.find(at); return i == mem.end() ? uintptr_t(0) : i->second; };
    CHECK(effect_doll_owner(0x100, 0xd011, read) == 0x500);
    CHECK(effect_doll_owner(0x500, 0xd011, read) == 0x500);   // (not a doll: itself)
    CHECK(effect_doll_owner(0x100, 0, read) == 0x100);         // (the doll class not found: as before)
    CHECK(effect_doll_owner(0, 0xd011, read) == 0);
    // A doll of a doll: the second's owner has no entity id (0x4000000), its pointer taken as it is.
    mem[0x200] = 0xd011, mem[0x200 + 0xd0] = 0x100, mem[0x200 + 0xe0] = 0x4000000;
    CHECK(effect_doll_owner(0x200, 0xd011, read) == 0x500);
    // An owner gone: its entity no longer has the held id, or no longer points to it.
    mem[0x900 + 0x78] = 0x9999;
    CHECK(effect_doll_owner(0x100, 0xd011, read) == 0);
    mem[0x900 + 0x78] = 0x1234, mem[0x900 + 0xa0] = 0x777;
    CHECK(effect_doll_owner(0x100, 0xd011, read) == 0);
    // A loop of dolls ends after 4.
    mem[0x300] = 0xd011, mem[0x300 + 0xd0] = 0x300, mem[0x300 + 0xe0] = 0x4000000;
    CHECK(effect_doll_owner(0x300, 0xd011, read) == 0x300);
    std::printf("effect kinds: %u checks passed\n", checks);
    return 0;
}
