#pragma once

#include "ColonySim/Api.h"
#include <cstdint>
#include <string>
#include <vector>

namespace colony::urbstreet {

struct COLONY_API Vec3 {
    double x_, y_, z_;
};

enum class Layer { Site, Floor, Cell, Flight, Dressing, Shell, Roof };

struct COLONY_API Piece {
    const char* mesh_;
    const char* part_;
    Layer layer_;
    int level_;
    Vec3 position_;
    int yaw_;
    Vec3 tint_;
    int hp_, maxHp_, parent_;
    Vec3 size_;
    int otherSupport_ = -1;
    int thirdSupport_ = -1;
    int fourthSupport_ = -1;
    double fireRate_ = 0;
};

struct COLONY_API Building {
    std::uint64_t seed_;
    int originX_, width_, depth_, storeys_, setback_;
    double grime_;
    std::vector<Piece> pieces_;
};

struct COLONY_API Street {
    std::uint64_t seed_;
    std::vector<Building> buildings_;
};

struct COLONY_API Damage {
    int index_, hp_;
    bool operator==(const Damage&) const = default;
};

struct COLONY_API Save {
    std::uint64_t seed_;
    std::vector<Damage> damage_;
};

COLONY_API Street generate(std::uint64_t seed);
COLONY_API bool hit(Street& street, int index, int amount);
COLONY_API Save save(const Street& street);
COLONY_API bool restore(const Save& data, Street& output);
COLONY_API std::string toJson(const Street& street);
COLONY_API std::string toJson(std::uint64_t seed);

// Neighbours in fire order. The host schedules ignition and deals damage.
COLONY_API std::vector<int> fireTargets(const Street& street, int index);
COLONY_API double flammability(const Piece& piece);
COLONY_API bool burntOut(const Building& building);

}  // namespace colony::urbstreet
