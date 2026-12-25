#include "AbilitySubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FreeHandSubsystem.h"
#include "HudIcons.h"
#include "KeyBindings.h"
#include "LooseSubsystem.h"
#include "MakeHumanAnimInstance.h"
#include "MindArtData.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "RideDraw.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellGuideSubsystem.h"
#include "SpellSubsystem.h"
#include "TalentMovesSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sound.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	TAutoConsoleVariable<int32> GAbilitiesBar(
		TEXT("Abilities.Bar"), 1, TEXT("1 shows the bar of abilities and talent moves at the foot of the screen while walking, 0 hides it (the keys still work)."), ECVF_Default);
	TAutoConsoleVariable<float> GAbilitiesField(
		TEXT("Abilities.Field"), 1.0f, TEXT("How strongly the air bends round what is held with the mind (0 not at all, 1 as made)."), ECVF_Default);

	constexpr float AbilityLookEvery = 0.1f;        // seconds between two looks round for what could be lifted
	constexpr float AbilityLookCone = 0.55f;        // radians off the crosshair that still get an outline
	constexpr float AbilityPickCone = 0.10f;        // and that the crosshair picks up from beside it
	constexpr int32 AbilityMostMarked = 14;
	constexpr float AbilityAimFar = 220.0f;         // metres the crosshair reaches
	constexpr float AbilityLockCone = 0.040f;       // radians off the crosshair a person draws the throw to them
	constexpr float AbilitySteps = 30.0f;           // sim steps in a real second at 1x
	constexpr float AbilityClimbNotch = 0.5f;       // dragging: metres up or down a notch of the wheel
	constexpr float AbilityClimbMost = 6.0f;        // and the most that waits to be worked off
	constexpr float AbilityClimbEase = 0.12f;       // seconds before the end of it that it slows down
	constexpr int32 AbilityPebbles = 20;
	constexpr float AbilityThrustSeconds = 0.30f;   // the arm driving the throw home
	constexpr float AbilityArmOutSeconds = 0.75f;   // from the throw to the arm hanging again

	const TCHAR* const AbilitySpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	const colony::MindGripView* AbilityGripOf(const colony::Snapshot& Snapshot, colony::Entity Caster)
	{
		for (const colony::MindGripView& Grip : Snapshot.grips)
		{
			if (Grip.caster == Caster)
			{
				return &Grip;
			}
		}
		return nullptr;
	}

	const colony::FlungView* AbilityFlungOf(const colony::Snapshot& Snapshot, colony::Entity Thing)
	{
		for (const colony::FlungView& View : Snapshot.flung)
		{
			if (View.thing == Thing)
			{
				return &View;
			}
		}
		return nullptr;
	}

	uint32 AbilityId(colony::Entity Thing) { return static_cast<uint32>(entt::to_integral(Thing)); }

	/** Text with a dark edge, `Anchor` 0 left, 0.5 middle, 1 right of `At`; its middle at At.y. `bPlate` puts a dark strip behind it, for bright ground. */
	void AbilityText(ImDrawList* Draw, const FString& Value, float Size, const ImVec2& At, ImU32 Color, float Anchor, bool bPlate = false)
	{
		const FTCHARToUTF8 Utf8(*Value);
		const char* End = Utf8.Get() + Utf8.Length();
		ImFont* Font = ImGui::GetFont();
		const ImVec2 Room = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get(), End);
		const ImVec2 From(At.x - Room.x * Anchor, At.y - Room.y * 0.5f);
		const float Edge = FMath::Max(1.0f, Size * 0.07f);
		if (bPlate)
		{
			Draw->AddRectFilled(ImVec2(From.x - Size * 0.4f, From.y - Size * 0.05f), ImVec2(From.x + Room.x + Size * 0.4f, From.y + Room.y + Size * 0.05f), IM_COL32(8, 14, 12, 135), Size * 0.2f);
		}
		Draw->AddText(Font, Size, ImVec2(From.x + Edge, From.y + Edge), IM_COL32(0, 0, 0, 215), Utf8.Get(), End);
		Draw->AddText(Font, Size, ImVec2(From.x - Edge * 0.6f, From.y - Edge * 0.6f), IM_COL32(0, 0, 0, 110), Utf8.Get(), End);
		Draw->AddText(Font, Size, From, Color, Utf8.Get(), End);
	}

	FString AbilityKg(float Kg)
	{
		return Kg < 10.0f ? FString::Printf(TEXT("%.1f kg"), Kg) : FString::Printf(TEXT("%.0f kg"), Kg);
	}

	/** What a blow of a flung thing sounds like: what it is made of against what it met. */
	/** What a flung thing sounds like when it strikes: a light one rattles, one with weight behind it slams. */
	FString AbilityImpactCue(colony::FlungStuff Stuff, const FString& Struck, float Hard)
	{
		const bool bSlam = Hard > 18.0f;
		switch (Stuff)
		{
		case colony::FlungStuff::Metal:
			if (bSlam)
			{
				return TEXT("MagnetHit_Metal");
			}
			return Struck == TEXT("Steel") ? TEXT("SteelDebris_Metal") : Struck == TEXT("Stone") ? TEXT("SteelDebris_Stone") : Struck == TEXT("Wood") ? TEXT("SteelDebris_Wood") : TEXT("SteelDebris_Dirt");
		case colony::FlungStuff::Stone: return bSlam ? TEXT("MagnetHit_Stone") : TEXT("Hit_Blunt_Stone");
		case colony::FlungStuff::Wood: return bSlam ? TEXT("MagnetHit_Wood") : TEXT("Hit_Blunt_Wood");
		case colony::FlungStuff::Crate: return bSlam ? TEXT("MagnetHit_Crate") : TEXT("Hit_Blunt_Wood");
		default: return bSlam ? TEXT("MagnetHit_Soft") : TEXT("Hit_Blunt_Dirt");
		}
	}

	/** What it struck is made of, in the sounds' words: Flesh, Wood, Steel, Stone, Dirt, Sand. */
	FString AbilityStruck(const colony::Sim& Sim, USoundSubsystem& Sounds, const colony::Event& Event, const FString& Met, const FVector& At)
	{
		if (Met == TEXT("pawn"))
		{
			return TEXT("Flesh");
		}
		if (Met == TEXT("ground"))
		{
			return Sounds.SurfaceAt(At, Event.cell.level);
		}
		if (Met == TEXT("roof"))
		{
			return TEXT("Wood");
		}
		const entt::registry& Reg = Sim.things().registry();
		std::string Of;
		if (Event.target != colony::kNoEntity && Reg.valid(Event.target) && Reg.all_of<colony::Thing>(Event.target))
		{
			if (const colony::MadeOf* Made = Reg.try_get<colony::MadeOf>(Event.target))
			{
				Of = colony::soundMaterialOf(Sim.defs(), Made->stuff);
			}
			if (Of.empty())
			{
				Of = colony::soundMaterialOf(Sim.defs(), Reg.get<colony::Thing>(Event.target).def);
			}
		}
		return Of.empty() ? FString(TEXT("Stone")) : FString(UTF8_TO_TCHAR(Of.c_str()));
	}
}

bool UAbilitySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAbilitySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAbilitySubsystem, STATGROUP_Tickables);
}

void UAbilitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Random.Initialize(24122);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UAbilitySubsystem::OnSimEvent);
	}
}

void UAbilitySubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	if (bAiming)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::Attack, false);
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
	}
	TakeKeys(false, false);
	Super::Deinitialize();
}

FVector UAbilitySubsystem::ToWorld(float X, float Y, float Z) const
{
	const USimSubsystem* Source = Bridge.Get();
	return (Source ? Source->GetWorldOrigin() : FVector::ZeroVector) + FVector(X, Y, Z) * 100.0;
}

AProtagonistPawn* UAbilitySubsystem::GetWalker() const
{
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
}

const colony::AbilityView* UAbilitySubsystem::FindMine() const
{
	const USimSubsystem* Source = Bridge.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (!Source || !Source->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		return nullptr;
	}
	for (const colony::AbilityView& View : Source->GetCurrentSnapshot().abilities)
	{
		if (View.pawn == Protagonist->GetControlled())
		{
			return &View;
		}
	}
	return nullptr;
}

const colony::MindGripView* UAbilitySubsystem::FindMyGrip() const
{
	const USimSubsystem* Source = Bridge.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Source && Source->GetSim() && Protagonist ? AbilityGripOf(Source->GetCurrentSnapshot(), Protagonist->GetControlled()) : nullptr;
}

bool UAbilitySubsystem::GetFacing(colony::Entity Pawn, float& OutYaw) const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return false;
	}
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	if (bAiming && !bScripted)
	{
		// The player's own: with the view, as with a gun up, so the hand is where the crosshair is.
		const AProtagonistPawn* Walker = GetWalker();
		if (Walker && Walker->GetThing() == Pawn)
		{
			OutYaw = Walker->GetYaw();
			return true;
		}
	}
	if (Now.grips.empty())
	{
		return false;
	}
	const colony::MindGripView* Grip = AbilityGripOf(Now, Pawn);
	const colony::ThingView* View = Grip ? Now.find(Pawn) : nullptr;
	if (!View || FMath::Square(Grip->x - View->x) + FMath::Square(Grip->y - View->y) < 0.09f)
	{
		return false;
	}
	OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Grip->y - View->y, Grip->x - View->x));
	return true;
}

void UAbilitySubsystem::Say(const FString& What)
{
	Note = What;
	NoteFor = 2.2f;
}

void UAbilitySubsystem::StopAiming()
{
	bAiming = false;
	bAsked = false;
	bPath = false;
	bFocusPath = false;
	bScripted = false;
	bDragging = false;
	Climb = 0.0f;
	Throwing = EMindThrow::None;
	Lock = colony::kNoEntity;
	FocusLock = colony::kNoEntity;
	TakeKeys(false, false);
	Chosen = colony::kNoEntity;
	Candidates.Reset();
	// The mouse goes back to the gun once both buttons are up (Tick): the button that threw must not shoot as well.
}

// The jump key drags what is held, and then the keys that walk move it instead of you.
void UAbilitySubsystem::TakeKeys(bool bJump, bool bMove)
{
	if (bJump != bJumpTaken)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::Jump, bJump);
		bJumpTaken = bJump;
	}
	if (bMove != bMoveTaken)
	{
		for (const ERim3DAction Action : {ERim3DAction::MoveForward, ERim3DAction::MoveBack, ERim3DAction::MoveLeft, ERim3DAction::MoveRight})
		{
			Rim3DKeys::SetSuppressed(Action, bMove);
		}
		bMoveTaken = bMove;
	}
}

