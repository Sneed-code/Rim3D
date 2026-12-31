#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/JobType.h"

#include "WorldSoundsSubsystem.generated.h"

class USimSubsystem;
class USoundSubsystem;

namespace colony
{
	struct Snapshot;
	struct ThingView;
}

/**
 * What the snapshot shows but no event tells (docs/design/sound.md "The whole world sounds"): engines and tyres, trains, wagons,
 * landing craft, turrets swinging round, bodies climbing, landing and in the water, games being played, and the small sounds of menus
 * and orders (UiSounds). It only looks and calls USoundSubsystem; which cue a thing has is in its def (`visual.sound`).
 *
 * Console: Sound.World 0 turns it off.
 */
UCLASS()
class RIM3D_API UWorldSoundsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A machine that is driven or flown, as it was when last looked at. */
	struct FCraftSound
	{
		FVector At = FVector::ZeroVector;   // metres
		float Speed = 0.0f;                 // metres a second, over the ground
		float Climb = 0.0f;
		float Health = 1.0f;
		float Gear = 1.0f;
		float Nearest = 1.0e9f;             // to the ears on this pass, metres
		float Revs = 0.0f;                  // 0 idling to 1 flat out, eased
		float Slide = 0.0f;
		double LookedAt = 0.0;
		double Quiet = 0.0;                 // no knock or bump before this
		double GroanAt = 0.0;
		uint8 Phase = 0;
		bool bRidden = false;
		bool bRunning = false;
		bool bSeen = false;
	};

	struct FTrainSound
	{
		float Speed = 0.0f;
		float Brake = 0.0f;
		double HornAt = 0.0;
		double PassAt = 0.0;
		bool bStanding = false;
		bool bSeen = false;
	};

	struct FWagonSound
	{
		float Rolled = 0.0f;
		float Speed = 0.0f;
		double LookedAt = 0.0;
		double JingleAt = 0.0;
		bool bSeen = false;
	};

	struct FLandingSound
	{
		uint8 Phase = 0;
		double DownAt = 0.0;
		bool bSeen = false;
	};

	/** Somebody near by, as they were. */
	struct FBodySound
	{
		int64 Move = 0;         // TraverseView::started
		uint8 Kind = 0;         // TraverseKind
		uint32 Weapon = ~0u;
		bool bSwims = false;
		bool bSeen = false;
		double NextAt = 0.0;    // the next grip, rung, stroke or wading step
		double PlayAt = 0.0;    // the next move of the game being played
		double RestlessAt = 0.0;
	};

	struct FTurretSound
	{
		uint8 Phase = 0;
		double Until = 0.0;
		bool bSeen = false;
	};

	struct FLater
	{
		FString Cue;
		FVector At = FVector::ZeroVector;
		double When = 0.0;
		bool bEverywhere = false;
	};

	void OnSimEvent(const colony::Event& Event);
	void OnCommand(const colony::Command& Command);

	void Crafts(const USimSubsystem& Bridge, const colony::Snapshot& Snap);
	void Trains(const USimSubsystem& Bridge, float Delta);
	void Wagons(const USimSubsystem& Bridge, const colony::Snapshot& Snap);
	void Landings(const USimSubsystem& Bridge, const colony::Snapshot& Snap);
	void Bodies(const USimSubsystem& Bridge, const colony::Snapshot& Snap);
	void Buildings(const USimSubsystem& Bridge, const colony::Snapshot& Snap);

	/** The cue in a def's `visual.sound.<slot>`, looked up once. A copy: the list behind it moves when another slot is added. */
	FString Slot(const USimSubsystem& Bridge, colony::DefId Def, const TCHAR* Name);
	void Play(const FString& Cue, const FVector& At, float After = 0.0f, bool bEverywhere = false);
	static uint64 Key(uint32 Kind, uint32 Id) { return (0x5753ull << 40) | (static_cast<uint64>(Kind) << 32) | Id; }

	TMap<uint32, FCraftSound> Craft;
	TMap<uint32, FTrainSound> Train;
	TMap<uint32, FWagonSound> Wagon;
	TMap<uint32, FLandingSound> Landing;
	TMap<uint32, FBodySound> Body;
	TMap<uint32, FTurretSound> Turret;
	TMap<uint32, double> Ticking;
	TMap<uint32, TMap<FName, FString>> Slots;
	TArray<FLater> Later;

	double Now = 0.0;
	double BuildingsAt = 0.0;
	FVector Ears = FVector::ZeroVector;
	uint32 SlotsOf = 0;  // how many defs there were: another set means a new game

	FDelegateHandle EventHandle;
	FDelegateHandle CommandHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;
	TWeakObjectPtr<USoundSubsystem> Sounds;
};
