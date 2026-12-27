#include "BuildLookCommandlet.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ColonySim/Defs.h"
#include "Engine/StaticMesh.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "BuildLookShared.h"
#include "WetnessShared.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogBuildLook, Log, All);

namespace
{
	const TCHAR* const BuildLookNodeName = TEXT("BuildLookCut");

	// 1 where the building is on, 0 where it is not yet. D as in BuildLookShared.h: up to 1.5 a finished building; 2 to 3 a
	// slab laid across each metre in boards 25 cm wide and half a metre long; 100000 and more the world height (cm) it has
	// come up to, course by course, the pieces of a course (60 cm long, staggered) going on one after the other.
	const TCHAR* const BuildLookCutCode = TEXT(
		"if (D < 1.5) { return 1.0; }\n"
		"if (D < 50000.0)\n"
		"{\n"
		"    float2 m = frac(P.xy * 0.01);\n"
		"    float at = floor(m.x * 4.0) * 2.0 + floor(m.y * 2.0) + 1.0;\n"
		"    return at <= (D - 2.0) * 8.0 + 0.05 ? 1.0 : 0.0;\n"
		"}\n"
		"float cut = D - 100000.0;\n"
		"float course = floor(P.z / 30.0);\n"
		"float along = floor((P.x + P.y) / 60.0 + frac(course * 0.5));\n"
		"float pick = frac(sin(dot(float2(course, along), float2(12.9898, 78.233))) * 43758.5453);\n"
		"return (course + pick) * 30.0 <= cut - 30.0 ? 1.0 : 0.0;\n");

	bool BuildLookSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		if (!bSaved)
		{
			UE_LOG(LogBuildLook, Error, TEXT("FAILED to save %s"), *File);
		}
		return bSaved;
	}

	UMaterialExpressionCustom* BuildLookFind(const UMaterial* Material, const TCHAR* Description)
	{
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression.Get());
			if (Custom && Custom->Description == Description)
			{
				return Custom;
			}
		}
		return nullptr;
	}

	/** Puts the cut on a solid material's opacity mask (which a solid material does not use; only its twin does), and stops
	 *  an older damage look from taking a site's number for heavy damage. True if anything changed. */
	bool BuildLookGive(UMaterial* Material)
	{
		bool bChanged = false;
		if (UMaterialExpressionCustom* Damage = BuildLookFind(Material, TEXT("WetLookDamage")))
		{
			const FString Old = TEXT("float d = saturate(D);");
			if (Damage->Code.Contains(Old))
			{
				Damage->Code = Damage->Code.Replace(*Old, TEXT("float d = D > 1.5 ? 0.0 : saturate(D);"));
				bChanged = true;
			}
		}
		UMaterialExpressionCustom* Cut = BuildLookFind(Material, BuildLookNodeName);
		if (!Cut)
		{
			Cut = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -450, 2300));
			Cut->Description = BuildLookNodeName;
			Cut->OutputType = CMOT_Float1;
			Cut->Inputs.Reset();
			UMaterialExpression* Where = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -900, 2300);
			auto* Number = Cast<UMaterialExpressionPerInstanceCustomData>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionPerInstanceCustomData::StaticClass(), -900, 2400));
			Number->DataIndex = WetnessShared::DamageDataIndex;
			Number->ConstDefaultValue = 0.0f;
			FCustomInput& P = Cut->Inputs.AddDefaulted_GetRef();
			P.InputName = TEXT("P");
			P.Input.Connect(0, Where);
			FCustomInput& D = Cut->Inputs.AddDefaulted_GetRef();
			D.InputName = TEXT("D");
			D.Input.Connect(0, Number);
		}
		if (Cut->Code != BuildLookCutCode)
		{
			Cut->Code = BuildLookCutCode;
			bChanged = true;
		}
		const UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (Data && Data->OpacityMask.Expression != Cut)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Cut, TEXT(""), MP_OpacityMask);
			bChanged = true;
		}
		return bChanged;
	}

	/** The material's twin that uses the cut. False if it could not be made. */
	bool BuildLookTwin(UMaterialInterface* Material, bool& bOutMade)
	{
		bOutMade = false;
		UMaterialInstanceConstant* Twin = LoadObject<UMaterialInstanceConstant>(nullptr, *BuildLookShared::TwinPath(*Material), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Twin && Twin->Parent == Material && Twin->GetBlendMode() == BLEND_Masked)
		{
			return true;
		}
		if (!Twin)
		{
			UPackage* Package = CreatePackage(*(Material->GetOutermost()->GetName() + BuildLookShared::TwinSuffix));
			Twin = NewObject<UMaterialInstanceConstant>(Package, *(Material->GetName() + BuildLookShared::TwinSuffix), RF_Public | RF_Standalone);
		}
		Twin->SetParentEditorOnly(Material);
		Twin->BasePropertyOverrides.bOverride_BlendMode = true;
		Twin->BasePropertyOverrides.BlendMode = BLEND_Masked;
		// Seen from behind through what is not on yet.
		Twin->BasePropertyOverrides.bOverride_TwoSided = true;
		Twin->BasePropertyOverrides.TwoSided = true;
		Twin->UpdateStaticPermutation();
		Twin->PostEditChange();
		bOutMade = true;
		return BuildLookSave(Twin);
	}
}

