#include "MachineWreck.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"

#include "GoreGibActor.h"

namespace
{
	// A limb holds between these shares of the mesh's vertices (MachineWreck.h).
	constexpr float MachineWreckLimbMin = 0.02f;
	constexpr float MachineWreckLimbMax = 0.35f;
	constexpr int32 MachineWreckMaxLimbs = 14;
	// About this many vertices are looked at for LowestZ.
	constexpr int32 MachineWreckSamples = 2500;

	void MachineWreckSkin(const USkinnedMeshComponent& Mesh, const TArray<FMatrix44f>& InvRef, TArray<FMatrix44f>& Out)
	{
		Out.SetNum(InvRef.Num());
		for (int32 B = 0; B < InvRef.Num(); ++B)
		{
			// The bones' world transforms hold the component's place, so this skins straight into world space.
			Out[B] = InvRef[B] * FMatrix44f(Mesh.GetBoneTransform(B).ToMatrixWithScale());
		}
	}
}

bool FSimMachineWreck::Init(const USkinnedMeshComponent& Mesh)
{
	bReady = false;
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
	FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
	if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
	{
		return false;
	}
	FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
	const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& Surface = Lod.StaticVertexBuffers.StaticMeshVertexBuffer;
	const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
	const uint32 Count = Positions.GetNumVertices();
	InvRef = Asset->GetRefBasesInvMatrix();
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || Surface.GetNumVertices() != Count ||
		!Surface.GetTangentData() || !Surface.GetTexCoordData() || InvRef.Num() != Ref.GetNum())
	{
		return false;
	}
	Lod.MultiSizeIndexContainer.GetIndexBuffer(Indices);
	if (Indices.Num() == 0)
	{
		return false;
	}
	RefPosition.SetNumUninitialized(Count);
	RefNormal.SetNumUninitialized(Count);
	UV.SetNumUninitialized(Count);
	VertexBone.Init(INDEX_NONE, Count);
	const uint32 Influences = Weights.GetMaxBoneInfluences();
	Sections.Reset();
	for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
	{
		Sections.Add(FSection{Section.MaterialIndex, Section.BaseIndex, Section.NumTriangles});
		for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
		{
			RefPosition[V] = Positions.VertexPosition(V);
			RefNormal[V] = FVector3f(Surface.VertexTangentZ(V));
			UV[V] = Surface.GetVertexUV(V, 0);
			float Best = 0.0f;
			for (uint32 K = 0; K < Influences; ++K)
			{
				const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
				const uint32 Local = Weights.GetBoneIndex(V, K);
				if (W > Best && static_cast<int32>(Local) < Section.BoneMap.Num())
				{
					Best = W;
					VertexBone[V] = Section.BoneMap[Local];
				}
			}
		}
	}
	// Vertices on each bone and everything under it (parents come before children in the skeleton).
	const int32 Bones = Ref.GetNum();
	TArray<int32> Own, Under;
	Own.Init(0, Bones);
	int32 Total = 0;
	for (const int32 Bone : VertexBone)
	{
		if (Own.IsValidIndex(Bone))
		{
			++Own[Bone];
			++Total;
		}
	}
	if (Total == 0)
	{
		return false;
	}
	Under = Own;
	for (int32 B = Bones - 1; B > 0; --B)
	{
		const int32 Parent = Ref.GetParentIndex(B);
		if (Parent >= 0)
		{
			Under[Parent] += Under[B];
		}
	}
	const auto Share = [&](int32 B) { return static_cast<float>(Under[B]) / static_cast<float>(Total); };
	// Limbs: the highest bones small enough, under a bone too big to be one (or at the top).
	BoneLimb.Init(INDEX_NONE, Bones);
	Limbs.Reset();
	TArray<int32> Roots;
	for (int32 B = 0; B < Bones; ++B)
	{
		const int32 Parent = Ref.GetParentIndex(B);
		const bool bParentCore = Parent < 0 || Share(Parent) > MachineWreckLimbMax;
		if (bParentCore && Share(B) <= MachineWreckLimbMax && Share(B) >= MachineWreckLimbMin)
		{
			Roots.Add(B);
		}
	}
	Roots.Sort([&](int32 A, int32 B) { return Under[A] > Under[B]; });
	if (Roots.Num() > MachineWreckMaxLimbs)
	{
		Roots.SetNum(MachineWreckMaxLimbs);
	}
	for (const int32 Root : Roots)
	{
		FLimb& Limb = Limbs.AddDefaulted_GetRef();
		Limb.Share = Share(Root);
		for (int32 B = 0; B < Bones; ++B)
		{
			if (B == Root || Ref.BoneIsChildOf(B, Root))
			{
				Limb.Bones.Add(B);
				BoneLimb[B] = Limbs.Num() - 1;
			}
		}
	}
	BoneGone.Init(false, Bones);
	const int32 Every = FMath::Max(1, static_cast<int32>(Count) / MachineWreckSamples);
	Samples.Reset();
	for (int32 V = 0; V < static_cast<int32>(Count); V += Every)
	{
		if (VertexBone[V] != INDEX_NONE)
		{
			Samples.Add(V);
		}
	}
	bReady = true;
	return true;
}

