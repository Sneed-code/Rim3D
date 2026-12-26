#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class Rng;

// How a humanlike pawn looks, made from a seed. Only Unreal uses it (docs/design/looks.md): no
// sim rule reads it, so changing the looks never changes the game. The lineage is stored by
// defName, so the component saves as it is.

// RimWorld's body types. Average is RimWorld's Male or Female body, by the pawn's gender.
enum class BodyType : uint8_t { Thin, Average, Fat, Hulk };

struct LooksColor {
    float r = 0.0f;  // 0 to 1, sRGB
    float g = 0.0f;
    float b = 0.0f;
    bool operator==(const LooksColor&) const = default;
};

// Where on the skin a tattoo or scar sits (V1). Hands count as arms, feet as legs; eyes, ears,
// nose, jaw and skull as the face.
enum class BodyRegion : uint8_t { Face, Neck, Torso, LeftArm, RightArm, LeftLeg, RightLeg };
constexpr int kBodyRegionCount = 7;

// One tattoo or scar. `style` indexes the LooksRules list (`tattoos.styles` or `scars.styles`);
// u and v (0 to 1) place it on the region's skin, size is a factor on its usual size.
struct LooksMark {
    BodyRegion region = BodyRegion::Torso;
    uint8_t style = 0;
    float u = 0.5f;
    float v = 0.5f;
    float size = 1.0f;
    bool operator==(const LooksMark&) const = default;
};

struct PawnLooks {
    std::string lineage = "Baseline";  // Lineages def
    bool female = false;
    std::string name;  // a first name for a pawn with no Colonist record (one spawned as a stand-in, a range target)
    BodyType body = BodyType::Average;
    float weight = 0.0f;   // -1 (thin body) to 1 (heavy body): the body shape blend
    float height = 1.0f;   // times the height of the average man (1.80 m)
    float melanin = 0.0f;  // 0 light to 1 dark: the skin before the lineage tints it
    LooksColor naturalHair;  // the hair colour drawn from the seed
    LooksColor skin;         // what is drawn: melanin and lineage together
    LooksColor hair;         // what is drawn: the natural colour, or the lineage's

    // V1: the face, hair style and skin marks. All from the seed (its own random stream, so the
    // fields above stay what A3 made); a pawn from an older save has an empty `hairStyle` and the
    // defaults. The face numbers are 0 to 1 sliders (0.5 is the average face) that Unreal turns
    // into face morph weights.
    float faceShape = 0.5f;  // narrow and long (0) to wide and round (1)
    float brow = 0.5f;       // light (0) to heavy (1) brow ridge
    float nose = 0.5f;       // small and upturned (0) to large and long (1)
    float jaw = 0.5f;        // soft and narrow (0) to square and wide (1)
    LooksColor eyes;
    std::string hairStyle;     // LooksRules hairStyles name
    std::string naturalBeard;  // LooksRules beardStyles name ("None" for women); what the seed gave
    std::string beard;         // what is drawn: the seed's, or none if a gene says beardless
    float naturalBodyHair = 0.0f;  // 0 none to 1 thick
    float bodyHair = 0.0f;         // what is drawn: the seed's, or the lineage's fur
    std::vector<LooksMark> tattoos;  // from the seed
    std::vector<LooksMark> scars;    // from healed injuries, one per Scar or OldWound the pawn got
    // The character creator's own look (docs/design/new-game.md): the player's slider settings as
    // "key=value;" text that only Unreal reads (MakeHuman body, face, hair, skin), or empty for a
    // pawn the creator never touched. Set by EditColonistCommand before the game starts.
    std::string creator;
    // Which roll of builds this pawn was made with (docs/design/body-builds.md): 0 for one from before there were any, who
    // stays exactly as drawn then; 1 the whole range from petite to huge. Drawing only.
    uint8_t builds = 0;
};

// Makes the looks of a pawn of this gender and lineage from `seed` alone, with its own random
// stream. Needs the Rules def LooksRules and the lineage's Lineages def; without them it fills in
// plain defaults (an average body, mid skin) and returns false with the reason in `error`.
// Whether its people have wings that carry them (a gene with a `flight` block, docs/design/flight.md).
COLONY_API bool lineageFlies(const DefDatabase& defs, const std::string& lineage);
// Whether a lineage has women only (Lineages `womenOnly`).
COLONY_API bool womenOnlyLineage(const DefDatabase& defs, const std::string& lineage);
// The lineage of a faction's person: the pawn kind's own `lineage`, else the faction's (a people of one race), else none.
COLONY_API std::string troopLineage(const DefDatabase& defs, const std::string& faction, const Def* kind);

