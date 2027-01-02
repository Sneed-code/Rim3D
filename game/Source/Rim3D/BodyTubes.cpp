#include "BodyTubes.h"

#include "Animation/MorphTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/PlatformProperties.h"
#include "Templates/TypeHash.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/ObjectKey.h"

#include <initializer_list>
#include <memory>

namespace
{
	using colony::unclip::BoneTube;
	using colony::unclip::Frame;
	using colony::unclip::Limb;
	using colony::unclip::Skin;
	using colony::unclip::Tube;

	/** Points of skin looked at per body: plenty for a shape, and quick. */
	constexpr uint32 BodyTubesMostPoints = 16000;

	/** Not part of the shape. An animal's mane and fur are: they lie thick on it and a rider's arm goes over them. */
	bool BodyTubesIsSoft(const FString& Slot, bool bPerson)
	{
		if (bPerson && (Slot.Contains(TEXT("hair")) || Slot.Contains(TEXT("fur"))))
		{
			return true;
		}
		for (const TCHAR* Word : {TEXT("lash"), TEXT("brow"), TEXT("eye"), TEXT("teeth"), TEXT("tongue"), TEXT("pubic")})
		{
			if (Slot.Contains(Word))
			{
				return true;
			}
		}
		return false;
	}

	/** The bones a person's tubes go by; skin on any other (twists, soft parts, face) counts for the nearest of these above it. */
	bool BodyTubesIsPersonBone(const FString& Name)
	{
		static const TSet<FString> Main = []
		{
			TSet<FString> Out;
			for (const TCHAR* One : {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head")})
			{
				Out.Add(One);
			}
			for (const TCHAR* Two : {TEXT("clavicle"), TEXT("upperarm"), TEXT("lowerarm"), TEXT("hand"), TEXT("middle_01"), TEXT("middle_02"), TEXT("middle_03"), TEXT("thumb_02"), TEXT("thumb_03"),
					 TEXT("thigh"), TEXT("calf"), TEXT("foot"), TEXT("ball")})
			{
				Out.Add(FString(Two) + TEXT("_l"));
				Out.Add(FString(Two) + TEXT("_r"));
			}
			return Out;
		}();
		return Main.Contains(Name);
	}

	int32 BodyTubesFold(const FReferenceSkeleton& Ref, int32 Bone)
	{
		for (int32 B = Bone; B != INDEX_NONE; B = Ref.GetParentIndex(B))
		{
			FString Name = Ref.GetBoneName(B).ToString().ToLower();
			// Four fingers curl as one, the middle one.
			for (const TCHAR* Finger : {TEXT("index_0"), TEXT("ring_0"), TEXT("pinky_0")})
			{
				if (Name.StartsWith(Finger))
				{
					Name = TEXT("middle_0") + Name.RightChop(FCString::Strlen(Finger));
				}
			}
			if (Name.StartsWith(TEXT("thumb_01")))
			{
				Name = TEXT("hand") + Name.RightChop(8);
			}
			else if (Name.StartsWith(TEXT("thumb_02")))
			{
				Name = TEXT("thumb_03") + Name.RightChop(8);
			}
			if (BodyTubesIsPersonBone(Name))
			{
				const int32 Found = Ref.FindBoneIndex(FName(*Name));
				if (Found != INDEX_NONE)
				{
					return Found;
				}
			}
		}
		return Bone;
	}

	/** The skin over the gap between the front teeth; bodies face +y and stand upright as made. False for one without teeth. */
	bool BodyTubesLips(const FSkeletalMeshLODRenderData& Lod, const TArray<FSkeletalMaterial>& Slots, const TArray<FVector3f>& Shaped, float Size, FVector& Out)
	{
		const auto SlotHas = [&Slots](const FSkelMeshRenderSection& Section, const TCHAR* Word)
		{
			return Slots.IsValidIndex(Section.MaterialIndex) && Slots[Section.MaterialIndex].MaterialSlotName.ToString().Contains(Word);
		};
		float Front = -UE_BIG_NUMBER;
		for (const int32 Pass : {0, 1})
		{
			float Low = UE_BIG_NUMBER;
			float High = -UE_BIG_NUMBER;
			for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
			{
				if (!SlotHas(Section, TEXT("teeth")))
				{
					continue;
				}
				for (uint32 I = Section.BaseVertexIndex; I < Section.BaseVertexIndex + Section.NumVertices && I < static_cast<uint32>(Shaped.Num()); ++I)
				{
					const FVector3f& P = Shaped[I];
					if (FMath::Abs(P.X) > 1.2f * Size)
					{
						continue;
					}
					if (Pass == 0)
					{
						Front = FMath::Max(Front, P.Y);
					}
					else if (P.Y > Front - 0.9f * Size)
					{
						Low = FMath::Min(Low, P.Z);
						High = FMath::Max(High, P.Z);
					}
				}
			}
			if (Front < -1.0e6f)
			{
				return false;
			}
			if (Pass == 1)
			{
				// Upper and lower front teeth together: the lips meet about their middle.
				const float Gap = (Low + High) * 0.5f;
				float Skin = Front;
				for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
				{
					if (Slots.IsValidIndex(Section.MaterialIndex) && BodyTubesIsSoft(Slots[Section.MaterialIndex].MaterialSlotName.ToString().ToLower(), true))
					{
						continue;
					}
					for (uint32 I = Section.BaseVertexIndex; I < Section.BaseVertexIndex + Section.NumVertices && I < static_cast<uint32>(Shaped.Num()); ++I)
					{
						const FVector3f& P = Shaped[I];
						if (FMath::Abs(P.X) < 0.7f * Size && FMath::Abs(P.Z - Gap) < 0.7f * Size && P.Y < Front + 4.0f * Size)
						{
							Skin = FMath::Max(Skin, P.Y);
						}
					}
				}
				Out = FVector(0.0, Skin - 0.2f * Size, Gap);
			}
		}
		return true;
	}

	std::vector<Skin> BodyTubesSkin(const USkeletalMesh& Mesh, const TArray<TPair<FName, float>>& Shape, bool bPerson, float Size, FVector& OutLips, bool& bOutLips)
	{
		bOutLips = false;
		std::vector<Skin> Out;
		const FSkeletalMeshRenderData* Data = Mesh.GetResourceForRendering();
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return Out;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count)
		{
			return Out;
		}
		TArray<FVector3f> Shaped;
		Shaped.SetNumUninitialized(Count);
		for (uint32 I = 0; I < Count; ++I)
		{
			Shaped[I] = Positions.VertexPosition(I);
		}
		for (const TPair<FName, float>& One : Shape)
		{
			const UMorphTarget* Morph = FMath::Abs(One.Value) < 0.01f ? nullptr : Mesh.FindMorphTarget(One.Key);
			if (!Morph || Morph->GetMorphLODModels().Num() == 0)
			{
				continue;
			}
			for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[0].Vertices)
			{
				if (Delta.SourceIdx < Count)
				{
					Shaped[Delta.SourceIdx] += Delta.PositionDelta * One.Value;
				}
			}
		}
		const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
		TArray<int32> Goes;
		Goes.SetNum(Ref.GetNum());
		for (int32 B = 0; B < Goes.Num(); ++B)
		{
			// A person's tail is no part of the hips' shape: it moves about by itself (docs/design/wings-tails-rest.md).
			Goes[B] = !bPerson ? B : Ref.GetBoneName(B).ToString().StartsWith(TEXT("tail_")) ? INDEX_NONE : BodyTubesFold(Ref, B);
		}
		const uint32 Step = FMath::Max(1u, Count / BodyTubesMostPoints);
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		const TArray<FSkeletalMaterial>& Slots = Mesh.GetMaterials();
		bOutLips = bPerson && BodyTubesLips(Lod, Slots, Shaped, Size, OutLips);
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (Slots.IsValidIndex(Section.MaterialIndex) && BodyTubesIsSoft(Slots[Section.MaterialIndex].MaterialSlotName.ToString().ToLower(), bPerson))
			{
				continue;
			}
			for (uint32 I = Section.BaseVertexIndex; I < Section.BaseVertexIndex + Section.NumVertices && I < Count; I += Step)
			{
				uint32 Most = 0;
				int32 Bone = INDEX_NONE;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const uint32 Weight = Weights.GetBoneWeight(I, K);
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(I, K));
					if (Weight > Most && Section.BoneMap.IsValidIndex(Local))
					{
						Most = Weight;
						Bone = Section.BoneMap[Local];
					}
				}
				if (Goes.IsValidIndex(Bone) && Goes[Bone] != INDEX_NONE)
				{
					Out.push_back(Skin{BodyTubes::V(FVector(Shaped[I])), Goes[Bone]});
				}
			}
		}
		return Out;
	}

	/** No skin to read (a packed game): the mesh's own physics bodies, which are round shapes already. */
	std::vector<BoneTube> BodyTubesFromPhysics(const USkeletalMesh& Mesh)
	{
		std::vector<BoneTube> Out;
		const UPhysicsAsset* Physics = Mesh.GetPhysicsAsset();
		if (!Physics)
		{
			return Out;
		}
		for (const TObjectPtr<USkeletalBodySetup>& Setup : Physics->SkeletalBodySetups)
		{
			const int32 Bone = Setup ? Mesh.GetRefSkeleton().FindBoneIndex(Setup->BoneName) : INDEX_NONE;
			if (Bone == INDEX_NONE)
			{
				continue;
			}
			for (const FKSphylElem& Pill : Setup->AggGeom.SphylElems)
			{
				const FVector Along = Pill.Rotation.RotateVector(FVector(0.0, 0.0, 0.5 * Pill.Length));
				Out.push_back(BoneTube{Bone, Tube{BodyTubes::V(Pill.Center - Along), BodyTubes::V(Pill.Center + Along), Pill.Radius, Pill.Radius}});
			}
			for (const FKSphereElem& Ball : Setup->AggGeom.SphereElems)
			{
				Out.push_back(BoneTube{Bone, Tube{BodyTubes::V(Ball.Center), BodyTubes::V(Ball.Center), Ball.Radius, Ball.Radius}});
			}
		}
		return Out;
	}

	std::vector<Limb> BodyTubesLimbs(const FReferenceSkeleton& Ref)
	{
		const auto Row = [&Ref](std::initializer_list<const TCHAR*> Names) -> std::vector<int>
		{
			std::vector<int> Bones;
			for (const TCHAR* Name : Names)
			{
				const int32 Bone = Ref.FindBoneIndex(FName(Name));
				if (Bone == INDEX_NONE)
				{
					return {};
				}
				Bones.push_back(Bone);
			}
			return Bones;
		};
		std::vector<Limb> Out;
		Out.push_back(Limb{Row({TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")}), 0.15, true, false});
		Out.push_back(Limb{Row({TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")}), 0.15, true, false});
		Out.push_back(Limb{Row({TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")}), 0.1, false, true});
		Out.push_back(Limb{Row({TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}), 0.1, false, true});
		Out.push_back(Limb{Row({TEXT("neck_01"), TEXT("head")}), 0.3, false, true});
		for (const Limb& One : Out)
		{
			if (One.bones.empty())
			{
				return {};
			}
		}
		return Out;
	}
}

double BodyTubes::Thickness(const FVector& Scale)
{
	const FVector S = Scale.GetAbs();
	const double Middle = S.X + S.Y + S.Z - S.GetMax() - S.GetMin();
	return S.GetMin() < 0.1 ? 1.0 : Middle;
}

double BodyTubes::Thickness(const USkeletalMeshComponent& Mesh, FName Bone)
{
	return Mesh.GetBoneIndex(Bone) == INDEX_NONE ? 1.0 : Thickness(Mesh.GetSocketTransform(Bone, RTS_Component).GetScale3D());
}

colony::unclip::Frame BodyTubes::FrameOf(const FTransform& T)
{
	const FQuat Q = T.GetRotation();
	return Frame{V(T.GetLocation()), V(Q.GetAxisX()), V(Q.GetAxisY()), V(Q.GetAxisZ()), Thickness(T.GetScale3D())};
}

const BodyTubes::FBody* BodyTubes::Of(const USkeletalMesh& Mesh, const TArray<TPair<FName, float>>& Shape)
{
	static TMap<TPair<FObjectKey, uint32>, std::unique_ptr<FBody>> Known;
	static uint64 MeasuredOn = 0;
	uint32 Key = 0;  // the same whatever order the sliders come in
	for (const TPair<FName, float>& One : Shape)
	{
		const int32 Step = FMath::RoundToInt32(One.Value * 20.0f);
		Key += Step == 0 ? 0 : HashCombineFast(GetTypeHash(One.Key), GetTypeHash(Step));
	}
	const TPair<FObjectKey, uint32> At(FObjectKey(&Mesh), Key);
	if (const std::unique_ptr<FBody>* Found = Known.Find(At))
	{
		return (*Found)->Rig.tubes().empty() ? nullptr : Found->get();
	}
	if (MeasuredOn == GFrameCounter)
	{
		return nullptr;  // one a frame, so that a crowd arriving never costs a hitch
	}
	MeasuredOn = GFrameCounter;
	std::unique_ptr<FBody>& Made = Known.Add(At, std::make_unique<FBody>());
	const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
	std::vector<Limb> Limbs = BodyTubesLimbs(Ref);
	Made->bPerson = !Limbs.empty();
	TArray<FTransform> Whole;
	std::vector<Frame> Rest;
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		const int32 Up = Ref.GetParentIndex(B);
		const FTransform& Local = Ref.GetRefBonePose()[B];
		Whole.Add(Up == INDEX_NONE ? Local : Local * Whole[Up]);
		Rest.push_back(FrameOf(Whole[B]));
		Made->Parent.push_back(Up);
		Made->RefLocal.push_back(FrameOf(Local));
	}
	const int32 Head = Ref.FindBoneIndex(TEXT("head"));
	const FVector HeadAt = Whole.IsValidIndex(Head) ? Whole[Head].GetLocation() : FVector::ZeroVector;
	// The human one: on a body whose head joint is 1.52 m up, the lips are 11.2 cm ahead of it and 2 cm lower.
	const float HeadSize = FMath::Max(0.1f, static_cast<float>(HeadAt.Z) / 152.0f);
	FVector Lips = FVector::ZeroVector;
	bool bLips = false;
	const std::vector<Skin> Points = BodyTubesSkin(Mesh, Shape, Made->bPerson, HeadSize, Lips, bLips);
	if (Whole.IsValidIndex(Head))
	{
		Made->Lips = Whole[Head].InverseTransformPosition(bLips ? Lips : HeadAt + FVector(0.0, 11.2, -2.0) * HeadSize);
		Made->LipsAhead = Whole[Head].InverseTransformVectorNoScale(FVector(0.0, 1.0, 0.0)).GetSafeNormal();
	}
	const std::vector<BoneTube> Tubes = Points.empty() ? BodyTubesFromPhysics(Mesh) : colony::unclip::measure(Made->Parent, Rest, Points, 12, 5.0);
	Made->Rig.build(Made->Parent, Rest, Tubes, Limbs);
	for (size_t I = 0; I < Tubes.size(); ++I)
	{
		Made->Trunk.push_back(Made->Rig.limbOf(static_cast<int>(I)) < 0 ? 1 : 0);
	}
	UE_LOG(LogTemp, Display, TEXT("BODY tubes: %s, %d tubes from %d points of skin"), *Mesh.GetName(), static_cast<int32>(Tubes.size()), static_cast<int32>(Points.size()));
	return Tubes.empty() ? nullptr : Made.get();
}

void BodyTubes::PlaceDrawn(const USkeletalMeshComponent& Mesh, const FBody& Body, std::vector<Tube>& Out)
{
	Out.clear();
	const TArray<FTransform>& Pose = Mesh.GetComponentSpaceTransforms();
	const FTransform& C = Mesh.GetComponentTransform();
	const double Scale = C.GetScale3D().GetAbsMax();
	for (const BoneTube& One : Body.Rig.tubes())
	{
		if (!Pose.IsValidIndex(One.bone))
		{
			Out.clear();  // drawn by another skeleton (a leader's), or not posed yet
			return;
		}
		const Frame Bone = FrameOf(Pose[One.bone]);
		Out.push_back(Tube{V(C.TransformPosition(F(colony::unclip::toWorld(Bone, One.tube.a)))), V(C.TransformPosition(F(colony::unclip::toWorld(Bone, One.tube.b)))),
			One.tube.ra * Scale * Bone.size, One.tube.rb * Scale * Bone.size});
	}
}
