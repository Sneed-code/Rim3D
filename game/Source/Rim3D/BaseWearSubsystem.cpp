#include "BaseWearSubsystem.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif

#include "ColonySim/BaseWear.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

#include "FrameCost.h"
#include "SimSubsystem.h"
#include "WetnessShared.h"

namespace
{
	TAutoConsoleVariable<int32> GBaseWearLevel(
		TEXT("Gfx.BaseWear"), 2,
		TEXT("Wear on bases (rain streaks, moss, rust, scuffs, soot): 0 Off, 1 Low (faint), 2 High (as strong as the weather makes it)."), ECVF_Default);
	TAutoConsoleVariable<int32> GBaseWearDetail(
		TEXT("Gfx.SurfaceDetail"), 2,
		TEXT("Surface detail of what is built, from new: 0 Off, 1 Low (grain, tone, seams), 2 High (also dents and scratches that catch the light). Also the close-up grain of every model."), ECVF_Default);
	TAutoConsoleVariable<float> GBaseWearStrength(
		TEXT("Wear.Strength"), 1.0f, TEXT("Multiplies the wear drawn on bases, for looking at (1 normal, 0 to 2)."), ECVF_Default);

	FAutoConsoleCommandWithWorld GBaseWearDump(
		TEXT("Wear.Dump"), TEXT("Logs the state of the wear on bases: its textures, cells with marks, uploads."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const UBaseWearSubsystem* Wear = World ? World->GetSubsystem<UBaseWearSubsystem>() : nullptr;
			UE_LOG(LogTemp, Display, TEXT("Base wear: %s"), Wear ? *Wear->Describe() : TEXT("no subsystem in this world"));
		}));

	// Real seconds between looks at the sim's marks at the quickest (building all day long would write them every frame).
	constexpr float BaseWearInterval = 1.0f;
	constexpr int32 BaseWearTexelBytes = 4;
}

bool UBaseWearSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBaseWearSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBaseWearSubsystem, STATGROUP_Tickables);
}

void UBaseWearSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	Bridge = InCollection.InitializeDependency<USimSubsystem>();
}

