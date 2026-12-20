#include "GroundSurfaceSubsystem.h"

#include "Async/ParallelFor.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Weather.h"

#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "TerrainSubsystem.h"

namespace
{
	TAutoConsoleVariable<int32> GGroundDetail(
		TEXT("Gfx.GroundDetail"), 2,
		TEXT("Ground detail: 0 Off (the old ground), 1 Low (scanned mud layer, height blending), 2 High (plus parallax depth on mud and ruts)."), ECVF_Default);
	TAutoConsoleVariable<int32> GGroundPuddles(
		TEXT("Gfx.Puddles"), 2, TEXT("Puddles after rain: 0 Off, 1 Low (still water that reflects), 2 High (plus rain rings while it rains)."), ECVF_Default);
	TAutoConsoleVariable<int32> GGroundTracks(
		TEXT("Gfx.MudTracks"), 2,
		TEXT("Tracks worn into the ground by walking: 0 Off, 1 Low (ground updated every 4 real seconds), 2 High (every second)."), ECVF_Default);
	TAutoConsoleVariable<float> GGroundRain(
		TEXT("Ground.Rain"), -1.0f, TEXT("A fixed rain rate for the puddles (0 dry, 0.5 rain, 1 thunderstorm) for looking at; -1 follows the weather."), ECVF_Default);
	TAutoConsoleVariable<float> GGroundSpeed(
		TEXT("Ground.Speed"), 1.0f, TEXT("Runs the puddles and tracks this many times faster than game time (for looking at; 1 normal)."), ECVF_Default);

	FAutoConsoleCommandWithWorld GGroundDump(
		TEXT("Ground.Dump"), TEXT("Logs the wet ground state: puddle and track cells, updates, uploads, graphics levels."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const UGroundSurfaceSubsystem* Ground = World ? World->GetSubsystem<UGroundSurfaceSubsystem>() : nullptr;
			UE_LOG(LogTemp, Display, TEXT("Ground: %s"), Ground ? *Ground->Describe() : TEXT("no subsystem in this world"));
		}));

	// Rows per parallel task.
	constexpr int32 GroundRowsPerTask = 32;

	int32 GroundLevel(const TAutoConsoleVariable<int32>& Var)
	{
		return FMath::Clamp(Var.GetValueOnGameThread(), 0, 2);
	}

	float GroundJsonNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name, float Fallback)
	{
		double Value = Fallback;
		return Object.IsValid() && Object->TryGetNumberField(Name, Value) ? static_cast<float>(Value) : Fallback;
	}
}

bool UGroundSurfaceSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGroundSurfaceSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGroundSurfaceSubsystem, STATGROUP_Tickables);
}

void UGroundSurfaceSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	Bridge = InCollection.InitializeDependency<USimSubsystem>();
	InCollection.InitializeDependency<USkySubsystem>();
	InCollection.InitializeDependency<UTerrainSubsystem>();
}

void UGroundSurfaceSubsystem::Deinitialize()
{
	StateTexture = nullptr;
	Super::Deinitialize();
}

int32 UGroundSurfaceSubsystem::GetDetailLevel() const { return GroundLevel(GGroundDetail); }
int32 UGroundSurfaceSubsystem::GetPuddleLevel() const { return GroundLevel(GGroundPuddles); }
int32 UGroundSurfaceSubsystem::GetTrackLevel() const { return GroundLevel(GGroundTracks); }

void UGroundSurfaceSubsystem::LoadTuning()
{
	bTuningLoaded = true;
	const USimSubsystem* Source = Bridge.Get();
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!Source || !FFileHelper::LoadFileToString(Text, *(Source->GetDataRoot() / TEXT("look.json"))) ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return;
	}
	const TSharedPtr<FJsonObject>* Found = nullptr;
	if (!Root->TryGetObjectField(TEXT("groundSurface"), Found) || !Found)
	{
		return;
	}
	const TSharedPtr<FJsonObject>& J = *Found;
	colony::GroundSurfaceTuning T;
	T.rainMmPerHour = GroundJsonNumber(J, TEXT("rainMmPerHour"), T.rainMmPerHour);
	T.runoffGain = GroundJsonNumber(J, TEXT("runoffGain"), T.runoffGain);
	T.maxHollowM = GroundJsonNumber(J, TEXT("maxHollowM"), T.maxHollowM);
	T.microReliefM = GroundJsonNumber(J, TEXT("microReliefM"), T.microReliefM);
	T.microCellM = GroundJsonNumber(J, TEXT("microCellM"), T.microCellM);
	T.rutDepthM = GroundJsonNumber(J, TEXT("rutDepthM"), T.rutDepthM);
	T.evaporateMmPerHour = GroundJsonNumber(J, TEXT("evaporateMmPerHour"), T.evaporateMmPerHour);
	T.stepWear = GroundJsonNumber(J, TEXT("stepWear"), T.stepWear);
	T.regrowDays = GroundJsonNumber(J, TEXT("regrowDays"), T.regrowDays);
	const TSharedPtr<FJsonObject>* Soak = nullptr;
	if (J->TryGetObjectField(TEXT("soakMmPerHour"), Soak) && Soak)
	{
		const TCHAR* const Names[colony::kSurfaceKindCount] = {TEXT("none"), TEXT("soil"), TEXT("sand"), TEXT("mud"), TEXT("marsh"), TEXT("hard")};
		for (int32 I = 0; I < colony::kSurfaceKindCount; ++I)
		{
			T.soakMmPerHour[I] = GroundJsonNumber(*Soak, Names[I], T.soakMmPerHour[I]);
		}
	}
	Surface.setTuning(T);
}

