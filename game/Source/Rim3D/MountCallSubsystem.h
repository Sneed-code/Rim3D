#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"

#include "MountCallSubsystem.generated.h"

class USimSubsystem;

/**
 * Calling your own horse, utahraptor or motorcycle (docs/design/mount-calls.md). A tap of the key calls the last one, sends it away
 * when it stands beside you, or makes the one you sit on yours; held, a small list of the three comes up and steps through those you
 * have, and letting go calls the one lit up. The sim finds the way and says no in words (ScreenNotices). Console: Mounts.UI 0|1.
 */
UCLASS()
class RIM3D_API UMountCallSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Calls the player's mount of that kind (a colony::CallKind; -1: the last one), as the key does. */
	void CallMount(int32 Kind);

	bool IsListUp() const { return bListUp; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnSimEvent(const colony::Event& Event);
	void DrawList(const USimSubsystem& Bridge) const;

	bool bHeld = false;
	bool bListUp = false;
	float HeldFor = 0.0f;
	float LitFor = 0.0f;
	int32 Lit = -1;  // the kind lit up in the list

	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;
};
