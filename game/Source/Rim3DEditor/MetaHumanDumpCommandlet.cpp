#include "MetaHumanDumpCommandlet.h"

#include "Animation/AnimCurveTypes.h"
#include "Animation/AnimSequence.h"
#include "Animation/PoseAsset.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstance.h"
#include "Engine/Texture.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogMetaHumanDump, Log, All);

namespace
{
	FString MhDumpOutDir()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MetaHumanDump"));
	}

	// One graph's nodes: index, class, captions, and each input as "name <- node:output".
	void MhDumpGraph(const FString& Title, TConstArrayView<TObjectPtr<UMaterialExpression>> Expressions, FString& Out, TArray<UMaterialFunctionInterface*>& Functions)
	{
		Out += FString::Printf(TEXT("==== %s (%d nodes)\n"), *Title, Expressions.Num());
		TMap<const UMaterialExpression*, int32> Index;
		for (int32 i = 0; i < Expressions.Num(); ++i)
		{
			Index.Add(Expressions[i].Get(), i);
		}
		for (int32 i = 0; i < Expressions.Num(); ++i)
		{
			UMaterialExpression* Expr = Expressions[i].Get();
			if (!Expr)
			{
				continue;
			}
			TArray<FString> Captions;
			Expr->GetCaption(Captions);
			Out += FString::Printf(TEXT("[%d] %s \"%s\" desc=\"%s\"\n"), i, *Expr->GetClass()->GetName(), *FString::Join(Captions, TEXT(" | ")), *Expr->Desc);
			if (UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expr))
			{
				if (Call->MaterialFunction)
				{
					Out += FString::Printf(TEXT("    function %s\n"), *Call->MaterialFunction->GetPathName());
					Functions.AddUnique(Call->MaterialFunction);
				}
			}
			for (FExpressionInputIterator It{Expr}; It; ++It)
			{
				if (It->Expression)
				{
					const int32* From = Index.Find(It->Expression);
					Out += FString::Printf(TEXT("    %s <- [%d]:%d\n"), *Expr->GetInputName(It.Index).ToString(), From ? *From : -1, It->OutputIndex);
				}
			}
		}
	}

	void MhDumpMaterial(const TCHAR* Path, FString& Out)
	{
		UMaterial* Material = LoadObject<UMaterial>(nullptr, Path);
		if (!Material)
		{
			Out += FString::Printf(TEXT("==== %s did not load\n"), Path);
			return;
		}
		TArray<UMaterialFunctionInterface*> Functions;
		MhDumpGraph(Path, Material->GetExpressions(), Out, Functions);
		Out += FString::Printf(TEXT("---- outputs (shading model %d, blend %d, material attributes %d)\n"), static_cast<int32>(Material->GetShadingModels().GetFirstShadingModel()),
			static_cast<int32>(Material->BlendMode), Material->bUseMaterialAttributes ? 1 : 0);
		TMap<const UMaterialExpression*, int32> Index;
		for (int32 i = 0; i < Material->GetExpressions().Num(); ++i)
		{
			Index.Add(Material->GetExpressions()[i].Get(), i);
		}
		for (int32 P = 0; P < MP_MAX; ++P)
		{
			if (FExpressionInput* In = Material->GetExpressionInputForProperty(static_cast<EMaterialProperty>(P)); In && In->Expression)
			{
				const int32* From = Index.Find(In->Expression);
				Out += FString::Printf(TEXT("    property %d <- [%d]:%d\n"), P, From ? *From : -1, In->OutputIndex);
			}
		}
		for (int32 f = 0; f < Functions.Num(); ++f)  // grows as nested functions are found
		{
			if (UMaterialFunction* Function = Cast<UMaterialFunction>(Functions[f]))
			{
				if (!Function->GetPathName().StartsWith(TEXT("/Engine/")))
				{
					MhDumpGraph(Function->GetPathName(), Function->GetExpressions(), Out, Functions);
				}
			}
		}
	}

	void MhDumpCurves(const UAnimSequenceBase& Anim, FString& Out)
	{
		const float Length = Anim.GetPlayLength();
		const int32 Frames = FMath::Max(1, FMath::RoundToInt32(Length * 30.0f) + 1);
		Out += FString::Printf(TEXT("{\"name\":\"%s\",\"path\":\"%s\",\"length\":%.4f,\"frames\":%d,\"curves\":{"), *Anim.GetName(), *Anim.GetPathName(), Length, Frames);
		bool bFirst = true;
		for (const FFloatCurve& Curve : Anim.GetCurveData().FloatCurves)
		{
			Out += FString::Printf(TEXT("%s\n\"%s\":["), bFirst ? TEXT("") : TEXT(","), *Curve.GetName().ToString());
			bFirst = false;
			for (int32 i = 0; i < Frames; ++i)
			{
				Out += FString::Printf(TEXT("%s%.4g"), i ? TEXT(",") : TEXT(""), Curve.Evaluate(FMath::Min(Length, i / 30.0f)));
			}
			Out += TEXT("]");
		}
		Out += TEXT("}}");
	}
}

