#include "BeltArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSourceData.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCompiler.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"
#include "FieldBubbleShared.h"
#include "WornBeltShared.h"

DEFINE_LOG_CATEGORY_STATIC(LogBeltArt, Log, All);

namespace
{
	bool BeltArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogBeltArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	UTexture2D* BeltArtTexture(IAssetTools& Tools, const FString& File, bool bNormal, bool bMasks)
	{
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogBeltArt, Error, TEXT("No texture %s"), *File);
			return nullptr;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = FieldBubbleShared::Folder;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (UTexture2D* Texture = Cast<UTexture2D>(Object))
			{
				if (bNormal)
				{
					Texture->CompressionSettings = TC_Normalmap;
					Texture->SRGB = false;
					Texture->LODGroup = TEXTUREGROUP_WorldNormalMap;
					Texture->bFlipGreenChannel = true;  // painted the glTF way round
				}
				else if (bMasks)
				{
					Texture->CompressionSettings = TC_Masks;
					Texture->SRGB = false;
				}
				Texture->PostEditChange();
				return BeltArtSave(Texture) ? Texture : nullptr;
			}
		}
		UE_LOG(LogBeltArt, Error, TEXT("Texture %s did not import"), *File);
		return nullptr;
	}

	template <typename T>
	T* BeltArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	void BeltArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	UMaterialExpression* BeltArtView(UMaterial* Material, EMaterialExposedViewProperty Property, int32 Y)
	{
		auto* Node = BeltArtNode<UMaterialExpressionViewProperty>(Material, -1000, Y);
		Node->Property = Property;
		return Node;
	}

	UMaterialExpressionTextureSample* BeltArtSample(UMaterial* Material, UTexture2D* Texture, EMaterialSamplerType Type, UMaterialExpression* Uv, int32 Y)
	{
		auto* Node = BeltArtNode<UMaterialExpressionTextureSample>(Material, -500, Y);
		Node->Texture = Texture;
		Node->SamplerType = Type;
		Node->Coordinates.Connect(0, Uv);
		return Node;
	}

	UMaterialExpressionCustom* BeltArtCode(UMaterial* Material, const TCHAR* Name, ECustomMaterialOutputType Type, const FString& Code, int32 X, int32 Y)
	{
		auto* Node = BeltArtNode<UMaterialExpressionCustom>(Material, X, Y);
		Node->Description = Name;
		Node->OutputType = Type;
		Node->Code = Code;
		Node->Inputs.Reset();
		return Node;
	}

	UMaterialExpression* BeltArtVector(UMaterial* Material, const TCHAR* Name, const FLinearColor& Default, int32 Y)
	{
		auto* Node = BeltArtNode<UMaterialExpressionVectorParameter>(Material, -1000, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = Default;
		return Node;
	}

	UMaterialExpression* BeltArtScalar(UMaterial* Material, const TCHAR* Name, float Default, int32 Y)
	{
		auto* Node = BeltArtNode<UMaterialExpressionScalarParameter>(Material, -1000, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = Default;
		return Node;
	}

	UMaterial* BeltArtEmpty(IAssetTools& Tools, const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), FieldBubbleShared::Folder, Name, Name);
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material)
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(Name, FieldBubbleShared::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		}
		return Material;
	}

	bool BeltArtFinish(UMaterial* Material)
	{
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
				UE_LOG(LogBeltArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return BeltArtSave(Material) && !bErrors;
	}

	/** The belt's webbing: u along it, v across, hems and stitches on its edges. */
	bool BeltArtStrap(IAssetTools& Tools, UTexture2D* Colour, UTexture2D* Orm, UTexture2D* Normal)
	{
		UMaterial* const Material = BeltArtEmpty(Tools, WornBeltShared::StrapName);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->BlendMode = BLEND_Opaque;
		auto* Uv = BeltArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, 0);
		UMaterialExpressionTextureSample* ColourNode = BeltArtSample(Material, Colour, SAMPLERTYPE_Color, Uv, -300);
		UMaterialExpressionTextureSample* OrmNode = BeltArtSample(Material, Orm, SAMPLERTYPE_Masks, Uv, 0);
		UMaterialExpressionTextureSample* NormalNode = BeltArtSample(Material, Normal, SAMPLERTYPE_Normal, Uv, 300);
		UMaterialEditingLibrary::ConnectMaterialProperty(ColourNode, TEXT("RGB"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(OrmNode, TEXT("R"), MP_AmbientOcclusion);
		UMaterialEditingLibrary::ConnectMaterialProperty(OrmNode, TEXT("G"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(OrmNode, TEXT("B"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(NormalNode, TEXT("RGB"), MP_Normal);
		return BeltArtFinish(Material);
	}

	/** The force field: FieldBubbleShader.hlsl, added light seen from both sides. */
	UMaterial* BeltArtBubble(IAssetTools& Tools)
	{
		FString Code;
		const FString ShaderFile = FPaths::GameSourceDir() / TEXT("Rim3DEditor/FieldBubbleShader.hlsl");
		if (!FFileHelper::LoadFileToString(Code, *ShaderFile))
		{
			UE_LOG(LogBeltArt, Error, TEXT("No %s"), *ShaderFile);
			return nullptr;
		}
		UMaterial* const Material = BeltArtEmpty(Tools, FieldBubbleShared::MaterialName);
		if (!Material)
		{
			return nullptr;
		}
		Material->SetShadingModel(MSM_Unlit);
		Material->BlendMode = BLEND_Additive;
		Material->TwoSided = true;
		Material->bEnableResponsiveAA = true;
		UMaterialExpressionCustom* Glow = BeltArtCode(Material, TEXT("FieldBubble"), CMOT_Float3, Code, -300, 0);
		// The ball's own smooth normal is the way from its middle: no big world numbers to take from each other.
		auto* Way = BeltArtNode<UMaterialExpressionVertexNormalWS>(Material, -1300, 0);
		UMaterialExpressionCustom* Unit = BeltArtCode(Material, TEXT("FieldBubbleWay"), CMOT_Float3, TEXT("return normalize(N);\n"), -1000, 0);
		BeltArtInput(Unit, TEXT("N"), Way);
		UMaterialExpressionCustom* Facing = BeltArtCode(Material, TEXT("FieldBubbleFacing"), CMOT_Float1, TEXT("return abs(dot(D, normalize(V)));\n"), -700, 80);
		BeltArtInput(Facing, TEXT("D"), Unit);
		BeltArtInput(Facing, TEXT("V"), BeltArtNode<UMaterialExpressionCameraVectorWS>(Material, -1000, 80));
		UMaterialExpressionCustom* Pixel = BeltArtCode(Material, TEXT("FieldBubblePixel"), CMOT_Float1,
			TEXT("return length(P - Cam) * 0.02 * tan(0.5 * Fov.y) / max(Screen.y, 1.0);\n"), -700, 160);
		BeltArtInput(Pixel, TEXT("P"), BeltArtNode<UMaterialExpressionWorldPosition>(Material, -1000, 160));
		BeltArtInput(Pixel, TEXT("Cam"), BeltArtNode<UMaterialExpressionCameraPositionWS>(Material, -1000, 220));
		BeltArtInput(Pixel, TEXT("Fov"), BeltArtView(Material, MEVP_FieldOfView, 280));
		BeltArtInput(Pixel, TEXT("Screen"), BeltArtView(Material, MEVP_ViewSize, 340));
		BeltArtInput(Glow, TEXT("D"), Unit);
		BeltArtInput(Glow, TEXT("Facing"), Facing);
		BeltArtInput(Glow, TEXT("Px"), Pixel);
		BeltArtInput(Glow, TEXT("Radius"), BeltArtScalar(Material, FieldBubbleShared::Radius, 1.0f, 420));
		BeltArtInput(Glow, TEXT("T"), BeltArtNode<UMaterialExpressionTime>(Material, -1000, 480));
		for (int32 I = 0; I < FieldBubbleShared::Hits; ++I)
		{
			BeltArtInput(Glow, FieldBubbleShared::HitNames[I],
				BeltArtVector(Material, FieldBubbleShared::HitNames[I], FLinearColor(0.0f, 0.0f, 1.0f, FieldBubbleShared::Never), 560 + I * 160), 5);
		}
		BeltArtInput(Glow, TEXT("Life"), BeltArtVector(Material, FieldBubbleShared::Life, FLinearColor(FieldBubbleShared::Never, FieldBubbleShared::Never, 1.0f, 0.0f), 1200), 5);
		BeltArtInput(Glow, TEXT("On"), BeltArtScalar(Material, FieldBubbleShared::On, 1.0f, 1360));
		BeltArtInput(Glow, TEXT("Tint"), BeltArtVector(Material, FieldBubbleShared::Tint, FieldBubbleShared::Blue, 1420));
		BeltArtInput(Glow, TEXT("Gain"), BeltArtScalar(Material, FieldBubbleShared::Gain, 1.0f, 1580));
		BeltArtInput(Glow, TEXT("Front"), BeltArtVector(Material, FieldBubbleShared::Front, FieldBubbleShared::AllRound, 1660), 5);
		// As bright on the screen at noon as at night, as every flash of ours (BlastArt).
		auto* Unexposed = BeltArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		Unexposed->LightValueInput.Connect(0, Glow);
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		return BeltArtFinish(Material) ? Material : nullptr;
	}

	/** A ball of 1 m radius, smooth. */
	bool BeltArtBall(UMaterialInterface* Material)
	{
		UPackage* const Package = CreatePackage(*(FString(FieldBubbleShared::Folder) / FieldBubbleShared::MeshName));
		UStaticMesh* const Mesh = NewObject<UStaticMesh>(Package, FieldBubbleShared::MeshName, RF_Public | RF_Standalone);
		Mesh->InitResources();
		Mesh->SetLightingGuid();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Field"), TEXT("Field")));
		Mesh->SetNumSourceModels(1);
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(0);
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = false;
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.BuildSettings.bUseHighPrecisionTangentBasis = true;  // the shader draws by the normal
		FMeshDescription& Out = *Mesh->CreateMeshDescription(0);
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Field");
		TArray<FVertexInstanceID> Corners;
		constexpr int32 Ring = FieldBubbleShared::Sides + 1;
		for (int32 I = 0; I <= FieldBubbleShared::Rings; ++I)
		{
			const float Down = UE_PI * static_cast<float>(I) / static_cast<float>(FieldBubbleShared::Rings);
			for (int32 J = 0; J < Ring; ++J)
			{
				const float Turn = 2.0f * UE_PI * static_cast<float>(J % FieldBubbleShared::Sides) / static_cast<float>(FieldBubbleShared::Sides);
				const FVector3f Outward(FMath::Sin(Down) * FMath::Cos(Turn), FMath::Sin(Down) * FMath::Sin(Turn), FMath::Cos(Down));
				const FVertexID Vertex = Out.CreateVertex();
				Attributes.GetVertexPositions()[Vertex] = Outward * 100.0f;
				const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
				Attributes.GetVertexInstanceNormals()[Corner] = Outward;
				Attributes.GetVertexInstanceTangents()[Corner] = FVector3f(-FMath::Sin(Turn), FMath::Cos(Turn), 0.0f);
				Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
				Attributes.GetVertexInstanceColors()[Corner] = FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
				Attributes.GetVertexInstanceUVs().Set(Corner, 0, FVector2f(static_cast<float>(J) / static_cast<float>(FieldBubbleShared::Sides), static_cast<float>(I) / static_cast<float>(FieldBubbleShared::Rings)));
				Corners.Add(Corner);
			}
		}
		for (int32 I = 0; I < FieldBubbleShared::Rings; ++I)
		{
			for (int32 J = 0; J < FieldBubbleShared::Sides; ++J)
			{
				const FVertexInstanceID A = Corners[I * Ring + J];
				const FVertexInstanceID B = Corners[(I + 1) * Ring + J];
				const FVertexInstanceID C = Corners[(I + 1) * Ring + J + 1];
				const FVertexInstanceID D = Corners[I * Ring + J + 1];
				if (I + 1 < FieldBubbleShared::Rings)
				{
					Out.CreateTriangle(Group, {A, C, B});
				}
				if (I > 0)
				{
					Out.CreateTriangle(Group, {A, D, C});
				}
			}
		}
		Mesh->CommitMeshDescription(0);
		Mesh->NaniteSettings.bEnabled = false;  // see-through
		Mesh->Build(true);
		Mesh->PostEditChange();
		return BeltArtSave(Mesh);
	}
}

UBeltArtCommandlet::UBeltArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBeltArtCommandlet::Main(const FString& Params)
{
	FString Maps;
	if (!FParse::Value(*Params, TEXT("maps="), Maps))
	{
		UE_LOG(LogBeltArt, Error, TEXT("-maps=<folder of the T_ShieldBeltWeb_ pictures> is missing"));
		return 1;
	}
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UMaterial* const Bubble = BeltArtBubble(Tools);
	const bool bBall = Bubble && BeltArtBall(Bubble);
	UTexture2D* const Colour = BeltArtTexture(Tools, Maps / TEXT("T_ShieldBeltWeb_BaseColor.png"), false, false);
	UTexture2D* const Orm = BeltArtTexture(Tools, Maps / TEXT("T_ShieldBeltWeb_ORM.png"), false, true);
	UTexture2D* const Normal = BeltArtTexture(Tools, Maps / TEXT("T_ShieldBeltWeb_Normal.png"), true, false);
	return bBall && Colour && Orm && Normal && BeltArtStrap(Tools, Colour, Orm, Normal) ? 0 : 1;
}
