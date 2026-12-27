#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <string>

#include "FightSubsystem.generated.h"

class AActor;
class ASimPawnActor;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
namespace colony { class Sim; struct DrawnAim; struct HitboxView; struct ThingView; }

/** What the particles are (each has its own mesh and colour). */
enum class EFightParticle : uint8
{
	Dust,
	Chip,
	Spark,
	Blood,
	Smoke,
	Flash,
	Arc,  // electric sparks (the zeushammer's burst): blue-white, fast and short-lived
	Count,
};

/** One bullet's picture: from the muzzle along the shot, at the bullet's speed in real time. */
struct FFightTracer
{
	colony::Entity Id = colony::kNoEntity;
	colony::Entity Shooter = colony::kNoEntity;
	FVector Start = FVector::ZeroVector;
	FVector Dir = FVector::ForwardVector;
	bool bDirKnown = false;
	/** cm per real second at 1x. */
	float Speed = 21000.0f;
	/** How far the head has flown, cm. */
	float Distance = 0.0f;
	float Age = 0.0f;
	int32 Frames = 0;
	/** The hit event came: the bullet stops at End and the impact happens when the head gets there. */
	bool bEnded = false;
	FVector End = FVector::ZeroVector;
	/** A bullet that got to its hit (its impact spawned) but is kept on screen a moment longer: game seconds left. A shot at
	 *  a few metres lands in a frame or two and was never seen (sneed 2026-12-10: "im like 4 meters away and i cant see the
	 *  bullets at all"). */
	float ArrivedShow = -1.0f;
	colony::ProjectileHitKind HitKind = colony::ProjectileHitKind::None;
	colony::Entity Target = colony::kNoEntity;
	int32 Part = -1;
	float Amount = 0.0f;
	/** A blow on a guard, a shield or armour: what it would have done to the body (shown as its damage number). */
	float Stopped = 0.0f;
	/** A beam weapon's shot (defs `visual.beam`, the charge lance): drawn as one line from the muzzle to the head, this
	 *  wide (cm), and left glowing a moment after it lands (seconds left, counted once it has landed). */
	bool bBeam = false;
	/** A beam that burns (visual.beam.hot): orange red instead of blue. */
	bool bHotBeam = false;
	/** A charge or pulse weapon's bolt (the weapon's visual.plasma, or a Charge projectile): a plasma flash where it lands. */
	bool bPlasma = false;
	/** Fired by the player's side (or a friend): a laser is green, red from anyone else (sneed 2026-12-07). */
	bool bFriendly = false;
	/** A laser or charge bolt model (the Projectiles def's visual.laser): lights its way in its own colour. */
	bool bLaser = false;
	float BeamWidthCm = 6.0f;
	float BeamLinger = -1.0f;
	/** An arrow or a thrown pila (the Projectiles def's visual.mesh): drawn as that model at the head, not as a streak;
	 *  an index into UFightSubsystem's projectile models, -1 for a plain tracer. */
	int32 Model = -1;
	/** How far the model's point is ahead of its origin (visual.tip), cm: the point flies where the sim's projectile is. */
	float TipCm = 0.0f;
	/** An arrow or pila stays stuck where it lands; a bullet's model (its tracer, a bolt) does not (visual.stick false). */
	bool bStick = true;
	/** A bullet model's whole length with its tracer streak (visual.length), cm: squeezed to the distance flown at first so the
	 *  streak never pokes out behind the muzzle. 0 for none. */
	float LengthCm = 0.0f;
	/** An arrow drawn where the sim's projectile is each frame (its arc under gravity, sneed 2026-12-03), the last place and
	 *  way it was drawn, and whether its last stretch to the hit has been started from there. */
	bool bFollowed = false;
	bool bRebased = false;
	FVector LastAt = FVector::ZeroVector;
	/** An arrow taken over from the bow onto the sim's flight: how far the drawn one was off the sim's (cm), worn away
	 *  over a few frames so it never jumps sideways. */
	FVector FollowOffset = FVector::ZeroVector;
	/** The arrow's own damage before armour (its def's damageAmountBase, tuned), cm of its model's length. */
	float BaseDamage = 0.0f;
	/** A heavy thrown weapon's momentum, kg m/s (its projectile's `projectile.massKg` times its speed); 0 for others. */
	float MomentumKgMs = 0.0f;
	float ModelLengthCm = 0.0f;
	/** The share of body hits that lodge (visual.lodgeChance, the pila 0.5; the rest glance off and fall), and how long a
	 *  lodged one stays in before it falls out (visual.lodgeSeconds; 0 for the arrows' 60 s). */
	float LodgeChance = 1.0f;
	float LodgeSeconds = 0.0f;
};

