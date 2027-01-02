#include "WindSubsystem.h"

#include "ColonySim/Blizzard.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/CycloneWind.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Weather.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "FrameCost.h"
#include "GravitySubsystem.h"
#include "SimSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWind, Log, All);

namespace
{
	const TCHAR* const WindCollectionPath = TEXT("/Game/Rim3D/Generated/Foliage/MPC_Wind.MPC_Wind");

	TAutoConsoleVariable<int32> GWindEnable(
		TEXT("Wind.Enable"), 1, TEXT("1: plants, smoke, rain and hair move with the weather's wind. 0: everything holds still."), ECVF_Default);
	TAutoConsoleVariable<float> GWindForce(
		TEXT("Wind.Force"), -1.0f, TEXT("Show this wind strength instead of the weather's (0 still, 0.6 breezy, 1.4 windy, 2.5 storm). -1: the weather's."), ECVF_Default);
	TAutoConsoleVariable<float> GWindForceDir(
		TEXT("Wind.ForceDir"), -1.0f, TEXT("Blow toward this compass angle in degrees (0 along +X, 90 along +Y) instead of the weather's. -1: the weather's."), ECVF_Default);
	TAutoConsoleVariable<float> GWindPlants(
		TEXT("Wind.Plants"), 1.0f, TEXT("Times how far plants bend and sway in the wind."), ECVF_Default);
	TAutoConsoleVariable<float> GWindHair(
		TEXT("Wind.Hair"), 0.25f, TEXT("Share of the wind's speed that pushes strand hair outdoors (0: hair ignores the wind)."), ECVF_Default);
	TAutoConsoleVariable<float> GWindMetres(
		TEXT("Wind.MetresPerSecond"), 6.0f, TEXT("Wind speed in m/s at strength 1 (a fresh breeze); smoke drifts and gusts travel at it."), ECVF_Default);
	TAutoConsoleVariable<float> GWindGustWave(
		TEXT("Wind.GustWave"), 26.0f, TEXT("Metres between the gust waves that roll across fields."), ECVF_Default);

	/** How strong a gust passes a point: travelling bands across the wind, broken up sideways. Must match FolWindCode. */
	float WindGust(const FVector2D& P, const FVector2D& Dir, float K, float Phase)
	{
		const FVector2D Side(-Dir.Y, Dir.X);
		const float Along = static_cast<float>(FVector2D::DotProduct(P, Dir)) * K;
		const float Across = static_cast<float>(FVector2D::DotProduct(P, Side)) * K * 0.37f;
		const float Wave = FMath::Clamp(0.5f + 0.5f * FMath::Sin(Along - Phase + 0.8f * FMath::Sin(Across)), 0.0f, 1.0f);
		return Wave * Wave * Wave;
	}
}

void UWindSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	Bridge = InCollection.InitializeDependency<USimSubsystem>();
}

bool UWindSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWindSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWindSubsystem, STATGROUP_Tickables);
}

void UWindSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("wind");
	Super::Tick(DeltaTime);
	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 1.0f);  // a slow frame still eases most of the way (no fps dependence)
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	Blasts.pass(Source && Source->GetSpeed() == 0 ? 0.0f : Dt);

	// What the weather says (a gentle breeze along +Y where there is no sim: the title, a test stage).
	float Want = Sim ? static_cast<float>(Sim->weather().windStrength()) : 0.6f;
	FVector2D WantDir(0.0, 1.0);
	if (Sim)
	{
		const colony::WindDirection D = Sim->weather().windDirection();
		WantDir = FVector2D(D.x, D.y);
	}
	if (GWindForce.GetValueOnGameThread() >= 0.0f)
	{
		Want = GWindForce.GetValueOnGameThread();
	}
	if (GWindForceDir.GetValueOnGameThread() >= 0.0f)
	{
		const float Radians = FMath::DegreesToRadians(GWindForceDir.GetValueOnGameThread());
		WantDir = FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
	}
	if (GWindEnable.GetValueOnGameThread() == 0)
	{
		Want = 0.0f;
	}
	// Eased: the weather's wind changes over hours of game time, which at high speed is seconds, and a forced value
	// should still come in as a real wind picks up.
	if (!bStarted)
	{
		Strength = Want;
		Direction = WantDir;
		bStarted = true;
	}
	Strength += (Want - Strength) * FMath::Min(1.0f, Dt / 3.0f);
	Direction = (Direction + (WantDir - Direction) * FMath::Min(1.0f, Dt / 3.0f)).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		Direction = WantDir.GetSafeNormal();
	}

	// The gust waves travel downwind at the wind's speed.
	WaveLengthCm = FMath::Max(100.0f, GWindGustWave.GetValueOnGameThread() * 100.0f);
	const float K = 2.0f * PI / WaveLengthCm;
	const float SpeedCm = FMath::Max(0.0f, GWindMetres.GetValueOnGameThread()) * 100.0f * FMath::Max(Strength, 0.15f);
	GustPhase = FMath::Fmod(GustPhase + Dt * SpeedCm * K, 2.0f * PI * 64.0f);

	if (!bLookedForCollection)
	{
		bLookedForCollection = true;
		WindCollection = LoadObject<UMaterialParameterCollection>(nullptr, WindCollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!WindCollection)
		{
			UE_LOG(LogWind, Warning, TEXT("%s not found: plants sway the old fixed way. Run the FoliageMaterials commandlet (art step foliage-materials)."), WindCollectionPath);
		}
	}
	if (WindCollection && GetWorld())
	{
		if (UMaterialParameterCollectionInstance* Instance = GetWorld()->GetParameterCollectionInstance(WindCollection))
		{
			const float Plants = FMath::Max(0.0f, GWindPlants.GetValueOnGameThread());
			Instance->SetVectorParameterValue(TEXT("WindA"), FLinearColor(static_cast<float>(Direction.X), static_cast<float>(Direction.Y), Strength * Plants, GustPhase));
			Instance->SetVectorParameterValue(TEXT("WindB"), FLinearColor(K, 0.8f, 1.0f, 0.0f));
			// The storm whose wind is hardest where the eye is bends the plants; there is seldom a second.
			FLinearColor StormA(0.0f, 0.0f, 0.0f, 0.0f);
			FLinearColor StormB(0.0f, 0.0f, 0.0f, 0.0f);
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (Sim && PC && PC->PlayerCameraManager && Want > 0.0f)
			{
				const FVector Origin = Source->GetWorldOrigin();
				const FVector2D Eye = FVector2D(PC->PlayerCameraManager->GetCameraLocation() - Origin) * 0.01;
				double Best = TNumericLimits<double>::Max();
				for (const colony::CycloneStorm& Storm : Sim->cyclones().storms())
				{
					const double Away = FVector2D::Distance(Eye, FVector2D(Storm.x, Storm.y)) - static_cast<double>(Storm.core);
					if (Storm.wait > 0 || Storm.strength <= 0.0f || Away >= Best)
					{
						continue;
					}
					Best = Away;
					StormA = FLinearColor(static_cast<float>(Origin.X) + Storm.x * 100.0f, static_cast<float>(Origin.Y) + Storm.y * 100.0f, Storm.core * 100.0f, Storm.outer * 100.0f);
					StormB = FLinearColor(Plants * Storm.peak * Storm.strength / FMath::Max(GWindMetres.GetValueOnGameThread(), 1.0f), Storm.spin, Storm.kind == colony::CycloneKind::Cyclone ? 1.0f : 0.0f, 0.0f);
				}
				// A singularity near by draws them in (docs/design/abilities.md "Singularity").
				for (const colony::GravityWell& Well : Sim->gravity().wells())
				{
					const double Away = FVector2D::Distance(Eye, FVector2D(Well.x, Well.y));
					const float Strong = colony::gravity::strength(Well);
					if (Strong <= 0.0f || Away >= Best)
					{
						continue;
					}
					Best = Away;
					StormA = FLinearColor(static_cast<float>(Origin.X) + Well.x * 100.0f, static_cast<float>(Origin.Y) + Well.y * 100.0f, 200.0f, Well.reach * 100.0f);
					StormB = FLinearColor(Plants * 40.0f * Strong / FMath::Max(GWindMetres.GetValueOnGameThread(), 1.0f), Well.spin, 0.0f, 1.0f);
				}
				// A blizzard whips them round as a small twister would.
				for (const colony::Blizzard& Storm : Sim->blizzards().storms())
				{
					const double Away = FVector2D::Distance(Eye, FVector2D(Storm.x, Storm.y));
					const float Strong = colony::blizzard::strength(static_cast<float>(Storm.age) / colony::blizzard::kSteps, static_cast<float>(Storm.life) / colony::blizzard::kSteps);
					if (Strong <= 0.0f || Away >= Best)
					{
						continue;
					}
					Best = Away;
					StormA = FLinearColor(static_cast<float>(Origin.X) + Storm.x * 100.0f, static_cast<float>(Origin.Y) + Storm.y * 100.0f, Storm.radius * 50.0f, Storm.radius * 120.0f);
					StormB = FLinearColor(Plants * colony::blizzard::kWind * Strong / FMath::Max(GWindMetres.GetValueOnGameThread(), 1.0f), 1.0f, 0.0f, 0.0f);
				}
			}
			Instance->SetVectorParameterValue(TEXT("StormA"), StormA);
			Instance->SetVectorParameterValue(TEXT("StormB"), StormB);
		}
	}
}

FVector UWindSubsystem::GetVelocity() const
{
	return GetDirection() * (FMath::Max(0.0f, GWindMetres.GetValueOnGameThread()) * 100.0f * Strength);
}

float UWindSubsystem::GetGustAt(const FVector& World) const
{
	return WindGust(FVector2D(World.X, World.Y), Direction, 2.0f * PI / WaveLengthCm, GustPhase);
}

