#include "TerrainDressSubsystem.h"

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
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Modules/ModuleManager.h"

#include "FrameCost.h"
#include "SimSubsystem.h"

#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"

#include <array>
#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogTerrainDress, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GDressEnable(TEXT("TerrainDress.Enable"), 1, TEXT("Draw the rock kit the terrain rules lay on the land (docs/design/terrain-rules.md)."));
	TAutoConsoleVariable<int32> GDressFlipY(TEXT("TerrainDress.FlipY"), 1,
		TEXT("1: the kit meshes came through the FBX import with Blender's Y flipped (front faces +Y), so each piece is mirrored back in Y to match the sim's frame."));
	TAutoConsoleVariable<float> GDressCullM(TEXT("TerrainDress.CullM"), 900.0f, TEXT("Kit pieces fade out past this many metres from the camera (0: never)."));

	constexpr int32 DressRegionChunks = 4;  // a region is 4 x 4 sim chunks
	// Per piece: moss, wet, the map's rock colour (linear R, G, B), how far to pull to it, and the water's world height (cm).
	constexpr int32 DressLookFloats = 7;

	FString DressMeshPath(const std::string& Name)
	{
		const FString N = UTF8_TO_TCHAR(Name.c_str());
		return FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *N, *N, *N);
	}

	/**
	 * A kit or prop name to its mesh: a full object path as is, else the rock kit's place, the terrain props' place,
	 * else any static mesh in the project named SM_<Name> or <Name> (reused Megascans, Poly Haven and tree meshes).
	 */
	/** assets/terrain_props.json: each prop kind's mesh ("meshPath"), for kinds that reuse meshes from elsewhere in the project. */
	TMap<FString, FString> DressReadPropPaths(TMap<FString, double>& Heights)
	{
		TMap<FString, FString> Paths;
		FString Text;
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/terrain_props.json"));
		if (!FFileHelper::LoadFileToString(Text, *File))
		{
			return Paths;
		}
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return Paths;
		}
		const TArray<TSharedPtr<FJsonValue>>* Props = nullptr;
		if (Root->TryGetArrayField(TEXT("props"), Props))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Props)
			{
				const TSharedPtr<FJsonObject>* Prop = nullptr;
				FString Kind, MeshPath;
				if (Value->TryGetObject(Prop) && (*Prop)->TryGetStringField(TEXT("kind"), Kind) && (*Prop)->TryGetStringField(TEXT("meshPath"), MeshPath))
				{
					// "/Game/A/SM_B" is the package; the object inside has the same name.
					if (!MeshPath.Contains(TEXT(".")))
					{
						MeshPath += TEXT(".") + FPaths::GetBaseFilename(MeshPath);
					}
					Paths.Add(Kind, MeshPath);
					// "heightM": the piece at scale 1 is this tall, whatever size the mesh was made (reused trees and bushes).
					double HeightM = 0.0;
					if ((*Prop)->TryGetNumberField(TEXT("heightM"), HeightM) && HeightM > 0.0)
					{
						Heights.Add(Kind, HeightM);
					}
				}
			}
		}
		return Paths;
	}

	UStaticMesh* DressFindMesh(const std::string& Name, const TMap<FString, FString>& PropPaths)
	{
		const FString N = UTF8_TO_TCHAR(Name.c_str());
		if (N.StartsWith(TEXT("/")))
		{
			return LoadObject<UStaticMesh>(nullptr, *N, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (const FString* Listed = PropPaths.Find(N))
		{
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, **Listed, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Mesh;
			}
		}
		for (const FString& Path : {DressMeshPath(Name), FString::Printf(TEXT("/Game/Rim3D/Generated/TerrainProps/%s/SM_%s.SM_%s"), *N, *N, *N)})
		{
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Mesh;
			}
		}
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		const FString Prefixed = N.StartsWith(TEXT("SM_")) ? N : TEXT("SM_") + N;
		TArray<FAssetData> Found;
		Registry.GetAssetsByClass(UStaticMesh::StaticClass()->GetClassPathName(), Found);
		const FAssetData* Best = nullptr;
		for (const FAssetData& Data : Found)
		{
			const FString AssetName = Data.AssetName.ToString();
			if (AssetName == Prefixed || AssetName == N)
			{
				// Prefer our own generated copies over third-party originals when both exist.
				if (!Best || Data.PackagePath.ToString().StartsWith(TEXT("/Game/Rim3D")))
				{
					Best = &Data;
				}
			}
		}
		return Best ? Cast<UStaticMesh>(Best->GetAsset()) : nullptr;
	}
}

void UTerrainDressSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UTerrainDressSubsystem::Deinitialize()
{
	Reset();
	Super::Deinitialize();
}

bool UTerrainDressSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTerrainDressSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTerrainDressSubsystem, STATGROUP_Tickables);
}

void UTerrainDressSubsystem::Reset()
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
	Stats = FTerrainDressStats();
}

void UTerrainDressSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("terrain dress");
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const int32 Enable = GDressEnable.GetValueOnGameThread();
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
	// A chunk the sim rebuilt (rock mined out) redraws its region.
	const colony::TerrainDress& Dress = Sim->terrainDress();
	for (int32 RY = 0; RY < RegionsY; ++RY)
	{
		for (int32 RX = 0; RX < RegionsX; ++RX)
		{
			if (RegionChanged(Dress, RX, RY))
			{
				BuildRegion(Dress, RX, RY);
				Stats.RegionRebuilds += 1;
			}
		}
	}
}

void UTerrainDressSubsystem::LoadMeshes(const colony::TerrainDress& Dress)
{
	const std::vector<std::string>& Names = Dress.pieceNames();
	Meshes.Reset();
	MeshScales.Reset();
	MeshPlants.Reset();
	Stats.Kinds = static_cast<int32>(Names.size());
	Stats.KindsWithMesh = 0;
	TMap<FString, double> Heights;
	const TMap<FString, FString> PropPaths = DressReadPropPaths(Heights);
	for (const std::string& Name : Names)
	{
		UStaticMesh* Mesh = DressFindMesh(Name, PropPaths);
		Meshes.Add(Mesh);
		const FString Kind = UTF8_TO_TCHAR(Name.c_str());
		const double* HeightM = Heights.Find(Kind);
		const double MeshCm = Mesh ? Mesh->GetBoundingBox().GetSize().Z : 0.0;
		MeshScales.Add(HeightM && MeshCm > 1.0 ? static_cast<float>(*HeightM * 100.0 / MeshCm) : 1.0f);
		MeshPlants.Add(Kind.StartsWith(TEXT("CliffPlant_")) ? 1 : 0);
		if (Mesh)
		{
			Stats.KindsWithMesh += 1;
		}
		else
		{
			UE_LOG(LogTerrainDress, Warning, TEXT("Terrain dress: no mesh for %s (run the rock-kit and terrain-props art steps); its pieces are skipped"), UTF8_TO_TCHAR(Name.c_str()));
		}
	}
}

void UTerrainDressSubsystem::RebuildAll()
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !GetWorld())
	{
		return;
	}
	Reset();
	const double Start = FPlatformTime::Seconds();
	const colony::Sim& Sim = *Source->GetSim();
	BuiltSim = &Sim;
	BuiltGeneration = Source->GetSimGeneration();
	BuiltEnable = GDressEnable.GetValueOnGameThread();
	BuiltOrigin = Source->GetWorldOrigin();
	const colony::TerrainDress& Dress = Sim.terrainDress();

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("TerrainDressRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("TerrainDress"));
#endif
	LoadMeshes(Dress);
	RegionsX = (Dress.chunksX() + DressRegionChunks - 1) / DressRegionChunks;
	RegionsY = (Dress.chunksY() + DressRegionChunks - 1) / DressRegionChunks;
	Regions.SetNum(RegionsX * RegionsY);
	for (int32 RY = 0; RY < RegionsY; ++RY)
	{
		for (int32 RX = 0; RX < RegionsX; ++RX)
		{
			BuildRegion(Dress, RX, RY);
		}
	}
	Stats.FullBuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogTerrainDress, Log, TEXT("Terrain dress: %lld pieces in %d regions, %d of %d kit meshes found, %lld skipped, %.1f ms"), Stats.Instances, Stats.Regions,
		Stats.KindsWithMesh, Stats.Kinds, Stats.Skipped, Stats.FullBuildMs);
}