bool UAbilitySubsystem::PressAbility(int32 Slot)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	if (!Source || !Mine)
	{
		return false;
	}
	for (const colony::AbilityView::One& One : Mine->known)
	{
		if (One.slot != Slot)
		{
			continue;
		}
		if (FindMyGrip())
		{
			Send(colony::AbilityAction::SetDown, colony::kNoEntity);  // gently, wherever it hangs
			StopAiming();
			return true;
		}
		if (bAiming)
		{
			StopAiming();
			return true;
		}
		const colony::ThingView* Me = Source->GetCurrentSnapshot().find(Mine->pawn);
		const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
		if (!Me || Me->dead || Me->downed || Me->knockedDown || RideDraw::Rides(*Me) || (FreeHand && FreeHand->IsOn()))
		{
			Say(TEXT("You need to be on your feet for that"));
			return true;
		}
		if (One.cooldownLeft > 0.0f)
		{
			Say(FString::Printf(TEXT("Your mind needs %d more seconds"), FMath::CeilToInt32(One.cooldownLeft)));
			return true;
		}
		if (!One.ready)
		{
			Say(FString::Printf(TEXT("That takes %.0f psy, you have %.0f"), One.psy, Mine->psy));
			return true;
		}
		bAiming = true;
		AimSlot = Slot;
		LookIn = 0.0f;
		Rim3DKeys::SetSuppressed(ERim3DAction::Attack, true);
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, true);
		return true;
	}
	return false;
}

bool UAbilitySubsystem::HandleWheel(float Notches)
{
	const colony::MindGripView* Grip = bAiming ? FindMyGrip() : nullptr;
	if (!Grip)
	{
		return false;
	}
	if (bDragging)
	{
		Climb = FMath::Clamp(Climb + Notches * AbilityClimbNotch, -AbilityClimbMost, AbilityClimbMost);
		return true;
	}
	if (Grip->placed)
	{
		return true;  // it stays where it was put
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityDef* Def = nullptr;
	if (Source && Source->GetSim() && Grip->ability.valid())
	{
		Def = Source->GetSim()->abilities().find(Source->GetSim()->defs().get(Grip->ability).defName());
	}
	const float Near = Def ? Def->nearest : 2.0f;
	const float Far = Def ? Def->farthest : 20.0f;
	// Rolled away from you it goes away from you; a longer step the farther off it is.
	HoldAt = FMath::Clamp(HoldAt * FMath::Pow(1.16f, Notches), Near, Far);
	return true;
}

void UAbilitySubsystem::Send(colony::AbilityAction Action, colony::Entity Target)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	if (!Source || !Mine)
	{
		return;
	}
	colony::AbilityCommand Command;
	Command.action = Action;
	Command.pawn = Mine->pawn;
	Command.target = Target;
	for (const colony::AbilityView::One& One : Mine->known)
	{
		if (One.slot == AimSlot)
		{
			Command.key = One.name;
		}
	}
	Source->Submit(std::move(Command));
	++Stats.CommandsSent;
}

void UAbilitySubsystem::SendAim(bool bThrow)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	if (!Source || !Mine)
	{
		return;
	}
	colony::AbilityCommand Command;
	Command.action = bThrow ? colony::AbilityAction::Throw : colony::AbilityAction::Aim;
	Command.pawn = Mine->pawn;
	// Aimed with the right button at whom one is locked on to, otherwise wherever the crosshair is.
	const bool bAtFocus = bThrow && Throwing == EMindThrow::Focus && FocusLock != colony::kNoEntity;
	const FVector& At = bAtFocus ? FocusPoint : AimPoint;
	Command.target = bAtFocus ? FocusLock : Lock;
	Command.x = static_cast<float>(HoldWant.X);
	Command.y = static_cast<float>(HoldWant.Y);
	Command.z = static_cast<float>(HoldWant.Z);
	Command.aimX = static_cast<float>(At.X);
	Command.aimY = static_cast<float>(At.Y);
	Command.aimZ = static_cast<float>(At.Z);
	Command.open = !bAtFocus && bOpen;
	Source->Submit(std::move(Command));
	++Stats.CommandsSent;
	Stats.Throws += bThrow ? 1 : 0;
}

void UAbilitySubsystem::SendDrag(bool bOn, const FVector& Way)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	if (!Source || !Mine)
	{
		return;
	}
	colony::AbilityCommand Command;
	Command.action = colony::AbilityAction::Drag;
	Command.pawn = Mine->pawn;
	Command.open = bOn;
	Command.x = static_cast<float>(Way.X);
	Command.y = static_cast<float>(Way.Y);
	Command.z = static_cast<float>(Way.Z);
	Source->Submit(std::move(Command));
	++Stats.CommandsSent;
	Stats.Drags += bOn ? 1 : 0;
}

void UAbilitySubsystem::DragForTest(bool bOn, const FVector& Way)
{
	bScripted = true;
	SendDrag(bOn, Way);
}

bool UAbilitySubsystem::GrabForTest(colony::Entity What)
{
	bScripted = true;
	bAiming = true;
	Send(colony::AbilityAction::Grab, What);
	return FindMine() != nullptr;
}

void UAbilitySubsystem::AimForTest(const FVector& Hold, const FVector& At)
{
	bScripted = true;
	HoldWant = Hold;
	AimPoint = At;
	bOpen = false;
	Lock = colony::kNoEntity;
	SendAim(false);
}

void UAbilitySubsystem::ThrowForTest()
{
	SendAim(true);
}

void UAbilitySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	BarRoom = 0.0f;
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		if (bAiming)
		{
			StopAiming();
		}
		ClearMarks(true);
		return;
	}
	Source->AdvanceFrame(DeltaTime);
	NoteFor = FMath::Max(0.0f, NoteFor - DeltaTime);
	const colony::AbilityView* Mine = FindMine();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bKeys = Mine && PC && !Rim3DKeys::AreGameKeysBlocked();
	if (bKeys && Rim3DKeys::WasPressed(PC, ERim3DAction::Ability0))
	{
		PressAbility(0);
	}
	bPath = false;
	bFocusPath = false;
	if (bAiming)
	{
		const colony::ThingView* Me = Mine ? Source->GetCurrentSnapshot().find(Mine->pawn) : nullptr;
		if (!Me || Me->dead || Me->downed || (!bKeys && !bScripted))
		{
			if (FindMyGrip())
			{
				Send(colony::AbilityAction::SetDown, colony::kNoEntity);
			}
			StopAiming();
		}
		else
		{
			++Stats.AimFrames;
			if (!bScripted)
			{
				LookIn -= DeltaTime;
				AskedFor += DeltaTime;
				if (FindMyGrip())
				{
					Candidates.Reset();
					Chosen = colony::kNoEntity;
				}
				else if (LookIn <= 0.0f)
				{
					LookIn = AbilityLookEvery;
					LookRound(*Mine);
				}
				Aim();
				ReadMouse(*PC, *Mine);
			}
			const colony::MindGrip* Grip = Source->GetSim()->abilities().gripOf(Mine->pawn);
			if (bAiming && Grip)
			{
				Path = Source->GetSim()->abilities().path(*Grip, static_cast<float>(AimPoint.X), static_cast<float>(AimPoint.Y), static_cast<float>(AimPoint.Z), bOpen, Lock);
				bPath = true;
				if (FocusLock != colony::kNoEntity && FocusLock != Lock && !bScripted)
				{
					FocusPath = Source->GetSim()->abilities().path(*Grip, static_cast<float>(FocusPoint.X), static_cast<float>(FocusPoint.Y), static_cast<float>(FocusPoint.Z), false, FocusLock);
					bFocusPath = true;
				}
			}
		}
	}
	else if (PC && !PC->IsInputKeyDown(EKeys::LeftMouseButton) && !PC->IsInputKeyDown(EKeys::RightMouseButton))
	{
		const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const AProtagonistPawn* Walker = GetWalker();
		const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
		if (bMouseTaken && Protagonist && !(Walker && Walker->IsJetAiming()) && !(FreeHand && FreeHand->IsOn()))
		{
			Rim3DKeys::SetSuppressed(ERim3DAction::Attack, false);
			Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
			bMouseTaken = false;
		}
	}
	bMouseTaken = bMouseTaken || bAiming;
	const bool bHolds = bAiming && !bScripted && FindMyGrip() != nullptr;
	TakeKeys(bHolds, bHolds && bDragging);

	if (EnsureScene())
	{
		DrawFlung(*Source);
		DrawGrips(*Source, DeltaTime);
		if (bPath)
		{
			DrawPath(TEXT("MindThrow"), Path, 1.0f);
		}
		if (bFocusPath && bFocusChosen)
		{
			// Where the right button would send it, fainter.
			DrawPath(TEXT("MindFocus"), FocusPath, 0.5f);
		}
	}
	DrawMarks();
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!(Hud && Hud->IsMainMenuOpen()) && GetWalker() && !Rim3DKeys::AreGameKeysBlocked())
	{
		if (GAbilitiesBar.GetValueOnGameThread() != 0)
		{
			DrawBar(Mine);
		}
		if (Mine)
		{
			DrawReadout(*Mine);
		}
	}
}

