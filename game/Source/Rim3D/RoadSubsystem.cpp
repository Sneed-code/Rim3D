#include "RoadSubsystem.h"

#include "JoinedPictures.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include <imgui.h>
#include <imgui_internal.h>

#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "OrdersSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Sim.h"

namespace
{
	TAutoConsoleVariable<int32> GRoadsEnable(
		TEXT("Roads.Enable"), 1, TEXT("1 draws finished roads whole (surface, kerbs, pavements, lines); 0 draws none (the laid floors show)."), ECVF_Default);
	TAutoConsoleVariable<int32> GRoadsProps(
		TEXT("Roads.Props"), 1, TEXT("1 puts drains and manhole covers along roads and the crater pieces in craters, 0 leaves them out."), ECVF_Default);

	const TCHAR* const RdSurfaceFolder = TEXT("/Game/Rim3D/Generated/Surfaces");
	const TCHAR* const RdKitFolder = TEXT("/Game/Rim3D/Generated/Buildings");

	// Heights over the ground, metres. The road's top stands a little over the terrain mesh so it never flickers in it.
	constexpr double RdRoadLift = 0.03;
	constexpr double RdPaintLift = 0.04;
	constexpr double RdKerbTop = 0.15;       // colony::Roads::kKerbHeight over the road's top
	constexpr double RdDroppedKerb = 0.02;   // a dropped kerb at a crossing
	constexpr double RdKerbWidth = 0.15;     // the kerb stone's top, behind its face
	constexpr double RdGutter = 0.3;         // the concrete channel along the kerb
	constexpr double RdRampBack = 1.2;       // a dropped kerb's ramp up into the pavement
	constexpr double RdSkirt = 0.25;         // the back of a raised pavement goes this far down into the ground
	constexpr double RdColumn = 0.5;         // the carriageway is cut into strips this wide (holes follow cells closely)
	constexpr double RdHoleStep = 0.12;      // triangles near a broken cell are split down to about this size

	const FColor RdWhite(198, 196, 186);
	const FColor RdYellow(214, 160, 34);
	const FColor RdPlainRoad(52, 52, 54);
	const FColor RdPlainPavement(150, 148, 142);
	const FColor RdPlainKerb(170, 168, 160);

	/** Ground height in metres under a map point, as the terrain mesh is drawn: flat faces between the cell corners under a laid
	 *  road (it is firm ground, docs/design/smooth-ground.md), the land's curve beside it. */
	double RdGround(const colony::Map& Map, double X, double Y)
	{
		const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
		if (Map.inBounds(Cell) && Map.onHighway(Cell) && Map.hasDeck(Cell))
		{
			return static_cast<double>(Map.deckHeight(Cell));  // a highway's paving runs on over its bridges (Highway.h)
		}
		return static_cast<double>(Map.landHeight(static_cast<float>(X), static_cast<float>(Y)));
	}

	/** One mesh section being built: positions in centimetres relative to the draw actor. */
	struct FRdMesh
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colors;
		TArray<int32> Triangles;
		FColor Color = FColor::White;

