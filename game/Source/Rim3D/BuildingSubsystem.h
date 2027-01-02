#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Snapshot.h"

#include "IsmDiff.h"
#include "VisualMesh.h"

#include "ColonySim/WallKit.h"

#include "BuildingSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USimSubsystem;
class UStaticMesh;
namespace colony { class SeatShape; class Sim; }

/** What the building subsystem draws and what it cost (smoke test `buildings`, docs/design/building-draw.md). */
struct FBuildingStats
{
	/** Things drawn, by kind: finished buildings, frames, blueprints, items (a stack is one item). */
	int32 Built = 0;
	int32 Frames = 0;
	int32 Blueprints = 0;
	int32 Items = 0;
	int32 Doors = 0;
	/** Laid floors drawn (sneed 2026-12-07: a wood floor on soil looked like soil; floors were never drawn), and full floor redraws. */
	int32 Floors = 0;
	int32 FloorBuilds = 0;
	/** Instances in all chunks (a stack of items is several, a frame two) and the instance components that hold them. */
	int64 Instances = 0;
	int32 Components = 0;
	/** Meshes made so far (one per building or item kind and stuff). */
	int32 Meshes = 0;
	/** Chunks rebuilt since the sim last started, and the slowest one, in milliseconds. */
	int64 ChunkRebuilds = 0;
	double SlowestChunkMs = 0.0;
	/** What the chunk rebuilds did to the instances (docs/design/big-bases.md): left alone, added, taken away. */
	int64 InstancesKept = 0;
	int64 InstancesAdded = 0;
	int64 InstancesRemoved = 0;
	/** Reads of a new snapshot, their time in all and the slowest, and how many had to work out every wall's neighbours. */
	int64 Refreshes = 0;
	double RefreshMs = 0.0;
	double SlowestRefreshMs = 0.0;
	int64 LinkScans = 0;
	/** The rectangles the laid floors are drawn as, and their slowest redraw. */
	int32 FloorPieces = 0;
	double SlowestFloorMs = 0.0;
	int32 FullBuilds = 0;
};

/**
 * Draws the sim's buildings and items (docs/design/building-draw.md). Everything comes from the snapshot's
 * things, never from Unreal objects of their own, so a load or a new start redraws it all:
 *
 * - finished buildings, from each def's `visual` parts, coloured by the stuff they are made of;
 * - blueprints as see-through blue ghosts, and frames as a solid part-built stage (taller with the
 *   materials delivered and the work done) inside the ghost of the whole;
 * - doors, which slide open and shut as the sim's door opens and shuts;
 * - items lying on the ground and in stockpiles, a stack drawn as a little pile of pieces that grows with the count.
 *
 * Like the terrain, the map is cut into 32 m chunks; each chunk has one instanced mesh component for each kind of thing
 * in it. When a new snapshot arrives the subsystem sums a signature for each chunk and rebuilds the chunks whose
 * signature changed, so a chunk is rebuilt only when something in it appears, goes, or steps to another stage or size.
 * Only the doors move every frame. Each level (docs/design/levels.md) has chunks of its own, so the levels above the one
 * the overseer looks at can be hidden whole (docs/design/levels-draw.md).
 *
 * Console: Buildings.Enable (0 draws nothing).
 */
