#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

// Sound cues (task V20, docs/design/sound.md). The sim makes no sound: this turns an event into
// the names of the `SoundCues` defs Unreal should play, read from the `visual.sound` slots of the
// defs involved (a gun's `shot`, a damage type's `hit`, a terrain's `step`...). Plain C++, no Unreal.

enum class SoundMode : uint8_t {
    Once,       // play the cue once
    LoopStart,  // start the looping cue; it runs until a LoopStop with the same cue and the same entity or cell
    LoopStop,
};

// A pawn's own voice (docs/design/sound.md "Voices"). A pawn has one voice: Unreal lets a new voice sound cut off the one
// still playing from the same pawn (a scream cuts a hit grunt short), never sounds from anyone else.
enum class SoundVoice : uint8_t {
    None,    // not a voice
    Hit,     // a grunt at a hard melee hit; Unreal plays at most one per pawn every `cooldown` seconds (the cue def's)
    Scream,  // downed or killed: no cooldown, cuts that pawn's hit grunt, never cut by one
    Moan,    // lying downed and awake (Unreal, now and then): plays only when that pawn is silent, cut by any other voice
    Effort,  // a grunt at its own blow, light, strong or vicious: only when that pawn is silent, and none of the three
             // again for `cooldown` seconds after one was heard
    Anger,   // a shout as it turns on someone: as Effort
    Fear,    // a gasp as it runs or dives: as Effort
    Guard,   // a grunt as it blocks a blow or shoves: as Effort, with a wait of its own
};

// The gender of a pawn for its voice: no voice for Unknown (animals, mechanoids, things).
enum class SoundGender : uint8_t { Unknown, Male, Female };

// One thing to play. The place is `x, y, z` in metres when `hasPos` (z is the base of the cell's level
// when it came from a cell: Unreal puts it on the ground); else the position of `entity`, followed as it
// moves; with neither it is heard everywhere (an alarm, a horn). Work at a cell has both: the cell, and the worker in
// `entity`, so Unreal can repeat a work cue (its `repeat` seconds) while that pawn keeps working.
struct SoundPlay {
    std::string cue;
    SoundMode mode = SoundMode::Once;
    bool hasPos = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    Entity entity = kNoEntity;
    CellPos cell;  // the loop's identity when it has no entity (a fire)
    SoundVoice voice = SoundVoice::None;  // set: `entity` is the pawn whose voice it is (and `x, y, z` where it was)
    float delay = 0.0f;  // real seconds to wait before it starts (a spent case lands after the shot, debris after a blast)
    float chance = 1.0f;  // how often to play it at all; Unreal rolls (cosmetic: strains, shouts and gasps only)
};

// The thing's def, so an event that only names an entity (PawnInjured, a bench) can find its slots.
// Null: those events give no sound.
using SoundDefOf = std::function<DefId(Entity)>;

// A humanlike pawn's gender, for its voice; null or Unknown: no voice sounds.
using SoundGenderOf = std::function<SoundGender(Entity)>;

// Who a pawn is, for the voice of its race (docs/design/voices.md).
struct SoundPerson {
    std::string lineage;  // its Lineages def; empty: a human
    bool child = false;   // under 18: no grunt, cry, scream, moan or death sound at all
    uint64_t id = 0;      // which of its race's voices it has for life, where there are several (0: the first)
};
using SoundPersonOf = std::function<SoundPerson(Entity)>;

// Whether a pawn is alive now (the dead make no vocals: sneed, 2026-11-22). Null: everyone is.
using SoundAliveOf = std::function<bool(Entity)>;

// The `step` cue of the ground or floor in a cell (Unreal's StepCueAt), so a bullet in the ground sounds like what it hit:
// dirt, sand, water, stone, wood. Null: dirt.
using SoundStepAt = std::function<std::string(CellPos)>;

// The cue in a def's `visual.sound.<slot>`; empty if the def has none.
COLONY_API std::string soundSlot(const Def& def, const char* slot);

// The cue of terrain's `step` for a Terrain def (a floor, or the ground); "Step_Dirt" for an unknown one.
COLONY_API std::string soundStepCue(const DefDatabase& db, DefId terrain);

// Whether a step cue is of hard ground (stone, concrete, boards, steel): claws tick and hooves knock on it, bodies land hard.
COLONY_API bool soundHardGround(const std::string& stepCue);

// Whether this play takes one of the cue's older recordings, kept beside newer ones as another voice (`older` on the cue: the
// share of sources that do). `source` is who or what makes it, and it stays with its choice through a family of cues (the part
// of the name before "_"): one person always eats loudly, a door opens and closes as one door.
COLONY_API bool soundOlderTake(const std::string& cue, uint64_t source, double share);

// What one footfall of `walker` sounds like on ground whose own step is `stepCue`: by its def's `visual.sound.feet`, a kind of
// foot (Hoof, Paw, Claw, Heavy, Giant, Chitin; None: it has no feet), hooves and claws hard or soft by the ground. Water, mud
// and snow drown it out. Without `feet`: the ground's step, a person's boots.
COLONY_API std::string soundFeetCue(const DefDatabase& db, const Def& walker, const std::string& stepCue);

