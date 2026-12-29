#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Def;
class Sim;
struct Quest;

// Somebody from a friendly faction who walks up to a new colony on its first day and asks for something (sneed 2026-12-23,
// docs/design/travellers.md): a safe place to stay, help with an odd-coloured raptor, or help against two raiders. While they
// stay they live and work with the colony, but nobody gives them orders; then a caravan of their people comes, trades and
// takes them along.
//
// They are quests of the kind Traveller: `people[0]` the traveller, `people[1]` the raptor, `squad` the two raiders,
// `faction` whose they are, `count` which coat the raptor has, `deadline` when the caravan comes.

// On a guest of the colony who takes no orders. Saved.
struct HouseGuest {
    uint32_t quest = 0;
};

// On the animal a quest is about: its coat (what the model's texture is multiplied by). Saved.
struct QuestPrey {
    uint32_t quest = 0;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
};

class COLONY_API TravellerSystem {
public:
    static constexpr const char* kQuestType = "Traveller";

    explicit TravellerSystem(Sim& sim) : sim_(sim) {}

    // Chooses the faction and sends the traveller to the colony to ask. False, with a reason, when nobody can come.
    bool offer(Quest& quest, const Def& def, std::string& error);
    bool accept(Quest& quest, const Def& def, std::string& error);
    // Refused, or nobody answered: the traveller walks on.
    void turnedAway(const Quest& quest);
    void step(Quest& quest, const Def& def);

    // A text of the def with {guest}, {faction}, {foe} and {coat} put in.
    std::string words(const Quest& quest, const std::string& path) const;
    struct Step {
        std::string label;
        bool done = false;
    };
    std::vector<Step> steps(const Quest& quest) const;
    // Where the quest is happening on the colony's map: the raptor, or the traveller while they wait. False for nowhere.
    bool place(const Quest& quest, float& x, float& y, std::string& label) const;

private:
    enum class Task : uint8_t { Stay, Hunt, Fight };

    Sim& sim_;

    int64_t now() const;
    static Task taskOf(const Def& def);
    Entity guest(const Quest& quest) const;
    Entity prey(const Quest& quest) const;
    bool sendPrey(Quest& quest, const Def& def, std::string& error);
    void help(Entity guest, Entity target);
    Entity nearestRaider(const Quest& quest, Entity from) const;
    void pickUp(Quest& quest, const Def& def);
    void letter(const Quest& quest, const Def& def, const char* path, bool good) const;
};

}  // namespace colony
