#include "SmokeTestDuelRecord.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"

#include "FightSubsystem.h"
#include "KeyBindings.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FName DuelRecPelvis(TEXT("pelvis"));
	const FName DuelRecHead(TEXT("head"));
	const FName DuelRecHand(TEXT("hand_r"));
	const FName DuelRecFootL(TEXT("foot_l"));
	const FName DuelRecFootR(TEXT("foot_r"));

	FVector DuelRecBone(const ASimPawnActor* Actor, const FName& Bone)
	{
		const USkeletalMeshComponent* Body = Actor ? Actor->GetBody() : nullptr;
		return Body && Body->GetBoneIndex(Bone) != INDEX_NONE ? Body->GetBoneLocation(Bone) : FVector::ZeroVector;
	}

	FString DuelRecClip(const USimSubsystem& Bridge, const colony::ThingView* View)
	{
		if (!View || !View->motionClip.valid() || !Bridge.GetSim())
		{
			return TEXT("-");
		}
		const colony::MotionClip* Clip = Bridge.GetSim()->combat().motion().clip(View->motionClip);
		return Clip ? FString(UTF8_TO_TCHAR(Clip->name.c_str())) : FString(TEXT("?"));
	}

	int32 DuelRecPart(const colony::Sim& Sim, colony::DefId Def, const char* Label)
	{
		const std::vector<std::string> Labels = Sim.health().partLabels(Def);
		const auto Found = std::find(Labels.begin(), Labels.end(), std::string(Label));
		return Found != Labels.end() ? static_cast<int32>(Found - Labels.begin()) : -1;
	}

	FString DuelRecKind(const colony::ThingView* View)
	{
		return View && View->meleeKind < static_cast<uint8>(colony::SoulsAttack::Count)
			? FString(UTF8_TO_TCHAR(colony::soulsAttackName(static_cast<colony::SoulsAttack>(View->meleeKind))))
			: FString(TEXT("-"));
	}
}

namespace
{
	/** -DuelLunges: Label's weapons ("A" or "A+B") in the player's hands, no shield, the player and the opponent 5 m apart
	 *  facing each other, both still. Straight in the sim, between steps, as the duel's own setup is. */
	void LunArm(UWorld* World, USimSubsystem& Bridge, colony::Sim& Sim, colony::Entity Me, colony::Entity Foe, const FString& Label, TArray<FString>& Notes,
				bool bPack = false)
	{
		entt::registry& Reg = Sim.things().registry();
		if (!Reg.valid(Me) || !Reg.valid(Foe) || !Reg.all_of<colony::Position>(Me) || !Reg.all_of<colony::Position>(Foe))
		{
			return;
		}
		colony::Position& MeAt = Reg.get<colony::Position>(Me);
		const colony::CellPos Cell{static_cast<int>(MeAt.x), static_cast<int>(MeAt.y), MeAt.level};
		std::string Why;
		// The shield off and away; the weapons held now go too.
		if (const colony::Gear* Gear = Reg.try_get<colony::Gear>(Me))
		{
			const std::vector<colony::Entity> Worn = Gear->apparel;
			for (const colony::Entity Piece : Worn)
			{
				if (Sim.defs().get(Reg.get<colony::Thing>(Piece).def).defName().find("Shield") != std::string::npos)
				{
					Sim.apparel().takeOff(Me, Piece, Why);
				}
			}
		}
		if (colony::Gear* Gear = Reg.try_get<colony::Gear>(Me))
		{
			Gear->offhand = colony::kNoEntity;
			const std::vector<colony::Entity> Held = {Gear->weapon};
			for (const colony::Entity Item : Held)
			{
				if (Item != colony::kNoEntity)
				{
					Sim.combat().unequip(Me, Item);
				}
			}
		}
		TArray<FString> Defs;
		if (Label != TEXT("Fists"))
		{
			Label.ParseIntoArray(Defs, TEXT("+"));
		}
		for (int32 i = 0; i < Defs.Num(); ++i)
		{
			const colony::Entity Item = Sim.things().spawn(TCHAR_TO_UTF8(*Defs[i]), Cell);
			const bool bOk = Item != colony::kNoEntity && (i == 0 ? Sim.combat().equip(Me, Item, &Why) : Sim.combat().equipOffhand(Me, Item, Why));
			if (!bOk)
			{
				Notes.Add(FString::Printf(TEXT("duel lunges: could not arm %s: %s"), *Defs[i], UTF8_TO_TCHAR(Why.c_str())));
			}
		}
		// -DuelClips: a jump pack on the back (the arms keep out of it too), once.
		if (bPack)
		{
			bool bWorn = false;
			if (const colony::Gear* Gear = Reg.try_get<colony::Gear>(Me))
			{
				for (const colony::Entity Piece : Gear->apparel)
				{
					bWorn = bWorn || Sim.defs().get(Reg.get<colony::Thing>(Piece).def).defName() == "Apparel_PackJump";
				}
			}
			if (!bWorn)
			{
				const colony::Entity Pack = Sim.things().spawn("Apparel_PackJump", Cell);
				if (Pack == colony::kNoEntity || !Sim.apparel().putOn(Me, Pack, Why))
				{
					Notes.Add(FString::Printf(TEXT("duel clips: could not put on the jump pack: %s"), UTF8_TO_TCHAR(Why.c_str())));
				}
			}
		}
		// Set apart: you 5 m west of the opponent, both facing along the line.
		colony::Position& FoeAt = Reg.get<colony::Position>(Foe);
		MeAt.x = FoeAt.x - 5.0f;
		MeAt.y = FoeAt.y;
		for (const colony::Entity Who : {Me, Foe})
		{
			if (colony::Mover* Still = Reg.try_get<colony::Mover>(Who))
			{
				Still->path.clear();
				Still->vx = 0.0f;
				Still->vy = 0.0f;
			}
			if (colony::Posture* Facing = Reg.try_get<colony::Posture>(Who))
			{
				Facing->facingX = Who == Me ? 1.0f : -1.0f;
				Facing->facingY = 0.0f;
			}
		}
		if (UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>())
		{
			if (AProtagonistPawn* Body = Protagonist->GetBody())
			{
				Body->SetSimPosition(FVector2D(MeAt.x, MeAt.y));
			}
		}
		Notes.Add(FString::Printf(TEXT("duel lunges: armed %s"), *Label));
	}
}

