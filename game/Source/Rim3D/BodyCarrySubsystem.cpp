#include "BodyCarrySubsystem.h"

#include "Animation/MorphTarget.h"
#include "Animation/PoseSnapshot.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"

#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/ArmPose.h"
#include "ColonySim/CarryPose.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

static TAutoConsoleVariable<int32> GBodyCarry(TEXT("Pawns.CarryOnBack"), 1,
	TEXT("1: a carried downed pawn or corpse rides on its carrier's back, back to back, glued there; 0: left where it lies."));
static TAutoConsoleVariable<int32> GBodyCarryHoldWrists(TEXT("Pawns.CarryHoldWrists"), 0,
	TEXT("1: the carrier's hands hold the carried body's wrists at its chest (its arms over the carrier's shoulders); 0 (sneed 2026-12-14): ")
	TEXT("the carrier's arms move as they always do and the carried arms hang limp behind."));

namespace
{
	const FName BodyCarryChest(TEXT("spine_03"));
	/** The carrier's bone the body is fastened to: the upper chest (the shoulder blades), else the chest. */
	const FName BodyCarrySeatBone(TEXT("spine_05"));
	const FName BodyCarryNeck(TEXT("neck_01"));
	const FName BodyCarryPelvis(TEXT("pelvis"));

	// --- The seat (cm at a 1.0 body). ---
	/** The carried shoulders this far above the carrier's: its arms hang back down over the carrier's shoulders (a natural
	 *  reach behind it, not a wrench), its head clear above the carrier's, its hips clear of the carrier's running heels. */
	constexpr float BodyCarryRaise = 27.0f;
	/** Before measuring: the two spines this far apart (the backs touching), and a carried body this far off a pack's outside. */
	constexpr float BodyCarryBackGuess = 23.0f;
	constexpr float BodyCarryPackOut = 11.0f;
	/** The carried elbow rests this far over the carrier's shoulder joint (its deltoid and the carried arm's thickness). */
	constexpr float BodyCarryShoulderTop = 11.0f;
	/** The carried wrists, held at the carrier's chest: this far in front of its shoulder line, down from it, and in toward the
	 *  middle (a share of the shoulders' half width). */
	constexpr float BodyCarryChestFront = 15.0f;
	constexpr float BodyCarryWristDown = 19.0f;
	constexpr float BodyCarryWristIn = 0.75f;
	// At most this many fits move the body, a third of a second apart, until it lies well (then it holds still: it never
	// shifts on the back). One fit tips it 20 degrees at most, and some pairs need twice that.
	constexpr int32 BodyCarryFitSettle = 12;
	constexpr int32 BodyCarryLiesInRow = 3;
	constexpr int32 BodyCarryLiesInRowPack = 2;  // it sways more there, and three in a row hardly ever came
	// Held, it gives way outward if the back under it presses this much too deep: 2 mm a look, 4 mm in all (never seen).
	constexpr float BodyCarryHeldTooDeep = 0.4f;
	constexpr float BodyCarryHeldStep = 0.2f;
	constexpr float BodyCarryHeldMost = 0.4f;
	constexpr float BodyCarryFitSeconds = 0.3f;
	/** And at least this many looks before it is done: the carrier is still straightening from the lift at the first. */
	constexpr int32 BodyCarryFitFewest = 3;
	/** How many times one carry writes both backs to the log. */
	constexpr int32 BodyCarryBacksWritten = 3;
	/** From the lifted pose and place to the glued one (s). */
	constexpr float BodyCarryGlueSeconds = 0.35f;

	// --- The carried pose. ---
	/** The thighs out behind (degrees off hanging straight down, by gravity) and apart, the shins hanging out behind, the knee bend kept within
	 *  these (degrees), the feet pointed this much, the head back and to the side. */
	constexpr float BodyCarryHipBend = 46.0f;
	constexpr float BodyCarryLegsApart = 0.06f;
	constexpr float BodyCarryShinOut = 0.12f;
	constexpr float BodyCarryKneeMin = 15.0f;
	/** The knees and feet stay this far behind the carrier's back (cm; the back taken as a plane BodyCarryBackSkin behind its
	 *  spine bone, about where its shoulder blades and buttocks are). */
	constexpr float BodyCarryBackSkin = 13.0f;
	constexpr float BodyCarryKneeClear = 11.0f;
	constexpr float BodyCarryFootClear = 9.0f;
	/** And this far behind its pelvis (cm), level: its buttocks and the hands at its sides. */
	constexpr float BodyCarryHipsBehind = 16.0f;
	/** The carrier's elbows give way to the legs on its back: a thigh's, a shin's and an arm's radius (cm at a 1.0 body), and
	 *  this much room between them. */
	constexpr float BodyCarryThighRadius = 7.0f;
	constexpr float BodyCarryShinRadius = 5.0f;
	constexpr float BodyCarryArmRadius = 4.5f;
	constexpr float BodyCarryArmRoom = 2.5f;
	/** Balls round the carrier's shins, feet and forearms that the carried knees and feet keep out of (cm). */
	constexpr float BodyCarryLimbBall = 16.0f;
	// Limp hanging arms (Pawns.CarryHoldWrists 0): how far out behind the carrier's back the wrists hang, cm.
	constexpr float BodyCarryArmHangBack = 10.0f;
	// And out to the side, off the carrier's back (cm).
	constexpr float BodyCarryArmHangOut = 12.0f;
	/** The carried body sits this far to the carrier's right (cm). 0: off the middle the backs no longer match (tried 7). */
	constexpr float BodyCarrySideOffset = 0.0f;
	constexpr float BodyCarryKneeMax = 105.0f;
	constexpr float BodyCarryFootPoint = 25.0f;
	/** A head and neck as a rounded line this thick (cm at a 1.0 body), and the room two heads keep: they sway a little. */
	constexpr float BodyCarryHeadRadius = 9.0f;
	constexpr float BodyCarryHeadRoom = 3.0f;
	/** Over a pack the body is tipped with its head to the carrier's, and a run's stride took up to 3.6 of those 3 cm (PC 2026-12-28). */
	constexpr float BodyCarryHeadRoomPack = 5.5f;
	constexpr float BodyCarryHeadBack = -20.0f;
	constexpr float BodyCarryHeadRoll = 30.0f;
	/** Gravity as the hanging legs and head feel it: a spring after the real one plus the carrier's speeding up and slowing
	 *  down (this share of it), at most this far off the real one (degrees). */
	constexpr float BodyCarrySwayRate = 7.0f;
	constexpr float BodyCarrySwayDamping = 0.45f;
	constexpr float BodyCarrySwayAccelShare = 0.6f;
	constexpr float BodyCarrySwayMaxAccel = 1200.0f;
	constexpr float BodyCarrySwayMaxDegrees = 12.0f;

	// --- The lift and the lay (the ragdoll's). ---
	constexpr float BodyCarryLinearDamping = 0.05f;
	constexpr float BodyCarryAngularDamping = 2.0f;
	constexpr float BodyCarryCalmLift = 2.0f;
	constexpr float BodyCarrySnap = 150.0f;
	constexpr float BodyCarryOwnLiftSeconds = 0.9f;
	constexpr float BodyCarryFollowRate = 14.0f;
	constexpr float BodyCarryLiftRise = 26.0f;
	constexpr float BodyCarryLayRise = 8.0f;
	constexpr float BodyCarryLayBehind = 75.0f;
	constexpr float BodyCarryLayGroundUp = 16.0f;
	constexpr float BodyCarryLayBedUp = 62.0f;

	/** From this deep a pack (cm behind the carrier's spine bone) the carried wrists rest over the shoulders, not at the chest. */
	constexpr float BodyCarryPackArms = 25.0f;

