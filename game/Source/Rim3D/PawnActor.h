#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DrawnHit.h"
#include "HarpyArt.h"
#include "IceHold.h"
#include "KinArt.h"
#include "MeleePose.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "PawnFaceMocap.h"

#include "ColonySim/Bound.h"
#include "ColonySim/BodyLife.h"
#include "ColonySim/EggPose.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/FlightPose.h"
#include "ColonySim/Looks.h"
#include "ColonySim/HandHolds.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/PoolMoves.h"
#include "ColonySim/Pools.h"
#include "ColonySim/RaceFaces.h"
#include "ColonySim/RestPose.h"
#include "ColonySim/Unclip.h"
#include "ColonySim/WorkMotions.h"

#include <vector>

#include "PawnActor.generated.h"

class UAnimSequence;
class UMakeHumanAnimInstance;
class USimPawnSubsystem;
class USimSubsystem;
class UInstancedStaticMeshComponent;
class USkeletalMeshComponent;
class UMeshComponent;
class UStaticMeshComponent;
class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture;
namespace colony { class DefDatabase; struct ThingView; struct TraverseView; }

namespace colony::cloth
{
	class Sail;
}

/**
 * One sim pawn on screen. It has no movement component and no collision: USimPawnSubsystem puts
 * it where the sim says every frame and it only animates (docs/design/pawns.md). The body is the
 * sample's mannequin; with the MetaHuman look the mannequin is hidden and drives a MetaHuman's
 * body through the leader pose.
 */
UCLASS(NotBlueprintable)
class RIM3D_API ASimPawnActor : public AActor
{
	GENERATED_BODY()

public:
	ASimPawnActor();

	/** Called once after spawning. */
	void Setup(USimPawnSubsystem& Pawns, colony::Entity InThing, float InCruiseSpeed, bool bMetaHuman);

