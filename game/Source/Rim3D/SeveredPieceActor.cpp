#include "SeveredPieceActor.h"

#include "AnimationRuntime.h"
#include "Animation/MorphTarget.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "ProceduralMeshComponent.h"
#include "GroomAsset.h"
#include "GroomComponent.h"

#include "BloodSubsystem.h"
#include "FeatherSprayActor.h"
#include "GoreClothTear.h"
#include "GoreCut.h"
#include "GoreGibActor.h"
#include "GoreOrgans.h"
#include "GoreStump.h"
#include "HarpyArt.h"
#include "KinArt.h"
#include "LooseSubsystem.h"
#include "BodyTubes.h"
#include "MakeHumanAnimInstance.h"
#include "MakeHumanArt.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "StrandHair.h"

#include "ColonySim/Filth.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

namespace
{
	constexpr float SeveredGravity = 980.0f;
	constexpr float SeveredBounce = 0.28f;
	constexpr float SeveredGrip = 0.55f;      // the share of its sideways speed a piece keeps at each bounce
	constexpr float SeveredRestSpeed = 35.0f;
	constexpr float SeveredFold = 0.001f;     // bones outside the piece shrink to this, at the cut

	TAutoConsoleVariable<float> GSeveredDripSeconds(TEXT("Gore.DripSeconds"), 120.0f,
		TEXT("How long blood keeps dripping from a fresh stump, seconds at 1x (a severed piece drips for 40% of it)."), ECVF_Default);
	TAutoConsoleVariable<float> GSeveredClothRim(TEXT("Gore.ClothRim"), 1.12f,
		TEXT("On a clothed limb, how wide the stump is against the bare limb (the sleeve or trouser leg is thicker), its rim the torn, soaked cloth (limb radii)."), ECVF_Default);
	TAutoConsoleVariable<int32> GSeveredStumpEnds(TEXT("Gore.StumpEnds"), 1,
		TEXT("1: a MakeHuman body's cuts get its authored stump ends (tools/makehuman/mh_stumps.py), fitted to the joint; 0: the procedural caps."), ECVF_Default);
	TAutoConsoleVariable<float> GSeveredStumpScale(TEXT("Gore.StumpScale"), 1.08f,
		TEXT("Stump caps' size against the limb's usual thickness at the cut (bigger hides more of the flattened skin's edge)."), ECVF_Default);

	/** The bone a piece hangs from, and a bone further down it (None: none) to find its middle. */
	bool SeveredBones(uint16 Bit, FName& OutBone, FName& OutEnd)
	{
		switch (Bit)
		{
		case colony::kSeveredLeftForearm: OutBone = TEXT("lowerarm_l"); OutEnd = TEXT("hand_l"); return true;
		case colony::kSeveredLeftArm: OutBone = TEXT("upperarm_l"); OutEnd = TEXT("lowerarm_l"); return true;
		case colony::kSeveredRightForearm: OutBone = TEXT("lowerarm_r"); OutEnd = TEXT("hand_r"); return true;
		case colony::kSeveredRightArm: OutBone = TEXT("upperarm_r"); OutEnd = TEXT("lowerarm_r"); return true;
		case colony::kSeveredLeftLowerLeg: OutBone = TEXT("calf_l"); OutEnd = TEXT("foot_l"); return true;
		case colony::kSeveredLeftLeg: OutBone = TEXT("thigh_l"); OutEnd = TEXT("calf_l"); return true;
		case colony::kSeveredRightLowerLeg: OutBone = TEXT("calf_r"); OutEnd = TEXT("foot_r"); return true;
		case colony::kSeveredRightLeg: OutBone = TEXT("thigh_r"); OutEnd = TEXT("calf_r"); return true;
		// The head comes off with its neck (sneed, 2026-11-23: "the neck looks weird; make it so the neck is destroyed when
		// the head comes off"): cut at the neck's root on the shoulders, not under the skull.
		case colony::kSeveredHead: OutBone = TEXT("neck_01"); OutEnd = TEXT("head"); return true;
		default: return false;
		}
	}

	/** The authored stump end a cut shows (tools/makehuman/mh_stumps.py names, by the cut bone's side), null for none. */
	const TCHAR* SeveredStumpEndName(uint16 Bit)
	{
		switch (Bit)
		{
		case colony::kSeveredLeftForearm: return TEXT("Stump_Elbow_L");
		case colony::kSeveredLeftArm: return TEXT("Stump_Shoulder_L");
		case colony::kSeveredRightForearm: return TEXT("Stump_Elbow_R");
		case colony::kSeveredRightArm: return TEXT("Stump_Shoulder_R");
		case colony::kSeveredLeftLowerLeg: return TEXT("Stump_Knee_L");
		case colony::kSeveredLeftLeg: return TEXT("Stump_Hip_L");
		case colony::kSeveredRightLowerLeg: return TEXT("Stump_Knee_R");
		case colony::kSeveredRightLeg: return TEXT("Stump_Hip_R");
		case colony::kSeveredHead: return TEXT("Stump_Neck");
		default: return nullptr;
		}
	}

	/** How thick the limb is at the cut, cm (a grown body; scaled by the pawn's height). */
	float SeveredCapRadius(uint16 Bit)
	{
		switch (Bit)
		{
		case colony::kSeveredLeftForearm:
		case colony::kSeveredRightForearm: return 3.6f;
		case colony::kSeveredLeftArm:
		case colony::kSeveredRightArm: return 4.8f;
		case colony::kSeveredLeftLowerLeg:
		case colony::kSeveredRightLowerLeg: return 5.4f;
		case colony::kSeveredLeftLeg:
		case colony::kSeveredRightLeg: return 7.8f;
		default: return 6.4f;  // the root of the neck
		}
	}

	/** What the cut goes through. */
	EGoreStumpKind SeveredStumpKind(uint16 Bit)
	{
		switch (Bit)
		{
		case colony::kSeveredLeftForearm:
		case colony::kSeveredRightForearm:
		case colony::kSeveredLeftLowerLeg:
		case colony::kSeveredRightLowerLeg: return EGoreStumpKind::TwoBones;
		case colony::kSeveredHead: return EGoreStumpKind::Neck;
		default: return EGoreStumpKind::OneBone;
		}
	}

	/**
	 * Where a cut lies on a mesh as drawn now (GoreCut.h): the joint, the way the lost part went (the flat face's
	 * normal: the cut bone straightened onto its parent, as the sever node draws it) and, for the neck, the way the face
	 * looked. World space. False if the mesh lacks the bone or its parent.
	 */
	bool SeveredCutFrame(const USkinnedMeshComponent& Skin, FName Bone, FVector& OutAt, FVector& OutAlong, FVector& OutFront)
	{
		const USkinnedAsset* Asset = Skin.GetSkinnedAsset();
		const int32 Index = Skin.GetBoneIndex(Bone);
		const FName ParentName = Index != INDEX_NONE ? Skin.GetParentBone(Bone) : NAME_None;
		const int32 Parent = ParentName.IsNone() ? INDEX_NONE : Skin.GetBoneIndex(ParentName);
		if (!Asset || Parent == INDEX_NONE)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 RefIndex = Ref.FindBoneIndex(Bone);
		if (RefIndex == INDEX_NONE)
		{
			return false;
		}
		const FTransform Straight = Ref.GetRefBonePose()[RefIndex] * Skin.GetBoneTransform(Parent);
		OutAt = Straight.GetLocation();
		OutAlong = Straight.GetRotation().RotateVector(GoreCut::FaceNormalLocal(GoreCut::AxisLocal(Ref, RefIndex))).GetSafeNormal();
		OutFront = Straight.GetRotation().RotateVector(GoreCut::FrontLocal(Ref, RefIndex));
		return !OutAlong.IsNearlyZero();
	}

	/**
	 * The same for the piece's side: where its cut bone is now (straightened onto the parent if the body has flattened it
	 * already) and the normal of the flat face its flattened parent leaves (GoreCut::FlattenParent), pointing down the
	 * piece.
	 */
	bool SeveredPieceCutFrame(const USkinnedMeshComponent& Skin, FName Bone, FVector& OutAt, FVector& OutAlong, FVector& OutFront)
	{
		const USkinnedAsset* Asset = Skin.GetSkinnedAsset();
		const int32 Index = Skin.GetBoneIndex(Bone);
		const FName ParentName = Index != INDEX_NONE ? Skin.GetParentBone(Bone) : NAME_None;
		const int32 Parent = ParentName.IsNone() ? INDEX_NONE : Skin.GetBoneIndex(ParentName);
		if (!Asset || Parent == INDEX_NONE)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 RefIndex = Ref.FindBoneIndex(Bone);
		if (RefIndex == INDEX_NONE)
		{
			return false;
		}
		const FTransform& RefLocal = Ref.GetRefBonePose()[RefIndex];
		FTransform CutWorld = Skin.GetBoneTransform(Index);
		if (CutWorld.GetScale3D().GetAbsMin() < 0.1)
		{
			CutWorld = RefLocal * Skin.GetBoneTransform(Parent);
		}
		const FVector Axis = GoreCut::AxisLocal(Ref, RefIndex);
		const FQuat ParentRot = CutWorld.GetRotation() * RefLocal.GetRotation().Inverse();
		OutAt = CutWorld.GetLocation();
		OutAlong = ParentRot.RotateVector(GoreCut::FaceNormalLocal(RefLocal.GetRotation().RotateVector(Axis))).GetSafeNormal();
		OutFront = CutWorld.GetRotation().RotateVector(GoreCut::FrontLocal(Ref, RefIndex));
		return !OutAlong.IsNearlyZero();
	}

	/** Blood that keeps dripping from an open cut for a while (a hit of its own that bleeds without the sim). */
	void SeveredDrip(UWorld* World, const FVector& At, const FVector& Outward, USkeletalMeshComponent* Mesh, float Seconds)
	{
		UBloodSubsystem* Blood = World ? World->GetSubsystem<UBloodSubsystem>() : nullptr;
		if (!Blood || !Blood->IsReady())
		{
			return;
		}
		FBloodHit Hit;
		Hit.At = At;
		Hit.Direction = Outward + FVector(0.0, 0.0, -0.6);
		Hit.Kind = EBloodWound::Cut;
		Hit.Damage = 3.0f;
		Hit.Force = 0.15f;
		Hit.Mesh = Mesh;
		Hit.BleedSecondsWithoutSim = Seconds;
		Blood->AddHit(Hit);
	}

	/** The skin round the cut soaked with its blood (UBloodSubsystem::SoakCut). */
	void SeveredSoak(UWorld* World, USkeletalMeshComponent* Skin, const FVector& At, const FVector& Outward, float RadiusCm, colony::Entity Victim)
	{
		if (UBloodSubsystem* Blood = World ? World->GetSubsystem<UBloodSubsystem>() : nullptr)
		{
			Blood->SoakCut(Skin, At, Outward, RadiusCm, Victim);
		}
	}

	/** Every skinned mesh of the pawn: the mannequin, the MetaHuman or MakeHuman body, its clothes, its face. */
	void SeveredSkinned(const ASimPawnActor& Pawn, TArray<USkinnedMeshComponent*>& Out)
	{
		TInlineComponentArray<USkinnedMeshComponent*> Found;
		Pawn.GetComponents(Found);
		Out.Append(Found);
		if (const AActor* MetaHuman = Pawn.GetMetaHuman())
		{
			Found.Reset();
			MetaHuman->GetComponents(Found);
			Out.Append(Found);
		}
	}

	/** Whether a mesh is really drawn: its own flags and its actor's (a hidden second body still has "visible" set). */
	bool SeveredDrawn(const USkinnedMeshComponent& Mesh)
	{
		const AActor* Owner = Mesh.GetOwner();
		return Mesh.IsVisible() && !Mesh.bHiddenInGame && !(Owner && Owner->IsHidden());
	}

	/** How much of a mesh's skin hangs on a bone or under it: the share of the bones its skin uses, 0 to 1. */
	float SeveredSkinnedTo(const USkeletalMesh& Asset, int32 Bone)
	{
		const FSkeletalMeshRenderData* Data = Asset.GetResourceForRendering();
		if (!Data || Data->LODRenderData.Num() == 0)
		{
			return 1.0f;
		}
		const FReferenceSkeleton& Skeleton = Asset.GetRefSkeleton();
		TSet<int32> Used;
		int32 OnPiece = 0;
		for (const FSkelMeshRenderSection& Section : Data->LODRenderData[0].RenderSections)
		{
			for (const FBoneIndexType Index : Section.BoneMap)
			{
				bool bSeen = false;
				Used.Add(Index, &bSeen);
				OnPiece += !bSeen && (Index == Bone || Skeleton.BoneIsChildOf(Index, Bone)) ? 1 : 0;
			}
		}
		return Used.IsEmpty() ? 0.0f : static_cast<float>(OnPiece) / static_cast<float>(Used.Num());
	}

	/** How far a cut's torn cloth reaches (radii): Gore.ClothRim if another drawn mesh than the skin (a sleeve, a
	 *  trouser leg) covers the cut limb, else 1. Not for the neck. */
	float SeveredClothOuter(const TArray<USkinnedMeshComponent*>& Skinned, const USkinnedMeshComponent* SkinMesh, FName Bone, uint16 Bit)
	{
		if (Bit == colony::kSeveredHead)
		{
			return 1.0f;
		}
		for (const USkinnedMeshComponent* Mesh : Skinned)
		{
			const USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
			if (!Asset || Mesh == SkinMesh || !SeveredDrawn(*Mesh))
			{
				continue;
			}
			const int32 Index = Asset->GetRefSkeleton().FindBoneIndex(Bone);
			if (Index != INDEX_NONE && SeveredSkinnedTo(*Asset, Index) >= 0.01f)
			{
				return GSeveredClothRim.GetValueOnGameThread();
			}
		}
		return 1.0f;
	}

