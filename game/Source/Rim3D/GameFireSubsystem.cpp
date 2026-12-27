#include "GameFireSubsystem.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "FrameCost.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "WindSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "ColonySim/FireSolids.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GGameFireWild(TEXT("Fire.Wild"), 1,
		TEXT("1: ground fire, torches and burnt ground are the wild fire kit's (docs/design/wild-fire.md); 0: each fire is a Niagara simulation of its own."), ECVF_Default);

	constexpr float GameFireTellSeconds = 0.15f;  // how often the kit hears what burns

	float GameFireReach(const FWildFireSolidsBox& Box)
	{
		return 0.005f * Box.CellCm * static_cast<float>(FMath::Max(Box.Cells.X, Box.Cells.Y)) + 0.5f;
	}
}

bool UGameFireSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGameFireSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGameFireSubsystem, STATGROUP_Tickables);
}

void UGameFireSubsystem::Deinitialize()
{
	Unhook();
	Super::Deinitialize();
}

bool UGameFireSubsystem::IsOn() const
{
	UWildFireSubsystem* Wild = GetWorld() ? GetWorld()->GetSubsystem<UWildFireSubsystem>() : nullptr;
	return GGameFireWild.GetValueOnGameThread() != 0 && Wild && Wild->IsReady();
}

// ---------------------------------------------------------------------------
// What burns.

void UGameFireSubsystem::AddCell(const FVector& Where, float Size, float Lasts, bool bUpstairs)
{
	FWildFireSpot& Spot = Spots.AddDefaulted_GetRef();
	Spot.Where = Where;
	Spot.WideCm = 100.0f;
	Spot.Strength = FMath::Clamp(0.15f + 0.6f * Size, 0.0f, 1.0f);
	Spot.FlamesCm = 100.0f * (0.7f + 1.3f * Size);
	Spot.Lasts = Lasts;
	Spot.bOnGround = !bUpstairs;
}

void UGameFireSubsystem::AddPool(const FVector& Where, float RadiusCm, float Strength)
{
	FWildFireSpot& Spot = Spots.AddDefaulted_GetRef();
	Spot.Where = Where;
	Spot.WideCm = FMath::Max(2.0f * RadiusCm, 60.0f);
	Spot.Strength = FMath::Clamp(0.15f + 0.6f * Strength, 0.0f, 1.0f);
	// Flames over a pool are about as high as it is wide.
	Spot.FlamesCm = FMath::Clamp(50.0f + 1.1f * RadiusCm + 60.0f * Strength, 60.0f, 500.0f);
	Spot.Lasts = 1.0f;
}

void UGameFireSubsystem::AddFlame(int64 Key, const FVector& Foot, float TallCm, float WideCm)
{
	UWildFireSubsystem* Wild = GetWorld()->GetSubsystem<UWildFireSubsystem>();
	if (Wild && TallCm > 0.0f)
	{
		Wild->SetFlame(this, Key, Foot, TallCm, WideCm);
		Flames.Add(Key);
	}
}

// ---------------------------------------------------------------------------
// What the kit asks for.

int32 UGameFireSubsystem::LevelAt(const USimSubsystem& Source, const FVector& World) const
{
	const colony::Map& Map = Source.GetSim()->map();
	int32 Level = 0;
	double Nearest = 1.0e12;
	for (const colony::FireView& Fire : Source.GetCurrentSnapshot().fires)
	{
		if (!Map.inBounds(Fire.cell))
		{
			continue;
		}
		const double Away = FVector::DistSquared(World, Source.SimToWorld(Fire.cell.x + 0.5f, Fire.cell.y + 0.5f, Fire.cell.level));
		if (Away < Nearest)
		{
			Nearest = Away;
			Level = Fire.cell.level;
		}
	}
	return Level;
}

