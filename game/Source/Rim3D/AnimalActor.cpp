#include "AnimalActor.h"
#include "ColonySim/Sound.h"
#include "SoundSubsystem.h"
#include "WaterDraw.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "AnimalSubsystem.h"
#include "BloodSubsystem.h"
#include "BlastFxSubsystem.h"
#include "FightSubsystem.h"
#include "SimSubsystem.h"
#include "ColonySim/Sim.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Snapshot.h"

namespace
{
	// How fast an animal turns to face where it walks, degrees per second at 1x.
	constexpr float AnimalTurnRate = 360.0f;
	// Slower than this (cm/s) an animal keeps facing the way it faced.
	constexpr float AnimalTurnSpeed = 15.0f;
	// Farther than this in one frame is a jump (spawn, load), not a walk.
	constexpr float AnimalTeleportDistance = 300.0f;
	// Above this speed (cm/s) an animal gallops instead of walking.
	constexpr float AnimalGallopSpeed = 280.0f;
	// Share of its adult size an animal is drawn at by life stage (baby, juvenile, adult).
	constexpr float AnimalStageScale[3] = {0.5f, 0.75f, 1.0f};
	// Moving slower than this (cm/s) counts as standing.
	constexpr float AnimalStandingSpeed = 8.0f;
	// Mid-distance animals update their pose this often (seconds).
	constexpr float AnimalMidTickInterval = 0.125f;
	/** War machines (sneed 2026-12-03, "improve mech combat ... work on their movements"): */
	constexpr float MachinePoseBlendSeconds = 0.3f;     // walk, stand, run and fight clips cross-fade this long
	constexpr float MachineTurnInPlaceRate = 110.0f;    // degrees a second a standing machine turns to face its fight
	constexpr float MachineTurnShuffleDeg = 6.0f;       // turning more than this still: its legs walk it round
	constexpr float MachineHurtFxBelow = 0.45f;         // whole health under which it spits sparks and smoke
	constexpr float MachineLimpBelow = 0.3f;            // whole health under which its walk stutters
	constexpr float MachineJoltDegPerStrength = 7.0f;   // the rock a blow gives (Jolt), degrees per unit
	constexpr float MachineJoltStiffness = 90.0f;       // the rock's spring back (1/s^2) and damping (1/s)
	constexpr float MachineJoltDamping = 11.0f;
}

ASimAnimalActor::ASimAnimalActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetRelativeRotation(FRotator(0.0, kMeshYawOffset, 0.0));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	Body->bReceivesDecals = true;
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
}

void ASimAnimalActor::Setup(const FSimAnimalModel& InModel, float InArtScale, colony::Entity InThing)
{
	Model = InModel;
	ArtScale = InArtScale * InModel.FitScale;
	Thing = InThing;
	Body->SetSkeletalMesh(Model.Mesh);
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	for (USkeletalMesh* Piece : Model.Parts)
	{
		// Eyes, teeth, fur cards: drawn on the body's pose, no animation of their own.
		USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(this);
		Part->SetupAttachment(Body);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetSkeletalMesh(Piece);
		Part->RegisterComponent();
		Part->SetLeaderPoseComponent(Body);
	}
	if (Model.bFitFromPose && Model.Idle)
	{
		FitToPose(InArtScale);
	}
	Body->SetRelativeScale3D(FVector(ArtScale));
	DrawScale = ArtScale;
	PlaceBody(false);
	if (Model.Rig.IsSet() && Model.Mesh && RigState.Init(Model.Rig, *Model.Mesh))
	{
		// A war machine with a procedural rig: the skeletal body keeps running the clips, unseen, and a poseable copy
		// of it is drawn with the rig's segments, turret and gun on top (MachineRig.h).
		Posed = NewObject<UPoseableMeshComponent>(this, TEXT("Posed"));
		Posed->SetupAttachment(Root);
		Posed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Posed->SetGenerateOverlapEvents(false);
		Posed->SetCanEverAffectNavigation(false);
		Posed->bReceivesDecals = true;
		Posed->SetSkinnedAssetAndUpdate(Model.Mesh);
		Posed->RegisterComponent();
		Posed->SetRelativeTransform(Body->GetRelativeTransform());
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetVisibility(false);
		Body->SetCastShadow(false);
	}
}

