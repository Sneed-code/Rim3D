#include "InsectLairSubsystem.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "JoinedPictures.h"
#include "ProceduralMeshComponent.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "LevelsSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/LairMesh.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

#include <array>
#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogInsectLair, Log, All);

/** One block of the lair's skin, ready to be put up. */
struct FLairBlockBuild
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0, UV1, UV2;
	TArray<FColor> Colors;
	TArray<int32> Triangles;
	TArray<int32> Film;  // of a growth: the thin skins between its tendons
	bool bGrowth = false;
	std::vector<colony::LairPiece> Litter;  // what lies about in the block, with its skin
};

namespace
{
	TAutoConsoleVariable<int32> GInsectLairEnable(TEXT("InsectLair.Enable"), 1, TEXT("Draw the insect lair (docs/design/insect-lair.md)."));
	TAutoConsoleVariable<int32> GInsectLairLights(TEXT("InsectLair.Lights"), 0, TEXT("Real lamps in the insect lair's pods at most; 0: by the foliage quality."));

	constexpr float InsectLairVoxel = 0.4f;
	constexpr float InsectLairGrowthVoxel = 0.26f;
	constexpr int32 InsectLairThreads = 3;  // blocks worked out at once after a change
	constexpr float InsectLairGrowthSeenCm = 11000.0f;
	const TCHAR* const InsectLairHidePath = TEXT("/Game/Rim3D/Generated/Lair/M_LairHide.M_LairHide");
	const TCHAR* const InsectLairFilmPath = TEXT("/Game/Rim3D/Generated/Lair/M_LairFilm.M_LairFilm");
	constexpr float InsectLairLampReachCm = 950.0f;
	const TCHAR* const InsectLairSkinPath = TEXT("/Game/Rim3D/Generated/Terrain/MI_Terrain.MI_Terrain");

	// The lair's skin in the terrain material's own terms (as USkyRocksSubsystem): dug earth and stone on the walls, trodden soil
	// underfoot; darker where it is damp, and long resin stains down the walls.
	TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe> InsectLairSkin(const colony::LairMesh& Mesh)
	{
		TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe> Out = MakeShared<FLairBlockBuild, ESPMode::ThreadSafe>();
		const int32 Num = static_cast<int32>(Mesh.position.size());
		Out->Positions.Reserve(Num);
		Out->Normals.Reserve(Num);
		Out->UV0.Reserve(Num);
		Out->UV1.Reserve(Num);
		Out->UV2.Reserve(Num);
		Out->Colors.Reserve(Num);
		const auto Blobs = [](const FVector& At, float From, float To)
		{
			const float N = 0.5f + 0.5f * (FMath::PerlinNoise3D(At) + 0.5f * FMath::PerlinNoise3D(At * 2.1) + 0.25f * FMath::PerlinNoise3D(At * 4.3));
			return FMath::SmoothStep(From, To, N);
		};
		for (int32 I = 0; I < Num; ++I)
		{
			const std::array<float, 3>& P = Mesh.position[static_cast<size_t>(I)];
			const std::array<float, 3>& N = Mesh.normal[static_cast<size_t>(I)];
			const FVector At(P[0], P[1], P[2]);
			const float Floor = FMath::SmoothStep(0.45f, 0.8f, N[2]);
			FLinearColor Face(0.62f, 0.47f, 0.34f);
			Face = FMath::Lerp(Face, FLinearColor(0.80f, 0.66f, 0.50f), 0.7f * Blobs(At / 5.0, 0.52f, 0.72f));
			Face = FMath::Lerp(Face, FLinearColor(0.30f, 0.20f, 0.13f), 0.8f * Blobs(FVector(At.X / 1.8 + 7.0, At.Y / 1.8, At.Z / 6.5), 0.55f, 0.74f));
			const FLinearColor Trodden = FMath::Lerp(FLinearColor(0.50f, 0.40f, 0.31f), FLinearColor(0.32f, 0.24f, 0.17f), Blobs(At / 2.6, 0.4f, 0.7f));
			const FLinearColor Tint = FMath::Lerp(Face, Trodden, Floor) * 0.5f;
			FColor Color = FLinearColor(Tint.R, Tint.G, Tint.B, 0.0f).ToFColor(false);
			Color.A = 0;
			Out->Positions.Add(At * 100.0);
			Out->Normals.Add(FVector(N[0], N[1], N[2]));
			Out->UV0.Add(FVector2D(At.X, At.Y));
			Out->UV1.Add(FVector2D(0.0, 1.0 - 0.75 * Floor));
			Out->UV2.Add(FVector2D::ZeroVector);
			Out->Colors.Add(Color);
		}
		Out->Triangles.Reserve(static_cast<int32>(Mesh.index.size()));
		for (size_t T = 0; T + 2 < Mesh.index.size(); T += 3)
		{
			// The sim winds them the other way round from Unreal.
			Out->Triangles.Append({static_cast<int32>(Mesh.index[T]), static_cast<int32>(Mesh.index[T + 2]), static_cast<int32>(Mesh.index[T + 1])});
		}
		return Out;
	}

