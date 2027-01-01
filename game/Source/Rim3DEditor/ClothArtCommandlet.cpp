#include "ClothArtCommandlet.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Async/ParallelFor.h"
#include "ColonySim/Cloth.h"
#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothPiece.h"
#include "ColonySim/ClothText.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionPreviousFrameSwitch.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Math/Float16Color.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#include "ClothShared.h"
#include "MakeHumanArt.h"
#include "WetLookCommandlet.h"
#include "WetnessShared.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogClothArt, Log, All);

namespace
{
	namespace ClothRule = colony::cloth;

	const TCHAR* const ClothArtRoot = TEXT("/Game/Rim3D");
	const TCHAR* const ClothArtTag = TEXT("ClothArt");
	/** Raise it when this commandlet does something new to the models or materials: they are done again. */
	constexpr int32 ClothArtVersion = 1;
	/** Metres a point may be moved by its material: what the culling of Nanite's clusters allows for. */
	constexpr float ClothArtFurthest = 6.0f;

	bool ClothArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GWarn;  // a refused save says why in the log
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		if (!bSaved)
		{
			UE_LOG(LogClothArt, Error, TEXT("FAILED to save %s"), *File);
		}
		return bSaved;
	}

	FString ClothArtText(const FString& File)
	{
		FString Out;
		FFileHelper::LoadFileToString(Out, *File);
		return Out;
	}

	std::string ClothArtUtf8(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	// ---- pictures ------------------------------------------------------------------------------------------------------

	/** A picture of numbers: no mips unless asked, never streamed, never compressed. */
	UTexture2D* ClothArtPicture(const TCHAR* Name, int32 Width, int32 Height, ETextureSourceFormat Format, TextureCompressionSettings Compression, const void* Texels,
		bool bTiles)
	{
		const FString PackageName = FString(ClothShared::Folder) / Name;
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Texture)
		{
			Texture = NewObject<UTexture2D>(CreatePackage(*PackageName), Name, RF_Public | RF_Standalone);
		}
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Width, Height, 1, 1, Format, static_cast<const uint8*>(Texels));
		Texture->SRGB = false;
		Texture->CompressionSettings = Compression;
		Texture->MipGenSettings = bTiles ? TMGS_SimpleAverage : TMGS_NoMipmaps;
		Texture->Filter = TF_Bilinear;
		Texture->NeverStream = true;
		Texture->AddressX = bTiles ? TA_Wrap : TA_Clamp;
		Texture->AddressY = bTiles ? TA_Wrap : TA_Clamp;
		Texture->LODGroup = bTiles ? TEXTUREGROUP_World : TEXTUREGROUP_Pixels2D;
		Texture->PowerOfTwoMode = ETexturePowerOfTwoSetting::None;
		Texture->PostEditChange();
		return ClothArtSave(Texture) ? Texture : nullptr;
	}

	/** Every hang's film, each hang on its own thread. */
	ClothRule::Motion ClothArtFilm(const ClothRule::Rules& Rules, const ClothRule::MotionShape& Shape)
	{
		const int32 Hangs = static_cast<int32>(Rules.hangs.size());
		TArray<ClothRule::Motion> Films;
		Films.SetNum(Hangs);
		ParallelFor(Hangs, [&Films, &Rules, &Shape](int32 Hang) { Films[Hang] = ClothRule::makeMotion(Rules, Shape, Hang); }, EParallelForFlags::Unbalanced);
		ClothRule::Motion Out = MoveTemp(Films[0]);
		const size_t Each = Out.film.size() / static_cast<size_t>(Hangs);
		for (int32 Hang = 1; Hang < Hangs; ++Hang)
		{
			const size_t From = Each * static_cast<size_t>(Hang);
			for (size_t N = From; N < From + Each; ++N)
			{
				Out.film[N] = Films[Hang].film[N];
			}
		}
		return Out;
	}

	bool ClothArtPictures(const ClothRule::Rules& Rules, const ClothRule::MotionShape& Shape)
	{
		const double Started = FPlatformTime::Seconds();
		const ClothRule::Motion Film = ClothArtFilm(Rules, Shape);
		TArray<FFloat16Color> Texels;
		Texels.Reserve(static_cast<int32>(Film.film.size()));
		for (const ClothRule::Vec& Off : Film.film)
		{
			Texels.Add(FFloat16Color(FLinearColor(Off.x, Off.y, Off.z, 1.0f)));
		}
		bool bGood = ClothArtPicture(ClothShared::FilmName, Film.width(), Film.height(), TSF_RGBA16F, TC_HDR, Texels.GetData(), false) != nullptr;
		bGood &= FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Film.film.data()), static_cast<int32>(Film.film.size() * sizeof(ClothRule::Vec))),
			*FPaths::Combine(FPaths::ProjectContentDir(), ClothShared::FilmFile));

		// The live picture: empty here, written by the game every frame.
		TArray<FLinearColor> Empty;
		Empty.Init(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), Shape.cols * ClothRule::kLiveSides * (ClothRule::kLiveTop + ClothRule::kLiveSlots * Shape.rows));
		bGood &= ClothArtPicture(ClothShared::LiveName, Shape.cols * ClothRule::kLiveSides, ClothRule::kLiveTop + ClothRule::kLiveSlots * Shape.rows, TSF_RGBA32F, TC_HDR_F32, Empty.GetData(), false) != nullptr;
		// And what tore the garments near the camera, a row each.
		Empty.Init(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), ClothRule::kDamageMarks * 2 * ClothRule::kMarkRows);
		bGood &= ClothArtPicture(ClothShared::MarksName, ClothRule::kDamageMarks * 2, ClothRule::kMarkRows, TSF_RGBA32F, TC_HDR_F32, Empty.GetData(), false) != nullptr;

		constexpr int32 CreaseSize = 512;
		const std::vector<float> Tile = ClothRule::creaseTile(CreaseSize, 5U);
		bGood &= ClothArtPicture(ClothShared::CreaseName, CreaseSize, CreaseSize, TSF_R32F, TC_SingleFloat, Tile.data(), true) != nullptr;
		UE_LOG(LogClothArt, Display, TEXT("The films of %d ways of hanging: %d x %d, %.0f s"), Film.hangs, Film.width(), Film.height(), FPlatformTime::Seconds() - Started);
		return bGood;
	}

	// ---- materials -----------------------------------------------------------------------------------------------------

	struct FClothArtLook
	{
		FString PointCode;
		FString SurfaceCode;
		UTexture2D* Film = nullptr;
		UTexture2D* Live = nullptr;
		UTexture2D* Crease = nullptr;
		UTexture2D* Marks = nullptr;
		UTexture2D* Cover = nullptr;
		UMaterialParameterCollection* Wind = nullptr;
		UMaterialParameterCollection* Weather = nullptr;
		/** The cloth's copy of each material, by the material's path. */
		TMap<FString, UMaterialInterface*> Made;
		TMap<FString, FString> Names;
		int32 Failures = 0;
		int32 Stiff = 0;  // materials that can't be cloth: their models hang still and look as before
	};

	template <typename T>
	T* ClothArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		T* Node = Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
		Node->Desc = ClothArtTag;
		return Node;
	}

	void ClothArtInput(UMaterialExpressionCustom* Node, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	UMaterialExpressionCustom* ClothArtCustom(UMaterial* Material, const TCHAR* Name, const FString& Code, const TCHAR* Extra, int32 X, int32 Y)
	{
		auto* Node = ClothArtNode<UMaterialExpressionCustom>(Material, X, Y);
		Node->Description = Name;
		Node->OutputType = CMOT_Float3;
		Node->Code = Code;
		Node->Inputs.Reset();
		FCustomOutput& Output = Node->AdditionalOutputs.AddDefaulted_GetRef();
		Output.OutputName = Extra;
		Output.OutputType = CMOT_Float3;
		return Node;
	}

	UMaterialExpression* ClothArtParameter(UMaterial* Material, UMaterialParameterCollection* Collection, const FName& Name, int32 Y)
	{
		auto* Node = ClothArtNode<UMaterialExpressionCollectionParameter>(Material, -2400, Y);
		Node->Collection = Collection;
		Node->ParameterName = Name;
		Node->ParameterId = Collection->GetParameterId(Name);
		return Node;
	}

	UMaterialExpression* ClothArtTexture(UMaterial* Material, UTexture2D* Texture, int32 X, int32 Y)
	{
		auto* Node = ClothArtNode<UMaterialExpressionTextureObject>(Material, X, Y);
		Node->Texture = Texture;
		Node->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
		return Node;
	}

	UMaterialExpression* ClothArtCoordinate(UMaterial* Material, int32 Index, int32 X, int32 Y)
	{
		auto* Node = ClothArtNode<UMaterialExpressionTextureCoordinate>(Material, X, Y);
		Node->CoordinateIndex = ClothShared::FirstCoordinate + Index;
		return Node;
	}

	/** The input a material's own colour (or normal) comes in by: under whatever -run=WetLook laid over it, so that both can
	 *  be made again without the other. */
	FExpressionInput* ClothArtInnermost(FExpressionInput* Top, const TCHAR* Under, const TCHAR* Other)
	{
		for (int32 Depth = 0; Depth < 8; ++Depth)
		{
			UMaterialExpressionCustom* Over = Cast<UMaterialExpressionCustom>(Top->Expression);
			if (!Over || !Over->Description.StartsWith(TEXT("WetLook")))
			{
				break;
			}
			FExpressionInput* Next = nullptr;
			for (FCustomInput& Input : Over->Inputs)
			{
				if (Input.InputName == Under || Input.InputName == Other)
				{
					Next = &Input.Input;
				}
			}
			if (!Next)
			{
				break;
			}
			Top = Next;
		}
		return Top;
	}

	/** Cloth reads the wind and the weather, and a material may read two collections at most. Whatever else its material read (the
	 *  city's night, which turns glows on) is nought in the cloth's copy: cloth doesn't glow. */
	void ClothArtLetGo(UMaterial* Material, const FClothArtLook& Look)
	{
		TArray<UMaterialExpressionCollectionParameter*> Others;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			auto* Param = Cast<UMaterialExpressionCollectionParameter>(Expression.Get());
			if (Param && Param->Collection && Param->Collection != Look.Wind && Param->Collection != Look.Weather)
			{
				Others.Add(Param);
			}
		}
		for (UMaterialExpressionCollectionParameter* Param : Others)
		{
			UMaterialExpression* Nought = nullptr;
			if (Param->Collection->GetScalarParameterByName(Param->ParameterName))
			{
				auto* One = ClothArtNode<UMaterialExpressionConstant>(Material, Param->MaterialExpressionEditorX, Param->MaterialExpressionEditorY);
				One->R = 0.0f;
				Nought = One;
			}
			else
			{
				auto* Four = ClothArtNode<UMaterialExpressionConstant4Vector>(Material, Param->MaterialExpressionEditorX, Param->MaterialExpressionEditorY);
				Four->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
				Nought = Four;
			}
			for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
			{
				for (int32 Index = 0; Expression; ++Index)
				{
					FExpressionInput* const Input = Expression->GetInput(Index);
					if (!Input)
					{
						break;
					}
					if (Input->Expression == Param)
					{
						Input->Connect(0, Nought);
					}
				}
			}
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Param);
		}
	}

	/** Moves the material's cloth and gives it creases and a stitched hem. */
	bool ClothArtGive(UMaterial* Material, const FClothArtLook& Look)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data || Material->bUseMaterialAttributes || Material->MaterialDomain != MD_Surface)
		{
			UE_LOG(LogClothArt, Warning, TEXT("%s: not a kind of material that can be cloth"), *Material->GetPathName());
			return false;
		}
		ClothArtLetGo(Material, Look);
		// Patterns laid by where a point is in the world stay on the cloth instead of swimming over it.
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (auto* Where = Cast<UMaterialExpressionWorldPosition>(Expression.Get()))
			{
				Where->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
			}
		}
		UMaterialExpression* const C1 = ClothArtCoordinate(Material, 0, -2400, 3000);
		UMaterialExpression* const C2 = ClothArtCoordinate(Material, 1, -2400, 3080);
		UMaterialExpression* const C3 = ClothArtCoordinate(Material, 2, -2400, 3160);

		auto* Points = ClothArtCustom(Material, TEXT("ClothPoints"), Look.PointCode, TEXT("Turn"), -1700, 3000);
		ClothArtInput(Points, TEXT("C1"), C1);
		ClothArtInput(Points, TEXT("C2"), C2);
		ClothArtInput(Points, TEXT("C3"), C3);
		auto* Where = ClothArtNode<UMaterialExpressionWorldPosition>(Material, -2400, 3240);
		Where->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		ClothArtInput(Points, TEXT("P"), Where);
		auto* Middle = ClothArtNode<UMaterialExpressionConstant3Vector>(Material, -2700, 3320);
		Middle->Constant = FLinearColor(0.0f, 0.0f, 0.0f);
		auto* Pivot = ClothArtNode<UMaterialExpressionTransformPosition>(Material, -2400, 3320);
		Pivot->TransformSourceType = TRANSFORMPOSSOURCE_Instance;
		Pivot->TransformType = TRANSFORMPOSSOURCE_World;
		Pivot->Input.Connect(0, Middle);
		ClothArtInput(Points, TEXT("Pivot"), Pivot);
		const TPair<const TCHAR*, FLinearColor> Axes[] = {{TEXT("AxisX"), FLinearColor(1.0f, 0.0f, 0.0f)}, {TEXT("AxisY"), FLinearColor(0.0f, 1.0f, 0.0f)}, {TEXT("AxisZ"), FLinearColor(0.0f, 0.0f, 1.0f)}};
		int32 Y = 3400;
		for (const TPair<const TCHAR*, FLinearColor>& Axis : Axes)
		{
			auto* Way = ClothArtNode<UMaterialExpressionConstant3Vector>(Material, -2700, Y);
			Way->Constant = Axis.Value;
			auto* Turned = ClothArtNode<UMaterialExpressionTransform>(Material, -2400, Y);
			Turned->TransformSourceType = TRANSFORMSOURCE_Instance;
			Turned->TransformType = TRANSFORM_World;
			Turned->Input.Connect(0, Way);
			ClothArtInput(Points, Axis.Key, Turned);
			Y += 80;
		}
		ClothArtInput(Points, TEXT("WindA"), ClothArtParameter(Material, Look.Wind, TEXT("WindA"), Y));
		ClothArtInput(Points, TEXT("WindB"), ClothArtParameter(Material, Look.Wind, TEXT("WindB"), Y + 80));
		ClothArtInput(Points, TEXT("Wet"), ClothArtParameter(Material, Look.Weather, WetnessShared::WetnessParam, Y + 160));
		ClothArtInput(Points, TEXT("Map"), ClothArtParameter(Material, Look.Weather, WetnessShared::CoverMapParam, Y + 240));
		ClothArtInput(Points, TEXT("Cover"), ClothArtTexture(Material, Look.Cover, -2400, Y + 320));
		ClothArtInput(Points, TEXT("Go"), ClothArtParameter(Material, Look.Wind, ClothShared::GoParam, Y + 400));
		auto* Now = ClothArtNode<UMaterialExpressionConstant>(Material, -2700, Y + 480);
		Now->R = 0.0f;
		auto* Before = ClothArtNode<UMaterialExpressionConstant>(Material, -2700, Y + 540);
		Before->R = 1.0f;
		auto* Past = ClothArtNode<UMaterialExpressionPreviousFrameSwitch>(Material, -2400, Y + 480);
		Past->CurrentFrame.Connect(0, Now);
		Past->PreviousFrame.Connect(0, Before);
		ClothArtInput(Points, TEXT("Past"), Past);
		ClothArtInput(Points, TEXT("Film"), ClothArtTexture(Material, Look.Film, -2400, Y + 560));
		ClothArtInput(Points, TEXT("Near"), ClothArtTexture(Material, Look.Live, -2400, Y + 640));
		Points->RebuildOutputs();

		if (Data->WorldPositionOffset.Expression)
		{
			auto* Both = ClothArtNode<UMaterialExpressionAdd>(Material, -1300, 2900);
			Both->A.Connect(Data->WorldPositionOffset.OutputIndex, Data->WorldPositionOffset.Expression);
			Both->B.Connect(0, Points);
			Data->WorldPositionOffset.Connect(0, Both);
		}
		else
		{
			Data->WorldPositionOffset.Connect(0, Points);
		}
		auto* Turn = ClothArtNode<UMaterialExpressionVertexInterpolator>(Material, -1300, 3100);
		Turn->Input.Connect(1, Points);

		// The surface: over the material's own colour and normal, under the wet and the wear.
		const FString World = Material->bTangentSpaceNormal ? TEXT("0") : TEXT("1");
		auto* Surface = ClothArtCustom(Material, TEXT("ClothSurface"), TEXT("#undef CLOTH_WORLD\n#define CLOTH_WORLD ") + World + TEXT("\n") + Look.SurfaceCode, TEXT("OutNormal"), -1000, 2600);
		FExpressionInput* const Colour = ClothArtInnermost(&Data->BaseColor, TEXT("Base"), TEXT("Base"));
		FExpressionInput* const Normal = ClothArtInnermost(&Data->Normal, TEXT("Nrm"), TEXT("Nrm"));
		if (Colour->Expression)
		{
			FCustomInput& Base = Surface->Inputs.AddDefaulted_GetRef();
			Base.InputName = TEXT("Base");
			Base.Input = *Colour;
		}
		else
		{
			auto* Plain = ClothArtNode<UMaterialExpressionConstant3Vector>(Material, -1300, 2600);
			Plain->Constant = FLinearColor(Data->BaseColor.Constant);
			ClothArtInput(Surface, TEXT("Base"), Plain);
		}
		if (Normal->Expression)
		{
			FCustomInput& Nrm = Surface->Inputs.AddDefaulted_GetRef();
			Nrm.InputName = TEXT("Nrm");
			Nrm.Input = *Normal;
		}
		else if (Material->bTangentSpaceNormal)
		{
			auto* Straight = ClothArtNode<UMaterialExpressionConstant3Vector>(Material, -1300, 2700);
			Straight->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
			ClothArtInput(Surface, TEXT("Nrm"), Straight);
		}
		else
		{
			ClothArtInput(Surface, TEXT("Nrm"), ClothArtNode<UMaterialExpressionVertexNormalWS>(Material, -1300, 2700));
		}
		ClothArtInput(Surface, TEXT("Turn"), Turn);
		ClothArtInput(Surface, TEXT("C1"), C1);
		ClothArtInput(Surface, TEXT("C2"), C2);
		ClothArtInput(Surface, TEXT("C3"), C3);
		// Where the surface is now, moved and all: its slopes are taken from it.
		ClothArtInput(Surface, TEXT("P"), ClothArtNode<UMaterialExpressionWorldPosition>(Material, -1300, 2800));
		ClothArtInput(Surface, TEXT("Crease"), ClothArtTexture(Material, Look.Crease, -1300, 2500));
		Surface->RebuildOutputs();
		Colour->Connect(0, Surface);
		Normal->Connect(1, Surface);

		Material->TwoSided = true;
		Material->bUsedWithInstancedStaticMeshes = true;
		Material->bUsedWithNanite = true;
		Material->MaxWorldPositionOffsetDisplacement = ClothArtFurthest * 100.0f;
		return true;
	}

	/** The package a cloth copy goes into, empty. Made only when the copy is about to be made: nothing holds an empty package, and
	 *  recompiling the parent's copy collects garbage (the PC's crash of 2026-12-30). A copy left by an earlier run
	 *  is read whole first, or the engine won't save over it, and steps aside. */
	UPackage* ClothArtPackage(const FString& Name)
	{
		UPackage* const Package = CreatePackage(*(FString(ClothShared::Folder) / TEXT("Materials") / Name));
		Package->FullyLoad();
		if (UObject* const Old = FindObject<UObject>(Package, *Name))
		{
			Old->ClearFlags(RF_Public | RF_Standalone);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
		}
		return Package;
	}

	/** The cloth's own copy of a material, a master or an instance (its parents are copied with it). */
	UMaterialInterface* ClothArtMaterial(FClothArtLook& Look, UMaterialInterface* Of)
	{
		if (!Of)
		{
			return nullptr;
		}
		const FString Path = Of->GetPathName();
		if (UMaterialInterface** Known = Look.Made.Find(Path))
		{
			return *Known;
		}
		FString Name = Of->GetName() + ClothShared::MaterialSuffix;
		for (int32 N = 2; Look.Names.Contains(Name); ++N)
		{
			Name = FString::Printf(TEXT("%s%d%s"), *Of->GetName(), N, ClothShared::MaterialSuffix);
		}
		Look.Names.Add(Name, Path);
		const TStrongObjectPtr<UMaterialInterface> KeepOf(Of);
		UMaterialInterface* Out = nullptr;
		if (UMaterial* Master = Cast<UMaterial>(Of))
		{
			UMaterial* Copy = Cast<UMaterial>(StaticDuplicateObject(Master, ClothArtPackage(Name), *Name, RF_Public | RF_Standalone));
			if (Copy && ClothArtGive(Copy, Look))
			{
				UMaterialEditingLibrary::RecompileMaterial(Copy);
				Out = Copy;
			}
		}
		else if (UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Of))
		{
			if (UMaterialInterface* Parent = ClothArtMaterial(Look, Instance->Parent))
			{
				UMaterialInstanceConstant* Copy = Cast<UMaterialInstanceConstant>(StaticDuplicateObject(Instance, ClothArtPackage(Name), *Name, RF_Public | RF_Standalone));
				if (Copy)
				{
					Copy->SetParentEditorOnly(Parent);
					Copy->BasePropertyOverrides.bOverride_TwoSided = true;
					Copy->BasePropertyOverrides.TwoSided = true;
					Copy->UpdateStaticPermutation();
					Copy->PostEditChange();
					Out = Copy;
				}
			}
		}
		if (!Out)
		{
			UE_LOG(LogClothArt, Warning, TEXT("STIFF: %s can't be cloth, what wears it hangs still"), *Path);
			++Look.Stiff;
		}
		else if (!ClothArtSave(Out))
		{
			UE_LOG(LogClothArt, Error, TEXT("%s: could not save its cloth copy"), *Path);
			++Look.Failures;
			Out = nullptr;
		}
		Look.Made.Add(Path, Out);
		return Out;
	}

	/** What the garments' materials get: the texts of their three nodes. */
	struct FClothArtWorn
	{
		FString Points;    // moves them with the wearer's shells (ClothWorn.hlsl)
		FString Wrinkles;  // the surface's direction, with the fine folds (ClothWrinkle.hlsl)
		FString Damage;    // holes, slashes, burns, thin knees and frayed hems (ClothDamage.hlsl)
	};

	UMaterialExpressionCustom* ClothArtFind(UMaterial* Material, const TCHAR* Name)
	{
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			UMaterialExpressionCustom* const Custom = Cast<UMaterialExpressionCustom>(Expression.Get());
			if (Custom && Custom->Description == Name)
			{
				return Custom;
			}
		}
		return nullptr;
	}

	/** Lets a garments' master material (skeletal) move its cloth with the wearer's shells (ColonySim/ClothWorn.h), wrinkle, and show
	 *  what tore and wore it. Does nothing on a garment whose number in the custom primitive data is 0. False if it has all of it already. */
	bool ClothArtGarments(UMaterial* Material, const FClothArtWorn& Texts, const FClothArtLook& Look)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data)
		{
			return false;
		}
		bool bChanged = false;
		const auto Said = [Material, &bChanged](const TCHAR* Name, const FString& Code)
		{
			UMaterialExpressionCustom* const Node = ClothArtFind(Material, Name);
			if (Node && Node->Code != Code)
			{
				Node->Code = Code;
				bChanged = true;
			}
			return Node;
		};
		UMaterialExpressionCustom* Points = Said(TEXT("ClothWorn"), Texts.Points);
		UMaterialExpressionCustom* const Wrinkles = Said(TEXT("ClothWrinkle"), Texts.Wrinkles);
		UMaterialExpressionCustom* const Damage = Said(TEXT("ClothDamage"), Texts.Damage);
		if (Points && Wrinkles && Damage)
		{
			return bChanged;
		}
		const auto Slot = [Material](int32 Y)
		{
			auto* const Node = ClothArtNode<UMaterialExpressionScalarParameter>(Material, -2100, Y);
			Node->ParameterName = TEXT("ClothSlot");
			Node->DefaultValue = 0.0f;
			Node->bUseCustomPrimitiveData = true;
			Node->PrimitiveDataIndex = ClothShared::WornSlotDataIndex;
			return Node;
		};
		if (!Points)
		{
			Points = ClothArtCustom(Material, TEXT("ClothWorn"), Texts.Points, TEXT("Turn"), -1700, 3000);
			ClothArtInput(Points, TEXT("Slot"), Slot(3000));
			ClothArtInput(Points, TEXT("Rest"), ClothArtNode<UMaterialExpressionPreSkinnedPosition>(Material, -2100, 3080));
			auto* Now = ClothArtNode<UMaterialExpressionConstant>(Material, -2400, 3160);
			Now->R = 0.0f;
			auto* Before = ClothArtNode<UMaterialExpressionConstant>(Material, -2400, 3220);
			Before->R = 1.0f;
			auto* Past = ClothArtNode<UMaterialExpressionPreviousFrameSwitch>(Material, -2100, 3160);
			Past->CurrentFrame.Connect(0, Now);
			Past->PreviousFrame.Connect(0, Before);
			ClothArtInput(Points, TEXT("Past"), Past);
			ClothArtInput(Points, TEXT("Near"), ClothArtTexture(Material, Look.Live, -2100, 3240));
			Points->RebuildOutputs();
			if (Data->WorldPositionOffset.Expression)
			{
				auto* Both = ClothArtNode<UMaterialExpressionAdd>(Material, -1300, 2900);
				Both->A.Connect(Data->WorldPositionOffset.OutputIndex, Data->WorldPositionOffset.Expression);
				Both->B.Connect(0, Points);
				Data->WorldPositionOffset.Connect(0, Both);
			}
			else
			{
				Data->WorldPositionOffset.Connect(0, Points);
			}
		}
		// The unworn place of each pixel, which no pose changes.
		auto* const Rest = ClothArtNode<UMaterialExpressionVertexInterpolator>(Material, -1500, 3400);
		Rest->Input.Connect(0, ClothArtNode<UMaterialExpressionPreSkinnedPosition>(Material, -1800, 3400));
		if (!Damage && Data->BaseColor.Expression)
		{
			auto* const Tears = ClothArtCustom(Material, TEXT("ClothDamage"), Texts.Damage, TEXT("Unused"), -900, 3500);
			Tears->AdditionalOutputs.Reset();
			Tears->OutputType = CMOT_Float4;
			ClothArtInput(Tears, TEXT("Slot"), Slot(3500));
			ClothArtInput(Tears, TEXT("Rest"), Rest);
			ClothArtInput(Tears, TEXT("Base"), Data->BaseColor.Expression, Data->BaseColor.OutputIndex);
			UMaterialExpression* Rough = Data->Roughness.Expression;
			int32 RoughOutput = Data->Roughness.OutputIndex;
			if (!Rough)
			{
				auto* const Plain = ClothArtNode<UMaterialExpressionConstant>(Material, -1300, 3650);
				Plain->R = 0.5f;
				Rough = Plain;
				RoughOutput = 0;
			}
			ClothArtInput(Tears, TEXT("Rough"), Rough, RoughOutput);
			auto* const Kind = ClothArtNode<UMaterialExpressionScalarParameter>(Material, -1300, 3720);
			Kind->ParameterName = TEXT("ClothTear");
			Kind->DefaultValue = 1.0f;
			Kind->bUseCustomPrimitiveData = true;
			Kind->PrimitiveDataIndex = MakeHumanGarmentTearIndex;
			ClothArtInput(Tears, TEXT("Tear"), Kind);
			ClothArtInput(Tears, TEXT("Marks"), ClothArtTexture(Material, Look.Marks, -1300, 3790));
			Tears->RebuildOutputs();
			auto* const Colour = ClothArtNode<UMaterialExpressionComponentMask>(Material, -600, 3500);
			Colour->R = Colour->G = Colour->B = 1;
			Colour->A = 0;
			Colour->Input.Connect(0, Tears);
			auto* const Matt = ClothArtNode<UMaterialExpressionComponentMask>(Material, -600, 3600);
			Matt->R = Matt->G = Matt->B = 0;
			Matt->A = 1;
			Matt->Input.Connect(0, Tears);
			Data->BaseColor.Connect(0, Colour);
			Data->Roughness.Connect(0, Matt);
		}
		if (!Wrinkles && Data->Normal.Expression && Material->bTangentSpaceNormal)
		{
			// (An older run's node turned the normal and nothing else: it gives way.)
			UMaterialExpressionCustom* const Older = ClothArtFind(Material, TEXT("ClothWornNormal"));
			UMaterialExpression* Normal = Data->Normal.Expression;
			int32 NormalOutput = Data->Normal.OutputIndex;
			if (Older && Normal == Older && Older->Inputs.Num() > 0 && Older->Inputs[0].Input.Expression)
			{
				Normal = Older->Inputs[0].Input.Expression;
				NormalOutput = Older->Inputs[0].Input.OutputIndex;
			}
			auto* const Turn = ClothArtNode<UMaterialExpressionVertexInterpolator>(Material, -1300, 3100);
			Turn->Input.Connect(1, Points);
			auto* const Folds = ClothArtCustom(Material, TEXT("ClothWrinkle"), Texts.Wrinkles, TEXT("Shade"), -900, 3100);
			Folds->AdditionalOutputs[0].OutputType = CMOT_Float1;
			ClothArtInput(Folds, TEXT("Slot"), Slot(3300));
			ClothArtInput(Folds, TEXT("Rest"), Rest);
			ClothArtInput(Folds, TEXT("P"), ClothArtNode<UMaterialExpressionWorldPosition>(Material, -1300, 3180));
			ClothArtInput(Folds, TEXT("Nrm"), Normal, NormalOutput);
			ClothArtInput(Folds, TEXT("Turn"), Turn);
			ClothArtInput(Folds, TEXT("Near"), ClothArtTexture(Material, Look.Live, -1300, 3250));
			Folds->RebuildOutputs();
			Data->Normal.Connect(0, Folds);
			if (Data->BaseColor.Expression)
			{
				auto* const Shaded = ClothArtNode<UMaterialExpressionMultiply>(Material, -300, 3300);
				Shaded->A.Connect(Data->BaseColor.OutputIndex, Data->BaseColor.Expression);
				Shaded->B.Connect(1, Folds);
				Data->BaseColor.Connect(0, Shaded);
			}
		}
		return true;
	}

	// ---- models --------------------------------------------------------------------------------------------------------

	std::vector<ClothRule::ModelPart> ClothArtRead(const FMeshDescription& Mesh)
	{
		std::vector<ClothRule::ModelPart> Parts;
		const FStaticMeshConstAttributes Attributes(Mesh);
		const auto Positions = Attributes.GetVertexPositions();
		const auto Normals = Attributes.GetVertexInstanceNormals();
		const auto UVs = Attributes.GetVertexInstanceUVs();
		const auto Colours = Attributes.GetVertexInstanceColors();
		const auto Slots = Attributes.GetPolygonGroupMaterialSlotNames();
		for (const FPolygonGroupID Group : Mesh.PolygonGroups().GetElementIDs())
		{
			ClothRule::ModelPart Part;
			Part.slot = ClothArtUtf8(Slots[Group].ToString());
			TMap<FVertexInstanceID, int32> Points;
			for (const FTriangleID Triangle : Mesh.GetPolygonGroupTriangles(Group))
			{
				const TArrayView<const FVertexInstanceID> Corners = Mesh.GetTriangleVertexInstances(Triangle);
				// The same numbers face the other way round in Unreal's left-handed space.
				for (const int32 K : {0, 2, 1})
				{
					const FVertexInstanceID Corner = Corners[K];
					const int32* Known = Points.Find(Corner);
					if (!Known)
					{
						ClothRule::ModelPoint Point;
						const FVector3f At = Positions[Mesh.GetVertexInstanceVertex(Corner)] * 0.01f;
						const FVector3f Out = Normals[Corner];
						const FVector2f UV = UVs.Get(Corner, 0);
						const FVector4f Colour = Colours[Corner];
						Point.at = {At.X, At.Y, At.Z};
						Point.normal = {Out.X, Out.Y, Out.Z};
						Point.u = UV.X;
						Point.v = UV.Y;
						Point.colour[0] = Colour.X;
						Point.colour[1] = Colour.Y;
						Point.colour[2] = Colour.Z;
						Point.colour[3] = Colour.W;
						Known = &Points.Add(Corner, static_cast<int32>(Part.points.size()));
						Part.points.push_back(Point);
					}
					Part.corners.push_back(*Known);
				}
			}
			Parts.push_back(MoveTemp(Part));
		}
		return Parts;
	}

	void ClothArtWrite(FMeshDescription& Mesh, const std::vector<ClothRule::ModelPart>& Parts)
	{
		Mesh.Empty();
		FStaticMeshAttributes Attributes(Mesh);
		Attributes.Register();
		auto Positions = Attributes.GetVertexPositions();
		auto Normals = Attributes.GetVertexInstanceNormals();
		auto UVs = Attributes.GetVertexInstanceUVs();
		auto Colours = Attributes.GetVertexInstanceColors();
		auto Slots = Attributes.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(ClothShared::FirstCoordinate + 3);
		for (const ClothRule::ModelPart& Part : Parts)
		{
			const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
			Slots[Group] = FName(UTF8_TO_TCHAR(Part.slot.c_str()));
			TArray<FVertexInstanceID> Corners;
			Corners.Reserve(static_cast<int32>(Part.points.size()));
			for (const ClothRule::ModelPoint& Point : Part.points)
			{
				const FVertexID Vertex = Mesh.CreateVertex();
				Positions[Vertex] = FVector3f(Point.at.x, Point.at.y, Point.at.z) * 100.0f;
				const FVertexInstanceID Corner = Mesh.CreateVertexInstance(Vertex);
				Normals[Corner] = FVector3f(Point.normal.x, Point.normal.y, Point.normal.z).GetSafeNormal();
				UVs.Set(Corner, 0, FVector2f(Point.u, Point.v));
				for (int32 K = 0; K < 3; ++K)
				{
					UVs.Set(Corner, ClothShared::FirstCoordinate + K, FVector2f(Point.cloth[K * 2], Point.cloth[K * 2 + 1]));
				}
				Colours[Corner] = FVector4f(Point.colour[0], Point.colour[1], Point.colour[2], Point.colour[3]);
				Corners.Add(Corner);
			}
			for (size_t K = 0; K + 2 < Part.corners.size(); K += 3)
			{
				const int32 A = Part.corners[K];
				const int32 B = Part.corners[K + 2];
				const int32 C = Part.corners[K + 1];
				if (A != B && B != C && A != C)
				{
					Mesh.CreateTriangle(Group, {Corners[A], Corners[B], Corners[C]});
				}
			}
		}
	}

	/** True when the model already has its cloth's numbers. */
	bool ClothArtDressed(const FMeshDescription& Mesh)
	{
		const FStaticMeshConstAttributes Attributes(Mesh);
		const auto UVs = Attributes.GetVertexInstanceUVs();
		if (UVs.GetNumChannels() < ClothShared::FirstCoordinate + 3)
		{
			return false;
		}
		for (const FVertexInstanceID Corner : Mesh.VertexInstances().GetElementIDs())
		{
			if (UVs.Get(Corner, ClothShared::FirstCoordinate + 1).X > ClothRule::kPieceMark - 0.5f)
			{
				return true;
			}
		}
		return false;
	}

	/** Dresses a model at all its detail levels. `Was` its materials before, by slot, where an earlier run changed them. */
	TSharedPtr<FJsonObject> ClothArtModel(UStaticMesh* Mesh, const std::vector<ClothRule::PieceRule>& Pieces, const ClothRule::Rules& Rules, const TSharedPtr<FJsonObject>& Was, FClothArtLook& Look)
	{
		const std::string Name = ClothArtUtf8(Mesh->GetName());
		std::vector<ClothRule::PieceFound> Finest;
		TSet<FName> Slots;
		float Largest = 0.0f;
		for (int32 Lod = 0; Lod < Mesh->GetNumSourceModels(); ++Lod)
		{
			FMeshDescription* const Description = Mesh->GetMeshDescription(Lod);
			if (!Description)
			{
				continue;  // a level Unreal makes from the one before
			}
			const FStaticMeshConstAttributes Attributes(*Description);
			if (Lod == 0 && !Was.IsValid() && Attributes.GetVertexInstanceUVs().GetNumChannels() > 1)
			{
				UE_LOG(LogClothArt, Display, TEXT("%s: its second picture coordinates give way to the cloth's"), *Mesh->GetName());
			}
			std::vector<ClothRule::ModelPart> Parts = ClothArtRead(*Description);
			std::vector<ClothRule::PieceFound> Found;
			size_t From = 0;
			while (const ClothRule::PieceRule* Rule = ClothRule::pieceRuleFor(Pieces, Name, From))
			{
				const std::vector<ClothRule::PieceFound> More = ClothRule::dressModel(*Rule, Rules, Parts, Lod);
				Found.insert(Found.end(), More.begin(), More.end());
			}
			if (Lod == 0)
			{
				if (Found.empty())
				{
					UE_LOG(LogClothArt, Warning, TEXT("%s: no cloth found on it"), *Mesh->GetName());
					return nullptr;
				}
				Finest = Found;
				for (const ClothRule::PieceFound& Piece : Finest)
				{
					Largest = FMath::Max3(Largest, Piece.width, Piece.height);
				}
			}
			else
			{
				ClothRule::samePieces(Finest, Found, Parts);
			}
			for (const ClothRule::ModelPart& Part : Parts)
			{
				for (const ClothRule::ModelPoint& Point : Part.points)
				{
					if (Point.cloth[2] > ClothRule::kPieceMark - 0.5f)
					{
						Slots.Add(FName(UTF8_TO_TCHAR(Part.slot.c_str())));
						break;
					}
				}
			}
			ClothArtWrite(*Description, Parts);
			Mesh->GetSourceModel(Lod).BuildSettings.bRecomputeNormals = false;
			Mesh->GetSourceModel(Lod).BuildSettings.bGenerateLightmapUVs = false;
			Mesh->CommitMeshDescription(Lod);
		}

		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		const TSharedRef<FJsonObject> Before = MakeShared<FJsonObject>();
		for (FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			if (!Slots.Contains(Slot.ImportedMaterialSlotName) && !Slots.Contains(Slot.MaterialSlotName))
			{
				continue;
			}
			FString Original = Slot.MaterialInterface ? Slot.MaterialInterface->GetPathName() : FString();
			if (Original.IsEmpty() || Original.StartsWith(ClothShared::Folder))
			{
				if (!Was.IsValid() || !Was->TryGetStringField(Slot.MaterialSlotName.ToString(), Original))
				{
					UE_LOG(LogClothArt, Warning, TEXT("STIFF: %s has no material on %s; run the step that imports it again"), *Mesh->GetName(), *Slot.MaterialSlotName.ToString());
					++Look.Stiff;
					continue;
				}
			}
			Before->SetStringField(Slot.MaterialSlotName.ToString(), Original);
			if (UMaterialInterface* Cloth = ClothArtMaterial(Look, LoadObject<UMaterialInterface>(nullptr, *Original)))
			{
				Slot.MaterialInterface = Cloth;
			}
		}
		// What it may blow out to, or it would vanish at the edge of the picture.
		const FVector Room(FMath::Min(Largest, ClothArtFurthest) * 100.0f);
		Mesh->SetPositiveBoundsExtension(Room);
		Mesh->SetNegativeBoundsExtension(Room);
		Mesh->Build(true);
		Mesh->PostEditChange();

		TArray<TSharedPtr<FJsonValue>> List;
		for (const ClothRule::PieceFound& Piece : Finest)
		{
			const TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
			One->SetNumberField(TEXT("hang"), Piece.hang);
			One->SetNumberField(TEXT("width"), Piece.width);
			One->SetNumberField(TEXT("height"), Piece.height);
			One->SetNumberField(TEXT("yaw"), Piece.yaw);
			One->SetNumberField(TEXT("x"), Piece.top.x);
			One->SetNumberField(TEXT("y"), Piece.top.y);
			One->SetNumberField(TEXT("z"), Piece.top.z);
			List.Add(MakeShared<FJsonValueObject>(One));
		}
		Out->SetArrayField(TEXT("pieces"), List);
		Out->SetObjectField(TEXT("materials"), Before);
		return Out;
	}
}

