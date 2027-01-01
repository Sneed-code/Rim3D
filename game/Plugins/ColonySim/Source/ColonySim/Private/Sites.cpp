// Places to explore on the map (docs/design/explore-sites.md): finding the ground for a plan (SiteGen.h), building it,
// and running it: loot and guards when somebody comes near, traps noticed, records read, things taken. Also the colony's
// end of it: sites that quests ask for on world tiles (Sim::askSite), built when the tile's map is made.
#include "ColonySim/Sites.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Loot.h"
#include "ColonySim/Map.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Things.h"
#include "ColonySim/Troops.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <queue>
#include <utility>

namespace colony {

namespace {

constexpr int kSitesEvery = 5;         // steps between looks at who is near a site
constexpr int kSitesHomeEdge = 14;     // cells kept free at the map's edge, where caravans and raiders walk on
constexpr float kSitesCentreClear = 45.0f;  // metres kept clear round the middle, where games start
constexpr int kSitesApart = 12;        // cells between two sites' sheets
constexpr int kSitesStrip = 2;         // cells round a sheet that map generators keep out of
constexpr int kSitesTunnelMost = 60;   // steps of tunnel a site dug into rock may need
constexpr int kSitesDx[4] = {0, 1, 0, -1};
constexpr int kSitesDy[4] = {1, 0, -1, 0};
const char* const kSitesNobody = "None";
const char* const kSitesOldSide = "OldCrews";  // whose traps and turrets they are where nobody guards the place

uint64_t sitesText(const std::string& text) {
    uint64_t h = 0x73697465ULL;
    for (const char c : text) {
        h = splitMix64(h ^ static_cast<uint64_t>(static_cast<unsigned char>(c)));
    }
    return h;
}

bool sitesIn(const CellRect& r, CellPos c) {
    return c.level == r.level && c.x >= r.minX && c.y >= r.minY && c.x < r.minX + r.sizeX && c.y < r.minY + r.sizeY;
}

float sitesGap(const CellRect& r, float x, float y) {
    const float dx = std::max({static_cast<float>(r.minX) - x, x - static_cast<float>(r.minX + r.sizeX), 0.0f});
    const float dy = std::max({static_cast<float>(r.minY) - y, y - static_cast<float>(r.minY + r.sizeY), 0.0f});
    return std::hypot(dx, dy);
}

void sitesReplace(std::string& text, const std::string& what, const std::string& with) {
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
        text.replace(at, what.size(), with);
    }
}

// A machine that has been through a crash: hit all over until each part of it is down to about `share` of its strength.
void sitesWear(HealthSystem& health, const Health& body, Entity pawn, DefId hurt, float share, Rng& rng) {
    const int zones = static_cast<int>(health.zoneNames(pawn).size());
    if (!hurt.valid()) {
        return;
    }
    if (zones == 0) {  // a body counted part by part: a little off each in turn, until it walks at about its share of the pace
        const float slow = std::clamp(share, 0.4f, 1.0f);
        for (int round = 0; round < 8; ++round) {
            for (int part = 0; part < 200 && health.hasPart(pawn, part); ++part) {
                if (body.movingFactor <= slow || health.incapacitated(pawn)) {
                    return;
                }
                if (rng.unit() < 0.5f) {
                    health.addInjury(pawn, part, hurt, health.partMaxHitPoints(pawn, part) * 0.08f);
                }
            }
        }
        return;
    }
    std::vector<int> partOf(static_cast<size_t>(zones), -1);  // a part on the outside of each zone
    for (int part = 0; part < 200 && health.hasPart(pawn, part); ++part) {
        const int zone = health.partZone(pawn, part);
        if (zone >= 0 && zone < zones && partOf[static_cast<size_t>(zone)] < 0) {
            partOf[static_cast<size_t>(zone)] = part;
        }
    }
    for (int zone = 0; zone < zones; ++zone) {
        const int part = partOf[static_cast<size_t>(zone)];
        const float target = std::clamp(share + 0.2f * (rng.unit() - 0.5f), 0.25f, 1.0f);
        for (int hit = 0; part >= 0 && hit < 40 && health.zoneHealth(pawn, zone) > target && !health.incapacitated(pawn); ++hit) {
            health.addInjury(pawn, part, hurt, std::max(1.0f, health.partZoneHp(pawn, part) * 0.1f));  // not a hit: its armour would stop that
        }
    }
}

}  // namespace

struct SiteSystem::Rules {
    const Def* def = nullptr;
    int homeMinMap = 384;
    float homeChance = 1.0f;
    float homeMin = 130.0f;
    float homeMax = 230.0f;
    float visitChance = 0.4f;
    float activate = 60.0f;
    float deactivate = 110.0f;
    float read = 1.8f;
    float spot = 4.0f;
    float spotChance = 0.35f;
    float trapDamage = 0.35f;
    float pointsFactor = 0.7f;
    float minPoints = 70.0f;
    float maxPoints = 900.0f;
    int maxGuards = 12;
    float healthLo = 0.45f;
    float healthHi = 1.0f;
    DefId record;
};

// What the map is like for building on, worked out once for a search.
struct SiteSystem::Ground {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> kind;  // 0 never, 1 open ground, 2 can be made so (shallows, marsh, rock), 3 deep still water
    std::vector<int> good;      // prefix sums of kind 1, of kinds 1 and 2, of all but 0, and of rock
    std::vector<int> fair;
    std::vector<int> any;
    std::vector<int> rock;
    uint32_t group = 0;         // the region group people come from

    int in(const std::vector<int>& sums, int x0, int y0, int sx, int sy) const {
        const auto at = [&](int x, int y) { return sums[static_cast<size_t>(y * (w + 1) + x)]; };
        return at(x0 + sx, y0 + sy) - at(x0, y0 + sy) - at(x0 + sx, y0) + at(x0, y0);
    }
    uint8_t of(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? uint8_t{0} : kind[static_cast<size_t>(y * w + x)]; }
};

SiteSystem::SiteSystem(Sim& sim) : sim_(sim) {}

SiteSystem::Rules SiteSystem::rules() const {
    Rules r;
    const DefDatabase& defs = *sim_.defs_;
    r.def = defs.find("Rules", "SiteRules");
    if (r.def == nullptr) {
        return r;
    }
    const auto number = [&](const char* name, float& value) { value = static_cast<float>(r.def->number(name, value)); };
    r.homeMinMap = static_cast<int>(r.def->integer("homeMinMap", r.homeMinMap));
    number("homeChance", r.homeChance);
    number("homeMinDistanceM", r.homeMin);
    number("homeMaxDistanceM", r.homeMax);
    number("visitChance", r.visitChance);
    number("activateM", r.activate);
    number("deactivateM", r.deactivate);
    number("readM", r.read);
    number("spotM", r.spot);
    number("spotChance", r.spotChance);
    number("trapDamageFactor", r.trapDamage);
    number("pointsFactor", r.pointsFactor);
    number("minPoints", r.minPoints);
    number("maxPoints", r.maxPoints);
    r.maxGuards = static_cast<int>(r.def->integer("maxGuards", r.maxGuards));
    r.healthLo = static_cast<float>(r.def->numberAt("wallHealth", 0, r.healthLo));
    r.healthHi = static_cast<float>(r.def->numberAt("wallHealth", 1, r.healthHi));
    r.record = defs.idOf("Things", r.def->text("record", "SiteRecord"));
    return r;
}

bool SiteSystem::unsafe(CellPos cell) const {
    return std::any_of(state_.sites.begin(), state_.sites.end(), [&](const Site& s) { return !s.cleared && !s.claimed && sitesIn(s.rect, cell); });
}

bool SiteSystem::blocked(int x, int y) const {
    for (const Site& s : state_.sites) {
        if (x >= s.rect.minX - kSitesStrip && y >= s.rect.minY - kSitesStrip && x < s.rect.minX + s.rect.sizeX + kSitesStrip &&
            y < s.rect.minY + s.rect.sizeY + kSitesStrip) {
            return true;
        }
    }
    return false;
}

std::string SiteSystem::pickKind(uint64_t seed) const {
    const DefDatabase& defs = *sim_.defs_;
    const std::vector<DefId> kinds = defs.idsOfKind("SiteKinds");
    double total = 0.0;
    for (const DefId id : kinds) {
        total += defs.get(id).number("weight", 1.0);
    }
    Rng rng(seed ^ 0x6B696E64ULL);
    double at = static_cast<double>(rng.unit()) * total;
    for (const DefId id : kinds) {
        at -= defs.get(id).number("weight", 1.0);
        if (at < 0.0) {
            return defs.get(id).defName();
        }
    }
    return kinds.empty() ? std::string() : defs.get(kinds.back()).defName();
}

void SiteSystem::placeOwn() {
    const Rules r = rules();
    const Map& map = sim_.map_;
    if (r.def == nullptr || sim_.settings_.flatMap) {
        return;
    }
    const bool visit = sim_.settings_.world.visit;
    // The one start map has the same place on it in every game (docs/design/start-location.md).
    const uint64_t land = sim_.site_ && sim_.site_->home && !visit ? sim_.site_->mapSeed : sim_.settings_.seed;
    const uint64_t seed = splitMix64(land ^ 0x6578706C6F7265ULL);
    Rng rng(seed);
    if (!visit && std::min(map.width(), map.height()) < r.homeMinMap) {
        return;
    }
    if (rng.unit() >= (visit ? r.visitChance : r.homeChance)) {
        return;
    }
    SiteAsk ask;
    ask.kind = pickKind(seed);
    ask.minDistanceM = r.homeMin;
    ask.maxDistanceM = r.homeMax;
    std::string ignored;
    build(ask, seed, ignored);  // a map with no room for one has none
}

// ---- Finding the ground ---------------------------------------------------------------------------------------------

