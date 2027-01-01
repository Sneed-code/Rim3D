#include "KeyBindings.h"

#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "Misc/ConfigCacheIni.h"

#include <imgui.h>
#include <string>

namespace
{
	struct FKeyBindRow
	{
		ERim3DAction Action;
		const TCHAR* Id;      // the ini key: never change one, or saved bindings are lost
		const TCHAR* Name;    // what the Controls page shows
		const TCHAR* Group;
		FKey Default;
	};

	const TCHAR* const KeyBindSection = TEXT("Rim3D.Keys");
	const TCHAR* const KeyBindBarGroup = TEXT("Action bar");  // Rim3DBar::DrawPage shows these

	// Shown in this order on the Controls page, by group.
	const TArray<FKeyBindRow>& KeyBindRows()
	{
		static const TArray<FKeyBindRow> Rows = {
			{ERim3DAction::MoveForward, TEXT("MoveForward"), TEXT("Move forward"), TEXT("Moving"), EKeys::W},
			{ERim3DAction::MoveBack, TEXT("MoveBack"), TEXT("Move back"), TEXT("Moving"), EKeys::S},
			{ERim3DAction::MoveLeft, TEXT("MoveLeft"), TEXT("Move left"), TEXT("Moving"), EKeys::A},
			{ERim3DAction::MoveRight, TEXT("MoveRight"), TEXT("Move right"), TEXT("Moving"), EKeys::D},
			{ERim3DAction::WalkSlow, TEXT("WalkToggle"), TEXT("Walk / run (on / off)"), TEXT("Moving"), EKeys::Tilde},
			{ERim3DAction::Sprint, TEXT("Sprint"), TEXT("Sprint (on / off)"), TEXT("Moving"), EKeys::LeftShift},
			{ERim3DAction::Jump, TEXT("Jump"), TEXT("Jump"), TEXT("Moving"), EKeys::T},
			{ERim3DAction::RollDash, TEXT("RollDash"), TEXT("Dive (roll)"), TEXT("Moving"), EKeys::SpaceBar},
			{ERim3DAction::JetPack, TEXT("JetPack"), TEXT("Jump pack: aim a leap (left click to go)"), TEXT("Moving"), EKeys::K},
			{ERim3DAction::FlyUp, TEXT("FlyUp"), TEXT("Up (riding a drone)"), TEXT("Riding"), EKeys::Z},
			{ERim3DAction::FlyDown, TEXT("FlyDown"), TEXT("Down (riding a drone)"), TEXT("Riding"), EKeys::X},
			{ERim3DAction::Dismount, TEXT("Dismount"), TEXT("Get off (a horse or a vehicle)"), TEXT("Riding"), EKeys::E},
			{ERim3DAction::ToOrbit, TEXT("ToOrbit"), TEXT("Up to orbit (hold, flying the starship)"), TEXT("Riding"), EKeys::U},
			{ERim3DAction::Interact, TEXT("Interact"), TEXT("Interact: pick up, work, use"), TEXT("Hands"), EKeys::F},
			{ERim3DAction::PutDown, TEXT("PutDown"), TEXT("Beside a downed enemy, two-handed sword in hand: execute. Else put down what you hold, or carry a downed person"), TEXT("Hands"), EKeys::X},
			{ERim3DAction::Capture, TEXT("Capture"), TEXT("Capture: carry off the downed enemy you stand over"), TEXT("Hands"), EKeys::Y},
			{ERim3DAction::Rescue, TEXT("Rescue"), TEXT("Rescue: carry off the downed friend you stand over"), TEXT("Hands"), EKeys::Y},
			{ERim3DAction::EquipWeapon, TEXT("EquipWeapon"), TEXT("Equip the nearest weapon"), TEXT("Hands"), EKeys::E},
			{ERim3DAction::SwitchWeapon, TEXT("SwitchWeapon"), TEXT("Switch weapon"), TEXT("Fighting"), EKeys::Q},
			{ERim3DAction::Reload, TEXT("Reload"), TEXT("Reload"), TEXT("Fighting"), EKeys::R},
			{ERim3DAction::Crouch, TEXT("Crouch"), TEXT("Crouch (on / off); slide while sprinting"), TEXT("Fighting"), EKeys::C},
			{ERim3DAction::TakeCover, TEXT("TakeCover"), TEXT("Take cover / leave cover (right mouse leans out to aim)"), TEXT("Fighting"), EKeys::LeftControl},
			{ERim3DAction::Prone, TEXT("Prone"), TEXT("Lie prone (on / off)"), TEXT("Fighting"), EKeys::Z},
			{ERim3DAction::Patch, TEXT("Patch"), TEXT("Patch a bleeding wound"), TEXT("Fighting"), EKeys::H},
			{ERim3DAction::Grenade, TEXT("Grenade"), TEXT("Throw a grenade (hold to see where it will go, let go to throw; right click puts it away)"), TEXT("Fighting"), EKeys::G},
			{ERim3DAction::NextGrenade, TEXT("NextGrenade"), TEXT("Next kind of grenade, while holding one"), TEXT("Fighting"), EKeys::R},
			{ERim3DAction::Attack, TEXT("Attack"), TEXT("Shoot / swing (hold for a heavy swing)"), TEXT("Fighting"), EKeys::LeftMouseButton},
			{ERim3DAction::AimBlock, TEXT("AimBlock"), TEXT("Aim / block (hold)"), TEXT("Fighting"), EKeys::RightMouseButton},
			{ERim3DAction::Parry, TEXT("Parry"), TEXT("Parry (just before a blow lands; right mouse does it too without a shield)"), TEXT("Fighting"), EKeys::ThumbMouseButton},
			{ERim3DAction::Thrust, TEXT("Thrust"), TEXT("Thrust (melee weapon)"), TEXT("Fighting"), EKeys::MiddleMouseButton},
			{ERim3DAction::FocusNextTarget, TEXT("FocusNextTarget"), TEXT("Focus the next enemy"), TEXT("Fighting"), EKeys::Tab},
			{ERim3DAction::EndFocus, TEXT("EndFocus"), TEXT("Lock on / let go"), TEXT("Fighting"), EKeys::V},
			{ERim3DAction::UsePower, TEXT("UsePower"), TEXT("Use the chosen resonance power at the crosshair"), TEXT("Fighting"), EKeys::LeftAlt},
			{ERim3DAction::NextPower, TEXT("NextPower"), TEXT("Next resonance power"), TEXT("Fighting"), EKeys::Comma},
			{ERim3DAction::ActionSlot1, TEXT("ActionSlot1"), TEXT("Action bar slot 1"), KeyBindBarGroup, EKeys::One},
			{ERim3DAction::ActionSlot2, TEXT("ActionSlot2"), TEXT("Action bar slot 2"), KeyBindBarGroup, EKeys::Two},
			{ERim3DAction::ActionSlot3, TEXT("ActionSlot3"), TEXT("Action bar slot 3"), KeyBindBarGroup, EKeys::Three},
			{ERim3DAction::ActionSlot4, TEXT("ActionSlot4"), TEXT("Action bar slot 4"), KeyBindBarGroup, EKeys::Four},
			{ERim3DAction::ActionSlot5, TEXT("ActionSlot5"), TEXT("Action bar slot 5"), KeyBindBarGroup, EKeys::Five},
			{ERim3DAction::ActionSlot6, TEXT("ActionSlot6"), TEXT("Action bar slot 6"), KeyBindBarGroup, EKeys::Six},
			{ERim3DAction::ActionSlot7, TEXT("ActionSlot7"), TEXT("Action bar slot 7"), KeyBindBarGroup, EKeys::Seven},
			{ERim3DAction::ActionSlot8, TEXT("ActionSlot8"), TEXT("Action bar slot 8"), KeyBindBarGroup, EKeys::Eight},
			{ERim3DAction::ActionSlot9, TEXT("ActionSlot9"), TEXT("Action bar slot 9"), KeyBindBarGroup, EKeys::Nine},
			{ERim3DAction::ActionSlot10, TEXT("ActionSlot10"), TEXT("Action bar slot 10"), KeyBindBarGroup, EKeys::Zero},
			{ERim3DAction::ActionSlot11, TEXT("ActionSlot11"), TEXT("Action bar slot 11"), KeyBindBarGroup, EKeys::Hyphen},
			{ERim3DAction::ActionSlot12, TEXT("ActionSlot12"), TEXT("Action bar slot 12"), KeyBindBarGroup, EKeys::Equals},
			{ERim3DAction::ActionSlot13, TEXT("ActionSlot13"), TEXT("Action bar slot 13"), KeyBindBarGroup, EKeys::LeftBracket},
			{ERim3DAction::ActionSlot14, TEXT("ActionSlot14"), TEXT("Action bar slot 14"), KeyBindBarGroup, EKeys::RightBracket},
			{ERim3DAction::ActionSlot15, TEXT("ActionSlot15"), TEXT("Action bar slot 15"), KeyBindBarGroup, EKeys::Slash},
			{ERim3DAction::ActionSlot16, TEXT("ActionSlot16"), TEXT("Action bar slot 16"), KeyBindBarGroup, EKeys::Apostrophe},
			{ERim3DAction::ActionSlot17, TEXT("ActionSlot17"), TEXT("Action bar slot 17"), KeyBindBarGroup, EKeys::BackSpace},
			{ERim3DAction::ActionSlot18, TEXT("ActionSlot18"), TEXT("Action bar slot 18"), KeyBindBarGroup, EKeys::Delete},
			{ERim3DAction::ActionSlot19, TEXT("ActionSlot19"), TEXT("Action bar slot 19"), KeyBindBarGroup, EKeys::End},
			{ERim3DAction::ActionSlot20, TEXT("ActionSlot20"), TEXT("Action bar slot 20"), KeyBindBarGroup, EKeys::NumPadFour},
			{ERim3DAction::ActionSlot21, TEXT("ActionSlot21"), TEXT("Action bar slot 21"), KeyBindBarGroup, EKeys::NumPadFive},
			{ERim3DAction::ActionSlot22, TEXT("ActionSlot22"), TEXT("Action bar slot 22"), KeyBindBarGroup, EKeys::NumPadSix},
			{ERim3DAction::ActionSlot23, TEXT("ActionSlot23"), TEXT("Action bar slot 23"), KeyBindBarGroup, EKeys::NumPadSeven},
			{ERim3DAction::ActionSlot24, TEXT("ActionSlot24"), TEXT("Action bar slot 24"), KeyBindBarGroup, EKeys::NumPadEight},
			{ERim3DAction::ActionSlot25, TEXT("ActionSlot25"), TEXT("Action bar slot 25"), KeyBindBarGroup, EKeys::NumPadNine},
			{ERim3DAction::ActionSlot26, TEXT("ActionSlot26"), TEXT("Action bar slot 26"), KeyBindBarGroup, EKeys::NumPadOne},
			{ERim3DAction::ActionSlot27, TEXT("ActionSlot27"), TEXT("Action bar slot 27"), KeyBindBarGroup, EKeys::NumPadTwo},
			{ERim3DAction::ActionSlot28, TEXT("ActionSlot28"), TEXT("Action bar slot 28"), KeyBindBarGroup, EKeys::NumPadThree},
			{ERim3DAction::ActionSlot29, TEXT("ActionSlot29"), TEXT("Action bar slot 29"), KeyBindBarGroup, EKeys::NumPadZero},
			{ERim3DAction::ActionSlot30, TEXT("ActionSlot30"), TEXT("Action bar slot 30"), KeyBindBarGroup, EKeys::Decimal},
			{ERim3DAction::ActionSlot31, TEXT("ActionSlot31"), TEXT("Action bar slot 31"), KeyBindBarGroup, EKeys::Divide},
			{ERim3DAction::ActionSlot32, TEXT("ActionSlot32"), TEXT("Action bar slot 32"), KeyBindBarGroup, EKeys::Multiply},
			{ERim3DAction::ActionSlot33, TEXT("ActionSlot33"), TEXT("Action bar slot 33"), KeyBindBarGroup, EKeys::Subtract},
			{ERim3DAction::ActionSlot34, TEXT("ActionSlot34"), TEXT("Action bar slot 34"), KeyBindBarGroup, EKeys::Add},
			{ERim3DAction::ActionSlot35, TEXT("ActionSlot35"), TEXT("Action bar slot 35"), KeyBindBarGroup, EKeys::Pause},
			{ERim3DAction::ActionSlot36, TEXT("ActionSlot36"), TEXT("Action bar slot 36"), KeyBindBarGroup, EKeys::ScrollLock},
			{ERim3DAction::PowersWindow, TEXT("PowersWindow"), TEXT("Powers and machines"), TEXT("Other"), EKeys::Insert},
			{ERim3DAction::ToggleView, TEXT("FirstPerson"), TEXT("First person on or off"), TEXT("Other"), EKeys::CapsLock},
			{ERim3DAction::CallMount, TEXT("CallMount"), TEXT("Call your horse, raptor or motorcycle, or send it away (hold to choose)"), TEXT("Other"), EKeys::Period},
			{ERim3DAction::SleepHere, TEXT("SleepHere"), TEXT("Sleep here"), TEXT("Other"), EKeys::N},
			{ERim3DAction::Unstuck, TEXT("Unstuck"), TEXT("Unstuck (stand still 5 s)"), TEXT("Other"), EKeys::F12},
			{ERim3DAction::Inventory, TEXT("Inventory"), TEXT("Inventory"), TEXT("Other"), EKeys::I},
			{ERim3DAction::CharacterProfile, TEXT("CharacterProfile"), TEXT("Your character: gear, health, skills, talents (pauses)"), TEXT("Other"), EKeys::Enter},
			{ERim3DAction::Party, TEXT("Party"), TEXT("Party: the selected people (or the one you look at) join or leave; nobody selected: its window. With Shift: come to me / own work"), TEXT("Other"), EKeys::P},
			{ERim3DAction::BuildMode, TEXT("BuildMode"), TEXT("Build"), TEXT("Other"), EKeys::B},
			{ERim3DAction::EventsWindow, TEXT("EventsWindow"), TEXT("Events: the narrator, what raids scale to, recent events"), TEXT("Other"), EKeys::L},
			{ERim3DAction::SwitchMode, TEXT("SwitchMode"), TEXT("Overseer view and back"), TEXT("View"), EKeys::O},
			{ERim3DAction::FlyMode, TEXT("FlyMode"), TEXT("Fly anywhere, through everything (on / off)"), TEXT("View"), EKeys::F4},
			{ERim3DAction::ToggleRoofs, TEXT("ToggleRoofs"), TEXT("Colony view: roofs on, or off to see inside (Page Up and Page Down pick the storey)"), TEXT("View"), EKeys::Backslash},
			{ERim3DAction::ToggleResources, TEXT("ToggleResources"), TEXT("Resource outlines in the overseer view: ore and geysers blue, things to grab red, gear yellow (show / hide)"), TEXT("View"), EKeys::U},
			{ERim3DAction::QuestList, TEXT("QuestList"), TEXT("Quest list on the right side (show / hide)"), TEXT("View"), EKeys::Semicolon},
			{ERim3DAction::FreeHandToggle, TEXT("FreeHandToggle"), TEXT("Free hand mode (on / off)"), TEXT("Free hand"), EKeys::J},
			{ERim3DAction::FreeHandGrip, TEXT("FreeHandGrip"), TEXT("Grip (hold)"), TEXT("Free hand"), EKeys::LeftMouseButton},
			{ERim3DAction::FreeHandLook, TEXT("FreeHandLook"), TEXT("Look around (hold)"), TEXT("Free hand"), EKeys::RightMouseButton},
			{ERim3DAction::FreeHandReachOut, TEXT("FreeHandReachOut"), TEXT("Reach further"), TEXT("Free hand"), EKeys::MouseScrollUp},
			{ERim3DAction::FreeHandReachIn, TEXT("FreeHandReachIn"), TEXT("Reach closer"), TEXT("Free hand"), EKeys::MouseScrollDown},
		};
		return Rows;
	}

