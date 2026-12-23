#pragma once

// RiverKit: river water physics for games, on a square grid. Plain C++20, no engine, no dependencies.
// Copy this folder (RiverKit.h, RiverKit.cpp, README.md, LICENSE.md) into any C++ or Unreal project.
// Ideas ported from "Sierra Water" by Rehan (https://patch.gg/rehan/sierra-water, MIT); see README.md and LICENSE.md.
//
// Five independent parts, each usable alone:
//   1. solveCurrents   the river's depth-averaged current routed round anything standing in it (jets in gaps, slack
//                      water behind piers), from the current it would have with nothing in it.
//   2. surfaceRelief   standing waves on the surface: the pile-up in front of an obstacle, the dip behind it, standing
//                      waves over fast shallow water, and how churned (foamy) the water is.
//   3. Shedding        the vortex street behind each obstacle (alternate swirls at Strouhal 0.21), as swirl positions for
//                      a ripple or decal system and as a velocity kick for floating things.
//   4. Ripples         a small live wave field: rings and wakes that spread, bounce off banks, drift downstream with
//                      the current and calm in churned water.
//   5. HullRide        how a floating body (a boat, a crate, a log) rides the surface: heave, pitch and roll from
//                      probes round its hull through a damped spring that never pops.
//
// Units: metres, seconds, metres per second. Grids are row major (index = y * nx + x), cell (0, 0) spans [0, cell) in
// both axes, positions are in metres from the grid's corner.
// solveCurrents uses only +, -, *, / and sqrt, so its result is the same on every compiler and platform (lockstep and
// replay safe). The other parts use sin/cos/exp and are meant for what is drawn.

#include <cstddef>
#include <cstdint>
#include <vector>

#ifndef RIVERKIT_API
#if __has_include("ColonySim/Api.h")
// Built inside Rim3D's ColonySim plugin: exported from its DLL like the rest of the sim. Any other project: nothing.
#include "ColonySim/Api.h"
#define RIVERKIT_API COLONY_API
#else
#define RIVERKIT_API
#endif
#endif

namespace riverkit {

inline constexpr float kGravity = 9.81f;

// What every part reads about the river.
struct RIVERKIT_API Field {
    int nx = 0;
    int ny = 0;
    float cell = 1.0f;          // metres a cell
    std::vector<float> depth;   // water over the bed, metres; 0 or less: dry
    std::vector<uint8_t> solid; // 1: stands in the water and stops it (rock, pier, wall). Optional (empty: none)
    std::vector<float> vx;      // the current, m/s (solveCurrents fills these)
    std::vector<float> vy;

    void resize(int width, int height, float cellMetres);
    size_t size() const { return static_cast<size_t>(nx) * static_cast<size_t>(ny); }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < nx && y < ny; }
    size_t at(int x, int y) const { return static_cast<size_t>(y) * static_cast<size_t>(nx) + static_cast<size_t>(x); }
    bool wet(int x, int y) const;
    // Bilinear current at a point (m/s), with no flow through dry or solid cells.
    void currentAt(float x, float y, float& outVx, float& outVy) const;
};

// ---------------------------------------------------------------------------------------------------------------------
// 1. Currents
//
// Sierra Water splits a river's discharge across each section by conveyance (deep, smooth water carries more) and
// smooths it along streamlines. On a general grid the same idea is: keep the river's own current where nothing is in
// the way, and correct it by the least change, weighted by conveyance, that carries no water through banks or
// obstacles and loses none on the way. The correction is a potential solved by over-relaxed Gauss-Seidel, so water
// squeezes through gaps faster, slows in the lee of a pier and turns round islands.
struct CurrentOptions {
    int iterations = 200;       // fixed, so the result is a pure function of the input
    float overRelax = 1.85f;    // SOR factor
    float minDepth = 0.05f;     // thinner water counts as this deep
    float maxSpeed = 6.0f;      // m/s, a jet never runs faster
    bool openEdges = true;      // water leaves and enters through the grid's edges (a river crossing the map)
};
// `base` is the current each wet cell would have with nothing in the river (m/s; e.g. along the channel, fastest in
// the middle). `roughness` (optional, 1 = clean bed) slows its cell. Writes field.vx / field.vy.
RIVERKIT_API void solveCurrents(Field& field, const std::vector<float>& baseVx, const std::vector<float>& baseVy,
                                const CurrentOptions& options = {}, const std::vector<float>* roughness = nullptr);

// The same, for a river whose current was designed (a map generator's, an artist's flow map) and should stay exactly as
// it is wherever nothing stands in it: the current is `base` plus the change the solids make (a solve with them minus a
// solve without them). Solid cells must still carry the depth they would have without the obstacle. Two solves.
RIVERKIT_API void solveCurrentsAround(Field& field, const std::vector<float>& baseVx, const std::vector<float>& baseVy,
                                      const CurrentOptions& options = {}, const std::vector<float>* roughness = nullptr);

// ---------------------------------------------------------------------------------------------------------------------
// 2. Surface relief (standing waves) and churn
//
// Per wet cell: the height of the surface above or below its still level (metres) and how churned it is (0 calm, 1
// white water). Sierra's pieces: a bow pile-up worth the stagnation head U^2 / 2g where the current meets an
// obstacle, a dip in its lee, standing waves of the Froude number over fast shallow water, and turbulence that grows
// with the Froude number and in wakes. All of it stands still while the water runs through it.
struct ReliefOptions {
    float bowScale = 1.2f;      // times the stagnation head
    float leeScale = 0.6f;
    float maxRise = 0.32f;      // metres (Sierra's clamp)
    float maxDip = 0.21f;
    float standingScale = 1.0f;
    float minWavelength = 2.5f; // in cells: shorter standing waves would alias on the grid
};
struct Relief {
    std::vector<float> height;  // metres above (below) still water
    std::vector<float> churn;   // 0..1
};
RIVERKIT_API void surfaceRelief(const Field& field, Relief& out, const ReliefOptions& options = {});