void ASimAnimalActor::FitToPose(float InArtScale)
{
	// Pose the skeleton on the idle clip's first frame and measure how far its bones reach across the ground.
	Body->SetAnimation(Model.Idle);
	Body->SetPosition(0.0f, false);
	Body->TickAnimation(0.0f, false);
	Body->RefreshBoneTransforms();
	FBox Box(ForceInit);
	const TArray<FTransform>& Bones = Body->GetComponentSpaceTransforms();
	if (Model.bRecentre && Bones.Num() >= 8)
	{
		// The body is far from the file's origin but its top bones stay there (the leopard's RL_BoneRoot and pivots):
		// measure only the bones near the skeleton's middle (the median, per axis), within three times their median
		// distance from it, so a few far-off bones don't stretch the box.
		TArray<double> Xs, Ys, Zs;
		for (const FTransform& Bone : Bones)
		{
			Xs.Add(Bone.GetLocation().X);
			Ys.Add(Bone.GetLocation().Y);
			Zs.Add(Bone.GetLocation().Z);
		}
		Xs.Sort();
		Ys.Sort();
		Zs.Sort();
		const FVector Middle(Xs[Xs.Num() / 2], Ys[Ys.Num() / 2], Zs[Zs.Num() / 2]);
		TArray<double> Distances;
		for (const FTransform& Bone : Bones)
		{
			Distances.Add(FVector::Dist(Bone.GetLocation(), Middle));
		}
		Distances.Sort();
		const double Reach = FMath::Max(3.0 * Distances[Distances.Num() / 2], 1.0);
		for (const FTransform& Bone : Bones)
		{
			if (FVector::Dist(Bone.GetLocation(), Middle) <= Reach)
			{
				Box += Bone.GetLocation();
			}
		}
	}
	else
	{
		for (const FTransform& Bone : Bones)
		{
			Box += Bone.GetLocation();
		}
	}
	if (!Box.IsValid)
	{
		return;
	}
	const FVector Size = Box.GetSize();
	const double Span = FMath::Max(Size.X, Size.Y);
	if (Span < 0.01)
	{
		return;
	}
	// Bones stop short of the nose and the tail tip: they span about nine tenths of the body.
	const double Fit = Model.WantedLengthCm * 0.9 / Span * Model.SizeFix;
	ArtScale = static_cast<float>(InArtScale * Fit);
	PoseHalfSize = Size * 0.5;
	if (Model.bRecentre)
	{
		PoseCentre = FVector(Box.GetCenter().X, Box.GetCenter().Y, 0.0);
	}
	// The mesh's bounds are in the file's other unit: grow them to the posed size so the body is not culled.
	const double MeshSpan = FMath::Max(Model.Extent.X, Model.Extent.Y) * 2.0;
	Body->SetBoundsScale(static_cast<float>(FMath::Clamp(MeshSpan > 0.01 ? Span / MeshSpan : 1.0, 1.0, 1000.0)));
	static TSet<FName> Logged;
	if (!Logged.Contains(Model.Mesh->GetFName()))
	{
		Logged.Add(Model.Mesh->GetFName());
		UE_LOG(LogTemp, Display, TEXT("Animal %s fitted on its pose: bones span %.1f x %.1f x %.1f cm, fit %.3f"), *Model.Mesh->GetName(), Size.X, Size.Y, Size.Z, Fit);
	}
}

void ASimAnimalActor::PlaceBody(bool bOnSide)
{
	const FQuat Facing = FRotator(0.0, Model.YawOffset, 0.0).Quaternion();
	bBodyOnSide = bOnSide;
	if (!bOnSide)
	{
		Body->SetRelativeLocationAndRotation(BodyOffset(Facing), Facing);
		return;
	}
	// Rolled onto its side about the actor's forward axis, lifted by half its width so it lies on the ground.
	const FVector Size = !PoseHalfSize.IsNearlyZero() ? PoseHalfSize : Model.Mesh ? Model.Mesh->GetBounds().BoxExtent : FVector(20.0);
	const FVector Side = Facing.RotateVector(FVector(Size.X, Size.Y, 0.0)).GetAbs();
	const FQuat OnSide = FQuat(FVector::ForwardVector, UE_HALF_PI) * Facing;
	Body->SetRelativeLocationAndRotation(FVector(0.0, 0.0, Side.Y * DrawScale) - OnSide.RotateVector(PoseCentre * DrawScale), OnSide);
}

FVector ASimAnimalActor::BodyOffset(const FQuat& Facing) const
{
	return PoseCentre.IsNearlyZero() ? FVector::ZeroVector : -Facing.RotateVector(PoseCentre * DrawScale);
}

float ASimAnimalActor::GetDrawLengthCm() const
{
	// A pose-fitted model's bones span about nine tenths of the body (FitToPose); the rest are measured on the mesh.
	const double Half = !PoseHalfSize.IsNearlyZero() ? FMath::Max(PoseHalfSize.X, PoseHalfSize.Y) / 0.9 : FMath::Max(Model.Extent.X, Model.Extent.Y);
	return static_cast<float>(Half * 2.0 * DrawScale);
}

const UAnimSequence* ASimAnimalActor::GetClip() const
{
	UAnimSingleNodeInstance* Single = Body->GetSingleNodeInstance();
	return Single ? Cast<UAnimSequence>(Single->GetCurrentAsset()) : nullptr;
}

void ASimAnimalActor::SetPose(ESimAnimalPose NewPose, float PlayRate)
{
	UAnimSingleNodeInstance* Single = Body->GetSingleNodeInstance();
	if (!Single)
	{
		return;
	}
	if (!bPoseSet || NewPose != Pose)
	{
		UAnimSequence* Clip = Model.Idle;
		bool bLoop = true;
		switch (NewPose)
		{
			case ESimAnimalPose::Walk: Clip = Model.Walk; break;
			case ESimAnimalPose::Gallop: Clip = Model.Gallop; break;
			case ESimAnimalPose::Eat: Clip = Model.Eat; break;
			case ESimAnimalPose::Dead: Clip = Model.Death; bLoop = false; break;
			case ESimAnimalPose::Attack: Clip = OneShotClip ? OneShotClip.Get() : (Model.Attack ? Model.Attack.Get() : Model.Idle.Get()); bLoop = false; break;
			case ESimAnimalPose::Shoot: Clip = Model.Shoot ? Model.Shoot.Get() : Model.Idle.Get(); bLoop = false; break;
			default: break;
		}
		const bool bWasPlaced = bPoseSet;
		const bool bLieDown = NewPose == ESimAnimalPose::Dead && !Model.bHasDeath;
		if (bLieDown || (bPoseSet && Pose == ESimAnimalPose::Dead))
		{
			PlaceBody(bLieDown);
		}
		bPoseChanged = bPoseSet && Posed != nullptr;
		Pose = NewPose;
		bPoseSet = true;
		Single->SetAnimationAsset(Clip, bLoop);
		Single->SetPlaying(!bLieDown);
		if (NewPose == ESimAnimalPose::Dead && !bWasPlaced && Clip)
		{
			// It was already dead when we first saw it (a load): lie where it fell.
			Single->SetPosition(Clip->GetPlayLength(), false);
		}
		else if (NewPose == ESimAnimalPose::Attack || NewPose == ESimAnimalPose::Shoot)
		{
			Single->SetPosition(0.0f, false);
		}
		else if (!bWasPlaced && Clip)
		{
			// Not every animal of a herd in step.
			Single->SetPosition(FMath::FRand() * Clip->GetPlayLength(), false);
		}
	}
	Single->SetPlayRate(NewPose == ESimAnimalPose::Sleep ? 0.15f : PlayRate);
}

