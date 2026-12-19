#include "LiveFireArtCommandlet.h"

#include "Dom/JsonObject.h"
#include "AssetToolsModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "MaterialShared.h"
#include "NiagaraVolumeRendererProperties.h"
#include "ShaderCompiler.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogLiveFireArt, Log, All);

namespace
{
	const TCHAR* LiveFireArtFolder = TEXT("/Game/Rim3D/Generated/LiveFire");

	FString LiveFireArtValue(const FNiagaraParameterStore& Store, const FNiagaraVariableWithOffset& Var)
	{
		const FNiagaraTypeDefinition& Type = Var.GetType();
		if (Var.IsDataInterface())
		{
			const UNiagaraDataInterface* DI = Store.GetDataInterface(Var.Offset);
			return DI ? FString::Printf(TEXT("DI %s"), *DI->GetClass()->GetName()) : FString(TEXT("DI none"));
		}
		if (Var.IsUObject())
		{
			const UObject* Object = Store.GetUObject(Var.Offset);
			return Object ? FString::Printf(TEXT("object %s"), *Object->GetPathName()) : FString(TEXT("object none"));
		}
		const uint8* Data = Var.Offset >= 0 ? Store.GetParameterData(Var.Offset) : nullptr;
		if (!Data)
		{
			return TEXT("?");
		}
		if (Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			return FString::Printf(TEXT("%g"), *reinterpret_cast<const float*>(Data));
		}
		if (Type == FNiagaraTypeDefinition::GetIntDef() || Type.IsEnum())
		{
			return FString::Printf(TEXT("%d"), *reinterpret_cast<const int32*>(Data));
		}
		if (Type == FNiagaraTypeDefinition::GetBoolDef())
		{
			return *reinterpret_cast<const int32*>(Data) != 0 ? TEXT("true") : TEXT("false");
		}
		if (Type == FNiagaraTypeDefinition::GetVec2Def())
		{
			const float* F = reinterpret_cast<const float*>(Data);
			return FString::Printf(TEXT("[%g, %g]"), F[0], F[1]);
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
		{
			const float* F = reinterpret_cast<const float*>(Data);
			return FString::Printf(TEXT("[%g, %g, %g]"), F[0], F[1], F[2]);
		}
		if (Type == FNiagaraTypeDefinition::GetVec4Def() || Type == FNiagaraTypeDefinition::GetColorDef() || Type == FNiagaraTypeDefinition::GetQuatDef())
		{
			const float* F = reinterpret_cast<const float*>(Data);
			return FString::Printf(TEXT("[%g, %g, %g, %g]"), F[0], F[1], F[2], F[3]);
		}
		return FString::Printf(TEXT("(%d bytes)"), Type.GetSize());
	}

	void LiveFireArtDumpStore(const FNiagaraParameterStore& Store, const FString& Title, TArray<FString>& Lines)
	{
		Lines.Add(FString::Printf(TEXT("  [%s]"), *Title));
		for (const FNiagaraVariableWithOffset& Var : Store.ReadParameterVariables())
		{
			Lines.Add(FString::Printf(TEXT("    %s (%s) = %s"), *Var.GetName().ToString(), *Var.GetType().GetName(), *LiveFireArtValue(Store, Var)));
		}
	}

	/** Sets one template constant by name in a script's constants; true if it was there. */
	bool LiveFireArtSet(FNiagaraParameterStore& Store, const FString& Name, const TSharedPtr<FJsonValue>& Value)
	{
		for (const FNiagaraVariableWithOffset& Var : Store.ReadParameterVariables())
		{
			if (Var.GetName().ToString() != Name)
			{
				continue;
			}
			const FNiagaraTypeDefinition& Type = Var.GetType();
			const FNiagaraVariable Param(Type, Var.GetName());
			if (Type == FNiagaraTypeDefinition::GetFloatDef())
			{
				return Store.SetParameterValue(static_cast<float>(Value->AsNumber()), Param);
			}
			if (Type == FNiagaraTypeDefinition::GetIntDef() || Type.IsEnum())
			{
				return Store.SetParameterValue(static_cast<int32>(Value->AsNumber()), Param);
			}
			if (Type == FNiagaraTypeDefinition::GetBoolDef())
			{
				FNiagaraBool Bool;
				Bool.SetValue(Value->Type == EJson::Boolean ? Value->AsBool() : Value->AsNumber() != 0.0);
				return Store.SetParameterValue(Bool, Param);
			}
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (!Value->TryGetArray(Items) || !Items)
			{
				return false;
			}
			const auto At = [Items](int32 I) { return Items->IsValidIndex(I) ? static_cast<float>((*Items)[I]->AsNumber()) : 0.0f; };
			if (Type == FNiagaraTypeDefinition::GetVec2Def())
			{
				return Store.SetParameterValue(FVector2f(At(0), At(1)), Param);
			}
			if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
			{
				return Store.SetParameterValue(FVector3f(At(0), At(1), At(2)), Param);
			}
			if (Type == FNiagaraTypeDefinition::GetVec4Def())
			{
				return Store.SetParameterValue(FVector4f(At(0), At(1), At(2), At(3)), Param);
			}
			if (Type == FNiagaraTypeDefinition::GetColorDef())
			{
				return Store.SetParameterValue(FLinearColor(At(0), At(1), At(2), At(3)), Param);
			}
			return false;
		}
		return false;
	}

	void LiveFireArtScripts(UNiagaraSystem& System, TArray<TPair<FString, UNiagaraScript*>>& Out)
	{
		Out.Add({TEXT("SystemSpawn"), System.GetSystemSpawnScript()});
		Out.Add({TEXT("SystemUpdate"), System.GetSystemUpdateScript()});
		for (const FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
			if (!Data)
			{
				continue;
			}
			TArray<UNiagaraScript*> Scripts;
			Data->GetScripts(Scripts, false, false);
			for (UNiagaraScript* Script : Scripts)
			{
				Out.Add({Handle.GetName().ToString() + TEXT(" ") + (Script ? Script->GetName() : FString(TEXT("none"))), Script});
			}
		}
	}

	bool LiveFireArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogLiveFireArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/**
	 * The fire's brightness as a user parameter the game sets every frame (docs/design/live-fire.md "Colour and
	 * brightness"): the volume renderer's material parameter `MaterialParam` (FireGain, the emission of the hot gas) is
	 * bound to User.<UserParam> instead of the template's own constant, and the user parameter is added with `Default`.
	 * The game scales it with the camera's exposure, so a fire is orange and yellow at noon (EV 15) and at night alike
	 * instead of burning out to flat white (sneed 2026-12-14). Returns how many renderers were bound.
	 */
	int32 LiveFireArtBindGain(UNiagaraSystem& System, const FString& MaterialParam, const FString& UserParam, float Default, TArray<FString>& Lines)
	{
		const FNiagaraVariable Gain(FNiagaraTypeDefinition::GetFloatDef(), FName(*(TEXT("User.") + UserParam)));
		// Straight into the system's user store: the editor helper (AddUserParameterToSystem) posts a message keyed by
		// an asset GUID a commandlet-loaded copy doesn't have and asserted (PC test 2026-12-14, NiagaraMessageManager.cpp).
		FNiagaraUserRedirectionParameterStore& Store = System.GetExposedParameters();
		if (Store.IndexOf(Gain) == INDEX_NONE)
		{
			Store.AddParameter(Gain, true, true);
		}
		int32 Bound = 0;
		float TemplateGain = -1.0f;
		for (const FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
			if (!Data)
			{
				continue;
			}
			for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
			{
				UNiagaraVolumeRendererProperties* Volume = Cast<UNiagaraVolumeRendererProperties>(Renderer);
				if (!Volume)
				{
					continue;
				}
				// The template's own value: the material's default, or a user parameter it was bound to.
				float MaterialValue = 0.0f;
				if (Volume->Material && Volume->Material->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(*MaterialParam)), MaterialValue) && TemplateGain < 0.0f)
				{
					TemplateGain = MaterialValue;
					Lines.Add(FString::Printf(TEXT("    %s material default %.4f (%s)"), *MaterialParam, MaterialValue, *Volume->Material->GetPathName()));
				}
				bool bFound = false;
				for (FNiagaraMaterialAttributeBinding& Binding : Volume->MaterialParameters.AttributeBindings)
				{
					Lines.Add(FString::Printf(TEXT("    Binding %s <- %s (was)"), *Binding.MaterialParameterName.ToString(), *Binding.NiagaraVariable.GetName().ToString()));
					if (Binding.MaterialParameterName.ToString() == MaterialParam)
					{
						if (Binding.NiagaraVariable != Gain && Store.IndexOf(Binding.NiagaraVariable) != INDEX_NONE)
						{
							TemplateGain = Store.GetParameterValue<float>(Binding.NiagaraVariable);
							Lines.Add(FString::Printf(TEXT("    %s was bound to a user parameter worth %.4f"), *MaterialParam, TemplateGain));
						}
						Binding.NiagaraVariable = Gain;
						Binding.ResolvedNiagaraVariable = Gain;
						bFound = true;
					}
				}
				if (!bFound)
				{
					FNiagaraMaterialAttributeBinding& Binding = Volume->MaterialParameters.AttributeBindings.AddDefaulted_GetRef();
					Binding.MaterialParameterName = FName(*MaterialParam);
					Binding.NiagaraVariable = Gain;
					Binding.ResolvedNiagaraVariable = Gain;
				}
				Lines.Add(FString::Printf(TEXT("    Binding %s <- %s (%s)"), *MaterialParam, *Gain.GetName().ToString(), bFound ? TEXT("rebound") : TEXT("added")));
				++Bound;
			}
		}
		// The default is the template's own look; the game scales it with Fire.Live.Gain and the exposure.
		// live_fire.json's value wins: the template's own (the material's 1.0, or Temperature Color Gain through an
		// emitter binding) is only logged (PC test 2026-12-14: the material default 1.0 replaced the 0.3 we set).
		const float Value = Default > 0.0f ? Default : FMath::Max(TemplateGain, 0.01f);
		Store.SetParameterValue(Value, Gain, true);
		Lines.Add(FString::Printf(TEXT("    User.%s default %.4f (template's %.4f)"), *UserParam, Value, TemplateGain));
		return Bound;
	}

	/**
	 * M_TreeChar (docs/design/live-fire.md "Burning trees"): the overlay a burning tree wears over its own materials.
	 * Unlit, translucent: black char in patches (world-space noise) as `Char` goes 0 to 1, and glowing embers in the
	 * deepest cracks by `Glow` (emissive through the inverse of the camera's exposure, so 1 reads bright whatever the
	 * time of day).
	 */
	bool LiveFireArtTreeChar(int32& Failures)
	{
		const FString PackageName = FString(LiveFireArtFolder) / TEXT("M_TreeChar");
		if (FPackageName::DoesPackageExist(PackageName))
		{
			IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), false, true);
		}
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_TreeChar"), LiveFireArtFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogLiveFireArt, Error, TEXT("Could not create M_TreeChar"));
			++Failures;
			return false;
		}
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bUsedWithInstancedStaticMeshes = true;
		const auto Node = [Material](UClass* Class, int32 X, int32 Y) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y); };
		auto* Char = Cast<UMaterialExpressionScalarParameter>(Node(UMaterialExpressionScalarParameter::StaticClass(), -900, -100));
		Char->ParameterName = TEXT("Char");
		Char->DefaultValue = 0.0f;
		auto* Glow = Cast<UMaterialExpressionScalarParameter>(Node(UMaterialExpressionScalarParameter::StaticClass(), -900, 50));
		Glow->ParameterName = TEXT("Glow");
		Glow->DefaultValue = 0.0f;
		// Char patches about a hand across, and finer cracks for the embers (world cm).
		auto* Patches = Cast<UMaterialExpressionNoise>(Node(UMaterialExpressionNoise::StaticClass(), -900, 200));
		Patches->Scale = 0.06f;
		Patches->Levels = 3;
		Patches->OutputMin = 0.0f;
		Patches->OutputMax = 1.0f;
		auto* Cracks = Cast<UMaterialExpressionNoise>(Node(UMaterialExpressionNoise::StaticClass(), -900, 400));
		Cracks->Scale = 0.25f;
		Cracks->Levels = 2;
		Cracks->bTurbulence = true;
		Cracks->OutputMin = 0.0f;
		Cracks->OutputMax = 1.0f;
		const auto Custom = [&](const TCHAR* Description, ECustomMaterialOutputType Type, const TCHAR* Code, int32 Y)
		{
			auto* C = Cast<UMaterialExpressionCustom>(Node(UMaterialExpressionCustom::StaticClass(), -500, Y));
			C->Description = Description;
			C->OutputType = Type;
			C->Code = Code;
			C->Inputs.Reset();
			const auto In = [C](const TCHAR* Name, UMaterialExpression* From)
			{
				FCustomInput& Input = C->Inputs.AddDefaulted_GetRef();
				Input.InputName = Name;
				Input.Input.Connect(0, From);
			};
			In(TEXT("Char"), Char);
			In(TEXT("Glow"), Glow);
			In(TEXT("P"), Patches);
			In(TEXT("K"), Cracks);
			return C;
		};
		UMaterialExpressionCustom* Opacity = Custom(TEXT("TreeCharOpacity"), CMOT_Float1,
			TEXT("float ember = saturate((K - 0.78) * 8.0) * saturate(Glow);\n")
			TEXT("float soot = saturate(Char * (0.55 + 0.9 * P));\n")
			TEXT("return saturate(max(soot, ember));"), -100);
		UMaterialExpressionCustom* Embers = Custom(TEXT("TreeCharGlow"), CMOT_Float3,
			TEXT("float ember = saturate((K - 0.78) * 8.0);\n")
			TEXT("return Glow * ember * ember * float3(1.0, 0.3, 0.05);"), 150);
		UMaterialEditingLibrary::ConnectMaterialProperty(Opacity, TEXT(""), MP_Opacity);
		auto* Unexposed = Cast<UMaterialExpressionEyeAdaptationInverse>(Node(UMaterialExpressionEyeAdaptationInverse::StaticClass(), -200, 150));
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Embers, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Embers, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Embers);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		bool bErrors = false;
		if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			for (const FString& Error : Resource->GetCompileErrors())
			{
				UE_LOG(LogLiveFireArt, Error, TEXT("M_TreeChar: %s"), *Error);
				bErrors = true;
			}
		}
		const bool bSaved = LiveFireArtSave(Material);
		Failures += bSaved && !bErrors ? 0 : 1;
		return bSaved && !bErrors;
	}
}