// ---------------------------------------------------------------------------------------------------------------------
// 3. Vortex shedding
//
// Each obstacle (a solid island of at most `maxCells` cells, touched by water) sheds swirls alternately from each side
// at f = St * U / d (St 0.21, Tang et al. 2025 via Sierra Water), which ride downstream at about 0.85 U and fade over
// some diameters. Rebuild after solveCurrents; advance every frame.
struct Swirl {
    float x = 0.0f;       // metres
    float y = 0.0f;
    float radius = 0.0f;  // metres
    float strength = 0.0f;  // 0..1, fading with age
    int spin = 1;         // +1 anticlockwise, -1 clockwise
};
class RIVERKIT_API Shedding {
public:
    struct Obstacle {
        float x = 0.0f, y = 0.0f;  // centre, metres
        float diameter = 0.0f;     // across the current, metres
        float ux = 0.0f, uy = 0.0f;  // unit direction of the oncoming current
        float speed = 0.0f;        // m/s oncoming
        double phase = 0.0;        // in half periods: a swirl leaves at every whole number
    };
    float strouhal = 0.21f;
    float carry = 0.85f;      // swirls travel at this share of the current
    float lifeDiameters = 6.0f;
    int maxCells = 64;
    float minSpeed = 0.15f;

    void build(const Field& field);
    void advance(float dt);
    // The swirls alive now (oldest first per obstacle).
    void swirls(std::vector<Swirl>& out) const;
    // The swirls' sideways push on the current at a point (m/s), for floating things.
    void velocityAt(float x, float y, float& dvx, float& dvy) const;
    const std::vector<Obstacle>& obstacles() const { return obstacles_; }

private:
    std::vector<Obstacle> obstacles_;
};

// ---------------------------------------------------------------------------------------------------------------------
// 4. Ripples
//
// Sierra's live wave layer: the linearised shallow-water wave equation (wave speed sqrt(g h), harmonic depths across
// faces, banks and obstacles closed), stepped at a fixed rate, damped more in churned water, and carried downstream
// semi-Lagrangian by the current. Disturbances are mass-conserving (a dip with a rim), so nothing raises the river.
// Only rows with live waves cost anything.
class RIVERKIT_API Ripples {
public:
    float stepHz = 32.0f;
    float drag = 0.64f;          // 1/s in calm water
    float churnDrag = 1.3f;      // more in white water
    float maxHeight = 0.35f;     // metres

    void reset(const Field& field);
    // A splash, a paddle, a body moving: `strength` metres at the centre, `radius` metres.
    bool disturb(const Field& field, float x, float y, float strength, float radius);
    // Advances by dt (any frame time; steps at stepHz). `churn` optional (Relief::churn).
    void advance(const Field& field, float dt, const std::vector<float>* churn = nullptr);
    float heightAt(float x, float y, const Field& field) const;
    const std::vector<float>& height() const { return height_; }
    bool active() const { return first_ <= last_; }

private:
    std::vector<float> height_, rate_, tempHeight_, tempRate_;
    float clock_ = 0.0f;
    int first_ = 1, last_ = 0;  // rows with waves
};

// ---------------------------------------------------------------------------------------------------------------------
// 5. Hull ride
//
// A floating body samples the surface at seven probes (bow, stern, two fore/aft quarter points, port, starboard and
// the middle), weights them into a waterplane and lets heave, pitch and roll follow it through a damped spring solved
// exactly for a target moving at a steady rate (Sierra's hullMotion), so a frame-rate hitch never kicks it.
class RIVERKIT_API DampedAxis {
public:
    DampedAxis() = default;
    DampedAxis(float omega, float damping) : omega_(omega), damping_(damping) {}
    // Moves `position` toward `target` over dt; dt 0 snaps.
    float step(float position, float target, float dt);

private:
    float omega_ = 9.0f, damping_ = 6.5f;
    float previous_ = 0.0f, velocity_ = 0.0f;
};

struct HullShape {
    float halfLength = 0.9f;   // bow to the middle, metres
    float quarter = 0.45f;     // the fore/aft quarter probes
    float halfBeam = 0.35f;    // middle to the side
    float freeboard = 0.0f;    // metres the deck rides above the mean waterline
};
struct HullPose {
    float heave = 0.0f;  // metres above still water
    float pitch = 0.0f;  // radians, bow up positive
    float roll = 0.0f;   // radians, starboard down positive
};
class RIVERKIT_API HullRide {
public:
    // A surface: height of the water above still level at (x, y), metres.
    using Surface = float (*)(void* user, float x, float y);
    HullRide();
    HullRide(float heaveOmega, float heaveDamping, float pitchOmega, float pitchDamping, float rollOmega, float rollDamping);
    // The body at (x, y) facing `yaw` (radians, 0 along +x); dt 0 snaps to the surface.
    HullPose update(const HullShape& hull, float x, float y, float yaw, float dt, Surface surface, void* user);
    const HullPose& pose() const { return pose_; }

private:
    DampedAxis heave_, pitch_, roll_;
    HullPose pose_;
};

// ---------------------------------------------------------------------------------------------------------------------
// Wind chop: a few long-crested waves from the wind's direction (crests sharpened like Sierra's shallow orbit), the
// same formula a water shader can use so floating bodies ride what is drawn. Metres.
RIVERKIT_API float windChop(float x, float y, float time, float windX, float windY);

}  // namespace riverkit