	float BodyCarryEase(float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	FVector BodyCarryArc(const FVector& From, const FVector& To, float T, float Rise)
	{
		FVector At = FMath::Lerp(From, To, T);
		At.Z += Rise * 4.0f * T * (1.0f - T);
		return At;
	}

	FTransform BodyCarryBlend(const FTransform& A, const FTransform& B, float T)
	{
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), T).GetNormalized(), FMath::Lerp(A.GetLocation(), B.GetLocation(), T),
			FMath::Lerp(A.GetScale3D(), B.GetScale3D(), T));
	}

	/** Moves every body of a ragdoll so the chest lands on To, the rest kept as it lies relative to it, all still. */
	void BodyCarryTeleport(USkeletalMeshComponent& Mesh, const FTransform& To)
	{
		const FBodyInstance* Chest = Mesh.GetBodyInstance(BodyCarryChest);
		if (!Chest || !Chest->IsValidBodyInstance())
		{
			return;
		}
		FTransform From = Chest->GetUnrealWorldTransform();
		From.SetScale3D(FVector::OneVector);
		FTransform Target = To;
		Target.SetScale3D(FVector::OneVector);
		const FTransform Delta = From.Inverse() * Target;
		for (FBodyInstance* Body : Mesh.Bodies)
		{
			if (!Body || !Body->IsValidBodyInstance())
			{
				continue;
			}
			const FTransform Old = Body->GetUnrealWorldTransform();
			FTransform New = FTransform(Old.GetRotation(), Old.GetLocation()) * Delta;
			New.SetScale3D(Old.GetScale3D());
			Body->SetBodyTransform(New, ETeleportType::TeleportPhysics);
			Body->SetLinearVelocity(FVector::ZeroVector, false);
			Body->SetAngularVelocityInRadians(FVector::ZeroVector, false);
		}
	}

	USphereComponent* BodyCarryPoint(AActor& Holder, const FTransform& At)
	{
		USphereComponent* Point = NewObject<USphereComponent>(&Holder);
		Point->SetSphereRadius(3.0f);
		Point->SetMobility(EComponentMobility::Movable);
		Point->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Point->SetCollisionResponseToAllChannels(ECR_Ignore);
		Point->SetHiddenInGame(true);
		Point->RegisterComponent();
		Point->SetWorldTransform(At);
		Point->SetSimulatePhysics(false);
		return Point;
	}

	/** A component shown in the game. */
	bool BodyCarryShown(const UPrimitiveComponent& Mesh)
	{
		return Mesh.IsVisible() && !Mesh.bHiddenInGame && Mesh.IsRegistered();
	}

	/** How much of a skinned vertex rides the back: the spine and collar bones (Torso), the hips (Hip). */
	void BodyCarryBoneKinds(const FReferenceSkeleton& Ref, TArray<uint8>& Out)
	{
		Out.Init(0, Ref.GetNum());
		for (int32 B = 0; B < Ref.GetNum(); ++B)
		{
			const FString Name = Ref.GetBoneName(B).ToString().ToLower();
			if (Name.Contains(TEXT("spine")) || Name.Contains(TEXT("clavicle")) || Name.Contains(TEXT("breast")) || Name.Contains(TEXT("chest")))
			{
				Out[B] = 1;
			}
			else if (Name.Contains(TEXT("pelvis")) || Name.Contains(TEXT("butt")) || Name.Contains(TEXT("glute")))
			{
				Out[B] = 2;
			}
		}
	}

	/** The drawn vertices of a skinned mesh that lie on the back (in Seat's space): the torso's (and, with bHips, the hips'),
	 *  as this frame draws them, body shape sliders included. False if the mesh keeps no copy to read (a cooked build). */
	bool BodyCarryReadSkinned(const USkinnedMeshComponent& Mesh, bool bHips, const FTransform& Seat, TArray<FVector>& Out)
	{
		const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || InvRef.Num() != Ref.GetNum())
		{
			return false;
		}
		TArray<uint8> Kinds;
		BodyCarryBoneKinds(Ref, Kinds);
		// Each bone's skinning matrix as drawn now, into the seat's space (a mesh following another's pose reads that pose).
		const FMatrix44f ToSeat(Seat.ToInverseMatrixWithScale());
		TArray<FMatrix44f> Skin;
		Skin.SetNum(Ref.GetNum());
		for (int32 B = 0; B < Ref.GetNum(); ++B)
		{
			Skin[B] = InvRef[B] * FMatrix44f(Mesh.GetBoneTransform(B).ToMatrixWithScale()) * ToSeat;
		}
		TArray<FVector3f> Shaped;
		Shaped.SetNumUninitialized(Count);
		for (uint32 V = 0; V < Count; ++V)
		{
			Shaped[V] = Positions.VertexPosition(V);
		}
		if (const USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(&Mesh))
		{
			for (const TObjectPtr<UMorphTarget>& Morph : Asset->GetMorphTargets())
			{
				const float W = Morph ? Skeletal->GetMorphTarget(Morph->GetFName()) : 0.0f;
				if (FMath::Abs(W) < 0.01f || Morph->GetMorphLODModels().Num() == 0)
				{
					continue;
				}
				for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[0].Vertices)
				{
					if (Delta.SourceIdx < Count)
					{
						Shaped[Delta.SourceIdx] += Delta.PositionDelta * W;
					}
				}
			}
		}
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		USkinnedMeshComponent& Shown = const_cast<USkinnedMeshComponent&>(Mesh);
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (!Shown.IsMaterialSectionShown(Section.MaterialIndex, 0))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				FVector3f P = FVector3f::ZeroVector;
				float Total = 0.0f;
				float Back = 0.0f;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const uint32 Local = Weights.GetBoneIndex(V, K);
					if (W <= 0.0f || static_cast<int32>(Local) >= Section.BoneMap.Num())
					{
						continue;
					}
					const int32 Bone = Section.BoneMap[Local];
					if (!Skin.IsValidIndex(Bone))
					{
						continue;
					}
					P += FVector3f(Skin[Bone].TransformPosition(Shaped[V])) * W;
					Total += W;
					Back += Kinds[Bone] == 1 || (bHips && Kinds[Bone] == 2) ? W : 0.0f;
				}
				// Mostly on the back's bones: a shoulder's or a thigh's skin moves on its own and is left out.
				if (Total > 0.0f && Back >= 0.6f * Total)
				{
					Out.Add(FVector(P / Total));
				}
			}
		}
		return true;
	}

	/** Every vertex of a worn pack (a static model), in Seat's space. */
	bool BodyCarryReadStatic(const UStaticMeshComponent& Pack, const FTransform& Seat, TArray<FVector>& Out)
	{
		const UStaticMesh* Mesh = Pack.GetStaticMesh();
		const FStaticMeshRenderData* Data = Mesh ? Mesh->GetRenderData() : nullptr;
		if (!Data || Data->LODResources.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		const FPositionVertexBuffer& Positions = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		if (Count == 0 || !Positions.GetVertexData())
		{
			return false;
		}
		const FTransform ToSeat = Pack.GetComponentTransform().GetRelativeTransform(Seat);
		const uint32 Every = FMath::Max<uint32>(1, Count / 30000);
		for (uint32 V = 0; V < Count; V += Every)
		{
			Out.Add(ToSeat.TransformPosition(FVector(Positions.VertexPosition(V))));
		}
		return true;
	}

	/** All of a pawn's drawn back (its body, the clothes on it, a worn pack), in Seat's space. */
	int32 BodyCarryReadBack(const ASimPawnActor& Pawn, bool bHips, const FTransform& Seat, TArray<FVector>& Out, TArray<FVector>* OutPacks = nullptr)
	{
		int32 Meshes = 0;
		TInlineComponentArray<USkinnedMeshComponent*> Skinned(&Pawn);
		for (const USkinnedMeshComponent* Mesh : Skinned)
		{
			if (Mesh && BodyCarryShown(*Mesh) && BodyCarryReadSkinned(*Mesh, bHips, Seat, Out))
			{
				++Meshes;
			}
		}
		TArray<const UStaticMeshComponent*> Packs;
		Pawn.GetBackProps(Packs);
		for (const UStaticMeshComponent* Pack : Packs)
		{
			const int32 Before = Out.Num();
			if (Pack && BodyCarryShown(*Pack) && BodyCarryReadStatic(*Pack, Seat, Out))
			{
				++Meshes;
				if (OutPacks)
				{
					OutPacks->Append(Out.GetData() + Before, Out.Num() - Before);
				}
			}
		}
		return Meshes;
	}
}

TStatId UBodyCarrySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBodyCarrySubsystem, STATGROUP_Tickables);
}

void UBodyCarrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BridgeSource = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<USimPawnSubsystem>();
}

float UBodyCarrySubsystem::CarrierBend(const colony::ThingView& View)
{
	if (View.carryingPawn == colony::kNoEntity || View.downed || View.dead)
	{
		return 0.0f;
	}
	const float S = FMath::Clamp(View.carryShare, 0.0f, 1.0f);
	switch (View.carryPhase)
	{
	case 1:  // lifting: down to the body, then up with it on the back
		return S < 0.45f ? FMath::Lerp(12.0f, 62.0f, BodyCarryEase(S / 0.45f)) : FMath::Lerp(62.0f, 20.0f, BodyCarryEase((S - 0.45f) / 0.55f));
	case 3:  // laying: down with it, then straightening as it slides off
		return S < 0.6f ? FMath::Lerp(20.0f, 64.0f, BodyCarryEase(S / 0.6f)) : FMath::Lerp(64.0f, 24.0f, BodyCarryEase((S - 0.6f) / 0.4f));
	default:
		return 20.0f;  // leaning into the weight on the back
	}
}

bool UBodyCarrySubsystem::GetGlueStats(uint32 CarriedId, FGlueStats& Out) const
{
	const FCarry* Carry = Carries.Find(CarriedId);
	if (!Carry)
	{
		return false;
	}
	Out = Carry->Stats;
	return true;
}

FQuat UBodyCarrySubsystem::ChestRotation(const ASimPawnActor& Carried, const FVector& Front, const FVector& Up) const
{
	const USkeletalMeshComponent* Ragdoll = Carried.GetBody();
	const USkeletalMesh* Asset = Ragdoll ? Ragdoll->GetSkeletalMeshAsset() : nullptr;
	if (!Asset)
	{
		return FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
	}
	const FQuat ChestRest = FTransform(Asset->GetComposedRefPoseMatrix(BodyCarryChest)).GetRotation();
	const FQuat MeshToActor = Ragdoll->GetRelativeRotation().Quaternion();
	const FVector LocalFront = MeshToActor.UnrotateVector(FVector::ForwardVector);
	const FVector LocalUp = MeshToActor.UnrotateVector(FVector::UpVector);
	const FQuat Want = FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
	const FQuat Local = FRotationMatrix::MakeFromXZ(LocalFront, LocalUp).ToQuat();
	return Want * Local.Inverse() * ChestRest;
}

bool UBodyCarrySubsystem::MakeSeat(const ASimPawnActor& Carrier, USkeletalMeshComponent*& OutMesh, FName& OutBone, FSeat& Out) const
{
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Carrier);
	if (!Mesh)
	{
		return false;
	}
	const FName Bone = Mesh->GetBoneIndex(BodyCarrySeatBone) != INDEX_NONE ? BodyCarrySeatBone : BodyCarryChest;
	for (const FName Name : {Bone, BodyCarryPelvis, BodyCarryNeck, FName(TEXT("upperarm_l")), FName(TEXT("upperarm_r"))})
	{
		if (Mesh->GetBoneIndex(Name) == INDEX_NONE)
		{
			return false;
		}
	}
	const FTransform SeatWorld = Mesh->GetSocketTransform(Bone);
	const FVector Pelvis = Mesh->GetSocketLocation(BodyCarryPelvis);
	const FVector Neck = Mesh->GetSocketLocation(BodyCarryNeck);
	const FVector Shoulder[2] = {Mesh->GetSocketLocation(TEXT("upperarm_l")), Mesh->GetSocketLocation(TEXT("upperarm_r"))};
	const FVector Up = (Neck - Pelvis).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Forward = Carrier.GetActorForwardVector();
	FVector Front = Forward - Up * FVector::DotProduct(Forward, Up);
	Front = Front.IsNearlyZero() ? Forward : Front.GetSafeNormal();
	const FVector Right = FVector::CrossProduct(Up, Front).GetSafeNormal();
	const float Scale = Carrier.GetBodyScale();
	const FVector Mid = (Shoulder[0] + Shoulder[1]) * 0.5;
	const float Half = FMath::Max(8.0f * Scale, static_cast<float>(FVector::Dist(Shoulder[0], Shoulder[1])) * 0.5f);
	FSeat Seat;
	Seat.UnitCm = FMath::Max(0.01f, static_cast<float>(SeatWorld.GetScale3D().X));
	Seat.Up = SeatWorld.InverseTransformVectorNoScale(Up).GetSafeNormal();
	Seat.Front = SeatWorld.InverseTransformVectorNoScale(Front).GetSafeNormal();
	Seat.Right = SeatWorld.InverseTransformVectorNoScale(Right).GetSafeNormal();
	Seat.Chest = FVector::ZeroVector;  // the bone itself
	Seat.ShoulderMid = SeatWorld.InverseTransformPosition(Mid);
	Seat.PelvisHeight = static_cast<float>(FVector::DotProduct(SeatWorld.InverseTransformPosition(Pelvis), Seat.Up));
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Out1 = Side == 0 ? -Right : Right;
		Seat.ShoulderTop[Side] = SeatWorld.InverseTransformPosition(Shoulder[Side] + (Up * BodyCarryShoulderTop + Front * 2.0f + Out1 * 6.0f) * Scale);
		Seat.Wrist[Side] = SeatWorld.InverseTransformPosition(Mid + Out1 * (Half * BodyCarryWristIn) + (Front * BodyCarryChestFront - Up * BodyCarryWristDown) * Scale);
		Seat.Elbow[Side] = SeatWorld.InverseTransformPosition(Shoulder[Side] + (Out1 * 6.0f + Front * 14.0f - Up * 24.0f) * Scale);
		Seat.WristPack[Side] = SeatWorld.InverseTransformPosition(Shoulder[Side] + (Out1 * 8.0f + Front * 14.0f - Up * 10.0f) * Scale);
	}
	OutMesh = Mesh;
	OutBone = Bone;
	Out = Seat;
	return true;
}

