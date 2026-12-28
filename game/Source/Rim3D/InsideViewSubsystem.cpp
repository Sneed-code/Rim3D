#include "InsideViewSubsystem.h"

#include "FrameCost.h"
#include "SimSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Hash/CityHash.h"
#include "UObject/UObjectGlobals.h"

#include "ColonySim/InsideView.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogInsideView, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GInsideViewOn(TEXT("Inside.Draw"), 1, TEXT("1 draws the bodies growing in vats and the wrapped dead in mass graves and on pyres."), ECVF_Default);

	constexpr float InsideViewLookSeconds = 0.4f;
	constexpr float InsideViewCullCm = 12000.0f;

	// The building stands on the lowest ground under its footprint (UBuildingSubsystem), and what is in it with it.
	float InsideViewBase(const colony::Sim& Core, colony::Entity Building)
	{
		const entt::registry& Reg = Core.things().registry();
		const colony::Position& At = Reg.get<colony::Position>(Building);
		const colony::CellRect Rect = Reg.get<colony::Footprint>(Building).rect();
		const colony::Map& Map = Core.map();
		float Base = Map.heightAt(At.x, At.y, At.level);
		for (int32 Y = Rect.minY; Y <= Rect.minY + Rect.sizeY; ++Y)
		{
			for (int32 X = Rect.minX; X <= Rect.minX + Rect.sizeX; ++X)
			{
				Base = FMath::Min(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), At.level}));
			}
		}
		return Base;
	}
}

bool UInsideViewSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UInsideViewSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UInsideViewSubsystem, STATGROUP_Tickables);
}

void UInsideViewSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UInsideViewSubsystem::Deinitialize()
{
	// The world is going away and takes the actor and its components with it.
	DrawActor = nullptr;
	Components.Reset();
	Super::Deinitialize();
}

void UInsideViewSubsystem::Clear()
{
	if (DrawActor)
	{
		DrawActor->Destroy();
	}
	DrawActor = nullptr;
	Components.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	BuiltPieces = 0;
	Pieces = 0;
	Missing = 0;
}

void UInsideViewSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("inside view");
	Super::Tick(DeltaTime);
	Waited += DeltaTime;
	if (Waited < InsideViewLookSeconds)
	{
		return;
	}
	Waited = 0.0f;
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Core = Source ? Source->GetSim() : nullptr;
	if (!Core || GInsideViewOn.GetValueOnGameThread() == 0)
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
	if (DrawActor && DrawActor->GetActorLocation() != Source->GetWorldOrigin())
	{
		DrawActor->SetActorLocation(Source->GetWorldOrigin());
	}
	Draw(*Core);
}

void UInsideViewSubsystem::Draw(const colony::Sim& Core)
{
	const std::vector<colony::InsidePiece> List = colony::insidePieces(Core);
	TMap<FName, TArray<FTransform>> Batches;
	uint64 Sum = 1;
	for (const colony::InsidePiece& Piece : List)
	{
		const float Height = InsideViewBase(Core, Piece.building) + Piece.z;
		Batches.FindOrAdd(FName(UTF8_TO_TCHAR(Piece.mesh.c_str())))
			.Add(FTransform(FRotator(0.0, Piece.yaw, 0.0), FVector(Piece.x * 100.0, Piece.y * 100.0, Height * 100.0), FVector(Piece.scale)));
		const float Numbers[5] = {Piece.x, Piece.y, Height, Piece.yaw, Piece.scale};
		Sum = CityHash64WithSeed(reinterpret_cast<const char*>(Numbers), sizeof(Numbers), Sum);
		Sum = CityHash64WithSeed(Piece.mesh.c_str(), static_cast<uint32>(Piece.mesh.size()), Sum);
	}
	if (Sum == BuiltPieces || (List.empty() && !DrawActor))
	{
		return;
	}
	BuiltPieces = Sum;
	Pieces = static_cast<int32>(List.size());
	Missing = 0;
	if (!DrawActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		const FVector Origin = Bridge.IsValid() ? Bridge->GetWorldOrigin() : FVector::ZeroVector;
		DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Origin, FRotator::ZeroRotator, Params);
		if (!DrawActor)
		{
			BuiltPieces = 0;
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("InsideViewRoot"));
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
		if (NoModel.Contains(Batch.Key))
		{
			Missing += Batch.Value.Num();
			continue;
		}
		TObjectPtr<UInstancedStaticMeshComponent>& Component = Components.FindOrAdd(Batch.Key);
		if (!Component)
		{
			const FString Name = Batch.Key.ToString();
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh)
			{
				UE_LOG(LogInsideView, Warning, TEXT("No model %s: the update's codex-models and codex-art steps make it"), *Name);
				Components.Remove(Batch.Key);
				NoModel.Add(Batch.Key);
				Missing += Batch.Value.Num();
				continue;
			}
			Component = NewObject<UInstancedStaticMeshComponent>(DrawActor);
			Component->SetStaticMesh(Mesh);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->bReceivesDecals = false;
			Component->SetCullDistances(static_cast<int32>(InsideViewCullCm * 0.8f), static_cast<int32>(InsideViewCullCm));
			Component->SetupAttachment(DrawActor->GetRootComponent());
			Component->RegisterComponent();
		}
		Component->ClearInstances();
		Component->AddInstances(Batch.Value, false, false, false);
	}
}
