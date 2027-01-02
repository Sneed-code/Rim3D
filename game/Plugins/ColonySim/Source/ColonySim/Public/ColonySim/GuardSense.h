#pragma once
// When to hold a guard up (sneed 2026-12-31, docs/design/martial-arts.md "Guard"): one rule for every fighter that knows such an
// ability, of any game. It is given what is about to hurt them, from where, how much and how soon, and what they could do instead,
// and says whether to guard and which way to face. Plain numbers: it knows nothing of pawns, maps or weapons.
#include "ColonySim/Api.h"

#include <vector>

namespace colony {

// One thing about to hurt them.
struct GuardThreat {
    float dx = 1.0f, dy = 0.0f;  // the way to it, a unit's length
    float damage = 0.0f;         // what it is likely to do before a guard would be down again
    float soon = 1.0f;           // seconds until the first of it lands
    int who = 0;                 // one attacker may be several threats (their gun and their bullet): the same number
    bool flies = false;          // on its way already
};

struct GuardSelf {
    bool canDodge = true;      // a roll or a sidestep is ready and there is room for it
    float legs = 1.0f;         // share of their pace they have: bound or frozen feet 0
    float health = 1.0f;       // share of it left
    float fx = 1.0f, fy = 0.0f;  // the way they face
};

struct GuardMind {
    float stuck = 0.35f;   // with less than this share of their pace they can't get out of the way
    float least = 10.0f;   // damage not worth a guard under this
    float heavy = 30.0f;   // one blow or shot this hard is worth a guard when they can't dodge it
    float hurt = 0.4f;     // with less health than this they guard sooner
    float soon = 0.7f;     // seconds: nothing further off than this makes them guard
    float many = 2.0f;     // attackers in front at once that a dodge doesn't help against
    float behind = 0.7f;   // more than this share of it from behind: no use, they'd rather move
    float dodge = 0.45f;   // seconds a dodge takes: what lands sooner can't be dodged any more
    float think = 0.13f;   // seconds between two looks
};

struct GuardChoice {
    bool guard = false;
    float dx = 1.0f, dy = 0.0f;  // the way to face: where most of it comes from
    float stops = 0.0f;          // damage from that side
    float gets = 0.0f;           // and from the others
    int attackers = 0;           // on that side
};

// `arc`: how far to each side of the way they face the guard reaches, degrees; `holds`: the most it takes.
COLONY_API GuardChoice guardSense(const GuardSelf& self, const std::vector<GuardThreat>& threats, const GuardMind& mind, float arc, float holds);

}  // namespace colony
