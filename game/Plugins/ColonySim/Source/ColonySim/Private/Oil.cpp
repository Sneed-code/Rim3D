// Crude oil: tar patches, pump jacks, pipes, the refinery, gas power and fuel depots (docs/design/oil.md).
#include "ColonySim/Oil.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace colony {

namespace {

constexpr double kOilDay = 1.0 / static_cast<double>(kSecondsPerDay);  // one game second in days
constexpr float kOilTwoPi = 6.2831853f;
constexpr float kOilDrumRadius = 0.45f;
constexpr float kOilDrumHeight = 0.9f;
constexpr double kOilNothing = 1.0e-9;
constexpr const char* kOilFluidNames[kFluidCount] = {"Crude", "Water", "Gas", "Fuel"};
constexpr const char* kOilFluidWords[kFluidCount] = {"crude oil", "water", "gas", "chemfuel"};
constexpr int kOilSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

struct OilRoleName {
    const char* name;
    OilRole role;
};
constexpr OilRoleName kOilRoles[] = {
    {"Pipe", OilRole::Pipe},           {"Valve", OilRole::Valve},       {"Buried", OilRole::Buried},     {"Post", OilRole::Post},
    {"PumpJack", OilRole::PumpJack}, {"WaterPump", OilRole::WaterPump},
    {"Refinery", OilRole::Refinery},   {"PowerPlant", OilRole::PowerPlant}, {"Tank", OilRole::Tank},     {"FuelPump", OilRole::FuelPump},
};

uint64_t oilKey(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) | (static_cast<uint64_t>(static_cast<uint32_t>(c.y) & 0xFFFFFFu) << 24) |
           static_cast<uint64_t>(static_cast<uint32_t>(c.x) & 0xFFFFFFu);
}

int oilFind(std::vector<int>& parent, int i) {
    while (parent[static_cast<size_t>(i)] != i) {
        parent[static_cast<size_t>(i)] = parent[static_cast<size_t>(parent[static_cast<size_t>(i)])];
        i = parent[static_cast<size_t>(i)];
    }
    return i;
}

void oilUnion(std::vector<int>& parent, int a, int b) {
    a = oilFind(parent, a);
    b = oilFind(parent, b);
    parent[static_cast<size_t>(std::max(a, b))] = std::min(a, b);
}

size_t oilIndex(Fluid f) { return static_cast<size_t>(f); }

std::string oilAmount(double units) {
    const long tenths = std::lround(units * 10.0);
    if (tenths >= 100 || tenths % 10 == 0) {
        return std::to_string(std::lround(units));
    }
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

OilSpec oilReadSpec(const Def& def) {
    OilSpec s;
    if (!def.has("oil")) {
        return s;
    }
    const std::string role = def.text("oil.role");
    for (const OilRoleName& r : kOilRoles) {
        if (role == r.name) {
            s.role = r.role;
        }
    }
    fluidFromName(def.text("oil.fluid"), s.fluid);
    for (size_t i = 0; i < def.count("oil.ports"); ++i) {
        const std::string at = "oil.ports." + std::to_string(i);
        OilPort port;
        if (!fluidFromName(def.text((at + ".fluid").c_str()), port.fluid)) {
            continue;
        }
        port.cell = CellPos{static_cast<int>(def.numberAt((at + ".at").c_str(), 0, 0.0)), static_cast<int>(def.numberAt((at + ".at").c_str(), 1, 0.0)), 0};
        const std::string side = def.text((at + ".side").c_str(), "N");
        port.way = side == "E" ? CellPos{1, 0, 0} : side == "S" ? CellPos{0, -1, 0} : side == "W" ? CellPos{-1, 0, 0} : CellPos{0, 1, 0};
        s.ports.push_back(port);
    }
    s.reach = static_cast<int>(def.integer("oil.reach"));
    s.perDay = std::max(0.0, def.number("oil.perDay"));
    s.capacity = std::max(0.0, def.number("oil.capacity"));
    s.waterReach = static_cast<int>(def.integer("oil.waterReach", s.waterReach));
    s.water = std::max(0.0, def.number("oil.water"));
    s.makesFuel = std::max(0.0, def.number("oil.makes.chemfuel"));
    s.makesPlastic = std::max(0.0, def.number("oil.makes.plastic"));
    s.makesGas = std::max(0.0, def.number("oil.makes.gas"));
    s.blast = std::max(0.0, def.number("oil.blast.radius"));
    s.emptyBlast = std::clamp(def.number("oil.blast.empty", s.emptyBlast), 0.0, 1.0);
    s.blastDamage = std::max(0.0, def.number("oil.blast.damage"));
    s.fillReach = std::max(0.0, def.number("oil.fillReach"));
    s.barrel = def.flag("oil.barrel");
    return s;
}

// The way a building faces, one cell.
CellPos oilFacing(Rot4 rot) {
    switch (rot) {
        case Rot4::North: return CellPos{0, 1, 0};
        case Rot4::East: return CellPos{1, 0, 0};
        case Rot4::South: return CellPos{0, -1, 0};
        case Rot4::West: return CellPos{-1, 0, 0};
    }
    return CellPos{0, 1, 0};
}

// A cell and a way of a building placed facing North, as it stands now (`w` by `h` its size facing North).
CellPos oilTurnCell(CellPos c, int w, int h, const CellRect& rect, Rot4 rot) {
    switch (rot) {
        case Rot4::North: break;
        case Rot4::East: c = CellPos{c.y, w - 1 - c.x, 0}; break;
        case Rot4::South: c = CellPos{w - 1 - c.x, h - 1 - c.y, 0}; break;
        case Rot4::West: c = CellPos{h - 1 - c.y, c.x, 0}; break;
    }
    return CellPos{rect.minX + c.x, rect.minY + c.y, rect.level};
}

CellPos oilTurnWay(CellPos way, Rot4 rot) {
    switch (rot) {
        case Rot4::North: break;
        case Rot4::East: return CellPos{way.y, -way.x, 0};
        case Rot4::South: return CellPos{-way.x, -way.y, 0};
        case Rot4::West: return CellPos{-way.y, way.x, 0};
    }
    return way;
}

uint8_t oilSideBit(int dx, int dy) { return dy > 0 ? 1 : dx > 0 ? 2 : dy < 0 ? 4 : 8; }

bool oilWetGround(const Map& map, CellPos c) {
    const Terrain t = map.terrain(c);
    return t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh || t == Terrain::Mud || map.flowing(c);
}

}  // namespace

const char* fluidName(Fluid fluid) { return kOilFluidNames[oilIndex(fluid)]; }

bool fluidFromName(const std::string& name, Fluid& out) {
    for (int i = 0; i < kFluidCount; ++i) {
        if (name == kOilFluidNames[i]) {
            out = static_cast<Fluid>(i);
            return true;
        }
    }
    return false;
}

float tarEdge(const TarPatch& patch, float angle) {
    const float a = static_cast<float>(patch.seed & 0xFFu) / 255.0f * kOilTwoPi;
    const float b = static_cast<float>((patch.seed >> 8) & 0xFFu) / 255.0f * kOilTwoPi;
    const float c = static_cast<float>((patch.seed >> 16) & 0xFFu) / 255.0f * kOilTwoPi;
    return patch.radius * (1.0f + 0.13f * std::sin(2.0f * angle + a) + 0.09f * std::sin(3.0f * angle + b) + 0.05f * std::sin(7.0f * angle + c));
}

OilNumbers OilNumbers::read(const DefDatabase& defs) {
    OilNumbers n;
    const Def* def = defs.find("Rules", "OilRules");
    if (def == nullptr) {
        return n;
    }
    n.leakPerDay = std::max(1.0, def->number("pipe.leakPerDay", n.leakPerDay));
    n.outletPerDay = std::max(1.0, def->number("pipe.outletPerDay", n.outletPerDay));
    n.leakRuns = std::max(0, static_cast<int>(def->integer("pipe.leakRuns", n.leakRuns)));
    n.valveSeconds = std::max(1, static_cast<int>(def->integer("pipe.valveSeconds", n.valveSeconds)));
    n.sparkChance = std::clamp(def->number("pipe.sparkChance", n.sparkChance), 0.0, 1.0);
    n.patches = std::clamp(static_cast<int>(def->integer("field.patches", n.patches)), 1, 12);
    n.patchRadiusMin = std::max(1.0, def->number("field.radiusMin", n.patchRadiusMin));
    n.patchRadiusMax = std::max(n.patchRadiusMin, def->number("field.radiusMax", n.patchRadiusMax));
    n.patchApart = std::max(3.0, def->number("field.apart", n.patchApart));
    n.waterClear = std::max(0.0, def->number("field.waterClear", n.waterClear));
    n.centreClear = std::max(0.0, def->number("field.centreClear", n.centreClear));
    n.centreMost = std::max(n.centreClear, def->number("field.centreMost", n.centreMost));
    n.edgeClear = std::max(4.0, def->number("field.edgeClear", n.edgeClear));
    n.otherTileChance = std::clamp(def->number("field.otherTileChance", n.otherTileChance), 0.0, 1.0);
    n.barrelBatch = std::max(1, static_cast<int>(def->integer("batch.crude", n.barrelBatch)));
    n.fuelBatch = std::max(1, static_cast<int>(def->integer("batch.chemfuel", n.fuelBatch)));
    n.plasticBatch = std::max(1, static_cast<int>(def->integer("batch.plastic", n.plasticBatch)));
    n.pileStacks = std::max(1, static_cast<int>(def->integer("pileStacks", n.pileStacks)));
    n.barrelRadius = std::max(0.0, def->number("barrel.radius", n.barrelRadius));
    n.barrelPerUnit = std::max(0.0, def->number("barrel.perUnit", n.barrelPerUnit));
    n.barrelDamage = std::max(0.0, def->number("barrel.damage", n.barrelDamage));
    n.barrelBreak = std::clamp(def->number("barrel.breakBelow", n.barrelBreak), 0.0, 1.0);
    return n;
}

