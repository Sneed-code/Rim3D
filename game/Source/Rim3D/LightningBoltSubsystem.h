#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"
#include "ColonySim/Lightning.h"

#include "LightningBoltSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USimSubsystem;

/** What it drew (smoke test `spells`). */
struct FLightningBoltStats
{
	int32 Bolts = 0;       // struck since the start
	int32 LitFrames = 0;   // frames a channel was lit
	int32 ArcFrames = 0;   // frames x small arcs
	int32 Feelers = 0;     // faint ones that died on the way, before a strike
	int32 ColumnFrames = 0;
};

/**
 * Lightning that comes down near you, drawn as it is (docs/design/abilities.md, "The bolt"): every LightningStrike the sim sends,
 * whether a thunderbolt called it or a flashstorm did. A faint leader feels its way down, the channel lights from the ground up,
 * goes out and lights again two or three times (its branches only the first time), and what is left cools from straw to dull red.
 * The light comes from the channel itself, so shadows swing out from the spot; where it goes in, arcs creep over the ground and
 * on to whoever stands too close, grit jumps, steam rises and a burn stays.
 *
 * No two are alike: colony::boltStyle takes everything that differs from one to the next out of the seed. Before one that is called
 * down (CallDown) the cloud flickers and a column of charged air stands over the spot; where it goes in the air bursts into plasma.
 *
 * The shape is colony::lightningBolt, the look M_SpellBolt (art step spell-art); without it nothing but light, dust and sound.
 * Far lightning in the clouds is USkySubsystem's own.
 *
 * Also the small arcs of anything charged with electricity: DrawArc, each frame it should show.
 */
UCLASS()
class RIM3D_API ULightningBoltSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** One bolt, world cm; `ReachCm` how far arcs creep from the spot (0: none). */
	void Strike(const FVector& At, float ReachCm, uint32 Seed);
	/** One small crooked arc between two places this frame: `Bright` 0 to 1, half as wide as `WideCm`. Another `Seed`, another way. */
	void DrawArc(const FVector& From, const FVector& To, float WideCm, float Bright, float Rough, uint32 Seed);
	/**
	 * Lightning being called down on a spot, each frame it is: `Near` 0 to 1, how far along. The cloud flickers, faint feelers grope
	 * down and die again, more and brighter as it nears, and a shaft of charged air stands over the spot.
	 */
	void CallDown(uint32 Key, const FVector& At, float Near);
	/** Its bolt material is there. */
	bool IsReady();
	/** 0 to 1: how brightly the newest bolt burns now. */
	float GetLit() const { return LitNow; }
	const FLightningBoltStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A strand set out in world cm, seen from FBolt::At. */
	struct FStrand
	{
		TArray<FVector> Points;
		TArray<float> Width;
		TArray<float> Leader;  // when the leader gets here, 0 to 1
		int32 Depth = 0;       // 0 the channel, 1 and 2 branches, 3 arcs over the ground
	};
	struct FBolt
	{
		FVector At = FVector::ZeroVector;
		TArray<FStrand> Strands;
		TArray<FVector2D> Strokes;  // seconds, how bright
		float Age = 0.0f;
		colony::BoltStyle Style;    // what sets it apart from the last one
		float Reaches = 1.0f;       // how far down it comes: a feeler stops short
		float Bright = 1.0f;
		bool bSeen = false;         // its first stroke has been on the screen
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};
	/** A spot lightning is being called down on. */
	struct FCall
	{
		FVector At = FVector::ZeroVector;
		float Near = 0.0f;
		int32 Feelers = 0;  // sent so far
		uint32 Seed = 0;
		uint64 Seen = 0;
		TWeakObjectPtr<UProceduralMeshComponent> Column;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};
	/** The ground round a spot, still charged: arcs jump about for a moment. */
	struct FCharged
	{
		FVector At = FVector::ZeroVector;
		float ReachCm = 0.0f;
		float Age = 0.0f;
	};
	struct FArc
	{
		FStrand Strand;
		float WideCm = 1.0f;
		float Bright = 1.0f;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	UProceduralMeshComponent* MakeMesh(TObjectPtr<UMaterialInstanceDynamic>& Own, UMaterialInterface* From);
	FBolt& AddBolt(const FVector& At);
	void DropBolt(int32 Index);
	void Feel(const FCall& Call);
	void DrawCalls(float DeltaTime);
	void DrawCharged(float DeltaTime);
	/** Strips that face the eye, all strands in one mesh. */
	void Build(UProceduralMeshComponent& Mesh, const TArray<const FStrand*>& Strands, const TArray<FVector2D>& WideAndBright, const FVector& Origin, float LeaderAt) const;
	void Land(const FVector& At, float ReachCm);
	static FStrand FromSim(const colony::BoltStrand& Strand, const FVector& At);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FLightningBoltStats Stats;
	TArray<FBolt> Bolts;
	TMap<uint32, FCall> Calls;
	TArray<FCharged> Charged;
	TArray<FArc> Arcs;  // asked for since the last tick
	float LitNow = 0.0f;
	float Clock = 0.0f;
	bool bArtTried = false;
	bool bArcsUp = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BoltMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ColumnMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Owned;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> ArcMesh;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ArcMaterial;
	/** Low on the channel, with shadows, and higher up without. */
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> NearLight;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> HighLight;
	FRandomStream Random;
};
