#include "BreakArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "GeometryCollection/Facades/CollectionRemoveOnBreakFacade.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionClusteringUtility.h"
#include "GeometryCollection/GeometryCollectionEngineConversion.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "ImageCore.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ShaderCompiler.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogBreakArt, Log, All);

namespace
{
	const TCHAR* const BrkArtFolder = TEXT("/Game/Rim3D/Generated/Breakable");
	constexpr int32 BrkArtTexSize = 64;

	FString BrkArtRepo()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("..")));
	}

	FString BrkArtSaved()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Breakable")));
	}

	TSharedPtr<FJsonObject> BrkArtReadJson(const FString& File)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return nullptr;
		}
		return Root;
	}

	bool BrkArtWriteJson(const FString& File, const TSharedRef<FJsonObject>& Root)
	{
		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		return FFileHelper::SaveStringToFile(Text, *File);
	}

	bool BrkArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Materials

	UMaterialExpression* BrkArtNode(UMaterial* Material, UClass* Class, int32 X, int32 Y)
	{
		return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
	}

	UMaterialExpressionScalarParameter* BrkArtScalar(UMaterial* Material, const TCHAR* Name, float Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionScalarParameter>(BrkArtNode(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, Y));
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	enum class EBrkArtTex : uint8
	{
		Color,
		Normal,
		Rough,
	};

	UMaterialExpressionTextureObjectParameter* BrkArtTexture(UMaterial* Material, const TCHAR* Name, EBrkArtTex Use, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionTextureObjectParameter>(BrkArtNode(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1100, Y));
		Node->ParameterName = Name;
		if (Use == EBrkArtTex::Normal)
		{
			Node->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"));
			Node->SamplerType = SAMPLERTYPE_Normal;
		}
		else
		{
			Node->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
			Node->SamplerType = Use == EBrkArtTex::Rough ? SAMPLERTYPE_Masks : SAMPLERTYPE_Color;
		}
		return Node;
	}

	void BrkArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 OutputIndex = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(OutputIndex, From);
	}

	/**
	 * The two master materials. Inside: the crack faces, UVs already in repeats of the texture (fracture.py), tinted toward the
	 * part's own colour (its vertex colour) by PartTint. Outer: a stuff wall kit's faces, UVs in metres, the stuff's surface
	 * textures copied in by the game (same parameter names as M_Surface).
	 */
	UMaterial* BrkArtMakeMaster(const TCHAR* Name, bool bInside)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, FString(BrkArtFolder) / TEXT("Materials"), UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_GeometryCollections, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_StaticLighting, bRecompile);

		auto* Coord = BrkArtNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, -200);
		auto* VertexColor = BrkArtNode(Material, UMaterialExpressionVertexColor::StaticClass(), -1400, -100);
		auto* Tint = Cast<UMaterialExpressionVectorParameter>(BrkArtNode(Material, UMaterialExpressionVectorParameter::StaticClass(), -1400, 0));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor::White;
		auto* Col = BrkArtTexture(Material, TEXT("ColorMap"), EBrkArtTex::Color, 600);
		auto* Rough = BrkArtTexture(Material, TEXT("RoughMap"), EBrkArtTex::Rough, 700);
		auto* Nrm = BrkArtTexture(Material, TEXT("NormalMap"), EBrkArtTex::Normal, 800);

		auto* ColorNode = Cast<UMaterialExpressionCustom>(BrkArtNode(Material, UMaterialExpressionCustom::StaticClass(), -300, 0));
		ColorNode->Description = bInside ? TEXT("InsideColor") : TEXT("OuterColor");
		ColorNode->OutputType = CMOT_Float4;
		ColorNode->Inputs.Reset();
		BrkArtInput(ColorNode, TEXT("UV"), Coord);
		BrkArtInput(ColorNode, TEXT("Col"), Col);
		BrkArtInput(ColorNode, TEXT("Rough"), Rough);
		BrkArtInput(ColorNode, TEXT("Tint"), Tint);
		BrkArtInput(ColorNode, TEXT("RoughScale"), BrkArtScalar(Material, TEXT("RoughScale"), 1.0f, 200));
		auto* NormalNode = Cast<UMaterialExpressionCustom>(BrkArtNode(Material, UMaterialExpressionCustom::StaticClass(), -300, 500));
		NormalNode->Description = TEXT("CrackNormal");
		NormalNode->OutputType = CMOT_Float3;
		NormalNode->Inputs.Reset();
		BrkArtInput(NormalNode, TEXT("UV"), Coord);
		BrkArtInput(NormalNode, TEXT("Nrm"), Nrm);
		if (bInside)
		{
			BrkArtInput(ColorNode, TEXT("VC"), VertexColor);
			BrkArtInput(ColorNode, TEXT("PartTint"), BrkArtScalar(Material, TEXT("PartTint"), 0.3f, 300));
			BrkArtInput(NormalNode, TEXT("Tile"), BrkArtScalar(Material, TEXT("UnusedTile"), 1.0f, 900));
			ColorNode->Code = TEXT(
				"float3 c = Texture2DSample(Col, ColSampler, UV).rgb * Tint.rgb;\n"
				"float l = max(dot(VC.rgb, float3(0.2126, 0.7152, 0.0722)), 0.02);\n"
				"float3 hue = clamp(VC.rgb / l, 0.0, 3.0);\n"
				"c *= lerp(float3(1.0, 1.0, 1.0), hue, PartTint);\n"
				"float r = Texture2DSample(Rough, RoughSampler, UV).r;\n"
				"return float4(c, saturate(r * RoughScale));\n");
			NormalNode->Code = TEXT(
				"float2 n = Texture2DSample(Nrm, NrmSampler, UV * Tile).xy * 2.0 - 1.0;\n"
				"return normalize(float3(n, sqrt(saturate(1.0 - dot(n, n)))));\n");
		}
		else
		{
			auto* Tile = BrkArtScalar(Material, TEXT("Tile"), 2.0f, 300);
			BrkArtInput(ColorNode, TEXT("Tile"), Tile);
			BrkArtInput(ColorNode, TEXT("Saturation"), BrkArtScalar(Material, TEXT("Saturation"), 1.0f, 400));
			BrkArtInput(NormalNode, TEXT("Tile"), Tile);
			ColorNode->Code = TEXT(
				"float2 uv = UV / max(Tile, 0.01);\n"
				"float3 c = Texture2DSample(Col, ColSampler, uv).rgb;\n"
				"float luma = dot(c, float3(0.2126, 0.7152, 0.0722));\n"
				"c = lerp(luma.xxx, c, Saturation) * Tint.rgb;\n"
				"float r = Texture2DSample(Rough, RoughSampler, uv).r;\n"
				"return float4(c, saturate(r * RoughScale));\n");
			NormalNode->Code = TEXT(
				"float2 n = Texture2DSample(Nrm, NrmSampler, UV / max(Tile, 0.01)).xy * 2.0 - 1.0;\n"
				"return normalize(float3(n, sqrt(saturate(1.0 - dot(n, n)))));\n");
		}
		auto* Rgb = Cast<UMaterialExpressionComponentMask>(BrkArtNode(Material, UMaterialExpressionComponentMask::StaticClass(), 100, 0));
		Rgb->R = Rgb->G = Rgb->B = 1;
		Rgb->A = 0;
		Rgb->Input.Connect(0, ColorNode);
		auto* Alpha = Cast<UMaterialExpressionComponentMask>(BrkArtNode(Material, UMaterialExpressionComponentMask::StaticClass(), 100, 200));
		Alpha->R = Alpha->G = Alpha->B = 0;
		Alpha->A = 1;
		Alpha->Input.Connect(0, ColorNode);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rgb, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(NormalNode, TEXT(""), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(BrkArtScalar(Material, TEXT("Metallic"), 0.0f, 500), TEXT(""), MP_Metallic);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	UTexture2D* BrkArtImportTexture(const FString& Id, const TCHAR* Kind, EBrkArtTex Use)
	{
		FString File;
		for (const TCHAR* Extension : {TEXT("jpg"), TEXT("png")})
		{
			const FString Candidate = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ThirdParty/BreakInside"), FString::Printf(TEXT("%s_%s.%s"), *Id, Kind, Extension));
			if (FPaths::FileExists(Candidate))
			{
				File = Candidate;
				break;
			}
		}
		if (File.IsEmpty())
		{
			return nullptr;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = FString(BrkArtFolder) / TEXT("Inside");
		Task->DestinationName = FString::Printf(TEXT("T_Inside_%s_%s"), *Id, Kind);
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (UTexture2D* Texture = Cast<UTexture2D>(Object))
			{
				Texture->LODGroup = Use == EBrkArtTex::Normal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
				Texture->CompressionSettings = Use == EBrkArtTex::Normal ? TC_Normalmap : (Use == EBrkArtTex::Rough ? TC_Masks : TC_Default);
				Texture->SRGB = Use == EBrkArtTex::Color;
				Texture->AddressX = TA_Wrap;
				Texture->AddressY = TA_Wrap;
				Texture->PostEditChange();
				BrkArtSave(Texture);
				return Texture;
			}
		}
		return nullptr;
	}

	FLinearColor BrkArtSrgbList(const TSharedPtr<FJsonObject>& Info, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Info->TryGetArrayField(Field, List) && List->Num() >= 3)
		{
			return FLinearColor(FMath::Pow(static_cast<float>((*List)[0]->AsNumber()), 2.2f), FMath::Pow(static_cast<float>((*List)[1]->AsNumber()), 2.2f),
				FMath::Pow(static_cast<float>((*List)[2]->AsNumber()), 2.2f), 1.0f);
		}
		return FLinearColor::White;
	}

	float BrkArtNumber(const TSharedPtr<FJsonObject>& Info, const TCHAR* Field, double Default)
	{
		double Value = Default;
		Info->TryGetNumberField(Field, Value);
		return static_cast<float>(Value);
	}

	int32 BrkArtMakeMaterials(const TSharedPtr<FJsonObject>& Config)
	{
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(FString(BrkArtFolder) / TEXT("Materials")), false, true);
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(FString(BrkArtFolder) / TEXT("Inside")), false, true);
		UMaterial* Inside = BrkArtMakeMaster(TEXT("M_BreakInside"), true);
		UMaterial* Outer = BrkArtMakeMaster(TEXT("M_BreakOuter"), false);
		if (!Inside || !Outer)
		{
			UE_LOG(LogBreakArt, Error, TEXT("Could not make the break materials"));
			return 1;
		}
		TArray<UObject*> ToSave = {Inside, Outer};
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		int32 Missing = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Config->GetObjectField(TEXT("insides"))->Values)
		{
			const TSharedPtr<FJsonObject> Info = Pair.Value->AsObject();
			UTexture2D* Color = BrkArtImportTexture(Pair.Key, TEXT("color"), EBrkArtTex::Color);
			UTexture2D* Normal = BrkArtImportTexture(Pair.Key, TEXT("normal"), EBrkArtTex::Normal);
			UTexture2D* Rough = BrkArtImportTexture(Pair.Key, TEXT("rough"), EBrkArtTex::Rough);
			if (!Color)
			{
				UE_LOG(LogBreakArt, Warning, TEXT("No colour texture for inside %s (python tools/breakage/inside_textures.py): drawn in its tint"), *Pair.Key);
				++Missing;
			}
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = Inside;
			UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(FString::Printf(TEXT("MI_Inside_%s"), *Pair.Key), FString(BrkArtFolder) / TEXT("Materials"), UMaterialInstanceConstant::StaticClass(), Factory));
			if (!Instance)
			{
				return 1;
			}
			if (Color)
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("ColorMap"), Color);
			}
			if (Normal)
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("NormalMap"), Normal);
			}
			if (Rough)
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("RoughMap"), Rough);
			}
			UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Instance, TEXT("Tint"), BrkArtSrgbList(Info, TEXT("tint")));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("PartTint"), BrkArtNumber(Info, TEXT("partTint"), 0.3));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("RoughScale"), BrkArtNumber(Info, TEXT("rough"), 1.0));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Metallic"), BrkArtNumber(Info, TEXT("metal"), 0.0));
			UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
			ToSave.Add(Instance);
		}
		// The kits' default look (the game swaps in the stuff's surface).
		{
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = Outer;
			if (UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(TEXT("MI_BreakOuterDefault"), FString(BrkArtFolder) / TEXT("Materials"), UMaterialInstanceConstant::StaticClass(), Factory)))
			{
				UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Instance, TEXT("Tint"), FLinearColor(0.35f, 0.35f, 0.36f));
				UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
				ToSave.Add(Instance);
			}
		}
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		bool bErrors = false;
		for (UMaterial* Master : {Inside, Outer})
		{
			if (const FMaterialResource* Resource = Master->GetMaterialResource(GMaxRHIShaderPlatform))
			{
				for (const FString& Error : Resource->GetCompileErrors())
				{
					UE_LOG(LogBreakArt, Error, TEXT("%s: %s"), *Master->GetName(), *Error);
					bErrors = true;
				}
			}
		}
		bool bSaved = true;
		for (UObject* Object : ToSave)
		{
			bSaved &= BrkArtSave(Object);
		}
		UE_LOG(LogBreakArt, Display, TEXT("%s the break materials: %d insides (%d without textures)"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), ToSave.Num() - 3, Missing);
		return bSaved && !bErrors ? 0 : 1;
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Export

	/** Writes a texture's first mip at 64 x 64 as u32 width, u32 height, RGBA8 rows (colour maps in sRGB). */
	bool BrkArtDumpTexture(UTexture* Texture, const FString& File)
	{
		UTexture2D* Texture2D = Cast<UTexture2D>(Texture);
		if (!Texture2D || !Texture2D->Source.IsValid())
		{
			return false;
		}
		FImage Image;
		if (!Texture2D->Source.GetMipImage(Image, 0))
		{
			return false;
		}
		FImage Small;
		Image.ResizeTo(Small, BrkArtTexSize, BrkArtTexSize, ERawImageFormat::BGRA8, Texture2D->SRGB ? EGammaSpace::sRGB : EGammaSpace::Linear);
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(8 + BrkArtTexSize * BrkArtTexSize * 4);
		const uint32 Size = BrkArtTexSize;
		FMemory::Memcpy(Bytes.GetData(), &Size, 4);
		FMemory::Memcpy(Bytes.GetData() + 4, &Size, 4);
		const uint8* Pixels = Small.RawData.GetData();
		for (int32 I = 0; I < BrkArtTexSize * BrkArtTexSize; ++I)
		{
			Bytes[8 + I * 4 + 0] = Pixels[I * 4 + 2];
			Bytes[8 + I * 4 + 1] = Pixels[I * 4 + 1];
			Bytes[8 + I * 4 + 2] = Pixels[I * 4 + 0];
			Bytes[8 + I * 4 + 3] = Pixels[I * 4 + 3];
		}
		return FFileHelper::SaveArrayToFile(Bytes, *File);
	}

	UTexture* BrkArtFindTexture(const UMaterialInterface* Material, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* Name : Names)
		{
			UTexture* Texture = nullptr;
			if (Material->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Texture) && Texture)
			{
				return Texture;
			}
		}
		return nullptr;
	}

	bool BrkArtExportModel(const FString& Name, const FString& MeshPath, const FString& SrcDir)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			UE_LOG(LogBreakArt, Warning, TEXT("%s: mesh %s not found (its art step has not run here); skipped"), *Name, *MeshPath);
			return false;
		}
		const FString PackageFile = FPackageName::LongPackageNameToFilename(Mesh->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		const FString Hash = LexToString(FMD5Hash::HashFile(*PackageFile));
		const FString MetaFile = SrcDir / (Name + TEXT(".json"));
		if (const TSharedPtr<FJsonObject> Old = BrkArtReadJson(MetaFile))
		{
			if (Old->GetStringField(TEXT("hash")) == Hash && FPaths::FileExists(SrcDir / (Name + TEXT(".r3m"))))
			{
				return true;  // unchanged
			}
		}
		const FMeshDescription* Desc = Mesh->GetMeshDescription(0);
		if (!Desc)
		{
			UE_LOG(LogBreakArt, Warning, TEXT("%s: no mesh description; skipped"), *Name);
			return false;
		}
		FStaticMeshConstAttributes Attributes(*Desc);
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		const TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();

		TArray<int32> VertexIndex;
		VertexIndex.Init(INDEX_NONE, Desc->Vertices().GetArraySize());
		TArray<FVector3f> OutPos;
		for (const FVertexID Vertex : Desc->Vertices().GetElementIDs())
		{
			VertexIndex[Vertex.GetValue()] = OutPos.Add(Positions[Vertex]);
		}
		TArray<uint32> OutTris;
		TArray<uint16> OutSlot;
		TArray<FVector3f> OutNormals;
		TArray<FVector2f> OutUVs;
		for (const FTriangleID Triangle : Desc->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexInstanceID> Corners = Desc->GetTriangleVertexInstances(Triangle);
			for (int32 C = 0; C < 3; ++C)
			{
				OutTris.Add(static_cast<uint32>(VertexIndex[Desc->GetVertexInstanceVertex(Corners[C]).GetValue()]));
				OutNormals.Add(Normals[Corners[C]]);
				OutUVs.Add(UVs.GetNumChannels() > 0 ? UVs.Get(Corners[C], 0) : FVector2f::ZeroVector);
			}
			const FPolygonGroupID Group = Desc->GetTrianglePolygonGroup(Triangle);
			int32 Slot = Group.GetValue();
			const FName SlotName = SlotNames[Group];
			for (int32 M = 0; M < Materials.Num(); ++M)
			{
				if (Materials[M].ImportedMaterialSlotName == SlotName || Materials[M].MaterialSlotName == SlotName)
				{
					Slot = M;
					break;
				}
			}
			OutSlot.Add(static_cast<uint16>(FMath::Clamp(Slot, 0, FMath::Max(0, Materials.Num() - 1))));
		}
		TArray<uint8> Bytes;
		const auto Put = [&Bytes](const void* Data, int64 Size)
		{
			const int64 At = Bytes.Num();
			Bytes.AddUninitialized(Size);
			FMemory::Memcpy(Bytes.GetData() + At, Data, Size);
		};
		const uint32 Header[4] = {0x4D423352u /* R3BM */, 1u, static_cast<uint32>(OutPos.Num()), static_cast<uint32>(OutSlot.Num())};
		Put(Header, sizeof(Header));
		Put(OutPos.GetData(), OutPos.Num() * sizeof(FVector3f));
		Put(OutTris.GetData(), OutTris.Num() * sizeof(uint32));
		Put(OutSlot.GetData(), OutSlot.Num() * sizeof(uint16));
		Put(OutNormals.GetData(), OutNormals.Num() * sizeof(FVector3f));
		Put(OutUVs.GetData(), OutUVs.Num() * sizeof(FVector2f));
		if (!FFileHelper::SaveArrayToFile(Bytes, *(SrcDir / (Name + TEXT(".r3m")))))
		{
			return false;
		}

		// Each slot's textures, small, so Blender can tell the parts apart by how they look.
		const FString TexDir = SrcDir / Name;
		IFileManager::Get().MakeDirectory(*TexDir, true);
		TArray<TSharedPtr<FJsonValue>> Slots;
		for (int32 M = 0; M < Materials.Num(); ++M)
		{
			const TSharedRef<FJsonObject> Slot = MakeShared<FJsonObject>();
			const UMaterialInterface* Material = Materials[M].MaterialInterface;
			Slot->SetStringField(TEXT("material"), Material ? Material->GetPathName() : FString());
			if (Material)
			{
				const auto Dump = [&](const TCHAR* Kind, std::initializer_list<const TCHAR*> Names)
				{
					if (UTexture* Texture = BrkArtFindTexture(Material, Names))
					{
						const FString File = FString::Printf(TEXT("slot%d_%s.rgba"), M, Kind);
						if (BrkArtDumpTexture(Texture, TexDir / File))
						{
							Slot->SetStringField(Kind, File);
						}
					}
				};
				Dump(TEXT("color"), {TEXT("BaseColorMap"), TEXT("BaseColorTexture"), TEXT("ColorMap"), TEXT("BaseColor"), TEXT("Albedo"), TEXT("Diffuse")});
				Dump(TEXT("orm"), {TEXT("ORMMap"), TEXT("ORM")});
				Dump(TEXT("metal"), {TEXT("MetallicMap"), TEXT("Metallic")});
				Dump(TEXT("rough"), {TEXT("RoughnessMap"), TEXT("RoughMap"), TEXT("Roughness")});
				float Scalar = 0.0f;
				if (Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("UseORM")), Scalar))
				{
					Slot->SetBoolField(TEXT("useOrm"), Scalar > 0.5f);
				}
				if (Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("RoughnessScale")), Scalar))
				{
					Slot->SetNumberField(TEXT("roughScale"), Scalar);
				}
				FLinearColor Colour;
				for (const TCHAR* VectorName : {TEXT("BaseColor"), TEXT("Color"), TEXT("Tint")})
				{
					if (Material->GetVectorParameterValue(FHashedMaterialParameterInfo(VectorName), Colour))
					{
						TArray<TSharedPtr<FJsonValue>> List = {MakeShared<FJsonValueNumber>(Colour.R), MakeShared<FJsonValueNumber>(Colour.G), MakeShared<FJsonValueNumber>(Colour.B)};
						Slot->SetArrayField(TEXT("constColor"), List);
						break;
					}
				}
			}
			Slots.Add(MakeShared<FJsonValueObject>(Slot));
		}
		const TSharedRef<FJsonObject> Meta = MakeShared<FJsonObject>();
		Meta->SetStringField(TEXT("name"), Name);
		Meta->SetStringField(TEXT("mesh"), MeshPath);
		Meta->SetStringField(TEXT("hash"), Hash);
		Meta->SetNumberField(TEXT("triangles"), OutSlot.Num());
		Meta->SetArrayField(TEXT("slots"), Slots);
		return BrkArtWriteJson(MetaFile, Meta);
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Build

	struct FBrkArtPiece
	{
		TArray<FVector3f> Pos;
		TArray<uint32> Tris;
		TArray<uint16> Slot;
		TArray<FVector3f> Normals;
		TArray<FVector2f> UVs;
		TArray<FColor> Colors;
	};

	bool BrkArtReadPieces(const FString& File, TArray<FBrkArtPiece>& Out)
	{
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *File) || Data.Num() < 12 || FMemory::Memcmp(Data.GetData(), "R3BP", 4) != 0)
		{
			return false;
		}
		int64 At = 4;
		const auto Get = [&Data, &At](void* To, int64 Size) -> bool
		{
			if (At + Size > Data.Num())
			{
				return false;
			}
			FMemory::Memcpy(To, Data.GetData() + At, Size);
			At += Size;
			return true;
		};
		uint32 Version = 0, Count = 0;
		if (!Get(&Version, 4) || !Get(&Count, 4))
		{
			return false;
		}
		for (uint32 P = 0; P < Count; ++P)
		{
			uint32 NV = 0, NT = 0;
			if (!Get(&NV, 4) || !Get(&NT, 4))
			{
				return false;
			}
			FBrkArtPiece& Piece = Out.AddDefaulted_GetRef();
			Piece.Pos.SetNumUninitialized(NV);
			Piece.Tris.SetNumUninitialized(NT * 3);
			Piece.Slot.SetNumUninitialized(NT);
			Piece.Normals.SetNumUninitialized(NT * 3);
			Piece.UVs.SetNumUninitialized(NT * 3);
			Piece.Colors.SetNumUninitialized(NT * 3);
			if (!Get(Piece.Pos.GetData(), NV * 12) || !Get(Piece.Tris.GetData(), NT * 12) || !Get(Piece.Slot.GetData(), NT * 2) || !Get(Piece.Normals.GetData(), NT * 36) ||
				!Get(Piece.UVs.GetData(), NT * 24) || !Get(Piece.Colors.GetData(), NT * 12))
			{
				return false;
			}
		}
		return true;
	}

	/** One piece as a mesh description with a polygon group for every material slot of the collection (group = slot). */
	bool BrkArtPieceDescription(const FBrkArtPiece& Piece, int32 SlotCount, FMeshDescription& Desc)
	{
		FStaticMeshAttributes Attributes(Desc);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		UVs.SetNumChannels(1);
		TArray<FPolygonGroupID> Groups;
		for (int32 S = 0; S < SlotCount; ++S)
		{
			Groups.Add(Desc.CreatePolygonGroup());
		}
		Desc.ReserveNewVertices(Piece.Pos.Num());
		Desc.ReserveNewVertexInstances(Piece.Tris.Num());
		Desc.ReserveNewTriangles(Piece.Slot.Num());
		// Vertices and corners are made only for triangles that are kept: a corner left without a triangle (a skipped
		// sliver's) makes the engine's normal step assert (TriangleNormals.Num() > 0), PC tests 2 and 3.
		TArray<FVertexID> Vertices;
		Vertices.Init(FVertexID::Invalid, Piece.Pos.Num());
		const uint32 VertexCount = static_cast<uint32>(Piece.Pos.Num());
		for (int32 T = 0; T < Piece.Slot.Num(); ++T)
		{
			const uint32 I0 = Piece.Tris[T * 3], I1 = Piece.Tris[T * 3 + 1], I2 = Piece.Tris[T * 3 + 2];
			if (I0 >= VertexCount || I1 >= VertexCount || I2 >= VertexCount || I0 == I1 || I1 == I2 || I0 == I2)
			{
				continue;  // broken or degenerate
			}
			const FVector3f A = Piece.Pos[I0];
			const FVector3f B = Piece.Pos[I1];
			const FVector3f C3 = Piece.Pos[I2];
			if (FVector3f::CrossProduct(B - A, C3 - A).Size() < 1.0e-3f || A.Equals(B, 1.0e-4f) || B.Equals(C3, 1.0e-4f) || A.Equals(C3, 1.0e-4f))
			{
				continue;  // a sliver with no area (or two corners on one spot)
			}
			// Tangent from the UVs, made here per triangle (the engine's normal/tangent step asserted on some fracture
			// pieces, PC test 4 at 1faf1fe, so it isn't used): u direction of the triangle, kept square to each normal.
			const FVector2f UA = Piece.UVs[T * 3], UB = Piece.UVs[T * 3 + 1], UC = Piece.UVs[T * 3 + 2];
			const FVector2f D1 = UB - UA, D2 = UC - UA;
			const float Det = D1.X * D2.Y - D2.X * D1.Y;
			FVector3f TriTangent = (B - A).GetSafeNormal();
			FVector3f TriBinormal = FVector3f::CrossProduct(FVector3f::CrossProduct(B - A, C3 - A), TriTangent).GetSafeNormal();
			if (FMath::Abs(Det) > 1.0e-10f)
			{
				const float R = 1.0f / Det;
				TriTangent = ((B - A) * D2.Y - (C3 - A) * D1.Y) * R;
				TriBinormal = ((C3 - A) * D1.X - (B - A) * D2.X) * R;
			}
			FVertexInstanceID Corners[3];
			const uint32 Index[3] = {I0, I1, I2};
			for (int32 C = 0; C < 3; ++C)
			{
				FVertexID& Vertex = Vertices[Index[C]];
				if (Vertex == FVertexID::Invalid)
				{
					Vertex = Desc.CreateVertex();
					Positions[Vertex] = Piece.Pos[Index[C]];
				}
				Corners[C] = Desc.CreateVertexInstance(Vertex);
				Normals[Corners[C]] = Piece.Normals[T * 3 + C];
				{
					const FVector3f N = Piece.Normals[T * 3 + C].GetSafeNormal(1.0e-8f, FVector3f::UpVector);
					FVector3f Tan = (TriTangent - N * FVector3f::DotProduct(N, TriTangent)).GetSafeNormal();
					if (Tan.IsNearlyZero())
					{
						Tan = FVector3f::CrossProduct(N, FMath::Abs(N.Z) < 0.9f ? FVector3f::UpVector : FVector3f::ForwardVector).GetSafeNormal();
					}
					Tangents[Corners[C]] = Tan;
					Signs[Corners[C]] = FVector3f::DotProduct(FVector3f::CrossProduct(N, Tan), TriBinormal) < 0.0f ? -1.0f : 1.0f;
				}
				UVs.Set(Corners[C], 0, Piece.UVs[T * 3 + C]);
				Colors[Corners[C]] = FVector4f(FLinearColor(Piece.Colors[T * 3 + C]));
			}
			const int32 Slot = FMath::Clamp(static_cast<int32>(Piece.Slot[T]), 0, SlotCount - 1);
			Desc.CreateTriangle(Groups[Slot], MakeArrayView(Corners, 3));
		}
		// A piece left with no triangle is left out by the caller.
		return Desc.Triangles().Num() > 0;
	}

	/** Every master material the collection draws with must be allowed on geometry collections; returns those changed. */
	void BrkArtAllowOnCollections(const TArray<UMaterialInterface*>& Materials, TSet<UMaterial*>& Changed)
	{
		for (UMaterialInterface* Material : Materials)
		{
			UMaterial* Base = Material ? Material->GetMaterial() : nullptr;
			if (!Base || Base->GetPathName().StartsWith(TEXT("/Engine/")) || Base->bUsedWithGeometryCollections)
			{
				continue;
			}
			bool bNeedsRecompile = false;
			UMaterialEditingLibrary::SetMaterialUsage(Base, MATUSAGE_GeometryCollections, bNeedsRecompile);
			Changed.Add(Base);
		}
	}

	bool BrkArtBuildOne(const FString& Name, const TSharedPtr<FJsonObject>& Info, const FString& OutDir, TSet<UMaterial*>& Changed)
	{
		TArray<FBrkArtPiece> Pieces;
		if (!BrkArtReadPieces(OutDir / (Name + TEXT(".r3p")), Pieces) || Pieces.IsEmpty())
		{
			UE_LOG(LogBreakArt, Error, TEXT("%s: cannot read its pieces"), *Name);
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>& PieceInfo = Info->GetArrayField(TEXT("pieces"));
		const TArray<TSharedPtr<FJsonValue>>& PartInfo = Info->GetArrayField(TEXT("parts"));
		if (PieceInfo.Num() != Pieces.Num())
		{
			UE_LOG(LogBreakArt, Error, TEXT("%s: %d pieces but %d described"), *Name, Pieces.Num(), PieceInfo.Num());
			return false;
		}
		const bool bKit = Info->HasField(TEXT("kit")) && Info->GetBoolField(TEXT("kit"));
		// Materials: the model's own slots, then the inside materials its cracks use.
		TArray<UMaterialInterface*> Materials;
		if (bKit)
		{
			Materials.Add(LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/MI_BreakOuterDefault.MI_BreakOuterDefault"), BrkArtFolder)));
			Materials.Add(LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/MI_Inside_granite_raw.MI_Inside_granite_raw"), BrkArtFolder)));
		}
		else
		{
			const TSharedPtr<FJsonObject> Meta = BrkArtReadJson(BrkArtSaved() / TEXT("src") / (Name + TEXT(".json")));
			UStaticMesh* Mesh = Meta ? LoadObject<UStaticMesh>(nullptr, *Meta->GetStringField(TEXT("mesh"))) : nullptr;
			if (!Mesh)
			{
				UE_LOG(LogBreakArt, Error, TEXT("%s: its mesh is gone"), *Name);
				return false;
			}
			const int32 Outer = static_cast<int32>(Info->GetNumberField(TEXT("outerSlots")));
			for (int32 S = 0; S < Outer; ++S)
			{
				Materials.Add(Mesh->GetStaticMaterials().IsValidIndex(S) ? Mesh->GetStaticMaterials()[S].MaterialInterface.Get() : nullptr);
			}
			for (const TSharedPtr<FJsonValue>& Inside : Info->GetArrayField(TEXT("insides")))
			{
				const FString Id = Inside->AsString();
				UMaterialInterface* Found = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/MI_Inside_%s.MI_Inside_%s"), BrkArtFolder, *Id, *Id), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!Found)
				{
					UE_LOG(LogBreakArt, Warning, TEXT("%s: no MI_Inside_%s (run -Materials)"), *Name, *Id);
				}
				Materials.Add(Found);
			}
		}
		const FString AssetName = TEXT("GC_") + Name;
		const FString PackageName = FString(BrkArtFolder) / Name / AssetName;
		IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), false, true, true);
		UPackage* Package = CreatePackage(*PackageName);
		UGeometryCollection* Asset = NewObject<UGeometryCollection>(Package, *AssetName, RF_Public | RF_Standalone);
		TSharedPtr<FGeometryCollection, ESPMode::ThreadSafe> CollectionPtr = Asset->GetGeometryCollection();
		FGeometryCollection* Collection = CollectionPtr.Get();
		if (!Collection)
		{
			return false;
		}
		FGeometryCollectionEngineConversion::AppendMaterials(Materials, Asset, false);
		const int32 SlotCount = Materials.Num();
		for (int32 P = 0; P < Pieces.Num(); ++P)
		{
			FMeshDescription Desc;
			if (!BrkArtPieceDescription(Pieces[P], SlotCount, Desc))
			{
				// fracture.py leaves empty pieces out (drop_empty); one that still comes this far fails the model, not the step.
				UE_LOG(LogBreakArt, Error, TEXT("%s: piece %d has no triangles; run fracture.py again for it"), *Name, P);
				return false;
			}
			const FString Bone = PieceInfo[P]->AsObject()->GetStringField(TEXT("bone"));
			FGeometryCollectionEngineConversion::AppendMeshDescription(&Desc, Bone, 0, FTransform::Identity, Collection, nullptr, false, false, false);
		}
		const int32 PieceTransforms = Collection->NumElements(FGeometryCollection::TransformGroup);
		if (PieceTransforms != Pieces.Num())
		{
			UE_LOG(LogBreakArt, Error, TEXT("%s: %d pieces made %d bones"), *Name, Pieces.Num(), PieceTransforms);
			return false;
		}
		// The pieces of each part under a cluster bone named for the part (P03|wood|8c5c33), the parts under the root.
		for (int32 Part = 0; Part < PartInfo.Num(); ++Part)
		{
			const TSharedPtr<FJsonObject> Each = PartInfo[Part]->AsObject();
			TArray<int32> Members;
			for (const TSharedPtr<FJsonValue>& Index : Each->GetArrayField(TEXT("pieces")))
			{
				const int32 I = static_cast<int32>(Index->AsNumber());
				if (I >= 0 && I < PieceTransforms)
				{
					Members.Add(I);
				}
			}
			if (Members.Num() > 1)
			{
				const int32 Node = FGeometryCollectionClusteringUtility::ClusterBonesUnderNewNodeWithParent(Collection, INDEX_NONE, Members, false, false);
				const FString First = PieceInfo[Members[0]]->AsObject()->GetStringField(TEXT("bone"));
				FString Left, Right;
				// P03_C00|wood|8c5c33 -> P03|wood|8c5c33
				if (First.Split(TEXT("|"), &Left, &Right))
				{
					FGeometryCollectionClusteringUtility::RenameBone(Collection, Node, Left.Left(3) + TEXT("|") + Right, false);
				}
			}
		}
		FGeometryCollectionClusteringUtility::ClusterAllBonesUnderNewRoot(Collection, FName(TEXT("Root")), false);
		FGeometryCollectionClusteringUtility::ValidateResults(Collection);

		// Small pieces fade a few seconds after they come off (the budget of big blasts; docs/design/breakage.md).
		{
			GeometryCollection::Facades::FCollectionRemoveOnBreakFacade RemoveOnBreak(*Collection);
			RemoveOnBreak.DefineSchema();
			TArray<int32> Small;
			for (int32 P = 0; P < PieceInfo.Num(); ++P)
			{
				if (PieceInfo[P]->AsObject()->GetBoolField(TEXT("small")))
				{
					Small.Add(P);
				}
			}
			if (!Small.IsEmpty())
			{
				RemoveOnBreak.SetFromIndexArray(Small, GeometryCollection::Facades::FRemoveOnBreakData(true, FVector2f(6.0f, 10.0f), false, FVector2f(1.5f, 2.5f)));
			}
		}

		Asset->ReindexMaterialSections();
		Asset->InitializeMaterials(false);
		// The game breaks the collection itself (UWreckSubsystem: crumbling by material and by how close the blast was), so
		// nothing breaks by Chaos' own strain or on landing.
		Asset->EnableClustering = true;
		Asset->DamageThreshold = {1.0e12f, 1.0e12f, 1.0e12f, 1.0e12f};
		Asset->bUseSizeSpecificDamageThreshold = false;
		Asset->EnableNanite = false;
		Asset->bRemoveOnMaxSleep = false;
		Asset->bScaleOnRemoval = true;
		Asset->bMassAsDensity = true;
		double Density = 1000.0;
		{
			double Sum = 0.0;
			int32 Count = 0;
			const TSharedPtr<FJsonObject>* Thresholds = nullptr;
			if (Info->TryGetObjectField(TEXT("density"), Thresholds))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Thresholds)->Values)
				{
					Sum += Pair.Value->AsNumber();
					++Count;
				}
			}
			if (Count > 0)
			{
				Density = Sum / Count;
			}
		}
		Asset->Mass = static_cast<float>(Density);
		Asset->MinimumMassClamp = 0.1f;
		BrkArtAllowOnCollections(Materials, Changed);
		Asset->InvalidateCollection();
		Asset->RebuildRenderData();
		Asset->CreateSimulationData();
		Asset->MarkPackageDirty();
		if (!BrkArtSave(Asset))
		{
			UE_LOG(LogBreakArt, Error, TEXT("%s: FAILED to save"), *PackageName);
			return false;
		}
		UE_LOG(LogBreakArt, Display, TEXT("%s: %d pieces in %d parts, %d materials"), *AssetName, Pieces.Num(), PartInfo.Num(), SlotCount);
		return true;
	}
}

