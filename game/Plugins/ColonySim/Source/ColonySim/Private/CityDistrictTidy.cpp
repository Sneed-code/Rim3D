// The last look round a finished district (docs/design/city-sense.md), by the measured boxes of what stands there, whoever put it:
// nothing hangs before a window or in something else, nothing stands in something else or before a door, what a neighbour's house
// swallowed is gone, and every yard has a way in. What is in the wrong place moves a step along its wall or kerb; when there is no
// room it goes. Buildings, lamps, signs and trees stay, the small things give way.
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <unordered_map>

#include "CityDistrictEmit.h"
#include "CityDistrictWalk.h"

namespace colony::district {

namespace {

bool tidyStarts(const std::string& name, const char* with) { return name.rfind(with, 0) == 0; }

constexpr int kTidySigns = 5;      // colours a blade sign can glow in

struct TidySolid {
    Box box;
    double low = 0.0;
    double high = 0.0;
};

class TidyField {
public:
    void add(const TidySolid& s) {
        const int index = static_cast<int>(all_.size());
        all_.push_back(s);
        each(s.box, [&](std::int64_t cell) { cells_[cell].push_back(index); return false; });
    }
    bool hits(const TidySolid& s, double slack) const {
        return each(s.box, [&](std::int64_t cell) {
            const auto it = cells_.find(cell);
            return it != cells_.end() && std::any_of(it->second.begin(), it->second.end(), [&](int i) {
                const TidySolid& o = all_[static_cast<std::size_t>(i)];
                return std::min(o.high, s.high) - std::max(o.low, s.low) > slack && s.box.overlaps(o.box, slack);
            });
        });
    }

private:
    template <class F>
    static bool each(const Box& b, F&& f) {
        const double rx = std::fabs(b.ux) * b.hx + std::fabs(b.uy) * b.hy;
        const double ry = std::fabs(b.uy) * b.hx + std::fabs(b.ux) * b.hy;
        const auto key = [](double v) { return static_cast<std::int64_t>(std::floor(v / 5.0)); };
        for (std::int64_t gx = key(b.cx - rx); gx <= key(b.cx + rx); ++gx) {
            for (std::int64_t gy = key(b.cy - ry); gy <= key(b.cy + ry); ++gy) {
                if (f(gx * 1048576 + gy)) {
                    return true;
                }
            }
        }
        return false;
    }
    std::vector<TidySolid> all_;
    std::unordered_map<std::int64_t, std::vector<int>> cells_;
};

struct TidyKind {
    const char* prefix;
    int rank;                      // 0 stays whatever happens, the rest in this order: the first to come keeps its place
    double step;                   // how far it may move along, metres at a time
};

// On walls. Pipes are where they are; everything else keeps clear of them.
const TidyKind kTidyWall[] = {
    {"DX_PipeBig", 0, 0.0}, {"DX_PipeV", 0, 0.0}, {"SR_Downpipe", 0, 0.0}, {"DX_WindowS", 1, 0.0}, {"SR_MeterBank", 1, 0.0}, {"DX_BladeSign", 2, 0.4},
    {"NC_SignBlade", 2, 0.4}, {"NC_SignRoofline", 2, 0.4}, {"NC_SignNeon", 2, 0.4}, {"NC_SignBox", 2, 0.4},
    {"NC_SignGiant", 1, 0.0}, {"NC_Screen_Giant", 1, 0.0}, {"NC_Screen_Wide", 1, 0.5}, {"NC_Screen_Tall", 1, 0.5}, {"NC_Screen_Blade", 1, 0.5}, {"NC_Screen_Ticker", 1, 0.5}, {"NC_StreetDuct", 5, 0.0}, {"NC_WallClutter", 5, 0.4},
    {"RD_Payphone", 2, 0.4}, {"DX_Hood3", 3, 0.0}, {"RD_AC_Unit", 4, 0.35}, {"SR_AC_", 4, 0.35}, {"exterior_aircon", 4, 0.35}, {"DX_Conduit3", 5, 0.0},
    {"DX_WallVent", 6, 0.3}, {"DX_TiePlate", 6, 0.3}, {"DX_BrickPatch", 7, 0.3},
};

// A raised floor over the streets (city-layers.md) and the bridges between towers: they stay, and everything keeps clear of them.
bool tidyLayer(const std::string& name) {
    return tidyStarts(name, "NC_DeckSlab") || tidyStarts(name, "NC_DeckEdge") || tidyStarts(name, "NC_DeckColumn") || tidyStarts(name, "NC_DeckStair") || tidyStarts(name, "NC_DeckEscalator") ||
           tidyStarts(name, "NC_Bridge");
}
// And the feet of the towers beside it, for what stands on the ground.
bool tidyFoot(const std::string& name) {
    return tidyStarts(name, "NC_WallBase") || tidyStarts(name, "NC_GlassBase") || tidyStarts(name, "NC_WallCore") || tidyStarts(name, "NC_WallLobby") || tidyStarts(name, "NC_GlassLobby") ||
           tidyStarts(name, "NC_CorpBase") || tidyStarts(name, "NC_CorpLobby") || tidyStarts(name, "NC_MegaBase");
}

// On the ground. What is in neither list is part of a street, a building or a set piece, and is left alone.
const TidyKind kTidyGround[] = {
    {"RD_StreetLight", 0, 0.0}, {"RD_Signal", 0, 0.0}, {"RD_Pole", 0, 0.0}, {"RD_Sign", 0, 0.0}, {"RD_PedestrianLamp", 0, 0.0}, {"CC_Lamp", 0, 0.0}, {"ST_Lamp", 0, 0.0},
    {"PA_Lamp", 0, 0.0}, {"FU_Lamp", 0, 0.0}, {"HG_Lamp", 0, 0.0}, {"DC_Lamp", 0, 0.0}, {"RD_BusShelter", 0, 0.0}, {"DX_PlanterBox", 0, 0.0}, {"DX_PlanterRing", 0, 0.0},
    {"CC_TreeGrate", 0, 0.0}, {"PA_Monument", 0, 0.0}, {"DO_Carrier", 1, 1.5}, {"FU_Chimney", 0, 0.0}, {"RD_Barrier", 0, 0.0}, {"DX_HoldingCell", 0, 0.0},
    {"FU_Tank", 1, 1.2}, {"FU_Hopper", 1, 1.2}, {"FU_Cracker", 1, 1.2}, {"DO_Customs", 1, 1.2}, {"DO_Stack", 1, 1.2}, {"FU_Transformer", 1, 1.2}, {"HG_Gate", 1, 0.8}, {"VN_PO_Boxes", 1, 0.8},
    {"AV_Car", 2, 0.8}, {"NC_Car_", 2, 0.8}, {"AV_Van", 2, 0.8}, {"FU_Lorry", 2, 0.8}, {"covered_car", 2, 0.8}, {"PA_Flag", 2, 0.8},
    {"CC_Kiosk", 3, 0.8}, {"RD_Kiosk", 3, 0.8}, {"ST_Stall", 3, 0.6}, {"FU_Rack", 3, 0.0}, {"PA_Basin", 3, 0.0},
    {"CC_Bench", 3, 0.6}, {"RD_Bench", 3, 0.6}, {"ST_Seats", 3, 0.6}, {"ST_Planter", 3, 0.6}, {"CC_Tub", 3, 0.6}, {"RD_Planter", 3, 0.6}, {"AV_Cafe", 3, 0.6},
    {"PA_Parterre", 3, 0.8}, {"HG_Hedge", 3, 0.0}, {"ST_Cabinets", 3, 0.6}, {"FU_Heap", 3, 0.8}, {"SR_Scooter", 3, 0.5}, {"NC_Scooter_", 3, 0.5}, {"RD_BikeRack", 3, 0.6}, {"RD_Vending", 4, 0.6},
    {"RD_Mailbox", 4, 0.6}, {"RD_Cabinet", 4, 0.6}, {"RD_ParkingMeter", 4, 0.5}, {"RD_Hydrant", 4, 0.5}, {"RD_Bin", 4, 0.5}, {"NC_StreetBin_", 4, 0.5}, {"CC_Totem", 4, 0.6}, {"CC_Bollard", 4, 0.0},
    {"RD_Bollard", 4, 0.0}, {"RD_CCTV", 4, 0.6}, {"RD_Trash_Bags", 5, 0.6}, {"RD_", 5, 0.5}, {"UR_Crates", 5, 0.5}, {"SR_Crates", 5, 0.5}, {"SR_GasCage", 5, 0.5},
    {"NC_StreetLamp", 0, 0.0}, {"NC_DeckPavilion", 1, 0.8}, {"NC_DeckArt", 1, 0.8}, {"NC_DeckBasin", 1, 0.8}, {"NC_DeckGrove", 0, 0.0},
    {"NC_DeckBench", 3, 0.6}, {"NC_DeckGames", 3, 0.6}, {"NC_DeckStack", 3, 0.6}, {"NC_DeckWorks", 3, 0.6}, {"NC_DeckVents", 3, 0.6},
    {"NC_DeckKiosk", 3, 0.6}, {"NC_DeckMarket", 3, 0.6}, {"NC_DeckParasols", 3, 0.6}, {"NC_DeckBusker", 3, 0.6}, {"NC_DeckShrine", 3, 0.6}, {"NC_Screen_Projector", 1, 0.8}, {"NC_Screen_Pillar", 2, 0.6}, {"NC_StreetPillar", 2, 0.6}, {"NC_StreetPile", 4, 0.6}, {"NC_StreetStall", 3, 0.6}, {"NC_StreetSeats", 3, 0.6},
    {"NC_StreetArcade", 3, 0.6}, {"NC_StreetBooth", 3, 0.6}, {"NC_Screen_Street", 4, 0.6}, {"NC_Street", 4, 0.6},
    {"RS_", 6, 0.6},  // the stalls of other races: whatever stood there before keeps its place
    // What people put down before their houses: it may stand on or beside anything, but not in the way in.
    {"plastic_monobloc", 8, 0.6}, {"potted_plant", 8, 0.5}, {"pachira", 8, 0.5}, {"anthurium", 8, 0.5}, {"calathea", 8, 0.5}, {"fern_", 8, 0.5}, {"UR_P", 8, 0.6}, {"UR_Weed", 8, 0.5},
    {"SR_PotGroup", 8, 0.5}, {"wooden_", 8, 0.5}, {"plastic_", 8, 0.5}, {"cardboard_box", 8, 0.5}, {"industrial_pastic", 8, 0.5}, {"propane", 8, 0.5}, {"small_lpg", 8, 0.5},
    {"planter_pot", 8, 0.5}, {"ceramic_vase", 8, 0.5}, {"Barrel_", 8, 0.5},
    {"VN_PO_Quay", 7, 0.0}, {"HG_Wall", 7, 0.0}, {"FU_Fence", 7, 0.0}, {"GB_Fence", 7, 0.0},
};

const TidyKind* tidyKind(const std::string& name, const TidyKind* first, const TidyKind* last) {
    const TidyKind* const found = std::find_if(first, last, [&](const TidyKind& k) { return tidyStarts(name, k.prefix); });
    return found == last ? nullptr : found;
}

struct TidyThing {
    std::vector<Instance>* list = nullptr;
    std::size_t at = 0;
    const float* box = nullptr;
    const TidyKind* kind = nullptr;
    bool gone = false;
};

struct TidyDoor {
    std::vector<Instance>* list = nullptr;
    std::size_t at = 0;
    std::string mesh;
    TidySolid before;              // the step before it
};

TidySolid tidySolid(const float* box, const Instance& i, double along = 0.0) {
    const Frame f(i.x, i.y, i.yaw);
    const Vec2 mid = f.at((box[0] + box[3]) * 0.5 * i.sx + along, (box[1] + box[4]) * 0.5 * i.sy);
    const double a = i.z + box[2] * i.sz;
    const double b = i.z + box[5] * i.sz;
    return {Box::fromCentre(mid.x, mid.y, i.yaw, (box[3] - box[0]) * 0.5 * std::fabs(i.sx), (box[4] - box[1]) * 0.5 * std::fabs(i.sy)), std::min(a, b), std::max(a, b)};
}

// What belongs to a stall or a bench goes with it: its lamp, and whoever sells or sits there.
// own: the piece is a stall with a keeper and a lamp of its own (Rules::keepers), which hangs farther out.
void tidyFollow(Output& out, const Instance& i, double dx, double dy, bool gone, bool own) {
    const double lamps = own ? 1.7 : 0.9;
    const auto with = [&](double x, double y, double reach) { return std::hypot(x - i.x, y - i.y) < reach; };
    const auto here = [&](const Person& p) {
        return std::fabs(p.z - i.z) < 0.7f && ((p.action == "vendor" || p.action == "sit") ? with(p.x, p.y, 1.4) : !p.race.empty() && own && with(p.x, p.y, 1.0));
    };
    const auto steams = own ? out.pieces.find("DX_Steam") : out.pieces.end();
    const auto cooks = [&](const Instance& q) { return q.z > i.z + 0.9f && q.z < i.z + 3.2f && with(q.x, q.y, 1.3); };
    if (gone) {
        if (steams != out.pieces.end()) {
            std::erase_if(steams->second, cooks);
        }
        std::erase_if(out.lights, [&](const Light& l) { return l.z > i.z - 0.5f && l.z < i.z + 4.0f && with(l.x, l.y, lamps); });
        std::erase_if(out.people, here);
        return;
    }
    if (steams != out.pieces.end()) {
        for (Instance& q : steams->second) {
            if (cooks(q)) {
                q.x += static_cast<float>(dx);
                q.y += static_cast<float>(dy);
            }
        }
    }
    for (Light& l : out.lights) {
        if (l.z > i.z - 0.5f && l.z < i.z + 4.0f && with(l.x, l.y, lamps)) {
            l.x += static_cast<float>(dx);
            l.y += static_cast<float>(dy);
        }
    }
    for (Person& p : out.people) {
        if (here(p)) {
            p.x += static_cast<float>(dx);
            p.y += static_cast<float>(dy);
        }
    }
}

void tidyDrop(Output& out, const std::vector<TidyThing>& things) {
    std::map<std::vector<Instance>*, std::vector<bool>> gone;
    for (const TidyThing& t : things) {
        if (t.gone) {
            std::vector<bool>& mask = gone[t.list];
            mask.resize(t.list->size(), false);
            mask[t.at] = true;
        }
    }
    for (auto& [list, mask] : gone) {
        std::size_t to = 0;
        for (std::size_t i = 0; i < list->size(); ++i) {
            if (!mask[i]) {
                (*list)[to++] = (*list)[i];
            }
        }
        list->erase(list->begin() + static_cast<std::ptrdiff_t>(to), list->end());
    }
    std::erase_if(out.pieces, [](const auto& one) { return one.second.empty(); });
}

}  // namespace

// A railway, a raised street or an open shop's door may have taken a stall away: its keeper, lamp and steam go too.
void tidyKeepers(Output& out) {
    std::vector<const Instance*> stalls;
    for (const auto& [name, list] : out.pieces) {
        if (tidyStarts(name, "RS_")) {
            for (const Instance& i : list) {
                stalls.push_back(&i);
            }
        }
    }
    const auto lone = [&](const Person& p) {
        return p.action == "keeper" && !p.race.empty() && std::none_of(stalls.begin(), stalls.end(), [&](const Instance* i) {
            return std::fabs(i->z - p.z) < 1.5f && std::hypot(i->x - p.x, i->y - p.y) < 2.4f;
        });
    };
    std::vector<Person> left;
    std::copy_if(out.people.begin(), out.people.end(), std::back_inserter(left), lone);
    std::erase_if(out.people, lone);
    for (const Person& p : left) {
        const auto his = [&](float x, float y, float z) { return z > p.z + 0.9f && z < p.z + 3.2f && std::hypot(x - p.x, y - p.y) < 2.2f; };
        std::erase_if(out.lights, [&](const Light& l) { return l.kind == "bulb" && his(l.x, l.y, l.z); });
        if (const auto steams = out.pieces.find("DX_Steam"); steams != out.pieces.end()) {
            std::erase_if(steams->second, [&](const Instance& i) { return his(i.x, i.y, i.z); });
        }
    }
}

void tidyDistrict(const Input& in, const Rules& rules, Output& out) {
    const auto boxOf = [&](const std::string& base, bool foot) -> const float* {
        if (const auto known = in.sizes.find(base); known != in.sizes.end()) {
            return foot ? known->second.foot : known->second.box;
        }
        const auto lent = rules.sense.boxes.find(base);
        return lent == rules.sense.boxes.end() ? nullptr : lent->second.box;
    };
    const auto near = [&](const Instance& i) { return detailAway(rules, i.x, i.y) < rules.detailRadius * 1.5; };

    // ---- the houses, as solids: what of one house is inside the next shows to nobody
    TidyField houses;
    for (const Lot& l : out.lots) {
        if (l.kind != LotKind::Estate) {
            Box b = lotBox(l);
            houses.add({b, 0.0, l.height()});
        }
    }
    TidyField glass;
    TidyField panes;  // the glass of the facades alone: windows set in a bare wall give way to pipes, these can't
    TidyField doors;
    std::vector<std::pair<Vec2, Vec2>> ways;  // a step before every door, and the way it looks
    std::vector<TidyDoor> doorOf;                 // one for each of them
    std::vector<TidyThing> walls;
    std::vector<TidyThing> ground;
    TidyField hung;
    TidyField standing;
    for (auto& [mesh, list] : out.pieces) {
        const std::string base = mesh.substr(0, mesh.find('@'));
        if (const auto clear = rules.sense.glass.find(base); clear != rules.sense.glass.end()) {
            for (const Instance& i : list) {
                for (const std::array<double, 5>& p : clear->second) {
                    const double front = std::min(p[4], 0.3);
                    const float box[6] = {static_cast<float>(p[0] + 0.03), static_cast<float>(front - 0.8), static_cast<float>(p[1] + 0.03), static_cast<float>(p[2] - 0.03), static_cast<float>(front < 0.3 ? 0.05 : front), static_cast<float>(p[3] - 0.03)};
                    glass.add(tidySolid(box, i));
                    if (!tidyStarts(base, "DX_WindowS")) {
                        panes.add(tidySolid(box, i));
                    }
                }
            }
        }
        const auto door = rules.roomFronts.find(base);
        if (door != rules.roomFronts.end() && !door->second.whole && base.find("Brick") == std::string::npos) {
            const double half = std::min(door->second.halfDoor, 0.7);
            const float box[6] = {static_cast<float>(door->second.doorX - half), -1.35f, 0.0f, static_cast<float>(door->second.doorX + half), -0.1f, 2.0f};
            for (std::size_t k = 0; k < list.size(); ++k) {
                const Instance& i = list[k];
                if (i.z < 0.5f) {
                    doors.add(tidySolid(box, i));
                    doorOf.push_back({&list, k, mesh, tidySolid(box, i)});
                    const Frame f(i.x, i.y, i.yaw);
                    const Vec2 step = f.at(door->second.doorX * i.sx, -1.0);
                    ways.push_back({step, {f.s, -f.c}});
                }
            }
        }
        if (tidyLayer(base) || tidyFoot(base)) {
            const float* const whole = boxOf(base, false);
            const float* const foot = boxOf(base, true);
            for (const Instance& i : list) {
                if (whole != nullptr && tidyLayer(base)) {
                    hung.add(tidySolid(whole, i));
                }
                if (foot != nullptr) {
                    standing.add(tidySolid(foot, i));
                }
            }
            continue;
        }
        const TidyKind* const hangs = tidyKind(base, std::begin(kTidyWall), std::end(kTidyWall));
        const TidyKind* const stands = hangs != nullptr ? nullptr : tidyKind(base, std::begin(kTidyGround), std::end(kTidyGround));
        const float* const box = boxOf(base, stands != nullptr);
        if ((hangs == nullptr && stands == nullptr) || box == nullptr) {
            continue;
        }
        for (std::size_t k = 0; k < list.size(); ++k) {
            if (hangs != nullptr) {
                walls.push_back({&list, k, box, hangs, false});
            } else if (((list[k].z < 0.7f && list[k].z > -0.5f) || std::fabs(list[k].z - kRaisedZ) < 0.5) && near(list[k])) {
                ground.push_back({&list, k, box, stands, false});
            }
        }
    }
    const auto byRank = [](const TidyThing& a, const TidyThing& b) { return a.kind->rank < b.kind->rank; };
    std::stable_sort(walls.begin(), walls.end(), byRank);
    std::stable_sort(ground.begin(), ground.end(), byRank);

    // ---- on the walls
    for (TidyThing& t : walls) {
        Instance& i = (*t.list)[t.at];
        const Vec2 before = Frame(i.x, i.y, i.yaw).at(0.0, -0.3);
        const double middle = i.z + (t.box[2] + t.box[5]) * 0.5 * i.sz;
        if (i.z > 0.5f && houses.hits({Box::fromCentre(before.x, before.y, i.yaw, 0.05, 0.05), middle - 0.05, middle + 0.05}, 0.02)) {
            t.gone = true;
            continue;
        }
        if (t.kind->rank == 0) {
            const TidySolid s = tidySolid(t.box, i);
            t.gone = panes.hits(s, 0.03) || doors.hits(s, 0.05);
            if (!t.gone) {
                hung.add(s);
            }
            continue;
        }
        const bool window = tidyStarts(t.kind->prefix, "DX_WindowS");
        const bool hood = window || tidyStarts(t.kind->prefix, "DX_Hood");
        const float sight[6] = {t.box[0], std::min(t.box[1], -0.78f), t.box[2], t.box[3], t.box[4], t.box[5]};  // a window needs the air before it as well
        bool fits = false;
        for (const double off : {0.0, 1.0, -1.0, 2.0, -2.0, 3.0, -3.0}) {
            const TidySolid s = tidySolid(window ? sight : t.box, i, off * t.kind->step);
            fits = !hung.hits(s, window ? 0.0 : 0.04) && (hood || !glass.hits(s, 0.03));
            if (fits) {
                const Vec2 p = Frame(i.x, i.y, i.yaw).at(off * t.kind->step, 0.0);
                i.x = static_cast<float>(p.x);
                i.y = static_cast<float>(p.y);
                hung.add(s);
                break;
            }
            if (t.kind->step <= 0.0) {
                break;
            }
        }
        t.gone = !fits;
    }

    // ---- on the ground; what may touch where the rules put it is moved to a place where it touches nothing
    TidyField small;
    for (TidyThing& t : ground) {
        Instance& i = (*t.list)[t.at];
        const TidySolid here = tidySolid(t.box, i);
        if (t.kind->rank == 0 || here.high < 0.3) {
            standing.add(here);
            continue;
        }
        const bool fence = t.kind->rank >= 7;
        const bool late = t.kind->rank == 6;  // nothing was made to fit round these: they have to fit in
        bool fits = false;
        for (const double off : {0.0, 1.0, -1.0, 2.0, -2.0, 3.0, -3.0, 4.0, -4.0}) {
            const TidySolid s = tidySolid(t.box, i, off * t.kind->step);
            fits = !doors.hits(s, 0.05) && (fence || !standing.hits(s, off == 0.0 ? 0.05 : 0.0)) && (t.kind->rank < 8 || !small.hits(s, 0.04)) && ((off == 0.0 && !late) || !houses.hits(s, 0.05));
            if (fits) {
                if (off != 0.0) {
                    const Vec2 p = Frame(i.x, i.y, i.yaw).at(off * t.kind->step, 0.0);
                    tidyFollow(out, i, p.x - i.x, p.y - i.y, false, tidyStarts(t.kind->prefix, "RS_"));
                    i.x = static_cast<float>(p.x);
                    i.y = static_cast<float>(p.y);
                }
                (t.kind->rank < 8 ? standing : small).add(s);
                break;
            }
            if (t.kind->step <= 0.0) {
                break;
            }
        }
        if (!fits) {
            t.gone = true;
            tidyFollow(out, i, 0.0, 0.0, true, tidyStarts(t.kind->prefix, "RS_"));
        }
    }

    // ---- a way in: a yard fenced all round gets a gap in the fence, straight out from the door
    if (!ways.empty()) {
        Vec2 low = ways.front().first;
        Vec2 high = low;
        for (const auto& [p, look] : ways) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y)};
        }
        WalkGrid walk({low.x - 45.0, low.y - 45.0}, {high.x + 45.0, high.y + 45.0});
        walk.streets(in);
        TidyField solid;
        const auto wall = [&](Box b, double rim) {
            b.hx = std::max(0.2, b.hx - rim);
            b.hy = std::max(0.2, b.hy - rim);
            solid.add({b, 0.0, 3.0});
            b.hx += 0.2;
            b.hy += 0.2;
            walk.block(b);
        };
        for (const Lot& l : out.lots) {
            if (l.kind != LotKind::Estate) {
                wall(lotBox(l), 0.0);
            }
        }
        for (const Block& b : out.blocks) {
            wall(Box::fromCentre(b.x, b.y, b.yaw, b.w * 0.5, b.d * 0.5), 0.0);
        }
        std::vector<std::pair<TidyThing*, Box>> fences;
        for (TidyThing& t : ground) {
            const TidySolid s = tidySolid(t.box, (*t.list)[t.at]);
            if (t.gone || s.high < 0.35 || tidyStarts(t.kind->prefix, "VN_PO_Quay")) {  // one walks on the quay
                continue;
            }
            Box b = s.box;
            b.hx += 0.2;
            b.hy += 0.2;
            walk.block(b);
            if (t.kind->rank == 6 || t.kind->rank == 7 || (t.kind->rank == 3 && t.kind->step <= 0.0) || tidyStarts(t.kind->prefix, "FU_Rack")) {
                fences.push_back({&t, b});
            }
        }
        std::vector<Vec2> gates;
        for (int round = 0; round < 3; ++round) {
            walk.flood();
            bool opened = false;
            for (const auto& [door, look] : ways) {
                if (walk.reached(door) || std::any_of(gates.begin(), gates.end(), [&](const Vec2& g) { return round == 0 && std::hypot(g.x - door.x, g.y - door.y) < 20.0; })) {
                    continue;
                }
                double far = 0.0;
                bool out_ = false;
                while (far < 45.0 && !out_) {
                    far += 0.5;
                    const Vec2 p{door.x + look.x * far, door.y + look.y * far};
                    if (solid.hits({Box::fromCentre(p.x, p.y, 0.0, 0.1, 0.1), 0.5, 1.5}, 0.0)) {
                        break;
                    }
                    out_ = walk.reached(p);
                }
                if (!out_) {
                    continue;
                }
                const Box way = Box::fromCentre(door.x + look.x * far * 0.5, door.y + look.y * far * 0.5, std::atan2(look.y, look.x) * kDeg, far * 0.5 + 0.5, 0.6);
                for (auto& [t, b] : fences) {
                    if (!t->gone && way.overlaps(b, 0.0)) {
                        t->gone = true;
                        if (tidyStarts(t->kind->prefix, "RS_")) {
                            tidyFollow(out, (*t->list)[t->at], 0.0, 0.0, true, true);
                        }
                        walk.open(b);
                        opened = true;
                    }
                }
                gates.push_back(door);
            }
            if (!opened) {
                break;
            }
        }
        // ---- and where no way leads all the same, or a set piece stands right before it, nobody would have built a door: louvres
        TidyField fixed;
        for (const TidyThing& t : ground) {
            if (t.kind->rank == 0) {
                fixed.add(tidySolid(t.box, (*t.list)[t.at]));
            }
        }
        walk.flood();
        const auto beside = [&](std::size_t k, double by) { return Vec2{ways[k].first.x - ways[k].second.y * by, ways[k].first.y + ways[k].second.x * by}; };
        TidyField shut;
        for (std::size_t k = 0; k < doorOf.size(); ++k) {
            const TidyDoor& d = doorOf[k];
            if ((!tidyStarts(d.mesh, "DX_Entry") && !tidyStarts(d.mesh, "DX_Shop") && !tidyStarts(d.mesh, "DX_Shutter")) || d.mesh.find('@') == std::string::npos ||
                (walk.reached(ways[k].first) && walk.reached(beside(k, 0.5)) && walk.reached(beside(k, -0.5)) && !fixed.hits(d.before, 0.05))) {
                continue;
            }
            Instance bay = (*d.list)[d.at];
            std::erase_if(out.lights, [&](const Light& l) { return l.z < 3.5f && std::hypot(l.x - bay.x, l.y - bay.y) < 1.6f; });
            bay.sz *= 1.2f;
            bay.lit = 0.0f;
            out.pieces["DX_Louvre3" + d.mesh.substr(d.mesh.find('@'))].push_back(bay);
            const float slats[6] = {-1.3f, -0.7f, 0.3f, 1.3f, 0.0f, 2.55f};
            shut.add(tidySolid(slats, bay));
            walls.push_back({d.list, d.at, nullptr, nullptr, true});
        }
        for (TidyThing& t : walls) {  // the meters beside a door that is none go with it
            t.gone = t.gone || (t.box != nullptr && shut.hits(tidySolid(t.box, (*t.list)[t.at]), 0.03));
        }
    }
    // ---- a manhole cover lies in the road, only its rim stands out
    if (const auto covers = out.pieces.find("water_manhole_cover"); covers != out.pieces.end()) {
        const float* const box = boxOf(covers->first, false);
        for (Instance& i : covers->second) {
            i.z -= box != nullptr ? (box[5] - 0.008f) * i.sz : 0.0f;
        }
    }
    // ---- no two signs alike within sight of each other
    const auto signs = out.pieces.find("DX_BladeSign");
    for (std::size_t i = 0; signs != out.pieces.end() && i < signs->second.size(); ++i) {
        std::vector<Instance>& all = signs->second;
        double best = -1.0;
        const float was = all[i].style;
        for (int k = 0; k < kTidySigns; ++k) {
            const float style = static_cast<float>((static_cast<int>(was) + k) % kTidySigns);
            double away = 60.0;
            for (std::size_t o = 0; o < i; ++o) {
                away = all[o].style == style ? std::min(away, static_cast<double>(std::hypot(all[o].x - all[i].x, all[o].y - all[i].y))) : away;
            }
            if (away > best) {
                best = away;
                all[i].style = style;
            }
        }
    }
    walls.insert(walls.end(), ground.begin(), ground.end());
    tidyDrop(out, walls);
    // ---- a cooler without arms of its own stands on a bracket
    if (const auto coolers = out.pieces.find("exterior_aircon_unit"); coolers != out.pieces.end()) {
        std::vector<Instance> arms;
        for (const Instance& i : coolers->second) {
            Instance arm = i;
            const Vec2 wall = Frame(i.x, i.y, i.yaw).at(0.0, 0.23);
            arm.x = static_cast<float>(wall.x);
            arm.y = static_cast<float>(wall.y);
            arm.z -= 0.02f;
            arms.push_back(arm);
        }
        out.pieces["DX_AcBracket"] = std::move(arms);
    }
}