float UBodyCarrySubsystem::PackDepth(const ASimPawnActor& Carrier, const FTransform& SeatWorld, const FSeat& Seat, uint64& Key)
{
	Key = 0;
	float Furthest = 0.0f;
	TArray<const UStaticMeshComponent*> Packs;
	Carrier.GetBackProps(Packs);
	for (const UStaticMeshComponent* Pack : Packs)
	{
		if (!Pack || !BodyCarryShown(*Pack))
		{
			continue;
		}
		Key = Key * 31 + reinterpret_cast<UPTRINT>(Pack) + 1;
		// Its box in the seat bone's own space (tight, not the world's axis box).
		const FBox Box = Pack->CalcBounds(Pack->GetComponentTransform().GetRelativeTransform(SeatWorld)).GetBox();
		for (int32 K = 0; K < 8; ++K)
		{
			const FVector Corner(K & 1 ? Box.Max.X : Box.Min.X, K & 2 ? Box.Max.Y : Box.Min.Y, K & 4 ? Box.Max.Z : Box.Min.Z);
			Furthest = FMath::Max(Furthest, static_cast<float>(FVector::DotProduct(Corner - Seat.Chest, -Seat.Front)));
		}
	}
	return Furthest;
}

FTransform UBodyCarrySubsystem::GuessRel(const FCarry& Carry, const ASimPawnActor& Carried, const FTransform& SeatWorld, const TArray<FTransform>& PoseCS) const
{
	const FSeat& Seat = Carry.Seat;
	const USkeletalMeshComponent* Body = Carried.GetBody();
	const USkeletalMesh* Asset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	const ASimPawnActor* Carrier = Carry.Carrier.Get();
	if (!Asset || !Carrier)
	{
		return FTransform::Identity;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const int32 ArmL = Ref.FindBoneIndex(TEXT("upperarm_l"));
	const int32 ArmR = Ref.FindBoneIndex(TEXT("upperarm_r"));
	const int32 Chest = Ref.FindBoneIndex(BodyCarryChest);
	if (!PoseCS.IsValidIndex(ArmL) || !PoseCS.IsValidIndex(ArmR) || !PoseCS.IsValidIndex(Chest))
	{
		return FTransform::Identity;
	}
	const float Unit = Seat.UnitCm;
	const float K = static_cast<float>(Body->GetComponentScale().X) / Unit;  // the carried mesh's units to bone units
	const float CarrierScale = Carrier->GetBodyScale();
	const float CarriedScale = Carried.GetBodyScale();
	// Back to back, its head along the carrier's spine: the mesh faces +Y with +Z up; its front goes behind the carrier.
	const FQuat Rot = FRotationMatrix::MakeFromYZ(-Seat.Front, Seat.Up).ToQuat();
	const FVector ShoulderMid = (PoseCS[ArmL].GetLocation() + PoseCS[ArmR].GetLocation()) * 0.5;
	FVector Loc = Seat.ShoulderMid + Seat.Up * (BodyCarryRaise * CarrierScale / Unit) - Rot.RotateVector(ShoulderMid * K);
	const FVector ChestAt = Loc + Rot.RotateVector(PoseCS[Chest].GetLocation() * K);
	const float Back = FMath::Max(BodyCarryBackGuess * 0.5f * (CarrierScale + CarriedScale) / Unit, Carry.PackDepth + BodyCarryPackOut * CarriedScale / Unit);
	const float Depth = static_cast<float>(FVector::DotProduct(ChestAt - Seat.Chest, -Seat.Front));
	const float Side = static_cast<float>(FVector::DotProduct(ChestAt - Seat.Chest, Seat.Right));
	Loc += -Seat.Front * (Back - Depth) - Seat.Right * Side + Seat.Right * (BodyCarrySideOffset * CarrierScale / Unit);
	return FTransform(Rot, Loc, FVector(K));
}

FVector UBodyCarrySubsystem::WristOf(const FCarry& Carry, int32 Side)
{
	return Carry.PackDepth * Carry.Seat.UnitCm > BodyCarryPackArms ? Carry.Seat.WristPack[Side] : Carry.Seat.Wrist[Side];
}

void UBodyCarrySubsystem::ArmTargets(const FCarry& Carry, const FTransform& Rel, FVector OutElbow[2], FVector OutWrist[2], int32 OutSide[2]) const
{
	// The carried body faces away, so its left hand goes over the carrier's shoulder nearer its own left (+X in its mesh).
	const FVector TopL = Rel.InverseTransformPosition(Carry.Seat.ShoulderTop[0]);
	const FVector TopR = Rel.InverseTransformPosition(Carry.Seat.ShoulderTop[1]);
	const int32 LeftGoesTo = TopL.X > TopR.X ? 0 : 1;
	OutSide[0] = LeftGoesTo;
	OutSide[1] = 1 - LeftGoesTo;
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		OutElbow[Hand] = Rel.InverseTransformPosition(Carry.Seat.ShoulderTop[OutSide[Hand]]);
		OutWrist[Hand] = Rel.InverseTransformPosition(WristOf(Carry, OutSide[Hand]));
	}
}

