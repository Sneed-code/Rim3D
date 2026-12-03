// Live gas-simulation fireballs (sneed 2026-12-03: "wheres the realistic liquid fire? ... doesn't ue5 have this?";
// docs/design/blast-draw.md "Simulated fire"): the NiagaraFluids plugin's 3D gas explosion template, a real fluid
// simulation on the GPU, for the nearest blasts. Each costs a few milliseconds of GPU while it runs, so at most
// Blast.FluidMax run at once, only within Blast.FluidRange of the camera, and each is stopped after Blast.FluidSeconds; the
// rest (and every fire on the ground) use the baked simulation flipbooks (FireSim.h).
#include "BlastFxSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlastFluid, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GBlastFluid(TEXT("Blast.Fluid"), 0, TEXT("Off by default: the stock template drew a flat box in the PC smoke (2026-12-03) until its sources are set up. 1: the nearest blasts are live NiagaraFluids gas simulations; 0: flipbooks only."));
	TAutoConsoleVariable<int32> GBlastFluidMax(TEXT("Blast.FluidMax"), 2, TEXT("Live gas-simulation fireballs at once."));
	TAutoConsoleVariable<float> GBlastFluidRange(TEXT("Blast.FluidRange"), 80.0f, TEXT("Metres from the camera a blast may be a live gas simulation."));
	TAutoConsoleVariable<float> GBlastFluidSeconds(TEXT("Blast.FluidSeconds"), 7.0f, TEXT("Seconds a live gas-simulation fireball runs."));
	TAutoConsoleVariable<float> GBlastFluidScale(TEXT("Blast.FluidScale"), 1.0f, TEXT("Size of a live gas-simulation fireball, times its blast radius over 1.9 m."));
	TAutoConsoleVariable<FString> GBlastFluidSystem(TEXT("Blast.FluidSystem"),
		TEXT("/NiagaraFluids/Templates/Gas/3D/Systems/Grid3D_Gas_Explosion.Grid3D_Gas_Explosion"), TEXT("The NiagaraSystem a live fireball spawns."));
}

bool UBlastFxSubsystem::SpawnFluidBlast(const FVector& Centre, float RadiusM)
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
	if (FluidSims.Num() >= FMath::Max(0, GBlastFluidMax.GetValueOnGameThread()))
	{
		return false;
	}
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		if (FVector::Dist(Camera->GetCameraLocation(), Centre) > GBlastFluidRange.GetValueOnGameThread() * 100.0f)
		{
			return false;
		}
	}
	if (!bFluidTried)
	{
		bFluidTried = true;
		FluidSystem = LoadObject<UNiagaraSystem>(nullptr, *GBlastFluidSystem.GetValueOnGameThread(), nullptr, LOAD_NoWarn | LOAD_Quiet);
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
	if (!FluidSystem)
	{
		return false;
	}
	const float Scale = FMath::Clamp(RadiusM / 1.9f, 0.4f, 4.0f) * FMath::Max(0.05f, GBlastFluidScale.GetValueOnGameThread());
	UNiagaraComponent* Sim = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, FluidSystem, Centre, FRotator::ZeroRotator, FVector(Scale), true, true,
		ENCPoolMethod::None, true);
	if (!Sim)
	{
		return false;
	}
	FluidSims.Add(FFluidSim{Sim, 0.0f});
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
		One.Age += DeltaTime;
		Sim->SetPaused(DeltaTime <= 0.0f);
		if (One.Age > Seconds)
		{
			Sim->DestroyComponent();
			FluidSims.RemoveAtSwap(I);
		}
	}
}
