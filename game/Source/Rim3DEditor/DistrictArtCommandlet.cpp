#include "DistrictArtCommandlet.h"

#include "DistrictShared.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Factories/MaterialParameterCollectionFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "LampArt.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogDistrictArt, Log, All);

namespace
{
	const TCHAR* const DistrictArtFolder = TEXT("/Game/Rim3D/Generated/District");
	constexpr int32 DistrictArtLods = 4;
	constexpr int32 DistrictArtColours = 10;

	bool DistrictArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	TSharedPtr<FJsonObject> DistrictArtJson(const TCHAR* Name)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/city"), Name));
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogDistrictArt, Error, TEXT("Cannot read %s"), *File);
			return nullptr;
		}
		return Root;
	}

	// ---- models --------------------------------------------------------------------------------------------------------

	struct FDistrictArtPart
	{
		int32 Material = 0;
		TArray<FVector3f> Positions;
		TArray<FVector3f> Normals;
		TArray<FVector2f> UVs;
		TArray<FVector4f> Colours;
		TArray<uint32> Indices;
	};

	struct FDistrictArtView
	{
		int64 At = 0;
		int32 Count = 0;
		int32 Component = 0;
		int32 Width = 1;
		int32 Stride = 0;
	};

	bool DistrictArtViewOf(const FJsonObject& Root, const TArray<uint8>& File, int64 Binary, int32 Accessor, FDistrictArtView& Out)
	{
		const TSharedPtr<FJsonObject> A = Root.GetArrayField(TEXT("accessors"))[Accessor]->AsObject();
		const TSharedPtr<FJsonObject> View = Root.GetArrayField(TEXT("bufferViews"))[A->GetIntegerField(TEXT("bufferView"))]->AsObject();
		double Offset = 0.0;
		double Inner = 0.0;
		View->TryGetNumberField(TEXT("byteOffset"), Offset);
		A->TryGetNumberField(TEXT("byteOffset"), Inner);
		const FString Type = A->GetStringField(TEXT("type"));
		Out.At = Binary + static_cast<int64>(Offset) + static_cast<int64>(Inner);
		Out.Count = A->GetIntegerField(TEXT("count"));
		Out.Component = A->GetIntegerField(TEXT("componentType"));
		Out.Width = Type == TEXT("SCALAR") ? 1 : (Type == TEXT("VEC2") ? 2 : (Type == TEXT("VEC3") ? 3 : 4));
		const int32 Size = Out.Component == 5126 || Out.Component == 5125 ? 4 : (Out.Component == 5123 ? 2 : 1);
		int32 Stride = 0;
		Out.Stride = View->TryGetNumberField(TEXT("byteStride"), Stride) && Stride > 0 ? Stride : Size * Out.Width;
		return Out.At + static_cast<int64>(Out.Count) * Out.Stride <= File.Num();
	}

	/** One number of an accessor: floats as they are, whole numbers as they are (indices) or as a share of their largest (colours). */
	float DistrictArtNumber(const TArray<uint8>& File, const FDistrictArtView& View, int32 Item, int32 Axis)
	{
		const uint8* const Start = File.GetData() + View.At + static_cast<int64>(Item) * View.Stride;
		if (View.Component == 5126)
		{
			float Value = 0.0f;
			FMemory::Memcpy(&Value, Start + Axis * 4, 4);
			return Value;
		}
		if (View.Component == 5123)
		{
			uint16 Value = 0;
			FMemory::Memcpy(&Value, Start + Axis * 2, 2);
			return static_cast<float>(Value) / 65535.0f;
		}
		return static_cast<float>(Start[Axis]) / 255.0f;
	}

	uint32 DistrictArtIndex(const TArray<uint8>& File, const FDistrictArtView& View, int32 Item)
	{
		const uint8* const Start = File.GetData() + View.At + static_cast<int64>(Item) * View.Stride;
		if (View.Component == 5125)
		{
			uint32 Value = 0;
			FMemory::Memcpy(&Value, Start, 4);
			return Value;
		}
		if (View.Component == 5123)
		{
			uint16 Value = 0;
			FMemory::Memcpy(&Value, Start, 2);
			return Value;
		}
		return *Start;
	}

	bool DistrictArtLoadGlb(const FString& Path, TArray<FDistrictArtPart>& Parts, TArray<FString>& Materials)
	{
		TArray<uint8> File;
		if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 28)
		{
			return false;
		}
		uint32 JsonBytes = 0;
		FMemory::Memcpy(&JsonBytes, File.GetData() + 12, 4);
		const int64 Binary = 28 + static_cast<int64>(JsonBytes);
		if (Binary > File.Num())
		{
			return false;
		}
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(File.GetData() + 20), static_cast<int32>(JsonBytes));
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Text.Length(), Text.Get())), Root) || !Root.IsValid() ||
			!Root->HasField(TEXT("meshes")) || !Root->HasField(TEXT("materials")))
		{
			return false;
		}
		Materials.Reset();
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("materials")))
		{
			Materials.Add(Value->AsObject()->GetStringField(TEXT("name")));
		}
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("meshes"))[0]->AsObject()->GetArrayField(TEXT("primitives")))
		{
			const TSharedPtr<FJsonObject> Primitive = Value->AsObject();
			const TSharedPtr<FJsonObject> Attributes = Primitive->GetObjectField(TEXT("attributes"));
			FDistrictArtView Position;
			FDistrictArtView Normal;
			FDistrictArtView UV;
			FDistrictArtView Colour;
			FDistrictArtView Index;
			if (!DistrictArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("POSITION")), Position) ||
				!DistrictArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("NORMAL")), Normal) ||
				!DistrictArtViewOf(*Root, File, Binary, Primitive->GetIntegerField(TEXT("indices")), Index))
			{
				return false;
			}
			const bool bUV = Attributes->HasField(TEXT("TEXCOORD_0")) && DistrictArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("TEXCOORD_0")), UV);
			const bool bColour = Attributes->HasField(TEXT("COLOR_0")) && DistrictArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("COLOR_0")), Colour);
			int32 Slot = INDEX_NONE;
			if (!Primitive->TryGetNumberField(TEXT("material"), Slot) || !Materials.IsValidIndex(Slot))
			{
				UE_LOG(LogDistrictArt, Error, TEXT("A part of the model has no material name: export the kit again"));
				return false;
			}
			FDistrictArtPart& Part = Parts.AddDefaulted_GetRef();
			Part.Material = Slot;
			for (int32 I = 0; I < Position.Count; ++I)
			{
				Part.Positions.Emplace(DistrictArtNumber(File, Position, I, 0), DistrictArtNumber(File, Position, I, 1), DistrictArtNumber(File, Position, I, 2));
				Part.Normals.Emplace(DistrictArtNumber(File, Normal, I, 0), DistrictArtNumber(File, Normal, I, 1), DistrictArtNumber(File, Normal, I, 2));
				Part.UVs.Add(bUV ? FVector2f(DistrictArtNumber(File, UV, I, 0), DistrictArtNumber(File, UV, I, 1)) : FVector2f::ZeroVector);
				Part.Colours.Add(bColour ? FVector4f(DistrictArtNumber(File, Colour, I, 0), DistrictArtNumber(File, Colour, I, 1), DistrictArtNumber(File, Colour, I, 2), Colour.Width > 3 ? DistrictArtNumber(File, Colour, I, 3) : 1.0f)
										 : FVector4f(1.0f, 1.0f, 1.0f, 1.0f));
			}
			Part.Indices.Reserve(Index.Count);
			for (int32 I = 0; I < Index.Count; ++I)
			{
				Part.Indices.Add(DistrictArtIndex(File, Index, I));
			}
		}
		return !Parts.IsEmpty();
	}

	/** Out of glTF's axes (Y up) into the sim's: x, y across the ground and z up. */
	FVector3f DistrictArtAxes(const FVector3f& V)
	{
		return FVector3f(V.X, -V.Z, V.Y);
	}

	void DistrictArtFill(FMeshDescription& Out, const TArray<FDistrictArtPart>& Parts, const TArray<FString>& Materials)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		for (const FDistrictArtPart& Part : Parts)
		{
			const FPolygonGroupID Group = Out.CreatePolygonGroup();
			SlotNames[Group] = FName(*Materials[Part.Material]);
			TArray<FVertexInstanceID> Corners;
			Corners.Reserve(Part.Positions.Num());
			for (int32 I = 0; I < Part.Positions.Num(); ++I)
			{
				const FVertexID Vertex = Out.CreateVertex();
				Positions[Vertex] = DistrictArtAxes(Part.Positions[I]) * 100.0f;
				const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
				Normals[Corner] = DistrictArtAxes(Part.Normals[I]).GetSafeNormal();
				UVs.Set(Corner, 0, Part.UVs[I]);
				Colours[Corner] = Part.Colours[I];
				Corners.Add(Corner);
			}
			for (int32 I = 0; I + 2 < Part.Indices.Num(); I += 3)
			{
				// Unreal is left-handed: the same numbers there face the other way round.
				const uint32 A = Part.Indices[I];
				const uint32 B = Part.Indices[I + 2];
				const uint32 C = Part.Indices[I + 1];
				if (A != B && B != C && A != C)
				{
					Out.CreateTriangle(Group, {Corners[A], Corners[B], Corners[C]});
				}
			}
		}
	}

	// ---- master materials ----------------------------------------------------------------------------------------------

	template <typename T>
	T* DistrictArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	/** A Custom node under construction: inputs by name, one after the other. */
	/** MPC_District with its one number, made once. */
	UMaterialParameterCollection* DistrictArtCollection()
	{
		UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DistrictShared::NightPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Collection)
		{
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			Collection = Cast<UMaterialParameterCollection>(Tools.CreateAsset(DistrictShared::NightName, DistrictShared::NightFolder, UMaterialParameterCollection::StaticClass(), NewObject<UMaterialParameterCollectionFactoryNew>()));
		}
		if (!Collection)
		{
			UE_LOG(LogDistrictArt, Error, TEXT("Could not make %s"), DistrictShared::NightPath);
			return nullptr;
		}
		if (!Collection->GetParameterId(DistrictShared::NightParam).IsValid())
		{
			FCollectionScalarParameter& Parameter = Collection->ScalarParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = DistrictShared::NightParam;
			Parameter.DefaultValue = 1.0f;
			Collection->PostEditChange();
			DistrictArtSave(Collection);
		}
		return Collection;
	}

	struct FDistrictArtCode
	{
		UMaterial* Material = nullptr;
		UMaterialExpressionCustom* Node = nullptr;
		int32 Row = 0;

		FDistrictArtCode(UMaterial* InMaterial, const TCHAR* Description, const TCHAR* Code, int32 Y)
			: Material(InMaterial)
		{
			Node = DistrictArtNode<UMaterialExpressionCustom>(Material, -500, Y);
			Node->Description = Description;
			Node->OutputType = CMOT_Float3;
			Node->Code = Code;
			Node->Inputs.Reset();
			Row = Y;
		}
		void Add(const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
		{
			FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
			Input.InputName = Name;
			Input.Input.Connect(Output, From);
			Row += 70;
		}
		void Scalar(const TCHAR* Name, float Default)
		{
			auto* Param = DistrictArtNode<UMaterialExpressionScalarParameter>(Material, -1000, Row);
			Param->ParameterName = Name;
			Param->DefaultValue = Default;
			Add(Name, Param);
		}
		/** 1 after dark, 0 by day: the game turns every glow of the city with the sun through the collection DistrictShared names. */
		void Night()
		{
			auto* Param = DistrictArtNode<UMaterialExpressionCollectionParameter>(Material, -1000, Row);
			if (UMaterialParameterCollection* const Collection = DistrictArtCollection())
			{
				Param->Collection = Collection;
				Param->ParameterName = DistrictShared::NightParam;
				Param->ParameterId = Collection->GetParameterId(DistrictShared::NightParam);
			}
			Add(TEXT("Night"), Param);
		}
		void Vector(const TCHAR* Name, const FLinearColor& Default)
		{
			auto* Param = DistrictArtNode<UMaterialExpressionVectorParameter>(Material, -1000, Row);
			Param->ParameterName = Name;
			Param->DefaultValue = Default;
			Add(Name, Param);
		}
		void Data(const TCHAR* Name, int32 Index, float Default)
		{
			auto* From = DistrictArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -1000, Row);
			From->DataIndex = static_cast<uint32>(Index);
			From->ConstDefaultValue = Default;
			Add(Name, From);
		}
		void Texture(const TCHAR* Name, UTexture2D* Default, EMaterialSamplerType Sampler)
		{
			auto* Param = DistrictArtNode<UMaterialExpressionTextureObjectParameter>(Material, -1000, Row);
			Param->ParameterName = Name;
			Param->Texture = Default;
			Param->SamplerType = Sampler;
			Add(Name, Param);
		}
		void Output(const TCHAR* Name, ECustomMaterialOutputType Type)
		{
			FCustomOutput& Out = Node->AdditionalOutputs.AddDefaulted_GetRef();
			Out.OutputName = Name;
			Out.OutputType = Type;
		}
		void Finish()
		{
			// The pins, as the editor makes them when somebody adds an output by hand.
			Node->bShowOutputNameOnPin = true;
			Node->Outputs.Reset();
			Node->Outputs.Add(FExpressionOutput(TEXT("return")));
			for (const FCustomOutput& Out : Node->AdditionalOutputs)
			{
				Node->Outputs.Add(FExpressionOutput(Out.OutputName));
			}
		}
	};

	UMaterial* DistrictArtMaster(const TCHAR* Name)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, FString(DistrictArtFolder) / TEXT("Materials"), UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogDistrictArt, Error, TEXT("Could not create %s"), Name);
			return nullptr;
		}
		bool bRecompile = false;
		Material->SetMaterialUsage(bRecompile, MATUSAGE_InstancedStaticMeshes);
		Material->SetMaterialUsage(bRecompile, MATUSAGE_Nanite);
		return Material;
	}

	void DistrictArtGlow(UMaterial* Material, UMaterialExpression* From, const TCHAR* Output)
	{
		// Through the inverse of the camera's exposure, as the other glowing materials: 1 is bright white by day and by night.
		auto* Unexposed = DistrictArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, -200, 600);
		int32 Index = 0;
		const TArray<FExpressionOutput>& Outputs = From->Outputs;
		for (int32 I = 0; I < Outputs.Num(); ++I)
		{
			Index = Outputs[I].OutputName == FName(Output) ? I : Index;
		}
		Unexposed->LightValueInput.Connect(Index, From);
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
	}

	// Shared by the masters: smooth noise in space, put into a struct because a Custom node is the inside of a function.
