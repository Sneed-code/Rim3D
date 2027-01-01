#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ColonySim/Entity.h"

#include "GoreOrgans.generated.h"

class AGoreGibActor;
class UProceduralMeshComponent;
class USkinnedMeshComponent;
class UMaterialInterface;
namespace goreshape { struct Mesh; }

/** The organs and bones a burst trunk throws out (GoreOrganShapes.h draws them). */
enum class EGoreOrgan : uint8
{
	Heart,
	LungLeft,
	LungRight,
	Liver,
	Stomach,
	Kidney,
	Spleen,
	Windpipe,
	Spine,
	Ribs,
	Fat,
};

/**
 * One organ as a procedural mesh about its own middle, `Scale` times a grown man's (so every body gets the same organs
 * at its own size), in M_Organ (wet, with a clear coat; M_Gore until BloodArt has made it). `OutRest`: how high its
 * middle lies over the ground when it rests on its flattest side (cm); `OutRestAxis`: that side's axis in the mesh's
 * own frame (it comes to rest with this axis up or down). Cosmetic.
 */
UProceduralMeshComponent* GoreMakeOrganMesh(AActor* Owner, USceneComponent* Parent, EGoreOrgan Kind, float Scale, int32 Seed, float& OutRest, FVector& OutRestAxis);

/** Any soft tissue drawn as the organs are, as it was made (cm). `Tissue`: GoreOrganShader.h's K. */
UProceduralMeshComponent* GoreMakeTissueMesh(AActor* Owner, USceneComponent* Parent, const goreshape::Mesh& Shape, float Tissue, int32 Seed);

/** M_Organ, else M_Gore, else M_BloodDrop (whichever is there). */
UMaterialInterface* GoreOrganMaterial();
/** M_Gore, else M_BloodDrop. */
UMaterialInterface* GoreFleshMaterial();

/**
 * A trunk bursts open (sneed, 2026-11-23: "torso gibbing needs to show organs, liver, lots of intestines, heart, lungs,
 * viscera, more blood, bone ... the balls of flesh should be chunks of the torso including breasts"): the torso's own
 * skin and clothes cut into five chunks (GoreSliceTorso: pelvis, three bands of belly, chest), one of each organ, eight
 * ropes of intestine and a few small scraps, thrown out from `Centre` with a lot of blood. `Meshes`: the body's drawn skinned meshes (skin and clothes); `SkinMesh` the bare body among them. `Up` the
 * body's up (the spine's way, organs above and guts below). Without readable meshes (a cooked build) the slabs are
 * left out and more small chunks stand in. `bOrgans` false (machine fluid, insect blood): only chunks. Returns how many
 * pieces flew.
 */
int32 GoreBurstTrunk(UWorld* World, const TArray<USkinnedMeshComponent*>& Meshes, const USkinnedMeshComponent* SkinMesh, const FVector& Centre,
	const FVector& Up, float BodyScale, float Strength, const FLinearColor& Skin, int32 Seed, colony::Entity Victim, bool bOrgans);

/**
 * The torso's skin and clothes cut into five chunks along the spine (sneed 2026-12-02): the pelvis with the genitals,
 * three bands of belly, the chest from under the breasts up. Each copies its triangles of every mesh with their own
 * materials (skin, nipples, cloth); every open edge of its skin is capped with a cross-section of the trunk there
 * (GoreTorsoCap.h), and the skin gets a raw inner face. Each one an AGoreGibActor in `Out`, not yet thrown; `OutGenital`
 * true for the pelvis. `Detail` 0 to 1: how much hangs out of the cuts (less when many burst at once). False if the meshes' vertices or the spine can't be read. `Count` 0 or less: nothing.
 */
bool GoreSliceTorso(UWorld* World, const TArray<USkinnedMeshComponent*>& Meshes, const USkinnedMeshComponent* SkinMesh, float BodyScale, int32 Count,
	int32 Seed, const FLinearColor& SkinColour, TArray<AGoreGibActor*>& Out, TArray<bool>& OutGenital, float Detail = 1.0f);

/** One wing off a living or dead back (flight.md "Losing a wing"), as it is held now: an AGoreGibActor with raw meat where it sat, not yet
 *  thrown. Null if the meshes can't be read. */
AGoreGibActor* GoreTearWing(UWorld* World, const USkinnedMeshComponent& Wings, const USkinnedMeshComponent& Skin, bool bLeft, float BodyScale, const FLinearColor& SkinColour, int32 Seed);

/** Knock loose gore (gibs, organs, guts) along a bullet's line: a change of speed growing with `Damage`. */
void GorePushLine(UWorld* World, const FVector& From, const FVector& To, const FVector& Dir, float Damage);
/** Knock loose gore away from a blast or a blow at `At`, falling off to nothing at `RadiusCm`. */
void GorePushRadial(UWorld* World, const FVector& At, float RadiusCm, float Speed, const FVector& Bias = FVector::ZeroVector);

/**
 * A rope of intestine spilled from a burst trunk: a chain of points that falls, uncoils and drapes over the ground
 * (verlet: gravity, fixed lengths between the points, the sim's ground with friction), drawn as a tube of gut rebuilt
 * while it moves. Bullets, blasts and blows knock it about. Lies as long as gibs do, then shrinks away. Cosmetic.
 */
UCLASS(NotBlueprintable)
class RIM3D_API AGoreRopeActor : public AActor
{
	GENERATED_BODY()

public:
	AGoreRopeActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** `Nodes` world (the actor should sit where they are), `Velocity` per node (cm/s), `bLarge` the large intestine. */
	void Setup(const TArray<FVector>& Nodes, const TArray<FVector>& Velocity, bool bLarge, float Scale, int32 Seed);
	/** A change of speed for the points within `Radius` of `At` (all of them more weakly beyond). */
	void Push(const FVector& DeltaVelocity, const FVector& At, float Radius);
	bool IsAtRest() const { return bAtRest; }
	int32 GetNodeCount() const { return Pos.Num(); }
	/** The middle point (world). */
	FVector GetMiddle() const { return Pos.Num() > 0 ? Pos[Pos.Num() / 2] : GetActorLocation(); }
	/** Each rope in this world. */
	static void GetLive(const UWorld* World, TArray<AGoreRopeActor*>& Out);

private:
	void Rebuild(bool bFirst);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Tube;
	TArray<FVector> Pos;
	TArray<FVector> Prev;
	float Segment = 6.0f;
	float Radius = 1.25f;
	float Scale = 1.0f;
	float Age = 0.0f;
	float Accum = 0.0f;
	float StillFor = 0.0f;
	int32 Seed = 0;
	bool bLarge = false;
	bool bAtRest = false;
	bool bLanded = false;
};