UCLASS()
class RIM3D_API UBuildingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The actor every building's mesh hangs off (the overseer marks it for its see-through outlines). */
	AActor* GetDrawActor() const { return DrawActor; }

	/** Y in the overseer view (sneed 2026-12-07): plans drawn as plain white outlines instead of the see-through blue ghosts. */
	void ToggleBlueprintOutlines() { SetBlueprintOutlines(!bBlueprintOutlines); }
	void SetBlueprintOutlines(bool bOn);
	bool AreBlueprintOutlines() const { return bBlueprintOutlines; }
	int32 GetOutlinesDrawn() const { return OutlinesDrawn; }

	/** Reads the newest snapshot now and rebuilds the chunks that changed (the tick does this itself when a step has run). */
	void Refresh();

	bool IsBuilt() const { return bBuilt; }
	const FBuildingStats& GetStats() const { return Stats; }

	/** Instances drawn in a chunk, all kinds and levels; 0 if there is no such chunk. */
	int32 GetChunkInstances(int32 ChunkX, int32 ChunkY) const;
	/** Instances drawn on a level, all chunks; only the ones visible right now if `bVisibleOnly` (the cut-away levels are hidden). */
	int32 GetLevelInstances(int32 Level, bool bVisibleOnly) const;
	/** Turning parts drawn (visual.rotor), and one's angle (degrees) and speed (turns a minute); false if `Thing` has none. */
	int32 GetRotorsDrawn() const { return RotorSlots.Num(); }
	bool GetRotor(colony::Entity Thing, float& OutAngleDeg, float& OutRpm) const;

	/** How open the door `Door` is drawn right now, 0 to 1; -1 if it is not a drawn door. */
	float GetDoorShown(colony::Entity Door) const;
	/** The slide of the door's moving leaf from its closed place along its length, cm; 0 for no such door. */
	float GetDoorLeafOffsetCm(colony::Entity Door) const;
	/** A building being built or taken apart (docs/design/build-stages.md): the foot and top of its finished look over the
	 *  footprint's foot (cm), and whether its bare frame is drawn already (a wall kit's studs, visual.frameMesh). False if
	 *  the def has no picture. UBuildSiteSubsystem dresses the site by it. */
	bool GetSiteLook(const colony::ThingView& View, float& OutFootCm, float& OutTopCm, bool& bOutOwnFrame) const;
	/** How far a building's work looks: the share of it done, going back again while it is taken apart. */
	static float WorkShown(const colony::ThingView& View);
	/** How high a building or item of this def is drawn, in cm (0 if it has no picture), for picking. */
	float GetDrawnHeightCm(colony::DefId Def) const;
	/** Instance components that currently hold at least one instance and use the ghost material. */
	int32 GetGhostInstances() const;
	/** Moving parts drawn (visual.moving), and how many of them are away from their rest pose right now. */
	int32 GetMovingParts() const { return MovingSlots.Num(); }
	int32 GetMovingPartsAnimated() const { return MovingAnimated; }
	/** The instances a standing building or a lying item is drawn with now (docs/design/thing-jolt.md), for UThingJoltSubsystem
	 *  to shake; their places are in the draw actor's frame. Empty for what must not be moved by hand: joined and wall-mounted
	 *  things, doors, bridges, floors, cables, what has moving parts, what is knocked over or not finished. */
	void FindDrawn(const colony::ThingView& View, TArray<TPair<UInstancedStaticMeshComponent*, int32>>& Out);
	/** What stands here and keeps its place, for whoever bends it for a while (FGravityFlex); doors and moving parts are left out. */
	void GatherHeld(TArray<FIsmDiff::FHeld>& Out) const
	{
		for (const FChunk& Chunk : Chunks)
		{
			for (const TPair<int32, FIsmDiff>& Pair : Chunk.Diffs)
			{
				if (UInstancedStaticMeshComponent* Component = Chunk.Components.FindRef(Pair.Key))
				{
					Out.Add({Component, &Pair.Value});
				}
			}
		}
	}
	/** Knocked-over buildings still falling (solids.md); 0 once they all lie still. */
	int32 GetFalling() const { return FallSlots.Num(); }

	/** The mesh of a whole building of this def made of this stuff (invalid for none), made if it is new, for the placement ghost of
	 *  the architect menu (docs/design/orders.md); null if the def has no picture or the subsystem is not built yet. */
	UStaticMesh* GetWholeMesh(colony::DefId Def, colony::DefId Stuff);
	/** The model a building is drawn with (its art mesh, without moving parts; else the plain shapes), for stand-ins such as
	 *  the crash landing's falling pods. Null as GetWholeMesh. */
	UStaticMesh* GetDrawnMesh(colony::DefId Def, colony::DefId Stuff);
	/** True if a building of this def is drawn with a real look: its own model (visual.mesh, imported), or drawn on purpose
	 *  without one (walls and conduits joining their neighbours, things a subsystem of its own draws, floor plans). False
	 *  when only the stand-in shapes from its parts are drawn, or the def is unknown (the gun range's B spawn menu marks
	 *  those with an X, docs/design/gun-range.md "Spawn menu"). */
	bool HasModel(colony::DefId Def) const;
	/** The mesh a lying item of this def is drawn with (its model, or the stand-in made from its parts); null for none or before
	 *  the subsystem is built. The inventory window's item pictures. */
	UStaticMesh* GetItemMesh(colony::DefId Def);
	/** How each piece of an item lying on the ground or a floor is drawn now (the space of GetDrawActor), and its model; null
	 *  when it isn't drawn so. On a slope it lies along it; what was knocked about lies as it came to rest. */
	UStaticMesh* LayItem(const colony::ThingView& View, TArray<FTransform>& Out);
	/** The instances that item is drawn among; null when it isn't drawn. */
	UInstancedStaticMeshComponent* GetItemComponent(const colony::ThingView& View);
	/** Where a building of this def is drawn when its footprint starts at `Cell` and faces `Rot`: where a built one stands (on the lowest
	 *  ground under its footprint). False if the def is not a building with a picture. */
	/** Where the def's own model sits from its footprint's middle (visual.meshAt, visual.meshYaw), to put before the placed one. */
	FTransform GetArtOffset(colony::DefId Def) const;
	/** How much bigger than its file the def's own model is drawn (visual.scale; 1 without a model). */
	float GetArtScale(colony::DefId Def) const;
	/** A building's model from above, in the frame it is placed in (metres). Read once a model; empty without one. */
	const colony::SeatShape& GetShapeFromAbove(colony::DefId Def, colony::DefId Stuff);
	/** The bedding of a bed at a place on the map (sim metres), as its model has it: how high over the floor, and what hangs over it
	 *  (0: nothing). False: that isn't a bed that stands. */
	bool GetBedding(colony::Entity Building, float X, float Y, float RadiusM, float& OutTopM, float& OutRoofM);
	bool GetPlacedTransform(colony::DefId Def, colony::CellPos Cell, colony::Rot4 Rot, FTransform& OutWorld) const;
	/** Things not drawn here for now (the crash intro hides the landing pods and ship chunks while their falling stand-ins
	 *  are drawn, UCrashIntroSubsystem); an empty list shows them all again. */
	void SetHiddenThings(const TArray<colony::Entity>& Things);
	/** Those somebody has lifted up and carries (UCarriedThingsSubsystem), by entt id: not drawn where they stand until they stand again. */
	void SetLiftedThings(const TSet<uint32>& Ids);

	/** A finished wall with hits showing in it (docs/design/wall-holes.md): what UWallHoleSubsystem needs to draw it. */
	struct FHoleWall
	{
		colony::Entity Thing = colony::kNoEntity;
		int32 Index = -1;   // in the snapshot's things
		int32 Link = 0;     // its neighbour bits (BldLinkParts)
		int32 Window = 0;
		colony::DefId Def;
		colony::DefId Stuff;
		int32 Level = 0;
		/** Where it stands, in the draw actor's frame (cm): the cell's middle at the wall's foot. */
		FTransform Placed;
	};
	/** The walls with hits in them as of the last snapshot, by entt id. */
	const TMap<uint32, FHoleWall>& GetHoledWalls() const { return HoledWalls; }
	/** The wall's boxes as drawn (cm, its own frame), and its stuff's look: its surface (null: SolidMaterial with the colour). */
	void GetWallParts(const FHoleWall& Wall, TArray<VisualMesh::FPart>& OutParts);
	UMaterialInterface* GetStuffSurface(colony::DefId Stuff) { return SurfaceOf(Stuff); }
	/** The surface of a wall of this def and stuff: the def's own (visual.surface) before the stuff's. */
	UMaterialInterface* GetWallSurface(colony::DefId Def, colony::DefId Stuff);
	UMaterialInterface* GetSolidMaterial() const { return SolidMaterial; }
	FLinearColor GetStuffColor(colony::DefId Stuff) const;
	/** Walls UWallHoleSubsystem draws itself (their whole mesh is left out here); redraws the chunks that changed. */
	void SetHoleDrawn(const TSet<uint32>& Ids);

	/** A finished wall drawn from a photoreal kit by UWallKitSubsystem (docs/design/wall-kits.md); only its window frame
	 *  and glass are drawn here. */
	struct FKitWall
	{
		colony::Entity Thing = colony::kNoEntity;
		int32 Kit = -1;
		int32 X = 0;
		int32 Y = 0;
		int32 Level = 0;
		colony::DefId Def;
		colony::DefId Stuff;
		colony::wallkit::CellSides Sides;
		int32 OutsideX = 1;  // which face of an east-west wall is outdoors (+1 north): a steel wall's sheet faces it
		int32 OutsideY = 1;  // +1 east
		/** Where it stands, in the draw actor's frame (cm): the cell's middle at the wall's foot. */
		FTransform Placed;
		uint64 Signature = 0;  // changes when anything above or below does
		/** How much of it is laid (docs/design/build-stages.md): 1 a finished wall, less while it is built or taken apart. */
		float Grown = 1.0f;
		uint64 PlaceSignature = 0;  // Signature without Grown
	};
	/** The kit walls as of the last snapshot, by entt id, and a count that changes whenever any of them does. */
	const TMap<uint32, FKitWall>& GetKitWalls() const { return KitWalls; }
	uint64 GetKitWallsSignature() const { return KitWallsSignature; }

	/** Off for now because they stand between the camera and the colonist inside (URoomViewSubsystem), by entt id: left out
	 *  here, by the wall kits and by the holed walls. */
	void SetCutThings(const TSet<uint32>& Ids);
	/** Off for that reason, or because it stands over the building looked into (ULevelsSubsystem::IsOpened). */
	bool IsCut(colony::Entity Thing, float X, float Y, int32 Level) const;
	/** Goes up when what is cut may have changed. */
	uint32 GetCutSerial() const;
	/** Drawn low while its storey's walls are low (ULevelsSubsystem::GetLowWallsLevel): a wall, a fitting in one, or a thing
	 *  that hangs on one. Doors and columns stay as they are. */
	bool IsLowWithWalls(colony::DefId Def) const;
	bool IsHungOnWall(colony::DefId Def) const;

	/** What is left of a wall that is cut low or stands in the way, for URoomViewSubsystem to draw. */
	struct FWallStub
	{
		colony::Entity Thing = colony::kNoEntity;
		colony::CellPos Cell;
		int32 Link = 0;  // sides and corners it runs to: 1 north, 2 east, 4 south, 8 west, 16 NE, 32 SE, 64 SW, 128 NW
		float ThicknessCm = 25.0f;
		float HeightCm = 300.0f;
		bool bDoor = false;
		bool bBuilt = true;
		FVector Foot = FVector::ZeroVector;  // in the draw actor's frame (cm)
		UMaterialInterface* Surface = nullptr;
	};
	/** The walls of a level, or with `Only` the walls and doors in those cells (y * the map's width + x). */
	void GatherWallStubs(int32 Level, const TSet<int32>* Only, TArray<FWallStub>& Out);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	/** Whether it leaves out what stands in the way of looking inside; a still picture of another map shows everything. */
	virtual bool FollowsLooks() const { return true; }

