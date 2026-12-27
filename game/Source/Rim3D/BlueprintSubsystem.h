#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Blueprints.h"
#include "ColonySim/Grid.h"

#include "BlueprintSubsystem.generated.h"

class ULineBatchComponent;
class USimSubsystem;

/** One saved blueprint on disk. */
struct FSavedBlueprintFile
{
	FString Path;
	FString Name;
	colony::SavedBlueprint Blueprint;
	FDateTime Stamp;
	/** A pre-made blueprint shipped with the game (data/blueprints): read only, listed first. */
	bool bPreset = false;
};

/**
 * Saved blueprints (sneed 2026-12-05, docs/design/blueprints.md), the bottom bar's Blueprint tab:
 *
 * - "Set blueprint": a drag on the ground (UOrdersSubsystem's BlueprintArea tool) picks everything the colony could build
 *   that stands there (buildings and plans, floors, windows; never people, animals or items); a new drag replaces it,
 *   Enter keeps it and asks for a name, and it is saved as a file in Saved/Blueprints, outside the save games, so every
 *   game has it.
 * - Up to 25 saved blueprints are buttons in the tab's box, bottom left. Picking one carries its ghost (the BlueprintPaste
 *   tool): R turns it, a click pastes it as plans (the sim checks each as if planned by hand), right click or Esc stops.
 *   Right click on a saved button deletes it (twice to be sure).
 *
 * - Pre-made blueprints (data/blueprints/*.json, e.g. the vehicle workshop) are listed first under "Pre-made": pasted
 *   the same way, never deleted. Their parts can stand on upper levels (BlueprintPart::level): the sim keeps those plans
 *   until the floor under them is built (Construction::deferredPlans).
 *
 * Nothing here is game state: the files are the player's, the plans go through ordinary PlaceBlueprintCommands.
 */
UCLASS()
class RIM3D_API UBlueprintSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual void Deinitialize() override;
	virtual TStatId GetStatId() const override;

	/** Where the files live (Saved/Blueprints). */
	static FString Folder();
	/** Where the pre-made ones live (the data folder's blueprints). */
	FString PresetFolder() const;
	/** Reads every file in the folder again, newest first. */
	void ReloadLibrary();
	const TArray<FSavedBlueprintFile>& GetLibrary() const { return Library; }

	/** Set blueprint on: the area tool in hand, nothing picked yet. */
	void StartSetting();
	/** The area tool's drag ended over `Rect`: picks what stands there (replacing any earlier pick). */
	void OnAreaDragged(const colony::CellRect& Rect);
	/** What the last drag picked (no parts: nothing yet). */
	const colony::SavedBlueprint& GetPending() const { return Pending; }
	/** Enter: keeps the pick and asks for its name. False with nothing picked. */
	bool ConfirmPending();
	/** Saves the pick under `Name` as a new file (a number added if the name is taken). False if it could not be written. */
	bool SavePending(const FString& Name);

	/** Picks saved blueprint `Index` (of GetLibrary) to paste: its ghost follows the cursor. */
	bool StartPaste(int32 Index);
	/** R while pasting: a quarter turn clockwise. */
	void TurnPaste();
	/** A click while pasting: plans the blueprint with its middle on `Cell`. Returns how many plans went down. */
	int32 PasteAt(colony::CellPos Cell);
	/** Deletes a saved file. */
	bool DeleteSaved(int32 Index);

	bool IsSetting() const { return bSetting; }
	bool IsNaming() const { return bNaming; }
	bool IsPasting() const { return PasteIndex != INDEX_NONE; }
	/** The last thing done, for the box and the smoke test. */
	const FString& GetLastMessage() const { return Message; }
	int32 GetPanelFrames() const { return PanelFrames; }
	/** How often the ghost was worked out (docs/design/frame-cost.md): when it moves, and a few times a second. */
	int32 GetGhostBuilds() const { return GhostBuilds; }
	/** The ghost's outlines standing now, for the smoke test. */
	bool IsGhostUp() const { return bGhostUp; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	void StopAll();
	void DrawPanel();
	void DrawNaming(float Scale);
	void DrawGhost(USimSubsystem& Bridge);
	/** Works the ghost's outlines out again into GhostLines. */
	void BuildGhost(USimSubsystem& Bridge);
	void ClearGhost();
	/** The pasted blueprint's lowest corner when its middle is on `Cell`. A pre-made building held near one of its kind that
	 *  stands already locks onto it, so placing it again brings back only what is missing (sneed 2026-12-25). */
	colony::CellPos PasteCorner(colony::CellPos Cell) const;
	/** Fills the stuff of parts saved without one (a laid floor) with one they can be made of. */
	void FillMissingStuff(const USimSubsystem& Bridge, colony::SavedBlueprint& Blueprint) const;
	void Say(const FString& Text);
	/** Adds the blueprint files of `Dir` to the library. */
	void ReadFolder(const FString& Dir, bool bPresets);
	/** One button of the panel's list. */
	void DrawLibraryButton(int32 Index, float TileWidth, float ButtonHeight, float Scale);

	TArray<FSavedBlueprintFile> Library;  // pre-made first (PresetCount of them), then the saved ones, newest first
	int32 PresetCount = 0;
	bool bLibraryRead = false;
	bool bSetting = false;
	bool bNaming = false;
	char NameBuffer[64] = {};
	bool bFocusName = false;
	colony::SavedBlueprint Pending;
	colony::CellRect PendingArea;
	int32 PasteIndex = INDEX_NONE;
	int32 PasteTurns = 0;
	colony::SavedBlueprint PasteShape;
	/** The corner found last for the ghost: looked for again when the mouse moves to another cell, and twice a second. */
	colony::CellPos GhostCell;
	colony::CellPos GhostCorner;
	double GhostCornerUntil = 0.0;
	/** Right click on a saved button: a second one within a few seconds deletes it. */
	int32 DeleteArmed = INDEX_NONE;
	double DeleteArmedUntil = 0.0;
	FString Message;
	double MessageUntil = 0.0;
	int32 PanelFrames = 0;
	/** What the standing ghost was made for: it is made again when this changes, and every BpGhostSeconds. */
	struct FGhostKey
	{
		bool bArea = false;
		bool bPaste = false;
		int32 Index = INDEX_NONE;
		int32 Turns = 0;
		int32 Parts = 0;
		FIntVector Corner = FIntVector::ZeroValue;
		FIntVector4 Area = FIntVector4(0, 0, 0, 0);
		FVector Origin = FVector::ZeroVector;
		bool operator==(const FGhostKey& Other) const
		{
			return bArea == Other.bArea && bPaste == Other.bPaste && Index == Other.Index && Turns == Other.Turns && Parts == Other.Parts && Corner == Other.Corner &&
				Area == Other.Area && Origin == Other.Origin;
		}
	};
	UPROPERTY(Transient)
	TObjectPtr<ULineBatchComponent> GhostLines;
	FGhostKey GhostKey;
	bool bGhostUp = false;
	uint64 GhostFrame = 0;
	double GhostUntil = 0.0;
	int32 GhostBuilds = 0;
	int32 ContentGeneration = -1;
};