	const FKeyBindRow* KeyBindFind(ERim3DAction Action)
	{
		for (const FKeyBindRow& Row : KeyBindRows())
		{
			if (Row.Action == Action)
			{
				return &Row;
			}
		}
		return nullptr;
	}

	bool KeyBindIsSlot(ERim3DAction Action) { return Action >= ERim3DAction::ActionSlot1 && Action <= ERim3DAction::ActionSlot36; }

	/** Its key is read while walking about, so one that the action bar has as well would do two things at once. */
	bool KeyBindOnFoot(const FKeyBindRow& Row)
	{
		return FCString::Strcmp(Row.Group, TEXT("Riding")) != 0 && FCString::Strcmp(Row.Group, TEXT("Free hand")) != 0 &&
			Row.Action != ERim3DAction::ToggleRoofs && Row.Action != ERim3DAction::ToggleResources;
	}

	TMap<ERim3DAction, FKey>& KeyBindCurrent()
	{
		static TMap<ERim3DAction, FKey> Current;
		static bool bLoaded = false;
		if (!bLoaded && GConfig)
		{
			bLoaded = true;
			for (const FKeyBindRow& Row : KeyBindRows())
			{
				FString Saved;
				if (GConfig->GetString(KeyBindSection, Row.Id, Saved, GGameUserSettingsIni) && !Saved.IsEmpty())
				{
					const FKey Key(*Saved);
					if (Key.IsValid())
					{
						Current.Add(Row.Action, Key);
					}
				}
			}
			// sneed 2026-11-28: the mouse wheel click rolls and T locks on (they were the other way round). A Reset all
			// saved the old pair; that pair goes back to the new defaults, any other choice is kept.
			const FKey* OldRoll = Current.Find(ERim3DAction::RollDash);
			const FKey* OldFocus = Current.Find(ERim3DAction::EndFocus);
			if (OldRoll && OldFocus && *OldRoll == EKeys::T && *OldFocus == EKeys::MiddleMouseButton)
			{
				Current.Remove(ERim3DAction::RollDash);
				Current.Remove(ERim3DAction::EndFocus);
				GConfig->RemoveKey(KeyBindSection, TEXT("RollDash"), GGameUserSettingsIni);
				GConfig->RemoveKey(KeyBindSection, TEXT("EndFocus"), GGameUserSettingsIni);
				GConfig->Flush(false, GGameUserSettingsIni);
			}
			// sneed 2026-11-29 (docs/design/gait.md): Space dives, T jumps, V locks on (the wheel click is the thrust). A
			// key still saved on its old default goes to the new default; any other choice is kept.
			const struct
			{
				ERim3DAction Action;
				const TCHAR* Id;
				FKey Old;
			} KeyBindMoved[] = {
				{ERim3DAction::CharacterProfile, TEXT("CharacterProfile"), EKeys::P},  // sneed 2027-01-01: P is the party
				{ERim3DAction::Rescue, TEXT("Rescue"), EKeys::U},
				{ERim3DAction::PowersWindow, TEXT("PowersWindow"), EKeys::CapsLock},  // sneed 2026-12-27: Caps Lock is first person
				{ERim3DAction::Rescue, TEXT("Rescue"), EKeys::R},  // sneed 2026-12-15: R reloads, Y rescues and captures
				{ERim3DAction::Jump, TEXT("Jump"), EKeys::SpaceBar},
				{ERim3DAction::RollDash, TEXT("RollDash"), EKeys::MiddleMouseButton},
				{ERim3DAction::RollDash, TEXT("RollDash"), EKeys::T},
				{ERim3DAction::EndFocus, TEXT("EndFocus"), EKeys::T},
				{ERim3DAction::EndFocus, TEXT("EndFocus"), EKeys::MiddleMouseButton},
			};
			bool bKeyBindMovedAny = false;
			for (const auto& Moved : KeyBindMoved)
			{
				if (const FKey* Saved = Current.Find(Moved.Action); Saved && *Saved == Moved.Old)
				{
					Current.Remove(Moved.Action);
					GConfig->RemoveKey(KeyBindSection, Moved.Id, GGameUserSettingsIni);
					bKeyBindMovedAny = true;
				}
			}
			if (bKeyBindMovedAny)
			{
				GConfig->Flush(false, GGameUserSettingsIni);
			}
		}
		return Current;
	}

