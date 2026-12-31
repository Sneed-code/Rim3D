#include "ProcDressSubsystem.h"

#include "JoinedPictures.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Crc.h"
#include "Modules/ModuleManager.h"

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

	/** Every static mesh in the project by asset name, our own first, for kinds whose listed path is not there. */
	TMap<FString, FAssetData> ProcDressMeshIndex()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Found;
		Registry.GetAssetsByClass(UStaticMesh::StaticClass()->GetClassPathName(), Found);
		TMap<FString, FAssetData> Index;
		for (const FAssetData& Data : Found)
		{
			const FString AssetName = Data.AssetName.ToString();
			if (!Index.Contains(AssetName) || Data.PackagePath.ToString().StartsWith(TEXT("/Game/Rim3D")))
			{
				Index.Add(AssetName, Data);
			}
		}
		return Index;
	}

	UStaticMesh* ProcDressFindMesh(const std::string& Name, const std::string& Path, const TMap<FString, FAssetData>& Index)
	{
		FString Listed = UTF8_TO_TCHAR(Path.c_str());
		if (!Listed.IsEmpty())
		{
			// "/Game/A/SM_B" is the package; the object inside has the same name.
			if (!Listed.Contains(TEXT(".")))
			{
				Listed += TEXT(".") + FPaths::GetBaseFilename(Listed);
			}
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Listed, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Mesh;
			}
		}
		const FString N = UTF8_TO_TCHAR(Name.c_str());
		for (const FString& Key : {TEXT("SM_") + N, N})
		{
			if (const FAssetData* Data = Index.Find(Key))
			{
				return Cast<UStaticMesh>(Data->GetAsset());
			}
		}
		return nullptr;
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
		JoinedPictures::Leave(Holder, BuiltGeneration);  // stays to be seen from a joined tile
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
		if (Ground && !Ground->IsBuilt())
		{
			return;
		}
		RebuildAll();
		return;
	}
	ShowOverhead(false);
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

void UProcDressSubsystem::LoadMeshes(const colony::ProcDress& Dress)
{
	const std::vector<std::string>& Names = Dress.kindNames();
	const std::vector<std::string>& Paths = Dress.meshPaths();
	Meshes.Reset();
	Stats.Kinds = static_cast<int32>(Names.size());
	Stats.KindsWithMesh = 0;
	const TMap<FString, FAssetData> Index = ProcDressMeshIndex();
	FString Missing;
	for (size_t I = 0; I < Names.size(); ++I)
	{
		UStaticMesh* Mesh = ProcDressFindMesh(Names[I], Paths[I], Index);
		Meshes.Add(Mesh);
		if (Mesh)
		{
			Stats.KindsWithMesh += 1;
		}
		else
		{
			Missing += TEXT(" ") + FString(UTF8_TO_TCHAR(Names[I].c_str()));
		}
	}
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogProcDress, Log, TEXT("Generated land: kinds with no mesh yet, skipped:%s"), *Missing);
	}
}

void UProcDressSubsystem::LoadPlantModels(const colony::ProcDress& Dress)
{
	PlantFirst = Meshes.Num();
	MeshOfModel.Reset();
	const UTerrainSubsystem* Ground = Terrain.Get();
	if (!Ground || Ground->GetPlantLibrary().empty() || Ground->GetPlantSites().empty())
	{
		return;
	}
	const colony::PlantLibrary& Library = Ground->GetPlantLibrary();
	TArray<bool> Used;
	Used.Init(false, static_cast<int32>(Library.models().size()));
	for (int32 CY = 0; CY < Dress.chunksY(); ++CY)
	{
		for (int32 CX = 0; CX < Dress.chunksX(); ++CX)
		{
			for (const colony::ProcPiece& Piece : Dress.chunk(CX, CY))
			{
				if (const colony::PlantPick Pick = colony::dressPick(Library, Ground->GetPlantSites(), Piece, Ground->GetPlantLibrarySeed()); Pick.valid())
				{
					Used[Pick.model] = true;
				}
			}
		}
	}
	MeshOfModel.Init(-1, Used.Num());
	int32 Absent = 0;
	for (int32 Model = 0; Model < Used.Num(); ++Model)
	{
		if (!Used[Model])
		{
			continue;
		}
		const FString Name = UTF8_TO_TCHAR(Library.models()[static_cast<size_t>(Model)].mesh.c_str());
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Plants/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Mesh)
		{
			MeshOfModel[Model] = Meshes.Add(Mesh);
			Stats.PlantModels += 1;
		}
		else
		{
			++Absent;
		}
	}
	UE_LOG(LogProcDress, Log, TEXT("Generated land: %d plant library models for vines, trunk plants, logs and litter, %d missing"), Stats.PlantModels, Absent);
}

int32 UProcDressSubsystem::PlantPiece(const colony::ProcPiece& Piece, FTransform& Out) const
{
	const UTerrainSubsystem* Ground = Terrain.Get();
	if (!Ground || !Bridge.IsValid() || Bridge->GetSim() != BuiltSim || BuiltSim == nullptr || MeshOfModel.IsEmpty() || Piece.draw == 0)
	{
		return -1;
	}
	const colony::PlantLibrary& Library = Ground->GetPlantLibrary();
	const colony::PlantPick Pick = colony::dressPick(Library, Ground->GetPlantSites(), Piece, Ground->GetPlantLibrarySeed());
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
	Reset();
	const double Start = FPlatformTime::Seconds();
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
	LoadMeshes(Dress);
	Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	LoadPlantModels(Dress);
	RockMade.Init(false, Meshes.Num());
	Overhead.Init(false, Meshes.Num());
	for (int32 Kind = 0; Kind < Meshes.Num(); ++Kind)
	{
		RockMade[Kind] = Kind < PlantFirst && ProcDressOnRock(Meshes[Kind]);
		const FString Name = Kind < PlantFirst ? FString(UTF8_TO_TCHAR(Dress.kindNames()[static_cast<size_t>(Kind)].c_str())) : FString();
		Overhead[Kind] = Name.StartsWith(TEXT("Cave_Ceiling")) || Name.StartsWith(TEXT("Cave_Stalactite")) || Name == TEXT("Cave_Straws");
	}
	RegionsX = (Dress.chunksX() + ProcDressRegionChunks - 1) / ProcDressRegionChunks;
	RegionsY = (Dress.chunksY() + ProcDressRegionChunks - 1) / ProcDressRegionChunks;
	Regions.SetNum(RegionsX * RegionsY);
	for (int32 RY = 0; RY < RegionsY; ++RY)
	{
		for (int32 RX = 0; RX < RegionsX; ++RX)
		{
			BuildRegion(Dress, RX, RY);
		}
	}
	ShowOverhead(true);
	Stats.FullBuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogProcDress, Log, TEXT("Generated land: %lld pieces in %d regions, %d of %d meshes found, %lld skipped, %.1f ms"), Stats.Instances, Stats.Regions,
		Stats.KindsWithMesh, Stats.Kinds, Stats.Skipped, Stats.FullBuildMs);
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
	TArray<TArray<FTransform>> ByKind;
	TArray<TArray<float>> LookByKind;  // ProcDressLookFloats a piece, or ProcDressRockFloats (per-instance custom data)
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

	const float CullCm = GProcDressCullM.GetValueOnGameThread() * 100.0f;
	for (int32 Kind = 0; Kind < ByKind.Num(); ++Kind)
	{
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
		Region.Instances += ByKind[Kind].Num();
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
	}
	Stats.Instances += Region.Instances;
	if (Region.Instances > 0)
	{
		Stats.Regions += 1;
	}
}
