#include "GazeRaySubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BlastFxSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SpellFxData.h"

#include "ColonySim/Snapshot.h"

namespace
{
	constexpr int32 GazeRayLights = 8;            // four looks at once: the eye's and the landing's
	constexpr float GazeRayHalfCm = 15.0f;        // of the strip for an eye GazeRayEyeCm wide; the hot middle is a tenth of it
	constexpr float GazeRayEyeCm = 14.0f;
	constexpr float GazeRayNarrowest = 0.0035f;   // of its distance, or a far line breaks up into dots
	constexpr float GazeRayInSeconds = 0.05f;
	constexpr float GazeRayOutSeconds = 0.14f;
	constexpr float GazeRayStops = 0.9f;          // over what the eye is set for, a metre from where it lands
	constexpr float GazeRayDayEV = 11.0f;         // by broad daylight it is a light, not a second sun
	constexpr float GazeRayFxEvery = 0.05f;

	/** Its light: fire, cold, shove, rot. */
	const FLinearColor GazeRayColours[] = {
		FLinearColor(1.0f, 0.42f, 0.13f), FLinearColor(0.42f, 0.72f, 1.0f), FLinearColor(0.62f, 0.44f, 1.0f), FLinearColor(0.50f, 1.0f, 0.22f)};
	constexpr float GazeRayPower[] = {1.0f, 0.8f, 0.6f, 0.7f};
}

bool UGazeRaySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGazeRaySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGazeRaySubsystem, STATGROUP_Tickables);
}

void UGazeRaySubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Mesh = nullptr;
	Material = nullptr;
	Lights.Reset();
	Rays.Reset();
	Super::Deinitialize();
}

bool UGazeRaySubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("GazeRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, SpellFxData::RayMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Look)
	{
		UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): a look that hurts is only its light"), SpellFxData::RayMaterial);
	}
	else
	{
		Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->TranslucencySortPriority = 3;
		Mesh->SetupAttachment(Root);
		Mesh->SetUsingAbsoluteLocation(true);
		Material = UMaterialInstanceDynamic::Create(Look, Mesh);
		Mesh->SetMaterial(0, Material);
		Mesh->RegisterComponent();
	}
	for (int32 I = 0; I < GazeRayLights; ++I)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetAttenuationRadius(I % 2 == 0 ? 700.0f : 1100.0f);
		Light->SetSourceRadius(5.0f);
		Light->SetCastShadows(I == 1);  // the first one's landing throws shadows; the rest only light
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
		Light->SetVisibility(false);
		Lights.Add(Light);
	}
	return true;
}

void UGazeRaySubsystem::ReadGazes(float DeltaTime)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	if (!Source || !Source->GetSim())
	{
		Rays.Reset();
		return;
	}
	const FVector Origin = Source->GetWorldOrigin();
	for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
	{
		if (View.gazes.empty())
		{
			continue;
		}
		const ASimAnimalActor* Drawn = Animals ? Animals->FindAnimal(View.id) : nullptr;
		for (const colony::ThingView::Look& Look : View.gazes)
		{
			FVector Eye;
			float SizeCm = 0.0f;
			if (!Drawn || !Drawn->GetGazeEye(Look.eye, Eye, SizeCm))
			{
				continue;
			}
			const uint32 Key = HashCombineFast(static_cast<uint32>(View.id), static_cast<uint32>(Look.eye) + 1u);
			const bool bNew = !Rays.Contains(Key);
			FRay& Ray = Rays.FindOrAdd(Key);
			const FVector End = Origin + FVector(Look.x, Look.y, Look.z) * 100.0;
			// It may land anywhere from one step to the next: only small moves are smoothed.
			if (bNew || Ray.Kind != Look.kind || FVector::DistSquared(End, Ray.End) > FMath::Square(120.0))
			{
				Ray.End = End;
			}
			Ray.Eye = Eye;
			Ray.WantEnd = End;
			Ray.SizeCm = SizeCm;
			Ray.Kind = FMath::Clamp(static_cast<int32>(Look.kind), 0, 3);
			Ray.bBurns = Look.burns;
			Ray.Seen = GFrameCounter;
			// It fills slowly, then all at once.
			Ray.Fills = Look.burns ? 1.0f : FMath::Max(0.12f, FMath::Pow(Look.share, 1.7f));
		}
	}
	for (auto It = Rays.CreateIterator(); It; ++It)
	{
		FRay& Ray = It.Value();
		Ray.End = FMath::VInterpTo(Ray.End, Ray.WantEnd, DeltaTime, 30.0f);
		const bool bThere = Ray.Seen == GFrameCounter;
		Ray.Shows = bThere && Ray.bBurns ? FMath::Min(1.0f, Ray.Shows + DeltaTime / GazeRayInSeconds) : FMath::Max(0.0f, Ray.Shows - DeltaTime / GazeRayOutSeconds);
		if (!bThere)
		{
			Ray.Fills = FMath::Max(0.0f, Ray.Fills - DeltaTime / GazeRayOutSeconds);
			if (Ray.Fills <= 0.0f && Ray.Shows <= 0.0f)
			{
				It.RemoveCurrent();
			}
		}
	}
}

