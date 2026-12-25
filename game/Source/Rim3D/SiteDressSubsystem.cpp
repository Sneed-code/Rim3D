#include "SiteDressSubsystem.h"

#include "JoinedPictures.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"
#include "WetnessShared.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Containers/ArrayView.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Hash/CityHash.h"
#include "UObject/UObjectGlobals.h"

#include "ColonySim/Floors.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SiteDress.h"
#include "ColonySim/Sites.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/Towns.h"

DEFINE_LOG_CATEGORY_STATIC(LogSiteDress, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GSiteDressOn(TEXT("Sites.Dress"), 1, TEXT("1 draws the dirt and litter, pipes, beams, ceilings and ship skins of places to explore."), ECVF_Default);

	constexpr float SiteDressLookSeconds = 0.5f;
	constexpr float SiteDressNearCm = 6000.0f;    // from the camera to the place's edge
	constexpr float SiteDressLeaveCm = 7500.0f;   // and out again, a little further, so that it does not flicker
	constexpr float SiteDressMarkCullCm = 4500.0f;
	constexpr float SiteDressLitterCullCm = 2500.0f;
	constexpr float SiteDressBigCullCm = 9000.0f;  // pipes, beams, ceilings, a ship's skin: as far as the place is drawn at all
	constexpr float SiteDressTownNearCm = 16000.0f;  // a faction's town is a whole skyline: dressed from further off
	constexpr float SiteDressTownLeaveCm = 19000.0f;
	constexpr float SiteDressTownCullCm = 28000.0f;
	constexpr float SiteDressTownFineCullCm = 7000.0f;    // what hangs on, stands by or runs between houses
	constexpr float SiteDressTownLitterCullCm = 4500.0f;  // what lies on the ground
	constexpr float SiteDressTownRoomCullCm = 3500.0f;    // the insides of houses: seen through a door or under a hidden roof
	constexpr float SiteDressFloorCm = 1.0f;      // a laid floor's top over the ground (UBuildingSubsystem::FloorMeshOf)

	float SiteDressDistance(const colony::CellRect& Rect, const FVector& Camera, const FVector& Origin)
	{
		const FVector P = Camera - Origin;
		const double X0 = Rect.minX * 100.0;
		const double Y0 = Rect.minY * 100.0;
		const double DX = FMath::Max3(X0 - P.X, 0.0, P.X - (X0 + Rect.sizeX * 100.0));
		const double DY = FMath::Max3(Y0 - P.Y, 0.0, P.Y - (Y0 + Rect.sizeY * 100.0));
		return static_cast<float>(FMath::Sqrt(DX * DX + DY * DY + P.Z * P.Z * 0.25));
	}

	// The building pieces of the factions' towns: clan, raider, Concord, Party Line, the races' and what they share (docs/design/faction-towns.md).
	bool SiteDressIsTown(const FString& Name)
	{
		return Name.StartsWith(TEXT("TR_")) || Name.StartsWith(TEXT("PR_")) || Name.StartsWith(TEXT("CR_")) || Name.StartsWith(TEXT("LR_"))
			|| Name.StartsWith(TEXT("RT_")) || Name.StartsWith(TEXT("TP_"));
	}

	bool SiteDressIsAnyOf(const FString& Name, TConstArrayView<const TCHAR*> Kinds)
	{
		for (const TCHAR* Kind : Kinds)
		{
			if (Name.Contains(Kind, ESearchCase::CaseSensitive))
			{
				return true;
			}
		}
		return false;
	}

	// The towns' fine detail is drawn close up only: litter and paving casts no shadow and goes first.
	bool SiteDressIsTownLitter(const FString& Name)
	{
		return SiteDressIsAnyOf(Name, {TEXT("_G_"), TEXT("_E_"), TEXT("_Pave_")});
	}

	bool SiteDressIsTownRoom(const FString& Name)
	{
		return Name.Contains(TEXT("_I_"), ESearchCase::CaseSensitive);
	}

	bool SiteDressIsTownFine(const FString& Name)
	{
		return SiteDressIsAnyOf(Name, {TEXT("_Hang_"), TEXT("_Foot_"), TEXT("_Beside_"), TEXT("_Under_"), TEXT("_Line_")});
	}
}

bool USiteDressSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USiteDressSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USiteDressSubsystem, STATGROUP_Tickables);
}

void USiteDressSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void USiteDressSubsystem::Deinitialize()
{
	// The world is going away and takes the actor and its components with it.
	DrawActor = nullptr;
	Components.Reset();
	Super::Deinitialize();
}

