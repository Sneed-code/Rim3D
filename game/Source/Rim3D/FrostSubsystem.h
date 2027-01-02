#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/StrongObjectPtr.h"

#include "ColonySim/Entity.h"
#include "ColonySim/IceShape.h"
#include "FrostBits.h"

#include <vector>

#include "FrostSubsystem.generated.h"

class AActor;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
class UTexture2D;
namespace colony { struct Event; struct ColdBlastView; struct FrozenFeet; struct FrozenView; struct Snapshot; }

/** One mesh of ice, worked out on another thread and ready to be shown (cm). */
struct FIceMesh
{
	TArray<FVector> Places;
	TArray<FVector> Normals;
	TArray<FVector2D> Shares;  // how white, how deep (metres)
	TArray<FVector2D> OutA;    // from where it grew to where it is, X and Y
	TArray<FVector2D> OutB;    // the same, Z; and when it starts to grow
	TArray<int32> Triangles;
};

/** A piece of broken ice. */
struct FIcePiece
{
	FIceMesh Mesh;
	FVector Middle = FVector::ZeroVector;
	float Kg = 0.1f;
};

/** What a worker thread hands back. */
struct FIceMade
{
	colony::ice::Shape Shape;  // kept, to break it
	FIceMesh Mesh;
	TArray<FIcePiece> Pieces;
	float Milliseconds = 0.0f;
};

/** What it drew (smoke test `spells`). */
struct FFrostStats
{
	int32 Blasts = 0;
	int32 BodiesIced = 0;
	int32 WorldIce = 0;       // meshes of ice on ground, walls and things
	int32 Novas = 0;          // rings of frost
	int32 FeetIced = 0;       // bodies whose feet stand in ice that was made
	int32 FeetFrames = 0;     // frames x bodies held by the feet
	int32 Broken = 0;
	int32 Pieces = 0;
	int32 MostBits = 0;       // splinters at once
	int32 StiffFrames = 0;    // frames x bodies held stiff
	int32 MostTriangles = 0;
	float WorstMakeMs = 0.0f;  // on the worker thread
	float WorstShowMs = 0.0f;  // handing a mesh to the graphics card
	float WorstFrameMs = 0.0f;
};

/**
 * Freezing as it is seen (docs/design/abilities.md "Cone of cold"). The sim says where the icy wind struck and who is shut in ice
 * (colony::FrostSystem); this draws the wind (USpellGasSubsystem works it out live), the splinters that fly in it, bounce off things and
 * break, and the ice itself: a real solid shape that grows out of a body's own skin, or out of the walls, things and ground, where they
 * were struck and drawn out the way the wind went. When a blow breaks it, that very ice comes apart along flat cracks, and every piece
 * falls, knocks, slides and is kicked about by the one rule for loose things (ULooseSubsystem). Then it melts. All of it cosmetic.
 *
 * A frost nova ("Frost nova" there; colony::FrostNovaSystem) is drawn with the same: the ring of cold (USpellGasSubsystem), rime that runs out
 * over the ground with it, and ice that grows round lower legs and fastens them to the ground, for any body on any number of legs.
 */
