#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace colony {

class BinderSystem;
class DefDatabase;
class Facilities;
class HealthSystem;
class JobSystem;
class Map;
class ResonanceSystem;
class Things;
struct GameTime;
struct Job;

// What a Special job is about (Job::bill): work of resonance and of binders (docs/design/resonance.md, binders.md).
enum class SpecialKind : uint8_t {
    UseItem,   // a resonant seed, a power primer, a binder link: `thing`, in the pawn's bag or lying on the map
    Raise,     // `thing`, a dead machine
    Mend,      // `thing`, a hurt machine of ours
    Meditate,  // `site`, a meditation spot, altar or throne, or none for the ground
};

// The rules of those jobs. The job system asks it what may start, for how long, and what comes of it (SpecialWork.cpp
// holds both halves).
class COLONY_API SpecialWork {
public:
    SpecialWork(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, const DefDatabase& defs, const GameTime& time,
                ResonanceSystem& resonance, BinderSystem& binders, Facilities& facilities);

    // SpecialOrderCommand: "use" an item, "raise" a wreck, "mend" a machine, "meditate", "stop", "machine:<order>" with the
    // machine as the target, or "machines:<order>" for all of them. The colonist the player walks does it on the spot; others go there.
    bool order(Entity pawn, const std::string& action, Entity target, std::string& error);

    // Whether the pawn may do it, wherever it stands.
    bool can(SpecialKind kind, Entity pawn, Entity target, std::string& why) const;
    // Whether it stands close enough to start.
    bool beside(Entity pawn, Entity target) const;
    // Steps of work at 100% speed; 0 for the ones that end by themselves.
    float needed(SpecialKind kind, Entity target) const;
    // What the items that reach outside the user ask of the rest of the game (docs/design/items-used.md). Any may be empty.
    struct Links {
        std::function<Entity(Entity user, float metres)> foeInSight;  // the nearest standing enemy with a mind it can see
        std::function<int(bool apply)> rageAnimals;                   // turns every wild animal on people; how many there are
        std::function<std::string()> researching;                     // the label of the project under way, "" for none
        std::function<void(Entity user)> finishResearch;
    };
    void setLinks(Links links) { links_ = std::move(links); }

    // Whether this kind of item can be used.
    static bool usable(const Def& def) { return def.has("use.kind"); }

    // Something an idle colonist sees to by itself: low focus, a damaged machine.
    bool think(Entity pawn, Job& out) const;
    // One step of work. True when it is done; `failed` says it couldn't be finished, with the reason.
    bool work(Entity pawn, Job& job, bool& failed, std::string& why);
    // A step of recreation on a plain meditation spot (altars and thrones pay in Facilities::recreated).
    void sat(Entity pawn);

private:
    bool useItem(Entity pawn, Entity item, std::string& why);
    // The kinds of use that aren't about resonance or binders: whether one can be used now, and what it does.
    bool canUsePlain(const std::string& use, const Def& def, Entity pawn, std::string& why) const;
    bool usePlain(const std::string& use, const Def& def, Entity pawn, std::string& said, std::string& why);
    // What a healer serum would heal: the worst thing wrong, in RimWorld's order; `index` is its place in Health's list of those.
    enum class Ill : uint8_t { None, Limb, Blood, Sickness, Part, Scar, Wound };
    Ill worstOf(Entity pawn, size_t& index) const;
    // The skill a neurotrainer teaches: the one they care for most, then the one they are best at. "" for none.
    std::string skillToTrain(Entity pawn) const;
    bool standFor(SpecialKind kind, Entity pawn, Entity target, CellPos& out) const;
    void place(Entity pawn, Job& job) const;  // the best free place to meditate
    bool inBag(Entity pawn, Entity item) const;

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    JobSystem& jobs_;
    const DefDatabase& defs_;
    const GameTime& time_;
    ResonanceSystem& resonance_;
    BinderSystem& binders_;
    Facilities& facilities_;
    Links links_;
};

}  // namespace colony