UBreakArtCommandlet::UBreakArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBreakArtCommandlet::Main(const FString& Params)
{
	const TSharedPtr<FJsonObject> Config = BrkArtReadJson(BrkArtRepo() / TEXT("assets/breakage.json"));
	if (!Config)
	{
		UE_LOG(LogBreakArt, Error, TEXT("Cannot read assets/breakage.json"));
		return 1;
	}
	TSet<FString> Only;
	FString OnlyText;
	if (FParse::Value(*Params, TEXT("Only="), OnlyText))
	{
		TArray<FString> Names;
		OnlyText.ParseIntoArray(Names, TEXT(","));
		Only.Append(Names);
	}
	int32 Failed = 0;
	if (FParse::Param(*Params, TEXT("Materials")))
	{
		Failed += BrkArtMakeMaterials(Config);
	}
	if (FParse::Param(*Params, TEXT("Export")))
	{
		const TSharedPtr<FJsonObject> List = BrkArtReadJson(BrkArtSaved() / TEXT("models.json"));
		if (!List)
		{
			UE_LOG(LogBreakArt, Error, TEXT("No game/Saved/Breakable/models.json: run python tools/breakage/list_models.py first"));
			return 1;
		}
		const FString SrcDir = BrkArtSaved() / TEXT("src");
		IFileManager::Get().MakeDirectory(*SrcDir, true);
		int32 Exported = 0;
		for (const TSharedPtr<FJsonValue>& Value : List->GetArrayField(TEXT("models")))
		{
			const TSharedPtr<FJsonObject> Model = Value->AsObject();
			const FString Name = Model->GetStringField(TEXT("name"));
			if (!Only.IsEmpty() && !Only.Contains(Name) && !Only.Contains(Model->GetStringField(TEXT("def"))))
			{
				continue;
			}
			Exported += BrkArtExportModel(Name, Model->GetStringField(TEXT("mesh")), SrcDir) ? 1 : 0;
		}
		UE_LOG(LogBreakArt, Display, TEXT("Exported (or found unchanged) %d models for Blender"), Exported);
	}
	if (FParse::Param(*Params, TEXT("Build")))
	{
		const FString OutDir = BrkArtSaved() / TEXT("out");
		const FString StampFile = BrkArtSaved() / TEXT("built.json");
		TSharedPtr<FJsonObject> Stamps = BrkArtReadJson(StampFile);
		if (!Stamps)
		{
			Stamps = MakeShared<FJsonObject>();
		}
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(OutDir / TEXT("*.json")), true, false);
		TSet<UMaterial*> Changed;
		int32 Built = 0;
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			if (!Only.IsEmpty() && !Only.Contains(Name))
			{
				continue;
			}
			const TSharedPtr<FJsonObject> Info = BrkArtReadJson(OutDir / File);
			if (!Info)
			{
				++Failed;
				continue;
			}
			const FString Stamp = Info->GetStringField(TEXT("srcHash")) + TEXT("/") + Info->GetStringField(TEXT("rulesHash"));
			const FString AssetFile = FPackageName::LongPackageNameToFilename(FString(BrkArtFolder) / Name / (TEXT("GC_") + Name), FPackageName::GetAssetPackageExtension());
			if (Only.IsEmpty() && Stamps->HasField(Name) && Stamps->GetStringField(Name) == Stamp && FPaths::FileExists(AssetFile))
			{
				// Up to date; still make sure its materials may draw it (another art step may have remade a master).
				const FString Existing = FString(BrkArtFolder) / Name / (TEXT("GC_") + Name) + TEXT(".GC_") + Name;
				if (const UGeometryCollection* Have = LoadObject<UGeometryCollection>(nullptr, *Existing, nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					TArray<UMaterialInterface*> Used;
					for (const TObjectPtr<UMaterialInterface>& Material : Have->Materials)
					{
						Used.Add(Material.Get());
					}
					BrkArtAllowOnCollections(Used, Changed);
				}
				continue;
			}
			UE_LOG(LogBreakArt, Display, TEXT("building %s"), *Name);
			if (BrkArtBuildOne(Name, Info, OutDir, Changed))
			{
				Stamps->SetStringField(Name, Stamp);
				++Built;
			}
			else
			{
				++Failed;
			}
		}
		// Master materials newly allowed on geometry collections are saved so a packaged game has their shaders.
		for (UMaterial* Base : Changed)
		{
			UMaterialEditingLibrary::RecompileMaterial(Base);
			BrkArtSave(Base);
		}
		BrkArtWriteJson(StampFile, Stamps.ToSharedRef());
		UE_LOG(LogBreakArt, Display, TEXT("Built %d geometry collections (%d master materials allowed on them), %d failed"), Built, Changed.Num(), Failed);
	}
	return Failed == 0 ? 0 : 1;
}
