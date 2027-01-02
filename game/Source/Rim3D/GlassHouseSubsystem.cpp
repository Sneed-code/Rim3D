#include "GlassHouseSubsystem.h"

#include "JoinedPictures.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "FrameCost.h"
#include "LevelsSubsystem.h"
#include "LooseSubsystem.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "TerrainSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Events.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	TAutoConsoleVariable<int32> GGlassHousesEnable(
		TEXT("GlassHouses.Enable"), 1, TEXT("1 draws glass house walls, roofs and hoses; 0 draws none."), ECVF_Default);
	TAutoConsoleVariable<int32> GGlassHousesShards(
		TEXT("GlassHouses.Shards"), 1, TEXT("1 throws glass shards with physics when a glass house pane breaks; 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GGlassHousesShardCap(
		TEXT("GlassHouses.ShardCap"), 220, TEXT("Most glass shards lying about at once; the oldest go first."), ECVF_Default);

	const TCHAR* const GhGlassPath = TEXT("/Game/Rim3D/Generated/Buildings/M_WindowGlass.M_WindowGlass");
	const TCHAR* const GhGhostPath = TEXT("/Game/Rim3D/Generated/Buildings/M_BuildingGhost.M_BuildingGhost");
	const TCHAR* const GhCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");

	// sRGB: powder-coated steel frame, the kick panel, the hose, glass when the glass material is missing.
	const FColor GhSteel(58, 62, 66);
	const FColor GhPanel(84, 90, 94);
	const FColor GhHose(46, 78, 48);
	const FColor GhGlassFallback(190, 220, 222);

	// Sizes in metres: sneed's concept (docs/design/glass-houses.md "Look"): thin 5 cm frames, 3 cm glass.
	constexpr double GhPost = 0.05;
	constexpr double GhRail = 0.05;
	constexpr double GhGlass = 0.03;
	constexpr double GhPanelDepth = 0.08;
	constexpr double GhStoreyM = colony::Map::kLevelHeightM;
	constexpr double GhRibW = 0.05;
	constexpr double GhRibH = 0.07;
	constexpr double GhRoofStep = 0.5;   // the roof's grid, metres
	constexpr double GhHoseR = 0.025;

	struct FGhMesh
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colors;
		TArray<int32> Triangles;
		FColor Color = FColor::White;

		void Tri(const FVector& A, FVector B, FVector C, const FVector& Facing)
		{
			FVector Normal = FVector::CrossProduct(C - A, B - A);
			if (Normal.IsNearlyZero(1.0e-6))
			{
				return;
			}
			if (FVector::DotProduct(Normal, Facing) < 0.0)
			{
				Swap(B, C);
				Normal = -Normal;
			}
			Normal.Normalize();
			// A planar mapping by world position: 1 m per repeat, picked by the facing.
			const auto Uv = [&Normal](const FVector& P)
			{
				const double S = 0.01;
				if (FMath::Abs(Normal.Z) > 0.7)
				{
					return FVector2D(P.X * S, P.Y * S);
				}
				return FMath::Abs(Normal.X) > FMath::Abs(Normal.Y) ? FVector2D(P.Y * S, -P.Z * S) : FVector2D(P.X * S, -P.Z * S);
			};
			const FColor Linear = FLinearColor::FromSRGBColor(Color).ToFColor(false);
			const int32 First = Positions.Num();
			Positions.Append({A, B, C});
			Normals.Append({Normal, Normal, Normal});
			UVs.Append({Uv(A), Uv(B), Uv(C)});
			Colors.Append({Linear, Linear, Linear});
			Triangles.Append({First, First + 1, First + 2});
		}

		void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing)
		{
			Tri(A, B, C, Facing);
			Tri(A, C, D, Facing);
		}

		/** A quad seen from both sides (thin glass). */
		void Sheet(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing)
		{
			Quad(A, B, C, D, Facing);
			Quad(A, B, C, D, -Facing);
		}

		/** An upright slab over the line A to B (cm, A.Z and B.Z ignored), `Width` thick, from Z0 to Z1. */
		void Slab(const FVector& A, const FVector& B, double Width, double Z0, double Z1)
		{
			FVector Along = FVector(B.X - A.X, B.Y - A.Y, 0.0);
			if (Along.IsNearlyZero() || Z1 <= Z0)
			{
				return;
			}
			Along.Normalize();
			const FVector Side = FVector(-Along.Y, Along.X, 0.0) * (Width * 0.5);
			const FVector A0(A.X, A.Y, Z0);
			const FVector B0(B.X, B.Y, Z0);
			const FVector Up(0.0, 0.0, Z1 - Z0);
			const FVector SideN = Side.GetSafeNormal();
			Quad(A0 - Side, B0 - Side, B0 - Side + Up, A0 - Side + Up, -SideN);
			Quad(A0 + Side, B0 + Side, B0 + Side + Up, A0 + Side + Up, SideN);
			Quad(A0 - Side + Up, B0 - Side + Up, B0 + Side + Up, A0 + Side + Up, FVector::UpVector);
			Quad(A0 - Side, B0 - Side, B0 + Side, A0 + Side, -FVector::UpVector);
			Quad(A0 - Side, A0 + Side, A0 + Side + Up, A0 - Side + Up, -Along);
			Quad(B0 - Side, B0 + Side, B0 + Side + Up, B0 - Side + Up, Along);
		}

		/** A beam between two points (cm), `Width` wide and `Height` deep below the line. */
		void Beam(const FVector& From, const FVector& To, double Width, double Height)
		{
			FVector Along = To - From;
			if (Along.IsNearlyZero())
			{
				return;
			}
			Along.Normalize();
			FVector Side = FVector::CrossProduct(Along, FVector::UpVector);
			if (Side.IsNearlyZero())
			{
				Side = FVector(1.0, 0.0, 0.0);
			}
			Side.Normalize();
			FVector Down = FVector::CrossProduct(Side, Along).GetSafeNormal();
			if (Down.Z > 0.0)
			{
				Down = -Down;
			}
			const FVector S = Side * (Width * 0.5);
			const FVector H = Down * Height;
			Quad(From - S, To - S, To - S + H, From - S + H, -Side);
			Quad(From + S, To + S, To + S + H, From + S + H, Side);
			Quad(From - S + H, To - S + H, To + S + H, From + S + H, Down);
			Quad(From - S, To - S, To + S, From + S, -Down);
		}

		/** A round tube through `Points` (cm). */
		void Tube(const TArray<FVector>& Points, double Radius, int32 Sides)
		{
			for (int32 I = 0; I + 1 < Points.Num(); ++I)
			{
				const FVector A = Points[I];
				const FVector B = Points[I + 1];
				const FVector Along = (B - A).GetSafeNormal();
				if (Along.IsNearlyZero())
				{
					continue;
				}
				FVector U = FVector::CrossProduct(Along, FVector::UpVector);
				if (U.IsNearlyZero())
				{
					U = FVector(1.0, 0.0, 0.0);
				}
				U.Normalize();
				const FVector V = FVector::CrossProduct(U, Along).GetSafeNormal();
				for (int32 K = 0; K < Sides; ++K)
				{
					const double T0 = 2.0 * PI * K / Sides;
					const double T1 = 2.0 * PI * (K + 1) / Sides;
					const FVector O0 = (U * FMath::Cos(T0) + V * FMath::Sin(T0)) * Radius;
					const FVector O1 = (U * FMath::Cos(T1) + V * FMath::Sin(T1)) * Radius;
					Quad(A + O0, B + O0, B + O1, A + O1, (O0 + O1).GetSafeNormal());
				}
			}
		}
	};

	double GhRange(const FRandomStream& Rand, double Min, double Max)
	{
		return Min + (Max - Min) * static_cast<double>(Rand.FRand());
	}

	void GhApply(UProceduralMeshComponent* Mesh, int32 Section, const FGhMesh& Data, UMaterialInterface* Material, bool bCollision)
	{
		if (Data.Positions.IsEmpty())
		{
			Mesh->ClearMeshSection(Section);
			return;
		}
		Mesh->CreateMeshSection(Section, Data.Positions, Data.Triangles, Data.Normals, Data.UVs, Data.Colors, TArray<FProcMeshTangent>(), bCollision);
		if (Material)
		{
			Mesh->SetMaterial(Section, Material);
		}
	}

	int64 GhKey(const colony::CellPos& C, int32 Width)
	{
		return (static_cast<int64>(C.y) * Width + C.x) * colony::Map::kAllLevels + C.level;
	}

	/** Whether a glass wall at a cell joins toward a neighbour: another wall, a door, or a glass wall still planned. */
	bool GhJoins(const colony::Sim& Core, const TSet<int64>& GlassCells, const colony::CellPos& N)
	{
		const colony::Map& Map = Core.map();
		if (!Map.inBounds(N))
		{
			return false;
		}
		if (GlassCells.Contains(GhKey(N, Map.width())))
		{
			return true;
		}
		const colony::Entity Other = Map.buildingAt(N);
		if (Other == colony::kNoEntity)
		{
			return false;
		}
		if (Map.isDoor(N))
		{
			return true;
		}
		const colony::Thing* Thing = Core.things().registry().try_get<colony::Thing>(Other);
		return Thing && Core.defs().get(Thing->def).has("visual.link");
	}
}

