#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Squads.h"

#include "SimPicking.h"

#include <vector>

#include "OrdersSubsystem.generated.h"

class AActor;
class IInputProcessor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class USimSubsystem;
class UTexture;
class UTextureRenderTarget2D;
class USceneCaptureComponent2D;
class UStaticMeshComponent;

/** The RTS squad command layer (OrdersSquads.cpp, docs/design/squads.md): the goal a squad button armed, given by the next
 *  left click on the map. None: nothing armed. */
enum class EOrdersSquadPick : uint8
{
	None,
	Move,
	AttackMove,
	Hold,
	Guard,
	ArmyAttack,	 // a commander takes them there (docs/design/commander.md)
	ArmyDefend,
};

/** What the next click or drag of the left mouse button does (docs/design/orders.md). None: it selects, as before. */
enum class EOrderTool : uint8
{
	None,
	/** Plans the chosen building: a click, or a drag along a line for a 1 x 1 building. */
	Build,
	/** Drag a rectangle: a stockpile zone of its free cells. */
	Stockpile,
	/** Drag a rectangle: takes its cells out of their zones. */
	RemoveZone,
	/** Drag a rectangle: marks rock for mining, plants for cutting, plants for harvesting. */
	Mine,
	Chop,
	Harvest,
	/** Drag a rectangle: takes off marks, plans and frames in it, and the deconstruct mark of buildings. */
	Cancel,
	/** Drag a rectangle: marks the finished buildings in it to be taken down. */
	Deconstruct,
	/** Drag a rectangle: a growing zone of its free soil cells, sown with the chosen crop (GetGrowCrop). */
	Grow,
	/** Drag a rectangle: marks the laid floors in it to be taken up (DesignationKind::RemoveFloor). */
	RemoveFloor,
	/** Drag a rectangle: adds its cells to the landing zone, where shuttles set down (docs/design/landing.md). */
	LandingZone,
	/** Drag a rectangle: takes its cells out of the landing zone. */
	RemoveLandingZone,
	/** Drag a rectangle: plans its ground dug or filled flat to the height of the cell the drag starts on, nudged by
	 *  the Raise / Lower buttons (docs/design/earthworks.md). */
	LevelEarth,
	/** Drag a rectangle: drops the earthworks planned in it. */
	CancelEarth,
	/** Drag a rectangle: adds its cells to the allowed area picked with SetAreaTool (docs/design/areas.md). */
	PaintArea,
	/** Drag a rectangle: takes its cells out of that area. */
	EraseArea,
	/** Drag a rectangle: an animal zone of its free cells (docs/design/husbandry.md); fenced in all round, it is a pen. */
	AnimalZone,
	/** Drag a rectangle: marks the wild animals in it to be tamed or hunted, the tame ones to be slaughtered. */
	Tame,
	Hunt,
	Slaughter,
	/** Drag a rectangle: marks its cells for a roof, which builders put up where walls hold it (docs/design/roofs.md
	 *  "Roof areas"); NoRoofArea marks them to stay open (builders take a built roof off); ClearRoofArea takes the marks off. */
	RoofArea,
	NoRoofArea,
	ClearRoofArea,
	/** Drag a rectangle: picks what a saved blueprint keeps (UBlueprintSubsystem, the Blueprint tab's Set blueprint). */
	BlueprintArea,
	/** A click: pastes the picked saved blueprint as plans (UBlueprintSubsystem draws its ghost; R turns it). */
	BlueprintPaste,
	/** Clicks: the road tools (URoadSubsystem: draw a road through points, add a crossing, repair, remove). */
	Road,
	/** A click: picks a place or a thing for UDefensePanelSubsystem (where a mortar aims, a defender's post, the shelter). */
	PanelPick,
	/** Drag a rectangle over water: a fishing ground (docs/design/fishing.md). */
	FishingGround,
};

/** The kinds of zone that can be picked to see and change their settings (docs/design/orders.md "Zone settings"). */
enum class EZoneKind : uint8
{
	None,
	Stockpile,
	Growing,
	Animal,
	Fishing,
};

/** What the orders overlay draws (smoke test `orders`). */
struct FOrdersStats
{
	/** Instances of the mark overlay, by kind: mine, cut and harvest marks, deconstruct marks, and stockpile cells. */
	int32 MineMarks = 0;
	int32 CutMarks = 0;
	int32 HarvestMarks = 0;
	int32 DeconstructMarks = 0;
	int32 ZoneCells = 0;
	/** Cells of growing zones drawn. */
	int32 GrowCells = 0;
	/** Cells of the landing zone drawn. */
	int32 LandingCells = 0;
	/** Cells of animal zones and pens drawn. */
	int32 AnimalZoneCells = 0;
	/** Instances of the placement ghost (valid, invalid). */
	int32 GhostValid = 0;
	int32 GhostInvalid = 0;
	/** How many times the overlay was rebuilt since the sim last started. */
	int64 OverlayRebuilds = 0;
	/** Build tile pictures made from the buildings' own meshes since the sim last started. */
	int32 TileIconsMade = 0;
};