bool UTerrainDressSubsystem::RegionChanged(const colony::TerrainDress& Dress, int32 RX, int32 RY) const
{
	const FDressRegion& Region = Regions[RY * RegionsX + RX];
	int32 I = 0;
	for (int32 CY = RY * DressRegionChunks; CY < FMath::Min(Dress.chunksY(), (RY + 1) * DressRegionChunks); ++CY)
	{
		for (int32 CX = RX * DressRegionChunks; CX < FMath::Min(Dress.chunksX(), (RX + 1) * DressRegionChunks); ++CX)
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

void UTerrainDressSubsystem::BuildRegion(const colony::TerrainDress& Dress, int32 RX, int32 RY)
{
	FDressRegion& Region = Regions[RY * RegionsX + RX];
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

	const bool bFlipY = GDressFlipY.GetValueOnGameThread() != 0;
	TArray<TArray<FTransform>> ByKind;
	TArray<TArray<float>> LookByKind;  // DressLookFloats a piece (M_RockPBR's per-instance custom data)
	const std::array<float, 4> RockLook = Dress.rockLook();
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Core = Source ? Source->GetSim() : nullptr;
	const float WaterM = Core ? Core->map().waterTable() : 0.0f;
	const float WaterZ = FMath::IsFinite(WaterM) ? static_cast<float>(BuiltOrigin.Z) + WaterM * 100.0f : -1.0e6f;
	ByKind.SetNum(Meshes.Num());
	LookByKind.SetNum(Meshes.Num());
	for (int32 CY = RY * DressRegionChunks; CY < FMath::Min(Dress.chunksY(), (RY + 1) * DressRegionChunks); ++CY)
	{
		for (int32 CX = RX * DressRegionChunks; CX < FMath::Min(Dress.chunksX(), (RX + 1) * DressRegionChunks); ++CX)
		{
			Region.Versions.Add(Dress.chunkVersion(CX, CY));
			for (const colony::TerrainPiece& Piece : Dress.chunk(CX, CY))
			{
				const int32 Kind = static_cast<int32>(Piece.kind);
				if (!Meshes.IsValidIndex(Kind) || !Meshes[Kind])
				{
					Stats.Skipped += 1;
					continue;
				}
				// The sim's frame is the map's (x, y in metres, z up), the same axes the terrain is drawn on. The kit's local
				// frame is Blender's (front toward -Y); the FBX import flipped its Y, so it is flipped back here, and a
				// mirrored piece (flags bit 0) is flipped in X as well.
				const double MirrorX = (Piece.flags & 1u) != 0 ? -1.0 : 1.0;
				const double FlipY = bFlipY ? -1.0 : 1.0;
				// Plants reuse meshes from elsewhere in the project, made in Unreal's own frame and at their own size.
				const double Fit = MeshScales[Kind];
				const bool bPlant = MeshPlants[Kind] != 0;
				const FVector Scale(Piece.sx * MirrorX * Fit, Piece.sy * (bPlant ? 1.0 : FlipY) * Fit, Piece.sz * Fit);
				// Lean about the piece's own X, then the turn about Z (the sim's order).
				const FQuat Turn = FQuat(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Piece.yawDeg))) *
					FQuat(FVector::ForwardVector, FMath::DegreesToRadians(static_cast<double>(Piece.leanDeg)));
				const FVector At(Piece.x * 100.0, Piece.y * 100.0, Piece.z * 100.0);
				ByKind[Kind].Add(FTransform(Turn, At, Scale));
				LookByKind[Kind].Add(static_cast<float>(Piece.moss) / 255.0f);
				LookByKind[Kind].Add(static_cast<float>(Piece.wet) / 255.0f);
				LookByKind[Kind].Append({RockLook[0], RockLook[1], RockLook[2], RockLook[3], WaterZ});
			}
		}
	}

	const float CullCm = GDressCullM.GetValueOnGameThread() * 100.0f;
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
		if (CullCm > 0.0f)
		{
			Component->SetCullDistances(static_cast<int32>(CullCm * 0.85f), static_cast<int32>(CullCm));
		}
		Component->SetNumCustomDataFloats(DressLookFloats);
		Component->RegisterComponent();
		const TArray<int32> Added = Component->AddInstances(ByKind[Kind], true, false, false);
		const TArray<float>& Look = LookByKind[Kind];
		for (int32 I = 0; I < Added.Num(); ++I)
		{
			Component->SetCustomData(Added[I], TArrayView<const float>(Look.GetData() + I * DressLookFloats, DressLookFloats), false);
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
