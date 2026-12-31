#include "MartialSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#include "AbilitySubsystem.h"
#include "ActionBar.h"
#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "FreeHandSubsystem.h"
#include "GroundMarkerSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "RideDraw.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SoundSubsystem.h"
#include "SpellSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

namespace
{
	constexpr int32 MartialSlotFirst = 24;  // of the ability bar (SpellSubsystem has those before)
	constexpr int32 MartialSlotLast = 27;
	constexpr float MartialAimFar = 120.0f;       // metres the crosshair reaches
	constexpr float MartialSpraySeconds = 0.05f;  // between two puffs off the ground
	constexpr float MartialBlowWeight = 80.0f;    // kg behind it, for the sounds

	FLinearColor MartialColor(int32 Slot)
	{
		switch (Slot)
		{
		case 24: return FLinearColor(0.96f, 0.78f, 0.40f);
		case 25: return FLinearColor(0.93f, 0.55f, 0.28f);
		case 26: return FLinearColor(0.86f, 0.86f, 0.80f);
		default: return FLinearColor(0.62f, 0.86f, 0.84f);
		}
	}

	/** Shows where it goes while the key is held. */
	bool MartialIsAimed(colony::AbilityKind Kind) { return Kind == colony::AbilityKind::Leap || Kind == colony::AbilityKind::SteelWind; }
}

bool UMartialSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UMartialSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMartialSubsystem, STATGROUP_Tickables);
}

void UMartialSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UMartialSubsystem::OnSimEvent);
	}
}

void UMartialSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	StopAiming();
	if (bMouseTaken)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
		bMouseTaken = false;
	}
	Super::Deinitialize();
}

const colony::MartialView* UMartialSubsystem::Find(const colony::Snapshot& Snapshot, colony::Entity Pawn)
{
	for (const colony::MartialView& View : Snapshot.martial)
	{
		if (View.pawn == Pawn)
		{
			return &View;
		}
	}
	return nullptr;
}

bool UMartialSubsystem::Carries(const colony::Snapshot& Snapshot, colony::Entity Pawn)
{
	const colony::MartialView* View = Find(Snapshot, Pawn);
	return View && View->kind != static_cast<uint8>(colony::AbilityKind::Whirlwind);
}

bool UMartialSubsystem::GetWhirlYaw(const USimSubsystem& Source, colony::Entity Pawn, float& OutYaw)
{
	const colony::MartialView* Now = Find(Source.GetCurrentSnapshot(), Pawn);
	if (!Now || Now->turnsPerSecond <= 0.0f)
	{
		return false;
	}
	const colony::MartialView* Before = Find(Source.GetPreviousSnapshot(), Pawn);
	const float From = Before && Before->ability == Now->ability && Before->angle <= Now->angle ? Before->angle : Now->angle;
	const float Angle = FMath::Atan2(Now->dy, Now->dx) + FMath::Lerp(From, Now->angle, FMath::Clamp(Source.GetBlendAlpha(), 0.0f, 1.0f));
	OutYaw = FRotator::NormalizeAxis(FMath::RadiansToDegrees(Angle));
	return true;
}

const colony::AbilityView* UMartialSubsystem::FindMine() const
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

AProtagonistPawn* UMartialSubsystem::GetWalker() const
{
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
}

const colony::AbilityDef* UMartialSubsystem::DefOf(int32 Slot) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	if (!Source || !Mine)
	{
		return nullptr;
	}
	for (const colony::AbilityView::One& One : Mine->known)
	{
		if (One.slot == Slot)
		{
			return Source->GetSim()->abilities().find(One.name);
		}
	}
	return nullptr;
}

ERim3DAction UMartialSubsystem::KeyOf(int32 Slot) const
{
	const colony::AbilityDef* Def = DefOf(Slot);
	return Def ? Rim3DBar::ActionOf(FString(TEXT("ability:")) + UTF8_TO_TCHAR(Def->defName.c_str())) : ERim3DAction::Count;
}

bool UMartialSubsystem::FillTile(int32 Slot, FAbilityTile& Tile) const
{
	if (Slot < MartialSlotFirst || Slot > MartialSlotLast)
	{
		return false;
	}
	Tile.Color = MartialColor(Slot);
	Tile.bSelected = AimSlot == Slot;
	const colony::AbilityView* Mine = FindMine();
	const colony::AbilityDef* Def = Mine ? DefOf(Slot) : nullptr;
	const colony::MartialView* Move = Def ? Find(Bridge->GetCurrentSnapshot(), Mine->pawn) : nullptr;
	if (Move && Move->ability == Def->def)
	{
		Tile.bSelected = true;
		if (Move->turnsPerSecond > 0.0f)
		{
			Tile.ActiveFor = 1.0f;
			Tile.ActiveLeft = FMath::Max(1.0f - Move->phaseT, 0.02f);
		}
	}
	return true;
}

