#include "WetLeftoversCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogWetLeftovers, Log, All);

namespace
{
	// Every node of WetLook's and of the close-up grain's begins with this.
	const TCHAR* const WetLeftoversTag = TEXT("WetLook");

	bool WetLeftoversTagged(const UMaterialExpression* Expression)
	{
		const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression);
		return (Custom && Custom->Description.StartsWith(WetLeftoversTag)) || (Expression && Expression->Desc.StartsWith(WetLeftoversTag));
	}

	/** The wrap's colour node is there, but neither the material nor any node of its own reads it. */
	bool WetLeftoversOnly(const UMaterial* Material)
	{
		const UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data || !Data->BaseColor.Expression || WetLeftoversTagged(Data->BaseColor.Expression))
		{
			return false;
		}
		const UMaterialExpression* Colour = nullptr;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression.Get());
			if (Custom && Custom->Description == FString(WetLeftoversTag) + TEXT("Colour"))
			{
				Colour = Custom;
			}
		}
		if (!Colour)
		{
			return false;
		}
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (!Expression || WetLeftoversTagged(Expression.Get()))
			{
				continue;
			}
			for (int32 I = 0; Expression->GetInput(I); ++I)
			{
				if (WetLeftoversTagged(Expression->GetInput(I)->Expression))
				{
					return false;
				}
			}
		}
		return true;
	}

	/** Out with every node of the old wrap. What still hangs on a property the new material doesn't set is the old wrap's too. */
	int32 WetLeftoversTakeOut(UMaterial* Material)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (WetLeftoversTagged(Data->Roughness.Expression))
		{
			Data->Roughness.Expression = nullptr;
		}
		if (WetLeftoversTagged(Data->Metallic.Expression))
		{
			Data->Metallic.Expression = nullptr;
		}
		if (WetLeftoversTagged(Data->Normal.Expression))
		{
			Data->Normal.Expression = nullptr;
		}
		TArray<UMaterialExpression*> Gone;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (WetLeftoversTagged(Expression.Get()))
			{
				Gone.Add(Expression.Get());
			}
		}
		for (UMaterialExpression* Expression : Gone)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
		}
		return Gone.Num();
	}

	bool WetLeftoversSave(UMaterial* Material)
	{
		UPackage* Package = Material->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Material, *File, Args);
	}
}

UWetLeftoversCommandlet::UWetLeftoversCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWetLeftoversCommandlet::Main(const FString& Params)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(TEXT("/Game/Rim3D/Generated")));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UMaterial::StaticClass()->GetClassPathName());
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);
	int32 Cleared = 0;
	int32 Failed = 0;
	for (const FAssetData& Asset : Found)
	{
		UMaterial* Material = Cast<UMaterial>(Asset.GetAsset());
		if (!Material || Material->bUseMaterialAttributes || !WetLeftoversOnly(Material))
		{
			continue;
		}
		const int32 Nodes = WetLeftoversTakeOut(Material);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		const bool bSaved = WetLeftoversSave(Material);
		Failed += bSaved ? 0 : 1;
		++Cleared;
		UE_LOG(LogWetLeftovers, Display, TEXT("%s: %d nodes of an old wet look taken out%s"), *Asset.PackageName.ToString(), Nodes, bSaved ? TEXT("") : TEXT(", NOT saved"));
	}
	UE_LOG(LogWetLeftovers, Display, TEXT("WetLeftovers: %d materials looked at, %d cleared, %d failed"), Found.Num(), Cleared, Failed);
	return Failed == 0 ? 0 : 1;
}
