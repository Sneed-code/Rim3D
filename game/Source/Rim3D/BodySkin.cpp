#include "BodySkin.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"

namespace
{
	constexpr int32 BodySkinMost = 120000;

	/** Points as they come: each cell takes one. */
	struct FBodySkinNet
	{
		double Cell = 1.3;
		TSet<FIntVector> Taken;
		TArray<BodySkin::FPoint>& Out;

		void Put(const FVector& At, int32 Part)
		{
			bool bAlready = false;
			Taken.Add(FIntVector(FMath::FloorToInt32(At.X / Cell), FMath::FloorToInt32(At.Y / Cell), FMath::FloorToInt32(At.Z / Cell)), &bAlready);
			if (!bAlready)
			{
				Out.Add({At, Part});
			}
		}

		/** Big faces (a machine's plates) are filled in between their corners. */
		void Fill(const FVector& A, const FVector& B, const FVector& C, int32 Part)
		{
			const double Long = FMath::Max3(FVector::Dist(A, B), FVector::Dist(B, C), FVector::Dist(C, A));
			const int32 Parts = FMath::Min(FMath::FloorToInt32(Long / (2.0 * Cell)), 60);
			for (int32 I = 0; Parts > 0 && I <= Parts + 1; ++I)
			{
				for (int32 J = 0; J <= Parts + 1 - I; ++J)
				{
					const double U = static_cast<double>(I) / (Parts + 1), W = static_cast<double>(J) / (Parts + 1);
					Put(A + (B - A) * U + (C - A) * W, Part);
				}
			}
		}
	};