		/** A triangle facing `Facing` (up by default), whichever way its corners were given. */
		void Tri(const FVector& A, FVector B, FVector C, const FVector& Facing = FVector::UpVector)
		{
			// The same rule as the pitched roofs' meshes: the face's normal is (C - A) x (B - A).
			FVector Normal = FVector::CrossProduct(C - A, B - A);
			if (Normal.IsNearlyZero(1.0e-4))
			{
				return;
			}
			if (FVector::DotProduct(Normal, Facing) < 0.0)
			{
				Swap(B, C);
				Normal = -Normal;
			}
			Normal.Normalize();
			const int32 Base = Positions.Num();
			for (const FVector& P : {A, B, C})
			{
				Positions.Add(P);
				Normals.Add(Normal);
				UVs.Add(FVector2D(P.X / 100.0, P.Y / 100.0));
				Colors.Add(Color);
			}
			Triangles.Append({Base, Base + 1, Base + 2});
		}
	};

	void RdApply(UProceduralMeshComponent* Mesh, int32 Section, const FRdMesh& Data, UMaterialInterface* Material)
	{
		if (Data.Positions.IsEmpty())
		{
			Mesh->ClearMeshSection(Section);
			return;
		}
		Mesh->CreateMeshSection(Section, Data.Positions, Data.Triangles, Data.Normals, Data.UVs, Data.Colors, TArray<FProcMeshTangent>(), false);
		if (Material)
		{
			Mesh->SetMaterial(Section, Material);
		}
	}

	FVector2D RdV(const colony::RoadVec& P) { return FVector2D(P.x, P.y); }
	FVector2D RdLeft(const FVector2D& D) { return FVector2D(-D.Y, D.X); }

	/** Cells the road must not cover (craters, cells dug up to relay, bridge decks): a set of ground indices. */
	struct FRdHoles
	{
		const colony::Map* Map = nullptr;
		const colony::Roads* Roads = nullptr;
		TSet<int32> Cells;

		bool At(double X, double Y) const
		{
			const colony::CellPos C{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
			if (!Map->inBounds(C))
			{
				return true;
			}
			if (Map->onHighway(C))
			{
				const colony::Terrain Ground = Map->terrain(C);
				const bool bWater = Ground == colony::Terrain::Water || Ground == colony::Terrain::ShallowWater;
				return Cells.Contains(Map->index(C)) || (bWater && !Map->hasDeck(C));  // a bridge blown away leaves a gap
			}
			return Cells.Contains(Map->index(C)) || Map->hasDeck(C);
		}
		/** Any hole cell inside the box (metres)? */
		bool Near(const FBox2D& Box) const
		{
			if (Cells.IsEmpty())
			{
				return false;
			}
			for (int32 Y = FMath::FloorToInt32(Box.Min.Y); Y <= FMath::FloorToInt32(Box.Max.Y); ++Y)
			{
				for (int32 X = FMath::FloorToInt32(Box.Min.X); X <= FMath::FloorToInt32(Box.Max.X); ++X)
				{
					const colony::CellPos C{X, Y, 0};
					if (Map->inBounds(C) && Cells.Contains(Map->index(C)))
					{
						return true;
					}
				}
			}
			return false;
		}
	};

	/**
	 * A flat-ish triangle of a surface, given as map points (metres) and heights over the ground (metres): split finer
	 * where a hole is near, its pieces over holes left out, so a crater's square shows through to the crater piece.
	 */
	void RdSurfaceTri(FRdMesh& Out, const colony::Map& Map, const FRdHoles& Holes, const FVector2D& A, const FVector2D& B, const FVector2D& C,
		double HA, double HB, double HC, int32& Cut, int32 Depth = 0)
	{
		FBox2D Box(ForceInit);
		Box += A;
		Box += B;
		Box += C;
		const double Size = FMath::Max(Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y);
		if (Holes.Near(Box) && Size > RdHoleStep && Depth < 8)
		{
			const FVector2D AB = (A + B) * 0.5;
			const FVector2D BC = (B + C) * 0.5;
			const FVector2D CA = (C + A) * 0.5;
			const double HAB = (HA + HB) * 0.5;
			const double HBC = (HB + HC) * 0.5;
			const double HCA = (HC + HA) * 0.5;
			RdSurfaceTri(Out, Map, Holes, A, AB, CA, HA, HAB, HCA, Cut, Depth + 1);
			RdSurfaceTri(Out, Map, Holes, AB, B, BC, HAB, HB, HBC, Cut, Depth + 1);
			RdSurfaceTri(Out, Map, Holes, CA, BC, C, HCA, HBC, HC, Cut, Depth + 1);
			RdSurfaceTri(Out, Map, Holes, AB, BC, CA, HAB, HBC, HCA, Cut, Depth + 1);
			return;
		}
		const FVector2D Mid = (A + B + C) / 3.0;
		if (Holes.At(Mid.X, Mid.Y))
		{
			++Cut;
			return;
		}
		const auto P = [&Map](const FVector2D& Q, double H)
		{
			return FVector(Q.X * 100.0, Q.Y * 100.0, (RdGround(Map, Q.X, Q.Y) + H) * 100.0);
		};
		Out.Tri(P(A, HA), P(B, HB), P(C, HC));
	}

	/** A quad A B C D (counter-clockwise in map terms) of a surface. */
	void RdSurfaceQuad(FRdMesh& Out, const colony::Map& Map, const FRdHoles& Holes, const FVector2D& A, const FVector2D& B, const FVector2D& C,
		const FVector2D& D, double HA, double HB, double HC, double HD, int32& Cut)
	{
		RdSurfaceTri(Out, Map, Holes, A, B, C, HA, HB, HC, Cut);
		RdSurfaceTri(Out, Map, Holes, A, C, D, HA, HC, HD, Cut);
	}

	/** A wall standing on the line A..B from height Low to High over the ground (each end its own), facing `Out`. */
	void RdWall(FRdMesh& Mesh, const colony::Map& Map, const FRdHoles& Holes, const FVector2D& A, const FVector2D& B, double LowA, double HighA,
		double LowB, double HighB, const FVector2D& Facing)
	{
		const FVector2D Mid = (A + B) * 0.5;
		if (Holes.At(Mid.X, Mid.Y))
		{
			return;
		}
		const double GA = RdGround(Map, A.X, A.Y);
		const double GB = RdGround(Map, B.X, B.Y);
		const FVector A0(A.X * 100.0, A.Y * 100.0, (GA + LowA) * 100.0);
		const FVector A1(A.X * 100.0, A.Y * 100.0, (GA + HighA) * 100.0);
		const FVector B0(B.X * 100.0, B.Y * 100.0, (GB + LowB) * 100.0);
		const FVector B1(B.X * 100.0, B.Y * 100.0, (GB + HighB) * 100.0);
		const FVector Want(Facing.X, Facing.Y, 0.0);
		Mesh.Tri(A0, A1, B1, Want);
		Mesh.Tri(A0, B1, B0, Want);
	}

	/** A polyline resampled to `Count` points evenly by length. */
	TArray<FVector2D> RdResample(const std::vector<colony::RoadVec>& Line, int32 Count)
	{
		TArray<FVector2D> Out;
		if (Line.empty() || Count < 2)
		{
			return Out;
		}
		TArray<double> Along;
		Along.Add(0.0);
		for (size_t I = 1; I < Line.size(); ++I)
		{
			Along.Add(Along.Last() + FVector2D::Distance(RdV(Line[I]), RdV(Line[I - 1])));
		}
		const double Total = Along.Last();
		size_t K = 0;
		for (int32 I = 0; I < Count; ++I)
		{
			const double At = Total * I / (Count - 1);
			while (K + 2 < Line.size() && Along[K + 1] < At)
			{
				++K;
			}
			if (Line.size() == 1)
			{
				Out.Add(RdV(Line[0]));
				continue;
			}
			const double Span = FMath::Max(Along[K + 1] - Along[K], 1.0e-6);
			Out.Add(FMath::Lerp(RdV(Line[K]), RdV(Line[K + 1]), FMath::Clamp((At - Along[K]) / Span, 0.0, 1.0)));
		}
		return Out;
	}

	/** Ear clipping of a simple counter-clockwise polygon (map terms). */
	void RdTriangulate(const TArray<FVector2D>& Poly, TArray<int32>& Out)
	{
		TArray<int32> Left;
		for (int32 I = 0; I < Poly.Num(); ++I)
		{
			Left.Add(I);
		}
		const auto Cross = [](const FVector2D& A, const FVector2D& B, const FVector2D& C) { return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); };
		int32 Guard = 0;
		while (Left.Num() > 3 && Guard++ < 10000)
		{
			bool bClipped = false;
			for (int32 I = 0; I < Left.Num(); ++I)
			{
				const int32 IA = Left[(I + Left.Num() - 1) % Left.Num()];
				const int32 IB = Left[I];
				const int32 IC = Left[(I + 1) % Left.Num()];
				const FVector2D& A = Poly[IA];
				const FVector2D& B = Poly[IB];
				const FVector2D& C = Poly[IC];
				if (Cross(A, B, C) <= 1.0e-9)
				{
					continue;  // a reflex (or flat) corner is no ear
				}
				bool bInside = false;
				for (const int32 J : Left)
				{
					if (J == IA || J == IB || J == IC)
					{
						continue;
					}
					const FVector2D& P = Poly[J];
					if (Cross(A, B, P) > 0.0 && Cross(B, C, P) > 0.0 && Cross(C, A, P) > 0.0)
					{
						bInside = true;
						break;
					}
				}
				if (bInside)
				{
					continue;
				}
				Out.Append({IA, IB, IC});
				Left.RemoveAt(I);
				bClipped = true;
				break;
			}
			if (!bClipped)
			{
				// Not simple after all (rounding at a tight corner): fan the rest from its first point.
				for (int32 I = 1; I + 1 < Left.Num(); ++I)
				{
					Out.Append({Left[0], Left[I], Left[I + 1]});
				}
				Left.Reset();
			}
		}
		if (Left.Num() == 3)
		{
			Out.Append({Left[0], Left[1], Left[2]});
		}
	}

	FString RdFloorSurface(const colony::Sim& Sim, colony::DefId SurfaceDef)
	{
		const colony::RoadSurfaceInfo* Info = Sim.roads().surfaceInfo(SurfaceDef);
		if (!Info || !Info->floor.valid())
		{
			return FString();
		}
		return UTF8_TO_TCHAR(Sim.defs().get(Info->floor).text("visual.floorSurface").c_str());
	}
}

bool URoadSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URoadSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URoadSubsystem, STATGROUP_Tickables);
}

void URoadSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void URoadSubsystem::Deinitialize()
{
	Teardown();
	Super::Deinitialize();
}

