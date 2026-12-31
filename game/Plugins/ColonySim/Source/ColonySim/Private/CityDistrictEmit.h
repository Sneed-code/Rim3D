// Internal: places kit pieces in a lot's or lane's local frame.
#pragma once

#include <algorithm>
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

    void person(const std::string& action, double lx, double ly, double z, double yaw, Rng& rng) {
        const Vec2 p = f_.at(lx, ly);
        out_.people.push_back({static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(z),
                               static_cast<float>(f_.yaw + yaw), action, rng.next()});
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
void ageThings(const Rules& rules, Output& out);
// The second floor over the streets (CityDistrictLayers.cpp); when everything else stands.
void hangMainSigns(const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void layRaisedFloor(const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
// Buildings by rule (CityDistrictEstates.cpp).
void raiseBuilding(const Site& site, Output& out, std::uint64_t seed);
// One thing with its lamp and whoever uses it. `turn`: the way its front looks (CityDistrictThings.cpp).
void dressPut(Emit& e, const Dressing& t, double x, double y, double z, double turn, Rng& rng);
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
void dressCommons(const Commons& ground, const Input& in, Output& out, std::uint64_t seed);
void dressRingway(const Commons& ground, const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void marketStall(Emit& e, double width, double depth, int index, Rng& rng);
// A hanging or climbing plant from the jungle plant library (SM_*), `length` metres long.
void hangingPlant(Emit& e, double x, double y, double z, double yaw, double length, Rng& rng);
// The green of the streets (CityDistrictGreen.cpp). overgrowLots gives up a few old houses before the fronts are composed;
// growGreen comes after the streets are dressed and plants round what stands there.
void overgrowLots(const Input& in, const Rules& rules, Output& out, std::uint64_t seed);
void dressGarden(const Lot& lot, Output& out, std::uint64_t seed);
void growGreen(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);
void dressStreet(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out,
                 std::uint64_t seed);

}  // namespace colony::district