	// What the hive has grown over it, in M_LairHide's terms (LairHideCommandlet.h).
	TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe> InsectLairGrown(const colony::LairGrowth& Growth)
	{
		TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe> Out = MakeShared<FLairBlockBuild, ESPMode::ThreadSafe>();
		Out->bGrowth = true;
		const int32 Num = static_cast<int32>(Growth.mesh.position.size());
		Out->Positions.Reserve(Num);
		Out->Normals.Reserve(Num);
		Out->UV0.Reserve(Num);
		Out->UV1.Reserve(Num);
		Out->Colors.Reserve(Num);
		for (int32 I = 0; I < Num; ++I)
		{
			const size_t At = static_cast<size_t>(I);
			const std::array<float, 3>& P = Growth.mesh.position[At];
			const std::array<float, 3>& N = Growth.mesh.normal[At];
			Out->Positions.Add(FVector(P[0], P[1], P[2]) * 100.0);
			Out->Normals.Add(FVector(N[0], N[1], N[2]));
			Out->UV0.Add(FVector2D(P[0], P[1]));
			Out->UV1.Add(FVector2D(P[2], 0.0));
			Out->Colors.Add(FLinearColor(Growth.thick[At], Growth.rope[At], Growth.wet[At], 1.0f).ToFColor(false));
		}
		const auto Turn = [](const std::vector<uint32_t>& From, TArray<int32>& To)
		{
			To.Reserve(static_cast<int32>(From.size()));
			for (size_t T = 0; T + 2 < From.size(); T += 3)
			{
				To.Append({static_cast<int32>(From[T]), static_cast<int32>(From[T + 2]), static_cast<int32>(From[T + 1])});
			}
		};
		Turn(Growth.mesh.index, Out->Triangles);
		Turn(Growth.film, Out->Film);
		return Out;
	}

	int32 InsectLairLampCount(bool bFromAbove)
	{
		if (const int32 Asked = GInsectLairLights.GetValueOnGameThread(); Asked > 0)
		{
			return Asked;
		}
		static constexpr int32 ByQuality[4] = {5, 8, 12, 18};
		const IConsoleVariable* Foliage = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.FoliageQuality"));
		const int32 Quality = Foliage ? FMath::Clamp(Foliage->GetInt(), 0, 3) : 3;
		return ByQuality[Quality] * (bFromAbove ? 2 : 1);
	}
}

void UInsectLairSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
	if (USimSubsystem* Sim = Bridge.Get())
	{
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UInsectLairSubsystem::OnSimEvent);
	}
}

void UInsectLairSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Reset();
	Super::Deinitialize();
}

bool UInsectLairSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UInsectLairSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UInsectLairSubsystem, STATGROUP_Tickables);
}

void UInsectLairSubsystem::Reset()
{
	for (const TWeakObjectPtr<AActor>& Hidden : HiddenActors)
	{
		if (AActor* Actor = Hidden.Get())
		{
			Actor->SetActorHiddenInGame(false);
		}
	}
	HiddenActors.Reset();
	if (Holder)
	{
		JoinedPictures::Leave(Holder, BuiltGeneration);  // stays to be seen from a joined tile
		Holder = nullptr;
	}
	Lamps.Reset();
	LampPod.Reset();
	LampNow.Reset();
	Pods.Reset();
	PodOut.Reset();
	PodCold.Reset();
	Blocks.Reset();
	Placed.Reset();
	LitterKinds.Reset();
	PropsSeen = 0;
	FirstCopy.Reset();
	Pending.Reset();  // what is still being worked out holds its own copy of the lair, and is dropped when done
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	Stats = FInsectLairStats();
}