void UMartialSubsystem::StopAiming()
{
	AimSlot = -1;
	Lock = colony::kNoEntity;
}

void UMartialSubsystem::Send(colony::AbilityAction Action, int32 Slot)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	const colony::AbilityDef* Def = DefOf(Slot);
	if (!Source || !Mine || !Def)
	{
		return;
	}
	colony::AbilityCommand Command;
	Command.action = Action;
	Command.pawn = Mine->pawn;
	Command.key = Def->defName;
	Command.target = Lock;
	Command.aimX = static_cast<float>(AimPoint.X);
	Command.aimY = static_cast<float>(AimPoint.Y);
	Command.aimZ = static_cast<float>(AimPoint.Z);
	Command.open = bOpen;
	Source->Submit(std::move(Command));
	++Stats.CommandsSent;
}

void UMartialSubsystem::UseForTest(int32 Slot, const FVector& At)
{
	AimPoint = At;
	bOpen = false;
	Lock = colony::kNoEntity;
	Send(colony::AbilityAction::Cast, Slot);
}

// Where the crosshair is, whom it is on, or whom they are locked on to.
void UMartialSubsystem::Aim(int32 Slot)
{
	const USimSubsystem* Source = Bridge.Get();
	const AProtagonistPawn* Walker = GetWalker();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const colony::ThingView* Me = Sim && Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
	const colony::AbilityDef* Def = DefOf(Slot);
	if (!Me || !Def)
	{
		return;
	}
	const FVector Way = Walker->GetViewDirection().GetSafeNormal();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	Lock = Protagonist ? Protagonist->GetFocusTarget() : colony::kNoEntity;
	if (Def->kind == colony::AbilityKind::Dash || Def->kind == colony::AbilityKind::Whirlwind)
	{
		AimPoint = Way;
		bOpen = true;
		return;
	}
	const FVector Eye = (Walker->GetViewLocation() + Way * Walker->GetEffectiveArmLength() - Source->GetWorldOrigin()) / 100.0;
	const FVector To = Eye + Way * static_cast<double>(MartialAimFar);
	const colony::CellPos Own{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
	const colony::TraceHit Hit = Sim->combat().trace(static_cast<float>(Eye.X), static_cast<float>(Eye.Y), static_cast<float>(Eye.Z),
		static_cast<float>(To.X), static_cast<float>(To.Y), static_cast<float>(To.Z), 0, Me->id, Own, true);
	const colony::ThingView* Met = Hit.thing != colony::kNoEntity ? Source->GetCurrentSnapshot().find(Hit.thing) : nullptr;
	if (Met && Met->category == colony::ThingCategory::Pawn && !Met->dead)
	{
		Lock = Met->id;
	}
	FVector Spot = Hit.kind == colony::ProjectileHitKind::None ? To : FVector(Hit.x, Hit.y, Hit.z);
	bOpen = false;
	// Never farther than it goes.
	const FVector2D Feet(Me->x, Me->y);
	const FVector2D Flat = FVector2D(Spot) - Feet;
	const double Most = static_cast<double>(Def->range) - 0.1;
	if (Flat.Size() > Most)
	{
		Spot = FVector(Feet + Flat.GetSafeNormal() * Most, Spot.Z);
	}
	Spot.Z = Sim->map().heightAt(static_cast<float>(Spot.X), static_cast<float>(Spot.Y), Me->level);
	AimPoint = Spot;
}

void UMartialSubsystem::DrawAim(int32 Slot)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	const colony::AbilityDef* Def = DefOf(Slot);
	UGroundMarkerSubsystem* Markers = GetWorld()->GetSubsystem<UGroundMarkerSubsystem>();
	if (!Source || !Mine || !Def || !Markers)
	{
		return;
	}
	const colony::MartialSystem& Arts = Source->GetSim()->martial();
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	if (Def->kind == colony::AbilityKind::Leap)
	{
		const colony::MartialNumbers* Numbers = Arts.numbers(Def->defName);
		const colony::ThingView* Whom = Lock != colony::kNoEntity ? Snapshot.find(Lock) : nullptr;
		const FVector At = Whom ? FVector(Whom->x, Whom->y, Whom->z) : AimPoint;
		Markers->Draw(TEXT("MartialLeap"), Source->GetWorldOrigin() + At * 100.0, 100.0f * (Numbers ? Numbers->radius : 3.5f), EGroundMarkerStyle::Target);
		++Stats.MarkerFrames;
		return;
	}
	static const TCHAR* const MartialMarks[] = {TEXT("MartialMarkA"), TEXT("MartialMarkB"), TEXT("MartialMarkC"), TEXT("MartialMarkD"), TEXT("MartialMarkE")};
	const std::vector<colony::Entity> Marks = Arts.marks(Mine->pawn, *Def, Lock);
	int32 Drawn = 0;
	for (const colony::Entity One : Marks)
	{
		const colony::ThingView* Whom = Snapshot.find(One);
		if (Whom && Drawn < 5)
		{
			// The first is the largest: that is the order they go in.
			Markers->Draw(MartialMarks[Drawn], Source->GetWorldOrigin() + FVector(Whom->x, Whom->y, Whom->z) * 100.0, 78.0f - 7.0f * static_cast<float>(Drawn),
				EGroundMarkerStyle::Danger);
			++Drawn;
		}
	}
	Stats.MarkerFrames += Drawn > 0 ? 1 : 0;
}