void USiteDressSubsystem::Clear()
{
	if (DrawActor)
	{
		JoinedPictures::Leave(DrawActor, BuiltGeneration);  // stays to be seen from a joined tile
	}
	DrawActor = nullptr;
	Components.Reset();
	Overhead.Reset();
	BuiltNear.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	BuiltPieces = 0;
	Pieces = 0;
	Missing = 0;
}

void USiteDressSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	ShowOverhead(false);
	Waited += DeltaTime;
	if (Waited < SiteDressLookSeconds)
	{
		return;
	}
	Waited = 0.0f;
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Core = Source ? Source->GetSim() : nullptr;
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Core || GSiteDressOn.GetValueOnGameThread() == 0 || !Player || !Player->PlayerCameraManager)
	{
		if (DrawActor)
		{
			Clear();
		}
		return;
	}
	if (BuiltSim != Core || BuiltGeneration != Source->GetSimGeneration())
	{
		Clear();
		BuiltSim = Core;
		BuiltGeneration = Source->GetSimGeneration();
	}
	const FVector Camera = Player->PlayerCameraManager->GetCameraLocation();
	const FVector Origin = Source->GetWorldOrigin();
	if (DrawActor && DrawActor->GetActorLocation() != Origin)
	{
		DrawActor->SetActorLocation(Origin);
	}
	const std::vector<colony::Site>& All = Core->sites().sites();
	TArray<int32> Near;
	for (int32 I = 0; I < static_cast<int32>(All.size()); ++I)
	{
		const float Reach = BuiltNear.Contains(I) ? SiteDressLeaveCm : SiteDressNearCm;
		if (SiteDressDistance(All[static_cast<size_t>(I)].rect, Camera, Origin) < Reach)
		{
			Near.Add(I);
		}
	}
	// Towns that a faction's style built come after the sites, as -1, -2 and so on.
	if (const colony::TownBrain* Towns = Core->towns())
	{
		const std::vector<colony::Town>& AllTowns = Towns->towns();
		for (int32 I = 0; I < static_cast<int32>(AllTowns.size()); ++I)
		{
			const colony::Town& Town = AllTowns[static_cast<size_t>(I)];
			const float Reach = BuiltNear.Contains(-1 - I) ? SiteDressTownLeaveCm : SiteDressTownNearCm;
			if (Town.onMap && !Town.style.empty() &&
				SiteDressDistance(colony::CellRect{Town.mapX, Town.mapY, Town.mapW, Town.mapH, 0}, Camera, Origin) < Reach)
			{
				Near.Add(-1 - I);
			}
		}
	}
	const uint64 Changes = Core->map().buildingChanges() * 1000003ULL + Core->floors().changes();
	if (Near == BuiltNear && (Near.IsEmpty() || Changes == BuiltChanges))
	{
		return;
	}
	BuiltNear = Near;
	BuiltChanges = Changes;
	Draw(*Core, Near);
	ShowOverhead(true);
}

void USiteDressSubsystem::ShowOverhead(bool bForce)
{
	const UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr;
	const bool bShow = !Terrain || !Terrain->IsBuilt() || Terrain->AreRoofsShown();
	if (!bForce && bShow == bOverheadShown)
	{
		return;
	}
	bOverheadShown = bShow;
	for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Components)
	{
		if (Pair.Value && Overhead.Contains(Pair.Key))
		{
			Pair.Value->SetHiddenInGame(!bShow);
		}
	}
}

