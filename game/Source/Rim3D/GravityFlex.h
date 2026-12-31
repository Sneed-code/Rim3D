#pragma once

#include "CoreMinimal.h"
#include "InstanceDataTypes.h"

#include "ColonySim/Entity.h"
#include "ColonySim/GravityWell.h"

#include <vector>

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class USimSubsystem;
class UWorld;

/** One singularity as it pulls this frame. `Strong` is gravity::strength, or gravity::recoil once it is gone. */
struct FGravityPuller
{
	colony::GravityWell Well;
	float Strong = 0.0f;
	float Seconds = 0.0f;
};

/** What it moved (smoke test `spells`). */
struct FGravityFlexStats
{
	int32 Pieces = 0;         // boards, stones, posts and machines off their place now
	int32 MostPieces = 0;
	int32 RoofPoints = 0;     // corners of roofs moved in the last frame
	float FarthestCm = 0.0f;  // the most any of it leaned
};

/**
 * Walls, roofs and machines that lean to a singularity and spring back (docs/design/abilities.md "Singularity"). Only drawn: the sim says
 * how near its end each of them is (GravitySystem::softOf), gravity::leanOf how far that brings it, the same for every piece of a wall, so
 * nothing gapes. Each board, stone and post is an instance and is tilted by itself, its foot stays; roofs are bent corner by corner.
 *
 * It moves the instances UWallKitSubsystem and UBuildingSubsystem put there (FIsmDiff keeps count of them by their ids, not by where they
 * are) and puts every one back exactly where it stood. A piece somebody else moved in between is left as they put it.
 *
 * Doors that slide and parts that turn keep their own places: they are moved by others every frame.
 */
class FGravityFlex
{
public:
	/** `Budget`: the most pieces moved in a frame. */
	void Step(UWorld& World, const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers, float Delta, int32 Budget);
	/** Everything back where it stood. */
	void PutBack();
	/** Another game: what it knew is gone with its components. */
	void Forget();

	bool IsBusy() const { return !Groups.IsEmpty() || !Roofs.IsEmpty(); }
	const FGravityFlexStats& GetStats() const { return Stats; }
	/** One of the pieces that are near their end, for a creak; false if nothing is strained that much. */
	bool PickStrained(float Least, FRandomStream& Random, FVector& OutWorld, float& OutStrain, colony::Entity& OutThing) const;

private:
	struct FPiece
	{
		FPrimitiveInstanceId Id;
		FTransform Rest;  // in the component's own space, bit for bit
		FTransform Last;  // as it was written last
		colony::Entity Thing = colony::kNoEntity;
		FVector Middle = FVector::ZeroVector;  // world cm, at rest
		float Low = 0.0f;                      // metres, world height at rest
		float High = 0.0f;
		float Foot = 0.0f;
		bool bMoved = false;
	};
	struct FGroup
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FPiece> Pieces;
	};
	struct FRoof
	{
		TWeakObjectPtr<UProceduralMeshComponent> Component;
		TArray<TArray<FVector>> Rest;  // by section
		uint32 Serial = 0;
		float Soft = 0.0f;
		float Limber = 0.0f;
		float Foot = 0.0f;
		bool bMoved = false;
	};
	struct FStuff
	{
		float Soft = 0.0f;
		float Limber = 0.0f;
		float Strain = 0.0f;
	};

	void Look(UWorld& World, const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers);
	void LookAtRoofs(UWorld& World, const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers);
	void Bend(const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers, int32 Budget);
	void BendRoofs(const USimSubsystem& Source, const TArray<FGravityPuller>& Pullers);
	static void PutBack(FGroup& Group);
	static void PutBack(FRoof& Roof);

	TArray<FGroup> Groups;
	TArray<FRoof> Roofs;
	TMap<uint32, FStuff> Stuffs;
	float LookIn = 0.0f;
	FGravityFlexStats Stats;
};
