#include "FeatherSprayActor.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "HarpyArt.h"
#include "SimSubsystem.h"
#include "WindSubsystem.h"

namespace
{
	TAutoConsoleVariable<int32> GFeatherMax(TEXT("Gore.FeatherMax"), 600,
		TEXT("At most this many loose feathers at once; the oldest go first. 0: none."), ECVF_Default);
	TAutoConsoleVariable<float> GFeatherSeconds(TEXT("Gore.FeatherSeconds"), 240.0f,
		TEXT("How long loose feathers lie (real seconds) before they go."), ECVF_Default);

	constexpr float FeatherShrinkSeconds = 4.0f;

	/** Every spray in play, oldest first. */
	TArray<TWeakObjectPtr<AFeatherSprayActor>>& FeatherLive()
	{
		static TArray<TWeakObjectPtr<AFeatherSprayActor>> Live;
		return Live;
	}
}

AFeatherSprayActor::AFeatherSprayActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

int32 AFeatherSprayActor::CountLive(const UWorld* World)
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AFeatherSprayActor>& Spray : FeatherLive())
	{
		Count += Spray.IsValid() && Spray->GetWorld() == World ? static_cast<int32>(Spray->Feathers.size()) : 0;
	}
	return Count;
}

AFeatherSprayActor* AFeatherSprayActor::Spray(UWorld* World, const USkeletalMeshComponent& Wings, const FVector& At, const FVector& Dir, float Damage, bool bWingOff,
	bool bSharp)
{
	const int32 Max = GFeatherMax.GetValueOnGameThread();
	UMaterialInterface* Material = nullptr;
	const TArray<FName> Slots = Wings.GetMaterialSlotNames();
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		if (!Slots[I].ToString().Contains(TEXT("Arm")))
		{
			Material = Wings.GetMaterial(I);
			break;
		}
	}
	if (!World || Max <= 0 || !Material)
	{
		return nullptr;
	}
	int32 Flying = 0;
	for (const TWeakObjectPtr<AFeatherSprayActor>& Other : FeatherLive())
	{
		Flying += Other.IsValid() && Other->GetWorld() == World && !Other->bLying ? static_cast<int32>(Other->Feathers.size()) : 0;
	}
	// A big fight: each hit sheds fewer, so what flies at once stays about the same.
	const float Share = FMath::Clamp(1.0f - static_cast<float>(Flying) / static_cast<float>(Max), 0.2f, 1.0f);
	const int32 Count = FMath::Clamp(FMath::RoundToInt32(static_cast<float>(gorefeather::countFor(Damage, bWingOff)) * Share), 1, Max);
	int32 Have = CountLive(World);
	while (Have + Count > Max && FeatherLive().Num() > 0)
	{
		const TWeakObjectPtr<AFeatherSprayActor> Old = FeatherLive()[0];
		FeatherLive().RemoveAt(0);
		if (Old.IsValid())
		{
			Have -= Old->GetWorld() == World ? static_cast<int32>(Old->Feathers.size()) : 0;
			Old->Destroy();
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFeatherSprayActor* Made = World->SpawnActor<AFeatherSprayActor>(AFeatherSprayActor::StaticClass(), FTransform(At), Params);
	if (!Made)
	{
		return nullptr;
	}
	const FVector Way = Dir.GetSafeNormal();
	gorefeather::burst(Made->Feathers, goreshape::V3(), goreshape::V3(static_cast<float>(Way.X), static_cast<float>(Way.Y), static_cast<float>(Way.Z)), Count, Damage,
		bWingOff ? 26.0f : 9.0f, bWingOff, bSharp, FMath::Rand32());
	// The wings' own colours and markings; the bloody ones the same, soaked.
	const TArray<float>& Data = Wings.GetCustomPrimitiveData().Data;
	for (int32 Which = 0; Which < 2; ++Which)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Made);
		Mesh->SetupAttachment(Made->Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(bWingOff);
		Mesh->bUseAsyncCooking = false;
		Mesh->RegisterComponent();
		for (int32 I = 0; I < Data.Num() && I < HarpyWingMoreIndex + HarpyWingMoreCount; ++I)
		{
			if (I <= HarpyWingRaggedIndex || I >= HarpyWingMoreIndex)  // not how hurt the wing is
			{
				Mesh->SetCustomPrimitiveDataFloat(I, Data[I]);
			}
		}
		if (Which == 1)
		{
			const FVector Blood(0.11, 0.006, 0.005);
			for (const int32 Index : {HarpyWingMainIndex, HarpyWingTipIndex, HarpyWingMarkIndex})
			{
				const FVector Own = Data.IsValidIndex(Index + 2) ? FVector(Data[Index], Data[Index + 1], Data[Index + 2]) : FVector(0.3);
				Mesh->SetCustomPrimitiveDataVector3(Index, FMath::Lerp(Own, Blood, Index == HarpyWingTipIndex ? 0.6 : 0.85));
			}
			Mesh->SetCustomPrimitiveDataFloat(12, 1.0f);  // wet
			Mesh->SetCustomPrimitiveDataFloat(HarpyWingRaggedIndex, 0.45f);
		}
		Made->Meshes[Which] = Mesh;
	}
	Made->Draw(true);
	for (const TObjectPtr<UProceduralMeshComponent>& Mesh : Made->Meshes)
	{
		Mesh->SetMaterial(0, Material);
	}
	FeatherLive().Add(Made);
	return Made;
}

