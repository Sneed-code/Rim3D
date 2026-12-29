#pragma once

#include "ColonySim/Api.h"

#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// What the player has set in the quest tuning menu (docs/design/world-quests.md "The tuning menu"): how often each kind of
// side quest, twist and ending comes up, how hard they are and what they pay. The knobs are a def (Rules/QuestTuning.json) plus
// one for every quest, twist, ending, enemy and place there is, so new content has its knob by itself. A game keeps only what
// was changed (QuestSystemState::tuning). The story's quests have no knobs.

struct QuestTune {
    std::string key;
    float value = 0.0f;
};

struct QuestKnob {
    std::string key;     // "pay.factor", "kind.Errand_Rescue", "ending.Errand_Rescue.keep"
    std::string group;   // the heading it stands under
    std::string label;
    std::string help;
    std::string unit;    // "x", "days", "%" (value 0 to 1), "" or "onoff" (0 or 1)
    float low = 0.0f;
    float high = 1.0f;
    float step = 0.05f;
    float usual = 0.0f;  // what the game ships with
};

// A named set of knobs, one click ("Hard"). Knobs it doesn't name stay as they are.
struct QuestPreset {
    std::string label;
    std::string help;
    std::vector<QuestTune> set;
};

class COLONY_API QuestTuning {
public:
    explicit QuestTuning(const DefDatabase& defs);
    const std::vector<QuestKnob>& knobs() const { return knobs_; }
    const std::vector<QuestPreset>& presets() const { return presets_; }
    // All of this preset's knobs stand at its values. The first preset that does is the one the menu lights up.
    bool matches(const std::vector<QuestTune>& set, const QuestPreset& preset) const;
    const QuestKnob* knob(const std::string& key) const;
    // The value in force: what was set, else the usual one, else `fallback` (no such knob).
    float value(const std::vector<QuestTune>& set, const std::string& key, float fallback) const;
    // Known knobs only, each once, held to its range, those at their usual value left out, in the knobs' order.
    std::vector<QuestTune> tidy(const std::vector<QuestTune>& wanted) const;

private:
    std::vector<QuestKnob> knobs_;
    std::vector<QuestPreset> presets_;
};

// The settings as text, a "key = value" line each: what the menu keeps in a file and copies to the clipboard.
COLONY_API std::string questTuningText(const std::vector<QuestTune>& set);
// Reads it back; lines that are empty or start with # are skipped. False if a line is none of these (`error` says which).
COLONY_API bool questTuningRead(const std::string& text, std::vector<QuestTune>& out, std::string& error);

}  // namespace colony