bool SiteSystem::findGround(const SitePlan& plan, const Ground& g, uint64_t seed, float minDistance, float maxDistance, int pass, CellPos& at,
                            std::vector<CellPos>& tunnel, const PlanArea* own) const {
    const Map& map = sim_.map_;
    Regions& regions = sim_.map_.regions();
    const int margin = std::min(kSitesHomeEdge, (std::min(g.w, g.h) - std::max(plan.width, plan.height)) / 2);
    if (margin < 1) {
        return false;
    }
    struct Spot {
        int x, y;
        float score;
    };
    std::vector<Spot> spots;
    const int area = plan.width * plan.height;
    Rng rng(seed ^ 0x67726F756E64ULL, static_cast<uint64_t>(pass) + 3);
    const int step = 3;
    const float midX = static_cast<float>(g.w) * 0.5f;
    const float midY = static_cast<float>(g.h) * 0.5f;
    const bool visit = sim_.settings_.world.visit;
    const bool dug = pass < 0;
    for (int y = margin; y + plan.height <= g.h - margin; y += step) {
        for (int x = margin; x + plan.width <= g.w - margin; x += step) {
            if (g.in(g.any, x, y, plan.width, plan.height) < area) {
                continue;
            }
            if (dug) {
                if (g.in(g.rock, x + 3, y + 3, plan.width - 6, plan.height - 6) * 100 < (plan.width - 6) * (plan.height - 6) * 88) {
                    continue;
                }
            } else if (pass < 2 ? g.in(g.good, x, y, plan.width, plan.height) < area
                                : pass == 2 && g.in(g.fair, x, y, plan.width, plan.height) < area) {
                continue;
            }
            const float d = std::hypot(static_cast<float>(x) + static_cast<float>(plan.width) * 0.5f - midX,
                                       static_cast<float>(y) + static_cast<float>(plan.height) * 0.5f - midY);
            float score = rng.unit();
            if (own != nullptr) {
                // The spot the start map keeps for it: as near its middle as the ground lets it.
                const float off = std::hypot(static_cast<float>(x) + static_cast<float>(plan.width) * 0.5f - own->x,
                                             static_cast<float>(y) + static_cast<float>(plan.height) * 0.5f - own->y);
                if (off > std::max(own->rx, own->ry)) {
                    continue;
                }
                score = -off;
            } else if (!visit) {
                const float reach = std::hypot(static_cast<float>(plan.width), static_cast<float>(plan.height)) * 0.5f;
                if (d - reach < kSitesCentreClear * (pass == 3 ? 0.6f : 1.0f)) {
                    continue;
                }
                // Outside the wanted ring: the nearer to it the better, and only if the caller allows it at all.
                const float off = d < minDistance ? minDistance - d : d > maxDistance ? d - maxDistance : 0.0f;
                score -= off;
                if (off > 0.0f && pass < 3 && maxDistance < 1.0e8f && minDistance > 0.0f) {
                    continue;
                }
            }
            bool clear = true;
            for (const Site& s : state_.sites) {
                clear = clear && (x + plan.width + kSitesApart <= s.rect.minX || s.rect.minX + s.rect.sizeX + kSitesApart <= x ||
                                  y + plan.height + kSitesApart <= s.rect.minY || s.rect.minY + s.rect.sizeY + kSitesApart <= y);
            }
            if (clear) {
                spots.push_back(Spot{x, y, score});
            }
        }
    }
    std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.score > b.score; });
    const float rise = pass <= 0 ? 2.5f : pass == 1 ? 6.0f : 1.0e9f;
    const size_t most = dug ? 60 : 400;
    for (size_t i = 0; i < spots.size() && i < most; ++i) {
        const Spot& s = spots[i];
        if (dug) {
            // A winding way out through the rock to ground people can get to.
            const auto solid = [&](int x, int y) {
                const int px = x - s.x;
                const int py = y - s.y;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (plan.at(px + dx, py + dy) != SiteCell::Outside) {
                            return true;
                        }
                    }
                }
                return false;
            };
            struct Step {
                int cost;
                int index;
                bool operator<(const Step& o) const { return cost > o.cost || (cost == o.cost && index > o.index); }
            };
            std::priority_queue<Step> open;
            std::map<int, std::pair<int, int>> best;  // cell: cost, where from
            const int start = (s.y + plan.entrance.y) * g.w + s.x + plan.entrance.x;
            open.push(Step{0, start});
            best[start] = {0, -1};
            int found = -1;
            while (!open.empty() && best.size() < 9000) {
                const Step now = open.top();
                open.pop();
                if (now.cost > best[now.index].first) {
                    continue;
                }
                const int x = now.index % g.w;
                const int y = now.index / g.w;
                const CellPos c{x, y, 0};
                if (now.index != start && map.walkable(c) && regions.groupAt(c) == g.group) {
                    found = now.index;
                    break;
                }
                for (int d = 0; d < 4; ++d) {
                    const int nx = x + kSitesDx[d];
                    const int ny = y + kSitesDy[d];
                    if (g.of(nx, ny) == 0 || g.of(nx, ny) == 3 || nx < 2 || ny < 2 || nx >= g.w - 2 || ny >= g.h - 2) {
                        continue;
                    }
                    if (solid(nx, ny) && std::abs(nx - (s.x + plan.entrance.x)) + std::abs(ny - (s.y + plan.entrance.y)) > 1) {
                        continue;
                    }
                    const int n = ny * g.w + nx;
                    const int cost = now.cost + 2 + static_cast<int>(splitMix64(seed ^ static_cast<uint64_t>(n / 3)) % 5);
                    const auto it = best.find(n);
                    if (cost <= kSitesTunnelMost * 4 && (it == best.end() || cost < it->second.first)) {
                        best[n] = {cost, now.index};
                        open.push(Step{cost, n});
                    }
                }
            }
            if (found < 0) {
                continue;
            }
            tunnel.clear();
            for (int c = found; c >= 0; c = best[c].second) {
                tunnel.push_back(CellPos{c % g.w, c / g.w, 0});
            }
            std::reverse(tunnel.begin(), tunnel.end());
            // Two cells wide where that breaks into nothing.
            const size_t line = tunnel.size();
            for (size_t k = 1; k < line; ++k) {
                const CellPos c{tunnel[k].x + (tunnel[k].x == tunnel[k - 1].x ? 1 : 0), tunnel[k].y + (tunnel[k].x == tunnel[k - 1].x ? 0 : 1), 0};
                if (g.of(c.x, c.y) != 0 && g.of(c.x, c.y) != 3 && !solid(c.x, c.y)) {
                    tunnel.push_back(c);
                }
            }
            at = CellPos{s.x, s.y, 0};
            return true;
        }
        float lo = 1.0e9f;
        float hi = -1.0e9f;
        for (int y = s.y; y < s.y + plan.height; ++y) {
            for (int x = s.x; x < s.x + plan.width; ++x) {
                const float z = map.groundHeight(CellPos{x, y, 0});
                lo = std::min(lo, z);
                hi = std::max(hi, z);
            }
        }
        if (hi - lo > rise) {
            continue;
        }
        // The ring of land round it is one piece with the land people come over.
        bool joined = false;
        for (int x = s.x; x < s.x + plan.width && !joined; ++x) {
            for (const int y : {s.y, s.y + plan.height - 1}) {
                const CellPos c{x, y, 0};
                joined = joined || (map.walkable(c) && regions.groupAt(c) == g.group);
            }
        }
        for (int y = s.y; y < s.y + plan.height && !joined; ++y) {
            for (const int x : {s.x, s.x + plan.width - 1}) {
                const CellPos c{x, y, 0};
                joined = joined || (map.walkable(c) && regions.groupAt(c) == g.group);
            }
        }
        if (joined) {
            at = CellPos{s.x, s.y, 0};
            tunnel.clear();
            return true;
        }
    }
    return false;
}

bool SiteSystem::build(const SiteAsk& ask, uint64_t seed, std::string& error) {
    const DefDatabase& defs = *sim_.defs_;
    const Rules r = rules();
    const std::string kindName = ask.kind.empty() ? pickKind(seed) : ask.kind;
    const Def* kind = defs.find("SiteKinds", kindName);
    if (r.def == nullptr || kind == nullptr) {
        error = "no SiteKinds def '" + kindName + "'";
        return false;
    }
    Map& map = sim_.map_;
    const PlanArea* own = map.plan() != nullptr ? map.plan()->holding(ask.key) : nullptr;
    Ground g;
    g.w = map.width();
    g.h = map.height();
    g.kind.assign(static_cast<size_t>(g.w * g.h), 0);
    for (int y = 0; y < g.h; ++y) {
        for (int x = 0; x < g.w; ++x) {
            const CellPos c{x, y, 0};
            uint8_t& k = g.kind[static_cast<size_t>(y * g.w + x)];
            if (map.buildingAt(c) != kNoEntity || map.hasDeck(c) || sim_.floors_->at(c).valid() || sim_.farming_->zoneAt(c) != kNoGrowingZone ||
                sim_.zones_->zoneAt(c) != kNoZone ||
                (map.plan() != nullptr && map.plan()->keepClear(static_cast<float>(x), static_cast<float>(y), own))) {
                continue;
            }
            switch (map.terrain(c)) {
                case Terrain::Soil:
                case Terrain::Sand:
                case Terrain::RoughStone:
                case Terrain::Mud: k = 1; break;
                case Terrain::ShallowWater:
                case Terrain::Marsh: k = map.flowing(c) ? uint8_t{0} : uint8_t{2}; break;
                case Terrain::Rock: k = 2; break;
                case Terrain::Water: k = map.flowing(c) ? uint8_t{0} : uint8_t{3}; break;
                default: break;
            }
        }
    }
    // People at the spot when it is asked for in a running game: nothing is built on top of them.
    for (const auto [e, mover, pos] : sim_.things_->registry().view<const Mover, const Position>().each()) {
        (void)e;
        (void)mover;
        const CellPos c = cellOf(pos);
        for (int y = c.y - 3; y <= c.y + 3; ++y) {
            for (int x = c.x - 3; x <= c.x + 3; ++x) {
                if (map.inBounds(CellPos{x, y, 0})) {
                    g.kind[static_cast<size_t>(y * g.w + x)] = 0;
                }
            }
        }
    }
    const auto sums = [&](std::vector<int>& out, auto wanted) {
        out.assign(static_cast<size_t>((g.w + 1) * (g.h + 1)), 0);
        for (int y = 0; y < g.h; ++y) {
            for (int x = 0; x < g.w; ++x) {
                const auto i = [&](int px, int py) { return static_cast<size_t>(py * (g.w + 1) + px); };
                out[i(x + 1, y + 1)] = (wanted(x, y) ? 1 : 0) + out[i(x, y + 1)] + out[i(x + 1, y)] - out[i(x, y)];
            }
        }
    };
    sums(g.good, [&](int x, int y) { return g.of(x, y) == 1; });
    sums(g.fair, [&](int x, int y) { return g.of(x, y) == 1 || g.of(x, y) == 2; });
    sums(g.any, [&](int x, int y) { return g.of(x, y) != 0; });
    sums(g.rock, [&](int x, int y) { return map.terrain(CellPos{x, y, 0}) == Terrain::Rock; });
    // The biggest stretch of land one can walk about on (the colony's, on any map worth starting on).
    Regions& regions = map.regions();
    std::map<uint32_t, int> groups;
    for (int y = 2; y < g.h; y += 5) {
        for (int x = 2; x < g.w; x += 5) {
            const CellPos c{x, y, 0};
            if (map.walkable(c)) {
                ++groups[regions.groupAt(c)];
            }
        }
    }
    int most = 0;
    for (const auto& [group, n] : groups) {
        if (n > most) {
            most = n;
            g.group = group;
        }
    }
    // On another tile people walk in at whichever edge has a way to the middle (CaravanSystem::enterMap): that land, then.
    if (sim_.settings_.world.visit) {
        CellPos middle{g.w / 2, g.h / 2, 0};
        for (int tries = 0; tries < 64 && !map.walkable(middle); ++tries) {
            middle.x = std::min(g.w - 1, middle.x + 1);
        }
        const auto it = map.walkable(middle) ? groups.find(regions.groupAt(middle)) : groups.end();
        if (it != groups.end() && it->second * 10 >= most) {
            g.group = it->first;
        }
    }
    if (most == 0) {
        error = "there is no ground to build on";
        return false;
    }

    SitePlanWants wants;
    for (const SiteAsk::Use& use : ask.uses) {
        wants.uses.push_back(SitePlanWants::Use{use.id, use.thing, use.room});
    }
    wants.extraClues = static_cast<int>(std::count_if(ask.clues.begin(), ask.clues.end(), [](const SiteAsk::Clue& c) { return c.extra; }));
    // A few plans, the first that fits; each later pass takes worse ground.
    CellPos at;
    std::vector<CellPos> tunnel;
    SitePlan plan;
    bool found = false;
    for (int pass = 0; own != nullptr && pass <= 3 && !found; ++pass) {
        for (int i = 0; i < 3 && !found; ++i) {
            const uint64_t draw = splitMix64(seed ^ (0x706C616EULL + static_cast<uint64_t>(i)));
            plan = makeSitePlan(defs, *kind, draw, wants);
            found = !plan.rooms.empty() && findGround(plan, g, draw, 0.0f, 1.0e9f, pass, at, tunnel, own);
        }
    }
    for (int pass = kind->text("layout") == "Lab" ? -1 : 0; pass <= 3 && !found; ++pass) {
        for (int i = 0; i < 3 && !found; ++i) {
            const uint64_t draw = splitMix64(seed ^ (0x706C616EULL + static_cast<uint64_t>(i)));
            plan = makeSitePlan(defs, *kind, draw, wants);
            found = !plan.rooms.empty() && findGround(plan, g, draw, ask.minDistanceM, ask.maxDistanceM, pass, at, tunnel);
        }
    }
    if (!found) {
        error = "there is no room on the map for a " + kind->label();
        return false;
    }
    Site site;
    site.key = ask.key;
    site.kind = kindName;
    site.seed = seed;
    site.points = ask.points;
    site.captiveSide = ask.captiveSide;
    site.leader = ask.leader;
    // Whose place it is now.
    site.guards = ask.guards;
    if (site.guards.empty()) {
        const std::vector<std::string> names = kind->keys("guards");
        double total = 0.0;
        for (const std::string& n : names) {
            total += kind->number(("guards." + n).c_str());
        }
        Rng rng(seed ^ 0x67756172ULL);
        double roll = static_cast<double>(rng.unit()) * total;
        site.guards = kSitesNobody;
        for (const std::string& n : names) {
            roll -= kind->number(("guards." + n).c_str());
            if (roll < 0.0) {
                site.guards = n;
                break;
            }
        }
    }
    state_.sites.push_back(std::move(site));
    raise(plan, at, tunnel, *kind, seed);
    tell(state_.sites.back(), ask, plan, at, seed);
    return true;
}

