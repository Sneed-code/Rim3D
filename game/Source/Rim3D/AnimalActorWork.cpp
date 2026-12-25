// Worker machines on screen (docs/design/worker-mechs.md): which of its clips a machine plays for the job it is on, the load
// on a hauler's forks, and the sparks, dust and light of its work. All of it only shows what the sim says.
#include "AnimalActor.h"

#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"

#include "ColonySim/Snapshot.h"

namespace
{
	// Slower than this (cm/s) a worker counts as standing at its job; faster than WorkerWalksOff it stops a lift part way.
	constexpr float WorkerStandingSpeed = 8.0f;
	constexpr float WorkerWalksOff = 30.0f;
	// A load on the forks is drawn no wider or taller than this (cm); a small stack at its own size.
	constexpr double WorkerLoadWidth = 62.0;
	constexpr double WorkerLoadHeight = 55.0;

	/** What a work sound's moment looks like: for `Seconds` from the sound's time, something every `Every` seconds. */
	struct FWorkerFx
	{
		const TCHAR* CueEnd;
		float Seconds;
		float Every;
		float Strength;
		bool bWeld;
		EImpactDust Dust;
	};
	const FWorkerFx WorkerFx[] = {
		{TEXT("_Weld"), 0.90f, 0.13f, 0.0f, true, EImpactDust::Metal},
		{TEXT("_Bore"), 1.00f, 0.16f, 0.30f, false, EImpactDust::Stone},
		{TEXT("_Rubble"), 0.30f, 0.15f, 0.50f, false, EImpactDust::Stone},
		{TEXT("_Cut"), 0.10f, 0.20f, 0.08f, false, EImpactDust::Soil},
		{TEXT("_Sow"), 0.10f, 0.20f, 0.12f, false, EImpactDust::Soil},
		{TEXT("_Brushes"), 3.00f, 0.30f, 0.07f, false, EImpactDust::Soil},
	};
}

FName ASimAnimalActor::WorkRole(const colony::ThingView& Now, float Moving) const
{
	const bool bCleaning = Now.job == colony::JobType::CleanFilth;  // the sim's atWork covers the hands-on jobs only
	if (Now.lifeStage >= 0 || Now.dead || Now.downed || Moving > WorkerStandingSpeed || Model.Extra.IsEmpty() || !(Now.atWork || bCleaning))
	{
		return NAME_None;
	}
	const TCHAR* Wanted = TEXT("Work");
	switch (Now.job)
	{
		case colony::JobType::Mine: Wanted = TEXT("Mine"); break;
		case colony::JobType::SowCrop: Wanted = TEXT("Work_Sow"); break;
		case colony::JobType::BuildFrame: Wanted = Now.workHigh ? TEXT("Work_High") : TEXT("Work"); break;
		case colony::JobType::Deconstruct:
		case colony::JobType::WindowWork:
		case colony::JobType::HangBunting:
		case colony::JobType::StringWire:
		case colony::JobType::WireWork:
		case colony::JobType::AffectRoof: Wanted = TEXT("Work_High"); break;
		default: break;
	}
	if (ExtraClip(Wanted))
	{
		return FName(Wanted);
	}
	return ExtraClip(TEXT("Work")) ? FName(TEXT("Work")) : NAME_None;
}

FName ASimAnimalActor::CarryRole(const colony::ThingView& Now, const TCHAR* ClipRole) const
{
	return Now.lifeStage < 0 && Now.carriedCount > 0 && ExtraClip(ClipRole) ? FName(ClipRole) : NAME_None;
}

void ASimAnimalActor::EndWork()
{
	if (LoadMesh)
	{
		LoadMesh->SetVisibility(false);
	}
	if (WeldLight)
	{
		WeldLight->SetVisibility(false);
	}
}

void ASimAnimalActor::UpdateWorker(const colony::ThingView& Now, const colony::ThingView* Before, float Moving, float DeltaTime)
{
	if (Before && !Now.dead && !Now.downed && ExtraClip(TEXT("Lift")) && (Now.carriedCount > 0) != (Before->carriedCount > 0))
	{
		// Something taken up or put down: the sim does it in a moment, so the clip plays only while the machine stands there.
		const bool bUp = Now.carriedCount > 0;
		PlayMechCue(bUp ? TEXT("lift") : TEXT("lower"));
		if (Moving <= WorkerWalksOff && !bOneShot)
		{
			bLifting = PlayRole(bUp ? TEXT("Lift") : TEXT("Lower"), ESimAnimalPose::Hit);
		}
	}
	if (bLifting && (!bOneShot || Moving > WorkerWalksOff))
	{
		bLifting = false;
		bOneShot = false;
	}
	UpdateLoad(Now);
	UpdateWorkFx(DeltaTime);
}