// Appends what `event` sounds like to `out`; nothing for an event that makes no noise. Same event and
// same defs always give the same cues. With `genderOf`, pawns with a `visual.sound` slot for their gender's voice
// (`femaleHit`, `femaleScream`, `maleHit`, `maleScream`) also cry out: a hit grunt for a melee hit or a shot that does more than
// the cue's `minDamage` (3), `chance` of the time (0.5, decided by a hash of the event so it never touches the game's
// random numbers), and a scream every time when downed and every time a fight kills them (downed first or not).
//
// Impacts by surface (sneed, 2026-11-20, docs/design/sound.md "Every weapon, surface and job"): a projectile's
// `visual.sound.impactSet` ("Impact" for bullets, "Arrow" for arrows and the pila) names the family, and what it struck the
// surface: `<Set>_<Flesh|Wood|Steel|Stone|Dirt|Sand|Water>`, falling back to the older general cues. Blasts by their source's
// `explosion` slot or their size; a severed part `Gore_Sever` (`Gore_Decap` for a head); a felled tree `Tree_Fall`.
// With `aliveOf`, a corpse never cries out (sneed, 2026-11-22: "dead pawns don't make vocals"): no hit grunt and no
// `hurt` cue for a body that is dead when the event is heard (the blow that kills gives its scream, PawnDied, instead).
// With `personOf`, people cry out in the voice of their race, strain at blows, shout and gasp, and children make no such
// sound at all (docs/design/voices.md).
COLONY_API void soundForEvent(const DefDatabase& db, const Event& event, const SoundDefOf& defOf,
                              std::vector<SoundPlay>& out, const SoundGenderOf& genderOf = {},
                              const SoundStepAt& stepAt = {}, const SoundAliveOf& aliveOf = {},
                              const SoundPersonOf& personOf = {});

// The race's cue for one kind of cry (docs/design/voices.md): `Voice_<Voices def>_<F|M>_<kind>`, kind one of Hurt, Pain,
// Death, Downed, Anger, Fear, Attack, Strong, Vicious, Block, Plead, Last. The Voices def is the lineage's namesake, or the one its `voice` field names, or
// Baseline (a new race sounds human until it gets a voice). A Voices def with
// `variants` speaks for its people together with those: `id` (SoundPerson::id) picks one, all equally likely and always the same.
// Empty if that voice has no such cue.
COLONY_API std::string soundRaceCue(const DefDatabase& db, const std::string& lineage, SoundGender gender, const char* kind, uint64_t id = 0);

// How much higher (over 1) or lower one person's voice plays than its race's recordings: a big body is deeper, by the
// Voices def's `sizePower`, and everyone is a little off the next one, by `personal` and `id` (always the same for the same
// pawn). `height` is PawnLooks::height, measured against the usual one for the gender.
COLONY_API float soundVoicePitch(const DefDatabase& db, const std::string& lineage, SoundGender gender, float height, uint64_t id);

// What a step cue says about the ground for a bullet: "Dirt" (grass, soil, carpet, leaves, mud, snow), "Sand", "Water",
// "Stone" (stone, tile), "Wood", "Steel" (metal).
COLONY_API std::string soundSurfaceOfStep(const std::string& stepCue);

// The cue a ProjectileHit plays on what it struck (empty for none): see soundForEvent.
COLONY_API std::string soundImpactCue(const DefDatabase& db, const Event& event, const SoundStepAt& stepAt = {});

// What a pawn says while it lies downed and awake (docs/design/sound.md "Downed voices"): its def's `femaleDowned` or
// `maleDowned` slot (women beg and groan, men groan); empty for no voice (animals, mechanoids, Unknown).
COLONY_API std::string soundDownedVoice(const Def& pawnDef, SoundGender gender);
// The same for one person: its race's own moan if there is one; nothing for a child.
COLONY_API std::string soundDownedVoice(const DefDatabase& db, const Def& pawnDef, SoundGender gender, const SoundPerson& person);

// The lovin sound for a pair (docs/design/sound.md "Lovin"): a man and a woman `Voice_LovinCouple` (sneed's six
// recordings), two women or a woman alone (`b` Unknown) `Voice_LovinFem` (the three women's ones), two men or a man alone
// nothing (empty).
COLONY_API std::string soundLovinCue(SoundGender a, SoundGender b);

// Melee by material (docs/design/sound.md): "Wood", "Steel", "Stone" or "Flesh" (cloth, leather) for a stuff or a def
// (its `visual.sound.material`, its stuff categories, its `visual.surface`); empty when it says nothing.
COLONY_API std::string soundMaterialOf(const DefDatabase& db, DefId def);
// The cue a MeleeHit plays: a blade in flesh its own `hit`; a blunt blow `Hit_<Wood|Steel>_Flesh`; a blow on a parrying
// weapon, shield, armour, wall or rock `Hit_<Wood|Steel>_<Flesh|Wood|Steel|Stone>`; fists `Punch` or `Melee_Clang`.
COLONY_API std::string soundMeleeCue(const DefDatabase& db, const Event& event);
// The death causes that make a pawn scream (PawnDied's `message`): violence and the blood loss it caused, not cold or illness.
COLONY_API bool soundViolentDeath(const std::string& cause);

}  // namespace colony