bool UGlassHouseSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGlassHouseSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGlassHouseSubsystem, STATGROUP_Tickables);
}

void UGlassHouseSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Sim = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UGlassHouseSubsystem::OnSimEvent);
	}
}

void UGlassHouseSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Teardown();
	Super::Deinitialize();
}

void UGlassHouseSubsystem::Teardown()
{
	if (DrawActor)
	{
		JoinedPictures::Leave(DrawActor, BuiltGeneration);  // stays to be seen from a joined tile
	}
	DrawActor = nullptr;
	LevelMeshes.Reset();
	RoofMeshes.Reset();
	RoofLevels.Reset();
	HoseMesh = nullptr;
	Shards.Reset();
	PendingTinkles.Reset();
	PaneAlongX.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	Signature = ~0ULL;
	ShownTop = -2;
	WallsDrawn = 0;
	RoofsDrawn = 0;
}

void UGlassHouseSubsystem::LoadMaterials()
{
	if (FrameMaterial)
	{
		return;
	}
	FrameMaterial = WetnessShared::LoadSolidMaterial();
	GlassMaterial = LoadObject<UMaterialInterface>(nullptr, GhGlassPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, GhGhostPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UMaterialInstanceDynamic* Ghost = UMaterialInstanceDynamic::Create(Parent, this);
		Ghost->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.42f, 0.95f, 0.19f));
		Ghost->SetScalarParameterValue(TEXT("Opacity"), 0.19f);
		GhostMaterial = Ghost;
	}
	// Codex Astra's shards (tools/glasshouse/GH_Break.md), imported like any Codex building; thin boxes until then.
	for (int32 I = 1; I <= 12; ++I)
	{
		const FString Name = FString::Printf(TEXT("GH_Shard_%02d"), I);
		const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			ShardMeshes.Add(Mesh);
		}
	}
	bShardMeshesAstra = !ShardMeshes.IsEmpty();
	if (!bShardMeshesAstra)
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, GhCubePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			ShardMeshes.Add(Cube);
		}
	}
}