	void BodySkinBones(const USkeletalMeshComponent& Mesh, const FTransform& Space, FBodySkinNet& Net, TArray<BodySkin::FPart>& Parts)
	{
		const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		// What is worn follows the body's skeleton: its bones are asked for by name.
		const USkinnedMeshComponent* Leader = Mesh.LeaderPoseComponent.Get();
		const USkinnedMeshComponent* Posed = Leader ? Leader : &Mesh;
		const TArray<FTransform>& Bones = Posed->GetComponentSpaceTransforms();
		const uint32 Count = Positions.GetNumVertices();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || Bones.IsEmpty())
		{
			return;
		}
		TArray<FMatrix44f> Skin;
		TArray<int32> Part;  // of each of the mesh's own bones
		Skin.SetNum(InvRef.Num());
		Part.Init(INDEX_NONE, InvRef.Num());
		for (int32 B = 0; B < InvRef.Num(); ++B)
		{
			const int32 From = Leader ? Leader->GetBoneIndex(Mesh.GetBoneName(B)) : B;
			const bool bKnown = Bones.IsValidIndex(From);
			Skin[B] = bKnown ? InvRef[B] * FMatrix44f(Bones[From].ToMatrixWithScale()) : FMatrix44f::Identity;
			const BodySkin::FPart Own{Posed, bKnown ? From : INDEX_NONE};
			Part[B] = Parts.IndexOfByPredicate([&Own](const BodySkin::FPart& One) { return One.Of == Own.Of && One.Bone == Own.Bone; });
			if (Part[B] == INDEX_NONE)
			{
				Part[B] = Parts.Add(Own);
			}
		}
		const FTransform ToSpace = Mesh.GetComponentTransform().GetRelativeTransform(Space);
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		TArray<FVector> Places;
		Places.Init(FVector::ZeroVector, static_cast<int32>(Count));
		TArray<int32> On;  // the part each goes with; none: not shown
		On.Init(INDEX_NONE, static_cast<int32>(Count));
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (!Mesh.IsMaterialSectionShown(Section.MaterialIndex, 0))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				const FVector3f Ref = Positions.VertexPosition(V);
				FVector3f Sum = FVector3f::ZeroVector;
				float Total = 0.0f, Most = 0.0f;
				int32 Best = INDEX_NONE;
				for (uint32 K = 0; K < Influences; ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
					if (W <= 0.0f || !Section.BoneMap.IsValidIndex(Local) || !Skin.IsValidIndex(Section.BoneMap[Local]))
					{
						continue;
					}
					Sum += FVector3f(Skin[Section.BoneMap[Local]].TransformPosition(Ref)) * W;
					Total += W;
					if (W > Most)
					{
						Most = W;
						Best = Part[Section.BoneMap[Local]];
					}
				}
				if (Total > 0.0f)
				{
					Places[static_cast<int32>(V)] = ToSpace.TransformPosition(FVector(Sum / Total));
					On[static_cast<int32>(V)] = Best;
					Net.Put(Places[static_cast<int32>(V)], Best);
				}
			}
		}
		TArray<uint32> Sides;
		Lod.MultiSizeIndexContainer.GetIndexBuffer(Sides);
		for (int32 T = 0; T + 2 < Sides.Num() && Net.Out.Num() < BodySkinMost; T += 3)
		{
			const int32 A = static_cast<int32>(Sides[T]), B = static_cast<int32>(Sides[T + 1]), C = static_cast<int32>(Sides[T + 2]);
			if (On.IsValidIndex(A) && On.IsValidIndex(B) && On.IsValidIndex(C) && On[A] != INDEX_NONE && On[B] != INDEX_NONE && On[C] != INDEX_NONE)
			{
				Net.Fill(Places[A], Places[B], Places[C], On[A]);
			}
		}
	}

	void BodySkinSolid(const UStaticMeshComponent& Mesh, const FTransform& Space, FBodySkinNet& Net, TArray<BodySkin::FPart>& Parts)
	{
		const UStaticMesh* Asset = Mesh.GetStaticMesh();
		const FStaticMeshRenderData* Data = Asset ? Asset->GetRenderData() : nullptr;
		if (!Data || Data->LODResources.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return;
		}
		const FStaticMeshLODResources& Lod = Data->LODResources[0];
		const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
		if (Positions.GetNumVertices() == 0 || !Positions.GetVertexData())
		{
			return;
		}
		const int32 Part = Parts.Add({&Mesh, INDEX_NONE});
		const FTransform ToSpace = Mesh.GetComponentTransform().GetRelativeTransform(Space);
		TArray<FVector> Places;
		Places.Reserve(static_cast<int32>(Positions.GetNumVertices()));
		for (uint32 V = 0; V < Positions.GetNumVertices(); ++V)
		{
			Net.Put(Places.Add_GetRef(ToSpace.TransformPosition(FVector(Positions.VertexPosition(V)))), Part);
		}
		const FIndexArrayView Corners = Lod.IndexBuffer.GetArrayView();
		for (int32 T = 0; T + 2 < Corners.Num() && Net.Out.Num() < BodySkinMost; T += 3)
		{
			const int32 A = static_cast<int32>(Corners[T]), B = static_cast<int32>(Corners[T + 1]), C = static_cast<int32>(Corners[T + 2]);
			if (Places.IsValidIndex(A) && Places.IsValidIndex(B) && Places.IsValidIndex(C))
			{
				Net.Fill(Places[A], Places[B], Places[C], Part);
			}
		}
	}
}

namespace BodySkin
{
	bool FPart::Now(FTransform& Out) const
	{
		const USceneComponent* From = Of.Get();
		if (!From)
		{
			return false;
		}
		Out = From->GetComponentTransform();
		if (Bone != INDEX_NONE)
		{
			const USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(From);
			if (!Skinned || !Skinned->GetComponentSpaceTransforms().IsValidIndex(Bone))
			{
				return false;
			}
			Out = Skinned->GetComponentSpaceTransforms()[Bone] * Out;
		}
		return true;
	}

	void Take(const AActor& Whose, const FTransform& Space, double CellCm, bool bHeld, TArray<FPoint>& OutPoints, TArray<FPart>& OutParts)
	{
		FBodySkinNet Net{CellCm, {}, OutPoints};
		TInlineComponentArray<USkeletalMeshComponent*> Skinned;
		Whose.GetComponents(Skinned);
		for (const USkeletalMeshComponent* Mesh : Skinned)
		{
			if (Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame)
			{
				BodySkinBones(*Mesh, Space, Net, OutParts);
			}
		}
		if (!bHeld)
		{
			return;
		}
		TInlineComponentArray<UStaticMeshComponent*> Solid;
		Whose.GetComponents(Solid);
		for (const UStaticMeshComponent* Mesh : Solid)
		{
			// (Not a glow or a mark on the ground: those cast no shadow.)
			if (Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame && Mesh->CastShadow)
			{
				BodySkinSolid(*Mesh, Space, Net, OutParts);
			}
		}
	}
}
