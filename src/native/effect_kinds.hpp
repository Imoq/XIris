// Which of the game's effects give light, in which of Effect Lighting's groups, and whose they are (effect_lights.inl),
// apart from the game, so the rules are checked offline (tests/effect-kinds-test.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace xi12::native {

// A resource's four-character name as the game keeps it at +0x20 (the first character in the low byte).
constexpr uint32_t effect_tag(const char (&name)[5]) {
    return uint32_t(uint8_t(name[0])) | uint32_t(uint8_t(name[1])) << 8 | uint32_t(uint8_t(name[2])) << 16 | uint32_t(uint8_t(name[3])) << 24;
}

// Effect Lighting's groups, each with its own strength (LookOptions: spell_light, ability_light, skill_light,
// monster_light, pet_light, item_light, craft_light, weapon_light, emote_light).
enum EffectGroup : uint32_t { EffectNone, EffectSpells, EffectAbilities, EffectSkills, EffectMonsters, EffectPets, EffectItems,
                              EffectCrafting, EffectGlows, EffectEmotes, EffectBodies, EffectGroups };

constexpr bool effect_chain_has(const uint32_t *chain, size_t links, uint32_t tag) {
    for (size_t i = 0; i < links; ++i) if (chain[i] == tag) return true;
    return false;
}
// A job emote's effect (/jobemote; issue 221): a folder named after the job (`war0` ... `run0`, the 22 jobs) right under
// the top of a race's emote file (`hm_e`, `hf_e`, `em_e`, `ef_e`, `tm_e`, `tf_e`, `mt_e`, `gl_e`). It lights as a weapon's
// glow does (its own light a character), on its own dial (EffectEmotes, emote_light).
constexpr bool effect_job_emote(const uint32_t *chain, size_t links) {
    if (links < 2) return false;
    bool race = false;
    for (const uint32_t top : { effect_tag("hm_e"), effect_tag("hf_e"), effect_tag("em_e"), effect_tag("ef_e"), effect_tag("tm_e"),
                                effect_tag("tf_e"), effect_tag("mt_e"), effect_tag("gl_e") })
        race = race || chain[links - 1] == top;
    if (!race) return false;
    const uint32_t job = chain[links - 2];
    for (const uint32_t dir : { effect_tag("war0"), effect_tag("mnk0"), effect_tag("whm0"), effect_tag("blm0"), effect_tag("rdm0"),
                                effect_tag("thf0"), effect_tag("pld0"), effect_tag("drk0"), effect_tag("bst0"), effect_tag("brd0"),
                                effect_tag("rng0"), effect_tag("sam0"), effect_tag("nin0"), effect_tag("drg0"), effect_tag("smn0"),
                                effect_tag("blu0"), effect_tag("cor0"), effect_tag("pup0"), effect_tag("dnc0"), effect_tag("sch0"),
                                effect_tag("geo0"), effect_tag("run0") })
        if (job == dir) return true;
    return false;
}

// The group of an effect element: `action` its script's action kind (0: none or no script), `chain` the names from its
// generator up to the top resource of its data file (the top last), `glow` a looping glow on gear (an `aura` folder in a
// script without an action: Relic, Mythic and Empyrean weapons; the game's data has `aura` folders in weapon files only),
// `pet` the script's caster or target a pet or trust (with action 11, its caster). A job emote has no action either
// (effect_job_emote).
// The action kinds (the game's): weapon skills 3, magic 4, items 5, job abilities 6, monsters' moves 11, pets' abilities
// 13, Dancer 14, Rune Fencer 15; melee 1 and ranged 2 give none. Jug pets' and automatons' moves come as monsters'
// moves (11): a pet casting one counts as a pet (the ability census of December 13, 2026: 132 of 158 pets' moves).
// Without an action: a synthesis (its crystal effect's top,
// `cris`, whatever the outcome), the circle under a caster before the spell's own script runs (`syst`'s casting
// folders), a pet's or trust's arrival. A cure's sparkles on its target (`damv`, run by the scripts `curv` and `misv`)
// give none: lit in play (December 9, 2026), the target went dark as they ended and nothing else looked better.
constexpr EffectGroup effect_group(uint32_t action, const uint32_t *chain, size_t links, bool glow, bool pet) {
    const uint32_t top = links ? chain[links - 1] : 0;
    if ((!action || action == 5) && top == effect_tag("cris")) return EffectCrafting;
    switch (action) {
    case 4: return EffectSpells;
    case 6: case 14: case 15: return EffectAbilities;
    case 3: return EffectSkills;
    case 11: return pet ? EffectPets : EffectMonsters;
    case 13: return EffectPets;
    case 5: return EffectItems;
    case 0: break;
    default: return EffectNone;
    }
    if (glow) return EffectGlows;
    if (effect_job_emote(chain, links)) return EffectEmotes;
    if (top == effect_tag("syst"))
        for (const uint32_t dir : { effect_tag("neri"), effect_tag("ner3"), effect_tag("ner4"), effect_tag("ner5"), effect_tag("nrao"),
                                    effect_tag("fath"), effect_tag("geom") })
            if (effect_chain_has(chain, links, dir)) return EffectSpells;
    return pet ? EffectPets : EffectNone;
}