const Def* SiteSystem::kindDef(const DefDatabase& defs, const std::string& kind) {
    const Def* found = defs.find("SiteKinds", kind);
    return found != nullptr ? found : defs.find("PlaceKinds", kind);
}

Site& SiteSystem::settle(const SitePlan& plan, const SiteAsk& ask, uint64_t seed) {
    Site site;
    site.key = ask.key;
    site.kind = ask.kind;
    site.seed = seed;
    site.points = ask.points;
    site.guards = ask.guards.empty() ? std::string(kSitesNobody) : ask.guards;
    site.captiveSide = ask.captiveSide;
    site.leader = ask.leader;
    state_.sites.push_back(std::move(site));
    tell(state_.sites.back(), ask, plan, CellPos{0, 0, 0}, seed);
    return state_.sites.back();
}

void SiteSystem::hideTrap(DefId trap, CellPos cell, const std::string& guards) {
    entt::registry& reg = sim_.things_->registry();
    const Entity made = trap.valid() ? sim_.things_->spawn(trap, cell) : kNoEntity;
    Trap* set = made != kNoEntity ? reg.try_get<Trap>(made) : nullptr;
    if (set == nullptr) {
        return;
    }
    const FactionId side = sim_.raids_->factionId(guards == kSitesNobody || guards == "Chitinid" ? std::string(kSitesOldSide) : guards);
    set->known.assign(1, side);
    if (const int hp = sim_.construction_->maxHitPoints(trap, DefId{}); hp > 0) {
        reg.emplace_or_replace<HitPoints>(made, HitPoints{hp, hp});
    }
    reg.emplace_or_replace<Rigged>(made, Rigged{side, kNoEntity, rules().trapDamage, false});
    reg.emplace_or_replace<Unowned>(made);
}

void SiteSystem::standFixtures(Site& site) {
    watchUses(site);
    watchGates(site);
}

bool SiteSystem::gateOpen(const std::string& id) const {
    for (const Site& site : state_.sites) {
        for (const SiteGate& gate : site.gates) {
            if (gate.id == id) {
                return gate.open;
            }
        }
    }
    return true;
}

// ---- Building it ------------------------------------------------------------------------------------------------------

void SiteSystem::raise(const SitePlan& plan, CellPos at, const std::vector<CellPos>& tunnel, const Def& kind, uint64_t seed) {
    const DefDatabase& defs = *sim_.defs_;
    const Rules r = rules();
    Map& map = sim_.map_;
    Things& things = *sim_.things_;
    entt::registry& reg = things.registry();
    Rng rng(seed ^ 0x6275696C64ULL);
    const Site& site = state_.sites.back();
    const FactionId side = sim_.raids_->factionId(site.guards == kSitesNobody || site.guards == "Chitinid" ? std::string(kSitesOldSide) : site.guards);

    // The ground: dry, dug out and level.
    const auto openUp = [&](CellPos c) {
        const Terrain before = map.terrain(c);
        if (sim_.mineables_->has(c)) {
            sim_.mineables_->hit(c, sim_.mineables_->hitPoints(c));
        }
        if (map.terrain(c) == Terrain::Rock) {
            map.setTerrain(c, Terrain::RoughStone);
        } else if (map.terrain(c) != Terrain::RoughStone && map.terrain(c) != Terrain::Sand && map.terrain(c) != Terrain::Soil &&
                   map.terrain(c) != Terrain::Mud) {
            map.setTerrain(c, Terrain::Soil);
        }
        if (map.terrain(c) != before) {
            state_.ground.push_back(SiteGround{c, static_cast<uint8_t>(map.terrain(c))});
        }
    };
    int x0 = plan.width;
    int y0 = plan.height;
    int x1 = -1;
    int y1 = -1;
    for (int y = 0; y < plan.height; ++y) {
        for (int x = 0; x < plan.width; ++x) {
            const CellPos c{at.x + x, at.y + y, 0};
            const bool own = plan.at(x, y) != SiteCell::Outside;
            if (own || (tunnel.empty() && !map.groundWalkable(c))) {
                openUp(c);
            }
            if (own) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
            // Its own cells and the strip along its walls are bare; the rest keeps whatever has grown there.
            bool near = own;
            for (int d = 0; d < 4; ++d) {
                near = near || plan.at(x + kSitesDx[d], y + kSitesDy[d]) != SiteCell::Outside;
            }
            if (near) {
                sim_.plants_->remove(c);
            }
        }
    }
    for (const CellPos& c : tunnel) {
        openUp(c);
        sim_.plants_->remove(c);
    }
    map.levelGround(CellRect{at.x + x0, at.y + y0, x1 - x0 + 1, y1 - y0 + 1, 0});

    const auto stuffFor = [&](DefId def, const std::string& wanted) {
        for (const std::string& name : {wanted, kind.text("stuff", "Steel"), std::string("WoodLog"), std::string("Steel"), std::string("BlocksGranite"), std::string("Cloth")}) {
            const DefId stuff = name.empty() ? DefId{} : defs.idOf("Things", name);
            if (stuff.valid() && sim_.construction_->stuffFits(def, stuff)) {
                return stuff;
            }
        }
        return DefId{};
    };
    const auto stand = [&](const std::string& name, const std::string& wanted, CellPos c, Rot4 rot) -> Entity {
        const DefId def = defs.idOf("Things", name);
        if (!def.valid()) {
            return kNoEntity;
        }
        const Entity made = things.spawn(def, c, 1, rot);
        if (made == kNoEntity || reg.get<Thing>(made).category != ThingCategory::Building) {
            return made;
        }
        const DefId stuff = stuffFor(def, wanted);
        if (stuff.valid()) {
            reg.emplace_or_replace<BuiltOf>(made, BuiltOf{stuff});
        }
        if (const int hp = sim_.construction_->maxHitPoints(def, stuff); hp > 0) {
            reg.emplace_or_replace<HitPoints>(made, HitPoints{std::max(1, static_cast<int>(static_cast<float>(hp) * rng.range(r.healthLo, r.healthHi))), hp});
        }
        reg.emplace_or_replace<Unowned>(made);  // nobody's: not mended, not slept in, not counted as the colony's
        return made;
    };

    const auto layFloor = [&](CellPos c, const std::string& name) {
        const DefId floor = defs.idOf("Terrain", name);
        if (floor.valid()) {
            const DefId stuff = defs.get(floor).count("stuffCategories") > 0 || defs.get(floor).has("costStuffCount") ? stuffFor(floor, plan.wallStuff) : DefId{};
            sim_.floors_->set(c, floor, stuff);
        }
    };
    const std::string plain = kind.text("floor", "Concrete");
    for (int y = 0; y < plan.height; ++y) {
        for (int x = 0; x < plan.width; ++x) {
            const SiteCell cell = plan.at(x, y);
            const CellPos c{at.x + x, at.y + y, 0};
            if (cell == SiteCell::Floor) {
                std::string floor = plain;
                for (const SiteRoom& room : plan.rooms) {
                    if (sitesIn(room.rect, CellPos{x, y, 0})) {
                        floor = kind.text(("roles." + room.role + ".floor").c_str(), plain);
                    }
                }
                layFloor(c, floor);
            } else if (cell == SiteCell::Door) {
                layFloor(c, plain);
            } else if (cell == SiteCell::Wall) {
                stand(plan.wall, plan.wallStuff, c, Rot4::North);
            }
        }
    }
    for (int y = 0; y < plan.height; ++y) {
        for (int x = 0; x < plan.width; ++x) {
            if (plan.at(x, y) == SiteCell::Door) {
                // A door faces across the walls beside it: seen from the side, those lie east and west, or north and south.
                const bool across = plan.at(x - 1, y) == SiteCell::Wall || plan.at(x + 1, y) == SiteCell::Wall;
                stand(plan.door, plan.doorStuff, CellPos{at.x + x, at.y + y, 0}, across ? Rot4::North : Rot4::East);
            }
        }
    }
    Entity source = kNoEntity;
    std::vector<Entity> turrets;
    for (const SiteProp& p : plan.props) {
        const Entity made = stand(p.def, p.stuff, CellPos{at.x + p.cell.x, at.y + p.cell.y, 0}, p.rot);
        if (made == kNoEntity) {
            continue;
        }
        if (!p.use.empty()) {
            state_.sites.back().uses.push_back(SiteUse{p.use, p.def, CellPos{at.x + p.cell.x, at.y + p.cell.y, 0}, p.rot, made, false});
        }
        if (p.source && source == kNoEntity) {
            source = made;
        }
        if (p.turret) {
            turrets.push_back(made);
        }
        if (Trap* trap = p.trap ? reg.try_get<Trap>(made) : nullptr; trap != nullptr) {
            trap->known.assign(1, side);
            reg.emplace_or_replace<Rigged>(made, Rigged{side, kNoEntity, r.trapDamage, false});
        }
    }
    for (const Entity t : turrets) {
        // Its power comes through the walls from the machine room: wreck that and it is dead.
        reg.emplace_or_replace<Rigged>(t, Rigged{side, source, 1.0f, true});
    }
    // The corners of the site are walls to somebody walking the halls: rooms and roofs are worked out by the caller's update.
}

