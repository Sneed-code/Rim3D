#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FocusTimeSubsystem.generated.h"

class AActor;
class UPostProcessComponent;
class USimSubsystem;

namespace colony
{
	struct TalentMoveView;
	struct TalentView;
}

/** What it did (smoke test `mind`, phase mind_focus). */
struct FFocusTimeStats
{
	int32 SlowFrames = 0;
	int32 Started = 0;
	int32 Ended = 0;
};

/**
 * Focus (sneed 2026-12-26, docs/design/talents.md "Focus"): the talent that slows the world while you aim a gun or a bow. Its key on
 * the action bar switches it on and off; letting the aim go ends it, and so does an empty charge. The charge and its numbers are the sim's
 * (colony::TalentSystem, the def's `toggle`); this reads the key and the aim, holds the world back (Rim3DSlowTime), and shows it: the
 * picture loses some colour and closes in at the edges, a line under the crosshair shows what is left, a slow heartbeat runs under it.
 */
UCLASS()
class RIM3D_API UFocusTimeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** On, or off again, as its key does. False: not learned, or nothing aimed. */
	bool Toggle();
	/** The world is slow for it now. */
	bool IsOn() const { return bShownOn; }
	const FFocusTimeStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	const colony::TalentMoveView* FindMove() const;
	bool IsAimingRanged() const;
	void SendEnd();
	void Show(float OwnDelta);
	void DrawMeter(const colony::TalentMoveView& Move) const;
	void PlayMine(const TCHAR* Cue) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FFocusTimeStats Stats;
	bool bShownOn = false;
	bool bLettingGo = false;   // told to end: the world goes at once, without waiting for the sim's next step
	float Strength = 0.0f;     // of the look, 0 to 1
	float BeatIn = 0.0f;       // own seconds to the next heartbeat
	FString Note;
	float NoteFor = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Picture;
};
