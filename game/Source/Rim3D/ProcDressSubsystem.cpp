#include "ProcDressSubsystem.h"

#include "JoinedPictures.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Crc.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectGlobals.h"

#include "FrameCost.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/PlantLibrary.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"

#include <array>
#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogProcDress, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GProcDressEnable(TEXT("ProcDress.Enable"), 1, TEXT("Draw the vines, logs, rubble and cave pieces of the generated land (docs/design/procgen.md)."));
	TAutoConsoleVariable<float> GProcDressCullM(TEXT("ProcDress.CullM"), 600.0f, TEXT("The biggest pieces fade out past this many metres; smaller ones sooner, by their size (0: never)."));

	TAutoConsoleVariable<float> GProcDressWindM(TEXT("ProcDress.WindM"), 60.0f, TEXT("Vines, trunk ferns and litter move in the wind this near, in metres (0: at any distance)."));

	TAutoConsoleVariable<float> GProcDressStepMs(TEXT("ProcDress.StepMs"), 4.0f, TEXT("One connected world: about how many milliseconds of a frame the next tile's pieces may take while they are drawn."));

	constexpr int32 ProcDressRegionChunks = 4;  // a region is 4 x 4 sim chunks
	constexpr int32 ProcDressLookFloats = 4;    // a piece's per-instance custom data: moss, wet, weather, tint
	constexpr int32 ProcDressRockFloats = 7;    // the same for M_RockPBR: moss, wet, the rock's colour, the pull to it, the water's height
	// Underground there is neither moss nor a tide mark: M_RockPBR draws none on a piece this far over "the water".
	constexpr float ProcDressDryCm = 290.0f;

	/** Drawn with the rock material (docs/design/cave-kit.md): it takes the map's rock colour. */
	bool ProcDressOnRock(const UStaticMesh* Mesh)
	{
		const UMaterialInterface* Look = Mesh ? Mesh->GetMaterial(0) : nullptr;
		const UMaterial* Base = Look ? Look->GetMaterial() : nullptr;
		return Base && Base->GetFName() == FName(TEXT("M_RockPBR"));
	}

	/** Our own Blender pieces came through the FBX import with Y flipped (see TerrainDress.FlipY); scans did not. */
	bool ProcDressFlipsY(const UStaticMesh* Mesh)
	{
		return Mesh && Mesh->GetPathName().StartsWith(TEXT("/Game/Rim3D/Generated/Buildings/"));
	}

	/** Where every static mesh in the project lies, by asset name, our own first, for kinds whose listed path is not there. */
	TMap<FString, FString> ProcDressMeshIndex()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Found;
		Registry.GetAssetsByClass(UStaticMesh::StaticClass()->GetClassPathName(), Found);
		TMap<FString, FString> Index;
		for (const FAssetData& Data : Found)
		{
			const FString AssetName = Data.AssetName.ToString();
			if (!Index.Contains(AssetName) || Data.PackagePath.ToString().StartsWith(TEXT("/Game/Rim3D")))
			{
				Index.Add(AssetName, Data.GetObjectPathString());
			}
		}
		return Index;
	}

	/** Where a kind's mesh was found before, empty for nowhere: looking through the whole project once is enough. */
	TMap<FString, FString>& ProcDressFound()
	{
		static TMap<FString, FString> Found;
		return Found;
	}

	UStaticMesh* ProcDressFindMesh(const std::string& Name, const std::string& Path)
	{
		const FString N = UTF8_TO_TCHAR(Name.c_str());
		if (const FString* const Known = ProcDressFound().Find(N))
		{
			return Known->IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, **Known, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		UStaticMesh* Mesh = nullptr;
		FString Listed = UTF8_TO_TCHAR(Path.c_str());
		if (!Listed.IsEmpty())
		{
			// "/Game/A/SM_B" is the package; the object inside has the same name.
			if (!Listed.Contains(TEXT(".")))
			{
				Listed += TEXT(".") + FPaths::GetBaseFilename(Listed);
			}
			Mesh = LoadObject<UStaticMesh>(nullptr, *Listed, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (!Mesh)
		{
			static const TMap<FString, FString> Index = ProcDressMeshIndex();
			for (const FString& Key : {TEXT("SM_") + N, N})
			{
				if (const FString* const At = Index.Find(Key))
				{
					Mesh = LoadObject<UStaticMesh>(nullptr, **At, nullptr, LOAD_NoWarn | LOAD_Quiet);
					break;
				}
			}
		}
		ProcDressFound().Add(N, Mesh ? Mesh->GetPathName() : FString());
		return Mesh;
	}
}

void UProcDressSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UProcDressSubsystem::Deinitialize()
{
	Reset();
	Super::Deinitialize();
}

bool UProcDressSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UProcDressSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UProcDressSubsystem, STATGROUP_Tickables);
}