FDuelRecorder::FDuelRecorder(const FString& InFolder, bool bInLunges, bool bInClips)
	: Folder(InFolder)
	, bLunges(bInLunges || bInClips)
	, bClips(bInClips)
{
	IFileManager::Get().DeleteDirectory(*Folder, false, true);
	IFileManager::Get().MakeDirectory(*Folder, true);
	CaptureHandle = UGameViewportClient::OnScreenshotCaptured().AddRaw(this, &FDuelRecorder::OnCaptured);

	const FKey Attack = Rim3DKeys::Get(ERim3DAction::Attack);
	const FKey Guard = Rim3DKeys::Get(ERim3DAction::AimBlock);
	const FKey Sprint = Rim3DKeys::Get(ERim3DAction::Sprint);
	const FKey Forward = Rim3DKeys::Get(ERim3DAction::MoveForward);
	const FKey Back = Rim3DKeys::Get(ERim3DAction::MoveBack);
	const FKey Jump = Rim3DKeys::Get(ERim3DAction::Jump);
	const FKey Roll = Rim3DKeys::Get(ERim3DAction::RollDash);
	const FKey Lock = Rim3DKeys::Get(ERim3DAction::EndFocus);
	const auto Add = [this](float At, EOp Op, const FKey& Key = FKey(), float Arg = 0.0f, const TCHAR* Text = TEXT(""))
	{
		Steps.Add({At, Op, Key, Arg, FString(Text)});
	};
	if (bClips)
	{
		// Each weapon kind with the jump pack on: walk in, a light combo, a strong attack (a tap: the movesets have no
		// charge), set apart again and a thrust walking in.
		const TCHAR* Sets[] = {TEXT("Melee_Zeushammer"), TEXT("Melee_Longsword"), TEXT("Melee_Gladius"), TEXT("Melee_Mace"), TEXT("Melee_Gladius+Melee_Mace")};
		float T = 0.3f;
		for (const TCHAR* Set : Sets)
		{
			Steps.Add({T, EOp::Arm, FKey(), 1.0f, FString(Set)});
			Add(T + 0.05f, EOp::HealFoe);
			Add(T + 0.5f, EOp::Approach, FKey(), 1.9f);
			Steps.Add({T + 3.0f, EOp::Mark, FKey(), 0.0f, FString::Printf(TEXT("%s_light"), Set)});
			Add(T + 3.0f, EOp::Tap, Attack, 0.08f);
			Add(T + 3.35f, EOp::Tap, Attack, 0.08f);
			// Tick presses a third time once the second blow is actually playing.
			Add(T + 7.5f, EOp::HealFoe);
			Steps.Add({T + 7.6f, EOp::Mark, FKey(), 0.0f, FString::Printf(TEXT("%s_strong"), Set)});
			Add(T + 7.6f, EOp::Tap, Attack, 0.35f);
			Steps.Add({T + 11.0f, EOp::Arm, FKey(), 1.0f, FString(Set)});
			Add(T + 11.05f, EOp::HealFoe);
			Steps.Add({T + 12.0f, EOp::Mark, FKey(), 0.0f, FString::Printf(TEXT("%s_thrust"), Set)});
			FStep In{T + 12.0f, EOp::ThrustAt, FKey(), 3.6f, FString()};
			In.Hold = 0.0f;
			Steps.Add(In);
			T += 17.0f;
		}
		Add(T, EOp::Mark, FKey(), 0.0f, TEXT("end"));
		Add(T + 0.1f, EOp::Mark, FKey(), 0.0f, TEXT("end"));
	}
	else if (bLunges)
	{
		// Each weapon kind: armed and set apart, a thrust from standing 3 m off, held still 3 s; set apart again, a thrust
		// walking in, walking on 1 s, held still 3 s.
		const TCHAR* Sets[] = {TEXT("Melee_Gladius"), TEXT("Melee_Mace"), TEXT("Melee_Longsword"), TEXT("Melee_Zeushammer"),
			TEXT("Melee_Spear"), TEXT("Fists"), TEXT("Melee_Gladius+Melee_Mace")};
		float T = 0.3f;
		for (const TCHAR* Set : Sets)
		{
			for (int32 Walk = 0; Walk < 2; ++Walk)
			{
				Steps.Add({T, EOp::Arm, FKey(), 0.0f, FString(Set)});
				Add(T + 0.05f, EOp::HealFoe);
				Steps.Add({T + 1.0f, EOp::Mark, FKey(), 0.0f, FString::Printf(TEXT("%s_%s"), Set, Walk ? TEXT("walking") : TEXT("standing"))});
				FStep In{T + 1.0f, EOp::ThrustAt, FKey(), Walk ? 3.6f : 4.9f, FString()};
				In.Hold = Walk ? 3.0f : 0.0f;  // walking on through the recovery: the walk cancels it past its cancel point
				Steps.Add(In);
				T += 6.5f;
			}
		}
		Add(T, EOp::Mark, FKey(), 0.0f, TEXT("end"));
		Add(T + 0.1f, EOp::Mark, FKey(), 0.0f, TEXT("end"));
	}
	else
	{
	Add(0.2f, EOp::Mark, FKey(), 0.0f, TEXT("lock_on"));
	Add(0.3f, EOp::Tap, Lock, 0.1f);
	Add(0.6f, EOp::Mark, FKey(), 0.0f, TEXT("walk_in"));
	Add(0.6f, EOp::Approach, FKey(), 1.9f);
	Add(3.6f, EOp::Mark, FKey(), 0.0f, TEXT("light_combo"));
	Add(3.6f, EOp::Tap, Attack, 0.08f);
	Add(3.95f, EOp::Tap, Attack, 0.08f);
	Add(4.3f, EOp::Tap, Attack, 0.08f);
	Add(6.0f, EOp::Mark, FKey(), 0.0f, TEXT("guard"));
	Add(6.0f, EOp::Down, Guard);
	Add(9.0f, EOp::Up, Guard);
	Add(9.2f, EOp::HealFoe);
	Add(9.4f, EOp::Mark, FKey(), 0.0f, TEXT("charged_heavy"));
	Add(9.4f, EOp::Down, Attack);
	Add(10.9f, EOp::Up, Attack);
	Add(12.5f, EOp::Mark, FKey(), 0.0f, TEXT("tapped_heavy"));
	Add(12.5f, EOp::Tap, Attack, 0.35f);
	Add(14.5f, EOp::Mark, FKey(), 0.0f, TEXT("back_off"));
	Add(14.5f, EOp::Tap, Back, 1.6f);
	Add(16.3f, EOp::Mark, FKey(), 0.0f, TEXT("running_attack"));
	Add(16.3f, EOp::RunAt, FKey(), 2.6f);
	Add(18.5f, EOp::Tap, Back, 1.6f);
	Add(20.3f, EOp::Mark, FKey(), 0.0f, TEXT("running_heavy"));
	{
		FStep Run{20.3f, EOp::RunAt, FKey(), 3.0f, FString()};
		Run.Hold = 0.45f;
		Steps.Add(Run);
	}
	Add(22.8f, EOp::HealFoe);
	Add(23.0f, EOp::Approach, FKey(), 2.2f);
	Add(24.5f, EOp::Mark, FKey(), 0.0f, TEXT("jump_attack"));
	Add(24.5f, EOp::Tap, Jump, 0.1f);
	Add(24.75f, EOp::Tap, Attack, 0.08f);
	Add(27.0f, EOp::Mark, FKey(), 0.0f, TEXT("jump_heavy"));
	Add(27.0f, EOp::Tap, Jump, 0.1f);
	Add(27.2f, EOp::Tap, Attack, 0.5f);
	Add(29.5f, EOp::Mark, FKey(), 0.0f, TEXT("roll"));
	Add(29.5f, EOp::Tap, Roll, 0.1f);
	Add(31.0f, EOp::Approach, FKey(), 1.4f);
	Add(32.0f, EOp::Mark, FKey(), 0.0f, TEXT("impale"));
	Add(32.0f, EOp::BreakPoise);
	Add(32.15f, EOp::Tap, Attack, 0.08f);
	Add(35.0f, EOp::HealFoe);
	Add(35.5f, EOp::Mark, FKey(), 0.0f, TEXT("down_foe"));
	Add(35.5f, EOp::DownFoe);
	Add(40.0f, EOp::Mark, FKey(), 0.0f, TEXT("finisher_hack"));
	Add(40.0f, EOp::Approach, FKey(), 1.1f);
	Add(41.2f, EOp::Tap, Attack, 0.08f);
	Add(43.5f, EOp::Mark, FKey(), 0.0f, TEXT("wear_torso"));
	Add(43.5f, EOp::WearTorso);
	Add(48.3f, EOp::Mark, FKey(), 0.0f, TEXT("finisher_impale"));
	Add(48.3f, EOp::Approach, FKey(), 1.0f);
	Add(49.1f, EOp::Tap, Attack, 0.08f);
	Add(52.5f, EOp::Mark, FKey(), 0.0f, TEXT("corpse"));
	Add(52.5f, EOp::Tap, Attack, 0.08f);
	Add(54.1f, EOp::Tap, Attack, 0.08f);
	Add(56.5f, EOp::Mark, FKey(), 0.0f, TEXT("end"));
	}
	Lines.Add(TEXT("frame,t,step,label,me_x,me_y,me_z,me_pel_x,me_pel_y,me_pel_z,me_head_x,me_head_y,me_head_z,me_hand_x,me_hand_y,me_hand_z,")
		TEXT("me_footl_z,me_footr_z,me_clip,me_kind,me_phase,me_sim_x,me_sim_y,me_jump_h,foe_pel_x,foe_pel_y,foe_pel_z,foe_clip,foe_kind,foe_phase,")
		TEXT("foe_downed,foe_dead,foe_stunned,cam_x,cam_y,cam_z,cam_pitch,cam_yaw,keys,damage,")
		TEXT("apart,me_stamina,me_stun,me_after,me_open,me_buffered,me_mistimed,me_holding,me_roll,me_sprint,me_speed,me_left,foe_stamina,foe_after,foe_guard,me_local_x,me_local_y,foe_impale_kills,sim,")
		TEXT("me_footl_x,me_footl_y,me_footr_x,me_footr_y,me_handl_x,me_handl_y,me_handl_z,me_yaw,me_offhand,")
		TEXT("me_clips_played,me_clip_upper,me_free_feet,me_motion_time,me_setback_x,me_setback_y,")
		TEXT("body_anim_l,body_final_l,body_swivel_l,body_pushed_l,body_anim_r,body_final_r,body_swivel_r,body_pushed_r,")
		TEXT("plant_l_cm,plant_r_cm"));
}

