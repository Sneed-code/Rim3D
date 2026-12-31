#pragma once

#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

#include "BuildLookShared.h"
#include "ColonySim/Defs.h"

/**
 * The same model in other materials (visual.finish in the defs, docs/design/preset-buildings.md "Finishes"): one wall model
 * stands in brick, boards or sheet metal, and its windows in brown wood. `visual.finish` names, for each material slot of the
 * model, the material to lay there; slots it doesn't name keep the model's own.
 */
namespace FinishShared
{
	/** Lays a def's finish on a component that shows one of its models. `bSite`: a building site, drawn with the materials'
	 *  twins (BuildLookShared); without a twin the slot stays as it is. */
	inline void Lay(UStaticMeshComponent& Component, const colony::Def& Def, bool bSite = false)
	{
		const UStaticMesh* Mesh = Component.GetStaticMesh();
		if (!Mesh || !Def.has("visual.finish"))
		{
			return;
		}
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
		{
			const std::string Path = Def.text(("visual.finish." + std::string(TCHAR_TO_UTF8(*Slots[Slot].ImportedMaterialSlotName.ToString()))).c_str());
			UMaterialInterface* Material = Path.empty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(Path.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Material && bSite)
			{
				Material = LoadObject<UMaterialInterface>(nullptr, *BuildLookShared::TwinPath(*Material), nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			if (!Material || Component.GetMaterial(Slot) == Material)
			{
				continue;
			}
			Component.SetMaterial(Slot, Material);
			if (Mesh->IsNaniteEnabled() && !Material->GetUsageByFlag(MATUSAGE_Nanite))
			{
				Component.SetForceDisableNanite(true);  // smooth detail draws an unmarked material grey (UBuildingSubsystem::GetComponent)
			}
		}
	}
}
