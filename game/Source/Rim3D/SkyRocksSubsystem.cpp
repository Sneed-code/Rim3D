#include "SkyRocksSubsystem.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "JoinedPictures.h"
#include "ProceduralMeshComponent.h"

#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyDress.h"
#include "ColonySim/SkyMesh.h"
#include "ColonySim/SkyRocks.h"

#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogSkyRocks, Log, All);

/** The rocks as they were made, for the threads that work their looks out: a copy, so a new game can't take it away. */
struct FSkyRocksShared
{
	colony::SkyRocks Sky;
	colony::SkyDressRules Rules;
	TArray<float> Land;  // the highest thing on the ground of each cell, metres
	int32 Width = 0;
	int32 Height = 0;

	float LandTop(float X, float Y) const
	{
		const int32 CX = FMath::Clamp(FMath::FloorToInt32(X), 0, Width - 1);
		const int32 CY = FMath::Clamp(FMath::FloorToInt32(Y), 0, Height - 1);
		return Land[CY * Width + CX];
	}
};

namespace
{
	TAutoConsoleVariable<int32> GSkyRocksEnable(TEXT("SkyRocks.Enable"), 1, TEXT("Draw the floating rocks (docs/design/sky-rocks.md)."));
	TAutoConsoleVariable<int32> GSkyRocksMist(TEXT("SkyRocks.Mist"), 1, TEXT("Draw the banks of mist round the floating rocks. Read when they are built."));
	TAutoConsoleVariable<float> GSkyRocksCull(TEXT("SkyRocks.CullScale"), 1.0f, TEXT("Multiplies the distances at which the floating rocks' plants disappear. Read when they are built."));

	// As UTerrainDressSubsystem's pieces (M_RockPBR): moss, wet, the rock's colour, how far to pull to it, the water's height.
	constexpr int32 SkyLookFloats = 7;
	// The kit meshes came through the FBX import with their front turned to +Y (TerrainDress.FlipY).
	constexpr double SkyKitFlipY = -1.0;
	constexpr int32 SkyLevels = 3;
	constexpr double SkyLevelNearCm = 16000.0;
	constexpr double SkyLevelFarCm = 45000.0;
	const TCHAR* const SkySkinPath = TEXT("/Game/Rim3D/Generated/Terrain/MI_Terrain.MI_Terrain");