bool oilFieldOnTile(const World& world, const DefDatabase& defs, int tile) {
    if (tile < 0 || tile >= world.tileCount() || defs.find("Rules", "OilRules") == nullptr) {
        return false;
    }
    if (tile == world.startTile() || tile == cityTile(world, defs)) {
        return true;
    }
    const WorldTile& t = world.tile(tile);
    if (t.water || t.hilliness == Hilliness::Impassable) {
        return false;
    }
    const uint64_t roll = splitMix64(world.seed() ^ 0x6F696C6669656C64ULL ^ (static_cast<uint64_t>(tile) * 0x9E3779B97F4A7C15ULL));
    return static_cast<double>(roll >> 40) / static_cast<double>(1ULL << 24) < OilNumbers::read(defs).otherTileChance;
}

OilSystem::OilSystem(Map& map, Things& things, Plants& plants, PowerGrid& power, CombatSystem& combat, const DefDatabase& defs)
    : map_(map), things_(things), plants_(plants), power_(power), combat_(combat), defs_(defs), numbers_(OilNumbers::read(defs)) {
    specs_.assign(defs_.size(), OilSpec{});
    for (const DefId id : defs_.idsOfKind("Things")) {
        specs_[id.value] = oilReadSpec(defs_.get(id));
    }
    crude_ = defs_.idOf("Things", "CrudeOil");
    chemfuel_ = defs_.idOf("Things", "Chemfuel");
    plastic_ = defs_.idOf("Things", "Plastic");
    burn_ = defs_.idOf("DamageTypes", "Burn");
    bomb_ = defs_.idOf("DamageTypes", "Bomb");
}

const OilSpec& OilSystem::spec(DefId def) const { return def.valid() && def.value < specs_.size() ? specs_[def.value] : none_; }

const OilSpec& OilSystem::specOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(building) ? reg.try_get<Thing>(building) : nullptr;
    return thing != nullptr ? spec(thing->def) : none_;
}

// ---- Tar ------------------------------------------------------------------------------------------------------------

void OilSystem::addPatch(const TarPatch& patch) {
    patches_.push_back(patch);
    const int reach = static_cast<int>(std::ceil(patch.radius * 1.3f)) + 1;
    const int cx = static_cast<int>(std::floor(patch.x));
    const int cy = static_cast<int>(std::floor(patch.y));
    for (int y = cy - reach; y <= cy + reach; ++y) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            const CellPos c{x, y, 0};
            if (map_.inBounds(c) && patchAt(c) >= 0 && plants_.has(c)) {
                plants_.remove(c);
            }
        }
    }
}

int OilSystem::patchAt(CellPos c) const {
    if (c.level != 0) {
        return -1;
    }
    for (size_t i = 0; i < patches_.size(); ++i) {
        const float dx = static_cast<float>(c.x) + 0.5f - patches_[i].x;
        const float dy = static_cast<float>(c.y) + 0.5f - patches_[i].y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d < patches_[i].radius * 0.7f || (d < patches_[i].radius * 1.3f && d < tarEdge(patches_[i], std::atan2(dy, dx)))) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool OilSystem::placeField(uint64_t seed, bool homeMap, const CellPos* near) {
    Rng rng(seed ^ 0x7461727069747321ULL);
    const float w = static_cast<float>(map_.width());
    const float h = static_cast<float>(map_.height());
    const float edge = static_cast<float>(numbers_.edgeClear);
    if (w < 2.0f * edge + 40.0f || h < 2.0f * edge + 40.0f) {
        return false;
    }
    // Each round asks for less: first dry soil far from water, last anywhere one can build.
    for (int round = 0; round < 5; ++round) {
        const float slope = round == 0 ? 0.7f : round == 1 ? 1.2f : round == 2 ? 2.5f : 6.0f;
        const float dry = static_cast<float>(numbers_.waterClear) * (round < 2 ? 1.0f : round < 4 ? 0.6f : 0.3f);
        const float most = !homeMap ? 1.0e9f : static_cast<float>(numbers_.centreMost) * (1.0f + 0.35f * static_cast<float>(round));
        for (int attempt = 0; attempt < 500; ++attempt) {
            float x = edge + rng.unit() * (w - 2.0f * edge);
            float y = edge + rng.unit() * (h - 2.0f * edge);
            if (near != nullptr) {
                const float reach = static_cast<float>(attempt) * 0.1f + static_cast<float>(round) * 10.0f;
                x = static_cast<float>(near->x) + 0.5f + (rng.unit() - 0.5f) * reach;
                y = static_cast<float>(near->y) + 0.5f + (rng.unit() - 0.5f) * reach;
                if (x < edge || y < edge || x > w - edge || y > h - edge) {
                    continue;
                }
            }
            const float mx = x - 0.5f * w;
            const float my = y - 0.5f * h;
            const float mid = std::sqrt(mx * mx + my * my);
            const float clear = std::min(static_cast<float>(numbers_.centreClear), 0.25f * std::min(w, h));
            if (near == nullptr && (mid < clear || mid > most)) {
                continue;
            }
            std::vector<TarPatch> made;
            const float turn = rng.unit() * kOilTwoPi;
            for (int p = 0; p < numbers_.patches; ++p) {
                const float at = turn + (static_cast<float>(p) + (rng.unit() - 0.5f) * 0.35f) * kOilTwoPi / static_cast<float>(numbers_.patches);
                const float out = numbers_.patches == 1 ? 0.0f : static_cast<float>(numbers_.patchApart) * rng.range(0.85f, 1.15f);
                TarPatch patch;
                patch.x = x + std::cos(at) * out;
                patch.y = y + std::sin(at) * out;
                patch.radius = rng.range(static_cast<float>(numbers_.patchRadiusMin), static_cast<float>(numbers_.patchRadiusMax));
                patch.seed = rng.next();
                made.push_back(patch);
            }
            // Room for the pool and for the pump jack that will stand over it.
            bool fits = true;
            for (const TarPatch& patch : made) {
                float lo = 1.0e9f;
                float hi = -1.0e9f;
                const float room = patch.radius + 1.5f;
                const int reach = static_cast<int>(std::ceil(room));
                for (int dy = -reach; dy <= reach && fits; ++dy) {
                    for (int dx = -reach; dx <= reach && fits; ++dx) {
                        if (static_cast<float>(dx * dx + dy * dy) > room * room) {
                            continue;
                        }
                        const CellPos c{static_cast<int>(patch.x) + dx, static_cast<int>(patch.y) + dy, 0};
                        const bool open = map_.inBounds(c) && map_.buildingAt(c) == kNoEntity && map_.roof(c) == Roof::None &&
                                          map_.groundBuildable(c, false) && !oilWetGround(map_, c);
                        const Terrain t = open ? map_.terrain(c) : Terrain::Rock;
                        fits = open && (round >= 3 || t == Terrain::Soil || t == Terrain::Sand);
                        if (open) {
                            lo = std::min(lo, map_.groundHeight(c));
                            hi = std::max(hi, map_.groundHeight(c));
                        }
                    }
                }
                fits = fits && hi - lo <= slope;
                if (!fits) {
                    break;
                }
            }
            const int span = static_cast<int>(std::ceil(dry + static_cast<float>(numbers_.patchApart)));
            for (int dy = -span; dy <= span && fits; dy += 3) {
                for (int dx = -span; dx <= span && fits; dx += 3) {
                    const CellPos c{static_cast<int>(x) + dx, static_cast<int>(y) + dy, 0};
                    if (dx * dx + dy * dy <= span * span && map_.inBounds(c)) {
                        fits = !oilWetGround(map_, c);
                    }
                }
            }
            if (!fits) {
                continue;
            }
            for (const TarPatch& patch : made) {
                addPatch(patch);
            }
            return true;
        }
    }
    return false;
}

CellPos OilSystem::wellCell(const CellRect& rect, Rot4 rot) {
    const CellPos spot = Construction::workSpotOf(rect, rot);
    const CellPos way = oilFacing(rot);
    return CellPos{spot.x - way.x, spot.y - way.y, spot.level};
}

std::string OilSystem::whyNotBuild(DefId def, const CellRect& rect, Rot4 rot) const {
    const OilSpec& s = spec(def);
    if (rect.level != 0) {
        return s.role == OilRole::PumpJack || s.role == OilRole::WaterPump ? "it stands on the ground" : std::string();
    }
    if (s.role == OilRole::PumpJack) {
        const int patch = patchAt(wellCell(rect, rot));
        if (patch < 0) {
            return "the front of a pump jack goes over a tar patch";
        }
        // One to a patch, built or planned.
        std::string why;
        const auto look = [&](DefId other, const CellRect& r, Rot4 turned) {
            if (spec(other).role == OilRole::PumpJack && patchAt(wellCell(r, turned)) == patch) {
                why = "a pump jack stands on this tar patch already";
            }
        };
        things_.registry().view<const Thing, const Footprint, const Position>().each(
            [&](const Thing& t, const Footprint& fp, const Position&) { look(t.def, fp.rect(), fp.rotation); });
        things_.registry().view<const Thing, const ConstructionSite>().each([&](const Thing& t, const ConstructionSite& site) {
            if (!site.floor.valid()) {
                look(t.def, site.rect(), site.rotation);
            }
        });
        return why;
    }
    if (s.role == OilRole::WaterPump) {
        const CellPos way = oilFacing(rot);
        for (int out = 0; out < s.waterReach; ++out) {
            const CellPos front = wellCell(rect, rot);
            for (int side = -1; side <= 1; ++side) {
                const CellPos c{front.x + way.x * (out + 1) + way.y * side, front.y + way.y * (out + 1) + way.x * side, 0};
                if (map_.inBounds(c) && (map_.terrain(c) == Terrain::Water || map_.terrain(c) == Terrain::ShallowWater)) {
                    return {};
                }
            }
        }
        return "a water pump's hose must reach water: put its front within " + std::to_string(s.waterReach) + " metres of it";
    }
    if (patches_.empty() || pipeRole(s.role)) {
        return {};
    }
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            if (patchAt(CellPos{x, y, 0}) >= 0) {
                return "the tar is too soft to build on: only a pump jack and pipes go there";
            }
        }
    }
    return {};
}