void ASimAnimalActor::UpdateFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before,
	float DeltaTime, int32 Speed)
{
	FVector Location;
	if (!Bridge.GetBlendedLocation(Thing, Location))
	{
		return;
	}
	const bool bTeleported = !bPlaced || FVector::Dist(Location, GetActorLocation()) > AnimalTeleportDistance;
	bPlaced = true;

	const float Alpha = Bridge.GetBlendAlpha();
	const float Vx = Before ? FMath::Lerp(Before->vx, Now.vx, Alpha) : Now.vx;
	const float Vy = Before ? FMath::Lerp(Before->vy, Now.vy, Alpha) : Now.vy;
	const FVector Velocity(Vx * colony::kStepsPerRealSecondAt1x * 100.0f, Vy * colony::kStepsPerRealSecondAt1x * 100.0f, 0.0f);
	const float Moving = Velocity.Size2D();

	if (Moving > AnimalTurnSpeed)
	{
		const float Wanted = Velocity.Rotation().Yaw;
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, AnimalTurnRate * DeltaTime * FMath::Max(Speed, 1));
	}
	else if (bTeleported && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		Yaw = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
	}
	// A war machine standing to fight turns its whole body round to face its target (or the way the sim faces it), at a
	// heavy pace, its legs walking it round (below), instead of only its turret.
	float TurnLeftDeg = 0.0f;
	if (Now.lifeStage < 0 && !Now.dead && !Now.downed && Moving <= AnimalTurnSpeed && !bTeleported)
	{
		float WantYaw = Yaw;
		FVector Target;
		if (Now.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(Now.fightTarget, Target) && FVector::Dist2D(Target, Location) > 50.0)
		{
			WantYaw = (Target - Location).Rotation().Yaw;
		}
		else if (FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
		{
			WantYaw = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		}
		TurnLeftDeg = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, WantYaw));
		Yaw = FMath::FixedTurn(Yaw, WantYaw, MachineTurnInPlaceRate * DeltaTime * FMath::Max(Speed, 1));
	}
	// Swimming: the body floats with its back at the surface (docs/design/water.md, W4).
	SwimLiftCm = WaterDraw::SwimLiftEase(SwimLiftCm, Bridge.GetSim() ? WaterDraw::SwimLiftTargetCm(Now, Bridge.GetSim()->bodyHeightM(Thing)) : 0.0f, DeltaTime, bTeleported);
	Location.Z += SwimLiftCm;
	// A flying machine (defs `flight.height`, the hunter-killer drone): drawn up there while it lives, dropping to the
	// ground over half a second when it dies; while armed it dips into its dive. Its model rests on the ground.
	if (Bridge.GetDefs() && Now.def.valid())
	{
		const float HoverWanted = Now.dead ? 0.0f : static_cast<float>(Bridge.GetDefs()->get(Now.def).number("flight.height", 0.0)) * 100.0f * (Now.suicideArmed ? 0.55f : 1.0f);
		HoverCm = bTeleported ? HoverWanted : FMath::FInterpConstantTo(HoverCm, HoverWanted, DeltaTime * FMath::Max(Speed, 1), Now.dead ? 400.0f : 250.0f);
		Location.Z += HoverCm;
		if (Now.suicideArmed && !bArmedSeen)
		{
			// The arming beeps (the def's `armed` sound), once.
			if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
			{
				const FString Cue = UTF8_TO_TCHAR(colony::soundSlot(Bridge.GetDefs()->get(Now.def), "armed").c_str());
				if (!Cue.IsEmpty())
				{
					Sounds->PlayCue(Cue, Location);
				}
			}
		}
		bArmedSeen = Now.suicideArmed;
	}
	if (InsectState < 0 && Bridge.GetDefs() && Now.def.valid())
	{
		InsectState = Bridge.GetDefs()->get(Now.def).flag("race.chitinid") ? 1 : 0;
	}
	if (InsectState == 1 && !bChitinTinted)
	{
		TintChitin(Bridge, Now);
	}
	// The remnant seraph's magnetic field while the sim says it is up (docs/design/monsters.md "Seraph"): a shimmering
	// bubble round its middle (the Codex field effect; nothing without its art).
	if (Now.magField && Bridge.GetDefs() && Now.def.valid())
	{
		if (UBlastFxSubsystem* FieldFx = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			const float RadiusCm = static_cast<float>(Bridge.GetDefs()->get(Now.def).number("magField.radius", 2.0)) * 100.0f;
			FieldFx->AddFieldBubble(Location + FVector(0.0, 0.0, 70.0), RadiusCm, DeltaTime, FieldDebt);
		}
	}
	// A dead machine is a wreck: blown apart, falling until it lies on the ground, carried off on a back. A dead hive
	// insect the same, its limbs and wings thrown off in ichor.
	if ((Now.lifeStage < 0 || (InsectState == 1 && Now.dead)) && (Now.dead || Now.downed) && UpdateWreck(Bridge, Now, Location, DeltaTime * static_cast<float>(FMath::Max(Speed, 0)), bTeleported))
	{
		return;
	}
	// The rock from blows springs back (Jolt).
	{
		const float Dt = FMath::Min(DeltaTime * FMath::Max(Speed, 1), 0.05f);
		JoltSpeed += (-MachineJoltStiffness * JoltAngle - MachineJoltDamping * JoltSpeed) * Dt;
		JoltAngle += JoltSpeed * Dt;
		if (JoltAngle.SizeSquared() < 1.0e-4 && JoltSpeed.SizeSquared() < 1.0e-3)
		{
			JoltAngle = JoltSpeed = FVector2D::ZeroVector;
		}
	}
	SetActorLocationAndRotation(Location, FRotator(JoltAngle.X, Yaw, JoltAngle.Y));

	// A war machine (no life stage) is drawn full size.
	const int32 Stage = Now.lifeStage < 0 ? 2 : FMath::Clamp(Now.lifeStage, 0, 2);
	DrawScale = ArtScale * AnimalStageScale[Stage];
	Body->SetRelativeScale3D(FVector(DrawScale));
	if (!PoseCentre.IsNearlyZero() && !bBodyOnSide)
	{
		Body->SetRelativeLocation(BodyOffset(FRotator(0.0, Model.YawOffset, 0.0).Quaternion()));
	}

	// Animation runs at the game's speed and stops while paused.
	Body->GlobalAnimRateScale = static_cast<float>(Speed);

	const bool bFired = Before && !Now.dead && Now.shotReadyIn > Before->shotReadyIn;
	if (Posed && RigState.IsReady())
	{
		Posed->SetRelativeTransform(Body->GetRelativeTransform());
		if (!Body->bNoSkeletonUpdate)
		{
			// Last frame's clip pose, then the path, the turret and the gun on top of it.
			// Its last pose, before this frame's clip goes on, is where a new clip fades in from.
			const int32 Bones = Posed->GetNumBones();
			if (bPoseChanged && !bTeleported)
			{
				BlendFrom.SetNum(Bones);
				for (int32 B = 0; B < Bones; ++B)
				{
					BlendFrom[B] = Posed->GetBoneTransformByName(Posed->GetBoneName(B), EBoneSpaces::ComponentSpace);
				}
				BlendLeft = MachinePoseBlendSeconds;
			}
			bPoseChanged = false;
			Posed->CopyPoseFromSkeletalComponent(Body);
			if (BlendLeft > 0.0f && BlendFrom.Num() == Bones)
			{
				BlendLeft = FMath::Max(0.0f, BlendLeft - DeltaTime * static_cast<float>(FMath::Max(Speed, 1)));
				const float A = 1.0f - FMath::InterpEaseInOut(0.0f, 1.0f, 1.0f - BlendLeft / MachinePoseBlendSeconds, 2.0f);
				TArray<FTransform> Wanted;
				Wanted.SetNum(Bones);
				for (int32 B = 0; B < Bones; ++B)
				{
					const FTransform Clip = Posed->GetBoneTransformByName(Posed->GetBoneName(B), EBoneSpaces::ComponentSpace);
					FTransform Mixed;
					Mixed.Blend(Clip, BlendFrom[B], A);
					Wanted[B] = Mixed;
				}
				for (int32 B = 0; B < Bones; ++B)
				{
					Posed->SetBoneTransformByName(Posed->GetBoneName(B), Wanted[B], EBoneSpaces::ComponentSpace);
				}
			}
			FVector AimAt = FVector::ZeroVector;
			const bool bAim = Now.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(Now.fightTarget, AimAt);
			// Aim at the chest of whatever it fights, not its feet.
			AimAt.Z += 100.0;
			RigState.Apply(*Posed, Location, bTeleported, bAim ? &AimAt : nullptr, bFired, !Now.dead && !Now.downed, DeltaTime * static_cast<float>(Speed));
			// Parts lost to damage (sneed 2026-11-30), each in a burst of sparks and smoke as it goes.
			TArray<FVector> Lost;
			TArray<FName> LostBones;
			RigState.ApplyShed(*Posed, Now.wholeHealth, Lost, &LostBones);
			RigState.ApplySever(*Posed, Now.severed, Lost, &LostBones);  // a blade arm or a leg the sim says was shot off
			// The parts themselves come flying off, real pieces of the machine (sneed 2026-12-03: "make parts of the plate
			// etc fall off"), not only sparks where they were.
			if (!bTeleported && !LostBones.IsEmpty() && (Wreck.IsReady() || Wreck.Init(*Posed)))
			{
				for (const FName& Bone : LostBones)
				{
					FVector At;
					const FVector Out = (Posed->GetBoneLocationByName(Bone, EBoneSpaces::WorldSpace) - Posed->Bounds.Origin).GetSafeNormal2D();
					Wreck.BreakOffBone(*GetWorld(), *Posed, Bone, Out * FMath::FRandRange(250.0f, 450.0f) + FVector(0.0, 0.0, FMath::FRandRange(200.0f, 380.0f)), At);
				}
			}
			if (UFightSubsystem* Fight = Lost.IsEmpty() || bTeleported ? nullptr : GetWorld()->GetSubsystem<UFightSubsystem>())
			{
				for (const FVector& At : Lost)
				{
					Fight->SpawnMachineDebris(At);
					Fight->SpawnMachineDamageFx(At, 0.8f);
					if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
					{
						Blast->SpawnSmallBurst(At, 0.35f);  // a small burst where it tore off
					}
				}
			}
		}
	}

	if (Now.lifeStage < 0)
	{
		UpdateMachine(Now, Location, DeltaTime * static_cast<float>(FMath::Max(Speed, 1)), bTeleported);
	}

	// Fight clips (the remnants): a strike as a melee swing winds up, a shot as the gun fires (its cooldown starts
	// again); each plays once over whatever the body was doing, then the usual pose comes back.
	const float GameTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	// A burrower digging in or bursting up (docs/design/monsters.md "Burrowers"): its Burrow or Emerge clip plays through,
	// timed to the sim's phase (a creature that just came up is a new actor, so no earlier view is needed for Emerge).
	if (!Now.dead && !Now.downed && (Now.burrowPhase == 1 || Now.burrowPhase == 3) && (!Before || Before->burrowPhase != Now.burrowPhase))
	{
		if (UAnimSequence* Clip = Now.burrowPhase == 1 ? Model.Burrow.Get() : Model.Emerge.Get())
		{
			OneShotStart = GameTime;
			OneShotLength = Clip->GetPlayLength() / FMath::Max(static_cast<float>(Speed), 1.0f);
			if (bPoseSet && Pose == ESimAnimalPose::Attack)
			{
				Pose = ESimAnimalPose::Idle;
			}
			OneShotClip = Clip;
			SetPose(ESimAnimalPose::Attack, 1.0f);
			OneShotClip = nullptr;
		}
	}
	if (!Now.dead && !Now.downed && Before)
	{
		const bool bStrike = Model.Attack && Now.meleePhase == colony::MeleePhase::Windup && Before->meleePhase != colony::MeleePhase::Windup;
		const bool bShot = Model.Shoot && Model.Rig.bShootClip && bFired;
		// The reaper's pounce: its leap plays as it springs (the sim carries the body), and its strike as it lands.
		const bool bPounce = Model.Charge && Now.pouncing && !Before->pouncing;
		if (bStrike || bShot || bPounce)
		{
			UAnimSequence* Clip = bPounce ? Model.Charge.Get() : (bStrike ? Model.Attack.Get() : Model.Shoot.Get());
			if (bStrike && !bPounce && Model.AttackAlts.Num() > 0)
			{
				// Strikes in turn: right slash, left slash, the double stab (cosmetic; the sim's blow is the same).
				const int32 Pick = StrikeCount++ % (Model.AttackAlts.Num() + 1);
				Clip = Pick == 0 ? Model.Attack.Get() : Model.AttackAlts[Pick - 1].Get();
			}
			OneShotStart = GameTime;
			OneShotLength = Clip->GetPlayLength() / FMath::Max(static_cast<float>(Speed), 1.0f);
			const ESimAnimalPose Wanted = bShot && !bStrike && !bPounce ? ESimAnimalPose::Shoot : ESimAnimalPose::Attack;
			if (bPoseSet && Pose == Wanted)
			{
				Pose = ESimAnimalPose::Idle;  // so SetPose starts the clip again
			}
			OneShotClip = Clip;
			SetPose(Wanted, 1.0f);
			OneShotClip = nullptr;
		}
	}
	if (OneShotStart >= 0.0f && !Now.dead && !Now.downed && GameTime - OneShotStart < OneShotLength)
	{
		return;  // the strike or shot plays out
	}
	OneShotStart = -1.0f;
	if (Now.dead || (Now.lifeStage < 0 && Now.downed))
	{
		SetPose(ESimAnimalPose::Dead, 1.0f);
	}
	else if (Now.asleep)
	{
		SetPose(ESimAnimalPose::Sleep, 1.0f);
	}
	else if (Moving > AnimalGallopSpeed)
	{
		SetPose(ESimAnimalPose::Gallop, FMath::Clamp(Moving / (Model.GallopClipSpeed * DrawScale), 0.5f, 2.0f) * MachineLimpRate(Now, DeltaTime * static_cast<float>(FMath::Max(Speed, 1))));
	}
	else if (Moving > AnimalStandingSpeed)
	{
		SetPose(ESimAnimalPose::Walk, FMath::Clamp(Moving / (Model.WalkClipSpeed * DrawScale), 0.4f, 2.0f) * MachineLimpRate(Now, DeltaTime * static_cast<float>(FMath::Max(Speed, 1))));
	}
	else if (TurnLeftDeg > MachineTurnShuffleDeg)
	{
		SetPose(ESimAnimalPose::Walk, 0.55f);  // a machine turning on the spot steps round
	}
	else if (Before && Now.food > Before->food + 1.0e-5f)
	{
		SetPose(ESimAnimalPose::Eat, 1.0f);
	}
	else
	{
		SetPose(ESimAnimalPose::Idle, 1.0f);
	}
}