void UGroundSurfaceSubsystem::Rebuild()
{
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	if (!bTuningLoaded)
	{
		LoadTuning();
	}
	BuiltGeneration = Source->GetSimGeneration();
	BuiltSim = Sim;
	const colony::Map& Map = Sim->map();
	Surface.resetFrom(Map, &Sim->floors(), Sim->seed() ^ 0x67A0D5EEDULL);
	LastCell.Reset();
	LastGameSeconds = -1.0;
	PendingGameSeconds = 0.0f;
	SinceUpdate = 1.0e6f;
	bWasActive = true;
	Updates = 0;
	Uploads = 0;

	const int32 W = Surface.width();
	const int32 H = Surface.height();
	StateTexture = nullptr;
	if (W <= 0 || H <= 0)
	{
		return;
	}
	StateTexture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, TEXT("T_GroundState"));
	if (StateTexture)
	{
		StateTexture->SRGB = false;
		StateTexture->Filter = TF_Bilinear;
		StateTexture->AddressX = TA_Clamp;
		StateTexture->AddressY = TA_Clamp;
		StateTexture->NeverStream = true;
		StateTexture->UpdateResource();
	}
	Texels.SetNumZeroed(W * H * 4);
}

void UGroundSurfaceSubsystem::RecordSteps()
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || GroundLevel(GGroundTracks) == 0)
	{
		LastCell.Reset();
		return;
	}
	TSet<uint32> Seen;
	for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed || View.level != 0 || View.outside ||
			View.riding != 0 || View.climb > 0.0f)
		{
			continue;
		}
		const int32 X = FMath::FloorToInt32(View.x);
		const int32 Y = FMath::FloorToInt32(View.y);
		if (!Surface.inside(X, Y))
		{
			continue;
		}
		const uint32 Id = static_cast<uint32>(entt::to_integral(View.id));
		const uint32 Packed = (static_cast<uint32>(X) << 16) | static_cast<uint32>(Y & 0xFFFF);
		Seen.Add(Id);
		uint32* Last = LastCell.Find(Id);
		if (!Last)
		{
			LastCell.Add(Id, Packed);
			continue;
		}
		if (*Last != Packed)
		{
			*Last = Packed;
			Surface.footstep(View.x, View.y);
			++Steps;
		}
	}
	for (auto It = LastCell.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

void UGroundSurfaceSubsystem::Update(float GameSeconds)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	const double Start = FPlatformTime::Seconds();
	const colony::Map& Map = Sim->map();
	const colony::Floors* Floors = &Sim->floors();
	const float RainOverride = GGroundRain.GetValueOnGameThread();
	const float Rain = RainOverride >= 0.0f ? RainOverride : Sim->weather().effects().rainRate;
	const float Temperature = Source->GetCurrentSnapshot().outdoorTemperature;
	const bool bPuddles = GroundLevel(GGroundPuddles) > 0;
	const int32 H = Surface.height();
	const int32 W = Surface.width();
	const int32 Tasks = FMath::DivideAndRoundUp(H, GroundRowsPerTask);
	// The ground's kind and cover are read again with each update (walls built, floors laid, roofs put up), then the
	// rows step. Each task owns its rows, so no two touch the same cell. The sim does not step while this runs.
	ParallelFor(Tasks, [this, &Map, Floors, Rain, Temperature, GameSeconds, bPuddles, W, H](int32 Task)
	{
		const int32 Begin = Task * GroundRowsPerTask;
		const int32 End = FMath::Min(Begin + GroundRowsPerTask, H);
		for (int32 Y = Begin; Y < End; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				const colony::SurfaceKind Kind = colony::GroundSurface::kindOf(Map, Floors, X, Y);
				if (Kind != Surface.kind(X, Y))
				{
					Surface.setKind(X, Y, Kind);
				}
				Surface.setCovered(X, Y, Map.roof(colony::CellPos{X, Y, 0}) != colony::Roof::None);
			}
		}
		Surface.stepRows(Begin, End, GameSeconds, bPuddles ? Rain : 0.0f, Temperature);
	});
	++Updates;
	LastStepMs = static_cast<float>((FPlatformTime::Seconds() - Start) * 1000.0);
}

