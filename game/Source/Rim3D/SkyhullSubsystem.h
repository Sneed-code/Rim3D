#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "CrashIntroSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Skyhull.h"

#include "SkyhullSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USceneComponent;
class UShuttleSubsystem;
class USimSubsystem;
class UStaticMesh;

/**
 * The skyhull on screen (docs/design/skyhull.md): the colony's flying base. The sim decides everything (colony::SkyhullSystem,
 * Sim::skyhullFlights); this shows it and sends SkyhullCommands.
 *
 * - The inspect box of any hull part says how the hull is doing and what stops it flying, picks the pilot, and opens the
 *   world map to choose where to go (DrawBuilding, called by FacilityPanel). The world map's side panel then has
 *   "Fly here" (DrawDestination, called by UWorldScreenSubsystem).
 * - A small window at the top follows each flight: Leave now and Call it off while boarding, then how long is left, and over
 *   the place the landing spot (Pick another spot, Land here).
 * - The hull itself: when it lifts off its buildings are gone from the map, so a stand-in made of the same models rises,
 *   flies off, comes in over the place and sets down where the real buildings then stand. Jets, dust and the flattened grass
 *   are the shuttles' (UShuttleSubsystem::HoldJet, HoldDownwash), the smoke, the shock of the touchdown and the sounds the
 *   crash landing's (a Landings def, FLandingFilm).
 *
 * Console: Skyhull.Enable (0 draws no flight and no window).
 */
UCLASS()
class RIM3D_API USkyhullSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The hull's part of the inspect box; nothing for a building that is on no hull. Call inside a window. */
	void DrawBuilding(USimSubsystem& Bridge, colony::Entity Building, float Scale);
	/** The world map's side panel while choosing where to fly: how far the tile is, what it takes, and Fly here. */
	void DrawDestination(USimSubsystem& Bridge, int32 Tile, float Scale);

	/** Choosing a place on the world map for the hull of this building. */
	bool IsPlanning() const { return bPlanning; }
	void BeginPlanning(colony::Entity Building);
	void EndPlanning() { bPlanning = false; }
	/** Sends the hull being planned for to a tile (colony::kSkyhullOffWorld: off the world). False and a reason if it can't go. */
	bool FlyTo(int32 Tile, FString& OutWhy);

	/** While a hull hovers: a click on the ground moves its landing spot. */
	bool IsPickingSpot() const { return bPickingSpot; }

	/** A flight as the world map draws it. */
	struct FWorldTrip
	{
		int32 FromTile = -1;
		int32 ToTile = -1;
		float Share = 0.0f;
	};
	const TArray<FWorldTrip>& GetTrips() const { return Trips; }

	// --- For the smoke test ---
	/** Pieces of the hull in the air drawn now; 0 when none is in sight. */
	int32 GetPiecesDrawn() const { return StandIn.Pieces; }
	/** How high the stand-in is over its place, cm. */
	float GetHeightCm() const { return StandIn.HeightCm; }
	int32 GetTouchdowns() const { return Touchdowns; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Where the hull is in the air this frame, relative to the ground spot it left or comes down on. */
	struct FPose
	{
		bool bShown = false;
		FVector OffsetCm = FVector::ZeroVector;
		FRotator Tilt = FRotator::ZeroRotator;
		float Push = 0.0f;   // the thrusters, 0 to 1
		float Lift = 0.0f;   // how hard the engine's field presses the ground, 0 to 1
	};

	struct FStandIn
	{
		TObjectPtr<AActor> Actor = nullptr;
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;
		/** The thrusters' nozzles and the way they blow, in the actor's frame. */
		TArray<TPair<FVector, FVector>> Jets;
		int32 Flight = 0;
		int32 Map = -2;
		int32 CornerX = 0;
		int32 CornerY = 0;
		int32 Generation = -1;
		int32 Pieces = 0;
		FVector HalfCm = FVector::ZeroVector;  // from the corner to the deck's middle
		FVector Way = FVector::ForwardVector;  // the way it flies: away from its exhausts
		float HeightCm = 0.0f;
	};

	/** What a flight looked like last frame, to tell what changed. */
	struct FSeen
	{
		colony::SkyhullStage Stage = colony::SkyhullStage::Boarding;
	};

	USimSubsystem* GetBridge() const { return BridgeSource.Get(); }
	bool IsOverseerActive() const;
	void Submit(colony::SkyhullCommand Command);
	void OnSimEvent(const colony::Event& Event);
	void ReadFilm(const USimSubsystem& Bridge);
	const colony::SkyhullReport* HullOf(const USimSubsystem& Bridge, colony::Entity Building) const;
	FString PlaceName(const USimSubsystem& Bridge, int32 Tile) const;

	/** Shows the map a hull has come to and looks at its landing spot. */
	void ShowLanding(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight);
	FPose PoseOf(const colony::SkyhullFlight& Flight, const colony::SkyhullRules& Rules, float Alpha) const;
	bool BuildStandIn(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight, int32 Map, int32 CornerX, int32 CornerY);
	void ClearStandIn();
	void DrawFlight(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight, float DeltaTime);
	/** Jets of a hull that still stands: its real thrusters, while the engine winds up. */
	void DrawSpooling(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight, float DeltaTime);
	void DrawWindow(USimSubsystem& Bridge);
	void DrawSpot(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;
	const colony::Sim* SeenSim = nullptr;
	TMap<int32, FSeen> Seen;
	TArray<FWorldTrip> Trips;
	FStandIn StandIn;
	FLandingFilm Film;
	bool bFilmRead = false;
	bool bPlanning = false;
	bool bPlanningSeenOpen = false;
	colony::Entity PlanBuilding = colony::kNoEntity;
	colony::Entity PlanPilot = colony::kNoEntity;
	bool bPickingSpot = false;
	bool bMouseOverUi = false;
	/** Where the last hull was over the ground (its middle), for the shock of the touchdown. */
	FVector LastGround = FVector::ZeroVector;
	float LastRadiusCm = 500.0f;
	/** The hovering hull glides to a newly picked spot. */
	FVector HoverAt = FVector::ZeroVector;
	bool bHoverPlaced = false;
	int32 Touchdowns = 0;
	bool bGone = false;
	int32 GoneAboard = 0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> Keep;
};