// A lineage with `womenOnly` makes no men: a man who would be one is a Baseline human.
COLONY_API bool generateLooks(const DefDatabase& defs, uint64_t seed, bool female, const std::string& lineage,
                              PawnLooks& out, std::string& error);

// Gives the looks another lineage: the skin and hair are worked out again from the melanin and
// the new lineage's colours; the body stays. Fails (and changes nothing) for an unknown lineage, or a
// `womenOnly` one on a man.
COLONY_API bool setLineage(const DefDatabase& defs, const std::string& lineage, PawnLooks& looks, std::string& error);

// Puts a mark on the pawn's skin for a scar the health system just left on `region`, with the
// style, spot and size rolled from `rng`. `hediff` is the healed injury's defName: a style that
// lists hediffs is only used for those. Does nothing past the LooksRules cap on scars.
COLONY_API void addScarMark(const DefDatabase& defs, PawnLooks& looks, BodyRegion region, const std::string& hediff, Rng& rng);

// The skin region of a body part def (Arm, Toe, Eye...). `left` picks the side for limbs. False for
// parts that are not on the skin (organs, bones).
COLONY_API bool bodyRegionOfPart(const std::string& partDef, bool left, BodyRegion& out);

COLONY_API const char* bodyTypeName(BodyType body);

// How a pawn's hand-held gear (weapons and shields) is drawn for its body (docs/design/gear-size.md). Clothes and
// armour are skinned to the body and follow its height by themselves; weapons and shields are separate meshes, so
// the drawing asks this. `place` scales where the gear sits (hands, holsters, back, shield arm): the same as the
// body, so a grip stays in a short pawn's hands. `size` scales the gear itself only part of the way
// (LooksRules `gearSizeFollow`), so a sword stays a real sword: a 1.58 m woman's longsword is drawn about 6% smaller
// than a 1.80 m man's, not 12%, which keeps it in proportion to her hands without it looking like a toy.
struct GearSize {
    float place = 1.0f;
    float size = 1.0f;
};

// `height` is PawnLooks::height (times 1.80 m), clamped to 0.5 to 1.5 as the drawing does. Without LooksRules the
// gear follows half way.
COLONY_API GearSize gearSizeFor(const DefDatabase& defs, float height);

// What a worn suit does to the body in it (docs/design/suit-body.md), from its def's `visual.suit.body`: a bulky powered
// suit makes its wearer larger, stands them on thick soles, sets the arms and legs further apart and puts the elbows and
// hands further out, so they show below the shoulder plates. Only the drawing reads it: speed, reach and damage don't.
struct SuitBody {
    float scale = 1.0f;    // the whole body, times its own size
    float sole = 0.0f;     // metres under the feet
    float arm = 0.0f;      // metres each shoulder joint goes outward
    float leg = 0.0f;      // metres each hip joint goes outward
    float hand = 1.0f;     // the hands' size
    float armLength = 1.0f;
    bool changes() const {
        return scale != 1.0f || sole != 0.0f || arm != 0.0f || leg != 0.0f || hand != 1.0f || armLength != 1.0f;
    }
};

// The def's `visual.suit.body`, each number held to a range that can't break a skeleton; a def without one changes nothing.
COLONY_API SuitBody suitBodyOf(const Def& def);

// `now` moved `share` (0 to 1) of the way to `target`, and exactly onto it once there is nothing left to see. The drawing
// calls it every frame, so a body grows into a suit and back over a moment instead of in one step.
COLONY_API SuitBody suitBodyToward(const SuitBody& now, const SuitBody& target, float share);

// How the wearer is placed: on their feet (doors are 2.2 m high), lying (a bed is 2 m long), or astride a saddle or in a
// cockpit made for a body its own size.
enum class SuitPlace : uint8_t { Standing, Lying, Seated };

// How much larger the suit draws a pawn of this height (PawnLooks::height, times 1.80 m) there, 1 to suit.scale: held back
// so that sole, body and helmet stay under LooksRules `suitTallest` on its feet and `suitLongest` lying, and 1 when seated.
// A pawn already taller than that without the suit keeps its own size.
COLONY_API float suitScaleFor(const DefDatabase& defs, float height, const SuitBody& suit, SuitPlace place);

}  // namespace colony