// ---- Pipes ----------------------------------------------------------------------------------------------------------

void OilSystem::update() {
    if (!built_ || dirty_ || buildingChanges_ != map_.buildingChanges()) {
        rebuild();
    }
}

int OilSystem::nodeAt(CellPos c) const {
    const auto it = nodeAt_.find(oilKey(c));
    return it != nodeAt_.end() ? it->second : -1;
}

const OilNet* OilSystem::netOf(Entity building, Fluid fluid) const {
    const entt::registry& reg = things_.registry();
    const OilPart* part = reg.valid(building) ? reg.try_get<OilPart>(building) : nullptr;
    if (part == nullptr) {
        return nullptr;
    }
    const int n = part->net[pipeRole(specOf(building).role) ? 0 : oilIndex(fluid)];
    return n >= 0 && static_cast<size_t>(n) < nets_.size() ? &nets_[static_cast<size_t>(n)] : nullptr;
}

void OilSystem::rebuild() {
    built_ = true;
    dirty_ = false;
    buildingChanges_ = map_.buildingChanges();
    entt::registry& reg = things_.registry();
    nets_.clear();
    machines_.clear();
    nodes_.clear();
    nodeAt_.clear();

    std::vector<Entity> found;
    for (const Entity e : reg.view<const OilPart, const Footprint, const Position, const Thing>()) {
        found.push_back(e);
    }
    std::sort(found.begin(), found.end(), [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    for (const Entity e : found) {
        const OilRole role = specOf(e).role;
        const Footprint& fp = reg.get<Footprint>(e);
        const CellRect r = fp.rect();
        if (pipeRole(role)) {
            Node node;
            node.entity = e;
            node.cell = CellPos{r.minX, r.minY, r.level};
            node.role = role;
            node.rot = fp.rotation;
            nodeAt_[oilKey(node.cell)] = static_cast<int>(nodes_.size());
            nodes_.push_back(std::move(node));
        } else if (role != OilRole::None) {
            machines_.push_back(e);
        }
    }

    // What joins what, every valve counted as open. A buried end doesn't join on the side where it goes down.
    const auto closedSide = [](const Node& node, int dx, int dy) {
        const CellPos way = oilFacing(node.rot);
        return node.role == OilRole::Buried && way.x == dx && way.y == dy;
    };
    const auto rockOrRoof = [&](CellPos c) {
        return !map_.inBounds(c) || map_.roof(c) != Roof::None || (map_.passage(c) == Passage::Blocked && map_.buildingAt(c) == kNoEntity);
    };
    for (size_t i = 0; i < nodes_.size(); ++i) {
        Node& node = nodes_[i];
        OilPart& part = reg.get<OilPart>(node.entity);
        part.net.fill(-1);
        part.arms = 0;
        part.span = 0;
        for (const auto& side : kOilSides) {
            const int j = nodeAt(CellPos{node.cell.x + side[0], node.cell.y + side[1], node.cell.level});
            if (j >= 0 && !closedSide(node, side[0], side[1]) && !closedSide(nodes_[static_cast<size_t>(j)], -side[0], -side[1])) {
                node.links.push_back(j);
                part.arms = static_cast<uint8_t>(part.arms | oilSideBit(side[0], side[1]));
            }
        }
        const int reach = spec(reg.get<Thing>(node.entity).def).reach;
        if (node.role == OilRole::Buried) {
            const CellPos way = oilFacing(node.rot);
            for (int k = 1; k <= reach; ++k) {
                const int j = nodeAt(CellPos{node.cell.x + way.x * k, node.cell.y + way.y * k, node.cell.level});
                if (j < 0 || nodes_[static_cast<size_t>(j)].role != OilRole::Buried) {
                    continue;
                }
                const CellPos back = oilFacing(nodes_[static_cast<size_t>(j)].rot);
                if (back.x == -way.x && back.y == -way.y) {
                    node.links.push_back(j);
                    part.arms = static_cast<uint8_t>(part.arms | 16u);
                    break;
                }
                if (back.x == way.x && back.y == way.y) {
                    break;  // another line dives here
                }
            }
        } else if (node.role == OilRole::Post) {
            const CellPos way = oilFacing(node.rot);
            for (const int turn : {1, -1}) {
                for (int k = 1; k <= reach; ++k) {
                    const CellPos c{node.cell.x + way.x * k * turn, node.cell.y + way.y * k * turn, node.cell.level};
                    const int j = nodeAt(c);
                    if (j >= 0 && nodes_[static_cast<size_t>(j)].role == OilRole::Post) {
                        const CellPos other = oilFacing(nodes_[static_cast<size_t>(j)].rot);
                        if (k > 1 && (other.x != 0) == (way.x != 0)) {
                            node.links.push_back(j);
                            part.arms = static_cast<uint8_t>(part.arms | 16u);
                            if (way.x * turn > 0 || way.y * turn > 0) {
                                part.span = static_cast<uint8_t>(k);
                            }
                        }
                        break;
                    }
                    if (rockOrRoof(c)) {
                        break;
                    }
                }
            }
        }
    }

    // The machines' ports.
    struct Touch {
        size_t machine;
        size_t fluid;
        int node;
    };
    std::vector<Touch> touches;
    for (size_t m = 0; m < machines_.size(); ++m) {
        const Entity e = machines_[m];
        const OilSpec& s = specOf(e);
        const Footprint& fp = reg.get<Footprint>(e);
        const CellRect rect = fp.rect();
        reg.get<OilPart>(e).net.fill(-1);
        const bool turned = fp.rotation == Rot4::East || fp.rotation == Rot4::West;
        const int w = turned ? rect.sizeY : rect.sizeX;
        const int h = turned ? rect.sizeX : rect.sizeY;
        for (const OilPort& port : s.ports) {
            const CellPos at = oilTurnCell(port.cell, w, h, rect, fp.rotation);
            const CellPos way = oilTurnWay(port.way, fp.rotation);
            const int j = nodeAt(CellPos{at.x + way.x, at.y + way.y, at.level});
            if (j < 0 || closedSide(nodes_[static_cast<size_t>(j)], -way.x, -way.y)) {
                continue;
            }
            Node& node = nodes_[static_cast<size_t>(j)];
            ++node.ports;
            node.portWay = CellPos{-way.x, -way.y, 0};
            OilPart& pipe = reg.get<OilPart>(node.entity);
            pipe.arms = static_cast<uint8_t>(pipe.arms | oilSideBit(-way.x, -way.y));
            touches.push_back(Touch{m, oilIndex(port.fluid), j});
        }
    }

    // Shut valves join nothing.
    for (Node& node : nodes_) {
        OilPart& part = reg.get<OilPart>(node.entity);
        part.shut = node.role == OilRole::Valve &&
                    (part.tripped || part.valve == 2 || (part.valve == 0 && static_cast<int>(node.links.size()) + node.ports < 2));
    }
    const auto shut = [&](int j) { return reg.get<OilPart>(nodes_[static_cast<size_t>(j)].entity).shut; };
    std::vector<int> parent(nodes_.size());
    std::iota(parent.begin(), parent.end(), 0);
    for (size_t i = 0; i < nodes_.size(); ++i) {
        for (const int j : nodes_[i].links) {
            if (!shut(static_cast<int>(i)) && !shut(j)) {
                oilUnion(parent, static_cast<int>(i), j);
            }
        }
    }
    // Two pipes at ports of one fluid of one machine are one net: it has a header inside.
    std::vector<std::array<int, kFluidCount>> first(machines_.size());
    for (auto& f : first) {
        f.fill(-1);
    }
    for (const Touch& t : touches) {
        if (shut(t.node)) {
            continue;
        }
        int& held = first[t.machine][t.fluid];
        if (held < 0) {
            held = t.node;
        } else {
            oilUnion(parent, held, t.node);
        }
    }
    std::vector<int> netOfRoot(nodes_.size(), -1);
    for (size_t i = 0; i < nodes_.size(); ++i) {
        const size_t root = static_cast<size_t>(oilFind(parent, static_cast<int>(i)));
        if (netOfRoot[root] < 0) {
            netOfRoot[root] = static_cast<int>(nets_.size());
            nets_.push_back(OilNet{});
        }
        OilNet& net = nets_[static_cast<size_t>(netOfRoot[root])];
        ++net.pipes;
        const CellPos c = nodes_[i].cell;
        net.atEdge = net.atEdge || c.x == 0 || c.y == 0 || c.x == map_.width() - 1 || c.y == map_.height() - 1;
        reg.get<OilPart>(nodes_[i].entity).net.fill(netOfRoot[root]);
    }
    for (size_t m = 0; m < machines_.size(); ++m) {
        OilPart& part = reg.get<OilPart>(machines_[m]);
        for (size_t f = 0; f < static_cast<size_t>(kFluidCount); ++f) {
            if (first[m][f] < 0) {
                continue;
            }
            const int n = netOfRoot[static_cast<size_t>(oilFind(parent, first[m][f]))];
            part.net[f] = n;
            std::vector<Entity>& on = nets_[static_cast<size_t>(n)].machines;
            if (on.empty() || on.back() != machines_[m]) {
                on.push_back(machines_[m]);
            }
        }
    }
}

// Which valves the breaks have shut: the nearest one on every way from a break. They open again when it is mended.
void OilSystem::stepValves(int64_t second) {
    (void)second;
    entt::registry& reg = things_.registry();
    std::vector<uint8_t> near(nodes_.size(), 0);
    for (const OilLeak& leak : leaks_) {
        if (leak.outlet || leak.seconds < numbers_.valveSeconds) {
            continue;
        }
        std::vector<int> open;
        for (const CellPos c : leak.from) {
            if (const int j = nodeAt(c); j >= 0) {
                open.push_back(j);
            }
        }
        std::vector<uint8_t> seen(nodes_.size(), 0);
        while (!open.empty()) {
            const size_t i = static_cast<size_t>(open.back());
            open.pop_back();
            if (seen[i] != 0) {
                continue;
            }
            seen[i] = 1;
            if (nodes_[i].role == OilRole::Valve) {
                near[i] = 1;
                continue;
            }
            open.insert(open.end(), nodes_[i].links.begin(), nodes_[i].links.end());
        }
    }
    for (size_t i = 0; i < nodes_.size(); ++i) {
        if (nodes_[i].role != OilRole::Valve) {
            continue;
        }
        OilPart& part = reg.get<OilPart>(nodes_[i].entity);
        const bool trips = near[i] != 0 && part.autoShut;
        if (trips != part.tripped) {
            part.tripped = trips;
            dirty_ = true;
        }
    }
}

// ---- Stores ---------------------------------------------------------------------------------------------------------
// A tank with a `fuel` field keeps whole units there, so haulers can fill it from drums and the panel shows it, and the
// fraction in `held`: a float could not take the crumbs of a single second.

double OilSystem::storedIn(Entity tank) const {
    const entt::registry& reg = things_.registry();
    const OilPart* part = reg.valid(tank) ? reg.try_get<OilPart>(tank) : nullptr;
    if (part == nullptr) {
        return 0.0;
    }
    const Fuel* fuel = reg.try_get<Fuel>(tank);
    return part->held + (fuel != nullptr ? static_cast<double>(fuel->amount) : 0.0);
}

double OilSystem::capacityOf(Entity tank) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(tank) || !reg.all_of<Thing>(tank)) {
        return 0.0;
    }
    const Def& def = defs_.get(reg.get<Thing>(tank).def);
    return reg.all_of<Fuel>(tank) ? def.number("fuel.capacity") : spec(reg.get<Thing>(tank).def).capacity;
}

