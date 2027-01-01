#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APlayerController;

/**
 * The player's keys (sneed 2026-11-17, docs/design/controls.md): one rebindable key per action, saved in
 * GameUserSettings.ini under [Rim3D.Keys]. Code asks Rim3DKeys::IsDown / WasPressed for an action instead of reading a
 * fixed EKeys value, and the Settings window's Controls page (DrawControlsPage) changes them.
 *
 * New actions go at the end of the list (before Count) and get a row in KeyBindings.cpp.
 */
enum class ERim3DAction : uint8
{
	MoveForward,
	MoveBack,
	MoveLeft,
	MoveRight,
	WalkSlow,        // the ` key: walk / run toggle (gait.md; was hold Left Alt to walk slowly)
	Sprint,          // a toggle: on until pressed again
	Jump,            // T (sneed 2026-11-29; was Space)
	RollDash,        // Space: the dive, a dodge roll (sneed 2026-11-29; was the wheel click)
	Interact,        // F: pick up, mine, chop, build, sleep in a bed
	PutDown,
	EquipWeapon,
	SwitchWeapon,
	Reload,
	Crouch,
	Prone,
	Grenade,
	Attack,
	AimBlock,        // aim a gun, or block with a melee weapon or shield
	SleepHere,
	Inventory,
	BuildMode,
	ToggleView,      // Caps Lock: first or third person (docs/design/first-person.md)
	SwitchMode,      // overseer view and back
	TakeOver,        // take control of the colonist you look at
	FocusNextTarget, // lock-on focus: the next nearest enemy
	EndFocus,
	FreeHandToggle,  // free hand mode
	FreeHandGrip,
	FreeHandLook,
	FreeHandReachOut,
	FreeHandReachIn,
	Patch,           // patch a bleeding wound (body health part B)
	Unstuck,         // F12: after 5 s standing still, moved to the nearest clear spot (docs/design/earthworks.md)
	NextGrenade,     // R: the next kind of grenade on the belt (frag, molotov...) for G
	HeavyAttack,     // unused since 2026-11-27 (holding Attack is the heavy, souls-combat.md); kept so saved bindings still read
	TakeCover,       // Left Ctrl (sneed 2026-11-29, take-cover.md): into the nearest cover, or out of it
	Thrust,          // the mouse wheel click with a melee weapon (sneed 2026-11-29, souls-combat.md "The thrust")
	EventsWindow,    // L: the Events window (narrator, scaling, recent letters, try an event; LettersSubsystem)
	Capture,         // Y (sneed 2026-12-03, pawn-carry.md): lift the downed enemy you stand over and face onto your back
	Rescue,          // R (sneed 2026-12-07, was U): the same for a downed friend
	JetPack,         // K (sneed 2026-12-03): a jump pack burst to the crosshair, from the ground or in the air; Shift+K in the gun range: a kestrel
	FlyUp,           // Z riding a drone: up (aircraft.md)
	FlyDown,         // X riding a drone: down
	Dismount,        // E riding a drone: get off (F still works too)
	ToOrbit,         // U (held) flying the starship: up to orbit (starship.md)
	ToggleRoofs,     // \ (sneed 2026-12-06): the overseer view shows roofs, ceilings and upper floors, or cuts them away (off at start)
	ToggleResources, // U (sneed 2026-12-07): the overseer view outlines resources to grab, through trees and roofs (off at start)
	PowersWindow,    // Insert: resonance powers and machines (PowersPanelSubsystem)
	UsePower,        // Left Alt: the chosen power, at the crosshair
	NextPower,       // , (comma): choose the next power
	CharacterProfile, // Enter (P until 2027-01-01, sneed 2026-12-22): your own character's full-screen profile, the game paused (character-profile.md)
	FlyMode,         // F4 (sneed 2026-12-23): fly anywhere through everything, and back to your colonist (fly-mode.md)
	QuestList,       // ; (sneed 2026-12-23): the quest list on the right side, show or hide
	ActionSlot1,     // the action bar's slots (sneed 2026-12-26, ActionBar.h): 1 to 9, 0, -, =, [, ] and /. What sits in one answers to its key
	ActionSlot2,
	ActionSlot3,
	ActionSlot4,
	ActionSlot5,
	ActionSlot6,
	ActionSlot7,
	ActionSlot8,
	ActionSlot9,
	ActionSlot10,
	ActionSlot11,
	ActionSlot12,
	ActionSlot13,
	ActionSlot14,
	ActionSlot15,
	ActionSlot16,
	ActionSlot17,
	ActionSlot18,
	ActionSlot19,
	ActionSlot20,
	ActionSlot21,
	ActionSlot22,
	ActionSlot23,
	ActionSlot24,
	ActionSlot25,
	ActionSlot26,
	ActionSlot27,
	ActionSlot28,
	ActionSlot29,
	ActionSlot30,
	ActionSlot31,
	ActionSlot32,
	ActionSlot33,
	ActionSlot34,
	ActionSlot35,
	ActionSlot36,
	CallMount,
	Parry,           // the timed parry (sneed 2026-12-29, docs/design/parry.md); the right mouse button does it too without a shield
	Party,           // P (sneed 2027-01-01, docs/design/party.md): the selected ones into the party or out of it; Shift+P calls it to you
	Count
};