void SiteSystem::tell(Site& site, const SiteAsk& ask, const SitePlan& plan, CellPos at, uint64_t seed) {
    const DefDatabase& defs = *sim_.defs_;
    const Rules r = rules();
    const auto place = [&](CellPos c) { return CellPos{at.x + c.x, at.y + c.y, 0}; };
    site.rect = CellRect{at.x, at.y, plan.width, plan.height, 0};
    site.entrance = place(plan.entrance);
    site.deep = place(plan.deep.front());
    for (const SiteRoom& room : plan.rooms) {
        site.rooms.push_back(SiteRoomInfo{room.role, CellRect{at.x + room.rect.minX, at.y + room.rect.minY, room.rect.sizeX, room.rect.sizeY, 0}});
    }
    for (const CellPos& c : plan.posts) {
        site.posts.push_back(place(c));
    }
    for (const SiteLootSpot& l : plan.loot) {
        if (!ask.bare) {
            site.loot.push_back(SiteLoot{l.table, place(l.cell)});
        }
    }
    for (size_t i = 0; i < ask.items.size(); ++i) {
        SiteItem item;
        item.id = ask.items[i].id;
        item.thing = ask.items[i].thing;
        item.count = std::max(1, ask.items[i].count);
        item.cell = place(plan.deep[i % plan.deep.size()]);
        site.items.push_back(std::move(item));
    }

    for (size_t i = 0; i < ask.captives.size(); ++i) {
        SiteCaptive captive;
        captive.who = ask.captives[i];
        captive.cell = place(plan.deep[(ask.items.size() + i) % plan.deep.size()]);
        site.captives.push_back(std::move(captive));
    }

    // The tale: one that fits the kind and whoever is here now, told from the way in to the deepest room.
    Rng rng(seed ^ 0x74616C65ULL);
    std::vector<const Def*> fits;
    for (const DefId id : defs.idsOfKind("SiteTales")) {
        const Def& t = defs.get(id);
        if (t.text("site") != site.kind) {
            continue;
        }
        bool right = t.count("guards") == 0;
        for (size_t i = 0; i < t.count("guards"); ++i) {
            right = right || t.textAt("guards", i) == site.guards;
        }
        if (right) {
            fits.push_back(&t);
        }
    }
    const size_t spots = plan.clues.size();
    if (!fits.empty()) {
        const Def& t = *fits[rng.below(static_cast<uint32_t>(fits.size()))];
        site.tale = t.defName();
        std::string names[2];
        const size_t pool = r.def->count("names");
        if (pool > 1) {
            const size_t a = rng.below(static_cast<uint32_t>(pool));
            const size_t b = (a + 1 + rng.below(static_cast<uint32_t>(pool - 1))) % pool;
            names[0] = r.def->textAt("names", a);
            names[1] = r.def->textAt("names", b);
        }
        const int first = static_cast<int>(r.def->numberAt("years", 0, 6318));
        const int last = static_cast<int>(r.def->numberAt("years", 1, 6600));
        const std::string year = std::to_string(first + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, last - first + 1)))));
        const size_t lines = t.count("clues");
        const size_t told = std::min(lines, spots);
        for (size_t i = 0; i < told; ++i) {
            const auto share = [&](size_t of) { return told == 1 ? of - 1 : i * (of - 1) / (told - 1); };
            SiteClue clue;
            clue.text = t.textAt("clues", share(lines));
            sitesReplace(clue.text, "{name}", names[0]);
            sitesReplace(clue.text, "{name2}", names[1]);
            sitesReplace(clue.text, "{year}", year);
            clue.cell = place(plan.clues[share(spots)]);
            site.clues.push_back(std::move(clue));
        }
    }
    // The quest's own lie beside them, in the same order: a free cell next to a spot, from the entrance inwards.
    const auto takenCell = [&](CellPos c) {
        return !sim_.map_.walkable(c) || sim_.map_.buildingAt(c) != kNoEntity ||
               std::any_of(site.clues.begin(), site.clues.end(), [&](const SiteClue& o) { return o.cell == c; }) ||
               std::any_of(site.items.begin(), site.items.end(), [&](const SiteItem& o) { return o.cell == c; });
    };
    const size_t main = static_cast<size_t>(std::count_if(ask.clues.begin(), ask.clues.end(), [](const SiteAsk::Clue& c) { return !c.extra; }));
    size_t mains = 0;
    size_t extras = 0;
    for (size_t i = 0; i < ask.clues.size(); ++i) {
        SiteClue clue;
        clue.id = ask.clues[i].id;
        clue.title = ask.clues[i].title;
        clue.text = ask.clues[i].text;
        CellPos from;
        if (ask.clues[i].extra) {
            from = place(plan.extra.empty() ? plan.clues[extras % spots] : plan.extra[extras % plan.extra.size()]);
            ++extras;
        } else {
            from = place(plan.clues[main == 1 ? spots - 1 : mains * (spots - 1) / (main - 1)]);
            ++mains;
        }
        clue.cell = from;
        std::vector<CellPos> queue{from};
        for (size_t k = 0; k < queue.size() && k < 400; ++k) {
            if (!takenCell(queue[k]) && !sim_.map_.isDoor(queue[k])) {
                clue.cell = queue[k];
                break;
            }
            for (int d = 0; d < 4; ++d) {
                const CellPos c{queue[k].x + kSitesDx[d], queue[k].y + kSitesDy[d], 0};
                if (sitesIn(site.rect, c) && sim_.map_.walkable(c) && !sim_.map_.isDoor(c) && std::find(queue.begin(), queue.end(), c) == queue.end()) {
                    queue.push_back(c);
                }
            }
        }
        site.clues.push_back(std::move(clue));
    }
    if (r.record.valid()) {
        for (const SiteClue& clue : site.clues) {
            if (const Entity made = sim_.things_->spawn(r.record, clue.cell); made != kNoEntity) {
                sim_.things_->registry().emplace_or_replace<Unowned>(made);
            }
        }
    }
}

// ---- Running it -------------------------------------------------------------------------------------------------------

void SiteSystem::say(const char* what, const Site& site, const std::string& id, CellPos cell) {
    Event e;
    const std::string name = what;
    e.type = name == "entered" ? EventType::SiteEntered : name == "clue" ? EventType::SiteClueRead : name == "item" ? EventType::SiteItemTaken : name == "claimed" ? EventType::SiteClaimed : name == "used" ? EventType::SiteThingUsed : name == "gate" ? EventType::SiteGateOpened : EventType::SiteCleared;
    const Def* kind = kindDef(*sim_.defs_, site.kind);
    e.def = kind != nullptr ? sim_.defs_->idOf(kind->kind(), site.kind) : DefId{};
    e.cell = cell;
    e.message = id.empty() ? site.key : site.key + "/" + id;
    sim_.events_.push_back(std::move(e));
}

void SiteSystem::letter(const std::string& text, CellPos cell, int kind) {
    Event e;
    e.type = EventType::Letter;
    e.def = rules().record;
    e.message = text;
    e.count = kind;
    e.cell = cell;
    sim_.events_.push_back(std::move(e));
}

void SiteSystem::stock(Site& site) {
    site.stocked = true;
    Map& map = sim_.map_;
    Things& things = *sim_.things_;
    entt::registry& reg = things.registry();
    // Nearest free cells first, through the room the spot is in (not through its doors), and only cells one can get to.
    const auto put = [&](DefId def, int count, CellPos from) {
        const int limit = std::max(1, static_cast<int>(sim_.defs_->get(def).integer("stackLimit", 1)));
        std::vector<CellPos> queue{from};
        Entity last = kNoEntity;
        for (size_t k = 0; k < queue.size() && count > 0; ++k) {
            const CellPos c = queue[k];
            if (things.itemsAt(c).empty() && map.buildingAt(c) == kNoEntity) {
                const int n = std::min(count, limit);
                const Entity item = things.spawn(def, c, n);
                if (item == kNoEntity) {
                    return last;
                }
                reg.emplace_or_replace<SiteStock>(item, SiteStock{c});
                reg.emplace_or_replace<Forbidden>(item);  // nobody runs off to fetch it by themselves
                last = item;
                count -= n;
            }
            for (int d = 0; d < 4; ++d) {
                const CellPos next{c.x + kSitesDx[d], c.y + kSitesDy[d], 0};
                if (map.walkable(next) && !map.isDoor(next) && sitesIn(site.rect, next) && std::find(queue.begin(), queue.end(), next) == queue.end()) {
                    queue.push_back(next);
                }
            }
        }
        return last;
    };
    for (SiteItem& item : site.items) {
        const DefId def = sim_.defs_->idOf("Things", item.thing);
        if (def.valid() && !item.taken && item.item == kNoEntity) {
            item.item = put(def, item.count, item.cell);
            if (item.item != kNoEntity) {
                item.cell = cellOf(reg.get<Position>(item.item));
            }
        }
    }
    const Def* kind = kindDef(*sim_.defs_, site.kind);
    for (size_t i = 0; i < site.loot.size() && (kind == nullptr || !kind->flag("bare")); ++i) {
        Rng rng(splitMix64(site.seed ^ 0x6C6F6F74ULL ^ (static_cast<uint64_t>(i) << 32)));
        for (const LootItem& item : sim_.loot_->roll(site.loot[i].table, 0.0f, rng)) {
            put(item.def, item.count, site.loot[i].cell);
        }
    }
    // Somebody has kept the fires in, or they never went out: lit when you first see them.
    for (const auto [e, fuel, pos] : reg.view<Fuel, const Position>().each()) {
        if (reg.all_of<Unowned>(e) && sitesIn(site.rect, cellOf(pos))) {
            fuel.amount = sim_.jobs_->fuel().specOf(e).capacity;
            fuel.autoRefuel = false;
        }
    }
    sim_.lights_->markDirty();
    if (kind != nullptr && !kind->text("found").empty()) {
        letter(kind->text("found"), site.entrance, static_cast<int>(LetterKind::NeutralEvent));
    }
}