double OilSystem::take(Entity tank, double want) {
    entt::registry& reg = things_.registry();
    OilPart& part = reg.get<OilPart>(tank);
    const double got = std::clamp(want, 0.0, storedIn(tank));
    part.held -= got;
    if (part.held < 0.0) {
        Fuel* fuel = reg.try_get<Fuel>(tank);
        const double whole = std::ceil(-part.held);
        if (fuel != nullptr) {
            const double borrowed = std::min(whole, static_cast<double>(fuel->amount));
            fuel->amount -= static_cast<float>(borrowed);
            part.held += borrowed;
        }
        part.held = std::max(0.0, part.held);
    }
    return got;
}

double OilSystem::put(Entity tank, double have) {
    entt::registry& reg = things_.registry();
    OilPart& part = reg.get<OilPart>(tank);
    const double in = std::clamp(have, 0.0, std::max(0.0, capacityOf(tank) - storedIn(tank)));
    part.held += in;
    if (Fuel* fuel = reg.try_get<Fuel>(tank); fuel != nullptr && part.held >= 1.0) {
        const double whole = std::floor(part.held);
        fuel->amount += static_cast<float>(whole);
        part.held -= whole;
    }
    return in;
}

bool OilSystem::works(Entity building, const OilPart& part) const { return part.open && power_.running(building); }

double OilSystem::powerShare(Entity building) const {
    if (specOf(building).role != OilRole::PowerPlant) {
        return 1.0;
    }
    const OilPart* part = things_.registry().try_get<OilPart>(building);
    return part != nullptr ? static_cast<double>(part->flow) : 0.0;
}