namespace Rim3DKeys
{
	/** The key bound to the action now (its default until changed). */
	RIM3D_API FKey Get(ERim3DAction Action);
	RIM3D_API FKey GetDefault(ERim3DAction Action);
	/** Binds and saves. An action bar slot never shares a key with anything else you do on foot: whatever had the key gets the
	 *  slot's old one, and the other way round (docs/design/controls.md, "The action bar"). */
	RIM3D_API void Set(ERim3DAction Action, const FKey& Key);
	RIM3D_API void ResetAll();
	RIM3D_API FString GetDisplayName(ERim3DAction Action);
	/** "F", "Left Shift", "Right Mouse Button": the key's name as the player sees it. */
	RIM3D_API FString GetKeyLabel(ERim3DAction Action);

	RIM3D_API bool IsDown(const APlayerController* PC, ERim3DAction Action);
	RIM3D_API bool WasPressed(const APlayerController* PC, ERim3DAction Action);
	RIM3D_API bool WasReleased(const APlayerController* PC, ERim3DAction Action);
	/** Keeps one action from reading as pressed or held (free hand mode takes the mouse buttons from attack and aim). */
	RIM3D_API void SetSuppressed(ERim3DAction Action, bool bSuppressed);

	/** Turns the body's keys off (IsDown and WasPressed say no for every action but BuildMode) while the build screen is
	 *  up over the walking view (UProtagonistSubsystem::OpenBuildUi): the mouse places walls and nobody walks or punches. */
	RIM3D_API void SetGameKeysBlocked(bool bBlocked);
	RIM3D_API bool AreGameKeysBlocked();
	/** While the camera flies free (UFlyModeSubsystem) every action but FlyMode says no; it reads the keys it needs itself. */
	RIM3D_API void SetFlying(bool bFlying);

