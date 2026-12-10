#include "BlastArtCommandlet.h"

#include "Async/ParallelFor.h"
#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "MaterialShared.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "BlastFlipbooks.h"
#include "FireSim.h"
#include "BlastFxData.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlastArt, Log, All);

namespace
{
	constexpr int32 BlastArtFlipbookSize = 4096;  // 512 px a frame (sneed 2026-11-22: 256 px read as low pixel up close)
	constexpr int32 BlastArtScorchSize = 1024;

	template <typename T>
	T* BlastArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	bool BlastArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogBlastArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** True if the asset should be made: it is not there, or -force (then its file is deleted first). */
	bool BlastArtWanted(const TCHAR* Name, bool bForce)
	{
		const FString Package = FString(BlastFxData::Folder) / Name;
		if (!FPackageName::DoesPackageExist(Package))
		{
			return true;
		}
		if (!bForce)
		{
			UE_LOG(LogBlastArt, Display, TEXT("%s is there already (-force makes it again)"), *Package);
			return false;
		}
		const FString File = FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension());
		IFileManager::Get().Delete(*File, false, true);
		return true;
	}

	UTexture2D* BlastArtLoadTexture(const TCHAR* Name)
	{
		return LoadObject<UTexture2D>(nullptr, *(FString(BlastFxData::Folder) / Name + TEXT(".") + Name));
	}

	/** Saves a sheet as a texture: B = depth, G = light, R = heat, A = opacity (BGRA bytes). */
	UTexture2D* BlastArtTexture(const TCHAR* Name, const blastfx::Image& Image)
	{
		const int32 Size = Image.Size;
		TArray<uint8> Bgra;
		Bgra.SetNumUninitialized(Size * Size * 4);
		const auto Byte = [](float Value) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Value * 255.0f), 0, 255)); };
		for (int32 I = 0; I < Size * Size; ++I)
		{
			const blastfx::Pixel& P = Image.Pixels[I];
			Bgra[I * 4 + 0] = Byte(P.Depth);
			Bgra[I * 4 + 1] = Byte(P.Light);
			Bgra[I * 4 + 2] = Byte(P.Heat);
			Bgra[I * 4 + 3] = Byte(P.Opacity);
		}
		UPackage* Package = CreatePackage(*(FString(BlastFxData::Folder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, Bgra.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_Effects;
		// Always the full picture: the streamer judged a 1 m plane scaled up many times by its own size and kept a small mip,
		// so close blasts were blurry.
		Texture->NeverStream = true;
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->PostEditChange();
		return BlastArtSave(Texture) ? Texture : nullptr;
	}

	UTexture2D* BlastArtFlipbook(const TCHAR* Name, blastfx::Kind What, uint32 Seed, bool bForce, int32& Failures)
	{
		if (!BlastArtWanted(Name, bForce))
		{
			return BlastArtLoadTexture(Name);
		}
		blastfx::Image Image;
		Image.Size = BlastArtFlipbookSize;
		Image.Pixels.assign(static_cast<size_t>(BlastArtFlipbookSize) * BlastArtFlipbookSize, blastfx::Pixel{});
		UE_LOG(LogBlastArt, Display, TEXT("Drawing %s (64 frames)..."), Name);
		// Each frame writes only its own cell.
		ParallelFor(blastfx::kFrames * blastfx::kFrames, [&Image, What, Seed](int32 Frame) { blastfx::RenderFrame(Image, What, Frame, Seed); });
		UTexture2D* Texture = BlastArtTexture(Name, Image);
		Failures += Texture ? 0 : 1;
		return Texture;
	}

	/** A flipbook from the fire simulation (FireSim.h): the flame (T_BlastFlame) or the fireball (T_BlastFire). */
	UTexture2D* BlastArtSimFlipbook(const TCHAR* Name, firesim::Scene What, bool bForce, int32& Failures)
	{
		if (!BlastArtWanted(Name, bForce))
		{
			return BlastArtLoadTexture(Name);
		}
		UE_LOG(LogBlastArt, Display, TEXT("Simulating %s (a real gas and fire simulation, 64 frames, about a minute)..."), Name);
		const blastfx::Image Image = firesim::MakeFlipbook(BlastArtFlipbookSize, What);
		UTexture2D* Texture = BlastArtTexture(Name, Image);
		Failures += Texture ? 0 : 1;
		return Texture;
	}

	/**
	 * A flipbook from a real fire or smoke render (sneed 2026-12-10: "fix everything in the game that lacks realism"): a
	 * sheet of frames downloaded by tools/fx_textures.py (assets/fx_textures.json "flipbooks", CC0 Houdini renders) turned
	 * into the game's layout (8 x 8 frames of 512 px, R heat, G light, B depth, A opacity) so every material and sprite that
	 * used the drawn ones uses it unchanged. Fire: heat from how bright the render glows (its own colour follows the same
	 * black-body ramp), opacity from its alpha (or its glow where it has none). Smoke: light from its shading, opacity from
	 * its alpha. Its frames are spread over the 64 (or looped, `loop`). Null when the sheet is not there.
	 */
	UTexture2D* BlastArtRealFlipbook(const TCHAR* Name, int32& Failures)
	{
		const FString ListFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/fx_textures.json"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *ListFile))
		{
			return nullptr;
		}
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return nullptr;
		}
		const TSharedPtr<FJsonObject>* Books = nullptr;
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		if (!Root->TryGetObjectField(TEXT("flipbooks"), Books) || !(*Books)->TryGetObjectField(Name, Entry))
		{
			return nullptr;
		}
		const TSharedPtr<FJsonObject>& Book = *Entry;
		const FString File = FPaths::ProjectContentDir() / TEXT("ThirdParty/FxFlipbooks") / Book->GetStringField(TEXT("saveAs"));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			UE_LOG(LogBlastArt, Display, TEXT("%s: no real render at %s (run tools/fx_textures.py), drawn instead"), Name, *File);
			return nullptr;
		}
		IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat Format = Wrappers.DetectImageFormat(Bytes.GetData(), Bytes.Num());
		TSharedPtr<IImageWrapper> Wrapper = Wrappers.CreateImageWrapper(Format == EImageFormat::Invalid ? EImageFormat::TGA : Format);
		TArray<uint8> Src;
		if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Wrapper->GetRaw(ERGBFormat::RGBA, 8, Src))
		{
			UE_LOG(LogBlastArt, Warning, TEXT("%s: could not read %s"), Name, *File);
			return nullptr;
		}
		BlastArtWanted(Name, true);  // the old one's file goes (as -force does), made again from the render below
		const int32 W = Wrapper->GetWidth();
		const int32 H = Wrapper->GetHeight();
		const int32 Cols = FMath::Max(1, static_cast<int32>(Book->GetNumberField(TEXT("cols"))));
		const int32 Rows = FMath::Max(1, static_cast<int32>(Book->GetNumberField(TEXT("rows"))));
		int32 Frames = Cols * Rows;
		Book->TryGetNumberField(TEXT("frames"), Frames);
		Frames = FMath::Clamp(Frames, 1, Cols * Rows);
		const bool bFire = Book->GetStringField(TEXT("kind")) != TEXT("smoke");
		bool bLoop = false;
		Book->TryGetBoolField(TEXT("loop"), bLoop);
		bool bHasAlpha = false;
		for (int32 I = 3; I < Src.Num() && !bHasAlpha; I += 4 * 97)
		{
			bHasAlpha = Src[I] < 250;
		}
		const int32 CellW = W / Cols;
		const int32 CellH = H / Rows;
		UE_LOG(LogBlastArt, Display, TEXT("%s from the render %s: %dx%d, %d x %d frames (%d used), %s, alpha %d"), Name, *File, W, H, Cols, Rows, Frames, bFire ? TEXT("fire") : TEXT("smoke"), bHasAlpha ? 1 : 0);
		static float Linear[256];
		for (int32 I = 0; I < 256; ++I)
		{
			const float C = I / 255.0f;
			Linear[I] = C <= 0.04045f ? C / 12.92f : FMath::Pow((C + 0.055f) / 1.055f, 2.4f);
		}
		blastfx::Image Image;
		Image.Size = BlastArtFlipbookSize;
		Image.Pixels.assign(static_cast<size_t>(BlastArtFlipbookSize) * BlastArtFlipbookSize, blastfx::Pixel{});
		const int32 Cell = BlastArtFlipbookSize / blastfx::kFrames;
		const auto Fetch = [&](int32 Frame, float U, float V, float Out[4])
		{
			// Bilinear in the source frame's cell; outside it, nothing.
			const int32 Cx = (Frame % Cols) * CellW;
			const int32 Cy = (Frame / Cols) * CellH;
			const float X = U * CellW - 0.5f;
			const float Y = V * CellH - 0.5f;
			const int32 X0 = FMath::FloorToInt32(X);
			const int32 Y0 = FMath::FloorToInt32(Y);
			const float Fx = X - X0;
			const float Fy = Y - Y0;
			Out[0] = Out[1] = Out[2] = Out[3] = 0.0f;
			for (int32 J = 0; J < 2; ++J)
			{
				for (int32 I = 0; I < 2; ++I)
				{
					const int32 Px = FMath::Clamp(X0 + I, 0, CellW - 1) + Cx;
					const int32 Py = FMath::Clamp(Y0 + J, 0, CellH - 1) + Cy;
					const float Wt = (I ? Fx : 1.0f - Fx) * (J ? Fy : 1.0f - Fy);
					const uint8* P = &Src[(static_cast<size_t>(Py) * W + Px) * 4];
					Out[0] += Linear[P[0]] * Wt;
					Out[1] += Linear[P[1]] * Wt;
					Out[2] += Linear[P[2]] * Wt;
					Out[3] += P[3] / 255.0f * Wt;
				}
			}
		};
		ParallelFor(blastfx::kFrames * blastfx::kFrames, [&](int32 Frame)
		{
			// The source frame for this one: spread over the 64, blended between two neighbours.
			const float At = bLoop ? FMath::Fmod(static_cast<float>(Frame), static_cast<float>(Frames)) : static_cast<float>(Frame) * (Frames - 1) / 63.0f;
			const int32 F0 = FMath::Clamp(FMath::FloorToInt32(At), 0, Frames - 1);
			const int32 F1 = FMath::Min(F0 + 1, Frames - 1);
			const float Mix = At - F0;
			const int32 Ox = (Frame % blastfx::kFrames) * Cell;
			const int32 Oy = (Frame / blastfx::kFrames) * Cell;
			// Square cells: a tall source frame keeps its shape, centred left to right, standing on the bottom.
			const float Aspect = static_cast<float>(CellW) / static_cast<float>(FMath::Max(1, CellH));
			for (int32 Y = 0; Y < Cell; ++Y)
			{
				for (int32 X = 0; X < Cell; ++X)
				{
					float U = (X + 0.5f) / Cell;
					float V = (Y + 0.5f) / Cell;
					if (Aspect < 1.0f)
					{
						U = (U - 0.5f) / Aspect + 0.5f;
					}
					else if (Aspect > 1.0f)
					{
						V = 1.0f - (1.0f - V) * Aspect;
					}
					blastfx::Pixel& Px = Image.At(Ox + X, Oy + Y);
					if (U < 0.0f || U > 1.0f || V < 0.0f || V > 1.0f)
					{
						continue;
					}
					float A[4];
					float B[4];
					Fetch(F0, U, V, A);
					Fetch(F1, U, V, B);
					float C[4];
					for (int32 K = 0; K < 4; ++K)
					{
						C[K] = FMath::Lerp(A[K], B[K], Mix);
					}
					const float Glow = FMath::Max3(C[0], C[1], C[2]);
					const float Lum = 0.2126f * C[0] + 0.7152f * C[1] + 0.0722f * C[2];
					if (bFire)
					{
						const float Alpha = bHasAlpha ? C[3] : FMath::Clamp(Glow * 2.5f, 0.0f, 1.0f);
						// The heat is how bright it glows: the flames are stored premultiplied (their colour fades with their
						// alpha) and the fireball straight with dark smoke in it, and in both the glow itself is right.
						const float Hot = Glow;
						Px.Heat = FMath::Clamp(FMath::Pow(Hot, 0.55f), 0.0f, 1.0f);
						Px.Light = FMath::Clamp(FMath::Pow(Lum, 0.45f), 0.0f, 1.0f);
						Px.Depth = 0.5f;
						Px.Opacity = Alpha;
					}
					else
					{
						const float Alpha = bHasAlpha ? C[3] : FMath::Clamp(Lum * 3.0f, 0.0f, 1.0f);
						const float Lit = Lum;  // stored straight (its colour does not fade with its alpha)
						Px.Heat = 0.0f;
						Px.Light = FMath::Clamp(FMath::Pow(Lit, 0.45f), 0.0f, 1.0f);
						Px.Depth = Px.Light;
						Px.Opacity = Alpha;
					}
				}
			}
		});
		UTexture2D* Texture = BlastArtTexture(Name, Image);
		Failures += Texture ? 0 : 1;
		return Texture;
	}

	UMaterial* BlastArtNewMaterial(IAssetTools& Tools, const TCHAR* Name, int32& Failures)
	{
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, BlastFxData::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogBlastArt, Error, TEXT("Could not create %s/%s"), BlastFxData::Folder, Name);
			++Failures;
		}
		return Material;
	}

	UMaterialExpressionCustom* BlastArtCustom(UMaterial* Material, const TCHAR* Description, ECustomMaterialOutputType Type, const TCHAR* Code, int32 X, int32 Y)
	{
		auto* Custom = BlastArtNode<UMaterialExpressionCustom>(Material, X, Y);
		Custom->Description = Description;
		Custom->OutputType = Type;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	void BlastArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	UMaterialExpression* BlastArtData(UMaterial* Material, int32 Index, float Default, int32 X, int32 Y)
	{
		auto* Node = BlastArtNode<UMaterialExpressionPerInstanceCustomData>(Material, X, Y);
		Node->DataIndex = Index;
		Node->ConstDefaultValue = Default;
		return Node;
	}

	UMaterialExpression* BlastArtTextureObject(UMaterial* Material, UTexture2D* Texture, int32 X, int32 Y)
	{
		auto* Node = BlastArtNode<UMaterialExpressionTextureObject>(Material, X, Y);
		Node->Texture = Texture;
		Node->SamplerType = SAMPLERTYPE_LinearColor;
		return Node;
	}

	/**
	 * Emissive through the inverse of the camera's exposure, so a glow of 1 reads as bright white whether the camera is set
	 * for noon (EV 15, where an emissive of 40 was invisible: PC round 2) or night. As M_BuildingGhost does it.
	 */
	void BlastArtUnexposedEmissive(UMaterial* Material, UMaterialExpression* Glow, int32 X, int32 Y)
	{
		auto* Unexposed = BlastArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, X, Y);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
	}

	bool BlastArtFinish(UMaterial* Material)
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
				UE_LOG(LogBlastArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return BlastArtSave(Material) && !bErrors;
	}

	// The flipbook frame at Frame, blended with the next; Flip mirrors the picture (bit 1 left-right, bit 2 up-down).
	const TCHAR* const BlastArtSampleCode = TEXT(
		"float2 uv = UV;\n"
		"float fl = round(Flip);\n"
		"if (fmod(fl, 2.0) >= 1.0) { uv.x = 1.0 - uv.x; }\n"
		"if (fl >= 2.0) { uv.y = 1.0 - uv.y; }\n"
		"float f = clamp(Frame, 0.0, 62.999);\n"
		"float i0 = floor(f);\n"
		"float i1 = i0 + 1.0;\n"
		"float2 c0 = float2(fmod(i0, 8.0), floor(i0 / 8.0));\n"
		"float2 c1 = float2(fmod(i1, 8.0), floor(i1 / 8.0));\n"
		"float4 a = Texture2DSample(Tex, TexSampler, (c0 + uv) / 8.0);\n"
		"float4 b = Texture2DSample(Tex, TexSampler, (c1 + uv) / 8.0);\n"
		"return lerp(a, b, f - i0);\n");

	// Smoke's colour: its tint, shaded by the baked light (G) and front noise (B); none where the fire glows (R).
	const TCHAR* const BlastArtBaseCode = TEXT(
		"float lit = 0.4 + 0.6 * S.g;\n"
		"float shade = 0.85 + 0.3 * S.b;\n"
		"return float3(TintR, TintG, TintB) * lit * shade * (1.0 - saturate(S.r * 2.0));\n");

	// Fire glows as a black body from its heat (R): dark red, orange, yellow, white; smoke over a fire glows orange from below.
	const TCHAR* const BlastArtEmissiveCode = TEXT(
		"float h = saturate(S.r);\n"
		"float3 c = lerp(float3(0.0, 0.0, 0.0), float3(0.35, 0.03, 0.0), saturate(h / 0.15));\n"
		"c = lerp(c, float3(1.0, 0.25, 0.02), saturate((h - 0.15) / 0.25));\n"
		"c = lerp(c, float3(1.0, 0.62, 0.15), saturate((h - 0.4) / 0.3));\n"
		"c = lerp(c, float3(1.0, 0.95, 0.75), saturate((h - 0.7) / 0.3));\n"
		"float3 fire = c * pow(h, 1.5) * Gain;\n"
		"float3 glow = float3(1.0, 0.42, 0.12) * Glow * (1.0 - 0.6 * S.g);\n"
		"return fire + glow;\n");

	/** M_BlastFire or M_BlastSmoke: a camera-facing flipbook sprite, lit translucent, per-instance data as BlastFxData. */
	void BlastArtMakeSprite(IAssetTools& Tools, const TCHAR* Name, UTexture2D* Texture, int32& Failures)
	{
		UMaterial* Material = BlastArtNewMaterial(Tools, Name, Failures);
		if (!Material)
		{
			return;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
		Material->TwoSided = true;
		Material->bEnableResponsiveAA = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);

		auto* UV = BlastArtNode<UMaterialExpressionTextureCoordinate>(Material, -1400, -200);
		UMaterialExpression* Tex = BlastArtTextureObject(Material, Texture, -1400, -80);
		UMaterialExpression* Frame = BlastArtData(Material, BlastFxData::DataFrame, 0.0f, -1400, 40);
		UMaterialExpression* Flip = BlastArtData(Material, BlastFxData::DataFlip, 0.0f, -1400, 140);
		auto* Sample = BlastArtCustom(Material, TEXT("BlastSample"), CMOT_Float4, BlastArtSampleCode, -1100, -100);
		BlastArtInput(Sample, TEXT("UV"), UV);
		BlastArtInput(Sample, TEXT("Tex"), Tex);
		BlastArtInput(Sample, TEXT("Frame"), Frame);
		BlastArtInput(Sample, TEXT("Flip"), Flip);

		UMaterialExpression* TintR = BlastArtData(Material, BlastFxData::DataTintR, 0.1f, -1100, 200);
		UMaterialExpression* TintG = BlastArtData(Material, BlastFxData::DataTintG, 0.1f, -1100, 300);
		UMaterialExpression* TintB = BlastArtData(Material, BlastFxData::DataTintB, 0.1f, -1100, 400);
		auto* Base = BlastArtCustom(Material, TEXT("BlastBase"), CMOT_Float3, BlastArtBaseCode, -700, -300);
		BlastArtInput(Base, TEXT("S"), Sample);
		BlastArtInput(Base, TEXT("TintR"), TintR);
		BlastArtInput(Base, TEXT("TintG"), TintG);
		BlastArtInput(Base, TEXT("TintB"), TintB);
		UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT(""), MP_BaseColor);

		auto* Emissive = BlastArtCustom(Material, TEXT("BlastEmissive"), CMOT_Float3, BlastArtEmissiveCode, -700, -100);
		BlastArtInput(Emissive, TEXT("S"), Sample);
		BlastArtInput(Emissive, TEXT("Gain"), BlastArtData(Material, BlastFxData::DataFireGain, 0.0f, -1100, 500));
		BlastArtInput(Emissive, TEXT("Glow"), BlastArtData(Material, BlastFxData::DataGlow, 0.0f, -1100, 600));
		BlastArtUnexposedEmissive(Material, Emissive, -450, -100);

		auto* Rough = BlastArtNode<UMaterialExpressionConstant>(Material, -400, 0);
		Rough->R = 1.0f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		auto* Spec = BlastArtNode<UMaterialExpressionConstant>(Material, -400, 80);
		Spec->R = 0.0f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Spec, TEXT(""), MP_Specular);

		auto* Opacity = BlastArtCustom(Material, TEXT("BlastOpacity"), CMOT_Float1, TEXT("return saturate(S.a * Opacity);\n"), -700, 150);
		BlastArtInput(Opacity, TEXT("S"), Sample);
		BlastArtInput(Opacity, TEXT("Opacity"), BlastArtData(Material, BlastFxData::DataOpacity, 1.0f, -1100, 700));
		// Soft where the sprite cuts into the ground or a wall, instead of a hard line.
		auto* Fade = BlastArtNode<UMaterialExpressionDepthFade>(Material, -400, 200);
		Fade->FadeDistanceDefault = 60.0f;
		Fade->InOpacity.Connect(0, Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Fade, TEXT(""), MP_Opacity);
		Failures += BlastArtFinish(Material) ? 0 : 1;
	}

	/** M_BlastSpark: a hot streak along the quad's U, white in the middle, orange at the edge; additive. */
	void BlastArtMakeSpark(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = BlastArtNewMaterial(Tools, TEXT("M_BlastSpark"), Failures);
		if (!Material)
		{
			return;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bEnableResponsiveAA = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);
		auto* UV = BlastArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -100);
		auto* Glow = BlastArtCustom(Material, TEXT("BlastSpark"), CMOT_Float3, TEXT(
			"float across = abs(UV.y - 0.5) * 2.0;\n"
			"float along = sin(3.14159 * saturate(UV.x));\n"
			"float core = exp(-across * across * 10.0) * pow(along, 0.6);\n"
			"float3 c = lerp(float3(1.0, 0.45, 0.1), float3(1.0, 0.9, 0.7), pow(core, 4.0));\n"
			"return c * core * Bright * Opacity;\n"), -500, -100);
		BlastArtInput(Glow, TEXT("UV"), UV);
		BlastArtInput(Glow, TEXT("Bright"), BlastArtData(Material, 0, 4.0f, -900, 50));
		BlastArtInput(Glow, TEXT("Opacity"), BlastArtData(Material, 1, 1.0f, -900, 150));
		BlastArtUnexposedEmissive(Material, Glow, -250, -100);
		Failures += BlastArtFinish(Material) ? 0 : 1;
	}

	/**
	 * M_BlastPlume: a rocket motor's exhaust flame on a quad drawn long along the flight line (V 1 at the nozzle, 0 at the
	 * tail; sneed 2026-12-10: "the rocket missile fire plume is low painted"). A white-hot core from the nozzle, a yellow-orange
	 * tongue round it that widens and breaks up into turbulence (scrolling value noise, its own per plume) and fades to
	 * nothing, faint shock bands in the first third. Unlit see-through, glowing through the inverse exposure as the sparks.
	 * Data: 0 brightness, 1 seed, 2 opacity.
	 */
	void BlastArtMakePlume(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = BlastArtNewMaterial(Tools, TEXT("M_BlastPlume"), Failures);
		if (!Material)
		{
			return;
		}
		Material->MaterialDomain = MD_Surface;
		// See-through rather than added on, so the flame keeps its colour against a bright sky.
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bEnableResponsiveAA = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);
		auto* UV = BlastArtNode<UMaterialExpressionTextureCoordinate>(Material, -1100, -200);
		auto* Time = BlastArtNode<UMaterialExpressionTime>(Material, -1100, -60);
		auto* Glow = BlastArtCustom(Material, TEXT("BlastPlume"), CMOT_Float3, TEXT(
			"float v = saturate(1.0 - UV.y);\n"
			"float u = (UV.x - 0.5) * 2.0;\n"
			"float t = T * 9.0 + Seed * 7.13;\n"
			"float n = 0.0; float amp = 0.5; float2 p = float2(u * 2.2 + Seed, v * 5.0 - t);\n"
			"for (int o = 0; o < 4; ++o) {\n"
			"  float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
			"  float a = frac(sin(dot(i, float2(127.1, 311.7))) * 43758.5453);\n"
			"  float b = frac(sin(dot(i + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);\n"
			"  float c = frac(sin(dot(i + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);\n"
			"  float d = frac(sin(dot(i + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);\n"
			"  n += amp * lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);\n"
			"  amp *= 0.5; p = p * 2.03 + float2(17.0, 9.0);\n"
			"}\n"
			"float w = lerp(0.22, 0.8, sqrt(v)) * (1.0 - 0.5 * v * v);\n"
			"float wobble = 0.75 + 0.5 * n;\n"
			"float edge = abs(u) / max(w * wobble, 0.001);\n"
			"float body = saturate(1.0 - edge * edge);\n"
			"float len = pow(saturate(1.0 - v), 1.6) * smoothstep(0.0, 0.03, v);\n"
			"float bands = 1.0 + 0.22 * cos(v * 46.0 - 0.6) * exp(-v * 4.0);\n"
			"float breakup = lerp(1.0, saturate(n * 1.8 - 0.25), smoothstep(0.15, 0.8, v));\n"
			"float heat = body * len * bands * breakup;\n"
			"float core = exp(-u * u / (0.006 + 0.05 * v)) * exp(-v * 6.0) * smoothstep(0.0, 0.02, v);\n"
			"float h = saturate(heat * 0.62 + core * 1.2);\n"
			"float3 c = lerp(float3(0.0, 0.0, 0.0), float3(0.45, 0.05, 0.0), saturate(h / 0.12));\n"
			"c = lerp(c, float3(1.0, 0.32, 0.04), saturate((h - 0.12) / 0.25));\n"
			"c = lerp(c, float3(1.0, 0.7, 0.25), saturate((h - 0.37) / 0.3));\n"
			"c = lerp(c, float3(1.0, 0.97, 0.88), saturate((h - 0.67) / 0.33));\n"
			"return c * pow(h, 1.1) * Bright;\n"), -650, -150);
		BlastArtInput(Glow, TEXT("UV"), UV);
		BlastArtInput(Glow, TEXT("T"), Time);
		BlastArtInput(Glow, TEXT("Bright"), BlastArtData(Material, 0, 4.0f, -1100, 60));
		BlastArtInput(Glow, TEXT("Seed"), BlastArtData(Material, 1, 0.0f, -1100, 160));
		BlastArtUnexposedEmissive(Material, Glow, -300, -150);
		// As thick as it is hot (the same shape, worked out again: a custom node has one output).
		auto* Alpha = BlastArtCustom(Material, TEXT("BlastPlumeAlpha"), CMOT_Float1, TEXT("return saturate(dot(G, float3(0.3, 0.5, 0.2)) / max(Bright, 0.001) * 2.2) * Opacity;\n"), -350, 50);
		BlastArtInput(Alpha, TEXT("G"), Glow);
		BlastArtInput(Alpha, TEXT("Bright"), BlastArtData(Material, 0, 4.0f, -650, 100));
		BlastArtInput(Alpha, TEXT("Opacity"), BlastArtData(Material, 2, 1.0f, -650, 200));
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_Opacity);
		Failures += BlastArtFinish(Material) ? 0 : 1;
	}

	/** M_BlastHaze: a ring of heat shimmer on a camera-facing quad (refraction only, nothing drawn). */
	void BlastArtMakeHaze(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = BlastArtNewMaterial(Tools, TEXT("M_BlastHaze"), Failures);
		if (!Material)
		{
			return;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
		Material->TwoSided = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);
		auto* UV = BlastArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -100);
		auto* Normal = BlastArtCustom(Material, TEXT("BlastHaze"), CMOT_Float3, TEXT(
			"float2 d = UV - 0.5;\n"
			"float r = length(d) * 2.0;\n"
			"float ring = exp(-pow((r - 0.72) / 0.14, 2.0)) * (1.0 - smoothstep(0.9, 1.0, r));\n"
			"float2 n = d / max(length(d), 0.0001) * ring * Strength;\n"
			"return normalize(float3(n, 1.0));\n"), -500, -100);
		BlastArtInput(Normal, TEXT("UV"), UV);
		BlastArtInput(Normal, TEXT("Strength"), BlastArtData(Material, 0, 0.0f, -900, 50));
		UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT(""), MP_Normal);
		auto* Black = BlastArtNode<UMaterialExpressionConstant>(Material, -400, 100);
		Black->R = 0.0f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Black, TEXT(""), MP_BaseColor);
		auto* None = BlastArtNode<UMaterialExpressionConstant>(Material, -400, 180);
		None->R = 0.0f;
		UMaterialEditingLibrary::ConnectMaterialProperty(None, TEXT(""), MP_Opacity);
		auto* Index = BlastArtNode<UMaterialExpressionConstant>(Material, -400, 260);
		Index->R = 1.12f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Index, TEXT(""), MP_Refraction);
		Failures += BlastArtFinish(Material) ? 0 : 1;
	}

	/**
	 * M_BlastScorch (and M_BurntGround, the same with the soft patch mask): a burn mark on a flat square laid on the ground
	 * (instanced; data 0 how strong). sneed 2026-12-10: "scorch marks are still painted ... i want realism". It no longer
	 * paints a picture of soot over the ground: it multiplies what is already drawn there (modulate), so the ground's own
	 * soil, grass, stones and light show through, charred nearly black where the mask (BlastFlipbooks.h MakeScorch) is
	 * thickest, the grain of a photographed burnt ground (T_ScorchPhoto, Poly Haven CC0, assets/fx_textures.json) in the
	 * char, lighter where grey ash lies on it. Without the photo the mask's own grain stands in.
	 */
	void BlastArtMakeScorch(IAssetTools& Tools, const TCHAR* Name, UTexture2D* Texture, UTexture2D* Photo, int32& Failures)
	{
		UMaterial* Material = BlastArtNewMaterial(Tools, Name, Failures);
		if (!Material)
		{
			return;
		}
		Material->MaterialDomain = MD_Surface;
		// Lit and see-through (PC test 2026-12-10: a modulate blend left the mark all but invisible on the ground): the
		// colour is the photographed burnt ground itself, its opacity the burn, so the soil shows through where it thins.
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		// Seen from either side, so a square laid the wrong way up still shows.
		Material->TwoSided = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);
		auto* UV = BlastArtNode<UMaterialExpressionTextureCoordinate>(Material, -1100, -200);
		UMaterialExpression* Tex = BlastArtTextureObject(Material, Texture, -1100, -80);
		auto* World = BlastArtNode<UMaterialExpressionWorldPosition>(Material, -1100, 40);
		UMaterialExpression* PhotoNode = nullptr;
		if (Photo)
		{
			auto* Node = BlastArtNode<UMaterialExpressionTextureObject>(Material, -1100, 280);
			Node->Texture = Photo;
			Node->SamplerType = SAMPLERTYPE_Color;
			PhotoNode = Node;
		}
		auto* Base = BlastArtCustom(Material, TEXT("BlastScorchColour"), CMOT_Float3, Photo ? TEXT(
			"float4 M = Texture2DSample(Tex, TexSampler, UV);\n"
			"float3 ph = Texture2DSample(Ph, PhSampler, W.xy / 160.0).rgb;\n"
			"float3 grey = dot(ph, float3(0.3, 0.59, 0.11)).xxx;\n"
			"float3 c = lerp(grey, ph, 0.5) * 0.45 * (0.8 + 0.4 * M.b);\n"
			"float3 ash = float3(0.2, 0.195, 0.185) * (0.8 + 0.4 * M.b);\n"
			"return lerp(c, ash, saturate(M.g * 1.2) * 0.7);\n") : TEXT(
			"float4 M = Texture2DSample(Tex, TexSampler, UV);\n"
			"float3 c = float3(0.02, 0.019, 0.018) * (0.7 + 0.6 * M.b);\n"
			"return lerp(c, float3(0.2, 0.195, 0.185), saturate(M.g * 1.2) * 0.7);\n"), -650, -250);
		BlastArtInput(Base, TEXT("UV"), UV);
		BlastArtInput(Base, TEXT("Tex"), Tex);
		BlastArtInput(Base, TEXT("W"), World);
		if (PhotoNode)
		{
			BlastArtInput(Base, TEXT("Ph"), PhotoNode);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT(""), MP_BaseColor);
		auto* Rough = BlastArtNode<UMaterialExpressionConstant>(Material, -400, 0);
		Rough->R = 0.95f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		auto* Alpha = BlastArtCustom(Material, TEXT("BlastScorchAlpha"), CMOT_Float1, TEXT(
			"float4 M = Texture2DSample(Tex, TexSampler, UV);\n"
			"return smoothstep(0.02, 0.55, M.r) * saturate(Fade * 1.2) * 0.97;\n"), -650, 100);
		BlastArtInput(Alpha, TEXT("UV"), UV);
		BlastArtInput(Alpha, TEXT("Tex"), Tex);
		BlastArtInput(Alpha, TEXT("Fade"), BlastArtData(Material, 0, 1.0f, -1100, 160));
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_Opacity);
		Failures += BlastArtFinish(Material) ? 0 : 1;
	}

	/**
	 * A photo texture from game/Content/ThirdParty/FxTextures (tools/fx_textures.py, art step fx-textures): sRGB colour,
	 * wrapping, full mips. Null if the file is not there.
	 */
	UTexture2D* BlastArtPhoto(const TCHAR* Name, const FString& File)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			UE_LOG(LogBlastArt, Display, TEXT("%s not found: %s made without it"), *File, Name);
			return nullptr;
		}
		IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat Format = Wrappers.DetectImageFormat(Bytes.GetData(), Bytes.Num());
		TSharedPtr<IImageWrapper> Wrapper = Wrappers.CreateImageWrapper(Format);
		TArray<uint8> Bgra;
		if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Wrapper->GetRaw(ERGBFormat::BGRA, 8, Bgra))
		{
			UE_LOG(LogBlastArt, Warning, TEXT("Could not read %s"), *File);
			return nullptr;
		}
		const int32 Width = Wrapper->GetWidth();
		const int32 Height = Wrapper->GetHeight();
		UPackage* Package = CreatePackage(*(FString(BlastFxData::Folder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Width, Height, 1, 1, TSF_BGRA8, Bgra.GetData());
		Texture->SRGB = true;
		Texture->CompressionSettings = TC_Default;
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->PostEditChange();
		return BlastArtSave(Texture) ? Texture : nullptr;
	}
}

