#include "AnimalActor.h"
#include "ColonySim/Flight.h"
#include "ColonySim/AnimalLook.h"
#include "ColonySim/Animals.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/ClimbOut.h"
#include "ColonySim/Sound.h"
#include "ColonySim/StrikeDrive.h"
#include "RootsSubsystem.h"
#include "SoundSubsystem.h"
#include "WaterDraw.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"

#include "AnimalSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "PhysicsClock.h"
#include "RideDraw.h"
#include "BloodSubsystem.h"
#include "BlastFxSubsystem.h"
#include "FieldBubbleShared.h"
#include "FieldBubbleSubsystem.h"
#include "FightSubsystem.h"
#include "FrostSubsystem.h"
#include "LooseSubsystem.h"
#include "GoreGibActor.h"
#include "GoreCutShapes.h"
#include "GoreStump.h"
#include "BodyShards.h"
#include "HardBreak.h"
#include "ProceduralMeshComponent.h"
#include "SimSubsystem.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Snapshot.h"

namespace
{
	// How fast an animal turns to face where it walks, degrees per second at 1x.
	constexpr float AnimalTurnRate = 360.0f;
	// How fast a standing one turns to look at something.
	constexpr float AnimalLookRate = 140.0f;
	// Slower than this (cm/s) an animal keeps facing the way it faced.
	constexpr float AnimalTurnSpeed = 15.0f;
	// Farther than this in one frame is a jump (spawn, load), not a walk.
	constexpr float AnimalTeleportDistance = 300.0f;
	constexpr float AnimalSlowestRun = 0.45f;  // of its run clip's own speed: below it an animal still walks
	// A heavy animal that turns faster than this on the spot (degrees a second) moves its feet.
	constexpr float AnimalHeavyShuffleRate = 6.0f;
	// Moving slower than this (cm/s) counts as standing.
	constexpr float AnimalStandingSpeed = 8.0f;
	// Mid-distance animals update their pose this often (seconds).
	constexpr float AnimalMidTickInterval = 0.125f;
	/** War machines (sneed 2026-12-03, "improve mech combat ... work on their movements"): */
	constexpr float MachinePoseBlendSeconds = 0.3f;     // walk, stand, run and fight clips cross-fade this long
	constexpr float MachineTurnInPlaceRate = 110.0f;    // degrees a second a standing machine turns to face its fight
	constexpr float MachineTurnShuffleDeg = 6.0f;       // turning more than this still: its legs walk it round
	constexpr float MachineHurtFxBelow = 0.45f;         // whole health under which it spits sparks and smoke
	constexpr float MachineHurtLeakFrom = 0.35f;        // hurt this badly (share of the way down) it leaks too
	constexpr float MachineHurtFireFrom = 0.65f;        // and this badly it burns (as the Fx_Leak_n / Fx_Fire_n points)
	constexpr int32 kMechCannonSteps = 225;            // the furnace's cannon winds up for 7.5 s (Mechanoids.json moves)
	constexpr float MechLoopHearCm = 6000.0f;           // its loops are held this near the ears (cue range 40 m)
	constexpr float MachineLimpBelow = 0.3f;            // whole health under which its walk stutters
	constexpr float MachineJoltDegPerStrength = 7.0f;   // the rock a blow gives (Jolt), degrees per unit
	constexpr float MachineJoltStiffness = 90.0f;       // the rock's spring back (1/s^2) and damping (1/s)
	constexpr float MachineJoltDamping = 11.0f;
	constexpr float AnimalStruckHalfCm = 25.0f;        // half as deep as a person: how near a striking body may drive
	/** A grab (docs/design/thrown-bodies.md "The grab"), all ours: */
	constexpr float GrabClipJumpSeconds = 0.25f;        // its clip this far off the sim's step is set there, not hurried there
	constexpr float GrabEaseSeconds = 0.45f;            // out of a grab, however it ended, into what it does next
	constexpr float GrabGapeDeg = 30.0f;                // its jaws part this far to let someone drop
	constexpr int32 GrabFitFromStep = 20;               // its jaws are at the body from here: they fit themselves to it
	constexpr float GrabReachCm = 140.0f;               // hinge to bite, a grown T-rex 12 m long
	// A wreck's ragdoll (StartWreckRagdoll): the unseen slab it falls on (a 1 m engine cube scaled), as wide as this
	// many times the machine, this thick (m), lifted this far (cm) over the ground so its plates rest on it, not in it.
	constexpr float WreckFloorWidths = 3.0f;
	// 3 m (was 0.5): a limb thrown down hard at a slow frame went through the thin slab and the wreck lay 3 m under
	// the ground (Scyther, line test 12-21); the top stays where it was (laid at the ground less half this).
	constexpr float WreckFloorThickness = 3.0f;
	constexpr float WreckFloorLift = 2.0f;
	constexpr double WreckFloorFollow = 80.0;          // the slab is laid again when the body moved this far (cm)
	constexpr float WreckRestSpeed = 6.0f;             // cm/s: every part slower than this ...
	constexpr float WreckRestSeconds = 0.6f;           // ... for this long (and the fall at least WreckRestAfter) sleeps
	constexpr float WreckRestAfter = 1.5f;
	constexpr float WreckRestAtLatest = 10.0f;
	// A dead machine falls over (StartWreckRagdoll, CollapseWreck): its upper parts tip this fast (cm/s at the top, its
	// feet kick back a quarter of that), whatever it weighs: gravity topples a heavy machine as fast as a light one.
	constexpr float WreckTipTopMin = 90.0f;
	constexpr float WreckTipTopMax = 150.0f;
	constexpr float WreckTipFeetShare = 0.25f;
	// Still standing: taller than this (cm), its top still over this share of its standing height, and not lying long.
	constexpr float WreckTallOver = 150.0f;
	constexpr float WreckStandingShare = 0.7f;
	constexpr float WreckFallenTiltDeg = 45.0f;        // ... or its chassis turned at least this far from upright: fallen
	constexpr float WreckFallenDrop = 0.35f;           // ... or its chassis sank this share of its height (a quad on its belly)
	constexpr float WreckChassisDownCm = 12.0f;        // ... or its chassis itself lies on the ground (cm over the slab)
	constexpr int32 WreckTearLegsStep = 3;             // from this collapse step the legs that still prop it up tear off
	constexpr float WreckPropCm = 45.0f;               // a part this low (its middle, cm) carries weight
	constexpr float WreckSplayFeet = 110.0f;           // cm/s: a collapse pushes its feet out from under it, more each step
	// A wreck still standing this long after it died (s) is helped down again: its legs give way (joints let go up to
	// these limits, degrees) and it is tipped harder. After the last step it may sleep however it lies.
	constexpr float WreckCollapseAt[] = {1.8f, 3.2f, 4.6f, 6.0f};
	constexpr float WreckLimpSwingDeg = 75.0f;
	constexpr float WreckLimpTwistDeg = 45.0f;
	constexpr float WreckLegShare = 0.6f;              // bodies whose middle is under this share of its height are legs
	constexpr float CarcassPartMaxSpeed = 900.0f;      // no part of a falling carcass goes faster than this (cm/s)
	constexpr float CarcassFreezeAtLatest = 6.0f;      // a carcass still moving after this (s) is frozen as it lies
	constexpr double TackSwitchCm[] = {900.0, 3500.0};  // a saddle in full, then with fewer triangles, then with very few
	constexpr double TackReinsCm = 5000.0;             // reins are thinner than a pixel beyond this
	constexpr float WreckShotPushPerStrength = 90.0f;  // cm/s a shot or blow gives a lying wreck, per unit of Jolt
	// A living animal moving faster than this (cm/s) drops what it was doing on the spot (AnimalPoseYields).
	constexpr float AnimalYieldSpeed = 100.0f;

	/** Down on the ground, or on its way there. */
	bool AnimalPoseLies(ESimAnimalPose At)
	{
		return At == ESimAnimalPose::Sleep || At == ESimAnimalPose::Rest || At == ESimAnimalPose::LieDown;
	}

	/** Moments played once on the spot. */
	bool AnimalPoseYields(ESimAnimalPose At)
	{
		return At == ESimAnimalPose::Hit || At == ESimAnimalPose::Roar || At == ESimAnimalPose::Look || At == ESimAnimalPose::LieDown || At == ESimAnimalPose::WakeUp;
	}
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
	RoleOfClip.Reset();
	if (!Model.Sounds.IsEmpty())
	{
		const auto Add = [this](const UAnimSequence* Clip, const TCHAR* ClipRole) { if (Clip && !RoleOfClip.Contains(Clip)) { RoleOfClip.Add(Clip, FName(ClipRole)); } };
		Add(Model.Idle, TEXT("Idle"));
		Add(Model.Walk, TEXT("Walk"));
		Add(Model.Gallop, TEXT("Gallop"));
		Add(Model.Death, TEXT("Death"));
		Add(Model.Attack, TEXT("Attack"));
		Add(Model.Shoot, TEXT("Shoot"));
		Add(Model.Charge, TEXT("Charge"));
		Add(Model.Hit, TEXT("Hit"));
		for (int32 I = 0; I < Model.AttackAlts.Num(); ++I)
		{
			Add(Model.AttackAlts[I], *Model.AttackAltRoles[I]);
		}
		for (const TPair<FName, TObjectPtr<UAnimSequence>>& Pair : Model.Extra)
		{
			if (Pair.Value && !RoleOfClip.Contains(Pair.Value.Get()))
			{
				RoleOfClip.Add(Pair.Value.Get(), Pair.Key);
			}
		}
	}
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
	bMeshInOtherUnits = MeshSpan > 0.01 && Span > 3.0 * MeshSpan;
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
	const FName PoseRole = NewPose == ESimAnimalPose::Attack || NewPose == ESimAnimalPose::Shoot || NewPose == ESimAnimalPose::Hit || NewPose == ESimAnimalPose::Dead ? NAME_None : BodyRole;
	if (!bPoseSet || NewPose != Pose || PoseRole != ShownRole)
	{
		ShownRole = PoseRole;
		UAnimSequence* Clip = Model.Idle;
		bool bLoop = true;
		switch (NewPose)
		{
			case ESimAnimalPose::Walk: Clip = Model.Walk; break;
			case ESimAnimalPose::Gallop: Clip = Model.Gallop; break;
			case ESimAnimalPose::Eat: Clip = Model.Eat; break;
			case ESimAnimalPose::Dead: Clip = Model.Death; bLoop = false; break;
			case ESimAnimalPose::Attack: Clip = OneShotClip ? OneShotClip.Get() : (Model.Attack ? Model.Attack.Get() : Model.Idle.Get()); bLoop = false; break;
			case ESimAnimalPose::Shoot: Clip = OneShotClip ? OneShotClip.Get() : (Model.Shoot ? Model.Shoot.Get() : Model.Idle.Get()); bLoop = false; break;
			case ESimAnimalPose::Hit: Clip = OneShotClip ? OneShotClip.Get() : (Model.Hit ? Model.Hit.Get() : Model.Idle.Get()); bLoop = false; break;
			case ESimAnimalPose::Stunned: Clip = ExtraClip(TEXT("Stunned")) ? ExtraClip(TEXT("Stunned")) : Model.Idle.Get(); break;
			case ESimAnimalPose::Trot: Clip = ExtraClip(TEXT("Trot")) ? ExtraClip(TEXT("Trot")) : Model.Walk.Get(); break;
			case ESimAnimalPose::Rest: Clip = ExtraClip(TEXT("Rest")) ? ExtraClip(TEXT("Rest")) : Model.Idle.Get(); break;
			case ESimAnimalPose::Sit: Clip = ExtraClip(TEXT("Sit")) ? ExtraClip(TEXT("Sit")) : Model.Idle.Get(); break;
			case ESimAnimalPose::Petted: Clip = ExtraClip(TEXT("Petted")) ? ExtraClip(TEXT("Petted")) : Model.Idle.Get(); break;
			case ESimAnimalPose::Sleep: Clip = ExtraClip(TEXT("Sleep")) ? ExtraClip(TEXT("Sleep")) : ExtraClip(TEXT("Rest")) ? ExtraClip(TEXT("Rest")) : Model.Idle.Get(); break;
			case ESimAnimalPose::LieDown:
			case ESimAnimalPose::WakeUp:
			case ESimAnimalPose::Roar:
			case ESimAnimalPose::Look: Clip = OneShotClip ? OneShotClip.Get() : Model.Idle.Get(); bLoop = false; break;
			case ESimAnimalPose::Drink: Clip = ExtraClip(TEXT("Drink")) ? ExtraClip(TEXT("Drink")) : Model.Eat.Get(); break;
			case ESimAnimalPose::Alert: Clip = ExtraClip(TEXT("Idle_Alert")) ? ExtraClip(TEXT("Idle_Alert")) : Model.Idle.Get(); break;
			default: break;
		}
		if (!PoseRole.IsNone())
		{
			if (UAnimSequence* Instead = ExtraClip(*PoseRole.ToString()))
			{
				Clip = Instead;  // a worker machine at its job, or loaded
			}
		}
		const bool bWasPlaced = bPoseSet;
		const bool bWasLying = bPoseSet && Model.Extra.Contains(TEXT("LieDown")) && AnimalPoseLies(Pose);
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
		if (NewPose == ESimAnimalPose::Dead && (!bWasPlaced || bWasLying) && Clip)
		{
			// It was already dead when we first saw it (a load), or it died lying down: it lies there, it doesn't get up to fall.
			Single->SetPosition(Clip->GetPlayLength(), false);
		}
		else if (NewPose == ESimAnimalPose::Attack || NewPose == ESimAnimalPose::Shoot || AnimalPoseYields(NewPose))
		{
			Single->SetPosition(0.0f, false);
		}
		else if (!bWasPlaced && Clip)
		{
			// Not every animal of a herd in step.
			Single->SetPosition(FMath::FRand() * Clip->GetPlayLength(), false);
		}
	}
	// A real sleeping clip breathes at its own pace; a borrowed one is slowed down until it looks like sleep.
	Single->SetPlayRate(NewPose == ESimAnimalPose::Sleep && !ExtraClip(TEXT("Sleep")) ? 0.15f : PlayRate);
}

void ASimAnimalActor::UpdateFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before,
	float DeltaTime, int32 Speed)
{
	if (Now.rising.falls && Now.rising.share >= 0.0f && (Now.dead || Now.downed))
	{
		// Killed before it had got out of a rift: it slides back in as it hung there, and lies nowhere.
		colony::ThingView Falls = Now;
		Falls.dead = false;
		Falls.downed = false;
		DrawFromSim(Bridge, Falls, Before, DeltaTime, Speed);
	}
	else
	{
		DrawFromSim(Bridge, Now, Before, DeltaTime, Speed);
	}
	DrawnHitStep = Bridge.GetCurrentSnapshot().steps + Now.meleeStepsLeft;  // the same all through one wind-up
	if (DrawnView.IsValid())
	{
		*DrawnView = Now;
	}
	else
	{
		DrawnView = MakeShared<colony::ThingView>(Now);
	}
}

bool ASimAnimalActor::PlaceRising(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, FVector& Location)
{
	const bool bNow = Now.rising.share >= 0.0f;
	const bool bWas = Before && Before->rising.share >= 0.0f;
	if (!bNow && !bWas)
	{
		return false;
	}
	const colony::ThingView::Rising& Rising = bNow ? Now.rising : Before->rising;
	Climb.Share = FMath::Clamp(FMath::Lerp(bWas ? Before->rising.share : Rising.share, bNow ? Now.rising.share : 1.0f, Bridge.GetBlendAlpha()), 0.0f, 1.0f);
	const FVector Way(Rising.dx, Rising.dy, 0.0);
	const FVector Stand = Bridge.SimToWorld(Rising.x, Rising.y, Now.level);
	Climb.Hole = Bridge.SimToWorld(Rising.x - Rising.dx * Rising.away, Rising.y - Rising.dy * Rising.away, Now.level);
	Climb.RadiusCm = Rising.hole * 100.0f;
	Climb.WayCm = Rising.way * 100.0f;
	// How high its middle is and how deep it must hang to be out of sight, off the model's own box (tools/monsters/climb.py has the same).
	const FBox Box = Model.Mesh->GetImportedBounds().GetBox().TransformBy(Body->GetRelativeTransform());
	const float Middle = FMath::Max(10.0f, static_cast<float>(Box.Min.Z + Box.Max.Z) * 0.5f);
	const float Half = static_cast<float>(Box.Max.X - Box.Min.X) * 0.5f;
	Climb.MiddleCm = Middle;
	Climb.DepthCm = Middle + 0.87f * FMath::Min(Half, 1.4f * Middle) + 0.5f * FMath::Max(0.0f, static_cast<float>(Box.Max.Z) - Middle) + 25.0f;
	// The body as a whole: what has legs that are placed one by one gets this from LegGait::climb instead.
	const colony::climb::Body Hangs = colony::climb::bodyAt(Climb.Share, Rising.floats);
	Yaw = static_cast<float>(Way.Rotation().Yaw) + (Rising.floats ? colony::climb::turnAt(Climb.Share) : 0.0f);
	RisingLean = FRotator(Hangs.pitchDeg, Yaw, Hangs.rollDeg);
	const FVector Turns(0.0, 0.0, static_cast<double>(Middle));
	RisingFoot = FTransform(FRotator(0.0, Yaw, 0.0), Stand);
	Location = Stand + Way * static_cast<double>(Hangs.ahead * Climb.WayCm) + FVector(0.0, 0.0, static_cast<double>(Hangs.rise * Climb.DepthCm))
		+ Turns - RisingLean.RotateVector(Turns);
	return true;
}

