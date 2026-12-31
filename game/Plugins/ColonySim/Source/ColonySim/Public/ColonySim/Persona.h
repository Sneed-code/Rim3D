#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// The ship's persona (docs/design/persona.md): a made mind the player finds in the wreck and has for good. It is no item: it is a
// page of the main character's screen. A `Personas` def holds everything it can say: `topics` the player picks, `comments` it
// makes by itself when something happens, and the `guide`, its words on what to do next. The story (QuestSystem, Persona.cpp)
// owns the state; Unreal reads the `persona` of the snapshot and sends QuestCommand "ask", "heard".

// Something it has said, by the id of the topic or the comment. The words are in the def.
struct PersonaSaid {
    std::string id;
    int64_t at = 0;  // game second
    bool heard = false;  // the player has seen it on its page
};

struct PersonaState {
    std::string name;  // Personas defName; empty: the player hasn't found it
    int64_t since = 0;
    int64_t quietUntil = 0;             // it makes no comment before this game second, but for urgent ones
    std::vector<PersonaSaid> said;      // oldest first
    std::vector<std::string> happened;  // the kinds of thing it has seen happen since (Sim::personaHears)
};

// The words of a topic or a comment of a Personas def.
struct PersonaWords {
    std::string ask;  // what the player picked; empty for a comment
    std::string text;
    bool found = false;
};
COLONY_API PersonaWords personaWords(const Def& persona, const std::string& id);

// What is wrong with a Personas def, in words (tests): ids twice, a condition nobody can meet, a quest that doesn't exist.
COLONY_API std::vector<std::string> personaProblems(const DefDatabase& defs, const Def& persona);

}  // namespace colony
