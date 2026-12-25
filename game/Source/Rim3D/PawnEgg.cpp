// A harpy, a Serpentrix or a lizard-kin woman lays an egg (docs/design/egg-laying.md). The sim says what she is at and when the egg is
// there; how she moves is colony::eggPose, on the ground as the flight's pose is in the air. Her trousers are off while the sim says so
// (USimPawnSubsystem::MakeApparel), wings and tail rest by their own rules (PawnRest.cpp), and the egg falls as a loose thing.
#include "PawnActor.h"

#include "LooseSubsystem.h"
#include "MakeHumanAnimInstance.h"
#include "PawnFlightNode.h"
#include "SimSubsystem.h"
#include "SkinStretchSubsystem.h"

#include "ColonySim/EggBelly.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/EggPose.h"
#include "ColonySim/Snapshot.h"

namespace
{
	constexpr float PawnEggInSeconds = 0.35f;
	constexpr float PawnEggOutSeconds = 0.45f;
	constexpr double PawnEggStepsPerSecond = 30.0;
	/** Radians a second, forward: enough that it rolls a hand's breadth before it lies still. */
	constexpr double PawnEggSpin = 9.0;
}

void ASimPawnActor::UpdateEggLaying(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, bool bFlies, float DeltaTime)
{
	const bool bLays = Now.eggPhase != 0 && !bFlies && !bRagdoll && !Now.dead && !Now.downed;
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim || (!bLays && EggWeight <= 0.0f))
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
		EggLast.legs = Anim->LegLength * 0.5f * (1.0f + Anim->ShinLength);
		EggLast.shin = Anim->ShinLength;
		EggLast.heel = Harpy.bOn ? 0.01f * Harpy.HeelCm() : 0.0f;
		EggLast.toes = Harpy.HasBirdLegs() ? Harpy.Toes : 0.0f;
		EggLast.human = !Harpy.HasBirdLegs();
	}
	EggLast.time = static_cast<float>(FMath::Fmod((static_cast<double>(Bridge.GetSteps()) + Bridge.GetBlendAlpha()) / PawnEggStepsPerSecond, 3600.0));
	colony::FlightPose Pose;
	colony::eggPose(EggLast, Pose, EggFace);
	if (!bLays)
	{
		EggFace = colony::EggLook();
	}
	if (FlightWeight <= 0.0f)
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
	const FVector From = GetActorLocation() - Right * (At.x * Size) - Ahead * (At.y * Size) + FVector(0.0, 0.0, At.z * Size);
	const FVector Velocity = -Right * (Speed.x * 100.0) - Ahead * (Speed.y * 100.0) + FVector(0.0, 0.0, Speed.z * 100.0);
	Loose->DropItem(*Laid, From, Velocity, Right * PawnEggSpin);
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
