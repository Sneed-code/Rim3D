// A burst trunk's torso cut into five chunks of the body's own skin and clothes (GoreOrgans.h, GoreSliceTorso;
// docs/design/body-health.md "Trunks burst"). sneed, 2026-11-23: "the balls of flesh that come from the torso gibbing
// should have chunks of the torso including breasts etc"; 2026-12-02: "break it into 5 chunks with good gore interior
// that's realistic: pelvis, breasts / upper and three parts in the middle". Every open edge of a chunk's skin is closed
// by a cross-section cap (GoreTorsoCap.h).

#include "Animation/MorphTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

#include "ClothSubsystem.h"
#include "GoreGibActor.h"
#include "GoreClothTear.h"
#include "GoreOrgans.h"
#include "GoreOrganShapes.h"
#include "GoreRag.h"
#include "GoreStump.h"
#include "GoreTorsoCap.h"
#include "HarpyArt.h"
#include "MakeHumanArt.h"

namespace
{
	/** One vertex of a mesh as drawn now (world), with what the slicing needs to know about its bones. */
	struct FGoreTorsoVertex
	{
		FVector P = FVector::ZeroVector;
		FVector N = FVector::UpVector;
		FVector T = FVector::ForwardVector;
		FVector2D UV0 = FVector2D::ZeroVector;
		FVector2D UV1 = FVector2D::ZeroVector;
		FVector2D UV2 = FVector2D::ZeroVector;  // (a grown part's material reads what each piece of it is here)
		FColor Colour = FColor::White;
		bool bFlip = false;    // its texture lies mirrored
		float Torso = 0.0f;    // the share of its weight on the torso's bones
		float Hanging = 0.0f;  // on what hangs from the pelvis (GoreTorsoBones)
		float Tail = 0.0f;     // on a tail (a chain that hangs there)
		bool bRead = false;
	};

	struct FGoreTorsoSection
	{
		int32 Material = 0;
		TArray<int32> Triangles;  // global vertex indices, three a triangle
	};

	/** A mesh read: every vertex skinned to where it is drawn now, and its sections' triangles. */
	struct FGoreTorsoMesh
	{
		const USkinnedMeshComponent* Mesh = nullptr;
		TArray<FGoreTorsoVertex> Vertices;
		TArray<FGoreTorsoSection> Sections;
		bool bSkin = false;
		bool bWhole = false;  // a part with a skeleton of its own (wings): not cut, thrown whole
		int32 UVCount = 1;
		goreshape::TearKind Tear = goreshape::TearKind::Skin;  // a garment: how it tears
		goreshape::C4 Cloth = goreshape::C4(0.2f, 0.19f, 0.18f, 0.7f);
	};

	/** The torso's bones: the pelvis and everything under it but the legs, the arms and the neck with the head. `OutHanging`: those
	 *  that hang off the pelvis and stay with it whole, wherever they reach: the genitals and a tail, or any chain of three bones or
	 *  more that is neither the spine nor a leg. `OutTail`: such a chain. */
	void GoreTorsoBones(const FReferenceSkeleton& Ref, TArray<bool>& Out, TArray<bool>& OutHanging, TArray<bool>& OutTail)
	{
		Out.Init(false, Ref.GetNum());
		OutHanging.Init(false, Ref.GetNum());
		OutTail.Init(false, Ref.GetNum());
		const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis"));
		if (Pelvis == INDEX_NONE)
		{
			return;
		}
		TArray<int32> Away;
		for (const TCHAR* Name : {TEXT("thigh_l"), TEXT("thigh_r"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("neck_01"), TEXT("head")})
		{
			const int32 Index = Ref.FindBoneIndex(Name);
			if (Index != INDEX_NONE)
			{
				Away.Add(Index);
			}
		}
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			if (i != Pelvis && !Ref.BoneIsChildOf(i, Pelvis))
			{
				continue;
			}
			bool bAway = false;
			for (const int32 A : Away)
			{
				bAway = bAway || i == A || Ref.BoneIsChildOf(i, A);
			}
			Out[i] = !bAway;
		}
		const int32 Genital = Ref.FindBoneIndex(TEXT("genital"));
		const int32 Spine = Ref.FindBoneIndex(TEXT("spine_01"));
		for (int32 Top = Pelvis + 1; Top < Ref.GetNum(); ++Top)
		{
			if (!Out[Top] || Top == Spine || (Top != Genital && Ref.GetParentIndex(Top) != Pelvis))
			{
				continue;
			}
			TArray<int32> Under;
			for (int32 i = Top; i < Ref.GetNum(); ++i)
			{
				if (i == Top || Ref.BoneIsChildOf(i, Top))
				{
					Under.Add(i);
				}
			}
			for (const int32 i : Under)
			{
				OutHanging[i] = OutHanging[i] || Top == Genital || Under.Num() >= 3;
				OutTail[i] = OutTail[i] || (Top != Genital && Under.Num() >= 3);
			}
		}
	}