	/**
	 * How far (cm, in the mesh's own units) a mesh still bulges out past the flat face once cut, from its skin weights
	 * in the reference pose. Skin weighted partly to bones on both sides of the cut lands between the face and where it
	 * was: a loose sleeve with soft weights round the elbow ends in a rounded dome a few cm long that hid the stump.
	 * `bPieceSide`: on the severed piece (bulging back towards the body), else on the body (bulging out down the limb).
	 * Only skin over the face (within 1.1 `RadiusCm` of the limb's line) counts: the shoulder's sides bulged 8 cm and
	 * lifted the cap off the body. -1 if the mesh keeps no copy of its vertices to read.
	 */
	float SeveredDomeCm(const USkeletalMesh& Asset, int32 CutIndex, bool bPieceSide, float RadiusCm, float& OutOpening, bool bWhole = false)
	{
		OutOpening = -1.0f;
		FSkeletalMeshRenderData* Data = Asset.GetResourceForRendering();
		const FReferenceSkeleton& Ref = Asset.GetRefSkeleton();
		if (!Data || Data->LODRenderData.Num() == 0 || CutIndex == INDEX_NONE || CutIndex >= Ref.GetNum() || FPlatformProperties::RequiresCookedData())
		{
			return -1.0f;
		}
		FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		// (No CPU copy kept: the vertex data pointer is null and there is nothing to read.)
		if (Positions.GetNumVertices() == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Positions.GetNumVertices())
		{
			return -1.0f;
		}
		TArray<bool> OnPiece;
		OnPiece.SetNumZeroed(Ref.GetNum());
		for (int32 i = CutIndex; i < Ref.GetNum(); ++i)
		{
			OnPiece[i] = i == CutIndex || Ref.BoneIsChildOf(i, CutIndex);
		}
		const FTransform Joint = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, CutIndex);
		const FVector Down = Joint.GetRotation().RotateVector(GoreCut::AxisLocal(Ref, CutIndex));
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		float Dome = 0.0f;
		// How wide the mesh is where it's cut (the open end of a sleeve is wider than the limb): the largest distance
		// from the limb's line in each of 16 directions round it, of skin on the piece's bones (MakeHuman weights its
		// limbs to twist bones under the cut bone, not the cut bone itself) within a quarter radius of the joint; the median
		// of the 16 (the mean let a loose hem or the shoulder's bulge make it twice too wide).
		FVector Across1;
		FVector Across2;
		Down.FindBestAxisVectors(Across1, Across2);
		float Widest[16] = {};
		const auto OnCutBone = [&](const FSkelMeshRenderSection& Section, uint32 V)
		{
			for (uint32 K = 0; K < Influences; ++K)
			{
				const uint32 Local = Weights.GetBoneIndex(V, K);
				if (Weights.GetBoneWeight(V, K) > 0 && static_cast<int32>(Local) < Section.BoneMap.Num() && OnPiece.IsValidIndex(Section.BoneMap[Local]) && OnPiece[Section.BoneMap[Local]])
				{
					return true;
				}
			}
			return false;
		};
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Positions.GetNumVertices(); ++V)
			{
				const FVector Rel = FVector(Positions.VertexPosition(V)) - Joint.GetLocation();
				const double Along = FVector::DotProduct(Rel, Down);
				const double Radial = (Rel - Along * Down).Size();
				if (FMath::Abs(Along) < 0.25 * RadiusCm && Radial < 2.0 * RadiusCm && OnCutBone(Section, V))
				{
					const double Angle = FMath::Atan2(FVector::DotProduct(Rel, Across2), FVector::DotProduct(Rel, Across1));
					const int32 Bin = FMath::Clamp(FMath::FloorToInt32((Angle + PI) / (2.0 * PI) * 16.0), 0, 15);
					Widest[Bin] = FMath::Max(Widest[Bin], static_cast<float>(Radial));
				}
				if ((bPieceSide ? -Along : Along) <= 0.0 || Radial > 1.1 * RadiusCm)
				{
					continue;
				}
				double Total = 0.0;
				double Piece = 0.0;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const double W = Weights.GetBoneWeight(V, K);
					const uint32 Local = Weights.GetBoneIndex(V, K);
					if (W <= 0.0 || static_cast<int32>(Local) >= Section.BoneMap.Num())
					{
						continue;
					}
					const int32 Bone = Section.BoneMap[Local];
					Total += W;
					Piece += Bone < OnPiece.Num() && OnPiece[Bone] ? W : 0.0;
				}
				if (Total <= 0.0)
				{
					continue;
				}
				// On the body the piece's bones squash onto the face, so what stays out is the share on the body's bones;
				// on the piece the other way round. Skin wholly on one side's bones is left out: on the body that was hip and
				// crotch skin past the hip joint, which lifted a thigh's cap 8 cm off the body.
				const double Stays = bPieceSide ? Piece / Total : 1.0 - Piece / Total;
				if (Stays < 0.999 || bWhole)
				{
					Dome = FMath::Max(Dome, static_cast<float>(Stays * FMath::Abs(Along)));
				}
			}
		}
		TArray<float, TInlineAllocator<16>> Found;
		for (const float W : Widest)
		{
			if (W > 0.0f)
			{
				Found.Add(W);
			}
		}
		Found.Sort();
		OutOpening = Found.Num() >= 8 ? Found[Found.Num() / 2] : -1.0f;
		return FMath::Min(Dome, RadiusCm);
	}

	float SeveredUnreadDome()
	{
		const IConsoleVariable* Lift = IConsoleManager::Get().FindConsoleVariable(TEXT("Gore.ClothLift"));
		return Lift ? FMath::Max(Lift->GetFloat(), 0.0f) : 0.25f;
	}

	/** The most any drawn mesh of the pawn bulges past a cut at `Bone` (cm, world), or -1 if none could be measured;
	 *  `OutOpening`: how wide the widest of them is there (cm, world; -1 unknown). */
	float SeveredDome(const TArray<USkinnedMeshComponent*>& Skinned, FName Bone, bool bPieceSide, float RadiusCm, float& OutOpening, float& OutSkinOpening, bool bWhole = false)
	{
		float Most = -1.0f;
		OutOpening = -1.0f;
		OutSkinOpening = -1.0f;
		for (const USkinnedMeshComponent* Mesh : Skinned)
		{
			const USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
			if (!Asset || !SeveredDrawn(*Mesh))
			{
				continue;
			}
			const int32 Index = Asset->GetRefSkeleton().FindBoneIndex(Bone);
			const float Scale = static_cast<float>(Mesh->GetComponentScale().X);
			if (Index == INDEX_NONE || Scale <= 0.0f || SeveredSkinnedTo(*Asset, Index) < 0.01f)
			{
				continue;
			}
			float Opening = -1.0f;
			const float Dome = SeveredDomeCm(*Asset, Index, bPieceSide, RadiusCm / Scale, Opening, bWhole);
			UE_LOG(LogTemp, Log, TEXT("  %s bulge on %s (%s): %.1f cm, %.1f cm wide (radius)"), bPieceSide ? TEXT("piece") : TEXT("body"), *Asset->GetName(), *Bone.ToString(),
				Dome < 0.0f ? -1.0f : Dome * Scale, Opening < 0.0f ? -1.0f : Opening * Scale);
			if (Opening > 0.0f)
			{
				OutOpening = FMath::Max(OutOpening, Opening * Scale);
				// The skin is the innermost layer: the narrowest mesh there.
				OutSkinOpening = OutSkinOpening < 0.0f ? Opening * Scale : FMath::Min(OutSkinOpening, Opening * Scale);
			}
			// A mesh whose vertices can't be read (no CPU copy) is taken to stick out Gore.ClothLift radii.
			Most = FMath::Max(Most, Dome >= 0.0f ? Dome * Scale : SeveredUnreadDome() * RadiusCm);
		}
		return Most;
	}

	/** The face covers the skin's own measured width where it's cut (the limb is thicker at the shoulder or hip than the
	 *  thickness table says, and a smaller face left the flattened skin's hole showing round it), at most half again the
	 *  table's radius. */
	float SeveredFitFace(float TableRadiusCm, float SkinOpeningCm)
	{
		// Measured at the joint the skin takes in the shoulder's or buttock's bulge, and a face that wide stood off a
		// thigh piece as a ring twice the leg's width (PC round 14). Only a little over the table, then.
		return SkinOpeningCm > 0.0f ? FMath::Clamp(SkinOpeningCm, TableRadiusCm, 1.1f * TableRadiusCm) : TableRadiusCm;
	}

	/** A clothed cut's face reaches out to the sleeve's measured width (radii, 1 to 1.6), so no white inside of the
	 *  sleeve shows round the meat; bare or unmeasured, as given. At most a quarter wider than the face. */
	float SeveredFitCloth(float ClothOuter, float OpeningCm, float RadiusCm)
	{
		if (ClothOuter <= 1.01f || RadiusCm <= 0.0f)
		{
			return ClothOuter;
		}
		if (OpeningCm <= 0.0f)
		{
			return 1.02f;  // unmeasured: a guessed width stood off thinner sleeves as a hoop
		}
		return FMath::Clamp(OpeningCm / RadiusCm, 1.02f, 1.08f);
	}

	/** Whether a material slot is scalp hair (it may hang long below the head, so the head's length leaves it out). */
	bool SeveredIsHairSlot(const FName& Slot)
	{
		static const TCHAR* const Keys[] = {TEXT("hair"), TEXT("long0"), TEXT("bob0"), TEXT("short0"), TEXT("ponytail"), TEXT("braid"),
			TEXT("afro"), TEXT("twintail"), TEXT("messy")};
		const FString Lower = Slot.ToString().ToLower();
		for (const TCHAR* Key : Keys)
		{
			if (Lower.Contains(Key))
			{
				return true;
			}
		}
		return false;
	}

	/** Fur and whiskers on a kin's parts: they give way under it, so nothing lies on them (or a wolf's head stood on its whiskers).
	 *  Locks have a material slot of their own; a whisker says what it is in its third UV set (tools/kin/build_parts.py, KIND). */
	bool SeveredIsFurSlot(const FName& Slot)
	{
		return Slot.ToString().Contains(TEXT("KinFur"));
	}
	bool SeveredIsWhisker(const FStaticMeshVertexBuffer& Surface, const FName& Slot, uint32 V)
	{
		constexpr int32 Whisker = 4;
		return Surface.GetNumTexCoords() > 2 && Surface.GetTexCoordData() && V < Surface.GetNumVertices() && Slot.ToString().Contains(TEXT("KinSolid")) &&
			FMath::RoundToInt32(Surface.GetVertexUV(V, 2).X) % 10 == Whisker;
	}

	/** A mesh's points at rest with the shape sliders it is drawn with now (LOD0; the caller has checked they can be read). */
	void SeveredShaped(const USkinnedMeshComponent& Mesh, const USkeletalMesh& Asset, const FPositionVertexBuffer& Positions, TArray<FVector3f>& Out)
	{
		const uint32 Count = Positions.GetNumVertices();
		Out.SetNumUninitialized(Count);
		for (uint32 V = 0; V < Count; ++V)
		{
			Out[V] = Positions.VertexPosition(V);
		}
		for (const TPair<const UMorphTarget*, int32>& Active : Mesh.ActiveMorphTargets)
		{
			const float W = Mesh.MorphTargetWeights.IsValidIndex(Active.Value) ? Mesh.MorphTargetWeights[Active.Value] : 0.0f;
			if (!Active.Key || FMath::Abs(W) < 0.01f || Active.Key->GetMorphLODModels().Num() == 0)
			{
				continue;
			}
			for (const FMorphTargetDelta& Delta : Active.Key->GetMorphLODModels()[0].Vertices)
			{
				if (Delta.SourceIdx < Count)
				{
					Out[Delta.SourceIdx] += Delta.PositionDelta * W;
				}
			}
		}
	}

	/** How much thicker or thinner this body is where it is cut than the body the cap sizes were measured on (1): the skin's ring round
	 *  the joint with the pawn's own shape sliders against the ring without them. A giant's thigh is twice a slight woman's. */
	float SeveredGirth(const USkinnedMeshComponent* Mesh, FName Bone, float TableRadiusCm)
	{
		const USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
		const FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return 1.0f;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 Cut = Ref.FindBoneIndex(Bone);
		if (Cut == INDEX_NONE || Positions.GetNumVertices() == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Positions.GetNumVertices())
		{
			return 1.0f;
		}
		TArray<FVector3f> Shaped;
		SeveredShaped(*Mesh, *Asset, Positions, Shaped);
		const FTransform Joint = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Cut);
		const FVector Down = Joint.GetRotation().RotateVector(GoreCut::AxisLocal(Ref, Cut));
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		TArray<uint32> Ring;
		FVector Plain = FVector::ZeroVector;
		FVector Own = FVector::ZeroVector;
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Positions.GetNumVertices(); ++V)
			{
				const FVector Rel = FVector(Positions.VertexPosition(V)) - Joint.GetLocation();
				const double Along = FVector::DotProduct(Rel, Down);
				if (FMath::Abs(Along) > 0.4 * TableRadiusCm || (Rel - Along * Down).Size() > 2.0 * TableRadiusCm)
				{
					continue;
				}
				bool bOnPiece = false;
				for (uint32 K = 0; K < Influences && !bOnPiece; ++K)
				{
					const uint32 Local = Weights.GetBoneIndex(V, K);
					bOnPiece = Weights.GetBoneWeight(V, K) > 0 && static_cast<int32>(Local) < Section.BoneMap.Num() &&
						(Section.BoneMap[Local] == Cut || Ref.BoneIsChildOf(Section.BoneMap[Local], Cut));
				}
				if (bOnPiece)
				{
					Ring.Add(V);
					Plain += FVector(Positions.VertexPosition(V));
					Own += FVector(Shaped[V]);
				}
			}
		}
		if (Ring.Num() < 8)
		{
			return 1.0f;
		}
		Plain /= Ring.Num();
		Own /= Ring.Num();
		double PlainSum = 0.0;
		double OwnSum = 0.0;
		for (const uint32 V : Ring)
		{
			PlainSum += FVector::VectorPlaneProject(FVector(Positions.VertexPosition(V)) - Plain, Down).Size();
			OwnSum += FVector::VectorPlaneProject(FVector(Shaped[V]) - Own, Down).Size();
		}
		return PlainSum > 1.0 ? FMath::Clamp(static_cast<float>(OwnSum / PlainSum), 0.6f, 2.6f) : 1.0f;
	}

	/** The stump frame GoreMakeStump builds (Z out of the cut, X towards the front): the front, made square to Out. */
	FVector SeveredStumpAhead(const FVector& Out, const FVector& Front)
	{
		FVector Ahead = Front - Out * FVector::DotProduct(Front, Out);
		if (Ahead.SizeSquared() < 1e-4)
		{
			Ahead = FVector::CrossProduct(Out, FMath::Abs(Out.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector);
		}
		return Ahead.GetSafeNormal();
	}

	TAutoConsoleVariable<int32> GSeveredOutlineLog(TEXT("Gore.OutlineLog"), 1,
		TEXT("1: log each stump's measured skin edge (the radius and height round it)."), ECVF_Default);

	/**
	 * The skin's open edge round a cut (FGoreOutline), as `Mesh` will be drawn once cut: its LOD0 vertices (with the
	 * shape sliders) skinned by `Skin` (per bone, the reference-to-world matrix the cut leaves: kept bones as they are,
	 * the flattened one flat, the rest folded into the joint). Only skin mostly on the piece's bones (`InPiece`) counts:
	 * on the body that is the flattened face, on the piece the end of its skin. In each direction round `Out` (from
	 * `At`, X towards `Front`) the edge is as far out as that skin reaches, at the height where it is still nearly that
	 * wide and furthest along Out (where the skin turns in to close). Hair and hidden sections are left out. False if
	 * the vertices can't be read or too few directions found any skin.
	 */
	bool SeveredMeasureOutline(const USkinnedMeshComponent& Mesh, const TArray<FMatrix44f>& Skin, const TArray<bool>& InPiece, const FVector& At,
		const FVector& Out, const FVector& Front, float MinRadius, float MaxRadius, FGoreOutline& Outline, const TCHAR* Label, bool bCloth = false)
	{
		Outline = FGoreOutline();
		const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || Skin.Num() != Asset->GetRefSkeleton().GetNum() ||
			InPiece.Num() != Skin.Num())
		{
			return false;
		}
		// The shape sliders move the vertices before they are skinned.
		TArray<FVector3f> Shaped;
		SeveredShaped(Mesh, *Asset, Positions, Shaped);
		const FVector X = SeveredStumpAhead(Out, Front);
		const FVector Y = FVector::CrossProduct(Out, X);
		constexpr int32 Bins = FGoreOutline::Bins;
		TArray<FVector2f> Found;  // (radius, height) per candidate, with its bin
		TArray<int32> FoundBin;
		std::vector<goreshape::V3> Round;  // (cloth: the same points seen along the cut)
		float Widest[Bins];
		for (int32 b = 0; b < Bins; ++b)
		{
			Widest[b] = -1.0f;
		}
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			const FString Slot = Slots.IsValidIndex(Section.MaterialIndex) ? Slots[Section.MaterialIndex].MaterialSlotName.ToString().ToLower() : FString();
			if (!const_cast<USkinnedMeshComponent&>(Mesh).IsMaterialSectionShown(Section.MaterialIndex, 0) ||
				(Slots.IsValidIndex(Section.MaterialIndex) && SeveredIsHairSlot(Slots[Section.MaterialIndex].MaterialSlotName)) ||
				Slot.Contains(TEXT("pubic")) || Slot.Contains(TEXT("brow")) || Slot.Contains(TEXT("lash")) || Slot.Contains(TEXT("eye")) ||
				Slot.Contains(TEXT("teeth")) || Slot.Contains(TEXT("tongue")))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				FVector3f P = FVector3f::ZeroVector;
				float Total = 0.0f;
				float OnPiece = 0.0f;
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
					OnPiece += InPiece[Bone] ? W : 0.0f;
				}
				if (Total <= 0.0f || OnPiece < 0.5f * Total)
				{
					continue;
				}
				const FVector Rel = FVector(P / Total) - At;
				const double Along = FVector::DotProduct(Rel, Out);
				const double Fx = FVector::DotProduct(Rel, X);
				const double Fy = FVector::DotProduct(Rel, Y);
				const double Radial = FMath::Sqrt(Fx * Fx + Fy * Fy);
				if (Radial < MinRadius || Radial > MaxRadius || Along > MaxRadius || Along < -MaxRadius)
				{
					continue;
				}
				double Theta = FMath::Atan2(Fy, Fx);
				if (Theta < 0.0)
				{
					Theta += 2.0 * PI;
				}
				const int32 Bin = FMath::Clamp(FMath::FloorToInt32(Theta / (2.0 * PI) * Bins), 0, Bins - 1);
				Widest[Bin] = FMath::Max(Widest[Bin], static_cast<float>(Radial));
				Found.Add(FVector2f(static_cast<float>(Radial), static_cast<float>(Along)));
				FoundBin.Add(Bin);
				if (bCloth)
				{
					Round.push_back(goreshape::V3(static_cast<float>(Fx), static_cast<float>(Fy), 0.0f));
				}
			}
		}
		float Height[Bins];
		for (int32 b = 0; b < Bins; ++b)
		{
			Height[b] = -1e9f;
		}
		for (int32 i = 0; i < Found.Num(); ++i)
		{
			const int32 Bin = FoundBin[i];
			if (Found[i].X >= 0.85f * Widest[Bin])
			{
				Height[Bin] = FMath::Max(Height[Bin], Found[i].Y);
			}
		}
		int32 Filled = 0;
		for (int32 b = 0; b < Bins; ++b)
		{
			Filled += Widest[b] > 0.0f ? 1 : 0;
		}
		if (Filled < Bins * 3 / 4)
		{
			UE_LOG(LogTemp, Log, TEXT("Stump outline %s: skin found round only %d of %d directions, a round face instead"), Label, Filled, Bins);
			return false;
		}
		// The gaps from the nearest directions either side, then smoothed round (a median of three, then a soft blur):
		// one stray vertex makes no notch or spike.
		float Rad[Bins];
		float Hgt[Bins];
		for (int32 b = 0; b < Bins; ++b)
		{
			if (Widest[b] > 0.0f)
			{
				Rad[b] = Widest[b];
				Hgt[b] = Height[b];
				continue;
			}
			int32 Lo = 1;
			while (Widest[(b - Lo + Bins) % Bins] <= 0.0f)
			{
				++Lo;
			}
			int32 Hi = 1;
			while (Widest[(b + Hi) % Bins] <= 0.0f)
			{
				++Hi;
			}
			const float T = static_cast<float>(Lo) / static_cast<float>(Lo + Hi);
			Rad[b] = FMath::Lerp(Widest[(b - Lo + Bins) % Bins], Widest[(b + Hi) % Bins], T);
			Hgt[b] = FMath::Lerp(Height[(b - Lo + Bins) % Bins], Height[(b + Hi) % Bins], T);
		}
		const auto Median3 = [](float A, float B, float C) { return FMath::Max(FMath::Min(A, B), FMath::Min(FMath::Max(A, B), C)); };
		for (int32 b = 0; b < Bins; ++b)
		{
			const int32 L = (b + Bins - 1) % Bins;
			const int32 R = (b + 1) % Bins;
			Outline.Radius[b] = Median3(Rad[L], Rad[b], Rad[R]);
			Outline.Height[b] = Median3(Hgt[L], Hgt[b], Hgt[R]);
		}
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			float R2[Bins];
			float H2[Bins];
			for (int32 b = 0; b < Bins; ++b)
			{
				const int32 L = (b + Bins - 1) % Bins;
				const int32 R = (b + 1) % Bins;
				R2[b] = 0.25f * Outline.Radius[L] + 0.5f * Outline.Radius[b] + 0.25f * Outline.Radius[R];
				H2[b] = 0.25f * Outline.Height[L] + 0.5f * Outline.Height[b] + 0.25f * Outline.Height[R];
			}
			FMemory::Memcpy(Outline.Radius, R2, sizeof(R2));
			FMemory::Memcpy(Outline.Height, H2, sizeof(H2));
		}
		if (bCloth)
		{
			// A garment has few points round a limb: its outline runs straight between them, with corners.
			goreshape::clothOutline(Round, Bins, Outline.Radius);
		}
		float Least = 1e9f;
		float Most = 0.0f;
		float Mean = 0.0f;
		float Low = 1e9f;
		float High = -1e9f;
		for (int32 b = 0; b < Bins; ++b)
		{
			Least = FMath::Min(Least, Outline.Radius[b]);
			Most = FMath::Max(Most, Outline.Radius[b]);
			Mean += Outline.Radius[b] / Bins;
			Low = FMath::Min(Low, Outline.Height[b]);
			High = FMath::Max(High, Outline.Height[b]);
		}
		Outline.bValid = Mean > MinRadius && Mean < MaxRadius;
		if (GSeveredOutlineLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogTemp, Log, TEXT("Stump outline %s: %s, radius %.1f to %.1f cm (mean %.1f), edge %.1f to %.1f cm along the cut, %d of %d directions, %d skin points"),
				Label, Outline.bValid ? TEXT("fitted") : TEXT("rejected"), Least, Most, Mean, Low, High, Filled, Bins, Found.Num());
		}
		return Outline.bValid;
	}

	/** The wound of an authored stump end (tools/makehuman/mh_stumps.py: rings of points round the cut, UV1 the tissue: part and F, the
	 *  share of the way out to the power 1.8) as it is drawn now: its edge and the height of its face, in the cut's frame. */
	bool SeveredReadEnd(const USkeletalMeshComponent& Mesh, const FVector& At, const FVector& Out, const FVector& Front, FGoreOutline& Outline, TArray<int32>& OutWoundSlots)
	{
		Outline = FGoreOutline();
		const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& Surface = Lod.StaticVertexBuffers.StaticMeshVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const uint32 Count = Positions.GetNumVertices();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || Surface.GetNumVertices() != Count || !Surface.GetTexCoordData() ||
			Surface.GetNumTexCoords() < 2)
		{
			return false;
		}
		TArray<FVector3f> Shaped;
		Shaped.SetNumUninitialized(Count);
		for (uint32 V = 0; V < Count; ++V)
		{
			Shaped[V] = Positions.VertexPosition(V);
		}
		for (const TObjectPtr<UMorphTarget>& Morph : Asset->GetMorphTargets())
		{
			const float W = Morph ? Mesh.GetMorphTarget(Morph->GetFName()) : 0.0f;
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
		TArray<FMatrix44f> Skin;
		Skin.SetNum(InvRef.Num());
		for (int32 b = 0; b < InvRef.Num(); ++b)
		{
			Skin[b] = InvRef[b] * FMatrix44f(Mesh.GetBoneTransform(b).ToMatrixWithScale());
		}
		const FVector X = SeveredStumpAhead(Out, Front);
		const FVector Y = FVector::CrossProduct(Out, X);
		constexpr int32 Bins = FGoreOutline::Bins;
		constexpr int32 Rings = FGoreOutline::Rings;
		int32 Had[Rings + 1][Bins] = {};
		// Whichever way up the import left V: many points on the edge (F 1), one in the middle.
		int32 AtOne = 0;
		int32 AtNought = 0;
		for (uint32 V = 0; V < Count; ++V)
		{
			const FVector2f Tissue = Surface.GetVertexUV(V, 1);
			AtOne += FMath::Abs(Tissue.X) < 0.25f && Tissue.Y > 0.995f ? 1 : 0;
			AtNought += FMath::Abs(Tissue.X) < 0.25f && Tissue.Y < 0.005f ? 1 : 0;
		}
		const bool bFlipped = AtNought > AtOne;
		const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (!Slots.IsValidIndex(Section.MaterialIndex) || !Slots[Section.MaterialIndex].MaterialSlotName.ToString().Contains(TEXT("StumpWound")))
			{
				continue;
			}
			OutWoundSlots.AddUnique(Section.MaterialIndex);
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				const FVector2f Tissue = Surface.GetVertexUV(V, 1);
				if (FMath::Abs(Tissue.X) > 0.25f)
				{
					continue;  // (the joint's end, the cord: islands on the face)
				}
				FVector3f P = FVector3f::ZeroVector;
				float Total = 0.0f;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const uint32 Local = Weights.GetBoneIndex(V, K);
					if (W <= 0.0f || static_cast<int32>(Local) >= Section.BoneMap.Num() || !Skin.IsValidIndex(Section.BoneMap[Local]))
					{
						continue;
					}
					P += FVector3f(Skin[Section.BoneMap[Local]].TransformPosition(Shaped[V])) * W;
					Total += W;
				}
				if (Total <= 0.0f)
				{
					continue;
				}
				const FVector Rel = FVector(P / Total) - At;
				const float High = static_cast<float>(FVector::DotProduct(Rel, Out));
				const double Fx = FVector::DotProduct(Rel, X);
				const double Fy = FVector::DotProduct(Rel, Y);
				const float Share = FMath::Pow(FMath::Clamp(bFlipped ? 1.0f - Tissue.Y : Tissue.Y, 0.0f, 1.0f), 1.0f / 1.8f);
				const int32 Ring = FMath::Clamp(FMath::RoundToInt32(Share * Rings), 0, Rings);
				if (Ring == 0)
				{
					for (int32 b = 0; b < Bins; ++b)
					{
						Outline.Inner[0][b] += High;
						++Had[0][b];
					}
					continue;
				}
				const double Theta = FMath::Atan2(Fy, Fx);
				const int32 Bin = FMath::Clamp(FMath::FloorToInt32((Theta < 0.0 ? Theta + 2.0 * PI : Theta) / (2.0 * PI) * Bins), 0, Bins - 1);
				Outline.Inner[Ring][Bin] += High;
				++Had[Ring][Bin];
				if (Ring == Rings)
				{
					Outline.Radius[Bin] += static_cast<float>(FMath::Sqrt(Fx * Fx + Fy * Fy));
				}
			}
		}
		for (int32 r = 0; r <= Rings; ++r)
		{
			for (int32 b = 0; b < Bins; ++b)
			{
				if (Had[r][b] == 0)
				{
					return false;  // not the rings this reads (an older stump end)
				}
				Outline.Inner[r][b] /= static_cast<float>(Had[r][b]);
			}
		}
		for (int32 b = 0; b < Bins; ++b)
		{
			Outline.Radius[b] /= static_cast<float>(Had[Rings][b]);
			Outline.Height[b] = Outline.Inner[Rings][b];
		}
		Outline.bInner = true;
		Outline.bValid = true;
		return true;
	}

	/** One garment a cut goes through: its mesh's own end there, and what the torn edge is made of. */
	struct FSeveredSleeve
	{
		FGoreOutline Edge;
		float OutCm = 0.0f;  // how far its material pushes it out along its normals
		int32 Tear = 1;      // MakeHumanGarmentTearIndex
		FLinearColor Colour = FLinearColor(0.2f, 0.19f, 0.18f);
	};

	/** What a drawn mesh is as a garment at a cut (MakeHumanGarmentTearIndex set by ASimPawnActor::StyleGarment). False: none, or
	 *  hardly any of it goes past the cut. */
	bool SeveredSleeveOf(const USkinnedMeshComponent& Mesh, FName Bone, FSeveredSleeve& Out)
	{
		const TArray<float>& Custom = Mesh.GetCustomPrimitiveData().Data;
		const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
		const int32 Index = Asset ? Asset->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
		if (Index == INDEX_NONE || !Custom.IsValidIndex(MakeHumanGarmentTearIndex) || Custom[MakeHumanGarmentTearIndex] < 0.5f || SeveredSkinnedTo(*Asset, Index) < 0.01f)
		{
			return false;
		}
		Out.Tear = FMath::RoundToInt32(Custom[MakeHumanGarmentTearIndex]);
		Out.OutCm = FMath::Clamp(Custom[MakeHumanGarmentPuffIndex], 0.0f, 4.0f) + 0.15f;
		if (Custom[MakeHumanGarmentTintAmountIndex] > 0.5f)
		{
			Out.Colour = FLinearColor(Custom[MakeHumanGarmentTintIndex], Custom[MakeHumanGarmentTintIndex + 1], Custom[MakeHumanGarmentTintIndex + 2]);
		}
		return true;
	}

	/** The body's side of a cut at `Bone` as the sever node will draw it (GoreCut::FlattenCut): per bone, the
	 *  reference-to-world skinning matrix, and which bones are the piece's (the cut bone and all under it). */
	bool SeveredBodySkinning(const USkinnedMeshComponent& Mesh, FName Bone, TArray<FMatrix44f>& OutSkin, TArray<bool>& OutInPiece)
	{
		const USkinnedAsset* Asset = Mesh.GetSkinnedAsset();
		if (!Asset)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const int32 Cut = Ref.FindBoneIndex(Bone);
		const int32 Parent = Cut == INDEX_NONE ? INDEX_NONE : Ref.GetParentIndex(Cut);
		if (Cut == INDEX_NONE || Parent == INDEX_NONE || InvRef.Num() != Ref.GetNum() || Mesh.GetBoneIndex(Ref.GetBoneName(Parent)) == INDEX_NONE)
		{
			return false;
		}
		const FTransform ToWorld = Mesh.GetComponentTransform();
		const FTransform ParentCS = Mesh.GetBoneTransform(Mesh.GetBoneIndex(Ref.GetBoneName(Parent)), FTransform::Identity);
		FTransform Flat;
		const bool bFlat = GoreCut::FlattenCut(ParentCS, Ref.GetRefBonePose()[Cut], GoreCut::AxisLocal(Ref, Cut), Flat);
		const FTransform Fold(FQuat::Identity, Flat.GetLocation(), FVector(GoreCut::Flat));
		OutSkin.SetNum(Ref.GetNum());
		OutInPiece.SetNum(Ref.GetNum());
		for (int32 b = 0; b < Ref.GetNum(); ++b)
		{
			OutInPiece[b] = b == Cut || Ref.BoneIsChildOf(b, Cut);
			FTransform World;
			if (b == Cut && bFlat)
			{
				World = Flat * ToWorld;
			}
			else if (OutInPiece[b])
			{
				World = Fold * ToWorld;
			}
			else
			{
				World = Mesh.GetBoneTransform(b);
			}
			OutSkin[b] = InvRef[b] * FMatrix44f(World.ToMatrixWithScale());
		}
		return true;
	}

	/** The torn ends of the clothes a cut went through, round what is left of the limb (GoreMakeTornCuff). Empty: a bare limb (or
	 *  what could not be read, or BloodArt has not made the cloth's material yet): the cut then hangs its soaked rim as before. */
	void SeveredCuffs(AActor* Owner, USkeletalMeshComponent* Skin, const TArray<USkinnedMeshComponent*>& OverSkin, FName Bone, const FVector& At, const FVector& Along,
		const FVector& Front, float TableRadius, float Scale, int32 Seed, TArray<UProceduralMeshComponent*>& Out)
	{
		for (const USkinnedMeshComponent* Mesh : OverSkin)
		{
			FSeveredSleeve Sleeve;
			TArray<FMatrix44f> Skinning;
			TArray<bool> InPiece;
			if (!Mesh || Mesh == Skin || !SeveredDrawn(*Mesh) || !SeveredSleeveOf(*Mesh, Bone, Sleeve) || !SeveredBodySkinning(*Mesh, Bone, Skinning, InPiece) ||
				!SeveredMeasureOutline(*Mesh, Skinning, InPiece, At, Along, Front, 0.3f * TableRadius, 2.6f * TableRadius, Sleeve.Edge, TEXT("sleeve"), true))
			{
				continue;
			}
			if (UProceduralMeshComponent* Cuff = GoreMakeTornCuff(Owner, Skin, Skin->GetParentBone(Bone), At, Along, Front, Sleeve.Edge, Sleeve.OutCm, Sleeve.Tear,
					Sleeve.Colour, Scale, Seed + Out.Num() * 7))
			{
				Out.Add(Cuff);
			}
		}
	}

	/** Gives a severed piece's copy the morph target weights its source is drawn with now (the same skeletal mesh).
	 *  A poseable mesh runs no animation, so nothing resets them: they stay as set. */
	void SeveredCopyMorphs(const USkinnedMeshComponent& Source, USkinnedMeshComponent& Copy)
	{
		if (Source.GetSkinnedAsset() != Copy.GetSkinnedAsset())
		{
			return;
		}
		Copy.ActiveMorphTargets = Source.ActiveMorphTargets;
		Copy.MorphTargetWeights = Source.MorphTargetWeights;
		if (const USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(&Source); Skeletal && Copy.ActiveMorphTargets.IsEmpty())
		{
			// Not evaluated yet this frame (or a leader-driven mesh): from the weights set on the component itself.
			const USkeletalMesh* Asset = Cast<USkeletalMesh>(Source.GetSkinnedAsset());
			if (Asset)
			{
				const TArray<TObjectPtr<UMorphTarget>>& Morphs = Asset->GetMorphTargets();
				Copy.MorphTargetWeights.SetNumZeroed(Morphs.Num());
				for (int32 i = 0; i < Morphs.Num(); ++i)
				{
					const float W = Morphs[i] ? Skeletal->GetMorphTarget(Morphs[i]->GetFName()) : 0.0f;
					if (FMath::Abs(W) > 0.0001f)
					{
						Copy.ActiveMorphTargets.Add(Morphs[i], i);
						Copy.MorphTargetWeights[i] = W;
					}
				}
			}
		}
		Copy.MarkRenderDynamicDataDirty();
		UE_LOG(LogTemp, Log, TEXT("Severed piece: %s takes %d shape morphs from %s"), *Copy.GetName(), Copy.ActiveMorphTargets.Num(), *Source.GetName());
	}


	/** One shape of a copied mesh put on this far (the caller marks what is drawn as changed). */
	void SeveredSetMorph(USkinnedMeshComponent& Mesh, const UMorphTarget& Shape, int32 Index, float Weight)
	{
		if (!Mesh.MorphTargetWeights.IsValidIndex(Index))
		{
			Mesh.MorphTargetWeights.SetNumZeroed(Index + 1);
		}
		Mesh.MorphTargetWeights[Index] = Weight;
		if (!Mesh.ActiveMorphTargets.Contains(&Shape))
		{
			Mesh.ActiveMorphTargets.Add(&Shape, Index);
		}
	}

	/** A copied mesh's points as drawn at rest, the bone each goes with most (INDEX_NONE: not on the piece, or not drawn), and how
	 *  each bone moves them as it is posed. */
	struct FSeveredSkin
	{
		TArray<FVector3f> Ref;
		TArray<int32> Bone;
		TArray<FMatrix44f> Matrix;
	};
	bool SeveredReadSkin(const UPoseableMeshComponent& Mesh, const USkeletalMesh& Asset, FSeveredSkin& Out)
	{
		const FSkeletalMeshRenderData* Data = Asset.GetResourceForRendering();
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const TArray<FMatrix44f>& InvRef = Asset.GetRefBasesInvMatrix();
		const TArray<FTransform>& Bones = Mesh.GetComponentSpaceTransforms();
		if (Positions.GetNumVertices() == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Positions.GetNumVertices() || InvRef.Num() != Bones.Num())
		{
			return false;
		}
		SeveredShaped(Mesh, Asset, Positions, Out.Ref);
		Out.Bone.Init(INDEX_NONE, Out.Ref.Num());
		Out.Matrix.SetNum(Bones.Num());
		for (int32 B = 0; B < Bones.Num(); ++B)
		{
			Out.Matrix[B] = InvRef[B] * FMatrix44f(Bones[B].ToMatrixWithScale());
		}
		const TArray<FSkeletalMaterial>& Slots = Asset.GetMaterials();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (!const_cast<UPoseableMeshComponent&>(Mesh).IsMaterialSectionShown(Section.MaterialIndex, 0) ||
				(Slots.IsValidIndex(Section.MaterialIndex) && SeveredIsHairSlot(Slots[Section.MaterialIndex].MaterialSlotName)))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Positions.GetNumVertices(); ++V)
			{
				float Most = 0.0f;
				for (uint32 K = 0; K < Weights.GetMaxBoneInfluences(); ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
					if (W > Most && Section.BoneMap.IsValidIndex(Local) && Bones.IsValidIndex(Section.BoneMap[Local]))
					{
						Most = W;
						// (A bone that stayed behind is folded away to nothing.)
						Out.Bone[static_cast<int32>(V)] = Bones[Section.BoneMap[Local]].GetScale3D().GetAbsMin() > 0.05 ? Section.BoneMap[Local] : INDEX_NONE;
					}
				}
			}
		}
		return true;
	}

	/** How far a severed limb's elbow or knee hangs bent at rest: a dead limb is never quite straight. */
	constexpr double SeveredRelaxRad = 0.38;

	/** The axis an elbow or a knee bends about, in its own space, as the skeleton was made (never quite straight, so it says
	 *  which way is a bend and not a break). Zero for every other bone, and where it can't be told. */
	FVector SeveredBendAxis(const FReferenceSkeleton& Skeleton, int32 Index)
	{
		const FString Name = Skeleton.GetBoneName(Index).ToString();
		const TCHAR* End = Name == TEXT("lowerarm_l") ? TEXT("hand_l") : Name == TEXT("lowerarm_r") ? TEXT("hand_r") : Name == TEXT("calf_l") ? TEXT("foot_l")
			: Name == TEXT("calf_r") ? TEXT("foot_r") : nullptr;
		const int32 Tip = End ? Skeleton.FindBoneIndex(End) : INDEX_NONE;
		if (Tip == INDEX_NONE || Skeleton.GetParentIndex(Tip) != Index)
		{
			return FVector::ZeroVector;
		}
		const FTransform& Local = Skeleton.GetRefBonePose()[Index];
		const FVector Before = Local.GetRotation().UnrotateVector(Local.GetLocation()).GetSafeNormal();
		const FVector After = Skeleton.GetRefBonePose()[Tip].GetLocation().GetSafeNormal();
		const FVector Axis = FVector::CrossProduct(Before, After);
		return Axis.Size() > 0.02 ? Axis.GetSafeNormal() : FVector::ZeroVector;
	}

	/** The component whose pose a mesh shows: itself, or the top of its leader chain. */
	const USkinnedMeshComponent* SeveredPoseOf(const USkinnedMeshComponent* Mesh)
	{
		for (int32 Guard = 0; Guard < 8; ++Guard)
		{
			const USkinnedMeshComponent* Leader = Mesh->LeaderPoseComponent.Get();
			if (!Leader)
			{
				break;
			}
			Mesh = Leader;
		}
		return Mesh;
	}
}