	/** Moves and turns the pawn to the sim's blended state and hands the animation its inputs.
	 *  `Speed` is the sim speed (0 paused, 1 to 3); `DeltaTime` is real seconds. */
	void UpdateFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before,
		float DeltaTime, int32 Speed);

	/** Full or simple animation, and how often the mesh updates (0: every frame). Strand hair
	 *  shows only at full detail. */
	/** `DrawnInterval`: seconds between poses of the MakeHuman body that copies the hidden one (0 every frame). */
	void SetDetail(ESimPawnDetail InDetail, float TickInterval, float DrawnInterval = 0.0f);
	/** Whether reflections and bounced light see it: every body there is costs its share each frame, however far. */
	void SetInRays(bool bIn);
	bool IsInRays() const { return bInRays; }

	/** Plays the short animation for what the pawn did (picked up, put down). */
	void PlayAction(colony::PawnAction Action);

	/** A work clip on a loop (felling a tree: UWorkToolSubsystem) in the action slot until StopWorkLoop; it takes over
	 *  from a short action and no action plays over it. Playing the same clip again does nothing. */
	void SetWorkLoop(UAnimSequence* Clip, float Rate);
	void StopWorkLoop();
	bool HasWorkLoop() const { return WorkLoopClip.IsValid(); }

	/** A jump (the player's body, Space): the body goes up and down in an arc over kJumpSeconds of game time while the Game
	 *  Animation Sample's jump plays (take-off by speed, the fall loop, the landing). Only the picture: the sim keeps the
	 *  pawn on the ground. False if it is already in the air, lying or ragdolled. */
	bool StartJump();
	bool IsJumping() const { return JumpAge >= 0.0f; }
	/** Ends a jump in the air without its landing (a jump attack's clip takes the body over): the height eases back to
	 *  the ground over kJumpCancelSeconds instead of dropping. */
	void CancelJump();
	/** A jump attack was asked for in the air: the jump goes on as it is until the attack's clip really starts (then
	 *  JumpFitsClip hands the height over to it), or ends as an ordinary jump if no clip comes. */
	void MarkJumpAttack();
	/** How high the body is off the ground now, cm. A cat-strain jumps twice as high (and longer, as a thrown body would). */
	float GetJumpHeight() const;
	int32 GetJumpsPlayed() const { return JumpsPlayed; }
	/** Jump attacks whose clip took the jump's height over (JumpFitsClip), and what the last one did (smoke tests). */
	int32 GetJumpsFitted() const { return JumpsFitted; }
	const FString& GetLastJumpFit() const { return LastJumpFit; }
	/** The last jump's timing (smoke test `jump`): the lift delay, the landing clip and its touch-down, seconds. */
	FString GetLastJumpTiming() const { return LastJumpTiming; }
	bool IsJumpLanding() const { return bJumpLanding || JumpLandLegsLeft > 0.0f; }
	/** How fast the pawn moves over the ground now (the sim's, blended), cm per second at 1x. */
	/** Wings and tails at rest, for tests: how far the wings are packed (0 without any), and the tail's joints from the hips (cm) and
	 *  how deep they are in the seat or bed; false while the rule doesn't have the tail. */
	float GetWingsPacked() const { return HarpyWings ? WingsAtRest.packed() : 0.0f; }
	bool GetTailAtRest(TArray<FVector>& OutJoints, float& OutIntoCm) const;
	float GetGroundSpeed() const { return GroundSpeed; }
	static constexpr float kJumpHeight = 45.0f;
	static constexpr float kJumpSeconds = 0.62f;
	static constexpr float kJumpCancelSeconds = 0.25f;

	/** Gives the pawn its seeded looks (docs/design/looks.md): height, and with the MetaHuman its body
	 *  shape, skin and hair colour; horns for lineages that have them. Does nothing if they are unchanged. */
	void ApplyLooks(USimPawnSubsystem& Pawns, const FSimPawnLooks& InLooks);
	bool HasLooks() const { return bHasLooks; }
	const FSimPawnLooks& GetLooks() const { return Looks; }
	/** The MetaHuman's meshes that carry the body shape morphs, and its skin meshes (body, face). */
	const TArray<TObjectPtr<USkeletalMeshComponent>>& GetShapedMeshes() const { return ShapedMeshes; }
	const TArray<TObjectPtr<USkeletalMeshComponent>>& GetSkinMeshes() const { return SkinMeshes; }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetHorns() const { return Horns; }
	/** V2 (docs/design/looks.md): the MetaHuman's face with the face shape morphs, null without the PawnFaces assets. */
	USkeletalMeshComponent* GetFaceMesh() const { return FaceMesh; }
	/** The MakeHuman character's mesh while the looks ask for one (docs/design/makehuman.md); null otherwise. */
	USkeletalMeshComponent* GetMakeHumanMesh() const { return MakeHumanMesh; }
	/** Free hand mode (J) reaching for something low: down on the knees with the pick-up crouch, the same one finishers use. */
	void SetFreeHandKneel(bool bWant) { bFreeHandKneel = bWant; }
	bool IsFreeHandKneeling() const { return bFreeHandKneel; }
	/** Puts the character screen's look (PawnLooks::creator text, docs/design/new-game.md) on the MakeHuman body once it
	 *  is on, and again whenever the text changes or the body is remade. Call every frame with the pawn's text. */
	void ApplyCreatorLook(const FString& Text);
	/** The look text ApplyCreatorLook last put on the body (empty until the MakeHuman body is on; the mugshot copy takes it). */
	const FString& GetAppliedCreatorLook() const { return AppliedCreatorLook; }
	/** The character screen's turntable (docs/design/new-game.md): turns the drawn body this many degrees past its
	 *  facing, cosmetic only. The body really turns, so soft tissue and hair swing as it spins. 0 to stop. */
	void SetPreviewSpin(float Degrees) { PreviewSpin = Degrees; }
	/** The character screen (sneed 2026-11-24): the body breathes through its calm standing idle while the game waits
	 *  paused at its first second, instead of standing frozen. */
	void SetPreviewLive(bool bLive) { bPreviewLive = bLive; }
	float GetPreviewSpin() const { return PreviewSpin; }
	/** The facing the body is drawn at before the turntable's spin, degrees. */
	float GetDrawnYaw() const { return DrawnYaw; }
	/** The MetaHuman's body (with the whole body, all of its skin); null for a mannequin. */
	USkeletalMeshComponent* GetSkinBody() const { return MetaHumanBody; }
	/** The eye slots of the face (left, right). */
	const TArray<int32>& GetEyeSlots() const { return EyeSlots; }
	/** The groom a groom component (Hair, Eyebrows, Mustache, Beard, Eyelashes) draws now: the asset's name, empty for none. */
	FString GetGroomName(FName Component) const;
	/** V3: the tattoo, scar and body hair decals on the skin (made only near the camera, at full detail). */
	const TArray<TObjectPtr<UDecalComponent>>& GetMarkDecals() const { return MarkDecals; }

	/** Dresses the MetaHuman in what the sim says it wears (docs/design/clothes-draw.md): Kellan's own top and trousers are put
	 *  away, a bare skin layer (the pawn's skin colour) shows what nothing covers, and each worn piece's meshes go on over it, in
	 *  the order they were put on, tinted by the stuff and torn by the piece's hit points. Pieces that left the list are
	 *  removed. `Key` is USimPawnSubsystem::ApparelKey of the snapshot. Mannequins just remember the key. */
	void ApplyApparel(USimPawnSubsystem& Pawns, const FSimPawnApparel& Wanted, uint64 Key);
	bool HasApparel() const { return bApparelApplied; }
	/** MakeHuman bodies: puts the body's slider and face morphs on its garments when they changed (cheap otherwise; the
	 *  pawn subsystem calls it every frame). */
	void SyncGarmentMorphs();
	/** MakeHuman bodies: weights each worn garment's Bend_* morphs from how far the pawn's elbows, shoulders, hips and
	 *  knees are bent this frame, so the cloth stays outside the skin (docs/design/clothes-draw.md "Bend shapes"). Call
	 *  after SyncGarmentMorphs; the pawn subsystem does every frame. Off-screen pawns skip it. */
	void UpdateGarmentBends();
	/** The garment names each worn piece is drawn as on a MakeHuman body (one cut of its `visual.cuts`), by item; empty on a MetaHuman. */
	const TMap<uint32, FString>& GetGarmentCuts() const { return GarmentCuts; }
	/** The rigid packs worn on the back now (`visual.backProp`: a jump pack), for the holsters to lie over. */
	void GetBackProps(TArray<const UStaticMeshComponent*>& Out) const;
	/** A hat or helmet is drawn on this MakeHuman body (its strand hair should take the under-a-hat groom). */
	bool WearsDrawnHeadwear() const { return bHeadwearDrawn; }
	uint64 GetApparelKey() const { return ApparelKey; }
	const FSimPawnApparel& GetApparel() const { return Apparel; }
	/** The meshes of the worn pieces now (skinned garments and head props), and the item each belongs to. */
	const TArray<TObjectPtr<UMeshComponent>>& GetWornMeshes() const { return WornMeshes; }
	const TArray<uint32>& GetWornMeshItems() const { return WornMeshItems; }
	/** Whether the MetaHuman wears the engine's whole body (all skin; no skin layer needed under the clothes). */
	bool HasFullBody() const { return bFullBody; }
	/** The bare skin layer (torso and arms, legs) of the older hands-and-feet body; empty with the whole body or without the clothes assets. */
	const TArray<TObjectPtr<USkeletalMeshComponent>>& GetBareLayer() const { return BareLayer; }
	const TArray<TObjectPtr<UMaterialInstanceDynamic>>& GetBareSkins() const { return BareSkins; }
	const UStaticMeshComponent* GetHairCards() const { return HairCards; }
	/** V2b: the material on the face's first skin slot (a MI_FaceSkin_* or Kellan's), null without the shaped face. */
	UMaterialInterface* GetFaceSkin() const;
	/** Kellan's own top and trousers (hidden while the clothes are drawn); null for a mannequin. */
	USkeletalMeshComponent* GetDefaultTop() const { return DefaultTop; }
	USkeletalMeshComponent* GetDefaultTrousers() const { return DefaultTrousers; }
	/** Whether the hair is hidden under a hat that covers it. */
	bool IsHairHidden() const { return bHairHidden; }
	/** How many times the worn meshes were remade (not just retinted). */
	int32 GetApparelRebuilds() const { return ApparelRebuilds; }
	/** How hard a worn jump pack's flames burn now, 0 to 1 (smoke test). */
	float GetJetBurn() const { return JetBurn; }
	int32 GetJetFlameCount() const { return JetFlames.Num(); }

	/** Hides or shows the whole pawn, MetaHuman included (first person view hides the player's own body). */
	void SetBodyHidden(bool bHide);
	bool IsBodyHidden() const { return IsHidden(); }
	/** Hides the pawn while its level is cut away in the overseer view (docs/design/levels-draw.md), on top of SetBodyHidden. */
	void SetCutAway(bool bCut);
	bool IsCutAway() const { return bCutAway; }

	/** A hit (docs/design/fights.md): the pawn flinches, leaning away from the shot for about half a
	 *  second. `ShotDirection` is the way the bullet was travelling; `Strength` is 0 to 1. Cosmetic. */
	void PlayHitReaction(const FVector& ShotDirection, float Strength);
	/** A bullet hit with footwork (docs/design/fights.md): a whole-body react clip by the side the shot came from, the
	 *  large one with steps back when the sim staggered the pawn (`bStaggered`). False if no clip played (lying,
	 *  jumping, ragdoll or the clip is missing); the lean of PlayHitReaction still goes on top. Cosmetic. */
	bool PlayHitClip(const FVector& ShotDirection, bool bStaggered);
	int32 GetHitClipsPlayed() const { return HitClipsPlayed; }
	int32 GetHitReactions() const { return HitReactions; }
	/** Fight faces (docs/design/focus.md "Faces"): how far the pain and angry faces show now (0 to 1), and how many pain
	 *  faces a hit started. Cosmetic. */
	float GetPainFace() const { return PainFace; }
	float GetAngryFace() const { return AngryFace; }
	int32 GetPainFacesShown() const { return PainFacesShown; }
	bool IsReacting() const { return ReactionAge < kHitReactionSeconds; }
	/** The lean now, in degrees (0 when still). */
	float GetLeanDegrees() const { return LeanDegrees; }

	// --- The hit layer (docs/design/body-health.md part E). All cosmetic. ---

	/** A blow or a bullet landed: the zone it hit is knocked along `DirectionWorld` and springs back with a wobble, on
	 *  top of whatever the body is doing (USimPawnAnimInstance's hit layer). `Part` is the sim's body part (the zone is
	 *  the one the sim has it in); without one the zone is taken from how high `AtWorld` is on the body and which side.
	 *  `Strength` is 0 to 1. */
	void KickZone(const USimSubsystem& Bridge, int32 Part, const FVector& AtWorld, const FVector& DirectionWorld, float Strength);
	int32 GetZoneKicks() const { return ZoneKicks; }
	ESimPawnZone GetLastKickZone() const { return LastKickZone; }
	/** The crawl of a pawn downed by its torso and awake: whether the crawl clip plays now, and how often it started. */
	bool IsCrawling() const { return bCrawling; }
	int32 GetCrawlsPlayed() const { return CrawlsPlayed; }
	/** Up or down the face of a wall (docs/design/climbing.md): whether the climb clip plays, and how often it started. */
	bool IsWallClimbing() const { return WallClimbMontage.IsValid(); }
	int32 GetWallClimbsPlayed() const { return WallClimbsPlayed; }
	/** Parkour moves drawn (smoke tests), and whether one is on screen now. */
	int32 GetTraversesPlayed() const { return TraversesPlayed; }
	bool IsTraversing() const { return TraverseMontage.IsValid(); }
	FVector GetTraverseOffset() const { return TraverseOffset; }
	/** Whether the body is bent over a wound it is patching. */
	bool IsPatchPosed() const { return bPatchPosed; }

	/** Downed and dead pawns go limp: the mannequin simulates physics on a floor made under it, and the
	 *  MetaHuman follows it. `Impulse` is a velocity change in cm/s (the shot that did it). Cosmetic: the
	 *  sim already has the pawn lying prone where it fell. */
	void StartRagdoll(const FVector& Impulse);
	/** How heavy this body is, kg (colony::bodyMassKg: the race's real weight times its drawn size cubed; sneed 2026-12-07:
	 *  "when I say ragdoll I don't mean weightless"). The ragdoll's parts are weighed to it, and every push a ragdoll gets
	 *  (a shot, a blow, a blast, the death throw) is a push sized for a 70 kg person shared out by this weight: a heavy body
	 *  moves less, a light one flies further. Set before StartRagdoll. */
	void SetBodyMassKg(float Kg) { BodyMassKg = FMath::Clamp(Kg, 0.5f, 20000.0f); }
	float GetBodyMassKg() const { return BodyMassKg; }
	/** The share of a push sized for a 70 kg person that this body takes (70 / its weight, within 0.05 to 3). */
	float GetPushShare() const { return FMath::Clamp(70.0f / BodyMassKg, 0.05f, 3.0f); }
	/** Gets up again: the animation takes over. */
	void StopRagdoll();
	bool IsRagdoll() const { return bRagdoll; }
	/** A blast throws a ragdoll (a corpse or a downed body): a velocity change of up to `SpeedCmPerSecond` at the
	 *  centre, falling off to nothing at `RadiusCm` (sneed 2026-11-20). Wakes a body that had gone to sleep. */
	void PushRagdoll(const FVector& Centre, float RadiusCm, float SpeedCmPerSecond);
	/** A downed crawler a blast reached (sneed 2026-12-09: "punt them physics and all ... they recover slowly fluidly ...
	 *  and then resume crawling"): goes limp, thrown along the ground like the corpses, and once it has landed eases
	 *  out of the pose it lies in back into the crawl over PawnPuntRecoverSeconds (the sim lies it still meanwhile). */
	void PuntDowned(const FVector& Centre, float RadiusCm, float SpeedCmPerSecond);
	/** In a punt's ragdoll (the pawn subsystem leaves it limp although the sim says it crawls). */
	bool IsPunted() const { return bPunt || bTossed; }
	/** In a beast's jaws, flung through the air or lying where it landed (thrown-bodies.md): limp but alive, led by the sim. */
	bool IsTossed() const { return bTossed; }
	int32 GetTosses() const { return Tosses; }
	int32 GetTossRecoveries() const { return TossRecoveries; }
	/** A punted body the sim now has dead or out cold: stays limp as any other. */
	void EndPuntLimp() { bPunt = false; }
	int32 GetPuntsPlayed() const { return PuntsPlayed; }
	int32 GetPuntRecoveries() const { return PuntRecoveries; }
	int32 GetRagdollRecoveries() const { return RagdollRecoveries; }
	int32 GetLyingSide() const { return LyingSide; }
	int32 GetGetUpsMatched() const { return GetUpsMatched; }
	/** A bullet or blow on a ragdoll (a corpse, the knocked out): a velocity change `Impulse` (cm/s) on the bone
	 *  nearest `At`, and a little of it on the whole body, waking it if it slept. */
	void PushRagdollAt(const FVector& At, const FVector& Impulse);
	/** A blade driven down into the body on the ground (sneed 2026-11-28: "they don't move and I'm goring them"): for
	 *  `Seconds` every part's motion is damped away, so the limp body stays pinned where it lies under the blow. */
	void PinRagdoll(float Seconds);
	/** A heavy thrown weapon's momentum (kg m/s, the pila: 4 kg at 18 m/s) on this ragdoll: the whole body takes the
	 *  velocity it gives a body of this weight, along `Direction`. */
	void PushRagdollMomentum(const FVector& Direction, float KgMetresPerSecond);
	/** Where a blow at this body lands while it lies limp: the drawn chest (or head), wherever the ragdoll came to rest.
	 *  False if it isn't a ragdoll. */
	bool GetRagdollStrikePoint(bool bHead, FVector& OutLocation) const;
	/** Whether the sim's body part `Part` of this pawn is in its head (for where a blow is drawn). */
	bool IsHeadPart(const USimSubsystem& Bridge, int32 Part) const;
	/** The soft flesh (breasts, belly, buttocks, thighs) knocked by a hit at `At`, living or dead: a velocity kick of
	 *  `Velocity` (cm/s) to the soft parts within `RadiusCm`, a tenth of it to the whole body (sneed 2026-11-27:
	 *  "corpses should retain their jiggle physics, so if breasts are shot they jiggle or the torso moves"). Cosmetic. */
	void KickFlesh(const FVector& At, const FVector& Velocity, float RadiusCm);
	/** The same from a blast: out from `Centre`, `Speed` (cm/s) at the centre falling off to `RadiusCm`. */
	void BlastFlesh(const FVector& Centre, float Speed, float RadiusCm);
	int32 GetFleshKicks() const { return FleshKicks; }
	/** For the tests: shots and blows that jolted this ragdoll. */
	int32 GetRagdollHitPushes() const { return RagdollHitPushes; }
	/** For the tests: ragdolls put to sleep once settled, and blasts that threw one. */
	int32 GetRagdollSleeps() const { return RagdollSleeps; }
	/** Frames a downed body's ragdoll was steered back over its sim spot (UpdateRagdollTether). */
	int32 GetRagdollTethers() const { return RagdollTethers; }
	int32 GetRagdollPins() const { return RagdollPins; }
	int32 GetRagdollPushes() const { return RagdollPushes; }
	/** For the tests: the fastest part of the ragdoll last frame, cm/s, and whether it sleeps now. */
	float GetRagdollFastest() const { return RagdollFastest; }
	FName GetRagdollFastestPart() const { return RagdollFastestPart; }
	double GetRagdollOffSpot() const { return RagdollOffSpotCm; }
	int32 GetRagdollUnsunk() const { return RagdollUnsinks; }
	bool IsRagdollAsleep() const;
	/** The ragdoll's floor taken away (carried on a back, BodyCarrySubsystem) or made again under where the pawn is now. */
	void ResetRagdollFloor(bool bWanted);
	/** Held on a carrier's shoulder (BodyCarrySubsystem): the tether to the sim spot and the settle-to-sleep leave it alone,
	 *  so nothing else pulls at the body or freezes it mid-stride while the carry holds it. */
	void SetRagdollCarried(bool bCarried) { bRagdollCarried = bCarried; }
	bool IsRagdollCarried() const { return bRagdollCarried; }
	/** Glued on a carrier's back (BodyCarrySubsystem, sneed 2026-12-10: "their back is glued to your back"): the ragdoll's
	 *  physics is switched off, the body is fastened to `Parent`'s bone `Bone` (keeping where it is now) and drawn in the
	 *  pose SetGluedPose gives, so it moves with that bone exactly, never a frame behind and never on its own. False if it
	 *  is not a ragdoll. UnglueRagdoll lets it go limp again from the pose it was drawn in. */
	bool GlueRagdoll(USceneComponent* Parent, FName Bone);
	void UnglueRagdoll();
	bool IsRagdollGlued() const { return bRagdollGlued; }
	/** Glued: the body's place relative to the bone it is fastened to, and its pose (local bone transforms by the body
	 *  mesh's bone index; every bone). */
	void SetGluedRelative(const FTransform& Relative);
	void SetGluedPose(const TArray<FTransform>& Local);
	/** Where the ragdoll's pelvis is now (world cm); false if the pawn is not a ragdoll. */
	bool GetRagdollPelvis(FVector& OutLocation) const;
	int32 GetRagdollsStarted() const { return RagdollsStarted; }

	/** Dismemberment (body-health.md part F): the limbs and head the sim says are gone (SeveredBits) are folded away on
	 *  every mesh, and what hung on them is hidden. Only ever more: a body does not grow them back. */
	void ApplySevered(uint16 Bits);
	/** The wings in `Fresh` (SeveredBits) fold away and leave a raw, dripping stump on the back (flight.md "Losing a wing"). */
	void ApplyTornWings(uint16 Fresh);
	/** That wing itself, thrown clear with a burst of its feathers. */
	void ThrowTornWing(uint16 Bit);
	/** Feathers out of its wings, more for a harder blow. Nothing without wings. */
	void SprayFeathers(const FVector& At, const FVector& Dir, float Damage, bool bWingOff = false, bool bSharp = true) const;
	uint16 GetSeveredShown() const { return SeveredShown; }
	/** Artificial limbs (docs/design/artificial-limbs.md, PawnLimbs.cpp): the limb fitted in each slot (ThingView::limbTiers)
	 *  drawn as a garment on the body's pose (SK_MHG_<Base>_Limb_<Def>_<L|R>), the natural limb's skin hidden under a
	 *  wooden, prosthetic or mechanical one (cover bits 27-30), and a broken one hanging limp. */
	void ApplyLimbs(const colony::ThingView& Now);
	/** The harpy (docs/design/harpies.md, PawnHarpy.cpp): bird legs and wings on this pawn's own body, and the height the
	 *  scales start at, below which neither its skin nor anything it wears is drawn. */
	void SetHarpy(const FHarpyLook& Look);
	/** The body's build as other systems need it (ColonySim/BodyBuild.h): how far it stands out in front (bodyGirth) and how
	 *  much deeper its clothes fold (clothBend). */
	void SetBodyBuild(float Girth, float ClothBend)
	{
		BodyGirth = Girth;
		ClothBendScale = ClothBend;
	}
	float GetBodyGirth() const { return BodyGirth.Get(bHasLooks ? Looks.Weight : 0.0f); }
	const FHarpyLook& GetHarpy() const { return Harpy; }
	/** How big this body is for being held in somebody's arms, or holding somebody (colony::armsHold). */
	colony::HoldBody GetHoldBody() const;
	const TArray<TObjectPtr<USkeletalMeshComponent>>& GetHarpyLegs() const { return HarpyLegs; }
	USkeletalMeshComponent* GetHarpyWings() const { return HarpyWings; }
	/** An animal kin (docs/design/kin.md, PawnKin.cpp): the animal's head, paws, coat, ears and tail on this pawn's own body.
	 *  EarCover: headgear over the ears, as on the character screen (0 none, 1 their tops, 2 a closed helmet). */
	void SetKin(const FKinLook& Look, int32 EarCover = 0);
	const FKinLook& GetKin() const { return Kin; }
	USkeletalMeshComponent* GetKinParts() const { return KinParts; }
	/** A race (docs/design/races.md "The looks", PawnRace.cpp): RaceArt.h's head, hands, feet, skin, horns, claws and tail on this pawn's
	 *  own body; 0 a human. Skin: this person's own (linear). EarCover as SetKin's. Features: how strongly the head is the race's. */
	void SetRace(int32 InRace, const FLinearColor& Skin, int32 EarCover = 0, float Features = 1.0f, const colony::RaceFaceWeights& Faces = {});
	int32 GetRace() const { return Race; }
	USkeletalMeshComponent* GetRaceParts() const { return RaceParts; }
	/** What grows on this body beside its own skin: a kin's ears, teeth, tail and locks, a harpy's scaled legs and wings, and any
	 *  part a race gets later. The rule: a skinned mesh hung on the body that is not worn, fitted or a stump. Blood, dirt, cuts and
	 *  bursts treat it as the body's own (docs/design/body-health.md, "Grown parts"), so a new race needs nothing of its own there. */
	bool IsGrownPart(const USceneComponent* Part) const;
	void GetGrownParts(TArray<USkeletalMeshComponent*>& Out) const;
	/** The skin's colour now, linear: a kin's own under its coat, else the pawn's. */
	FLinearColor GetSkinColour() const;
	/** How far the animal's head is on now (0 under a closed helmet): its share of a face's units (KinAddFace). */
	float GetKinHeadWeight() const { return KinHeadWeight; }
	/** How much of this body the flight pose has (0 on the ground), and where a harpy's feet hold someone, in the world. */
	float GetFlightWeight() const { return FlightBody; }
	/** How far it has its gun or bow up on the wing (0 on the ground or when it aims at nobody), and the way that points in the
	 *  world: X along the barrel, Z up for the weapon (docs/design/flight.md, "Aiming on the wing"). */
	float GetFlightAim(FQuat& OutFrame) const;
	/** How much of the body the egg-laying pose has, 0 to 1 (docs/design/egg-laying.md). */
	float GetEggWeight() const { return EggWeight; }
	/** How high the bed she lays on carries her now (cm). */
	float GetEggLift() const { return EggLiftCm; }
	/** How much it hangs from its glider now (0 to 1), and whether that has its model and its moving cloth. */
	float GetGliderWeight() const { return GliderWeight; }
	bool HasGliderModel() const { return GliderFrame && GliderSailStill; }
	bool HasLiveSail() const { return GliderSailLive != nullptr; }
	/** How far its glider has been put away (0 to 1), below 0 while it flies or there is none. */
	float GetGliderFold() const { return GliderFoldPart; }
	bool GetTalonHold(FVector& OutMiddle, FVector& OutAcross) const;
	/** How much further its muzzle comes forward than a person's nose, cm: a kiss keeps that much more between the heads. */
	float GetMuzzleReach() const;
	/** The limbs drawn now, by slot (null for none), for the tests. */
	const TArray<TObjectPtr<USkeletalMeshComponent>>& GetLimbMeshes() const { return LimbMeshes; }
	/** The trunk burst (the sim's PawnGibbed; body-health.md part F, "Trunks burst"): its chunks are thrown out from
	 *  where it lies with sprays of blood (AGoreGibActor::Burst), harder for more `Overkill` (damage past 0 that burst
	 *  it), and the body goes (hidden a couple of frames later, once the limbs and head this hit took off have been
	 *  copied into their pieces). Once only; returns how many chunks were thrown. */
	int32 BurstIntoGibs(float Overkill);
	/** Whether the body is gone in gibs (hidden, no collision, no physics). */
	bool IsGibbed() const { return bGibHidden; }
	int32 GetGibsThrown() const { return GibsThrown; }
	/** How many stumps got their flesh cap. */
	int32 GetSeveredCaps() const { return SeveredCaps; }
	/** How many of them are authored stump ends (MakeStumpEnd). */
	int32 GetStumpEnds() const { return StumpEndsMade; }
	/** Severed heads that took their strands with them (for the gore smoke). */
	int32 GetSeveredStrandsMoved() const { return SeveredStrandsMoved; }
	/** The piece itself, as the body has it now, thrown clear (SeveredPieceActor.cpp). Null if the body has no such bone. */
	class ASeveredPieceActor* SpawnSeveredPiece(uint16 Bit, const FVector* Fling = nullptr);  // Fling: its throw (cm/s), else up and away

	/** The mesh that wears wound decals: the MetaHuman's body if there is one, else the mannequin. */
	USkeletalMeshComponent* GetDecalMesh() const;
	/** The player's crosshair against the body as it is drawn this frame (DrawnHit, docs/design/aiming.md). False if
	 *  hidden or missed; `bOutHasSkeleton` false if the body has no humanlike bones (animals: the sim's hitboxes decide). */
	bool TraceDrawnBody(const FVector& Start, const FVector& Direction, double MaxCm, DrawnHit::FResult& Out, bool& bOutHasSkeleton) const;
	/** How far a world point is from the body as drawn (0 on it), cm; -1 if the body has no humanlike bones. */
	double DistanceToDrawnBodyCm(const FVector& Point) const;
	/** The drawn head's middle this frame (world); false without the bones. For tests that aim at heads. */
	bool GetDrawnHeadCentre(FVector& Out) const;
	/** The drawn body's joints for the rules of motions for two (world, cm). False without a whole drawn skeleton. */
	bool GetFitBody(colony::pairfit::Body& Out) const;
	/** Between the lips as the head is drawn now (world, cm), and the way the face looks. False until the body is measured. */
	bool GetLips(FVector& Out, FVector& OutAhead) const;
	/** A hand where the clip on show has it, at this body's lengths, whatever brings the drawn one elsewhere. */
	bool GetClipHand(bool bRight, colony::holds::Hand& Out) const;
	/** What it carries has both its hands (UCarriedThingsSubsystem): a motion for two leaves them alone where it has no touch for them. */
	void SetHandsCarry(bool bCarry) { bHandsCarry = bCarry; }
	/** The sliders this body is drawn with, without its face's expression (BodyTubes::Of). */
	TArray<TPair<FName, float>> GetShapeSliders() const;
	/** This body as tubes, as drawn now (world, cm; docs/design/no-clipping.md), and which of them are the trunk. False without a measured one. */
	bool GetBodyTubes(std::vector<colony::unclip::Tube>& Out, std::vector<unsigned char>& OutTrunk) const;
	/** The last pair fit (smoke tests, notes). */
	const colony::pairfit::Fit& GetPairFit() const { return PairFollow.now(); }
	/** Where the line From-To first meets the drawn body (the animated mannequin's physics shapes, which every body
	 *  follows; no collision needed). False if it misses. */
	bool TraceDrawnBody(const FVector& From, const FVector& To, FVector& OutHit);

	static constexpr float kHitReactionSeconds = 0.55f;

	// --- Melee on screen (docs/design/melee-draw.md). All cosmetic: the sim decides who is hit. ---

	/** The sim began a swing; the hit moment comes `StepsToHit` sim steps later. The body draws back and
	 *  strikes so that the blow lands on that step. */
	void BeginMeleeSwing(EMeleeStyle Style, float StepsToHit);
	/** The sim's MeleeHit: the blow lands now (if it has not on screen yet) and the follow-through starts. */
	void MeleeHitMoment();
	/** A sidestep toward the world point: the body dips and tips that way for a third of a second. */
	void PlayDodge(const FVector& TowardWorld);
	/** Freezes the swing, the animation and the flinch for `Seconds` of real time (the hit-stop). */
	void HitStop(float Seconds, bool bStruck = false);
	/** A parry's lean of the chest in the world, for the next animation update only (WeaponDrawParry.cpp sets it each frame). */
	void SetParryLean(const FQuat& World) { ParryLean = World; }
	bool IsHitStopped() const { return HitStopLeft > 0.0f; }
	/** Standing still in this frame because the sim holds it for a blow (docs/design/hitstop.md). */
	bool IsStruckStill() const { return bStruckStill; }
	int32 GetStruckStills() const { return StruckStills; }
	const FMeleeSwingTrack& GetSwing() const { return Swing; }
	/** 0 to 1: how far the weapon has come up to block. */
	float GetBlockBlend() const { return BlockBlend; }
	/** The dodge roll's somersault (U21): 0 when not rolling, then how far through the sim's 27 steps the roll is, and the angle the
	 *  body has turned over its way, 0 to 360 (docs/design/shooter-feel-draw.md). The sim moves the body; this only turns it. */
	float GetRollProgress() const { return RollProgress; }
	/** Clips the sim moved this body along so far, and whether one is playing now (docs/design/body-motion.md). */
	int32 GetMotionClipsPlayed() const { return MotionClipsPlayed; }
	bool IsInMotionClip() const { return MotionClipDef != MAX_uint32; }
	/** A sim clip on the whole body (an attack, a stagger, a get-up, a roll): small hit flinches stay off it. */
	bool IsInWholeBodyClip() const { return IsInMotionClip() && !bMotionUpper; }
	bool IsMotionReaction() const { return IsInMotionClip() && bMotionReaction; }
	bool IsMotionClipUpper() const { return IsInMotionClip() && bMotionUpper; }
	FVector GetMotionOffset() const { return MotionOffset; }
	float GetLegsClipWeight() const { return LegsClipWeight; }
	/** The body moved by what the clip set-back's estimate missed, once its pose for this frame is worked out (from
	 *  USimPawnAnimInstance after it evaluates). */
	void RefreshMotionSetBack();
	/** After the pose is worked out: a landing's body placed from the pose as drawn (parkour.md). */
	void RefreshTraverseSetBack();
	/** The body's bones are final for this frame: what is placed from the pose as drawn (a landing, a jump's feet). */
	void OnBonesFinal();
	/** While an attack clip is on screen: the seconds of the clip still to play before its blow (negative once past it) and
	 *  the rate it plays at. False when no clip with a blow is playing. */
	bool GetMotionClipToHit(float& OutSeconds, float& OutRate) const;
	/** The clip drawn and how well it keeps step with the sim, in words (for the log when a blow is drawn late). */
	FString DescribeMotionClipTiming() const;
	float GetRollAngle() const { return RollAngle; }
	int32 GetRollsSeen() const { return RollsSeen; }
	/** 1 standing, 0.66 crouching, 0.24 lying: what weapon heights are scaled by. */
	float GetStanceHeight() const { return StanceHeight; }
	/** How tall the body is drawn, times the 1.80 m man (the looks' height; 1 before the looks arrive). Weapons and
	 *  shields place themselves by it (docs/design/gear-size.md). */
	float GetBodyScale() const { return GetOwnScale() * SuitBody.scale; }
	/** The same without a worn suit: the pawn's own height, which what it weighs goes by. */
	float GetOwnScale() const { return bHasLooks ? Looks.Height : 1.0f; }
	/** The body as the worn suit draws it now (docs/design/suit-body.md), easing on and off; default without one. */
	const colony::SuitBody& GetSuitBody() const { return SuitBody; }
	/** Whether a suit with its own body (`visual.suit.body`) is drawn, and how far it stands out behind the back (cm). */
	bool IsSuitDrawn() const { return bSuitDrawn; }
	float GetSuitBackCm() const { return bSuitDrawn ? SuitBackCm * SuitBody.scale : 0.0f; }
	/** Degrees the upper body leans forward to meet a partner's lips (docs/design/lovin.md "Kisses") or a shorter one's
	 *  shoulders in a motion for two (docs/design/pair-motions.md); WeaponDraw adds it to
	 *  the spine bend. */
	float GetKissBend() const { return KissBend - RailBend + static_cast<float>(PairFollow.now().lean); }
	/** Centimetres the body is drawn above the ground at its feet while it swims (WaterDraw.h). */
	float GetSwimLiftCm() const { return SwimLiftCm; }
	/** Where the held melee weapon is now, in this actor's space (cm, degrees): the swing or the block,
	 *  the dodge and the body's twist and lunge together. */
	void GetMeleeWeaponPose(FVector& OutLocation, FRotator& OutRotation) const;
	/** How far the body is bent by melee now (lean and tilt together, degrees), for tests. */
	float GetMeleeBodyDegrees() const;
	int32 GetDodgesPlayed() const { return DodgesPlayed; }
	int32 GetHitStops() const { return HitStops; }
	bool IsDodging() const { return DodgeAge < kDodgeSeconds; }
	static constexpr float kDodgeSeconds = 0.35f;

	colony::Entity GetThing() const { return Thing; }
	/** The same person under another number (a joined tile's own sim, FSimCrossing), in the clothes it has on: `NewApparelKey` is
	 *  the new map's key for them. */
	void Renumber(colony::Entity NewThing, uint64 NewApparelKey) { Thing = NewThing; ApparelKey = NewApparelKey != 0 ? NewApparelKey : ApparelKey; }
	ESimPawnDetail GetDetail() const { return Detail; }
	USkeletalMeshComponent* GetBody() const { return Body; }
	USimPawnAnimInstance* GetAnim() const;
	AActor* GetMetaHuman() const { return MetaHuman; }
	/** How many strand hair (groom) components are visible now. */
	int32 CountVisibleGrooms() const;
	/** Actions started, and whether one is playing now. */
	int32 GetActionsPlayed() const { return ActionsPlayed; }
	bool IsActionPlaying() const;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkeletalMeshComponent> Body;

	UPROPERTY()
	TObjectPtr<AActor> MetaHuman;

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Grooms;

	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> ShapedMeshes;

	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> SkinMeshes;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Horns;

	/** The MetaHuman's own body (leader of its clothes), where horns go. */
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> MetaHumanBody;

	void EnsureBareLayer(USimPawnSubsystem& Pawns);
	void DestroyWorn();
	/** Colour, wear and morphs of a garment mesh. */
	void StyleWornMesh(UMeshComponent* Mesh, const FSimWornPiece& Piece);
	/** ApplyApparel for a MakeHuman body: each piece's cut as garments that follow the body's pose and morphs. */
	void ApplyGarments(USimPawnSubsystem& Pawns, const FSimPawnApparel& Wanted);
	/** A worn piece's suit (`visual.suit`) as skinned pieces on the body's pose; false (and nothing made) if it has none or
	 *  one is not imported. */
	bool MakeSuit(USimPawnSubsystem& Pawns, const FSimWornPiece& Piece);
	/** The body grows into the drawn suit, or back to its own once it is off, over about half a second. */
	void UpdateSuitBody(const colony::DefDatabase* Defs, colony::SuitPlace Place, float DeltaTime, bool bAtOnce);
	/** A worn piece's rigid head model (`visual.headProp`) on the MakeHuman head bone, or null to draw its cuts. */
	UStaticMeshComponent* MakeHeadProp(USimPawnSubsystem& Pawns, const FSimWornPiece& Piece);
	/** A worn piece's rigid back model (`visual.backProp`, the jump pack) on its spine bone, with its flames (hidden) added
	 *  to JetFlames; null if it has none. */
	UStaticMeshComponent* MakeBackProp(USimPawnSubsystem& Pawns, const FSimWornPiece& Piece);
	/** Shows a jump pack's flames while it burns (a Jet traverse), flickering, and a blue light under the pack. */
	void UpdateJetFlames(bool bBurning, float DeltaSeconds);
	void StyleGarment(UMeshComponent* Mesh, const FSimWornPiece& Piece) const;
	/** The body's skin-under-clothes bits (custom primitive data 30/31): skin a worn garment covers is cut away. */
	void SetMakeHumanCoverBits(uint32 Bits);
	/** Hides (or shows again) the MakeHuman body's scalp hair under a covering hat or helmet. */
	void SetMakeHumanHairCovered(bool bCovered);
	/** Hides (or shows again) the MakeHuman body's pubic hair under trousers (it would poke through them). */
	void SetMakeHumanPubicCovered(bool bCovered);
	void UpdateHairVisibility();
	/** Grooms show at full detail, minus hair under a covering hat and grooms with nothing to draw (bald, no beard). */
	void RefreshGroomVisibility();
	/** V2: face morphs, eyes and grooms from the looks. */
	void ApplyFace(USimPawnSubsystem& Pawns);
	/** V2b: the hair style's cards for far pawns, on the face's head bone, in the hair colour. */
	void SetHairCards(USimPawnSubsystem& Pawns);
	/** Puts a PawnFaces groom (by asset name; empty for none) on a groom component, bound to the shaped face. */
	void SetGroom(USimPawnSubsystem& Pawns, FName Component, const FString& GroomName);
	/** V3: remakes the mark decals (only at full detail; otherwise there are none). */
	void ApplyMarks();

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> FaceMesh;

	TArray<int32> EyeSlots;

	/** V2b: the face's skin slots and the skin instance PawnLooks gave each (Kellan's texture). */
	UPROPERTY()
	TMap<int32, TObjectPtr<UMaterialInterface>> FaceSkinSlots;

	UPROPERTY()
	TArray<TObjectPtr<UDecalComponent>> MarkDecals;

	/** The mark decal material and textures, kept from Setup (null without the PawnFaces assets). */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> MarkMaterial;

	UPROPERTY()
	TArray<TObjectPtr<UTexture>> TattooTextures;

	UPROPERTY()
	TArray<TObjectPtr<UTexture>> ScarTextures;

	UPROPERTY()
	TObjectPtr<UTexture> BodyHairTexture;

	/** V2b: hair cards (static mesh on the head bone), shown instead of the hair strands away from full detail. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HairCards;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HairCardsMaterial;

	/** Groom components (by name) with nothing to draw. */
	TSet<FName> EmptyGrooms;

	UPROPERTY()
	TArray<TObjectPtr<UMeshComponent>> WornMeshes;

	TArray<uint32> WornMeshItems;

	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> BareLayer;

	/** V2b: the bare layer's skin material instances (empty without the PawnFaces assets: then it keeps the garment colour). */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BareSkins;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> DefaultTop;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> DefaultTrousers;
	TObjectPtr<USkeletalMeshComponent> DefaultShoes;

	FSimPawnApparel Apparel;
	TMap<uint32, FString> GarmentCuts;
	uint32 GarmentMorphHash = 0;
	/** The shapes any worn garment, limb or stump end really has, and what each was last set to: the rest of the body's
	 *  shapes (a talking face) never touch the clothes. Gathered again when GarmentMorphHash is 0. */
	TArray<FName> GarmentShapeNames;
	TArray<float> GarmentShapeValues;
	bool bGarmentShapesKept = false;
	void GatherMorphFollowers(TArray<USkeletalMeshComponent*, TInlineAllocator<16>>& Out) const;
	/** The garments' Bend_* weights last set (UpdateGarmentBends), -1 = not set since the morphs were last cleared. */
	TArray<float> GarmentBendWeights;
	TOptional<float> BodyGirth;
	float ClothBendScale = 1.0f;
	/** The rest pose's bend features (GarmentBends.h), worked out once per body mesh. */
	TWeakObjectPtr<const USkeletalMesh> GarmentBendRestMesh;
	TArray<int32> GarmentBendBones;
	TArray<FVector> GarmentBendRestPos;
	FQuat GarmentBendRestChest = FQuat::Identity;
	FQuat GarmentBendRestPelvis = FQuat::Identity;
	/** The body's hair sections hidden under a hat (shown again when it comes off). */
	TArray<int32> CoveredHairSections;
	/** The body's pubic hair sections hidden under trousers. */
	TArray<int32> CoveredPubicSections;
	bool bHeadwearDrawn = false;
	/** The worn garments' cover bits (their UGarmentCoverData), without the crotch bit. */
	uint32 GarmentCoverBits = 0;
	/** The worn suit's body (`visual.suit.body`): the one being worn, and what is drawn now on the way to it or back. */
	colony::SuitBody SuitTarget;
	colony::SuitBody SuitBody;
	bool bSuitDrawn = false;
	float SuitBackCm = 0.0f;
	/** The cover bits last given to the body without the limbs' (SetMakeHumanCoverBits adds LimbCoverBits to them). */
	uint32 BodyCoverBits = 0;
	/** The natural limbs' skin hidden under a fitted wooden, prosthetic or mechanical limb (MakeHumanLimbCoverBit + slot). */
	uint32 LimbCoverBits = 0;
	FHarpyLook Harpy;
	TWeakObjectPtr<const USkeletalMesh> HarpyBody;  // the body mesh the parts were hung on
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> HarpyLegs;  // left, right
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> HarpyWings;
	bool bExecutionHands = false;
	// Wings and tails out of the way (PawnRest.cpp, docs/design/wings-tails-rest.md).
	colony::WingRest WingsAtRest;
	/** Down or dead nothing holds the wings: they hang, trail and lie by their own weight (docs/design/flight.md "Limp"). */
	colony::WingLimp WingsLimp;
	bool UpdateLimpWings(const colony::ThingView& Now, float DeltaTime);
	bool bRestWings = false;      // ...and they have been folded once
	TWeakObjectPtr<const USkeletalMesh> TailBindFrom;  // the mesh whose tail the pose moves, and the body it is on...
	TWeakObjectPtr<const USkeletalMesh> TailBindBody;
	TArray<FTransform> TailBind;  // ...and that mesh's own tail joints, from the body's first one
	colony::TailGround RestGround;  // how the ground lies behind it, for a tail; and where it stood when that was looked at
	FTransform RestGroundAt;
	bool bRestGround = false;
	bool bRestTail = false;       // it has a tail long enough to lay down
	colony::RestSeat RestSeat;    // what it sits or lies on, or stands before, in RestFrame
	FTransform RestFrame;
	colony::Entity RestSeatId = colony::kNoEntity;
	float RestForwardCm = 0.0f;   // it sits this much further forward, for room before the chair's back
	float RestLookIn = 0.0f;      // seconds to the next look round: how wide the way is, who is near, the room to either side
	float RestWideM = 9.0f;
	float RestNearM = 9.0f;
	float RestRoomM[2] = {9.0f, 9.0f};
	float FlightWeight = 0.0f;    // how much of the wings the flight pose has now (docs/design/flight.md)
	float FlightBody = 0.0f;      // ...and of the body, which is back in the ground's animation sooner
	colony::FlightPoseIn FlightLast;
	colony::FlightTail FlightTail;
	colony::FlightPose FlightPose;
	float FlightCarries = 0.0f;   // someone hangs from its feet, eased
	float FlightBeat = 0.0f;      // the soft flight's own wing beat, 0 to 1
	double FlightClock = -1.0;    // the sim's seconds at the last look, for that beat; -1 not in the air
	colony::FlightFlow FlightFlow;  // the fluid flight's memory, from the leap until the wings are folded again
	// Under a glider (PawnGlider.cpp, docs/design/gliders.md).
	bool PlaceUnderGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Feet, bool bAtOnce, float DeltaTime);
	void HoldGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Feet, float DeltaTime);
	/** Its feet are down, or it let go in the air: the cloth comes down, is folded and goes into the bag. */
	void FoldGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Feet, float DeltaTime);
	void MakeGlider(const FString& Def);
	void DestroyGlider();
	/** The cloth where GliderRoot is now: Air is what meets it (cm a second), Part how far it has been put away (below 0: it flies). */
	void PoseGliderSail(const USimSubsystem& Bridge, const FVector& Air, float GameSeconds, float Part, float GroundZ);
	void DrawGliderLines(const FVector& From, float GroundZ);
	void PlayLightLanding(float SpeedMps);
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> GliderRoot;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> GliderFrame;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> GliderSailStill;
	UPROPERTY(Transient)
	TObjectPtr<class UProceduralMeshComponent> GliderSailLive;
	FString GliderDef;            // which one hangs over it now
	float GliderWeight = 0.0f;    // how much the body hangs from it
	float GliderOpen = 0.0f;
	float GliderBank = 0.0f;
	float GliderLean = 0.0f;
	float GliderAir = 0.0f;
	float GliderTorn = 0.0f;
	float GliderClock = 0.0f;
	float GliderFoldPart = -1.0f;  // how far it has been put away, below 0 while it flies
	bool bGliderFoldedNow = false; // this frame's part of that is done
	uint32 GliderSeed = 1;
	int32 GliderSailShape = -1;    // which of its shapes the drawn cloth has: another once it tears
	FVector GliderGrip = FVector::ZeroVector;  // where the hands were
	TSharedPtr<colony::cloth::Sail> GliderCloth;
	bool bGliderCanopy = false;
	bool bGliderFlare = false;
	bool bGliderHeld = false;
	bool bGliderLanded = false;
	FVector2D GliderSwing = FVector2D::ZeroVector;      // degrees: back and forth, side to side
	FVector2D GliderSwingRate = FVector2D::ZeroVector;
	/** The body and wings in the air (PawnHarpy.cpp); true while the flight pose has any of it. */
	bool UpdateFlight(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, bool bAtOnce, float DeltaTime);
	void DestroyHarpy();
	void SeatHarpyWings();
	void PoseHarpyWings();
	/** Holes, rips and broken feathers: how hurt each wing is, left then right, 0 to 1. */
	void SetWingsHurt(float Left, float Right);
	/** Tells the wings and the tail how much room they have this frame, and moves the wings. */
	void UpdateRestPose(const USimSubsystem& Bridge, const colony::ThingView& Now, bool bSeated, bool bFlies, float DeltaTime);
	// Laying an egg (PawnEgg.cpp, docs/design/egg-laying.md).
	void UpdateEggLaying(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, bool bFlies, float DeltaTime);
	/** The egg under the skin of her belly, until it is out (EggBelly.h, USkinStretchSubsystem). */
	void ShowEggBelly(bool bLays);
	float EggWeight = 0.0f;       // how much of the body the egg pose has, eased
	colony::EggPoseIn EggLast;
	colony::EggLook EggFace;
	uint32 EggSeen = 0;           // the egg let go of already
	/** On her bed for it: how high the mattress carries her, and the step up and down over its edge. */
	void UpdateEggBed(const USimSubsystem& Bridge, const colony::ThingView& Now, bool bOff, float DeltaTime);
	/** The egg is wet when it comes and dries as it lies there. */
	void DryEgg(float DeltaTime);
	colony::Entity EggBed = colony::kNoEntity;  // kept until she is off it again
	FBox2f EggBedPlan = FBox2f(ForceInit);      // its plan, sim metres
	float EggBedTopCm = 0.0f;
	float EggBedShare = 0.0f;     // eased in when she is on it already as it begins
	float EggLiftCm = 0.0f;
	float EggStepWeight = 0.0f;
	colony::EggStep EggStepNow;
	TWeakObjectPtr<UInstancedStaticMeshComponent> EggFilm;
	float EggFilmLeft = 0.0f;     // 1 wet, 0 dry
	bool FindRestSeat(const USimSubsystem& Bridge, const colony::ThingView& Now);
	static float GetSleepLiftCm(const USimSubsystem& Bridge, const colony::ThingView& Now);
	void SetHarpyLine(UMeshComponent* Mesh) const;
	void UpdateHarpy(const colony::ThingView& Now, bool bSeated, bool bFlies, float DeltaTime);
	FKinLook Kin;
	TWeakObjectPtr<const USkeletalMesh> KinBody;  // the body mesh the parts were hung on
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> KinSkins;  // the skin's instances that have the coat
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> KinParts;
	int32 KinEarCover = 0;
	float KinHeadWeight = 0.0f;
	bool bKinShaped = false;  // the body has a kin's shapes on
	void DestroyKin();
	void UpdateKinCover();
	int32 Race = 0;                               // RaceArt.h's RaceKinds
	FLinearColor RaceSkin = FLinearColor::Black;  // this person's own skin (linear)
	float RaceFeatures = 1.0f;
	colony::RaceFaceWeights RaceFaces = {};
	bool bRaceLifelike = true;  // the skin sheet that is on (RaceSheetName)
	TWeakObjectPtr<const USkeletalMesh> RaceBody;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> RaceSkins;  // the skin's instances that have the race's sheet
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> RaceParts;
	int32 RaceEarCover = 0;
	void DestroyRace();
	/** Shuts the eyes of a race's own faces all the way, whatever moved the lids. */
	void UpdateRaceBlink();
	void UpdateRaceCover();
	/** One drawn limb per slot (colony::LimbSlot), the garment it shows and the tiers and broken bits last applied. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> LimbMeshes;
	TArray<FString> LimbGarments;
	uint32 LimbKey = 0;
	/** Broken artificial legs (bit 0 left, 1 right): the body drags them as a badly hurt leg. */
	uint8 BrokenLegs = 0;
	/** Folded limbs given back (a lost arm fitted with an artificial one): the stump caps made for each severed bit,
	 *  so they go again. */
	TMap<uint16, TArray<TWeakObjectPtr<USceneComponent>>> SeveredStumps;
	TMap<uint16, TArray<TWeakObjectPtr<USceneComponent>>> SeveredBitParts;
	/** Each bone's own size against the rest pose's (X, Y, Z its scale, W how much longer the bone leading to it is: a build's long
	 *  shins, big hands), as the body was drawn when a limb came off: a piece made after the cut folded them away keeps them. */
	TMap<FName, FVector4f> SeveredLimbSizes;
	void KeepLimbSizes(FName Bone);
	/** The authored stump ends drawn at cuts (tools/makehuman/mh_stumps.py): they follow the body's build like garments. */
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> StumpEnds;
	/** The body's authored stump end for a severed bit (SK_MHG_<base>_Stump_<Cut>), on the body's pose, its wound in
	 *  M_GoreStump and its skin collar in the body's own skin material; null where this body has none (then the
	 *  procedural cap, GoreStump.cpp). SeveredPieceActor.cpp. */
	USkeletalMeshComponent* MakeStumpEnd(uint16 Bit);
	/** Unfolds the limbs in `Bits` (SeveredBits) again: the sim fitted an artificial limb where one was lost. */
	void RestoreSevered(uint16 Bits);
	uint64 ApparelKey = 0;
	bool bApparelApplied = false;
	bool bBareLayerTried = false;
	bool bFullBody = false;
	FName AppliedFacePreset;
	// A MakeHuman character drawn instead of the MetaHuman (docs/design/makehuman.md): its mesh, retargeted from the hidden mannequin.
	TObjectPtr<USkeletalMeshComponent> MakeHumanMesh;
	FString AppliedMakeHuman;
	/** The character screen's look text put on the MakeHuman body (ApplyCreatorLook); cleared when the body is remade. */
	FString AppliedCreatorLook;
	/** Whether the new body builds were on when that look was put on (CreatorPeople::BuildsOn): put on again when switched. */
	bool bAppliedBuilds = true;
	/** The same for the races' new looks (CreatorPeople::RaceLooksOn). */
	bool bAppliedRaces = true;
	bool bAppliedLifelike = true;
	bool bAppliedLifelikeClose = true;
	bool bAppliedSkinLively = false;
	void ApplyMakeHuman(USimPawnSubsystem& Pawns);
	bool bHairHidden = false;
	int32 ApparelRebuilds = 0;
	/** The jump pack's flame meshes (part of WornMeshes) and their rest scale, and the light they cast. */
	TArray<TObjectPtr<UStaticMeshComponent>> JetFlames;
	TArray<FVector> JetFlameScales;
	UPROPERTY()
	TObjectPtr<class UPointLightComponent> JetLight;
	float JetBurn = 0.0f;
	float JetClock = 0.0f;
	bool bJetWasBurning = false;

	void SpawnRagdollFloor();
	/** Lays the ragdoll's floor on the ground under this point (the body's hips once it moves). */
	void PlaceRagdollFloor(const FVector& Over);
	/** The hit reaction's lean and the melee pose, applied to the body together. */
	void ApplyBodyPose(float GameDelta, bool bBlocking);
	void AdvanceJump(float GameDelta);
	/** Animate after this frame's move: the meshes tick in TG_PostUpdateWork (TG_PrePhysics while a ragdoll). */
	void UpdateMeshTickGroups();
	/** The swing or block, plus the dodge: what the body and the weapon do now. */
	FMeleePose ComputeMeleePose() const;

	/** An invisible slab at the ground under a ragdoll (the ground is drawn from the sim and has no collision). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RagdollFloor;
	/** The ground plane under the ragdoll (its floor's top) and its normal: no part may sink below it (sneed 2026-11-23:
	 *  a minigun pushed a corpse into the ground). */
	FVector RagdollGround = FVector::ZeroVector;
	FVector RagdollGroundNormal = FVector::UpVector;
	FVector RagdollFloorAnchor = FVector::ZeroVector;  // where the floor was laid under
	int32 RagdollFloorMoves = 0;
	int32 RagdollUnsinks = 0;

	FSimPawnLooks Looks;
	bool bHasLooks = false;
	float BodyMassKg = 70.0f;
	bool bRagdoll = false;
	/** A punt (PuntDowned): limp for a moment, then RecoverAge counts the ease back into the animation (below 0: none). */
	bool bPunt = false;
	float PuntSeconds = 0.0f;
	float RecoverAge = -1.0f;
	/** How long the ease back takes (a punt's slow gather, a ragdoll's wake). */
	float RecoverSeconds = 1.3f;
	/** Ragdolls eased back into the animation from the pose they lay in (StopRagdoll). */
	int32 RagdollRecoveries = 0;
	/** The way the body lay when its ragdoll ended (PawnLyingSide: 0 back, 1 front, 2 left, 3 right; -1 unknown) and
	 *  seconds since (below 0: never): the get-up the sim plays next is the one for that side. */
	int32 LyingSide = -1;
	float LyingSideAge = -1.0f;
	int32 MotionGetUpSide = INDEX_NONE;
	FVector GetUpPlantOffset = FVector::ZeroVector;
	/** Get-ups drawn with the clip for the side the body really lay on instead of the sim's. */
	int32 GetUpsMatched = 0;
	int32 PuntsPlayed = 0;
	int32 PuntRecoveries = 0;
	void UpdatePunt(float DeltaTime);
	void UpdatePuntRecover(float DeltaTime);
	/** Out of a ragdoll and into the animation: from the pose it lies in, eased over `Seconds`. */
	void EaseOutOfRagdoll(float Seconds);
	/** Thrown bodies (docs/design/thrown-bodies.md): the physics body hangs from the jaws or follows the sim's flight, its
	 *  limbs kicking and bracing while it lives, and gets up from the way it came to lie. */
	void UpdateTossed(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle, float DeltaTime, float Speed);
	void BeginTossed(const USimSubsystem& Bridge, const colony::ThingView& Now);
	void SteerTossed(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle, float DeltaTime, float Speed);
	void StruggleTossed(const colony::ThingView& Now, float DeltaTime, bool bHeld);
	/** In the jaws its thighs leave the mouth sideways, never up into the head or down through the jaw (no-clipping.md). */
	void KeepThighsInLane(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle, float DeltaTime);
	bool bTossed = false;
	bool bTossedInJaws = false;
	float TossSeconds = 0.0f;
	float TossSide = 1.0f;           // which way across the jaws its head hangs
	/** Across the jaws it is in, to the beast's right (world): as its mouth is drawn, tipped with its head; level across its way
	 *  for a beast whose mouth isn't known. */
	/** The flyer whose feet hold it (docs/design/flight.md), else null: a beast's jaws, or nobody. */
	const ASimPawnActor* TalonsOf(const colony::ThingView& Now) const;
	FVector JawsAcross(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Middle) const;
	float TossSpin = 0.0f;           // radians a second it still has to be given
	FVector TossLed = FVector::ZeroVector;  // where the sim had its middle last frame
	bool bGetUpFromFront = false;    // the get-up drawn after a throw: from its front, or its back
	bool bGetUpPicked = false;
	int32 Tosses = 0;
	int32 TossRecoveries = 0;
	bool bRagdollCarried = false;
	bool bRagdollGlued = false;
	float RagdollSeconds = 0.0f;
	float RagdollStillSeconds = 0.0f;
	float RagdollCreepSeconds = 0.0f;
	TArray<FVector> RagdollStaySpots;  // where its parts were when it last went anywhere, and how long ago that is
	float RagdollStaySeconds = 0.0f;
	float RagdollPinSeconds = 0.0f;   // PinRagdoll: damped still until this runs out
	bool bRagdollBlastThrown = false; // thrown by a blast: left where it flew, not steered back over its spot
	bool bRagdollDrawnBack = false;   // late, and so far off its spot that it is drawn back
	bool bRagdollWasDrawnBack = false;  // and that has been done since it fell or was last pushed
	double RagdollOffSpotCm = 0.0;    // how far its hips lie from the sim's spot (the tether's, for the smokes)
	FName RagdollFastestPart;
	float RagdollFastest = 0.0f;
	bool bSoftTissueBeforeRagdoll = true;
	int32 RagdollSleeps = 0;
	int32 RagdollPushes = 0;
	int32 RagdollTethers = 0;
	int32 RagdollHitPushes = 0;
	int32 RagdollsWeighed = 0;
	int32 RagdollPins = 0;
	void UpdateRagdollRest(float DeltaTime);
	/** A downed body's ragdoll is drawn over its sim spot: its pelvis is steered back there while it falls. */
	void UpdateRagdollTether(const FVector& SimSpot, float DeltaTime);
	/** The tick group the meshes were last put in, and how many meshes that was (more come with looks). */
	int32 MeshTickGroup = -1;
	int32 MeshTickCount = 0;
	uint16 SeveredShown = 0;
	bool bWingWhole = false;  // for a moment: a wing already folded away is read whole for the piece that flies off
	int32 SeveredCaps = 0;
	int32 StumpEndsMade = 0;
	int32 SeveredStrandsMoved = 0;
	/** The trunk burst: the body hides once GibHideFrames more frames have passed (pieces copy it first). */
	bool bGibPending = false;
	bool bGibHidden = false;
	bool bGibsBurst = false;
	int32 GibHideFrames = 0;
	int32 GibsThrown = 0;
	void HideGibbedBody();
	/** Meshes hidden whole because the head is off (a MetaHuman face); they still go into the head's piece. Only meshes
	 *  that were really drawn: the hidden MetaHuman under a MakeHuman body never goes in (its face, posed long ago where
	 *  the body once stood, was stretched from the stump into a long tube). */
	TSet<TWeakObjectPtr<class USkinnedMeshComponent>> SeveredHidden;
	/** What hung on a cut bone (a hat, hair cards, horns) and was drawn until the cut hid it: it still goes into the piece. */
	TSet<TWeakObjectPtr<class USceneComponent>> SeveredHiddenParts;
	int32 RagdollsStarted = 0;
	float ReactionAge = kHitReactionSeconds;
	int32 HitClipsPlayed = 0;
	// The react to a hit playing on the upper body, how long it has played (game seconds) and when it is let go.
	TWeakObjectPtr<class UAnimMontage> HitMontage;
	float HitClipAge = 0.0f;
	float HitClipEndSeconds = 0.0f;
	float ReactionStrength = 0.0f;
	FVector ReactionDirection = FVector::ForwardVector;
	float LeanDegrees = 0.0f;
	/** The hit lean drawn last, and the one a new hit took over from (eased out under the new one). */
	FQuat LeanShown = FQuat::Identity;
	FQuat ParryLean = FQuat::Identity;
	FQuat LeanCarry = FQuat::Identity;
	int32 HitReactions = 0;
	int32 FleshKicks = 0;

	FMeleeSwingTrack Swing;
	float BlockBlend = 0.0f;
	/** Seconds the drawn guard stays up after the sim's block ends. */
	float BlockHoldLeft = 0.0f;
	float StanceHeight = 1.0f;
	float KissBend = 0.0f;
	float RailBend = 0.0f;  // degrees the trunk comes up to lean on a rail of this height
	bool bKissingNow = false;
	float DodgeAge = kDodgeSeconds;
	float DodgeSide = 1.0f;
	float HitStopLeft = 0.0f;
	bool bStruckStill = false;
	int32 StruckStills = 0;
	// Real seconds since the last hit-stop ended: the clip catches up on the sim smoothly, no jump to its moment.
	float SinceHitStop = 99.0f;
	/** Real seconds the sim's clip has been drawn, and how far (seconds, + = behind) it was off the sim's moment last frame. */
	float MotionClipShownFor = 0.0f;
	float MotionClipDrift = 0.0f;
	/** Real seconds the sim has disagreed with the swing on screen (a swing the sim called off). */
	float SwingMismatch = 0.0f;
	bool bBodyPosed = false;
	/** Game seconds into the jump, or below nought when not jumping; how fast it was going when it jumped (cm/s). */
	float JumpAge = -1.0f;
	float JumpSpeed = 0.0f;
	float JumpStartLength = 0.0f;
	bool bJumpFalling = false;
	/** sneed 2026-11-28 ("whenever I jump the landing is messed up, I float then it glitches; make it 100% fluid"): the
	 *  jump's timing read off its own clips (PawnJumpTakeOff, PawnLandingOf). The body leaves the ground when the take-off clip's feet
	 *  do (JumpLiftDelay seconds in), the landing clip starts early enough that its feet touch down the moment the body
	 *  does (bJumpLanding), and its legs stay the clip's until it has blended back out (JumpLandLegsLeft), so the walk's
	 *  foot locks don't grab the feet half way. */
	float JumpLiftDelay = 0.0f;
	/** Heights of the lower foot in the mesh's own space (cm): when the jump began, and standing on the ground it comes
	 *  back to. */
	double JumpFootStart = 0.0;
	double JumpFootGround = 0.0;
	/** How far the body is moved (cm, up) to put the lower foot on the arc or the ground, as last set, and game seconds
	 *  since the touch-down. */
	double JumpFeetShift = 0.0;
	float JumpSinceDown = 0.0f;
	bool bJumpLanding = false;
	float JumpLandLegsLeft = 0.0f;
	/** The landing clip picked for this jump and when in it the legs start to fold under the weight (seconds at play rate
	 *  1): the moment the body reaches the ground. */
	TWeakObjectPtr<UAnimSequence> JumpLandClip;
	float JumpLandFold = 0.0f;
	/** JumpLandFold and JumpFootGround for the landing clip picked. */
	void SetJumpLanding();
	/** The shift (cm) that puts the lower foot of the pose the body has now where the jump wants it. */
	double JumpFeetWanted() const;
	/** Places the feet with this frame's pose (OnBonesFinal). */
	void RefreshJumpFeet();
	/** Seconds of game time the whole arc takes (lift delay plus the flight). */
	float JumpTotalSeconds() const;
	void StartJumpLanding(float Lead, float FrameSeconds);
	/** The height (cm) a cancelled jump was at, eased to nought; and how far into that ease it is (game seconds). */
	float JumpCancelHeight = 0.0f;
	float JumpCancelAge = 0.0f;
	/** How long the cancelled jump's height takes to ease out: kJumpCancelSeconds, or a jump attack's clip until its feet
	 *  land (the height then fitted so the hips go on from where the jump had them, JumpFitsClip). */
	float JumpCancelSeconds = kJumpCancelSeconds;
	bool bJumpEasedToLanding = false;
	/** A jump attack cut the jump short a moment ago: the next whole-body clip fits its height to it. */
	bool bJumpAttackPending = false;
	float JumpAttackWait = 0.0f;  // seconds since MarkJumpAttack while still in the air
	int32 JumpsFitted = 0;
	FString LastJumpFit;
	FString LastJumpTiming;
	/** A jump attack's whole-body clip starts at `From` (seconds, played at `Rate`): the jump's height is fitted to it. */
	void JumpFitsClip(const UAnimSequence& Clip, float From, float Rate);
	int32 JumpsPlayed = 0;
	float GroundSpeed = 0.0f;
	// A clip the sim is moving the body along (docs/design/body-motion.md): the def playing, the montage, and how far
	// the visible body is set back so that its hips stay exactly on the sim's position while the clip carries them.
	uint32 MotionClipDef = MAX_uint32;
	float MotionClipTime = 0.0f;
	float MotionClipFrom = 0.0f;  // the clip def's trim start and blow, in the animation's and the clip's seconds
	float MotionClipHit = 0.0f;
	TWeakObjectPtr<class UAnimMontage> MotionMontage;
	TWeakObjectPtr<class UAnimSequence> MotionAsset;
	int32 MotionPelvisBone = INDEX_NONE;
	FVector MotionPelvisStart = FVector::ZeroVector;
	FVector MotionOffset = FVector::ZeroVector;
	int32 MotionClipsPlayed = 0;
	/** The clip playing is drawn on the upper body only (the hips are the walk's: no set-back). */
	bool bMotionUpper = false;
	/** The sim's clip now is a stagger or flinch (it leaves the arms be, like a hit react). */
	bool bMotionReaction = false;
	/** That clip keeps to its feet (a blow, a stagger, a dodge): they hold and step (docs/design/melee-feet.md). */
	bool bMotionOnFeet = false;
	/** How much the upper-body slot leaves the arms as they are (FSimPawnAnimInputs::UpperArmsKept). */
	float UpperArmsKept = 0.0f;
	/** The last stagger or flinch played on the upper body, kept while it fades out (its arms stay kept till it is gone). */
	TWeakObjectPtr<class UAnimMontage> MotionReactMontage;
	// The whole-body clip the one now playing took over from, while it fades out: its share of the set-back.
	TWeakObjectPtr<class UAnimMontage> MotionOutMontage;
	TWeakObjectPtr<class UAnimSequence> MotionOutAsset;
	int32 MotionOutPelvisBone = INDEX_NONE;
	FVector MotionOutPelvisStart = FVector::ZeroVector;
	bool UpdateMotionClip(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta);
	// The hit layer (body-health.md part E): the zone a sim body part or a sim zone is on screen, hits so far, the hurt
	// legs (looked up a few times a second), and the crawl clip with its own set-back (its travel is in its hips too).
	ESimPawnZone ZoneOfSimZone(const USimSubsystem& Bridge, int32 SimZone) const;
	void UpdateHurt(const USimSubsystem& Bridge, const colony::ThingView& Now, float DeltaTime);
	void UpdateCrawl(const colony::ThingView& Now, float GameDelta);
	// Fight faces (docs/design/focus.md "Faces"): the pain face after a hit and the angry face in melee, eased 0 to 1 and
	// laid on the MakeHuman body's Face_ morphs over the face it had before (kept in FaceBase while either shows).
	void UpdateFightFace(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta);
	/** Kissing: leans the upper body so the two heads meet whatever the heights (docs/design/lovin.md "Kisses"). */
	void UpdateRailLean(const USimSubsystem& Bridge, const colony::ThingView& Now, float Delta);
	void UpdateKissLean(const USimSubsystem& Bridge, const colony::ThingView& Now, float Delta);
	/** A motion for two, or a hand on a patient: hands, back and head carried over to the other's body as it is drawn,
	 *  whatever the two sizes (colony::pairfit, docs/design/pair-motions.md). */
	/** Tells the body what to stay out of: itself, whoever it is with, what it rides. */
	void UpdateUnclip(const USimSubsystem& Bridge, const colony::ThingView& Now);
	void UpdatePairFit(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta);
	/** The arms as the clip has them, not as this drew them the frame before: the hidden mannequin's, at this body's lengths. */
	void PutClipArms(colony::pairfit::Body& Mine) const;
	/** An execution's last few centimetres: the killer's hands on this very body (docs/design/executions.md). True while it has them. */
	bool UpdateExecutionHands(const colony::ThingView& Now, UMakeHumanAnimInstance& Anim);
	/** What it smokes, drinks or takes meets its own lips, nose or arm, whatever the body (docs/design/smoking.md). */
	void UpdateHandToFace(const USimSubsystem& Bridge, const colony::ThingView& Now);
	bool bHandToFace = false;
	float LipsRound = 0.0f;  // how far its lips are closed round what it smokes or drinks
	colony::pairfit::Follow PairFollow;
	bool bPairFitOn = false;
	bool bHandsCarry = false;
	/** Hands and feet on a pool's edge and ladder (docs/design/pools.md "In and out"), as PlaceOverPoolEdge last found them. */
	struct FPoolHold
	{
		colony::SwimStroke Move = colony::SwimStroke::None;  // the move it is at now
		colony::PoolMove Rule;                               // the last one, kept: the sim it came from may go
		FVector Origin = FVector::ZeroVector;                // the edge stones' top
		FVector Ahead = FVector::ForwardVector;              // the way the clip faces
		double Seconds = 0.0;
		double Size = 1.0;
		float Shown = 0.0f;   // the clip's weight
		float Weight = 0.0f;
	};
	FPoolHold PoolHold;
	FVector PlaceOverPoolEdge(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::MotionView& View, const colony::PoolMove& Move, float HipsCm);
	void HoldPoolEdge(float GameDelta);
	/** Hands and feet no further apart than what holds them (docs/design/captives.md, ColonySim/Bound.h), eased in and out. */
	void UpdateBound(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta);
	/** The legs as the clip has them, like PutClipArms: hips, knees and ankles of the hidden mannequin at this body's lengths. */
	bool PutClipLegs(colony::pairfit::Body& Mine, colony::bound::Feet& Feet) const;
	colony::bound::Holds BoundHolds;      // the last ones, kept while they are eased out
	colony::bound::Rings BoundRings;
	bool bBoundRings = false;
	float BoundWeight = 0.0f;
	void ApplyFightFace();
	float PainFaceLeft = 0.0f;
	float AngryHoldLeft = 0.0f;
	float PainFace = 0.0f;
	float AngryFace = 0.0f;
	TMap<FName, float> FaceBase;
	FVector4f FaceBaseWrinkles = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
	TWeakObjectPtr<USkeletalMeshComponent> FaceBaseMesh;
	int32 PainFacesShown = 0;
	// Live faces (docs/design/faces-mocap.md): facial capture played on the MakeHuman face by the sim's mood, talk,
	// breaks, fights, pain, sleep and death, near the camera; the fight faces go on top.
	/** Draws the body with its rounder outline (its second level of detail) near the camera, when it has one. */
	void UpdateSmoothOutline();
	void UpdateLiveFace(const colony::ThingView& Now, float GameDelta, float RealDelta);
	FPawnFacePreview FacePreview;     // the character screen's expression viewer, over everything else while on
	FPawnFacePlayer LiveFace;
	FRandomStream LiveFaceRandom;
	TMap<FName, float> LiveFaceSet;   // what it set last, to clear what is no longer driven
	bool bLiveFaceActive = false;
	bool bEyesForTest = false;
	colony::BodyLifePose EyesForTest;
	bool bLiveFaceEnabled = true;
	FName LiveFaceEmotion;            // the creator's pick, else none (the sim decides)
	bool bMetaHumanFace = false;      // SetMetaHumanFace
	bool bMetaHumanShapes = false;    // SetMetaHumanShapes
	bool bMetaHumanHeadMesh = false;  // SetMetaHumanHeadMesh
	bool bAppliedHeadMesh = false;    // which body ApplyMakeHuman put on (the base's or its MetaHuman-head one)
	bool bMetaHumanRig = false;       // SetMetaHumanRig
	void ResetFaceShapes();           // the face's morphs back to 0 after a switch of face shapes
	bool bLiveFaceTalk = false;
	float LiveFaceAmount = 1.0f;
	FName SceneGesture;
	float LipSyncShare = 0.0f;
	float LipSyncJaw = 0.0f;
	float LipSyncClose = 0.0f;
