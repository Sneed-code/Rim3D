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
#include "Modules/ModuleManager.h"

#include "SimSubsystem.h"

#include "ColonySim/ProcDress.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Sim.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogProcDress, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GProcDressEnable(TEXT("ProcDress.Enable"), 1, TEXT("Draw the vines, logs, rubble and cave pieces of the generated land (docs/design/procgen.md)."));
	TAutoConsoleVariable<float> GProcDressCullM(TEXT("ProcDress.CullM"), 600.0f, TEXT("The biggest pieces fade out past this many metres; smaller ones sooner, by their size (0: never)."));

	constexpr int32 ProcDressRegionChunks = 4;  // a region is 4 x 4 sim chunks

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
	Stats = FProcDressStats();
}

void UProcDressSubsystem::Tick(float DeltaTime)
{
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
		RebuildAll();
		return;
	}
	// A chunk the sim changed (a tree felled, a wall down) redraws its region, one a frame.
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
	Stats.FullBuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogProcDress, Log, TEXT("Generated land: %lld pieces in %d regions, %d of %d meshes found, %lld skipped, %.1f ms"), Stats.Instances, Stats.Regions,
		Stats.KindsWithMesh, Stats.Kinds, Stats.Skipped, Stats.FullBuildMs);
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
	for (UInstancedStaticMeshComponent* Old : Region.Components)
	{
		if (Old)
		{
			Old->DestroyComponent();
		}
	}
	if (Region.Instances > 0)
	{
		Stats.Regions -= 1;
	}
	Stats.Instances -= Region.Instances;
	Region.Components.Init(nullptr, Meshes.Num());
	Region.Versions.Reset();
	Region.Instances = 0;

	TArray<TArray<FTransform>> ByKind;
	TArray<TArray<float>> LookByKind;  // four floats a piece: moss, wet, weather, tint (per-instance custom data 0 to 3)
	ByKind.SetNum(Meshes.Num());
	LookByKind.SetNum(Meshes.Num());
	for (int32 CY = RY * ProcDressRegionChunks; CY < FMath::Min(Dress.chunksY(), (RY + 1) * ProcDressRegionChunks); ++CY)
	{
		for (int32 CX = RX * ProcDressRegionChunks; CX < FMath::Min(Dress.chunksX(), (RX + 1) * ProcDressRegionChunks); ++CX)
		{
			Region.Versions.Add(Dress.chunkVersion(CX, CY));
			for (const colony::ProcPiece& Piece : Dress.chunk(CX, CY))
			{
				const int32 Kind = static_cast<int32>(Piece.kind);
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
				ByKind[Kind].Add(FTransform(Turn, At, Scale));
				LookByKind[Kind].Add(static_cast<float>(Piece.moss) / 255.0f);
				LookByKind[Kind].Add(static_cast<float>(Piece.wet) / 255.0f);
				LookByKind[Kind].Add(static_cast<float>(Piece.weather) / 255.0f);
				LookByKind[Kind].Add(static_cast<float>(Piece.tint) / 255.0f);
			}
		}
	}

	const float CullCm = GProcDressCullM.GetValueOnGameThread() * 100.0f;
	for (int32 Kind = 0; Kind < ByKind.Num(); ++Kind)
	{
		if (ByKind[Kind].Num() == 0)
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
		Component->SetNumCustomDataFloats(4);
		Component->RegisterComponent();
		const TArray<int32> Added = Component->AddInstances(ByKind[Kind], true, false, false);
		const TArray<float>& Look = LookByKind[Kind];
		for (int32 I = 0; I < Added.Num(); ++I)
		{
			Component->SetCustomData(Added[I], TArrayView<const float>(Look.GetData() + I * 4, 4), false);
		}
		Component->MarkRenderStateDirty();
		Region.Components[Kind] = Component;
		Region.Instances += ByKind[Kind].Num();
	}
	Stats.Instances += Region.Instances;
	if (Region.Instances > 0)
	{
		Stats.Regions += 1;
	}
}