ASeveredPieceActor::ASeveredPieceActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ASeveredPieceActor::Throw(const FVector& InVelocity, const FRotator& InSpin, float InRadius)
{
	Velocity = InVelocity;
	Spin = InSpin;
	Radius = InRadius;
	bAtRest = false;
}

void ASeveredPieceActor::Hold()
{
	if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()); Loose && Loose->Holds(LooseId))
	{
		Loose->Release(LooseId);
	}
	LooseId = 0;
	bHeld = true;
	bAtRest = false;
	Velocity = FVector::ZeroVector;
	Spin = FRotator::ZeroRotator;
}

void ASeveredPieceActor::Release(const FVector& InVelocity, const FRotator& InSpin)
{
	bHeld = false;
	bAtRest = false;
	Velocity = InVelocity;
	Spin = InSpin;
}

void ASeveredPieceActor::AddBone(UPoseableMeshComponent* Mesh, FName Bone, FName Parent, const FTransform& Rest)
{
	LimpBones.Add({Mesh, Bone, Parent, Rest});
}

void ASeveredPieceActor::Push(const FVector& DeltaVelocity, const FVector& At)
{
	if (bHeld || DeltaVelocity.IsNearlyZero())
	{
		return;
	}
	if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()); Loose && Loose->Holds(LooseId))
	{
		Loose->Knock(LooseId, DeltaVelocity, At);
		bAtRest = false;
		++Pushes;
		return;
	}
	Velocity += DeltaVelocity;
	// An off-centre knock spins it: the turn axis is across the knock and the arm from the middle to where it was struck.
	const FVector Arm = At - GetActorLocation();
	const FVector Axis = FVector::CrossProduct(Arm, DeltaVelocity);
	const float Scale = FMath::Clamp(static_cast<float>(DeltaVelocity.Size()) / 300.0f, 0.2f, 2.0f);
	const FVector Local = GetActorQuat().UnrotateVector(Axis.GetSafeNormal()) * 540.0f * Scale;
	Spin += FRotator(Local.Y, Local.Z, Local.X);
	bAtRest = false;
	++Pushes;
}