bool FSimMachineWreck::BreakOff(UWorld& World, USkinnedMeshComponent& Posed, int32 LimbIndex, const FVector& Velocity, FVector& OutAt)
{
	if (!bReady || !Limbs.IsValidIndex(LimbIndex) || Limbs[LimbIndex].bGone)
	{
		return false;
	}
	if (bHasCore)
	{
		for (const int32 Bone : Limbs[LimbIndex].Bones)
		{
			if (BoneCore.IsValidIndex(Bone) && BoneCore[Bone])
			{
				return false;  // part of what is hauled
			}
		}
	}
	Limbs[LimbIndex].bGone = true;
	return ThrowBones(World, Posed, Limbs[LimbIndex].Bones, Velocity, OutAt);
}

bool FSimMachineWreck::BreakOffBone(UWorld& World, USkinnedMeshComponent& Posed, FName BoneName, const FVector& Velocity, FVector& OutAt)
{
	const int32 Top = bReady ? Posed.GetBoneIndex(BoneName) : INDEX_NONE;
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Posed.GetSkinnedAsset());
	if (Top == INDEX_NONE || !Asset || !BoneGone.IsValidIndex(Top) || BoneGone[Top])
	{
		return false;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	TArray<int32> Bones;
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		if (B == Top || Ref.BoneIsChildOf(B, Top))
		{
			Bones.Add(B);
		}
	}
	return ThrowBones(World, Posed, Bones, Velocity, OutAt);
}

void FSimMachineWreck::SetCore(const USkinnedMeshComponent& Posed, const TArray<FName>& Keep, const TArray<FName>& Drop)
{
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Posed.GetSkinnedAsset());
	if (!bReady || !Asset || Keep.IsEmpty())
	{
		return;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const auto Under = [&](int32 Bone, const TArray<FName>& Tops)
	{
		for (const FName& Name : Tops)
		{
			const int32 Top = Ref.FindBoneIndex(Name);
			if (Top != INDEX_NONE && (Bone == Top || Ref.BoneIsChildOf(Bone, Top)))
			{
				return true;
			}
		}
		return false;
	};
	BoneCore.Init(false, Ref.GetNum());
	bool bAny = false;
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		BoneCore[B] = Under(B, Keep) && !Under(B, Drop);
		bAny |= BoneCore[B];
	}
	bHasCore = bAny;
}

int32 FSimMachineWreck::BreakAllButCore(UWorld& World, UPoseableMeshComponent& Posed, const FVector& Velocity)
{
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Posed.GetSkinnedAsset());
	if (!bReady || !bHasCore || !Asset)
	{
		return 0;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	// Everything else goes, the bones above the core too (a centroid's Root, Body and front shell over its turret): each
	// bone with the highest bone above it that is not in the core, one piece per group. Shrinking a bone above the core
	// shrinks the core with it, so the core's bones are put back where they were afterwards.
	TArray<FTransform> CoreWas;
	CoreWas.SetNum(Ref.GetNum());
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		if (BoneCore[B])
		{
			CoreWas[B] = Posed.GetBoneTransformByName(Ref.GetBoneName(B), EBoneSpaces::ComponentSpace);
		}
	}
	TMap<int32, TArray<int32>> Groups;
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		if (BoneCore[B] || BoneGone[B])
		{
			continue;
		}
		int32 Top = B;
		for (int32 Parent = Ref.GetParentIndex(Top); Parent >= 0 && !BoneCore[Parent]; Parent = Ref.GetParentIndex(Top))
		{
			Top = Parent;
		}
		Groups.FindOrAdd(Top).Add(B);
	}
	int32 Pieces = 0;
	for (const TPair<int32, TArray<int32>>& Group : Groups)
	{
		FVector At;
		const FVector Scatter(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(0.0f, 40.0f));
		if (ThrowBones(World, Posed, Group.Value, Velocity + Scatter, At, 0.12f))
		{
			++Pieces;
		}
	}
	// Parents come before their children in the skeleton, so each core bone goes back over its restored parent.
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		if (BoneCore[B])
		{
			Posed.SetBoneTransformByName(Ref.GetBoneName(B), CoreWas[B], EBoneSpaces::ComponentSpace);
		}
	}
	for (FLimb& Limb : Limbs)
	{
		bool bAllGone = true;
		for (const int32 Bone : Limb.Bones)
		{
			bAllGone &= BoneGone[Bone];
		}
		Limb.bGone |= bAllGone;
	}
	return Pieces;
}