bool UBodyCarrySubsystem::MakePose(const ASimPawnActor& Carried, const TArray<FTransform>& Base, const FVector Elbow[2], const FVector Wrist[2],
	const FVector& Down, const FVector& Sway, TArray<FTransform>& OutLocal, TArray<FTransform>& OutCS, const FCarryClear* Clear) const
{
	const USkeletalMeshComponent* Body = Carried.GetBody();
	const USkeletalMesh* Asset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!Asset)
	{
		return false;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const TArray<FTransform>& RefLocal = Ref.GetRefBonePose();
	const int32 N = Ref.GetNum();
	const auto Find = [&Ref](const TCHAR* Name) { return Ref.FindBoneIndex(FName(Name)); };
	// The body's own bones start from the mesh's rest (straight, arms out); the rest (fingers, toes, twists) keep the pose
	// it was lifted in, so the hands stay relaxed.
	TArray<bool> Rest;
	Rest.Init(false, N);
	for (int32 B = 0; B < N; ++B)
	{
		const FString Name = Ref.GetBoneName(B).ToString();
		Rest[B] = B == 0 || Name.StartsWith(TEXT("pelvis")) || Name.StartsWith(TEXT("spine")) || Name.StartsWith(TEXT("neck")) || Name == TEXT("head") ||
				  Name.StartsWith(TEXT("clavicle")) || Name == TEXT("upperarm_l") || Name == TEXT("upperarm_r") || Name == TEXT("lowerarm_l") ||
				  Name == TEXT("lowerarm_r") || Name == TEXT("hand_l") || Name == TEXT("hand_r") || Name == TEXT("thigh_l") || Name == TEXT("thigh_r") ||
				  Name == TEXT("calf_l") || Name == TEXT("calf_r") || Name == TEXT("foot_l") || Name == TEXT("foot_r");
	}
	OutLocal.SetNum(N);
	OutCS.SetNum(N);
	for (int32 B = 0; B < N; ++B)
	{
		OutLocal[B] = RefLocal[B];
		if (!Rest[B] && Base.IsValidIndex(B))
		{
			OutLocal[B].SetRotation(Base[B].GetRotation());
		}
	}
	const auto Compose = [&]()
	{
		for (int32 B = 0; B < N; ++B)
		{
			const int32 Parent = Ref.GetParentIndex(B);
			OutCS[B] = Parent >= 0 ? OutLocal[B] * OutCS[Parent] : OutLocal[B];
		}
	};
	Compose();
	// A bone turned (in the mesh's space) by Extra on top of where its parent puts it.
	const auto Turn = [&](int32 B, const FQuat& Extra)
	{
		if (B == INDEX_NONE)
		{
			return;
		}
		const int32 Parent = Ref.GetParentIndex(B);
		const FQuat ParentQ = Parent >= 0 ? OutCS[Parent].GetRotation() : FQuat::Identity;
		const FQuat Q0 = ParentQ * OutLocal[B].GetRotation();
		OutLocal[B].SetRotation((ParentQ.Inverse() * (Extra * Q0)).GetNormalized());
		Compose();
	};
	// A bone turned so its child lies along Want (the least turn).
	const auto Aim = [&](int32 B, int32 C, const FVector& Want)
	{
		if (B == INDEX_NONE || C == INDEX_NONE || Want.IsNearlyZero())
		{
			return;
		}
		const FVector Now = (OutCS[C].GetLocation() - OutCS[B].GetLocation()).GetSafeNormal();
		if (Now.IsNearlyZero())
		{
			return;
		}
		Turn(B, FQuat::FindBetweenNormals(Now, Want.GetSafeNormal()));
	};
	// The body's left, from its own hips (the mesh's axes are not trusted for the side).
	FVector X = FVector::XAxisVector;
	if (const int32 HipL = Find(TEXT("thigh_l")), HipR = Find(TEXT("thigh_r")); HipL != INDEX_NONE && HipR != INDEX_NONE)
	{
		const FVector Across = OutCS[HipL].GetLocation() - OutCS[HipR].GetLocation();
		X = FVector(Across.X, 0.0, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
	}
	const FVector Y = FVector::YAxisVector;   // its front: away from the carrier
	const FVector Z = FVector::ZAxisVector;   // its head
	const FVector DownN = Down.GetSafeNormal(UE_SMALL_NUMBER, -Z);
	const FVector SwayN = Sway.GetSafeNormal(UE_SMALL_NUMBER, DownN);
	// Out behind, level (square to gravity): away from the carrier and toward the feet, so it holds when the carrier leans
	// far over and the carried body lies flat, face up (its front then points up, and out is toward its feet).
	const FVector OutBehind = (Y - Z) * 0.7071;
	const FVector Away = (OutBehind - DownN * FVector::DotProduct(OutBehind, DownN)).GetSafeNormal(UE_SMALL_NUMBER, Y);

	// The head: lolling a little back and to the side, and swaying a share of the hanging parts' swing.
	{
		const float Back = FMath::DegreesToRadians(BodyCarryHeadBack);
		const float Roll = FMath::DegreesToRadians(BodyCarryHeadRoll);
		const FQuat Tip = FQuat::FindBetweenNormals(Z, (Z * FMath::Cos(Back) - Y * FMath::Sin(Back)).GetSafeNormal());
		const FQuat Lean = FQuat::FindBetweenNormals(Z, (Z * FMath::Cos(Roll) + X * FMath::Sin(Roll)).GetSafeNormal());
		const FQuat Swing = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(DownN, SwayN), 0.4f);
		Turn(Find(TEXT("neck_01")), Swing * Lean * Tip);
	}

	// The legs hang out behind, away from the carrier's legs: thighs out from the hips, shins hanging with gravity.
	const TCHAR* const ThighName[2] = {TEXT("thigh_l"), TEXT("thigh_r")};
	const TCHAR* const CalfName[2] = {TEXT("calf_l"), TEXT("calf_r")};
	const TCHAR* const FootName[2] = {TEXT("foot_l"), TEXT("foot_r")};
	const TCHAR* const BallName[2] = {TEXT("ball_l"), TEXT("ball_r")};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Out1 = Side == 0 ? 1.0f : -1.0f;
		const int32 Thigh = Find(ThighName[Side]);
		const int32 Calf = Find(CalfName[Side]);
		const int32 Foot = Find(FootName[Side]);
		const int32 Ball = Find(BallName[Side]);
		const float Hip = FMath::DegreesToRadians(BodyCarryHipBend);
		// Measured from gravity, not the torso: they hang down and out behind, swaying a little; however far the carrier
		// leans, they drop toward the ground, kept off the carrier's back (and seat) by Clear.
		FVector ThighDir = ((Away * FMath::Sin(Hip) + DownN * FMath::Cos(Hip) + X * (Out1 * BodyCarryLegsApart)).GetSafeNormal() + (SwayN - DownN) * 0.3).GetSafeNormal();
		const FVector HipAt = Thigh != INDEX_NONE ? OutCS[Thigh].GetLocation() : FVector::ZeroVector;
		const double ThighLen = (Thigh != INDEX_NONE && Calf != INDEX_NONE) ? FVector::Dist(OutCS[Calf].GetLocation(), HipAt) : 0.0;
		const double ShinLen = (Calf != INDEX_NONE && Foot != INDEX_NONE) ? FVector::Dist(OutCS[Foot].GetLocation(), OutCS[Calf].GetLocation()) : 0.0;
		const auto KeepClear = [Clear](const FVector& From, const FVector& Dir, double Len, float Room) -> FVector
		{
			if (!Clear || Len <= 0.0)
			{
				return Dir;
			}
			FVector End = From + Dir * Len;
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (const FPlane& Wall : Clear->Walls)
				{
					const double D = Wall.PlaneDot(End);
					if (D < Room)
					{
						End += FVector(Wall) * (Room - D);
					}
				}
				// Out of the carrier's limbs: the bone's end and middle both kept outside each ball.
				for (const FSphere& Ball : Clear->Balls)
				{
					for (const double Share : {1.0, 0.5})
					{
						const FVector At = From + (End - From) * Share;
						const FVector Off = At - Ball.Center;
						const double Dist = Off.Size();
						const double Need = Ball.W + Room * 0.5;
						if (Dist < Need)
						{
							End += Off.GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0)) * ((Need - Dist) / Share);
						}
					}
				}
				End = From + (End - From).GetSafeNormal(UE_SMALL_NUMBER, Dir) * Len;  // the bone keeps its length
			}
			return (End - From).GetSafeNormal(UE_SMALL_NUMBER, Dir);
		};
		ThighDir = KeepClear(HipAt, ThighDir, ThighLen, BodyCarryKneeClear);
		Aim(Thigh, Calf, ThighDir);
		// The back of the knee: the body's back, square to the thigh (a knee folds the shin that way); the shin hangs with
		// gravity within a living knee's range, its foot kept off the carrier too.
		const FVector Behind = (-Y + ThighDir * FVector::DotProduct(Y, ThighDir)).GetSafeNormal(UE_SMALL_NUMBER, -Z);
		const FVector ShinWant = (SwayN + Away * BodyCarryShinOut).GetSafeNormal();
		float Knee = static_cast<float>(FMath::Atan2(FVector::DotProduct(ShinWant, Behind), FVector::DotProduct(ShinWant, ThighDir)));
		Knee = FMath::Clamp(Knee, FMath::DegreesToRadians(BodyCarryKneeMin), FMath::DegreesToRadians(BodyCarryKneeMax));
		FVector Shin = (ThighDir * FMath::Cos(Knee) + Behind * FMath::Sin(Knee) + X * (Out1 * 0.03)).GetSafeNormal();
		const FVector KneeAt = HipAt + ThighDir * ThighLen;
		Shin = KeepClear(KneeAt, Shin, ShinLen, BodyCarryFootClear);
		Aim(Calf, Foot, Shin);
		// The foot hangs pointed, toes a little toward the way the shin hangs.
		if (Foot != INDEX_NONE && Ball != INDEX_NONE)
		{
			const FVector Toe = (OutCS[Ball].GetLocation() - OutCS[Foot].GetLocation()).GetSafeNormal();
			const float Gap = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Toe, Shin)), -1.0f, 1.0f));
			if (!Toe.IsNearlyZero() && Gap > 0.01f)
			{
				const float Share = FMath::Min(1.0f, FMath::DegreesToRadians(BodyCarryFootPoint) / Gap);
				Turn(Foot, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Toe, Shin), Share));
			}
		}
	}

	// The arms back over the carrier's shoulders: each upper arm laid over the top of a shoulder, the forearm down to the
	// wrist at the carrier's chest.
	if (Elbow && Wrist)
	{
		const TCHAR* const UpperName[2] = {TEXT("upperarm_l"), TEXT("upperarm_r")};
		const TCHAR* const LowerName[2] = {TEXT("lowerarm_l"), TEXT("lowerarm_r")};
		const TCHAR* const HandName[2] = {TEXT("hand_l"), TEXT("hand_r")};
		for (int32 Hand = 0; Hand < 2; ++Hand)
		{
			const int32 Upper = Find(UpperName[Hand]);
			const int32 Lower = Find(LowerName[Hand]);
			const int32 Palm = Find(HandName[Hand]);
			if (Upper == INDEX_NONE || Lower == INDEX_NONE || Palm == INDEX_NONE)
			{
				continue;
			}
			const FVector S = OutCS[Upper].GetLocation();
			const double A = FVector::Dist(OutCS[Lower].GetLocation(), S);
			const double B = FVector::Dist(OutCS[Palm].GetLocation(), OutCS[Lower].GetLocation());
			// Two bones: the elbow in the plane through the shoulder, the wrist and the shoulder top it rests on.
			FVector ToWrist = Wrist[Hand] - S;
			const double Reach = FMath::Clamp(ToWrist.Size(), 1.0, (A + B) * 0.999);
			ToWrist = ToWrist.GetSafeNormal();
			const double CosA = FMath::Clamp((A * A + Reach * Reach - B * B) / (2.0 * A * Reach), -1.0, 1.0);
			FVector Pole = Elbow[Hand] - S;
			Pole = (Pole - ToWrist * FVector::DotProduct(Pole, ToWrist)).GetSafeNormal(UE_SMALL_NUMBER, Z);
			const FVector ElbowAt = S + ToWrist * (A * CosA) + Pole * (A * FMath::Sqrt(FMath::Max(0.0, 1.0 - CosA * CosA)));
			Aim(Upper, Lower, ElbowAt - S);
			Aim(Lower, Palm, S + ToWrist * Reach - ElbowAt);
		}
	}
	return true;
}