	struct FSkySurface
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UV0, UV1, UV2;
		TArray<FColor> Colors;
		TArray<int32> Triangles;
	};

	// Metres at which a group's plants are gone; 0 never.
	double SkyGoneAtM(int32 Group)
	{
		switch (Group)
		{
			case colony::SkyDressRules::Giant:
			case colony::SkyDressRules::Canopy: return 0.0;
			case colony::SkyDressRules::Mid: return 1400.0;
			case colony::SkyDressRules::Small:
			case colony::SkyDressRules::Drape: return 900.0;
			case colony::SkyDressRules::Floor: return 160.0;
			case colony::SkyDressRules::Ledge: return 420.0;
			case colony::SkyDressRules::Wall: return 480.0;
			case colony::SkyDressRules::Brim: return 700.0;
			default: return 520.0;
		}
	}

	FVector SkyCm(const std::array<float, 3>& P) { return FVector(P[0] * 100.0, P[1] * 100.0, P[2] * 100.0); }
	FVector SkyDir(const std::array<float, 3>& P) { return FVector(P[0], P[1], P[2]); }

	void SkySkin(const FSkyRocksShared& In, int32 Id, float Voxel, FSkySurface& Out)
	{
		const colony::SkyMesh Mesh = colony::skyRockMesh(In.Sky, Id, Voxel);
		const int32 Num = static_cast<int32>(Mesh.position.size());
		Out.Positions.Reserve(Num);
		Out.Normals.Reserve(Num);
		Out.UV0.Reserve(Num);
		Out.UV1.Reserve(Num);
		Out.UV2.Reserve(Num);
		Out.Colors.Reserve(Num);
		// The terrain material's own mix: rock on the faces, the jungle floor where it lies flat, pulled to the rock's colour
		// as the mountains' (TerrainSubsystem). The tint is kept in half, alpha 0 says it is one.
		const auto Pulled = [&](int32 I) { return FMath::Clamp(FMath::Lerp(1.0f, In.Rules.color[static_cast<size_t>(I)] / 0.2f, In.Rules.pull), 0.3f, 2.0f); };
		const FLinearColor RockTint(Pulled(0), Pulled(1), Pulled(2));
		const FLinearColor SoilTint(0.72f, 0.86f, 0.6f);
		// A giant is too far off for its scan to be seen: great streaks instead, dark water stains down the faces, pale new
		// breaks, green where it stays damp. The near ones have the kit's scans.
		const bool bGiant = In.Sky.rock(Id).kind == colony::SkyRockKind::Distant;
		const auto Streak = [](const FVector& P, double WideM, double HighM, double Shift, float From, float To)
		{
			const FVector At(P.X * 0.01 / WideM + Shift, P.Y * 0.01 / WideM, P.Z * 0.01 / HighM);
			const float N = 0.5f + 0.5f * (FMath::PerlinNoise3D(At) + 0.5f * FMath::PerlinNoise3D(At * 2.1) + 0.25f * FMath::PerlinNoise3D(At * 4.3));
			return FMath::SmoothStep(From, To, N);
		};
		for (int32 I = 0; I < Num; ++I)
		{
			const FVector P = SkyCm(Mesh.position[static_cast<size_t>(I)]);
			const FVector N = SkyDir(Mesh.normal[static_cast<size_t>(I)]);
			const float Soil = FMath::SmoothStep(0.5f, 0.72f, static_cast<float>(N.Z));
			FLinearColor Face = RockTint;
			if (bGiant)
			{
				Face *= FMath::Lerp(1.0f, 0.42f, Streak(P, 16.0, 120.0, 0.0, 0.5f, 0.72f));
				Face = FMath::Lerp(Face, RockTint * 1.35f, 0.6f * Streak(P, 26.0, 60.0, 9.0, 0.58f, 0.75f));
				Face = FMath::Lerp(Face, FLinearColor(0.3f, 0.46f, 0.13f), 0.75f * Streak(P, 22.0, 85.0, 4.0, 0.5f, 0.66f));
			}
			const FLinearColor Tint = FMath::Lerp(Face, SoilTint, Soil) * 0.5f;
			FColor Color = FLinearColor(Tint.R, Tint.G, Tint.B, 0.0f).ToFColor(false);
			Color.A = 0;
			Out.Positions.Add(P);
			Out.Normals.Add(N);
			Out.UV0.Add(FVector2D(P.X * 0.01, P.Y * 0.01));
			Out.UV1.Add(FVector2D(0.0, 1.0 - Soil));
			Out.UV2.Add(FVector2D::ZeroVector);
			Out.Colors.Add(Color);
		}
		Out.Triangles.Reserve(static_cast<int32>(Mesh.index.size()));
		for (size_t T = 0; T + 2 < Mesh.index.size(); T += 3)
		{
			// The sim winds them the other way round from Unreal.
			Out.Triangles.Append({static_cast<int32>(Mesh.index[T]), static_cast<int32>(Mesh.index[T + 2]), static_cast<int32>(Mesh.index[T + 1])});
		}
	}

	/** A root or vine as a tube. UV1 is what the wind does with it (the plants' material, Strand 1): how far a point swings, in cm, and its own pace. */
	void SkyTube(const colony::SkyRocks& Sky, const colony::SkyStrand& Strand, FSkySurface& Out)
	{
		const int32 Points = static_cast<int32>(Strand.path.size());
		if (Points < 2)
		{
			return;
		}
		float Thick = 0.0f;
		float Mean = 0.0f;
		for (const std::array<float, 4>& P : Strand.path)
		{
			Thick = FMath::Max(Thick, P[3]);
			Mean += P[3] / static_cast<float>(Points);
		}
		const int32 Sides = Thick < 0.05f ? 4 : (Thick < 0.2f ? 7 : 11);
		const double Turns = FMath::Max(1.0, FMath::RoundToDouble(2.0 * UE_DOUBLE_PI * Mean / 0.5));
		const auto At = [&](int32 I)
		{
			const std::array<float, 4>& P = Strand.path[static_cast<size_t>(FMath::Clamp(I, 0, Points - 1))];
			return FVector(P[0] * 100.0, P[1] * 100.0, P[2] * 100.0);
		};
		const std::vector<float> Play = colony::skyStrandPlay(Sky, Strand);
		const double Pace = FMath::Frac((At(0).X + At(0).Y) * 0.0137);
		const int32 First = Out.Positions.Num();
		FVector Side = FVector::ZeroVector;
		double Along = 0.0;
		for (int32 I = 0; I < Points; ++I)
		{
			const FVector Middle = At(I);
			const FVector Dir = (At(I + 1) - At(I - 1)).GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
			// Carried along, so the tube doesn't twist.
			Side = I == 0 ? FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector) : Side - Dir * FVector::DotProduct(Side, Dir);
			Side = Side.GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			const FVector Other = FVector::CrossProduct(Dir, Side);
			Along += I == 0 ? 0.0 : (Middle - At(I - 1)).Size() * 0.01;
			const double Radius = Strand.path[static_cast<size_t>(I)][3] * 100.0;
			for (int32 S = 0; S <= Sides; ++S)
			{
				const double Angle = 2.0 * UE_DOUBLE_PI * static_cast<double>(S % Sides) / Sides;
				const FVector N = Side * FMath::Cos(Angle) + Other * FMath::Sin(Angle);
				const double Lobe = 1.0 + 0.16 * FMath::Sin(Angle * 3.0 + 1.3) + 0.08 * FMath::Sin(Angle * 5.0);
				Out.Positions.Add(Middle + N * (Radius * Lobe));
				Out.Normals.Add(N);
				Out.UV0.Add(FVector2D(static_cast<double>(S) / Sides * Turns, Along / 0.9));
				Out.UV1.Add(FVector2D(Play[static_cast<size_t>(I)] * 100.0, Pace));
				Out.UV2.Add(FVector2D::ZeroVector);
				Out.Colors.Add(FColor::White);
			}
		}
		for (int32 I = 0; I + 1 < Points; ++I)
		{
			for (int32 S = 0; S < Sides; ++S)
			{
				const int32 A = First + I * (Sides + 1) + S;
				const int32 B = A + Sides + 1;
				Out.Triangles.Append({A, B, A + 1, A + 1, B, B + 1});
			}
		}
	}

	void SkyPutUp(UProceduralMeshComponent* Mesh, int32 Section, const FSkySurface& From, UMaterialInterface* Material)
	{
		Mesh->CreateMeshSection(Section, From.Positions, From.Triangles, From.Normals, From.UV0, From.UV1, From.UV2, TArray<FVector2D>(), From.Colors, TArray<FProcMeshTangent>(), false);
		if (Material)
		{
			Mesh->SetMaterial(Section, Material);
		}
	}
}

/** Everything of one rock, ready to be put up. */
struct FSkyRockBuild
{
	TArray<FSkySurface> Levels;
	FSkySurface Roots;
	int32 Strands = 0;
	TArray<TArray<FTransform>> Scans;   // per scan
	TArray<TArray<FTransform>> Plants;  // per plant and model
	TArray<TArray<int32>> PlantTrees;   // beside each of them: the sim's tree it is, else -1
	TArray<colony::SkyMist> Mist;
};

