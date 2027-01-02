#include "MachineWreck.h"

#include <vector>

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"

#include "GoreGibActor.h"
#include "GoreSlack.h"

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
	return ThrowBones(World, Posed, BonesUnder(Asset->GetRefSkeleton(), Top), Velocity, OutAt);
}

TArray<int32> FSimMachineWreck::BonesUnder(const FReferenceSkeleton& Ref, int32 Top)
{
	TArray<int32> Bones;
	for (int32 B = 0; B < Ref.GetNum(); ++B)
	{
		if (B == Top || Ref.BoneIsChildOf(B, Top))
		{
			Bones.Add(B);
		}
	}
	return Bones;
}

int32 FSimMachineWreck::Shatter(UWorld& World, UPoseableMeshComponent& Posed, const TArray<int32>& Bones, const bodyshards::FFall& Fall, colony::loose::Kind Kind, const FVector& Middle, FVector& OutAt)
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
	// The skin on them as posed now, round the body's middle. Unreal's triangles go round the other way than the cutter's.
	bodyshards::FSkin Whole;
	TArray<int32> Moved;
	Moved.Init(INDEX_NONE, RefPosition.Num());
	int32 Count = 0;
	constexpr int32 Round[3] = {0, 2, 1};
	for (const FSection& Section : Sections)
	{
		Count += static_cast<int32>(Section.NumTriangles);
		for (uint32 T = 0; T < Section.NumTriangles; ++T)
		{
			const int32 Bone = VertexBone[Indices[Section.BaseIndex + T * 3]];
			if (!Mask.IsValidIndex(Bone) || !Mask[Bone])
			{
				continue;
			}
			for (const int32 C : Round)
			{
				const int32 V = static_cast<int32>(Indices[Section.BaseIndex + T * 3 + static_cast<uint32>(C)]);
				if (Moved[V] == INDEX_NONE)
				{
					const int32 VB = VertexBone[V] != INDEX_NONE ? VertexBone[V] : Bone;
					const FVector P = FVector(Skin[VB].TransformPosition(RefPosition[V])) - Middle;
					const FVector N = FVector(Skin[VB].TransformVector(RefNormal[V])).GetSafeNormal();
					Moved[V] = static_cast<int32>(Whole.Places.size());
					Whole.Places.push_back({static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z)});
					Whole.Normals.push_back({static_cast<float>(N.X), static_cast<float>(N.Y), static_cast<float>(N.Z)});
					Whole.Uv.push_back({UV[V].X, UV[V].Y});
				}
				Whole.Corners.push_back(static_cast<uint32_t>(Moved[V]));
			}
			Whole.Paint.push_back(Section.MaterialIndex);
		}
	}
	for (int32 Bone = 0; Bone < Mask.Num(); ++Bone)
	{
		if (Mask[Bone])
		{
			BoneGone[Bone] = true;
			Posed.SetBoneScaleByName(Posed.GetBoneName(Bone), FVector(0.001), EBoneSpaces::ComponentSpace);
		}
	}
	if (Whole.Paint.empty() || Count == 0)
	{
		return 0;
	}
	const int32 Most = FMath::Max(1, FMath::RoundToInt(1.3f * static_cast<float>(Fall.Most) * static_cast<float>(Whole.Paint.size()) / static_cast<float>(Count)));
	const std::vector<bodyshards::FLump> Lumps = bodyshards::Split(Whole, Fall.Lump, Most, static_cast<uint32_t>(FMath::Rand()));
	AGoreGibActor::MakeRoom(static_cast<int32>(Lumps.size()));
	int32 Thrown = 0;
	FVector Sum = FVector::ZeroVector;
	for (const bodyshards::FLump& Lump : Lumps)
	{
		const FVector At = Middle + FVector(Lump.Middle.X, Lump.Middle.Y, Lump.Middle.Z);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		AGoreGibActor* Gib = World.SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(), FTransform(At), Params);
		if (!Gib)
		{
			continue;
		}
		UProceduralMeshComponent* Chunk = NewObject<UProceduralMeshComponent>(Gib);
		Chunk->SetupAttachment(Gib->GetRootComponent());
		Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Chunk->SetCastShadow(true);
		Chunk->bReceivesDecals = false;
		// A section for each paint it has.
		TArray<int32> Paints;
		for (const int Paint : Lump.Skin.Paint)
		{
			Paints.AddUnique(Paint);
		}
		FBox Box(ForceInit);
		for (int32 S = 0; S < Paints.Num(); ++S)
		{
			TArray<FVector> Places, Normals;
			TArray<FVector2D> Uvs;
			TArray<int32> Triangles, Own;
			Own.Init(INDEX_NONE, static_cast<int32>(Lump.Skin.Places.size()));
			for (size_t T = 0; T < Lump.Skin.Paint.size(); ++T)
			{
				if (Lump.Skin.Paint[T] != Paints[S])
				{
					continue;
				}
				for (const int32 C : Round)
				{
					const size_t V = Lump.Skin.Corners[T * 3 + static_cast<size_t>(C)];
					int32& Mine = Own[static_cast<int32>(V)];
					if (Mine == INDEX_NONE)
					{
						const bodyshards::FPoint P = Lump.Skin.Places[V] - Lump.Middle;
						const bodyshards::FPoint& N = Lump.Skin.Normals[V];
						Mine = Places.Add(FVector(P.X, P.Y, P.Z));
						Normals.Add(FVector(N.X, N.Y, N.Z));
						Uvs.Add(FVector2D(Lump.Skin.Uv[V][0], Lump.Skin.Uv[V][1]));
						Box += Places.Last();
					}
					Triangles.Add(Mine);
				}
			}
			Chunk->CreateMeshSection(S, Places, Triangles, Normals, Uvs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Chunk->SetMaterial(S, Posed.GetMaterial(Paints[S]));
		}
		Chunk->RegisterComponent();
		Gib->SetChunk(Chunk);
		Gib->SetMade(Kind);
		const auto Chance = []() { return FMath::FRandRange(-1.0f, 1.0f); };
		const bodyshards::FPoint Way = bodyshards::Thrown(Fall, Lump.Middle, bodyshards::FPoint{}, bodyshards::FPoint{Chance(), Chance(), Chance()});
		const float Spin = 57.0f + 0.7f * Fall.Fast;
		const FVector Half = Box.GetExtent();
		Gib->Throw(FVector(Way.X, Way.Y, Way.Z), FRotator(Spin * Chance(), Spin * Chance(), Spin * Chance()), FMath::Max(static_cast<float>(FMath::Min3(Half.X, Half.Y, Half.Z)) * 0.8f, 2.0f), false);
		AGoreGibActor::Track(Gib);
		Sum += At;
		++Thrown;
	}
	OutAt = Thrown > 0 ? Sum / static_cast<double>(Thrown) : Middle;
	return Thrown;
}

