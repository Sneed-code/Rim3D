#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <cstdint>

#include "CityBreakView.generated.h"

class UInstancedStaticMeshComponent;
class USceneComponent;
class UDistrictSubsystem;
namespace colony::district { struct BreakOp; struct Instance; }

/** What it drew (smoke test `citybreak`). */
struct FCityBreakStats
{
	int32 Ops = 0;       // played
	int32 Taken = 0;     // pieces that went
	int32 Lost = 0;      // pieces that should have gone and were not found: only those the graphics setting leaves out
	int32 Put = 0;       // pieces that came: bitten ones, rims, rooms, rubble
	int32 Bits = 0;      // that flew
	int32 Falls = 0;     // parts of houses that came down
	int32 Toppled = 0;
	int32 Missing = 0;   // models that are not there: the art step DistrictArt has not run
	float WorstMs = 0.0f;
};

/**
 * The big city breaking, drawn (docs/design/city-breaking.md). The sim (colony::district::Breaking) says piece by piece what goes and what comes;
 * this plays it on what UDistrictSubsystem has drawn, and throws the bits and the dust, which are for show only. A city nobody has touched costs
 * nothing. After a load, or when the city was drawn anew, everything that is broken is set so at once, without a show.
 *
 * Console: City.BreakBits (how many bits may lie about).
 */
UCLASS()
class RIM3D_API UCityBreakView : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	const FCityBreakStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A piece of ours: one that came after the city was drawn. */
	struct FOwn
	{
		FVector3f At = FVector3f::ZeroVector;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Drawn;
		int32 Index = 0;
	};
	/** A piece, or part of a house, on its way. */
	struct FMover
	{
		TWeakObjectPtr<USceneComponent> Root;
		TMap<FString, TWeakObjectPtr<UInstancedStaticMeshComponent>> Parts;
		int32 Group = 0;           // of a house; 0: a thing that turns over
		FVector Pivot = FVector::ZeroVector;
		FVector Axis = FVector::YAxisVector;
		double Tilt = 0.0;         // radians
		double Tall = 1.0;         // metres
		double Wait = 0.0;
		double Deep = 0.0;         // metres
		double Age = 0.0;
		bool bGoes = false;        // its Fall has come
	};
	struct FBit
	{
		FVector At = FVector::ZeroVector;  // centimetres under the stage
		FVector Speed = FVector::ZeroVector;
		FVector Axis = FVector::ZAxisVector;
		FVector Size = FVector::OneVector;
		double Spin = 0.0;
		double Angle = 0.0;
		double Age = 0.0;
		bool bFlies = false;
	};
	struct FHeap
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Drawn;
		TArray<FBit> Bits;
		int32 Next = 0;
		int32 Flying = 0;
	};

	void Forget();
	void Play(UDistrictSubsystem& City, const colony::district::BreakOp& Op, bool bQuiet);
	/** Takes a drawn piece away; its numbers go to Data. */
	bool Take(UDistrictSubsystem& City, const FString& Name, const colony::district::Instance& At);
	void Put(UDistrictSubsystem& City, const colony::district::BreakOp& Op);
	void Throw(UDistrictSubsystem& City, const colony::district::BreakOp& Op);
	void Move(float DeltaTime);
	void Fly(float DeltaTime);

	TMap<FString, TArray<FOwn>> Own;
	TMap<FString, TWeakObjectPtr<UInstancedStaticMeshComponent>> Lots;  // by name, "!" before it for bitten ones
	TArray<FMover> Movers;
	TMap<FString, FHeap> Heaps;  // of bits, by model
	FCityBreakStats Stats;
	FRandomStream Random{41};
	const void* Seen = nullptr;     // the Breaking that is drawn
	std::uint64_t Epoch = 0;
	int32 Generation = -1;          // UDistrictSubsystem::GetGeneration
	int32 Played = 0;
};