#define DISTRICT_ART_NOISE \
	"struct FDistrictNoise {\n" \
	"  float Hash(float3 c) { c = frac(c * float3(0.1031, 0.1030, 0.0973)); c += dot(c, c.yzx + 33.33); return frac((c.x + c.y) * c.z); }\n" \
	"  float Value(float3 q) {\n" \
	"    float3 i = floor(q); float3 f = q - i; f = f * f * (3.0 - 2.0 * f);\n" \
	"    float4 a = float4(Hash(i), Hash(i + float3(1,0,0)), Hash(i + float3(0,1,0)), Hash(i + float3(1,1,0)));\n" \
	"    float4 b = float4(Hash(i + float3(0,0,1)), Hash(i + float3(1,0,1)), Hash(i + float3(0,1,1)), Hash(i + float3(1,1,1)));\n" \
	"    float4 m = lerp(a, b, f.z); float2 n = lerp(m.xz, m.yw, f.x); return lerp(n.x, n.y, f.y); }\n" \
	"  float Rough(float3 q) { return Value(q) * 0.53 + Value(q * 2.03 + 7.1) * 0.27 + Value(q * 4.1 + 3.7) * 0.13 + Value(q * 8.3) * 0.07; }\n" \
	"};\n" \
	"FDistrictNoise Noise;\n"

	/**
	 * What is bitten out of a broken piece (docs/design/city-breaking.md): its instance carries the bites after its other numbers, two threes each: the
	 * middle, and how far it reaches along each axis (the first below 0: a box, else a ragged ball), in the piece's own metres. 1 stands, 0 is gone.
	 * Only the "_BR" instances are masked; in the others nothing asks for this, so it costs nothing.
	 */
	const TCHAR* const DistrictArtBiteCode = TEXT(
		DISTRICT_ART_NOISE
		"float3 p = Own / 100.0;\n"
		"float ragged = 0.5 * (Noise.Rough(p * 3.4) - 0.5);\n"
		"float3 at[6] = {A0, A1, A2, A3, A4, A5}; float3 size[6] = {S0, S1, S2, S3, S4, S5};\n"
		"float least = 9.0;\n"
		"for (int k = 0; k < 6; k++) {\n"
		"  if (abs(size[k].x) < 0.001) { continue; }\n"
		"  float3 d = (p - at[k]) / abs(size[k]); float3 b = abs(d);\n"
		"  least = min(least, size[k].x > 0.0 ? length(d) + ragged : max(b.x, max(b.y, b.z)));\n"
		"}\n"
		"return least < 1.0 ? 0.0 : 1.0;\n");

	UMaterialExpressionCustom* DistrictArtBites(UMaterial* Material)
	{
		FDistrictArtCode Code(Material, TEXT("What is bitten out"), DistrictArtBiteCode, 1200);
		Code.Node->OutputType = CMOT_Float1;
		Code.Add(TEXT("Own"), DistrictArtNode<UMaterialExpressionLocalPosition>(Material, -1000, Code.Row));
		for (int32 I = 0; I < DistrictShared::MostBites; ++I)
		{
			for (int32 Half = 0; Half < 2; ++Half)
			{
				auto* From = DistrictArtNode<UMaterialExpressionPerInstanceCustomData3Vector>(Material, -1000, Code.Row);
				From->DataIndex = static_cast<uint32>(DistrictShared::PlainFloats + I * 6 + Half * 3);
				From->ConstDefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
				Code.Add(*FString::Printf(TEXT("%s%d"), Half == 0 ? TEXT("A") : TEXT("S"), I), From);
			}
		}
		return Code.Node;
	}

	const TCHAR* const DistrictArtSurfaceCode = TEXT(
		DISTRICT_ART_NOISE
		"float3 p = Position / 100.0;\n"
		"float3 n = normalize(Normal);\n"
		"float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);\n"
		"float3 q = p / max(Tile, 0.01);\n"
		"float2 ux = float2(q.y, -q.z); float2 uy = float2(q.x, -q.z); float2 uz = q.xy;\n"
		"float3 scan = Texture2DSample(Diff, DiffSampler, ux).rgb * w.x + Texture2DSample(Diff, DiffSampler, uy).rgb * w.y + Texture2DSample(Diff, DiffSampler, uz).rgb * w.z;\n"
		// How worn this one is (CityDistrictStory.cpp): what the years did, all of it, goes by this one number. The grain stays.
		"float years = lerp(0.12, 1.25, Wear);\n"
		"float drips = Drips * years; float rusts = Rust * years; float mosses = Moss * years; float grimes = Grime * years;\n"
		"float spall = Spall * smoothstep(0.45, 0.9, Wear);\n"
		// Whole render has no clouds in it as big as a man: the scan's own are taken out by its small picture.
		"if (Calm > 0.0) {\n"
		"  float3 cloud = Texture2DSampleLevel(Diff, DiffSampler, ux, 7.0).rgb * w.x + Texture2DSampleLevel(Diff, DiffSampler, uy, 7.0).rgb * w.y + Texture2DSampleLevel(Diff, DiffSampler, uz, 7.0).rgb * w.z;\n"
		"  scan *= lerp(float3(1, 1, 1), Texture2DSampleLevel(Diff, DiffSampler, float2(0.5, 0.5), 12.0).rgb / max(cloud, 0.02), Calm * (1.0 - 0.7 * smoothstep(0.4, 0.9, Wear)));\n"
		"}\n"
		"float rough = Texture2DSample(Rgh, RghSampler, ux).r * w.x + Texture2DSample(Rgh, RghSampler, uy).r * w.y + Texture2DSample(Rgh, RghSampler, uz).r * w.z;\n"
		"float2 nx = Texture2DSample(Nor, NorSampler, ux).rg * 2.0 - 1.0; float2 ny = Texture2DSample(Nor, NorSampler, uy).rg * 2.0 - 1.0;\n"
		"float2 nz = Texture2DSample(Nor, NorSampler, uz).rg * 2.0 - 1.0;\n"
		"float3 bent = n + (float3(0, nx.x, nx.y) * w.x + float3(ny.x, 0, ny.y) * w.y + float3(nz.x, -nz.y, 0) * w.z) * Bump;\n"
		"int pickAt = (int)fmod(round(Style), max(Colours, 1.0));\n"
		"float3 paints[10] = {Paint0.rgb, Paint1.rgb, Paint2.rgb, Paint3.rgb, Paint4.rgb, Paint5.rgb, Paint6.rgb, Paint7.rgb, Paint8.rgb, Paint9.rgb};\n"
		"float3 c = scan * Tint.rgb * Vertex.rgb;\n"
		"float kept = max(Worn, lerp(0.86, Worn, saturate(Wear * 1.4)));\n"
		"float chips = smoothstep(kept + 0.02, kept + 0.12, Noise.Rough(p * 2.2));\n"
		"c = lerp(c, lerp(paints[pickAt] * Vertex.rgb * (0.55 + 0.9 * dot(scan, 0.333)), c, chips), Painted);\n"
		// One tone for the whole house, dealt so that neighbours differ, and hardly any of it from piece to piece.
		"c *= (0.8 + 0.4 * Tone) * lerp(float3(0.985, 1.0, 1.02), float3(1.03, 1.0, 0.95), frac(Tone * 5.7)) * (0.98 + 0.04 * frac(Seed * 7.31));\n"
		// How the wall was built, which shows on a sound one too (materials.py, made): 1 render on a frame, 2 concrete poured between
		// boards, 3 cast panels, 4 bare brick between concrete posts, 5 painted blocks. It runs on along the wall, whichever way that faces,
		// and what is finer than a pixel fades into its mean.
		"if (Make > 0.5) {\n"
		"  float up1 = 1.0 - smoothstep(0.4, 0.8, abs(n.z));\n"
		"  float along = dot(p.xy, normalize(float2(-n.y, n.x) + float2(0.00001, 0))); float high = p.z - GroundZ;\n"
		"  float level = (high - 3.6) / 3.0; float below = (1.0 - frac(level)) * 3.0;\n"  // storeys of three metres over a ground floor of 3.6
		"  float fw = max(length(ddx(p)), length(ddy(p)));\n"
		"  float slip = floor(Tone * 97.0); float lift = 0.0; float line_ = 0.0; float tone = 1.0; float3 own = float3(1, 1, 1);\n"
		"  float seam_ = min(below, 3.0 - below);\n"
		"  if (Make < 1.5) {\n"
		"    tone *= 1.0 + 0.10 * (Noise.Rough(float3(along * 0.9, high * 3.4, slip)) - 0.5);\n"  // the float's sweeps
		"    float cut = abs(frac(along / 5.1 + 0.37) - 0.5) * 5.1;\n"
		"    line_ = max((1.0 - smoothstep(0.006, 0.012 + fw, cut)) * saturate(0.024 / (0.012 + fw)) * 0.6, (1.0 - smoothstep(0.008, 0.014 + fw, abs(seam_ - 0.11))) * saturate(0.03 / (0.014 + fw)) * 0.7);\n"
		"    float band = 1.0 - smoothstep(0.1, 0.11 + fw, seam_); tone *= 1.0 + 0.10 * band; lift += band * 0.012;\n"
		"  } else if (Make < 2.5) {\n"
		"    float board = high / 0.17; float size = saturate(1.6 - fw / 0.07);\n"
		"    float butt = along / 2.9 + Noise.Hash(float3(floor(board), slip, 3.0));\n"
		"    tone *= 1.0 + (0.26 * size) * (Noise.Hash(float3(floor(board), floor(butt), slip)) - 0.5);\n"
		"    tone *= 1.0 + 0.16 * (Noise.Hash(float3(floor(level * 2.0), floor(along / 5.8 + floor(level * 2.0) * 0.37), slip + 5.0)) - 0.5);\n"  // each pour a shade apart
		"    float ledge = min(frac(board), 1.0 - frac(board)) * 0.17; float end_ = min(frac(butt), 1.0 - frac(butt)) * 2.9;\n"
		"    float pour = abs(frac(level * 2.0) - 0.5); pour = (0.5 - pour) * 1.5;\n"
		"    line_ = max((1.0 - smoothstep(0.003, 0.007 + fw, min(ledge, end_))) * saturate(0.012 / (0.007 + fw)) * 0.55, (1.0 - smoothstep(0.012, 0.02 + fw, pour)) * saturate(0.04 / (0.02 + fw)) * 0.85);\n"
		"    float2 tie = (frac(float2(along / 1.45, level * 2.0 + 0.5)) - 0.5) * float2(1.45, 1.5);\n"
		"    line_ = max(line_, (1.0 - smoothstep(0.014, 0.02 + fw, length(tie))) * saturate(0.03 / (0.02 + fw)));\n"
		"    lift += frac(board * 0.5) < 0.5 ? 0.0015 : 0.0;\n"
		"  } else if (Make < 3.5) {\n"
		"    float2 cast_ = float2(along / 3.0 + 0.5 * step(0.5, frac(level * 0.5)), level); float2 e3 = min(frac(cast_), 1.0 - frac(cast_)) * 3.0;\n"
		"    float pick_ = Noise.Hash(float3(floor(cast_), slip)); tone *= 1.0 + 0.22 * (pick_ - 0.5); own = lerp(float3(1.02, 1.0, 0.96), float3(0.98, 1.0, 1.03), frac(pick_ * 7.0));\n"
		"    line_ = (1.0 - smoothstep(0.009, 0.015 + fw, min(e3.x, e3.y))) * saturate(0.03 / (0.015 + fw));\n"
		"    float2 bolt = abs(e3 - 0.22); line_ = max(line_, (1.0 - smoothstep(0.022, 0.03 + fw, length(bolt))) * saturate(0.045 / (0.03 + fw)) * 0.5);\n"
		"    lift += smoothstep(0.012, 0.04, min(e3.x, e3.y)) * 0.008;\n"
		"  } else {\n"
		"    float2 brick = Make < 4.5 ? float2(0.25, 0.077) : float2(0.41, 0.2); float size4 = saturate(1.6 - fw / (brick.y * 0.5));\n"
		"    float2 at = float2(along, high) / brick; at.x += 0.5 * step(0.5, frac(floor(at.y) * 0.5)); float2 e4 = min(frac(at), 1.0 - frac(at)) * brick;\n"
		"    float one = Noise.Hash(float3(floor(at), slip)); float bed = 1.0 - smoothstep(0.004, 0.007 + fw, min(e4.x, e4.y)); bed *= saturate(0.012 / (0.007 + fw));\n"
		"    float post = max(1.0 - smoothstep(0.16, 0.165 + fw, seam_), 1.0 - smoothstep(0.17, 0.175 + fw, (0.5 - abs(frac(along / 4.3 + 0.21) - 0.5)) * 4.3));\n"
		"    if (Make < 4.5) {\n"
		"      tone *= 1.0 + 0.75 * size4 * (one - 0.5) * (1.0 - post); own = lerp(float3(1, 1, 1), float3(1.12, 0.94, 0.86), size4 * step(0.72, one) * (1.0 - post));\n"
		"      float grey = dot(scan, 0.333); c = lerp(c, float3(0.36, 0.345, 0.31) * (0.45 + 1.8 * grey), max(post, bed * 0.75));\n"
		"      tone *= 1.0 + 0.3 * (Noise.Rough(float3(along * 0.5, high * 0.5, slip)) - 0.5);\n"  // kiln loads
		"    } else {\n"
		"      tone *= 1.0 + 0.11 * size4 * (one - 0.5) * (1.0 - post); line_ = bed * 0.45 * (1.0 - post); tone *= 1.0 - 0.13 * post;\n"
		"    }\n"
		"    lift += (1.0 - bed) * (1.0 - post) * 0.004 + post * 0.012;\n"
		"  }\n"
		// Mended places: rolled or trowelled over square, in the nearest tone somebody had.
		"  float2 spot = float2(along / 3.7, high / 2.6 + 0.3 * floor(along / 3.7)); float take = Noise.Hash(float3(floor(spot), slip + 11.0));\n"
		"  float2 in_ = abs(frac(spot) - 0.5) * float2(3.7, 2.6) + (Noise.Value(float3(along * 5.0, high * 5.0, 4.0)) - 0.5) * 0.05; float2 half_ = float2(0.5, 0.4) + float2(1.1, 0.75) * Noise.Hash(float3(floor(spot), slip + 12.0));\n"
		"  float patch_ = step(0.80, take) * (1.0 - smoothstep(0.0, 0.02 + fw, max(in_.x - half_.x, in_.y - half_.y)));\n"
		"  tone *= 1.0 + patch_ * (take > 0.9 ? 0.13 : -0.12);\n"
		// The sun bleaches what the roof does not shade; broad, faint clouds of weather.
		"  float sun = smoothstep(2.0, 16.0, high) * 0.5 + 0.5 * Noise.Rough(float3(along * 0.12, high * 0.1, slip));\n"
		"  tone *= 0.93 + 0.2 * sun; float mean_ = dot(c, float3(0.3, 0.59, 0.11)); c = lerp(c, mean_ * float3(1.03, 1.0, 0.95), 0.22 * sun);\n"
		"  tone *= 1.0 + 0.24 * (Noise.Rough(float3(along * 0.34, high * 0.2, slip + 3.0)) - 0.5);\n"
		// Water runs from each floor's edge, in some places and not in others; feet and rain dirty the lowest half metre.
		"  float runs = smoothstep(0.5, 0.68, Noise.Rough(float3(along * 5.5, high * 0.16, slip))) * smoothstep(0.47, 0.6, Noise.Value(float3(along * 0.55, floor(level), slip))) * (1.0 - smoothstep(0.15, 1.7, below));\n"
		"  float splash = 1.0 - smoothstep(0.1, 0.75, high + 0.5 * (Noise.Rough(float3(along * 1.7, high, 2.0)) - 0.5));\n"
		"  float3 made = c * own * tone; made = lerp(made, made * float3(0.42, 0.38, 0.33), runs * lerp(0.35, 0.9, saturate(Wear * 1.5))); made = lerp(made, made * float3(0.62, 0.58, 0.5), splash * lerp(0.5, 1.0, saturate(Wear * 1.5)));\n"
		"  made *= 1.0 - 0.6 * line_; c = lerp(c, made, up1);\n"
		"  float relief = (lift - line_ * 0.006) * up1 * saturate(1.5 - fw / 0.03);\n"
		"  float3 mx = ddx(p); float3 my = ddy(p); float3 vx = cross(my, n); float3 vy = cross(n, mx); float d_ = dot(mx, vx);\n"
		"  bent = normalize(abs(d_) * bent - sign(d_) * (ddx(relief) * vx + ddy(relief) * vy) + n * 1e-9);\n"
		"}\n"
		// Where the top layer is gone, the second scan shows.
		"float worn = smoothstep(0.55, 0.60, Noise.Rough(p * 0.55 * Fine)) * spall;\n"
		"float3 under = Texture2DSample(Diff2, Diff2Sampler, ux * 1.4).rgb * w.x + Texture2DSample(Diff2, Diff2Sampler, uy * 1.4).rgb * w.y + Texture2DSample(Diff2, Diff2Sampler, uz * 1.4).rgb * w.z;\n"
		"c = lerp(c, under * UnderTint.rgb * lerp(float3(1, 1, 1), Vertex.rgb, step(0.001, Wet)), worn);\n"
		// Water runs down: dark drips and, in some places, rust. Only on upright faces.
		"float upright = 1.0 - smoothstep(0.4, 0.8, abs(n.z));\n"
		"float drip = smoothstep(0.46, 0.66, Noise.Rough(p * float3(1.9, 1.9, 0.09) * Fine)) * upright;\n"
		"c = lerp(c, float3(0.075, 0.066, 0.055), drip * drips);\n"
		"float rust = smoothstep(0.55, 0.66, Noise.Rough(p * float3(1.1, 1.1, 0.08) * Fine + 31.0)) * smoothstep(0.44, 0.56, Noise.Value(p * 0.3 * Fine)) * upright;\n"
		"c = lerp(c, float3(0.34, 0.125, 0.035), rust * rusts);\n"
		"float low = 1.0 - smoothstep(0.2, 1.4, (p.z - GroundZ) * 0.6 + (Noise.Rough(p * 1.2 * Fine) - 0.5) * 2.0);\n"
		"c = lerp(c, float3(0.055, 0.062, 0.03), low * mosses * upright);\n"
		"float dirt = smoothstep(0.45, 0.75, Noise.Rough(p * 0.8 + 11.0));\n"
		"c = lerp(c, c * float3(0.42, 0.36, 0.28), dirt * grimes);\n"
		"float r = saturate(rough * RoughScale * (1.0 - 0.4 * drip * drips));\n"
		// Flagstones and what the rain left on them.
		// Worn edges: the joint wanders a finger's width and corners are knocked off; here and there a stone has cracked through.
		"float2 stone = float2(StoneX, StoneY);\n"
		"float2 wander = (float2(Noise.Value(p * 2.6), Noise.Value(p * 2.6 + 5.0)) - 0.5) * 0.068 + (float2(Noise.Value(p * 13.0), Noise.Value(p * 13.0 + 5.0)) - 0.5) * 0.034;\n"
		"float2 grid = (p.xy + wander * Slabs) / stone; grid.x += frac(floor(grid.y) * 0.5);\n"
		"float2 e = min(frac(grid), 1.0 - frac(grid)) * stone;\n"
		"float joint = (1.0 - smoothstep(0.004, 0.015, min(e.x, e.y))) * Slabs;\n"
		"float crack = (1.0 - smoothstep(0.0, 0.02, abs(Noise.Value(p * 1.15 + float3(wander, 0) * 3.0) - 0.5))) * smoothstep(0.63, 0.66, Noise.Rough(p * 0.55 + 17.0));\n"
		"joint = max(joint, crack * 0.7 * Slabs);\n"
		"c *= lerp(1.0, 0.62 + 0.68 * Noise.Hash(float3(floor(grid), 5.0)), Slabs);\n"
		"c = lerp(c, lerp(float3(0.045, 0.04, 0.034), float3(0.05, 0.062, 0.02), smoothstep(0.47, 0.6, Noise.Rough(p * 0.9))), joint * 0.85);\n"
		// An old tarpaulin: seams between its patches, cracked fold lines, crumples, a stitched hem with eyelets, mould.
		"if (Sheet > 0.5) {\n"
		"  float2 m = UV * float2(3.24, 3.2);\n"
		"  float2 bend = m + (float2(Noise.Value(float3(m * 1.7, 1.0)), Noise.Value(float3(m * 1.7, 6.0))) - 0.5) * 0.06;\n"
		"  float2 f = abs(frac(bend / 0.54) - 0.5);\n"
		"  float fold = 1.0 - smoothstep(0.0, 0.03, min(f.x, f.y));\n"
		"  float crease = 1.0 - smoothstep(0.0, 0.07, abs(Noise.Value(float3(bend * 4.6, 2.0)) - 0.5));\n"
		"  float2 cut = bend / float2(1.08, 1.4) + float2(0.31, 0.17) + Seed; float2 piece = floor(cut);\n"
		"  float2 edge = min(frac(cut), 1.0 - frac(cut)) * float2(1.08, 1.4);\n"
		"  float other = Noise.Hash(float3(piece, floor(Seed * 97.0)));\n"
		"  if (other > 0.66) { c = lerp(c, paints[(int)fmod(floor(other * 191.0), max(Colours, 1.0))] * (0.55 + 0.9 * dot(scan, 0.333)) * Vertex.rgb, 0.8); }\n"
		"  float flaked = smoothstep(0.44, 0.62, Noise.Rough(p * 5.0)) * 0.32 * years;\n"
		"  c = lerp(c, float3(0.5, 0.46, 0.4), max(fold, crease * 0.25) * flaked);\n"
		"  float seam = 1.0 - smoothstep(0.004, 0.014, min(edge.x, edge.y));\n"
		"  c = lerp(c, float3(0.04, 0.035, 0.03), seam * 0.7);\n"
		"  float stain = smoothstep(0.42, 0.72, Noise.Rough(p * 2.4));\n"
		"  c = lerp(c, c * float3(0.2, 0.15, 0.1), stain * 0.75 * saturate(years));\n"
		"  float mould = smoothstep(0.6, 0.68, Noise.Rough(p * 26.0)) * smoothstep(0.45, 0.62, Noise.Rough(p * 1.6));\n"
		"  c = lerp(c, float3(0.03, 0.032, 0.02), mould * 0.75 * saturate(years));\n"
		"  float rim = min(min(m.x, 3.24 - m.x), min(m.y, 3.2 - m.y));\n"
		"  c = lerp(c, float3(0.1, 0.085, 0.065), (1.0 - smoothstep(0.055, 0.06, rim)) * 0.45);\n"
		"  float stitch = (1.0 - smoothstep(0.002, 0.004, abs(rim - 0.05))) * step(0.4, frac((m.x + m.y) * 45.0));\n"
		"  c = lerp(c, float3(0.6, 0.55, 0.45), stitch * 0.8);\n"
		"  float ring = length(float2((frac(m.x / 0.27) - 0.5) * 0.27, m.y - 0.03));\n"
		"  c = lerp(c, float3(0.42, 0.3, 0.13), 1.0 - smoothstep(0.014, 0.016, ring));\n"
		"  c = lerp(c, 0.01, 1.0 - smoothstep(0.007, 0.009, ring));\n"
		"  r = lerp(0.22, 0.55, smoothstep(0.4, 0.65, Noise.Rough(p * 3.0)));\n"
		// Height to slope: how fast the folds and creases change across the sheet, turned back into the world by the surface itself.
		"  float height = (fold + crease * 0.5) * 0.004 + (seam - Noise.Rough(p * 7.0)) * 0.004;\n"
		"#if PIXELSHADER\n"
		"  float3 px = ddx(p); float3 py = ddy(p); float3 rx = cross(py, n); float3 ry = cross(n, px); float det = dot(px, rx);\n"
		"  bent = normalize(abs(det) * bent - sign(det) * (ddx(height) * rx + ddy(height) * ry) * 0.8 + n * 1e-9);\n"
		"#endif\n"
		"}\n"
		// The weather by the piece's own shape (detail.py, wear): under 0.65 a wall with something dripping on it from above,
		// about 0.8 an edge rubbed bare. Nothing at 1, which is also what a piece without the number has.
		"float drop = (Age - 0.1) * 6.0;\n"
		"float run = lerp(0.2, 1.0, saturate(Wear * 1.5)) * step(0.05, Age) * step(Age, 0.65) * (1.0 - smoothstep(0.1, 2.6, drop));\n"
		"if (run > 0.0) {\n"
		"  float soot = min(0.85, run * (smoothstep(0.43, 0.62, Noise.Rough(p * float3(9.0, 9.0, 0.2))) * 0.62 + smoothstep(0.4, 0.62, Noise.Rough(p * float3(2.2, 2.2, 0.3) + 13.0)) * 0.4));\n"
		"  c = lerp(c, float3(0.05, 0.043, 0.034), soot);\n"
		"  c = lerp(c, float3(0.05, 0.066, 0.022), run * run * 0.55 * smoothstep(0.52, 0.66, Noise.Rough(p * 2.4)));\n"
		"}\n"
		"float edge_ = step(0.74, Age) * step(Age, 0.86);\n"
		"if (edge_ > 0.0) {\n"
		"  float bare = lerp(1.9, 2.6, step(0.3, Metal));\n"
		"  c = lerp(c, lerp(c, float3(0.4, 0.37, 0.32), 0.35) * bare * float3(1.0, 0.95, 0.85), 0.4 * saturate(years) * smoothstep(0.53, 0.62, Noise.Rough(p * 9.0)));\n"
		"}\n"
		// Render that is coming off: a pale broken rim round each bare patch, hair cracks near it, and the step between the two.
		"if (spall > 0.0) {\n"
		"  float skin = Noise.Rough(p * 0.55 * Fine);\n"
		"  c = lerp(c, float3(0.75, 0.7, 0.6), 0.3 * smoothstep(0.53, 0.555, skin) * (1.0 - worn) * spall);\n"
		"  float hair = (1.0 - smoothstep(0.0, 0.0035, abs(Noise.Rough(p * 0.8 + 41.0) - 0.5))) * smoothstep(0.52, 0.6, Noise.Value(p * 0.35 + 5.0)) * upright;\n"
		"  c = lerp(c, float3(0.05, 0.042, 0.035), hair * 0.8 * spall);\n"
		"  float step_ = -worn * 0.012;\n"
		"  float3 sx = ddx(p); float3 sy = ddy(p); float3 ax = cross(sy, n); float3 ay = cross(n, sx); float area_ = dot(sx, ax);\n"
		"  bent = normalize(abs(area_) * bent - sign(area_) * (ddx(step_) * ax + ddy(step_) * ay) + n * 1e-9);\n"
		"}\n"
		"float flat_ = smoothstep(0.7, 0.95, n.z);\n"
		"float wet = Wet * flat_;\n"
		// Between flagstones the pools are small and many; each stone lies a degree or two off level, so a lamp's streak jumps from one to the next.
		"float hollow = lerp(Noise.Rough(p * 0.34), 0.5 * Noise.Rough(p * 0.34) + 0.5 * Noise.Rough(p * 1.5), Slabs) - dot(scan, 0.333) * 0.22;\n"
		"float puddle = smoothstep(lerp(0.58, 0.55, Slabs) - 0.16 * Wet, lerp(0.68, 0.59, Slabs) - 0.16 * Wet, hollow) * wet * (1.0 - joint);\n"
		"c *= lerp(1.0, lerp(0.45, 0.32, Slabs), wet);\n"
		"r = lerp(r * lerp(1.0, lerp(0.5, 0.38, Slabs), wet), 0.05, puddle);\n"
		"bent.xy += (float2(Noise.Hash(float3(floor(grid), 7.0)), Noise.Hash(float3(floor(grid), 8.0))) - 0.5) * 0.05 * Slabs * flat_;\n"
		"bent = lerp(bent, n + float3(Noise.Value(p * 3.2) - 0.5, Noise.Value(p * 3.2 + 9.0) - 0.5, 0) * 0.03, puddle * 0.85);\n"
		"OutRough = r;\n"
		"OutMetal = saturate(Metal * (1.0 - worn) * (1.0 - drip * drips * 0.6));\n"
		"OutNormal = normalize(bent) * Parameters.TwoSidedSign;\n" // cloth is seen from below too
		"return saturate(c);\n");

	UMaterial* DistrictArtSurface(UTexture2D* Diff, UTexture2D* Rough, UTexture2D* Normal)
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictSurface"));
		if (!Material)
		{
			return nullptr;
		}
		Material->bTangentSpaceNormal = false;
		Material->TwoSided = false;
		FDistrictArtCode Code(Material, TEXT("District surface"), DistrictArtSurfaceCode, -1500);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("Normal"), DistrictArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Diff"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Diff2"), Diff, SAMPLERTYPE_Color);
		Code.Add(TEXT("Age"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row), 4); // its alpha
		Code.Texture(TEXT("Rgh"), Rough, SAMPLERTYPE_Masks);
		Code.Texture(TEXT("Nor"), Normal, SAMPLERTYPE_Normal);
		Code.Vector(TEXT("Tint"), FLinearColor::White);
		Code.Vector(TEXT("UnderTint"), FLinearColor(0.8f, 0.72f, 0.6f));
		for (int32 I = 0; I < DistrictArtColours; ++I)
		{
			Code.Vector(*FString::Printf(TEXT("Paint%d"), I), FLinearColor::White);
		}
		Code.Scalar(TEXT("Colours"), 1.0f);
		Code.Scalar(TEXT("Worn"), 0.5f);  // how little of the paint is gone: 1 none
		Code.Scalar(TEXT("Painted"), 0.0f);
		Code.Scalar(TEXT("Tile"), 2.0f);
		Code.Scalar(TEXT("Fine"), 1.0f);
		Code.Scalar(TEXT("Bump"), 1.0f);
		Code.Scalar(TEXT("RoughScale"), 0.85f);
		Code.Scalar(TEXT("Metal"), 0.0f);
		Code.Scalar(TEXT("Spall"), 0.0f);
		Code.Scalar(TEXT("Calm"), 0.0f);
		Code.Scalar(TEXT("Make"), 0.0f);
		Code.Scalar(TEXT("Drips"), 0.0f);
		Code.Scalar(TEXT("Rust"), 0.0f);
		Code.Scalar(TEXT("Moss"), 0.0f);
		Code.Scalar(TEXT("Grime"), 0.5f);
		Code.Scalar(TEXT("Slabs"), 0.0f);
		Code.Scalar(TEXT("StoneX"), 0.72f);
		Code.Scalar(TEXT("StoneY"), 0.46f);
		Code.Scalar(TEXT("Sheet"), 0.0f);
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Scalar(TEXT("Wet"), 0.0f);
		Code.Scalar(TEXT("GroundZ"), 0.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		Code.Data(TEXT("Style"), 1, 0.0f);
		Code.Data(TEXT("Tone"), 3, 0.5f);
		Code.Data(TEXT("Wear"), 4, 0.6f);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Output(TEXT("OutMetal"), CMOT_Float1);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutMetal"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(DistrictArtBites(Material), TEXT(""), MP_OpacityMask);
		return Material;
	}

	// Paint of cars and scooters under a clear coat (materials.py, lacquer, has the same sums). Dirt has its causes: spray from the wheels low down,
	// dust on what faces up, spotted by rain, chips on rubbed edges.
	const TCHAR* const DistrictArtLacquerCode = TEXT(
		DISTRICT_ART_NOISE
		"float3 p = Position / 100.0; float3 n = normalize(Normal); float years = saturate(lerp(0.12, 1.25, Wear)) * Film;\n"
		"float fw = max(length(ddx(p)), length(ddy(p)));\n"
		"float3 paints[10] = {Paint0.rgb, Paint1.rgb, Paint2.rgb, Paint3.rgb, Paint4.rgb, Paint5.rgb, Paint6.rgb, Paint7.rgb, Paint8.rgb, Paint9.rgb};\n"
		"float3 c = paints[(int)fmod(round(Style), max(Colours, 1.0))] * Vertex.rgb * (0.9 + 0.2 * Noise.Rough(p * 0.6));\n"
		"float mist = (1.0 - smoothstep(0.1, 0.5, p.z - GroundZ + 0.35 * (Noise.Rough(p * 2.6) - 0.5))) * (0.35 + 0.65 * Noise.Rough(p * 9.0)) * years;\n"
		"float dust = smoothstep(0.45, 0.95, n.z) * (0.3 + 0.7 * smoothstep(0.35, 0.7, Noise.Rough(p * 5.0))) * years;\n"
		"float spots = smoothstep(0.62, 0.7, Noise.Value(p * 38.0)) * dust * saturate(1.5 - fw / 0.012);\n"
		"float chip = step(0.74, Age) * step(Age, 0.86) * smoothstep(0.6, 0.66, Noise.Rough(p * 17.0)) * years;\n"
		"c = lerp(c, float3(0.13, 0.115, 0.095), mist * 0.45); c = lerp(c, float3(0.3, 0.28, 0.25), dust * 0.06); c = lerp(c, float3(0.2, 0.19, 0.18), chip * 0.85);\n"
		"float peel = saturate(1.5 - fw / 0.012) * 0.012;\n"
		"OutNormal = normalize(n + (float3(Noise.Value(p * 30.0), Noise.Value(p * 30.0 + 7.0), Noise.Value(p * 30.0 + 13.0)) - 0.5) * peel);\n"
		"OutRough = saturate(0.36 + 0.3 * mist); OutMetal = 0.35 * (1.0 - mist) * (1.0 - chip);\n"
		"OutCoat = 1.0 - chip; OutCoatRough = saturate(0.04 + 0.34 * mist + 0.05 * dust + 0.12 * spots);\n"
		"return saturate(c);\n");

	UMaterial* DistrictArtLacquerMaster()
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictLacquer"));
		if (!Material)
		{
			return nullptr;
		}
		Material->bTangentSpaceNormal = false;
		Material->SetShadingModel(MSM_ClearCoat);
		FDistrictArtCode Code(Material, TEXT("District lacquer"), DistrictArtLacquerCode, -1500);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("Normal"), DistrictArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Add(TEXT("Age"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row), 4);  // its alpha
		for (int32 I = 0; I < DistrictArtColours; ++I)
		{
			Code.Vector(*FString::Printf(TEXT("Paint%d"), I), FLinearColor::White);
		}
		Code.Scalar(TEXT("Colours"), 1.0f);
		Code.Scalar(TEXT("Film"), 1.0f);
		Code.Scalar(TEXT("GroundZ"), 0.0f);
		Code.Data(TEXT("Style"), 1, 0.0f);
		Code.Data(TEXT("Wear"), 4, 0.6f);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Output(TEXT("OutMetal"), CMOT_Float1);
		Code.Output(TEXT("OutCoat"), CMOT_Float1);
		Code.Output(TEXT("OutCoatRough"), CMOT_Float1);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutMetal"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutCoat"), MP_CustomData0);  // clear coat
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutCoatRough"), MP_CustomData1);  // its roughness
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(DistrictArtBites(Material), TEXT(""), MP_OpacityMask);
		return Material;
	}

	// The roadway (materials.py, road, has the same sums). Bitumen is never one sheet: coarse chippings, older cracked stretches, squares cut out and
	// filled again, trenches of pipe layers, cracks and the black seams they were sealed with, ruts polished by wheels, oil between them, wet gutters.
	// All of it by the place in the world, so strips, crossings and the paint on them agree. Wide (instance number 1) is the strip's own width, 0 where
	// there is none. Paint above 0: the white of the markings, gone where wheels and years took it, so the same bitumen shows through.
	const TCHAR* const DistrictArtRoadCode = TEXT(
		DISTRICT_ART_NOISE
		"float3 p = Position / 100.0; float3 g = float3(p.xy, 0.5); float fw = max(length(ddx(p)), length(ddy(p)));\n"
		// Two takes of one scan, the second turned, so that its repeat is nowhere to be seen.
		"float2 a = p.xy / Tile; float2 b = float2(a.x * 0.829 - a.y * 0.559, a.x * 0.559 + a.y * 0.829) + 0.37;\n"
		"float take = smoothstep(0.44, 0.56, Noise.Rough(g * 0.31));\n"
		"float grit = dot(lerp(Texture2DSample(Diff, DiffSampler, a).rgb, Texture2DSample(Diff, DiffSampler, b).rgb, take), 0.3333);\n"
		"float rough = lerp(Texture2DSample(Rgh, RghSampler, a).r, Texture2DSample(Rgh, RghSampler, b).r, take);\n"
		"float2 bumpA = Texture2DSample(Nor, NorSampler, a).rg * 2.0 - 1.0; float2 bumpB = Texture2DSample(Nor, NorSampler, b).rg * 2.0 - 1.0;\n"
		"bumpB = float2(bumpB.x * 0.829 - bumpB.y * 0.559, bumpB.x * 0.559 + bumpB.y * 0.829); float2 slope = lerp(bumpA, bumpB, take) * 1.5;\n"
		"float grain = grit / max(Mean, 0.01);\n"
		"float3 c = float3(0.078, 0.078, 0.081) * clamp(1.0 + (grain - 1.0) * 1.9, 0.12, 3.2);\n"
		"c *= 0.78 + 0.44 * Noise.Rough(g * 0.17 + 3.0);\n"
		// Older stretches, bleached and cracked, end in a straight seam where the paver stopped.
		"float2 field = float2(p.x / 31.0, p.y / 27.0); float age = Noise.Hash(float3(floor(field), 2.0));\n"
		"float older = step(0.62, age) * smoothstep(0.36, 0.5, Noise.Rough(g * 0.12 + 9.0));\n"
		"float3 old_ = Texture2DSample(Diff2, Diff2Sampler, float2(p.y, p.x) / 3.0 + age).rgb; c = lerp(c, dot(old_, 0.3333) * float3(1.0, 0.99, 0.95) * 0.95, older * 0.85);\n"
		// Wheels: two ruts a lane, smoother and darker; drops of oil between them.
		"float across = (UV.y - 0.5) * Wide; float road = Paint > 0.5 ? 0.0 : step(5.0, Wide); float lane = (frac(abs(across) / 3.5) - 0.5) * 3.5;\n"
		"float rut = road * exp(-pow((abs(lane) - 0.8) / 0.34, 2.0)) * (0.6 + 0.8 * Noise.Rough(float3(p.xy * 0.4, 6.0)));\n"
		"float oil = road * exp(-pow(lane / 0.33, 2.0)) * smoothstep(0.42, 0.66, Noise.Rough(float3(p.xy * 1.9, 8.0)));\n"
		"c *= (1.0 - 0.24 * rut) * (1.0 - 0.55 * oil); rough = lerp(rough, 0.52, 0.5 * rut); rough = lerp(rough, 0.34, 0.6 * oil); slope *= 1.0 - 0.45 * rut;\n"
		// Squares cut out and filled: fresh ones black and fine, old ones grey; a bead of bitumen round each.
		"float lift = 0.0; float bead = 0.0; float cut = 0.0;\n"
		"for (int k = 0; k < 2; k++) {\n"
		"  float2 cell = k == 0 ? float2(9.0, 6.4) : float2(43.0, 37.0); float2 at = p.xy / cell + (k == 0 ? 0.0 : 0.43); float3 id = float3(floor(at), 21.0 + k);\n"
		"  float pick = Noise.Hash(id); if (pick > (k == 0 ? 0.26 : 0.75)) { continue; }\n"
		"  float2 size = k == 0 ? float2(0.45 + 1.9 * Noise.Hash(id + 5.0), 0.4 + 1.3 * Noise.Hash(id + 9.0)) : (pick < 0.37 ? float2(21.4, 0.42) : float2(0.42, 18.4));\n"
		"  float2 mid = k == 0 ? (float2(Noise.Hash(id + 13.0), Noise.Hash(id + 17.0)) - 0.5) * max(cell - 2.0 * size - 0.4, 0.0) : 0.0;\n"
		"  float2 in_ = abs((frac(at) - 0.5) * cell - mid) - size; float d = max(in_.x, in_.y) + 0.05 * (Noise.Rough(float3(p.xy * 3.0, 4.0)) - 0.5);\n"
		"  float mend = 1.0 - smoothstep(-0.012, 0.012 + fw, d); float fresh = Noise.Hash(id + 23.0);\n"
		"  float3 fill = dot(Texture2DSample(Diff3, Diff3Sampler, p.xy / 1.7 + pick).rgb, 0.3333) * float3(1.0, 1.0, 1.03) * lerp(2.1, 6.2, fresh);\n"
		"  c = lerp(c, fill, mend * 0.92); rough = lerp(rough, 0.86, mend * 0.6); older *= 1.0 - mend; cut = max(cut, mend);\n"
		"  lift += mend * (fresh - 0.4) * 0.012; bead = max(bead, (1.0 - smoothstep(0.018, 0.03 + fw, abs(d))) * smoothstep(0.3, 0.42, Noise.Rough(float3(p.xy * 0.8, 5.0))));\n"
		"}\n"
		// Cracks. Long ones wander; where the road is tired they close to a net of hand-sized pieces. Some were run over with hot bitumen.
		"float2 wander = float2(Noise.Rough(float3(p.xy * 1.3, 1.0)), Noise.Rough(float3(p.xy * 1.3, 2.0))) - 0.5;\n"
		"float2 q = p.xy + wander * 0.9; float2 e = float2(0.06, 0.0);\n"
		"float n0 = Noise.Value(float3(q * 0.33, 7.0)); float2 slant = float2(Noise.Value(float3((q + e.xy) * 0.33, 7.0)) - n0, Noise.Value(float3((q + e.yx) * 0.33, 7.0)) - n0) / 0.06;\n"
		"float far = abs(n0 - 0.5) / max(length(slant), 0.03); float where = smoothstep(0.44, 0.5, Noise.Rough(g * 0.19 + 5.0)) * (1.0 - cut);\n"
		"float sealed = step(0.56, Noise.Value(g * 0.05 + 2.0));\n"
		"float long_ = (1.0 - smoothstep(0.003, 0.009 + fw, far + 0.012 * (Noise.Rough(float3(p.xy * 9.0, 3.0)) - 0.35))) * saturate(0.016 / (0.009 + fw)) * where;\n"
		"bead = max(bead, (1.0 - smoothstep(0.028, 0.045 + fw, far + 0.03 * (Noise.Rough(float3(p.xy * 4.0, 3.0)) - 0.5))) * where * sealed);\n"
		"float tired = smoothstep(0.55, 0.64, Noise.Rough(g * 0.27 + 15.0) + 0.05 * rut) * (1.0 - cut); float net = 0.0; float spread = Noise.Rough(float3(p.xy * 5.0, 17.0));\n"
		"if (tired > 0.0 && fw < 0.08) {\n"
		"  float2 v = (p.xy + wander * 0.16) / 0.21; float2 vi = floor(v); float one = 9.0; float two = 9.0;\n"
		"  for (int y = -1; y <= 1; y++) { for (int x = -1; x <= 1; x++) { float2 o = float2(x, y); float2 r = o + float2(Noise.Hash(float3(vi + o, 3.0)), Noise.Hash(float3(vi + o, 4.0))) - (v - vi);\n"
		"    float l = length(r); if (l < one) { two = one; one = l; } else if (l < two) { two = l; } } }\n"
		"  net = (1.0 - smoothstep(0.1 * spread - 0.03, 0.02 + 0.12 * spread + fw * 5.0, two - one)) * smoothstep(0.3, 0.42, spread) * saturate(0.03 / (0.02 + fw)) * tired;\n"
		"}\n"
		"float crack = max(long_ * (1.0 - bead), net);\n"
		// The gutter: grit and washed-down dirt, longest wet.
		"float edge = road * (1.0 - smoothstep(0.05, 0.95, Wide * 0.5 - abs(across) + 0.6 * (Noise.Rough(float3(p.xy * 0.9, 9.0)) - 0.5)));\n"
		"c = lerp(c, float3(0.085, 0.074, 0.058) * (0.5 + 0.9 * grain), edge * 0.6);\n"
		// The paint: thermoplastic a few millimetres thick, dirty, thinnest where the chippings stand highest.
		"if (Paint > 0.5) {\n"
		"  float hold = Noise.Rough(float3(p.xy * 1.1, 12.0)) * 0.62 + Noise.Rough(float3(p.xy * 7.0, 13.0)) * 0.38 + 0.12 * (1.0 - grain);\n"
		"  float rim = min(UV.x, 1.0 - UV.y) - 0.03 * Noise.Rough(float3(p.xy * 14.0, 16.0)); float keep = smoothstep(0.0, 0.006 + fw, rim) * smoothstep(0.41, 0.47, hold - 0.05 * saturate(1.0 - rim / 0.06)) * (1.0 - crack) * (1.0 - 0.7 * smoothstep(0.62, 0.7, Noise.Rough(float3(p.xy * 0.45, 14.0))));\n"
		"  float3 white = float3(0.5, 0.49, 0.45) * (0.72 + 0.3 * Noise.Rough(float3(p.xy * 2.4, 15.0))) * lerp(0.82, 1.08, saturate(grain * 0.5));\n"
		"  c = lerp(c, white, keep); rough = lerp(rough, 0.62, keep * 0.7); lift += keep * 0.0015; bead *= 1.0 - keep; slope *= 1.0 - 0.35 * keep;\n"
		"}\n"
		"c = lerp(c, float3(0.011, 0.011, 0.012), bead * 0.92); rough = lerp(rough, 0.33, bead * 0.85); slope *= 1.0 - 0.6 * bead;\n"
		"c *= 1.0 - 0.85 * crack; rough = lerp(rough, 0.95, crack);\n"
		"lift += bead * 0.004 - crack * 0.008;\n"
		// Rain: a damp film in broad soft patches, standing water only in ruts, tired spots and along the kerb.
		"float low = Noise.Rough(g * 0.23 + 40.0) * 0.7 + Noise.Rough(g * 0.9 + 44.0) * 0.3 + 0.05 * rut + 0.10 * edge - 0.05 * (grain - 1.0) - lift * 4.0;\n"
		"float damp = smoothstep(0.62 - 0.3 * Wet, 0.74 - 0.3 * Wet, low); float pool = smoothstep(0.735 - 0.13 * Wet, 0.75 - 0.13 * Wet, low);\n"
		"c *= lerp(1.0, 0.5, damp); rough = lerp(rough, rough * 0.68, damp); c *= lerp(1.0, 0.62, pool);\n"
		"float3 n = float3(slope.x, -slope.y, 0.0) * (1.0 - 0.45 * damp) + float3(0, 0, 1);\n"
		"#if PIXELSHADER\n"
		"  float3 px = ddx(p); float3 py = ddy(p); float3 rx = cross(py, float3(0, 0, 1)); float3 ry = cross(float3(0, 0, 1), px); float det = dot(px, rx);\n"
		"  float3 step_ = (ddx(lift) * rx + ddy(lift) * ry) * sign(det) / max(abs(det), 1e-7); n -= clamp(step_, -0.9, 0.9) * saturate(1.5 - fw / 0.02);\n"
		"#endif\n"
		"float2 ripple = float2(Noise.Value(float3(p.xy * 3.2, 1.0)), Noise.Value(float3(p.xy * 3.2, 9.0))) - 0.5;\n"
		"n = lerp(normalize(n), normalize(float3(ripple * 0.02, 1.0)), pool); rough = lerp(rough, 0.05, pool);\n"
		"float up = step(0.5, Normal.z); OutNormal = up > 0.5 ? normalize(n) : normalize(Normal); OutRough = saturate(rough);\n"
		"return saturate(c);\n");

	UMaterial* DistrictArtRoadMaster(UTexture2D* Diff, UTexture2D* Rough, UTexture2D* Normal)
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictRoad"));
		if (!Material)
		{
			return nullptr;
		}
		Material->bTangentSpaceNormal = false;
		FDistrictArtCode Code(Material, TEXT("District road"), DistrictArtRoadCode, -1500);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("Normal"), DistrictArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, Code.Row));
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Diff"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Diff2"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Diff3"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Rgh"), Rough, SAMPLERTYPE_Masks);
		Code.Texture(TEXT("Nor"), Normal, SAMPLERTYPE_Normal);
		Code.Scalar(TEXT("Tile"), 2.0f);
		Code.Scalar(TEXT("Mean"), 0.05f);  // the first scan's own brightness
		Code.Scalar(TEXT("Paint"), 0.0f);
		Code.Scalar(TEXT("Wet"), 0.5f);
		Code.Data(TEXT("Wide"), 1, 0.0f);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		return Material;
	}

	// Everything that glows. Cells above 0: a tower's panes in the UVs, some of them lit. Paper says what else it is:
	// 1 paper lantern, 2 bellied lamp pane, 3 round lamp glass or bulb, 4 light panel, 5 a window with a room behind it, 6 a clock's dial.
	// The sums are those of materials.py (tower_glass, lamp_glass, light_panel, lit_window, hall_window, office_window, dial_glass). UVs come from glTF: up is 1 - y.
	const TCHAR* const DistrictArtGlowCode = TEXT(
		DISTRICT_ART_NOISE
		"float on = 1.0;\n"
		"float shade = 1.0;\n"
		"float3 p = Position / 100.0;\n"
		"float2 at = float2(UV.x, 1.0 - UV.y);\n"
		"float3 face = normalize(Normal);\n"
		"int pickAt = (int)fmod(round(Style), max(Colours, 1.0));\n"
		"float3 paints[10] = {Paint0.rgb, Paint1.rgb, Paint2.rgb, Paint3.rgb, Paint4.rgb, Paint5.rgb, Paint6.rgb, Paint7.rgb, Paint8.rgb, Paint9.rgb};\n"
		"float3 hue = lerp(Colour.rgb, paints[pickAt], Painted);\n"
		"float3 base = float3(0.6, 0.5, 0.35);\n"
		"float bright = lerp(1.0, min(Lit, 1.0), UseLit);\n"
		"float film = 0.0;\n"
		// A tower's panes: soft corners, a bar, each room brightest under its own lamp.
		"if (Cells > 0.5) {\n"
		"  float2 cell = floor(at); float2 f = frac(at) - float2(0.5, 0.275);\n"
		"  float h = Noise.Hash(float3(cell, floor(Seed * 97.0)));\n"
		"  float storey = Noise.Hash(float3(floor(cell.y * 0.5), 3.0, floor(Seed * 97.0)));\n"
		"  float2 q = max(abs(f) - float2(0.29, 0.165), 0.0);\n"
		"  float hole = 1.0 - smoothstep(-0.02, 0.02, length(q) - 0.1);\n"
		"  float2 lamp = f - float2((frac(h * 53.1) - 0.5) * 0.6, 0.14);\n"
		"  on = step(h, lerp(0.03, 0.36, storey)) * hole * (1.0 - 0.8 * step(abs(f.x), 0.02));\n"
		"  shade = min(0.32 / (0.18 + dot(lamp * lamp, float2(2.2, 3.0))), 1.6);\n"
		// By day: a room, a pair of curtains or a blind behind every pane, by chance.
		"  float kind = frac(h * 17.3); float part = frac(h * 7.9);\n"
		"  float3 dyed[6] = {float3(0.95, 0.42, 0.16), float3(0.86, 0.24, 0.1), float3(0.95, 0.66, 0.36), float3(0.5, 0.56, 0.28), float3(0.35, 0.52, 0.6), float3(0.9, 0.5, 0.4)};\n"
		"  float3 day = float3(0.95, 0.87, 0.75) * (0.05 + 0.2 * smoothstep(-0.2, 0.2, f.y));\n"
		"  if (kind > 0.25 && kind < 0.8 && abs(f.x) > 0.13 + 0.2 * part) { day = lerp(float3(0.8, 0.76, 0.68), dyed[(int)(part * 5.99)], 0.5) * (0.18 + 0.08 * sin(f.x * 90.0) * saturate(2.0 - 60.0 * fwidth(at.x))); }\n"
		"  if (kind < 0.25 && f.y > 0.22 * part - 0.12) { day = float3(0.24, 0.22, 0.19); }\n"
		"  base = lerp(float3(0.03, 0.035, 0.04), day, hole * step(0.02, abs(f.x)));\n"
		"}\n"
		// Offices behind a tower's glass (materials.py, office_window): at is metres, sideways from the panel's middle and up from its foot, a storey each 4 m.
		// Whole floors burn or parts of them, each with its own light; ceiling lamps in rows, columns every 6 m, desks with screens, partitions, a core
		// wall with doors, somebody standing about, blinds. Floors are numbered by their height in the world, so a storey agrees all round the tower,
		// and rooms by their place along the front (no pane hangs quite straight, so its direction is rounded first).
		"else if (Paper > 7.5) {\n"
		"  float3 across = cross(face, float3(0, 0, 1)); float3 look = -normalize(View); float3 d = float3(dot(look, across) + 1e-5, look.z + 1e-5, abs(dot(look, face)) + 0.03);\n"
		"  float y0 = at.y - 4.0 * floor(at.y / 4.0); float storey = floor((p.z - y0) / 4.0 + 0.63); float turn = round(atan2(face.y, face.x) * 12.7324) / 12.7324; float x0 = p.x * sin(turn) - p.y * cos(turn); float slip = x0 - at.x;\n"
		"  float house = floor(Tone * 199.0) + 0.5; float h1 = Noise.Hash(float3(storey, house, 1.0)); float h2 = Noise.Hash(float3(storey, house, 2.0)); float h3 = Noise.Hash(float3(storey, house, 3.0));\n"
		"  float deep = 5.5 + 5.0 * h2; float tz = ((d.y > 0.0 ? 3.15 : 0.0) - y0) / d.y; float tw = deep / d.z; float t = min(tz, tw);\n"
		"  float wallAt = (d.x > 0.0 ? ceil((at.x + 3.0) / 6.0) : floor((at.x + 3.0) / 6.0)) * 6.0 - 3.0; float ts = (wallAt - at.x) / d.x;\n"
		"  float field = floor((slip + 6.0 * floor((at.x + 3.0) / 6.0)) / 6.0 + 0.137); float post = field + step(0.0, d.x); bool rim = frac(post * 0.5) < 0.25;\n"
		"  bool part = ts < t && (rim || Noise.Hash(float3(post, storey, 4.0)) < 0.25); if (part) { t = ts; }\n"
		"  float3 hit = float3(at.x, y0, 0.0) + d * t; float zone = floor(field * 0.5);\n"
		"  float hz = Noise.Hash(float3(zone, storey, house)); float burn = h1 < 0.26 ? 0.75 + 0.35 * hz : (hz < 0.24 ? 0.55 + 0.5 * h3 : 0.0);\n"
		// What the room is for: 0 desks, 1 a long table under a line of light, 2 racks of machines in the dark, 3 a lounge.
		"  float hk = Noise.Hash(float3(zone, storey, house + 3.0)); int use = hk < 0.46 ? 0 : (hk < 0.64 ? 1 : (hk < 0.76 ? 2 : 3)); float led = 0.0;\n"
		"  float fine = saturate(1.6 - 6.0 * max(fwidth(at.x), fwidth(at.y))); float glow = 0.0; float skin = 0.5; float3 stain = 1.0;\n"
		"  float3 tenant[6] = {float3(0.9, 0.88, 0.84), float3(0.35, 0.5, 0.62), float3(0.72, 0.3, 0.2), float3(0.86, 0.68, 0.4), float3(0.4, 0.52, 0.42), float3(0.8, 0.8, 0.86)}; float3 own = tenant[(int)(h3 * 5.99)];\n"
		"  if (part) { skin = hit.y < 1.0 ? 0.26 : 0.4; stain = lerp(1.0, own, 0.6); if (frac(hit.z / 1.2) < 0.05) { skin = 0.2; } }\n"
		"  else if (tz < tw && d.y > 0.0) {\n"
		"    float2 cell = h2 < 0.5 ? float2(1.5, 2.4) : float2(3.0, 1.5); float2 q = frac(float2(hit.x + 0.75, hit.z + 0.3) / cell); float2 lamp = h2 < 0.5 ? float2(0.16, 0.74) : float2(0.62, 0.1);\n"
		"    float in_ = step(abs(q.x - 0.5), lamp.x * 0.5) * step(abs(q.y - 0.5), lamp.y * 0.5) * step(0.09, Noise.Hash(float3(floor(float2(hit.x + 0.75, hit.z + 0.3) / cell), storey)));\n"
		"    glow = lerp(lamp.x * lamp.y, in_, fine) * (use == 0 ? 3.4 : (use == 1 ? 1.2 : (use == 2 ? 0.25 : 0.5))); skin = 0.24 - 0.08 * fine * step(min(frac(hit.x / 0.6), frac(hit.z / 0.6)), 0.04);\n"
		"  } else if (tz < tw) {\n"
		"    float2 pool_ = cos(float2(hit.x / 1.5, hit.z / 2.4) * 6.2832) * 0.5 + 0.5; skin = (0.1 + 0.04 * step(0.5, frac((floor(hit.x / 0.6) + floor(hit.z / 0.6)) * 0.5))) * (0.5 + 1.1 * pool_.x * pool_.y);\n"
		"  }\n"
		"  else {\n"
		"    float bay = floor((hit.x + slip) / 3.0); float hb = Noise.Hash(float3(bay, storey, 7.0)); float bx = frac((hit.x + slip) / 3.0) * 3.0; skin = 0.38; stain = own;\n"
		"    if (use == 2) { skin = 0.05 + 0.05 * step(0.12, frac(hit.y / 0.3)); }\n"
		"    else if (hb < 0.3 && abs(bx - 1.5) < 0.55 && hit.y < 2.2) { skin = abs(bx - 1.5) > 0.49 ? 0.8 : 0.16; }\n"
		"    else if (hb < 0.52 && bx > 0.4 && bx < 2.6 && hit.y < 2.1) { skin = 0.12 + 0.5 * Noise.Hash(float3(floor(bx / 0.13), floor(hit.y / 0.35), hb * 50.0)); if (frac(hit.y / 0.35) < 0.1) { skin = 0.1; } }\n"
		"    else if (hb > 0.86 && abs(bx - 1.5) < 1.0 && abs(hit.y - 1.6) < 0.55) { glow = 0.9 * fine; stain = float3(0.35, 0.75, 1.0); }\n"
		"  }\n"
		// What stands in the room, nearest last: desks and screens, people, the columns behind the glass.
		"  float dim = 1.0 / (1.0 + 0.02 * hit.z * hit.z);\n"
		// Light falls from the ceiling: brightest at head height below each lamp, dark under the ceiling, along the floor and in the corners.
		"  if (part || (tw <= tz && glow == 0.0)) {\n"
		"    float run = part ? hit.z / 2.4 : (hit.x + slip) / 1.5; float corner = part ? min(hit.z, deep - hit.z) : 1.5;\n"
		"    skin *= lerp(0.45, 1.25, smoothstep(0.0, 2.1, hit.y)) * (1.0 - 0.6 * smoothstep(2.3, 3.15, hit.y)) * (0.72 + 0.4 * cos(run * 6.2832)) * lerp(0.6, 1.0, smoothstep(0.0, 0.7, corner));\n"
		"  }\n"
		"  for (int k = 1; k >= 0; k--) {\n"
		"    float w = 1.7 + 2.3 * k; if (w / d.z > t) { continue; } float2 q = float2(at.x, y0) + d.xy * w / d.z; float cell = floor((q.x + slip) / 1.7); float hd = Noise.Hash(float3(cell, storey, 9.0 + k)); float2 f = float2(frac((q.x + slip) / 1.7) * 1.7 - 0.85, q.y);\n"
		"    \n"
		"    if (use == 1) {\n"
		"      float mx_ = frac((q.x + 3.0) / 6.0) * 6.0 - 3.0; float seat = frac(q.x / 0.75) * 0.75 - 0.375;\n"
		"      if (k == 1 && abs(mx_) < 2.1 && abs(q.y - 2.28) < 0.035) { skin = 0.3; glow = 3.2; stain = float3(1.0, 0.86, 0.66); }\n"
		"      if (abs(mx_) < 2.2 && (abs(q.y - 0.73) < 0.035 || (q.y < 0.7 && abs(abs(mx_) - 1.5) < 0.08))) { skin = q.y > 0.7 ? 0.45 : 0.08; glow = 0.0; stain = float3(1.0, 0.72, 0.48); }\n"
		"      if (abs(mx_) < 2.0 && hd < 0.75 && length(float2(seat / 0.23, (q.y - 0.72) / 0.36)) < 1.0) { skin = 0.06; glow = 0.0; stain = 1.0; }\n"
		"      continue;\n"
		"    }\n"
		"    if (use == 2) {\n"
		"      float rx_ = frac((q.x + slip) / 1.5) * 1.5; if (rx_ < 1.25 && q.y < 2.15 && q.y > 0.05) {\n"
		"        float2 unit = float2(rx_ / 0.05, q.y / 0.09); float lamp2 = Noise.Hash(float3(floor(unit), cell + 31.0)); skin = 0.05 + 0.07 * step(0.2, frac(unit.y)); glow = 0.0; stain = float3(0.7, 0.85, 1.0);\n"
		"        led = lamp2 < 0.09 && rx_ > 0.1 && rx_ < 1.1 ? 1.6 * fine * step(0.35, frac(unit.x)) * step(0.45, frac(unit.y)) : 0.0; if (led > 0.0) { glow = led; stain = lamp2 < 0.055 ? float3(0.25, 1.0, 0.6) : (lamp2 < 0.08 ? float3(0.3, 0.6, 1.0) : float3(1.0, 0.45, 0.12)); }\n"
		"      }\n"
		"      continue;\n"
		"    }\n"
		"    if (use == 3) {\n"
		"      float lx = frac((q.x + slip) / 3.0) * 3.0 - 1.5; float hl = Noise.Hash(float3(floor((q.x + slip) / 3.0), storey, 41.0 + k));\n"
		"      if (hl < 0.55 && q.y < 0.82 && abs(lx) < 1.0 && (q.y < 0.44 || abs(lx) > 0.8 || q.y > 0.5)) { skin = q.y < 0.1 ? 0.03 : (q.y < 0.44 ? 0.2 : 0.3); glow = 0.0; stain = own; }\n"
		"      float leaf_ = length(float2((lx - 0.2) / 0.55, (q.y - 1.35) / 0.8)) + 0.9 * (Noise.Value(float3(q.x * 9.0, q.y * 7.0, storey)) - 0.5);\n"
		"      if (hl > 0.62 && (leaf_ < 0.85 || (abs(lx - 0.2) < 0.2 && q.y < 0.5))) { skin = q.y < 0.5 ? 0.12 : 0.1 + 0.12 * Noise.Value(float3(q.x * 14.0, q.y * 14.0, 3.0)); glow = 0.0; stain = q.y < 0.5 ? float3(1, 0.9, 0.8) : float3(0.45, 0.8, 0.35); }\n"
		"      if (hl < 0.4 && length(float2(lx + 1.2, q.y - 1.75)) < 0.17) { skin = 0.4; glow = 2.6; stain = float3(1.0, 0.7, 0.4); }\n"
		"      continue;\n"
		"    }\n"
		"    if (h2 > 0.82 || hd > 0.8) { continue; }\n"
		"    if (f.y < 0.76 && (f.y > 0.7 || abs(f.x) > 0.78 || f.y < 0.62 && abs(f.x - 0.4) < 0.24)) { skin = f.y > 0.7 ? 0.55 : 0.2; glow = 0.0; stain = 1.0; }\n"
		"    if (abs(f.x + 0.12) < 0.32 && abs(f.y - 1.06) < 0.19) { bool edge = abs(f.x + 0.12) > 0.3 || abs(f.y - 1.06) > 0.17; skin = 0.05; glow = edge || hd > 0.45 ? 0.0 : 0.7; stain = hd < 0.2 ? float3(0.5, 0.75, 1.0) : float3(0.8, 0.9, 1.0); }\n"
		"    if (hd > 0.55 && hd < 0.72 && length(float2((f.x - 0.42) / 0.25, (f.y - 0.72) / 0.42)) < 1.0) { skin = 0.07; glow = 0.0; stain = 1.0; }\n"
		"  }\n"
		"  { float w = 1.05; float2 q = float2(at.x, y0) + d.xy * w / d.z; float hp = Noise.Hash(float3(floor((q.x + slip) / 5.0), storey, 12.0)); float fx = frac((q.x + slip) / 5.0) * 5.0 - 1.0 - 3.0 * frac(hp * 37.0);\n"
		"    if (hp < 0.2 && w / d.z < t && (length(float2(fx / 0.24, (q.y - 1.12) / 0.42)) < 1.0 || length(float2(fx, q.y - 1.66)) < 0.115 || (abs(abs(fx) - 0.09) < 0.075 && q.y < 0.95 && q.y > 0.0))) { skin = 0.09 + 0.2 * step(1.5, q.y); glow = 0.0; stain = lerp(float3(1.0, 0.8, 0.65), own, step(q.y, 1.5)); }\n"
		"    float2 c = float2(at.x, y0) + d.xy * 0.75 / d.z; float col = abs(abs(frac((c.x + 3.0) / 6.0) - 0.5) - 0.5) * 6.0; if (col < 0.28 && 0.75 / d.z < t) { skin = 0.5 * sqrt(saturate(1.0 - col * col / 0.09)) + 0.08; glow = 0.0; stain = 1.0; } }\n"
		"  float hs = Noise.Hash(float3(floor((x0 + 60.0) / 1.5), storey, 14.0)); float shut = step(hs, use == 2 ? 0.0 : 0.2) * step(3.15 - 2.3 * frac(hs * 31.0), y0);\n"
		// Slats, a finger apart, let the room through; far off they fade to their mean.
		"  float slat = frac(y0 / 0.055); shut *= lerp(0.72, step(0.26, slat), fine); float shutTone = lerp(0.62, 0.3 + 0.7 * slat, fine) * (0.4 + 0.6 * y0 / 3.15);\n"
		"  float3 lampHue = use == 3 ? float3(1.0, 0.74, 0.46) : use == 2 ? float3(0.6, 0.8, 1.0) : h3 < 0.55 ? float3(0.86, 0.94, 1.0) : (h3 < 0.86 ? float3(1.0, 0.86, 0.66) : (h3 < 0.95 ? float3(1.0, 0.66, 0.36) : float3(0.55, 1.0, 0.86)));\n"
		// Coated glass: every tower its own tint, so a dark floor is blue, bronze or grey and never black paper.
		"  float3 coat = Tone < 0.3 ? float3(0.72, 0.88, 1.0) : (Tone < 0.5 ? float3(0.7, 1.0, 0.93) : (Tone < 0.72 ? float3(0.92, 0.94, 0.96) : float3(1.0, 0.82, 0.62)));\n"
		"  float3 seen = stain * (skin * dim * 0.36 + glow); seen = lerp(seen, float3(0.3, 0.27, 0.22) * shutTone, shut * 0.92);\n"
		"  hue = seen * lampHue * coat; shade = 1.0; bright = burn * step(-0.5, Lit); base = lerp(stain * skin, float3(0.4, 0.38, 0.34) * shutTone, shut) * coat * 0.34 / (1.0 + 0.16 * hit.z * hit.z * (1.0 - shut));\n"
		"  base = max(base, coat * float3(0.012, 0.014, 0.018)); film = 0.35 * smoothstep(0.5, 0.8, Noise.Rough(p * float3(1.7, 1.7, 0.25)));\n"
		"}\n"
		// Panes of a shed or a works, from the place in the world: through dust into a dim hall with posts, stacked goods and the
		// daylight of the windows on its far side. What gets finer than a pixel melts into its mean.
		"else if (Paper > 6.5) {\n"
		"  float3 across = cross(face, float3(0, 0, 1)); float3 look = -normalize(View); float into = max(abs(dot(look, face)), 0.2);\n"
		"  float2 spot = float2(dot(p, across), p.z); float2 slope = float2(dot(look, across), look.z) / into;\n"
		"  float2 back = spot + slope * 6.0; float2 mid = spot + slope * 2.0; float2 f = frac(back / float2(2.2, 3.4));\n"
		"  float fine = saturate(2.0 - 12.0 * max(fwidth(back.x), fwidth(back.y)));\n"
		"  float far = step(0.16, f.x) * step(f.x, 0.84) * step(0.3, f.y) * step(f.y, 0.85) * step(0.12, frac(f.x * 6.0)) * step(0.14, frac(f.y * 7.5));\n"
		"  float pick = frac(sin(floor(mid.x / 1.3) * 12.9898) * 43758.5);\n"
		"  float deep = 0.05 + 0.08 * f.y + 0.55 * far;\n"
		"  if (frac(mid.y / 3.4) < 0.55 * pick && frac(mid.x / 1.3) > 0.05 && frac(mid.y / 0.55) > 0.07) { deep = 0.06 + 0.2 * frac(pick * 7.7); }\n"
		"  if (frac(mid.x / 4.4) < 0.05) { deep = 0.03; }\n"
		"  film = smoothstep(0.38, 0.78, Noise.Rough(p * float3(5.0, 5.0, 0.8)));\n"
		"  base = lerp(float3(0.95, 0.93, 0.85) * lerp(0.2, deep, fine), float3(0.17, 0.16, 0.14), 0.06 + 0.26 * film);\n"
		"  on = 0.0;\n"
		"}\n"
		// The dial: lamps behind opal glass, panes that differ a little, soot towards the rim.
		"else if (Paper > 5.5) {\n"
		"  float2 c = at - 0.5; float r = length(c) * 2.0;\n"
		"  float pools = 0.5 / (1.0 + 26.0 * dot(c - float2(0, 0.02), c - float2(0, 0.02)));\n"
		"  for (int k = 0; k < 4; k++) { float2 d = c - 0.22 * float2(k % 2 ? 1.0 : -1.0, k / 2 ? 1.0 : -1.0); pools += 0.42 / (1.0 + 26.0 * dot(d, d)); }\n"
		"  float turn = floor(atan2(c.x, c.y) * 1.90986 + 0.5);\n"
		"  float pane = 0.86 + 0.2 * Noise.Hash(float3(turn, step(0.36, r) + step(0.6, r) + step(0.88, r), 4.0));\n"
		"  float soot = 1.0 - 0.5 * smoothstep(0.7, 1.02, r) - 0.4 * smoothstep(0.48, 0.75, Noise.Rough(p * 1.3));\n"
		"  shade = (0.34 + 0.62 * pools) * pane * saturate(soot) * lerp(1.0, 0.72, smoothstep(0.52, 0.72, Noise.Rough(p * float3(3.2, 3.2, 0.16))));\n"
		"  hue = lerp(float3(1.0, 0.5, 0.19), float3(1.0, 0.8, 0.5), smoothstep(0.2, 1.1, shade));\n"
		"}\n"
		// A room behind the glass, from where one looks through it: walls, floor, ceiling, a lamp and its pool of light, a cupboard,
		// a picture, then curtains or a slatted blind a hand behind the pane. at is metres: from the middle of the room, up from its floor.
		"else if (Paper > 4.5) {\n"
		// A big piece with many windows: room k has its UVs 8 k metres to the side, its own look, and one in four its own lamp.
		"  float many = floor((at.x + 4.0) / 8.0); at.x -= 8.0 * many;\n"
		"  if (many > 0.5) { Seed = frac(Seed + 0.381966 * many); bright *= step(frac(Seed * 23.3), 0.25) * (0.35 + 0.4 * frac(Seed * 57.1)); }\n"
		"  float a[6]; a[0] = frac(Seed * 9.1 + 0.13); a[1] = frac(Seed * 5.3 + 0.13); a[2] = frac(Seed * 17.7 + 0.13); a[3] = frac(Seed * 31.3 + 0.13); a[4] = frac(Seed * 47.9 + 0.13); a[5] = frac(Seed * 71.7 + 0.13);\n"
		"  float3 look = -normalize(View);\n"
		"  float3 d = float3(dot(look, cross(face, float3(0, 0, 1))) + 1e-5, look.z + 1e-5, abs(dot(look, face)) + 0.02);\n"
		"  float3 from = float3(at, 0); float3 room = float3(1.75, 2.72, 2.3 + 1.4 * a[1]);\n"
		"  float tx = ((d.x > 0.0 ? room.x : -room.x) - from.x) / d.x; float tz = ((d.y > 0.0 ? room.y : 0.0) - from.y) / d.y; float tw = room.z / d.z;\n"
		"  float3 hit = from + d * min(tx, min(tz, tw));\n"
		"  float3 lamp = float3((a[0] - 0.5) * 1.7, 2.12, 1.15 + 0.5 * a[2]);\n"
		"  float light = 0.035 + 0.85 / (0.32 + 1.5 * dot(hit - lamp, hit - lamp));\n"
		"  float wall = 0.52 + (a[3] > 0.6 ? 0.1 * sin(hit.x * 21.0) : 0.0) - 0.24 * step(hit.y, 1.0) - 0.1 * step(0.98, hit.y) * step(hit.y, 1.04);\n"
		"  float inside_ = 0.7;\n"
		"  if (tw < tx && tw < tz) {\n"
		"    inside_ = wall * lerp(0.65, 1.0, saturate((room.x - abs(hit.x)) / 0.35));\n"
		"    float off = abs(hit.x - (a[4] < 0.5 ? 1.0 : -1.0) * (0.35 + 0.45 * a[1]));\n" // a door where the cupboard leaves room, shut or open on a dark passage
		"    if (off < 0.5 && hit.y < 2.12) { inside_ = off > 0.42 || hit.y > 2.04 ? 0.92 : (a[3] > 0.33 ? 0.29 : 0.05); }\n"
		"    if (abs(hit.x - (a[4] - 0.5) * 2.0) < 0.52 && hit.y < 1.12 + a[5] * 0.83) { inside_ = 0.22 * (frac(hit.y * 3.1) < 0.06 ? 0.3 : 1.0) * (0.35 + 0.65 * abs(sin(floor(hit.x * 5.3) * 12.9 + floor(hit.y * 3.1) * 78.2 + Seed * 40.0))); }\n"
		"    if (abs(hit.x + (a[4] < 0.5 ? 1.0 : -1.0) * (0.47 + 0.7 * a[2])) < 0.27 && abs(hit.y - 1.62) < 0.2) { inside_ = abs(hit.x + (a[4] < 0.5 ? 1.0 : -1.0) * (0.47 + 0.7 * a[2])) > 0.19 || abs(hit.y - 1.62) > 0.12 ? 0.95 : 0.1; }\n"
		"  } else if (tx < tz) { inside_ = 0.85 * wall * lerp(0.65, 1.0, saturate((room.z - hit.z) / 0.35)); }\n"
		"  else if (d.y < 0.0) { inside_ = 0.2 + 0.07 * step(frac(hit.x * 9.0), 0.08); }\n"
		"  float near = length(from + d * dot(lamp - from, d) - lamp);\n"
		"  float seen = inside_ * light + 2.2 * (1.0 - smoothstep(0.085, 0.11, near)) + 0.008 / (0.02 + near * near);\n"
		"  float side = at.x + d.x * 0.12 / d.z;\n"
		"  float gap = 0.24 + (a[5] > 0.16 ? 1.05 * a[2] : 0.0) - 0.035 * sin(at.y * 3.1 + Seed * 30.0) - 0.1 * a[4] * saturate(1.0 - abs(at.y - 1.1));\n"
		"  float cloth = smoothstep(0.0, 0.03, abs(side - (a[4] - 0.5) * 0.9) - gap);\n"
		"  float folds = pow(0.5 + 0.5 * sin(side * 44.0 + 2.2 * sin(side * 7.0 + Seed * 20.0)), 1.4);\n"
		"  float through = 0.75 / (0.55 + 0.7 * (side - lamp.x) * (side - lamp.x) + 0.55 * (at.y - lamp.y) * (at.y - lamp.y)) * (0.3 + 0.55 * folds) * (0.45 + 0.5 * a[3]);\n"
		"  bool blind = a[0] > 0.76; bool down = at.y > 1.3 + 0.75 * a[4];\n"
		"  float slits = pow(saturate(1.0 - 2.0 * abs(frac(at.y * 17.0) - 0.5)), 3.0);\n"
		// Slats and folds melt into their mean before they get finer than a pixel, or they would flicker from afar.
		"  float fine = saturate(1.5 - 17.0 * 3.0 * fwidth(at.y)); slits = lerp(0.25, slits, fine);\n"
		"  shade = blind ? (down ? slits * seen * 0.85 + 0.1 * light + 0.03 : seen) : lerp(seen, through, cloth);\n"
		"  float3 warm = lerp(float3(1.0, 0.5, 0.2), float3(1.0, 0.72, 0.42), smoothstep(0.35, 0.75, a[1]));\n"
		"  warm = a[3] > 0.93 ? float3(0.8, 0.9, 0.8) : warm;\n"
		"  float3 dyes[6] = {float3(0.95, 0.42, 0.16), float3(0.86, 0.24, 0.1), float3(0.95, 0.66, 0.36), float3(0.5, 0.56, 0.28), float3(0.35, 0.52, 0.6), float3(0.9, 0.5, 0.4)};\n"
		"  float3 walls[5] = {float3(1.0, 0.92, 0.78), float3(0.86, 0.92, 0.74), float3(1.0, 0.78, 0.66), float3(0.9, 0.86, 0.84), float3(1.0, 0.9, 0.62)};\n"
		"  float curtain = blind ? 0.0 : cloth;\n"
		"  hue = lerp(warm * walls[(int)(a[5] * 4.99)], warm * lerp(1.0, dyes[(int)(a[4] * 5.99)], 0.75), curtain);\n"
		"  shade *= (0.55 + 0.6 * a[3]) * lerp(1.0, 0.62, smoothstep(0.35, 0.72, Noise.Rough(p * 5.0)));\n"
		"  bright = max(bright, 0.0);\n"
		// Unlit, which is most of them and all of them by day: the same room as plain surfaces, darker the deeper it lies, under
		// whatever light the street has, behind a film of dust and rain marks.
		"  float ground = tz < tx && tz < tw && d.y < 0.0 ? 0.3 * saturate(1.0 - hit.z / 1.7) : 0.0;\n"
		"  base = walls[(int)(a[5] * 4.99)] * (inside_ + ground) * 1.25 / (1.0 + 0.42 * hit.z * hit.z);\n"
		"  base = lerp(base, 0.62 * walls[(int)(a[5] * 4.99)], 1.0 - smoothstep(0.13, 0.15, near));\n" // the lamp's shade, seen by day
		"  base = lerp(base, lerp(float3(0.8, 0.76, 0.68), dyes[(int)(a[4] * 5.99)], 0.55) * (0.08 + 0.26 * folds), curtain);\n"
		"  if (blind && down) { base = float3(0.62, 0.58, 0.5) * (0.1 + 0.3 * (1.0 - slits)); }\n"
		"  film = smoothstep(0.42, 0.75, Noise.Rough(p * float3(7.0, 7.0, 0.8))) * (0.3 + 0.7 * saturate(1.0 - at.y / 2.4));\n"
		"  base = lerp(base, float3(0.17, 0.16, 0.14), film * 0.22);\n"
		"}\n"
		// A display: smoky dark glass with a few thin ribbons of light bending up it.
		"else if (Paper > 3.5) { float bend = UV.x + sin(at.y * 5.2 + Seed * 9.0) * 0.26; float total = 0.0;\n"
		"	float place[5] = {0.36, 0.44, 0.56, 0.5, 0.7}; float wide[5] = {0.016, 0.05, 0.014, 0.1, 0.012};\n"
		"	for (int k = 0; k < 5; k++) { total += pow(saturate(1.0 - abs(bend + at.y * 0.05 * k - place[k]) / wide[k]), 2.2) * (0.9 - 0.16 * k); }\n"
		"	shade = total + 0.03 + 0.05 * at.y; }\n"
		// Lamp glass: hot where the bulb sits, dimmer and deeper in colour towards the rim, ribs, seeds and soot in it.
		"else if (Paper > 1.5) {\n"
		"  float near; float body;\n"
		"  bright = lerp(1.0, saturate(Lit * 2.5), UseLit);\n" // a bulb is on or off; off when nobody is in
		"  if (Paper < 2.5) {\n"
		"    float far = length((at - float2(0.5, 0.46)) * float2(1.0, 0.62));\n"
		"    near = pow(saturate(1.0 - (far - 0.04) / 0.4), 2.4) + 0.8 * pow(saturate(1.0 - far / 0.13), 1.5);\n"
		"    body = near * (0.8 + 0.2 * sin(at.x * 88.0)) + 0.12 * saturate(1.0 - 1.7 * abs(at.y - 0.5));\n"
		"  } else {\n"
		"    near = pow(smoothstep(0.12, 1.0, abs(dot(face, normalize(View)))), 2.2);\n"
		"    body = near * (1.0 - (Ribs > 0.0 ? 0.5 * (0.5 + 0.5 * sin(at.x * Ribs)) : 0.0));\n"
		"  }\n"
		"  hue = lerp(Edge.rgb, Colour.rgb, saturate(near));\n"
		"  shade = (Dim + body) * lerp(0.72, 1.12, smoothstep(0.3, 0.72, Noise.Rough(p * 40.0))) * lerp(1.0, 0.55, smoothstep(0.42, 0.72, Noise.Rough(p * 9.0)));\n"
		"}\n"
		// Paper lanterns: brightest round the bulb, dark ribs.
		"else if (Paper > 0.5) { shade = lerp(1.25, 0.35, saturate(abs(UV.y - 0.48) / 0.55)) * lerp(0.45, 1.0, saturate(abs(sin(UV.y * 40.8)) / 0.35)); }\n"
		// Smashed (the breaking says so with a light below 0): most of the pane is out, a dark room behind it, and shards hold on in the frame.
		"float shine = 0.0;\n"
		"if (Lit < -0.5) {\n"
		"  on = 0.0; base = float3(0.012, 0.012, 0.014); shine = 0.8;\n"
		"  if (Cells > 0.5 || (Paper > 4.5 && Paper < 5.5) || Paper > 6.5) {\n"
		"    float2 q = float2(dot(p, cross(face, float3(0, 0, 1))), p.z) * 5.5; float first = 9.0; float second = 9.0; float which = 0.0;\n"
		"    for (int j = -1; j <= 1; j++) { for (int i = -1; i <= 1; i++) {\n"
		"      float2 c = floor(q) + float2(i, j); float2 d = c + float2(Noise.Hash(float3(c, 5.0)), Noise.Hash(float3(c, 9.0))) - q; float far = length(d);\n"
		"      if (far < first) { second = first; first = far; which = Noise.Hash(float3(c, 21.0)); } else { second = min(second, far); }\n"
		"    } }\n"
		"    if (which < 0.3) { base = second - first < 0.05 ? float3(0.5, 0.58, 0.56) : float3(0.05, 0.06, 0.06); shine = 0.08; }\n"
		"  }\n"
		"}\n"
		"OutBase = base;\n"
		"OutRough = shine > 0.0 ? shine : Paper > 4.5 && (Paper < 5.5 || Paper > 6.5) ? 0.05 + 0.3 * film : (Cells > 0.5 ? 0.12 : 0.25);\n"
		"return hue * Vertex.rgb * Strength * on * shade * max(bright, 0.0) * (Lit > 1.5 ? 1.0 : Night);\n");

	UMaterial* DistrictArtGlowMaster()
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictGlow"));
		if (!Material)
		{
			return nullptr;
		}
		FDistrictArtCode Code(Material, TEXT("District glow"), DistrictArtGlowCode, -600);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("Normal"), DistrictArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, Code.Row));
		Code.Add(TEXT("View"), DistrictArtNode<UMaterialExpressionCameraVectorWS>(Material, -1000, Code.Row));
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Vector(TEXT("Colour"), FLinearColor(1.0f, 0.6f, 0.3f));
		Code.Scalar(TEXT("Strength"), 1.0f);
		for (int32 I = 0; I < DistrictArtColours; ++I)
		{
			Code.Vector(*FString::Printf(TEXT("Paint%d"), I), FLinearColor::White);
		}
		Code.Scalar(TEXT("Colours"), 1.0f);
		Code.Scalar(TEXT("Painted"), 0.0f);
		Code.Scalar(TEXT("Paper"), 0.0f);
		Code.Vector(TEXT("Edge"), FLinearColor(1.0f, 0.4f, 0.1f));
		Code.Scalar(TEXT("Dim"), 0.1f);
		Code.Scalar(TEXT("Ribs"), 0.0f);
		Code.Data(TEXT("Style"), 1, 0.0f);
		Code.Scalar(TEXT("Cells"), 0.0f);
		Code.Scalar(TEXT("UseLit"), 0.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		Code.Data(TEXT("Lit"), 2, 1.0f);
		Code.Data(TEXT("Tone"), 3, 0.5f);
		Code.Night();
		Code.Output(TEXT("OutBase"), CMOT_Float3);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutBase"), MP_BaseColor);
		DistrictArtGlow(Material, Code.Node, TEXT("return"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(DistrictArtBites(Material), TEXT(""), MP_OpacityMask);
		return Material;
	}

	const TCHAR* const DistrictArtLeafCode = TEXT(
		DISTRICT_ART_NOISE
		"float3 p = Position / 100.0;\n"
		"float3 c = lerp(float3(0.045, 0.09, 0.022), float3(0.085, 0.11, 0.025), frac(Seed * 5.7)) * Brightness * Vertex.rgb;\n"
		"c *= 0.7 + 0.6 * Noise.Rough(p * 6.0);\n"
		"OutThrough = c * float3(1.8, 2.0, 0.9);\n"
		"return c;\n");

	UMaterial* DistrictArtLeafMaster()
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictLeaf"));
		if (!Material)
		{
			return nullptr;
		}
		Material->TwoSided = true;
		Material->SetShadingModel(MSM_TwoSidedFoliage);
		FDistrictArtCode Code(Material, TEXT("District leaf"), DistrictArtLeafCode, -600);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Scalar(TEXT("Brightness"), 1.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		Code.Output(TEXT("OutThrough"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutThrough"), MP_SubsurfaceColor);
		auto* Rough = DistrictArtNode<UMaterialExpressionScalarParameter>(Material, -400, 300);
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.42f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		return Material;
	}

	const TCHAR* const DistrictArtMistCode = TEXT(
		DISTRICT_ART_NOISE
		"float3 p = Position / 100.0; p.z -= Time * Rise;\n"
		"float a = smoothstep(0.38, 0.70, Noise.Rough(p * Scale * float3(1, 1, 0.55)));\n"
		"float side = 1.0 - pow(abs(UV.x * 2.0 - 1.0), 1.5);\n"
		"float v = 1.0 - UV.y;\n"
		"OutOpacity = a * side * smoothstep(0.0, 0.12, v) * (1.0 - smoothstep(0.35, 1.0, v)) * Amount;\n"
		"return Colour.rgb;\n");

	UMaterial* DistrictArtMistMaster()
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictMist"));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Translucent;
		Material->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
		Material->TwoSided = true;
		FDistrictArtCode Code(Material, TEXT("District mist"), DistrictArtMistCode, -600);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Vector(TEXT("Colour"), FLinearColor(0.9f, 0.9f, 0.9f));
		Code.Scalar(TEXT("Scale"), 2.6f);
		Code.Scalar(TEXT("Amount"), 0.26f);
		Code.Scalar(TEXT("Rise"), 0.35f);
		auto* Clock = DistrictArtNode<UMaterialExpressionCustom>(Material, -1000, Code.Row);
		Clock->Description = TEXT("Time");
		Clock->OutputType = CMOT_Float1;
		Clock->Code = TEXT("return View.GameTime;");
		Clock->Inputs.Reset();
		Code.Add(TEXT("Time"), Clock);
		Code.Output(TEXT("OutOpacity"), CMOT_Float1);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutOpacity"), MP_Opacity);
		return Material;
	}

	// Pieces that bring their own pictures (scanned props, the highway, shop row and street kits): laid on by the model's UVs.
	// Rows above 0: the far city's houses (wall_sheet.py). Their picture holds that many finishes under each other and Style picks one; blue in
	// the second picture is window glass, with a room behind it that is lit after dark one time in five (materials.py, picture_mat).
	const TCHAR* const DistrictArtPhotoCode = TEXT(
		"float2 at = UV + float2(0.0, Rows > 0.5 ? round(Style) / Rows : 0.0);\n"
		"float4 d = Texture2DSample(Diff, DiffSampler, at);\n"
		"float4 o = Texture2DSample(Orm, OrmSampler, at);\n"
		"float2 t = Texture2DSample(Nor, NorSampler, at).rg * 2.0 - 1.0; t.y *= NormalGreen;\n"
		"OutNormal = float3(t, sqrt(saturate(1.0 - dot(t, t))));\n"
		"OutRough = lerp(Rough, o.g, HasOrm);\n"
		"OutMetal = lerp(0.0, o.b, HasMetal);\n"
		"OutMask = d.a;\n"
		"OutGlow = Texture2DSample(Emit, EmitSampler, UV).rgb * Glow * clamp(Lit, 0.0, 1.0) * (Lit > 1.5 ? 1.0 : Night);\n"
		"if (Rows > 0.5) {\n"
		"  float3 cell = float3(floor(UV.x * 25.6), floor((Position.z / 100.0 - GroundZ - 0.6) / 3.0), floor(Seed * 97.0));\n"
		"  float room = frac(sin(dot(cell, float3(12.9898, 78.233, 37.719))) * 43758.5453);\n"
		"  float3 lamp = lerp(float3(1.0, 0.5, 0.2), float3(1.0, 0.74, 0.46), frac(room * 31.7));\n"
		"  OutGlow = lamp * step(room, 0.2) * o.b * (0.25 + 9.0 * dot(d.rgb, 0.333)) * Glow * clamp(Lit, 0.0, 1.0) * (Lit > 1.5 ? 1.0 : Night);\n"
		"  OutMetal = 0.0;\n"
		"}\n"
		"return lerp(Colour.rgb, d.rgb, HasDiff) * Vertex.rgb * (0.88 + 0.24 * frac(Seed * 7.31));\n");

	UMaterial* DistrictArtPhotoMaster(UTexture2D* Diff, UTexture2D* Rough, UTexture2D* Normal, bool bMasked)
	{
		UMaterial* Material = DistrictArtMaster(bMasked ? TEXT("M_DistrictPhotoCut") : TEXT("M_DistrictPhoto"));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = bMasked ? BLEND_Masked : BLEND_Opaque;
		Material->TwoSided = bMasked;
		FDistrictArtCode Code(Material, TEXT("District photo"), DistrictArtPhotoCode, -900);
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Diff"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Orm"), Rough, SAMPLERTYPE_Masks);
		Code.Texture(TEXT("Nor"), Normal, SAMPLERTYPE_Normal);
		Code.Texture(TEXT("Emit"), Diff, SAMPLERTYPE_Color);
		Code.Vector(TEXT("Colour"), FLinearColor(0.5f, 0.5f, 0.5f));
		Code.Scalar(TEXT("HasDiff"), 1.0f);
		Code.Scalar(TEXT("HasOrm"), 1.0f);
		Code.Scalar(TEXT("HasMetal"), 0.0f);
		Code.Scalar(TEXT("Rough"), 0.7f);
		Code.Scalar(TEXT("NormalGreen"), -1.0f);  // the pictures have green up, Unreal wants it down
		Code.Scalar(TEXT("Rows"), 0.0f);
		Code.Scalar(TEXT("GroundZ"), 0.0f);
		Code.Add(TEXT("Position"), DistrictArtNode<UMaterialExpressionWorldPosition>(Material, -1000, Code.Row));
		Code.Data(TEXT("Style"), 1, 0.0f);
		Code.Night();
		Code.Scalar(TEXT("Glow"), 0.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		Code.Data(TEXT("Lit"), 2, 1.0f);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Output(TEXT("OutMetal"), CMOT_Float1);
		Code.Output(TEXT("OutMask"), CMOT_Float1);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Output(TEXT("OutGlow"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutMetal"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		if (bMasked)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutMask"), MP_OpacityMask);
		}
		else
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(DistrictArtBites(Material), TEXT(""), MP_OpacityMask);
		}
		DistrictArtGlow(Material, Code.Node, TEXT("OutGlow"));
		return Material;
	}

	// A lamp screen with a live picture on it (ArenaShowSubsystem.cpp): one pixel of the live picture is one lamp of the screen. Its age is
	// worked out here: modules of 32 x 20 lamps that have yellowed differently, dead rows, stuck lamps, dirt on the pane. LiveOn 0 shows the
	// sheet's own fixed picture. A screen also shines by day (Day: how much brighter it is driven then).
	const TCHAR* const DistrictArtScreenCode = TEXT(
		DISTRICT_ART_NOISE
		"float4 d = Texture2DSample(Diff, DiffSampler, UV);\n"
		"float4 o = Texture2DSample(Orm, OrmSampler, UV);\n"
		"float2 t = Texture2DSample(Nor, NorSampler, UV).rg * 2.0 - 1.0; t.y *= NormalGreen;\n"
		"OutNormal = float3(t, sqrt(saturate(1.0 - dot(t, t))));\n"
		"OutRough = o.g;\n"
		"float3 still = Texture2DSample(Emit, EmitSampler, UV).rgb;\n"
		"float3 live = pow(saturate(Texture2DSample(Live, LiveSampler, UV).rgb), 2.2);\n"
		"float2 lamp = UV * 512.0;\n"
		"float fine = saturate(1.6 - 2.2 * max(fwidth(lamp.x), fwidth(lamp.y)));\n"
		"float2 in_ = abs(frac(lamp) - 0.5);\n"
		"float dot_ = 1.55 * (1.0 - smoothstep(0.26, 0.48, max(in_.x, in_.y) * 0.6 + length(in_) * 0.4));\n"
		"float2 module = floor(lamp / float2(32.0, 20.0));\n"
		"float2 edge = frac(lamp / float2(32.0, 20.0)) * float2(32.0, 20.0);\n"
		"float a = Noise.Hash(float3(module, 3.0)); float b = Noise.Hash(float3(module, 11.0)); float c = Noise.Hash(float3(module, 23.0));\n"
		"float3 tone = lerp(0.8, 1.06, a) * float3(1.0, lerp(0.93, 1.02, b), lerp(0.86, 1.04, c));\n"
		"if (b < 0.035 && abs(edge.y - 1.0 - 18.0 * c) < 1.0) { tone *= 0.0; }\n"
		"if (a > 0.985) { tone *= float3(0.35, 1.0, 1.0); }\n"
		"tone *= lerp(1.0, 0.45, fine * step(min(edge.x, edge.y), 0.16));\n"
		"float stuck = Noise.Hash(float3(floor(lamp), 5.0));\n"
		"live = stuck > 0.9988 ? float3(0.0, 0.0, 0.0) : stuck < 0.0004 ? float3(1.0, 0.1, 0.05) : live;\n"
		"float dirt = saturate(1.7 * Noise.Value(float3(UV * float2(46.0, 5.0), 1.0)) + 0.8 * Noise.Value(float3(UV * 21.0, 7.0)) - 1.25);\n"
		"live *= tone * lerp(1.0, dot_, fine) * (1.0 - 0.45 * dirt);\n"
		"OutGlow = lerp(still, live, LiveOn) * Glow * clamp(Lit, 0.0, 1.0) * lerp(Lit > 1.5 ? 1.0 : Day, 1.0, Night);\n"
		"return d.rgb * Vertex.rgb;\n");

	UMaterial* DistrictArtScreenMaster(UTexture2D* Diff, UTexture2D* Rough, UTexture2D* Normal)
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictScreen"));
		if (!Material)
		{
			return nullptr;
		}
		FDistrictArtCode Code(Material, TEXT("District screen"), DistrictArtScreenCode, -900);
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), DistrictArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Diff"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Orm"), Rough, SAMPLERTYPE_Masks);
		Code.Texture(TEXT("Nor"), Normal, SAMPLERTYPE_Normal);
		Code.Texture(TEXT("Emit"), Diff, SAMPLERTYPE_Color);
		Code.Texture(TEXT("Live"), Rough, SAMPLERTYPE_Masks);  // as the numbers in it are: the code above turns them into light
		Code.Scalar(TEXT("LiveOn"), 0.0f);
		Code.Scalar(TEXT("NormalGreen"), -1.0f);
		Code.Night();
		Code.Scalar(TEXT("Day"), 4.0f);
		Code.Scalar(TEXT("Glow"), 0.0f);
		Code.Data(TEXT("Lit"), 2, 1.0f);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Output(TEXT("OutGlow"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		DistrictArtGlow(Material, Code.Node, TEXT("OutGlow"));
		return Material;
	}

	// The tower centre's screens (docs/design/city-layers.md): each goes through the eight adverts of its sheet by its own order and clock, and every
	// advert moves in its own way: rain, spotlights, steam, bubbles, a gleam along the metal. All of it is worked out here from the picture, so a
	// screen costs no film and no live picture. Too far off to see it, it only shows the picture. Bend shifts what is looked up, Light works on what
	// was found; A is the picture's number, eight more on the standing sheet. The Concord's own notices (from Calm on) only get a slow gleam.
	// tools/citygen/district/advert_view.py shows this very code without Unreal.
	const TCHAR* const DistrictArtAdvertCode = TEXT(
		DISTRICT_ART_NOISE
		"struct FDistrictAdvert {\n"
		"  float2 Bend(float A, float2 At, float S, float2 N) {\n"
		"    float right = smoothstep(0.42, 0.6, At.x);\n"
		"    if (A == 0.0) { return At + (N - 0.5) * float2(0.012, 0.02) * right * smoothstep(0.55, 0.8, At.y); }\n"
		"    if (A == 2.0) { return At + float2(0.0, 0.004 * sin(S * 1.3)) * right * step(At.y, 0.62); }\n"
		"    if (A == 9.0) { return At + (N - 0.5) * 0.02 * smoothstep(0.55, 0.68, At.x) * smoothstep(0.55, 0.3, At.y) * smoothstep(0.1, 0.2, At.y); }\n"
		"    if (A == 11.0) { return At + (N - 0.5) * float2(0.05, 0.03) * smoothstep(0.34, 0.44, At.y) * smoothstep(0.6, 0.52, At.y) * smoothstep(0.04, 0.2, abs(At.x - 0.53)); }\n"
		"    if (A == 12.0) { return At + float2(0.012 * (step(0.93, frac(S * 0.47)) * (N.x - 0.5) * 4.0), 0.0); }\n"
		"    return At;\n"
		"  }\n"
		"  float3 Light(float A, float3 C, float2 At, float S, float2 N, float R) {\n"
		"    float bright = max(C.r, max(C.g, C.b));\n"
		"    float right = smoothstep(0.42, 0.56, At.x);\n"
		"    float sweep = frac(S * 0.16) * 2.4 - 0.7;\n"
		"    float gleam = exp(-pow((At.x + At.y * 0.35 - sweep) * 9.0, 2.0));\n"
		"    if (A == 0.0) { return C * (1.0 + 1.8 * gleam * right * smoothstep(0.05, 0.35, bright)); }\n"
		"    if (A == 1.0) {\n"
		"      float2 d = (At - float2(0.65, 0.4)) * float2(1.8, 1.0); float turn = atan2(d.y, d.x) - S * 0.9;\n"
		"      float ray = pow(0.5 + 0.5 * cos(turn * 3.0), 10.0) * smoothstep(0.42, 0.34, length(d)) * smoothstep(0.76, 0.7, At.x);\n"
		"      return C * (0.9 + 2.2 * ray * smoothstep(0.03, 0.3, bright)); }\n"
		"    if (A == 2.0) { return C * (1.0 + 1.5 * gleam * right * step(At.y, 0.62) + 2.5 * pow(N.x, 6.0) * step(0.55, At.y) * right * step(C.r, C.b)); }\n"
		"    if (A == 3.0 || A == 4.0) {\n"
		"      float rain = step(0.985, frac(sin(floor(At.x * 260.0 + At.y * 30.0) * 12.99) * 437.58 + At.y * 1.3 - S * 1.7)) * right;\n"
		"      float strike = A == 3.0 ? step(0.8, frac(S * 0.31)) * step(0.4, frac(S * 9.0)) * smoothstep(0.75, 0.1, At.y) * right : 0.0;\n"
		"      float beacon = A == 4.0 ? smoothstep(0.06, 0.3, C.r - C.g * 1.6) * smoothstep(0.45, 0.25, At.y) * right * (0.5 + 0.5 * sin(S * 3.6)) : 0.0;\n"
		"      return C * (1.0 + 2.4 * strike + 2.6 * beacon) + float3(0.05, 0.06, 0.09) * rain; }\n"
		"    if (A == 5.0) {\n"
		"      float beam = 0.0;\n"
		"      for (int i = 0; i < 3; ++i) {\n"
		"        float2 d = At - float2(0.47 + 0.09 * float(i), 0.2); float lean = 0.55 * sin(S * (0.9 + 0.23 * float(i)) + 2.1 * float(i));\n"
		"        beam += smoothstep(0.05, 0.0, abs(d.x - lean * d.y) - 0.05 * d.y) * smoothstep(0.0, 0.05, d.y) * smoothstep(0.45, 0.1, d.y); }\n"
		"      float flash = step(0.9985, R) * right * step(0.15, At.y) * step(At.y, 0.6);\n"
		"      return C * (0.85 + 1.1 * beam) + float3(0.09, 0.012, 0.015) * beam + float3(0.9, 0.95, 1.0) * flash * smoothstep(0.5, 0.1, length(frac(At * float2(1024.0, 512.0) / 6.0) - 0.5)); }\n"
		"    if (A == 8.0) { return C * (1.0 + 1.3 * gleam * smoothstep(0.55, 0.45, At.x) * smoothstep(0.24, 0.32, At.y) * smoothstep(0.62, 0.5, At.y)); }\n"
		"    if (A == 9.0) {\n"
		"      float lamp = smoothstep(0.1, 0.5, C.r - C.g * 2.0) * step(At.y, 0.3);\n"
		"      float steam = N.y * N.y * smoothstep(0.24, 0.0, abs(At.x - 0.66 - 0.05 * sin(At.y * 14.0 - S))) * smoothstep(0.52, 0.42, At.y) * smoothstep(0.1, 0.3, At.y);\n"
		"      return C * (1.0 + 0.7 * lamp * sin(S * 2.0 + At.x * 20.0)) + float3(0.2, 0.17, 0.17) * steam; }\n"
		"    if (A == 10.0) {\n"
		"      float inside_ = smoothstep(0.14, 0.12, abs(At.x - 0.505)) * smoothstep(0.17, 0.19, At.y) * smoothstep(0.48, 0.46, At.y);\n"
		"      float2 cell = float2(floor(At.x * 60.0), 0.0); float lane = frac(sin(cell.x * 78.23) * 437.58);\n"
		"      float2 b = float2(frac(At.x * 60.0) - 0.5, (frac(At.y * 6.0 + S * (0.5 + 0.7 * lane) + lane * 7.0) - 0.5) * 17.0);\n"
		"      return C * (1.0 + 0.35 * gleam) + float3(0.9, 0.6, 0.2) * inside_ * smoothstep(0.32, 0.18, length(b)) * step(0.35, lane); }\n"
		"    if (A == 11.0) { return C * (1.0 + 0.16 * sin(S * 0.9)); }\n"
		"    if (A == 12.0) {\n"
		"      float beat = pow(1.0 - frac(S * 2.1), 3.0); float above = step(At.y, 0.55); float pink = smoothstep(0.05, 0.4, C.r - C.g * 2.0);\n"
		"      float name = step(0.68, At.y) * step(At.y, 0.8) * (step(0.12, frac(S * 0.37)) + step(0.5, frac(S * 11.0)) * step(frac(S * 0.37), 0.12));\n"
		"      return C * lerp(1.0, 0.75 + 1.5 * beat * pink + 0.5 * beat, above) * lerp(1.0, 0.25 + 0.75 * name, step(0.68, At.y) * step(At.y, 0.8)); }\n"
		"    return C * (1.0 + 0.35 * exp(-pow((At.x + At.y * 0.35 - frac(S * 0.08) * 2.4 + 0.7) * 6.0, 2.0)));\n"
		"  }\n"
		"};\n"
		"FDistrictAdvert Advert;\n"
		"float2 dx = ddx(UV); float2 dy = ddy(UV);\n"
		"float2 grid = float2(Cols, Rows);\n"
		"float own = frac(Seed * 97.0);\n"
		"float2 size = Hold < 0.5 ? float2(4096.0, 128.0) : 2048.0 / grid;\n"
		"float2 lamp = UV * size * 0.5;\n"
		"float wide = max(max(abs(dx.x), abs(dy.x)), max(abs(dx.y), abs(dy.y)));\n"
		"float3 c;\n"
		"if (Hold < 0.5) {\n"
		"  float2 at = float2(UV.x * 0.3 + T * 0.012 + own, (floor(own * 1.999) + clamp(UV.y, 0.02, 0.98)) / Rows);\n"
		"  lamp = UV * float2(614.0, 64.0);\n"
		"  c = Texture2DSampleGrad(Sheet, SheetSampler, at, dx * float2(0.3, 0.5), dy * float2(0.3, 0.5)).rgb;\n"
		"} else {\n"
		"  float total = Cols * Rows;\n"
		"  float turn = T / Hold + Seed * 977.0;\n"
		"  float n = floor(turn); float s = frac(turn) * Hold;\n"
		"  float odd = 1.0 + 2.0 * floor(own * 3.999);\n"
		"  float now = fmod(n * odd + floor(own * 7.999), total);\n"
		"  float2 block = floor(UV * float2(9.0, 9.0 * grid.x / grid.y));\n"
		"  float order = own < 0.4 ? UV.y : own < 0.7 ? Noise.Hash(float3(block, 3.0)) : UV.x;\n"
		"  float part = now < Calm ? step(order * 0.6, s) : smoothstep(0.0, 1.2, s);\n"
		"  float before = fmod(now - odd + total, total);\n"
		"  float pick = part > Noise.Hash(float3(floor(lamp), 1.0)) ? now : before;\n"
		"  float a = pick + (Cols > 3.0 ? 8.0 : 0.0);\n"
		"  float2 at = UV; float clock = T + own * 50.0; float2 wave = float2(0.5, 0.5);\n"
		"  float close = step(wide, 0.02);\n"
		"  if (close > 0.5) {\n"
		"    wave = float2(Noise.Value(float3(at * 7.0 + float2(0.0, clock * 0.5), clock * 0.3)), Noise.Value(float3(at * 11.0 + float2(3.0, clock * 0.8), clock * 0.4)));\n"
		"    at = Advert.Bend(a, at, clock, wave);\n"
		"  }\n"
		"  float2 rim = 1.5 * grid / 2048.0;\n"
		"  float2 cell = float2(fmod(pick, Cols), floor(pick / Cols));\n"
		"  c = Texture2DSampleGrad(Sheet, SheetSampler, (cell + clamp(at, rim, 1.0 - rim)) / grid, dx / grid, dy / grid).rgb;\n"
		"  if (close > 0.5) { c = Advert.Light(a, c, UV, clock, wave, Noise.Hash(float3(floor(lamp / 3.0), floor(clock * 7.0)))); }\n"
		"}\n"
		"float fine = saturate(1.5 - 2.4 * max(max(abs(dx.x), abs(dy.x)) * size.x, max(abs(dx.y), abs(dy.y)) * size.y) * 0.5);\n"
		"float2 in_ = abs(frac(lamp) - 0.5);\n"
		"c *= lerp(1.0, 1.5 * (1.0 - smoothstep(0.26, 0.5, length(in_))), fine);\n"
		"float2 module = floor(lamp / 32.0);\n"
		"c *= lerp(0.9, 1.05, Noise.Hash(float3(module, 3.0)));\n"
		"OutGlow = c * Glow * min(Lit, 1.0) * lerp(Lit > 1.5 ? 1.0 : Day, 1.0, Night);\n"
		"return float3(0.008, 0.008, 0.01);\n");

	UMaterial* DistrictArtAdvertMaster(UTexture2D* Diff)
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictAdvert"));
		if (!Material)
		{
			return nullptr;
		}
		FDistrictArtCode Code(Material, TEXT("District advert"), DistrictArtAdvertCode, -900);
		Code.Add(TEXT("UV"), DistrictArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, Code.Row));
		Code.Add(TEXT("T"), DistrictArtNode<UMaterialExpressionTime>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Sheet"), Diff, SAMPLERTYPE_Color);
		Code.Scalar(TEXT("Cols"), 2.0f);
		Code.Scalar(TEXT("Rows"), 4.0f);
		Code.Scalar(TEXT("Calm"), 8.0f);
		Code.Scalar(TEXT("Hold"), 9.0f);
		Code.Night();
		Code.Scalar(TEXT("Day"), 4.0f);
		Code.Scalar(TEXT("Glow"), 1.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		Code.Data(TEXT("Lit"), 2, 1.0f);
		Code.Output(TEXT("OutGlow"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		DistrictArtGlow(Material, Code.Node, TEXT("OutGlow"));
		auto* Smooth = DistrictArtNode<UMaterialExpressionConstant>(Material, -400, 300);
		Smooth->R = 0.22f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Smooth, TEXT(""), MP_Roughness);
		return Material;
	}

	// Thin pressed glass over a lamp's mirror. Dithered, not translucent: Nanite pieces cannot carry translucent parts, and the frames' smoothing
	// turns the dither into clear glass. Nearly nothing from the front, a shine from the side.
	const TCHAR* const DistrictArtGlassCode = TEXT(
		"float side = 1.0 - abs(dot(normalize(Normal), normalize(View)));\n"
		"float cover = max(0.07, Solid) + 0.55 * pow(saturate(side), 4.0);\n"
		"float grain = frac(52.9829189 * frac(dot(Pixel.xy + 5.588238 * Frame, float2(0.06711056, 0.00583715))));\n"
		"OutColour = Tint.rgb;\n"
		"return cover - grain;\n");

	UMaterial* DistrictArtGlassMaster()
	{
		UMaterial* Material = DistrictArtMaster(TEXT("M_DistrictGlass"));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.0f;
		Material->TwoSided = true;
		FDistrictArtCode Code(Material, TEXT("District glass"), DistrictArtGlassCode, -600);
		Code.Add(TEXT("Normal"), DistrictArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, Code.Row));
		Code.Add(TEXT("View"), DistrictArtNode<UMaterialExpressionCameraVectorWS>(Material, -1000, Code.Row));
		auto* Pixel = DistrictArtNode<UMaterialExpressionCustom>(Material, -1000, Code.Row);
		Pixel->Description = TEXT("Pixel");
		Pixel->OutputType = CMOT_Float2;
		Pixel->Code = TEXT("return Parameters.SvPosition.xy;");
		Pixel->Inputs.Reset();
		Code.Add(TEXT("Pixel"), Pixel);
		auto* Frame = DistrictArtNode<UMaterialExpressionCustom>(Material, -1000, Code.Row);
		Frame->Description = TEXT("Frame");
		Frame->OutputType = CMOT_Float1;
		Frame->Code = TEXT("return (float)View.StateFrameIndexMod8;");
		Frame->Inputs.Reset();
		Code.Add(TEXT("Frame"), Frame);
		Code.Vector(TEXT("Tint"), FLinearColor(0.06f, 0.065f, 0.063f));
		Code.Scalar(TEXT("Solid"), 0.0f);  // coloured glass: that share of it shows its own colour
		Code.Output(TEXT("OutColour"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_OpacityMask);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutColour"), MP_BaseColor);
		auto* Rough = DistrictArtNode<UMaterialExpressionScalarParameter>(Material, -400, 300);
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.06f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		return Material;
	}

	// ---- one instance per slot -----------------------------------------------------------------------------------------

	struct FDistrictArtLook
	{
		FString Scans;
		TMap<FString, UTexture2D*> Textures;
		UMaterial* Surface = nullptr;
		UMaterial* Glow = nullptr;
		UMaterial* Leaf = nullptr;
		UMaterial* Mist = nullptr;
		UMaterial* Glass = nullptr;
		UMaterial* Photo = nullptr;
		UMaterial* PhotoCut = nullptr;
		UMaterial* Screen = nullptr;
		UMaterial* Advert = nullptr;
		UMaterial* Road = nullptr;
		UMaterial* Lacquer = nullptr;
		int32 Failures = 0;

		UTexture2D* Texture(const FString& Scan, const TCHAR* Map)
		{
			return Import(FString::Printf(TEXT("T_%s_%s"), *Scan, Map), Scans / Scan / FString::Printf(TEXT("%s.jpg"), Map), FCString::Strcmp(Map, TEXT("nor")) == 0,
				FCString::Strcmp(Map, TEXT("rough")) == 0);
		}

		UTexture2D* Import(const FString& Name, const FString& File, bool bNormal, bool bRough)
		{
			if (UTexture2D** Known = Textures.Find(Name))
			{
				return *Known;
			}
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = File;
			Task->DestinationPath = FString(DistrictArtFolder) / TEXT("Textures");
			Task->DestinationName = Name;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = false;
			Tools.ImportAssetTasks({Task});
			UTexture2D* Made = nullptr;
			for (UObject* Object : Task->GetObjects())
			{
				Made = Made ? Made : Cast<UTexture2D>(Object);
			}
			Textures.Add(Name, Made);
			if (!Made)
			{
				UE_LOG(LogDistrictArt, Error, TEXT("Cannot import %s"), *Task->Filename);
				++Failures;
				return nullptr;
			}
			Made->VirtualTextureStreaming = false;
			Made->CompressionSettings = bNormal ? TC_Normalmap : (bRough ? TC_Masks : TC_Default);
			Made->SRGB = !bNormal && !bRough;
			Made->LODGroup = bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
			Made->PostEditChange();
			Failures += DistrictArtSave(Made) ? 0 : 1;
			return Made;
		}

		UMaterialInstanceConstant* Instance(const FString& Slot, UMaterialInterface* Master)
		{
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = Master;
			const FString Name = TEXT("MI_") + Slot.Replace(TEXT("@"), TEXT("_"));
			return Cast<UMaterialInstanceConstant>(Tools.CreateAsset(Name, FString(DistrictArtFolder) / TEXT("Materials"), UMaterialInstanceConstant::StaticClass(), Factory));
		}
	};

	float DistrictArtNumberField(const FJsonObject& Row, const TCHAR* Name, float Default)
	{
		double Value = 0.0;
		return Row.TryGetNumberField(Name, Value) ? static_cast<float>(Value) : Default;
	}

	bool DistrictArtColour(const TArray<TSharedPtr<FJsonValue>>& C, FLinearColor& Out)
	{
		if (C.Num() < 3)
		{
			return false;
		}
		Out = FLinearColor(static_cast<float>(C[0]->AsNumber()), static_cast<float>(C[1]->AsNumber()), static_cast<float>(C[2]->AsNumber()));
		return true;
	}

	FLinearColor DistrictArtColourField(const FJsonObject& Row, const TCHAR* Name, const FLinearColor& Default)
	{
		const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
		FLinearColor Out = Default;
		if (Row.TryGetArrayField(Name, C))
		{
			DistrictArtColour(*C, Out);
		}
		return Out;
	}

	UMaterialInstanceConstant* DistrictArtSlot(FDistrictArtLook& Look, const FString& Slot, const FJsonObject& Row, const FJsonObject& Root)
	{
		const FString Kind = Row.GetStringField(TEXT("kind"));
		const bool bLamp = Kind == TEXT("lamp_glass");
		const bool bGlow = bLamp || Kind == TEXT("lit_window") || Kind == TEXT("tower_glass") || Kind == TEXT("hall_window") || Kind == TEXT("office_window") || Kind == TEXT("dial_glass") || Kind == TEXT("glow") || Kind == TEXT("flame") || Kind == TEXT("light_panel");
		const bool bMist = Kind == TEXT("steam") || Kind == TEXT("mist_bank");
		const bool bGlass = Kind == TEXT("clear_glass");
		const bool bLacquer = Kind == TEXT("lacquer");
		UMaterial* const Master = bLacquer ? Look.Lacquer : bGlass ? Look.Glass : bGlow ? Look.Glow : (bMist ? Look.Mist : (Kind == TEXT("leaf") ? Look.Leaf : Look.Surface));
		UMaterialInstanceConstant* const Out = Look.Instance(Slot, Master);
		if (!Out)
		{
			return nullptr;
		}
		const auto Set = [Out](const TCHAR* Name, float Value) { UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, Name, Value); };
		const auto Paint = [Out](const FString& Name, const FLinearColor& Value) { UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Out, FName(*Name), Value); };
		if (bGlow)
		{
			const FLinearColor Warm(1.0f, 0.62f, 0.34f);
			Paint(TEXT("Colour"), Kind == TEXT("flame") ? FLinearColor(1.0f, 0.35f, 0.06f) : DistrictArtColourField(Row, TEXT("colour"), Warm));
			// The preview's lamps in the preview's units: about a tenth of that reads the same through the game's exposure (a first guess).
			Set(TEXT("Strength"), FMath::Min(DistrictArtNumberField(Row, TEXT("strength"), 1.0f), 24.0f) * 0.4f);
			Set(TEXT("Cells"), Kind == TEXT("tower_glass") ? 1.0f : 0.0f);
			Set(TEXT("UseLit"), 1.0f);
			double Paper = 0.0; // the kinds are listed above DistrictArtGlowCode
			Row.TryGetNumberField(TEXT("paper"), Paper);
			Paper = Kind == TEXT("light_panel") ? 4.0 : (Kind == TEXT("lit_window") ? 5.0 : (Kind == TEXT("dial_glass") ? 6.0 : (Kind == TEXT("hall_window") ? 7.0 : (Kind == TEXT("office_window") ? 8.0 : Paper))));
			if (bLamp)
			{
				bool bPanel = false;
				Row.TryGetBoolField(TEXT("panel"), bPanel);
				Paper = bPanel ? 2.0 : 3.0;
				const float Hot = FMath::Max(DistrictArtNumberField(Row, TEXT("hot"), 1.0f), 0.01f);
				Paint(TEXT("Colour"), DistrictArtColourField(Row, TEXT("core"), Warm));
				Paint(TEXT("Edge"), DistrictArtColourField(Row, TEXT("edge"), Warm));
				Set(TEXT("Strength"), FMath::Min(Hot, 24.0f) * 0.4f);
				Set(TEXT("Dim"), DistrictArtNumberField(Row, TEXT("dim"), 0.0f) / Hot);
				Set(TEXT("Ribs"), DistrictArtNumberField(Row, TEXT("ribs"), 0.0f));
			}
			Set(TEXT("Paper"), static_cast<float>(Paper));
		}
		else if (bMist)
		{
			const bool bBank = Kind == TEXT("mist_bank");
			Paint(TEXT("Colour"), FLinearColor(0.85f, 0.88f, 0.92f));
			Set(TEXT("Scale"), bBank ? 0.012f : 2.6f);
			Set(TEXT("Amount"), bBank ? 0.8f : 0.26f);
			Set(TEXT("Rise"), bBank ? 0.0f : 0.35f);
		}
		else if (bGlass)
		{
			Set(TEXT("Roughness"), DistrictArtNumberField(Row, TEXT("rough"), 0.06f));
			if (const float Solid = DistrictArtNumberField(Row, TEXT("solid"), 0.0f); Solid > 0.0f)
			{
				Set(TEXT("Solid"), Solid);
				Paint(TEXT("Tint"), DistrictArtColourField(Row, TEXT("tint"), FLinearColor::White));
			}
		}
		else if (bLacquer)
		{
			Set(TEXT("Film"), DistrictArtNumberField(Row, TEXT("film"), 1.0f));
		}
		else if (Kind == TEXT("leaf"))
		{
			Set(TEXT("Brightness"), DistrictArtNumberField(Row, TEXT("dark"), 1.0f));
		}
		else
		{
			FString Scan;
			FString Second;
			Row.TryGetStringField(TEXT("sid"), Scan);
			Row.TryGetStringField(TEXT("second"), Second);
			FLinearColor Tint = DistrictArtColourField(Row, TEXT("tint"), FLinearColor::White);
			float Tile = DistrictArtNumberField(Row, TEXT("tile"), 1.0f);
			float Make = 0.0f;  // how the wall was built: 0 says nothing
			float Dirt = 1.0f;  // of what the years leave on a wall; washed stone shows less
			if (Kind == TEXT("plaster"))
			{
				const TArray<TSharedPtr<FJsonValue>>& Finish = Root.GetArrayField(TEXT("finishes"))[Row.GetIntegerField(TEXT("i"))]->AsArray();
				Scan = Finish[0]->AsString();
				Second = Finish[1]->AsString();
				DistrictArtColour(Finish[2]->AsArray(), Tint);
				Dirt = Finish.Num() > 3 ? static_cast<float>(Finish[3]->AsNumber()) : 1.0f;
				Make = Finish.Num() > 4 ? static_cast<float>(Finish[4]->AsNumber()) : 1.0f;
				Tile = 3.0f;
			}
			else if (Kind == TEXT("tower_shell"))
			{
				Scan = TEXT("concrete_wall_007");
				Second = TEXT("concrete_wall_008");
				Tint = FLinearColor(1.5f, 1.48f, 1.42f);
				Tile = 22.0f;
			}
			else if (Kind == TEXT("cloth"))
			{
				Scan = Slot == TEXT("TARP") ? TEXT("hessian_230") : TEXT("rough_linen");
				Tile = 0.5f;
			}
			else if (Kind == TEXT("armour"))
			{
				Scan = TEXT("rusty_painted_metal");
				Tint = FLinearColor(2.2f, 2.0f, 1.6f);
				Tile = 0.5f;
			}
			else if (Scan.IsEmpty())  // small things of one stuff: the colour lies on a fine scan, never flat
			{
				Scan = TEXT("concrete_wall_008");
				Tint = DistrictArtColourField(Row, TEXT("colour"), FLinearColor(0.5f, 0.5f, 0.5f)) * 2.2f;
				Tile = 0.4f;
			}
			UTexture2D* const Diff = Look.Texture(Scan, TEXT("diff"));
			UTexture2D* const Under = Look.Texture(Second.IsEmpty() ? Scan : Second, TEXT("diff"));
			UTexture2D* const Rough = Look.Texture(Scan, TEXT("rough"));
			UTexture2D* const Normal = Look.Texture(Scan, TEXT("nor"));
			if (!Diff || !Under || !Rough || !Normal)
			{
				return nullptr;
			}
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Diff"), Diff);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Diff2"), Under);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Rgh"), Rough);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Nor"), Normal);
			Paint(TEXT("Tint"), Tint);
			Set(TEXT("Tile"), Tile);
			Set(TEXT("Fine"), DistrictArtNumberField(Row, TEXT("fine"), 1.0f));
			Set(TEXT("RoughScale"), DistrictArtNumberField(Row, TEXT("rough"), 0.85f));
			Set(TEXT("Metal"), DistrictArtNumberField(Row, TEXT("metal"), 0.0f));
			Set(TEXT("Grime"), FMath::Min(DistrictArtNumberField(Row, TEXT("grime"), 0.5f), 1.0f) * Dirt);
			const bool bOld = Kind == TEXT("stained_concrete") || Kind == TEXT("tower_shell");
			const bool bWall = bOld || Kind == TEXT("plaster");
			Paint(TEXT("UnderTint"), DistrictArtColourField(Row, TEXT("under"), FLinearColor(0.8f, 0.72f, 0.6f)));
			Set(TEXT("Spall"), bWall ? Dirt : DistrictArtNumberField(Row, TEXT("mix"), 0.0f));  // where the second scan shows in patches
			Set(TEXT("Calm"), bWall ? 0.8f : 0.0f);
			Set(TEXT("Make"), Make);
			Set(TEXT("Drips"), bOld ? 0.8f : (bWall ? 0.6f * Dirt : 0.25f));
			Set(TEXT("Rust"), bOld ? 0.8f : (bWall ? 0.4f * Dirt : 0.0f));
			Set(TEXT("Moss"), Kind == TEXT("stained_concrete") ? 0.75f : 0.0f);
			const bool bGround = Kind == TEXT("ground");
			Set(TEXT("Wet"), bGround ? DistrictArtNumberField(Row, TEXT("wet"), 0.6f) : 0.0f);
			if (Kind == TEXT("cloth"))
			{
				Out->BasePropertyOverrides.bOverride_TwoSided = true; // roofs of cloth are seen from below
				Out->BasePropertyOverrides.TwoSided = true;
			}
			Set(TEXT("Sheet"), Slot == TEXT("TARP") ? 1.0f : 0.0f);
			const TArray<TSharedPtr<FJsonValue>>* Stones = nullptr;
			const bool bStones = Row.TryGetArrayField(TEXT("slabs"), Stones) && Stones->Num() == 2;
			Set(TEXT("Slabs"), bStones ? 1.0f : 0.0f);
			if (bStones)
			{
				Set(TEXT("StoneX"), static_cast<float>((*Stones)[0]->AsNumber()));
				Set(TEXT("StoneY"), static_cast<float>((*Stones)[1]->AsNumber()));
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Palette = nullptr;
		if (Row.TryGetArrayField(TEXT("palette"), Palette) && !Palette->IsEmpty())
		{
			const int32 Count = FMath::Min(Palette->Num(), DistrictArtColours);
			for (int32 I = 0; I < Count; ++I)
			{
				FLinearColor Colour;
				if (DistrictArtColour((*Palette)[I]->AsArray(), Colour))
				{
					Paint(FString::Printf(TEXT("Paint%d"), I), Colour);
				}
			}
			Set(TEXT("Colours"), static_cast<float>(Count));
			Set(TEXT("Painted"), 1.0f);
			Set(TEXT("Worn"), DistrictArtNumberField(Row, TEXT("worn"), 0.5f));
		}
		UMaterialEditingLibrary::UpdateMaterialInstance(Out);
		Look.Failures += DistrictArtSave(Out) ? 0 : 1;
		return Out;
	}

	/** A slot of borrowed.json (tools/citygen/district/export_borrowed.py): its own pictures, by the model's UVs. */
	UMaterialInstanceConstant* DistrictArtPhotoSlot(FDistrictArtLook& Look, const FString& Slot, const FJsonObject& Row, const FString& Folder)
	{
		bool bCut = false;
		bool bMetal = false;
		Row.TryGetBoolField(TEXT("alpha"), bCut);
		Row.TryGetBoolField(TEXT("metal"), bMetal);
		bool bLive = false;
		Row.TryGetBoolField(TEXT("live"), bLive);
		UMaterialInstanceConstant* const Out = Look.Instance(Slot, bLive ? Look.Screen : bCut ? Look.PhotoCut : Look.Photo);
		if (!Out)
		{
			return nullptr;
		}
		const auto Picture = [&](const TCHAR* Field, const TCHAR* Parameter, bool bNormal, bool bMask)
		{
			FString File;
			if (!Row.TryGetStringField(Field, File))
			{
				return false;
			}
			FString Name = FPaths::GetBaseFilename(File).Replace(TEXT("-"), TEXT("_"));
			Name = Name.StartsWith(TEXT("T_")) ? Name : TEXT("T_") + Name;
			UTexture2D* const Texture = Look.Import(Name, Folder / TEXT("textures") / File, bNormal, bMask);
			if (Texture)
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, Parameter, Texture);
			}
			return Texture != nullptr;
		};
		const auto Set = [Out](const TCHAR* Name, float Value) { UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, Name, Value); };
		const bool bOrm = Picture(TEXT("orm"), TEXT("Orm"), false, true);
		Set(TEXT("HasDiff"), Picture(TEXT("diff"), TEXT("Diff"), false, false) ? 1.0f : 0.0f);
		Set(TEXT("HasOrm"), bOrm ? 1.0f : 0.0f);
		Set(TEXT("HasMetal"), bOrm && bMetal ? 1.0f : 0.0f);
		Set(TEXT("Rough"), DistrictArtNumberField(Row, TEXT("rough"), 0.7f));
		Picture(TEXT("nor"), TEXT("Nor"), true, false);
		Set(TEXT("Glow"), Picture(TEXT("emissive"), TEXT("Emit"), false, false) ? DistrictArtNumberField(Row, TEXT("power"), 1.0f) : 0.0f);
		bool bSheet = false;
		if (Row.TryGetBoolField(TEXT("sheet"), bSheet) && bSheet)
		{
			Set(TEXT("Rows"), 8.0f);
			Set(TEXT("Glow"), DistrictArtNumberField(Row, TEXT("power"), 0.5f));
		}
		UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Out, TEXT("Colour"), DistrictArtColourField(Row, TEXT("colour"), FLinearColor(0.5f, 0.5f, 0.5f)));
		UMaterialEditingLibrary::UpdateMaterialInstance(Out);
		Look.Failures += DistrictArtSave(Out) ? 0 : 1;
		return Out;
	}

	/** A roadway, or the paint on it: three scans of bitumen, the sums are DistrictArtRoadCode's. */
	UMaterialInstanceConstant* DistrictArtRoadSlot(FDistrictArtLook& Look, const FString& Slot, const FJsonObject& Row)
	{
		FString Scan;
		FString Second;
		FString Fresh;
		UMaterialInstanceConstant* const Out = Look.Instance(Slot, Look.Road);
		if (!Out || !Row.TryGetStringField(TEXT("sid"), Scan) || !Row.TryGetStringField(TEXT("second"), Second) || !Row.TryGetStringField(TEXT("fresh"), Fresh))
		{
			return nullptr;
		}
		const auto Picture = [&](const TCHAR* Parameter, UTexture2D* Texture)
		{
			if (Texture)
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, Parameter, Texture);
			}
		};
		Picture(TEXT("Diff"), Look.Texture(Scan, TEXT("diff")));
		Picture(TEXT("Diff2"), Look.Texture(Second, TEXT("diff")));
		Picture(TEXT("Diff3"), Look.Texture(Fresh, TEXT("diff")));
		Picture(TEXT("Rgh"), Look.Texture(Scan, TEXT("rough")));
		Picture(TEXT("Nor"), Look.Texture(Scan, TEXT("nor")));
		const auto Set = [&](const TCHAR* Parameter, const TCHAR* Field, float Default)
		{ UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, Parameter, DistrictArtNumberField(Row, Field, Default)); };
		Set(TEXT("Tile"), TEXT("tile"), 2.0f);
		Set(TEXT("Mean"), TEXT("mean"), 0.05f);
		Set(TEXT("Paint"), TEXT("paint"), 0.0f);
		Set(TEXT("Wet"), TEXT("wet"), 0.5f);
		UMaterialEditingLibrary::UpdateMaterialInstance(Out);
		Look.Failures += DistrictArtSave(Out) ? 0 : 1;
		return Out;
	}

	/** A screen of the tower centre: nc_materials.py names its sheet and how the sheet is divided. */
	UMaterialInstanceConstant* DistrictArtAdvertSlot(FDistrictArtLook& Look, const FString& Slot, const FJsonObject& Row, const FString& Folder)
	{
		UMaterialInstanceConstant* const Out = Look.Instance(Slot, Look.Advert);
		FString File;
		if (!Out || !Row.TryGetStringField(TEXT("sheet"), File))
		{
			return nullptr;
		}
		if (UTexture2D* const Sheet = Look.Import(FPaths::GetBaseFilename(File), Folder / TEXT("textures") / File, false, false))
		{
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Sheet"), Sheet);
		}
		const auto Set = [&](const TCHAR* Parameter, const TCHAR* Field, float Default)
		{ UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, Parameter, DistrictArtNumberField(Row, Field, Default)); };
		Set(TEXT("Cols"), TEXT("cols"), 2.0f);
		Set(TEXT("Rows"), TEXT("rows"), 4.0f);
		Set(TEXT("Calm"), TEXT("calm"), 8.0f);
		Set(TEXT("Hold"), TEXT("hold"), 9.0f);
		Set(TEXT("Glow"), TEXT("power"), 2.4f);
		UMaterialEditingLibrary::UpdateMaterialInstance(Out);
		Look.Failures += DistrictArtSave(Out) ? 0 : 1;
		return Out;
	}

	/** The same material for a piece with bites out of it: cut away, and seen from behind too. */
	void DistrictArtBroken(FDistrictArtLook& Look, const FString& Slot, UMaterialInstanceConstant* Whole)
	{
		const UMaterial* const Master = Whole ? Whole->GetMaterial() : nullptr;
		if (!Master || (Master != Look.Surface && Master != Look.Glow && Master != Look.Photo))
		{
			return;  // glass, leaves and nets have holes of their own already
		}
		UMaterialInstanceConstant* const Out = Look.Instance(Slot + TEXT("_BR"), Whole);
		if (!Out)
		{
			++Look.Failures;
			return;
		}
		Out->BasePropertyOverrides.bOverride_BlendMode = true;
		Out->BasePropertyOverrides.BlendMode = BLEND_Masked;
		Out->BasePropertyOverrides.bOverride_TwoSided = true;
		Out->BasePropertyOverrides.TwoSided = true;
		UMaterialEditingLibrary::UpdateMaterialInstance(Out);
		Look.Failures += DistrictArtSave(Out) ? 0 : 1;
	}

	bool DistrictArtMesh(FDistrictArtLook& Look, const FString& Name, bool bNanite, const FString& Folder, const TMap<FString, UMaterialInstanceConstant*>& Made)
	{
		const FString PackageName = FString(DistrictArtFolder) / TEXT("Meshes") / Name;
		UPackage* const Package = CreatePackage(*PackageName);
		UStaticMesh* const Mesh = NewObject<UStaticMesh>(Package, FName(*Name), RF_Public | RF_Standalone);
		Mesh->InitResources();
		Mesh->SetLightingGuid();
		const int32 Levels = bNanite ? 1 : DistrictArtLods;  // Nanite makes its own detail levels from the finest
		Mesh->SetNumSourceModels(Levels);
		constexpr float Screen[DistrictArtLods] = {1.0f, 0.45f, 0.18f, 0.06f};
		bool bGood = true;
		for (int32 Lod = 0; Lod < Levels && bGood; ++Lod)
		{
			TArray<FDistrictArtPart> Parts;
			TArray<FString> Names;
			bGood = DistrictArtLoadGlb(Folder / FString::Printf(TEXT("%s_LOD%d.glb"), *Name, Lod), Parts, Names);
			if (!bGood)
			{
				UE_LOG(LogDistrictArt, Error, TEXT("Cannot read %s, detail level %d"), *Name, Lod);
				break;
			}
			for (const FString& Slot : Names)
			{
				if (Mesh->GetMaterialIndex(FName(*Slot)) == INDEX_NONE)
				{
					// A front's finish is chosen where it is placed; the first one stands in.
					UMaterialInstanceConstant* Known = Made.FindRef(Slot);
					Known = Known ? Known : Made.FindRef(Slot + TEXT("@0"));
					if (UMaterial* Lamp = LampArt::IsLamp(Slot) ? LampArt::Material() : nullptr)
					{
						Mesh->GetStaticMaterials().Add(FStaticMaterial(Lamp, FName(*Slot), FName(*Slot)));
						continue;
					}
					if (!Known)
					{
						UE_LOG(LogDistrictArt, Warning, TEXT("%s: no material for slot %s"), *Name, *Slot);
						Known = Made.FindRef(TEXT("CONC"));
					}
					Mesh->GetStaticMaterials().Add(FStaticMaterial(Known, FName(*Slot), FName(*Slot)));
				}
			}
			FStaticMeshSourceModel& Model = Mesh->GetSourceModel(Lod);
			Model.BuildSettings.bRecomputeNormals = false;
			Model.BuildSettings.bRecomputeTangents = true;
			Model.BuildSettings.bUseFullPrecisionUVs = Names.ContainsByPredicate([](const FString& Slot) { return LampArt::IsLamp(Slot); });
			Model.BuildSettings.bUseMikkTSpace = true;
			Model.BuildSettings.bGenerateLightmapUVs = false;
			Model.BuildSettings.bRemoveDegenerates = true;
			Model.ScreenSize = Screen[Lod];
			DistrictArtFill(*Mesh->CreateMeshDescription(Lod), Parts, Names);
			Mesh->CommitMeshDescription(Lod);
		}
		if (!bGood)
		{
			++Look.Failures;
			return false;
		}
		Mesh->bAutoComputeLODScreenSize = false;
		Mesh->NaniteSettings.bEnabled = bNanite;
		Mesh->Build(true);
		Mesh->PostEditChange();
		Look.Failures += DistrictArtSave(Mesh) ? 0 : 1;
		Mesh->ClearFlags(RF_Standalone | RF_Public);  // on disk now: let it go
		return true;
	}
}