// Who is there, bought with the threat points; the innermost posts first, then the way in.
void SiteSystem::man(Site& site) {
    site.manned = true;
    const Def* const where = kindDef(*sim_.defs_, site.kind);
    if (where != nullptr && !where->text("guardian").empty()) {  // whoever else there is, it is in the innermost post
        SiteGuard guard;
        guard.kind = where->text("guardian");
        guard.cell = site.posts.empty() ? site.deep : site.posts.back();
        guard.boss = true;
        site.guardList.push_back(std::move(guard));
    }
    if (site.guards == kSitesNobody || site.posts.empty()) {
        return;
    }
    const Rules r = rules();
    const DefDatabase& defs = *sim_.defs_;
    struct Choice {
        std::string name;
        float cost;
    };
    std::vector<Choice> choices;
    const bool insects = site.guards == "Chitinid";
    // A side with machines of its own (Factions `siteGuards`), and how worn they are.
    const Def* side = defs.find("Factions", site.guards);
    const bool ownMachines = side != nullptr && side->count("siteGuards.machines") > 0;
    int most = std::min(r.maxGuards, static_cast<int>(site.posts.size()));
    if (insects || site.guards == "Remnant" || ownMachines) {
        const bool placeMachines = where != nullptr && where->count("machines") > 0;  // the place's own choice of them
        const Def& from = placeMachines ? *where : ownMachines ? *side : *r.def;
        const char* list = placeMachines ? "machines" : ownMachines ? "siteGuards.machines" : insects ? "insects" : "machines";
        // A half-broken one is worth half.
        const float worth = ownMachines && side->count("siteGuards.health") > 1
                                ? static_cast<float>(side->numberAt("siteGuards.health", 0) + side->numberAt("siteGuards.health", 1)) * 0.5f
                                : 1.0f;
        for (size_t i = 0; i < from.count(list); ++i) {
            const Def* d = defs.find("Things", from.textAt(list, i));
            if (d != nullptr) {
                choices.push_back(Choice{d->defName(), std::max(20.0f, static_cast<float>(d->number("race.combatPower", 60.0)) * worth)});
            }
        }
        if (ownMachines) {
            most = std::min(most, std::max(1, static_cast<int>(side->number("siteGuards.most", most))));
        }
    } else {
        // The place's own garrison if its kind names one, else whoever that side sends to such places.
        const Def* place = kindDef(defs, site.kind);
        const bool own = place != nullptr && place->count("garrison") > 0;
        const Def& from = own ? *place : *r.def;
        const std::string list = own ? "garrison" : "people." + site.guards;
        for (size_t i = 0; i < from.count(list.c_str()); ++i) {
            const Def* d = defs.find("PawnKinds", from.textAt(list.c_str(), i));
            if (d != nullptr) {
                choices.push_back(Choice{d->defName(), std::max(20.0f, static_cast<float>(d->number("combatPower", 50.0)) * readTroops(side, d).cost)});
            }
        }
    }
    if (choices.empty()) {
        return;
    }
    if (site.points <= 0.0f) {
        // One a quest asked for is a quest; the others are finds along the way.
        site.points = site.key.empty() ? std::clamp(sim_.raids_->threatPoints() * r.pointsFactor, r.minPoints, r.maxPoints)
                                       : std::min(sim_.raids_->questPoints(), r.maxPoints);
        site.points *= where != nullptr ? static_cast<float>(where->number("pointsFactor", 1.0)) : 1.0f;
    }
    float left = site.points;
    Rng rng(site.seed ^ 0x6D616EULL);
    const size_t before = site.guardList.size();  // the guardian isn't bought
    most = std::min(most, static_cast<int>(site.posts.size() - before));
    while (static_cast<int>(site.guardList.size() - before) < most) {
        std::vector<const Choice*> can;
        const Choice* cheapest = &choices.front();
        const Choice* dearest = nullptr;
        for (const Choice& c : choices) {
            cheapest = c.cost < cheapest->cost ? &c : cheapest;
            if (c.cost <= left) {
                can.push_back(&c);
                dearest = dearest == nullptr || c.cost > dearest->cost ? &c : dearest;
            }
        }
        // There is only room for so many: where the points would be left over, better ones come instead of more.
        const float each = left / static_cast<float>(most - static_cast<int>(site.guardList.size() - before));
        if (dearest != nullptr) {
            std::erase_if(can, [&](const Choice* c) { return c->cost < each && c->cost < dearest->cost; });
        }
        if (can.empty() && site.guardList.size() > before) {
            break;
        }
        const Choice& c = can.empty() ? *cheapest : *can[rng.below(static_cast<uint32_t>(can.size()))];
        left -= c.cost;
        const size_t k = site.guardList.size() - before;
        SiteGuard guard;
        guard.kind = c.name;
        guard.cell = k % 3 == 2 ? site.posts[k / 3] : site.posts[site.posts.size() - 1 - before - (k - k / 3)];
        site.guardList.push_back(std::move(guard));
    }
}

Entity SiteSystem::makeGuard(const Site& site, const SiteGuard& guard, uint64_t seed) {
    const DefDatabase& defs = *sim_.defs_;
    Things& things = *sim_.things_;
    entt::registry& reg = things.registry();
    const Def* person = defs.find("PawnKinds", guard.kind);
    const std::string race = person != nullptr ? person->text("race", "Human") : guard.kind;
    const Entity pawn = things.spawn(race, guard.cell);
    if (pawn == kNoEntity || !reg.all_of<Mover, Posture>(pawn)) {
        things.destroy(pawn);
        return kNoEntity;
    }
    if (reg.all_of<Animal>(pawn)) {
        return pawn;  // an insect: the monsters' own rules send it after whoever comes near
    }
    const auto carry = [&](const std::string& name, const std::string& stuffName) {
        const Entity item = name.empty() ? kNoEntity : things.spawn(name, guard.cell);
        if (item == kNoEntity) {
            return;
        }
        const DefId stuff = stuffName.empty() ? DefId{} : defs.idOf("Things", stuffName);
        if (stuff.valid()) {
            reg.emplace_or_replace<MadeOf>(item, MadeOf{stuff});
            const int hp = sim_.combat_->apparelStats().maxHitPoints(reg.get<Thing>(item).def, stuff);
            reg.emplace_or_replace<HitPoints>(item, HitPoints{hp, hp});
        }
        if (!sim_.combat_->equip(pawn, item)) {
            things.destroy(item);
        }
    };
    Rng rng(seed);
    if (person != nullptr) {
        Colonist who;
        std::string ignored;
        ColonistGenOptions options;
        options.category = "Raider";
        options.traitPoints = sim_.scenarioTraitPoints();
        const std::string lineage = person->text("lineage", "Baseline");
        options.women = womenOnlyLineage(defs, lineage);
        if (!generateColonist(defs, seed, false, who, ignored, options)) {
            things.destroy(pawn);
            return kNoEntity;
        }
        const TroopSpec troops = readTroops(defs.find("Factions", site.guards), person);
        if (troops.any()) {
            trainTroop(defs, troops, seed, who);  // as good as that side's raiders (factions.md)
        }
        sim_.giveLooks(pawn, seed, who.female, lineage);
        reg.emplace<Colonist>(pawn, std::move(who));
        reg.emplace_or_replace<Faction>(pawn, Faction{sim_.raids_->factionId(site.guards)});
        if (const size_t n = person->count("weapons"); n > 0) {
            carry(person->textAt("weapons", rng.below(static_cast<uint32_t>(n))), std::string());
        }
        for (size_t i = 0; i < person->count("apparel"); ++i) {
            const std::string at = "apparel." + std::to_string(i);
            if (static_cast<double>(rng.unit()) < person->number((at + ".chance").c_str(), 1.0)) {
                carry(person->text((at + ".thing").c_str()), person->text((at + ".stuff").c_str()));
            }
        }
        if (troops.any()) {
            outfitTroop(things, *sim_.health_, defs, troops, seed, pawn);
        }
    } else {
        reg.emplace_or_replace<Faction>(pawn, Faction{sim_.raids_->factionId(site.guards)});
        carry(machineWeapon(defs.get(reg.get<Thing>(pawn).def), pawn), std::string());
        if (const Def* side = defs.find("Factions", site.guards); side != nullptr && side->count("siteGuards.health") > 1) {
            const float low = static_cast<float>(side->numberAt("siteGuards.health", 0));
            const float high = static_cast<float>(side->numberAt("siteGuards.health", 1));
            sitesWear(*sim_.health_, reg.get<Health>(pawn), pawn, defs.idOf("Hediffs", "ArtificialDamage"), low + (high - low) * rng.unit(), rng);
        }
    }
    // At its post and at ease until it sees or hears something (stealth.md), like a settlement's guard.
    Fighter& f = sim_.fighters_->enlist(pawn, "defending");
    f.mode = FightMode::Fight;
    f.advances = true;
    f.hasGoal = true;
    f.goal = guard.cell;
    f.anchor = guard.cell;
    f.alert = Alert::Unaware;
    reg.emplace_or_replace<SitePost>(pawn);
    sim_.fighters_->replan(pawn);
    return pawn;
}

Entity SiteSystem::postGuard(const std::string& faction, const std::string& kind, CellPos cell, uint64_t seed, bool atEase) {
    Site nowhere;
    nowhere.guards = faction;
    SiteGuard guard;
    guard.kind = kind;
    guard.cell = cell;
    const Entity pawn = makeGuard(nowhere, guard, seed);
    entt::registry& reg = sim_.things_->registry();
    if (pawn != kNoEntity && !atEase && reg.all_of<Fighter>(pawn)) {
        reg.remove<SitePost>(pawn);
        reg.get<Fighter>(pawn).alert = Alert::Alerted;
    }
    return pawn;
}

void SiteSystem::wake(Site& site) {
    site.awake = true;
    if (!site.stocked) {
        stock(site);
    }
    if (!site.manned) {
        man(site);
    }
    for (size_t i = 0; i < site.guardList.size(); ++i) {
        SiteGuard& g = site.guardList[i];
        if (g.gone || g.pawn != kNoEntity) {
            continue;
        }
        g.pawn = makeGuard(site, g, splitMix64(site.seed ^ 0x7065727321ULL ^ (static_cast<uint64_t>(i) << 40)));
        g.gone = g.pawn == kNoEntity;
        if (Colonist* who = i == 0 && !g.gone && !site.leader.empty() ? sim_.things_->registry().try_get<Colonist>(g.pawn) : nullptr) {
            who->nickName = site.leader;
        }
    }
    wakeCaptives(site);
}

// Somebody held there sits in the deepest room, nobody's enemy, until one of the player's people comes for them.
void SiteSystem::wakeCaptives(Site& site) {
    entt::registry& reg = sim_.things_->registry();
    for (SiteCaptive& c : site.captives) {
        if (c.freed || c.dead || c.pawn != kNoEntity) {
            continue;
        }
        c.pawn = sim_.makeQuestGuest(c.cell, c.who);
        if (c.pawn == kNoEntity) {
            continue;  // tried again when somebody comes back
        }
        std::string ignored;
        const uint32_t side = site.captiveSide.empty() ? 0 : sim_.raids_->factionId(site.captiveSide);
        reg.remove<WorkSettings>(c.pawn);
        sim_.fighters_->setFaction(c.pawn, side == 0 ? kWildFaction : side, ignored);
        reg.emplace_or_replace<Visitor>(c.pawn);
        Fighter& f = sim_.fighters_->enlist(c.pawn, "held");
        f.mode = FightMode::Flee;
        f.advances = false;
        f.hasGoal = true;
        f.goal = c.cell;
        sim_.fighters_->replan(c.pawn);
    }
}

void SiteSystem::watchCaptives(Site& site, bool near) {
    entt::registry& reg = sim_.things_->registry();
    for (SiteCaptive& c : site.captives) {
        if (c.freed || c.dead || c.pawn == kNoEntity) {
            continue;
        }
        const Health* h = reg.valid(c.pawn) ? reg.try_get<Health>(c.pawn) : nullptr;
        const Position* at = h != nullptr ? reg.try_get<Position>(c.pawn) : nullptr;
        if (h == nullptr || h->dead) {
            c.dead = true;
            c.pawn = kNoEntity;
            continue;
        }
        if (at == nullptr || !near) {
            continue;
        }
        bool reached = false;
        for (const auto [e, who, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)who;
            const float dx = at->x - pos.x;
            const float dy = at->y - pos.y;
            if (e == c.pawn || pos.level != at->level || std::hypot(dx, dy) > rules().read || sim_.fighters_->factionOf(e) != kPlayerFaction ||
                sim_.health_->incapacitated(e)) {
                continue;
            }
            reached = reached || sim_.map_.walkable(CellPos{static_cast<int>(std::floor(pos.x + dx * 0.5f)), static_cast<int>(std::floor(pos.y + dy * 0.5f)), pos.level});
        }
        if (!reached) {
            continue;
        }
        std::string ignored;
        const Colonist* who = reg.try_get<Colonist>(c.pawn);
        reg.remove<Visitor>(c.pawn);
        sim_.fighters_->setFaction(c.pawn, kPlayerFaction, ignored);
        reg.emplace_or_replace<WorkSettings>(c.pawn, sim_.jobs_->defaultWorkSettings(who != nullptr ? who->disabledWorkTags : std::vector<std::string>{}));
        c.freed = true;
        c.pawn = kNoEntity;
    }
}

