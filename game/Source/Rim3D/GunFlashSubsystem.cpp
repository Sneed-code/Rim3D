// The muzzle flash of every gun and its light (docs/design/gun-flash.md).
#include "GunFlashSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "BlastFxSubsystem.h"
#include "InsectLairSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SlowTime.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GGunFlashEnable(TEXT("GunFlash.Enable"), 1, TEXT("1 draws muzzle flashes and their light, 0 neither."), ECVF_Default);
	TAutoConsoleVariable<float> GGunFlashLight(TEXT("GunFlash.Light"), 1.0f, TEXT("Times the light of muzzle flashes and of shots in flight."), ECVF_Default);
	TAutoConsoleVariable<int32> GGunFlashShadows(TEXT("GunFlash.Shadows"), 2, TEXT("How many of the muzzle flash lights cast shadows (near ones only), so they don't shine through walls."), ECVF_Default);

	constexpr int32 GunFlashLightCount = 8;
	constexpr float GunFlashLightMaxMetres = 140.0f;   // farther from the camera a shot has only its picture
	constexpr float GunFlashShadowMetres = 20.0f;
	constexpr float GunFlashAheadCm = 25.0f;           // the light burns this far in front of the muzzle, off the gun itself
	constexpr float GunFlashSameSpotCm = 25.0f;        // a steady gun's light stays put, so its shadows needn't be drawn again
	constexpr float GunFlashOldCandelas = 2500.0f;     // the fixed light a rifle's flash had
}

void UGunFlashSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UGunFlashSubsystem::Deinitialize()
{
	Lights.Reset();
	Lit.Reset();
	Holder = nullptr;
	Super::Deinitialize();
}

bool UGunFlashSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGunFlashSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGunFlashSubsystem, STATGROUP_Tickables);
}

void UGunFlashSubsystem::EnsureLights()
{
	if (Holder && !Lights.IsEmpty())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return;
	}
	UInsectLairSubsystem::KeepWithLair(Holder);
	USceneComponent* Root = NewObject<USceneComponent>(Holder);
	Root->SetMobility(EComponentMobility::Movable);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Lights.Reset();
	Lit.Reset();
	for (int32 I = 0; I < GunFlashLightCount; ++I)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(Holder);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(0.0f);
		Lamp->SetSourceRadius(4.0f);
		Lamp->SetCastShadows(false);
		// Direct light only: bounced light is gathered over many frames, so a flash's would glow on after it.
		Lamp->SetIndirectLightingIntensity(0.0f);
		Lamp->SetVolumetricScatteringIntensity(0.4f);
		Lamp->SetupAttachment(Root);
		Lamp->RegisterComponent();
		Lamp->SetVisibility(false);
		Lights.Add(Lamp);
		Lit.AddDefaulted();
	}
}

float UGunFlashSubsystem::CameraEV() const
{
	const USkySubsystem* Sky = GetWorld() ? GetWorld()->GetSubsystem<USkySubsystem>() : nullptr;
	if (!Sky)
	{
		return 10.0f;
	}
	// What the camera really is at (a dim room is a few stops under the open air), once it is known.
	const float Seen = Sky->GetMeasuredExposure();
	return Seen > -50.0f ? Seen : Sky->GetExposure();
}

float UGunFlashSubsystem::GetLightScale() const
{
	return colony::draw::flashCandelas(colony::draw::GunFlashLook{}, CameraEV()) / GunFlashOldCandelas * FMath::Max(0.0f, GGunFlashLight.GetValueOnGameThread());
}

void UGunFlashSubsystem::Fire(uint32 Shooter, const FVector& Muzzle, const FVector& Direction, const colony::draw::GunFlashLook& Look)
{
	if (Look.kind == colony::draw::FlashKind::None)
	{
		return;
	}
	++Fired;
	if (GGunFlashEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const FVector Way = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Pictures += Blast->SpawnGunFlash(Muzzle, Way, Look, bHold) ? 1 : 0;
	}
	Light(Shooter, Muzzle + Way * GunFlashAheadCm, Look);
}

void UGunFlashSubsystem::Glint(const FVector& At, const FLinearColor& Color, float Share)
{
	colony::draw::GunFlashLook Look;
	Look.light = Share;
	Look.r = Color.R;
	Look.g = Color.G;
	Look.b = Color.B;
	Light(0, At, Look);
}