bool UBodyCarrySubsystem::FitBacks(FCarry& Carry, FTransform& OutMove, float& OutSlide, bool& bOutLies)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* SeatMesh = Carry.SeatMesh.Get();
	USkeletalMeshComponent* Body = Carried ? Carried->GetBody() : nullptr;
	if (!Carrier || !Carried || !SeatMesh || !Body)
	{
		return false;
	}
	const FTransform SeatWorld = SeatMesh->GetSocketTransform(Carry.SeatBone);
	const FSeat& Seat = Carry.Seat;
	const FVector BackDir = -Seat.Front;
	TArray<FVector> Mine;
	TArray<FVector> Theirs;
	Mine.Reserve(40000);
	Theirs.Reserve(40000);
	TArray<FVector> PackPoints;
	if (BodyCarryReadBack(*Carrier, true, SeatWorld, Mine, &PackPoints) == 0 || BodyCarryReadBack(*Carried, true, SeatWorld, Theirs) == 0)
	{
		return false;
	}
	// The carrier's hips swing with each stride under its glued chest: only its back from the pelvis bone up counts.
	// (The pack's points came last: the body's are the ones before.)
	const int32 BodyPoints = Mine.Num() - PackPoints.Num();
	TArray<FVector> MineBody(Mine.GetData(), FMath::Max(0, BodyPoints));
	Mine.RemoveAllSwap([&](const FVector& P) { return FVector::DotProduct(P, Seat.Up) < Seat.PelvisHeight; });
	// The carried shoulders (raised over the carrier's) and above are left to the arms' own placing.
	const int32 ArmL = Body->GetBoneIndex(TEXT("upperarm_l"));
	const int32 ArmR = Body->GetBoneIndex(TEXT("upperarm_r"));
	if (ArmL != INDEX_NONE && ArmR != INDEX_NONE)
	{
		const FVector Mid = SeatWorld.InverseTransformPosition((Body->GetBoneLocation(Body->GetBoneName(ArmL)) + Body->GetBoneLocation(Body->GetBoneName(ArmR))) * 0.5);
		const double Top = FVector::DotProduct(Mid, Seat.Up) - 3.0 / Seat.UnitCm;
		Theirs.RemoveAllSwap([&](const FVector& P) { return FVector::DotProduct(P, Seat.Up) > Top; });
	}
	if (Mine.Num() < 200 || Theirs.Num() < 200)
	{
		return false;
	}
	// In the carrier's own frame (cm up its spine, to its right, out behind it), the plain rule finds the move.
	const double Unit = Seat.UnitCm;
	const auto PointOf = [&](const FVector& P)
	{
		return colony::carrypose::BackPoint{static_cast<float>(FVector::DotProduct(P, Seat.Up) * Unit), static_cast<float>(FVector::DotProduct(P, Seat.Right) * Unit),
			static_cast<float>(FVector::DotProduct(P, BackDir) * Unit)};
	};
	const auto Fill = [&](const TArray<FVector>& From, std::vector<colony::carrypose::BackPoint>& To)
	{
		To.reserve(static_cast<size_t>(From.Num()));
		for (const FVector& P : From)
		{
			To.push_back(PointOf(P));
		}
	};
	const auto Joint = [&](FName Bone)
	{
		const FName Name = Body->GetBoneIndex(Bone) != INDEX_NONE ? Bone : BodyCarryChest;
		return SeatWorld.InverseTransformPosition(Body->GetBoneLocation(Name));
	};
	// The carried body's chest is the pivot for a small tip about the carrier's side axis, so both backs lie flat together.
	const FVector Pivot = Joint(BodyCarryChest);
	colony::carrypose::BackFitInput In;
	Fill(Mine, In.carrier);
	Fill(Theirs, In.carried);
	if (PackPoints.Num() > 0)
	{
		PackPoints.RemoveAllSwap([&](const FVector& P) { return FVector::DotProduct(P, Seat.Up) < Seat.PelvisHeight; });
		Fill(PackPoints, In.pack);
		Fill(MineBody, In.body);
	}
	In.chest = PointOf(Pivot);
	// Both heads as they are drawn: a body tipped over a pack must not lay its head on the carrier's.
	const USkeletalMeshComponent* CarrierMesh = HoldDraw::VisibleMesh(*Carrier);
	const USkeletalMeshComponent* CarriedMesh = HoldDraw::VisibleMesh(*Carried);
	const FName HeadBone(TEXT("head"));
	if (CarrierMesh && CarriedMesh && CarrierMesh->GetBoneIndex(BodyCarryNeck) != INDEX_NONE && CarrierMesh->GetBoneIndex(HeadBone) != INDEX_NONE &&
		CarriedMesh->GetBoneIndex(BodyCarryNeck) != INDEX_NONE && CarriedMesh->GetBoneIndex(HeadBone) != INDEX_NONE)
	{
		const auto Spot = [&](const USkeletalMeshComponent& Mesh, FName Bone) { return PointOf(SeatWorld.InverseTransformPosition(Mesh.GetSocketLocation(Bone))); };
		In.head[0] = Spot(*CarrierMesh, BodyCarryNeck);
		In.head[1] = Spot(*CarrierMesh, HeadBone);
		In.carriedHead[0] = Spot(*CarriedMesh, BodyCarryNeck);
		In.carriedHead[1] = Spot(*CarriedMesh, HeadBone);
		In.headApart = BodyCarryHeadRadius * (Carrier->GetBodyScale() + Carried->GetBodyScale()) + (In.pack.empty() ? BodyCarryHeadRoom : BodyCarryHeadRoomPack);
	}
	In.slide = Carry.Slide;
	const colony::carrypose::BackFit Fit = colony::carrypose::fitBacks(In);
	if (!Fit.ok)
	{
		return false;
	}
	const FQuat Q(Seat.Right, FMath::DegreesToRadians(static_cast<double>(Fit.tilt)));
	OutMove = FTransform(Q, Pivot - Q.RotateVector(Pivot) + BackDir * (Fit.push / Unit) + Seat.Up * (Fit.slide / Unit));
	bOutLies = Fit.lies;
	Carry.PushNow = Fit.pushNow;
	OutSlide = Carry.Slide + Fit.slide;
	// For the test: how the backs sit as they are drawn now (before this move): the deepest overlap (below 0: apart) and
	// the mean gap down the middle.
	Carry.Stats.bMeasured = true;
	Carry.Stats.Overlap = Fit.pressNow;
	Carry.Stats.Deepest = Fit.deepestNow;
	++Carry.Stats.Measures;
	Carry.Stats.MeanGap = Fit.gapNow;
	Carry.Stats.Cells = Fit.cells;
	UE_LOG(LogTemp, Display, TEXT("BodyCarry fit %d: drawn press %.1f cm (95%%), deepest %.1f cm, mean gap %.1f cm; fitted gap %.1f cm over %d cells (tilt %.0f, up %.1f)%s, heads lack %.1f cm, pack %.1f cm; deepest at %.0f up, %.0f right, on the %s"),
		Carry.Fits, Fit.pressNow, Fit.deepestNow, Fit.gapNow, Fit.gap, Fit.cells, Fit.tilt, OutSlide,
		Carry.bFitDone ? TEXT(" held") : (Fit.lies ? TEXT(" lies well") : TEXT(" moves")), Fit.headShortNow, Carry.PackDepth * Seat.UnitCm,
		Fit.deepUp, Fit.deepRight, Fit.deepOnPack ? TEXT("pack") : TEXT("body"));
	// The shapes themselves, a few times a carry: once it lies still, and again where it is drawn much worse than it could lie.
	const bool bFirstHeld = Carry.bFitDone && Carry.BacksWritten == 0;
	if (bFirstHeld || (Carry.bFitDone && Carry.BacksWritten < BodyCarryBacksWritten && (Fit.gapNow - Fit.gap > 2.0f || Fit.deepestNow > 4.0f)))
	{
		++Carry.BacksWritten;
		for (const std::string& Line : colony::carrypose::backsText(In))
		{
			UE_LOG(LogTemp, Display, TEXT("BodyCarry backs %d, %s"), Carry.Fits, UTF8_TO_TCHAR(Line.c_str()));
		}
	}
	return true;
}

bool UBodyCarrySubsystem::Begin(FCarry& Carry)
{
	ASimPawnActor* Carried = Carry.Carried.Get();
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	const FBodyInstance* Chest = Ragdoll ? Ragdoll->GetBodyInstance(BodyCarryChest) : nullptr;
	if (!Carrier || !Ragdoll || !Carried->IsRagdoll() || !Chest || !Chest->IsValidBodyInstance())
	{
		return false;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("BodyCarryRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	// Nothing moves at once: the joint takes the chest where it lies, and its point then travels up onto the back.
	Carry.Start = Chest->GetUnrealWorldTransform();
	Carry.Start.SetScale3D(FVector::OneVector);
	Carried->ResetRagdollFloor(false);
	Carried->SetRagdollCarried(true);
	Ragdoll->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	USphereComponent* Anchor = BodyCarryPoint(*Holder, Carry.Start);
	UPhysicsConstraintComponent* Joint = NewObject<UPhysicsConstraintComponent>(Holder);
	Joint->SetMobility(EComponentMobility::Movable);
	Joint->RegisterComponent();
	Joint->SetWorldTransform(Carry.Start);
	Joint->SetDisableCollision(true);
	Joint->SetLinearXLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	Joint->SetLinearYLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	Joint->SetLinearZLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Locked, 0.0f);
	Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Locked, 0.0f);
	Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Locked, 0.0f);
	for (FBodyInstance* Body : Ragdoll->Bodies)
	{
		if (Body && Body->IsValidBodyInstance())
		{
			Carry.Damping.Add(FVector2f(Body->LinearDamping, Body->AngularDamping));
			Body->LinearDamping = BodyCarryLinearDamping;
			Body->AngularDamping = BodyCarryAngularDamping;
			Body->UpdateDampingProperties();
		}
		else
		{
			Carry.Damping.Add(FVector2f(-1.0f, -1.0f));
		}
	}
	Joint->SetConstrainedComponents(Anchor, NAME_None, Ragdoll, BodyCarryChest);

	Carry.Anchor = Anchor;
	Carry.Joint = Joint;
	Carry.Lift = 0.0f;
	Carry.Lay = 0.0f;
	Carry.bLaying = false;
	Carry.bPrevWant = false;
	Carry.bGhost = false;
	Carry.bGlued = false;
	Ragdoll->WakeAllRigidBodies();
	++PickUps;
	return true;
}

bool UBodyCarrySubsystem::Glue(FCarry& Carry)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	USkeletalMeshComponent* SeatMesh = nullptr;
	FName SeatBone;
	FSeat Seat;
	if (!Carrier || !Ragdoll || !MakeSeat(*Carrier, SeatMesh, SeatBone, Seat))
	{
		return false;
	}
	FPoseSnapshot Lifted;
	Ragdoll->SnapshotPose(Lifted);
	if (!Lifted.bIsValid || Lifted.LocalTransforms.Num() != Ragdoll->GetNumBones())
	{
		return false;
	}
	Carry.SeatMesh = SeatMesh;
	Carry.SeatBone = SeatBone;
	Carry.Seat = Seat;
	const FTransform SeatWorld = SeatMesh->GetSocketTransform(SeatBone);
	Carry.PackDepth = PackDepth(*Carrier, SeatWorld, Seat, Carry.PackKey);
	TArray<FTransform> Local;
	TArray<FTransform> CS;
	if (!MakePose(*Carried, Lifted.LocalTransforms, nullptr, nullptr, -FVector::UpVector, -FVector::UpVector, Local, CS))
	{
		return false;
	}
	Carry.RelTarget = GuessRel(Carry, *Carried, SeatWorld, CS);
	if (!Carried->GlueRagdoll(SeatMesh, SeatBone))
	{
		return false;
	}
	// From exactly where and how it lies at the top of the lift.
	Carry.PoseFrom = MoveTemp(Lifted.LocalTransforms);
	Carry.RelStart = Ragdoll->GetRelativeTransform();
	Carry.Rel = Carry.RelStart;
	Carry.GlueBlend = 0.0f;
	Carry.Fits = 0;
	Carry.LiesInRow = 0;
	Carry.HeldOut = 0.0f;
	Carry.FitClock = 0.25f;
	Carry.Slide = 0.0f;
	Carry.bFitDone = false;
	Carry.BacksWritten = 0;
	Carry.bSway = false;
	Carry.SeatFrames = 0;
	Carry.bGlued = true;
	Carry.bGhost = false;
	Carry.Stats = FGlueStats();
	Carry.Stats.bGlued = true;
	return true;
}