UBuildLookCommandlet::UBuildLookCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBuildLookCommandlet::Main(const FString& Params)
{
	const FString DataRoot = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("data")));
	colony::DefDatabase Defs;
	std::vector<std::string> Errors;
	if (!colony::DefDatabase::loadDirectory(TCHAR_TO_UTF8(*DataRoot), Defs, Errors))
	{
		for (const std::string& Error : Errors)
		{
			UE_LOG(LogBuildLook, Error, TEXT("%s"), UTF8_TO_TCHAR(Error.c_str()));
		}
		return 1;
	}

	// What buildings are drawn with: their models' materials, and what the plain shapes wear (surfaces, plain colour).
	TArray<UMaterialInterface*> Wanted;
	int32 Missing = 0;
	const auto AddMesh = [&Wanted, &Missing](const std::string& Path)
	{
		if (Path.empty())
		{
			return;
		}
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			++Missing;  // not made on this PC
			return;
		}
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			if (Slot.MaterialInterface)
			{
				Wanted.AddUnique(Slot.MaterialInterface);
			}
		}
	};
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		if (Def.text("category") != "Building")
		{
			continue;
		}
		AddMesh(Def.text("visual.mesh"));
		AddMesh(Def.text("visual.finishBoard"));
		for (const std::string& Stuff : Def.keys("visual.stuffMesh"))
		{
			AddMesh(Def.text(("visual.stuffMesh." + Stuff).c_str()));
		}
	}
	if (UMaterialInterface* Solid = LoadObject<UMaterialInterface>(nullptr, WetnessShared::SolidPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Wanted.AddUnique(Solid);
	}
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(TEXT("/Game/Rim3D/Generated/Surfaces")));
	Filter.bRecursivePaths = true;
	Filter.bRecursiveClasses = true;
	Filter.ClassPaths.Add(UMaterialInterface::StaticClass()->GetClassPathName());
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);
	for (const FAssetData& Asset : Found)
	{
		UMaterialInterface* Material = Cast<UMaterialInterface>(Asset.GetAsset());
		if (Material && !Material->GetName().EndsWith(BuildLookShared::TwinSuffix))
		{
			Wanted.AddUnique(Material);
		}
	}

	int32 Given = 0;
	int32 Made = 0;
	int32 Left = 0;
	int32 Failed = 0;
	TSet<UMaterial*> Seen;
	TArray<UMaterialInterface*> Twins;
	for (UMaterialInterface* Material : Wanted)
	{
		UMaterial* Base = Material->GetMaterial();
		// Only solid surfaces of our own: glass and cut-out ones simply stand there whole.
		if (!Base || !Base->GetOutermost()->GetName().StartsWith(TEXT("/Game/")) || !Material->GetOutermost()->GetName().StartsWith(TEXT("/Game/")) ||
			Base->MaterialDomain != MD_Surface || Base->BlendMode != BLEND_Opaque || Material->GetBlendMode() != BLEND_Opaque || Base->bUseMaterialAttributes)
		{
			++Left;
			continue;
		}
		Twins.Add(Material);
		bool bAlready = false;
		Seen.Add(Base, &bAlready);
		if (!bAlready && BuildLookGive(Base))
		{
			UMaterialEditingLibrary::RecompileMaterial(Base);
			Failed += BuildLookSave(Base) ? 0 : 1;
			++Given;
		}
	}
	for (UMaterialInterface* Material : Twins)
	{
		bool bMade = false;
		Failed += BuildLookTwin(Material, bMade) ? 0 : 1;
		Made += bMade ? 1 : 0;
	}
	UE_LOG(LogBuildLook, Display, TEXT("BuildLook: %d materials given the rule, %d twins made, %d had one, %d left whole, %d models not on this PC, %d failed"),
		Given, Made, Twins.Num() - Made, Left, Missing, Failed);
	return Failed == 0 ? 0 : 1;
}
