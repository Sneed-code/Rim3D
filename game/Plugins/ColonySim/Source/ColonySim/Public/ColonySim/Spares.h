#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Map.h"

#include <functional>
#include <utility>

namespace colony {

class Things;

// What the player's spells and moves leave alone (sneed 2026-12-29: "a friendly toggle (or structural toggle) in some settings somewhere
// to minimize collateral (this applies to all of these abilities)"; docs/design/abilities.md "Friends and buildings"). One rule for
// all of them: each asks here before it hurts, pushes, freezes or lights somebody or something. It holds for whoever fights on the player's
// side; an enemy's spells spare nobody.
class COLONY_API Spares {
public:
    explicit Spares(const Things& things, const Map& map) : things_(things), map_(map) {}
    // Whether they fight on the player's side; whether `one` is no enemy of theirs (nor whom they are fighting).
    void setSide(std::function<bool(Entity)> hook) { side_ = std::move(hook); }
    void setFriend(std::function<bool(Entity by, Entity one)> hook) { friend_ = std::move(hook); }

    bool friends = true;  // people and animals who are no enemies
    bool built = false;   // buildings, whoever's, and what lies about

    bool operator()(Entity by, Entity thing) const;
    bool buildings(Entity by) const { return built && ours(by); }
    // Fire spreads: with `built`, none is laid within two metres of a building or anything that lies about.
    bool ground(Entity by, CellPos cell) const;

private:
    bool ours(Entity by) const { return by != kNoEntity && side_ && side_(by); }
    const Things& things_;
    const Map& map_;
    std::function<bool(Entity)> side_;
    std::function<bool(Entity, Entity)> friend_;
};

}  // namespace colony