void URoadSubsystem::Teardown()
{
	if (DrawActor)
	{
		JoinedPictures::Leave(DrawActor, BuiltGeneration);  // stays to be seen from a joined tile
	}
	DrawActor = nullptr;
	Meshes.Reset();
	Props.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	Signature = ~0ULL;
	SegmentsDrawn = 0;
	JunctionsDrawn = 0;
	HolesCut = 0;
	PropsPlaced = 0;
	Triangles = 0;
	Points.Reset();
}

void URoadSubsystem::LoadMaterials()
{
	if (!Paint)
	{
		Paint = WetnessShared::LoadSolidMaterial();
	}
}

UMaterialInterface* URoadSubsystem::SurfaceMaterial(const FString& FloorSurface)
{
	if (FloorSurface.IsEmpty())
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInterface>* Found = Surfaces.Find(FloorSurface))
	{
		return *Found;
	}
	const FString Name = FString::Printf(TEXT("MI_Surface_%s"), *FloorSurface);
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), RdSurfaceFolder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Material)
	{
		UE_LOG(LogTemp, Warning, TEXT("Roads: %s not found (the update's stuff textures and SurfaceMaterials steps make it); plain colour"), *Name);
	}
	Surfaces.Add(FloorSurface, Material);
	return Material;
}

UStaticMesh* URoadSubsystem::KitMesh(const TCHAR* Name)
{
	if (const TObjectPtr<UStaticMesh>* Found = Kit.Find(Name))
	{
		return *Found;
	}
	// The Astra road kit, imported like every Codex building (assets/codex_art.json): /Game/Rim3D/Generated/Buildings/RD_K_<Piece>.
	const FString Path = FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), RdKitFolder, Name, Name, Name);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Kit.Add(Name, Mesh);
	return Mesh;
}

UInstancedStaticMeshComponent* URoadSubsystem::PropComponent(UStaticMesh* Mesh)
{
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = Props.Find(Mesh))
	{
		return *Found;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(DrawActor);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(DrawActor->GetRootComponent());
	Component->RegisterComponent();
	Props.Add(Mesh, Component);
	return Component;
}