void UGameFireSubsystem::Hook(UWildFireSubsystem& Wild, const USimSubsystem& Source)
{
	const TWeakObjectPtr<UGameFireSubsystem> Weak(this);
	const TWeakObjectPtr<const USimSubsystem> From(&Source);
	Wild.Clear();
	Wild.SetLights(0);  // UFireSubsystem has lights for them
	Wild.Ground = [From](double X, double Y)
	{
		const USimSubsystem* Bridge = From.Get();
		if (!Bridge || !Bridge->GetSim())
		{
			return 0.0;
		}
		const FVector Local = (FVector(X, Y, 0.0) - Bridge->GetWorldOrigin()) * 0.01;
		return Bridge->GetWorldOrigin().Z + static_cast<double>(Bridge->GetSim()->map().heightAt(static_cast<float>(Local.X), static_cast<float>(Local.Y))) * 100.0;
	};
	Wild.SolidsKey = [Weak, From](const FWildFireSolidsBox& Box) -> uint64
	{
		const USimSubsystem* Bridge = From.Get();
		const UGameFireSubsystem* Self = Weak.Get();
		if (!Bridge || !Bridge->GetSim() || !Self)
		{
			return 0;
		}
		const FVector Middle = (Box.Middle() - Bridge->GetWorldOrigin()) * 0.01;
		const int32 Level = Self->LevelAt(*Bridge, Box.Middle());
		return colony::fireBlocksKey(*Bridge->GetSim(), static_cast<float>(Middle.X), static_cast<float>(Middle.Y), GameFireReach(Box), Level) * 31ULL + static_cast<uint64>(Level);
	};
	Wild.Solids = [Weak, From](const FWildFireSolidsBox& Box) -> FWildFireFill
	{
		const USimSubsystem* Bridge = From.Get();
		const UGameFireSubsystem* Self = Weak.Get();
		if (!Bridge || !Bridge->GetSim() || !Self)
		{
			return nullptr;
		}
		// Collected here, laid into the cells on the worker.
		const colony::Sim& Sim = *Bridge->GetSim();
		const FVector Middle = (Box.Middle() - Bridge->GetWorldOrigin()) * 0.01;
		const FVector Low = (Box.Low - Bridge->GetWorldOrigin()) * 0.01;
		const int32 Level = Self->LevelAt(*Bridge, Box.Middle());
		std::vector<colony::FireBlock> Blocks;
		colony::fireBlocks(Sim, static_cast<float>(Middle.X), static_cast<float>(Middle.Y), GameFireReach(Box), Level, Blocks);
		constexpr int32 Net = 33;
		const float Cell = Box.CellCm * 0.01f;
		const float Step = Cell * static_cast<float>(Box.Cells.X) / static_cast<float>(Net - 1);
		std::vector<float> Heights(static_cast<size_t>(Net * Net), 0.0f);
		for (int32 I = 0; I < Net * Net; ++I)
		{
			const float X = static_cast<float>(Low.X) + Step * static_cast<float>(I % Net);
			const float Y = static_cast<float>(Low.Y) + Step * static_cast<float>(I / Net);
			Heights[static_cast<size_t>(I)] = static_cast<float>((Bridge->SimToWorld(X, Y, Level).Z - Bridge->GetWorldOrigin().Z) * 0.01);
		}
		return [Blocks = MoveTemp(Blocks), Heights = MoveTemp(Heights), Low, Cell, Size = Box.Cells](TArray<uint8>& Solid)
		{
			std::vector<uint8_t> Filled;
			colony::fireCellsOver(Blocks, Heights, Net, static_cast<float>(Low.X), static_cast<float>(Low.Y), Cell, Size.X, Size.Z, Filled);
			Solid.SetNumUninitialized(static_cast<int32>(Filled.size()));
			for (int32 I = 0; I < Solid.Num(); ++I)
			{
				Solid[I] = Filled[static_cast<size_t>(I)] > 127 ? 255 : 0;  // it also tells how high the ground is
			}
		};
	};
	Wild.Bodies = [Weak](const FBox& Around, TArray<FWildFireBody>& Out)
	{
		if (UGameFireSubsystem* Self = Weak.Get())
		{
			Self->GatherBodies(Around, Out);
		}
	};
	bHooked = true;
	HookedSim = Source.GetSim();
	HookedGeneration = Source.GetSimGeneration();
	HookedOrigin = Source.GetWorldOrigin();
	LastSpots.Reset();
	FlamesTold.Reset();
	Beasts.Reset();
	SeenBurnt = ~0ULL;
	bBurntShown = false;
	SpotsTold = 0;
	SinceTold = 1.0f;
}