void ASimAnimalActor::SetDetail(ESimAnimalDetail InDetail)
{
	if (InDetail == Detail && bPoseSet)
	{
		return;
	}
	Detail = InDetail;
	const bool bFarOut = Detail == ESimAnimalDetail::Hidden;
	SetActorHiddenInGame(bFarOut);
	// A frozen pose costs no animation; hidden ones cost nothing at all.
	Body->bNoSkeletonUpdate = Detail == ESimAnimalDetail::Far || bFarOut;
	Body->PrimaryComponentTick.TickInterval = Detail == ESimAnimalDetail::Mid ? AnimalMidTickInterval : 0.0f;
}

bool ASimAnimalActor::GetMuzzleLocation(FVector& Out) const
{
	return Posed && RigState.IsReady() && RigState.GetMuzzle(*Posed, Out);
}

float ASimAnimalActor::MachineLimpRate(const colony::ThingView& Now, float DeltaTime)
{
	// A badly hurt machine's walk stutters: its stride catches and lurches on, worse the closer it is to breaking down.
	if (Now.lifeStage >= 0 || Now.wholeHealth >= MachineLimpBelow)
	{
		return 1.0f;
	}
	LimpClock += DeltaTime;
	const float Hurt = 1.0f - FMath::Clamp(Now.wholeHealth / MachineLimpBelow, 0.0f, 1.0f);
	const float Catch = FMath::Max(0.0f, FMath::Sin(LimpClock * 5.5f));
	return FMath::Clamp(1.0f - 0.55f * Hurt * Catch * Catch, 0.35f, 1.0f);
}