void URoadSubsystem::Rebuild()
{
	USimSubsystem* Sim = Bridge.Get();
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Map& Map = Core.map();
	const colony::Roads& Roads = Core.roads();
	++Rebuilds;
	LoadMaterials();
	if (!DrawActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
		USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("RoadsRoot"));
		DrawActor->SetRootComponent(Root);
		Root->RegisterComponent();
		Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
		DrawActor->SetActorLabel(TEXT("Roads"));
#endif
	}
	for (TPair<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Props)
	{
		if (Pair.Value)
		{
			Pair.Value->ClearInstances();
		}
	}
	SegmentsDrawn = 0;
	JunctionsDrawn = 0;
	HolesCut = 0;
	PropsPlaced = 0;
	Triangles = 0;

	FRdHoles Holes;
	Holes.Map = &Map;
	Holes.Roads = &Roads;
	for (const int32 Index : Roads.brokenCells())
	{
		Holes.Cells.Add(Index);
	}
	const bool bProps = GRoadsProps.GetValueOnGameThread() != 0;
	UMaterialInterface* KerbMaterial = SurfaceMaterial(TEXT("path_concrete"));

	// Sections of every mesh: 0 carriageway, 1 pavement, 2 kerbs and gutters, 3 white paint, 4 yellow paint.
	struct FRdParts
	{
		FRdMesh Road, Walk, Kerb, White, Yellow;
		UMaterialInterface* RoadMaterial = nullptr;
		UMaterialInterface* WalkMaterial = nullptr;
	};
	int32 Used = 0;
	const auto Emit = [&](FRdParts& Parts)
	{
		if (Parts.Road.Positions.IsEmpty() && Parts.Walk.Positions.IsEmpty())
		{
			return;
		}
		UProceduralMeshComponent* Mesh = Used < Meshes.Num() ? Meshes[Used].Get() : nullptr;
		if (!Mesh)
		{
			Mesh = NewObject<UProceduralMeshComponent>(DrawActor);
			Mesh->bUseAsyncCooking = false;
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->SetCastShadow(true);
			Mesh->SetupAttachment(DrawActor->GetRootComponent());
			Mesh->RegisterComponent();
			Meshes.Add(Mesh);
		}
		RdApply(Mesh, 0, Parts.Road, Parts.RoadMaterial ? Parts.RoadMaterial : Paint.Get());
		RdApply(Mesh, 1, Parts.Walk, Parts.WalkMaterial ? Parts.WalkMaterial : Paint.Get());
		RdApply(Mesh, 2, Parts.Kerb, KerbMaterial ? KerbMaterial : Paint.Get());
		RdApply(Mesh, 3, Parts.White, Paint);
		RdApply(Mesh, 4, Parts.Yellow, Paint);
		Triangles += (Parts.Road.Triangles.Num() + Parts.Walk.Triangles.Num() + Parts.Kerb.Triangles.Num() + Parts.White.Triangles.Num() +
			Parts.Yellow.Triangles.Num()) / 3;
		++Used;
	};
	const auto Prepare = [&](FRdParts& Parts, colony::DefId SurfaceDef, colony::DefId PavementDef)
	{
		Parts.RoadMaterial = SurfaceMaterial(RdFloorSurface(Core, SurfaceDef));
		Parts.WalkMaterial = PavementDef.valid() ? SurfaceMaterial(RdFloorSurface(Core, PavementDef)) : nullptr;
		Parts.Road.Color = Parts.RoadMaterial ? FColor::White : RdPlainRoad;
		Parts.Walk.Color = Parts.WalkMaterial ? FColor::White : RdPlainPavement;
		Parts.Kerb.Color = KerbMaterial ? FColor::White : RdPlainKerb;
		Parts.White.Color = RdWhite;
		Parts.Yellow.Color = RdYellow;
	};
	UStaticMesh* DrainMesh = bProps ? KitMesh(TEXT("RD_K_Drain_Grate")) : nullptr;
	UStaticMesh* ManholeMesh = bProps ? KitMesh(TEXT("RD_K_Manhole_Round")) : nullptr;
	const auto PlaceProp = [&](UStaticMesh* Mesh, const FVector2D& At, const FVector2D& Forward, double Lift)
	{
		if (!Mesh || Holes.At(At.X, At.Y))
		{
			return;
		}
		const FVector Location(At.X * 100.0, At.Y * 100.0, (RdGround(Map, At.X, At.Y) + Lift) * 100.0);
		PropComponent(Mesh)->AddInstance(FTransform(FRotationMatrix::MakeFromXZ(FVector(Forward.X, Forward.Y, 0.0), FVector::UpVector).Rotator(), Location), false);
		++PropsPlaced;
	};
	// A kerb-side kit piece: its origin on the kerb face, its +Y pointing at the road centre.
	const auto PlaceSideProp = [&](UStaticMesh* Mesh, const FVector2D& At, const FVector2D& Roadward, double Lift)
	{
		if (!Mesh || Holes.At(At.X, At.Y))
		{
			return;
		}
		const FVector Location(At.X * 100.0, At.Y * 100.0, (RdGround(Map, At.X, At.Y) + Lift) * 100.0);
		const FRotator Turn = FRotationMatrix::MakeFromYZ(FVector(Roadward.X, Roadward.Y, 0.0), FVector::UpVector).Rotator();
		PropComponent(Mesh)->AddInstance(FTransform(Turn, Location), false);
		++PropsPlaced;
	};

	// ---- Segments ----
	for (const colony::RoadSegment& Seg : Roads.segments())
	{
		if (Seg.from < 0 || !Seg.complete() || Seg.line.size() < 2)
		{
			continue;
		}
		const colony::RoadKindInfo* KindInfo = Roads.kindInfo(Seg.kind);
		if (!KindInfo)
		{
			continue;
		}
		FRdParts Parts;
		Prepare(Parts, Seg.surface, Seg.pavement);
		const bool bFootpath = KindInfo->footpath;
		const bool bKerbs = KindInfo->kerbs && !bFootpath;
		const double HalfWidth = KindInfo->width * 0.5;
		const double PavementWidth = Seg.pavement.valid() && !bFootpath ? KindInfo->pavement : 0.0;
		const double Start = Seg.trimStart;
		const double End = Seg.length() - Seg.trimEnd;
		if (End - Start < 0.1)
		{
			continue;
		}
		// Stations along the line: its own points inside the trims, and the trim points themselves.
		struct FStation
		{
			double Along;
			FVector2D At;
			FVector2D Left;
		};
		TArray<FStation> Stations;
		const auto PointAt = [&Seg](double Along, FVector2D& OutAt, FVector2D& OutDir)
		{
			size_t K = 0;
			while (K + 2 < Seg.line.size() && Seg.along[K + 1] < Along)
			{
				++K;
			}
			const double Span = FMath::Max(static_cast<double>(Seg.along[K + 1] - Seg.along[K]), 1.0e-6);
			const double T = FMath::Clamp((Along - Seg.along[K]) / Span, 0.0, 1.0);
			OutAt = FMath::Lerp(RdV(Seg.line[K]), RdV(Seg.line[K + 1]), T);
			// The direction smoothed over the neighbouring pieces, so the cross-sections fan evenly round a bend.
			const size_t K0 = K > 0 ? K - 1 : K;
			const size_t K1 = FMath::Min(K + 2, Seg.line.size() - 1);
			OutDir = (RdV(Seg.line[K1]) - RdV(Seg.line[K0])).GetSafeNormal();
		};
		{
			FVector2D At;
			FVector2D Dir;
			PointAt(Start, At, Dir);
			Stations.Add({Start, At, RdLeft(Dir)});
			for (size_t I = 0; I < Seg.line.size(); ++I)
			{
				if (Seg.along[I] > Start + 0.05 && Seg.along[I] < End - 0.05)
				{
					PointAt(Seg.along[I], At, Dir);
					Stations.Add({static_cast<double>(Seg.along[I]), At, RdLeft(Dir)});
				}
			}
			PointAt(End, At, Dir);
			Stations.Add({End, At, RdLeft(Dir)});
		}
		// Crossings: the dropped kerb's height along the road.
		TArray<double> Crossings;
		for (const float C : Seg.crossings)
		{
			Crossings.Add(C);
		}
		for (const float C : Seg.autoCrossings)
		{
			Crossings.Add(C);
		}
		const auto KerbAt = [&Crossings](double Along)
		{
			double Best = 1.0e9;
			for (const double C : Crossings)
			{
				Best = FMath::Min(Best, FMath::Abs(Along - C));
			}
			const double Half = colony::Roads::kCrossingWidth * 0.5;
			if (Best <= Half)
			{
				return RdDroppedKerb;
			}
			return FMath::Lerp(RdDroppedKerb, RdKerbTop, FMath::Clamp((Best - Half) / 1.0, 0.0, 1.0));
		};
		const double Raise = bKerbs ? 1.0 : 0.0;
		const auto Pt = [](const FStation& S, double Offset) { return S.At + S.Left * Offset; };

		// The carriageway (a footpath: the path) in strips across.
		const double Inner = bKerbs ? HalfWidth - RdGutter : HalfWidth;
		const int32 Columns = FMath::Max(1, FMath::CeilToInt32(2.0 * Inner / RdColumn));
		FRdMesh& Carriage = bFootpath ? Parts.Walk : Parts.Road;
		for (int32 I = 0; I + 1 < Stations.Num(); ++I)
		{
			const FStation& S0 = Stations[I];
			const FStation& S1 = Stations[I + 1];
			for (int32 C = 0; C < Columns; ++C)
			{
				const double U0 = -Inner + 2.0 * Inner * C / Columns;
				const double U1 = -Inner + 2.0 * Inner * (C + 1) / Columns;
				// Counter-clockwise in map terms: right edge forward, then back along the left.
				RdSurfaceQuad(Carriage, Map, Holes, Pt(S0, U0), Pt(S1, U0), Pt(S1, U1), Pt(S0, U1), RdRoadLift, RdRoadLift, RdRoadLift, RdRoadLift, HolesCut);
			}
			if (!bKerbs)
			{
				continue;
			}
			for (const double Side : {-1.0, 1.0})
			{
				// The gutter: a concrete channel at road level, then the kerb (face, bevel, top), then the pavement.
				const double G0 = Side * Inner;
				const double G1 = Side * HalfWidth;
				const double K0 = KerbAt(S0.Along);
				const double K1 = KerbAt(S1.Along);
				const auto Quad = [&](FRdMesh& Mesh, double UA, double UB, double HA0, double HB0, double HA1, double HB1)
				{
					// UA/UB offsets (UA nearer the middle), heights at station 0 (A, B) and station 1.
					if (Side > 0.0)
					{
						RdSurfaceQuad(Mesh, Map, Holes, Pt(S0, UA), Pt(S1, UA), Pt(S1, UB), Pt(S0, UB), HA0, HA1, HB1, HB0, HolesCut);
					}
					else
					{
						RdSurfaceQuad(Mesh, Map, Holes, Pt(S0, UB), Pt(S1, UB), Pt(S1, UA), Pt(S0, UA), HB0, HB1, HA1, HA0, HolesCut);
					}
				};
				Quad(Parts.Kerb, G0, G1, RdRoadLift - 0.01, RdRoadLift - 0.01, RdRoadLift - 0.01, RdRoadLift - 0.01);
				// The kerb's face, a little battered, then a 3 cm bevel and the stone's top.
				const FVector2D Out = S0.Left * Side;
				RdWall(Parts.Kerb, Map, Holes, Pt(S0, G1), Pt(S1, G1), RdRoadLift - 0.01, RdRoadLift + K0 * Raise - 0.03, RdRoadLift - 0.01,
					RdRoadLift + K1 * Raise - 0.03, -Out);
				Quad(Parts.Kerb, G1, G1 + Side * 0.03, RdRoadLift + K0 * Raise - 0.03, RdRoadLift + K0 * Raise, RdRoadLift + K1 * Raise - 0.03,
					RdRoadLift + K1 * Raise);
				Quad(Parts.Kerb, G1 + Side * 0.03, G1 + Side * RdKerbWidth, RdRoadLift + K0 * Raise, RdRoadLift + K0 * Raise, RdRoadLift + K1 * Raise,
					RdRoadLift + K1 * Raise);
				if (PavementWidth <= 0.0)
				{
					continue;
				}
				// The pavement: from the kerb's back, ramping up from a dropped kerb, to its back edge and a skirt into the ground.
				const double P0 = HalfWidth + RdKerbWidth;
				const double PR = FMath::Min(HalfWidth + RdRampBack, HalfWidth + PavementWidth - 0.1);
				const double P1 = HalfWidth + PavementWidth;
				const double Full = RdRoadLift + RdKerbTop;
				Quad(Parts.Walk, Side * P0, Side * PR, RdRoadLift + K0, Full, RdRoadLift + K1, Full);
				Quad(Parts.Walk, Side * PR, Side * P1, Full, Full, Full, Full);
				RdWall(Parts.Walk, Map, Holes, Pt(S0, Side * P1), Pt(S1, Side * P1), -RdSkirt, Full, -RdSkirt, Full, Out);
			}
		}
		if (!bKerbs && PavementWidth > 0.0)
		{
			// A track's verges: the pavement surface flush with the ground either side.
			for (int32 I = 0; I + 1 < Stations.Num(); ++I)
			{
				const FStation& S0 = Stations[I];
				const FStation& S1 = Stations[I + 1];
				RdSurfaceQuad(Parts.Walk, Map, Holes, Pt(S0, HalfWidth), Pt(S1, HalfWidth), Pt(S1, HalfWidth + PavementWidth), Pt(S0, HalfWidth + PavementWidth),
					RdRoadLift, RdRoadLift, RdRoadLift, RdRoadLift, HolesCut);
				RdSurfaceQuad(Parts.Walk, Map, Holes, Pt(S0, -HalfWidth - PavementWidth), Pt(S1, -HalfWidth - PavementWidth), Pt(S1, -HalfWidth), Pt(S0, -HalfWidth),
					RdRoadLift, RdRoadLift, RdRoadLift, RdRoadLift, HolesCut);
			}
		}

		// ---- Painted lines ----
		if (!bFootpath)
		{
			// A line of `Width` at offset `U`, drawn where (Along mod Period) < On (On >= Period: solid).
			const auto Line = [&](FRdMesh& Mesh, double U, double Width, double On, double Period, double From, double To)
			{
				for (int32 I = 0; I + 1 < Stations.Num(); ++I)
				{
					const FStation& S0 = Stations[I];
					const FStation& S1 = Stations[I + 1];
					const double A0 = FMath::Max(S0.Along, From);
					const double A1 = FMath::Min(S1.Along, To);
					if (A1 <= A0)
					{
						continue;
					}
					const double Mid = (A0 + A1) * 0.5;
					if (On < Period && FMath::Fmod(Mid, Period) >= On)
					{
						continue;
					}
					const double T0 = (A0 - S0.Along) / FMath::Max(S1.Along - S0.Along, 1.0e-6);
					const double T1 = (A1 - S0.Along) / FMath::Max(S1.Along - S0.Along, 1.0e-6);
					const FVector2D C0 = FMath::Lerp(S0.At, S1.At, T0);
					const FVector2D C1 = FMath::Lerp(S0.At, S1.At, T1);
					const FVector2D L0 = FMath::Lerp(S0.Left, S1.Left, T0).GetSafeNormal();
					const FVector2D L1 = FMath::Lerp(S0.Left, S1.Left, T1).GetSafeNormal();
					RdSurfaceQuad(Mesh, Map, Holes, C0 + L0 * (U - Width * 0.5), C1 + L1 * (U - Width * 0.5), C1 + L1 * (U + Width * 0.5), C0 + L0 * (U + Width * 0.5),
						RdPaintLift, RdPaintLift, RdPaintLift, RdPaintLift, HolesCut);
				}
			};
			// Lines stop short of crossings and junctions.
			TArray<TPair<double, double>> Runs;
			{
				TArray<double> Cuts = Crossings;
				Cuts.Sort();
				double From = Start + 0.5;
				for (const double C : Cuts)
				{
					const double Before = C - colony::Roads::kCrossingWidth * 0.5 - 2.0;
					if (Before > From)
					{
						Runs.Add({From, Before});
					}
					From = FMath::Max(From, C + colony::Roads::kCrossingWidth * 0.5 + 2.0);
				}
				if (End - 0.5 > From)
				{
					Runs.Add({From, End - 0.5});
				}
			}
			const int32 PerSide = FMath::Max(1, KindInfo->lanes / 2);
			const double LaneWidth = (KindInfo->width - 2.0 * KindInfo->shoulder) / FMath::Max(1, KindInfo->lanes);
			for (const TPair<double, double>& Run : Runs)
			{
				const std::string& Centre = KindInfo->centreLine;
				if (Centre == "dashed")
				{
					Line(Parts.White, 0.0, 0.10, 3.0, 9.0, Run.Key, Run.Value);
				}
				else if (Centre == "double")
				{
					Line(Parts.Yellow, -0.10, 0.10, 1.0, 1.0, Run.Key, Run.Value);
					Line(Parts.Yellow, 0.10, 0.10, 1.0, 1.0, Run.Key, Run.Value);
				}
				if (KindInfo->laneLine == "dashed" && PerSide >= 2)
				{
					for (int32 L = 1; L < PerSide; ++L)
					{
						Line(Parts.White, LaneWidth * L, 0.10, 3.0, 12.0, Run.Key, Run.Value);
						Line(Parts.White, -LaneWidth * L, 0.10, 3.0, 12.0, Run.Key, Run.Value);
					}
				}
				if (KindInfo->edgeLine == "solid" && KindInfo->shoulder > 0.0f)
				{
					const double Edge = HalfWidth - KindInfo->shoulder;
					Line(Parts.White, Edge, 0.15, 1.0, 1.0, Run.Key, Run.Value);
					Line(Parts.White, -Edge, 0.15, 1.0, 1.0, Run.Key, Run.Value);
				}
			}
			// Zebra crossings: 0.5 m bars across the carriageway, 3 m long along it.
			for (const double C : Crossings)
			{
				const double From = C - colony::Roads::kCrossingWidth * 0.5;
				const double To = C + colony::Roads::kCrossingWidth * 0.5;
				for (double U = -HalfWidth + 0.75; U < HalfWidth - 0.4; U += 1.0)
				{
					Line(Parts.White, U, 0.5, 1.0, 1.0, From, To);
				}
			}
			// Stop lines on the way into a junction (right-hand traffic: the right half going towards the far end).
			const auto StopLine = [&](bool bAtEnd)
			{
				const colony::RoadNode* Node = Roads.node(bAtEnd ? Seg.to : Seg.from);
				if (!Node || Node->segments.size() < 3)
				{
					return;
				}
				double Edge = bAtEnd ? End : Start;
				for (const double C : Crossings)
				{
					const double Far = bAtEnd ? C - colony::Roads::kCrossingWidth * 0.5 : C + colony::Roads::kCrossingWidth * 0.5;
					if (FMath::Abs(Far - Edge) < 6.0)
					{
						Edge = Far;
					}
				}
				const double At = bAtEnd ? Edge - 1.0 : Edge + 1.0;
				const double Width = 0.3;
				// Going towards `to` the traffic keeps right of the line (offsets below 0); towards `from`, above 0.
				const double U0 = bAtEnd ? -HalfWidth + (bKerbs ? RdGutter : 0.2) : 0.15;
				const double U1 = bAtEnd ? -0.15 : HalfWidth - (bKerbs ? RdGutter : 0.2);
				Line(Parts.White, (U0 + U1) * 0.5, U1 - U0, 1.0, 1.0, At - Width * 0.5, At + Width * 0.5);
			};
			StopLine(true);
			StopLine(false);
		}

		// ---- Drains and manholes ----
		if (bKerbs)
		{
			for (double At = Start + 6.0; At < End - 3.0; At += 25.0)
			{
				FVector2D P;
				FVector2D Dir;
				PointAt(At, P, Dir);
				const FVector2D Left = RdLeft(Dir);
				bool bClear = true;
				for (const double C : Crossings)
				{
					bClear = bClear && FMath::Abs(At - C) > 3.0;
				}
				if (!bClear)
				{
					continue;
				}
				// The grate in the gutter: the kit's origin sits on the kerb face and its +Y reaches out into the road.
				PlaceSideProp(DrainMesh, P + Left * HalfWidth, -Left, RdRoadLift - 0.03);
				PlaceSideProp(DrainMesh, P - Left * HalfWidth, Left, RdRoadLift - 0.03);
			}
			for (double At = Start + 18.0; At < End - 6.0; At += 45.0)
			{
				FVector2D P;
				FVector2D Dir;
				PointAt(At, P, Dir);
				// In the middle of the first lane right of the line, where the wheels don't run.
				const double LaneWidth = (KindInfo->width - 2.0 * KindInfo->shoulder) / FMath::Max(1, KindInfo->lanes);
				PlaceProp(ManholeMesh, P - RdLeft(Dir) * (LaneWidth * 0.5), Dir, RdRoadLift);
			}
		}
		++SegmentsDrawn;
		Emit(Parts);
	}

	// ---- Junctions, bends and dead ends ----
	for (const colony::RoadNode& Node : Roads.nodes())
	{
		if (Node.segments.empty() || !Roads.nodeComplete(Node.id) || (Node.area.empty() && Node.corners.empty()))
		{
			continue;
		}
		// The look of the widest road meeting here.
		const colony::RoadSegment* Widest = nullptr;
		for (const int32 Id : Node.segments)
		{
			const colony::RoadSegment* S = Roads.segment(Id);
			const colony::RoadKindInfo* K = S ? Roads.kindInfo(S->kind) : nullptr;
			if (S && K && (!Widest || K->width > Roads.kindInfo(Widest->kind)->width))
			{
				Widest = S;
			}
		}
		if (!Widest)
		{
			continue;
		}
		const colony::RoadKindInfo* KindInfo = Roads.kindInfo(Widest->kind);
		const bool bFootpath = KindInfo->footpath;
		const bool bKerbs = KindInfo->kerbs && !bFootpath;
		FRdParts Parts;
		Prepare(Parts, Widest->surface, Widest->pavement);
		FRdMesh& Carriage = bFootpath ? Parts.Walk : Parts.Road;
		if (Node.area.size() >= 3)
		{
			TArray<FVector2D> Poly;
			for (const colony::RoadVec& P : Node.area)
			{
				Poly.Add(RdV(P));
			}
			TArray<int32> Tris;
			RdTriangulate(Poly, Tris);
			for (int32 I = 0; I + 2 < Tris.Num(); I += 3)
			{
				RdSurfaceTri(Carriage, Map, Holes, Poly[Tris[I]], Poly[Tris[I + 1]], Poly[Tris[I + 2]], RdRoadLift, RdRoadLift, RdRoadLift, HolesCut);
			}
		}
		// Each corner: the kerb round it and the pavement behind it.
		for (const colony::RoadCorner& Corner : Node.corners)
		{
			if (Corner.kerb.size() < 2 || !bKerbs)
			{
				continue;
			}
			double Length = 0.0;
			for (size_t I = 1; I < Corner.kerb.size(); ++I)
			{
				Length += FVector2D::Distance(RdV(Corner.kerb[I]), RdV(Corner.kerb[I - 1]));
			}
			const int32 Count = FMath::Clamp(FMath::CeilToInt32(Length / 0.4) + 1, 2, 400);
			const TArray<FVector2D> Kerb = RdResample(Corner.kerb, Count);
			const TArray<FVector2D> Outer = Corner.outer.size() >= 2 ? RdResample(Corner.outer, Count) : TArray<FVector2D>();
			for (int32 I = 0; I + 1 < Count; ++I)
			{
				const FVector2D A = Kerb[I];
				const FVector2D B = Kerb[I + 1];
				// Away from the carriageway: the kerb runs counter-clockwise round the node with the road on its left... so the
				// pavement is on its right.
				const FVector2D Along = (B - A).GetSafeNormal();
				const FVector2D Out = -RdLeft(Along);
				const double Top = RdRoadLift + RdKerbTop;
				RdWall(Parts.Kerb, Map, Holes, A, B, RdRoadLift - 0.01, Top - 0.03, RdRoadLift - 0.01, Top - 0.03, -Out);
				RdSurfaceQuad(Parts.Kerb, Map, Holes, A, A + Out * 0.03, B + Out * 0.03, B, Top - 0.03, Top, Top, Top - 0.03, HolesCut);
				RdSurfaceQuad(Parts.Kerb, Map, Holes, A + Out * 0.03, A + Out * RdKerbWidth, B + Out * RdKerbWidth, B + Out * 0.03, Top, Top, Top, Top, HolesCut);
				// The gutter in front of it.
				RdSurfaceQuad(Parts.Kerb, Map, Holes, A - Out * RdGutter, A, B, B - Out * RdGutter, RdRoadLift - 0.005, RdRoadLift - 0.005, RdRoadLift - 0.005,
					RdRoadLift - 0.005, HolesCut);
				if (Outer.Num() == Count)
				{
					const FVector2D OA = Outer[I];
					const FVector2D OB = Outer[I + 1];
					RdSurfaceQuad(Parts.Walk, Map, Holes, A + Out * RdKerbWidth, OA, OB, B + Out * RdKerbWidth, Top, Top, Top, Top, HolesCut);
					RdWall(Parts.Walk, Map, Holes, OA, OB, -RdSkirt, Top, -RdSkirt, Top, Out);
				}
			}
		}
		++JunctionsDrawn;
		Emit(Parts);
	}

	// Meshes no longer used.
	for (int32 I = Meshes.Num() - 1; I >= Used; --I)
	{
		if (Meshes[I])
		{
			Meshes[I]->DestroyComponent();
		}
		Meshes.RemoveAt(I);
	}

	// ---- Craters: the Astra crater pieces in the holes ----
	if (bProps)
	{
		for (const colony::RoadCrater& Crater : Roads.craters())
		{
			const TCHAR* Name = Crater.size >= 5 ? TEXT("RD_K_Crater_L") : (Crater.size >= 3 ? TEXT("RD_K_Crater_M") : TEXT("RD_K_Crater_S"));
			UStaticMesh* Mesh = KitMesh(Name);
			if (!Mesh)
			{
				continue;
			}
			const double X = Crater.cell.x + 0.5;
			const double Y = Crater.cell.y + 0.5;
			const FVector Location(X * 100.0, Y * 100.0, (RdGround(Map, X, Y) + RdRoadLift) * 100.0);
			PropComponent(Mesh)->AddInstance(FTransform(FRotator(0.0, 90.0 * (Crater.seed % 4), 0.0), Location), false);
			++PropsPlaced;
		}
		// Patches where cells were relaid.
		if (UStaticMesh* Patch = KitMesh(TEXT("RD_K_Patch_A")))
		{
			for (const int32 Index : Roads.cells())
			{
				const colony::CellPos C = Map.cellAt(Index);
				if (Roads.patchedAt(C) && Roads.zoneAt(C) == colony::RoadZone::Carriageway && Roads.drawnAsRoad(C))
				{
					const FVector Location((C.x + 0.5) * 100.0, (C.y + 0.5) * 100.0, (RdGround(Map, C.x + 0.5, C.y + 0.5) + RdRoadLift + 0.002) * 100.0);
					PropComponent(Patch)->AddInstance(FTransform(FRotator(0.0, 90.0 * ((C.x * 7 + C.y * 13) % 4), 0.0), Location), false);
					++PropsPlaced;
				}
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("Roads drawn: %d roads, %d junctions, %d triangles, %d holes, %d props"), SegmentsDrawn, JunctionsDrawn, Triangles, HolesCut, PropsPlaced);
}

// ---- Tools ----

bool URoadSubsystem::IsToolActive() const
{
	const UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr;
	return Orders && Orders->GetTool() == EOrderTool::Road;
}

void URoadSubsystem::SetKind(const FString& NewKind)
{
	if (Kind != NewKind)
	{
		Surface.Reset();
		Pavement.Reset();
		bNoPavement = false;
	}
	Kind = NewKind;
	Mode = ERoadToolMode::Draw;
	Points.Reset();
}

void URoadSubsystem::HandleClick(const FSimPick& Pick)
{
	USimSubsystem* Sim = Bridge.Get();
	UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr;
	if (!Sim || !Sim->GetSim() || !Orders)
	{
		return;
	}
	const FVector Local = (Pick.Location - Sim->GetWorldOrigin()) / 100.0;
	const FVector2D At(Local.X, Local.Y);
	const colony::Roads& Roads = Sim->GetSim()->roads();
	if (Mode == ERoadToolMode::Draw)
	{
		const colony::RoadVec Snapped = Roads.snap(Roads.kindByName(TCHAR_TO_UTF8(*Kind)), colony::RoadVec{static_cast<float>(At.X), static_cast<float>(At.Y)});
		const FVector2D P(Snapped.x, Snapped.y);
		if (Points.Num() > 0 && FVector2D::Distance(Points.Last(), P) < 0.5)
		{
			// The same point twice (a double click): the road ends here.
			Finish();
			return;
		}
		Points.Add(P);
		Orders->SayText(Points.Num() == 1 ? TEXT("Road started: click along the way, right click to finish") : FString::Printf(TEXT("%d points: right click to finish"), Points.Num()));
		return;
	}
	// The other tools work on the road under the click.
	const colony::CellPos Cell{FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), 0};
	int32 Segment = Roads.segmentAt(Cell);
	if (Segment < 0)
	{
		Orders->SayText(TEXT("Click on a road"));
		return;
	}
	colony::RoadCommand Command;
	Command.segment = Segment;
	Command.x = static_cast<float>(At.X);
	Command.y = static_cast<float>(At.Y);
	switch (Mode)
	{
		case ERoadToolMode::Crossing:
			Command.action = colony::RoadAction::Crossing;
			Orders->SayText(TEXT("Zebra crossing planned"));
			break;
		case ERoadToolMode::Repair:
			Command.action = colony::RoadAction::Repair;
			Orders->SayText(TEXT("Road repair planned: craters and cracks dug up and laid again"));
			break;
		case ERoadToolMode::Remove:
			Command.action = colony::RoadAction::Remove;
			Orders->SayText(TEXT("Road taken away: its floors will be taken up"));
			break;
		default:
			return;
	}
	Orders->SubmitCommand(std::move(Command));
}