namespace
{
	TSharedPtr<FSkyRockBuild, ESPMode::ThreadSafe> SkyWorkOut(const FSkyRocksShared& In, int32 Id, const TArray<int32>& PlantFirst, int32 PlantCount, float Thin)
	{
		TSharedPtr<FSkyRockBuild, ESPMode::ThreadSafe> Out = MakeShared<FSkyRockBuild, ESPMode::ThreadSafe>();
		Out->Scans.SetNum(static_cast<int32>(In.Rules.scans.size()));
		Out->Plants.SetNum(PlantCount);
		Out->PlantTrees.SetNum(PlantCount);
		colony::SkyDress Dress;
		if (Id < 0)
		{
			Dress = colony::skyRootDress(In.Sky, In.Rules);
		}
		else
		{
			const colony::SkyRock& Rock = In.Sky.rock(Id);
			TArray<float> Voxels;
			switch (Rock.kind)
			{
				case colony::SkyRockKind::Main: Voxels = {1.0f, 2.0f, 4.0f}; break;
				case colony::SkyRockKind::Isle: Voxels = {0.8f, 1.6f, 3.2f}; break;
				case colony::SkyRockKind::Fragment: Voxels = {FMath::Max(0.12f, Rock.radiusM / 18.0f), FMath::Max(0.2f, Rock.radiusM / 7.0f)}; break;
				case colony::SkyRockKind::Distant: Voxels = {FMath::Max(4.0f, Rock.radiusM / 45.0f)}; break;
			}
			for (const float Voxel : Voxels)
			{
				SkySkin(In, Id, Voxel, Out->Levels.AddDefaulted_GetRef());
			}
			const bool bDistant = Rock.kind == colony::SkyRockKind::Distant;
			Dress = colony::skyDress(In.Sky, In.Rules, Id, bDistant ? std::function<float(float, float)>() : [&In](float X, float Y) { return In.LandTop(X, Y); });
		}
		for (const colony::SkyPiece& Piece : Dress.scans)
		{
			// Its own frame: X along the face, Y into the rock, Z up.
			const FVector Y = -SkyDir(Piece.out);
			const FVector Z = SkyDir(Piece.up);
			const FVector X = FVector::CrossProduct(Y, Z).GetSafeNormal();
			const FQuat Turn(FMatrix(X, Y, Z, FVector::ZeroVector));
			Out->Scans[Piece.kind].Add(FTransform(Turn.GetNormalized(), SkyCm(Piece.at), FVector(Piece.sx, Piece.sy * SkyKitFlipY, Piece.sz)));
		}
		uint32 Count = 0;
		for (const colony::SkyPiece& Piece : Dress.plants)
		{
			++Count;
			const bool bSmall = Piece.group >= colony::SkyDressRules::Floor && Piece.group <= colony::SkyDressRules::Wall;
			if (bSmall && static_cast<float>(((Count * 2654435761u) >> 16) & 0xFFFFu) / 65536.0f > Thin)
			{
				continue;
			}
			// The library keeps the sim's axes; what climbs faces +Y.
			const FVector Z = SkyDir(Piece.up).GetSafeNormal();
			const FVector Y = (SkyDir(Piece.out) - Z * FVector::DotProduct(SkyDir(Piece.out), Z)).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			const FQuat Turn(FMatrix(FVector::CrossProduct(Y, Z), Y, Z, FVector::ZeroVector));
			Out->Plants[PlantFirst[Piece.kind] + Piece.model].Add(FTransform(Turn.GetNormalized(), SkyCm(Piece.at), FVector(Piece.sx, Piece.sy, Piece.sz)));
			Out->PlantTrees[PlantFirst[Piece.kind] + Piece.model].Add(Piece.tree);
		}
		for (const colony::SkyStrand& Strand : Dress.strands)
		{
			SkyTube(In.Sky, Strand, Out->Roots);
		}
		Out->Strands = static_cast<int32>(Dress.strands.size());
		for (const colony::SkyMist& Bank : Dress.mist)
		{
			Out->Mist.Add(Bank);
		}
		return Out;
	}
}

void USkyRocksSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void USkyRocksSubsystem::Deinitialize()
{
	Reset();
	Super::Deinitialize();
}

bool USkyRocksSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USkyRocksSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkyRocksSubsystem, STATGROUP_Tickables);
}

bool USkyRocksSubsystem::IsShownAt(const UWorld* World, const FVector& MapPoint)
{
	const USkyRocksSubsystem* Sky = World ? World->GetSubsystem<USkyRocksSubsystem>() : nullptr;
	if (!Sky || !Sky->Holder)
	{
		return false;
	}
	const FRock* Best = nullptr;
	double Nearest = 1.0e30;
	for (const FRock& Rock : Sky->Rocks)
	{
		// In radii off its middle, so a fragment beside a big one keeps its own.
		const double Off = Rock.Id < 0 || Rock.bDistant ? 1.0e30 : FVector2D::Distance(FVector2D(Rock.Middle), FVector2D(MapPoint * 100.0)) / FMath::Max(1.0, Rock.RadiusCm);
		if (Off < Nearest)
		{
			Nearest = Off;
			Best = &Rock;
		}
	}
	return !Best || !Best->bHidden;
}

bool USkyRocksSubsystem::AreShown(const UWorld* World)
{
	const USkyRocksSubsystem* Sky = World ? World->GetSubsystem<USkyRocksSubsystem>() : nullptr;
	return Sky && Sky->Holder && Sky->HiddenNow == 0;
}