public:
	/** Live faces on or off for this pawn (the Debug creator drives its own faces unless asked), and an emotion to show
	 *  instead of the sim's (none: the sim's), talking or not. */
	void SetLiveFace(bool bEnabled, FName Emotion = NAME_None, bool bTalk = false, float Amount = 1.0f)
	{
		bLiveFaceEnabled = bEnabled;
		LiveFaceEmotion = Emotion;
		bLiveFaceTalk = bTalk;
		LiveFaceAmount = Amount;
	}
	/** A scene has it make this gesture of the Social clips (docs/design/scenes.md "Talks"), over and over until NAME_None. */
	void SetSceneGesture(FName Gesture) { SceneGesture = Gesture; }
	bool IsLiveFaceActive() const { return bLiveFaceActive; }
	/** A smoke test moves its eyes and lids by hand (null: its own again). */
	void SetEyesForTest(const colony::BodyLifePose* Pose)
	{
		bEyesForTest = Pose != nullptr;
		EyesForTest = Pose ? *Pose : colony::BodyLifePose();
	}
	/** Lip sync now (the smoke test): how far a voice clip drives the mouth (0 to 1), and the jaw and lip-close curves then. */
	float GetLipSyncShare() const { return LipSyncShare; }
	float GetLipSyncJaw() const { return LipSyncJaw; }
	float GetLipSyncClose() const { return LipSyncClose; }
	/** The character screen's expression viewer on this face (FPawnFacePreview): a creator expression's units, a captured
	 *  emotion, or off. It plays in real time, also while the game is paused behind the screen. */
	void ShowFacePreview(const TArray<TPair<FName, float>>& Units) { FacePreview.ShowUnits(Units); }
	/** Whether its body carries ARKit's 52 face shapes (Face_AK_<curve>, docs/design/faces-mocap.md "The face shapes"). */
	bool HasArkitFace() const { return FPawnFaceMocapLibrary::HasDirectShapes(MakeHumanMesh.Get() ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr); }
	/** What its face can't show of the feelings in PawnFeelCurves (docs/design/looks-between-people.md, "Every race"): a line for each face
	 *  shape its body lacks, and for each feeling an animal's own head hardly has. Empty: it shows them all. */
	TArray<FString> MissingFeelings() const;
	void ShowFacePreviewCaptured(FName Emotion) { FacePreview.ShowCaptured(Emotion); }
	/** The character screen's "MetaHuman expressions" tick box: MetaHuman's own emotion loops instead of the capture's
	 *  while not talking (assets/face_mocap/mh_clips.json). */
	void SetMetaHumanFace(bool bOn) { bMetaHumanFace = bOn; }
	bool HasMetaHumanFace() const { return bMetaHumanFace; }
	/** The character screen's "MetaHuman face shapes" tick box: the face moves with MetaHuman's own shapes wrapped onto
	 *  this head (Face_MH_<curve>) instead of MakeHuman's faceunits ones. Works with either set of expressions. */
	void SetMetaHumanShapes(bool bOn);
	bool HasMetaHumanShapes() const { return bMetaHumanShapes; }
	/** The character screen's "MetaHuman mesh" tick box: the body with MetaHuman's head mesh, in the person's own shape, welded on at the neck
	 *  (SK_MH_<base>MH, tools/makehuman/mh_headtopo.py) in place of the base's own, when it is imported; the same
	 *  skeleton, morphs and materials, so everything else stays as it is. Changing it puts the body on afresh. */
	void SetMetaHumanHeadMesh(bool bOn);
	bool HasMetaHumanHeadMesh() const { return bMetaHumanHeadMesh; }
	/** "Full MetaHuman face rig" (tick box, look value mhRig; docs/design/faces-mocap.md): MetaHuman's face controls,
	 *  correctives, in-betweens and cross shapes (FPawnFaceMocapLibrary::ToMetaHumanRig) instead of the face shapes. */
	void SetMetaHumanRig(bool bOn);
	bool HasMetaHumanRig() const { return bMetaHumanRig; }
	void StopFacePreview() { FacePreview.Stop(); }
	const FPawnFacePreview& GetFacePreview() const { return FacePreview; }
	const FPawnFacePlayer& GetLiveFace() const { return LiveFace; }