void UGlassHouseSubsystem::EnsureActor()
{
	if (DrawActor || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BuiltOrigin = Bridge.IsValid() ? Bridge->GetWorldOrigin() : FVector::ZeroVector;
	DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("GlassHousesRoot"));
	DrawActor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	DrawActor->SetActorLabel(TEXT("GlassHouses"));
#endif
}

UProceduralMeshComponent* UGlassHouseSubsystem::NewMesh(bool bCollision)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(DrawActor);
	Mesh->bUseAsyncCooking = true;
	Mesh->bUseComplexAsSimpleCollision = true;
	Mesh->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetupAttachment(DrawActor->GetRootComponent());
	Mesh->RegisterComponent();
	return Mesh;
}

uint64 UGlassHouseSubsystem::WallSignature() const
{
	// What a rebuild depends on beyond the counters: each glass wall's stage, how far it is built and its pane.
	const USimSubsystem* Sim = Bridge.Get();
	const colony::GlassHouses& Houses = Sim->GetSim()->glassHouses();
	uint64 H = 1469598103934665603ULL;
	for (const colony::ThingView& View : Sim->GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Building || !(Houses.isGlazed(View.def) || Houses.isIrrigator(View.def)))
		{
			continue;
		}
		H = (H ^ static_cast<uint64>(entt::to_integral(View.id))) * 1099511628211ULL;
		H = (H ^ (static_cast<uint64>(View.stage) * 64 + static_cast<uint64>(View.window) * 8 +
			static_cast<uint64>(FMath::FloorToInt32(View.buildProgress * 20.0f)))) * 1099511628211ULL;
		H = (H ^ static_cast<uint64>(FMath::RoundToInt32(View.x * 4.0f) * 4099 + FMath::RoundToInt32(View.y * 4.0f))) * 1099511628211ULL;
	}
	return H;
}

