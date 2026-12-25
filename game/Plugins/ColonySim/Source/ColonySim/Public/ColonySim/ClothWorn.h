#pragma once

#include "ColonySim/Cloth.h"
#include "ColonySim/ClothMarks.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony::cloth {

// Clothes near the camera (docs/design/cloth.md "Worn"): every garment, by itself. A garment is not changed for it. It is seen as
// up to five shells, one round the trunk and one round each arm and leg it covers, each rolled out by the turn round its own axis
// (u) and the way along that (v) as the garment lies unworn; the shells are simulated over the moving body, and every point of the
// garment moves as far as its shell does where it lies. Coat and lining move together, so none goes through another.
// Snug cloth only wrinkles, sags and lags by a centimetre or two; hems, cuffs, coat tails, skirts and capes swing.

struct WornRule {
    std::string garment;     // the garment's mesh; '*' stands for anything
    std::string fabric;      // empty: by what it is made of (fabricOfTear)
    float below = 0.0f;      // metres over the hips under which it is loose
    bool all = true;         // or all of the mesh is loose cloth, from its own top edge down
    float widest = 1.0f;     // metres from the middle: further out is a sleeve or a hand
    bool still = false;      // never moves by itself: armour, shoes, what is as tight as skin
    bool fitted = false;     // no rule of its own: loose where its shape says so
    bool cape = false;       // hangs from the shoulders, open in front: capes, cloaks, mantles
};
COLONY_API bool readWornRules(const std::string& json, std::vector<WornRule>& out, std::string& error);
// The first rule that fits, null for none.
COLONY_API const WornRule* wornRuleFor(const std::vector<WornRule>& rules, const std::string& garment);
// The fabric of a garment by how it tears (goreshape::TearKind: 1 woven, 2 knitted, 3 leather, 4 plate); null: it does not hang.
COLONY_API const char* fabricOfTear(int tear);

struct WornPoint {
    Vec at;                  // unworn, in the garment's own space, metres, z up
    int bones[4] = {-1, -1, -1, -1};
    float weights[4] = {};
};
// A bone's way from the unworn place to the world now: three axes and a place.
struct WornBone {
    Vec x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f}, z{0.0f, 0.0f, 1.0f}, at;
};

// The body a garment is made for, unworn.
struct WornBody {
    struct Limb {
        Vec from, to;        // shoulder to wrist, hip to ankle; equal: it has none
    };
    float hips = 0.95f;
    Vec front{0.0f, -1.0f, 0.0f};
    Limb limbs[4];           // left arm, right arm, left leg, right leg
    std::vector<int8_t> part;  // for each bone the limb it belongs to, 4 the trunk, -1 none (head, hands, feet)
};

constexpr float kWornCone = 0.5f;
struct COLONY_API WornShell {
    int cols = 0, rows = 0;  // 0: nothing here
    Vec origin;              // its axis: a place on it and three directions, `z` up along it
    Vec x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f}, z{0.0f, 0.0f, 1.0f};
    float top = 0.0f, bottom = 0.0f;  // along z
    float widest = 1.0f;
    int part = 4;            // WornBody's
    float side = 0.0f;       // a limb is only where the unworn x is past this (below 0: under it), 0: anywhere
    float gap = 0.0f;        // above 0 it is open round its first column, by this much of a turn each way
    // (Of a cape `z` counts down the slope of the shoulders too: height less kWornCone of the way out.)
    bool cape = false;       // it lies over everything else, and the ground stops it
    Fit fit;
    std::vector<WornPoint> points;
    std::vector<float> reach;

    // One shell for what a rule of the list says is loose. `hips` the height of the hips unworn, for a rule that goes by them.
    static WornShell make(const std::vector<WornPoint>& garment, const WornRule& rule, float hips, int cols, int rows);
    // All shells of any garment on any body: limbs first, the trunk last. Empty where nothing can move.
    static std::vector<WornShell> dress(const std::vector<WornPoint>& garment, const WornRule& rule, const WornBody& body, int cols, int rows);
    // A cape: held on the shoulders, free under them on any body, open where it has no cloth.
    static WornShell hang(const std::vector<WornPoint>& garment, const WornBody& body, int cols, int rows);
    // How far apart its columns are, of a turn, and which is beside another.
    float turnOf(int column) const { return gap > 0.0f ? gap + (1.0f - 2.0f * gap) * static_cast<float>(column) / static_cast<float>(cols - 1) : static_cast<float>(column) / static_cast<float>(cols); }
    int beside(int column) const { return gap > 0.0f ? (column < 0 ? 0 : column >= cols ? cols - 1 : column) : (column + cols) % cols; }
    // Where the body has it now.
    void carry(const std::vector<WornBone>& bones, std::vector<Vec>& out) const;
    // Where a point of the garment lies on it: false where it is not on it. What ClothWorn.hlsl does.
    bool where(const Vec& unworn, float& u, float& v) const;

