#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RiftFxSubsystem.generated.h"

class AActor;
class UPointLightComponent;
class USimSubsystem;

/** What it drew (smoke test `spells`, phase spells_rift). */
struct FRiftStats
{
	int32 Rifts = 0;         // seen opening or open
	int32 Climbers = 0;      // that came out of them
	int32 Grips = 0;         // hands that came down on the edge
	int32 LiveFrames = 0;    // frames x rifts whose miasma is worked out live
};

/**
 * What a void rift looks and sounds like (docs/design/void-rift.md). The sim says where one is, how far open and who is climbing out;
 * the miasma is USpellGasSubsystem's, worked out live round whatever stands there, and the climbers draw themselves (ASimAnimalActor).
 * This keeps the miasma open as wide as the sim has it, and adds the rest: the ground breaking open, the cold light out of the deep, the
 * earth that hands tear loose at the edge, and the sounds.
 */
UCLASS()
class RIM3D_API URiftFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const FRiftStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FRiftLook
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		uint32 Live = 0;              // USpellGasSubsystem's number
		float AskAgain = 0.0f;        // seconds until it asks for its miasma again, where there was none to be had
		FVector At = FVector::ZeroVector;
		float Open = 0.0f;
		float Clock = 0.0f;
		bool bShut = false;           // it has begun to
		uint64 Seen = 0;
	};
	struct FClimberLook
	{
		float Share = -1.0f;          // as last seen
		uint64 Seen = 0;
	};

	bool EnsureScene();
	void DrawRifts(const USimSubsystem& Source, float Delta);
	void DrawClimbers(const USimSubsystem& Source);

	FRiftStats Stats;
	TMap<uint32, FRiftLook> Rifts;
	TMap<uint32, FClimberLook> Climbers;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
};
