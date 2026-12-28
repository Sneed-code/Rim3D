#pragma once

#include "CoreMinimal.h"
#include "GoreStump.h"

#include "ColonySim/Loose.h"

#include "BodyShards.h"

class AGoreGibActor;
class UPoseableMeshComponent;
class USkinnedMeshComponent;
class UWorld;

/** Where a creature of flesh is open: a limb torn off, or a hole in its trunk (FSimMachineWreck::MeasureCut, MeasureWound). World space, for GoreMakeStump. */
struct FSimWreckCut
{
	FVector At = FVector::ZeroVector;
	/** Out of the body (or out of the torn-off piece). */
	FVector Outward = FVector::UpVector;
	FVector Front = FVector::ForwardVector;
	float RadiusCm = 0.0f;
	FGoreOutline Outline;
};

/**
 * A war machine coming apart (sneed 2026-12-03, docs/design/monsters.md "Wrecks"): "when they are destroyed random limbs,
 * bigger parts come off and there's sparks", and "everything else can break but the core / chest chassis ... is an actual
 * resource you can haul".
 *
 * The machine's mesh is read once (LOD0, as GoreTorso reads a body) and cut into its limbs by the skeleton: a limb is the
 * highest bone holding between 2% and 35% of the mesh's vertices (an arm, a leg, the head, a turret, a gun, the tail end of
 * a centroid), with everything on it. What no limb takes is the core: the chassis. BreakOff makes a limb a real piece of
 * the machine, as it is posed now (its own triangles and materials, in a procedural mesh), thrown off by AGoreGibActor's
 * sums (gravity, bounces on the sim's ground, tumbling), and hides those bones on the drawn mesh. LowestZ is where the rest
 * meets the ground, so the wreck can fall until it lies on it. Cosmetic: the sim keeps the wreck as one dead machine.
 */
class FSimMachineWreck
{
public:
	/** Reads the mesh and finds its limbs; false when its vertices can't be read (a cooked build). */
	bool Init(const USkinnedMeshComponent& Mesh);
	bool IsReady() const { return bReady; }
	int32 GetLimbCount() const { return Limbs.Num(); }
	bool IsGone(int32 Limb) const { return Limbs.IsValidIndex(Limb) && Limbs[Limb].bGone; }
	/** How big a share of the mesh the limb is (0 to 1). */
	float GetLimbShare(int32 Limb) const { return Limbs.IsValidIndex(Limb) ? Limbs[Limb].Share : 0.0f; }

	/**
	 * Throws `Limb` off the machine as drawn by `Posed` now: a piece flying at `Velocity` (cm/s, plus a tumble), its bones
	 * hidden on `Posed`. OutAt: where it came off (world). False if it is gone already or has no triangles.
	 */
	bool BreakOff(UWorld& World, USkinnedMeshComponent& Posed, int32 Limb, const FVector& Velocity, FVector& OutAt);
	/** The same for a part named by its bone (and everything on it): a plate, a tank or a shield unit knocked off while it
	 *  still fights (MachineRig `shed`), or a limb the sim says was shot off (`sever`). */
	bool BreakOffBone(UWorld& World, USkinnedMeshComponent& Posed, FName Bone, const FVector& Velocity, FVector& OutAt);
	/** The same for a creature of flesh (the Guess): the piece is meat, slaps down and smears. It comes back so its raw end can be put on; null if nothing came off. */
	AGoreGibActor* TearOffBone(UWorld& World, USkinnedMeshComponent& Posed, FName Bone, const FVector& Velocity);
	/**
	 * A body of stone, ice or staves comes apart (BodyShards.h): what hangs on these bones is cut into solid lumps of its own skin, thrown as `Fall` says
	 * from `Middle` (the body's, world) and moved by the rule for loose things. Returns how many; OutAt: the middle of them.
	 */
	int32 Shatter(UWorld& World, UPoseableMeshComponent& Posed, const TArray<int32>& Bones, const bodyshards::FFall& Fall, colony::loose::Kind Kind, const FVector& Middle, FVector& OutAt);
	/** The open edge where `Bone` (and everything on it) comes off, as posed now: the body's side of it, or the piece's. Call it before the bone is hidden. */
	bool MeasureCut(UPoseableMeshComponent& Posed, FName Bone, bool bOnPiece, FSimWreckCut& Out) const;
	/** A hole of `RadiusCm` in the skin on `Bone`, on the side of it that faces `Toward` (world), following the body's curve. */
	bool MeasureWound(UPoseableMeshComponent& Posed, FName Bone, const FVector& Toward, float RadiusCm, FSimWreckCut& Out) const;