void UProcDressSubsystem::Reset()
{
	if (Holder)
	{
		// Stays to be seen from a joined tile.
		JoinedPictures::Leave(Holder, BuiltGeneration, Stage == EProcStage::Done ? JoinedPictures::EKind::Dress : JoinedPictures::EKind::DressHalfDone);
		Holder = nullptr;
	}
	Regions.Reset();
	RegionsX = 0;
	RegionsY = 0;
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	BuiltEnable = -1;
	MeshOfModel.Reset();
	RockMade.Reset();
	Overhead.Reset();
	PlantFirst = 0;
	Stats = FProcDressStats();
	Stage = EProcStage::Done;
	Cursor = 0;
	ModelUsed.Reset();
	RegionOrder.Reset();
	Work = FRegionWork();
	ModelsComing = 0;
	ModelsAbsent = 0;
	++LoadSerial;
	MissingKinds.Reset();
	Sites = nullptr;
	SitesSeed = 0;
}

void UProcDressSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("proc dress");
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (Sim && !Sim->procgen())
	{
		Sim = nullptr;  // a map the generators left alone
	}
	const int32 Enable = GProcDressEnable.GetValueOnGameThread();
	if (!Sim || Enable == 0)
	{
		if (Holder)
		{
			Reset();
		}
		BuiltEnable = Enable;
		return;
	}
	if (!Holder || Sim != BuiltSim || Source->GetSimGeneration() != BuiltGeneration || Enable != BuiltEnable)
	{
		// The terrain works out what every spot is like (the plant library's climate); wait for it.
		const UTerrainSubsystem* Ground = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr;
		uint64 Ignored = 0;
		if (Ground && (!Ground->IsBuilt() || (!Ground->GetPlantLibrary().empty() && !Ground->FindPlantSites(Sim, Ignored))))
		{
			return;
		}
		// Seen over the line, or just walked onto: the player is on the move, so a little every frame. Else it is a new game.
		const bool bOnTheMove = Source->IsLookingBeyond() ||
			(Source->IsJoined() && Source->GetLastCrossing().FromGeneration >= 0 && Source->GetLastCrossing().FromGeneration + 1 == Source->GetSimGeneration());
		if (!bOnTheMove)
		{
			RebuildAll();
			return;
		}
		BeginBuild();
	}
	Sites = FindSites(SitesSeed);
	ShowOverhead(false);
	if (Stage != EProcStage::Done)
	{
		const double Least = FMath::Max(0.5, static_cast<double>(GProcDressStepMs.GetValueOnGameThread()));
		WorkOn(Sim->procgen()->dress(), FMath::Clamp(static_cast<double>(DeltaTime) * 250.0, Least, Least * 3.0));
		return;
	}
	// A chunk the sim changed (a tree felled, a wall down, rock dug out) redraws its region, one a frame.
	const colony::ProcDress& Dress = Sim->procgen()->dress();
	for (int32 RY = 0; RY < RegionsY; ++RY)
	{
		for (int32 RX = 0; RX < RegionsX; ++RX)
		{
			if (RegionChanged(Dress, RX, RY))
			{
				BuildRegion(Dress, RX, RY);
				Stats.RegionRebuilds += 1;
				return;
			}
		}
	}
}

bool UProcDressSubsystem::IsCatchingUp() const
{
	const USimSubsystem* const Source = Bridge.Get();
	const colony::Sim* const Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || !Sim->procgen() || GProcDressEnable.GetValueOnGameThread() == 0)
	{
		return false;
	}
	return !IsBuilt() || BuiltSim != Sim || BuiltGeneration != Source->GetSimGeneration();
}

