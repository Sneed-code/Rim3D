#include "MetaHumanEyesCommandlet.h"

#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "MakeHumanArt.h"
#include "MetaHumanEyes.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionStaticBoolParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameterCube.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionSetMaterialAttributes.h"
#include "Engine/TextureCube.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogMetaHumanEyes, Log, All);

namespace
{
	const TCHAR* const MhEyesSource = TEXT("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/M_eye_eyeball_unified.M_eye_eyeball_unified");
	const TCHAR* const MhEyesPreset = TEXT("/MetaHumanCharacter/Materials/MI_Eye_Left_MHC.MI_Eye_Left_MHC");
	// MetaHuman's "Cornea Size" (0.16 of its texture) over MakeHuman's iris radius (0.111): the iris lands on MakeHuman's
	// cornea bulge.
	constexpr float MhEyesUVScale = 0.16f / 0.111f;

	bool MhEyesSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	template <typename T>
	T* MhEyesMake(UObject* Graph, int32 X, int32 Y)
	{
		UMaterial* Material = Cast<UMaterial>(Graph);
		UMaterialFunction* Function = Cast<UMaterialFunction>(Graph);
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpressionEx(Material, Function, T::StaticClass(), nullptr, X, Y));
	}

	TConstArrayView<TObjectPtr<UMaterialExpression>> MhEyesExpressions(UObject* Graph)
	{
		if (UMaterial* Material = Cast<UMaterial>(Graph))
		{
			return Material->GetExpressions();
		}
		return CastChecked<UMaterialFunction>(Graph)->GetExpressions();
	}

	bool MhEyesHasTexCoord(UMaterialFunctionInterface* Function, TSet<UMaterialFunctionInterface*>& Seen)
	{
		UMaterialFunction* Plain = Cast<UMaterialFunction>(Function);
		if (!Plain || Seen.Contains(Function))
		{
			return false;
		}
		Seen.Add(Function);
		for (UMaterialExpression* Expr : Plain->GetExpressions())
		{
			if (Cast<UMaterialExpressionTextureCoordinate>(Expr))
			{
				return true;
			}
			// A sample with nothing in its coordinates reads UV 0 by itself.
			if (const UMaterialExpressionTextureSample* Sample = Cast<UMaterialExpressionTextureSample>(Expr);
				Sample && !Sample->Coordinates.Expression && Sample->ConstCoordinate == 0 && !Cast<UMaterialExpressionTextureSampleParameterCube>(Sample))
			{
				return true;
			}
			if (UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expr); Call && MhEyesHasTexCoord(Call->MaterialFunction, Seen))
			{
				return true;
			}
		}
		return false;
	}

	struct FMhEyesFixer
	{
		IAssetTools& Tools;
		TMap<UMaterialFunctionInterface*, UMaterialFunction*> Copies;
		int32 MovedCount = 0;
		int32 ImplicitCount = 0;

		// The scale: a parameter in the material; inside a function a constant (functions cannot read material parameters
		// by name without exposing an input, and the scale is fixed by the two layouts).
		UMaterialExpression* Scale(UObject* Graph)
		{
			if (Cast<UMaterial>(Graph))
			{
				auto* P = MhEyesMake<UMaterialExpressionScalarParameter>(Graph, -2400, 0);
				P->ParameterName = TEXT("MakeHumanUVScale");
				P->DefaultValue = MhEyesUVScale;
				return P;
			}
			return nullptr;
		}

		// A node that turns MakeHuman's eye UV (from `Coord`) into MetaHuman's.
		UMaterialExpressionCustom* Moved(UObject* Graph, UMaterialExpression* Coord, UMaterialExpression* ScaleNode)
		{
			auto* Custom = MhEyesMake<UMaterialExpressionCustom>(Graph, Coord->MaterialExpressionEditorX + 150, Coord->MaterialExpressionEditorY);
			Custom->Description = TEXT("MakeHuman eye UV to MetaHuman eye UV");
			Custom->OutputType = CMOT_Float2;
			Custom->Code = TEXT("float2 c = UV.x < 0.5 ? float2(0.293, 0.713) : float2(0.707, 0.297);\nreturn float2(0.5, 0.5) + (UV - c) * Scale;");
			Custom->Inputs.Reset();
			FCustomInput& UV = Custom->Inputs.AddDefaulted_GetRef();
			UV.InputName = TEXT("UV");
			UV.Input.Connect(0, Coord);
			FCustomInput& ScaleIn = Custom->Inputs.AddDefaulted_GetRef();
			ScaleIn.InputName = TEXT("Scale");
			if (ScaleNode)
			{
				ScaleIn.Input.Connect(0, ScaleNode);
			}
			else
			{
				// In a function: a constant node.
				Custom->Code = FString::Printf(TEXT("float2 c = UV.x < 0.5 ? float2(0.293, 0.713) : float2(0.707, 0.297);\nreturn float2(0.5, 0.5) + (UV - c) * %.5f;"), MhEyesUVScale);
				Custom->Inputs.SetNum(1);
			}
			return Custom;
		}

		void Fix(UObject* Graph)
		{
			TArray<UMaterialExpression*> Before;
			for (UMaterialExpression* Expr : MhEyesExpressions(Graph))
			{
				Before.Add(Expr);
			}
			UMaterialExpression* ScaleNode = nullptr;
			for (UMaterialExpression* Expr : Before)
			{
				// Functions that read texture coordinates (directly or deeper down) are copied and fixed the same way.
				if (UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expr))
				{
					TSet<UMaterialFunctionInterface*> Seen;
					if (Call->MaterialFunction && Call->MaterialFunction->GetPathName().StartsWith(TEXT("/MetaHumanCharacter/")) && MhEyesHasTexCoord(Call->MaterialFunction, Seen))
					{
						UMaterialFunction*& Copy = Copies.FindOrAdd(Call->MaterialFunction);
						if (!Copy)
						{
							const FString Name = TEXT("MF_MH_EyeReal_") + Call->MaterialFunction->GetName();
							if (UObject* Old = LoadObject<UObject>(nullptr, *(FString(MakeHumanFolder) / Name + TEXT(".") + Name), nullptr, LOAD_Quiet | LOAD_NoWarn))
							{
								Old->Rename(*(Name + TEXT("_Old") + FGuid::NewGuid().ToString()), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
							}
							Copy = Cast<UMaterialFunction>(Tools.DuplicateAsset(Name, MakeHumanFolder, Call->MaterialFunction));
							if (Copy)
							{
								Fix(Copy);
								UMaterialEditingLibrary::UpdateMaterialFunction(Copy, nullptr);
								MhEyesSave(Copy);
							}
						}
						if (Copy)
						{
							Call->SetMaterialFunction(Copy);
						}
					}
					continue;
				}
				UMaterialExpressionTextureCoordinate* Coord = Cast<UMaterialExpressionTextureCoordinate>(Expr);
				if (!Coord || Coord->CoordinateIndex != 0)
				{
					continue;
				}
				if (Cast<UMaterial>(Graph) && !ScaleNode)
				{
					ScaleNode = Scale(Graph);
				}
				UMaterialExpressionCustom* Custom = Moved(Graph, Coord, ScaleNode);
				// Everything that read the coordinate reads the moved one.
				for (UMaterialExpression* Other : MhEyesExpressions(Graph))
				{
					if (Other == Custom || !Other)
					{
						continue;
					}
					for (FExpressionInputIterator It{Other}; It; ++It)
					{
						if (It->Expression == Coord)
						{
							It->Connect(0, Custom);
						}
					}
				}
				if (UMaterial* Material = Cast<UMaterial>(Graph))
				{
					for (int32 P = 0; P < MP_MAX; ++P)
					{
						if (FExpressionInput* In = Material->GetExpressionInputForProperty(static_cast<EMaterialProperty>(P)); In && In->Expression == Coord)
						{
							In->Connect(0, Custom);
						}
					}
				}
				++MovedCount;
			}
			// Texture samples with nothing in their coordinates read the mesh's UV 0 by themselves (sneed 2026-12-08 eyes1:
			// the eyes came out pink and blank; MetaHuman's mid-plane displacement and eye direction maps, the baked sclera
			// and others sample that way, so they read MakeHuman's layout): they get the moved UV too.
			UMaterialExpressionCustom* Implicit = nullptr;
			for (UMaterialExpression* Expr : Before)
			{
				UMaterialExpressionTextureSample* Sample = Cast<UMaterialExpressionTextureSample>(Expr);
				if (!Sample || Sample->Coordinates.Expression || Sample->ConstCoordinate != 0 || Cast<UMaterialExpressionTextureSampleParameterCube>(Sample) ||
					(Sample->Texture && Sample->Texture->IsA<UTextureCube>()))
				{
					continue;
				}
				if (!Implicit)
				{
					if (Cast<UMaterial>(Graph) && !ScaleNode)
					{
						ScaleNode = Scale(Graph);
					}
					auto* Coord = MhEyesMake<UMaterialExpressionTextureCoordinate>(Graph, Sample->MaterialExpressionEditorX - 400, Sample->MaterialExpressionEditorY);
					Coord->CoordinateIndex = 0;
					Implicit = Moved(Graph, Coord, ScaleNode);
				}
				Sample->Coordinates.Connect(0, Implicit);
				++ImplicitCount;
			}
		}
	};
}

