#pragma once

// Our copy of the MetaHuman hair material, for the strand hair we grow (HairGroomsCommandlet; sneed 2026-12-10: "hair
// streaks, ends colours slider scale does nothing for any hair colour").
//
// Why the sliders did nothing: MetaHuman's M_hair_v4 takes both from data its own grooms carry and ours do not. The
// sun-lightened ends (Ombre) read the groom's baked per-point colour (Hair Attributes "BaseColor"), a root-to-tip ramp
// on MetaHuman's grooms; ours have no colour attribute, so it read 0 everywhere and the ends never changed. The streaks
// (Highlights) read a mask texture at each strand's root UV; ours have no root UVs and the mask is Unreal's flat default
// texture, so every strand got the same value. The Alembic files grow_hair.py writes carry neither attribute.
//
// The copy feeds both from what every groom has: the ombre ramp from the strand's own coordinate root to tip (Hair
// Attributes "U"), and the streak pattern from each strand's random seed, hashed into a few lighter strands (in a copy of
// MF_Hair_SecondaryColors, where the mask texture was). Every other part of the look (melanin, redness, dye, the
// highlights' own colours) is MetaHuman's, through MI_Rim3D_Hair, which copies MI_Hair's values.

#include "CoreMinimal.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionHairAttributes.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/CoreMisc.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace Rim3DHairColour
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/HairColour");
	inline const TCHAR* const MaterialName = TEXT("M_Rim3D_Hair");
	inline const TCHAR* const InstanceName = TEXT("MI_Rim3D_Hair");
	inline const TCHAR* const FunctionName = TEXT("MF_Rim3D_HairSecondaryColors");
	// Hair Attributes outputs (MaterialExpressions.cpp, UMaterialExpressionHairAttributes): U 0, Seed 4.
	constexpr int32 AttributeU = 0;
	constexpr int32 AttributeSeed = 4;

	inline bool Save(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** A copy of Source named Name in Folder, made afresh (an older copy would keep its old graph). */
	inline UObject* FreshCopy(IAssetTools& Tools, const FString& Name, UObject* Source)
	{
		// The old copy is only loaded to be moved out of the way. Copies saved before 2026-12-10 kept the source's
		// editor-only data name, and loading one logs a material error that fails the art step although the data is
		// carried over, so the material log is quiet while it loads.
		FSelfRegisteringExec::StaticExec(nullptr, TEXT("log LogMaterial off"), *GLog);
		UObject* Old = LoadObject<UObject>(nullptr, *(FString(Folder) / Name + TEXT(".") + Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
		FSelfRegisteringExec::StaticExec(nullptr, TEXT("log LogMaterial Log"), *GLog);
		if (Old)
		{
			// The copy is made into the same package, which stays marked as loaded from disk; duplication runs PostLoad,
			// and a material function in a loaded package whose editor-only data wasn't loaded logs "missing editor-only
			// data" (an error that fails the art step). The package's contents are made afresh here, so it no longer
			// counts as loaded.
			Old->GetPackage()->ClearFlags(RF_WasLoaded);
			Old->Rename(*(Name + TEXT("_Old") + FGuid::NewGuid().ToString()), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		UObject* Copy = Tools.DuplicateAsset(Name, Folder, Source);
		// A duplicated material function keeps its editor-only data under the source's name (<Source>EditorOnlyData);
		// give it the name the engine looks for (<Name>EditorOnlyData) so the saved copy loads cleanly.
		if (auto* Function = Cast<UMaterialFunctionInterface>(Copy))
		{
			UObject* EditorOnly = Function->GetEditorOnlyData();
			const FString Want = Name + TEXT("EditorOnlyData");
			if (EditorOnly && EditorOnly->GetName() != Want)
			{
				if (UObject* Clash = StaticFindObject(nullptr, Function, *Want))
				{
					Clash->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
				}
				EditorOnly->Rename(*Want, Function, REN_DontCreateRedirectors | REN_NonTransactional);
			}
		}
		return Copy;
	}

	inline UMaterialExpressionCustom* MakeCustom(UMaterial* Material, UMaterialFunction* Function, int32 X, int32 Y, const TCHAR* Description,
		ECustomMaterialOutputType Output, const TCHAR* Code)
	{
		auto* Custom = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpressionEx(Material, Function, UMaterialExpressionCustom::StaticClass(), nullptr, X, Y));
		Custom->Description = Description;
		Custom->OutputType = Output;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	/** MF_Hair_SecondaryColors with its highlights mask texture swapped for a per-strand hash of the coordinates it was
	 *  sampled at (our root "UVs" are made from each strand's seed): about one strand in six comes out light, the rest
	 *  near 0, so the material's own blending turns them into fine lighter streaks. Returns how many links were moved. */
	inline int32 FixSecondaryColors(UMaterialFunction* Function)
	{
		UMaterialExpressionTextureSampleParameter2D* Mask = nullptr;
		for (UMaterialExpression* Expr : Function->GetExpressions())
		{
			if (auto* Sample = Cast<UMaterialExpressionTextureSampleParameter2D>(Expr); Sample && Sample->ParameterName == TEXT("HighlightsMask"))
			{
				Mask = Sample;
			}
		}
		if (!Mask)
		{
			return 0;
		}
		UMaterialExpressionCustom* Hash = MakeCustom(nullptr, Function, Mask->MaterialExpressionEditorX, Mask->MaterialExpressionEditorY + 220,
			TEXT("Streak pattern from the strand's seed (no mask texture)"), CMOT_Float1,
			TEXT("float h = frac(sin(dot(floor(UV * 8192.0), float2(12.9898, 78.233))) * 43758.5453);\n"
				 "return smoothstep(0.78, 0.95, h);"));
		FCustomInput& In = Hash->Inputs.AddDefaulted_GetRef();
		In.InputName = TEXT("UV");
		In.Input = Mask->Coordinates;
		int32 Moved = 0;
		for (UMaterialExpression* Expr : Function->GetExpressions())
		{
			if (!Expr || Expr == Hash)
			{
				continue;
			}
			for (FExpressionInputIterator It{Expr}; It; ++It)
			{
				if (It->Expression == Mask)
				{
					It->Connect(0, Hash);
					++Moved;
				}
			}
		}
		return Moved;
	}

	/**
	 * Makes M_Rim3D_Hair (and MF_Rim3D_HairSecondaryColors) from MetaHumanHair's parent material and MI_Rim3D_Hair with
	 * MetaHumanHair's values; returns the instance, or MetaHumanHair itself when the graph is not as expected (the old
	 * look, sliders without effect, never a broken material).
	 */
	inline UMaterialInterface* Make(UMaterialInterface* MetaHumanHair, FString& OutReport)
	{
		UMaterial* Source = MetaHumanHair ? MetaHumanHair->GetMaterial() : nullptr;
		if (!Source)
		{
			OutReport = TEXT("no MetaHuman hair material");
			return MetaHumanHair;
		}
		IAssetTools& Tools = FAssetToolsModule::GetModule().Get();
		UMaterial* Material = Cast<UMaterial>(FreshCopy(Tools, MaterialName, Source));
		if (!Material)
		{
			OutReport = TEXT("could not copy the material");
			return MetaHumanHair;
		}
		UMaterialExpressionHairAttributes* Attributes = nullptr;
		UMaterialExpressionMaterialFunctionCall* Secondary = nullptr;
		for (UMaterialExpression* Expr : Material->GetExpressions())
		{
			if (auto* A = Cast<UMaterialExpressionHairAttributes>(Expr))
			{
				Attributes = A;
			}
			if (auto* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expr); Call && Call->MaterialFunction &&
				Call->MaterialFunction->GetName() == TEXT("MF_Hair_SecondaryColors"))
			{
				Secondary = Call;
			}
		}
		if (!Attributes || !Secondary)
		{
			OutReport = FString::Printf(TEXT("graph not as expected (hair attributes %d, secondary colours %d)"), Attributes ? 1 : 0, Secondary ? 1 : 0);
			return MetaHumanHair;
		}
		UMaterialFunction* Function = Cast<UMaterialFunction>(FreshCopy(Tools, FunctionName, Secondary->MaterialFunction));
		const int32 MaskLinks = Function ? FixSecondaryColors(Function) : 0;
		if (!Function || MaskLinks == 0)
		{
			OutReport = TEXT("highlights mask not found in MF_Hair_SecondaryColors");
			return MetaHumanHair;
		}
		UMaterialEditingLibrary::UpdateMaterialFunction(Function, nullptr);
		Save(Function);
		Secondary->SetMaterialFunction(Function);

		// The seed as a pair of "UVs" for the hash (any two numbers that differ per strand do).
		UMaterialExpressionCustom* SeedUV = MakeCustom(Material, nullptr, Attributes->MaterialExpressionEditorX + 250, Attributes->MaterialExpressionEditorY + 300,
			TEXT("Strand seed as root UVs"), CMOT_Float2, TEXT("return float2(Seed, frac(Seed * 7.123 + 0.5));"));
		FCustomInput& SeedIn = SeedUV->Inputs.AddDefaulted_GetRef();
		SeedIn.InputName = TEXT("Seed");
		SeedIn.Input.Connect(AttributeSeed, Attributes);
		int32 Fed = 0;
		for (FFunctionExpressionInput& In : Secondary->FunctionInputs)
		{
			const FName Name = In.ExpressionInput ? In.ExpressionInput->InputName : NAME_None;
			if (Name == TEXT("BaseColorHairAttribute"))
			{
				In.Input.Connect(AttributeU, Attributes);  // root 0 .. tip 1: the ramp MetaHuman bakes into its grooms
				++Fed;
			}
			else if (Name == TEXT("RootUVs"))
			{
				In.Input.Connect(0, SeedUV);
				++Fed;
			}
		}
		if (Fed != 2)
		{
			OutReport = FString::Printf(TEXT("secondary colours inputs not found (%d of 2)"), Fed);
			return MetaHumanHair;
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		Save(Material);

		const FString Path = FString(Folder) / InstanceName;
		UMaterialInstanceConstant* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *(Path + TEXT(".") + InstanceName), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!Instance)
		{
			Instance = NewObject<UMaterialInstanceConstant>(CreatePackage(*Path), InstanceName, RF_Public | RF_Standalone);
		}
		Instance->SetParentEditorOnly(Material);
		if (UMaterialInstance* Values = Cast<UMaterialInstance>(MetaHumanHair))
		{
			Instance->CopyMaterialUniformParametersEditorOnly(Values);
		}
		Instance->PostEditChange();
		Save(Instance);
		OutReport = FString::Printf(TEXT("%s: ombre from the strand coordinate, streaks from the strand seed (%d mask links moved)"), *Instance->GetPathName(), MaskLinks);
		return Instance;
	}
}
