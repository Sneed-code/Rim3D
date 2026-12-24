#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Subsystems/WorldSubsystem.h"

#include "StoryOpeningSubsystem.generated.h"

class AActor;
class UBlastFxSubsystem;
class USimSubsystem;
class USoundSubsystem;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The opening of the main story (docs/design/story.md; sneed 2026-12-22: "the ship crashes in the distance and as the game
 * starts random chunks fall delayed with photorealistic fire etc and make distance crash noises").
 *
 * Once the landing film is over in a new game that has a story, the Long Mercy crosses the sky on fire and goes down where
 * its wreck lies (the sim's story place on the home map, or the map's edge while there is none), then loose hull comes down
 * round the map for a few minutes. Every crash is heard late, by how far off it is. The bits burn a while where they lie;
 * the wreck itself smokes until somebody has walked up to it.
 *
 * All cosmetic, and made of what the game has: the ship chunk's model, UEntryFxSubsystem's entry heating when it is in the
 * build, UBlastFxSubsystem's fire, smoke and blasts, and the landing's own sounds. Nothing here touches the sim. It never
 * plays on the title screen or in a loaded game that is past its first minutes. The numbers are in
 * data/defs/Rules/StoryOpening.json. Console: Story.Opening 0|1, Story.PlayOpening.
 */
UCLASS()
class RIM3D_API UStoryOpeningSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** Plays it from the start over the game that is running. False if there is no game or no rules for it. */
	bool Play();
	/** For the smoke test: whether it runs, and how many bodies have hit the ground and been heard so far. */
	bool IsPlaying() const { return bPlaying; }
	int32 GetBodies() const { return Bodies.Num(); }
	int32 GetImpacts() const { return Impacts; }
	int32 GetHeard() const { return Heard; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One thing coming down: the ship itself, or a piece of it. */
	struct FBody
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector From = FVector::ZeroVector;
		FVector Ground = FVector::ZeroVector;
		FVector Scale = FVector::OneVector;
		FRotator Spin = FRotator::ZeroRotator;
		float Start = 0.0f;
		float Fall = 5.0f;
		float SpeedMps = 1500.0f;
		int32 EntryHandle = 0;
		bool bShip = false;
		bool bFalling = false;
		bool bDown = false;
	};
	/** A crash still on its way to the player's ears. */
	struct FLateSound
	{
		FString Cue;
		FVector At = FVector::ZeroVector;
		float When = 0.0f;
	};

	void Stop();
	void AddBody(const FVector& Ground, bool bShip, float Start);
	/** A free spot for a loose piece, away from people and buildings. */
	bool PickSpot(const USimSubsystem& Bridge, FVector& Out);
	UStaticMeshComponent* MakeMesh(const FBody& Body);
	void Drop(FBody& Body, float DeltaTime, UBlastFxSubsystem* Fx, USoundSubsystem* Sound, const FVector& Ear);
	void Hit(FBody& Body, UBlastFxSubsystem* Fx, const FVector& Ear);
	void SmokeOverWreck(const USimSubsystem& Bridge, UBlastFxSubsystem& Fx, float DeltaTime);

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Model;
	TArray<FBody> Bodies;
	TArray<FLateSound> LateSounds;
	FRandomStream Random;
	int32 SeenGeneration = -1;
	/** This game's opening has played, or never will (a loaded game). */
	bool bSettled = false;
	bool bPlaying = false;
	float Seconds = 0.0f;
	int32 Impacts = 0;
	int32 Heard = 0;
};