void USkyRocksSubsystem::Reset()
{
	if (Holder)
	{
		JoinedPictures::Leave(Holder, BuiltGeneration);  // stays to be seen from a joined tile
		Holder = nullptr;
	}
	// What is still being worked out holds its own copy of the rocks, and is dropped when done.
	Pending.Reset();
	Shared.Reset();
	Rocks.Reset();
	Ores.Reset();
	Trees.Reset();
	Toppling.Reset();
	Undergrowth.Reset();
	MadeGround = nullptr;
	SeenFelled = 0;
	SeenFill = 0;
	SeenRocks = 0;
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	BuiltFoliage = -1;
	HiddenNow = 0;
	Stats = FSkyRocksStats();
}

UProceduralMeshComponent* USkyRocksSubsystem::NewMesh(const TCHAR* Name, bool bShadow)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder, MakeUniqueObjectName(Holder, UProceduralMeshComponent::StaticClass(), Name));
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(bShadow);
	Mesh->bCastHiddenShadow = bShadow;
	Mesh->RegisterComponent();
	return Mesh;
}

void USkyRocksSubsystem::LoadMeshes()
{
	ScanMeshes.Reset();
	PlantMeshes.Reset();
	PlantFirst.Reset();
	const auto Load = [this](const FString& Path)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			++Stats.KindsMissing;
			UE_LOG(LogSkyRocks, Warning, TEXT("Floating rocks: no mesh %s (run the cliff-scans and plant art steps); its pieces are left out"), *Path);
		}
		return Mesh;
	};
	for (const colony::SkyDressRules::Scan& Scan : Shared->Rules.scans)
	{
		const FString Name = UTF8_TO_TCHAR(Scan.name.c_str());
		ScanMeshes.Add(Load(FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name)));
	}
	for (const colony::SkyDressRules::Plant& Plant : Shared->Rules.plants)
	{
		PlantFirst.Add(PlantMeshes.Num());
		for (int32 Model = 0; Model < Plant.models; ++Model)
		{
			const FString Name = FString::Printf(TEXT("SM_%s_%s_%d"), UTF8_TO_TCHAR(Plant.species.c_str()), UTF8_TO_TCHAR(Plant.age.c_str()), Model);
			PlantMeshes.Add(Load(FString::Printf(TEXT("/Game/Rim3D/Generated/Plants/%s.%s"), *Name, *Name)));
		}
	}
	SkinMaterial = LoadObject<UMaterialInterface>(nullptr, SkySkinPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	RootMaterial = nullptr;
	// The strangler fig's own bark. The plants' wind bends by the height over a plant's foot, which a root has not: it goes by
	// how far each point of it hangs free instead (Strand).
	for (int32 Plant = 0; Plant < PlantFirst.Num() && !RootMaterial; ++Plant)
	{
		UStaticMesh* Fig = Shared->Rules.plants[static_cast<size_t>(Plant)].species == "StranglerFig" ? PlantMeshes[PlantFirst[Plant]].Get() : nullptr;
		for (int32 Slot = 0; Fig && Slot < Fig->GetStaticMaterials().Num(); ++Slot)
		{
			UMaterialInterface* Bark = Fig->GetMaterial(Slot);
			if (Bark && Bark->GetName().Contains(TEXT("bark_")))
			{
				UMaterialInstanceDynamic* Still = UMaterialInstanceDynamic::Create(Bark, this);
				for (const TCHAR* Bend : {TEXT("Flex"), TEXT("Branch"), TEXT("Leaf"), TEXT("Hang")})
				{
					Still->SetScalarParameterValue(Bend, 0.0f);
				}
				Still->SetScalarParameterValue(TEXT("Strand"), 1.0f);
				Still->SetScalarParameterValue(TEXT("Wind Amount"), 1.0f);
				RootMaterial = Still;
				break;
			}
		}
	}
}

void USkyRocksSubsystem::Launch(int32 Id, const FVector& Middle, double RadiusCm, double BottomCm, double TopCm, bool bDistant)
{
	FRock Rock;
	Rock.Id = Id;
	Rock.Middle = Middle;
	Rock.RadiusCm = RadiusCm;
	Rock.BottomCm = BottomCm;
	Rock.TopCm = TopCm;
	Rock.bDistant = bDistant;
	static constexpr float Thinned[4] = {0.4f, 0.65f, 0.85f, 1.0f};
	const float Thin = Thinned[FMath::Clamp(BuiltFoliage, 0, 3)];
	TFuture<TSharedPtr<FSkyRockBuild, ESPMode::ThreadSafe>> Work = Async(EAsyncExecution::ThreadPool,
		[In = Shared, Id, First = PlantFirst, Count = PlantMeshes.Num(), Thin]() { return SkyWorkOut(*In, Id, First, Count, Thin); });
	Pending.Emplace(MoveTemp(Rock), MoveTemp(Work));
}

