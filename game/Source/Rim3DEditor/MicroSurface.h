#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2DArray.h"
#include "HAL/FileManager.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "WetnessShared.h"

/**
 * The close-up grain every model shares (docs/design/micro-surfaces.md): cast, machined and painted metal, rubber, cloth,
 * leather and so on, from the scans of tools/micro_surfaces.py, laid at real size in the model's own space by one node
 * (MicroSurfaceShader.hlsl). The WetLook commandlet puts it into every material that assets/micro_surfaces.json doesn't leave
 * out; a commandlet with a surface shader of its own can call AddNode itself.
 */
namespace MicroSurface
{
	inline const TCHAR* const TextureName = TEXT("TA_Micro");
	/** Desc and Description of everything AddNode makes. It starts with WetLook's own tag, which finds its nodes by that. */
	inline const TCHAR* const NodeTag = TEXT("WetLookMicro");
	/** The parameters an instance can set: which grain (-1 works it out from the maps) and how strong. */
	inline const FName BodyParam(TEXT("MicroBody"));
	inline const FName BareParam(TEXT("MicroBare"));
	inline const FName AmountParam(TEXT("MicroAmount"));
	/** Furniture's and machines' own wear and dirt (PropMaterials.h), set by the list's "age". */
	inline const FName WearParam(TEXT("WearAmount"));
	inline const FName DirtParam(TEXT("DirtAmount"));
	inline const FName RustParam(TEXT("OldRust"));
	/** Of a place's copies, how many are at most well kept, lightly used, worn (assets/condition.json's mix, added up). */
	inline const FName SharesParam(TEXT("WearShares"));

	struct FRule
	{
		TArray<FString> Match;
		float Body = -1.0f;
		float Bare = -1.0f;
		float Amount = 1.0f;
		float Wear = 0.0f;
		float Dirt = 0.0f;
		float Rust = 0.15f;
		FLinearColor Shares = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

		bool Fits(const FString& PackageName) const
		{
			return Match.ContainsByPredicate([&PackageName](const FString& Wild) { return PackageName.MatchesWildcard(Wild); });
		}
	};

	struct FLibrary
	{
		UTexture2DArray* Layers = nullptr;
		FString Code;
		TArray<FRule> Rules;
		TArray<FRule> Left;
		TArray<FRule> Age;
		TArray<FString> WornOnly;

		bool IsReady() const { return Layers && !Code.IsEmpty(); }
		bool Leaves(const FString& PackageName) const
		{
			return Left.ContainsByPredicate([&PackageName](const FRule& Rule) { return Rule.Fits(PackageName); });
		}
		const FRule* RuleFor(const FString& PackageName) const
		{
			return Rules.FindByPredicate([&PackageName](const FRule& Rule) { return Rule.Fits(PackageName); });
		}
		const FRule* AgeFor(const FString& PackageName) const
		{
			return Age.FindByPredicate([&PackageName](const FRule& Rule) { return Rule.Fits(PackageName); });
		}
		/** The node's code for one material: the same but for the space its normal is in. */
		FString CodeFor(const UMaterial* Material) const
		{
			return FString(Material->bTangentSpaceNormal
				? TEXT("#define MICRO_NORMAL(l) normalize(Nrm + mul(Parameters.TangentToWorld, (l)))\n")
				: TEXT("#define MICRO_NORMAL(l) normalize(Nrm + (l))\n")) + Code;
		}
	};

	inline TArray<FString> Words(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key)
	{
		TArray<FString> Out;
		Object->TryGetStringArrayField(Key, Out);
		return Out;
	}