void UBaseWearSubsystem::LoadAssets()
{
	if (!bAssetsTried)
	{
		bAssetsTried = true;
		Collection = LoadObject<UMaterialParameterCollection>(nullptr, WetnessShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		PiecesTexture = LoadObject<UTexture2D>(nullptr, WetnessShared::WearPiecesPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		GroundTexture = LoadObject<UTexture2D>(nullptr, WetnessShared::WearGroundPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		HeightTexture = LoadObject<UTexture2D>(nullptr, WetnessShared::WearHeightPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Collection || !PiecesTexture || !GroundTexture || !HeightTexture)
		{
			UE_LOG(LogTemp, Display, TEXT("Base wear: no wear textures (run -run=WetLook); bases stay new"));
		}
	}
	if (bUsable || !Collection || !PiecesTexture || !GroundTexture || !HeightTexture)
	{
		return;
	}
#if WITH_EDITOR
	// As the weather's cover: an editor build may still be building them, with a stand-in that has no format yet.
	UTexture* Compiling[] = {PiecesTexture.Get(), GroundTexture.Get(), HeightTexture.Get()};
	FTextureCompilingManager::Get().FinishCompilation(MakeArrayView(Compiling, UE_ARRAY_COUNT(Compiling)));
#endif
	const auto Fits = [](const UTexture2D* Texture, EPixelFormat Format)
	{
		return Texture->GetPixelFormat() == Format && Texture->GetSizeX() == WetnessShared::CoverSize && Texture->GetSizeY() == WetnessShared::CoverSize;
	};
	bUsable = Fits(PiecesTexture, PF_B8G8R8A8) && Fits(GroundTexture, PF_B8G8R8A8) && Fits(HeightTexture, PF_R32_FLOAT);
	if (bUsable)
	{
		for (FSheet* Sheet : {&Pieces, &Ground, &Heights})
		{
			Sheet->Texels.SetNumZeroed(WetnessShared::CoverSize * WetnessShared::CoverSize * BaseWearTexelBytes);
		}
		UE_LOG(LogTemp, Display, TEXT("Base wear: textures ready"));
	}
}

void UBaseWearSubsystem::Put(FSheet& Sheet, const uint8* From, int32 Width, int32 Height, int32 X, int32 Y)
{
	const int32 W = FMath::Min(Width, WetnessShared::CoverSize - X);
	const int32 H = FMath::Min(Height, WetnessShared::CoverSize - Y);
	for (int32 Row = 0; Row < H; ++Row)
	{
		uint8* To = Sheet.Texels.GetData() + (static_cast<SIZE_T>(Y + Row) * WetnessShared::CoverSize + X) * BaseWearTexelBytes;
		const uint8* Source = From + static_cast<SIZE_T>(Row) * Width * BaseWearTexelBytes;
		if (FMemory::Memcmp(To, Source, W * BaseWearTexelBytes) != 0)
		{
			FMemory::Memcpy(To, Source, W * BaseWearTexelBytes);
			Sheet.DirtyFrom = FMath::Min(Sheet.DirtyFrom, Y + Row);
			Sheet.DirtyTo = FMath::Max(Sheet.DirtyTo, Y + Row);
		}
	}
}

void UBaseWearSubsystem::Clear(FSheet& Sheet, int32 Width, int32 Height, int32 X, int32 Y)
{
	TArray<uint8> Nothing;
	Nothing.SetNumZeroed(Width * Height * BaseWearTexelBytes);
	Put(Sheet, Nothing.GetData(), Width, Height, X, Y);
}

void UBaseWearSubsystem::Send(FSheet& Sheet, UTexture2D* Texture)
{
	const FTextureResource* Resource = Texture ? Texture->GetResource() : nullptr;
	if (!Resource)
	{
		return;
	}
	if (Resource != Sheet.Sent)
	{
		Sheet.Sent = Resource;
		Sheet.DirtyFrom = 0;
		Sheet.DirtyTo = WetnessShared::CoverSize - 1;
	}
	if (Sheet.DirtyTo < Sheet.DirtyFrom)
	{
		return;
	}
	const int32 Pitch = WetnessShared::CoverSize * BaseWearTexelBytes;
	const int32 Rows = Sheet.DirtyTo - Sheet.DirtyFrom + 1;
	TArray<uint8>* Copy = new TArray<uint8>(Sheet.Texels.GetData() + static_cast<SIZE_T>(Sheet.DirtyFrom) * Pitch, Rows * Pitch);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, Sheet.DirtyFrom, 0, 0, WetnessShared::CoverSize, Rows);
	Texture->UpdateTextureRegions(0, 1, Region, Pitch, BaseWearTexelBytes, Copy->GetData(),
		[Copy](uint8*, const FUpdateTextureRegion2D* Regions)
		{
			delete Copy;
			delete Regions;
		});
	Sheet.DirtyFrom = MAX_int32;
	Sheet.DirtyTo = -1;
	++Uploads;
}

void UBaseWearSubsystem::WriteHeights(const colony::Map& Map)
{
	const int32 W = Map.width();
	const int32 H = Map.height();
	GroundSteps.SetNumUninitialized(W * H);
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			GroundSteps[Y * W + X] = FMath::RoundToFloat(Map.groundHeight(X, Y) * 128.0f) * 64.0f;
		}
	}
}

void UBaseWearSubsystem::WriteKinds(const colony::Sim& Sim, int32 Level, int32 X, int32 Y)
{
	const int32 W = Sim.map().width();
	const int32 H = Sim.map().height();
	if (Sim.baseWear().writeKinds(Level, LevelKinds))
	{
		Packed.SetNumUninitialized(W * H);
		for (int32 Cell = 0; Cell < W * H; ++Cell)
		{
			Packed[Cell] = static_cast<float>(LevelKinds[Cell]) + (Level == 0 ? GroundSteps[Cell] : 0.0f);
		}
		Put(Heights, reinterpret_cast<const uint8*>(Packed.GetData()), W, H, X, Y);
		bKindsShown[Level] = true;
	}
	else if (bKindsShown[Level])
	{
		Clear(Heights, W, H, X, Y);
		bKindsShown[Level] = false;
	}
}

void UBaseWearSubsystem::WriteLevel(const colony::Sim& Sim, int32 Level)
{
	if (Level > 0 && Stride == 0)
	{
		return;
	}
	const int32 W = Sim.map().width();
	const int32 H = Sim.map().height();
	const int32 X = (Level % 2) * Stride;
	const int32 Y = (Level / 2) * Stride;
	const double Start = FPlatformTime::Seconds();
	if (Sim.baseWear().writeTexels(Level, LevelPieces, LevelGround))
	{
		Put(Pieces, LevelPieces.data(), W, H, X, Y);
		Put(Ground, LevelGround.data(), W, H, X, Y);
		bLevelShown[Level] = true;
	}
	else if (bLevelShown[Level])
	{
		// The last thing on this storey is gone.
		Clear(Pieces, W, H, X, Y);
		Clear(Ground, W, H, X, Y);
		bLevelShown[Level] = false;
	}
	WriteKinds(Sim, Level, X, Y);
	++Writes;
	LastWriteMs = static_cast<float>((FPlatformTime::Seconds() - Start) * 1000.0);
}