void USkyRocksSubsystem::RebuildAll()
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !GetWorld())
	{
		return;
	}
	Reset();
	const colony::Sim& Sim = *Source->GetSim();
	const colony::Map& Map = Sim.map();
	BuiltSim = &Sim;
	BuiltGeneration = Source->GetSimGeneration();
	BuiltOrigin = Source->GetWorldOrigin();
	const IConsoleVariable* Foliage = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.FoliageQuality"));
	BuiltFoliage = Foliage ? Foliage->GetInt() : 3;
	if (Map.skyRocks().empty())
	{
		return;
	}
	TSharedPtr<FSkyRocksShared, ESPMode::ThreadSafe> Made = MakeShared<FSkyRocksShared, ESPMode::ThreadSafe>();
	Made->Sky = Map.skyRocks();
	Made->Rules = colony::SkyDressRules::read(Sim.defs());
	Made->Width = Map.width();
	Made->Height = Map.height();
	Made->Land.SetNumUninitialized(Made->Width * Made->Height);
	const float Water = FMath::IsFinite(Map.waterTable()) ? Map.waterTable() : -1.0e6f;
	for (int32 Y = 0; Y < Made->Height; ++Y)
	{
		for (int32 X = 0; X < Made->Width; ++X)
		{
			const colony::CellPos Cell{X, Y, 0};
			Made->Land[Y * Made->Width + X] = FMath::Max(Map.groundHeight(Cell), Water) + (Map.terrain(Cell) == colony::Terrain::Rock ? Map.rockHeight(Cell) : 0.0f);
		}
	}
	Shared = Made;

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SkyRocksRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("SkyRocks"));
#endif
	LoadMeshes();
	const auto Start = [this](const colony::SkyRock& Rock, bool bDistant)
	{
		Launch(Rock.id, FVector(Rock.x * 100.0, Rock.y * 100.0, (Rock.topM + Rock.bottomM) * 50.0), Rock.radiusM * 100.0, Rock.bottomM * 100.0, Rock.topM * 100.0, bDistant);
	};
	for (const colony::SkyRock& Rock : Shared->Sky.rocks())
	{
		Start(Rock, false);
	}
	Launch(-1, FVector::ZeroVector, 0.0, 0.0, 0.0, false);
	for (const colony::SkyRock& Rock : Shared->Sky.distant())
	{
		Start(Rock, true);
	}
	Stats.Rocks = static_cast<int32>(Shared->Sky.rocks().size());
	Stats.Distant = static_cast<int32>(Shared->Sky.distant().size());
	UploadOres();
}

void USkyRocksSubsystem::Upload(const FSkyRockBuild& Build, FRock& Rock)
{
	const double Start = FPlatformTime::Seconds();
	Rock.Levels = Build.Levels.Num();
	if (Rock.Levels > 0)
	{
		Rock.Skin = NewMesh(TEXT("SkyRock"), !Rock.bDistant);
		for (int32 Level = 0; Level < Rock.Levels; ++Level)
		{
			SkyPutUp(Rock.Skin, Level, Build.Levels[Level], SkinMaterial);
			Rock.Skin->SetMeshSectionVisible(Level, Level == Rock.Levels - 1);
		}
		Rock.ShownLevel = Rock.Levels - 1;
		Rock.Parts.Add(Rock.Skin);
		Stats.Triangles += Build.Levels[0].Triangles.Num() / 3;
	}
	if (Build.Roots.Triangles.Num() > 0 && RootMaterial)
	{
		UProceduralMeshComponent* Mesh = NewMesh(TEXT("SkyRoots"), true);
		SkyPutUp(Mesh, 0, Build.Roots, RootMaterial);
		Mesh->SetCullDistance(90000.0f);
		Rock.Parts.Add(Mesh);
		Stats.Strands += Build.Strands;
	}
	const auto Instances = [&](UStaticMesh* Mesh, const TArray<FTransform>& Where, double GoneAtM, bool bShadow, const float* Look)
	{
		UHierarchicalInstancedStaticMeshComponent* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(Holder);
		Component->SetupAttachment(Holder->GetRootComponent());
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->bAffectDistanceFieldLighting = false;
		Component->SetCastShadow(bShadow);
		Component->bCastHiddenShadow = bShadow;
		const double Gone = GoneAtM * 100.0 * FMath::Max(0.1f, GSkyRocksCull.GetValueOnGameThread());
		if (Gone > 0.0)
		{
			Component->SetCullDistances(static_cast<int32>(Gone * 0.75), static_cast<int32>(Gone));
		}
		if (Look)
		{
			Component->SetNumCustomDataFloats(SkyLookFloats);
		}
		Component->RegisterComponent();
		const TArray<int32> Added = Component->AddInstances(Where, true, false, false);
		for (int32 I = 0; Look && I < Added.Num(); ++I)
		{
			Component->SetCustomData(Added[I], TArrayView<const float>(Look, SkyLookFloats), false);
		}
		Component->MarkRenderStateDirty();
		Rock.Parts.Add(Component);
		return TPair<UInstancedStaticMeshComponent*, TArray<int32>>(Component, Added);
	};
	const std::array<float, 3>& Color = Shared->Rules.color;
	const float Look[SkyLookFloats] = {0.45f, 0.1f, Color[0], Color[1], Color[2], Shared->Rules.pull, -1.0e6f};
	for (int32 Kind = 0; Kind < Build.Scans.Num(); ++Kind)
	{
		if (Build.Scans[Kind].Num() > 0 && ScanMeshes[Kind])
		{
			Instances(ScanMeshes[Kind], Build.Scans[Kind], 2500.0, true, Look);
			Stats.Scans += Build.Scans[Kind].Num();
		}
	}
	for (int32 Plant = 0; Plant < PlantFirst.Num(); ++Plant)
	{
		int32 Group = 0;
		while (Group + 1 < colony::SkyDressRules::kGroups && static_cast<size_t>(Plant) >= Shared->Rules.group[static_cast<size_t>(Group)].second)
		{
			++Group;
		}
		const int32 Last = Plant + 1 < PlantFirst.Num() ? PlantFirst[Plant + 1] : PlantMeshes.Num();
		for (int32 Model = PlantFirst[Plant]; Model < Last; ++Model)
		{
			if (Build.Plants[Model].Num() > 0 && PlantMeshes[Model])
			{
				const TPair<UInstancedStaticMeshComponent*, TArray<int32>> Put = Instances(PlantMeshes[Model], Build.Plants[Model], SkyGoneAtM(Group), !Rock.bDistant && (Group <= colony::SkyDressRules::Small || Group == colony::SkyDressRules::Drape), nullptr);
				Stats.Plants += Build.Plants[Model].Num();
				for (int32 I = 0; !Rock.bDistant && I < Put.Value.Num(); ++I)
				{
					const int32 Tree = Build.PlantTrees[Model][I];
					const FVector At = Build.Plants[Model][I].GetLocation() * 0.01;
					if (Tree >= 0)
					{
						Trees.Add({Put.Key, Put.Value[I], Tree});
						continue;
					}
					// What grows on the walkable tops, not down the faces.
					const colony::CellPos Cell{FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), colony::Map::kSkyLevel};
					const colony::Map& Map = BuiltSim->map();
					if (Group >= colony::SkyDressRules::Small && Map.inBounds(Cell) && Map.terrain(Cell) != colony::Terrain::Air &&
						FMath::Abs(At.Z - Map.skyCellTop(Cell)) < 2.0)
					{
						Undergrowth.Add(Map.index(Cell), {Put.Key, Put.Value[I], -1});
					}
				}
			}
		}
	}
	if (GSkyRocksMist.GetValueOnGameThread() != 0)
	{
		for (const colony::SkyMist& Bank : Build.Mist)
		{
			ULocalFogVolumeComponent* Fog = NewObject<ULocalFogVolumeComponent>(Holder);
			Fog->SetupAttachment(Holder->GetRootComponent());
			// A ball 5 m in radius at scale 1. Thickest at its foot, so a bank lies flat although the ball is round.
			const double Radius = FMath::Max(static_cast<double>(Bank.radius) * 0.75, static_cast<double>(Bank.height));
			Fog->SetRelativeLocation(FVector(Bank.x * 100.0, Bank.y * 100.0, Bank.z * 100.0));
			Fog->SetRelativeScale3D(FVector(Radius / 5.0));
			Fog->RadialFogExtinction = Bank.density * 0.5f;
			Fog->HeightFogExtinction = Bank.density * 0.8f;
			Fog->FogAlbedo = FLinearColor(0.88f, 0.93f, 0.97f);
			Fog->RegisterComponent();
			++Stats.MistBanks;
		}
	}
	++Stats.Drawn;
	Stats.SlowestUploadMs = FMath::Max(Stats.SlowestUploadMs, (FPlatformTime::Seconds() - Start) * 1000.0);
}

