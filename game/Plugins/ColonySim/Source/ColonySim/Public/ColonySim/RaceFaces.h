#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/BrowHairs.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FaceLooks.h"
#include "ColonySim/RealFaces.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

// Lifelike people of the other races (docs/design/photoreal-people.md "The other races"): the same rules as for people, and how far
// each race goes along with them, so that its own features and colours stay on top. The numbers are in
// data/defs/Rules/RaceFaces.json, by the race's name in the game's own list ("Drow"). Cosmetic and pure.

// Whole faces a race has of its own, each a shape of the head (tools/makehuman/mh_races.py "faces", Race<Name>Face0 and on).
constexpr int kRaceFaces = 8;
using RaceFaceWeights = std::array<float, kRaceFaces>;

struct RaceFacePreset {
    std::string name;
    uint32_t seed = 0;  // the real face's number (RealFaces.h) that goes with it
};

// No face is the same left and right: the few small ways in which one side differs from the other (tools/makehuman/mh_uneven.py, with the
// same names and numbers; morphs Uneven<Way>), each -1 to 1 and hardly ever all of them at once.
constexpr int kUnevenWays = 7;
inline constexpr const char* kUnevenNames[kUnevenWays] = {"Brow", "Lid", "Nose", "Cheek", "Jaw", "Mouth", "Ear"};
using UnevenWeights = std::array<float, kUnevenWays>;

// A kind of body among a race's people, on top of what each has of their own (BodyBuild.h's sliders).
struct RaceBuild {
    float height = 1.0f;  // times the race's usual
    float weight = 0.0f;
    float muscle = 0.0f;
    float frame = 0.0f;
    float belly = 0.0f;
    float hips = 0.0f;
    float upper = 0.0f;
};

// Teeth that stand out of the mouth: how much longer (1: a quarter more) each is than usual, and whether its tip is broken off. Left, right.
struct RaceTeeth {
    float longer[2] = {0.0f, 0.0f};
    bool chipped[2] = {false, false};
};

struct RaceFace {
    float real = 1.0f;      // how much of the ways real faces differ: over 1 where the race's own head would else make them all alike
    float features[2] = {1.0f, 1.0f};  // how strongly the race's own head shows, from the least to the most of its people
    float lips = 1.0f;      // how much of the bare lips' colour, over what the race's own skin does to its lips
    float flush = 1.0f;     // times as rosy
    float freckles = 1.0f;  // times as freckled
    float browThickness = 1.0f;
    float browFullness = 1.0f;
    float browArch = 0.0f;
    float browShade = 1.0f;  // the brows' brightness, times that of the hair's: pale hair with dark brows
    float irisSize = 1.0f;   // how wide the iris is, times a person's: over 1 less white shows and the eyes stare less
    float skinShade[2] = {1.0f, 1.0f};  // times as light as the race's usual skin, from its darkest people to its lightest
    float own = 1.0f;        // how much of a person's own face sliders and their people's shapes stay under the race's faces
    // The race's own faces, women's [0] and men's [1]: the ones to choose from, and every random one leans to one of them. Empty:
    // the race has people's.
    std::vector<RaceFacePreset> presets[2];
    // How often random women [0] and men [1] have each brow shape and put on each makeup; empty: as people do.
    std::vector<float> browWear[2];
    std::vector<float> makeupWear[2];
    float uneven = 0.0f;     // how much unlike the two sides of a face are, times mh_uneven.py's: 0 the same
    int fiendish = 0;        // how many of its faces, the last ones, are its fiendish ones (an impid's); 0: it has no such two kinds
    float chipped = 0.0f;    // of a hundred teeth that stand out of the mouth, how many are broken
    // Its women's [0] and men's [1] skins and kinds of body, each with how often it comes. Empty: RaceArt.h's one skin, everybody's builds.
    struct Skin {
        float share = 0.0f;
        float colour[3] = {1.0f, 1.0f, 1.0f};  // as seen (sRGB)
    };
    std::vector<Skin> skins[2];
    std::vector<Skin> hairs[2];                            // the same for their hair's colour
    std::vector<std::pair<float, std::string>> styles[2];  // how often each hairstyle comes, by the creator's name for it
    std::vector<std::pair<float, RaceBuild>> builds[2];
};

// The race's own; everything as on people for "" and for a race without numbers.
COLONY_API RaceFace raceFace(const DefDatabase& defs, const std::string& race);

// What every random one of them gets on top of a face slider, by its key ("faceNoseLength"): keeps two long noses, the race's and the
// person's own, from adding up.
COLONY_API float raceFaceSlider(const DefDatabase& defs, const std::string& race, bool female, const char* key);

// The race's own faces on the person of this number: mostly one of them and a little of another. All 0 when the race has none.
COLONY_API RaceFaceWeights raceOwnFace(const RaceFace& race, bool female, uint32_t seed);

// Two of the race's faces (-1 for none) blended: share of the second, and how strongly they show.
COLONY_API RaceFaceWeights raceBlendFace(const RaceFace& race, bool female, int first, int second, float share, float strength);

// How fiendish the person of this number is, 0 to 1: most hardly, some through and through, few between. 0 for a race without such faces.
COLONY_API float raceFiendish(const RaceFace& race, uint32_t seed);
// The same face `amount` fiendish: what it has of the other kind goes over to this kind, to the one of them that is this person's. All parts go with it
// (second horns, spurs, fangs are shapes of the same faces). Changes nothing where the race has no such faces or the person wears none.
COLONY_API RaceFaceWeights raceFiend(const RaceFace& race, bool female, const RaceFaceWeights& face, uint32_t seed, float amount);

// How light the skin of the person of this number is, times the race's usual.
COLONY_API float raceSkinShade(const RaceFace& race, uint32_t seed);

// The skin of the person of this number, one of the race's own with a little of another in it; false if the race has only its usual one.
COLONY_API bool raceSkin(const RaceFace& race, bool female, uint32_t seed, float (&colour)[3]);

// Their hair's colour (false: the race's usual) and style ("": as people's).
COLONY_API bool raceHairColour(const RaceFace& race, bool female, uint32_t seed, float (&colour)[3]);
COLONY_API std::string raceHair(const RaceFace& race, bool female, uint32_t seed);

// The kind of body of the person of this number.
COLONY_API RaceBuild raceBuild(const RaceFace& race, bool female, uint32_t seed);

// How one side of this person's face differs from the other, `much` times the usual.
COLONY_API UnevenWeights unevenFace(uint32_t seed, float much);

COLONY_API RaceTeeth raceTeeth(const RaceFace& race, uint32_t seed);

// How strongly the race's own head shows on the person of this number: people of one race are not all as far from ours.
COLONY_API float raceFeatures(const RaceFace& race, uint32_t seed);

// The same as realFace, ownBrows and ownMakeup, for one of this race.
COLONY_API RealFaceWeights raceRealFace(const RaceFace& race, const RealFaceWeights& own);
COLONY_API BrowStyle raceBrows(const RaceFace& race, const BrowRules& rules, bool female, uint32_t seed);
COLONY_API int raceMakeup(const RaceFace& race, const FaceLookRules& rules, bool female, uint32_t seed);

}  // namespace colony
