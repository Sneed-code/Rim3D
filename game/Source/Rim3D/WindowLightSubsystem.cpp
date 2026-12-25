#include "WindowLightSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "FrameCost.h"
#include "LightView.h"
#include "SimSubsystem.h"
#include "WideDoor.h"

#include "ColonySim/DrawBudget.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Windows.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GWinLightsEnable(TEXT("Windows.Lights"), 1, TEXT("Daylight through windows as rect lights (docs/design/windows.md); 0 off."), ECVF_Default);
	TAutoConsoleVariable<int32> GWinMaxLights(TEXT("Windows.MaxLights"), 24, TEXT("How many of the windows nearest the camera get a daylight rect light."), ECVF_Default);
	TAutoConsoleVariable<int32> GWinShadowLights(TEXT("Windows.ShadowLights"), 8, TEXT("How many of those cast shadows (the nearest)."), ECVF_Default);
	TAutoConsoleVariable<float> GWinLightCd(TEXT("Windows.LightCd"), 15000.0f,
		TEXT("Candelas of a window's daylight at a clear noon: bright sky plus sunlit ground seen through the opening."), ECVF_Default);
	TAutoConsoleVariable<float> GWinDoorShare(TEXT("Windows.DoorShare"), 0.5f,
		TEXT("How bright the day through an open door is, times a window's (the bounced light brings the rest)."), ECVF_Default);
	constexpr int32 WinLightPool = 48;
	constexpr float WinWindowArea = 0.77f;     // square metres of a plain window's light
	constexpr float WinPaneShare = 0.8f;       // the `building.daylight` as bright as a plain window
	constexpr float WinPaneTallCm = 160.0f;    // glass in a 3 m wall
	constexpr float WinPaneMidCm = 160.0f;
	constexpr int32 WinRunMost = 4;            // panes to one light along the wall
	constexpr int32 WinRowsMost = 3;           // and rows of a skylight
	constexpr float WinBrightMost = 11.0f;     // one light stands for no more windows than this
	constexpr float WinDoorTallCm = 240.0f;
	constexpr float WinShadowFarCm = 3000.0f;  // from further off (the colony view) nobody sees that a window's light casts no shadow
	constexpr float WinLightReachCm = 1000.0f;
	constexpr float WinWallHalfCm = 12.5f;  // walls are 25 cm thick (wall-kits.md)
	const FLinearColor WinSkyColor(0.92f, 0.96f, 1.0f);
}

bool UWindowLightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWindowLightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWindowLightSubsystem, STATGROUP_Tickables);
}

void UWindowLightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UWindowLightSubsystem::Deinitialize()
{
	Teardown();
	Super::Deinitialize();
}

void UWindowLightSubsystem::Teardown()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Lights.Reset();
	Shining = 0;
}

void UWindowLightSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("window light");
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !GetWorld() || GWinLightsEnable.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Teardown();
		}
		return;
	}
	const colony::Sim& Sim = *Source->GetSim();
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("WindowLightRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
#if WITH_EDITOR
		Holder->SetActorLabel(TEXT("WindowLights"));
#endif
		for (int32 I = 0; I < WinLightPool; ++I)
		{
			URectLightComponent* Light = NewObject<URectLightComponent>(Holder);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(0.0f);
			Light->SetLightColor(WinSkyColor);
			Light->SetAttenuationRadius(WinLightReachCm);
			Light->SetBarnDoorAngle(70.0f);
			Light->SetBarnDoorLength(20.0f);
			Light->SetCastShadows(false);
			// Not in the volumetric fog: the room's dust is lit by the sun's beams, not by a glow at every window.
			Light->SetVolumetricScatteringIntensity(0.0f);
			Light->SetupAttachment(Root);
			Light->RegisterComponent();
			Light->SetVisibility(false);
			Lights.Add(Light);
		}
	}

	// The windows that let the sky in: which side is the room is the side the sim lights through it.
	TArray<FOpening> Candidates;
	const colony::Map& Map = Sim.map();
	const colony::Lights& SimLights = Sim.lights();
	const colony::WindowNumbers& Numbers = Sim.windows().numbers();
	const float MidCm = (static_cast<float>(Numbers.sillDm) + static_cast<float>(Numbers.lintelDm)) * 5.0f;
	const FLightView Seen(UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0));
	const float Sky = SimLights.skyGlow();
	const float Opening = 70.0f;
	const float Tall = FMath::Max(20.0f, (static_cast<float>(Numbers.lintelDm) - static_cast<float>(Numbers.sillDm)) * 10.0f - 10.0f);
	if (Sky > 0.01f)
	{
		constexpr int32 Sides[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
		for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
		{
			if (View.window == colony::WindowState::None || View.level != 0)
			{
				continue;
			}
			const int32 X = FMath::FloorToInt32(View.x);
			const int32 Y = FMath::FloorToInt32(View.y);
			int32 Best = -1;
			float BestShare = 0.0f;
			for (int32 S = 0; S < 4; ++S)
			{
				const colony::CellPos In{X + Sides[S][0], Y + Sides[S][1], 0};
				const colony::CellPos Out{X - Sides[S][0], Y - Sides[S][1], 0};
				const float Share = Map.inBounds(In) && SimLights.underOpenSky(Out) ? SimLights.windowShareAt(In) : 0.0f;
				if (Share > BestShare)
				{
					BestShare = Share;
					Best = S;
				}
			}
			if (Best < 0)
			{
				continue;
			}
			const FVector Inward(static_cast<double>(Sides[Best][0]), static_cast<double>(Sides[Best][1]), 0.0);
			const FVector Centre = Source->SimToWorld(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f, 0);
			const FVector Base(Centre.X, Centre.Y, Source->GetWorldOrigin().Z + static_cast<double>(Map.groundHeight(colony::CellPos{X, Y, 0})) * 100.0);
			FOpening Candidate;
			Candidate.Position = Base + FVector(0.0, 0.0, MidCm) + Inward * (WinWallHalfCm + 2.0);
			Candidate.Inward = Inward;
			Candidate.Key = static_cast<uint64>(entt::to_integral(View.id));
			Candidate.WidthCm = Opening;
			Candidate.HeightCm = Tall;
			Candidates.Add(Candidate);
		}
		ReadPanes(Sim, *Source);
		Candidates.Append(Panes);
		AddOpenDoors(Sim, *Source, Candidates);
	}

	// The nearest get the lights; each keeps its own while it has one, and they fade in and out (docs/design/big-bases.md).
	std::vector<colony::draw::LightWant> Wants;
	Wants.reserve(static_cast<size_t>(Candidates.Num()));
	for (const FOpening& Candidate : Candidates)
	{
		Wants.push_back({Candidate.Key, static_cast<float>(FVector::Dist(Candidate.Position, Seen.Camera) * 0.01), Seen.CanSee(Candidate.Position, Candidate.ReachCm), FVector::Dist(Candidate.Position, Seen.Camera) < WinShadowFarCm});
	}
	if (static_cast<int32>(LightBudget.slots().size()) != Lights.Num())
	{
		LightBudget.reset(Lights.Num());
	}
	LightBudget.update(Wants, GWinMaxLights.GetValueOnGameThread(), GWinShadowLights.GetValueOnGameThread(), DeltaTime);
	const float Candelas = FMath::Max(0.0f, GWinLightCd.GetValueOnGameThread()) * Sky;
	Shining = 0;
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		URectLightComponent* Light = Lights[I];
		if (!Light)
		{
			continue;
		}
		const colony::draw::LightSlot& Held = LightBudget.slots()[static_cast<size_t>(I)];
		if (Held.want < 0)
		{
			if (Light->IsVisible())
			{
				Light->SetVisibility(false);
			}
			continue;
		}
		const FOpening& Candidate = Candidates[Held.want];
		Light->SetWorldLocationAndRotation(Candidate.Position, Candidate.Inward.Rotation());
		Light->SetSourceWidth(Candidate.WidthCm);
		Light->SetSourceHeight(Candidate.HeightCm);
		Light->SetAttenuationRadius(Candidate.ReachCm);
		Light->SetIntensity(Candelas * Candidate.Bright * Held.shown * Held.shown);
		Light->SetCastShadows(Held.shadows);
		if (!Light->IsVisible())
		{
			Light->SetVisibility(true);
		}
		++Shining;
	}
}

