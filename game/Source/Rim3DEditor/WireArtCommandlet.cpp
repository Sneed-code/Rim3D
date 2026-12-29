#include "WireArtCommandlet.h"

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
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "Misc/FeedbackContext.h"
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
#include "WireShared.h"

DEFINE_LOG_CATEGORY_STATIC(LogWireArt, Log, All);

namespace
{
	/** One turn of the strands' picture: this much wire. */
	constexpr float WireArtTileM = 0.12f;

	bool WireArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GWarn;  // a refused save says why in the log
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogWireArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	UTexture2D* WireArtTexture(IAssetTools& Tools, const FString& File, bool bNormal, bool bMasks)
	{
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogWireArt, Error, TEXT("No texture %s"), *File);
			return nullptr;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = WireShared::Folder;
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
				return WireArtSave(Texture) ? Texture : nullptr;
			}
		}
		UE_LOG(LogWireArt, Error, TEXT("Texture %s did not import"), *File);
		return nullptr;
	}

	template <typename T>
	T* WireArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	void WireArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	UMaterialExpression* WireArtData(UMaterial* Material, int32 Index, float Default, int32 Y)
	{
		auto* Node = WireArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -1000, Y);
		Node->DataIndex = Index;
		Node->ConstDefaultValue = Default;
		return Node;
	}

	UMaterialExpression* WireArtWind(UMaterial* Material, UMaterialParameterCollection* Wind, const TCHAR* Name, int32 Y)
	{
		auto* Node = WireArtNode<UMaterialExpressionCollectionParameter>(Material, -1000, Y);
		Node->Collection = Wind;
		Node->ParameterName = Name;
		Node->ParameterId = Wind->GetParameterId(Name);
		return Node;
	}

	UMaterialExpression* WireArtView(UMaterial* Material, EMaterialExposedViewProperty Property, int32 Y)
	{
		auto* Node = WireArtNode<UMaterialExpressionViewProperty>(Material, -1000, Y);
		Node->Property = Property;
		return Node;
	}

	UMaterialExpressionTextureSample* WireArtSample(UMaterial* Material, UTexture2D* Texture, EMaterialSamplerType Type, UMaterialExpression* Uv, int32 Y)
	{
		auto* Node = WireArtNode<UMaterialExpressionTextureSample>(Material, -500, Y);
		Node->Texture = Texture;
		Node->SamplerType = Type;
		Node->Coordinates.Connect(0, Uv);
		return Node;
	}

	UMaterialExpressionCustom* WireArtCode(UMaterial* Material, const TCHAR* Name, ECustomMaterialOutputType Type, const FString& Code, int32 X, int32 Y)
	{
		auto* Node = WireArtNode<UMaterialExpressionCustom>(Material, X, Y);
		Node->Description = Name;
		Node->OutputType = Type;
		Node->Code = Code;
		Node->Inputs.Reset();
		return Node;
	}

	UMaterial* WireArtMaterial(IAssetTools& Tools, UTexture2D* Colour, UTexture2D* Orm, UTexture2D* Normal)
	{
		FString Bend;
		const FString ShaderFile = FPaths::GameSourceDir() / TEXT("Rim3DEditor/WireShader.hlsl");
		if (!FFileHelper::LoadFileToString(Bend, *ShaderFile))
		{
			UE_LOG(LogWireArt, Error, TEXT("No %s"), *ShaderFile);
			return nullptr;
		}
		Bend.ReplaceInline(TEXT("WIRE_RADIUS"), *FString::Printf(TEXT("%.3f"), WireShared::RadiusCm));
		UMaterialParameterCollection* Wind = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Rim3D/Generated/Foliage/MPC_Wind.MPC_Wind"));
		if (!Wind)
		{
			UE_LOG(LogWireArt, Error, TEXT("No MPC_Wind: run the art step foliage-materials first"));
			return nullptr;
		}
		UMaterial* Material = LoadObject<UMaterial>(nullptr, WireShared::MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material)
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(WireShared::MaterialName, WireShared::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			return nullptr;
		}
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		Material->SetShadingModel(MSM_DefaultLit);
		Material->BlendMode = BLEND_Opaque;
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);

		auto* Uv = WireArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, 0);
		// The strands run on at their own size however far the mesh is stretched.
		UMaterialExpressionCustom* Along = WireArtCode(Material, TEXT("PowerWireUv"), CMOT_Float2,
			FString::Printf(TEXT("return float2(UV.x * Metres / %.3f + Seed, UV.y);\n"), WireArtTileM), -750, 0);
		WireArtInput(Along, TEXT("UV"), Uv);
		WireArtInput(Along, TEXT("Metres"), WireArtData(Material, WireShared::LengthData, 1.0f, 100));
		WireArtInput(Along, TEXT("Seed"), WireArtData(Material, WireShared::SeedData, 0.0f, 180));
		UMaterialExpressionTextureSample* ColourNode = WireArtSample(Material, Colour, SAMPLERTYPE_Color, Along, -300);
		UMaterialExpressionTextureSample* OrmNode = WireArtSample(Material, Orm, SAMPLERTYPE_Masks, Along, 0);
		UMaterialExpressionTextureSample* NormalNode = WireArtSample(Material, Normal, SAMPLERTYPE_Normal, Along, 300);
		UMaterialEditingLibrary::ConnectMaterialProperty(ColourNode, TEXT("RGB"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(OrmNode, TEXT("R"), MP_AmbientOcclusion);
		UMaterialEditingLibrary::ConnectMaterialProperty(OrmNode, TEXT("G"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(OrmNode, TEXT("B"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(NormalNode, TEXT("RGB"), MP_Normal);

		auto* Across = WireArtNode<UMaterialExpressionConstant3Vector>(Material, -1200, 700);
		Across->Constant = FLinearColor(0.0f, 1.0f, 0.0f);
		auto* Side = WireArtNode<UMaterialExpressionTransform>(Material, -1000, 700);
		Side->TransformSourceType = TRANSFORMSOURCE_Local;
		Side->TransformType = TRANSFORM_World;
		Side->Input.Connect(0, Across);
		UMaterialExpressionCustom* Shape = WireArtCode(Material, TEXT("PowerWireBend"), CMOT_Float3, Bend, -400, 700);
		WireArtInput(Shape, TEXT("UV"), Uv);
		WireArtInput(Shape, TEXT("P"), WireArtNode<UMaterialExpressionWorldPosition>(Material, -1000, 760));
		WireArtInput(Shape, TEXT("O"), WireArtNode<UMaterialExpressionObjectPositionWS>(Material, -1000, 820));
		WireArtInput(Shape, TEXT("N"), WireArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, 880));
		WireArtInput(Shape, TEXT("Side"), Side);
		WireArtInput(Shape, TEXT("Cam"), WireArtNode<UMaterialExpressionCameraPositionWS>(Material, -1000, 940));
		WireArtInput(Shape, TEXT("Fov"), WireArtView(Material, MEVP_FieldOfView, 1000));
		WireArtInput(Shape, TEXT("Screen"), WireArtView(Material, MEVP_ViewSize, 1060));
		WireArtInput(Shape, TEXT("T"), WireArtNode<UMaterialExpressionTime>(Material, -1000, 1120));
		WireArtInput(Shape, TEXT("A"), WireArtWind(Material, Wind, TEXT("WindA"), 1180));
		WireArtInput(Shape, TEXT("B"), WireArtWind(Material, Wind, TEXT("WindB"), 1240));
		WireArtInput(Shape, TEXT("Sag"), WireArtData(Material, WireShared::SagData, 0.0f, 1300));
		WireArtInput(Shape, TEXT("Sway"), WireArtData(Material, WireShared::SwayData, 0.0f, 1360));
		WireArtInput(Shape, TEXT("Seed"), WireArtData(Material, WireShared::SeedData, 0.0f, 1420));
		UMaterialEditingLibrary::ConnectMaterialProperty(Shape, TEXT(""), MP_WorldPositionOffset);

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
				UE_LOG(LogWireArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return WireArtSave(Material) && !bErrors ? Material : nullptr;
	}

	/** A straight tube from x 0 to 100 cm, u along it and v once round. */
	bool WireArtMesh(UMaterialInterface* Material)
	{
		UPackage* const Package = CreatePackage(*(FString(WireShared::Folder) / WireShared::MeshName));
		// The mesh of an earlier run is still on disk: a package that isn't fully loaded can't be saved over it (PC, 2026-12-29).
		Package->FullyLoad();
		UStaticMesh* const Mesh = NewObject<UStaticMesh>(Package, WireShared::MeshName, RF_Public | RF_Standalone);
		Mesh->InitResources();
		Mesh->SetLightingGuid();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Wire"), TEXT("Wire")));
		Mesh->SetNumSourceModels(1);
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(0);
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = false;
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.BuildSettings.bRemoveDegenerates = false;
		Model.BuildSettings.bUseFullPrecisionUVs = true;
		FMeshDescription& Out = *Mesh->CreateMeshDescription(0);
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Wire");
		// The seam has its corners twice (v 0 and 1).
		TArray<FVertexInstanceID> Corners;
		for (int32 I = 0; I <= WireShared::Segments; ++I)
		{
			const float Share = static_cast<float>(I) / static_cast<float>(WireShared::Segments);
			for (int32 J = 0; J <= WireShared::Sides; ++J)
			{
				const float Turn = 2.0f * UE_PI * static_cast<float>(J) / static_cast<float>(WireShared::Sides);
				const FVector3f Outward(0.0f, FMath::Cos(Turn), FMath::Sin(Turn));
				const FVertexID Vertex = Out.CreateVertex();
				Attributes.GetVertexPositions()[Vertex] = FVector3f(Share * 100.0f, Outward.Y * WireShared::RadiusCm, Outward.Z * WireShared::RadiusCm);
				const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
				Attributes.GetVertexInstanceNormals()[Corner] = Outward;
				Attributes.GetVertexInstanceTangents()[Corner] = FVector3f::ForwardVector;
				Attributes.GetVertexInstanceBinormalSigns()[Corner] = -1.0f;  // v runs round the way N x T does not
				Attributes.GetVertexInstanceColors()[Corner] = FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
				Attributes.GetVertexInstanceUVs().Set(Corner, 0, FVector2f(Share, static_cast<float>(J) / static_cast<float>(WireShared::Sides)));
				Corners.Add(Corner);
			}
		}
		constexpr int32 Ring = WireShared::Sides + 1;
		for (int32 I = 0; I < WireShared::Segments; ++I)
		{
			for (int32 J = 0; J < WireShared::Sides; ++J)
			{
				const FVertexInstanceID A = Corners[I * Ring + J];
				const FVertexInstanceID B = Corners[(I + 1) * Ring + J];
				const FVertexInstanceID C = Corners[(I + 1) * Ring + J + 1];
				const FVertexInstanceID D = Corners[I * Ring + J + 1];
				// Unreal's front is clockwise seen from outside.
				Out.CreateTriangle(Group, {A, B, C});
				Out.CreateTriangle(Group, {A, C, D});
			}
		}
		Mesh->CommitMeshDescription(0);
		Mesh->NaniteSettings.bEnabled = false;  // the material bends it a long way
		// Room for the longest wire's sag (4 m) and for the wind to swing it out, or it is culled while in view.
		Mesh->SetPositiveBoundsExtension(FVector(0.0, 400.0, 50.0));
		Mesh->SetNegativeBoundsExtension(FVector(0.0, 400.0, 500.0));
		Mesh->Build(true);
		Mesh->CalculateExtendedBounds();
		Mesh->PostEditChange();
		return WireArtSave(Mesh);
	}
}

UWireArtCommandlet::UWireArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWireArtCommandlet::Main(const FString& Params)
{
	FString Maps;
	if (!FParse::Value(*Params, TEXT("maps="), Maps))
	{
		UE_LOG(LogWireArt, Error, TEXT("-maps=<folder of the T_PL_Wire_ pictures> is missing"));
		return 1;
	}
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UTexture2D* Colour = WireArtTexture(Tools, Maps / TEXT("T_PL_Wire_BaseColor.png"), false, false);
	UTexture2D* Orm = WireArtTexture(Tools, Maps / TEXT("T_PL_Wire_ORM.png"), false, true);
	UTexture2D* Normal = WireArtTexture(Tools, Maps / TEXT("T_PL_Wire_Normal.png"), true, false);
	if (!Colour || !Orm || !Normal)
	{
		return 1;
	}
	UMaterial* Material = WireArtMaterial(Tools, Colour, Orm, Normal);
	return Material && WireArtMesh(Material) ? 0 : 1;
}