bool OilSystem::pileFull(const CellRect& rect, DefId item) const {
    if (!item.valid()) {
        return true;
    }
    const entt::registry& reg = things_.registry();
    int count = 0;
    for (int y = rect.minY - 4; y < rect.minY + rect.sizeY + 4; ++y) {
        for (int x = rect.minX - 4; x < rect.minX + rect.sizeX + 4; ++x) {
            const CellPos c{x, y, rect.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            for (const Entity e : things_.itemsAt(c)) {
                if (reg.get<Thing>(e).def == item) {
                    const StackCount* stack = reg.try_get<StackCount>(e);
                    count += stack != nullptr ? stack->count : 1;
                }
            }
        }
    }
    return count >= numbers_.pileStacks * static_cast<int>(defs_.get(item).integer("stackLimit", 1));
}

// ---- One second -----------------------------------------------------------------------------------------------------

void OilSystem::step(int64_t second) {
    update();
    if (machines_.empty() && leaks_.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    const size_t count = nets_.size();
    std::vector<double> supply(count, 0.0);  // units this second the sources can give
    std::vector<double> want(count, 0.0);    // what machines ask for
    std::vector<double> used(count, 0.0);
    std::vector<double> stored(count, 0.0);
    std::vector<double> room(count, 0.0);
    std::vector<double> share(count, 0.0);  // of what its sources can give that found a place

    // Which fluid each line carries: its newest pump's; else what a tank on it holds; else what a refinery puts in.
    for (OilNet& net : nets_) {
        int best = -1;
        for (const Entity e : net.machines) {
            const OilSpec& s = specOf(e);
            const OilPart& part = reg.get<OilPart>(e);
            const int n = static_cast<int>(&net - nets_.data());
            for (size_t f = 0; f < static_cast<size_t>(kFluidCount); ++f) {
                if (part.net[f] != n) {
                    continue;
                }
                const int rank = s.role == OilRole::PumpJack || s.role == OilRole::WaterPump                        ? 3
                                 : s.role == OilRole::Tank && storedIn(e) > 0.0                                     ? 2
                                 : s.role == OilRole::Refinery && (f == oilIndex(Fluid::Gas) || f == oilIndex(Fluid::Fuel)) ? 1
                                                                                                                    : 0;
                if (rank >= best && rank > 0) {
                    best = rank;
                    net.fluid = static_cast<Fluid>(f);
                }
            }
        }
        net.any = best > 0;
    }
    // The net on a machine's port of a fluid, if that is what the line carries.
    const auto line = [&](const OilPart& part, Fluid fluid) {
        const int n = part.net[oilIndex(fluid)];
        return n >= 0 && (!nets_[static_cast<size_t>(n)].any || nets_[static_cast<size_t>(n)].fluid == fluid) ? n : -1;
    };
    static constexpr const char* kNoPipe[kFluidCount] = {"No pipe at its crude oil port.", "No pipe at its water port.", "No pipe at its gas port.",
                                                         "No pipe at its chemfuel port."};
    static constexpr const char* kWrong[kFluidCount] = {"Its crude oil port is on a line that carries something else.",
                                                        "Its water port is on a line that carries something else.",
                                                        "Its gas port is on a line that carries something else.",
                                                        "Its chemfuel port is on a line that carries something else."};
    const auto noLine = [&](const OilPart& part, Fluid fluid) {
        return part.net[oilIndex(fluid)] >= 0 ? kWrong[oilIndex(fluid)] : kNoPipe[oilIndex(fluid)];
    };

    const auto roomAt = [&](Entity e) { return std::max(0.0, capacityOf(e) - storedIn(e)); };
    const auto store = [&](Entity e) {  // a tank that is on its line now
        const OilSpec& s = specOf(e);
        const OilPart& part = reg.get<OilPart>(e);
        return part.open && (s.role == OilRole::Tank || s.role == OilRole::FuelPump) ? line(part, s.fluid) : -1;
    };
    for (OilNet& net : nets_) {
        net.capacity = 0.0;
    }
    for (const Entity e : machines_) {
        OilPart& part = reg.get<OilPart>(e);
        part.flow = 0.0f;
        part.flare = 0.0f;
        part.throughput = 0.0f;
        part.why = !part.open ? "Its valve is shut." : !power_.running(e) ? "Stopped: no power." : nullptr;
        if (const int n = store(e); n >= 0) {
            const size_t i = static_cast<size_t>(n);
            room[i] += roomAt(e);
            if (specOf(e).role == OilRole::Tank) {
                stored[i] += storedIn(e);
                nets_[i].capacity += capacityOf(e);
            }
        }
    }

    // What comes in: crude and water.
    const auto piped = [&](int n) {  // whether crude has somewhere to go down the line
        if (n < 0) {
            return false;
        }
        for (const Entity e : nets_[static_cast<size_t>(n)].machines) {
            const OilRole role = specOf(e).role;
            if (role == OilRole::Tank || role == OilRole::Refinery) {
                return true;
            }
        }
        for (const OilLeak& leak : leaks_) {
            for (const CellPos c : leak.from) {
                if (const int j = nodeAt(c); j >= 0 && reg.get<OilPart>(nodes_[static_cast<size_t>(j)].entity).net[0] == n) {
                    return true;
                }
            }
        }
        return false;
    };
    for (const Entity e : machines_) {
        const OilSpec& s = specOf(e);
        OilPart& part = reg.get<OilPart>(e);
        if (part.why != nullptr || (s.role != OilRole::PumpJack && s.role != OilRole::WaterPump)) {
            continue;
        }
        const Fluid fluid = s.role == OilRole::PumpJack ? Fluid::Crude : Fluid::Water;
        const int n = line(part, fluid);
        if (n >= 0 && (fluid == Fluid::Water || piped(n))) {
            supply[static_cast<size_t>(n)] += s.perDay * kOilDay;
        } else if (fluid == Fluid::Water || part.net[oilIndex(fluid)] >= 0) {
            part.why = n >= 0 && fluid == Fluid::Crude ? nullptr : noLine(part, fluid);
        }
    }

    // Broken pipes take first: whatever pushes through the line comes out of the hole.
    std::vector<double> lost(count, 0.0);
    std::vector<double> spill(leaks_.size(), 0.0);
    const auto netOfLeak = [&](const OilLeak& leak, std::vector<int>& out) {
        out.clear();
        for (const CellPos c : leak.from) {
            if (const int j = nodeAt(c); j >= 0) {
                const OilPart& pipe = reg.get<OilPart>(nodes_[static_cast<size_t>(j)].entity);
                if (!pipe.shut && std::find(out.begin(), out.end(), pipe.net[0]) == out.end()) {
                    out.push_back(pipe.net[0]);
                }
            }
        }
    };
    std::vector<int> on;
    const auto drain = [&](bool outlets) {
        for (size_t l = 0; l < leaks_.size(); ++l) {
            if (leaks_[l].outlet != outlets) {
                continue;
            }
            netOfLeak(leaks_[l], on);
            for (const int n : on) {
                const size_t i = static_cast<size_t>(n);
                if (!nets_[i].any || (outlets && nets_[i].fluid == Fluid::Water && takesWater_ && !takesWater_(leaks_[l].cell))) {
                    continue;
                }
                const double most = (outlets ? numbers_.outletPerDay : numbers_.leakPerDay) * kOilDay - spill[l];
                const double got = std::clamp(supply[i] + stored[i] - used[i], 0.0, std::max(0.0, most));
                if (got > 0.0) {
                    leaks_[l].fluid = nets_[i].fluid;
                    spill[l] += got;
                    used[i] += got;
                }
            }
        }
    };
    drain(false);
    lost = used;

    // The refineries ask for crude and water.
    const auto ready = [&](const OilSpec& s, OilPart& part) {
        if (part.why != nullptr) {
            return false;
        }
        const int fuelNet = line(part, Fluid::Fuel);
        const bool fuelRoom = part.held < s.capacity || (fuelNet >= 0 && room[static_cast<size_t>(fuelNet)] > kOilNothing);
        if (line(part, Fluid::Crude) < 0) {
            part.why = noLine(part, Fluid::Crude);
        } else if (line(part, Fluid::Water) < 0) {
            part.why = noLine(part, Fluid::Water);
        } else if (!fuelRoom) {
            part.why = "Full: carry the chemfuel drums away, or pipe it to a fuel tank.";
        } else if (part.plastic >= s.capacity) {
            part.why = "Full: carry the plastic away.";
        }
        return part.why == nullptr;
    };
    std::vector<Entity> refining;
    for (const Entity e : machines_) {
        const OilSpec& s = specOf(e);
        OilPart& part = reg.get<OilPart>(e);
        if (s.role == OilRole::Refinery && ready(s, part)) {
            refining.push_back(e);
            want[static_cast<size_t>(line(part, Fluid::Crude))] += s.perDay * kOilDay;
            want[static_cast<size_t>(line(part, Fluid::Water))] += s.perDay * s.water * kOilDay;
        }
    }
    const auto served = [&](int n) {
        const size_t i = static_cast<size_t>(n);
        return want[i] > 0.0 ? std::clamp((supply[i] + stored[i] - lost[i]) / want[i], 0.0, 1.0) : 0.0;
    };
    for (const Entity e : refining) {
        const OilSpec& s = specOf(e);
        OilPart& part = reg.get<OilPart>(e);
        const int crude = line(part, Fluid::Crude);
        const int water = line(part, Fluid::Water);
        const double run = std::min(served(crude), served(water));
        const double oil = run * s.perDay * kOilDay;
        used[static_cast<size_t>(crude)] += oil;
        used[static_cast<size_t>(water)] += oil * s.water;
        part.flow = static_cast<float>(run);
        part.throughput = static_cast<float>(run * s.perDay);
        if (run <= kOilNothing) {
            part.why = served(crude) <= kOilNothing ? "Waiting for crude oil." : "Waiting for water.";
            continue;
        }
        part.plastic += oil * s.makesPlastic;
        if (const int gas = line(part, Fluid::Gas); gas >= 0) {
            supply[static_cast<size_t>(gas)] += oil * s.makesGas;
        } else {
            part.flare = part.flow;
        }
        if (const int fuel = line(part, Fluid::Fuel); fuel >= 0) {
            supply[static_cast<size_t>(fuel)] += oil * s.makesFuel;
        } else {
            part.held += oil * s.makesFuel;
        }
    }

    // The power plants burn what gas there is.
    for (const Entity e : machines_) {
        const OilSpec& s = specOf(e);
        OilPart& part = reg.get<OilPart>(e);
        if (s.role != OilRole::PowerPlant || part.why != nullptr) {
            continue;
        }
        if (const int n = line(part, Fluid::Gas); n >= 0) {
            want[static_cast<size_t>(n)] += s.perDay * kOilDay;
        } else {
            part.why = noLine(part, Fluid::Gas);
        }
    }
    for (const Entity e : machines_) {
        const OilSpec& s = specOf(e);
        OilPart& part = reg.get<OilPart>(e);
        if (s.role != OilRole::PowerPlant || part.why != nullptr) {
            continue;
        }
        const int n = line(part, Fluid::Gas);
        const double run = served(n);
        used[static_cast<size_t>(n)] += run * s.perDay * kOilDay;
        part.flow = static_cast<float>(run);
        part.throughput = static_cast<float>(run * s.perDay);
        if (run <= kOilNothing) {
            part.why = "Waiting for gas.";
        }
    }
    drain(true);  // open ends get what the machines leave

    // What is over goes into the tanks, what is short comes out of them.
    std::vector<double> over(count, 0.0);
    for (size_t n = 0; n < count; ++n) {
        over[n] = supply[n] - used[n];
        nets_[n].supply = supply[n] / kOilDay;
        nets_[n].demand = want[n] / kOilDay;
        nets_[n].stored = 0.0;
    }
    const std::vector<double> sent = over;
    for (const Entity e : machines_) {
        const int n = store(e);
        if (n < 0) {
            continue;
        }
        const size_t i = static_cast<size_t>(n);
        const bool tank = specOf(e).role == OilRole::Tank;
        if (sent[i] > 0.0 && room[i] > kOilNothing) {
            over[i] -= put(e, std::min(over[i], sent[i] * roomAt(e) / room[i] * 1.0000001));
        } else if (sent[i] < 0.0 && tank && stored[i] > kOilNothing) {
            over[i] += take(e, std::min(-over[i], -sent[i] * storedIn(e) / stored[i] * 1.0000001));
        }
        nets_[i].stored += tank ? storedIn(e) : 0.0;
    }
    for (size_t n = 0; n < count; ++n) {
        share[n] = supply[n] > kOilNothing * kOilDay ? std::clamp(1.0 - std::max(0.0, over[n]) / supply[n], 0.0, 1.0) : 0.0;
    }

    for (const Entity e : machines_) {
        const OilSpec& s = specOf(e);
        OilPart& part = reg.get<OilPart>(e);
        const CellRect rect = reg.get<Footprint>(e).rect();
        if (s.role == OilRole::PumpJack && part.why == nullptr) {
            const int n = line(part, Fluid::Crude);
            if (piped(n)) {
                part.flow = static_cast<float>(share[static_cast<size_t>(n)]);
                if (part.flow < 1.0e-4f) {
                    part.why = "Stopped: nothing down the pipe takes more crude.";
                }
            } else if (part.held < 2.0 * numbers_.barrelBatch) {
                part.held += s.perDay * kOilDay;  // into drums at its foot
                part.flow = 1.0f;
            } else {
                part.why = "Stopped: carry the full drums away, or pipe the crude to a refinery.";
            }
            part.throughput = static_cast<float>(static_cast<double>(part.flow) * s.perDay);
            if (part.held >= numbers_.barrelBatch && !pileFull(rect, crude_) && drop_) {
                const int full = static_cast<int>(part.held);
                drop_(crude_, full, rect);
                part.held -= full;
            }
        } else if (s.role == OilRole::WaterPump && part.why == nullptr) {
            part.flow = static_cast<float>(share[static_cast<size_t>(line(part, Fluid::Water))]);
            part.throughput = static_cast<float>(static_cast<double>(part.flow) * s.perDay);
        } else if (s.role == OilRole::Refinery) {
            if (const int gas = line(part, Fluid::Gas); gas >= 0 && part.flow > 0.0f) {
                part.flare = part.flow * static_cast<float>(1.0 - share[static_cast<size_t>(gas)]);
            }
            if (const int fuel = line(part, Fluid::Fuel); fuel >= 0 && part.flow > 0.0f) {
                part.held += static_cast<double>(part.throughput) * kOilDay * s.makesFuel * (1.0 - share[static_cast<size_t>(fuel)]);
            }
            if (second % 60 == 0 && drop_) {
                if (part.held >= numbers_.fuelBatch && !pileFull(rect, chemfuel_)) {
                    const int full = static_cast<int>(part.held);
                    drop_(chemfuel_, full, rect);
                    part.held -= full;
                }
                if (part.plastic >= numbers_.plasticBatch && !pileFull(rect, plastic_)) {
                    const int full = static_cast<int>(part.plastic);
                    drop_(plastic_, full, rect);
                    part.plastic -= full;
                }
            }
        } else if (s.role == OilRole::FuelPump && part.why == nullptr && fillVehicles_ && storedIn(e) > 0.0) {
            const Position& pos = reg.get<Position>(e);
            const double most = std::min(storedIn(e), s.perDay * kOilDay);
            const double gave = take(e, fillVehicles_(pos.x, pos.y, static_cast<float>(s.fillReach), most));
            part.flow = gave > 0.0 ? 1.0f : 0.0f;
        }
    }

    for (size_t l = 0; l < leaks_.size(); ++l) {
        leaks_[l].strength = static_cast<float>(spill[l] / (numbers_.leakPerDay * kOilDay));
    }
    stepLeaks(second);
    stepValves(second);
}

// ---- Broken pipes and open ends ---------------------------------------------------------------------------------------

void OilSystem::breakPipe(Entity pipe) {
    update();
    entt::registry& reg = things_.registry();
    const OilPart& part = reg.get<OilPart>(pipe);
    const CellRect rect = reg.get<Footprint>(pipe).rect();
    const CellPos cell{rect.minX, rect.minY, rect.level};
    const int at = nodeAt(cell);
    if (at < 0 || part.net[0] < 0 || static_cast<size_t>(part.net[0]) >= nets_.size()) {
        return;
    }
    const OilNet& net = nets_[static_cast<size_t>(part.net[0])];
    OilLeak leak;
    leak.cell = cell;
    leak.fluid = net.fluid;
    for (const int j : nodes_[static_cast<size_t>(at)].links) {
        leak.from.push_back(nodes_[static_cast<size_t>(j)].cell);
    }
    if (leak.from.empty()) {
        return;
    }
    const bool full = net.any && net.supply + net.stored > kOilNothing;
    leak.left = full ? static_cast<float>(numbers_.leakRuns) : 0.0f;
    if (full && leak.fluid != Fluid::Water) {
        const uint64_t roll = splitMix64(static_cast<uint64_t>(entt::to_integral(pipe)) ^ oilKey(cell) ^ 0x737061726BULL);
        leak.burning = static_cast<double>(roll >> 40) / static_cast<double>(1ULL << 24) < numbers_.sparkChance * (leak.fluid == Fluid::Gas ? 1.0 : 0.5);
        if (leak.fluid == Fluid::Gas && leak.burning) {
            addBlast(pipe, 2.6f, static_cast<float>(numbers_.barrelDamage), 12.0f);
        }
    }
    leaks_.push_back(std::move(leak));
}

void OilSystem::stepLeaks(int64_t second) {
    entt::registry& reg = things_.registry();
    // Open valves at a line's end pour out.
    for (const Node& node : nodes_) {
        if (node.role != OilRole::Valve) {
            continue;
        }
        const OilPart& part = reg.get<OilPart>(node.entity);
        const auto old = std::find_if(leaks_.begin(), leaks_.end(), [&](const OilLeak& l) { return l.outlet && l.from.front() == node.cell; });
        const bool pours = !part.shut && static_cast<int>(node.links.size()) + node.ports == 1;
        if (pours && old == leaks_.end()) {
            OilLeak out;
            out.outlet = true;
            out.from.push_back(node.cell);
            CellPos way = node.portWay;
            if (!node.links.empty()) {
                const CellPos to = nodes_[static_cast<size_t>(node.links.front())].cell;
                way = CellPos{to.x > node.cell.x ? 1 : to.x < node.cell.x ? -1 : 0, to.y > node.cell.y ? 1 : to.y < node.cell.y ? -1 : 0, 0};
            }
            const CellPos front{node.cell.x - way.x, node.cell.y - way.y, node.cell.level};
            out.cell = map_.inBounds(front) && map_.passage(front) != Passage::Blocked ? front : node.cell;
            leaks_.push_back(std::move(out));
        } else if (!pours && old != leaks_.end()) {
            leaks_.erase(old);
        }
    }
    for (OilLeak& leak : leaks_) {
        ++leak.seconds;
        if (leak.left > 0.0f) {
            leak.left -= 1.0f;
            leak.strength = std::max(leak.strength, 0.8f * std::min(1.0f, leak.left / 10.0f));
        }
        const uint64_t roll = splitMix64(oilKey(leak.cell) ^ (static_cast<uint64_t>(second) * 0x9E3779B97F4A7C15ULL));
        const float x = static_cast<float>(leak.cell.x) + 0.5f;
        const float y = static_cast<float>(leak.cell.y) + 0.5f;
        if (leak.strength <= 1.0e-4f) {
            leak.burning = leak.burning && leak.gas > 0.0f;
            leak.gas = std::max(0.0f, leak.gas - 1.0f);
            continue;
        }
        if (leak.fluid == Fluid::Water) {
            leak.burning = false;
            leak.gas = 0.0f;
            if (flood_ != nullptr) {
                flood_->addSource(leak.cell, static_cast<float>(static_cast<double>(leak.strength) * numbers_.leakPerDay * kOilDay * 1000.0), 1);
            }
            continue;
        }
        // Oil spreads over the ground from the hole; gas hangs about it.
        const bool gas = leak.fluid == Fluid::Gas;
        if (!gas && spill_ && second % 6 == 0) {
            const float far = std::min(3.6f, 0.6f + 0.35f * std::sqrt(static_cast<float>(leak.seconds) * leak.strength * 0.5f));
            const float at = static_cast<float>(roll & 0xFFFFu) / 65535.0f * kOilTwoPi;
            const float out = far * std::sqrt(static_cast<float>((roll >> 16) & 0xFFFFu) / 65535.0f);
            const CellPos c{static_cast<int>(std::floor(x + std::cos(at) * out)), static_cast<int>(std::floor(y + std::sin(at) * out)), leak.cell.level};
            if (map_.inBounds(c) && map_.passage(c) != Passage::Blocked) {
                spill_(c, leak.fluid == Fluid::Crude ? "CrudeSpill" : "FuelSpill");
            }
        }
        if (fire_ == nullptr) {
            continue;
        }
        if (!leak.burning) {
            leak.gas = gas ? std::min(120.0f, leak.gas + leak.strength) : 0.0f;
            const int reach = gas ? 4 : 1;
            for (int dy = -reach; dy <= reach && !leak.burning; ++dy) {
                for (int dx = -reach; dx <= reach && !leak.burning; ++dx) {
                    const CellPos c{leak.cell.x + dx, leak.cell.y + dy, leak.cell.level};
                    leak.burning = map_.inBounds(c) && fire_->burning(c);
                }
            }
            if (leak.burning && gas && leak.gas > 8.0f) {
                OilBlast b;  // the cloud goes up at once
                b.x = x;
                b.y = y;
                b.z = map_.heightAt(x, y) + 0.8f;
                b.level = leak.cell.level;
                b.radius = std::min(6.0f, 2.0f + 0.05f * leak.gas);
                b.damage = static_cast<float>(numbers_.barrelDamage);
                b.breaks = 10.0f + 0.2f * leak.gas;
                b.steps = 2;
                blasts_.push_back(b);
            }
        } else {
            leak.gas = 6.0f;  // it relights by itself for a moment after it is shut off
            if (second % 4 == 0) {
                fire_->ignite(leak.cell, 0.0f, true);
            }
        }
    }
    // Mended, or nothing left of the pipes it came from.
    leaks_.erase(std::remove_if(leaks_.begin(), leaks_.end(),
                                [&](const OilLeak& leak) {
                                    if (!leak.outlet && nodeAt(leak.cell) >= 0) {
                                        return true;
                                    }
                                    return std::none_of(leak.from.begin(), leak.from.end(), [&](CellPos c) { return nodeAt(c) >= 0; });
                                }),
                 leaks_.end());
}

// ---- Danger ---------------------------------------------------------------------------------------------------------

void OilSystem::addBlast(Entity thing, float radius, float damage, float breaks) {
    const Position* pos = things_.registry().try_get<Position>(thing);
    if (pos == nullptr || radius <= 0.0f) {
        return;
    }
    OilBlast b;
    b.x = pos->x;
    b.y = pos->y;
    b.z = map_.heightAt(pos->x, pos->y) + 0.5f;
    b.level = pos->level;
    b.radius = radius;
    b.damage = damage;
    b.breaks = breaks;
    // One after another, not all in the same instant.
    b.steps = 3 + static_cast<int>(splitMix64(static_cast<uint64_t>(entt::to_integral(thing)) ^ 0x626F6F6DULL) % 9u);
    blasts_.push_back(b);
}

void OilSystem::onDestroy(Entity thing) {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(thing)) {
        return;
    }
    const OilSpec& s = specOf(thing);
    if (s.barrel) {
        const StackCount* stack = reg.try_get<StackCount>(thing);
        const double units = stack != nullptr ? stack->count : 1;
        const double part = reg.get<Thing>(thing).def == crude_ ? 0.6 : 1.0;  // crude burns; it hardly bursts
        addBlast(thing, static_cast<float>(part * (numbers_.barrelRadius + std::sqrt(units * numbers_.barrelPerUnit))),
                 static_cast<float>(numbers_.barrelDamage), 0.0f);
        return;
    }
    const OilPart* part = reg.try_get<OilPart>(thing);
    if (part == nullptr) {
        return;
    }
    if (pipeRole(s.role)) {
        breakPipe(thing);
        return;
    }
    if (s.blast <= 0.0) {
        return;
    }
    double full = 1.0;
    if (s.role == OilRole::Tank || s.role == OilRole::FuelPump) {
        full = std::clamp(storedIn(thing) / std::max(1.0, capacityOf(thing)), 0.0, 1.0);
    } else {
        full = part->flow > 0.0f ? 1.0 : 0.3;
    }
    const double share = s.emptyBlast + (1.0 - s.emptyBlast) * std::cbrt(full);
    addBlast(thing, static_cast<float>(s.blast * share), static_cast<float>(numbers_.barrelDamage * 1.5), static_cast<float>(s.blastDamage * share));
}

void OilSystem::stepBlasts(uint64_t seed) {
    if (blasts_.empty()) {
        return;
    }
    std::vector<OilBlast> due;
    for (OilBlast& b : blasts_) {
        if (--b.steps <= 0) {
            due.push_back(b);
        }
    }
    blasts_.erase(std::remove_if(blasts_.begin(), blasts_.end(), [](const OilBlast& b) { return b.steps <= 0; }), blasts_.end());
    for (const OilBlast& b : due) {
        Explosion ex;
        ex.x = b.x;
        ex.y = b.y;
        ex.z = b.z;
        ex.level = b.level;
        seed = splitMix64(seed + 1);
        ex.seed = seed;
        if (b.breaks > 0.0f && bomb_.valid()) {
            ex.radius = b.radius * 0.6f;
            ex.damage = b.breaks;
            ex.damageType = bomb_;
            combat_.explode(ex);
        }
        if (burn_.valid()) {
            ex.radius = b.radius;
            ex.damage = b.damage;
            ex.damageType = burn_;
            ex.seed = splitMix64(seed);
            combat_.explode(ex);  // the fire system lights what a blast of flames covers
        }
    }
}

bool OilSystem::shotMeets(float x0, float y0, float z0, float x1, float y1, float z1, float& t, Entity& barrel) const {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0e-4f) {
        return false;
    }
    const int parts = std::max(1, static_cast<int>(std::ceil(len / 0.5f)));
    CellPos last{-1, -1, 0};
    for (int i = 0; i <= parts; ++i) {
        const float s = static_cast<float>(i) / static_cast<float>(parts);
        const CellPos c{static_cast<int>(std::floor(x0 + dx * s)), static_cast<int>(std::floor(y0 + dy * s)), 0};
        if ((c.x == last.x && c.y == last.y) || !map_.inBounds(c)) {
            continue;
        }
        last = c;
        if (z0 + (z1 - z0) * s > map_.groundHeight(c) + kOilDrumHeight + 0.6f) {
            continue;
        }
        for (const Entity e : things_.itemsAt(c)) {
            if (!specOf(e).barrel) {
                continue;
            }
            const float cx = static_cast<float>(c.x) + 0.5f - x0;
            const float cy = static_cast<float>(c.y) + 0.5f - y0;
            const float at = std::clamp((cx * dx + cy * dy) / (len * len), 0.0f, 1.0f);
            const float ox = cx - dx * at;
            const float oy = cy - dy * at;
            const float z = z0 + (z1 - z0) * at;
            const float ground = map_.heightAt(x0 + dx * at, y0 + dy * at);
            if (ox * ox + oy * oy <= kOilDrumRadius * kOilDrumRadius && z >= ground && z <= ground + kOilDrumHeight) {
                t = at;
                barrel = e;
                return true;
            }
        }
    }
    return false;
}