void UAbilitySubsystem::ReadMouse(const APlayerController& PC, const colony::AbilityView& Mine)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || Source->GetSpeed() == 0)
	{
		return;
	}
	const colony::MindGripView* Grip = FindMyGrip();
	if (Grip)
	{
		bAsked = false;
		if (PC.WasInputKeyJustPressed(EKeys::Escape))
		{
			Send(colony::AbilityAction::SetDown, colony::kNoEntity);
			StopAiming();
			return;
		}
		if (PC.WasInputKeyJustPressed(Rim3DKeys::Get(ERim3DAction::Jump)))
		{
			bDragging = !bDragging;
			Climb = 0.0f;
			SendDrag(bDragging, FVector::ZeroVector);
		}
		// A click while it still strains counts as soon as it hangs free.
		if (PC.WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			Throwing = EMindThrow::Cursor;
		}
		else if (PC.WasInputKeyJustPressed(EKeys::RightMouseButton))
		{
			if (FocusLock != colony::kNoEntity)
			{
				Throwing = EMindThrow::Focus;
			}
			else
			{
				Say(FString::Printf(TEXT("Nobody to aim at: %s locks on to someone"), *Rim3DKeys::GetKeyLabel(ERim3DAction::FocusNextTarget)));
			}
		}
		if (Throwing == EMindThrow::Focus && FocusLock == colony::kNoEntity)
		{
			Throwing = EMindThrow::None;  // gone, or dead, while it came loose
		}
		if (Throwing != EMindThrow::None && Grip->phase == static_cast<uint8>(colony::GripPhase::Hold))
		{
			SendAim(true);
			StopAiming();
			return;
		}
		if (const int64 Step = Source->GetSteps(); Step != AimedStep)
		{
			const float Passed = static_cast<float>(FMath::Clamp<int64>(Step - AimedStep, 1, 10)) / AbilitySteps;
			AimedStep = Step;
			SendAim(false);
			if (bDragging)
			{
				Drag(PC, *Grip, Passed);
			}
		}
		return;
	}
	if (bAsked)
	{
		// The sim answers within a step or two; a lift that broke off already is over as well.
		if (AskedFor > 0.6f)
		{
			StopAiming();
		}
		return;
	}
	if (PC.WasInputKeyJustPressed(EKeys::RightMouseButton) || PC.WasInputKeyJustPressed(EKeys::Escape))
	{
		StopAiming();
		return;
	}
	if (PC.WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		const FCandidate* Best = Candidates.FindByPredicate([this](const FCandidate& C) { return C.Thing == Chosen; });
		if (!Best || Chosen == colony::kNoEntity)
		{
			Say(TEXT("Nothing loose there"));
			return;
		}
		if (!Best->bCan)
		{
			Say(Best->Why);
			return;
		}
		const colony::ThingView* Me = Source->GetCurrentSnapshot().find(Mine.pawn);
		if (Me)
		{
			HoldAt = FMath::Clamp(static_cast<float>(FVector::Dist(ToWorld(Me->x, Me->y, Me->z + 1.4f), Best->At)) * 0.01f, 3.0f, 14.0f);
		}
		Rise = 0.7f;
		Send(colony::AbilityAction::Grab, Chosen);
		++Stats.Grabs;
		bAsked = true;
		bDragging = false;
		Throwing = EMindThrow::None;
		AskedFor = 0.0f;
	}
}

// Dragged by the keys that walk, as you look; the wheel lifts and lowers it, a little a notch.
void UAbilitySubsystem::Drag(const APlayerController& PC, const colony::MindGripView& Grip, float Passed)
{
	const AProtagonistPawn* Walker = GetWalker();
	if (!Walker)
	{
		return;
	}
	const auto Down = [&PC](ERim3DAction Action) { return PC.IsInputKeyDown(Rim3DKeys::Get(Action)) ? 1.0 : 0.0; };
	const FVector Forward = FRotator(0.0, Walker->GetYaw(), 0.0).Vector();
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	FVector Way = Forward * (Down(ERim3DAction::MoveForward) - Down(ERim3DAction::MoveBack)) + Right * (Down(ERim3DAction::MoveRight) - Down(ERim3DAction::MoveLeft));
	Way = Way.GetClampedToMaxSize(1.0);
	const float Speed = FMath::Max(0.1f, Grip.dragSpeed);
	// As fast as its weight allows until the notches are worked off, easing in at the end.
	Way.Z = FMath::Clamp(Climb / (Speed * AbilityClimbEase), -1.0f, 1.0f);
	Way = Way.GetClampedToMaxSize(1.0);
	Climb -= static_cast<float>(Way.Z) * Speed * Passed;
	Climb = FMath::Abs(Climb) < 0.01f ? 0.0f : Climb;
	SendDrag(true, Way);
}

void UAbilitySubsystem::LookRound(const colony::AbilityView& Mine)
{
	Candidates.Reset();
	Chosen = colony::kNoEntity;
	const USimSubsystem* Source = Bridge.Get();
	const AProtagonistPawn* Walker = GetWalker();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const colony::ThingView* Me = Sim ? Source->GetCurrentSnapshot().find(Mine.pawn) : nullptr;
	if (!Walker || !Me)
	{
		return;
	}
	const colony::AbilityDef* Def = nullptr;
	for (const colony::AbilityView::One& One : Mine.known)
	{
		Def = One.slot == AimSlot ? Sim->abilities().find(One.name) : Def;
	}
	if (!Def)
	{
		return;
	}
	const FVector Eye = Walker->GetViewLocation();
	const FVector Way = Walker->GetViewDirection().GetSafeNormal();
	const float Reach = Def->range + 1.0f;
	for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
	{
		if (View.id == Mine.pawn || FMath::Square(View.x - Me->x) + FMath::Square(View.y - Me->y) > Reach * Reach || FMath::Abs(View.z - Me->z) > Reach)
		{
			continue;
		}
		if (View.category == colony::ThingCategory::Building && (View.sizeX > 3 || View.sizeY > 3))
		{
			continue;  // a house front is no candidate; the crosshair still gets told why (below)
		}
		FCandidate C;
		float X = View.x, Y = View.y, Z = View.z + 0.2f;
		Sim->abilities().middleOf(View.id, X, Y, Z);
		C.At = ToWorld(X, Y, Z);
		C.Off = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct((C.At - Eye).GetSafeNormal(), Way)), -1.0f, 1.0f));
		if (C.Off > AbilityLookCone)
		{
			continue;
		}
		std::string Why;
		C.Thing = View.id;
		C.bCan = Sim->abilities().canGrab(Mine.pawn, *Def, View.id, C.Kg, Why);
		C.Why = UTF8_TO_TCHAR(Why.c_str());
		if (!C.bCan && View.category == colony::ThingCategory::Building && C.Off > AbilityPickCone)
		{
			continue;  // walls and lamps all round stay quiet unless looked at
		}
		C.Name = View.category == colony::ThingCategory::Pawn ? UProtagonistSubsystem::ColonistLabel(*Sim, View.id) : FString();
		if (C.Name.IsEmpty() && View.def.valid())
		{
			C.Name = UTF8_TO_TCHAR(Sim->defs().get(View.def).label().c_str());
		}
		Candidates.Add(MoveTemp(C));
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Off < B.Off; });
	// The crosshair's own ray first (a big thing is hit far from its middle), else what lies nearest beside it, loose things
	// before those that can't be moved.
	const FVector Origin = Source->GetWorldOrigin();
	const FVector A = (Eye + Way * Walker->GetEffectiveArmLength() - Origin) / 100.0;
	const FVector B = A + Way * (Def->range + 8.0);
	const colony::CellPos Own{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
	const colony::TraceHit Hit = Sim->combat().trace(static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(A.Z),
		static_cast<float>(B.X), static_cast<float>(B.Y), static_cast<float>(B.Z), 0, Mine.pawn, Own, true);
	const FCandidate* Best = Hit.thing != colony::kNoEntity ? Candidates.FindByPredicate([&Hit](const FCandidate& C) { return C.Thing == Hit.thing; }) : nullptr;
	if (!Best || !Best->bCan)
	{
		for (const FCandidate& C : Candidates)
		{
			// Something small lies nearer to the crosshair than its middle says when it is close by.
			const float Near = static_cast<float>(FVector::Dist(C.At, Eye));
			if (C.bCan && C.Off < AbilityPickCone + 25.0f / FMath::Max(100.0f, Near))
			{
				Best = &C;
				break;
			}
		}
	}
	if (!Best)
	{
		Best = Candidates.FindByPredicate([](const FCandidate& C) { return C.Off < AbilityPickCone; });
	}
	Chosen = Best ? Best->Thing : colony::kNoEntity;
	if (Candidates.Num() > AbilityMostMarked)
	{
		const int32 At = Candidates.IndexOfByPredicate([this](const FCandidate& C) { return C.Thing == Chosen; });
		if (At >= AbilityMostMarked)
		{
			Candidates.Swap(At, AbilityMostMarked - 1);
		}
		Candidates.SetNum(AbilityMostMarked);
	}
	Stats.Candidates = Candidates.Num();
}

void UAbilitySubsystem::Aim()
{
	const USimSubsystem* Source = Bridge.Get();
	const AProtagonistPawn* Walker = GetWalker();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const colony::ThingView* Me = Sim && Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
	const colony::MindGripView* Grip = FindMyGrip();
	if (!Me || !Grip)
	{
		return;
	}
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	const FVector Way = Walker->GetViewDirection().GetSafeNormal();
	const FVector Chest(Me->x, Me->y, Me->z + 1.4f);
	// Lifted to a point, then aimed: looking up raises it, looking down again leaves it up there and only takes the aim along, or
	// there would be no height to slam it from. It follows the view round, always above the line of sight.
	Rise = FMath::Max(Rise, static_cast<float>(Way.Z) * HoldAt);
	Rise = FMath::Min(Rise, HoldAt * 0.95f);
	const FVector Flat = FRotator(0.0, Walker->GetYaw(), 0.0).Vector();
	const double Away = FMath::Max(1.6, FMath::Sqrt(FMath::Max(0.0, static_cast<double>(HoldAt * HoldAt - Rise * Rise))));
	HoldWant = Chest + Flat * Away + FVector(0.0, 0.0, Rise + 0.45 + Grip->half);

	const FVector Eye = (Walker->GetViewLocation() + Way * Walker->GetEffectiveArmLength() - Source->GetWorldOrigin()) / 100.0;
	const colony::CellPos Own{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
	FVector From = Eye;
	const FVector To = Eye + Way * AbilityAimFar;
	colony::TraceHit Hit;
	for (int32 Try = 0; Try < 3; ++Try)
	{
		Hit = Sim->combat().trace(static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z),
			static_cast<float>(To.X), static_cast<float>(To.Y), static_cast<float>(To.Z), 0, Me->id, Own, true);
		if (Hit.kind == colony::ProjectileHitKind::None || Hit.thing != Grip->what)
		{
			break;
		}
		From = FVector(Hit.x, Hit.y, Hit.z) + Way * 0.6;  // through whoever hangs in the way
	}
	bOpen = Hit.kind == colony::ProjectileHitKind::None;
	AimPoint = bOpen ? Way : FVector(Hit.x, Hit.y, Hit.z);
	Lock = colony::kNoEntity;
	const colony::ThingView* Met = Hit.thing != colony::kNoEntity ? Now.find(Hit.thing) : nullptr;
	if (Met && Met->category == colony::ThingCategory::Pawn && !Met->dead)
	{
		Lock = Met->id;
	}
	// The right button: whom the character is locked on to, in range, wherever one looks; else whoever stands closest to the
	// crosshair with nothing before them.
	FocusLock = colony::kNoEntity;
	bFocusChosen = false;
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Entity Focus = Protagonist ? Protagonist->GetFocusTarget() : colony::kNoEntity;
	const double HitFar = bOpen ? static_cast<double>(AbilityAimFar) : FVector::Dist(Eye, AimPoint);
	double BestOff = 10.0;
	for (const colony::ThingView& View : Now.things)
	{
		const bool bFocus = View.id == Focus;
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.id == Me->id || View.id == Grip->what)
		{
			continue;
		}
		const FVector Off = FVector(View.x, View.y, View.z + 1.0) - Eye;
		const double Far = Off.Size();
		if (Far > (bFocus ? 24.0 : 45.0) || Far < 1.0 || (!bFocus && Far > HitFar + 4.0))
		{
			continue;
		}
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Off / Far, Way), -1.0, 1.0));
		// As wide as they stand there, and a little more.
		if (bFocus)
		{
			FocusLock = View.id;
			bFocusChosen = true;
			break;
		}
		if (Angle < AbilityLockCone + 0.5 / Far && Angle < BestOff)
		{
			BestOff = Angle;
			FocusLock = View.id;
		}
	}
	const auto Middle = [Sim](colony::Entity Who, FVector& Out)
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		const bool bThere = Sim->abilities().middleOf(Who, X, Y, Z);
		Out = bThere ? FVector(X, Y, Z) : Out;
		return bThere;
	};
	if (Lock != colony::kNoEntity && Middle(Lock, AimPoint))
	{
		bOpen = false;
	}
	if (FocusLock != colony::kNoEntity && !Middle(FocusLock, FocusPoint))
	{
		FocusLock = colony::kNoEntity;
	}
}