	// The Controls page waiting for a key: a Slate input processor sees the next key or mouse button before the game and
	// ImGui do, so any key can be bound (even one ImGui would eat).
	class FKeyBindCapture : public IInputProcessor
	{
	public:
		ERim3DAction Action = ERim3DAction::Count;
		bool bDone = false;

		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			Take(Event.GetKey());
			return true;
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			Take(Event.GetEffectingButton());
			return true;
		}

		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& Event, const FPointerEvent*) override
		{
			Take(Event.GetWheelDelta() >= 0.0f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown);
			return true;
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("Rim3DKeyCapture"); }

	private:
		void Take(const FKey& Key)
		{
			if (bDone)
			{
				return;
			}
			bDone = true;
			if (Key != EKeys::Escape && Action != ERim3DAction::Count)
			{
				Rim3DKeys::Set(Action, Key);
			}
		}
	};

	TSharedPtr<FKeyBindCapture> GKeyBindCapture;
	// Two frames of grace after a capture ends, so the key just bound doesn't also act in the game.
	uint64 GKeyBindCaptureEndFrame = 0;

	void KeyBindStopCapture()
	{
		if (GKeyBindCapture.IsValid() && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(GKeyBindCapture);
		}
		GKeyBindCapture.Reset();
		GKeyBindCaptureEndFrame = GFrameCounter;
	}

	void KeyBindStartCapture(ERim3DAction Action)
	{
		KeyBindStopCapture();
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}
		GKeyBindCapture = MakeShared<FKeyBindCapture>();
		GKeyBindCapture->Action = Action;
		FSlateApplication::Get().RegisterInputPreProcessor(GKeyBindCapture, 0);
	}

	void KeyBindStore(const FKeyBindRow& Row, const FKey& Key)
	{
		KeyBindCurrent().Add(Row.Action, Key);
		if (GConfig)
		{
			GConfig->SetString(KeyBindSection, Row.Id, *Key.GetFName().ToString(), GGameUserSettingsIni);
		}
	}

	bool KeyBindQuiet()
	{
		return GKeyBindCapture.IsValid() || GFrameCounter <= GKeyBindCaptureEndFrame + 2;
	}

	std::string KeyBindUtf8(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}
}