void UMartialSubsystem::Press(int32 Slot)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	const colony::AbilityDef* Def = DefOf(Slot);
	UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
	const USpellSubsystem* Spells = GetWorld()->GetSubsystem<USpellSubsystem>();
	if (!Source || !Mine || !Def || !Abilities)
	{
		return;
	}
	if (const colony::MartialView* Move = Find(Source->GetCurrentSnapshot(), Mine->pawn))
	{
		if (Move->ability == Def->def && Def->kind == colony::AbilityKind::Whirlwind)
		{
			Send(colony::AbilityAction::PutOut, Slot);  // enough of it
		}
		return;
	}
	if (Abilities->IsAiming() || (Spells && Spells->IsAiming()))
	{
		return;  // one thing at a time
	}
	const colony::ThingView* Me = Source->GetCurrentSnapshot().find(Mine->pawn);
	const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
	if (!Me || Me->dead || Me->downed || Me->knockedDown || RideDraw::Rides(*Me) || (FreeHand && FreeHand->IsOn()))
	{
		Abilities->Tell(TEXT("You need to be on your feet for that"));
		return;
	}
	for (const colony::AbilityView::One& One : Mine->known)
	{
		if (One.slot != Slot)
		{
			continue;
		}
		if (One.charges <= 0 && One.cooldownLeft > 0.0f)
		{
			Abilities->Tell(FString::Printf(TEXT("Your body needs %d more seconds"), FMath::CeilToInt32(One.cooldownLeft)));
			return;
		}
		if (Mine->focus < One.focus)
		{
			Abilities->Tell(FString::Printf(TEXT("That takes %.0f focus, you have %.0f"), One.focus, Mine->focus));
			return;
		}
	}
	Aim(Slot);
	if (MartialIsAimed(Def->kind))
	{
		AimSlot = Slot;
		return;
	}
	Send(colony::AbilityAction::Cast, Slot);
}

void UMartialSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("martial arts");
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		StopAiming();
		return;
	}
	const colony::AbilityView* Mine = FindMine();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bKeys = Mine && PC && !Rim3DKeys::AreGameKeysBlocked() && Source->GetSpeed() != 0;
	if (bKeys)
	{
		for (int32 Slot = MartialSlotFirst; Slot <= MartialSlotLast; ++Slot)
		{
			if (Rim3DKeys::WasPressed(PC, KeyOf(Slot)))
			{
				Press(Slot);
			}
		}
	}
	if (AimSlot >= 0)
	{
		const colony::ThingView* Me = Mine ? Source->GetCurrentSnapshot().find(Mine->pawn) : nullptr;
		if (!bKeys || !Me || Me->dead || Me->downed || Me->knockedDown || PC->WasInputKeyJustPressed(EKeys::RightMouseButton) || PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			StopAiming();
		}
		else
		{
			Aim(AimSlot);
			if (Rim3DKeys::WasReleased(PC, KeyOf(AimSlot)) || !Rim3DKeys::IsDown(PC, KeyOf(AimSlot)))
			{
				Send(colony::AbilityAction::Cast, AimSlot);
				StopAiming();
			}
			else
			{
				DrawAim(AimSlot);
			}
		}
	}
	// The right button that called it off must not raise the shield as well.
	if (AimSlot >= 0 && !bMouseTaken)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, true);
		bMouseTaken = true;
	}
	else if (AimSlot < 0 && bMouseTaken && !(PC && PC->IsInputKeyDown(EKeys::RightMouseButton)))
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
		bMouseTaken = false;
	}
	DrawMoves(Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime));
}