float ASeveredPieceActor::MeasureSkinLengthCm(int32& OutVertices) const
{
	TArray<FVector> Points;
	GetSkinPoints(Points, 1);
	OutVertices = Points.Num();
	return Points.IsEmpty() ? -1.0f : static_cast<float>(FBox(Points).GetSize().GetMax());
}

void ASeveredPieceActor::GetSkinPoints(TArray<FVector>& Out, int32 Stride, TArray<FName>* OutBones) const
{
	for (const TObjectPtr<UPoseableMeshComponent>& Held : Meshes)
	{
		UPoseableMeshComponent* Mesh = Held.Get();
		const USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			continue;
		}
		FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const TArray<FTransform>& Bones = Mesh->GetComponentSpaceTransforms();
		if (Positions.GetNumVertices() == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Positions.GetNumVertices() ||
			InvRef.Num() != Bones.Num())
		{
			continue;
		}
		// Each bone's skinning matrix as the piece is posed now (reference pose to component space).
		TArray<FMatrix44f> Skin;
		Skin.SetNum(Bones.Num());
		for (int32 b = 0; b < Bones.Num(); ++b)
		{
			Skin[b] = InvRef[b] * FMatrix44f(Bones[b].ToMatrixWithScale());
		}
		const FTransform ToWorld = Mesh->GetComponentTransform();
		const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		// With its shapes: an animal's head, a giant's arm and an open mouth are all shapes on the one body.
		TArray<FVector3f> Shaped;
		SeveredShaped(*Mesh, *Asset, Positions, Shaped);
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			const int32 Material = Section.MaterialIndex;
			if (!Mesh->IsMaterialSectionShown(Material, 0) || (Slots.IsValidIndex(Material) && (SeveredIsHairSlot(Slots[Material].MaterialSlotName) || SeveredIsFurSlot(Slots[Material].MaterialSlotName))))
			{
				continue;
			}
			const FName Slot = Slots.IsValidIndex(Material) ? Slots[Material].MaterialSlotName : NAME_None;
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Positions.GetNumVertices(); V += static_cast<uint32>(FMath::Max(1, Stride)))
			{
				if (SeveredIsWhisker(Lod.StaticVertexBuffers.StaticMeshVertexBuffer, Slot, V))
				{
					continue;
				}
				const FVector3f Ref = Shaped[V];
				FVector3f Sum = FVector3f::ZeroVector;
				float Total = 0.0f;
				float Most = 0.0f;
				int32 MostBone = 0;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const uint32 Local = Weights.GetBoneIndex(V, K);
					if (W <= 0.0f || static_cast<int32>(Local) >= Section.BoneMap.Num() || !Skin.IsValidIndex(Section.BoneMap[Local]))
					{
						continue;
					}
					Sum += FVector3f(Skin[Section.BoneMap[Local]].TransformPosition(Ref)) * W;
					Total += W;
					if (W > Most)
					{
						Most = W;
						MostBone = Section.BoneMap[Local];
					}
				}
				if (Total > 0.0f)
				{
					if (OutBones)
					{
						OutBones->Add(Mesh->GetBoneName(MostBone));
					}
					Out.Add(ToWorld.TransformPosition(FVector(Sum / Total)));
				}
			}
		}
	}
}

void ASeveredPieceActor::Land(const FVector& At)
{
	// It leaves blood where it first comes down, and drips from its open end for a while.
	bLanded = true;
	if (CutEnd)
	{
		SeveredDrip(GetWorld(), CutEnd->GetComponentLocation(), CutEnd->GetUpVector(), nullptr, GSeveredDripSeconds.GetValueOnGameThread() * 0.4f);
	}
	if (UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>(); Blood && Blood->IsReady())
	{
		FBloodHit Hit;
		Hit.At = At;
		Hit.Direction = FVector(Velocity.X * 0.3, Velocity.Y * 0.3, -200.0);
		Hit.Kind = EBloodWound::Blunt;
		Hit.Damage = 8.0f;
		Hit.Force = 0.4f;
		Blood->AddHit(Hit);
	}
}

UPoseableMeshComponent* ASeveredPieceActor::FindMeshWith(FName Bone) const
{
	for (const FBone& One : LimpBones)
	{
		if (One.Name == Bone && One.Mesh.IsValid())
		{
			return One.Mesh.Get();
		}
	}
	return nullptr;
}

uint32 ASeveredPieceActor::TakeLimp(ULooseSubsystem& Loose)
{
	const FTransform ToOwn = GetActorTransform().Inverse();
	// One skeleton for all its meshes (the skin's, a sleeve's, a glove's have the same names): each bone once, where it stands.
	std::vector<colony::loose::Bone> Skeleton;
	TMap<FName, int32> Known;
	for (const FBone& One : LimpBones)
	{
		const UPoseableMeshComponent* Mesh = One.Mesh.Get();
		if (!Mesh || Known.Contains(One.Name))
		{
			continue;
		}
		const int32* Up = Known.Find(One.Parent);
		colony::loose::Bone Bone;
		Bone.name = TCHAR_TO_UTF8(*One.Name.ToString());
		Bone.parent = Up ? *Up : Skeleton.empty() ? -1 : 0;
		const FVector At = ToOwn.TransformPosition(Mesh->GetComponentTransform().TransformPosition(One.Rest.GetLocation())) * 0.01;
		Bone.at = {static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z)};
		Known.Add(One.Name, static_cast<int32>(Skeleton.size()));
		Skeleton.push_back(std::move(Bone));
	}
	if (Skeleton.empty())
	{
		return Loose.Take(this, colony::loose::Kind::Flesh, 0.0f, Velocity, Spin);
	}
	FindSlack(Loose);
	TArray<FVector> Points;
	TArray<FName> Of;
	GetSkinPoints(Points, 3, &Of);
	if (const UProceduralMeshComponent* End = Cast<UProceduralMeshComponent>(CutEnd))
	{
		// Its raw end bulges out past the skin: it lies on that too.
		UProceduralMeshComponent* Read = const_cast<UProceduralMeshComponent*>(End);  // (its reader isn't const)
		for (int32 Section = 0; Section < Read->GetNumSections(); ++Section)
		{
			const FProcMeshSection* Made = Read->GetProcMeshSection(Section);
			for (int32 V = 0; Made && V < Made->ProcVertexBuffer.Num(); V += 3)
			{
				Points.Add(End->GetComponentTransform().TransformPosition(Made->ProcVertexBuffer[V].Position));
				Of.Add(NAME_None);
			}
		}
	}
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		const int32* Bone = Known.Find(Of[I]);
		const FVector P = ToOwn.TransformPosition(Points[I]) * 0.01;
		Skeleton[static_cast<size_t>(Bone ? *Bone : 0)].skin.push_back({static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z)});
	}
	TArray<int32> PartOf;
	const uint32 Id = Loose.TakeJointed(this, Skeleton, colony::loose::Kind::Flesh, 0.0f, Velocity, Spin, PartOf);
	if (Id == 0)
	{
		return 0;
	}
	Hinges.Reset();
	TMap<FName, FTransform> RestOf;
	const UPoseableMeshComponent* Last = nullptr;
	for (FBone& One : LimpBones)
	{
		if (One.Mesh.Get() != Last)
		{
			RestOf.Reset();
			Last = One.Mesh.Get();
		}
		const int32* Bone = Known.Find(One.Name);
		const int32* Up = Known.Find(One.Parent);
		One.Part = Bone && PartOf.IsValidIndex(*Bone) ? PartOf[*Bone] : 0;
		One.ParentPart = Up && PartOf.IsValidIndex(*Up) ? PartOf[*Up] : 0;
		RestOf.Add(One.Name, One.Rest);
		if (const FTransform* Above = RestOf.Find(One.Parent); Above && One.Part != One.ParentPart)
		{
			One.ParentRest = *Above;
			Hinges.Add(One);
		}
	}
	LooseId = Id;
	HangSlack(Loose, [&](FName Name)
	{
		const int32* Bone = Known.Find(Name);
		return Bone && PartOf.IsValidIndex(*Bone) ? PartOf[*Bone] : 0;
	});
	return Id;
}

void ASeveredPieceActor::FindSlack(const ULooseSubsystem& Loose)
{
	Slack.Reset();
	SlackShown.Reset();
	const colony::loose::Rules& Rules = Loose.GetRules();
	for (const TObjectPtr<UPoseableMeshComponent>& Held : Meshes)
	{
		UPoseableMeshComponent* Mesh = Held.Get();
		const USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
		if (!Asset || Bit != colony::kSeveredHead)
		{
			continue;
		}
		// The face it died with lets go: whatever held its mouth and tongue.
		for (const TPair<const UMorphTarget*, int32>& Active : Mesh->ActiveMorphTargets)
		{
			const FString Name = Active.Key ? Active.Key->GetName() : FString();
			const bool bFace = Name.StartsWith(TEXT("Face_AK_")) || Name.StartsWith(TEXT("Face_MH_")) || Name.StartsWith(TEXT("Face_MR_")) || Name.StartsWith(TEXT("Kin"));
			if (bFace && Mesh->MorphTargetWeights.IsValidIndex(Active.Value) && (Name.Contains(TEXT("_jaw")) || Name.Contains(TEXT("_mouth")) ||
				Name.Contains(TEXT("_tongue")) || Name.StartsWith(TEXT("KinTongue")) || Name.StartsWith(TEXT("KinEarBack"))))
			{
				Mesh->MorphTargetWeights[Active.Value] = 0.0f;
			}
		}
		const TArray<TObjectPtr<UMorphTarget>>& Morphs = Asset->GetMorphTargets();
		for (int32 I = 0; I < Morphs.Num(); ++I)
		{
			const FName Name = Morphs[I] ? Morphs[I]->GetFName() : NAME_None;
			const FString Text = Name.ToString();
			FSlackShape One;
			One.Mesh = Mesh;
			One.Shape = Morphs[I];
			One.Index = I;
			if (Name == FName(KinTongueReach.Morph))
			{
				One.Kind = colony::loose::hangWay(TCHAR_TO_UTF8(KinTongueHang.Morph), Rules);
				One.bEases = true;
			}
			else
			{
				One.Kind = colony::loose::hangWay(TCHAR_TO_UTF8(*Text), Rules);
			}
			// A mouth has its opening made three times over (ARKit's, MetaHuman's two), and once more for each animal: the first, and its own.
			const bool bOther = Text.Contains(TEXT("jaw")) && !Text.StartsWith(TEXT("Face_AK_")) && Name != KinJaw;
			if (One.Kind[0] < 0 || bOther)
			{
				continue;
			}
			One.Scale = Name == KinJaw ? KinJawWeight : 1.0f;
			if (One.Scale > 0.01f)
			{
				Slack.Add(One);
			}
		}
	}
	// Measured with the mouth no further open than it ever hangs, the tongue in it and the ears laid back: what it lies on is there
	// however they swing.
	for (const FSlackShape& One : Slack)
	{
		const colony::loose::HangKind& Kind = Rules.hangs[static_cast<size_t>(One.Kind[0])];
		const float On = Kind.name == "jaw" ? Kind.ways[static_cast<size_t>(One.Kind[1])].low : Kind.on.empty() ? 1.0f : 0.0f;
		SeveredSetMorph(*One.Mesh, *One.Shape, One.Index, On * One.Scale);
	}
}