private:
	int32 ZoneKicks = 0;
	ESimPawnZone LastKickZone = ESimPawnZone::Torso;
	float HurtAge = 1.0f;
	float LimpLeft = 0.0f;
	float LimpRight = 0.0f;
	bool bPatchPosed = false;
	ESimPawnZone PatchZone = ESimPawnZone::Torso;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CrawlClip;
	bool bCrawlClipTried = false;
	bool bCrawling = false;
	int32 CrawlsPlayed = 0;
	TWeakObjectPtr<class UAnimMontage> CrawlMontage;
	int32 CrawlPelvisBone = INDEX_NONE;
	FVector CrawlPelvisStart = FVector::ZeroVector;
	float CrawlClipSpeed = 40.0f;
	FVector CrawlOffset = FVector::ZeroVector;
	float CrawlLastYaw = 0.0f;   // the drawn facing last frame, for the turn's limb speed
	float CrawlTurnSpeed = 0.0f; // cm/s the hands travel turning the body round (eased)
	// A wall climb (docs/design/climbing.md): the Game Animation Sample's climb onto a ledge, its time following the sim's
	// climb (on the face, then over the top), with its own set-back (its travel is in its root), facing the wall.
	void UpdateWallClimb(const USimSubsystem& Bridge, const colony::ThingView& Now);
	/** A finisher that kneels (docs/design/lock-on.md "Finishers"): the body goes down into the crouch over the body on
	 *  the ground while the weapon is driven in (UWeaponDrawSubsystem), and comes back up at its end. */
	void UpdateFinisherKneel(const USimSubsystem& Bridge, const colony::ThingView& Now);
	bool bFreeHandKneel = false;
	TWeakObjectPtr<class UAnimMontage> KneelMontage;