const colony::PlantSites* UProcDressSubsystem::FindSites(uint64& OutSeed) const
{
	const UTerrainSubsystem* const Ground = Terrain.Get();
	if (!Ground || Ground->GetPlantLibrary().empty() || !Bridge.IsValid() || Bridge->GetSim() != BuiltSim)
	{
		return nullptr;
	}
	if (const colony::PlantSites* const Own = Ground->FindPlantSites(BuiltSim, OutSeed))
	{
		return Own->empty() ? nullptr : Own;
	}
	return nullptr;
}

bool UProcDressSubsystem::StepBuild(const colony::ProcDress& Dress, bool bWait)
{
	switch (Stage)
	{
	case EProcStage::Meshes:
	{
		const std::vector<std::string>& Names = Dress.kindNames();
		if (Cursor < static_cast<int32>(Names.size()))
		{
			const size_t I = static_cast<size_t>(Cursor++);
			UStaticMesh* const Mesh = ProcDressFindMesh(Names[I], Dress.meshPaths()[I]);
			Meshes.Add(Mesh);
			if (Mesh)
			{
				Stats.KindsWithMesh += 1;
			}
			else
			{
				MissingKinds += TEXT(" ") + FString(UTF8_TO_TCHAR(Names[I].c_str()));
			}
			return true;
		}
		if (!MissingKinds.IsEmpty())
		{
			UE_LOG(LogProcDress, Log, TEXT("Generated land: kinds with no mesh yet, skipped:%s"), *MissingKinds);
		}
		PlantFirst = Meshes.Num();
		Cursor = 0;
		Stage = EProcStage::Scan;
		return true;
	}
	case EProcStage::Scan:
	{
		const int32 Chunks = Dress.chunksX() * Dress.chunksY();
		if (Sites && Cursor < Chunks)
		{
			const colony::PlantLibrary& Library = Terrain->GetPlantLibrary();
			ModelUsed.SetNumZeroed(static_cast<int32>(Library.models().size()));
			for (const colony::ProcPiece& Piece : Dress.chunk(Cursor % Dress.chunksX(), Cursor / Dress.chunksX()))
			{
				if (const colony::PlantPick Pick = colony::dressPick(Library, *Sites, Piece, SitesSeed); Pick.valid())
				{
					ModelUsed[Pick.model] = true;
				}
			}
			++Cursor;
			return true;
		}
		MeshOfModel.Init(-1, ModelUsed.Num());
		Cursor = 0;
		Stage = EProcStage::Load;
		return true;
	}
	case EProcStage::Load:
	{
		while (Cursor < ModelUsed.Num())
		{
			const int32 Model = Cursor++;
			if (ModelUsed[Model])
			{
				AskForPlantModel(Model, bWait);
				return true;
			}
		}
		if (ModelsComing > 0)
		{
			return false;
		}
#if WITH_EDITOR
		for (int32 I = bWait ? Meshes.Num() : 0; I < Meshes.Num(); ++I)
		{
			if (Meshes[I] && Meshes[I]->IsCompiling())
			{
				return false;  // asking it for its size now would wait for it
			}
		}
#endif
		if (ModelUsed.Num() > 0)
		{
			UE_LOG(LogProcDress, Log, TEXT("Generated land: %d plant library models for vines, trunk plants, logs and litter, %d missing"), Stats.PlantModels, ModelsAbsent);
		}
		FinishMeshes();
		OrderRegions();
		Cursor = 0;
		Stage = EProcStage::Regions;
		return true;
	}
	case EProcStage::Regions:
		if (Work.Region >= 0 && DrawNextKind(Work))
		{
			return true;
		}
		if (Cursor < RegionOrder.Num())
		{
			const int32 Next = RegionOrder[Cursor++];
			GatherRegion(Dress, Next % RegionsX, Next / RegionsX, Work);
			return true;
		}
		Work = FRegionWork();
		Stage = EProcStage::Done;
		UE_LOG(LogProcDress, Log, TEXT("Generated land: %lld pieces in %d regions, %d of %d meshes found, %lld skipped, %.1f ms in %d frames, %.1f ms at most in one go"),
			Stats.Instances, Stats.Regions, Stats.KindsWithMesh, Stats.Kinds, Stats.Skipped, Stats.FullBuildMs, Stats.BuildFrames, Stats.SlowestStepMs);
		return true;
	default:
		return false;
	}
}

