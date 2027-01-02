#include "PawnActor.h"

#include "AbilitySubsystem.h"
#include "Components/PointLightComponent.h"
#include "RootsSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellSubsystem.h"
#include "ExecutionSubsystem.h"
#include "FightSubsystem.h"
#include "FrostSubsystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BodyInstance.h"
#include "WaterDraw.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/MorphTarget.h"
#include "Animation/PoseSnapshot.h"
#include "Retargeter/IKRetargeter.h"
#include "CreatorPeople.h"
#include "LifelikePeople.h"
#include "CrowdTiming.h"
#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BodyTubes.h"
#include "FaceHold.h"
#include "SmokingSubsystem.h"
#include "MakeHumanAnimInstance.h"
#include "MakeHumanArt.h"
#include "MetaHumanEyes.h"
#include "MartialSubsystem.h"
#include "GarmentCoverData.h"
#include "ColonySim/GarmentBends.h"
#include "PawnLipSync.h"
#include "AnimationRuntime.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/DecalComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "GroomAsset.h"
#include "HAL/IConsoleManager.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Crc.h"
#include "PhysicsEngine/PhysicsAsset.h"

#include "PawnExpressions.h"
#include "PawnEyes.h"
#include "PawnFaces.h"
#include "PawnLooks.h"
#include "PawnSubsystem.h"
#include "PhysicsClock.h"
#include "RideDraw.h"
#include "SlowTime.h"
#include "AircraftSubsystem.h"
#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "LooseSubsystem.h"
#include "RestraintSubsystem.h"
#include "SimSubsystem.h"
#include "StrandHair.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Exhale.h"
#include "ColonySim/Health.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/PoolMoves.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WorkMotions.h"

namespace
{
	/** cm each further garment of a several-garment cut sits out from the one under it (ApplyGarments). */
	constexpr float PawnCutLayerPuff = 0.7f;
}

namespace
{
	/** The instance of Montage that shows most on Anim (defined further down). */
	const FAnimMontageInstance* PawnMontageShown(const UAnimInstance* Anim, const TWeakObjectPtr<UAnimMontage>& Montage);

	/** The everyday motion the snapshot has this pawn in (Snapshot::motions), or null. */
	const colony::MotionView* PawnMotionView(const USimSubsystem& Bridge, const colony::ThingView& Now)
	{
		const std::vector<colony::MotionView>& Motions = Bridge.GetCurrentSnapshot().motions;
		return Now.motion >= 0 && static_cast<size_t>(Now.motion) < Motions.size() ? &Motions[static_cast<size_t>(Now.motion)] : nullptr;
	}

	/** On its way in or out of a pool by one of the recorded moves (docs/design/pools.md "In and out"). */
	bool PawnOverPoolEdge(const colony::ThingView& Now) { return colony::swimIsMove(static_cast<colony::SwimStroke>(Now.swimStroke)); }

	colony::arm::V3 PawnFitV(const FVector& V) { return colony::arm::V3{V.X, V.Y, V.Z}; }
	FVector PawnFitF(const colony::arm::V3& V) { return FVector(V.x, V.y, V.z); }

	/** True while the sim shows this pawn kissing its partner (the Kiss interaction, docs/design/lovin.md "Kisses"). */
	bool PawnIsKissing(const USimSubsystem& Bridge, const colony::ThingView& Now)
	{
		return Now.talkDef.valid() && Now.talkSecondsLeft > 0 && Now.talkWith != colony::kNoEntity && Bridge.GetDefs() &&
			Bridge.GetDefs()->get(Now.talkDef).defName() == "Kiss";
	}

	// Landings (sneed 2026-12-14: "landing its janky ... the landing roll is really bad"; numbers ours, RimWorld has none).
	TAutoConsoleVariable<float> GPawnLandBlendIn(TEXT("Pawns.LandBlendIn"), 0.15f,
		TEXT("Seconds a fall's landing (the roll, the crouch) blends in from the falling pose (0.08 before 2026-12-14)."));
	TAutoConsoleVariable<float> GPawnTraverseEaseOut(TEXT("Pawns.TraverseEaseOut"), 0.12f,
		TEXT("Seconds (time constant) a parkour move's leftover warp eases out over at its end (0.06 before 2026-12-14)."));
	TAutoConsoleVariable<float> GPawnKissGapCm(TEXT("Pawns.KissGapCm"), 17.0f,
		TEXT("Centimetres between the two head centres when a kiss meets (docs/design/lovin.md \"Kisses\")."), ECVF_Default);

	TAutoConsoleVariable<int32> GPawnLiveFace(TEXT("Pawns.LiveFace"), 1,
		TEXT("1 plays facial capture on MakeHuman faces near the camera (docs/design/faces-mocap.md), 0 still faces."), ECVF_Default);
	TAutoConsoleVariable<float> GPawnLiveFaceMetres(TEXT("Pawns.LiveFaceMetres"), 15.0f,
		TEXT("How near the camera (metres) a face plays its facial capture."), ECVF_Default);
	TAutoConsoleVariable<float> GPawnSmoothOutlineMetres(TEXT("Pawns.SmoothOutlineMetres"), 7.0f,
		TEXT("How near the camera (metres) a body is drawn with its rounder outline (docs/design/body-builds.md); 0 never."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnLipSync(TEXT("Pawns.LipSync"), 1,
		TEXT("1 moves a pawn's mouth with whatever voice clip it plays (docs/design/faces-mocap.md \"Lip sync\"), 0 off."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnSkin4K(TEXT("Pawns.Skin4K"), 1,
		TEXT("1: MakeHuman people wear their 4K skin (the creator's) instead of the mesh's own 2K one (on the next look change)."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnsHairCards(
		TEXT("Pawns.HairCards"), 1, TEXT("1 draws hair cards on pawns away from full detail (their strands only show at full detail), 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnsTurnFeetInSwing(
		TEXT("Pawns.TurnFeetInSwing"), 1, TEXT("1 lets the feet turn with the body through a melee swing (no spine twist when turning mid-swing), 0 keeps them planted."), ECVF_Default);

	// How fast a pawn turns to face where it walks, degrees per second at 1x.
	/** Crouched (C): up to this ground speed (cm/s) the crouched idle and walks play; faster keeps the gait's own legs. */
	constexpr float PawnCrouchWalkMaxSpeed = 260.0f;
	constexpr float PawnTurnRate = 720.0f;
	// The most time (seconds at 1x) one frame's turn may take; a longer frame (a hitch) finishes the turn over the next few.
	constexpr float PawnTurnMaxStep = 1.0f / 20.0f;
	// Slower than this (cm/s) a pawn keeps facing the way it faced.
	constexpr float PawnTurnSpeed = 30.0f;
	// Farther than this in one frame is a jump (spawn, load), not a walk.
	constexpr float PawnTeleportDistance = 300.0f;
	// How fast a body grows into a suit or back (1/s): there in about half a second.
	constexpr float PawnSuitGrowRate = 8.0f;
	// The action animation: blend in, hold, blend out (seconds at 1x).
	constexpr float PawnActionBlendIn = 0.25f;
	constexpr float PawnActionHold = 0.35f;
	constexpr float PawnActionBlendOut = 0.35f;
	// Faster than this (cm/s) a body doesn't crouch to a short action, and one crouched stands up: its feet would slide.
	constexpr float PawnActionMaxSpeed = 40.0f;
	// Where horns grow, in the MetaHuman's mesh space (cm; +Y forward, +Z up): the top of the
	// forehead, measured on Kellan's head (its mesh spans z 135 to 173, y -10 to 14).
	constexpr float PawnHornForward = 6.5f;
	constexpr float PawnHornUp = 166.0f;
	// Horns lean outwards by this much (degrees).
	constexpr float PawnHornTilt = 22.0f;
	// The horn mesh is 1 cm long with a 0.1 cm base radius (the PawnLooks commandlet makes it).
	constexpr float PawnHornMeshRadius = 0.1f;
	// A hit leans the pawn this far at most (degrees).
	constexpr float PawnHitLeanDegrees = 14.0f;
	// A ragdoll's floor: a slab this many metres across and thick, its top at the ground. It follows the body (moved under
	// its hips once they are PawnRagdollFloorFollow cm off the slab's middle), so a body a blast threw lands on the ground
	// where it lands, not on a flat slab laid where it fell (sneed 2026-11-30: bodies jittered through the ground or were
	// forced into it after big blasts). Small, so it doesn't reach under other bodies lying on other ground.
	constexpr float PawnRagdollFloorSize = 4.0f;
	constexpr double PawnRagdollFloorFollow = 50.0;
	constexpr float PawnRagdollFloorThickness = 0.5f;
	/** cm the ragdoll's floor sits above the drawn ground (the flesh outside the physics shapes). */
	constexpr float PawnRagdollFloorLift = 4.0f;
	const TCHAR* const PawnRagdollPhysicsAssetPath = TEXT("/Game/Characters/UEFN_Mannequin/Rigs/PA_UEFN_Mannequin.PA_UEFN_Mannequin");
	const TCHAR* const PawnCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	// The mannequin faces +Y in its own space.
	const FRotator PawnBodyRelativeRotation(0.0, -90.0, 0.0);
	// A clip the sim moves the body along (docs/design/body-motion.md): blended in short (its blow is timed to the
	// sim's step), a little longer from a clip still playing (the next swing, a stagger on a stagger: 0.08 s was a
	// visible snap), out over 0.25 s. Blending never shifts the clip's moment, only how much of it shows.
	const float PawnMotionBlendIn = 0.15f;  // 0.1 popped into a sword blow from walking (sneed 2026-11-27: "jars suddenly")
	const float PawnMotionFollowBlendIn = 0.16f;
	const float PawnMotionCarryOnBlendIn = 0.08f;  // the next stretch of the same animation: the poses already meet
	const float PawnMotionFlowBlendIn = 0.24f;     // another animation's blow: flows over the sim's stringBlendSteps (6) and a bit
	const float PawnMotionBlendOut = 0.25f;
	// A blow with nothing after it settles back into the stance slowly, the clip playing on through its own follow-through
	// as it fades (sneed 2026-12-03: "if I do the 3rd combo, at the end it jars me back instantly to a reset position ...
	// it must be consistent throughout the game"): every weapon's attack clips.
	const float PawnMotionAttackSettle = 0.6f;
	// A struck body straightens up slowly, the recorded reaction playing on as it fades (its stun is over long before:
	// anything it does next takes over at once). 0.25 s snapped it upright after a third of a second.
	const float PawnMotionReactSettle = 0.5f;
	// A react to a hit (upper body): blended in over 0.12 s, out over 0.3 s, and not restarted within 0.35 s.
	const float PawnHitClipBlendIn = 0.12f;
	const float PawnHitClipBlendOut = 0.3f;
	const float PawnHitClipMinGap = 0.35f;
	// The facing drawn: a damped spring onto the sim's facing, PawnDrawnYawRate radians a second, at most
	// PawnDrawnYawMaxLag degrees behind.
	const float PawnDrawnYawRate = 20.0f;
	const float PawnDrawnYawMaxLag = 30.0f;

	/** A clip or a push the sim is carrying the body along (walking waits); false for the player's own swings, which
	 *  leave the feet to the keys (docs/design/body-motion.md "Upper-body clips"). */
	bool PawnMotionHolds(const colony::ThingView& View)
	{
		// A finisher holds the body where it knelt too (sneed 2026-11-20).
		return ((View.motionClip.valid() || View.motionPush) && !View.motionFreeFeet) || View.meleeFinisher != 0 || View.executing != colony::kNoEntity;
	}
	// Which way somebody the flight spell holds up faces (docs/design/abilities.md "Flight"); false: as it was, or as its fight has it.
	bool PawnFloatFacing(const UWorld* World, colony::Entity Thing, const colony::ThingView& Now, const FVector& Going, float& OutYaw)
	{
		const USpellSubsystem* Spells = World ? World->GetSubsystem<USpellSubsystem>() : nullptr;
		if (Spells && Spells->GetFacing(Thing, OutYaw))
		{
			return true;
		}
		if (Now.focusTarget != colony::kNoEntity || Now.fighting || Going.Size2D() < 60.0)
		{
			return false;
		}
		const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
		const AProtagonistPawn* Player = Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == Thing ? Protagonist->GetBody() : nullptr;
		OutYaw = Player ? Player->GetYaw() : static_cast<float>(Going.Rotation().Yaw);
		return true;
	}
	// The player's own colonist aiming a gun (held right mouse, or shooting from the hip) in third person.
	bool PawnAimsThirdPerson(const UWorld* World, colony::Entity Thing, const colony::ThingView& Now)
	{
		const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
		const AProtagonistPawn* Player = Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == Thing ? Protagonist->GetBody() : nullptr;
		// Also while a shot waits for the body to turn to it, or a bow is drawn (sneed 2026-12-03: never shooting facing away).
		const UFightSubsystem* TurnFight = World ? World->GetSubsystem<UFightSubsystem>() : nullptr;
		return Player && !Player->IsFirstPerson() && !Now.downed && Now.rollPhase == 0 && Player->HasGunDrawn() &&
			(Player->GetAimBlend() > 0.05f || Now.refillLeft > 0 || (Now.magazineSize > 0 && Now.shotReadyIn > 0 && !Now.reloading) || (TurnFight && TurnFight->IsTurningToShoot()));
	}
	// The hit layer (docs/design/body-health.md part E). A leg limps from 85% health down, fully at 35% and less.
	constexpr float PawnLimpFrom = 0.85f;
	constexpr float PawnLimpFull = 0.35f;
	// The hurt legs are looked up this often (real seconds).
	constexpr float PawnHurtInterval = 0.3f;
	// The crawl: the clips' folder, the blend, and the speed (cm/s) a clip that stays in place is taken to crawl at.
	const TCHAR* const PawnCrawlFolder = TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Crawling");
	constexpr float PawnCrawlBlend = 0.3f;
	constexpr float PawnCrawlDefaultSpeed = 40.0f;
	// Slower than this (cm/s) a crawling pawn lies still (and keeps facing the way it faced).
	constexpr float PawnCrawlStill = 4.0f;
	// Turning, a crawler's hands travel round its hips this far out (cm, at height 1): the clip plays to that path.
	constexpr float PawnCrawlTurnReach = 35.0f;
	/** Which way a pawn working with its mind or casting a spell faces. */
	bool PawnMindFacing(const UWorld* World, colony::Entity Thing, float& OutYaw)
	{
		const UAbilitySubsystem* Abilities = World ? World->GetSubsystem<UAbilitySubsystem>() : nullptr;
		const USpellSubsystem* Spells = World ? World->GetSubsystem<USpellSubsystem>() : nullptr;
		return (Abilities && Abilities->GetFacing(Thing, OutYaw)) || (Spells && Spells->GetFacing(Thing, OutYaw));
	}

	/** The player's body when this pawn is the colonist it drives, aiming a gun (not rolling, climbing or down). */
	const AProtagonistPawn* PawnAimingPlayer(const UWorld* World, colony::Entity Thing, const colony::ThingView& View)
	{
		const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
		if (!Protagonist || !Protagonist->IsDirectMode() || Protagonist->GetControlled() != Thing || View.rollPhase != 0 ||
			View.downed || View.climb > 0.0f)
		{
			return nullptr;
		}
		const AProtagonistPawn* Player = Protagonist->GetBody();
		// Free hand mode's first-person view too: the body faces where the eyes look, or the view is inside a shoulder.
		return Player && ((Player->GetAimBlend() > 0.01f && Player->HasGunDrawn()) || Player->IsFreeHandView() || Player->IsFirstPerson()) && !Player->IsClimbing() ? Player : nullptr;
	}
}

ASimPawnActor::ASimPawnActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	// The mannequin faces +Y in its own space.
	Body->SetRelativeRotation(PawnBodyRelativeRotation);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	Body->bReceivesDecals = true;  // wound decals (docs/design/fights.md)
	Body->SetAnimInstanceClass(USimPawnAnimInstance::StaticClass());
}

void ASimPawnActor::Setup(USimPawnSubsystem& Pawns, colony::Entity InThing, float InCruiseSpeed, bool bMetaHuman)
{
	Thing = InThing;
	CruiseSpeed = InCruiseSpeed;
	Body->SetSkeletalMesh(Pawns.GetBodyMesh());
	Body->SetAnimInstanceClass(USimPawnAnimInstance::StaticClass());
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		Anim->SetAssets(Pawns.GetDatabases(), Pawns.GetIdleLoops(), Pawns.GetIdleFeet(), Pawns.GetWalkLoop(), Pawns.GetWalkLoopSpeed(),
			Pawns.GetRunLoop(), Pawns.GetRunLoopSpeed());
		Anim->SetCrouchIdle(Pawns.GetCrouchIdle());
	}

	UClass* MetaHumanClass = bMetaHuman ? Pawns.GetMetaHumanClass() : nullptr;
	if (MetaHumanClass)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		MetaHuman = GetWorld()->SpawnActor<AActor>(MetaHumanClass, GetActorTransform(), Params);
	}
	if (MetaHuman)
	{
		// The hidden mannequin keeps animating; the MetaHuman body copies its pose.
		Body->SetVisibility(false, false);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		MetaHuman->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		TArray<USceneComponent*> Components;
		MetaHuman->GetComponents(Components);
		for (USceneComponent* Component : Components)
		{
			if (USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Component))
			{
				if (Mesh->GetName() == TEXT("Body"))
				{
					Mesh->SetLeaderPoseComponent(Body);
					MetaHumanBody = Mesh;
				}
				// Seeded looks: the copy of each mesh with the body shape morphs, and our skin
				// material on the skin slots (docs/design/looks.md).
				if (USkeletalMesh* Shaped = Pawns.GetMorphMesh(Mesh->GetSkeletalMeshAsset()))
				{
					Mesh->SetSkeletalMeshAsset(Shaped);
					ShapedMeshes.Add(Mesh);
				}
				// V2: the face with the face shape morphs.
				else if (Mesh->GetName() == TEXT("Face") && Mesh->GetSkeletalMeshAsset())
				{
					if (USkeletalMesh* Face = Cast<USkeletalMesh>(Pawns.GetFacesAsset(PawnFacesMeshName(Mesh->GetSkeletalMeshAsset()->GetName()))))
					{
						Mesh->SetSkeletalMeshAsset(Face);
						FaceMesh = Mesh;
					}
				}
				bool bSkin = false;
				for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
				{
					// The MetaHuman Blueprint gives the face dynamic instances; ours replace what they were made from.
					UMaterialInterface* Current = Mesh->GetMaterial(Slot);
					if (const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Current))
					{
						Current = Dynamic->Parent;
					}
					if (UMaterialInterface* Skin = Pawns.GetSkinMaterial(Current))
					{
						Mesh->SetMaterial(Slot, Skin);
						bSkin = true;
						if (Mesh == FaceMesh)
						{
							FaceSkinSlots.Add(Slot, Skin);  // V2b: a face skin of the pawn's gender replaces it (ApplyFace)
						}
					}
					else if (UMaterialInterface* Cloth = Pawns.GetClothMaterial(Current))
					{
						Mesh->SetMaterial(Slot, Cloth);
					}
				}
				if (bSkin)
				{
					SkinMeshes.Add(Mesh);
				}
			}
			// Strand hair (HairStrands plugin).
			if (Cast<UGroomComponent>(Component))
			{
				Grooms.Add(Component);
			}
		}
	}
	if (FaceMesh)
	{
		// The eyes go on a copy of their material that may be used with morph targets (one per eye colour); until
		// the looks come, Kellan's colour. Kellan's own grooms are bound to the shaped face too.
		UMaterialInterface* Eye = Cast<UMaterialInterface>(Pawns.GetFacesAsset(PawnFacesEyeDefault));
		const TArray<FSkeletalMaterial>& Slots = FaceMesh->GetSkeletalMeshAsset()->GetMaterials();
		for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
		{
			const FString Name = Slots[Slot].MaterialSlotName.ToString();
			if (Name.Contains(TEXT("eyeLeft")) || Name.Contains(TEXT("eyeRight")))
			{
				EyeSlots.Add(Slot);
				if (Eye)
				{
					FaceMesh->SetMaterial(Slot, Eye);
				}
			}
		}
		for (USceneComponent* Component : Grooms)
		{
			UGroomComponent* Groom = Cast<UGroomComponent>(Component);
			UGroomBindingAsset* Binding = Groom && Groom->GroomAsset
				? Cast<UGroomBindingAsset>(Pawns.GetFacesAsset(PawnFacesKellanBindingName(Groom->GroomAsset->GetName()))) : nullptr;
			if (Binding)
			{
				Groom->SetGroomAsset(Groom->GroomAsset, Binding);
			}
		}
		MarkMaterial = Cast<UMaterialInterface>(Pawns.GetFacesAsset(PawnFacesMarkMaterial));
		for (int32 Style = 0; UTexture* Texture = Cast<UTexture>(Pawns.GetFacesAsset(PawnFacesTattooTexture(Style))); ++Style)
		{
			TattooTextures.Add(Texture);
		}
		for (int32 Style = 0; UTexture* Texture = Cast<UTexture>(Pawns.GetFacesAsset(PawnFacesScarTexture(Style))); ++Style)
		{
			ScarTextures.Add(Texture);
		}
		BodyHairTexture = Cast<UTexture>(Pawns.GetFacesAsset(PawnFacesBodyHairTexture));
	}
}

USimPawnAnimInstance* ASimPawnActor::GetAnim() const
{
	return Cast<USimPawnAnimInstance>(Body->GetAnimInstance());
}

void ASimPawnActor::UpdateFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before,
	float DeltaTime, int32 Speed)
{
	FVector Location;
	if (!Bridge.GetBlendedLocation(Thing, Location))
	{
		return;
	}
	// Shut in ice (docs/design/abilities.md "Cone of cold"): stiff as they were caught, slid along by the wind if it is strong
	// enough. Their clips stand still too, so they go on from there when it breaks.
	const UFrostSubsystem* Frost = GetWorld()->GetSubsystem<UFrostSubsystem>();
	// Bound by roots (abilities.md "Entangling roots") a body without arms of ours to struggle with stands as stiff, and heaves as a whole.
	const URootsSubsystem* Roots = GetWorld()->GetSubsystem<URootsSubsystem>();
	const bool bRooted = Roots && Roots->IsStiff(Thing);
	const bool bIced = ((Frost && Frost->IsStiff(Thing)) || bRooted) && bPlaced && !Now.dead && !Now.downed && !bRagdoll;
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
		GroundSpeed = 0.0f;
		return;
	}
	// Hands-on sleep reserves the bed and moves the sim directly to its slot before the night skip. If
	// the approach is visible, take the last steps there before blending onto the mattress.
	const bool bAtBed = Now.asleep && Now.seat != colony::kNoEntity && !Now.downed && !Now.dead;
	// Told from the body's last drawing, not the sim's last step: a slow frame runs several, and it would jump onto the bed.
	if (!bAtBed || !bPlaced || DrawnLevel != Now.level || bRagdoll)
	{
		bBedApproach = false;
	}
	else if (!bDrawnAsleep && FVector::Dist2D(Location, GetActorLocation()) < 500.0)
	{
		bBedApproach = true;
	}
	bDrawnAsleep = Now.asleep;
	DrawnLevel = Now.level;
	if (bBedApproach)
	{
		Location = FMath::VInterpConstantTo(GetActorLocation(), Location, DeltaTime * Speed, 180.0f);
		bBedApproach = FVector::Dist2D(Location, Bridge.SimToWorld(Now.x, Now.y, Now.level)) > 1.0;
	}
	const bool bTeleported = !bPlaced || FVector::Dist(Location, GetActorLocation()) > PawnTeleportDistance;
	bPlaced = true;
	UpdateMeshTickGroups();

	// Metres per step to cm per second at 1x, blended like the position.
	const float Alpha = Bridge.GetBlendAlpha();
	float Vx = Before ? FMath::Lerp(Before->vx, Now.vx, Alpha) : Now.vx;
	float Vy = Before ? FMath::Lerp(Before->vy, Now.vy, Alpha) : Now.vy;
	// On stairs or a ladder the sim's velocity is nought while the pawn moves along the climb: it walks (and faces) that way.
	if (Before && (Now.climb > 0.0f || Before->climb > 0.0f))
	{
		Vx = Now.x - Before->x;
		Vy = Now.y - Before->y;
	}
	FVector Velocity(Vx * colony::kStepsPerRealSecondAt1x * 100.0f, Vy * colony::kStepsPerRealSecondAt1x * 100.0f, 0.0f);
	// The pace its animation aims for: the sim's own for this pawn now (drafted, hurt, in the dark ...), else its def's.
	float Pace = Now.pace > 0.0f ? Now.pace * colony::kStepsPerRealSecondAt1x * 100.0f : CruiseSpeed;
	// Walk, run or sprint (docs/design/gait.md): which leg animations play. The sim's, or the player's keys right now.
	colony::Gait GaitNow = Now.gait;
	// The player's colonist: the sim moves it by the steps the keys send, which come unevenly (two or three frames a step),
	// so it would jerk and its animation would see a stuttering speed. It is drawn where the player's body is (moved
	// every frame, at most a metre from the sim's: ProtagonistPawn reconciles) at its smooth velocity.
	bool bDrawnLocalNow = false;
	FVector SimToLocal = FVector::ZeroVector;
	if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == Thing && Now.rollPhase == 0 && Now.climb <= 0.0f && !Now.onPole &&
		Now.traverse.kind == colony::TraverseKind::None && !bAtBed && !PawnMotionHolds(Now) && !Now.levitation.on &&
		!UMartialSubsystem::Carries(Bridge.GetCurrentSnapshot(), Thing))
	{
		if (const AProtagonistPawn* Player = Protagonist->GetBody(); Player && Player->GetSimLevel() == Now.level && !Player->IsClimbing())
		{
			const FVector Local = Bridge.SimToWorld(static_cast<float>(Player->GetSimPosition().X), static_cast<float>(Player->GetSimPosition().Y), Now.level);
			bDrawnLocalNow = true;
			SimToLocal = FVector(Local.X - Location.X, Local.Y - Location.Y, 0.0);
			Location.X = Local.X;
			Location.Y = Local.Y;
			Velocity = FVector(Player->GetLocalVelocity().X * 100.0, Player->GetLocalVelocity().Y * 100.0, 0.0);
			Pace = Player->GetTargetSpeed() > 0.1f ? Player->GetTargetSpeed() * 100.0f : CruiseSpeed;
			GaitNow = Player->GetGait();
		}
	}
	// Handed between the sim's place and the player's own (a roll, a stagger or a swing begins or ends, sneed 2026-11-24:
	// "rolling still snaps my character back"): the two differ by the walk the keys made ahead of the sim (8 to 14 cm in
	// smoke feel_roll_walking), so the gap is eased out over about a tenth of a second instead of jumped.
	if (bPlaced && bDrawnLocalNow != bDrawnLocal && !bTeleported && !bAtBed)
	{
		// Was the local place, now the sim's: the gap starts at local minus sim; the other way round, sim minus local.
		const FVector Gap = bDrawnLocalNow ? -SimToLocal : SimToLocal;
		if (!bDrawnLocalNow && Bridge.GetSim())
		{
			if (const UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>(); P && P->GetBody())
			{
				const FVector Local = Bridge.SimToWorld(static_cast<float>(P->GetBody()->GetSimPosition().X), static_cast<float>(P->GetBody()->GetSimPosition().Y), Now.level);
				SourceEase += FVector(Local.X - Location.X, Local.Y - Location.Y, 0.0);
			}
		}
		else
		{
			SourceEase += Gap;
		}
		if (SourceEase.Size2D() > 120.0)
		{
			SourceEase = FVector::ZeroVector;  // a real jump (a teleport, a climb): not eased
		}
	}
	bDrawnLocal = bDrawnLocalNow;
	SourceEase *= FMath::Exp(-DeltaTime / 0.06f);
	if (SourceEase.SizeSquared2D() < 0.01)
	{
		SourceEase = FVector::ZeroVector;
	}
	Location.X += SourceEase.X;
	Location.Y += SourceEase.Y;
	// The walker's stored velocity misses room corrections, collision shoves, the last step of a clip and
	// any travel over a clip. Match the displacement actually drawn, after interpolation and handover.
	const float TravelDt = DeltaTime * Speed;
	// (Under a glider the body hangs back from its hands: where it is drawn is not where its feet were.)
	if (!bTeleported && TravelDt > UE_SMALL_NUMBER && Now.riding == 0 && (!Before || Before->riding == 0) && !Now.gliding.on && GliderWeight <= 0.0f)
	{
		Velocity = (Location - GetActorLocation()) / TravelDt;
		Velocity.Z = 0.0;
	}
	const FVector FloatVelocity = Velocity;
	if (Now.levitation.on)
	{
		Velocity = FVector::ZeroVector;  // held up by the flight spell: its legs hang, they don't walk (ULevitateSubsystem has the body)
	}
	GroundSpeed = Velocity.Size2D();
	// Fight-room and shield separation move Position directly, even with an idle Mover. Do not turn
	// to face that correction or predict the old route while the feet are giving ground.
	const bool bGivingGround = !bDrawnLocalNow && !bTeleported && !Now.motionClip.valid() &&
		(Now.fighting || Now.blocking || Now.shieldUp || Now.meleePhase != colony::MeleePhase::Ready) &&
		FMath::Abs(Now.vx) + FMath::Abs(Now.vy) < 0.001f && GroundSpeed > PawnTurnSpeed;
	const bool bCarriedStep = Now.motionPush || (Now.motionUpper && !Now.motionFreeFeet) || bBedApproach || bGivingGround;
	if (bCarriedStep)
	{
		Pace = FMath::Max(30.0f, GroundSpeed);
		GaitNow = GroundSpeed < 260.0f ? colony::Gait::Walk : colony::Gait::Run;
	}

	// Turns advance by at most PawnTurnMaxStep of time a frame: after a hitch (a quarter to half a second measured in the
	// creator) the body would otherwise land a whole half turn in one frame, throwing long strand hair through it (#450).
	const float TurnDt = FMath::Min(DeltaTime, PawnTurnMaxStep);

	// Whether the body keeps a facing of its own while it moves (a clip, a lock-on): the walk then steps sideways or
	// backwards under it instead of turning the hips the way it goes.
	bool bHoldFacing = false;
	JumpHeightFactor = Now.jumpHeight;
	if (Now.traverse.kind != colony::TraverseKind::None && !bRagdoll)
	{
		// A parkour move (docs/design/parkour.md): facing the way it goes (at the face it climbs, over what it vaults);
		// a fall keeps the facing it had (a climber letting go falls away from the wall still facing it).
		const FVector2D Way(Now.traverse.x1 - Now.traverse.x0, Now.traverse.y1 - Now.traverse.y0);
		if (Now.traverse.kind != colony::TraverseKind::Drop && Way.SizeSquared() > 0.0025)
		{
			// Lowering over an edge onto a braced face, or climbing down a wall: facing the face, backing out over it
			// (parkour.md "More moves"); the way the move goes is out, away from it.
			const bool bBacksOut = (Now.traverse.kind == colony::TraverseKind::HangDown && !Now.traverse.freeHang) ||
				Now.traverse.kind == colony::TraverseKind::DownFace;
			const bool bFace = bBacksOut && FMath::Abs(Now.traverse.fx) + FMath::Abs(Now.traverse.fy) > 0.1f;
			const float Wanted = FMath::RadiansToDegrees(bFace ? FMath::Atan2(Now.traverse.fy, Now.traverse.fx) : FMath::Atan2(Way.Y, Way.X));
			Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * 3.0f * TurnDt * FMath::Max(Speed, 1));
		}
		bHoldFacing = true;
	}
	else if (Now.hang.on && !bRagdoll && FMath::Abs(Now.hang.fx) + FMath::Abs(Now.hang.fy) > 0.1f)
	{
		// Hanging from an edge: facing the face it hangs on (parkour.md "More moves").
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.hang.fy, Now.hang.fx));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * 3.0f * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (Now.wallClimb && !bRagdoll && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// On a wall: facing it, up or down (docs/design/climbing.md).
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (float WhirlYaw = 0.0f; !bRagdoll && !Now.downed && UMartialSubsystem::GetWhirlYaw(Bridge, Thing, WhirlYaw))
	{
		// Whirling round with the blade held out (docs/design/martial-arts.md): as far round as the sim has it.
		Yaw = WhirlYaw;
		bHoldFacing = true;
	}
	else if (PawnIsKissing(Bridge, Now) && !bRagdoll && !Now.downed && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// Kissing: face the partner, the way the sim turned the two to each other (docs/design/lovin.md "Kisses").
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (Now.flying.on && !bRagdoll)
	{
		// On its own wings (docs/design/flight.md): the way it flies, turned at the sim's own rate.
		const float From = Before && Before->flying.on ? Before->flying.yaw : Now.flying.yaw;
		Yaw = FMath::RadiansToDegrees(From + FMath::FindDeltaAngleRadians(From, Now.flying.yaw) * Alpha);
		bHoldFacing = true;
	}
	else if (Now.gliding.on && !bRagdoll)
	{
		// Under a glider, or jumping off with one (docs/design/gliders.md): the way its nose points.
		const float From = Before && Before->gliding.on ? Before->gliding.yaw : Now.gliding.yaw;
		Yaw = FMath::RadiansToDegrees(From + FMath::FindDeltaAngleRadians(From, Now.gliding.yaw) * Alpha);
		bHoldFacing = true;
	}
	else if (float FloatYaw = 0.0f; Now.levitation.on && !bRagdoll && PawnFloatFacing(GetWorld(), Thing, Now, FloatVelocity, FloatYaw))
	{
		// Held up by the flight spell: the player's own comes round with the view as it sets off, and goes sideways and back like that.
		Yaw = bTeleported ? FloatYaw : FMath::FixedTurn(Yaw, FloatYaw, PawnTurnRate * 0.6f * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (Now.atGraveside && !bRagdoll && !Now.downed && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// At a funeral: standing still, facing the grave (docs/design/burials.md).
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (bGetUpPicked && Now.knockedDown)
	{
		bHoldFacing = true;  // getting up from the way it was flung (UpdateTossed turned the clip to lie as it does)
	}
	else if ((Now.motionClip.valid() || Now.motionPush || bGivingGround) && !bRagdoll && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// A clip the sim moves the body along plays facing the way the sim has the body face, not the way it is
		// thrown: a stagger back must not turn the body round to face its own push (docs/design/body-motion.md).
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (float MindYaw = 0.0f; !bRagdoll && !Now.downed && PawnMindFacing(GetWorld(), Thing, MindYaw))
	{
		// Working with its mind (docs/design/abilities.md): turned to what it holds, the player's own with the view.
		Yaw = bTeleported ? MindYaw : FMath::FixedTurn(Yaw, MindYaw, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (const AProtagonistPawn* Aimer = PawnAimingPlayer(GetWorld(), Thing, Now))
	{
		// The player's colonist aiming a gun: the body turns with the view and strafes, as in any over-the-shoulder
		// shooter (PC run 11: standing still it kept its old facing and the rifle pointed off to the side of the view).
		const float Wanted = Aimer->GetYaw();
		const float AimTurnDt = Rim3DSlowTime::OwnSeconds(GetWorld(), TurnDt);  // the body follows the player's aim, not the slowed world
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * AimTurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (Now.focusTarget != colony::kNoEntity && Now.rollPhase == 0 && !Now.downed && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// Locked on (docs/design/focus.md): the body keeps facing its focus and walks sideways or backwards (strafes).
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if ((Now.meleeFinisher != 0 || (Now.meleePhase == colony::MeleePhase::Windup && Now.meleeTarget != colony::kNoEntity) || Now.meleeAimed || Now.meleeWalks) && !bRagdoll &&
		!Now.downed && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// Swinging at someone, or through a finisher (sneed 2026-11-20): the body turns to whom it strikes and the feet
		// step under it, instead of the body facing the way it walks while the blow goes off to the side. So does a swing
		// where the player clicked (sneed 2026-12-27), to the end of its recovery.
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * 2.0f * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (PawnAimsThirdPerson(GetWorld(), Thing, Now))
	{
		// The player aiming a gun in third person (sneed 2026-11-20: "the weapon doesn't move with my cursor"): the body
		// turns with the view, walking sideways or back under it, so the gun and arms point where the crosshair is.
		const UProtagonistSubsystem* ProtSub = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const float Wanted = ProtSub->GetBody()->GetYaw();
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * 2.0f * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (Now.crawling && Now.downed && !bRagdoll && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// A crawler faces the way the sim turns it: slowly, 180 degrees in about 4 s, and it drags itself along that way
		// in an arc (sneed 2026-11-30: "the turn is very fast ... sliding on the spot"; docs/design/body-health.md part D).
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
		bHoldFacing = true;
	}
	else if (const colony::MotionView* Cue = PawnMotionView(Bridge, Now); Cue && Cue->placed && !bRagdoll && !Now.downed &&
		(GroundSpeed < PawnActionMaxSpeed || PawnOverPoolEdge(Now)) && FMath::Abs(Cue->faceX) + FMath::Abs(Cue->faceY) > 0.1f)
	{
		// At its work, its meal, in bed or in talk: turned to it (docs/design/mocap-clips.md "In the game").
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Cue->faceY, Cue->faceX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
	}
	else if (Velocity.Size2D() > PawnTurnSpeed)
	{
		const float Wanted = Velocity.Rotation().Yaw;
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * Speed);
	}
	else if ((Now.shotReadyIn > 0 || Now.fighting || Now.meleePhase != colony::MeleePhase::Ready || Now.blocking || Now.shieldUp) && FMath::Abs(Now.facingX) + FMath::Abs(Now.facingY) > 0.1f)
	{
		// Standing and shooting or swinging: face where the sim says the pawn aims (docs/design/fights.md).
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
		Yaw = bTeleported ? Wanted : FMath::FixedTurn(Yaw, Wanted, PawnTurnRate * TurnDt * FMath::Max(Speed, 1));
	}
	// Swimming: the body floats with its shoulders at the surface (docs/design/water.md, W4).
	// Over a pool's edge the ground drops or rises a metre and more at once: the lift takes that up, and eases from there.
	const colony::CellPos SwimCell{FMath::FloorToInt32(Now.x), FMath::FloorToInt32(Now.y), Now.level};
	const bool bInPool = Bridge.GetSim() && Bridge.GetSim()->map().inBounds(SwimCell) && Bridge.GetSim()->map().hasPool(SwimCell);
	if (!bTeleported && (bInPool || bLastInPool) && FMath::Abs(Location.Z - LastGroundCm) > 15.0)
	{
		SwimLiftCm += LastGroundCm - static_cast<float>(Location.Z);
	}
	LastGroundCm = static_cast<float>(Location.Z);
	bLastInPool = bInPool;
	SwimLiftCm = WaterDraw::SwimLiftEase(SwimLiftCm, Bridge.GetSim() ? WaterDraw::SwimLiftTargetCm(Now, Bridge.GetSim()->bodyHeightM(Thing), SwimHipsCm) : 0.0f, DeltaTime, bTeleported);
	Location.Z += SwimLiftCm;
	// Bound by roots nobody turns, wherever they look.
	if (Roots && Roots->IsBound(Thing) && !bTeleported)
	{
		Yaw = DrawnYaw;
	}
	// Frozen to the ground by the feet (abilities.md "Frost nova") a body turns over them as far as hips and waist go, no farther.
	const bool bFeetIced = Frost && Frost->AreFeetHeld(Thing) && !Now.dead && !Now.downed && !bRagdoll;
	if (bFeetIced && !bTeleported)
	{
		if (!bFeetHeld)
		{
			FeetHeldYaw = DrawnYaw;
			FeetHeldTurn = 0.0f;
		}
		constexpr float Most = 75.0f;
		const float Turn = FMath::FindDeltaAngleDegrees(FeetHeldYaw, Yaw);
		// Something right behind them: they stay turned to the side they already are.
		FeetHeldTurn = FMath::Abs(Turn) > 105.0f && Turn * FeetHeldTurn < 0.0f ? FMath::Sign(FeetHeldTurn) * Most : FMath::Clamp(Turn, -Most, Most);
		Yaw = FRotator::NormalizeAxis(FeetHeldYaw + FeetHeldTurn);
	}
	bFeetHeld = bFeetIced && !bTeleported;
	// The facing drawn follows Yaw as a damped spring (PawnDrawnYawRate): the sim turns a body up to 30 degrees in a few
	// frames, and a facing that starts or stops turning at once jolts every bone (docs/design/pawns.md "No pops").
	if (bTeleported || DeltaTime * Speed <= 0.0f)
	{
		DrawnYaw = bTeleported ? Yaw : DrawnYaw;
		DrawnYawRate = bTeleported ? 0.0f : DrawnYawRate;
	}
	else
	{
		const float YawDelta = TurnDt * Speed;
		const int32 YawSteps = FMath::Clamp(FMath::CeilToInt32(YawDelta * 120.0f), 1, 30);
		for (int32 i = 0; i < YawSteps; ++i)
		{
			const float Off = FMath::FindDeltaAngleDegrees(DrawnYaw, Yaw);
			DrawnYawRate += (PawnDrawnYawRate * PawnDrawnYawRate * Off - 2.0f * PawnDrawnYawRate * DrawnYawRate) * (YawDelta / YawSteps);
			DrawnYaw = FRotator::NormalizeAxis(DrawnYaw + DrawnYawRate * (YawDelta / YawSteps));
		}
		const float Behind = FMath::FindDeltaAngleDegrees(Yaw, DrawnYaw);
		if (FMath::Abs(Behind) > PawnDrawnYawMaxLag)
		{
			DrawnYaw = FRotator::NormalizeAxis(Yaw + FMath::Sign(Behind) * PawnDrawnYawMaxLag);
		}
	}
	// A facing that jumps in one frame throws long strand hair through the body (#450: 180-degree snaps measured in the
	// creator's walk). Logged, a few times, with what drove it.
	if (static int32 PawnFacingSnaps = 0; bPlaced && FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<float>(GetActorRotation().Yaw), DrawnYaw + PreviewSpin)) > 60.0f &&
		PawnFacingSnaps < 30)
	{
		++PawnFacingSnaps;
		UE_LOG(LogTemp, Display, TEXT("PAWN facing snap %d on %s: %.0f -> %.0f (yaw %.0f, teleported %d, dt %.4f x%d, speed %.0f cm/s, clip %d, focus %d, melee %d)"),
			PawnFacingSnaps, *GetName(), GetActorRotation().Yaw, DrawnYaw + PreviewSpin, Yaw, bTeleported ? 1 : 0, DeltaTime, Speed, GroundSpeed,
			Now.motionClip.valid() ? 1 : 0, Now.focusTarget != colony::kNoEntity ? 1 : 0, static_cast<int32>(Now.meleePhase));
	}
	// Riding a drone (sneed 2026-12-03, aircraft.md "The seat"): astride its saddle, turned and tipped with it, feet on its
	// pads and hands on its grips, from the machine's own frame this frame so the body never lags behind it.
	UMakeHumanAnimInstance* SeatAnim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	// On a horse or in any seat of a vehicle the same (riding.md): there it may shoot its own gun, its chest turned to the
	// target over hips and legs that stay in the seat.
	UAircraftSubsystem::FRiderSeat Seat;
	FVector ClimbAt = Location;
	float ClimbYaw = DrawnYaw;
	float ClimbSeated = 1.0f;
	if (RideDraw::Rides(Now) && !bRagdoll && RideDraw::GetSeat(*GetWorld(), Bridge, Now, Seat))
	{
		LastSeat.bSet = true;
		LastSeat.Frame = Seat.Frame;
		LastSeat.Hip = Seat.Hip;
		LastSeat.Foot[0] = Seat.FootL;
		LastSeat.Foot[1] = Seat.FootR;
		LastSeat.Hand[0] = Seat.HandL;
		LastSeat.Hand[1] = Seat.HandR;
		const bool bClimbs = UpdateRideClimb(Bridge, Now, Before, Location, Seat.Frame, Seat.Hip, Seat.FootR, ClimbAt, ClimbYaw, ClimbSeated);
		const FVector SeatUp = Seat.Frame.GetUnitAxis(EAxis::Z);
		const FVector SeatForward = Seat.Frame.GetUnitAxis(EAxis::X);
		const float SeatYaw = static_cast<float>(Seat.Frame.Rotator().Yaw);
		const float WantTwist = RideDraw::WantedTwist(*GetWorld(), Bridge, Now, SeatYaw);
		RideTwist = bTeleported ? WantTwist : FMath::FInterpTo(RideTwist, WantTwist, DeltaTime * FMath::Max(Speed, 1), 9.0f);
		// The actor stands where a standing body's hips would be over the saddle; the seat node brings the hips down.
		const float BodyCm = Bridge.GetSim() ? Bridge.GetSim()->bodyHeightM(Thing) * 100.0f : 175.0f;
		if (bClimbs)
		{
			RideTwist = 0.0f;
			SetActorLocationAndRotation(ClimbAt, FRotator(0.0, ClimbYaw, 0.0));
			Yaw = DrawnYaw = ClimbYaw;
		}
		else
		{
			SetActorLocationAndRotation(Seat.Hip - SeatUp * (0.5 * BodyCm), FQuat(SeatUp, FMath::DegreesToRadians(RideTwist)) * Seat.Frame.GetRotation());
			Yaw = DrawnYaw = FRotator::NormalizeAxis(SeatYaw + RideTwist);
		}
		DrawnYawRate = 0.0f;
		if (SeatAnim)
		{
			SeatAnim->SetSeat(true, Seat.Hip + SeatUp * SeatRiseCm, Seat.FootL, Seat.FootR, Seat.HandL, Seat.HandR, SeatForward, SeatUp, !RideDraw::HasGunUp(*GetWorld(), Bridge, Now),
				bClimbs ? ClimbSeated : 1.0f);
		}
	}
	else if (LastSeat.bSet && Now.climbing < 0 && !bRagdoll &&
		UpdateRideClimb(Bridge, Now, Before, Location, LastSeat.Frame, LastSeat.Hip, LastSeat.Foot[1], ClimbAt, ClimbYaw, ClimbSeated))
	{
		// Climbing down: the mount stands still for it, so the seat is where it was.
		RideTwist = 0.0f;
		SetActorLocationAndRotation(ClimbAt, FRotator(0.0, ClimbYaw, 0.0));
		Yaw = DrawnYaw = ClimbYaw;
		DrawnYawRate = 0.0f;
		if (SeatAnim)
		{
			SeatAnim->SetSeat(ClimbSeated > 0.001f, LastSeat.Hip + LastSeat.Frame.GetUnitAxis(EAxis::Z) * SeatRiseCm, LastSeat.Foot[0], LastSeat.Foot[1], LastSeat.Hand[0], LastSeat.Hand[1],
				LastSeat.Frame.GetUnitAxis(EAxis::X), LastSeat.Frame.GetUnitAxis(EAxis::Z), true, ClimbSeated);
		}
	}
	else
	{
		LastSeat.bSet = LastSeat.bSet && Now.climbing < 0;
		if (RideClimbMontage.IsValid())
		{
			// The clip fades out: what its hips stand off its root fades with it, so the body doesn't jump.
			UpdateRideClimb(Bridge, Now, Before, Location, FTransform::Identity, Location, Location, ClimbAt, ClimbYaw, ClimbSeated);
			Location = ClimbAt;
		}
		if (SeatAnim && SeatAnim->IsSeated())
		{
			SeatAnim->SetSeat(false);
			RideTwist = 0.0f;
			SeatRiseCm = 0.0;
		}
		const bool bHeldGlider = GliderWeight > 0.0f && Now.gliding.on;
		if (!PlaceUnderGlider(Bridge, Now, Before, Location, bTeleported, DeltaTime))
		{
			SetActorLocationAndRotation(Location, FRotator(0.0, DrawnYaw + PreviewSpin, 0.0));
		}
		else if (Before && Before->gliding.on && Before->gliding.open > 0.0f && !Now.gliding.on && !Now.downed && !Now.dead && !bGliderLanded)
		{
			PlayLightLanding(FMath::Max(1.0f, GliderAir * 0.3f));  // its feet touch: the usual light landing
			bGliderLanded = true;
		}
		bGliderLanded = bGliderLanded && !bHeldGlider;
	}
	UpdateSuitBody(Bridge.GetDefs().get(), SeatAnim && SeatAnim->IsSeated() ? colony::SuitPlace::Seated : (Now.posture == colony::PawnPosture::Lie ? colony::SuitPlace::Lying : colony::SuitPlace::Standing),
		DeltaTime, bTeleported);
	ApplySevered(Now.severed);
	ApplyLimbs(Now);
	const bool bInAir = UpdateFlight(Bridge, Now, Before, bTeleported, DeltaTime);
	UpdateEggLaying(Bridge, Now, Before, bInAir, DeltaTime * Speed);
	UpdateRestPose(Bridge, Now, SeatAnim && SeatAnim->IsSeated(), bInAir, DeltaTime);
	UpdateHarpy(Now, SeatAnim && SeatAnim->IsSeated(), bInAir, DeltaTime);
	UpdateFightFace(Bridge, Now, DeltaTime * Speed);
	UpdateKissLean(Bridge, Now, DeltaTime);
	UpdatePairFit(Bridge, Now, DeltaTime * Speed);
	UpdateRailLean(Bridge, Now, DeltaTime * Speed);
	UpdateHandToFace(Bridge, Now);
	HoldPoolEdge(DeltaTime * Speed);
	HoldGlider(Bridge, Now, Location, DeltaTime);
	UpdateBound(Bridge, Now, DeltaTime * Speed);
	UpdateUnclip(Bridge, Now);
	UpdateLiveFace(Now, DeltaTime * Speed, DeltaTime);
	if (bTossed || Now.thrown || Now.heldBy != colony::kNoEntity)
	{
		UpdateTossed(Bridge, Now, Location, DeltaTime, static_cast<float>(FMath::Max(Speed, 0)));
	}
	UpdateSmoothOutline();
	if (bRagdoll)
	{
		if (bTossed)
		{
			return;  // UpdateTossed led it
		}
		// Downed and dead alike (sneed 2026-11-28: a blow at a corpse came down where its feet had been): the body lies
		// over the sim's spot, so the chest drawn is the chest the sim strikes and measures reach to. A body a blast threw
		// is left where it flew.
		if (bRagdollCarried)
		{
			RagdollSeconds += DeltaTime;  // on a shoulder: the carry alone moves it (no tether, never put to sleep)
			return;
		}
		if (const ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()); Loose && Loose->HoldsLimp(Body))
		{
			return;  // driven over: the rule for loose things has it
		}
		if ((Now.downed || Now.dead) && !bRagdollBlastThrown)
		{
			UpdateRagdollTether(Location, DeltaTime);
		}
		UpdateRagdollRest(DeltaTime);
		if (bPunt)
		{
			UpdatePunt(DeltaTime);
		}
		return;  // the physics body is on its own until the pawn gets up
	}
	StanceHeight = Now.stance == colony::Stance::Crouching ? 0.66f : (Now.stance == colony::Stance::Prone ? 0.24f : 1.0f);
	// A dodge roll (P2): the sim has the pawn start up, roll for 15 steps and recover (27 in all, `rollStepsLeft` counting down);
	// the body turns over once about its middle across the rolling steps, fitted to those steps.
	const float WasRolling = RollProgress;
	if (Now.rollPhase > 0)
	{
		RollProgress = FMath::Clamp(1.0f - static_cast<float>(Now.rollStepsLeft) / 27.0f, 0.001f, 1.0f);
		RollDirection = FVector(Now.rollDirX, Now.rollDirY, 0.0f).GetSafeNormal();
		const float Turn = FMath::Clamp((RollProgress - 3.0f / 27.0f) / (15.0f / 27.0f), 0.0f, 1.0f);
		RollAngle = 360.0f * Turn * Turn * (3.0f - 2.0f * Turn);
		RollsSeen += WasRolling <= 0.0f ? 1 : 0;
	}
	else
	{
		RollProgress = 0.0f;
		RollAngle = 0.0f;
	}
	// Held by a blow (docs/design/hitstop.md): what the sim had it do in the step before was nothing, so neither does the picture.
	const bool bWasStruckStill = bStruckStill;
	bStruckStill = Before && Before->struckStill && Now.id == Before->id && !bRagdoll;
	StruckStills += bStruckStill && !bWasStruckStill ? 1 : 0;
	// A clip the sim is moving the body along plays as itself: no procedural tumble, swing or sidestep lean on top.
	if (UpdateMotionClip(Bridge, Now, DeltaTime * Speed))
	{
		RollProgress = 0.0f;
		RollAngle = 0.0f;
		Swing.Abort();
		DodgeAge = kDodgeSeconds;
	}
	UpdateCrawl(Now, DeltaTime * Speed);
	UpdatePuntRecover(DeltaTime);
	UpdateWallClimb(Bridge, Now);
	UpdateTraverse(Bridge, Now, Before);
	TraverseStartCarry *= FMath::Exp(-DeltaTime / 0.2f);
	if (TraverseStartCarry.SizeSquared() < 0.01 || bRagdoll)
	{
		TraverseStartCarry = FVector::ZeroVector;
	}
	UpdateMoreMoves(Bridge, Now, DeltaTime * Speed);
	UpdateFinisherKneel(Bridge, Now);
	UpdateHurt(Bridge, Now, DeltaTime);

	// The hit-stop holds the swing, the flinch and the animation for a moment of real time.
	float GameDelta = DeltaTime * Speed;
	if (HitStopLeft > 0.0f)
	{
		HitStopLeft = FMath::Max(0.0f, HitStopLeft - (Speed > 0 ? DeltaTime : 0.0f));
		GameDelta = 0.0f;
		SinceHitStop = 0.0f;
	}
	else
	{
		SinceHitStop += DeltaTime;
	}
	if (bStruckStill)
	{
		GameDelta = 0.0f;
	}
	// A swing on screen that the sim no longer has (the attacker went down, lost its weapon): recover.
	if (Swing.IsWinding() && Now.meleePhase != colony::MeleePhase::Windup)
	{
		SwingMismatch += DeltaTime;
		if (SwingMismatch > 0.25f)
		{
			Swing.Abort();
		}
	}
	else
	{
		SwingMismatch = 0.0f;
	}
	ApplyBodyPose(GameDelta, (Now.blocking || Now.shieldUp) && !Now.downed && !Now.dead);

	// Animation runs at the game's speed and stops while paused (and during a hit-stop); on the character screen it
	// plays on at 1x while paused (SetPreviewLive).
	Body->GlobalAnimRateScale = HitStopLeft > 0.0f || bStruckStill ? 0.0f : (bPreviewLive && Speed == 0 ? 1.0f : static_cast<float>(Speed));
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		FSimPawnAnimInputs& In = Anim->Inputs;
		In.Location = Location;
		// The way the body really faces: on the character screen the turntable's spin too. Without it the planted feet
		// stayed where they stood in the world while the body spun over them, the legs wrung round like noodles (sneed
		// 2026-11-29); now a slow spin steps round and a quick one pivots the feet with the body.
		In.Yaw = DrawnYaw + PreviewSpin;
		In.Velocity = Velocity;
		In.CruiseSpeed = Pace;
		In.Gait = static_cast<uint8>(GaitNow);
		// Crouching (C, sneed 2026-11-30: "crouch doesn't seem to do anything"): the crouched idle and crouched walks, at
		// up to a brisk walk. A fighter the sim keeps crouched while it runs between covers keeps its run (the crouched
		// walks at a run's pace would skate).
		if (Now.stance == colony::Stance::Crouching && !Now.downed && !Now.dead && Velocity.Size2D() < PawnCrouchWalkMaxSpeed)
		{
			In.Gait = 3;
		}
		In.Detail = Detail;
		In.bTeleported = bTeleported;
		In.bPlacedFromPose = TraverseMontage.IsValid() || LandFadeMontage.IsValid() || MixamoFadeMontage.IsValid() || IsJumping() || JumpLandLegsLeft > 0.0f;
		In.bPlaceEstimated = !MotionOffset.IsNearlyZero(0.01) || MotionMontage.IsValid() || MotionOutMontage.IsValid();
		In.bHoldFacing = bHoldFacing;
		In.bCarriedStep = bCarriedStep;
		const FQuat MeshFrame = Body->GetComponentQuat();
		In.HitLean = MeshFrame.Inverse() * (ParryLean * LeanShown) * MeshFrame;
		ParryLean = FQuat::Identity;
		// Through a melee swing the whole body turns with the weapon, feet and all (sneed 2026-11-22: turning mid-swing
		// with a mace contorted the body, the feet held and the spine twisted up to 60 degrees under the swing).
		// (Not in a finisher: it steps to its place and holds still, feet planted.)
		// When the sim adds a step under an upper-body attack, the walk's foot
		// locks must still run. Only a whole-body swing turns both feet as one.
		const bool bSteppingAttack = IsInMotionClip() && bMotionUpper && !bMotionReaction && !Now.motionFreeFeet;
		In.bTurnFeet = !bCarriedStep && !bSteppingAttack && GPawnsTurnFeetInSwing.GetValueOnGameThread() != 0 && Now.meleeFinisher == 0 &&
			(Now.meleePhase != colony::MeleePhase::Ready || GetSwing().IsActive());
		In.bStandTwist = !(IsInMotionClip() && !bMotionUpper) && RollProgress <= 0.0f && !IsJumping() && !Now.crawling && !Now.downed && !KneelMontage.IsValid() && !RideClimbMontage.IsValid();
		In.bLegsFromClip = LegsClipWeight > 0.001f || ActionEndSeconds > 0.0 || JumpLandLegsLeft > 0.0f || (IsInMotionClip() && !bMotionUpper) ||
			KneelMontage.IsValid() || WorkLoopClip.IsValid() || (MotionShown != 0 && MoveLoopMontage.IsValid()) || RideClimbMontage.IsValid();
		// The feet of a fight's clip on the ground hold and step (never a roll's, a fall's or a get-up's: those lie and tumble).
		// (An execution's clips have their feet and knees where they belong already.)
		In.bPlantFeet = bMotionOnFeet && Now.executing == colony::kNoEntity && ((IsInMotionClip() && !bMotionUpper) || LegsClipWeight > 0.001f) && !Now.downed && !Now.crawling && !IsJumping() &&
			!KneelMontage.IsValid() && !RideClimbMontage.IsValid();
		In.bFeetStuck = bFeetHeld && !Now.crawling && !IsJumping() && RollProgress <= 0.0f;
		In.StuckArms = Now.weapon.valid() ? 0.0f : 1.0f;
		In.bHitLayer = true;
		In.LimpLeft = LimpLeft;
		In.LimpRight = LimpRight;
		In.UpperArmsKept = UpperArmsKept;
		In.Patch = bPatchPosed ? 1.0f : 0.0f;
		In.PatchZone = PatchZone;
		In.Route.Reset();
		const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
		for (uint32 i = 0; !bCarriedStep && i < Now.waypointCount && In.Route.Num() < 8; ++i)
		{
			const colony::PathPointView& Point = Snapshot.waypoints[Now.firstWaypoint + i];
			In.Route.Add(Bridge.SimToWorld(Point.x, Point.y, Now.level));
		}

		if (HitMontage.IsValid())
		{
			HitClipAge += DeltaTime * Speed;
			if (HitClipEndSeconds > 0.0f && HitClipAge >= HitClipEndSeconds)
			{
				Anim->Montage_Stop(PawnHitClipBlendOut, HitMontage.Get());
				HitClipEndSeconds = 0.0f;
			}
			// Kept until it has faded out altogether: the arms are held only while it shows, and dropped as it blended out
			// they took the clip's own arm pose for a moment (the hit recorder, 2026-12-02: the hand flung 15 cm out).
			else if (HitClipEndSeconds <= 0.0f && !Anim->Montage_IsPlaying(HitMontage.Get()) && !PawnMontageShown(Anim, HitMontage))
			{
				HitMontage.Reset();
			}
		}
		if (ActionEndSeconds > 0.0)
		{
			ActionEndSeconds -= DeltaTime * Speed;
			// A shove or walking away ends the stationary work pose. Never stop a replacement swing.
			if (bActionCrouch && GroundSpeed > PawnActionMaxSpeed && !Now.motionClip.valid())
			{
				ActionEndSeconds = 0.0;
				bActionCrouch = false;
				Anim->StopSlotAnimation(0.15f, FAnimSlotGroup::DefaultSlotName);
			}
			else if (ActionEndSeconds <= 0.0)
			{
				Anim->StopSlotAnimation(PawnActionBlendOut, FAnimSlotGroup::DefaultSlotName);
				ActionEndSeconds = 0.0;
				bActionCrouch = false;
			}
		}
	}
}

void ASimPawnActor::SetDetail(ESimPawnDetail InDetail, float TickInterval, float DrawnInterval)
{
	if (Detail != InDetail)
	{
		Detail = InDetail;
		RefreshGroomVisibility();
		// Skin marks only near the camera.
		if (bHasLooks && (!MarkDecals.IsEmpty() || Detail == ESimPawnDetail::Full))
		{
			ApplyMarks();
		}
	}
	if (!FMath::IsNearlyEqual(Body->GetComponentTickInterval(), TickInterval))
	{
		Body->SetComponentTickInterval(TickInterval);
	}
	// A limp body moves with the physics every frame, however far.
	const float MeshInterval = bRagdoll ? 0.0f : DrawnInterval;
	if (MakeHumanMesh && !FMath::IsNearlyEqual(MakeHumanMesh->GetComponentTickInterval(), MeshInterval))
	{
		MakeHumanMesh->SetComponentTickInterval(MeshInterval);
	}
}

void ASimPawnActor::SetInRays(bool bIn)
{
	if (bInRays == bIn)
	{
		return;
	}
	bInRays = bIn;
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(this);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		Mesh->SetVisibleInRayTracing(bIn);
	}
}

void ASimPawnActor::PlayAction(colony::PawnAction Action)
{
	USimPawnAnimInstance* Anim = GetAnim();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	UAnimSequence* Animation = Pawns ? Pawns->GetActionAnimation(Action) : nullptr;
	if (!Anim || !Animation || WorkLoopClip.IsValid() || MotionTrack.now().part != colony::MotionTrack::Part::None)
	{
		return;  // a work loop (felling) or an everyday motion owns the slot
	}
	if (GroundSpeed > PawnActionMaxSpeed || IsInMotionClip())
	{
		return;  // a crouch on the move would slide the feet: only a body standing still crouches to its work
	}
	if (Anim->PlaySlotAnimationAsDynamicMontage(Animation, FAnimSlotGroup::DefaultSlotName, PawnActionBlendIn, PawnActionBlendOut))
	{
		ActionEndSeconds = PawnActionBlendIn + PawnActionHold;
		bActionCrouch = true;
		++ActionsPlayed;
	}
}

void ASimPawnActor::SetWorkLoop(UAnimSequence* Clip, float Rate)
{
	USimPawnAnimInstance* Anim = GetAnim();
	if (GroundSpeed > PawnActionMaxSpeed || IsInMotionClip())
	{
		StopWorkLoop();
		return;
	}
	if (!Anim || !Clip || WorkLoopClip.Get() == Clip)
	{
		return;
	}
	// Loops until stopped (a felling takes a minute or so of game time; the count is only a ceiling).
	if (Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, PawnActionBlendIn, PawnActionBlendOut, Rate, 10000))
	{
		WorkLoopClip = Clip;
		ActionEndSeconds = 0.0;  // a short action it replaced must not stop it
	}
}

void ASimPawnActor::StopWorkLoop()
{
	if (!WorkLoopClip.IsValid())
	{
		return;
	}
	WorkLoopClip.Reset();
	if (USimPawnAnimInstance* Anim = GetAnim(); Anim && !IsInMotionClip())
	{
		Anim->StopSlotAnimation(PawnActionBlendOut, FAnimSlotGroup::DefaultSlotName);
	}
}

namespace
{
	const TCHAR* const PawnJumpFolder = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Jump/");

	UAnimSequence* PawnJumpAnimation(const FString& Name)
	{
		return LoadObject<UAnimSequence>(nullptr, *(FString(PawnJumpFolder) + Name + TEXT(".") + Name));
	}

	/** The sample's gait names by ground speed (cm/s). */
	const TCHAR* PawnJumpGait(float Speed)
	{
		return Speed < 60.0f ? TEXT("Stand") : (Speed < 260.0f ? TEXT("Walk") : (Speed < 520.0f ? TEXT("Run") : TEXT("Sprint")));
	}
}

namespace
{
	FVector PawnMotionBoneAt(const UAnimSequence& Clip, int32 Bone, double Time);

	FVector PawnTraverseDrawnBone(const UAnimSequence& Clip, int32 Bone, double Time);

	/** When a take-off clip's feet leave the ground, seconds at play rate 1, read off the clip's own foot bones once and
	 *  kept: the last moment both feet are still within 3 cm of where they stand at its first frame (nought if they never
	 *  rise in its first 0.4 s). */
	float PawnJumpTakeOff(const UAnimSequence* Clip)
	{
		static TMap<TWeakObjectPtr<const UAnimSequence>, float> Known;
		if (!Clip || !Clip->GetSkeleton())
		{
			return 0.0f;
		}
		if (const float* Found = Known.Find(Clip))
		{
			return *Found;
		}
		const FReferenceSkeleton& Ref = Clip->GetSkeleton()->GetReferenceSkeleton();
		const int32 FootL = Ref.FindBoneIndex(TEXT("foot_l"));
		const int32 FootR = Ref.FindBoneIndex(TEXT("foot_r"));
		float Result = 0.0f;
		if (FootL != INDEX_NONE && FootR != INDEX_NONE)
		{
			const auto Lower = [&](double T) { return FMath::Min(PawnMotionBoneAt(*Clip, FootL, T).Z, PawnMotionBoneAt(*Clip, FootR, T).Z); };
			const double Step = 1.0 / 60.0;
			const double Ground = Lower(0.0);
			for (double T = Step; T <= FMath::Min(0.4, static_cast<double>(Clip->GetPlayLength())); T += Step)
			{
				if (Lower(T) > Ground + 3.0)
				{
					Result = static_cast<float>(T - Step);
					break;
				}
			}
		}
		Known.Add(Clip, Result);
		return Result;
	}

	/** Where a landing clip lands (seconds at play rate 1). */
	struct FPawnLanding
	{
		/** The legs start to fold under the weight: the moment to line up with the body reaching the ground. */
		float Fold = 0.0f;
		/** The lower foot (its ankle) over the clip's ground as drawn, once it stands on it (cm, body scale 1). */
		double FootGround = 0.0;
	};

	/** Read off the landing clip's own bones once and kept.
	 *  The sample's landing clips hold a fall of 4.7 m (light) to 7.7 m (the roll) in their root bone, and the root is
	 *  held still when they are drawn: what shows of the fall is a body hanging in the air with its legs reaching down,
	 *  for the clip's first 0.4 to 1 s. So its touch-down comes from the feet with the root's fall, and what the body does
	 *  about it from the bones as drawn. (Until 2026-12-22 the touch-down search gave up after 0.5 s and the hips' own
	 *  drop was measured with the root's fall in it: the run's, the sprint's, the roll's and the heavy landing were played
	 *  from their first frame, in the air, and the standing one 0.1 s early. The body stood straight-legged on the ground
	 *  for 0.1 s, then the hips dropped 20 cm in three frames: the "second landing", and the jump smoke's hip jump.) */
	FPawnLanding PawnLandingOf(const UAnimSequence* Clip)
	{
		static TMap<TWeakObjectPtr<const UAnimSequence>, FPawnLanding> Known;
		FPawnLanding Result;
		if (!Clip || !Clip->GetSkeleton())
		{
			return Result;
		}
		if (const FPawnLanding* Found = Known.Find(Clip))
		{
			return *Found;
		}
		const FReferenceSkeleton& Ref = Clip->GetSkeleton()->GetReferenceSkeleton();
		const int32 FootL = Ref.FindBoneIndex(TEXT("foot_l"));
		const int32 FootR = Ref.FindBoneIndex(TEXT("foot_r"));
		const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis"));
		if (FootL != INDEX_NONE && FootR != INDEX_NONE && Pelvis != INDEX_NONE)
		{
			constexpr double Step = 1.0 / 60.0;
			const int32 Count = FMath::Clamp(FMath::FloorToInt32(static_cast<double>(Clip->GetPlayLength()) / Step) + 1, 1, 600);
			TArray<double> Falling;  // the lower foot with the root's own fall
			TArray<double> Drawn;    // the lower foot as drawn
			TArray<double> Legs;     // how far the hips are over it: how straight the legs are
			double FallGround = TNumericLimits<double>::Max();
			for (int32 I = 0; I < Count; ++I)
			{
				const double T = I * Step;
				Falling.Add(FMath::Min(PawnMotionBoneAt(*Clip, FootL, T).Z, PawnMotionBoneAt(*Clip, FootR, T).Z));
				Drawn.Add(FMath::Min(PawnTraverseDrawnBone(*Clip, FootL, T).Z, PawnTraverseDrawnBone(*Clip, FootR, T).Z));
				Legs.Add(PawnTraverseDrawnBone(*Clip, Pelvis, T).Z - Drawn[I]);
				FallGround = FMath::Min(FallGround, Falling[I]);
			}
			// The feet on the ground: the first moment the lower one is within 2.5 cm of the lowest it ever goes.
			int32 Contact = 0;
			while (Contact < Count - 1 && Falling[Contact] > FallGround + 2.5)
			{
				++Contact;
			}
			Result.FootGround = Drawn[Contact];
			for (int32 I = Contact; I < Count; ++I)
			{
				Result.FootGround = FMath::Min(Result.FootGround, Drawn[I]);
			}
			if (Contact > 0)
			{
				// The legs at their straightest up to a quarter second before that, and folded furthest up to 0.3 s after:
				// the fold starts at the last moment between the two they are still within 3 cm of their straightest.
				int32 Lowest = Contact;
				for (int32 I = Contact; I < FMath::Min(Count, Contact + 19); ++I)
				{
					Lowest = Legs[I] < Legs[Lowest] ? I : Lowest;
				}
				int32 Straight = FMath::Max(0, Contact - 15);
				for (int32 I = Straight; I <= Lowest; ++I)
				{
					Straight = Legs[I] > Legs[Straight] ? I : Straight;
				}
				int32 Fold = Straight;
				for (int32 I = Straight; I <= Lowest; ++I)
				{
					Fold = Legs[I] >= Legs[Straight] - 3.0 ? I : Fold;
				}
				Result.Fold = static_cast<float>(Fold * Step);
			}
		}
		Known.Add(Clip, Result);
		return Result;
	}

	/** The jump's landing (seconds): it starts this long before the ground, blends in over at most this (done before the
	 *  feet are down), and blends back to the walk or run over this. */
	constexpr float PawnJumpLandLead = 0.2f;
	constexpr float PawnJumpLandBlendIn = 0.15f;
	/** Once down, the feet's placing on the ground (RefreshJumpFeet) is let go over this: the clip's own feet stand there. */
	constexpr float PawnJumpFeetLetGo = 0.25f;
	/** The most the feet's placing moves the body (cm): only a broken pose asks for more. */
	constexpr double PawnJumpFeetMost = 60.0;
	/** The lower foot's height in the body mesh's own space (cm): where the pose has it, whatever the body is lifted by. */
	double PawnJumpLowerFoot(const USkeletalMeshComponent* Mesh)
	{
		if (!Mesh || Mesh->GetBoneIndex(TEXT("foot_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("foot_r")) == INDEX_NONE)
		{
			return 0.0;
		}
		const FTransform ToMesh = Mesh->GetComponentTransform();
		const double L = ToMesh.InverseTransformPosition(Mesh->GetSocketLocation(TEXT("foot_l"))).Z * ToMesh.GetScale3D().Z;
		const double R = ToMesh.InverseTransformPosition(Mesh->GetSocketLocation(TEXT("foot_r"))).Z * ToMesh.GetScale3D().Z;
		return FMath::Min(L, R);
	}
	constexpr float PawnJumpLandBlendOut = 0.3f;
	/** The take-off clip blends in over this (seconds): standing at once, out of a stride slower (it starts where the
	 *  stride is, PawnJumpStartFor, so nothing waits for it). */
	constexpr float PawnJumpStartBlendStand = 0.08f;
	constexpr float PawnJumpStartBlendStride = 0.2f;
	/** The take-off clip may start this far into itself (seconds) to meet the stride. */
	constexpr float PawnJumpStartLatest = 0.2f;
	constexpr float PawnJumpStartStep = 1.0f / 60.0f;

	/** Both feet from the hips (cm, component space, left then right) at each PawnJumpStartStep of a take-off clip's first
	 *  PawnJumpStartLatest seconds, read off its bones once and kept. */
	const TArray<TPair<FVector, FVector>>& PawnJumpStartFeet(const UAnimSequence& Clip)
	{
		static TMap<TWeakObjectPtr<const UAnimSequence>, TArray<TPair<FVector, FVector>>> Known;
		if (const TArray<TPair<FVector, FVector>>* Found = Known.Find(&Clip))
		{
			return *Found;
		}
		TArray<TPair<FVector, FVector>> Feet;
		if (const USkeleton* Skeleton = Clip.GetSkeleton())
		{
			const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
			const int32 FootL = Ref.FindBoneIndex(TEXT("foot_l"));
			const int32 FootR = Ref.FindBoneIndex(TEXT("foot_r"));
			const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis"));
			if (FootL != INDEX_NONE && FootR != INDEX_NONE && Pelvis != INDEX_NONE)
			{
				const int32 Count = FMath::RoundToInt32(PawnJumpStartLatest / PawnJumpStartStep) + 1;
				for (int32 I = 0; I < Count; ++I)
				{
					const double T = FMath::Min(static_cast<double>(I) * PawnJumpStartStep, static_cast<double>(Clip.GetPlayLength()));
					const FVector Hips = PawnTraverseDrawnBone(Clip, Pelvis, T);
					Feet.Emplace(PawnTraverseDrawnBone(Clip, FootL, T) - Hips, PawnTraverseDrawnBone(Clip, FootR, T) - Hips);
				}
			}
		}
		return Known.Add(&Clip, MoveTemp(Feet));
	}

	/** The take-off clip for this pace, and how far into it to start (OutFrom, seconds). Out of a stride it is the left- or
	 *  the right-footed one, whichever has its feet closest to where the body's are now. Until 2026-12-22 it was always the
	 *  left-footed one from its start: at half of all strides the legs then swapped over in 0.1 s (a foot 45 cm off its line
	 *  in one 40 ms frame, PC run). */
	UAnimSequence* PawnJumpStartFor(const USkeletalMeshComponent* Mesh, float Speed, float& OutFrom)
	{
		OutFrom = 0.0f;
		const TCHAR* const Gait = PawnJumpGait(Speed);
		UAnimSequence* Best = PawnJumpAnimation(FString::Printf(TEXT("M_Neutral_Jump_F_Start_%s_Lfoot"), Gait));
		if (Speed < 60.0f || !Best || !Mesh || Mesh->GetBoneIndex(TEXT("pelvis")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("foot_l")) == INDEX_NONE ||
			Mesh->GetBoneIndex(TEXT("foot_r")) == INDEX_NONE)
		{
			return Best;
		}
		const FVector Hips = Mesh->GetSocketTransform(TEXT("pelvis"), RTS_Component).GetLocation();
		const FVector Left = Mesh->GetSocketTransform(TEXT("foot_l"), RTS_Component).GetLocation() - Hips;
		const FVector Right = Mesh->GetSocketTransform(TEXT("foot_r"), RTS_Component).GetLocation() - Hips;
		UAnimSequence* const Clips[] = {Best, PawnJumpAnimation(FString::Printf(TEXT("M_Neutral_Jump_F_Start_%s_Rfoot"), Gait))};
		double Closest = TNumericLimits<double>::Max();
		for (UAnimSequence* Clip : Clips)
		{
			if (!Clip)
			{
				continue;
			}
			const TArray<TPair<FVector, FVector>>& Feet = PawnJumpStartFeet(*Clip);
			for (int32 I = 0; I < Feet.Num(); ++I)
			{
				const double Off = FVector::DistSquared(Feet[I].Key, Left) + FVector::DistSquared(Feet[I].Value, Right);
				if (Off < Closest)
				{
					Closest = Off;
					Best = Clip;
					OutFrom = static_cast<float>(I) * PawnJumpStartStep;
				}
			}
		}
		return Best;
	}

	/** How long before the ground this landing clip starts: PawnJumpLandLead, less if its fold comes sooner. */
	float PawnJumpLeadOf(float Fold)
	{
		return FMath::Clamp(Fold, 0.05f, PawnJumpLandLead);
	}
}

float ASimPawnActor::JumpTotalSeconds() const
{
	return JumpLiftDelay + kJumpSeconds * FMath::Sqrt(JumpFactor);
}

bool ASimPawnActor::StartJump()
{
	USimPawnAnimInstance* Anim = GetAnim();
	if (IsJumping() || bRagdoll || StanceHeight < 0.9f || RollProgress > 0.0f || !Anim)
	{
		return false;
	}
	JumpAge = 0.0f;
	JumpSpeed = GroundSpeed;
	JumpFactor = FMath::Clamp(JumpHeightFactor, 0.5f, 3.0f);
	bJumpFalling = false;
	bJumpLanding = false;
	JumpLandLegsLeft = 0.0f;
	JumpStartLength = 0.0f;
	JumpLiftDelay = 0.0f;
	JumpFootStart = PawnJumpLowerFoot(Body);  // the lower foot, before the take-off clip moves it
	JumpFeetShift = 0.0;
	JumpSinceDown = 0.0f;
	float StartFrom = 0.0f;
	FString StartName = TEXT("none");
	if (UAnimSequence* Start = PawnJumpStartFor(Body, JumpSpeed, StartFrom))
	{
		if (Anim->PlaySlotAnimationAsDynamicMontage(Start, FAnimSlotGroup::DefaultSlotName,
				JumpSpeed < 60.0f ? PawnJumpStartBlendStand : PawnJumpStartBlendStride, 0.15f, 1.0f, 1, -1.0f, StartFrom))
		{
			StartName = Start->GetName();
			JumpStartLength = Start->GetPlayLength() - StartFrom;
			// The body goes up when the clip's feet push off, not while they are still on the ground (it floated up off
			// planted feet). At most 0.25 s: Space should still feel at once. The left-footed clip's own push off for both
			// (the right-footed walk's heels hardly rise, which reads as none), less what is skipped of the clip.
			const UAnimSequence* Timed = PawnJumpAnimation(FString::Printf(TEXT("M_Neutral_Jump_F_Start_%s_Lfoot"), PawnJumpGait(JumpSpeed)));
			JumpLiftDelay = FMath::Max(0.0f, FMath::Min(0.25f, PawnJumpTakeOff(Timed)) - StartFrom);
		}
	}
	// The landing for the pace it jumped at, picked now so its touch-down can be lined up with the ground.
	JumpLandClip = PawnJumpAnimation(FString::Printf(TEXT("M_Neutral_Jump_F_Land_%s_Light_Lfoot"), PawnJumpGait(JumpSpeed)));
	SetJumpLanding();
	LastJumpTiming = FString::Printf(TEXT("take-off %s from %.3f s, lift after %.3f s, flight %.3f s, landing %s touching down %.3f s in, feet standing %.1f cm up"),
		*StartName, StartFrom, JumpLiftDelay,
		kJumpSeconds * FMath::Sqrt(JumpFactor), JumpLandClip.IsValid() ? *JumpLandClip->GetName() : TEXT("none"), JumpLandFold, JumpFootGround);
	ActionEndSeconds = 0.0;
	++JumpsPlayed;
	return true;
}

void ASimPawnActor::SetJumpLanding()
{
	const FPawnLanding Landing = PawnLandingOf(JumpLandClip.Get());
	JumpLandFold = Landing.Fold;
	// The ground, as the height of a standing foot's ankle: the landing clip's own. The lower foot when it jumped says it
	// only if it was planted: taking off in mid stride it can be 20 cm up, and the body landed that far into the ground.
	const double Clips = Landing.FootGround * (Body ? Body->GetComponentScale().Z : 1.0);
	JumpFootGround = JumpLandClip.IsValid() ? FMath::Min(JumpFootStart, Clips) : JumpFootStart;
}

double ASimPawnActor::JumpFeetWanted() const
{
	// The feet, not the hips, meet the ground (PC check 2026-11-28: the standing landing came down with its feet 18 cm up,
	// the take-off's crouch put a foot 9 cm into the ground). Near the ground the body is set so its lower foot is where
	// the arc says; high in the air the arc is the hips' (legs tuck as they like). Once down it is let go softly: the
	// clip's own feet stand on the ground, and a stride's lifted foot must not pull the body down.
	const auto Smooth = [](float X) { X = FMath::Clamp(X, 0.0f, 1.0f); return X * X * (3.0f - 2.0f * X); };
	const float W = IsJumping() ? 1.0f - FMath::Clamp(GetJumpHeight() / FMath::Max(1.0f, kJumpHeight * JumpFactor), 0.0f, 1.0f)
								: 1.0f - JumpSinceDown / PawnJumpFeetLetGo;
	// From where the lower foot was as it jumped (a stride's may be up in the air) to the ground, over the push off.
	const double Ground = FMath::Lerp(JumpFootStart, JumpFootGround, static_cast<double>(IsJumping() ? Smooth(JumpAge / 0.2f) : 1.0f));
	return -FMath::Clamp(PawnJumpLowerFoot(Body) - Ground, -PawnJumpFeetMost, PawnJumpFeetMost) * Smooth(W);
}

void ASimPawnActor::RefreshJumpFeet()
{
	// With this frame's pose worked out: read a frame late, the landing's feet swung 5 to 18 cm off the ground as it
	// blended in (PC logs 2026-12-19), the more the slower the frames.
	if (!Body || bRagdoll || (!IsJumping() && JumpLandLegsLeft <= 0.0f))
	{
		return;
	}
	const double Exact = JumpFeetWanted();
	Body->SetRelativeLocation(Body->GetRelativeLocation() + FVector(0.0, 0.0, Exact - JumpFeetShift));
	JumpFeetShift = Exact;
}

void ASimPawnActor::OnBonesFinal()
{
	RefreshTraverseSetBack();
	RefreshJumpFeet();
}

void ASimPawnActor::CancelJump()
{
	if (!IsJumping())
	{
		return;
	}
	JumpCancelHeight = GetJumpHeight() + static_cast<float>(JumpFeetShift);  // as high as the body is drawn, feet placed and all
	JumpFeetShift = 0.0;
	JumpCancelAge = 0.0f;
	JumpCancelSeconds = kJumpCancelSeconds;
	bJumpEasedToLanding = false;
	bJumpAttackPending = true;
	JumpAge = -1.0f;
	bJumpFalling = false;
	bJumpLanding = false;
	JumpLandLegsLeft = 0.0f;
}

void ASimPawnActor::MarkJumpAttack()
{
	if (!IsJumping())
	{
		return;
	}
	bJumpAttackPending = true;
	JumpAttackWait = 0.0f;
}

void ASimPawnActor::JumpFitsClip(const UAnimSequence& Clip, float From, float Rate)
{
	// sneed 2026-11-28 ("the jump attack is bad"): the attack's clip has its own jump in it (the mid-air slam starts with
	// the hips 1.6 m up), and the jump's height on top of it threw the body 70 cm higher at once. The height left from the
	// jump is set so the hips go on from where they are, then eased out by the moment the clip's feet come down.
	bJumpAttackPending = false;
	const USkeletalMeshComponent* Mesh = Body;
	const USkeleton* Skeleton = Clip.GetSkeleton();
	if (!Mesh || !Skeleton || Mesh->GetBoneIndex(TEXT("pelvis")) == INDEX_NONE)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis"));
	const int32 FootL = Ref.FindBoneIndex(TEXT("foot_l"));
	const int32 FootR = Ref.FindBoneIndex(TEXT("foot_r"));
	if (Pelvis == INDEX_NONE || FootL == INDEX_NONE || FootR == INDEX_NONE)
	{
		return;
	}
	const double Scale = Mesh->GetComponentScale().Z;
	const double Now = GetJumpHeight();
	const bool bPlacingFeet = IsJumping() || JumpLandLegsLeft > 0.0f;
	// Still in the air (MarkJumpAttack kept the jump going until this clip came): the jump ends here, its height taken
	// over below, so nothing drops in the frames between the press and the clip.
	if (IsJumping())
	{
		JumpAge = -1.0f;
		bJumpFalling = false;
	}
	// The attack's clip has its own landing: the jump's (started early so its feet meet the ground) gives way to it.
	bJumpLanding = false;
	JumpLandLegsLeft = 0.0f;
	// Where the hips are drawn now, and where the clip's first frame would draw them with no height added.
	const double HipsNow = Mesh->GetSocketLocation(TEXT("pelvis")).Z;
	const double HipsClip = Mesh->GetComponentLocation().Z - Now - (bPlacingFeet ? JumpFeetShift : 0.0) + PawnMotionBoneAt(Clip, Pelvis, From).Z * Scale;
	// The clip's feet come down: the first moment its lower foot is back within 4 cm of where it ends.
	const double End = FMath::Max(static_cast<double>(From), static_cast<double>(Clip.GetPlayLength()) - 0.02);
	const double Ground = FMath::Min(PawnMotionBoneAt(Clip, FootL, End).Z, PawnMotionBoneAt(Clip, FootR, End).Z);
	double Land = End;
	for (double T = From; T <= End; T += 1.0 / 30.0)
	{
		if (FMath::Min(PawnMotionBoneAt(Clip, FootL, T).Z, PawnMotionBoneAt(Clip, FootR, T).Z) <= Ground + 4.0)
		{
			Land = T;
			break;
		}
	}
	JumpCancelHeight = static_cast<float>(HipsNow - HipsClip);
	JumpFeetShift = 0.0;
	JumpCancelAge = 0.0f;
	// At least a quarter of a second: a grounded clip (the jumping heavy's chop, the jump attack's lunge) lands the body
	// at once, and 45 cm in 0.12 s read as a drop, not a landing (sneed 2026-11-28: "make the landing natural").
	JumpCancelSeconds = FMath::Max(0.25f, static_cast<float>(Land - From) / FMath::Max(0.05f, Rate));
	bJumpEasedToLanding = true;
	++JumpsFitted;
	LastJumpFit = FString::Printf(TEXT("%s from %.2f: height %.0f cm eased out over %.2f s"), *Clip.GetName(), From, JumpCancelHeight, JumpCancelSeconds);
}

float ASimPawnActor::GetJumpHeight() const
{
	if (!IsJumping())
	{
		// A jump cut short by a jump attack comes down smoothly (an ease out over kJumpCancelSeconds), or, fitted to the
		// attack's clip, eased in and out until the clip's feet land (it may start below nought: a clip that starts higher
		// in the air than the jump was).
		const float T = FMath::Clamp(JumpCancelAge / FMath::Max(0.05f, JumpCancelSeconds), 0.0f, 1.0f);
		return bJumpEasedToLanding ? JumpCancelHeight * (1.0f - T * T * (3.0f - 2.0f * T)) : JumpCancelHeight * (1.0f - T) * (1.0f - T);
	}
	// A thrown body: up at the speed that reaches kJumpHeight halfway through, back down by kJumpSeconds. A higher jump
	// (the lineage's factor) takes longer by its square root, as a thrown body does. It leaves the ground only once the
	// take-off clip's feet push off (JumpLiftDelay).
	const float T = FMath::Clamp((JumpAge - JumpLiftDelay) / (kJumpSeconds * FMath::Sqrt(JumpFactor)), 0.0f, 1.0f);
	return 4.0f * kJumpHeight * JumpFactor * T * (1.0f - T);
}

void ASimPawnActor::StartJumpLanding(float Lead, float FrameSeconds)
{
	USimPawnAnimInstance* Anim = GetAnim();
	bJumpLanding = true;
	if (USoundSubsystem* Sound = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr)
	{
		Sound->PlayCue(TEXT("Land_Soft"), GetActorLocation());
	}
	if (!Anim)
	{
		return;
	}
	// The landing for how fast it is going now (it may have slowed or set off in the air).
	if (UAnimSequence* Now = PawnJumpAnimation(FString::Printf(TEXT("M_Neutral_Jump_F_Land_%s_Light_Lfoot"), PawnJumpGait(GroundSpeed))))
	{
		JumpLandClip = Now;
		SetJumpLanding();
	}
	UAnimSequence* Land = JumpLandClip.Get();
	if (!Land)
	{
		Anim->StopSlotAnimation(PawnJumpLandBlendOut, FAnimSlotGroup::DefaultSlotName);
		return;
	}
	// Started so its legs begin to fold under the weight exactly as the body reaches the ground: `Lead` seconds before it,
	// at the moment of the clip that far ahead of its fold (sneed 2026-11-28: the body landed while the falling pose still
	// held the feet up, then the landing snapped them down; 2026-12-04: "a 2nd landing on the spot").
	// The mesh ticks after this and plays the new clip on by this very frame's time, so it starts one frame earlier still:
	// without that the knees gave a frame before the ground was there, and the hips went 469 cm/s for a frame (the fall's
	// speed and the knees' at once, PC run 2026-12-22).
	const float StartAt = FMath::Max(0.0f, JumpLandFold - Lead - FrameSeconds);
	const float BlendIn = FMath::Clamp(Lead * 0.75f, 0.03f, PawnJumpLandBlendIn);
	if (Anim->PlaySlotAnimationAsDynamicMontage(Land, FAnimSlotGroup::DefaultSlotName, BlendIn, PawnJumpLandBlendOut, 1.0f, 1, -1.0f, StartAt))
	{
		// It plays on to its end standing (the knees take the weight and straighten), a short way when moving (through the
		// knees' give, then the run takes over in stride); its legs stay its own through the blend back out.
		const float Rest = FMath::Max(0.1f, Land->GetPlayLength() - StartAt - PawnJumpLandBlendOut);
		const float Keep = GroundSpeed < 60.0f ? Rest : FMath::Min(Rest, Lead + 0.3f);
		ActionEndSeconds = Keep;
		JumpLandLegsLeft = Keep + PawnJumpLandBlendOut;
	}
}

void ASimPawnActor::AdvanceJump(float GameDelta)
{
	if (JumpLandLegsLeft > 0.0f)
	{
		JumpLandLegsLeft = FMath::Max(0.0f, JumpLandLegsLeft - GameDelta);
	}
	if (!IsJumping())
	{
		JumpSinceDown += GameDelta;
		JumpCancelAge += GameDelta;
		if (JumpCancelAge >= JumpCancelSeconds)
		{
			JumpCancelHeight = 0.0f;
			bJumpEasedToLanding = false;
		}
		if (JumpCancelAge > 0.3f)
		{
			bJumpAttackPending = false;  // no clip came
		}
		return;
	}
	USimPawnAnimInstance* Anim = GetAnim();
	JumpAge += GameDelta;
	if (bJumpAttackPending)
	{
		JumpAttackWait += GameDelta;
		if (JumpAttackWait > 0.35f)
		{
			bJumpAttackPending = false;  // the sim took no attack: an ordinary jump to the end
		}
	}
	const float Left = JumpTotalSeconds() - JumpAge;
	// How long before the ground the landing clip starts.
	const float Lead = PawnJumpLeadOf(JumpLandFold);
	// The take-off animation runs out before the ground comes: the fall loop holds the body in the air.
	if (Anim && !bJumpFalling && !bJumpLanding && JumpAge > JumpStartLength - 0.15f && Left > Lead + 0.1f)
	{
		bJumpFalling = true;
		if (UAnimSequence* Fall = PawnJumpAnimation(TEXT("M_Neutral_Jump_Loop_Fall")))
		{
			Anim->PlaySlotAnimationAsDynamicMontage(Fall, FAnimSlotGroup::DefaultSlotName, 0.15f, 0.1f, 1.0f, 100);
		}
	}
	if (!bJumpLanding && Left <= Lead)
	{
		StartJumpLanding(FMath::Max(0.0f, Left), GameDelta);
	}
	if (Left <= 0.0f)
	{
		JumpAge = -1.0f;  // on the ground: the landing clip plays on (StartJumpLanding)
		JumpSinceDown = -Left;
		bJumpFalling = false;
		bJumpLanding = false;
	}
}

void ASimPawnActor::ApplyLooks(USimPawnSubsystem& Pawns, const FSimPawnLooks& InLooks)
{
	if (bHasLooks && Looks == InLooks)
	{
		return;
	}
	Looks = InLooks;
	bHasLooks = true;

	// Height: the whole pawn, MetaHuman and horns included, scales with the mannequin.
	Body->SetRelativeScale3D(FVector(GetBodyScale()));
	if (Looks.MakeHuman != AppliedMakeHuman || bMetaHumanHeadMesh != bAppliedHeadMesh)
	{
		ApplyMakeHuman(Pawns);
	}

	for (USkeletalMeshComponent* Mesh : ShapedMeshes)
	{
		for (const TPair<FName, float>& Morph : Looks.MorphWeights())
		{
			Mesh->SetMorphTarget(Morph.Key, Morph.Value);
		}
	}
	// The shaped face's neck follows the body type too (the real body); a face without those morphs ignores them.
	if (FaceMesh)
	{
		for (const TPair<FName, float>& Morph : Looks.MorphWeights())
		{
			FaceMesh->SetMorphTarget(Morph.Key, Morph.Value);
		}
	}
	const FVector Skin(Looks.Skin.R, Looks.Skin.G, Looks.Skin.B);
	for (USkeletalMeshComponent* Mesh : SkinMeshes)
	{
		Mesh->SetCustomPrimitiveDataVector3(PawnLooksSkinDataIndex, Skin);
	}
	if (FaceMesh)
	{
		ApplyFace(Pawns);
	}
	// Strand hair, eyebrows and beards: the MetaHuman hair material is coloured by melanin and redness.
	const float Melanin = StrandHairMelanin(Looks.Hair.GetLuminance());
	const float Redness = FMath::Clamp((Looks.Hair.R - Looks.Hair.B) / FMath::Max(Looks.Hair.R, 0.01f), 0.0f, 1.0f) * 0.8f;
	for (USceneComponent* Groom : Grooms)
	{
		if (UMeshComponent* Mesh = Cast<UMeshComponent>(Groom); Mesh && Groom->GetName() != TEXT("Fuzz") && Groom->GetName() != TEXT("Eyelashes"))
		{
			Mesh->SetScalarParameterValueOnMaterials(TEXT("HairMelanin"), Melanin);
			Mesh->SetScalarParameterValueOnMaterials(TEXT("HairRedness"), Redness);
		}
	}
	if (HairCardsMaterial)
	{
		HairCardsMaterial->SetVectorParameterValue(PawnFacesParamHairColor, Looks.Hair);
	}

	// The clothes and the skin under them share the body's shape and the pawn's skin colour.
	for (UMaterialInstanceDynamic* BareSkin : BareSkins)
	{
		BareSkin->SetVectorParameterValue(PawnLooksParamSkinColor, Looks.Skin);
	}
	for (USkeletalMeshComponent* Layer : BareLayer)
	{
		Layer->SetCustomPrimitiveDataVector3(0, FVector(Looks.Skin.R, Looks.Skin.G, Looks.Skin.B));
		for (const TPair<FName, float>& Morph : Looks.MorphWeights())
		{
			Layer->SetMorphTarget(Morph.Key, Morph.Value);
		}
	}
	for (UMeshComponent* Worn : WornMeshes)
	{
		if (USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Worn))
		{
			for (const TPair<FName, float>& Morph : Looks.MorphWeights())
			{
				Skinned->SetMorphTarget(Morph.Key, Morph.Value);
			}
		}
	}

	// Horns on the head bone of whichever body shows, placed in its reference pose.
	for (UStaticMeshComponent* Horn : Horns)
	{
		if (Horn)
		{
			Horn->DestroyComponent();
		}
	}
	Horns.Reset();
	UStaticMesh* HornMesh = Looks.HornLength > 0.0f ? Pawns.GetHornMesh() : nullptr;
	USkeletalMeshComponent* Head = MetaHumanBody ? MetaHumanBody.Get() : Body.Get();
	const USkeletalMesh* HeadMesh = Head ? Head->GetSkeletalMeshAsset() : nullptr;
	const int32 HeadBone = HeadMesh ? HeadMesh->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
	if (HornMesh && HeadBone != INDEX_NONE)
	{
		const FTransform HeadRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(HeadMesh->GetRefSkeleton(), HeadBone);
		const float Thickness = Looks.HornRadius / PawnHornMeshRadius;
		for (const float Side : {-1.0f, 1.0f})
		{
			UStaticMeshComponent* Horn = NewObject<UStaticMeshComponent>(this);
			Horn->SetStaticMesh(HornMesh);
			Horn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Horn->SetCanEverAffectNavigation(false);
			Horn->SetCastShadow(true);
			const FTransform InMesh(FRotator(-Side * PawnHornTilt, 0.0, 0.0), FVector(Side * Looks.HornSpread, PawnHornForward, PawnHornUp),
				FVector(Thickness, Thickness, Looks.HornLength));
			Horn->SetupAttachment(Head, TEXT("head"));
			Horn->SetRelativeTransform(InMesh.GetRelativeTransform(HeadRef));
			Horn->RegisterComponent();
			Horn->SetCustomPrimitiveDataVector3(PawnLooksSkinDataIndex, FVector(Looks.HornColor.R, Looks.HornColor.G, Looks.HornColor.B));
			Horns.Add(Horn);
		}
	}
	ApplyMarks();
}

// ---------------------------------------------------------------------------
// Faces, hair and marks (V2, V3; docs/design/looks.md).

void ASimPawnActor::ApplyCreatorLook(const FString& Text)
{
	const bool bBuilds = CreatorPeople::BuildsOn();
	const bool bRaces = CreatorPeople::RaceLooksOn();
	const bool bLifelike = IsLifelikeOn();
	const bool bClose = IsLifelikeCloseOn();
	const bool bLively = IsSkinLivelyOn();
	if (Text == AppliedCreatorLook && bBuilds == bAppliedBuilds && bRaces == bAppliedRaces && bLifelike == bAppliedLifelike && bClose == bAppliedLifelikeClose && bLively == bAppliedSkinLively)
	{
		return;
	}
	CreatorPeople::FLook Look;
	if (!CreatorPeople::Decode(Text, Look))
	{
		AppliedCreatorLook = Text;  // not a look: nothing to put on
		return;
	}
	if (CreatorPeople::Apply(Look, *this))
	{
		bAppliedBuilds = bBuilds;
		bAppliedRaces = bRaces;
		bAppliedLifelike = bLifelike;
		bAppliedLifelikeClose = bClose;
		bAppliedSkinLively = bLively;
		AppliedCreatorLook = Text;
	}
}

void ASimPawnActor::ApplyMakeHuman(USimPawnSubsystem& Pawns)
{
	AppliedMakeHuman = Looks.MakeHuman;
	bAppliedHeadMesh = bMetaHumanHeadMesh;
	AppliedCreatorLook.Reset();
	UIKRetargeter* Retargeter = nullptr;
	USkeletalMesh* Mesh = nullptr;
	if (bMetaHumanHeadMesh && !Looks.MakeHuman.IsEmpty())
	{
		// The base with a MetaHuman head mesh (MakeHumanArt "variantOf": the base's skeleton and materials); the base's
		// own retargeter drives it.
		UIKRetargeter* Unused = nullptr;
		Mesh = Pawns.GetMakeHumanMesh(Looks.MakeHuman + TEXT("MH"), Unused);
		if (Mesh)
		{
			Pawns.GetMakeHumanMesh(Looks.MakeHuman, Retargeter);
		}
	}
	if (!Mesh)
	{
		Mesh = Looks.MakeHuman.IsEmpty() ? nullptr : Pawns.GetMakeHumanMesh(Looks.MakeHuman, Retargeter);
	}
	if (!Mesh || !Retargeter)
	{
		if (!Looks.MakeHuman.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("MakeHuman character %s is not imported (run the MakeHumanArt commandlet, docs/design/makehuman.md)"), *Looks.MakeHuman);
		}
		if (MakeHumanMesh)
		{
			DestroyWorn();  // its garments go with it; the MetaHuman dresses again
			Apparel = FSimPawnApparel();
			GarmentCuts.Reset();
			CoveredHairSections.Reset();
			CoveredPubicSections.Reset();
			bHeadwearDrawn = false;
			GarmentCoverBits = 0;
			bApparelApplied = false;
			DestroyHarpy();
			HarpyBody.Reset();
			DestroyKin();
			KinBody.Reset();
			DestroyRace();
			RaceBody.Reset();
			MakeHumanMesh->DestroyComponent();
			MakeHumanMesh = nullptr;
		}
		if (MetaHuman)
		{
			MetaHuman->SetActorHiddenInGame(false);
		}
		else
		{
			Body->SetVisibility(true, false);  // no MetaHuman either: the mannequin is the body again
		}
		return;
	}
	// The mannequin under the MakeHuman body keeps animating (the MakeHuman pose is retargeted from it) but is never drawn;
	// without a MetaHuman nothing else hid it, and it showed through as a red and blue figure (new game screen).
	Body->SetVisibility(false, false);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (!MakeHumanMesh)
	{
		// Attached to the hidden mannequin: the Game Animation Sample's generic retarget animation takes the pose of the mesh it is attached to.
		MakeHumanMesh = NewObject<USkeletalMeshComponent>(this, TEXT("MakeHuman"));
		MakeHumanMesh->SetupAttachment(Body);
		MakeHumanMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MakeHumanMesh->SetCanEverAffectNavigation(false);
		MakeHumanMesh->bReceivesDecals = true;
		MakeHumanMesh->RegisterComponent();
	}
	if (MakeHumanMesh->GetSkeletalMeshAsset() != Mesh)
	{
		// Garments are made per body: a new body puts its clothes on afresh (the pawn subsystem applies them again).
		DestroyWorn();
		Apparel = FSimPawnApparel();
		GarmentCuts.Reset();
		CoveredHairSections.Reset();
		CoveredPubicSections.Reset();
		bHeadwearDrawn = false;
		GarmentCoverBits = 0;
		SetMakeHumanCoverBits(0);
		bApparelApplied = false;
		// The old body's material overrides and hidden sections stay on the component across a mesh change, slot by slot
		// (sneed 2026-11-26: "when i switch genders the eyes disappear"): the woman's hidden hair slot is the man's eye
		// slot, so his eyes stayed hidden, and her hair's own material landed on another of his slots. A new body starts
		// clean; the looks put the right ones on again.
		MakeHumanMesh->EmptyOverrideMaterials();
		for (int32 Lod = 0; Lod < MakeHumanMesh->LODInfo.Num(); ++Lod)
		{
			MakeHumanMesh->ShowAllMaterialSections(Lod);
		}
	}
	MakeHumanMesh->SetSkeletalMeshAsset(Mesh);
	// Every creator body carries the cat kind's ears, claws and tail; its looks show them on that kind (CreatorApply). A body with
	// no such looks yet has none.
	const TArray<FName> BodySlots = MakeHumanMesh->GetMaterialSlotNames();
	for (int32 Slot = 0; Slot < BodySlots.Num(); ++Slot)
	{
		const FString SlotName = BodySlots[Slot].ToString();
		if (SlotName.Contains(TEXT("CatFur")) || SlotName.Contains(TEXT("CatEarInner")) || SlotName.Contains(TEXT("CatClaw")) || SlotName.Contains(MakeHumanLashLifeSlot))
		{
			MakeHumanMesh->ShowMaterialSection(Slot, 0, false, 0);
		}
	}
	// Everyone wears the 4K skin (sneed 2026-11-23: "default all pawns to 4k skin textures ... the one on the character
	// creator screen"): MakeHumanArt makes MI_MH_<base>_Skin4K beside the mesh's own 2K skin; the same look, denser detail.
	if (GPawnSkin4K.GetValueOnGameThread() != 0)
	{
		const FString SkinName = MakeHumanSkinName(Looks.MakeHuman);
		static TMap<FString, TWeakObjectPtr<UMaterialInterface>> PawnSkins4K;
		TWeakObjectPtr<UMaterialInterface>& Known = PawnSkins4K.FindOrAdd(SkinName);
		if (!Known.IsValid())
		{
			Known = LoadObject<UMaterialInterface>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinName + TEXT("4K")), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (UMaterialInterface* Skin4K = Known.Get())
		{
			for (int32 Slot = 0; Slot < MakeHumanMesh->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* Now = MakeHumanMesh->GetMaterial(Slot);
				if (Now && Now->GetName() == SkinName)
				{
					MakeHumanMesh->SetMaterial(Slot, Skin4K);
				}
			}
		}
	}
	MakeHumanMesh->SetAnimInstanceClass(UMakeHumanAnimInstance::StaticClass());
	if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()))
	{
		Anim->SetRetargeter(Retargeter);
	}
	MakeHumanMesh->SetCustomPrimitiveDataVector3(PawnLooksSkinDataIndex, FVector(Looks.Skin.R, Looks.Skin.G, Looks.Skin.B));
	if (MetaHuman)
	{
		MetaHuman->SetActorHiddenInGame(true);
	}
}

void ASimPawnActor::ApplyFace(USimPawnSubsystem& Pawns)
{
	if (!Looks.HasFace())
	{
		return;  // a pawn from an older save keeps Kellan's face, eyes and grooms
	}
	if (!AppliedFacePreset.IsNone())
	{
		FaceMesh->SetMorphTarget(AppliedFacePreset, 0.0f);
		AppliedFacePreset = NAME_None;
	}
	for (const TPair<FName, float>& Morph : Looks.FaceMorphWeights())
	{
		FaceMesh->SetMorphTarget(Morph.Key, Morph.Value);
	}
	if (!Looks.FacePreset.IsEmpty())
	{
		AppliedFacePreset = PawnFacesPresetMorph(Looks.bFemale, Looks.FacePreset);
	}
	if (UMaterialInterface* Eye = Cast<UMaterialInterface>(Pawns.GetFacesAsset(PawnFacesEyeInstanceName(Looks.Eyes))))
	{
		for (const int32 Slot : EyeSlots)
		{
			FaceMesh->SetMaterial(Slot, Eye);
		}
	}

	// V2b: the face texture, one of the gender's Creator preset skins picked by the face sliders (so it never changes for
	// a pawn); men can also keep Kellan's. Without the skins everyone keeps Kellan's.
	int32 Skins = 0;
	while (Skins < 64 && Pawns.GetFacesAsset(PawnFacesSkinName(Looks.bFemale, Skins)))
	{
		++Skins;
	}
	const float Sliders[] = {Looks.FaceShape, Looks.Brow, Looks.Nose, Looks.Jaw};
	const int32 Choices = Skins + (Looks.bFemale ? 0 : 1);
	const int32 SkinPick = Looks.FaceSkin >= 0 && Looks.FaceSkin < Skins ? Looks.FaceSkin
		: Choices > 0 ? static_cast<int32>(FCrc::MemCrc32(Sliders, sizeof(Sliders)) % static_cast<uint32>(Choices)) : 0;
	UMaterialInterface* FaceSkin = SkinPick < Skins ? Pawns.GetShinySkin(Cast<UMaterialInterface>(Pawns.GetFacesAsset(PawnFacesSkinName(Looks.bFemale, SkinPick)))) : nullptr;
	for (const TPair<int32, TObjectPtr<UMaterialInterface>>& Slot : FaceSkinSlots)
	{
		FaceMesh->SetMaterial(Slot.Key, FaceSkin ? FaceSkin : Slot.Value.Get());
	}

	SetGroom(Pawns, TEXT("Hair"), Looks.HairStyle == TEXT("Bald") ? FString() : PawnFacesGroomName(TEXT("Hair"), Looks.HairStyle));
	SetHairCards(Pawns);
	const bool bBeard = !Looks.Beard.IsEmpty() && Looks.Beard != TEXT("None");
	SetGroom(Pawns, TEXT("Beard"), bBeard ? PawnFacesGroomName(TEXT("Beard"), Looks.Beard) : FString());
	SetGroom(Pawns, TEXT("Mustache"), bBeard ? PawnFacesGroomName(TEXT("Moustache"), Looks.Beard) : FString());
	// Eyebrows: the brow slider picks among the gender's styles (finer first for women, plainer first for men).
	const TCHAR* Gender = Looks.bFemale ? TEXT("F") : TEXT("M");
	int32 Brows = 0;
	while (Brows < 16 && Pawns.GetFacesAsset(PawnFacesGroomName(TEXT("Brows"), FString::Printf(TEXT("%s%d"), Gender, Brows))))
	{
		++Brows;
	}
	if (Brows > 0)
	{
		const int32 Pick = FMath::Clamp(FMath::FloorToInt32(Looks.Brow * Brows), 0, Brows - 1);
		SetGroom(Pawns, TEXT("Eyebrows"), PawnFacesGroomName(TEXT("Brows"), FString::Printf(TEXT("%s%d"), Gender, Pick)));
	}
	RefreshGroomVisibility();
}

UMaterialInterface* ASimPawnActor::GetFaceSkin() const
{
	for (const TPair<int32, TObjectPtr<UMaterialInterface>>& Slot : FaceSkinSlots)
	{
		return FaceMesh ? FaceMesh->GetMaterial(Slot.Key) : nullptr;
	}
	return nullptr;
}

void ASimPawnActor::SetHairCards(USimPawnSubsystem& Pawns)
{
	// V2b: far pawns draw the style's hair cards (strands only show at full detail); none for bald, or without the assets.
	UStaticMesh* Mesh = Looks.HairStyle == TEXT("Bald") ? nullptr : Cast<UStaticMesh>(Pawns.GetFacesAsset(PawnFacesHairCardsName(Looks.HairStyle)));
	if (Mesh && !HairCards && FaceMesh)
	{
		HairCards = NewObject<UStaticMeshComponent>(this, TEXT("HairCards"));
		HairCards->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HairCards->SetCanEverAffectNavigation(false);
		HairCards->SetCastShadow(false);
		HairCards->SetupAttachment(FaceMesh, TEXT("head"));
		HairCards->RegisterComponent();
	}
	if (HairCards)
	{
		HairCards->SetStaticMesh(Mesh);
		if (Mesh && Mesh->GetMaterial(0))
		{
			HairCardsMaterial = UMaterialInstanceDynamic::Create(Mesh->GetMaterial(0), HairCards);
			HairCardsMaterial->SetVectorParameterValue(PawnFacesParamHairColor, Looks.Hair);
			HairCards->SetMaterial(0, HairCardsMaterial);
		}
	}
}

void ASimPawnActor::SetGroom(USimPawnSubsystem& Pawns, FName Component, const FString& GroomName)
{
	UGroomComponent* Groom = nullptr;
	for (USceneComponent* Candidate : Grooms)
	{
		if (Candidate && Candidate->GetFName() == Component)
		{
			Groom = Cast<UGroomComponent>(Candidate);
		}
	}
	if (!Groom)
	{
		return;
	}
	// A style the commandlet made no groom for (a moustache has no beard) draws none.
	UGroomAsset* Asset = GroomName.IsEmpty() ? nullptr : Cast<UGroomAsset>(Pawns.GetFacesAsset(GroomName));
	UGroomBindingAsset* Binding = Asset ? Cast<UGroomBindingAsset>(Pawns.GetFacesAsset(PawnFacesBindingName(GroomName))) : nullptr;
	if (Groom->GroomAsset != Asset || Groom->BindingAsset != Binding)
	{
		// Both stay loaded a while: Unreal may still be fetching the old one's strands (StrandHairHold).
		StrandHairHold(Groom->GroomAsset);
		StrandHairHold(Asset);
		Groom->SetGroomAsset(Asset, Binding);
	}
	if (Asset)
	{
		EmptyGrooms.Remove(Component);
	}
	else
	{
		EmptyGrooms.Add(Component);
	}
}

FString ASimPawnActor::GetGroomName(FName Component) const
{
	for (const USceneComponent* Candidate : Grooms)
	{
		const UGroomComponent* Groom = Cast<UGroomComponent>(Candidate);
		if (Groom && Groom->GetFName() == Component)
		{
			return Groom->GroomAsset && !EmptyGrooms.Contains(Component) ? Groom->GroomAsset->GetName() : FString();
		}
	}
	return FString();
}

void ASimPawnActor::RefreshGroomVisibility()
{
	const bool bHeadOff = (SeveredShown & colony::kSeveredHead) != 0;  // the hair went with the head
	for (USceneComponent* Groom : Grooms)
	{
		if (Groom)
		{
			// Hair under a helmet or a tuque stays hidden at every detail.
			const bool bCovered = bHairHidden && Groom->GetName().Contains(TEXT("Hair"));
			Groom->SetVisibility(!bHeadOff && Detail == ESimPawnDetail::Full && !bCovered && !EmptyGrooms.Contains(Groom->GetFName()));
		}
	}
	// Hair cards stand in for the hair strands away from full detail.
	if (HairCards)
	{
		HairCards->SetVisibility(!bHeadOff && Detail != ESimPawnDetail::Full && !bHairHidden && HairCards->GetStaticMesh() != nullptr && GPawnsHairCards.GetValueOnGameThread() != 0);
	}
}

namespace
{
	// Where marks go on the MetaHuman body (its reference pose, mesh space: cm, +Y forward, +Z up): a region is a chain of
	// bones the mark's `v` runs along, with the body's radius there; `u` goes once around (0 the front).
	struct FPawnMarkRegion
	{
		TArray<FName> Bones;
		TArray<float> Radius;  // at each bone
	};

	const FPawnMarkRegion& PawnMarkRegion(uint8 Region)
	{
		static const FPawnMarkRegion Regions[] = {
			{{TEXT("neck_02"), TEXT("head")}, {8.5f, 9.0f}},                                     // Face (front half only)
			{{TEXT("neck_01"), TEXT("neck_02")}, {6.0f, 5.5f}},                                  // Neck
			{{TEXT("spine_01"), TEXT("spine_03"), TEXT("spine_05")}, {14.0f, 14.0f, 15.0f}},     // Torso
			{{TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")}, {5.5f, 4.2f, 3.2f}},      // LeftArm
			{{TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")}, {5.5f, 4.2f, 3.2f}},      // RightArm
			{{TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")}, {8.5f, 5.8f, 4.5f}},             // LeftLeg
			{{TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}, {8.5f, 5.8f, 4.5f}},             // RightLeg
		};
		return Regions[FMath::Min<int32>(Region, UE_ARRAY_COUNT(Regions) - 1)];
	}

	constexpr float PawnTattooHalfSize = 4.0f;   // cm, before the mark's size
	constexpr float PawnScarHalfSize = 3.0f;
	const FLinearColor PawnTattooInk(0.012f, 0.016f, 0.03f);
	// Marks fade out when the pawn is smaller than this share of the screen.
	constexpr float PawnMarkFadeScreenSize = 0.004f;
}

void ASimPawnActor::ApplyMarks()
{
	for (UDecalComponent* Decal : MarkDecals)
	{
		if (Decal)
		{
			Decal->DestroyComponent();
		}
	}
	MarkDecals.Reset();
	USkeletalMeshComponent* Skin = MetaHumanBody.Get();
	const USkeletalMesh* SkinMesh = Skin ? Skin->GetSkeletalMeshAsset() : nullptr;
	const bool bAny = bHasLooks && Looks.HasFace() && (Looks.BodyHair > 0.05f || !Looks.Tattoos.IsEmpty() || !Looks.Scars.IsEmpty());
	// The skin draws into custom depth so the marks land only where skin is the nearest surface (not on clothes).
	const bool bDraw = bAny && MarkMaterial && SkinMesh && Detail == ESimPawnDetail::Full;
	for (USkeletalMeshComponent* Mesh : TArray<USkeletalMeshComponent*>{MetaHumanBody.Get(), FaceMesh.Get()})
	{
		if (Mesh)
		{
			Mesh->SetRenderCustomDepth(bDraw);
		}
	}
	for (USkeletalMeshComponent* Layer : BareLayer)
	{
		Layer->SetRenderCustomDepth(bDraw);
	}
	if (!bDraw)
	{
		return;
	}

	const FReferenceSkeleton& Ref = SkinMesh->GetRefSkeleton();
	const auto Place = [&](uint8 Region, float U, float V, float HalfSize, UTexture* Mask, const FLinearColor& Color, float Opacity)
	{
		const FPawnMarkRegion& Chain = PawnMarkRegion(Region);
		TArray<int32> Bones;
		for (const FName& Name : Chain.Bones)
		{
			Bones.Add(Ref.FindBoneIndex(Name));
		}
		if (!Mask || Bones.Contains(INDEX_NONE))
		{
			return;
		}
		// Along the chain: which segment, and how far along it.
		const float Along = FMath::Clamp(V, 0.0f, 1.0f) * (Bones.Num() - 1);
		const int32 Segment = FMath::Min(FMath::FloorToInt32(Along), Bones.Num() - 2);
		const float T = Along - Segment;
		const FTransform A = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bones[Segment]);
		const FTransform B = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bones[Segment + 1]);
		const FVector Axis = (B.GetLocation() - A.GetLocation()).GetSafeNormal();
		const FVector OnAxis = FMath::Lerp(A.GetLocation(), B.GetLocation(), T);
		const float Radius = FMath::Lerp(Chain.Radius[Segment], Chain.Radius[Segment + 1], T);
		// Around: the face only has a front half; elsewhere u goes once around, 0 at the front (+Y).
		const float Angle = Region == static_cast<uint8>(colony::BodyRegion::Face) ? (U - 0.5f) * PI : U * 2.0f * PI;
		FVector Front = FVector::YAxisVector - Axis * FVector::DotProduct(FVector::YAxisVector, Axis);
		Front = Front.IsNearlyZero() ? FVector::ZAxisVector : Front.GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Axis, Front);
		const FVector Out = Front * FMath::Cos(Angle) + Side * FMath::Sin(Angle);
		// The decal projects along its X: into the body, centred on the skin, deep enough for a heavy body's belly.
		const FMatrix Frame = FRotationMatrix::MakeFromXZ(-Out, Axis);
		const FTransform InMesh(Frame.Rotator(), OnAxis + Out * Radius);
		UDecalComponent* Decal = NewObject<UDecalComponent>(this);
		Decal->SetupAttachment(Skin, Chain.Bones[Segment]);
		Decal->SetRelativeTransform(InMesh.GetRelativeTransform(A));
		Decal->DecalSize = FVector(Radius * 0.9f + 4.0f, HalfSize, HalfSize);
		Decal->SetFadeScreenSize(PawnMarkFadeScreenSize);
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(MarkMaterial, Decal);
		Material->SetTextureParameterValue(PawnFacesParamMask, Mask);
		Material->SetVectorParameterValue(PawnFacesParamColor, Color);
		Material->SetScalarParameterValue(PawnFacesParamOpacity, Opacity);
		Decal->SetDecalMaterial(Material);
		Decal->RegisterComponent();
		MarkDecals.Add(Decal);
	};

	// Body hair: forearms and shins, and on men chest and belly, as dense as the pawn's amount, in its hair colour.
	if (Looks.BodyHair > 0.05f && BodyHairTexture)
	{
		const float Opacity = FMath::Clamp(Looks.BodyHair, 0.0f, 1.0f) * 0.7f;
		const uint8 Torso = static_cast<uint8>(colony::BodyRegion::Torso);
		if (!Looks.bFemale)
		{
			Place(Torso, 0.0f, 0.82f, 11.0f, BodyHairTexture, Looks.Hair, Opacity);
			Place(Torso, 0.0f, 0.3f, 9.0f, BodyHairTexture, Looks.Hair, Opacity * 0.8f);
		}
		for (const colony::BodyRegion Limb : {colony::BodyRegion::LeftArm, colony::BodyRegion::RightArm})
		{
			Place(static_cast<uint8>(Limb), 0.25f, 0.72f, 7.0f, BodyHairTexture, Looks.Hair, Opacity);
		}
		for (const colony::BodyRegion Limb : {colony::BodyRegion::LeftLeg, colony::BodyRegion::RightLeg})
		{
			Place(static_cast<uint8>(Limb), 0.0f, 0.68f, 10.0f, BodyHairTexture, Looks.Hair, Opacity);
		}
	}
	// Scars: paler and pinker than the skin around them.
	const FLinearColor ScarColor = FLinearColor::LerpUsingHSV(Looks.Skin, FLinearColor(0.55f, 0.32f, 0.3f), 0.45f);
	for (const FSimPawnMark& Mark : Looks.Scars)
	{
		Place(Mark.Region, Mark.U, Mark.V, PawnScarHalfSize * Mark.Size, ScarTextures.IsValidIndex(Mark.Style) ? ScarTextures[Mark.Style].Get() : nullptr, ScarColor, 0.75f);
	}
	for (const FSimPawnMark& Mark : Looks.Tattoos)
	{
		Place(Mark.Region, Mark.U, Mark.V, PawnTattooHalfSize * Mark.Size, TattooTextures.IsValidIndex(Mark.Style) ? TattooTextures[Mark.Style].Get() : nullptr,
			PawnTattooInk, 0.85f);
	}
}

// ---------------------------------------------------------------------------
// Worn clothes (docs/design/clothes-draw.md).

namespace
{
	const TCHAR* const PawnBareMeshes[] = {
		TEXT("/Game/Rim3D/Generated/Clothes/SK_Body_Bare_0.SK_Body_Bare_0"),
		TEXT("/Game/Rim3D/Generated/Clothes/SK_Body_Bare_1.SK_Body_Bare_1"),
	};
	// The garment material's custom primitive data: the cloth's colour (RGB) at 0 and the wear at 3.
	constexpr int32 PawnClothColorIndex = 0;
	constexpr int32 PawnClothWearIndex = 3;

	/** The colour a garment mesh has by itself (its material instance's `Color`), for pieces with no stuff. */
	FLinearColor PawnOwnColor(const UMeshComponent* Mesh)
	{
		FLinearColor Color(0.3f, 0.3f, 0.3f);
		if (const UMaterialInterface* Material = Mesh ? Mesh->GetMaterial(0) : nullptr)
		{
			Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color);
		}
		return Color;
	}
}

void ASimPawnActor::EnsureBareLayer(USimPawnSubsystem& Pawns)
{
	if (bBareLayerTried || !MetaHuman || !MetaHumanBody)
	{
		return;
	}
	bBareLayerTried = true;
	for (USkeletalMeshComponent* Mesh : ShapedMeshes)
	{
		const FString Name = Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetName() : FString();
		if (Name.Contains(TEXT("hoodie")))
		{
			DefaultTop = Mesh;
		}
		else if (Name.Contains(TEXT("cargopants")))
		{
			DefaultTrousers = Mesh;
		}
		else if (Name.Contains(TEXT("shoes")))
		{
			DefaultShoes = Mesh;
		}
	}
	if (!DefaultTop || !DefaultTrousers)
	{
		return;
	}
	// The real body (character creator step 1): the MetaHuman's body is the engine's whole body, all skin, so it is
	// what shows where nothing is worn. Kellan's own clothes go once the clothes assets are there to replace them.
	const USkeletalMesh* BodyMesh = MetaHumanBody->GetSkeletalMeshAsset();
	if (BodyMesh && BodyMesh->FindMorphTarget(PawnLooksFullBodyMarker) && Pawns.GetClothesAsset(PawnBareMeshes[0]))
	{
		bFullBody = true;
		DefaultTop->SetVisibility(false);
		DefaultTrousers->SetVisibility(false);
		return;
	}
	USkinnedMeshComponent* Leader = DefaultTop->LeaderPoseComponent.IsValid() ? DefaultTop->LeaderPoseComponent.Get() : MetaHumanBody.Get();
	for (const TCHAR* Path : PawnBareMeshes)
	{
		USkeletalMesh* Mesh = Cast<USkeletalMesh>(Pawns.GetClothesAsset(Path));
		if (!Mesh)
		{
			// Without the skin layer Kellan's own clothes must stay: nothing else covers the body.
			for (USkeletalMeshComponent* Layer : BareLayer)
			{
				Layer->DestroyComponent();
			}
			BareLayer.Reset();
			BareSkins.Reset();
			return;
		}
		USkeletalMeshComponent* Layer = NewObject<USkeletalMeshComponent>(MetaHuman);
		Layer->SetSkeletalMeshAsset(Mesh);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetupAttachment(MetaHuman->GetRootComponent());
		Layer->RegisterComponent();
		Layer->SetLeaderPoseComponent(Leader);
		const FLinearColor Skin = bHasLooks ? Looks.Skin : FLinearColor(0.4f, 0.28f, 0.22f);
		Layer->SetCustomPrimitiveDataVector3(PawnClothColorIndex, FVector(Skin.R, Skin.G, Skin.B));
		Layer->SetCustomPrimitiveDataFloat(PawnClothWearIndex, 0.0f);
		// V2b: lit like the face and hands (subsurface skin) and in the pawn's skin colour, on its own dynamic instance.
		if (UMaterialInterface* BareSkin = Cast<UMaterialInterface>(Pawns.GetFacesAsset(PawnFacesBareSkinMaterial)))
		{
			UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(BareSkin, Layer);
			Instance->SetVectorParameterValue(PawnLooksParamSkinColor, Skin);
			Pawns.ApplySkinShine(Instance);
			for (int32 Slot = 0; Slot < Layer->GetNumMaterials(); ++Slot)
			{
				Layer->SetMaterial(Slot, Instance);
			}
			BareSkins.Add(Instance);
		}
		Layer->SetRenderCustomDepth(!MarkDecals.IsEmpty());  // skin marks land on it (ApplyMarks)
		if (bHasLooks)
		{
			for (const TPair<FName, float>& Morph : Looks.MorphWeights())
			{
				Layer->SetMorphTarget(Morph.Key, Morph.Value);
			}
		}
		BareLayer.Add(Layer);
	}
	// The skin is there now: Kellan's own clothes go.
	if (DefaultTop)
	{
		DefaultTop->SetVisibility(false);
	}
	if (DefaultTrousers)
	{
		DefaultTrousers->SetVisibility(false);
	}
}

void ASimPawnActor::DestroyWorn()
{
	for (UMeshComponent* Mesh : WornMeshes)
	{
		if (Mesh)
		{
			Mesh->DestroyComponent();
		}
	}
	WornMeshes.Reset();
	WornMeshItems.Reset();
	JetFlames.Reset();
	JetFlameScales.Reset();
}

void ASimPawnActor::StyleWornMesh(UMeshComponent* Mesh, const FSimWornPiece& Piece)
{
	const FLinearColor Color = Piece.bHasTint ? Piece.Tint : PawnOwnColor(Mesh);
	Mesh->SetCustomPrimitiveDataVector3(PawnClothColorIndex, FVector(Color.R, Color.G, Color.B));
	Mesh->SetCustomPrimitiveDataFloat(PawnClothWearIndex, Piece.Wear);
	if (USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Mesh); Skinned && bHasLooks)
	{
		for (const TPair<FName, float>& Morph : Looks.MorphWeights())
		{
			Skinned->SetMorphTarget(Morph.Key, Morph.Value);
		}
	}
}

void ASimPawnActor::UpdateHairVisibility()
{
	bool bHide = false;
	for (const FSimWornPiece& Piece : Apparel.Pieces)
	{
		bHide = bHide || Piece.bHidesHair;
	}
	bHairHidden = bHide;
	RefreshGroomVisibility();
}

namespace
{
	/** A worn piece's cut on a MakeHuman body: one of its `visual.cuts` whose garments are all made for the base, picked by
	 *  the item (so the same shirt always looks the same, and two shirts of a kind can differ). Empty if none fits. */
	FString PawnGarmentCut(USimPawnSubsystem& Pawns, const FString& Base, const FSimWornPiece& Piece)
	{
		TArray<const FString*> Fits;
		for (const FString& Cut : Piece.Cuts)
		{
			TArray<FString> Garments;
			Cut.ParseIntoArray(Garments, TEXT("+"));
			bool bAll = !Garments.IsEmpty();
			for (const FString& Garment : Garments)
			{
				bAll = bAll && Pawns.GetGarmentMesh(Base, Garment) != nullptr;
			}
			if (bAll)
			{
				Fits.Add(&Cut);
			}
		}
		if (Fits.IsEmpty())
		{
			if (!Piece.RealCuts.IsEmpty())
			{
				FSimWornPiece Real = Piece;  // the look isn't made for this body: what is really worn
				Real.Cuts = MoveTemp(Real.RealCuts);
				Real.RealCuts.Reset();
				return PawnGarmentCut(Pawns, Base, Real);
			}
			return FString();
		}
		// For pictures: -CreatorCut=Bowler,PatrolCap picks a cut with one of those garments wherever a piece has one.
		static const TArray<FString> PawnForcedGarments = []()
		{
			FString Arg;
			TArray<FString> Out;
			if (FParse::Value(FCommandLine::Get(), TEXT("CreatorCut="), Arg, false))
			{
				Arg.ParseIntoArray(Out, TEXT(","), true);
			}
			return Out;
		}();
		TArray<const FString*> ForcedFits;
		for (const FString* Fit : Fits)
		{
			TArray<FString> FitGarments;
			Fit->ParseIntoArray(FitGarments, TEXT("+"));
			for (const FString& Forced : PawnForcedGarments)
			{
				if (FitGarments.Contains(Forced))
				{
					ForcedFits.Add(Fit);
					break;
				}
			}
		}
		const uint32 Seed[2] = {Piece.Item, Piece.Def};
		if (!ForcedFits.IsEmpty())
		{
			return *ForcedFits[FCrc::MemCrc32(Seed, sizeof(Seed)) % static_cast<uint32>(ForcedFits.Num())];  // spread over the pawns
		}
		return *Fits[FCrc::MemCrc32(Seed, sizeof(Seed)) % static_cast<uint32>(Fits.Num())];
	}

	/** Slot names of a MakeHuman body's scalp hair styles (tools/makehuman: long01, bob02, short02, ponytail01, braid01...). */
	bool PawnIsScalpHairSlot(const FString& Slot)
	{
		static const TCHAR* const Keys[] = {TEXT("long0"), TEXT("bob0"), TEXT("short0"), TEXT("ponytail"), TEXT("braid"), TEXT("afro"),
			TEXT("_hair"), TEXT("twintail"), TEXT("messy")};
		const FString Lower = Slot.ToLower();
		if (Lower.Contains(TEXT("pubic")) || Lower.Contains(TEXT("brow")) || Lower.Contains(TEXT("lash")) || Lower.Contains(TEXT("beard")))
		{
			return false;
		}
		for (const TCHAR* Key : Keys)
		{
			if (Lower.Contains(Key))
			{
				return true;
			}
		}
		return false;
	}
}

UStaticMeshComponent* ASimPawnActor::MakeHeadProp(USimPawnSubsystem& Pawns, const FSimWornPiece& Piece)
{
	// A rigid hat on a MakeHuman head (docs/design/neon-assets.md "Cowboy hat"): placed from the head bone in the body's rest
	// pose, so it fits whichever way that bone's own axes point, then it rides on the bone.
	if (Piece.HeadProp.IsEmpty() || !MakeHumanMesh || !MakeHumanMesh->GetSkeletalMeshAsset())
	{
		return nullptr;
	}
	UStaticMesh* Mesh = Cast<UStaticMesh>(Pawns.GetClothesAsset(Piece.HeadProp));
	const FReferenceSkeleton& Ref = MakeHumanMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 Bone = Ref.FindBoneIndex(TEXT("head"));
	if (!Mesh || Bone == INDEX_NONE)
	{
		return nullptr;
	}
	const FTransform BoneRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
	const FTransform Hat(FRotator(0.0f, Piece.HeadPropYaw, 0.0f), BoneRest.GetLocation() + Piece.HeadPropAt, FVector(Piece.HeadPropScale));
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->bReceivesDecals = false;
	Component->SetupAttachment(MakeHumanMesh, TEXT("head"));
	Component->SetRelativeTransform(Hat.GetRelativeTransform(BoneRest));
	Component->RegisterComponent();
	return Component;
}

void ASimPawnActor::GetBackProps(TArray<const UStaticMeshComponent*>& Out) const
{
	Out.Reset();
	for (int32 i = 0; i < WornMeshes.Num() && i < WornMeshItems.Num(); ++i)
	{
		const FString* Cut = GarmentCuts.Find(WornMeshItems[i]);
		const UStaticMeshComponent* Pack = Cast<UStaticMeshComponent>(WornMeshes[i].Get());
		if (Cut && *Cut == TEXT("BackProp") && Pack && Pack->GetStaticMesh())
		{
			Out.Add(Pack);
		}
	}
}

UStaticMeshComponent* ASimPawnActor::MakeBackProp(USimPawnSubsystem& Pawns, const FSimWornPiece& Piece)
{
	// A rigid pack on a MakeHuman back (docs/design/aircraft.md "Jump pack"): placed from its spine bone in the body's rest
	// pose like a head prop, then it rides on the bone. Its flames share its frame and stay hidden until it burns.
	if (Piece.BackProp.IsEmpty() || !MakeHumanMesh || !MakeHumanMesh->GetSkeletalMeshAsset())
	{
		return nullptr;
	}
	UStaticMesh* Mesh = Cast<UStaticMesh>(Pawns.GetClothesAsset(Piece.BackProp));
	const FReferenceSkeleton& Ref = MakeHumanMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 Bone = Ref.FindBoneIndex(Piece.BackPropBone);
	if (!Mesh || Bone == INDEX_NONE)
	{
		return nullptr;
	}
	const FTransform BoneRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
	// The body's own forward and up in its mesh's frame (whichever way the import turned it): the pack's model has its
	// outer side at Unreal -Y (the brief's Blender +Y), so its +Y goes forward into the back, its +Z up. `at` is cm behind
	// the bone, to the body's left, and up.
	const FTransform MeshTM = MakeHumanMesh->GetComponentTransform();
	const FVector Forward = MeshTM.InverseTransformVectorNoScale(GetActorForwardVector()).GetSafeNormal();
	const FVector Up = MeshTM.InverseTransformVectorNoScale(GetActorUpVector()).GetSafeNormal();
	const FVector Left = FVector::CrossProduct(Forward, Up).GetSafeNormal();
	const FQuat Facing = FRotationMatrix::MakeFromYZ(Forward, Up).ToQuat() * Piece.BackPropTurn.Quaternion();
	const FVector At = BoneRest.GetLocation() - Forward * Piece.BackPropAt.X + Left * Piece.BackPropAt.Y + Up * Piece.BackPropAt.Z;
	const FTransform Pack(Facing, At, FVector(Piece.BackPropScale));
	const FTransform Relative = Pack.GetRelativeTransform(BoneRest);
	const auto Make = [&](UStaticMesh* With)
	{
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
		Component->SetStaticMesh(With);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->bReceivesDecals = false;
		Component->SetupAttachment(MakeHumanMesh, Piece.BackPropBone);
		Component->SetRelativeTransform(Relative);
		Component->RegisterComponent();
		return Component;
	};
	UStaticMeshComponent* Component = Make(Mesh);
	Component->ComponentTags.Add(MakeHumanBodySolidTag());  // the arms keep out of it (UMakeHumanAnimInstance BodyProps)
	for (const FString& FlamePath : Piece.BackPropFlames)
	{
		if (UStaticMesh* FlameMesh = Cast<UStaticMesh>(Pawns.GetClothesAsset(FlamePath)))
		{
			UStaticMeshComponent* Flame = Make(FlameMesh);
			Flame->SetCastShadow(false);
			Flame->SetVisibility(false);
			JetFlames.Add(Flame);
			JetFlameScales.Add(Flame->GetRelativeScale3D());
			WornMeshes.Add(Flame);
			WornMeshItems.Add(Piece.Item);
		}
	}
	if (!JetLight)
	{
		JetLight = NewObject<UPointLightComponent>(this);
		JetLight->SetMobility(EComponentMobility::Movable);
		JetLight->SetIntensityUnits(ELightUnits::Candelas);
		JetLight->SetIntensity(0.0f);
		JetLight->SetAttenuationRadius(600.0f);
		JetLight->SetCastShadows(false);
		JetLight->SetLightColor(FLinearColor(0.35f, 0.6f, 1.0f));
		JetLight->SetupAttachment(Component);
		JetLight->SetRelativeLocation(FVector(0.0f, 0.0f, -40.0f));
		JetLight->RegisterComponent();
	}
	else
	{
		JetLight->AttachToComponent(Component, FAttachmentTransformRules::KeepRelativeTransform);
	}
	return Component;
}

void ASimPawnActor::UpdateJetFlames(bool bBurning, float DeltaSeconds)
{
	// The burst's roar on ignition (cue Jet_Burst), at the pack.
	if (bBurning && !bJetWasBurning && !JetFlames.IsEmpty())
	{
		if (USoundSubsystem* Sound = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr)
		{
			Sound->PlayCue(TEXT("Jet_Burst"), GetActorLocation());
		}
	}
	bJetWasBurning = bBurning;
	// Up fast on ignition, down a little slower on cut-off; the cones stretch and flicker with it.
	JetBurn = FMath::FInterpConstantTo(JetBurn, bBurning ? 1.0f : 0.0f, DeltaSeconds, bBurning ? 8.0f : 4.0f);
	JetClock += DeltaSeconds;
	for (int32 I = 0; I < JetFlames.Num(); ++I)
	{
		UStaticMeshComponent* Flame = JetFlames[I];
		if (!Flame)
		{
			continue;
		}
		const bool bShow = JetBurn > 0.02f;
		if (Flame->IsVisible() != bShow)
		{
			Flame->SetVisibility(bShow);
		}
		if (bShow)
		{
			const float Flicker = 0.85f + 0.15f * FMath::Sin(JetClock * 41.0f + I * 1.9f) * FMath::Sin(JetClock * 23.0f + I * 0.7f);
			const float Length = JetBurn * Flicker;
			FVector Scale = JetFlameScales.IsValidIndex(I) ? JetFlameScales[I] : FVector::OneVector;
			Scale.Z *= FMath::Max(0.05f, Length);
			Scale.X *= 0.75f + 0.25f * JetBurn;
			Scale.Y *= 0.75f + 0.25f * JetBurn;
			Flame->SetRelativeScale3D(Scale);
		}
	}
	if (JetLight)
	{
		JetLight->SetIntensity(JetFlames.IsEmpty() ? 0.0f : 900.0f * JetBurn * (0.9f + 0.1f * FMath::Sin(JetClock * 37.0f)));
	}
}

bool ASimPawnActor::MakeSuit(USimPawnSubsystem& Pawns, const FSimWornPiece& Piece)
{
	// All of it or none: with a piece missing the def's cuts or head model stand in, on the pawn's own body.
	if (Piece.SuitMeshes.IsEmpty() || !MakeHumanMesh)
	{
		return false;
	}
	TArray<USkeletalMesh*, TInlineAllocator<4>> Meshes;
	for (const FString& Name : Piece.SuitMeshes)
	{
		USkeletalMesh* Mesh = Pawns.GetSuitMesh(Name);
		if (!Mesh)
		{
			return false;
		}
		Meshes.Add(Mesh);
	}
	for (USkeletalMesh* Mesh : Meshes)
	{
		// Made on the man's skeleton, but skinned by bone name to whichever body leads it: every plate rides its own bone.
		USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
		Component->SetSkeletalMeshAsset(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->bReceivesDecals = false;
		Component->SetupAttachment(MakeHumanMesh);
		Component->RegisterComponent();
		Component->SetLeaderPoseComponent(MakeHumanMesh);
		WornMeshes.Add(Component);
		WornMeshItems.Add(Piece.Item);
	}
	if (Piece.SuitBody.changes())
	{
		SuitTarget = Piece.SuitBody;
		SuitBackCm = Piece.SuitBackCm;
		bSuitDrawn = true;
	}
	return true;
}

void ASimPawnActor::UpdateSuitBody(const colony::DefDatabase* Defs, colony::SuitPlace Place, float DeltaTime, bool bAtOnce)
{
	colony::SuitBody Target = bSuitDrawn ? SuitTarget : colony::SuitBody();
	// The boots are cut away with everything else below the scales; a raised ankle stands higher as a thick sole does.
	Target.sole = Harpy.HasBirdLegs() ? 0.01f * Harpy.HeelCm() : Target.sole;
	if (!SuitBody.changes() && !Target.changes())
	{
		return;
	}
	Target.scale = Defs ? colony::suitScaleFor(*Defs, GetOwnScale(), Target, Place) : 1.0f;
	const float Before = SuitBody.scale;
	colony::SuitBody Now = colony::suitBodyToward(SuitBody, Target, bAtOnce ? 1.0f : 1.0f - FMath::Exp(-PawnSuitGrowRate * FMath::Max(0.0f, DeltaTime)));
	if (bRagdoll)
	{
		Now.scale = Before;  // a limp body's physics parts keep the size they were made at
	}
	SuitBody = Now;
	if (SuitBody.scale != Before)
	{
		Body->SetRelativeScale3D(FVector(GetBodyScale()));
	}
	if (UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr)
	{
		Anim->SetSuitBody(SuitBody);
	}
	// A wooden or bionic limb is inside the suit's own plates.
	for (USkeletalMeshComponent* Limb : LimbMeshes)
	{
		if (Limb && Limb->IsVisible() == bSuitDrawn)
		{
			Limb->SetVisibility(!bSuitDrawn);
		}
	}
}

void ASimPawnActor::ApplyGarments(USimPawnSubsystem& Pawns, const FSimPawnApparel& Wanted)
{
	const FString Base = Looks.MakeHuman;
	if (!Wanted.SameStructure(Apparel))
	{
		DestroyWorn();
		GarmentCuts.Reset();
		++ApparelRebuilds;
		bSuitDrawn = false;
		SuitBackCm = 0.0f;
		for (const FSimWornPiece& Piece : Wanted.Pieces)
		{
			if (MakeSuit(Pawns, Piece))
			{
				GarmentCuts.Add(Piece.Item, TEXT("Suit"));
				continue;
			}
			if (UStaticMeshComponent* Prop = MakeHeadProp(Pawns, Piece))
			{
				GarmentCuts.Add(Piece.Item, TEXT("HeadProp"));
				WornMeshes.Add(Prop);
				WornMeshItems.Add(Piece.Item);
				continue;
			}
			if (UStaticMeshComponent* Pack = MakeBackProp(Pawns, Piece))
			{
				GarmentCuts.Add(Piece.Item, TEXT("BackProp"));
				WornMeshes.Add(Pack);
				WornMeshItems.Add(Piece.Item);
				continue;
			}
			const FString Cut = PawnGarmentCut(Pawns, Base, Piece);
			UE_LOG(LogTemp, Display, TEXT("Garments: %s on %s wears item %u (%d cuts) as '%s'"), *GetName(), *Base, Piece.Item, Piece.Cuts.Num(), *Cut);
			if (Cut.IsEmpty())
			{
				continue;  // nothing made for this piece yet: it is worn (and counts) but not drawn
			}
			GarmentCuts.Add(Piece.Item, Cut);
			TArray<FString> Garments;
			Cut.ParseIntoArray(Garments, TEXT("+"));
			for (const FString& Garment : Garments)
			{
				USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
				Component->SetSkeletalMeshAsset(Pawns.GetGarmentMesh(Base, Garment));
				Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Component->SetCanEverAffectNavigation(false);
				Component->bReceivesDecals = false;
				Component->SetupAttachment(MakeHumanMesh);
				Component->RegisterComponent();
				Component->SetLeaderPoseComponent(MakeHumanMesh);
				WornMeshes.Add(Component);
				WornMeshItems.Add(Piece.Item);
			}
		}
		GarmentMorphHash = 0;  // the new garments take the body's morphs below
		// Skin under the clothes is cut away, so the body never pokes through (docs/design/clothes-draw.md).
		uint32 CoverBits = 0;
		for (UMeshComponent* Worn : WornMeshes)
		{
			const USkeletalMeshComponent* Garment = Cast<USkeletalMeshComponent>(Worn);
			USkeletalMesh* GarmentMesh = Garment ? Garment->GetSkeletalMeshAsset() : nullptr;
			const UGarmentCoverData* Cover = GarmentMesh ? GarmentMesh->GetAssetUserData<UGarmentCoverData>() : nullptr;
			if (Cover && Cover->CoverBit >= 0 && Cover->CoverBit < MakeHumanCrotchCoverBit)
			{
				CoverBits |= 1u << Cover->CoverBit;
			}
		}
		// The body inside a suit: the skin under the garments it names, and the arms, hands, legs and feet whole.
		for (const FSimWornPiece& Piece : Wanted.Pieces)
		{
			if (!bSuitDrawn || Piece.SuitHides.IsEmpty() || GarmentCuts.FindRef(Piece.Item) != TEXT("Suit"))
			{
				continue;
			}
			CoverBits |= 0xFu << MakeHumanLimbCoverBit;
			for (const FString& Hide : Piece.SuitHides)
			{
				USkeletalMesh* HideMesh = Pawns.GetGarmentMesh(Base, Hide);
				const UGarmentCoverData* Cover = HideMesh ? HideMesh->GetAssetUserData<UGarmentCoverData>() : nullptr;
				if (Cover && Cover->CoverBit >= 0 && Cover->CoverBit < MakeHumanCrotchCoverBit)
				{
					CoverBits |= 1u << Cover->CoverBit;
				}
			}
		}
		GarmentCoverBits = CoverBits;
	}
	Apparel = Wanted;
	// Tops tuck into the trousers (sneed 2026-12-06): the highest top edge of the legwear drawn, in the garments' shared
	// rest space (the body's, unscaled), less a little overlap; nothing of a tucked top is drawn below it.
	float WaistTopCm = MakeHumanGarmentNoTuck;
	for (const FSimWornPiece& Piece : Apparel.Pieces)
	{
		if (!Piece.bLegwear)
		{
			continue;
		}
		for (int32 I = 0; I < WornMeshItems.Num(); ++I)
		{
			const USkeletalMeshComponent* Legs = WornMeshItems[I] == Piece.Item && WornMeshes.IsValidIndex(I) ? Cast<USkeletalMeshComponent>(WornMeshes[I]) : nullptr;
			if (const USkeletalMesh* LegsMesh = Legs ? Legs->GetSkeletalMeshAsset() : nullptr)
			{
				WaistTopCm = FMath::Max(WaistTopCm, static_cast<float>(LegsMesh->GetImportedBounds().GetBox().Max.Z) - MakeHumanTuckOverlapCm);
			}
		}
	}
	for (const FSimWornPiece& Piece : Apparel.Pieces)
	{
		int32 Layer = 0;
		for (int32 I = 0; I < WornMeshItems.Num(); ++I)
		{
			if (WornMeshItems[I] == Piece.Item && WornMeshes.IsValidIndex(I) && WornMeshes[I])
			{
				StyleGarment(WornMeshes[I], Piece);
				SetHarpyLine(WornMeshes[I]);
				WornMeshes[I]->SetCustomPrimitiveDataFloat(MakeHumanGarmentTuckIndex, Piece.bTuckIn ? WaistTopCm : MakeHumanGarmentNoTuck);
				// A garment on the skin that ends above the legwear (a sports bra, a cropped top) or has none under it (a dress)
				// has no waistband to go over, so it isn't pushed out at the waist.
				const FString* CutOf = GarmentCuts.Find(Piece.Item);  // (one of several garments may go over the next: "VikingTunic+VikingPants")
				const USkeletalMeshComponent* Top = Piece.Puff <= 0.0f && Piece.PuffWaist > 0.0f && CutOf && !CutOf->Contains(TEXT("+")) ? Cast<USkeletalMeshComponent>(WornMeshes[I]) : nullptr;
				if (const USkeletalMesh* TopMesh = Top ? Top->GetSkeletalMeshAsset() : nullptr)
				{
					if (static_cast<float>(TopMesh->GetImportedBounds().GetBox().Min.Z) > WaistTopCm)
					{
						WornMeshes[I]->SetCustomPrimitiveDataFloat(MakeHumanGarmentPuffWaistIndex, 0.0f);
					}
				}
				// A cut of several garments ("UniformJacket+TacticalVest"): each next one sits a layer further out, so the
				// vest goes over the jacket instead of through it.
				if (Layer > 0 && Cast<USkeletalMeshComponent>(WornMeshes[I]))
				{
					WornMeshes[I]->SetCustomPrimitiveDataFloat(MakeHumanGarmentPuffIndex, Piece.Puff + PawnCutLayerPuff * static_cast<float>(Layer));
				}
				++Layer;
			}
		}
	}
	SyncGarmentMorphs();
	bool bCovered = false;
	bool bCrotchCovered = false;
	bHeadwearDrawn = false;
	for (const FSimWornPiece& Piece : Apparel.Pieces)
	{
		bHeadwearDrawn = bHeadwearDrawn || (Piece.bHeadwear && GarmentCuts.Contains(Piece.Item));
		const FString* Drawn = GarmentCuts.Find(Piece.Item);
		bCovered = bCovered || (Drawn && (Piece.bHidesHair || (*Drawn == TEXT("HeadProp") && !Piece.bHeadPropKeepsHair)));
		bCrotchCovered = bCrotchCovered || (Piece.bCoversCrotch && GarmentCuts.Contains(Piece.Item));
	}
	UpdateKinCover();
	UpdateRaceCover();
	SetMakeHumanHairCovered(bCovered);
	SetMakeHumanPubicCovered(bCrotchCovered);
	// The crotch (bit 31 of the cover, tools/makehuman bake_garment_cover): the genitals, pubic area and inner thighs
	// stand out past trousers fitted to the basemesh, so they hide whenever trousers are drawn.
	SetMakeHumanCoverBits(GarmentCoverBits | (bCrotchCovered ? (1u << MakeHumanCrotchCoverBit) : 0u));
}

void ASimPawnActor::SetMakeHumanPubicCovered(bool bCovered)
{
	if (!MakeHumanMesh || bCovered == !CoveredPubicSections.IsEmpty())
	{
		return;
	}
	if (bCovered)
	{
		const TArray<FSkeletalMaterial>& Slots = MakeHumanMesh->GetSkeletalMeshAsset() ? MakeHumanMesh->GetSkeletalMeshAsset()->GetMaterials() : TArray<FSkeletalMaterial>();
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			if (Slots[I].MaterialSlotName.ToString().ToLower().Contains(TEXT("pubic")) && MakeHumanMesh->IsMaterialSectionShown(I, 0))
			{
				MakeHumanMesh->ShowMaterialSection(I, 0, false, 0);
				CoveredPubicSections.Add(I);
			}
		}
	}
	else
	{
		for (const int32 I : CoveredPubicSections)
		{
			MakeHumanMesh->ShowMaterialSection(I, 0, true, 0);
		}
		CoveredPubicSections.Reset();
	}
}

void ASimPawnActor::SetMakeHumanCoverBits(uint32 Bits)
{
	BodyCoverBits = Bits;
	Bits |= LimbCoverBits;  // the natural limbs' skin under artificial ones (ApplyLimbs)
	if (MakeHumanMesh)
	{
		MakeHumanMesh->SetCustomPrimitiveDataFloat(MakeHumanCoverLowIndex, static_cast<float>(Bits & 0xFFFFu));
		MakeHumanMesh->SetCustomPrimitiveDataFloat(MakeHumanCoverHighIndex, static_cast<float>(Bits >> 16));
		for (USkeletalMeshComponent* Parts : {KinParts.Get(), RaceParts.Get()})
		{
			if (Parts)
			{
				Parts->SetCustomPrimitiveDataFloat(MakeHumanCoverLowIndex, static_cast<float>(Bits & 0xFFFFu));
				Parts->SetCustomPrimitiveDataFloat(MakeHumanCoverHighIndex, static_cast<float>(Bits >> 16));
			}
		}
	}
}

void ASimPawnActor::StyleGarment(UMeshComponent* Mesh, const FSimWornPiece& Piece) const
{
	// Colour is a look, not a sign of the stuff (sneed 2026-11-20): each made-of-stuff garment takes a clothing colour
	// picked from its item id, so it never changes. The stuff stays hidden in the numbers. Gear without a stuff
	// (flak, plasteel) keeps its own colours.
	static const FLinearColor Palette[] = {
		FLinearColor(0.05f, 0.07f, 0.13f), FLinearColor(0.16f, 0.18f, 0.09f), FLinearColor(0.45f, 0.38f, 0.25f), FLinearColor(0.22f, 0.22f, 0.22f),
		FLinearColor(0.20f, 0.12f, 0.07f), FLinearColor(0.10f, 0.16f, 0.28f), FLinearColor(0.55f, 0.53f, 0.48f), FLinearColor(0.30f, 0.07f, 0.06f),
		FLinearColor(0.08f, 0.08f, 0.08f), FLinearColor(0.62f, 0.60f, 0.55f), FLinearColor(0.12f, 0.20f, 0.17f), FLinearColor(0.35f, 0.22f, 0.12f),
		FLinearColor(0.25f, 0.27f, 0.30f), FLinearColor(0.40f, 0.30f, 0.32f), FLinearColor(0.28f, 0.30f, 0.20f), FLinearColor(0.15f, 0.10f, 0.18f)};
	const uint32 Pick = FCrc::MemCrc32(&Piece.Item, sizeof(Piece.Item), 0x7c01u) % UE_ARRAY_COUNT(Palette);
	// Armour has its own colour (visual.wornColor: marine green, cataphract steel), so it reads as armour, not clothes.
	const FLinearColor Colour = Piece.bFixedColour ? Piece.FixedColour : Palette[Pick];
	Mesh->SetCustomPrimitiveDataVector3(MakeHumanGarmentTintIndex, FVector(Colour.R, Colour.G, Colour.B));
	Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentWearIndex, Piece.Wear);
	Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentTintAmountIndex, Piece.bHasTint || Piece.bFixedColour ? 1.0f : 0.0f);
	Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentPuffIndex, Piece.Puff);
	Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentPuffWaistIndex, Piece.PuffWaist);
	// (A suit's own cloth, a sash or a cape, is no plate.)
	const USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Mesh);
	const USkeletalMesh* Asset = Skinned ? Skinned->GetSkeletalMeshAsset() : nullptr;
	Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentTearIndex, Asset && Asset->GetName().EndsWith(TEXT("_Cloth")) ? 1.0f : static_cast<float>(Piece.Tear));
}

void ASimPawnActor::GatherMorphFollowers(TArray<USkeletalMeshComponent*, TInlineAllocator<16>>& Out) const
{
	for (UMeshComponent* Worn : WornMeshes)
	{
		if (USkeletalMeshComponent* Garment = Cast<USkeletalMeshComponent>(Worn))
		{
			Out.Add(Garment);
		}
	}
	for (USkeletalMeshComponent* Limb : LimbMeshes)
	{
		if (Limb)
		{
			Out.Add(Limb);  // an artificial limb follows the body's build like a garment
		}
	}
	for (USkeletalMeshComponent* Leg : HarpyLegs)
	{
		if (Leg)
		{
			Out.Add(Leg);
		}
	}
	if (KinParts)
	{
		Out.Add(KinParts);
	}
	if (RaceParts)
	{
		Out.Add(RaceParts);
	}
	for (const TWeakObjectPtr<USkeletalMeshComponent>& End : StumpEnds)
	{
		if (End.IsValid())
		{
			Out.Add(End.Get());  // and so does a stump end
		}
	}
}

void ASimPawnActor::SyncGarmentMorphs()
{
	UpdateRaceBlink();
	if (!MakeHumanMesh || (WornMeshes.IsEmpty() && LimbMeshes.IsEmpty() && HarpyLegs.IsEmpty() && StumpEnds.IsEmpty() && !KinParts && !RaceParts))
	{
		return;
	}
	const TMap<FName, float>& Curves = MakeHumanMesh->GetMorphTargetCurves();
	const bool bKeep = CrowdTiming::SavingsOn();
	if (bKeep != bGarmentShapesKept)
	{
		bGarmentShapesKept = bKeep;
		GarmentMorphHash = 0;
	}
	if (bKeep)
	{
		TArray<USkeletalMeshComponent*, TInlineAllocator<16>> Followers;
		if (GarmentMorphHash == 0)
		{
			// New followers: which shapes their meshes have, all of them set from the body's.
			GarmentMorphHash = 1;
			GarmentShapeNames.Reset();
			GarmentShapeValues.Reset();
			GatherMorphFollowers(Followers);
			TSet<FName> Names;
			for (USkeletalMeshComponent* Follower : Followers)
			{
				Follower->ClearMorphTargets();
				if (const USkeletalMesh* Asset = Follower->GetSkeletalMeshAsset())
				{
					for (const TObjectPtr<UMorphTarget>& Morph : Asset->GetMorphTargets())
					{
						if (Morph)
						{
							Names.Add(Morph->GetFName());
						}
					}
				}
			}
			for (const FName Name : Names)
			{
				const float* Value = Curves.Find(Name);
				GarmentShapeNames.Add(Name);
				GarmentShapeValues.Add(Value ? *Value : 0.0f);
				if (Value)
				{
					for (USkeletalMeshComponent* Follower : Followers)
					{
						Follower->SetMorphTarget(Name, *Value, false);
					}
				}
			}
			// A thin suit's own change of shape for a woman (the bulky ones have none and ignore it).
			if (Looks.bFemale && bSuitDrawn)
			{
				for (USkeletalMeshComponent* Follower : Followers)
				{
					Follower->SetMorphTarget(MakeHumanSuitWomanMorph, 1.0f, false);
				}
			}
			GarmentBendWeights.Reset();  // cleared with the rest: UpdateGarmentBends sets them again
			return;
		}
		for (int32 I = 0; I < GarmentShapeNames.Num(); ++I)
		{
			const float* Found = Curves.Find(GarmentShapeNames[I]);
			const float Value = Found ? *Found : 0.0f;
			if (FMath::Abs(Value - GarmentShapeValues[I]) <= 0.0005f)
			{
				continue;
			}
			GarmentShapeValues[I] = Value;
			if (Followers.IsEmpty())
			{
				GatherMorphFollowers(Followers);
			}
			for (USkeletalMeshComponent* Follower : Followers)
			{
				Follower->SetMorphTarget(GarmentShapeNames[I], Value, false);
			}
		}
		return;
	}
	uint32 Hash = static_cast<uint32>(Curves.Num()) + 1u;
	for (const TPair<FName, float>& Morph : Curves)
	{
		Hash = HashCombineFast(Hash, HashCombineFast(GetTypeHash(Morph.Key), GetTypeHash(FMath::RoundToInt32(Morph.Value * 1000.0f))));
	}
	if (Hash == GarmentMorphHash)
	{
		return;
	}
	GarmentMorphHash = Hash;
	TArray<USkeletalMeshComponent*, TInlineAllocator<16>> Followers;
	GatherMorphFollowers(Followers);
	for (USkeletalMeshComponent* Follower : Followers)
	{
		Follower->ClearMorphTargets();
		for (const TPair<FName, float>& Morph : Curves)
		{
			Follower->SetMorphTarget(Morph.Key, Morph.Value, false);
		}
		// A thin suit's own change of shape for a woman (the bulky ones have none and ignore it).
		if (Looks.bFemale && bSuitDrawn)
		{
			Follower->SetMorphTarget(MakeHumanSuitWomanMorph, 1.0f, false);
		}
	}
	GarmentBendWeights.Reset();  // cleared with the rest: UpdateGarmentBends sets them again
}

namespace
{
// The joints GarmentBends.h reads, in BendJoints order, then the chest and the pelvis (for their rotations).
const TCHAR* const PawnBendBoneNames[] = {TEXT("pelvis"), TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"),
	TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"),
	TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("spine_03")};
constexpr int32 PawnBendJointCount = 15;
constexpr int32 PawnBendChest = 15;
constexpr int32 PawnBendPelvis = 0;

colony::BendVec PawnBendVec(const FVector& V)
{
	return {static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z)};
}

std::array<float, 9> PawnBendMatrix(const FQuat& Q)
{
	// Row-major 3x3 with out = m * v: column k is the rotated axis k.
	const FVector X = Q.RotateVector(FVector::XAxisVector);
	const FVector Y = Q.RotateVector(FVector::YAxisVector);
	const FVector Z = Q.RotateVector(FVector::ZAxisVector);
	return {static_cast<float>(X.X), static_cast<float>(Y.X), static_cast<float>(Z.X), static_cast<float>(X.Y), static_cast<float>(Y.Y),
		static_cast<float>(Z.Y), static_cast<float>(X.Z), static_cast<float>(Y.Z), static_cast<float>(Z.Z)};
}

colony::BendJoints PawnBendJoints(TConstArrayView<FVector> Pos)
{
	colony::BendJoints J;
	colony::BendVec* const Slots[] = {&J.pelvis, &J.neck, &J.thighL, &J.thighR, &J.calfL, &J.calfR, &J.footL, &J.footR, &J.ballL,
		&J.upperarmL, &J.upperarmR, &J.lowerarmL, &J.lowerarmR, &J.handL, &J.handR};
	for (int32 I = 0; I < PawnBendJointCount; ++I)
	{
		*Slots[I] = PawnBendVec(Pos[I]);
	}
	return J;
}

const TArray<FName>& PawnBendMorphNames()
{
	static const TArray<FName> Names = []
	{
		TArray<FName> Out;
		char Buf[64];
		for (int32 I = 0; I < colony::bends::kMorphCount; ++I)
		{
			colony::bends::morphName(I, Buf, sizeof(Buf));
			Out.Add(FName(UTF8_TO_TCHAR(Buf)));
		}
		return Out;
	}();
	return Names;
}

TAutoConsoleVariable<int32> CVarGarmentBends(TEXT("Garments.Bends"), 1,
	TEXT("1: worn MakeHuman garments take their bend shapes from the pawn's joints (cloth stays outside the skin at bent elbows, ")
	TEXT("shoulders, hips and knees). 0: off (plain skinning)."));
}

void ASimPawnActor::UpdateGarmentBends()
{
	if (!MakeHumanMesh || WornMeshes.IsEmpty())
	{
		return;
	}
	const bool bOn = CVarGarmentBends.GetValueOnGameThread() != 0;
	if (!bOn && GarmentBendWeights.IsEmpty())
	{
		return;
	}
	const USkeletalMesh* BodyMesh = MakeHumanMesh->GetSkeletalMeshAsset();
	if (!BodyMesh)
	{
		return;
	}
	if (GarmentBendRestMesh.Get() != BodyMesh)
	{
		// The rest pose (the bind pose the garments were made on), once per body mesh.
		GarmentBendRestMesh = BodyMesh;
		GarmentBendBones.Reset();
		GarmentBendRestPos.Reset();
		const FReferenceSkeleton& Ref = BodyMesh->GetRefSkeleton();
		for (const TCHAR* Name : PawnBendBoneNames)
		{
			const int32 Index = Ref.FindBoneIndex(Name);
			if (Index == INDEX_NONE)
			{
				GarmentBendBones.Reset();
				return;  // not a MakeHuman rig: no bends
			}
			GarmentBendBones.Add(Index);
			GarmentBendRestPos.Add(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Index).GetLocation());
		}
		GarmentBendRestChest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, GarmentBendBones[PawnBendChest]).GetRotation();
		GarmentBendRestPelvis = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, GarmentBendBones[PawnBendPelvis]).GetRotation();
	}
	if (GarmentBendBones.Num() != static_cast<int32>(UE_ARRAY_COUNT(PawnBendBoneNames)))
	{
		return;
	}
	std::array<float, colony::bends::kMorphCount> Weights{};
	const TArray<FTransform>& Pose = MakeHumanMesh->GetComponentSpaceTransforms();
	// Only pawns on screen; one that just left the screen keeps its last weights (cheap to leave).
	int32 Highest = 0;
	for (const int32 Index : GarmentBendBones)
	{
		Highest = FMath::Max(Highest, Index);
	}
	if (bOn && Pose.Num() > Highest && MakeHumanMesh->WasRecentlyRendered(0.25f))
	{
		TArray<FVector, TInlineAllocator<16>> Now;
		for (const int32 Index : GarmentBendBones)
		{
			Now.Add(Pose[Index].GetLocation());
		}
		colony::BendJoints Rest = PawnBendJoints(GarmentBendRestPos);
		colony::BendJoints Cur = PawnBendJoints(Now);
		Cur.chest = PawnBendMatrix(Pose[GarmentBendBones[PawnBendChest]].GetRotation() * GarmentBendRestChest.Inverse());
		Cur.pelvisRot = PawnBendMatrix(Pose[GarmentBendBones[PawnBendPelvis]].GetRotation() * GarmentBendRestPelvis.Inverse());
		const colony::bends::Frame Frame = colony::bends::restFrame(Rest);
		Weights = colony::bends::weights(colony::bends::features(Cur, Frame), colony::bends::features(Rest, Frame));
	}
	else if (bOn)
	{
		return;
	}
	for (float& Weight : Weights)
	{
		Weight *= ClothBendScale;  // a big body's cloth folds deeper (colony::clothBend)
	}
	// Set only what changed by more than a hair (each change re-uploads the garment's morphs).
	bool bChanged = GarmentBendWeights.Num() != colony::bends::kMorphCount;
	for (int32 I = 0; !bChanged && I < colony::bends::kMorphCount; ++I)
	{
		bChanged = FMath::Abs(GarmentBendWeights[I] - Weights[static_cast<size_t>(I)]) > 0.01f;
	}
	if (!bChanged)
	{
		return;
	}
	GarmentBendWeights.SetNum(colony::bends::kMorphCount);
	const TArray<FName>& Names = PawnBendMorphNames();
	for (UMeshComponent* Mesh : WornMeshes)
	{
		if (USkeletalMeshComponent* Garment = Cast<USkeletalMeshComponent>(Mesh))
		{
			for (int32 I = 0; I < colony::bends::kMorphCount; ++I)
			{
				Garment->SetMorphTarget(Names[I], Weights[static_cast<size_t>(I)], false);
			}
		}
	}
	for (int32 I = 0; I < colony::bends::kMorphCount; ++I)
	{
		GarmentBendWeights[I] = Weights[static_cast<size_t>(I)];
	}
	if (!bOn)
	{
		GarmentBendWeights.Reset();  // all set to 0 once: nothing more to do while off
	}
}

void ASimPawnActor::SetMakeHumanHairCovered(bool bCovered)
{
	if (!MakeHumanMesh || bCovered == !CoveredHairSections.IsEmpty())
	{
		return;
	}
	if (bCovered)
	{
		const TArray<FSkeletalMaterial>& Slots = MakeHumanMesh->GetSkeletalMeshAsset() ? MakeHumanMesh->GetSkeletalMeshAsset()->GetMaterials() : TArray<FSkeletalMaterial>();
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			if (PawnIsScalpHairSlot(Slots[I].MaterialSlotName.ToString()) && MakeHumanMesh->IsMaterialSectionShown(I, 0))
			{
				MakeHumanMesh->ShowMaterialSection(I, 0, false, 0);
				CoveredHairSections.Add(I);
			}
		}
	}
	else
	{
		for (const int32 I : CoveredHairSections)
		{
			MakeHumanMesh->ShowMaterialSection(I, 0, true, 0);
		}
		CoveredHairSections.Reset();
	}
}

void ASimPawnActor::ApplyApparel(USimPawnSubsystem& Pawns, const FSimPawnApparel& Wanted, uint64 Key)
{
	ApparelKey = Key;
	bApparelApplied = true;
	if (MakeHumanMesh)
	{
		ApplyGarments(Pawns, Wanted);
		return;
	}
	if (!MetaHuman || !MetaHumanBody)
	{
		return;  // a mannequin has no clothes to change
	}
	EnsureBareLayer(Pawns);
	if ((BareLayer.IsEmpty() && !bFullBody) || !DefaultTop || !DefaultTrousers)
	{
		return;  // no clothes assets, or no looks meshes to put away: Kellan's own clothes stay
	}

	if (!Wanted.SameStructure(Apparel))
	{
		DestroyWorn();
		++ApparelRebuilds;
		USkinnedMeshComponent* Leader = DefaultTop && DefaultTop->LeaderPoseComponent.IsValid() ? DefaultTop->LeaderPoseComponent.Get() : MetaHumanBody.Get();
		for (const FSimWornPiece& Piece : Wanted.Pieces)
		{
			for (const FSimWornMesh& Part : Piece.Meshes)
			{
				UObject* Asset = Pawns.GetClothesAsset(Part.Path);
				UMeshComponent* Made = nullptr;
				if (USkeletalMesh* Skinned = Cast<USkeletalMesh>(Asset); Skinned && Part.Bone.IsNone())
				{
					USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(MetaHuman);
					Component->SetSkeletalMeshAsset(Skinned);
					Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Component->SetCanEverAffectNavigation(false);
					Component->SetupAttachment(MetaHuman->GetRootComponent());
					Component->RegisterComponent();
					Component->SetLeaderPoseComponent(Leader);
					Made = Component;
				}
				else if (UStaticMesh* Prop = Cast<UStaticMesh>(Asset); Prop && !Part.Bone.IsNone())
				{
					UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(MetaHuman);
					Component->SetStaticMesh(Prop);
					Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Component->SetCanEverAffectNavigation(false);
					Component->SetupAttachment(MetaHumanBody, Part.Bone);
					Component->RegisterComponent();
					Made = Component;
				}
				if (Made)
				{
					WornMeshes.Add(Made);
					WornMeshItems.Add(Piece.Item);
				}
			}
		}
	}
	Apparel = Wanted;
	// With the whole body, a pawn that wears nothing at all goes barefoot (the sim has no footwear: dressed pawns keep Kellan's shoes).
	if (bFullBody && DefaultShoes)
	{
		DefaultShoes->SetVisibility(!Apparel.Pieces.IsEmpty());
	}

	// Colour and wear of every mesh, rebuilt or not.
	for (const FSimWornPiece& Piece : Apparel.Pieces)
	{
		for (int32 I = 0; I < WornMeshItems.Num(); ++I)
		{
			if (WornMeshItems[I] == Piece.Item && WornMeshes.IsValidIndex(I) && WornMeshes[I])
			{
				StyleWornMesh(WornMeshes[I], Piece);
			}
		}
	}
	UpdateHairVisibility();
}

void ASimPawnActor::PlayHitReaction(const FVector& ShotDirection, float Strength)
{
	ReactionDirection = FVector(ShotDirection.X, ShotDirection.Y, 0.0).GetSafeNormal();
	if (ReactionDirection.IsNearlyZero())
	{
		ReactionDirection = GetActorForwardVector();
	}
	ReactionStrength = FMath::Clamp(Strength, 0.0f, 1.0f);
	LeanCarry = ReactionAge < kHitReactionSeconds ? LeanShown : FQuat::Identity;
	ReactionAge = 0.0f;
	++HitReactions;
	if (FlightWeight > 0.0f)
	{
		FlightFlow.hit(ReactionStrength, FVector::DotProduct(ReactionDirection, GetActorRightVector()) > 0.0 ? -1.0f : 1.0f);
	}
	// Every hit that reaches the body (or its armour) shows a moment of pain on the face (docs/design/focus.md "Faces").
	PainFaceLeft = PawnPainFaceSeconds;
	++PainFacesShown;
}

// ---------------------------------------------------------------------------
// Fight faces (sneed, docs/design/focus.md "Faces"). Cosmetic.

void ASimPawnActor::UpdateFightFace(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	// Angry while it fights hand to hand: swinging, blocking, or locked on with a melee weapon or bare hands (a gun in the
	// hands is not a melee fight), or in a fist fight; held a few seconds so it does not drop between blows.
	const bool bGun = Now.weapon.valid() && Bridge.GetDefs() && Bridge.GetDefs()->get(Now.weapon).has("verbs");
	const bool bMelee = Now.meleePhase != colony::MeleePhase::Ready || (Now.blocking && !bGun) || Now.socialFight ||
		(Now.focusTarget != colony::kNoEntity && !bGun) || Now.executing != colony::kNoEntity;
	if (Now.executedBy != colony::kNoEntity && Now.downedAwake && !Now.dead)
	{
		// Somebody comes to put it to death: fear and pain on the face; one who defies them glares back.
		const bool bDefies = Now.executionTemper == static_cast<uint8>(colony::ExecutionTemper::Defies);
		AngryHoldLeft = bDefies ? PawnAngryHoldSeconds : 0.0f;
		PainFaceLeft = bDefies ? PainFaceLeft : FMath::Max(PainFaceLeft, 0.3f);
	}
	else if (Now.downed || Now.dead)
	{
		AngryHoldLeft = 0.0f;
	}
	else if (bMelee)
	{
		AngryHoldLeft = PawnAngryHoldSeconds;
	}
	else
	{
		AngryHoldLeft = FMath::Max(0.0f, AngryHoldLeft - GameDelta);
	}
	PainFaceLeft = Now.dead ? 0.0f : FMath::Max(0.0f, PainFaceLeft - GameDelta);
	const float PainWanted = PainFaceLeft > 0.0f ? 1.0f : 0.85f * EggFace.strain;  // bearing down on an egg: teeth together, eyes shut
	const float AngryWanted = AngryHoldLeft > 0.0f ? 1.0f : 0.0f;
	const float PainRate = GameDelta / (PainWanted > PainFace ? PawnPainFaceIn : PawnPainFaceOut);
	const float AngryRate = GameDelta / (AngryWanted > AngryFace ? PawnAngryFaceIn : PawnAngryFaceOut);
	const float OldPain = PainFace;
	const float OldAngry = AngryFace;
	PainFace = FMath::Clamp(PainFace + FMath::Clamp(PainWanted - PainFace, -PainRate, PainRate), 0.0f, 1.0f);
	AngryFace = FMath::Clamp(AngryFace + FMath::Clamp(AngryWanted - AngryFace, -AngryRate, AngryRate), 0.0f, 1.0f);
	if (!bLiveFaceActive && (PainFace != OldPain || AngryFace != OldAngry || (FaceBaseMesh.Get() != MakeHumanMesh.Get() && (PainFace > 0.0f || AngryFace > 0.0f))))
	{
		ApplyFightFace();
	}
}

void ASimPawnActor::UpdateSmoothOutline()
{
	// The body's second level of detail is the same body with a rounder outline (tools/makehuman/mh_smooth.py): near the
	// camera only, and only with the new bodies switched on (docs/design/body-builds.md).
	USkeletalMeshComponent* Mesh = MakeHumanMesh.Get();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset || Asset->GetLODNum() < 2)
	{
		return;
	}
	bool bNear = false;
	const float Metres = GPawnSmoothOutlineMetres.GetValueOnGameThread();
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (Metres > 0.0f && Controller && Controller->PlayerCameraManager && CreatorPeople::BuildsOn())
	{
		const double Reach = Metres * 100.0 * (Mesh->GetForcedLOD() == 2 ? 1.15 : 1.0);
		bNear = FVector::DistSquared(Controller->PlayerCameraManager->GetCameraLocation(), Mesh->GetComponentLocation()) < Reach * Reach;
	}
	const int32 Wanted = bNear ? 2 : 1;  // counted from 1
	if (bNear)
	{
		// What is hidden on the body (hair under a hat, a skirt's pubic hair) is hidden by level. The second number is a section of that
		// level, which wins over the slot where the level has a slot list of its own (an imported level can): none, so the slot counts.
		for (int32 Slot = 0; Slot < Asset->GetMaterials().Num(); ++Slot)
		{
			const bool bShown = Mesh->IsMaterialSectionShown(Slot, 0);
			if (Mesh->IsMaterialSectionShown(Slot, 1) != bShown)
			{
				Mesh->ShowMaterialSection(Slot, MAX_int32, bShown, 1);
			}
		}
	}
	if (Mesh->GetForcedLOD() != Wanted)
	{
		Mesh->SetForcedLOD(Wanted);
	}
}

namespace
{
	// The most of a captured face's own blinks that is kept once the pawn blinks for itself: a sad or tired face's heavy lids.
	constexpr float PawnCaptureLidMost = 0.25f;
}

void ASimPawnActor::UpdateLiveFace(const colony::ThingView& Now, float GameDelta, float RealDelta)
{
	USkeletalMeshComponent* Mesh = MakeHumanMesh.Get();
	const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
	RIM_CROWD_SCOPE(LiveFace);
	const bool bPreview = FacePreview.IsOn() && Mesh && Mesh->GetSkeletalMeshAsset();
	bool bWanted = bPreview || (bLiveFaceEnabled && GPawnLiveFace.GetValueOnGameThread() != 0 && Mesh && Mesh->GetSkeletalMeshAsset() && Library.IsLoaded());
	if (bWanted && !bPreview)
	{
		const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (Controller && Controller->PlayerCameraManager)
		{
			const double Reach = FMath::Max(1.0f, GPawnLiveFaceMetres.GetValueOnGameThread()) * 100.0;
			bWanted = FVector::DistSquared(Controller->PlayerCameraManager->GetCameraLocation(), Mesh->GetComponentLocation()) < Reach * Reach;
		}
	}
	if (!bWanted)
	{
		if (bLiveFaceActive && Mesh)
		{
			// Back to its own still face: what the capture moved goes back to 0, and the fight faces take over again.
			for (const TPair<FName, float>& Morph : LiveFaceSet)
			{
				Mesh->SetMorphTarget(Morph.Key, 0.0f, false);
			}
			Mesh->SetCustomPrimitiveDataVector4(8, FVector4(0.0, 0.0, 0.0, 0.0));
			FPawnEyes().Show(*Mesh);
			FaceBase.Reset();
			FaceBaseMesh = nullptr;
			if (PainFace > 0.0f || AngryFace > 0.0f)
			{
				ApplyFightFace();
			}
		}
		LiveFaceSet.Reset();
		bLiveFaceActive = false;
		return;
	}
	if (!bLiveFaceActive)
	{
		LiveFaceRandom.Initialize(static_cast<int32>(FCrc::StrCrc32(*GetName())));
	}
	else if (!bPreview && CrowdTiming::SavingsOn() && !Mesh->WasRecentlyRendered(0.25f))
	{
		// Near but not drawn (behind the camera): the face keeps its last look until it is seen again.
		LipSyncShare = 0.0f;
		return;
	}
	bLiveFaceActive = true;
	const float Delta = FMath::Clamp(GameDelta, 0.0f, 0.1f);
	// Its own eyes (colony::BodyLife, docs/design/eyes.md): what it looks at, its blinks and fright. The capture's eyes looked at
	// something in the studio, and give way to them.
	const colony::BodyLifePose EyeLife = bEyesForTest ? EyesForTest : GetAnim() && !bPreview ? GetAnim()->Inputs.Life : colony::BodyLifePose();
	const auto Channel = [&Library](float (&Set)[FPawnFaceMocapLibrary::Channels], const TCHAR* Name) -> float&
	{
		static float Nothing = 0.0f;
		const int32 Index = Library.ChannelIndex(Name);
		return Index == INDEX_NONE ? Nothing : Set[Index];
	};
	// The face is worked out as ARKit's curves (the capture's and the made faces'), laid on the body's own ARKit shapes
	// one to one, or on MakeHuman's units for a body built before it had them (docs/design/faces-mocap.md).
	const bool bDirect = FPawnFaceMocapLibrary::HasDirectShapes(Mesh->GetSkeletalMeshAsset());
	float Curves[FPawnFaceMocapLibrary::Channels] = {};
	TMap<FName, float> Face;
	// MetaHuman's takes' own face controls beyond the curves (the full face rig only, FPawnFaceMocapLibrary::RigControls).
	TArray<float> RigExtra;
	RigExtra.SetNumZeroed(bMetaHumanRig ? Library.RigControls.Num() : 0);
	if (bPreview)
	{
		// The expression viewer: only its face, in real time (the game stands paused behind the character screen).
		FacePreview.Tick(RealDelta, Face, Curves, &RigExtra);
	}
	else if (Now.dead)
	{
		// Dead: slack, the lids half down, the jaw dropped a little. No capture.
		Library.AddNamedCurves(PawnExpressionDead, 1.0f, Curves);
	}
	else if (Now.asleep || (Now.downed && !Now.downedAwake))
	{
		// Asleep or knocked out: eyes shut, lips just apart.
		Library.AddNamedCurves(PawnExpressionAsleep, 1.0f, Curves);
	}
	else
	{
		// The emotion the sim gives them, strongest first: a break or a fight, pain or fear, a talk, their mood.
		FName Emotion = TEXT("neutral");
		bool bTalking = false;
		float Amount = 1.0f;
		const bool bTalk = Now.talkDef.valid() && Now.talkSecondsLeft > 0;
		const USimSubsystem* FaceSim = bTalk ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
		const bool bSession = FaceSim && FaceSim->GetDefs() && FaceSim->GetDefs()->get(Now.talkDef).has("overseeing.weight");
		if (!LiveFaceEmotion.IsNone())
		{
			Emotion = LiveFaceEmotion;
			bTalking = bLiveFaceTalk;
			Amount = LiveFaceAmount;
		}
		else if (Now.mentalBreak.valid() || Now.socialFight || AngryFace > 0.0f)
		{
			Emotion = TEXT("anger");
			bTalking = Now.socialFight || bTalk;
		}
		else if (Now.terror.on)
		{
			Emotion = TEXT("fear");  // a psychic scream has them (docs/design/abilities.md)
		}
		else if (Now.downedAwake || PainFace > 0.0f || Now.pain > 0.45f)
		{
			Emotion = TEXT("fear");
			bTalking = Now.downedAwake;  // moaning and begging
		}
		else if (EggFace.relief > 0.2f)
		{
			// The egg is out: the brow smooths.
			Emotion = TEXT("happiness");
			Amount = 0.4f;
		}
		else if (bKissingNow)
		{
			// Kissing: soft and happy, mouth still (not talking), eyes closed below.
			Emotion = TEXT("happiness");
			Amount = 0.5f;
		}
		else if (Now.cowering || bSession)
		{
			// An overseer's session (docs/design/overseeing.md): the one stern, the other afraid.
			bTalking = bTalk && Now.talkStarted;
			Emotion = bTalking ? TEXT("anger") : TEXT("fear");
			Amount = 0.8f;
		}
		else if (bTalk)
		{
			bTalking = true;
			Emotion = !Now.talkOk ? TEXT("contempt") : (Now.mood > 70.0f ? TEXT("happiness") : (Now.mood >= 0.0f && Now.mood < 25.0f ? TEXT("sadness") : TEXT("neutral")));
		}
		else if (Now.mood >= 0.0f && (Now.mood < 25.0f || Now.moodBand >= 2))
		{
			Emotion = TEXT("sadness");
			Amount = 0.8f;
		}
		else if (Now.mood > 75.0f)
		{
			Emotion = TEXT("happiness");
			Amount = 0.7f;
		}
		if (bMetaHumanFace && !bTalking)
		{
			// "MetaHuman expressions" ticked: MetaHuman's own emotion loops where it has the emotion; talking keeps the
			// capture (MetaHuman's loops do not talk).
			Emotion = Library.MetaHumanEmotion(Emotion);
		}
		LiveFace.Tick(Delta, Emotion, bTalking, LiveFaceRandom);
		LiveFace.AddCurves(Curves, Amount);
		for (const TCHAR* Lid : {TEXT("eyeBlinkLeft"), TEXT("eyeBlinkRight")})
		{
			float& Blink = Channel(Curves, Lid);
			Blink = FMath::Lerp(Blink, FMath::Min(Blink, PawnCaptureLidMost), EyeLife.eyesOn);
		}
		LiveFace.AddRig(RigExtra, Amount);
		if (bKissingNow)
		{
			Library.AddNamedCurves(PawnExpressionAsleep, 0.85f, Curves);  // eyes shut, lips just apart
		}
		if (EggFace.relief > 0.0f && !bPreview)
		{
			Library.AddNamedCurves(PawnExpressionAsleep, 0.7f * EggFace.relief, Curves);  // a long breath with the eyes closed
		}
	}
	// What it makes of whoever it looks at (docs/design/looks-between-people.md): over the captured face, which steps back for it.
	if (!bPreview && !Now.dead && !Now.asleep && !bKissingNow)
	{
		float Felt = 0.0f;
		for (const float Share : EyeLife.feel)
		{
			Felt += Share;
		}
		if (Felt > 0.0f)
		{
			const float Under = 1.0f - 0.5f * FMath::Min(Felt, 1.0f);
			for (float& Curve : Curves)
			{
				Curve *= Under;
			}
			for (float& Control : RigExtra)
			{
				Control *= Under;
			}
			for (int32 Feel = 0; Feel < colony::kLookFeels; ++Feel)
			{
				Library.AddNamedCurves(PawnFeelCurves(static_cast<colony::LookFeel>(Feel)), EyeLife.feel[Feel], Curves);
			}
		}
	}
	// The fight faces on top (pain wins over anger), with the capture under them turned down as they come in.
	const float Pain = bPreview ? 0.0f : PainFace;
	const float Angry = bPreview ? 0.0f : AngryFace * (1.0f - PainFace);
	const float Fight = FMath::Max(Pain, Angry);
	if (Fight > 0.0f)
	{
		for (TPair<FName, float>& Morph : Face)
		{
			Morph.Value *= 1.0f - 0.6f * Fight;
		}
		for (float& Curve : Curves)
		{
			Curve *= 1.0f - 0.6f * Fight;
		}
		for (float& Control : RigExtra)
		{
			Control *= 1.0f - 0.6f * Fight;
		}
		Library.AddNamedCurves(PawnExpressionPain, Pain, Curves);
		Library.AddNamedCurves(PawnExpressionAngry, Angry, Curves);
	}
	// Alive at rest, and never the same on both sides (docs/design/photoreal-people.md). Not on the dead or the sleeping, nor on
	// an animal's head; a face shown in the viewer only gets the unevenness.
	if (IsLifelikeOn() && Kin.Kin <= 0 && !(Now.dead && !bPreview))
	{
		colony::LivingFaceInput Own;
		Own.person = FCrc::StrCrc32(*GetName());
		Own.seconds = static_cast<float>(FMath::Fmod(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, 3600.0));
		Own.rest = Now.rest;
		Own.mood = Now.mood;
		Own.afraid = FMath::Max3(EyeLife.lidWide, Pain, Angry);
		const colony::LivingFace Living = colony::livingFace(LifelikePeople::Rest(), Own);
		LifelikePeople::Uneven(Library, Living, Curves);
		if (!bPreview && !Now.asleep && !(Now.downed && !Now.downedAwake))
		{
			LifelikePeople::AddRest(Library, Living, (1.0f - Fight) * (bKissingNow ? 0.0f : 1.0f), Curves);
		}
	}
	// Lip sync: whatever voice clip this pawn is playing moves its mouth, over the face's own (PawnLipSync.h).
	LipSyncShare = 0.0f;
	if (!bPreview && !Now.dead && GPawnLipSync.GetValueOnGameThread() != 0)
	{
		const USoundSubsystem* Sound = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;
		TSharedPtr<const FSoundClip> VoiceClip;
		float VoiceSeconds = 0.0f;
		if (Sound && Sound->GetPawnVoiceClip(Now.id, VoiceClip, VoiceSeconds))
		{
			if (const TSharedPtr<const colony::LipTrack> Track = FPawnLipSync::TrackFor(VoiceClip))
			{
				LipSyncShare = FPawnLipSync::Apply(Library, *Track, VoiceSeconds, 1.0f, Curves);
			}
		}
	}
	// A roar, or fire breathed out (docs/design/abilities.md "Shockwave", "Dragon's breath"): the whole face goes with the mouth.
	if (const USpellSubsystem* Spells = !bPreview && !Now.dead && GetWorld() ? GetWorld()->GetSubsystem<USpellSubsystem>() : nullptr)
	{
		if (const float Open = Spells->GetOpenMouth(Now.id); Open > 0.01f)
		{
			const TPair<const TCHAR*, float> Roar[] = {{TEXT("jawOpen"), 0.95f}, {TEXT("browDownLeft"), 0.75f}, {TEXT("browDownRight"), 0.75f}, {TEXT("noseSneerLeft"), 0.55f}, {TEXT("noseSneerRight"), 0.55f},
				{TEXT("mouthStretchLeft"), 0.30f}, {TEXT("mouthStretchRight"), 0.30f}, {TEXT("eyeSquintLeft"), 0.35f}, {TEXT("eyeSquintRight"), 0.35f}};
			for (const TPair<const TCHAR*, float>& Part : Roar)
			{
				Channel(Curves, Part.Key) = FMath::Max(Channel(Curves, Part.Key), Part.Value * Open);
			}
			Channel(Curves, TEXT("mouthClose")) *= 1.0f - Open;
		}
	}
	// What a drug does to a face (Motions `face`), the lips closing round a smoke or a bottle, and rounded to let the smoke out
	// (docs/design/smoking.md).
	if (!bPreview && !Now.dead && !Now.asleep)
	{
		const USimSubsystem* FaceSource = MotionTrack.playing().valid() && Fight <= 0.0f && LipSyncShare <= 0.0f ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
		const std::string HighFace = FaceSource && FaceSource->GetDefs() && MotionTrack.atMain() ? FaceSource->GetDefs()->get(MotionTrack.playing()).text("face") : std::string();
		if (!HighFace.empty())
		{
			Library.AddNamedCurves(PawnArkitExpression(HighFace.c_str()), 0.7f, Curves);
		}
		const USmokingSubsystem* Smoking = GetWorld()->GetSubsystem<USmokingSubsystem>();
		const float Blows = Smoking ? Smoking->GetBreathing(Now.id) : 0.0f;
		const TPair<const TCHAR*, float> Lips[] = {{TEXT("mouthPucker"), FMath::Max(0.62f * LipsRound, 0.35f * Blows)}, {TEXT("mouthFunnel"), FMath::Max(0.22f * LipsRound, 0.6f * Blows)},
			{TEXT("jawOpen"), 0.28f * Blows}, {TEXT("cheekPuff"), 0.12f * Blows}, {TEXT("eyeSquintLeft"), 0.25f * LipsRound}, {TEXT("eyeSquintRight"), 0.25f * LipsRound}};
		for (const TPair<const TCHAR*, float>& Part : Lips)
		{
			Channel(Curves, Part.Key) = FMath::Max(Channel(Curves, Part.Key), Part.Value);
		}
		Channel(Curves, TEXT("mouthClose")) *= 1.0f - Blows;
	}
	// Where the eyes look, and the lids with them.
	FPawnEyes Eyes = FPawnEyes::Take(Library, Curves);
	Eyes.Yaw = Eyes.Yaw * (1.0f - EyeLife.eyesOn) + EyeLife.eyeYaw;
	Eyes.Pitch = Eyes.Pitch * (1.0f - EyeLife.eyesOn) + EyeLife.eyePitch;
	Eyes.Verge = Eyes.Verge * (1.0f - EyeLife.eyesOn) + EyeLife.eyeVerge;
	Eyes.Fear = Now.dead && !bPreview ? 1.0f : FMath::Max(EyeLife.pupilFear, bPreview ? 0.0f : 0.6f * PainFace);
	Eyes.Show(*Mesh);
	for (const TCHAR* Lid : {TEXT("eyeBlinkLeft"), TEXT("eyeBlinkRight")})
	{
		Channel(Curves, Lid) = FMath::Max(Channel(Curves, Lid), EyeLife.lidShut);
	}
	for (const TCHAR* Lid : {TEXT("eyeWideLeft"), TEXT("eyeWideRight")})
	{
		Channel(Curves, Lid) = FMath::Max(Channel(Curves, Lid), EyeLife.lidWide);
	}
	for (const TCHAR* Lid : {TEXT("eyeSquintLeft"), TEXT("eyeSquintRight")})
	{
		Channel(Curves, Lid) = FMath::Max(Channel(Curves, Lid), EyeLife.lidSquint);
	}
	// An animal's tongue: panting and licking (colony::BodyLife). The jaw opens as far as the tongue's pose was made for.
	float TongueSide = 0.0f;
	if (Kin.Kin > 0 && KinHeadWeight > 0.0f && !bPreview && !Now.dead && !Now.asleep && GetAnim())
	{
		const colony::BodyLifePose& Life = GetAnim()->Inputs.Life;
		const float Out = Life.tongueReach + Life.tongueHang + Life.tongueUp;
		if (Out > 0.001f)
		{
			const int32 Jaw = Library.ChannelIndex(TEXT("jawOpen"));
			const int32 Shut = Library.ChannelIndex(TEXT("mouthClose"));
			if (Jaw != INDEX_NONE)
			{
				// The pose's jaw is how far the shape itself is on, so the curve's own gain is taken out.
				Curves[Jaw] = FMath::Max(Curves[Jaw], (Life.tongueReach * KinTongueReach.Jaw + Life.tongueHang * KinTongueHang.Jaw + Life.tongueUp * KinTongueUp.Jaw) / FMath::Max(Library.Gain[Jaw], 0.1f));
			}
			if (Shut != INDEX_NONE)
			{
				Curves[Shut] *= 1.0f - FMath::Min(Out, 1.0f);
			}
			Face.Add(KinTongueReach.Morph, Life.tongueReach);
			Face.Add(KinTongueHang.Morph, Life.tongueHang);
			Face.Add(KinTongueUp.Morph, Life.tongueUp);
			TongueSide = Life.tongueSide;
		}
	}
	for (float& Curve : Curves)
	{
		Curve = FMath::Clamp(Curve, 0.0f, 1.0f);
	}
	if (const int32 Jaw = Kin.Kin > 0 && KinHeadWeight > 0.0f ? Library.ChannelIndex(TEXT("jawOpen")) : INDEX_NONE; Jaw != INDEX_NONE)
	{
		// A long muzzle opens wide enough at the shape's own full move; the gain that helps a person's mouth would unhinge it.
		Curves[Jaw] = FMath::Min(Curves[Jaw], 1.05f / FMath::Max(Library.Gain[Jaw], 0.1f));
	}
	// Its ears: by how it feels (colony::BodyLife), in the expression viewer by the face shown. Under a hat they lie flat already.
	float Ears[2] = {0.0f, 0.0f};
	float Frill = 0.0f;
	if (Kin.Kin > 0 && KinHeadWeight > 0.0f && KinEarCover == 0 && !bHeadwearDrawn)
	{
		if (bPreview)
		{
			Ears[0] = Ears[1] = KinEarsForFace(Curves);
			Frill = KinFrillForFace(Curves);
		}
		else if (GetAnim())
		{
			Ears[0] = GetAnim()->Inputs.Life.earLeft;
			Ears[1] = GetAnim()->Inputs.Life.earRight;
			Frill = GetAnim()->Inputs.Life.frill;
		}
	}
	if (LipSyncShare > 0.0f)
	{
		const int32 JawChannel = Library.ChannelIndex(TEXT("jawOpen"));
		const int32 CloseChannel = Library.ChannelIndex(TEXT("mouthClose"));
		LipSyncJaw = JawChannel != INDEX_NONE ? Curves[JawChannel] : 0.0f;
		LipSyncClose = CloseChannel != INDEX_NONE ? Curves[CloseChannel] : 0.0f;
	}
	Library.CurvesToMorphs(Curves, bDirect, 1.0f, Face);
	if (Kin.Kin > 0)
	{
		KinAddFace(Kin.Kin, KinHeadWeight, Face);  // an animal's head has these units of its own, not MetaHuman's
	}
	else if (bMetaHumanRig)
	{
		Library.ToMetaHumanRig(Mesh->GetSkeletalMeshAsset(), Face, &RigExtra);
	}
	else if (bMetaHumanShapes)
	{
		Library.ToMetaHumanShapes(Mesh->GetSkeletalMeshAsset(), Face);
	}
	for (TPair<FName, float>& Last : LiveFaceSet)
	{
		if (!Face.Contains(Last.Key))
		{
			Mesh->SetMorphTarget(Last.Key, 0.0f, false);
		}
	}
	LiveFaceSet.Reset();
	for (const TPair<FName, float>& Morph : Face)
	{
		const float Value = FMath::Clamp(Morph.Value, 0.0f, Library.Ceiling(Morph.Key)) * KinLidReach(Kin, KinHeadWeight, Morph.Key);
		Mesh->SetMorphTarget(Morph.Key, Value, false);
		LiveFaceSet.Add(Morph.Key, Value);
	}
	if (TongueSide != 0.0f)
	{
		Mesh->SetMorphTarget(KinTongueSide, TongueSide, false);  // either way, so not held to 0 and up like the rest
		LiveFaceSet.Add(KinTongueSide, TongueSide);
	}
	if (Ears[0] != 0.0f || Ears[1] != 0.0f)
	{
		Mesh->SetMorphTarget(KinEarBackL, Ears[0], false);
		Mesh->SetMorphTarget(KinEarBackR, Ears[1], false);
		LiveFaceSet.Add(KinEarBackL, Ears[0]);
		LiveFaceSet.Add(KinEarBackR, Ears[1]);
	}
	if (Frill > 0.0f)
	{
		Mesh->SetMorphTarget(KinFrillHalf, KinFrillHalfFor(Frill), false);
		Mesh->SetMorphTarget(KinFrillOpen, KinFrillOpenFor(Frill), false);
		LiveFaceSet.Add(KinFrillHalf, KinFrillHalfFor(Frill));
		LiveFaceSet.Add(KinFrillOpen, KinFrillOpenFor(Frill));
	}
	// The skin's wrinkles (custom primitive data 8 to 11: forehead, brow furrow, smile, nose) from the face as it is now,
	// as the creator works them out.
	const auto U = [&Face](const TCHAR* Name)
	{
		const float* Found = Face.Find(FName(Name));
		return Found ? FMath::Clamp(*Found, 0.0f, 1.0f) : 0.0f;
	};
	const auto Either = [&U](const TCHAR* Left, const TCHAR* Right) { return FMath::Max(U(Left), U(Right)); };
	const float Forehead = 0.8f * FMath::Max3(Either(TEXT("Face_EyebrowsLeftUp"), TEXT("Face_EyebrowsRightUp")),
		0.35f * Either(TEXT("Face_EyebrowsLeftInnerUp"), TEXT("Face_EyebrowsRightInnerUp")), 0.7f * Either(TEXT("Face_EyebrowsLeftExternUp"), TEXT("Face_EyebrowsRightExternUp")));
	const float Furrow = FMath::Max3(U(TEXT("Face_EyebrowsLeftDown")), U(TEXT("Face_EyebrowsRightDown")), U(TEXT("Face_NoseCompression")));
	const float Smile = FMath::Max3(FMath::Max(U(TEXT("Face_MouthCornerPuller")), Either(TEXT("Face_MouthCornerPullerL"), TEXT("Face_MouthCornerPullerR"))),
		0.7f * Either(TEXT("Face_EyeLeftSlit"), TEXT("Face_EyeRightSlit")), FMath::Max(U(TEXT("Face_MouthUpwardRetraction")), Either(TEXT("Face_MouthUpwardRetractionL"), TEXT("Face_MouthUpwardRetractionR"))));
	const float Nose = FMath::Max3(U(TEXT("Face_NoseLeftElevation")), U(TEXT("Face_NoseRightElevation")), U(TEXT("Face_NoseDepression")));
	// The same from the curves (a body with ARKit shapes has no units moving); whichever is more.
	const FVector4f FromCurves = Library.Wrinkles(Curves);
	Mesh->SetCustomPrimitiveDataVector4(8, FVector4(FMath::Max(Forehead, FromCurves.X), FMath::Max(Furrow, FromCurves.Y), FMath::Max(Smile, FromCurves.Z), FMath::Max(Nose, FromCurves.W)));
}

void ASimPawnActor::SetMetaHumanHeadMesh(bool bOn)
{
	if (bMetaHumanHeadMesh == bOn)
	{
		return;
	}
	bMetaHumanHeadMesh = bOn;
	if (UWorld* World = GetWorld(); World && bHasLooks)
	{
		if (USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>())
		{
			ApplyMakeHuman(*Pawns);
		}
	}
}

void ASimPawnActor::SetMetaHumanRig(bool bOn)
{
	if (bMetaHumanRig == bOn)
	{
		return;
	}
	bMetaHumanRig = bOn;
	ResetFaceShapes();
}

void ASimPawnActor::SetMetaHumanShapes(bool bOn)
{
	if (bMetaHumanShapes == bOn)
	{
		return;
	}
	bMetaHumanShapes = bOn;
	ResetFaceShapes();
}

void ASimPawnActor::ResetFaceShapes()
{
	// The other set's shapes go back to 0; the next face tick (or fight face) sets the new set.
	if (USkeletalMeshComponent* Mesh = MakeHumanMesh.Get())
	{
		for (const TPair<FName, float>& Morph : LiveFaceSet)
		{
			Mesh->SetMorphTarget(Morph.Key, 0.0f, false);
		}
	}
	LiveFaceSet.Reset();
	FaceBase.Reset();
	FaceBaseMesh = nullptr;
}

void ASimPawnActor::ApplyFightFace()
{
	USkeletalMeshComponent* Mesh = MakeHumanMesh.Get();
	// The body changed under the faces (looks applied again): its own face is the new base.
	if (FaceBaseMesh.Get() != Mesh)
	{
		FaceBase.Reset();
		FaceBaseMesh = Mesh;
	}
	if (!Mesh || !Mesh->GetSkeletalMeshAsset())
	{
		return;
	}
	const bool bShowing = PainFace > 0.0f || AngryFace > 0.0f;
	// The two faces as morphs on this body (its ARKit shapes, or MakeHuman's units on an older body).
	const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
	const bool bDirect = FPawnFaceMocapLibrary::HasDirectShapes(Mesh->GetSkeletalMeshAsset());
	TMap<FName, float> PainMorphs;
	TMap<FName, float> AngryMorphs;
	{
		float Curves[FPawnFaceMocapLibrary::Channels] = {};
		Library.AddNamedCurves(PawnExpressionPain, 1.0f, Curves);
		FPawnEyes::Take(Library, Curves);
		Library.CurvesToMorphs(Curves, bDirect, 1.0f, PainMorphs);
		FMemory::Memzero(Curves, sizeof(Curves));
		Library.AddNamedCurves(PawnExpressionAngry, 1.0f, Curves);
		FPawnEyes::Take(Library, Curves);
		Library.CurvesToMorphs(Curves, bDirect, 1.0f, AngryMorphs);
		if (Kin.Kin > 0)
		{
			KinAddFace(Kin.Kin, KinHeadWeight, PainMorphs);
			KinAddFace(Kin.Kin, KinHeadWeight, AngryMorphs);
		}
		else if (bMetaHumanRig)
		{
			Library.ToMetaHumanRig(Mesh->GetSkeletalMeshAsset(), PainMorphs, nullptr);
			Library.ToMetaHumanRig(Mesh->GetSkeletalMeshAsset(), AngryMorphs, nullptr);
		}
		else if (bMetaHumanShapes)
		{
			Library.ToMetaHumanShapes(Mesh->GetSkeletalMeshAsset(), PainMorphs);
			Library.ToMetaHumanShapes(Mesh->GetSkeletalMeshAsset(), AngryMorphs);
		}
	}
	if (FaceBase.IsEmpty())
	{
		if (!bShowing)
		{
			return;
		}
		// Keep the face it has now (the creator's or randomizer's expression units): the fight faces go on top of it.
		for (const TMap<FName, float>* Fight : {&PainMorphs, &AngryMorphs})
		{
			for (const TPair<FName, float>& Morph : *Fight)
			{
				FaceBase.Add(Morph.Key, Mesh->GetMorphTarget(Morph.Key) / KinLidReach(Kin, KinHeadWeight, Morph.Key));
			}
		}
		const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
		const auto At = [&Data](int32 i) { return Data.IsValidIndex(i) ? Data[i] : 0.0f; };
		FaceBaseWrinkles = FVector4f(At(8), At(9), At(10), At(11));
	}
	// Pain wins over anger while it lasts.
	const float Pain = PainFace;
	const float Angry = AngryFace * (1.0f - PainFace);
	TMap<FName, float> Face = FaceBase;
	for (const TPair<FName, float>& Morph : PainMorphs)
	{
		Face.FindOrAdd(Morph.Key) += Morph.Value * Pain;
	}
	for (const TPair<FName, float>& Morph : AngryMorphs)
	{
		Face.FindOrAdd(Morph.Key) += Morph.Value * Angry;
	}
	for (const TPair<FName, float>& Morph : Face)
	{
		Mesh->SetMorphTarget(Morph.Key, FMath::Clamp(Morph.Value, 0.0f, Library.Ceiling(Morph.Key)) * KinLidReach(Kin, KinHeadWeight, Morph.Key), false);
	}
	// The skin's wrinkle map (custom primitive data 8 to 11: forehead, brow furrow, smile, nose), as the creator sets it.
	const float Furrow = FMath::Max(FaceBaseWrinkles.Y, FMath::Max(Pain * 0.9f, Angry));
	const float Nose = FMath::Max(FaceBaseWrinkles.W, FMath::Max(Pain * 0.25f, Angry * 0.5f));
	const float Forehead = FMath::Max(FaceBaseWrinkles.X, Pain * 0.1f);
	Mesh->SetCustomPrimitiveDataVector4(8, FVector4(Forehead, Furrow, FaceBaseWrinkles.Z, Nose));
	if (!bShowing)
	{
		FaceBase.Reset();  // back to its own face; the next fight takes it afresh
	}
}

namespace
{
	// Whole-body react clips by the side the shot came from: front, right, back, left (Mixamo, retargeted).
	const TCHAR* const PawnHitClipSmall[4] = {TEXT("Mixamo/Magic/A_ProMagicStandingReactSmallFromFront"), TEXT("Mixamo/Magic/A_ProMagicStandingReactSmallFromRight"),
		TEXT("Mixamo/Magic/A_ProMagicStandingReactSmallFromBack"), TEXT("Mixamo/Magic/A_ProMagicStandingReactSmallFromLeft")};
	const TCHAR* const PawnHitClipLarge[4] = {TEXT("Mixamo/Magic/A_ProMagicStandingReactLargeFromFront"), TEXT("Mixamo/Magic/A_ProMagicStandingReactLargeFromRight"),
		TEXT("Mixamo/Magic/A_ProMagicStandingReactLargeFromBack"), TEXT("Mixamo/Magic/A_ProMagicStandingReactLargeFromLeft")};

	UAnimSequence* PawnHitClipLoad(const TCHAR* Rel)
	{
		const FString Name = FPaths::GetBaseFilename(Rel);
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/%s.%s"), Rel, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

bool ASimPawnActor::PlayHitClip(const FVector& ShotDirection, bool bStaggered)
{
	USimPawnAnimInstance* Anim = GetAnim();
	if (!Anim || bRagdoll || IsJumping() || StanceHeight < 0.9f || RollProgress > 0.0f || Swing.IsActive())
	{
		return false;
	}
	// The side the shot came from, in the pawn's own frame: it travels along ShotDirection, so it came from -ShotDirection.
	const FVector From = -FVector(ShotDirection.X, ShotDirection.Y, 0.0).GetSafeNormal();
	if (From.IsNearlyZero())
	{
		return false;
	}
	const double Ahead = FVector::DotProduct(From, GetActorForwardVector());
	const double Right = FVector::DotProduct(From, GetActorRightVector());
	const int32 Side = FMath::Abs(Ahead) >= FMath::Abs(Right) ? (Ahead >= 0.0 ? 0 : 2) : (Right >= 0.0 ? 1 : 3);
	// A clip the sim moves the body along (a stagger, a swing) already shows the hit: it is not cut off for a react.
	// Nor is a react restarted by every bullet of a burst (each restart snapped the body back to the clip's start):
	// the hit layer's wobble shows the later ones.
	if (IsInMotionClip() || (HitMontage.IsValid() && Anim->Montage_IsPlaying(HitMontage.Get()) && HitClipAge < PawnHitClipMinGap))
	{
		return false;
	}
	UAnimSequence* Clip = PawnHitClipLoad(bStaggered ? PawnHitClipLarge[Side] : PawnHitClipSmall[Side]);
	// On the upper body only (sneed 2026-11-18: no animation resets): the legs keep walking or standing as they were
	// and the react blends in over the pose the body is in, instead of the whole body jumping into the clip's stance
	// and stepping where the sim does not move it.
	UAnimMontage* Montage = Clip ? UAnimMontage::CreateSlotAnimationAsDynamicMontage(Clip, USimPawnAnimInstance::UpperBodySlot,
		PawnHitClipBlendIn, PawnHitClipBlendOut) : nullptr;
	if (!Montage)
	{
		return false;
	}
	Montage->bEnableAutoBlendOut = false;
	if (Anim->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false) <= 0.0f)
	{
		return false;
	}
	HitMontage = Montage;
	HitClipAge = 0.0f;
	// Start releasing early enough for the fade itself to be part of the recovery.
	HitClipEndSeconds = FMath::Min(Clip->GetPlayLength(), bStaggered ? 0.65f : 0.25f);
	++HitClipsPlayed;
	return true;
}

namespace
{
	/** A bone's place in the animation's own mesh space at `Time`: its own and every parent's transform, multiplied up. */
	FVector PawnMotionBoneAt(const UAnimSequence& Clip, int32 Bone, double Time)
	{
		const FReferenceSkeleton& Ref = Clip.GetSkeleton()->GetReferenceSkeleton();
		const FAnimExtractContext Context(Time);
		FTransform Out = FTransform::Identity;
		for (int32 At = Bone; At != INDEX_NONE; At = Ref.GetParentIndex(At))
		{
			FTransform Local;
			Clip.GetBoneTransform(Local, FSkeletonPoseBoneIndex(At), Context, false);
			Out = Out * Local;
		}
		return Out.GetLocation();
	}
}

namespace
{
	/** The instance of Montage that shows most on Anim (playing, or stopped and fading out). */
	const FAnimMontageInstance* PawnMontageShown(const UAnimInstance* Anim, const TWeakObjectPtr<UAnimMontage>& Montage)
	{
		const FAnimMontageInstance* Best = nullptr;
		if (Anim && Montage.IsValid())
		{
			for (const FAnimMontageInstance* Each : Anim->MontageInstances)
			{
				if (Each && Each->Montage == Montage.Get() && Each->IsValid() && (!Best || Each->GetWeight() > Best->GetWeight()))
				{
					Best = Each;
				}
			}
		}
		return Best;
	}
}

/**
 * The set-back: the drawn hips' travel at each montage's own moment, as much as each shows (blending in or out): the
 * clip now playing, and the one it took over from while that fades out (without it the body jumped forward by the old
 * clip's travel the moment a second swing or stagger began). Ahead > 0: as it will be after the mesh moves the montages
 * on by that much time (the estimate for placing the body before its pose is worked out); 0: as the pose now is.
 */
FVector ASimPawnActor::MotionSetBack(double Ahead) const
{
	const USimPawnAnimInstance* Anim = GetAnim();
	// The mannequin faces +Y in its own space and the actor +X, so the mesh's +Y is the actor's +X and its -X the
	// actor's +Y (right); the body is scaled by the pawn's height, and so is its hips' travel.
	const float Height = GetBodyScale();
	double TotalWeight = 0.0;
	const auto SetBack = [Height, Ahead, &TotalWeight](const FAnimMontageInstance& Playing, const UAnimSequence& PlayingAsset, int32 Pelvis, const FVector& PelvisStart)
	{
		const double Play = Playing.IsPlaying() ? Ahead * static_cast<double>(Playing.GetPlayRate()) : 0.0;
		const double At = FMath::Clamp(static_cast<double>(Playing.GetPosition()) + Play, 0.0, static_cast<double>(PlayingAsset.GetPlayLength()));
		const FVector Travel = PawnMotionBoneAt(PlayingAsset, Pelvis, At) - PelvisStart;
		double Weight = Playing.GetWeight();
		const FAlphaBlend& Blend = Playing.GetBlend();
		const double Remaining = Blend.GetBlendTimeRemaining();
		if (Remaining > 1.0e-4 && Ahead > 0.0)
		{
			Weight += (static_cast<double>(Blend.GetDesiredValue()) - Weight) * FMath::Min(1.0, Ahead / Remaining);
		}
		TotalWeight += Weight;
		return FVector(-Travel.Y, Travel.X, 0.0) * Weight * Height;
	};
	FVector Sum = FVector::ZeroVector;
	const FAnimMontageInstance* Shown = PawnMontageShown(Anim, MotionMontage);
	if (Shown && MotionAsset.IsValid() && MotionPelvisBone != INDEX_NONE && !bMotionUpper)
	{
		Sum += SetBack(*Shown, *MotionAsset.Get(), MotionPelvisBone, MotionPelvisStart);
		Sum += GetUpPlantOffset * Shown->GetWeight();
	}
	const FAnimMontageInstance* Out = MotionOutMontage != MotionMontage ? PawnMontageShown(Anim, MotionOutMontage) : nullptr;
	if (Out && MotionOutAsset.IsValid() && MotionOutPelvisBone != INDEX_NONE)
	{
		Sum += SetBack(*Out, *MotionOutAsset.Get(), MotionOutPelvisBone, MotionOutPelvisStart);
	}
	// The slot's pose shares out more than a whole between the two (a clip taken up again at full weight while the copy
	// it replaced still fades): each counts its share of the pose, not all of its weight. Summed whole, the body was drawn
	// a whole lunge behind its place and slid up to it (PC recording 2026-12-10, the last frames of every lunge).
	if (TotalWeight > 1.0)
	{
		Sum /= TotalWeight;
	}
	return Sum;
}

void ASimPawnActor::RefreshMotionSetBack()
{
	// Called once the body's pose for this frame is worked out, before it is drawn: the set-back from the very moments
	// and weights that pose used, the body moved by what the estimate missed. The estimate could not know a hitch's
	// frame time or when the mesh moved the blend on (PC 2026-11-24: the hips 20 to 100 cm off for a frame at a roll's end).
	if (!Body || bRagdoll || (MotionOffset.IsNearlyZero(0.01) && !MotionMontage.IsValid() && !MotionOutMontage.IsValid()))
	{
		return;
	}
	const FVector Exact = MotionSetBack(0.0);
	const FVector Missed = Exact - MotionOffset;
	if (!Missed.IsNearlyZero(0.01) && Missed.SizeSquared() < FMath::Square(250.0))
	{
		Body->SetRelativeLocation(Body->GetRelativeLocation() + Missed);
		MotionOffset = Exact;
	}
}

void ASimPawnActor::RefreshTraverseSetBack()
{
	// A landing under way (UpdateTraverse): with this frame's pose worked out, the hips are put over the actor (the sim's
	// spot on its roll) and the lowest of the feet, hands, hips and head on the ground, the body moved by what the last
	// frame's placing missed. Read off the mesh as drawn, so however a clip's root is authored nothing pops. Where the
	// fall left the hips and the lowest joint is carried into the landing and eased out, so the touch-down has no step
	// (PC smoke 2026-11-29: the hips dropped 21 cm and slid 21 cm in the roll's first frame).
	// A finished move's clip fading out (UpdateTraverse's !bOn branch): its travel taken out is set there from the weight
	// the last pose used, but the pose drawn now has this frame's weight, and once the clip is gone it has no travel at
	// all. At 60 fps the two differ by a centimetre; at 12 fps a frame takes a third of the 0.25 s blend-out, and the
	// frame the roll's clip ended the hips were drawn 2.5 m off for a frame (PC smoke 2026-12-08, parkour_slow). So the
	// body is set to the very weight drawn, and to nought the frame the clip is gone.
	if (Body && !bRagdoll && !TraverseMontage.IsValid())
	{
		if (MixamoFadeMontage.IsValid())
		{
			const FAnimMontageInstance* Fading = PawnMontageShown(GetAnim(), MixamoFadeMontage);
			const FVector Exact = Fading ? MixamoFadeOffset * Fading->GetWeight() : FVector::ZeroVector;
			Body->SetRelativeLocation(Body->GetRelativeLocation() + (Exact - TraverseOffset));
			TraverseOffset = Exact;
		}
		if (LandFadeMontage.IsValid())
		{
			const FAnimMontageInstance* Fading = PawnMontageShown(GetAnim(), LandFadeMontage);
			const FVector Exact = Fading ? LandFadeOffset * Fading->GetWeight() : FVector::ZeroVector;
			Body->SetRelativeLocation(Body->GetRelativeLocation() + (Exact - TraverseOffset));
			TraverseOffset = Exact;
			if (!Fading)
			{
				LandFadeMontage.Reset();
			}
		}
	}
	const bool bLanding = TraverseMontage.IsValid() && TraverseKindShown == static_cast<uint8>(colony::TraverseKind::Land);
	const bool bOtherMove = TraverseMontage.IsValid() && !bLanding;
	if (!Body || bRagdoll || (!bLanding && !bOtherMove) || Body->GetBoneIndex(TEXT("pelvis")) == INDEX_NONE)
	{
		TraverseLandOffset = FVector::ZeroVector;
		TraverseLandCarry = FVector::ZeroVector;
		bTraverseLandCarried = false;
		return;
	}
	const FTransform Rel = Body->GetRelativeTransform();
	const auto Drawn = [this, &Rel](const TCHAR* Bone) { return Rel.TransformPosition(Body->GetBoneLocation(FName(Bone), EBoneSpaces::ComponentSpace)); };
	const FVector Pelvis = Drawn(TEXT("pelvis"));
	double Lowest = Pelvis.Z;
	for (const TCHAR* Bone : {TEXT("foot_l"), TEXT("foot_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("head"), TEXT("spine_03")})
	{
		if (Body->GetBoneIndex(FName(Bone)) != INDEX_NONE)
		{
			Lowest = FMath::Min(Lowest, Drawn(Bone).Z);
		}
	}
	// The lowest joint sits about its own thickness over the ground (an ankle over the sole, a shoulder blade's back).
	const double Margin = 9.0 * GetBodyScale();
	if (bOtherMove)
	{
		// A fall (or any other move) as drawn: remembered, for a landing that follows it.
		TraverseLandCarry = FVector(Pelvis.X, Pelvis.Y, Lowest - Margin);
		bTraverseLandCarried = false;
		TraverseLandOffset = FVector::ZeroVector;
		return;
	}
	if (!bTraverseLandCarried)
	{
		bTraverseLandCarried = true;
		if (TraverseLandCarry.SizeSquared() > FMath::Square(150.0))
		{
			TraverseLandCarry = FVector::ZeroVector;
		}
	}
	else
	{
		const UWorld* World = GetWorld();
		TraverseLandCarry *= FMath::Exp(-(World ? Rim3DSlowTime::BodySeconds(World, Thing, World->GetDeltaSeconds()) : 0.0f) / 0.12f);
	}
	const FVector Missed(TraverseLandCarry.X - Pelvis.X, TraverseLandCarry.Y - Pelvis.Y, Margin + TraverseLandCarry.Z - Lowest);
	// Always taken, however far: the sample's roll draws its hips metres off its root (7.4 m back and 8.5 m up where it is
	// started, nearly 10 m on by its end), and this is measured in the actor's own space, so a teleport can't make it
	// big. PC smoke 2026-12-08 (parkour_climb at 17 fps): with a 4 m limit, a landing whose first frame showed the clip
	// at full weight (one slow frame finishes its 0.06 s blend-in) was never placed, and the hips jumped 8.9 m up and
	// back; at a high frame rate the blend-in kept each frame's miss under the limit, so it only showed on a busy PC.
	// Only a broken pose (NaN, or a bone kilometres off) is left as it is.
	if (!Missed.ContainsNaN() && Missed.SizeSquared() < FMath::Square(5000.0))
	{
		Body->SetRelativeLocation(Body->GetRelativeLocation() + Missed);
		TraverseOffset += Missed;
		TraverseLandOffset = TraverseOffset;
	}
}

namespace
{
	/** Hips lower than this (cm, mesh space) at a clip's first frame: the clip starts lying. */
	constexpr double PawnMotionLyingHipsCm = 40.0;
}

/**
 * Plays the clip the sim is moving this body along (docs/design/body-motion.md), at the sim's own moment of it. The
 * clip's travel is in its hips, and the sim has already put that travel into the pawn's position, so the visible body
 * is set back by how far the drawn animation has carried its hips from the animation's first frame (a trimmed clip's
 * travel before its `from` too), times the montage's blend weight: the hips stay exactly on the sim's position while
 * the clip blends in, plays and blends out, whatever stopped the body on the way. True while the sim has a clip.
 */
bool ASimPawnActor::UpdateMotionClip(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	USimPawnAnimInstance* Anim = GetAnim();
	const colony::Sim* Sim = Bridge.GetSim();
	const colony::MotionClip* Clip = Sim && Anim && !bRagdoll && Now.motionClip.valid() ? Sim->combat().motion().clip(Now.motionClip) : nullptr;
	if (Clip && bGetUpPicked && Now.knockedDown && Bridge.GetDefs())
	{
		// Up from the way it really came to lie after a throw (both get-ups are as long, and stand up on the spot).
		const colony::MotionClip* Own = Sim->combat().motion().clip(Bridge.GetDefs()->idOf("MotionClips", bGetUpFromFront ? "Motion_GetUpFront" : "Motion_GetUpBack"));
		Clip = Own ? Own : Clip;
	}
	else if (!Now.knockedDown)
	{
		bGetUpPicked = false;
	}
	// A get-up right after the body lay as a ragdoll (woken, or put down): drawn with the get-up for the side it really lies
	// on (StopRagdoll's PawnLyingSide), which the sim can't know, stretched over the sim's time for its own get-up.
	float ClipTimeScale = 1.0f;
	const colony::MotionClip* SimPath = Clip;
	// The freshness test belongs to entry only. Otherwise the chosen 3 s asset lost its time scale
	// partway through a 4.2 s wake-up and jumped straight to its last pose.
	if (!Clip || bGetUpPicked || MotionClipDef != Now.motionClip.value || Now.motionTime < MotionClipTime - 0.02f)
	{
		MotionGetUpSide = Clip && !bGetUpPicked && Clip->name.rfind("Motion_GetUp", 0) == 0 && LyingSideAge >= 0.0f && LyingSideAge < 3.0f
			? LyingSide : INDEX_NONE;
	}
	if (Clip && MotionGetUpSide >= 0 && MotionGetUpSide < 4)
	{
		static const char* const PawnGetUpBySide[4] = {"Motion_GetUpBack", "Motion_GetUpFront", "Motion_GetUpLeft", "Motion_GetUpRight"};
		const colony::MotionClip* Side = Sim->combat().motion().clip(Sim->combat().motion().clipId(PawnGetUpBySide[MotionGetUpSide]));
		if (Side && Side->seconds > 0.05f && Clip->seconds > 0.05f)
		{
			if (MotionClipDef != Now.motionClip.value)
			{
				++GetUpsMatched;
			}
			ClipTimeScale = Side->seconds / Clip->seconds;
			Clip = Side;
		}
	}
	UAnimSequence* Asset = nullptr;
	if (Clip && !Clip->anim.empty())
	{
		const FString Rel = UTF8_TO_TCHAR(Clip->anim.c_str());
		// Under the generated clips folder; a full /Game/ path for one already on the mannequin (the Game Animation
		// Sample's get-up from the back, sneed 2026-11-28).
		const FString Folder = Rel.StartsWith(TEXT("/Game/")) ? FString() : FString(TEXT("/Game/Rim3D/Generated/Animations/"));
		Asset = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s%s.%s"), *Folder, *Rel, *FPaths::GetBaseFilename(Rel)), nullptr,
			LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Asset)
	{
		if (MotionClipDef != MAX_uint32)
		{
			// Over: the clip blends out, and the set-back fades with its weight below. A blow settles out slowly, still playing.
			const colony::MotionClip* Ended = Sim ? Sim->combat().motion().clip(colony::DefId{MotionClipDef}) : nullptr;
			const bool bBlowEnded = Ended && Ended->kind == "Attack";
			const bool bReactEnded = Ended && (Ended->name.rfind("Motion_Flinch", 0) == 0 || Ended->name.rfind("Motion_Stagger", 0) == 0);
			MotionClipDef = MAX_uint32;
			if (Anim && MotionMontage.IsValid())
			{
				// A window may end in the middle of a longer take. Don't play the
				// next strike under the fade if the player stopped or cancelled.
				if (bBlowEnded)
				{
					Anim->Montage_SetPlayRate(MotionMontage.Get(), 0.0f);
				}
				Anim->Montage_Stop(bBlowEnded ? PawnMotionAttackSettle : bReactEnded ? PawnMotionReactSettle : PawnMotionBlendOut, MotionMontage.Get());
			}
		}
	}
	else
	{
		// The clip's moment drawn: between the last two steps' moments, as the body's place is between their places (the
		// newest step's moment alone jumped 1/30 s at every step, and the catch-up below sped the clip up and down 30 times
		// a second: every bone jittered).
		float ShownTime = Now.motionTime;
		if (const colony::ThingView* Prev = Bridge.GetPreviousSnapshot().find(Thing);
			Prev && Prev->motionClip.value == Now.motionClip.value && Prev->motionTime <= Now.motionTime)
		{
			ShownTime = FMath::Lerp(Prev->motionTime, Now.motionTime, Bridge.GetBlendAlpha());
		}
		else if (Prev && Clip->loop && Prev->motionClip.value == Now.motionClip.value)
		{
			// Gone round since the last step: on from its end to its beginning.
			ShownTime = FMath::Lerp(Prev->motionTime - Clip->seconds, Now.motionTime, Bridge.GetBlendAlpha());
			ShownTime += ShownTime < 0.0f ? Clip->seconds : 0.0f;
		}
		// The ragdoll's side may require a different get-up from the sim's. Match their endpoints,
		// easing in while still low, so the final rise uses the chosen clip's actual remaining steps.
		GetUpPlantOffset = FVector::ZeroVector;
		if (Clip != SimPath && SimPath)
		{
			const float Phase = FMath::Clamp(ShownTime / SimPath->seconds, 0.0f, 1.0f);
			const auto Remaining = [Phase](const colony::MotionClip& Path)
			{
				float Forward, Right, Turn, EndForward, EndRight;
				Path.sample(Path.seconds * Phase, Forward, Right, Turn);
				Path.sample(Path.seconds, EndForward, EndRight, Turn);
				return FVector(EndForward - Forward, EndRight - Right, 0.0);
			};
			const float Plant = FMath::SmoothStep(0.4f, 0.7f, Phase);
			GetUpPlantOffset = (Remaining(*SimPath) - Remaining(*Clip)) * (100.0f * GetBodyScale() * Plant);
		}
		// Never past the animation's own end: the roll's clip runs to the last frame of A_StandToRoll, and the sim's moment
		// can step a little past it. A montage started there finished at once, was started again the next frame, and so
		// on; each new one dropped the old one's set-back while the old one still showed, and the hips jumped a whole
		// roll's length (smoke feel_roll, PC 2026-11-23: 3.5 m back in one frame at the roll's end).
		const float FileEnd = FMath::Max(0.0f, Asset->GetPlayLength() - 0.02f);
		const float AssetEnd = Clip->kind == "Attack" ? FMath::Min(FileEnd, Clip->from + Clip->seconds) : FileEnd;
		const float Want = FMath::Min(Clip->from + ShownTime * ClipTimeScale, AssetEnd);
		const float Rate = FMath::Max(0.0f, Now.motionRate * ClipTimeScale);
		MotionClipFrom = Clip->from;
		MotionClipHit = Clip->hitSeconds;
		// Still the same clip, run to its last frame and holding there (a montage stops "playing" at its end while it is
		// still drawn): leave it be until the sim's clip is over, then it blends out below.
		// Not playing but still active is the same thing whatever its position reads (PC recording 2026-12-10: every lunge's
		// montage stopped playing at its end a few frames before the sim's clip was over and was taken up again every frame
		// from then, each new copy blending in from nothing while the one it replaced was dropped from the set-back: the body
		// leapt a whole lunge ahead and slid back to its place, sneed's "reset").
		const bool bHeldAtEnd = !Clip->loop && MotionClipDef == Now.motionClip.value && MotionMontage.IsValid() && Now.motionUpper == bMotionUpper &&
			Anim->Montage_IsActive(MotionMontage.Get()) && Now.motionTime >= MotionClipTime - 0.02f &&
			(Anim->Montage_GetPosition(MotionMontage.Get()) >= FileEnd - 0.05f || !Anim->Montage_IsPlaying(MotionMontage.Get()));
		if (!bHeldAtEnd && (MotionClipDef != Now.motionClip.value || (!Clip->loop && Now.motionTime < MotionClipTime - 0.02f) || Now.motionUpper != bMotionUpper || !MotionMontage.IsValid() ||
			!Anim->Montage_IsPlaying(MotionMontage.Get())))
		{
			// A stagger, a flinch or the player's own swing plays on the upper body, over legs that walk the way the body
			// really goes (sneed 2026-11-18); a roll, a sidestep, a knockdown or an AI's lunging swing plays whole.
			// A clip that follows another (the next swing, a stagger on a stagger) cross-fades from it a little longer, and
			// the one going out keeps its share of the set-back below while it fades, so the body does not jump.
			// Whatever of the old clip still shows (playing, or stopped and fading) keeps its set-back while it fades.
			// (Still showing counts, blending out included: PC recording 2026-11-29, the running heavy's lunge ran to its
			// last frame, began fading, was not counted, and its 1.8 m of set-back was dropped while it still showed.)
			const bool bFollows = MotionMontage.IsValid() && (Anim->Montage_IsActive(MotionMontage.Get()) || PawnMontageShown(Anim, MotionMontage) != nullptr);
			if (bFollows && !bMotionUpper && MotionAsset.IsValid() && MotionPelvisBone != INDEX_NONE)
			{
				MotionOutMontage = MotionMontage;
				MotionOutAsset = MotionAsset;
				MotionOutPelvisBone = MotionPelvisBone;
				MotionOutPelvisStart = MotionPelvisStart;
			}
			// The player's standing swing handed to the upper body when it sets off walking (MeleeRules stepInFreesFeet):
			// the whole-body montage fades out over the same time the upper one fades in, from the same moment, so the arms
			// go on unbroken and only the legs change (the slots may not share a group, so it is stopped by hand).
			const bool bSwitchSlots = bFollows && Now.motionUpper != bMotionUpper;
			if (bSwitchSlots)
			{
				Anim->Montage_Stop(PawnMotionFollowBlendIn, MotionMontage.Get());
			}
			const bool bSameLayer = Now.motionUpper == bMotionUpper;
			bMotionUpper = Now.motionUpper;
			bMotionReaction = Clip->name.rfind("Motion_Stagger", 0) == 0 || Clip->name.rfind("Motion_Flinch", 0) == 0;
			bMotionOnFeet = bMotionReaction || (Clip->kind == "Attack" && !Clip->loop) || Clip->name.rfind("Motion_Dodge", 0) == 0 || Clip->name.rfind("Motion_Sidestep", 0) == 0;
			// One attack flowing into the next (sneed 2026-12-02: "a full motion of attack, then it seamlessly moves into the next
			// strike"): a blow cut from the same animation right where the last one ended carries straight on (its first frame
			// is the last one's pose); one from another animation flows over the longer PawnMotionFlowBlendIn, the time the sim
			// adds to its wind-up (SoulsRules stringBlendSteps).
			float FollowBlend = PawnMotionFollowBlendIn;
			if (bFollows && Clip->kind == "Attack" && MotionClipDef != MAX_uint32)
			{
				if (const colony::MotionClip* LastClip = Sim->combat().motion().clip(colony::DefId{MotionClipDef}); LastClip && LastClip->kind == "Attack")
				{
					const bool bCarriesOn = LastClip->anim == Clip->anim && FMath::Abs(LastClip->from + LastClip->seconds - Clip->from) < 0.05f;
					if (LastClip->def != Clip->def || bSameLayer)
					{
						FollowBlend = bCarriesOn ? PawnMotionCarryOnBlendIn : PawnMotionFlowBlendIn;
					}
				}
			}
			// The same clip going on whose montage is gone (it ran to the animation's last frame before the sim's clip was
			// over, and was let go): taken up again at once, at full weight. Blended in from nothing, its set-back came back
			// with its weight while the pose already showed the whole lunge: the body leapt 1.9 m ahead and slid back to its
			// place (PC recording 2026-12-10, the mace's lunge; sneed: "it resets").
			const bool bSameClipGoesOn = MotionClipDef == Now.motionClip.value && bSameLayer && Now.motionTime >= MotionClipTime - 0.02f;
			const float BlendIn = bSameClipGoesOn ? 0.0f : bFollows ? FollowBlend : PawnMotionBlendIn;
			// It holds on its last frame while the sim's clip goes on (the sim's may run a few steps past the animation's
			// end), and blends out only when the sim's is over (Montage_Stop above): never on its own at the end. Made first and
			// played after: the playing copy takes the auto blend-out when it starts, so turned off afterwards it still blended
			// out BlendOut before the end (PC recording 2026-12-10: the hand-keyed lunges let go 0.25 s before their end,
			// were taken up again every frame, and the body leapt a whole lunge ahead and slid back).
			UAnimMontage* Made = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Asset, bMotionUpper ? USimPawnAnimInstance::UpperBodySlot : FAnimSlotGroup::DefaultSlotName,
				BlendIn, PawnMotionBlendOut, Rate, 1, -1.0f, Want);
			if (Made)
			{
				Made->bEnableAutoBlendOut = false;
				Anim->Montage_Play(Made, Rate, EMontagePlayReturnType::MontageLength, Want);
			}
			MotionMontage = Made;
			if (UAnimMontage* Held = MotionMontage.Get())
			{
				// Taken up at the animation's last frame (the sim's clip runs a little past it): held there at rate 0. Played on,
				// it ran off the end in the same frame and was let go, and the clip's end had nothing left to settle out of: the
				// body snapped to its stance (PC recording 2026-12-10, the mace's lunge: the hips 12 cm up in one frame).
				if (Clip->loop || Want >= AssetEnd - 1.0e-3f || (Clip->kind == "Attack" && Now.motionRate == 0.0f))
				{
					Anim->Montage_SetPlayRate(Held, 0.0f);
				}
			}
			if (bMotionUpper && bMotionReaction)
			{
				MotionReactMontage = MotionMontage;
			}
			MotionClipDef = Now.motionClip.value;
			MotionClipShownFor = 0.0f;
			MotionClipDrift = 0.0f;
			ActionEndSeconds = 0.0;
			++MotionClipsPlayed;
			MotionAsset = Asset;
			const USkeleton* Skeleton = Asset->GetSkeleton();
			MotionPelvisBone = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(TEXT("pelvis"))) : INDEX_NONE;
			MotionPelvisStart = MotionPelvisBone != INDEX_NONE ? PawnMotionBoneAt(*Asset, MotionPelvisBone, 0.0) : FVector::ZeroVector;
			if (bJumpAttackPending && !bMotionUpper)
			{
				JumpFitsClip(*Asset, Want, Rate);
			}
			// A clip that starts lying (a get-up: the hips 11 cm up, 35 cm behind its root in the Game Animation Sample's
			// up-from-the-back) is set back by all of its hips' offset, not only their travel, so the hips stay on the sim's
			// place from the first frame: exactly where the fall left them (it ended with the hips over the place), and the
			// body ends standing on the place instead of sliding 35 cm as the clip blends out (sneed 2026-11-28: never pop).
			if (MotionPelvisStart.Z < PawnMotionLyingHipsCm)
			{
				MotionPelvisStart.X = 0.0;
				MotionPelvisStart.Y = 0.0;
			}
		}
		else if (Clip->loop)
		{
			// Round and round (Whirlwind, docs/design/martial-arts.md): only ever put at the sim's moment, never played on,
			// so that it can't run off its end between two steps. Its last frame is its first.
			Anim->Montage_SetPosition(MotionMontage.Get(), Want);
			Anim->Montage_SetPlayRate(MotionMontage.Get(), 0.0f);
		}
		else if (Rate <= 0.0f)
		{
			// The sim alone holds the blade during an impale or a charged wind-up.
			Anim->Montage_SetPlayRate(MotionMontage.Get(), 0.0f);
		}
		else if (!bHeldAtEnd)
		{
			// Kept in step with the sim: its rate, and its moment if the picture drifted (a pause, a hitch, a hit-stop). A
			// picture a little behind (a hit-stop froze it while the sim went on) plays faster until it is back, within about
			// 0.1 s, so the blow still lands on its step; the sim's moment is whole steps, so a picture up to a step ahead is right.
			// The montage moves on by this frame's time after this (the meshes tick after the pawns): where it will be drawn.
			const UWorld* ClipWorld = GetWorld();
			const float Ahead = ClipWorld && !bStruckStill ? Rim3DSlowTime::BodySeconds(ClipWorld, Thing, ClipWorld->GetDeltaSeconds()) * Anim->Montage_GetPlayRate(MotionMontage.Get()) : 0.0f;
			const float ShownAt = Anim->Montage_GetPosition(MotionMontage.Get());
			if (Clip->kind == "Attack" && Now.motionRate == 0.0f)
			{
				// A held impale stays on the contact pose until the sim releases it.
				Anim->Montage_SetPlayRate(MotionMontage.Get(), 0.0f);
			}
			else if (Want >= AssetEnd - 1.0e-3f || ShownAt + Ahead >= AssetEnd || ShownAt + Ahead * 2.0f >= FileEnd)
			{
				// At (or about to play into) the animation's end while the sim's clip goes on: held on that frame (rate 0),
				// never played to the end, where the montage is let go while the sim's clip still holds the body.
				if (Want >= AssetEnd - 1.0e-3f && FMath::Abs(ShownAt - AssetEnd) > 0.01f)
				{
					Anim->Montage_SetPosition(MotionMontage.Get(), AssetEnd);
				}
				Anim->Montage_SetPlayRate(MotionMontage.Get(), 0.0f);
			}
			else
			{
			const float Drift = Want - (ShownAt + Ahead);
			// Behind from a hit-stop (up to 0.12 s, sped up to 1.75x by a light attack's pace): caught up by playing faster,
			// never by a jump to the sim's moment (PC recording 2026-11-29: the sword hand leapt 0.4-1.2 m in a frame right
			// after a hit landed).
			const bool bAfterStop = HitStopLeft > 0.0f || SinceHitStop < 0.6f;
			const float SnapDrift = bAfterStop ? 0.3f : 0.08f;
			// Before a blow the picture is back in step by the blow itself: a light attack's is only 0.3 s into its clip, and at
			// the gentle pace a third of what it lagged at the clip's start was still there when the sim's blow fell (smoke
			// melee, PC 2026-12-28: a blow drawn 2.8 steps late with no slow frame near it). Never over less than two frames.
			const float ToBlow = MotionClipHit > 0.0f ? (MotionClipHit - ShownTime) / Rate : 0.0f;
			const float PullSeconds = ToBlow > 0.0f ? FMath::Clamp(ToBlow, FMath::Max(0.06f, ClipWorld ? Rim3DSlowTime::BodySeconds(ClipWorld, Thing, ClipWorld->GetDeltaSeconds()) * 2.0f : 0.0f), 0.25f) : 0.25f;
			const float CatchUp = bAfterStop || ToBlow > 0.0f ? 0.6f : 0.3f;
			MotionClipDrift = Drift;
			if (FMath::Abs(Drift) > SnapDrift)
			{
				Anim->Montage_SetPosition(MotionMontage.Get(), Want);
				Anim->Montage_SetPlayRate(MotionMontage.Get(), Rate);
			}
			else
			{
				// Gently back in step, either way (the moment drawn is smooth now, so this stays small).
				Anim->Montage_SetPlayRate(MotionMontage.Get(), FMath::Max(0.05f, Rate + FMath::Clamp(Drift / PullSeconds, -CatchUp * Rate, CatchUp * Rate)));
			}
			}
		}
		MotionClipTime = Now.motionTime;
		MotionClipShownFor += GetWorld() ? Rim3DSlowTime::BodySeconds(GetWorld(), Thing, GetWorld()->GetDeltaSeconds()) : 0.0f;
	}

	// The set-back (MotionSetBack): estimated here for this frame's placement, then made exact once the body's pose for
	// this frame has been worked out (RefreshMotionSetBack, from the anim instance after it evaluates).
	const UWorld* World = GetWorld();
	MotionOffset = MotionSetBack(World ? static_cast<double>(Rim3DSlowTime::BodySeconds(World, Thing, World->GetDeltaSeconds())) : 0.0);
	const FAnimMontageInstance* Shown = PawnMontageShown(Anim, MotionMontage);
	LegsClipWeight = Shown && !bMotionUpper ? Shown->GetWeight() : 0.0f;
	if (!(Shown && MotionAsset.IsValid() && MotionPelvisBone != INDEX_NONE && !bMotionUpper) && !Asset)
	{
		MotionMontage.Reset();
		MotionAsset.Reset();
	}
	// The arms under a hit react or a stagger stay as they were (sneed 2026-11-27: the right arm went up and down);
	// any other upper-body clip (the player's own swing) takes them.
	{
		// Kept until the react has faded out of the slot (PC duel 2026-12-04: the stagger's montage was let go the frame
		// its clip ended while it still showed, and the arms jumped 45 cm to its pose and back), and handed over to a swing
		// that cuts in over as long as the swing takes to blend in, never in one frame (the hand jumped 54 cm when the
		// player's blow cut a flinch short).
		const bool bReactShown = PawnMontageShown(Anim, HitMontage) != nullptr || PawnMontageShown(Anim, MotionReactMontage) != nullptr;
		const bool bOtherUpper = Shown && bMotionUpper && !bMotionReaction;
		const float KeptWant = (bReactShown || (Shown && bMotionUpper && bMotionReaction)) && !bOtherUpper ? 1.0f : 0.0f;
		if (KeptWant >= UpperArmsKept || !bOtherUpper)
		{
			UpperArmsKept = KeptWant;
		}
		else
		{
			UpperArmsKept = FMath::FInterpConstantTo(UpperArmsKept, KeptWant, World ? Rim3DSlowTime::BodySeconds(World, Thing, World->GetDeltaSeconds()) : 0.0f, 1.0f / PawnMotionFollowBlendIn);
		}
		if (!bReactShown)
		{
			MotionReactMontage.Reset();
		}
	}
	const FAnimMontageInstance* Out = MotionOutMontage != MotionMontage ? PawnMontageShown(Anim, MotionOutMontage) : nullptr;
	if (Out && MotionOutAsset.IsValid() && MotionOutPelvisBone != INDEX_NONE)
	{
		LegsClipWeight = FMath::Max(LegsClipWeight, Out->GetWeight());
	}
	else
	{
		MotionOutMontage.Reset();
		MotionOutAsset.Reset();
	}
	return Asset != nullptr;
}

void ASimPawnActor::BeginMeleeSwing(EMeleeStyle Style, float StepsToHit)
{
	Swing.Begin(Style, StepsToHit, StanceHeight);
	SwingMismatch = 0.0f;
}

bool ASimPawnActor::GetMotionClipToHit(float& OutSeconds, float& OutRate) const
{
	const USimPawnAnimInstance* Anim = GetAnim();
	if (!IsInMotionClip() || MotionClipHit <= 0.0f || !Anim || !MotionMontage.IsValid() || !Anim->Montage_IsPlaying(MotionMontage.Get()))
	{
		return false;
	}
	OutSeconds = MotionClipHit - (Anim->Montage_GetPosition(MotionMontage.Get()) - MotionClipFrom);
	OutRate = FMath::Max(0.05f, Anim->Montage_GetPlayRate(MotionMontage.Get()));
	return true;
}

FString ASimPawnActor::DescribeMotionClipTiming() const
{
	return FString::Printf(TEXT("%s, drawn for %.2f s, %.3f s off the sim's moment in the last frame, %.2f s since a hit-stop (%.2f s of one left)"),
		MotionAsset.IsValid() ? *MotionAsset->GetName() : TEXT("no clip"), MotionClipShownFor, MotionClipDrift, SinceHitStop, HitStopLeft);
}

void ASimPawnActor::MeleeHitMoment()
{
	Swing.HitMoment();
}

void ASimPawnActor::PlayDodge(const FVector& TowardWorld)
{
	const FVector Delta = TowardWorld - GetActorLocation();
	DodgeSide = FVector::DotProduct(Delta, GetActorRightVector()) >= 0.0 ? 1.0f : -1.0f;
	DodgeAge = 0.0f;
	++DodgesPlayed;
}

void ASimPawnActor::HitStop(float Seconds, bool bStruck)
{
	// Struck just before its own blow lands: held only as long as it can make up by then (at most 0.6 faster, UpdateMotionClip),
	// or that blow is drawn after the sim's (PC 2026-12-28: every blow over 2 steps late came 0 to 0.04 s after such a stop).
	if (float ToHit = 0.0f, Rate = 1.0f; bStruck && GetMotionClipToHit(ToHit, Rate) && ToHit > 0.0f)
	{
		Seconds = FMath::Min(Seconds, 0.35f * ToHit / Rate);
	}
	HitStopLeft = FMath::Max(HitStopLeft, Seconds);
	++HitStops;
}

FMeleePose ASimPawnActor::ComputeMeleePose() const
{
	FMeleePose Pose = MeleePose::Rest(StanceHeight);
	if (Swing.IsActive())
	{
		Pose = Swing.Current;
	}
	else if (BlockBlend > 0.0f)
	{
		Pose = FMeleePose::Lerp(Pose, MeleePose::Block(StanceHeight), MeleePose::EaseInOut(BlockBlend));
	}
	if (DodgeAge < kDodgeSeconds)
	{
		// Up and over in a third of a second: the body drops and tips into the step.
		const float Envelope = FMath::Sin(PI * DodgeAge / kDodgeSeconds);
		Pose.Tilt += DodgeSide * 16.0f * Envelope;
		Pose.Dip += 9.0f * Envelope;
		Pose.Lean += 6.0f * Envelope;
		Pose.WeaponLocation.Y += DodgeSide * 10.0 * Envelope;
	}
	return Pose;
}

void ASimPawnActor::GetMeleeWeaponPose(FVector& OutLocation, FRotator& OutRotation) const
{
	const FMeleePose Pose = ComputeMeleePose();
	// The weapon goes with the body: twisted about the feet, carried forward and down with it.
	const FQuat Twist(FVector::ZAxisVector, FMath::DegreesToRadians(Pose.Twist));
	OutLocation = Twist.RotateVector(Pose.WeaponLocation) + FVector(Pose.Lunge, 0.0, -Pose.Dip);
	OutRotation = (Twist * Pose.WeaponRotation.Quaternion()).Rotator();
}

// ---------------------------------------------------------------------------
// The hit layer (docs/design/body-health.md part E).

namespace
{
	/** The crawl clip: the one in the Mixamo crawling folder that crawls forward (not backward, not a way in or out of
	 *  the crawl), an injured or slow one before the others. Null if the folder has none. */
	UAnimSequence* PawnFindCrawlClip()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(PawnCrawlFolder), Assets, true);
		const FAssetData* Best = nullptr;
		int32 BestScore = -1;
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetClassPath != UAnimSequence::StaticClass()->GetClassPathName())
			{
				continue;
			}
			const FString Name = Asset.AssetName.ToString();
			if (!Name.Contains(TEXT("Crawl"), ESearchCase::CaseSensitive) || Name.Contains(TEXT("Back"), ESearchCase::CaseSensitive) || Name.Contains(TEXT("To"), ESearchCase::CaseSensitive) || Name.Contains(TEXT("Stand"), ESearchCase::CaseSensitive) || Name.Contains(TEXT("Idle"), ESearchCase::CaseSensitive))
			{
				continue;
			}
			// Low on the belly before hands and knees; ties go to the name first in the alphabet, so every run picks the same.
			const int32 Score = (Name.Contains(TEXT("Injured"), ESearchCase::CaseSensitive) ? 4 : 0) + (Name.Contains(TEXT("Prone"), ESearchCase::CaseSensitive) || Name.Contains(TEXT("Low"), ESearchCase::CaseSensitive) ? 2 : 0) + (Name.Contains(TEXT("Run"), ESearchCase::CaseSensitive) || Name.Contains(TEXT("Fast"), ESearchCase::CaseSensitive) ? 0 : 1);
			if (Score > BestScore || (Score == BestScore && Best && Name < Best->AssetName.ToString()))
			{
				Best = &Asset;
				BestScore = Score;
			}
		}
		return Best ? Cast<UAnimSequence>(Best->GetAsset()) : nullptr;
	}
}

ESimPawnZone ASimPawnActor::ZoneOfSimZone(const USimSubsystem& Bridge, int32 SimZone) const
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || SimZone < 0)
	{
		return ESimPawnZone::Torso;
	}
	// The sim's zones come in the body's order, the left arm and leg before the right.
	const std::vector<std::string> Names = Sim->health().zoneNames(Thing);
	if (static_cast<size_t>(SimZone) >= Names.size())
	{
		return ESimPawnZone::Torso;
	}
	const std::string& Name = Names[static_cast<size_t>(SimZone)];
	bool bSecond = false;
	for (int32 i = 0; i < SimZone; ++i)
	{
		bSecond |= Names[static_cast<size_t>(i)] == Name;
	}
	if (Name == "Head")
	{
		return ESimPawnZone::Head;
	}
	if (Name == "Arm")
	{
		return bSecond ? ESimPawnZone::ArmRight : ESimPawnZone::ArmLeft;
	}
	if (Name == "Leg")
	{
		return bSecond ? ESimPawnZone::LegRight : ESimPawnZone::LegLeft;
	}
	return ESimPawnZone::Torso;
}

bool ASimPawnActor::IsHeadPart(const USimSubsystem& Bridge, int32 Part) const
{
	const colony::Sim* Sim = Bridge.GetSim();
	const int32 SimZone = Sim && Part >= 0 ? Sim->health().partZone(Thing, Part) : -1;
	return SimZone >= 0 && ZoneOfSimZone(Bridge, SimZone) == ESimPawnZone::Head;
}

void ASimPawnActor::KickZone(const USimSubsystem& Bridge, int32 Part, const FVector& AtWorld, const FVector& DirectionWorld, float Strength)
{
	USimPawnAnimInstance* Anim = GetAnim();
	if (!Anim || bRagdoll)
	{
		return;
	}
	const colony::Sim* Sim = Bridge.GetSim();
	const int32 SimZone = Sim && Part >= 0 ? Sim->health().partZone(Thing, Part) : -1;
	ESimPawnZone Zone = ESimPawnZone::Torso;
	if (SimZone >= 0)
	{
		Zone = ZoneOfSimZone(Bridge, SimZone);
	}
	else
	{
		// By where it landed: how far up the body (as it stands, crouches or lies), and how far to a side.
		const float Height = GetBodyScale() * 180.0f * StanceHeight;
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(AtWorld);
		const float Up = Height > 1.0f ? static_cast<float>(Local.Z) / Height : 0.6f;
		const bool bRightSide = Local.Y > 0.0;
		if (Up > 0.86f)
		{
			Zone = ESimPawnZone::Head;
		}
		else if (Up < 0.5f)
		{
			Zone = bRightSide ? ESimPawnZone::LegRight : ESimPawnZone::LegLeft;
		}
		else if (FMath::Abs(Local.Y) > 18.0 * GetBodyScale())
		{
			Zone = bRightSide ? ESimPawnZone::ArmRight : ESimPawnZone::ArmLeft;
		}
	}
	FSimPawnKick Hit;
	Hit.Zone = Zone;
	// Into the mesh's own space, as the body is turned now (leaning, swinging).
	Hit.Direction = Body->GetComponentTransform().InverseTransformVectorNoScale(DirectionWorld.GetSafeNormal());
	Hit.Strength = FMath::Clamp(Strength, 0.0f, 1.0f);
	if (Zone == ESimPawnZone::Head)
	{
		Hit.Strength = FMath::Max(Hit.Strength, 0.6f);  // any hit to the head snaps it back where you can see it
	}
	if (Anim->Inputs.Kicks.Num() < 4)
	{
		Anim->Inputs.Kicks.Add(Hit);
	}
	LastKickZone = Zone;
	++ZoneKicks;
}

void ASimPawnActor::UpdateHurt(const USimSubsystem& Bridge, const colony::ThingView& Now, float DeltaTime)
{
	bPatchPosed = Now.patchZone >= 0 && !Now.downed && !Now.dead;
	if (bPatchPosed)
	{
		PatchZone = ZoneOfSimZone(Bridge, Now.patchZone);
	}
	HurtAge += DeltaTime;
	if (HurtAge < PawnHurtInterval)
	{
		return;
	}
	HurtAge = 0.0f;
	// A broken artificial leg (docs/design/artificial-limbs.md) drags whatever the pain: it has none.
	LimpLeft = (BrokenLegs & 1u) != 0 ? 1.0f : 0.0f;
	LimpRight = (BrokenLegs & 2u) != 0 ? 1.0f : 0.0f;
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || Now.pain <= 0.0f || Now.downed || Now.dead)
	{
		return;
	}
	const std::vector<std::string> Names = Sim->health().zoneNames(Thing);
	bool bSecond = false;
	for (size_t i = 0; i < Names.size(); ++i)
	{
		if (Names[i] != "Leg")
		{
			continue;
		}
		const float Health = Sim->health().zoneHealth(Thing, static_cast<int>(i));
		float& Limp = bSecond ? LimpRight : LimpLeft;
		Limp = FMath::Max(Limp, FMath::Clamp((PawnLimpFrom - Health) / (PawnLimpFrom - PawnLimpFull), 0.0f, 1.0f));
		bSecond = true;
	}
}

/**
 * A pawn downed by its torso and awake crawls (part D): it lies in the crawl clip instead of going limp, the clip
 * running as fast as the sim moves it and holding still when it does not. The clip's travel is in its hips, as with the
 * clips of body-motion.md, so the body is set back by it and stays on the sim's position.
 */
void ASimPawnActor::UpdateCrawl(const colony::ThingView& Now, float GameDelta)
{
	USimPawnAnimInstance* Anim = GetAnim();
	const bool bWanted = Anim && !bRagdoll && Now.crawling && Now.downed && !Now.dead && !Now.motionClip.valid();
	if (bWanted && !bCrawlClipTried)
	{
		bCrawlClipTried = true;
		CrawlClip = PawnFindCrawlClip();
		if (CrawlClip)
		{
			const USkeleton* Skeleton = CrawlClip->GetSkeleton();
			CrawlPelvisBone = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(TEXT("pelvis"))) : INDEX_NONE;
			CrawlClipSpeed = PawnCrawlDefaultSpeed;
			if (CrawlPelvisBone != INDEX_NONE && CrawlClip->GetPlayLength() > 0.1f)
			{
				CrawlPelvisStart = PawnMotionBoneAt(*CrawlClip, CrawlPelvisBone, 0.0);
				const double Travel = (PawnMotionBoneAt(*CrawlClip, CrawlPelvisBone, CrawlClip->GetPlayLength()) - CrawlPelvisStart).Size2D();
				if (Travel > 10.0)
				{
					CrawlClipSpeed = static_cast<float>(Travel) / CrawlClip->GetPlayLength();
				}
			}
		}
	}
	if (!bWanted || !CrawlClip)
	{
		if (bCrawling)
		{
			bCrawling = false;
			if (Anim && CrawlMontage.IsValid())
			{
				Anim->Montage_Stop(PawnCrawlBlend, CrawlMontage.Get());
			}
		}
	}
	else
	{
		const float Height = GetBodyScale();
		// Turning, the hands and knees walk the body round (sneed 2026-11-30: it spun sliding on the spot): the drawn
		// facing's turn counts as the hands' path round the hips, PawnCrawlTurnReach out.
		if (!bCrawling)
		{
			CrawlLastYaw = DrawnYaw;
			CrawlTurnSpeed = 0.0f;
		}
		const float TurnDegrees = FMath::Abs(FMath::FindDeltaAngleDegrees(CrawlLastYaw, DrawnYaw));
		CrawlLastYaw = DrawnYaw;
		const float TurnCmPerSecond = GameDelta > 1e-4f && TurnDegrees < 45.0f ? FMath::DegreesToRadians(TurnDegrees) / GameDelta * PawnCrawlTurnReach * Height : 0.0f;
		CrawlTurnSpeed = FMath::FInterpTo(CrawlTurnSpeed, TurnCmPerSecond, GameDelta, 6.0f);
		const float LimbSpeed = GroundSpeed + CrawlTurnSpeed;
		// The arms and legs keep up with the ground (no sliding): the clip plays as fast as the body moves, up to 3 times.
		const float Rate = LimbSpeed > PawnCrawlStill ? FMath::Clamp(LimbSpeed / (CrawlClipSpeed * Height), 0.4f, 3.0f) : 0.02f;  // all but still: lying where it is
		if (!bCrawling || !CrawlMontage.IsValid() || !Anim->Montage_IsPlaying(CrawlMontage.Get()))
		{
			CrawlMontage = Anim->PlaySlotAnimationAsDynamicMontage(CrawlClip, FAnimSlotGroup::DefaultSlotName, PawnCrawlBlend, PawnCrawlBlend, 1.0f, 2000);
			bCrawling = true;
			ActionEndSeconds = 0.0;
			++CrawlsPlayed;
		}
		if (CrawlMontage.IsValid())
		{
			Anim->Montage_SetPlayRate(CrawlMontage.Get(), Rate);
		}
	}

	// The set-back, as UpdateMotionClip's: the hips' travel since the clip's first frame at the moment that is drawn,
	// as much as the montage shows.
	const FAnimMontageInstance* Shown = nullptr;
	if (Anim && CrawlMontage.IsValid())
	{
		for (const FAnimMontageInstance* Instance : Anim->MontageInstances)
		{
			if (Instance && Instance->Montage == CrawlMontage.Get() && Instance->IsValid() && (!Shown || Instance->GetWeight() > Shown->GetWeight()))
			{
				Shown = Instance;
			}
		}
	}
	if (Shown && CrawlClip && CrawlPelvisBone != INDEX_NONE && CrawlClip->GetPlayLength() > 0.1f)
	{
		const double At = FMath::Fmod(static_cast<double>(Shown->GetPosition()), static_cast<double>(CrawlClip->GetPlayLength()));
		const FVector Travel = PawnMotionBoneAt(*CrawlClip, CrawlPelvisBone, At) - CrawlPelvisStart;
		CrawlOffset = FVector(-Travel.Y, Travel.X, 0.0) * Shown->GetWeight() * GetBodyScale();
	}
	else
	{
		CrawlOffset = FVector::ZeroVector;
		if (!bCrawling)
		{
			CrawlMontage.Reset();
		}
	}
}

namespace
{
	/** The Game Animation Sample's climb from standing onto a 2.5 m ledge: jump, catch the edge, pull up and over. */
	const TCHAR* const PawnWallClimbClipPath =
		TEXT("/Game/Characters/UEFN_Mannequin/Animations/Traversal/Climb/M_Neutral_Traversal_Climb_Start_2_5_stand_F_Lfoot.M_Neutral_Traversal_Climb_Start_2_5_stand_F_Lfoot");
	/** Share of the clip up to the moment the hands have the edge: the sim's time on the face plays up to here, its
	 *  mantle (colony::kWallMantleFrom on) the rest. To be tuned by eye on the PC. */
	constexpr float PawnWallClimbGrab = 0.45f;
	/** Share of the clip where the body stands on the top (PC measures, #389 rounds 2 and 3): the rest is settling, not played. */
	constexpr float PawnWallClimbEnd = 0.68f;
	/** The wall's height, cm: a level (the sim's colony::Map::kLevelHeightM). */
	constexpr float PawnWallClimbHeightCm = 300.0f;
	constexpr float PawnWallClimbBlend = 0.2f;
}

void ASimPawnActor::UpdateFinisherKneel(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	// Down on the knees through the wind-up and the blow, up again for the last eighth (sneed 2026-11-20: "this requires
	// my pawn to kneel down to do it"). The crouch is the one the pawns pick things up with.
	USimPawnAnimInstance* Anim = GetAnim();
	const colony::Sim* Sim = Bridge.GetSim();
	bool bKneel = false;
	if (Anim && Sim && !bRagdoll && !Now.downed && Now.meleeFinisher != 0 && Now.meleeFinisherT < 0.86f)
	{
		const std::vector<colony::MeleeFinisher>& Finishers = Sim->melee().rules().finishers;
		const size_t Index = static_cast<size_t>(Now.meleeFinisher) - 1;
		// A finisher with a whole-body clip kneels in the clip itself (sneed 2026-11-22): no crouch laid over it.
		bKneel = Index < Finishers.size() && Finishers[Index].kneel && !Sim->melee().finisherPlaysClip(Now.meleeFinisher);
	}
	// Free hand mode reaching for the ground (sneed 2026-12-03: pick a gib or a limb up off the floor).
	bKneel = bKneel || (bFreeHandKneel && Anim && !bRagdoll && !Now.downed && !Now.dead);
	const USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	UAnimSequence* Crouch = Pawns ? Pawns->GetActionAnimation(colony::PawnAction::PickUp) : nullptr;
	if (bKneel && Crouch && (!KneelMontage.IsValid() || !Anim->Montage_IsPlaying(KneelMontage.Get())))
	{
		KneelMontage = Anim->PlaySlotAnimationAsDynamicMontage(Crouch, FAnimSlotGroup::DefaultSlotName, 0.3f, 0.35f, 1.0f, 1000);
		ActionEndSeconds = 0.0;
		++FinisherKneels;
	}
	else if (!bKneel && Anim && KneelMontage.IsValid())
	{
		Anim->Montage_Stop(0.35f, KneelMontage.Get());
		KneelMontage.Reset();
	}
}

void ASimPawnActor::UpdateWallClimb(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	USimPawnAnimInstance* Anim = GetAnim();
	const bool bOn = Now.wallClimb && Now.climb > 0.0f && Anim && !bRagdoll;
	if (bOn && !bWallClimbClipTried)
	{
		bWallClimbClipTried = true;
		WallClimbClip = LoadObject<UAnimSequence>(nullptr, PawnWallClimbClipPath);
		if (!WallClimbClip)
		{
			UE_LOG(LogTemp, Warning, TEXT("Wall climb: no clip at %s"), PawnWallClimbClipPath);
		}
	}
	if (!bOn || !WallClimbClip || WallClimbClip->GetPlayLength() <= 0.1f)
	{
		if (Anim && WallClimbMontage.IsValid())
		{
			Anim->Montage_Stop(PawnWallClimbBlend, WallClimbMontage.Get());
		}
		WallClimbMontage.Reset();
		WallClimbOffset = FVector::ZeroVector;
		return;
	}
	if (!WallClimbMontage.IsValid() || !Anim->Montage_IsPlaying(WallClimbMontage.Get()))
	{
		WallClimbMontage = Anim->PlaySlotAnimationAsDynamicMontage(WallClimbClip, FAnimSlotGroup::DefaultSlotName, PawnWallClimbBlend,
			PawnWallClimbBlend, 1.0f, 1);
		ActionEndSeconds = 0.0;
		++WallClimbsPlayed;
	}
	if (!WallClimbMontage.IsValid())
	{
		return;
	}
	// The clip's time follows the climb: going up, the face to the catch, then the pull over the top; going down, the
	// same backwards, evenly.
	const float U = Now.wallClimbUp ? Now.climb : 1.0f - Now.climb;
	const float Length = WallClimbClip->GetPlayLength();
	float Share = 0.0f;
	if (U < colony::kWallMantleFrom)
	{
		const float K = U / colony::kWallMantleFrom;
		Share = PawnWallClimbGrab * K;  // even: eased, the catch came early and the end of the face froze (#389 round 3)
	}
	else
	{
		const float K = (U - colony::kWallMantleFrom) / (1.0f - colony::kWallMantleFrom);
		Share = PawnWallClimbGrab + (PawnWallClimbEnd - PawnWallClimbGrab) * K;
	}
	const float At = FMath::Clamp(Share, 0.0f, 1.0f) * Length;
	Anim->Montage_SetPlayRate(WallClimbMontage.Get(), 0.0f);
	Anim->Montage_SetPosition(WallClimbMontage.Get(), At);
	// The pose is drawn about its root, and the clip's hands hold the edge only while the root rises the way the clip's
	// does. So the body is drawn at the clip's own height up the wall (its rise to the end share stretched to the wall),
	// not the sim's straight line: only the height, the sim keeps where it is across the ground.
	const float TotalRise = static_cast<float>(WallClimbClip->ExtractRootMotionFromRange(0.0, PawnWallClimbEnd * Length, FAnimExtractContext()).GetTranslation().Z);
	const float ClipRise = static_cast<float>(WallClimbClip->ExtractRootMotionFromRange(0.0, At, FAnimExtractContext()).GetTranslation().Z);
	const int32 LowLevel = Now.wallClimbUp ? Now.level : Now.level - 1;
	const double FootZ = Bridge.SimToWorld(Now.x, Now.y, 0).Z + LowLevel * PawnWallClimbHeightCm;
	const double SimRise = GetActorLocation().Z - FootZ;
	const double Wanted = TotalRise > 10.0f ? FMath::Clamp(ClipRise / TotalRise, 0.0f, 1.0f) * PawnWallClimbHeightCm : SimRise;
	WallClimbOffset = FVector(0.0, 0.0, Wanted - SimRise);
}

namespace
{
	/** The Game Animation Sample's traversal clips (vaults, hurdles, mantles, climbs onto a ledge). */
	const TCHAR* const PawnTraverseFolder = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Traversal/");
	/** Mixamo's hand-over-hand climb up a wall (art step mixamo-climb), on the game's rig: the middle of a tall climb. */
	const TCHAR* const PawnTraverseLoopPath = TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Traversal/A_ClimbWall.A_ClimbWall");
	constexpr float PawnTraverseBlend = 0.18f;
	constexpr float PawnTraversePartBlend = 0.25f;  // between the catch, the hand over hand and the pull over
	constexpr float PawnTraverseBlendOut = 0.25f;

	UAnimSequence* PawnTraverseAnimation(const TCHAR* Sub, const FString& Name)
	{
		const FString Path = FString(PawnTraverseFolder) + Sub + TEXT("/") + Name + TEXT(".") + Name;
		UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path);
		if (!Clip)
		{
			UE_LOG(LogTemp, Warning, TEXT("Parkour: no clip at %s"), *Path);
		}
		return Clip;
	}

	/** The sample's gait names for traversal by speed (metres per real second). */
	const TCHAR* PawnTraverseGait(float SpeedM)
	{
		return SpeedM < 0.6f ? TEXT("stand") : (SpeedM < 2.6f ? TEXT("walk") : TEXT("run"));
	}

	/** The clip's root (cm) at Time against its first frame: its travel is in its root, and the body is drawn about it. */
	FVector PawnTraverseRoot(const UAnimSequence& Clip, float Time)
	{
		return Clip.ExtractRootMotionFromRange(0.0, FMath::Clamp(static_cast<double>(Time), 0.0, static_cast<double>(Clip.GetPlayLength())),
			FAnimExtractContext()).GetTranslation();
	}

	/** The clip's root path sampled at 60 a second: which way it travels on the ground, and how far along that way and
	 *  how high the root is at each sample. */
	struct FPawnTraversePath
	{
		FVector2D Forward = FVector2D(0.0, 1.0);
		TArray<float> Along;
		TArray<float> Up;
		float Step = 1.0f / 60.0f;

		explicit FPawnTraversePath(const UAnimSequence& Clip)
		{
			const float Length = Clip.GetPlayLength();
			const FVector End = PawnTraverseRoot(Clip, Length);
			if (FVector2D(End.X, End.Y).Size() > 5.0)
			{
				Forward = FVector2D(End.X, End.Y).GetSafeNormal();
			}
			for (float T = 0.0f; T <= Length + 1.0e-4f; T += Step)
			{
				const FVector R = PawnTraverseRoot(Clip, T);
				Along.Add(static_cast<float>(R.X * Forward.X + R.Y * Forward.Y));
				Up.Add(static_cast<float>(R.Z));
			}
		}
		float TimeOf(int32 I) const { return static_cast<float>(I) * Step; }
		int32 Highest() const
		{
			int32 Best = 0;
			for (int32 I = 1; I < Up.Num(); ++I)
			{
				Best = Up[I] > Up[Best] ? I : Best;
			}
			return Best;
		}
		/** The first sample where the root has risen RiseCm over its start (the hop up a face begins). */
		int32 RiseStart(float RiseCm) const
		{
			for (int32 I = 0; I < Up.Num(); ++I)
			{
				if (Up[I] > Up[0] + RiseCm)
				{
					return I;
				}
			}
			return 0;
		}
		/** Going back from sample From, the moment the root was Cm short of it along the way (or the clip's start). */
		float TimeBefore(int32 From, float Cm) const
		{
			for (int32 I = From; I >= 0; --I)
			{
				if (Along[From] - Along[I] >= Cm)
				{
					return TimeOf(I);
				}
			}
			return 0.0f;
		}
		/** Going on from sample From, the moment the root is Cm past it along the way (or the clip's end). */
		float TimeAfter(int32 From, float Cm) const
		{
			for (int32 I = From; I < Along.Num(); ++I)
			{
				if (Along[I] - Along[From] >= Cm)
				{
					return TimeOf(I);
				}
			}
			return TimeOf(Along.Num() - 1);
		}
		/** When the root has stopped moving: the first moment it is within 2 cm of where it ends (settling is not played). */
		float MotionEnd() const
		{
			const int32 Last = Along.Num() - 1;
			for (int32 I = 0; I <= Last; ++I)
			{
				if (FMath::Abs(Along[Last] - Along[I]) < 2.0f && FMath::Abs(Up[Last] - Up[I]) < 2.0f)
				{
					return TimeOf(I);
				}
			}
			return TimeOf(Last);
		}
	};
}

namespace
{
	/** A bone of Clip at Time where the pose draws it (cm, mesh space): a clip with root motion (or a forced root lock)
	 *  has its root held still (at its reference pose, its first frame or nought, as the clip says) and the bones drawn
	 *  about that; any other plays its root track as it is. */
	FVector PawnTraverseDrawnBone(const UAnimSequence& Clip, int32 Bone, double Time)
	{
		const FReferenceSkeleton& Ref = Clip.GetSkeleton()->GetReferenceSkeleton();
		const auto Comp = [&Clip, &Ref](int32 Of, double At)
		{
			FTransform Out = FTransform::Identity;
			for (int32 Each = Of; Each != INDEX_NONE; Each = Ref.GetParentIndex(Each))
			{
				FTransform Local;
				Clip.GetBoneTransform(Local, FSkeletonPoseBoneIndex(Each), FAnimExtractContext(At), false);
				Out = Out * Local;
			}
			return Out;
		};
		const FTransform Bones = Comp(Bone, Time);
		if (!Clip.bEnableRootMotion && !Clip.bForceRootLock)
		{
			return Bones.GetLocation();
		}
		FTransform Lock = FTransform::Identity;
		if (Clip.RootMotionRootLock == ERootMotionRootLock::RefPose && Ref.GetNum() > 0)
		{
			Lock = Ref.GetRefBonePose()[0];
		}
		else if (Clip.RootMotionRootLock == ERootMotionRootLock::AnimFirstFrame)
		{
			Lock = Comp(0, 0.0);
		}
		return (Bones.GetRelativeTransform(Comp(0, Time)) * Lock).GetLocation();
	}

	/** A Mixamo clip the art steps imported (mixamo-motions and earlier): Generated/Animations/Mixamo/<Category>/A_<Name>. */
	/** How far a sleeper lies above the floor (cm): on a bed's mattress, a bedroll's pad, or the bare ground (0). A bed def may
	 *  say with visual.sleepHeight (m), a bunk bed with visual.sleepHeights (m, one per bunk). */
	float PawnSleepLiftCm(const USimSubsystem& Bridge, const colony::ThingView& Now)
	{
		const colony::ThingView* Bed = Now.seat != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Now.seat) : nullptr;
		if (!Bed || !Bridge.GetDefs() || !Bed->def.valid())
		{
			return 0.0f;
		}
		// (A bunk bed: each bunk's own mattress; the sim puts the sleeper over the bunk's middle.)
		return colony::mattressTop(Bridge.GetDefs()->get(Bed->def), Now.bunkTier) * 100.0f;
	}

	UAnimSequence* PawnMixamoClip(const TCHAR* Category, const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/Mixamo/%s/A_%s.A_%s"), Category, Name, Name);
		UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path);
		if (!Clip)
		{
			static TSet<FString> Told;
			if (!Told.Contains(Path))
			{
				Told.Add(Path);
				UE_LOG(LogTemp, Warning, TEXT("More moves: no clip at %s (art step mixamo-motions)"), *Path);
			}
		}
		return Clip;
	}

	/** The clip's hips (pelvis) at Time (across the ground: over the root; up: against its first frame), in the actor's frame (forward X, right Y, up Z): Mixamo's
	 *  travel is in its hips (as drawn, root lock and all), so a clip played under a body the sim moves has it taken back out. */
	FVector PawnMixamoHipsTravel(const UAnimSequence& Clip, double Time)
	{
		const USkeleton* Skeleton = Clip.GetSkeleton();
		const int32 Pelvis = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(TEXT("pelvis"))) : INDEX_NONE;
		if (Pelvis == INDEX_NONE)
		{
			return FVector::ZeroVector;
		}
		const double Length = Clip.GetPlayLength();
		// Across the ground: where the hips are over the root (the body is kept centred on the sim's place, so moves and
		// loops hand over without a jump); up: how far they have risen since the first frame.
		const FVector Now = PawnTraverseDrawnBone(Clip, Pelvis, FMath::Clamp(Time, 0.0, Length));
		const FVector T(Now.X, Now.Y, Now.Z - PawnTraverseDrawnBone(Clip, Pelvis, 0.0).Z);
		return FVector(T.Y, -T.X, T.Z);
	}

	/** How high the hips' joints sit over a seat or a mattress (cm, at height 1). */
	constexpr float PawnHipsOverSeatCm = 10.0f;

	/** The clip's hips over the floor at Time (cm, as drawn). */
	float PawnHipsHeight(const UAnimSequence& Clip, double Time)
	{
		const USkeleton* Skeleton = Clip.GetSkeleton();
		const int32 Pelvis = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(TEXT("pelvis"))) : INDEX_NONE;
		return Pelvis != INDEX_NONE ? static_cast<float>(PawnTraverseDrawnBone(Clip, Pelvis, FMath::Clamp(Time, 0.0, static_cast<double>(Clip.GetPlayLength()))).Z) : 0.0f;
	}

	/** How far in front of the hips (cm, along the body's forward, at the body's height) the front of the body reaches at
	 *  Time: chest, head, knees and feet, each with a rough half-thickness. A hang is pulled in until that front is on the
	 *  wall (sneed 2026-12-10: "the hang off the wall is too far off the wall - ensure it makes contact"). */
	float PawnMixamoBodyFront(const UAnimSequence& Clip, double Time, float Height)
	{
		const USkeleton* Skeleton = Clip.GetSkeleton();
		if (!Skeleton)
		{
			return 0.0f;
		}
		const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
		const int32 Pelvis = Ref.FindBoneIndex(FName(TEXT("pelvis")));
		if (Pelvis == INDEX_NONE)
		{
			return 0.0f;
		}
		const double At = FMath::Clamp(Time, 0.0, static_cast<double>(Clip.GetPlayLength()));
		const double HipsY = PawnTraverseDrawnBone(Clip, Pelvis, At).Y;
		struct FPart { const TCHAR* Bone; float RadiusCm; };
		static const FPart Parts[] = {{TEXT("spine_03"), 12.0f}, {TEXT("spine_02"), 13.0f}, {TEXT("head"), 10.0f}, {TEXT("calf_l"), 6.0f},
			{TEXT("calf_r"), 6.0f}, {TEXT("foot_l"), 6.0f}, {TEXT("foot_r"), 6.0f}};
		float Front = -1000.0f;
		for (const FPart& Part : Parts)
		{
			const int32 Bone = Ref.FindBoneIndex(FName(Part.Bone));
			if (Bone != INDEX_NONE)
			{
				// Drawn Y is the body's forward (as PawnMixamoHipsTravel maps it).
				Front = FMath::Max(Front, static_cast<float>(PawnTraverseDrawnBone(Clip, Bone, At).Y - HipsY) * Height + Part.RadiusCm);
			}
		}
		return Front > -999.0f ? Front : 0.0f;
	}

	/** Height (cm, as drawn, over the clip's root) of the higher hand (bHands) or the lower foot at Time: a hang is placed
	 *  by its hands on the edge, a body on a top by its feet on it. */
	float PawnMixamoLimbZ(const UAnimSequence& Clip, double Time, bool bHands)
	{
		const USkeleton* Skeleton = Clip.GetSkeleton();
		if (!Skeleton)
		{
			return 0.0f;
		}
		const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
		const int32 L = Ref.FindBoneIndex(FName(bHands ? TEXT("hand_l") : TEXT("foot_l")));
		const int32 R = Ref.FindBoneIndex(FName(bHands ? TEXT("hand_r") : TEXT("foot_r")));
		if (L == INDEX_NONE || R == INDEX_NONE)
		{
			return 0.0f;
		}
		const double At = FMath::Clamp(Time, 0.0, static_cast<double>(Clip.GetPlayLength()));
		const double ZL = PawnTraverseDrawnBone(Clip, L, At).Z;
		const double ZR = PawnTraverseDrawnBone(Clip, R, At).Z;
		return static_cast<float>(bHands ? FMath::Max(ZL, ZR) : FMath::Min(ZL, ZR));
	}
}

void ASimPawnActor::PlayTraverseClip(UAnimSequence* Clip, float BlendIn, int32 Loops)
{
	USimPawnAnimInstance* Anim = GetAnim();
	if (!Anim || !Clip)
	{
		TraverseMontage.Reset();
		return;
	}
	if (TraverseMontage.IsValid())
	{
		Anim->Montage_Stop(BlendIn, TraverseMontage.Get());
	}
	TraverseMontage = Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, BlendIn, PawnTraverseBlendOut, 1.0f, Loops);
	ActionEndSeconds = 0.0;
}

void ASimPawnActor::PlayLightLanding(float SpeedMps)
{
	USimPawnAnimInstance* Anim = GetAnim();
	UAnimSequence* Land = Anim ? PawnJumpAnimation(FString::Printf(TEXT("M_Neutral_Jump_F_Land_%s_Light_Lfoot"), PawnJumpGait(SpeedMps * 100.0f))) : nullptr;
	if (Land)
	{
		Anim->PlaySlotAnimationAsDynamicMontage(Land, FAnimSlotGroup::DefaultSlotName, 0.1f, PawnJumpLandBlendOut, 1.0f, 1, -1.0f, PawnLandingOf(Land).Fold);
	}
}

void ASimPawnActor::UpdateTraverse(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before)
{
	using colony::TraverseKind;
	using colony::LandingKind;
	USimPawnAnimInstance* Anim = GetAnim();
	const colony::TraverseView& T = Now.traverse;
	const colony::Sim* Sim = Bridge.GetSim();
	// A heroic leap goes through the air like a jump pack's, but with its own blow for a clip and no flames (martial-arts.md).
	const bool bLeapBlow = T.kind == TraverseKind::Jet && UMartialSubsystem::Carries(Bridge.GetCurrentSnapshot(), Thing);
	const bool bOn = T.kind != TraverseKind::None && Anim && Sim && !bRagdoll && !bLeapBlow;
	UpdateJetFlames(T.kind == TraverseKind::Jet && !bRagdoll && !bLeapBlow, GetWorld() ? Rim3DSlowTime::BodySeconds(GetWorld(), Thing, GetWorld()->GetDeltaSeconds()) : 0.0f);
	if (!bOn)
	{
		if (TraverseStarted >= 0)
		{
			if (Anim && TraverseMontage.IsValid())
			{
				Anim->Montage_Stop(PawnTraverseBlendOut, TraverseMontage.Get());
			}
			// A fall that ended in a light landing: the landing clip, from its touch-down (a roll or a crouch is a move
			// of its own, and comes as one).
			if (Anim && !bRagdoll && TraverseKindShown == static_cast<uint8>(TraverseKind::Drop) &&
				TraverseLandingShown == static_cast<uint8>(LandingKind::Light))
			{
				PlayLightLanding(TraverseSpeedShown);
			}
			// A landing's clip goes on placing the body from its pose while it fades out (RefreshTraverseSetBack): its
			// hips travel metres in the clip, so its set-back is metres too (PC smoke 2026-11-29: 9.7 m at the roll's end).
			LandFadeMontage.Reset();
			if (TraverseKindShown == static_cast<uint8>(TraverseKind::Land))
			{
				// Placed as it was on its last frame, by the share of it still showing: that share of its hips' metres comes
				// out, and the walk's own pose is not pulled onto the actor's middle (the hips stepped 8 cm when it let go).
				const FAnimMontageInstance* Ending = PawnMontageShown(Anim, TraverseMontage);
				const float EndWeight = Ending ? Ending->GetWeight() : 0.0f;
				if (EndWeight > 0.05f)
				{
					LandFadeMontage = TraverseMontage;
					LandFadeOffset = TraverseOffset / EndWeight;
				}
			}
			// A Mixamo move's clip carries its hips metres from its root (a slide's 5.5 m): the travel taken out fades with
			// the clip, not on its own (PC smoke round 5: easing it out by itself popped the hips 50 cm a frame).
			MixamoFadeMontage.Reset();
			MixamoFadeOffset = FVector::ZeroVector;
			const bool bMixamoClimb = TraverseKindShown == static_cast<uint8>(TraverseKind::Climb) && bClimbMixamoShown;
			bClimbMixamoShown = false;
			if (((TraverseKindShown >= static_cast<uint8>(TraverseKind::WallRun) && TraverseKindShown <= static_cast<uint8>(TraverseKind::DownFace)) || bMixamoClimb) && !bRagdoll)
			{
				const FAnimMontageInstance* Ending = PawnMontageShown(Anim, TraverseMontage);
				const float EndWeight = Ending ? Ending->GetWeight() : 0.0f;
				if (EndWeight > 0.05f)
				{
					MixamoFadeMontage = TraverseMontage;
					MixamoFadeOffset = TraverseOffset / EndWeight;
				}
			}
			TraverseMontage.Reset();
			TraverseClip = nullptr;
			TraverseKindShown = 0;
			TraverseStarted = -1;
			TraversePart = -1;
		}
		if (LandFadeMontage.IsValid() && !bRagdoll)
		{
			if (const FAnimMontageInstance* Fading = PawnMontageShown(Anim, LandFadeMontage))
			{
				TraverseOffset = LandFadeOffset * Fading->GetWeight();
				return;
			}
		}
		LandFadeMontage.Reset();
		if (MixamoFadeMontage.IsValid() && !bRagdoll)
		{
			if (const FAnimMontageInstance* Fading = PawnMontageShown(Anim, MixamoFadeMontage))
			{
				TraverseOffset = MixamoFadeOffset * Fading->GetWeight();
				return;
			}
		}
		MixamoFadeMontage.Reset();
		// What warp is left at the move's end eases out, every frame till it is gone, not in one frame.
		const UWorld* World = GetWorld();
		TraverseOffset *= FMath::Exp(-(World ? Rim3DSlowTime::BodySeconds(World, Thing, World->GetDeltaSeconds()) : 0.0f) / FMath::Max(0.01f, GPawnTraverseEaseOut.GetValueOnGameThread()));
		if (TraverseOffset.SizeSquared() < 0.01 || bRagdoll)
		{
			TraverseOffset = FVector::ZeroVector;
		}
		return;
	}

	// ---- A new move: its clip, and the stretch of the clip that fits the sim's move ----
	const float LenM = FVector2D(T.x1 - T.x0, T.y1 - T.y0).Size();
	if (T.started != TraverseStarted || static_cast<uint8>(T.kind) != TraverseKindShown)
	{
		const bool bFirst = TraverseStarted < 0;
		// A move begun while the last one's warp was still fading out (off the top of a climb straight into the drop):
		// that warp is carried and eased out, not dropped in one frame (PC smoke 2026-12-09: the hips jumped 44 cm).
		if (!bRagdoll && !TraverseOffset.IsNearlyZero(0.5))
		{
			TraverseStartCarry += TraverseOffset;
			TraverseOffset = FVector::ZeroVector;
		}
		MixamoFadeMontage.Reset();
		TraverseStarted = T.started;
		TraverseKindShown = static_cast<uint8>(T.kind);
		TraverseLandingShown = static_cast<uint8>(T.landing);
		TraverseSpeedShown = T.speed;
		TraversePart = -1;
		if (IsJumping())
		{
			CancelJump();
			if (T.kind == TraverseKind::Leap && Before)
			{
				// The jump goes on over an edge (parkour.md "The late jump"): the sim has the body as high as it was by then, so only
				// what the picture was higher or lower than that is left to ease out.
				JumpCancelHeight -= FMath::Clamp(T.z0 - Before->z, 0.0f, 3.0f) * 100.0f;
			}
		}
		const FString Gait = PawnTraverseGait(T.speed);
		TraverseClip = nullptr;
		switch (T.kind)
		{
			case TraverseKind::Vault:
			{
				// Low (under about 0.75 m): a hurdle, one leg over; higher: a vault, a hand on its top.
				const bool bLow = T.topZ - T.z0 < 0.75f;
				const FString Name = bLow
					? FString::Printf(TEXT("M_Neutral_Traversal_Hurdle_1_0_%s_F_%sLfoot"), *Gait, Gait == TEXT("stand") ? TEXT("V2_") : TEXT(""))
					: FString::Printf(TEXT("M_Neutral_Traversal_Vault_1_0_%s_F_%s"), *Gait, Gait == TEXT("walk") ? TEXT("Rfoot") : TEXT("Lfoot"));
				TraverseClip = PawnTraverseAnimation(bLow ? TEXT("Hurdle") : TEXT("Vault"), Name);
				if (TraverseClip)
				{
					// The clip's root is highest over the obstacle's middle: the stretch played starts as far before
					// that as the sim's move starts short of the obstacle's middle, and ends as far after it as the sim's
					// lands past it, so the strides are the clip's own length (no sliding) and the leap is over the real top.
					const FPawnTraversePath Path(*TraverseClip);
					const int32 Peak = Path.Highest();
					const float MidCm = 0.5f * (T.edge + T.edgeFar) * 100.0f;
					TraverseFrom = Path.TimeBefore(Peak, MidCm);
					TraverseTo = FMath::Min(Path.TimeAfter(Peak, LenM * 100.0f - MidCm), Path.MotionEnd() > Path.TimeOf(Peak) ? Path.MotionEnd() : TraverseClip->GetPlayLength());
					TraverseTo = FMath::Max(TraverseTo, TraverseFrom + 0.1f);
					TraverseVaultPeak = Path.Up[Peak] - static_cast<float>(PawnTraverseRoot(*TraverseClip, TraverseFrom).Z);
				}
				break;
			}
			case TraverseKind::Mantle:
			case TraverseKind::Climb:
			{
				const bool bMantle = T.kind == TraverseKind::Mantle;
				TraverseClip = bMantle
					? PawnTraverseAnimation(TEXT("Mantle"), FString::Printf(TEXT("M_Neutral_Traversal_Mantle_1_0_%s_F_Lfoot"), *Gait))
					: PawnTraverseAnimation(TEXT("Climb"), FString::Printf(TEXT("M_Neutral_Traversal_Climb_Start_2_5_%s_F_Lfoot"), *Gait));
				if (TraverseClip)
				{
					// The hop up starts at the face: the stretch played starts as far before the clip's rise as the sim's
					// move starts from the face.
					const FPawnTraversePath Path(*TraverseClip);
					const float FaceCm = FVector2D(T.catchX - T.x0, T.catchY - T.y0).Size() * 100.0f;
					TraverseFrom = Path.TimeBefore(Path.RiseStart(8.0f), FaceCm);
					const float Length = TraverseClip->GetPlayLength();
					TraverseTo = bMantle ? Path.MotionEnd() : PawnWallClimbEnd * Length;
					TraverseGrab = bMantle ? TraverseTo : FMath::Max(TraverseFrom + 0.1f, PawnWallClimbGrab * Length);
					TraverseTo = FMath::Max(TraverseTo, TraverseGrab + 0.1f);
				}
				break;
			}
			case TraverseKind::Leap:  // a charged jump: the usual jump's take-off, then the fall loop below once it is at its end
			{
				float LeapFrom = 0.0f;
				TraverseClip = PawnJumpStartFor(Body, T.speed * 100.0f, LeapFrom);
				TraverseFrom = LeapFrom;
				TraverseTo = TraverseClip ? TraverseClip->GetPlayLength() : 0.0f;
				break;
			}
			case TraverseKind::Drop:
			case TraverseKind::Jet:  // a jump pack's leap: the fall loop through the air, the pack's flames under it
				TraverseClip = PawnJumpAnimation(TEXT("M_Neutral_Jump_Loop_Fall"));
				TraverseFrom = 0.0f;
				TraverseTo = TraverseClip ? TraverseClip->GetPlayLength() : 0.0f;
				break;
			case TraverseKind::Land:
			{
				// A forward roll that keeps the run going, or a crouched or hard landing standing still (both the
				// sample's heavy standing landing; the hard one is held longer by the sim).
				TraverseClip = PawnJumpAnimation(T.landing == LandingKind::Roll ? TEXT("M_Neutral_Jump_F_Land_Roll_Lfoot") : TEXT("M_Neutral_Jump_F_Land_Stand_Heavy_Lfoot"));
				if (TraverseClip)
				{
					const FPawnTraversePath Path(*TraverseClip);
					TraverseFrom = PawnLandingOf(TraverseClip).Fold;  // from its touch-down
					TraverseTo = FMath::Max(TraverseFrom + 0.1f, T.landing == LandingKind::Roll ? Path.MotionEnd() : TraverseClip->GetPlayLength());
				}
				break;
			}
			case TraverseKind::WallRun:
			case TraverseKind::Slide:
			case TraverseKind::Skid:
			case TraverseKind::HangDown:
			case TraverseKind::HangUp:
			case TraverseKind::DownFace:
			{
				// More moves (parkour.md): Mixamo's clips, held at the sim's moment while the sim carries the body along
				// its own points; the clip's hips travel is taken out in step with it (see below).
				bool bBackwards = false;
				switch (T.kind)
				{
					case TraverseKind::WallRun: TraverseClip = PawnMixamoClip(TEXT("Traversal"), TEXT("DiagonalWallRun")); break;
					case TraverseKind::Slide: TraverseClip = PawnMixamoClip(TEXT("Traversal"), TEXT("RunningSlide")); break;
					case TraverseKind::Skid: TraverseClip = PawnMixamoClip(TEXT("Traversal"), TEXT("ChangeDirection")); break;
					case TraverseKind::HangDown:
						// Into a free hang: Mixamo's drop to it; onto a braced face: its climb up from a braced hang, backwards.
						TraverseClip = T.freeHang ? PawnMixamoClip(TEXT("Traversal"), TEXT("DropToFreehang")) : PawnMixamoClip(TEXT("Traversal"), TEXT("BracedHangToCrouch"));
						bBackwards = !T.freeHang;
						break;
					case TraverseKind::HangUp:
						TraverseClip = T.freeHang ? PawnMixamoClip(TEXT("Traversal"), TEXT("FreehangClimb")) : PawnMixamoClip(TEXT("Traversal"), TEXT("BracedHangToCrouch"));
						break;
					default: TraverseClip = PawnMixamoClip(TEXT("Traversal"), TEXT("ClimbingDownWall")); break;
				}
				if (TraverseClip)
				{
					const float Length = TraverseClip->GetPlayLength();
					float End = Length;
					if (T.kind == TraverseKind::Skid)
					{
						End = 0.45f * Length;  // the stop on the old way; the turn and run off are the player's own
					}
					else if (T.kind == TraverseKind::Slide && T.bumped && T.loopSeconds > 0.0f)
					{
						End = Length * FMath::Clamp(T.seconds / T.loopSeconds, 0.1f, 1.0f);  // cut short where the slide stopped
					}
					TraverseFrom = bBackwards ? Length : 0.0f;
					TraverseTo = bBackwards ? 0.0f : End;
				}
				break;
			}
			default:
				break;
		}
		if (TraverseClip && T.kind != TraverseKind::Climb)
		{
			// A fall loops; every other move is held at the sim's moment (its play rate nought).
			PlayTraverseClip(TraverseClip, bFirst ? (T.kind == TraverseKind::Land ? 0.06f : PawnTraverseBlend) : (T.kind == TraverseKind::Land ? GPawnLandBlendIn.GetValueOnGameThread() : 0.08f), T.kind == TraverseKind::Drop || T.kind == TraverseKind::Jet ? 1000 : 1);
		}
		++TraversesPlayed;
	}

	// The move's moment as drawn: between the last two steps, as the body's place is.
	float Time = T.time;
	if (Before && Before->traverse.started == T.started && Before->traverse.kind == T.kind)
	{
		Time = FMath::Lerp(Before->traverse.time, T.time, Bridge.GetBlendAlpha());
	}
	const auto SimWorld = [&Bridge, Sim](float X, float Y, float Z)
	{
		return Bridge.SimToWorld(X, Y, 0) + FVector(0.0, 0.0, (Z - Sim->map().heightAt(X, Y, 0)) * 100.0);
	};
	if (T.kind == TraverseKind::Climb && UpdateWallClimb(Bridge, T, Time))
	{
		return;
	}
	bClimbMixamoShown = false;

	// ---- Which part, which clip ----
	int32 Part = 0;
	// The sim shows a move's steps 0 to steps - 1 (at its last it is over): the last one shown is the clip's end.
	constexpr float LastStep = 1.0f / static_cast<float>(colony::kStepsPerRealSecondAt1x);
	float U = T.seconds > LastStep ? FMath::Clamp(Time / (T.seconds - LastStep), 0.0f, 1.0f) : 1.0f;
	FVector A(T.x0, T.y0, T.z0);
	FVector B(T.x1, T.y1, T.z1);
	float From = TraverseFrom;
	float To = TraverseTo;
	if (T.kind == TraverseKind::Climb)
	{
		const float PullAt = T.catchSeconds + T.loopSeconds;
		if (Time < T.catchSeconds)
		{
			Part = 0;
			U = FMath::Clamp(Time / FMath::Max(T.catchSeconds, 0.01f), 0.0f, 1.0f);
			B = FVector(T.catchX, T.catchY, T.catchZ);
			To = TraverseGrab;
		}
		else if (Time < PullAt && T.loopSeconds > 0.0f)
		{
			Part = 1;
			U = FMath::Clamp((Time - T.catchSeconds) / T.loopSeconds, 0.0f, 1.0f);
		}
		else
		{
			Part = 2;
			U = FMath::Clamp((Time - PullAt) / FMath::Max(T.seconds - LastStep - PullAt, 0.01f), 0.0f, 1.0f);
			A = FVector(T.pullX, T.pullY, T.pullZ);
			From = TraverseGrab;
		}
		if (Part == 2 && TraversePart == 0)
		{
			TraversePart = 2;  // no hand over hand: the catch goes straight on into the pull over, one clip
		}
		if (Part != TraversePart)
		{
			const bool bFirstPart = TraversePart < 0;
			TraversePart = Part;
			if (Part == 1)
			{
				if (!bTraverseLoopTried)
				{
					bTraverseLoopTried = true;
					TraverseLoopClip = LoadObject<UAnimSequence>(nullptr, PawnTraverseLoopPath);
					const USkeleton* Skeleton = TraverseLoopClip ? TraverseLoopClip->GetSkeleton() : nullptr;
					TraverseLoopPelvis = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(TEXT("pelvis"))) : INDEX_NONE;
					if (TraverseLoopPelvis != INDEX_NONE && TraverseLoopClip->GetPlayLength() > 0.1f)
					{
						TraverseLoopPelvisStart = PawnMotionBoneAt(*TraverseLoopClip, TraverseLoopPelvis, 0.0);
						TraverseLoopRise = static_cast<float>(PawnMotionBoneAt(*TraverseLoopClip, TraverseLoopPelvis, TraverseLoopClip->GetPlayLength()).Z - TraverseLoopPelvisStart.Z);
					}
					if (!TraverseLoopClip)
					{
						UE_LOG(LogTemp, Warning, TEXT("Parkour: no hand-over-hand clip at %s (art step mixamo-climb)"), PawnTraverseLoopPath);
					}
				}
				// Without the hand-over-hand clip the catch's last pose is held while the body rises.
				if (TraverseLoopClip)
				{
					PlayTraverseClip(TraverseLoopClip, PawnTraversePartBlend, 1000);
				}
			}
			else
			{
				PlayTraverseClip(TraverseClip, bFirstPart ? PawnTraverseBlend : PawnTraversePartBlend, 1);
			}
		}
	}
	else if (T.kind == TraverseKind::Mantle)
	{
		To = TraverseTo;
	}

	if (!TraverseMontage.IsValid() || !Anim->Montage_IsPlaying(TraverseMontage.Get()))
	{
		TraverseOffset = FVector::ZeroVector;
		return;
	}
	const FRotator Facing = GetActorRotation();
	if (T.kind == TraverseKind::Leap)
	{
		// Up with the take-off clip at its own pace, the rest of the way with the fall loop; the sim's arc has the body.
		if (TraversePart < 1)
		{
			TraversePart = 0;
			const float LeapAt = TraverseFrom + Time;
			if (TraverseMontage.IsValid() && LeapAt < TraverseTo - 0.12f)
			{
				Anim->Montage_SetPlayRate(TraverseMontage.Get(), 0.0f);
				Anim->Montage_SetPosition(TraverseMontage.Get(), LeapAt);
			}
			else if (UAnimSequence* LeapFall = PawnJumpAnimation(TEXT("M_Neutral_Jump_Loop_Fall")))
			{
				TraversePart = 1;
				TraverseClip = LeapFall;
				PlayTraverseClip(TraverseClip, 0.25f, 1000);
			}
		}
		if (TraversePart == 1 && TraverseMontage.IsValid())
		{
			Anim->Montage_SetPlayRate(TraverseMontage.Get(), 1.0f);
		}
		TraverseOffset = FVector::ZeroVector;
		return;
	}
	if (T.kind == TraverseKind::Drop || T.kind == TraverseKind::Jet)
	{
		// Falling, or a jump pack's leap (aircraft.md): the loop plays on its own; the body is where the sim's fall has it.
		Anim->Montage_SetPlayRate(TraverseMontage.Get(), 1.0f);
		TraverseOffset = FVector::ZeroVector;
		return;
	}
	if (Part == 1 && TraverseLoopClip)
	{
		// Hand over hand: the clip's hips climb by TraverseLoopRise a cycle, so it plays as fast as the sim climbs (the
		// hands and feet keep their holds), and the body is set back by the hips' own climb so the sim's height is
		// the body's (the clip's travel is in its hips, not its root).
		const float Height = GetBodyScale();
		const float ClimbCmPerSecond = (T.pullZ - T.catchZ) * 100.0f / FMath::Max(T.loopSeconds, 0.01f);
		const float ClipCmPerSecond = TraverseLoopRise * Height / TraverseLoopClip->GetPlayLength();
		const float Rate = ClipCmPerSecond > 5.0f ? FMath::Clamp(ClimbCmPerSecond / ClipCmPerSecond, 0.3f, 3.0f) : 1.0f;
		Anim->Montage_SetPlayRate(TraverseMontage.Get(), Rate);
		const FAnimMontageInstance* Shown = PawnMontageShown(Anim, TraverseMontage);
		if (Shown && TraverseLoopPelvis != INDEX_NONE)
		{
			const double At = FMath::Fmod(static_cast<double>(Shown->GetPosition()), static_cast<double>(TraverseLoopClip->GetPlayLength()));
			const FVector Travel = PawnMotionBoneAt(*TraverseLoopClip, TraverseLoopPelvis, At) - TraverseLoopPelvisStart;
			TraverseOffset = FVector(-Travel.Y, Travel.X, -Travel.Z) * Shown->GetWeight() * Height;
		}
		return;
	}
	if (!TraverseClip)
	{
		TraverseOffset = FVector::ZeroVector;
		return;
	}

	if (T.kind >= TraverseKind::WallRun && T.kind <= TraverseKind::DownFace)
	{
		// More moves: the sim's points are the body's; the clip's own hips travel is taken out in step with it, so what
		// shows is the sim's path plus only the clip's sway about it (no double travel, no snap at the end).
		const float ClipTime = FMath::Lerp(From, To, U);
		Anim->Montage_SetPlayRate(TraverseMontage.Get(), 0.0f);
		Anim->Montage_SetPosition(TraverseMontage.Get(), ClipTime);
		const float Height = GetBodyScale();
		const FVector Travel = PawnMixamoHipsTravel(*TraverseClip, ClipTime);
		// Ground travel: all of it is the sim's. Height: hangs, pull-ups and climbs down are the sim's too; a wall run and a
		// slide keep the clip's rise and dip over the sim's ground.
		const bool bSimHeight = T.kind == TraverseKind::HangDown || T.kind == TraverseKind::HangUp || T.kind == TraverseKind::DownFace;
		const FAnimMontageInstance* Shown = PawnMontageShown(Anim, TraverseMontage);
		const float Weight = Shown ? Shown->GetWeight() : 1.0f;
		TraverseOffset = FVector(-Travel.X, -Travel.Y, 0.0) * Height * Weight;
		if (bSimHeight)
		{
			// Placed by its ends: hanging, its hands on the edge (the sim has the feet hangM under it); on a top or the
			// ground, its feet on it. In between eased from one to the other as the sim's move goes.
			const float HangCm = Sim->parkour().rules().hangM * 100.0f;
			const auto Place = [&](float At, bool bHanging)
			{
				return bHanging ? HangCm - PawnMixamoLimbZ(*TraverseClip, At, true) * Height : -PawnMixamoLimbZ(*TraverseClip, At, false) * Height;
			};
			// Which end hangs: HangDown ends in the hang, HangUp and DownFace start in it.
			const float StartZ = Place(From, T.kind != TraverseKind::HangDown);
			const float EndZ = Place(To, T.kind == TraverseKind::HangDown);
			const float S = U * U * (3.0f - 2.0f * U);
			TraverseOffset.Z = FMath::Lerp(StartZ, EndZ, S) * Weight;
		}
		if (T.kind == TraverseKind::WallRun)
		{
			TraverseOffset.Z -= FMath::Max(0.0f, static_cast<float>(Travel.Z)) * Height;  // the sim's arc is the rise
		}
		return;
	}

	// ---- Held at the sim's moment, the root's path warped onto the sim's points ----
	const float ClipTime = FMath::Lerp(From, To, U);
	Anim->Montage_SetPlayRate(TraverseMontage.Get(), 0.0f);
	Anim->Montage_SetPosition(TraverseMontage.Get(), ClipTime);
	const FVector RootA = PawnTraverseRoot(*TraverseClip, From);
	const FVector RootB = PawnTraverseRoot(*TraverseClip, To);
	const FVector RootC = PawnTraverseRoot(*TraverseClip, ClipTime);
	const FVector2D Dir2 = FVector2D(RootB.X - RootA.X, RootB.Y - RootA.Y).GetSafeNormal();
	const FVector2D Fwd = Dir2.IsNearlyZero() ? FVector2D(0.0, 1.0) : Dir2;
	const float AlongClip = static_cast<float>((RootC.X - RootA.X) * Fwd.X + (RootC.Y - RootA.Y) * Fwd.Y);
	const float AlongClipAll = static_cast<float>((RootB.X - RootA.X) * Fwd.X + (RootB.Y - RootA.Y) * Fwd.Y);
	const FVector2D SimDir = FVector2D(B.X - A.X, B.Y - A.Y);
	const float AlongSim = static_cast<float>(SimDir.Size()) * 100.0f;
	// Along the way: the clip's own progress, stretched to the sim's distance (or evenly if the clip stands still).
	const float Along = AlongClipAll > 10.0f ? AlongClip * (AlongSim / AlongClipAll) : U * AlongSim;
	// Up: a vault's leap scaled to the obstacle's height over the clip's (made for a metre); a mantle or a climb's rise
	// stretched to the sim's; a landing stays on the ground the sim has.
	const float UpClip = static_cast<float>(RootC.Z - RootA.Z);
	const float UpClipAll = static_cast<float>(RootB.Z - RootA.Z);
	const float UpSim = static_cast<float>(B.Z - A.Z) * 100.0f;
	float Up = U * UpSim;
	if (T.kind == TraverseKind::Vault)
	{
		const float Peak = TraverseVaultPeak;
		const float Scale = Peak > 20.0f ? FMath::Clamp((T.topZ - T.z0) * 100.0f / Peak, 0.3f, 1.6f) : 1.0f;
		Up = UpClip * Scale + U * (UpSim - UpClipAll * Scale);
	}
	else if ((T.kind == TraverseKind::Mantle || T.kind == TraverseKind::Climb) && FMath::Abs(UpClipAll) > 10.0f)
	{
		Up = UpClip * (UpSim / UpClipAll);
	}
	const FVector2D Way = SimDir.IsNearlyZero() ? FVector2D(Facing.Vector().X, Facing.Vector().Y) : SimDir.GetSafeNormal();
	const float X = static_cast<float>(A.X + Way.X * Along / 100.0f);
	const float Y = static_cast<float>(A.Y + Way.Y * Along / 100.0f);
	const FVector Wanted = SimWorld(X, Y, static_cast<float>(A.Z) + Up / 100.0f);
	const FVector Off = Wanted - GetActorLocation();
	// A gap bigger than a few metres is not a warp but a jump the sim made (a load, a teleport): not drawn as one.
	TraverseOffset = Off.SizeSquared() < FMath::Square(400.0) ? Facing.UnrotateVector(Off) : FVector::ZeroVector;
	// A landing (a roll, a crouch): the sample's landing clips play their root as authored, and it says nothing about
	// where the body is (PC smoke 2026-11-29: started at the touch-down the roll drew the hips 1.3 m back and 1.4 m up).
	// The body is placed from the pose itself once it is worked out (RefreshTraverseSetBack); till then last frame's.
	if (T.kind == TraverseKind::Land)
	{
		TraverseOffset = TraverseLandOffset;
	}
}

namespace
{
	/** Where "Climbing To Top" is cut: its last part is the body settling where it stands (looked at on the PC). */
	constexpr float PawnClimbTopEnd = 0.9f;
	/** How far the drawn hand (its wrist bone) and foot (its ankle, or the ball of the foot) stand off the face they touch,
	 *  cm for a 1.8 m body: the palm and the toes are on the wall, not the joints. */
	constexpr float PawnClimbHandOff = 8.0f;
	constexpr float PawnClimbAnkleOff = 13.0f;
	constexpr float PawnClimbBallOff = 4.0f;
}

bool ASimPawnActor::UpdateWallClimb(const USimSubsystem& Bridge, const colony::TraverseView& T, float Time)
{
	USimPawnAnimInstance* Anim = GetAnim();
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Anim || !Sim)
	{
		return false;
	}
	// The clips: Mixamo's "Climbing Up Wall" (art step mixamo-climb) and "Climbing To Top" (mixamo-motions), made to follow
	// each other. Either missing: the old clips (GASP's ledge climb) play instead.
	if (!bTraverseLoopTried)
	{
		bTraverseLoopTried = true;
		TraverseLoopClip = LoadObject<UAnimSequence>(nullptr, PawnTraverseLoopPath);
		const USkeleton* Skeleton = TraverseLoopClip ? TraverseLoopClip->GetSkeleton() : nullptr;
		TraverseLoopPelvis = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(TEXT("pelvis"))) : INDEX_NONE;
		if (TraverseLoopPelvis != INDEX_NONE && TraverseLoopClip->GetPlayLength() > 0.1f)
		{
			TraverseLoopPelvisStart = PawnMotionBoneAt(*TraverseLoopClip, TraverseLoopPelvis, 0.0);
			TraverseLoopRise = static_cast<float>(PawnMotionBoneAt(*TraverseLoopClip, TraverseLoopPelvis, TraverseLoopClip->GetPlayLength()).Z - TraverseLoopPelvisStart.Z);
		}
		if (!TraverseLoopClip)
		{
			UE_LOG(LogTemp, Warning, TEXT("Parkour: no hand-over-hand clip at %s (art step mixamo-climb)"), PawnTraverseLoopPath);
		}
	}
	if (!bClimbTopTried)
	{
		bClimbTopTried = true;
		ClimbTopClip = PawnMixamoClip(TEXT("Traversal"), TEXT("ClimbingToTop"));
	}
	if (!TraverseLoopClip || !ClimbTopClip || TraverseLoopPelvis == INDEX_NONE || TraverseLoopRise < 20.0f)
	{
		return false;
	}
	const float Height = GetBodyScale();
	// How far the hips rise in one hand-over-hand cycle, for this body.
	const float CycleCm = static_cast<float>(PawnMixamoHipsTravel(*TraverseLoopClip, TraverseLoopClip->GetPlayLength()).Z) * Height;
	if (CycleCm < 20.0f)
	{
		return false;
	}
	bClimbMixamoShown = true;
	constexpr float LastStep = 1.0f / static_cast<float>(colony::kStepsPerRealSecondAt1x);
	const float PullAt = T.catchSeconds + T.loopSeconds;
	const float EndAt = FMath::Max(T.seconds - LastStep, PullAt + 0.01f);

	// ---- Which part: 0 reaching up to the face, 1 hand over hand, 2 over the top ----
	const int32 Part = Time < T.catchSeconds ? 0 : (Time < PullAt && T.loopSeconds > 0.0f ? 1 : 2);
	UAnimSequence* Want = Part == 2 ? ClimbTopClip.Get() : TraverseLoopClip.Get();
	const bool bNewPart = Part != TraversePart;
	const bool bFirst = TraversePart < 0;
	if (bNewPart)
	{
		if (bFirst || Want != ClimbShownClip || !TraverseMontage.IsValid())
		{
			// From the walk into the climbing pose over the reach (at most a third of a second); between clips a short blend.
			PlayTraverseClip(Want, bFirst ? FMath::Clamp(T.catchSeconds * 0.5f, 0.12f, 0.35f) : PawnTraversePartBlend, 1);
			ClimbShownClip = Want;
		}
		TraversePart = Part;
		if (bFirst)
		{
			ClimbCarry = FVector::ZeroVector;
			ClimbFaceMove = 0.0f;
			ClimbShownTime = Time;
		}
	}
	if (!TraverseMontage.IsValid() || !ClimbShownClip)
	{
		TraverseOffset = FVector::ZeroVector;
		return true;
	}
	const UAnimSequence& Clip = *ClimbShownClip;
	const float Length = Clip.GetPlayLength();

	// ---- The clip's moment: held at the sim's, as every move is ----
	const float LoopRiseCm = static_cast<float>(T.pullZ - T.catchZ) * 100.0f;
	const int32 Cycles = FMath::Max(1, FMath::RoundToInt32(LoopRiseCm / FMath::Max(CycleCm, 10.0f)));
	float ClipTime = 0.0f;
	int32 CyclesDone = 0;
	float U = 0.0f;
	if (Part == 1)
	{
		// Whole cycles over the climb (the sim makes the climb about that), each hold kept by the hands and feet.
		const float Done = FMath::Clamp((Time - T.catchSeconds) / FMath::Max(T.loopSeconds, 0.01f), 0.0f, 1.0f) * static_cast<float>(Cycles);
		CyclesDone = FMath::FloorToInt32(Done);
		ClipTime = (Done - static_cast<float>(CyclesDone)) * Length;
		if (CyclesDone >= Cycles)
		{
			CyclesDone = Cycles - 1;  // the last cycle's end, not the next one's start
			ClipTime = Length - 0.001f;
		}
	}
	else if (Part == 2)
	{
		U = FMath::Clamp((Time - PullAt) / (EndAt - PullAt), 0.0f, 1.0f);
		ClipTime = U * Length * PawnClimbTopEnd;
	}
	Anim->Montage_SetPlayRate(TraverseMontage.Get(), 0.0f);
	Anim->Montage_SetPosition(TraverseMontage.Get(), FMath::Clamp(ClipTime, 0.0f, Length - 0.001f));

	// ---- Where the mesh's root goes (world, cm) ----
	const auto SimWorld = [&Bridge, Sim](float X, float Y, float Z)
	{
		return Bridge.SimToWorld(X, Y, 0) + FVector(0.0, 0.0, (Z - Sim->map().heightAt(X, Y, 0)) * 100.0);
	};
	const FVector Actor = GetActorLocation();
	const FVector Start = SimWorld(T.x0, T.y0, T.z0);
	const FVector End = SimWorld(T.x1, T.y1, T.z1);
	const FVector Catch = SimWorld(T.catchX, T.catchY, T.catchZ);
	const FVector Pull = SimWorld(T.pullX, T.pullY, T.pullZ);
	FVector2D Fwd2 = FVector2D(End.X - Start.X, End.Y - Start.Y).GetSafeNormal();
	if (Fwd2.IsNearlyZero())
	{
		Fwd2 = FVector2D(GetActorForwardVector().X, GetActorForwardVector().Y).GetSafeNormal();
	}
	const FVector Fwd(Fwd2.X, Fwd2.Y, 0.0);
	const FVector Right(-Fwd2.Y, Fwd2.X, 0.0);
	const auto ToWorld = [&Fwd, &Right](const FVector& A) { return Fwd * A.X + Right * A.Y + FVector(0.0, 0.0, A.Z); };
	// The face: the body's middle stands faceGapM off it while it climbs (Parkour.cpp traversePoint).
	const FVector Face = Catch + Fwd * (Sim->parkour().rules().faceGapM * 100.0f);
	const float EdgeZ = static_cast<float>(SimWorld(T.catchX, T.catchY, T.topZ).Z);
	const FVector Hips = PawnMixamoHipsTravel(Clip, ClipTime) * Height;  // actor frame: across over the root, up since frame 0
	FVector MeshRoot = Actor;
	if (Part == 0)
	{
		// Walking the last of the way and reaching up: the sim carries the body, the hips kept over it.
		MeshRoot = Actor + ToWorld(FVector(-Hips.X, -Hips.Y, 0.0));
	}
	else if (Part == 1)
	{
		// Hand over hand: the hips rise as the clip's do (its pulls and its pauses, not a slide), scaled so the whole
		// cycles make exactly the sim's climb, from where the climb began. Across, the hips stay on the sim's line.
		const float Scale = LoopRiseCm / FMath::Max(static_cast<float>(Cycles) * CycleCm, 1.0f);
		const float Risen = (static_cast<float>(CyclesDone) * CycleCm + static_cast<float>(Hips.Z)) * Scale;
		MeshRoot = FVector(Actor.X, Actor.Y, Catch.Z) + ToWorld(FVector(-Hips.X, -Hips.Y, Risen - Hips.Z));
	}
	else
	{
		// Over the top: the clip's own heave lifts the body (its timing, not the sim's eased path: no slide up), placed by
		// its ends, the hands on the edge as it starts and the feet on the top as it ends, the difference eased in between.
		// Across, the sim carries the body over the edge with the hips kept over it.
		const float HandsStart = PawnMixamoLimbZ(Clip, 0.0, true) * Height;
		const float FeetEnd = PawnMixamoLimbZ(Clip, Length * PawnClimbTopEnd, false) * Height;
		const float StartZ = (EdgeZ - static_cast<float>(Pull.Z)) - HandsStart;          // the sim's feet hang under the edge here
		const float EndZ = static_cast<float>(End.Z - Pull.Z) - FeetEnd;                   // and stand on the top here
		const float S = U * U * (3.0f - 2.0f * U);
		MeshRoot = Actor + ToWorld(FVector(-Hips.X, -Hips.Y, 0.0));
		MeshRoot.Z = Pull.Z + FMath::Lerp(StartZ, EndZ, S);
	}

	// ---- Hands and feet on the face, never in it ----
	// Each of them as this frame draws them (the clip's pose at its moment, for this body); the one furthest into the wall
	// decides: on the climb it is put on the face (the climber holds on), reaching up and going over the top only kept out
	// of it. Over the top only what is still below the edge counts (the hands are on the top by then).
	const USkeleton* Skeleton = Clip.GetSkeleton();
	float Deepest = -1.0e6f;
	if (Skeleton)
	{
		const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
		const int32 BallL = Ref.FindBoneIndex(FName(TEXT("ball_l")));
		const int32 BallR = Ref.FindBoneIndex(FName(TEXT("ball_r")));
		struct FLimb { const TCHAR* Bone; float Off; };
		const FLimb Limbs[4] = {
			{TEXT("hand_l"), PawnClimbHandOff}, {TEXT("hand_r"), PawnClimbHandOff},
			{BallL != INDEX_NONE ? TEXT("ball_l") : TEXT("foot_l"), BallL != INDEX_NONE ? PawnClimbBallOff : PawnClimbAnkleOff},
			{BallR != INDEX_NONE ? TEXT("ball_r") : TEXT("foot_r"), BallR != INDEX_NONE ? PawnClimbBallOff : PawnClimbAnkleOff}};
		for (const FLimb& Limb : Limbs)
		{
			const int32 Bone = Ref.FindBoneIndex(FName(Limb.Bone));
			if (Bone == INDEX_NONE)
			{
				continue;
			}
			const FVector B = PawnTraverseDrawnBone(Clip, Bone, ClipTime);
			const FVector LimbAt = MeshRoot + ToWorld(FVector(B.Y, -B.X, B.Z) * Height);
			if (Part == 2 && LimbAt.Z > EdgeZ - 5.0)
			{
				continue;
			}
			Deepest = FMath::Max(Deepest, static_cast<float>(FVector::DotProduct(LimbAt - Face, Fwd)) + Limb.Off * Height);
		}
	}
	const UWorld* World = GetWorld();
	// How long the climb itself went on since it was last drawn: after a hitch the sim catches up several steps in one
	// short frame, and corrections eased by that frame's length lagged behind the body (a foot 9 cm in the wall, PC test
	// of PR 727, 2026-12-24).
	const float FrameSeconds = FMath::Max(World ? Rim3DSlowTime::BodySeconds(World, Thing, World->GetDeltaSeconds()) : 0.0f, Time - ClimbShownTime);
	ClimbShownTime = Time;
	{
		const float Target = Deepest > -1.0e5f ? FMath::Clamp(Part == 1 ? -Deepest : FMath::Min(0.0f, -Deepest), -40.0f, 40.0f) : 0.0f;
		if (Part != 2)
		{
			ClimbFaceMove = Target;  // reaching up and hand over hand: kept off the face exactly
		}
		else
		{
			// Over the top the limb that decides changes (a foot comes up over the edge and stops counting:
			// PC smoke 2026-12-09, the hips snapped 30-40 cm in one frame late in the pull-up), so the correction is eased:
			// out of the face quickly, back towards it slowly.
			const float Tau = Target < ClimbFaceMove ? 0.06f : 0.2f;
			ClimbFaceMove += (Target - ClimbFaceMove) * (1.0f - FMath::Exp(-FrameSeconds / Tau));
		}
		MeshRoot += Fwd * ClimbFaceMove;
		if (Deepest > -1.0e5f)
		{
			WallClimbMaxInside = FMath::Max(WallClimbMaxInside, Deepest + ClimbFaceMove);
		}
	}
	++WallClimbFrames;

	// ---- The offset, with what the last part left eased out (no pop where one clip hands over to the next) ----
	const FVector Raw = GetActorRotation().UnrotateVector(MeshRoot - Actor);
	if (bNewPart && !bFirst)
	{
		ClimbCarry = TraverseOffset - Raw;
	}
	ClimbCarry *= FMath::Exp(-FrameSeconds / 0.15f);
	TraverseOffset = Raw + ClimbCarry;
	if (TraverseOffset.SizeSquared() > FMath::Square(400.0))
	{
		TraverseOffset = FVector::ZeroVector;  // a gap of metres is the sim's jump (a load), not a climb to draw
	}
	return true;
}

namespace
{
	/** The clips by what is climbed: on, off, and the side of the mount they were made on (1 its left, -1 its right); the
	 *  other side has the mirrored clip (tools/mocap/mirror_clip.py). A horse without its own clips borrows the quad's.
	 *  OnFrom to OnTo and OffFrom to OffTo: the part of the clip that is the climb itself, without the walk up to it. */
	struct FRideClimbSet { const TCHAR* On; const TCHAR* Off; int8 Side; double OnFrom; double OnTo; double OffFrom; double OffTo; };
	constexpr FRideClimbSet RideClimbHorse = {TEXT("MountHorse"), TEXT("DismountHorse"), 1, 0.30, 0.93, 0.36, 0.96};
	constexpr FRideClimbSet RideClimbQuad = {TEXT("MountQuad"), TEXT("DismountQuad"), -1, 0.15, 1.0, 0.0, 1.0};
	constexpr FRideClimbSet RideClimbBike = {TEXT("MountBike"), TEXT("DismountBike"), -1, 0.25, 1.0, 0.25, 1.0};
	constexpr FRideClimbSet RideClimbCar = {TEXT("EnterBuggy"), TEXT("ExitBuggy"), -1, 0.15, 1.0, 0.0, 1.0};
	constexpr float RideClimbBlendIn = 0.15f;
	constexpr float RideClimbBlendOut = 0.25f;
	constexpr double RideClimbTallCm = 190.0;  // a seat higher than this is climbed to first (its foot loops, its rope ladder)

	UAnimSequence* RideClimbLoad(const FRideClimbSet& Set, bool bOn, int32 MountSide)
	{
		const FString Name = FString(bOn ? Set.On : Set.Off) + (MountSide == Set.Side ? TEXT("") : TEXT("Mirror"));
		static TMap<FString, TWeakObjectPtr<UAnimSequence>> Known;
		static TSet<FString> Missing;
		if (const TWeakObjectPtr<UAnimSequence>* Found = Known.Find(Name); Found && Found->IsValid())
		{
			return Found->Get();
		}
		if (Missing.Contains(Name))
		{
			return nullptr;
		}
		const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/%s/A_%s.A_%s"), *Name, *Name, *Name);
		UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Clip)
		{
			Missing.Add(Name);
			UE_LOG(LogTemp, Warning, TEXT("Riding: no clip at %s (assets/animations.json)"), *Path);
			return nullptr;
		}
		Known.Add(Name, Clip);
		return Clip;
	}

	/** A bone of the clip at Time in the actor's frame (forward X, right Y, up Z; cm over its root). */
	FVector RideClimbBone(const UAnimSequence& Clip, const TCHAR* Bone, double Time)
	{
		const USkeleton* Skeleton = Clip.GetSkeleton();
		const int32 Index = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(FName(Bone)) : INDEX_NONE;
		if (Index == INDEX_NONE)
		{
			return FVector::ZeroVector;
		}
		const FVector T = PawnTraverseDrawnBone(Clip, Index, FMath::Clamp(Time, 0.0, static_cast<double>(Clip.GetPlayLength())));
		return FVector(T.Y, -T.X, T.Z);
	}

	/** The way the clip's hips face at Time, degrees from the way the actor does. */
	double RideClimbHipYaw(const UAnimSequence& Clip, double Time)
	{
		const FVector Across = RideClimbBone(Clip, TEXT("thigh_r"), Time) - RideClimbBone(Clip, TEXT("thigh_l"), Time);
		return Across.Size2D() > 1.0 ? FMath::RadiansToDegrees(FMath::Atan2(-Across.X, Across.Y)) : 0.0;
	}

	double RideClimbEase(double From, double To, double At) { return FMath::SmoothStep(From, To, At); }
}

void ASimPawnActor::PlayRideClimbClip(UAnimSequence* Clip)
{
	USimPawnAnimInstance* Anim = GetAnim();
	if (!Anim || !Clip || (Clip == RideClimbClip && RideClimbMontage.IsValid()))
	{
		return;
	}
	if (RideClimbMontage.IsValid())
	{
		Anim->Montage_Stop(RideClimbBlendIn, RideClimbMontage.Get());
	}
	RideClimbClip = Clip;
	RideClimbMontage = Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, RideClimbBlendIn, RideClimbBlendOut, 1.0f, 1000);
	ActionEndSeconds = 0.0;
}

bool ASimPawnActor::UpdateRideClimb(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Location,
	const FTransform& SeatFrame, const FVector& SeatHip, const FVector& SeatFoot, FVector& OutAt, float& OutYaw, float& OutSeated)
{
	USimPawnAnimInstance* Anim = GetAnim();
	const colony::Sim* Sim = Bridge.GetSim();
	UAnimSequence* Main = nullptr;
	const FRideClimbSet* Set = &RideClimbHorse;
	const bool bOn = Now.climbing > 0;
	const bool bBeast = Now.mount != colony::kNoEntity || Now.climbMount != colony::kNoEntity;
	if (Now.climbing != 0 && Anim && Sim)
	{
		if (bBeast)
		{
			Main = RideClimbLoad(RideClimbHorse, bOn, Now.climbSide);
			if (!Main)
			{
				Set = &RideClimbQuad;
				Main = RideClimbLoad(*Set, bOn, Now.climbSide);
			}
		}
		else
		{
			const colony::Aircraft* Machine = Sim->aircraft().find(bOn ? Now.riding : Now.climbCraft);
			const colony::AircraftSpec* Spec = Machine ? Sim->aircraft().spec(Machine->def) : nullptr;
			Set = Spec && Spec->lean ? &RideClimbBike : &RideClimbCar;
			Main = RideClimbLoad(*Set, bOn, Now.climbSide);
		}
	}
	if (!Main)
	{
		// Not climbing (any more): the clip fades out, and what its hips stood off its root with it.
		RideClimbShown = 0;
		OutAt = Location;
		OutSeated = 1.0f;
		if (RideClimbMontage.IsValid())
		{
			const FAnimMontageInstance* Fading = Anim ? PawnMontageShown(Anim, RideClimbMontage) : nullptr;
			if (Fading && RideClimbClip)
			{
				Anim->Montage_Stop(RideClimbBlendOut, RideClimbMontage.Get());
				RideClimbClip = nullptr;
			}
			if (!Fading || Fading->GetWeight() < 0.01f)
			{
				RideClimbMontage.Reset();
				RideClimbClip = nullptr;
			}
			else
			{
				OutAt = Location - RideClimbHips * Fading->GetWeight();
			}
		}
		return false;
	}
	if (RideClimbShown != Now.climbing)
	{
		RideClimbShown = Now.climbing;
		RideClimbYaw = DrawnYaw;
		++RideClimbsPlayed;
	}
	double Share = Now.climbShare;
	if (Before && Before->climbing == Now.climbing)
	{
		Share = FMath::Lerp(static_cast<double>(Before->climbShare), Share, static_cast<double>(Bridge.GetBlendAlpha()));
	}
	const double Height = GetBodyScale();
	const double Length = Main->GetPlayLength();
	const double ClipStart = (bOn ? Set->OnFrom : Set->OffFrom) * Length;
	const double ClipEnd = (bOn ? Set->OnTo : Set->OffTo) * Length;
	const double SeatYaw = SeatFrame.Rotator().Yaw;
	const FVector Ahead = FRotator(0.0, SeatYaw, 0.0).Vector();
	const FVector OutTo = FVector(-Ahead.Y, Ahead.X, 0.0) * -static_cast<double>(Now.climbSide);  // from the mount to where it climbs
	const FVector Ground = bOn ? Bridge.SimToWorld(Now.climbFromX, Now.climbFromY, 0) : Location;
	const FVector Hips = SeatHip + FVector(0.0, 0.0, 10.0 * Height);  // the hip joints over a saddle's top (FMakeHumanSeatNode)

	// A tall mount is climbed first, hand over hand up its side; the clip then goes from there.
	if (!TraverseLoopClip)
	{
		TraverseLoopClip = LoadObject<UAnimSequence>(nullptr, PawnTraverseLoopPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	const double SeatUpCm = SeatHip.Z - Ground.Z;
	const double Sat = RideClimbBone(*Main, TEXT("pelvis"), bOn ? ClipEnd : ClipStart).Z * Height;
	const double Rise = bBeast && SeatUpCm > RideClimbTallCm && TraverseLoopClip ? FMath::Max(0.0, Hips.Z - Ground.Z - Sat - 30.0) : 0.0;
	const double Part = Rise > 0.0 ? FMath::Clamp(Rise / (Rise + 120.0), 0.2, 0.6) : 0.0;
	FVector Spot = Ground;
	if (Rise > 0.0)
	{
		const double Wide = FMath::Abs(FVector::DotProduct(SeatFoot - SeatHip, FVector(-Ahead.Y, Ahead.X, 0.0)));
		Spot = SeatHip + OutTo * (Wide + 25.0) - Ahead * (SeatUpCm > 280.0 ? 40.0 : 0.0);  // an elephant's ladder hangs behind its saddle
		Spot.Z = Ground.Z;
	}
	const double FaceMount = SeatYaw + 90.0 * Now.climbSide;

	const bool bUp = Part > 0.0 && (bOn ? Share < Part : Share > 1.0 - Part);
	double ClipTime = 0.0;
	double YawNow = 0.0;
	FVector Stand = Ground;  // where the clip's root is, its hips' own way included
	if (bUp)
	{
		// On the ladder: 0 at its foot, 1 at the top.
		const double Up = bOn ? FMath::Clamp((Share / Part - 0.15) / 0.85, 0.0, 1.0) : FMath::Clamp(1.0 - (Share - (1.0 - Part)) / Part / 0.85, 0.0, 1.0);
		const double Walk = bOn ? RideClimbEase(0.0, 0.2, Share / Part) : 1.0 - RideClimbEase(0.85, 1.0, (Share - (1.0 - Part)) / Part);
		const double Cycle = TraverseLoopClip->GetPlayLength();
		const double Low = RideClimbBone(*TraverseLoopClip, TEXT("pelvis"), 0.0).Z;
		const double PerCycle = FMath::Max(20.0, (RideClimbBone(*TraverseLoopClip, TEXT("pelvis"), Cycle).Z - Low) * Height);
		ClipTime = FMath::Fmod(Rise * Up / PerCycle, 1.0) * Cycle;
		const FVector H = RideClimbBone(*TraverseLoopClip, TEXT("pelvis"), ClipTime);
		YawNow = bOn ? RideClimbYaw + FMath::FindDeltaAngleDegrees(static_cast<double>(RideClimbYaw), FaceMount) * Walk : FaceMount;
		RideClimbHips = FRotator(0.0, YawNow, 0.0).RotateVector(FVector(H.X, H.Y, 0.0)) * Height;
		Stand = FMath::Lerp(Ground, Spot, Walk) + FVector(0.0, 0.0, Rise * Up - (H.Z - Low) * Height);
		OutSeated = 0.0f;
		PlayRideClimbClip(TraverseLoopClip);
	}
	else
	{
		const double U = FMath::Clamp(bOn ? (Share - Part) / (1.0 - Part) : Share / (1.0 - Part), 0.0, 1.0);
		const double From = bOn && Rise > 0.0 ? FMath::Lerp(ClipStart, ClipEnd, 0.4) : ClipStart;
		const double To = !bOn && Rise > 0.0 ? FMath::Lerp(ClipStart, ClipEnd, 0.7) : ClipEnd;
		ClipTime = FMath::Lerp(From, To, U);
		const double ClipYaw = SeatYaw - RideClimbHipYaw(*Main, bOn ? ClipEnd : ClipStart);
		const FRotator Turn(0.0, ClipYaw, 0.0);
		const auto HipsAt = [&](double Time) { return Turn.RotateVector(RideClimbBone(*Main, TEXT("pelvis"), Time)) * Height; };
		// The clip as it is from (or to) where the body stands, then as far as it misses the seat, eased in over its middle.
		const FVector Foot = Spot + FVector(0.0, 0.0, Rise);
		const FVector Stood = HipsAt(bOn ? From : To);
		const FVector ClipRoot(Foot.X - Stood.X, Foot.Y - Stood.Y, Foot.Z);
		const FVector Misses = Hips - (ClipRoot + HipsAt(bOn ? ClipEnd : ClipStart));
		const double Flat = bOn ? RideClimbEase(0.0, 0.8, U) : 1.0 - RideClimbEase(0.15, 0.95, U);
		const double Tall = bOn ? RideClimbEase(0.3, 0.85, U) : 1.0 - RideClimbEase(0.1, 0.65, U);
		const FVector H = HipsAt(ClipTime);
		RideClimbHips = FVector(H.X, H.Y, 0.0);
		Stand = ClipRoot + FVector(Misses.X * Flat + H.X, Misses.Y * Flat + H.Y, Misses.Z * Tall);
		YawNow = ClipYaw;
		if (bOn)
		{
			const double First = Rise > 0.0 ? FaceMount : static_cast<double>(RideClimbYaw);
			YawNow = First + FMath::FindDeltaAngleDegrees(First, ClipYaw) * RideClimbEase(0.0, 0.15, U);
			YawNow += FMath::FindDeltaAngleDegrees(YawNow, SeatYaw) * RideClimbEase(0.85, 1.0, U);
		}
		else if (Rise > 0.0)
		{
			YawNow += FMath::FindDeltaAngleDegrees(YawNow, FaceMount) * RideClimbEase(0.8, 1.0, U);
		}
		OutSeated = static_cast<float>(bOn ? RideClimbEase(0.8, 1.0, U) : 1.0 - RideClimbEase(0.0, 0.2, U));
		PlayRideClimbClip(Main);
	}
	float Weight = 0.0f;
	if (RideClimbMontage.IsValid())
	{
		Anim->Montage_SetPlayRate(RideClimbMontage.Get(), 0.0f);
		Anim->Montage_SetPosition(RideClimbMontage.Get(), static_cast<float>(FMath::Min(ClipTime, RideClimbClip->GetPlayLength() - 0.001)));
		const FAnimMontageInstance* Shown = PawnMontageShown(Anim, RideClimbMontage);
		Weight = Shown ? Shown->GetWeight() : 0.0f;
	}
	OutAt = Stand - RideClimbHips * Weight;  // the clip draws its hips that far off the root
	OutYaw = static_cast<float>(FRotator::NormalizeAxis(YawNow));
	return true;
}

void ASimPawnActor::UpdateMoreMoves(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	USimPawnAnimInstance* Anim = GetAnim();
	UAnimSequence* Want = nullptr;
	float SpeedCm = 0.0f;        // how fast the sim moves the body along the clip's way (cm per game second), 0 still
	bool bVertical = false;      // the clip's way is up (a ladder), else along the ground
	bool bReverse = false;       // played backwards (down a ladder)
	float HoldShare = -1.0f;     // held at this share of the clip (0 to 1) instead of looping
	bool bEveryday = false;      // an everyday motion: a clip that stays put (a dance, a talk) keeps its own steps
	const bool bBusy = !Anim || bRagdoll || Now.dead || bBedApproach || Now.motionPush || Now.motionClip.valid() || Now.traverse.kind != colony::TraverseKind::None || Now.wallClimb ||
		Now.rollPhase != 0;
	// Everyday life from motion capture first (docs/design/mocap-clips.md); without one, the older motions below.
	const bool bMotionFree = !bBusy && !Now.hang.on && !Now.gliding.on && !Now.levitation.on && Now.climb <= 0.0f && !(Now.onPole && Now.poleMove != 0) && !Now.cover.on && !Now.downed && (!Now.drafted || Now.sheltering || Now.swimming || Now.terror.on) && (Now.stunnedFor <= 0 || Now.terror.cowers) &&
		(!Now.lovin || Now.posture == colony::PawnPosture::Lie) && !Now.felling;
	UpdateLoadCue(Bridge, Now, GameDelta, bMotionFree && !Now.swimming && !Now.drafted && Now.riding == 0);
	if (UpdateMotionCue(Bridge, Now, GameDelta, bMotionFree))
	{
		return;
	}
	const bool bFromMotion = MotionShown != 0 && MoveLoopMontage.IsValid();
	MotionShown = 0;
	if (!bBusy)
	{
		const colony::HangView& H = Now.hang;
		const colony::CoverView& C = Now.cover;
		if (Now.gliding.on)
		{
			// Under a glider: the free hang, its hands brought onto the bar (HoldGlider). Jumping off: the walk or the fall.
			Want = Now.gliding.open > 0.0f ? PawnMixamoClip(TEXT("Traversal"), TEXT("HangingIdle")) : nullptr;
		}
		else if (H.on)
		{
			// Hanging from an edge: braced (feet on the face) or free (legs down); shimmying along it at the sim's pace.
			if (H.freeHang)
			{
				Want = PawnMixamoClip(TEXT("Traversal"), TEXT("HangingIdle"));
			}
			else if (FMath::Abs(H.shimmy) > 0.02f)
			{
				Want = PawnMixamoClip(TEXT("Traversal"), H.shimmy > 0.0f ? TEXT("RightShimmy") : TEXT("LeftShimmy"));
				SpeedCm = FMath::Abs(H.shimmy) * 100.0f;
			}
			else
			{
				Want = PawnMixamoClip(TEXT("Traversal"), TEXT("BracedHang"));
			}
		}
		else if (Now.onPole && Now.poleMove != 0)
		{
			// Up or down a power pole's rungs or a ladder leant on it (power-wires.md), at the pace the sim climbs; off in a
			// hurry (an alarm, an order) it slides: hands and feet round it, still.
			Want = PawnMixamoClip(TEXT("Traversal"), TEXT("ClimbingLadder"));
			bVertical = true;
			if (Now.poleMove == 2)
			{
				HoldShare = 0.0f;
			}
			else
			{
				bReverse = Now.poleMove < 0;
				const colony::Sim* PoleSim = Bridge.GetSim();
				SpeedCm = PoleSim ? PoleSim->wires().rules().climbPerStep * colony::kStepsPerRealSecondAt1x * 100.0f : 50.0f;
			}
		}
		else if (Now.climb > 0.0f && Now.ladder)
		{
			// Up or down a ladder: hand over hand, as fast as the sim climbs (backwards going down).
			Want = PawnMixamoClip(TEXT("Traversal"), TEXT("ClimbingLadder"));
			bVertical = true;
			bReverse = !Now.climbUp;
			SpeedCm = 100.0f;  // the ladder's climb (U17): about a metre a second; the rate is matched below to the clip's rise
		}
		else if (Now.climb > 0.0f)
		{
			// Stairs: running up them at a sprint, walking up, or coming down.
			Want = !Now.climbUp ? PawnMixamoClip(TEXT("Traversal"), TEXT("DescendingStairs"))
				: Now.sprinting ? PawnMixamoClip(TEXT("Traversal"), TEXT("RunningUpStairs"))
				: PawnMixamoClip(TEXT("Traversal"), TEXT("WalkingUpTheStairs"));
			SpeedCm = Now.sprinting ? 450.0f : 150.0f;
		}
		else if (C.on && C.peek == 0 && C.peekShare < 0.5f)
		{
			// In cover, tucked in: stepping into it, then still against it or edging along it (leaning out to aim is the
			// usual aiming pose, the sim moves the body out round the side).
			if (C.entering < 1.0f)
			{
				Want = C.low ? PawnMixamoClip(TEXT("Cover"), TEXT("StandToCover")) : PawnMixamoClip(TEXT("ActionAdventure"), TEXT("ActionAdventureStandToCover"));
				HoldShare = C.entering;
			}
			else if (FMath::Abs(C.slide) > 0.05f)
			{
				Want = C.low ? PawnMixamoClip(TEXT("ActionAdventure"), C.slide > 0.0f ? TEXT("ActionAdventureCrouchedSneakingRight") : TEXT("ActionAdventureCrouchedSneakingLeft"))
					: PawnMixamoClip(TEXT("ActionAdventure"), C.slide > 0.0f ? TEXT("ActionAdventureRightCoverSneak") : TEXT("ActionAdventureLeftCoverSneak"));
				SpeedCm = FMath::Abs(C.slide) * 100.0f;
			}
			else if (C.low)
			{
				Want = PawnMixamoClip(TEXT("Cover"), TEXT("CoverIdle"));
			}
			else
			{
				// Back to the wall, still: the step into cover's last moment, held.
				Want = PawnMixamoClip(TEXT("ActionAdventure"), TEXT("ActionAdventureStandToCover"));
				HoldShare = 1.0f;
			}
		}
		else if (!C.on && !Now.downed && ((!Now.drafted && !Now.felling) || !SceneGesture.IsNone()))
		{
			Want = PickEverydayMotion(Bridge, Now, SpeedCm);
			bEveryday = true;
		}
	}
	if (!Want || Want->GetPlayLength() <= 0.05f)
	{
		if (Anim && MoveLoopMontage.IsValid())
		{
			Anim->Montage_Stop(bFromMotion ? MoveLoopBlendOut : 0.25f, MoveLoopMontage.Get());
			MoveLoopFadeMontage = MoveLoopMontage;
			MoveLoopFadeFull = MoveLoopFull;
			MoveLoopFadePlace = MoveLoopPlace;
			bMoveLoopFadePlaced = bMoveLoopPlaced;
		}
		MoveLoopMontage.Reset();
		MoveLoopClip = nullptr;
		MoveLoopFull = FVector::ZeroVector;
		MoveLoopOffset = MoveLoopFadeOffsetNow();
		return;
	}
	const bool bHold = HoldShare >= 0.0f;
	if (Want != MoveLoopClip || bHold != bMoveLoopHeld || !MoveLoopMontage.IsValid() || !Anim->Montage_IsPlaying(MoveLoopMontage.Get()))
	{
		const bool bFrom = MoveLoopMontage.IsValid();
		if (bFrom)
		{
			MoveLoopFadeMontage = MoveLoopMontage;  // the last clip's travel fades out with it, under the new one's
			MoveLoopFadeFull = MoveLoopFull;
			MoveLoopFadePlace = MoveLoopPlace;
			bMoveLoopFadePlaced = bMoveLoopPlaced;
		}
		MoveLoopClip = Want;
		bMoveLoopHeld = bHold;
		MoveLoopMontage = Anim->PlaySlotAnimationAsDynamicMontage(Want, FAnimSlotGroup::DefaultSlotName, bFromMotion ? MoveLoopBlendOut : (bFrom ? 0.2f : 0.25f), 0.25f, 1.0f, bHold ? 1 : 100000);
		MoveLoopTime = bReverse ? Want->GetPlayLength() * 0.999f : 0.0f;
		ActionEndSeconds = 0.0;
	}
	if (!MoveLoopMontage.IsValid())
	{
		MoveLoopFull = FVector::ZeroVector;
		MoveLoopOffset = MoveLoopFadeOffsetNow();
		return;
	}
	const float Length = Want->GetPlayLength();
	const float Height = GetBodyScale();
	if (bHold)
	{
		Anim->Montage_SetPlayRate(MoveLoopMontage.Get(), 0.0f);
		Anim->Montage_SetPosition(MoveLoopMontage.Get(), FMath::Clamp(HoldShare, 0.0f, 1.0f) * Length * 0.999f);
	}
	else
	{
		// As fast as the body goes: the clip's own pace over one cycle against the sim's (still clips play at their own).
		const FVector Cycle = PawnMixamoHipsTravel(*Want, Length) - PawnMixamoHipsTravel(*Want, 0.0);
		const float ClipCm = static_cast<float>(bVertical ? FMath::Abs(Cycle.Z) : FVector2D(Cycle.X, Cycle.Y).Size()) * Height;
		float Rate = 1.0f;
		if (SpeedCm > 0.0f && ClipCm > 5.0f)
		{
			Rate = FMath::Clamp(SpeedCm / (ClipCm / Length), 0.3f, 3.0f);
		}
		MoveLoopRate = FMath::FInterpTo(MoveLoopRate, Rate, GameDelta, 8.0f);
		// Played on here, not by the montage: set to this frame's moment, the pose and the travel taken out below agree,
		// across the loop's wrap too.
		MoveLoopTime = FMath::Fmod(MoveLoopTime + (bReverse ? -MoveLoopRate : MoveLoopRate) * GameDelta + Length, Length);
		Anim->Montage_SetPlayRate(MoveLoopMontage.Get(), 0.0f);
		Anim->Montage_SetPosition(MoveLoopMontage.Get(), FMath::Min(MoveLoopTime, Length * 0.999f));
	}
	// The hips' travel in this cycle, taken back out: the sim already moves the body (the climb loop's way, parkour.md).
	const FAnimMontageInstance* Shown = PawnMontageShown(Anim, MoveLoopMontage);
	if (Shown)
	{
		const double At = bHold ? FMath::Fmod(static_cast<double>(Shown->GetPosition()) + Length, static_cast<double>(Length))
			: static_cast<double>(FMath::Min(MoveLoopTime, Length * 0.999f));
		const FVector Travel = PawnMixamoHipsTravel(*Want, At);
		// A clip that stays put (a dance, a talk, work, a cough) keeps its own sway and steps: only one that travels (a
		// climb, a shimmy, a walk) has its travel taken out.
		// The standing fidgets (a yawn, a swat at the bugs) are still clips too: their steps never carry the body off.
		const bool bTravels = !bEveryday || SpeedCm > 0.0f || Want->GetPathName().Contains(TEXT("/Mixamo/Idle/"));
		bMoveLoopPlaced = false;
		MoveLoopFull = bTravels ? FVector(-Travel.X, -Travel.Y, (bVertical || Now.climb > 0.0f) ? -Travel.Z : 0.0) * Height : FVector::ZeroVector;
		if (Now.gliding.on && Bridge.GetSim())
		{
			// Its hands at the bar, which is as far over the sim's feet as an edge is.
			MoveLoopFull.Z = Bridge.GetSim()->parkour().rules().hangM * 100.0f - PawnMixamoLimbZ(*Want, At, true) * Height;
		}
		else if (Now.hang.on && Bridge.GetSim())
		{
			// Hanging: the hands on the edge (the sim has the feet hangM under it), whatever height the clip hangs at. By
			// the clip's weight like the rest: the move into the hang (placed by its hands the same way) fades out under
			// it (PC smoke round 7: applied in full at once, while that move's clip still showed, the hips dropped 1 m).
			const float HangCm = Bridge.GetSim()->parkour().rules().hangM * 100.0f;
			MoveLoopFull.Z = HangCm - PawnMixamoLimbZ(*Want, At, true) * Height;
			// And in to the wall (sneed 2026-12-10: "too far off the wall, ensure it makes contact"): the sim keeps the body's
			// middle faceGapM off the face; the clip's front (chest, knees, feet) goes onto it, the hands over the edge's top.
			const float FaceCm = Bridge.GetSim()->parkour().rules().faceGapM * 100.0f;
			MoveLoopFull.X += FMath::Clamp(FaceCm - PawnMixamoBodyFront(*Want, At, Height), -10.0f, 45.0f);
		}
		if (Now.asleep && Now.posture == colony::PawnPosture::Lie && Want->GetPathName().Contains(TEXT("/Mixamo/Sleep/")))
		{
			MoveLoopFull.Z = PawnSleepLiftCm(Bridge, Now);
		}
		MoveLoopOffset = MoveLoopFull * Shown->GetWeight() + MoveLoopFadeOffsetNow();
	}
	else
	{
		MoveLoopFull = FVector::ZeroVector;
		MoveLoopOffset = MoveLoopFadeOffsetNow();
	}
}

FVector ASimPawnActor::MoveLoopFadeOffsetNow()
{
	const FAnimMontageInstance* Fading = MoveLoopFadeMontage.IsValid() && MoveLoopFadeMontage != MoveLoopMontage && !bRagdoll
		? PawnMontageShown(GetAnim(), MoveLoopFadeMontage) : nullptr;
	if (!Fading)
	{
		MoveLoopFadeMontage.Reset();
		return FVector::ZeroVector;
	}
	FVector Full = MoveLoopFadeFull;
	if (bMoveLoopFadePlaced)
	{
		const FVector Flat = GetActorRotation().UnrotateVector(MoveLoopFadePlace);
		Full = FVector(Flat.X, Flat.Y, Full.Z);  // where the bed is, however the body turns away from it
	}
	return Full * Fading->GetWeight();
}

float ASimPawnActor::GetSleepLiftCm(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	return PawnSleepLiftCm(Bridge, Now);
}

UAnimSequence* ASimPawnActor::PickBedPose(const USimSubsystem& Bridge, const colony::ThingView& Now) const
{
	if (Now.job == colony::JobType::BedRest && !Now.asleep)
	{
		return PawnMixamoClip(TEXT("Sick"), Now.pain > 0.3f ? TEXT("LayingSevereCough") : TEXT("LayingMildCough"));
	}
	static const TCHAR* const SleepPoses[] = {TEXT("Sleep01"), TEXT("Sleep02"), TEXT("Sleep03"), TEXT("Sleep04"), TEXT("Sleep05"), TEXT("Sleep06"),
		TEXT("Sleep07"), TEXT("Sleep08"), TEXT("Sleep09"), TEXT("Sleep10"), TEXT("Sleep11"), TEXT("Sleep12")};
	// The night's day: a sleep that runs past midnight keeps the pose it lay down in (the day changes at noon here).
	const uint32 Seed = static_cast<uint32>(Now.id) * 2654435761u;
	const uint32 Day = static_cast<uint32>((Bridge.GetSteps() + colony::kSecondsPerDay / 2) / colony::kSecondsPerDay);
	const uint32 Mix = (Seed ^ (Day * 0x9E3779B9u)) * 2246822519u;
	// Nobody lies on their own wings or tail: on a side or the front, those of the twelve that do.
	static const TCHAR* const OffTheBack[] = {TEXT("Sleep05"), TEXT("Sleep06"), TEXT("Sleep07"), TEXT("Sleep08"), TEXT("Sleep09"), TEXT("Sleep10"), TEXT("Sleep12")};
	if (HarpyWings || bRestTail)
	{
		return PawnMixamoClip(TEXT("Sleep"), OffTheBack[(Mix >> 13) % UE_ARRAY_COUNT(OffTheBack)]);
	}
	return PawnMixamoClip(TEXT("Sleep"), SleepPoses[(Mix >> 13) % UE_ARRAY_COUNT(SleepPoses)]);
}

void ASimPawnActor::UpdateLoadCue(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta, bool bMayPlay)
{
	USimPawnAnimInstance* Anim = GetAnim();
	USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	if (!Anim || !Pawns)
	{
		LoadTrack.reset();
		return;
	}
	const colony::MotionBook& Book = Pawns->GetMotionBook();
	const colony::MotionView* View = PawnMotionView(Bridge, Now);
	const colony::WorkMotion* Wanted = View && bMayPlay ? Book.find(View->def) : nullptr;
	Wanted = Wanted && Wanted->upper ? Wanted : nullptr;
	if (!Wanted && LoadTrack.now().part == colony::MotionTrack::Part::None && !LoadMontage.IsValid())
	{
		return;
	}
	const colony::MotionTrack::Frame Frame = LoadTrack.step(Book, Wanted, colony::MotionSide::Solo, GameDelta, !bMayPlay || Now.fighting, -1.0f, static_cast<uint32>(entt::to_integral(Now.id)) + 1u);
	UAnimSequence* Clip = Frame.part != colony::MotionTrack::Part::None && Frame.take >= 0 ? Pawns->GetMotionClip(Frame.take) : nullptr;
	if (!Clip || Clip->GetPlayLength() <= 0.05f)
	{
		if (LoadMontage.IsValid())
		{
			Anim->Montage_Stop(FMath::Max(Frame.fade, 0.2f), LoadMontage.Get());
			LoadMontage.Reset();
		}
		LoadShown = 0;
		return;
	}
	if (Frame.serial != LoadShown || !LoadMontage.IsValid() || !Anim->Montage_IsPlaying(LoadMontage.Get()))
	{
		// Beside what the legs do, and beside a hit's clip: the slot is the upper body's, and nothing else is stopped for it.
		UAnimMontage* Made = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Clip, USimPawnAnimInstance::UpperBodySlot, FMath::Max(Frame.fade, 0.05f), 0.35f, 1.0f, 100000);
		if (!Made || Anim->Montage_Play(Made, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false) <= 0.0f)
		{
			return;
		}
		if (LoadMontage.IsValid())
		{
			Anim->Montage_Stop(FMath::Max(Frame.fade, 0.05f), LoadMontage.Get());
		}
		LoadMontage = Made;
		LoadShown = Frame.serial;
	}
	Anim->Montage_SetPlayRate(LoadMontage.Get(), 0.0f);
	Anim->Montage_SetPosition(LoadMontage.Get(), FMath::Clamp(Frame.time, 0.0f, Clip->GetPlayLength() * 0.999f));
}

bool ASimPawnActor::IsHitReacting() const
{
	const USimPawnAnimInstance* Anim = GetAnim();
	return Anim && HitMontage.IsValid() && Anim->Montage_IsPlaying(HitMontage.Get());
}

UMakeHumanAnimInstance* ASimPawnActor::GetMakeHumanAnim() const
{
	return MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
}

bool ASimPawnActor::UpdateMotionCue(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta, bool bMayPlay)
{
	USimPawnAnimInstance* Anim = GetAnim();
	USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	if (!Anim || !Pawns)
	{
		MotionTrack.reset();
		return false;
	}
	const colony::MotionBook& Book = Pawns->GetMotionBook();
	const colony::MotionView* View = PawnMotionView(Bridge, Now);
	const colony::WorkMotion* Wanted = View && bMayPlay ? Book.find(View->def) : nullptr;
	if (Wanted && (Wanted->work || Wanted->upper))
	{
		Wanted = nullptr;  // UWorkToolSubsystem's, with the tool in the fist; or a load (UpdateLoadCue)
	}
	// Up and off, called to arms, hurt or thrown: out of the clip by a blend, no getting up played.
	// Not out of a swimming stroke, which moves along and which a drafted body swims too (docs/design/pools.md).
	const bool bSwims = View && ((Now.swimming && Now.swimStroke != 0) || PawnOverPoolEdge(Now));
	PoolHold.Move = colony::SwimStroke::None;
	SwimHipsCm = 0.0f;
	const bool bMustLeave = !bMayPlay || (!bSwims && (GroundSpeed >= PawnActionMaxSpeed || (Now.drafted && !Now.sheltering && !Now.terror.cowers))) || (Now.fighting && !Now.terror.cowers) || Now.motionClip.valid() ||
		WorkLoopClip.IsValid();
	const uint32 Before = MotionTrack.now().serial;
	const colony::MotionTrack::Frame Frame = MotionTrack.step(Book, Wanted, View ? static_cast<colony::MotionSide>(View->side) : colony::MotionSide::Solo,
		GameDelta, bMustLeave, View && Wanted ? View->sync : -1.0f, Now.job == colony::JobType::TownChore ? static_cast<uint32>(entt::to_integral(Now.id)) + 1u : 0u);
	if (Frame.part == colony::MotionTrack::Part::None)
	{
		MoveLoopBlendOut = MotionShown != 0 ? Frame.fade : 0.25f;
		return false;
	}
	const bool bPose = Frame.take < 0;
	UAnimSequence* Clip = bPose ? (Wanted && Wanted->pose ? PickBedPose(Bridge, Now) : nullptr) : Pawns->GetMotionClip(Frame.take);
	if (!Clip || Clip->GetPlayLength() <= 0.05f)
	{
		MoveLoopBlendOut = 0.25f;
		return false;  // not on this machine, or left to the older motions
	}
	const float Length = Clip->GetPlayLength();
	if (Clip != MoveLoopClip || Frame.serial != MotionShown || bMoveLoopHeld || !MoveLoopMontage.IsValid() || !Anim->Montage_IsPlaying(MoveLoopMontage.Get()))
	{
		if (MoveLoopMontage.IsValid())
		{
			MoveLoopFadeMontage = MoveLoopMontage;  // the last clip's place fades out with it, under the new one's
			MoveLoopFadeFull = MoveLoopFull;
			MoveLoopFadePlace = MoveLoopPlace;
			bMoveLoopFadePlaced = bMoveLoopPlaced;
		}
		const float Fade = Frame.serial != MotionShown || Frame.serial != Before ? Frame.fade : 0.2f;
		MoveLoopMontage = Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, FMath::Max(Fade, 0.01f), 0.3f, 1.0f, 100000);
		MoveLoopClip = Clip;
		bMoveLoopHeld = false;
		MotionShown = Frame.serial;
		MoveLoopTime = 0.0f;
		ActionEndSeconds = 0.0;
	}
	if (!MoveLoopMontage.IsValid())
	{
		MoveLoopFull = FVector::ZeroVector;
		MoveLoopOffset = MoveLoopFadeOffsetNow();
		return true;
	}
	// Shown at the track's moment (it follows the game's clock: paused, it holds; at 3x it plays three times as fast).
	MoveLoopTime = bPose ? FMath::Fmod(MoveLoopTime + GameDelta, Length) : FMath::Clamp(Frame.time, 0.0f, Length * 0.999f);
	Anim->Montage_SetPlayRate(MoveLoopMontage.Get(), 0.0f);
	Anim->Montage_SetPosition(MoveLoopMontage.Get(), MoveLoopTime);

	SwimHipsCm = bSwims && !bPose && !PawnOverPoolEdge(Now) ? PawnHipsHeight(*Clip, 0.0) * GetBodyScale() : 0.0f;

	// Where the body goes: the sim's spot for it on the ground, and the hips at the seat's or the mattress's height.
	if (View && View->placed)
	{
		const FVector To = Bridge.SimToWorld(View->x, View->y, Now.level) - Bridge.SimToWorld(Now.x, Now.y, Now.level);
		MoveLoopFull = GetActorRotation().UnrotateVector(FVector(To.X, To.Y, 0.0));
		if (MotionTrack.anchor() == colony::MotionAnchor::Seat)
		{
			MoveLoopFull.X += RestForwardCm;  // room for its tail or wings before the chair's back
		}
		if (const colony::PoolMove* Over = PawnOverPoolEdge(Now) && Wanted && Bridge.GetSim() ? Bridge.GetSim()->pools().moves().of(static_cast<colony::SwimStroke>(Now.swimStroke)) : nullptr)
		{
			MoveLoopFull = PlaceOverPoolEdge(Bridge, Now, *View, *Over, PawnHipsHeight(*Clip, 0.0) * GetBodyScale());
		}
	}
	else if (!Wanted)
	{
		if (bMoveLoopPlaced)
		{
			MoveLoopFull = GetActorRotation().UnrotateVector(MoveLoopPlace);
		}
		MoveLoopFull.Z = 0.0;  // getting up from a chair: stays where it sat, the height follows below
	}
	else
	{
		MoveLoopFull = FVector::ZeroVector;
		bMoveLoopPlaced = false;
	}
	const colony::MotionAnchor Anchor = MotionTrack.anchor();
	if (View && View->placed)
	{
		bMoveLoopPlaced = Anchor != colony::MotionAnchor::Feet && !PawnOverPoolEdge(Now);
		MoveLoopPlace = GetActorRotation().RotateVector(FVector(MoveLoopFull.X, MoveLoopFull.Y, 0.0));
	}
	if (Anchor != colony::MotionAnchor::Feet && View)
	{
		MotionSeatCm = View->seatM * 100.0f;
	}
	if (Anchor != colony::MotionAnchor::Feet && MotionSeatCm > 0.0f)
	{
		const float Height = GetBodyScale();
		if (bPose || Anchor == colony::MotionAnchor::OnBed)
		{
			MoveLoopFull.Z = MotionSeatCm;  // these poses lie on a floor; one who kneels on a bed has the mattress for a floor
		}
		else
		{
			// Low in the clip (sitting, lying): the hips held at the seat's height plus their own thickness. Between that and
			// standing it eases to the clip's own height, so the feet stay on the floor.
			const float Hips = PawnHipsHeight(*Clip, MoveLoopTime) * Height;
			const float Ends[] = {PawnHipsHeight(*Clip, 0.0) * Height, PawnHipsHeight(*Clip, Length) * Height};
			const float Low = FMath::Min(Ends[0], Ends[1]);
			const float High = FMath::Max(Ends[0], Ends[1]);
			const float Up = High - Low > 10.0f ? FMath::Clamp((Hips - Low) / (High - Low), 0.0f, 1.0f) : 0.0f;
			MoveLoopFull.Z = (MotionSeatCm + PawnHipsOverSeatCm * Height - Hips) * (1.0f - Up * Up * (3.0f - 2.0f * Up));
		}
	}
	const FAnimMontageInstance* Shown = PawnMontageShown(Anim, MoveLoopMontage);
	MoveLoopOffset = (Shown ? MoveLoopFull * Shown->GetWeight() : FVector::ZeroVector) + MoveLoopFadeOffsetNow();
	PoolHold.Shown = Shown ? Shown->GetWeight() : 0.0f;
	return true;
}

UAnimSequence* ASimPawnActor::PickEverydayMotion(const USimSubsystem& Bridge, const colony::ThingView& Now, float& SpeedCm) const
{
	using colony::JobType;
	using colony::PawnPosture;
	const uint32 Seed = static_cast<uint32>(Now.id) * 2654435761u;
	const bool bFemale = bHasLooks && Looks.bFemale;
	const bool bStill = GroundSpeed < PawnActionMaxSpeed;
	const auto Pick = [Seed](std::initializer_list<const TCHAR*> Names, uint32 Salt) -> const TCHAR*
	{
		const int32 Count = static_cast<int32>(Names.size());
		return *(Names.begin() + static_cast<int32>(((Seed ^ (Salt * 40503u)) >> 7) % static_cast<uint32>(Count)));
	};
	// Stunned (a power, a shock, electricity): a seizure lying down, a jolt standing.
	// (Its last moments go by: what was shut in ice comes out of it with a step or two of stun left, and must not twitch.)
	if (Now.stunnedFor > 2 && !Now.terror.on && !Now.dead && !(GetWorld()->GetSubsystem<UFrostSubsystem>() && GetWorld()->GetSubsystem<UFrostSubsystem>()->IsCaught(Thing)) &&
		!(GetWorld()->GetSubsystem<URootsSubsystem>() && GetWorld()->GetSubsystem<URootsSubsystem>()->IsBound(Thing)))  // (bound by roots they struggle in their own way)
	{
		return Now.posture == PawnPosture::Lie || Now.knockedDown ? PawnMixamoClip(TEXT("Sick"), TEXT("LayingSeizure"))
			: PawnMixamoClip(TEXT("Injured"), TEXT("BeingElectrocuted"));
	}
	// Asleep (sneed 2026-12-07: "my pawns sleeping. it just stands!"): lying in one of twelve sleeping poses
	// (tools/makehuman/sleep_poses.py), a new one each day for each pawn; in a bed, lifted onto its mattress (UpdateMoreMoves).
	if (Now.asleep && Now.posture == PawnPosture::Lie && !Now.downed)
	{
		return PickBedPose(Bridge, Now);
	}
	// Sick in bed, awake: coughing, harder the worse it hurts.
	if (Now.job == JobType::BedRest && !Now.asleep && Now.posture == PawnPosture::Lie)
	{
		return PickBedPose(Bridge, Now);
	}
	// A filmed talk says itself which (UFilmSubsystem).
	if (!SceneGesture.IsNone() && bStill)
	{
		return PawnMixamoClip(TEXT("Social"), Now.posture == PawnPosture::Sit ? TEXT("SittingTalking") : *SceneGesture.ToString());
	}
	// A talk: its gestures, by the kind of talk and whether it went well.
	if (Now.talkDef.valid() && Now.talkSecondsLeft > 0 && bStill && Bridge.GetDefs())
	{
		const std::string& Talk = Bridge.GetDefs()->get(Now.talkDef).defName();
		const bool bSpoke = Now.talkStarted;
		const bool bSitting = Now.posture == PawnPosture::Sit;
		if (Talk == "Chitchat" || Talk == "DeepTalk")
		{
			if (bSitting)
			{
				// At the table: talking and beckoning the other in, or laughing along.
				return PawnMixamoClip(TEXT("Social"), bSpoke ? TEXT("SittingTalking") : (Now.mood > 60.0f ? TEXT("SittingLaughing") : TEXT("SittingClap")));
			}
			return bSpoke ? PawnMixamoClip(TEXT("Social"), TEXT("Beckoning")) : (Now.mood > 60.0f ? PawnMixamoClip(TEXT("Social"), TEXT("Laughing")) : nullptr);
		}
		if (Talk == "KindWords")
		{
			return PawnMixamoClip(TEXT("Social"), bSpoke ? TEXT("Waving") : TEXT("Bashful"));
		}
		if (Talk == "Slight" || Talk == "Insult" || Talk == "Breakup")
		{
			return PawnMixamoClip(TEXT("Social"), bSpoke ? TEXT("AngryGesture") : Pick({TEXT("StandingArguing"), TEXT("StandingArguingB")}, 1));
		}
		if (Talk == "RomanceAttempt")
		{
			// Flirting: a blown kiss; it lands (shy) or it doesn't (cross).
			return PawnMixamoClip(TEXT("Social"), bSpoke ? TEXT("BlowAKiss") : (Now.talkOk ? TEXT("Bashful") : TEXT("AngryGesture")));
		}
		if (Talk == "Kiss")
		{
			// A kiss: the asker leans in (Kiss), the other meets it (KissB); UpdateKissLean bends each to the other's height.
			return PawnMixamoClip(TEXT("Social"), bSpoke ? TEXT("Kiss") : TEXT("KissB"));
		}
		if (Bridge.GetDefs()->get(Now.talkDef).has("overseeing.weight"))
		{
			// An overseer's session without its mocap (rim3d.Pawns mocap off, or a clip not there).
			return bSpoke ? PawnMixamoClip(TEXT("Social"), TEXT("AngryGesture")) : nullptr;
		}
		if (Talk == "MarriageProposal")
		{
			return PawnMixamoClip(TEXT("Social"), Now.talkOk ? Pick({TEXT("Kiss"), TEXT("KissB")}, 2) : TEXT("Bashful"));
		}
		return nullptr;
	}
	switch (Now.job)
	{
		case JobType::Party:
			if (!bStill)
			{
				// Women strut across the party (the catwalk), at the sim's own pace.
				if (bFemale && Now.posture == PawnPosture::Stand)
				{
					SpeedCm = GroundSpeed;
					return PawnMixamoClip(TEXT("Dance"), TEXT("CatwalkWalkForward"));
				}
				return nullptr;
			}
			if (Now.posture == PawnPosture::Sit)
			{
				return PawnMixamoClip(TEXT("Social"), Pick({TEXT("CheeringWhileSitting"), TEXT("SittingClap"), TEXT("SittingLaughing")}, 3));
			}
			// Each dancer has a few dances and changes every half minute or so of game time.
			if (bFemale)
			{
				return PawnMixamoClip(TEXT("Dance"), Pick({TEXT("BellyDance"), TEXT("SambaDancing"), TEXT("SalsaDancing"), TEXT("RumbaDancing"), TEXT("SwingDancing"),
					TEXT("HipHopDancing"), TEXT("JazzDancing"), TEXT("CatwalkIdle"), TEXT("CatwalkIdleTwistL"), TEXT("TwistDance"), TEXT("SillyDancing")},
					static_cast<uint32>(Bridge.GetSteps() / 900)));
			}
			return PawnMixamoClip(TEXT("Dance"), Pick({TEXT("HipHopDancing"), TEXT("NorthernSoulDance"), TEXT("TwistDance"), TEXT("ChickenDance"), TEXT("SillyDancing"),
				TEXT("SwingDancing"), TEXT("SalsaDancing"), TEXT("JazzDancing"), TEXT("Cheering"), TEXT("Clapping")}, static_cast<uint32>(Bridge.GetSteps() / 900)));
		case JobType::SowCrop:
			return bStill ? PawnMixamoClip(TEXT("Farming"), Pick({TEXT("FarmingPlantAPlant"), TEXT("FarmingDigAndPlantSeeds")}, 4)) : nullptr;
		case JobType::CutPlant:
			return bStill ? PawnMixamoClip(TEXT("Farming"), Pick({TEXT("FarmingPullPlant"), TEXT("FarmingPullPlant2")}, 5)) : nullptr;
		case JobType::HarvestPlant:
			return bStill ? PawnMixamoClip(TEXT("Farming"), Pick({TEXT("FarmingPickFruit"), TEXT("FarmingPickFruit2"), TEXT("FarmingPickFruit3")}, 6)) : nullptr;
		case JobType::GatherAnimal:
			return bStill ? PawnMixamoClip(TEXT("Farming"), TEXT("FarmingCowMilking")) : nullptr;
		case JobType::None:
		case JobType::Wait:
		case JobType::StandBy:
		case JobType::FollowPlayer:
		{
			// Standing about: now and then a yawn (tired), or a swat at the bugs and a wipe of the brow (the tropics).
			// Never on the body you play, nor on anyone with a weapon out or a fight on (sneed 2026-12-01: "sometimes
			// randomly aiming or whatever my pawn just walks forward randomly then resets": these clips step about and
			// pulled the drawn body off its spot for four seconds in every 45, then popped back).
			if (!bStill || Now.posture != PawnPosture::Stand || (Bridge.GetSim() && Bridge.GetSim()->controlledPawn() == Now.id) || Now.fighting ||
				Now.blocking)
			{
				return nullptr;
			}
			const int64 Second = Bridge.GetSteps() / 30 + static_cast<int64>(Seed % 997u);
			if (Second % 45 >= 4)
			{
				return nullptr;
			}
			if (Now.rest >= 0.0f && Now.rest < 0.3f)
			{
				return PawnMixamoClip(TEXT("Idle"), TEXT("Yawn"));
			}
			return PawnMixamoClip(TEXT("Idle"), Pick({TEXT("SwattingBugs"), TEXT("WipingSweat")}, static_cast<uint32>(Second / 45)));
		}
		default:
			break;
	}
	return nullptr;
}

float ASimPawnActor::GetMeleeBodyDegrees() const
{
	const FMeleePose Pose = ComputeMeleePose();
	return FMath::Abs(Pose.Lean) + FMath::Abs(Pose.Tilt) + FMath::Abs(Pose.Twist);
}

void ASimPawnActor::ApplyBodyPose(float GameDelta, bool bBlocking)
{
	// A parry: up fast (a fast swing read late leaves only a few steps between the guard going up and the blow, sneed
	// 2026-11-19), and held a moment after the sim lets go, so the blade meets the blow and doesn't flick.
	if (bBlocking)
	{
		BlockHoldLeft = 0.25f;
	}
	else
	{
		BlockHoldLeft = FMath::Max(0.0f, BlockHoldLeft - GameDelta);
	}
	const bool bGuardUp = bBlocking || BlockHoldLeft > 0.0f;
	BlockBlend = FMath::FInterpConstantTo(BlockBlend, bGuardUp ? 1.0f : 0.0f, GameDelta, bGuardUp ? 20.0f : 8.0f);
	Swing.Advance(GameDelta * colony::kStepsPerRealSecondAt1x);
	if (DodgeAge < kDodgeSeconds)
	{
		DodgeAge = FMath::Min(kDodgeSeconds, DodgeAge + GameDelta);
	}
	const bool bReacting = ReactionAge < kHitReactionSeconds;
	const bool bMelee = Swing.IsActive() || BlockBlend > 0.0f || DodgeAge < kDodgeSeconds;
	const bool bRolling = RollProgress > 0.0f;
	AdvanceJump(GameDelta);
	const float JumpHeight = GetJumpHeight();
	const bool bMotion = !MotionOffset.IsNearlyZero(0.01) || !CrawlOffset.IsNearlyZero(0.01) || !WallClimbOffset.IsNearlyZero(0.01) ||
		!TraverseOffset.IsNearlyZero(0.01) || !MoveLoopOffset.IsNearlyZero(0.01) || !TraverseStartCarry.IsNearlyZero(0.01) || EggLiftCm > 0.01f;
	const bool bJumpFeet = IsJumping() || JumpLandLegsLeft > 0.0f;
	if (!bReacting)
	{
		LeanShown = FQuat::Identity;
	}
	if (!bReacting && !bMelee && !bRolling && !bMotion && !bJumpFeet && FMath::IsNearlyZero(JumpHeight, 0.01f))
	{
		if (bBodyPosed)
		{
			bBodyPosed = false;
			LeanDegrees = 0.0f;
			Body->SetRelativeLocationAndRotation(FVector::ZeroVector, PawnBodyRelativeRotation);
		}
		return;
	}
	bBodyPosed = true;

	FQuat LeanWorld = FQuat::Identity;
	if (bReacting)
	{
		ReactionAge += GameDelta;
		const float T = FMath::Clamp(ReactionAge / kHitReactionSeconds, 0.0f, 1.0f);
		// Over in the first 20%, then back; eased at both ends of both, so the body never starts or stops at once
		// (docs/design/pawns.md "No pops").
		const auto Ease = [](float X) { X = FMath::Clamp(X, 0.0f, 1.0f); return X * X * (3.0f - 2.0f * X); };
		const float Envelope = T < 0.2f ? Ease(T / 0.2f) : 1.0f - Ease((T - 0.2f) / 0.8f);
		// During an attack the hit is just a recoil over the stroke. The spine takes it, never the feet.
		const float Share = IsInMotionClip() && MotionClipHit > 0.0f ? 0.4f : 1.0f;
		LeanDegrees = PawnHitLeanDegrees * ReactionStrength * Envelope * Share;
		// The top of the body goes along the shot: turn about up x direction.
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, ReactionDirection).GetSafeNormal();
		LeanWorld = FQuat(Axis, FMath::DegreesToRadians(LeanDegrees));
		// A hit before the last one's lean is over: that lean eases out over the new one's way in (it used to jump back).
		if (!LeanCarry.Equals(FQuat::Identity, 1.0e-5))
		{
			LeanWorld = FQuat::Slerp(LeanCarry, FQuat::Identity, Ease(T / 0.2f)) * LeanWorld;
		}
		LeanShown = LeanWorld;
	}
	else
	{
		LeanDegrees = 0.0f;
		LeanCarry = FQuat::Identity;
		LeanShown = FQuat::Identity;
	}

	FQuat MeleeLocal = FQuat::Identity;
	FVector Offset = FVector::ZeroVector;
	if (bMelee)
	{
		const FMeleePose Pose = ComputeMeleePose();
		// Twist about up, lean forward about y (z toward x), tip to the right about -x (z toward y).
		MeleeLocal = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Pose.Twist)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Pose.Lean)) *
			FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Pose.Tilt));
		Offset = FVector(Pose.Lunge, 0.0, -Pose.Dip);
	}
	const FQuat RootQuat = GetActorQuat();
	// The roll: tumble forward over the way the sim is moving the pawn, about the middle of the body, ducking into it.
	FQuat RollWorld = FQuat::Identity;
	if (bRolling)
	{
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, RollDirection).GetSafeNormal();
		RollWorld = FQuat(Axis, FMath::DegreesToRadians(RollAngle));
		const float Height = GetBodyScale();
		const float PivotZ = 90.0f * Height;
		const float Duck = FMath::Sin(PI * RollProgress) * 22.0f * Height;
		const FVector World = FVector(0.0, 0.0, PivotZ) - RollWorld.RotateVector(FVector(0.0, 0.0, PivotZ)) - FVector(0.0, 0.0, Duck);
		Offset += RootQuat.Inverse().RotateVector(World);
	}
	Offset.Z += JumpHeight;
	if (bJumpFeet)
	{
		// The feet on the ground (JumpFeetWanted): as the last pose had it till this frame's is worked out (RefreshJumpFeet).
		Offset.Z += JumpFeetShift;
	}
	Offset += MotionOffset;  // a clip's own travel is taken out: the sim's position already has it (body-motion.md)
	Offset += CrawlOffset;   // and the crawl clip's
	Offset += WallClimbOffset;  // and the wall climb's
	Offset += TraverseOffset;   // and a parkour move's warp onto the real edge (parkour.md)
	Offset += TraverseStartCarry;  // and what the move before left, easing out
	Offset += MoveLoopOffset;   // and a hang, ladder, stairs or cover loop's own travel
	Offset.Z += FMath::Max(0.0, EggLiftCm - FMath::Max(0.0, MoveLoopOffset.Z));  // on the mattress for her egg; lying down, the clip's own lift takes over
	Body->SetRelativeLocationAndRotation(Offset, RootQuat.Inverse() * RollWorld * RootQuat * MeleeLocal * PawnBodyRelativeRotation.Quaternion());
}

void ASimPawnActor::ResetRagdollFloor(bool bWanted)
{
	if (RagdollFloor)
	{
		RagdollFloor->DestroyComponent();
		RagdollFloor = nullptr;
	}
	if (bWanted && bRagdoll)
	{
		SpawnRagdollFloor();
	}
}

void ASimPawnActor::SpawnRagdollFloor()
{
	if (RagdollFloor)
	{
		return;
	}
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, PawnCubePath);
	if (!Bridge || !Bridge->GetSim() || !Cube)
	{
		return;
	}
	RagdollFloor = NewObject<UStaticMeshComponent>(this, TEXT("RagdollFloor"));
	RagdollFloor->SetStaticMesh(Cube);
	RagdollFloor->SetMobility(EComponentMobility::Movable);
	RagdollFloor->SetCollisionProfileName(TEXT("BlockAll"));
	RagdollFloor->SetCollisionObjectType(ECC_WorldStatic);
	RagdollFloor->SetCanEverAffectNavigation(false);
	RagdollFloor->SetCastShadow(false);
	RagdollFloor->SetVisibility(false);
	RagdollFloor->SetHiddenInGame(true);
	RagdollFloor->SetWorldScale3D(FVector(PawnRagdollFloorSize, PawnRagdollFloorSize, PawnRagdollFloorThickness));
	RagdollFloor->RegisterComponent();
	PlaceRagdollFloor(GetActorLocation());
}

void ASimPawnActor::PlaceRagdollFloor(const FVector& Over)
{
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!RagdollFloor || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	// Flat to the ground under the body: the normal from the height map around it.
	const FVector Here = (Over - Bridge->GetWorldOrigin()) / 100.0;
	const colony::Map& Map = Bridge->GetSim()->map();
	const float X = static_cast<float>(Here.X);
	const float Y = static_cast<float>(Here.Y);
	const FVector SimNormal = FVector((Map.heightAt(X - 1.0f, Y) - Map.heightAt(X + 1.0f, Y)) * 0.5f, (Map.heightAt(X, Y - 1.0f) - Map.heightAt(X, Y + 1.0f)) * 0.5f, 1.0f).GetSafeNormal();
	FVector Ground = Bridge->SimToWorld(X, Y, 0);
	FVector Normal = SimNormal;
	// The ground that is drawn, where it differs from the height map (sneed saw corpses sunk into it).
	FHitResult GroundHit;
	FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(PawnRagdollGround), false, this);
	const FVector Above(Over.X, Over.Y, Ground.Z);
	if (GetWorld()->LineTraceSingleByChannel(GroundHit, Above + FVector(0, 0, 150), Above - FVector(0, 0, 300), ECC_Visibility, GroundParams) &&
		!Cast<ASimPawnActor>(GroundHit.GetActor()) && FMath::Abs(GroundHit.ImpactPoint.Z - Ground.Z) < 30.0)  // not a plant or a crate
	{
		Ground = GroundHit.ImpactPoint;
		Normal = GroundHit.ImpactNormal.Z > 0.7 ? FVector(GroundHit.ImpactNormal) : SimNormal;
	}
	// A little above it: the body falls on the mannequin's physics shapes, and the drawn flesh (hips, chest, back)
	// sits outside them, so a floor right at the ground lets it sink in.
	Ground += Normal * PawnRagdollFloorLift;
	RagdollFloor->SetWorldLocationAndRotation(Ground - Normal * (PawnRagdollFloorThickness * 50.0f), FRotationMatrix::MakeFromZ(Normal).ToQuat());
	RagdollGround = Ground;
	RagdollGroundNormal = Normal;
	RagdollFloorAnchor = Over;
	++RagdollFloorMoves;
}

void ASimPawnActor::StartRagdoll(const FVector& Impulse)
{
	if (bRagdoll || !Body->GetSkeletalMeshAsset())
	{
		return;
	}
	if (!Body->GetPhysicsAsset())
	{
		if (UPhysicsAsset* Asset = LoadObject<UPhysicsAsset>(nullptr, PawnRagdollPhysicsAssetPath))
		{
			Body->SetPhysicsAsset(Asset, true);
		}
	}
	if (!Body->GetPhysicsAsset())
	{
		return;
	}
	SpawnRagdollFloor();
	bRagdoll = true;
	bRagdollBlastThrown = false;
	RagdollPinSeconds = 0.0f;
	++RagdollsStarted;
	ReactionAge = kHitReactionSeconds;
	LeanDegrees = 0.0f;
	Swing.Reset();
	BlockBlend = 0.0f;
	BlockHoldLeft = 0.0f;
	DodgeAge = kDodgeSeconds;
	HitStopLeft = 0.0f;
	bBodyPosed = false;
	bCrawling = false;
	CrawlOffset = FVector::ZeroVector;
	bPatchPosed = false;
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		// The hit layer forgets its springs: the physics body has the hit now.
		Anim->Inputs.bHitLayer = false;
		Anim->Inputs.Kicks.Reset();
		if (CrawlMontage.IsValid())
		{
			Anim->Montage_Stop(0.0f, CrawlMontage.Get());
		}
		if (WallClimbMontage.IsValid())
		{
			Anim->Montage_Stop(0.0f, WallClimbMontage.Get());
		}
		if (TraverseMontage.IsValid())
		{
			Anim->Montage_Stop(0.0f, TraverseMontage.Get());
		}
	}
	CrawlMontage.Reset();
	WallClimbMontage.Reset();
	WallClimbOffset = FVector::ZeroVector;
	TraverseMontage.Reset();
	TraverseOffset = FVector::ZeroVector;
	TraverseStartCarry = FVector::ZeroVector;
	TraverseStarted = -1;
	TraversePart = -1;
	MoveLoopMontage.Reset();
	MoveLoopClip = nullptr;
	MoveLoopOffset = FVector::ZeroVector;
	EggLiftCm = 0.0f;
	MotionTrack.reset();
	MotionShown = 0;
	Body->SetRelativeLocationAndRotation(FVector::ZeroVector, PawnBodyRelativeRotation);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.0f);
	Body->bBlendPhysics = true;
	// A dead body lies still (sneed 2026-11-20: corpses twitched, fingers and toes moving): the clips stop, so the bones
	// without a physics body (fingers, toes) keep their last pose instead of playing on; the limbs are damped like a limp
	// body's, and the whole body goes to sleep once it has settled (UpdateRagdollRest).
	Body->bPauseAnims = true;
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance)
		{
			Instance->LinearDamping = FMath::Max(Instance->LinearDamping, 0.2f);
			Instance->AngularDamping = FMath::Max(Instance->AngularDamping, 2.0f);
			Instance->UpdateDampingProperties();
			// Swept, so a part a blast throws at 9 m/s can't pass through the thin floor in one physics step.
			Instance->SetUseCCD(true);
		}
	}
	RagdollSeconds = 0.0f;
	RagdollStillSeconds = 0.0f;
	RagdollCreepSeconds = 0.0f;
	// The soft flesh stays on (sneed 2026-11-27: "corpses should retain their jiggle physics"): it settles as the body
	// does and jiggles again with every hit, blast or fall (KickFlesh, BlastFlesh). A body at rest gives its springs
	// nothing to do, so it lies still.
	if (UMakeHumanAnimInstance* Soft = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr)
	{
		bSoftTissueBeforeRagdoll = Soft->IsSoftTissueEnabled();
	}
	// Weighed (sneed 2026-12-07): the physics asset's parts keep their shares (from their volumes) and are scaled so the
	// whole body weighs BodyMassKg, so it lands, rolls and knocks into things as heavy as it is.
	{
		float AssetKg = 0.0f;
		for (const FBodyInstance* Instance : Body->Bodies)
		{
			AssetKg += Instance && Instance->IsInstanceSimulatingPhysics() ? Instance->GetBodyMass() : 0.0f;
		}
		if (AssetKg > 0.01f)
		{
			const float Scale = BodyMassKg / AssetKg;
			for (FBodyInstance* Instance : Body->Bodies)
			{
				if (Instance && Instance->IsInstanceSimulatingPhysics())
				{
					Instance->SetMassOverride(Instance->GetBodyMass() * Scale, true);
				}
			}
			++RagdollsWeighed;
		}
	}
	Body->WakeAllRigidBodies();
	if (!Impulse.IsNearlyZero())
	{
		Body->AddImpulse(Impulse * GetPushShare(), NAME_None, true);
	}
}

void ASimPawnActor::UpdateMeshTickGroups()
{
	// The pawn subsystem moves and turns the actor as a tickable, after TG_PrePhysics: a mesh animated there draws a pose
	// made for last frame's place and facing, so every turn and step swings the feet by one frame's move and back
	// (docs/design/pawns.md "No pops"). TG_PostUpdateWork comes after the tickables: the pose is made for the place it
	// is drawn at. A ragdoll keeps TG_PrePhysics, where physics expects its body.
	const ETickingGroup Group = bRagdoll ? TG_PrePhysics : TG_PostUpdateWork;
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(this);
	if (MetaHuman)
	{
		TInlineComponentArray<USkeletalMeshComponent*> More(MetaHuman.Get());
		Meshes.Append(More);
	}
	if (MeshTickGroup == static_cast<int32>(Group) && MeshTickCount == Meshes.Num())
	{
		return;
	}
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		Mesh->PrimaryComponentTick.TickGroup = Group;
		Mesh->PrimaryComponentTick.EndTickGroup = Group;
		if (Mesh != Body.Get())
		{
			// Copies of the body's pose (the MakeHuman retarget, MetaHuman parts) come after it.
			Mesh->PrimaryComponentTick.AddPrerequisite(Body.Get(), Body->PrimaryComponentTick);
		}
	}
	MeshTickGroup = static_cast<int32>(Group);
	MeshTickCount = Meshes.Num();
}

namespace
{
	/** The ease from the pose a ragdoll lay in back into the animation (s): the get-up that follows starts lying too. */
	constexpr float PawnRagdollRecoverSeconds = 0.8f;

	/** Which way a body lies, from its bones in the world: 0 on its back, 1 on its front, 2 on its left side, 3 on its
	 *  right (MotionRules' knockdown sides). The chest's front is the hips' left-to-right line crossed with the spine (the
	 *  mesh faces +Y with its left at +X, so standing that gives +Y); up there means on its back. */
	int32 PawnLyingSide(const USkeletalMeshComponent& Mesh)
	{
		for (const TCHAR* Bone : {TEXT("pelvis"), TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")})
		{
			if (Mesh.GetBoneIndex(Bone) == INDEX_NONE)
			{
				return -1;
			}
		}
		const FVector Spine = (Mesh.GetSocketLocation(TEXT("neck_01")) - Mesh.GetSocketLocation(TEXT("pelvis"))).GetSafeNormal();
		const FVector Right = (Mesh.GetSocketLocation(TEXT("thigh_r")) - Mesh.GetSocketLocation(TEXT("thigh_l"))).GetSafeNormal();
		const FVector Front = FVector::CrossProduct(Right, Spine).GetSafeNormal();
		if (FMath::Abs(Front.Z) >= FMath::Abs(Right.Z))
		{
			return Front.Z > 0.0 ? 0 : 1;
		}
		return Right.Z > 0.0 ? 2 : 3;  // the right hip up: lying on the left side
	}
}

void ASimPawnActor::StopRagdoll()
{
	if (!bRagdoll)
	{
		return;
	}
	// The body comes back from where and how it lies (sneed 2026-12-10: "what if they are in a weird position, sitting,
	// upside down, getting up, knocked over ... still work?"): the pose the physics left it in is kept and eased out
	// under the animation (the get-up the sim plays next starts lying too), never snapped to a standing pose; and the way
	// it lies picks the get-up clip (UpdateMotionClip), so it rises from its back, front or side as it really lies.
	FPoseSnapshot Lying;
	FTransform LyingWorld = FTransform::Identity;
	if (Body)
	{
		Body->SnapshotPose(Lying);
		LyingWorld = Body->GetComponentTransform();
		LyingSide = PawnLyingSide(*Body);
		LyingSideAge = 0.0f;
	}
	bRagdoll = false;
	bRagdollCarried = false;
	if (bRagdollGlued)
	{
		UnglueRagdoll();
	}
	Body->bPauseAnims = false;
	if (UMakeHumanAnimInstance* Soft = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr)
	{
		Soft->SetSoftTissueEnabled(bSoftTissueBeforeRagdoll);
	}
	Body->SetAllBodiesSimulatePhysics(false);
	Body->bBlendPhysics = false;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Body->SetRelativeLocationAndRotation(FVector::ZeroVector, PawnBodyRelativeRotation);
	Body->SetRelativeScale3D(FVector(GetBodyScale()));
	if (RagdollFloor)
	{
		RagdollFloor->DestroyComponent();
		RagdollFloor = nullptr;
	}
	const FTransform DrawnWorld = Body->GetComponentTransform();
	if (USimPawnAnimInstance* Anim = GetAnim(); Anim && Lying.bIsValid && Lying.LocalTransforms.Num() > 0)
	{
		// The root bone carries where the physics body lay against where the mesh is drawn now (back on the actor), so the
		// first frame of the ease shows the body exactly where it lay and it then moves over to the animation's place.
		Lying.LocalTransforms[0] = Lying.LocalTransforms[0] * LyingWorld.GetRelativeTransform(DrawnWorld);
		Anim->Inputs.RecoverPose = MoveTemp(Lying.LocalTransforms);
		Anim->Inputs.RecoverBlend = 1.0f;
		RecoverAge = 0.0f;
		RecoverSeconds = PawnRagdollRecoverSeconds;
		++RagdollRecoveries;
		// Drawn at once: the mesh stopped simulating this frame and would otherwise show its last animated pose (the one
		// from before it fell, as the animation was paused) for a frame before the ease starts: a one-frame stand-up.
		Body->TickAnimation(0.0f, false);
		Body->RefreshBoneTransforms();
	}
}

bool ASimPawnActor::GlueRagdoll(USceneComponent* Parent, FName Bone)
{
	if (!bRagdoll || !Body || !Parent)
	{
		return false;
	}
	if (bRagdollGlued)
	{
		return true;
	}
	// Off the physics, kept as a body: its parts follow the drawn pose as kinematic bodies (ready to go limp again from
	// it) and touch nothing.
	Body->SetAllBodiesSimulatePhysics(false);
	Body->SetSimulatePhysics(false);
	Body->SetAllBodiesPhysicsBlendWeight(0.0f);
	Body->bBlendPhysics = false;
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	// The animation runs again, so the pose given (SetGluedPose, through the recover blend) is drawn every frame.
	Body->bPauseAnims = false;
	Body->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform, Bone);
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		Anim->Inputs.bHitLayer = false;
	}
	RecoverAge = -1.0f;
	bRagdollGlued = true;
	return true;
}

void ASimPawnActor::UnglueRagdoll()
{
	if (!bRagdollGlued)
	{
		return;
	}
	bRagdollGlued = false;
	if (!Body)
	{
		return;
	}
	Body->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		Anim->Inputs.RecoverBlend = 0.0f;
		Anim->Inputs.RecoverPose.Reset();
	}
	if (!bRagdoll)
	{
		return;
	}
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.0f);
	Body->bBlendPhysics = true;
	Body->bPauseAnims = true;
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsValidBodyInstance())
		{
			Instance->SetLinearVelocity(FVector::ZeroVector, false);
			Instance->SetAngularVelocityInRadians(FVector::ZeroVector, false);
		}
	}
	Body->WakeAllRigidBodies();
}

void ASimPawnActor::SetGluedRelative(const FTransform& Relative)
{
	if (bRagdollGlued && Body)
	{
		Body->SetRelativeTransform(Relative);
	}
}

void ASimPawnActor::SetGluedPose(const TArray<FTransform>& Local)
{
	if (!bRagdollGlued)
	{
		return;
	}
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		Anim->Inputs.RecoverPose = Local;
		Anim->Inputs.RecoverBlend = 1.0f;
	}
}

void ASimPawnActor::PinRagdoll(float Seconds)
{
	if (!bRagdoll || !Body || !Body->IsSimulatingPhysics())
	{
		return;
	}
	RagdollPinSeconds = FMath::Max(RagdollPinSeconds, Seconds);
	++RagdollPins;
}

bool ASimPawnActor::GetRagdollStrikePoint(bool bHead, FVector& OutLocation) const
{
	if (!bRagdoll || !Body)
	{
		return false;
	}
	const USkeletalMeshComponent* Mesh = Body;
	for (const TCHAR* Bone : {bHead ? TEXT("head") : TEXT("spine_03"), TEXT("spine_02"), TEXT("pelvis")})
	{
		if (Mesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			OutLocation = Mesh->GetSocketLocation(Bone);
			return true;
		}
	}
	return false;
}

void ASimPawnActor::UpdateRagdollRest(float DeltaTime)
{
	RagdollSeconds += DeltaTime;
	if (!Body || !Body->IsSimulatingPhysics())
	{
		return;
	}
	// Pinned under a blade (PinRagdoll): every part's motion damped to nothing within about a tenth of a second.
	if (RagdollPinSeconds > 0.0f)
	{
		RagdollPinSeconds -= DeltaTime;
		const float Keep = FMath::Exp(-25.0f * DeltaTime);
		for (FBodyInstance* Instance : Body->Bodies)
		{
			if (Instance && Instance->IsInstanceSimulatingPhysics())
			{
				Instance->SetLinearVelocity(Instance->GetUnrealWorldVelocity() * Keep, false);
				Instance->SetAngularVelocityInRadians(Instance->GetUnrealWorldAngularVelocityInRadians() * Keep, false);
			}
		}
	}
	// Settled: every part slower than 6 cm/s for half a second, at least 2 s after the fall. Then it sleeps, and the small
	// jitter of limbs resting on each other and the ground (the twitching) stops. A blast or a hit wakes it again.
	float Fastest = 0.0f;
	for (const FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsInstanceSimulatingPhysics())
		{
			const float PartSpeed = static_cast<float>(Instance->GetUnrealWorldVelocity().Size());
			if (PartSpeed > Fastest)
			{
				Fastest = PartSpeed;
				RagdollFastestPart = Instance->BodySetup.IsValid() ? Instance->BodySetup->BoneName : NAME_None;
			}
		}
	}
	// Lying, and only its limbs still work against each other or the ground: flesh swallows that. Nothing that falls, flies or is
	// drawn back to its spot is held up by it.
	constexpr float RagdollCalmAfter = 3.5f;
	constexpr float RagdollCalmBelow = 80.0f;
	constexpr float RagdollCalmRate = 6.0f;
	if (RagdollSeconds > RagdollCalmAfter && Fastest < RagdollCalmBelow && (!bRagdollDrawnBack || RagdollSeconds > 8.0f) && Body->RigidBodyIsAwake())
	{
		const float Keep = FMath::Exp(-RagdollCalmRate * RimPhysics::FrameSeconds(DeltaTime));
		for (FBodyInstance* Instance : Body->Bodies)
		{
			if (Instance && Instance->IsInstanceSimulatingPhysics())
			{
				Instance->SetLinearVelocity(Instance->GetUnrealWorldVelocity() * Keep, false);
				Instance->SetAngularVelocityInRadians(Instance->GetUnrealWorldAngularVelocityInRadians() * Keep, false);
			}
		}
	}
	// The floor follows the body while it moves (a blast throws it metres): laid again on the ground under its hips.
	if (RagdollFloor && Body->RigidBodyIsAwake())
	{
		FVector Hips;
		if (GetRagdollPelvis(Hips) && FVector::DistSquared2D(Hips, RagdollFloorAnchor) > PawnRagdollFloorFollow * PawnRagdollFloorFollow)
		{
			PlaceRagdollFloor(Hips);
		}
	}
	// Never under the ground: a part pushed through the floor (a burst of hits from above drove it through the thin box
	// faster than the physics could stop it) is put back on top, its sinking stopped.
	if (RagdollFloor)
	{
		for (FBodyInstance* Instance : Body->Bodies)
		{
			if (!Instance || !Instance->IsInstanceSimulatingPhysics())
			{
				continue;
			}
			FTransform T = Instance->GetUnrealWorldTransform();
			// Measured from the ground itself (the floor box sits PawnRagdollFloorLift above it), with room for a joint
			// lying flat on it, so a body at rest is never nudged.
			const double Below = FVector::DotProduct(T.GetLocation() - RagdollGround, RagdollGroundNormal) + PawnRagdollFloorLift;
			if (Below < -3.0)
			{
				T.AddToTranslation(RagdollGroundNormal * (PawnRagdollFloorLift - Below));
				Instance->SetBodyTransform(T, ETeleportType::TeleportPhysics);
				FVector V = Instance->GetUnrealWorldVelocity();
				const double Into = FVector::DotProduct(V, RagdollGroundNormal);
				if (Into < 0.0)
				{
					Instance->SetLinearVelocity(V - RagdollGroundNormal * Into, false);
				}
				++RagdollUnsinks;
			}
		}
	}
	RagdollStillSeconds = Fastest < 6.0f ? RagdollStillSeconds + DeltaTime : 0.0f;
	// A body that never quite stops (limbs jittering on each other or the floor at a lower frame rate, the gore smoke
	// at 70 fps) is put to sleep anyway once it has only crept for half a second, 5 s after the fall.
	// The jitter grows as the frame rate falls (bigger physics steps): 20 cm/s at 60 fps and up, more below it (the gore
	// smoke on a busy PC ran at 26 fps and its corpse crept at 25 cm/s forever).
	const float CreepLimit = 20.0f * FMath::Clamp(DeltaTime * 60.0f, 1.0f, 3.0f);
	RagdollCreepSeconds = Fastest < CreepLimit ? RagdollCreepSeconds + DeltaTime : 0.0f;
	RagdollFastest = Fastest;
	// And one that jitters faster than that (24 to 40 cm/s, now and then, at 26 to 67 fps alike) but goes nowhere: 4 s after
	// the fall, no part more than 3 cm from where it was a second ago. Speed can't tell a twitch from a slide, the way gone can.
	bool bStays = RagdollSeconds > 4.0f && RagdollStaySpots.Num() == Body->Bodies.Num();
	for (int32 i = 0; bStays && i < Body->Bodies.Num(); ++i)
	{
		const FBodyInstance* Instance = Body->Bodies[i];
		bStays = !Instance || !Instance->IsInstanceSimulatingPhysics() || FVector::DistSquared(Instance->GetUnrealWorldTransform().GetLocation(), RagdollStaySpots[i]) < 9.0;
	}
	RagdollStaySeconds = bStays ? RagdollStaySeconds + RimPhysics::FrameSeconds(DeltaTime) : 0.0f;
	if (!bStays)
	{
		RagdollStaySpots.Reset();
		if (RagdollSeconds > 3.9f)
		{
			for (const FBodyInstance* Instance : Body->Bodies)
			{
				RagdollStaySpots.Add(Instance && Instance->IsInstanceSimulatingPhysics() ? Instance->GetUnrealWorldTransform().GetLocation() : FVector::ZeroVector);
			}
		}
	}
	if (((RagdollSeconds > 2.0f && RagdollStillSeconds > 0.5f) || (RagdollSeconds > 5.0f && RagdollCreepSeconds > 0.5f) || RagdollStaySeconds > 1.0f) &&
		Body->RigidBodyIsAwake())
	{
		Body->PutAllRigidBodiesToSleep();
		++RagdollSleeps;
	}
}

void ASimPawnActor::UpdateRagdollTether(const FVector& SimSpot, float DeltaTime)
{
	// The sim's downed body lies over its spot (its prone hitboxes), but the ragdoll fell wherever the blow and the
	// physics took it: 50-70 cm off, any way, so finishers came down beside the drawn body or kneeled on it (PC round 4,
	// sneed 2026-11-22). While it falls (and again after a push wakes it), its pelvis is steered back over the spot, as a
	// velocity the whole body eases toward. A body asleep is left alone (no slide once it lies).
	if (!Body || !Body->IsSimulatingPhysics() || RagdollSeconds > 8.0f || DeltaTime <= 0.0f)
	{
		return;
	}
	FBodyInstance* Pelvis = Body->GetBodyInstance(TEXT("pelvis"));
	if (!Pelvis || !Pelvis->IsInstanceSimulatingPhysics())
	{
		return;
	}
	const FVector At = Pelvis->GetUnrealWorldTransform().GetLocation();
	FVector Off = SimSpot - At;
	Off.Z = 0.0;
	const double Dist = Off.Size();
	RagdollOffSpotCm = Dist;
	// After the fall (2.5 s) only a body still well off its spot (PC smoke 2026-11-30: lying 70 cm off it, so every blow
	// at the downed came down beside it) is woken and drawn back, slowly, once; one close enough is left asleep.
	constexpr double TetherLateCm = 30.0;
	const bool bLate = RagdollSeconds > 2.5f;
	if (bLate)
	{
		// Awake or asleep: close enough is close enough. Pulled on towards the last 8 cm, a body caught on its own limbs never
		// came to rest (the gore smoke, 2027-01-01: a corpse that twitched at 30 to 100 cm/s till its phase was over).
		// And once only, until the next push: lying on something it slides off again, and every pull back set it moving anew.
		constexpr double TetherLateDoneCm = 20.0;
		const bool bWasDrawn = bRagdollDrawnBack;
		bRagdollDrawnBack = Dist > (bWasDrawn ? TetherLateDoneCm : TetherLateCm) && !bRagdollWasDrawnBack;
		bRagdollWasDrawnBack |= bWasDrawn && !bRagdollDrawnBack;
		if (!bRagdollDrawnBack)
		{
			return;
		}
	}
	else
	{
		bRagdollDrawnBack = bRagdollWasDrawnBack = false;
	}
	if (!bLate && !Body->RigidBodyIsAwake())
	{
		return;
	}
	if (bLate && !Body->RigidBodyIsAwake())
	{
		Body->WakeAllRigidBodies();
	}
	constexpr double TetherDeadCm = 8.0;
	constexpr double TetherRate = 4.0;        // per second: the speed it wants is this times how far off it is
	const double TetherMaxSpeed = bLate ? 90.0 : 200.0;  // cm/s
	constexpr double TetherGrip = 20.0;       // per second: how fast its speed eases to that
	FVector Want = FVector::ZeroVector;
	if (Dist > TetherDeadCm)
	{
		Want = Off / Dist * FMath::Min((Dist - TetherDeadCm) * TetherRate, TetherMaxSpeed);
	}
	FVector Velocity = Pelvis->GetUnrealWorldVelocity();
	Velocity.Z = 0.0;
	if (Dist <= TetherDeadCm && Velocity.SizeSquared() < 1.0)
	{
		return;
	}
	// (Held for the whole frame: never more than takes it to that speed within it, or it swings to and fro at 10 fps.)
	const FVector Accel = (Want - Velocity) * FMath::Min(TetherGrip, 1.0 / static_cast<double>(RimPhysics::FrameSeconds(DeltaTime)));
	// On every part alike (the pelvis alone, pulling a whole body against the ground's grip, barely moved it: PC round 5).
	Body->AddForceToAllBodiesBelow(FVector(Accel.X, Accel.Y, 0.0), TEXT("pelvis"), true, true);
	++RagdollTethers;
}

void ASimPawnActor::PushRagdoll(const FVector& Centre, float RadiusCm, float SpeedCmPerSecond)
{
	if (!bRagdoll || !Body || !Body->IsSimulatingPhysics() || RadiusCm <= 0.0f)
	{
		return;
	}
	Body->WakeAllRigidBodies();
	// A velocity change, so a light and a heavy body fly alike; falling off linearly to the edge, out from the blast and
	// lifted. Never down into the ground (sneed 2026-11-30: a rocket bursting at chest height drove the bodies lying under
	// it through the floor, and they jittered there): the part of each push into the ground is turned into lift.
	const FVector From = Centre - FVector(0.0, 0.0, 40.0);
	for (FBodyInstance* Instance : Body->Bodies)
	{
		if (!Instance || !Instance->IsInstanceSimulatingPhysics())
		{
			continue;
		}
		const FVector At = Instance->GetUnrealWorldTransform().GetLocation();
		const double Away = FVector::Dist(At, From);
		if (Away >= RadiusCm)
		{
			continue;
		}
		FVector Out = (At - From).GetSafeNormal(UE_SMALL_NUMBER, RagdollGroundNormal);
		const double Into = FVector::DotProduct(Out, RagdollGroundNormal);
		Out = Out - RagdollGroundNormal * FMath::Min(Into, 0.0) + RagdollGroundNormal * 0.35;
		Out = Out.GetSafeNormal(UE_SMALL_NUMBER, RagdollGroundNormal);
		Instance->AddImpulse(Out * (SpeedCmPerSecond * GetPushShare() * (1.0 - Away / RadiusCm)), true);
	}
	bRagdollBlastThrown = true;
	BlastFlesh(Centre, SpeedCmPerSecond * 0.5f, RadiusCm);
	RagdollSeconds = 0.0f;
	RagdollStillSeconds = 0.0f;
	RagdollCreepSeconds = 0.0f;
	++RagdollPushes;
}

namespace
{
	/** A punt (PuntDowned): limp at least this long, and at most this long however it still slides (s). */
	constexpr float PawnPuntMinSeconds = 0.9f;
	constexpr float PawnPuntMaxSeconds = 1.8f;
	/** Settled enough to come out of it: every part slower than this (cm/s). */
	constexpr float PawnPuntSettledSpeed = 60.0f;
	/** The ease from the pose it landed in back into the crawl (s): slow, so it reads as gathering itself. */
	constexpr float PawnPuntRecoverSeconds = 1.3f;
}

void ASimPawnActor::PuntDowned(const FVector& Centre, float RadiusCm, float SpeedCmPerSecond)
{
	if (bRagdoll || !Body)
	{
		return;
	}
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		Anim->Inputs.RecoverBlend = 0.0f;
		Anim->Inputs.RecoverPose.Reset();
	}
	RecoverAge = -1.0f;
	StartRagdoll(FVector::ZeroVector);
	if (!bRagdoll)
	{
		return;
	}
	// The clips keep running under the physics (a corpse pauses them): the crawl is there to ease back into.
	Body->bPauseAnims = false;
	PushRagdoll(Centre, RadiusCm, SpeedCmPerSecond);
	bPunt = true;
	PuntSeconds = 0.0f;
	++PuntsPlayed;
}

void ASimPawnActor::UpdatePunt(float DeltaTime)
{
	PuntSeconds += DeltaTime;
	if (!bRagdoll || !Body || PuntSeconds < PawnPuntMinSeconds)
	{
		return;
	}
	float Fastest = 0.0f;
	for (const FBodyInstance* Instance : Body->Bodies)
	{
		if (Instance && Instance->IsInstanceSimulatingPhysics())
		{
			Fastest = FMath::Max(Fastest, static_cast<float>(Instance->GetUnrealWorldVelocity().Size()));
		}
	}
	if (Fastest > PawnPuntSettledSpeed && PuntSeconds < PawnPuntMaxSeconds)
	{
		return;
	}
	// Landed: StopRagdoll keeps the pose it lies in, as the mesh holds it now, and eases it back into the crawl (slowly,
	// so it reads as gathering itself).
	bPunt = false;
	EaseOutOfRagdoll(PawnPuntRecoverSeconds);
}

void ASimPawnActor::EaseOutOfRagdoll(float Seconds)
{
	StopRagdoll();
	if (RecoverAge == 0.0f)
	{
		RecoverSeconds = FMath::Max(Seconds, 0.05f);
		++PuntRecoveries;
	}
}

void ASimPawnActor::UpdatePuntRecover(float DeltaTime)
{
	if (LyingSideAge >= 0.0f)
	{
		LyingSideAge += DeltaTime;
	}
	if (RecoverAge < 0.0f)
	{
		return;
	}
	USimPawnAnimInstance* Anim = GetAnim();
	RecoverAge += DeltaTime;
	const float T = FMath::Clamp(RecoverAge / FMath::Max(0.05f, RecoverSeconds), 0.0f, 1.0f);
	if (!Anim || T >= 1.0f || bRagdoll)
	{
		if (Anim)
		{
			Anim->Inputs.RecoverBlend = 0.0f;
			Anim->Inputs.RecoverPose.Reset();
		}
		RecoverAge = -1.0f;
		return;
	}
	// Eased both ends: it gathers itself slowly, moves, and settles into the crawl.
	Anim->Inputs.RecoverBlend = 1.0f - MeleePose::EaseInOut(T);
}

namespace
{
	/** Out of the tumble into the get-up clip (s): its first pose is a body lying there, as this one does. */
	constexpr float PawnTossRecoverSeconds = 0.55f;
	/** The fastest its middle is pulled along (cm/s): a T-rex's shake moves its jaws at about 10 m/s. */
	constexpr float PawnTossLeadSpeed = 2600.0f;
	/** How high a lying body's hips are over the ground (cm). */
	constexpr float PawnTossLyingCm = 13.0f;
	/** In the jaws a thigh points at the gap between the lips, within about 10 degrees, and the two lie this far to each side of
	 *  one another's middle (cm, at average size). Found with tools/clipping on the no-clipping branch. */
	constexpr float PawnTossLaneCosine = 0.985f;
	constexpr double PawnTossThighsApartCm = 9.0;
	/** Hanging from talons: each upper arm this far from the middle between the feet, and this far under the ankles (cm). */
	constexpr double PawnTossTalonsApartCm = 17.0;
	constexpr double PawnTossTalonsOverCm = 9.0;

	/** The limbs that kick and flail, how hard (radians a second), how often (per second) and when each starts. */
	struct FPawnTossLimb
	{
		const TCHAR* Bone;
		float Held;
		float Flown;
		float Rate;
		float Phase;
	};
	constexpr FPawnTossLimb PawnTossLimbs[] = {
		{TEXT("thigh_l"), 7.0f, 3.0f, 1.9f, 0.0f}, {TEXT("thigh_r"), 7.0f, 3.0f, 1.9f, 0.5f},
		{TEXT("calf_l"), 9.0f, 4.0f, 1.9f, 0.2f}, {TEXT("calf_r"), 9.0f, 4.0f, 1.9f, 0.7f},
		{TEXT("upperarm_l"), 8.0f, 6.0f, 2.3f, 0.1f}, {TEXT("upperarm_r"), 8.0f, 6.0f, 2.7f, 0.6f},
		{TEXT("lowerarm_l"), 9.0f, 6.0f, 2.3f, 0.35f}, {TEXT("lowerarm_r"), 9.0f, 6.0f, 2.7f, 0.85f}};
}

void ASimPawnActor::BeginTossed(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	if (USimPawnAnimInstance* Anim = GetAnim())
	{
		Anim->Inputs.RecoverBlend = 0.0f;
		Anim->Inputs.RecoverPose.Reset();
	}
	RecoverAge = -1.0f;
	bPunt = false;
	if (Bridge.GetDefs() && Now.def.valid())
	{
		SetBodyMassKg(colony::bodyMassKg(Bridge.GetDefs()->get(Now.def), GetBodyScale()));
	}
	StartRagdoll(FVector::ZeroVector);
	if (!bRagdoll)
	{
		return;
	}
	bTossed = true;
	bTossedInJaws = false;
	bGetUpPicked = false;
	bRagdollBlastThrown = true;  // no tether to where its feet would stand
	TossSeconds = 0.0f;
	TossSpin = 0.0f;
	TossLed = FVector::ZeroVector;
	++Tosses;
	// Shot at someone lying there already: the physics may be asleep.
	Body->WakeAllRigidBodies();
}

void ASimPawnActor::UpdateTossed(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle, float DeltaTime, float Speed)
{
	const bool bHeld = Now.heldBy != colony::kNoEntity;
	const bool bLed = bHeld || Now.thrown;
	if (bLed && !bTossed)
	{
		BeginTossed(Bridge, Now);
	}
	if (!bTossed || !Body)
	{
		return;
	}
	if (!bRagdoll)
	{
		bTossed = false;  // something else (carried off, put on a bed) took it out of the physics
		return;
	}
	TossSeconds += DeltaTime;
	RagdollSeconds += DeltaTime;
	if (bRagdollGlued)
	{
		// In the arms of one that flies (UBodyCarrySubsystem): the hold alone moves it, and it goes limp again when let go.
		TossLed = FVector::ZeroVector;
		return;
	}
	if (bLed && Speed > 0.0f)
	{
		if (bHeld && Now.mindHeld)
		{
			bTossedInJaws = true;  // let go of, it turns over as it flies like anything flung
		}
		else if (bHeld && !bTossedInJaws)
		{
			// Bitten across the middle: its head to whichever side of the jaws it is on already.
			bTossedInJaws = true;
			const FVector Along = (Body->GetSocketLocation(TEXT("spine_03")) - Body->GetSocketLocation(TEXT("pelvis"))).GetSafeNormal();
			TossSide = FVector::DotProduct(JawsAcross(Bridge, Now, Middle), Along) >= 0.0 ? 1.0f : -1.0f;
			if (FVector Hold, Shoulders; TalonsOf(Now) && TalonsOf(Now)->GetTalonHold(Hold, Shoulders))
			{
				// By the shoulders instead, whichever way round it was facing: its own right to one foot or the other.
				const FVector Right = Body->GetSocketLocation(TEXT("upperarm_r")) - Body->GetSocketLocation(TEXT("upperarm_l"));
				TossSide = FVector::DotProduct(Right, Shoulders) >= 0.0 ? 1.0f : -1.0f;
			}
		}
		else if (!bHeld && (bTossedInJaws || TossSeconds <= DeltaTime * 1.5f))
		{
			// Off it goes, turning over as it flies: the faster the more, a different way each time.
			bTossedInJaws = false;
			const FVector Go(Now.thrownVx, Now.thrownVy, 0.0);
			TossSpin = FMath::Clamp(static_cast<float>(Go.Size()) * 30.0f * 0.45f, 0.0f, 6.0f) * ((GetUniqueID() + Now.thrownSteps) % 3 == 0 ? -1.0f : 1.0f);
		}
		SteerTossed(Bridge, Now, Middle, DeltaTime, Speed);
		if (!Now.dead && !(Now.downed && !Now.downedAwake))
		{
			StruggleTossed(Now, DeltaTime, bHeld);
		}
		if (bHeld && !Now.mindHeld && !TalonsOf(Now))
		{
			KeepThighsInLane(Bridge, Now, Middle, DeltaTime);  // last, over the kicking; a limp body's too
		}
		return;
	}
	if (bLed)
	{
		return;  // the game is paused
	}
	// Landed, and lying there on its own. Dead, out cold or crawling it is as any other body; else it gets up with the sim.
	UpdateRagdollRest(DeltaTime);
	if (Now.dead || (Now.downed && !Now.crawling))
	{
		bTossed = false;
		Body->bPauseAnims = true;
		return;
	}
	if (Now.downed)
	{
		bTossed = false;
		bPunt = true;  // hurt too badly to stand: it lies a moment, then eases into its crawl
		PuntSeconds = 0.0f;
		Body->bPauseAnims = false;
		return;
	}
	if (Now.knockedDown && !Now.motionClip.valid())
	{
		return;
	}
	// The sim has it get up: from its back or its front, whichever way it lies, the clip turned to lie as it does.
	const FVector Hips = Body->GetSocketLocation(TEXT("pelvis"));
	const FVector Spine = Body->GetSocketLocation(TEXT("spine_03")) - Hips;
	const FVector Right = Body->GetSocketLocation(TEXT("thigh_r")) - Body->GetSocketLocation(TEXT("thigh_l"));
	const FVector Belly = FVector::CrossProduct(Right, Spine);
	bGetUpFromFront = Belly.Z < 0.0;
	bGetUpPicked = true;
	const FVector Facing = bGetUpFromFront ? Spine : -Spine;  // on its front the head is ahead, on its back the feet
	if (Facing.SizeSquared2D() > 25.0)
	{
		Yaw = DrawnYaw = static_cast<float>(Facing.Rotation().Yaw);
		DrawnYawRate = 0.0f;
		SetActorRotation(FRotator(0.0, DrawnYaw + PreviewSpin, 0.0));
	}
	bTossed = false;
	EaseOutOfRagdoll(PawnTossRecoverSeconds);
	++TossRecoveries;
}

const ASimPawnActor* ASimPawnActor::TalonsOf(const colony::ThingView& Now) const
{
	const USimPawnSubsystem* Pawns = Now.heldBy != colony::kNoEntity && !Now.mindHeld ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const ASimPawnActor* Bird = Pawns ? Pawns->FindPawn(Now.heldBy) : nullptr;
	return Bird && Bird->GetHarpy().HasBirdLegs() ? Bird : nullptr;
}

FVector ASimPawnActor::JawsAcross(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle) const
{
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	const ASimAnimalActor* Holder = Animals ? Animals->FindAnimal(Now.heldBy) : nullptr;
	FTransform Mouth;
	FVector2D Lips;
	if (Holder && Holder->GetMouth(Mouth, Lips))
	{
		return Mouth.GetUnitAxis(EAxis::Y);
	}
	FVector Beast;
	if (Bridge.GetBlendedLocation(Now.heldBy, Beast))
	{
		const FVector Ahead = (Middle - Beast).GetSafeNormal2D();
		return FVector(-Ahead.Y, Ahead.X, 0.0);
	}
	return FVector::RightVector;
}

void ASimPawnActor::SteerTossed(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle, float DeltaTime, float Speed)
{
	if (DeltaTime < UE_SMALL_NUMBER || !Body->IsSimulatingPhysics())
	{
		return;
	}
	Body->WakeAllRigidBodies();
	FBodyInstance* Hips = Body->GetBodyInstance(TEXT("pelvis"));
	FBodyInstance* Chest = Body->GetBodyInstance(TEXT("spine_03"));
	if (!Hips || !Hips->IsInstanceSimulatingPhysics())
	{
		return;
	}
	const bool bHeld = Now.heldBy != colony::kNoEntity;
	if (RagdollFloor && FVector::DistSquared2D(Middle, RagdollFloorAnchor) > 2500.0)
	{
		PlaceRagdollFloor(FVector(Middle.X, Middle.Y, RagdollFloorAnchor.Z));
	}
	const FVector Led = TossLed.IsZero() ? Middle : TossLed;
	TossLed = Middle;
	const FVector Going = (Middle - Led) / DeltaTime;  // as the sim moves it, whatever the game's speed
	const auto Lead = [DeltaTime, &Going](FBodyInstance& Part, const FVector& To, float Pull)
	{
		// There within a few frames, moving as it moves: never a jump.
		const FVector Off = To - Part.GetUnrealWorldTransform().GetLocation();
		const FVector Want = Going + Off * FMath::Min(Pull, 1.0f / DeltaTime);
		Part.SetLinearVelocity(Want.GetClampedToMaxSize(PawnTossLeadSpeed), false);
	};
	if (bHeld && Now.mindHeld)
	{
		// Held by a mind (docs/design/abilities.md): nothing grips it anywhere. All of it is carried alike and hardly weighs
		// anything, so arms, legs and head trail behind the way it is swung, drift on when it stops and slowly settle; the back
		// leans over a little and the whole body turns lazily about. Its own kicking and clawing goes on top (StruggleTossed).
		const FVector At = Hips->GetUnrealWorldTransform().GetLocation();
		const FVector HipsGo = Hips->GetUnrealWorldVelocity();
		const FVector Carry = (Going + (Middle - At) * FMath::Min(12.0f, 1.0f / DeltaTime)).GetClampedToMaxSize(PawnTossLeadSpeed) - HipsGo;
		const FVector Weightless(0.0, 0.0, -GetWorld()->GetGravityZ() * 0.93 * DeltaTime);
		const float Settle = FMath::Min(1.0f, 1.6f * DeltaTime);
		const float Clock = TossSeconds * 0.55f + static_cast<float>(GetUniqueID() % 97);
		const FVector Drift(FMath::PerlinNoise1D(Clock) * 0.9, FMath::PerlinNoise1D(Clock + 40.0f) * 0.9, 0.45 + FMath::PerlinNoise1D(Clock + 80.0f) * 0.8);
		// Which way the back wants to lie: up, leaning away from where it is being carried.
		const FVector Back = Chest && Chest->IsInstanceSimulatingPhysics() ? (Chest->GetUnrealWorldTransform().GetLocation() - At).GetSafeNormal() : FVector::UpVector;
		const FVector Lean = (FVector::UpVector - Going.GetClampedToMaxSize(700.0) * 0.0009 + FVector(Drift.X, Drift.Y, 0.0) * 0.35).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(Back, Lean) * 1.5;
		for (FBodyInstance* Part : Body->Bodies)
		{
			if (!Part || !Part->IsInstanceSimulatingPhysics())
			{
				continue;
			}
			const FVector Turn = FVector::CrossProduct(Right + Drift * 0.7, Part->GetUnrealWorldTransform().GetLocation() - At);
			const FVector Relative = Part->GetUnrealWorldVelocity() - HipsGo;
			// The hips are led; the rest follows by its joints and by most of the same push, a little late.
			const double Share = Part == Hips ? 1.0 : 0.80;
			Part->SetLinearVelocity(Carry * Share + Weightless + (Turn - Relative) * Settle, true);
		}
		return;
	}
	if (FVector Hold, Shoulders; bHeld && TalonsOf(Now) && TalonsOf(Now)->GetTalonHold(Hold, Shoulders))
	{
		// In a flyer's talons (docs/design/flight.md): a foot round each upper arm at the shoulder, where they are drawn; the
		// rest of it hangs, trails and swings.
		const float Size = GetBodyScale();
		const FName Arms[] = {TEXT("upperarm_l"), TEXT("upperarm_r")};
		const FVector Across = Shoulders * (TossSide * PawnTossTalonsApartCm * Size);
		for (int32 I = 0; I < 2; ++I)
		{
			FBodyInstance* Arm = Body->GetBodyInstance(Arms[I]);
			if (Arm && Arm->IsInstanceSimulatingPhysics())
			{
				Lead(*Arm, Hold + Across * (I == 0 ? -1.0 : 1.0) - FVector(0.0, 0.0, PawnTossTalonsOverCm * Size), 22.0f);
			}
		}
		return;
	}
	if (bHeld)
	{
		// Between the jaws: hips and chest held to either side of the bite, across it; the rest hangs, swings and whips.
		// The way across turns with its head, so a bite with the head on its side takes a standing body between the teeth and
		// lifts it lying.
		const FVector Across = JawsAcross(Bridge, Now, Middle) * TossSide;
		const float Size = GetBodyScale();
		Lead(*Hips, Middle - Across * (16.0f * Size), 22.0f);
		if (Chest && Chest->IsInstanceSimulatingPhysics())
		{
			Lead(*Chest, Middle + Across * (20.0f * Size), 22.0f);
		}
		return;
	}
	// In flight the whole body goes as the sim's does, every part keeping its own turning and swinging about the middle.
	const FVector To = Middle + FVector(0.0, 0.0, Now.thrownLift < 0.35f ? PawnTossLyingCm : 0.0f);
	const FVector Off = To - Hips->GetUnrealWorldTransform().GetLocation();
	const FVector Change = (Going + Off * FMath::Min(9.0f, 1.0f / DeltaTime)).GetClampedToMaxSize(PawnTossLeadSpeed) - Hips->GetUnrealWorldVelocity();
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, FVector(Now.thrownVx, Now.thrownVy, 0.0)).GetSafeNormal();
	const FVector Centre = Hips->GetUnrealWorldTransform().GetLocation();
	for (FBodyInstance* Part : Body->Bodies)
	{
		if (!Part || !Part->IsInstanceSimulatingPhysics())
		{
			continue;
		}
		FVector Add = Change;
		if (TossSpin != 0.0f)
		{
			Add += FVector::CrossProduct(Axis * TossSpin, Part->GetUnrealWorldTransform().GetLocation() - Centre);
			Part->SetAngularVelocityInRadians(Axis * TossSpin, true);
		}
		Part->SetLinearVelocity(Add, true);
	}
	TossSpin = 0.0f;
}

void ASimPawnActor::KeepThighsInLane(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle, float DeltaTime)
{
	if (DeltaTime < UE_SMALL_NUMBER || !Body->IsSimulatingPhysics())
	{
		return;
	}
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	const ASimAnimalActor* Holder = Animals ? Animals->FindAnimal(Now.heldBy) : nullptr;
	FTransform Mouth;
	FVector2D Lips = FVector2D::ZeroVector;
	const bool bMouth = Holder && Holder->GetMouth(Mouth, Lips) && Lips.X > 0.0;
	// The hips hang on the far side of the bite from the chest, so both legs go out that way. Below the knee they are free.
	const double Side = -TossSide;
	const FVector Straight = JawsAcross(Bridge, Now, Middle) * Side;
	const TCHAR* const Thighs[] = {TEXT("thigh_l"), TEXT("thigh_r")};
	const TCHAR* const Knees[] = {TEXT("calf_l"), TEXT("calf_r")};
	const FVector Roots[] = {Body->GetSocketLocation(Thighs[0]), Body->GetSocketLocation(Thighs[1])};
	const bool bLeftAhead = bMouth && Mouth.InverseTransformPositionNoScale(Roots[0]).X >= Mouth.InverseTransformPositionNoScale(Roots[1]).X;
	for (int32 I = 0; I < 2; ++I)
	{
		FBodyInstance* Part = Body->GetBodyInstance(FName(Thighs[I]));
		if (!Part || !Part->IsInstanceSimulatingPhysics())
		{
			continue;
		}
		FVector Lane = Straight;
		if (bMouth)
		{
			// Toward the gap between the lips, which is lower than the hips lie; the two side by side, never one on the other.
			const FVector From = Mouth.InverseTransformPositionNoScale(Roots[I]);
			const double Beside = PawnTossThighsApartCm * GetBodyScale() * ((I == 0) == bLeftAhead ? 1.0 : -1.0);
			const double Out = FMath::Max(Lips.X, From.Y * Side + PawnTossThighsApartCm);  // hips out past the lips already: still outward
			Lane = Mouth.TransformVectorNoScale(FVector(Beside, Out * Side - From.Y, Lips.Y - From.Z)).GetSafeNormal(UE_SMALL_NUMBER, Straight);
		}
		const FVector Along = (Body->GetSocketLocation(Knees[I]) - Roots[I]).GetSafeNormal();
		const double Cosine = FVector::DotProduct(Along, Lane);
		if (Along.IsNearlyZero() || Cosine >= PawnTossLaneCosine)
		{
			continue;
		}
		// Turned back to the edge of the lane by the shortest way (any way, if it points right against it), within the frame: a
		// slower pull lags behind the shaking and lets the leg through the lip.
		const FVector Axis = FVector::CrossProduct(Along, Lane).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const double Over = FMath::Acos(FMath::Clamp(Cosine, -1.0, 1.0)) - FMath::Acos(static_cast<double>(PawnTossLaneCosine));
		const double Want = FMath::Min(Over / DeltaTime, 30.0);
		const double Has = FVector::DotProduct(Part->GetUnrealWorldAngularVelocityInRadians(), Axis);
		if (Has < Want)
		{
			// About the hip, not about its own middle, or the joint would eat half of it.
			const FVector Turn = Axis * (Want - Has);
			Part->SetAngularVelocityInRadians(Turn, true);
			Part->SetLinearVelocity(FVector::CrossProduct(Turn, Part->GetCOMPosition() - Roots[I]), true);
		}
	}
}

void ASimPawnActor::StruggleTossed(const colony::ThingView& Now, float DeltaTime, bool bHeld)
{
	// Kicking, clawing and bracing, as short swings on the limbs' own joints over the limp body: weaker the worse it is hurt
	// and once it only slides along the ground.
	const float Strength = FMath::Clamp(0.25f + 0.75f * Now.wholeHealth, 0.25f, 1.0f) * (!bHeld && Now.thrownLift < 0.3f ? 0.25f : 1.0f);
	const FVector Spine = (Body->GetSocketLocation(TEXT("spine_03")) - Body->GetSocketLocation(TEXT("pelvis"))).GetSafeNormal();
	const FVector Right = (Body->GetSocketLocation(TEXT("thigh_r")) - Body->GetSocketLocation(TEXT("thigh_l"))).GetSafeNormal();
	if (Spine.IsNearlyZero() || Right.IsNearlyZero())
	{
		return;
	}
	for (const FPawnTossLimb& Limb : PawnTossLimbs)
	{
		FBodyInstance* Part = Body->GetBodyInstance(FName(Limb.Bone));
		if (!Part || !Part->IsInstanceSimulatingPhysics())
		{
			continue;
		}
		// A uneven beat of its own, so no two limbs keep time.
		const float T = TossSeconds * Limb.Rate + Limb.Phase;
		const float Beat = FMath::Sin(UE_TWO_PI * T) + 0.5f * FMath::Sin(UE_TWO_PI * (T * 1.7f + Limb.Phase));
		const FVector Want = Right * (Beat * (bHeld ? Limb.Held : Limb.Flown) * Strength);
		const FVector Has = Part->GetUnrealWorldAngularVelocityInRadians();
		// Eased toward it by about a tenth of a second of muscle, about the hips' own axis only: the rest is the physics'.
		const double Short = FVector::DotProduct(Want - Has, Right);
		Part->SetAngularVelocityInRadians(Right * (Short * FMath::Min(1.0f, DeltaTime * 9.0f)), true);
	}
}

void ASimPawnActor::KickFlesh(const FVector& At, const FVector& Velocity, float RadiusCm)
{
	if (UMakeHumanAnimInstance* Soft = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr)
	{
		Soft->AddHitKick(At, Velocity, RadiusCm);
		++FleshKicks;
	}
}

void ASimPawnActor::BlastFlesh(const FVector& Centre, float Speed, float RadiusCm)
{
	if (UMakeHumanAnimInstance* Soft = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr)
	{
		Soft->AddBlastKick(Centre, Speed, RadiusCm);
		++FleshKicks;
	}
}

void ASimPawnActor::PushRagdollAt(const FVector& At, const FVector& Impulse)
{
	if (!bRagdoll || !Body || !Body->IsSimulatingPhysics())
	{
		return;
	}
	// A velocity change, so a light limb and the heavy pelvis jolt alike: the bone struck takes it all, the rest of the
	// body a little (sneed 2026-11-22: "corpses need to wriggle, have ragdoll physics when hit, not just lie still").
	const FName Bone = Body->FindClosestBone(At, nullptr, 0.0f, true);
	Body->WakeAllRigidBodies();
	// The ground takes what drives a lying body down into it: only the part along or away from the ground is kept.
	FVector Push = Impulse * GetPushShare();  // sized for a 70 kg person: a heavier body moves less
	const double Into = FVector::DotProduct(Push, RagdollGroundNormal);
	if (Into < 0.0)
	{
		Push -= RagdollGroundNormal * Into;
	}
	if (!Bone.IsNone())
	{
		Body->AddImpulse(Push, Bone, true);
	}
	Body->AddImpulse(Push * 0.15f, NAME_None, true);
	RagdollSeconds = 0.0f;
	RagdollStillSeconds = 0.0f;
	RagdollCreepSeconds = 0.0f;
	++RagdollHitPushes;
}

bool ASimPawnActor::IsRagdollAsleep() const
{
	return bRagdoll && Body && Body->IsSimulatingPhysics() && !Body->RigidBodyIsAwake();
}

bool ASimPawnActor::GetRagdollPelvis(FVector& OutLocation) const
{
	if (!bRagdoll)
	{
		return false;
	}
	OutLocation = Body->DoesSocketExist(TEXT("pelvis")) ? Body->GetSocketLocation(TEXT("pelvis")) : Body->GetComponentLocation();
	return true;
}

bool ASimPawnActor::TraceDrawnBody(const FVector& From, const FVector& To, FVector& OutHit)
{
	if (!Body || !Body->GetSkeletalMeshAsset())
	{
		return false;
	}
	if (!Body->GetPhysicsAsset())
	{
		if (UPhysicsAsset* Asset = LoadObject<UPhysicsAsset>(nullptr, PawnRagdollPhysicsAssetPath))
		{
			Body->SetPhysicsAsset(Asset, false);
		}
	}
	if (!Body->GetPhysicsAsset())
	{
		return false;
	}
	// March along the line in 1.5 cm steps; the first step on or in a shape is the skin.
	const FVector Line = To - From;
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(static_cast<float>(Line.Size()) / 1.5f), 1, 200);
	for (int32 i = 0; i <= Steps; ++i)
	{
		const FVector At = From + Line * (static_cast<double>(i) / Steps);
		FClosestPointOnPhysicsAsset Closest;
		if (Body->GetClosestPointOnPhysicsAsset(At, Closest, false) && Closest.Distance <= 0.75f)
		{
			OutHit = At;
			return true;
		}
	}
	return false;
}

USkeletalMeshComponent* ASimPawnActor::GetDecalMesh() const
{
	// The body that is drawn: a MakeHuman body hides the MetaHuman, so wounds and blood stuck to that would never show.
	if (MakeHumanMesh)
	{
		return MakeHumanMesh.Get();
	}
	return MetaHumanBody ? MetaHumanBody.Get() : Body.Get();
}

bool ASimPawnActor::TraceDrawnBody(const FVector& Start, const FVector& Direction, double MaxCm, DrawnHit::FResult& Out, bool& bOutHasSkeleton) const
{
	bOutHasSkeleton = false;
	const USkeletalMeshComponent* Mesh = GetDecalMesh();
	if (Mesh && !DrawnHit::HasSkeleton(*Mesh))
	{
		Mesh = Body.Get();
	}
	if (!Mesh || !DrawnHit::HasSkeleton(*Mesh))
	{
		return false;
	}
	bOutHasSkeleton = true;
	if (IsHidden())
	{
		return false;
	}
	return DrawnHit::Trace(*Mesh, GetBodyScale(), Start, Direction, MaxCm, Out);
}

double ASimPawnActor::DistanceToDrawnBodyCm(const FVector& Point) const
{
	const USkeletalMeshComponent* Mesh = GetDecalMesh();
	if (Mesh && !DrawnHit::HasSkeleton(*Mesh))
	{
		Mesh = Body.Get();
	}
	return Mesh && DrawnHit::HasSkeleton(*Mesh) ? DrawnHit::DistanceCm(*Mesh, GetBodyScale(), Point) : -1.0;
}

// sneed 2026-12-04: "since there's different sizes heights how will you do this without it glitching". Closed loop on the
// drawn bodies, not set numbers: every frame both heads are measured where the animation really puts them (whatever the
// clip, height or build), and each upper body turns about spine_01 by the small angle that moves its head towards the
// meeting point. The taller one does the lowering (the forward share grows with the height gap and the drop is all
// theirs); both close the forward gap. A lean of t degrees moves the head forward r cos t and down r sin t per radian,
// r the measured spine-to-head length, so the step is the least-squares answer for both errors at once, damped so the
// heads ease together over about half a second and never overshoot through each other.
bool ASimPawnActor::GetFitBody(colony::pairfit::Body& Out) const
{
	const USkeletalMeshComponent* Mesh = GetDecalMesh();
	static const FName PairBones[] = {TEXT("pelvis"), TEXT("spine_03"), TEXT("neck_01"), TEXT("head"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"),
		TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("middle_01_l"), TEXT("middle_01_r"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r")};
	colony::arm::V3* const PairJoints[] = {&Out.pelvis, &Out.chest, &Out.neck, &Out.head, &Out.shoulder[0], &Out.shoulder[1], &Out.elbow[0], &Out.elbow[1],
		&Out.wrist[0], &Out.wrist[1], &Out.knuckle[0], &Out.knuckle[1], &Out.hip[0], &Out.hip[1], &Out.knee[0], &Out.knee[1]};
	static_assert(UE_ARRAY_COUNT(PairBones) == UE_ARRAY_COUNT(PairJoints), "one joint for each bone");
	if (!Mesh)
	{
		return false;
	}
	for (int32 I = 0; I < UE_ARRAY_COUNT(PairBones); ++I)
	{
		if (Mesh->GetBoneIndex(PairBones[I]) == INDEX_NONE)
		{
			return false;
		}
		*PairJoints[I] = PawnFitV(Mesh->GetBoneLocation(PairBones[I]));
	}
	// Ahead = right x up, both along the body itself (it may lie or hang).
	Out.front = colony::arm::normal(colony::arm::cross(colony::arm::sub(Out.shoulder[1], Out.shoulder[0]), colony::arm::sub(Out.neck, Out.pelvis)));
	Out.size = 100.0 * GetBodyScale();
	Out.girth = GetBodyGirth();
	return true;
}

TArray<TPair<FName, float>> ASimPawnActor::GetShapeSliders() const
{
	TArray<TPair<FName, float>> Out;
	if (MakeHumanMesh)
	{
		for (const TPair<FName, float>& One : MakeHumanMesh->GetMorphTargetCurves())
		{
			if (FMath::Abs(One.Value) >= 0.01f && !LiveFaceSet.Contains(One.Key) && !FaceBase.Contains(One.Key))
			{
				Out.Add(One);
			}
		}
	}
	return Out;
}

bool ASimPawnActor::GetBodyTubes(std::vector<colony::unclip::Tube>& Out, std::vector<unsigned char>& OutTrunk) const
{
	const USkeletalMesh* Asset = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	const BodyTubes::FBody* Mine = Asset ? BodyTubes::Of(*Asset, GetShapeSliders()) : nullptr;
	if (!Mine)
	{
		return false;
	}
	BodyTubes::PlaceDrawn(*MakeHumanMesh, *Mine, Out);
	OutTrunk = Mine->Trunk;
	return !Out.empty();
}

namespace
{
	/** An animal's body as rounded tubes, as it is drawn now (docs/design/no-clipping.md). False while it isn't drawn or measured yet. */
	bool PawnAnimalTubes(const UWorld* World, colony::Entity Animal, std::vector<colony::unclip::Tube>& Out)
	{
		const USimAnimalSubsystem* Beasts = World && Animal != colony::kNoEntity ? World->GetSubsystem<USimAnimalSubsystem>() : nullptr;
		const ASimAnimalActor* Beast = Beasts ? Beasts->FindAnimal(Animal) : nullptr;
		const USkeletalMeshComponent* BeastMesh = Beast ? Beast->GetBody() : nullptr;
		const USkeletalMesh* BeastAsset = BeastMesh ? BeastMesh->GetSkeletalMeshAsset() : nullptr;
		const BodyTubes::FBody* Measured = BeastAsset ? BodyTubes::Of(*BeastAsset, TArray<TPair<FName, float>>()) : nullptr;
		if (!Measured)
		{
			return false;
		}
		BodyTubes::PlaceDrawn(*BeastMesh, *Measured, Out);
		return !Out.empty();
	}
}

void ASimPawnActor::UpdateUnclip(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	FUnclipInput Input;
	const UWorld* World = GetWorld();
	const USkeletalMesh* Asset = MakeHumanMesh->GetSkeletalMeshAsset();
	if (!bRagdoll && World && Asset && UMakeHumanAnimInstance::UnclipReaches(*World, GetActorLocation()))
	{
		Input.Body = BodyTubes::Of(*Asset, GetShapeSliders());
	}
	if (Input.Body)
	{
		// Whoever it holds, hugs, tends or kisses: each gives way by half, but one that lies limp gives none.
		const colony::MotionView* View = PawnMotionView(Bridge, Now);
		// The two of an execution likewise, once their scene plays: a knee, a foot or an elbow lies on the other, never in it.
		const colony::Entity Slain = IsInMotionClip() || bRagdoll ? (Now.executing != colony::kNoEntity ? Now.executing : Now.executedBy) : colony::kNoEntity;
		const colony::Entity With = View && View->with != colony::kNoEntity ? View->with : PawnIsKissing(Bridge, Now) ? Now.talkWith : Slain;
		const USimPawnSubsystem* Pawns = With != colony::kNoEntity ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
		const ASimPawnActor* Partner = Pawns ? Pawns->FindPawn(With) : nullptr;
		FUnclipInput::FOther Theirs;
		if (Partner && Partner != this && FVector::DistSquared(Partner->GetActorLocation(), GetActorLocation()) < FMath::Square(300.0) && Partner->GetBodyTubes(Theirs.Tubes, Theirs.Trunk))
		{
			Theirs.Share = Partner->bRagdoll ? 1.0 : 0.5;
			Input.Others.push_back(MoveTemp(Theirs));
		}
		// Under a flurry: arms flung forward by the blows go round whoever strikes them, all of the way; the blows themselves stay as they are.
		for (const colony::MartialView& Move : Bridge.GetCurrentSnapshot().martial)
		{
			const bool bAtMe = Move.kind == static_cast<uint8>(colony::AbilityKind::Flurry) && !Move.targets.empty() && Move.targets.front() == Thing && Move.pawn != With;
			const USimPawnSubsystem* Fighters = bAtMe ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
			const ASimPawnActor* Striker = Fighters ? Fighters->FindPawn(Move.pawn) : nullptr;
			FUnclipInput::FOther Close;
			if (Striker && Striker != this && FVector::DistSquared(Striker->GetActorLocation(), GetActorLocation()) < FMath::Square(300.0) && Striker->GetBodyTubes(Close.Tubes, Close.Trunk))
			{
				Close.Share = 1.0;
				Input.Others.push_back(MoveTemp(Close));
			}
		}
		// An animal it pets: it gives way, the animal stands where the sim has it.
		FUnclipInput::FOther Pet;
		if (With != colony::kNoEntity && !Partner && PawnAnimalTubes(World, With, Pet.Tubes))
		{
			Pet.Trunk.assign(Pet.Tubes.size(), 0);
			Input.Others.push_back(MoveTemp(Pet));
		}
		// What it rides: legs beside the barrel, not in it. The hips stay in the saddle.
		FUnclipInput::FOther Back;
		if (PawnAnimalTubes(World, Now.mount, Back.Tubes))
		{
			Back.Trunk.assign(Back.Tubes.size(), 0);
			// A thick body sits higher: measured on what is drawn, less what it is raised by already.
			std::vector<colony::unclip::Tube> Own;
			BodyTubes::PlaceDrawn(*MakeHumanMesh, *Input.Body, Own);
			if (Anim->IsSeated() && LastSeat.bSet && Own.size() == Input.Body->Rig.tubes().size())
			{
				const FVector SeatUp = LastSeat.Frame.GetUnitAxis(EAxis::Z);
				const colony::arm::V3 Down = BodyTubes::V(SeatUp * -SeatRiseCm);
				for (colony::unclip::Tube& Tube : Own)
				{
					Tube.a = colony::arm::add(Tube.a, Down);
					Tube.b = colony::arm::add(Tube.b, Down);
				}
				const double Want = colony::unclip::seatRise(Input.Body->Rig, Own, colony::unclip::Other{Back.Tubes.data(), static_cast<int>(Back.Tubes.size()), 1.0, nullptr},
					BodyTubes::V(SeatUp), 1.5, 15.0);
				SeatRiseCm = FMath::FInterpTo(SeatRiseCm, Want, static_cast<double>(Rim3DSlowTime::BodySeconds(World, Thing, World->GetDeltaSeconds())), 4.0);
			}
			Input.Others.push_back(MoveTemp(Back));
		}
		Input.bMayShift = !Anim->IsSeated() && Now.posture != colony::PawnPosture::Lie;
	}
	Anim->SetUnclip(MoveTemp(Input));
}

void ASimPawnActor::PutClipArms(colony::pairfit::Body& Mine) const
{
	if (!Body || Body->GetBoneIndex(TEXT("hand_l")) == INDEX_NONE)
	{
		return;
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
		const auto Along = [this, S](const TCHAR* From, const TCHAR* To)
		{
			const FVector A = Body->GetBoneLocation(FName(*FString::Printf(TEXT("%s_%s"), From, S)));
			return PawnFitV((Body->GetBoneLocation(FName(*FString::Printf(TEXT("%s_%s"), To, S))) - A).GetSafeNormal());
		};
		using namespace colony::arm;
		const double Upper = length(sub(Mine.elbow[Side], Mine.shoulder[Side]));
		const double Lower = length(sub(Mine.wrist[Side], Mine.elbow[Side]));
		const double Palm = length(sub(Mine.knuckle[Side], Mine.wrist[Side]));
		Mine.elbow[Side] = add(Mine.shoulder[Side], mul(Along(TEXT("upperarm"), TEXT("lowerarm")), Upper));
		Mine.wrist[Side] = add(Mine.elbow[Side], mul(Along(TEXT("lowerarm"), TEXT("hand")), Lower));
		Mine.knuckle[Side] = add(Mine.wrist[Side], mul(Along(TEXT("hand"), TEXT("middle_01")), Palm));
	}
}

bool ASimPawnActor::GetClipHand(bool bRight, colony::holds::Hand& Out) const
{
	colony::pairfit::Body Mine;
	if (!Body || !GetFitBody(Mine) || !FaceHold::HandOf(*this, bRight, Out))
	{
		return false;
	}
	const TCHAR* S = bRight ? TEXT("r") : TEXT("l");
	const auto Joint = [this, S](const TCHAR* Of) { return FName(*FString::Printf(TEXT("%s_%s"), Of, S)); };
	for (const TCHAR* Of : {TEXT("hand"), TEXT("index_01"), TEXT("index_02"), TEXT("index_03"), TEXT("middle_01"), TEXT("middle_02"), TEXT("pinky_01"), TEXT("thumb_03")})
	{
		if (Body->GetBoneIndex(Joint(Of)) == INDEX_NONE)
		{
			return true;  // no such mannequin: as it is drawn
		}
	}
	PutClipArms(Mine);
	const FVector Palm0 = Body->GetBoneLocation(Joint(TEXT("hand")));
	const double Was = FVector::Dist(Palm0, Body->GetBoneLocation(Joint(TEXT("middle_01"))));
	if (Was < 0.1)
	{
		return true;
	}
	using namespace colony::arm;
	const int32 Side = bRight ? 1 : 0;
	const double Grown = length(sub(Mine.knuckle[Side], Mine.wrist[Side])) / Was;
	const auto At = [&](const TCHAR* Of) { return add(Mine.wrist[Side], mul(PawnFitV(Body->GetBoneLocation(Joint(Of)) - Palm0), Grown)); };
	Out.wrist = Mine.wrist[Side];
	Out.index1 = At(TEXT("index_01"));
	Out.index2 = At(TEXT("index_02"));
	Out.index3 = At(TEXT("index_03"));
	Out.middle1 = At(TEXT("middle_01"));
	Out.middle2 = At(TEXT("middle_02"));
	Out.pinky1 = At(TEXT("pinky_01"));
	Out.thumb3 = At(TEXT("thumb_03"));
	return true;
}

bool ASimPawnActor::UpdateExecutionHands(const colony::ThingView& Now, UMakeHumanAnimInstance& Anim)
{
	const UExecutionSubsystem* Executions = Now.executing != colony::kNoEntity && !bRagdoll && IsInMotionClip() ? UExecutionSubsystem::Get(GetWorld()) : nullptr;
	colony::pairfit::Body Mine;
	colony::execfit::Shift Shift;
	bool bHas = false;
	if (Executions && Executions->GetContacts(Now) && GetFitBody(Mine))
	{
		PutClipArms(Mine);
		bHas = Executions->GetHandShift(Now, Mine, Shift);
	}
	if (!bHas && !bExecutionHands)
	{
		return false;
	}
	bExecutionHands = bHas;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Anim.SetPairShift(Side == 1, bHas ? static_cast<float>(Shift.weight[Side]) : 0.0f, PawnFitF(Shift.hand[Side]));
	}
	return bHas;
}

void ASimPawnActor::UpdatePairFit(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (Anim && UpdateExecutionHands(Now, *Anim))
	{
		return;
	}
	const colony::MotionView* View = PawnMotionView(Bridge, Now);
	const colony::MotionTrack::Frame& Frame = MotionTrack.now();
	const bool bAtIt = View && View->with != colony::kNoEntity && MotionTrack.atMain() && Frame.take >= 0;
	if (!Anim || (!bAtIt && !bPairFitOn))
	{
		return;
	}
	if (bRagdoll)
	{
		PairFollow.reset();
	}
	USimPawnSubsystem* Pawns = bAtIt && !bRagdoll && GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const ASimPawnActor* Partner = Pawns ? Pawns->FindPawn(View->with) : nullptr;
	const colony::MotionBook* Book = Pawns ? &Pawns->GetMotionBook() : nullptr;
	const colony::WorkMotion* Motion = Book ? Book->find(MotionTrack.playing()) : nullptr;
	colony::pairfit::Body Mine;
	colony::pairfit::Body Theirs;
	const bool bMine = Motion && static_cast<size_t>(Frame.take) < Book->takes.size() && GetFitBody(Mine);
	if (bMine)
	{
		PutClipArms(Mine);
	}
	std::vector<colony::unclip::Tube> Animal;
	if (bMine && Partner && Partner->GetFitBody(Theirs))
	{
		const colony::MotionTake& Take = Book->takes[static_cast<size_t>(Frame.take)];
		PairFollow.step(Mine, Theirs, View->side == static_cast<uint8>(colony::MotionSide::Partner) ? 1 : 0, Motion->touches, Frame.time, Take.seconds, Take.loop,
			colony::arm::V3{0.0, 0.0, 1.0}, 1.0, GameDelta);
	}
	else if (bMine && !Partner && !Motion->strokes.empty() && PawnAnimalTubes(GetWorld(), View->with, Animal))
	{
		// Hands on a dog's or cat's back, as high as this one's is.
		const colony::MotionTake& Take = Book->takes[static_cast<size_t>(Frame.take)];
		PairFollow.stroke(Mine, Animal, Motion->strokes, Frame.time, Take.seconds, Take.loop, colony::arm::V3{0.0, 0.0, 1.0}, GameDelta);
	}
	else
	{
		PairFollow.release(GameDelta);
	}
	const colony::pairfit::Fit& Fit = PairFollow.now();
	bPairFitOn = bAtIt || !PairFollow.idle();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::pairfit::HandGoal& Hand = Fit.hand[Side];
		if (bHandsCarry && Hand.weight <= 0.0)
		{
			continue;
		}
		Anim->SetPairHand(Side == 1, static_cast<float>(Hand.weight), PawnFitF(Hand.wrist), PawnFitF(Hand.frame.fingers), PawnFitF(Hand.frame.palm), PawnFitF(PairFollow.pole(Side)));
	}
	Anim->SetHeadTip(static_cast<float>(Fit.nod), static_cast<float>(Fit.aside));
}

bool ASimPawnActor::GetLips(FVector& Out, FVector& OutAhead) const
{
	const USkeletalMesh* Asset = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	static const FName LipsHead(TEXT("head"));
	const BodyTubes::FBody* Mine = Asset && MakeHumanMesh->GetBoneIndex(LipsHead) != INDEX_NONE ? BodyTubes::Of(*Asset, GetShapeSliders()) : nullptr;
	if (!Mine || Mine->LipsAhead.IsNearlyZero())
	{
		return false;
	}
	const FTransform Skull = MakeHumanMesh->GetSocketTransform(LipsHead, RTS_World);
	Out = Skull.TransformPosition(Mine->Lips);
	OutAhead = Skull.TransformVectorNoScale(Mine->LipsAhead);
	return true;
}

void ASimPawnActor::UpdateHandToFace(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	// The clip was filmed on somebody else: its hand stops where that mouth was. Moved by what is missing, and only while the
	// thing is at the face (the takes' `draws`), so the rest of the movement stays as it was filmed.
	constexpr float ToFaceMostCm = 25.0f;
	constexpr float ToTheirsMostCm = 40.0f;  // a short one's flame up to a tall one's smoke
	UMakeHumanAnimInstance* Anim = MakeHumanMesh && (Now.motionTool || bHandToFace) ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	const colony::MotionTrack::Frame& Frame = MotionTrack.now();
	USimPawnSubsystem* Pawns = Now.motionTool && !bRagdoll && Frame.take >= 0 && GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const colony::MotionBook* Book = Pawns ? &Pawns->GetMotionBook() : nullptr;
	const colony::WorkMotion* Motion = Book ? Book->find(MotionTrack.playing()) : nullptr;
	FaceHold::FThing Held;
	FaceHold::FPlaced Placed;
	colony::pairfit::Body Drawn;
	float Near = 0.0f;
	const colony::MotionTake* Take = Motion && static_cast<size_t>(Frame.take) < Book->takes.size() ? &Book->takes[static_cast<size_t>(Frame.take)] : nullptr;
	const uint32 Who = static_cast<uint32>(entt::to_integral(Now.id));
	if (Take && Take->inHand(MotionTrack.atMain(), Frame.time) && FaceHold::Of(Bridge.GetDefs().get(), FaceHold::RowFor(Bridge.GetDefs().get(), FaceHold::ToolOf(*Motion, *Take), Who), Held))
	{
		Near = FaceHold::NearOf(*Take, Frame.time);
	}
	const bool bDoes = Take && Held.Hold != colony::holds::Hold::None && (Near > 0.0f || Take->otherNear(Frame.time) > 0.0f) && GetFitBody(Drawn) && FaceHold::Place(*this, Held, 1.0f, Placed);
	if (!bDoes)
	{
		if (bHandToFace && !bPairFitOn)
		{
			Anim->SetPairShift(true, 0.0f);
			Anim->SetPairShift(false, 0.0f);
		}
		bHandToFace = false;
		LipsRound = 0.0f;
		return;
	}
	bHandToFace = true;
	const bool bLights = Take->lights.to > 0.0f;
	LipsRound = Held.Goal == colony::holds::Goal::Lips && !bLights ? Near : 0.0f;
	// Where it would be with the hand as the clip has it.
	colony::pairfit::Body Clip = Drawn;
	PutClipArms(Clip);
	const FVector Meets = Placed.Meets + PawnFitF(Clip.wrist[1]) - PawnFitF(Drawn.wrist[1]);
	if (bLights)
	{
		// A light for somebody else: the flame under the end of their smoke, the other hand still round it.
		const colony::MotionView* View = PawnMotionView(Bridge, Now);
		const ASimPawnActor* Partner = View ? Pawns->FindPawn(View->with) : nullptr;
		FVector End = FVector::ZeroVector;
		const bool bThere = Partner && FaceHold::EndOf(*Partner, Bridge.GetDefs().get(), *Book, static_cast<uint32>(entt::to_integral(View->with)), End);
		End.Z -= bThere && Held.bFlame ? 1.2 * GetBodyScale() : 0.0;
		const FVector Along = bThere ? (End - Meets).GetClampedToMaxSize(ToTheirsMostCm) : FVector::ZeroVector;
		Anim->SetPairShift(true, bThere ? Near : 0.0f, Along);
		Anim->SetPairShift(false, bThere ? Near : 0.0f, Along);
		return;
	}
	Anim->SetPairShift(true, Near, (Placed.Goal - Meets).GetClampedToMaxSize(ToFaceMostCm));
	// The lighter to its end, the mirror under the tube, a second hand round the cup: the other hand, the same way.
	FaceHold::FOther Other;
	FaceHold::FPlaced Here;
	const bool bOther = FaceHold::Place(*this, Held, Near, Here) && FaceHold::PlaceOther(*this, Bridge.GetDefs().get(), *Take, Frame.time, Who, Held, Here, Other) && Other.Near > 0.0f;
	const FVector OtherMeets = Other.Placed.Meets + PawnFitF(Clip.wrist[0]) - PawnFitF(Drawn.wrist[0]);
	if (bOther || !bPairFitOn)
	{
		Anim->SetPairShift(false, bOther ? Other.Near : 0.0f, bOther ? (Other.Placed.Goal - OtherMeets).GetClampedToMaxSize(ToFaceMostCm) : FVector::ZeroVector);
	}
}

FVector ASimPawnActor::PlaceOverPoolEdge(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::MotionView& View, const colony::PoolMove& Move, float HipsCm)
{
	// The clip was laid against the pool: its origin stands a clip's own 1.2 m under the edge stones' top. Scaled with the body
	// about that edge, a small body and a big one both keep their hands and feet on it.
	const float OutX = View.faceX * Move.faces();
	const float OutY = View.faceY * Move.faces();
	const FVector Edge = Bridge.SimToWorld(View.x, View.y, Now.level);
	const FVector Stones = Bridge.SimToWorld(View.x + OutX * 0.2f, View.y + OutY * 0.2f, Now.level);
	const FVector Out = FVector(Stones.X - Edge.X, Stones.Y - Edge.Y, 0.0).GetSafeNormal();
	const double Grown = HipsCm / 100.0 / FMath::Max(static_cast<double>(Move.hipsM), 0.1);
	PoolHold.Move = Move.stroke;
	if (PoolHold.Rule.stroke != Move.stroke)
	{
		PoolHold.Rule = Move;
	}
	PoolHold.Seconds = View.sync;
	PoolHold.Size = Grown / colony::kPoolGrown;
	PoolHold.Ahead = Out * Move.faces();
	PoolHold.Origin = FVector(Edge.X, Edge.Y, Stones.Z + colony::kPoolStoneM * 100.0) - (Move.ladder ? FVector::ZeroVector : Out * (colony::kPoolNoseM * 100.0));
	const double Rise = colony::poolmove::seatRiseM(Move, GetBodyGirth()) * 100.0;
	const FVector ClipOrigin = PoolHold.Origin + FVector(0.0, 0.0, Rise - colony::kPoolClipDeckM * Grown * 100.0);
	return GetActorRotation().UnrotateVector(ClipOrigin - GetActorLocation());
}

void ASimPawnActor::HoldPoolEdge(float GameDelta)
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim || (PoolHold.Move == colony::SwimStroke::None && PoolHold.Weight <= 0.0f))
	{
		return;
	}
	const bool bOver = PoolHold.Move != colony::SwimStroke::None && !bRagdoll;
	// With the clip as it comes in; let go of over a fifth of a second when it is done.
	PoolHold.Weight = bOver ? PoolHold.Shown : FMath::Max(0.0f, bRagdoll ? 0.0f : PoolHold.Weight - GameDelta * 5.0f);
	colony::pairfit::Body Mine;
	if (PoolHold.Weight <= 0.0f || PoolHold.Rule.stroke == colony::SwimStroke::None || !GetFitBody(Mine))
	{
		PoolHold.Weight = 0.0f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Anim->SetPairHand(Side == 1, 0.0f);
			Anim->SetFootGoal(Side == 1, 0.0f);
		}
		return;
	}
	const FVector Up = FVector::UpVector;
	const FVector Left = FVector::CrossProduct(PoolHold.Ahead, Up);
	const auto Way = [&](const colony::arm::V3& V) { return Left * V.x - PoolHold.Ahead * V.y + Up * V.z; };
	const colony::PoolMove& Rule = PoolHold.Rule;
	const colony::poolmove::Contacts Holds = colony::poolmove::contacts(Rule, PoolHold.Seconds, PoolHold.Size);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		colony::poolmove::Hand Hand = Holds.hand[Side];
		const FVector From = (PawnFitF(Mine.shoulder[Side]) - PoolHold.Origin) / 100.0;
		const colony::arm::V3 Shoulder{FVector::DotProduct(From, Left), -FVector::DotProduct(From, PoolHold.Ahead), From.Z};
		const double UpperM = colony::arm::length(colony::arm::sub(Mine.elbow[Side], Mine.shoulder[Side])) / 100.0;
		const double ForeM = colony::arm::length(colony::arm::sub(Mine.wrist[Side], Mine.elbow[Side])) / 100.0;
		colony::poolmove::settle(Rule, Hand, Shoulder, UpperM, ForeM, PoolHold.Size);
		Anim->SetPairHand(Side == 1, static_cast<float>(Hand.weight) * PoolHold.Weight, PoolHold.Origin + Way(Hand.wrist) * 100.0, Way(Hand.fingers), Way(Hand.palm), Way(Hand.elbow));
		const colony::poolmove::Foot& Foot = Holds.foot[Side];
		const FVector Sole = PoolHold.Origin + (Way(Foot.ankle) - Up * Foot.soleM) * 100.0;
		Anim->SetFootGoal(Side == 1, static_cast<float>(Foot.weight) * PoolHold.Weight, Sole, Way(Holds.knee));
	}
}

bool ASimPawnActor::PutClipLegs(colony::pairfit::Body& Mine, colony::bound::Feet& Feet) const
{
	const USkeletalMeshComponent* Mesh = GetDecalMesh();
	if (!Mesh || !Body || Body->GetBoneIndex(TEXT("foot_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("foot_l")) == INDEX_NONE)
	{
		return false;
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FName Thigh = Side == 1 ? TEXT("thigh_r") : TEXT("thigh_l");
		const FName Calf = Side == 1 ? TEXT("calf_r") : TEXT("calf_l");
		const FName Foot = Side == 1 ? TEXT("foot_r") : TEXT("foot_l");
		const FVector Hip = Body->GetBoneLocation(Thigh);
		const FVector Knee = Body->GetBoneLocation(Calf);
		const FVector Ankle = Body->GetBoneLocation(Foot);
		const double Upper = FVector::Dist(Mesh->GetBoneLocation(Thigh), Mesh->GetBoneLocation(Calf));
		const double Lower = FVector::Dist(Mesh->GetBoneLocation(Calf), Mesh->GetBoneLocation(Foot));
		const FVector NewKnee = PawnFitF(Mine.hip[Side]) + (Knee - Hip).GetSafeNormal() * Upper;
		Mine.knee[Side] = PawnFitV(NewKnee);
		Feet.ankle[Side] = PawnFitV(NewKnee + (Ankle - Knee).GetSafeNormal() * Lower);
		Feet.toe[Side] = Feet.ankle[Side];
	}
	return true;
}

void ASimPawnActor::UpdateBound(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	const colony::bound::Holds Want = URestraintSubsystem::HoldsOf(Now);
	const bool bLimbs = Want.wrists != colony::bound::Wrists::Free || Want.ankles || Want.hogtied;
	if (!Anim || (!bLimbs && BoundWeight <= 0.0f))
	{
		return;
	}
	// From one hold to another by way of none: out of the old one first, so that nothing jumps.
	const bool bSame = bLimbs && Want == BoundHolds;
	if (bLimbs && !bSame && BoundWeight <= 0.0f)
	{
		BoundHolds = Want;
	}
	const bool bOn = bLimbs && Want == BoundHolds && !bRagdoll;
	if (bOn && Want.wrists == colony::bound::Wrists::Spread && GetWorld())
	{
		bBoundRings = URestraintSubsystem::GetRings(*GetWorld(), Bridge, Now, BoundRings);
	}
	BoundWeight = bRagdoll ? 0.0f : FMath::Clamp(BoundWeight + (bOn ? GameDelta : -GameDelta) * 2.8f, 0.0f, 1.0f);
	colony::pairfit::Body Mine;
	colony::bound::Feet Feet;
	colony::bound::Pose Pose;
	if (BoundWeight > 0.0f && GetFitBody(Mine))
	{
		PutClipArms(Mine);
		if (PutClipLegs(Mine, Feet))
		{
			const double Eased = FMath::SmoothStep(0.0, 1.0, static_cast<double>(BoundWeight));
			Pose = colony::bound::solve(Mine, Feet, BoundHolds, bBoundRings ? &BoundRings : nullptr, colony::arm::V3{0.0, 0.0, 1.0}, Eased);
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::bound::Goal& Hand = Pose.wrist[Side];
		if (Hand.weight > 0.0)
		{
			Anim->SetPairHand(Side == 1, static_cast<float>(Hand.weight), PawnFitF(Hand.at), PawnFitF(Pose.hand[Side].fingers), PawnFitF(Pose.hand[Side].palm), PawnFitF(Pose.elbow[Side]));
		}
		else if (BoundHolds.wrists != colony::bound::Wrists::Free || BoundHolds.hogtied)
		{
			Anim->SetPairHand(Side == 1, 0.0f);
		}
		// Only as much as the chain pulls: a foot within its reach is the clip's own, and it comes taut without a jerk.
		const colony::bound::Goal& Foot = Pose.ankle[Side];
		const double Pulled = Foot.weight > 0.0 ? FMath::Min(1.0, FVector::Dist(PawnFitF(Foot.at), PawnFitF(Feet.ankle[Side])) / 1.5) : 0.0;
		Anim->SetAnkleGoal(Side == 1, static_cast<float>(Foot.weight * Pulled), PawnFitF(Foot.at));
	}
}

void ASimPawnActor::UpdateRailLean(const USimSubsystem& Bridge, const colony::ThingView& Now, float Delta)
{
	// Filmed at one rail; every rail and body has its own height. The trunk comes up or down for it, the head stays as it was.
	const USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const colony::WorkMotion* Motion = Pawns && !bRagdoll && MotionTrack.atMain() ? Pawns->GetMotionBook().find(MotionTrack.playing()) : nullptr;
	const colony::MotionView* View = Motion && Motion->rail == 1 ? PawnMotionView(Bridge, Now) : nullptr;
	if (!View && RailBend == 0.0f)
	{
		return;
	}
	RailBend = FMath::FInterpConstantTo(RailBend, View ? Motion->railBend(View->seatM, GetBodyScale()) : 0.0f, Delta, 50.0f);
	if (UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr)
	{
		Anim->SetHeadTip(0.7f * RailBend, 0.0f);
	}
}

void ASimPawnActor::UpdateKissLean(const USimSubsystem& Bridge, const colony::ThingView& Now, float Delta)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Partner = PawnIsKissing(Bridge, Now) && Pawns ? Pawns->FindPawn(Now.talkWith) : nullptr;
	FVector MyHead;
	FVector TheirHead;
	const USkeletalMeshComponent* Spine = GetDecalMesh();
	if (!Spine || !Spine->DoesSocketExist(TEXT("spine_01")))
	{
		Spine = Body.Get();
	}
	if (!Partner || bRagdoll || !Spine || !Spine->DoesSocketExist(TEXT("spine_01")) || !GetDrawnHeadCentre(MyHead) || !Partner->GetDrawnHeadCentre(TheirHead))
	{
		KissBend = FMath::FInterpConstantTo(KissBend, 0.0f, Delta, 30.0f);  // straighten up slowly afterwards
		bKissingNow = false;
		return;
	}
	bKissingNow = true;
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Pivot = Spine->GetSocketLocation(TEXT("spine_01"));
	const double Radius = FMath::Max(20.0, FVector::Dist(Pivot, MyHead));
	const double Gap = FMath::Clamp(static_cast<double>(GPawnKissGapCm.GetValueOnGameThread()), 5.0, 40.0) * FMath::Clamp(GetBodyScale(), 0.8f, 1.2f) + GetMuzzleReach() + Partner->GetMuzzleReach();
	const double Along = FVector::DotProduct(TheirHead - MyHead, Forward);  // how far ahead their head is
	const double Above = MyHead.Z - TheirHead.Z;                            // how much higher mine is
	const double TallShare = FMath::Clamp(0.5 + Above / 40.0, 0.2, 0.8);   // the taller one closes more of the gap
	const double WantForward = (Along - Gap) * TallShare;
	const double WantDown = FMath::Max(0.0, Above - 2.0) * 0.85;            // the shorter one tips the chin up the rest
	const double Theta = FMath::DegreesToRadians(static_cast<double>(KissBend));
	const double Step = (FMath::Cos(Theta) * WantForward + FMath::Sin(Theta) * WantDown + (Theta < 0.05 ? WantDown * 0.5 : 0.0)) / Radius;
	const float Target = FMath::Clamp(KissBend + static_cast<float>(FMath::RadiansToDegrees(Step)), -8.0f, 35.0f);
	KissBend = FMath::FInterpTo(KissBend, Target, Delta, 6.0f);
}

bool ASimPawnActor::GetDrawnHeadCentre(FVector& Out) const
{
	const USkeletalMeshComponent* Mesh = GetDecalMesh();
	if (Mesh && !DrawnHit::HasSkeleton(*Mesh))
	{
		Mesh = Body.Get();
	}
	if (!Mesh || !DrawnHit::HasSkeleton(*Mesh))
	{
		return false;
	}
	const FVector Neck = Mesh->GetBoneLocation(TEXT("neck_01"));
	const FVector Head = Mesh->GetBoneLocation(TEXT("head"));
	// Halfway up the head capsule DrawnHit uses (4 to 13 cm over the head bone, for a 1.80 m body).
	Out = Head + (Head - Neck).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * (8.5 * FMath::Clamp(GetBodyScale(), 0.5f, 1.5f));
	return true;
}

void ASimPawnActor::SetBodyHidden(bool bHide)
{
	bBodyHidden = bHide;
	const bool bAnyHidden = bBodyHidden || bCutAway || bGibHidden;
	SetActorHiddenInGame(bAnyHidden);
	if (MetaHuman)
	{
		// A MakeHuman body replaces the MetaHuman for good: showing the pawn again (third person after first) must not
		// bring the MetaHuman back over it (sneed saw the protagonist's bearded MetaHuman inside the woman).
		MetaHuman->SetActorHiddenInGame(bAnyHidden || MakeHumanMesh != nullptr);
	}
}

void ASimPawnActor::SetCutAway(bool bCut)
{
	if (bCut != bCutAway)
	{
		bCutAway = bCut;
		SetBodyHidden(bBodyHidden);
	}
}

bool ASimPawnActor::IsActionPlaying() const
{
	const USimPawnAnimInstance* Anim = GetAnim();
	return Anim && Anim->IsAnyMontagePlaying();
}

int32 ASimPawnActor::CountVisibleGrooms() const
{
	int32 Visible = 0;
	for (const USceneComponent* Groom : Grooms)
	{
		Visible += Groom && Groom->IsVisible() ? 1 : 0;
	}
	return Visible;
}

void ASimPawnActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// A landing is placed from the pose once its bones are final for the frame (PC smoke 2026-11-29: read in the anim
	// instance's post-evaluate the bones were still last frame's, so the roll's first pose popped the hips 1.4 m).
	if (Body)
	{
		BonesFinalizedHandle = Body->RegisterOnBoneTransformsFinalizedDelegate(
			FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &ASimPawnActor::OnBonesFinal));
	}
}

void ASimPawnActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Body && BonesFinalizedHandle.IsValid())
	{
		Body->UnregisterOnBoneTransformsFinalizedDelegate(BonesFinalizedHandle);
		BonesFinalizedHandle.Reset();
	}
	if (RagdollFloor)
	{
		RagdollFloor->DestroyComponent();
		RagdollFloor = nullptr;
	}
	if (IsValid(MetaHuman))
	{
		MetaHuman->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

void ASimPawnActor::PushRagdollMomentum(const FVector& Direction, float KgMetresPerSecond)
{
	if (!bRagdoll || !Body || !Body->IsSimulatingPhysics() || KgMetresPerSecond <= 0.0f)
	{
		return;
	}
	FVector Push = Direction.GetSafeNormal() * (KgMetresPerSecond / BodyMassKg * 100.0f);  // m/s to cm/s on every part
	const double Into = FVector::DotProduct(Push, RagdollGroundNormal);
	if (Into < 0.0)
	{
		Push -= RagdollGroundNormal * Into;
	}
	Body->WakeAllRigidBodies();
	Body->AddImpulse(Push, NAME_None, true);
	RagdollSeconds = 0.0f;
	RagdollStillSeconds = 0.0f;
	RagdollCreepSeconds = 0.0f;
	++RagdollHitPushes;
}