private:
	TSet<uint32> HiddenThings;  // entt ids
	TSet<uint32> LiftedThings;  // entt ids (SetLiftedThings)
	bool IsHiddenThing(colony::Entity Id) const
	{
		const uint32 Key = static_cast<uint32>(entt::to_integral(Id));
		return HiddenThings.Contains(Key) || LiftedThings.Contains(Key);
	}
	TSet<uint32> CutThings;     // entt ids (SetCutThings)
	uint32 CutSerial = 0;
	uint32 DrawnCutSerial = 0;
	int32 ShownLow = -1;
	TMap<uint32, FHoleWall> HoledWalls;
	/** Buildings whose lamp the sim has lit (powered, fuelled, switched on), read with every scan. */
	TSet<uint32> LitLamps;
	TSet<uint32> HoleDrawn;
	TMap<uint32, FKitWall> KitWalls;
	uint64 KitWallsSignature = 0;
	/** A model's materials as their building-site twins, slot by slot (null: that slot stays as it is); empty for a model
	 *  that has none, which is drawn squashed to its height instead. */
	const TArray<UMaterialInterface*>& SiteMaterialsOf(UStaticMesh* Mesh);
	TMap<UStaticMesh*, TArray<UMaterialInterface*>> SiteMaterials;
	bool bHiddenChanged = false;
	/** A moving part of a building's model: the part's name in its PropAnims set and its mesh. */
	struct FMovingPart
	{
		FString Part;
		UStaticMesh* Mesh = nullptr;
	};

	/** When a building plays a clip: `when` always, running (has power, or needs none), on or off (a switch, a consumer
	 *  flicked), working (a pawn is at it on a bill or butchering), fueled (fuel in it); a looping clip plays while that holds, a one-shot plays once from the moment it starts to hold and then,
	 *  with `hold`, keeps its last pose. The first rule that moves a part decides its pose; with none it rests. */
	enum class EMoveWhen : uint8
	{
		Always,
		Running,
		On,
		Off,
		Working,
		Fueled,
		Opened,  // a landing pod whose hatch has blown (ThingView::opened)
		Flow,    // as fast as it works now (ThingView::oilFlow: a pump jack); stands where it stopped
	};
	struct FMoveRule
	{
		FString Clip;
		EMoveWhen When = EMoveWhen::Always;
		bool bLoop = false;
		bool bHold = false;
	};

	/** What a def looks like, read once. */
	struct FDefLook
	{
		bool bRead = false;
		bool bItem = false;
		bool bDoor = false;
		/** Leans with the slope instead of standing on dug ground (building.groundFit Conform: sandbags, barricades, traps). */
		bool bConform = false;
		/** A bridge (building.bridge, docs/design/roads-bridges.md): stands at its deck's height (the snapshot's z), not on the river bed. */
		bool bDeck = false;
		/** Drawn by a subsystem of its own (visual.drawnBy, e.g. "shuttle": UShuttleSubsystem), so not here. */
		bool bDrawnElsewhere = false;
		/** Only its plan and frame are drawn here; once built a subsystem of its own draws it (visual.builtBy: the pipes, whose
		 *  look hangs on what joins them, UOilSubsystem). */
		bool bBuiltElsewhere = false;
		bool bRoofFitting = false;  // building.pitchedRoofOf: it stands on a pitched roof's slope
		bool bRoofUpright = false;  // visual.roofUpright: straight up there, not leaning with the sheet
		/** A feature of the map (def mapFeature: steam geysers): no see-through outline in the overseer view unless resources
		 *  are shown (U, sneed 2026-12-07); its components carry the tag NoSeeThrough. */
		bool bNoOutline = false;
		bool bFloorPlan = false;  // building.floorPlan: a floor's plan, a thin slab on the ground
		/** Joins the walls, doors and rock beside it (visual.link, L4): drawn as a post with an arm to each, `LinkThicknessCm` thick. */
		bool bLink = false;
		float LinkThicknessCm = 50.0f;
		/** Walls join it as they join a door (visual.joinsWalls: the cooler and the vent, which stand in a wall line). */
		bool bJoinsWalls = false;
		/** A pre-made building's wall drawn with its own model (visual.ownMesh, docs/design/preset-buildings.md), and whether it
		 *  is taken down to a stub in the low-wall view. */
		bool bOwnWall = false;
		bool bOwnWallLow = false;
		/** Sits in the top third of a wall like a window (visual.wallFitting: the cooler and the vent, sneed 2026-12-15): the wall
		 *  beside it is drawn through its cell with an opening (GetLook window 3) and its own model fills the opening. */
		bool bWallFitting = false;
		/** Hangs on the wall behind it (building.wallMounted: wall lamps, coolers on a wall). */
		bool bHung = false;
		/** Has a power part (def `power`): power cables run up to it. */
		bool bPowered = false;
		/** Is a lamp (def `glower`): its glass burns as the sim has it lit (docs/design/lamps.md). */
		bool bLamp = false;
		/** A power cable (visual.cable: conduits, switches): a low run with an arm to each powered building beside it. */
		bool bCable = false;
		float CableThicknessCm = 7.0f;
		float CableHeightCm = 5.0f;
		FLinearColor CableColor = FLinearColor(0.12f, 0.12f, 0.13f);
		/** A cable drawn with models (visual.cableArt, the ribbed power conduit, sneed 2026-12-15): `CableArmMesh` runs from the
		 *  cell's middle to its edge along +x, once per side it joins; `CableHubMesh` is the coupling in the middle. */
		UStaticMesh* CableArmMesh = nullptr;
		UStaticMesh* CableHubMesh = nullptr;
		FVector2f FootprintCm = FVector2f(100.0f, 100.0f);
		TArray<VisualMesh::FPart> Parts;
		bool bHasSliding = false;
		float SlideCm = 0.0f;
		/** A plain door's leaf swings on hinges (sneed 2026-12-06); only one with visual.doorMotion "slide" (the autodoor)
		 *  slides. HingeCm: the hinge's place along the leaf (the building's own x, cm). */
		bool bHingedDoor = false;
		float HingeCm = 0.0f;
		/** A door model made in two (visual.doorLeaf: the vehicle workshop's): ArtMesh is the frame, LeafMesh the leaf in the
		 *  same frame, which lifts SlideCm straight up (a roller door, motion "lift"), slides or swings on HingeCm. */
		UStaticMesh* LeafMesh = nullptr;
		bool bLiftDoor = false;
		/** The upper storey of a tall door (building.doorHead, docs/design/doors.md): a wall whose leaf moves with the door under it. */
		bool bDoorHead = false;
		/** Where a tall door's leaves draw together as it opens (visual.doorLeaf.gatherZ, cm over this piece's floor). */
		float GatherCm = 0.0f;
		/** A kit piece's half-built look (visual.frameMesh, docs/design/star-port.md): its bare frame, drawn whole while it is a
		 *  frame, with the finished model rising round it as the work goes on. */
		UStaticMesh* FrameMesh = nullptr;
		/** A kit piece's glass, a part of its own (visual.glassMesh: the star port's control room windows), drawn with the
		 *  windows' see-through glass and no shadow. */
		UStaticMesh* GlassPartMesh = nullptr;
		/** A wall's band under the floor (visual.footMesh), a part of its own: drawn on the ground storey only, because
		 *  upstairs it would stand in the wall below, face on face. */
		UStaticMesh* FootMesh = nullptr;
		/** The glass part keeps the material it came with (visual.glassOwn), not the windows' glass. */
		bool bOwnGlass = false;
		/** Turned half round more when facing East or West (visual.turnEastWest: the workshop stairs, made facing Blender
		 *  -Y, climb the way the sim's East or West stairs climb). */
		bool bTurnEastWest = false;
		/** The hinge's place across the wall (the building's own y, cm; visual.doorLeaf.hingeY). */
		float HingeYCm = 0.0f;
		/** A leaf that tilts up and in about its top edge (visual.doorLeaf.motion "tilt"): that edge's height (hingeZ, cm);
		 *  0 for the other motions. */
		float TiltCm = 0.0f;
		int32 MaxPieces = 1;
		float LayerCm = 10.0f;
		int32 StackLimit = 1;
		float HeightCm = 0.0f;
		/** The def's own mesh (visual.mesh, A1), already sized and stood on the ground; null draws the parts. A door's is its leaf. */
		UStaticMesh* ArtMesh = nullptr;
		/** Drawn this much bigger than made (defs visual.scale; the war-cluster buildings, briefed at 2 m). */
		float ArtScale = 1.0f;
		/** The model moved (cm, the building's own frame: x east, y north) and turned (degrees) from the footprint's middle
		 *  (visual.meshAt, visual.meshYaw: the wall ladder, made centred and facing the other way, sits against its wall). */
		FVector ArtAtCm = FVector::ZeroVector;
		float ArtYaw = 0.0f;
		/** Another model for some stuffs (visual.stuffMesh: {"WoodLog": path}), by the stuff's defName (the wall ladders). */
		TMap<FString, UStaticMesh*> StuffMeshes;
		/** A part that turns (visual.rotor: a wind turbine's blades), drawn with the def's own mesh only; its origin is the hub. */
		UStaticMesh* RotorMesh = nullptr;
		/** Where the hub is (cm) and the axis it turns about, in the building's own frame (x east, y north, z up). */
		FVector RotorAtCm = FVector::ZeroVector;
		FVector RotorAxis = FVector::YAxisVector;
		/** Turns a minute at full power (the def's power.output); slower with less, still with none. */
		float RotorRpm = 0.0f;
		float RotorFullWatts = 0.0f;
		/** Moving parts of a model with animations (visual.moving, docs/design/neon-assets.md): each part's own mesh, in the
		 *  same frame as ArtMesh, and the rules that pick the clip it plays (PropAnims.h). Drawn only with ArtMesh. */
		FString AnimSet;
		TArray<FMovingPart> MovingParts;
		TArray<FMoveRule> MoveRules;
	};

	/** One def made of one stuff: its meshes. */
	struct FLook
	{
		int32 DefValue = -1;
		UStaticMesh* Fixed = nullptr;
		UStaticMesh* Sliding = nullptr;
		UStaticMesh* All = nullptr;
		/** A window's glass (docs/design/windows.md), drawn see-through and casting no shadow; null for none. */
		UStaticMesh* Glass = nullptr;
		/** Drawn over every slot of the sliding part: a door's own model in its stuff's surface (sneed 2026-12-07, wooden doors
		 * were white); null keeps the model's materials. */
		UMaterialInterface* SlidingMaterial = nullptr;
		/** Fixed is the def's own model (or its stuff's), placed by ArtAtCm / ArtYaw. */
		bool bArt = false;
	};

	/** One instance component and the instances put in it by the last rebuild of its chunk. */
	struct FChunk
	{
		TMap<int32, UInstancedStaticMeshComponent*> Components;
		/** What each component holds, to change only what differs; and for those with moving parts, their whole list's hash. */
		TMap<int32, FIsmDiff> Diffs;
		TMap<int32, uint64> IndexedHashes;
		uint64 Signature = 0;
		int32 Instances = 0;
		TArray<colony::Entity> Doors;
		TArray<colony::Entity> Rotors;
		TArray<uint64> Moving;
		TArray<colony::Entity> Falling;
	};

	/** A knocked-over building still falling (docs/design/solids.md): its model turned about its ground edge over a moment. */
	struct FFallSlot
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Index = 0;
		/** Standing, and where it turns: the edge's point at the floor (cm) and the way it falls. */
		FTransform Base;
		FVector Pivot = FVector::ZeroVector;
		FVector2D Way = FVector2D(1.0, 0.0);
		float AngleRad = 0.0f;
		uint64 FellAt = 0;
		float Shown = -1.0f;
	};

	/** One moving part of one building, for the animation. */
	struct FMovingSlot
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Index = 0;
		FTransform Base;
		colony::Entity Thing = colony::kNoEntity;
		int32 DefValue = -1;
		int32 Part = 0;
	};

	/** A building with moving parts: since when (world seconds) each of its def's rules has held, -1 while it doesn't. */
	struct FMoveState
	{
		TArray<float> Since;
		uint32 SeenFrame = 0;
		/** For Flow rules: how fast it runs now (0 to 1, eased) and how far through its clip it has run, seconds. */
		float FlowRate = 0.0f;
		float FlowTime = 0.0f;
	};

	/** A door's moving leaf, for the animation. */
	struct FDoorSlot
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Index = 0;
		FTransform Base;
		FVector Direction = FVector::ForwardVector;
		float SlideCm = 0.0f;
		float Shown = 0.0f;
		bool bHinged = false;
		float HingeYCm = 0.0f;
		float HingeCm = 0.0f;
		float TiltCm = 0.0f;
		/** A leaf that goes up (a shutter): where its top edge is, and whether the storey over it hides it as it goes. */
		bool bLift = false;
		bool bRolls = false;
		float TopCm = 0.0f;
		/** A tall door's cloth or sections, on every storey: the height over the piece's own floor they gather at (0: none). */
		float GatherCm = 0.0f;
		colony::CellPos Cell;
	};

	/** A turning part (visual.rotor), for the animation. */
	struct FRotorSlot
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Index = 0;
		/** The hub's transform with the rotor unturned, and the axis in the world. */
		FTransform Base;
		FVector Axis = FVector::YAxisVector;
		float MaxRpm = 0.0f;
		float FullWatts = 0.0f;
		float Rpm = 0.0f;
		float AngleDeg = 0.0f;
	};

