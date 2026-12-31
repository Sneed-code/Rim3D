#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Drool.h"

#include "DroolSubsystem.generated.h"

class AActor;
class UProceduralMeshComponent;
struct FSimDroolPlace;

/** What it drew (for the smokes). */
struct FDroolStats
{
	int32 Mouths = 0;      // now
	int32 Threads = 0;     // hanging or between two teeth, now
	int32 Broke = 0;       // since the beginning
	int32 Spots = 0;       // wetted on the ground
	int32 MeshFrames = 0;  // frames there was something to draw
};

/**
 * Drool (docs/design/drool.md): threads and drops of spittle that hang from a creature's teeth, stretch, swing, snap and fall, by the
 * rule in ColonySim/Drool.h. Any creature whose art table entry has a `drool` block has it; nothing in the game depends on it.
 *
 * The creature says each frame where its mouth is (ASimAnimalActor::FeedDrool). When it stops (dead, gone, too far off) all it had
 * falls. One mesh for all mouths, its look M_SpellDrool (art step spell-art). Drops leave damp spots by the blood's own rule for them.
 */
UCLASS()
class RIM3D_API UDroolSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Near enough to the camera to be seen. */
	bool Wants(const FVector& Where) const;
	/** A mouth this frame: each place of it, in world cm, and which way is out of the body there. `Wet`: 0 to 1. */
	void Feed(uint32 Who, const AActor& Creature, const TArray<FSimDroolPlace>& Places, float Size, const TArray<FVector>& At, const TArray<FVector>& Out, float Wet);

	const FDroolStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FMouth
	{
		colony::drool::Mouth Rule;
		FVector Origin = FVector::ZeroVector;  // its metres are counted from here
		std::vector<colony::drool::V> At;
		std::vector<colony::drool::V> Out;
		TWeakObjectPtr<const AActor> Creature;
		float Wet = 0.0f;
		float WantWet = 0.0f;
		float GroundCm = 0.0f;
		float LookIn = 0.0f;    // seconds to the next look at how high the ground is
		float SpotIn = 0.0f;    // and before another drop may leave a mark
		uint64 Fed = 0;
		bool bLetGo = false;
	};

	bool EnsureScene();
	void Draw(const FVector& Camera);

	TMap<uint32, FMouth> Mouths;
	FDroolStats Stats;
	bool bNoArt = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Mesh;
};
