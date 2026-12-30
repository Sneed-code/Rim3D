#pragma once

#include "ColonySim/Cloth.h"

#include <string>
#include <vector>

namespace colony::cloth {

// Loose clothes near the camera (docs/design/cloth.md "Worn"): capes, coat tails, skirts, sashes. A garment is not changed for it.
// Its loose part is seen as one shell round the body, rolled out by the turn round the upright axis (u) and the height (v) as
// the garment lies unworn; the shell is simulated over the moving body, and every point of the garment moves as far as the shell does
// where it lies. Coat and cape and lining move together, so none goes through another.

struct WornRule {
    std::string garment;     // the garment's mesh; '*' stands for anything
    std::string fabric;
    float below = 0.0f;      // metres over the hips under which it is loose
    bool all = true;         // or all of the mesh is loose cloth, from its own top edge down
    float widest = 1.0f;     // metres from the middle: further out is a sleeve or a hand
};
COLONY_API bool readWornRules(const std::string& json, std::vector<WornRule>& out, std::string& error);
COLONY_API const WornRule* wornRuleFor(const std::vector<WornRule>& rules, const std::string& garment);

struct WornPoint {
    Vec at;                  // unworn, in the garment's own space, metres, z up
    int bones[4] = {-1, -1, -1, -1};
    float weights[4] = {};
};
// A bone's way from the unworn place to the world now: three axes and a place.
struct WornBone {
    Vec x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f}, z{0.0f, 0.0f, 1.0f}, at;
};

struct COLONY_API WornShell {
    int cols = 0, rows = 0;  // 0: nothing loose
    float middleX = 0.0f, middleY = 0.0f, top = 0.0f, bottom = 0.0f, widest = 1.0f;
    std::vector<WornPoint> points;
    std::vector<float> reach;

    // `hips` the height of the hips unworn, for a rule that goes by them.
    static WornShell make(const std::vector<WornPoint>& garment, const WornRule& rule, float hips, int cols, int rows);
    // Where the body has it now.
    void carry(const std::vector<WornBone>& bones, std::vector<Vec>& out) const;
    // Where a point of the garment lies on it: false where it is not loose. What ClothWorn.hlsl does.
    bool where(const Vec& unworn, float& u, float& v) const;
};
// A value of the shell's grid at (u, v), round the body.
COLONY_API Vec wornAt(const WornShell& shell, const std::vector<Vec>& grid, float u, float v);
// How far each point's outward direction turned from `carried` to `now`.
COLONY_API void wornTurns(const WornShell& shell, const std::vector<Vec>& carried, const std::vector<Vec>& now, std::vector<Vec>& out);
// Three numbers of -1 to 1 in one that a picture of floats keeps exactly.
COLONY_API float wornPack(const Vec& turn);

}  // namespace colony::cloth