void ageThings(const Rules& rules, Output& out) {
    const auto deal = [&](const std::string& name) {
        std::array<double, 4> mix{60.0, 30.0, 8.0, 2.0};
        const auto named = rules.sense.mixes.find(name);
        return named != rules.sense.mixes.end() ? named->second : mix;
    };
    const std::array<double, 4> street = deal(rules.sense.mix);
    const std::array<double, 4> indoor = deal("indoor");
    const auto part = [](double v) { return v - std::floor(v); };
    for (auto& [mesh, list] : out.pieces) {
        const bool grows = tidyStarts(mesh, "SM_");
        const std::array<double, 4>& mix = tidyStarts(mesh, "RM_") ? indoor : street;
        const double all = std::max(1.0, mix[0] + mix[1] + mix[2] + mix[3]);
        for (Instance& i : list) {
            if (i.wear >= 0.0f) {
                continue;
            }
            const double seed = i.seed;
            i.tone = static_cast<float>(part(seed * 7.31));
            double at = part(seed * 531.7) * all;
            std::size_t kept = 0;
            while (kept < 3 && at >= mix[kept]) {
                at -= mix[kept++];
            }
            const std::array<double, 2>& range = rules.sense.wear[kept];
            i.wear = grows ? 0.0f : static_cast<float>(range[0] + (range[1] - range[0]) * part(seed * 97.3));
        }
    }
}

}  // namespace colony::district