void UProcDressSubsystem::WorkOn(const colony::ProcDress& Dress, double BudgetMs)
{
	const bool bToTheEnd = BudgetMs <= 0.0;
	const double Start = FPlatformTime::Seconds();
	double Spent = 0.0;
	Stats.BuildFrames += 1;
	while (Stage != EProcStage::Done && (bToTheEnd || Spent < BudgetMs))
	{
		const bool bWorked = StepBuild(Dress, bToTheEnd);
		const double Now = (FPlatformTime::Seconds() - Start) * 1000.0;
		Stats.SlowestStepMs = FMath::Max(Stats.SlowestStepMs, Now - Spent);
		Stats.FullBuildMs += Now - Spent;
		Spent = Now;
		if (!bWorked)
		{
			break;
		}
	}
}

void UProcDressSubsystem::AskForPlantModel(int32 Model, bool bWait)
{
	const FString Name = UTF8_TO_TCHAR(Terrain->GetPlantLibrary().models()[static_cast<size_t>(Model)].mesh.c_str());
	const FString Package = TEXT("/Game/Rim3D/Generated/Plants/") + Name;
	const FString Path = Package + TEXT(".") + Name;
	const auto Take = [this, Model](UStaticMesh* Mesh)
	{
		if (Mesh)
		{
			MeshOfModel[Model] = Meshes.Add(Mesh);
			Stats.PlantModels += 1;
		}
		else
		{
			ModelsAbsent += 1;
		}
	};
	UStaticMesh* const Here = FindObject<UStaticMesh>(nullptr, *Path);
	if (Here || bWait)
	{
		Take(Here ? Here : LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
		return;
	}
	if (!FPackageName::DoesPackageExist(Package))
	{
		Take(nullptr);
		return;
	}
	ModelsComing += 1;
	LoadPackageAsync(Package, FLoadPackageAsyncDelegate::CreateWeakLambda(this,
		[this, Take, Path, Serial = LoadSerial](const auto&...)
		{
			if (Serial == LoadSerial)
			{
				ModelsComing -= 1;
				Take(FindObject<UStaticMesh>(nullptr, *Path));
			}
		}));
}

void UProcDressSubsystem::FinishMeshes()
{
	const std::vector<std::string>& Names = BuiltSim->procgen()->dress().kindNames();
	RockMade.Init(false, Meshes.Num());
	Overhead.Init(false, Meshes.Num());
	for (int32 Kind = 0; Kind < PlantFirst; ++Kind)
	{
		RockMade[Kind] = ProcDressOnRock(Meshes[Kind]);
		const FString Name = UTF8_TO_TCHAR(Names[static_cast<size_t>(Kind)].c_str());
		Overhead[Kind] = Name.StartsWith(TEXT("Cave_Ceiling")) || Name.StartsWith(TEXT("Cave_Stalactite")) || Name == TEXT("Cave_Straws");
	}
}

void UProcDressSubsystem::OrderRegions()
{
	const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : BuiltOrigin;
	const double RegionCm = ProcDressRegionChunks * static_cast<double>(colony::ProcDress::kChunk) * 100.0;
	const FVector2D At((Eye.X - BuiltOrigin.X) / RegionCm - 0.5, (Eye.Y - BuiltOrigin.Y) / RegionCm - 0.5);
	RegionOrder.Reset();
	for (int32 K = 0; K < Regions.Num(); ++K)
	{
		RegionOrder.Add(K);
	}
	const auto Far = [this, At](int32 K) { return FVector2D::DistSquared(At, FVector2D(K % RegionsX, K / RegionsX)); };
	RegionOrder.Sort([&Far](int32 A, int32 B) { return Far(A) != Far(B) ? Far(A) < Far(B) : A < B; });
}

int32 UProcDressSubsystem::PlantPiece(const colony::ProcPiece& Piece, FTransform& Out) const
{
	const UTerrainSubsystem* Ground = Terrain.Get();
	if (!Ground || !Sites || !Bridge.IsValid() || Bridge->GetSim() != BuiltSim || BuiltSim == nullptr || MeshOfModel.IsEmpty() || Piece.draw == 0)
	{
		return -1;
	}
	const colony::PlantLibrary& Library = Ground->GetPlantLibrary();
	const colony::PlantPick Pick = colony::dressPick(Library, *Sites, Piece, SitesSeed);
	if (!Pick.valid() || !MeshOfModel.IsValidIndex(Pick.model) || MeshOfModel[Pick.model] < 0)
	{
		return -1;
	}
	const int32 Kind = MeshOfModel[Pick.model];
	const colony::PlantModel& Model = Library.models()[static_cast<size_t>(Pick.model)];
	const FBox Box = Meshes[Kind]->GetBounds().GetBox();
	// Models are at their natural size: a fifth larger or smaller, never the generator's own scale for its own pieces.
	const double Size = 0.8 + 0.4 * static_cast<double>(Piece.tint) / 255.0;
	double Tall = Size;
	double Yaw = static_cast<double>(Piece.yawDeg);
	double Z = static_cast<double>(Piece.z);
	switch (Piece.attach)
	{
	case colony::PlantAttach::CanopyHang:
		// Its origin is where it hangs from. It reaches down as far as the generator found room.
		Z += static_cast<double>(Piece.reach);
		Tall = FMath::Clamp(static_cast<double>(Piece.reach) / FMath::Max(static_cast<double>(Model.heightM), 0.1), 0.6, 1.7);
		break;
	case colony::PlantAttach::TrunkSide:
	case colony::PlantAttach::TrunkBase:
		// The model looks away from the bark along the side it reaches furthest to; the piece's yaw is that way on the map.
		Yaw += Box.Max.Y >= -Box.Min.Y ? -90.0 : 90.0;
		if (Model.heightM > 1.0f)
		{
			// A climber starts at the ground, however high the generator hung it.
			Z = static_cast<double>(BuiltSim->map().heightAt(Piece.x, Piece.y)) - 0.05;
		}
		break;
	default:
		break;
	}
	const bool bMirror = (Piece.flags & 1u) != 0;
	Out = FTransform(FRotator(0.0, Yaw, 0.0), FVector(Piece.x * 100.0, Piece.y * 100.0, Z * 100.0), FVector(bMirror ? -Size : Size, Size, Tall));
	return Kind;
}

void UProcDressSubsystem::RebuildAll()
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !Source->GetSim()->procgen() || !GetWorld())
	{
		return;
	}
	BeginBuild();
	Sites = FindSites(SitesSeed);
	WorkOn(BuiltSim->procgen()->dress(), 0.0);
}

