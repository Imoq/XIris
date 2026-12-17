#pragma once
#include "scene_view_query.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// The zone's water from above: over each unit square of the world, the level of the water there. Made once a zone from
// the game's own water faces (SceneViewGrid::water), for the scenery's shaders (a texture, scenery_renderer.cpp) and the
// helper's water mirror (each pixel's depth under it, beside its own colour). What lies under the level is under water:
// the shoreline is the ground's own, so a square may reach a unit past the water's edge without showing.
namespace xi12::native {
struct WaterMap {
    static constexpr float kNone = 1e30f;   // no water over this square (+y is down: nothing lies below it)
    int width = 0, height = 0;              // squares
    float origin_x = 0, origin_z = 0;       // the world x and z of square (0, 0)'s corner
    std::vector<float> level;               // row by row
    unsigned faces = 0, levels = 0;         // what it was made from: water faces, and how many different levels
    unsigned taken = 0;                     // squares whose faces gave no level, given the level of the water beside them
    // Where one water runs over another (Bastok Markets' upper canal over the lower): the upper water's level, and the
    // height down to which a point belongs to it (its bed and half a unit), each in 64ths of a unit as a signed 16 bits,
    // low and high (0: one water only). Empty in a zone with none; `stacked` such squares.
    std::vector<uint32_t> upper;
    unsigned stacked = 0;
    std::vector<float> marked;   // the levels its faces gave (0 among them where a face gave none)
    // Near the water (kShore squares round it, the map's margin): the level of the nearest water and how many squares
    // away it is (0 on the water itself; kNone and 255 beyond). Original Surface Shading keeps the paint by it, fading by height and
    // by distance (scenery_renderer.cpp): a rule that ended with the water's own squares drew a straight line on Valkurm's
    // beach (its wet sand marked, the dry sand beside it at the level) and left Bibiki's cyan bed beside the marking glaring.
    static constexpr int kShore = 16;
    std::vector<float> shore;
    std::vector<uint8_t> shore_far;
    // On the water: how many squares in from the nearest square without water it lies, the eight ways round (1 at the
    // edge, kInside at most; 0 off the water). The mirror comes in over them where the water is shallow (the scenery's
    // shader reads them smoothed): Valkurm's wet sand is marked a tenth under the level, so its mirror started at a sixth
    // of its share along the marking's edge, a line across the beach.
    static constexpr int kInside = 2;
    std::vector<uint8_t> inside;
    // The water no face gave a level and no water beside it did: a body's squares, its shallowest bed, and how well the
    // sheet it has its level from fits that bed (water_body_sheet; kNone: no sheet seen yet, 0: the sheet lies at 0).
    static constexpr float kBare = 5.5f;
    // `cells`: the sheets' squares it lies in (WaterSheet::kCell units) and how many of its own each holds; x0 to z1: its box.
    struct Cell { int x, z; uint32_t squares; };
    // `shore`: it has a shore of its own at 0.
    struct Body { float shallow = 0, fit = kNone; bool shore = false; std::vector<uint32_t> squares; std::vector<Cell> cells; int x0 = 0, z0 = 0, x1 = 0, z1 = 0; };
    std::vector<Body> unlevelled;
    bool empty() const { return level.empty(); }
    float at(float x, float z) const {
        const float cx = std::floor(x - origin_x), cz = std::floor(z - origin_z);
        if (level.empty() || cx < 0 || cz < 0 || cx >= float(width) || cz >= float(height)) return kNone;
        return level[size_t(cz) * width + size_t(cx)];
    }
    float at(float x, float y, float z) const {   // the level over a point at height y (as the scenery's shader reads it)
        const float lower = at(x, z);
        if (lower == kNone || upper.empty()) return lower;
        const uint32_t u = upper[size_t(std::floor(z - origin_z)) * width + size_t(std::floor(x - origin_x))];
        return u && y < float(int16_t(u >> 16)) / 64 ? float(int16_t(u & 0xFFFF)) / 64 : lower;
    }
};

// The shore round the water and the water's own edge (WaterMap::shore, shore_far, inside) over the squares x0 to x1, z0 to
// z1, from `level`: no square tells of water farther than kShore from it, so only those round the window are looked at.
inline void water_map_edges(WaterMap &map, int x0, int z0, int x1, int z1) {
    map.shore.resize(map.level.size(), WaterMap::kNone);
    map.shore_far.resize(map.level.size(), 255);
    map.inside.resize(map.level.size(), 0);
    const int left = (std::max)(0, x0 - WaterMap::kShore), top = (std::max)(0, z0 - WaterMap::kShore);
    const int wide = (std::min)(map.width - 1, x1 + WaterMap::kShore) - left + 1, deep = (std::min)(map.height - 1, z1 + WaterMap::kShore) - top + 1;
    const auto level = [&](size_t i) { return map.level[(i / wide + top) * map.width + i % wide + left]; };
    std::vector<float> shore(size_t(wide) * deep);
    std::vector<uint8_t> far_away(shore.size(), 255), inside(shore.size(), 0);
    std::vector<uint32_t> front;
    const auto outward = [&](auto &&reached, auto &&enter) {   // a square at a time, the eight ways round
        for (size_t at = 0; at < front.size(); ++at) {
            const uint32_t i = front[at];
            if (reached(i)) continue;
            const int x = int(i % uint32_t(wide)), z = int(i / uint32_t(wide));
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx, nz = z + dz;
                    if (nx < 0 || nz < 0 || nx >= wide || nz >= deep) continue;
                    const size_t n = size_t(nz) * wide + nx;
                    if (enter(i, n)) front.push_back(uint32_t(n));
                }
        }
    };
    // The shore: outward from every square of water, kShore squares at most.
    for (size_t i = 0; i < shore.size(); ++i)
        if ((shore[i] = level(i)) != WaterMap::kNone) far_away[i] = 0, front.push_back(uint32_t(i));
    outward([&](size_t i) { return far_away[i] >= WaterMap::kShore; },
            [&](size_t i, size_t n) { return far_away[n] == 255 && (far_away[n] = uint8_t(far_away[i] + 1), shore[n] = shore[i], true); });
    // Inward: from every square without water into the water, kInside squares at most.
    front.clear();
    for (size_t i = 0; i < shore.size(); ++i)
        if (far_away[i]) front.push_back(uint32_t(i));
    outward([&](size_t i) { return inside[i] >= WaterMap::kInside; },
            [&](size_t i, size_t n) { return !far_away[n] && !inside[n] && (inside[n] = uint8_t(inside[i] + 1), true); });
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const size_t i = size_t(z - top) * wide + (x - left), to = size_t(z) * map.width + x;
            map.shore[to] = shore[i], map.shore_far[to] = far_away[i];
            map.inside[to] = !far_away[i] && !inside[i] ? uint8_t(WaterMap::kInside) : inside[i];   // (out of reach of any dry square: the most)
        }
}