	/** Lock-on focus on or off (the focus thread's setting; saved, on by default). */
	RIM3D_API bool IsLockOnFocusEnabled();
	RIM3D_API void SetLockOnFocusEnabled(bool bEnabled);
	/** Lock on by itself to an enemy who swings at you in melee while you face them and are locked on to nobody (sneed
	 *  2026-11-27; saved, on by default). */
	RIM3D_API bool IsAutoFocusAttackerEnabled();
	RIM3D_API void SetAutoFocusAttackerEnabled(bool bEnabled);
	/** Melee without a lock (sneed 2026-12-27; saved, off by default): a swing goes where you click (the crosshair, or the
	 *  mouse pointer when it shows), the body turning to it; off, the way the body faces (docs/design/lock-on.md). */
	RIM3D_API bool IsSwingWhereClickedEnabled();
	RIM3D_API void SetSwingWhereClickedEnabled(bool bEnabled);
	/** Moving while attacking with a melee weapon (sneed 2026-12-27; saved, off by default): 0 off, 1 slow, 2 free
	 *  (colony::SwingMove). USimSubsystem sends it to the sim (SetCombatOptionsCommand). */
	RIM3D_API int32 GetSwingMove();
	RIM3D_API void SetSwingMove(int32 Mode);
	/** Shooting slows you down (sneed 2026-12-28; saved, off by default): each shot of your own gun or bow brings you down to
	 *  a share of your running pace, until a moment after the last one (docs/design/gait.md "Shooting slows you down"). */
	RIM3D_API bool IsShotSlowEnabled();
	RIM3D_API void SetShotSlowEnabled(bool bEnabled);
	/** How much of the running pace a shot takes, 0.1 to 0.95 (0.75), and the seconds after the last one, 0.1 to 2 (0.4). */
	RIM3D_API float GetShotSlowShare();
	RIM3D_API void SetShotSlowShare(float Share);
	RIM3D_API float GetShotSlowSeconds();
	RIM3D_API void SetShotSlowSeconds(float Seconds);
	/** Elden Ring's commitment (sneed 2026-12-18; saved, on by default): locked on with melee, you and every enemy stop
	 *  turning from a swing's hit until its recovery ends. USimSubsystem sends it to the sim (SetCombatOptionsCommand). */
	RIM3D_API bool IsRecoveryTurnLockEnabled();
	/** The timed parry, for everybody (sneed 2026-12-29, docs/design/parry.md); on by default. Sent to the sim the same way. */
	RIM3D_API bool IsParryEnabled();
	RIM3D_API void SetParryEnabled(bool bEnabled);

	/** Hitstop (sneed 2026-12-31, docs/design/hitstop.md): both fighters stand still for a few hundredths of a second on a solid melee
	 *  hit; the strength is a share of the rules' times. And the late jump (parkour.md "The late jump"). USimSubsystem sends both to
	 *  the sim (SetCombatOptionsCommand). */
	RIM3D_API bool IsHitStopEnabled();
	RIM3D_API void SetHitStopEnabled(bool bEnabled);
	RIM3D_API float GetHitStopStrength();
	RIM3D_API void SetHitStopStrength(float Strength);
	RIM3D_API bool IsLateJumpEnabled();
	RIM3D_API void SetLateJumpEnabled(bool bEnabled);
	RIM3D_API void SetRecoveryTurnLockEnabled(bool bEnabled);
	// Off by default: a gun keeps the camera free while locked on; on, the camera locks on the focus as with melee.
	RIM3D_API bool IsRangedFocusCameraEnabled();
	RIM3D_API void SetRangedFocusCameraEnabled(bool bEnabled);
	// Off by default (sneed 2026-12-07): the dot in the middle of the screen shows only with a ranged weapon in hand; on, always.
	RIM3D_API bool IsAlwaysCrosshairEnabled();
	RIM3D_API void SetAlwaysCrosshairEnabled(bool bEnabled);
	// Off by default (sneed 2026-12-08): weapons not in the hands are hidden on your own character, and apart on everyone else.
	RIM3D_API bool IsHideOwnHolsteredEnabled();
	RIM3D_API void SetHideOwnHolsteredEnabled(bool bEnabled);
	RIM3D_API bool IsHideOthersHolsteredEnabled();
	RIM3D_API void SetHideOthersHolsteredEnabled(bool bEnabled);

	/** One action's key as a button that waits for a new one. */
	RIM3D_API void DrawKeyButton(ERim3DAction Action, float Scale);
	/** Draws the rebind list with ImGui inside a window someone else began. Click a key, then press the new one (Esc cancels). */
	RIM3D_API void DrawControlsPage(float Scale);
	/** True while the page waits for a new key: game code may ignore that press. */
	RIM3D_API bool IsCapturing();
}