// Off the map with everything it carries, as if it had never been there.
void SiteSystem::putAway(Entity pawn) {
    if (const Gear* gear = sim_.things_->registry().try_get<Gear>(pawn)) {
        std::vector<Entity> carried = gear->apparel;
        carried.insert(carried.end(), gear->stowed.begin(), gear->stowed.end());
        carried.insert(carried.end(), gear->inventory.begin(), gear->inventory.end());
        carried.push_back(gear->weapon);
        for (const Entity item : carried) {
            sim_.things_->destroy(item);
        }
    }
    sim_.jobs_->forget(pawn);
    sim_.raids_->forget(pawn);
    sim_.fighters_->forget(pawn);
    sim_.things_->destroy(pawn);
}

// Everybody has left: guards who are well and at ease are put away until somebody comes back.
void SiteSystem::sleep(Site& site) {
    entt::registry& reg = sim_.things_->registry();
    for (const SiteGuard& g : site.guardList) {
        if (g.pawn == kNoEntity || sim_.health_->incapacitated(g.pawn)) {
            continue;
        }
        const Fighter* f = reg.try_get<Fighter>(g.pawn);
        const Animal* a = reg.try_get<Animal>(g.pawn);
        const Position* p = reg.try_get<Position>(g.pawn);
        if ((f != nullptr && f->alert != Alert::Unaware && !sim_.settings_.world.visit) || (a != nullptr && a->temper != AnimalTemper::Calm) || p == nullptr ||
            sitesGap(site.rect, p->x, p->y) > 5.0f) {
            return;
        }
    }
    site.awake = false;
    for (SiteGuard& g : site.guardList) {
        if (g.pawn == kNoEntity || sim_.health_->incapacitated(g.pawn)) {
            continue;
        }
        putAway(g.pawn);
        g.pawn = kNoEntity;
    }
    for (SiteCaptive& c : site.captives) {
        if (c.pawn != kNoEntity && reg.valid(c.pawn) && !c.freed && !c.dead) {
            putAway(c.pawn);
            c.pawn = kNoEntity;
        }
    }
}

void SiteSystem::watchItems(Site& site) {
    entt::registry& reg = sim_.things_->registry();
    for (SiteItem& item : site.items) {
        if (item.taken || item.item == kNoEntity) {
            continue;
        }
        const Position* pos = reg.valid(item.item) ? reg.try_get<Position>(item.item) : nullptr;
        if (pos != nullptr && cellOf(*pos) == item.cell) {
            continue;
        }
        bool taken = reg.valid(item.item);  // carried, worn, or lying somewhere else
        for (const auto [e, who, at] : reg.view<const Colonist, const Position>().each()) {
            (void)who;
            taken = taken || (sim_.fighters_->factionOf(e) == kPlayerFaction &&
                              std::hypot(at.x - static_cast<float>(item.cell.x) - 0.5f, at.y - static_cast<float>(item.cell.y) - 0.5f) < 3.5f);
        }
        if (taken) {
            item.taken = true;
            item.item = kNoEntity;
            say("item", site, item.id, item.cell);
            continue;
        }
        // Burnt or blown up with nobody by: what a quest needs can't be lost, so it turns up in the ashes.
        const DefId def = sim_.defs_->idOf("Things", item.thing);
        item.item = def.valid() ? sim_.things_->spawn(def, item.cell, item.count) : kNoEntity;
        if (item.item != kNoEntity) {
            reg.emplace_or_replace<SiteStock>(item.item, SiteStock{item.cell});
            reg.emplace_or_replace<Forbidden>(item.item);
        }
    }
}

// ---- Things to use ------------------------------------------------------------------------------------------------------

void SiteSystem::standUse(SiteUse& use) {
    const Def* what = sim_.defs_->find("Things", use.thing);
    const std::string after = what != nullptr && use.used ? what->text("use.becomes") : std::string();
    const DefId def = sim_.defs_->idOf("Things", after.empty() ? use.thing : after);
    use.entity = def.valid() ? sim_.things_->spawn(def, use.cell, 1, use.rot) : kNoEntity;
    if (use.entity != kNoEntity) {
        sim_.things_->registry().emplace_or_replace<Unowned>(use.entity);
    }
}

void SiteSystem::watchUses(Site& site) {
    for (SiteUse& use : site.uses) {
        if (!use.used && !sim_.things_->spawned(use.entity)) {
            standUse(use);  // blown up or dug out: what a quest needs can't be lost
        }
        // What is left of it stands there a little later: the scene that shows it being used starts from the thing itself.
        constexpr int64_t kSitesBecomeSeconds = 90;
        if (use.used && use.usedAt >= 0 && sim_.time_.seconds >= use.usedAt + kSitesBecomeSeconds) {
            use.usedAt = -1;
            const Def* what = sim_.defs_->find("Things", use.thing);
            if (what != nullptr && what->has("use.becomes")) {
                if (sim_.things_->spawned(use.entity)) {
                    sim_.things_->destroy(use.entity);
                }
                standUse(use);
            }
        }
    }
}

void SiteSystem::watchGates(Site& site) {
    for (SiteGate& gate : site.gates) {
        if (gate.open) {
            continue;
        }
        bool open = !gate.keys.empty() || gate.guardian;
        for (const std::string& key : gate.keys) {
            open = open && std::any_of(state_.sites.begin(), state_.sites.end(), [&](const Site& s) {
                       return std::any_of(s.uses.begin(), s.uses.end(), [&](const SiteUse& u) { return u.id == key && u.used; });
                   });
        }
        if (gate.guardian) {
            open = open && std::any_of(state_.sites.begin(), state_.sites.end(), [&](const Site& s) {
                       return std::any_of(s.guardList.begin(), s.guardList.end(), [&](const SiteGuard& g) { return g.boss && g.gone; });
                   });
        }
        if (open) {
            gate.open = true;
            if (sim_.things_->spawned(gate.entity)) {
                sim_.things_->destroy(gate.entity);
            }
            gate.entity = kNoEntity;
            say("gate", site, gate.id, gate.cell);
            const Def* what = sim_.defs_->find("Things", gate.thing);
            if (what != nullptr && what->has("gate.opened")) {
                letter(what->text("gate.opened"), gate.cell, static_cast<int>(LetterKind::NeutralEvent));
            }
        } else if (!sim_.things_->spawned(gate.entity)) {
            const DefId def = sim_.defs_->idOf("Things", gate.thing);
            gate.entity = def.valid() ? sim_.things_->spawn(def, gate.cell, 1, gate.rot) : kNoEntity;
            if (gate.entity != kNoEntity) {
                sim_.things_->registry().emplace_or_replace<Unowned>(gate.entity);
            }
        }
    }
}

void SiteSystem::addUse(Site& site, const SiteAsk::Use& wanted) {
    if (std::any_of(site.uses.begin(), site.uses.end(), [&](const SiteUse& u) { return u.id == wanted.id; })) {
        return;
    }
    const Def* what = sim_.defs_->find("Things", wanted.thing);
    if (what == nullptr) {
        return;
    }
    const Map& map = sim_.map_;
    const int w = std::max(1, static_cast<int>(what->numberAt("size", 0, 1.0)));
    const int h = std::max(1, static_cast<int>(what->numberAt("size", 1, 1.0)));
    const auto open = [&](CellPos c) { return map.inBounds(c) && map.walkable(c) && map.buildingAt(c) == kNoEntity && !map.isDoor(c); };
    // Anywhere in its rooms, the innermost first, with a row free all round so nothing is shut off; else without that row.
    for (const int ring : {1, 0}) {
        for (size_t i = site.rooms.size(); i > 0; --i) {
            const CellRect& r = site.rooms[i - 1].rect;
            for (int y = r.minY; y + h <= r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x + w <= r.minX + r.sizeX; ++x) {
                    bool fits = true;
                    for (int cy = y - ring; cy < y + h + ring && fits; ++cy) {
                        for (int cx = x - ring; cx < x + w + ring && fits; ++cx) {
                            fits = open(CellPos{cx, cy, 0});
                        }
                    }
                    if (!fits) {
                        continue;
                    }
                    SiteUse use{wanted.id, wanted.thing, CellPos{x, y, 0}, Rot4::South, kNoEntity, false};
                    standUse(use);
                    if (use.entity != kNoEntity) {
                        site.uses.push_back(std::move(use));
                        return;
                    }
                }
            }
        }
    }
}

bool SiteSystem::usable(Entity pawn, Entity thing, std::string& label, std::string& error) const {
    for (const Site& site : state_.sites) {
        for (const SiteUse& use : site.uses) {
            if (use.entity != thing || thing == kNoEntity) {
                continue;
            }
            const Def* what = sim_.defs_->find("Things", use.thing);
            label = what != nullptr ? what->text("use.label", "use the " + what->label()) : std::string("use it");
            std::string id = use.id;
            if (use.used && !use.again && what != nullptr && what->has("use.again.id")) {  // something else it is good for afterwards
                id = what->text("use.again.id");
                label = what->text("use.again.label", label);
            } else if (use.used && (what == nullptr || !what->has("use.passage"))) {
                error = what != nullptr ? what->text("use.after", "there is nothing more it can do") : std::string();
                return true;
            }
            error = useGate_ ? useGate_(site.key, id) : std::string();
            const Colonist* who = sim_.things_->registry().try_get<Colonist>(pawn);
            if (error.empty() && (who == nullptr || !who->protagonist)) {
                error = what != nullptr ? what->text("use.notYou", "this one is for you to do yourself") : std::string();
            }
            return true;
        }
    }
    return false;
}

bool SiteSystem::use(Entity pawn, Entity thing, std::string& error) {
    std::string label;
    if (!usable(pawn, thing, label, error)) {
        error = "there is nothing to use there";
        return false;
    }
    if (!error.empty()) {
        return false;
    }
    entt::registry& reg = sim_.things_->registry();
    for (Site& site : state_.sites) {
        for (SiteUse& use : site.uses) {
            if (use.entity != thing) {
                continue;
            }
            const bool first = !use.used;
            const Def* named = sim_.defs_->find("Things", use.thing);
            const bool second = !first && !use.again && named != nullptr && named->has("use.again.id");
            use.again = use.again || second;
            use.used = true;
            use.usedAt = sim_.time_.seconds;
            if (const Def* what = sim_.defs_->find("Things", use.thing); what != nullptr && what->has("use.passage")) {
                passage_ = Passage{pawn, what->text("use.passage")};
                if (!first) {
                    return true;  // the way in and out of somewhere: used as often as one likes, told of once
                }
            }
            // Before the middle of its front, an arm's length away, so that whatever is shown of it starts from the same place.
            const Footprint* foot = reg.try_get<Footprint>(thing);
            Position* at = reg.try_get<Position>(pawn);
            if (foot != nullptr && at != nullptr) {
                const CellRect r = foot->rect();
                const int d = static_cast<int>(use.rot);
                const float x = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f + static_cast<float>(kSitesDx[d]) * (static_cast<float>(r.sizeX) * 0.5f + 0.5f);
                const float y = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f + static_cast<float>(kSitesDy[d]) * (static_cast<float>(r.sizeY) * 0.5f + 0.5f);
                const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), r.level};
                if (sim_.map_.inBounds(c) && sim_.map_.walkable(c)) {
                    at->x = x;
                    at->y = y;
                }
                if (Posture* posture = reg.try_get<Posture>(pawn); posture != nullptr) {  // looking at it
                    posture->facingX = static_cast<float>(-kSitesDx[d]);
                    posture->facingY = static_cast<float>(-kSitesDy[d]);
                }
            }
            say("used", site, second ? named->text("use.again.id") : use.id, use.cell);
            sim_.events_.back().thing = thing;
            sim_.events_.back().target = pawn;
            return true;
        }
    }
    return false;
}

