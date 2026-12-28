#include "LampSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "FrameCost.h"
#include "LampShared.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "Stats/Stats.h"

namespace
{
	TAutoConsoleVariable<float> GLampNight(TEXT("Lamps.Night"), -1.0f,
		TEXT("How dark it is for lamps: -1 as the sky has it, 0 (day, all off) to 1 (night, all on)."), ECVF_Default);
}

void ULampSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<USkySubsystem>();
	LampCollection = LoadObject<UMaterialParameterCollection>(nullptr, LampShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

bool ULampSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULampSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULampSubsystem, STATGROUP_Tickables);
}

void ULampSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("lamp");
	Super::Tick(DeltaTime);
	UntilLook -= DeltaTime;
	if (UntilLook > 0.0f)
	{
		return;
	}
	UntilLook = 0.1f;
	UWorld* World = GetWorld();
	const float Held = GLampNight.GetValueOnGameThread();
	const USkySubsystem* Sky = World ? World->GetSubsystem<USkySubsystem>() : nullptr;
	const USimSubsystem* Sim = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	// Without a colony's sky (the title, a test scene) lamps burn: those places light themselves.
	Night = Held >= 0.0f ? FMath::Min(Held, 1.0f) : Sky && Sim && Sim->GetSim() ? LampShared::NightOf(Sky->GetState().SunElevation) : 1.0f;
	if (LampCollection && FMath::Abs(Night - Written) > 0.002f)
	{
		if (UMaterialParameterCollectionInstance* Shown = World->GetParameterCollectionInstance(LampCollection))
		{
			Shown->SetScalarParameterValue(LampShared::NightParam, Night);
			Written = Night;
		}
	}
}