namespace
{
	// The build screen over the walking view (UProtagonistSubsystem::OpenBuildUi): the body's keys are off, B still closes it.
	bool bKeyBindGameBlocked = false;
	// The camera flies free of the body (UFlyModeSubsystem).
	bool bKeyBindFlying = false;

	TSet<int32> KeyBindSuppressed;

	bool KeyBindIsBlocked(ERim3DAction Action)
	{
		if (Action == ERim3DAction::FlyMode)
		{
			return false;
		}
		if (bKeyBindFlying)
		{
			return true;
		}
		if (KeyBindSuppressed.Contains(static_cast<int32>(Action)))
		{
			return true;
		}
		return bKeyBindGameBlocked && Action != ERim3DAction::BuildMode && Action != ERim3DAction::Inventory &&
			Action != ERim3DAction::EventsWindow && Action != ERim3DAction::CharacterProfile;  // (I and the profile key close the window that blocked them)
	}
}

namespace Rim3DKeys
{
	FKey GetDefault(ERim3DAction Action)
	{
		const FKeyBindRow* Row = KeyBindFind(Action);
		return Row ? Row->Default : EKeys::Invalid;
	}

	FKey Get(ERim3DAction Action)
	{
		if (const FKey* Bound = KeyBindCurrent().Find(Action))
		{
			return *Bound;
		}
		return GetDefault(Action);
	}