// ---------------------------------------------------------------------------
// In the world

bool UAbilitySubsystem::EnsureScene()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Sphere = LoadObject<UStaticMesh>(nullptr, AbilitySpherePath);
		FieldMaterial = LoadObject<UMaterialInterface>(nullptr, MindArtData::FieldMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		OutlineMaterial = LoadObject<UMaterialInterface>(nullptr, MindArtData::OutlineMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!FieldMaterial)
		{
			UE_LOG(LogTemp, Display, TEXT("No %s (art step mind-art): no bent air, no outlines"), MindArtData::FieldMaterial);
		}
	}
	if (Holder)
	{
		return true;
	}
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || (Source->GetCurrentSnapshot().flung.empty() && Source->GetCurrentSnapshot().grips.empty() && !bAiming))
	{
		return false;  // nothing to show yet
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("AbilityRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	const auto MakeInstanced = [this, Root](UStaticMesh* Mesh, UMaterialInterface* Material, int32 Floats, bool bShadow)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
		Component->SetStaticMesh(Mesh);
		if (Material)
		{
			Component->SetMaterial(0, Material);
		}
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(bShadow);
		Component->bReceivesDecals = false;
		Component->NumCustomDataFloats = Floats;
		Component->SetupAttachment(Root);
		Component->RegisterComponent();
		return Component;
	};
	PebbleShapes.Reset();
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
	{
		for (const TObjectPtr<UStaticMesh>& Clod : Feel->GetClodMeshes())
		{
			PebbleShapes.Add(MakeInstanced(Clod, nullptr, 0, true));
		}
	}
	return true;
}