void ASimAnimalActor::Jolt(const FVector& Direction, float Strength)
{
	// Pitch back when struck from the front, roll away from a blow on the side (the actor's own axes).
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Direction.GetSafeNormal2D());
	const float Deg = MachineJoltDegPerStrength * FMath::Clamp(Strength, 0.0f, 2.0f);
	JoltSpeed += FVector2D(static_cast<float>(Local.X), static_cast<float>(-Local.Y)) * Deg * 9.0f;
}

void ASimAnimalActor::UpdateMachine(const colony::ThingView& Now, const FVector& /*Location*/, float DeltaTime, bool bTeleported)
{
	UFightSubsystem* Fight = GetWorld() ? GetWorld()->GetSubsystem<UFightSubsystem>() : nullptr;
	if (!Fight)
	{
		return;
	}
	const FBoxSphereBounds Bounds = Posed ? Posed->Bounds : Body->Bounds;
	const float SizeScale = FMath::Clamp(static_cast<float>(Bounds.SphereRadius) / 120.0f, 0.5f, 3.0f);
	const auto SomewhereOn = [&]() {
		const FVector Half = Bounds.BoxExtent * 0.6;
		return Bounds.Origin + FVector(FMath::FRandRange(-Half.X, Half.X), FMath::FRandRange(-Half.Y, Half.Y), FMath::FRandRange(0.0, Half.Z));
	};
	// Dead: it breaks down once, in a shower of sparks, arcs, smoke and plates (not on a load: it was already wreckage),
	// then smokes a while.
	if (Now.dead || Now.downed)
	{
		if (!bBrokenDown)
		{
			bBrokenDown = true;
			if (!bTeleported && bPoseSet)
			{
				Fight->SpawnMachineBreakdown(Bounds.Origin, SizeScale);
				++Breakdowns;
			}
		}
		return;
	}
	bBrokenDown = false;
	if (Now.wholeHealth >= MachineHurtFxBelow)
	{
		DamageFxIn = 0.0f;
		return;
	}
	DamageFxIn -= DeltaTime;
	if (DamageFxIn <= 0.0f)
	{
		const float Severity = 1.0f - FMath::Clamp(Now.wholeHealth / MachineHurtFxBelow, 0.0f, 1.0f);
		Fight->SpawnMachineDamageFx(SomewhereOn(), Severity);
		DamageFxIn = FMath::Lerp(1.4f, 0.25f, Severity) * FMath::FRandRange(0.6f, 1.4f);
	}
}

