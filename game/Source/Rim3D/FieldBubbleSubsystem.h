#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"
#include "ColonySim/Things.h"

#include "FieldBubbleSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Every force field in the game, one look (docs/design/field-bubble.md; sneed 2026-12-26: "largely transparent like a force
 * field as bubble spherical around them"): shield belts, war machines' and buildings' domes, the seraph's field. A round,
 * nearly clear shell that gathers itself where something strikes it, closes over from the ground when it comes up and falls
 * apart cell by cell when it breaks. Cosmetic: how big it is and whether it is up is the sim's.
 *
 * Whoever draws the owner says each frame where its bubble is (Hold), up or not. Hits, breaks and coming up are taken from the
 * sim's own Belt* and Dome* events here.
 */
UCLASS()
class RIM3D_API UFieldBubbleSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Where the bubble of this thing (of the map the bridge shows) is this frame. Not told any more, it is gone. */
	void Hold(colony::Entity Owner, const FVector& Centre, float RadiusM, bool bUp, float Fill, const FLinearColor& Tint);
	/** A wall before somebody instead (a guard): the part of the ball so many degrees to each side of Way. It may stand beside their
	 *  belt's ball. The sim's Martial events raise it, light it up and break it. */
	void HoldWall(colony::Entity Owner, const FVector& Centre, float RadiusM, bool bUp, float Fill, const FLinearColor& Tint, const FVector& Way, float ArcDegrees);
	/** Something was turned aside here without an event of its own (a seraph's field): lights up the bubble it is on, if any. */
	void StrikeAt(const FVector& World);

	/** For smoke tests. */
	struct FStats
	{
		bool bShown = false;
		float RadiusM = 0.0f;
		FVector Centre = FVector::ZeroVector;
		int32 Hits = 0;
		int32 Breaks = 0;
		int32 Raises = 0;
	};
	bool GetStats(colony::Entity Owner, FStats& Out, bool bWall = false) const;
	int32 CountShown() const;

private:
	struct FBubble
	{
		TWeakObjectPtr<UStaticMeshComponent> Ball;
		TWeakObjectPtr<UMaterialInstanceDynamic> Glow;
		FVector Centre = FVector::ZeroVector;
		float RadiusM = 1.0f;
		FLinearColor Tint = FLinearColor::White;
		FLinearColor Front = FLinearColor(1.0f, 0.0f, 0.0f, -2.0f);
		/** The newest first. */
		FVector4f Struck[4] = {FVector4f(0.0f, 0.0f, 1.0f, 9.0f), FVector4f(0.0f, 0.0f, 1.0f, 9.0f), FVector4f(0.0f, 0.0f, 1.0f, 9.0f), FVector4f(0.0f, 0.0f, 1.0f, 9.0f)};
		float UpAge = 9.0f;
		float BrokeAge = 9.0f;
		float Fill = 1.0f;
		float On = 0.0f;
		bool bUp = false;
		uint64 HeldFrame = 0;
		int32 Hits = 0;
		int32 Breaks = 0;
		int32 Raises = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	uint64 KeyOf(colony::Entity Owner, bool bWall = false) const;
	static void Strike(FBubble& Bubble, const FVector& World);
	void Draw(FBubble& Bubble, uint64 Key, const FVector& Eye);
	void LetGo(FBubble& Bubble);
	bool LoadArt();

	TMap<uint64, FBubble> Bubbles;
	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	/** Balls nobody uses now, hidden. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Spare;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Mesh;
	bool bArtTried = false;
};