void USkyRocksSubsystem::UploadOres()
{
	const colony::Map& Map = BuiltSim->map();
	UStaticMesh* Boulder = nullptr;
	for (size_t I = 0; I < Shared->Rules.scans.size() && !Boulder; ++I)
	{
		Boulder = Shared->Rules.scans[I].name == "Talus_BoulderBig" ? ScanMeshes[static_cast<int32>(I)].Get() : nullptr;
	}
	if (!Boulder)
	{
		return;
	}
	const FVector Size = Boulder->GetBoundingBox().GetSize();
	const double Fit = 150.0 / FMath::Max(1.0, FMath::Max(Size.X, Size.Y));  // a little over its 1 m cell, so a lump is one mass
	for (const std::pair<std::string, std::array<float, 3>>& Ore : Shared->Rules.ores)
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		for (const colony::SkyOre& Cell : Map.skyRocks().ores())
		{
			const colony::CellPos At{Cell.cell.x, Cell.cell.y, colony::Map::kSkyLevel};
			if (Cell.def != Ore.first || !BuiltSim->mineables().has(At))
			{
				continue;
			}
			if (!Component)
			{
				Component = NewObject<UInstancedStaticMeshComponent>(Holder);
				Component->SetupAttachment(Holder->GetRootComponent());
				Component->SetStaticMesh(Boulder);
				Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Component->SetCanEverAffectNavigation(false);
				Component->SetNumCustomDataFloats(SkyLookFloats);
				Component->SetCullDistances(90000, 100000);
				Component->RegisterComponent();
			}
			const uint32 Hash = HashCombine(GetTypeHash(At.x), GetTypeHash(At.y));
			const double Scale = Fit * (0.9 + 0.35 * static_cast<double>(Hash % 97u) / 97.0);
			const FVector Foot(At.x * 100.0 + 50.0, At.y * 100.0 + 50.0, Map.heightAt(static_cast<float>(At.x) + 0.5f, static_cast<float>(At.y) + 0.5f, colony::Map::kSkyLevel) * 100.0 - 25.0);
			const int32 Instance = Component->AddInstance(FTransform(FRotator(0.0, static_cast<double>(Hash % 360u), 0.0), Foot, FVector(Scale, Scale * SkyKitFlipY, Scale)));
			const float Look[SkyLookFloats] = {0.0f, 0.15f, Ore.second[0], Ore.second[1], Ore.second[2], 0.95f, -1.0e6f};
			Component->SetCustomData(Instance, TArrayView<const float>(Look, SkyLookFloats), true);
			FOreCell Standing;
			Standing.X = At.x;
			Standing.Y = At.y;
			Standing.Component = Component;
			Standing.Instance = Instance;
			Ores.Add(Standing);
		}
	}
	Stats.OreCells = Ores.Num();
}

void USkyRocksSubsystem::UpdateOres()
{
	for (int32 I = Ores.Num() - 1; I >= 0; --I)
	{
		const FOreCell& Ore = Ores[I];
		if (!BuiltSim->mineables().has(colony::CellPos{Ore.X, Ore.Y, colony::Map::kSkyLevel}))
		{
			// Shrunk away, not removed: the others keep their numbers.
			Ore.Component->UpdateInstanceTransform(Ore.Instance, FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), false, true, true);
			Ores.RemoveAtSwap(I);
			Stats.OreCells = Ores.Num();
		}
	}
}

