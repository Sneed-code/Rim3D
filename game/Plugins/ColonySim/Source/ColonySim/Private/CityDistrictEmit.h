// Internal: places kit pieces in a lot's or lane's local frame.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "CityDistrictLots.h"

namespace colony::district {

class Emit {
public:
    Emit(Output& out, const Frame& frame) : out_(out), f_(frame) {}
    Emit(const Emit& parent, const Frame& frame) : out_(parent.out_), f_(frame), tone_(parent.tone_), wear_(parent.wear_) {}

    // Everything placed from now on belongs to this building.
    void belongs(const Story& s) {
        tone_ = s.tone;
        wear_ = s.wear;
    }

    Instance& piece(const std::string& mesh, double lx, double ly, double z, double yaw = 0.0, double sx = 1.0,
                    double sy = 1.0, double sz = 1.0) {
        const Vec2 p = f_.at(lx, ly);
        out_.pieces[mesh].push_back({static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(z),
                                     static_cast<float>(f_.yaw + yaw), 0.0f, 0.0f, static_cast<float>(sx),
                                     static_cast<float>(sy), static_cast<float>(sz), 0.5f, 0.0f, 1.0f, tone_, wear_});  // lamps burn unless told not to
        return out_.pieces[mesh].back();
    }

    Instance& piece(const std::string& mesh, double lx, double ly, double z, Rng& rng, double yaw = 0.0, double sx = 1.0,
                    double sy = 1.0, double sz = 1.0) {
        Instance& i = piece(mesh, lx, ly, z, yaw, sx, sy, sz);
        i.seed = rng.unit();
        return i;
    }

    void cable(double ax, double ay, double az, double bx, double by, double bz, double sag, double radius) {
        const Vec2 a = f_.at(ax, ay);
        const Vec2 b = f_.at(bx, by);
        out_.cables.push_back({static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(az),
                               static_cast<float>(b.x), static_cast<float>(b.y), static_cast<float>(bz),
                               static_cast<float>(sag), static_cast<float>(radius)});
    }

    Person& person(const std::string& action, double lx, double ly, double z, double yaw, Rng& rng) {
        const Vec2 p = f_.at(lx, ly);
        out_.people.push_back({static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(z),
                               static_cast<float>(f_.yaw + yaw), action, rng.next()});
        return out_.people.back();
    }

    void light(const std::string& kind, double lx, double ly, double z, double kelvin, double watts) {
        const Vec2 p = f_.at(lx, ly);
        out_.lights.push_back({static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(z),
                               static_cast<float>(kelvin), static_cast<float>(watts), kind});
    }