// Whether an effect is a glow that a creature or a thing always wears (EffectBodies: an elemental's fire, a portal's swirl),
// by the actor it rides: no script runs it (`script`, or one that has `ended`), or one without an action runs it from
// the body's own data file (a cluster's fuses, an effigy's glow; so no cure's sparkles). Never a player's: `index` the
// actor's entity index, `players`..`players_end` the client's players. `file` the effect's data file, `model` the body's
// (a creature's or an NPC's: files 1300 up for models under 1500, 51795 up from there).
constexpr bool effect_body_glow(bool script, bool status, bool ended, uint32_t index, uint32_t players, uint32_t players_end,
                                uint32_t file, uint32_t model) {
    if (index == UINT32_MAX || !players_end || (index >= players && index < players_end)) return false;
    return (!script && !ended) || (!status && model && model < 3000 && file == (model < 1500 ? 1300 + model : 51795 + model - 1500));
}

// Which light of its body a glow's piece (its generator's name) belongs to: 0, all of them, but the Odyssean Passage's
// (model 2421): the blue swirl's 0, the pink glow's at its foot 1.
constexpr uint32_t effect_body_part(uint32_t model, uint32_t piece) {
    if (model != 2421) return 0;
    for (const uint32_t swirl : { effect_tag("bg00"), effect_tag("gl00"), effect_tag("uz00"), effect_tag("uz01"), effect_tag("rng0"), effect_tag("rng1") })
        if (piece == swirl) return 0;
    return 1;
}

// Whose an effect is, from its caster's entity index: `player` yours (UINT32_MAX: not known), `players`..`players_end`
// the client's players (0, 0: not known).
enum EffectWho : uint32_t { WhoUnknown, WhoMine, WhoPlayers, WhoOthers, WhoPets };
constexpr EffectWho effect_who(uint32_t index, uint32_t player, uint32_t players, uint32_t players_end) {
    if (index == UINT32_MAX || !players_end) return WhoUnknown;
    if (index == player) return WhoMine;
    if (index >= players && index < players_end) return WhoPlayers;
    return index >= players_end ? WhoPets : WhoOthers;
}
// Whether it lights with "your", "other players'" and "monsters' and NPCs'" effects on or off. A pet's or trust's
// owner is not read: theirs light while yours or other players' do. What is not known lights.
constexpr bool effect_who_lights(EffectWho who, bool mine, bool players, bool others) {
    return who == WhoMine ? mine : who == WhoPlayers ? players : who == WhoOthers ? others : who == WhoPets ? mine || players : true;
}

// The character behind a script's caster or target. Many parts of an action (a weapon skill's, an item's, a trust's)
// run with a doll as their actor: a helper of the game's with no entity of its own, so no index to read (the ability
// census of December 13, 2026: their light had no owner). A doll keeps its owner's actor in a holder at +0xc4: the
// pointer at +0xd0, the owner entity's id at +0xe0 (0x4000000: an owner with no entity, a doll again). The game follows
// a doll to its owner whenever it asks for a script's caster (FFXiMain 0x10062770); so does this, up to 4 dolls deep.
// An owner with an entity is taken only if that entity (+0x70) has the holder's id (+0x78) and points back to it
// (+0xa0), the game's own check of a held actor (0x10081550). `doll` the doll class's table; `read` a guarded read of
// a pointer-sized word, 0 where unreadable. 0: an owner gone.
template <class Read> uintptr_t effect_doll_owner(uintptr_t actor, uintptr_t doll, Read read) {
    for (int depth = 0; depth < 4 && actor && doll && read(actor) == doll; ++depth) {
        const uintptr_t owner = read(actor + 0xd0), id = read(actor + 0xe0);
        if (owner && id != 0x4000000u) {
            const uintptr_t entity = read(owner + 0x70);
            if (!entity || read(entity + 0x78) != id || read(entity + 0xa0) != owner) return 0;
        }
        actor = owner;
    }
    return actor;
}

}  // namespace xi12::native