void OilSystem::hurtBarrel(Entity barrel, float damage) {
    const HitPoints* hp = things_.registry().valid(barrel) ? things_.registry().try_get<HitPoints>(barrel) : nullptr;
    if (hp == nullptr || damage <= 0.0f || !things_.spawned(barrel)) {
        return;
    }
    const int hurt = std::max(1, static_cast<int>(std::lround(damage)));
    const bool goes = static_cast<double>(hp->current - hurt) < numbers_.barrelBreak * static_cast<double>(hp->max);
    combat_.damageBuilding(barrel, goes ? std::max(1, hp->current) : hurt);  // its hook (onDestroy) makes the blast
}

void OilSystem::burst(const Explosion& explosion) {
    if (explosion.damage <= 0.0f) {
        return;
    }
    const int reach = static_cast<int>(std::ceil(explosion.radius));
    const int cx = static_cast<int>(std::floor(explosion.x));
    const int cy = static_cast<int>(std::floor(explosion.y));
    std::vector<std::pair<Entity, float>> hit;
    for (int y = cy - reach; y <= cy + reach; ++y) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            const CellPos c{x, y, explosion.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            const float dx = static_cast<float>(x) + 0.5f - explosion.x;
            const float dy = static_cast<float>(y) + 0.5f - explosion.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > explosion.radius) {
                continue;
            }
            for (const Entity e : things_.itemsAt(c)) {
                if (specOf(e).barrel) {
                    hit.emplace_back(e, explosion.damage * (1.0f - 0.5f * d / explosion.radius));
                }
            }
        }
    }
    for (const auto& [e, amount] : hit) {
        hurtBarrel(e, amount * 2.0f);  // thin steel: a wave that knocks people down splits it
    }
}