void UGlassHouseSubsystem::Rebuild()
{
	USimSubsystem* Sim = Bridge.Get();
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Map& Map = Core.map();
	const colony::GlassHouses& Houses = Core.glassHouses();
	const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
	++Rebuilds;
	LoadMaterials();
	EnsureActor();
	PaneAlongX.Reset();

	// Every glass wall, finished or not, so planned walls join each other too.
	TSet<int64> GlassCells;
	TArray<const colony::ThingView*> Walls;
	TArray<const colony::ThingView*> Irrigators;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Building)
		{
			continue;
		}
		if (Houses.isGlazed(View.def))
		{
			Walls.Add(&View);
			GlassCells.Add(GhKey(colony::CellPos{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level}, Map.width()));
		}
		else if (Houses.isIrrigator(View.def) && View.stage == colony::ConstructionStage::Built)
		{
			Irrigators.Add(&View);
		}
	}

	// ---- Walls ----
	FGhMesh Frame[colony::Map::kAllLevels];
	FGhMesh Glass[colony::Map::kAllLevels];
	FGhMesh Ghost[colony::Map::kAllLevels];
	for (int32 L = 0; L < colony::Map::kAllLevels; ++L)
	{
		Glass[L].Color = GhGlassFallback;
		Ghost[L].Color = FColor(80, 140, 255);
	}
	WallsDrawn = 0;
	for (const colony::ThingView* View : Walls)
	{
		const int32 L = FMath::Clamp(View->level, 0, colony::Map::kAllLevels - 1);
		const colony::CellPos Cell{FMath::FloorToInt32(View->x), FMath::FloorToInt32(View->y), L};
		const FVector Centre((Cell.x + 0.5) * 100.0, (Cell.y + 0.5) * 100.0, 0.0);
		const double Z0 = View->z * 100.0;
		const double Z1 = Z0 + GhStoreyM * 100.0;
		const double Sill = Houses.sillDm(View->def, L) * 10.0;  // dm to cm
		// The half-cell runs from the middle toward each wall it joins (a lone wall runs across the cell along x).
		static const int32 Dx[4] = {1, -1, 0, 0};
		static const int32 Dy[4] = {0, 0, 1, -1};
		TArray<FVector, TInlineAllocator<4>> Ends;
		bool bAlongX = false;
		bool bAlongY = false;
		for (int32 D = 0; D < 4; ++D)
		{
			if (GhJoins(Core, GlassCells, colony::CellPos{Cell.x + Dx[D], Cell.y + Dy[D], L}))
			{
				Ends.Add(Centre + FVector(Dx[D] * 50.0, Dy[D] * 50.0, 0.0));
				(Dx[D] != 0 ? bAlongX : bAlongY) = true;
			}
		}
		if (Ends.IsEmpty())
		{
			Ends.Add(Centre + FVector(50.0, 0.0, 0.0));
			Ends.Add(Centre + FVector(-50.0, 0.0, 0.0));
			bAlongX = true;
		}
		PaneAlongX.Add(GhKey(Cell, Map.width()), bAlongX || !bAlongY);
		++WallsDrawn;

		if (View->stage == colony::ConstructionStage::Blueprint)
		{
			for (const FVector& End : Ends)
			{
				Ghost[L].Slab(Centre, End, GhPanelDepth * 100.0, Z0, Z1);
			}
			continue;
		}
		// Construction stages (docs/design/glass-houses.md "Building it"): the frame goes up over the first frameShare of the
		// work, then the panes go in from the bottom.
		float FrameT = 1.0f;
		float GlassT = 1.0f;
		if (View->stage == colony::ConstructionStage::Frame)
		{
			const float Share = FMath::Clamp(Houses.phases(View->def).frameShare, 0.05f, 1.0f);
			FrameT = FMath::Clamp(View->buildProgress / Share, 0.0f, 1.0f);
			GlassT = Share < 1.0f ? FMath::Clamp((View->buildProgress - Share) / (1.0f - Share), 0.0f, 1.0f) : 0.0f;
		}
		FGhMesh& F = Frame[L];
		const double Rail = GhRail * 100.0;
		const double PostTop = Z0 + (Z1 - Z0) * FMath::Clamp(FrameT * 1.4f, 0.0f, 1.0f);
		// The post in the middle of the cell, and the sole plate on the ground.
		F.Color = GhSteel;
		{
			const FVector Half = (Ends[0] - Centre).GetSafeNormal() * (GhPost * 50.0);
			F.Slab(Centre - Half, Centre + Half, GhPost * 100.0, Z0, PostTop);
		}
		for (const FVector& End : Ends)
		{
			F.Color = GhSteel;
			F.Slab(Centre, End, GhPanelDepth * 100.0, Z0, Z0 + 4.0);
			if (FrameT >= 0.5f && Sill > 0.0)
			{
				// The kick panel up to the sill, with its sill rail.
				F.Color = GhPanel;
				F.Slab(Centre, End, GhPanelDepth * 100.0 * 0.8, Z0 + 4.0, Z0 + Sill);
				F.Color = GhSteel;
				F.Slab(Centre, End, GhPanelDepth * 100.0, Z0 + Sill, Z0 + Sill + Rail);
			}
			if (FrameT >= 1.0f)
			{
				// The top rail, and a transom at door height on the ground storey.
				F.Slab(Centre, End, GhPanelDepth * 100.0, Z1 - Rail, Z1);
				if (L == 0)
				{
					F.Slab(Centre, End, GhPost * 100.0, Z0 + 240.0, Z0 + 240.0 + Rail * 0.8);
				}
			}
			// The glass: 3 cm, from the sill rail to the top rail; up to the glazing done while it is being built.
			const double G0 = Z0 + FMath::Max(Sill + Rail, 4.0);
			const double G1 = Z1 - Rail;
			if (GlassT <= 0.0f || G1 <= G0)
			{
				continue;
			}
			const FVector Dir = (End - Centre).GetSafeNormal();
			const FVector A = Centre + Dir * (GhPost * 50.0);
			const FVector B = End;
			if (View->window == colony::WindowState::Broken)
			{
				// Toothed shards still in the frame: along the bottom and top rails, and up the post.
				FRandomStream Teeth(static_cast<int32>(entt::to_integral(View->id)) * 31 + static_cast<int32>(Dir.X * 3.0 + Dir.Y * 7.0));
				const int32 N = 4;
				for (int32 K = 0; K < N; ++K)
				{
					const double T0 = static_cast<double>(K) / N;
					const double T1 = static_cast<double>(K + 1) / N;
					const FVector P0 = FMath::Lerp(A, B, T0);
					const FVector P1 = FMath::Lerp(A, B, T1);
					const FVector PM = FMath::Lerp(A, B, (T0 + T1) * 0.5 + GhRange(Teeth, -0.1, 0.1));
					const double Up = GhRange(Teeth, 6.0, 28.0);
					const double Down = GhRange(Teeth, 4.0, 18.0);
					const FVector N0 = FVector(-Dir.Y, Dir.X, 0.0);
					Glass[L].Sheet(FVector(P0.X, P0.Y, G0), FVector(P1.X, P1.Y, G0), FVector(PM.X, PM.Y, G0 + Up), FVector(PM.X, PM.Y, G0 + Up), N0);
					Glass[L].Sheet(FVector(P0.X, P0.Y, G1), FVector(P1.X, P1.Y, G1), FVector(PM.X, PM.Y, G1 - Down), FVector(PM.X, PM.Y, G1 - Down), N0);
				}
				const double Side = GhRange(Teeth, 8.0, 20.0);
				const FVector In = A + Dir * Side;
				const FVector N0 = FVector(-Dir.Y, Dir.X, 0.0);
				Glass[L].Sheet(FVector(A.X, A.Y, G0), FVector(A.X, A.Y, G1), FVector(In.X, In.Y, (G0 + G1) * 0.5), FVector(In.X, In.Y, (G0 + G1) * 0.5), N0);
				continue;
			}
			const double Top = G0 + (G1 - G0) * GlassT;
			Glass[L].Slab(A, B, GhGlass * 100.0, G0, Top);
		}
	}
	while (LevelMeshes.Num() < colony::Map::kAllLevels)
	{
		LevelMeshes.Add(NewMesh(true));
	}
	for (int32 L = 0; L < colony::Map::kAllLevels; ++L)
	{
		GhApply(LevelMeshes[L], 0, Frame[L], FrameMaterial, true);
		GhApply(LevelMeshes[L], 1, Glass[L], GlassMaterial ? GlassMaterial.Get() : FrameMaterial.Get(), true);
		GhApply(LevelMeshes[L], 2, Ghost[L], GhostMaterial ? GhostMaterial.Get() : FrameMaterial.Get(), false);
	}

	// ---- Roofs ----
	int32 Used = 0;
	RoofsDrawn = 0;
	for (const colony::GlassHouse& House : Houses.houses())
	{
		if (House.riseM <= 0.0f && House.style != colony::GlassRoofStyle::Gable)
		{
			continue;
		}
		const colony::CellRect& R = House.bounds;
		const double X0 = R.minX - 0.5;
		const double Y0 = R.minY - 0.5;
		const int32 NX = FMath::Max(1, FMath::RoundToInt32((R.sizeX + 1) / GhRoofStep));
		const int32 NY = FMath::Max(1, FMath::RoundToInt32((R.sizeY + 1) / GhRoofStep));
		const double Ground = Map.heightAt(static_cast<float>(House.anchor.x) + 0.5f, static_cast<float>(House.anchor.y) + 0.5f, colony::Map::footLevel(House.anchor.level));
		const double ZTop = (Ground + House.storeys * GhStoreyM) * 100.0;
		const auto P = [&](int32 I, int32 J, double Lift)
		{
			const double X = X0 + I * GhRoofStep;
			const double Y = Y0 + J * GhRoofStep;
			const double Rise = Houses.roofRiseAt(House, static_cast<float>(X), static_cast<float>(Y));
			return FVector(X * 100.0, Y * 100.0, ZTop + Rise * 100.0 + Lift);
		};
		FGhMesh RoofGlass;
		FGhMesh Ribs;
		RoofGlass.Color = GhGlassFallback;
		Ribs.Color = GhSteel;
		const bool bGlazed = House.openRoof == 0;
		if (bGlazed)
		{
			for (int32 J = 0; J < NY; ++J)
			{
				for (int32 I = 0; I < NX; ++I)
				{
					RoofGlass.Sheet(P(I, J, 2.0), P(I + 1, J, 2.0), P(I + 1, J + 1, 2.0), P(I, J + 1, 2.0), FVector::UpVector);
				}
			}
		}
		// Ribs every metre across the ridge (both ways on a dome), the ridge beam, and the eaves.
		const bool bDome = House.style == colony::GlassRoofStyle::Dome;
		const int32 Every = FMath::Max(1, FMath::RoundToInt32(1.0 / GhRoofStep));
		if (House.ridgeAlongX || bDome)
		{
			for (int32 I = 0; I <= NX; I += Every)
			{
				for (int32 J = 0; J < NY; ++J)
				{
					Ribs.Beam(P(I, J, 0.0), P(I, J + 1, 0.0), GhRibW * 100.0, GhRibH * 100.0);
				}
			}
		}
		if (!House.ridgeAlongX || bDome)
		{
			for (int32 J = 0; J <= NY; J += Every)
			{
				for (int32 I = 0; I < NX; ++I)
				{
					Ribs.Beam(P(I, J, 0.0), P(I + 1, J, 0.0), GhRibW * 100.0, GhRibH * 100.0);
				}
			}
		}
		if (!bDome)
		{
			// The ridge: the middle grid line along the ridge.
			if (House.ridgeAlongX)
			{
				for (int32 I = 0; I < NX; ++I)
				{
					Ribs.Beam(P(I, NY / 2, 0.0), P(I + 1, NY / 2, 0.0), GhRibW * 160.0, GhRibH * 140.0);
				}
			}
			else
			{
				for (int32 J = 0; J < NY; ++J)
				{
					Ribs.Beam(P(NX / 2, J, 0.0), P(NX / 2, J + 1, 0.0), GhRibW * 160.0, GhRibH * 140.0);
				}
			}
		}
		// The roof's ends: glass from the wall tops up to the roof's edge, with a verge rail along it (gable and arch ends).
		const auto EndFill = [&](const FVector& A, const FVector& B, const FVector& Out)
		{
			if (A.Z - ZTop < 1.0 && B.Z - ZTop < 1.0)
			{
				return;
			}
			if (bGlazed)
			{
				RoofGlass.Sheet(FVector(A.X, A.Y, ZTop), FVector(B.X, B.Y, ZTop), B, A, Out);
			}
			Ribs.Beam(A, B, GhRibW * 100.0, GhRibH * 100.0);
		};
		for (int32 I = 0; I < NX; ++I)
		{
			EndFill(P(I, 0, 0.0), P(I + 1, 0, 0.0), FVector(0.0, -1.0, 0.0));
			EndFill(P(I, NY, 0.0), P(I + 1, NY, 0.0), FVector(0.0, 1.0, 0.0));
		}
		for (int32 J = 0; J < NY; ++J)
		{
			EndFill(P(0, J, 0.0), P(0, J + 1, 0.0), FVector(-1.0, 0.0, 0.0));
			EndFill(P(NX, J, 0.0), P(NX, J + 1, 0.0), FVector(1.0, 0.0, 0.0));
		}
		// Uprights in the gable ends every metre, wall top to roof.
		const auto EndPosts = [&](bool bAlongX, int32 Fixed)
		{
			const int32 Count = bAlongX ? NX : NY;
			for (int32 K = Every; K < Count; K += Every)
			{
				const FVector Top = bAlongX ? P(K, Fixed, 0.0) : P(Fixed, K, 0.0);
				if (Top.Z - ZTop > 10.0)
				{
					Ribs.Beam(FVector(Top.X, Top.Y, ZTop), Top, GhRibW * 100.0, GhRibW * 100.0);
				}
			}
		};
		EndPosts(true, 0);
		EndPosts(true, NY);
		EndPosts(false, 0);
		EndPosts(false, NX);

		UProceduralMeshComponent* Mesh = Used < RoofMeshes.Num() ? RoofMeshes[Used].Get() : nullptr;
		if (!Mesh)
		{
			Mesh = NewMesh(false);
			RoofMeshes.Add(Mesh);
			RoofLevels.Add(0);
		}
		GhApply(Mesh, 0, Ribs, FrameMaterial, false);
		GhApply(Mesh, 1, RoofGlass, GlassMaterial ? GlassMaterial.Get() : FrameMaterial.Get(), false);
		RoofLevels[Used] = House.anchor.level == colony::Map::kSkyLevel ? colony::Map::kSkyLevel : FMath::Clamp(House.storeys - 1, 0, colony::Map::kLevels - 1);
		++Used;
		++RoofsDrawn;
	}
	for (int32 I = RoofMeshes.Num() - 1; I >= Used; --I)
	{
		if (RoofMeshes[I])
		{
			RoofMeshes[I]->DestroyComponent();
		}
		RoofMeshes.RemoveAt(I);
		RoofLevels.RemoveAt(I);
	}

	// ---- Hoses: each running irrigation unit to the wall it feeds ----
	FGhMesh Hoses;
	Hoses.Color = GhHose;
	for (const colony::GlassHouse& House : Houses.houses())
	{
		if (House.irrigator == colony::kNoEntity)
		{
			continue;
		}
		const colony::ThingView* Unit = Snapshot.find(House.irrigator);
		if (!Unit)
		{
			continue;
		}
		const double WallX = House.hoseWall.x + 0.5;
		const double WallY = House.hoseWall.y + 0.5;
		FVector2D Toward(WallX - Unit->x, WallY - Unit->y);
		const double Dist = Toward.Size();
		if (Dist < 0.5)
		{
			continue;
		}
		Toward /= Dist;
		// From the pump's outlet, down to the ground, along it with a lazy bend, and up into the wall's kick panel.
		const FVector Start((Unit->x + Toward.X * 0.6) * 100.0, (Unit->y + Toward.Y * 0.6) * 100.0, (Unit->z + 0.3) * 100.0);
		const double WallGround = Map.heightAt(static_cast<float>(WallX), static_cast<float>(WallY), 0);
		const FVector End((WallX - Toward.X * 0.12) * 100.0, (WallY - Toward.Y * 0.12) * 100.0, (WallGround + 0.35) * 100.0);
		const FVector2D Bend(-Toward.Y, Toward.X);
		TArray<FVector> Points;
		const int32 Steps = FMath::Clamp(FMath::RoundToInt32(Dist * 4.0), 6, 64);
		for (int32 K = 0; K <= Steps; ++K)
		{
			const double T = static_cast<double>(K) / Steps;
			const double X = FMath::Lerp(Start.X, End.X, T) + Bend.X * FMath::Sin(T * PI) * FMath::Min(Dist * 0.12, 0.8) * 100.0;
			const double Y = FMath::Lerp(Start.Y, End.Y, T) + Bend.Y * FMath::Sin(T * PI) * FMath::Min(Dist * 0.12, 0.8) * 100.0;
			const double G = Map.heightAt(static_cast<float>(FMath::Clamp(X / 100.0, 0.0, Map.width() - 0.001)),
				static_cast<float>(FMath::Clamp(Y / 100.0, 0.0, Map.height() - 0.001)), 0) * 100.0 + GhHoseR * 100.0 + 0.5;
			// Lifted only near its ends: off the pump and into the wall.
			const double Lift = FMath::Max(0.0, 1.0 - T * 6.0) * (Start.Z - G) + FMath::Max(0.0, 1.0 - (1.0 - T) * 6.0) * (End.Z - G);
			Points.Add(FVector(X, Y, G + FMath::Max(0.0, Lift)));
		}
		Hoses.Tube(Points, GhHoseR * 100.0, 8);
	}
	(void)Irrigators;
	if (!HoseMesh)
	{
		HoseMesh = NewMesh(false);
	}
	GhApply(HoseMesh, 0, Hoses, FrameMaterial, false);
	ApplyVisibility(true);
}

