#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"

#include "MountCallSubsystem.generated.h"

class USimSubsystem;

namespace colony
{
	struct CallView;
}

/**
 * Calling your own mounts (docs/design/mount-calls.md): any tame animal that can be ridden, any motorcycle of the colony's. A tap of
 * the key calls the last one, sends it away when it stands beside you, or makes the one you sit on yours; held, a small list of your
 * mounts comes up and steps through them, and letting go calls the one lit up. The Mounts tab (UColonyHudSubsystem::DrawMountsTab)
 * gives its orders through here too. The sim finds the way and says no in words (ScreenNotices). Console: Mounts.UI 0|1.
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

	/** One of the player's mounts (CallView::id; 0: what the key calls), or one that isn't theirs yet by its body. */
	void OrderMount(colony::MountCallAction Action, uint32 Mount, int32 Tile = -1, colony::Entity Animal = colony::kNoEntity, uint32 Craft = 0);

	/** In words: how it is with one of them. */
	static FString StateText(const colony::CallView& View);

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
	uint32 Lit = 0;  // the mount lit up in the list

	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;
};
