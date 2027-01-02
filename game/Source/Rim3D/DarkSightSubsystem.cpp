#include "DarkSightSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ActionBar.h"
#include "InsectLairSubsystem.h"
#include "KeyBindings.h"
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
	/** The dark vision talent: outdoors too, from this sim light down, brighter and further than the plain fill. */
	constexpr float DarkSightTalentBelow = 0.45f;
	constexpr float DarkSightTalentCandelas = 260.0f;
	constexpr float DarkSightTalentRadiusCm = 2600.0f;
	/** Night vision: stops brighter in the dark and by day, and how fast it comes and goes (seconds). */
	constexpr float DarkSightNightStops = 3.2f;
	constexpr float DarkSightNightDayStops = 0.8f;
	constexpr float DarkSightNightSeconds = 0.35f;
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
	NightPicture = nullptr;
	Super::Deinitialize();
}

void UDarkSightSubsystem::MakeParts()
{
	if (Holder)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return;
	}
	UInsectLairSubsystem::KeepWithLair(Holder);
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
	Light->SetVisibility(false);
	Light->SetupAttachment(Root);
	Light->RegisterComponent();

	// Night vision's picture, over the sky's own exposure and grade (SkySubsystem: priority 5).
	NightPicture = NewObject<UPostProcessComponent>(Holder);
	NightPicture->bUnbound = true;
	NightPicture->Priority = 20.0f;
	NightPicture->BlendWeight = 0.0f;
	NightPicture->bEnabled = false;
	{
		FPostProcessSettings& P = NightPicture->Settings;
		P.bOverride_AutoExposureBias = true;
		P.AutoExposureBias = DarkSightNightStops;
		P.bOverride_ColorSaturation = true;
		P.ColorSaturation = FVector4(0.12, 0.12, 0.12, 1.0);  // nearly one colour, as through an image tube
		P.bOverride_ColorGain = true;
		P.ColorGain = FVector4(0.55, 1.15, 0.72, 1.0);
		P.bOverride_ColorContrast = true;
		P.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);
		P.bOverride_FilmGrainIntensity = true;
		P.FilmGrainIntensity = 0.35f;
		P.bOverride_VignetteIntensity = true;
		P.VignetteIntensity = 0.85f;
		P.bOverride_BloomIntensity = true;
		P.BloomIntensity = 1.1f;  // lamps flare
	}
	NightPicture->SetupAttachment(Root);
	NightPicture->RegisterComponent();
}

void UDarkSightSubsystem::ShowNightVision(float Dark)
{
	if (!NightPicture)
	{
		return;
	}
	NightPicture->bEnabled = NightStrength > 0.001f;
	NightPicture->BlendWeight = FMath::SmoothStep(0.0f, 1.0f, NightStrength);
	NightPicture->Settings.AutoExposureBias = FMath::Lerp(DarkSightNightDayStops, DarkSightNightStops, Dark);
}

void UDarkSightSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	float Want = 0.0f;
	bool bTalent = false;
	const bool bOnFoot = Protagonist && Protagonist->IsDirectMode();
	FVector At = FVector::ZeroVector;
	if (Sim && Protagonist && Protagonist->GetControlled() != colony::kNoEntity &&
		Bridge->GetBlendedLocation(Protagonist->GetControlled(), At))
	{
		const colony::Entity Mine = Protagonist->GetControlled();
		for (const colony::TalentView& Talents : Bridge->GetCurrentSnapshot().talents)
		{
			bTalent = bTalent || (Talents.pawn == Mine && Talents.darkVision);
		}
		if (const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(Mine))
		{
			const colony::CellPos Cell{static_cast<int>(std::floor(Me->x)), static_cast<int>(std::floor(Me->y)), Me->level};
			const float CellLight = Sim->lights().lightAt(Cell);
			if (bTalent)
			{
				Want = FMath::Clamp(1.0f - CellLight / DarkSightTalentBelow, 0.0f, 1.0f);
			}
			else if (GDarkSight.GetValueOnGameThread() != 0 && !Sim->lights().underOpenSky(Cell))
			{
				Want = FMath::Clamp(1.0f - CellLight / DarkSightBelow, 0.0f, 1.0f);
			}
			NightDark = FMath::FInterpTo(NightDark, FMath::Clamp(1.0f - CellLight / 0.7f, 0.0f, 1.0f), DeltaTime, 2.5f);
		}
	}
	if (!bTalent)
	{
		bNightVision = false;
	}
	else if (bOnFoot && !Rim3DKeys::AreGameKeysBlocked())
	{
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Rim3DKeys::WasPressed(PC, Rim3DBar::ActionOf(TEXT("talent:DarkVision"))))
		{
			ToggleNightVision();
		}
	}
	NightStrength = FMath::FInterpConstantTo(NightStrength, bNightVision && bOnFoot ? 1.0f : 0.0f, DeltaTime, 1.0f / DarkSightNightSeconds);
	Strength = FMath::FInterpConstantTo(Strength, Want, DeltaTime, 1.0f / DarkSightFadeSeconds);
	TalentShare = FMath::FInterpConstantTo(TalentShare, bTalent ? 1.0f : 0.0f, DeltaTime, 1.0f / DarkSightFadeSeconds);
	if (Strength > 0.001f || NightStrength > 0.001f)
	{
		MakeParts();
	}
	ShowNightVision(NightDark);
	if (!Light)
	{
		return;
	}
	const bool bLit = Strength > 0.001f;
	if (bLit)
	{
		Light->SetWorldLocation(At + FVector(0.0, 0.0, DarkSightHeightCm));
		// By day the eye is used to far more light: the glow follows it, or it would be lost (light.md).
		const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
		const float ByDay = Sky ? FMath::Pow(2.0f, FMath::Clamp((Sky->GetIndoorMinEV() + 6.5f) * 0.1f, 0.0f, 2.0f)) : 1.0f;
		Light->SetIntensity(FMath::Lerp(DarkSightCandelas, DarkSightTalentCandelas, TalentShare) * Strength * ByDay);
		Light->SetAttenuationRadius(FMath::Lerp(DarkSightRadiusCm, DarkSightTalentRadiusCm, TalentShare));
	}
	if (Light->IsVisible() != bLit)
	{
		Light->SetVisibility(bLit);
	}
}