void UGroundSurfaceSubsystem::Upload()
{
	if (!StateTexture || !StateTexture->GetResource())
	{
		return;
	}
	const bool bActive = Surface.active();
	// Nothing changed since a dry, untrodden map was last sent.
	if (!bActive && !bWasActive)
	{
		return;
	}
	bWasActive = bActive;
	const int32 W = Surface.width();
	const int32 H = Surface.height();
	const int32 Tasks = FMath::DivideAndRoundUp(H, GroundRowsPerTask);
	uint8* Out = Texels.GetData();
	ParallelFor(Tasks, [this, Out, W, H](int32 Task)
	{
		const int32 Begin = Task * GroundRowsPerTask;
		const int32 End = FMath::Min(Begin + GroundRowsPerTask, H);
		Surface.writeTexels(Out + static_cast<SIZE_T>(Begin) * W * 4, Begin, End);
	});
	TArray<uint8>* Copy = new TArray<uint8>(Texels);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, W, H);
	StateTexture->UpdateTextureRegions(0, 1, Region, W * 4, 4, Copy->GetData(),
		[Copy](uint8*, const FUpdateTextureRegion2D* Regions)
		{
			delete Copy;
			delete Regions;
		});
	++Uploads;
}

void UGroundSurfaceSubsystem::PushToTerrain()
{
	UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	const USimSubsystem* Source = Bridge.Get();
	if (!Terrain || !Source)
	{
		return;
	}
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float RainOverride = GGroundRain.GetValueOnGameThread();
	const float Rain = RainOverride >= 0.0f ? FMath::Clamp(RainOverride * 1.4f, 0.0f, 1.0f) : (Sky ? Sky->GetState().Rain : 0.0f);
	FTerrainGroundSurface Params;
	Params.State = StateTexture;
	const FVector Origin = Source->GetWorldOrigin();
	// Cell (0, 0) at the world origin, one texel a metre (as the wetness cover).
	Params.Map = FLinearColor(static_cast<float>(Origin.X), static_cast<float>(Origin.Y),
		Surface.width() > 0 ? 1.0f / static_cast<float>(Surface.width()) : 0.0f, Surface.height() > 0 ? 1.0f / static_cast<float>(Surface.height()) : 0.0f);
	Params.Detail = static_cast<float>(GroundLevel(GGroundDetail));
	Params.Puddles = StateTexture ? static_cast<float>(GroundLevel(GGroundPuddles)) : 0.0f;
	Params.Tracks = StateTexture ? static_cast<float>(GroundLevel(GGroundTracks)) : 0.0f;
	Params.Rain = Rain;
	Terrain->SetGroundSurface(Params);
}

void UGroundSurfaceSubsystem::Tick(float DeltaTime)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration() || BuiltSim != Sim ||
		Surface.width() != Sim->map().width() || Surface.height() != Sim->map().height())
	{
		Rebuild();
	}
	const double Seconds = static_cast<double>(Source->GetGameSeconds());
	if (LastGameSeconds < 0.0)
	{
		LastGameSeconds = Seconds;
	}
	PendingGameSeconds += static_cast<float>(FMath::Clamp(Seconds - LastGameSeconds, 0.0, 7200.0)) * FMath::Max(GGroundSpeed.GetValueOnGameThread(), 0.0f);
	LastGameSeconds = Seconds;
	RecordSteps();

	const bool bOn = GroundLevel(GGroundPuddles) > 0 || GroundLevel(GGroundTracks) > 0;
	SinceUpdate += DeltaTime;
	const float Interval = GroundLevel(GGroundTracks) >= 2 || GroundLevel(GGroundPuddles) >= 2 ? 1.0f : 4.0f;
	if (bOn && SinceUpdate >= Interval)
	{
		SinceUpdate = 0.0f;
		Update(PendingGameSeconds);
		PendingGameSeconds = 0.0f;
		Upload();
	}
	PushToTerrain();
}

FString UGroundSurfaceSubsystem::Describe() const
{
	return FString::Printf(TEXT("%dx%d cells, %d with water, %d worn, %d steps, %d updates (last %.2f ms), %d uploads, detail %d puddles %d tracks %d, texture %s"),
		Surface.width(), Surface.height(), Surface.wetCells(), Surface.wornCells(), Steps, Updates, LastStepMs, Uploads,
		GetDetailLevel(), GetPuddleLevel(), GetTrackLevel(), StateTexture ? TEXT("ready") : TEXT("none"));
}
