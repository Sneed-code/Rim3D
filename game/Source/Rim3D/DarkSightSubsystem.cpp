#include "DarkSightSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Lights.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <cmath>

namespace
{
	TAutoConsoleVariable<int32> GDarkSight(
		TEXT("Look.DarkSight"), 1, TEXT("1 lights the pawn you play softly while it stands in a pitch-black room (Settings > Graphics)."), ECVF_Default);
	/** Below this sim light (0 to 1) a roofed cell counts as dark; the fill is full at 0 and gone at this. */
	constexpr float DarkSightBelow = 0.25f;
	/** Peak brightness (candelas), reach (cm) and height over the feet (cm): enough to see walls and furniture by, no more. */
	constexpr float DarkSightCandelas = 90.0f;
	constexpr float DarkSightRadiusCm = 1100.0f;
	constexpr float DarkSightHeightCm = 230.0f;
	/** Fades in and out over about this long (seconds), never popping. */
	constexpr float DarkSightFadeSeconds = 0.8f;
}

bool UDarkSightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDarkSightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDarkSightSubsystem, STATGROUP_Tickables);
}

void UDarkSightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BridgeSource = Collection.InitializeDependency<USimSubsystem>();
}

void UDarkSightSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Light = nullptr;
	Super::Deinitialize();
}

void UDarkSightSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	float Want = 0.0f;
	FVector At = FVector::ZeroVector;
	if (GDarkSight.GetValueOnGameThread() != 0 && Sim && Protagonist && Protagonist->GetControlled() != colony::kNoEntity &&
		Bridge->GetBlendedLocation(Protagonist->GetControlled(), At))
	{
		if (const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()))
		{
			const colony::CellPos Cell{static_cast<int>(std::floor(Me->x)), static_cast<int>(std::floor(Me->y)), Me->level};
			if (!Sim->lights().underOpenSky(Cell))
			{
				Want = FMath::Clamp(1.0f - Sim->lights().lightAt(Cell) / DarkSightBelow, 0.0f, 1.0f);
			}
		}
	}
	Strength = FMath::FInterpConstantTo(Strength, Want, DeltaTime, 1.0f / DarkSightFadeSeconds);
	if (Strength <= 0.001f)
	{
		if (Light && Light->IsVisible())
		{
			Light->SetVisibility(false);
		}
		return;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("DarkSightRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetAttenuationRadius(DarkSightRadiusCm);
		Light->SetSourceRadius(60.0f);
		Light->SetSoftSourceRadius(120.0f);
		Light->SetLightColor(FLinearColor(0.78f, 0.84f, 1.0f));  // cool moonlight grey, not a torch
		Light->SetCastShadows(false);
		Light->SetSpecularScale(0.2f);
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
	}
	if (Light)
	{
		Light->SetWorldLocation(At + FVector(0.0, 0.0, DarkSightHeightCm));
		// By day the eye is used to far more light: the glow follows it, or it would be lost (light.md).
		const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
		const float ByDay = Sky ? FMath::Pow(2.0f, FMath::Clamp((Sky->GetIndoorMinEV() + 6.5f) * 0.1f, 0.0f, 2.0f)) : 1.0f;
		Light->SetIntensity(DarkSightCandelas * Strength * ByDay);
		if (!Light->IsVisible())
		{
			Light->SetVisibility(true);
		}
	}
}