void UGlassHouseSubsystem::ApplyVisibility(bool bForce)
{
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	bool bRoofs = true;
	if (const UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>(); Terrain && Terrain->IsBuilt())
	{
		bRoofs = Terrain->AreRoofsShown();
	}
	else if (const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>(); Overseer && Overseer->IsOverseerCamera())
	{
		bRoofs = Overseer->AreRoofsShown();
	}
	const int32 Key = Top * 2 + (bRoofs ? 1 : 0);
	if (!bForce && Key == ShownTop)
	{
		return;
	}
	ShownTop = Key;
	for (int32 L = 0; L < LevelMeshes.Num(); ++L)
	{
		if (LevelMeshes[L])
		{
			LevelMeshes[L]->SetVisibility(ULevelsSubsystem::IsLevelUnderCut(L, Top));
		}
	}
	for (int32 I = 0; I < RoofMeshes.Num(); ++I)
	{
		if (RoofMeshes[I])
		{
			RoofMeshes[I]->SetVisibility(bRoofs && ULevelsSubsystem::IsLevelUnderCut(RoofLevels[I], Top));
		}
	}
}

void UGlassHouseSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (GetClass() != StaticClass())
	{
		return;  // the one that draws the next tile ahead (JoinedAhead.h) breaks no windows
	}
	if (Event.type != colony::EventType::WindowBroken || GGlassHousesShards.GetValueOnGameThread() == 0 ||
		GGlassHousesEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim())
	{
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Thing* Wall = Core.things().registry().valid(Event.thing) ? Core.things().registry().try_get<colony::Thing>(Event.thing) : nullptr;
	if (!Wall || !Core.glassHouses().isGlazed(Wall->def))
	{
		return;  // a plain window: not ours
	}
	SpawnShards(Event);
}