/** A hit on a pawn as the sim reported it, and how far the hit point was from the pawn's hitboxes. */
struct FFightHitRecord
{
	colony::Entity Pawn = colony::kNoEntity;
	colony::ProjectileHitKind Kind = colony::ProjectileHitKind::None;
	int32 Part = -1;
	float Amount = 0.0f;
	/** Sim metres. */
	FVector Where = FVector::ZeroVector;
	/** Cm from the nearest of the pawn's hitboxes (0 on or inside one); -1 if the pawn had none. */
	float MissCm = -1.0f;
	/** The two distances MissCm is the nearer of: the sim's hitboxes and the body as drawn (-1: not measured). */
	float StockCm = -1.0f;
	float DrawnCm = -1.0f;
	/** For the report: where the drawn body stood and faced (world cm, degrees) and where the sim had it (sim metres). */
	FVector DrawnAt = FVector::ZeroVector;
	float DrawnYaw = 0.0f;
	FVector SimAt = FVector::ZeroVector;
	float SimYaw = 0.0f;
	int64 GameSeconds = 0;  // the step it happened in (USimSubsystem::GetSteps)
};

/**
 * Fights on screen (docs/design/fights.md): what the sim's ShotFired and ProjectileHit events and the
 * snapshot look like. All of it is cosmetic; the sim decides who is hit.
 *
 * - Muzzle flashes (a bright blob and a short light) and a puff of smoke at every shot.
 * - Tracers: a streak that flies from the muzzle to where the bullet ended, at the bullet's own speed.
 * - Impacts when the streak arrives: dust on ground and rock, sparks and chips on buildings, sparks on
 *   armor, a spray of blood on flesh.
 * - Hit reactions: a pawn that is hit flinches away from the shot.
 * - Ragdolls: downed and dead pawns go limp and fall (physics on a floor made under them).
 * - Wound decals (placeholder): a dark patch on the body where it was hit, and blood on the ground.
 *   Needs the M_WoundDecal material the FightMaterials commandlet makes.
 * - A placeholder gun at each armed pawn's chest (from the weapon def's `visual.parts`).
 * - The protagonist's gun: in direct mode the left mouse button fires at the crosshair through the sim
 *   (ShootCommand), R reloads, C crouches, Z lies down, E picks up the nearest gun.
 * - A hitbox debug view: `Fight.Hitboxes 1` draws every pawn's hitboxes where the sim has them.
 *
 * Console: Fight.Effects (0 turns the effects off), Fight.Hitboxes.
 */