void UGunFlashSubsystem::Light(uint32 Shooter, const FVector& At, const colony::draw::GunFlashLook& Look)
{
	if (GGunFlashEnable.GetValueOnGameThread() == 0 || GGunFlashLight.GetValueOnGameThread() <= 0.0f)
	{
		return;
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : At;
	const float Metres = static_cast<float>(FVector::Dist(Eye, At) / 100.0);
	if (Metres > GunFlashLightMaxMetres)
	{
		return;
	}
	EnsureLights();
	std::vector<colony::draw::FlashSlot> Slots;
	Slots.reserve(static_cast<size_t>(Lights.Num()));
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		colony::draw::FlashSlot Slot;
		Slot.shooter = Lit[I].Shooter;
		Slot.lit = Lit[I].bOn;
		Slot.distance = Lights[I] ? static_cast<float>(FVector::Dist(Eye, Lights[I]->GetComponentLocation()) / 100.0) : 0.0f;
		Slots.push_back(Slot);
	}
	const int32 Index = colony::draw::pickFlashLight(Slots, Shooter, Metres);
	if (!Lights.IsValidIndex(Index) || !Lights[Index])
	{
		return;
	}
	UPointLightComponent* Lamp = Lights[Index];
	FLit& State = Lit[Index];
	const bool bSameGun = Shooter != 0 && State.Shooter == Shooter;
	State = FLit();
	State.Shooter = Shooter;
	State.bOn = true;
	State.LastFrame = GFrameCounter;
	State.Peak = colony::draw::flashCandelas(Look, CameraEV()) * GGunFlashLight.GetValueOnGameThread();
	if (!bSameGun || FVector::Dist(Lamp->GetComponentLocation(), At) > GunFlashSameSpotCm)
	{
		Lamp->SetWorldLocation(At);
	}
	// Near flashes stay on their side of a wall; far ones, and those past the first few, are too short to notice.
	int32 Casting = 0;
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		Casting += I != Index && Lit[I].bOn && Lights[I] && Lights[I]->CastShadows ? 1 : 0;
	}
	const bool bShadows = Metres < GunFlashShadowMetres && Casting < GGunFlashShadows.GetValueOnGameThread();
	if (static_cast<bool>(Lamp->CastShadows) != bShadows)
	{
		Lamp->SetCastShadows(bShadows);
	}
	Lamp->SetLightColor(FLinearColor(Look.r, Look.g, Look.b));
	Lamp->SetAttenuationRadius(colony::draw::flashReach(Look) * 100.0f);
	Lamp->SetIntensity(State.Peak);
	Lamp->SetVisibility(true);
	++LightsGiven;
}

void UGunFlashSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	// Real time at any game speed, frozen while the game is paused.
	const bool bRunning = !bHold && (!Source || Source->GetSpeed() > 0);
	for (int32 I = 0; I < Lit.Num(); ++I)
	{
		FLit& State = Lit[I];
		// One lit in this very frame hasn't been drawn yet: it stays as it is, whichever part ticks first.
		if (!State.bOn || !bRunning || State.LastFrame == GFrameCounter)
		{
			continue;
		}
		State.LastFrame = GFrameCounter;
		State.Age += Rim3DSlowTime::EffectSeconds(GetWorld(), State.Age, DeltaTime);  // (gone before stopped time would hold it)
		++State.Drawn;
		const float Share = colony::draw::flashStrength(State.Age, State.Drawn);
		UPointLightComponent* Lamp = Lights[I];
		if (Share <= 0.0f)
		{
			State.bOn = false;
			FewestFrames = FewestFrames == 0 ? State.Drawn : FMath::Min(FewestFrames, State.Drawn);
		}
		if (Lamp)
		{
			Lamp->SetIntensity(State.Peak * Share);
			Lamp->SetVisibility(State.bOn);
		}
	}
}

void UGunFlashSubsystem::SetHold(bool bInHold)
{
	bHold = bInHold;
	if (!bHold)
	{
		if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			Blast->ReleaseGunFlashes();
		}
	}
}

int32 UGunFlashSubsystem::GetLitNow() const
{
	int32 Count = 0;
	for (const FLit& State : Lit)
	{
		Count += State.bOn ? 1 : 0;
	}
	return Count;
}

float UGunFlashSubsystem::GetBrightestCandelas() const
{
	float Best = 0.0f;
	for (int32 I = 0; I < Lit.Num(); ++I)
	{
		Best = Lit[I].bOn && Lights[I] ? FMath::Max(Best, Lights[I]->Intensity) : Best;
	}
	return Best;
}