void UGazeRaySubsystem::DrawRays()
{
	if (!Mesh || !Material)
	{
		return;
	}
	Mesh->SetVisibility(Rays.Num() > 0);
	if (Rays.IsEmpty())
	{
		return;
	}
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const FVector Camera = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	TArray<FVector> Points;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	TArray<int32> Triangles;
	const FVector Middle = Rays.CreateConstIterator().Value().Eye;
	const auto Square = [&](const FVector& At, float HalfCm, float Bright, float Kind)
	{
		const FVector Sight = (At - Camera).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Sight).GetSafeNormal(1e-4, FVector::RightVector);
		const FVector Up = FVector::CrossProduct(Sight, Right);
		const int32 First = Points.Num();
		for (const FVector2D Corner : {FVector2D(-1.0, -1.0), FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0)})
		{
			Points.Add(At + (Right * Corner.X + Up * Corner.Y) * HalfCm - Middle);
			Places.Add(Corner);
			Shares.Emplace(Bright, Kind);
		}
		Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3});
	};
	for (const TPair<uint32, FRay>& Pair : Rays)
	{
		const FRay& Ray = Pair.Value;
		const float Kind = static_cast<float>(Ray.Kind);
		const float Beat = 0.88f + 0.12f * FMath::PerlinNoise1D(Clock * 19.0f + static_cast<float>(Pair.Key % 97u));
		const float EyeHalf = FMath::Max(Ray.SizeCm * (0.9f + 1.5f * Ray.Fills + 0.8f * Ray.Shows), static_cast<float>(FVector::Dist(Ray.Eye, Camera)) * GazeRayNarrowest * 2.0f);
		Square(Ray.Eye, EyeHalf, Ray.Fills * (0.45f + 0.55f * Ray.Shows) * Beat, Kind + 10.0f);
		++Stats.EyeFrames;
		if (Ray.Shows <= 0.0f)
		{
			continue;
		}
		++Stats.RayFrames;
		const FVector Way = Ray.End - Ray.Eye;
		const double Long = Way.Size();
		const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Long / 60.0), 2, 48);
		const int32 First = Points.Num();
		const float Wide = GazeRayHalfCm * Ray.SizeCm / GazeRayEyeCm;
		for (int32 I = 0; I <= Parts; ++I)
		{
			const double Share = static_cast<double>(I) / Parts;
			const FVector At = Ray.Eye + Way * Share;
			const FVector Side = FVector::CrossProduct(Way, At - Camera).GetSafeNormal(1e-4, FVector::RightVector);
			const float Half = FMath::Max(Wide, static_cast<float>(FVector::Dist(At, Camera)) * GazeRayNarrowest * 4.0f);
			const float Bright = Ray.Shows * Beat * FMath::Clamp(Wide / Half, 0.35f, 1.0f);
			for (const double Edge : {-1.0, 1.0})
			{
				Points.Add(At + Side * (Edge * Half) - Middle);
				Places.Emplace(Edge, Share * Long * 0.01);
				Shares.Emplace(Bright, Kind);
			}
			if (I > 0)
			{
				const int32 K = First + I * 2;
				Triangles.Append({K - 2, K - 1, K, K - 1, K + 1, K});
			}
		}
		Square(Ray.End - Way.GetSafeNormal() * 4.0, Wide * 1.5f, Ray.Shows * Beat * 0.8f, Kind + 10.0f);
	}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Points.Num());
	const TArray<FVector2D> None;
	Mesh->SetWorldLocation(Middle);
	Mesh->CreateMeshSection(0, Points, Triangles, Normals, Places, Shares, None, None, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Material->SetScalarParameterValue(TEXT("Clock"), Clock);
}