/**
 * The player's orders (task U7, docs/design/orders.md): the architect menu, the marks overlay and the
 * draft, move and attack orders. Everything it does is a command to the sim (USimSubsystem::Submit);
 * everything it draws comes from the snapshot or from a tool in the middle of a drag.
 *
 * - Tools: Build (one of the buildings the defs let the player plan, made of a stuff, with a grid-snapped
 *   see-through ghost that is green where it can be placed and red where it can't, R turns it), stockpile
 *   zones, the Mine, Chop and Harvest marks, Cancel and Deconstruct. All but a click on a building are
 *   dragged out as a rectangle on the ground (a 1 x 1 building as a line).
 * - Marks overlay: the sim's designations, stockpile cells and deconstruct marks drawn as instanced
 *   meshes (an orange ring and post for rock to mine, a green one for a tree to cut, yellow for
 *   something to harvest, a red plate on a building to take down, a blue tile for a stockpile cell).
 *   Rebuilt only when the marks change.
 * - Fighting: R drafts the selected colonist (or turns the ghost, with a tool in hand); with a drafted colonist
 *   selected, a right click on the ground is a move order and on an enemy an attack order; the
 *   Alarm button drafts every colonist. Drafted colonists get a red ring, a line to the cell they hold
 *   and one to the target they shoot at.
 *
 * It only works while the overseer view is the one in use. Orders given while the game is paused make the sim
 * step once so the marks and plans show at once. Console: Orders.Marks 0 hides the overlay.
 */