void ASimAnimalActor::DrawFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before,
	float DeltaTime, int32 Speed)
{
	FVector Location;
	if (!Bridge.GetBlendedLocation(Thing, Location))
	{
		return;
	}
	// On its way out of a rift (docs/design/void-rift.md): where it is, and how it leans, is one rule for every body.
	const bool bRising = Model.Mesh && Body && PlaceRising(Bridge, Now, Before, Location);
	// Shut in ice (docs/design/abilities.md "Cone of cold"): stiff as they were caught, slid along by the wind if it is strong
	// enough. Their clips stand still too, so they go on from there when it breaks.
	const UFrostSubsystem* Frost = GetWorld()->GetSubsystem<UFrostSubsystem>();
	// Bound by roots (abilities.md "Entangling roots") it stands as stiff, and heaves against them as a whole.
	const URootsSubsystem* Roots = GetWorld()->GetSubsystem<URootsSubsystem>();
	const bool bRooted = Roots && Roots->IsStiff(Thing);
	const bool bIced = ((Frost && Frost->IsStiff(Thing)) || bRooted) && bPlaced && !Now.dead && !Now.downed && !bCarcass && !bWreckRagdoll;
	if (bIced != IceHold.bOn)
	{
		IceHold.Set(*this, bIced, GetActorLocation() - Location);
	}
	if (bIced)
	{
		SetActorLocation(Location + IceHold.Off);
		if (bRooted)
		{
			SetActorRotation(Roots->Heave(Thing) * IceHold.Turn);
		}
		return;
	}
	const bool bTeleported = !bPlaced || FVector::Dist(Location, GetActorLocation()) > AnimalTeleportDistance;
	bPlaced = true;
	// What it began to do (a blow, a leap, a flinch, a shot) is told from the last view this body was drawn from. Before is
	// one step back: a frame of several steps (a slow PC, a stall, triple speed) hid the beginning, and the old clip went
	// on through the new blow (mechs smoke, 2026-12-25); a frame of none began the clip again.
	const colony::ThingView* Since = DrawnView.IsValid() && DrawnView->id == Now.id ? DrawnView.Get() : Before;

	const float Alpha = Bridge.GetBlendAlpha();
	const float Vx = Before ? FMath::Lerp(Before->vx, Now.vx, Alpha) : Now.vx;
	const float Vy = Before ? FMath::Lerp(Before->vy, Now.vy, Alpha) : Now.vy;
	const FVector Velocity(Vx * colony::kStepsPerRealSecondAt1x * 100.0f, Vy * colony::kStepsPerRealSecondAt1x * 100.0f, 0.0f);
	// Its feet frozen to the ground (abilities.md "Frost nova"): it neither walks nor turns, the rest of it goes on.
	const bool bFeetIced = Frost && Frost->AreFeetHeld(Thing) && !bTeleported && !bRising && !Now.dead && !Now.downed;
	const float YawHeld = Yaw;
	float Moving = bRising || bFeetIced ? 0.0f : Velocity.Size2D();  // its legs climb, they don't walk

	if (bRising)
	{
		HeavyTurnRate = 0.0f;  // (PlaceRising set its yaw)
	}
	else if (Now.flying.on && !Now.dead && !Now.downed)
	{
		// On its own wings (docs/design/flight.md): the way it flies, turned at the sim's own rate.
		const float FlyFrom = Before && Before->flying.on ? Before->flying.yaw : Now.flying.yaw;
		Yaw = FMath::RadiansToDegrees(FlyFrom + FMath::FindDeltaAngleRadians(FlyFrom, Now.flying.yaw) * Alpha);
	}
	else if (Now.mountedBy != colony::kNoEntity && !Now.dead && !Now.downed)
	{
		// Under a rider: exactly the way the sim has it point, as the rider reckons it too (RideDraw::MountYaw).
		Yaw = RideDraw::MountYaw(Now, Before, Alpha);
	}
	else if (Now.turnPerStep > 0.0f && !Now.dead && !Now.downed && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// A heavy one turns slowly, as the sim turns it (docs/design/big-animals.md): it walks the way it points, and a step
		// aside doesn't spin it round. What the sim points at once (looking up, drinking) it turns to at its own pace.
		const float SimYaw = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		const float BeforeYaw = Before && FMath::Abs(Before->facingX) + FMath::Abs(Before->facingY) > 0.1f
			? FMath::RadiansToDegrees(FMath::Atan2(Before->facingY, Before->facingX)) : SimYaw;
		const float Between = BeforeYaw + FMath::FindDeltaAngleDegrees(BeforeYaw, SimYaw) * Alpha;
		const float Fastest = 1.5f * FMath::RadiansToDegrees(Now.turnPerStep) * colony::kStepsPerRealSecondAt1x * DeltaTime * FMath::Max(Speed, 1);
		const float Was = Yaw;
		Yaw = bTeleported ? Between : FMath::FixedTurn(Yaw, Between, Fastest);
		if (DeltaTime > 0.0f && !bTeleported)
		{
			HeavyTurnRate = FMath::Abs(FMath::FindDeltaAngleDegrees(Was, Yaw)) / (DeltaTime * FMath::Max(Speed, 1));
		}
	}
	else if (Moving > AnimalTurnSpeed)
	{
		const float Wanted = Velocity.Rotation().Yaw;
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, FMath::Max(AnimalTurnRate, Model.Rig.LegCarry.TurnDeg) * DeltaTime * FMath::Max(Speed, 1));
	}
	else if (bTeleported && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		Yaw = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
	}
	// An animal with its head up (or drinking, roaring, biting) turns on the spot to what the sim has it face.
	else if (Now.lifeStage >= 0 && !Now.dead && !Now.downed && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f &&
		(Now.animalMode == static_cast<int>(colony::AnimalMode::Alert) || Now.animalMode == static_cast<int>(colony::AnimalMode::Drink) ||
			Now.animalMode == static_cast<int>(colony::AnimalMode::Roar) || Now.animalMode == static_cast<int>(colony::AnimalMode::Fight) ||
			Now.animalMode == static_cast<int>(colony::AnimalMode::Petted)))
	{
		const float FaceYaw = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = FMath::FixedTurn(Yaw, FaceYaw, AnimalLookRate * DeltaTime * FMath::Max(Speed, 1));
	}
	if (bFeetIced)
	{
		Yaw = YawHeld;
	}
	if (Now.turnPerStep <= 0.0f || bTeleported || bFeetIced)
	{
		HeavyTurnRate = 0.0f;
	}
	// A war machine standing to fight turns its whole body round to face its target (or the way the sim faces it), at a
	// heavy pace, its legs walking it round (below), instead of only its turret.
	float TurnLeftDeg = 0.0f;
	if (Now.lifeStage < 0 && !bRising && !bFeetIced && !Now.dead && !Now.downed && Moving <= AnimalTurnSpeed && !bTeleported)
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
		Yaw = FMath::FixedTurn(Yaw, WantYaw, FMath::Max(MachineTurnInPlaceRate, Model.Rig.LegCarry.TurnDeg) * DeltaTime * FMath::Max(Speed, 1));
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
	if (InsectState == 0 && Now.lifeStage >= 0)
	{
		TintCoat(Now.animalLook);
	}
	if (!Model.LampBone.IsNone())
	{
		DrawLamp(Now, DeltaTime * static_cast<float>(FMath::Max(Bridge.GetSpeed(), 0)));
	}
	// The remnant seraph's magnetic field while the sim says it is up (docs/design/monsters.md "Seraph"): a shimmering
	// bubble round its middle (docs/design/field-bubble.md).
	if (Now.magField && Bridge.GetDefs() && Now.def.valid())
	{
		if (UFieldBubbleSubsystem* Bubbles = GetWorld()->GetSubsystem<UFieldBubbleSubsystem>())
		{
			const float RadiusM = static_cast<float>(Bridge.GetDefs()->get(Now.def).number("magField.radius", 2.0));
			Bubbles->Hold(Now.id, Location + FVector(0.0, 0.0, 70.0), RadiusM, true, 1.0f, FLinearColor(0.42f, 0.50f, 1.0f, 1.0f));
		}
	}
	// A dead animal goes limp on its physics bodies, as heavy as it is (UpdateCarcass).
	// Real time, not game time: physics runs while the game is paused, so it settles and freezes then too.
	if (Now.dead || Now.downed)
	{
		HideEased();  // it falls from its clip's own pose
	}
	if (Now.lifeStage >= 0 && InsectState != 1 && UpdateCarcass(Bridge, Now, DeltaTime, bTeleported))
	{
		return;
	}
	if (Now.dead || Now.downed)
	{
		EndWork();
	}
	// A dead machine is a wreck: blown apart, falling until it lies on the ground, carried off on a back. A dead hive
	// insect the same, its limbs and wings thrown off in ichor.
	if (((Now.lifeStage < 0 && !Model.Rig.LegCarry.bFlesh) || (InsectState == 1 && Now.dead)) && (Now.dead || Now.downed) && UpdateWreck(Bridge, Now, Location, DeltaTime * static_cast<float>(FMath::Max(Speed, 0)), bTeleported))
	{
		return;
	}
	if (SinceStruck >= 0.0f)
	{
		SinceStruck = SinceStruck < 1.0f ? SinceStruck + DeltaTime * static_cast<float>(FMath::Max(Speed, 0)) : -1.0f;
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
	if (bRising)
	{
		SetActorLocationAndRotation(Location, RisingLean);
	}
	else if (PlaceOnWall(Now, Before, Location, Alpha, DeltaTime * static_cast<float>(FMath::Max(Speed, 0)), bTeleported))
	{
		SetActorLocationAndRotation(Location, WallPlace.GetRotation());
		Yaw = static_cast<float>(WallPlace.Rotator().Yaw);
		Moving = WallSpeedCm;
	}
	else if (PlaceFlying(Now, Before, Location, Alpha, DeltaTime * static_cast<float>(FMath::Max(Speed, 0)), bTeleported))
	{
		// (It leans into its turns about its own middle.)
	}
	else
	{
		SetActorLocationAndRotation(Location, FRotator(JoltAngle.X, Yaw, JoltAngle.Y));
	}

	// A war machine (no life stage) is drawn full size.
	if (Now.lifeStage < 0)
	{
		DrawScale = ArtScale;
	}
	else if (!Now.dead || !bPoseSet)
	{
		// Its own size: it grows day by day, males and females differ (docs/design/animal-ways.md "Looks"). A dead one keeps the size it had.
		DrawScale = ArtScale * Now.animalLook.scale;
	}
	Body->SetRelativeScale3D(FVector(DrawScale));
	if (!PoseCentre.IsNearlyZero() && !bBodyOnSide)
	{
		Body->SetRelativeLocation(BodyOffset(FRotator(0.0, Model.YawOffset, 0.0).Quaternion()));
	}

	if (Now.mountedBy != colony::kNoEntity)
	{
		UpdateRideBack(DeltaTime * static_cast<float>(FMath::Max(Speed, 0)));
	}
	else
	{
		bRideBackSet = false;
	}
	UpdateTack(Bridge, Now);

	// Animation runs at the game's speed and stops while paused.
	// On rough ground it takes shorter steps, so more of them for the same pace.
	Body->GlobalAnimRateScale = static_cast<float>(Speed) * (!bFlies && (Pose == ESimAnimalPose::Walk || Pose == ESimAnimalPose::Gallop) ? Feet.GetStepRate() : 1.0f);

	const bool bFired = Since && !Now.dead && Now.shotReadyIn > Since->shotReadyIn;
	if (Posed && RigState.IsReady())
	{
		Posed->SetRelativeTransform(Body->GetRelativeTransform());
		if (!Now.dead)
		{
			bFallen = false;
			DeadFrames = 0;
			GoingCm = Velocity;
		}
		else if (DeadFrames++ == 0)
		{
			bFoundDead = bTeleported;
		}
		if (bFallen || !Body->bNoSkeletonUpdate)
		{
			// (A dead monster lies in the pose it fell in.)
			if (!bFallen)
			{
				// Last frame's clip pose, then the path, the turret and the gun on top of it.
				// Its last pose, before this frame's clip goes on, is where a new clip fades in from.
				const int32 Bones = Posed->GetNumBones();
				const float BlendSeconds = Model.Rig.LegCarry.BlendSeconds > 0.0f ? Model.Rig.LegCarry.BlendSeconds : MachinePoseBlendSeconds;
				if (bPoseChanged && !bTeleported)
				{
					BlendFrom.SetNum(Bones);
					for (int32 B = 0; B < Bones; ++B)
					{
						BlendFrom[B] = Posed->GetBoneTransformByName(Posed->GetBoneName(B), EBoneSpaces::ComponentSpace);
					}
					BlendLeft = BlendSeconds;
				}
				bPoseChanged = false;
				Posed->CopyPoseFromSkeletalComponent(Body);
				ApplyBuild();
				if (BlendLeft > 0.0f && BlendFrom.Num() == Bones)
				{
					BlendLeft = FMath::Max(0.0f, BlendLeft - DeltaTime * static_cast<float>(FMath::Max(Speed, 1)));
					const float A = 1.0f - FMath::InterpEaseInOut(0.0f, 1.0f, 1.0f - FMath::Min(1.0f, BlendLeft / BlendSeconds), 2.0f);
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
				if (!Now.dead && !Now.downed)
				{
					AimEyes(Bridge, Now, DeltaTime * static_cast<float>(Speed));
				}
			}
			// Feet on the ground, whatever it is like: up close only, on its own feet, not while it digs, flies or lies down.
			// Nor while it passes for a thing without legs, nor as they come out from under it.
			const bool bFolded = ExtraClip(TEXT("Lurk")) && (Now.lurks || (bOneShot && GetClip() == ExtraClip(TEXT("Spring"))));
			if ((!bFeetTried || Feet.IsReady()) && !bWallLeap && !bFolded && !bFlies && HoverCm <= 0.0f && (Model.GazeEyes.IsEmpty() || Model.bGazeHands) && !Now.dead && !Now.downed && Now.burrowPhase == 0 && (Detail == ESimAnimalDetail::Near || Detail == ESimAnimalDetail::Mid))
			{
				if (!bFeetTried)
				{
					bFeetTried = true;
					// The hive insects step by rule; any other thing on legs keeps its clip's steps, laid on the ground.
					if (Model.Rig.Legs.Num() > 0)
					{
						Feet.Init(Model.Rig.Legs, Model.Rig.Arms, *Model.Mesh, Posed->GetRelativeTransform(), Model.Rig.LegCarry);
					}
					else if (Model.Rig.Segments.Num() == 0 && !Model.Rig.LegCarry.bFlesh)  // a slime has none
					{
						Feet.InitFound(*Model.Mesh, Posed->GetRelativeTransform());
					}
				}
				if (Feet.IsReady())
				{
					const auto Ground = [&](double X, double Y)
					{
						// A foot's own bit of ground: the sim's height field a little to the side of where the creature is.
						const float SimX = Now.x + static_cast<float>((X - Location.X) / 100.0);
						const float SimY = Now.y + static_cast<float>((Y - Location.Y) / 100.0);
						if (bOnWall)
						{
							return 0.0;  // what it runs on is flat in its own space
						}
						double Top = Bridge.SimToWorld(SimX, SimY, Now.level).Z;
						const colony::Sim* Sim = Model.Rig.LegCarry.bClimbs ? Bridge.GetSim() : nullptr;
						const colony::CellPos Cell{FMath::FloorToInt32(SimX), FMath::FloorToInt32(SimY), Now.level};
						if (Sim && Sim->map().inBounds(Cell))
						{
							// Its hands go on top of whatever is low enough to go over: a crate, sandbags, a bench.
							const uint8 Dm = Sim->map().obstacleDm(Cell);
							Top += Dm < 20 ? Dm * 10.0 : 0.0;
						}
						return Top;
					};
					const bool bStrike = bOneShot && (Pose == ESimAnimalPose::Attack || Pose == ESimAnimalPose::Hit || Feet.HasHands());
					// The weight of its blow (StrikeDrive.h): the body draws back, drives in over its planted feet and gathers
					// itself, but never into the one it strikes.
					FTransform Lean(FRotator(JoltAngle.X, 0.0, JoltAngle.Y));
					const UAnimSingleNodeInstance* Blow = Body ? Body->GetSingleNodeInstance() : nullptr;
					if (bOneShot && Pose == ESimAnimalPose::Attack && StrikeAtClip > 0.0f && Blow && !Feet.IsFollowing() && !Feet.HasHands())
					{
						const float SizeCm = Feet.GetSizeCm();
						float Room = 0.5f * SizeCm;
						FVector Struck;
						if (Now.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(Now.fightTarget, Struck))
						{
							Room = static_cast<float>(FVector::Dist2D(Struck, Location)) - SizeCm - AnimalStruckHalfCm;
						}
						const float Kg = Bridge.GetDefs() && Now.def.valid() ? colony::bodyMassKg(Bridge.GetDefs()->get(Now.def)) : 70.0f;
						const colony::StrikeBody Drive = colony::strikeBody(Blow->GetCurrentTime(), StrikeAtClip, SizeCm, Room, Kg);
						Lean = FTransform(FRotator(Drive.pitchDeg, 0.0, 0.0), FVector(Drive.ahead, 0.0, Drive.up)) * Lean;
					}
					const FTransform Stands = bRising ? RisingFoot : bOnWall ? WallFlat : FTransform(FRotator(0.0, Yaw, 0.0), Location);
					Feet.Apply(*Posed, Stands, Lean, Ground, bStrike, bTeleported || !bFeetPlaced, DeltaTime * static_cast<float>(Speed),
						Detail == ESimAnimalDetail::Near && !bOnWall, bOnWall ? WallFlat.Inverse() * WallPlace : FTransform::Identity, bRising ? &Climb : nullptr);
					bFeetPlaced = true;
				}
			}
			else
			{
				bFeetPlaced = false;
			}
			// Parts lost to damage (sneed 2026-11-30), each in a burst of sparks and smoke as it goes.
			TArray<FVector> Lost;
			TArray<FName> LostBones;
			if (Model.Rig.LegCarry.Stuff != EHardStuff::None)
			{
				BreakHard(Now, bTeleported, DeltaTime * static_cast<float>(FMath::Max(Speed, 0)));
			}
			else if (Model.Rig.LegCarry.bFlesh && Now.dead)
			{
				TearFlesh(Now, bTeleported);
			}
			if (Now.dead)
			{
				FVector Foe;
				const bool bFoe = Now.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(Now.fightTarget, Foe);
				FallDead(Now, bFoe ? (Location - Foe).GetSafeNormal2D() : -GetActorForwardVector().GetSafeNormal2D());
			}
			RigState.ApplyShed(*Posed, Now.wholeHealth, Lost, &LostBones);
			RigState.ApplySever(*Posed, Now.severed, Lost, &LostBones);  // a blade arm or a leg the sim says was shot off
			if (Model.Rig.LegCarry.bFlesh)
			{
				Lost.Reset();  // TearFlesh drew it, in blood rather than sparks
				LostBones.Reset();
			}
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
	if (!Model.Drool.IsEmpty() && Detail == ESimAnimalDetail::Near && !Now.dead && Now.burrowPhase == 0)
	{
		FeedDrool(Now);
	}

	if ((!Model.LiveFlames.IsEmpty() || !Model.LiveArcs.IsEmpty()) && Detail != ESimAnimalDetail::Hidden && !Now.dead && Now.burrowPhase == 0)
	{
		FeedLive(Now);
	}

	if (Now.lifeStage < 0 && !Model.Rig.LegCarry.bFlesh)
	{
		UpdateMachine(Now, Location, DeltaTime * static_cast<float>(FMath::Max(Speed, 1)), bTeleported);
	}
	if (Now.lifeStage < 0 && (!Model.Extra.IsEmpty() || !Model.Sounds.IsEmpty()))
	{
		// The Astra machines (sneed 2026-12-15): their dome, hack beam, EMP pulse, stun, alert and aggro, and the sounds
		// keyed to their clips' frames.
		UpdateMechWarfare(Bridge, Now, Since, Location, DeltaTime * static_cast<float>(FMath::Max(Speed, 1)));
		UpdateMechLoops(Bridge, Now, Location);
		if (Speed > 0 && Detail != ESimAnimalDetail::Far && Detail != ESimAnimalDetail::Hidden)
		{
			UpdateClipSounds();
		}
	}

	if (Now.lifeStage >= 0)
	{
		UpdateAnimalMoments(Now, Since, Moving, DeltaTime * static_cast<float>(FMath::Max(Speed, 1)));
		if (Speed > 0 && !Model.Sounds.IsEmpty() && Detail != ESimAnimalDetail::Far && Detail != ESimAnimalDetail::Hidden)
		{
			UpdateClipSounds();  // its roar comes as its jaws open
		}
	}

	// Fight clips (the remnants): a strike as a melee swing winds up, a shot as the gun fires (its cooldown starts
	// again), a flinch as a blow lands; each plays once over whatever the body was doing, then the usual pose comes back.
	UAnimSingleNodeInstance* Single = Body->GetSingleNodeInstance();
	// A burrower digging in or bursting up (docs/design/monsters.md "Burrowers"): its Burrow or Emerge clip plays through,
	// timed to the sim's phase (a creature that just came up is a new actor, so no earlier view is needed for Emerge).
	if (!Now.dead && !Now.downed && (Now.burrowPhase == 1 || Now.burrowPhase == 3) && (!Since || Since->burrowPhase != Now.burrowPhase))
	{
		if (UAnimSequence* BurrowClip = Now.burrowPhase == 1 ? Model.Burrow.Get() : Model.Emerge.Get())
		{
			StrikeAtClip = -1.0f;
			PlayOneShot(BurrowClip, ESimAnimalPose::Attack);
		}
	}
	// Its grab (docs/design/thrown-bodies.md): the sim counts the steps, and the clip keeps to them to the frame, so the
	// drawn jaws are where the sim holds the body.
	UAnimSequence* GrabClip = ExtraClip(TEXT("AttackGrab"));
	if (!Now.dead && !Now.downed && GrabClip)
	{
		DrawGrab(Bridge, Now, Now.grabStep > 0, bTeleported ? 1.0f : DeltaTime * static_cast<float>(FMath::Max(Speed, 0)));
	}
	if (!Now.dead && !Now.downed && Now.grabStep > 0)
	{
		if (GrabClip)
		{
			if (!bGrabbing)
			{
				bGrabbing = true;
				StrikeAtClip = -1.0f;
				PlayOneShot(GrabClip, ESimAnimalPose::Attack);
				Single = Body->GetSingleNodeInstance();
			}
			if (Single)
			{
				const float Want = (static_cast<float>(Now.grabStep - 1) + Bridge.GetBlendAlpha()) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
				const float Off = Want - Single->GetCurrentTime();
				if (FMath::Abs(Off) > GrabClipJumpSeconds)
				{
					Single->SetPosition(Want, false);  // a game loaded with someone in its jaws: straight to where it is in it
				}
				Single->SetPlayRate(FMath::Abs(Off) > GrabClipJumpSeconds ? 1.0f : FMath::Clamp(1.0f + Off * 6.0f, 0.0f, 4.0f));
			}
			return;
		}
	}
	else if (bGrabbing)
	{
		bGrabbing = false;
		bOneShot = false;  // over, or cut short: back to what it was doing
	}
	// Its feet have the ground: the landing it began in the air goes on from the touch, its knees giving and its wings folding.
	if (bTouched && !Now.dead && !Now.downed)
	{
		StrikeAtClip = -1.0f;
		PlayOneShot(ExtraClip(TEXT("Land")), ESimAnimalPose::Roar);
		if (UAnimSingleNodeInstance* Down = Body->GetSingleNodeInstance())
		{
			Down->SetPosition(Model.Rig.LegCarry.TouchesAt, false);
		}
	}
	bTouched = false;
	// Out of its wait (`race.ambush`): what passed for something else springs open.
	if (!Now.dead && !Now.downed && Before && Before->lurks && !Now.lurks && ExtraClip(TEXT("Spring")))
	{
		StrikeAtClip = -1.0f;
		PlayOneShot(ExtraClip(TEXT("Spring")), ESimAnimalPose::Roar);
	}
	// A machine let out of a matriarch just now climbs up out of the dust (a new actor of a kind that has no burrow).
	if (!Now.dead && !Now.downed && !Since && Now.lifeStage < 0 && Now.burrowPhase == 0 && Model.Emerge && !Model.Burrow && !Model.Extra.IsEmpty())
	{
		StrikeAtClip = -1.0f;
		PlayOneShot(Model.Emerge, ESimAnimalPose::Attack);
	}
	// A war machine's own move (docs/design/mech-moves.md): its clip from the first frame, whatever it was doing. The sim
	// times the blow to the clip and carries the body, so nothing here moves it.
	if (!Now.dead && !Now.downed && !Now.stunned && !Now.mechMove.empty() && (!Since || Since->mechMoveSerial != Now.mechMoveSerial))
	{
		const FString MoveRole = UTF8_TO_TCHAR(Now.mechMove.c_str());
		UAnimSequence* MoveClip = ExtraClip(*MoveRole);
		const int32 AltAt = Model.AttackAltRoles.IndexOfByPredicate([&MoveRole](const FString& Alt) { return Alt == MoveRole; });
		if (!MoveClip && Model.AttackAlts.IsValidIndex(AltAt))
		{
			MoveClip = Model.AttackAlts[AltAt];
		}
		if (!MoveClip && MoveRole == TEXT("Charge"))
		{
			MoveClip = Model.Charge;
		}
		if (MoveClip)
		{
			StrikeAtClip = -1.0f;
			PlayOneShot(MoveClip, ESimAnimalPose::Attack);
			++MechMovesPlayed;
		}
		MechMoveFollow = MoveRole.EndsWith(TEXT("_Charge")) ? MoveRole.LeftChop(7) + TEXT("_Fire") : FString();
	}
	// It calls the dead up out of the ground (docs/design/undead.md), whatever it was doing.
	else if (!Now.dead && !Now.downed && !Now.stunned && Now.raises && Since && !Since->raises && ExtraClip(TEXT("Raise")))
	{
		StrikeAtClip = -1.0f;
		PlayOneShot(ExtraClip(TEXT("Raise")), ESimAnimalPose::Roar);
	}
	// Its eyes begin to fill: the whole of it rears up behind them (docs/design/onlooker.md).
	else if (!Now.dead && !Now.downed && !Now.stunned && !bOneShot && !Now.gazes.empty() && Since && Since->gazes.empty() && ExtraClip(TEXT("Gaze")))
	{
		StrikeAtClip = -1.0f;
		PlayOneShot(ExtraClip(TEXT("Gaze")), ESimAnimalPose::Roar);
	}
	// A long charge done: the clip of the shot itself.
	else if (!MechMoveFollow.IsEmpty() && !Now.dead && !Now.downed && !bOneShot)
	{
		if (!Now.mechMove.empty() && !Now.stunned)
		{
			PlayRole(*MechMoveFollow, ESimAnimalPose::Shoot);
		}
		MechMoveFollow.Reset();
	}
	const bool bOwnMove = !Now.mechMove.empty() && bOneShot;
	if (!Now.dead && !Now.downed && Since && !bOwnMove && !bFlies)
	{
		const bool bStrike = Model.Attack && Now.meleePhase == colony::MeleePhase::Windup &&
			(Since->meleePhase != colony::MeleePhase::Windup || (Since == DrawnView.Get() && Bridge.GetCurrentSnapshot().steps + Now.meleeStepsLeft != DrawnHitStep));  // or the next blow already
		const bool bShot = Model.Shoot && Model.Rig.bShootClip && bFired;
		// The reaper's pounce: its leap plays as it springs (the sim carries the body), and its strike as it lands.
		const bool bPounce = Model.Charge && Now.pouncing && !Since->pouncing;
		// Struck: a flinch, unless it is striking, leaping or shooting (a machine doesn't stop its blow for a scratch).
		const bool bHurt = Model.Hit && Now.wholeHealth < Since->wholeHealth - 0.003f && Moving <= 60.0f &&
			!(Now.lifeStage >= 0 && AnimalPoseLies(Pose));  // one hit in its sleep gets up, it doesn't flinch standing
		if (bPounce)
		{
			StrikeAtClip = -1.0f;
			PlayOneShot(Model.Charge, ESimAnimalPose::Attack);
			PounceRate = Now.lifeStage >= 0 ? PounceClipRate(Bridge, Now) : 1.0f;
		}
		else if (bStrike)
		{
			float StrikeAt = 0.0f;
			UAnimSequence* Clip = PickStrike(Now, StrikeAt);
			// A blow at a body on the ground (sneed 2026-12-15: "the large one bipedal stomps a pawn as a melee attack if
			// downed and the quad too"): the machine's stomp, crush or execution clip, timed the same way.
			// An animal tears at one that lies there, downed or knocked off its feet.
			const colony::ThingView* Prey = Now.lifeStage >= 0 ? Bridge.GetCurrentSnapshot().find(Now.meleeTarget) : nullptr;
			const bool bLow = Now.meleeLow || (Prey && (Prey->downed || Prey->knockedDown));
			for (const TCHAR* Low : {TEXT("Stomp_Downed"), TEXT("Crush_Downed"), TEXT("Execute_Downed"), TEXT("Maul_Downed")})
			{
				if (!bLow)
				{
					break;
				}
				if (UAnimSequence* Stomp = ExtraClip(Low))
				{
					Clip = Stomp;
					const float* At = Model.StrikeAt.Find(Low);
					const float Length = Stomp->GetPlayLength();
					StrikeAt = FMath::Clamp(At ? *At : Length * 0.5f, 0.05f, FMath::Max(Length - 0.05f, 0.05f));
					break;
				}
			}
			PlayOneShot(Clip, ESimAnimalPose::Attack);
			StrikeAtClip = StrikeAt;
			StrikeHitIn = -1.0f;
		}
		else if (bShot && !(bOneShot && Pose == ESimAnimalPose::Attack))
		{
			StrikeAtClip = -1.0f;
			PlayOneShot(Model.Shoot, ESimAnimalPose::Shoot);
		}
		else if (bHurt && !(bOneShot && Pose != ESimAnimalPose::Hit && Pose != ESimAnimalPose::Look) && Now.meleePhase != colony::MeleePhase::Windup)
		{
			StrikeAtClip = -1.0f;
			++Flinches;
			// The Astra machines flinch away from where the hit came from (its target's side, the best guess the view
			// gives), and a heavy one (6% of its health or more at once) staggers it.
			UAnimSequence* Flinch = Model.Hit;
			FVector From;
			if (!Model.Extra.IsEmpty() && Now.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(Now.fightTarget, From))
			{
				const float Rel = FMath::FindDeltaAngleDegrees(Yaw, (From - GetActorLocation()).Rotation().Yaw);
				const bool bFront = FMath::Abs(Rel) <= 60.0f;
				const bool bBack = FMath::Abs(Rel) >= 120.0f;
				const bool bHeavy = Since->wholeHealth - Now.wholeHealth >= 0.06f;
				const TCHAR* FlinchRole = bHeavy ? (bBack ? TEXT("Stagger_Back") : TEXT("Stagger_Front"))
					: bFront ? TEXT("Hit_Front") : bBack ? TEXT("Hit_Back") : Rel < 0.0f ? TEXT("Hit_Right") : TEXT("Hit_Left");
				if (UAnimSequence* Picked = ExtraClip(FlinchRole))
				{
					Flinch = Picked;
					if (bHeavy)
					{
						PlayMechCue(TEXT("stagger"));
					}
				}
			}
			PlayOneShot(Flinch, ESimAnimalPose::Hit);
		}
	}
	if (Now.lifeStage < 0 && !Model.Extra.IsEmpty())
	{
		UpdateWorker(Now, Since, Moving, DeltaTime * static_cast<float>(FMath::Max(Speed, 0)));
	}
	if (bOneShot && !bFlies && Single && !Now.dead && (!Now.downed || (Now.lifeStage >= 0 && Pose == ESimAnimalPose::LieDown)))
	{
		const UAnimSequence* Playing = Cast<UAnimSequence>(Single->GetCurrentAsset());
		const float Length = Playing ? Playing->GetPlayLength() : 0.0f;
		const float At = Single->GetCurrentTime();
		const bool bWindingUp = Pose == ESimAnimalPose::Attack && StrikeAtClip >= 0.0f && Now.meleePhase == colony::MeleePhase::Windup;
		if (bWindingUp)
		{
			// Driven by the sim's time to the hit, not by the frame's length: a slow frame, or the sim catching up after
			// one, otherwise carried the blade past the end of its stroke before the hit came (0.25 s early, PC test of
			// PR 727, 2026-12-24).
			// The blow lands on the sim's hit step: the clip is paced so the blade reaches the end of its stroke as the
			// hit comes (a long wind-up draws the blade back slowly, a quick one snaps it), then plays on at its own pace.
			const float HitIn = FMath::Max((static_cast<float>(Now.meleeStepsLeft) - Bridge.GetBlendAlpha()) / static_cast<float>(colony::kStepsPerRealSecondAt1x), 0.02f);
			// The draw-back takes up the spare time; the stroke itself (its last part) goes at about its own pace.
			const float Stroke = 0.4f * StrikeAtClip;
			const float HitWas = StrikeHitIn >= 0.0f ? FMath::Max(StrikeHitIn, HitIn) : HitIn;
			StrikeHitIn = HitIn;
			const bool bDrawBack = At < StrikeAtClip - Stroke && HitWas > Stroke + 0.02f;
			const float Rate = bDrawBack ? (StrikeAtClip - Stroke - At) / (HitWas - Stroke) : (StrikeAtClip - At) / HitWas;
			const float Next = bDrawBack && HitIn < Stroke ? StrikeAtClip - HitIn : At + FMath::Clamp(Rate, 0.0f, 3.0f) * (HitWas - HitIn);
			Single->SetPlayRate(0.0f);
			Single->SetPosition(FMath::Min(Next, FMath::Max(At, StrikeAtClip)), false);
		}
		else
		{
			StrikeHitIn = -1.0f;
			// A leap lasts as long as the sim carries it; the rest of the clip, its landing, goes at its own pace.
			Single->SetPlayRate(Playing && Playing == Model.Charge && Now.pouncing ? PounceRate : Pose == ESimAnimalPose::Attack ? colony::strikeClipRate(SinceStruck) : 1.0f);
		}
		if (bWindingUp || (Playing && At < Length - 0.01f && Single->IsPlaying()))
		{
			return;  // the strike, shot, leap or flinch plays out
		}
		bOneShot = false;
		StrikeAtClip = -1.0f;
	}
	else
	{
		bOneShot = false;
	}
	BodyRole = NAME_None;
	// The young break into a trot and a run sooner than the grown: by the root of their size, as legs do.
	YoungStride = Now.lifeStage >= 0 ? FMath::Sqrt(FMath::Clamp(DrawScale, 0.1f, 1.0f)) : 1.0f;
	const FName Working = WorkRole(Now, Moving);
	if (Now.dead || (Now.lifeStage < 0 && Now.downed))
	{
		SetPose(ESimAnimalPose::Dead, 1.0f);
	}
	else if (Now.downed && !ExtraClip(TEXT("Sleep")) && !ExtraClip(TEXT("Rest")))
	{
		SetPose(ESimAnimalPose::Dead, 1.0f);  // an animal too hurt to stand, with no clip of lying: down like a dead one
	}
	else if (Now.asleep || Now.downed)
	{
		SetPose(ESimAnimalPose::Sleep, 1.0f);
	}
	else if (Now.lurks)
	{
		// In wait (docs/design/haunts.md "Lying in wait"): the first picture of its idling, or of what it passes for (`Lurk`), and not a breath.
		SetPose(ESimAnimalPose::Idle, 0.0f);
		if (UAnimSingleNodeInstance* Still = Body->GetSingleNodeInstance())
		{
			UAnimSequence* Passes = ExtraClip(TEXT("Lurk"));
			if (Passes && Still->GetCurrentAsset() != Passes)
			{
				Still->SetAnimationAsset(Passes, false, 0.0f);
				Still->SetPlaying(false);
			}
			Still->SetPosition(0.0f, false);
		}
	}
	else if (bFlies)
	{
		PoseFlying(Now, Bridge.GetBlendAlpha(), DeltaTime * static_cast<float>(FMath::Max(Speed, 0)));
	}
	else if (bWallLeap && ExtraClip(TEXT("Leap")))
	{
		// In the air from one place to the next: the leap's clip lasts as long as the sim's leap does.
		BodyRole = FName(TEXT("Leap"));
		SetPose(ESimAnimalPose::Gallop, 0.0f);
		if (UAnimSingleNodeInstance* Flies = Body->GetSingleNodeInstance())
		{
			const float Share = FMath::Clamp((static_cast<float>(Now.wall.step) + Bridge.GetBlendAlpha()) / static_cast<float>(FMath::Max(Now.wall.steps, 1)), 0.0f, 0.999f);
			Flies->SetPosition(Share * ExtraClip(TEXT("Leap"))->GetPlayLength(), false);
		}
	}
	else if (Moving > GallopFrom())
	{
		BodyRole = CarryRole(Now, TEXT("Run_Carry"));
		SetPose(ESimAnimalPose::Gallop, FMath::Clamp(Moving / (Model.GallopClipSpeed * DrawScale), 0.4f, Now.lifeStage >= 0 ? 3.0f : 2.0f) * MachineLimpRate(Now, DeltaTime * static_cast<float>(FMath::Max(Speed, 1))));
	}
	else if (Model.TrotFrom > 0.0f && Moving > Model.TrotFrom * YoungStride && ExtraClip(TEXT("Trot")))
	{
		SetPose(ESimAnimalPose::Trot, FMath::Clamp(Moving / (Model.TrotClipSpeed * DrawScale), 0.5f, 2.0f));
	}
	else if (Moving > AnimalStandingSpeed)
	{
		BodyRole = CarryRole(Now, TEXT("Walk_Carry"));
		// An animal's legs keep up with the ground however short the model's step is: held at twice the clip's pace it slid.
		const float Quickest = Now.lifeStage >= 0 ? 6.5f : 2.0f;  // (the cow's clip is a very slow one)
		const float Slowest = Now.lifeStage >= 0 ? 0.2f : 0.4f;
		SetPose(ESimAnimalPose::Walk, FMath::Clamp(Moving / (Model.WalkClipSpeed * DrawScale), Slowest, Quickest) * MachineLimpRate(Now, DeltaTime * static_cast<float>(FMath::Max(Speed, 1))));
	}
	else if (HeavyTurnRate > AnimalHeavyShuffleRate)
	{
		SetPose(ESimAnimalPose::Walk, 0.45f);  // a heavy animal turning on the spot steps round
	}
	else if (TurnLeftDeg > MachineTurnShuffleDeg)
	{
		SetPose(ESimAnimalPose::Walk, 0.55f);  // a machine turning on the spot steps round
	}
	else if (Now.lifeStage >= 0 && (Now.animalMode == static_cast<int>(colony::AnimalMode::Eat) || Now.animalMode == static_cast<int>(colony::AnimalMode::EatItem) ||
		Now.animalMode == static_cast<int>(colony::AnimalMode::Gorge) || Now.animalMode == static_cast<int>(colony::AnimalMode::Drink)))
	{
		// Head down: grazing, at a kill, drinking.
		SetPose(Now.animalMode == static_cast<int>(colony::AnimalMode::Drink) ? ESimAnimalPose::Drink : ESimAnimalPose::Eat, 1.0f);
	}
	else if (Now.lifeStage >= 0 && Now.animalMode == static_cast<int>(colony::AnimalMode::Alert))
	{
		SetPose(ESimAnimalPose::Alert, 1.0f);
	}
	else if (Now.lifeStage >= 0 && Now.terror.on && Now.terror.cowers)
	{
		SetPose(ESimAnimalPose::Rest, 1.0f);  // a psychic scream has it: flat on the ground
	}
	else if (Now.lifeStage >= 0 && Now.animalMode == static_cast<int>(colony::AnimalMode::Rest))
	{
		SetPose(ESimAnimalPose::Rest, 1.0f);
	}
	else if (Now.lifeStage >= 0 && Now.animalMode == static_cast<int>(colony::AnimalMode::Petted))
	{
		SetPose(ESimAnimalPose::Petted, 1.0f);
	}
	else if (Now.lifeStage >= 0 && Now.animalMode == static_cast<int>(colony::AnimalMode::Idle) && ExtraClip(TEXT("Sit")) &&
		!Now.fighting && !Now.downed && Now.meleePhase == colony::MeleePhase::Ready && PetSits(DeltaTime * static_cast<float>(FMath::Max(Speed, 1))))
	{
		SetPose(ESimAnimalPose::Sit, 1.0f);  // a dog or cat with nothing to do sits down for a while
	}
	else if (Before && Now.food > Before->food + 1.0e-5f)
	{
		SetPose(ESimAnimalPose::Eat, 1.0f);
	}
	else if ((Now.stunned || Now.clusterAsleep) && ExtraClip(TEXT("Stunned")))
	{
		SetPose(ESimAnimalPose::Stunned, Now.stunned ? 1.0f : 0.25f);  // shut down by an EMP or a hack: it sags, twitching; asleep in a cluster, barely moving
	}
	else if (!Working.IsNone())
	{
		BodyRole = Working;
		SetPose(ESimAnimalPose::Work, 1.0f);  // a worker machine at its job
	}
	else if ((Now.fighting || Now.fightTarget != colony::kNoEntity) && ExtraClip(TEXT("Idle_Alert")))
	{
		SetPose(ESimAnimalPose::Alert, 1.0f);  // standing to fight: weight forward, scanning
	}
	else
	{
		BodyRole = CarryRole(Now, TEXT("Idle_Carry"));
		SetPose(ESimAnimalPose::Idle, 1.0f);
	}
}

void ASimAnimalActor::UpdateRideBack(float GameDelta)
{
	FTransform Move = FTransform::Identity;
	const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	const int32 Bone = Mesh && !Model.RideBone.IsNone() ? Mesh->GetRefSkeleton().FindBoneIndex(Model.RideBone) : INDEX_NONE;
	if (Bone != INDEX_NONE)
	{
		FTransform Rest = FTransform::Identity;
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		for (int32 I = Bone; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			Rest = Rest * Ref.GetRefBonePose()[I];
		}
		// Both in the actor's space at the drawn size, so the move between them is one.
		const FTransform Drawn = Body->GetRelativeTransform();
		const FTransform Now = Body->GetSocketTransform(Model.RideBone, RTS_Component) * Drawn;
		Rest = Rest * Drawn;
		// How the back has turned and moved, without scale.
		const FQuat Turn = (Now.GetRotation() * Rest.GetRotation().Inverse()).GetNormalized();
		Move = FTransform(Turn, Now.GetLocation() - Turn.RotateVector(Rest.GetLocation()));
	}
	if (!bRideBackSet)
	{
		RideBack = Move;
		bRideBackSet = true;
		return;
	}
	const float Share = 1.0f - FMath::Exp(-22.0f * GameDelta);
	RideBack.SetRotation(FQuat::Slerp(RideBack.GetRotation(), Move.GetRotation(), Share));
	RideBack.SetTranslation(FMath::Lerp(RideBack.GetTranslation(), Move.GetTranslation(), static_cast<double>(Share)));
}

USkeletalMesh* ASimAnimalActor::GetGoodsMesh(bool bHarness) const
{
	return bHarness ? Model.Harness.Get() : Model.PackLoad.Get();
}

void ASimAnimalActor::SetGoods(USkeletalMesh* Piece)
{
	WearTack(GoodsPart, TEXT("Goods"), Piece);
}

bool ASimAnimalActor::GetMouth(FTransform& OutMouth, FVector2D& OutLips) const
{
	const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	const int32 Head = Mesh && !Model.MouthHead.IsNone() ? Mesh->GetRefSkeleton().FindBoneIndex(Model.MouthHead) : INDEX_NONE;
	if (Head == INDEX_NONE || Mesh->GetRefSkeleton().FindBoneIndex(Model.MouthJaw) == INDEX_NONE)
	{
		return false;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	FQuat Rest = FQuat::Identity;
	for (int32 I = Head; I != INDEX_NONE; I = Ref.GetParentIndex(I))
	{
		Rest = Ref.GetRefBonePose()[I].GetRotation() * Rest;
	}
	const bool bEased = Eased && Eased->IsVisible();
	const FTransform HeadNow = bEased ? Eased->GetBoneTransformByName(Model.MouthHead, EBoneSpaces::WorldSpace) : Body->GetSocketTransform(Model.MouthHead);
	const FVector Hinge = bEased ? Eased->GetBoneLocationByName(Model.MouthJaw, EBoneSpaces::WorldSpace) : Body->GetSocketLocation(Model.MouthJaw);
	// The head's own ahead, right and up in the rest pose (which may look aside: the T-rex's does), turned as it has turned since.
	const FQuat RestMouth = FRotator(0.0, Model.YawOffset, 0.0).Quaternion().Inverse() * FRotator(Model.MouthTipDeg, Model.MouthTurnDeg, 0.0).Quaternion();
	OutMouth = FTransform((HeadNow.GetRotation() * Rest.Inverse() * RestMouth).GetNormalized(), Hinge);
	OutLips = Model.MouthLipsM * (100.0 * DrawScale);
	return true;
}

void ASimAnimalActor::HideEased()
{
	EaseLeft = 0.0f;
	GapeAge = -1.0f;
	bPreyInJaws = false;
	if (!Eased || !Eased->IsVisible())
	{
		return;
	}
	Eased->SetVisibility(false);
	Body->SetVisibility(true);
	Body->VisibilityBasedAnimTickOption = GetDefault<USkeletalMeshComponent>()->VisibilityBasedAnimTickOption;
	for (USceneComponent* Child : Body->GetAttachChildren())
	{
		USkeletalMeshComponent* Part = Cast<USkeletalMeshComponent>(Child);
		if (Part && Part->LeaderPoseComponent.Get() == Eased.Get())
		{
			Part->SetLeaderPoseComponent(Body, true);
		}
	}
}

void ASimAnimalActor::DrawGrab(const USimSubsystem& Bridge, const colony::ThingView& Now, bool bGrabNow, float GameDelta)
{
	const bool bEnded = !bGrabNow && bGrabbing;
	if (Body->bNoSkeletonUpdate || Model.MouthJaw.IsNone() || Body->GetBoneIndex(Model.MouthJaw) == INDEX_NONE || GameDelta >= 1.0f ||
		!(bGrabNow || bEnded || EaseLeft > 0.0f))
	{
		HideEased();
		return;
	}
	if (!Eased)
	{
		Eased = NewObject<UPoseableMeshComponent>(this, TEXT("Eased"));
		Eased->SetupAttachment(Root);
		Eased->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Eased->SetGenerateOverlapEvents(false);
		Eased->SetCanEverAffectNavigation(false);
		Eased->bReceivesDecals = true;
		Eased->SetSkinnedAssetAndUpdate(Model.Mesh);
		Eased->RegisterComponent();
		Eased->SetVisibility(false);
	}
	const int32 Bones = Eased->GetNumBones();
	if (!Eased->IsVisible())
	{
		for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
		{
			Eased->SetMaterial(Slot, Body->GetMaterial(Slot));
		}
		Eased->SetBoundsScale(Body->BoundsScale);
		Eased->CopyPoseFromSkeletalComponent(Body);
		Eased->SetVisibility(true);
		// The body keeps running its clips unseen, and what is drawn on its pose (its eyes) follows the copy.
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetVisibility(false);
		for (USceneComponent* Child : Body->GetAttachChildren())
		{
			USkeletalMeshComponent* Part = Cast<USkeletalMeshComponent>(Child);
			if (Part && Part->LeaderPoseComponent.Get() == Body.Get())
			{
				Part->SetLeaderPoseComponent(Eased, true);
			}
		}
	}
	if (bEnded)
	{
		// From the pose it is in, whatever that is.
		EaseFrom.SetNum(Bones);
		for (int32 B = 0; B < Bones; ++B)
		{
			EaseFrom[B] = Eased->GetBoneTransformByName(Eased->GetBoneName(B), EBoneSpaces::ComponentSpace);
		}
		EaseLeft = GrabEaseSeconds;
		GapeAge = bPreyInJaws ? 0.0f : -1.0f;
		bPreyInJaws = false;
		JawFitDeg = 0.0f;
	}
	else if (bGrabNow)
	{
		EaseLeft = 0.0f;
		GapeAge = -1.0f;
	}
	EaseLeft = FMath::Max(0.0f, EaseLeft - (bEnded ? 0.0f : GameDelta));
	Eased->SetRelativeTransform(Body->GetRelativeTransform());
	Eased->CopyPoseFromSkeletalComponent(Body);
	if (EaseLeft > 0.0f && EaseFrom.Num() == Bones)
	{
		const float Old = 1.0f - FMath::InterpEaseInOut(0.0f, 1.0f, 1.0f - EaseLeft / GrabEaseSeconds, 2.0f);
		TArray<FTransform> Mixed;
		Mixed.SetNum(Bones);
		for (int32 B = 0; B < Bones; ++B)
		{
			Mixed[B].Blend(Eased->GetBoneTransformByName(Eased->GetBoneName(B), EBoneSpaces::ComponentSpace), EaseFrom[B], Old);
		}
		for (int32 B = 0; B < Bones; ++B)
		{
			Eased->SetBoneTransformByName(Eased->GetBoneName(B), Mixed[B], EBoneSpaces::ComponentSpace);
		}
	}

	// The jaws: as wide as the body between them is thick, and wide open for a moment when they let go of one early.
	float WantFit = 0.0f;
	if (bGrabNow)
	{
		const colony::ThingView* Prey = Bridge.GetCurrentSnapshot().find(Now.grabPrey);
		bPreyInJaws = Prey && Prey->heldBy == Thing;
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Pawn = Pawns && Prey && (bPreyInJaws || Now.grabStep > GrabFitFromStep) && !Prey->thrown ? Pawns->FindPawn(Now.grabPrey) : nullptr;
		if (Pawn)
		{
			// Front to back at the waist, measured on five of our bodies: 25 cm at average height and weight, 3.5 cm either way
			// for the heaviest and the thinnest. The clip closes on 24.5 cm.
			const float Weight = Pawn->HasLooks() ? FMath::Clamp(Pawn->GetLooks().Weight, -1.0f, 1.0f) : 0.0f;
			const float ThickCm = Pawn->GetBodyScale() * (25.0f + 3.5f * Weight);
			WantFit = FMath::Clamp(FMath::RadiansToDegrees((ThickCm - 24.5f) * 1.25f / (GrabReachCm * FMath::Max(DrawScale / FMath::Max(ArtScale, 0.001f), 0.1f))), -3.0f, 12.0f);
		}
	}
	JawFitDeg = FMath::FInterpTo(JawFitDeg, WantFit, GameDelta, 14.0f);
	float Open = JawFitDeg;
	if (GapeAge >= 0.0f)
	{
		GapeAge += GameDelta;
		Open += GrabGapeDeg * FMath::SmoothStep(0.0f, 0.14f, GapeAge) * (1.0f - FMath::SmoothStep(0.35f, 0.75f, GapeAge));
		if (GapeAge > 0.75f)
		{
			GapeAge = -1.0f;
		}
		EaseLeft = FMath::Max(EaseLeft, GapeAge >= 0.0f ? 0.001f : 0.0f);  // drawn until the mouth is shut
	}
	FTransform Mouth;
	FVector2D Lips;
	if (FMath::Abs(Open) > 0.05f && Model.MouthJaw != Model.MouthHead && GetMouth(Mouth, Lips))  // (one bone: arms or a cage, which their clip shuts)
	{
		// Turned about the hinge: about the way to its right, its front goes down, away from the snout.
		const FTransform Jaw = Eased->GetBoneTransformByName(Model.MouthJaw, EBoneSpaces::WorldSpace);
		FTransform Turned = Jaw;
		Turned.SetRotation((FQuat(Mouth.GetUnitAxis(EAxis::Y), FMath::DegreesToRadians(Open)) * Jaw.GetRotation()).GetNormalized());
		Eased->SetBoneTransformByName(Model.MouthJaw, Turned, EBoneSpaces::WorldSpace);
	}
}

void ASimAnimalActor::WearTack(TObjectPtr<USkeletalMeshComponent>& Part, const TCHAR* PartName, USkeletalMesh* Piece)
{
	if (!Part)
	{
		if (!Piece)
		{
			return;
		}
		Part = NewObject<USkeletalMeshComponent>(this, PartName);
		Part->SetupAttachment(Body);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->bUseAttachParentBound = true;
		Part->SetSkeletalMesh(Piece);
		Part->RegisterComponent();
		Part->SetLeaderPoseComponent(Body);
		return;
	}
	if (Piece && Part->GetSkeletalMeshAsset() != Piece)
	{
		Part->SetSkeletalMesh(Piece);
		Part->SetLeaderPoseComponent(Body, true);  // its bones are found again by name for the new mesh
	}
	if (Part->IsVisible() != (Piece != nullptr))
	{
		Part->SetVisibility(Piece != nullptr);
	}
}

void ASimAnimalActor::UpdateTack(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	const bool bWorn = Model.Tack[0] && (Now.tacked || Now.mountedBy != colony::kNoEntity) && Detail != ESimAnimalDetail::Hidden;
	if (!bWorn)
	{
		WearTack(TackPart, TEXT("Tack"), nullptr);
		WearTack(ReinsPart, TEXT("Reins"), nullptr);
		return;
	}
	// Nearer or further with a little slack, so it doesn't flicker between two at the edge.
	while (TackLevel < 2 && TackDistance > TackSwitchCm[TackLevel] * 1.08)
	{
		++TackLevel;
	}
	while (TackLevel > 0 && TackDistance < TackSwitchCm[TackLevel - 1] * 0.92)
	{
		--TackLevel;
	}
	WearTack(TackPart, TEXT("Tack"), Model.Tack[TackLevel] ? Model.Tack[TackLevel].Get() : Model.Tack[0].Get());
	// The reins: in its rider's hands, or let lie on its neck by one that climbs on or off or has both hands on a gun.
	const colony::ThingView* Rider = Now.mountedBy != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Now.mountedBy) : nullptr;
	const bool bHeld = Rider && Rider->climbing == 0 && !Rider->downed && !Rider->dead && GetWorld() && !RideDraw::HasGunUp(*GetWorld(), Bridge, *Rider);
	WearTack(ReinsPart, TEXT("Reins"), TackDistance > TackReinsCm ? nullptr : bHeld ? Model.ReinsHeld.Get() : Model.ReinsRest.Get());
}

bool ASimAnimalActor::GetRideSeat(const USimSubsystem& Bridge, UAircraftSubsystem::FRiderSeat& Out) const
{
	const colony::ThingView* Now = Bridge.GetCurrentSnapshot().find(Thing);
	FVector Location;
	if (!bPlaced || !Now || Now->mountedBy == colony::kNoEntity || !Bridge.GetDefs() || !Bridge.GetBlendedLocation(Thing, Location))
	{
		return false;
	}
	const colony::ThingView* Before = Bridge.GetPreviousSnapshot().find(Thing);
	Location.Z += SwimLiftCm;
	FVector Seat = Model.RideSeatM * 100.0;
	FVector Foot = Model.RideFootM * 100.0;
	FVector Hand = Model.RideHandM * 100.0;
	double Size = DrawScale;
	if (!Model.bRideSeat)
	{
		// No anchors for this model: astride the middle of its back at the def's height, feet hanging, hands at the neck.
		Seat = FVector(0.0, 0.0, Bridge.GetDefs()->get(Now->def).number("riding.seatHeight", 1.5) * 100.0);
		Foot = Seat + FVector(8.0, 36.0, -64.0);
		Hand = Seat + FVector(42.0, 9.0, 20.0);
		Size = Now->animalLook.scale;
	}
	const FTransform Place(FRotator(0.0, RideDraw::MountYaw(*Now, Before, Bridge.GetBlendAlpha()), 0.0), Location);
	const auto At = [&](const FVector& P, double Side)
	{
		return Place.TransformPosition(RideBack.TransformPosition(FVector(P.X, P.Y * Side, P.Z) * Size));
	};
	Out.Frame = FTransform(Place.GetRotation() * RideBack.GetRotation(), At(Seat, 1.0));
	Out.Hip = At(Seat, 1.0);
	Out.FootL = At(Foot, -1.0);
	Out.FootR = At(Foot, 1.0);
	Out.HandL = At(Hand, -1.0);
	Out.HandR = At(Hand, 1.0);
	return true;
}

float ASimAnimalActor::PounceClipRate(const USimSubsystem& Bridge, const colony::ThingView& Now) const
{
	const float* Lands = Model.StrikeAt.Find(TEXT("Charge"));
	const colony::DefDatabase* Defs = Bridge.GetDefs().get();
	FVector Prey;
	if (!Lands || !Defs || Now.meleeTarget == colony::kNoEntity || !Bridge.GetBlendedLocation(Now.meleeTarget, Prey))
	{
		return 1.0f;
	}
	const colony::Def& Def = Defs->get(Now.def);
	const double Way = FVector::Dist2D(Prey, GetActorLocation()) / 100.0 - Def.number("pounce.landAt", 1.2);
	const double Seconds = FMath::Max(Way / FMath::Max(Def.number("pounce.speed", 12.0), 1.0), 0.1);
	return FMath::Clamp(static_cast<float>(*Lands / Seconds), 0.7f, 2.2f);
}

UAnimSequence* ASimAnimalActor::PickStrike(const colony::ThingView& Now, float& OutStrikeAt)
{
	const auto ByRole = [this](const FString& StrikeRole) -> UAnimSequence*
	{
		if (StrikeRole == TEXT("Attack"))
		{
			return Model.Attack;
		}
		const int32 Index = Model.AttackAltRoles.IndexOfByKey(StrikeRole);
		return Model.AttackAlts.IsValidIndex(Index) ? Model.AttackAlts[Index].Get() : ExtraClip(*StrikeRole);
	};
	FString StrikeRole = TEXT("Attack");
	UAnimSequence* Clip = Model.Attack;
	// The blade the sim swings with: the reaper's left blade slashes with its left arm, its stab with both. "Attack|AttackSnap":
	// several clips for one tool, any of them but never the same twice running (cosmetic; the sim's blow is the same).
	TArray<FString> ToolRoles;
	if (Model.StrikeByTool.IsValidIndex(Now.meleeTool))
	{
		Model.StrikeByTool[Now.meleeTool].ParseIntoArray(ToolRoles, TEXT("|"));
	}
	ToolRoles.RemoveAll([&ByRole](const FString& One) { return ByRole(One) == nullptr; });
	if (ToolRoles.Num() > 1)
	{
		ToolRoles.Remove(LastStrikeRole);
	}
	if (ToolRoles.Num() > 0)
	{
		StrikeRole = ToolRoles[FMath::RandRange(0, ToolRoles.Num() - 1)];
		Clip = ByRole(StrikeRole);
		LastStrikeRole = StrikeRole;
	}
	else if (Model.AttackAlts.Num() > 0)
	{
		// Strikes in turn: right, left, the double stab (cosmetic; the sim's blow is the same).
		const int32 Pick = StrikeCount % (Model.AttackAlts.Num() + 1);
		if (Pick > 0)
		{
			StrikeRole = Model.AttackAltRoles[Pick - 1];
			Clip = Model.AttackAlts[Pick - 1];
		}
	}
	++StrikeCount;
	const float* At = Model.StrikeAt.Find(StrikeRole);
	const float Length = Clip ? Clip->GetPlayLength() : 0.0f;
	OutStrikeAt = FMath::Clamp(At ? *At : Length * 0.45f, 0.05f, FMath::Max(Length - 0.05f, 0.05f));
	return Clip;
}

void ASimAnimalActor::PlayOneShot(UAnimSequence* Clip, ESimAnimalPose As)
{
	if (!Clip)
	{
		return;
	}
	if (bPoseSet && Pose == As)
	{
		Pose = ESimAnimalPose::Idle;  // so SetPose starts the clip again
	}
	OneShotClip = Clip;
	SetPose(As, 1.0f);
	OneShotClip = nullptr;
	bOneShot = true;
}

float ASimAnimalActor::GetStrikeClipTime() const
{
	const UAnimSingleNodeInstance* Single = Body ? Body->GetSingleNodeInstance() : nullptr;
	return Single && bOneShot && Pose == ESimAnimalPose::Attack ? Single->GetCurrentTime() : -1.0f;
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
	Body->bNoSkeletonUpdate = bCarcassFrozen || Detail == ESimAnimalDetail::Far || bFarOut;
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
	if (bWreckRagdoll && Body && Body->IsSimulatingPhysics())
	{
		// A wreck on the ground is knocked about by what hits it.
		Body->WakeAllRigidBodies();
		Body->AddImpulse(Direction.GetSafeNormal() * WreckShotPushPerStrength * WreckMassShare * FMath::Clamp(Strength, 0.0f, 2.0f), NAME_None, true);
		bWreckAsleep = false;
		WreckStillSeconds = 0.0f;
		return;
	}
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
		// The Astra machines spit from their own wound points (Fx_Spark_n first, then Fx_Smoke_n and Fx_Leak_n, Fx_Fire_n
		// once badly hurt), with a crackle now and then; the rest from anywhere on the body.
		FVector At = SomewhereOn();
		FName FromBone = NAME_None;
		if (!Model.Sounds.FxBones.IsEmpty() && Body)
		{
			TArray<FName> Points;
			for (const FName& Bone : Model.Sounds.FxBones)
			{
				const FString Name = Bone.ToString();
				const bool bWanted = Name.StartsWith(TEXT("Fx_Spark")) || ((Name.StartsWith(TEXT("Fx_Smoke")) || Name.StartsWith(TEXT("Fx_Leak"))) && Severity > MachineHurtLeakFrom) ||
					(Name.StartsWith(TEXT("Fx_Fire")) && Severity > MachineHurtFireFrom);
				if (bWanted && Body->GetBoneIndex(Bone) != INDEX_NONE)
				{
					Points.Add(Bone);
				}
			}
			if (Points.Num() > 0)
			{
				FromBone = Points[FMath::RandHelper(Points.Num())];
				At = Body->GetSocketLocation(FromBone);
			}
		}
		Fight->SpawnMachineDamageFx(At, Severity);
		if (!FromBone.IsNone() && FMath::FRand() < 0.3f)
		{
			PlayMechCue(TEXT("shortCircuit"), FromBone);
		}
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

bool ASimAnimalActor::PlaceFlying(const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Location, float Alpha, float GameDelta, bool bTeleported)
{
	constexpr float FlyLeanRate = 9.0f;  // how fast it lays itself over into a turn, and rights itself again
	const bool bWas = bFlies;
	bFlies = Now.flying.on && !Now.dead && !Now.downed && ExtraClip(TEXT("Fly")) != nullptr;
	float Bank = 0.0f;
	float Nose = 0.0f;
	if (bFlies)
	{
		const bool bBoth = Before && Before->flying.on;
		Bank = FMath::RadiansToDegrees(bBoth ? FMath::Lerp(Before->flying.bank, Now.flying.bank, Alpha) : Now.flying.bank);
		// The clips lie on the air by themselves; what is added is the way up or down it goes. A dive's own clip has its own.
		const float Ahead = FMath::Sqrt(FMath::Square(Now.flying.vx) + FMath::Square(Now.flying.vy));
		if (Now.flying.phase != static_cast<uint8>(colony::FlightPhase::Dive))
		{
			Nose = FMath::Clamp(0.6f * FMath::RadiansToDegrees(FMath::Atan2(Now.flying.vz, FMath::Max(Ahead, 6.0f))), -30.0f, 25.0f);
		}
	}
	const float Share = bTeleported ? 1.0f : 1.0f - FMath::Exp(-FlyLeanRate * GameDelta);
	FlyLean.X = FMath::Lerp(FlyLean.X, static_cast<double>(Nose), static_cast<double>(Share));
	FlyLean.Y = FMath::Lerp(FlyLean.Y, static_cast<double>(Bank), static_cast<double>(Share));
	if (bFlies != bWas)
	{
		bFeetPlaced = false;
		bOneShot = false;
		bTouched = bWas && LandingClipAt >= 0.0f && !Now.dead && !Now.downed;
		LandingClipAt = -1.0f;
	}
	if (!bFlies && (!Model.Extra.Contains(TEXT("Fly")) || FlyLean.SizeSquared() < 0.25))
	{
		FlyLean = FVector2D::ZeroVector;
		return false;
	}
	const FRotator Turned(FlyLean.X, Yaw, FlyLean.Y);
	const FVector Middle(0.0, 0.0, static_cast<double>(FlyMiddleCm()));
	SetActorLocationAndRotation(Location + Middle - Turned.RotateVector(Middle), Turned);
	return true;
}

float ASimAnimalActor::FlyMiddleCm() const
{
	const FBox Box = Model.Mesh->GetImportedBounds().GetBox().TransformBy(Body->GetRelativeTransform());
	return 0.55f * static_cast<float>(FMath::Max(Box.Max.Z, 0.0));
}

float ASimAnimalActor::LandingAt(const colony::ThingView& Now, float GameDelta) const
{
	constexpr float LandDownAt = 0.12f;     // metres over the spot at which the sim calls it down (FlightSystem::move)
	constexpr float LandSlowest = 0.35f;    // m/s: slower than this it still hangs in the air
	const float Touches = Model.Rig.LegCarry.TouchesAt;
	const bool bLands = static_cast<colony::FlightPhase>(Now.flying.phase) == colony::FlightPhase::Land;
	if (!bLands || Touches <= 0.0f || !Model.Extra.Contains(TEXT("Land")) || (Now.flying.vz > -LandSlowest && LandingClipAt < 0.0f))
	{
		return -1.0f;
	}
	const float Left = FMath::Max(0.0f, Now.flying.lift - LandDownAt) / FMath::Max(-Now.flying.vz, LandSlowest);
	const float Reached = Touches - Left;
	if (LandingClipAt < 0.0f)
	{
		return Reached >= 0.0f ? Reached : -1.0f;
	}
	// Once begun it only goes on, and never faster than twice its own pace: the sim's speed may jump from step to step.
	return FMath::Clamp(Reached, LandingClipAt, FMath::Max(LandingClipAt, FMath::Min(LandingClipAt + 2.0f * GameDelta, Touches)));
}

void ASimAnimalActor::PoseFlying(const colony::ThingView& Now, float Alpha, float GameDelta)
{
	constexpr int32 FlyStrikeShown = 16;   // steps its claws stay out after a blow from the air
	constexpr float FlyFlareAt = 0.5f;     // where in the dive's clip its wings are open and its claws ahead of it
	constexpr float FlyBeats = 0.12f;      // less than this and it is gliding
	const colony::FlightPhase Phase = static_cast<colony::FlightPhase>(Now.flying.phase);
	const float StepSeconds = 1.0f / static_cast<float>(colony::kStepsPerRealSecondAt1x);
	UAnimSequence* Dives = ExtraClip(TEXT("Dive"));
	const bool bDives = Phase == colony::FlightPhase::Dive;
	const bool bStruck = Now.flying.blow != 0 && Now.flying.sinceBlow >= 0 && Now.flying.sinceBlow < FlyStrikeShown;
	if (Dives && (bDives || bStruck))
	{
		// Paced by the sim's steps to the blow: the clip's end is the blow itself, and it holds that while the claws are in.
		BodyRole = FName(TEXT("Dive"));
		SetPose(ESimAnimalPose::Gallop, 0.0f);
		if (UAnimSingleNodeInstance* Single = Body->GetSingleNodeInstance())
		{
			const float Length = Dives->GetPlayLength();
			const float Left = bDives ? FMath::Max(0.0f, static_cast<float>(Now.flying.strikeIn) - Alpha) * StepSeconds : 0.0f;
			Single->SetPosition(bDives ? FMath::Clamp(Length - Left, 0.0f, Length - 0.01f) : FMath::Lerp(Length - 0.01f, Length * FlyFlareAt, (static_cast<float>(Now.flying.sinceBlow) + Alpha) / static_cast<float>(FlyStrikeShown + 1)), false);
		}
		return;
	}
	// Off the ground: it crouches and leaps with the sim's own steps, and the clip plays out in the air.
	if (const UAnimSequence* Leaves = ExtraClip(TEXT("TakeOff")); Leaves && Phase == colony::FlightPhase::TakeOff && Model.Rig.LegCarry.LeavesAt > 0.0f)
	{
		const float At = Model.Rig.LegCarry.LeavesAt + (static_cast<float>(Now.flying.step - colony::FlightRules{}.crouchSteps) + Alpha) * StepSeconds;
		if (At < Leaves->GetPlayLength())
		{
			BodyRole = FName(TEXT("TakeOff"));
			SetPose(ESimAnimalPose::Gallop, 0.0f);
			if (UAnimSingleNodeInstance* Single = Body->GetSingleNodeInstance())
			{
				Single->SetPosition(FMath::Max(At, 0.0f), false);
			}
			return;
		}
	}
	// Down to it: the clip's touch is the moment its feet reach the ground, however fast it comes.
	if (const float Lands = LandingAt(Now, GameDelta); Lands >= 0.0f)
	{
		LandingClipAt = Lands;
		BodyRole = FName(TEXT("Land"));
		SetPose(ESimAnimalPose::Gallop, 0.0f);
		if (UAnimSingleNodeInstance* Single = Body->GetSingleNodeInstance())
		{
			Single->SetPosition(LandingClipAt, false);
		}
		return;
	}
	LandingClipAt = -1.0f;
	const bool bHangs = Phase == colony::FlightPhase::Hover || Phase == colony::FlightPhase::TakeOff || Phase == colony::FlightPhase::Land;
	const TCHAR* FlyRole = bHangs && ExtraClip(TEXT("Hover")) ? TEXT("Hover") : Now.flying.flap < FlyBeats && ExtraClip(TEXT("Glide")) ? TEXT("Glide") : TEXT("Fly");
	BodyRole = FName(FlyRole);
	// Harder strokes are quicker ones, by a little: it is the depth of them that lifts.
	SetPose(ESimAnimalPose::Gallop, FlyRole == FString(TEXT("Fly")) ? 0.75f + 0.45f * FMath::Clamp(Now.flying.flap, 0.0f, 1.0f) : 1.0f);
}

bool ASimAnimalActor::PlaceOnWall(const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Location, float Alpha, float GameDelta, bool bTeleported)
{
	// How fast it lays itself round an edge, and how nearly upright it is again before its own feet have it (radians).
	constexpr float WallTurnRate = 20.0f;
	constexpr double WallUprightFrom = 0.06;
	const bool bRuns = Now.wall.move != 0 && !Now.dead && !Now.downed;
	if (!bRuns && !bOnWall)
	{
		return false;
	}
	const auto Turned = [](const colony::ThingView& View)
	{
		return FRotationMatrix::MakeFromZX(FVector(View.wall.upX, View.wall.upY, View.wall.upZ), FVector(View.wall.aheadX, View.wall.aheadY, View.wall.aheadZ)).ToQuat();
	};
	const FQuat Upright = FRotator(0.0, Yaw, 0.0).Quaternion();
	FQuat Want = Upright;
	if (bRuns)
	{
		Want = Turned(Now);
		if (Before && Before->wall.move != 0)
		{
			Want = FQuat::Slerp(Turned(*Before), Want, static_cast<double>(Alpha));
		}
	}
	const bool bFresh = !bOnWall || bTeleported;
	const FTransform Was = WallPlace;
	const FQuat From = bFresh ? (bTeleported ? Want : Upright) : Was.GetRotation();
	const FQuat Is = FQuat::Slerp(From, Want, static_cast<double>(1.0f - FMath::Exp(-WallTurnRate * GameDelta))).GetNormalized();
	if (!bRuns && (Now.dead || Is.AngularDistance(Upright) < WallUprightFrom))
	{
		bOnWall = bWallLeap = false;
		bFeetPlaced = false;  // back on its own feet, on the ground there
		return false;
	}
	WallPlace = FTransform(Is, Location);
	if (bFresh)
	{
		WallFlat = FTransform::Identity;
		bFeetPlaced = false;
	}
	else
	{
		// As far on in its own flat space as it went, and turned as much about its own up.
		const FVector Went = Was.InverseTransformPosition(Location);
		FQuat Swing;
		FQuat Twist;
		(Was.GetRotation().Inverse() * Is).ToSwingTwist(FVector::UpVector, Swing, Twist);
		WallFlat = FTransform(WallFlat.GetRotation() * Twist, WallFlat.TransformPosition(FVector(Went.X, Went.Y, 0.0)));
	}
	const bool bLeaps = bRuns && Now.wall.move == 2;
	if (bLeaps != bWallLeap)
	{
		bFeetPlaced = false;  // it pushes off, or it is down: its feet begin anew where they are
	}
	bWallLeap = bLeaps;
	bOnWall = true;
	WallSpeedCm = FVector(Now.wall.vx, Now.wall.vy, Now.wall.vz).Size() * 100.0;
	return true;
}

bool ASimAnimalActor::BreakHardBone(FName Bone, const FVector& Velocity, int32 Bits)
{
	const int32 Index = Posed->GetBoneIndex(Bone);
	FVector At;
	if (Index == INDEX_NONE || Wreck.IsBoneGone(Index) || !Wreck.BreakOffBone(*GetWorld(), *Posed, Bone, Velocity, At))
	{
		return false;
	}
	if (Bits > 0)
	{
		HardBreak::Burst(*GetWorld(), Model.Rig.LegCarry.Stuff, At, Velocity.GetSafeNormal(), Bits, static_cast<float>(Posed->Bounds.SphereRadius / 60.0));
	}
	return true;
}

void ASimAnimalActor::BreakToLumps(const bodyshards::FFall& Fall, bool bBurst)
{
	const FReferenceSkeleton* Ref = Posed->GetSkinnedAsset() ? &Posed->GetSkinnedAsset()->GetRefSkeleton() : nullptr;
	const int32 Bones = Posed->GetNumBones();
	if (!Ref || Ref->GetNum() != Bones || Bones == 0)
	{
		HardStage = 3;
		return;
	}
	const auto Highest = [&]()
	{
		double Top = -1.0e9;
		for (int32 B = 0; B < Bones; ++B)
		{
			Top = FMath::Max(Top, Posed->GetBoneTransform(B).GetLocation().Z);
		}
		return static_cast<float>(Top - GetActorLocation().Z);
	};
	const bool bStruckOnly = Fall.When == bodyshards::FFall::EWhen::Struck;
	if (HardStage == 0)
	{
		HardStage = 1;
		HardStoodCm = Highest();
		// What a blast or a giant's blow tore open goes at once, whatever it is made of.
		HardFrom = bBurst ? 0.0f : bStruckOnly ? -1.0f : Fall.Wait;
		std::vector<float> Heights;
		std::vector<int> Parents;
		for (int32 B = 0; B < Bones; ++B)
		{
			Heights.push_back(static_cast<float>(Posed->GetBoneTransform(B).GetLocation().Z));
			Parents.push_back(Ref->GetParentIndex(B));
		}
		HardOrder.Reset();
		for (const float When : bodyshards::Order(Heights, Parents, Fall.bUpward))
		{
			HardOrder.Add(When);
		}
	}
	if (HardFrom < 0.0f && (bFallen ? HardAge > 3.0f || (HardAge > 0.2f && Highest() < 0.55f * HardStoodCm) : HardAge >= 1.15f))
	{
		HardFrom = HardAge;
	}
	if (HardFrom < 0.0f || HardAge < HardFrom)
	{
		return;
	}
	const float Due = Fall.Over > 0.0f ? (HardAge - HardFrom) / Fall.Over : 1.0f;
	TArray<int32> Going;
	for (int32 B = 0; B < Bones; ++B)
	{
		if (!Wreck.IsBoneGone(B) && HardOrder.IsValidIndex(B) && HardOrder[B] <= FMath::Min(Due, Fall.Trunk))
		{
			Going.Add(B);
		}
	}
	const EHardStuff Stuff = Model.Rig.LegCarry.Stuff;
	FVector At;
	if (!Going.IsEmpty() && Wreck.Shatter(*GetWorld(), *Posed, Going, Fall, HardBreak::KindOf(Stuff), Posed->Bounds.Origin, At) > 0)
	{
		const float Share = static_cast<float>(Going.Num()) / static_cast<float>(Bones);
		HardBreak::Burst(*GetWorld(), Stuff, At, FVector::UpVector, FMath::Clamp(FMath::RoundToInt(60.0f * Share), 3, 30), static_cast<float>(Posed->Bounds.SphereRadius / 90.0));
		if (HardStage == 1)
		{
			HardStage = 2;
			PlayCueAt(BreakCue, NAME_None);
		}
	}
	if (Due >= 1.0f)
	{
		HardStage = 3;
	}
}

void ASimAnimalActor::BreakHard(const colony::ThingView& Now, bool bTeleported, float GameDelta)
{
	if (!Now.dead)
	{
		HardAge = -1.0f;
		return;
	}
	const EHardStuff Stuff = Model.Rig.LegCarry.Stuff;
	if (HardAge < 0.0f)
	{
		HardAge = 0.0f;
		HardStage = bTeleported ? 3 : 0;  // found dead (a load): it lies as it came down
	}
	HardAge += GameDelta;
	if (const USimSubsystem* Bridge = HardStage == 0 && Now.def.valid() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr; Bridge && Bridge->GetDefs())
	{
		BreakCue = UTF8_TO_TCHAR(colony::soundSlot(Bridge->GetDefs()->get(Now.def), "break").c_str());
	}
	if (const bodyshards::FFall* Fall = HardStage < 3 ? HardBreak::FallOf(Stuff) : nullptr; Fall && (Wreck.IsReady() || Wreck.Init(*Posed)))
	{
		BreakToLumps(*Fall, (Now.severed & (colony::kSeveredTrunk | colony::kSeveredTorn)) != 0);
	}
	else if (HardStage < 3 && (Wreck.IsReady() || Wreck.Init(*Posed)))
	{
		const FVector Middle = Posed->Bounds.Origin;
		const auto Away = [&](FName Bone, float Least, float Most)
		{
			const FVector Out = (Posed->GetBoneLocationByName(Bone, EBoneSpaces::WorldSpace) - Middle).GetSafeNormal();
			return Out * FMath::FRandRange(Least, Most) + FMath::VRand() * 0.3f * Most;
		};
		// Every piece of it left, the outermost first, each on its own: how fast each goes, and how many bits with it.
		const auto All = [&](TFunctionRef<bool(const FString&)> Which, float Least, float Most, float Up, int32 Bits)
		{
			for (int32 B = Posed->GetNumBones() - 1; B >= 0; --B)
			{
				const FName Bone = Posed->GetBoneName(B);
				if (Which(Bone.ToString()))
				{
					BreakHardBone(Bone, Away(Bone, Least, Most) + FVector(0.0, 0.0, FMath::FRandRange(0.3f, 1.0f) * Up), Bits);
				}
			}
		};
		// It is down once its crown is halfway to the ground (or hangs on something, and that takes long).
		const bool bCrownDown = HardAge > 3.0f || (HardAge > 0.3f && Posed->GetBoneIndex(TEXT("Crown")) != INDEX_NONE &&
			Posed->GetBoneLocationByName(TEXT("Crown"), EBoneSpaces::WorldSpace).Z - GetActorLocation().Z < 0.45 * CrownStoodCm);
		// Fingers stay on their hands.
		const auto Whole = [](const FString& Bone) { return !Bone.Contains(TEXT("_F")) || Bone.EndsWith(TEXT("_Fore")); };
		if (HardStage == 0)
		{
			// The part the killing blow went into (Health.h's bits) goes at once.
			HardStage = 1;
			for (const FSimMachineRig::FSever& One : Model.Rig.Sever)
			{
				for (const FName& Bone : One.Bones)
				{
					if ((Now.severed & One.Bit) != 0)
					{
						BreakHardBone(Bone, Away(Bone, 200.0f, 420.0f) + FVector(0.0, 0.0, 180.0), 16);
					}
				}
			}
			if ((Now.severed & (colony::kSeveredTorn | colony::kSeveredTrunk)) != 0)
			{
				HardBreak::Burst(*GetWorld(), Stuff, Middle, FVector::UpVector, 24, static_cast<float>(Posed->Bounds.SphereRadius / 60.0));
			}
			if (Stuff == EHardStuff::China || (Now.severed & colony::kSeveredTrunk) != 0)
			{
				// Nothing ever held it together but habit: all of it, now.
				All(Whole, 120.0f, 380.0f, 260.0f, 2);
				HardStage = 3;
			}
		}
		else if (HardStage == 1 && Stuff == EHardStuff::Wood && (bFallen ? bCrownDown : HardAge >= 1.15f))
		{
			// It strikes the ground: the crown breaks up, the arms snap, and every leaf that was loose comes down.
			HardStage = 3;
			All([](const FString& Bone) { return Bone.StartsWith(TEXT("Bough")) && FMath::FRand() < 0.55f; }, 90.0f, 260.0f, 160.0f, 5);
			All([](const FString& Bone) { return Bone.StartsWith(TEXT("Arm")) && Bone.EndsWith(TEXT("_3")); }, 80.0f, 200.0f, 120.0f, 10);
			HardBreak::Spill(*GetWorld(), Stuff, Posed->GetBoneLocationByName(FName(TEXT("Crown")), EBoneSpaces::WorldSpace), 45);
		}
	}
	if (HardStage == 1 && Stuff == EHardStuff::Bone && HardAge >= 0.85f)
	{
		// It comes down in a heap and not all of it stays on: what it held falls out of its hands, the skull rolls, a limb goes its own way.
		HardStage = 3;
		const FVector Heart = Posed->Bounds.Origin;
		const auto Off = [&](const TCHAR* Name, float Chance, int32 Bits)
		{
			if (FMath::FRand() < Chance && Posed->GetBoneIndex(Name) != INDEX_NONE)
			{
				const FVector Out = (Posed->GetBoneLocationByName(Name, EBoneSpaces::WorldSpace) - Heart).GetSafeNormal2D();
				BreakHardBone(Name, Out * FMath::FRandRange(60.0f, 170.0f) + FVector(0.0, 0.0, FMath::FRandRange(30.0f, 110.0f)), Bits);
			}
		};
		for (const TCHAR* Held : {TEXT("Weapon"), TEXT("Shield"), TEXT("Staff")})
		{
			Off(Held, 1.0f, 0);
		}
		Off(TEXT("Head"), 0.6f, 5);
		Off(TEXT("Jaw"), 0.5f, 2);
		Off(FMath::RandBool() ? TEXT("ArmL_Fore") : TEXT("ArmR_Fore"), 0.6f, 6);
		Off(FMath::RandBool() ? TEXT("L_Fore") : TEXT("R_Fore"), 0.35f, 6);
	}
	// The clip's pose came back whole: what has gone is gone.
	if (Wreck.IsReady())
	{
		for (int32 B = 0; B < Posed->GetNumBones(); ++B)
		{
			if (Wreck.IsBoneGone(B))
			{
				Posed->SetBoneScaleByName(Posed->GetBoneName(B), FVector(0.001), EBoneSpaces::ComponentSpace);
			}
		}
	}
}

bool ASimAnimalActor::GoLimp(const colony::ThingView& Now, const FVector& Velocity)
{
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Loose || !Sim || !Posed || Posed->bHiddenInGame || !Now.def.valid() || Now.carriedBy != colony::kNoEntity || (!Wreck.IsReady() && !Wreck.Init(*Posed)))
	{
		return false;
	}
	if (Loose->HoldsPosed(Posed))
	{
		return true;
	}
	TArray<TArray<FVector>> Skin;
	Wreck.SkinByBone(300, Skin);
	TArray<FString> Joints;
	for (int32 B = 0; B < Posed->GetNumBones(); ++B)
	{
		const FString Bone = Posed->GetBoneName(B).ToString();
		const TPair<FString, FString>* Known = Model.Rig.LegCarry.Limp.FindByPredicate([&Bone](const TPair<FString, FString>& One) { return Bone.Contains(One.Key, ESearchCase::CaseSensitive); });
		Joints.Add(Known ? Known->Value : Bone);
	}
	const colony::loose::Kind Kind = HardBreak::KindOf(Model.Rig.LegCarry.Stuff);
	LimpId = Loose->TakePosed(Posed, Skin, Joints, Kind, colony::bodyMassKg(Sim->defs().get(Now.def)), FVector2D(Now.x, Now.y), Velocity);
	if (LimpId == 0)
	{
		return false;
	}
	LimpGone = Wreck.CountGone();
	// It lies wider than it stood: drawn as long as any of it is in sight.
	Posed->SetBoundsScale(2.0f);
	return true;
}

void ASimAnimalActor::FallDead(const colony::ThingView& Now, const FVector& Away)
{
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	if (!Loose || !Model.Rig.LegCarry.bFlesh || Model.Rig.LegCarry.bMelts || Model.Rig.LegCarry.Stuff == EHardStuff::China)
	{
		return;
	}
	if (const bodyshards::FFall* Fall = HardBreak::FallOf(Model.Rig.LegCarry.Stuff))
	{
		if (Fall->When == bodyshards::FFall::EWhen::Loosens && !bFoundDead)
		{
			return;  // it never lies down in one piece
		}
		if (HardStage == 3 && Fall->Trunk >= 1.0f && !bFoundDead)
		{
			if (LimpId != 0)
			{
				Loose->Release(LimpId);
				LimpId = 0;
			}
			return;  // nothing of it is left to lie there
		}
	}
	if (bFallen)
	{
		// More of it has come off since: what is left lies on what is left.
		if (Wreck.CountGone() != LimpGone)
		{
			const FVector Going = Loose->GetVelocity(LimpId);
			Loose->Release(LimpId);
			GoLimp(Now, Going);
			LimpGone = Wreck.CountGone();
		}
		return;
	}
	// Found dead (a load, or it died far off): from how its clip ends, once that is what is drawn; else at once, from the pose it had.
	const bool bLate = bFoundDead || DeadFrames > 30;
	if (bLate && (DeadFrames < 4 || BlendLeft > 0.0f))
	{
		return;
	}
	const float TallCm = static_cast<float>(Posed->Bounds.BoxExtent.Z) * 2.0f;
	const FVector Top = Posed->Bounds.Origin + FVector(0.0, 0.0, 0.35 * TallCm);
	if (!GoLimp(Now, bLate ? FVector::ZeroVector : GoingCm.GetClampedToMaxSize(800.0)))
	{
		return;  // there was no room for it in this frame: its clip goes on, and it is asked again
	}
	bFallen = true;
	CrownStoodCm = Posed->GetBoneIndex(TEXT("Crown")) != INDEX_NONE ? static_cast<float>(Posed->GetBoneLocationByName(TEXT("Crown"), EBoneSpaces::WorldSpace).Z - GetActorLocation().Z) : 0.0f;
	if (!bLate && GoingCm.Size2D() < 150.0)
	{
		// It stood: it goes over away from whoever it faced, not straight down on its own feet.
		Loose->Knock(LimpId, Away * 60.0, Top);
	}
}

void ASimAnimalActor::TearFlesh(const colony::ThingView& Now, bool bTeleported)
{
	const uint16 Fresh = static_cast<uint16>(Now.severed & ~FleshTorn);
	UWorld* World = GetWorld();
	if (Fresh == 0 || !World || !Posed)
	{
		return;
	}
	FleshTorn = Now.severed;
	const bool bSeen = !bTeleported;  // found dead (a load): the wounds are there, nothing flies any more
	const bool bBits = (Now.severed & colony::kSeveredBurst) != 0;
	const FLinearColor Skin = Model.Rig.LegCarry.Skin;
	const float BodyScale = static_cast<float>(Posed->GetComponentScale().Z);
	const int32 Seed = static_cast<int32>(entt::to_integral(Now.id)) * 31 + Fresh;
	if ((Fresh & colony::kSeveredTrunk) != 0)
	{
		if (bSeen)
		{
			AGoreGibActor::Burst(World, Posed->Bounds.Origin, 1.5f * BodyScale, 1.6f, Skin, Seed, Now.id);
		}
		Posed->SetHiddenInGame(true, true);
		Body->SetHiddenInGame(true, true);
		return;
	}
	if (!Wreck.IsReady() && !Wreck.Init(*Posed))
	{
		return;
	}
	int32 Nth = 0;
	for (const FSimMachineRig::FSever& One : Model.Rig.Sever)
	{
		if ((Fresh & One.Bit) == 0)
		{
			continue;
		}
		for (const FName& Bone : One.Bones)
		{
			FSimWreckCut OnBody;
			FSimWreckCut OnPiece;
			if (Wreck.IsBoneGone(Posed->GetBoneIndex(Bone)) || !Wreck.MeasureCut(*Posed, Bone, false, OnBody))
			{
				continue;
			}
			const bool bPiece = Wreck.MeasureCut(*Posed, Bone, true, OnPiece);
			const EGoreStumpKind Kind = One.Bit == colony::kSeveredHead ? EGoreStumpKind::Neck : EGoreStumpKind::OneBone;
			++Nth;
			GoreMakeStump(this, Posed, Posed->GetParentBone(Bone), OnBody.At, OnBody.Outward, OnBody.Front, OnBody.RadiusCm, Kind, Skin, Seed + Nth, 1.0f, -1.0f, &OnBody.Outline);
			if (bSeen && !bBits)
			{
				const FVector Out = (OnBody.Outward + FVector(0.0, 0.0, 0.35)).GetSafeNormal();
				AGoreGibActor* Piece = Wreck.TearOffBone(*World, *Posed, Bone, Out * FMath::FRandRange(180.0f, 320.0f) + FVector(0.0, 0.0, FMath::FRandRange(90.0f, 200.0f)));
				if (Piece && bPiece)
				{
					GoreMakeStump(Piece, Piece->GetRootComponent(), NAME_None, OnPiece.At, OnPiece.Outward, OnPiece.Front, OnPiece.RadiusCm, Kind, Skin, Seed + Nth + 100, 1.0f, -1.0f, &OnPiece.Outline);
				}
			}
			else
			{
				Wreck.MarkGone(*Posed, Bone);
			}
			if (bSeen)
			{
				AGoreGibActor::Burst(World, OnBody.At, 0.8f * BodyScale, bBits ? 1.3f : 0.7f, Skin, Seed + Nth, Now.id, bBits ? 14 : 4, false, false, bBits ? 1.1f : 0.7f);
			}
		}
	}
	if ((Fresh & colony::kSeveredTorn) != 0)
	{
		// The trunk laid open on one flank, high up where it shows once it lies.
		const FVector Toward = (GetActorRightVector() * ((Seed & 1) != 0 ? 1.0 : -1.0) + FVector(0.0, 0.0, 0.7)).GetSafeNormal();
		static const FName Trunk[] = {FName(TEXT("Chest1")), FName(TEXT("Hind1"))};
		for (int32 T = 0; T < static_cast<int32>(UE_ARRAY_COUNT(Trunk)); ++T)
		{
			FSimWreckCut Hole;
			if (!Wreck.MeasureWound(*Posed, Trunk[T], Toward, (T == 0 ? 15.0f : 10.0f) * BodyScale, Hole))
			{
				continue;
			}
			GoreMakeStump(this, Posed, Trunk[T], Hole.At, Hole.Outward, Hole.Front, Hole.RadiusCm, EGoreStumpKind::Meat, Skin, Seed + 7 + T, 1.0f, -1.0f, &Hole.Outline);
			// Its ribs, broken and standing out of the meat, across the body as they lay.
			UProceduralMeshComponent* Ribs = GoreShapeComponent(this, goreshape::makeRibRack(static_cast<uint32>(Seed + 9 + T)), Skin);
			Ribs->SetupAttachment(Posed, Trunk[T]);
			Ribs->RegisterComponent();
			const FVector Round = FVector::CrossProduct(Hole.Outward, Hole.Front);
			Ribs->SetWorldLocationAndRotation(Hole.At + Hole.Outward * (0.05 * Hole.RadiusCm), FRotationMatrix::MakeFromXY(Round, Hole.Outward).ToQuat());
			Ribs->SetWorldScale3D(FVector(Hole.RadiusCm / 14.0f));
			if (bSeen && T == 0)
			{
				AGoreGibActor::Burst(World, Hole.At + Hole.Outward * 6.0, BodyScale, bBits ? 1.4f : 0.8f, Skin, Seed + 7, Now.id, bBits ? 18 : 8, true, true, 0.9f);
			}
		}
	}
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
		if (bSeenDying)
		{
			// The Astra machines' death: the core blows and the hulk crashes down.
			PlayMechCue(TEXT("coreBlast"), FName(TEXT("Fx_Core")));
			if (Model.Sounds.State(TEXT("wreckHeavy")) && Body->Bounds.SphereRadius > 220.0)
			{
				PlayMechCue(TEXT("wreckHeavy"));
			}
			else
			{
				PlayMechCue(TEXT("wreckLight"));
			}
		}
		if (!bSeenDying && Model.bHasDeath && Model.Death)
		{
			// Already a wreck when first seen (a load): it starts from where its death clip leaves it.
			Body->SetAnimation(Model.Death);
			Body->SetPosition(Model.Death->GetPlayLength(), false);
			Body->TickAnimation(0.0f, false);
			Body->RefreshBoneTransforms();
		}
		const FVector Way = FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f).Vector();
		WreckAxis = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
		// Parts it shed while it fought are gone from the drawn copy; the body that falls has them hidden too.
		TArray<FName> ShedBones;
		if (Posed)
		{
			for (int32 B = 0; B < Posed->GetBoneSpaceTransforms().Num(); ++B)
			{
				if (Posed->GetBoneSpaceTransforms()[B].GetScale3D().GetAbsMax() < 0.01)
				{
					ShedBones.Add(Posed->GetBoneName(B));
				}
			}
		}
		if (StartWreckRagdoll(Bridge, Way * FMath::FRandRange(60.0f, 140.0f) + FVector(0.0, 0.0, 40.0)))
		{
			for (const FName& Bone : ShedBones)
			{
				Body->HideBoneByName(Bone, EPhysBodyOp::PBO_Term);
			}
			if (Posed)
			{
				Posed->SetVisibility(false);
			}
			if (Wreck.Init(*Body))
			{
				Wreck.SetCore(*Body, Model.Rig.CoreKeep, Model.Rig.CoreDrop);
			}
			for (const FName& Bone : ShedBones)
			{
				Wreck.MarkGone(*Body, Bone);
			}
		}
		else
		{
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
			WreckTarget = bTall ? FMath::FRandRange(70.0f, 88.0f) : FMath::FRandRange(8.0f, 22.0f);
			WreckAngle = bSeenDying ? 2.0f : WreckTarget;
			WreckSpin = 0.0f;
			WreckDrop = 0.0f;
			WreckFall = 0.0f;
		}
		USkinnedMeshComponent* Wrecked = bWreckRagdoll ? static_cast<USkinnedMeshComponent*>(Body.Get()) : static_cast<USkinnedMeshComponent*>(Posed.Get());
		const bool bInsect = InsectState == 1;
		if (bSeenDying && Wreck.IsReady())
		{
			// Blown apart: about half its limbs (at least one) thrown off, each in sparks and a small burst. An insect's
			// come off in spurts of its own yellow ichor, no sparks (sneed 2026-12-04).
			UFightSubsystem* Fight = bInsect ? nullptr : World->GetSubsystem<UFightSubsystem>();
			UBloodSubsystem* Ichor = bInsect ? World->GetSubsystem<UBloodSubsystem>() : nullptr;
			const float SizeScale = FMath::Clamp(static_cast<float>(Wrecked->Bounds.SphereRadius) / 120.0f, 0.5f, 3.0f);
			if (Fight)
			{
				Fight->SpawnMachineBreakdown(Wrecked->Bounds.Origin, SizeScale);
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
			const FVector Middle = Wrecked->Bounds.Origin;
			for (int32 I = 0; I < Throw; ++I)
			{
				const int32 L = Order[I];
				// Big parts fly less far than small ones.
				const float Speed = FMath::Lerp(650.0f, 300.0f, FMath::Clamp(Wreck.GetLimbShare(L) / 0.3f, 0.0f, 1.0f)) * FMath::FRandRange(0.7f, 1.3f);
				FVector At;
				const FVector Guess = Middle + FMath::VRand() * 30.0f;
				FVector Out = (Guess - Middle).GetSafeNormal2D();
				FVector Velocity = Out * Speed + FVector(0.0, 0.0, FMath::FRandRange(250.0f, 520.0f));
				if (Wreck.BreakOff(*World, *Wrecked, L, Velocity, At))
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
			EndWreckRagdoll();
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

	if (bWreckRagdoll)
	{
		if (const ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()); !Loose || !Loose->HoldsLimp(Body))
		{
			UpdateWreckRagdoll(Bridge, GameDelta);  // (else driven over: the rule for loose things has it)
		}
		return true;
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
			// These have shells in their own colours (`look=` in tools/insects/surface.py): the hive only leans them its way.
			bool bOwnShell = false;
			for (const TCHAR* Kind : {TEXT("Razorwing"), TEXT("Warrior"), TEXT("Ravager"), TEXT("Queen"), TEXT("Tunnelwyrm")})
			{
				bOwnShell |= Slots[I].ToString().Contains(Kind);
			}
			const float Strongest = FMath::Max3(ChitinColour.R, ChitinColour.G, FMath::Max(ChitinColour.B, 0.01f));
			const FLinearColor Lean = FMath::Lerp(FLinearColor::White, FLinearColor(ChitinColour.R / Strongest, ChitinColour.G / Strongest, ChitinColour.B / Strongest), 0.35f);
			Tint->SetVectorParameterValue(TEXT("BaseColorFactor"), bOwnShell ? Lean : ChitinColour);
		}
	}
}

void ASimAnimalActor::DrawLamp(const colony::ThingView& Now, float GameDelta)
{
	if (!Body || !Body->GetSkeletalMeshAsset() || Body->GetBoneIndex(Model.LampBone) == INDEX_NONE)
	{
		return;
	}
	if (!Lamp)
	{
		Lamp = NewObject<UPointLightComponent>(this, TEXT("Lamp"));
		Lamp->SetupAttachment(Body, Model.LampBone);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetLightColor(Model.LampColour);
		Lamp->SetAttenuationRadius(Model.LampReachM * 100.0f);
		Lamp->SetSourceRadius(6.0f);
		Lamp->SetCastShadows(false);  // it hangs inside its own skin, which would shut it in
		Lamp->RegisterComponent();
		// With a rig the clips' own body is hidden and its poseable copy is what one sees: the glow belongs on that skin.
		UMeshComponent* Seen = Body;
		if (Posed)
		{
			Seen = Posed;
		}
		for (int32 Slot = 0; Slot < Seen->GetNumMaterials(); ++Slot)
		{
			LampSkins.Add(Seen->CreateDynamicMaterialInstance(Slot));
		}
	}
	const bool bOut = Now.dead || (!Model.bLampSteady && (Now.downed || Now.grabStep > 0 || Now.pouncing || Now.meleePhase != colony::MeleePhase::Ready));
	// Out between one frame and the next, as a lamp goes; back slowly, once it has been still a moment.
	LampRest = bOut ? 0.8f : FMath::Max(0.0f, LampRest - GameDelta);
	LampLevel = bOut ? FMath::Max(0.0f, LampLevel - GameDelta * 14.0f) : LampRest > 0.0f ? LampLevel : FMath::Min(1.0f, LampLevel + GameDelta * 0.7f);
	LampClock += GameDelta;
	const float Flicker = 0.90f + 0.07f * FMath::PerlinNoise1D(LampClock * 2.3f) + 0.05f * FMath::PerlinNoise1D(LampClock * 9.0f + 50.0f);
	// Its mouth is round the lamp: opened wide, the light at full strength would drown what is to be seen in there.
	const bool bGapes = Pose == ESimAnimalPose::Roar && !Model.bLampSteady;
	LampGape = FMath::FInterpTo(LampGape, bGapes ? 1.0f : 0.0f, GameDelta, 7.0f);
	const float Shine = LampLevel * LampLevel * Flicker * FMath::Lerp(1.0f, 0.12f, LampGape);
	if (FMath::Abs(Shine - LampShown) < 0.002f)
	{
		return;
	}
	LampShown = Shine;
	Lamp->SetIntensity(Model.LampCandela * Shine * OwnGlow);
	Lamp->SetVisibility(Shine > 0.002f);
	for (const TObjectPtr<UMaterialInstanceDynamic>& Skin : LampSkins)
	{
		if (Skin)
		{
			Skin->SetVectorParameterValue(TEXT("EmissiveFactor"), FLinearColor(Shine * OwnGlow, Shine * OwnGlow, Shine * OwnGlow, 1.0f));
		}
	}
}

void ASimAnimalActor::TintCoat(const colony::AnimalLook& Look)
{
	if (!Body)
	{
		return;
	}
	if (!bCoatTried)
	{
		bCoatTried = true;
		TArray<USkeletalMeshComponent*> Meshes;
		GetComponents(Meshes);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			const TArray<FName> Slots = Mesh->GetMaterialSlotNames();
			for (int32 I = 0; I < Slots.Num(); ++I)
			{
				const UMaterialInterface* Material = Mesh->GetMaterial(I);
				if (!Material)
				{
					continue;
				}
				const FString SlotText = Slots[I].ToString() + TEXT(" ") + Material->GetName();
				bool bCoat = true;
				for (const TCHAR* Bare : {TEXT("Eye"), TEXT("Teeth"), TEXT("Tooth"), TEXT("Tongue"), TEXT("Mouth"), TEXT("Gum"), TEXT("Claw"),
					TEXT("Hoof"), TEXT("Horn"), TEXT("Antler"), TEXT("Tusk"), TEXT("Beak"), TEXT("Cornea"), TEXT("Lash")})
				{
					bCoat = bCoat && !SlotText.Contains(Bare);
				}
				if (!bCoat)
				{
					continue;
				}
				// The glTF importer's colour parameter first, then the names other packs use.
				for (const TCHAR* Param : {TEXT("BaseColorFactor"), TEXT("BaseColorTint"), TEXT("Tint"), TEXT("Color")})
				{
					FLinearColor Had;
					if (!Material->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(Param)), Had))
					{
						continue;
					}
					if (UMaterialInstanceDynamic* Own = Mesh->CreateDynamicMaterialInstance(I))
					{
						CoatMaterials.Add(Own);
						CoatHad.Add(Had);
						CoatParams.Add(FName(Param));
					}
					break;
				}
			}
		}
	}
	if (CoatMaterials.IsEmpty())
	{
		return;
	}
	// Greying: the tint drifts to a pale neutral of about the same brightness.
	const float Luma = 0.3f * Look.r + 0.59f * Look.g + 0.11f * Look.b;
	const float Pale = Luma + 0.25f;
	const FLinearColor Wanted(FMath::Lerp(Look.r, Pale, Look.grey), FMath::Lerp(Look.g, Pale, Look.grey), FMath::Lerp(Look.b, Pale, Look.grey), 1.0f);
	if (Wanted.Equals(CoatTint, 0.01f))
	{
		return;
	}
	CoatTint = Wanted;
	for (int32 I = 0; I < CoatMaterials.Num(); ++I)
	{
		const FLinearColor& Had = CoatHad[I];
		CoatMaterials[I]->SetVectorParameterValue(CoatParams[I], FLinearColor(Had.R * Wanted.R, Had.G * Wanted.G, Had.B * Wanted.B, Had.A));
	}
}

