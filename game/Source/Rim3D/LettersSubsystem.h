#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "LettersSubsystem.generated.h"

class USimSubsystem;
namespace colony
{
	struct Event;
}

/**
 * Events on screen (sneed 2026-12-01, docs/design/narrator.md "On screen"): the narrator's letters had no picture at all
 * (only a sound). Each Letter event now shows as a banner across the top for a few seconds (red for a big threat, orange
 * for a bad event, grey-blue for a neutral one, blue for a good one) and stays as a tab in a stack at the right edge,
 * newest on top: hover one for its text, right-click to put it away. L opens the Events window: the narrator and
 * difficulty, the colony's wealth and threat points (what a raid would be scaled to now), the adaptation days, when the
 * next big threat is due, the recent letters, and buttons that make any event happen now, to try them out.
 */
UCLASS()
class RIM3D_API ULettersSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	int32 GetLettersSeen() const { return LettersSeen; }
	void ToggleEventsWindow() { bEventsWindow = !bEventsWindow; }
	bool IsEventsWindowOpen() const { return bEventsWindow; }
	/** The window is open (Esc closes it), or this frame's Esc just closed it: Esc does not also bring up the menu. */
	bool TakesEscape() const;

private:
	struct FLetter
	{
		FString Title;
		FString Text;
		uint8 Kind = 2;  // LetterKind: 0 big threat, 1 bad, 2 neutral, 3 good
		float Points = 0.0f;
		int64 At = 0;  // game second
		double ShownAt = 0.0;  // real seconds (for the banner)
		/** Where it happened, if it has a place: a left click on the letter puts the camera there at once. */
		bool bHasCell = false;
		int32 CellX = 0;
		int32 CellY = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	void Draw(USimSubsystem& Bridge);
	void DrawEventsWindow(USimSubsystem& Bridge, float Scale);
	void UpdateCursor(bool bWant);

	/** A pod coming down where a pod event put its cargo (sneed 2026-12-03: "the pod didn't actually drop"): it falls from
	 *  high up trailing smoke, strikes the ground in a burst of dirt and lies there a while, then sinks away. Cosmetic. */
	struct FFallingPod
	{
		TWeakObjectPtr<AActor> Actor;
		FVector Ground = FVector::ZeroVector;
		double Start = 0.0;
		uint32 Seed = 0;
		int32 EntryHandle = 0;
		bool bLanded = false;
	};
	TArray<FFallingPod> Pods;
	void DropPod(USimSubsystem& Bridge, int32 CellX, int32 CellY);
	void TickPods(float DeltaTime);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;
	/** Newest last; at most a few dozen kept. */
	TArray<FLetter> Letters;
	int32 LettersSeen = 0;
	bool bEventsWindow = false;
	bool bCursorTaken = false;
	uint64 EscFrame = 0;
	const void* LastSim = nullptr;
};