// ---- Panel ----------------------------------------------------------------------------------------------------------

std::vector<std::string> OilSystem::lines(Entity building) const {
    std::vector<std::string> out;
    const entt::registry& reg = things_.registry();
    const OilPart* part = reg.valid(building) ? reg.try_get<OilPart>(building) : nullptr;
    if (part == nullptr) {
        return out;
    }
    const OilSpec& s = specOf(building);
    if (part->why != nullptr) {
        out.push_back(part->why);
    }
    const auto netLine = [&](Fluid fluid) {
        const int n = part->net[oilIndex(fluid)];
        if (n < 0 || static_cast<size_t>(n) >= nets_.size()) {
            return;
        }
        const OilNet& net = nets_[static_cast<size_t>(n)];
        if (!net.any) {
            out.push_back("This line is empty: nothing pumps into it.");
            return;
        }
        std::string text = std::string("This line carries ") + kOilFluidWords[oilIndex(net.fluid)] + ": " + oilAmount(net.supply) + " a day in, " +
                           oilAmount(net.demand) + " a day wanted";
        if (net.capacity > 0.0) {
            text += ", " + oilAmount(net.stored) + " of " + oilAmount(net.capacity) + " in tanks";
        }
        out.push_back(text + ".");
    };
    switch (s.role) {
        case OilRole::Buried:
            if ((part->arms & 16u) == 0) {
                out.push_back("It goes down here, but no other end faces it within " + std::to_string(s.reach) + " metres.");
            }
            netLine(Fluid::Crude);
            break;
        case OilRole::Valve: {
            bool pours = false;
            for (const OilLeak& leak : leaks_) {
                pours = pours || (leak.outlet && leak.from.front() == cellOf(reg.get<Position>(building)));
            }
            out.push_back(part->tripped              ? "Shut by itself: the pipe beside it is broken. It opens again once that is mended."
                          : part->shut && part->valve == 0 ? "Shut: nothing is joined on one side. Open it to let the line pour out here."
                          : part->shut               ? "Shut."
                          : pours                    ? "Open: the line pours out here."
                                                     : "Open.");
            netLine(Fluid::Crude);
            break;
        }
        case OilRole::Pipe:
        case OilRole::Post:
            netLine(Fluid::Crude);
            break;
        case OilRole::Tank:
            out.push_back("Holds " + oilAmount(storedIn(building)) + " of " + oilAmount(capacityOf(building)) + " " + kOilFluidWords[oilIndex(s.fluid)] + ".");
            netLine(s.fluid);
            break;
        case OilRole::PumpJack:
            out.push_back("Pumping " + oilAmount(part->throughput) + " of " + oilAmount(s.perDay) + " crude a day" +
                          (part->net[oilIndex(Fluid::Crude)] < 0 ? ", into drums." : "."));
            break;
        case OilRole::WaterPump:
            out.push_back("Pumping " + oilAmount(part->throughput) + " of " + oilAmount(s.perDay) + " water a day.");
            break;
        case OilRole::Refinery: {
            const double run = part->throughput;
            out.push_back("Refining " + oilAmount(run) + " of " + oilAmount(s.perDay) + " crude a day.");
            if (run > 0.0) {
                out.push_back("Makes " + oilAmount(run * s.makesFuel) + " chemfuel, " + oilAmount(run * s.makesPlastic) + " plastic and " +
                              oilAmount(run * s.makesGas) + " gas a day.");
            }
            if (part->flare > 0.01f) {
                out.push_back(std::to_string(static_cast<int>(std::lround(part->flare / std::max(0.01f, part->flow) * 100.0f))) +
                              "% of its gas is burnt off: pipe it to a power plant or a gas tank.");
            }
            break;
        }
        case OilRole::PowerPlant:
            out.push_back("Burning " + oilAmount(part->throughput) + " of " + oilAmount(s.perDay) + " gas a day: " +
                          std::to_string(std::lround(power_.wattsOf(building))) + " W.");
            netLine(Fluid::Gas);
            break;
        case OilRole::FuelPump:
            out.push_back("Fills your vehicles that stand within " + oilAmount(s.fillReach) + " m.");
            break;
        default:
            break;
    }
    return out;
}

