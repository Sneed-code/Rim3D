#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/AbilityTuning.h"

#include <string>
#include <vector>

#include "AbilityTuningSubsystem.generated.h"

class USimSubsystem;

/** What the master menu drew and did (smoke test `spells`). */
struct FAbilityTuningStats
{
	/** Rows (numbers) drawn in the last frame the menu was open. */
	int32 Rows = 0;
	int32 CommandsSent = 0;
};

/**
 * The master menu of spells, moves and talents (sneed 2026-12-29, docs/design/ability-tuning.md), the settings' page "Spells and
 * moves": a slider for every number of every one of them, found by name, and the two switches for what they leave alone. The
 * numbers come from the sim (colony::AbilityTuning), which makes one of every number in the defs, so whatever is new shows up by itself.
 *
 * A change goes to the sim at once (AbilityTuningCommand) and to Saved/AbilityTuning.txt, which holds only what was changed and
 * alone decides for every game started or loaded later (sneed 2026-12-31: a file of its own, missing or damaged is the defaults). Copy and Paste move the settings as text; tools/ability_defaults.py makes such a text the game's own numbers:
 * that locks them in. Smoke tests neither read nor write the file.
 */
UCLASS()
class RIM3D_API UAbilityTuningSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Draws the menu into the ImGui window that is open. */
	void Draw(float Scale);

	// ---- What a click does (the menu calls these; the smoke test calls them too) ----------------
	/** Sets one number; false if there is none of that name. */
	bool SetKnob(const std::string& Key, float Value);
	/** One back to the game's own number, those of one spell or move, or all of them. */
	void Reset(const std::string& Key);
	void ResetPage(const std::string& Group, const std::string& Page);
	void ResetAll();
	/** The settings as text, and from text; false (nothing changed) if it can't be read. */
	FString GetText() const;
	bool SetText(const FString& Text);
	int32 CountChanged() const { return static_cast<int32>(Set.size()); }

	/** What every spell and move of the player's leaves alone: people who are no enemies; buildings and loose things. */
	bool SparesFriends() const;
	bool SparesBuildings() const;
	void SetSpares(bool bFriends, bool bBuildings);

	const FAbilityTuningStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	void Apply(std::vector<colony::AbilityTune> Wanted);
	void SubmitSet(USimSubsystem& Bridge);
	void SubmitSpares(USimSubsystem& Bridge, bool bFriends, bool bBuildings);
	void DrawKnob(const colony::AbilityKnob& Knob, float Value, float Scale);
	void DrawKnobSlider(const colony::AbilityKnob& Knob, float Value, float Scale);

	std::vector<colony::AbilityTune> Set;
	/** The slider being dragged and its value until it is let go. */
	std::string DragKey;
	float DragValue = 0.0f;
	bool bAskReset = false;
	FString Note;
	/** What is looked for in the names. */
	char Search[64] = {0};
	/** The game and the map that have the settings already. */
	int32 AppliedGeneration = -1;
	const void* AppliedSim = nullptr;
	FAbilityTuningStats Stats;
};