// Dust from under the feet of whoever dashes or whirls.
void UMartialSubsystem::DrawMoves(float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	if (Snapshot.martial.empty())
	{
		return;
	}
	const colony::AbilityView* Mine = FindMine();
	SprayIn -= DeltaTime * static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const bool bSpray = SprayIn <= 0.0f;
	SprayIn = bSpray ? MartialSpraySeconds : SprayIn;
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	for (const colony::MartialView& View : Snapshot.martial)
	{
		if (Mine && View.pawn == Mine->pawn)
		{
			++Stats.MoveFrames;
			Stats.MostBlur = FMath::Max(Stats.MostBlur, View.fast);
		}
		const colony::ThingView* Who = Snapshot.find(View.pawn);
		FVector At;
		if (Rim3DSlowTime::IsStopped(GetWorld()) && !Rim3DSlowTime::IsFree(GetWorld(), View.pawn))
		{
			continue;  // time stands still for them
		}
		if (!bSpray || !Blast || !Who || View.fast <= 0.05f || View.kind == static_cast<uint8>(colony::AbilityKind::Leap) || !Source->GetBlendedLocation(View.pawn, At))
		{
			continue;
		}
		const bool bWhirls = View.turnsPerSecond > 0.0f;
		const float Turn = FMath::Atan2(View.dy, View.dx) + View.angle;
		// A whirl throws it out sideways, a dash back.
		const FVector Going = bWhirls ? FVector(-FMath::Sin(Turn), FMath::Cos(Turn), 0.0) * 500.0 : FVector(View.dx, View.dy, 0.0) * 1100.0;
		Blast->AddFootSpray(At, Going, bWhirls ? 0.9f : 1.6f, UBlastFxSubsystem::DustOf(*Source, Who->x, Who->y, Who->level));
		if (Wind && View.kind == static_cast<uint8>(colony::AbilityKind::Dash))
		{
			// The air it drags along: grass, leaves, hair and smoke beside its way.
			const colony::AbilityDef* Def = Source->GetSim() ? Source->GetSim()->abilities().find(Source->GetSim()->defs().get(View.ability).defName()) : nullptr;
			const colony::MartialNumbers* Numbers = Def ? Source->GetSim()->martial().numbers(Def->defName) : nullptr;
			if (Numbers && Numbers->wind > 0.0f && Numbers->wake > 0.0f)
			{
				Wind->Blow(At + FVector(0.0, 0.0, 60.0), Numbers->wake * (0.6f + 0.1f * FMath::Min(Numbers->wind, 12.0f)), false);
			}
		}
	}
}

void UMartialSubsystem::Shake(const FVector& At, float Degrees, float Seconds) const
{
	UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Feel || !PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At)) / 2500.0f, 0.0f, 1.0f);
	if (Near > 0.05f)
	{
		Feel->AddShake(Degrees * Near, Seconds, 18.0f);
	}
}

void UMartialSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Martial || !Source || !Source->GetSim())
	{
		return;
	}
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	const auto Play = [Sounds, &At](const FString& Cue, float Hard, float Share)
	{
		if (Sounds)
		{
			Sounds->PlayBlow(Cue, At, Hard, MartialBlowWeight, Share);
		}
	};
	const std::string& What = Event.message;
	if (What == "go" || What == "flash")
	{
		// The air tears as they set off.
		Play(TEXT("Swing_Heavy"), What == "go" ? 150.0f : 190.0f, 1.0f);
		Play(TEXT("Swing_Spear"), 160.0f, 0.8f);
	}
	else if (What == "swing")
	{
		Play(TEXT("Swing_Heavy"), 130.0f, 0.9f);
	}
	else if (What == "through" || What == "shove")
	{
		// The blow itself is heard with the others (EventType::MeleeHit); this is the body that runs into them.
		Play(TEXT("Mind_Thud"), 60.0f + 6.0f * Event.amount, 0.7f);
		Shake(At, What == "through" ? 0.9f : 0.6f, 0.22f);
		++Stats.Hits;
	}
	else if (What == "stopped")
	{
		Play(TEXT("Mind_Thud"), 140.0f, 1.0f);
		Play(TEXT("Hit_Blunt_") + (Sounds ? Sounds->SurfaceAt(At, Event.cell.level) : FString(TEXT("Dirt"))), 120.0f, 0.8f);
		Shake(At, 1.5f, 0.3f);
		++Stats.Hits;
	}
	else if (What == "clang")
	{
		Play(TEXT("Melee_Clang"), 110.0f, 0.8f);
		Shake(At, 0.5f, 0.15f);
		++Stats.Hits;
	}
	else if (What == "land")
	{
		const FString Ground = Sounds ? Sounds->SurfaceAt(At, Event.cell.level) : FString(TEXT("Dirt"));
		Play(TEXT("Mind_Thud"), 220.0f, 1.0f);
		Play(TEXT("Hit_Blunt_") + (Ground == TEXT("Sand") || Ground == TEXT("Water") ? FString(TEXT("Dirt")) : Ground), 200.0f, 1.0f);
		if (Blast)
		{
			Blast->AddSlamImpact(At, FVector::UpVector, 1.1f, UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level));
		}
		Shake(At, 2.2f, 0.4f);
		++Stats.Landings;
	}
}