UCLASS()
class RIM3D_API UFrostSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** One of a few splinters of ice, ten centimetres each way along X (for a blizzard's hail as well). */
	static UStaticMesh* MakeSplinter(UObject* Outer, UMaterialInterface* Material, int32 Which);
	/** Shut in ice now: its body stands as it was caught. */
	bool IsStiff(colony::Entity Thing) const { return Stiff.Contains(static_cast<uint32>(Thing)); }
	/** Its own ice is made and drawn round it. */
	bool HasIce(colony::Entity Thing) const
	{
		const FBody* Body = Bodies.Find(static_cast<uint32>(Thing));
		return Body && Body->Ice.IsValid();
	}
	/** The icy wind has it, the ice not yet: it is driven back and staggers. */
	bool IsCaught(colony::Entity Thing) const { return Caught.Contains(static_cast<uint32>(Thing)); }
	/** Feet in the ice of a frost nova: they stay where they are; above the knee the body is free. */
	bool AreFeetHeld(colony::Entity Thing) const { return Feet.Contains(static_cast<uint32>(Thing)); }
	const FFrostStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	using FMade = TSharedPtr<FIceMade, ESPMode::ThreadSafe>;
	struct FStrike
	{
		colony::ice::Hit Hit;  // the sim's metres
		uint32 Thing = 0;
		bool bThing = false;
		bool bPawn = false;
	};
	struct FBlast
	{
		uint32 Id = 0;
		uint32 Gas = 0;            // USpellGasSubsystem's number
		float Age = 0.0f;
		float BlownFor = 0.0f;     // seconds of splinters thrown out
		int32 Level = 0;
		bool bSeen = false;
		TArray<FStrike> Strikes;
		colony::ice::Place Site;
		bool bSited = false;
		// The ice on what stands there.
		TWeakObjectPtr<UProceduralMeshComponent> Ice;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TFuture<FMade> Making;
		int32 MadeOf = 0;          // strikes in the mesh that is shown or being made
		float NextMake = 0.0f;
		float Melt = 0.0f;
		bool bRemake = false;      // some of it broke off
	};
	struct FBody
	{
		TWeakObjectPtr<UProceduralMeshComponent> Ice;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TFuture<FMade> Making;
		FMade Made;
		TWeakObjectPtr<AActor> Whose;
		FTransform Now = FTransform::Identity;  // its own space in the world, once it has gone too
		float Clock = 0.0f;
		float Left = 0.0f;
		uint32 Seed = 1;
		FVector Way = FVector::ForwardVector;
		bool bAsked = false;
		bool bHeld = false;        // stiff in the last frame too
		bool bSeen = false;
	};
	/** Feet frozen to the ground. */
	struct FFeet
	{
		TWeakObjectPtr<UProceduralMeshComponent> Ice;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TFuture<FMade> Making;
		FMade Made;
		FTransform Space = FTransform::Identity;  // straight up, whichever way the body faces
		float Clock = 0.0f;
		int32 Frames = 0;          // it has stood in it
		bool bAsked = false;
		bool bSeen = false;
	};
	/** A ring of frost, and the rime it leaves on the ground. */
	struct FNova
	{
		uint32 Id = 0;
		FVector At = FVector::ZeroVector;
		float Radius = 8.0f;
		float Speed = 18.0f;
		float Age = 0.0f;
		float Strewn = 0.0f;       // metres out its splinters have got
		TWeakObjectPtr<UDecalComponent> Ground;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TStrongObjectPtr<UTexture2D> Open;
		TWeakObjectPtr<UProceduralMeshComponent> Ice;  // the crystals that come up in its front
		TWeakObjectPtr<UMaterialInstanceDynamic> IceSkin;
	};
	/** Ice that breaks: its pieces are being cut. */
	struct FBreak
	{
		TFuture<FMade> Making;
		FTransform Space = FTransform::Identity;
		FVector Blow = FVector::ZeroVector;    // where it was struck, world
		FVector Way = FVector::ForwardVector;  // the way the blow went
		FVector Middle = FVector::ZeroVector;
		float Hard = 1.0f;
		uint32 Body = 0;                       // whose ice is hidden the moment the pieces are there
		TWeakObjectPtr<UProceduralMeshComponent> Old;
	};
	struct FPieceUp
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		uint32 Loose = 0;
		float Age = 0.0f;
		float Lasts = 12.0f;
		FVector Speed = FVector::ZeroVector;   // without the loose things' rule: it only falls
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	UProceduralMeshComponent* Show(UProceduralMeshComponent* Mesh, const FIceMesh& From, UMaterialInstanceDynamic*& Material, const FTransform& Space);
	void TickBlasts(const USimSubsystem& Source, const colony::Snapshot& Now, float Delta);
	void StartBlast(FBlast& Blast, const USimSubsystem& Source, const colony::ColdBlastView& View);
	void TakeSite(FBlast& Blast, const USimSubsystem& Source, const colony::ColdBlastView& View) const;
	void TickBodies(const USimSubsystem& Source, const colony::Snapshot& Now, float Delta);
	void MakeBody(FBody& Body, uint32 Thing, const AActor& Whose, const USimSubsystem& Source);
	void TickNovas(const USimSubsystem& Source, const colony::Snapshot& Now, float Delta);
	void TickFeet(const USimSubsystem& Source, const colony::Snapshot& Now, float Delta);
	void MakeFeet(FFeet& One, const colony::FrozenFeet& View, const AActor& Whose, const USimSubsystem& Source);
	void BreakFeet(uint32 Thing, const FVector& Way, float Hard, const USimSubsystem& Source);
	void Break(uint32 Thing, const FVector& At, const FVector& Way, float Hard, const USimSubsystem& Source);
	void TickBreaks();
	void TickPieces(float Delta);
	void TickBits(const USimSubsystem& Source, float Delta);
	void Forget();
	AActor* ActorOf(uint32 Thing) const;
	/** The way it faces the eye decides how fine it need be. */
	float Fineness(const FVector& At) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FFrostStats Stats;
	int32 BuiltGeneration = -1;
	TArray<FBlast> Blasts;
	TMap<uint32, FBody> Bodies;
	TMap<uint32, FFeet> Feet;
	TArray<FNova> Novas;
	TArray<FBreak> Breaks;
	TArray<FPieceUp> Pieces;
	TSet<uint32> Stiff;
	TSet<uint32> Caught;
	std::vector<frostbits::FBit> Bits;  // metres, seen from the world's origin
	frostbits::FDice Luck{77123u};
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> IceMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BitMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> RimeMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> BitShapes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BitMeshes;
};