	void Set(ERim3DAction Action, const FKey& Key)
	{
		const FKeyBindRow* Row = KeyBindFind(Action);
		if (!Row || !Key.IsValid())
		{
			return;
		}
		const FKey Old = Get(Action);
		if (Old != Key && KeyBindOnFoot(*Row))
		{
			for (const FKeyBindRow& Other : KeyBindRows())
			{
				if (Other.Action != Action && (KeyBindIsSlot(Action) || KeyBindIsSlot(Other.Action)) && KeyBindOnFoot(Other) && Get(Other.Action) == Key)
				{
					KeyBindStore(Other, Old);
				}
			}
		}
		KeyBindStore(*Row, Key);
		if (GConfig)
		{
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	void ResetAll()
	{
		for (const FKeyBindRow& Row : KeyBindRows())
		{
			KeyBindStore(Row, Row.Default);
		}
		if (GConfig)
		{
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	FString GetDisplayName(ERim3DAction Action)
	{
		const FKeyBindRow* Row = KeyBindFind(Action);
		return Row ? FString(Row->Name) : FString();
	}

	FString GetKeyLabel(ERim3DAction Action)
	{
		return Get(Action).GetDisplayName().ToString();
	}

	bool IsDown(const APlayerController* PC, ERim3DAction Action)
	{
		return PC && !GKeyBindCapture.IsValid() && !KeyBindIsBlocked(Action) && PC->IsInputKeyDown(Get(Action));
	}

	bool WasPressed(const APlayerController* PC, ERim3DAction Action)
	{
		return PC && !KeyBindQuiet() && !KeyBindIsBlocked(Action) && PC->WasInputKeyJustPressed(Get(Action));
	}

	bool WasReleased(const APlayerController* PC, ERim3DAction Action)
	{
		return PC && PC->WasInputKeyJustReleased(Get(Action));
	}

	void SetSuppressed(ERim3DAction Action, bool bSuppressed)
	{
		if (bSuppressed)
		{
			KeyBindSuppressed.Add(static_cast<int32>(Action));
		}
		else
		{
			KeyBindSuppressed.Remove(static_cast<int32>(Action));
		}
	}

	void SetGameKeysBlocked(bool bBlocked)
	{
		bKeyBindGameBlocked = bBlocked;
	}

	bool AreGameKeysBlocked()
	{
		return bKeyBindGameBlocked || bKeyBindFlying;
	}

	void SetFlying(bool bFlying)
	{
		bKeyBindFlying = bFlying;
	}

	bool IsLockOnFocusEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("LockOnFocus"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetLockOnFocusEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("LockOnFocus"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsAutoFocusAttackerEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("AutoFocusAttacker"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetAutoFocusAttackerEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("AutoFocusAttacker"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsSwingWhereClickedEnabled()
	{
		bool bEnabled = false;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("SwingWhereClicked"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetSwingWhereClickedEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("SwingWhereClicked"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	int32 GetSwingMove()
	{
		int32 Mode = 0;
		if (GConfig)
		{
			GConfig->GetInt(KeyBindSection, TEXT("MoveWhileAttacking"), Mode, GGameUserSettingsIni);
		}
		return FMath::Clamp(Mode, 0, 2);
	}

	void SetSwingMove(int32 Mode)
	{
		if (GConfig)
		{
			GConfig->SetInt(KeyBindSection, TEXT("MoveWhileAttacking"), FMath::Clamp(Mode, 0, 2), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsShotSlowEnabled()
	{
		bool bEnabled = false;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("ShootingSlowsYou"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetShotSlowEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("ShootingSlowsYou"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	float GetShotSlowShare()
	{
		float Value = 0.75f;
		if (GConfig)
		{
			GConfig->GetFloat(KeyBindSection, TEXT("ShootingSlowShare"), Value, GGameUserSettingsIni);
		}
		return FMath::Clamp(Value, 0.1f, 0.95f);
	}

	void SetShotSlowShare(float Share)
	{
		if (GConfig)
		{
			GConfig->SetFloat(KeyBindSection, TEXT("ShootingSlowShare"), FMath::Clamp(Share, 0.1f, 0.95f), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	float GetShotSlowSeconds()
	{
		float Value = 0.4f;
		if (GConfig)
		{
			GConfig->GetFloat(KeyBindSection, TEXT("ShootingSlowSeconds"), Value, GGameUserSettingsIni);
		}
		return FMath::Clamp(Value, 0.1f, 2.0f);
	}

	void SetShotSlowSeconds(float Seconds)
	{
		if (GConfig)
		{
			GConfig->SetFloat(KeyBindSection, TEXT("ShootingSlowSeconds"), FMath::Clamp(Seconds, 0.1f, 2.0f), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsParryEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("Parrying"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetParryEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("Parrying"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsHitStopEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("HitStop"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetHitStopEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("HitStop"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	float GetHitStopStrength()
	{
		float Strength = 1.0f;
		if (GConfig)
		{
			GConfig->GetFloat(KeyBindSection, TEXT("HitStopStrength"), Strength, GGameUserSettingsIni);
		}
		return FMath::Clamp(Strength, 0.25f, 2.0f);
	}

	void SetHitStopStrength(float Strength)
	{
		if (GConfig)
		{
			GConfig->SetFloat(KeyBindSection, TEXT("HitStopStrength"), FMath::Clamp(Strength, 0.25f, 2.0f), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsLateJumpEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("LateJump"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetLateJumpEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("LateJump"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsRecoveryTurnLockEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("RecoveryTurnLock"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetRecoveryTurnLockEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("RecoveryTurnLock"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	// sneed 2026-11-29: with a gun in hand the lock-on keeps its target but leaves the camera free, unless this is on.
	bool IsRangedFocusCameraEnabled()
	{
		bool bEnabled = false;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("RangedFocusCamera"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetRangedFocusCameraEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("RangedFocusCamera"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	// sneed 2026-12-07: "hide the point on centre of vision when I am controlling a pawn ... the dot should only show when I am
	// wielding / aiming a ranged weapon". This puts it back always.
	bool IsAlwaysCrosshairEnabled()
	{
		bool bEnabled = false;
		if (GConfig)
		{
			GConfig->GetBool(KeyBindSection, TEXT("AlwaysCrosshair"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetAlwaysCrosshairEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, TEXT("AlwaysCrosshair"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	// sneed 2026-12-08: "set an option in menu settings to hide holstered weapons (on your character) and for other pawns as a
	// separate option, not on by default". Read once, then kept (asked every frame for every pawn).
	static int32 GHideOwnHolstered = -1;
	static int32 GHideOthersHolstered = -1;

	static bool KeyBindCachedBool(int32& Cache, const TCHAR* Key)
	{
		if (Cache < 0)
		{
			bool bEnabled = false;
			if (GConfig)
			{
				GConfig->GetBool(KeyBindSection, Key, bEnabled, GGameUserSettingsIni);
			}
			Cache = bEnabled ? 1 : 0;
		}
		return Cache != 0;
	}

	static void KeyBindSetCachedBool(int32& Cache, const TCHAR* Key, bool bEnabled)
	{
		Cache = bEnabled ? 1 : 0;
		if (GConfig)
		{
			GConfig->SetBool(KeyBindSection, Key, bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	bool IsHideOwnHolsteredEnabled()
	{
		return KeyBindCachedBool(GHideOwnHolstered, TEXT("HideOwnHolstered"));
	}

	void SetHideOwnHolsteredEnabled(bool bEnabled)
	{
		KeyBindSetCachedBool(GHideOwnHolstered, TEXT("HideOwnHolstered"), bEnabled);
	}

	bool IsHideOthersHolsteredEnabled()
	{
		return KeyBindCachedBool(GHideOthersHolstered, TEXT("HideOthersHolstered"));
	}

	void SetHideOthersHolsteredEnabled(bool bEnabled)
	{
		KeyBindSetCachedBool(GHideOthersHolstered, TEXT("HideOthersHolstered"), bEnabled);
	}

	bool IsCapturing()
	{
		return GKeyBindCapture.IsValid();
	}

	void DrawKeyButton(ERim3DAction Action, float Scale)
	{
		if (GKeyBindCapture.IsValid() && GKeyBindCapture->bDone)
		{
			KeyBindStopCapture();
		}
		const FKeyBindRow* Row = KeyBindFind(Action);
		if (!Row)
		{
			return;
		}
		const bool bWaiting = GKeyBindCapture.IsValid() && GKeyBindCapture->Action == Action;
		const FString Label = (bWaiting ? FString(TEXT("press a key...")) : GetKeyLabel(Action)) + TEXT("##") + Row->Id;
		if (ImGui::Button(KeyBindUtf8(Label).c_str(), ImVec2(160.0f * Scale, 0.0f)) && !GKeyBindCapture.IsValid())
		{
			KeyBindStartCapture(Action);
		}
		if (Get(Action) != Row->Default && ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("Default: %s", KeyBindUtf8(Row->Default.GetDisplayName().ToString()).c_str());
		}
	}

	void DrawControlsPage(float Scale)
	{
		if (GKeyBindCapture.IsValid() && GKeyBindCapture->bDone)
		{
			KeyBindStopCapture();
		}
		bool bLockOn = IsLockOnFocusEnabled();
		if (ImGui::Checkbox("Lock-on focus (face and aim at the enemy you focus)", &bLockOn))
		{
			SetLockOnFocusEnabled(bLockOn);
		}
		bool bAutoFocus = IsAutoFocusAttackerEnabled();
		if (ImGui::Checkbox("Automatic lock-on: the camera grabs an enemy who comes at you in melee (off: you only lock on with the key)", &bAutoFocus))
		{
			SetAutoFocusAttackerEnabled(bAutoFocus);
		}
		bool bSwingClick = IsSwingWhereClickedEnabled();
		if (ImGui::Checkbox("Swing where you click: melee goes to the crosshair, even while you run another way (off: the way you face)", &bSwingClick))
		{
			SetSwingWhereClickedEnabled(bSwingClick);
		}
		const int32 SwingMove = GetSwingMove();
		ImGui::TextUnformatted("Move while attacking (melee weapons):");
		const char* const MoveNames[] = {"Off", "Slow", "Free"};
		const char* const MoveTips[] = {"The attack's own steps carry you, the keys wait.",
			"Slow steps while you wind up, feet planted for the blow, then slowly out of it. Light weapons more, heavy ones hardly.",
			"Your full pace right through the attack."};
		for (int32 Mode = 0; Mode < 3; ++Mode)
		{
			ImGui::SameLine();
			if (ImGui::RadioButton(MoveNames[Mode], SwingMove == Mode) && SwingMove != Mode)
			{
				SetSwingMove(Mode);
			}
			if (ImGui::IsItemHovered())
			{
				ImGui::SetTooltip("%s", MoveTips[Mode]);
			}
		}
		bool bShotSlow = IsShotSlowEnabled();
		if (ImGui::Checkbox("Shooting slows you down (guns and bows, first and third person)", &bShotSlow))
		{
			SetShotSlowEnabled(bShotSlow);
		}
		if (bShotSlow)
		{
			ImGui::Indent();
			ImGui::PushItemWidth(260.0f * Scale);
			int32 SlowPercent = FMath::RoundToInt32(GetShotSlowShare() * 100.0f);
			if (ImGui::SliderInt("How much slower than running", &SlowPercent, 10, 95, "%d%%"))
			{
				SetShotSlowShare(static_cast<float>(SlowPercent) / 100.0f);
			}
			float SlowSeconds = GetShotSlowSeconds();
			if (ImGui::SliderFloat("Full speed comes back after the last shot", &SlowSeconds, 0.1f, 2.0f, "%.1f seconds"))
			{
				SetShotSlowSeconds(SlowSeconds);
			}
			ImGui::PopItemWidth();
			ImGui::Unindent();
		}
		bool bTurnLock = IsRecoveryTurnLockEnabled();
		if (ImGui::Checkbox("Commit to attacks: locked on, no turning from the hit until the attack's recovery ends (you and enemies)", &bTurnLock))
		{
			SetRecoveryTurnLockEnabled(bTurnLock);
		}
		bool bParry = IsParryEnabled();
		if (ImGui::Checkbox("Parrying: a press just before a blow lands turns it aside with your melee weapon (you and enemies)", &bParry))
		{
			SetParryEnabled(bParry);
		}
		bool bHitStop = IsHitStopEnabled();
		if (ImGui::Checkbox("Hitstop: both fighters freeze for an instant on a heavy melee hit (you, enemies, and others fighting near you)", &bHitStop))
		{
			SetHitStopEnabled(bHitStop);
		}
		if (bHitStop)
		{
			ImGui::Indent();
			ImGui::PushItemWidth(260.0f * Scale);
			int32 StopPercent = FMath::RoundToInt32(GetHitStopStrength() * 100.0f);
			if (ImGui::SliderInt("How long they freeze (100% is about .06 seconds for a two-handed sword)", &StopPercent, 25, 200, "%d%%"))
			{
				SetHitStopStrength(static_cast<float>(StopPercent) / 100.0f);
			}
			ImGui::PopItemWidth();
			ImGui::Unindent();
		}
		bool bLateJump = IsLateJumpEnabled();
		if (ImGui::Checkbox("Late jump: the jump key still works for a tenth of a second after you run off an edge", &bLateJump))
		{
			SetLateJumpEnabled(bLateJump);
		}
		bool bRangedCamera = IsRangedFocusCameraEnabled();
		if (ImGui::Checkbox("Lock the camera on your focus with a gun in hand too (melee and fists always do)", &bRangedCamera))
		{
			SetRangedFocusCameraEnabled(bRangedCamera);
		}
		bool bAlwaysDot = IsAlwaysCrosshairEnabled();
		if (ImGui::Checkbox("Show the centre dot without a ranged weapon too (off: only with a gun or bow in hand)", &bAlwaysDot))
		{
			SetAlwaysCrosshairEnabled(bAlwaysDot);
		}
		bool bHideOwn = IsHideOwnHolsteredEnabled();
		if (ImGui::Checkbox("Hide your own holstered weapons (the ones on your back and hips, not the one in your hands)", &bHideOwn))
		{
			SetHideOwnHolsteredEnabled(bHideOwn);
		}
		bool bHideOthers = IsHideOthersHolsteredEnabled();
		if (ImGui::Checkbox("Hide everyone else's holstered weapons", &bHideOthers))
		{
			SetHideOthersHolsteredEnabled(bHideOthers);
		}
		ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Click a key, then press the new one. Esc cancels.");
		FString LastGroup;
		if (ImGui::BeginTable("##Rim3DKeys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
		{
			ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 300.0f * Scale);
			ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 170.0f * Scale);
			for (const FKeyBindRow& Row : KeyBindRows())
			{
				if (KeyBindIsSlot(Row.Action))
				{
					continue;  // on the action bar's own list, with what sits in them
				}
				if (LastGroup != Row.Group)
				{
					LastGroup = Row.Group;
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextColored(ImVec4(0.9f, 0.85f, 0.6f, 1.0f), "%s", KeyBindUtf8(LastGroup).c_str());
				}
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ImGui::TextUnformatted(KeyBindUtf8(Row.Name).c_str());
				ImGui::TableSetColumnIndex(1);
				DrawKeyButton(Row.Action, Scale);
			}
			ImGui::EndTable();
		}
		if (ImGui::Button("Reset all keys to default"))
		{
			ResetAll();
		}
	}
}