void AFeatherSprayActor::Draw(bool bFirst)
{
	for (int32 Which = 0; Which < 2; ++Which)
	{
		TArray<FVector> Points;
		TArray<FVector> Normals;
		TArray<FProcMeshTangent> Tangents;
		TArray<FVector2D> UVs;
		TArray<FLinearColor> Colours;
		TArray<int32> Corners;
		for (const gorefeather::Feather& F : Feathers)
		{
			if (F.bloody != (Which == 1))
			{
				continue;
			}
			const int32 First = Points.Num();
			goreshape::V3 P[gorefeather::kPoints];
			goreshape::V3 N[gorefeather::kPoints];
			goreshape::V3 T[gorefeather::kPoints];
			gorefeather::pose(F, goreshape::V3(0.0f, 0.0f, 1.0f), P, N, T);
			for (int32 I = 0; I < gorefeather::kPoints; ++I)
			{
				Points.Add(FVector(P[I].x, P[I].y, P[I].z));
				Normals.Add(FVector(N[I].x, N[I].y, N[I].z));
				Tangents.Add(FProcMeshTangent(FVector(T[I].x, T[I].y, T[I].z), false));
				if (bFirst)
				{
					float U = 0.0f;
					float V = 0.0f;
					gorefeather::uv(F, I, U, V);
					UVs.Add(FVector2D(U, 1.0f - V));  // (the wings' own sheet stands the same way once imported)
					Colours.Add(FLinearColor(F.own, F.along, 0.0f, 1.0f));
				}
			}
			if (bFirst)
			{
				std::vector<int> Strip;
				gorefeather::triangles(First, Strip);
				for (const int V : Strip)
				{
					Corners.Add(V);
				}
			}
		}
		if (Points.Num() == 0 || !Meshes[Which])
		{
			continue;
		}
		if (bFirst)
		{
			Meshes[Which]->CreateMeshSection_LinearColor(0, Points, Corners, Normals, UVs, Colours, Tangents, false, false);
		}
		else
		{
			Meshes[Which]->UpdateMeshSection_LinearColor(0, Points, Normals, UVs, Colours, Tangents, false);
		}
	}
}

void AFeatherSprayActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Life = FMath::Max(GFeatherSeconds.GetValueOnGameThread(), 1.0f);
	if (Age >= Life)
	{
		if (Age >= Life + FeatherShrinkSeconds)
		{
			Destroy();
			return;
		}
		// Blown away and trodden in: they sink out of sight.
		SetActorLocation(GetActorLocation() - FVector(0.0, 0.0, 0.8 * DeltaSeconds));
	}
	if (bLying)
	{
		return;
	}
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const FVector Middle = GetActorLocation();
	const FVector Origin = Bridge->GetWorldOrigin();
	goreshape::V3 Wind;
	if (const UWindSubsystem* Weather = GetWorld()->GetSubsystem<UWindSubsystem>())
	{
		const FVector Air = Weather->GetVelocityAt(Middle).GetClampedToMaxSize(400.0) * 0.6;
		Wind = goreshape::V3(static_cast<float>(Air.X), static_cast<float>(Air.Y), 0.0f);
	}
	const auto Ground = [Bridge, Middle, Origin](float X, float Y)
	{
		const FVector Here = (Middle + FVector(X, Y, 0.0) - Origin) / 100.0;
		return static_cast<float>(Bridge->SimToWorld(static_cast<float>(Here.X), static_cast<float>(Here.Y), 0).Z - Middle.Z);
	};
	const bool bMoves = gorefeather::step(Feathers, FMath::Min(DeltaSeconds, 0.05f), Wind, Ground);
	Draw(false);
	bLying = !bMoves;
}

void AFeatherSprayActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FeatherLive().RemoveAll([this](const TWeakObjectPtr<AFeatherSprayActor>& Spray) { return !Spray.IsValid() || Spray.Get() == this; });
	Super::EndPlay(EndPlayReason);
}