void UBodyCarrySubsystem::Unglue(FCarry& Carry)
{
	if (!Carry.bGlued)
	{
		return;
	}
	Carry.bGlued = false;
	Carry.Stats.bGlued = false;
	if (ASimPawnActor* Carried = Carry.Carried.Get())
	{
		Carried->UnglueRagdoll();
		if (USkeletalMeshComponent* Ragdoll = Carried->GetBody())
		{
			// It goes limp from where it was drawn: the anchor (and its locked joint) on its chest right there.
			if (USphereComponent* Anchor = Carry.Anchor.Get(); Anchor && Ragdoll->GetBoneIndex(BodyCarryChest) != INDEX_NONE)
			{
				FTransform Chest = Ragdoll->GetSocketTransform(BodyCarryChest);
				Chest.SetScale3D(FVector::OneVector);
				Anchor->SetWorldTransform(Chest, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}
	SetHands(Carry, 0.0f);
	SetArmsAside(Carry, 0.0f);
	Carry.bPrevWant = false;
}

void UBodyCarrySubsystem::SetHands(FCarry& Carry, float Alpha)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* SeatMesh = Carry.SeatMesh.Get();
	const bool bHold = GBodyCarryHoldWrists.GetValueOnGameThread() != 0;
	const bool bOn = Alpha > 0.0f && SeatMesh && Carry.bGlued && bHold;
	const FTransform SeatWorld = SeatMesh ? SeatMesh->GetSocketTransform(Carry.SeatBone) : FTransform::Identity;
	// The carrier's hands close over the carried wrists at its chest.
	if (USkeletalMeshComponent* Mesh = Carrier ? HoldDraw::VisibleMesh(*Carrier) : nullptr)
	{
		if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()))
		{
			if (bOn)
			{
				const FTransform MeshWorld = Mesh->GetComponentTransform();
				const float Unit = Carry.Seat.UnitCm;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const FVector Hand = SeatWorld.TransformPosition(WristOf(Carry, Side) + Carry.Seat.Front * (3.0f / Unit));
					// The elbow out to its side and down by gravity (not down its spine: leaning far over, that put the
					// elbows back by its hips, into the carried thighs).
					const FVector OutSide = SeatWorld.TransformVectorNoScale(Side == 0 ? -Carry.Seat.Right : Carry.Seat.Right).GetSafeNormal();
					const float CarrierSize = Carrier->GetBodyScale();
					const FVector Elbow = Hand + (OutSide * 16.0f - FVector::UpVector * 22.0f) * CarrierSize;
					// Held on its spine bone as this frame's pose puts it (not the mesh: a sprint's spine moves a long way
					// from one frame's pose to the next, and the hands let go).
					FMakeHumanHandGoal Goal;
					Goal.Alpha = Alpha;
					Goal.bElbowPoint = true;
					Goal.ElbowPoint = MeshWorld.InverseTransformPosition(Elbow);
					if (Mesh->GetBoneIndex(Carry.SeatBone) != INDEX_NONE)
					{
						FTransform BoneCS = Mesh->GetSocketTransform(Carry.SeatBone, RTS_Component);
						BoneCS.SetScale3D(FVector::OneVector);
						Goal.Space = EMakeHumanGoalSpace::AnchorFull;
						Goal.Anchor = Carry.SeatBone;
						Goal.Target = FTransform(BoneCS.InverseTransformPosition(MeshWorld.InverseTransformPosition(Hand)));
					}
					else
					{
						Goal.Target = FTransform(MeshWorld.InverseTransformPosition(Hand));
					}
					Anim->SetHandGoal(Side == 1, Goal);
				}
				Carry.bHands = true;
			}
			else if (Carry.bHands)
			{
				Anim->SetRightHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
				Anim->SetLeftHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
			}
		}
	}
	// The carried (MakeHuman) arms go where the pose put the mannequin's: wrists in the carrier's hands, elbows over its
	// shoulders (the retarget alone leaves a longer arm's elbow short of the top).
	if (USkeletalMeshComponent* Mesh = Carried ? Carried->GetMakeHumanMesh() : nullptr)
	{
		if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()))
		{
			if (bOn)
			{
				FVector ElbowAt[2];
				FVector WristAt[2];
				int32 Side[2] = {0, 1};
				ArmTargets(Carry, Carry.Rel, ElbowAt, WristAt, Side);
				const FTransform MeshWorld = Mesh->GetComponentTransform();
				const float Unit = Carry.Seat.UnitCm;
				for (int32 Hand = 0; Hand < 2; ++Hand)
				{
					const FVector Wrist = SeatWorld.TransformPosition(WristOf(Carry, Side[Hand]));
					const FVector Elbow = SeatWorld.TransformPosition(Carry.Seat.ShoulderTop[Side[Hand]] + Carry.Seat.Up * (6.0f / Unit));
					if (Hand == 1)
					{
						Anim->SetRightHandReach(Alpha, MeshWorld.InverseTransformPosition(Wrist), MeshWorld.InverseTransformPosition(Elbow));
					}
					else
					{
						Anim->SetLeftHandReach(Alpha, MeshWorld.InverseTransformPosition(Wrist), MeshWorld.InverseTransformPosition(Elbow));
					}
				}
			}
			else
			{
				Anim->SetRightHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
				Anim->SetLeftHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
			}
		}
	}
}

void UBodyCarrySubsystem::SetArmsAside(FCarry& Carry, float Alpha)
{
	const ASimPawnActor* Carrier = Carry.Carrier.Get();
	const ASimPawnActor* Carried = Carry.Carried.Get();
	const USkeletalMeshComponent* Mesh = Carrier ? HoldDraw::VisibleMesh(*Carrier) : nullptr;
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	const USkeletalMeshComponent* Seen = Carried ? HoldDraw::VisibleMesh(*Carried) : nullptr;
	TArray<FMakeHumanArmBar> Bars;
	if (Alpha > 0.0f && Carry.bGlued && Seen && Carry.SeatMesh.Get() == Mesh && GBodyCarryHoldWrists.GetValueOnGameThread() == 0)
	{
		// The hanging legs as they are drawn, held in the seat bone's space: they ride on that bone, so there they are this
		// frame's however fast the carrier moves.
		const FTransform SeatWorld = Mesh->GetSocketTransform(Carry.SeatBone);
		const float Theirs = Carried->GetBodyScale();
		const float Arm = BodyCarryArmRadius * Carrier->GetBodyScale() + BodyCarryArmRoom;
		const struct
		{
			FName From;
			FName To;
			float Radius;
		} Legs[] = {{TEXT("thigh_l"), TEXT("calf_l"), BodyCarryThighRadius}, {TEXT("calf_l"), TEXT("foot_l"), BodyCarryShinRadius},
			{TEXT("thigh_r"), TEXT("calf_r"), BodyCarryThighRadius}, {TEXT("calf_r"), TEXT("foot_r"), BodyCarryShinRadius}};
		for (const auto& Leg : Legs)
		{
			if (Seen->GetBoneIndex(Leg.From) == INDEX_NONE || Seen->GetBoneIndex(Leg.To) == INDEX_NONE)
			{
				continue;
			}
			FMakeHumanArmBar& Bar = Bars.AddDefaulted_GetRef();
			Bar.A = SeatWorld.InverseTransformPosition(Seen->GetSocketLocation(Leg.From));
			Bar.B = SeatWorld.InverseTransformPosition(Seen->GetSocketLocation(Leg.To));
			Bar.Room = (Leg.Radius * Theirs + Arm) / Carry.Seat.UnitCm;
		}
	}
	Anim->SetArmsAside(Bars.Num() > 0 ? Alpha : 0.0f, Carry.Seat.Front, Bars);
}

