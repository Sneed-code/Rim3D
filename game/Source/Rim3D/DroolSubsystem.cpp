#include "DroolSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "AnimalSubsystem.h"
#include "BloodSubsystem.h"
#include "SimSubsystem.h"
#include "SpellFxData.h"

namespace
{
	constexpr double DroolSeenCm = 2600.0;      // farther off a thread is thinner than a pixel
	constexpr double DroolFineCm = 700.0;
	constexpr int32 DroolMostMouths = 12;
	constexpr float DroolWetsIn = 1.2f;         // seconds for a mouth to water, about
	constexpr float DroolSpotEvery = 1.6f;      // one creature leaves no more marks than that
	constexpr float DroolSpotSize = 4.5f;       // a spot against its drop

	FVector DroolCamera(const UWorld& World)
	{
		const APlayerController* Viewer = World.GetFirstPlayerController();
		return Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	}
}

bool UDroolSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDroolSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDroolSubsystem, STATGROUP_Tickables);
}

void UDroolSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Mesh = nullptr;
	Mouths.Reset();
	Super::Deinitialize();
}

bool UDroolSubsystem::Wants(const FVector& Where) const
{
	return !bNoArt && FVector::DistSquared(Where, DroolCamera(*GetWorld())) < FMath::Square(DroolSeenCm);
}

void UDroolSubsystem::Feed(uint32 Who, const AActor& Creature, const TArray<FSimDroolPlace>& Places, float Size, const TArray<FVector>& At, const TArray<FVector>& Out, float Wet)
{
	if (At.IsEmpty() || At.Num() != Places.Num() || Out.Num() != Places.Num() || (!Mouths.Contains(Who) && Mouths.Num() >= DroolMostMouths))
	{
		return;
	}
	FMouth& Mouth = Mouths.FindOrAdd(Who);
	if (!Mouth.Rule.begun() || Mouth.bLetGo)
	{
		std::vector<colony::drool::Place> Rules;
		for (const FSimDroolPlace& Place : Places)
		{
			Rules.push_back({Place.Wet, Place.FreeM, Place.With < Places.Num() ? Place.With : -1});
		}
		Mouth.Rule.begin(Rules, Size, Who);
		Mouth.Origin = At[0];
		Mouth.Wet = Wet;
		Mouth.bLetGo = false;
	}
	Mouth.At.resize(static_cast<size_t>(At.Num()));
	Mouth.Out.resize(static_cast<size_t>(At.Num()));
	for (int32 I = 0; I < At.Num(); ++I)
	{
		const FVector Metres = (At[I] - Mouth.Origin) * 0.01;
		Mouth.At[static_cast<size_t>(I)] = {static_cast<float>(Metres.X), static_cast<float>(Metres.Y), static_cast<float>(Metres.Z)};
		Mouth.Out[static_cast<size_t>(I)] = {static_cast<float>(Out[I].X), static_cast<float>(Out[I].Y), static_cast<float>(Out[I].Z)};
	}
	Mouth.Creature = &Creature;
	Mouth.WantWet = Wet;
	Mouth.Fed = GFrameCounter;
}

bool UDroolSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, SpellFxData::DroolMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Look)
	{
		UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): nothing drools"), SpellFxData::DroolMaterial);
		bNoArt = true;
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("DroolRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Mesh = NewObject<UProceduralMeshComponent>(Holder);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetupAttachment(Root);
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetMaterial(0, Look);
	Mesh->RegisterComponent();
	return true;
}