void UAbilitySubsystem::DrawFlung(const USimSubsystem& Source)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	if (Now.flung.empty() && Flung.IsEmpty())
	{
		return;
	}
	const colony::Snapshot& Before = Source.GetPreviousSnapshot();
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const float Alpha = Source.GetBlendAlpha();
	for (const colony::FlungView& View : Now.flung)
	{
		FDrawnFlung& Drawn = Flung.FindOrAdd(AbilityId(View.thing));
		Drawn.Seen = GFrameCounter;
		++Stats.FlungDrawn;
		UStaticMesh* Model = nullptr;
		bool bItem = false;
		if (Buildings && View.def.valid())
		{
			Model = Buildings->GetItemMesh(View.def);
			bItem = Model != nullptr;
			Model = Model ? Model : Buildings->GetDrawnMesh(View.def, View.stuff);
		}
		if (!Model)
		{
			continue;
		}
		UStaticMeshComponent* Mesh = Drawn.Mesh.Get();
		if (!Mesh)
		{
			Mesh = NewObject<UStaticMeshComponent>(Holder);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetupAttachment(Holder->GetRootComponent());
			Mesh->RegisterComponent();
			Drawn.Mesh = Mesh;
		}
		if (Mesh->GetStaticMesh() != Model)
		{
			Mesh->SetStaticMesh(Model);
		}
		FVector Middle(View.x, View.y, View.z);
		FQuat Turn(View.qx, View.qy, View.qz, View.qw);
		if (const colony::FlungView* Older = AbilityFlungOf(Before, View.thing))
		{
			Middle = FMath::Lerp(FVector(Older->x, Older->y, Older->z), Middle, static_cast<double>(Alpha));
			Turn = FQuat::Slerp(FQuat(Older->qx, Older->qy, Older->qz, Older->qw), Turn, Alpha);
		}
		Turn.Normalize();
		const float Speed = FMath::Sqrt(View.vx * View.vx + View.vy * View.vy + View.vz * View.vz);
		if (bItem && !View.held && Speed < 1.4f)
		{
			// Items lie in the middle of their cell: the last slide takes it there, so it never jumps when it lies still.
			const double Ease = FMath::SmoothStep(0.0, 1.0, 1.0 - Speed / 1.4);
			Middle.X = FMath::Lerp(Middle.X, FMath::FloorToDouble(View.x) + 0.5, Ease);
			Middle.Y = FMath::Lerp(Middle.Y, FMath::FloorToDouble(View.y) + 0.5, Ease);
		}
		const FVector World = Source.GetWorldOrigin() + Middle * 100.0;
		if (bItem)
		{
			Mesh->SetWorldTransform(FTransform(Turn, World - Turn.RotateVector(Model->GetBounds().Origin)));
		}
		else
		{
			const FTransform Placed(Turn, World - Turn.RotateVector(FVector(0.0, 0.0, View.hz * 100.0)));
			Mesh->SetWorldTransform(Buildings->GetArtOffset(View.def) * Placed);
		}
		Mesh->SetVisibility(true);
	}
	for (auto It = Flung.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen != GFrameCounter)
		{
			if (UStaticMeshComponent* Mesh = It.Value().Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
}

void UAbilitySubsystem::DrawGrips(const USimSubsystem& Source, float DeltaTime)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	if (Now.grips.empty() && Looks.IsEmpty())
	{
		return;
	}
	const colony::Snapshot& Before = Source.GetPreviousSnapshot();
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Source.GetSpeed(), 0));
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	for (TPair<uint32, FGripLook>& Pair : Looks)
	{
		Pair.Value.bHeld = false;
	}
	for (const colony::MindGripView& Grip : Now.grips)
	{
		FGripLook& Look = Looks.FindOrAdd(AbilityId(Grip.caster));
		const bool bNew = Look.SinceThrow > 50.0f && Look.Arm <= 0.0f && Look.Strength <= 0.0f;
		++Stats.GripFrames;
		FVector Middle(Grip.x, Grip.y, Grip.z);
		if (const colony::MindGripView* Older = AbilityGripOf(Before, Grip.caster); Older && Older->what == Grip.what)
		{
			Middle = FMath::Lerp(FVector(Older->x, Older->y, Older->z), Middle, static_cast<double>(Source.GetBlendAlpha()));
		}
		Look.Middle = Source.GetWorldOrigin() + Middle * 100.0;
		Look.Go = FVector(Grip.vx, Grip.vy, Grip.vz) * 100.0;
		Look.Kg = Grip.kg;
		Look.bHeld = true;
		Look.SinceThrow = 100.0f;
		const bool bStrain = Grip.phase == static_cast<uint8>(colony::GripPhase::Strain);
		const bool bWind = Grip.phase == static_cast<uint8>(colony::GripPhase::Wind);
		Look.RadiusCm = Grip.person ? 135.0f : 45.0f + Grip.half * 185.0f;
		const float Want = bStrain ? 0.35f + 0.65f * Grip.phaseT : bWind ? 1.45f : 1.0f;
		Look.Strength = FMath::FInterpTo(Look.Strength, Want, Delta, 9.0f);
		if (bNew)
		{
			// The weapon is put away for it (abilities.md "Free hands"): the right arm, and both for a great weight.
			Look.bRight = true;
			Look.bBoth = Grip.kg > 110.0f;
			Look.Hand = FVector::ZeroVector;
			Look.HandSpeed = FVector::ZeroVector;
		}
		if (Sounds)
		{
			Sounds->HoldLoop(TEXT("Mind_Hold"), AbilityId(Grip.caster), Look.Middle, FMath::Clamp(0.35f + 0.65f * Look.Strength, 0.0f, 1.3f));
		}
		// The ground gives up its grit while the thing hangs near over it, and most as it tears loose.
		const colony::ThingView* CasterView = Now.find(Grip.caster);
		const int32 Level = colony::Map::footLevel(CasterView ? CasterView->level : 0);
		const float Ground = Source.GetSim()->map().heightAt(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), Level);
		const float Over = static_cast<float>(Middle.Z) - Grip.half - Ground;
		if (Blast && Over < 3.0f && Over > -1.0f)
		{
			const FVector Under(Look.Middle.X, Look.Middle.Y, Source.GetWorldOrigin().Z + Ground * 100.0);
			Blast->AddLiftDust(Under, Look.RadiusCm, (bStrain ? 1.4f : 0.7f) * (1.0f - FMath::Clamp(Over / 3.0f, 0.0f, 1.0f)) * FMath::Clamp(FMath::Sqrt(Grip.kg / 60.0f), 0.4f, 2.0f),
				Delta, Look.DustDebt);
		}
		if (Look.Pebbles.IsEmpty() && !PebbleShapes.IsEmpty() && Over < 1.5f)
		{
			for (int32 I = 0; I < AbilityPebbles; ++I)
			{
				FPebble& P = Look.Pebbles.AddDefaulted_GetRef();
				P.Around = Random.FRand() * UE_TWO_PI;
				P.Out = Random.FRandRange(0.45f, 1.15f);
				P.Size = FMath::Lerp(0.10f, 0.55f, FMath::Pow(Random.FRand(), 2.5f));
				P.Shape = Random.RandRange(0, PebbleShapes.Num() - 1);
				P.Turn = FRotator(Random.FRand() * 360.0f, Random.FRand() * 360.0f, Random.FRand() * 360.0f);
				const FVector2D Flat = FVector2D(FMath::Cos(P.Around), FMath::Sin(P.Around)) * (P.Out * Look.RadiusCm);
				const float Under = Source.GetSim()->map().heightAt(static_cast<float>(Middle.X + Flat.X * 0.01), static_cast<float>(Middle.Y + Flat.Y * 0.01), Level);
				P.Rest = static_cast<float>(Source.GetWorldOrigin().Z) + Under * 100.0f - 1.0f;
				P.At = FVector(Look.Middle.X + Flat.X, Look.Middle.Y + Flat.Y, P.Rest);
			}
		}
	}
	TArray<TArray<FTransform>> Placed;
	Placed.SetNum(PebbleShapes.Num());
	for (auto It = Looks.CreateIterator(); It; ++It)
	{
		FGripLook& Look = It.Value();
		if (!Look.bHeld)
		{
			Look.SinceThrow = Look.SinceThrow > 50.0f ? 10.0f : Look.SinceThrow + Delta;
			Look.Strength = FMath::FInterpTo(Look.Strength, 0.0f, Delta, 14.0f);
			Look.Strength = Look.Strength < 0.02f ? 0.0f : Look.Strength;
		}
		// The bent air.
		UStaticMeshComponent* Field = Look.Field.Get();
		if (Look.Strength > 0.0f && FieldMaterial && Sphere && !Field)
		{
			Field = NewObject<UStaticMeshComponent>(Holder);
			Field->SetStaticMesh(Sphere);
			Field->SetMobility(EComponentMobility::Movable);
			Field->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Field->SetGenerateOverlapEvents(false);
			Field->SetCanEverAffectNavigation(false);
			Field->SetCastShadow(false);
			Field->bReceivesDecals = false;
			Field->SetupAttachment(Holder->GetRootComponent());
			Field->RegisterComponent();
			Look.Field = Field;
			Look.Material = UMaterialInstanceDynamic::Create(FieldMaterial, Field);
			Field->SetMaterial(0, Look.Material.Get());
		}
		if (Field)
		{
			const bool bOn = Look.Strength > 0.0f;
			Field->SetVisibility(bOn);
			if (UMaterialInstanceDynamic* Material = Look.Material.Get(); Material && bOn)
			{
				// Pulled long the way it goes.
				const float Long = 1.0f + FMath::Min(0.5f, static_cast<float>(Look.Go.Size()) * 0.0005f);
				const FQuat Along = Look.Go.IsNearlyZero(20.0) ? FQuat::Identity : FRotationMatrix::MakeFromX(Look.Go).ToQuat();
				const float Scale = Look.RadiusCm / 50.0f;  // the engine's sphere is a metre across
				Field->SetWorldTransform(FTransform(Along, Look.Middle, FVector(Scale * Long, Scale, Scale)));
				Material->SetVectorParameterValue(TEXT("Middle"), FLinearColor(static_cast<float>(Look.Middle.X), static_cast<float>(Look.Middle.Y), static_cast<float>(Look.Middle.Z)));
				Material->SetScalarParameterValue(TEXT("Radius"), Look.RadiusCm);
				Material->SetScalarParameterValue(TEXT("Strength"), Look.Strength * FMath::Clamp(GAbilitiesField.GetValueOnGameThread(), 0.0f, 3.0f) * 0.55f);
			}
		}
		MovePebbles(Look, Delta);
		for (const FPebble& P : Look.Pebbles)
		{
			if (Placed.IsValidIndex(P.Shape))
			{
				Placed[P.Shape].Emplace(P.Turn, P.At, FVector(P.Size * FMath::Clamp((3.0f - P.Lying) * 2.0f, 0.0f, 1.0f)));
			}
		}
		MoveArm(Look, static_cast<colony::Entity>(It.Key()), Delta);
		if (!Look.bHeld && Look.Strength <= 0.0f && Look.Pebbles.IsEmpty() && Look.Arm <= 0.0f)
		{
			if (Field)
			{
				Field->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
	for (int32 I = 0; I < PebbleShapes.Num(); ++I)
	{
		UInstancedStaticMeshComponent* Shape = PebbleShapes[I];
		if (Shape->GetInstanceCount() == 0 && Placed[I].IsEmpty())
		{
			continue;
		}
		Shape->ClearInstances();
		Shape->AddInstances(Placed[I], false, true);
	}
}

void UAbilitySubsystem::MovePebbles(FGripLook& Look, float DeltaTime)
{
	const float Step = FMath::Min(DeltaTime, 0.05f);
	for (int32 I = Look.Pebbles.Num() - 1; I >= 0; --I)
	{
		FPebble& P = Look.Pebbles[I];
		if (Step <= 0.0f)
		{
			continue;
		}
		if (Look.bHeld)
		{
			// Drawn up and round what hangs there, each at its own height and distance: small ones quick, big ones slow.
			P.Around += Step * (0.9f / P.Out);
			const FVector Want = Look.Middle + FVector(FMath::Cos(P.Around), FMath::Sin(P.Around), (P.Out - 1.0f) * 1.3f) * (Look.RadiusCm * P.Out * 0.85f);
			const float Pull = 5.5f / (0.5f + P.Size * 2.0f);
			P.Speed += ((Want - P.At) * (Pull * Look.Strength) - P.Speed * 2.6f) * Step;
			P.At += P.Speed * Step;
			P.At.Z = FMath::Max(P.At.Z, static_cast<double>(P.Rest));
			P.Lying = 0.0f;
		}
		else if (P.At.Z > P.Rest || P.Speed.Z > 5.0f)
		{
			P.Speed.Z -= 981.0f * Step;
			P.At += P.Speed * Step;
			if (P.At.Z <= P.Rest)
			{
				P.At.Z = P.Rest;
				P.Speed = P.Speed.Z < -90.0f ? FVector(P.Speed.X * 0.4, P.Speed.Y * 0.4, -P.Speed.Z * 0.25) : FVector::ZeroVector;
			}
		}
		else
		{
			P.Lying += Step;
			P.Speed = FVector::ZeroVector;
			if (P.Lying > 3.0f)
			{
				Look.Pebbles.RemoveAtSwap(I);
				continue;
			}
		}
		const float Spin = static_cast<float>(P.Speed.Size()) * 1.4f + (Look.bHeld ? 40.0f : 0.0f);
		P.Turn.Yaw += Spin * Step;
		P.Turn.Roll += Spin * 0.7f * Step;
	}
}

void UAbilitySubsystem::MoveArm(FGripLook& Look, colony::Entity Caster, float DeltaTime)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Caster) : nullptr;
	USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
	if (!Anim || (FreeHand && FreeHand->IsOnFor(Actor)) || Mesh->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("lowerarm_r")) == INDEX_NONE)
	{
		Look.Arm = 0.0f;
		return;
	}
	const float Out = Look.bHeld || Look.SinceThrow < AbilityArmOutSeconds ? 1.0f : 0.0f;
	Look.Arm = FMath::FInterpConstantTo(Look.Arm, Out, DeltaTime, Out > 0.5f ? 4.5f : 2.8f);
	const float Step = FMath::Min(DeltaTime, 0.05f);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bRight = Side == 1;
		if (!Look.bBoth && bRight != Look.bRight)
		{
			continue;
		}
		if (Look.Arm <= 0.0f)
		{
			if (Look.bArmOut)
			{
				Anim->SetFreeHandGoal(bRight, FMakeHumanHandGoal());
			}
			continue;
		}
		const FName UpperBone(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
		const FName LowerBone(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
		const FName HandBone(bRight ? TEXT("hand_r") : TEXT("hand_l"));
		const FVector Shoulder = Mesh->GetSocketLocation(UpperBone);
		const FTransform HandNow = Mesh->GetSocketTransform(HandBone, RTS_World);
		const float Length = static_cast<float>(FVector::Dist(Shoulder, Mesh->GetSocketLocation(LowerBone)) + FVector::Dist(Mesh->GetSocketLocation(LowerBone), HandNow.GetLocation()));
		const FVector Forward = Actor->GetActorForwardVector();
		const FVector Across = Actor->GetActorRightVector() * (bRight ? 1.0 : -1.0);
		const FVector Way = Look.bHeld ? (Look.Middle - Shoulder).GetSafeNormal(UE_SMALL_NUMBER, Forward) : Look.ThrowWay.GetSafeNormal(UE_SMALL_NUMBER, Forward);
		if (bRight == Look.bRight || !Look.bBoth)
		{
			// The hand is on a spring of its own, and the thing's weight is on the hand: it is dragged after what swings about,
			// sinks and trembles under a heavy one, draws back, and drives out as it goes.
			const float Heavy = FMath::Clamp(Look.Kg / 300.0f, 0.0f, 1.0f);
			const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
			float Share = 0.80f;
			FVector Want = Way;
			if (Look.bHeld)
			{
				Share = Look.Strength > 1.15f ? 0.45f : FMath::Lerp(0.62f, 0.82f, FMath::Clamp(Look.Strength, 0.0f, 1.0f));
				Want = Way + Look.Go.GetClampedToMaxSize(900.0) * 0.00035 - FVector(0.0, 0.0, 0.10 * Heavy);
				const float Shake = (0.006f + 0.022f * Heavy) * FMath::Clamp(Look.Strength, 0.3f, 1.4f);
				Want += FVector(FMath::PerlinNoise1D(T * 9.0f), FMath::PerlinNoise1D(T * 8.3f + 31.0f), FMath::PerlinNoise1D(T * 10.1f + 67.0f)) * Shake;
			}
			else
			{
				Share = Look.SinceThrow < AbilityThrustSeconds ? 0.98f : 0.75f;
			}
			// Never through the body: ahead of the shoulder line, however far behind it hangs.
			const double Ahead = FVector::DotProduct(Want, Forward);
			Want += Forward * FMath::Max(0.0, 0.15 - Ahead);
			Want = Want.GetSafeNormal(UE_SMALL_NUMBER, Forward) * (Length * Share);
			if (Look.Hand.IsNearlyZero())
			{
				Look.Hand = HandNow.GetLocation() - Shoulder;
			}
			const double Rate = Look.bHeld ? FMath::Lerp(15.0, 9.0, static_cast<double>(Heavy)) : 26.0;
			for (int32 I = 0; I < 3 && Step > 0.0f; ++I)
			{
				Look.HandSpeed += ((Want - Look.Hand) * (Rate * Rate) - Look.HandSpeed * (2.0 * 0.72 * Rate)) * (Step / 3.0);
				Look.Hand += Look.HandSpeed * (Step / 3.0);
			}
			Look.Hand = Look.Hand.GetClampedToMaxSize(Length * 0.985);
		}
		const FTransform C = Mesh->GetComponentTransform();
		const FVector HandAt = Shoulder + Look.Hand + (Look.bBoth ? Across * (Length * 0.06) : FVector::ZeroVector);
		FMakeHumanHandGoal Goal;
		Goal.Alpha = FMath::SmoothStep(0.0f, 1.0f, Look.Arm);
		Goal.Space = EMakeHumanGoalSpace::Component;
		Goal.Target = FTransform(C.InverseTransformPosition(HandAt));
		Goal.bElbowPoint = true;
		Goal.ElbowPoint = C.InverseTransformPosition(FMath::Lerp(Shoulder, HandAt, 0.5) - FVector(0.0, 0.0, 20.0) + Across * 14.0);
		// The open palm toward it, fingers up and spread: as UFreeHandSubsystem turns the hand.
		const FName IndexBone(bRight ? TEXT("index_01_r") : TEXT("index_01_l"));
		const FName PinkyBone(bRight ? TEXT("pinky_01_r") : TEXT("pinky_01_l"));
		const FName MiddleBone(bRight ? TEXT("middle_01_r") : TEXT("middle_01_l"));
		if (Mesh->GetBoneIndex(IndexBone) != INDEX_NONE && Mesh->GetBoneIndex(PinkyBone) != INDEX_NONE && Mesh->GetBoneIndex(MiddleBone) != INDEX_NONE)
		{
			const FVector Fingers = (Mesh->GetSocketLocation(MiddleBone) - HandNow.GetLocation()).GetSafeNormal();
			const FVector Knuckles = (Mesh->GetSocketLocation(IndexBone) - Mesh->GetSocketLocation(PinkyBone)).GetSafeNormal();
			const FVector Palm = FVector::CrossProduct(Fingers, Knuckles) * (bRight ? 1.0 : -1.0);
			FVector FingersWant = FVector::UpVector - Way * Way.Z;
			if (FingersWant.SizeSquared() < 0.04)
			{
				FingersWant = Forward - Way * FVector::DotProduct(Forward, Way);
			}
			if (!Palm.IsNearlyZero() && !Fingers.IsNearlyZero() && !FingersWant.IsNearlyZero())
			{
				const FMatrix Has = FRotationMatrix::MakeFromXZ(Fingers, Palm.GetSafeNormal());
				const FMatrix Want = FRotationMatrix::MakeFromXZ(FingersWant.GetSafeNormal(), Way);
				Goal.Target.SetRotation(C.InverseTransformRotation(Want.ToQuat() * Has.ToQuat().Inverse() * HandNow.GetRotation()));
				Goal.bRotation = true;
			}
		}
		Anim->SetFreeHandGoal(bRight, Goal);
	}
	Look.bArmOut = Look.Arm > 0.0f;
}