void ASeveredPieceActor::HangSlack(ULooseSubsystem& Loose, const TFunctionRef<int32(FName)>& PartOf)
{
	const FTransform ToOwn = GetActorTransform().Inverse();
	const auto Metres = [](const FVector& V) { return colony::loose::V3{static_cast<float>(V.X * 0.01), static_cast<float>(V.Y * 0.01), static_cast<float>(V.Z * 0.01)}; };
	JawOf = TongueHangs = TongueLolls = {-1, 0};
	bTongue = false;
	for (const FSlackShape& One : Slack)
	{
		if (UPoseableMeshComponent* Mesh = One.Mesh.Get())
		{
			SeveredSetMorph(*Mesh, *One.Shape, One.Index, 0.0f);  // (its points are taken with none of them on)
		}
	}
	bSlackShown = false;
	// Each way of each hang: the mesh that shows most of it, and the point there that goes farthest.
	std::vector<colony::loose::ShapeMove> Shapes;
	TArray<std::array<int, 2>> ShapeKind;
	bool bJaw = false;
	std::array<int, 2> JawKind{-1, 0};
	TArray<FVector3f> Goes;
	for (const FSlackShape& First : Slack)
	{
		if (ShapeKind.Contains(First.Kind))
		{
			continue;
		}
		ShapeKind.Add(First.Kind);
		colony::loose::ShapeMove Best;
		double Most = 0.0;
		for (const TObjectPtr<UPoseableMeshComponent>& Held : Meshes)
		{
			UPoseableMeshComponent* Mesh = Held.Get();
			const USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
			FSeveredSkin Skin;
			if (!Asset || !SeveredReadSkin(*Mesh, *Asset, Skin))
			{
				continue;
			}
			Goes.Init(FVector3f::ZeroVector, Skin.Ref.Num());
			TArray<FVector3f> Eased;
			for (const FSlackShape& One : Slack)
			{
				if (One.Mesh.Get() != Mesh || One.Kind != First.Kind || One.Shape->GetMorphLODModels().Num() == 0)
				{
					continue;
				}
				if (One.bEases)
				{
					Eased.Init(FVector3f::ZeroVector, Skin.Ref.Num());
				}
				for (const FMorphTargetDelta& Delta : One.Shape->GetMorphLODModels()[0].Vertices)
				{
					if (static_cast<int32>(Delta.SourceIdx) < Goes.Num())
					{
						Goes[Delta.SourceIdx] += Delta.PositionDelta * (One.bEases ? -1.0f : One.Scale);
						if (One.bEases)
						{
							Eased[Delta.SourceIdx] = Delta.PositionDelta;
						}
					}
				}
			}
			int32 Tip = INDEX_NONE;
			double Far = 0.04;
			for (int32 V = 0; V < Goes.Num(); ++V)
			{
				if (Skin.Bone[V] != INDEX_NONE && Goes[V].SizeSquared() > Far)
				{
					Far = Goes[V].SizeSquared();
					Tip = V;
				}
			}
			if (Tip == INDEX_NONE)
			{
				continue;
			}
			const FTransform Posed = FTransform(FMatrix(Skin.Matrix[Skin.Bone[Tip]])) * Mesh->GetComponentTransform() * ToOwn;
			if (Far > Most)
			{
				Most = Far;
				Best.name = TCHAR_TO_UTF8(*First.Shape->GetName());
				Best.tip = Metres(Posed.TransformPosition(FVector(Skin.Ref[Tip] + (Eased.IsEmpty() ? FVector3f::ZeroVector : Eased[Tip]))));
				Best.moves = Metres(Posed.TransformVector(FVector(Goes[Tip])));
				Best.part = PartOf(Mesh->GetBoneName(Skin.Bone[Tip]));
				Best.skin.clear();
				for (int32 V = 0; V < Goes.Num() && Eased.IsEmpty(); ++V)
				{
					if (Skin.Bone[V] == Skin.Bone[Tip] && Goes[V].SizeSquared() > 0.25 * Far)
					{
						Best.skin.push_back({Metres(Posed.TransformPosition(FVector(Skin.Ref[V]))), Metres(Posed.TransformVector(FVector(Goes[V])))});
					}
				}
			}
			if (Loose.GetRules().hangs[static_cast<size_t>(First.Kind[0])].name != "jaw")
			{
				continue;
			}
			bJaw = true;
			JawKind = First.Kind;
			if (Tongue.IsMade() || Slack.ContainsByPredicate([&](const FSlackShape& One) { return !Loose.GetRules().hangs[static_cast<size_t>(One.Kind[0])].on.empty(); }))
			{
				continue;  // it has a tongue of its own, or got one the last time it was taken in
			}
			// None of its own: one laid on its lower teeth, in the space the body was made in (it looks along Y there, upright).
			std::vector<goreshape::V3> Jaw;
			for (int32 V = 0; V < Goes.Num(); ++V)
			{
				if (Skin.Bone[V] != INDEX_NONE && Goes[V].SizeSquared() > 0.25 * Far)
				{
					Jaw.push_back(goreshape::V3(Skin.Ref[V].X, Skin.Ref[V].Y, Skin.Ref[V].Z));
				}
			}
			const FVector JawGoes(Goes[Tip]);
			if (Tongue.Make(this, Jaw, FVector::YAxisVector, FVector::ZAxisVector, Posed, static_cast<int32>(GetUniqueID()), [&JawGoes](const FVector&) { return JawGoes; }))
			{
				Tongue.GetMesh()->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, Mesh->GetBoneName(Skin.Bone[Tip]));
				TongueBone = Mesh->GetBoneName(Skin.Bone[Tip]);
			}
		}
		Shapes.push_back(std::move(Best));
	}
	if (!bJaw)
	{
		return;
	}
	const size_t Own = Shapes.size();
	Tongue.AddShapes(Shapes, PartOf(TongueBone));
	const colony::loose::Hangs What = colony::loose::readHangs(Shapes, Loose.GetRules());
	for (FSlackShape& One : Slack)
	{
		One.Of = What.of[static_cast<size_t>(ShapeKind.Find(One.Kind))];
		bTongue |= !Loose.GetRules().hangs[static_cast<size_t>(One.Kind[0])].on.empty();
	}
	JawOf = What.of[static_cast<size_t>(ShapeKind.Find(JawKind))];
	if (Tongue.IsMade())
	{
		TongueHangs = What.of[Own];
		TongueLolls = What.of[Own + 1];
		bTongue = true;
	}
	Loose.Hang(LooseId, What);
}

void ASeveredPieceActor::ShowSlack(const ULooseSubsystem& Loose)
{
	if (JawOf[0] < 0)
	{
		return;
	}
	JawOn = Loose.GetHung(LooseId, JawOf, 0.0f);
	TArray<TWeakObjectPtr<UPoseableMeshComponent>, TInlineAllocator<4>> Touched;
	SlackShown.SetNumZeroed(Slack.Num());
	for (int32 I = 0; I < Slack.Num(); ++I)
	{
		const FSlackShape& One = Slack[I];
		UPoseableMeshComponent* Mesh = One.Mesh.Get();
		const float On = Loose.GetHung(LooseId, One.Of, 0.0f);
		const float Put = One.bEases ? 1.0f - FMath::Clamp(On, 0.0f, 1.0f) : On * One.Scale;
		if (Mesh && (FMath::Abs(Put - SlackShown[I]) > 0.003f || !bSlackShown))
		{
			SlackShown[I] = Put;
			SeveredSetMorph(*Mesh, *One.Shape, One.Index, Put);
			Touched.AddUnique(Mesh);
		}
	}
	bSlackShown = true;
	for (const TWeakObjectPtr<UPoseableMeshComponent>& Mesh : Touched)
	{
		Mesh->MarkRenderDynamicDataDirty();
	}
	Tongue.Show(JawOn, Loose.GetHung(LooseId, TongueHangs, 0.3f), Loose.GetHung(LooseId, TongueLolls, 0.0f));
}

void ASeveredPieceActor::BendJoints(const ULooseSubsystem& Loose)
{
	for (int32 I = 0; I < Hinges.Num(); ++I)
	{
		const FBone& Hinge = Hinges[I];
		UPoseableMeshComponent* Mesh = Hinge.Mesh.Get();
		const int32 Index = Mesh ? Mesh->GetBoneIndex(Hinge.Name) : INDEX_NONE;
		FTransform Part;
		FTransform Above;
		if (Index == INDEX_NONE || !Mesh->BoneSpaceTransforms.IsValidIndex(Index) || !Loose.GetPartMove(LooseId, Hinge.Part, Part) ||
			!Loose.GetPartMove(LooseId, Hinge.ParentPart, Above))
		{
			continue;
		}
		// Both bones as the piece was made, moved with their parts in the piece's own space, back in the mesh's: only the way the one
		// stands on the other is set, all below it follows.
		const FTransform Own = Mesh->GetRelativeTransform();
		const FTransform Now = (Hinge.Rest * Own * Part).GetRelativeTransform(Own);
		const FTransform Under = (Hinge.ParentRest * Own * Above).GetRelativeTransform(Own);
		Mesh->BoneSpaceTransforms[Index] = Now.GetRelativeTransform(Under);
		if (I + 1 == Hinges.Num() || Hinges[I + 1].Mesh != Hinge.Mesh)
		{
			// (The mesh's own call for the last of them, so that it knows it has been posed again.)
			Mesh->SetBoneTransformByName(Hinge.Name, Now, EBoneSpaces::ComponentSpace);
		}
	}
}

void ASeveredPieceActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHeld)
	{
		return;
	}
	if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
	{
		// Moved by the one rule for loose things (docs/design/loose-things.md): this only bleeds as it lands.
		if (!Loose->Holds(LooseId))
		{
			if (LooseId != 0)
			{
				LooseId = 0;  // forgotten (too many lie about): it stays as it lies until something pushes it
				bAtRest = true;
			}
			if (!bAtRest)
			{
				LooseId = TakeLimp(*Loose);
			}
		}
		if (LooseId != 0)
		{
			if (!bLanded && Loose->TakeStrike(LooseId) > 40.0f)
			{
				Land(GetActorLocation());
			}
			const bool bWasAtRest = bAtRest;
			bAtRest = Loose->IsStill(LooseId);
			if (!bAtRest || !bWasAtRest)
			{
				BendJoints(*Loose);
			}
			ShowSlack(*Loose);  // (its jaw and tongue swing on for a moment after it lies)
			return;
		}
	}
	LooseId = 0;
	if (bAtRest)
	{
		return;
	}
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const float Step = FMath::Min(DeltaSeconds, 0.05f);
	Velocity.Z -= SeveredGravity * Step;
	FVector At = GetActorLocation() + Velocity * Step;
	const FVector Here = (At - Bridge->GetWorldOrigin()) / 100.0;
	const float Floor = static_cast<float>(Bridge->SimToWorld(static_cast<float>(Here.X), static_cast<float>(Here.Y), 0).Z) + Radius;
	if (At.Z <= Floor)
	{
		At.Z = Floor;
		if (!bLanded)
		{
			Land(At);
		}
		if (Velocity.Z < 0.0f)
		{
			Velocity.Z = -Velocity.Z * SeveredBounce;
		}
		Velocity.X *= SeveredGrip;
		Velocity.Y *= SeveredGrip;
		Spin = Spin * SeveredGrip;
		if (Velocity.Size() < SeveredRestSpeed)
		{
			bAtRest = true;
			Velocity = FVector::ZeroVector;
		}
	}
	FQuat Turned = (GetActorQuat() * (Spin * Step).Quaternion()).GetNormalized();
	if (bLanded && !LimbAxis.IsNearlyZero())
	{
		// Once it has touched the ground a limb falls over towards lying flat (quickly; flat when it stops).
		const FVector Now = Turned.RotateVector(LimbAxis);
		const FVector Flat = FVector(Now.X, Now.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FQuat Down = FQuat::FindBetweenNormals(Now, Flat);
		Turned = (FQuat::Slerp(FQuat::Identity, Down, bAtRest ? 1.0f : FMath::Clamp(Step * 8.0f, 0.0f, 1.0f)) * Turned).GetNormalized();
	}
	SetActorLocationAndRotation(At, Turned);
}

// ---------------------------------------------------------------------------
// The pawn's side (declared in PawnActor.h).

bool ASimPawnActor::IsGrownPart(const USceneComponent* Part) const
{
	const USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Part);
	return Mesh && MakeHumanMesh && Mesh->GetOwner() == this && Mesh->GetAttachParent() == MakeHumanMesh.Get() &&
		!WornMeshes.ContainsByPredicate([Mesh](const TObjectPtr<UMeshComponent>& Worn) { return Worn.Get() == Mesh; }) &&
		!LimbMeshes.ContainsByPredicate([Mesh](const TObjectPtr<USkeletalMeshComponent>& Limb) { return Limb.Get() == Mesh; }) &&
		!StumpEnds.ContainsByPredicate([Mesh](const TWeakObjectPtr<USkeletalMeshComponent>& End) { return End.Get() == Mesh; });
}

void ASimPawnActor::GetGrownParts(TArray<USkeletalMeshComponent*>& Out) const
{
	if (!MakeHumanMesh)
	{
		return;
	}
	for (const TObjectPtr<USceneComponent>& Child : MakeHumanMesh->GetAttachChildren())
	{
		if (IsGrownPart(Child.Get()))
		{
			Out.Add(CastChecked<USkeletalMeshComponent>(Child.Get()));
		}
	}
}

FLinearColor ASimPawnActor::GetSkinColour() const
{
	if (Kin.Kin > 0)
	{
		// (the kin's colours are kept as seen; scales tear off with the skin they are, under fur it is the skin itself)
		return FLinearColor::FromSRGBColor((Kins[Kin.Kin].bScales ? Kin.Base : Kin.Skin).ToFColor(false));
	}
	if (Race > 0)
	{
		return RaceSkin;
	}
	return HasLooks() ? GetLooks().Skin : FLinearColor(0.45f, 0.26f, 0.2f);
}