void UDroolSubsystem::Draw(const FVector& Camera)
{
	TArray<FVector> Points;
	TArray<FVector> Normals;
	TArray<int32> Triangles;
	const FVector Middle = Mouths.CreateConstIterator().Value().Origin;
	for (const TPair<uint32, FMouth>& Pair : Mouths)
	{
		const FMouth& Mouth = Pair.Value;
		colony::drool::Mesh Tubes;
		Mouth.Rule.draw(Tubes, FVector::DistSquared(Mouth.Origin + FVector(Mouth.At[0].x, Mouth.At[0].y, Mouth.At[0].z) * 100.0, Camera) < FMath::Square(DroolFineCm) ? 6 : 4);
		const int32 First = Points.Num();
		for (size_t I = 0; I < Tubes.points.size(); ++I)
		{
			const colony::drool::V& P = Tubes.points[I];
			const colony::drool::V& N = Tubes.normals[I];
			Points.Add(Mouth.Origin - Middle + FVector(P.x, P.y, P.z) * 100.0);
			Normals.Emplace(N.x, N.y, N.z);
		}
		for (size_t I = 0; I + 2 < Tubes.triangles.size(); I += 3)
		{
			// Unreal goes round a face the other way.
			Triangles.Append({First + Tubes.triangles[I], First + Tubes.triangles[I + 2], First + Tubes.triangles[I + 1]});
		}
	}
	Mesh->SetVisibility(!Points.IsEmpty());
	if (Points.IsEmpty())
	{
		return;
	}
	const TArray<FVector2D> None;
	Mesh->SetWorldLocation(Middle);
	Mesh->CreateMeshSection(0, Points, Triangles, Normals, None, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	++Stats.MeshFrames;
}

void UDroolSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Mouths.IsEmpty())
	{
		if (Mesh && Mesh->IsVisible())
		{
			Mesh->SetVisibility(false);
		}
		Stats.Mouths = Stats.Threads = 0;
		return;
	}
	if (!EnsureScene())
	{
		Mouths.Reset();
		return;
	}
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const float Seconds = DeltaTime * static_cast<float>(Source ? FMath::Clamp(Source->GetSpeed(), 0, 3) : 1);
	const FVector Camera = DroolCamera(*GetWorld());
	Stats.Mouths = Mouths.Num();
	Stats.Threads = 0;
	Stats.Broke = 0;
	for (auto It = Mouths.CreateIterator(); It; ++It)
	{
		FMouth& Mouth = It.Value();
		if (Mouth.Fed + 1 < GFrameCounter && !Mouth.bLetGo)
		{
			Mouth.Rule.letGo();
			Mouth.bLetGo = true;
			Mouth.WantWet = Mouth.Wet = 0.0f;
		}
		Mouth.Wet = FMath::FInterpTo(Mouth.Wet, Mouth.WantWet, Seconds, 1.0f / DroolWetsIn);
		Mouth.LookIn -= Seconds;
		Mouth.SpotIn -= Seconds;
		const FVector First = Mouth.Origin + FVector(Mouth.At[0].x, Mouth.At[0].y, Mouth.At[0].z) * 100.0;
		if (Mouth.LookIn <= 0.0f)
		{
			Mouth.LookIn = 0.25f;
			FCollisionQueryParams Ask(SCENE_QUERY_STAT(DroolGround), false, Mouth.Creature.Get());
			FHitResult Hit;
			Mouth.GroundCm = static_cast<float>(GetWorld()->LineTraceSingleByChannel(Hit, First, First - FVector(0.0, 0.0, 900.0), ECC_Visibility, Ask) ? Hit.ImpactPoint.Z : First.Z - 900.0);
		}
		const float Ground = static_cast<float>((Mouth.GroundCm - Mouth.Origin.Z) * 0.01);
		Mouth.Rule.step(colony::drool::Rules(), Seconds, Mouth.At, Mouth.Out, Mouth.Wet, colony::drool::V(), [Ground](const colony::drool::V&) { return Ground; });
		UBloodSubsystem* Marks = GetWorld()->GetSubsystem<UBloodSubsystem>();
		for (const colony::drool::Landing& Drop : Mouth.Rule.landed())
		{
			if (Marks && Mouth.SpotIn <= 0.0f)
			{
				Mouth.SpotIn = DroolSpotEvery;
				Marks->AddDamp(Mouth.Origin + FVector(Drop.at.x, Drop.at.y, Drop.at.z) * 100.0, Drop.radius * 100.0f * DroolSpotSize, const_cast<AActor*>(Mouth.Creature.Get()));
				++Stats.Spots;
			}
		}
		const colony::drool::Mouth::Count Has = Mouth.Rule.count();
		Stats.Threads += Has.hanging + Has.between;
		Stats.Broke += Has.broke;
		if (Mouth.bLetGo && Has.falling == 0)
		{
			It.RemoveCurrent();
		}
	}
	if (!Mouths.IsEmpty())
	{
		Draw(Camera);
	}
}