bool FDuelRecorder::CheckPlants(TArray<FString>& Notes) const
{
	Notes.Add(FString::Printf(TEXT("duel plants: %d samples, worst %.1f cm %s"), PlantSamples, WorstSlide, *SlideWhere));
	// A full shoe sliding most of its length on level ground is a failure.
	Notes.Add(FString::Printf(TEXT("duel coverage: dual attack %d, third light %d"), bSawDual ? 1 : 0, bSawThird ? 1 : 0));
	return !bLunges || (PlantSamples > 0 && WorstSlide < 18.0 && bSawDual && (!bClips || bSawThird));
}

FDuelRecorder::~FDuelRecorder()
{
	UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
	if (USimSubsystem* Bridge = Hooked.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
		if (bEnabledDual && Bridge->GetSim())
		{
			const_cast<colony::Sim*>(Bridge->GetSim())->combat().setDualWieldAllowed(false);
		}
	}
	FFileHelper::SaveStringArrayToFile(Lines, *(Folder / TEXT("frames.csv")));
}

void FDuelRecorder::Press(UWorld* World, const FKey& Key, bool bDown)
{
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!PC || !Key.IsValid())
	{
		return;
	}
	// Into the player controller as a real key would come, so IsInputKeyDown / WasInputKeyJustPressed see it.
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.0f : 0.0f));
	if (bDown)
	{
		Held.Add(Key);
	}
	else
	{
		Held.Remove(Key);
	}
}