public:
	/** Finishers this body has knelt for (smoke tests). */
	int32 GetFinisherKneels() const { return FinisherKneels; }
private:
	int32 FinisherKneels = 0;
	UPROPERTY()
	TObjectPtr<UAnimSequence> WallClimbClip;
	bool bWallClimbClipTried = false;
	TWeakObjectPtr<class UAnimMontage> WallClimbMontage;
	FVector WallClimbOffset = FVector::ZeroVector;
	int32 WallClimbsPlayed = 0;
	// Parkour (docs/design/parkour.md): a vault, mantle, climb, drop or landing the sim has the pawn in, drawn with the
	// Game Animation Sample's traversal clips (and Mixamo's hand-over-hand climb) held at the sim's moment, the clip's
	// root path warped so it passes over the real obstacle and ends exactly where the sim's move ends.
	void UpdateTraverse(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before);
	/** Climbing onto a horse, a motorcycle or into a vehicle, and off again (riding.md "Getting on and off"): a mocap clip held
	 *  at the sim's moment, its way from where the pawn stood to the seat (or back) stretched to fit. `SeatHip` is the saddle's
	 *  top, the frame the mount's. Says where the body stands and how much of the seat's own pose it is in (0 to 1). False:
	 *  no clip, or not climbing. */
	bool UpdateRideClimb(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Location,
		const FTransform& SeatFrame, const FVector& SeatHip, const FVector& SeatFoot, FVector& OutAt, float& OutYaw, float& OutSeated);
	void PlayRideClimbClip(UAnimSequence* Clip);
	UPROPERTY()
	TObjectPtr<UAnimSequence> RideClimbClip;
	TWeakObjectPtr<class UAnimMontage> RideClimbMontage;
	FVector RideClimbHips = FVector::ZeroVector;  // cm, world: the clip's hips off its root as last drawn (they fade with it)
	float RideClimbYaw = 0.0f;                    // the way it faced as it began
	int8 RideClimbShown = 0;
	int32 RideClimbsPlayed = 0;
	/** The seat it last sat on: getting off starts from there. Hip, feet and hands as UAircraftSubsystem::FRiderSeat. */
	struct FLastSeat
	{
		bool bSet = false;
		FTransform Frame;
		FVector Hip = FVector::ZeroVector;
		FVector Foot[2] = {FVector::ZeroVector, FVector::ZeroVector};
		FVector Hand[2] = {FVector::ZeroVector, FVector::ZeroVector};
	};
	FLastSeat LastSeat;