bool ASimAnimalActor::StartWreckRagdoll(const USimSubsystem& Bridge, const FVector& Push)
{
	if (bWreckRagdoll || !Body || !Body->GetSkeletalMeshAsset() || !Body->GetPhysicsAsset() || !Bridge.GetSim())
	{
		return false;
	}
	WreckBodyRelative = Body->GetRelativeTransform();
	WreckActorAt = GetActorLocation();
	bWreckMoveLogged = false;
	Root->TransformUpdated.RemoveAll(this);
	Root->TransformUpdated.AddUObject(this, &ASimAnimalActor::OnWreckRootMoved);
	Body->SetVisibility(true);
	Body->SetCastShadow(true);
	Body->bNoSkeletonUpdate = false;
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// The clip stops where death caught it: bones without a physics body keep that pose instead of playing on.
	Body->bPauseAnims = true;
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	Body->SetGenerateOverlapEvents(false);
	// Bounds from the mesh's own box round the falling body: the physics asset's bounds would count the bodies of shot-off
	// parts (hidden, their bones zeroed) as sitting at the world's origin, a box kilometres wide.
	Body->bComponentUseFixedSkelBounds = true;
	Body->SetBoundsScale(FMath::Max(Body->BoundsScale, 1.5f));
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.0f);
	Body->bBlendPhysics = true;
	int32 Simulating = 0;
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsInstanceSimulatingPhysics())
		{
			++Simulating;
			// Heavy steel: damped like a limp body, swept so a thrown part can't pass through the thin slab. A carcass is
			// floppier and settles quicker.
			Instance->LinearDamping = FMath::Max(Instance->LinearDamping, bCarcass ? 0.3f : 0.15f);
			Instance->AngularDamping = FMath::Max(Instance->AngularDamping, bCarcass ? 3.0f : 1.5f);
			Instance->UpdateDampingProperties();
			Instance->SetUseCCD(true);
			if (bCarcass)
			{
				// Every part lands on the slab, even one its physics asset had set to collide with nothing.
				Instance->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				Instance->SetResponseToChannel(ECC_WorldStatic, ECR_Block);
			}
		}
	}
	if (Simulating == 0)
	{
		Body->SetAllBodiesSimulatePhysics(false);
		Body->bBlendPhysics = false;
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Root->TransformUpdated.RemoveAll(this);
		Body->SetRelativeTransform(WreckBodyRelative);
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube && !WreckFloor)
	{
		WreckFloor = NewObject<UStaticMeshComponent>(this, TEXT("WreckFloor"));
		WreckFloor->SetStaticMesh(Cube);
		WreckFloor->SetMobility(EComponentMobility::Movable);
		// It holds up the falling steel and nothing else: no overlap events (a level's trigger volumes once took it for
		// something walking in and moved the whole wreck to the player start), no blocking pawns, shots or the camera.
		WreckFloor->SetCollisionProfileName(TEXT("BlockAll"));
		WreckFloor->SetCollisionObjectType(ECC_WorldStatic);
		WreckFloor->SetCollisionResponseToAllChannels(ECR_Ignore);
		WreckFloor->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		WreckFloor->SetGenerateOverlapEvents(false);
		WreckFloor->SetCanEverAffectNavigation(false);
		WreckFloor->SetCastShadow(false);
		WreckFloor->SetVisibility(false);
		WreckFloor->SetHiddenInGame(true);
		WreckFloor->RegisterComponent();
	}
	// Weighed (sneed 2026-12-07, body-weights.md): the physics asset's parts scaled so the wreck weighs what the machine
	// does (a scyther 240 kg, a centipede 2.4 t); the push it falls with is sized for a 240 kg machine and shared out by that.
	float WreckShare = 1.0f;
	if (const colony::ThingView* Dead = Bridge.GetCurrentSnapshot().find(Thing); Dead && Dead->def.valid() && Bridge.GetDefs())
	{
		const float Kg = colony::bodyMassKg(Bridge.GetDefs()->get(Dead->def));
		float AssetKg = 0.0f;
		for (const FBodyInstance* Instance : Body->Bodies)
		{
			AssetKg += Instance && Instance->IsInstanceSimulatingPhysics() ? Instance->GetBodyMass() : 0.0f;
		}
		if (AssetKg > 0.01f && Kg > 0.0f)
		{
			for (FBodyInstance* Instance : Body->Bodies)
			{
				if (Instance && Instance->IsInstanceSimulatingPhysics())
				{
					Instance->SetMassOverride(Instance->GetBodyMass() * Kg / AssetKg, true);
				}
			}
			WreckShare = bCarcass ? 1.0f : FMath::Clamp(240.0f / Kg, 0.1f, 3.0f);
			WreckMassShare = WreckShare;
		}
	}
	bWreckRagdoll = true;
	PlaceWreckFloor(Bridge, GetWreckBodyBox().IsValid ? GetWreckBodyBox().GetCenter() : Body->Bounds.Origin);
	UE_LOG(LogTemp, Display, TEXT("WreckStart %s: %s"), Model.Mesh ? *Model.Mesh->GetName() : TEXT("?"), *DescribeWreck());
	bWreckAsleep = false;
	WreckRagdollSeconds = 0.0f;
	WreckStillSeconds = 0.0f;
	Body->WakeAllRigidBodies();
	if (bCarcass)
	{
		if (!Push.IsNearlyZero())
		{
			Body->AddImpulse(Push * WreckShare, NAME_None, true);
		}
		return true;
	}
	// A machine: its power is gone, so nothing holds its joints, and it falls over. The push used to move every part the
	// same way (sliding it, with no turn to topple it) and shrank with weight, so a heavy walker was barely nudged, went
	// still while balanced and slept standing (the mechs smoke: "Mech_Centurion still stands"). Now its top is tipped.
	PowerDownWreckJoints();
	const FBox Standing = GetWreckBodyBox();
	WreckStandHeight = Standing.IsValid ? static_cast<float>(Standing.Max.Z - WreckGroundZ()) : 0.0f;
	WreckCollapseSteps = 0;
	const FBodyInstance* Chassis = nullptr;
	for (const FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics() && (!Chassis || Instance->GetBodyMass() > Chassis->GetBodyMass()))
		{
			Chassis = Instance;
		}
	}
	// Straight up as the part itself sees it. (Not its bone's Z axis: that may point along the ground, and a machine
	// rolled onto its side about it read as upright, "tilted 5 deg": the Disruptor, PC test at a7a144bb.)
	WreckChassisLocalUp = Chassis ? Chassis->GetUnrealWorldTransform().InverseTransformVectorNoScale(FVector::UpVector) : FVector::UpVector;
	WreckChassisBone = Chassis && Chassis->BodySetup.IsValid() ? Chassis->BodySetup->BoneName : NAME_None;
	WreckChassisHeight = Chassis ? static_cast<float>(Chassis->GetUnrealWorldTransform().GetLocation().Z - WreckGroundZ()) : 0.0f;
	WreckFallWay = Push.GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector().GetSafeNormal2D());
	TipWreck(WreckFallWay, FMath::FRandRange(WreckTipTopMin, WreckTipTopMax));
	return true;
}