UBlastArtCommandlet::UBlastArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBlastArtCommandlet::Main(const FString& Params)
{
	const bool bForce = FParse::Param(*Params, TEXT("force"));
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failures = 0;
	// The fireball and the flames are simulated fire (sneed 2026-12-03: "the fire animation is awful"); the smoke puffs
	// stay the noise volume (they read well).
	// Real renders first (sneed 2026-12-10, assets/fx_textures.json "flipbooks"), made again every run; the drawn and
	// simulated ones where a render is not there.
	const auto Real = [&](const TCHAR* Name) -> UTexture2D*
	{
		const FString ListFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/fx_textures.json"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *ListFile) || !Text.Contains(FString::Printf(TEXT("\"%s\""), Name)))
		{
			return nullptr;
		}
		const FString Saved = FPaths::ProjectContentDir() / TEXT("ThirdParty/FxFlipbooks");
		if (!IFileManager::Get().DirectoryExists(*Saved))
		{
			return nullptr;
		}
		return BlastArtRealFlipbook(Name, Failures);
	};
	UTexture2D* Fire = Real(TEXT("T_BlastFire"));
	Fire = Fire ? Fire : BlastArtSimFlipbook(TEXT("T_BlastFire"), firesim::Scene::Fireball, bForce, Failures);
	UTexture2D* Flame = Real(TEXT("T_BlastFlame"));
	Flame = Flame ? Flame : BlastArtSimFlipbook(TEXT("T_BlastFlame"), firesim::Scene::Flame, bForce, Failures);
	UTexture2D* Smoke = Real(TEXT("T_BlastSmoke"));
	Smoke = Smoke ? Smoke : BlastArtFlipbook(TEXT("T_BlastSmoke"), blastfx::Kind::Smoke, 2, bForce, Failures);
	UTexture2D* Scorch = nullptr;
	if (BlastArtWanted(TEXT("T_BlastScorch"), bForce))
	{
		Scorch = BlastArtTexture(TEXT("T_BlastScorch"), blastfx::MakeScorch(BlastArtScorchSize, 3));
		Failures += Scorch ? 0 : 1;
	}
	else
	{
		Scorch = BlastArtLoadTexture(TEXT("T_BlastScorch"));
	}
	UTexture2D* Burnt = nullptr;
	if (BlastArtWanted(TEXT("T_BurntPatch"), bForce))
	{
		Burnt = BlastArtTexture(TEXT("T_BurntPatch"), blastfx::MakeScorch(BlastArtScorchSize, 11, false));
		Failures += Burnt ? 0 : 1;
	}
	else
	{
		Burnt = BlastArtLoadTexture(TEXT("T_BurntPatch"));
	}
	// The photographed burnt ground (optional: art step fx-textures downloads it).
	const FString FxDir = FPaths::ProjectContentDir() / TEXT("ThirdParty/FxTextures");
	UTexture2D* Photo = nullptr;
	if (BlastArtWanted(TEXT("T_ScorchPhoto"), true))
	{
		Photo = BlastArtPhoto(TEXT("T_ScorchPhoto"), FxDir / TEXT("burnt_color.jpg"));
	}
	if (!Fire || !Flame || !Smoke || !Scorch)
	{
		UE_LOG(LogBlastArt, Error, TEXT("The blast textures could not be made or loaded"));
		return 1;
	}
	if (BlastArtWanted(TEXT("M_BlastFire"), bForce))
	{
		BlastArtMakeSprite(Tools, TEXT("M_BlastFire"), Fire, Failures);
	}
	if (BlastArtWanted(TEXT("M_BlastFlame"), bForce))
	{
		BlastArtMakeSprite(Tools, TEXT("M_BlastFlame"), Flame, Failures);
	}
	if (BlastArtWanted(TEXT("M_BlastSmoke"), bForce))
	{
		BlastArtMakeSprite(Tools, TEXT("M_BlastSmoke"), Smoke, Failures);
	}
	if (BlastArtWanted(TEXT("M_BlastSpark"), bForce))
	{
		BlastArtMakeSpark(Tools, Failures);
	}
	if (BlastArtWanted(TEXT("M_BlastPlume"), bForce))
	{
		BlastArtMakePlume(Tools, Failures);
	}
	if (BlastArtWanted(TEXT("M_BlastHaze"), bForce))
	{
		BlastArtMakeHaze(Tools, Failures);
	}
	if (BlastArtWanted(TEXT("M_BlastScorch"), bForce))
	{
		BlastArtMakeScorch(Tools, TEXT("M_BlastScorch"), Scorch, Photo, Failures);
	}
	if (Burnt && BlastArtWanted(TEXT("M_BurntGround"), bForce))
	{
		BlastArtMakeScorch(Tools, TEXT("M_BurntGround"), Burnt, Photo, Failures);
	}
	UE_LOG(LogBlastArt, Display, TEXT("Blast art done, %d failures"), Failures);
	return Failures == 0 ? 0 : 1;
}
