#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/FloatMotion.h"

#include "LevitateSubsystem.generated.h"

class AActor;
class APlayerController;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { struct ThingView; }

/** What it drew and sent (smoke test `spells`). */
struct FLevitateStats
{
	int32 BodyFrames = 0;    // frames x bodies hung in the air
	int32 BitFrames = 0;     // frames x bits of grit and leaves in the air
	int32 SteersSent = 0;
	float MostTilt = 0.0f;   // degrees the body leant into it
	float LeastRoom = 0.0f;  // metres under its feet, at the end
	float Highest = 0.0f;
};

/**
 * The flight spell on screen (docs/design/abilities.md "Flight"; sneed 2026-12-27: "fly is like levitation"). The sim decides where
 * everybody goes (colony::LevitateSystem). This is:
 *
 * - The player's keys: the movement keys go the way the view does, the dive or the jump key up, crouch down, sprint faster.
 * - The body of whoever is held up: colony::cast::FloatMotion, handed to the drawn body each frame. Casting and aiming lie over it.
 * - What it does round them: dust and leaves are pressed away as they leave the ground and touch it, the air close round them shimmers
 *   faintly for as long as it holds them, grit and dead leaves come up off the ground under them and hang there, the air bends in slow rings
 *   under their feet, dust stirs as they leave the ground and touch it again. In the last seconds all of it falters.
 * - The sounds, and the few words on the screen.
 */
UCLASS()
class RIM3D_API ULevitateSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Test input in place of the keys: x right, y ahead of the view, z up, each -1 to 1; until cleared. */
	void SetScripted(const FVector& ToWay, bool bFaster) { bScripted = true; ScriptedWay = ToWay; bScriptedFast = bFaster; }
	void ClearScripted() { bScripted = false; }
	const FLevitateStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FFloater
	{
		colony::cast::FloatMotion Motion;
		colony::cast::LiftedGrit Grit;
		float DustDebt = 0.0f;
		float RingIn = 0.0f;  // seconds to the next ring in the air
		float Holds = 0.0f;   // how strongly the air round them shimmers, 0 to 1
		float Gust = 0.0f;    // it leaves the ground or touches it now: how hard
		TWeakObjectPtr<UStaticMeshComponent> Air;
		TWeakObjectPtr<UMaterialInstanceDynamic> AirLook;
	};

	USimSubsystem* GetBridge() const;
	const colony::ThingView* Mine(const USimSubsystem& Bridge) const;
	void ListenTo(USimSubsystem& Bridge);
	void OnBeforeStep();
	void OnSimEvent(const colony::Event& Event);
	void ReadKeys(const APlayerController& PC, const colony::ThingView* Me);
	void MoveFloaters(const USimSubsystem& Bridge, float DeltaTime);
	void DrawBits();
	void DrawAir(FFloater& One, const FVector& Feet, bool bUp, bool bFalters, float Delta);
	bool EnsureScene();
	void DrawHints(const colony::ThingView* Me);
	void Forget();

	TWeakObjectPtr<USimSubsystem> ListenedTo;
	FDelegateHandle StepHandle;
	FDelegateHandle EventHandle;
	int32 Generation = -1;
	FLevitateStats Stats;

	FVector Way = FVector::ZeroVector;  // on the map, and up
	bool bFast = false;
	FVector SentWay = FVector::ZeroVector;
	bool bSentFast = false;
	bool bSteering = false;
	bool bScripted = false;
	FVector ScriptedWay = FVector::ZeroVector;
	bool bScriptedFast = false;
	bool bUpWasDown = true;             // the key was down when it began: it means "up" once it has been let go

	TMap<uint32, FFloater> Floaters;    // by pawn, till the body has let go and the last bit lies still
	FVector Origin = FVector::ZeroVector;
	float HintsFor = 0.0f;
	bool bWasUp = false;
	FRandomStream Random{27127};

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Shapes;
	/** The bent air of telekinesis (art step mind-art), very faint. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> AirMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sphere;
};
