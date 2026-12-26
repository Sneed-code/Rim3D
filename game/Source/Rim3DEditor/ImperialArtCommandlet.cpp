#include "ImperialArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "LampArt.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialInstanceConstant.h"
#include "MaterialShared.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogImperialArt, Log, All);

namespace
{
	bool ImperialArtFinish(UMaterial* Material);  // compiles a master, further down

	FString ImperialArtFolder = TEXT("/Game/Rim3D/Generated/Imperial");  // -folder= changes it, for another ship

	bool ImperialArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	struct FImperialArtPart
	{
		int32 Material = 0;
		TArray<FVector3f> Positions;
		TArray<FVector3f> Normals;
		TArray<FVector2f> UVs;    // the sheet's
		TArray<FVector2f> Plate;  // metres from the plate's lower left corner
		TArray<FVector2f> Size;   // the plate's width and height in metres, 0 for what is no plate
		TArray<FVector4f> Colours;
		TArray<uint32> Indices;
	};

	struct FImperialArtView
	{
		int64 At = 0;
		int32 Count = 0;
		int32 Component = 0;
		int32 Width = 1;
		int32 Stride = 0;
	};

	bool ImperialArtViewOf(const FJsonObject& Root, const TArray<uint8>& File, int64 Binary, int32 Accessor, FImperialArtView& Out)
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
	float ImperialArtNumber(const TArray<uint8>& File, const FImperialArtView& View, int32 Item, int32 Axis)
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

	uint32 ImperialArtIndex(const TArray<uint8>& File, const FImperialArtView& View, int32 Item)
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

	bool ImperialArtLoadGlb(const FString& Path, TArray<FImperialArtPart>& Parts, TArray<FString>& Materials)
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
			FImperialArtView Position;
			FImperialArtView Normal;
			FImperialArtView UV[3];
			FImperialArtView Colour;
			FImperialArtView Index;
			if (!ImperialArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("POSITION")), Position) ||
				!ImperialArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("NORMAL")), Normal) ||
				!ImperialArtViewOf(*Root, File, Binary, Primitive->GetIntegerField(TEXT("indices")), Index))
			{
				return false;
			}
			bool bUV[3];
			for (int32 Set = 0; Set < 3; ++Set)
			{
				const FString Field = FString::Printf(TEXT("TEXCOORD_%d"), Set);
				bUV[Set] = Attributes->HasField(Field) && ImperialArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(Field), UV[Set]);
			}
			const bool bColour = Attributes->HasField(TEXT("COLOR_0")) && ImperialArtViewOf(*Root, File, Binary, Attributes->GetIntegerField(TEXT("COLOR_0")), Colour);
			FImperialArtPart& Part = Parts.AddDefaulted_GetRef();
			Part.Material = Primitive->GetIntegerField(TEXT("material"));
			for (int32 I = 0; I < Position.Count; ++I)
			{
				Part.Positions.Emplace(ImperialArtNumber(File, Position, I, 0), ImperialArtNumber(File, Position, I, 1), ImperialArtNumber(File, Position, I, 2));
				Part.Normals.Emplace(ImperialArtNumber(File, Normal, I, 0), ImperialArtNumber(File, Normal, I, 1), ImperialArtNumber(File, Normal, I, 2));
				Part.UVs.Add(bUV[0] ? FVector2f(ImperialArtNumber(File, UV[0], I, 0), ImperialArtNumber(File, UV[0], I, 1)) : FVector2f::ZeroVector);
				// glTF counts pictures from the top, so the exporter turned v round; these two sets are metres and are turned back.
				Part.Plate.Add(bUV[1] ? FVector2f(ImperialArtNumber(File, UV[1], I, 0), 1.0f - ImperialArtNumber(File, UV[1], I, 1)) : FVector2f::ZeroVector);
				Part.Size.Add(bUV[2] ? FVector2f(ImperialArtNumber(File, UV[2], I, 0), 1.0f - ImperialArtNumber(File, UV[2], I, 1)) : FVector2f::ZeroVector);
				Part.Colours.Add(bColour ? FVector4f(ImperialArtNumber(File, Colour, I, 0), ImperialArtNumber(File, Colour, I, 1), ImperialArtNumber(File, Colour, I, 2), Colour.Width > 3 ? ImperialArtNumber(File, Colour, I, 3) : 1.0f)
										 : FVector4f(1.0f, 1.0f, 1.0f, 1.0f));
			}
			Part.Indices.Reserve(Index.Count);
			for (int32 I = 0; I < Index.Count; ++I)
			{
				Part.Indices.Add(ImperialArtIndex(File, Index, I));
			}
		}
		return !Parts.IsEmpty();
	}

	/**
	 * Out of glTF's axes into Unreal's: up is z again, and x changes sign, which makes the right-handed model left-handed without
	 * turning it into its mirror image. That also turns every triangle round, which is how Unreal wants them.
	 */
	FVector3f ImperialArtAxes(const FVector3f& V)
	{
		return FVector3f(-V.X, -V.Z, V.Y);
	}

	/** Vertex colours are read raw in a material but written through sRGB by the mesh builder: this undoes that. */
	FVector4f ImperialArtRaw(const FVector4f& C)
	{
		const auto Byte = [](float V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(V * 255.0f), 0, 255)); };
		const FLinearColor Decoded(FColor(Byte(C.X), Byte(C.Y), Byte(C.Z)));
		return FVector4f(Decoded.R, Decoded.G, Decoded.B, C.W);
	}

	void ImperialArtFill(FMeshDescription& Out, const TArray<FImperialArtPart>& Parts, const TArray<FString>& Materials)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(3);
		for (const FImperialArtPart& Part : Parts)
		{
			const FPolygonGroupID Group = Out.CreatePolygonGroup();
			SlotNames[Group] = FName(*Materials[Part.Material]);
			const int32 Count = Part.Positions.Num();
			TArray<FVector3f> Points;
			Points.Reserve(Count);
			for (const FVector3f& P : Part.Positions)
			{
				Points.Add(ImperialArtAxes(P) * 100.0f);
			}
			// One set of tangents serves both bump pictures: along the plate where there is one, else along the sheet. Down is
			// the picture's down, as Unreal reads bumps.
			TArray<FVector3f> Along;
			TArray<FVector3f> Down;
			Along.Init(FVector3f::ZeroVector, Count);
			Down.Init(FVector3f::ZeroVector, Count);
			for (int32 I = 0; I + 2 < Part.Indices.Num(); I += 3)
			{
				const uint32 A = Part.Indices[I];
				const uint32 B = Part.Indices[I + 1];
				const uint32 C = Part.Indices[I + 2];
				const bool bPlate = Part.Size[A].X > 0.3f;
				const auto At = [&Part, bPlate](uint32 V) { return bPlate ? FVector2f(Part.Plate[V].X, -Part.Plate[V].Y) : Part.UVs[V]; };
				const FVector2f U1 = At(B) - At(A);
				const FVector2f U2 = At(C) - At(A);
				const FVector3f E1 = Points[B] - Points[A];
				const FVector3f E2 = Points[C] - Points[A];
				const float Det = U1.X * U2.Y - U2.X * U1.Y;
				if (FMath::Abs(Det) < 1.0e-10f)
				{
					continue;
				}
				const FVector3f T = (E1 * U2.Y - E2 * U1.Y) / Det;
				const FVector3f D = (E2 * U1.X - E1 * U2.X) / Det;
				for (const uint32 V : {A, B, C})
				{
					Along[V] += T;
					Down[V] += D;
				}
			}
			TArray<FVertexInstanceID> Corners;
			Corners.Reserve(Count);
			for (int32 I = 0; I < Count; ++I)
			{
				const FVertexID Vertex = Out.CreateVertex();
				Positions[Vertex] = Points[I];
				const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
				const FVector3f N = ImperialArtAxes(Part.Normals[I]).GetSafeNormal(1.0e-8f, FVector3f::UpVector);
				FVector3f T = (Along[I] - N * FVector3f::DotProduct(N, Along[I])).GetSafeNormal(1.0e-12f);
				if (T.IsNearlyZero())
				{
					T = FVector3f::CrossProduct(N, FMath::Abs(N.Z) < 0.9f ? FVector3f::UpVector : FVector3f::ForwardVector).GetSafeNormal();
				}
				Normals[Corner] = N;
				Tangents[Corner] = T;
				Signs[Corner] = FVector3f::DotProduct(FVector3f::CrossProduct(N, T), Down[I]) < 0.0f ? -1.0f : 1.0f;
				UVs.Set(Corner, 0, Part.UVs[I]);
				UVs.Set(Corner, 1, Part.Plate[I]);
				UVs.Set(Corner, 2, Part.Size[I]);
				Colours[Corner] = ImperialArtRaw(Part.Colours[I]);
				Corners.Add(Corner);
			}
			for (int32 I = 0; I + 2 < Part.Indices.Num(); I += 3)
			{
				const uint32 A = Part.Indices[I];
				const uint32 B = Part.Indices[I + 1];
				const uint32 C = Part.Indices[I + 2];
				if (A != B && B != C && A != C)
				{
					Out.CreateTriangle(Group, {Corners[A], Corners[B], Corners[C]});
				}
			}
		}
	}

	template <typename T>
	T* ImperialArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	/** A Custom node under construction: inputs by name, one after the other. */
	struct FImperialArtCode
	{
		UMaterial* Material = nullptr;
		UMaterialExpressionCustom* Node = nullptr;
		int32 Row = 0;

		FImperialArtCode(UMaterial* InMaterial, const TCHAR* Description, const TCHAR* Code, int32 Y)
			: Material(InMaterial)
		{
			Node = ImperialArtNode<UMaterialExpressionCustom>(Material, -500, Y);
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
			auto* Param = ImperialArtNode<UMaterialExpressionScalarParameter>(Material, -1000, Row);
			Param->ParameterName = Name;
			Param->DefaultValue = Default;
			Add(Name, Param);
		}
		void Vector(const TCHAR* Name, const FLinearColor& Default)
		{
			auto* Param = ImperialArtNode<UMaterialExpressionVectorParameter>(Material, -1000, Row);
			Param->ParameterName = Name;
			Param->DefaultValue = Default;
			Add(Name, Param);
		}
		void Data(const TCHAR* Name, int32 Index, float Default)
		{
			auto* From = ImperialArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -1000, Row);
			From->DataIndex = static_cast<uint32>(Index);
			From->ConstDefaultValue = Default;
			Add(Name, From);
		}
		void Texture(const TCHAR* Name, UTexture* Default, EMaterialSamplerType Sampler)
		{
			auto* Param = ImperialArtNode<UMaterialExpressionTextureObjectParameter>(Material, -1000, Row);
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

	UMaterial* ImperialArtMaster(const TCHAR* Name)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, FString(ImperialArtFolder) / TEXT("Materials"), UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogImperialArt, Error, TEXT("Could not create %s"), Name);
			return nullptr;
		}
		bool bRecompile = false;
		Material->SetMaterialUsage(bRecompile, MATUSAGE_InstancedStaticMeshes);
		Material->SetMaterialUsage(bRecompile, MATUSAGE_Nanite);
		return Material;
	}

	void ImperialArtGlow(UMaterial* Material, UMaterialExpression* From, const TCHAR* Output)
	{
		// Through the inverse of the camera's exposure, as the other glowing materials: 1 is bright white by day and by night.
		auto* Unexposed = ImperialArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, -200, 600);
		int32 Index = 0;
		const TArray<FExpressionOutput>& Outputs = From->Outputs;
		for (int32 I = 0; I < Outputs.Num(); ++I)
		{
			Index = Outputs[I].OutputName == FName(Output) ? I : Index;
		}
		Unexposed->LightValueInput.Connect(Index, From);
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
	}

	// Smooth noise in space, put into a struct because a Custom node is the inside of a function.
