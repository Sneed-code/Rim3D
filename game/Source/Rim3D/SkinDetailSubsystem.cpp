#include "SkinDetailSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Stats/Stats.h"

#include "FrameCost.h"
#include "MakeHumanArt.h"

namespace
{
	TAutoConsoleVariable<int32> GPawnSkinDetail(TEXT("Pawns.SkinDetail"), 1,
		TEXT("1: nails, creases, veins, freckles and the rest of the new skin detail on every pawn (docs/design/skin-rules.md); 0: the skin as it was. Live."), ECVF_Default);
}

bool IsSkinDetailOn()
{
	return GPawnSkinDetail.GetValueOnGameThread() != 0;
}

void USkinDetailSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("skin detail");
	Super::Tick(DeltaTime);
	const int32 Wanted = IsSkinDetailOn() ? 1 : 0;
	if (Wanted == Shown)
	{
		return;
	}
	if (!bLookedForCollection)
	{
		bLookedForCollection = true;
		Collection = LoadObject<UMaterialParameterCollection>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinDetailCollectionName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	Shown = Wanted;
	if (Collection && GetWorld())
	{
		if (UMaterialParameterCollectionInstance* Instance = GetWorld()->GetParameterCollectionInstance(Collection))
		{
			Instance->SetScalarParameterValue(SkinDetailOnParam, static_cast<float>(Wanted));
		}
	}
}

TStatId USkinDetailSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkinDetailSubsystem, STATGROUP_Tickables);
}