float ASimAnimalActor::WreckGroundZ() const
{
	if (WreckFloor)
	{
		return static_cast<float>(WreckFloor->Bounds.GetBox().Max.Z);
	}
	const FBox Box = GetWreckBodyBox();
	return Box.IsValid ? static_cast<float>(Box.Min.Z) : static_cast<float>(GetActorLocation().Z);
}

bool ASimAnimalActor::IsWreckStillStanding() const
{
	const FBox Box = GetWreckBodyBox();
	if (bCarcass || !Box.IsValid || WreckStandHeight < WreckTallOver)
	{
		return false;
	}
	const float Top = static_cast<float>(Box.Max.Z) - WreckGroundZ();
	const float Span = static_cast<float>(FMath::Max(Box.GetSize().X, Box.GetSize().Y));
	// (A machine far longer than tall, the centipede, is about as tall lying as standing.)
	// A machine on its side whose top still reaches high (the Centurion's dome lying 270 of 320 cm tall) has fallen:
	// its chassis has turned well over.
	// A four-legged machine whose legs folded lies on its belly, level and still tall at its mast (the Disruptor): its
	// chassis has sunk.
	return Top > WreckStandHeight * WreckStandingShare && Span < Top * 1.5f && GetWreckChassisTilt() < WreckFallenTiltDeg &&
		GetWreckChassisDrop() < WreckFallenDrop && !IsWreckChassisDown();
}

