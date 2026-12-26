#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Snapshot.h"

#include "InventoryPanelSubsystem.generated.h"

namespace colony
{
	class Sim;
}

class AActor;
class UPointLightComponent;
class USceneCaptureComponent2D;
class USimSubsystem;
class UStaticMeshComponent;
class UTexture;
class UTextureRenderTarget2D;

/** What the inventory window drew and did (smoke test later). */
struct FInventoryPanelStats
{
	int32 WindowFrames = 0;
	/** Worn pieces, weapons and bag items drawn in the last frame the window was open. */
	int32 WornRows = 0;
	int32 WeaponRows = 0;
	int32 BagCells = 0;
	int32 QuestItems = 0;
	int32 CommandsSent = 0;
	/** Item pictures made so far (one capture a frame while the window is open). */
	int32 IconsMade = 0;
	/** Frames the window held the mouse (cursor shown, the walking view and its keys still). */
	int32 CursorFrames = 0;
};

/**
 * A pawn's inventory on screen (docs/design/inventory.md), ImGui, opened and closed with I (sneed 2026-11-30: a 10 x 10
 * grid of item pictures and the character's outfit, managed with the mouse):
 *
 * - Whose: the protagonist while the player steers it, else the colonist selected in the overseer view.
 * - Opened over the walking view it takes the mouse: the cursor shows, the camera and the body's keys hold still (as the
 *   build screen does), and closing gives them back. Esc closes it too.
 * - Outfit (left): the worn pieces in their body slots round the character's picture, the weapons under it. A click on a
 *   worn piece puts it in the bag, Shift+click drops it; dragging it to the bag stows it.
 * - Bag (right): 10 x 10 boxes, a picture of each thing (its own 3D model, taken once) with its count. A click puts on
 *   apparel or takes a weapon in hand; right click drops the stack, Shift+right click one; dragging it onto the outfit
 *   wears it.
 * - Nearby: pictures of what lies within reach; a click takes it into the bag (InventoryCommand Take).
 * - The load bar: kg carried of what it can carry, amber past the free fifth, red over the limit.
 *
 * Console: Inventory.UI 0|1, Inventory.Open, Inventory.Icons 0|1.
 */
UCLASS()
class RIM3D_API UInventoryPanelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsOpen() const { return bOpen; }
	void SetOpen(bool bInOpen) { bOpen = bInOpen; }

	/** The pawn the window shows, or kNoEntity. */
	colony::Entity GetShownPawn() const;
	/** Sends InventoryCommand Take / Drop / DropAll for the shown pawn. False (nothing sent) without one. */
	bool Take(colony::Entity Item, int32 Count = 0);
	bool Drop(colony::Entity Item, int32 Count = 0);
	bool DropAll();
	/** InventoryCommand Wear / Stow / TakeOff for the shown pawn. */
	bool Wear(colony::Entity Item);
	bool Stow(colony::Entity Item);
	/** Dual wielding: a one-handed melee weapon (in the bag or on the belt) into the off hand, or kNoEntity to stop. */
	bool OffHand(colony::Entity Item);
	bool TakeOff(colony::Entity Item);
	/** Whether the window has the mouse now (opened over the walking view). */
	bool HasCursor() const { return bCursorTaken; }
	/** True while the window is open, or on the frame Esc closed it (so that Esc does not open the menu too). */
	bool TakesEscape() const;
	/** The picture of an item def (its model), or null until it has been taken (asked for by this call). */
	UTexture* GetItemIcon(colony::DefId Def);

	/** The body slot a piece of apparel shows under: Head, Torso, Legs, Feet, Hands or Accessories. */
	static const TCHAR* SlotOf(const colony::Sim& Sim, colony::DefId Def);

	const FInventoryPanelStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	void Submit(colony::Command Command);
	void DrawWindow(USimSubsystem& Bridge, colony::Entity Pawn);
	/** Takes the mouse while open over the walking view, gives it back once closed. */
	void UpdateCursor(bool bWant);
	/** Takes the next wanted item picture. */
	void UpdateIcons();

	bool bOpen = false;
	bool bCursorTaken = false;
	uint64 EscFrame = 0;
	FInventoryPanelStats Stats;

	UPROPERTY()
	TMap<int32, TObjectPtr<UTextureRenderTarget2D>> ItemIcons;
	TArray<int32> WantedIcons;
	TSet<int32> IconsReady;
	TSet<int32> NoIcon;
	TMap<int32, int32> IconTries;
	UPROPERTY()
	TObjectPtr<AActor> IconStage;
	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> IconCapture;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> IconMesh;
	/** A gun's other parts on its picture (guns.json parts after the body). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> IconParts;
};