void UGameFireSubsystem::Unhook()
{
	if (!bHooked)
	{
		return;
	}
	bHooked = false;
	HookedSim = nullptr;
	LastSpots.Reset();
	FlamesTold.Reset();
	SpotsTold = 0;
	if (UWildFireSubsystem* Wild = GetWorld() ? GetWorld()->GetSubsystem<UWildFireSubsystem>() : nullptr)
	{
		Wild->Clear();
		Wild->Ground.Reset();
		Wild->Solids.Reset();
		Wild->SolidsKey.Reset();
		Wild->Bodies.Reset();
	}
}

void UGameFireSubsystem::GatherBodies(const FBox& Around, TArray<FWildFireBody>& Out)
{
	if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
		{
			const ASimPawnActor* Pawn = Pair.Value;
			if (!Pawn || Pawn->IsHidden() || !Around.IsInside(Pawn->GetActorLocation()))
			{
				continue;
			}
			const double Big = Pawn->GetActorScale3D().Z;
			FWildFireBody Body;
			Body.A = Pawn->GetActorLocation() + Pawn->GetActorUpVector() * (Big * 25.0);
			Body.B = Pawn->GetActorLocation() + Pawn->GetActorUpVector() * (Big * 155.0);
			if (FVector Lying; Pawn->GetRagdollPelvis(Lying))
			{
				Body.A = Lying - Pawn->GetActorForwardVector() * 60.0;
				Body.B = Lying + Pawn->GetActorForwardVector() * 60.0;
			}
			Body.FatCm = static_cast<float>(22.0 * Big);
			Body.Speed = Pawn->GetActorForwardVector() * static_cast<double>(Pawn->GetGroundSpeed());
			Out.Add(Body);
		}
	}
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	if (!Animals)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const double Since = Now - BeastsAt;
	BeastsAt = Now;
	TMap<uint32, FVector> Seen;
	for (const TPair<uint32, TObjectPtr<ASimAnimalActor>>& Pair : Animals->GetAnimals())
	{
		const ASimAnimalActor* Animal = Pair.Value;
		if (!Animal || Animal->IsHidden() || !Around.IsInside(Animal->GetActorLocation()))
		{
			continue;
		}
		const USceneComponent* Drawn = Animal->GetPosed();
		if (!Drawn)
		{
			Drawn = Animal->GetBody();
		}
		if (!Drawn)
		{
			continue;
		}
		// Along its longest side; its box holds the legs too, so the body is a good deal thinner.
		const FVector Middle = Drawn->Bounds.Origin;
		const FVector Half = Drawn->Bounds.BoxExtent;
		const double Flat = FMath::Max(Half.X, Half.Y);
		const bool bUpright = Half.Z > Flat;
		const double Fat = FMath::Clamp(0.45 * FMath::Min3(Half.X, Half.Y, Half.Z), 8.0, 150.0);
		const FVector Along = (bUpright ? FVector::UpVector : Animal->GetActorForwardVector()) * FMath::Max((bUpright ? Half.Z : Flat) - Fat, 0.0);
		FWildFireBody Beast;
		Beast.A = Middle - Along;
		Beast.B = Middle + Along;
		Beast.FatCm = static_cast<float>(Fat);
		if (const FVector* Then = Beasts.Find(Pair.Key); Then && Since > 0.001)
		{
			Beast.Speed = ((Middle - *Then) / Since).GetClampedToMaxSize(800.0);
		}
		Seen.Add(Pair.Key, Middle);
		Out.Add(Beast);
	}
	Beasts = MoveTemp(Seen);
}

// ---------------------------------------------------------------------------
// Every frame.

