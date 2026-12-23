#pragma once

#include "CoreMinimal.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "LampShared.h"
#include "Materials/Material.h"
#include "UObject/UObjectGlobals.h"

/** The lamp material for whoever imports a model (docs/design/lamps.md): slots named RimLamp belong to it, whoever made the model. */
namespace LampArt
{
	/** Is this a lamp's slot? An importer may put a number behind the name. */
	inline bool IsLamp(const FString& Slot)
	{
		return Slot == LampShared::SlotName || Slot.StartsWith(FString(LampShared::SlotName) + TEXT("_")) || Slot.StartsWith(FString(LampShared::SlotName) + TEXT("."));
	}

	/** M_RimLamp, or null before -run=LampArt. */
	inline UMaterial* Material()
	{
		return LoadObject<UMaterial>(nullptr, LampShared::MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** A lens keeps its place in numbers up to 30 (LampShader.hlsl), too coarse for half precision. */
	inline void SetPrecision(UStaticMesh* Mesh)
	{
		for (int32 Lod = 0; Lod < Mesh->GetNumSourceModels(); ++Lod)
		{
			Mesh->GetSourceModel(Lod).BuildSettings.bUseFullPrecisionUVs = true;
		}
	}

	/** Puts M_RimLamp on a model's lamp slots. True if it has any; the caller saves the model. */
	inline bool Bind(UStaticMesh* Mesh)
	{
		bool bAny = false;
		UMaterial* Lamp = Mesh ? Material() : nullptr;
		for (int32 Slot = 0; Lamp && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			const FStaticMaterial& Row = Mesh->GetStaticMaterials()[Slot];
			if (IsLamp(Row.ImportedMaterialSlotName.ToString()) || IsLamp(Row.MaterialSlotName.ToString()))
			{
				if (!bAny)
				{
					SetPrecision(Mesh);
				}
				Mesh->SetMaterial(Slot, Lamp);
				bAny = true;
			}
		}
		return bAny;
	}

	/** The same for a moving model. */
	inline bool Bind(USkeletalMesh* Mesh)
	{
		UMaterial* Lamp = Mesh ? Material() : nullptr;
		if (!Lamp)
		{
			return false;
		}
		TArray<FSkeletalMaterial> Slots = Mesh->GetMaterials();
		bool bAny = false;
		for (FSkeletalMaterial& Row : Slots)
		{
			if ((IsLamp(Row.ImportedMaterialSlotName.ToString()) || IsLamp(Row.MaterialSlotName.ToString())) && Row.MaterialInterface != Lamp)
			{
				Row.MaterialInterface = Lamp;
				bAny = true;
			}
		}
		if (bAny)
		{
			Mesh->SetMaterials(Slots);
			Mesh->MarkPackageDirty();
		}
		return bAny;
	}
}