UClothArtCommandlet::UClothArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UClothArtCommandlet::Main(const FString& Params)
{
	const FString Repo = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("..")));
	const FString Shaders = FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("ColonySim/Source/ColonySim/Public/ColonySim"));
	const FString RulesText = ClothArtText(Repo / TEXT("data/defs/Rules/ClothRules.json"));
	const FString PiecesText = ClothArtText(Repo / TEXT("assets/cloth_pieces.json"));
	const FString Shader = ClothArtText(Shaders / TEXT("ClothShader.hlsl"));
	const FString PointBody = ClothArtText(Shaders / TEXT("ClothVertex.hlsl"));
	const FString SurfaceBody = ClothArtText(Shaders / TEXT("ClothPixel.hlsl"));
	const FString WornBody = ClothArtText(Shaders / TEXT("ClothWorn.hlsl"));
	const FString WrinkleBody = ClothArtText(Shaders / TEXT("ClothWrinkle.hlsl"));
	const FString FoldsBody = ClothArtText(Shaders / TEXT("ClothFolds.hlsl"));
	const FString DamageBody = ClothArtText(Shaders / TEXT("ClothDamage.hlsl"));
	ClothRule::Rules Rules;
	ClothRule::MotionShape Shape;
	std::vector<ClothRule::PieceRule> Pieces;
	std::string Error;
	if (!ClothRule::readRules(ClothArtUtf8(RulesText), Rules, Error) || !ClothRule::readMotionShape(ClothArtUtf8(RulesText), Shape) ||
		!ClothRule::readPieceRules(ClothArtUtf8(PiecesText), Pieces, Error) || Shader.IsEmpty() || PointBody.IsEmpty() || SurfaceBody.IsEmpty() || WornBody.IsEmpty() ||
		WrinkleBody.IsEmpty() || FoldsBody.IsEmpty() || DamageBody.IsEmpty())
	{
		UE_LOG(LogClothArt, Error, TEXT("The cloth rules, the list of pieces or the shader text cannot be read: %s"), UTF8_TO_TCHAR(Error.c_str()));
		return 1;
	}

	// What an earlier run left: which models it did, with what rules, and their materials from before.
	const FString ModelsFile = FPaths::Combine(FPaths::ProjectContentDir(), ClothShared::ModelsFile);
	TSharedPtr<FJsonObject> Old;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ClothArtText(ModelsFile)), Old);
	const FString FilmStamp = FMD5::HashAnsiString(*FString::Printf(TEXT("%d %s"), ClothArtVersion, *RulesText));
	const FString ModelStamp = FMD5::HashAnsiString(*(FilmStamp + PiecesText + Shader + PointBody + SurfaceBody));
	const bool bForce = Params.Contains(TEXT("-Force"));
	const bool bFilmKept = !bForce && Old.IsValid() && Old->HasTypedField<EJson::String>(TEXT("film")) && Old->GetStringField(TEXT("film")) == FilmStamp;
	const bool bModelsKept = !bForce && Old.IsValid() && Old->HasTypedField<EJson::String>(TEXT("stamp")) && Old->GetStringField(TEXT("stamp")) == ModelStamp;
	const TSharedPtr<FJsonObject>* OldModels = nullptr;
	if (Old.IsValid())
	{
		Old->TryGetObjectField(TEXT("models"), OldModels);
	}

	FClothArtLook Look;
	Look.PointCode = UTF8_TO_TCHAR(ClothRule::vertexCode(Rules, Shape, ClothArtUtf8(Shader), ClothArtUtf8(PointBody)).c_str());
	Look.SurfaceCode = SurfaceBody;
	const auto Pictures = [&Look, &Shape]()
	{
		Look.Film = LoadObject<UTexture2D>(nullptr, ClothShared::FilmPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Look.Live = LoadObject<UTexture2D>(nullptr, ClothShared::LivePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Look.Crease = LoadObject<UTexture2D>(nullptr, ClothShared::CreasePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Look.Marks = LoadObject<UTexture2D>(nullptr, ClothShared::MarksPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		return Look.Film && Look.Live && Look.Crease && Look.Marks && Look.Live->Source.GetSizeX() == Shape.cols * ClothRule::kLiveSides &&
			Look.Live->Source.GetSizeY() == ClothRule::kLiveTop + ClothRule::kLiveSlots * Shape.rows;
	};
	const bool bFilmFile = IFileManager::Get().FileExists(*FPaths::Combine(FPaths::ProjectContentDir(), ClothShared::FilmFile));
	if ((!bFilmKept || !bFilmFile || !Pictures()) && (!ClothArtPictures(Rules, Shape) || !Pictures()))
	{
		UE_LOG(LogClothArt, Error, TEXT("The cloth's films could not be made"));
		return 1;
	}
	UWetLookCommandlet::MakeWeather();
	Look.Wind = LoadObject<UMaterialParameterCollection>(nullptr, ClothShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Look.Weather = LoadObject<UMaterialParameterCollection>(nullptr, WetnessShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Look.Cover = LoadObject<UTexture2D>(nullptr, WetnessShared::CoverPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Look.Wind || !Look.Wind->GetParameterId(ClothShared::GoParam).IsValid() || !Look.Weather || !Look.Cover)
	{
		UE_LOG(LogClothArt, Error, TEXT("The wind (MPC_Wind, -run=FoliageMaterials) or the weather (MPC_Weather, T_WeatherCover) is not there"));
		return 1;
	}

	// The models of the list that are on this PC.
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(ClothArtRoot));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	TArray<FAssetData> Assets;
	Registry.GetAssets(Filter, Assets);
	Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.GetObjectPathString() < B.GetObjectPathString(); });

	const TSharedRef<FJsonObject> Models = MakeShared<FJsonObject>();
	int32 Done = 0;
	int32 Kept = 0;
	int32 Cloths = 0;
	for (const FAssetData& Asset : Assets)
	{
		size_t From = 0;
		if (!ClothRule::pieceRuleFor(Pieces, ClothArtUtf8(Asset.AssetName.ToString()), From))
		{
			continue;
		}
		const FString Path = Asset.GetObjectPathString();
		const TSharedPtr<FJsonObject>* Before = nullptr;
		if (OldModels)
		{
			(*OldModels)->TryGetObjectField(Path, Before);
		}
		UStaticMesh* const Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		const FMeshDescription* const Finest = Mesh && Mesh->GetNumSourceModels() > 0 ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Finest)
		{
			continue;
		}
		const bool bDressed = ClothArtDressed(*Finest);
		if (bDressed && Before && bModelsKept)
		{
			Models->SetObjectField(Path, *Before);
			++Kept;
			continue;
		}
		const TSharedPtr<FJsonObject>* Materials = nullptr;
		if (bDressed && Before)
		{
			(*Before)->TryGetObjectField(TEXT("materials"), Materials);
		}
		const TStrongObjectPtr<UStaticMesh> KeepMesh(Mesh);
		const TSharedPtr<FJsonObject> Made = ClothArtModel(Mesh, Pieces, Rules, Materials ? *Materials : TSharedPtr<FJsonObject>(), Look);
		if (!Made.IsValid())
		{
			continue;
		}
		Look.Failures += ClothArtSave(Mesh) ? 0 : 1;
		Models->SetObjectField(Path, Made);
		Cloths += Made->GetArrayField(TEXT("pieces")).Num();
		++Done;
		UE_LOG(LogClothArt, Display, TEXT("%s: %d cloths"), *Mesh->GetName(), Made->GetArrayField(TEXT("pieces")).Num());
	}

	// What people wear: only the masters, so no garment is made again.
	FClothArtWorn Worn;
	Worn.Points = UTF8_TO_TCHAR(ClothRule::wornCode(Shape, ClothArtUtf8(WornBody)).c_str());
	Worn.Wrinkles = UTF8_TO_TCHAR(ClothRule::wrinkleCode(Shape, ClothArtUtf8(DamageBody), ClothArtUtf8(FoldsBody), ClothArtUtf8(WrinkleBody)).c_str());
	Worn.Damage = UTF8_TO_TCHAR(ClothRule::damageCode(ClothArtUtf8(DamageBody)).c_str());
	for (const FString& Path : {FString(MakeHumanGarmentFolder) / TEXT("M_MH_Garment.M_MH_Garment"), FString(MakeHumanSuitFolder) / TEXT("M_SuitPlate.M_SuitPlate")})
	{
		UMaterial* const Master = LoadObject<UMaterial>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Master && ClothArtGarments(Master, Worn, Look))
		{
			UMaterialEditingLibrary::RecompileMaterial(Master);
			Look.Failures += ClothArtSave(Master) ? 0 : 1;
			UE_LOG(LogClothArt, Display, TEXT("%s: its clothes can move, wrinkle and tear"), *Path);
		}
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("film"), FilmStamp);
	Root->SetStringField(TEXT("stamp"), ModelStamp);
	Root->SetObjectField(TEXT("models"), Models);
	FString Text;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text));
	if (!FFileHelper::SaveStringToFile(Text, *ModelsFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogClothArt, Error, TEXT("FAILED to save %s"), *ModelsFile);
		++Look.Failures;
	}
	if (Done > 0 && Look.Stiff > 0 && Look.Stiff >= Look.Made.Num())
	{
		UE_LOG(LogClothArt, Error, TEXT("Not one material could be made cloth"));
		++Look.Failures;
	}
	UE_LOG(LogClothArt, Display, TEXT("ClothArt: %d models dressed (%d cloths, %d materials), %d done before, %d stiff, %d failures"), Done, Cloths, Look.Made.Num(), Kept, Look.Stiff, Look.Failures);
	return Look.Failures == 0 ? 0 : 1;
}