FString ASimAnimalActor::GetWreckDebug() const
{
	FString Out = FString::Printf(TEXT("actor (%.0f %.0f %.0f) core %d carried %d"), GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
		Wreck.HasCore() ? 1 : 0, bWreckCarried ? 1 : 0);
	if (Posed)
	{
		const FVector P = Posed->GetComponentLocation();
		Out += FString::Printf(TEXT(", posed (%.0f %.0f %.0f) bounds r %.0f at (%.0f %.0f %.0f)"), P.X, P.Y, P.Z, Posed->Bounds.SphereRadius,
			Posed->Bounds.Origin.X, Posed->Bounds.Origin.Y, Posed->Bounds.Origin.Z);
		for (const TCHAR* Name : {TEXT("Root"), TEXT("Body"), TEXT("Seg01"), TEXT("TurretYaw"), TEXT("Seg02")})
		{
			if (Posed->GetBoneIndex(Name) != INDEX_NONE)
			{
				const FTransform T = Posed->GetBoneTransformByName(Name, EBoneSpaces::WorldSpace);
				Out += FString::Printf(TEXT(", %s (%.0f %.0f %.0f) x%.3f"), Name, T.GetLocation().X, T.GetLocation().Y, T.GetLocation().Z, T.GetScale3D().X);
			}
			else
			{
				Out += FString::Printf(TEXT(", %s missing"), Name);
			}
		}
	}
	return Out;
}