// Each face over the squares it covers and those within a unit of it (corners of the square and of the squares
// round it, tried against the face from above). Two levels over one square: the lower water's, so the higher one's bank
// is not taken for its bed; and where the higher one lies more than a unit over it, the higher one's too, for what lies
// no deeper than its bed (`upper`). Nothing where the faces span more than `limit` units either way (not a zone's water).
// A level of 0 is also what an object says when it gives none (Valkurm's outer sea, 3.9 under its level-0 pieces: its
// tint a hard line along the coast; Buburimu's, 20 under them; in Bastok Markets the lower canal's). So each body of
// such squares (joined edge to edge) takes the level of the water it touches, the nearest first: entered where its bed
// lies under that level, and then whole (a square of it that stands over the level is simply not under water). Not a
// body with a shore of its own at 0 (its shallowest bed within a unit or so of 0: Bastok's upper canal beside the
// lower). That one, and a body that touches no water with a level, is water at 0 (Windurst's ponds, Port Windurst's
// sea: the paint on their beds darkens at 0) until a sheet of the game's shows another height (water_body_sheet: Mog
// Garden's sea lies 1.5 under 0, Dho Gates' lake 3, beds up to 0 and all); and a body is no water until then
// where all of its bed lies more than kBare under 0: Windurst's and Rala's beds lie 2 to 5 under their water, while
// Kamihr Drifts', Moh Gates', Cirdas Caverns' and the Chocobo Circuit's lie 11 to 32 under 0, right under their sheets
// (at 0 their mirror hung in the air, over rocks and people).
inline WaterMap water_map_build(const std::vector<SceneViewWater> &faces, int limit = 4096) {
    WaterMap map;
    float low_x = 1e30f, low_z = 1e30f, high_x = -1e30f, high_z = -1e30f;
    for (const auto &f : faces)
        for (const auto *p : {&f.a, &f.b, &f.c}) {
            if (!std::isfinite(p->x) || !std::isfinite(p->z) || !std::isfinite(f.level)) return map;
            low_x = (std::min)(low_x, p->x), high_x = (std::max)(high_x, p->x), low_z = (std::min)(low_z, p->z), high_z = (std::max)(high_z, p->z);
        }
    if (faces.empty()) return map;
    map.origin_x = std::floor(low_x) - 2 - WaterMap::kShore, map.origin_z = std::floor(low_z) - 2 - WaterMap::kShore;
    const float wide = std::ceil(high_x) + 3 + WaterMap::kShore - map.origin_x, deep = std::ceil(high_z) + 3 + WaterMap::kShore - map.origin_z;
    if (!(wide >= 1 && deep >= 1 && wide <= float(limit) && deep <= float(limit))) return map;
    map.width = int(wide), map.height = int(deep);
    map.level.assign(size_t(map.width) * map.height, WaterMap::kNone);
    std::vector<float> seen, unset(map.level.size(), WaterMap::kNone);   // (unset: a level-0 face's shallowest corner)
    std::vector<float> high(map.level.size(), WaterMap::kNone), high_bed(map.level.size(), -WaterMap::kNone);   // the highest water's level and bed
    static constexpr float offsets[5]{-1.f, 0.f, 0.5f, 1.f, 2.f};
    for (const auto &f : faces) {
        const float ax = f.a.x - map.origin_x, az = f.a.z - map.origin_z, bx = f.b.x - map.origin_x, bz = f.b.z - map.origin_z,
                    cx = f.c.x - map.origin_x, cz = f.c.z - map.origin_z;
        const float d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
        if (std::fabs(d) < 1e-9f) continue;   // seen edge on from above
        const auto uv = [&](float x, float z) {
            return std::pair{((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / d, ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / d};
        };
        const auto inside = [&](float x, float z) { const auto [u, v] = uv(x, z); return u >= -0.02f && v >= -0.02f && u + v <= 1.02f; };
        const float low_y = (std::min)({f.a.y, f.b.y, f.c.y}), high_y = (std::max)({f.a.y, f.b.y, f.c.y});
        const int x0 = (std::max)(0, int(std::floor((std::min)({ax, bx, cx}))) - 2), x1 = (std::min)(map.width - 1, int(std::floor((std::max)({ax, bx, cx}))) + 1);
        const int z0 = (std::max)(0, int(std::floor((std::min)({az, bz, cz}))) - 2), z1 = (std::min)(map.height - 1, int(std::floor((std::max)({az, bz, cz}))) + 1);
        bool used = false;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                bool covers = false;
                for (const float dz : offsets)
                    for (const float dx : offsets) covers = covers || inside(float(x) + dx, float(z) + dz);
                if (!covers) continue;
                used = true;
                if (f.level == 0.f) {
                    float &bed = unset[size_t(z) * map.width + x];
                    bed = (std::min)(bed, (std::min)({f.a.y, f.b.y, f.c.y}));
                    continue;
                }
                float &level = map.level[size_t(z) * map.width + x];
                level = level == WaterMap::kNone ? f.level : (std::max)(level, f.level);
                const size_t i = size_t(z) * map.width + x;
                const auto [u, v] = uv(float(x) + 0.5f, float(z) + 0.5f);   // the bed under the square's middle
                const float bed = std::clamp(u * f.a.y + v * f.b.y + (1 - u - v) * f.c.y, low_y, high_y);
                if (f.level < high[i]) high[i] = f.level, high_bed[i] = bed;
                else if (f.level == high[i]) high_bed[i] = (std::max)(high_bed[i], bed);
            }
        if (!used) continue;
        ++map.faces;
        if (std::find(seen.begin(), seen.end(), f.level) == seen.end() && seen.size() < 4096) seen.push_back(f.level);
    }
    map.levels = unsigned(seen.size());
    map.marked = seen;
    // shortcut: levels and beds past 511 units either way keep the lower water alone; widen the packing if one appears.
    for (size_t i = 0; i < map.level.size(); ++i) {
        const float split = high_bed[i] + 0.5f;
        if (map.level[i] == WaterMap::kNone || !(high[i] < map.level[i] - 1) || std::fabs(high[i]) > 511 || std::fabs(split) > 511) continue;
        if (map.upper.empty()) map.upper.assign(map.level.size(), 0);
        map.upper[i] = uint32_t(uint16_t(int16_t(std::lround(high[i] * 64)))) | uint32_t(uint16_t(int16_t(std::lround(split * 64)))) << 16;
        ++map.stacked;
    }
    high.clear(), high.shrink_to_fit(), high_bed.clear(), high_bed.shrink_to_fit();
    // The bodies of squares without a level of their own, and each one's shallowest bed.
    std::vector<uint32_t> body(map.level.size(), UINT32_MAX), front;
    std::vector<uint8_t> own, entered;   // a body: has a shore of its own at 0; has taken a level
    static constexpr int step[4][2]{{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    const auto level_less = [&](size_t i) { return map.level[i] == WaterMap::kNone && unset[i] != WaterMap::kNone; };
    for (size_t first = 0; first < map.level.size(); ++first) {
        if (!level_less(first) || body[first] != UINT32_MAX) continue;
        const uint32_t id = uint32_t(own.size());
        float shallow = WaterMap::kNone;
        front.assign(1, uint32_t(first));
        body[first] = id;
        for (size_t at = 0; at < front.size(); ++at) {
            const uint32_t i = front[at];
            shallow = (std::min)(shallow, unset[i]);
            const int x = int(i % uint32_t(map.width)), z = int(i / uint32_t(map.width));
            for (const auto &s : step) {
                const int nx = x + s[0], nz = z + s[1];
                if (nx < 0 || nz < 0 || nx >= map.width || nz >= map.height) continue;
                const size_t n = size_t(nz) * map.width + nx;
                if (!level_less(n) || body[n] != UINT32_MAX) continue;
                body[n] = id;
                front.push_back(uint32_t(n));
            }
        }
        own.push_back(shallow >= -1.f && shallow <= 1.5f);
        entered.push_back(0);
    }
    // Outward from the water that has a level, a square at a time.
    front.clear();
    for (size_t i = 0; i < map.level.size(); ++i)
        if (map.level[i] != WaterMap::kNone) front.push_back(uint32_t(i));
    for (size_t at = 0; at < front.size(); ++at) {
        const uint32_t i = front[at];
        const int x = int(i % uint32_t(map.width)), z = int(i / uint32_t(map.width));
        for (const auto &s : step) {
            const int nx = x + s[0], nz = z + s[1];
            if (nx < 0 || nz < 0 || nx >= map.width || nz >= map.height) continue;
            const size_t n = size_t(nz) * map.width + nx;
            if (!level_less(n) || own[body[n]]) continue;
            if (!entered[body[n]] && unset[n] < map.level[i] - 0.5f) continue;
            entered[body[n]] = 1;
            map.level[n] = map.level[i];
            ++map.taken;
            front.push_back(uint32_t(n));
        }
    }
    std::vector<uint32_t> listed(own.size(), UINT32_MAX);
    for (size_t i = 0; i < map.level.size(); ++i) {
        if (!level_less(i)) continue;
        uint32_t &at = listed[body[i]];
        if (at == UINT32_MAX) at = uint32_t(map.unlevelled.size()), map.unlevelled.push_back({unset[i], WaterMap::kNone, own[body[i]] != 0});
        map.unlevelled[at].shallow = (std::min)(map.unlevelled[at].shallow, unset[i]);
        map.unlevelled[at].squares.push_back(uint32_t(i));
    }
    for (auto &b : map.unlevelled) {
        b.x0 = map.width, b.z0 = map.height;
        for (const uint32_t i : b.squares) {
            if (b.shallow <= WaterMap::kBare) map.level[i] = 0.f;
            const int x = int(i % uint32_t(map.width)), z = int(i / uint32_t(map.width));
            b.x0 = (std::min)(b.x0, x), b.x1 = (std::max)(b.x1, x), b.z0 = (std::min)(b.z0, z), b.z1 = (std::max)(b.z1, z);
            b.cells.push_back({int(std::floor((map.origin_x + float(x) + 0.5f) / 4)), int(std::floor((map.origin_z + float(z) + 0.5f) / 4)), 1});   // (WaterSheet::kCell)
        }
        std::sort(b.cells.begin(), b.cells.end(), [](const auto &p, const auto &q) { return p.z != q.z ? p.z < q.z : p.x < q.x; });
        size_t kept = 0;
        for (const auto &c : b.cells)
            if (kept && b.cells[kept - 1].x == c.x && b.cells[kept - 1].z == c.z) ++b.cells[kept - 1].squares;
            else b.cells[kept++] = c;
        b.cells.resize(kept), b.cells.shrink_to_fit();
    }
    water_map_edges(map, 0, 0, map.width - 1, map.height - 1);
    return map;
}

// A square's shore as the scenery's shader reads it off the water: the nearest water's level in 64ths of a unit, low 16
// bits, and how many squares away, high (0: no water near).
// shortcut: a shore level past 511 units either way counts as none near; widen the packing if one appears.
inline uint32_t water_shore_packed(const WaterMap &map, size_t i) {
    if (map.shore.empty() || map.shore_far[i] == 255 || !(std::fabs(map.shore[i]) <= 511)) return 0;
    return uint32_t(uint16_t(int16_t(std::lround(map.shore[i] * 64)))) | uint32_t(map.shore_far[i]) << 16;
}

// The sea the game draws past the water it marks (Kazham's beyond its docks: its sea sheets lie on over a plane of mud at
// the level, dry by the map above): from above, over each square of kCell units, the height of the game's sea sheet
// there (the highest where two lie over it; kNone: none) and how much of the sheet shows there. Made from the sheets'
// draws, each at its own height (Device's effect_sea_note keeps only level sheets of the zone's own placed pictures that
// lie within a unit of a level the zone's water gives). The shaders take a point under it as under water, the mirror
// whole where over half of the sheet shows.
// A sheet: its box on the ground, and over each square of kCell units of the world it touches, row by row from (x0, z0)'s,
// how much of it shows, 0 to 255 (water_sheet_shape; empty: all of it, over its whole box). Ceizak's sheets are round
// and fade out toward the beach: by their boxes the mirror ended in a straight line on its sand.
struct WaterSheet {
    static constexpr float kCell = 4;
    static constexpr float kLies = 0.04f;
    static constexpr uint8_t kUnseen = 12;   // (a share up to this cannot be seen)
    float height, x0, z0, x1, z1;
    std::vector<uint8_t> share;
    int left() const { return int(std::floor(x0 / kCell)); }
    int top() const { return int(std::floor(z0 / kCell)); }
    int width() const { return int(std::floor(x1 / kCell)) - left() + 1; }
    int depth() const { return int(std::floor(z1 / kCell)) - top() + 1; }
    uint8_t shown(int cx, int cz) const {   // (over the world's square cx, cz)
        cx -= left(), cz -= top();
        if (cx < 0 || cz < 0 || cx >= width() || cz >= depth()) return 0;
        return share.empty() ? 255 : share[size_t(cz) * width() + cx];
    }
};
// Lufaise Meadows' lake goes on north of the one sheet the game draws on it, and no file marks that part as water: its
// mirror ended in a straight line across the lake. The sheet's box takes in the whole lake; its banks lie over the level.
// shortcut: this one lake, told by its sheet's own height and box; a list, should another lake need it.
inline void water_sheet_whole_lake(WaterSheet &s) {
    const auto at = [](float v, float want) { return std::fabs(v - want) < 1.f; };
    if (at(s.height, 1.23f) && at(s.x0, 23) && at(s.z0, -30) && at(s.x1, 167) && at(s.z1, 126)) s.x0 = 16, s.z1 = 184;
}
// One triangle of the sheet's draw: its corners' x, z and alpha (0 to 1). `fine`: the sheet's squares, each `parts` by `parts`.
struct WaterSheetCorner { float x, z, alpha; };
inline void water_sheet_triangle(const WaterSheet &s, int parts, std::vector<float> &fine, const WaterSheetCorner &a, const WaterSheetCorner &b, const WaterSheetCorner &c) {
    const float half = WaterSheet::kCell / float(parts), ox = s.left() * WaterSheet::kCell, oz = s.top() * WaterSheet::kCell;
    const int wide = s.width() * parts, deep = s.depth() * parts;
    const float d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
    if (!(std::fabs(d) > 1e-6f)) return;
    const auto cell = [&](float v, float o, int most) { return std::clamp(int(std::floor((v - o) / half)), 0, most - 1); };
    const int left = cell((std::min)({a.x, b.x, c.x}), ox, wide), right = cell((std::max)({a.x, b.x, c.x}), ox, wide);
    const int z0 = cell((std::min)({a.z, b.z, c.z}), oz, deep), z1 = cell((std::max)({a.z, b.z, c.z}), oz, deep);
    for (int z = z0; z <= z1; ++z) {
        // (only the squares of the row between the triangle's sides: Buburimu's sea is hundreds of triangles over a
        // thousand units, and every square of each one's box tried took 37 ms)
        const float pz = oz + (float(z) + 0.5f) * half;
        float from = 1e30f, to = -1e30f;
        for (const auto &[p, q] : {std::pair{&a, &b}, std::pair{&b, &c}, std::pair{&c, &a}}) {
            if ((p->z > pz) == (q->z > pz)) continue;
            const float x = p->x + (q->x - p->x) * (pz - p->z) / (q->z - p->z);
            from = (std::min)(from, x), to = (std::max)(to, x);
        }
        if (!(from <= to)) continue;
        const int x1 = (std::min)(right, int(std::floor((to - ox) / half)) + 1);
        for (int x = (std::max)(left, int(std::floor((from - ox) / half)) - 1); x <= x1; ++x) {
            const float px = ox + (float(x) + 0.5f) * half;
            const float u = ((b.z - c.z) * (px - c.x) + (c.x - b.x) * (pz - c.z)) / d, v = ((c.z - a.z) * (px - c.x) + (a.x - c.x) * (pz - c.z)) / d;
            if (u < -1e-4f || v < -1e-4f || u + v > 1.0001f) continue;
            float &f = fine[size_t(z) * wide + x];
            f = (std::max)({f, u * a.alpha + v * b.alpha + (1 - u - v) * c.alpha, 0.f});
        }
    }
}
// The sheet's share from its triangles (`corner(i)`: the index of its i-th triangle corner, three a triangle), against
// the most its corners show (a sheet thin all over is still the sea). Where it lies but cannot be seen it keeps kLies: over
// a deep bed that is water too (Bibiki's west shore: the bed is painted as water, its sheet all but gone there).
template<class Corner> void water_sheet_shape(WaterSheet &s, const std::vector<WaterSheetCorner> &corners, size_t triangles, Corner &&corner) {
    if (!(s.x1 - s.x0 <= 8192 && s.z1 - s.z0 <= 8192)) return;
    const size_t wide = size_t(s.width()), deep = size_t(s.depth());
    const int parts = wide * deep > 16384 ? 1 : 2;   // (a sheet over 512 units each way: one look a square is enough, and a quarter of the time)
    std::vector<float> fine(wide * deep * parts * parts, -1.f);   // (-1: the sheet does not lie here)
    for (size_t t = 0; t < triangles; ++t) {
        const size_t i = corner(3 * t), j = corner(3 * t + 1), k = corner(3 * t + 2);
        if (i < corners.size() && j < corners.size() && k < corners.size()) water_sheet_triangle(s, parts, fine, corners[i], corners[j], corners[k]);
    }
    const float most = fine.empty() ? 0.f : *std::max_element(fine.begin(), fine.end());
    if (!(most > 0)) return;
    s.share.resize(wide * deep);
    for (size_t z = 0; z < deep; ++z)
        for (size_t x = 0; x < wide; ++x) {
            const size_t i = (z * wide * parts + x) * parts;
            const auto shows = [&](size_t n) { return fine[n] < 0 ? 0.f : WaterSheet::kLies + (1 - WaterSheet::kLies) * fine[n] / most; };
            const float sum = parts == 1 ? 4 * shows(i) : shows(i) + shows(i + 1) + shows(i + wide * 2) + shows(i + wide * 2 + 1);
            s.share[z * wide + x] = uint8_t(sum / 4 * 255 + 0.5f);
        }
}
// The open sea past the marked water counts over its sheet's whole box, where the bed lies deep under it: beside its
// triangles the game may draw no more than a bed painted as water (a strip off Bibiki's west shore). A pond's sheet, the
// surface of a body (water_body_sheet), keeps to its triangles: a lower floor beside the pond is dry.
inline void water_sheet_open(WaterSheet &s) {
    for (uint8_t &v : s.share) v = (std::max)(v, uint8_t(WaterSheet::kLies * 255 + 0.5f));
}
// A sheet of the game's over water the zone's file gives no height (WaterMap::unlevelled): the body takes the sheet's,
// where the sheet lies over half of it, or half of the sheet and a tenth of the body lie over each other. Of several the
// one nearest the body's shallowest bed, over it rather than under; one within a unit of 0 ends it: that water is at 0.
// `shown`: the sheet can be seen. One that cannot says the body has no water now, until another shows (Ro'Maeve's pools:
// the game draws their water at a twentieth), but nothing of a body with its own shore at 0. `changed`: the map did;
// `body`: the sheet is such a body's surface. (The game draws a sheet only in view, so a body may wait for its own.)
struct WaterBodySheet { bool changed = false, body = false; };
inline WaterBodySheet water_body_sheet(WaterMap &map, const WaterSheet &s, bool shown = true) {
    WaterBodySheet said;
    const bool zero = std::fabs(s.height) <= 1.f;
    size_t whole = 0;   // (its own size, counted when a body first asks)
    for (auto &b : map.unlevelled) {
        if (!(b.fit > 0)) continue;
        const float was = map.level[b.squares.front()];
        const float fit = zero ? 0.f : 0.01f + (s.height <= b.shallow ? b.shallow - s.height : s.height - b.shallow + 1);
        const bool takes = shown ? fit < b.fit : b.fit == WaterMap::kNone && !zero && !b.shore;
        if (!takes && !(shown && std::fabs(was - s.height) <= 0.25f)) continue;
        size_t over = 0;
        for (const auto &c : b.cells) if (s.shown(c.x, c.z) > 127) over += c.squares;
        if (!over) continue;
        if (!whole) whole = (s.share.empty() ? size_t(s.width()) * s.depth() : size_t(std::count_if(s.share.begin(), s.share.end(), [](uint8_t v) { return v > 127; }))) * size_t(WaterSheet::kCell * WaterSheet::kCell);
        if (!(over * 2 >= b.squares.size() || (over * 2 >= whole && over * 10 >= b.squares.size()))) continue;
        said.body = said.body || (shown && !zero);
        if (!takes) continue;
        if (shown) b.fit = fit;
        const float level = !shown ? WaterMap::kNone : zero ? 0.f : s.height;
        if (was == level || std::fabs(was - level) < 0.02f) continue;
        for (const uint32_t i : b.squares) map.level[i] = level;
        if (shown && std::find(map.marked.begin(), map.marked.end(), level) == map.marked.end()) map.marked.push_back(level);
        water_map_edges(map, (std::max)(0, b.x0 - WaterMap::kShore), (std::max)(0, b.z0 - WaterMap::kShore),
                        (std::min)(map.width - 1, b.x1 + WaterMap::kShore), (std::min)(map.height - 1, b.z1 + WaterMap::kShore));
        said.changed = true;
    }
    return said;
}
// Whether a level sheet at `height` is the sea past the marked water: most of its points (x, z) lie where the zone's
// water gives no level within a unit of it. The game's waves along a shore (Valkurm's `nmic`, `nmka`: strips over the
// marked water) are not: their boxes reached over the beach, and its wet sand took the sea's whole mirror.
inline bool water_sheet_past_marked(const WaterMap &map, const float (*points)[2], size_t count, float height) {
    size_t marked = 0;
    for (size_t i = 0; i < count; ++i)
        marked += std::fabs(map.at(points[i][0], points[i][1]) - height) <= 1.f;
    return count && marked * 2 < count;
}
struct WaterSheets {
    static constexpr float kCell = WaterSheet::kCell;
    int width = 0, height = 0;
    float origin_x = 0, origin_z = 0;
    std::vector<float> level, share;   // (share: 0 to 1, the most of any sheet over the square)
    bool empty() const { return level.empty(); }
    float at(float x, float z) const {
        const float cx = std::floor((x - origin_x) / kCell), cz = std::floor((z - origin_z) / kCell);
        if (level.empty() || cx < 0 || cz < 0 || cx >= float(width) || cz >= float(height)) return WaterMap::kNone;
        return level[size_t(cz) * width + size_t(cx)];
    }
};
inline WaterSheets water_sheets_build(const std::vector<WaterSheet> &sheets, int limit = 2048) {
    WaterSheets map;
    float low_x = 1e30f, low_z = 1e30f, high_x = -1e30f, high_z = -1e30f;
    for (const auto &s : sheets) {
        if (!(std::isfinite(s.height) && std::isfinite(s.x0) && std::isfinite(s.z0) && std::isfinite(s.x1) && std::isfinite(s.z1))) return map;
        low_x = (std::min)(low_x, s.x0), low_z = (std::min)(low_z, s.z0), high_x = (std::max)(high_x, s.x1), high_z = (std::max)(high_z, s.z1);
    }
    if (sheets.empty()) return map;
    const float k = WaterSheets::kCell;
    map.origin_x = std::floor(low_x / k) * k, map.origin_z = std::floor(low_z / k) * k;
    const float wide = std::ceil((high_x - map.origin_x) / k) + 1, deep = std::ceil((high_z - map.origin_z) / k) + 1;
    if (!(wide >= 1 && deep >= 1 && wide <= float(limit) && deep <= float(limit))) return map;
    map.width = int(wide), map.height = int(deep);
    map.level.assign(size_t(map.width) * map.height, WaterMap::kNone);
    map.share.assign(map.level.size(), 0.f);
    const int left = int(std::floor(map.origin_x / k)), top = int(std::floor(map.origin_z / k));
    for (const auto &s : sheets) {
        const int x0 = s.left() - left, z0 = s.top() - top, across = s.width(), down = (std::min)(s.depth(), map.height - z0);
        for (int z = 0; z < down; ++z)
            for (int x = 0; x < across && x0 + x < map.width; ++x) {
                const uint8_t shown = s.share.empty() ? 255 : s.share[size_t(z) * across + x];
                if (!shown) continue;
                const size_t i = size_t(z0 + z) * map.width + (x0 + x);
                // (+y is down: the highest, of those that can be seen there if any can)
                const bool seen = shown > WaterSheet::kUnseen, had = map.share[i] * 255 > WaterSheet::kUnseen;
                if (seen && !had) map.level[i] = s.height;
                else if (seen || !had) map.level[i] = (std::min)(map.level[i], s.height);
                map.share[i] = (std::max)(map.share[i], shown / 255.f);
            }
    }
    return map;
}
}