void FDuelRecorder::OnCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	if (!bOwnRequest)
	{
		// Someone else's screenshot (the smoke phase's own): written where it asked, as it would have been.
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);
		FFileHelper::SaveArrayToFile(Png, *FScreenshotRequest::GetFilename());
		return;
	}
	bOwnRequest = false;
	IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName(TEXT("ImageWrapper")));
	const TSharedPtr<IImageWrapper> Jpeg = Wrappers.CreateImageWrapper(EImageFormat::JPEG);
	if (Jpeg.IsValid() && Jpeg->SetRaw(Colors.GetData(), static_cast<int64>(Colors.Num()) * sizeof(FColor), Width, Height, ERGBFormat::BGRA, 8))
	{
		const TArray64<uint8>& Out = Jpeg->GetCompressed(88);
		FFileHelper::SaveArrayToFile(Out, *FString::Printf(TEXT("%s/f_%05d.jpg"), *Folder, CaptureIndex));
	}
}

void FDuelRecorder::OnSimEvent(const colony::Event& Event)
{
	const auto Who = [this](colony::Entity E) { return E == MeId ? TEXT("me") : (E == FoeId ? TEXT("foe") : TEXT("other")); };
	if (Event.type == colony::EventType::CommandFailed)
	{
		// Any refused order (the player's swings and moves are the ones this run sends).
		FString Why = UTF8_TO_TCHAR(Event.message.c_str());
		Why.ReplaceInline(TEXT(","), TEXT(";"));
		SimNotes += FString::Printf(TEXT("refused:%s | "), *Why);
	}
	else if (Event.type == colony::EventType::MeleeSwing && (Event.thing == MeId || Event.thing == FoeId))
	{
		SimNotes += FString::Printf(TEXT("swing:%s>%s | "), Who(Event.thing), Event.target == colony::kNoEntity ? TEXT("none") : Who(Event.target));
	}
	else if (Event.type == colony::EventType::MeleeHit && (Event.thing == MeId || Event.thing == FoeId))
	{
		FString What = UTF8_TO_TCHAR(Event.message.c_str());
		What.ReplaceInline(TEXT(","), TEXT(";"));
		SimNotes += FString::Printf(TEXT("%s:%s>%s %.0f | "), *What, Who(Event.thing), Who(Event.target), FMath::Max(Event.amount, Event.stopped));
	}
}

