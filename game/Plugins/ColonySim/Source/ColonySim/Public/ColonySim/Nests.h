#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Sim;
class StateHasher;
class Def;

// Nests of a people that lives on the map without a town (docs/design/harpies.md "Nests"): a faction with a `nests` block, in
// its own `biomes`. The feral harpies' are on the big floating mountains, but nothing here knows a harpy or a mountain.
//
// A flock stays at each nest, counted, not walking about, until somebody of the player's comes near: then they are there, and
// fight for it. Left alone, those who can go back to it, and the dead are made up for in time. The people's raids set out from
// a nest and go home to it, and the men they carry off are kept there, alive, until somebody comes for them.

struct Nest {  // all saved
    uint32_t id = 0;
    CellPos cell;                  // its middle, on the level one stands on there
    float z = 0.0f;                // metres above sea
    float radius = 3.0f;
    int home = 0;                  // of the flock, how many are in the nest
    std::vector<Entity> out;       // ...and who is up and about
    std::vector<Entity> captives;
    int64_t nearAt = -1;           // the step somebody was last near
    int64_t growAt = 0;            // the step the flock gets its next one
    bool known = false;            // the player has been told of it
};

class COLONY_API NestSystem {
public:
    NestSystem(Sim& sim, uint64_t seed);

    // Where a nest can be: laid by whoever made the map (the floating mountains' `nests()`), before a game starts or loads.
    void place(CellPos cell, float radius);
    const std::vector<Nest>& nests() const { return nests_; }
    // Whose they are (a Factions def); empty when nobody nests here.
    const std::string& faction() const { return faction_; }

    void step();

    // For the raids: the nest nearest `from` a raid of `faction` sets out from and goes back to. False: it has none here.
    bool homeOf(const std::string& faction, CellPos from, CellPos& home) const;
    // `captive` was brought to the nest at `home`; kept there, unless it is no nest of theirs.
    bool keep(const std::string& faction, CellPos home, Entity captive);
    // Kept in a nest: it is fed and its wounds are bound, no more.
    bool holds(Entity pawn) const;

    void restore(const std::vector<Nest>& saved);
    void hashState(StateHasher& h) const;

private:
    bool threatened(const Nest& nest) const;
    void rouse(Nest& nest);
    void settle(Nest& nest);
    void freeCaptives(Nest& nest, bool guarded);
    std::vector<CellPos> cellsOf(const Nest& nest, size_t count) const;
    void say(const char* what, const Nest& nest, Entity who) const;

    Sim& sim_;
    const Def* people_ = nullptr;
    std::string faction_;
    std::vector<std::string> kinds_;
    int flockMin_ = 3;
    int flockMax_ = 6;
    float wakeRange_ = 45.0f;   // metres, in every direction
    float quietSeconds_ = 40.0f;  // real seconds with nobody near before they go back to it
    float growDays_ = 3.0f;
    float freeReach_ = 3.0f;
    uint64_t seed_ = 0;
    std::vector<Nest> nests_;
};

}  // namespace colony