UCLASS()
class RIM3D_API UFightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// --- The protagonist's gun (direct mode). The keys call these; tests call them directly. ---

	/** Fires at the crosshair: sends ShootCommand{player} if the gun is ready. False (and nothing sent) if
	 *  not in direct mode, no gun, the game is paused, an order went out this step, or the gun isn't ready. */
	bool Fire(float ChargeSeconds = 0.0f);
	bool Reload();
	/** A charged gun's trigger held this long (real seconds; -1 when not charging), for the charge meter. */
	float GetChargeHeld() const { return ChargeHeld; }
	/** Smokes: hold a bow's draw as if the button were held (the string is pulled back while this is on). */
	void SetScriptedBowDraw(bool bOn) { bScriptedBowDraw = bOn; }
	bool IsScriptedBowDraw() const { return bScriptedBowDraw; }
	/** Bow draws let down without a shot (tests). */
	int32 GetBowLetDowns() const { return BowLetDowns; }
	/** The player's body turning round to face the crosshair before a shot goes (sneed 2026-12-03: "I turn around and
	 *  shoot them instead"), or drawing a bow: the drawn body faces the view (PawnActor). */
	bool IsTurningToShoot() const { return TurnToShootLeft > 0.0f || ChargeHeld >= 0.0f || bAimingLob; }
	int32 GetShotsAfterTurn() const { return ShotsAfterTurn; }
	/** Tests: arrows that left from a drawn bow's nocked arrow (docs/design/bows.md). */
	int32 GetArrowsFromBow() const { return ArrowsFromBow; }
	int32 GetArrowsLodged() const { return ArrowsLodged; }
	int32 GetArrowsGlanced() const { return ArrowsGlanced; }
	/** Missed arrows that skidded off a surface too shallow to stick in, and ones that flew on past where the sim ended them. */
	int32 GetArrowsSkidded() const { return ArrowsSkidded; }
	int32 GetArrowsFlownOn() const { return ArrowsFlownOn; }
	int32 GetPilasFromHand() const { return PilasFromHand; }
	int32 GetArrowsSnapped() const { return ArrowsSnapped; }
	int32 GetChargeFxFrames() const { return ChargeFxFrames; }
	int32 GetElectricBursts() const { return ElectricBursts; }
	/** Patches your worst bleeding zone (H; body-health.md part B). False if nothing bleeds, you are down or patching already. */
	bool Patch();
	/** Crouch or stand up. */
	bool ToggleCrouch();
	/** Left Ctrl (take-cover.md): into the nearest cover in reach, or out of it. */
	bool ToggleCover();
	/** C while sprinting (parkour.md "More moves"): a slide along the run, stopping at whatever is in the way. */
	bool Slide();
	/** Lie down or stand up. */
	bool ToggleProne();
	/** Picks up the nearest gun lying within 8 m. False if there is none or one is in hand. */
	bool EquipNearest();
	/** Dodge roll (P2): sends DodgeRollCommand in the direction of `Input` (x right, y forward, both -1 to 1, relative to
	 *  where the view looks; zero is a backstep). False (and nothing sent) if not in direct mode, the pawn can't roll now or
	 *  an order went out this step. */
	bool Roll(const FVector2D& Input);
	/** The aim key's state last sent to the sim for cover (CoverAimCommand): it leans out round the side while held. */
	bool bCoverAimSent = false;
	/** Throws the chosen grenade (R picks; the first on the belt if none): at the locked-on enemy in third person, else at
	 *  the crosshair's point (F9's ThrowCommand with `player`). G held shows the way it will go (DrawThrowPath); letting go throws. */
	bool ThrowGrenade();
	/** R: the next kind of grenade on the belt. False if the belt holds one kind or none. */
	bool NextGrenade();
	/** The grenade G throws now (a Things def), invalid with an empty belt. */
	colony::DefId GetGrenadeChoice() const;
	/** G is held: the way of the throw is drawn. */
	bool IsAimingGrenade() const { return bAimingGrenade; }
	/** The same for a grenade launcher with its trigger held (any gun whose shell falls and bursts, CombatSystem::lobs). */
	bool IsAimingLob() const { return bAimingLob; }
	bool HoldsLobber() const;
	/** Holds or drops a grenade as G does, without a throw (smoke tests). */
	void SetAimingGrenade(bool bAiming) { bAimingGrenade = bAimingForTest = bAiming; }
	/** Frames the aim arc was drawn (smoke tests). */
	int32 GetGrenadeArcFrames() const { return GrenadeArcFrames; }
	/** Where the crosshair points, in Unreal world units: the nearest of the sim's ground, rock and buildings and the
	 *  bodies as they are drawn this frame (DrawnHit; animals by the sim's hitboxes), else a point 150 m out. On a drawn
	 *  body `OutDrawn` gets the pawn, the sim body part and the spot in that pawn's frame (docs/design/aiming.md).
	 *  False if not in direct mode. */
	bool ComputeAimPoint(FVector& OutWorldPoint, colony::Entity* OutPawnHit = nullptr, colony::DrawnAim* OutDrawn = nullptr) const;

	// --- Hitbox debug view ---

	void SetShowHitboxes(bool bShow);
	bool IsShowingHitboxes() const;
	/** Shapes drawn in the last frame. */
	int32 GetHitboxesDrawn() const { return HitboxesDrawn; }
	/** Cm from a sim point (metres) to the nearest hitbox of the pawn as the sim has them now; -1 if none. */
	float DistanceToHitboxesCm(colony::Entity Pawn, float X, float Y, float Z) const;

	// --- What has happened, for the smoke test and the screen ---

	int32 GetShotsSeen() const { return ShotsSeen; }
	int32 GetHitsSeen() const { return HitsSeen; }
	int32 GetPawnHitsSeen() const { return PawnHitsSeen; }
	int32 GetSnappedHits() const { return SnappedHits; }
	/** Where the last bullet met this pawn's drawn body (for the smoke tests' close looks). */
	bool GetLastBodyHit(colony::Entity Pawn, FVector& Out) const
	{
		const FVector* Found = LastBodyHits.Find(entt::to_integral(Pawn));
		if (Found)
		{
			Out = *Found;
		}
		return Found != nullptr;
	}
	int32 GetFlashes() const { return Flashes; }
	int32 GetTracersSpawned() const { return TracersSpawned; }
	int32 GetMuzzleShots() const { return MuzzleShots; }
	/** A war machine losing a part to damage (MachineRig.h shed): sparks, metal chips and a puff of smoke at At. */
	void SpawnMachineDebris(const FVector& At);
	/** An execution's blow (docs/design/executions.md): the weapon's own electricity, or (`bBurns`) the cut glowing and searing shut. */
	void SpawnExecutionFx(colony::Entity Killer, colony::Entity Victim, const FVector& At, const FVector& Direction, bool bBurns);
	/** How a machine was struck (sneed 2026-12-03: "sparks, clunks etc matching what hits them"). */
	enum class EMachineHit : uint8 { Bullet, Sharp, Blunt };
	/** A blow or shot on a machine's plate: a bullet a tight bright spray and a fleck of paint; a blade a long screeching
	 *  fan of sparks along the cut; a club or hammer a heavy burst, grit and a jolt. No blood. */
	void SpawnMachineHit(const FVector& At, const FVector& Direction, EMachineHit Kind, float Amount);
	/** Armour plates thrown off a machine as it is torn up: thin dark metal slabs that tumble and lie where they land. */
	void SpawnMachinePlates(const FVector& At, int32 Count, float SizeScale);
	/** A shot into a tree (sneed 2026-12-07): a bullet hole of torn pale wood round a dark core where it struck, wood
	 *  chips thrown out, and cracks running up and down the trunk as the tree loses hit points. Cut or fallen, it is clean. */
	void SpawnTreeMark(const FVector& At, const FVector& Direction, float Amount);
	/** Splinters and chips of fresh wood: thin slivers that tumble out and lie where they land. */
	void SpawnWoodChips(const FVector& At, const FVector& Back, int32 Count);
	int32 GetTreeMarks() const { return TreeMarks; }
	int32 GetTreeCracks() const { return TreeCracks; }
	int32 GetTreeScarsCleaned() const { return TreeScarsCleaned; }
	/** A badly hurt machine spitting sparks and smoke from its wounds (Severity 0 to 1). */
	void SpawnMachineDamageFx(const FVector& At, float Severity);
	/** A machine breaking down as it dies: a shower of sparks, arcs, smoke and a ring of plates. */
	void SpawnMachineBreakdown(const FVector& At, float SizeScale);
	int32 GetMachineHits() const { return MachineHits; }
	int32 GetMachinePlates() const { return MachinePlatesThrown; }
	int32 GetTracersArrived() const { return TracersArrived; }
	/** Tracers given up on: the bullet never showed in a snapshot, or flew too far or too long without a hit. */
	int32 GetTracersDropped() const { return TracersDropped; }
	/** Arrows and pilas drawn as their model this frame, in flight and stuck where they landed. */
	int32 GetArrowsDrawn() const { return ArrowsDrawn; }
	/** True when the spent cases are the Codex models (CasingRifle, CasingPistol, ShotgunShell), not plain boxes. */
	bool HasCasingModels() const { return bCasingModels; }
	const TArray<FFightTracer>& GetTracers() const { return Tracers; }
	int32 GetParticlesOfKind(EFightParticle Kind) const
	{
		int32 Count = 0;
		for (const FParticle& Particle : Particles)
		{
			Count += Particle.Kind == Kind ? 1 : 0;
		}
		return Count;
	}
	int32 GetImpacts() const { return Impacts; }
	int32 GetImpactsOfKind(colony::ProjectileHitKind Kind) const { return ImpactsByKind[static_cast<int32>(Kind)]; }
	int32 GetHitReactions() const { return HitReactionsPlayed; }
	/** Whole-body react clips started on bullet hits (a stumble when the sim staggered the pawn). */
	int32 GetHitClips() const { return HitClipsPlayed; }
	/** Damage numbers put up over your own hits so far. */
	int32 GetDamageNumbersShown() const { return DamageNumbersShown; }
	/** Of them, numbers over pawns hurt by your own blasts. */
	int32 GetBlastNumbersShown() const { return BlastNumbersShown; }
	/** Every damage number put up, as drawn ("12", "blocked 12" for a blow a guard stopped), for the duel recorder. */
	const TArray<FString>& GetDamageNumberLog() const { return DamageNumberLog; }
	/** Stealth marks drawn over heads so far: "?" for a suspicious enemy, "!" when one is alerted (docs/design/stealth.md). */
	int32 GetAlertMarksDrawn() const { return AlertMarksDrawn; }
	/** Blue marks drawn over those who came to help so far (docs/design/allies.md). */
	int32 GetAllyMarksDrawn() const { return AllyMarksDrawn; }
	int32 GetAlertEventsSeen() const { return AlertEventsSeen; }
	/** Of those, the hits on you (drawn red); zones knocked by hits (the hit layer, body-health.md part E); patch orders sent. */
	int32 GetDamageNumbersOnMe() const { return DamageNumbersOnMe; }
	int32 GetZoneKicks() const { return ZoneKicks; }
	int32 GetPatchOrders() const { return PatchOrders; }
	int32 GetBodyDecals() const { return BodyDecals; }
	int32 GetGroundDecals() const { return GroundDecals; }
	int32 GetRagdollsStarted() const { return RagdollsStarted; }
	/** Shots and blows that jolted a lying ragdoll (a corpse) where they struck. */
	int32 GetRagdollHitPushes() const { return RagdollHitPushes; }
	int32 GetGoredBlows() const { return GoredBlows; }
	/** Severed limbs and heads on the ground now, and how many were thrown since the start (body-health.md part F). */
	int32 GetSeveredPiecesShown() const;
	int32 GetSeveredPiecesThrown() const { return SeveredPiecesThrown; }
	/** The head cut off this body, while it lies about; null: none. */
	class ASeveredPieceActor* FindHeadOf(colony::Entity From) const;
	/** For the tests: corpses whose trunk burst into gibs, and the chunks thrown. */
	int32 GetTrunksBurst() const { return TrunksBurst; }
	int32 GetGibsThrown() const { return GibsThrown; }
	/** How many times a bullet's line knocked a severed piece. */
	int32 GetSeveredPiecesPushed() const { return SeveredPiecesPushed; }
	/** How many spent cases guns have thrown out (smoke tests). */
	int32 GetCasingsEjected() const { return CasingsEjected; }
	/** Knocks every severed piece the line from `From` to `To` passes through (body-health.md part F, "Physics"). */
	void PushSeveredPieces(const FVector& From, const FVector& To, const FVector& Dir, float Damage);
	/** An execution's blow landed (sneed 2026-12-01; MeleeHit count 3): the body is flung hard along the swing as it
	 *  goes limp and its head (cut off by the sim) flies off the same way. Dir: the swing, flat. */
	void NoteExecution(colony::Entity Attacker, colony::Entity Victim, const FVector& At, const FVector& Dir);
	int32 GetExecutionsSeen() const { return ExecutionsSeen; }
	/** How many times a blow, a swing or a passing foot knocked loose gore (a severed head, a gib, guts). */
	int32 GetLooseKicks() const { return LooseKicks; }
	int32 GetFireOrders() const { return FireOrders; }
	int32 GetHitMarkers() const { return HitMarkers; }
	int32 GetActiveTracers() const { return Tracers.Num(); }
	int32 GetActiveParticles() const { return Particles.Num(); }
	int32 GetLiveDecals() const;
	int32 GetHeldGuns() const;
	/** Largest distance (cm) between a pawn hit and the pawn's hitboxes or drawn body (the nearer; the drawn body less the
	 *  5 cm it may move on while the bullet flies) over all hits seen. */
	float GetMaxHitboxMissCm() const
	{
		float Max = 0.0f;
		for (const FFightHitRecord& Record : HitLog)
		{
			Max = FMath::Max(Max, Record.MissCm);
		}
		return Max;
	}
	/** The worst checked hit, spelled out for a smoke test's failure message (empty if none). */
	FString DescribeWorstHit() const;
	/** Hits that could be checked: a hit that downed the pawn or took off a part is not (its hitboxes changed in the same step). */
	int32 GetHitboxChecks() const
	{
		int32 Count = 0;
		for (const FFightHitRecord& Record : HitLog)
		{
			Count += Record.MissCm >= 0.0f ? 1 : 0;
		}
		return Count;
	}
	const TArray<FFightHitRecord>& GetHitLog() const { return HitLog; }
	bool IsDecalMaterialMissing() const { return bDecalMaterialMissing; }
	/** Frames in which the HUD was drawn. */
	int32 GetHudFramesDrawn() const { return HudFramesDrawn; }
	/** The top edge (screen pixels) of the weapon box bottom middle as drawn last frame, 0 when none was drawn: the hands-on
	 *  prompt and the carry box sit on top of it. */
	float GetBottomBoxTop() const { return GunBoxFrame + 1 >= GFrameCounter ? GunBoxTop : 0.0f; }
	/** The weapon in a pawn's hands, if it has one (drawn by UWeaponDrawSubsystem since U22). */
	UStaticMeshComponent* GetHeldGun(colony::Entity Pawn) const;

	/** The picture of a melee blow landing at `At` (world cm), going along `Direction`: blood and a flinch on
	 *  flesh, sparks on armor or a blocking weapon, chips on a building (docs/design/melee-draw.md). The same
	 *  effects a bullet's arrival makes; nothing here changes the sim. */
	/** A heavy blow driven into the ground (defs `visual.groundSlam`, the zeushammer's overhead slam, sneed 2026-12-03): a
	 *  ring of dust and grit thrown out, electric arcs crawling over the spot, a cold flash and a thump that shakes the
	 *  camera near the player. */
	void SpawnGroundSlam(colony::Entity Attacker, const FVector& Ground, const FVector& Direction);
	int32 GetGroundSlams() const { return GroundSlams; }
	int32 GetSurfaceDusts() const { return SurfaceDusts; }
	void SpawnMeleeImpact(colony::ProjectileHitKind Kind, colony::Entity Attacker, colony::Entity Target, const FVector& At,
		const FVector& Direction, int32 Part, float Amount, float Stopped = 0.0f);
	/** What a creature's own weight adds to its blow: the short stop, the rock of the one struck, dust off the ground. */
	void SpawnBlowWeight(colony::Entity Attacker, colony::Entity Target, const FVector& Direction, float Amount);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FParticle
	{
		EFightParticle Kind = EFightParticle::Dust;
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float SizeCm = 5.0f;
		float Gravity = 980.0f;
		float Drag = 2.0f;
	};

	/** A spent case thrown out of a gun's ejection port (sneed, 2026-11-22: "just have the casing fire"): brass for rifles
	 *  and pistols, a red shell for shotguns. It tumbles, bounces on the ground, lies a while and goes. Cosmetic. */
	struct FCasing
	{
		int32 Kind = 0;  // 0 rifle, 1 pistol, 2 shotgun shell
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FVector Spin = FVector::ZeroVector;  // degrees a second about the case's own axes
		float Age = 0.0f;
		bool bRest = false;
	};

	void OnSimEvent(const colony::Event& Event);
	void OnShotFired(const colony::Event& Event);
	/** Throws a spent case out of the gun that fired, drawn in first person or held in third, within 25 m of the camera. */
	void EjectCasing(const colony::Event& Event);
	void UpdateCasings(float GameDelta);
	void OnProjectileHit(const colony::Event& Event);
	void SpawnImpact(const FFightTracer& Tracer);
	/** A flung body strikes a wall, the ground or someone, or is bitten and shaken (docs/design/thrown-bodies.md): dust, thud, shake. */
	void OnBodyImpact(const colony::Event& Event);
	void SpawnMetalDust(const FVector& At, const FVector& Back, float Strength);
	/** A gun's muzzle flash: the photographed fire tongue (UBlastFxSubsystem) sized for the gun, and a short flash of
	 *  light in the flash's colour (sneed 2026-12-09: "muzzle flash with realistic lighting"). */
	void SpawnFlash(const FVector& Muzzle, const FVector& Direction, float SizeCm, const FLinearColor& Color);
	/** One of the pooled flash lights, at this place, colour and peak brightness (candelas), fading over FightLightSeconds. */
	void FlashLight(const FVector& At, const FLinearColor& Color, float Intensity, float RadiusCm = 700.0f);
	/** Bullets, bolts, lasers and beams in flight light what they pass (the nearest few to the camera). */
	void UpdateTracerLights(const TArray<TPair<FVector, FLinearColor>>& Glows, const TArray<float>& Strengths);
	/** Where the drawn gun's muzzle is for a shot by Shooter: the first-person view gun's, else the front end of the gun
	 *  in its hands. False (Out unchanged) when no drawn gun is near the sim's muzzle point. */
	bool FindDrawnMuzzle(colony::Entity Shooter, FVector& InOutMuzzle) const;
	/** The player's thin yellow bar under the gun's name: how far the gun's shots have refilled, and pips for the shots left. */
	void DrawShotStore(const colony::ThingView& View, float Scale) const;
	void SpawnBurst(EFightParticle Kind, const FVector& At, const FVector& Direction, int32 Count, float Speed, float Spread, float SizeCm, float Life, float Gravity);
	void SpawnBodyDecal(ASimPawnActor& Actor, const FVector& At, const FVector& Direction, float Amount);
	void SpawnGroundDecal(const FVector& At, float RadiusCm);
	void TrimDecals();

	void EnsureEffects();
	UInstancedStaticMeshComponent* MakeInstanced(UStaticMesh* Mesh);
	void ResetEffects();
	void UpdateTracers(float DeltaTime, float GameDelta);
	void UpdateParticles(float GameDelta);
	void UpdateLights(float GameDelta);
	void SyncPawns();
	void UpdatePlayerInput();
	void DrawHitboxes();
	void DrawHud();
	/** While G is held: the arc the grenade would fly and a ring where it bursts, on the screen. */
	/** An arrow or pila left stuck where it landed (not in a body), a while. */
	struct FStuckArrow
	{
		int32 Model = 0;
		FTransform At;
		float Age = 0.0f;
	};
	/** An arrow lodged in a body (sneed 2026-12-03, docs/design/bows.md "Arrows in bodies"): its point 1 to 5 inches in,
	 *  riding the bone nearest the point; out after FightLodgedSeconds it falls, lies on the ground FightLodgedSeconds more
	 *  and goes. A lodged arrow whose shaft meets a tree, a wall or a rock snaps there: the stub stays, the rest falls. */
	struct FLodgedArrow
	{
		int32 Model = 0;
		colony::Entity Pawn = colony::kNoEntity;
		FName Bone;
		FTransform InBone;     // the arrow (scale 1) in the bone's frame
		FTransform World;      // where it is drawn (its scale: X squeezed for a snapped stub or piece)
		float Age = 0.0f;
		uint8 State = 0;       // 0 in the body, 1 falling, 2 on the ground
		FVector Velocity = FVector::ZeroVector;  // falling, cm/s
		float DepthCm = 0.0f;  // how far its point is in
		float TipCm = 0.0f;    // the model's point ahead of its origin
		float LengthCm = 0.0f; // the model's whole length
		float Keep = 1.0f;     // the share of the arrow's length still on it (a snapped stub, a piece)
		bool bPiece = false;   // the snapped-off rear (it keeps its fletching end)
		float CheckIn = 0.0f;  // till the next look for something in the shaft's way
		float InSeconds = 0.0f; // how long it stays in the body (0: FightLodgedSeconds)
		bool bFlying = false;  // loose and still flying point first (turns with its flight, may stick where it lands)
		uint8 Bounces = 0;     // how often it has bounced off the ground
	};
	/** An arrow or pila that missed the bodies: stuck where its point meets the ground or a wall steeply enough, else loose
	 *  under gravity (sneed 2026-12-08), flying on, skidding, bouncing, lying where it comes to rest. */
	void StickOrLooseArrow(const FFightTracer& Tracer);
	void AddStuckArrow(int32 Model, const FVector& Point, const FVector& Dir, float TipCm);
	void LodgeArrow(const FFightTracer& Tracer);
	/** A body hit that didn't lodge (the pila half the time): it glances off where it struck and falls to the ground. */
	void DropGlancedArrow(const FFightTracer& Tracer);
	void UpdateLodgedArrows(float GameDelta, TArray<TArray<FTransform>>& ByArrowModel);
	/** The index of the projectile model at Path (loaded once), -1 when there is none. */
	int32 FindArrowModel(const std::string& Path);
	/** A laser bolt's model (visual.laser) drawn as light of one colour: green for friends, red for the rest. */
	int32 FindLaserModel(const std::string& Path, bool bFriendly);

	void DrawThrowPath();
	/** The world point a throw goes to now: the crosshair's, pulled in to the arm's range. False with no aim. */
	bool GrenadeAimSim(USimSubsystem& Bridge, colony::Entity Pawn, float& OutX, float& OutY) const;
	bool EffectsOn() const;

	UPROPERTY()
	TObjectPtr<AActor> Holder;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> TracerInstances;
	TObjectPtr<UInstancedStaticMeshComponent> BeamInstances;
	TObjectPtr<UInstancedStaticMeshComponent> BeamCoreInstances;
	/** The sheath of a burning beam (defs `visual.beam.hot`: the searer, the gazer). */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> HotBeamInstances;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> ParticleInstances;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;
	/** Plates thrown off machines (SpawnMachinePlates), oldest first; the oldest go once there are too many. */
	TArray<TWeakObjectPtr<AActor>> MachinePlates;
	int32 MachineHits = 0;
	int32 MachinePlatesThrown = 0;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> KeepMeshes;
	UPROPERTY()
	TArray<TObjectPtr<UObject>> KeepLaserLooks;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SolidMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DecalBase;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WoundMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PoolMaterial;

	/** Bullet holes in trees: the torn pale wood and the dark hole and cracks (M_WoundDecal in wood colours). */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WoodTornMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WoodHoleMaterial;

	UPROPERTY()
	TArray<TWeakObjectPtr<UDecalComponent>> Decals;

	TArray<FFightTracer> Tracers;
	TArray<FParticle> Particles;
	TArray<FCasing> Casings;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> CasingInstances;  // by kind
	bool bCasingModels = false;
	/** Arrow and pila models by index (FFightTracer::Model), null where the model isn't imported; their paths alike. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> ArrowModels;
	TArray<FString> ArrowModelPaths;
	TArray<FStuckArrow> StuckArrows;
	TArray<FLodgedArrow> LodgedArrows;
	int32 ArrowsLodged = 0;
	int32 ArrowsGlanced = 0;
	int32 ArrowsSkidded = 0;
	int32 ArrowsFlownOn = 0;
	int32 PilasFromHand = 0;
	int32 ArrowsSnapped = 0;
	int32 ArrowsDrawn = 0;
	int32 CasingsEjected = 0;
	TArray<float> LightAges;
	/** Each flash light's peak brightness, faded from by UpdateLights. */
	TArray<float> LightPeaks;
	/** Moving lights that ride bullets and lasers in flight. */
	TArray<TObjectPtr<UPointLightComponent>> TracerLights;
	TMap<uint32, TPair<FVector, int64>> RecentImpulse;
	TMap<uint32, TPair<FVector, int64>> ExecutionFling;  // victim -> the swing's way (flat, unit) and the step it landed
	int32 ExecutionsSeen = 0;
	TArray<FFightHitRecord> HitLog;

	FRandomStream Random = FRandomStream(0xF1647);
	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> BridgeSource;
	int32 LastGeneration = -1;
	bool bDecalMaterialTried = false;
	/** Loads M_WoundDecal and makes its coloured copies once; false if it is missing. */
	bool EnsureDecalMaterials();
	/** Every second: a tree's marks go once the tree is gone (cut, fallen, burnt). */
	void UpdateTreeScars(float DeltaTime);
	struct FTreeScar
	{
		TArray<TWeakObjectPtr<UDecalComponent>> Marks;
		int32 Cracks = 0;
	};
	/** By the tree's cell (x + y * 65536). */
	TMap<int64, FTreeScar> TreeScars;
	float TreeScarClock = 0.0f;
	int32 TreeMarks = 0;
	int32 TreeCracks = 0;
	int32 TreeScarsCleaned = 0;
	TArray<TWeakObjectPtr<AActor>> WoodChips;
	bool bDecalMaterialMissing = false;
	int32 NextLight = 0;
	int64 LastFireStep = -1;
	/** The zeushammer's electric bursts drawn (for the smokes). */
	int32 ElectricBursts = 0;
	int32 GroundSlams = 0;
	/** Impacts on the world drawn as photographed surface dust (SpawnImpact, SpawnGroundSlam). */
	int32 SurfaceDusts = 0;
	void SpawnWeaponHitFx(colony::Entity Attacker, colony::Entity Target, const FVector& At, const FVector& Direction, float Boost = 1.0f);
	/** A charged gun (the charge lance, defs `charge`): how long the trigger has been held (real seconds, -1 none). */
	float ChargeHeld = -1.0f;
	/** A bow's draw let down without a shot (R, a dive, a sprint): no new draw until the button is let go. */
	bool bBowLetDown = false;
	bool bBowClickQueued = false;  // a bow clicked before its next arrow was ready: draws once it is
	bool bScriptedBowDraw = false;
	int32 BowLetDowns = 0;
	/** A shot asked for while the body faced away: held this long (seconds) while it turns, then fired (its charge). */
	float TurnToShootLeft = 0.0f;
	float TurnToShootCharge = 0.0f;
	bool bTurnShotPending = false;
	int32 ShotsAfterTurn = 0;
	int32 ArrowsFromBow = 0;
	/** The tech shotgun's charge look (defs `visual.chargeFx`, sneed 2026-12-01 "photorealistic railgun charges"): arcs
	 * crawling along the cells (added to the beams), a blue light on the gun and its glowing parts pushed brighter, then
	 * fading after the shot. */
	void UpdateChargeFx(float DeltaTime, TArray<FTransform>& Beams, TArray<FTransform>& BeamCores);
	/** Magnet gauntlets (sneed 2026-12-09): the held object floating in front of the palms with lightning to it from both
	 * gauntlets and a cyan light, and flung objects drawn tumbling where the sim's projectile is (no tracer). */
	void UpdateMagnetFx(float DeltaTime, TArray<FTransform>& Beams, TArray<FTransform>& BeamCores);
	UStaticMeshComponent* MagnetPiece(int32 Index, UStaticMesh* Mesh);
	TArray<TObjectPtr<UStaticMeshComponent>> MagnetPieces;
	TArray<TObjectPtr<UPointLightComponent>> MagnetLights;
	/** Held magnet objects drawn (for the smokes). */
	int32 MagnetHeldDrawn = 0;
	int32 MagnetFlungDrawn = 0;
	TWeakObjectPtr<UStaticMeshComponent> ChargeGun;
	TWeakObjectPtr<UPointLightComponent> ChargeLight;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> ChargeMids;
	TArray<float> ChargeMidBase;
	/** 0 to 1: how charged the gun looks (follows ChargeHeld, fades out after the shot). */
	float ChargeLook = 0.0f;
	/** Charges drawn (for the smokes). */
	int32 ChargeFxFrames = 0;
	colony::DefId GrenadeChoice;
	bool bAimingGrenade = false;
	bool bAimingForTest = false;
	/** The trigger of a grenade launcher is held: the shell's path shows; and for how long yet a shot let go waits for the gun. */
	bool bAimingLob = false;
	float LobShotLeft = 0.0f;
	int32 GrenadeArcFrames = 0;
	bool bHaveKeyState = false;
	bool bNoGunMessage = false;
	float HitMarkerSeconds = 0.0f;
	/** The damage of your own hits, floating up over where they landed for a second (direct mode). */
	struct FFightDamageNumber
	{
		FVector At = FVector::ZeroVector;
		float Amount = 0.0f;
		float Age = 0.0f;
		bool bArmour = false;
		/** What a guard, a shield or armour stopped (the damage the blow would have done). */
		float Stopped = 0.0f;
		/** A hit on you (red), not one of yours. */
		bool bOnMe = false;
		/** Damage to a wall, door, building or tree (sneed 2026-12-09): its own sandstone orange. */
		bool bStructure = false;
	};
	TArray<FFightDamageNumber> DamageNumbers;
	TArray<FString> DamageNumberLog;
	int32 DamageNumbersShown = 0;
	/** Stealth (docs/design/stealth.md): seconds since each enemy was alerted (by entity id), for the "!" that flashes
	    over its head; a "?" stays over a suspicious one from the snapshot. Direct mode only. */
	TMap<uint32, float> AlertFlash;
	int32 AlertMarksDrawn = 0;
	int32 AllyMarksDrawn = 0;
	int32 AlertEventsSeen = 0;
	void DrawAlertMarks(float Scale);
	void DrawAllyMarks(float Scale);
	int32 DamageNumbersOnMe = 0;
	int32 ZoneKicks = 0;
	int32 PatchOrders = 0;
	void AddDamageNumber(const FFightTracer& Tracer, bool bArmour, bool bOnMe, bool bStructure = false);
	/** Your own blast this step (Explosion event with you as `target`): where, how far, and what each pawn it hurt took
	 *  (summed over its injuries), put up as damage numbers on the next tick. */
	int64 MyBlastStep = -1;
	FVector2D MyBlastAt = FVector2D::ZeroVector;
	float MyBlastRadius = 0.0f;
	TMap<uint32, float> BlastHurt;
	int32 BlastNumbersShown = 0;
	void FlushBlastNumbers();
	void SpawnBodyThroughHit(const FFightTracer& Tracer);
	int32 BodyThroughHits = 0;
	/** Body hits whose point moved onto the drawn body (SpawnImpact). */
	int32 SnappedHits = 0;
	TMap<uint32, FVector> LastBodyHits;
	void DrawDamageNumbers(float Scale);
	float EquipMessageSeconds = 0.0f;

	int32 ShotsSeen = 0;
	int32 HitsSeen = 0;
	int32 PawnHitsSeen = 0;
	int32 Flashes = 0;
	int32 TracersSpawned = 0;
	/** Shots whose flash and tracer started at the drawn gun's muzzle. */
	int32 MuzzleShots = 0;
	int32 TracersArrived = 0;
	int32 TracersDropped = 0;
	int32 Impacts = 0;
	int32 ImpactsByKind[8] = {};
	int32 HitReactionsPlayed = 0;
	int32 HitClipsPlayed = 0;
	int32 BodyDecals = 0;
	int32 GroundDecals = 0;
	int32 RagdollsStarted = 0;
	int32 RagdollHitPushes = 0;
	int32 GoredBlows = 0;
	TMap<uint32, TWeakObjectPtr<class ASeveredPieceActor>> SeveredPieces;  // by the sim's piece id
	int32 SeveredPiecesThrown = 0;
	int32 TrunksBurst = 0;
	int32 GibsThrown = 0;
	int32 SeveredPiecesPushed = 0;
	int32 LooseKicks = 0;
	/** Swings and feet knock loose gore about (sneed, 2026-11-23: a loose head must obey physics when hit again). */
	void UpdateLooseKicks(const USimSubsystem& Bridge);
	/** Each pawn's melee phase last frame (a swing's blow is the moment its wind-up ends). */
	TMap<uint32, uint8> LastMeleePhase;
	/** When each loose piece was last kicked (real seconds), so a foot standing on it doesn't keep kicking it. */
	TMap<TWeakObjectPtr<AActor>, double> LastKicked;
	int32 FireOrders = 0;
	int32 HitMarkers = 0;
	int32 HitboxesDrawn = 0;
	int32 HudFramesDrawn = 0;
	float GunBoxTop = 0.0f;
	uint64 GunBoxFrame = 0;
};