public:
	/** Climbs on and off drawn with their clips so far, for smoke tests. */
	int32 GetRideClimbsPlayed() const { return RideClimbsPlayed; }
private:
	/** More moves (parkour.md, take-cover.md): hanging from an edge (still or shimmying), a ladder, stairs and cover, each a
	 *  looping Mixamo clip played as fast as the sim moves the body, its hips' travel taken back out (no sliding, no pop
	 *  at the loop). Holds while a traverse, a wall climb or a ragdoll has the body. */
	void UpdateMoreMoves(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta);
	/** Everyday motions (sneed 2026-11-29, docs/design/pawns.md "Everyday motions"): the looping clip for what the sim has
	 *  the pawn doing (sowing, pulling plants, picking fruit, milking, dancing at a party, a talk's gestures, coughing in a
	 *  sick bed, a seizure when stunned), or null. SpeedCm is set for a clip that walks (the catwalk). */
	UAnimSequence* PickEverydayMotion(const USimSubsystem& Bridge, const colony::ThingView& Now, float& SpeedCm) const;
	/** The motion-capture clips of everyday life (docs/design/mocap-clips.md "In the game"): asks this pawn's MotionTrack which
	 *  clip to show for the snapshot's motion, shows it at that moment and puts the body where the sim says (up to the
	 *  bench, over the chair, along the bed). False when none is on: the older motions go on. */
	bool UpdateMotionCue(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta, bool bMayPlay);
	/** The sleeping pose (or, sick and awake, the cough) of a pawn in bed. */
	UAnimSequence* PickBedPose(const USimSubsystem& Bridge, const colony::ThingView& Now) const;
	colony::MotionTrack MotionTrack;
	/** A load carried on the way somewhere: its clip on the upper body, the walk under it goes on. */
	void UpdateLoadCue(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta, bool bMayPlay);
	colony::MotionTrack LoadTrack;
	TWeakObjectPtr<class UAnimMontage> LoadMontage;
	uint32 LoadShown = 0;
	float MotionSeatCm = 0.0f;     // the seat or mattress it is on, kept while it gets up
	uint32 MotionShown = 0;        // the track's serial the slot shows
	float MoveLoopBlendOut = 0.25f;
	UPROPERTY()
	TObjectPtr<UAnimSequence> MoveLoopClip;
	TWeakObjectPtr<class UAnimMontage> MoveLoopMontage;
	FVector MoveLoopOffset = FVector::ZeroVector;
	float MoveLoopRate = 1.0f;
	/** Where the loop is (s): the clip is set there every frame, so its hips and the travel taken out are the same frame's
	 *  (played on by itself, the pose was a frame ahead and a loop's wrap popped the body by its whole cycle). */
	float MoveLoopTime = 0.0f;
	/** The loop's travel taken out in full (before its blend weight), and the last loop's while it blends out: a clip's
	 *  hips can be a metre off its root (stepping to cover), so its offset fades with it, not in one frame. */
	FVector MoveLoopFull = FVector::ZeroVector;
	TWeakObjectPtr<class UAnimMontage> MoveLoopFadeMontage;
	FVector MoveLoopFadeFull = FVector::ZeroVector;
	/** On a seat or a bed: the same way (across the ground) in the world's axes, so that turning about the sim's spot doesn't swing the body round it. */
	FVector MoveLoopPlace = FVector::ZeroVector;
	FVector MoveLoopFadePlace = FVector::ZeroVector;
	bool bMoveLoopPlaced = false;
	bool bMoveLoopFadePlaced = false;
	bool bMoveLoopHeld = false;  // held at a moment (stepping into cover) instead of looping
	/** The last loop's travel, weighted as it blends out (nought once it has). */
	FVector MoveLoopFadeOffsetNow();
