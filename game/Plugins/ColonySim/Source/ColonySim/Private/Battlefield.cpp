#include "ColonySim/Battlefield.h"

#include "BattleDeal.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {
// Cells off the field's south edge the player starts (addBattlefieldPlayer).
constexpr int kBattlePlayerOff = 3;

constexpr int kBattleDefaultMap = 160;
constexpr int kBattleClearMargin = 12;  // plants cleared this far round the field
constexpr int kBattleSpawnDepth = 8;    // a side stands in a band this deep behind its first sandbag line
constexpr int kBattleLineGap = 5;       // its first line this far in front of where it stands
constexpr int kBattleSecondLine = 12;   // and a staggered second line this far in front

struct BattleRect {
    int x0, y0, x1, y1;  // inclusive
    bool overlaps(const BattleRect& o, int pad) const {
        return !(x1 + pad < o.x0 || o.x1 + pad < x0 || y1 + pad < o.y0 || o.y1 + pad < y0);
    }
};

template <typename T>
void battleShuffle(std::vector<T>& v, Rng& rng) {
    for (size_t i = v.size(); i > 1; --i) {
        const size_t j = rng.below(static_cast<uint32_t>(i));
        std::swap(v[i - 1], v[j]);
    }
}

// Builds a finished building at `cell` (a blueprint completed at once), true if it stands.
bool battleBuild(Sim& sim, DefId def, DefId stuff, CellPos cell, Rot4 rot) {
    if (!def.valid() || !sim.map().inBounds(cell) || !sim.map().groundWalkable(cell) || sim.map().buildingAt(cell) != kNoEntity) {
        return false;
    }
    std::string error;
    const Entity site = sim.construction().placeBlueprint(def, stuff, cell, rot, error);
    return site != kNoEntity && sim.construction().complete(site) != kNoEntity;
}

}  // namespace

std::vector<std::string> battlePeoples(const Def& rules) {
    std::vector<std::string> out;
    for (size_t i = 0; i < rules.count("lineages"); ++i) {
        out.push_back(rules.textAt("lineages", i));
    }
    return out;
}

bool battleDeal(const DefDatabase& defs, const Def& rules, int count, double more, const std::vector<std::string>& peoples,
                Rng& rng, BattleDealt& out, std::string& error) {
    out = BattleDealt{};
    std::vector<std::string> arms;
    for (size_t i = 0; i < rules.count("weapons"); ++i) {
        arms.push_back(rules.textAt("weapons", i));
    }
    if (arms.empty()) {
        error = "BattlefieldRules lists no weapons";
        return false;
    }
    for (const std::string& people : peoples) {
        if (defs.find("Lineages", people) == nullptr) {
            error = "BattlefieldRules names no such lineage: " + people;
            return false;
        }
    }
    const auto scaled = [](int64_t n, double by) { return static_cast<int>(std::lround(static_cast<double>(n) * by)); };
    std::vector<RaidSystem::SkirmishFighter> fighters;
    std::vector<bool> armoured;
    const int naked = std::min(count, scaled(rules.integer("naked", count / 2), more));
    for (int i = 0; i < naked; ++i) {
        fighters.emplace_back();
        armoured.push_back(false);
    }
    for (size_t g = 0; g < rules.count("gearSets") && static_cast<int>(fighters.size()) < count; ++g) {
        bool heavy = false;
        const RaidSystem::SkirmishFighter dressed = battleGearSet(rules, g, heavy);
        const int many = scaled(rules.integer(("gearSets." + std::to_string(g) + ".count").c_str(), 1), std::max(1.0, more));
        for (int i = 0; i < many && static_cast<int>(fighters.size()) < count; ++i) {
            fighters.push_back(dressed);
            armoured.push_back(heavy);
        }
    }
    while (static_cast<int>(fighters.size()) < count) {
        fighters.push_back(fighters.size() > static_cast<size_t>(naked) ? fighters[static_cast<size_t>(naked)] : RaidSystem::SkirmishFighter{});
        armoured.push_back(false);
    }
    std::vector<size_t> order(fighters.size());
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    battleShuffle(order, rng);
    battleShuffle(arms, rng);
    std::vector<std::string> born = peoples;
    battleShuffle(born, rng);
    out.races = std::min(count, static_cast<int>(born.size()));
    for (size_t i = 0; i < order.size(); ++i) {
        RaidSystem::SkirmishFighter f = fighters[order[i]];
        f.weapon = arms[i % arms.size()];
        if (!born.empty()) {
            f.lineage = born[i % born.size()];
            out.winged += lineageFlies(defs, f.lineage) ? 1 : 0;
        }
        out.naked += f.apparel.empty() ? 1 : 0;
        out.armoured += armoured[order[i]] ? 1 : 0;
        out.fighters.push_back(std::move(f));
    }
    return true;
}