bool ASimAnimalActor::UpdateWreck(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Location, float GameDelta, bool bTeleported)
{
	UWorld* World = GetWorld();
	if (!World || !Model.Mesh)
	{
		return false;
	}
	if (!bWrecked)
	{
		bWrecked = true;
		bBrokenDown = true;
		const bool bSeenDying = !bTeleported && bPoseSet;
		if (!Posed)
		{
			// A machine without a procedural rig: a poseable copy of its body as it stands now becomes the wreck.
			Posed = NewObject<UPoseableMeshComponent>(this, TEXT("Wreck"));
			Posed->SetupAttachment(Root);
			Posed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Posed->SetGenerateOverlapEvents(false);
			Posed->SetCanEverAffectNavigation(false);
			Posed->bReceivesDecals = true;
			Posed->SetSkinnedAssetAndUpdate(Model.Mesh);
			Posed->RegisterComponent();
			Posed->SetRelativeTransform(Body->GetRelativeTransform());
			Posed->CopyPoseFromSkeletalComponent(Body);
			// Its materials as drawn (an insect's hive tint).
			for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
			{
				Posed->SetMaterial(Slot, Body->GetMaterial(Slot));
			}
		}
		// The pose freezes where death caught it; the hidden body stops animating.
		Body->SetVisibility(false);
		Body->SetCastShadow(false);
		Body->bPauseAnims = true;
		Body->bNoSkeletonUpdate = true;
		WreckBase = GetActorQuat();
		if (Wreck.Init(*Posed))
		{
			Wreck.SetCore(*Posed, Model.Rig.CoreKeep, Model.Rig.CoreDrop);
		}
		// It topples one way or the other; a tall machine goes right over, a low one slumps.
		const FBox Box = Posed->Bounds.GetBox();
		const FVector Size = Box.GetSize();
		const bool bTall = Size.Z > 1.15 * FMath::Max(Size.X, Size.Y);
		const FVector Way = FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f).Vector();
		WreckAxis = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
		WreckTarget = bTall ? FMath::FRandRange(70.0f, 88.0f) : FMath::FRandRange(8.0f, 22.0f);
		WreckAngle = bSeenDying ? 2.0f : WreckTarget;
		WreckSpin = 0.0f;
		WreckDrop = 0.0f;
		WreckFall = 0.0f;
		const bool bInsect = InsectState == 1;
		if (bSeenDying && Wreck.IsReady())
		{
			// Blown apart: about half its limbs (at least one) thrown off, each in sparks and a small burst. An insect's
			// come off in spurts of its own yellow ichor, no sparks (sneed 2026-12-04).
			UFightSubsystem* Fight = bInsect ? nullptr : World->GetSubsystem<UFightSubsystem>();
			UBloodSubsystem* Ichor = bInsect ? World->GetSubsystem<UBloodSubsystem>() : nullptr;
			const float SizeScale = FMath::Clamp(static_cast<float>(Posed->Bounds.SphereRadius) / 120.0f, 0.5f, 3.0f);
			if (Fight)
			{
				Fight->SpawnMachineBreakdown(Posed->Bounds.Origin, SizeScale);
				++Breakdowns;
			}
			TArray<int32> Order;
			for (int32 L = 0; L < Wreck.GetLimbCount(); ++L)
			{
				Order.Add(L);
			}
			for (int32 I = Order.Num() - 1; I > 0; --I)
			{
				Order.Swap(I, FMath::RandRange(0, I));
			}
			const int32 Throw = Order.IsEmpty() ? 0 : FMath::Clamp(FMath::RoundToInt32(Order.Num() * FMath::FRandRange(0.4f, 0.65f)), 1, Order.Num());
			const FVector Middle = Posed->Bounds.Origin;
			for (int32 I = 0; I < Throw; ++I)
			{
				const int32 L = Order[I];
				// Big parts fly less far than small ones.
				const float Speed = FMath::Lerp(650.0f, 300.0f, FMath::Clamp(Wreck.GetLimbShare(L) / 0.3f, 0.0f, 1.0f)) * FMath::FRandRange(0.7f, 1.3f);
				FVector At;
				const FVector Guess = Middle + FMath::VRand() * 30.0f;
				FVector Out = (Guess - Middle).GetSafeNormal2D();
				FVector Velocity = Out * Speed + FVector(0.0, 0.0, FMath::FRandRange(250.0f, 520.0f));
				if (Wreck.BreakOff(*World, *Posed, L, Velocity, At))
				{
					++LimbsThrown;
					if (Fight)
					{
						Fight->SpawnMachineDebris(At);
						Fight->SpawnMachineDamageFx(At, 1.0f);
					}
					if (Ichor && Ichor->IsReady())
					{
						FBloodHit Spurt;
						Spurt.At = At;
						Spurt.Direction = -Velocity;
						Spurt.Kind = EBloodWound::Cut;
						Spurt.Damage = 18.0f;
						Spurt.Victim = Thing;
						Ichor->AddHit(Spurt);
					}
					else if (UBlastFxSubsystem* Blast = bInsect ? nullptr : World->GetSubsystem<UBlastFxSubsystem>())
					{
						Blast->SpawnSmallBurst(At, 0.5f + 1.2f * Wreck.GetLimbShare(L));
					}
				}
			}
		}
	}

	// Carried off on someone's back (the sim's X carry): the chassis rides there; the last limbs fall off as it is lifted.
	const colony::ThingView* CarrierView = Now.carriedBy != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Now.carriedBy) : nullptr;
	FVector CarrierAt;
	if (CarrierView && Bridge.GetBlendedLocation(Now.carriedBy, CarrierAt))
	{
		if (!bWreckCarried)
		{
			bWreckCarried = true;
			WreckCarryFrom = GetActorTransform();
			if (Wreck.HasCore())
			{
				// Only the hauled part goes up (a centroid's head and turret dome); the rest stays where it lay.
				LimbsThrown += Wreck.BreakAllButCore(*World, *Posed, FVector(0.0, 0.0, 40.0));
			}
			else
			{
				for (int32 L = 0; L < Wreck.GetLimbCount(); ++L)
				{
					FVector At;
					if (!Wreck.IsGone(L) && Wreck.BreakOff(*World, *Posed, L, FVector(FMath::FRandRange(-80.0f, 80.0f), FMath::FRandRange(-80.0f, 80.0f), 60.0f), At))
					{
						++LimbsThrown;
					}
				}
			}
			WreckCoreBox = Wreck.RestBox(*Posed, GetActorTransform());
			WreckCoreLocal = WreckCoreBox.IsValid ? WreckCoreBox.GetCenter() : GetActorTransform().InverseTransformPosition(Wreck.RestCentre(*Posed));
		}
		const FVector Facing = FVector(CarrierView->facingX, CarrierView->facingY, 0.0f).GetSafeNormal(UE_SMALL_NUMBER, GetActorForwardVector().GetSafeNormal2D());
		// On its back across the carrier's shoulders: tipped back along the spine, its middle behind the shoulder blades.
		const FQuat OnBack = FQuat(FVector::CrossProduct(FVector::UpVector, Facing).GetSafeNormal(), FMath::DegreesToRadians(-75.0f)) * Facing.ToOrientationQuat();
		// Its front face sits just behind the carrier's back (sneed 2026-12-04: "the thing is inside my chest"): the most
		// forward point of what is carried, turned as it rides, stays WreckBackGapCm behind the carrier's middle.
		double Front = 32.0;
		if (WreckCoreBox.IsValid)
		{
			Front = -TNumericLimits<double>::Max();
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector P((Corner & 1) ? WreckCoreBox.Max.X : WreckCoreBox.Min.X, (Corner & 2) ? WreckCoreBox.Max.Y : WreckCoreBox.Min.Y,
					(Corner & 4) ? WreckCoreBox.Max.Z : WreckCoreBox.Min.Z);
				Front = FMath::Max(Front, FVector::DotProduct(OnBack.RotateVector(P - WreckCoreLocal), Facing));
			}
			Front += WreckBackGapCm;
		}
		const FVector BackPoint = CarrierAt + FVector::UpVector * 120.0 - Facing * Front;
		const FVector OnBackAt = BackPoint - OnBack.RotateVector(WreckCoreLocal);
		float Share = 1.0f;
		if (CarrierView->carryPhase == 1)
		{
			Share = FMath::Clamp(CarrierView->carryShare, 0.0f, 1.0f);
		}
		else if (CarrierView->carryPhase == 3)
		{
			Share = 1.0f - 0.6f * FMath::Clamp(CarrierView->carryShare, 0.0f, 1.0f);
		}
		const float E = FMath::InterpEaseInOut(0.0f, 1.0f, Share, 2.0f);
		const FVector Lift = FMath::Lerp(WreckCarryFrom.GetLocation(), OnBackAt, E) + FVector::UpVector * (FMath::Sin(E * PI) * 25.0);
		SetActorLocationAndRotation(Lift, FQuat::Slerp(WreckCarryFrom.GetRotation(), OnBack, E));
		return true;
	}
	if (bWreckCarried)
	{
		// Set down: it falls from where it was on the back, as it is.
		bWreckCarried = false;
		WreckBase = GetActorQuat();
		WreckAngle = WreckTarget = WreckSpin = 0.0f;
		WreckDrop = static_cast<float>(GetActorLocation().Z - Location.Z);
		WreckFall = 0.0f;
	}

	// Toppling: gravity's pull on a tipping body grows as it leans; it knocks back a little where it hits.
	const float Dt = FMath::Min(GameDelta, 0.05f);
	if (WreckAngle < WreckTarget || FMath::Abs(WreckSpin) > 0.01f)
	{
		WreckSpin += 520.0f * FMath::Sin(FMath::DegreesToRadians(WreckAngle) + 0.25f) * Dt;
		WreckAngle += WreckSpin * Dt;
		if (WreckAngle >= WreckTarget)
		{
			WreckAngle = WreckTarget;
			WreckSpin = WreckSpin > 40.0f ? -WreckSpin * 0.2f : 0.0f;
		}
		WreckAngle = FMath::Max(WreckAngle, 0.0f);
	}
	const FQuat Turned = FQuat(WreckAxis, FMath::DegreesToRadians(WreckAngle)) * WreckBase;
	SetActorLocationAndRotation(Location + FVector::UpVector * WreckDrop, Turned);
	// Then down until what is left touches the ground: never through it, never hanging over it.
	const double Low = Wreck.LowestZ(*Posed);
	const double Under = Location.Z - Low;
	if (Under > 0.0)
	{
		WreckDrop += static_cast<float>(Under);
		WreckFall = 0.0f;
	}
	else
	{
		WreckFall += 980.0f * Dt;
		WreckDrop -= FMath::Min(WreckFall * Dt, static_cast<float>(-Under));
	}
	SetActorLocation(Location + FVector::UpVector * WreckDrop);
	return true;
}