FBox FSimMachineWreck::RestBox(const USkinnedMeshComponent& Mesh, const FTransform& Frame) const
{
	FBox Box(ForceInit);
	if (!bReady)
	{
		return Mesh.Bounds.GetBox().TransformBy(Frame.Inverse());
	}
	TArray<FMatrix44f> Skin;
	MachineWreckSkin(Mesh, InvRef, Skin);
	for (const int32 V : Samples)
	{
		const int32 Bone = VertexBone[V];
		if (!BoneGone[Bone])
		{
			Box += Frame.InverseTransformPosition(FVector(Skin[Bone].TransformPosition(RefPosition[V])));
		}
	}
	return Box;
}

bool FSimMachineWreck::ThrowBones(UWorld& World, USkinnedMeshComponent& Posed, const TArray<int32>& Bones, const FVector& Velocity, FVector& OutAt, float TumbleScale)
{
	TArray<bool> Mask;
	Mask.Init(false, BoneGone.Num());
	for (const int32 Bone : Bones)
	{
		if (Mask.IsValidIndex(Bone) && !BoneGone[Bone])
		{
			Mask[Bone] = true;
		}
	}
	TArray<FMatrix44f> Skin;
	MachineWreckSkin(Posed, InvRef, Skin);
	// The limb's triangles as posed now, world space, section by section (each keeps its material).
	struct FPiece
	{
		int32 MaterialIndex = 0;
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UV0;
		TArray<int32> Triangles;
		TMap<uint32, int32> Remap;
	};
	TArray<FPiece> Pieces;
	FBox Box(ForceInit);
	for (const FSection& Section : Sections)
	{
		FPiece Piece;
		Piece.MaterialIndex = Section.MaterialIndex;
		for (uint32 T = 0; T < Section.NumTriangles; ++T)
		{
			const uint32 First = Indices[Section.BaseIndex + T * 3];
			const int32 Bone = VertexBone.IsValidIndex(First) ? VertexBone[First] : INDEX_NONE;
			if (!Mask.IsValidIndex(Bone) || !Mask[Bone])
			{
				continue;
			}
			for (int32 C = 0; C < 3; ++C)
			{
				const uint32 V = Indices[Section.BaseIndex + T * 3 + C];
				int32* Found = Piece.Remap.Find(V);
				if (!Found)
				{
					const int32 VB = VertexBone[V] != INDEX_NONE ? VertexBone[V] : Bone;
					const FVector P(Skin[VB].TransformPosition(RefPosition[V]));
					Piece.Remap.Add(V, Piece.Positions.Num());
					Piece.Positions.Add(P);
					Piece.Normals.Add(FVector(Skin[VB].TransformVector(RefNormal[V])).GetSafeNormal());
					Piece.UV0.Add(FVector2D(UV[V]));
					Box += P;
					Found = Piece.Remap.Find(V);
				}
				Piece.Triangles.Add(*Found);
			}
		}
		if (Piece.Triangles.Num() > 0)
		{
			Pieces.Add(MoveTemp(Piece));
		}
	}
	UPoseableMeshComponent* AsPosed = Cast<UPoseableMeshComponent>(&Posed);
	USkeletalMeshComponent* AsBody = Cast<USkeletalMeshComponent>(&Posed);
	for (int32 Bone = 0; Bone < Mask.Num(); ++Bone)
	{
		if (Mask[Bone])
		{
			BoneGone[Bone] = true;
			if (AsPosed)
			{
				AsPosed->SetBoneScaleByName(Posed.GetBoneName(Bone), FVector(0.001), EBoneSpaces::ComponentSpace);
			}
			else if (AsBody && !AsBody->IsBoneHiddenByName(Posed.GetBoneName(Bone)))
			{
				// A ragdoll: the part and everything on it hidden, its physics bodies gone with it.
				AsBody->HideBoneByName(Posed.GetBoneName(Bone), EPhysBodyOp::PBO_Term);
			}
		}
	}
	if (Pieces.IsEmpty() || !Box.IsValid)
	{
		return false;
	}
	OutAt = Box.GetCenter();
	AGoreGibActor::MakeRoom(1);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGoreGibActor* Gib = World.SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(), FTransform(OutAt), Params);
	if (!Gib)
	{
		return false;
	}
	UProceduralMeshComponent* Chunk = NewObject<UProceduralMeshComponent>(Gib);
	Chunk->SetupAttachment(Gib->GetRootComponent());
	Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chunk->SetCastShadow(true);
	Chunk->bReceivesDecals = false;
	for (int32 S = 0; S < Pieces.Num(); ++S)
	{
		FPiece& Piece = Pieces[S];
		for (FVector& P : Piece.Positions)
		{
			P -= OutAt;  // around the piece's middle, which tumbles
		}
		Chunk->CreateMeshSection(S, Piece.Positions, Piece.Triangles, Piece.Normals, Piece.UV0, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Chunk->SetMaterial(S, Posed.GetMaterial(Piece.MaterialIndex));
	}
	Chunk->RegisterComponent();
	Gib->SetChunk(Chunk);
	Gib->SetMade(colony::loose::Kind::Metal);
	const FVector Half = Box.GetExtent();
	const float Rest = static_cast<float>(FMath::Min3(Half.X, Half.Y, Half.Z)) * 0.8f;
	const float Spin = 420.0f * TumbleScale;
	const FRotator Tumble(FMath::FRandRange(-Spin, Spin), FMath::FRandRange(-Spin, Spin), FMath::FRandRange(-Spin, Spin));
	Gib->Throw(Velocity, Tumble, FMath::Max(Rest, 4.0f), false);
	AGoreGibActor::Track(Gib);
	return true;
}