	/** TA_Micro from the layers of tools/micro_surfaces.py, made again when they are newer. */
	inline UTexture2DArray* LoadLayers(int32 Size, int32 Count)
	{
		const FString Package = FString(WetnessShared::Folder) / TextureName;
		const FString Source = FPaths::ProjectContentDir() / TEXT("ThirdParty/MicroSurfaces/micro.bin");
		const FString AssetFile = FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension());
		UTexture2DArray* Texture = LoadObject<UTexture2DArray>(nullptr, *(Package + TEXT(".") + TextureName), nullptr, LOAD_NoWarn | LOAD_Quiet);
		IFileManager& Files = IFileManager::Get();
		if (Texture && (!Files.FileExists(*Source) || Files.GetTimeStamp(*Source) <= Files.GetTimeStamp(*AssetFile)))
		{
			return Texture;
		}
		TArray64<uint8> Bytes;
		if (Size <= 0 || Count <= 0 || !FFileHelper::LoadFileToArray(Bytes, *Source, FILEREAD_Silent) || Bytes.Num() != static_cast<int64>(Size) * Size * 4 * Count)
		{
			return Texture;
		}
		if (!Texture)
		{
			Texture = NewObject<UTexture2DArray>(CreatePackage(*Package), TextureName, RF_Public | RF_Standalone);
		}
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Size, Size, Count, 1, TSF_BGRA8, Bytes.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->MipGenSettings = TMGS_SimpleAverage;
		Texture->Filter = TF_Trilinear;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->NeverStream = true;  // one texture (about 31 MB) that is on screen all the time
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->PostEditChange();
		UPackage* Outer = Texture->GetOutermost();
		Outer->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Outer, Texture, *AssetFile, Args) ? Texture : nullptr;
	}

	/** The list, the texture and the shader. Not ready (and Why says so) when one is missing: nothing gets grain then. */
	inline FLibrary Load(FString& Why)
	{
		FLibrary Library;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const FString ListFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/micro_surfaces.json"));
		if (!FFileHelper::LoadFileToString(Text, *ListFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			Why = TEXT("cannot read ") + ListFile;
			return Library;
		}
		TArray<FString> Names;
		FString Metres;
		FString Defines;
		const TArray<TSharedPtr<FJsonValue>>* Surfaces = nullptr;
		if (Root->TryGetArrayField(TEXT("surfaces"), Surfaces))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Surfaces)
			{
				const TSharedPtr<FJsonObject> Surface = Value->AsObject();
				const FString Name = Surface->GetStringField(TEXT("name"));
				Defines += FString::Printf(TEXT("#define MICRO_%s %d.0\n"), *Name.ToUpper(), Names.Num());
				Metres += FString::Printf(TEXT("%s%.4f"), Names.IsEmpty() ? TEXT("") : TEXT(", "), Surface->GetNumberField(TEXT("metres")));
				Names.Add(Name);
			}
		}
		// How well kept things are in each kind of place, one table for both games.
		TSharedPtr<FJsonObject> Conditions;
		const TSharedPtr<FJsonObject>* Mixes = nullptr;
		const FString ConditionFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/condition.json"));
		FString ConditionText;
		if (!FFileHelper::LoadFileToString(ConditionText, *ConditionFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ConditionText), Conditions)
			|| !Conditions.IsValid() || !Conditions->TryGetObjectField(TEXT("mix"), Mixes))
		{
			Why = TEXT("cannot read ") + ConditionFile;
			return Library;
		}
		const auto Read = [&Root, &Names, Mixes](const TCHAR* Key, TArray<FRule>& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
			if (!Root->TryGetArrayField(Key, Array))
			{
				return;
			}
			for (const TSharedPtr<FJsonValue>& Value : *Array)
			{
				const TSharedPtr<FJsonObject> Object = Value->AsObject();
				FRule& Rule = Out.AddDefaulted_GetRef();
				Rule.Match = Words(Object, TEXT("match"));
				FString Word;
				Rule.Body = Object->TryGetStringField(TEXT("body"), Word) ? static_cast<float>(Names.Find(Word)) : -1.0f;
				Rule.Bare = Object->TryGetStringField(TEXT("bare"), Word) ? static_cast<float>(Names.Find(Word)) : -1.0f;
				double Amount = 1.0;
				Object->TryGetNumberField(TEXT("amount"), Amount);
				Rule.Amount = static_cast<float>(Amount);
				Object->TryGetNumberField(TEXT("wear"), Rule.Wear);
				Object->TryGetNumberField(TEXT("dirt"), Rule.Dirt);
				Object->TryGetNumberField(TEXT("rust"), Rule.Rust);
				const TArray<TSharedPtr<FJsonValue>>* Mix = nullptr;
				if (Object->TryGetStringField(TEXT("place"), Word) && (*Mixes)->TryGetArrayField(Word, Mix) && Mix->Num() == 4)
				{
					const double Well = (*Mix)[0]->AsNumber();
					const double Used = Well + (*Mix)[1]->AsNumber();
					const double Worn = Used + (*Mix)[2]->AsNumber();
					const double All = FMath::Max(1.0, Worn + (*Mix)[3]->AsNumber());
					Rule.Shares = FLinearColor(static_cast<float>(Well / All), static_cast<float>(Used / All), static_cast<float>(Worn / All), 1.0f);
				}
			}
		};
		Read(TEXT("rules"), Library.Rules);
		Read(TEXT("left"), Library.Left);
		Read(TEXT("age"), Library.Age);
		Library.WornOnly = Words(Root, TEXT("wornOnly"));
		double Size = 0.0;
		Root->TryGetNumberField(TEXT("size"), Size);
		Library.Layers = LoadLayers(static_cast<int32>(Size), Names.Num());
		if (!Library.Layers)
		{
			Why = TEXT("no grain layers; run tools/micro_surfaces.py");
			return Library;
		}
		FString Shader;
		const FString ShaderFile = FPaths::GameSourceDir() / TEXT("Rim3DEditor/MicroSurfaceShader.hlsl");
		if (!FFileHelper::LoadFileToString(Shader, *ShaderFile))
		{
			Why = TEXT("cannot read ") + ShaderFile;
			return Library;
		}
		Shader.ReplaceInline(TEXT("\r"), TEXT(""));
		Library.Code = TEXT("#define MICRO_SCAN(uv, layer, dx, dy) Micro.SampleGrad(MicroSampler, float3(uv, layer), dx, dy)\n") + Defines +
			FString::Printf(TEXT("static const float kMicroMetres[%d] = {%s};\n"), Names.Num(), *Metres) + Shader;
		return Library;
	}

	template <typename T>
	T* Node(UMaterial* Material, int32 X, int32 Y)
	{
		T* Made = Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
		Made->Desc = NodeTag;
		return Made;
	}

	/**
	 * The grain on a material's own colour (output 0), roughness (1) and normal (2). bSkinned: people's clothes, held in the
	 * rest pose so nothing slides when they move. Rule: the master's own default (its instances can set theirs), or null.
	 */
	inline UMaterialExpressionCustom* AddNode(UMaterial* Material, const FLibrary& Library, UMaterialParameterCollection* Collection, const FRule* Rule, bool bSkinned,
		const FExpressionInput& Base, const FExpressionInput& Rough, const FExpressionInput& Metal, const FExpressionInput& Normal)
	{
		auto* Custom = Node<UMaterialExpressionCustom>(Material, -600, -2300);
		Custom->Description = NodeTag;
		Custom->OutputType = CMOT_Float3;
		Custom->Code = Library.CodeFor(Material);
		Custom->Inputs.Reset();
		const auto Wire = [Custom](const TCHAR* Name, const FExpressionInput& From)
		{
			FCustomInput& In = Custom->Inputs.AddDefaulted_GetRef();
			In.InputName = Name;
			In.Input = From;
		};
		const auto From = [&Wire](const TCHAR* Name, UMaterialExpression* Expression)
		{
			FExpressionInput In;
			In.Connect(0, Expression);
			Wire(Name, In);
		};
		Wire(TEXT("Base"), Base);
		Wire(TEXT("Rough"), Rough);
		Wire(TEXT("Metal"), Metal);
		Wire(TEXT("Nrm"), Normal);

		UMaterialExpression* Own = nullptr;
		if (bSkinned)
		{
			// The rest pose is known to the vertices only: carried to the pixels.
			auto* Rest = Node<UMaterialExpressionPreSkinnedPosition>(Material, -1500, -2300);
			auto* Carried = Node<UMaterialExpressionVertexInterpolator>(Material, -1300, -2300);
			Carried->Input.Connect(0, Rest);
			Own = Carried;
		}
		else
		{
			Own = Node<UMaterialExpressionLocalPosition>(Material, -1500, -2300);
		}
		auto* World = Node<UMaterialExpressionWorldPosition>(Material, -1500, -2100);
		World->WorldPositionShaderOffset = WPT_CameraRelative;  // small numbers: only its change over a pixel is used
		From(TEXT("P"), Own);
		const TPair<const TCHAR*, UMaterialExpression*> Changes[] = {{TEXT("PX"), Own}, {TEXT("WX"), World}};
		int32 Y = -2250;
		for (const TPair<const TCHAR*, UMaterialExpression*>& Change : Changes)
		{
			auto* Across = Node<UMaterialExpressionDDX>(Material, -1000, Y);
			Across->Value.Connect(0, Change.Value);
			From(Change.Key, Across);
			auto* Down = Node<UMaterialExpressionDDY>(Material, -1000, Y + 60);
			Down->Value.Connect(0, Change.Value);
			From(Change.Value == Own ? TEXT("PY") : TEXT("WY"), Down);
			Y += 150;
		}
		const auto Number = [&](const TCHAR* Input, FName Param, float Value)
		{
			auto* Scalar = Node<UMaterialExpressionScalarParameter>(Material, -1000, Y);
			Scalar->ParameterName = Param;
			Scalar->Group = TEXT("Micro");
			Scalar->DefaultValue = Value;
			From(Input, Scalar);
			Y += 60;
		};
		Number(TEXT("Body"), BodyParam, Rule ? Rule->Body : -1.0f);
		Number(TEXT("Bare"), BareParam, Rule ? Rule->Bare : -1.0f);
		Number(TEXT("Amount"), AmountParam, Rule ? Rule->Amount : 1.0f);
		auto* Quality = Node<UMaterialExpressionCollectionParameter>(Material, -1000, Y);
		Quality->Collection = Collection;
		Quality->ParameterName = WetnessShared::MicroParam;
		Quality->ParameterId = Collection->GetParameterId(WetnessShared::MicroParam);
		From(TEXT("Quality"), Quality);
		if (bSkinned)
		{
			auto* One = Node<UMaterialExpressionConstant>(Material, -1000, Y + 180);
			From(TEXT("Copy"), One);  // people are one of a kind
		}
		else
		{
			From(TEXT("Copy"), Node<UMaterialExpressionPerInstanceRandom>(Material, -1000, Y + 180));
		}
		auto* Fixed = Node<UMaterialExpressionConstant>(Material, -1000, Y + 60);
		Fixed->R = bSkinned ? 1.0f : 0.0f;
		From(TEXT("Fixed"), Fixed);
		auto* Layers = Node<UMaterialExpressionTextureObject>(Material, -1000, Y + 120);
		Layers->Texture = Library.Layers;
		Layers->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Library.Layers);
		From(TEXT("Micro"), Layers);

		FCustomOutput& RoughOut = Custom->AdditionalOutputs.AddDefaulted_GetRef();
		RoughOut.OutputName = TEXT("OutRough");
		RoughOut.OutputType = CMOT_Float1;
		FCustomOutput& NormalOut = Custom->AdditionalOutputs.AddDefaulted_GetRef();
		NormalOut.OutputName = TEXT("OutNormal");
		NormalOut.OutputType = CMOT_Float3;
		Custom->RebuildOutputs();
		return Custom;
	}
}