AGoreGibActor* FSimMachineWreck::TearOffBone(UWorld& World, USkinnedMeshComponent& Posed, FName BoneName, const FVector& Velocity)
{
	const int32 Top = bReady ? Posed.GetBoneIndex(BoneName) : INDEX_NONE;
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Posed.GetSkinnedAsset());
	if (Top == INDEX_NONE || !Asset || !BoneGone.IsValidIndex(Top) || BoneGone[Top])
	{
		return nullptr;
	}
	FVector At;
	AGoreGibActor* Piece = nullptr;
	ThrowBones(World, Posed, BonesUnder(Asset->GetRefSkeleton(), Top), Velocity, At, 0.6f, &Piece);
	return Piece;
}

namespace
{
	/** The outline's gaps (directions no corner lies in) filled in from the nearest on either side. */
	void MachineWreckFillOutline(FGoreOutline& Outline, const bool (&Has)[FGoreOutline::Bins])
	{
		constexpr int32 N = FGoreOutline::Bins;
		const FGoreOutline Read = Outline;
		for (int32 B = 0; B < N; ++B)
		{
			if (Has[B])
			{
				continue;
			}
			int32 Before = 1;
			int32 After = 1;
			while (Before < N && !Has[(B - Before + N) % N])
			{
				++Before;
			}
			while (After < N && !Has[(B + After) % N])
			{
				++After;
			}
			const float T = static_cast<float>(Before) / static_cast<float>(Before + After);
			Outline.Radius[B] = FMath::Lerp(Read.Radius[(B - Before + N) % N], Read.Radius[(B + After) % N], T);
			Outline.Height[B] = FMath::Lerp(Read.Height[(B - Before + N) % N], Read.Height[(B + After) % N], T);
		}
	}