void ASimAnimalActor::TintChitin(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	// Each hive's insects wear its colour (sneed 2026-12-04: "different hives and colours"): the Hive def's
	// hive.chitinColours, one picked by where the nearest hive stands (an insect far from any hive takes the first). Set
	// on the glTF material's BaseColorFactor of the model's <Name>_Chitin slots, which multiplies their grey chitin
	// texture. Cosmetic: the sim doesn't know colours.
	bChitinTinted = true;
	const colony::DefDatabase* Defs = Bridge.GetDefs().get();
	if (!Defs || !Body)
	{
		return;
	}
	const colony::DefId HiveId = Defs->idOf("Things", "Hive");
	if (!HiveId.valid())
	{
		return;
	}
	const colony::Def& Hive = Defs->get(HiveId);
	const size_t Colours = Hive.count("hive.chitinColours");
	if (Colours == 0)
	{
		return;
	}
	float Best = 60.0f * 60.0f;
	uint32 Pick = 0;
	for (const colony::ThingView& T : Bridge.GetCurrentSnapshot().things)
	{
		if (T.def == HiveId)
		{
			const float D = FMath::Square(T.x - Now.x) + FMath::Square(T.y - Now.y);
			if (D < Best)
			{
				Best = D;
				// Hives a few metres apart (one brood mound) share a colour: by a 40 m square.
				Pick = HashCombine(GetTypeHash(FMath::FloorToInt32(T.x / 40.0f)), GetTypeHash(FMath::FloorToInt32(T.y / 40.0f)));
			}
		}
	}
	const size_t Index = static_cast<size_t>(Pick % static_cast<uint32>(Colours));
	const std::string Path = "hive.chitinColours." + std::to_string(Index);
	ChitinColour = FLinearColor(static_cast<float>(Hive.numberAt(Path.c_str(), 0, 0.5)), static_cast<float>(Hive.numberAt(Path.c_str(), 1, 0.5)),
		static_cast<float>(Hive.numberAt(Path.c_str(), 2, 0.5)), 1.0f);
	const TArray<FName> Slots = Body->GetMaterialSlotNames();
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		if (!Slots[I].ToString().Contains(TEXT("_Chitin")))
		{
			continue;
		}
		if (UMaterialInstanceDynamic* Tint = Body->CreateDynamicMaterialInstance(Body->GetMaterialIndex(Slots[I])))
		{
			Tint->SetVectorParameterValue(TEXT("BaseColorFactor"), ChitinColour);
		}
	}
}
