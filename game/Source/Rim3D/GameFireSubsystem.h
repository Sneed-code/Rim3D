#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WildFireSubsystem.h"

#include "GameFireSubsystem.generated.h"

class ASimAnimalActor;
class ASimPawnActor;
class USimSubsystem;
namespace colony { class Sim; }

/**
 * Hands the game's fire to the wild fire kit (plugin WildFire, docs/design/wild-fire.md): what burns, how high and how long, what is
 * burnt, the walls and people in its way, the wind and the daylight. The kit knows nothing of the game, and this decides nothing.
 *
 * UFireSubsystem says every frame which cells, lamps and oil flames burn, ULiveFireSubsystem hands on the burning fuel pools. Burning
 * trees, people and animals are shapes that burn all over; the fireball of an explosion is the live gas of the fireball spell (BlastFluid.cpp).
 *
 * Console: Fire.Wild (0: every fire is a Niagara simulation, as before, explosions too).
 */
UCLASS()
class RIM3D_API UGameFireSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The kit draws the game's fires (it is switched on, and its materials are there). */
	bool IsOn() const;

	// Said again every frame by whoever knows of the fire; what isn't said again goes out.

	/** A burning cell of the sim: the middle of its ground, its size (0 to 1.75), how long what burns there does (1: as long as the sim says),
	 *  and how high what burns there stands, metres (a wall: its flames go up all of it and out over the top). */
	void AddCell(const FVector& Where, float Size, float Lasts, bool bUpstairs, float StandsM = 0.0f);
	/** Burning fuel on the ground, or anything else that burns there. */
	void AddPool(const FVector& Where, float RadiusCm, float Strength);
	/** A single flame that stays where it is: a torch, a campfire, a burning pipe. */
	void AddFlame(int64 Key, const FVector& Foot, float TallCm, float WideCm);
	/** A burning tree: its trunk from the ground to the crown, and the space its crown fills. Seconds: how long it has burned; the fire climbs. */
	void AddTree(int32 Cell, const FBox& Bounds, float TrunkCm, float Size, float Seconds);
	/** Somebody or some animal that burns: its body where it is drawn now. False: nothing is drawn for it. */
	bool AddBody(uint32 Thing, float Size);
	/** One limb of something that is made of fire (`live.burns` in the art table): it burns all along and is none the worse for it. */
	void AddLimb(uint32 Thing, int32 Limb, const FVector& From, const FVector& To, float FatCm, float Burn);
	/** The sim's burnt ground is drawn as well. */
	void ShowBurnt() { bBurntAsked = true; }

	int32 GetSpots() const { return SpotsTold; }
	int32 GetFlames() const { return FlamesTold.Num(); }
	int32 GetShapes() const { return ShapesTold.Num(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Hook(UWildFireSubsystem& Wild, const USimSubsystem& Source);
	void Unhook();
	void TellWeather(UWildFireSubsystem& Wild, const USimSubsystem& Source) const;
	void TellBurnt(UWildFireSubsystem& Wild, const USimSubsystem& Source);
	void AddShape(int64 Key, const FWildFireShape& Shape);
	bool PawnBody(const ASimPawnActor& Pawn, FWildFireBody& Out) const;
	bool AnimalBody(uint32 Thing, const ASimAnimalActor& Animal, FWildFireBody& Out);
	void GatherBodies(const FBox& Around, TArray<FWildFireBody>& Out);
	/** The storey that what burns nearest to there is on. */
	int32 LevelAt(const USimSubsystem& Source, const FVector& World) const;

	TArray<FWildFireSpot> Spots;
	TArray<FWildFireSpot> LastSpots;
	TSet<int64> Flames;
	TSet<int64> FlamesTold;
	TSet<int64> ShapesLit;
	TSet<int64> ShapesTold;
	/** Where the big animals were, for how fast they go. */
	struct FBeast
	{
		FVector At = FVector::ZeroVector;
		FVector Speed = FVector::ZeroVector;
		uint64 Frame = 0;
	};
	TMap<uint32, FBeast> Beasts;
	TMap<int64, FBeast> Limbs;  // the same of burning limbs, by their shapes' keys
	/** The sim the kit was hooked to: only compared with the bridge's, never read. */
	const colony::Sim* HookedSim = nullptr;
	int32 HookedGeneration = -1;
	FVector HookedOrigin = FVector::ZeroVector;
	uint64 SeenBurnt = ~0ULL;
	int32 SpotsTold = 0;
	float SinceTold = 1.0f;
	bool bHooked = false;
	bool bBurntAsked = false;
	bool bBurntShown = false;
};
