#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/QuestTuning.h"

#include <string>
#include <vector>

#include "QuestTuningSubsystem.generated.h"

class USimSubsystem;

/** What the tuning menu drew and did (smoke test `quests`). */
struct FQuestTuningStats
{
	/** Rows (knobs) drawn in the last frame the menu was open. */
	int32 Rows = 0;
	int32 CommandsSent = 0;
};

/**
 * The menu that tunes the difficulty of the game (docs/design/difficulty.md) and side quests (docs/design/world-quests.md "The
 * tuning menu"), drawn inside the quest window behind its "Difficulty and tuning" button and as the settings' Difficulty page:
 * presets from peaceful to brutal, how much level, wealth and time count, how often quests come, how hard, what they pay, and every kind of quest, twist, ending, enemy and place on its
 * own. The knobs come from the sim (colony::QuestTuning), so new content shows up by itself.
 *
 * A change goes to the sim at once (QuestTuningCommand) and to Saved/QuestTuning.txt, which every game started or loaded later
 * gets too. Copy and Paste move the settings as text; tools/quest_defaults.py makes such a text the game's own numbers.
 * Smoke tests neither read nor write the file.
 */
UCLASS()
class RIM3D_API UQuestTuningSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Draws the menu into the ImGui window that is open. */
	void Draw(USimSubsystem& Bridge, float Scale);

	// ---- What a click does (the menu calls these; the smoke test calls them too) ----------------
	/** Sets one knob; false if there is none of that name. */
	bool SetKnob(const std::string& Key, float Value);
	/** One of the difficulty presets by its name ("Hard"); the knobs it doesn't name stay as they are. */
	bool SetPreset(const std::string& Label);
	/** Everything back to the game's own numbers. */
	void ResetAll();
	/** The settings as text, and from text; false (nothing changed) if it can't be read. */
	FString GetText() const;
	bool SetText(const FString& Text);
	/** Makes an offer of this kind now, whatever the day. */
	void OfferNow(const std::string& Kind);
	/** What is changed from the game's own numbers. */
	int32 CountChanged() const { return static_cast<int32>(Set.size()); }

	const FQuestTuningStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	void Apply(std::vector<colony::QuestTune> Wanted);
	void DrawKnob(const colony::QuestKnob& Knob, float Value, float Scale);

	std::vector<colony::QuestTune> Set;
	/** The slider being dragged and its value until it is let go. */
	std::string DragKey;
	float DragValue = 0.0f;
	bool bAskReset = false;
	FString Note;
	int32 ContentGeneration = -1;
	FQuestTuningStats Stats;
};