void UBaseWearSubsystem::PushParameters()
{
	const int32 Setting = FMath::Clamp(GBaseWearLevel.GetValueOnGameThread(), 0, 2);
	const float Strength = (Setting == 0 ? 0.0f : (Setting == 1 ? 0.55f : 1.0f)) * FMath::Clamp(GBaseWearStrength.GetValueOnGameThread(), 0.0f, 2.0f);
	const int32 DetailSetting = FMath::Clamp(GBaseWearDetail.GetValueOnGameThread(), 0, 2);
	const float Detail = DetailSetting == 0 ? 0.0f : (DetailSetting == 1 ? 0.6f : 1.0f);
	if (Strength == WrittenStrength && Detail == WrittenDetail && Stride == WrittenStride)
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* Instance = GetWorld()->GetParameterCollectionInstance(Collection))
	{
		// Where cell (0, 0) lies is in CoverMap, which UWetnessSubsystem keeps up to date.
		Instance->SetVectorParameterValue(WetnessShared::WearMapParam, FLinearColor(Strength, static_cast<float>(Stride), Detail, 0.0f));
		Instance->SetScalarParameterValue(WetnessShared::MicroParam, Detail);
		WrittenDetail = Detail;
		WrittenStrength = Strength;
		WrittenStride = Stride;
	}
}

void UBaseWearSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("base wear");
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	LoadAssets();
	if (!bUsable)
	{
		return;
	}
	const colony::Map& Map = Sim->map();
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		// A new game or a load: nothing of the last one stays.
		BuiltGeneration = Source->GetSimGeneration();
		Stride = FMath::Max(Map.width(), Map.height()) <= WetnessShared::CoverSize / 2 ? WetnessShared::CoverSize / 2 : 0;
		Clear(Pieces, WetnessShared::CoverSize, WetnessShared::CoverSize, 0, 0);
		Clear(Ground, WetnessShared::CoverSize, WetnessShared::CoverSize, 0, 0);
		Clear(Heights, WetnessShared::CoverSize, WetnessShared::CoverSize, 0, 0);
		WearChanges = BuildingChanges = EarthChanges = FloorChanges = ~0ULL;
		NextLevel = colony::Map::kLevels;
		SinceWrite = BaseWearInterval;
	}
	PushParameters();
	if (WrittenStrength <= 0.0f && WrittenDetail <= 0.0f)
	{
		return;
	}
	SinceWrite += DeltaTime;
	const colony::BaseWear& Wear = Sim->baseWear();
	const uint64 Floors = Sim->floors().changes() + Map.upperFloorChanges();
	if (NextLevel >= colony::Map::kLevels && SinceWrite >= BaseWearInterval &&
		(Wear.changes() != WearChanges || Map.buildingChanges() != BuildingChanges || Map.earthChanges() != EarthChanges || Floors != FloorChanges))
	{
		if (Map.earthChanges() != EarthChanges)
		{
			WriteHeights(Map);
		}
		WearChanges = Wear.changes();
		BuildingChanges = Map.buildingChanges();
		EarthChanges = Map.earthChanges();
		FloorChanges = Floors;
		NextLevel = 0;
		SinceWrite = 0.0f;
	}
	if (NextLevel < colony::Map::kLevels)
	{
		WriteLevel(*Sim, NextLevel);
		++NextLevel;
	}
	Send(Pieces, PiecesTexture);
	Send(Ground, GroundTexture);
	Send(Heights, HeightTexture);
}

FString UBaseWearSubsystem::Describe() const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	return FString::Printf(TEXT("textures %s, strength %.2f, detail %.1f, %d cells of buildings and %d of floors and paths marked, wet spell %.2f, %d writes (last %.2f ms), %d uploads"),
		bUsable ? TEXT("ready") : TEXT("MISSING"), WrittenStrength, WrittenDetail, Sim ? static_cast<int32>(Sim->baseWear().pieceCount()) : 0,
		Sim ? static_cast<int32>(Sim->baseWear().groundCount()) : 0, Sim ? Sim->baseWear().wetSpell() : 0.0f, Writes, LastWriteMs, Uploads);
}
