#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Film.h"
#include "ColonySim/Solids.h"
#include "ColonySim/TalkScene.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Sim;

// A scene's stage on the map: where its 0, 0, 0 is (map metres and height) and which way its x points; y goes to the side `side` says.
struct StageFrame {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    int level = 0;
    float ax = 1.0f;
    float ay = 0.0f;
    float side = 1.0f;

    FilmVec toStage(float wx, float wy, float wz) const {
        const float dx = wx - x;
        const float dy = wy - y;
        return FilmVec{dx * ax + dy * ay, side * (dy * ax - dx * ay), wz - z};
    }
    // The x and y of the result are map metres, z the height.
    FilmVec toMap(const FilmVec& at) const { return FilmVec{x + at.x * ax - side * at.y * ay, y + at.x * ay + side * at.y * ax, z + at.z}; }
};

// The map's own shapes round a stage, as a camera meets them (docs/design/scenes.md "What is in the way"): walls and rock, the
// measured pieces of every building, trunks and leaves, ceilings and the ground. Read once when made; the map may not change while it is used.
class COLONY_API TalkMapSight : public FilmSight {
public:
    TalkMapSight(const Sim& sim, const StageFrame& frame, float reachM = 14.0f, const std::vector<Entity>& without = {});
    bool blocked(const FilmVec& at, float r) const override;
    bool clear(const FilmVec& a, const FilmVec& b, float r) const override;

private:
    struct Cell {
        float ground = 0.0f;
        float top = -1000.0f;     // solid up to here
        float ceiling = 1000.0f;  // and from here on
        int first = 0;            // in `near_`: plates, trunks and crowns that reach into the cell
        int count = 0;
        bool inside = false;      // on the map
    };
    struct Round {  // an upright ellipsoid (leaves) or a column (a trunk: `tall` 0)
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float wide = 0.0f, tall = 0.0f;
        float zMax = 0.0f;
    };
    bool hitsAt(float x, float y, float z, float r) const;
    const Cell* cellAt(int x, int y) const;

    StageFrame frame_;
    int minX_ = 0, minY_ = 0, size_ = 0;
    std::vector<Cell> cells_;
    std::vector<int> near_;  // >= 0: a plate; < 0: round (-1 - index)
    std::vector<SolidPlate> plates_;
    std::vector<float> plateGround_;
    std::vector<Round> rounds_;
};

// Who stands where for the talk begun last (Sim::startTalk).
struct TalkStaging {
    struct Person {
        std::string key;
        Entity pawn = kNoEntity;
        float toX = 1.0f;  // the way it faces
        float toY = 0.0f;
    };
    std::string scene;
    std::vector<Person> people;  // the player's character first
    float markX = 0.0f;          // where the player stands while they talk, map metres
    float markY = 0.0f;
    int level = 0;
    bool walk = false;           // it was put `from` the mark, to walk in
    int unsure = 0;              // shots no clear view was found for
    int64_t holdUntil = 0;       // the others stay where they are up to this step, while the player walks in
};

// The body of a pawn for a talk, at its place on the map.
COLONY_API TalkBody talkBodyOf(const Sim& sim, Entity pawn, const StageFrame& frame, const std::string& key);
// Everybody else within `reachM` of the stage's middle.
COLONY_API std::vector<TalkBody> talkBystanders(const Sim& sim, const StageFrame& frame, const std::vector<Entity>& cast, float reachM = 9.0f);

}  // namespace colony