void UProcDressSubsystem::BeginBuild()
{
	Reset();
	const USimSubsystem* const Source = Bridge.Get();
	const colony::Sim& Sim = *Source->GetSim();
	BuiltSim = &Sim;
	BuiltGeneration = Source->GetSimGeneration();
	BuiltEnable = GProcDressEnable.GetValueOnGameThread();
	BuiltOrigin = Source->GetWorldOrigin();
	const colony::ProcDress& Dress = Sim.procgen()->dress();

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("ProcDressRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("ProcDress"));
#endif
	Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	Meshes.Reset();
	Stats.Kinds = static_cast<int32>(Dress.kindNames().size());
	RegionsX = (Dress.chunksX() + ProcDressRegionChunks - 1) / ProcDressRegionChunks;
	RegionsY = (Dress.chunksY() + ProcDressRegionChunks - 1) / ProcDressRegionChunks;
	Regions.SetNum(RegionsX * RegionsY);
	Stage = EProcStage::Meshes;
	ShowOverhead(true);
}

void UProcDressSubsystem::ShowOverhead(bool bForce)
{
	const UTerrainSubsystem* Ground = Terrain.Get();
	const bool bShow = !Ground || !Ground->IsBuilt() || Ground->AreRoofsShown();
	if (!bForce && bShow == bOverheadShown)
	{
		return;
	}
	bOverheadShown = bShow;
	for (const FProcRegion& Region : Regions)
	{
		for (int32 Kind = 0; Kind < Region.Components.Num(); ++Kind)
		{
			if (Region.Components[Kind] && Overhead[Kind])
			{
				Region.Components[Kind]->SetHiddenInGame(!bShow);
			}
		}
	}
}

bool UProcDressSubsystem::RegionChanged(const colony::ProcDress& Dress, int32 RX, int32 RY) const
{
	const FProcRegion& Region = Regions[RY * RegionsX + RX];
	int32 I = 0;
	for (int32 CY = RY * ProcDressRegionChunks; CY < FMath::Min(Dress.chunksY(), (RY + 1) * ProcDressRegionChunks); ++CY)
	{
		for (int32 CX = RX * ProcDressRegionChunks; CX < FMath::Min(Dress.chunksX(), (RX + 1) * ProcDressRegionChunks); ++CX)
		{
			if (!Region.Versions.IsValidIndex(I) || Region.Versions[I] != Dress.chunkVersion(CX, CY))
			{
				return true;
			}
			++I;
		}
	}
	return false;
}

void UProcDressSubsystem::BuildRegion(const colony::ProcDress& Dress, int32 RX, int32 RY)
{
	FRegionWork Now;
	GatherRegion(Dress, RX, RY, Now);
	while (DrawNextKind(Now))
	{
	}
}

void UProcDressSubsystem::GatherRegion(const colony::ProcDress& Dress, int32 RX, int32 RY, FRegionWork& Out)
{
	FProcRegion& Region = Regions[RY * RegionsX + RX];
	if (Region.Instances > 0)
	{
		Stats.Regions -= 1;
	}
	Stats.Instances -= Region.Instances;
	Region.Components.SetNumZeroed(Meshes.Num());
	Region.Drawn.SetNumZeroed(Meshes.Num());
	Region.Versions.Reset();
	Region.Instances = 0;

	const std::array<float, 4> RockLook = BuiltSim ? BuiltSim->terrainDress().rockLook() : std::array<float, 4>{0.3f, 0.3f, 0.3f, 0.0f};
	const float WaterM = BuiltSim ? BuiltSim->map().waterTable() : 0.0f;
	const float WaterZ = FMath::IsFinite(WaterM) ? static_cast<float>(BuiltOrigin.Z) + WaterM * 100.0f : -1.0e6f;
	Out = FRegionWork();
	Out.Region = RY * RegionsX + RX;
	TArray<TArray<FTransform>>& ByKind = Out.ByKind;
	TArray<TArray<float>>& LookByKind = Out.LookByKind;
	ByKind.SetNum(Meshes.Num());
	LookByKind.SetNum(Meshes.Num());
	for (int32 CY = RY * ProcDressRegionChunks; CY < FMath::Min(Dress.chunksY(), (RY + 1) * ProcDressRegionChunks); ++CY)
	{
		for (int32 CX = RX * ProcDressRegionChunks; CX < FMath::Min(Dress.chunksX(), (RX + 1) * ProcDressRegionChunks); ++CX)
		{
			Region.Versions.Add(Dress.chunkVersion(CX, CY));
			for (const colony::ProcPiece& Piece : Dress.chunk(CX, CY))
			{
				int32 Kind = static_cast<int32>(Piece.kind);
				FTransform Plant;
				const int32 PlantKind = PlantPiece(Piece, Plant);
				if (PlantKind >= 0)
				{
					Kind = PlantKind;
				}
				else if (Kind >= PlantFirst)
				{
					Kind = -1;
				}
				if (!Meshes.IsValidIndex(Kind) || !Meshes[Kind])
				{
					Stats.Skipped += 1;
					continue;
				}
				// The sim's frame is the map's (x, y in metres, z up), the same axes the terrain is drawn on.
				const double MirrorX = (Piece.flags & 1u) != 0 ? -1.0 : 1.0;
				const double FlipY = ProcDressFlipsY(Meshes[Kind]) ? -1.0 : 1.0;
				const FVector Scale(Piece.sx * MirrorX, Piece.sy * FlipY, Piece.sz);
				// Lean about the piece's own X, roll about its Y, then the turn about Z (the sim's order).
				const FQuat Turn = FQuat(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Piece.yawDeg))) *
					FQuat(FVector::RightVector, FMath::DegreesToRadians(static_cast<double>(Piece.rollDeg))) *
					FQuat(FVector::ForwardVector, FMath::DegreesToRadians(static_cast<double>(Piece.leanDeg)));
				const FVector At(Piece.x * 100.0, Piece.y * 100.0, Piece.z * 100.0);
				Region.Instances += 1;
				ByKind[Kind].Add(PlantKind >= 0 ? Plant : FTransform(Turn, At, Scale));
				LookByKind[Kind].Add(static_cast<float>(Piece.moss) / 255.0f);
				LookByKind[Kind].Add(static_cast<float>(Piece.wet) / 255.0f);
				if (RockMade[Kind])
				{
					const bool bUnderground = Dress.kindNames()[Piece.kind].rfind("Cave_", 0) == 0;
					const float Zero = bUnderground ? static_cast<float>(BuiltOrigin.Z) + Piece.z * 100.0f - ProcDressDryCm : WaterZ;
					LookByKind[Kind].Append({RockLook[0], RockLook[1], RockLook[2], RockLook[3], Zero});
				}
				else
				{
					LookByKind[Kind].Append({static_cast<float>(Piece.weather) / 255.0f, static_cast<float>(Piece.tint) / 255.0f});
				}
			}
		}
	}

	Stats.Instances += Region.Instances;
	if (Region.Instances > 0)
	{
		Stats.Regions += 1;
	}
}