void UAbilitySubsystem::DrawPath(FName Key, const colony::ThrowPath& Way, float Strength)
{
	const colony::MindGripView* Grip = FindMyGrip();
	USpellGuideSubsystem* Guides = GetWorld()->GetSubsystem<USpellGuideSubsystem>();
	if (!Grip || !Guides || Way.points.size() < 2)
	{
		return;
	}
	// From where it is drawn to where the sim says it strikes, as wide as what is thrown.
	FSpellGuide Guide;
	Guide.Look = ESpellLook::Mind;
	Guide.Strength = Strength;
	const FGripLook* Look = Looks.Find(AbilityId(Grip->caster));
	const FVector First = ToWorld(Way.points.front().x, Way.points.front().y, Way.points.front().z);
	const FVector Shift = Look ? Look->Middle - First : FVector::ZeroVector;
	Guide.Line.Reserve(static_cast<int32>(Way.points.size()));
	for (size_t I = 0; I < Way.points.size(); ++I)
	{
		const double Left = 1.0 - static_cast<double>(I) / static_cast<double>(Way.points.size() - 1);
		Guide.Line.Add(ToWorld(Way.points[I].x, Way.points[I].y, Way.points[I].z) + Shift * Left);
	}
	const bool bLocked = Way.pawn && Way.hit != colony::kNoEntity;
	Guide.WideCm = FMath::Clamp(Grip->half * 75.0f, 34.0f, 52.0f);
	Guide.bReaches = bLocked || Way.reaches;
	if (Way.lands && bLocked)
	{
		Guide.Target = ToWorld(Way.x, Way.y, Way.z);
		Guide.TargetCm = 80.0f;
	}
	else if (Way.lands)
	{
		// Flat on the floor, the wall or the ceiling it meets, as big as what will strike there.
		Guide.At = ToWorld(Way.x, Way.y, Way.z);
		Guide.Normal = FVector(Way.nx, Way.ny, Way.nz);
		Guide.RadiusCm = FMath::Clamp(Grip->half * 220.0f, 95.0f, 200.0f);
	}
	Guides->Draw(Key, Guide);
}

// ---------------------------------------------------------------------------
// Outlines

void UAbilitySubsystem::SetOutline(bool bOn)
{
	const AProtagonistPawn* Walker = bOn ? GetWalker() : nullptr;
	UCameraComponent* Camera = Walker ? Walker->GetCamera() : nullptr;
	if (Camera == OutlineOn.Get() || !OutlineMaterial)
	{
		return;
	}
	if (UCameraComponent* Old = OutlineOn.Get())
	{
		Old->PostProcessSettings.WeightedBlendables.Array.RemoveAll([this](const FWeightedBlendable& Blend) { return Blend.Object.Get() == OutlineMaterial.Get(); });
	}
	if (Camera)
	{
		Camera->PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, OutlineMaterial.Get()));
	}
	OutlineOn = Camera;
}

void UAbilitySubsystem::MarkPart(UPrimitiveComponent* Part, int32 Stencil)
{
	if (!Part)
	{
		return;
	}
	FMark* Mark = Marks.Find(Part);
	if (!Mark)
	{
		Mark = &Marks.Add(Part);
		Mark->bWas = Part->bRenderCustomDepth;
		Mark->Stencil = Part->CustomDepthStencilValue;
	}
	Mark->Seen = GFrameCounter;
	if (!Part->bRenderCustomDepth)
	{
		Part->SetRenderCustomDepth(true);
	}
	if (Part->CustomDepthStencilValue != Stencil)
	{
		Part->SetCustomDepthStencilValue(Stencil);
	}
}

void UAbilitySubsystem::ClearMarks(bool bAll)
{
	for (auto It = Marks.CreateIterator(); It; ++It)
	{
		if (bAll || It.Value().Seen != GFrameCounter)
		{
			if (UPrimitiveComponent* Part = It.Key().Get())
			{
				Part->SetRenderCustomDepth(It.Value().bWas);
				Part->SetCustomDepthStencilValue(It.Value().Stencil);
			}
			It.RemoveCurrent();
		}
	}
	if (bAll)
	{
		SetOutline(false);
	}
}

void UAbilitySubsystem::MarkParts(const FCandidate& Candidate, int32 Stencil)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::ThingView* View = Source ? Source->GetCurrentSnapshot().find(Candidate.Thing) : nullptr;
	if (!View || !Holder)
	{
		return;
	}
	if (View->category == colony::ThingCategory::Pawn)
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
		const AActor* Actor = Pawns ? Pawns->FindPawn(Candidate.Thing) : nullptr;
		if (!Actor && Animals)
		{
			Actor = Animals->FindAnimal(Candidate.Thing);
		}
		if (Actor)
		{
			TArray<UMeshComponent*> Parts;
			Actor->GetComponents<UMeshComponent>(Parts, true);
			for (UMeshComponent* Part : Parts)
			{
				if (Part && Part->IsVisible())
				{
					MarkPart(Part, Stencil);
				}
			}
		}
		return;
	}
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	if (!Buildings)
	{
		return;
	}
	// It is one instance among many: a stand-in in its place, drawn only into the outline.
	TArray<TPair<UInstancedStaticMeshComponent*, int32>> Drawn;
	Buildings->FindDrawn(*View, Drawn);
	for (const TPair<UInstancedStaticMeshComponent*, int32>& Piece : Drawn)
	{
		FTransform At;
		if (!Piece.Key || !Piece.Key->GetInstanceTransform(Piece.Value, At, true))
		{
			continue;
		}
		if (GhostsUsed >= 40)
		{
			return;
		}
		if (!Ghosts.IsValidIndex(GhostsUsed))
		{
			UStaticMeshComponent* Ghost = NewObject<UStaticMeshComponent>(Holder);
			Ghost->SetMobility(EComponentMobility::Movable);
			Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ghost->SetGenerateOverlapEvents(false);
			Ghost->SetCanEverAffectNavigation(false);
			Ghost->SetCastShadow(false);
			Ghost->SetRenderInMainPass(false);
			Ghost->SetRenderCustomDepth(true);
			Ghost->SetupAttachment(Holder->GetRootComponent());
			Ghost->RegisterComponent();
			Ghosts.Add(Ghost);
		}
		UStaticMeshComponent* Ghost = Ghosts[GhostsUsed++];
		if (Ghost->GetStaticMesh() != Piece.Key->GetStaticMesh())
		{
			Ghost->SetStaticMesh(Piece.Key->GetStaticMesh());
		}
		Ghost->SetWorldTransform(At);
		Ghost->SetCustomDepthStencilValue(Stencil);
		Ghost->SetVisibility(true);
	}
}

void UAbilitySubsystem::DrawMarks()
{
	const int32 GhostsWere = GhostsUsed;
	GhostsUsed = 0;
	const bool bOn = bAiming && OutlineMaterial != nullptr;
	SetOutline(bOn);
	if (bOn)
	{
		for (const FCandidate& C : Candidates)
		{
			if (C.bCan || C.Thing == Chosen)
			{
				MarkParts(C, !C.bCan ? MindArtData::StencilCannot : C.Thing == Chosen ? MindArtData::StencilThis : MindArtData::StencilCan);
			}
		}
		if (bPath && Path.pawn && Path.hit != colony::kNoEntity)
		{
			FCandidate Target;
			Target.Thing = Path.hit;
			MarkParts(Target, MindArtData::StencilTarget);
		}
		if (FocusLock != colony::kNoEntity && FindMyGrip() && !(bPath && Path.hit == FocusLock))
		{
			FCandidate Target;
			Target.Thing = FocusLock;
			MarkParts(Target, MindArtData::StencilTarget);
		}
	}
	for (int32 I = GhostsUsed; I < GhostsWere && Ghosts.IsValidIndex(I); ++I)
	{
		Ghosts[I]->SetVisibility(false);
	}
	if (!Marks.IsEmpty())
	{
		ClearMarks(false);
	}
}

// ---------------------------------------------------------------------------
// What happened

void UAbilitySubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	if (Event.type == colony::EventType::ThingImpact)
	{
		OnImpact(Event, *Source);
		return;
	}
	if (Event.type != colony::EventType::Mind)
	{
		return;
	}
	const FString What = UTF8_TO_TCHAR(Event.message.c_str());
	const FVector At = ToWorld(Event.x, Event.y, Event.z);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	FGripLook* Look = Looks.Find(AbilityId(Event.thing));
	const float Radius = Look ? Look->RadiusCm : 100.0f;
	const TCHAR* Cue = nullptr;
	if (What == TEXT("strain"))
	{
		if (Sounds)
		{
			Sounds->PlayBlow(TEXT("Mind_Strain"), At, 40.0f + 0.5f * static_cast<float>(Event.count), static_cast<float>(Event.count));
		}
	}
	else if (What == TEXT("drag"))
	{
		if (Sounds)
		{
			// Taken hold of anew: the same strain, much softer.
			Sounds->PlayBlow(TEXT("Mind_Strain"), At, 12.0f + 0.1f * static_cast<float>(Event.count), static_cast<float>(Event.count));
		}
	}
	else if (What == TEXT("lift"))
	{
		if (Sounds)
		{
			// The moment it comes free: a chair hops up, a safe tears out of the ground.
			Sounds->PlayBlow(TEXT("Mind_Loose"), At, 20.0f + 0.5f * static_cast<float>(Event.count), static_cast<float>(Event.count));
		}
		if (Blast)
		{
			Blast->AddHazeRing(At, Radius * 0.6f, Radius * 2.6f, 0.4f, 0.22f);
		}
	}
	else if (What == TEXT("throw"))
	{
		Cue = TEXT("Mind_Throw");
		if (Blast)
		{
			// One short hard ring through the air, bigger for more weight; no light, no smoke.
			const float Hard = FMath::Clamp(FMath::Sqrt(static_cast<float>(Event.count) / 75.0f), 0.4f, 2.0f);
			Blast->AddHazeRing(At, Radius * 0.7f, Radius * (3.2f + 1.5f * Hard), 0.32f, 0.55f);
			Blast->AddHazeRing(At, Radius * 0.4f, Radius * (1.8f + Hard), 0.20f, 0.35f);
		}
		if (Look)
		{
			Look->SinceThrow = 0.0f;
			Look->ThrowWay = Look->Go;
			if (const colony::MindGrip* Grip = Source->GetSim()->abilities().gripOf(Event.thing))
			{
				Look->ThrowWay = FVector(Grip->vx, Grip->vy, Grip->vz);
			}
			else if (const colony::FlungBody* Body = Source->GetSim()->flung().find(Event.target))
			{
				Look->ThrowWay = FVector(Body->vx, Body->vy, Body->vz);
			}
			else if (const colony::ThingView* View = Source->GetCurrentSnapshot().find(Event.target))
			{
				Look->ThrowWay = FVector(View->thrownVx, View->thrownVy, View->thrownVz);
			}
		}
		if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>(); Protagonist && Protagonist->GetControlled() == Event.thing)
		{
			if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
			{
				Feel->AddShake(0.7f, 0.18f, 20.0f);
			}
		}
	}
	else if (What == TEXT("broken") || What == TEXT("spent"))
	{
		Cue = TEXT("Mind_Break");
		if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>(); Protagonist && Protagonist->GetControlled() == Event.thing)
		{
			Say(What == TEXT("broken") ? TEXT("Your hold breaks") : TEXT("You can't hold it any longer"));
			if (bAiming)
			{
				StopAiming();
			}
		}
	}
	if (Cue && Sounds)
	{
		Sounds->PlayCue(Cue, At);
	}
}

void UAbilitySubsystem::OnImpact(const colony::Event& Event, const USimSubsystem& Source)
{
	++Stats.Impacts;
	const FString Met = UTF8_TO_TCHAR(Event.message.c_str());
	const FVector At = ToWorld(Event.x, Event.y, Event.z);
	const colony::FlungStuff Stuff = static_cast<colony::FlungStuff>(FMath::Clamp(static_cast<int32>(Event.part), 0, 4));
	if (Met == TEXT("rest"))
	{
		// It lies still where the sim has it now: the loose things' own rule takes over with the last of its motion.
		ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
		const colony::ThingView* View = Source.GetCurrentSnapshot().find(Event.target != colony::kNoEntity ? Event.target : Event.thing);
		if (Loose && View && View->category == colony::ThingCategory::Item)
		{
			Loose->FlingItem(*View, FVector(0.0, 0.0, 12.0), FVector(Random.FRandRange(-0.6f, 0.6f), Random.FRandRange(-0.6f, 0.6f), 0.0));
		}
		return;
	}
	if (Event.amount < 0.8f)
	{
		return;
	}
	// How hard: by what it carries, the root of its energy (a 5 kg brick at 30 m/s and a 180 kg safe at 5 m/s are alike).
	const float Hard = FMath::Sqrt(0.5f * FMath::Max(0.5f, static_cast<float>(Event.count)) * Event.amount * Event.amount);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	const bool bGround = Met == TEXT("ground");
	const bool bWater = Met == TEXT("water");
	if (Blast && Hard > 12.0f)
	{
		const int32 Level = Event.cell.level;
		const EImpactDust Under = bWater ? EImpactDust::Water : bGround ? UBlastFxSubsystem::DustOf(Source, Event.x, Event.y, Level)
			: Stuff == colony::FlungStuff::Wood ? EImpactDust::Wood : EImpactDust::Stone;
		if (bGround && Hard > 60.0f)
		{
			Blast->AddSlamImpact(At, FVector::ZeroVector, FMath::Clamp(Hard / 160.0f, 0.5f, 3.0f), Under);
		}
		else if (Met != TEXT("pawn"))
		{
			Blast->AddSurfaceImpact(At, bGround || bWater ? FVector::UpVector : FVector::ZeroVector, FVector::UpVector, FMath::Clamp(Hard / 45.0f, 0.4f, 4.0f), Under);
		}
	}
	if (Sounds && (Event.amount > 1.6f || Hard > 25.0f))
	{
		const float Kg = static_cast<float>(FMath::Max(1, Event.count));
		if (bWater)
		{
			Sounds->PlayBlow(TEXT("Impact_Water"), At, Hard, Kg, 1.4f);
		}
		else
		{
			// Both have a voice: the thing itself, and under it whatever it struck.
			const FString Struck = AbilityStruck(*Source.GetSim(), *Sounds, Event, Met, At);
			Sounds->PlayBlow(AbilityImpactCue(Stuff, Struck, Hard), At, Hard, Kg);
			Sounds->PlayBlow(TEXT("Hit_Blunt_") + (Struck == TEXT("Sand") || Struck == TEXT("Water") ? FString(TEXT("Dirt")) : Struck), At, Hard, Kg, 0.7f);
			if (Hard > 90.0f)
			{
				Sounds->PlayBlow(TEXT("Mind_Thud"), At, Hard, Kg);  // the weight of it, under the clatter
			}
		}
	}
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : At;
		const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, At)) / 2200.0f, 0.0f, 1.0f);
		const float Shake = Near * FMath::Clamp(Hard / 260.0f, 0.0f, 1.0f);
		if (Shake > 0.05f)
		{
			Feel->AddShake(1.3f * Shake, 0.28f, 17.0f);
		}
	}
}

// ---------------------------------------------------------------------------
// On the screen

void UAbilitySubsystem::DrawBar(const colony::AbilityView* Mine)
{
	const USimSubsystem* Source = Bridge.Get();
	const UTalentMovesSubsystem* Moves = GetWorld()->GetSubsystem<UTalentMovesSubsystem>();
	TArray<FAbilityTile> Tiles;
	if (Moves)
	{
		Moves->GetTiles(Tiles);
	}
	const int32 MoveTiles = Tiles.Num();
	if (Mine && Source)
	{
		for (const colony::AbilityView::One& One : Mine->known)
		{
			FAbilityTile& Tile = Tiles.AddDefaulted_GetRef();
			Tile.Key = Rim3DKeys::GetKeyLabel(ERim3DAction::Ability0);
			Tile.Icon = UTF8_TO_TCHAR(Source->GetSim()->defs().get(One.def).text("icon", "item_sleepershard").c_str());
			Tile.Cost = One.psy > 0.0f ? FString::Printf(TEXT("%.0f"), One.psy) : FString();
			Tile.CooldownLeft = One.cooldownLeft;
			Tile.CooldownFor = One.cooldownFrom;
			Tile.bSelected = bAiming && One.slot == AimSlot;
			Tile.bCanPay = Mine->psy >= One.psy;
			if (const colony::MindGripView* Grip = FindMyGrip(); Grip && One.slot == AimSlot)
			{
				Tile.ActiveLeft = Grip->holdLeft;
				Tile.ActiveFor = Grip->holdMost;
			}
			if (const USpellSubsystem* Spells = GetWorld()->GetSubsystem<USpellSubsystem>())
			{
				Spells->FillTile(One.slot, Tile);  // fireball and thunderbolt: their own key and state
			}
		}
	}
	if (Tiles.IsEmpty())
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const float Side = 46.0f * Scale;
	const float Gap = 6.0f * Scale;
	const float Split = MoveTiles > 0 && Tiles.Num() > MoveTiles ? 12.0f * Scale : 0.0f;
	const float Wide = Side * Tiles.Num() + Gap * (Tiles.Num() - 1) + Split;
	const float KeyRoom = 17.0f * Scale;
	const float Top = Viewport->Pos.y + Viewport->Size.y - 10.0f * Scale - KeyRoom - Side;
	float X = Viewport->Pos.x + (Viewport->Size.x - Wide) * 0.5f;
	const ImU32 Border = ImGui::GetColorU32(ColonyHud::ButtonBorder());
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const FAbilityTile& Tile = Tiles[I];
		X += I == MoveTiles && I > 0 ? Split : 0.0f;
		const ImVec2 A(X, Top);
		const ImVec2 B(X + Side, Top + Side);
		const ImVec2 Centre(X + Side * 0.5f, Top + Side * 0.5f);
		const bool bWorks = Tile.ActiveLeft > 0.0f;
		const bool bWaits = !bWorks && Tile.CooldownLeft > 0.0f;
		const ImU32 Own = ImGui::GetColorU32(ImVec4(Tile.Color.R, Tile.Color.G, Tile.Color.B, 1.0f));
		Draw->AddRectFilled(A, B, IM_COL32(8, 14, 12, 190), 3.0f * Scale);
		HudIcons::Draw(Draw, HudIcons::Get(Tile.Icon, Side), Centre, Side * 0.84f, bWaits || !Tile.bCanPay);
		if (bWaits)
		{
			// The dark runs down the tile as it comes back.
			const float Left = Tile.CooldownFor > 0.0f ? FMath::Clamp(Tile.CooldownLeft / Tile.CooldownFor, 0.0f, 1.0f) : 1.0f;
			Draw->AddRectFilled(ImVec2(A.x, B.y - Side * Left), B, IM_COL32(0, 0, 0, 165), 3.0f * Scale);
			AbilityText(Draw, FString::FromInt(FMath::CeilToInt32(Tile.CooldownLeft)), 20.0f * Scale, Centre, IM_COL32(235, 240, 236, 255), 0.5f);
		}
		if (!Tile.Cost.IsEmpty() && !bWaits)
		{
			AbilityText(Draw, Tile.Cost, 13.0f * Scale, ImVec2(B.x - 4.0f * Scale, B.y - 9.0f * Scale),
				Tile.bCanPay ? IM_COL32(190, 200, 255, 255) : ImGui::GetColorU32(ColonyHud::Bad()), 1.0f);
		}
		if (bWorks && Tile.ActiveFor > 0.0f)
		{
			const float Left = FMath::Clamp(Tile.ActiveLeft / Tile.ActiveFor, 0.0f, 1.0f);
			Draw->AddRectFilled(ImVec2(A.x, B.y - 4.0f * Scale), ImVec2(A.x + Side * Left, B.y), Own);
		}
		Draw->AddRect(A, B, bWorks || Tile.bSelected ? Own : Border, 3.0f * Scale, 0, (bWorks || Tile.bSelected ? 2.5f : 1.2f) * Scale);
		AbilityText(Draw, Tile.Key, 14.0f * Scale, ImVec2(Centre.x, B.y + 9.0f * Scale), ImGui::GetColorU32(ColonyHud::TextDim()), 0.5f);
		X += Side + Gap;
		++Stats.TilesDrawn;
	}
	BarRoom = 10.0f * Scale + KeyRoom + Side + 6.0f * Scale;
	if (Mine && !Mine->known.empty() && Mine->psyMost > 0.0f)
	{
		// Psy: one thin line over the tiles.
		const float Y = Top - 8.0f * Scale;
		const float Half = FMath::Max(Wide * 0.5f, 60.0f * Scale);
		const float Middle = Viewport->Pos.x + Viewport->Size.x * 0.5f;
		const ImVec2 A(Middle - Half, Y);
		const ImVec2 B(Middle + Half, Y + 4.0f * Scale);
		Draw->AddRectFilled(A, B, IM_COL32(8, 14, 12, 190), 2.0f * Scale);
		Draw->AddRectFilled(A, ImVec2(A.x + (B.x - A.x) * FMath::Clamp(Mine->psy / Mine->psyMost, 0.0f, 1.0f), B.y), IM_COL32(150, 140, 235, 235), 2.0f * Scale);
		AbilityText(Draw, FString::Printf(TEXT("%.0f psy"), Mine->psy), 13.0f * Scale, ImVec2(B.x + 6.0f * Scale, Y + 2.0f * Scale), ImGui::GetColorU32(ColonyHud::TextDim()), 0.0f);
		BarRoom += 10.0f * Scale;
	}
	++Stats.BarFrames;
}