void UGlassHouseSubsystem::SpawnShards(const colony::Event& Event)
{
	USimSubsystem* Sim = Bridge.Get();
	LoadMaterials();
	EnsureActor();
	if (!DrawActor || ShardMeshes.IsEmpty())
	{
		return;
	}
	const colony::Map& Map = Sim->GetSim()->map();
	const FVector Origin = Sim->GetWorldOrigin();
	const colony::ThingView* WallView = Sim->GetCurrentSnapshot().find(Event.thing);
	const int32 Level = WallView ? WallView->level : 0;
	const colony::CellPos Cell{FMath::FloorToInt32(Event.x), FMath::FloorToInt32(Event.y), Level};
	const bool* AlongX = PaneAlongX.Find(GhKey(Cell, Map.width()));
	const FVector Along = (AlongX == nullptr || *AlongX) ? FVector(1.0, 0.0, 0.0) : FVector(0.0, 1.0, 0.0);
	FVector Normal(-Along.Y, Along.X, 0.0);
	// Away from whoever broke it.
	FRandomStream Rand(static_cast<int32>(entt::to_integral(Event.thing)) * 7919 + FMath::RoundToInt32(Event.x * 37.0f + Event.y * 91.0f));
	if (const colony::ThingView* By = Event.target != colony::kNoEntity ? Sim->GetCurrentSnapshot().find(Event.target) : nullptr)
	{
		const FVector Push(Event.x - By->x, Event.y - By->y, 0.0);
		if (FVector::DotProduct(Push, Normal) < 0.0)
		{
			Normal = -Normal;
		}
	}
	else if (Rand.FRand() < 0.5f)
	{
		Normal = -Normal;
	}
	const FVector CellCentre((Cell.x + 0.5) * 100.0, (Cell.y + 0.5) * 100.0, 0.0);
	const double Base = (WallView ? WallView->z : Map.heightAt(Cell.x + 0.5f, Cell.y + 0.5f, Level)) * 100.0;
	const double HitZ = FMath::Clamp(static_cast<double>(Event.z) * 100.0, Base + 70.0, Base + 280.0);
	const int32 Count = 22;
	for (int32 K = 0; K < Count; ++K)
	{
		// Big pieces fall near the pane; small ones fly from where it was hit.
		const bool bBig = K < 5;
		const double Spread = bBig ? 45.0 : 25.0;
		const FVector Local = CellCentre + Along * GhRange(Rand, -Spread, Spread) +
			FVector(0.0, 0.0, bBig ? GhRange(Rand, Base + 70.0, Base + 270.0) : HitZ + GhRange(Rand, -30.0, 30.0));
		const FVector At = Origin + Local + Normal * GhRange(Rand, 2.0, 6.0);
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(DrawActor);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetStaticMesh(ShardMeshes[Rand.RandRange(0, ShardMeshes.Num() - 1)]);
		FVector Scale = FVector::OneVector;
		if (!bShardMeshesAstra)
		{
			// The cube is 1 m: thin plates of 3 cm glass.
			Scale = bBig ? FVector(GhRange(Rand, 0.18, 0.4), GhGlass, GhRange(Rand, 0.2, 0.5))
						 : FVector(GhRange(Rand, 0.03, 0.12), GhGlass, GhRange(Rand, 0.03, 0.14));
			Piece->SetMaterial(0, GlassMaterial ? GlassMaterial.Get() : FrameMaterial.Get());
		}
		else
		{
			// Astra's fractured pieces keep their shape; the see-through window glass replaces their opaque surface.
			Scale = FVector(bBig ? GhRange(Rand, 1.4, 2.4) : GhRange(Rand, 0.5, 1.1));
			if (GlassMaterial)
			{
				for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
				{
					Piece->SetMaterial(Slot, GlassMaterial);
				}
			}
		}
		const FRotator Facing = Along.Rotation() + FRotator(GhRange(Rand, -25.0, 25.0), 0.0, GhRange(Rand, -180.0, 180.0));
		Piece->SetWorldLocationAndRotation(At, Facing);
		Piece->SetWorldScale3D(Scale);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCastShadow(bBig);
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetMassOverrideInKg(NAME_None, FMath::Max(0.05f, static_cast<float>(Scale.X * Scale.Z * GhGlass * 2500.0)), true);
		const double Speed = bBig ? GhRange(Rand, 40.0, 160.0) : GhRange(Rand, 150.0, 520.0);
		const FVector Velocity = Normal * Speed + Along * GhRange(Rand, -120.0, 120.0) + FVector(0.0, 0.0, GhRange(Rand, -40.0, 150.0));
		Piece->SetPhysicsLinearVelocity(Velocity);
		Piece->SetPhysicsAngularVelocityInDegrees(FVector(GhRange(Rand, -720.0, 720.0), GhRange(Rand, -720.0, 720.0), GhRange(Rand, -360.0, 360.0)));
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			Loose->TakePart(Piece, colony::loose::Kind::Glass);
		}
		FShard Shard;
		Shard.Mesh = Piece;
		Shard.Life = static_cast<float>(GhRange(Rand, 18.0, 30.0));
		Shard.Scale = Scale;
		Shards.Add(Shard);
	}
	PendingTinkles.Add(TPair<float, FVector>(0.55f, Origin + CellCentre + Normal * 60.0 + FVector(0.0, 0.0, Base)));
	// The oldest go first past the cap.
	const int32 Cap = FMath::Max(0, GGlassHousesShardCap.GetValueOnGameThread());
	while (Shards.Num() > Cap)
	{
		if (UStaticMeshComponent* Old = Shards[0].Mesh.Get())
		{
			Old->DestroyComponent();
		}
		Shards.RemoveAt(0);
	}
}