RaidSystem::SkirmishFighter battleGearSet(const Def& rules, size_t set, bool& heavy) {
    const std::string base = "gearSets." + std::to_string(set);
    RaidSystem::SkirmishFighter dressed;
    heavy = false;
    for (size_t a = 0; a < rules.count((base + ".apparel").c_str()); ++a) {
        const std::string at = base + ".apparel." + std::to_string(a);
        RaidSystem::SkirmishWear wear{rules.text((at + ".thing").c_str()), rules.text((at + ".stuff").c_str())};
        heavy = heavy || wear.thing == "Apparel_MarineArmor" || wear.thing == "Apparel_ReconArmor" || wear.thing == "Apparel_CataphractArmor";
        dressed.apparel.push_back(std::move(wear));
    }
    return dressed;
}

int battlefieldMapSize(const DefDatabase& defs) {
    const Def* rules = defs.find("Rules", "BattlefieldRules");
    return rules != nullptr ? static_cast<int>(rules->integer("mapSize", kBattleDefaultMap)) : kBattleDefaultMap;
}

std::string setUpBattlefield(Sim& sim, uint64_t seed, BattlefieldCounts& counts, int perSide) {
    counts = BattlefieldCounts{};
    const DefDatabase& defs = sim.defs();
    const Def* rules = defs.find("Rules", "BattlefieldRules");
    if (rules == nullptr || rules->count("sides") < 2) {
        return "the data has no BattlefieldRules with two sides";
    }
    if (!sim.setupErrors().empty()) {
        return "the sim could not be set up: " + sim.setupErrors().front();
    }
    Rng rng(seed ^ 0xBA77'1EF1'E1D0'0001ULL, 7);
    const Map& map = sim.map();
    const int distance = std::max(20, static_cast<int>(rules->integer("sideDistance", 76)));
    // A bigger battle than the side the rules' numbers are for: the front grows with the square root of the numbers, so a big one is also
    // a denser one, and the cover on it and the gear dealt out grow with it.
    if (perSide <= 0) {
        perSide = static_cast<int>(rules->integer("perSide", 0));
    }
    const int usual = std::max(1, static_cast<int>(rules->integer("sides.0.count", 30)));
    const double more = perSide > 0 ? static_cast<double>(perSide) / static_cast<double>(usual) : 1.0;
    const auto scaled = [](int64_t n, double by) { return static_cast<int>(std::lround(static_cast<double>(n) * by)); };
    const double wider = std::max(1.0, std::sqrt(more));
    const int front = std::max(10, scaled(rules->integer("frontWidth", 48), wider));
    const CellPos mid{map.width() / 2, map.height() / 2, 0};
    const int ax = mid.x - distance / 2;  // side 0 (west) stands here, facing east
    const int bx = mid.x + distance / 2;  // side 1 (east), facing west
    if (ax - kBattleSpawnDepth - kBattleClearMargin < 0 || bx + kBattleSpawnDepth + kBattleClearMargin >= map.width() ||
        mid.y - front / 2 - kBattleClearMargin < 0 || mid.y + front / 2 + kBattleClearMargin >= map.height()) {
        return "the map is too small for the battlefield";
    }
    counts.middle = mid;
    counts.front = front;
    counts.centre[0] = CellPos{ax - kBattleSpawnDepth / 2, mid.y, 0};
    counts.centre[1] = CellPos{bx + kBattleSpawnDepth / 2, mid.y, 0};

    // The field is open ground: no plants on it.
    for (int y = mid.y - front / 2 - kBattleClearMargin; y <= mid.y + front / 2 + kBattleClearMargin; ++y) {
        for (int x = ax - kBattleSpawnDepth - kBattleClearMargin; x <= bx + kBattleSpawnDepth + kBattleClearMargin; ++x) {
            sim.plants().remove(CellPos{x, y, 0});
        }
    }

    // Two sandbag lines in front of each side: segments across the front with gaps to move through, the second line
    // staggered against the first.
    const DefId sandbag = defs.idOf("Things", "Sandbags");
    const DefId sandStuff = defs.idOf("Things", rules->text("sandbagStuff", "Cloth"));
    const int segments = std::max(1, scaled(rules->integer("sandbagSegments", 6), wider));
    const int length = std::max(1, static_cast<int>(rules->integer("sandbagLength", 5)));
    const int pitch = front / segments;
    for (int side = 0; side < 2; ++side) {
        const int dir = side == 0 ? 1 : -1;  // towards the enemy
        const int baseX = side == 0 ? ax : bx;
        for (int line = 0; line < 2; ++line) {
            const int x = baseX + dir * (line == 0 ? kBattleLineGap : kBattleSecondLine);
            const int offset = line == 0 ? 0 : pitch / 2;
            const int count = line == 0 ? segments : segments - 1;
            for (int s = 0; s < count; ++s) {
                const int y0 = mid.y - front / 2 + offset + s * pitch + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, pitch - length))));
                const int len = line == 0 ? length : std::max(2, length - 2);
                for (int i = 0; i < len; ++i) {
                    counts.sandbags += battleBuild(sim, sandbag, sandStuff, CellPos{x, y0 + i, 0}, Rot4::North) ? 1 : 0;
                }
                // A short arm back at one end, so the segment gives some cover from the side too.
                if (rng.below(2) == 0) {
                    counts.sandbags += battleBuild(sim, sandbag, sandStuff, CellPos{x - dir, rng.below(2) == 0 ? y0 : y0 + len - 1, 0}, Rot4::North) ? 1 : 0;
                }
            }
        }
    }

    // Ruined buildings in no man's land: walls with doorway gaps and broken stretches, not overlapping.
    const DefId wall = defs.idOf("Things", "Wall");
    const DefId ruinStuff = defs.idOf("Things", rules->text("ruinStuff", "BlocksGranite"));
    const int ruins = scaled(rules->integer("ruins", 4), wider);
    const int fieldX0 = ax + kBattleSecondLine + 4;
    const int fieldX1 = bx - kBattleSecondLine - 4;
    std::vector<BattleRect> taken;
    for (int r = 0; r < ruins; ++r) {
        for (int attempt = 0; attempt < 60; ++attempt) {
            const int w = 5 + static_cast<int>(rng.below(4));
            const int h = 4 + static_cast<int>(rng.below(4));
            const int spanX = fieldX1 - fieldX0 - w;
            const int spanY = front - h;
            if (spanX <= 0 || spanY <= 0) {
                break;
            }
            const BattleRect rect{fieldX0 + static_cast<int>(rng.below(static_cast<uint32_t>(spanX))),
                                  mid.y - front / 2 + static_cast<int>(rng.below(static_cast<uint32_t>(spanY))), 0, 0};
            const BattleRect full{rect.x0, rect.y0, rect.x0 + w - 1, rect.y0 + h - 1};
            if (std::any_of(taken.begin(), taken.end(), [&](const BattleRect& o) { return o.overlaps(full, 4); })) {
                continue;
            }
            taken.push_back(full);
            // A doorway on each long side, and about a quarter of the rest fallen.
            const int doorA = 1 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w - 3))));
            const int doorB = 1 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w - 3))));
            for (int dy = 0; dy < h; ++dy) {
                for (int dx = 0; dx < w; ++dx) {
                    const bool outline = dx == 0 || dy == 0 || dx == w - 1 || dy == h - 1;
                    if (!outline) {
                        continue;
                    }
                    const bool door = (dy == 0 && (dx == doorA || dx == doorA + 1)) || (dy == h - 1 && (dx == doorB || dx == doorB + 1));
                    if (door || rng.below(100) < 25) {
                        continue;
                    }
                    counts.ruinWalls += battleBuild(sim, wall, ruinStuff, CellPos{full.x0 + dx, full.y0 + dy, 0}, Rot4::North) ? 1 : 0;
                }
            }
            break;
        }
    }

    // Barricades scattered over no man's land, side on to the fighting, in ones and twos.
    const DefId barricade = defs.idOf("Things", "Barricade");
    const DefId barStuff = defs.idOf("Things", rules->text("barricadeStuff", "Steel"));
    const int barricades = scaled(rules->integer("barricades", 14), wider);
    for (int b = 0; b < barricades; ++b) {
        for (int attempt = 0; attempt < 30; ++attempt) {
            const CellPos c{fieldX0 - 6 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, fieldX1 - fieldX0 + 12)))),
                            mid.y - front / 2 + static_cast<int>(rng.below(static_cast<uint32_t>(front))), 0};
            const BattleRect here{c.x, c.y, c.x, c.y + 1};
            if (std::any_of(taken.begin(), taken.end(), [&](const BattleRect& o) { return o.overlaps(here, 1); })) {
                continue;
            }
            int built = battleBuild(sim, barricade, barStuff, c, Rot4::East) ? 1 : 0;
            if (built > 0 && rng.below(2) == 0) {
                built += battleBuild(sim, barricade, barStuff, CellPos{c.x, c.y + 1, 0}, Rot4::East) ? 1 : 0;
            }
            if (built > 0) {
                counts.barricades += built;
                taken.push_back(here);
                break;
            }
        }
    }

    // The fighters: per side the naked share, then each gear set, the rest in plain clothes, dealt out at random; every
    // fighter on a side has a different weapon (the list shuffled; it wraps round only if a side is bigger than it).
    // People of every race on both sides, as many of each as it comes out, dealt out like the weapons: so winged people come with
    // bows, guns and blades alike.
    const std::vector<std::string> peoples = battlePeoples(*rules);
    for (int side = 0; side < 2; ++side) {
        const std::string sideBase = "sides." + std::to_string(side);
        const std::string faction = rules->text((sideBase + ".faction").c_str());
        const int count = std::clamp(perSide > 0 ? perSide : static_cast<int>(rules->integer((sideBase + ".count").c_str(), 30)), 1, 400);
        counts.factions[side] = faction;
        BattleDealt dealtSide;
        std::string wrong;
        if (!battleDeal(defs, *rules, count, more, peoples, rng, dealtSide, wrong)) {
            return wrong;
        }
        counts.races[side] = dealtSide.races;
        counts.winged[side] = dealtSide.winged;
        counts.naked[side] = dealtSide.naked;
        counts.armoured[side] = dealtSide.armoured;
        const std::vector<RaidSystem::SkirmishFighter>& dealt = dealtSide.fighters;

        // Where they stand: a band behind their first sandbag line, a metre apart (every other cell), in random order.
        const int x0 = side == 0 ? ax - kBattleSpawnDepth : bx;
        std::vector<CellPos> cells;
        for (int y = mid.y - front / 2; y <= mid.y + front / 2; ++y) {
            for (int x = x0; x <= x0 + kBattleSpawnDepth; ++x) {
                const CellPos c{x, y, 0};
                if ((x + y) % 2 == 0 && map.walkable(c) && map.obstacleDm(c) == 0 && map.buildingAt(c) == kNoEntity) {
                    cells.push_back(c);
                }
            }
        }
        battleShuffle(cells, rng);
        if (cells.size() < dealt.size()) {
            return "no room on the field for side " + std::to_string(side + 1);
        }
        std::string error;
        const uint32_t squad = sim.raids().startSkirmish(faction, dealt, cells, counts.centre[1 - side], error);
        if (squad == 0) {
            return "side " + std::to_string(side + 1) + " (" + faction + "): " + error;
        }
        counts.squads[side] = squad;
        // Grenadiers (the side's `grenades`): the first `fighters` of its gunmen each carry `count` of `thing`, as a
        // raid's grenadiers do, so the AI's throws (flushing a target out of cover) show in the battle.
        const std::string grenade = rules->text((sideBase + ".grenades.thing").c_str());
        const DefId grenadeDef = grenade.empty() ? DefId{} : sim.defs().idOf("Things", grenade);
        int grenadiers = grenadeDef.valid() ? scaled(rules->integer((sideBase + ".grenades.fighters").c_str(), 0), more) : 0;
        const int perGrenadier = static_cast<int>(rules->integer((sideBase + ".grenades.count").c_str(), 3));
        for (const Squad& s : sim.raids().state().squads) {
            if (s.id != squad) {
                continue;
            }
            counts.fighters[side] = s.started;
            // Counted as they stand: some of a race may be born with wings (lineageSometimesGene).
            counts.winged[side] = static_cast<int>(std::count_if(s.members.begin(), s.members.end(), [&sim](Entity one) { return sim.flight().canFly(one); }));
            for (size_t i = 0; i < s.members.size() && grenadiers > 0; ++i) {
                if (sim.fighters().weaponRange(s.members[i]) > 0.0f && sim.explosives().give(s.members[i], grenadeDef, perGrenadier) > 0) {
                    --grenadiers;
                    ++counts.grenadiers[side];
                }
            }
        }
    }
    return {};
}

Entity addBattlefieldPlayer(Sim& sim, uint64_t seed, const BattlefieldCounts& counts) {
    const CellPos at{counts.middle.x, counts.middle.y + counts.front / 2 + kBattlePlayerOff, counts.middle.level};
    const Entity player = sim.addProtagonist(at, seed ^ 0x9E37'79B9'7F4A'7C15ULL);
    if (player != kNoEntity) {
        sim.things().registry().emplace_or_replace<NobodysTarget>(player);
    }
    return player;
}

}  // namespace colony
