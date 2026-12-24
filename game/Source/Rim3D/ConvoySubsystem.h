#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include "ConvoySubsystem.generated.h"

class AActor;
class APlayerController;
class ASimAnimalActor;
class UPrimitiveComponent;
class USceneComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
namespace colony
{
	struct ConvoyCarrierView;
	struct ConvoyView;
	struct ThingView;
}

/** A wagon, a pack or a harness that is drawn, with what lies on it. */
USTRUCT()
struct FConvoyDrawn
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Load;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Rest;
	/** The animal it hangs on; it goes when that one does. */
	TWeakObjectPtr<AActor> On;
	TArray<FString> Pieces;
	/** A trailer: the middle of its axle on the map (metres), and how far its wheels have rolled. */
	FVector2D Axle = FVector2D::ZeroVector;
	double Rolled = 0.0;
	bool bSeen = false;
};

/** Smoke test `convoys` and the console. */
struct FConvoyStats
{
	int32 Wagons = 0;
	int32 Packs = 0;
	int32 Trailers = 0;
	int32 Loads = 0;
	int32 PanelFrames = 0;
	int32 CommandsSent = 0;
	TArray<FString> Missing;
};

/**
 * Goods on the road between the towns, where the player can meet them (docs/design/convoys.md). The people, the animals, the
 * trucks and the trains are drawn like all others; this is the rest:
 *
 * - The drawn wagons, their wheels turning, on the ground's slope, with the goods they really carry; packs on the pack
 *   animals, the harness on the one that draws; the trailer each truck tows its goods on; what stands on a goods train's open cars (URailwaySubsystem asks for it).
 * - The deal panel: a click on them in the overseer view, or F beside them on foot. Stop them, trade, take the job of
 *   guarding them, tell them to hand it over, attack, unload.
 *
 * The models are tools/wagon/, imported like every building piece (assets/codex_art.json).
 */
UCLASS()
class RIM3D_API UConvoySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** F is this subsystem's now: to talk to whoever leads the goods, or to unload them. */
	bool WantsInteract() const { return bWantsInteract; }
	/** A left click on the map in the overseer view, no tool in hand: picks the wagons, their animals or their people. */
	bool HandleClick(const struct FSimPick& Pick);
	void Select(uint32 Visit) { Selected = Visit; }
	uint32 GetSelected() const { return Selected; }
	/** As the panel's buttons do ("hail", "guard", "demand", "attack", "unload"). False if nobody of the colony's is there. */
	bool Order(const char* Action, uint32 Visit, int32 Carrier = 0);
	/** Esc closes the panel this frame, and nothing else. */
	bool TakesEscape() const { return bCursorTaken || EscFrame == GFrameCounter; }
	const FConvoyStats& GetStats() const { return Stats; }

	/** The open goods car of the trains, null until its model is imported. */
	UStaticMesh* GoodsCar();
	/** What a truck tows its goods on, null until its model is imported. */
	UStaticMesh* Trailer();
	/** Puts what that train carries on one of its goods cars, which is drawn by `Car`. */
	void DressCar(UStaticMeshComponent& Car, int32 Line, int32 Number, int32 Index);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	const colony::ThingView* Mine(const USimSubsystem& Bridge) const;
	/** Models for `Count` places on a wagon or car, chosen by what the load is made of. */
	TArray<FString> PiecesFor(uint32 Visit, uint32 Freight, int32 Count);
	UStaticMesh* Piece(const FString& Name);
	UStaticMeshComponent* Put(const FString& Name, USceneComponent& Parent, const FTransform& At);
	void Clear(FConvoyDrawn& Drawn);
	void ClearAll();
	void DrawCarriers(const USimSubsystem& Bridge);
	void DrawWagon(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index);
	void DrawTrailer(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index);
	/** The goods of one wagon or trailer, two pieces on its floor (metres up), gone when it is unloaded. */
	void DrawLoad(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index, FConvoyDrawn& Drawn, double Floor);
	void DrawOnBeast(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index, bool bPack);
	void UpdateKeys(USimSubsystem& Bridge, const APlayerController& PC);
	void DrawHint(const USimSubsystem& Bridge) const;
	void DrawPanel(USimSubsystem& Bridge);
	/** The mouse over the walking view while the panel is open, as the letters do. */
	void UpdateCursor(bool bWant);

	UPROPERTY()
	TObjectPtr<AActor> Stage;
	/** By visit and carrier. */
	UPROPERTY()
	TMap<uint64, FConvoyDrawn> Wagons;
	UPROPERTY()
	TMap<uint64, FConvoyDrawn> Hung;
	/** What stands on each goods car. */
	UPROPERTY()
	TMap<TObjectPtr<UStaticMeshComponent>, FConvoyDrawn> Cars;
	UPROPERTY()
	TMap<FString, TObjectPtr<UStaticMesh>> Meshes;
	/** What a load looks like stays as it was, also when the towns have written it off. */
	TMap<uint32, TArray<FString>> Looks;

	/** What each train was seen with, by line and number; `Unloaded` has a bit for each emptied car. */
	struct FConvoyTrainLoad
	{
		uint32 Freight = 0;
		uint32 Visit = 0;
		uint32 Unloaded = 0;
	};
	TMap<uint64, FConvoyTrainLoad> TrainLoads;

	uint32 Selected = 0;
	uint32 NearVisit = 0;
	int32 NearCarrier = -1;  // it can be unloaded
	bool bWantsInteract = false;
	bool bCursorTaken = false;
	bool bAttackArmed = false;
	uint64 EscFrame = 0;
	int32 Generation = -1;
	FConvoyStats Stats;
};