public:
	/** The looping move clip on screen, for smoke tests ("" if none). */
	FString GetMoveLoopName() const { return MoveLoopClip && MoveLoopMontage.IsValid() ? MoveLoopClip->GetName() : FString(); }
	FVector GetMoveLoopOffset() const { return MoveLoopOffset; }
	/** What it carries on its way (WorkMotion::upper), over the walk: the arms and the back of that clip. */
	const colony::MotionTrack& GetLoadTrack() const { return LoadTrack; }
	/** Whether a hit's clip is on the body now. */
	bool IsHitReacting() const;
	UMakeHumanAnimInstance* GetMakeHumanAnim() const;
	/** The everyday motion it is in (docs/design/mocap-clips.md), for smoke tests. */
	const colony::MotionTrack& GetMotionTrack() const { return MotionTrack; }
private:
	/** Starts Clip as the traverse's montage (held still: its time is set from the sim), blending from what played. */
	void PlayTraverseClip(UAnimSequence* Clip, float BlendIn, int32 Loops);
	UPROPERTY()
	TObjectPtr<UAnimSequence> TraverseClip;
	UPROPERTY()
	TObjectPtr<UAnimSequence> TraverseLoopClip;
	TWeakObjectPtr<class UAnimMontage> TraverseMontage;
	TWeakObjectPtr<class UAnimMontage> LandFadeMontage;  // a finished landing's clip while it fades out
	FVector LandFadeOffset = FVector::ZeroVector;       // its placing at full weight (actor frame, cm)
	TWeakObjectPtr<class UAnimMontage> MixamoFadeMontage;  // a finished Mixamo move's clip (a slide, a hang) while it fades out
	FVector MixamoFadeOffset = FVector::ZeroVector;      // its travel taken out, in full, scaled by its weight as it fades
	FVector TraverseOffset = FVector::ZeroVector;
	FDelegateHandle BonesFinalizedHandle;  // OnBonesFinal, when the body's bones are final
	FVector TraverseLandCarry = FVector::ZeroVector;  // cm: the hips and lowest joint as the move before a landing left them
	bool bTraverseLandCarried = false;
	FVector TraverseLandOffset = FVector::ZeroVector;  // a landing's placing as last worked out from the drawn pose
	int64 TraverseStarted = -1;
	uint8 TraverseKindShown = 0;
	uint8 TraverseLandingShown = 0;
	int32 TraversePart = -1;        // the climb's part on screen: 0 run-up and catch, 1 hand over hand, 2 pull over
	float TraverseFrom = 0.0f;      // clip seconds the move's (or the catch's) first moment plays
	float TraverseGrab = 0.0f;      // clip seconds the hands have the edge (Climb)
	float TraverseTo = 0.0f;        // clip seconds its last moment plays
	float TraverseSpeedShown = 0.0f;
	float TraverseVaultPeak = 0.0f;  // cm the vault clip's root rises over its stretch's start
	float TraverseLoopRise = 0.0f;  // cm the loop clip's hips rise in one cycle, for this body
	int32 TraverseLoopPelvis = INDEX_NONE;
	FVector TraverseLoopPelvisStart = FVector::ZeroVector;
	bool bTraverseLoopTried = false;
	/** A wall climb drawn with Mixamo's climbing set (sneed 2026-12-09: "not a sheer climb, I go inside the wall then slide
	 *  up"): reaching up into the hand-over-hand pose, "Climbing Up Wall" in whole cycles, "Climbing To Top" over the edge,
	 *  hands and feet held on the face. False (and the old clips play) when the clips aren't there. */
	bool UpdateWallClimb(const class USimSubsystem& Bridge, const colony::TraverseView& T, float Time);
	UPROPERTY()
	TObjectPtr<UAnimSequence> ClimbTopClip;
	UPROPERTY()
	TObjectPtr<UAnimSequence> ClimbShownClip;
	bool bClimbTopTried = false;
	bool bClimbMixamoShown = false;     // the move on screen is drawn by UpdateWallClimb
	FVector ClimbCarry = FVector::ZeroVector;  // cm, actor frame: what the last part left, eased out over the next
	FVector TraverseStartCarry = FVector::ZeroVector;  // cm, actor frame: the last move's warp still fading when the next began, eased out
	float ClimbShownTime = 0.0f;  // the climb's own time (s) as drawn last frame
	float ClimbFaceMove = 0.0f;  // cm along the climb: the hands-and-feet-off-the-face correction as drawn (eased)
	int32 WallClimbFrames = 0;
	float WallClimbMaxInside = 0.0f;    // cm: the deepest a hand or foot was drawn inside the face (smoke test)