void ASimPawnActor::KeepLimbSizes(FName Bone)
{
	const USkeletalMeshComponent* Mesh = GetDecalMesh();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const int32 Cut = Asset ? Asset->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
	const TArray<FTransform>* Now = Asset ? &Mesh->GetComponentSpaceTransforms() : nullptr;
	if (Cut == INDEX_NONE || Now->Num() != Asset->GetRefSkeleton().GetNum() || (*Now)[Cut].GetScale3D().GetAbsMin() < 0.1)
	{
		return;  // folded away already: what was kept then stands
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const auto Sound = [](double Value) { return Value > 0.4 && Value < 2.5 ? static_cast<float>(Value) : 1.0f; };
	for (int32 i = Cut; i < Ref.GetNum(); ++i)
	{
		if (i != Cut && !Ref.BoneIsChildOf(i, Cut))
		{
			continue;
		}
		const FVector Scale = (*Now)[i].GetScale3D();
		if (Scale.GetAbsMin() < 0.1)
		{
			continue;  // a forearm lost before its arm
		}
		const int32 Up = Ref.GetParentIndex(i);
		const double Rest = Ref.GetRefBonePose()[i].GetLocation().Size();
		const double Long = i != Cut && Up != INDEX_NONE && Rest > 0.5 ? FVector::Dist((*Now)[i].GetLocation(), (*Now)[Up].GetLocation()) / Rest : 1.0;
		SeveredLimbSizes.Add(Ref.GetBoneName(i), FVector4f(Sound(Scale.X), Sound(Scale.Y), Sound(Scale.Z), Sound(Long)));
	}
}

void ASimPawnActor::ApplySevered(uint16 Bits)
{
	// The trunk burst (sneed, 2026-11-22: overkill carries until the corpse is fully gibbed): the body goes a couple of
	// frames on, after the limbs and head that came off with it have been copied into their pieces from the drawn body.
	if ((Bits & colony::kSeveredTrunk) != 0 && !bGibHidden && !bGibPending)
	{
		bGibPending = true;
		GibHideFrames = 3;
	}
	if (bGibPending && !bGibHidden && --GibHideFrames <= 0)
	{
		HideGibbedBody();
	}
	// A limb the sim no longer counts as gone on a living body: an artificial one was fitted where it was lost (the sim's
	// severed() skips a lost part with a part fitted on it; docs/design/artificial-limbs.md). Folded back out.
	constexpr uint16 LimbBits = colony::kSeveredLeftForearm | colony::kSeveredLeftArm | colony::kSeveredRightForearm | colony::kSeveredRightArm |
		colony::kSeveredLeftLowerLeg | colony::kSeveredLeftLeg | colony::kSeveredRightLowerLeg | colony::kSeveredRightLeg;
	if (const uint16 Back = static_cast<uint16>(SeveredShown & ~Bits & LimbBits); Back != 0 && (Bits & colony::kSeveredTrunk) == 0)
	{
		RestoreSevered(Back);
	}
	const uint16 Fresh = static_cast<uint16>(Bits & ~SeveredShown);
	if (Fresh == 0)
	{
		return;
	}
	SeveredShown = static_cast<uint16>(SeveredShown | Fresh);
	if ((Fresh & colony::kSeveredWings) != 0)
	{
		ApplyTornWings(Fresh);
	}
	TArray<USkinnedMeshComponent*> Skinned;
	SeveredSkinned(*this, Skinned);
	// What lies over the skin at a cut: clothes, never the body's own fur, tail or scales (a bare furry arm has no torn sleeve).
	TArray<USkinnedMeshComponent*> OverSkin = Skinned;
	OverSkin.RemoveAll([this](const USkinnedMeshComponent* Mesh) { return IsGrownPart(Mesh); });
	TInlineComponentArray<USceneComponent*> Parts;
	GetComponents(Parts);
	if (MetaHuman)
	{
		TInlineComponentArray<USceneComponent*> More;
		MetaHuman->GetComponents(More);
		Parts.Append(More);
	}
	for (uint16 Bit = 1; Bit != 0 && Bit <= colony::kSeveredHead; Bit = static_cast<uint16>(Bit << 1))
	{
		FName Bone;
		FName End;
		if ((Fresh & Bit) == 0 || !SeveredBones(Bit, Bone, End))
		{
			continue;
		}
		KeepLimbSizes(Bone);
		// Each mesh folds the bone and all below it into the cut: the limb is gone and the hole closes on a point.
		// Only a mesh that shows another's pose (clothes, a MetaHuman body) or the mannequin can hide a bone: hiding
		// drops the bone from the pose, and a mesh with an animation of its own that still uses it then reads bone -1
		// (the crash on dressed bodies). The MakeHuman body folds the bone in its own animation; any other such mesh
		// (a MetaHuman face) goes whole with the head and otherwise stays.
		for (USkinnedMeshComponent* Mesh : Skinned)
		{
			if (!Mesh || Mesh->GetBoneIndex(Bone) == INDEX_NONE)
			{
				continue;
			}
			if (Mesh == Body.Get() || Mesh->LeaderPoseComponent.IsValid())
			{
				Mesh->HideBoneByName(Bone, PBO_None);
			}
			else if (Mesh == MakeHumanMesh.Get())
			{
				if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()))
				{
					TArray<FName> Gone = Anim->GetSeveredBones();
					Gone.AddUnique(Bone);
					Anim->SetSeveredBones(Gone);
				}
			}
			else if (Bit == colony::kSeveredHead && SeveredDrawn(*Mesh))
			{
				// Only what is really drawn (SeveredDrawn: the actor too). The MetaHuman under a MakeHuman body is hidden as a
				// whole actor while its face keeps its own visible flag: that face, posed where the body once stood, went
				// into the head's piece and was stretched from the stump up to it as a long pink and white tube.
				SeveredHidden.Add(Mesh);
				Mesh->SetVisibility(false, true);
			}
		}
		// The open stump (skin rim, fat, muscle, bone) over the flat end, on the bone above the cut, and blood that keeps
		// dripping from it for a couple of minutes.
		USkeletalMeshComponent* Skin = GetDecalMesh();
		if (!Skin || Skin->GetBoneIndex(Bone) == INDEX_NONE)
		{
			Skin = Body;
		}
		// The body's own authored stump end where it has one (sneed 2026-12-09: rounded, fitted to the joint, with its bone
		// end), else the procedural cap.
		if (USkeletalMeshComponent* AuthoredEnd = MakeStumpEnd(Bit))
		{
			SeveredStumps.FindOrAdd(Bit).Add(AuthoredEnd);
			++SeveredCaps;
			FVector EndAt;
			FVector EndAlong;
			FVector EndFront;
			if (Skin && Skin->GetBoneIndex(Bone) != INDEX_NONE && SeveredCutFrame(*Skin, Bone, EndAt, EndAlong, EndFront))
			{
				SeveredDrip(GetWorld(), EndAt, EndAlong, Skin, GSeveredDripSeconds.GetValueOnGameThread());
				SeveredSoak(GetWorld(), Skin, EndAt, EndAlong, SeveredCapRadius(Bit) * GetBodyScale() * SeveredGirth(Skin, Bone, SeveredCapRadius(Bit)), Thing);
				// Its wound torn afresh for this cut (GoreCutShapes.h), on the end's own edge and over its own face: no two cuts
				// alike. The authored wound, the same on everyone, is then left out; its collar of skin stays.
				TArray<UProceduralMeshComponent*> Cuffs;
				if (Bit != colony::kSeveredHead)
				{
					SeveredCuffs(this, Skin, OverSkin, Bone, EndAt, EndAlong, EndFront, SeveredCapRadius(Bit) * GetBodyScale() * SeveredGirth(Skin, Bone, SeveredCapRadius(Bit)),
						GetBodyScale(), static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 37u + Bit), Cuffs);
				}
				for (UProceduralMeshComponent* Cuff : Cuffs)
				{
					SeveredStumps.FindOrAdd(Bit).Add(Cuff);
				}
				FGoreOutline Edge;
				TArray<int32> WoundSlots;
				if (SeveredReadEnd(*AuthoredEnd, EndAt, EndAlong, EndFront, Edge, WoundSlots))
				{
					if (UProceduralMeshComponent* Torn = GoreMakeStump(this, Skin, Skin->GetParentBone(Bone), EndAt, EndAlong, EndFront, SeveredCapRadius(Bit) * GetBodyScale(),
							SeveredStumpKind(Bit), GetSkinColour(), static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 31u + Bit), 1.0f, 0.0f, &Edge))
					{
						SeveredStumps.FindOrAdd(Bit).Add(Torn);
						for (const int32 Slot : WoundSlots)
						{
							for (int32 LodIndex = 0; LodIndex < AuthoredEnd->GetNumLODs(); ++LodIndex)
							{
								AuthoredEnd->ShowMaterialSection(Slot, MAX_int32, false, LodIndex);  // by slot: UpdateSmoothOutline
							}
						}
					}
				}
			}
		}
		else
		{
			FVector At;
			FVector Along;
			FVector Front;
			float BodyOpening = -1.0f;
			float BodySkin = -1.0f;
			const float Table = SeveredCapRadius(Bit) * GetBodyScale() * SeveredGirth(Skin, Bone, SeveredCapRadius(Bit));
			const float BodyDome = SeveredDome(OverSkin, Bone, false, Table * GSeveredStumpScale.GetValueOnGameThread(), BodyOpening, BodySkin);
			const float CapRadius = SeveredFitFace(Table * GSeveredStumpScale.GetValueOnGameThread(), BodySkin);
			UE_LOG(LogTemp, Log, TEXT("Severed 0x%x: body side bulges %.1f cm past the cut (cap radius %.1f cm)"), Bit, BodyDome, CapRadius);
			// The skin's own edge where it is cut, which the face fits flush (sneed 2026-11-27: a seamless cover, not a slab).
			FGoreOutline BodyOutline;
			const bool bFrame = Skin && Skin->GetBoneIndex(Bone) != INDEX_NONE && SeveredCutFrame(*Skin, Bone, At, Along, Front);
			if (bFrame)
			{
				TArray<FMatrix44f> Skinning;
				TArray<bool> InPiece;
				if (SeveredBodySkinning(*Skin, Bone, Skinning, InPiece))
				{
					SeveredMeasureOutline(*Skin, Skinning, InPiece, At, Along, Front, 0.3f * Table, 1.6f * Table, BodyOutline, TEXT("body"));
				}
			}
			TArray<UProceduralMeshComponent*> Cuffs;
			if (bFrame && Bit != colony::kSeveredHead)
			{
				SeveredCuffs(this, Skin, OverSkin, Bone, At, Along, Front, Table, GetBodyScale(),
					static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 37u + Bit), Cuffs);
			}
			for (UProceduralMeshComponent* Cuff : Cuffs)
			{
				SeveredStumps.FindOrAdd(Bit).Add(Cuff);
			}
			UProceduralMeshComponent* Stump = bFrame ?
				GoreMakeStump(this, Skin, Skin->GetParentBone(Bone), At, Along, Front, CapRadius, SeveredStumpKind(Bit),
					GetSkinColour(), static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 31u + Bit), Cuffs.Num() > 0 ? 1.0f : SeveredFitCloth(SeveredClothOuter(OverSkin, Skin, Bone, Bit), BodyOpening, CapRadius), BodyDome,
					&BodyOutline) : nullptr;
			if (Stump)
			{
				SeveredStumps.FindOrAdd(Bit).Add(Stump);
				++SeveredCaps;
				SeveredDrip(GetWorld(), At, Along, Skin, GSeveredDripSeconds.GetValueOnGameThread());
				SeveredSoak(GetWorld(), Skin, At, Along, CapRadius, Thing);
			}
		}
		// What hangs on a socket of it (a hat, horns, a held thing) or grows from it (hair) goes with it.
		for (USceneComponent* Part : Parts)
		{
			if (!Part)
			{
				continue;
			}
			if (Bit == colony::kSeveredHead && Part->IsA<UGroomComponent>())
			{
				Part->SetVisibility(false, true);  // (and UStrandHairSubsystem gives a headless body no strands again)
				continue;
			}
			const USkinnedMeshComponent* On = Cast<USkinnedMeshComponent>(Part->GetAttachParent());
			const FName Socket = Part->GetAttachSocketName();
			if (!On || Socket.IsNone())
			{
				continue;
			}
			const FName Held = On->GetSocketBoneName(Socket);
			if (!Held.IsNone() && (Held == Bone || (On->GetBoneIndex(Bone) != INDEX_NONE && On->BoneIsChildOf(Held, Bone))))
			{
				if (Part->IsVisible())
				{
					SeveredHiddenParts.Add(Part);  // it still goes into the piece
					SeveredBitParts.FindOrAdd(Bit).Add(Part);
				}
				Part->SetVisibility(false, true);
			}
		}
	}
}

void ASimPawnActor::SprayFeathers(const FVector& At, const FVector& Dir, float Damage, bool bWingOff, bool bSharp) const
{
	if (HarpyWings && !Harpy.bLeather)  // leather only bleeds
	{
		AFeatherSprayActor::Spray(GetWorld(), *HarpyWings, At, Dir, Damage, bWingOff, bSharp);
	}
}

void ASimPawnActor::ApplyTornWings(uint16 Fresh)
{
	if (!HarpyWings || !MakeHumanMesh)
	{
		return;
	}
	for (const uint16 Bit : {static_cast<uint16>(colony::kSeveredLeftWing), static_cast<uint16>(colony::kSeveredRightWing)})
	{
		const bool bLeft = Bit == colony::kSeveredLeftWing;
		const FName Shoulder = bLeft ? TEXT("wing_01_l") : TEXT("wing_01_r");
		const FName Next = bLeft ? TEXT("wing_02_l") : TEXT("wing_02_r");
		if ((Fresh & Bit) == 0 || HarpyWings->GetBoneIndex(Shoulder) == INDEX_NONE || HarpyWings->GetBoneIndex(Next) == INDEX_NONE)
		{
			continue;
		}
		bWingWhole = true;  // where the shoulder stands, before it is folded in
		PoseHarpyWings();
		const FVector Joint = HarpyWings->GetBoneLocation(Shoulder, EBoneSpaces::WorldSpace);
		const FVector Out = (HarpyWings->GetBoneLocation(Next, EBoneSpaces::WorldSpace) - Joint).GetSafeNormal(UE_SMALL_NUMBER, -GetActorForwardVector());
		bWingWhole = false;
		const float Scale = GetBodyScale() * Harpy.WingSize;
		const FVector At = Joint + Out * (2.5 * Scale);
		if (UProceduralMeshComponent* Stump = GoreMakeStump(this, MakeHumanMesh, HarpyWingBone, At, Out, FVector::UpVector, 4.2f * Scale, EGoreStumpKind::TwoBones,
				GetSkinColour(), static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 31u + Bit)))
		{
			SeveredStumps.FindOrAdd(Bit).Add(Stump);
			++SeveredCaps;
		}
		SeveredDrip(GetWorld(), At, Out, MakeHumanMesh, GSeveredDripSeconds.GetValueOnGameThread());
		SeveredSoak(GetWorld(), MakeHumanMesh, Joint, Out, 4.2f * Scale, Thing);
	}
	PoseHarpyWings();
}

void ASimPawnActor::ThrowTornWing(uint16 Bit)
{
	const USkeletalMeshComponent* Skin = GetDecalMesh();
	if (!HarpyWings || !Skin || !GetWorld())
	{
		return;
	}
	const bool bLeft = Bit == colony::kSeveredLeftWing;
	bWingWhole = true;
	PoseHarpyWings();
	const FVector Joint = HarpyWings->GetBoneLocation(bLeft ? TEXT("wing_01_l") : TEXT("wing_01_r"), EBoneSpaces::WorldSpace);
	SetWingsHurt(1.0f, 1.0f);  // (the wing thrown lies in its own space, where neither side is left or right: the next frame puts the other back)
	AGoreGibActor* Wing = GoreTearWing(GetWorld(), *HarpyWings, *Skin, bLeft, GetBodyScale(), GetSkinColour(), static_cast<int32>(entt::to_integral(Thing)) * 17 + Bit);
	bWingWhole = false;
	PoseHarpyWings();
	const FVector Away = Wing ? (Wing->GetActorLocation() - Joint).GetSafeNormal(UE_SMALL_NUMBER, -GetActorForwardVector()) : -GetActorForwardVector();
	if (Wing)
	{
		// Broad and light: it doesn't go far, and turns over slowly.
		Wing->Throw(GetVelocity() * 0.5 + Away * FMath::FRandRange(120.0, 220.0) + FVector(0.0, 0.0, FMath::FRandRange(120.0, 220.0)),
			FRotator(FMath::FRandRange(-160.0, 160.0), FMath::FRandRange(-200.0, 200.0), FMath::FRandRange(-160.0, 160.0)),
			Wing->GetRestHeight() > 0.0f ? Wing->GetRestHeight() : 5.0f, true);
		AGoreGibActor::Track(Wing);
	}
	SprayFeathers(Joint + Away * 20.0, Away + FVector(0.0, 0.0, 0.4), 40.0f, true, true);
}

USkeletalMeshComponent* ASimPawnActor::MakeStumpEnd(uint16 Bit)
{
	const TCHAR* Name = SeveredStumpEndName(Bit);
	if (!Name || GSeveredStumpEnds.GetValueOnGameThread() == 0 || !MakeHumanMesh || !MakeHumanMesh->GetSkeletalMeshAsset() || !HasLooks() ||
		Looks.MakeHuman.IsEmpty() || !GetWorld())
	{
		return nullptr;
	}
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	USkeletalMesh* Mesh = Pawns ? Pawns->GetGarmentMesh(Looks.MakeHuman, Name) : nullptr;
	static TWeakObjectPtr<UMaterialInterface> WoundMaterial;
	if (!WoundMaterial.IsValid())
	{
		WoundMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_GoreStump.M_GoreStump"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Mesh || !WoundMaterial.IsValid())
	{
		UE_LOG(LogTemp, Log, TEXT("Severed 0x%x: no stump end %s on %s (%s) - procedural cap"), Bit, Name, *Looks.MakeHuman,
			Mesh ? TEXT("no M_GoreStump: blood-art step not run yet?") : TEXT("stumps-fit / makehuman-garments steps not run yet?"));
		return nullptr;
	}
	USkeletalMeshComponent* End = NewObject<USkeletalMeshComponent>(this);
	End->SetSkeletalMeshAsset(Mesh);
	End->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	End->SetCanEverAffectNavigation(false);
	End->SetCastShadow(true);
	End->SetupAttachment(MakeHumanMesh);
	End->RegisterComponent();
	End->SetLeaderPoseComponent(MakeHumanMesh);
	// The wound in M_GoreStump with the pawn's skin colour for the skin's own cut edge; the collar in the body's own skin
	// material (the 4K one if the body wears it), so it is the skin round it.
	const FString SkinName = MakeHumanSkinName(Looks.MakeHuman);
	UMaterialInterface* BodySkin = nullptr;
	for (int32 Slot = 0; Slot < MakeHumanMesh->GetNumMaterials() && !BodySkin; ++Slot)
	{
		UMaterialInterface* Now = MakeHumanMesh->GetMaterial(Slot);
		const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Now);
		const UMaterialInterface* Named = Dynamic && Dynamic->Parent ? Dynamic->Parent.Get() : Now;
		if (Named && Named->GetName().StartsWith(SkinName))
		{
			BodySkin = Now;
		}
	}
	UMaterialInstanceDynamic* Wound = UMaterialInstanceDynamic::Create(WoundMaterial.Get(), End);
	Wound->SetVectorParameterValue(TEXT("Skin"), GetSkinColour());
	const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
	for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
	{
		const bool bCollar = Slots[Slot].MaterialSlotName.ToString().Contains(TEXT("StumpSkin"));
		End->SetMaterial(Slot, bCollar && BodySkin ? BodySkin : static_cast<UMaterialInterface*>(Wound));
	}
	// The skin material's per-body values (skin colour, grime, wetness...), without the clothes' cover: the collar shows
	// at a sleeve's cut edge too.
	const TArray<float>& Data = MakeHumanMesh->GetCustomPrimitiveData().Data;
	for (int32 Index = 0; Index < Data.Num(); ++Index)
	{
		End->SetCustomPrimitiveDataFloat(Index, Data[Index]);
	}
	End->SetCustomPrimitiveDataFloat(MakeHumanCoverLowIndex, 0.0f);
	End->SetCustomPrimitiveDataFloat(MakeHumanCoverHighIndex, 0.0f);
	StumpEnds.RemoveAll([](const TWeakObjectPtr<USkeletalMeshComponent>& Old) { return !Old.IsValid(); });
	StumpEnds.Add(End);
	++StumpEndsMade;
	GarmentMorphHash = 0;  // it takes the body's build
	SyncGarmentMorphs();
	UE_LOG(LogTemp, Log, TEXT("Severed 0x%x: stump end %s (%d morphs, collar %s)"), Bit, *Mesh->GetName(), Mesh->GetMorphTargets().Num(),
		BodySkin ? *BodySkin->GetName() : TEXT("in the wound's material"));
	return End;
}