UMetaHumanEyesCommandlet::UMetaHumanEyesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UMetaHumanEyesCommandlet::Main(const FString& Params)
{
	IAssetTools& Tools = FAssetToolsModule::GetModule().Get();
	UMaterial* Source = LoadObject<UMaterial>(nullptr, MhEyesSource);
	if (!Source)
	{
		UE_LOG(LogMetaHumanEyes, Error, TEXT("No %s (is the MetaHumanCharacter plugin enabled?)"), MhEyesSource);
		return 1;
	}
	const FString Name = TEXT("M_MH_EyeReal");
	// Made afresh each run (a copy left from an earlier run would keep its old graph).
	if (UObject* Old = LoadObject<UObject>(nullptr, *(FString(MakeHumanFolder) / Name + TEXT(".") + Name), nullptr, LOAD_Quiet | LOAD_NoWarn))
	{
		Old->Rename(*(Name + TEXT("_Old") + FGuid::NewGuid().ToString()), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}
	UMaterial* Material = Cast<UMaterial>(Tools.DuplicateAsset(Name, MakeHumanFolder, Source));
	if (!Material)
	{
		UE_LOG(LogMetaHumanEyes, Error, TEXT("Cannot copy %s"), MhEyesSource);
		return 1;
	}
	FMhEyesFixer Fixer{Tools};
	Fixer.Fix(Material);
	// The person's own eye colour goes in through MetaHuman's custom iris (hue and value, as the MetaHuman Creator does).
	for (UMaterialExpression* Expr : Material->GetExpressions())
	{
		if (UMaterialExpressionStaticBoolParameter* Bool = Cast<UMaterialExpressionStaticBoolParameter>(Expr); Bool && Bool->ParameterName == TEXT("Use Custom Iris"))
		{
			Bool->DefaultValue = true;
		}
	}
	// MakeHuman's eye is two layers: the eyeball, and a clear cornea shell over its front whose UVs sit on the small disc in
	// the texture's corner (UV about 0.94, 0.94). MetaHuman's eye draws its own cornea, so on that shell it painted solid
	// sclera over the iris (sneed 2026-12-08 eyes1: pink and blank). The shell's vertices are sunk 1.5 cm inside the eyeball.
	{
		FExpressionInput* Wpo = Material->GetExpressionInputForProperty(MP_WorldPositionOffset);
		auto* RawUV = MhEyesMake<UMaterialExpressionTextureCoordinate>(Material, -1600, 1200);
		RawUV->CoordinateIndex = 0;
		auto* Normal = MhEyesMake<UMaterialExpressionVertexNormalWS>(Material, -1600, 1350);
		auto* Hide = MhEyesMake<UMaterialExpressionCustom>(Material, -1200, 1250);
		Hide->Description = TEXT("Sink MakeHuman's cornea shell");
		Hide->OutputType = CMOT_Float3;
		Hide->Inputs.Reset();
		FCustomInput& HideUV = Hide->Inputs.AddDefaulted_GetRef();
		HideUV.InputName = TEXT("UV");
		HideUV.Input.Connect(0, RawUV);
		FCustomInput& HideN = Hide->Inputs.AddDefaulted_GetRef();
		HideN.InputName = TEXT("N");
		HideN.Input.Connect(0, Normal);
		Hide->Code = TEXT("float2 d = UV - float2(0.935, 0.935);\nreturn dot(d, d) < 0.0064 ? -N * 1.5 : float3(0, 0, 0);");
		// MetaHuman's eye feeds everything through material attributes (its own pins, WPO among them, are ignored), and none
		// of its SetMaterialAttributes nodes sets a world position offset: one more at the end of the chain sets ours.
		FExpressionInput* Attributes = Material->GetExpressionInputForProperty(MP_MaterialAttributes);
		if (Material->bUseMaterialAttributes && Attributes && Attributes->Expression)
		{
			auto* Set = MhEyesMake<UMaterialExpressionSetMaterialAttributes>(Material, -800, 1250);
			if (Set->Inputs.IsEmpty())
			{
				Set->Inputs.AddDefaulted();
			}
			Set->Inputs[0] = *Attributes;
			Set->ConnectInputAttribute(MP_WorldPositionOffset, Hide);
			Attributes->Connect(0, Set);
			UE_LOG(LogMetaHumanEyes, Display, TEXT("MetaHumanEyes: cornea shell sunk (through material attributes, %d inputs)"), Set->Inputs.Num());
		}
		else if (Wpo)
		{
			Wpo->Connect(0, Hide);
			UE_LOG(LogMetaHumanEyes, Display, TEXT("MetaHumanEyes: cornea shell sunk (world position offset pin)"));
		}
	}
	Material->bUsedWithSkeletalMesh = true;
	Material->bUsedWithMorphTargets = true;
	UMaterialEditingLibrary::RecompileMaterial(Material);
	MhEyesSave(Material);

	const FString InstanceName = MakeHumanMhEyeInstance;
	UMaterialInstanceConstant* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *(FString(MakeHumanFolder) / InstanceName + TEXT(".") + InstanceName), nullptr, LOAD_Quiet | LOAD_NoWarn);
	if (!Instance)
	{
		UPackage* Package = CreatePackage(*(FString(MakeHumanFolder) / InstanceName));
		Instance = NewObject<UMaterialInstanceConstant>(Package, *InstanceName, RF_Public | RF_Standalone);
	}
	Instance->SetParentEditorOnly(Material);
	if (UMaterialInstance* Preset = LoadObject<UMaterialInstance>(nullptr, MhEyesPreset))
	{
		// MetaHuman's preset eye: its scalar, vector and texture values (not its static switches).
		Instance->CopyMaterialUniformParametersEditorOnly(Preset);
	}
	else
	{
		UE_LOG(LogMetaHumanEyes, Warning, TEXT("No %s: the eye keeps the material's defaults"), MhEyesPreset);
	}
	Instance->PostEditChange();
	MhEyesSave(Instance);
	UE_LOG(LogMetaHumanEyes, Display, TEXT("MetaHumanEyes: %s with %d texture coordinates moved, %d samples given the moved UV, %d functions copied; %s"), *Material->GetPathName(),
		Fixer.MovedCount, Fixer.ImplicitCount, Fixer.Copies.Num(), *Instance->GetPathName());
	return 0;
}