void UGazeRaySubsystem::DrawLights()
{
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float SetFor = FMath::Clamp(Sky ? Sky->GetExposure() : 8.0f, -2.0f, GazeRayDayEV);
	const float Candela = 1.2f * UE_PI * FMath::Pow(2.0f, SetFor + GazeRayStops);
	int32 Next = 0;
	for (const TPair<uint32, FRay>& Pair : Rays)
	{
		if (Next + 1 >= Lights.Num())
		{
			break;
		}
		const FRay& Ray = Pair.Value;
		const FVector Back = (Ray.Eye - Ray.End).GetSafeNormal();
		const float Beat = 0.85f + 0.15f * FMath::PerlinNoise1D(Clock * 23.0f + static_cast<float>(Pair.Key % 89u));
		const float Power = Candela * GazeRayPower[Ray.Kind] * Beat;
		const TPair<FVector, float> Both[] = {
			{Ray.Eye - Back * Ray.SizeCm, Power * (0.22f * Ray.Fills + 0.5f * Ray.Shows)},  // before the eye, so that it lights its own hide
			{Ray.End + Back * 18.0, Power * 1.6f * Ray.Shows}};
		for (const TPair<FVector, float>& One : Both)
		{
			UPointLightComponent* Light = Lights[Next++];
			const bool bOn = One.Value > 0.01f;
			if (bOn)
			{
				Light->SetWorldLocation(One.Key);
				Light->SetLightColor(GazeRayColours[Ray.Kind]);
				Light->SetIntensity(One.Value);
				++Stats.LitFrames;
			}
			if (Light->IsVisible() != bOn)
			{
				Light->SetVisibility(bOn);
			}
		}
	}
	for (; Next < Lights.Num(); ++Next)
	{
		if (Lights[Next]->IsVisible())
		{
			Lights[Next]->SetVisibility(false);
		}
	}
}

void UGazeRaySubsystem::TouchFx(UBlastFxSubsystem& Blast, const FRay& Ray) const
{
	const FVector Back = (Ray.Eye - Ray.End).GetSafeNormal();
	const FVector At = Ray.End + Back * 5.0;
	const FVector Any = FMath::VRand();
	switch (Ray.Kind)
	{
	case 0:
		Blast.SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, FMath::FRandRange(55.0f, 95.0f), 0.30f, FLinearColor(1.0f, 0.62f, 0.28f), 1.6f);
		Blast.AddEntrySmoke(At, Any * 40.0 + FVector(0.0, 0.0, 90.0), 14.0f, 70.0f, 0.9f, 0.35f, FLinearColor(0.10f, 0.09f, 0.08f), 0.8f);
		break;
	case 1:
		Blast.AddEntrySmoke(At, Any * 70.0 + Back * 60.0 - FVector(0.0, 0.0, 30.0), 16.0f, 90.0f, 1.3f, 0.30f, FLinearColor(0.80f, 0.88f, 0.96f), 0.0f);
		break;
	case 2:
		Blast.AddHazeRing(FMath::Lerp(Ray.Eye, Ray.End, FMath::FRandRange(0.2f, 1.0f)), 6.0f, 85.0f, 0.22f, 0.7f);
		break;
	default:
		Blast.AddEntrySmoke(At, Any * 30.0 + FVector(0.0, 0.0, 45.0), 12.0f, 60.0f, 1.4f, 0.40f, FLinearColor(0.32f, 0.38f, 0.16f), 0.0f);
		break;
	}
}

void UGazeRaySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock = FMath::Fmod(Clock + DeltaTime, 600.0f);
	ReadGazes(DeltaTime);
	if (Rays.IsEmpty() && !Holder)
	{
		return;  // most games, most of the time
	}
	if (!EnsureScene())
	{
		return;
	}
	DrawRays();
	DrawLights();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	for (TPair<uint32, FRay>& Pair : Rays)
	{
		FRay& Ray = Pair.Value;
		Ray.FxIn -= DeltaTime;
		if (Blast && Ray.bBurns && Ray.Shows > 0.5f && Ray.FxIn <= 0.0f)
		{
			Ray.FxIn = GazeRayFxEvery;
			TouchFx(*Blast, Ray);
		}
	}
}