bool URoadSubsystem::Finish()
{
	UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr;
	if (Mode != ERoadToolMode::Draw || Points.Num() == 0 || !Orders)
	{
		return false;
	}
	if (Points.Num() < 2)
	{
		Points.Reset();
		Orders->SayText(TEXT("A road needs two points"));
		return true;
	}
	colony::RoadCommand Command;
	Command.action = colony::RoadAction::Plan;
	Command.kind = TCHAR_TO_UTF8(*Kind);
	Command.surface = TCHAR_TO_UTF8(*Surface);
	Command.pavement = bNoPavement ? std::string("none") : std::string(TCHAR_TO_UTF8(*Pavement));
	for (const FVector2D& P : Points)
	{
		Command.points.push_back(static_cast<float>(P.X));
		Command.points.push_back(static_cast<float>(P.Y));
	}
	Orders->SubmitCommand(std::move(Command));
	Orders->SayText(FString::Printf(TEXT("%s planned: builders lay it"), *Kind));
	Points.Reset();
	return true;
}

bool URoadSubsystem::DropPoints()
{
	const bool bHad = Points.Num() > 0;
	Points.Reset();
	return bHad;
}

void URoadSubsystem::DrawPreview() const
{
	const USimSubsystem* Sim = Bridge.Get();
	const UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr;
	if (!Sim || !Sim->GetSim() || !Orders || Mode != ERoadToolMode::Draw)
	{
		return;
	}
	const colony::Roads& Roads = Sim->GetSim()->roads();
	const colony::RoadKindInfo* Info = Roads.kindInfo(Roads.kindByName(TCHAR_TO_UTF8(*Kind)));
	const double Half = Info ? Info->width * 0.5 : 3.5;
	const double Walk = Info && !bNoPavement && !Info->footpath ? Info->pavement : 0.0;
	TArray<FVector2D> Line = Points;
	if (Orders->HasHoverCell() && Points.Num() > 0)
	{
		const colony::CellPos H = Orders->GetHoverCell();
		const colony::RoadVec P = Roads.snap(Info ? Info->def : colony::DefId{}, colony::RoadVec{H.x + 0.5f, H.y + 0.5f});
		Line.Add(FVector2D(P.x, P.y));
	}
	const colony::Map& Map = Sim->GetSim()->map();
	const FVector Origin = Sim->GetWorldOrigin();
	const auto W = [&](const FVector2D& P) { return Origin + FVector(P.X * 100.0, P.Y * 100.0, (RdGround(Map, P.X, P.Y) + 0.25) * 100.0); };
	for (int32 I = 0; I < Line.Num(); ++I)
	{
		DrawDebugSphere(GetWorld(), W(Line[I]), 25.0f, 8, FColor(255, 210, 60), false, -1.0f, SDPG_Foreground);
		if (I + 1 < Line.Num())
		{
			const FVector2D D = (Line[I + 1] - Line[I]).GetSafeNormal();
			const FVector2D L = RdLeft(D);
			DrawDebugLine(GetWorld(), W(Line[I]), W(Line[I + 1]), FColor(255, 210, 60), false, -1.0f, SDPG_Foreground, 6.0f);
			for (const double Side : {-1.0, 1.0})
			{
				DrawDebugLine(GetWorld(), W(Line[I] + L * Side * Half), W(Line[I + 1] + L * Side * Half), FColor(230, 230, 230), false, -1.0f, SDPG_Foreground, 3.0f);
				if (Walk > 0.0)
				{
					DrawDebugLine(GetWorld(), W(Line[I] + L * Side * (Half + Walk)), W(Line[I + 1] + L * Side * (Half + Walk)), FColor(150, 150, 150), false, -1.0f,
						SDPG_Foreground, 2.0f);
				}
			}
		}
	}
}