float ASimAnimalActor::GetWreckChassisClearance() const
{
	const FBodyInstance* Chassis = !bWreckRagdoll || !Body || WreckChassisBone.IsNone() ? nullptr : Body->GetBodyInstance(WreckChassisBone);
	if (!Chassis || !Chassis->IsValidBodyInstance() || !Chassis->IsInstanceSimulatingPhysics())
	{
		return 1.0e6f;
	}
	// Its own shape's point nearest to one far below it is its lowest. (Its bounds would not do: the box round a tilted
	// part reaches well past it.)
	const FVector Below = Chassis->GetBodyBounds().GetCenter() - FVector(0.0, 0.0, 5000.0);
	FVector Lowest = FVector::ZeroVector;
	float Squared = 0.0f;
	return Chassis->GetSquaredDistanceToBody(Below, Squared, Lowest) ? static_cast<float>(Lowest.Z) - WreckGroundZ() : 1.0e6f;
}

bool ASimAnimalActor::IsWreckChassisDown() const
{
	return GetWreckChassisClearance() < WreckChassisDownCm;
}

float ASimAnimalActor::GetWreckChassisDrop() const
{
	if (!bWreckRagdoll || !Body || WreckChassisHeight < 1.0f)
	{
		return 0.0f;
	}
	const FBodyInstance* Chassis = WreckChassisBone.IsNone() ? nullptr : Body->GetBodyInstance(WreckChassisBone);
	if (!Chassis || !Chassis->IsValidBodyInstance() || !Chassis->IsInstanceSimulatingPhysics())
	{
		return 0.0f;
	}
	const float Now = static_cast<float>(Chassis->GetUnrealWorldTransform().GetLocation().Z - WreckGroundZ());
	return FMath::Clamp((WreckChassisHeight - Now) / WreckChassisHeight, 0.0f, 1.0f);
}