void ASimPawnActor::RestoreSevered(uint16 Bits)
{
	TArray<USkinnedMeshComponent*> Skinned;
	SeveredSkinned(*this, Skinned);
	for (uint16 Bit = 1; Bit != 0 && Bit <= colony::kSeveredRightLeg; Bit = static_cast<uint16>(Bit << 1))
	{
		FName Bone;
		FName End;
		if ((Bits & Bit) == 0 || !SeveredBones(Bit, Bone, End))
		{
			continue;
		}
		for (USkinnedMeshComponent* Mesh : Skinned)
		{
			if (!Mesh || Mesh->GetBoneIndex(Bone) == INDEX_NONE)
			{
				continue;
			}
			if (Mesh == Body.Get() || Mesh->LeaderPoseComponent.IsValid())
			{
				Mesh->UnHideBoneByName(Bone);
			}
			else if (Mesh == MakeHumanMesh.Get())
			{
				if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()))
				{
					TArray<FName> Gone = Anim->GetSeveredBones();
					Gone.Remove(Bone);
					Anim->SetSeveredBones(Gone);
				}
			}
		}
		if (TArray<TWeakObjectPtr<USceneComponent>>* Stumps = SeveredStumps.Find(Bit))
		{
			for (const TWeakObjectPtr<USceneComponent>& Stump : *Stumps)
			{
				if (Stump.IsValid())
				{
					Stump->DestroyComponent();
				}
			}
			SeveredStumps.Remove(Bit);
		}
		if (TArray<TWeakObjectPtr<USceneComponent>>* Hidden = SeveredBitParts.Find(Bit))
		{
			for (const TWeakObjectPtr<USceneComponent>& Part : *Hidden)
			{
				if (Part.IsValid())
				{
					SeveredHiddenParts.Remove(Part);
					Part->SetVisibility(true, true);
				}
			}
			SeveredBitParts.Remove(Bit);
		}
		UE_LOG(LogTemp, Log, TEXT("Severed 0x%x given back on %s (an artificial limb fitted)"), Bit, *GetName());
	}
	SeveredShown = static_cast<uint16>(SeveredShown & ~Bits);
}

void ASimPawnActor::HideGibbedBody()
{
	bGibPending = false;
	bGibHidden = true;
	// Nothing of it is left to draw, push or stand on: every mesh stops simulating and colliding, and the actor (and its
	// MetaHuman) is hidden through SetBodyHidden, which keeps it hidden whatever first person or cut-away do later.
	TInlineComponentArray<UPrimitiveComponent*> Prims;
	GetComponents(Prims);
	if (MetaHuman)
	{
		TInlineComponentArray<UPrimitiveComponent*> More;
		MetaHuman->GetComponents(More);
		Prims.Append(More);
	}
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (!Prim)
		{
			continue;
		}
		if (Prim->IsSimulatingPhysics())
		{
			Prim->SetSimulatePhysics(false);
		}
		Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	SetBodyHidden(bBodyHidden);
	UE_LOG(LogTemp, Log, TEXT("Gibs: body %u hidden (trunk burst)"), static_cast<uint32>(entt::to_integral(Thing)));
}

int32 ASimPawnActor::BurstIntoGibs(float Overkill)
{
	if (bGibsBurst || !GetWorld())
	{
		return 0;
	}
	bGibsBurst = true;
	// Where the trunk lies now: the ragdoll's pelvis, else the middle of the spine, else a little over the actor.
	FVector Centre = GetActorLocation() + FVector(0.0, 0.0, 20.0);
	FVector Pelvis;
	if (GetRagdollPelvis(Pelvis))
	{
		Centre = Pelvis;
	}
	const USkeletalMeshComponent* Skin = GetDecalMesh();
	if (!Skin || Skin->GetBoneIndex(TEXT("spine_02")) == INDEX_NONE)
	{
		Skin = Body.Get();
	}
	if (Skin && Skin->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE)
	{
		Centre = Skin->GetBoneLocation(TEXT("spine_02"), EBoneSpaces::WorldSpace);
	}
	// 25 past 0 bursts it: that is strength 1; a rocket's far more throws harder.
	const float Strength = 0.8f + FMath::Max(Overkill, 0.0f) / 60.0f;
	// The body's up (organs from the chest, guts from the belly): along its spine as it lies now.
	FVector Up = FVector::UpVector;
	if (Skin && Skin->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE && Skin->GetBoneIndex(TEXT("spine_05")) != INDEX_NONE)
	{
		Up = (Skin->GetBoneLocation(TEXT("spine_05"), EBoneSpaces::WorldSpace) - Skin->GetBoneLocation(TEXT("pelvis"), EBoneSpaces::WorldSpace))
			.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	}
	// Organs only in a body that bleeds red (not a machine's fluid or an insect's).
	bool bOrgans = true;
	if (const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>(); Bridge && Bridge->GetSim())
	{
		if (const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing))
		{
			const colony::Sim& Sim = *Bridge->GetSim();
			const int Kind = Sim.filth().bloodKindOf(View->def);
			bOrgans = Kind >= 0 && Kind < static_cast<int>(Sim.filth().kinds().size()) && Sim.filth().kinds()[Kind].name == "Blood";
		}
	}
	// The drawn meshes (the bare body and its clothes) for the torso's slabs.
	TArray<USkinnedMeshComponent*> All;
	SeveredSkinned(*this, All);
	TArray<USkinnedMeshComponent*> Drawn;
	for (USkinnedMeshComponent* Mesh : All)
	{
		const AActor* MeshOwner = Mesh ? Mesh->GetOwner() : nullptr;
		if (Mesh && SeveredDrawn(*Mesh) && !(MeshOwner && MeshOwner->IsHidden()) && (Mesh->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE || IsGrownPart(Mesh)))
		{
			Drawn.Add(Mesh);  // (a grown part with a skeleton of its own, wings, is thrown whole)
		}
	}
	GibsThrown = GoreBurstTrunk(GetWorld(), Drawn, Skin, Centre, Up, GetBodyScale(), Strength, GetSkinColour(),
		static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 977u + 13u), Thing, bOrgans);
	if (!bGibHidden && !bGibPending)
	{
		bGibPending = true;
		GibHideFrames = 3;
	}
	return GibsThrown;
}