void UGlassHouseSubsystem::TickShards(float DeltaTime)
{
	for (int32 I = Shards.Num() - 1; I >= 0; --I)
	{
		FShard& Shard = Shards[I];
		UStaticMeshComponent* Mesh = Shard.Mesh.Get();
		Shard.Age += DeltaTime;
		if (!Mesh || Shard.Age >= Shard.Life)
		{
			if (Mesh)
			{
				Mesh->DestroyComponent();
			}
			Shards.RemoveAt(I);
			continue;
		}
		// Settled pieces stop simulating; the last 3 s they shrink away.
		if (Shard.Age > 6.0f && Mesh->IsSimulatingPhysics() && Mesh->GetPhysicsLinearVelocity().SizeSquared() < 4.0)
		{
			Mesh->SetSimulatePhysics(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		const float Left = Shard.Life - Shard.Age;
		if (Left < 3.0f)
		{
			Mesh->SetWorldScale3D(Shard.Scale * FMath::Max(0.05f, Left / 3.0f));
		}
	}
	for (int32 I = PendingTinkles.Num() - 1; I >= 0; --I)
	{
		PendingTinkles[I].Key -= DeltaTime;
		if (PendingTinkles[I].Key <= 0.0f)
		{
			if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>())
			{
				Sound->PlayCue(TEXT("Shards_Small"), PendingTinkles[I].Value);
			}
			PendingTinkles.RemoveAt(I);
		}
	}
}

void UGlassHouseSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("glass house");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GGlassHousesEnable.GetValueOnGameThread() == 0 || !GetWorld())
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
	TickShards(DeltaTime);
	SinceCheck += DeltaTime;
	if (SinceCheck >= 0.2f || Signature == ~0ULL)
	{
		SinceCheck = 0.0f;
		const uint64 Now = Core.glassHouses().changes() * 1000003ULL + Core.map().buildingChanges() * 31ULL + WallSignature();
		if (Now != Signature)
		{
			Signature = Now;
			Rebuild();
		}
	}
	if (DrawActor && Sim->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor->SetActorLocation(BuiltOrigin);
	}
	if (DrawActor)
	{
		ApplyVisibility(false);
	}
}
