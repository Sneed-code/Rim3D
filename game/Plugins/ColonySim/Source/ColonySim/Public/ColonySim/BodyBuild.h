#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace colony {

// Body builds, from petite to huge (docs/design/body-builds.md, sneed 2026-12-23). Cosmetic only, never sim state: it lives
// in the sim plugin so it builds and is tested without Unreal. The character creator's sliders in, the weights of the
// MakeHuman body's morphs and the few things the skeleton itself does out. Every garment, suit and hair cap carries the
// same morphs by name and wears the same skeleton, so nothing else needs to know a body's build.
//
// Fat and muscle go on past the ends they had (1): up to 1 a person is exactly who they were before builds came in.
struct BodySliders {
    bool female = false;
    float weight = 0.0f;      // -1 thin, 0 average, 1 heavy, 2 obese
    float fatBelly = 0.0f;    // where it sits, -1 .. 1 each: more or less of it than most people have there
    float fatHips = 0.0f;     // hips, seat and legs
    float fatUpper = 0.0f;    // chest, arms and neck
    float muscle = 0.0f;      // -1 soft, 0 average, 1 athletic, 2 a giant of muscle
    float muscleTorso = 0.0f; // the same for muscle: chest, back and shoulders' top
    float muscleArms = 0.0f;
    float muscleLegs = 0.0f;
    float definition = 0.0f;  // -1 smooth .. 1 cut: the lines between the muscles, on top of what the build shows itself
    float frame = 0.0f;       // -1 petite (small-boned), 1 big-boned: hands, feet, shoulders, neck
};

struct BodyMorph {
    const char* name;
    float weight;
};

// What the skeleton does for a build, on top of the body's own proportions.
struct BodyPose {
    float arm = 0.0f;        // metres each shoulder joint sits further out
    float leg = 0.0f;        // metres each hip joint sits further out
    float hand = 1.0f;       // the hands' size
    float foot = 1.0f;       // the feet's size
    float finger = 1.0f;     // the fingers' length on top of the hand's size: no build changes it, a race does (RaceArt.h)
    float armClear = 0.0f;   // degrees a hanging arm must stand off the body to clear its flank
    float legClear = 0.0f;   // degrees each standing leg must stand out so the thighs clear each other
    bool changes() const { return arm != 0.0f || leg != 0.0f || hand != 1.0f || foot != 1.0f || finger != 1.0f || armClear > 0.0f || legClear > 0.0f; }
};

namespace build {

// Metres each shoulder and hip joint moves out at the full morph (creator.json "builds"; test_mh_builds.py compares).
struct Apart {
    const char* morph;
    float arm, leg;
};
inline constexpr std::array<Apart, 4> kApartMale{{
    {"Obese", 0.0300f, 0.0260f},
    {"Massive", 0.0400f, 0.0140f},
    {"Petite", -0.0120f, -0.0060f},
    {"BigBoned", 0.0160f, 0.0080f},
}};
inline constexpr std::array<Apart, 4> kApartFemale{{
    {"Obese", 0.0279f, 0.0242f},
    {"Massive", 0.0372f, 0.0130f},
    {"Petite", -0.0112f, -0.0056f},
    {"BigBoned", 0.0149f, 0.0074f},
}};

inline float unit(float v) { return std::clamp(v, 0.0f, 1.0f); }

// How much a "where" slider (-1 .. 1) does at this much fat or muscle (-1 .. 2): hardly anything on a thin body, half at
// the old end, all of it at the new one. Taking away does less than adding, or a place would cave in.
inline float placed(float where, float amount) {
    where = std::clamp(where, -1.0f, 1.0f);
    const float share = amount <= 1.0f ? 0.5f * unit((amount + 0.6f) / 1.6f) : 0.5f + 0.5f * unit(amount - 1.0f);
    return where >= 0.0f ? where * share : where * share * 0.6f;
}

}  // namespace build

// Obese and massive at once would pile one on the other at the chest and the arms: each gives way a little.
inline float obeseOf(const BodySliders& s) { return build::unit(s.weight - 1.0f) * (1.0f - 0.25f * build::unit(s.muscle - 1.0f)); }
inline float massiveOf(const BodySliders& s) { return build::unit(s.muscle - 1.0f) * (1.0f - 0.15f * build::unit(s.weight - 1.0f)); }

// Every build morph's weight, always all of them (0 clears one). Weights of the "where" morphs can be negative.
inline std::array<BodyMorph, 14> bodyMorphs(const BodySliders& s) {
    const float obese = obeseOf(s);
    const float massive = massiveOf(s);
    return {{
        // The morph for the new end holds the old one's change too, so one hands over to the other.
        {"Heavy", s.weight <= 1.0f ? build::unit(s.weight) : 1.0f - build::unit(s.weight - 1.0f)},
        {"Thin", build::unit(-s.weight)},
        {"Obese", obese},
        {"FatBelly", build::placed(s.fatBelly, s.weight)},
        {"FatHips", build::placed(s.fatHips, s.weight)},
        {"FatUpper", build::placed(s.fatUpper, s.weight)},
        {"Muscular", s.muscle <= 1.0f ? build::unit(s.muscle) : 1.0f - build::unit(s.muscle - 1.0f)},
        {"Soft", build::unit(-s.muscle)},
        {"Massive", massive},
        {"MuscleTorso", build::placed(s.muscleTorso, s.muscle)},
        {"MuscleArms", build::placed(s.muscleArms, s.muscle)},
        {"MuscleLegs", build::placed(s.muscleLegs, s.muscle)},
        {"Petite", build::unit(-s.frame)},
        {"BigBoned", build::unit(s.frame)},
    }};
}