ULiveFireArtCommandlet::ULiveFireArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 ULiveFireArtCommandlet::Main(const FString& Params)
{
	const FString JsonFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/live_fire.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *JsonFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogLiveFireArt, Error, TEXT("Can't read %s"), *JsonFile);
		return 1;
	}
	const FString DumpDir = FPaths::ProjectSavedDir() / TEXT("LiveFire");
	IFileManager::Get().MakeDirectory(*DumpDir, true);
	int32 Failures = 0;
	for (const TSharedPtr<FJsonValue>& Entry : Root->GetArrayField(TEXT("systems")))
	{
		const TSharedPtr<FJsonObject> One = Entry->AsObject();
		const FString Name = One->GetStringField(TEXT("name"));
		const FString TemplatePath = One->GetStringField(TEXT("template"));
		UNiagaraSystem* Template = LoadObject<UNiagaraSystem>(nullptr, *TemplatePath);
		if (!Template)
		{
			UE_LOG(LogLiveFireArt, Error, TEXT("%s: no template %s (is the NiagaraFluids plugin on?)"), *Name, *TemplatePath);
			++Failures;
			continue;
		}
		Template->WaitForCompilationComplete(false, false);

		const FString PackageName = FString(LiveFireArtFolder) / Name;
		if (FPackageName::DoesPackageExist(PackageName))
		{
			IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), false, true);
		}
		UPackage* Package = CreatePackage(*PackageName);
		UNiagaraSystem* System = DuplicateObject<UNiagaraSystem>(Template, Package, FName(*Name));
		if (!System)
		{
			UE_LOG(LogLiveFireArt, Error, TEXT("%s: could not copy %s"), *Name, *TemplatePath);
			++Failures;
			continue;
		}
		System->SetFlags(RF_Public | RF_Standalone);

		TArray<TPair<FString, UNiagaraScript*>> Scripts;
		LiveFireArtScripts(*System, Scripts);

		// The template constants assets/live_fire.json sets.
		const TSharedPtr<FJsonObject>* Set = nullptr;
		int32 Changed = 0;
		if (One->TryGetObjectField(TEXT("set"), Set) && Set)
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Set)->Values)
			{
				int32 Hits = 0;
				for (const TPair<FString, UNiagaraScript*>& Script : Scripts)
				{
					if (Script.Value && LiveFireArtSet(Script.Value->RapidIterationParameters, Pair.Key, Pair.Value))
					{
						++Hits;
					}
				}
				UE_LOG(LogLiveFireArt, Display, TEXT("%s: %s set in %d script(s)"), *Name, *Pair.Key, Hits);
				if (Hits == 0)
				{
					UE_LOG(LogLiveFireArt, Warning, TEXT("%s: no constant named %s (see the dump)"), *Name, *Pair.Key);
				}
				Changed += Hits;
			}
		}

		// The dump: user parameters, renderers and materials, every constant.
		TArray<FString> Lines;
		Lines.Add(FString::Printf(TEXT("%s from %s"), *Name, *TemplatePath));
		// The brightness the game sets each frame from the camera's exposure.
		const TSharedPtr<FJsonObject>* Gain = nullptr;
		if (One->TryGetObjectField(TEXT("gain"), Gain) && Gain)
		{
			const int32 Bound = LiveFireArtBindGain(*System, (*Gain)->GetStringField(TEXT("materialParam")), (*Gain)->GetStringField(TEXT("userParam")),
				static_cast<float>((*Gain)->GetNumberField(TEXT("default"))), Lines);
			UE_LOG(LogLiveFireArt, Display, TEXT("%s: brightness bound on %d volume renderer(s)"), *Name, Bound);
			if (Bound == 0)
			{
				UE_LOG(LogLiveFireArt, Error, TEXT("%s: no volume renderer to bind the brightness on"), *Name);
				++Failures;
			}
			Changed += Bound;
		}
		LiveFireArtDumpStore(System->GetExposedParameters(), TEXT("User parameters"), Lines);
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
			Lines.Add(FString::Printf(TEXT("  Emitter %s (%s)%s"), *Handle.GetName().ToString(), Data ? (Data->SimTarget == ENiagaraSimTarget::GPUComputeSim ? TEXT("GPU") : TEXT("CPU")) : TEXT("?"),
				Handle.GetIsEnabled() ? TEXT("") : TEXT(" disabled")));
			if (!Data)
			{
				continue;
			}
			for (const UNiagaraRendererProperties* Renderer : Data->GetRenderers())
			{
				if (!Renderer)
				{
					continue;
				}
				TArray<UMaterialInterface*> Materials;
				Renderer->GetUsedMaterials(nullptr, Materials);
				FString Names;
				for (const UMaterialInterface* Material : Materials)
				{
					Names += Material ? Material->GetPathName() + TEXT(" ") : FString(TEXT("none "));
				}
				Lines.Add(FString::Printf(TEXT("    Renderer %s%s: %s"), *Renderer->GetClass()->GetName(), Renderer->GetIsEnabled() ? TEXT("") : TEXT(" (off)"), *Names));
			}
		}
		for (const TPair<FString, UNiagaraScript*>& Script : Scripts)
		{
			if (Script.Value)
			{
				LiveFireArtDumpStore(Script.Value->RapidIterationParameters, Script.Key, Lines);
			}
		}
		FFileHelper::SaveStringArrayToFile(Lines, *(DumpDir / FString::Printf(TEXT("dump_%s.txt"), *Name)));

		System->RequestCompile(Changed > 0);
		System->WaitForCompilationComplete(true, false);
		if (!LiveFireArtSave(System))
		{
			++Failures;
		}
		UE_LOG(LogLiveFireArt, Display, TEXT("%s: %d constant(s) changed, %d emitter(s)"), *Name, Changed, System->GetEmitterHandles().Num());
	}
	LiveFireArtTreeChar(Failures);
	return Failures > 0 ? 1 : 0;
}