bool UWindSubsystem::IsUnderRoof(const FVector& World) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (Sim)
	{
		const FVector Origin = Source->GetWorldOrigin();
		const colony::CellPos Cell{FMath::FloorToInt32((World.X - Origin.X) * 0.01), FMath::FloorToInt32((World.Y - Origin.Y) * 0.01), 0};
		return Sim->map().inBounds(Cell) && !Sim->weather().outdoors(Cell);
	}
	return false;
}

FVector UWindSubsystem::GetVelocityAt(const FVector& World) const
{
	const bool bRoof = IsUnderRoof(World);
	FVector Air = bRoof ? FVector::ZeroVector : GetVelocity() * (1.0f + 0.8f * GetGustAt(World));
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (Sim && !bRoof && !Sim->cyclones().storms().empty())
	{
		// A twister or a cyclone (docs/design/cyclone.md), as steady as it is drawn.
		const FVector Metres = (World - Source->GetWorldOrigin()) * 0.01;
		for (const colony::CycloneStorm& Storm : Sim->cyclones().storms())
		{
			const colony::CycloneWind Wind = colony::cyclone::windAt(Storm, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), 4.0f, false);
			Air += FVector(Wind.x, Wind.y, Wind.up) * 100.0;
		}
	}
	if (Sim && !Sim->gravity().wells().empty())
	{
		// A singularity draws the air in too, through any roof.
		const FVector Metres = (World - Source->GetWorldOrigin()) * 0.01;
		Air += UGravitySubsystem::AirAt(*Sim, Metres.X, Metres.Y, Metres.Z) * 100.0;
	}
	if (Sim && !Sim->blizzards().storms().empty())
	{
		// A blizzard: inside, under a roof too, and as far as the walls let it.
		const FVector Metres = (World - Source->GetWorldOrigin()) * 0.01;
		for (const colony::Blizzard& Storm : Sim->blizzards().storms())
		{
			const float Up = static_cast<float>(Metres.Z) - Storm.z;
			if (Storm.blows() && Up > -1.0f && Sim->blizzards().inside(Storm, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), Storm.level, FMath::Max(Up, 0.0f)))
			{
				float Wind[3];
				colony::blizzard::windAt(static_cast<float>(Metres.X) - Storm.x, static_cast<float>(Metres.Y) - Storm.y, Up, Storm.radius, Storm.high, static_cast<float>(Storm.age) / colony::blizzard::kSteps,
					colony::blizzard::strength(static_cast<float>(Storm.age) / colony::blizzard::kSteps, static_cast<float>(Storm.life) / colony::blizzard::kSteps), Storm.seed, Wind);
				Air += FVector(Wind[0], Wind[1], Wind[2]) * 100.0;
			}
		}
	}
	if (Sim)
	{
		// In a crushing wave hair and cloth stream with the water; just over it the air is dragged along.
		const FVector Metres = (World - Source->GetWorldOrigin()) * 0.01;
		for (const colony::Wave& Wave : Sim->waves().all())
		{
			float Depth = 0.0f, FlowX = 0.0f, FlowY = 0.0f;
			int32 AtX = 0, AtY = 0;
			if (Wave.water.sample(static_cast<float>(Metres.X), static_cast<float>(Metres.Y), Depth, FlowX, FlowY) && Wave.water.cellAt(static_cast<float>(Metres.X), static_cast<float>(Metres.Y), AtX, AtY))
			{
				const float Over = static_cast<float>(Metres.Z) - Wave.water.bed[colony::wave::Field::at(AtX, AtY)] - Depth;
				Air += FVector(FlowX, FlowY, 0.0) * 100.0 * static_cast<double>(Over < 0.0f ? 1.6f : FMath::Max(0.0f, 1.0f - Over));
			}
		}
	}
	if (!Blasts.still())
	{
		const FVector3f Metres(World * 0.01);
		const colony::cloth::Vec Shove = Blasts.airAt({Metres.X, Metres.Y, Metres.Z}, bRoof ? 0.0f : 1.0f);
		Air += FVector(Shove.x, Shove.y, Shove.z) * 100.0;
	}
	return Air;
}

void UWindSubsystem::Blow(const FVector& World, float RadiusM, bool bFire)
{
	if (GWindEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const FVector3f Metres(World * 0.01);
	Blasts.add({{Metres.X, Metres.Y, Metres.Z}, RadiusM, colony::blastAirSpeed(RadiusM, bFire), 0.0f, IsUnderRoof(World)});
}

FVector UWindSubsystem::GetHairWindAt(const FVector& World) const
{
	const float Share = FMath::Max(0.0f, GWindHair.GetValueOnGameThread());
	return Share > 0.0f ? GetVelocityAt(World) * Share : FVector::ZeroVector;
}

FString UWindSubsystem::GetLevelName() const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (GWindForce.GetValueOnGameThread() < 0.0f && Sim)
	{
		return UTF8_TO_TCHAR(colony::windLevelName(Sim->weather().windLevel()));
	}
	return Strength >= 1.9f ? TEXT("storm winds") : Strength >= 1.3f ? TEXT("windy") : Strength >= 0.45f ? TEXT("breezy") : TEXT("calm");
}
