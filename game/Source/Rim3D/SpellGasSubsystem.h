#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/FireSolids.h"
#include "LiveGasFire.h"
#include "SpellCinders.h"

#include <vector>

#include "SpellGasSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTargetVolume;

/** What it drew (smoke test `spells`). */
struct FSpellGasStats
{
	int32 Bursts = 0;
	int32 BurstFrames = 0;   // frames x bursts on the screen
	int32 FlightFrames = 0;  // frames x balls in flight
	int32 Cinders = 0;       // thrown out so far
	int32 LiveBursts = 0;    // of the bursts, those worked out live
	int32 LiveFrames = 0;    // frames x live bursts on the screen
	int32 LiveSteps = 0;     // steps worked out for them
	int32 Flames = 0;        // breaths and rings of fire that were worked out live
	int32 FlameFrames = 0;   // frames x those on the screen
	int32 ColdBlasts = 0;    // blasts of icy wind
	int32 ColdFrames = 0;    // frames x such blasts on the screen
	int32 Maws = 0;          // starless maws that were worked out live
	int32 Rifts = 0;         // of void rifts, worked out live
	int32 RiftFrames = 0;    // frames x those on the screen
	int32 Glooms = 0;        // shadowbolts whose ink was worked out live
	int32 GloomFrames = 0;
	int32 Novas = 0;         // frost novas whose cold was
	int32 NovaFrames = 0;
	int32 MawFrames = 0;     // frames x such maws on the screen
	int32 LiveSolids = 0;    // most blocks (walls, trunks, furniture) one had about it
};

/**
 * Fire (docs/design/abilities.md, "Live fire" and "The gas"). A fireball's burst near the eye is worked out live by the graphics
 * card, round the walls, trees, furniture and people that stand there (Plugins/LiveGas). The rest was simulated beforehand: tools/spellfx/gas.cpp worked out how hot gas blows out, rolls up,
 * rises and turns to smoke, the art step spell-art made volume textures of it, and this plays them where they belong, marched
 * through in 3D, so it can be walked round. Three uses: a burst of fire, the ball in flight with its tail along the curve it flew,
 * and the flash of plasma and steam where lightning goes in.
 *
 * With it the cinders: a burst flings out a few hundred, a ball sheds them as it flies. They arc, bounce, lie glowing and go out
 * (SpellCinders.h), all in one mesh that is one draw, however many. And one light a fire, with shadows, so the land glows with it.
 */