UDistrictArtCommandlet::UDistrictArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDistrictArtCommandlet::Main(const FString& Params)
{
	FString Kit;
	FString Borrowed;
	FDistrictArtLook Look;
	if (!FParse::Value(*Params, TEXT("kit="), Kit) || !IFileManager::Get().DirectoryExists(*Kit) || !FParse::Value(*Params, TEXT("scans="), Look.Scans) ||
		!IFileManager::Get().DirectoryExists(*Look.Scans))
	{
		UE_LOG(LogDistrictArt, Error, TEXT("Needs -kit=<folder of DX_*_LOD0.glb> and -scans=<folder of photo scans>"));
		return 1;
	}
	Kit = FPaths::ConvertRelativePathToFull(Kit);
	if (FParse::Value(*Params, TEXT("borrowed="), Borrowed))
	{
		Borrowed = FPaths::ConvertRelativePathToFull(Borrowed);
	}
	Look.Scans = FPaths::ConvertRelativePathToFull(Look.Scans);
	const TSharedPtr<FJsonObject> Slots = DistrictArtJson(TEXT("district_materials.json"));
	const TSharedPtr<FJsonObject> Catalogue = DistrictArtJson(TEXT("district_pieces.json"));
	if (!Slots || !Catalogue)
	{
		return 1;
	}
	const double Start = FPlatformTime::Seconds();
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(DistrictArtFolder), false, true);

	const FString First = TEXT("concrete_wall_008");
	UTexture2D* const Diff = Look.Texture(First, TEXT("diff"));
	UTexture2D* const Rough = Look.Texture(First, TEXT("rough"));
	UTexture2D* const Normal = Look.Texture(First, TEXT("nor"));
	if (!Diff || !Rough || !Normal)
	{
		return 1;
	}
	Look.Surface = DistrictArtSurface(Diff, Rough, Normal);
	Look.Glow = DistrictArtGlowMaster();
	Look.Leaf = DistrictArtLeafMaster();
	Look.Mist = DistrictArtMistMaster();
	Look.Glass = DistrictArtGlassMaster();
	Look.Photo = DistrictArtPhotoMaster(Diff, Rough, Normal, false);
	Look.PhotoCut = DistrictArtPhotoMaster(Diff, Rough, Normal, true);
	Look.Screen = DistrictArtScreenMaster(Diff, Rough, Normal);
	Look.Advert = DistrictArtAdvertMaster(Diff);
	Look.Road = DistrictArtRoadMaster(Diff, Rough, Normal);
	Look.Lacquer = DistrictArtLacquerMaster();
	for (UMaterial* Master : {Look.Surface, Look.Glow, Look.Leaf, Look.Mist, Look.Glass, Look.Photo, Look.PhotoCut, Look.Screen, Look.Advert, Look.Road, Look.Lacquer})
	{
		if (!Master)
		{
			return 1;
		}
		UMaterialEditingLibrary::RecompileMaterial(Master);
		Look.Failures += DistrictArtSave(Master) ? 0 : 1;
	}
	TMap<FString, UMaterialInstanceConstant*> Made;
	for (const auto& Pair : Slots->Values)
	{
		const FString Slot(Pair.Key);
		if (Slot != TEXT("finishes"))
		{
			const TSharedPtr<FJsonObject> Row = Pair.Value->AsObject();
			FString SlotKind;
			Row->TryGetStringField(TEXT("kind"), SlotKind);
			// Slots with pictures of their own (the Concord's emblem): the pictures lie with the ready-made pieces' ones.
			Made.Add(Slot, SlotKind == TEXT("picture_mat") ? DistrictArtPhotoSlot(Look, Slot, *Row, Borrowed)
					: SlotKind == TEXT("advert") ? DistrictArtAdvertSlot(Look, Slot, *Row, Borrowed)
					: SlotKind == TEXT("road") ? DistrictArtRoadSlot(Look, Slot, *Row) : DistrictArtSlot(Look, Slot, *Row, *Slots));
		}
	}

	int32 Meshes = 0;
	const auto MakeAll = [&](const FJsonObject& Pieces, const FString& Folder)
	{
		for (const auto& Pair : Pieces.Values)
		{
			Meshes += DistrictArtMesh(Look, FString(Pair.Key), Pair.Value->AsObject()->GetBoolField(TEXT("nanite")), Folder, Made) ? 1 : 0;
			if (Meshes % 20 == 0)
			{
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			}
		}
	};
	MakeAll(*Catalogue->GetObjectField(TEXT("pieces")), Kit);
	if (!Borrowed.IsEmpty())
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *(Borrowed / TEXT("borrowed.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogDistrictArt, Error, TEXT("Cannot read borrowed.json in %s"), *Borrowed);
			return 1;
		}
		for (const auto& Pair : Root->GetObjectField(TEXT("materials"))->Values)
		{
			const FString Slot(Pair.Key);
			Made.Add(Slot, DistrictArtPhotoSlot(Look, Slot, *Pair.Value->AsObject(), Borrowed));
		}
		MakeAll(*Root->GetObjectField(TEXT("pieces")), Borrowed);
	}
	for (const TPair<FString, UMaterialInstanceConstant*>& Pair : Made)
	{
		DistrictArtBroken(Look, Pair.Key, Pair.Value);
	}
	UE_LOG(LogDistrictArt, Display, TEXT("District kit: %d meshes, %d materials, %d textures in %.0f s, %d failures"), Meshes, Made.Num(), Look.Textures.Num(),
		FPlatformTime::Seconds() - Start, Look.Failures);
	return Look.Failures == 0 && Meshes > 0 ? 0 : 1;
}