    const Frame& frame() const { return f_; }

private:
    Output& out_;
    Frame f_;
    float tone_ = 0.5f;
    float wear_ = -1.0f;
};

inline bool chance(Rng& rng, double p) { return rng.unit() < static_cast<float>(p); }
inline constexpr double kDeg = 180.0 / 3.14159265358979323846;  // degrees in a radian

inline int pick(Rng& rng, int n) { return static_cast<int>(rng.below(static_cast<std::uint32_t>(n))); }

// How lit a room is after dark. Most windows are just windows: about one room in five has somebody in with a lamp on, and that
// is a soft light. By day nothing glows whatever this says (the game turns all of it down with the sun).
inline float roomLight(Rng& rng) {
    const float roll = rng.unit();
    return roll < 0.2f ? 0.25f + 2.25f * roll : 0.0f;
}

// The far city (CityDistrictFar.cpp): a house for a lot, and slabs for a tall plot, out of whole models.
void farLot(const Lot& lot, const Rules& rules, Emit& e, Rng& rng);
void farPlot(const Plot& plot, int storeys, const Rules& rules, Output& out, std::uint64_t seed);
void composeFacade(const Lot& lot, const Rules& rules, Output& out, std::uint64_t seed);
void dressMarket(const Street& lane, const Input& in, const Rules& rules, const Packer& packer, Output& out,
                 std::uint64_t seed);
// Everything of the slave market on its plot; its houses join the lots.
void dressSlaveMarket(const Lot& yard, Output& out, std::uint64_t seed);
// Every building's story (CityDistrictStory.cpp): after the packing, before anything is built. It settles finishes and heights too.
void planStories(std::vector<Site>& sites, std::vector<Lot>& lots, const Input& in, const Rules& rules, const Packer& packer, std::uint64_t seed);
int estateCourses(const BuildingRule& rule, int storeys);  // of the ring that takes what height is left
// The last look round before the rooms open (CityDistrictTidy.cpp): nothing hangs in a window or stands in something else or before a
// door, and every yard has a way in. After that what belongs to no building gets a condition of its own.
void tidyDistrict(const Input& in, const Rules& rules, Output& out);
void tidyKeepers(Output& out);
void ageThings(const Rules& rules, Output& out);
// The second floor over the streets (CityDistrictLayers.cpp); when everything else stands.
void hangMainSigns(const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void layRaisedFloor(const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
// Buildings by rule (CityDistrictEstates.cpp).
void raiseBuilding(const Site& site, Output& out, std::uint64_t seed);
// One thing with its lamp and whoever uses it. `turn`: the way its front looks (CityDistrictThings.cpp).
void dressPut(Emit& e, const Dressing& t, double x, double y, double z, double turn, Rng& rng, const Rules& rules);
// Better pieces for old ones, signs and lights where streets meet, boulevards, roadworks, the kerbs (CityDistrictFurniture.cpp).
void furnishStreets(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
// Opens some of the ground floors (CityRooms.cpp); on the finished district, last of all.
void openRooms(const std::vector<Commons>& squares, const Rules& rules, Output& out, std::uint64_t seed);
std::vector<Site> rowSites(const std::vector<Lot>& lots, const Rules& rules);
// Streets of a grand district, and its open plots (CityDistrictAvenue.cpp).
// Under the world's railway (CityDistrictLinks.cpp): the plots it goes over, and no tree or lamp that would reach up into it.
double spireScale(const Plot& plot, const Rules& rules);  // how wide a tower stands, against its model
bool underRailway(const Input& in, const Plot& plot);
void dressUnderRailway(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
void clearRailway(const Input& in, Output& out);
// The boulevards on the lines to the next districts, and what is built in full because of them (CityDistrictSeams.cpp).
void planSeams(const Input& in, const Rules& rules, const LinkAsk& ask, Links& out);
void clearSeams(Input& in, const Rules& rules, const Links& links);
std::vector<LinkAsk::Next> lonelySeams(const Input& in, const Rules& rules, const LinkAsk& ask);  // no street comes to them
void endDecks(Input& in, const Rules& rules, const Links& links);
// A world highway through a district of boardwalks and paths (CityDistrictLinks.cpp): walls along it, lamps, lines and traffic.
void dressCauseway(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
void dressAvenue(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
void dressThings(const Street& street, std::size_t k, const std::vector<Dressing>& things, const Rules& rules, const Packer& packer, int tag, Output& out,
                 std::uint64_t seed);
void dressGround(const Plot& plot, const GroundRule& rule, const Input& in, const Rules& rules, Output& out, std::uint64_t seed, int& order);
void dressShore(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
void layWater(const Input& in, const Rules& rules, Output& out, int& order);
void bridgeSites(const std::vector<Site>& sites, const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void dressSquare(const Plot& plot, const std::string& kind, const Input& in, const Rules& rules, Output& out, std::uint64_t seed, int& order);
void dressCommons(const Commons& ground, const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void dressRingway(const Commons& ground, const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void marketStall(Emit& e, double width, double depth, int index, Rng& rng, const Rules* rules = nullptr);  // rules: some of its counters are other races' (Rules::traders)
void keepStall(Emit& e, const StallKeeper& own, double x, double y, double z, double way, Rng& rng);
// A hanging or climbing plant from the jungle plant library (SM_*), `length` metres long.
void hangingPlant(Emit& e, double x, double y, double z, double yaw, double length, Rng& rng);
// The green of the streets (CityDistrictGreen.cpp). overgrowLots gives up a few old houses before the fronts are composed;
// growGreen comes after the streets are dressed and plants round what stands there.
void overgrowLots(const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void dressGarden(const Lot& lot, Output& out, std::uint64_t seed);
void growGreen(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
void dressStreet(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out,
                 std::uint64_t seed);

/** A pavement along one side of a street's stretch, as whole flags of up to 6 m. `open(s)` says whether there is room for one there: where another street
    comes in, the kerb swings round and drops (DX_PavementEnd_A at the far end, _B at the near one), at the very place, so that two pavements that
    meet make one round corner. `first` and `last`: whether the street itself begins and ends with this stretch. */
template <typename Near, typename Open>
void layPavement(Emit& e, Rng& rng, double len, double side, double kerb, double wide, bool first, bool last, const Near& near, const Open& open) {
    constexpr double kStep = 0.5;
    const double swing = wide;  // as far along as it goes in
    const double turn = side > 0.0 ? 0.0 : 180.0;  // local -Y of a piece faces the road
    const auto edge = [&](double in, double out_) {  // where it stops being open, to a centimetre or two
        for (int i = 0; i < 5; ++i) {
            const double mid = (in + out_) * 0.5;
            (open(mid) ? in : out_) = mid;
        }
        return in;
    };
    double s = 0.0;
    while (s < len) {
        if (!open(s) || !near(s)) {
            s += kStep;
            continue;
        }
        const bool swingIn = s > 0.0 ? !open(s - kStep) : first;
        double from = s > 0.0 && swingIn ? edge(s, s - kStep) : s;
        double to = s;
        while (to < len && open(to) && near(to)) {
            to = std::min(to + kStep, len);
        }
        const double next = to;
        const bool stopped = !open(to);
        const bool swingOut = stopped || (to >= len && last);
        if (stopped) {
            to = edge(std::max(to - kStep, from), to);
        }
        const double ends = (swingIn ? swing : 0.0) + (swingOut ? swing : 0.0);
        if (to - from > ends) {  // the piece with its end at +x is the near one on the other side
            if (swingIn) {
                e.piece(side > 0.0 ? "DX_PavementEnd_B" : "DX_PavementEnd_A", from + swing * 0.5, side * kerb, 0.0, rng, turn, swing, wide);
                from += swing;
            }
            if (swingOut) {
                e.piece(side > 0.0 ? "DX_PavementEnd_A" : "DX_PavementEnd_B", to - swing * 0.5, side * kerb, 0.0, rng, turn, swing, wide);
                to -= swing;
            }
        }
        const int flags = std::max(1, static_cast<int>(std::ceil((to - from) / 6.0 - 1e-6)));
        const double run = (to - from) / flags;
        for (int i = 0; i < flags && run > 0.05; ++i) {
            e.piece("DX_Pavement", from + run * (i + 0.5), side * kerb, 0.0, rng, turn, run, wide);
        }
        s = std::max(next, s + kStep);
    }
}

}  // namespace colony::district
