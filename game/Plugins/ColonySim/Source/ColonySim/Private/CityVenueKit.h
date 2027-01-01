// Internal: what every venue's rules share. Local frame: origin in the middle of its ground, x along the front, -Y towards the street.
#pragma once

#include "CityDistrictEmit.h"
#include "ColonySim/CityVenues.h"

#include <cmath>
#include <string>
#include <vector>

namespace colony::district {

struct VenueSite {
    const Venue& venue;
    const VenueInfo& info;
    const Input& in;
    Output& out;
    Emit e;
    std::uint64_t seed;

    Rng stream(const char* what) const { return Rng(seedFor(seed, venue.id + "." + what)); }  // each list of pieces has its own
    // Open paving, the wet flagstones of the squares.
    void paving(double x0, double x1, double y0, double y1);
    // Pieces of `step` metres side by side from a to b, looking to the right of the way from a to b; `pick` names piece number i of n.
    template <typename Pick>
    void run(Vec2 a, Vec2 b, double step, double z, Rng& rng, Pick pickPiece) {
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        const int n = std::max(1, static_cast<int>(std::lround(len / step)));
        const double yaw = std::atan2(b.y - a.y, b.x - a.x) * kDeg;
        for (int i = 0; i < n; ++i) {
            const std::string name = pickPiece(i, n);
            if (!name.empty()) {
                const double t = (i + 0.5) / n;
                Instance& p = e.piece(name, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, z, rng, yaw, len / n / step);
                p.lit = chance(rng, 0.65) ? 0.5f : 0.12f;
            }
        }
    }
    // Whether something r metres wide fits there: no raised road's pier in the way.
    bool clear(double x, double y, double r) const;
    void palm(double x, double y, Rng& rng);
    void stringLamps(Vec2 a, double za, Vec2 b, double zb, double sag, Rng& rng);
};

void dressStadium(VenueSite& s);
void dressGarrison(VenueSite& s);
void dressBarracks(VenueSite& s);  // the rooms inside it, and what its people do where
void dressStation(VenueSite& s);
void dressPreset(VenueSite& s);

// Streets end at a venue's ground, and no tower stands on it.
void clearVenues(Input& in);
void dressVenues(const Input& in, Output& out, std::uint64_t seed);
// The storeys nobody can go to over a pre-made building (Venue::over): a tower's mass by the rules every other tower is built by.
void raiseOverVenues(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed);

}  // namespace colony::district
