#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Narrator.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Things;
struct GameTime;

// Letters for things that happen without the narrator (docs/design/letters.md): a colonist going berserk, a kidnapping,
// an addiction, an inspiration... At the end of each step this reads the step's events and adds a Letter event for each
// that a Letters def wants, the same event the narrator sends, so Unreal shows both alike: `def` is the Letters def (its
// label is the title), `message` the text, `count` the LetterKind, `cell` where, `thing` the colonist it is about.
//
// It only reads the game and never changes it. When each letter was last sent is not saved: after a load a repeat may
// come once more within its quiet time, and nothing else depends on it.
class COLONY_API LetterSystem {
public:
    LetterSystem(const Things& things, const DefDatabase& defs, const GameTime& time);

    // Reads events[first..] and adds the letters at the end.
    void step(std::vector<Event>& events, std::size_t first);

private:
    struct Rule {
        DefId def;
        std::string message;  // only events whose message starts with this; empty: any
        std::vector<std::string> notDefs;  // no letter for events about these defs
        std::string text;
        LetterKind kind = LetterKind::NeutralEvent;
        bool aboutThing = false;   // the event's `thing` must be a colonist of ours
        bool aboutTarget = false;  // the event's `target` must be
        bool notWithIncident = false;
        int64_t quietSeconds = 0;
    };

    const Rule* ruleFor(const Event& event) const;
    void noteNames();
    bool nameOf(Entity pawn, std::string& name) const;
    std::string fill(const Rule& rule, const Event& event, int events) const;
    std::string labelOf(DefId def) const;

    const Things& things_;
    const DefDatabase& defs_;
    const GameTime& time_;
    std::vector<std::vector<Rule>> rules_;               // by EventType; the longest message first
    std::map<Entity, std::string> names_;                // our colonists, for those gone by the time their event is read
    int64_t namesAt_ = -1;                               // when names_ was made
    std::map<std::pair<uint32_t, Entity>, int64_t> sent_;  // (Letters def, colonist or none): when it was last sent
};

}  // namespace colony
