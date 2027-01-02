// Live gas-simulation fireballs (sneed 2026-12-03: "wheres the realistic liquid fire? ... doesn't ue5 have this?";
// docs/design/blast-draw.md "Simulated fire"): the NiagaraFluids plugin's 3D gas explosion template, a real fluid
// simulation on the GPU, for the nearest blasts. Each costs a few milliseconds of GPU while it runs, so at most
// Blast.FluidMax run at once, only within Blast.FluidRange of the camera, and each is stopped after Blast.FluidSeconds; the
// rest use the baked simulation flipbooks (FireSim.h). An incendiary's burst is one too (NS_LiveFire_Burst).
#include "BlastFxSubsystem.h"
#include "GameFireSubsystem.h"
#include "LiveFireSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SpellGasSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlastFluid, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GBlastFluid(TEXT("Blast.Fluid"), 1, TEXT("1: the nearest blasts are live NiagaraFluids gas simulations (the LiveFireArt copy NS_LiveFire_Blast, its bounds box off; docs/design/live-fire.md); 0: flipbooks only."));
	TAutoConsoleVariable<int32> GBlastFluidMax(TEXT("Blast.FluidMax"), 6, TEXT("Live gas-simulation fireballs at once."));
	TAutoConsoleVariable<float> GBlastFluidRange(TEXT("Blast.FluidRange"), 300.0f, TEXT("Metres from the camera a blast may be a live gas simulation."));
	TAutoConsoleVariable<float> GBlastFluidSeconds(TEXT("Blast.FluidSeconds"), 7.0f, TEXT("Seconds a live gas-simulation fireball runs."));
	TAutoConsoleVariable<int32> GBlastFluidRes(TEXT("Blast.FluidRes"), 128, TEXT("Cells along the longest side of a live fireball's simulation."));
	TAutoConsoleVariable<float> GBlastFluidScale(TEXT("Blast.FluidScale"), 1.0f, TEXT("Size of a live gas-simulation fireball, times its blast radius over 1.9 m."));
	TAutoConsoleVariable<float> GBlastBurstScale(TEXT("Blast.BurstScale"), 1.0f, TEXT("Size of an incendiary's live burst (NS_LiveFire_Burst), times its blast radius over 1.5 m."));
	TAutoConsoleVariable<float> GBlastBurstSeconds(TEXT("Blast.BurstSeconds"), 9.0f, TEXT("Seconds an incendiary's live burst runs (its fire burns on as the live ground fire of its pools)."));
	TAutoConsoleVariable<FString> GBlastFluidSystem(TEXT("Blast.FluidSystem"),
		TEXT("/NiagaraFluids/Templates/Gas/3D/Systems/Grid3D_Gas_Explosion.Grid3D_Gas_Explosion"), TEXT("The NiagaraSystem a live fireball spawns."));
}