	/**
	 * Marks the part that is hauled (MachineRig `core`): every bone under one of `Keep`, minus everything under one of
	 * `Drop`. From then on BreakOff leaves any limb holding a core bone alone (a centroid keeps its turret dome on its
	 * head). No-op when `Keep` names no bone of the mesh.
	 */
	void SetCore(const USkinnedMeshComponent& Posed, const TArray<FName>& Keep, const TArray<FName>& Drop);
	bool HasCore() const { return bHasCore; }
	/** Throws off everything that is not the core, each attached group (a leg, the whole tail behind the head) as one
	 *  piece moving at `Velocity` plus a little scatter. Returns how many pieces came off. */
	int32 BreakAllButCore(UWorld& World, UPoseableMeshComponent& Posed, const FVector& Velocity);
	/** The box round what is left of the machine as drawn now, in the space of `Frame` (sampled vertices). */
	FBox RestBox(const USkinnedMeshComponent& Mesh, const FTransform& Frame) const;

	/** The lowest point (world Z) of what is left of the machine, as drawn now (sampled vertices). */
	double LowestZ(const USkinnedMeshComponent& Mesh) const;
	/** The middle of what is left (world), as drawn now. */
	FVector RestCentre(const USkinnedMeshComponent& Mesh) const;
	/** Whether a bone is thrown off (no longer part of the wreck). */
	bool IsBoneGone(int32 Bone) const { return BoneGone.IsValidIndex(Bone) && BoneGone[Bone]; }
	/** Marks a bone (and what hangs on it) gone without throwing it: a part shed earlier while it still fought. */
	void MarkGone(const USkinnedMeshComponent& Mesh, FName Bone);
	int32 CountGone() const;
	/** The skin that follows each bone most, as the mesh was made (its own space), without what is gone; no more than about `Most` points a bone. */
	void SkinByBone(int32 Most, TArray<TArray<FVector>>& Out) const;

private:
	struct FLimb
	{
		TArray<int32> Bones;
		float Share = 0.0f;
		bool bGone = false;
	};
	struct FSection
	{
		int32 MaterialIndex = 0;
		uint32 BaseIndex = 0;
		uint32 NumTriangles = 0;
	};
	bool bReady = false;
	TArray<FVector3f> RefPosition;
	TArray<FVector3f> RefNormal;
	TArray<FVector2f> UV;
	/** The bone each vertex follows most. */
	TArray<int32> VertexBone;
	/** The limb each bone belongs to, or INDEX_NONE (the core). */
	TArray<int32> BoneLimb;
	TArray<FLimb> Limbs;
	/** The hauled part's bones (SetCore). */
	TArray<bool> BoneCore;
	bool bHasCore = false;
	/** Bones already thrown off (their vertices are no longer part of the wreck). */
	TArray<bool> BoneGone;
	/** Throws the vertices on `Bones` (not gone yet) off as one piece and hides those bones. */
	bool ThrowBones(UWorld& World, USkinnedMeshComponent& Posed, const TArray<int32>& Bones, const FVector& Velocity, FVector& OutAt, float TumbleScale = 1.0f, AGoreGibActor** OutFlesh = nullptr);
	/** `Top` and every bone under it. */
	static TArray<int32> BonesUnder(const FReferenceSkeleton& Ref, int32 Top);
	TArray<uint32> Indices;
	TArray<FSection> Sections;
	TArray<FMatrix44f> InvRef;
	/** Every so many vertices of the core and each limb, for LowestZ. */
	TArray<int32> Samples;
};