float ASimAnimalActor::GetWreckChassisTilt() const
{
	if (!bWreckRagdoll || !Body)
	{
		return 0.0f;
	}
	// The part that was heaviest when it died (the same one, even if a heavier-looking part was thrown off since).
	const FBodyInstance* Chassis = WreckChassisBone.IsNone() ? nullptr : Body->GetBodyInstance(WreckChassisBone);
	if (!Chassis || !Chassis->IsValidBodyInstance() || !Chassis->IsInstanceSimulatingPhysics())
	{
		return 0.0f;
	}
	const double Dot = FVector::DotProduct(Chassis->GetUnrealWorldTransform().TransformVectorNoScale(WreckChassisLocalUp).GetSafeNormal(), FVector::UpVector);
	return static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0, 1.0))));
}

void ASimAnimalActor::PowerDownWreckJoints()
{
	// No motor holds any joint of a dead machine: drives an imported physics asset may carry are switched off.
	for (FConstraintInstance* Joint : Body->Constraints)
	{
		if (Joint)
		{
			Joint->SetOrientationDriveTwistAndSwing(false, false);
			Joint->SetOrientationDriveSLERP(false);
			Joint->SetAngularVelocityDriveTwistAndSwing(false, false);
			Joint->SetAngularVelocityDriveSLERP(false);
			Joint->SetLinearPositionDrive(false, false, false);
			Joint->SetLinearVelocityDrive(false, false, false);
		}
	}
}