bool FDuelRecorder::Tick(UWorld* World, USimSubsystem& Bridge, colony::Entity Me, colony::Entity Foe, TArray<FString>& Notes)
{
	if (!World || !Bridge.GetSim())
	{
		return false;
	}
	colony::Sim& Sim = *const_cast<colony::Sim*>(Bridge.GetSim());
	MeId = Me;
	FoeId = Foe;
	if (!Hooked.IsValid())
	{
		Hooked = &Bridge;
		EventHandle = Bridge.OnSimEvent.AddRaw(this, &FDuelRecorder::OnSimEvent);
	}
	const float Delta = World->GetDeltaSeconds();
	Clock += Delta;
	const colony::ThingView* MeView = Me != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Me) : nullptr;
	const colony::ThingView* FoeView = Foe != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Foe) : nullptr;
	const float Apart = MeView && FoeView ? FVector2D::Distance(FVector2D(MeView->x, MeView->y), FVector2D(FoeView->x, FoeView->y)) : 99.0f;
	const FKey Forward = Rim3DKeys::Get(ERim3DAction::MoveForward);

	// The script.
	while (Next < Steps.Num() && Steps[Next].At <= Clock)
	{
		const FStep& Step = Steps[Next++];
		switch (Step.Op)
		{
			case EOp::Tap:
				Press(World, Step.Key, true);
				Releases.Add({Clock + Step.Arg, Step.Key});
				break;
			case EOp::Down:
				Press(World, Step.Key, true);
				break;
			case EOp::Up:
				Press(World, Step.Key, false);
				break;
			case EOp::Approach:
				ApproachWithin = Step.Arg;
				ApproachUntil = Clock + 3.0f;
				if (Apart > ApproachWithin)
				{
					Press(World, Forward, true);
				}
				break;
			case EOp::RunAt:
				RunWithin = Step.Arg;
				RunHold = Step.Hold;
				RunUntil = Clock + 3.0f;
				Press(World, Rim3DKeys::Get(ERim3DAction::Sprint), true);
				Press(World, Forward, true);
				break;
			case EOp::Arm:
				PlantClip.Reset();
				// As in DualWieldTests, only for this recording. Otherwise the last
				// set silently repeats the gladius attacks without an off hand.
				if (Step.Label.Contains(TEXT("+")) && !Sim.combat().dualWieldAllowed())
				{
					Sim.combat().setDualWieldAllowed(true);
					bEnabledDual = true;
				}
				LunArm(World, Bridge, Sim, Me, Foe, Step.Label, Notes, Step.Arg > 0.5f);
				break;
			case EOp::ThrustAt:
				ThrustWithin = Step.Arg;
				ThrustWalkOn = Step.Hold;
				ThrustUntil = Clock + 3.0f;
				Press(World, Forward, true);
				break;
			case EOp::BreakPoise:
				if (Sim.things().spawned(Foe))
				{
					colony::Melee& Reel = Sim.things().registry().get_or_emplace<colony::Melee>(Foe);
					Reel.stunUntil = Sim.time().steps + Sim.melee().souls().postureBreakSteps;
					Reel.guardStun = false;
				}
				break;
			case EOp::DownFoe:
				DownUntil = Clock + 4.0f;
				break;
			case EOp::WearTorso:
				WearUntil = Clock + 4.6f;
				break;
			case EOp::HealFoe:
				if (Sim.things().spawned(Foe) && FoeView && !FoeView->dead)
				{
					Sim.things().registry().replace<colony::Health>(Foe, colony::Health{});
					Sim.health().refresh(Foe);
				}
				break;
			case EOp::Mark:
				Label = Step.Label;
				bQueueThird = bClips && Label.EndsWith(TEXT("_light"));
				Notes.Add(FString::Printf(TEXT("duel record: %s at frame %d (%.2f s), %.2f m apart"), *Label, Frames, Clock, Apart));
				break;
		}
	}
	for (int32 i = Releases.Num() - 1; i >= 0; --i)
	{
		if (Releases[i].Key <= Clock)
		{
			Press(World, Releases[i].Value, false);
			Releases.RemoveAt(i);
		}
	}
	if (ApproachUntil >= 0.0f && (Apart <= ApproachWithin || Clock > ApproachUntil))
	{
		ApproachUntil = -1.0f;
		Press(World, Forward, false);
	}
	if (RunUntil >= 0.0f && (Apart <= RunWithin || Clock > RunUntil))
	{
		// Within reach of a running attack: the press, and the run let go of once the attack is under way.
		if (Clock <= RunUntil)
		{
			Press(World, Rim3DKeys::Get(ERim3DAction::Attack), true);
			Releases.Add({Clock + RunHold, Rim3DKeys::Get(ERim3DAction::Attack)});
		}
		Releases.Add({Clock + RunHold + 0.15f, Rim3DKeys::Get(ERim3DAction::Sprint)});
		Releases.Add({Clock + RunHold + 0.15f, Forward});
		RunUntil = -1.0f;
	}
	if (ThrustUntil >= 0.0f && (Apart <= ThrustWithin || Clock > ThrustUntil))
	{
		if (Clock <= ThrustUntil)
		{
			Press(World, Rim3DKeys::Get(ERim3DAction::Thrust), true);
			Releases.Add({Clock + 0.08f, Rim3DKeys::Get(ERim3DAction::Thrust)});
		}
		if (ThrustWalkOn > 0.0f)
		{
			Releases.Add({Clock + ThrustWalkOn, Forward});
		}
		else
		{
			Press(World, Forward, false);
		}
		ThrustUntil = -1.0f;
	}
	if (bLunges && Sim.things().spawned(Foe))
	{
		// The opponent stands and takes it: no blows of its own, no walking in.
		entt::registry& Reg = Sim.things().registry();
		colony::Melee& Calm = Reg.get_or_emplace<colony::Melee>(Foe);
		Calm.attackAfter = std::max<int64_t>(Calm.attackAfter, Sim.time().steps + 30);
		if (colony::Mover* Still = Reg.try_get<colony::Mover>(Foe))
		{
			Still->path.clear();
			Still->vx = 0.0f;
			Still->vy = 0.0f;
		}
	}
	if (FoeView && !FoeView->dead && Sim.things().spawned(Foe) && Clock - LastBlowAt > 0.25f)
	{
		if (DownUntil >= Clock && !FoeView->downed)
		{
			// The legs, one then the other (blows to the head left it so weak that the hack after killed it outright, and the
			// impale never came): down from pain, the torso whole.
			colony::DamagePawnCommand Blow;
			Blow.pawn = Foe;
			Blow.damageType = "Blunt";
			Blow.amount = 6.0f;
			// (DamagePawn takes the body's own part index, not the hitbox's.) Two seconds of legs, then the head if it still
			// stands.
			Blow.part = DuelRecPart(Sim, FoeView->def, DownUntil - Clock > 2.0f ? ((++LegBlows % 2) != 0 ? "left leg" : "right leg") : "head");
			Bridge.Submit(Blow);
			LastBlowAt = Clock;
		}
		else if (WearUntil >= Clock && FoeView->downed && !Sim.melee().impaleKills(Me, Foe))
		{
			colony::DamagePawnCommand Cut;
			Cut.pawn = Foe;
			Cut.damageType = "Cut";
			Cut.amount = 4.0f;
			Cut.part = DuelRecPart(Sim, FoeView->def, "torso");
			Bridge.Submit(Cut);
			LastBlowAt = Clock;
		}
	}

	// The frame: a JPEG of what is on screen, and the numbers.
	CaptureIndex = Frames;
	bOwnRequest = true;
	FScreenshotRequest::RequestScreenshot(false);
	const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* MeActor = Pawns ? Pawns->FindPawn(Me) : nullptr;
	const ASimPawnActor* FoeActor = Pawns ? Pawns->FindPawn(Foe) : nullptr;
	const FVector MeAt = MeActor ? MeActor->GetActorLocation() : FVector::ZeroVector;
	const FVector Pel = DuelRecBone(MeActor, DuelRecPelvis);
	const FVector Head = DuelRecBone(MeActor, DuelRecHead);
	const FVector Hand = DuelRecBone(MeActor, DuelRecHand);
	const FVector FootL = DuelRecBone(MeActor, DuelRecFootL);
	const FVector FootR = DuelRecBone(MeActor, DuelRecFootR);
	const FVector FoePel = DuelRecBone(FoeActor, DuelRecPelvis);
	FVector Cam = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0); PC && PC->PlayerCameraManager)
	{
		Cam = PC->PlayerCameraManager->GetCameraLocation();
		CamRot = PC->PlayerCameraManager->GetCameraRotation();
	}
	FString Keys;
	for (const FKey& Key : Held)
	{
		Keys += Key.GetFName().ToString() + TEXT(" ");
	}
	FString Damage;
	if (const UFightSubsystem* Fight = World->GetSubsystem<UFightSubsystem>())
	{
		const TArray<FString>& Log = Fight->GetDamageNumberLog();
		for (int32 i = DamageSeen; i < Log.Num(); ++i)
		{
			Damage += Log[i] + TEXT(" ");
		}
		DamageSeen = Log.Num();
	}
	Lines.Add(FString::Printf(TEXT("%d,%.3f,%lld,%s,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%s,%s,%d,%.3f,%.3f,%.1f,%.1f,%.1f,%.1f,%s,%s,%d,%d,%d,%d,%.1f,%.1f,%.1f,%.2f,%.2f,%s,%s"),
		Frames, Clock, static_cast<long long>(Sim.time().steps), *Label, MeAt.X, MeAt.Y, MeAt.Z, Pel.X, Pel.Y, Pel.Z, Head.X, Head.Y, Head.Z,
		Hand.X, Hand.Y, Hand.Z, FootL.Z, FootR.Z, *DuelRecClip(Bridge, MeView), *DuelRecKind(MeView), MeView ? static_cast<int32>(MeView->meleePhase) : -1,
		MeView ? MeView->x : 0.0f, MeView ? MeView->y : 0.0f, MeActor ? MeActor->GetJumpHeight() : 0.0f,
		FoePel.X, FoePel.Y, FoePel.Z, *DuelRecClip(Bridge, FoeView), *DuelRecKind(FoeView), FoeView ? static_cast<int32>(FoeView->meleePhase) : -1,
		FoeView && FoeView->downed ? 1 : 0, FoeView && FoeView->dead ? 1 : 0, FoeView && FoeView->meleeStunned ? 1 : 0,
		Cam.X, Cam.Y, Cam.Z, CamRot.Pitch, CamRot.Yaw, *Keys.TrimEnd(), *Damage.TrimEnd()));
	// What the sim thinks of the player and the foe this frame (why a press didn't go: stunned, too soon after a blocked
	// blow, rolling, out of stamina, a press kept for later).
	{
		const entt::registry& Reg = Sim.things().registry();
		const int64 Now = Sim.time().steps;
		const colony::Melee* MeM = Reg.valid(Me) ? Reg.try_get<colony::Melee>(Me) : nullptr;
		const colony::Melee* FoeM = Reg.valid(Foe) ? Reg.try_get<colony::Melee>(Foe) : nullptr;
		const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
		const AProtagonistPawn* Body = Protagonist ? Protagonist->GetBody() : nullptr;
		FString Said = SimNotes;
		SimNotes.Reset();
		Lines.Last() += FString::Printf(TEXT(",%.2f,%.0f,%lld,%lld,%lld,%s,%d,%d,%d,%d,%.2f,%d,%.0f,%lld,%d,%.3f,%.3f,%d,%s"),
			Apart, Reg.valid(Me) ? Sim.melee().stamina(Me) : 0.0f,
			static_cast<long long>(MeM ? FMath::Max<int64>(0, MeM->stunUntil - Now) : 0),
			static_cast<long long>(MeM ? FMath::Max<int64>(0, MeM->attackAfter - Now) : 0),
			static_cast<long long>(MeM ? FMath::Max<int64>(0, MeM->openUntil - Now) : 0),
			MeM && MeM->buffered != colony::SoulsAttack::None ? UTF8_TO_TCHAR(colony::soulsAttackName(MeM->buffered)) : TEXT("-"),
			MeM && MeM->mistimed ? 1 : 0, MeM && MeM->holding ? 1 : 0, Reg.valid(Me) && Sim.combat().rollLocked(Me) ? 1 : 0,
			Body && Body->IsSprinting() ? 1 : 0, Body ? static_cast<float>(Body->GetLocalVelocity().Size()) : 0.0f,
			MeM ? MeM->stepsLeft : 0, Reg.valid(Foe) ? Sim.melee().stamina(Foe) : 0.0f,
			static_cast<long long>(FoeM ? FMath::Max<int64>(0, FoeM->attackAfter - Now) : 0),
			Reg.valid(Foe) && (Reg.all_of<colony::Blocking>(Foe) || Sim.melee().blocking(Foe)) ? 1 : 0,
			Body ? Body->GetSimPosition().X : 0.0, Body ? Body->GetSimPosition().Y : 0.0,
			Reg.valid(Me) && Reg.valid(Foe) && Sim.melee().impaleKills(Me, Foe) ? 1 : 0, *Said.TrimEnd());
		const FVector HandL = DuelRecBone(MeActor, FName(TEXT("hand_l")));
		Lines.Last() += FString::Printf(TEXT(",%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%d"), FootL.X, FootL.Y, FootR.X, FootR.Y, HandL.X, HandL.Y, HandL.Z,
			MeActor ? MeActor->GetActorRotation().Yaw : 0.0, MeView && MeView->offhand.valid() ? 1 : 0);
		const FVector SetBackNow = MeActor ? MeActor->GetMotionOffset() : FVector::ZeroVector;
		Lines.Last() += FString::Printf(TEXT(",%d,%d,%d,%.3f,%.1f,%.1f"), MeActor ? MeActor->GetMotionClipsPlayed() : -1,
			MeActor && MeActor->IsMotionClipUpper() ? 1 : 0, MeView && MeView->motionFreeFeet ? 1 : 0, MeView ? MeView->motionTime : 0.0f,
			SetBackNow.X, SetBackNow.Y);
		// The arms against their own body (-DuelClips): as animated, as drawn, the elbow's swing, the hand's move.
		const USkeletalMeshComponent* MeBody = MeActor ? MeActor->GetMakeHumanMesh() : nullptr;  // the drawn body (GetBody is the driver)
		const UMakeHumanAnimInstance* MeAnim = MeBody ? Cast<UMakeHumanAnimInstance>(MeBody->GetAnimInstance()) : nullptr;
		for (const bool bRightArm : {false, true})
		{
			float Animated = 0.0f, Final = 0.0f, Swivel = 0.0f, Pushed = 0.0f;
			if (MeAnim)
			{
				MeAnim->GetBodyClip(bRightArm, Animated, Final, Swivel, Pushed);
			}
			Lines.Last() += FString::Printf(TEXT(",%.1f,%.1f,%.0f,%.1f"), Animated, Final, Swivel, Pushed);
		}
		// Same world-space bones as PopGuard. Require a low, level sole for at least
		// 0.12 s. A pivot about either end of the shoe isn't a slide. Never measure
		// across a clip change, a restart, a pause in sampling or a scripted reset.
		const colony::MotionClip* AttackClip = MeView && MeView->motionClip.valid() ? Sim.combat().motion().clip(MeView->motionClip) : nullptr;
		const FString CurrentClip = DuelRecClip(Bridge, MeView);
		const bool bAttack = MeActor && AttackClip && AttackClip->kind == "Attack";
		if (bAttack && MeM && MeActor->IsInMotionClip())
		{
			bSawDual = bSawDual || (MeView->offhand.valid() && CurrentClip.Contains(TEXT("Dual")));
			bSawThird = bSawThird || (MeM->kind == colony::SoulsAttack::Light && MeM->lightCombo >= 0 && MeM->lightCombo % 3 == 2);
			if (bQueueThird && MeM->kind == colony::SoulsAttack::Light && MeM->lightCombo >= 0 && MeM->lightCombo % 3 == 1)
			{
				const FKey ThirdKey = Rim3DKeys::Get(ERim3DAction::Attack);
				Press(World, ThirdKey, true);
				Releases.Add({Clock + 0.08f, ThirdKey});
				bQueueThird = false;
			}
		}
		const bool bContinuePlant = bAttack && CurrentClip == PlantClip && MeView->motionTime >= PlantTime && Delta > 0.0f && Delta <= 0.05f;
		PlantClip = bAttack ? CurrentClip : FString();
		PlantTime = bAttack ? MeView->motionTime : -1.0f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FPlant& Plant = Plants[Side];
			const FVector Ankle = Side == 0 ? FootL : FootR;
			const FVector Ball = DuelRecBone(MeActor, Side == 0 ? FName(TEXT("ball_l")) : FName(TEXT("ball_r")));
			const bool bLow = bAttack && !Ball.IsZero() && !Ankle.IsZero() &&
				FMath::Abs(Ball.Z - MeAt.Z) < 7.0 && FMath::Abs(Ankle.Z - MeAt.Z) < 13.0;
			if (!bContinuePlant || !bLow || Plant.Since < 0.0f || FMath::Abs(Ball.Z - Plant.Ball.Z) > 1.5 ||
				FMath::Abs(Ankle.Z - Plant.Ankle.Z) > 1.5)
			{
				Plant = {Ankle, Ball, bLow ? Clock : -1.0f};
			}
			double Slide = -1.0;
			if (Plant.Since >= 0.0f && Clock - Plant.Since >= 0.12f)
			{
				Slide = FMath::Min(FVector::Dist2D(Ankle, Plant.Ankle), FVector::Dist2D(Ball, Plant.Ball));
				++PlantSamples;
				if (Slide > WorstSlide)
				{
					WorstSlide = Slide;
					SlideWhere = FString::Printf(TEXT("%s %s frame %d"), *CurrentClip, Side == 0 ? TEXT("left") : TEXT("right"), Frames);
				}
			}
			Lines.Last() += FString::Printf(TEXT(",%.2f"), Slide);
		}
	}
	++Frames;
	if (Next >= Steps.Num())
	{
		// Let go of everything still held.
		for (const FKey& Key : Held.Array())
		{
			Press(World, Key, false);
		}
		return true;
	}
	return false;
}