double FSimMachineWreck::LowestZ(const USkinnedMeshComponent& Mesh) const
{
	if (!bReady)
	{
		return Mesh.Bounds.GetBox().Min.Z;
	}
	TArray<FMatrix44f> Skin;
	MachineWreckSkin(Mesh, InvRef, Skin);
	double Low = TNumericLimits<double>::Max();
	for (const int32 V : Samples)
	{
		const int32 Bone = VertexBone[V];
		if (BoneGone[Bone])
		{
			continue;
		}
		Low = FMath::Min(Low, static_cast<double>(Skin[Bone].TransformPosition(RefPosition[V]).Z));
	}
	return Low == TNumericLimits<double>::Max() ? Mesh.Bounds.GetBox().Min.Z : Low;
}

FVector FSimMachineWreck::RestCentre(const USkinnedMeshComponent& Mesh) const
{
	if (!bReady)
	{
		return Mesh.Bounds.Origin;
	}
	TArray<FMatrix44f> Skin;
	MachineWreckSkin(Mesh, InvRef, Skin);
	FBox Box(ForceInit);
	for (const int32 V : Samples)
	{
		const int32 Bone = VertexBone[V];
		if (BoneGone[Bone])
		{
			continue;
		}
		Box += FVector(Skin[Bone].TransformPosition(RefPosition[V]));
	}
	return Box.IsValid ? Box.GetCenter() : Mesh.Bounds.Origin;
}

void FSimMachineWreck::MarkGone(const USkinnedMeshComponent& Mesh, FName BoneName)
{
	const int32 Top = bReady ? Mesh.GetBoneIndex(BoneName) : INDEX_NONE;
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
	if (Top == INDEX_NONE || !Asset || !BoneGone.IsValidIndex(Top))
	{
		return;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	for (int32 B = 0; B < Ref.GetNum() && B < BoneGone.Num(); ++B)
	{
		if (B == Top || Ref.BoneIsChildOf(B, Top))
		{
			BoneGone[B] = true;
		}
	}
}