bool UProcDressSubsystem::DrawNextKind(FRegionWork& Next)
{
	FProcRegion& Region = Regions[Next.Region];
	const TArray<TArray<FTransform>>& ByKind = Next.ByKind;
	const TArray<TArray<float>>& LookByKind = Next.LookByKind;
	const float CullCm = GProcDressCullM.GetValueOnGameThread() * 100.0f;
	while (Next.Kind < Next.ByKind.Num())
	{
		const int32 Kind = Next.Kind++;
		// Digging one more metre redraws the rock kinds only, not the forest of the same region.
		uint32 Now = 0;
		if (ByKind[Kind].Num() > 0)
		{
			for (const FTransform& One : ByKind[Kind])
			{
				const FVector At = One.GetTranslation();
				const FVector Size = One.GetScale3D();
				const FQuat Turn = One.GetRotation();
				const double Values[10] = {At.X, At.Y, At.Z, Size.X, Size.Y, Size.Z, Turn.X, Turn.Y, Turn.Z, Turn.W};
				Now = FCrc::MemCrc32(Values, sizeof(Values), Now);
			}
			Now = FMath::Max(1u, FCrc::MemCrc32(LookByKind[Kind].GetData(), LookByKind[Kind].Num() * sizeof(float), Now));
		}
		if (Region.Drawn[Kind] == Now)
		{
			continue;
		}
		Region.Drawn[Kind] = Now;
		if (Region.Components[Kind])
		{
			Region.Components[Kind]->DestroyComponent();
			Region.Components[Kind] = nullptr;
		}
		if (Now == 0)
		{
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(Holder);
		Component->SetupAttachment(Holder->GetRootComponent());
		Component->SetStaticMesh(Meshes[Kind]);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->bAffectDistanceFieldLighting = false;
		// A leaf or a mushroom is gone from sight long before a fallen trunk: 90 times the mesh's size, 25 m at least.
		const float SizeCm = Meshes[Kind]->GetBounds().SphereRadius * 2.0f;
		if (CullCm > 0.0f)
		{
			const float KindCullCm = FMath::Clamp(SizeCm * 90.0f, 2500.0f, FMath::Max(2500.0f, CullCm));
			Component->SetCullDistances(static_cast<int32>(KindCullCm * 0.8f), static_cast<int32>(KindCullCm));
		}
		Component->SetCastShadow(SizeCm > 35.0f);
		if (const float WindCm = GProcDressWindM.GetValueOnGameThread() * 100.0f; Kind >= PlantFirst && WindCm > 0.0f)
		{
			Component->SetWorldPositionOffsetDisableDistance(static_cast<int32>(WindCm));
		}
		if (Overhead[Kind])
		{
			Component->bCastHiddenShadow = true;
			Component->bAffectIndirectLightingWhileHidden = true;
			Component->SetHiddenInGame(!bOverheadShown);
		}
		const int32 Floats = RockMade[Kind] ? ProcDressRockFloats : ProcDressLookFloats;
		Component->SetNumCustomDataFloats(Floats);
		Component->RegisterComponent();
		const TArray<int32> Added = Component->AddInstances(ByKind[Kind], true, false, false);
		const TArray<float>& Look = LookByKind[Kind];
		for (int32 I = 0; I < Added.Num(); ++I)
		{
			Component->SetCustomData(Added[I], TArrayView<const float>(Look.GetData() + I * Floats, Floats), false);
		}
		Component->MarkRenderStateDirty();
		Region.Components[Kind] = Component;
		return true;
	}
	return false;
}
