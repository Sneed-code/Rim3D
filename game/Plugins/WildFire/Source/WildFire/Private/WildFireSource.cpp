#include "WildFireSource.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"

namespace
{
	/** 0 to 1, soft, a few metres from hill to hill. */
	float WildFireSourceLump(float X, float Y)
	{
		return FMath::Clamp(0.5f + 0.5f * FMath::PerlinNoise2D(FVector2D(static_cast<double>(X), static_cast<double>(Y))), 0.0f, 1.0f);
	}
}

AWildFireSource::AWildFireSource()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWildFireSource::BeginPlay()
{
	Super::BeginPlay();
	if (bBurning)
	{
		Ignite();
	}
}

void AWildFireSource::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWildFireSubsystem* Fire = GetWorld() ? GetWorld()->GetSubsystem<UWildFireSubsystem>() : nullptr)
	{
		Fire->Forget(this);
	}
	Super::EndPlay(Reason);
}

void AWildFireSource::Ignite()
{
	bLit = true;
	bBurning = true;
	Age = 0.0f;
	OutAt = -1.0f;
	SinceSaid = 1.0f;
}

void AWildFireSource::PutOut()
{
	if (bLit && OutAt < 0.0f)
	{
		OutAt = Age;
	}
	bBurning = false;
}

void AWildFireSource::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bLit)
	{
		return;
	}
	Age += DeltaTime;
	SinceSaid += DeltaTime;
	// Four times a second is often enough: the fire finds its own way between the squares.
	if (SinceSaid >= 0.25f)
	{
		SinceSaid = 0.0f;
		Say();
	}
}

void AWildFireSource::Say()
{
	UWildFireSubsystem* const Fire = GetWorld() ? GetWorld()->GetSubsystem<UWildFireSubsystem>() : nullptr;
	if (!Fire)
	{
		return;
	}
	const FVector Foot = GetActorLocation();
	const FVector2f Blow(static_cast<float>(Wind.X) * 0.01f, static_cast<float>(Wind.Y) * 0.01f);
	const bool bStays = ReachM <= StartsM + 0.01f;
	const int32 Far = FMath::CeilToInt32(FMath::Max(ReachM, StartsM));
	TArray<FWildFireSpot> Now;
	TArray<FWildFireSpot> Gone;
	for (int32 Y = -Far; Y <= Far; ++Y)
	{
		for (int32 X = -Far; X <= Far; ++X)
		{
			const FVector2f At(static_cast<float>(X), static_cast<float>(Y));
			const float Away = At.Size();
			if (Away > FMath::Max(ReachM, StartsM))
			{
				continue;
			}
			// With the wind it runs, against it it creeps; here it finds much to burn, there little.
			const float Along = Away > 0.01f ? FVector2f::DotProduct(At / Away, Blow) : 0.0f;
			const float Pace = SpreadMs * FMath::Clamp(1.0f + 0.45f * Along, 0.25f, 4.0f);
			const float Ragged = 0.65f + 0.7f * WildFireSourceLump(static_cast<float>(Foot.X) * 0.01f * 0.21f + At.X * 0.21f, static_cast<float>(Foot.Y) * 0.01f * 0.21f + At.Y * 0.21f);
			const float Arrives = FMath::Max(0.0f, Away - StartsM) * Ragged / FMath::Max(Pace, 0.001f);
			if (Age < Arrives || (OutAt >= 0.0f && OutAt < Arrives))
			{
				continue;
			}
			const float Since = Age - Arrives;
			float Strength = FMath::Min(1.0f, 0.15f + Since / 4.0f);
			Strength *= bStays ? 1.0f : FMath::Clamp((BurnsFor - Since) / 5.0f, 0.0f, 1.0f);
			Strength *= OutAt >= 0.0f ? FMath::Clamp(1.0f - (Age - OutAt) / 5.0f, 0.0f, 1.0f) : 1.0f;
			FWildFireSpot Spot;
			Spot.Where = Foot + FVector(static_cast<double>(X) * 100.0, static_cast<double>(Y) * 100.0, 0.0);
			Spot.bOnGround = true;
			Spot.Strength = Strength;
			Spot.FlamesCm = FlamesM * 100.0f;
			Spot.Lasts = Lasts;
			(Strength > 0.0f ? Now : Gone).Add(Spot);
		}
	}
	Fire->SetWind(Wind);
	Fire->SetFires(this, Now);
	Fire->SetBurnt(this, Gone);
	if (Now.IsEmpty() && Age > 1.0f)
	{
		bLit = false;  // burned out: what it left stays as it was last said
	}
}