UMetaHumanDumpCommandlet::UMetaHumanDumpCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UMetaHumanDumpCommandlet::Main(const FString& Params)
{
	const FString Dir = MhDumpOutDir();
	IFileManager::Get().MakeDirectory(*Dir, true);

	// -Hair: the strand hair material's parameters (name, kind, value) and its parent's graph (hair_material.txt).
	// -Eye: the same for our MetaHuman eye (MI_MH_EyeReal and M_MH_EyeReal's graph, eye_ours.txt).
	const bool bEye = FParse::Param(*Params, TEXT("Eye"));
	if (FParse::Param(*Params, TEXT("Hair")) || bEye)
	{
		FString Hair;
		const TCHAR* const HairPath = bEye ? TEXT("/Game/Rim3D/Generated/MakeHuman/MI_MH_EyeReal.MI_MH_EyeReal") : TEXT("/Game/MetaHumans/Common/Materials/MI_Hair.MI_Hair");
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, HairPath);
		if (!M)
		{
			UE_LOG(LogMetaHumanDump, Error, TEXT("MetaHumanDump: no %s"), HairPath);
			return 1;
		}
		for (UMaterialInterface* Up = M; Up; Up = Cast<UMaterialInstance>(Up) ? Cast<UMaterialInstance>(Up)->Parent.Get() : nullptr)
		{
			Hair += FString::Printf(TEXT("chain %s\n"), *Up->GetPathName());
		}
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		M->GetAllScalarParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			float V = 0.0f;
			M->GetScalarParameterValue(FHashedMaterialParameterInfo(Info), V);
			Hair += FString::Printf(TEXT("scalar %s = %g\n"), *Info.Name.ToString(), V);
		}
		M->GetAllVectorParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			FLinearColor V;
			M->GetVectorParameterValue(FHashedMaterialParameterInfo(Info), V);
			Hair += FString::Printf(TEXT("vector %s = %s\n"), *Info.Name.ToString(), *V.ToString());
		}
		M->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			UTexture* V = nullptr;
			M->GetTextureParameterValue(FHashedMaterialParameterInfo(Info), V);
			Hair += FString::Printf(TEXT("texture %s = %s\n"), *Info.Name.ToString(), V ? *V->GetPathName() : TEXT("none"));
		}
		M->GetAllStaticSwitchParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			bool V = false;
			FGuid Id;
			M->GetStaticSwitchParameterValue(FHashedMaterialParameterInfo(Info), V, Id);
			Hair += FString::Printf(TEXT("switch %s = %d\n"), *Info.Name.ToString(), V ? 1 : 0);
		}
		if (UMaterial* Base = M->GetMaterial())
		{
			MhDumpMaterial(*Base->GetPathName(), Hair);
		}
		FFileHelper::SaveStringToFile(Hair, *(Dir / (bEye ? TEXT("eye_ours.txt") : TEXT("hair_material.txt"))));
		UE_LOG(LogMetaHumanDump, Display, TEXT("MetaHumanDump: hair material -> %s"), *(Dir / TEXT("hair_material.txt")));
		return 0;
	}

	FString Eye;
	MhDumpMaterial(TEXT("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/M_eye_eyeball_unified.M_eye_eyeball_unified"), Eye);
	MhDumpMaterial(TEXT("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/M_eye_occlusion_unified.M_eye_occlusion_unified"), Eye);
	FFileHelper::SaveStringToFile(Eye, *(Dir / TEXT("eye_material.txt")));

	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	Registry.SearchAllAssets(true);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(FName(TEXT("/MetaHumanCharacter/Optional/Animation/TemplateAnimations")), Assets, true);
	Registry.GetAssetsByPath(FName(TEXT("/MetaHumanCharacter/Face/ARKit")), Assets, true);
	FString Json = TEXT("{\"anims\":[\n");
	int32 Count = 0;
	for (const FAssetData& Asset : Assets)
	{
		if (const UAnimSequenceBase* Anim = Cast<UAnimSequenceBase>(Asset.GetAsset()))
		{
			if (Count++)
			{
				Json += TEXT(",\n");
			}
			MhDumpCurves(*Anim, Json);
		}
	}
	Json += TEXT("],\n\"poses\":{");
	for (const FAssetData& Asset : Assets)
	{
		if (const UPoseAsset* Pose = Cast<UPoseAsset>(Asset.GetAsset()))
		{
			const TArray<FName> Curves = Pose->GetCurveFNames();
			Json += TEXT("\"curves\":[");
			for (int32 c = 0; c < Curves.Num(); ++c)
			{
				Json += FString::Printf(TEXT("%s\"%s\""), c ? TEXT(",") : TEXT(""), *Curves[c].ToString());
			}
			Json += TEXT("],\n\"poses\":{");
			const TArray<FName>& Names = Pose->GetPoseFNames();
			for (int32 p = 0; p < Names.Num(); ++p)
			{
				Json += FString::Printf(TEXT("%s\n\"%s\":["), p ? TEXT(",") : TEXT(""), *Names[p].ToString());
				const TArray<float>& Values = Pose->GetCurveValues(p);
				for (int32 c = 0; c < Values.Num(); ++c)
				{
					Json += FString::Printf(TEXT("%s%.4g"), c ? TEXT(",") : TEXT(""), Values[c]);
				}
				Json += TEXT("]");
			}
			Json += TEXT("}");
			break;
		}
	}
	Json += TEXT("}}\n");
	FFileHelper::SaveStringToFile(Json, *(Dir / TEXT("expressions.json")));
	UE_LOG(LogMetaHumanDump, Display, TEXT("MetaHumanDump: %d animations, eye graph %d chars -> %s"), Count, Eye.Len(), *Dir);
	return 0;
}
