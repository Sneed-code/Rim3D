// A harpy, a Serpentrix or a lizard-kin woman lays an egg (docs/design/egg-laying.md). The sim says what she is at and when the egg is
// there; how she moves is colony::eggPose, on the ground as the flight's pose is in the air. Her trousers are off while the sim says so
// (USimPawnSubsystem::MakeApparel), wings and tail rest by their own rules (PawnRest.cpp), and the egg falls as a loose thing.
#include "PawnActor.h"

#include "BloodSubsystem.h"
#include "BuildingSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "LooseSubsystem.h"
#include "MakeHumanAnimInstance.h"
#include "PawnFlightNode.h"
#include "SimSubsystem.h"
#include "SkinStretchSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/EggBelly.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/EggPose.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	constexpr float PawnEggInSeconds = 0.35f;
	constexpr float PawnEggOutSeconds = 0.45f;
	constexpr double PawnEggStepsPerSecond = 30.0;
	/** Radians a second, forward: enough that it rolls a hand's breadth before it lies still. */
	constexpr double PawnEggSpin = 9.0;
	constexpr double PawnEggBedSpin = 2.0;
	constexpr float PawnEggBedInSeconds = 0.3f;
	/** Down off the bed, at most this fast: she walks over its edge in a fifth of a second, and 60 cm in that time is no step but a jerk. */
	constexpr float PawnEggDownCmPerSecond = 230.0f;
	constexpr float PawnEggSinkCm = 2.0f;        // her feet in the bedding
	constexpr float PawnEggDrySeconds = 60.0f;   // real seconds at 1x: half an hour
	/** The damp patch it leaves: small enough to stay clear of her feet, a hand and a half to either side. */
	constexpr float PawnEggDampCm = 14.0f;

	/** Metres from a point to the bed's edge: above 0 on it, below 0 beside it. */
	float PawnEggOverEdge(const FBox2f& Plan, const FVector2f& At)
	{
		const FVector2f Out(FMath::Max(Plan.Min.X - At.X, At.X - Plan.Max.X), FMath::Max(Plan.Min.Y - At.Y, At.Y - Plan.Max.Y));
		return FMath::Max(Out.X, Out.Y) <= 0.0f ? -FMath::Max(Out.X, Out.Y) : -FVector2f(FMath::Max(Out.X, 0.0f), FMath::Max(Out.Y, 0.0f)).Size();
	}
}

void ASimPawnActor::DryEgg(float DeltaTime)
{
	if (EggFilmLeft <= 0.0f)
	{
		return;
	}
	EggFilmLeft = FMath::Max(0.0f, EggFilmLeft - DeltaTime / PawnEggDrySeconds);
	if (UInstancedStaticMeshComponent* Film = EggFilm.Get())
	{
		Film->SetCustomPrimitiveDataFloat(WetnessShared::OwnDataIndex, FMath::Sqrt(EggFilmLeft));
	}
}