std::vector<FacilityAction> OilSystem::actions(Entity building) const {
    std::vector<FacilityAction> out;
    const entt::registry& reg = things_.registry();
    const OilPart* part = reg.valid(building) ? reg.try_get<OilPart>(building) : nullptr;
    const OilSpec& s = specOf(building);
    if (part == nullptr || s.role == OilRole::Buried || s.role == OilRole::Post) {
        return out;
    }
    if (s.role == OilRole::Pipe) {
        out.push_back(FacilityAction{"valve", "Build a valve here", false, false, std::string()});
        return out;
    }
    if (s.role == OilRole::Valve) {
        out.push_back(FacilityAction{part->shut ? "open" : "shut", part->shut ? "Open the valve" : "Shut the valve", false, false,
                                     part->tripped ? "the pipe beside it is broken: mend it first, or turn off shutting by itself" : ""});
        out.push_back(FacilityAction{"auto", "Shuts by itself when the pipe breaks", false, part->autoShut, std::string()});
        return out;
    }
    out.push_back(FacilityAction{part->open ? "shut" : "open", part->open ? "Shut the valve" : "Open the valve", false, false, std::string()});
    if (s.role == OilRole::Tank && reg.all_of<Fuel>(building)) {
        out.push_back(FacilityAction{"drums", "Fill drums from the tank", false, false,
                                     reg.get<Fuel>(building).amount < 1.0f ? "the tank is empty" : ""});
    }
    return out;
}

bool OilSystem::command(Entity building, const std::string& action, std::string& error) {
    entt::registry& reg = things_.registry();
    OilPart* part = reg.valid(building) ? reg.try_get<OilPart>(building) : nullptr;
    if (part == nullptr) {
        error = "that is no part of the oil works";
        return false;
    }
    const OilRole role = specOf(building).role;
    if (role == OilRole::Pipe && action == "valve") {
        return planValve_ ? planValve_(cellOf(reg.get<Position>(building)), error) : false;
    }
    if (role == OilRole::Valve) {
        if (action == "auto") {
            part->autoShut = !part->autoShut;
            part->tripped = part->tripped && part->autoShut;
        } else {
            part->valve = action == "open" ? 1 : 2;
        }
        dirty_ = true;
        return true;
    }
    if (action == "shut" || action == "open") {
        part->open = action == "open";
        return true;
    }
    if (action == "drums") {
        const DefId item = specOf(building).fluid == Fluid::Fuel ? chemfuel_ : crude_;
        const int most = item.valid() ? static_cast<int>(defs_.get(item).integer("stackLimit", 1)) : 0;
        const int full = static_cast<int>(take(building, std::floor(std::min<double>(most, reg.get<Fuel>(building).amount))));
        if (full < 1 || !drop_) {
            error = "the tank is empty";
            return false;
        }
        drop_(item, full, reg.get<Footprint>(building).rect());
        return true;
    }
    error = "it can't do that";
    return false;
}

// ---- Saving ---------------------------------------------------------------------------------------------------------

bool OilSystem::restore(const OilSaved& saved, std::string& error) {
    for (const TarPatch& p : saved.patches) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !(p.radius > 0.0f) || p.radius > 50.0f) {
            error = "the save file has a bad tar patch";
            return false;
        }
    }
    patches_ = saved.patches;
    blasts_ = saved.blasts;
    leaks_ = saved.leaks;
    built_ = false;
    update();
    return true;
}

void OilSystem::hashState(StateHasher& h) const {
    if (patches_.empty() && blasts_.empty() && leaks_.empty()) {
        return;  // so older hashes stay
    }
    h.add(static_cast<uint64_t>(patches_.size()));
    for (const TarPatch& p : patches_) {
        h.add(p.x);
        h.add(p.y);
        h.add(p.radius);
        h.add(static_cast<uint64_t>(p.seed));
    }
    h.add(static_cast<uint64_t>(leaks_.size()));
    for (const OilLeak& l : leaks_) {
        h.add(l.cell.x);
        h.add(l.cell.y);
        h.add(l.seconds);
        h.add(l.burning);
        h.add(l.gas);
    }
    h.add(static_cast<uint64_t>(blasts_.size()));
    for (const OilBlast& b : blasts_) {
        h.add(b.x);
        h.add(b.y);
        h.add(b.steps);
    }
}

void OilSystem::hashThing(Entity e, StateHasher& h) const {
    if (const OilPart* part = things_.registry().try_get<OilPart>(e)) {
        h.add(uint64_t{0x6F696C});
        h.add(part->held);
        h.add(part->plastic);
        h.add(part->open);
        h.add(static_cast<int>(part->valve));
        h.add(part->autoShut);
        h.add(part->tripped);
    }
}

}  // namespace colony