	/** Reads a mesh as it is drawn now. False if its vertices or triangles keep no copy to read (a cooked build). */
	bool GoreTorsoRead(const USkinnedMeshComponent& Mesh, bool bAllSections, FGoreTorsoMesh& Out, int32 WantLod = 0)
	{
		const USkeletalMesh* Asset = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
		FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return false;
		}
		const int32 LodIndex = FMath::Min(WantLod, Data->LODRenderData.Num() - 1);
		FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[LodIndex];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& Surface = Lod.StaticVertexBuffers.StaticMeshVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		const FColorVertexBuffer& Colours = Lod.StaticVertexBuffers.ColorVertexBuffer;
		const bool bColours = Colours.GetNumVertices() == Count && Colours.GetVertexData() != nullptr;
		const TArray<FMatrix44f>& InvRef = Asset->GetRefBasesInvMatrix();
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count || Surface.GetNumVertices() != Count ||
			!Surface.GetTangentData() || !Surface.GetTexCoordData() || InvRef.Num() != Ref.GetNum())
		{
			return false;
		}
		TArray<uint32> Indices;
		Lod.MultiSizeIndexContainer.GetIndexBuffer(Indices);
		if (Indices.Num() == 0)
		{
			return false;
		}
		TArray<bool> TorsoBone;
		TArray<bool> HangingBone;
		TArray<bool> TailBone;
		GoreTorsoBones(Ref, TorsoBone, HangingBone, TailBone);
		// Each bone's skinning matrix as drawn now (a mesh following another's pose reads that pose).
		TArray<FMatrix44f> Skin;
		Skin.SetNum(Ref.GetNum());
		for (int32 b = 0; b < Ref.GetNum(); ++b)
		{
			Skin[b] = InvRef[b] * FMatrix44f(Mesh.GetBoneTransform(b).ToMatrixWithScale());
		}
		// The body's shape sliders (morph targets) move the vertices before they are skinned.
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
				if (FMath::Abs(W) < 0.01f || !Morph->GetMorphLODModels().IsValidIndex(LodIndex))
				{
					continue;
				}
				for (const FMorphTargetDelta& Delta : Morph->GetMorphLODModels()[LodIndex].Vertices)
				{
					if (Delta.SourceIdx < Count)
					{
						Shaped[Delta.SourceIdx] += Delta.PositionDelta * W;
					}
				}
			}
		}
		Out.Mesh = &Mesh;
		Out.Vertices.SetNum(Count);
		Out.UVCount = static_cast<int32>(Surface.GetNumTexCoords());
		const uint32 Influences = Weights.GetMaxBoneInfluences();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			if (!bAllSections && !const_cast<USkinnedMeshComponent&>(Mesh).IsMaterialSectionShown(Section.MaterialIndex, LodIndex))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				FVector3f P = FVector3f::ZeroVector;
				FVector3f N = FVector3f::ZeroVector;
				FVector3f T = FVector3f::ZeroVector;
				float Total = 0.0f;
				float Torso = 0.0f;
				float Hanging = 0.0f;
				float Tail = 0.0f;
				const FVector3f RefN = FVector3f(Surface.VertexTangentZ(V));
				const FVector3f RefT = FVector3f(Surface.VertexTangentX(V));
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
					N += FVector3f(Skin[Bone].TransformVector(RefN)) * W;
					T += FVector3f(Skin[Bone].TransformVector(RefT)) * W;
					Total += W;
					Torso += TorsoBone.IsValidIndex(Bone) && TorsoBone[Bone] ? W : 0.0f;
					Hanging += HangingBone.IsValidIndex(Bone) && HangingBone[Bone] ? W : 0.0f;
					Tail += TailBone.IsValidIndex(Bone) && TailBone[Bone] ? W : 0.0f;
				}
				if (Total <= 0.0f)
				{
					continue;
				}
				FGoreTorsoVertex& Out1 = Out.Vertices[V];
				// The bones' world transforms already hold the component's place, so this is world space.
				Out1.P = FVector(P / Total);
				Out1.N = FVector(N).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				Out1.T = FVector(T).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
				Out1.UV0 = FVector2D(Surface.GetVertexUV(V, 0));
				Out1.UV1 = Out.UVCount > 1 ? FVector2D(Surface.GetVertexUV(V, 1)) : Out1.UV0;
				Out1.UV2 = Out.UVCount > 2 ? FVector2D(Surface.GetVertexUV(V, 2)) : FVector2D::ZeroVector;
				Out1.Colour = bColours ? Colours.VertexColor(V) : FColor::White;
				Out1.bFlip = Surface.VertexTangentZ(V).W < 0.0f;
				Out1.Torso = Torso / Total;
				Out1.Hanging = Hanging / Total;
				Out1.Tail = Tail / Total;
				Out1.bRead = true;
			}
			FGoreTorsoSection& Kept = Out.Sections.AddDefaulted_GetRef();
			Kept.Material = Section.MaterialIndex;
			for (uint32 t = 0; t < Section.NumTriangles; ++t)
			{
				const uint32 Base = Section.BaseIndex + t * 3;
				if (Base + 2 >= static_cast<uint32>(Indices.Num()))
				{
					break;
				}
				Kept.Triangles.Add(static_cast<int32>(Indices[Base]));
				Kept.Triangles.Add(static_cast<int32>(Indices[Base + 1]));
				Kept.Triangles.Add(static_cast<int32>(Indices[Base + 2]));
			}
		}
		return Out.Sections.Num() > 0;
	}

	/** One material's part of a slab, copied from one mesh. */
	struct FGoreSlabPart
	{
		int32 Material = 0;
		TMap<int32, int32> Remap;
		TArray<FVector> P;
		TArray<FVector> N;
		TArray<FProcMeshTangent> T;
		TArray<FVector2D> UV0;
		TArray<FVector2D> UV1;
		TArray<FVector2D> UV2;
		TArray<FColor> C;
		TArray<int32> I;
	};

	struct FGoreSlab
	{
		// Per mesh read, its parts by material.
		TArray<TArray<FGoreSlabPart>> Parts;
		TArray<int32> SkinTriangles;  // the bare skin's triangles in it (global vertex indices of the skin mesh)
		FVector Sum = FVector::ZeroVector;
		double Count = 0.0;
		FVector NormalSum = FVector::ZeroVector;
		bool bFatty = false;
		bool bGenital = false;
		int32 Band = 0;
	};

	/** The trunk's line and frame for the cuts and their caps (world space). */
	struct FGoreTorsoFrame
	{
		TArray<FVector> Line;    // the pelvis bone, the spine's bones, the neck's base
		TArray<float> Along;     // cm along the line to each of them
		float Cuts[4] = {};      // the four cuts between the five bands, cm along the line, rising
		FVector Front = FVector::ForwardVector;
		FVector Left = FVector(0.0, -1.0, 0.0);

		/** How far along the line `P` lies (below the pelvis or past the neck the end segments carry on), and that point. */
		float AlongOf(const FVector& P, FVector& OutPoint) const
		{
			float Best = 0.0f;
			double BestD = TNumericLimits<double>::Max();
			OutPoint = Line.Num() > 0 ? Line[0] : P;
			for (int32 i = 0; i + 1 < Line.Num(); ++i)
			{
				const FVector A = Line[i];
				const FVector B = Line[i + 1];
				const double Len2 = FMath::Max((B - A).SizeSquared(), 1e-4);
				double T = FVector::DotProduct(P - A, B - A) / Len2;
				T = FMath::Clamp(T, i == 0 ? -1.0 : 0.0, i + 2 == Line.Num() ? 2.0 : 1.0);
				const FVector On = A + (B - A) * T;
				const double D = FVector::DistSquared(P, On);
				if (D < BestD)
				{
					BestD = D;
					OutPoint = On;
					Best = Along[i] + static_cast<float>(T * FMath::Sqrt(Len2));
				}
			}
			return Best;
		}
	};

	/** A shape of threads, torn edges and soaked cloth (GoreClothTear.h) as a component of its own: drawn up close only, `FarCm`. */
	void GoreSlabFray(AActor* Owner, goreshape::Mesh& Shape, const FVector& Middle, float FarCm, FGoreRag* Rag)
	{
		UMaterialInterface* Material = GoreFrayMaterial();
		if (Shape.T.empty() || !Material)
		{
			return;
		}
		for (goreshape::V3& Point : Shape.P)
		{
			Point = Point - goreshape::V3(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), static_cast<float>(Middle.Z));
		}
		Shape.computeNormals();
		UProceduralMeshComponent* Made = GoreShapeComponent(Owner, Shape, FLinearColor::White, Material);
		Made->SetCastShadow(false);
		Made->SetCullDistance(FarCm);
		Made->SetupAttachment(Owner->GetRootComponent());
		Made->RegisterComponent();
		if (Rag)
		{
			TArray<FVector> Points;
			TArray<FVector> Normals;
			Points.Reserve(static_cast<int32>(Shape.P.size()));
			Normals.Reserve(static_cast<int32>(Shape.P.size()));
			for (size_t k = 0; k < Shape.P.size(); ++k)
			{
				Points.Add(FVector(Shape.P[k].x, Shape.P[k].y, Shape.P[k].z));
				Normals.Add(FVector(Shape.N[k].x, Shape.N[k].y, Shape.N[k].z));
			}
			Rag->AddDrawn(*Made, 0, Points, Normals, false);
		}
	}

	goreshape::V3 GoreV3(const FVector& P)
	{
		return goreshape::V3(static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z));
	}

	FGoreSlabPart& GoreSlabPartFor(FGoreSlab& Slab, int32 MeshIndex, int32 Material)
	{
		TArray<FGoreSlabPart>& Parts = Slab.Parts[MeshIndex];
		for (FGoreSlabPart& Part : Parts)
		{
			if (Part.Material == Material)
			{
				return Part;
			}
		}
		FGoreSlabPart& Part = Parts.AddDefaulted_GetRef();
		Part.Material = Material;
		return Part;
	}

	void GoreSlabAddTriangle(FGoreSlab& Slab, FGoreSlabPart& Part, const FGoreTorsoMesh& Read, const int32 Corners[3])
	{
		for (int32 k = 0; k < 3; ++k)
		{
			const int32 V = Corners[k];
			if (const int32* Found = Part.Remap.Find(V))
			{
				Part.I.Add(*Found);
				continue;
			}
			const FGoreTorsoVertex& Vertex = Read.Vertices[V];
			const int32 New = Part.P.Add(Vertex.P);
			Part.N.Add(Vertex.N);
			Part.T.Add(FProcMeshTangent(Vertex.T, Vertex.bFlip));
			Part.UV0.Add(Vertex.UV0);
			Part.UV1.Add(Vertex.UV1);
			Part.UV2.Add(Vertex.UV2);
			Part.C.Add(Vertex.Colour);
			Part.Remap.Add(V, New);
			Part.I.Add(New);
			Slab.Sum += Vertex.P;
			Slab.Count += 1.0;
		}
	}

	/** The raw flesh of a chunk in what M_GoreCut reads (GoreCutShader.h). World space; Unreal's clockwise fronts. */
	struct FGoreRaw
	{
		TArray<FVector> P;
		TArray<FColor> C;
		TArray<FVector2D> Plane;   // the cut's own plane, cm
		TArray<FVector2D> Tissue;  // which part, and how far out or how pale
		TArray<int32> I;

		int32 Add(const FVector& Point, const FColor& Colour, const FVector2D& At, const FVector2D& Kind)
		{
			C.Add(Colour);
			Plane.Add(At);
			Tissue.Add(Kind);
			return P.Add(Point);
		}
	};

	/** A point of a clipped triangle as a vertex of its own: a mix of three. */
	FGoreTorsoVertex GoreTorsoMix(const FGoreTorsoMesh& Read, const goreshape::BandClip::Point& Point)
	{
		FGoreTorsoVertex Out = Read.Vertices[Point.v[0]];
		FLinearColor Colour(0.0f, 0.0f, 0.0f, 0.0f);
		Out.P = Out.N = Out.T = FVector::ZeroVector;
		Out.UV0 = Out.UV1 = Out.UV2 = FVector2D::ZeroVector;
		Out.Torso = Out.Hanging = Out.Tail = 0.0f;
		for (int32 k = 0; k < 3; ++k)
		{
			const FGoreTorsoVertex& From = Read.Vertices[Point.v[k]];
			const double W = Point.s[k];
			Out.P += From.P * W;
			Out.N += From.N * W;
			Out.T += From.T * W;
			Out.UV0 += From.UV0 * W;
			Out.UV1 += From.UV1 * W;
			Out.UV2 += From.UV2 * W;
			Out.Torso += From.Torso * Point.s[k];
			Out.Hanging += From.Hanging * Point.s[k];
			Out.Tail += From.Tail * Point.s[k];
			Colour += From.Colour.ReinterpretAsLinear() * Point.s[k];
		}
		Out.N = Out.N.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		Out.T = Out.T.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		Out.P += Out.N * Point.lift;
		Out.Colour = Colour.ToFColor(false);
		return Out;
	}

	/** The mesh's vertex for each point of a clipped band: its own, or a new one added to it. */
	void GoreTorsoPoints(FGoreTorsoMesh& Read, const goreshape::BandClip& Clip, TArray<int32>& Out)
	{
		Out.Reset(static_cast<int32>(Clip.points.size()));
		for (const goreshape::BandClip::Point& Point : Clip.points)
		{
			int32 Own = INDEX_NONE;
			for (int32 k = 0; k < 3; ++k)
			{
				Own = Point.s[k] > 0.9999f && Point.lift < 0.01f ? Point.v[k] : Own;
			}
			Out.Add(Own != INDEX_NONE ? Own : Read.Vertices.Add(GoreTorsoMix(Read, Point)));
		}
	}

	FColor GoreSlabColour(const goreshape::C4& C)
	{
		return FLinearColor(C.r, C.g, C.b, C.a).ToFColor(false);
	}

	/**
	 * The raw side of a chunk's bare skin. First every open edge loop of its skin (the torn cuts between chunks, the neck,
	 * the arm and leg sockets) gets a cap: a cross-section of the trunk at that place (GoreTorsoCap.h). Then the skin set
	 * in by a few cm (more where it was a breast, a buttock or the belly, mostly fat there), its inner face muscle or fat,
	 * and torn sides with the yellow fat under the skin on any open edge no cap closed. World space; Unreal's clockwise
	 * fronts. Returns how many caps were made.
	 */
	int32 GoreSlabFlesh(const FGoreSlab& Slab, const FGoreTorsoMesh& Skin, float Scale, uint32 Seed, const FGoreTorsoFrame* Frame, const FLinearColor& SkinColour,
		float Detail, FGoreRaw& Raw)
	{
		TArray<FVector>& P = Raw.P;
		TArray<int32>& I = Raw.I;
		const FVector PlaneU = Frame ? Frame->Left + Frame->Front * 0.6 : FVector::RightVector;
		const FVector PlaneV = Frame ? FVector::CrossProduct(Frame->Left, Frame->Front) : FVector::UpVector;
		const auto PlaneOf = [&PlaneU, &PlaneV](const FVector& Point) { return FVector2D(FVector::DotProduct(Point, PlaneU), FVector::DotProduct(Point, PlaneV)); };
		const FVector2D Tinted(goreshape::cutpart::kTinted, 0.0);
		// The skin's corners welded by place (UV seams split a corner into several vertices).
		TMap<FIntVector, int32> WeldOf;
		TArray<FVector> WeldP;
		TArray<FVector> WeldN;
		TArray<int32> Corner;
		Corner.SetNum(Slab.SkinTriangles.Num());
		FVector SlabMiddle = FVector::ZeroVector;
		for (int32 i = 0; i < Slab.SkinTriangles.Num(); ++i)
		{
			const FGoreTorsoVertex& V = Skin.Vertices[Slab.SkinTriangles[i]];
			const FIntVector Key(FMath::RoundToInt32(V.P.X * 20.0), FMath::RoundToInt32(V.P.Y * 20.0), FMath::RoundToInt32(V.P.Z * 20.0));
			int32* Found = WeldOf.Find(Key);
			if (!Found)
			{
				const int32 New = WeldP.Add(V.P);
				WeldN.Add(V.N);
				Found = &WeldOf.Add(Key, New);
				SlabMiddle += V.P;
			}
			else
			{
				WeldN[*Found] += V.N;
			}
			Corner[i] = *Found;
		}
		SlabMiddle /= FMath::Max(1, WeldP.Num());
		const auto EdgeKey = [](int32 A, int32 B) { return (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B)); };

		// 1. The caps.
		TSet<uint64> Capped;
		int32 Caps = 0;
		if (Frame && Frame->Line.Num() >= 2)
		{
			std::vector<int> Tris(Corner.GetData(), Corner.GetData() + Corner.Num());
			for (const std::vector<int>& Loop : goreshape::boundaryLoops(Tris))
			{
				std::vector<goreshape::V3> Points;
				Points.reserve(Loop.size());
				FVector Mid = FVector::ZeroVector;
				for (const int V : Loop)
				{
					Points.push_back(GoreV3(WeldP[V]));
					Mid += WeldP[V];
				}
				const float Perimeter = goreshape::loopLength(Points);
				if (Perimeter < 12.0f * Scale || Loop.size() < 8)
				{
					continue;  // a crumb of skin left on its own, or a pinhole: the inner face shows there
				}
				Mid /= static_cast<double>(Loop.size());
				goreshape::V3 Normal = goreshape::normalize(goreshape::loopNormal(Points));
				if (goreshape::dot(Normal, GoreV3(Mid - SlabMiddle)) < 0.0f)
				{
					Normal = -Normal;
				}
				FVector SpinePoint;
				const float Along = Frame->AlongOf(Mid, SpinePoint);
				goreshape::CapFrame CapAt;
				CapAt.normal = Normal;
				CapAt.front = GoreV3(Frame->Front);
				CapAt.left = GoreV3(Frame->Left);
				CapAt.spine = GoreV3(SpinePoint);
				CapAt.scale = Scale;
				CapAt.skin = goreshape::C4(SkinColour.R, SkinColour.G, SkinColour.B, 0.3f);
				CapAt.detail = Detail;
				goreshape::CapKind Kind = goreshape::CapKind::Limb;
				if (goreshape::loopContains(Points, Normal, CapAt.spine))
				{
					static const goreshape::CapKind ByCut[4] = {goreshape::CapKind::Pelvic, goreshape::CapKind::Belly, goreshape::CapKind::UpperBelly,
						goreshape::CapKind::Chest};
					int32 Nearest = 0;
					for (int32 k = 1; k < 4; ++k)
					{
						Nearest = FMath::Abs(Along - Frame->Cuts[k]) < FMath::Abs(Along - Frame->Cuts[Nearest]) ? k : Nearest;
					}
					const bool bNeck = Perimeter < 55.0f * Scale || Along > Frame->Along.Last() - 4.0f * Scale;
					Kind = bNeck ? goreshape::CapKind::Neck : ByCut[Nearest];
				}
				goreshape::Mesh Cap;
				if (!goreshape::makeCap(Points, CapAt, Kind, Seed * 13u + static_cast<uint32>(Caps) * 101u + static_cast<uint32>(Loop.size()), Cap))
				{
					continue;
				}
				++Caps;
				for (size_t k = 0; k < Loop.size(); ++k)
				{
					Capped.Add(EdgeKey(Loop[k], Loop[(k + 1) % Loop.size()]));
				}
				const int32 Base = P.Num();
				for (size_t k = 0; k < Cap.P.size(); ++k)
				{
					Raw.Add(FVector(Cap.P[k].x, Cap.P[k].y, Cap.P[k].z), GoreSlabColour(Cap.C[k]), FVector2D(Cap.U[k], Cap.V[k]), FVector2D(Cap.Part[k], Cap.Share[k]));
				}
				for (size_t k = 0; k + 2 < Cap.T.size(); k += 3)
				{
					I.Append({Base + Cap.T[k], Base + Cap.T[k + 2], Base + Cap.T[k + 1]});  // Unreal's clockwise fronts
				}
			}
		}

		// 2. How deep it goes at each corner, and the inner face's corners.
		const int32 Inner = P.Num();
		for (int32 w = 0; w < WeldP.Num(); ++w)
		{
			const FVector N = WeldN[w].GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			const goreshape::V3 At(static_cast<float>(WeldP[w].X), static_cast<float>(WeldP[w].Y), static_cast<float>(WeldP[w].Z));
			const float Lump = goreshape::noise(At * 0.25f, Seed);
			const float Depth = ((Slab.bFatty ? 3.4f : 2.0f) + 1.8f * Lump) * Scale;
			const float Mottle = goreshape::noise(At * 0.6f, Seed + 3u);
			goreshape::C4 Col = Slab.bFatty ? goreshape::mix(goreshape::kFat, goreshape::kMuscle, 0.25f * Mottle) : goreshape::mix(goreshape::kMuscle, goreshape::kFat, Mottle > 0.78f ? 0.6f : 0.0f);
			Col = goreshape::bloodied(goreshape::scaled(Col, 0.8f + 0.4f * Mottle), At, Seed + 9u, 0.45f);
			const FVector Deep = WeldP[w] - N * Depth;
			Raw.Add(Deep, GoreSlabColour(Col), PlaneOf(Deep), Tinted);
		}
		for (int32 i = 0; i + 2 < Corner.Num(); i += 3)
		{
			I.Append({Inner + Corner[i], Inner + Corner[i + 2], Inner + Corner[i + 1]});
		}
		// 3. The torn sides: every edge used by one skin triangle only that no cap closed.
		TMap<uint64, int32> Uses;
		for (int32 i = 0; i + 2 < Corner.Num(); i += 3)
		{
			for (int32 k = 0; k < 3; ++k)
			{
				const int32 A = Corner[i + k];
				const int32 B = Corner[i + (k + 1) % 3];
				if (A != B)
				{
					Uses.FindOrAdd(EdgeKey(A, B)) += 1;
				}
			}
		}
		for (int32 i = 0; i + 2 < Corner.Num(); i += 3)
		{
			for (int32 k = 0; k < 3; ++k)
			{
				const int32 A = Corner[i + k];
				const int32 B = Corner[i + (k + 1) % 3];
				if (A == B || Uses.FindRef(EdgeKey(A, B)) != 1 || Capped.Contains(EdgeKey(A, B)))
				{
					continue;
				}
				// From the skin down: a band of skin's underside and yellow fat, then muscle (or more fat) to the inner face.
				const goreshape::V3 At(static_cast<float>(WeldP[A].X), static_cast<float>(WeldP[A].Y), static_cast<float>(WeldP[A].Z));
				const goreshape::C4 Top = goreshape::bloodied(goreshape::kFat, At, Seed + 21u, 0.5f);
				const goreshape::C4 Low = goreshape::bloodied(Slab.bFatty ? goreshape::kFat : goreshape::kMuscle, At, Seed + 22u, 0.55f);
				// (Copied first: adding an element of the same array to it is not allowed.)
				const FVector InA = P[Inner + A];
				const FVector InB = P[Inner + B];
				const int32 AO = Raw.Add(WeldP[A], GoreSlabColour(Top), PlaneOf(WeldP[A]), Tinted);
				const int32 BO = Raw.Add(WeldP[B], GoreSlabColour(Top), PlaneOf(WeldP[B]), Tinted);
				const int32 AI = Raw.Add(InA, GoreSlabColour(Low), PlaneOf(InA), Tinted);
				const int32 BI = Raw.Add(InB, GoreSlabColour(Low), PlaneOf(InB), Tinted);
				I.Append({AO, BI, BO, AO, AI, BI});
			}
		}
		return Caps;
	}

	/** Normals for a mesh in Unreal's winding (front = clockwise seen: cross(p2 - p0, p1 - p0) points out). */
	void GoreSlabNormals(const TArray<FVector>& P, const TArray<int32>& I, TArray<FVector>& N)
	{
		N.Init(FVector::ZeroVector, P.Num());
		for (int32 i = 0; i + 2 < I.Num(); i += 3)
		{
			const FVector Face = FVector::CrossProduct(P[I[i + 2]] - P[I[i]], P[I[i + 1]] - P[I[i]]);
			N[I[i]] += Face;
			N[I[i + 1]] += Face;
			N[I[i + 2]] += Face;
		}
		for (FVector& Each : N)
		{
			Each = Each.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		}
	}

	UProceduralMeshComponent* GoreSlabComponent(AActor* Owner)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Owner);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->bReceivesDecals = false;
		Mesh->SetCastShadow(true);
		Mesh->SetupAttachment(Owner->GetRootComponent());
		Mesh->RegisterComponent();
		return Mesh;
	}

	/** A part's material on a chunk. What a grown part's own material wears by height and place on the body (GrownMaterials.h) means
	 *  nothing on a loose chunk, whose points are measured from its own middle: off there. */
	UMaterialInterface* GoreSlabMaterial(const USkinnedMeshComponent* Source, int32 Index, UObject* Outer)
	{
		UMaterialInterface* Material = Source ? Source->GetMaterial(Index) : nullptr;
		float Dirt = 0.0f;
		if (!Material || !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("DirtLegs")), Dirt))
		{
			return Material;
		}
		UMaterialInstanceDynamic* Worn = Cast<UMaterialInstanceDynamic>(Material);
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Worn && Worn->Parent ? Worn->Parent.Get() : Material, Outer);
		if (Worn)
		{
			Own->CopyParameterOverrides(Worn);
		}
		Own->SetScalarParameterValue(TEXT("DirtLegs"), 0.0f);
		for (const TCHAR* Name : {TEXT("SpotAmountA"), TEXT("SpotAmountB")})
		{
			Own->SetVectorParameterValue(Name, FLinearColor::Transparent);
		}
		return Own;
	}

	/** One mesh's share of a chunk, as a component of its gib round `Middle`. Returns how many sections it has. */
	int32 GoreSlabSections(UProceduralMeshComponent& Mesh, const FGoreTorsoMesh& Read, TArray<FGoreSlabPart>& Parts, const FVector& Middle)
	{
		int32 Section = 0;
		for (FGoreSlabPart& Part : Parts)
		{
			for (FVector& Point : Part.P)
			{
				Point -= Middle;
			}
			Mesh.CreateMeshSection(Section, Part.P, Part.I, Part.N, Part.UV0, Part.UV1, Part.UV2, TArray<FVector2D>(), Part.C, Part.T, false);
			Mesh.SetMaterial(Section, GoreSlabMaterial(Read.Mesh, Part.Material, &Mesh));
			++Section;
		}
		if (Read.Mesh)
		{
			const TArray<float>& Custom = Read.Mesh->GetCustomPrimitiveData().Data;
			for (int32 i = 0; i < Custom.Num(); ++i)
			{
				// The harpy's scale line cuts by height on the body too: on a chunk it would hide all of the skin and the clothes.
				const bool bLine = !Read.bWhole && i == (Read.bSkin ? HarpyBodyLineIndex : HarpyWornLineIndex);
				Mesh.SetCustomPrimitiveDataFloat(i, bLine ? 0.0f : Custom[i]);
			}
		}
		return Section;
	}

	/** A tail goes limp when the trunk bursts: held stiffly out behind it stood up from the chunk like a pole. From its root it bends
	 *  over towards the legs, so with the chunk on its belly it hangs down over the back onto the ground. False: no tail. */
	bool GoreLimpTail(TArray<FGoreTorsoMesh>& Reads, const FGoreTorsoFrame& Frame, float Scale)
	{
		FVector Root = FVector::ZeroVector;
		FVector Sum = FVector::ZeroVector;
		double Nearest = TNumericLimits<double>::Max();
		int32 Count = 0;
		for (const FGoreTorsoMesh& Read : Reads)
		{
			for (const FGoreTorsoVertex& Vertex : Read.Vertices)
			{
				if (Vertex.bRead && Vertex.Tail >= 0.3f)
				{
					Sum += Vertex.P;
					++Count;
					if (const double Far = FVector::DistSquared(Vertex.P, Frame.Line[0]); Far < Nearest)
					{
						Nearest = Far;
						Root = Vertex.P;
					}
				}
			}
		}
		const FVector Along = Count > 0 ? (Sum / Count - Root).GetSafeNormal() : FVector::ZeroVector;
		if (Along.IsNearlyZero() || FVector::DotProduct(Sum / Count - Root, -Frame.Front) < 6.0 * Scale)
		{
			return Count > 0;  // it hangs down already
		}
		const FVector Legs = FVector::VectorPlaneProject((Frame.Line[0] - Frame.Line.Last()).GetSafeNormal(), Along).GetSafeNormal();
		if (Legs.IsNearlyZero())
		{
			return true;
		}
		const FVector Axis = FVector::CrossProduct(Along, Legs);
		const double Bend = 9.0 * Scale;  // cm: how tightly it goes over
		constexpr double Most = 2.2;      // radians: past level, so its end comes down
		for (FGoreTorsoMesh& Read : Reads)
		{
			for (FGoreTorsoVertex& Vertex : Read.Vertices)
			{
				const double Out = FVector::DotProduct(Vertex.P - Root, Along);
				if (!Vertex.bRead || Vertex.Tail < 0.3f || Out <= 0.0)
				{
					continue;
				}
				const double Angle = FMath::Min(Out / Bend, Most);
				const double Rest = Out - Angle * Bend;
				const FVector Line = Root + Along * (FMath::Sin(Angle) * Bend + FMath::Cos(Angle) * Rest) + Legs * ((1.0 - FMath::Cos(Angle)) * Bend + FMath::Sin(Angle) * Rest);
				const FQuat Turn(Axis, Angle);
				Vertex.P = Line + Turn.RotateVector(Vertex.P - Root - Along * Out);
				Vertex.N = Turn.RotateVector(Vertex.N);
				Vertex.T = Turn.RotateVector(Vertex.T);
			}
		}
		return true;
	}

	/** The trunk's line and which way it faces. False for a body with no spine to speak of. */
	bool GoreTorsoLine(const USkinnedMeshComponent& SkinMesh, float S, FGoreTorsoFrame& Frame)
	{
		// The trunk's line: the pelvis bone, the spine's bones and the neck's base, as the body lies now (bent or not).
		for (const TCHAR* Name : {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01")})
		{
			if (SkinMesh.GetBoneIndex(Name) != INDEX_NONE)
			{
				const FVector At = SkinMesh.GetBoneLocation(Name, EBoneSpaces::WorldSpace);
				if (Frame.Line.Num() > 0 && FVector::Dist(At, Frame.Line.Last()) < 0.5)
				{
					continue;
				}
				Frame.Along.Add(Frame.Line.Num() > 0 ? Frame.Along.Last() + static_cast<float>(FVector::Dist(At, Frame.Line.Last())) : 0.0f);
				Frame.Line.Add(At);
			}
		}
		if (Frame.Line.Num() < 3 || Frame.Along.Last() < 20.0f * S)
		{
			UE_LOG(LogTemp, Log, TEXT("Gibs: the body has no spine to cut along (%d bones); no torso chunks"), Frame.Line.Num());
			return false;
		}
		// Its left (from the hips, else the shoulders) and its front.
		const FVector Up = (Frame.Line.Last() - Frame.Line[0]).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		for (const TPair<const TCHAR*, const TCHAR*>& Pair : {TPair<const TCHAR*, const TCHAR*>(TEXT("thigh_l"), TEXT("thigh_r")),
				 TPair<const TCHAR*, const TCHAR*>(TEXT("clavicle_l"), TEXT("clavicle_r")), TPair<const TCHAR*, const TCHAR*>(TEXT("upperarm_l"), TEXT("upperarm_r"))})
		{
			if (SkinMesh.GetBoneIndex(Pair.Key) != INDEX_NONE && SkinMesh.GetBoneIndex(Pair.Value) != INDEX_NONE)
			{
				const FVector Across = FVector::VectorPlaneProject(
					SkinMesh.GetBoneLocation(Pair.Key, EBoneSpaces::WorldSpace) - SkinMesh.GetBoneLocation(Pair.Value, EBoneSpaces::WorldSpace), Up);
				if (Across.Size() > 4.0)
				{
					Frame.Left = Across.GetSafeNormal();
					break;
				}
			}
		}
		Frame.Front = FVector::CrossProduct(Up, Frame.Left).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		// (Checked against the belly, if the body has that bone: it is in front of the spine.)
		if (SkinMesh.GetBoneIndex(TEXT("belly")) != INDEX_NONE)
		{
			const FVector Belly = SkinMesh.GetBoneLocation(TEXT("belly"), EBoneSpaces::WorldSpace);
			FVector OnLine;
			Frame.AlongOf(Belly, OnLine);
			if (FVector::DotProduct(Belly - OnLine, Frame.Front) < 0.0)
			{
				Frame.Front = -Frame.Front;
			}
		}
		return true;
	}

	/** A part with a skeleton of its own (wings, whatever a race has there): torn off the back when the trunk bursts, one piece from
	 *  each side of the body, as it was held, with raw meat where it sat. */
	void GoreThrowWhole(UWorld& World, const FGoreTorsoMesh& Read, const FGoreTorsoFrame& Frame, float Scale, const FLinearColor& Skin, int32 Seed, TArray<AGoreGibActor*>& Out,
		double Only = 0.0)
	{
		for (const double Side : {1.0, -1.0})
		{
			if (Side * Only < 0.0)
			{
				continue;  // (one wing: 1 the left, -1 the right)
			}
			FGoreSlab Half;
			Half.Parts.SetNum(1);
			FVector Root = FVector::ZeroVector;
			double Nearest = TNumericLimits<double>::Max();
			FBox Box(ForceInit);  // along the body's front, left and up
			const FVector Up = FVector::CrossProduct(Frame.Left, Frame.Front);
			for (const FGoreTorsoSection& Section : Read.Sections)
			{
				for (int32 t = 0; t + 2 < Section.Triangles.Num(); t += 3)
				{
					const int32 V[3] = {Section.Triangles[t], Section.Triangles[t + 1], Section.Triangles[t + 2]};
					if (!Read.Vertices[V[0]].bRead || !Read.Vertices[V[1]].bRead || !Read.Vertices[V[2]].bRead)
					{
						continue;
					}
					const FVector Middle = (Read.Vertices[V[0]].P + Read.Vertices[V[1]].P + Read.Vertices[V[2]].P) / 3.0;
					FVector OnLine;
					Frame.AlongOf(Middle, OnLine);
					const FVector Off = Middle - OnLine;
					if (FVector::DotProduct(Off, Frame.Left) * Side <= 0.0)
					{
						continue;
					}
					GoreSlabAddTriangle(Half, GoreSlabPartFor(Half, 0, Section.Material), Read, V);
					Box += FVector(FVector::DotProduct(Off, Frame.Front), FVector::DotProduct(Off, Frame.Left), FVector::DotProduct(Off, Up));
					if (Off.SizeSquared() < Nearest)
					{
						Nearest = Off.SizeSquared();
						Root = Middle;
					}
				}
			}
			if (Half.Count < 12.0 || Box.GetSize().GetMax() < 12.0 * Scale)  // (a wing torn off before is folded to a point)
			{
				continue;
			}
			const FVector Centre = Half.Sum / Half.Count;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AGoreGibActor* Gib = World.SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(), FTransform(FQuat::Identity, Centre), Params);
			if (!Gib)
			{
				continue;
			}
			UProceduralMeshComponent* Mesh = GoreSlabComponent(Gib);
			GoreSlabSections(*Mesh, Read, Half.Parts[0], Centre);
			Gib->SetChunk(Mesh);
			if (UProceduralMeshComponent* Meat = GoreMakeGibChunk(Gib, Gib->GetRootComponent(), EGoreGibKind::Meat, 9.0f * Scale, Skin, Seed + (Side > 0.0 ? 3 : 4)))
			{
				Meat->SetRelativeLocation(Root - Centre);
			}
			// It comes to rest on its flat side.
			const FVector Size = Box.GetSize();
			Gib->SetRestAxis(Size.X <= Size.Y && Size.X <= Size.Z ? Frame.Front : (Size.Y <= Size.Z ? Frame.Left : Up));
			Gib->SetRestHeight(FMath::Clamp(0.4f * static_cast<float>(Size.GetMin()), 3.0f * Scale, 14.0f * Scale));
			Out.Add(Gib);
		}
	}
}