void ASimPawnActor::UpdateEggBed(const USimSubsystem& Bridge, const colony::ThingView& Now, bool bOff, float DeltaTime)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (Now.eggBed != colony::kNoEntity && Now.eggBed != EggBed && Sim && Bridge.GetDefs())
	{
		const entt::registry& Things = Sim->things().registry();
		const colony::Footprint* Foot = Things.valid(Now.eggBed) ? Things.try_get<colony::Footprint>(Now.eggBed) : nullptr;
		const colony::ThingView* Bed = Foot ? Bridge.GetCurrentSnapshot().find(Now.eggBed) : nullptr;
		if (Bed && Bed->def.valid())
		{
			const colony::CellRect Rect = Foot->rect();
			EggBed = Now.eggBed;
			EggBedPlan = FBox2f(FVector2f(Rect.minX, Rect.minY), FVector2f(Rect.minX + Rect.sizeX, Rect.minY + Rect.sizeY));
			EggBedTopCm = 100.0f * colony::mattressTop(Bridge.GetDefs()->get(Bed->def));
			EggLast.room = 0.0f;
			EggBedShare = 0.0f;
			// As the bed is drawn, where her two feet will be: a duvet is higher than what one lies on, and gives a little.
			const colony::Worker* Work = Things.try_get<colony::Worker>(Thing);
			UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
			float FaceX = 0.0f;
			float FaceY = 0.0f;
			if (Work && Buildings && Sim->eggLaying().faces(Work->job, FaceX, FaceY))
			{
				const float Tall = FMath::Max(0.3f, GetBodyScale());
				const float X = static_cast<float>(Work->job.cell.x) + 0.5f + 0.08f * Tall * FaceX;
				const float Y = static_cast<float>(Work->job.cell.y) + 0.5f + 0.08f * Tall * FaceY;
				float Tops[2] = {};
				float Roof = 0.0f;
				bool bFound = true;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const float Aside = (Side == 0 ? 0.2f : -0.2f) * Tall;
					bFound &= Buildings->GetBedding(EggBed, X - FaceY * Aside, Y + FaceX * Aside, 0.08f, Tops[Side], Roof);
				}
				if (bFound)
				{
					EggBedTopCm = FMath::Max(100.0f * 0.5f * (Tops[0] + Tops[1]) - PawnEggSinkCm, 0.0f);
					EggLast.room = Roof > 0.0f ? (Roof - 0.01f * EggBedTopCm) / Tall : 0.0f;
				}
			}
		}
	}
	const float LiftWas = EggLiftCm;
	EggLiftCm = 0.0f;
	EggStepWeight = 0.0f;
	if (EggBed == colony::kNoEntity)
	{
		return;
	}
	const FVector Here = (GetActorLocation() - Bridge.SimToWorld(0.0f, 0.0f, Now.level)) * 0.01;
	const float Over = PawnEggOverEdge(EggBedPlan, FVector2f(static_cast<float>(Here.X), static_cast<float>(Here.Y)));
	const float Size = FMath::Max(0.3f, GetBodyScale());
	// Off it again, asleep on it (the sleeping pose has its own lift), carried away or flying: done with it.
	if (bOff || (Now.eggBed == colony::kNoEntity && Over < -colony::eggStepBefore(0.01f * EggBedTopCm / Size) * Size))
	{
		EggBed = colony::kNoEntity;
		EggLast.room = 0.0f;
		return;
	}
	EggBedShare = FMath::FInterpConstantTo(EggBedShare, 1.0f, DeltaTime, 1.0f / PawnEggBedInSeconds);
	const float Was = EggStepNow.at;
	EggStepNow.at = Over / Size;
	EggStepNow.rise = 0.01f * EggBedTopCm / Size;
	if (FMath::Abs(EggStepNow.at - Was) > 0.002f)
	{
		EggStepNow.down = EggStepNow.at < Was;
	}
	// Up with the edge, or her feet go into the bed; down as somebody hops off.
	EggLiftCm = FMath::Max(100.0f * Size * colony::eggStepLift(EggStepNow) * EggBedShare,
		LiftWas - PawnEggDownCmPerSecond * DeltaTime);  // DeltaTime is the game's
	// A bedroll is only a pad: she walks onto it.
	const float Edge = EggStepNow.at < 0.0f ? -EggStepNow.at / colony::eggStepBefore(EggStepNow.rise) : EggStepNow.at / colony::kEggStepReach;
	EggStepWeight = EggBedTopCm < 15.0f ? 0.0f : FMath::SmoothStep(0.0f, 1.0f, (1.0f - Edge) * 4.0f) * EggBedShare;
}

