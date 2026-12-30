#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/PortalWay.h"

#include "PortalSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneCaptureComponent2D;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
class UTextureRenderTarget2D;
namespace colony { struct Event; }

/** What it drew (smoke test `spells`). */
struct FPortalStats
{
	int32 EndFrames = 0;    // frames x ends drawn
	int32 Captures = 0;     // pictures taken from the other side
	int32 Opened = 0;
	int32 Shut = 0;
	int32 Through = 0;      // whoever and whatever went through
	int32 JetFrames = 0;    // frames water ran out of an end
	int32 MarkedMost = 0;   // parts of people drawn before the window at once
	int32 BehindFrames = 0; // frames the player's camera still looked through from the side they came from
	float WorstMs = 0.0f;   // of this subsystem on the game thread
};

/**
 * Dimensional doors, drawn (docs/design/abilities.md "Dimensional door"). The sim decides where the two ends are and what goes through; this
 * shows each end as a ball that is a round window from every side: a second camera stands to the other end as the player's stands to this one,
 * and what it sees is laid into the ball just where it is needed (M_Door, DoorLook.ush), so walking in changes nothing on the screen. No door is
 * seen in a door. Round the window go its threads of light, and the air round it is bent. Also here: whoever is on their way in is drawn before
 * the window instead of cut off by it, water that runs out of an end, the sounds, and where the player's camera stays while they have gone
 * through and it hasn't yet (CameraBack).
 *
 * Console: Portal.Size, Portal.Lumen, Portal.Show.
 */
UCLASS()
class RIM3D_API UPortalSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its material is there. */
	bool IsReady();
	/** The small ring over a palm this frame, 0 to 1 grown; call it every frame it should be there. */
	void HoldSeed(uint32 Caster, const FVector& Palm, float Grown);

	/**
	 * The player's own body went through (`Shift`, cm, from the side they came from): how far back from its new place the camera should stand this
	 * frame. It looks through the window from where it was till it has followed them in, or has the ball no longer between it and them; then zero.
	 */
	FVector CameraBack(const FVector& Camera, const FVector& Body, const FVector& Shift);

	const FPortalStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		bool bSeen = false;
	};
	struct FWas
	{
		bool bDrawn = false;
		int32 Stencil = 0;
		uint64 Seen = 0;
	};
	/** Water that runs out of an end: cubic metres a second, by the end (door id x 2 + end). */
	struct FJet
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		float Rate = 0.0f;
		float Fresh = 0.0f;  // seconds since the sim last said so
		FVector Mouth = FVector::ZeroVector;
		double Drop = 0.0;
	};

	void OnSimEvent(const colony::Event& Event);
	void AfterActors(UWorld* World, ELevelTick TickType, float DeltaTime);
	bool EnsureScene();
	void Forget();
	void DrawLook(FLook& Look, const FVector& At, float RadiusM, float Open, float Clock, float Seed);
	/** The picture of the other end for this one. False: it can't be seen now. */
	bool Capture(int32 End, const FVector& Eye, const FRotator& Turn, float Fov, const FVector& Here, const FVector& There, float RadiusM, UMaterialInstanceDynamic& Into);
	void MarkThoseGoingIn(const USimSubsystem& Source);
	void Unmark(bool bAll);
	void DrawJets(const USimSubsystem& Source, float Delta);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FDelegateHandle AfterHandle;
	TMap<uint32, FLook> Looks;  // door id x 2 + end
	TMap<uint32, FLook> Seeds;
	TMap<uint32, FJet> Jets;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FWas> Marks;
	TArray<colony::PortalPair> Shown;
	TSet<uint32> ShutHeard;
	FPortalStats Stats;
	int32 BuiltGeneration = -1;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> DoorMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FallMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneCaptureComponent2D>> Eyes;
	/** Each eye's pictures, from small to big: which is used goes by how big the ball is on the screen. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> Pictures;
};
