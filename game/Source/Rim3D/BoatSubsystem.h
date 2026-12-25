#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include <string>

#include "BoatSubsystem.generated.h"

class APlayerController;
class UInstancedStaticMeshComponent;
class USimSubsystem;
namespace colony { struct AircraftView; struct BoatView; struct ThingView; }

/**
 * Boats and fishing for the player (docs/design/boats.md, fishing.md). The hulls are drawn by UAircraftSubsystem like every
 * machine, the swell and the wakes by USimWaterSubsystem; this is the rest:
 *
 * - Fishing by hand: looking at water a couple of metres off with nothing to pick up under the crosshair, F casts, F again
 *   pulls when the float goes under; walking off reels in. At the helm of a boat lying still, F lets the net or the lines out.
 * - The helm's few lines: water aboard, the hold, fishing.
 * - The boat panel in the overseer view: a click on a boat opens it. Where to sail, who may take it, what to load, unload.
 * - White water: spray at the bow of a boat under way, bubbles round one that goes down.
 * - The sounds of casting, bites, hulls touching ground and going under.
 *
 * Console: Boats.Spray (0 none).
 */
UCLASS()
class RIM3D_API UBoatSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** F is this subsystem's now: to cast, to pull, or to fish from the boat the player steers. */
	bool WantsInteract() const { return bWantsInteract; }
	/** As the key would: cast ahead, pull, or let the boat's net out. False if there is nothing to do. */
	bool CastOrPull();

	/** Smoke test `boats`. */
	void SelectBoat(uint32 Craft) { Selected = Craft; }
	/** A left click on the map in the overseer view, no tool in hand: picks a boat, or says where the picked one sails. */
	bool HandleClick(const struct FSimPick& Pick);
	int32 GetPanelFrames() const { return PanelFrames; }
	int32 GetSprayDrawn() const { return SprayDrawn; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FDrop
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float SizeCm = 8.0f;
	};

	const colony::ThingView* Mine(const USimSubsystem& Bridge) const;
	/** Where a cast from here would land, looking the way the player looks: open water about a rod's length off. */
	bool FindCast(const USimSubsystem& Bridge, const colony::ThingView& Me, FVector2D& Out) const;
	const colony::BoatView* Helm(const USimSubsystem& Bridge, const colony::ThingView& Me, const colony::AircraftView** OutCraft) const;
	void UpdateKeys(USimSubsystem& Bridge, const APlayerController& PC);
	void DrawPanel(USimSubsystem& Bridge);
	void DrawHelm(const USimSubsystem& Bridge) const;
	void MakeSpray(const USimSubsystem& Bridge, float Delta);
	void DrawSpray(float Delta);
	void PlaySounds(const USimSubsystem& Bridge);
	void Order(USimSubsystem& Bridge, const char* Action, uint32 Boat, float X = 0.0f, float Y = 0.0f, int32 Value = 0, const std::string& Item = std::string()) const;

	bool bWantsInteract = false;
	FVector2D CastAt = FVector2D::ZeroVector;  // where the player stood when the line went out
	uint32 Selected = 0;
	mutable bool bOrdered = false;             // since the last tick
	bool bSailPick = false;                    // the next click on the map is where it goes
	int32 LoadCount = 50;
	char LoadSearch[48] = {};
	int32 PanelFrames = 0;
	int32 SprayDrawn = 0;
	int32 Generation = -1;
	uint32 RandomState = 0x51ED270Bu;
	float SprayDue = 0.0f;
	TArray<FDrop> Drops;
	TMap<uint32, uint8> PhaseWas;   // of each boat, for its sounds
	TMap<uint32, bool> BiteWas;     // of each line

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> SprayMesh;
};