void UInsectLairSubsystem::RebuildAll()
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !GetWorld())
	{
		return;
	}
	Reset();
	const colony::Sim& Sim = *Source->GetSim();
	BuiltSim = &Sim;
	BuiltGeneration = Source->GetSimGeneration();
	if (!Sim.map().hasDeepLevel() || GInsectLairEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const FVector Origin = Source->GetWorldOrigin();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Origin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("InsectLairRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(Origin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("InsectLair"));
#endif
	SkinMaterial = LoadObject<UMaterialInterface>(nullptr, InsectLairSkinPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	HideMaterial = LoadObject<UMaterialInterface>(nullptr, InsectLairHidePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	FilmMaterial = LoadObject<UMaterialInterface>(nullptr, InsectLairFilmPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!HideMaterial || !FilmMaterial)
	{
		UE_LOG(LogInsectLair, Warning, TEXT("Insect lair: no hide material (run the lair-hide-art step); its walls stay bare earth"));
	}
	FindBlocks(Sim.map().lair());
	// A copy for the threads, so a new game can't take it away, nor somebody digging change it under their hands.
	const TSharedPtr<const colony::InsectLair, ESPMode::ThreadSafe> Lair = MakeShared<const colony::InsectLair, ESPMode::ThreadSafe>(Sim.map().lair());
	FirstCopy = Lair;
	StartFirstBlocks();
	Stats.BlocksWanted = Blocks.Num();
	Upload(*InsectLairSkin(colony::lairMouthLid(Sim.map())));  // the earth over the way in
	PlacePieces(Sim.map());
}

void UInsectLairSubsystem::FindBlocks(const colony::InsectLair& Lair)
{
	for (const colony::CellRect& Rect : colony::lairBlocks(Lair))
	{
		if (!Blocks.ContainsByPredicate([&Rect](const FBlock& Known) { return Known.MinX == Rect.minX && Known.MinY == Rect.minY; }))
		{
			FBlock& Block = Blocks.AddDefaulted_GetRef();
			Block.MinX = Rect.minX;
			Block.MinY = Rect.minY;
			Block.SizeX = Rect.sizeX;
			Block.SizeY = Rect.sizeY;
			Block.Version = MAX_uint32;  // not drawn yet
		}
	}
}

void UInsectLairSubsystem::StartFirstBlocks()
{
	for (int32 I = 0; I < Blocks.Num(); ++I)
	{
		if (Blocks[I].bWorking || Blocks[I].Version != MAX_uint32)
		{
			continue;
		}
		if (Pending.Num() >= InsectLairThreads)
		{
			return;
		}
		StartBlock(I, FirstCopy);
	}
	FirstCopy.Reset();
}

void UInsectLairSubsystem::StartBlock(int32 Index, const TSharedPtr<const colony::InsectLair, ESPMode::ThreadSafe>& Lair)
{
	FBlock& Block = Blocks[Index];
	const colony::CellRect Rect{Block.MinX, Block.MinY, Block.SizeX, Block.SizeY};
	Block.Version = Lair->blockVersion(Rect);
	Block.bWorking = true;
	const bool bHide = HideMaterial != nullptr && FilmMaterial != nullptr;
	const auto Work = [Lair, Rect, bHide]() -> FBlockPair
	{
		FBlockPair Out;
		Out.Key = InsectLairSkin(colony::lairMesh(*Lair, Rect, InsectLairVoxel));
		Out.Key->Litter = colony::lairLitter(*Lair, Rect);
		if (bHide)
		{
			Out.Value = InsectLairGrown(colony::lairGrowth(*Lair, Rect, InsectLairGrowthVoxel));
		}
		return Out;
	};
	// Its own thread, never the engine's shared pool, which Unreal's distance field builds can hold for many seconds: somebody waits
	// for this, at the start of a game or with a pick in hand. At most InsectLairThreads at once.
	Pending.Emplace(Index, Async(EAsyncExecution::Thread, Work));
}

bool UInsectLairSubsystem::IsUpToDate() const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!IsBuilt() || !Source || Source->GetSim() != BuiltSim)
	{
		return false;
	}
	if (!Holder)
	{
		return true;
	}
	const colony::InsectLair& Lair = BuiltSim->map().lair();
	for (const FBlock& Block : Blocks)
	{
		if (Block.Version != Lair.blockVersion(colony::CellRect{Block.MinX, Block.MinY, Block.SizeX, Block.SizeY}))
		{
			return false;
		}
	}
	return PropsSeen == Lair.propsVersion();
}

void UInsectLairSubsystem::UpdateChanged(const colony::InsectLair& Lair)
{
	if (PropsSeen != Lair.propsVersion())
	{
		PropsSeen = Lair.propsVersion();
		for (int32 I = Placed.Num() - 1; I >= 0; --I)
		{
			const FPlaced Piece = Placed[I];
			if (Piece.Prop < 0 || static_cast<size_t>(Piece.Prop) >= Lair.props().size() || !Lair.props()[static_cast<size_t>(Piece.Prop)].gone)
			{
				continue;
			}
			// Shrunk to nothing rather than taken out, which would renumber the others.
			if (UInstancedStaticMeshComponent* Component = Piece.Component.Get())
			{
				FTransform At;
				Component->GetInstanceTransform(Piece.Instance, At);
				At.SetScale3D(FVector::ZeroVector);
				Component->UpdateInstanceTransform(Piece.Instance, At, false, true, true);
			}
			if (PodOut.IsValidIndex(Piece.Pod))
			{
				PodOut[Piece.Pod] = true;
			}
			++Stats.PiecesGone;
			Placed.RemoveAtSwap(I);
		}
	}
	if (FirstCopy)
	{
		// All blocks once from the one copy made at the start; what was dug meanwhile has a newer version and comes right after.
		StartFirstBlocks();
		return;
	}
	if (Pending.Num() >= InsectLairThreads)
	{
		return;
	}
	TSharedPtr<const colony::InsectLair, ESPMode::ThreadSafe> Copy;
	bool bLooked = false;
	for (int32 I = 0; I < Blocks.Num() && Pending.Num() < InsectLairThreads; ++I)
	{
		if (Blocks[I].bWorking || Blocks[I].Version == Lair.blockVersion(colony::CellRect{Blocks[I].MinX, Blocks[I].MinY, Blocks[I].SizeX, Blocks[I].SizeY}))
		{
			continue;
		}
		if (!bLooked)
		{
			bLooked = true;
			FindBlocks(Lair);  // a tunnel may be dug into a part that had nothing in it
			Copy = MakeShared<const colony::InsectLair, ESPMode::ThreadSafe>(Lair);
		}
		StartBlock(I, Copy);
	}
}

void UInsectLairSubsystem::OnSimEvent(const colony::Event& Event)
{
	// What bursts, bursts wet; earth and stone crumble. The things it leaves fall out of the cell by themselves.
	const USimSubsystem* Source = Bridge.Get();
	UBlastFxSubsystem* Blast = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Event.type != colony::EventType::CellMined || Event.cell.level != colony::Map::kDeepLevel || !Source || !Source->GetSim() || !Blast || !Holder)
	{
		return;
	}
	const std::string& Name = Source->GetSim()->defs().get(Event.def).defName();
	const bool bNest = Name.starts_with("Nest_");
	const bool bDry = Name == "Nest_Bones" || Name == "Nest_Husks" || Name == "Nest_Root";
	const EImpactDust Dust = !bNest ? EImpactDust::Soil : bDry ? EImpactDust::Wood : EImpactDust::Slime;
	const FVector Foot = Source->SimToWorld(static_cast<float>(Event.cell.x) + 0.5f, static_cast<float>(Event.cell.y) + 0.5f, Event.cell.level);
	for (int32 I = 0; I < (bNest ? 2 : 3); ++I)
	{
		Blast->AddSurfaceImpact(Foot + FVector(0.0, 0.0, 35.0 + 60.0 * I), FVector::UpVector, FVector::UpVector, bNest ? 1.4f : 1.8f, Dust);
	}
}

