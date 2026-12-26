#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"
#include "ColonySim/GunFlash.h"

#include "BlastFxSubsystem.generated.h"

class AActor;
class ASimPawnActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UStaticMesh;
class USimSubsystem;

/** What a bullet, blow or slam struck, for the look of the dust it throws up (AddSurfaceImpact). */
enum class EImpactDust : uint8
{
	Soil,
	Sand,
	Mud,
	Stone,
	Wood,
	Metal,
	Water,
	Snow,
	Slime,  // what the hive grew: wet drops, hardly any dust
};

/**
 * What a blast looks like (docs/design/blast-draw.md): the sim's `Explosion` event drawn as a fireball, a white flash,
 * smoke that hangs for 10 to 20 seconds and drifts with the wind, dirt thrown up, a ring of dust racing out along the ground
 * (the shock wave), heat shimmer, glowing fragments, a scorch mark that fades over 5 minutes and a flash of light that
 * lights the scene. A fire blast (a molotov) is liquid fire: the fuel splashes out in burning drops that trail flame and land
 * as small pools, the splash itself burns as a spreading carpet of flames for ten seconds or so under a column of black
 * smoke, lighting the ground with a flicker, and leaves a dark stain. Every fire in the game (burning ground, burning
 * bodies, campfires, torches) draws its flames here too (AddFlames). All of it is cosmetic: the sim has already decided who
 * is hurt and what burns.
 *
 * Sprites are camera-facing squares in instanced meshes (one per kind), with per-instance data for the flipbook frame,
 * opacity, tint and glow (BlastFxData.h), sorted far to near each frame so the see-through smoke layers right. The art
 * comes from `-run=BlastArt`; without it `IsReady` is false and UShooterFeelSubsystem draws its old simple blast.
 *
 * Console: `Blast.Enable`, `Blast.FireBrightness`, `Blast.SmokeSeconds`, `Blast.ScorchSeconds`, `Blast.MaxSprites`,
 * `Blast.FuelSeconds`, `Blast.PoolLight`, `Fire.Flipbook` (0: fires keep their simple flames).
 */
