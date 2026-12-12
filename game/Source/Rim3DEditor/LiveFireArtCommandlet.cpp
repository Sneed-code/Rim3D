#include "LiveFireArtCommandlet.h"

#include "Dom/JsonObject.h"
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
	return Failures > 0 ? 1 : 0;
}