void ASimAnimalActor::TipWreck(const FVector& Way, float TopSpeed)
{
	const FBox Box = GetWreckBodyBox();
	const double Height = Box.IsValid ? Box.GetSize().Z : 0.0;
	if (Height < 1.0)
	{
		return;
	}
	Body->WakeAllRigidBodies();
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics())
		{
			// Each part by its height: the top goes over, the feet kick back, so it turns about its middle and falls.
			const float Up = static_cast<float>(FMath::Clamp((Instance->GetUnrealWorldTransform().GetLocation().Z - Box.Min.Z) / Height, 0.0, 1.0));
			Instance->AddImpulse(Way * TopSpeed * (Up - WreckTipFeetShare * (1.0f - Up)), true);
		}
	}
	bWreckAsleep = false;
	WreckStillSeconds = 0.0f;
}

void ASimAnimalActor::CollapseWreck()
{
	const FBox Box = GetWreckBodyBox();
	if (!Box.IsValid)
	{
		return;
	}
	++WreckCollapseSteps;
	const double Height = FMath::Max(Box.GetSize().Z, 1.0);
	// Its legs give way: the joints of its lower parts swing further than its physics asset let them (a locked knee
	// bends too), so weight on them folds them instead of being held up by a stiff stance.
	int32 Loosened = 0;
	for (FConstraintInstance* Joint : Body->Constraints)
	{
		const FBodyInstance* Child = Joint ? Body->GetBodyInstance(Joint->ConstraintBone1) : nullptr;
		if (!Child || !Child->IsValidBodyInstance() || (Child->GetUnrealWorldTransform().GetLocation().Z - Box.Min.Z) / Height > WreckLegShare)
		{
			continue;
		}
		if (WreckCollapseSteps >= 2)
		{
			// Still up after a second try (a wide four-legged machine on straight legs balances on them): its leg joints
			// go fully slack.
			Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
			Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
			Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
			++Loosened;
			continue;
		}
		if (Joint->GetAngularSwing1Motion() != EAngularConstraintMotion::ACM_Free)
		{
			Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, FMath::Max(Joint->GetAngularSwing1Motion() == EAngularConstraintMotion::ACM_Limited ? Joint->GetAngularSwing1Limit() : 0.0f, WreckLimpSwingDeg));
		}
		if (Joint->GetAngularSwing2Motion() != EAngularConstraintMotion::ACM_Free)
		{
			Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, FMath::Max(Joint->GetAngularSwing2Motion() == EAngularConstraintMotion::ACM_Limited ? Joint->GetAngularSwing2Limit() : 0.0f, WreckLimpSwingDeg));
		}
		if (Joint->GetAngularTwistMotion() != EAngularConstraintMotion::ACM_Free)
		{
			Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, FMath::Max(Joint->GetAngularTwistMotion() == EAngularConstraintMotion::ACM_Limited ? Joint->GetAngularTwistLimit() : 0.0f, WreckLimpTwistDeg));
		}
		++Loosened;
	}
	// Tipped again, the way it already leans (its upper parts' middle past its lower parts'), harder each time.
	FVector Upper = FVector::ZeroVector;
	FVector Lower = FVector::ZeroVector;
	int32 UpperCount = 0;
	int32 LowerCount = 0;
	for (const FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics())
		{
			const FVector At = Instance->GetUnrealWorldTransform().GetLocation();
			const bool bUpper = (At.Z - Box.Min.Z) / Height > 0.5;
			(bUpper ? Upper : Lower) += At;
			++(bUpper ? UpperCount : LowerCount);
		}
	}
	if (UpperCount > 0 && LowerCount > 0)
	{
		const FVector Lean = (Upper / UpperCount - Lower / LowerCount) * FVector(1.0, 1.0, 0.0);
		if (Lean.Size() > 10.0)
		{
			WreckFallWay = Lean.GetSafeNormal();
		}
	}
	TipWreck(WreckFallWay, WreckTipTopMax * (1.0f + 0.35f * WreckCollapseSteps));
	// A heavy machine's weight holds its feet where they stand (friction), so straight legs never fold: while it is
	// helped down its slab has no grip and the feet slide out (a four-legged machine sinks onto its belly). The grip
	// comes back once it no longer stands (UpdateWreckRagdoll).
	if (WreckFloor)
	{
		if (!WreckSlip)
		{
			WreckSlip = NewObject<UPhysicalMaterial>(this, TEXT("WreckSlip"));
			WreckSlip->Friction = 0.0f;
			WreckSlip->StaticFriction = 0.0f;
			WreckSlip->bOverrideFrictionCombineMode = true;
			WreckSlip->FrictionCombineMode = EFrictionCombineMode::Min;
		}
		WreckFloor->SetPhysMaterialOverride(WreckSlip);
		bWreckSlipping = true;
	}
	// Its feet are pushed out from under it (away from its middle) and its body down onto them, so legs that stood
	// straight fold instead of holding it up.
	const FVector Middle = Box.GetCenter();
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics())
		{
			const FVector At = Instance->GetUnrealWorldTransform().GetLocation();
			const double Up = (At.Z - Box.Min.Z) / Height;
			if (Up < WreckLegShare * 0.5)
			{
				Instance->AddImpulse((At - Middle).GetSafeNormal2D() * WreckSplayFeet * WreckCollapseSteps, true);
			}
			else if (Up > 0.5)
			{
				Instance->AddImpulse(FVector(0.0, 0.0, -WreckSplayFeet * WreckCollapseSteps), true);
			}
		}
	}
	// Still propped up on what is left of its legs (the Disruptor, one leg folded under its hull: PC test of PR 727,
	// 2026-12-24): those legs tear off under its weight and its hull comes down.
	int32 Torn = 0;
	if (WreckCollapseSteps >= WreckTearLegsStep && !WreckChassisBone.IsNone())
	{
		const double PropZ = WreckGroundZ() + WreckPropCm;
		TArray<FName> Props;
		for (const FBodyInstance* Instance : Body->Bodies)
		{
			if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics() && Instance->BodySetup.IsValid() &&
				Instance->GetUnrealWorldTransform().GetLocation().Z < PropZ)
			{
				Props.Add(Instance->BodySetup->BoneName);
			}
		}
		TArray<FName> Tear;
		for (const FConstraintInstance* Joint : Body->Constraints)
		{
			if (!Joint || Joint->IsTerminated() || Joint->GetParentBoneName() != WreckChassisBone)
			{
				continue;
			}
			const FName Hip = Joint->GetChildBoneName();
			if (Props.ContainsByPredicate([this, Hip](const FName& Low) { return Low == Hip || Body->BoneIsChildOf(Low, Hip); }))
			{
				Tear.Add(Hip);
			}
		}
		for (const FName& Hip : Tear)
		{
			Body->BreakConstraint(FVector::ZeroVector, Body->GetBoneLocation(Hip), Hip);
			++Torn;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("WreckCollapse %s step %d after %.1f s: %d leg joints loosened, %d legs torn off, chassis %.0f cm up; %s"),
		Model.Mesh ? *Model.Mesh->GetName() : TEXT("?"), WreckCollapseSteps, WreckRagdollSeconds, Loosened, Torn, GetWreckChassisClearance(), *DescribeWreck());
}

void ASimAnimalActor::PlaceWreckFloor(const USimSubsystem& Bridge, const FVector& Over)
{
	if (!WreckFloor || !Bridge.GetSim())
	{
		return;
	}
	const FVector Here = (Over - Bridge.GetWorldOrigin()) / 100.0;
	const colony::Map& Map = Bridge.GetSim()->map();
	const float X = static_cast<float>(Here.X);
	const float Y = static_cast<float>(Here.Y);
	const FVector SimNormal = FVector((Map.heightAt(X - 1.0f, Y) - Map.heightAt(X + 1.0f, Y)) * 0.5f, (Map.heightAt(X, Y - 1.0f) - Map.heightAt(X, Y + 1.0f)) * 0.5f, 1.0f).GetSafeNormal();
	FVector Ground = Bridge.SimToWorld(X, Y, 0);
	FVector Normal = SimNormal;
	// The ground that is drawn, where it differs from the height map (a floor, a road), not a plant or a crate on it.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WreckGround), false, this);
	const FVector Above(Over.X, Over.Y, Ground.Z);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Above + FVector(0, 0, 150), Above - FVector(0, 0, 300), ECC_Visibility, Params) &&
		!Cast<ASimAnimalActor>(Hit.GetActor()) && FMath::Abs(Hit.ImpactPoint.Z - Ground.Z) < 30.0)
	{
		Ground = Hit.ImpactPoint;
		Normal = Hit.ImpactNormal.Z > 0.7 ? FVector(Hit.ImpactNormal) : SimNormal;
	}
	Ground += Normal * WreckFloorLift;
	const FBox Lying = GetWreckBodyBox();
	const double Wide = FMath::Clamp((Lying.IsValid ? Lying.GetExtent().GetMax() : Body->Bounds.BoxExtent.GetMax()) * 2.0 * WreckFloorWidths / 100.0, 3.0, 40.0);
	WreckFloor->SetWorldScale3D(FVector(Wide, Wide, WreckFloorThickness));
	WreckFloor->SetWorldLocationAndRotation(Ground - Normal * (WreckFloorThickness * 50.0f), FRotationMatrix::MakeFromZ(Normal).ToQuat());
	WreckFloorAnchor = Over;
}

void ASimAnimalActor::UpdateWreckRagdoll(const USimSubsystem& Bridge, float GameDelta)
{
	if (!bWreckRagdoll || !Body->IsSimulatingPhysics())
	{
		return;
	}
	if (GameDelta > 0.0f)
	{
		// The physics' own time: it knows no triple speed, and gets only a part of a very long frame. On the game's clock a
		// machine was helped down before its last push had moved it, and put to sleep before it lay.
		GameDelta = RimPhysics::FrameSeconds(GetWorld()->GetDeltaSeconds());
	}
	WreckRagdollSeconds += GameDelta;
	// Still on its feet a while after it died: its legs give way and it is tipped again (a few times at most).
	const bool bStanding = WreckCollapseSteps < static_cast<int32>(UE_ARRAY_COUNT(WreckCollapseAt)) && IsWreckStillStanding();
	if (bStanding && WreckRagdollSeconds >= WreckCollapseAt[WreckCollapseSteps])
	{
		CollapseWreck();
	}
	if (bWreckSlipping && WreckFloor && (!IsWreckStillStanding() || WreckRagdollSeconds > WreckRestAtLatest - 1.0f))
	{
		WreckFloor->SetPhysMaterialOverride(nullptr);  // down (or out of time): its slab grips again so it lies still
		bWreckSlipping = false;
	}
	if (Body->RigidBodyIsAwake())
	{
		bWreckAsleep = false;
		const FBox Lying = GetWreckBodyBox();
		const FVector Middle = Lying.IsValid ? Lying.GetCenter() : Body->Bounds.Origin;
		if (FVector::DistSquared2D(Middle, WreckFloorAnchor) > WreckFloorFollow * WreckFloorFollow)
		{
			PlaceWreckFloor(Bridge, Middle);  // thrown along by a blast: the slab goes with it
		}
		float Fastest = 0.0f;
		for (const FBodyInstance* Instance : Body->Bodies)
		{
			if (Instance && Instance->IsInstanceSimulatingPhysics())
			{
				Fastest = FMath::Max(Fastest, static_cast<float>(Instance->GetUnrealWorldVelocity().Size()));
			}
		}
		WreckStillSeconds = Fastest < WreckRestSpeed ? WreckStillSeconds + GameDelta : 0.0f;
		// (Never while it still stands and may yet be helped down: a slow topple from balance is still at first.)
		if ((!bStanding && WreckStillSeconds > WreckRestSeconds && WreckRagdollSeconds > WreckRestAfter) || WreckRagdollSeconds > WreckRestAtLatest)
		{
			// Settled: it sleeps, so steel resting on steel doesn't twitch. A shot or a blast wakes it again.
			Body->PutAllRigidBodiesToSleep();
			bWreckAsleep = true;
		}
	}
	else
	{
		bWreckAsleep = true;
	}
}

void ASimAnimalActor::OnWreckRootMoved(USceneComponent* /*Moved*/, EUpdateTransformFlags /*Flags*/, ETeleportType /*Teleport*/)
{
	if (bWreckRagdoll && !bWreckMoveLogged && FVector::Dist(GetActorLocation(), WreckActorAt) > 100.0)
	{
		bWreckMoveLogged = true;
		UE_LOG(LogTemp, Warning, TEXT("WreckMoved %s: actor went from %s to %s while a ragdoll; body at %s"), Model.Mesh ? *Model.Mesh->GetName() : TEXT("?"),
			*WreckActorAt.ToCompactString(), *GetActorLocation().ToCompactString(), *Body->GetComponentLocation().ToCompactString());
	}
}

FBox ASimAnimalActor::GetWreckBodyBox() const
{
	FBox Box(ForceInit);
	if (!bWreckRagdoll || !Body)
	{
		return Box;
	}
	for (const FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics())
		{
			Box += Instance->GetBodyBounds();
		}
	}
	return Box;
}

FString ASimAnimalActor::DescribeWreck() const
{
	if (!Body)
	{
		return TEXT("no body");
	}
	const FBox Bodies = GetWreckBodyBox();
	FBox Bones(ForceInit);
	for (int32 B = 0; B < Body->GetNumBones(); ++B)
	{
		const FName Bone = Body->GetBoneName(B);
		if (!Body->IsBoneHiddenByName(Bone))
		{
			Bones += Body->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
		}
	}
	int32 Simulating = 0;
	for (const FBodyInstance* Instance : Body->Bodies)
	{
		Simulating += Instance && Instance->IsInstanceSimulatingPhysics() ? 1 : 0;
	}
	const FBox Drawn = Body->Bounds.GetBox();
	return FString::Printf(TEXT("comp %s scale %s boundsScale %.2f | drawn box %s..%s | %d/%d bodies box %s..%s | bones box %s..%s | actor %s | slab top %.0f"),
		*Body->GetComponentLocation().ToCompactString(), *Body->GetComponentScale().ToCompactString(), Body->BoundsScale,
		*Drawn.Min.ToCompactString(), *Drawn.Max.ToCompactString(), Simulating, Body->Bodies.Num(),
		Bodies.IsValid ? *Bodies.Min.ToCompactString() : TEXT("-"), Bodies.IsValid ? *Bodies.Max.ToCompactString() : TEXT("-"),
		Bones.IsValid ? *Bones.Min.ToCompactString() : TEXT("-"), Bones.IsValid ? *Bones.Max.ToCompactString() : TEXT("-"),
		*GetActorLocation().ToCompactString(), WreckFloor ? WreckFloor->Bounds.GetBox().Max.Z : -1.0);
}

void ASimAnimalActor::EndWreckRagdoll()
{
	if (!bWreckRagdoll)
	{
		return;
	}
	bWreckRagdoll = false;
	bWreckAsleep = false;
	Root->TransformUpdated.RemoveAll(this);
	// The pose it lies in goes onto a poseable copy at the same place, which the carry (and the set-down fall) moves.
	if (!Posed)
	{
		Posed = NewObject<UPoseableMeshComponent>(this, TEXT("Wreck"));
		Posed->SetupAttachment(Root);
		Posed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Posed->SetGenerateOverlapEvents(false);
		Posed->SetCanEverAffectNavigation(false);
		Posed->bReceivesDecals = true;
		Posed->SetSkinnedAssetAndUpdate(Model.Mesh);
		Posed->RegisterComponent();
	}
	Posed->SetWorldTransform(Body->GetComponentTransform());
	Posed->CopyPoseFromSkeletalComponent(Body);
	for (int32 B = 0; B < Body->GetNumBones(); ++B)
	{
		const FName Bone = Body->GetBoneName(B);
		if (Body->IsBoneHiddenByName(Bone))
		{
			Posed->SetBoneScaleByName(Bone, FVector(0.001), EBoneSpaces::ComponentSpace);
		}
	}
	Posed->SetVisibility(true);
	Body->SetAllBodiesSimulatePhysics(false);
	Body->bBlendPhysics = false;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Body->SetRelativeTransform(WreckBodyRelative);
	Body->SetVisibility(false);
	Body->SetCastShadow(false);
	if (WreckFloor)
	{
		WreckFloor->DestroyComponent();
		WreckFloor = nullptr;
	}
}

bool ASimAnimalActor::UpdateCarcass(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta, bool bTeleported)
{
	const bool bCarried = Now.carriedBy != colony::kNoEntity;
	if (!Now.dead || bCarried)
	{
		if (bCarcass && (bWreckRagdoll || bCarcassFrozen))
		{
			StopCarcassRagdoll();
		}
		// Set down after a carry, it falls limp again.
		bCarcassTried = false;
		bCarcassNoRagdoll = bCarcassNoRagdoll && Now.dead;
		return false;
	}
	if (bCarcassNoRagdoll)
	{
		return false;
	}
	if (!bCarcassTried && bMeshInOtherUnits && Model.bHasDeath && Model.Death)
	{
		// The deer, the doe and the bear: a mesh a centimetre long that its clips blow up a hundred times. The physics asset's joints are made for the
		// small one, so they tear the limp body apart (a doe's leg 77 m off, PR 730). It falls by its own death clip.
		bCarcassNoRagdoll = true;
		return false;
	}
	if (!bCarcassTried)
	{
		bCarcassTried = true;
		const bool bSeenDying = !bTeleported && bPoseSet;
		if (!bSeenDying && Model.bHasDeath && Model.Death)
		{
			// Already dead when first seen (a load): it starts from where its death clip leaves it, so it doesn't drop from
			// standing.
			Body->SetAnimation(Model.Death);
			Body->SetPosition(Model.Death->GetPlayLength(), false);
			Body->TickAnimation(0.0f, false);
			Body->RefreshBoneTransforms();
		}
		bCarcass = true;
		// It slumps a little sideways as it goes, faster when it was running.
		const FVector Way = FRotator(0.0f, Yaw + (FMath::RandBool() ? 90.0f : -90.0f), 0.0f).Vector();
		const FVector Run(Now.vx * colony::kStepsPerRealSecondAt1x * 100.0f, Now.vy * colony::kStepsPerRealSecondAt1x * 100.0f, 0.0f);
		const FVector Push = bSeenDying ? Way * FMath::FRandRange(30.0f, 70.0f) + Run.GetClampedToMaxSize(400.0f) * 0.6f : FVector::ZeroVector;
		if (!StartWreckRagdoll(Bridge, Push))
		{
			bCarcass = false;
			return false;
		}
		const FBox Whole = GetCarcassBoneBox();
		CarcassStartSpan = Whole.IsValid ? Whole.GetSize().GetMax() : 0.0;
	}
	if (bCarcassFrozen)
	{
		return true;  // lies as it settled; the actor isn't moved
	}
	if (!bWreckRagdoll)
	{
		return false;
	}
	if (const ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()); Loose && Loose->HoldsLimp(Body))
	{
		return true;  // driven over: the rule for loose things has it
	}
	UpdateWreckRagdoll(Bridge, GameDelta);
	// Two parts that lie in each other when it goes limp are pushed apart hard; nothing in a falling body moves this fast.
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsInstanceSimulatingPhysics())
		{
			const FVector Speed = Instance->GetUnrealWorldVelocity();
			if (Speed.SizeSquared() > FMath::Square(CarcassPartMaxSpeed))
			{
				Instance->SetLinearVelocity(Speed.GetClampedToMaxSize(CarcassPartMaxSpeed), false);
			}
		}
	}
	// Fallen through the ground (the slab missed it), or a part thrown clear of it: give up the
	// ragdoll, it lies in its dead pose where the sim has it.
	const FBox Bones = GetCarcassBoneBox();
	const double GroundZ = Bridge.SimToWorld(Now.x, Now.y, Now.level).Z;
	const bool bTornApart = Bones.IsValid && CarcassStartSpan > 1.0 && Bones.GetSize().GetMax() > FMath::Max(2.0 * CarcassStartSpan, CarcassStartSpan + 150.0);
	if (Bones.IsValid && (Bones.Max.Z < GroundZ - 30.0 || bTornApart))
	{
		UE_LOG(LogTemp, Warning, TEXT("CarcassFellThrough %s after %.1f s: %s"), Model.Mesh ? *Model.Mesh->GetName() : TEXT("?"), WreckRagdollSeconds, *DescribeWreck());
		StopCarcassRagdoll();
		bCarcassNoRagdoll = true;
		return false;
	}
	if (bWreckAsleep || WreckRagdollSeconds > CarcassFreezeAtLatest)
	{
		FreezeCarcass();
	}
	return true;
}