	int32 MachineWreckBin(const FVector& Offset, const FVector& Front, const FVector& Side)
	{
		const double Theta = FMath::Atan2(FVector::DotProduct(Offset, Side), FVector::DotProduct(Offset, Front));
		return FMath::Clamp(FMath::FloorToInt32((Theta < 0.0 ? Theta + 2.0 * UE_DOUBLE_PI : Theta) / (2.0 * UE_DOUBLE_PI) * FGoreOutline::Bins), 0, FGoreOutline::Bins - 1);
	}
}

bool FSimMachineWreck::MeasureCut(UPoseableMeshComponent& Posed, FName BoneName, bool bOnPiece, FSimWreckCut& Out) const
{
	const int32 Top = bReady ? Posed.GetBoneIndex(BoneName) : INDEX_NONE;
	const USkeletalMesh* Asset = Cast<USkeletalMesh>(Posed.GetSkinnedAsset());
	if (Top == INDEX_NONE || !Asset || !InvRef.IsValidIndex(Top))
	{
		return false;
	}
	TArray<bool> Mask;
	Mask.Init(false, InvRef.Num());
	for (const int32 Bone : BonesUnder(Asset->GetRefSkeleton(), Top))
	{
		Mask[Bone] = true;
	}
	// The triangles that hold on to both sides are the ones that tear: their corners are the edge.
	TSet<uint32> Rim;
	FVector3f Inside = FVector3f::ZeroVector;
	int32 InsideCount = 0;
	const auto Off = [&](uint32 V) { return VertexBone.IsValidIndex(V) && Mask.IsValidIndex(VertexBone[V]) && Mask[VertexBone[V]]; };
	for (int32 T = 0; T + 2 < Indices.Num(); T += 3)
	{
		const bool bOff[3] = {Off(Indices[T]), Off(Indices[T + 1]), Off(Indices[T + 2])};
		const int32 Count = (bOff[0] ? 1 : 0) + (bOff[1] ? 1 : 0) + (bOff[2] ? 1 : 0);
		for (int32 C = 0; C < 3 && Count > 0; ++C)
		{
			if (Count < 3 && bOff[C] == bOnPiece)
			{
				Rim.Add(Indices[T + C]);
			}
			if (bOff[C])
			{
				Inside += RefPosition[Indices[T + C]];
				++InsideCount;
			}
		}
	}
	if (Rim.Num() < 6 || InsideCount == 0)
	{
		return false;
	}
	FVector3f Middle = FVector3f::ZeroVector;
	for (const uint32 V : Rim)
	{
		Middle += RefPosition[V];
	}
	Middle /= static_cast<float>(Rim.Num());
	TArray<float> LostShare;
	const FSkeletalMeshRenderData* Data = Asset->GetResourceForRendering();
	if (!bOnPiece && Data && Data->LODRenderData.Num() > 0)
	{
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		LostShare.Init(0.0f, RefPosition.Num());
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && Rim.Num() > 0; ++V)
			{
				if (!Rim.Contains(V) || V >= Weights.GetNumVertices())
				{
					continue;
				}
				float Lost = 0.0f;
				float All = 0.0f;
				for (uint32 K = 0; K < Weights.GetMaxBoneInfluences(); ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
					if (W > 0.0f && Section.BoneMap.IsValidIndex(Local))
					{
						All += W;
						Lost += Mask.IsValidIndex(Section.BoneMap[Local]) && Mask[Section.BoneMap[Local]] ? W : 0.0f;
					}
				}
				LostShare[V] = All > 0.0f ? Lost / All : 0.0f;
			}
		}
	}
	Inside /= static_cast<float>(InsideCount);
	// Measured in the pose it was modelled in and carried by its bone, so one that is loaded dead measures the same.
	FTransform Held = Posed.GetBoneTransformByName(BoneName, EBoneSpaces::ComponentSpace) * Posed.GetComponentTransform();
	Held.SetScale3D(Posed.GetComponentTransform().GetScale3D());
	const auto Place = [&](const FVector3f& P) { return Held.TransformPosition(FVector(InvRef[Top].TransformPosition(P))); };
	// The hidden bones shrink to a point, and skin that partly followed them is drawn in towards it: the edge as it will be drawn.
	const auto Drawn = [&](uint32 V)
	{
		const FVector P = Place(RefPosition[V]);
		return bOnPiece || !LostShare.IsValidIndex(V) ? P : FMath::Lerp(P, Held.GetLocation(), static_cast<double>(LostShare[V]));
	};
	Out.At = Place(Middle);
	const FVector Away = (Place(Inside) - Out.At).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	Out.Outward = bOnPiece ? -Away : Away;
	Out.Front = FVector::CrossProduct(Out.Outward, FMath::Abs(Out.Outward.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(Out.Outward, Out.Front);
	TArray<float> Reach;
	for (const uint32 V : Rim)
	{
		const FVector D = Drawn(V) - Out.At;
		Reach.Add(static_cast<float>((D - Out.Outward * FVector::DotProduct(D, Out.Outward)).Size()));
	}
	Reach.Sort();
	const float Usual = FMath::Max(Reach[Reach.Num() / 2], 1.0f);
	bool Has[FGoreOutline::Bins] = {};
	Out.Outline = FGoreOutline();
	for (const uint32 V : Rim)
	{
		const FVector D = Drawn(V) - Out.At;
		const float High = static_cast<float>(FVector::DotProduct(D, Out.Outward));
		const float R = static_cast<float>((D - Out.Outward * High).Size());
		if (R > Usual * 1.8f || R < Usual * 0.35f)
		{
			continue;  // a cord or a tooth that happens to cross, not the skin
		}
		const int32 Bin = MachineWreckBin(D, Out.Front, Side);
		if (!Has[Bin] || R > Out.Outline.Radius[Bin])
		{
			Out.Outline.Radius[Bin] = R;
			Out.Outline.Height[Bin] = FMath::Clamp(High, -Usual, Usual);
			Has[Bin] = true;
		}
	}
	MachineWreckFillOutline(Out.Outline, Has);
	Out.Outline.bValid = true;
	Out.RadiusCm = Usual;
	return true;
}

bool FSimMachineWreck::MeasureWound(UPoseableMeshComponent& Posed, FName BoneName, const FVector& Toward, float RadiusCm, FSimWreckCut& Out) const
{
	const int32 Bone = bReady ? Posed.GetBoneIndex(BoneName) : INDEX_NONE;
	if (Bone == INDEX_NONE || !InvRef.IsValidIndex(Bone) || RadiusCm <= 0.0f)
	{
		return false;
	}
	FTransform Held = Posed.GetBoneTransformByName(BoneName, EBoneSpaces::ComponentSpace) * Posed.GetComponentTransform();
	Held.SetScale3D(Posed.GetComponentTransform().GetScale3D());
	const auto Place = [&](int32 V) { return Held.TransformPosition(FVector(InvRef[Bone].TransformPosition(RefPosition[V]))); };
	int32 Best = INDEX_NONE;
	double Furthest = -TNumericLimits<double>::Max();
	for (int32 V = 0; V < VertexBone.Num(); ++V)
	{
		if (VertexBone[V] == Bone)
		{
			const double Far = FVector::DotProduct(Place(V) - Held.GetLocation(), Toward);
			if (Far > Furthest)
			{
				Furthest = Far;
				Best = V;
			}
		}
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	Out.At = Place(Best);
	const int32 Above = Posed.GetBoneIndex(Posed.GetParentBone(BoneName));
	FVector Normal = FVector::ZeroVector;
	TArray<FVector> Near;
	for (int32 V = 0; V < VertexBone.Num(); ++V)
	{
		const FVector P = Place(V);
		if (FVector::DistSquared(P, Out.At) < FMath::Square(1.6 * RadiusCm))
		{
			const FVector N = Held.TransformVectorNoScale(FVector(InvRef[Bone].TransformVector(RefNormal[V]))).GetSafeNormal();
			if (FVector::DotProduct(N, Toward) > 0.2)
			{
				Normal += VertexBone[V] == Bone || VertexBone[V] == Above ? N : FVector::ZeroVector;
				Near.Add(P);
			}
		}
	}
	Out.Outward = Normal.GetSafeNormal(UE_SMALL_NUMBER, Toward);
	Out.Front = FVector::CrossProduct(Out.Outward, FMath::Abs(Out.Outward.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(Out.Outward, Out.Front);
	// How the skin curves away from the middle on each side.
	bool Has[FGoreOutline::Bins] = {};
	int32 Known = 0;
	Out.Outline = FGoreOutline();
	for (const FVector& P : Near)
	{
		const FVector D = P - Out.At;
		const float High = static_cast<float>(FVector::DotProduct(D, Out.Outward));
		const float R = static_cast<float>((D - Out.Outward * High).Size());
		if (R < 0.6f * RadiusCm || High > 0.15f * RadiusCm)
		{
			continue;  // too near the middle to tell, or a limb that stands beside the hole
		}
		const int32 Bin = MachineWreckBin(D, Out.Front, Side);
		const float Edge = High * FMath::Square(RadiusCm / R);
		Out.Outline.Height[Bin] = Has[Bin] ? FMath::Max(Out.Outline.Height[Bin], Edge) : Edge;
		Out.Outline.Radius[Bin] = RadiusCm;
		Known += Has[Bin] ? 0 : 1;
		Has[Bin] = true;
	}
	if (Known < 6)
	{
		return false;
	}
	MachineWreckFillOutline(Out.Outline, Has);
	for (int32 B = 0; B < FGoreOutline::Bins; ++B)
	{
		// Longer one way than the other, and never round.
		const float Angle = static_cast<float>(B) * 2.0f * UE_PI / FGoreOutline::Bins;
		Out.Outline.Radius[B] *= 0.84f + 0.22f * FMath::Abs(FMath::Sin(Angle)) + 0.05f * FMath::Sin(5.0f * Angle) + 0.03f * FMath::Sin(9.0f * Angle + 1.0f);
		Out.Outline.Height[B] += 0.5f;  // over the skin, not in it
		for (int32 Ring = 0; Ring <= FGoreOutline::Rings; ++Ring)
		{
			Out.Outline.Inner[Ring][B] = 0.5f + (Out.Outline.Height[B] - 0.5f) * FMath::Square(static_cast<float>(Ring) / FGoreOutline::Rings);
		}
	}
	Out.Outline.bInner = true;
	Out.Outline.bValid = true;
	Out.RadiusCm = RadiusCm;
	return true;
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

namespace
{
	/** A bone that hangs limp once its creature's head is off, with all that is on it. */
	struct FMachineWreckFlap
	{
		int32 Bone = INDEX_NONE;
		bool bJaw = false;
		FVector Hinge = FVector::ZeroVector;
		TArray<bool> On;  // by bone
	};

	/** The jaw and the ears among the bones of a piece, by their names, as the rule for joints knows them (LooseRules.json). The jaw first. */
	void MachineWreckFlaps(const FReferenceSkeleton& Ref, const TArray<bool>& Mask, TFunctionRef<FVector(int32)> At, TArray<FMachineWreckFlap>& Out)
	{
		int32 Ears = 0;
		for (int32 B = 0; B < Ref.GetNum() && B < Mask.Num(); ++B)
		{
			const FString Name = Ref.GetBoneName(B).ToString();
			const FString Lower = Name.ToLower();
			const int32 Ear = Lower.Find(TEXT("ear"));
			const bool bJaw = Lower.Contains(TEXT("jaw")) && !Lower.Contains(TEXT("upper"));
			// ("ear" alone, not the end of another word: a bear's bones all have it.)
			const bool bEar = Ear != INDEX_NONE && (Ear == 0 || !FChar::IsAlpha(Name[Ear - 1]) || (FChar::IsUpper(Name[Ear]) && FChar::IsLower(Name[Ear - 1]))) &&
				(Ear + 3 >= Name.Len() || !FChar::IsLower(Name[Ear + 3]));
			if (!Mask[B] || (!bJaw && !(bEar && Ears < 2)) || (bJaw && Out.Num() > 0 && Out[0].bJaw) ||
				Out.ContainsByPredicate([B](const FMachineWreckFlap& Flap) { return Flap.On[B]; }))
			{
				continue;
			}
			FMachineWreckFlap Flap;
			Flap.Bone = B;
			Flap.bJaw = bJaw;
			Flap.Hinge = At(B);
			Flap.On.Init(false, Ref.GetNum());
			for (int32 Under = B; Under < Ref.GetNum(); ++Under)
			{
				Flap.On[Under] = Under == B || Ref.BoneIsChildOf(Under, B);
			}
			Ears += bJaw ? 0 : 1;
			Out.Insert(MoveTemp(Flap), bJaw ? 0 : Out.Num());
		}
	}

	/** How far a jaw drops open and an ear turns, fully on. */
	constexpr float MachineWreckJawDeg = 28.0f;
	constexpr float MachineWreckEarDeg = 40.0f;

	TUniquePtr<FGoreSlack> MachineWreckSlack(AActor& Piece, const TArray<FMachineWreckFlap>& Flaps, TArray<TArray<FVector>>&& Points, const TArray<TArray<int32>>& Bones)
	{
		// Where the head's own flesh is, and each flap's.
		TArray<FVector> Middle;
		Middle.Init(FVector::ZeroVector, Flaps.Num() + 1);
		TArray<int32> Count;
		Count.Init(0, Flaps.Num() + 1);
		for (int32 S = 0; S < Points.Num(); ++S)
		{
			for (int32 V = 0; V < Points[S].Num(); ++V)
			{
				const int32 Bone = Bones[S][V];
				const int32 Found = Flaps.IndexOfByPredicate([Bone](const FMachineWreckFlap& Flap) { return Flap.On.IsValidIndex(Bone) && Flap.On[Bone]; });
				const int32 Of = Found == INDEX_NONE ? Flaps.Num() : Found;
				Middle[Of] += Points[S][V];
				++Count[Of];
			}
		}
		for (int32 I = 0; I < Middle.Num(); ++I)
		{
			Middle[I] /= static_cast<double>(FMath::Max(Count[I], 1));
		}
		const auto Metres = [](const FVector& V) { return colony::loose::V3{static_cast<float>(V.X * 0.01), static_cast<float>(V.Y * 0.01), static_cast<float>(V.Z * 0.01)}; };
		TUniquePtr<FGoreSlack> Slack = MakeUnique<FGoreSlack>(MoveTemp(Points));
		FVector JawAxis = FVector::ZeroVector;
		int32 Ears = 0;
		for (int32 F = 0; F < Flaps.Num(); ++F)
		{
			const FMachineWreckFlap& Flap = Flaps[F];
			const auto Has = [&](int32 S, int32 V) { return Flap.On.IsValidIndex(Bones[S][V]) && Flap.On[Bones[S][V]]; };
			const colony::loose::V3 Opens = colony::loose::openingAxis(Metres(Flap.Hinge), Metres(Middle[F]), Metres(Middle.Last()));
			if (Flap.bJaw)
			{
				const FVector Axis(Opens.x, Opens.y, Opens.z);
				if (Slack->AddFlap("jawOpen", Flap.Hinge, Axis, MachineWreckJawDeg, 0.55f, Has))
				{
					JawAxis = Axis;
					Slack->AddTongue(&Piece, Flap.Hinge, Axis, static_cast<int32>(Piece.GetUniqueID()));
				}
			}
			else if (!JawAxis.IsZero())
			{
				// Backwards: the way the jaw opens takes what stands on the head forwards, so the other way round.
				Slack->AddFlap(Ears++ == 0 ? "earBackL" : "earBackR", Flap.Hinge, -JawAxis, MachineWreckEarDeg, 1.0f, Has);
			}
		}
		if (Slack->IsEmpty())
		{
			Slack.Reset();
		}
		return Slack;
	}
}

bool FSimMachineWreck::ThrowBones(UWorld& World, USkinnedMeshComponent& Posed, const TArray<int32>& Bones, const FVector& Velocity, FVector& OutAt, float TumbleScale, AGoreGibActor** OutFlesh)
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
		TArray<int32> Bone;  // each point's own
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
					Piece.Bone.Add(VB);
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
	// The joints of what will hang limp on it, before its bones are hidden.
	TArray<FMachineWreckFlap> Flaps;
	if (const USkeletalMesh* Asset = OutFlesh ? Cast<USkeletalMesh>(Posed.GetSkinnedAsset()) : nullptr)
	{
		MachineWreckFlaps(Asset->GetRefSkeleton(), Mask, [&](int32 B) { return Posed.GetBoneTransform(B).GetLocation(); }, Flaps);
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
	TArray<TArray<FVector>> Points;
	TArray<TArray<int32>> PointBones;
	for (int32 S = 0; S < Pieces.Num(); ++S)
	{
		FPiece& Piece = Pieces[S];
		for (FVector& P : Piece.Positions)
		{
			P -= OutAt;  // around the piece's middle, which tumbles
		}
		if (!Flaps.IsEmpty())
		{
			Points.Add(Piece.Positions);
			PointBones.Add(Piece.Bone);
		}
		Chunk->CreateMeshSection(S, Piece.Positions, Piece.Triangles, Piece.Normals, Piece.UV0, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Chunk->SetMaterial(S, Posed.GetMaterial(Piece.MaterialIndex));
	}
	Chunk->RegisterComponent();
	Gib->SetChunk(Chunk);
	Gib->SetMade(OutFlesh ? colony::loose::Kind::Flesh : colony::loose::Kind::Metal);
	if (OutFlesh)
	{
		Gib->SetWet(true);
		if (!Flaps.IsEmpty())
		{
			for (FMachineWreckFlap& Flap : Flaps)
			{
				Flap.Hinge -= OutAt;
			}
			Gib->SetSlack(MachineWreckSlack(*Gib, Flaps, MoveTemp(Points), PointBones));
		}
		*OutFlesh = Gib;
	}
	const FVector Half = Box.GetExtent();
	const float Rest = static_cast<float>(FMath::Min3(Half.X, Half.Y, Half.Z)) * 0.8f;
	const float Spin = 420.0f * TumbleScale;
	const FRotator Tumble(FMath::FRandRange(-Spin, Spin), FMath::FRandRange(-Spin, Spin), FMath::FRandRange(-Spin, Spin));
	Gib->Throw(Velocity, Tumble, FMath::Max(Rest, 4.0f), OutFlesh != nullptr);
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

int32 FSimMachineWreck::CountGone() const
{
	int32 Count = 0;
	for (const bool bGone : BoneGone)
	{
		Count += bGone ? 1 : 0;
	}
	return Count;
}

void FSimMachineWreck::SkinByBone(int32 Most, TArray<TArray<FVector>>& Out) const
{
	Out.Reset();
	Out.SetNum(InvRef.Num());
	TArray<int32> Count;
	Count.Init(0, InvRef.Num());
	for (const int32 Bone : VertexBone)
	{
		if (Count.IsValidIndex(Bone))
		{
			++Count[Bone];
		}
	}
	TArray<int32> Seen;
	Seen.Init(0, InvRef.Num());
	for (int32 V = 0; V < VertexBone.Num(); ++V)
	{
		const int32 Bone = VertexBone[V];
		if (Count.IsValidIndex(Bone) && !IsBoneGone(Bone) && Seen[Bone]++ % FMath::Max(1, Count[Bone] / FMath::Max(1, Most)) == 0)
		{
			Out[Bone].Add(FVector(RefPosition[V]));
		}
	}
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