void SiteSystem::spotTraps(const Site& site) {
    // Defense.cpp lets nobody of a side that knows a trap spring it; here the player's people get to know them.
    const Rules r = rules();
    entt::registry& reg = sim_.things_->registry();
    std::vector<std::pair<Entity, CellPos>> hidden;
    for (const auto [e, rig, trap, pos] : reg.view<const Rigged, const Trap, const Position>().each()) {
        if (!rig.spotted && !trap.sprung && sitesIn(site.rect, cellOf(pos))) {
            hidden.emplace_back(e, cellOf(pos));
        }
    }
    if (hidden.empty()) {
        return;
    }
    std::sort(hidden.begin(), hidden.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Entity> people;
    for (const auto [e, who, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)who;
        (void)pos;
        if (sim_.fighters_->factionOf(e) == kPlayerFaction && !sim_.health_->incapacitated(e)) {
            people.push_back(e);
        }
    }
    std::sort(people.begin(), people.end());
    for (const auto& [trap, cell] : hidden) {
        for (const Entity e : people) {
            const Position& p = reg.get<Position>(e);
            const float d = std::hypot(p.x - static_cast<float>(cell.x) - 0.5f, p.y - static_cast<float>(cell.y) - 0.5f);
            if (p.level != 0 || d > r.spot) {
                continue;
            }
            Rng rng(site.seed ^ static_cast<uint64_t>(sim_.time_.steps) ^ (static_cast<uint64_t>(entt::to_integral(trap)) << 32) ^
                    (static_cast<uint64_t>(entt::to_integral(e)) << 12));
            if (rng.unit() < r.spotChance &&
                sim_.map_.cover().lineOfSight(Viewpoint{p.x, p.y, p.level, Stance::Standing}, Viewpoint::at(cell, Stance::Prone))) {
                reg.get<Rigged>(trap).spotted = true;
                break;
            }
        }
    }
}

void SiteSystem::step() {
    if (state_.sites.empty() || sim_.time_.steps % kSitesEvery != 0) {
        return;
    }
    const Rules r = rules();
    entt::registry& reg = sim_.things_->registry();
    // Things that were moved are the colony's (or a thief's) now.
    std::vector<Entity> moved;
    for (const auto [e, stock] : reg.view<const SiteStock>().each()) {
        const Position* pos = reg.try_get<Position>(e);
        if (pos == nullptr || cellOf(*pos) != stock.at) {
            moved.push_back(e);
        }
    }
    for (const Entity e : moved) {
        reg.remove<SiteStock>(e);
    }
    struct Person {
        float x, y;
        CellPos cell;
    };
    std::vector<Person> people;
    for (const auto [e, who, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)who;
        if (sim_.fighters_->factionOf(e) == kPlayerFaction && !reg.all_of<Prisoner>(e) && !sim_.health_->incapacitated(e)) {
            people.push_back(Person{pos.x, pos.y, cellOf(pos)});
        }
    }
    for (Site& site : state_.sites) {
        float nearest = 1.0e9f;
        for (const Person& p : people) {
            nearest = std::min(nearest, sitesGap(site.rect, p.x, p.y));
        }
        if (site.nearM > 0.0f || !site.behind.empty()) {  // part of a place that wakes as one gets to it
            nearest = 1.0e9f;
            for (const Person& p : people) {
                for (const SiteRoomInfo& room : site.rooms) {
                    nearest = std::min(nearest, sitesGap(room.rect, p.x, p.y));
                }
            }
            if (!gateOpen(site.behind)) {
                nearest = 1.0e9f;
            } else if (site.nearM > 0.0f && nearest <= r.activate) {
                nearest = site.awake || nearest <= site.nearM ? std::min(nearest, r.activate) : r.deactivate;
            }
        }
        // While the colony is under attack a place keeps quiet, unless somebody walks right in.
        if (!site.awake && nearest <= r.activate && (nearest <= 1.0f || !sim_.placesWait())) {
            wake(site);
        } else if (site.awake && nearest > r.deactivate) {
            sleep(site);
        }
        if (site.stocked) {
            watchItems(site);
        }
        watchUses(site);
        watchGates(site);
        if (site.returnAt > 0 && nearest <= r.activate && sim_.time_.seconds >= site.returnAt && !sim_.placesWait()) {
            site.returnAt = 0;  // whoever held it wants it back, but not on top of another attack
            std::string ignored;
            sim_.raids_->startRaid(site.guards, std::clamp(site.points, r.minPoints, r.maxPoints), -1, ignored);
        }
        if (!site.awake) {
            continue;
        }
        watchCaptives(site, nearest <= r.spot);
        if (nearest <= r.spot && sim_.time_.steps % (3 * kSitesEvery) == 0) {
            spotTraps(site);
        }
        bool standing = false;
        for (SiteGuard& g : site.guardList) {
            const Health* h = g.pawn != kNoEntity && reg.valid(g.pawn) ? reg.try_get<Health>(g.pawn) : nullptr;
            if (!g.gone && (g.pawn == kNoEntity || !reg.valid(g.pawn) || (h != nullptr && h->dead) || reg.all_of<Prisoner>(g.pawn))) {
                g.gone = true;
                g.pawn = kNoEntity;
            }
            standing = standing || (!g.gone && !sim_.health_->incapacitated(g.pawn));
        }
        for (const Person& p : people) {
            if (p.cell.level != 0 || !sitesIn(site.rect, p.cell)) {
                continue;
            }
            if (!site.entered && std::any_of(site.rooms.begin(), site.rooms.end(), [&](const SiteRoomInfo& room) { return sitesIn(room.rect, p.cell); })) {
                site.entered = true;
                say("entered", site, std::string(), p.cell);
            }
            site.reached = site.reached || sitesIn(site.rooms.back().rect, p.cell);
            for (SiteClue& clue : site.clues) {
                const float dx = static_cast<float>(clue.cell.x) + 0.5f - p.x;
                const float dy = static_cast<float>(clue.cell.y) + 0.5f - p.y;
                if (clue.read || std::hypot(dx, dy) > r.read) {
                    continue;
                }
                const CellPos half{static_cast<int>(std::floor(p.x + dx * 0.5f)), static_cast<int>(std::floor(p.y + dy * 0.5f)), 0};
                if (!sim_.map_.walkable(half)) {
                    continue;  // on the other side of a wall
                }
                clue.read = true;
                say("clue", site, clue.id, clue.cell);
                letter(clue.title.empty() ? clue.text : clue.title + ". " + clue.text, clue.cell, static_cast<int>(LetterKind::NeutralEvent));
            }
        }
        if (!site.cleared && site.reached && !standing) {
            site.cleared = true;
            say("cleared", site, std::string(), site.deep);
        }
    }
}

// ---- Making it the colony's --------------------------------------------------------------------------------------------

std::string SiteSystem::whyNotClaim(const Site& site) {
    return site.claimed ? "it is the colony's already" : !site.cleared ? "reach its deepest room and leave no guard standing first" : std::string();
}

bool SiteSystem::claim(CellPos cell, std::string& error) {
    const auto it = std::find_if(state_.sites.begin(), state_.sites.end(), [&](const Site& s) { return sitesIn(s.rect, cell); });
    if (it == state_.sites.end()) {
        error = "there is no place to claim there";
        return false;
    }
    Site& site = *it;
    const Def* what = kindDef(*sim_.defs_, site.kind);
    error = what != nullptr && what->flag("noClaim") ? "that is not a place to settle in" : whyNotClaim(site);
    if (!error.empty()) {
        return false;
    }
    site.claimed = true;
    const Rules r = rules();
    entt::registry& reg = sim_.things_->registry();
    std::vector<Entity> theirs;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        const bool kept = std::any_of(site.uses.begin(), site.uses.end(), [entity = e](const SiteUse& u) { return u.entity == entity; });
        if (thing.def != r.record && !kept && sitesIn(site.rect, cellOf(pos)) && reg.any_of<Unowned, SiteStock, Rigged>(e)) {
            theirs.push_back(e);
        }
    }
    std::sort(theirs.begin(), theirs.end());
    for (const Entity e : theirs) {
        if (reg.all_of<SiteStock>(e)) {
            reg.remove<Forbidden>(e);
        }
        if (reg.all_of<Rigged>(e)) {
            if (Trap* trap = reg.try_get<Trap>(e)) {
                trap->known.clear();  // the colony's own, which nobody else knows of
            }
        }
        if (Fuel* fuel = reg.try_get<Fuel>(e)) {
            fuel->autoRefuel = true;
        }
        reg.remove<Unowned, SiteStock, Rigged>(e);
    }
    // Part of the home area, so it is cleaned, repaired and its fires put out; whether that area grows by itself stays as it was.
    const bool grows = sim_.fire_->autoHome();
    sim_.fire_->setHome(site.rect, true);
    sim_.fire_->setAutoHome(grows);
    // People who held it may come back for it; machines and insects don't.
    if (r.def != nullptr && r.def->count(("people." + site.guards).c_str()) > 0) {
        Rng rng(site.seed ^ 0x636C61696DULL);
        if (static_cast<double>(rng.unit()) < r.def->number("returnChance", 0.5)) {
            const double from = r.def->numberAt("returnDays", 0, 2.0);
            const double to = std::max(from, r.def->numberAt("returnDays", 1, 5.0));
            site.returnAt = sim_.time_.seconds + static_cast<int64_t>((from + (to - from) * static_cast<double>(rng.unit())) * static_cast<double>(kSecondsPerDay));
        }
    }
    say("claimed", site, std::string(), site.deep);
    return true;
}

bool SiteSystem::changeGuards(Site& site, float factor) {
    if (site.manned || site.entered) {
        return false;
    }
    if (factor <= 0.0f) {
        site.guards = kSitesNobody;
    } else {
        site.points *= factor;
    }
    return true;
}

void SiteSystem::dropCaptives(const std::string& key) {
    for (Site& site : state_.sites) {
        if (site.key != key) {
            continue;
        }
        for (const SiteCaptive& c : site.captives) {
            if (!c.freed && !c.dead && c.pawn != kNoEntity && sim_.things_->registry().valid(c.pawn)) {
                putAway(c.pawn);
            }
        }
        std::erase_if(site.captives, [](const SiteCaptive& c) { return !c.freed && !c.dead; });
    }
}

bool SiteSystem::restoreGround(const SiteState& state, std::string& error) {
    Map& map = sim_.map_;
    for (const SiteGround& g : state.ground) {
        const Terrain t = static_cast<Terrain>(g.terrain);
        if (!map.inBounds(g.cell) || g.cell.level != 0 || (t != Terrain::Soil && t != Terrain::RoughStone)) {
            error = "the save file has a place to explore on ground that can't be";
            return false;
        }
        map.setTerrain(g.cell, t);
    }
    return true;
}

bool SiteSystem::restore(SiteState state, std::string& error) {
    const Map& map = sim_.map_;
    for (const Site& s : state.sites) {
        if (kindDef(*sim_.defs_, s.kind) == nullptr || s.rooms.empty()) {
            error = "the save file has a place to explore of an unknown kind";
            return false;
        }
        if (!map.inBounds(CellPos{s.rect.minX, s.rect.minY, 0}) || !map.inBounds(CellPos{s.rect.minX + s.rect.sizeX - 1, s.rect.minY + s.rect.sizeY - 1, 0})) {
            error = "the save file has a place to explore off the map";
            return false;
        }
    }
    state_ = std::move(state);
    return true;
}