UCLASS()
class RIM3D_API UOrdersSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Keys 1, 2 and 3 with a wall in hand set its storeys instead of the game speed: true if it took the key. */
	bool HandleWallStoreyKey(int32 Storeys);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- The gun range's spawn menu (docs/design/gun-range.md "Spawn menu") ---------------------
	/** B in the gun range (sneed 2026-12-08): every building there is, A to Z down the columns, an X by the ones without a
	 *  model of their own; a click picks one up as a ghost under the cursor like a plan, and a click on the ground builds it
	 *  at once (SpawnThingCommand). Right click puts it down and shows the list again; Esc or B closes the menu. Drawn over
	 *  the walking view's build screen (UProtagonistSubsystem::OpenBuildUi) with the Build menu shut. */
	bool IsSpawnMenuOpen() const { return bSpawnMenuOpen; }
	void SetSpawnMenuOpen(bool bOpen);
	/** Picks building `DefName` up to be built at once where the next click puts it (any building, research or not). */
	bool SelectInstantBuilding(const FString& DefName);
	bool IsInstantBuilding() const { return Tool == EOrderTool::Build && bInstantBuild; }
	/** Rows of the spawn list last drawn, and how many of them had no model (smoke tests). */
	int32 GetSpawnMenuEntries() const { return SpawnEntries.Num(); }
	int32 GetSpawnMenuMissing() const;

	// ---- The Build tab (docs/design/ui-layout.md) --------------------------------------------
	/** The Build menu above the bottom bar: categories on the left, the category's tiles beside them. The bar's Build tab opens it. */
	bool IsBuildMenuOpen() const { return bBuildMenuOpen; }
	/** Opens or closes the Build menu; closing it puts down the tool in hand. */
	void SetBuildMenuOpen(bool bOpen);
	/** The open category's label ("Orders", "Zone", "Structure", ...), empty for none. */
	const FString& GetOpenCategory() const { return OpenCategory; }
	void SetOpenCategory(const FString& Category) { OpenCategory = Category; }
	/** Heights last frame: what the six rows of category buttons take, and the two boxes as drawn (smoke `hud`). */
	FVector GetBuildMenuHeights() const { return FVector(BuildPanelHeight, BuildNavHeight, BuildTilesHeight); }
	/** The Build menu's rectangle last frame (ImGui pixels), so the selected panel can sit above it. */
	bool GetBuildMenuRect(FBox2D& Out) const
	{
		Out = BuildMenuRect;
		return bBuildMenuShown;
	}
	/** What a drag of the building in hand plans: one, a line, a room's outline or a filled rectangle. */
	colony::DragShape GetBuildShape() const { return BuildShape; }
	void SetBuildShape(colony::DragShape Shape) { BuildShape = Shape; }
	/** The wall tool's "Add ceiling" tick (C while a wall is in hand). */
	bool GetAddCeiling() const { return bAddCeiling; }
	void SetAddCeiling(bool bOn) { bAddCeiling = bOn; }

	// ---- Orders on selected things (sneed 2026-12-03) ---------------------------------------
	/** Under the selected thing's name: Cancel (C) for plans and frames, Deconstruct (X, again to take the mark off), and the
	 *  hotkeys for them. Every selected thing takes the order. */
	void DrawSelectedOrders(USimSubsystem& Bridge, const TArray<colony::Entity>& Things, float Scale);
	/** The same orders as RimWorld's command tiles, with icons and hotkey letters (BuildIntoBar::GizmoTile), in a row in the
	 *  current window: the bottom-left gizmo row right of the inspect box (sneed 2026-12-07). Hotkeys as DrawSelectedOrders. */
	void DrawSelectedGizmos(USimSubsystem& Bridge, const TArray<colony::Entity>& Things, float Size, float Scale, int32& Count);
	/** Marks the built ones to be taken down, or takes the marks off if every one is marked already. Count of commands. */
	int32 ToggleDeconstruct(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things);
	/** Takes back the plans and frames among them. Count of commands. */
	int32 ToggleRepair(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things);
	/** Tells every selected door, each with its whole row, to stay open, stay shut or go by itself (doors.md). */
	void OrderDoors(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things, colony::ThingMark Mark);
	/** U on knocked-over buildings (docs/design/solids.md): a builder stands them up; again calls it off. */
	int32 ToggleUpright(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things);
	/** Sends the colony at a selected brood mound, or calls it off (docs/design/monsters.md "Insects think"). */
	int32 ToggleNestOrder(const colony::ThingView& Nest);
	/** M on a selected building: the Build tool carries its ghost until a click picks the new place. */
	bool StartMove(const USimSubsystem& Bridge, colony::Entity Thing);
	int32 CancelPlans(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things);
	/** True if an order of what is selected has this hotkey (C cancel, X deconstruct, R repair or draft, M move). Those win
	 *  over the Build menu's tile letters and the ghost's turn (sneed 2026-12-05: "whenever i have a thing selected it always
	 *  takes priority on hotkeys if there are conflicts"). */
	bool SelectionClaimsKey(const FKey& Key) const;

	// ---- Tools ------------------------------------------------------------------------------
	EOrderTool GetTool() const { return Tool; }
	/** Picks a tool; stops a drag in progress. Build keeps the building last chosen. */
	void SetTool(EOrderTool NewTool);
	/** Picks the Build tool for this building def (a Things defName), made of the stuff with the most in stock unless `Stuff` names one. False if the def can't be built. */
	bool SelectBuilding(const FString& DefName, const FString& Stuff = FString());
	colony::DefId GetBuildDef() const { return BuildDef; }
	/** The build menu's hanging wire is in hand: its clicks and its ghost are UWireSubsystem's (docs/design/power-wires.md). */
	bool IsWireTool() const;
	/** The crop the Grow tool sows (a Things def such as Plant_Rice); rice until the player picks another. */
	colony::DefId GetGrowCrop() const { return GrowCrop; }
	/** Picks the Grow tool's crop by def name; false if it is not a crop the colony may grow. */
	bool SetGrowCrop(const FString& DefName);
	colony::DefId GetBuildStuff() const { return BuildStuff; }
	void SetBuildStuff(colony::DefId Stuff) { BuildStuff = Stuff; }
	colony::Rot4 GetBuildRotation() const { return BuildRot; }
	void RotateBuilding();
	/** Stops the tool and any drag. True if there was one. */
	bool CancelTool();
	/**
	 * Esc in the overseer (sneed 2026-12-10: "pressing escape gets you out of zone menus and build menus / ui"): one press
	 * puts down the tool, closes the Build menu or any bar window and lets go of the picked zone. True if any of that was
	 * there (then the selection stays and the game menu doesn't open).
	 */
	bool EscapeMenus();
	/** Delete (sneed 2026-12-10): deletes the picked zone, or cancels the selected plans (blueprints and frames). */
	bool DeleteSelected();
	/** Ctrl+Z: puts back the last zone deleted or plans cancelled (up to 20 steps). */
	bool UndoLast();
	int32 GetUndoDepth() const { return UndoSteps.Num(); }
	/** For the keys read ahead of ImGui (FOrdersClickProcessor): true when the key was used. */
	bool HandleSlateKey(const FKey& Key, bool bCtrl);
	/** True for a couple of frames after Esc closed menus here (the camera pawn's own Esc then does nothing more). */
	bool EscJustHandled() const { return GFrameCounter <= EscHandledFrame + 2; }
	/** Picks the PaintArea (bAdd) or EraseArea tool for allowed area `Area` (AreaView::id): the Areas window's Paint / Erase. */
	void SetAreaTool(uint32 Area, bool bAdd);
	/** The allowed area the area tools work on, and whose cells the overlay shows while one is in hand (0 for none). */
	uint32 GetAreaToolArea() const { return AreaToolArea; }

	// ---- Zone settings (sneed 2026-11-30, OrdersZonePanel.cpp) -----------------------------------
	/** Picks the zone under a screen point (viewport pixels): with the Build menu open a plain click on a zone does this, else
	 *  a shift click. Its settings panel opens above the Build menu (or above the bar). False if no zone is there. */
	bool SelectZoneAt(const FVector2D& Screen);
	/** Picks a zone by kind and id (tests); a zone that isn't there clears the pick. */
	void SelectZone(EZoneKind Kind, uint32 Id);
	/** The zone on a cell (growing, then stockpile, then animal); false when the cell has none. */
	bool ZoneAtCell(const colony::CellPos& Cell, EZoneKind& OutKind, uint32& OutId) const;
	void ClearZoneSelection()
	{
		ZoneKind = EZoneKind::None;
		SelectedZoneId = 0;
	}
	EZoneKind GetSelectedZoneKind() const { return ZoneKind; }
	uint32 GetSelectedZoneId() const { return SelectedZoneId; }
	/** The zone panel's rectangle last frame (ImGui pixels); false when it wasn't drawn. */
	bool GetZonePanelRect(FBox2D& Out) const
	{
		Out = ZonePanelRect;
		return bZonePanelShown;
	}
	/** Frames the crop details were shown under the cursor (smoke test `orders`). */
	int32 GetCropTipFrames() const { return CropTipFrames; }
	/** The picture of a def's model (a building, an item: a crop's harvest), or null until it is made; asking queues it. */
	UTexture* GetTileIcon(colony::DefId Def);

	// ---- Walking the colony (task U10, docs/design/handson.md) ---------------------------------
	/** In direct mode the Build tool still works: the crosshair aims the ghost, one click plans it. */
	bool IsDirectBuilding() const;
	/** The next (+1) or previous (-1) building in the menu; picks the Build tool if it wasn't. */
	bool CycleBuilding(int32 Direction);
	/** The next stuff the chosen building can be made of. */
	bool CycleStuff();
	/** "Wall (steel)" for the screen, empty with no building in hand. */
	FString GetBuildSummary() const;
	/** No cell under the crosshair: the ghost goes. */
	void ClearHover() { bHasHover = false; }
	/** Plans the building at the hovered cell. False if there is none or it can't go there. */
	bool PlaceAtHover();

	// ---- Mouse (called by the overseer pawn; the test calls the cell versions) ----------------
	/** Left button down: starts a drag if a tool is in hand. True if it took the click. */
	bool HandleLeftPressed(const FVector2D& Screen);
	/** Left button up: finishes the drag. True if it took the click. */
	bool HandleLeftReleased(const FVector2D& Screen);
	/**
	 * A left button event straight from Slate (FOrdersClickProcessor, ahead of the ImGui overlay's input handler). With a tool in hand
	 * and no ImGui window or popup under the cursor, a press on the world is the tool's, whatever ImGui's want-the-mouse flag or the
	 * player controller's key state says; the release ends the drag. `ScreenSpace` is a desktop position. True if it took the event.
	 */
	bool HandleSlateLeftButton(bool bPressed, const FVector2D& ScreenSpace);
	/** A desktop position as game viewport pixels; false outside the viewport. */
	bool ScreenToViewport(const FVector2D& ScreenSpace, FVector2D& OutPixel) const;
	/** Where Slate's cursor is, in game viewport pixels. */
	bool CursorViewportPosition(FVector2D& OutPixel) const;
	/** Right click: stops a tool, else with a drafted colonist selected a move or attack order. True if it did something. */
	bool HandleRightClick(const FVector2D& Screen);
	/** R: turns the building ghost, else drafts or undrafts the selected colonist. True if it did something. */
	bool HandleRotateOrDraftKey();

	// ---- The same by cell -------------------------------------------------------------------
	/** Where the cursor is, for the ghost and the dragged rectangle. */
	void SetHoverCell(colony::CellPos Cell);
	/** With false the cursor's position is not read from the mouse, so a test can point at cells itself. */
	void SetMouseDriven(bool bDriven) { bMouseDriven = bDriven; }
	void BeginDrag(colony::CellPos Cell);
	/** Ends the drag at `Cell` and gives the order. Returns how many commands it sent. */
	int32 EndDrag(colony::CellPos Cell);
	bool IsDragging() const { return bDragging; }
	/** Drafts or stands down one colonist (the colonist box's Draft button). */
	bool SetDraft(colony::Entity Pawn, bool bDraft);
	/** Frames the drag's numbers were drawn (smoke tests). */
	int64 GetDragCountFrames() const { return DragCountFrames; }
	int64 GetWallCountFrames() const { return WallCountFrames; }
	/** The cells a Build drag would plan now, in order, each the footprint's origin. */
	void GetBuildOrigins(TArray<colony::CellPos>& Out) const;
	/** Draws a cell rectangle's outline on the ground this frame (the drag outline's look), for other tools' ghosts. */
	void DrawCellRect(const colony::CellRect& Rect, const FColor& Color, float Thickness, float InsetCm = 0.0f) const;
	/** The same outline kept in `Into` until that is flushed: a ghost of a thousand parts is worked out once, not every frame. */
	void AddCellRect(ULineBatchComponent& Into, const colony::CellRect& Rect, const FColor& Color, float Thickness, float InsetCm = 0.0f) const;
	/** A bench's work spot (sneed 2026-12-07, Construction::workSpotOf): a small square in the cell with a tick towards the bench. */
	void DrawWorkSpot(const colony::CellPos& Spot, const colony::CellRect& Bench, const FColor& Color) const;
	/** Whether a building of this def could be planned here (the checks of Construction::placeBlueprint that don't need a command). */
	bool CanPlace(colony::DefId Def, colony::CellPos Origin, colony::Rot4 Rot) const;

	// ---- Fighting ---------------------------------------------------------------------------
	/** Drafts (or sends back to work) the selected colonist. False if none is selected. */
	bool DraftSelected(bool bDraft);
	bool ToggleDraftSelected();
	/** The Alarm button: drafts every colonist that isn't, or, when all are, sends them all back to work. Returns how many were changed. */
	int32 Alarm();
	/** The alarm as the date box's Draft / Stand down button (inside an ImGui window). */
	void DrawAlarmButton(USimSubsystem& Bridge);
	/** Move order for the selected, drafted colonist. */
	bool OrderMoveSelected(colony::CellPos Cell);
	/** Undrafted colonists selected, right click on work: "work here" (colony::PrioritizeWorkCommand) for each. */
	bool OrderWorkHereSelected(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const FSimPick& Pick);
	/** Right click on land past the map's edge: the selected colonists walk out there; on the map: those out there come back (colony::OutingCommand). False if it wasn't for them. */
	bool OrderOutingSelected(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const FSimPick& Pick);
	bool OrderAttackSelected(colony::Entity Target);
	// A drafted colonist's right click on someone or something (sneed 2026-12-05): a small menu of what it may do there
	// (attack, arrest, rescue, capture, tend), RimWorld's drafted orders. An enemy on its feet is attacked at once.
	bool OpenDraftMenu(USimSubsystem& Bridge, const colony::ThingView& Target, const FVector2D& Screen);
	bool IsDraftMenuOpen() const { return DraftMenu.Num() > 0; }
	/** Sends a command from another HUD piece (the Allow and Haul tiles), shown at once while paused. */
	void SubmitCommand(colony::Command Command) { Submit(MoveTemp(Command)); FlushIfPaused(); }
	/** Shows a short line in the strip over the tiles (other tools: the roads). */
	void SayText(const FString& Text) { Say(Text); }
	/** Closes the right-click orders menu; false if none was open. */
	bool CloseDraftMenu() { const bool bWas = DraftMenu.Num() > 0; DraftMenu.Reset(); return bWas; }
	/** For the inspect panel: draft button and hint for a selected colonist (inside an ImGui window). */
	void DrawDraftControls(const colony::ThingView& View);
	void DrawHostileResponse(const colony::ThingView& View);
	/** Offers a free adult woman the concubine role, or lets her give it up (docs/design/concubines.md). */
	void DrawConcubineRole(const colony::ThingView& View);

	// ---- State for tests --------------------------------------------------------------------
	const FOrdersStats& GetStats() const { return Stats; }
	/** Draws the marks and the ghost now from the newest snapshot (the tick does this itself). */
	void RefreshOverlay();
	const FString& GetLastMessage() const { return Message; }
	/** Commands sent by the tools since the sim started. */
	int32 GetCommandsSent() const { return CommandsSent; }
	/** Where the architect bar drew the button with this label last frame, in ImGui pixels (smoke test `orders_world` clicks it). */
	bool GetButtonRect(const FString& Label, FBox2D& Out) const
	{
		const FBox2D* Found = ButtonRects.Find(Label);
		if (Found)
		{
			Out = *Found;
		}
		return Found != nullptr;
	}
	bool HasHoverCell() const { return bHasHover; }
	colony::CellPos GetHoverCell() const { return Hover; }
	bool IsMouseOverUi() const { return bMouseOverUi; }
	/** The architect bar's rectangle last frame (ImGui pixels), so the inspect panel can stay clear of it. */
	bool GetBarRect(FBox2D& Out) const
	{
		Out = BarRect;
		return bBarShown;
	}

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FBuildOption
	{
		colony::DefId Def;
		FString DefName;
		FString Label;
		/** The category's label, as its button says. */
		FString Category;
		/** A floor (a Terrain def): PlaceBlueprintCommand lays a floor plan. */
		bool bFloor = false;
		/** A build-menu tool (window, fill in window, remove ceiling): marks cells instead of planning a building. */
		bool bTool = false;
		/** The research it still needs, in plain words; empty if it can be planned. */
		FString Locked;
		/** A piece of a pre-made building: never on the menu, only in Blueprints (BuildPlanner::blueprintOnly). Here so that
		 *  "Build copy" of one that stands can hold it. */
		bool bBlueprintOnly = false;
		colony::DragShape Drag = colony::DragShape::Single;
		int32 SizeX = 1;
		int32 SizeY = 1;
		/** The "Floor" tile (sneed 2026-12-03): the wood floor and stone tiles as one entry, the floor made by the material
		 *  picked (wood: the wood floor; stone blocks: stone tiles of that stone). Set on the wood floor's entry. */
		bool bFloorGroup = false;
	};
	struct FStuffOption
	{
		colony::DefId Def;
		FString Label;
		int32 InStock = 0;
	};

	USimSubsystem* GetBridge() const;
	/** Makes one queued tile picture (GetTileIcon: a building's own mesh, seen from above at an angle) a frame. Floors and orders
	 *  keep their drawn icons. */
	void UpdateTileIcons();
	/** The zone panel (OrdersZonePanel.cpp): the picked zone's settings, its outline on the ground, and the crop details. */
	void DrawZonePanel(USimSubsystem& Bridge, float Scale);

	// ---- RTS squad command (sneed 2026-12-21, OrdersSquads.cpp, docs/design/squads.md) ----------------
	/** True while the sim's squad layer is on. */
	bool IsSquadCommandOn(const USimSubsystem& Bridge) const;
	/** The on / off button beside the Draft button. */
	void DrawSquadToggle(USimSubsystem& Bridge);
	/** The squad panel while the layer is on and colonists are selected: goals, formation, disband. */
	void DrawSquadPanel(USimSubsystem& Bridge, float Scale);
	/** Number keys with the layer on: Ctrl+1..9 binds the selection to a control group, 1..9 selects it (the numpad keeps the
	 *  game speed). Escape drops an armed goal. True if the key was used. */
	bool HandleSquadKey(const FKey& Key, bool bCtrl);
	/** A left click with a goal armed gives it at the clicked cell or thing. */
	bool HandleSquadPick(const FVector2D& Screen);
	/** The selected colonists become one squad with `Goal` (a colony::SquadGoal). */
	bool OrderSquadSelected(colony::SquadGoal Goal, colony::CellPos Cell, colony::Entity Guard);
	/** The selected colonists become one army under a commander, or (Stop) their armies end. */
	bool OrderArmySelected(colony::CommanderAction Action, colony::CellPos Cell);
	void SelectedSquadPawns(const USimSubsystem& Bridge, std::vector<colony::Entity>& Out) const;
	EOrdersSquadPick SquadPick = EOrdersSquadPick::None;
	colony::Formation SquadFormation = colony::Formation::Line;
	void DrawZoneOutline(const USimSubsystem& Bridge) const;
	/** A mild outline round every stockpile and growing zone, so a faint unselected zone still shows its edge. */
	void DrawAllZoneOutlines(const USimSubsystem& Bridge) const;
	void DrawCropDetails(const colony::Sim& Sim, colony::DefId Crop, float Scale);
	/** The picked zone's cells (empty when it is gone). */
	void ZoneCells(const colony::Sim& Sim, TArray<colony::CellPos>& Out) const;
	FSimPick PickGroundAt(const FVector2D& Screen) const;
	bool IsOverseerActive() const;
	void ResetForNewSim();
	void ReadBuildOptions();
	void RefreshStuffOptions();
	colony::DefId BestStuffFor(colony::DefId Def) const;
	/** The material a newly picked building starts with: the last one picked for it (remembered between games), else wood
	 *  if it can be made of wood, else the most on the map. */
	colony::DefId ChooseStuffFor(colony::DefId Def) const;
	/** Picks a material for the building in hand and remembers it for that building. On the Floor tile wood swaps to the
	 *  wood floor and a stone to stone tiles. */
	void PickStuff(colony::DefId Stuff);
	/** The key a building's remembered material is kept under ("Floor" for the Floor tile's floors). */
	FString StuffMemoryKey(colony::DefId Def) const;
	/** True if Def is the wood floor or stone tiles while they share the Floor tile. */
	bool IsFloorGroupDef(colony::DefId Def) const;
	/** The material shown as picked: BuildStuff, or wood for the wood floor on the Floor tile. */
	colony::DefId ShownStuff() const;
	/** The right-click material list of a build tile (sneed 2026-12-03). */
	void DrawStuffPopup(const colony::Sim& Sim, float Scale);
	colony::DefId StuffPopupDef;
	colony::CellRect DragRect() const;
	/** The ground height at a cell's middle, cm on the 25 cm step (Level earth). */
	int32 LevelHeightAtCm(colony::CellPos Cell) const;
	void Submit(colony::Command Command);
	void FlushIfPaused();
	/** The selected thing if it is one of the player's colonists on the map. */
	const colony::ThingView* SelectedColonist(const USimSubsystem& Bridge) const;
	void SelectedColonists(const USimSubsystem& Bridge, TArray<const colony::ThingView*>& Out) const;
	void Say(const FString& Text);

	void EnsureOverlayActor();
	UStaticMesh* GetMarkMesh(int32 Kind, int32 TopCm);
	UInstancedStaticMeshComponent* GetOverlayComponent(int32 Key, UStaticMesh* Mesh, UMaterialInterface* Material);
	void RebuildMarks(const USimSubsystem& Bridge);
	void UpdatePreview(USimSubsystem& Bridge);
	void DrawDragOutline(const USimSubsystem& Bridge) const;
	/** While a drag is held: how many are being made (a wall line or a room's walls, in the middle) and, for a rectangle (a
	 *  zone, a floor, a mark), its width and depth on the middle of two sides and its cells in the middle (sneed 2026-12-05). */
	void DrawDragCounts(const USimSubsystem& Bridge) const;
	mutable int64 DragCountFrames = 0;
	/** A door (or anything) held over a wall: how many cells it is from the wall's corner or end each way along it. */
	void DrawWallCounts(const USimSubsystem& Bridge) const;
	/** A cooler's sides (sneed 2026-12-15): a blue arrow out of its cold face into the room it cools and a red one out of the
	 *  outdoor unit's tile where the heat goes, on the ghost while placing one and on every selected cooler. */
	void DrawCoolerArrows(const USimSubsystem& Bridge) const;
	void DrawCoolerArrowsAt(const USimSubsystem& Bridge, const colony::CellPos& Cell, colony::Rot4 Rot) const;
	/** What Ctrl+Z puts back: a deleted zone, or the plans a cancel took away. */
	struct FUndoStep
	{
		bool bZone = false;
		colony::RestoreZoneCommand Zone;
		TArray<colony::PlaceBlueprintCommand> Plans;
	};
	TArray<FUndoStep> UndoSteps;
	void PushUndo(FUndoStep&& Step);
	/** Remembers the plans (blueprints and frames) about to be cancelled, for Ctrl+Z. */
	void RememberPlans(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things);
	/** Remembers the picked zone, about to be deleted, for Ctrl+Z. */
	void DrawFishingGround(const colony::Sim& Sim, float Scale);
	/** The slider under the mouse now: how much a fishing ground leaves in the water, of 100. */
	int32 FishKeep = 50;
	bool bFishKeepHeld = false;
	void RememberZone(const USimSubsystem& Bridge, const TArray<colony::CellPos>& Cells);
	/** Deletes the picked zone now (the panel's second press, Delete). */
	void DeletePickedZone(USimSubsystem& Bridge);
	uint64 EscHandledFrame = 0;
	bool bImGuiTyping = false;
	mutable int64 WallCountFrames = 0;
	void DrawDraftMarkers(const USimSubsystem& Bridge) const;
	void DrawDraftMenu(USimSubsystem& Bridge);
	struct FDraftMenuOption
	{
		FString Label;
		int32 Kind = 0;  // 0 attack, else 1 + colony::DraftOrder; KindWork for an undrafted colonist's "Prioritize ..."
		colony::Entity Target = colony::kNoEntity;
		FString Task;  // KindWork: the giver's task (colony::JobSystem::WorkHereOption)
		colony::CellPos Cell;
		bool bEnabled = true;  // greyed otherwise: Label says why
	};
	static constexpr int32 DraftMenuKindWork = -1;
	static constexpr int32 DraftMenuKindOversee = -2;    // an undrafted colonist's order on a slave (colony::SlaveCommand)
	static constexpr int32 DraftMenuKindConcubine = -3;     // suggest that the undrafted colonist asks this person (colony::SuggestConcubineCommand)
	static constexpr int32 DraftMenuKindEndConcubine = -4;  // ... or that the two part
	TArray<FDraftMenuOption> DraftMenu;
	FVector2D DraftMenuAt = FVector2D::ZeroVector;
	bool bDraftMenuFresh = false;
	/** The menu takes clicks only once every button that opened it is seen up (ImGui gets the opening right press a frame
	 *  late, which used to close it at once: sneed 2026-12-06 "only shows for a split second"). */
	bool bDraftMenuArmed = false;
	/** The menu is for drafted colonists (attack, arrest...) or undrafted ones (Prioritize ...); it closes once none is selected. */
	bool bDraftMenuForDrafted = true;
	bool OpenWorkMenu(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, colony::CellPos Cell);
	bool OpenSlaveMenu(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const colony::ThingView& Slave);
	bool OpenConcubineMenu(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const colony::ThingView& Other);
	void DrawOrderRings(const USimSubsystem& Bridge) const;
	/** The Build menu's height last frame as asked for (six rows of category buttons, sneed 2026-12-25) and as its two boxes
	 *  were drawn. */
	float BuildPanelHeight = 0.0f;
	float BuildNavHeight = 0.0f;
	float BuildTilesHeight = 0.0f;
	/** The list the tiles box showed last (its scrolling starts at the top again when it changes). */
	FString BuildTilesShown;
	void DrawPanels(USimSubsystem& Bridge);
	/** The Build menu: categories, tiles, and the strip about the thing in hand. */
	void DrawBuildMenu(USimSubsystem& Bridge, float Scale);
	const FBuildOption* FindOption(colony::DefId Def) const;

	// The zone picked for its settings panel.
	EZoneKind ZoneKind = EZoneKind::None;
	uint32 SelectedZoneId = 0;
	FBox2D ZonePanelRect = FBox2D(ForceInit);
	bool bZonePanelShown = false;
	char ZoneSearch[64] = {};
	/** Delete pressed once: a second press within a few seconds deletes the zone. */
	double ZoneDeleteArmedUntil = 0.0;
	int32 CropTipFrames = 0;

	// What is in hand.
	EOrderTool Tool = EOrderTool::None;
	colony::DefId BuildDef;
	/** A ceiling or a roof in hand while the overseer looks at the ground: the view goes up a level (they go on top of
	 *  the walls), and back down to this level once they are put away; -1 when it wasn't raised. */
	int32 CeilingViewFrom = -1;
	void FollowCeilingLevel(const USimSubsystem& Bridge);
	colony::DefId GrowCrop;
	colony::DefId BuildStuff;
	colony::Rot4 BuildRot = colony::Rot4::North;
	FString OpenCategory;
	colony::DragShape BuildShape = colony::DragShape::Single;
	bool bBuildMenuOpen = false;
	bool bBuildMenuShown = false;
	FBox2D BuildMenuRect = FBox2D(ForceInit);
	char BuildSearch[64] = {};
	int32 ResearchDoneSeen = -1;
	// What the drag in hand would plan and cost, worked out again only when the drag changes.
	uint64 PlanSignature = 0;
	/** M: the building being moved; the Build tool then places it (MoveBuildingCommand) instead of planning. */
	colony::Entity MoveThing = colony::kNoEntity;
	int32 MoveSizeX = 1;
	int32 MoveSizeY = 1;
	/** The spawn menu's tool: the Build tool spawns the building built (SpawnThingCommand) instead of planning it. */
	bool bInstantBuild = false;
	/** The wall tool's "Add ceiling" tick (sneed 2026-12-10), on by default, C while a wall is in hand: rooms the walls
	 *  close in get ceilings planned over them (the sim's AutoCeilingTool), as far as walls hold them up. */
	bool bAddCeiling = true;
	/** How many storeys the walls in hand go up (keys 1, 2, 3 while placing walls; sneed 2026-12-13). Each storey
	 *  over the first is planned right over the one under it and built after it (docs/design/construction.md "Tall walls"). */
	int32 WallStoreys = 1;
	bool IsCeilingWallTool() const;
	int32 InstantSizeX = 1;
	int32 InstantSizeY = 1;
	bool bSpawnMenuOpen = false;
	struct FSpawnEntry
	{
		FString DefName;
		FString Label;
		int32 SizeX = 1;
		int32 SizeY = 1;
		bool bModel = false;
	};
	/** The spawn list, read when the menu opens (the building looks must be read by then to know which have models). */
	TArray<FSpawnEntry> SpawnEntries;
	/** The spawn menu (OrdersSpawnMenu.cpp). */
	void DrawSpawnMenu(USimSubsystem& Bridge, float Scale);
	void ReadSpawnEntries();
	FString PlanText;
	bool bPlanAffordable = true;

	// The cursor and the drag.
	bool bMouseDriven = true;
	bool bMouseOverUi = false;
	bool bHasHover = false;
	colony::CellPos Hover;
	bool bDragging = false;
	colony::CellPos DragStart;
	/** Level earth: the height the drag started on (cm, on a 25 cm step), and the player's nudge on top of it. */
	int32 LevelStartCm = 0;
	int32 LevelNudgeCm = 0;
	uint32 AreaToolArea = 0;

	// Menu contents, read from the defs once per sim.
	TArray<FBuildOption> BuildOptions;
	TArray<FString> BuildCategories;
	TArray<FStuffOption> StuffOptions;
	int64 StuffOptionsSeconds = -1;

	FString Message;
	double MessageUntil = 0.0;
	TMap<FString, FBox2D> ButtonRects;
	FBox2D BarRect = FBox2D(ForceInit);
	bool bBarShown = false;
	/** Takes world clicks ahead of the ImGui overlay (see HandleSlateLeftButton); moved to the front once ImGui is up. */
	TSharedPtr<IInputProcessor> ClickProcessor;
	bool bClickProcessorAtFront = false;
	bool bWarnedImGuiHeld = false;
	int32 CommandsSent = 0;

	// Build tile pictures (GetTileIcon): a render target a def, made by a capture on a stage of its own.
	UPROPERTY()
	TMap<int32, TObjectPtr<UTextureRenderTarget2D>> TileIcons;
	TArray<int32> WantedTileIcons;
	/** Defs whose picture was made for the running sim. */
	TSet<int32> TileIconsReady;
	/** Orders.TileIcons and Orders.TileIconsLit when the pictures were made: a change makes them again. */
	int32 TileIconMode = -1;
	/** Defs whose mesh could not be had (no picture); asked no more until the sim starts again. */
	TSet<int32> NoTileIcon;
	UPROPERTY()
	TObjectPtr<AActor> IconStage;
	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> IconCapture;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> IconMesh;
	/** A sheet of the tile's own colour behind the building, so its picture stands in no black box. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> IconBack;

	// The overlay: marks, zone tiles, ghost.
	UPROPERTY()
	TObjectPtr<AActor> OverlayActor;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SolidMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ZoneMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GrowZoneMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> LandZoneMaterial;
	/** Zones not selected: nearly see-through (sneed 2026-12-04: "extremely transparent, only a mild outline"). */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ZoneFaintMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GrowZoneFaintMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GhostGoodMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GhostBadMaterial;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> KeepMeshes;
	UPROPERTY()
	TMap<int32, TObjectPtr<UInstancedStaticMeshComponent>> OverlayComponents;
	UPROPERTY()
	TMap<int32, TObjectPtr<UStaticMesh>> MarkMeshes;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> GhostGood;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> GhostBad;

	int32 OverlayGeneration = -1;
	FVector OverlayOrigin = FVector::ZeroVector;
	int64 OverlaySeconds = -1;
	uint64 MarksSignature = 0;
	/** The selected zone the overlay was last built for (kind << 32 | id), so picking another rebuilds it, paused too. */
	uint64 OverlayZonePick = 0;
	uint64 PreviewSignature = 0;
	int32 ContentGeneration = -1;
	FOrdersStats Stats;
};
