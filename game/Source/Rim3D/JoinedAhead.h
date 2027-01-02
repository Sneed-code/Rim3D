#pragma once

#include "CoreMinimal.h"

#include "BuildingSubsystem.h"
#include "DistrictSubsystem.h"
#include "GlassHouseSubsystem.h"
#include "LevelsSubsystem.h"
#include "PitchedRoofSubsystem.h"
#include "ProcDressSubsystem.h"
#include "RailwaySubsystem.h"
#include "RoadSubsystem.h"

#include "JoinedAhead.generated.h"

class USimSubsystem;
namespace colony { class Sim; }

/**
 * One connected world (docs/design/joined-world.md "A place shows before you are there"): the towns, roads and stops of the next
 * tile are drawn before anybody walks over the line.
 *
 * Each class here is a second one of the subsystem that draws that kind of thing. Unreal makes it by itself, being a subclass, and
 * GetSubsystem still finds the first. It works with the next tile's sim (FSimBeyondLook), and once it has drawn everything it hands
 * the actor to JoinedPictures as a picture of that tile. The picture goes when the tile is walked on and drawn for real. The kinds
 * take turns, so that no frame carries all of a town.
 */
class FJoinedAheadTurn
{
public:
	/** `Draw` is the kind's own tick, `LetGo` its teardown. `Order`: whose turn it is after a tile came in sight. */
	void Run(USimSubsystem& Sim, float DeltaTime, int32 Order, TFunctionRef<void()> Draw, TFunctionRef<void()> LetGo);
	/** The same for a kind that says itself when it has drawn everything: `Busy` is asked after each go, while the sim is the next tile's. */
	void Run(USimSubsystem& Sim, float DeltaTime, int32 Order, TFunctionRef<void()> Draw, TFunctionRef<void()> LetGo, TFunctionRef<bool()> Busy);

private:
	void Finish(TFunctionRef<void()> LetGo);

	bool bDrawing = false;
	bool bBusy = false;
	int32 Tile = -1;
	float Age = 0.0f;
	/** The tiles in sight: how long, and whose map a picture was made of. */
	struct FSeen
	{
		float Seconds = 0.0f;
		const colony::Sim* Made = nullptr;
	};
	TMap<int32, FSeen> Seen;
	int32 LandGeneration = -1;
};

/** The buildings, floors and furniture of the next tile. */
UCLASS()
class RIM3D_API UBuildingAheadSubsystem : public UBuildingSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

protected:
	virtual bool FollowsLooks() const override { return false; }

private:
	FJoinedAheadTurn Turn;
};

/** Upper floors and flat roofs of the next tile. */
UCLASS()
class RIM3D_API ULevelsAheadSubsystem : public ULevelsSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

private:
	FJoinedAheadTurn Turn;
};

/** Pitched roofs of the next tile. */
UCLASS()
class RIM3D_API UPitchedRoofAheadSubsystem : public UPitchedRoofSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

private:
	FJoinedAheadTurn Turn;
};

/** Glass houses of the next tile. */
UCLASS()
class RIM3D_API UGlassHouseAheadSubsystem : public UGlassHouseSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

private:
	FJoinedAheadTurn Turn;
};

/** Roads and their furniture of the next tile. */
UCLASS()
class RIM3D_API URoadAheadSubsystem : public URoadSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

private:
	FJoinedAheadTurn Turn;
};

/** The city of the next tile. */
UCLASS()
class RIM3D_API UDistrictAheadSubsystem : public UDistrictSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

protected:
	virtual bool WantsBeyond() const override { return false; }  // the map walked on stands there itself

private:
	FJoinedAheadTurn Turn;
};

/** Stops, platforms and the port of the next tile. */
UCLASS()
class RIM3D_API URailwayAheadSubsystem : public URailwaySubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

private:
	FJoinedAheadTurn Turn;
};

/** What the town generators set about of the next tile. */
UCLASS()
class RIM3D_API UProcDressAheadSubsystem : public UProcDressSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

private:
	FJoinedAheadTurn Turn;
};