#define IMPERIAL_ART_NOISE \
	"struct FImperialNoise {\n" \
	"  float Hash(float3 c) { c = frac(c * float3(0.1031, 0.1030, 0.0973)); c += dot(c, c.yzx + 33.33); return frac((c.x + c.y) * c.z); }\n" \
	"  float Value(float3 q) {\n" \
	"    float3 i = floor(q); float3 f = q - i; f = f * f * (3.0 - 2.0 * f);\n" \
	"    float4 a = float4(Hash(i), Hash(i + float3(1,0,0)), Hash(i + float3(0,1,0)), Hash(i + float3(1,1,0)));\n" \
	"    float4 b = float4(Hash(i + float3(0,0,1)), Hash(i + float3(1,0,1)), Hash(i + float3(0,1,1)), Hash(i + float3(1,1,1)));\n" \
	"    float4 m = lerp(a, b, f.z); float2 n = lerp(m.xz, m.yw, f.x); return lerp(n.x, n.y, f.y); }\n" \
	"  float Rough(float3 q) { return Value(q) * 0.53 + Value(q * 2.03 + 7.1) * 0.27 + Value(q * 4.1 + 3.7) * 0.13 + Value(q * 8.3) * 0.07; }\n" \
	"};\n" \
	"FImperialNoise Noise;\n"

	// tools/imperial/scene.py, materials(): the same steps with the same numbers. P is metres on the piece itself, so nothing
	// crawls when the ship moves.
	const TCHAR* const ImperialArtSurfaceCode = TEXT(
		IMPERIAL_ART_NOISE
		"float3 p = Position / 100.0;\n"
		"float tone = Vertex.r; float edge = Vertex.g;\n"
		"float3 c = Texture2DSampleGrad(Col, ColSampler, UV, UVx, UVy).rgb;\n"
		"float3 orm = Texture2DSampleGrad(Orm, OrmSampler, UV, UVx, UVy).rgb;\n"
		"float2 bump = (Texture2DSampleGrad(Nor, NorSampler, UV, UVx, UVy).rg * 2.0 - 1.0) * 0.8;\n"
		"float band = Painted > 1.5 ? 1.0 : step(0.5, frac((p.x + p.y) * 0.9));\n"
		"c = lerp(c, float3(0.72, 0.46, 0.07), band * saturate(Noise.Rough(p * 3.0) * 5.0 - 1.9) * saturate(Painted));\n"
		"c *= tone * 1.5 + 0.25;\n"
		// The close-up sheet (make_micro.py): bumps, rougher or smoother, lighter or darker. .5 changes nothing, and so do far mips.
		"float4 closeUp = Texture2DSampleGrad(Micro, MicroSampler, UV * MicroRepeat, UVx * MicroRepeat, UVy * MicroRepeat) * 2.0 - 1.0;\n"
		"c *= 1.0 + closeUp.a * MicroTone;\n"
		"bump += closeUp.rg * MicroBump * 0.8;\n"
		// Indoors things are kept clean; the kit says so by a height below zero.
		"float soil = Soil * (Size.y < 0.0 ? 0.3 : 1.0);\n"
		"float isp = step(0.3, Size.x);\n"
		"float pu = Plate.x; float pv = Plate.y; float pw = Size.x; float ph = abs(Size.y);\n"
		"float rnd = frac(abs(sin(floor(pw * 100.0 + 0.5) * 0.1298 + floor(ph * 100.0 + 0.5) * 0.782 + tone * 41.3)) * 437.585);\n"
		"float rnd2 = frac(rnd * 61.7);\n"
		// The detail picture has 4 x 4 cells of 4 m, each read from the plate's nearest corner, so corners and rims always fit.
		"float2 q = Plate + step(float2(pw, ph) * 0.5, Plate) * (4.0 - float2(pw, ph));\n"
		"q = clamp(q, 0.02, 3.98);\n"
		"float cell = floor(rnd * 15.999); float2 cel = float2(fmod(cell, 4.0), floor(cell / 4.0));\n"
		"float2 duv = float2(cel.x * 4.0 + q.x, cel.y * 4.0 + 4.0 - q.y) / 16.0;\n"
		"float3 dm = Texture2DSampleGrad(DetailMask, DetailMaskSampler, duv, PLx / 16.0, PLy / 16.0).rgb;\n"
		"float2 db = Texture2DSampleGrad(DetailNormal, DetailNormalSampler, duv, PLx / 16.0, PLy / 16.0).rg * 2.0 - 1.0;\n"
		"float2 per = float2(5.0, 9.0);\n"
		"float2 wuv = Plate / per + float2(rnd, rnd2);\n"
		"float3 wm = Texture2DSampleGrad(Wear, WearSampler, float2(wuv.x, 1.0 - wuv.y), PLx / per, PLy / per).rgb;\n"
		"float blot = wm.g;\n"
		"float ed = min(min(pu, pw - pu), min(pv, ph - pv));\n"
		"float down = max(ph - pv, 0.0);\n"
		"float age = rnd2 * 0.8 + 0.35;\n"
		"float rim = saturate(1.0 - ed / (blot * 0.9 + 0.04)) * isp;\n"
		"float run = wm.r * exp2(-0.75 * down) * isp * age;\n"
		"run *= lerp(1.0, 0.62 * (1.0 - Up.z * Up.z), SmallCraft);\n"  // small craft: fewer runs, and none on what lies flat
		"float rust = saturate(blot * 5.0 - 3.0) * isp;\n"
		"c = lerp(c, c * float3(0.30, 0.25, 0.20), rim * 0.55 * soil);\n"
		"c = lerp(c, c * float3(0.36, 0.27, 0.19), saturate(run * 0.95) * soil);\n"
		"float rs = saturate(run * rust * 0.9 + dm.b * isp * saturate(blot * 1.2 - 0.1));\n"
		"rs = saturate(rs + rim * rim * rust * 0.7);\n"
		"c = lerp(c, float3(0.17, 0.082, 0.040), rs * 0.62 * soil);\n"
		"c = lerp(c, float3(0.03, 0.027, 0.024), dm.r * isp * 0.82);\n"
		"float chip = saturate((dm.g * 0.7 + wm.b * 0.55) * isp);\n"
		"c = lerp(c, float3(0.36, 0.34, 0.32), chip);\n"
		"float slow = Noise.Rough(p * float3(1.0, 1.0, 0.35) * 0.4 + Seed * 17.0);\n"
		"c = lerp(c, c * float3(0.42, 0.38, 0.33), saturate(slow * 2.2 - 1.28) * soil);\n"
		"float runs = saturate(Noise.Rough(p * float3(1.0, 1.0, 0.07) * 5.0) * 5.0 - 2.75) * saturate(slow * 3.5 - 1.35);\n"
		"c = lerp(c, c * float3(0.40, 0.30, 0.22), runs * 0.75 * (1.0 - isp) * soil);\n"
		"float w = edge * saturate(Noise.Rough(p * 4.5) * 4.0 - 1.5);\n"
		"c = lerp(c, EdgeColour.rgb * (1.0 + closeUp.a * 1.2), w * 0.75);\n"
		"float grease = Vertex.b * saturate(Noise.Rough(p * 4.5) * 2.0 - 0.3);\n"
		"c = lerp(c, c * float3(0.30, 0.235, 0.17), grease * 0.85);\n"
		"c += c * float3(1.0, 0.45, 0.40) * Sheen * Slant;\n"
		"bump += db * isp;\n"
		// Grain so fine that it only shows from close (SS_Fine: red and green bumps, blue how light, alpha how rough).
		"float4 fine = Texture2DSampleGrad(Fine, FineSampler, UV * 3.37, UVx * 3.37, UVy * 3.37);\n"
		"c *= lerp(1.0, fine.b * 2.0, FineOn);\n"
		"bump += (fine.rg * 2.0 - 1.0) * 0.45 * FineOn;\n"
		"bump.y = -bump.y;\n"  // both pictures have green up, Unreal wants it down
		"OutNormal = normalize(float3(bump, 1.0));\n"
		"OutRough = saturate(orm.g + (fine.a - 0.5) * 0.6 * FineOn + closeUp.b * MicroRough);\n"
		"OutMetal = saturate(max(orm.b, max(w * 0.7, chip * 0.8)));\n"
		"float heat = 1.0 - Heat;\n"
		"OutGlow = float3(1.0, 0.13, 0.015) * heat * heat * heat * saturate(slow * 4.0 - 1.2) * HotGlow;\n"
		// A wreck: soot in big patches, bare steel gone rusty and pale ash where it burnt hottest.
		"float big = Noise.Rough(p * 1.1); float small = Noise.Rough(p * 6.2);\n"
		"float soot = saturate((big + small * 0.35) * 5.0 - 2.35) * Burnt;\n"
		"float bare = soot * saturate((Noise.Rough(p * 2.6 + 9.0) + small * 0.8) * 7.0 - 6.6);\n"
		"float ash = bare * saturate(Noise.Rough(p * 14.0) * 6.0 - 3.2);\n"
		"c *= lerp(float3(1.0, 1.0, 1.0), float3(0.62, 0.57, 0.52), Burnt);\n"
		"c = lerp(c, float3(0.014, 0.012, 0.011), soot * 0.93);\n"
		"c = lerp(c, float3(0.115, 0.058, 0.034), bare * 0.8);\n"
		"c = lerp(c, float3(0.30, 0.285, 0.265), ash * 0.55);\n"
		"OutRough = max(OutRough, soot * 0.88);\n"
		"OutMetal *= 1.0 - soot;\n"
		"return saturate(c);\n");

	/** A texture coordinate set and how fast it changes on screen, by the engine's own nodes (they also work in Nanite's shading). */
	void ImperialArtCoordinates(FImperialArtCode& Code, int32 Set, const TCHAR* Name, const TCHAR* Across, const TCHAR* Up)
	{
		auto* UV = ImperialArtNode<UMaterialExpressionTextureCoordinate>(Code.Material, -1300, Code.Row);
		UV->CoordinateIndex = Set;
		Code.Add(Name, UV);
		if (Across)
		{
			auto* X = ImperialArtNode<UMaterialExpressionDDX>(Code.Material, -1000, Code.Row);
			X->Value.Connect(0, UV);
			Code.Add(Across, X);
			auto* Y = ImperialArtNode<UMaterialExpressionDDY>(Code.Material, -1000, Code.Row);
			Y->Value.Connect(0, UV);
			Code.Add(Up, Y);
		}
	}

	struct FImperialArtLook;
	UMaterial* ImperialArtSurface(FImperialArtLook& Look);
	UMaterial* ImperialArtGlowMaster(UTexture2D* Picture);
	UMaterial* ImperialArtJetMaster(UTexture2D* Fire);
	UMaterial* ImperialArtGlassMaster(UTexture2D* Pane);
	UMaterial* ImperialArtMarkMaster(UTexture2D* Marks);

	struct FImperialArtLook
	{
		FString Sheets;
		TMap<FString, UTexture2D*> Textures;
		UMaterial* Surface = nullptr;
		UMaterial* Glow = nullptr;
		UMaterial* Glass = nullptr;  // see-through panes (IS_GlassClear), made when a model has them
		UMaterial* Marks = nullptr;  // soot, oil and writing laid over the plates (SS_Marks)
		FString First = TEXT("IS_White");  // the sheet the master material starts with
		FString Wear = TEXT("IS_Wear");
		FString Detail = TEXT("IS_Detail");
		FString Fine;  // a grain sheet for close up, or none
		int32 Failures = 0;

		/** A sheet of make_sheets.py (jpg) or make_detail.py (png) by its name. */
		bool Has(const FString& Name) const
		{
			return IFileManager::Get().FileExists(*(Sheets / Name + TEXT(".png"))) || IFileManager::Get().FileExists(*(Sheets / Name + TEXT(".jpg")));
		}

		UTexture2D* Sheet(const FString& Name, bool bNormal, bool bMask)
		{
			const FString Jpg = Sheets / Name + TEXT(".jpg");
			return Import(TEXT("T_") + Name, IFileManager::Get().FileExists(*Jpg) ? Jpg : Sheets / Name + TEXT(".png"), bNormal, bMask);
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
			Task->DestinationPath = FString(ImperialArtFolder) / TEXT("Textures");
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
				UE_LOG(LogImperialArt, Error, TEXT("Cannot import %s"), *Task->Filename);
				++Failures;
				return nullptr;
			}
			Made->VirtualTextureStreaming = false;
			Made->CompressionSettings = bNormal ? TC_Normalmap : (bRough ? TC_Masks : TC_Default);
			Made->SRGB = !bNormal && !bRough;
			Made->LODGroup = bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
			Made->PostEditChange();
			Failures += ImperialArtSave(Made) ? 0 : 1;
			return Made;
		}

		UMaterialInstanceConstant* Instance(const FString& Slot, UMaterial* Master)
		{
			if (!Master)
			{
				return nullptr;
			}
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = Master;
			const FString Name = TEXT("MI_") + Slot.Replace(TEXT("@"), TEXT("_"));
			return Cast<UMaterialInstanceConstant>(Tools.CreateAsset(Name, FString(ImperialArtFolder) / TEXT("Materials"), UMaterialInstanceConstant::StaticClass(), Factory));
		}
	};

	UMaterial* ImperialArtSurface(FImperialArtLook& Look)
	{
		UMaterial* Material = ImperialArtMaster(TEXT("M_ImperialSurface"));
		if (!Material)
		{
			return nullptr;
		}
		FImperialArtCode Code(Material, TEXT("Imperial surface"), ImperialArtSurfaceCode, -1500);
		ImperialArtCoordinates(Code, 0, TEXT("UV"), TEXT("UVx"), TEXT("UVy"));
		ImperialArtCoordinates(Code, 1, TEXT("Plate"), TEXT("PLx"), TEXT("PLy"));
		ImperialArtCoordinates(Code, 2, TEXT("Size"), nullptr, nullptr);
		auto* Vertex = ImperialArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row);
		Code.Add(TEXT("Vertex"), Vertex);
		Code.Add(TEXT("Heat"), Vertex, 4);
		Code.Add(TEXT("Position"), ImperialArtNode<UMaterialExpressionLocalPosition>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Col"), Look.Sheet(Look.First + TEXT("_col"), false, false), SAMPLERTYPE_Color);
		Code.Texture(TEXT("Orm"), Look.Sheet(Look.First + TEXT("_orm"), false, true), SAMPLERTYPE_Masks);
		Code.Texture(TEXT("Nor"), Look.Sheet(Look.First + TEXT("_nor"), true, false), SAMPLERTYPE_Normal);
		Code.Texture(TEXT("DetailMask"), Look.Sheet(Look.Detail + TEXT("_msk"), false, true), SAMPLERTYPE_Masks);
		Code.Texture(TEXT("DetailNormal"), Look.Sheet(Look.Detail + TEXT("_nor"), true, false), SAMPLERTYPE_Normal);
		Code.Texture(TEXT("Wear"), Look.Sheet(Look.Wear, false, true), SAMPLERTYPE_Masks);
		Code.Texture(TEXT("Fine"), Look.Sheet(Look.Fine.IsEmpty() ? Look.Wear : Look.Fine, false, true), SAMPLERTYPE_Masks);
		Code.Scalar(TEXT("FineOn"), Look.Fine.IsEmpty() ? 0.0f : 1.0f);
		const bool bMicro = Look.Has(TEXT("IS_Micro_Paint"));  // a kit packed before the close-up sheets goes without
		Code.Texture(TEXT("Micro"), Look.Sheet(bMicro ? FString(TEXT("IS_Micro_Paint")) : Look.Wear, false, true), SAMPLERTYPE_Masks);
		Code.Scalar(TEXT("MicroRepeat"), 9.0f);
		Code.Scalar(TEXT("MicroBump"), bMicro ? 1.0f : 0.0f);
		Code.Scalar(TEXT("MicroTone"), bMicro ? 1.0f : 0.0f);
		Code.Scalar(TEXT("MicroRough"), bMicro ? 1.0f : 0.0f);
		Code.Scalar(TEXT("Soil"), 1.0f);   // how much of the weather's dirt it takes
		Code.Scalar(TEXT("Sheen"), 0.0f);  // cloth: a soft shine at a slant
		auto* Slant = ImperialArtNode<UMaterialExpressionFresnel>(Material, -1000, Code.Row);
		Slant->Exponent = 3.0f;
		Slant->BaseReflectFraction = 0.0f;
		Slant->Normal.Connect(0, ImperialArtNode<UMaterialExpressionVertexNormalWS>(Material, -1300, Code.Row));  // the pixel's own normal comes out of this very code
		Code.Add(TEXT("Slant"), Slant);
		Code.Vector(TEXT("EdgeColour"), FLinearColor(0.42f, 0.42f, 0.42f));
		Code.Add(TEXT("Up"), ImperialArtNode<UMaterialExpressionVertexNormalWS>(Material, -1000, Code.Row));
		Code.Scalar(TEXT("SmallCraft"), 0.0f);
		Code.Scalar(TEXT("Burnt"), 0.0f);  // 1: shot down and burnt out (set while the game runs)
		Code.Scalar(TEXT("Painted"), 0.0f);  // 1 yellow bars (IS_Hazard), 2 yellow lines (IS_Mark)
		Code.Scalar(TEXT("HotGlow"), 1.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Output(TEXT("OutMetal"), CMOT_Float1);
		Code.Output(TEXT("OutGlow"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutMetal"), MP_Metallic);
		ImperialArtGlow(Material, Code.Node, TEXT("OutGlow"));
		return Material;
	}

	// Kind 0 an even glow, 1 a lit room behind a pane, 2 a screen with lines of writing,
	// 3 one of the pictures of make_screens.py.
	const TCHAR* const ImperialArtGlowCode = TEXT(
		IMPERIAL_ART_NOISE
		"float3 p = Position / 100.0;\n"
		"float shade = 1.0;\n"
		"if (Kind > 2.5) {\n"
		"  OutBase = float3(0.01, 0.012, 0.015);\n"
		"  return Texture2DSample(Picture, PictureSampler, UV).rgb * Colour.rgb * Strength;\n"
		"}\n"
		"if (Kind > 1.5) {\n"
		"  float u = p.x + p.y * 0.8; float v = (p.z + p.y * 0.23) * 48.0;\n"
		"  float text = step(0.5, Noise.Value(float3(u * 60.0, floor(v) * 7.3, 1.0))) * step(frac(v), 0.5);\n"
		"  shade = text * step(0.47, Noise.Value(p * 5.0)) * 4.5 + 0.3;\n"
		"}\n"
		"else if (Kind > 0.5) { shade = saturate(Noise.Rough(p * 1.7 + Seed * 9.0) * 2.4 - 0.65) * (Vertex.r * 1.6 + 0.2); }\n"
		"OutBase = Colour.rgb * 0.3;\n"
		"return Colour.rgb * Strength * shade;\n");

	UMaterial* ImperialArtGlowMaster(UTexture2D* Picture)
	{
		UMaterial* Material = ImperialArtMaster(TEXT("M_ImperialGlow"));
		if (!Material)
		{
			return nullptr;
		}
		FImperialArtCode Code(Material, TEXT("Imperial glow"), ImperialArtGlowCode, -600);
		Code.Add(TEXT("Position"), ImperialArtNode<UMaterialExpressionLocalPosition>(Material, -1000, Code.Row));
		Code.Add(TEXT("Vertex"), ImperialArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Vector(TEXT("Colour"), FLinearColor(1.0f, 0.6f, 0.3f));
		Code.Scalar(TEXT("Strength"), 1.0f);
		Code.Scalar(TEXT("Kind"), 0.0f);
		Code.Data(TEXT("Seed"), 0, 0.5f);
		ImperialArtCoordinates(Code, 0, TEXT("UV"), nullptr, nullptr);
		Code.Texture(TEXT("Picture"), Picture, SAMPLERTYPE_Color);
		Code.Output(TEXT("OutBase"), CMOT_Float3);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutBase"), MP_BaseColor);
		ImperialArtGlow(Material, Code.Node, TEXT("return"));
		auto* Rough = ImperialArtNode<UMaterialExpressionScalarParameter>(Material, -400, 300);
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.25f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		return Material;
	}

	// The gas simulation's 64 frames (FireSim.h, Scene::Jet) in 8 x 8 cells, each melting into the next; red how hot, green the rim.
	const TCHAR* const ImperialArtJetCode = TEXT(
		"float at = frac(T * 30.0 / 64.0 + Seed) * 64.0;\n"
		"float f0 = floor(at); float f1 = fmod(f0 + 1.0, 64.0);\n"
		"float2 uv = clamp(UV, 0.004, 0.996);\n"
		"float2 a = Texture2DSample(Fire, FireSampler, (float2(fmod(f0, 8.0), floor(f0 / 8.0)) + uv) / 8.0).rg;\n"
		"float2 b = Texture2DSample(Fire, FireSampler, (float2(fmod(f1, 8.0), floor(f1 / 8.0)) + uv) / 8.0).rg;\n"
		"float2 s = lerp(a, b, at - f0);\n"
		"float r = pow(s.g, 1.8); float h = pow(s.r, 1.3); float k = pow(s.r, 4.0) * 3.0;\n"
		"return (float3(0.07, 0.42, 1.5) * r + float3(0.60, 1.15, 1.7) * h + float3(2.6, 2.4, 2.2) * k) * Power * Brightness;\n");

	UMaterial* ImperialArtJetMaster(UTexture2D* Fire)
	{
		UMaterial* Material = ImperialArtMaster(TEXT("M_ImperialJet"));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		FImperialArtCode Code(Material, TEXT("Imperial jet"), ImperialArtJetCode, -600);
		ImperialArtCoordinates(Code, 0, TEXT("UV"), nullptr, nullptr);
		Code.Add(TEXT("T"), ImperialArtNode<UMaterialExpressionTime>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Fire"), Fire, SAMPLERTYPE_Masks);
		Code.Data(TEXT("Seed"), 0, 0.0f);
		Code.Data(TEXT("Power"), 1, 1.0f);
		Code.Scalar(TEXT("Brightness"), 1.0f);
		Code.Finish();
		ImperialArtGlow(Material, Code.Node, TEXT("return"));
		return Material;
	}

	// One sheet laid once over each pane (tools/starship/marks.py, SS_Glass): red the black rim baked on the glass, green dust, blue
	// scratches, alpha chips. What is behind is dimmed by the tint and covered by the dirt; the mirror image comes on top of both.
	const TCHAR* const ImperialArtGlassCode = TEXT(
		"float4 s = Texture2DSample(Pane, PaneSampler, UV);\n"
		"float dust = saturate(s.g * Vertex.r * 0.75);\n"
		"float film = saturate(dust + s.b * 0.30 + s.a);\n"
		"OutOpacity = lerp(lerp(Tint, 1.0, film), 1.0, s.r);\n"
		"OutRough = lerp(0.03 + dust * 0.5, 0.18, s.r);\n"
		"return lerp(float3(0.40, 0.37, 0.31) * film, float3(0.012, 0.012, 0.013), s.r);\n");

	UMaterial* ImperialArtGlassMaster(UTexture2D* Pane)
	{
		UMaterial* Material = Pane ? ImperialArtMaster(TEXT("M_ImperialGlass")) : nullptr;
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_AlphaComposite;  // colour is laid on as it is, so the mirror image keeps its full strength
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		Material->bScreenSpaceReflections = true;
		FImperialArtCode Code(Material, TEXT("Imperial glass"), ImperialArtGlassCode, -600);
		ImperialArtCoordinates(Code, 0, TEXT("UV"), nullptr, nullptr);
		Code.Add(TEXT("Vertex"), ImperialArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Pane"), Pane, SAMPLERTYPE_Masks);
		Code.Scalar(TEXT("Tint"), 0.24f);
		Code.Output(TEXT("OutOpacity"), CMOT_Float1);
		Code.Output(TEXT("OutRough"), CMOT_Float1);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutOpacity"), MP_Opacity);
		return Material;
	}

	// Soot, oil, mud and stencils cut out of the plates under them (tools/starship/hull.py, lay_marks). A mask with scattered dots
	// instead of true see-through: that way they are lit like the hull, cost next to nothing and work in Nanite.
	const TCHAR* const ImperialArtMarkCode = TEXT(
		"float4 s = Texture2DSample(Marks, MarksSampler, UV);\n"
		"OutCover = s.a * Vertex.r;\n"
		"return s.rgb;\n");

	UMaterial* ImperialArtMarkMaster(UTexture2D* Marks)
	{
		UMaterial* Material = Marks ? ImperialArtMaster(TEXT("M_ImperialMarks")) : nullptr;
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Masked;
		Material->DitherOpacityMask = true;
		FImperialArtCode Code(Material, TEXT("Imperial marks"), ImperialArtMarkCode, -600);
		ImperialArtCoordinates(Code, 0, TEXT("UV"), nullptr, nullptr);
		Code.Add(TEXT("Vertex"), ImperialArtNode<UMaterialExpressionVertexColor>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Marks"), Marks, SAMPLERTYPE_Color);
		Code.Output(TEXT("OutCover"), CMOT_Float1);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutCover"), MP_OpacityMask);
		auto* Rough = ImperialArtNode<UMaterialExpressionScalarParameter>(Material, -400, 300);
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.62f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		return Material;
	}

	// What the starship's windows show while it stands on the ground (UImperialDeckSubsystem): the picture of the map taken all
	// round from the bridge, looked up by the way one looks, so near and far stay where they are. Light as it was, times the hour.
	const TCHAR* const ImperialArtOutsideCode = TEXT(
		"float3 d = -Cam;\n"
		"float3 w = d.x * AxisX.xyz + d.y * AxisY.xyz + d.z * AxisZ.xyz;\n"
		"return min(TextureCubeSampleLevel(Round, RoundSampler, w, 0).rgb, 60000.0) * Level;\n");

	bool ImperialArtOutsideMaster()
	{
		UTexture* const Sky = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/DefaultTextureCube.DefaultTextureCube"));
		UMaterial* const Material = Sky ? ImperialArtMaster(TEXT("M_StarshipOutside")) : nullptr;
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		FImperialArtCode Code(Material, TEXT("Starship outside"), ImperialArtOutsideCode, -600);
		Code.Add(TEXT("Cam"), ImperialArtNode<UMaterialExpressionCameraVectorWS>(Material, -1000, Code.Row));
		Code.Texture(TEXT("Round"), Sky, UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Sky));
		Code.Vector(TEXT("AxisX"), FLinearColor(1.0f, 0.0f, 0.0f));
		Code.Vector(TEXT("AxisY"), FLinearColor(0.0f, 1.0f, 0.0f));
		Code.Vector(TEXT("AxisZ"), FLinearColor(0.0f, 0.0f, 1.0f));
		Code.Scalar(TEXT("Level"), 1.0f);
		Code.Finish();
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_EmissiveColor);
		return ImperialArtFinish(Material);
	}

	// The sea of cloud under the starship in flight: heaps of three sizes that slide past, lit by the game's own sun. The sheet is
	// 20 km wide and reads its place from the plane's coordinates, so far places stay sharp.
	const TCHAR* const ImperialArtCloudCode = TEXT(IMPERIAL_ART_NOISE
		"float2 p = UV * 20000.0 + float2(0.0, -Speed * T);\n"
		"float h[3];\n"
		"for (int k = 0; k < 3; ++k) {\n"
		"  float2 q = p + float2(k == 1 ? 12.0 : 0.0, k == 2 ? 12.0 : 0.0);\n"
		"  float a = Noise.Value(float3(q / 620.0, T * 0.004));\n"
		"  float b = 1.0 - abs(Noise.Value(float3(q / 190.0, T * 0.01 + 7.0)) * 2.0 - 1.0);\n"
		"  float c = 1.0 - abs(Noise.Value(float3(q / 61.0, T * 0.02 + 3.0)) * 2.0 - 1.0);\n"
		"  float e = Noise.Value(float3(q / 17.0, T * 0.03));\n"
		"  h[k] = a * 150.0 + b * a * 70.0 + c * a * 22.0 + e * 4.0;\n"
		"}\n"
		"OutNormal = normalize(float3(h[0] - h[1], h[0] - h[2], 14.0));\n"
		"float deep = saturate(h[0] / 190.0);\n"
		"return lerp(float3(0.42, 0.47, 0.55), float3(0.88, 0.89, 0.90), smoothstep(0.15, 0.75, deep));\n");

	bool ImperialArtCloudMaster()
	{
		UMaterial* const Material = ImperialArtMaster(TEXT("M_StarshipClouds"));
		if (!Material)
		{
			return false;
		}
		FImperialArtCode Code(Material, TEXT("Starship clouds"), ImperialArtCloudCode, -600);
		ImperialArtCoordinates(Code, 0, TEXT("UV"), nullptr, nullptr);
		Code.Add(TEXT("T"), ImperialArtNode<UMaterialExpressionTime>(Material, -1000, Code.Row));
		Code.Scalar(TEXT("Speed"), 45.0f);
		Code.Output(TEXT("OutNormal"), CMOT_Float3);
		Code.Finish();
		auto* const Rough = ImperialArtNode<UMaterialExpressionScalarParameter>(Material, -400, 300);
		Rough->ParameterName = TEXT("Rough");
		Rough->DefaultValue = 1.0f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Code.Node, TEXT("OutNormal"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		return ImperialArtFinish(Material);
	}

	UMaterialInstanceConstant* ImperialArtSlot(FImperialArtLook& Look, const FString& Slot)
	{
		if (Slot == TEXT("IS_GlassClear") || Slot == TEXT("SS_Marks"))
		{
			UMaterialInstanceConstant* const Out = Look.Instance(Slot, Slot == TEXT("SS_Marks") ? Look.Marks : Look.Glass);
			if (Out)
			{
				UMaterialEditingLibrary::UpdateMaterialInstance(Out);
				Look.Failures += ImperialArtSave(Out) ? 0 : 1;
			}
			return Out;
		}
		struct FGlow
		{
			const TCHAR* Slot;
			FLinearColor Colour;
			float Strength;
			float Kind;
		};
		// The preview's lamps (scene.py, LIT) at a third of their strength: a first guess, to be tuned in the first pictures.
		static const FGlow Glows[] = {
			{TEXT("IS_Lit"), FLinearColor(1.0f, 0.50f, 0.15f), 1.0f, 1.0f},
			{TEXT("IS_LitBig"), FLinearColor(1.0f, 0.42f, 0.10f), 0.6f, 1.0f},
			{TEXT("IS_Cyan"), FLinearColor(0.25f, 0.80f, 1.0f), 1.6f, 0.0f},
			{TEXT("IS_Red"), FLinearColor(1.0f, 0.10f, 0.02f), 3.0f, 0.0f},
			{TEXT("IS_Hot"), FLinearColor(1.0f, 0.22f, 0.04f), 1.6f, 0.0f},
			{TEXT("IS_Jet"), FLinearColor(0.42f, 0.80f, 1.0f), 8.0f, 0.0f},
			{TEXT("IS_Plasma"), FLinearColor(0.02f, 0.17f, 1.0f), 1.2f, 0.0f},
			{TEXT("IS_Void"), FLinearColor(0.22f, 0.36f, 1.0f), 0.5f, 0.0f},
			{TEXT("IS_JetRim"), FLinearColor(0.30f, 0.65f, 1.0f), 1.6f, 0.0f},
			{TEXT("IS_Screen"), FLinearColor(0.16f, 0.55f, 0.80f), 0.5f, 2.0f},
			{TEXT("IS_Display"), FLinearColor(1.0f, 1.0f, 1.0f), 0.5f, 3.0f},
		};
		for (const FGlow& G : Glows)
		{
			if (Slot == G.Slot)
			{
				UMaterialInstanceConstant* const Out = Look.Instance(Slot, Look.Glow);
				if (Out)
				{
					UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Out, TEXT("Colour"), G.Colour);
					UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Strength"), G.Strength);
					UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Kind"), G.Kind);
					UMaterialEditingLibrary::UpdateMaterialInstance(Out);
					Look.Failures += ImperialArtSave(Out) ? 0 : 1;
				}
				return Out;
			}
		}
		if (Slot == TEXT("IS_Glass"))  // dark panes: a lamp that is off, smooth
		{
			UMaterialInstanceConstant* const Out = Look.Instance(Slot, Look.Glow);
			if (Out)
			{
				UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Out, TEXT("Colour"), FLinearColor(0.04f, 0.053f, 0.067f));
				UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Strength"), 0.0f);
				UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Roughness"), 0.06f);
				UMaterialEditingLibrary::UpdateMaterialInstance(Out);
				Look.Failures += ImperialArtSave(Out) ? 0 : 1;
			}
			return Out;
		}
		const bool bHazard = Slot == TEXT("IS_Hazard");
		const bool bMark = Slot == TEXT("IS_Mark");
		const FString Sheet = bHazard ? TEXT("IS_Dark") : (bMark ? TEXT("IS_Floor") : *Slot);
		UTexture2D* const Col = Look.Sheet(Sheet + TEXT("_col"), false, false);
		UTexture2D* const Orm = Look.Sheet(Sheet + TEXT("_orm"), false, true);
		UTexture2D* const Nor = Look.Sheet(Sheet + TEXT("_nor"), true, false);
		UMaterialInstanceConstant* const Out = Col && Orm && Nor ? Look.Instance(Slot, Look.Surface) : nullptr;
		if (!Out)
		{
			return nullptr;
		}
		UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Col"), Col);
		UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Orm"), Orm);
		UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Nor"), Nor);
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Painted"), bHazard ? 1.0f : (bMark ? 2.0f : 0.0f));
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("SmallCraft"), Slot.StartsWith(TEXT("CS_")) ? 1.0f : 0.0f);
		struct FMicro
		{
			const TCHAR* Slot;
			const TCHAR* Sheet;
			float Repeat;
			float Bump;
			float Tone;
			float Rough;
			float Soil;
			float Sheen;
		};
		// tools/imperial/scene.py, MICRO: the close-up sheet of every slot. The last one is for all others (painted plate).
		static const FMicro Micros[] = {
			{TEXT("IS_Steel"), TEXT("Cast"), 14.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f},
			{TEXT("IS_Dark"), TEXT("Cast"), 12.0f, 0.6f, 0.7f, 0.7f, 1.0f, 0.0f},
			{TEXT("IS_Deck"), TEXT("Cast"), 9.0f, 0.7f, 0.7f, 0.7f, 1.0f, 0.0f},
			{TEXT("IS_Bronze"), TEXT("Cast"), 14.0f, 0.7f, 0.8f, 0.8f, 1.0f, 0.0f},
			{TEXT("IS_Gold"), TEXT("Brushed"), 12.0f, 0.8f, 0.7f, 0.9f, 1.0f, 0.0f},
			{TEXT("IS_Cloth"), TEXT("Weave"), 5.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.2f},
			{TEXT("IS_ClothGold"), TEXT("Weave"), 6.0f, 1.0f, 1.2f, 1.0f, 0.0f, 0.0f},
			{TEXT("IS_Leather"), TEXT("Leather"), 3.0f, 1.0f, 1.0f, 1.0f, 0.3f, 0.0f},
			{TEXT("IS_LeatherRed"), TEXT("Leather"), 3.0f, 1.0f, 1.0f, 1.0f, 0.3f, 0.0f},
			{TEXT("IS_EmblemCloth"), TEXT("Weave"), 4.0f, 0.8f, 0.8f, 1.0f, 0.0f, 0.6f},
			{TEXT(""), TEXT("Paint"), 9.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f},
		};
		const FMicro* Micro = Micros;
		while (*Micro->Slot && Sheet != Micro->Slot)
		{
			++Micro;
		}
		const FString NearName = FString(TEXT("IS_Micro_")) + Micro->Sheet;
		if (UTexture2D* const Near = Look.Has(NearName) ? Look.Sheet(NearName, false, true) : nullptr)
		{
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Out, TEXT("Micro"), Near);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("MicroRepeat"), Micro->Repeat);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("MicroBump"), Micro->Bump);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("MicroTone"), Micro->Tone);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("MicroRough"), Micro->Rough);
		}
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Soil"), Micro->Soil);
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Out, TEXT("Sheen"), Micro->Sheen);
		const FLinearColor Edge = Slot == TEXT("IS_White") || Slot == TEXT("CS_White") ? FLinearColor(0.33f, 0.30f, 0.27f)
			: Slot == TEXT("IS_Gold")                      ? FLinearColor(0.80f, 0.63f, 0.33f)
			: Slot == TEXT("IS_Bronze")                    ? FLinearColor(0.70f, 0.50f, 0.24f)
			: Slot == TEXT("SS_Bronze")                    ? FLinearColor(0.62f, 0.40f, 0.24f)
			: Slot == TEXT("SS_Concrete")                  ? FLinearColor(0.50f, 0.48f, 0.44f)
														   : FLinearColor(0.42f, 0.42f, 0.42f);
		UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Out, TEXT("EdgeColour"), Edge);
		UMaterialEditingLibrary::UpdateMaterialInstance(Out);
		Look.Failures += ImperialArtSave(Out) ? 0 : 1;
		return Out;
	}

	/** Compiles a master and says what is wrong with it, if anything is. */
	bool ImperialArtFinish(UMaterial* Material)
	{
		UMaterialEditingLibrary::RecompileMaterial(Material);
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		bool bErrors = false;
		if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			for (const FString& Problem : Resource->GetCompileErrors())
			{
				UE_LOG(LogImperialArt, Error, TEXT("%s: %s"), *Material->GetName(), *Problem);
				bErrors = true;
			}
		}
		return ImperialArtSave(Material) && !bErrors;
	}

	UStaticMesh* ImperialArtNewMesh(const FString& Name, int32 Levels)
	{
		UPackage* const Package = CreatePackage(*(FString(ImperialArtFolder) / TEXT("Meshes") / Name));
		UStaticMesh* const Mesh = NewObject<UStaticMesh>(Package, FName(*Name), RF_Public | RF_Standalone);
		Mesh->InitResources();
		Mesh->SetLightingGuid();
		Mesh->SetNumSourceModels(Levels);
		Mesh->bAutoComputeLODScreenSize = false;
		return Mesh;
	}

	void ImperialArtBuildSettings(FStaticMeshSourceModel& Model, float Screen)
	{
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = false;  // ours follow the plates
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.BuildSettings.bRemoveDegenerates = true;
		Model.BuildSettings.bUseFullPrecisionUVs = true;  // metres along a plate
		Model.ScreenSize = Screen;
	}

	bool ImperialArtMesh(FImperialArtLook& Look, const FString& Name, int32 Levels, const FString& Folder, TMap<FString, UMaterialInstanceConstant*>& Made)
	{
		UStaticMesh* const Mesh = ImperialArtNewMesh(Name, Levels);
		constexpr float Screen[] = {1.0f, 0.14f, 0.04f};
		for (int32 Lod = 0; Lod < Levels; ++Lod)
		{
			TArray<FImperialArtPart> Parts;
			TArray<FString> Names;
			if (!ImperialArtLoadGlb(Folder / FString::Printf(TEXT("%s_LOD%d.glb"), *Name, Lod), Parts, Names))
			{
				UE_LOG(LogImperialArt, Error, TEXT("Cannot read %s, detail level %d"), *Name, Lod);
				++Look.Failures;
				return false;
			}
			for (const FString& Slot : Names)
			{
				if (UMaterial* Lamp = LampArt::IsLamp(Slot) ? LampArt::Material() : nullptr)
				{
					if (Mesh->GetMaterialIndex(FName(*Slot)) == INDEX_NONE)
					{
						Mesh->GetStaticMaterials().Add(FStaticMaterial(Lamp, FName(*Slot), FName(*Slot)));
					}
					continue;
				}
				if (!Made.Contains(Slot))
				{
					Made.Add(Slot, ImperialArtSlot(Look, Slot));
					if (!Made[Slot])
					{
						UE_LOG(LogImperialArt, Error, TEXT("No material for slot %s"), *Slot);
						++Look.Failures;
					}
				}
				if (Mesh->GetMaterialIndex(FName(*Slot)) == INDEX_NONE)
				{
					Mesh->GetStaticMaterials().Add(FStaticMaterial(Made[Slot], FName(*Slot), FName(*Slot)));
				}
			}
			ImperialArtBuildSettings(Mesh->GetSourceModel(Lod), Screen[Lod]);
			Mesh->GetSourceModel(Lod).BuildSettings.bUseFullPrecisionUVs = Names.ContainsByPredicate([](const FString& Slot) { return LampArt::IsLamp(Slot); });
			ImperialArtFill(*Mesh->CreateMeshDescription(Lod), Parts, Names);
			Mesh->CommitMeshDescription(Lod);
		}
		Mesh->NaniteSettings.bEnabled = Levels == 1 && Mesh->GetMaterialIndex(TEXT("IS_GlassClear")) == INDEX_NONE;  // Nanite can't draw what is seen through
		Mesh->Build(true);
		Mesh->PostEditChange();
		Look.Failures += ImperialArtSave(Mesh) ? 0 : 1;
		Mesh->ClearFlags(RF_Standalone | RF_Public);  // on disk now: let it go
		return true;
	}

	/** One metre square, the nozzle at its near edge (y 0) and the fire running out along +y. */
	bool ImperialArtJetCard(FImperialArtLook& Look, UMaterialInterface* Jet)
	{
		UStaticMesh* const Mesh = ImperialArtNewMesh(TEXT("IS_JetCard"), 1);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Jet, TEXT("Jet"), TEXT("Jet")));
		ImperialArtBuildSettings(Mesh->GetSourceModel(0), 1.0f);
		FMeshDescription& Out = *Mesh->CreateMeshDescription(0);
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Jet");
		TArray<FVertexInstanceID> Corners;
		for (const FVector2f& P : {FVector2f(-50.0f, 0.0f), FVector2f(50.0f, 0.0f), FVector2f(50.0f, 100.0f), FVector2f(-50.0f, 100.0f)})
		{
			const FVertexID Vertex = Out.CreateVertex();
			Attributes.GetVertexPositions()[Vertex] = FVector3f(P.X, P.Y, 0.0f);
			const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
			Attributes.GetVertexInstanceNormals()[Corner] = FVector3f::UpVector;
			Attributes.GetVertexInstanceTangents()[Corner] = FVector3f::ForwardVector;
			Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
			Attributes.GetVertexInstanceColors()[Corner] = FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
			Attributes.GetVertexInstanceUVs().Set(Corner, 0, FVector2f(P.X / 100.0f + 0.5f, 1.0f - P.Y / 100.0f));
			Corners.Add(Corner);
		}
		Out.CreateTriangle(Group, {Corners[0], Corners[2], Corners[1]});
		Out.CreateTriangle(Group, {Corners[0], Corners[3], Corners[2]});
		Mesh->CommitMeshDescription(0);
		Mesh->NaniteSettings.bEnabled = false;
		Mesh->Build(true);
		Mesh->PostEditChange();
		return ImperialArtSave(Mesh);
	}
}