void ASimAnimalActor::UpdateLoad(const colony::ThingView& Now)
{
	static const FName HoldBone(TEXT("Fx_Hold"));
	UStaticMesh* Item = nullptr;
	if (Now.carriedCount > 0 && !Now.dead && !Now.downed && Body && Body->GetBoneIndex(HoldBone) != INDEX_NONE &&
		(Detail == ESimAnimalDetail::Near || Detail == ESimAnimalDetail::Mid))
	{
		if (UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>())
		{
			Item = Buildings->GetItemMesh(Now.carriedDef);
		}
	}
	if (!Item)
	{
		if (LoadMesh)
		{
			LoadMesh->SetVisibility(false);
		}
		return;
	}
	if (!LoadMesh)
	{
		LoadMesh = NewObject<UStaticMeshComponent>(this);
		LoadMesh->SetMobility(EComponentMobility::Movable);
		LoadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LoadMesh->SetupAttachment(GetRootComponent());
		LoadMesh->RegisterComponent();
	}
	if (LoadMesh->GetStaticMesh() != Item)
	{
		LoadMesh->SetStaticMesh(Item);
	}
	// It stands on the forks: its underside on the hold point, square to the machine, tipping with it.
	const FBoxSphereBounds Bounds = Item->GetBounds();
	const double Wide = 2.0 * FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y);
	const double Fit = FMath::Min3(1.0, WorkerLoadWidth / FMath::Max(Wide, 1.0), WorkerLoadHeight / FMath::Max(2.0 * Bounds.BoxExtent.Z, 1.0));
	const USkinnedMeshComponent* Drawn = Posed ? static_cast<const USkinnedMeshComponent*>(Posed.Get()) : static_cast<const USkinnedMeshComponent*>(Body.Get());
	const FVector Hold = Drawn->GetSocketLocation(HoldBone);
	const FQuat Turn = GetActorQuat();
	LoadMesh->SetWorldScale3D(FVector(Fit));
	LoadMesh->SetWorldLocationAndRotation(Hold - Turn.RotateVector(FVector(Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z - Bounds.BoxExtent.Z) * Fit), Turn);
	LoadMesh->SetVisibility(true);
}

void ASimAnimalActor::UpdateWorkFx(float DeltaTime)
{
	bool bArc = false;
	const UAnimSingleNodeInstance* Single = Body ? Body->GetSingleNodeInstance() : nullptr;
	const TArray<FSimMechClipSound>* Events = Pose == ESimAnimalPose::Work && Detail == ESimAnimalDetail::Near ? Model.Sounds.ByRole.Find(ShownRole) : nullptr;
	UBlastFxSubsystem* Blast = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Events && Single && Blast)
	{
		const float At = Single->GetCurrentTime();
		WorkFxIn -= DeltaTime;
		for (const FSimMechClipSound& Event : *Events)
		{
			for (const FWorkerFx& Look : WorkerFx)
			{
				if (!Event.Cue.EndsWith(Look.CueEnd) || At < Event.Time || At > Event.Time + Look.Seconds || Body->GetBoneIndex(Event.Bone) == INDEX_NONE)
				{
					continue;
				}
				const FVector Point = Body->GetSocketLocation(Event.Bone);
				bArc = bArc || Look.bWeld;
				if (Look.bWeld)
				{
					if (!WeldLight)
					{
						WeldLight = NewObject<UPointLightComponent>(this);
						WeldLight->SetMobility(EComponentMobility::Movable);
						WeldLight->SetCastShadows(false);
						WeldLight->SetAttenuationRadius(350.0f);
						WeldLight->SetLightColor(FLinearColor(0.65f, 0.8f, 1.0f));
						WeldLight->SetupAttachment(GetRootComponent());
						WeldLight->RegisterComponent();
					}
					WeldLight->SetWorldLocation(Point);
					WeldLight->SetIntensity(FMath::FRandRange(1500.0f, 6000.0f));
				}
				if (WorkFxIn > 0.0f || DeltaTime <= 0.0f)
				{
					continue;
				}
				WorkFxIn = Look.Every * FMath::FRandRange(0.8f, 1.5f);
				if (Look.bWeld)
				{
					Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, Point, FMath::FRandRange(18.0f, 32.0f), 0.35f, FLinearColor(1.0f, 0.75f, 0.45f), 1.6f);
				}
				else
				{
					const FVector Back = -GetActorForwardVector();
					Blast->AddSurfaceImpact(Point, Back, Back, Look.Strength, Look.Dust);
				}
			}
		}
	}
	if (WeldLight)
	{
		WeldLight->SetVisibility(bArc);
	}
}