void UWindowLightSubsystem::ReadPanes(const colony::Sim& Sim, const USimSubsystem& Source)
{
	const colony::Lights& SimLights = Sim.lights();
	if (PanesSim == &Sim && PanesRebuild == SimLights.rebuilds() && PanesOrigin == Source.GetWorldOrigin())
	{
		return;
	}
	PanesSim = &Sim;
	PanesRebuild = SimLights.rebuilds();
	PanesOrigin = Source.GetWorldOrigin();
	Panes.Reset();
	const colony::Map& Map = Sim.map();
	const std::vector<colony::Daylight>& All = SimLights.daylight();
	TArray<bool> Taken;
	Taken.Init(false, static_cast<int32>(All.size()));
	const auto PaneKey = [](int32 X, int32 Y, int32 Level, int32 Dx, int32 Dy)
	{
		return (1ULL << 60) | (static_cast<uint64>(Level) << 52) | (static_cast<uint64>((Dx + 1) * 3 + (Dy + 1)) << 48) |
			(static_cast<uint64>(static_cast<uint32>(Y)) << 24) | static_cast<uint64>(static_cast<uint32>(X));
	};
	TMap<uint64, int32> At;
	At.Reserve(static_cast<int32>(All.size()));
	for (int32 I = 0; I < static_cast<int32>(All.size()); ++I)
	{
		const colony::Daylight& D = All[static_cast<size_t>(I)];
		At.Add(PaneKey(D.cell.x, D.cell.y, D.cell.level, D.dx, D.dy), I);
	}
	for (int32 I = 0; I < static_cast<int32>(All.size()); ++I)
	{
		if (Taken[I])
		{
			continue;
		}
		const colony::Daylight& First = All[static_cast<size_t>(I)];
		const bool bDown = First.dx == 0 && First.dy == 0;
		// Along the wall: x for a wall that looks north or south, and for a skylight, whose rows then go along y.
		const int32 StepX = bDown || First.dy != 0 ? 1 : 0;
		const int32 StepY = 1 - StepX;
		const auto Same = [&](int32 X, int32 Y)
		{
			const int32* Found = At.Find(PaneKey(X, Y, First.cell.level, First.dx, First.dy));
			return Found && !Taken[*Found] && All[static_cast<size_t>(*Found)].share == First.share && All[static_cast<size_t>(*Found)].floorLevel == First.floorLevel
				? *Found : INDEX_NONE;
		};
		int32 Along = 1;
		while (Along < WinRunMost && Same(First.cell.x + StepX * Along, First.cell.y + StepY * Along) != INDEX_NONE)
		{
			++Along;
		}
		int32 Rows = 1;
		while (bDown && Rows < WinRowsMost)
		{
			bool bWhole = true;
			for (int32 A = 0; A < Along; ++A)
			{
				bWhole = bWhole && Same(First.cell.x + A, First.cell.y + Rows) != INDEX_NONE;
			}
			if (!bWhole)
			{
				break;
			}
			++Rows;
		}
		for (int32 R = 0; R < Rows; ++R)
		{
			for (int32 A = 0; A < Along; ++A)
			{
				if (const int32 Pane = Same(First.cell.x + StepX * A, First.cell.y + StepY * A + R); Pane != INDEX_NONE)
				{
					Taken[Pane] = true;
				}
			}
		}
		const float MidX = static_cast<float>(First.cell.x) + 0.5f + static_cast<float>(StepX * (Along - 1)) * 0.5f;
		const float MidY = static_cast<float>(First.cell.y) + 0.5f + static_cast<float>(StepY * (Along - 1)) * 0.5f + static_cast<float>(Rows - 1) * 0.5f;
		const double StoreyCm = colony::Map::kLevelHeightM * 100.0;
		const FVector Centre = Source.SimToWorld(MidX, MidY, 0);
		const double FloorZ = Source.GetWorldOrigin().Z + static_cast<double>(Map.groundHeight(colony::CellPos{First.cell.x, First.cell.y, 0})) * 100.0 +
			StoreyCm * First.cell.level;
		FOpening Pane;
		Pane.Key = PaneKey(First.cell.x, First.cell.y, First.cell.level, First.dx, First.dy);
		Pane.WidthCm = static_cast<float>(Along) * 100.0f - 30.0f;
		if (bDown)
		{
			Pane.Inward = FVector::DownVector;
			Pane.HeightCm = static_cast<float>(Rows) * 100.0f - 30.0f;
			Pane.Position = FVector(Centre.X, Centre.Y, FloorZ - 25.0);  // under the roof sheet
		}
		else
		{
			Pane.Inward = FVector(static_cast<double>(First.dx), static_cast<double>(First.dy), 0.0);
			Pane.HeightCm = WinPaneTallCm;
			Pane.Position = FVector(Centre.X, Centre.Y, FloorZ + WinPaneMidCm) + Pane.Inward * (WinWallHalfCm + 6.0);
		}
		// Far enough to reach the floor of the hall it lights.
		Pane.ReachCm = WinLightReachCm + static_cast<float>(StoreyCm) * static_cast<float>(FMath::Max(0, First.cell.level - First.floorLevel));
		Pane.Bright = FMath::Min(WinBrightMost, First.share / WinPaneShare * (Pane.WidthCm * Pane.HeightCm * 1.0e-4f) / WinWindowArea);
		Panes.Add(Pane);
	}
}