UProceduralMeshComponent* UInsectLairSubsystem::Upload(const FLairBlockBuild& Build)
{
	if (Build.Triangles.IsEmpty() && Build.Film.IsEmpty())
	{
		return nullptr;
	}
	const double Start = FPlatformTime::Seconds();
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder, MakeUniqueObjectName(Holder, UProceduralMeshComponent::StaticClass(), TEXT("LairSkin")));
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(!Build.bGrowth);  // the wall under a growth casts it already
	Mesh->bCastShadowAsTwoSided = true;  // no daylight through the back of a wall
	if (Build.bGrowth)
	{
		Mesh->SetCullDistance(InsectLairGrowthSeenCm);
	}
	Mesh->RegisterComponent();
	if (Build.bGrowth)
	{
		const TArray<FVector2D> None;
		Mesh->CreateMeshSection(0, Build.Positions, Build.Triangles, Build.Normals, Build.UV0, Build.UV1, None, None, Build.Colors, TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, HideMaterial);
		if (!Build.Film.IsEmpty())
		{
			// Only its own corners, or every film would hold a copy of the whole block.
			TMap<int32, int32> Where;
			TArray<FVector> Positions, Normals;
			TArray<FVector2D> UV0, UV1;
			TArray<FColor> Colors;
			TArray<int32> Triangles;
			for (const int32 Old : Build.Film)
			{
				const int32* Known = Where.Find(Old);
				if (!Known)
				{
					Known = &Where.Add(Old, Positions.Num());
					Positions.Add(Build.Positions[Old]);
					Normals.Add(Build.Normals[Old]);
					UV0.Add(Build.UV0[Old]);
					UV1.Add(Build.UV1[Old]);
					Colors.Add(Build.Colors[Old]);
				}
				Triangles.Add(*Known);
			}
			Mesh->CreateMeshSection(1, Positions, Triangles, Normals, UV0, UV1, None, None, Colors, TArray<FProcMeshTangent>(), false);
			Mesh->SetMaterial(1, FilmMaterial);
		}
		Stats.GrowthTriangles += (Build.Triangles.Num() + Build.Film.Num()) / 3;
		Stats.SlowestUploadMs = FMath::Max(Stats.SlowestUploadMs, (FPlatformTime::Seconds() - Start) * 1000.0);
		return Mesh;
	}
	Mesh->CreateMeshSection(0, Build.Positions, Build.Triangles, Build.Normals, Build.UV0, Build.UV1, Build.UV2, TArray<FVector2D>(), Build.Colors, TArray<FProcMeshTangent>(), false);
	if (SkinMaterial)
	{
		Mesh->SetMaterial(0, SkinMaterial);
	}
	Stats.Triangles += Build.Triangles.Num() / 3;
	Stats.SlowestUploadMs = FMath::Max(Stats.SlowestUploadMs, (FPlatformTime::Seconds() - Start) * 1000.0);
	return Mesh;
}