UCLASS()
class RIM3D_API USpellGasSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its textures and materials are there; without them nothing here draws. */
	bool IsReady();
	/** One fireball of its own, as far as `RadiusM`, that goes off at `Heart` on storey `Level`; `Floor` is the ground under it (world cm). */
	void Burst(const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level);
	/** The fire of an explosion or an incendiary: the same without the light and cinders, which a blast has of its own (BlastFluid.cpp). */
	bool BurstBare(const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level);
	/** Where lightning goes in: a clap of plasma that is steam and dust a moment later. */
	void Clap(const FVector& Foot, float RadiusM);
	/** A ball in flight, each frame it flies: how wide, how fast (cm a second) and for how long it has flown. Let go of, its tail thins out. */
	void Fly(uint32 Key, const FVector& At, const FVector& Going, float BallCm, float Power, float FlownSeconds, bool bOwnTime = false);
	/**
	 * A blast of icy wind (docs/design/abilities.md, "Cone of cold") out of `Mouth` along `Way`, worked out live like a burst of fire,
	 * round walls, things and people. `Floor`: the ground under who makes it. Returns its number; 0: too far off, or the graphics
	 * card has enough to do (Spells.LiveFires), and there is no wind to see.
	 */
	uint32 Blow(const FVector& Floor, const FVector& Mouth, const FVector& Way, float ReachM, float HalfWideM, float SpeedMps, int32 Level);
	/**
	 * Fire that is breathed out of `Flame.Mouth`, or runs out in a ring from there (docs/design/abilities.md "Dragon's breath", "Blast
	 * wave"), `ReachM` far, with its light and its cinders. Flame.Mouth is set here from `Mouth`. MoveBlow moves the mouth and breaks it off.
	 */
	uint32 Flame(const FVector& Floor, const FVector& Mouth, FLiveGasFlame Flame, float ReachM, int32 Level);
	/** Its hands move; `bBlows` false: broken off. What is out goes on by itself. */
	void MoveBlow(uint32 Number, const FVector& Mouth, bool bBlows);
	/**
	 * A starless maw (docs/design/abilities.md) over `Floor`, `ReachM` each way: black that is worked out live, stops at walls, creeps
	 * through doors and is stirred by whoever walks in it. Returns its number, for ShutMaw; 0 as for Blow.
	 */
	uint32 OpenMaw(const FVector& Floor, float ReachM, int32 Level);
	/** Where a shadowbolt breaks (docs/design/abilities.md): ink flung `ReachM` out of `Heart`, most of it on the way it went; 0 as for Blow. */
	uint32 Gloom(const FVector& Floor, const FVector& Heart, const FVector& Way, float ReachM, int32 Level);
	/** A frost nova: cold that runs `ReachM` out over the ground from `Floor`; 0 as for Blow. */
	uint32 Nova(const FVector& Floor, float ReachM, float SpeedMps, int32 Level);
	/** Each frame it stands: `bOwn`, the player's side sees through it, darkly. False: it is not there (any more). */
	bool KeepMaw(uint32 Number, bool bOwn);
	void ShutMaw(uint32 Number);
	/**
	 * The miasma of a void rift (docs/design/void-rift.md): `HoleM` metres from its middle to its edge once it is open, lying out to `ReachM`
	 * over the ground there and round whatever stands on it. `Seed`, a small number, is the shape of its edge. 0 when it can't be worked out here.
	 */
	uint32 OpenRift(const FVector& Floor, float ReachM, float HoleM, int32 Level, uint32 Seed, const FLinearColor& Light);
	/** Each frame it is open: how far, 0 to 1. False: it is not there (any more). */
	bool KeepRift(uint32 Number, float Open);
	void ShutRift(uint32 Number);
	/** What sun and sky are worth on the screen now, and where the sun stands, for a material that lights itself. */
	void SetDaylight(UMaterialInstanceDynamic& Material, const FQuat& Box) const;
	const FSpellGasStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FCloud
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<UPointLightComponent> Light;
		FVector At = FVector::ZeroVector;   // the burst's foot; the ball's middle
		FVector Going = FVector::ForwardVector;
		float Size = 1.0f;                  // world metres for one of the simulation's
		float Turn = 0.0f;                  // of a burst, degrees: no two from the same side
		float Age = 0.0f;
		float Clock = 0.0f;
		float Power = 1.0f;
		float Flown = 0.0f;
		float Gone = 0.0f;                  // seconds since a ball in flight was let go of
		bool bOwnTime = false;              // thrown by the one who goes on while time is stopped
		uint64 Seen = 0;
		uint32 Number = 0;                  // of a blast of icy wind
		bool bElectric = false;
		bool bBlown = false;                // of a ball in flight: its burst has caught its tail
		TSharedPtr<FLiveGasFire> Live;      // worked out live; none: played from the volume textures
		FLinearColor Glow = FLinearColor(0.40f, 0.21f, 0.95f);  // of a miasma: what shines up out of it
		float See = 1.0f;                   // a starless maw: 1, seen through darkly; 0, black
		int32 Slot = INDEX_NONE;            // of LiveLook and LiveMore
		int32 Level = 0;
		float Reach = 1.0f;                 // metres
		float Ceiling = 100.0f;             // metres over its foot
		uint64 SolidsKey = 0;
		float NextLook = 0.0f;              // its age when the solids are looked over again
		int32 SolidsUpTo = 0;               // boxes that have theirs
		std::vector<colony::FireBlock> Solids;  // metres, the sim's
		TMap<uint32, FVector> Beasts;       // of a miasma: where the middle of each creature in it was, a frame ago
	};

	bool EnsureScene();
	bool MakeCloud(FCloud& Cloud, UMaterialInterface* Material);
	void AddLight(FCloud& Cloud, float RadiusM);
	void FlingCinders(const FVector& Foot, float RadiusM, float PerMetre);
	void Drop(FCloud& Cloud);
	void BurstAs(const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level, bool bBare);
	/** A live fire there: false where the graphics card can't, the material is missing, it is far off or enough of them burn already. */
	/** Room for one more live one: two volumes to see it by. */
	bool TakeSlot(FCloud& Cloud, const FVector& Where, UMaterialInterface* Material, bool bLow = false);
	/** Adds it, in place of the oldest when there are enough; never of a rift, which stands for a minute and more. */
	void AddBurst(FCloud&& Cloud);
	/** The ground at (X, Y), metres of the sim, on that level: a storey is flat. */
	float GroundOf(const USimSubsystem& Source, const FCloud& Cloud, float X, float Y) const;
	bool StartLive(FCloud& Cloud, const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level);
	void GatherSolids(FCloud& Cloud, const USimSubsystem& Source) const;
	void FillBox(FCloud& Cloud, const USimSubsystem& Source, int32 Stage) const;
	/** Animals and monsters in a miasma or on their way out of it, for the vapour to go round and be dragged along by. */
	void GatherClimbers(FCloud& Cloud, float Delta, TArray<TPair<float, FLiveGasBody>>& Near) const;
	/** One frame of it; false when it is over. */
	bool TickLive(FCloud& Cloud, const USimSubsystem& Source, float Delta, float Day);
	FVector ToSun() const;
	static void SetFrame(UMaterialInstanceDynamic& Material, float Frame, int32 Frames, const FIntVector& Tiles, bool bRound);

	void DrawCinders(const USimSubsystem& Source, float Delta);

	TArray<FCloud> Bursts;
	TMap<uint32, FCloud> Flights;
	FSpellGasStats Stats;
	std::vector<spellcinders::Veil> Veils;       // the fires that hide some of them, this frame
	std::vector<spellcinders::Cinder> Cinders;  // metres, seen from the world's origin
	spellcinders::Dice Luck{2463534242u};
	float ShedOwed = 0.0f;
	bool bCindersUp = false;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BurstMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FlightMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LiveMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ColdMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> InkMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GloomMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> NovaMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> MiasmaMaterial;
	uint32 LastBlow = 0;
	/** What the live fires are seen by, two volumes each; kept for the next one. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTargetVolume>> LiveLook;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTargetVolume>> LiveMore;
	TArray<bool> LiveTaken;
	/** Which of them are a miasma's, which has a box of its own shape. */
	TArray<bool> LiveLow;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CinderMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> CinderMesh;
	FRandomStream Random{9127};
};