void ASimPawnActor::UpdateEggLaying(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, bool bFlies, float DeltaTime)
{
	DryEgg(DeltaTime);
	UpdateEggBed(Bridge, Now, bFlies || bRagdoll || Now.dead || Now.downed || Now.carriedBy != colony::kNoEntity, DeltaTime);
	const bool bLays = Now.eggPhase != 0 && !bFlies && !bRagdoll && !Now.dead && !Now.downed;
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim || (!bLays && EggWeight <= 0.0f && EggStepWeight <= 0.0f))
	{
		EggFace = colony::EggLook();
		return;
	}
	// Called away, she eases out of it from wherever she was.
	EggWeight = bFlies || bRagdoll ? 0.0f : FMath::FInterpConstantTo(EggWeight, bLays ? 1.0f : 0.0f, DeltaTime, 1.0f / (bLays ? PawnEggInSeconds : PawnEggOutSeconds));
	if (bLays)
	{
		EggLast.phase = static_cast<colony::EggPhase>(Now.eggPhase);
		const bool bSame = Before && Before->eggPhase == Now.eggPhase && Before->eggShare <= Now.eggShare;
		EggLast.share = bSame ? FMath::Lerp(Before->eggShare, Now.eggShare, Bridge.GetBlendAlpha()) : Now.eggShare;
	}
	if (bLays || EggStepWeight > 0.0f)
	{
		EggLast.legs = Anim->LegLength * 0.5f * (1.0f + Anim->ShinLength);
		EggLast.shin = Anim->ShinLength;
		EggLast.heel = Harpy.bOn ? 0.01f * Harpy.HeelCm() : 0.0f;
		EggLast.toes = Harpy.HasBirdLegs() ? Harpy.Toes : 0.0f;
		EggLast.human = !Harpy.HasBirdLegs();
	}
	EggLast.time = static_cast<float>(FMath::Fmod((static_cast<double>(Bridge.GetSteps()) + Bridge.GetBlendAlpha()) / PawnEggStepsPerSecond, 3600.0));
	colony::FlightPose Pose;
	EggLast.onBed = EggBed != colony::kNoEntity;
	colony::eggPose(EggLast, Pose, EggFace);
	if (!bLays)
	{
		EggFace = colony::EggLook();
	}
	if (FlightWeight <= 0.0f && EggWeight <= 0.0f && EggStepWeight > 0.0f)
	{
		colony::eggStepPose(EggLast, EggStepNow, Pose);
		Anim->SetFlight(EggStepWeight, Pose);
	}
	else if (FlightWeight <= 0.0f)
	{
		Anim->SetFlight(FMath::SmoothStep(0.0f, 1.0f, EggWeight), Pose);
	}

	ShowEggBelly(bLays);

	// The egg: let go of from beneath her, once, and the loose things' rule does the rest.
	const uint32 Egg = Now.egg != colony::kNoEntity ? static_cast<uint32>(entt::to_integral(Now.egg)) : 0u;
	if (Egg == 0 || Egg == EggSeen || !bLays || Now.eggPhase != static_cast<uint8>(colony::EggPhase::Drop))
	{
		return;
	}
	const colony::ThingView* Laid = Bridge.GetCurrentSnapshot().find(Now.egg);
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	if (!Laid || !Loose)
	{
		return;
	}
	EggSeen = Egg;
	colony::PoseVec At;
	colony::PoseVec Speed;
	colony::eggStart(EggLast, At, Speed);
	// The pose's frame: x to her left, y behind her.
	const double Size = 100.0 * GetBodyScale();
	const FVector Ahead = GetActorForwardVector();
	const FVector Right = GetActorRightVector();
	const FVector From = GetActorLocation() - Right * (At.x * Size) - Ahead * (At.y * Size) + FVector(0.0, 0.0, At.z * Size + EggLiftCm);
	const FVector Velocity = -Right * (Speed.x * 100.0) - Ahead * (Speed.y * 100.0) + FVector(0.0, 0.0, Speed.z * 100.0);
	Loose->DropItem(*Laid, From, Velocity, Right * (EggLast.onBed ? PawnEggBedSpin : PawnEggSpin));

	// It is wet, and so is a small patch of what lies beneath her. Both dry.
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	EggFilm = Buildings ? Buildings->GetItemComponent(*Laid) : nullptr;
	EggFilmLeft = 1.0f;
	if (UBloodSubsystem* Marks = GetWorld()->GetSubsystem<UBloodSubsystem>())
	{
		Marks->AddDamp(FVector(From.X, From.Y, GetActorLocation().Z + EggLiftCm), PawnEggDampCm * GetBodyScale(), this);
	}
}

void ASimPawnActor::ShowEggBelly(bool bLays)
{
	const colony::EggBulge Bulge = colony::eggBulge(EggLast.phase, EggLast.share);
	USkinStretchSubsystem* Stretch = bLays && Bulge.shows > 0.0f ? GetWorld()->GetSubsystem<USkinStretchSubsystem>() : nullptr;
	if (Stretch)
	{
		Stretch->Show(MakeHumanMesh, WornMeshes, colony::eggBellyWay(), {colony::eggBellyLoad(Bulge)}, colony::eggBellySkin(Bulge));
	}
}
