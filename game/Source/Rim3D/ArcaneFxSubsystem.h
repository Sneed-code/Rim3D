#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include "ArcaneFxSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;

/** What it drew (smoke test `spells`). */
struct FArcaneStats
{
	int32 Pulses = 0;        // of knells
	int32 Bursts = 0;        // where they struck
	int32 Gathers = 0;       // black smoke about whoever drew one
	int32 Bolts = 0;         // frostbolts in flight
	int32 Blinks = 0;
	int32 Maws = 0;          // starless maws seen
	int32 Screams = 0;
	int32 ScreamFrames = 0;  // frames x screams on their way
	int32 Reels = 0;         // minds seen to give way to one
	int32 StreakFrames = 0;  // frames x stretches on the screen
	int32 ShardFrames = 0;   // frames x splinters, in a hand or in the air
	int32 MawFrames = 0;     // frames x maws on the screen, worked out live or not
};

/**
 * What a knell, a frostbolt, a blink, a psychic scream and a starless maw look like (docs/design/abilities.md). The sim flies the pulses and splinters and
 * says who blinked by which way and where the dark stands; this draws them: what each leaves in the air along its way (SpellStreak.ush, a box
 * with the ray marched through it, one for each stretch), the frostbolt's splinter as a real crystal (FrostShard.h, the ice material),
 * lights, haze and dust. The black of a starless maw is USpellGasSubsystem's, worked out live; past what it can work out at once a maw is
 * drawn as a still shape from the same shader. The ice where a frostbolt strikes is UFrostSubsystem's.
 */
UCLASS()
class RIM3D_API UArcaneFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The splinter over a palm, each frame it is held; `Grown` 0 to 1. */
	void HoldShard(uint32 Caster, const FVector& Palm, const FVector& Toward, float Grown);
	const FArcaneStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** What was left along one straight stretch. */
	struct FStreak
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		FVector From = FVector::ZeroVector;  // world cm
		FVector To = FVector::ZeroVector;
		float Head = 0.0f;                   // metres it has come
		float Tail = -1.0f;                  // seconds since it got to the end; below 0: it is still on its way
		float Pace = 60.0f;                  // metres a second
		float Room = 0.5f;
		float Kind = 0.0f;                   // SpellStreak.ush
		float Seed = 0.0f;
		float Lasts = 1.0f;
		uint32 Ball = 0;                     // of the pulse or splinter that makes it; 0: it runs by itself
		colony::Entity Round = colony::kNoEntity;  // it stands about somebody and goes with them
		TWeakObjectPtr<UPointLightComponent> Light;  // that a knell's pulse carries with it
	};
	struct FShardLook
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		TWeakObjectPtr<UPointLightComponent> Light;
		float Roll = 0.0f;
		uint64 Seen = 0;
	};
	struct FMawLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Still;  // the still shape, where it isn't worked out live
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		uint32 Live = 0;                             // USpellGasSubsystem's number
		FVector At = FVector::ZeroVector;
		float Radius = 6.0f;
		float Age = 0.0f;
		float Shut = -1.0f;                          // seconds since it closed
		uint64 Seen = 0;
	};
	struct FGlint
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		float Left = 0.0f;
		float Lasts = 0.1f;
		float Candela = 0.0f;
		colony::Entity Round = colony::kNoEntity;  // it goes with somebody's hands
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	UStaticMeshComponent* MakeCube(UMaterialInterface* Material, UMaterialInstanceDynamic*& OutOwn) const;
	FStreak* AddStreak(const FVector& From, const FVector& To, float Pace, float Room, float Kind, float Lasts);
	void DrawStreaks(float Delta);
	void DrawShard(uint32 Key, const FVector& At, const FVector& Way, float HalfCm, float DeltaTime);
	void DrawBolts(const USimSubsystem& Source, float DeltaTime, float Delta);
	void DrawBlinks(const USimSubsystem& Source);
	void DrawMaws(const USimSubsystem& Source, float Delta);
	void DrawScreams(const USimSubsystem& Source);
	void DropStreak(int32 Index);
	/** `Reach` in cm; `bShadows`: whoever stands by throws a shadow in it. */
	UPointLightComponent* MakeLight() const;
	FGlint* Glint(const FVector& At, const FLinearColor& Color, float Candela, float Seconds, float Reach = 1100.0f, bool bShadows = false);
	float Daylight() const;
	bool IsOwn(const USimSubsystem& Source, colony::Entity Caster) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FArcaneStats Stats;
	TArray<FStreak> Streaks;
	TArray<FGlint> Glints;
	TMap<uint32, FShardLook> Shards;
	TMap<uint32, FMawLook> Maws;
	/** Pulses and splinters that left a hand and haven't been drawn yet: at a low frame rate one can strike before any frame shows it. */
	struct FLoosed
	{
		FVector From = FVector::ZeroVector;
		float Kind = 0.0f;
	};
	TArray<FLoosed> Loosed;
	TSet<uint32> BlinksSeen;
	TSet<uint32> ScreamsSeen;
	bool bArtTried = false;
	FRandomStream Random{7717};

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> StreakMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> InkMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> IceMaterial;
};