void URoadSubsystem::DrawToolContents(float Scale)
{
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim())
	{
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Roads& Roads = Core.roads();
	{
		const auto Label = [&Core](const colony::RoadSurfaceInfo& Info) { return FString(UTF8_TO_TCHAR(Core.defs().get(Info.def).label().c_str())); };
		const auto Name = [&Core](const colony::RoadSurfaceInfo& Info) { return FString(UTF8_TO_TCHAR(Core.defs().get(Info.def).defName().c_str())); };
		switch (Mode)
		{
			case ERoadToolMode::Draw:
			{
				const colony::RoadKindInfo* Info = Roads.kindInfo(Roads.kindByName(TCHAR_TO_UTF8(*Kind)));
				const FString Head = FString::Printf(TEXT("%s: click points along the way, right click to finish"), *Kind);
				ImGui::TextUnformatted(TCHAR_TO_UTF8(*Head));
				if (Info && !Info->footpath)
				{
					ImGui::TextUnformatted("Surface:");
					ImGui::PushID("RoadSurface");
					const FString Default = UTF8_TO_TCHAR(Core.defs().get(Roads.defaultSurface(Info->def)).defName().c_str());
					for (const colony::RoadSurfaceInfo& S : Roads.surfaces())
					{
						if (S.pavement)
						{
							continue;
						}
						ImGui::SameLine();
						const bool bOn = Surface.IsEmpty() ? Name(S) == Default : Surface == Name(S);
						if (ColonyHud::Button(*Label(S), bOn, ImVec2(0.0f, 0.0f)))
						{
							Surface = Name(S);
						}
					}
					ImGui::PopID();
				}
				if (Info && Info->pavement > 0.0f)
				{
					ImGui::TextUnformatted(Info->footpath ? "Path:" : "Pavements:");
					ImGui::PushID("RoadPavement");
					// A track has no pavement unless one is picked: its default is none, not a def to look up (the crash of 2026-12-25).
					const colony::DefId DefaultPavement = Info->footpath ? Roads.defaultSurface(Info->def) : Roads.defaultPavement(Info->def);
					const FString Default = DefaultPavement.valid() ? FString(UTF8_TO_TCHAR(Core.defs().get(DefaultPavement).defName().c_str())) : FString();
					for (const colony::RoadSurfaceInfo& S : Roads.surfaces())
					{
						if (!S.pavement)
						{
							continue;
						}
						ImGui::SameLine();
						FString& Pick = Info->footpath ? Surface : Pavement;
						const bool bOn = !bNoPavement && (Pick.IsEmpty() ? Name(S) == Default : Pick == Name(S));
						if (ColonyHud::Button(*Label(S), bOn, ImVec2(0.0f, 0.0f)))
						{
							Pick = Name(S);
							bNoPavement = false;
						}
					}
					if (!Info->footpath)
					{
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("None"), bNoPavement || (Pavement.IsEmpty() && Default.IsEmpty()), ImVec2(0.0f, 0.0f)))
						{
							bNoPavement = true;
						}
					}
					ImGui::PopID();
				}
				break;
			}
			case ERoadToolMode::Crossing: ImGui::TextUnformatted("Click on a road: a zebra crossing there"); break;
			case ERoadToolMode::Repair: ImGui::TextUnformatted("Click on a road: its craters and cracks are dug up and laid again"); break;
			case ERoadToolMode::Remove: ImGui::TextUnformatted("Click on a road: it is taken away"); break;
		}
		(void)Scale;
	}
	++ToolFrames;
}

void URoadSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("road");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || !GetWorld())
	{
		if (DrawActor)
		{
			Teardown();
		}
		return;
	}
	if (IsToolActive())
	{
		DrawPreview();
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->WasInputKeyJustPressed(EKeys::Enter))
		{
			Finish();
		}
	}
	else if (Points.Num() > 0)
	{
		Points.Reset();
	}
	if (GRoadsEnable.GetValueOnGameThread() == 0)
	{
		if (DrawActor)
		{
			Teardown();
		}
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	if (BuiltSim != &Core || BuiltGeneration != Sim->GetSimGeneration())
	{
		Teardown();
		BuiltSim = &Core;
		BuiltGeneration = Sim->GetSimGeneration();
	}
	const colony::Roads& Roads = Core.roads();
	const uint64 Now = Roads.changes() * 1000003ULL + Roads.builtChanges() * 7919ULL + Roads.damageChanges() * 31ULL +
		static_cast<uint64>(GRoadsProps.GetValueOnGameThread());
	if (!Roads.any() && Meshes.IsEmpty())
	{
		Signature = Now;
		return;
	}
	if (Now != Signature)
	{
		Signature = Now;
		Rebuild();
	}
	if (DrawActor && Sim->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor->SetActorLocation(BuiltOrigin);
	}
}
