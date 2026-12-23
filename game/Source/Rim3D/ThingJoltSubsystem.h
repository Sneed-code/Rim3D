#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/ThingJolt.h"

#include "ThingJoltSubsystem.generated.h"

class UBuildingSubsystem;
class UInstancedStaticMeshComponent;
class USimSubsystem;
namespace colony { struct Event; class Sim; struct Snapshot; struct ThingView; }

/**
 * Things answer what happens to them (docs/design/thing-jolt.md), all cosmetic and only near the camera: a table or a crate
 * rocks when it is hit or a shell lands by it (what would tip it over is the sim's: solids.md), a ceiling lamp swings, loose
 * items hop in a blast, and what falls out of a felled tree, a mined rock, a wreck or a dying hand drops to its place
 * instead of being there at once. The motion is colony::ThingJolt; this moves the instances UBuildingSubsystem draws and
 * puts each back exactly where it was. Generators that burn fuel smoke as they run.
 *
 * Console: ThingJolt.Enable, ThingJolt.Metres, ThingJolt.Max, ThingJolt.Exhaust.
 */
UCLASS()
class RIM3D_API UThingJoltSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** For the smoke tests: things moving now, and how many were set moving so far. */
	int32 GetMoving() const { return Jolts.Num(); }
	int32 GetStarted() const { return Started; }
	int32 GetPuffs() const { return Puffs; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One drawn instance: where it stands, and where it was last put (to know it again when the instances change places). */
	struct FPiece
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		int32 Index = 0;
		FTransform Base;
		FTransform Last;
		/** The middle of it, in its own place (cm): what a loose thing tumbles about; its top, what a lamp swings from. */
		FVector Middle = FVector::ZeroVector;
		FVector Top = FVector::ZeroVector;
		float DownCm = 0.0f;  // how far under the middle its foot is
	};
	struct FJolt
	{
		colony::JoltThing Thing;
		colony::ThingJolt Motion;
		TArray<FPiece, TInlineAllocator<4>> Pieces;
	};
	/** Something came loose here in this step: what spawns by it falls from this high. */
	struct FBurst
	{
		FVector2f At = FVector2f::ZeroVector;
		int32 Level = 0;
		float HeightM = 1.0f;
		float ReachM = 2.0f;
	};

	void OnSimEvent(const colony::Event& Event);
	/** The thing's jolt, started if it can be moved and is near enough; null if not. */
	FJolt* Touch(const colony::ThingView& View);
	void Push(const colony::ThingView& View, const FVector2f& Way, float Impulse);
	bool Find(const colony::ThingView& View, FJolt& Jolt) const;
	/** Whether the piece is still where it was last put; finds it again if the instances changed places. */
	static bool Locate(FPiece& Piece);
	void Put(FPiece& Piece, const FTransform& To) const;
	void Restore(FJolt& Jolt) const;
	void DropSpawned(const colony::Snapshot& Snapshot);
	void Exhaust(const colony::Sim& Sim, const colony::Snapshot& Snapshot, float Seconds);
	bool IsNear(float X, float Y, float Z) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TMap<uint32, FJolt> Jolts;
	TArray<FBurst> Bursts;
	TArray<colony::Entity> Spawned;
	FVector Eye = FVector::ZeroVector;
	FRandomStream Random{0x4A4F4C54u};
	/** Defs that burn fuel to make power, by def (exhaust). */
	TMap<int32, bool> Burners;
	float ExhaustOwed = 0.0f;
	int32 BuiltGeneration = -1;
	int32 Started = 0;
	int32 Puffs = 0;
};
