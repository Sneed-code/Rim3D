// Internal to the district rules: geometry helpers and the lot packer (Lots.cpp).
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "ColonySim/Random.h"
#include "ColonySim/CityDistrict.h"

namespace colony::district {

inline constexpr double kStorey = 3.0;
inline constexpr double kGroundStorey = 3.6;
inline constexpr int kFinishes = 8;

std::uint64_t seedFor(std::uint64_t seed, const std::string& id);

// One of several, by weight; empty when there is nothing to choose from.
std::string choose(const std::vector<Choice>& from, Rng& rng);

struct Frame {
    double x, y, yaw, c, s;
    Frame(double ox, double oy, double yawDeg);
    Vec2 at(double lx, double ly) const;
};

struct Box {
    double cx = 0, cy = 0, ux = 1, uy = 0, hx = 0, hy = 0;
    static Box fromCentre(double cx, double cy, double yawDeg, double halfX, double halfY);
    bool overlaps(const Box& o, double slack) const;
    bool contains(double px, double py) const;
};

class BoxField {
public:
    void add(const Box& b, int tag);
    bool hits(const Box& b, int ignoreTag, double slack) const;
    bool covers(double x, double y, int ignoreTag) const;

private:
    static int key(double v);
    std::vector<Box> boxes_;
    std::vector<int> tags_;
    std::map<std::pair<int, int>, std::vector<int>> cells_;
};

Box lotBox(const Lot& l);

inline constexpr int kUnderRailTag = 7;     // in Packer::blocked(): only the world railway's viaduct is over it

inline constexpr double kArcadeDeep = 3.0;  // the covered walk at the foot of a building, street to shopfront (core_kit.py arcade)

// A plot of the city plan that gets a building of its own (CityDistrictEstates.cpp).
struct Site {
    std::string id;
    const BuildingRule* rule = nullptr;
    double x = 0.0;  // the middle
    double y = 0.0;
    double yaw = 0.0;
    double w = 0.0;
    double d = 0.0;
    int storeys = 0;
    int finish = 0;
    Story story;
    Plot court;              // the open ground before it, when its rule keeps one (w > 0)
    double hidden[4] = {};  // metres of its front, right, back and left side that a neighbour covers
};

class Packer {
public:
    Packer(const Input& in, const Rules& rules, std::uint64_t seed);
    // The free plot of this size on a street, nearest to `from` within the two distances, before anything is packed. Houses
    // still fit between it and any square. It keeps that ground, and the pavement before `gate` metres of its middle clear.
    bool claim(double w, double d, double gate, Vec2 from, double nearest, double furthest, Lot& out);
    std::vector<Lot> pack();
    // The plots the district's character gives a building, grown out to their streets; before pack(), which leaves them alone.
    std::vector<Site> estates();
    // Houses along the streets between the packed city and the ring's edge (CityDistrictFar.cpp); after pack().
    void ring(std::vector<Lot>& lots);
    const BoxField& streets() const { return streets_; }
    const BoxField& blocked() const { return blocked_; }
    const BoxField& taken() const { return taken_; }
    const BoxField& gates() const { return gates_; }
    int sightCap(double x, double y) const;
    bool onWater(double x, double y) const;
    bool inWater(const Box& b) const;  // any of it: a river can run between dry corners
    double halfRoad(const Street& s) const;

private:
    bool fits(const Lot& l, int streetTag) const;
    int storeysNear(double x, double y, Rng& rng) const;
    void marchSide(const Street& s, int tag, Vec2 a, Vec2 b, bool rightSide, int segment, std::vector<Lot>& out);
    void fillBlocks(std::vector<Lot>& lots);

    const Input& in_;
    const Rules& rules_;
    std::uint64_t seed_;
    BoxField streets_;
    BoxField blocked_;
    BoxField taken_;
    BoxField gates_;
};

}  // namespace colony::district