void UGameFireSubsystem::TellWeather(UWildFireSubsystem& Wild, const USimSubsystem& Source) const
{
	Wild.SetPace(Source.GetSpeed() > 0 ? 1.0f : 0.0f);
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (const UWindSubsystem* Winds = GetWorld()->GetSubsystem<UWindSubsystem>())
	{
		// As it blows in the open: the walls round a fire indoors keep it off by themselves.
		Wild.SetWind(LastSpots.IsEmpty() && Camera ? Winds->GetVelocityAt(Camera->GetCameraLocation()) : Winds->GetVelocity());
	}
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const UDirectionalLightComponent* Sun = Sky ? Sky->GetSun() : nullptr;
	FLinearColor Direct(0.0f, 0.0f, 0.0f);
	FVector ToSun = FVector::UpVector;
	if (Sun && Sun->IsVisible())
	{
		// A white wall in that sun, as a share of what the screen shows as white (as USpellGasSubsystem has it).
		const float White = 1.2f * FMath::Pow(2.0f, Sky->GetExposure());
		Direct = Sun->GetLightColor() * FMath::Min(Sun->Intensity / UE_PI / FMath::Max(White, 0.0001f), 6.0f);
		ToSun = -Sun->GetForwardVector();
	}
	Wild.SetDaylight(ToSun, Direct, FLinearColor(0.030f + 0.17f * Direct.R, 0.034f + 0.20f * Direct.G, 0.042f + 0.27f * Direct.B));
}

void UGameFireSubsystem::TellBurnt(UWildFireSubsystem& Wild, const USimSubsystem& Source)
{
	const colony::Snapshot& Snapshot = Source.GetCurrentSnapshot();
	if (bBurntAsked == bBurntShown && (!bBurntAsked || Snapshot.burntChanges == SeenBurnt))
	{
		return;
	}
	bBurntShown = bBurntAsked;
	SeenBurnt = Snapshot.burntChanges;
	TArray<FWildFireSpot> Burnt;
	const colony::Map& Map = Source.GetSim()->map();
	for (const colony::CellPos& Cell : Snapshot.burnt)
	{
		if (!bBurntAsked || !Map.inBounds(Cell) || Map.terrain(Cell.x, Cell.y) == colony::Terrain::Rock || Map.terrain(Cell.x, Cell.y) == colony::Terrain::Water)
		{
			continue;
		}
		FWildFireSpot& Spot = Burnt.AddDefaulted_GetRef();
		Spot.Where = Source.SimToWorld(Cell.x + 0.5f, Cell.y + 0.5f, Cell.level);
		Spot.bOnGround = Cell.level == 0;
	}
	Wild.SetBurnt(this, Burnt);
}

void UGameFireSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("wild fire");
	Super::Tick(DeltaTime);
	const TArray<FWildFireSpot> Now = MoveTemp(Spots);
	const TSet<int64> Lit = MoveTemp(Flames);
	Spots.Reset();
	Flames.Reset();
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	UWildFireSubsystem* Wild = GetWorld()->GetSubsystem<UWildFireSubsystem>();
	if (!Source || !Source->GetSim() || !Wild || !IsOn())
	{
		Unhook();
		bBurntAsked = false;
		return;
	}
	if (!bHooked || HookedSim != Source->GetSim() || HookedGeneration != Source->GetSimGeneration() || HookedOrigin != Source->GetWorldOrigin())
	{
		// Another game, another map, or the same one moved: what was said this frame was about places that may be gone.
		Hook(*Wild, *Source);
		bBurntAsked = false;
		return;
	}
	TellWeather(*Wild, *Source);
	TellBurnt(*Wild, *Source);
	bBurntAsked = false;
	for (const int64 Key : FlamesTold)
	{
		if (!Lit.Contains(Key))
		{
			Wild->SetFlame(this, Key, FVector::ZeroVector, 0.0f, 0.0f);
		}
	}
	FlamesTold = Lit;
	SinceTold += DeltaTime;
	if (SinceTold >= GameFireTellSeconds && (!Now.IsEmpty() || !LastSpots.IsEmpty()))
	{
		SinceTold = 0.0f;
		Wild->SetFires(this, Now);
		SpotsTold = Now.Num();
		LastSpots = Now;
	}
}