UInstancedStaticMeshComponent* UInsectLairSubsystem::NewPieces(UStaticMesh* Mesh, bool bShadow, float CullCm)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
	Component->SetupAttachment(Holder->GetRootComponent());
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bShadow);
	Component->SetCullDistances(static_cast<int32>(CullCm * 0.8f), static_cast<int32>(CullCm));
	Component->RegisterComponent();
	return Component;
}

void UInsectLairSubsystem::PlacePieces(const colony::Map& Map)
{
	const colony::InsectLair& Lair = Map.lair();
	// The kit came through the FBX import with its front turned to +Y (TerrainDress.FlipY).
	constexpr double FlipY = -1.0;
	TMap<FString, UInstancedStaticMeshComponent*> ByName;
	const auto Find = [&](const FString& Name, bool bShadow, float CullCm) -> UInstancedStaticMeshComponent*
	{
		if (UInstancedStaticMeshComponent** Known = ByName.Find(Name))
		{
			return *Known;
		}
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			++Stats.KindsMissing;
			UE_LOG(LogInsectLair, Warning, TEXT("Insect lair: no mesh %s (run the lair-kit-art step); its pieces are left out"), *Name);
		}
		return ByName.Add(Name, Mesh ? NewPieces(Mesh, bShadow, CullCm) : nullptr);
	};
	const FVector Origin = Holder->GetActorLocation();
	for (const colony::LairPiece& Piece : colony::lairPieces(Lair))
	{
		const bool bSmall = Piece.kind == colony::LairPropKind::Husks || Piece.kind == colony::LairPropKind::Bones || Piece.kind == colony::LairPropKind::Glow;
		const FVector At(Piece.x * 100.0, Piece.y * 100.0, Piece.z * 100.0);
		const FRotator Turn(0.0, Piece.yawDeg, 0.0);
		FPlaced Known;
		Known.Prop = Piece.prop;
		if (UInstancedStaticMeshComponent* Component = Find(UTF8_TO_TCHAR(Piece.name.c_str()), !bSmall, bSmall ? 9000.0f : 16000.0f))
		{
			Known.Component = Component;
			Known.Instance = Component->AddInstance(FTransform(Turn, At, FVector(Piece.scale, Piece.scale * FlipY, Piece.scaleUp)));
			++Stats.Pieces;
		}
		if (Piece.kind == colony::LairPropKind::Glow)
		{
			// A little in front of the cluster, or its own skin would shade it.
			Known.Pod = Pods.Num();
			PodOut.Add(false);
			Pods.Add(Origin + At + Turn.RotateVector(FVector(0.0, -45.0, 0.0)) + FVector(0.0, 0.0, 25.0));
			PodCold.Add(Piece.cold);
		}
		if (Known.Prop >= 0)
		{
			Placed.Add(Known);
		}
	}
	PropsSeen = Lair.propsVersion();
	Stats.Pods = Pods.Num();
	if (UInstancedStaticMeshComponent* Boulders = Find(TEXT("Talus_BoulderBig"), true, 60000.0f))
	{
		const FVector Size = Boulders->GetStaticMesh()->GetBoundingBox().GetSize();
		const double Fit = 100.0 / FMath::Max(1.0, FMath::Max(Size.X, Size.Y));
		// As UTerrainDressSubsystem's pieces (M_RockPBR): moss, wet, the rock's colour, how far to pull to it, the water's height.
		static constexpr float Look[7] = {0.35f, 0.15f, 0.2f, 0.17f, 0.13f, 0.35f, -1.0e6f};
		Boulders->SetNumCustomDataFloats(7);
		for (const colony::LairPiece& Rock : colony::lairMouthRocks(Map))
		{
			// Its foot is its origin; the sim gives the middle.
			const FVector At(Rock.x * 100.0, Rock.y * 100.0, Rock.z * 100.0 - Size.Z * 0.5 * Fit * Rock.scaleUp);
			const int32 Instance = Boulders->AddInstance(FTransform(FRotator(0.0, Rock.yawDeg, 0.0), At, FVector(Fit * Rock.scale, Fit * Rock.scale * FlipY, Fit * Rock.scaleUp)));
			Boulders->SetCustomData(Instance, TArrayView<const float>(Look, 7), true);
			++Stats.Pieces;
		}
	}
}

