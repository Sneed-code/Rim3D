#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"

#include "FlyModeSubsystem.generated.h"

class APlayerController;
class UCameraComponent;
class USimSubsystem;

/** The free camera's body: a camera and nothing else, so it passes through everything. UFlyModeSubsystem moves it. */
UCLASS()
class RIM3D_API AFlyModePawn : public APawn
{
	GENERATED_BODY()

public:
	AFlyModePawn();

private:
	UPROPERTY(VisibleAnywhere, Category = "Fly")
	TObjectPtr<UCameraComponent> Camera;
};

/**
 * Fly mode (sneed 2026-12-23, docs/design/fly-mode.md): F4, or F10 > Developer options, and the camera leaves the colonist
 * (or the overseer view) and flies anywhere, through everything, from walking pace to 10 km a second. Only a camera: the sim
 * knows nothing of it, the colonist stands where it was and goes on being controlled, and ending the flight goes back to the
 * view it began in. While it is on, UProtagonistSubsystem::IsDirectMode and UOverseerSubsystem::IsOverseerActive say no, so
 * their keys and panels rest, and roofs and upper floors are drawn whole.
 *
 * W A S D along the view, E or Z up, Q or X down, the wheel sets the speed, sprint held is ten times as fast, Space or F2
 * pauses, Esc opens the menu. Console: Fly.Toggle, Fly.Speed (metres a second).
 */
UCLASS()
class RIM3D_API UFlyModeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether the camera flies free in this world (false for null). */
	static bool IsFlying(const UWorld* World);

	bool IsOn() const { return bOn; }
	/** Starts or ends the flight. False if it can't start now: a menu, a film, a death, or no colony being played. */
	bool SetOn(bool bWant);
	/** Flies on by itself in a moment (developer travel puts the colonist, and so the view, somewhere else first). */
	void ResumeSoon();

	/** Metres a second, without the sprint key's boost; kept from one flight to the next. */
	double GetSpeed() const { return Speed; }
	void SetSpeed(double MetresPerSecond);
	FVector GetCameraLocation() const;

	/** Test input: flies this way (x ahead, y right, z straight up, each -1 to 1) instead of by the keys, until cleared. */
	void SetScripted(const FVector& Way) { bScripted = true; ScriptedWay = Way; }
	void ClearScripted() { bScripted = false; }

	static constexpr double kMinSpeed = 1.5;        // a walk
	static constexpr double kMaxSpeed = 10000.0;    // and ten times that with the sprint key
	static constexpr double kBoost = 10.0;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnSimEvent(const colony::Event& Event);
	bool CanStart() const;
	bool Begin(APlayerController& PC);
	/** Ends the flight; bGiveBack false when something else (a load, a death) has already taken the view. */
	void End(bool bGiveBack);
	void Fly(APlayerController& PC, bool bKeys);
	void KeepInWorld(FVector& Location) const;
	void DrawHints() const;

	UPROPERTY(Transient)
	TObjectPtr<AFlyModePawn> Pawn;

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;
	bool bOn = false;
	bool bFromBody = false;          // began while walking a colonist, else from the overseer view
	bool bScripted = false;
	FVector ScriptedWay = FVector::ZeroVector;
	int32 ResumeFrames = 0;
	int32 Generation = -1;
	double Speed = 20.0;
	double SpeedNow = 0.0;           // as flown last frame, boost included (the hint)
	FVector Velocity = FVector::ZeroVector;  // cm a second, eased
	double HintsUntil = 0.0;
	double SpeedUntil = 0.0;
	double HurtUntil = 0.0;
};