void USkyRocksSubsystem::UpdateTrees(float DeltaTime)
{
	const colony::Plants& Plants = BuiltSim->plants();
	const auto Gone = [this](const FStander& Who)
	{
		// Shrunk away, not removed: the others keep their numbers.
		Who.Component->UpdateInstanceTransform(Who.Instance, FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), false, true, true);
	};
	if (Plants.topTreeChanges() != SeenFelled || SeenRocks != Rocks.Num())
	{
		// What was already down when its rock was put up is only left out; what falls now, falls.
		const bool bLive = Plants.topTreeChanges() != SeenFelled && SeenRocks == Rocks.Num();
		SeenFelled = Plants.topTreeChanges();
		SeenRocks = Rocks.Num();
		for (int32 I = Trees.Num() - 1; I >= 0; --I)
		{
			if (Plants.topTreeStands(Trees[I].Tree))
			{
				continue;
			}
			FTopple Fall;
			Fall.Who = Trees[I];
			Trees.RemoveAtSwap(I);
			++Stats.Felled;
			if (bLive && Fall.Who.Component->GetInstanceTransform(Fall.Who.Instance, Fall.From))
			{
				const double Way = FMath::Frac(static_cast<double>(Fall.Who.Tree) * 0.618034) * 2.0 * UE_DOUBLE_PI;
				Fall.Axis = FVector(FMath::Cos(Way), FMath::Sin(Way), 0.0);
				if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
				{
					Sounds->PlayCue(TEXT("Tree_Fall"), BuiltOrigin + Fall.From.GetLocation());
				}
				Toppling.Add(Fall);
			}
			else
			{
				Gone(Fall.Who);
			}
		}
		Stats.Trees = Trees.Num();
	}
	for (int32 I = Toppling.Num() - 1; I >= 0; --I)
	{
		FTopple& Fall = Toppling[I];
		Fall.Age += DeltaTime;
		constexpr float DownS = 2.6f;
		constexpr float LiesS = 1.2f;
		if (Fall.Age > DownS + LiesS)
		{
			Gone(Fall.Who);
			Toppling.RemoveAtSwap(I);
			continue;
		}
		if (Fall.Age <= DownS + DeltaTime)
		{
			// Slow to go, then faster and faster, as a real one.
			const float T = FMath::Min(1.0f, Fall.Age / DownS);
			const FQuat Lean(Fall.Axis, FMath::DegreesToRadians(88.0f * T * T * T));
			FTransform Now = Fall.From;
			Now.SetRotation(Lean * Fall.From.GetRotation());
			Fall.Who.Component->UpdateInstanceTransform(Fall.Who.Instance, Now, false, true, true);
		}
	}
}

void USkyRocksSubsystem::UpdateMadeGround()
{
	const colony::Map& Map = BuiltSim->map();
	const bool bNew = Map.skyFillChanges() != SeenFill;
	if (!bNew && (SeenRocks == Rocks.Num() || Map.skyFill().cells.empty()))
	{
		return;  // (UpdateTrees, after this, notes the rocks seen)
	}
	SeenFill = Map.skyFillChanges();
	// No grass comes up through what was laid.
	for (const auto& [Cell, Cm] : Map.skyFill().cells)
	{
		TArray<FStander> Under;
		Undergrowth.MultiFind(Cell, Under);
		for (const FStander& Who : Under)
		{
			Who.Component->UpdateInstanceTransform(Who.Instance, FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), false, true, true);
			++Stats.Cleared;
		}
		Undergrowth.Remove(Cell);
	}
	if (!bNew)
	{
		return;
	}
	// Its top follows the sim's own heights; where it ends over the edge or against lower rock, a face down into the rock.
	TSet<int32> Cells;
	const int32 W = Map.width();
	for (const auto& [Corner, Cm] : Map.skyFill().corners)
	{
		for (const int32 Cell : {Corner, Corner - 1, Corner - W, Corner - W - 1})
		{
			if (Cell >= 0 && Cell < W * Map.height() && FMath::Abs(Cell % W - Corner % W) <= 1 &&
				Map.terrain(colony::CellPos{Cell % W, Cell / W, colony::Map::kSkyLevel}) != colony::Terrain::Air)
			{
				Cells.Add(Cell);
			}
		}
	}
	FSkySurface Out;
	const auto At = [&Map](int32 X, int32 Y)
	{
		return FVector(X * 100.0, Y * 100.0, Map.heightAt(static_cast<float>(X), static_cast<float>(Y), colony::Map::kSkyLevel) * 100.0 + 0.5);
	};
	const auto Quad = [&Out](const FVector& A, const FVector& B, const FVector& C, const FVector& D, float Soil)
	{
		// Unreal's front is clockwise.
		const FVector N = FVector::CrossProduct(D - A, B - A).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const int32 First = Out.Positions.Num();
		const FLinearColor Tint = FMath::Lerp(FLinearColor(0.8f, 0.78f, 0.74f), FLinearColor(0.72f, 0.86f, 0.6f), Soil) * 0.5f;
		FColor Color = FLinearColor(Tint.R, Tint.G, Tint.B, 0.0f).ToFColor(false);
		Color.A = 0;
		for (const FVector& P : {A, B, C, D})
		{
			Out.Positions.Add(P);
			Out.Normals.Add(N);
			Out.UV0.Add(FVector2D(P.X * 0.01, P.Y * 0.01));
			Out.UV1.Add(FVector2D(0.0, 1.0 - Soil));
			Out.UV2.Add(FVector2D::ZeroVector);
			Out.Colors.Add(Color);
		}
		Out.Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3});
	};
	for (const int32 Cell : Cells)
	{
		const int32 X = Cell % W;
		const int32 Y = Cell / W;
		const FVector P[4] = {At(X, Y), At(X, Y + 1), At(X + 1, Y + 1), At(X + 1, Y)};
		Quad(P[0], P[1], P[2], P[3], 1.0f);
		const int32 Beside[4] = {Cell - 1, Cell + W, Cell + 1, Cell - W};
		for (int32 Side = 0; Side < 4; ++Side)
		{
			if (!Cells.Contains(Beside[Side]))
			{
				const FVector& A = P[Side];
				const FVector& B = P[(Side + 1) % 4];
				const FVector Down(0.0, 0.0, 250.0);
				Quad(B, A, A - Down, B - Down, 0.0f);
			}
		}
	}
	Stats.MadeCells = Cells.Num();
	if (!MadeGround)
	{
		MadeGround = NewMesh(TEXT("SkyMadeGround"), true);
	}
	MadeGround->ClearAllMeshSections();
	if (Out.Positions.Num() > 0)
	{
		SkyPutUp(MadeGround, 0, Out, SkinMaterial);
	}
}