void UInsectLairSubsystem::PlaceLitter(FBlock& Block, const FLairBlockBuild& Build)
{
	constexpr float SeenCm = 4500.0f;
	// What lay there before is shrunk away and its instance used again: taking one out would renumber the others.
	for (const TPair<FString, int32>& Old : Block.Litter)
	{
		FLitterKind* Kind = LitterKinds.Find(Old.Key);
		if (UInstancedStaticMeshComponent* Component = Kind ? Kind->Component.Get() : nullptr)
		{
			Component->UpdateInstanceTransform(Old.Value, FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), false, true, true);
			Kind->Free.Add(Old.Value);
			--Stats.Litter;
		}
	}
	Block.Litter.Reset();
	for (const colony::LairPiece& Piece : Build.Litter)
	{
		const FString Name = UTF8_TO_TCHAR(Piece.name.c_str());
		FLitterKind* Kind = LitterKinds.Find(Name);
		if (!Kind)
		{
			Kind = &LitterKinds.Add(Name);
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				Kind->Component = NewPieces(Mesh, false, SeenCm);
			}
			else
			{
				++Stats.KindsMissing;
				UE_LOG(LogInsectLair, Warning, TEXT("Insect lair: no mesh %s (run the lair-kit-art step); it is left out"), *Name);
			}
		}
		UInstancedStaticMeshComponent* Component = Kind->Component.Get();
		if (!Component)
		{
			continue;
		}
		// It lies with the floor. Its front came through the import turned to +Y, as the big pieces'.
		const FQuat Lean = FQuat::FindBetweenNormals(FVector::UpVector, FVector(Piece.upX, Piece.upY, 1.0).GetSafeNormal());
		const FTransform At(Lean * FRotator(0.0, Piece.yawDeg, 0.0).Quaternion(), FVector(Piece.x, Piece.y, Piece.z) * 100.0, FVector(Piece.scale, -Piece.scale, Piece.scaleUp));
		int32 Instance = INDEX_NONE;
		if (!Kind->Free.IsEmpty())
		{
			Instance = Kind->Free.Pop();
			Component->UpdateInstanceTransform(Instance, At, false, true, true);
		}
		else
		{
			Instance = Component->AddInstance(At);
		}
		Block.Litter.Emplace(Name, Instance);
		++Stats.Litter;
	}
}