bool GoreSliceTorso(UWorld* World, const TArray<USkinnedMeshComponent*>& Meshes, const USkinnedMeshComponent* SkinMesh, float BodyScale, int32 Count,
	int32 Seed, const FLinearColor& SkinColour, TArray<AGoreGibActor*>& Out, TArray<bool>& OutGenital, float Detail)
{
	if (!World || !SkinMesh || Count <= 0)
	{
		return false;
	}
	const float S = FMath::Clamp(BodyScale, 0.5f, 1.5f);
	// Read the bare body first (all its torso skin, also what clothes hide), then the clothes as drawn.
	TArray<FGoreTorsoMesh> Reads;
	{
		FGoreTorsoMesh& Skin = Reads.AddDefaulted_GetRef();
		Skin.bSkin = true;
		if (!GoreTorsoRead(*SkinMesh, true, Skin))
		{
			UE_LOG(LogTemp, Log, TEXT("Gibs: the body's vertices can't be read; no torso slabs"));
			return false;
		}
	}
	for (const USkinnedMeshComponent* Mesh : Meshes)
	{
		if (!Mesh || Mesh == SkinMesh)
		{
			continue;
		}
		FGoreTorsoMesh Read;
		Read.bWhole = Mesh->GetBoneIndex(TEXT("pelvis")) == INDEX_NONE;
		if (GoreTorsoRead(*Mesh, false, Read, Read.bWhole ? 1 : 0))
		{
			const TArray<float>& Custom = Mesh->GetCustomPrimitiveData().Data;
			if (Custom.IsValidIndex(MakeHumanGarmentTearIndex) && Custom[MakeHumanGarmentTearIndex] > 0.5f)
			{
				Read.Tear = static_cast<goreshape::TearKind>(FMath::Clamp(FMath::RoundToInt32(Custom[MakeHumanGarmentTearIndex]), 1, 4));
				if (Custom[MakeHumanGarmentTintAmountIndex] > 0.5f)
				{
					Read.Cloth = goreshape::C4(Custom[MakeHumanGarmentTintIndex], Custom[MakeHumanGarmentTintIndex + 1], Custom[MakeHumanGarmentTintIndex + 2], 0.7f);
				}
			}
			Reads.Add(MoveTemp(Read));
		}
	}
	// Which triangles are the torso's: some of it on its bones (BandClip tears the rest off, round the arms, the legs and the
	// neck), none stretched far (a stitch triangle of a body proxy reaches across the thighs).
	const float Longest = 18.0f * S;
	const auto IsTorso = [Longest](const FGoreTorsoMesh& Read, const int32 V[3])
	{
		const FGoreTorsoVertex& A = Read.Vertices[V[0]];
		const FGoreTorsoVertex& B = Read.Vertices[V[1]];
		const FGoreTorsoVertex& C = Read.Vertices[V[2]];
		if (!A.bRead || !B.bRead || !C.bRead || FMath::Max3(A.Torso, B.Torso, C.Torso) < 0.2f)
		{
			return false;
		}
		if (FVector::Dist(A.P, B.P) > Longest || FVector::Dist(B.P, C.P) > Longest || FVector::Dist(C.P, A.P) > Longest)
		{
			return false;
		}
		return FVector::CrossProduct(B.P - A.P, C.P - A.P).SizeSquared() > 1e-4;
	};
	FGoreTorsoFrame Frame;
	if (!GoreTorsoLine(*SkinMesh, S, Frame))
	{
		return false;
	}
	// The four cuts: the pelvis's top over the hip bones' crests (a quarter of the way from the pelvis bone to the neck; sneed
	// 2026-12-24: "i assume pelvis is preserved overall when it gibs as a chunk or most of it"), the
	// chest's bottom under the breasts, three even bands of belly between them.
	const float Length = Frame.Along.Last();
	const float PelvisTop = 0.25f * Length;
	float ChestBottom = 0.58f * Length;
	if (SkinMesh->GetBoneIndex(TEXT("breast_l")) != INDEX_NONE && SkinMesh->GetBoneIndex(TEXT("breast_r")) != INDEX_NONE)
	{
		FVector OnLine;
		const FVector Breasts = (SkinMesh->GetBoneLocation(TEXT("breast_l"), EBoneSpaces::WorldSpace) + SkinMesh->GetBoneLocation(TEXT("breast_r"), EBoneSpaces::WorldSpace)) * 0.5;
		ChestBottom = FMath::Clamp(Frame.AlongOf(Breasts, OnLine) - 8.0f * S, 0.5f * Length, 0.66f * Length);
	}
	for (int32 k = 0; k < 4; ++k)
	{
		Frame.Cuts[k] = FMath::Lerp(PelvisTop, ChestBottom, k / 3.0f);
	}

	const bool bTail = GoreLimpTail(Reads, Frame, S);

	TArray<FGoreSlab> Slabs;
	Slabs.SetNum(5);
	for (int32 c = 0; c < Slabs.Num(); ++c)
	{
		Slabs[c].Parts.SetNum(Reads.Num());
		Slabs[c].Band = c;
		Slabs[c].bFatty = c == 0 || c == 4;  // the buttocks, the breasts
		Slabs[c].bGenital = c == 0;
	}
	// The trunk torn along four ragged cuts (GoreTorsoCap.h tornAlong: they run up and down by several cm with the place, the
	// same for the skin and the clothes over it), each triangle on a cut split along it; over the cuts the clothes are torn
	// back by what they are made of, frayed or cracked, and soaked with blood. The genitals and a tail always go with the pelvis, whole.
	const uint32 TearSeed = static_cast<uint32>(Seed);
	TArray<FGoreRaw> Raws;
	Raws.SetNum(Slabs.Num());
	const FVector Up = (Frame.Line.Last() - Frame.Line[0]).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	goreshape::TearFrame Tears;
	Tears.left = GoreV3(Frame.Left);
	Tears.front = GoreV3(Frame.Front);
	Tears.up = GoreV3(Up);
	Tears.hips = GoreV3(Frame.Line[0]);
	Tears.chest = GoreV3(FMath::Lerp(Frame.Line[0], Frame.Line.Last(), 0.75));
	Tears.scale = S;
	Tears.seed = TearSeed;
	std::vector<goreshape::Mesh> Soaks(static_cast<size_t>(Slabs.Num()));  // blood in the cloth along its torn edges
	std::vector<goreshape::Mesh> Frays(static_cast<size_t>(Slabs.Num()));  // what stands and hangs on those edges
	std::vector<std::vector<goreshape::V3>> Edges(static_cast<size_t>(Slabs.Num()));  // and where they run
	int32 SkinTriangles = 0;
	for (int32 m = 0; m < Reads.Num(); ++m)
	{
		FGoreTorsoMesh& Read = Reads[m];
		if (Read.bWhole)
		{
			continue;
		}
		// How far up the trunk's line each vertex lies, worked out for those the triangles below ask for.
		TArray<float> Along;
		Along.Init(TNumericLimits<float>::Max(), Read.Vertices.Num());
		std::vector<goreshape::BandClip> Clips(static_cast<size_t>(Slabs.Num()));
		TArray<TArray<int32>> Materials;  // the material of each triangle of each band
		Materials.SetNum(Slabs.Num());
		for (int32 c = 0; c < Slabs.Num(); ++c)
		{
			goreshape::BandClip& Clip = Clips[static_cast<size_t>(c)];
			Clip.low = c > 0 ? Frame.Cuts[c - 1] : -1e9f;
			Clip.high = c < 4 ? Frame.Cuts[c] : 1e9f;
			Clip.lowHips = c == 1;
			Clip.highHips = c == 0;
			Clip.kind = Read.Tear;
			Clip.frame = Tears;
			// (Coarser where many burst at once.)
			Clip.cell = (Read.Tear == goreshape::TearKind::Skin ? 0.8f : 0.55f) * S / FMath::Sqrt(FMath::Clamp(Detail, 0.15f, 1.0f));
		}
		for (const FGoreTorsoSection& Section : Read.Sections)
		{
			for (int32 t = 0; t + 2 < Section.Triangles.Num(); t += 3)
			{
				const int32 V[3] = {Section.Triangles[t], Section.Triangles[t + 1], Section.Triangles[t + 2]};
				if (!IsTorso(Read, V))
				{
					continue;
				}
				const bool bHangs = Read.Vertices[V[0]].Hanging >= 0.3f || Read.Vertices[V[1]].Hanging >= 0.3f || Read.Vertices[V[2]].Hanging >= 0.3f;
				goreshape::BandClip::Corner Corners[3];
				for (int32 k = 0; k < 3; ++k)
				{
					const FGoreTorsoVertex& Vertex = Read.Vertices[V[k]];
					if (Along[V[k]] == TNumericLimits<float>::Max())
					{
						FVector OnLine;
						Along[V[k]] = Frame.AlongOf(Vertex.P, OnLine);
					}
					Corners[k].v = V[k];
					Corners[k].p = GoreV3(Vertex.P);
					Corners[k].along = bHangs ? -1e4f : Along[V[k]];
					Corners[k].torso = Vertex.Torso;
				}
				const float Least = FMath::Min3(Corners[0].along, Corners[1].along, Corners[2].along);
				const float Most = FMath::Max3(Corners[0].along, Corners[1].along, Corners[2].along);
				// (No cut wanders further than this from its height.)
				const float Wander = 9.0f * S;
				for (int32 c = 0; c < Slabs.Num(); ++c)
				{
					goreshape::BandClip& Clip = Clips[static_cast<size_t>(c)];
					if (Most < Clip.low - Wander || Least > Clip.high + Wander)
					{
						continue;
					}
					Clip.add(Corners);
					Materials[c].SetNumZeroed(static_cast<int32>(Clip.triangles.size() / 3));
					for (int32 k = Materials[c].Num() - 1; k >= 0 && Materials[c][k] == 0; --k)
					{
						Materials[c][k] = Section.Material + 1;
					}
				}
			}
		}
		for (int32 c = 0; c < Slabs.Num(); ++c)
		{
			FGoreSlab& Slab = Slabs[c];
			const goreshape::BandClip& Clip = Clips[static_cast<size_t>(c)];
			TArray<int32> VertexOf;
			GoreTorsoPoints(Read, Clip, VertexOf);
			for (int32 k = 0; k < Materials[c].Num(); ++k)
			{
				const int32 V[3] = {VertexOf[Clip.triangles[static_cast<size_t>(k * 3)]], VertexOf[Clip.triangles[static_cast<size_t>(k * 3 + 1)]],
					VertexOf[Clip.triangles[static_cast<size_t>(k * 3 + 2)]]};
				GoreSlabAddTriangle(Slab, GoreSlabPartFor(Slab, m, Materials[c][k] - 1), Read, V);
				if (Read.bSkin)
				{
					++SkinTriangles;
					Slab.SkinTriangles.Append({V[0], V[1], V[2]});
					Slab.NormalSum += Read.Vertices[V[0]].N + Read.Vertices[V[1]].N + Read.Vertices[V[2]].N;
				}
			}
			if (Read.Tear == goreshape::TearKind::Skin || Clip.points.empty())
			{
				continue;
			}
			// The cloth's torn edges: soaked with blood, and with what its stuff leaves standing on them (GoreClothTear.h).
			std::vector<goreshape::V3> Place;
			std::vector<goreshape::V3> Normal;
			std::vector<float> Flat;
			Place.reserve(Clip.points.size());
			Normal.reserve(Clip.points.size());
			Flat.reserve(Clip.points.size() * 2);
			for (const int32 V : VertexOf)
			{
				const FGoreTorsoVertex& Vertex = Read.Vertices[V];
				Place.push_back(GoreV3(Vertex.P));
				Normal.push_back(GoreV3(Vertex.N));
				const FVector Off = Vertex.P - Frame.Line[0];
				Flat.push_back(static_cast<float>(FMath::Atan2(FVector::DotProduct(Off, Frame.Left), FVector::DotProduct(Off, Frame.Front)) * 14.0));
				Flat.push_back(static_cast<float>(FVector::DotProduct(Off, Up)));
			}
			goreshape::addSoak(Soaks[static_cast<size_t>(c)], Clip, Place, Normal, Flat, Read.Cloth);
			const goreshape::TearLine TornAt = Clip.line(Place, Normal);
			Edges[static_cast<size_t>(c)].insert(Edges[static_cast<size_t>(c)].end(), TornAt.at.begin(), TornAt.at.end());
			goreshape::addTearTrim(Frays[static_cast<size_t>(c)], TornAt, Read.Tear, Read.Cloth, S, TearSeed + static_cast<uint32>(m * 31 + c), Detail);
		}
	}
	if (SkinTriangles < 200)
	{
		UE_LOG(LogTemp, Log, TEXT("Gibs: only %d torso triangles; no torso chunks"), SkinTriangles);
		return false;
	}
	int32 CapsMade = 0;
	const UClothSubsystem* const Tailor = World->GetSubsystem<UClothSubsystem>();
	// Each band a gib: its meshes about its own middle, one procedural mesh per source mesh (each keeps its own custom
	// data: the cloth's colour, the skin's blood), a section per material, the raw flesh as one more on the skin's.
	for (int32 c = 0; c < Slabs.Num(); ++c)
	{
		FGoreSlab& Slab = Slabs[c];
		if (Slab.Count < 3.0)
		{
			continue;
		}
		const FVector Middle = Slab.Sum / Slab.Count;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AGoreGibActor* Gib = World->SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(), FTransform(FQuat::Identity, Middle), Params);
		if (!Gib)
		{
			continue;
		}
		UProceduralMeshComponent* SkinPart = nullptr;
		float RestHeight = 0.0f;
		TUniquePtr<FGoreRag> Rag = Tailor ? MakeUnique<FGoreRag>() : nullptr;
		int32 RagTear = 0;
		int32 RagMost = 0;
		// Torn loose it is wrung out of its neat shape: skin, clothes and flesh move together (GoreTorsoCap.h slumped).
		const auto Slump = [&](TArray<FVector>& Points)
		{
			for (FVector& Point : Points)
			{
				const goreshape::V3 Move = goreshape::slumped(GoreV3(Point), GoreV3(Middle), GoreV3(Frame.Front), GoreV3(Up), S, TearSeed + static_cast<uint32>(c));
				Point += FVector(Move.x, Move.y, Move.z);
			}
		};
		for (int32 m = 0; m < Reads.Num(); ++m)
		{
			TArray<FGoreSlabPart>& Parts = Slab.Parts[m];
			const bool bFlesh = Reads[m].bSkin && Slab.SkinTriangles.Num() >= 3;
			if (Parts.Num() == 0 && !bFlesh)
			{
				continue;
			}
			UProceduralMeshComponent* Mesh = GoreSlabComponent(Gib);
			FGoreRaw& Raw = Raws[c];
			if (bFlesh)
			{
				CapsMade += GoreSlabFlesh(Slab, Reads[m], S, static_cast<uint32>(Seed * 29 + c), &Frame, SkinColour, Detail, Raw);
			}
			double Front0 = TNumericLimits<double>::Max();
			double Front1 = TNumericLimits<double>::Lowest();
			for (FGoreSlabPart& Part : Parts)
			{
				Slump(Part.P);
				for (const FVector& Point : Part.P)
				{
					const double Ahead = FVector::DotProduct(Point, Frame.Front);
					Front0 = FMath::Min(Front0, Ahead);
					Front1 = FMath::Max(Front1, Ahead);
				}
			}
			const int32 Section = GoreSlabSections(*Mesh, Reads[m], Parts, Middle);
			const bool bCloth = Reads[m].Tear != goreshape::TearKind::Skin && Reads[m].Tear != goreshape::TearKind::Plate;
			for (int32 k = 0; Rag && k < Parts.Num(); ++k)
			{
				if (Reads[m].bSkin)
				{
					Rag->AddUnder(Parts[k].P);
				}
				else if (bCloth)
				{
					Rag->AddDrawn(*Mesh, k, Parts[k].P, Parts[k].N, true);
					RagTear = Parts[k].P.Num() > RagMost ? static_cast<int32>(Reads[m].Tear) : RagTear;
					RagMost = FMath::Max(RagMost, Parts[k].P.Num());
				}
			}
			if (bFlesh)
			{
				Slump(Raw.P);
				for (FVector& Point : Raw.P)
				{
					Point -= Middle;
				}
				// (Its own thickness, not what hangs out of it. The tail of the pelvis is on its back: not counted.)
				RestHeight = Front1 > Front0 ? FMath::Clamp(static_cast<float>(Front1 - Front0) * 0.42f, 6.0f * S, 16.0f * S) : 10.0f * S;
				TArray<FVector> N;
				GoreSlabNormals(Raw.P, Raw.I, N);
				TArray<FVector2D> SkinRG;
				TArray<FVector2D> SkinB;
				SkinRG.Init(FVector2D(SkinColour.R, SkinColour.G), Raw.P.Num());
				SkinB.Init(FVector2D(SkinColour.B, 0.0f), Raw.P.Num());
				Mesh->CreateMeshSection(Section, Raw.P, Raw.I, N, Raw.Plane, Raw.Tissue, SkinRG, SkinB, Raw.C, TArray<FProcMeshTangent>(), false);
				Mesh->SetMaterial(Section, GoreCutMaterial());
				SkinPart = Mesh;
				if (Rag)
				{
					Rag->AddUnder(Raw.P);
				}
			}
			if (!SkinPart)
			{
				SkinPart = Mesh;
			}
		}
		if (!SkinPart)
		{
			Gib->Destroy();
			continue;
		}
		Gib->SetChunk(SkinPart);
		for (goreshape::Mesh* Cloth : {&Soaks[static_cast<size_t>(c)], &Frays[static_cast<size_t>(c)]})
		{
			for (goreshape::V3& Point : Cloth->P)
			{
				Point += goreshape::slumped(Point, GoreV3(Middle), GoreV3(Frame.Front), GoreV3(Up), S, TearSeed + static_cast<uint32>(c));
			}
			GoreSlabFray(Gib, *Cloth, Middle, Cloth == &Frays[static_cast<size_t>(c)] ? 1500.0f : 6000.0f, RagTear > 0 ? Rag.Get() : nullptr);
		}
		if (const colony::cloth::Fabric* const Fabric = Rag && RagTear > 0 ? Tailor->GetFabricOf(RagTear) : nullptr)
		{
			for (const goreshape::V3& Point : Edges[static_cast<size_t>(c)])
			{
				const goreshape::V3 Move = goreshape::slumped(Point, GoreV3(Middle), GoreV3(Frame.Front), GoreV3(Up), S, TearSeed + static_cast<uint32>(c));
				Rag->AddEdge(FVector(Point.x + Move.x, Point.y + Move.y, Point.z + Move.z) - Middle);
			}
			Rag->Begin(Up, Frame.Front, *Fabric, S, TearSeed + static_cast<uint32>(c));
			Gib->SetRag(MoveTemp(Rag));
		}
		// A band of trunk comes to rest on its back or its belly, not stood on a cut.
		// (With a tail always on its belly, the tail on top.)
		Gib->SetRestAxis(bTail && c == 0 ? -Frame.Front : Frame.Front, bTail && c == 0);
		Gib->SetRestHeight(RestHeight);
		Out.Add(Gib);
		OutGenital.Add(Slab.bGenital);
	}
	const int32 Chunks = Out.Num();
	for (const FGoreTorsoMesh& Read : Reads)
	{
		if (Read.bWhole)
		{
			GoreThrowWhole(*World, Read, Frame, S, SkinColour, Seed, Out);
		}
	}
	OutGenital.SetNumZeroed(Out.Num());
	UE_LOG(LogTemp, Log, TEXT("Gibs: torso cut into %d chunks and %d whole parts from %d meshes (%d torso triangles of skin, %d cut faces capped; cuts at %.0f %.0f %.0f %.0f of %.0f cm)"),
		Chunks, Out.Num() - Chunks, Reads.Num(), SkinTriangles, CapsMade, Frame.Cuts[0], Frame.Cuts[1], Frame.Cuts[2], Frame.Cuts[3], Length);
	return Out.Num() > 0;
}

AGoreGibActor* GoreTearWing(UWorld* World, const USkinnedMeshComponent& Wings, const USkinnedMeshComponent& Skin, bool bLeft, float BodyScale, const FLinearColor& SkinColour, int32 Seed)
{
	const float S = FMath::Clamp(BodyScale, 0.5f, 1.5f);
	FGoreTorsoFrame Frame;
	FGoreTorsoMesh Read;
	Read.bWhole = true;
	if (!World || !GoreTorsoLine(Skin, S, Frame) || !GoreTorsoRead(Wings, false, Read, 1))
	{
		return nullptr;
	}
	TArray<AGoreGibActor*> Out;
	GoreThrowWhole(*World, Read, Frame, S, SkinColour, Seed, Out, bLeft ? 1.0 : -1.0);
	return Out.Num() > 0 ? Out[0] : nullptr;
}
