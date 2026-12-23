#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {

class DefDatabase;

// The guns of a big ship (docs/design/imperial-ship.md): turning, aiming, loading and firing. Everything is in the
// ship's own frame, in metres: x to port, y from the bow aft, z up. Whoever flies the ship turns world places into
// it and back. Guns, masts, domes and panels can be shot off; the hull itself takes no harm. The battery needs no map and no random numbers: the same targets always give the same shots.
struct ShipPoint {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// One kind of gun (def kind "ShipGuns"). Loading times and shell come from the RimWorld turret gun it is `like`.
struct ShipGunKind {
    std::string defName;
    std::string projectile;
    double shellSpeed = 1.0;  // metres a step
    double warmup = 0.0;      // steps from being on target to the first shot
    double cooldown = 0.0;    // steps after the last shot of a burst
    double burstGap = 0.0;
    int burst = 1;
    double turnSpeed = 0.0;  // degrees a step
    double tiltSpeed = 0.0;
    double recoil = 0.0;  // metres a barrel slides back
    double range = 0.0;
    ShipPoint yawPivot;
    ShipPoint pitchPivot;
    std::vector<ShipPoint> muzzles;  // from the pitch pivot, one for each barrel
};

// Where one gun sits (def kind "Ships", "guns").
struct ShipGunMount {
    std::string name;
    size_t kind = 0;
    ShipPoint at;
    double turn[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};  // from the gun's frame to the ship's
    double size = 1.0;
    double yawMin = 0.0;  // degrees; 0 points along the gun's own -y
    double yawMax = 0.0;
    double pitchMin = 0.0;  // up is positive
    double pitchMax = 0.0;
};

struct ShipTarget {
    ShipPoint at;
    ShipPoint velocity;  // metres a step, relative to the ship
};

struct ShipBarrelState {
    double wait = 0.0;    // steps until the next thing happens
    int left = 0;         // shots left in this burst
    double recoil = 0.0;  // metres back right now, before the mount.s size
};

// What the drawing needs to know about one gun.
struct ShipGunState {
    double yaw = 0.0;
    double pitch = 0.0;
    bool hasTarget = false;
    bool turning = false;   // play the turning sound
    bool onTarget = false;  // pointing right, in range, nothing of the ship in the way
    ShipTarget target;
    std::vector<ShipBarrelState> barrels;
};

struct ShipShot {
    size_t gun = 0;
    size_t barrel = 0;
    ShipPoint from;
    ShipPoint direction;  // length 1
};

// Something on the outside that can be shot off: first every gun, in the guns' order, then the loose pieces.
struct ShipHullPart {
    std::string piece;  // the model's piece, or the gun kind
    bool gun = false;   // then its number is the gun's
    ShipPoint at;
    double turn[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    double size = 1.0;
    bool mirror = false;  // x turned round before the rest
    ShipPoint lo;         // its measured box, in its own frame
    ShipPoint hi;
    double maxHealth = 1.0;
    double health = 1.0;
    // Half gone: draw it sparking and smoking. Broken: it has come off and falls (Unreal throws it), a gun is out for good.
    bool sparking() const { return health > 0.0 && health <= maxHealth * 0.5; }
    bool broken() const { return health <= 0.0; }
};

// Where a model stands in the ship: its own point p is at `at` + `turn` p. Size and mirroring are inside `turn`.
struct COLONY_API ShipFrame {
    double turn[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    ShipPoint at;
    ShipPoint point(const ShipPoint& p) const;
};

// The pieces a gun's model comes in, each turning on the one before. A gun without a turning mount has only Base and Barrel.
enum class ShipGunPiece { Base, Yaw, Pitch, Barrel };

// What a shot at the ship met first.
struct ShipHit {
    enum class What { Nothing, Hull, Part };
    What what = What::Nothing;
    size_t part = 0;
    bool broke = false;  // this shot took it off
    ShipPoint at;
};

class COLONY_API ShipBattery {
public:
    // Reads the ship from the "Ships" defs. False, with the reason in `error`, when something is missing.
    bool load(const DefDatabase& defs, const std::string& shipName, std::string& error);

    size_t gunCount() const { return mounts_.size(); }
    const ShipGunMount& mount(size_t gun) const { return mounts_[gun]; }
    const ShipGunKind& kindOf(size_t gun) const { return kinds_[mounts_[gun].kind]; }
    const ShipGunState& state(size_t gun) const { return states_[gun]; }

    // Where the shell leaves and which way, for a gun turned to `yaw` and `pitch`.
    ShipShot shotAt(size_t gun, size_t barrel, double yaw, double pitch) const;

    // Where a piece of the gun's model stands right now, barrels slid back by their recoil.
    ShipFrame frameOf(size_t gun, ShipGunPiece piece, size_t barrel = 0) const;

    // True when the gun could hit this target after turning: inside its limits and range, hull not in the way.
    bool canHit(size_t gun, const ShipTarget& target) const;

    // Give every gun the nearest target it can hit; guns with none hold their fire and swing back to rest.
    void engage(const std::vector<ShipTarget>& targets);
    void engage(size_t gun, const std::vector<ShipTarget>& targets);
    // Every gun as it was in a save. False when the ship has other guns now.
    bool restoreGuns(const std::vector<ShipGunState>& guns);
    void aim(size_t gun, const ShipTarget& target);
    void ceaseFire(size_t gun);

    size_t partCount() const { return parts_.size(); }
    const ShipHullPart& part(size_t index) const { return parts_[index]; }
    // Where the part's own model stands (a gun's: its Base), and the middle of the part.
    ShipFrame partFrame(size_t index) const;
    ShipPoint partMiddle(size_t index) const;
    // A shot at the ship: hurts the first loose part in its way, or stops at the hull.
    ShipHit shootAt(const ShipPoint& from, const ShipPoint& direction, double length, double damage);
    // A blast hurts every part it reaches. Returns the parts it took off.
    std::vector<size_t> blast(const ShipPoint& at, double radius, double damage);
    // Puts a part back as new (a refit, or loading a save with setHealth).
    void setHealth(size_t part, double health);

    // One sim step: turn, load, fire. Shots of this step are in shots(). Moving targets are moved along.
    void step();
    const std::vector<ShipShot>& shots() const { return shots_; }

    // True when a line from `from` along `direction` meets the ship itself within `length` metres.
    bool hullInTheWay(const ShipPoint& from, const ShipPoint& direction, double length) const;

private:
    struct Box {
        ShipPoint lo;
        ShipPoint hi;
    };
    // The yaw and pitch that hit the target, allowing for its movement while the shell flies.
    bool solve(size_t gun, const ShipTarget& target, double& yaw, double& pitch) const;

    std::vector<ShipGunKind> kinds_;
    std::vector<ShipGunMount> mounts_;
    std::vector<ShipGunState> states_;
    std::vector<Box> blocks_;
    std::vector<ShipShot> shots_;
    std::vector<ShipHullPart> parts_;
};

}  // namespace colony