private:
    // From the points in the shell's own frame: `radius` innermost, held at each column's top edge.
    static bool roll(const std::vector<WornPoint>& own, WornShell& out, std::vector<float>& edgeTop, std::vector<float>& edgeLow);
};
// What tore and wore a garment, as ClothDamage.hlsl reads it from the picture of marks: kDamageMarks times two points of four numbers.
constexpr int kDamageMarks = 16;
constexpr int kMarkRows = 63;
struct WornDamage {
    std::vector<ClothMark> marks;
    std::vector<Vec> spots;  // where a mark is known to lie, unworn, by the blood round it; {0, 0, 0} or none: somewhere on its place
    float wear = 0.0f;       // 0 whole to 1 in tatters: thin knees and elbows, frayed hems
    uint32_t seed = 0;
};
COLONY_API std::vector<float> damageTexels(const std::vector<WornPoint>& garment, const WornBody& body, const WornDamage& damage);

// The shell a point of the garment moves with (-1 none) and where on it: the first of `shells` it lies on.
COLONY_API int wornShellAt(const std::vector<WornShell>& shells, const Vec& unworn, float& u, float& v);
// Which parts of the body a garment covers, a bit each: what is worn under it is held down there.
COLONY_API int wornCovers(const std::vector<WornPoint>& garment, const WornBody& body);
// A value of the shell's grid at (u, v), round the body.
COLONY_API Vec wornAt(const WornShell& shell, const std::vector<Vec>& grid, float u, float v);
// How far each point's outward direction turned from `carried` to `now`.
COLONY_API void wornTurns(const WornShell& shell, const std::vector<Vec>& carried, const std::vector<Vec>& now, std::vector<Vec>& out);
// One garment while it is simulated: its shells over the body as that moves.
class COLONY_API WornCloth {
public:
    // `under`: a bit for each part of the body (WornBody's, 16 the trunk) where something is worn over it: held down there.
    void start(const std::vector<WornShell>* shells, const Fabric& fabric, int under = 0);
    void clear() { *this = WornCloth(); }
    bool any() const { return shells_ != nullptr && !shells_->empty(); }
    const std::vector<WornShell>& shells() const { return *shells_; }

    // `bones` where the body has it at the end of this time. `own` the wearer's body, which what swings lies on, `others` everybody and
    // everything else that brushes past, `ground` what it stands on. `coarse`: half as often, for those further off.
    void step(const std::vector<WornBone>& bones, const Wind& wind, const std::vector<Capsule>& own, const std::vector<Capsule>& others, float wet, float seconds,
              float time, bool coarse, const Plane* ground = nullptr);
    // A blow or a bullet, from the next step on. World, m/s.
    void knock(const Vec& at, const Vec& speed, float radius);
    // It hangs still on somebody who stands still in still air: the last step did nothing and cost nothing.
    bool asleep() const { return asleep_; }

    // How far each point of a shell moved from where the body carries it, and how its outward direction turned.
    const std::vector<Vec>& off(int shell) const { return parts_[static_cast<size_t>(shell)].off; }
    const std::vector<Vec>& turns(int shell) const { return parts_[static_cast<size_t>(shell)].turns; }
    // How much shorter it is there than it was cut, round and down, and how far askew: what stands up in wrinkles (ClothFolds.hlsl).
    const std::vector<Vec>& pushed(int shell) const { return parts_[static_cast<size_t>(shell)].pushed; }
    // From one wrinkle to the next, metres, by the fabric.
    float wave() const { return wave_; }
    // The same for a point of the garment.
    Vec moveOf(const Vec& unworn) const;

private:
    struct Part {
        Sheet sheet;
        std::vector<Vec> carried, before, off, turns, pushed, cut;
        bool loose = false;  // it swings, so the body's own shapes stop it
        float widest = 0.0f;
        float span = 0.0f;
    };
    struct Knock {
        Vec at, speed;
        float radius = 0.0f;
    };
    const std::vector<WornShell>* shells_ = nullptr;
    std::vector<Part> parts_;
    std::vector<Knock> knocks_;
    std::vector<Capsule> ownWas_, othersWas_;  // the bodies a step ago
    float calm_ = 0.0f, wave_ = 0.03f;
    bool started_ = false, asleep_ = false;
};
// Three numbers of -1 to 1 in one that a picture of floats keeps exactly.
COLONY_API float wornPack(const Vec& turn);

}  // namespace colony::cloth