ASeveredPieceActor* ASimPawnActor::SpawnSeveredPiece(uint16 Bit, const FVector* Fling)
{
	if ((Bit & colony::kSeveredWings) != 0)
	{
		ThrowTornWing(Bit);  // (an AGoreGibActor: it lies as long as gibs do)
		return nullptr;
	}
	FName Bone;
	FName End;
	if (!GetWorld() || !Body || !SeveredBones(Bit, Bone, End) || Body->GetBoneIndex(Bone) == INDEX_NONE)
	{
		return nullptr;
	}
	// The head piece is cut halfway up the neck (sneed 2026-12-04: "some heads have a weird disc below the head, i told you
	// to remove neck stumps"): cut at the neck's root like the body, the skin weighted to the neck there hung 7 cm below
	// the cut as a pale band flaring out to the shoulders, and the skin shared with the chest was flattened into a plate
	// wider than the head. The body is still cut at the root, so the lower half of the neck is destroyed: the body ends
	// flat on its shoulders and the head keeps at most a short, neck-wide stub under the jaw.
	// (The MakeHuman bodies have one neck bone: those are cut at the skull's root, the neck's skin flattened under it.)
	// An animal's head runs on into its neck, as thick as the skull or thicker (a snake, a wolf's ruff): cut under the skull it was
	// a hollow shell with the ruff loose behind it. It takes its neck along; the cap's width is the neck's own (below).
	if (Bit == colony::kSeveredHead && Kin.Kin == 0)
	{
		const USkeletalMeshComponent* Drawn = GetDecalMesh();
		for (const TCHAR* Upper : {TEXT("neck_02"), TEXT("head")})
		{
			if (Body->GetBoneIndex(Upper) != INDEX_NONE && (!Drawn || Drawn->GetBoneIndex(Upper) != INDEX_NONE))
			{
				Bone = Upper;
				break;
			}
		}
	}
	const FVector Cut = Body->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
	FVector Middle = Cut;
	if (!End.IsNone() && Body->GetBoneIndex(End) != INDEX_NONE)
	{
		Middle = (Cut + Body->GetBoneLocation(End, EBoneSpaces::WorldSpace)) * 0.5;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASeveredPieceActor* Piece = GetWorld()->SpawnActor<ASeveredPieceActor>(ASeveredPieceActor::StaticClass(), FTransform(Middle), Params);
	if (!Piece)
	{
		return nullptr;
	}
	Piece->SetBit(Bit);
	Piece->SetKinJaw(Kin.Kin > 0 ? KinFaceUnit(Kin.Kin, TEXT("Face_AK_jawOpen")) : NAME_None, KinHeadWeight);
	// Where the drawn body has the joint now (the MakeHuman body's own, which a short body has well below the hidden
	// mannequin's): a mesh whose pose has its cut bone far from here is not posed as the body is drawn, and is left out.
	FVector Joint = Cut;
	if (const USkeletalMeshComponent* Drawn = GetDecalMesh(); Drawn && Drawn->GetBoneIndex(Bone) != INDEX_NONE)
	{
		Joint = Drawn->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
	}
	const float StaleCm = 30.0f * GetBodyScale();
	FGoreOutline PieceOutline;
	TArray<FSeveredSleeve> Sleeves;  // the clothes' own torn ends on the piece
	KeepLimbSizes(Bone);
	const float GirthTable = SeveredCapRadius(Bit) * GetBodyScale() * SeveredGirth(GetDecalMesh(), Bone, SeveredCapRadius(Bit));
	TArray<USkinnedMeshComponent*> Skinned;
	SeveredSkinned(*this, Skinned);
	TArray<USkinnedMeshComponent*> OverSkin = Skinned;  // as in ApplySevered
	OverSkin.RemoveAll([this](const USkinnedMeshComponent* Mesh) { return IsGrownPart(Mesh); });
	for (USkinnedMeshComponent* Source : Skinned)
	{
		USkeletalMesh* Asset = Source ? Cast<USkeletalMesh>(Source->GetSkinnedAsset()) : nullptr;
		if (!Asset || (!SeveredDrawn(*Source) && !SeveredHidden.Contains(Source)))
		{
			continue;  // (a face hidden because the head is off still goes into the head's piece)
		}
		if (const AActor* SourceOwner = Source->GetOwner(); SourceOwner && SourceOwner->IsHidden())
		{
			continue;  // a whole hidden actor (the MetaHuman under a MakeHuman body) is never part of what is drawn
		}
		const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
		const int32 CutIndex = Skeleton.FindBoneIndex(Bone);
		// Nothing of this mesh on the piece (a face has arm bones, but no arm): left out. A head only takes what is
		// mostly head (the face, a hat): a shirt's collar or the body's neck skin, a little of it hanging on the head
		// bone, was drawn out into a jagged shard under the head. The MakeHuman body is the exception: its one mesh is
		// the whole person, head and face included, so it always goes (everything below the neck folds into the cut).
		const float Share = CutIndex == INDEX_NONE ? 0.0f : SeveredSkinnedTo(*Asset, CutIndex);
		// The drawn skin body of any kind is the exception too (sneed 2026-11-24: "head dismemberment sometimes includes
		// neck, the neck's destroyed so you only have the skull": on a MetaHuman or bare body the face went alone and the
		// body's neck, under half of it on the head, was left out of the piece and folded away on the body).
		// And so is what grows on it: an animal head's ears, teeth and whiskers come on one mesh with its tail and claws, so little of
		// that mesh is on the head, and the head went without them.
		const bool bSkinBody = Source == MakeHumanMesh.Get() || Source == GetDecalMesh() || Source == Body.Get() || IsGrownPart(Source);
		if (Share < 0.01f || (Bit == colony::kSeveredHead && Share < 0.5f && !bSkinBody))
		{
			continue;
		}
		// The piece's bones stand where the body has them now. Where the cut bone is, in the mesh's own space: as posed on
		// the body, or straightened onto its parent if the body has folded or flattened it already (a piece made after the
		// cut was shown).
		const USkinnedMeshComponent* Pose = SeveredPoseOf(Source);
		const FTransform ToCopy = Source->GetComponentTransform();
		FTransform CutNow = FTransform::Identity;
		bool bCutNow = false;
		if (const int32 From = Pose->GetBoneIndex(Skeleton.GetBoneName(CutIndex)); From != INDEX_NONE)
		{
			FTransform Now = Pose->GetBoneTransform(From);
			const FName PoseParent = Pose->GetParentBone(Skeleton.GetBoneName(CutIndex));
			if (Now.GetScale3D().GetAbsMin() < 0.1 && !PoseParent.IsNone() && Pose->GetBoneIndex(PoseParent) != INDEX_NONE)
			{
				Now = Skeleton.GetRefBonePose()[CutIndex] * Pose->GetBoneTransform(Pose->GetBoneIndex(PoseParent));
			}
			Now.SetScale3D(ToCopy.GetScale3D());
			CutNow = Now.GetRelativeTransform(ToCopy);
			CutNow.SetScale3D(FVector::OneVector);
			bCutNow = true;
			const double Off = FVector::Dist(ToCopy.TransformPosition(CutNow.GetLocation()), Joint);
			if (Off > StaleCm)
			{
				// Its pose is not the drawn body's (a mesh that stopped animating while hidden): copied, its skin would be
				// pulled from where its cut bone is to the real cut, a long stretched tube.
				UE_LOG(LogTemp, Warning, TEXT("Severed piece 0x%x: %s left out, its %s is %.0f cm from the body's"), Bit, *Source->GetName(),
					*Bone.ToString(), Off);
				continue;
			}
		}
		UPoseableMeshComponent* Copy = NewObject<UPoseableMeshComponent>(Piece);
		Copy->SetSkinnedAssetAndUpdate(Asset);
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetCanEverAffectNavigation(false);
		Copy->bReceivesDecals = false;  // the pools it lands in would paint it red all over
		for (int32 i = 0; i < Source->GetNumMaterials(); ++i)
		{
			Copy->SetMaterial(i, Source->GetMaterial(i));
		}
		const TArray<float>& Custom = Source->GetCustomPrimitiveData().Data;
		for (int32 i = 0; i < Custom.Num(); ++i)
		{
			Copy->SetCustomPrimitiveDataFloat(i, Custom[i]);
		}
		Copy->SetupAttachment(Piece->GetRootComponent());
		Copy->RegisterComponent();
		Copy->SetWorldTransform(ToCopy);
		// The same shape as on the body: every shape slider (face, build, ethnicity) and what they hide (sneed 2026-11-27:
		// "this was a human but when it came off it grew horns and teeth"). The MakeHuman body carries the horns, tusks
		// and tail of every lineage, put away by its NoHorns/NoTusks/NoTail morphs: a copy without the body's morph
		// weights showed them all, and lost the face's own shape too. Same asset, so the weights carry over one for one.
		SeveredCopyMorphs(*Source, *Copy);
		// The same sections drawn as on the body: one hair style of the several the MakeHuman body carries, no skin cut
		// away under clothes (a copy shows them all). A head whose wig the strands replaced shows the wig: strands can't
		// go with the piece.
		for (int32 Material = 0; Material < Source->GetNumMaterials(); ++Material)
		{
			if (!Source->IsMaterialSectionShown(Material, 0))
			{
				for (int32 Lod = 0; Lod < Copy->GetNumLODs(); ++Lod)
				{
					Copy->ShowMaterialSection(Material, MAX_int32, false, Lod);
				}
			}
		}
		// The strands themselves go with the head when it wore them (sneed 2026-11-24: "dismembered head hair stops
		// working and is stiff and weird": the wig stood in, set in its mesh's rest pose); the wig only if they can't.
		UGroomComponent* MovedStrands = nullptr;
		if (Bit == colony::kSeveredHead && Source == MakeHumanMesh.Get())
		{
			TArray<int32> Wig;
			UStrandHairSubsystem* Strands = GetWorld()->GetSubsystem<UStrandHairSubsystem>();
			const bool bWig = Strands && Strands->GetHiddenWig(MakeHumanMesh.Get(), Wig);
			MovedStrands = Strands && Copy->GetBoneIndex(TEXT("head")) != INDEX_NONE ? Strands->Release(MakeHumanMesh.Get()) : nullptr;
			if (bWig && !MovedStrands)
			{
				for (const int32 Section : Wig)
				{
					for (int32 Lod = 0; Lod < Copy->GetNumLODs(); ++Lod)
					{
						Copy->ShowMaterialSection(Section, MAX_int32, true, Lod);
					}
				}
			}
		}

		// The bone above the cut is flattened onto the joint across the piece's line (GoreCut.h), so the piece ends in a
		// flat face under its cap; every other bone is folded into the middle of the cut (and the parent too where it
		// can't be flattened cleanly). The middle of the cut is the piece's own joint (its cut bone as posed), never a
		// point of another mesh: the hidden mannequin's joint stands centimetres off a smaller MakeHuman body's, and skin
		// half on the head and half on the neck was drawn out between the two.
		const FTransform Folded(FQuat::Identity, bCutNow ? CutNow.GetLocation() : ToCopy.InverseTransformPosition(Cut), FVector(SeveredFold));
		if (!bCutNow)
		{
			CutNow = Folded;
		}
		const int32 ParentIndex = Skeleton.GetParentIndex(CutIndex);
		const bool bOwnSizes = Pose == GetDecalMesh();
		TArray<FTransform> PieceCS;
		TArray<bool> InPiece;
		PieceCS.SetNum(Skeleton.GetNum());
		InPiece.SetNum(Skeleton.GetNum());
		for (int32 i = 0; i < Skeleton.GetNum(); ++i)
		{
			const FName Name = Skeleton.GetBoneName(i);
			InPiece[i] = i == CutIndex || Skeleton.BoneIsChildOf(i, CutIndex);
			const FVector4f* Size = InPiece[i] && bOwnSizes ? SeveredLimbSizes.Find(Name) : nullptr;
			FTransform Flat;
			if (i == CutIndex)
			{
				PieceCS[i] = CutNow;
				if (Size && bCutNow)
				{
					PieceCS[i].SetScale3D(FVector(Size->X, Size->Y, Size->Z));
				}
			}
			else if (InPiece[i])
			{
				// Below the cut the piece lies as the mesh was made (its reference pose, straight): a limb cut off while
				// the falling body had it bent double was a stubby tube with its hand or shoe tucked out of sight. Each bone as
				// long and as large as this body's: a giant's hand stays a giant's.
				const FTransform& Up = PieceCS[Skeleton.GetParentIndex(i)];
				const FTransform& Local = Skeleton.GetRefBonePose()[i];
				const FVector Bend = SeveredBendAxis(Skeleton, i);
				PieceCS[i] = FTransform((Up.GetRotation() * Local.GetRotation() * (Bend.IsZero() ? FQuat::Identity : FQuat(Bend, SeveredRelaxRad))).GetNormalized(),
					Up.GetLocation() + Up.GetRotation().RotateVector(Local.GetLocation()) * (Size ? Size->W : 1.0f),
					bCutNow ? (Size ? FVector(Size->X, Size->Y, Size->Z) : FVector::OneVector) : FVector(SeveredFold));
			}
			else if (i == ParentIndex && bCutNow &&
				GoreCut::FlattenParent(CutNow, Skeleton.GetRefBonePose()[CutIndex], GoreCut::AxisLocal(Skeleton, CutIndex), Flat))
			{
				PieceCS[i] = Flat;
			}
			else
			{
				PieceCS[i] = Folded;
			}
			Copy->SetBoneTransformByName(Name, PieceCS[i], EBoneSpaces::ComponentSpace);
			if (InPiece[i] && bCutNow)
			{
				Piece->AddBone(Copy, Name, i == CutIndex ? NAME_None : Skeleton.GetBoneName(Skeleton.GetParentIndex(i)), PieceCS[i]);
			}
		}
		// The skin's own end on the piece as it is posed here (the parent flattened, the body's other bones folded, the
		// piece straight below its cut bone), for the stump to fit flush.
		FSeveredSleeve Sleeve;
		const bool bSleeve = Bit != colony::kSeveredHead && OverSkin.Contains(Source) && Source != GetDecalMesh() && SeveredSleeveOf(*Source, Bone, Sleeve);
		if (bCutNow && ((Source == GetDecalMesh() && !PieceOutline.bValid) || bSleeve))
		{
			const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
			if (InvRef.Num() == Skeleton.GetNum())
			{
				TArray<FMatrix44f> Skinning;
				Skinning.SetNum(Skeleton.GetNum());
				for (int32 i = 0; i < Skeleton.GetNum(); ++i)
				{
					Skinning[i] = InvRef[i] * FMatrix44f((PieceCS[i] * ToCopy).ToMatrixWithScale());
				}
				FVector OutAt = ToCopy.TransformPosition(CutNow.GetLocation());
				FVector OutAlong = Middle - Cut;
				FVector OutFront = GetActorForwardVector();
				SeveredPieceCutFrame(*Source, Bone, OutAt, OutAlong, OutFront);
				if (!bSleeve)
				{
					SeveredMeasureOutline(*Source, Skinning, InPiece, OutAt, -OutAlong.GetSafeNormal(), OutFront, 0.3f * GirthTable, 1.6f * GirthTable, PieceOutline, TEXT("piece"));
				}
				else if (SeveredMeasureOutline(*Source, Skinning, InPiece, OutAt, -OutAlong.GetSafeNormal(), OutFront, 0.3f * GirthTable, 2.6f * GirthTable, Sleeve.Edge, TEXT("piece's sleeve"), true))
				{
					Sleeves.Add(Sleeve);
				}
			}
		}
		Piece->AddMesh(Copy);
		if (MovedStrands)
		{
			// Handed to the piece (it goes when the piece goes), on the copy's head bone where it sat on the body's, and
			// simulated in the world: its local frame was the body's spine_03, which the piece has folded away.
			const FTransform OnHead = MovedStrands->GetRelativeTransform();
			MovedStrands->UnregisterComponent();
			if (AActor* OldOwner = MovedStrands->GetOwner())
			{
				OldOwner->RemoveOwnedComponent(MovedStrands);
			}
			MovedStrands->Rename(nullptr, Piece, REN_DontCreateRedirectors | REN_DoNotDirty);
			Piece->AddOwnedComponent(MovedStrands);
			MovedStrands->AttachToComponent(Copy, FAttachmentTransformRules::KeepRelativeTransform, TEXT("head"));
			MovedStrands->SetRelativeTransform(OnHead);
			if (FStructProperty* Settings = FindFProperty<FStructProperty>(UGroomComponent::StaticClass(), TEXT("SimulationSettings")))
			{
				// The body's spine_03 frame (Pawns.StrandHairInertia) is gone with the body: in the head's frame, feeling all of it.
				Settings->ImportText_Direct(TEXT("(bOverrideSettings=False,SimulationSetup=(bLocalSimulation=True,LinearVelocityScale=1.0,AngularVelocityScale=1.0,LocalBone=\"head\"))"),
					Settings->ContainerPtrToValuePtr<void>(MovedStrands), MovedStrands, PPF_None);
			}
			MovedStrands->ResetCollisionComponents();
			MovedStrands->SetPhysicsAsset(nullptr);
			MovedStrands->RegisterComponent();
			MovedStrands->SetVisibility(true, true);
			MovedStrands->ResetSimulation();
			++SeveredStrandsMoved;
			UE_LOG(LogTemp, Display, TEXT("Severed piece 0x%x: strands %s go with the head"), Bit, *MovedStrands->GetName());
		}
		UE_LOG(LogTemp, Log, TEXT("Severed piece 0x%x: %s (%s), material %s, %.0f cm across"), Bit, *Source->GetName(), *Asset->GetName(),
			Copy->GetMaterial(0) ? *Copy->GetMaterial(0)->GetName() : TEXT("none"), Copy->Bounds.SphereRadius * 2.0f);
	}
	// What sat on the bone as a plain mesh (hair cards, a hat, horns) goes with the piece. Hair strands (grooms) cannot
	// be copied, so the hair cards stand in for them on a severed head even up close.
	// Hair strands (grooms) do not go with a head: an unbound copy did not draw. The hair cards stand in, up close too.
	TInlineComponentArray<UStaticMeshComponent*> Worn;
	GetComponents(Worn);
	if (MetaHuman)
	{
		TInlineComponentArray<UStaticMeshComponent*> More;
		MetaHuman->GetComponents(More);
		Worn.Append(More);
	}
	for (UStaticMeshComponent* Part : Worn)
	{
		const USkinnedMeshComponent* On = Part ? Cast<USkinnedMeshComponent>(Part->GetAttachParent()) : nullptr;
		const FName Socket = Part ? Part->GetAttachSocketName() : NAME_None;
		if (!On || Socket.IsNone() || !Part->GetStaticMesh())
		{
			continue;
		}
		const FName Held = On->GetSocketBoneName(Socket);
		if (Held.IsNone() || !(Held == Bone || (On->GetBoneIndex(Bone) != INDEX_NONE && On->BoneIsChildOf(Held, Bone))))
		{
			continue;
		}
		// Only what was drawn on this body: not what sits on the hidden MetaHuman under a MakeHuman body (its face's hair
		// cards, posed where that face was left), nor anything hidden for its own reasons. The hair cards stand in for
		// strands even when the strands were showing; never under a helmet.
		const AActor* OnOwner = On->GetOwner();
		const bool bCards = Part == HairCards.Get();
		if ((OnOwner && OnOwner->IsHidden()) || (bCards && bHairHidden) ||
			(!bCards && !Part->IsVisible() && !SeveredHiddenParts.Contains(Part)))
		{
			continue;
		}
		UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Piece);
		Copy->SetStaticMesh(Part->GetStaticMesh());
		for (int32 i = 0; i < Part->GetNumMaterials(); ++i)
		{
			Copy->SetMaterial(i, Part->GetMaterial(i));
		}
		const TArray<float>& WornData = Part->GetCustomPrimitiveData().Data;
		for (int32 i = 0; i < WornData.Num(); ++i)
		{
			Copy->SetCustomPrimitiveDataFloat(i, WornData[i]);
		}
		Copy->bReceivesDecals = false;
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetCanEverAffectNavigation(false);
		Copy->SetupAttachment(Piece->GetRootComponent());
		Copy->RegisterComponent();
		Copy->SetWorldTransform(Part->GetComponentTransform());
		if (UPoseableMeshComponent* Skin = Held == Bone ? nullptr : Piece->FindMeshWith(Held))
		{
			Copy->AttachToComponent(Skin, FAttachmentTransformRules::KeepWorldTransform, Held);  // (it goes with the hand that wears it)
		}
		UE_LOG(LogTemp, Log, TEXT("Severed piece 0x%x: worn %s (%s)"), Bit, *Part->GetName(), *Part->GetStaticMesh()->GetName());
	}
	if (Piece->GetMeshCount() == 0)
	{
		Piece->Destroy();
		return nullptr;
	}
	// Blood gushes out of the stump, along the limb that left.
	if (UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>(); Blood && Blood->IsReady())
	{
		FVector Out = Middle - Cut;
		Out.Z += 20.0;
		FBloodHit Hit;
		Hit.At = Cut;
		Hit.Direction = Out;
		Hit.Kind = EBloodWound::Cut;
		Hit.Damage = 35.0f;
		Hit.Force = 1.2f;
		Hit.Victim = Thing;
		Hit.Mesh = GetDecalMesh();
		Blood->AddHit(Hit);
	}
	// Its open end, capped the same way, facing back where the body was; it drips once it has come down.
	{
		FVector At = Cut;
		FVector Along = Middle - Cut;
		FVector Front = GetActorForwardVector();
		USkeletalMeshComponent* Skin = GetDecalMesh();
		if (!Skin || !SeveredPieceCutFrame(*Skin, Bone, At, Along, Front))
		{
			At = Cut;
			Along = Bit == colony::kSeveredHead ? FVector::UpVector : (Middle - Cut).GetSafeNormal();
		}
		const float PieceRadiusTable = GirthTable * GSeveredStumpScale.GetValueOnGameThread();
		float PieceOpening = -1.0f;
		float PieceSkin = -1.0f;
		// A head (with its neck) is cut at the neck's root: skin wholly on the piece closes over its cap, which stands below
		// all of it.
		float PieceDome = SeveredDome(OverSkin, Bone, true, PieceRadiusTable, PieceOpening, PieceSkin, Bit == colony::kSeveredHead);
		float PieceRadius = SeveredFitFace(PieceRadiusTable, PieceSkin);
		if (Bit == colony::kSeveredHead)
		{
			// sneed 2026-12-04 ("some heads have a weird disc below the head, i told you to remove neck stumps"): stood
			// below all of the head's skin, the cap's skirt hung down that far as a tall cream band, and at the table's
			// width or more it stood out round the neck like a hat brim (1.3 to 1.5 times the neck on the PC). Flush with
			// the cut, never wider than the neck's own skin there, so it closes the neck and nothing shows past it. Not fitted
			// to the measured skin edge either: at the neck's root it caught the shoulders' skin, and the cap's edge followed
			// it out and down as a wide plate with fins hanging under it.
			// (An animal's neck is far from round: its cap keeps to the narrow way across, or its torn edge stood off the sides.)
			PieceDome = 0.0f;
			PieceRadius = PieceSkin > 0.0f ? FMath::Clamp(PieceSkin * (Kin.Kin > 0 ? 0.84f : 0.95f), 0.55f * PieceRadiusTable, PieceRadiusTable) : 0.8f * PieceRadiusTable;
			// Measured on the body as it was made: a neck drawn thicker ends in a wider cap.
			if (const FVector4f* Size = SeveredLimbSizes.Find(Bone))
			{
				PieceRadius *= static_cast<float>(BodyTubes::Thickness(FVector(Size->X, Size->Y, Size->Z)));
			}
		}
		UE_LOG(LogTemp, Log, TEXT("Severed piece 0x%x: bulges %.1f cm past the cut (cap radius %.1f cm)"), Bit, PieceDome, PieceRadius);
		int32 Cuffs = 0;
		for (const FSeveredSleeve& Each : Sleeves)
		{
			Cuffs += GoreMakeTornCuff(Piece, Piece->GetRootComponent(), NAME_None, At, -Along, Front, Each.Edge, Each.OutCm, Each.Tear, Each.Colour, GetBodyScale(),
				static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 41u + Bit * 3u) + Cuffs) ? 1 : 0;
		}
		if (USceneComponent* Stump = GoreMakeStump(Piece, Piece->GetRootComponent(), NAME_None, At, -Along, Front, PieceRadius,
				SeveredStumpKind(Bit), GetSkinColour(), static_cast<int32>(static_cast<uint32>(entt::to_integral(Thing)) * 17u + Bit * 7u),
				Cuffs > 0 ? 1.0f : SeveredFitCloth(SeveredClothOuter(OverSkin, Skin, Bone, Bit), PieceOpening, PieceRadius), PieceDome, Bit == colony::kSeveredHead ? nullptr : &PieceOutline))
		{
			Piece->SetCutEnd(Stump);
		}
	}
	// Thrown up and away from the body's middle, tumbling.
	FVector Away = Middle - GetActorLocation();
	Away.Z = 0.0;
	Away = Away.GetSafeNormal();
	if (Away.IsNearlyZero())
	{
		Away = FVector(FMath::FRandRange(-1.0f, 1.0f), FMath::FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
	}
	FVector Velocity = Away * FMath::FRandRange(120.0f, 260.0f) + FVector(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(220.0f, 380.0f));
	FRotator Spin(FMath::FRandRange(-360.0f, 360.0f), FMath::FRandRange(-360.0f, 360.0f), FMath::FRandRange(-360.0f, 360.0f));
	if (Fling)
	{
		// An execution (sneed 2026-12-01): knocked off along the swing, spinning hard.
		Velocity = *Fling + FVector(FMath::FRandRange(-40.0f, 40.0f), FMath::FRandRange(-40.0f, 40.0f), FMath::FRandRange(-30.0f, 30.0f));
		Spin *= 2.0f;
	}
	if (Bit != colony::kSeveredHead)
	{
		Piece->SetLimbAxis(Middle - Cut);
	}
	Piece->Throw(Velocity, Spin, Bit == colony::kSeveredHead ? 10.0f : 6.0f);
	return Piece;
}
