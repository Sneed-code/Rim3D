#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SimPicking.h"

#include "OverseerSubsystem.generated.h"

class AOverseerPawn;
class UMaterialInterface;
class USimSubsystem;

/**
 * The overseer's view of the colony: the camera pawn, what is selected, and the ImGui panels
 * (speed controls at the top, the inspect panel at the bottom left, a key hint at the bottom
 * right). It reads the sim only through USimSubsystem. Start it with -Overseer on the command line
 * or Overseer.Enter in the console; the protagonist task (U9) switches between this and direct play.
 * Console: Overseer.Enter, Overseer.UI (0 hides the panels).
 */
UCLASS()
class RIM3D_API UOverseerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Spawns the camera pawn over the middle of the map and makes the first player control it. */
	AOverseerPawn* EnterOverseerMode();
	AOverseerPawn* GetOverseerPawn() const;
	/** True while the overseer's screen is in use: its view, or its panels over the walking view (the build screen, B in
	 *  direct mode). The bar, the panels and the order tools all go by this. */
	bool IsOverseerActive() const;
	/** True only while the overseer's own top-down camera is the view (the levels cutaway and the roofs go by this). */
	bool IsOverseerCamera() const;
	/** Roofs, ceilings and the floors above shown in the overseer view (the ToggleRoofs key, \; sneed 2026-12-06: off at
	 *  start). Off, they are cut away as before; their shade and shelter stay either way. */
	bool AreRoofsShown() const { return bShowRoofs; }
	void ToggleRoofs() { bShowRoofs = !bShowRoofs; }
	/** Resource outlines (the ToggleResources key, U; sneed 2026-12-07, off at start): drawn over everything, so they show
	 *  through jungle and roofs. Blue: ore you can see from outside (not inside the rock) and steam geysers; red: useful things
	 *  lying about to grab (not in a stockpile); yellow: guns, clothes and crafted things lying about. */
	bool AreResourcesShown() const { return bShowResources; }
	void ToggleResources() { bShowResources = !bShowResources; NextResourceScan = 0.0; }
	/** Hides the overseer's panels while another view has the player controller (direct mode,
	 *  U9). The camera pawn stays, with its focus, distance and the selection. EnterOverseerMode
	 *  brings it back. */
	void LeaveOverseerMode() { bActive = false; bUiOverDirect = false; }
	/**
	 * The overseer's panels (bar, Build menu, order tools, inspect) over the walking view, which keeps its camera
	 * (sneed 2026-11-25: "B just toggles the overseer interface without the view"; UProtagonistSubsystem::OpenBuildUi).
	 * The camera pawn is made if there is none but not given the player controller. False if it could not be made.
	 */
	bool SetUiOverDirectView(bool bOn);
	bool IsUiOverDirectView() const;

	/** The first (main) thing or cell selected; the inspect panel shows it. More things may be selected with it. */
	const FSimPick& GetSelection() const { return Selection; }
	/** Selects what was picked, alone. An empty pick clears the selection. */
	void Select(const FSimPick& Pick);
	/** Selects several things at once (a drag box); the first is the main one. An empty list clears the selection. */
	void SelectThings(const TArray<colony::Entity>& Things);
	/** Adds a thing to the selection, or takes it out if it is in already (shift click). */
	void ToggleThingSelected(colony::Entity Thing);
	/** Every thing selected, the main one first (none for a selected cell). */
	void GetSelectedThings(TArray<colony::Entity>& Out) const;
	bool IsThingSelected(colony::Entity Thing) const;
	int32 GetSelectedCount() const { return Selection.Kind == ESimPickKind::Thing ? 1 + Extra.Num() : (Selection.IsValid() ? 1 : 0); }
	void ClearSelection();
	/** Centres the camera on the selection (a thing or a cell). */
	void FocusOnSelection();
	/** Centres the camera on you (the protagonist), else the first colonist; selects them if asked. False with no colonists. */
	bool FocusOnColonists(bool bSelect);

	/**
	 * What a drag box from A to B (viewport pixels) selects, in sneed's order (docs/design/ui-layout.md "Selecting"):
	 * people (your colonists first, then anyone else), else animals, else things of the same kind as the one nearest the
	 * box's start. Fills `Out`; empty if the box holds nothing.
	 */
	void FindThingsInBox(const FVector2D& A, const FVector2D& B, TArray<colony::Entity>& Out) const;

	/** The left button went down on the world with no tool in hand: a click or the start of a drag box (viewport pixels). */
	void BeginSelectPress(const FVector2D& Screen);
	/** The cursor moved while it is held: past a few pixels it becomes a drag box, drawn until the release. */
	void UpdateSelectPress(const FVector2D& Screen);
	/** The left button came up: a drag box selects what is in it, a click what is under the cursor; shift adds to (or takes
	 *  from) the selection. False if no press was started here. */
	bool EndSelectPress(const FVector2D& Screen, bool bAdd);
	bool IsDragBoxActive() const { return bBoxActive; }

	/** Frames in which the ImGui panels were drawn: 0 means ImGui never became usable. */
	int32 GetPanelFramesDrawn() const { return PanelFramesDrawn; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	bool bShowRoofs = false;
	bool bShowResources = false;
	double NextResourceScan = 0.0;
	/** One outline: a box on the ground (world cm) and its colour (0 blue, 1 red, 2 yellow). */
	struct FResourceMark
	{
		FVector Centre = FVector::ZeroVector;
		float HalfX = 50.0f;
		float HalfY = 50.0f;
		uint8 Kind = 0;
	};
	TArray<FResourceMark> ResourceMarks;
	void ScanResourceMarks(const USimSubsystem& Bridge);
	void DrawResourceMarks(const USimSubsystem& Bridge);
	/** Hold Alt (sneed 2026-12-11): every item lying on the map gets a label with what it is (OverseerLabels.cpp). */
	void DrawItemLabels(const USimSubsystem& Bridge);
	/** A building being taken down shows the hit points it loses as floating numbers and a bar (sneed 2026-12-11). */
	void DrawDeconstructDamage(const USimSubsystem& Bridge, float DeltaTime);
	struct FTakenDown
	{
		int32 LastHp = 0;
		int32 MaxHp = 0;
		double LastSeen = 0.0;
		float Pending = 0.0f;
		double NextNumber = 0.0;
		FVector At = FVector::ZeroVector;
	};
	TMap<uint32, FTakenDown> TakenDown;
	struct FTakenDownNumber
	{
		FVector At = FVector::ZeroVector;
		float Amount = 0.0f;
		float Age = 0.0f;
	};
	TArray<FTakenDownNumber> TakenDownNumbers;
public:
	/** Labels drawn by the last Alt frame, and deconstruct damage numbers put up (smoke tests). */
	int32 GetItemLabelsDrawn() const { return ItemLabelsDrawn; }
	int32 GetTakenDownNumbersShown() const { return TakenDownNumbersShown; }
private:
	int32 ItemLabelsDrawn = 0;
	int32 TakenDownNumbersShown = 0;
	/** Drops a picked zone (UOrdersSubsystem's zone panel). */
	void ClearZonePick();
	/** Spawns the camera pawn (not possessed) if there is none. */
	bool MakeCameraPawn();
	void DrawSelectionHighlight(const USimSubsystem& Bridge) const;
	void DrawPanels(USimSubsystem& Bridge);
	/** Outlines of people and buildings hidden behind trees, roofs and walls (sneed 2026-11-25; SeeThroughArt). */
	void UpdateSeeThrough(const USimSubsystem& Bridge);

	UPROPERTY()
	TObjectPtr<AOverseerPawn> Pawn;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SeeThroughMaterial;
	bool bSeeThroughLoaded = false;
	bool bSeeThroughOnCamera = false;
	double NextSeeThroughMark = 0.0;

	FSimPick Selection;
	/** Things selected with the main one (Selection), in the order picked. */
	TArray<colony::Entity> Extra;
	/** Clicks on one spot go round what is there (sneed 2026-12-04): pawns, other things, the zone, plans, the tile. */
	bool bHaveLastClick = false;
	colony::CellPos LastClickCell;
	// Double click (sneed 2026-12-05): a second plain click on the same spot soon after the first selects every thing of the
	// same kind on screen.
	double LastPressSeconds = -1.0;
	uint64 LastPressFrame = 0;
	FVector2D LastPressScreen = FVector2D::ZeroVector;
	bool SelectSameKindOnScreen(colony::Entity Thing);
	/** The click cycle (EndSelectPress): picks the next of what is under the cursor; false when nothing is there. */
	bool SelectCycleAt(const FVector2D& Screen);
	bool bBoxPressed = false;
	bool bBoxActive = false;
	FVector2D BoxStart = FVector2D::ZeroVector;
	FVector2D BoxEnd = FVector2D::ZeroVector;
	int32 PanelFramesDrawn = 0;
	bool bActive = false;
	bool bUiOverDirect = false;
};