public:
	int32 GetWallClimbFrames() const { return WallClimbFrames; }
	float GetWallClimbMaxInside() const { return WallClimbMaxInside; }
private:
	int32 TraversesPlayed = 0;
	/** The lineage's jump height (cat-strain 2), from the snapshot, and the one fixed for the jump under way. */
	float JumpHeightFactor = 1.0f;
	float JumpFactor = 1.0f;
	float RollProgress = 0.0f;
	float RollAngle = 0.0f;
	FVector RollDirection = FVector::ForwardVector;
	int32 RollsSeen = 0;
	int32 DodgesPlayed = 0;
	int32 HitStops = 0;

	colony::Entity Thing = colony::kNoEntity;
	ESimPawnDetail Detail = ESimPawnDetail::Full;
	bool bInRays = true;
	float CruiseSpeed = 400.0f;
	float Yaw = 0.0f;
	/** The facing drawn (degrees): Yaw, through a damped spring, so a body the sim turns 30 degrees in a few frames
	 *  starts and stops turning smoothly; and how fast it turns (degrees a second). */
	float DrawnYaw = 0.0f;
	/** Riding: degrees its chest is turned from the way its seat points, to shoot (riding.md). */
	float RideTwist = 0.0f;
	double SeatRiseCm = 0.0;  // how much higher this body sits than its hip joints alone say, so its rump and belly stay out of the mount
	float DrawnYawRate = 0.0f;
	/** Feet in the ice of a frost nova: the way they point, and how far off that the body last wanted to turn. */
	bool bFeetHeld = false;
	float FeetHeldYaw = 0.0f;
	float FeetHeldTurn = 0.0f;
	/** The character screen's turntable (SetPreviewSpin), on top of the facing. */
	float PreviewSpin = 0.0f;
	bool bPreviewLive = false;
	/** How much of a whole-body clip shows now (the clip playing and the one fading out). */
	float LegsClipWeight = 0.0f;
	FVector MotionSetBack(double Ahead) const;
	float SwimLiftCm = 0.0f;
	float SwimHipsCm = 0.0f;       // the hips' height in the swimming clip that shows, 0 with none
	float LastGroundCm = 0.0f;     // the ground it was drawn on last frame, and whether that was a dug pool
	bool bLastInPool = false;
	bool bPlaced = false;
	FIceHold IceHold;  // shut in ice
	/** Drawn at the player's own place last frame (else the sim's), and the gap left when that switched, easing out. */
	bool bDrawnLocal = false;
	bool bBedApproach = false;
	/** Asleep, and on which level, as it was last drawn. */
	bool bDrawnAsleep = false;
	int32 DrawnLevel = 0;
	FVector SourceEase = FVector::ZeroVector;
	bool bBodyHidden = false;
	bool bCutAway = false;
	double ActionEndSeconds = 0.0;
	/** The action playing is a short crouch (PlayAction), which stands up at once if the body starts to move. */
	bool bActionCrouch = false;
	TWeakObjectPtr<UAnimSequence> WorkLoopClip;
	int32 ActionsPlayed = 0;
};