UCLASS()
class RIM3D_API UBlastFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** True once the art has loaded: blasts are drawn here, not by UShooterFeelSubsystem's simple look. */
	bool IsReady();

	/** Takes away every sprite, scorch and light (the smoke test, so an earlier blast's smoke doesn't hide the next). */
	void ClearForTest();

	/**
	 * A body burst open here (GoreBurstTrunk): scorch marks over it, now or made in the next few seconds, are drawn faint so
	 * the blood pool and splatter show through (a scorch is a translucent plane over the ground's decals and hid them all).
	 */
	void NoteGoreBurst(const FVector& At, float RadiusCm);

	/**
	 * A small burst of flame and smoke (cosmetic, no blast event): a machine's part blowing off (sneed 2026-12-03: "sparks
	 * and small detailed explosions"). `SizeM` about 0.3 to 1.5. False without the blast art.
	 */
	bool SpawnSmallBurst(const FVector& At, float SizeM);
	/**
	 * One shot of a flamethrower (a def's `visual.flameStream`, the scorcher): a stream of burning gel arcing from the
	 * nozzle to `Target`, blobs of flame laid over the shot's `Seconds` so a burst reads as one sustained jet, splashing
	 * into burning pools where it lands (sneed 2026-12-03: "scorchers ... spew out a stream of sustained napalm").
	 */
	bool SpawnFlameStream(const FVector& Muzzle, const FVector& Target, float Seconds);
	// The incinerator's stream (sneed 2026-12-06: "photorealistic napalm like a liquid"): a rope of sticky orange gel
	// arcing out from the nozzle, burning as it flies, splashing and pooling where it lands.
	bool SpawnNapalmStream(const FVector& Muzzle, const FVector& Target, float Seconds);
	// A burrower digging in or bursting up (docs/design/monsters.md "Burrowers"): earth and stones flung up round the hole.
	void SpawnBurrowBurst(const FVector& Ground, float Strength);
	/**
	 * Something heavy striking the ground from the sky (docs/design/mech-clusters.md "The landing"): earth thrown out in uneven
	 * tongues, a skirt of dust that rolls out low and thins at its edge, and a slower cloud that stands over the place and
	 * drifts off on the wind. `SizeM` from its middle to its edge, `Way` the way it came down, `Heat` (0 to 1) lights the first
	 * moments from below.
	 */
	void SpawnLanding(const FVector& Ground, float SizeM, const FVector& Way, EImpactDust Dust, float Heat);
	/** One war machine's own move striking (docs/design/mech-moves.md): dust, sparks, arcs, fire or steam by its kind. */
	void MechMoveFx(const colony::Event& Event);
	// The ridge of churned earth over a burrower tunnelling along under the ground (`Way` its heading on the ground).
	void AddBurrowTrail(const FVector& Ground, const FVector& Way, float DeltaTime);
	// A cruise missile's lift-off at its launcher: the booster's flame and a wall of smoke rolling out of the flame trench.
	void SpawnMissileLaunch(const FVector& Pad, const FVector& TrenchOut);
	/** Any gun's flash (docs/design/gun-flash.md; call UGunFlashSubsystem::Fire, which adds its light): burning gas for powder,
	 *  a burst of its own colour for energy. `bHeld` keeps it up until ReleaseGunFlashes, for a still picture. */
	bool SpawnGunFlash(const FVector& Muzzle, const FVector& Direction, const colony::draw::GunFlashLook& Look, bool bHeld = false);
	void ReleaseGunFlashes();

	/** The Codex effects (batch 19, FxArtData.h), in the order of FxArtData::Names. */
	enum class EFx : uint8
	{
		SparkShower,
		ElectricArc,
		PlasmaImpact,
		MagneticField,
		PsychicDistortion,
	};
	/** True when that effect's art (art step codex-fx) is there. */
	bool HasFx(EFx Kind);
	/**
	 * One Codex effect played once at `At`: its 64-frame flipbook over `Seconds`, a camera-facing square `SizeCm` across
	 * (with `Stretch` above 1 a long sprite kept along `Axis`, an arc or a beam), tinted and `Bright`. False without its art.
	 */
	bool SpawnFx(EFx Kind, const FVector& At, float SizeCm, float Seconds, const FLinearColor& Tint = FLinearColor::White, float Bright = 1.0f,
		const FVector& Axis = FVector::ZeroVector, float Stretch = 1.0f);
	/** A bullet turned aside by a magnetic field (a seraph's): a flash of the field where it was met, arcs crackling. */
	void AddFieldRipple(const FVector& At, const FVector& Dir);
	/** A magnetic field standing round `Centre` this frame (`RadiusCm`): the shimmering bubble, called each frame it is up. */
	void AddFieldBubble(const FVector& Centre, float RadiusCm, float DeltaTime, float& Debt);
	/** A ring of heat shimmer running out through the air, nothing painted: the shove of a mind (docs/design/abilities.md). */
	void AddHazeRing(const FVector& At, float FromCm, float ToCm, float Seconds, float Strong);
	/** Grit and dust leaving the ground round `Ground` this frame, slowly up and inward, as if it weighed nothing (abilities.md). */
	void AddLiftDust(const FVector& Ground, float RadiusCm, float Strength, float DeltaTime, float& Debt);
	/** What a blow throws up from the ground there: soil, sand, mud, stone, snow, water... */
	static EImpactDust DustOf(const USimSubsystem& Source, float X, float Y, int32 Level);
	int32 GetFxPlayed() const { return FxPlayed; }

	/** A scorch mark alone at a map point, with no blast over it (the smoke test pictures it clear of smoke). */
	void AddScorchForTest(float MapX, float MapY, float RadiusM);

	/**
	 * What a projectile in flight leaves behind this frame (UShooterFeelSubsystem calls it): `Kind` is the Projectiles def's
	 * visual.trail ("rocket": exhaust smoke and a flame at the nozzle; "puff": a launcher shell's thin smoke; "flame": a
	 * molotov's burning rag). `Back` points the way it came from.
	 */
	void AddTrail(const FVector& At, const FVector& Back, const FString& Kind, float DeltaTime);

	/** A rocket's trail along From -> To as if it had just flown it in `Seconds` (the smoke test pictures the trail). */
	void AddTrailForTest(const FVector& From, const FVector& To, float Seconds);

	/**
	 * A puff of smoke off a body hot from atmospheric entry (UEntryFxSubsystem, docs/design/entry-fx.md): the photographed
	 * smoke, `StartCm` across swelling to `EndCm` over `Life` seconds as it thins, drifting at `Velocity` (cm/s) and on the
	 * wind, its first moments lit orange from below by the hull's `Glow` (0 to 1).
	 */
	void AddEntrySmoke(const FVector& At, const FVector& Velocity, float StartCm, float EndCm, float Life, float Opacity, const FLinearColor& Tint, float Glow);

	/** A puff of dust behind a piece of debris in flight (UShooterFeelSubsystem calls it). */
	void AddDebrisTrail(const FVector& At, float SizeCm);

	/** A bullet striking soil (sneed 2026-11-23: "realistic dirt and particle effects, not poofs"): a fast jet of soil
	 *  thrown up and falling back, with a low brown haze left hanging. `Strength` 1 for a rifle round. */
	void AddDirtImpact(const FVector& At, const FVector& Up, float Strength);
	/** A faint scorch where a charged weapon struck the ground (the zeushammer's slam, sneed 2026-12-10). */
	void AddSlamScorch(const FVector& Ground, const FVector& GroundNormal, float RadiusM, float Strength) { SpawnScorch(Ground, GroundNormal, RadiusM, Strength); }
	int32 GetDirtImpacts() const { return DirtImpacts; }

	/**
	 * Any bullet, arrow or blow striking the world (sneed 2026-12-04: "white uncoloured polygons ... fix this for all
	 * weapons everywhere to be photo realistic dust"): the photographed smoke flipbook in the colour of what was hit, as
	 * a jet of dust thrown back toward the shooter, a spray of small dense grit clumps that arc and fall, and a thin haze
	 * left drifting on the wind. Soil is brown, sand pale, stone grey powder, wood light splinter dust, metal a faint grey
	 * puff (the caller adds sparks), water white spray. `Tint` overrides the colour (a wall's stuff colour). `Strength` 1
	 * for a rifle round. False without the blast art (nothing is drawn: never the old boxes).
	 */
	bool AddSurfaceImpact(const FVector& At, const FVector& Normal, const FVector& Back, float Strength, EImpactDust Dust, const FLinearColor* Tint = nullptr);
	/** What a foot throws up as it comes down (docs/design/footfall.md): a few small sprites low over the ground, kicked back the
	 *  way it came. `Strength` 1 for a grown body running. */
	void AddFootSpray(const FVector& Ground, const FVector& Going, float Strength, EImpactDust Dust);
	/** A heavy blow driven into the ground (the zeushammer's slam): a ring of dust racing out low along the ground, a
	 *  column thrown up the middle, grit flung wide and haze left hanging. */
	bool AddSlamImpact(const FVector& Ground, const FVector& Direction, float Strength, EImpactDust Dust);
	int32 GetSurfaceImpacts() const { return SurfaceImpacts; }

	/**
	 * Flames for a fire this frame (UFireSubsystem calls it for every burning cell, burning pawn, campfire and torch, so all
	 * fire in the game looks the same): tall tongues of the photographed fire flipbook licking up from a disc `SpreadCm`
	 * across (and up to `HeightSpreadCm` above it, a burning body), and soot rising off it. `Size` the sim's fire size (0 to
	 * 1.75), `Scale` how big a flame is beside a cell fire's. False without the art (the caller draws its own simple flames).
	 */
	bool AddFlames(const FVector& At, float SpreadCm, float HeightSpreadCm, float Size, float Scale, bool bSmoke, float DeltaTime);
	/** Flame tongues and fire smoke alive now from AddFlames and burning fuel (the fire smoke test counts them). */
	int32 GetFlameTongues() const { return FlameTongues; }
	/** Live gas-simulation fireballs started (BlastFluid.cpp), and running now. */
	int32 GetFluidBlasts() const { return FluidBlasts; }
	int32 GetFlameStreamShots() const { return FlameStreamShots; }
	int32 GetFluidSimsRunning() const { return FluidSims.Num(); }
	int32 GetFireSmoke() const { return FireSmoke; }
	/** Pools of burning fuel (a molotov's splash and the drops it threw), and burning drops in the air. */
	int32 GetFuelPools() const { return Pools.Num(); }
	int32 GetFuelDrops() const { return Drops.Num(); }

	/**
	 * What kind of burst an Explosion event is (docs/design/gas.md): 0 an ordinary blast, 1 a smoke shell's, 2 a tox shell's
	 * (its projectile def's `explosion.gas`). A gas burst is a pop and a cloud, never a fireball, and throws nothing.
	 */
	static int32 GasBurstKind(const USimSubsystem& Source, const colony::Event& Event);
	/** Gas cells (smoke, tox) drawn this frame, gas puffs made so far, gas bursts drawn. */
	int32 GetGasCellsDrawn() const { return GasCellsDrawn; }
	int32 GetGasPuffs() const { return GasPuffs; }
	int32 GetGasBursts() const { return GasBursts; }
	/** Loose physics bodies (wrecks' loose parts, dropped arrows, held props, any simulating body) the blast wave pushed. */
	int32 GetBodiesPushed() const { return BodiesPushed; }
	/** Clods of the lasting crater rims standing now, and dust-wall puffs made so far. */
	int32 GetCraterClods() const;
	int32 GetSurgePuffs() const { return SurgePuffs; }

	// For the smoke test and the screen.
	int32 GetBlastsDrawn() const { return BlastsDrawn; }
	int32 GetRagdollsThrown() const { return RagdollsThrown; }
	/** A body that goes limp just after a blast near it (the blast killed or knocked it out) is thrown by it too:
	 *  throws it if a blast in the last `Seconds` reached where it lies. True if it did. */
	bool ThrowNewRagdoll(ASimPawnActor& Actor, double Seconds = 0.6);
	int32 GetPiecesThrown() const { return PiecesThrown; }
	int32 GetSpritesAlive() const { return Sprites.Num(); }
	int32 GetSmokeAlive() const;
	int32 GetScorchMarks() const { return Scorches.Num(); }
	float GetFlashCandelas() const { return FlashCandelas; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EKind : uint8
	{
		Fire,
		Smoke,
		Spark,
		Haze,
		Flame,  // a simulated flame (T_BlastFlame, FireSim.h) standing on its base, playing the fire's own motion
		Plume,  // a rocket motor's exhaust flame (M_BlastPlume): a white-hot core and a flickering tongue along `Axis`
		FxSpark,  // the Codex effects (M_FX_*, FxArtData.h), in the order of EFx
		FxArc,
		FxPlasma,
		FxField,
		FxPsychic,
		Count,
	};

	struct FSprite
	{
		EKind Kind = EKind::Smoke;
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;       // negative: not born yet (staggered starts)
		float Life = 1.0f;
		float StartCm = 100.0f;  // size at birth and at the end
		float EndCm = 100.0f;
		float Gravity = 0.0f;    // cm/s^2, negative rises
		float Drag = 1.0f;       // per second
		float Wind = 0.0f;       // how much the wind carries it (0..1)
		float Roll = 0.0f;       // degrees, and its spin
		float Spin = 0.0f;
		float Opacity = 1.0f;
		float FadeIn = 0.1f;     // seconds
		float FireGain = 0.0f;
		float Glow = 0.0f;       // orange light from below, fading with age
		float Flip = 0.0f;
		float FrameFrom = 0.0f;  // flipbook frames over its life
		float FrameTo = 63.0f;
		/** Height over width: above 1 a tall tongue of flame, its long side along `Axis` (world up if zero) as seen. */
		float Stretch = 1.0f;
		FVector Axis = FVector::ZeroVector;
		/** 1: a flame tongue of a fire, 2: a fire's smoke (counted for the smoke test). */
		uint8 Source = 0;
		/** Frames it is drawn in before it may end, however slow they come (gun flashes). */
		int32 Hold = 0;
		FLinearColor Tint = FLinearColor(0.1f, 0.1f, 0.1f);
	};

	/** Burning fuel lying on the ground: a carpet of low flames over a disc that spreads out, then dies down. */
	struct FFuelPool
	{
		FVector Centre = FVector::ZeroVector;
		float RadiusCm = 50.0f;
		float Age = 0.0f;
		float Life = 10.0f;
		float Strength = 1.0f;
		float Seed = 0.0f;
		/** Flames and smoke owed from earlier frames (fractions carried over). */
		float FlameDebt = 0.0f;
		float SmokeDebt = 0.0f;
		/** Smouldering debris (a blast's burning bits): smaller, smokier flames. */
		bool bSmoulder = false;
	};

	/** A burning blob in flight (fuel flung from a molotov, a burning bit of a blast) trailing flame; a small pool where it lands. */
	struct FFuelDrop
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;
		float PoolCm = 25.0f;
		float PoolLife = 4.0f;
		float Debt = 0.0f;
		bool bDebris = false;
	};

	struct FScorch
	{
		FTransform Where;  // a 1 m plane, laid on the ground and scaled to the mark's size
		float Age = 0.0f;
		float Strength = 1.0f;
	};

	void OnSimEvent(const colony::Event& Event);
	/** A dome stopping a shot or collapsing, an EMP burst, a hack locking on (MechWarfare.h events). */
	void MechWarfareFx(const colony::Event& Event);
	/** A smoke or tox shell bursting: a sharp pop, gas jetting out and billowing up, canister bits (no fireball). */
	void SpawnGasBurst(const FVector& Ground, float RadiusM, bool bTox);
	/** The sim's gas cells (Snapshot::gas) drawn as low drifting clouds: grey-white smoke, sickly yellow-green tox gas. */
	void UpdateGas(float DeltaTime);
	TMap<int32, float> GasDebt;
	int32 GasCellsDrawn = 0;
	int32 GasPuffs = 0;
	int32 GasBursts = 0;
	/** The blast wave pushing every loose simulating physics body near it (pawns and severed pieces are thrown apart). */
	void PushPhysicsBodies(const FVector& Centre, double Reach, float Speed);
	int32 BodiesPushed = 0;
	/** The ground's dust and soil colours under the blast being drawn (by terrain or floor), for its dirt, ring and dust wall. */
	void TintForGround(float MapX, float MapY);
	FLinearColor GroundDust = FLinearColor(0.26f, 0.23f, 0.19f);
	FLinearColor GroundSoil = FLinearColor(0.17f, 0.13f, 0.09f);
	int32 SurgePuffs = 0;
	/** A lasting crater: a ring of churned clods thrown up round the pit (stays `Blast.CraterSeconds`). */
	void SpawnCrater(const FVector& Ground, const FVector& Normal, float RadiusM);
	void UpdateCraters(float DeltaTime);
	struct FCraterClod
	{
		int32 Mesh = 0;
		float Age = 0.0f;
		FTransform Where;
	};
	TArray<FCraterClod> CraterClods;
	bool bCratersDirty = false;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> CraterInstances;
	void SpawnBlast(const FVector& Centre, const FVector& Ground, float RadiusM, bool bFire);
	// On top of an ordinary blast, one of 10 m or more (the cruise missile): a rising mushroom of fire and smoke, a ground
	// shock ring tens of metres wide, burning debris and a smoke column that hangs for a minute.
	void SpawnMegaBlast(const FVector& Centre, const FVector& Ground, float RadiusM);
	/** A live NiagaraFluids gas-simulation fireball here, when one may run (BlastFluid.cpp); false: use the flipbooks. */
	bool SpawnFluidBlast(const FVector& Centre, float RadiusM, bool bFireBurst = false);
	void UpdateFluid(float DeltaTime);
	struct FFluidSim
	{
		TWeakObjectPtr<UNiagaraComponent> Component;
		float Age = 0.0f;
		/** How long it runs (0: Blast.FluidSeconds). */
		float Seconds = 0.0f;
	};
	TArray<FFluidSim> FluidSims;
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> FluidSystem;
	bool bFluidTried = false;
	/** The incendiary's burst (a molotov, the incendiary launcher): NS_LiveFire_Burst, low and wide with black smoke. */
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> BurstSystem;
	bool bBurstTried = false;
	void SpawnScorch(const FVector& Ground, const FVector& GroundNormal, float RadiusM, float Strength = 1.0f);
	void AddPool(const FVector& Centre, float RadiusCm, float Life, float Strength, bool bSmoulder);
	void AddDrop(const FVector& At, const FVector& Velocity, float PoolCm, float PoolLife, bool bDebris);
	void UpdateFuel(float DeltaTime);
	/** One tongue of flame standing on `Base`, `WidthCm` wide, licking up and burning out in about half a second. */
	FSprite& AddTongue(const FVector& Base, float WidthCm, float FireGain);
	/** A puff of a fire's soot rising from `At`. */
	FSprite& AddFireSmoke(const FVector& At, float SizeCm, float Opacity);
	/** The ground's height under a world point (cm), from the sim's map. */
	double GroundZAt(const FVector& At) const;
	bool EnsureScene();
	void Teardown();
	/** True when M_BlastFlame (the simulated flame) is there: flames use it; else tongues of the fireball flipbook. */
	bool bFlameArt = false;
	/** M_BlastPlume is there (blast-art run since 2026-12-10): rocket motors draw it, else the old flipbook tongues. */
	bool bPlumeArt = false;
	int32 FxPlayed = 0;
	FSprite& Add(EKind Kind);
	void UpdateSprites(float DeltaTime, float Wind);
	void UpdateLight(float DeltaTime);
	void UpdateScorches(float DeltaTime);

	UPROPERTY()
	TObjectPtr<AActor> Holder;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Instances;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> ScorchInstances;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> FlashLight;

	/** The glow of the biggest burning pool, flickering. */
	UPROPERTY()
	TObjectPtr<UPointLightComponent> PoolLight;

	/** A rocket motor's light, carried along with the nearest rocket in flight. */
	UPROPERTY()
	TObjectPtr<UPointLightComponent> MotorLight;

	TArray<FSprite> Sprites;
	TArray<FScorch> Scorches;
	/** Recent body bursts (NoteGoreBurst): where, how wide, and the scorch clock when. */
	struct FGoreBurstMark
	{
		FVector At = FVector::ZeroVector;
		float RadiusCm = 0.0f;
		float Seconds = 0.0f;
	};
	TArray<FGoreBurstMark> GoreBursts;
	float BurstClock = 0.0f;
	void DimScorch(FScorch& Mark) const;
	TArray<FFuelPool> Pools;
	TArray<FFuelDrop> Drops;
	int32 FluidBlasts = 0;
	int32 FlameStreamShots = 0;
	int32 FlameTongues = 0;
	int32 FireSmoke = 0;
	float FuelClock = 0.0f;
	/** Seconds since a rocket last fed the motor light (it goes out a moment after). */
	float MotorAge = 99.0f;
	double MotorNearest = 0.0;
	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FRandomStream Random = FRandomStream(0xB1A57);
	int32 LastGeneration = -1;
	bool bTriedLoad = false;
	int32 DirtImpacts = 0;
	int32 SurfaceImpacts = 0;
	bool bReady = false;
	int32 BlastsDrawn = 0;
	int32 RagdollsThrown = 0;
	struct FRecentBlast
	{
		FVector Centre = FVector::ZeroVector;
		double Reach = 0.0;
		float Speed = 0.0f;
		double At = 0.0;
	};
	TArray<FRecentBlast> RecentBlasts;
	int32 PiecesThrown = 0;
	// The light: a white-hot peak, then an orange glow dying away.
	FVector FlashAt = FVector::ZeroVector;
	float FlashAge = 99.0f;
	float FlashScale = 1.0f;
	bool bFlashFire = false;
	bool bLoggedScorchDraw = false;
	float FlashCandelas = 0.0f;
};