void UAbilitySubsystem::DrawReadout(const colony::AbilityView& Mine)
{
	if (!bAiming && NoteFor <= 0.0f)
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!ScopedContext || !PC)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const ImVec2 Middle(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f);
	const ImU32 Bone = ImGui::GetColorU32(ColonyHud::TextMain());
	const ImU32 Dim = ImGui::GetColorU32(ColonyHud::TextDim());
	const ImU32 Bad = ImGui::GetColorU32(ColonyHud::Bad());
	const ImU32 Ember = ImGui::GetColorU32(ColonyHud::Ember());
	if (NoteFor > 0.0f)
	{
		ImVec4 Color = ColonyHud::Ember();
		Color.w = FMath::Clamp(NoteFor * 2.0f, 0.0f, 1.0f);
		AbilityText(Draw, Note, 18.0f * Scale, ImVec2(Middle.x, Middle.y + 118.0f * Scale), ImGui::GetColorU32(Color), 0.5f, true);
	}
	if (!bAiming)
	{
		return;
	}
	const auto OnScreen = [&](const FVector& At, ImVec2& Out)
	{
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(At, Screen, true))
		{
			return false;
		}
		Out = ImVec2(Viewport->Pos.x + static_cast<float>(Screen.X), Viewport->Pos.y + static_cast<float>(Screen.Y));
		return true;
	};
	const colony::MindGripView* Grip = FindMyGrip();
	if (!Grip)
	{
		for (const FCandidate& C : Candidates)
		{
			ImVec2 At;
			const bool bThis = C.Thing == Chosen;
			if ((!C.bCan && !bThis) || !OnScreen(C.At, At))
			{
				continue;
			}
			if (!bThis)
			{
				AbilityText(Draw, AbilityKg(C.Kg), 14.0f * Scale, At, Dim, 0.5f, true);
				continue;
			}
			AbilityText(Draw, C.Kg > 0.0f ? FString::Printf(TEXT("%s   %s"), *C.Name, *AbilityKg(C.Kg)) : C.Name, 19.0f * Scale, ImVec2(At.x, At.y - 34.0f * Scale), C.bCan ? Bone : Bad, 0.5f, true);
			AbilityText(Draw, C.bCan ? FString(TEXT("click to lift")) : C.Why, 15.0f * Scale, ImVec2(At.x, At.y - 14.0f * Scale), C.bCan ? Dim : Bad, 0.5f, true);
		}
		AbilityText(Draw, FString::Printf(TEXT("%s or right button: never mind"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Ability0)), 14.0f * Scale,
			ImVec2(Middle.x, Viewport->Pos.y + Viewport->Size.y - BarRoom - 18.0f * Scale), Dim, 0.5f, true);
		return;
	}
	// How long the hold lasts: a ring round the crosshair that runs out, red over its last second.
	const float Left = Grip->holdMost > 0.0f ? FMath::Clamp(Grip->holdLeft / Grip->holdMost, 0.0f, 1.0f) : 0.0f;
	const float Radius = 27.0f * Scale;
	const float From = -UE_HALF_PI;
	Draw->PathArcTo(Middle, Radius, 0.0f, UE_TWO_PI, 48);
	Draw->PathStroke(IM_COL32(0, 0, 0, 90), 0, 3.5f * Scale);
	if (Left > 0.0f)
	{
		Draw->PathArcTo(Middle, Radius, From, From + UE_TWO_PI * Left, 48);
		Draw->PathStroke(Grip->holdLeft < 1.0f ? Bad : IM_COL32(200, 214, 255, 235), 0, 2.4f * Scale);
	}
	Draw->AddCircleFilled(Middle, 2.2f * Scale, IM_COL32(225, 232, 255, 240));
	// What it weighs and how fast it would leave, beside the ring.
	const float X = Middle.x + Radius + 14.0f * Scale;
	AbilityText(Draw, bDragging ? FString::Printf(TEXT("%s   dragging, %.1f m/s"), *AbilityKg(Grip->kg), Grip->dragSpeed) : FString::Printf(TEXT("%s   %.0f m/s"), *AbilityKg(Grip->kg), Grip->throwSpeed), 16.0f * Scale, ImVec2(X, Middle.y - 10.0f * Scale), Bone, 0.0f, true);
	AbilityText(Draw, bPath && !Path.reaches ? FString(TEXT("out of reach")) : bPath && Path.lands ? FString::Printf(TEXT("%.0f m"), Path.metres) : FString(TEXT("open air")), 14.0f * Scale,
		ImVec2(X, Middle.y + 9.0f * Scale), bPath && !Path.reaches ? Bad : Dim, 0.0f, true);
	// And at the place it strikes, what that does.
	const USimSubsystem* Source = Bridge.Get();
	const auto Label = [&](const colony::ThrowPath& Way, const TCHAR* Before)
	{
		ImVec2 At;
		if (!Source || !Way.lands || Way.hit == colony::kNoEntity || Way.damage < 1.0f || !OnScreen(ToWorld(Way.x, Way.y, Way.z), At))
		{
			return;
		}
		const colony::ThingView* View = Source->GetCurrentSnapshot().find(Way.hit);
		FString Name = View && Way.pawn ? UProtagonistSubsystem::ColonistLabel(*Source->GetSim(), Way.hit) : FString();
		if (Name.IsEmpty() && View && View->def.valid())
		{
			Name = UTF8_TO_TCHAR(Source->GetSim()->defs().get(View->def).label().c_str());
		}
		// Clear of the ring and its numbers when it is right behind them.
		At.y = FMath::Abs(At.y - Middle.y) < 60.0f * Scale && FMath::Abs(At.x - Middle.x) < 160.0f * Scale ? Middle.y - 62.0f * Scale : At.y - 50.0f * Scale;
		AbilityText(Draw, Before + Name, 16.0f * Scale, At, Way.pawn ? Ember : Bone, 0.5f, true);
		const FString Hurt = Grip->person ? FString::Printf(TEXT("about %.0f damage, %.0f to the one thrown"), Way.damage, Way.selfDamage) : FString::Printf(TEXT("about %.0f damage"), Way.damage);
		AbilityText(Draw, Hurt, 14.0f * Scale, ImVec2(At.x, At.y + 17.0f * Scale), Dim, 0.5f, true);
	};
	if (bPath)
	{
		Label(Path, TEXT(""));
	}
	if (bFocusPath && bFocusChosen)
	{
		Label(FocusPath, TEXT("right click: "));
	}
	const auto Key = [](ERim3DAction Action) { return Rim3DKeys::GetKeyLabel(Action); };
	const float Foot = Viewport->Pos.y + Viewport->Size.y - BarRoom - 18.0f * Scale;
	AbilityText(Draw, FString::Printf(TEXT("left click: throw at the crosshair    right click: throw at %s    %s: set down gently"),
		bFocusChosen ? TEXT("your target") : TEXT("whoever is nearest"), *Key(ERim3DAction::Ability0)), 14.0f * Scale, ImVec2(Middle.x, Foot - 21.0f * Scale), Dim, 0.5f, true);
	AbilityText(Draw, bDragging ? FString::Printf(TEXT("%s %s %s %s: move it    wheel: up or down    %s: leave it there"), *Key(ERim3DAction::MoveForward), *Key(ERim3DAction::MoveLeft), *Key(ERim3DAction::MoveBack),
			*Key(ERim3DAction::MoveRight), *Key(ERim3DAction::Jump))
		: Grip->placed ? FString::Printf(TEXT("%s: move it again"), *Key(ERim3DAction::Jump))
		: FString::Printf(TEXT("%s: move it slowly    wheel: nearer or farther"), *Key(ERim3DAction::Jump)), 14.0f * Scale, ImVec2(Middle.x, Foot), bDragging ? Bone : Dim, 0.5f, true);
	(void)Mine;
}