void UInsectLairSubsystem::UpdateLights(float DeltaTime)
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* View = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!View || Pods.IsEmpty())
	{
		return;
	}
	const bool bAbove = ULevelsSubsystem::TopShownLevel(GetWorld()) == colony::Map::kDeepLevel;
	// From above what counts is the spot looked at, not where the camera hangs.
	FVector Eye = View->GetCameraLocation();
	const FVector Ahead = View->GetCameraRotation().Vector();
	if (bAbove && Ahead.Z < -0.1)
	{
		Eye += Ahead * FMath::Clamp((Eye.Z - Pods[0].Z) / -Ahead.Z, 0.0, 30000.0);
	}
	const int32 Want = InsectLairLampCount(bAbove);
	while (Lamps.Num() < Want)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(Holder);
		Lamp->SetupAttachment(Holder->GetRootComponent());
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetIntensityUnits(ELightUnits::Lumens);
		Lamp->SetIntensity(0.0f);
		Lamp->SetAttenuationRadius(InsectLairLampReachCm);
		Lamp->SetSourceRadius(14.0f);
		Lamp->SetLightColor(FLinearColor(1.0f, 0.62f, 0.22f));
		Lamp->SetCastShadows(Lamps.Num() < 3);  // the first three are kept for the pods nearest by
		Lamp->RegisterComponent();
		Lamps.Add(Lamp);
		LampPod.Add(-1);
		LampNow.Add(0.0f);
	}
	TArray<TPair<double, int32>> Near;
	const double Reach = bAbove ? 7000.0 : 4500.0;
	for (int32 I = 0; I < Pods.Num(); ++I)
	{
		const double D = FVector::DistSquared(Pods[I], Eye);
		if (!PodOut[I] && D < Reach * Reach)
		{
			Near.Add({D, I});
		}
	}
	Near.Sort([](const TPair<double, int32>& L, const TPair<double, int32>& R) { return L.Key < R.Key; });
	Near.SetNum(FMath::Min(Near.Num(), Want));
	TSet<int32> Wanted;
	for (const TPair<double, int32>& Pod : Near)
	{
		Wanted.Add(Pod.Value);
	}
	for (int32 I = 0; I < Lamps.Num(); ++I)
	{
		if (Wanted.Contains(LampPod[I]))
		{
			Wanted.Remove(LampPod[I]);  // stays
		}
		else if (LampNow[I] <= 0.0f)
		{
			LampPod[I] = -1;
		}
		else
		{
			LampPod[I] = LampPod[I] >= 0 ? -2 - LampPod[I] : LampPod[I];  // goes out first
		}
	}
	Stats.LightsOn = 0;
	for (int32 I = 0; I < Lamps.Num(); ++I)
	{
		if (LampPod[I] == -1)
		{
			// The nearest pod still without a lamp.
			for (const TPair<double, int32>& Pod : Near)
			{
				if (Wanted.Contains(Pod.Value))
				{
					Wanted.Remove(Pod.Value);
					LampPod[I] = Pod.Value;
					Lamps[I]->SetWorldLocation(Pods[Pod.Value]);
					Lamps[I]->SetLightColor(PodCold[Pod.Value] ? FLinearColor(0.42f, 1.0f, 0.55f) : FLinearColor(1.0f, 0.62f, 0.22f));
					break;
				}
			}
		}
		const bool bLit = LampPod[I] >= 0;
		LampNow[I] = FMath::Clamp(LampNow[I] + (bLit ? DeltaTime : -DeltaTime) * 2.0f, 0.0f, 1.0f);
		// They breathe, each in its own time.
		const float Phase = static_cast<float>(FMath::Abs(LampPod[I]) % 17) * 0.7f;
		const float Breath = 0.85f + 0.15f * FMath::Sin(static_cast<float>(FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.0)) * 0.9f + Phase);
		Lamps[I]->SetIntensity(420.0f * LampNow[I] * Breath);
		Lamps[I]->SetVisibility(LampNow[I] > 0.0f);
		Stats.LightsOn += LampNow[I] > 0.0f ? 1 : 0;
	}
}