protected:
	void Teardown();

private:
	void RebuildAll();
	/** The second half of Refresh: sorts the things into their chunks and rebuilds the ones that changed. */
	void ScanThings(const colony::Snapshot& Snapshot, double RefreshStart);
	void ReadDefs(const colony::Sim& Sim);
	const FDefLook* LookOfDef(colony::DefId Def) const;
	/** What a building's lamps are doing now (LampShared.h, docs/design/lamps.md). */
	float LampOf(const colony::ThingView& View) const;
	/** The wall a cooler or vent (visual.wallFitting) sits in: the finished wall beside it along its line, else granite blocks. */
	void FittingWallOf(const colony::Snapshot& Shot, const colony::ThingView& Fitting, colony::DefId& OutDef, colony::DefId& OutStuff) const;
	/**
	 * The index in Looks of this def made of this stuff (invalid for none), made if it is new; -1 if the def has no picture.
	 * `Link` is a linked def's neighbours (1 north, 2 east, 4 south, 8 west; corners 16 NE, 32 SE, 64 SW, 128 NW); -1 draws its plain parts (the placement ghost).
	 * `Window` is a linked wall's window (docs/design/windows.md): 0 none, 1 with glass, 2 with the glass broken.
	 */
	/** `bKit`: a kit wall's look (UWallKitSubsystem draws what is made of its stuff; only a window's frame and glass stay). */
	int32 GetLook(colony::DefId Def, colony::DefId Stuff, int32 Link = -1, int32 Window = 0, bool bKit = false);
	/** The surface material of a stuff or a wall def (its visual.surface, made by the SurfaceMaterials commandlet); null for none. */
	UMaterialInterface* SurfaceOf(colony::DefId Stuff);
	void RebuildChunk(int32 Level, int32 ChunkX, int32 ChunkY, const TArray<int32>& ThingIndexes, const colony::Snapshot& Snapshot);
	/** Hides the chunks of the levels above the highest one shown (ULevelsSubsystem), and shows the rest. */
	void ApplyCut(bool bForce);
	UInstancedStaticMeshComponent* GetComponent(FChunk& Chunk, int32 Key, UStaticMesh* Mesh, bool bGhost, bool bItem, bool bCastShadow, UMaterialInterface* Override = nullptr);
	void AnimateDoors();
	/** Turns the rotors at a speed eased towards their power output (cosmetic, real time, still while paused). */
	void AnimateRotors(float DeltaTime);
	void AnimateMoving();
	/** Knocked-over buildings fall (real time from the step they fell, eased like a drop) and then lie still. */
	void AnimateFalls();
	int32 ChunkIndex(int32 Level, int32 ChunkX, int32 ChunkY) const { return (Level * ChunksY + ChunkY) * ChunksX + ChunkX; }
	int32 LevelOfChunk(int32 Index) const { return Index / FMath::Max(1, ChunksX * ChunksY); }

	UPROPERTY()
	TObjectPtr<AActor> DrawActor;

	/** Laid floors: one thin tile per floored cell in its floor's surface and stuff (RebuildFloors), one component per look. */
	void RebuildFloors(const colony::Snapshot& Snapshot);
	UStaticMesh* FloorMeshOf(colony::DefId Floor, colony::DefId Stuff);
	UPROPERTY()
	TMap<int64, TObjectPtr<UInstancedStaticMeshComponent>> FloorComponents;
	TMap<int64, FIsmDiff> FloorDiffs;
	TMap<int64, UStaticMesh*> FloorMeshes;
	uint64 BuiltFloorChanges = ~0ULL;
	bool bBlueprintOutlines = false;
	int32 OutlinesDrawn = 0;
	void DrawBlueprintOutlines(const colony::Snapshot& Snapshot);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SolidMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GhostMaterial;

	/** Window glass (docs/design/windows.md), made by the BuildingMaterials commandlet; null draws open windows. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlassMaterial;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> KeepMeshes;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> KeepMaterials;

	/** The stuffs' surface materials by stuff def (null where a stuff has none or it is not made yet). */
	UPROPERTY()
	TMap<int32, TObjectPtr<UMaterialInterface>> Surfaces;

	TArray<FChunk> Chunks;
	TArray<FDefLook> DefLooks;
	TMap<uint64, int32> LookIndex;
	TArray<FLook> Looks;
	TMap<uint32, FDoorSlot> DoorSlots;
	TMap<uint32, FRotorSlot> RotorSlots;
	TMap<uint64, FMovingSlot> MovingSlots;
	TMap<uint32, FFallSlot> FallSlots;
	TMap<uint32, FMoveState> MoveStates;
	uint32 MoveFrame = 0;
	int32 MovingAnimated = 0;
	/** Scratch space for one scan: the things of each chunk and the chunk's new signature. */
	TArray<TArray<int32>> ScanLists;
	TArray<uint64> ScanSignatures;
	/** Each snapshot thing's link neighbours (GetLook), -1 for a thing that does not link. */
	TArray<int16> ScanLinks;
	/** What ScanLinks and KitWalls were worked out from, and the refreshes since. */
	uint64 LinkSignature = 0;
	int32 RefreshesSinceLinks = 0;
	int32 ChunksX = 0;
	int32 ChunksY = 0;
	int32 ShownTop = -1;
	int32 BuiltGeneration = -1;
	int64 LastSeconds = -1;
	const colony::Sim* BuiltSim = nullptr;
	/** Whether what BuiltSim points at is still the map the game shows: another part of the game may ask before this one's
	 *  own tick has seen that the sim was replaced, and then BuiltSim is freed memory. */
	bool BuiltSimIsShown() const;
	FVector BuiltOrigin = FVector::ZeroVector;
	bool bBuilt = false;
	FBuildingStats Stats;

	TWeakObjectPtr<USimSubsystem> Bridge;
};