void ASimAnimalActor::FreezeCarcass()
{
	// The pose stays as it is drawn now: no more skeleton updates, so switching the bodies off can't snap it back to the clip.
	Body->bNoSkeletonUpdate = true;
	Body->SetAllBodiesSimulatePhysics(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Root->TransformUpdated.RemoveAll(this);
	bWreckRagdoll = false;
	bWreckAsleep = true;
	bCarcassFrozen = true;
	CarcassFrozenBox = GetCarcassBoneBox();
	if (WreckFloor)
	{
		WreckFloor->DestroyComponent();
		WreckFloor = nullptr;
	}
	UE_LOG(LogTemp, Display, TEXT("CarcassFrozen %s after %.1f s: bones %s..%s"), Model.Mesh ? *Model.Mesh->GetName() : TEXT("?"), WreckRagdollSeconds,
		CarcassFrozenBox.IsValid ? *CarcassFrozenBox.Min.ToCompactString() : TEXT("-"), CarcassFrozenBox.IsValid ? *CarcassFrozenBox.Max.ToCompactString() : TEXT("-"));
}

void ASimAnimalActor::ThawCarcass()
{
	if (!bCarcassFrozen || !Body)
	{
		return;
	}
	bCarcassFrozen = false;
	Body->bNoSkeletonUpdate = false;
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.0f);
	Body->bBlendPhysics = true;
	Body->PutAllRigidBodiesToSleep();
	bWreckRagdoll = true;
	bWreckAsleep = false;
}

FBox ASimAnimalActor::GetCarcassBoneBox() const
{
	FBox Box(ForceInit);
	for (int32 B = 0; Body && B < Body->GetNumBones(); ++B)
	{
		const FName Bone = Body->GetBoneName(B);
		if (!Body->IsBoneHiddenByName(Bone))
		{
			Box += Body->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
		}
	}
	return Box;
}

void ASimAnimalActor::StopCarcassRagdoll()
{
	bCarcassFrozen = false;
	Body->bNoSkeletonUpdate = Detail == ESimAnimalDetail::Far || Detail == ESimAnimalDetail::Hidden;
	bWreckRagdoll = false;
	bWreckAsleep = false;
	bCarcass = false;
	Root->TransformUpdated.RemoveAll(this);
	Body->SetAllBodiesSimulatePhysics(false);
	Body->bBlendPhysics = false;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Body->SetRelativeTransform(WreckBodyRelative);
	Body->bPauseAnims = false;
	if (WreckFloor)
	{
		WreckFloor->DestroyComponent();
		WreckFloor = nullptr;
	}
}

bool ASimAnimalActor::PetSits(float Seconds)
{
	if (Pose != ESimAnimalPose::Sit && Pose != ESimAnimalPose::Idle)
	{
		// It just came to a stop (or woke, or was petted): it stands first.
		bPetSitting = false;
		PetSitLeft = FMath::FRandRange(1.5f, 5.0f);
	}
	PetSitLeft -= Seconds;
	if (PetSitLeft <= 0.0f)
	{
		bPetSitting = !bPetSitting;
		PetSitLeft = bPetSitting ? FMath::FRandRange(8.0f, 25.0f) : FMath::FRandRange(4.0f, 12.0f);
	}
	return bPetSitting;
}

UAnimSequence* ASimAnimalActor::ExtraClip(const TCHAR* ClipRole) const
{
	const TObjectPtr<UAnimSequence>* Found = Model.Extra.Find(FName(ClipRole));
	return Found ? Found->Get() : nullptr;
}

float ASimAnimalActor::GallopFrom() const
{
	// A worker machine changes from its walk to its run half way between the two; the rest at a fixed speed, but none shows a
	// fast run in slow motion (tools/animal_paces.py lists what each large animal shows).
	return ExtraClip(TEXT("Work")) ? FMath::Sqrt(Model.WalkClipSpeed * Model.GallopClipSpeed) * DrawScale
								   : FMath::Max(Model.GallopFrom, AnimalSlowestRun * Model.GallopClipSpeed) * YoungStride;
}

void ASimAnimalActor::UpdateAnimalMoments(const colony::ThingView& Now, const colony::ThingView* Since, float Moving, float GameDelta)
{
	if (GameDelta <= 0.0f || Model.Extra.IsEmpty() || !bPoseSet || Now.dead || Now.meleePhase == colony::MeleePhase::Windup)
	{
		return;
	}
	const auto InMode = [&Now](colony::AnimalMode Mode) { return Now.animalMode == static_cast<int>(Mode); };
	if (bOneShot && ((AnimalPoseYields(Pose) && Moving > AnimalYieldSpeed) || (Pose == ESimAnimalPose::Look && !InMode(colony::AnimalMode::Idle))))
	{
		bOneShot = false;  // off it goes: a roar, a flinch or getting up doesn't slide along the ground
		return;
	}
	if (Moving > AnimalStandingSpeed)
	{
		return;
	}
	const bool bLies = Now.asleep || Now.downed || InMode(colony::AnimalMode::Rest);
	if (bLies != AnimalPoseLies(Pose) && ExtraClip(TEXT("LieDown")) && ExtraClip(TEXT("WakeUp")))
	{
		PlayRole(bLies ? TEXT("LieDown") : TEXT("WakeUp"), bLies ? ESimAnimalPose::LieDown : ESimAnimalPose::WakeUp);
		return;
	}
	if (InMode(colony::AnimalMode::Roar) && Since && Since->animalMode != Now.animalMode)
	{
		PlayRole(TEXT("Roar"), ESimAnimalPose::Roar);
		return;
	}
	// Standing about with nobody on its back: now and then it sniffs the ground or calls.
	if (Pose != ESimAnimalPose::Idle || !InMode(colony::AnimalMode::Idle) || Now.mountedBy != colony::kNoEntity || Now.fightTarget != colony::kNoEntity)
	{
		return;
	}
	LookIn -= GameDelta;
	if (LookIn <= 0.0f)
	{
		const bool bFirst = LookIn < 0.0f && LookIn + GameDelta <= 0.0f;  // just placed: not the whole herd at once
		LookIn = FMath::FRandRange(12.0f, 40.0f);
		if (!bFirst && !PlayRole(FMath::RandBool() ? TEXT("Sniff") : TEXT("Call"), ESimAnimalPose::Look))
		{
			LookIn = 1000.0f;  // a model with neither
		}
	}
}

bool ASimAnimalActor::PlayRole(const TCHAR* ClipRole, ESimAnimalPose As)
{
	UAnimSequence* Clip = ExtraClip(ClipRole);
	if (!Clip)
	{
		return false;
	}
	StrikeAtClip = -1.0f;
	PlayOneShot(Clip, As);
	return true;
}

void ASimAnimalActor::PlayCueAt(const FString& Cue, FName Bone)
{
	USoundSubsystem* Sounds = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;
	if (!Sounds || Cue.IsEmpty())
	{
		return;
	}
	FVector At = GetActorLocation() + FVector(0.0, 0.0, 80.0);
	if (!Bone.IsNone() && Body && Body->GetBoneIndex(Bone) != INDEX_NONE)
	{
		At = Body->GetSocketLocation(Bone);
	}
	Sounds->PlayCue(Cue, At);
}

void ASimAnimalActor::PlayMechCue(const TCHAR* State, FName Bone)
{
	if (const FString* Cue = Model.Sounds.State(State))
	{
		PlayCueAt(*Cue, Bone);
	}
}

void ASimAnimalActor::UpdateClipSounds()
{
	UAnimSingleNodeInstance* Single = Body ? Body->GetSingleNodeInstance() : nullptr;
	const UAnimSequence* Clip = Single ? Cast<UAnimSequence>(Single->GetCurrentAsset()) : nullptr;
	if (!Clip)
	{
		SoundClip = nullptr;
		return;
	}
	const float At = Single->GetCurrentTime();
	if (Clip != SoundClip)
	{
		// A new clip: its sounds from its start (a loop picked up part way through, from where it is).
		SoundClip = Clip;
		SoundClipTime = At > 0.05f ? At : -0.001f;
	}
	const FName* PlayingRole = RoleOfClip.Find(Clip);
	const TArray<FSimMechClipSound>* Events = PlayingRole ? Model.Sounds.ByRole.Find(*PlayingRole) : nullptr;
	if (Events)
	{
		const float Length = Clip->GetPlayLength();
		const auto Between = [&](float From, float To)
		{
			for (const FSimMechClipSound& E : *Events)
			{
				if (E.Time > From && E.Time <= To)
				{
					PlayCueAt(E.Cue, E.Bone);
				}
			}
		};
		if (At + 1.0e-3f < SoundClipTime)
		{
			// The loop came round: the rest of the last lap, then the start of this one.
			Between(SoundClipTime, Length + 1.0f);
			Between(-0.001f, At);
		}
		else
		{
			Between(SoundClipTime, At);
		}
	}
	SoundClipTime = At;
}

namespace
{
	/** The Astra machines' state loops (UpdateMechLoops), by their key in assets/mech_sounds.json `states`. */
	enum class EMechLoop : uint32
	{
		Idle,
		Stunned,
		Dome,
		Sparks,
		Leak,
		Fire,
		Hack,
		Interference,
	};
	const TCHAR* const MechLoopStates[] = {TEXT("idleLoop"), TEXT("stunned"), TEXT("domeLoop"), TEXT("sparks"), TEXT("leak"), TEXT("fire"),
		TEXT("hackLoop"), TEXT("interference")};
	uint64 MechLoopKey(colony::Entity Thing, EMechLoop Loop)
	{
		return 0x3EC0000000000000ULL ^ (static_cast<uint64>(Loop) << 40) ^ static_cast<uint64>(static_cast<uint32>(Thing));
	}
}

void ASimAnimalActor::UpdateMechLoops(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Location)
{
	MechLoopsWanted = 0;
	if (Now.dead || Now.downed || Model.Sounds.States.IsEmpty())
	{
		return;
	}
	// What the machine sounds like now, from the sim's view of it.
	const float Severity = Now.wholeHealth >= MachineHurtFxBelow ? 0.0f : 1.0f - FMath::Clamp(Now.wholeHealth / MachineHurtFxBelow, 0.0f, 1.0f);
	float Gain[UE_ARRAY_COUNT(MechLoopStates)] = {};
	const bool bAwake = !Now.stunned && !Now.clusterAsleep;
	Gain[static_cast<uint32>(EMechLoop::Idle)] = bAwake ? 1.0f : 0.0f;
	Gain[static_cast<uint32>(EMechLoop::Stunned)] = Now.stunned ? 1.0f : 0.0f;
	Gain[static_cast<uint32>(EMechLoop::Dome)] = Now.domeUp && Now.domeRadius > 0.0f ? 1.0f : 0.0f;
	// Sparks from the first hurt on, louder the worse (a downed machine is a wreck: UpdateWreck, its own crash and blast).
	Gain[static_cast<uint32>(EMechLoop::Sparks)] = Severity > 0.0f ? FMath::Lerp(0.5f, 1.0f, Severity) : 0.0f;
	Gain[static_cast<uint32>(EMechLoop::Leak)] = Severity > MachineHurtLeakFrom ? 0.8f : 0.0f;
	Gain[static_cast<uint32>(EMechLoop::Fire)] = Severity > MachineHurtFireFrom ? 1.0f : 0.0f;
	const bool bHacking = bAwake && Now.hackTarget != colony::kNoEntity;
	Gain[static_cast<uint32>(EMechLoop::Hack)] = bHacking ? 1.0f : 0.0f;
	Gain[static_cast<uint32>(EMechLoop::Interference)] = bHacking ? 1.0f : 0.0f;

	USoundSubsystem* Sounds = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;
	for (uint32 I = 0; I < UE_ARRAY_COUNT(MechLoopStates); ++I)
	{
		const FString* Cue = Model.Sounds.State(MechLoopStates[I]);
		if (Gain[I] <= 0.0f || !Cue || Cue->IsEmpty())
		{
			continue;
		}
		MechLoopsWanted |= 1u << I;
		// The static plays on the machine being hacked (its brief: "played on nearby electronics"), the rest on this one.
		FVector At = Location + FVector(0.0, 0.0, 120.0);
		if (static_cast<EMechLoop>(I) == EMechLoop::Interference)
		{
			if (!Bridge.GetBlendedLocation(Now.hackTarget, At))
			{
				continue;
			}
			At.Z += 100.0;
		}
		if (Sounds && FVector::DistSquared(At, Sounds->GetEars()) < FMath::Square(MechLoopHearCm))
		{
			Sounds->HoldLoop(*Cue, MechLoopKey(Thing, static_cast<EMechLoop>(I)), At, Gain[I]);
		}
	}
}

void ASimAnimalActor::UpdateMechWarfare(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Since,
	const FVector& Location, float DeltaTime)
{
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Now.dead || Now.downed)
	{
		return;
	}
	// The energy dome round the machine, where and as big as the sim's.
	if (UFieldBubbleSubsystem* Bubbles = GetWorld()->GetSubsystem<UFieldBubbleSubsystem>(); Bubbles && Now.domeRadius > 0.0f)
	{
		Bubbles->Hold(Now.id, Location, Now.domeRadius, Now.domeUp, Now.domeFill, FieldBubbleShared::Blue);
	}
	// The hack beam while it holds its target: arcs strung from the dish to it, renewed several times a second.
	if (Fx && Now.hackTarget != colony::kNoEntity)
	{
		HackFxIn -= DeltaTime;
		FVector To;
		if (HackFxIn <= 0.0f && Bridge.GetBlendedLocation(Now.hackTarget, To))
		{
			FVector From = Location + FVector(0.0, 0.0, 250.0);
			for (const TCHAR* Bone : {TEXT("Fx_HackBeam"), TEXT("Muzzle")})
			{
				if (Body && Body->GetBoneIndex(Bone) != INDEX_NONE)
				{
					From = Body->GetSocketLocation(Bone);
					break;
				}
			}
			To.Z += 90.0;
			const FVector Span = To - From;
			const float Size = 120.0f;
			Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, From + Span * 0.5, Size, 0.2f, FLinearColor(0.4f, 1.0f, 0.6f), 2.5f,
				Span.GetSafeNormal(), FMath::Max(1.0f, static_cast<float>(Span.Size()) / Size));
			HackFxIn = 0.12f;
		}
	}
	// A shot that takes seconds to wind up (the furnace's cannon): the glow in the mouth grows, arcs run into it, and the
	// ground it is aimed at begins to shimmer, so whoever stands there can see it coming and walk off.
	if (Fx && Now.mechMove == "Cannon_Charge" && Now.mechMoveSteps < kMechCannonSteps)
	{
		const float Built = FMath::Clamp(static_cast<float>(Now.mechMoveSteps) / static_cast<float>(kMechCannonSteps), 0.0f, 1.0f);
		MoveFxIn -= DeltaTime;
		if (MoveFxIn <= 0.0f)
		{
			MoveFxIn = FMath::Lerp(0.30f, 0.10f, Built);
			const FName Mouth(TEXT("Fx_Cannon"));
			const FVector From = Body && Body->GetBoneIndex(Mouth) != INDEX_NONE ? Body->GetSocketLocation(Mouth) : Location + FVector(0.0, 0.0, 190.0);
			const FLinearColor Sun(1.0f, 0.5f, 0.16f);
			Fx->SpawnFx(UBlastFxSubsystem::EFx::PlasmaImpact, From, FMath::Lerp(50.0f, 230.0f, Built), 0.45f, Sun, 1.0f + 4.0f * Built);
			if (Built > 0.25f)
			{
				Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, From, 120.0f + 160.0f * Built, 0.2f, Sun, 1.5f + 1.5f * Built);
			}
			const FVector Aim = Bridge.SimToWorld(Now.mechMoveX, Now.mechMoveY, 0);
			Fx->SpawnFx(UBlastFxSubsystem::EFx::MagneticField, Aim + FVector(0.0, 0.0, 30.0), 300.0f + 500.0f * Built, 0.6f, FLinearColor(1.0f, 0.4f, 0.15f), 0.3f + 0.7f * Built);
		}
	}
	// Dead machines being called back to their feet: threads of red light from its raised hand to the place.
	else if (Fx && Now.mechMove == "Raise")
	{
		MoveFxIn -= DeltaTime;
		if (MoveFxIn <= 0.0f)
		{
			MoveFxIn = 0.14f;
			const FName Hand(TEXT("Fx_Hand"));
			const FVector From = Body && Body->GetBoneIndex(Hand) != INDEX_NONE ? Body->GetSocketLocation(Hand) : Location + FVector(0.0, 0.0, 260.0);
			const FVector To = Bridge.SimToWorld(Now.mechMoveX, Now.mechMoveY, 0) + FVector(0.0, 0.0, 40.0);
			const FVector Span = To - From;
			Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, From + Span * 0.5, 100.0f, 0.22f, FLinearColor(1.0f, 0.25f, 0.2f), 2.0f, Span.GetSafeNormal(),
				FMath::Max(1.0f, static_cast<float>(Span.Size()) / 100.0f));
			Fx->SpawnFx(UBlastFxSubsystem::EFx::PlasmaImpact, From, 70.0f, 0.3f, FLinearColor(1.0f, 0.2f, 0.15f), 2.0f);
		}
	}
	if (!Since)
	{
		return;
	}
	const bool bBusy = bOneShot && (Pose == ESimAnimalPose::Attack || Pose == ESimAnimalPose::Shoot);
	// The disruptor's EMP: its pulse clip (the Shoot role) as the sim pulses (its wait jumps back up).
	if (Now.pulseWait > Since->pulseWait + 1 && Model.Shoot)
	{
		StrikeAtClip = -1.0f;
		PlayOneShot(Model.Shoot, ESimAnimalPose::Shoot);
	}
	// A hack locking on: the beam clip.
	else if (Now.hackTarget != colony::kNoEntity && Now.hackTarget != Since->hackTarget && !bBusy)
	{
		PlayRole(TEXT("Hack_Beam"), ESimAnimalPose::Shoot);
	}
	// The dome going down and coming back: the projector's break and raise.
	else if (Now.domeRadius > 0.0f && Since->domeUp != Now.domeUp && !bBusy)
	{
		if (Now.domeUp)
		{
			if (!PlayRole(TEXT("Shield_Raise"), ESimAnimalPose::Hit))
			{
				PlayRole(TEXT("Shield_Deploy"), ESimAnimalPose::Hit);
			}
		}
		else if (!Now.stunned)
		{
			if (!PlayRole(TEXT("Shield_Break"), ESimAnimalPose::Hit))
			{
				PlayRole(TEXT("Shield_Retract"), ESimAnimalPose::Hit);
			}
		}
	}
	// Shut down by an EMP or a hack: a short circuit as it drops; coming back, its reboot.
	if (Now.stunned && !Since->stunned)
	{
		bOneShot = false;  // whatever it was doing stops
		PlayMechCue(TEXT("shortCircuit"));
	}
	else if (!Now.stunned && Since->stunned)
	{
		if (!PlayRole(TEXT("Stunned_Recover"), ESimAnimalPose::Hit))
		{
			PlayMechCue(TEXT("reboot"));
		}
	}
	if (Since->clusterAsleep && !Now.clusterAsleep && !Now.stunned && !PlayRole(TEXT("Stunned_Recover"), ESimAnimalPose::Hit))
	{
		PlayMechCue(TEXT("reboot"));  // its cluster woke
	}
	// It finds something to fight: its aggro (the clip carries its own roar at its first frame).
	else if (Now.fightTarget != colony::kNoEntity && Since->fightTarget == colony::kNoEntity && !bOneShot && !Now.stunned)
	{
		if (!PlayRole(TEXT("Aggro"), ESimAnimalPose::Hit))
		{
			PlayMechCue(TEXT("aggro"));
		}
	}
}
