#include "NestSubsystem.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "SimSubsystem.h"
#include "Stats/Stats.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	const TCHAR* const NestModelPath = TEXT("/Game/Rim3D/Generated/Buildings/Harpy_Nest/SM_Harpy_Nest.SM_Harpy_Nest");
	constexpr float NestModelRadiusM = 3.0f;  // tools/harpy/nest.py R
	constexpr float NestSinkCm = 12.0f;       // into the ground, so its lowest branches lie in the moss
	constexpr double NestMostTilt = 0.35;     // a tangent: on anything steeper it is built up on the low side

	/** Which way the ground under a nest leans: its height at the rim on four sides. */
	FVector NestUp(const colony::Map& Map, const colony::NestView& Nest, int32 Level)
	{
		const float R = Nest.radius * 0.8f;
		const auto Height = [&](float X, float Y)
		{
			const float H = Map.heightAt(Nest.x + X, Nest.y + Y, Level);
			return FMath::IsFinite(H) && FMath::Abs(H - Nest.z) < 2.5f ? H : Nest.z;
		};
		const double Dx = (Height(R, 0.0f) - Height(-R, 0.0f)) / (2.0 * R);
		const double Dy = (Height(0.0f, R) - Height(0.0f, -R)) / (2.0 * R);
		FVector2D Slope(Dx, Dy);
		Slope = Slope.GetClampedToMaxSize(NestMostTilt);
		return FVector(-Slope.X, -Slope.Y, 1.0).GetSafeNormal();
	}
}

bool UNestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UNestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNestSubsystem, STATGROUP_Tickables);
}

void UNestSubsystem::Deinitialize()
{
	Drawn.Reset();
	Holder = nullptr;
	Super::Deinitialize();
}

void UNestSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UntilLook -= DeltaTime;
	if (UntilLook > 0.0f)
	{
		return;
	}
	UntilLook = 0.5f;
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	for (FNest& Nest : Drawn)
	{
		Nest.bSeen = false;
	}
	if (Sim && !Bridge->GetCurrentSnapshot().nests.empty())
	{
		if (!bLooked)
		{
			bLooked = true;
			Model = LoadObject<UStaticMesh>(nullptr, NestModelPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			UE_CLOG(!Model, LogTemp, Warning, TEXT("Nests: no model (the harpy-nest and harpy-nest-art steps)"));
		}
		if (Model && !Holder)
		{
			Holder = World->SpawnActor<AActor>();
			USceneComponent* Root = Holder ? NewObject<USceneComponent>(Holder) : nullptr;
			if (Root)
			{
				Holder->SetRootComponent(Root);
				Root->RegisterComponent();
			}
		}
		for (const colony::NestView& View : Bridge->GetCurrentSnapshot().nests)
		{
			if (!Model || !Holder)
			{
				break;
			}
			const float GroundM = Sim->map().heightAt(View.x, View.y, 0);
			const FVector Place = Bridge->SimToWorld(View.x, View.y, 0) + FVector(0.0, 0.0, (View.z - GroundM) * 100.0 - NestSinkCm);
			FNest* Nest = Drawn.FindByPredicate([&View](const FNest& N) { return N.Id == View.id; });
			if (Nest && Nest->Mesh.IsValid() && FVector::DistSquared(Nest->Place, Place) < 1.0)
			{
				Nest->bSeen = true;
				continue;
			}
			UStaticMeshComponent* Mesh = Nest && Nest->Mesh.IsValid() ? Nest->Mesh.Get() : nullptr;
			if (!Mesh)
			{
				Mesh = NewObject<UStaticMeshComponent>(Holder);
				Mesh->SetStaticMesh(Model);
				Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Mesh->SetCanEverAffectNavigation(false);
				Mesh->SetupAttachment(Holder->GetRootComponent());
				Mesh->RegisterComponent();
			}
			const int32 Level = Sim->map().hasSkyLevel() && View.z > GroundM + 20.0f ? colony::Map::kSkyLevel : 0;
			const FVector Up = NestUp(Sim->map(), View, Level);
			const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, View.id * 2.4);
			Mesh->SetWorldTransform(FTransform(Turn, Place, FVector(View.radius / NestModelRadiusM)));
			if (!Nest)
			{
				Nest = &Drawn.AddDefaulted_GetRef();
				Nest->Id = View.id;
			}
			Nest->Mesh = Mesh;
			Nest->Place = Place;
			Nest->bSeen = true;
		}
	}
	for (int32 I = Drawn.Num() - 1; I >= 0; --I)
	{
		if (!Drawn[I].bSeen)
		{
			if (UStaticMeshComponent* Mesh = Drawn[I].Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
			Drawn.RemoveAtSwap(I);
		}
	}
}