void USiteDressSubsystem::Draw(const colony::Sim& Core, const TArray<int32>& Near)
{
	const colony::Map& Map = Core.map();
	TMap<FName, TArray<FTransform>> Batches;
	uint64 Sum = 1;
	int32 Count = 0;
	for (const int32 I : Near)
	{
		const std::vector<colony::SiteDressPiece> Laid = I >= 0
			? colony::dressSite(Core, Core.sites().sites()[static_cast<size_t>(I)])
			: colony::dressTown(Core, Core.towns()->towns()[static_cast<size_t>(-1 - I)]);
		const int32 Level = I >= 0 ? 0 : Core.towns()->towns()[static_cast<size_t>(-1 - I)].mapLevel;  // a town may stand on a floating mountain
		for (const colony::SiteDressPiece& Piece : Laid)
		{
			// The floor it lies on or hangs over: a laid floor's tile is level, at its cell's highest corner.
			const int32 CellX = FMath::Clamp(FMath::FloorToInt32(Piece.x), 0, Map.width() - 1);
			const int32 CellY = FMath::Clamp(FMath::FloorToInt32(Piece.y), 0, Map.height() - 1);
			float Top = -1.0e9f;
			for (int32 Y = CellY; Y <= CellY + 1; ++Y)
			{
				for (int32 X = CellX; X <= CellX + 1; ++X)
				{
					Top = FMath::Max(Top, Map.groundHeight(colony::CellPos{FMath::Min(X, Map.width() - 1), FMath::Min(Y, Map.height() - 1), Level}));
				}
			}
			// The models' backs come in to the south (the import turns Blender's +Y into Unreal's -Y): half a turn puts them north.
			const FTransform Place(FRotator(0.0, Piece.yaw + 180.0, 0.0), FVector(Piece.x * 100.0, Piece.y * 100.0, (Top + Piece.z) * 100.0 + SiteDressFloorCm), FVector(Piece.scale, Piece.scale, Piece.scale * Piece.tall));
			const FName Kind(UTF8_TO_TCHAR(Piece.mesh.c_str()));
			Batches.FindOrAdd(Kind).Add(Place);
			if (Piece.overhead)
			{
				Overhead.Add(Kind);
			}
			const float Numbers[6] = {Piece.x, Piece.y, Piece.z + Top, Piece.yaw, Piece.scale, Piece.tall};
			Sum = CityHash64WithSeed(reinterpret_cast<const char*>(Numbers), sizeof(Numbers), Sum);
			Sum = CityHash64WithSeed(Piece.mesh.c_str(), static_cast<uint32>(Piece.mesh.size()), Sum);
			++Count;
		}
	}
	if (Sum == BuiltPieces && DrawActor)
	{
		return;
	}
	BuiltPieces = Sum;
	Pieces = Count;
	Missing = 0;
	if (!DrawActor)
	{
		if (Count == 0)
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		const FVector Origin = Bridge.IsValid() ? Bridge->GetWorldOrigin() : FVector::ZeroVector;
		DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Origin, FRotator::ZeroRotator, Params);
		USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("SiteDressRoot"));
		DrawActor->SetRootComponent(Root);
		Root->RegisterComponent();
		Root->SetWorldLocation(Origin);
	}
	for (TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Components)
	{
		if (Pair.Value && !Batches.Contains(Pair.Key))
		{
			Pair.Value->ClearInstances();
		}
	}
	for (const TPair<FName, TArray<FTransform>>& Batch : Batches)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Component = Components.FindOrAdd(Batch.Key);
		if (!Component)
		{
			const FString Name = Batch.Key.ToString();
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh)
			{
				UE_LOG(LogSiteDress, Warning, TEXT("No model %s: the update's codex-models and codex-art steps make it"), *Name);
				Components.Remove(Batch.Key);
				Missing += Batch.Value.Num();
				continue;
			}
			// Flat marks are seen from further off than crumbs.
			const bool bFlat = Mesh->GetBoundingBox().GetSize().GetMin() < 0.5;
			Component = NewObject<UInstancedStaticMeshComponent>(DrawActor);
			Component->SetStaticMesh(Mesh);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			const bool bTown = SiteDressIsTown(Name);
			const bool bStructure = bTown || Name.StartsWith(TEXT("ST_"));
			const bool bTownLitter = bTown && SiteDressIsTownLitter(Name);
			const bool bTownRoom = bTown && SiteDressIsTownRoom(Name);
			const bool bTownFine = bTown && SiteDressIsTownFine(Name);
			Component->SetCastShadow(bStructure && !bTownLitter);
			Component->bAffectDistanceFieldLighting = false;
			Component->bReceivesDecals = false;
			const float Cull = bTownRoom ? SiteDressTownRoomCullCm : bTownLitter ? SiteDressTownLitterCullCm : bTownFine ? SiteDressTownFineCullCm : bTown ? SiteDressTownCullCm : bStructure ? SiteDressBigCullCm : bFlat ? SiteDressMarkCullCm : SiteDressLitterCullCm;
			Component->SetCullDistances(static_cast<int32>(Cull * 0.8f), static_cast<int32>(Cull));
			Component->SetupAttachment(DrawActor->GetRootComponent());
			Component->RegisterComponent();
			if (bTown && !bTownLitter && !bTownRoom)  // no rain and no mud under a roof
			{
				WetnessShared::MarkBasePiece(Component);  // dirt, streaks and moss as on every building (docs/design/base-wear.md)
			}
		}
		Component->ClearInstances();
		Component->AddInstances(Batch.Value, false, false, false);
	}
}