inline BodyPose bodyPose(const BodySliders& s) {
    BodyPose out;
    const float obese = obeseOf(s);
    const float massive = massiveOf(s);
    const float petite = build::unit(-s.frame);
    const float big = build::unit(s.frame);
    const std::array<float, 4> on{obese, massive, petite, big};
    const auto& apart = s.female ? build::kApartFemale : build::kApartMale;
    for (std::size_t i = 0; i < on.size(); ++i) {
        out.arm += apart[i].arm * on[i];
        out.leg += apart[i].leg * on[i];
    }
    out.hand = 1.0f + 0.04f * obese + 0.12f * massive - 0.08f * petite + 0.07f * big;
    out.foot = 1.0f + 0.04f * obese + 0.08f * massive - 0.07f * petite + 0.06f * big;
    // Measured by tools/makehuman/build_check.py (arms hanging at the side, thighs of a standing body).
    const float belly = std::max(0.0f, build::placed(s.fatBelly, s.weight)) * obese;
    const float hips = std::max(0.0f, build::placed(s.fatHips, s.weight)) * obese;
    out.armClear = std::min(36.0f, 27.0f * obese + 20.0f * massive + 6.0f * belly + 4.0f * hips);
    out.legClear = std::min(12.0f, 7.0f * obese + 4.0f * massive + 3.0f * hips);
    return out;
}

// The garments' bend shapes (GarmentBends.h) were made on the average body; a bigger one folds deeper, and needs them this
// many times over (build_check.py measures it).
inline float clothBend(const BodySliders& s) { return 1.0f + 0.8f * std::max(obeseOf(s), massiveOf(s)); }

// The same person with the new bodies switched off (Pawns.BodyBuilds 0): as near as the old sliders came, and nothing that came
// in with builds, so the body, the clothes and the skeleton are exactly the old ones.
inline BodySliders withoutBuilds(const BodySliders& s) {
    BodySliders out;
    out.female = s.female;
    out.weight = std::clamp(s.weight, -1.0f, 1.0f);
    out.muscle = std::clamp(s.muscle, -1.0f, 1.0f);
    return out;
}

// How strongly the muscles' own lines show in the skin (0 .. 1): muscle draws them, fat covers them.
inline float muscleDefinition(const BodySliders& s) {
    const float muscle = 0.55f * build::unit(s.muscle) + 0.45f * build::unit(s.muscle - 1.0f);
    const float cover = build::unit(1.0f - 0.9f * build::unit(s.weight) - build::unit(s.weight - 1.0f));
    const float lean = 0.15f * build::unit(-s.weight);
    const float natural = (muscle + lean) * cover;
    const float d = std::clamp(s.definition, -1.0f, 1.0f);
    return build::unit(d >= 0.0f ? natural + d * (0.25f + 0.75f * build::unit(s.muscle)) * std::max(cover, 0.2f) * (1.0f - natural)
                                 : natural * (1.0f + d));
}

// Veins stand out on a lean, muscular body (the skin material's "SkinVeins", 0 .. 1).
inline float veins(const BodySliders& s) {
    return build::unit(build::unit(s.muscle - 0.6f) * build::unit(1.0f - build::unit(s.weight + 0.1f) * 1.4f) *
                       (0.7f + 0.3f * std::clamp(s.definition, -1.0f, 1.0f)));
}

// How far the body stands out in front of itself, in the units the weight slider had (two people embracing keep this much
// further apart: docs/design/pair-motions.md).
inline float bodyGirth(const BodySliders& s) {
    return s.weight + (s.weight > 1.0f ? 1.6f * obeseOf(s) - (s.weight - 1.0f) : 0.0f) + 0.8f * massiveOf(s) +
           0.8f * std::max(0.0f, build::placed(s.fatBelly, s.weight));
}

// Who gets an unusual build. Most people stay as the older roll makes them (weight and muscle within -1 .. 1); a few are
// taken further, by three numbers of 0 .. 1 of their own. About 1 in 14 is clearly fat, 1 in 60 very obese; 1 in 30 very
// muscular, 1 in 300 a giant.
template <typename Rand>
void rollBuild(BodySliders& s, Rand&& rand) {
    const float who = rand();
    const float much = rand();
    const float kind = rand();
    if (who < 0.070f) {
        s.weight = 1.0f + 0.95f * much * much * much + 0.1f * much;
    } else if (who < 0.105f) {
        const float most = s.female ? 0.70f : 1.0f;
        s.muscle = 0.9f + most * 1.1f * std::pow(much, 5.0f) + 0.25f * much;
        s.weight = std::min(s.weight, 0.3f);
    }
    s.weight = std::min(s.weight, 2.0f);
    s.muscle = std::min(s.muscle, 2.0f);
    // Where it sits: everyone a little different; women more on the hips, men more on the belly.
    const auto spread = [&rand]() { return (rand() + rand() + rand() - 1.5f) / 1.5f; };
    s.fatBelly = std::clamp(0.55f * spread() + (s.female ? -0.10f : 0.12f), -1.0f, 1.0f);
    s.fatHips = std::clamp(0.55f * spread() + (s.female ? 0.15f : -0.12f), -1.0f, 1.0f);
    s.fatUpper = std::clamp(0.5f * spread(), -1.0f, 1.0f);
    s.muscleTorso = std::clamp(0.4f * spread(), -1.0f, 1.0f);
    s.muscleArms = std::clamp(0.4f * spread(), -1.0f, 1.0f);
    s.muscleLegs = std::clamp(0.4f * spread() + (s.female ? 0.1f : 0.0f), -1.0f, 1.0f);
    s.definition = std::clamp(0.5f * spread(), -1.0f, 1.0f);
    s.frame = std::clamp(0.75f * spread() + (kind < 0.04f ? -0.4f : (kind > 0.96f ? 0.4f : 0.0f)), -1.0f, 1.0f);
}

}  // namespace colony