namespace
{
	const FName LairKeepTag(TEXT("KeepWithLair"));
}

void UInsectLairSubsystem::KeepWithLair(AActor* Actor)
{
	if (Actor)
	{
		Actor->Tags.AddUnique(LairKeepTag);
	}
}

void UInsectLairSubsystem::UpdateGroundHidden()
{
	const bool bHide = Holder && ULevelsSubsystem::TopShownLevel(GetWorld()) == colony::Map::kDeepLevel;
	if (!bHide)
	{
		for (const TWeakObjectPtr<AActor>& Hidden : HiddenActors)
		{
			if (AActor* Actor = Hidden.Get())
			{
				Actor->SetActorHiddenInGame(false);
			}
		}
		HiddenActors.Reset();
		Stats.bGroundHidden = false;
		return;
	}
	if (Stats.bGroundHidden && SinceScan < 0.5f)
	{
		return;
	}
	SinceScan = 0.0f;
	Stats.bGroundHidden = true;
	// Everything our own subsystems draw of the land hangs on plain actors: the ground, its plants, rocks, roads and water, and
	// the sky with its sun. What must work down there too (the camera's exposure, the light of shots and blasts) says so with
	// KeepWithLair; creatures are classes of their own, the buildings hide themselves by level.
	const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const AActor* Keep = Buildings ? Buildings->GetDrawActor() : nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor->GetClass() == AActor::StaticClass() && Actor != Holder && Actor != Keep && !Actor->IsHidden() && !Actor->ActorHasTag(LairKeepTag))
		{
			Actor->SetActorHiddenInGame(true);
			HiddenActors.Add(Actor);
		}
	}
}

void UInsectLairSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		if (BuiltSim)
		{
			Reset();
		}
		return;
	}
	if (BuiltSim != Source->GetSim() || BuiltGeneration != Source->GetSimGeneration())
	{
		RebuildAll();
	}
	if (!Holder)
	{
		return;
	}
	if (GInsectLairEnable.GetValueOnGameThread() == 0)
	{
		Reset();
		BuiltSim = Source->GetSim();
		BuiltGeneration = Source->GetSimGeneration();
		return;
	}
	for (int32 I = 0; I < Pending.Num(); ++I)
	{
		if (Pending[I].Value.IsReady())
		{
			const FBlockPair Build = Pending[I].Value.Get();
			FBlock& Block = Blocks[Pending[I].Key];
			Pending.RemoveAtSwap(I);
			Block.bWorking = false;
			// The old one goes in the same frame, so there is never a hole in the wall nor two of it.
			UProceduralMeshComponent* const Before[2] = {Block.Skin.Get(), Block.Grown.Get()};
			Stats.Redrawn += Before[0] || Before[1] ? 1 : 0;
			Stats.Blocks += Before[0] || Before[1] ? 0 : 1;
			Block.Skin = Upload(*Build.Key);
			PlaceLitter(Block, *Build.Key);
			Block.Grown = Build.Value ? Upload(*Build.Value) : nullptr;
			for (UProceduralMeshComponent* Old : Before)
			{
				if (Old)
				{
					for (int32 Section = 0; Section < Old->GetNumSections(); ++Section)
					{
						if (const FProcMeshSection* Gone = Old->GetProcMeshSection(Section))
						{
							(Old == Before[0] ? Stats.Triangles : Stats.GrowthTriangles) -= Gone->ProcIndexBuffer.Num() / 3;
						}
					}
					Old->DestroyComponent();
				}
			}
			break;  // one a frame
		}
	}
	UpdateChanged(Source->GetSim()->map().lair());
	SinceScan += DeltaTime;
	UpdateLights(DeltaTime);
	UpdateGroundHidden();
}