void SiteSystem::hashState(StateHasher& h) const {
    if (state_.empty()) {
        return;  // a game without them hashes as it did before there were any
    }
    const auto text = [&](const std::string& s) { h.add(s.data(), s.size()); };
    for (const Site& s : state_.sites) {
        text(s.key);
        text(s.kind);
        text(s.tale);
        text(s.guards);
        h.add(s.seed);
        h.add(s.rect.minX);
        h.add(s.rect.minY);
        h.add(s.points);
        for (const bool b : {s.stocked, s.awake, s.manned, s.entered, s.reached, s.cleared}) {
            h.add(b);
        }
        if (s.claimed) {
            h.add(s.returnAt);
        }
        for (const SiteCaptive& c : s.captives) {
            h.add(c.who.seed);
            h.add(entt::to_integral(c.pawn));
            h.add(c.freed);
            h.add(c.dead);
        }
        for (const SiteGuard& g : s.guardList) {
            text(g.kind);
            h.add(entt::to_integral(g.pawn));
            h.add(g.gone);
        }
        for (const SiteItem& i : s.items) {
            text(i.id);
            h.add(entt::to_integral(i.item));
            h.add(i.taken);
        }
        for (const SiteClue& c : s.clues) {
            text(c.id);
            h.add(c.read);
        }
        for (const SiteUse& u : s.uses) {
            text(u.id);
            h.add(entt::to_integral(u.entity));
            h.add(u.used);
            if (u.again) {
                h.add(u.again);
            }
        }
        for (const SiteGate& g : s.gates) {
            text(g.id);
            h.add(entt::to_integral(g.entity));
            h.add(g.open);
        }
    }
    for (const SitePromise& p : state_.asked) {
        text(p.ask.key);
        h.add(p.tile);
        h.add(p.built);
    }
}

// ---- What quests ask for ------------------------------------------------------------------------------------------------

bool Sim::askSite(const SiteAsk& ask, std::string& error) {
    if (settings_.world.visit) {
        error = "places are asked for on the colony's own map";
        return false;
    }
    if (ask.key.empty()) {
        error = "a place to explore needs a key";
        return false;
    }
    std::vector<SitePromise>& asked = sites_->stateForAsks().asked;
    for (SitePromise& p : asked) {
        if (p.ask.key == ask.key) {
            // Asked for before the quest wanted something used there (an older save): that is put in now.
            for (const SiteAsk::Use& use : ask.uses) {
                if (std::any_of(p.ask.uses.begin(), p.ask.uses.end(), [&](const SiteAsk::Use& u) { return u.id == use.id; })) {
                    continue;
                }
                p.ask.uses.push_back(use);
                Sim* map = world_ == nullptr || p.tile == world_->startTile() ? this : otherMap(p.tile);
                if (map == nullptr || !p.built) {
                    continue;
                }
                for (Site& s : map->sites_->sitesForQuests()) {
                    if (s.key == ask.key) {
                        map->sites_->addUse(s, use);
                    }
                }
            }
            return true;
        }
    }
    if (defs_->find("PlaceKinds", ask.kind) != nullptr) {  // part of a place on a map of its own (DrawnPlaces.cpp): it is there anyway
        SitePromise named;
        named.ask = ask;
        named.tile = world_ != nullptr ? templeDeckTile(*world_, *defs_) : -1;
        if (named.tile < 0) {
            error = "this game has no world with such a place";
            return false;
        }
        asked.push_back(named);
        if (Sim* there = otherMap(named.tile)) {
            nameDrawnPlaces(named.tile, *there);
        }
        return true;
    }
    if (!ask.kind.empty() && defs_->find("SiteKinds", ask.kind) == nullptr) {
        error = "no SiteKinds def '" + ask.kind + "'";
        return false;
    }
    if (!ask.guards.empty() && ask.guards != kSitesNobody && defs_->find("Factions", ask.guards) == nullptr) {
        error = "no Factions def '" + ask.guards + "'";
        return false;
    }
    for (const SiteAsk::Item& item : ask.items) {
        const DefId def = defs_->idOf("Things", item.thing);
        if (!def.valid() || defs_->get(def).text("category") != "Item") {
            error = "no item '" + item.thing + "' to put there";
            return false;
        }
    }
    for (const SiteAsk::Use& use : ask.uses) {
        const DefId def = defs_->idOf("Things", use.thing);
        if (!def.valid() || !defs_->get(def).has("use")) {
            error = "nothing to use called '" + use.thing + "' to put there";
            return false;
        }
    }
    const uint64_t seed = splitMix64(settings_.seed ^ sitesText(ask.key));
    const int home = world_ != nullptr ? world_->startTile() : -1;
    SitePromise promise;
    promise.ask = ask;
    promise.tile = ask.tile;
    if (world_ == nullptr || ask.tile == home) {
        promise.tile = home;
        if (!sites_->build(ask, seed, error)) {
            return false;
        }
        promise.built = true;
        asked.push_back(std::move(promise));
        return true;
    }
    const auto fit = [&](int tile) {
        return tile >= 0 && tile < world_->tileCount() && tile != home && world_->canVisit(tile) && world_->tile(tile).settlement == kNoSettlement &&
               std::none_of(asked.begin(), asked.end(), [&](const SitePromise& p) { return p.tile == tile; }) &&
               !caravans_->findPath(home, tile, 0).empty();
    };
    if (ask.tile >= 0) {
        if (!fit(ask.tile)) {
            error = "nobody can walk to that tile, or something is there already";
            return false;
        }
    } else {
        // By hops from home; the wanted ring first, then further and further out, then closer in.
        std::vector<int> hops(static_cast<size_t>(world_->tileCount()), -1);
        std::vector<int> queue{home};
        hops[static_cast<size_t>(home)] = 0;
        const int most = std::max(ask.maxHops, ask.minHops) + 12;
        for (size_t i = 0; i < queue.size(); ++i) {
            const int at = hops[static_cast<size_t>(queue[i])];
            if (at >= most) {
                break;
            }
            for (int d = 0; d < 8; ++d) {
                const int n = world_->neighbour(queue[i], d);
                if (n >= 0 && hops[static_cast<size_t>(n)] < 0) {
                    hops[static_cast<size_t>(n)] = at + 1;
                    queue.push_back(n);
                }
            }
        }
        Rng rng(seed);
        std::vector<std::pair<int, int>> order;  // how far off the wanted ring, tile
        for (const int t : queue) {
            const int n = hops[static_cast<size_t>(t)];
            if (n > 0) {
                order.emplace_back(n < ask.minHops ? 1000 + ask.minHops - n : std::max(0, n - ask.maxHops), t);
            }
        }
        for (size_t i = order.size(); i > 1; --i) {
            std::swap(order[i - 1], order[rng.below(static_cast<uint32_t>(i))]);
        }
        std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        promise.tile = -1;
        for (const auto& [off, t] : order) {
            // A map already made is somebody's camp or a place they know: not one with something new on it, if there is a choice.
            if (otherMap(t) == nullptr && fit(t)) {
                promise.tile = t;
                break;
            }
        }
        if (promise.tile < 0) {
            error = "there is no tile near enough that people can walk to";
            return false;
        }
    }
    if (Sim* there = otherMap(promise.tile)) {
        if (!there->sites_->build(ask, seed, error)) {
            return false;
        }
        there->rooms_->update();
        promise.built = true;
    }
    asked.push_back(std::move(promise));
    return true;
}

std::optional<SiteStatus> Sim::siteByKey(const std::string& key) const {
    if (key == LairSystem::kKey) {  // the great insect lair is part of the map, not a site: it answers for itself
        if (!lair_->there()) {
            return std::nullopt;
        }
        SiteStatus out = lair_->status();
        out.tile = world_ == nullptr ? -1 : world_->startTile();
        return out;
    }
    for (const SitePromise& p : sites_->state().asked) {
        if (p.ask.key != key) {
            continue;
        }
        SiteStatus out;
        out.key = key;
        out.kind = p.ask.kind;
        out.tile = p.tile;
        const Sim* map = world_ == nullptr || p.tile == world_->startTile() ? this : otherMap(p.tile);
        if (map == nullptr) {
            return out;
        }
        for (const Site& s : map->sites_->sites()) {
            if (s.key != key) {
                continue;
            }
            out.kind = s.kind;
            out.mapExists = true;
            out.x = static_cast<float>(s.rect.minX) + static_cast<float>(s.rect.sizeX) * 0.5f;
            out.y = static_cast<float>(s.rect.minY) + static_cast<float>(s.rect.sizeY) * 0.5f;
            out.radiusM = std::hypot(static_cast<float>(s.rect.sizeX), static_cast<float>(s.rect.sizeY)) * 0.5f;
            out.entered = s.entered;
            out.cleared = s.cleared;
            out.found = s.stocked;
            out.manned = s.manned || s.entered;
            out.claimed = s.claimed;
            for (const SiteCaptive& c : s.captives) {
                out.captivesFreed += c.freed ? 1 : 0;
                out.captivesDead += c.dead ? 1 : 0;
            }
            for (const SiteClue& c : s.clues) {
                if (c.read && !c.id.empty()) {
                    out.cluesRead.push_back(c.id);
                }
            }
            for (const SiteItem& i : s.items) {
                if (i.taken) {
                    out.itemsTaken.push_back(i.id);
                }
            }
            for (const SiteUse& u : s.uses) {
                out.uses.push_back(u.id);
                if (u.used) {
                    out.used.push_back(u.id);
                }
                if (const Def* what = u.again ? defs_->find("Things", u.thing) : nullptr; what != nullptr) {
                    out.used.push_back(what->text("use.again.id"));
                }
            }
        }
        return out;
    }
    return std::nullopt;
}

bool Sim::changeSiteGuards(const std::string& key, float factor) {
    for (SitePromise& p : sites_->stateForAsks().asked) {
        if (p.ask.key != key) {
            continue;
        }
        if (!p.built) {
            if (factor <= 0.0f) {
                p.ask.guards = kSitesNobody;
            } else {
                p.ask.points *= factor;
            }
            return true;
        }
        Sim* map = world_ == nullptr || p.tile == world_->startTile() ? this : otherMap(p.tile);
        for (Site& s : map != nullptr ? map->sites_->sitesForQuests() : sites_->sitesForQuests()) {
            if (s.key == key) {
                return SiteSystem::changeGuards(s, factor);
            }
        }
    }
    return false;
}

void Sim::buildAskedSites(int tile, Sim& map) {
    bool any = false;
    for (SitePromise& p : sites_->stateForAsks().asked) {
        if (p.tile != tile || p.built) {
            continue;
        }
        std::string error;
        p.built = map.sites_->build(p.ask, splitMix64(settings_.seed ^ sitesText(p.ask.key)), error);
        any = any || p.built;
    }
    if (!any && world_->tile(tile).settlement == kNoSettlement) {
        map.sites_->placeOwn();
    }
    map.rooms_->update();
    map.lights_->update();
}

void Sim::relaySiteEvents(const Sim& map) {
    const DefId record = defs_->idOf("Things", "SiteRecord");
    for (const Event& e : map.events()) {
        const bool ours = e.type == EventType::SiteEntered || e.type == EventType::SiteClueRead || e.type == EventType::SiteItemTaken || e.type == EventType::SiteThingUsed || e.type == EventType::SiteGateOpened ||
                          e.type == EventType::SiteCleared || e.type == EventType::SiteClaimed || (e.type == EventType::Letter && e.def == record);
        if (ours) {
            Event here = e;
            here.cell = CellPos{};  // a place on the other map
            events_.push_back(std::move(here));
        }
    }
}

}  // namespace colony