void UBodyCarrySubsystem::HoldGlued(FCarry& Carry, float DeltaTime, float RealDelta)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* SeatMesh = Carry.SeatMesh.Get();
	USkeletalMeshComponent* Body = Carried ? Carried->GetBody() : nullptr;
	if (!Carrier || !Carried || !SeatMesh || !Body || !Carried->IsRagdollGlued())
	{
		return;
	}
	const FTransform SeatWorld = SeatMesh->GetSocketTransform(Carry.SeatBone);

	// A pack put on or taken off: a new first place, measured again shortly.
	uint64 Key = 0;
	const float Depth = PackDepth(*Carrier, SeatWorld, Carry.Seat, Key);
	if (Key != Carry.PackKey)
	{
		Carry.PackKey = Key;
		Carry.PackDepth = Depth;
		TArray<FTransform> RestLocal;
		TArray<FTransform> RestCS;
		if (MakePose(*Carried, Carry.PoseFrom, nullptr, nullptr, -FVector::UpVector, -FVector::UpVector, RestLocal, RestCS))
		{
			Carry.RelTarget = GuessRel(Carry, *Carried, SeatWorld, RestCS);
		}
		Carry.Slide = 0.0f;
		Carry.Fits = 0;
		Carry.LiesInRow = 0;
		Carry.HeldOut = 0.0f;
		Carry.bFitDone = false;
		Carry.BacksWritten = 0;
		Carry.FitClock = 0.3f;
	}

	// Its place on the bone: eased in from where the lift left it, then held (a measured fit eases in over a few frames).
	if (Carry.GlueBlend < 1.0f)
	{
		Carry.GlueBlend = FMath::Min(1.0f, Carry.GlueBlend + RealDelta / BodyCarryGlueSeconds);
		Carry.Rel = BodyCarryBlend(Carry.RelStart, Carry.RelTarget, BodyCarryEase(Carry.GlueBlend));
	}
	else
	{
		const float Ease = 1.0f - FMath::Exp(-12.0f * RealDelta);
		Carry.Rel = BodyCarryBlend(Carry.Rel, Carry.RelTarget, Ease);
	}
	const float E = BodyCarryEase(Carry.GlueBlend);
	Carried->SetGluedRelative(Carry.Rel);
	const FTransform CompWorld = Carry.Rel * SeatWorld;

	// Gravity as the hanging parts feel it: the real pull, less the carrier's speeding up (they lag a step), on a spring.
	const FVector Down = CompWorld.InverseTransformVectorNoScale(-FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
	if (RealDelta > 1.0e-4f)
	{
		const FVector At = SeatWorld.GetLocation();
		const FVector Vel = Carry.SeatFrames > 0 ? (At - Carry.PrevSeatAt) / RealDelta : FVector::ZeroVector;
		FVector Accel = Carry.SeatFrames > 1 ? (Vel - Carry.PrevSeatVel) / RealDelta : FVector::ZeroVector;
		if (Accel.Size() > 20000.0)
		{
			Accel = FVector::ZeroVector;  // a teleport, a load
		}
		Accel = Accel.GetClampedToMaxSize(BodyCarrySwayMaxAccel);
		Carry.SeatAccel = FMath::Lerp(Carry.SeatAccel, Accel, 1.0f - FMath::Exp(-10.0f * RealDelta));
		Carry.PrevSeatAt = At;
		Carry.PrevSeatVel = Vel;
		++Carry.SeatFrames;
		const FVector Felt = CompWorld.InverseTransformVectorNoScale(FVector(0.0, 0.0, -980.0) - Carry.SeatAccel * BodyCarrySwayAccelShare).GetSafeNormal(UE_SMALL_NUMBER, Down);
		if (!Carry.bSway)
		{
			Carry.SwayDown = Down;
			Carry.SwayRate = FVector::ZeroVector;
			Carry.bSway = true;
		}
		const float W = BodyCarrySwayRate;
		const float Dt = FMath::Min(RealDelta, 0.05f);
		Carry.SwayRate += (Felt - Carry.SwayDown) * (W * W * Dt) - Carry.SwayRate * (2.0f * BodyCarrySwayDamping * W * Dt);
		Carry.SwayDown = (Carry.SwayDown + Carry.SwayRate * Dt).GetSafeNormal(UE_SMALL_NUMBER, Down);
		const float Off = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Carry.SwayDown, Down)), -1.0f, 1.0f));
		const float Max = FMath::DegreesToRadians(BodyCarrySwayMaxDegrees);
		if (Off > Max)
		{
			Carry.SwayDown = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Down, Carry.SwayDown), Max / Off).RotateVector(Down);
		}
	}
	if (!Carry.bSway)
	{
		Carry.SwayDown = Down;
	}

	// The pose, eased in from the lifted one.
	FVector ElbowAt[2];
	FVector WristAt[2];
	int32 Side[2];
	ArmTargets(Carry, Carry.Rel, ElbowAt, WristAt, Side);
	TArray<FTransform> Local;
	TArray<FTransform> CS;
	// The carrier's back as a plane in the carried body's space (normal out behind it), for the hanging legs.
	const FVector BackOut = -Carry.Seat.Front;
	const FVector ClearNormal = Carry.Rel.InverseTransformVectorNoScale(BackOut).GetSafeNormal();
	if (GBodyCarryHoldWrists.GetValueOnGameThread() == 0)
	{
		// The arms hang limp (sneed 2026-12-14: the carrier's arms bent up "like chicken wings" holding the wrists at its
		// chest; they should just work normally while it hauls someone): from the carried shoulders down by gravity, a
		// little out behind the carrier's back so its own arms swing clear of them. ElbowAt is the top of the carrier's
		// shoulder in the carried body's space (ArmTargets); the solve starts at the carried shoulder itself.
		const float BodyUnit = FMath::Max(0.01f, static_cast<float>(CompWorld.GetScale3D().X));
		for (int32 Hand = 0; Hand < 2; ++Hand)
		{
			const FVector Top = ElbowAt[Hand];
			// Off the side of the carrier's back (leaning over, straight down would go into it), behind its own arms.
			const FVector Outward = Carry.Rel.InverseTransformVectorNoScale(Side[Hand] == 0 ? -Carry.Seat.Right : Carry.Seat.Right).GetSafeNormal();
			WristAt[Hand] = Top + Carry.SwayDown * (70.0f / BodyUnit) + ClearNormal * (BodyCarryArmHangBack / BodyUnit) + Outward * (BodyCarryArmHangOut / BodyUnit);
			// The elbow's bend toward the carried body's own back (its elbows point that way when the arm hangs).
			ElbowAt[Hand] = Top + Carry.SwayDown * (30.0f / BodyUnit) - ClearNormal * (8.0f / BodyUnit);
		}
	}
	FCarryClear ClearAll;
	TArray<FPlane>& ClearPlanes = ClearAll.Walls;
	ClearPlanes.Emplace(Carry.Rel.InverseTransformPosition(BackOut * (BodyCarryBackSkin / Carry.Seat.UnitCm)), ClearNormal);
	// And behind its hips (level, back from its pelvis): however far it leans, the legs never wrap round its sides to its
	// hands and thighs.
	if (const USkeletalMeshComponent* CarrierMesh = HoldDraw::VisibleMesh(*Carrier); CarrierMesh && CarrierMesh->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
	{
		const FVector Fwd = Carrier->GetActorForwardVector().GetSafeNormal2D();
		const FVector HipsBack = CarrierMesh->GetSocketLocation(TEXT("pelvis")) - Fwd * (BodyCarryHipsBehind * Carrier->GetBodyScale());
		ClearPlanes.Emplace(CompWorld.InverseTransformPosition(HipsBack), CompWorld.InverseTransformVectorNoScale(-Fwd).GetSafeNormal());
		// Its swinging limbs where they are drawn now: a heel kicked up behind on a turn, a hand at its side.
		static const TCHAR* const LimbNames[][2] = {{TEXT("calf_l"), TEXT("foot_l")}, {TEXT("calf_r"), TEXT("foot_r")}, {TEXT("foot_l"), TEXT("ball_l")},
			{TEXT("foot_r"), TEXT("ball_r")}, {TEXT("lowerarm_l"), TEXT("hand_l")}, {TEXT("lowerarm_r"), TEXT("hand_r")}};
		const float CompScale = FMath::Max(0.01f, static_cast<float>(CompWorld.GetScale3D().X));
		for (const auto& Limb : LimbNames)
		{
			if (CarrierMesh->GetBoneIndex(Limb[0]) == INDEX_NONE || CarrierMesh->GetBoneIndex(Limb[1]) == INDEX_NONE)
			{
				continue;
			}
			const FVector A = CarrierMesh->GetSocketLocation(Limb[0]);
			const FVector B = CarrierMesh->GetSocketLocation(Limb[1]);
			for (const double Along : {0.25, 0.75, 1.0})
			{
				// Balls along the limb, its thickness and a hanging limb's (cm, then into the carried body's units).
				ClearAll.Balls.Emplace(CompWorld.InverseTransformPosition(A + (B - A) * Along), BodyCarryLimbBall * Carrier->GetBodyScale() / CompScale);
			}
		}
	}
	if (!MakePose(*Carried, Carry.PoseFrom, ElbowAt, WristAt, Down, Carry.SwayDown, Local, CS, &ClearAll))
	{
		return;
	}
	if (E < 1.0f)
	{
		for (int32 B = 0; B < Local.Num() && B < Carry.PoseFrom.Num(); ++B)
		{
			FTransform Blended;
			Blended.Blend(Carry.PoseFrom[B], Local[B], E);
			Local[B] = Blended;
		}
	}
	Carried->SetGluedPose(Local);

	// The lift's joint point waits on the chest, ready for the lay.
	const int32 ChestIndex = Body->GetBoneIndex(BodyCarryChest);
	if (USphereComponent* Anchor = Carry.Anchor.Get(); Anchor && CS.IsValidIndex(ChestIndex))
	{
		FTransform Chest = CS[ChestIndex] * CompWorld;
		Chest.SetScale3D(FVector::OneVector);
		Anchor->SetWorldTransform(Chest, false, nullptr, ETeleportType::TeleportPhysics);
	}
	SetHands(Carry, E);
	SetArmsAside(Carry, E);

	// Measure the backs once it has settled, again to make sure, and every few seconds after (a pack, a carrier's change).
	if (Carry.GlueBlend >= 1.0f && RealDelta > 0.0f)
	{
		Carry.FitClock -= RealDelta;
		const bool bSettled = FVector::Dist(Carry.Rel.GetLocation(), Carry.RelTarget.GetLocation()) < 0.05 &&
							  Carry.Rel.GetRotation().AngularDistance(Carry.RelTarget.GetRotation()) < 0.002;
		FTransform Move;
		float Slide = 0.0f;
		bool bLies = false;
		if (Carry.FitClock <= 0.0f && bSettled)
		{
			const bool bFits = FitBacks(Carry, Move, Slide, bLies);
			if (bFits && Carry.bFitDone && Carry.PushNow > BodyCarryHeldTooDeep && Carry.HeldOut < BodyCarryHeldMost - 0.01f)
			{
				Carry.HeldOut += BodyCarryHeldStep;
				Carry.RelTarget = Carry.Rel * FTransform(-Carry.Seat.Front * (BodyCarryHeldStep / Carry.Seat.UnitCm));
			}
			else if (bFits && !Carry.bFitDone)
			{
				// Only while it settles (and again after a pack goes on or off): then it is glued and holds still, and the
				// later fits only measure (the carrier's stride changes its back a little; following that shifted it). Moved as
				// one piece, what is drawn next is what the fit worked out, so each fit starts nearer than the last.
				if (bLies)
				{
					++Carry.LiesInRow;
					Carry.bFitDone = Carry.Fits + 1 >= BodyCarryFitFewest && Carry.LiesInRow >= (Carry.PackDepth > 0.0f ? BodyCarryLiesInRowPack : BodyCarryLiesInRow);
				}
				else
				{
					Carry.LiesInRow = 0;
					Carry.Slide = Slide;
					Carry.RelTarget = Carry.Rel * Move;
				}
			}
			++Carry.Fits;
			Carry.bFitDone = Carry.bFitDone || Carry.Fits >= BodyCarryFitSettle;
			Carry.FitClock = Carry.bFitDone ? 1.0f : BodyCarryFitSeconds;
		}
	}
	Carry.Stats.PackDepth = Carry.PackDepth * Carry.Seat.UnitCm;
	Carry.Stats.bSettled = Carry.bFitDone && FVector::Dist(Carry.Rel.GetLocation(), Carry.RelTarget.GetLocation()) < 0.01 &&
						   Carry.Rel.GetRotation().AngularDistance(Carry.RelTarget.GetRotation()) < 0.0005;
	if (ChestIndex != INDEX_NONE)
	{
		const FTransform ChestInSeat = Body->GetSocketTransform(BodyCarryChest).GetRelativeTransform(SeatWorld);
		Carry.Stats.ChestInSeat = ChestInSeat.GetLocation() * Carry.Seat.UnitCm;
		Carry.Stats.TurnInSeat = ChestInSeat.Rotator();
	}
}

void UBodyCarrySubsystem::Calm(FCarry& Carry, const FTransform& Want, float RealDelta, float Rate)
{
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	if (!Ragdoll || RealDelta <= 1.0e-4f)
	{
		Carry.PrevWant = Want;
		Carry.bPrevWant = true;
		return;
	}
	FVector AnchorV = FVector::ZeroVector;
	FVector AnchorW = FVector::ZeroVector;
	if (Carry.bPrevWant)
	{
		AnchorV = (Want.GetLocation() - Carry.PrevWant.GetLocation()) / RealDelta;
		FQuat Turn = Want.GetRotation() * Carry.PrevWant.GetRotation().Inverse();
		if (Turn.W < 0.0)
		{
			Turn = Turn * -1.0;
		}
		FVector Axis;
		double Angle = 0.0;
		Turn.ToAxisAndAngle(Axis, Angle);
		AnchorW = Axis * (Angle / RealDelta);
		if (AnchorV.Size() > 3000.0f || AnchorW.Size() > 20.0f)
		{
			AnchorV = FVector::ZeroVector;
			AnchorW = FVector::ZeroVector;
		}
	}
	Carry.PrevWant = Want;
	Carry.bPrevWant = true;
	const float Keep = FMath::Exp(-Rate * RealDelta);
	const FVector Pivot = Want.GetLocation();
	for (FBodyInstance* Body : Ragdoll->Bodies)
	{
		if (!Body || !Body->IsValidBodyInstance() || !Body->IsInstanceSimulatingPhysics())
		{
			continue;
		}
		const FVector At = Body->GetUnrealWorldTransform().GetLocation();
		const FVector Frame = AnchorV + FVector::CrossProduct(AnchorW, At - Pivot);
		const FVector V = Body->GetUnrealWorldVelocity();
		const FVector W = Body->GetUnrealWorldAngularVelocityInRadians();
		Body->SetLinearVelocity(Frame + (V - Frame) * Keep, false);
		Body->SetAngularVelocityInRadians(AnchorW + (W - AnchorW) * Keep, false);
	}
}

