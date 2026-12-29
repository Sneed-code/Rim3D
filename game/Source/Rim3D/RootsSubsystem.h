#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"

#include "BodySkin.h"
#include "ColonySim/Entity.h"
#include "ColonySim/RootShape.h"
#include "FrostBits.h"

#include <vector>

#include "RootsSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
enum class EImpactDust : uint8;
namespace colony { struct Event; struct Rooted; struct Snapshot; }

/** A share of the roots as the graphics card wants it (cm). */
struct FRootMesh
{
	TArray<FVector> Places;
	TArray<FVector> Normals;
	TArray<FVector2D> Bark;   // metres round it and along it
	TArray<FVector2D> Kind;   // how young, how much soil sticks to it
	TArray<int32> Triangles;
};

/** A length of torn root. */
struct FRootPiece
{
	FRootMesh Mesh;
	FVector Middle = FVector::ZeroVector;
	float Kg = 0.1f;
};

/** What a worker thread hands back. */
struct FRootsMade
{
	colony::roots::Bundle Bundle;
	std::vector<std::vector<int>> Lots;
	int32 Torn = 0;  // that many of the lots come apart when it is torn
	TArray<FRootPiece> Pieces;
	float Milliseconds = 0.0f;
};

/** What it drew (smoke test `spells`). */
struct FRootsStats
{
	int32 Bound = 0;          // told of by the sim
	int32 Wrapped = 0;        // bodies whose roots were drawn
	int32 Frames = 0;         // frames x bodies with roots on them
	int32 Snapped = 0;
	int32 Withered = 0;
	int32 Pieces = 0;
	int32 Clods = 0;
	int32 Strands = 0;        // of the last one
	int32 MostTriangles = 0;
	float LateSeconds = 0.0f; // from the sim's word to the first root, at worst
	float WorstMakeMs = 0.0f; // on the worker thread
	float WorstFrameMs = 0.0f;
};

/**
 * Entangling roots as they are seen (docs/design/abilities.md "Entangling roots"). The sim says whom they hold and for how long
 * (colony::RootSystem); this takes the skin of whatever body that is as it is drawn, lets the roots grow round it by the one rule
 * (colony::roots::Bundle), and moves them with its bones while it pulls against them. The ground breaks where they come up. In the end they dry and
 * draw back into it, or they are torn, and then those very roots come apart in lengths that fall by the rule for loose things. All of it cosmetic.
 */
UCLASS()
class RIM3D_API URootsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Bound now: no other clip of being stunned is played. */
	bool IsBound(colony::Entity Thing) const { return Bound.Contains(static_cast<uint32>(Thing)); }
	/** A body without arms to struggle with: it stands as it was caught, and heaves against them as a whole. */
	bool IsStiff(colony::Entity Thing) const { return Stiff.Contains(static_cast<uint32>(Thing)); }
	/** That heaving: how it leans from the way it stood. */
	FQuat Heave(colony::Entity Thing) const;
	const FRootsStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	using FMade = TSharedPtr<FRootsMade, ESPMode::ThreadSafe>;
	struct FHold
	{
		uint32 Thing = 0;
		uint32 Seed = 1;
		TWeakObjectPtr<AActor> Whose;
		FVector Foot = FVector::ZeroVector;     // cm in the world: where they come up; the roots' own space, unturned
		int32 Level = 0;
		float Wide = 0.5f;                      // metres
		TArray<BodySkin::FPart> Parts;
		TArray<FMatrix> Caught;                 // of each part, from Foot into its own space as it was
		std::vector<colony::roots::Move> Moves;
		TFuture<FMade> Making;
		TFuture<FMade> Tearing;
		FMade Made;
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		std::vector<colony::roots::Mesh> Work;  // a lot each
		TArray<FRootMesh> Shown;
		float Since = 0.0f;      // seconds since the sim told of them
		float Clock = 0.0f;      // seconds since they burst out, once they are there
		float Left = 5.0f;
		float Wither = 0.0f;
		float Loosen = 0.0f;     // seconds since they let go
		float NextCreak = 0.0f;
		int32 Burst = 0;         // of the places where one comes up, those that have broken open
		bool bArms = false;      // it struggles by itself (colony::cast::Kind::Bound)
		bool bAsked = false;
		bool bFree = false;      // the sim let go of them
		bool bTorn = false;
		bool bOpen = false;      // torn, and what is torn has come off
		bool bSeen = false;
		bool bTight = false;
	};
	struct FClod
	{
		FVector From = FVector::ZeroVector;  // cm, world
		FVector Speed = FVector::ZeroVector;
		FQuat Turn = FQuat::Identity;
		FVector Axis = FVector::UpVector;
		float Spin = 0.0f;
		float Ground = 0.0f;
		float Cm = 3.0f;         // half as wide as it is
		float Age = 0.0f;
		float Lasts = 20.0f;
		int32 Mesh = 0;
		bool bHeap = false;      // pushed up out of the ground; else flung
	};
	struct FPieceUp
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		uint32 Loose = 0;
		float Age = 0.0f;
		float Lasts = 12.0f;
		float Thick = 6.0f;
		FVector Speed = FVector::ZeroVector;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	UProceduralMeshComponent* NewMesh(UMaterialInstanceDynamic*& OutMaterial);
	void Follow(FHold& Hold, const colony::Rooted& View, const USimSubsystem& Source);
	void Take(FHold& Hold, const AActor& Whose, const USimSubsystem& Source);
	void Move(FHold& Hold) const;
	void Struggle(FHold& Hold, const USimSubsystem& Source);
	void Draw(FHold& Hold);
	void BreakGround(FHold& Hold, const USimSubsystem& Source);
	void Fling(const FVector& At, const FVector& Way, float FatCm, EImpactDust Dust, float Ground);
	void TickHolds(const USimSubsystem& Source, float Delta);
	void TickClods(float Delta);
	void TickPieces(const USimSubsystem& Source, float Delta);
	void Scatter(FHold& Hold);
	void Forget();
	AActor* ActorOf(uint32 Thing) const;
	/** How far it is from the eye decides how many of the thin ones are drawn. */
	float Fineness(const FVector& At) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FRootsStats Stats;
	int32 BuiltGeneration = -1;
	TMap<uint32, FHold> Holds;  // by the sim's number of the binding
	TSet<uint32> Bound;
	TMap<uint32, FQuat> Stiff;
	TArray<FClod> Clods;
	TArray<FPieceUp> Pieces;
	frostbits::FDice Luck{51977u};
	bool bArtTried = false;
	bool bClodsMoved = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BarkMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> SoilMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> ClodMeshes;
};