void UWindowLightSubsystem::AddOpenDoors(const colony::Sim& Sim, const USimSubsystem& Source, TArray<FOpening>& Out) const
{
	const float Share = FMath::Max(0.0f, GWinDoorShare.GetValueOnGameThread());
	const colony::Snapshot& Snapshot = Source.GetCurrentSnapshot();
	const colony::Map& Map = Sim.map();
	const colony::Lights& SimLights = Sim.lights();
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.doorOpen < 0.05f || View.level != 0 || !WideDoor::IsFirst(View) || Share <= 0.0f)
		{
			continue;
		}
		const bool bAlongY = View.doorCount == 1 && View.sizeX == View.sizeY
			? Map.passage(colony::CellPos{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y) + 1, 0}) == colony::Passage::Blocked
			: WideDoor::RunsAlongY(Map, Snapshot, View);
		const FVector2f Mid = WideDoor::Middle(View, bAlongY);
		const colony::CellPos Cell{FMath::FloorToInt32(Mid.X), FMath::FloorToInt32(Mid.Y), 0};
		for (const int32 Side : {1, -1})
		{
			const colony::CellPos In{Cell.x + (bAlongY ? Side : 0), Cell.y + (bAlongY ? 0 : Side), 0};
			const colony::CellPos Sun{Cell.x - (bAlongY ? Side : 0), Cell.y - (bAlongY ? 0 : Side), 0};
			if (!Map.inBounds(In) || !Map.inBounds(Sun) || !SimLights.underOpenSky(Sun) || SimLights.underOpenSky(In))
			{
				continue;
			}
			const int32 Cells = FMath::Max(1, static_cast<int32>(View.doorCount)) * (bAlongY ? View.sizeY : View.sizeX);
			const FVector Centre = Source.SimToWorld(Mid.X, Mid.Y, 0);
			FOpening Door;
			Door.Key = (2ULL << 60) | static_cast<uint64>(entt::to_integral(View.id));
			Door.Inward = FVector(static_cast<double>(In.x - Cell.x), static_cast<double>(In.y - Cell.y), 0.0);
			Door.WidthCm = FMath::Min(1000.0f, static_cast<float>(Cells) * 100.0f - 20.0f);
			Door.HeightCm = FMath::Max(20.0f, WinDoorTallCm * View.doorOpen);
			// It opens from the floor up (a shutter) or all at once; either way the light grows with it.
			Door.Position = Centre + FVector(0.0, 0.0, 10.0 + Door.HeightCm * 0.5) + Door.Inward * 55.0;
			Door.ReachCm = WinLightReachCm + Door.WidthCm * 0.5f;
			Door.Bright = FMath::Min(WinBrightMost, Share * (Door.WidthCm * Door.HeightCm * 1.0e-4f) / WinWindowArea);
			Out.Add(Door);
		}
	}
}