UImperialArtCommandlet::UImperialArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UImperialArtCommandlet::Main(const FString& Params)
{
	FString Kit;
	if (!FParse::Value(*Params, TEXT("kit="), Kit) || !IFileManager::Get().DirectoryExists(*(Kit / TEXT("models"))) || !IFileManager::Get().DirectoryExists(*(Kit / TEXT("tex"))))
	{
		UE_LOG(LogImperialArt, Error, TEXT("Needs -kit=<folder with models/ and tex/> (imperial_ship_kit.tar.xz unpacked)"));
		return 1;
	}
	Kit = FPaths::ConvertRelativePathToFull(Kit);
	FString Name = TEXT("imperial_cruiser");
	FParse::Value(*Params, TEXT("ship="), Name);
	FParse::Value(*Params, TEXT("folder="), ImperialArtFolder);
	if (!ImperialArtFolder.StartsWith(TEXT("/Game/Rim3D/Generated/")) || ImperialArtFolder.Len() < 24)  // it is emptied below
	{
		UE_LOG(LogImperialArt, Error, TEXT("-folder= must be a folder of its own under /Game/Rim3D/Generated/, not %s"), *ImperialArtFolder);
		return 1;
	}
	FString Text;
	TSharedPtr<FJsonObject> Ship;
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/ships"), Name + TEXT(".json")));
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Ship) || !Ship.IsValid())
	{
		UE_LOG(LogImperialArt, Error, TEXT("Cannot read %s"), *File);
		return 1;
	}
	const double Start = FPlatformTime::Seconds();
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(ImperialArtFolder), false, true);

	FImperialArtLook Look;
	Look.Sheets = Kit / TEXT("tex");
	FParse::Value(*Params, TEXT("first="), Look.First);
	FParse::Value(*Params, TEXT("wear="), Look.Wear);
	FParse::Value(*Params, TEXT("detail="), Look.Detail);
	FParse::Value(*Params, TEXT("fine="), Look.Fine);
	UTexture2D* const Fire = Look.Sheet(TEXT("IS_Jet"), false, true);
	UTexture2D* const Screens = IFileManager::Get().FileExists(*(Look.Sheets / TEXT("IS_Display.jpg"))) || IFileManager::Get().FileExists(*(Look.Sheets / TEXT("IS_Display.png")))
		? Look.Sheet(TEXT("IS_Display"), false, false)
		: Look.Sheet(Look.First + TEXT("_col"), false, false);  // a ship without pictured screens
	for (const FString& Needed : {Look.First + TEXT("_col"), Look.First + TEXT("_orm"), Look.First + TEXT("_nor"), Look.Detail + TEXT("_msk"), Look.Detail + TEXT("_nor"), Look.Wear})
	{
		if (!Look.Sheet(Needed, Needed.EndsWith(TEXT("_nor")), !Needed.EndsWith(TEXT("_nor")) && !Needed.EndsWith(TEXT("_col"))))
		{
			return 1;
		}
	}
	if (!Fire || !Screens)
	{
		return 1;
	}
	Look.Surface = ImperialArtSurface(Look);
	Look.Glow = ImperialArtGlowMaster(Screens);
	if (IFileManager::Get().FileExists(*(Look.Sheets / TEXT("SS_Glass.png"))))
	{
		Look.Glass = ImperialArtGlassMaster(Look.Sheet(TEXT("SS_Glass"), false, true));
		Look.Failures += Look.Glass && ImperialArtFinish(Look.Glass) ? 0 : 1;
	}
	if (IFileManager::Get().FileExists(*(Look.Sheets / TEXT("SS_Marks.png"))))
	{
		Look.Marks = ImperialArtMarkMaster(Look.Sheet(TEXT("SS_Marks"), false, false));
		Look.Failures += Look.Marks && ImperialArtFinish(Look.Marks) ? 0 : 1;
	}
	if (Look.Glass)
	{
		Look.Failures += ImperialArtOutsideMaster() ? 0 : 1;  // the ship with real windows is the one that goes places
		Look.Failures += ImperialArtCloudMaster() ? 0 : 1;
	}
	UMaterial* const Jet = ImperialArtJetMaster(Fire);
	for (UMaterial* Master : {Look.Surface, Look.Glow, Jet})
	{
		if (!Master)
		{
			return 1;
		}
		Look.Failures += ImperialArtFinish(Master) ? 0 : 1;
	}
	Look.Failures += ImperialArtJetCard(Look, Jet) ? 0 : 1;

	TMap<FString, UMaterialInstanceConstant*> Made;
	int32 Meshes = 0;
	for (const auto& Pair : Ship->GetObjectField(TEXT("models"))->Values)
	{
		const int32 Levels = Pair.Value->AsObject()->GetArrayField(TEXT("triangles")).Num();
		Meshes += ImperialArtMesh(Look, FString(Pair.Key), Levels, Kit / TEXT("models"), Made) ? 1 : 0;
	}
	UE_LOG(LogImperialArt, Display, TEXT("%s: %d meshes, %d materials, %d textures in %.0f s, %d failures"), *Name, Meshes, Made.Num(), Look.Textures.Num(),
		FPlatformTime::Seconds() - Start, Look.Failures);
	return Look.Failures == 0 && Meshes > 0 ? 0 : 1;
}
