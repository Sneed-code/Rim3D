#include "RiftFxSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

#include "BlastFxSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SoundSubsystem.h"
#include "SpellGasSubsystem.h"

#include "ColonySim/ClimbOut.h"
#include "ColonySim/Snapshot.h"

namespace
{
	constexpr uint32 RiftShapes = 97u;                   // edges of its own there are: small numbers, for the sines in RiftEdge
	constexpr float RiftAskAgain = 1.0f;

	void RiftCue(USoundSubsystem* Sounds, const TCHAR* Cue, const FVector& At)
	{
		if (Sounds)
		{
			Sounds->PlayCue(Cue, At);
		}
	}
}

bool URiftFxSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URiftFxSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URiftFxSubsystem, STATGROUP_Tickables);
}

void URiftFxSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Rifts.Reset();
	Climbers.Reset();
	Super::Deinitialize();
}

bool URiftFxSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("RiftRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

void URiftFxSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	Source->AdvanceFrame(DeltaTime);
	if (Rifts.IsEmpty() && Climbers.IsEmpty() && Source->GetCurrentSnapshot().rifts.empty())
	{
		return;
	}
	DrawRifts(*Source, DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0)));
	DrawClimbers(*Source);
}

void URiftFxSubsystem::DrawRifts(const USimSubsystem& Source, float Delta)
{
	USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	// By day the eye is set higher and the light still shows close by.
	const float Day = FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
	for (const colony::RiftView& View : Source.GetCurrentSnapshot().rifts)
	{
		FRiftLook& Look = Rifts.FindOrAdd(View.id);
		const bool bNew = Look.Seen == 0;
		Look.Seen = GFrameCounter;
		Look.At = Source.GetWorldOrigin() + FVector(View.x, View.y, View.z) * 100.0;
		Look.Clock += Delta;
		// The sim says it a step at a time; the edge glides.
		Look.Open = bNew ? View.open : FMath::FInterpTo(Look.Open, View.open, Delta, 12.0f);
		if (bNew)
		{
			++Stats.Rifts;
			if (View.age < 0.5f)
			{
				// (Not for one that stood already in a game just loaded.)
				RiftCue(Sounds, TEXT("Rift_Open"), Look.At);
				if (Blast)
				{
					Blast->SpawnBurrowBurst(Look.At, 1.6f);
				}
			}
		}
		if (View.shutting >= 0.0f && !Look.bShut)
		{
			Look.bShut = true;
			RiftCue(Sounds, TEXT("Rift_Close"), Look.At);
		}
		if (Gas && Look.Live != 0 && !Gas->KeepRift(Look.Live, Look.Open))
		{
			Look.Live = 0;
		}
		Look.AskAgain -= Delta;
		if (Gas && Look.Live == 0 && Look.AskAgain <= 0.0f && !Look.bShut)
		{
			// It was too far off, or two others had it: it wells up when there is room.
			Look.AskAgain = RiftAskAgain;
			Look.Live = Gas->OpenRift(Look.At, View.reach, View.hole, View.level, 1u + View.id % RiftShapes, FLinearColor(View.light[0], View.light[1], View.light[2]));
			Gas->KeepRift(Look.Live, Look.Open);
		}
		if (Gas && Look.bShut)
		{
			Gas->ShutRift(Look.Live);  // what lies about goes back down the hole
		}
		Stats.LiveFrames += Look.Live != 0 ? 1 : 0;
		if (Sounds)
		{
			Sounds->HoldLoop(TEXT("Rift_Hold"), View.id, Look.At + FVector(0.0, 0.0, 40.0), FMath::Min(1.0f, View.open * 1.3f));
		}
		if (!Look.Light.IsValid() && EnsureScene())
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(0.0f);
			Light->SetLightColor(FLinearColor(View.light[0], View.light[1], View.light[2]));
			Light->SetAttenuationRadius((View.reach + 3.0f) * 100.0f);
			Light->SetSourceRadius(View.hole * 60.0f);
			Light->SetCastShadows(true);  // whoever climbs out stands black against it
			Light->SetupAttachment(Holder->GetRootComponent());
			Light->RegisterComponent();
			Look.Light = Light;
		}
		if (UPointLightComponent* Light = Look.Light.Get())
		{
			// Slow, uneven, like breath; just over the hole, so that it lights bellies and hands from below.
			const float Breath = 0.75f + 0.35f * FMath::PerlinNoise1D(Look.Clock * 0.9f + static_cast<float>(View.id % RiftShapes));
			Light->SetWorldLocation(Look.At + FVector(0.0, 0.0, 25.0));
			Light->SetIntensity(1.6f * View.hole * View.hole * Look.Open * Breath * Day);
			Light->SetVisibility(Look.Open > 0.01f);
		}
	}
	for (auto It = Rifts.CreateIterator(); It; ++It)
	{
		FRiftLook& Look = It.Value();
		if (Look.Seen == GFrameCounter)
		{
			continue;
		}
		if (Gas)
		{
			Gas->KeepRift(Look.Live, 0.0f);
			Gas->ShutRift(Look.Live);  // it settles by itself from here
		}
		if (UPointLightComponent* Light = Look.Light.Get())
		{
			Light->DestroyComponent();
		}
		It.RemoveCurrent();
	}
}

void URiftFxSubsystem::DrawClimbers(const USimSubsystem& Source)
{
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	for (const colony::ThingView& View : Source.GetCurrentSnapshot().things)
	{
		const colony::ThingView::Rising& Rising = View.rising;
		if (Rising.share < 0.0f)
		{
			continue;
		}
		FClimberLook& Look = Climbers.FindOrAdd(View.id);
		const bool bNew = Look.Seen == 0;
		Look.Seen = GFrameCounter;
		const float Was = bNew ? Rising.share : Look.Share;
		Look.Share = Rising.share;
		const FVector Way(Rising.dx, Rising.dy, 0.0);
		const FVector Edge = Source.SimToWorld(Rising.x - Rising.dx * (Rising.away - Rising.hole), Rising.y - Rising.dy * (Rising.away - Rising.hole), View.level);
		if (bNew && Rising.share < 0.3f)
		{
			++Stats.Climbers;
			RiftCue(Sounds, Rising.floats ? TEXT("Rift_Rise") : TEXT("Rift_Climb"), Edge);
		}
		if (Rising.floats || Rising.falls)
		{
			continue;
		}
		// Where each foremost hand comes down on the edge it tears earth loose.
		for (const bool bRight : {false, true})
		{
			const auto Grips = [bRight](float Share)
			{
				const colony::climb::Leg::At At = colony::climb::legAt(Share, 0.0f, bRight).at;
				return At != colony::climb::Leg::At::Hangs && At != colony::climb::Leg::At::Reaches;
			};
			if (Grips(Rising.share) && !Grips(Was))
			{
				++Stats.Grips;
				const FVector Side(-Rising.dy, Rising.dx, 0.0);
				const FVector At = Edge + Way * 15.0 + Side * (bRight ? 45.0 : -45.0);
				RiftCue(Sounds, TEXT("Rift_Grip"), At);
				if (Blast)
				{
					Blast->SpawnGripDust(At, Way);
				}
			}
		}
	}
	for (auto It = Climbers.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen != GFrameCounter)
		{
			It.RemoveCurrent();
		}
	}
}