bool UBlastFxSubsystem::SpawnFluidBlast(const FVector& Centre, float RadiusM, bool bFireBurst)
{
	UWorld* World = GetWorld();
	if (!World || GBlastFluid.GetValueOnGameThread() == 0)
	{
		return false;
	}
	for (int32 I = FluidSims.Num() - 1; I >= 0; --I)
	{
		if (!FluidSims[I].Component.IsValid())
		{
			FluidSims.RemoveAtSwap(I);
		}
	}
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		if (FVector::Dist(Camera->GetCameraLocation(), Centre) > GBlastFluidRange.GetValueOnGameThread() * 100.0f)
		{
			return false;
		}
	}
	// The new fire (docs/design/wild-fire.md): the live gas of the fireball spell, which goes round walls, things and people.
	if (const UGameFireSubsystem* Wild = World->GetSubsystem<UGameFireSubsystem>(); Wild && Wild->IsOn())
	{
		USpellGasSubsystem* Gas = World->GetSubsystem<USpellGasSubsystem>();
		const USimSubsystem* Source = World->GetSubsystem<USimSubsystem>();
		if (Gas && Source && Source->GetSim())
		{
			const colony::Map& Map = Source->GetSim()->map();
			const FVector Local = (Centre - Source->GetWorldOrigin()) * 0.01;
			const float X = static_cast<float>(Local.X);
			const float Y = static_cast<float>(Local.Y);
			// The highest floor under it.
			int32 Level = 0;
			for (int32 L = 1; L < colony::Map::kLevels; ++L)
			{
				const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), L};
				Level = Map.inBounds(Cell) && Map.hasUpperChunk(Cell) && Source->SimToWorld(X, Y, L).Z < Centre.Z + 30.0 ? L : Level;
			}
			const FVector Floor = Source->SimToWorld(X, Y, Level);
			const FVector Heart(Centre.X, Centre.Y, FMath::Max(Centre.Z, Floor.Z + (bFireBurst ? 25.0 : 60.0)));
			if (Gas->BurstBare(Floor, bFireBurst ? 1.3f * RadiusM : RadiusM, Heart, Level))
			{
				++FluidBlasts;
				return true;
			}
		}
	}
	if (FluidSims.Num() >= FMath::Max(0, GBlastFluidMax.GetValueOnGameThread()))
	{
		return false;
	}
	if (!bFluidTried)
	{
		bFluidTried = true;
		FluidSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Rim3D/Generated/LiveFire/NS_LiveFire_Blast.NS_LiveFire_Blast"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!FluidSystem)
		{
			FluidSystem = LoadObject<UNiagaraSystem>(nullptr, *GBlastFluidSystem.GetValueOnGameThread(), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (!FluidSystem)
		{
			UE_LOG(LogBlastFluid, Warning, TEXT("No %s (is the NiagaraFluids plugin on?): blasts use the flipbooks only"), *GBlastFluidSystem.GetValueOnGameThread());
		}
		else
		{
			// Its user parameters, once, so they can be tuned (Blast.FluidScale and friends).
			TArray<FNiagaraVariable> Params;
			FluidSystem->GetExposedParameters().GetUserParameters(Params);
			for (const FNiagaraVariable& Param : Params)
			{
				UE_LOG(LogBlastFluid, Display, TEXT("Fluid fireball user parameter: %s (%s)"), *Param.GetName().ToString(), *Param.GetType().GetName());
			}
		}
	}
	if (bFireBurst && !bBurstTried)
	{
		bBurstTried = true;
		BurstSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Rim3D/Generated/LiveFire/NS_LiveFire_Burst.NS_LiveFire_Burst"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!BurstSystem)
		{
			UE_LOG(LogBlastFluid, Warning, TEXT("No NS_LiveFire_Burst (art step live-fire): an incendiary bursts as the blast fireball"));
		}
	}
	UNiagaraSystem* System = bFireBurst && BurstSystem ? BurstSystem.Get() : FluidSystem.Get();
	if (!System)
	{
		return false;
	}
	// An incendiary's burst is a wide, low rolling ball of burning fuel (sneed 2026-12-14: the incendiary launcher's burst
	// was a flat painted white blob): a live gas fireball like a blast's, sized to the splash.
	const float Scale = bFireBurst ? FMath::Clamp(RadiusM / 1.5f, 0.5f, 4.0f) * FMath::Max(0.05f, GBlastBurstScale.GetValueOnGameThread())
								   : FMath::Clamp(RadiusM / 1.9f, 0.4f, 4.0f) * FMath::Max(0.05f, GBlastFluidScale.GetValueOnGameThread());
	UNiagaraComponent* Sim = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Centre, FRotator::ZeroRotator, FVector(Scale), true, false,
		ENCPoolMethod::None, true);
	if (!Sim)
	{
		return false;
	}
	if (ULiveFireSubsystem* Live = World->GetSubsystem<ULiveFireSubsystem>())
	{
		Live->ConfigureSim(*Sim, *System, FMath::Clamp(GBlastFluidRes.GetValueOnGameThread(), 16, 512));
	}
	Sim->Activate(true);
	FFluidSim& Made = FluidSims.Add_GetRef(FFluidSim{Sim, 0.0f});
	Made.Seconds = bFireBurst ? GBlastBurstSeconds.GetValueOnGameThread() : 0.0f;
	++FluidBlasts;
	return true;
}

void UBlastFxSubsystem::UpdateFluid(float DeltaTime)
{
	const float Seconds = FMath::Max(0.5f, GBlastFluidSeconds.GetValueOnGameThread());
	for (int32 I = FluidSims.Num() - 1; I >= 0; --I)
	{
		FFluidSim& One = FluidSims[I];
		UNiagaraComponent* Sim = One.Component.Get();
		if (!Sim)
		{
			FluidSims.RemoveAtSwap(I);
			continue;
		}
		// In stopped time a fresh blast swells for a moment and then hangs there.
		const float FluidDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), One.Age, DeltaTime);
		One.Age += FluidDelta;
		Sim->SetPaused(DeltaTime <= 0.0f);
		Sim->SetCustomTimeDilation(DeltaTime > 0.0f ? FluidDelta / DeltaTime : 1.0f);
		if (One.Age > (One.Seconds > 0.0f ? One.Seconds : Seconds))
		{
			Sim->DestroyComponent();
			FluidSims.RemoveAtSwap(I);
		}
	}
}