void UBodyCarrySubsystem::SetGhost(FCarry& Carry, bool bGhost)
{
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	if (!Ragdoll || Carry.bGhost == bGhost || Carry.bGlued)
	{
		return;
	}
	Carry.bGhost = bGhost;
	if (bGhost)
	{
		const ECollisionChannel Own = Ragdoll->GetCollisionObjectType();
		Ragdoll->SetCollisionResponseToAllChannels(ECR_Ignore);
		Ragdoll->SetCollisionResponseToChannel(Own, ECR_Block);
	}
	else
	{
		Ragdoll->SetCollisionProfileName(TEXT("Ragdoll"));
		Ragdoll->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
}

void UBodyCarrySubsystem::Hold(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime, float RealDelta)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USphereComponent* Anchor = Carry.Anchor.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Carrier || !Anchor || !Ragdoll || !Bridge)
	{
		return;
	}
	if (Carry.bArms)
	{
		HoldInArms(Carry, CarrierView, DeltaTime, RealDelta);
		return;
	}
	const float Scale = Carrier->GetBodyScale();
	const float Follow = FMath::Clamp(DeltaTime * BodyCarryFollowRate, 0.0f, 1.0f);

	// How far up (or back down) the body is: the sim's share, smoothed; a carry with no timing of its own gets up by itself.
	switch (CarrierView.carryPhase)
	{
	case 0:
		Carry.Lift = FMath::Min(1.0f, Carry.Lift + DeltaTime / BodyCarryOwnLiftSeconds);
		break;
	case 1:
		Carry.Lift = FMath::Lerp(Carry.Lift, FMath::Clamp(CarrierView.carryShare, 0.0f, 1.0f), Follow);
		break;
	case 2:
		Carry.Lift = FMath::Lerp(Carry.Lift, 1.0f, Follow);
		break;
	default:
		if (!Carry.bLaying)
		{
			// Off the back: limp again from the pose it was drawn in, the joint on its chest taking it down.
			Unglue(Carry);
			Carry.bLaying = true;
			Carry.LayFrom = Anchor->GetComponentTransform();
			Carry.Lay = 0.0f;
		}
		Carry.Lay = FMath::Lerp(Carry.Lay, FMath::Clamp(CarrierView.carryShare, 0.0f, 1.0f), Follow);
		break;
	}

	if (!Carry.bLaying && (Carry.bGlued || (Carry.Lift > 0.97f && Glue(Carry))))
	{
		HoldGlued(Carry, DeltaTime, RealDelta);
		return;
	}

	FTransform Want;
	if (!Carry.bLaying)
	{
		// Up toward where it will be glued: the chest's place and turn on the back as it would sit now.
		FTransform Back = Carry.Start;
		USkeletalMeshComponent* SeatMesh = nullptr;
		FName SeatBone;
		FSeat Seat;
		TArray<FTransform> Local;
		TArray<FTransform> CS;
		const int32 ChestIndex = Ragdoll->GetBoneIndex(BodyCarryChest);
		if (MakeSeat(*Carrier, SeatMesh, SeatBone, Seat) && MakePose(*Carried, TArray<FTransform>(), nullptr, nullptr, -FVector::UpVector, -FVector::UpVector, Local, CS) &&
			CS.IsValidIndex(ChestIndex))
		{
			Carry.Seat = Seat;
			const FTransform SeatWorld = SeatMesh->GetSocketTransform(SeatBone);
			uint64 Key = 0;
			Carry.PackDepth = PackDepth(*Carrier, SeatWorld, Seat, Key);
			Back = CS[ChestIndex] * GuessRel(Carry, *Carried, SeatWorld, CS) * SeatWorld;
			Back.SetScale3D(FVector::OneVector);
		}
		const float E = BodyCarryEase(Carry.Lift);
		Want = FTransform(FQuat::Slerp(Carry.Start.GetRotation(), Back.GetRotation(), E),
			BodyCarryArc(Carry.Start.GetLocation(), Back.GetLocation(), E, BodyCarryLiftRise * Scale));
	}
	else
	{
		// Down onto its back: behind the carrier on the ground, or onto the bed the sim lays it in, head away from the carrier.
		const FVector Forward = Carrier->GetActorForwardVector();
		FVector To;
		if (CarrierView.carryToBed)
		{
			To = Bridge->SimToWorld(CarrierView.carryToX, CarrierView.carryToY, CarrierView.level) + FVector::UpVector * BodyCarryLayBedUp;
		}
		else
		{
			const FVector Feet = Carrier->GetActorLocation();
			To = Feet - Forward.GetSafeNormal2D() * (BodyCarryLayBehind * Scale);
			To.Z = Bridge->SimToWorld(CarrierView.x, CarrierView.y, CarrierView.level).Z + BodyCarryLayGroundUp;
		}
		FVector Away = (To - Carrier->GetActorLocation()).GetSafeNormal2D();
		if (Away.IsNearlyZero())
		{
			Away = -Forward.GetSafeNormal2D();
		}
		const FQuat Lying = ChestRotation(*Carried, FVector::UpVector, Away);
		const float E = BodyCarryEase(Carry.Lay);
		Want = FTransform(FQuat::Slerp(Carry.LayFrom.GetRotation(), Lying, E),
			BodyCarryArc(Carry.LayFrom.GetLocation(), To, E, BodyCarryLayRise * Scale));
	}

	// A carrier that jumped (a teleport, a load) takes the body with it at once; otherwise the joint pulls it along.
	const FBodyInstance* Chest = Ragdoll->GetBodyInstance(BodyCarryChest);
	if (!Carry.bLaying && Carry.Lift > 0.9f && Chest && FVector::Dist(Chest->GetUnrealWorldTransform().GetLocation(), Want.GetLocation()) > BodyCarrySnap)
	{
		Anchor->SetWorldTransform(Want, false, nullptr, ETeleportType::TeleportPhysics);
		BodyCarryTeleport(*Ragdoll, Want);
		Carry.bPrevWant = false;
	}
	else
	{
		Anchor->SetWorldTransform(Want);
	}
	// Lifting, it passes through the carrier; laying, it meets the ground and the bed again.
	SetGhost(Carry, !Carry.bLaying && Carry.Lift > 0.5f);
	Calm(Carry, Want, RealDelta, BodyCarryCalmLift);
}

void UBodyCarrySubsystem::End(FCarry& Carry)
{
	if (Carry.bArms)
	{
		LetGoHands(Carry);
	}
	Unglue(Carry);
	if (UPhysicsConstraintComponent* Joint = Carry.Joint.Get())
	{
		Joint->BreakConstraint();
		Joint->DestroyComponent();
	}
	if (USphereComponent* Anchor = Carry.Anchor.Get())
	{
		Anchor->DestroyComponent();
	}
	if (ASimPawnActor* Carried = Carry.Carried.Get())
	{
		Carried->SetRagdollCarried(false);
		if (USkeletalMeshComponent* Ragdoll = Carried->GetBody(); Ragdoll && Carried->IsRagdoll())
		{
			Ragdoll->SetCollisionProfileName(TEXT("Ragdoll"));
			for (int32 I = 0; I < Ragdoll->Bodies.Num() && I < Carry.Damping.Num(); ++I)
			{
				FBodyInstance* Body = Ragdoll->Bodies[I];
				if (Body && Body->IsValidBodyInstance() && Carry.Damping[I].X >= 0.0f)
				{
					Body->LinearDamping = Carry.Damping[I].X;
					Body->AngularDamping = Carry.Damping[I].Y;
					Body->UpdateDampingProperties();
				}
			}
			// It settles where it was laid: the floor under it there now.
			Carried->ResetRagdollFloor(true);
			Ragdoll->WakeAllRigidBodies();
		}
	}
	if (Carry.bHands)
	{
		Carry.bGlued = false;
		SetHands(Carry, 0.0f);
	}
	Carry = FCarry{};
}

void UBodyCarrySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	TSet<uint32> Seen;
	if (Bridge && Pawns && Bridge->GetSim() && GBodyCarry.GetValueOnGameThread() != 0)
	{
		const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
		// Paused, the shown lift and lay hold still too.
		const float GameDelta = DeltaTime * static_cast<float>(FMath::Max(0, Bridge->GetSpeed()));
		for (const colony::ThingView& View : Snapshot.things)
		{
			// On somebody's back, or in the arms of one that flies off with them.
			const bool bFlown = View.carriedBy == colony::kNoEntity && View.heldBy != colony::kNoEntity && !View.mindHeld;
			const colony::Entity By = bFlown ? View.heldBy : View.carriedBy;
			if (By == colony::kNoEntity)
			{
				continue;
			}
			const colony::ThingView* CarrierView = Snapshot.find(By);
			if (bFlown && (!CarrierView || !CarrierView->flying.arms || CarrierView->flying.prey != View.id))
			{
				continue;
			}
			ASimPawnActor* Carried = Pawns->FindPawn(View.id);
			ASimPawnActor* Carrier = Pawns->FindPawn(By);
			if (!CarrierView || !Carried || !Carrier || !Carried->IsRagdoll())
			{
				continue;  // not limp yet (the ragdoll starts with the fight effects); tried again next frame
			}
			const uint32 Key = entt::to_integral(View.id);
			FCarry* Carry = Carries.Find(Key);
			if (Carry && Carry->Carrier.Get() != Carrier)
			{
				End(*Carry);  // handed to someone else
				Carries.Remove(Key);
				Carry = nullptr;
			}
			if (!Carry)
			{
				FCarry Made;
				Made.Carrier = Carrier;
				Made.Carried = Carried;
				Made.bArms = bFlown || Carrier->GetHarpy().bOn || CarrierView->carryFront;
				if (!Begin(Made))
				{
					continue;
				}
				Carry = &Carries.Add(Key, Made);
			}
			Seen.Add(Key);
			Hold(*Carry, *CarrierView, GameDelta, GameDelta > 0.0f ? DeltaTime : 0.0f);
		}
	}
	for (auto It = Carries.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			End(It.Value());
			It.RemoveCurrent();
		}
	}
}
