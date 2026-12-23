#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include <string>

#include "GliderSubsystem.generated.h"

class APlayerController;
class USimSubsystem;
namespace colony { struct GlideKnob; struct ThingView; }

/**
 * The player's side of gliders and parachutes (sneed 2026-12-23, docs/design/gliders.md): hold the dive key (Space) in the air
 * and the best glider in the bag opens; hold it again to fold it. Under it the movement keys steer, relative to the view:
 * W and the sides turn it, S brakes, sprint held leans it into a dive. The flying itself is the sim's; ASimPawnActor draws it
 * (PawnGlider.cpp).
 *
 * Also the sounds of everybody's gliders (the snap of the cloth, its flutter, the air going by), the few lines on screen, and
 * the settings page (F10 > Developer options > Gliders and parachutes), kept in Saved/GliderTuning.txt for every game. Smoke
 * tests neither read nor write that file.
 */
UCLASS()
class RIM3D_API UGliderSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The settings, into the ImGui window that is open. True if a click means the menu should close (a jump to try). */
	bool DrawSettings(USimSubsystem& Bridge, float Width);
	/** Sets one number, for this game and every later one; false if there is none of that name. */
	bool SetKnob(const std::string& Key, float Value);
	void ResetAll();

	/** Test input in place of the keys: the way to go (x right, y ahead of the view) and the lean, until cleared. */
	void SetScripted(const FVector2D& ToWay, float ToLean) { bScripted = true; ScriptedWay = ToWay; ScriptedLean = ToLean; }
	void ClearScripted() { bScripted = false; }
	/** What holding the key does now. False when there is nothing to do: on the ground, or no glider. */
	bool PullOrFold();

	/** Gliders heard now, and settings rows drawn in the last frame the page was open (smoke test `gliders`). */
	int32 GetHeard() const { return Heard; }
	int32 GetRows() const { return Rows; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	/** The colonist under the player's own hands, or null. */
	const colony::ThingView* Mine(const USimSubsystem& Bridge) const;
	void ListenTo(USimSubsystem& Bridge);
	void OnBeforeStep();
	void ReadKeys(const APlayerController& PC, const colony::ThingView* Me, float DeltaTime);
	void PlaySounds(const USimSubsystem& Bridge, const APlayerController& PC);
	void DrawHints(const USimSubsystem& Bridge, const colony::ThingView* Me);
	void LoadTuning(USimSubsystem& Bridge);
	void SaveTuning() const;
	void DrawKnob(USimSubsystem& Bridge, const colony::GlideKnob& Knob, float Width);

	TWeakObjectPtr<USimSubsystem> ListenedTo;
	FDelegateHandle StepHandle;
	int32 Generation = -1;

	float KeyHeld = -1.0f;       // seconds the key has been down in the air; under 0: up, or used up
	FVector2D Way = FVector2D::ZeroVector;  // on the map
	float Lean = 0.0f;
	FVector2D SentWay = FVector2D::ZeroVector;
	float SentLean = 0.0f;
	bool bSteering = false;
	bool bScripted = false;
	FVector2D ScriptedWay = FVector2D::ZeroVector;
	float ScriptedLean = 0.0f;

	TSet<uint32> WasOpen;        // whose glider was open last frame
	int32 Heard = 0;
	double HintsUntil = 0.0;
	bool bHintOpen = false;

	std::string DragKey;         // the slider in hand, sent when it is let go
	float DragValue = 0.0f;
	int64 SaveAfterStep = -1;    // the settings go to disk once the sim is past this step; -1: nothing to save
	int32 Rows = 0;
};
