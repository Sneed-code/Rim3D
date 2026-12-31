#include "MetaHumanEyesCommandlet.h"

#include "AssetToolsModule.h"
#include "EyeTurn.h"
#include "IAssetTools.h"
#include "MakeHumanArt.h"
#include "MetaHumanEyes.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionVectorParameter.h"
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

	/** Whether Expr is, or reads (through any of its inputs), a scalar parameter whose name contains Word. */
	bool MhEyesReads(UMaterialExpression* Expr, const TCHAR* Word, int32 Depth = 0)
	{
		if (!Expr || Depth > 6)
		{
			return false;
		}
		if (const UMaterialExpressionScalarParameter* P = Cast<UMaterialExpressionScalarParameter>(Expr); P && P->ParameterName.ToString().Contains(Word))
		{
			return true;
		}
		for (FExpressionInputIterator It{Expr}; It; ++It)
		{
			if (MhEyesReads(It->Expression, Word, Depth + 1))
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * The iris in exactly the person's own colour (sneed 2026-12-10: "metahuman eyes are still black no matter the colour,
	 * featureless"). MetaHuman's custom iris looks its colours up in a palette texture at (hue, value): its "hue" is a
	 * place on MetaHuman's own chart of eye colours, not a colour wheel's hue, so the picked colour's hue (green 0.33)
	 * landed on dark browns. Each of those lookups (a primary and a secondary colour, each at three shades for the iris's
	 * variation) becomes our own colour parameter, "Iris Colour Primary" / "Iris Colour Secondary" (linear), times the
	 * shade, so the iris shows the colour picked and MetaHuman's pattern, shadows and ring stay as they are. Returns how
	 * many lookups were replaced (6 on MetaHuman's MF_customIris).
	 */
	int32 MhEyesOwnColour(UMaterialFunction* Function)
	{
		TArray<UMaterialExpressionTextureSample*> Lookups;
		for (UMaterialExpression* Expr : Function->GetExpressions())
		{
			UMaterialExpressionTextureSample* Sample = Cast<UMaterialExpressionTextureSample>(Expr);
			UMaterialExpressionAppendVector* At = Sample ? Cast<UMaterialExpressionAppendVector>(Sample->Coordinates.Expression) : nullptr;
			if (At && !Cast<UMaterialExpressionTextureSampleParameter>(Sample) && (MhEyesReads(At, TEXT("Primary Color")) || MhEyesReads(At, TEXT("Secondary Color"))))
			{
				Lookups.Add(Sample);
			}
		}
		TMap<FName, UMaterialExpressionVectorParameter*> Colours;
		int32 Replaced = 0;
		for (UMaterialExpressionTextureSample* Sample : Lookups)
		{
			UMaterialExpressionAppendVector* At = CastChecked<UMaterialExpressionAppendVector>(Sample->Coordinates.Expression);
			const bool bPrimary = MhEyesReads(At, TEXT("Primary Color"));
			const FName Name = bPrimary ? FName(TEXT("Iris Colour Primary")) : FName(TEXT("Iris Colour Secondary"));
			UMaterialExpressionVectorParameter*& Colour = Colours.FindOrAdd(Name);
			if (!Colour)
			{
				Colour = MhEyesMake<UMaterialExpressionVectorParameter>(Function, Sample->MaterialExpressionEditorX - 300, Sample->MaterialExpressionEditorY);
				Colour->ParameterName = Name;
				// Without a pick: a warm hazel brown, MetaHuman's preset look (the secondary darker).
				Colour->DefaultValue = bPrimary ? FLinearColor(0.16f, 0.085f, 0.03f) : FLinearColor(0.07f, 0.035f, 0.012f);
			}
			// The lookup's shade: its value coordinate is the colour's value itself, less the variation (darker) or plus it.
			const UMaterialExpression* Value = At->B.Expression;
			const float Shade = Cast<UMaterialExpressionSubtract>(Value) ? 0.8f : (Cast<UMaterialExpressionAdd>(Value) ? 1.2f : 1.0f);
			auto* Times = MhEyesMake<UMaterialExpressionMultiply>(Function, Sample->MaterialExpressionEditorX, Sample->MaterialExpressionEditorY + 60);
			Times->A.Connect(0, Colour);
			Times->ConstB = Shade;
			for (UMaterialExpression* Other : Function->GetExpressions())
			{
				if (!Other || Other == Times)
				{
					continue;
				}
				for (FExpressionInputIterator It{Other}; It; ++It)
				{
					if (It->Expression == Sample)
					{
						It->Connect(0, Times);
					}
				}
			}
			++Replaced;
		}
		return Replaced;
	}

	struct FMhEyesFixer
	{
		IAssetTools& Tools;
		TMap<UMaterialFunctionInterface*, UMaterialFunction*> Copies;
		int32 MovedCount = 0;
		int32 ImplicitCount = 0;
		int32 OwnColourLookups = 0;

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

		// Where the eye looks: the same parameter by name wherever it is read, in the material or in a function.
		UMaterialExpressionVectorParameter* Gaze(UObject* Graph, int32 X, int32 Y)
		{
			auto* P = MhEyesMake<UMaterialExpressionVectorParameter>(Graph, X, Y);
			P->ParameterName = EyeTurnGaze;
			P->DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			return P;
		}

		// A node that turns MakeHuman's eye UV (from `Coord`) into MetaHuman's.
		UMaterialExpressionCustom* Moved(UObject* Graph, UMaterialExpression* Coord, UMaterialExpression* ScaleNode)
		{
			auto* Custom = MhEyesMake<UMaterialExpressionCustom>(Graph, Coord->MaterialExpressionEditorX + 150, Coord->MaterialExpressionEditorY);
			Custom->Description = TEXT("MakeHuman eye UV to MetaHuman eye UV");
			Custom->OutputType = CMOT_Float2;
			// Turned to where the eye looks (EyeTurn.h): the ball stays still and the picture on it turns.
			const FString Turned = FString(EyeTurnCode) + TEXT("float Side = UV.x < 0.5 ? 1.0 : -1.0; float2 c = T.middle(Side); float2 at = UV;\n"
				"if (length(UV - c) < 0.28 && dot(abs(Gaze.xyz), float3(1.0, 1.0, 1.0)) > 1e-4) at = T.paint(T.back(T.ball(UV, Side), T.aim(Gaze, Side)), Side);\n");
			Custom->Code = Turned + TEXT("return float2(0.5, 0.5) + (at - c) * Scale;");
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
				Custom->Code = Turned + FString::Printf(TEXT("return float2(0.5, 0.5) + (at - c) * %.5f;"), MhEyesUVScale);
				Custom->Inputs.SetNum(1);
			}
			FCustomInput& GazeIn = Custom->Inputs.AddDefaulted_GetRef();
			GazeIn.InputName = TEXT("Gaze");
			GazeIn.Input.Connect(5, Gaze(Graph, Coord->MaterialExpressionEditorX, Coord->MaterialExpressionEditorY + 80));  // RGBA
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
								if (Call->MaterialFunction->GetName() == TEXT("MF_customIris"))
								{
									OwnColourLookups += MhEyesOwnColour(Copy);
								}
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
		FCustomInput& HideGaze = Hide->Inputs.AddDefaulted_GetRef();
		HideGaze.InputName = TEXT("Gaze");
		HideGaze.Input.Connect(5, Fixer.Gaze(Material, -1600, 1500));  // RGBA
		// A turned eye's white slides over the ball's hollow for the iris, so the hollow is filled as the eye turns.
		Hide->Code = TEXT("float2 d = UV - float2(0.935, 0.935);\nif (dot(d, d) < 0.0064) return -N * 1.5;\n"
			"float r = length(UV - (UV.x < 0.5 ? float2(0.293, 0.713) : float2(0.707, 0.297)));\n"
			"return N * 0.24 * saturate(1.0 - r / 0.14) * saturate(length(Gaze.xy) * 8.0);");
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
	UE_LOG(LogMetaHumanEyes, Display, TEXT("MetaHumanEyes: %s with %d texture coordinates moved, %d samples given the moved UV, %d functions copied, %d iris colour lookups made our own colour; %s"), *Material->GetPathName(),
		Fixer.MovedCount, Fixer.ImplicitCount, Fixer.Copies.Num(), Fixer.OwnColourLookups, *Instance->GetPathName());
	if (Fixer.OwnColourLookups != 6)
	{
		UE_LOG(LogMetaHumanEyes, Warning, TEXT("MetaHumanEyes: expected 6 iris colour lookups in MF_customIris, made %d (the picked eye colour may not show)"), Fixer.OwnColourLookups);
	}
	return 0;
}
