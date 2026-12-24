#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include "SimPicking.h"

#include "DefensePanelSubsystem.generated.h"

class USimSubsystem;

namespace colony
{
	class Sim;
}

/** What the next left click on the map picks (with EOrderTool::PanelPick in hand). */
enum class EDefensePick : uint8
{
	None,
	/** Where the picked guns fire: an enemy, or a point on the ground. */
	Aim,
	/** Where one colonist stands when the alarm sounds. */
	Post,
	/** The room the others hide in. */
	Shelter,
};

/** What the gun tiles and the Defence window drew and did (smoke test `defenseplan`). */
struct FDefensePanelStats
{
	int32 GizmoFrames = 0;
	int32 WindowFrames = 0;
	/** Range circles drawn in the world. */
	int32 CircleFrames = 0;
	/** Commands sent since the subsystem started. */
	int32 CommandsSent = 0;
};

/**
 * The player's side of the defence (docs/design/defence-screen.md), ImGui and debug lines, all through USimSubsystem's
 * commands:
 *
 * - A mortar or rocket launcher selected: tiles beside the inspect box to man it, aim it, hold its fire and send its crew away
 *   (ArtilleryCommand), a box over them with its shells, crew and why it isn't firing, and in the world its range, the
 *   ring inside which it can't fire and the circle its shells land in.
 * - The Defence window (Assign tab): what each colonist does when the alarm sounds, where defenders stand
 *   (SetDefenseRoleCommand), the shelter room (MarkShelterCommand) and the colony's big guns.
 *
 * The sim's own reasons are shown before a click is spent (ArtillerySystem::checkMan, checkAim, RaidSystem::checkRole,
 * checkShelter). Draft and the Attack, Flee or Ignore choice stay where they are (UOrdersSubsystem).
 */
UCLASS()
class RIM3D_API UDefensePanelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- Hooks -----------------------------------------------------------------------------------
	/** The tiles of the selected guns, after `Count` tiles already in the row, and the box over them (UOverseerSubsystem). */
	void DrawGizmos(USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Size, float Scale, int32& Count);
	/** The Defence window (UColonyHudSubsystem, EHudScreen::Defence). False once the player closed it. */
	bool DrawWindow(USimSubsystem& Bridge, float Scale);
	/** A left click with EOrderTool::PanelPick in hand: the thing under the mouse, and the ground there (UOrdersSubsystem). */
	void HandlePick(const FSimPick& Thing, const FSimPick& Ground);

	// ---- What a click does (the tiles and the window call these; the smoke test calls them too) --
	EDefensePick GetPick() const { return Pick; }
	/** The next click on the map aims these guns. */
	void BeginAim(const TArray<colony::Entity>& Guns);
	void BeginPost(colony::Entity Pawn);
	void BeginShelter();
	void EndPick();

	/** Sends a colonist to the gun; the sim lets one who is drafted or called up go first. False (nothing sent) when the sim would refuse. */
	bool Man(colony::Entity Gun, colony::Entity Pawn);
	/** Why that colonist can't man it, or empty. */
	FString WhyNotMan(colony::Entity Gun, colony::Entity Pawn) const;
	void StopManning(const TArray<colony::Entity>& Guns);
	/** Aims every gun that can hit it at `Target`, or with none at that point (map metres). Returns how many could; OutWhyNot
	 *  is the reason of the last that couldn't. */
	int32 AimAt(const TArray<colony::Entity>& Guns, colony::Entity Target, const FVector2D& Point, FString& OutWhyNot);
	void ClearAim(const TArray<colony::Entity>& Guns);
	void SetHoldFire(const TArray<colony::Entity>& Guns, bool bHold);

	/** 0 Defend, 1 Shelter, 2 Keep working, 3 Medic, 4 Firefighter (colony::DefenseRole). A defender keeps their post. */
	bool SetRole(colony::Entity Pawn, uint8 Role);
	FString WhyNotRole(colony::Entity Pawn, uint8 Role) const;
	bool SetPost(colony::Entity Pawn, colony::CellPos Cell);
	bool ClearPost(colony::Entity Pawn);
	bool MarkShelter(colony::CellPos Cell);
	bool ClearShelter();

	const FDefensePanelStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	const colony::Sim* GetSim() const;
	void Submit(colony::Command Command);
	/** While the game is paused, one step makes what was sent show at once. */
	void StepIfPaused();
	void ArmTool(EDefensePick NewPick);
	void Notice(const FString& Text, bool bGood) const;
	FString PersonName(colony::Entity Pawn) const;
	/** The finished guns of the colony among those things. */
	void KeepGuns(const TArray<colony::Entity>& Things, TArray<colony::Entity>& Out) const;

	void DrawGunBox(const colony::Sim& Sim, const TArray<colony::Entity>& Guns, const FVector2D& Above, float Scale);
	void DrawCrewList(const colony::Sim& Sim, colony::Entity Gun, float Scale);
	void DrawGunCircles(const USimSubsystem& Bridge, const colony::Sim& Sim, colony::Entity Gun, bool bAiming);
	void DrawPosts(const USimSubsystem& Bridge, const colony::Sim& Sim);
	/** A circle lying on the ground, map metres; the parts off the map are left out. */
	void DrawRing(const USimSubsystem& Bridge, const colony::Sim& Sim, float X, float Y, int32 Level, float Radius, const FColor& Color, float Thickness);

	EDefensePick Pick = EDefensePick::None;
	TArray<colony::Entity> PickGuns;
	colony::Entity PickPawn = colony::kNoEntity;
	/** Frame the last pick ended: the Esc that dropped it doesn't close the window too. */
	uint64 PickEndFrame = 0;

	/** The guns selected this frame, for the circles; and the frame the window was last drawn, for the posts. */
	TArray<colony::Entity> ShownGuns;
	uint64 ShownGunsFrame = 0;
	uint64 WindowFrame = 0;
	colony::Entity HoveredPawn = colony::kNoEntity;

	FDefensePanelStats Stats;
};