void USkyRocksSubsystem::UpdateViews()
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation() - BuiltOrigin;
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const FVector Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const bool bLookingDown = Overseer && Overseer->IsOverseerCamera() && Ahead.Z < -0.2;
	// What the overseer looks at, map cm: raised among the rocks, one lower than that is not in the way, nor the one it is on.
	const AOverseerPawn* Body = Cast<AOverseerPawn>(PC->GetViewTarget());
	const FVector Focus = Body ? Body->GetFocus() - BuiltOrigin : FVector::ZeroVector;
	const bool bRaised = Body && Body->IsRaised();
	HiddenNow = 0;
	for (FRock& Rock : Rocks)
	{
		if (Rock.Id < 0)
		{
			continue;
		}
		const double Away = FMath::Max(0.0, FVector::Dist(Eye, Rock.Middle) - Rock.RadiusCm);
		const int32 Want = FMath::Min(Rock.Levels - 1, Away < SkyLevelNearCm ? 0 : (Away < SkyLevelFarCm ? 1 : 2));
		if (Rock.Skin && Want != Rock.ShownLevel)
		{
			Rock.Skin->SetMeshSectionVisible(Want, true);
			Rock.Skin->SetMeshSectionVisible(Rock.ShownLevel, false);
			Rock.ShownLevel = Want;
		}
		bool bHide = false;
		const double LowCm = bRaised ? FMath::Max(Rock.BottomCm, Focus.Z) : Rock.BottomCm;
		const bool bLookedAt = bRaised && Focus.Z > Rock.BottomCm && FVector2D::Distance(FVector2D(Focus), FVector2D(Rock.Middle)) < Rock.RadiusCm + 2000.0;
		if (bLookingDown && !Rock.bDistant && !bLookedAt && Eye.Z > LowCm && Rock.TopCm > LowCm)
		{
			// Where the look passes through the rock's heights: within its breadth and some more, it is in the way.
			const double High = FMath::Min(Eye.Z, Rock.TopCm);
			const FVector2D Enter = FVector2D(Eye + Ahead * ((High - Eye.Z) / Ahead.Z));
			const FVector2D Leave = FVector2D(Eye + Ahead * ((LowCm - Eye.Z) / Ahead.Z));
			const FVector2D Near = FMath::ClosestPointOnSegment2D(FVector2D(Rock.Middle), Enter, Leave);
			bHide = FVector2D::Distance(Near, FVector2D(Rock.Middle)) < Rock.RadiusCm * 1.15 + 1500.0;
		}
		if (bHide != Rock.bHidden)
		{
			Rock.bHidden = bHide;
			for (UPrimitiveComponent* Part : Rock.Parts)
			{
				Part->SetVisibility(!bHide);
			}
		}
		HiddenNow += bHide ? 1 : 0;
	}
	Stats.Hidden = HiddenNow;
}

void USkyRocksSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GSkyRocksEnable.GetValueOnGameThread() == 0)
	{
		if (Holder || BuiltSim)
		{
			Reset();
		}
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration() || BuiltSim != Source->GetSim())
	{
		RebuildAll();
		return;
	}
	if (!Holder)
	{
		return;  // a map without them
	}
	const IConsoleVariable* Foliage = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.FoliageQuality"));
	if (Foliage && Pending.IsEmpty() && FMath::Clamp(Foliage->GetInt(), 0, 3) != FMath::Clamp(BuiltFoliage, 0, 3))
	{
		RebuildAll();
		return;
	}
	if (Source->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Source->GetWorldOrigin();
		Holder->SetActorLocation(BuiltOrigin);
	}
	for (int32 I = 0; I < Pending.Num(); ++I)
	{
		if (Pending[I].Value.IsReady())
		{
			const TSharedPtr<FSkyRockBuild, ESPMode::ThreadSafe> Build = Pending[I].Value.Get();
			FRock Rock = MoveTemp(Pending[I].Key);
			Pending.RemoveAt(I);
			if (Build.IsValid())
			{
				Upload(*Build, Rock);
			}
			Rocks.Add(MoveTemp(Rock));
			if (Pending.IsEmpty())
			{
				UE_LOG(LogSkyRocks, Log, TEXT("Floating rocks: %d over the map, %d far off, %lld scans, %lld plants, %lld roots, %d ore cells, %d banks of mist, %lld triangles of skin, slowest %.1f ms"),
					Stats.Rocks, Stats.Distant, Stats.Scans, Stats.Plants, Stats.Strands, Stats.OreCells, Stats.MistBanks, Stats.Triangles, Stats.SlowestUploadMs);
			}
			break;  // one a frame
		}
	}
	UpdateOres();
	UpdateMadeGround();
	UpdateTrees(DeltaTime);
	UpdateViews();
}
