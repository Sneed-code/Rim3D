#pragma once
// A made-up player for the newer systems in long soak games (docs/design/colony-scenario.md "Everything at once"): buildings
// with an effect of their own, graves, machines and binders, resonance, squads, raid commanders and a crowd of colonists. It
// presses every button those systems offer, picked at random, from what the sim says and a dice of its own, so the same seed
// gives the same game and a copy that gets the same commands plays along.
#include "ColonySim/Commands.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace soaksystems {

class SoakSystems {
public:
    // `people`: colonists there should be (more come when some die, one a day). `raidEvery`: days between big raids (0: none).
    SoakSystems(uint64_t seed, colony::CellPos landing, int people, int raidEvery, std::function<uint64_t(colony::Command)> order);
    // Once after every sim.step().
    void play(colony::Sim& sim);
    // JSON lines on stdout: what was asked for, and what was refused and why.
    void report() const;

private:
    void setUp(colony::Sim& sim);
    void supplies(colony::Sim& sim);
    void pressPanel(colony::Sim& sim);
    void specialOrder(colony::Sim& sim);
    void castPower(colony::Sim& sim);
    void army(colony::Sim& sim);
    void meddle(colony::Sim& sim);  // SoakMeddle.cpp: one order of the many a player can give, on something at random
    void buildSky(colony::Sim& sim);   // SoakSky.cpp: oil works, poles
    void meddleSky(colony::Sim& sim);  // SoakSky.cpp: one of the orders the sky group added
    void drive(colony::Sim& sim);      // SoakSky.cpp: the main character in the player's hands
    void hand(colony::Sim& sim, int tile, const std::string& what, colony::Command command);
    bool put(colony::Sim& sim, const std::string& def, int w, int h, int count = 1);
    void ask(const std::string& what, colony::Command command);
    std::vector<colony::Entity> colonists(colony::Sim& sim) const;  // up and about, in order

    colony::Rng rng_;
    colony::CellPos landing_;
    int people_ = 0;
    int raidEvery_ = 0;
    std::function<uint64_t(colony::Command)> order_;
    std::vector<colony::CellRect> taken_;
    std::map<std::string, int> asked_;
    std::map<uint64_t, std::string> open_;       // commands not answered yet, by id
    std::map<std::string, int> refused_;
    std::map<std::string, int> events_;          // notes of the buildings and the commanders
    bool armyOut_ = false;
    int64_t armySince_ = 0;
    std::vector<colony::Entity> called_;
    int notPlaced_ = 0;
    bool calm_ = false;        // SOAK_CALM: no events, raids or illnesses of the player's own, to judge the narrator's
    int64_t driveUntil_ = -1;  // the main character is in hand until then
    float driveX_ = 1.0f;
    float driveY_ = 0.0f;
    float drivePace_ = 1.0f;
    std::map<int64_t, std::vector<colony::Entity>> standDown_;  // drafted by meddle, let go at that second
    std::vector<colony::Entity> riders_;  // sent to get on something, to be sent off or down again later
};

}  // namespace soaksystems
