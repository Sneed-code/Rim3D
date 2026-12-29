#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "GoreSlack.h"

#include "SeveredPieceActor.generated.h"

class ULooseSubsystem;
class UMorphTarget;
class UPoseableMeshComponent;

/**
 * A limb or a head that came off (docs/design/body-health.md part F, "Gore"): copies of the pawn's meshes with
 * every bone outside the piece flattened or folded into the cut, its open end capped with flesh and bone, thrown
 * clear and left to tumble to the ground. Cosmetic: the sim only knows the piece exists and where its body was
 * (Snapshot::severedPieces); the fight subsystem makes and removes these. It flies by its own small sums (gravity, a bounce on the sim's ground), because the drawn ground has no
 * physics shape to land on.
 */
UCLASS(NotBlueprintable)
class RIM3D_API ASeveredPieceActor : public AActor
{
	GENERATED_BODY()

public:
	ASeveredPieceActor();

	virtual void Tick(float DeltaSeconds) override;

	/** Thrown: a speed in cm/s and a spin in degrees a second. `Radius`: how far its middle rests over the ground, cm. */
	void Throw(const FVector& InVelocity, const FRotator& InSpin, float InRadius);
	/** Knocked by a bullet, a blow or a blast (sneed, 2026-11-22: severed parts must obey physics): a change of speed in
	 *  cm/s, applied at `At` (world) so an off-centre hit sets it spinning; a piece at rest wakes and flies again. */
	void Push(const FVector& DeltaVelocity, const FVector& At);
	/** Roughly how far the piece reaches from its middle, cm (a bullet's line passing this close knocks it). */
	float GetReachCm() const { return FMath::Max(Radius * 2.5f, 12.0f); }
	int32 GetPushes() const { return Pushes; }
	/** A hand has it (docs/design/executions.md): whoever calls this moves it, no rule does, until Release lets it fly. */
	void Hold();
	void Release(const FVector& InVelocity, const FRotator& InSpin);
	bool IsHeld() const { return bHeld; }
	/** The one rule for loose things moves it (ULooseSubsystem): shots, blows, blasts and feet reach it there. */
	bool IsLoose() const { return LooseId != 0; }
	uint32 GetLooseId() const { return LooseId; }
	/** The points of the drawn skin as it is posed now (world, cm), every `Stride`th: what MeasureSkinLengthCm goes round.
	 *  `OutBones`: the bone each of them moves with most. */
	void GetSkinPoints(TArray<FVector>& Out, int32 Stride, TArray<FName>* OutBones = nullptr) const;
	/** A bone at or below the cut as it is posed on the piece (component space of `Mesh`, one of its copied meshes). Parents first.
	 *  The rule for loose things finds the joints among them itself (colony::loose::readLimbs) and bends them. */
	void AddBone(UPoseableMeshComponent* Mesh, FName Bone, FName Parent, const FTransform& Rest) { LimpBones.Add({Mesh, Bone, Parent, Rest}); }
	/** The copied mesh that has this bone on the piece, for what is worn there; null: none. */
	UPoseableMeshComponent* FindMeshWith(FName Bone) const;
	void AddMesh(UPoseableMeshComponent* Mesh) { Meshes.Add(Mesh); }
	int32 GetMeshCount() const { return Meshes.Num(); }
	bool IsAtRest() const { return bAtRest; }
	/** The way a limb runs, in the piece's own space: it comes to rest lying along the ground, not standing on its end. */
	void SetLimbAxis(const FVector& InAxis) { LimbAxis = InAxis.GetSafeNormal(); }
	/** The open end (its stump cap): blood drips from there for a while once the piece has come down. */
	void SetCutEnd(USceneComponent* InEnd) { CutEnd = InEnd; }
	const USceneComponent* GetCutEnd() const { return CutEnd; }
	/** The shape that opens its own animal's mouth on the body, beside the one every face has, and how far its head is an animal's. */
	void SetKinJaw(FName Shape, float Weight) { KinJaw = Shape; KinJawWeight = Weight; }
	/** How far its jaw hangs open now; -1: it has none (for the smoke tests). */
	float GetJawOpen() const { return JawOn; }
	bool HasTongue() const { return bTongue; }
	/** Which piece it is (colony::SeveredBits: an arm, a leg, the head...). */
	void SetBit(uint16 InBit) { Bit = InBit; }
	uint16 GetBit() const { return Bit; }
	/**
	 * The piece's drawn skin as it is posed now (every copied mesh's vertices skinned on the CPU, hidden sections and scalp
	 * hair left out, which may hang long): the longest side of the box round it, cm. A clean head is about 25 to 35 cm; a
	 * piece with skin still tied to bones that stayed behind is drawn out much longer. -1 if no vertices could be read (a
	 * cooked build keeps no CPU copy). `OutVertices`: how many were measured.
	 */
	float MeasureSkinLengthCm(int32& OutVertices) const;

private:
	struct FBone
	{
		TWeakObjectPtr<UPoseableMeshComponent> Mesh;
		FName Name;
		FName Parent;
		FTransform Rest;
		int32 Part = 0;
		int32 ParentPart = 0;
		FTransform ParentRest;
	};
	/** Given to the rule with its joints. */
	uint32 TakeLimp(ULooseSubsystem& Loose);
	/** The bones where one part of it meets the next, turned as the rule has them. */
	void BendJoints(const ULooseSubsystem& Loose);
	/** What hangs limp on it: found among its meshes' shapes, laid for its shape to be measured... */
	void FindSlack(const ULooseSubsystem& Loose);
	/** ...given to the rule... */
	void HangSlack(ULooseSubsystem& Loose, const TFunctionRef<int32(FName)>& PartOf);
	/** ...and drawn as the rule has it now. */
	void ShowSlack(const ULooseSubsystem& Loose);
	/** It comes down for the first time: blood where it lands, drips from its open end. */
	void Land(const FVector& At);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;
	UPROPERTY()
	TArray<TObjectPtr<UPoseableMeshComponent>> Meshes;
	UPROPERTY()
	TObjectPtr<USceneComponent> CutEnd;
	FVector Velocity = FVector::ZeroVector;
	FRotator Spin = FRotator::ZeroRotator;
	FVector LimbAxis = FVector::ZeroVector;
	float Radius = 8.0f;
	uint16 Bit = 0;
	bool bAtRest = false;
	bool bLanded = false;
	bool bHeld = false;
	int32 Pushes = 0;
	/** A shape of a copied mesh that shows one way of what hangs. */
	struct FSlackShape
	{
		TWeakObjectPtr<UPoseableMeshComponent> Mesh;
		const UMorphTarget* Shape = nullptr;
		int32 Index = INDEX_NONE;
		std::array<int, 2> Kind{-1, 0};  // of the rules
		std::array<int, 2> Of{-1, 0};    // of this piece
		float Scale = 1.0f;
		bool bEases = false;             // the tongue held out in front, which gives way as it hangs
	};
	TArray<FSlackShape> Slack;
	FGoreTongue Tongue;
	std::array<int, 2> TongueHangs{-1, 0};
	std::array<int, 2> TongueLolls{-1, 0};
	std::array<int, 2> JawOf{-1, 0};
	FName KinJaw;
	float KinJawWeight = 0.0f;
	float JawOn = -1.0f;
	bool bTongue = false;
	FName TongueBone;
	TArray<float> SlackShown;
	bool bSlackShown = false;
	uint32 LooseId = 0;
	TArray<FBone> LimpBones;
	/** The same, only where two parts meet: what is set while it moves. */
	TArray<FBone> Hinges;
};
