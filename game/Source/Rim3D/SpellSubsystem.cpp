#include "SpellSubsystem.h"

#include "Algo/Count.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "AbilitySubsystem.h"
#include "ActionBar.h"
#include "ArcaneFxSubsystem.h"
#include "BlastFxSubsystem.h"
#include "BodyTubes.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FreeHandSubsystem.h"
#include "GravitySubsystem.h"
#include "PortalSubsystem.h"
#include "KeyBindings.h"
#include "LightningBoltSubsystem.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "RideDraw.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SlowTime.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "SpellGuideSubsystem.h"
#include "SurgeSubsystem.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Portals.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"

#include <algorithm>
#include <string>

namespace
{
	constexpr float SpellAimFar = 220.0f;          // metres the crosshair reaches
	constexpr float SpellFireRadius = 0.72f;       // the fire's own radius for a ball that size: its tongues reach half as far again
	constexpr uint32 SpellThrownKey = 0x80000000u;
	constexpr float SpellTapSeconds = 0.2f;        // a key let go sooner than this was tapped
	constexpr float SpellSlowTime = 0.2f;          // the world's pace while a knell is shared out
	constexpr float SpellSlowSeconds = 3.0f;       // real ones, at most
	constexpr float SpellBlinkSeconds = 0.3f;      // the body shows that it blinked
	/** The places of the bar that are spells, from the first to the last: a new spell needs no line here. */
	constexpr int32 SpellSlotFirst = 6;
	constexpr int32 SpellSlotLast = 34;
	bool SpellIsSlot(int32 Slot) { return Slot >= SpellSlotFirst && Slot <= SpellSlotLast && !(Slot >= 24 && Slot <= 27) && Slot != 32 && Slot != 33; }  // 24 to 27, 32 and 33 are martial arts (UMartialSubsystem)
	constexpr float SpellDoorNear = 4.0f;          // metres: the least a door in the air is sent off
	constexpr float SpellDoorNotch = 1.09f;        // the wheel's step, times the distance

	const TCHAR* const SpellSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	uint32 SpellId(colony::Entity Thing) { return static_cast<uint32>(entt::to_integral(Thing)); }

	FLinearColor SpellColor(int32 Slot)
	{
		switch (Slot)
		{
		case 6: return FLinearColor(0.72f, 0.56f, 1.0f);
		case 7: return FLinearColor(0.62f, 0.90f, 1.0f);
		case 8: return FLinearColor(1.0f, 0.55f, 0.20f);
		case 9: return FLinearColor(0.55f, 0.70f, 1.0f);
		case 10: return FLinearColor(1.0f, 0.76f, 0.42f);
		case 11: return FLinearColor(0.46f, 0.80f, 1.0f);
		case 13: return FLinearColor(0.72f, 0.70f, 0.62f);
		case 14: return FLinearColor(0.66f, 0.78f, 1.0f);
		case 15: return FLinearColor(0.80f, 0.92f, 0.95f);
		case 16: return FLinearColor(0.62f, 0.66f, 0.72f);
		case 21: return FLinearColor(0.86f, 0.88f, 0.90f);
		case 20: return FLinearColor(0.84f, 0.88f, 0.90f);
		case 18: return FLinearColor(1.0f, 0.44f, 0.16f);
		case 19: return FLinearColor(1.0f, 0.62f, 0.14f);
		case 22: return FLinearColor(0.62f, 0.50f, 0.26f);
		case 23: return FLinearColor(1.0f, 0.42f, 0.14f);
		case 17: return FLinearColor(0.66f, 0.40f, 1.0f);
		case 28: return FLinearColor(0.46f, 0.82f, 1.0f);
		case 29: return FLinearColor(0.58f, 0.80f, 0.96f);
		case 30: return FLinearColor(0.56f, 0.30f, 1.0f);
		case 31: return FLinearColor(0.60f, 0.88f, 1.0f);
		case 34: return FLinearColor(0.20f, 0.70f, 0.72f);
		default: return FLinearColor(0.40f, 0.44f, 0.72f);
		}
	}

	bool SpellColorIsFlight(int32 Slot) { return Slot == 15; }

	/** Grows in a hand till it is thrown: a fireball, a frostbolt, a shadowbolt. */
	bool SpellIsHeld(colony::AbilityKind Kind) { return Kind == colony::AbilityKind::Fireball || Kind == colony::AbilityKind::Frostbolt || Kind == colony::AbilityKind::Shadowbolt; }
	/** Comes out of the ground, or opens over it for a while, and asks SpellSystem::canOpen. */
	bool SpellOpensSpot(colony::AbilityKind Kind) { return Kind == colony::AbilityKind::DarkZone || Kind == colony::AbilityKind::Twister || Kind == colony::AbilityKind::Singularity || Kind == colony::AbilityKind::Meteor || Kind == colony::AbilityKind::Blizzard; }
	/** Comes down on a spot that is picked first. */
	bool SpellTakesSpot(colony::AbilityKind Kind) { return Kind == colony::AbilityKind::Thunderbolt || Kind == colony::AbilityKind::DimensionalDoor || SpellOpensSpot(Kind); }
	/** A tap casts it at what the crosshair is on; held, it shows first what it would do, and goes when the key is let go. */
	bool SpellIsTapped(colony::AbilityKind Kind) { return Kind == colony::AbilityKind::Blink || Kind == colony::AbilityKind::Roots; }
	bool SpellIs(uint8 Kind, colony::AbilityKind Which) { return Kind == static_cast<uint8>(Which); }
	/** Goes from the caster the moment it is ready: a shockwave, a blast wave, a dragon's breath (USurgeSubsystem draws them), a crushing wave
	    (UWaveSubsystem). */
	bool SpellRushes(colony::AbilityKind Kind) { return Kind == colony::AbilityKind::Shockwave || Kind == colony::AbilityKind::BlastWave || Kind == colony::AbilityKind::DragonBreath || Kind == colony::AbilityKind::Wave; }

	const colony::SpellCastView* SpellCastOf(const colony::Snapshot& Snapshot, colony::Entity Caster)
	{
		for (const colony::SpellCastView& View : Snapshot.spellCasts)
		{
			if (View.caster == Caster)
			{
				return &View;
			}
		}
		return nullptr;
	}

	/** The body that is drawn for this caster, if it has arms to cast with. */
	const USkeletalMeshComponent* SpellArmsOf(const UWorld& World, colony::Entity Caster, const ASimPawnActor*& OutActor)
	{
		const USimPawnSubsystem* Pawns = World.GetSubsystem<USimPawnSubsystem>();
		OutActor = Pawns ? Pawns->FindPawn(Caster) : nullptr;
		const USkeletalMeshComponent* Mesh = OutActor ? OutActor->GetMakeHumanMesh() : nullptr;
		const bool bArms = Mesh && Mesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE;
		return bArms ? Mesh : nullptr;
	}

	/** Shoulder to wrist along the drawn arm, cm. */
	double SpellArmLength(const USkeletalMeshComponent& Mesh)
	{
		const FVector Elbow = Mesh.GetSocketLocation(TEXT("lowerarm_r"));
		return FMath::Max(FVector::Dist(Mesh.GetSocketLocation(TEXT("upperarm_r")), Elbow) + FVector::Dist(Elbow, Mesh.GetSocketLocation(TEXT("hand_r"))), 5.0);
	}

	/** Light text with a dark strip behind it, its middle at `At`. */
	void SpellText(ImDrawList* Draw, const FString& Value, float Size, const ImVec2& At, ImU32 Color)
	{
		const FTCHARToUTF8 Utf8(*Value);
		const char* End = Utf8.Get() + Utf8.Length();
		ImFont* Font = ImGui::GetFont();
		const ImVec2 Room = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get(), End);
		const ImVec2 From(At.x - Room.x * 0.5f, At.y - Room.y * 0.5f);
		Draw->AddRectFilled(ImVec2(From.x - Size * 0.4f, From.y - Size * 0.05f), ImVec2(From.x + Room.x + Size * 0.4f, From.y + Room.y + Size * 0.05f), IM_COL32(8, 14, 12, 135), Size * 0.2f);
		Draw->AddText(Font, Size, ImVec2(From.x + 1.0f, From.y + 1.0f), IM_COL32(0, 0, 0, 215), Utf8.Get(), End);
		Draw->AddText(Font, Size, From, Color, Utf8.Get(), End);
	}
}

bool USpellSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USpellSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USpellSubsystem, STATGROUP_Tickables);
}

void USpellSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Random.Initialize(24128);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &USpellSubsystem::OnSimEvent);
	}
}

void USpellSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	if (bMouseTaken)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::Attack, false);
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
	}
	SlowWorld(false);
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Hands.Reset();
	Balls.Reset();
	Super::Deinitialize();
}

FVector USpellSubsystem::ToWorld(float X, float Y, float Z) const
{
	const USimSubsystem* Source = Bridge.Get();
	return (Source ? Source->GetWorldOrigin() : FVector::ZeroVector) + FVector(X, Y, Z) * 100.0;
}

AProtagonistPawn* USpellSubsystem::GetWalker() const
{
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
}

const colony::AbilityView* USpellSubsystem::FindMine() const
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

const colony::SpellCastView* USpellSubsystem::FindMyCast() const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	return Source && Mine ? SpellCastOf(Source->GetCurrentSnapshot(), Mine->pawn) : nullptr;
}

const colony::AbilityDef* USpellSubsystem::DefOf(int32 Slot) const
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

bool USpellSubsystem::GetFacing(colony::Entity Pawn, float& OutYaw) const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || Source->GetCurrentSnapshot().spellCasts.empty())
	{
		return false;
	}
	const colony::SpellCastView* Spell = SpellCastOf(Source->GetCurrentSnapshot(), Pawn);
	if (!Spell || SpellIs(Spell->kind, colony::AbilityKind::TimeStop) || SpellIs(Spell->kind, colony::AbilityKind::Thunderbolt) || SpellIs(Spell->kind, colony::AbilityKind::Levitation))
	{
		return false;  // lightning is called with the arm alone, and flying isn't aimed at all: they look and run where they like
	}
	const AProtagonistPawn* Walker = GetWalker();
	if (Walker && Walker->GetThing() == Pawn && !bScripted)
	{
		OutYaw = Walker->GetYaw();  // with the view, as with a gun up
		return true;
	}
	const FVector Toward = TowardOf(*Spell);
	if (Toward.Size2D() < 0.1)
	{
		return false;
	}
	OutYaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Toward.Y, Toward.X)));
	return true;
}

FVector USpellSubsystem::TowardOf(const colony::SpellCastView& Spell) const
{
	const FVector Spot(Spell.spotX, Spell.spotY, Spell.spotZ);
	const USimSubsystem* Source = Bridge.Get();
	const colony::SpellCast* Held = Source && Source->GetSim() ? Source->GetSim()->spells().castOf(Spell.caster) : nullptr;
	if (SpellIs(Spell.kind, colony::AbilityKind::ColdCone) || SpellRushes(static_cast<colony::AbilityKind>(Spell.kind)) || SpellIs(Spell.kind, colony::AbilityKind::PsychicScream) || (Held && Held->open))
	{
		return Spot.GetSafeNormal();  // the spot is the way it goes
	}
	const colony::ThingView* Whom = Held && Held->lock != colony::kNoEntity ? Source->GetCurrentSnapshot().find(Held->lock) : nullptr;
	const FVector To = Whom ? FVector(Whom->x, Whom->y, Whom->z + 1.1) : Spot;
	const FVector Off = To - FVector(Spell.x, Spell.y, Spell.z);
	return Off.Size2D() < 0.3 ? FVector::ZeroVector : Off.GetSafeNormal();
}

bool USpellSubsystem::FillTile(int32 Slot, FAbilityTile& Tile) const
{
	if (!SpellIsSlot(Slot))
	{
		return false;
	}
	Tile.Color = SpellColor(Slot);
	Tile.bSelected = AimSlot == Slot;
	const colony::AbilityView* Mine = FindMine();
	const colony::SpellCastView* Spell = FindMyCast();
	const colony::AbilityDef* Def = Spell ? DefOf(Slot) : nullptr;
	if (Spell && Def && Spell->kind == static_cast<uint8>(Def->kind))
	{
		// The line along its foot: how big it is, then how long it can still be held; how near the lightning is.
		const bool bHeld = Spell->phase == static_cast<uint8>(colony::SpellPhase::Hold);
		Tile.ActiveFor = 1.0f;
		Tile.ActiveLeft = FMath::Max(bHeld ? 1.0f - Spell->phaseT : Spell->power, 0.02f);
		Tile.bSelected = true;
	}
	else if (const colony::ThingView* Me = SpellColorIsFlight(Slot) && Mine ? Bridge->GetCurrentSnapshot().find(Mine->pawn) : nullptr; Me && Me->levitation.on)
	{
		// In the air: how much of it is left.
		Tile.ActiveFor = FMath::Max(Me->levitation.most, 1.0f);
		Tile.ActiveLeft = FMath::Clamp(Me->levitation.left, 0.02f, Tile.ActiveFor);
		Tile.bSelected = true;
	}
	return true;
}

ERim3DAction USpellSubsystem::KeyOf(int32 Slot) const
{
	const colony::AbilityDef* Def = DefOf(Slot);
	return Def ? Rim3DBar::ActionOf(FString(TEXT("ability:")) + UTF8_TO_TCHAR(Def->defName.c_str())) : ERim3DAction::Count;
}

void USpellSubsystem::Say(const FString& What)
{
	Note = What;
	NoteFor = 2.2f;
}

void USpellSubsystem::StopAiming()
{
	AimSlot = -1;
	bAsked = false;
	bPath = false;
	bScripted = false;
	Lock = colony::kNoEntity;
	Marks.Reset();
	HeldFor = 0.0f;
	Blink = colony::BlinkWay();
	SlowWorld(false);
	// The mouse goes back to the gun once both buttons are up (Tick): the button that threw must not shoot as well.
}

void USpellSubsystem::Send(colony::AbilityAction Action, int32 Slot, bool bAtFocus)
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
	if (bAtFocus)
	{
		const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		Command.target = Protagonist ? Protagonist->GetFocusTarget() : colony::kNoEntity;
	}
	Command.aimX = static_cast<float>(AimPoint.X);
	Command.aimY = static_cast<float>(AimPoint.Y);
	Command.aimZ = static_cast<float>(AimPoint.Z);
	Command.open = bOpen;
	Source->Submit(std::move(Command));
	++Stats.CommandsSent;
}

void USpellSubsystem::SlowWorld(bool bSlow)
{
	if (bSlow != bSlowed)
	{
		Rim3DSlowTime::Set(GetWorld(), TEXT("Spell"), bSlow ? SpellSlowTime : 1.0f);
		bSlowed = bSlow;
	}
}

void USpellSubsystem::PressSpell(int32 Slot)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityView* Mine = FindMine();
	const colony::AbilityDef* Def = DefOf(Slot);
	if (!Source || !Mine || !Def)
	{
		return;
	}
	if (const colony::SpellCastView* Spell = FindMyCast())
	{
		if ((SpellIsHeld(Def->kind) || SpellTakesSpot(Def->kind)) && Spell->kind == static_cast<uint8>(Def->kind))
		{
			Send(colony::AbilityAction::PutOut, Slot, false);  // thought better of it: the mana comes back
			StopAiming();
		}
		return;
	}
	if (AimSlot == Slot)
	{
		StopAiming();
		return;
	}
	const UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
	if (Abilities && Abilities->IsAiming())
	{
		return;  // one thing at a time
	}
	const colony::ThingView* Me = Source->GetCurrentSnapshot().find(Mine->pawn);
	const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
	if (Me && Me->levitation.on && Def->kind == colony::AbilityKind::Levitation)
	{
		Send(colony::AbilityAction::Land, Slot, false);  // enough of it: down now, gently
		return;
	}
	if (!Me || Me->dead || Me->downed || Me->knockedDown || RideDraw::Rides(*Me) || (FreeHand && FreeHand->IsOn()))
	{
		Say(TEXT("You need to be on your feet for that"));
		return;
	}
	for (const colony::AbilityView::One& One : Mine->known)
	{
		if (One.slot != Slot)
		{
			continue;
		}
		if (One.cooldownLeft > 0.0f)
		{
			Say(FString::Printf(TEXT("Your mind needs %d more seconds"), FMath::CeilToInt32(One.cooldownLeft)));
			return;
		}
		if (!One.ready)
		{
			Say(FString::Printf(TEXT("That takes %.0f mana, you have %.0f"), One.mana, Mine->mana));
			return;
		}
	}
	if (Def->kind == colony::AbilityKind::TimeStop && Rim3DSlowTime::IsStopped(GetWorld()))
	{
		return;
	}
	if (Def->kind == colony::AbilityKind::ColdCone || Def->kind == colony::AbilityKind::ChainLightning || Def->kind == colony::AbilityKind::Levitation || Def->kind == colony::AbilityKind::TimeStop || Def->kind == colony::AbilityKind::PsychicScream || Def->kind == colony::AbilityKind::FrostNova || SpellRushes(Def->kind))
	{
		bScripted = false;
		Aim(Slot);
		Send(colony::AbilityAction::Cast, Slot, false);  // and what is aimed follows the crosshair till it goes (Tick)
		return;
	}
	AimSlot = Slot;
	HeldFor = 0.0f;
	Marks.Reset();
	Aim(Slot);
	if (SpellIsHeld(Def->kind))
	{
		// It swells from the first moment; where it goes can wait.
		Send(colony::AbilityAction::Cast, Slot, false);
		bAsked = true;
		AskedFor = 0.0f;
	}
}

void USpellSubsystem::CastForTest(int32 Slot, const FVector& At)
{
	bScripted = true;
	AimPoint = At;
	bOpen = false;
	Lock = colony::kNoEntity;
	Send(colony::AbilityAction::Cast, Slot, false);
	AimSlot = Slot == 8 || Slot == 11 || Slot == 30 ? Slot : -1;
	bAsked = AimSlot >= 0;
	AskedFor = 0.0f;
}

void USpellSubsystem::PutOutForTest()
{
	Send(colony::AbilityAction::PutOut, AimSlot >= 0 ? AimSlot : 8, false);
}

void USpellSubsystem::MarkForTest(colony::Entity Whom)
{
	Lock = Whom;
	Send(colony::AbilityAction::Mark, 10, false);
	Lock = colony::kNoEntity;
}

void USpellSubsystem::ReleaseForTest()
{
	Send(colony::AbilityAction::Release, AimSlot >= 0 ? AimSlot : 8, false);
}

void USpellSubsystem::Aim(int32 Slot)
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
	const FVector Eye = (Walker->GetViewLocation() + Way * Walker->GetEffectiveArmLength() - Source->GetWorldOrigin()) / 100.0;
	const FVector To = Eye + Way * SpellAimFar;
	const colony::CellPos Own{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
	const colony::TraceHit Hit = Sim->combat().trace(static_cast<float>(Eye.X), static_cast<float>(Eye.Y), static_cast<float>(Eye.Z),
		static_cast<float>(To.X), static_cast<float>(To.Y), static_cast<float>(To.Z), 0, Me->id, Own, true);
	const colony::ThingView* Met = Hit.thing != colony::kNoEntity ? Source->GetCurrentSnapshot().find(Hit.thing) : nullptr;
	const bool bPawn = Met && Met->category == colony::ThingCategory::Pawn && !Met->dead;
	bOpen = Hit.kind == colony::ProjectileHitKind::None;
	AimPoint = bOpen ? Way : FVector(Hit.x, Hit.y, Hit.z);
	Lock = bPawn ? Met->id : colony::kNoEntity;
	if (Def->kind == colony::AbilityKind::Blink)
	{
		// A tap goes the way they look; held, to what they look at, as far as feet could have gone.
		std::string BlinkWhy;
		if (HeldFor < SpellTapSeconds)
		{
			AimPoint = Way;
			bOpen = true;
		}
		Lock = colony::kNoEntity;
		bSpotOk = Sim->spells().blinkWay(Me->id, *Def, static_cast<float>(AimPoint.X), static_cast<float>(AimPoint.Y), static_cast<float>(AimPoint.Z), bOpen, Blink, BlinkWhy);
		SpotWhy = bSpotOk ? FString() : FString(UTF8_TO_TCHAR(BlinkWhy.c_str()));
		return;
	}
	if (Def->kind == colony::AbilityKind::Roots)
	{
		// Whoever the crosshair is on, or nearly.
		std::string RootsWhy;
		const colony::Entity Whom = Sim->spells().chainTarget(Me->id, *Def, static_cast<float>(AimPoint.X), static_cast<float>(AimPoint.Y), static_cast<float>(AimPoint.Z), bOpen, Lock);
		bSpotOk = Whom != colony::kNoEntity && Sim->roots().canBind(Whom, Def->defName, RootsWhy);
		Lock = bSpotOk ? Whom : Lock;
		SpotWhy = bSpotOk ? FString() : RootsWhy.empty() ? FString(TEXT("Nobody there to bind")) : FString(UTF8_TO_TCHAR(RootsWhy.c_str()));
		return;
	}
	if (!SpellTakesSpot(Def->kind))
	{
		return;
	}
	if (Def->kind == colony::AbilityKind::DimensionalDoor)
	{
		// On the ground where the crosshair is, or hung in the air so and so far along it (the wheel). The sim says where it really fits.
		const FVector Chest(Me->x, Me->y, Me->z + 1.2f);
		const double Reach = static_cast<double>(Def->range) - 0.5;
		const double Met1 = bOpen ? static_cast<double>(SpellAimFar) : FVector::Dist(Eye, AimPoint);
		FVector To1 = bDoorAir ? Eye + Way * FMath::Min(static_cast<double>(DoorFar), Met1) : Eye + Way * FMath::Max(Met1 - 0.05, 0.0);
		if (const FVector Off = To1 - Chest; Off.Size() > Reach)
		{
			To1 = Chest + Off.GetSafeNormal() * Reach;
		}
		if (!bDoorAir)
		{
			const colony::CellPos Under{FMath::FloorToInt32(To1.X), FMath::FloorToInt32(To1.Y), 0};
			if (bOpen && Sim->map().inBounds(Under))
			{
				To1.Z = Sim->map().heightAt(static_cast<float>(To1.X), static_cast<float>(To1.Y), 0);  // aimed at the sky: the ground as far off as it goes
			}
		}
		Lock = colony::kNoEntity;
		bOpen = bDoorAir;  // for the sim: a place in the air
		AimPoint = To1;
		std::string DoorWhy;
		const colony::SpellNumbers* DoorNumbers = Sim->spells().numbers(Def->defName);
		bSpotOk = DoorNumbers && Sim->portals().place(Me->id, Def->range, DoorNumbers->radius[1], static_cast<float>(To1.X), static_cast<float>(To1.Y), static_cast<float>(To1.Z), bDoorAir, Door, DoorWhy);
		SpotWhy = bSpotOk ? FString() : FString(UTF8_TO_TCHAR(DoorWhy.c_str()));
		return;
	}
	const bool bOpens = SpellOpensSpot(Def->kind);
	// Lightning needs a spot: under whoever the crosshair is on, else what it is on, and never farther than it can be called.
	const FVector Feet(Me->x, Me->y, Me->z);
	FVector Spot = bOpen ? Eye + Way * static_cast<double>(SpellAimFar) : bPawn ? FVector(Met->x, Met->y, Met->z) : AimPoint + Way * 0.05;
	const FVector Flat(Spot.X - Feet.X, Spot.Y - Feet.Y, 0.0);
	const double Most = static_cast<double>(Def->range) - 0.3;
	if (Flat.Size() > Most)
	{
		Spot = Feet + Flat.GetSafeNormal() * Most;
	}
	Lock = colony::kNoEntity;
	bOpen = false;
	int Level = 0;
	std::string Why;
	float Floor = static_cast<float>(Spot.Z);
	bSpotOk = bOpens ? Sim->spells().canOpen(Me->id, *Def, static_cast<float>(Spot.X), static_cast<float>(Spot.Y), Floor, Level, Why)
					 : Sim->spells().canStrike(Me->id, *Def, static_cast<float>(Spot.X), static_cast<float>(Spot.Y), static_cast<float>(Spot.Z), Level, Why);
	SpotWhy = bSpotOk ? FString() : FString(UTF8_TO_TCHAR(Why.c_str()));
	if (bOpens)
	{
		Spot.Z = Floor;
	}
	else if (bSpotOk)
	{
		Spot.Z = Sim->map().heightAt(static_cast<float>(Spot.X), static_cast<float>(Spot.Y), Level);
	}
	AimPoint = Spot;
}

void USpellSubsystem::ReadMouse()
{
	const USimSubsystem* Source = Bridge.Get();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const colony::AbilityDef* Def = DefOf(AimSlot);
	if (!Source || !PC || !Def || Source->GetSpeed() == 0)
	{
		return;
	}
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bFocus = Protagonist && Protagonist->GetFocusTarget() != colony::kNoEntity;
	const bool bLeft = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const bool bRight = PC->WasInputKeyJustPressed(EKeys::RightMouseButton);
	const bool bAway = PC->WasInputKeyJustPressed(EKeys::Escape);
	if (SpellIsTapped(Def->kind) || Def->kind == colony::AbilityKind::Knell)
	{
		if (bAway || bRight)
		{
			StopAiming();
			return;
		}
		if (bLeft && Def->kind == colony::AbilityKind::Knell)
		{
			if (Lock == colony::kNoEntity)
			{
				Say(TEXT("Put the crosshair on somebody"));
			}
			else
			{
				Marks.Add(Lock);
			}
		}
		return;
	}
	if (SpellTakesSpot(Def->kind))
	{
		const bool bDoor = Def->kind == colony::AbilityKind::DimensionalDoor;
		if (bDoor && PC->WasInputKeyJustPressed(EKeys::MiddleMouseButton))
		{
			bDoorAir = !bDoorAir;
			// It goes up where it stood on the ground, so nothing jumps.
			const AProtagonistPawn* Walker = GetWalker();
			const colony::ThingView* Me = Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
			if (bDoorAir && Me)
			{
				DoorFar = FMath::Clamp(static_cast<float>(FVector::Dist(FVector(Me->x, Me->y, Me->z), AimPoint)), SpellDoorNear, Def->range);
			}
			return;
		}
		if (bAway || (bRight && (bDoor || !bFocus)))
		{
			StopAiming();
			return;
		}
		if (bRight)
		{
			const colony::ThingView* Whom = Source->GetCurrentSnapshot().find(Protagonist->GetFocusTarget());
			const AProtagonistPawn* Walker = GetWalker();
			int Level = 0;
			std::string Why;
			float Floor = Whom ? Whom->z : 0.0f;
			const colony::SpellSystem& Magic = Source->GetSim()->spells();
			if (!Whom || !Walker || !(SpellOpensSpot(Def->kind) ? Magic.canOpen(Walker->GetThing(), *Def, Whom->x, Whom->y, Floor, Level, Why)
																				: Magic.canStrike(Walker->GetThing(), *Def, Whom->x, Whom->y, Whom->z, Level, Why)))
			{
				Say(Why.empty() ? FString(TEXT("Not there")) : FString(UTF8_TO_TCHAR(Why.c_str())));
				return;
			}
			AimPoint = FVector(Whom->x, Whom->y, SpellOpensSpot(Def->kind) ? Floor : Source->GetSim()->map().heightAt(Whom->x, Whom->y, Level));
			bSpotOk = true;
		}
		if (bLeft || bRight)
		{
			if (!bSpotOk)
			{
				Say(SpotWhy.IsEmpty() ? FString(TEXT("Not there")) : SpotWhy);
				return;
			}
			Send(colony::AbilityAction::Cast, AimSlot, false);
			StopAiming();
		}
		return;
	}
	// Fire or ice in the hand.
	if (bAway)
	{
		Send(colony::AbilityAction::PutOut, AimSlot, false);
		StopAiming();
		return;
	}
	if (bRight && !bFocus)
	{
		Say(TEXT("You are locked on to nobody"));
	}
	else if (bLeft || bRight)
	{
		Send(colony::AbilityAction::Aim, AimSlot, bRight);
		Send(colony::AbilityAction::Release, AimSlot, bRight);
		StopAiming();
		return;
	}
	if (const int64 Step = Source->GetSteps(); Step != AimedStep)
	{
		AimedStep = Step;
		Send(colony::AbilityAction::Aim, AimSlot, false);
	}
}

void USpellSubsystem::ReadHeld(float DeltaTime)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const USimSubsystem* Source = Bridge.Get();
	const colony::AbilityDef* Def = DefOf(AimSlot);
	const bool bKnell = Def && Def->kind == colony::AbilityKind::Knell;
	if (!PC || !Source || !Def || (!bKnell && !SpellIsTapped(Def->kind)))
	{
		return;
	}
	// The hand's own seconds, however slow the world is.
	HeldFor += Source->GetSpeed() == 0 ? 0.0f : FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	const colony::SpellNumbers* Numbers = Source->GetSim()->spells().numbers(Def->defName);
	const int32 Shots = bKnell && Numbers ? Numbers->shots : 1;
	if (bKnell && HeldFor >= SpellTapSeconds)
	{
		SlowWorld(true);
	}
	const bool bLetGo = Rim3DKeys::WasReleased(PC, KeyOf(AimSlot)) || !Rim3DKeys::IsDown(PC, KeyOf(AimSlot));
	if (!bLetGo && !(bKnell && (Marks.Num() >= Shots || HeldFor >= SpellSlowSeconds)))
	{
		return;
	}
	if (!bKnell && !bSpotOk)
	{
		Say(SpotWhy.IsEmpty() ? FString(TEXT("There is no way there")) : SpotWhy);
		StopAiming();
		return;
	}
	const int32 Slot = AimSlot;
	const TArray<colony::Entity> For = Marks;
	if (For.Num() > 0)
	{
		Lock = For[0];
	}
	Send(colony::AbilityAction::Cast, Slot, false);
	for (const colony::Entity Whom : For)
	{
		Lock = Whom;
		Send(colony::AbilityAction::Mark, Slot, false);
	}
	StopAiming();
}

void USpellSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		StopAiming();
		return;
	}
	Source->AdvanceFrame(DeltaTime);
	NoteFor = FMath::Max(0.0f, NoteFor - Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime));
	bPath = false;
	const colony::AbilityView* Mine = FindMine();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bKeys = Mine && PC && !Rim3DKeys::AreGameKeysBlocked();
	if (bKeys)
	{
		for (int32 Slot = SpellSlotFirst; Slot <= SpellSlotLast; ++Slot)
		{
			if (SpellIsSlot(Slot) && Rim3DKeys::WasPressed(PC, KeyOf(Slot)))
			{
				PressSpell(Slot);
			}
		}
	}
	// Icy wind, leaping lightning and a scream till they go, a splinter or a bolt of shadow thrown before it was grown, and every pulse of a knell follow the crosshair.
	if (const colony::SpellCastView* Drawing = FindMyCast(); bKeys && !bScripted && AimSlot < 0 && Drawing && Source->GetSteps() != AimedStep)
	{
		const bool bKnell = SpellIs(Drawing->kind, colony::AbilityKind::Knell);
		const bool bChain = SpellIs(Drawing->kind, colony::AbilityKind::ChainLightning);
		const bool bRush = SpellRushes(static_cast<colony::AbilityKind>(Drawing->kind));
		const bool bScream = SpellIs(Drawing->kind, colony::AbilityKind::PsychicScream);
		const bool bTill = bChain || bRush || bScream || SpellIs(Drawing->kind, colony::AbilityKind::ColdCone) || SpellIs(Drawing->kind, colony::AbilityKind::Frostbolt) || SpellIs(Drawing->kind, colony::AbilityKind::Shadowbolt);
		if (bKnell || (bTill && Drawing->phase != static_cast<uint8>(colony::SpellPhase::Throw)))
		{
			AimedStep = Source->GetSteps();
			const int32 Slot = SpellIs(Drawing->kind, colony::AbilityKind::Shockwave) ? 20 : SpellIs(Drawing->kind, colony::AbilityKind::BlastWave) ? 18 : SpellIs(Drawing->kind, colony::AbilityKind::Wave) ? 34 : bRush ? 19 : bKnell ? 10 : bChain ? 14 : bScream ? 17 : SpellIs(Drawing->kind, colony::AbilityKind::ColdCone) ? 7 : SpellIs(Drawing->kind, colony::AbilityKind::Shadowbolt) ? 30 : 11;
			Aim(Slot);
			Send(colony::AbilityAction::Aim, Slot, false);
		}
	}
	if (AimSlot >= 0)
	{
		const colony::ThingView* Me = Mine ? Source->GetCurrentSnapshot().find(Mine->pawn) : nullptr;
		const colony::SpellCastView* Spell = FindMyCast();
		const colony::AbilityDef* Def = DefOf(AimSlot);
		const bool bFire = Def && SpellIsHeld(Def->kind);
		AskedFor += Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime);
		bAsked = bAsked && !Spell && AskedFor < 0.6f;
		if (!Me || !Def || Me->dead || Me->downed || (!bKeys && !bScripted))
		{
			if (Spell)
			{
				Send(colony::AbilityAction::PutOut, AimSlot, false);
			}
			StopAiming();
		}
		else if (bFire && !Spell && !bAsked)
		{
			StopAiming();  // it has gone by itself, or it was knocked out of them
		}
		else if (!bScripted)
		{
			Aim(AimSlot);
			ReadMouse();
			ReadHeld(DeltaTime);
		}
	}
	if (AimSlot >= 0)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::Attack, true);
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, true);
		const colony::AbilityDef* Aimed = DefOf(AimSlot);
		if (Aimed && Aimed->kind == colony::AbilityKind::DimensionalDoor)
		{
			Rim3DKeys::SetSuppressed(ERim3DAction::Thrust, true);  // the wheel's click is the door's
		}
		bMouseTaken = true;
	}
	else if (bMouseTaken && PC && !PC->IsInputKeyDown(EKeys::LeftMouseButton) && !PC->IsInputKeyDown(EKeys::RightMouseButton) && !PC->IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		const AProtagonistPawn* Walker = GetWalker();
		const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
		const UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
		if (!(Walker && Walker->IsJetAiming()) && !(FreeHand && FreeHand->IsOn()) && !(Abilities && Abilities->IsAiming()))
		{
			Rim3DKeys::SetSuppressed(ERim3DAction::Attack, false);
			Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
			Rim3DKeys::SetSuppressed(ERim3DAction::Thrust, false);
			bMouseTaken = false;
		}
	}
	if (EnsureScene())
	{
		DrawCasts(DeltaTime);
		DrawBalls(DeltaTime);
	}
	MoveBodies(DeltaTime);
	DrawGuide();
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!(Hud && Hud->IsMainMenuOpen()) && GetWalker() && !Rim3DKeys::AreGameKeysBlocked())
	{
		DrawReadout();
	}
}

// ---------------------------------------------------------------------------
// The aim

void USpellSubsystem::DrawGuide()
{
	const USimSubsystem* Source = Bridge.Get();
	USpellGuideSubsystem* Guides = GetWorld()->GetSubsystem<USpellGuideSubsystem>();
	const colony::AbilityView* Mine = FindMine();
	if (!Source || !Guides || !Mine)
	{
		return;
	}
	const colony::Sim& Sim = *Source->GetSim();
	const colony::SpellCastView* Spell = FindMyCast();
	const colony::AbilityDef* Def = DefOf(AimSlot);
	if (Def && Def->kind == colony::AbilityKind::Blink)
	{
		// Only while the key is held: a tap is gone before there is anything to read.
		if (HeldFor < SpellTapSeconds || !bSpotOk || Blink.points.size() < 2)
		{
			return;
		}
		FSpellGuide Guide;
		Guide.Look = ESpellLook::Blink;
		for (const colony::BlinkWay::Point& Point : Blink.points)
		{
			Guide.Line.Add(ToWorld(Point.x, Point.y, Point.z + 0.12f));
		}
		Guide.WideCm = 34.0f;
		Guide.At = ToWorld(Blink.x, Blink.y, Blink.z);
		Guide.RadiusCm = 62.0f;
		Guides->Draw(TEXT("SpellBlink"), Guide);
		++Stats.GuideFrames;
		return;
	}
	if (Def && Def->kind == colony::AbilityKind::Roots)
	{
		// Where they would come up, as wide as whoever it is for, and a halo round them.
		const colony::ThingView* Whom = bSpotOk && HeldFor >= SpellTapSeconds ? Source->GetCurrentSnapshot().find(Lock) : nullptr;
		if (!Whom)
		{
			return;
		}
		const float Wide = FMath::Max(0.42f * Sim.combat().hitboxScale(Lock), Sim.combat().motion().bodyRadius(Lock));
		FSpellGuide Guide;
		Guide.Look = ESpellLook::Knell;
		Guide.WideCm = 0.0f;
		Guide.At = ToWorld(Whom->x, Whom->y, Whom->z);
		Guide.RadiusCm = 100.0f * (Wide + 0.35f);
		Guide.Target = Guide.At + FVector(0.0, 0.0, static_cast<double>(92.0f * Sim.combat().hitboxScale(Lock)));
		Guide.TargetCm = 100.0f * Wide + 24.0f;
		Guides->Draw(TEXT("SpellRoots"), Guide);
		++Stats.GuideFrames;
		return;
	}
	if (Def && Def->kind == colony::AbilityKind::Knell)
	{
		if (HeldFor < SpellTapSeconds)
		{
			return;
		}
		const AProtagonistPawn* Walker = GetWalker();
		const colony::ThingView* Me = Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
		const colony::SpellNumbers* Numbers = Sim.spells().numbers(Def->defName);
		if (!Me || !Numbers)
		{
			return;
		}
		const float Range = Numbers->range;
		const auto Whole = [this, &Sim, Me, Numbers, Range](const FVector& To, bool bWay, colony::Entity Whom, FSpellGuide& Guide)
		{
			const colony::ThrowPath Straight = Sim.spells().path(Me->id, *Numbers, 1.0f, static_cast<float>(To.X), static_cast<float>(To.Y), static_cast<float>(To.Z), bWay, Whom, 1);
			Guide.Look = ESpellLook::Knell;
			for (const auto& Point : Straight.points)
			{
				Guide.Line.Add(ToWorld(Point.x, Point.y, Point.z));
			}
			Guide.WideCm = 26.0f;
			Guide.bReaches = Whom == colony::kNoEntity || (Straight.pawn && Straight.hit == Whom);
			if (Straight.lands || Straight.pawn)
			{
				Guide.Target = ToWorld(Straight.x, Straight.y, Straight.z);
				Guide.TargetCm = 55.0f;
			}
		};
		// One line for the crosshair, one for each pulse that has its mark already.
		FSpellGuide Now;
		Whole(AimPoint, bOpen, Lock, Now);
		if (Now.Line.Num() >= 2)
		{
			Guides->Draw(TEXT("SpellKnell"), Now);
			++Stats.GuideFrames;
		}
		static const TCHAR* const Names[] = {TEXT("SpellKnellA"), TEXT("SpellKnellB"), TEXT("SpellKnellC")};
		for (int32 I = 0; I < FMath::Min(Marks.Num(), 3); ++I)
		{
			const colony::ThingView* Whom = Source->GetCurrentSnapshot().find(Marks[I]);
			if (!Whom || Whom->dead)
			{
				continue;
			}
			FSpellGuide For;
			Whole(FVector(Whom->x, Whom->y, Whom->z + 1.1), false, Whom->id, For);
			For.TargetCm = 48.0f + 12.0f * static_cast<float>(I);
			For.Strength = 0.7f;
			if (For.Line.Num() >= 2)
			{
				Guides->Draw(Names[I], For);
			}
		}
		return;
	}
	if (Def && Def->kind == colony::AbilityKind::DimensionalDoor)
	{
		// The trail runs from in front of the hands to the middle of the far ball, sagging a little like something hung between the two.
		const AProtagonistPawn* Walker = GetWalker();
		const colony::ThingView* Me = Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
		if (!Me)
		{
			return;
		}
		const FVector From = ToWorld(Me->x, Me->y, Me->z + 1.25f);
		const FVector Far1 = ToWorld(Door.end[1].x, Door.end[1].y, Door.end[1].z);
		const double Long = FVector::Dist(From, Far1);
		if (Long < 50.0)
		{
			return;
		}
		FSpellGuide Guide;
		Guide.Look = ESpellLook::Door;
		const FVector Side1 = FVector::CrossProduct(FVector::UpVector, Far1 - From).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		for (int32 I = 0; I <= 40; ++I)
		{
			const double Share = static_cast<double>(I) / 40.0;
			const double Bow = 4.0 * Share * (1.0 - Share);
			Guide.Line.Add(FMath::Lerp(From, Far1, Share) + FVector(0.0, 0.0, Bow * FMath::Min(90.0, Long * 0.03)) + Side1 * (Bow * FMath::Min(18.0, Long * 0.02)));
		}
		Guide.WideCm = 34.0f;
		Guide.bReaches = bSpotOk;
		Guide.Target = Far1;
		Guide.TargetCm = 172.0f;  // the ball is 150; the threads round it stand off a little
		// Under one in the air a faint mark on the ground, so its height can be read.
		if (bDoorAir)
		{
			const colony::CellPos Under{FMath::FloorToInt32(Door.end[1].x), FMath::FloorToInt32(Door.end[1].y), 0};
			if (Sim.map().inBounds(Under))
			{
				Guide.At = ToWorld(Door.end[1].x, Door.end[1].y, Sim.map().heightAt(Door.end[1].x, Door.end[1].y, 0));
				Guide.RadiusCm = 95.0f;
			}
		}
		Guides->Draw(TEXT("SpellDoor"), Guide);
		++Stats.GuideFrames;
		return;
	}
	const bool bChoosing = Def && SpellTakesSpot(Def->kind);
	// A singularity shows how far it tears people off their feet; its pull goes on past that.
	const bool bMaw = Def && (Def->kind == colony::AbilityKind::DarkZone || Def->kind == colony::AbilityKind::Singularity);
	if (bChoosing)
	{
		// Only a ring on the ground, for the eyes of whoever aims, and gone the moment they call it down (sneed 12-24): what shows the
		// others where it will strike is the lightning itself.
		const FVector Spot = ToWorld(static_cast<float>(AimPoint.X), static_cast<float>(AimPoint.Y), static_cast<float>(AimPoint.Z));
		const colony::SpellNumbers* Numbers = Sim.spells().numbers(Def->defName);
		FSpellGuide Guide;
		Guide.Look = bMaw ? ESpellLook::Maw : ESpellLook::Storm;
		Guide.WideCm = 0.0f;
		Guide.At = Spot;
		Guide.RadiusCm = 100.0f * (Numbers ? Sim.spells().radiusOf(*Numbers, 1.0f) : 2.4f);
		Guide.Charge = 0.0f;
		Guide.bReaches = bSpotOk;
		Guide.Strength = bMaw ? 1.0f : 0.8f;
		if (Def->kind == colony::AbilityKind::Twister && Numbers)
		{
			// The way it will go over the ground, as far as its time takes it: straight on from whoever calls it.
			Guide.Look = ESpellLook::Knell;
			const colony::ThingView* Caster = GetWalker() ? Source->GetCurrentSnapshot().find(GetWalker()->GetThing()) : nullptr;
			const FVector2D Going = Caster ? FVector2D(AimPoint.X - Caster->x, AimPoint.Y - Caster->y).GetSafeNormal() : FVector2D::ZeroVector;
			const float Far = Numbers->stormTravel * static_cast<float>(Numbers->life) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
			for (int32 I = 0; I <= 24 && !Going.IsZero(); ++I)
			{
				const FVector2D At = FVector2D(AimPoint) + Going * static_cast<double>(Far * static_cast<float>(I) / 24.0f);
				if (!Sim.map().inBounds(colony::CellPos{FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), 0}))
				{
					break;
				}
				Guide.Line.Add(ToWorld(static_cast<float>(At.X), static_cast<float>(At.Y), Sim.map().heightAt(static_cast<float>(At.X), static_cast<float>(At.Y), 0) + 0.4f));
			}
			if (Guide.Line.Num() < 2)
			{
				Guide.Line.Reset();
			}
			Guide.WideCm = 60.0f;
			Guide.RadiusCm = 100.0f * Numbers->stormCore;
			Guides->Draw(TEXT("SpellTwister"), Guide);
			++Stats.GuideFrames;
			return;
		}
		if (Def->kind == colony::AbilityKind::Meteor)
		{
			// The burning ring of a fireball, a third as wide as it reaches as well: about the hollow it will leave.
			Guide.Look = ESpellLook::Fire;
			Guide.RadiusCm *= 0.34f;
			Guide.Strength = 1.0f;
			Guides->Draw(TEXT("SpellMeteor"), Guide);
			++Stats.GuideFrames;
			return;
		}
		if (Def->kind == colony::AbilityKind::Blizzard)
		{
			// All of the circle it will freeze, in ice.
			Guide.Look = ESpellLook::Frost;
			Guide.Strength = 1.0f;
			Guides->Draw(TEXT("SpellBlizzard"), Guide);
			++Stats.GuideFrames;
			return;
		}
		Guides->Draw(bMaw ? TEXT("SpellMaw") : TEXT("SpellStorm"), Guide);
		++Stats.GuideFrames;
		return;
	}
	// The fire's way likewise: from when it lights till it is let go.
	if (!Spell || !Def || Spell->phase == static_cast<uint8>(colony::SpellPhase::Hands) || Spell->phase == static_cast<uint8>(colony::SpellPhase::Throw))
	{
		return;
	}
	const colony::SpellNumbers* Numbers = Sim.spells().numbers(Def->defName);
	if (!Numbers)
	{
		return;
	}
	// The sim's own way for it, thrown now at this size.
	const float Power = FMath::Max(Spell->power, Numbers->least);
	Path = Sim.spells().path(Mine->pawn, *Numbers, Power, static_cast<float>(AimPoint.X), static_cast<float>(AimPoint.Y), static_cast<float>(AimPoint.Z), bOpen, Lock);
	bPath = Path.points.size() >= 2;
	if (!bPath)
	{
		return;
	}
	const FHandLook* Look = Hands.Find(SpellId(Mine->pawn));
	const FVector First = ToWorld(Path.points.front().x, Path.points.front().y, Path.points.front().z);
	const FVector Shift = Look && Look->bCasting ? Look->Palm - First : FVector::ZeroVector;
	FSpellGuide Guide;
	const bool bInk = Def->kind == colony::AbilityKind::Shadowbolt;
	const bool bIce = bInk || Def->kind == colony::AbilityKind::Frostbolt;  // straight, and no wider the longer it is held
	Guide.Look = bInk ? ESpellLook::Shadow : bIce ? ESpellLook::Frost : ESpellLook::Fire;
	Guide.Line.Reserve(static_cast<int32>(Path.points.size()));
	for (size_t I = 0; I < Path.points.size(); ++I)
	{
		const double Left = 1.0 - static_cast<double>(I) / static_cast<double>(Path.points.size() - 1);
		Guide.Line.Add(ToWorld(Path.points[I].x, Path.points[I].y, Path.points[I].z) + Shift * Left);
	}
	Guide.WideCm = bInk ? 28.0f : bIce ? 20.0f : 24.0f + 22.0f * Power;
	Guide.Charge = bIce ? Spell->power : Power;
	Guide.bReaches = Path.reaches || (Path.pawn && Path.hit != colony::kNoEntity);
	if (Path.lands)
	{
		Guide.At = ToWorld(Path.x, Path.y, Path.z);
		Guide.Normal = FVector(Path.nx, Path.ny, Path.nz);
		// The ring marks where it goes off, a third as wide as its fire reaches (sneed 12-24: the full width was too big to aim by).
		Guide.RadiusCm = bInk ? 80.0f : bIce ? 60.0f : 34.0f * Sim.spells().radiusOf(*Numbers, Power);
		if (Path.pawn && Path.hit != colony::kNoEntity)
		{
			// It bursts on them; the ring lies on the ground under them.
			Guide.Target = Guide.At;
			Guide.TargetCm = 85.0f;
			Guide.Normal = FVector::UpVector;
			Guide.At.Z = ToWorld(0.0f, 0.0f, Sim.map().heightAt(Path.x, Path.y, Sim.map().levelNear(Path.x, Path.y, Path.z, 0))).Z;
		}
	}
	Guides->Draw(bInk ? TEXT("SpellShadow") : bIce ? TEXT("SpellFrost") : TEXT("SpellFire"), Guide);
	++Stats.GuideFrames;
}

void USpellSubsystem::DrawReadout()
{
	const colony::AbilityDef* Def = DefOf(AimSlot);
	const colony::SpellCastView* Spell = FindMyCast();
	if (NoteFor <= 0.0f && !Def && !Spell)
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
	const ImVec2 Middle(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f);
	const ImU32 Dim = ImGui::GetColorU32(ColonyHud::TextDim());
	const ImU32 Bad = ImGui::GetColorU32(ColonyHud::Bad());
	if (NoteFor > 0.0f)
	{
		ImVec4 Color = ColonyHud::Ember();
		Color.w = FMath::Clamp(NoteFor * 2.0f, 0.0f, 1.0f);
		SpellText(Draw, Note, 18.0f * Scale, ImVec2(Middle.x, Middle.y + 118.0f * Scale), ImGui::GetColorU32(Color));
	}
	if (Spell && Spell->phase != static_cast<uint8>(colony::SpellPhase::Hands) && !SpellIs(Spell->kind, colony::AbilityKind::ColdCone) && !SpellIs(Spell->kind, colony::AbilityKind::Knell) &&
		!SpellIs(Spell->kind, colony::AbilityKind::ChainLightning) && !SpellIs(Spell->kind, colony::AbilityKind::Levitation) && !SpellIs(Spell->kind, colony::AbilityKind::TimeStop) && !SpellIs(Spell->kind, colony::AbilityKind::Roots) && !SpellIs(Spell->kind, colony::AbilityKind::PsychicScream) && !SpellIs(Spell->kind, colony::AbilityKind::FrostNova))
	{
		// Round the crosshair: it fills as the fire swells or the lightning nears, then runs out while a full fire is held.
		const bool bHeld = Spell->phase == static_cast<uint8>(colony::SpellPhase::Hold);
		const bool bFire = Spell->kind == static_cast<uint8>(colony::AbilityKind::Fireball);
		const float Share = bHeld ? 1.0f - Spell->phaseT : Spell->power;
		const float Radius = 27.0f * Scale;
		Draw->PathArcTo(Middle, Radius, 0.0f, UE_TWO_PI, 48);
		Draw->PathStroke(IM_COL32(0, 0, 0, 90), 3.5f * Scale);
		Draw->PathArcTo(Middle, Radius, -UE_HALF_PI, -UE_HALF_PI + UE_TWO_PI * FMath::Clamp(Share, 0.001f, 1.0f), 48);
		Draw->PathStroke(bHeld && Spell->secondsLeft < 0.7f ? Bad : bFire ? IM_COL32(255, 168, 74, 240) : SpellIs(Spell->kind, colony::AbilityKind::Frostbolt) ? IM_COL32(150, 220, 255, 240) : SpellIs(Spell->kind, colony::AbilityKind::Shadowbolt) ? IM_COL32(168, 112, 255, 240) : IM_COL32(176, 200, 255, 240), 2.4f * Scale);
	}
	if (!Def)
	{
		return;
	}
	const UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
	const ImVec2 Foot(Middle.x, Viewport->Pos.y + Viewport->Size.y - (Abilities ? Abilities->GetBarRoom() : 80.0f * Scale) - 18.0f * Scale);
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bFocus = Protagonist && Protagonist->GetFocusTarget() != colony::kNoEntity;
	const FString Key = Rim3DKeys::GetKeyLabel(KeyOf(AimSlot));
	if (SpellIsTapped(Def->kind) || Def->kind == colony::AbilityKind::Knell)
	{
		if (HeldFor < SpellTapSeconds)
		{
			return;
		}
		if (SpellIsTapped(Def->kind))
		{
			if (!bSpotOk && !SpotWhy.IsEmpty())
			{
				SpellText(Draw, SpotWhy, 15.0f * Scale, ImVec2(Middle.x, Middle.y + 46.0f * Scale), Bad);
			}
			SpellText(Draw, FString::Printf(Def->kind == colony::AbilityKind::Blink ? TEXT("let go of %s: go there    right button: never mind") : TEXT("let go of %s: bind them    right button: never mind"), *Key), 14.0f * Scale, Foot, Dim);
			return;
		}
		// How much of the slow time is left, and how many pulses still want a target.
		const float Left = FMath::Clamp(1.0f - (HeldFor - SpellTapSeconds) / (SpellSlowSeconds - SpellTapSeconds), 0.001f, 1.0f);
		Draw->PathArcTo(Middle, 27.0f * Scale, -UE_HALF_PI, -UE_HALF_PI + UE_TWO_PI * Left, 48);
		Draw->PathStroke(IM_COL32(96, 240, 164, 230), 2.4f * Scale);
		for (int32 I = 0; I < 3; ++I)
		{
			const ImVec2 Pip(Middle.x + (static_cast<float>(I) - 1.0f) * 13.0f * Scale, Middle.y + 40.0f * Scale);
			Draw->AddCircleFilled(Pip, 4.4f * Scale, IM_COL32(0, 0, 0, 130));
			I < Marks.Num() ? Draw->AddCircle(Pip, 3.4f * Scale, IM_COL32(96, 240, 164, 150), 0, 1.4f * Scale) : Draw->AddCircleFilled(Pip, 3.4f * Scale, IM_COL32(150, 255, 200, 245));
		}
		if (const int32 Theirs = Lock != colony::kNoEntity ? Algo::Count(Marks, Lock) : 0; Theirs > 0)
		{
			SpellText(Draw, FString::Printf(TEXT("%d of 3 for them"), Theirs), 14.0f * Scale, ImVec2(Middle.x, Middle.y + 56.0f * Scale), Dim);
		}
		SpellText(Draw, FString::Printf(TEXT("left button: this pulse is for them (the same one again if you like)    let go of %s: send    right button: never mind"), *Key), 14.0f * Scale, Foot, Dim);
		return;
	}
	if (Def->kind == colony::AbilityKind::DimensionalDoor)
	{
		DrawDoorReadout(Scale, *Def);
		if (!bSpotOk && !SpotWhy.IsEmpty())
		{
			SpellText(Draw, SpotWhy, 15.0f * Scale, ImVec2(Middle.x, Middle.y + 46.0f * Scale), Bad);
		}
		SpellText(Draw, FString::Printf(TEXT("left button: open it there    wheel click: %s    %s%s: never mind"), bDoorAir ? TEXT("back on the ground") : TEXT("hang it in the air"),
			bDoorAir ? TEXT("wheel: nearer or farther    ") : TEXT(""), *Key), 14.0f * Scale, Foot, Dim);
		return;
	}
	if (SpellTakesSpot(Def->kind))
	{
		if (!bSpotOk && !SpotWhy.IsEmpty())
		{
			SpellText(Draw, SpotWhy, 15.0f * Scale, ImVec2(Middle.x, Middle.y + 46.0f * Scale), Bad);
		}
		SpellText(Draw, FString::Printf(TEXT("left button: %s there    %s%s: never mind"), Def->kind == colony::AbilityKind::DarkZone || Def->kind == colony::AbilityKind::Singularity ? TEXT("open it") : Def->kind == colony::AbilityKind::Twister || Def->kind == colony::AbilityKind::Meteor || Def->kind == colony::AbilityKind::Blizzard ? TEXT("call it down") : TEXT("strike"), bFocus ? TEXT("right button: on your target    ") : TEXT(""), *Key), 14.0f * Scale, Foot, Dim);
		return;
	}
	if (bPath && !Path.reaches)
	{
		SpellText(Draw, TEXT("out of reach"), 14.0f * Scale, ImVec2(Middle.x, Middle.y + 46.0f * Scale), Bad);
	}
	SpellText(Draw, FString::Printf(TEXT("left button: throw    %s%s: put it out"), bFocus ? TEXT("right button: throw at your target    ") : TEXT(""), *Key), 14.0f * Scale, Foot, Dim);
}

bool USpellSubsystem::HandleWheel(float Notches)
{
	const colony::AbilityDef* Def = DefOf(AimSlot);
	if (!Def || Def->kind != colony::AbilityKind::DimensionalDoor)
	{
		return false;
	}
	// On the ground the crosshair alone says where, but the wheel mustn't move the camera in the middle of it.
	if (bDoorAir)
	{
		DoorFar = FMath::Clamp(DoorFar * FMath::Pow(SpellDoorNotch, Notches), SpellDoorNear, Def->range);
	}
	return true;
}

/** The metres along the trail: small ticks at every so many of them, and the whole way beside the far end. */
void USpellSubsystem::DrawDoorReadout(float Scale, const colony::AbilityDef& Def)
{
	const USimSubsystem* Source = Bridge.Get();
	const AProtagonistPawn* Walker = GetWalker();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const colony::ThingView* Me = Source && Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (!Me || !PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector From = ToWorld(Me->x, Me->y, Me->z + 1.25f);
	const FVector Far1 = ToWorld(Door.end[1].x, Door.end[1].y, Door.end[1].z);
	const double Metres = FVector::Dist(From, Far1) * 0.01;
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const auto OnScreen = [PC, Viewport](const FVector& At, ImVec2& Out)
	{
		FVector2D Spot;
		if (!PC->ProjectWorldLocationToScreen(At, Spot, true))
		{
			return false;
		}
		Out = ImVec2(Viewport->Pos.x + static_cast<float>(Spot.X), Viewport->Pos.y + static_cast<float>(Spot.Y));
		return true;
	};
	const ImU32 Pale = bSpotOk ? IM_COL32(188, 230, 255, 235) : IM_COL32(255, 120, 96, 235);
	const ImU32 Faint = bSpotOk ? IM_COL32(150, 205, 255, 150) : IM_COL32(255, 120, 96, 130);
	const double Every = Metres > 60.0 ? 20.0 : Metres > 25.0 ? 10.0 : 5.0;
	ImVec2 Last(-1.0e6f, -1.0e6f);
	for (double At = Every; At < Metres - Every * 0.4; At += Every)
	{
		ImVec2 Spot;
		if (OnScreen(FMath::Lerp(From, Far1, At / Metres), Spot) && FMath::Abs(Spot.x - Last.x) + FMath::Abs(Spot.y - Last.y) > 26.0f * Scale)
		{
			SpellText(Draw, FString::Printf(TEXT("%.0f"), At), 11.0f * Scale, ImVec2(Spot.x + 15.0f * Scale, Spot.y - 5.0f * Scale), Faint);
			Last = Spot;
		}
	}
	ImVec2 End;
	const FVector Right1 = PC->PlayerCameraManager->GetCameraRotation().RotateVector(FVector::RightVector);
	if (OnScreen(Far1 + Right1 * 190.0, End))
	{
		// A small dial: how much of what it can reach that is.
		const float Radius = 12.0f * Scale;
		const ImVec2 Dial(End.x + 18.0f * Scale, End.y);
		const float Share = FMath::Clamp(static_cast<float>(Metres) / FMath::Max(Def.range, 1.0f), 0.01f, 1.0f);
		Draw->AddCircleFilled(Dial, Radius + 3.0f * Scale, IM_COL32(6, 12, 20, 120));
		Draw->PathArcTo(Dial, Radius, 0.0f, UE_TWO_PI, 32);
		Draw->PathStroke(IM_COL32(120, 160, 190, 80), 1.2f * Scale);
		Draw->PathArcTo(Dial, Radius, -UE_HALF_PI, -UE_HALF_PI + UE_TWO_PI * Share, 32);
		Draw->PathStroke(Pale, 2.2f * Scale);
		SpellText(Draw, FString::Printf(TEXT("%.0f m"), Metres), 19.0f * Scale, ImVec2(Dial.x + 46.0f * Scale, Dial.y - 9.0f * Scale), Pale);
		if (bDoorAir)
		{
			const float Ground = Source->GetSim()->map().heightAt(Door.end[1].x, Door.end[1].y, 0);
			SpellText(Draw, FString::Printf(TEXT("%.0f m up"), FMath::Max(0.0f, Door.end[1].z - Ground)), 12.0f * Scale, ImVec2(Dial.x + 46.0f * Scale, Dial.y + 12.0f * Scale), Faint);
		}
	}
}

// ---------------------------------------------------------------------------
// In the world

bool USpellSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || (Source->GetCurrentSnapshot().spellCasts.empty() && Source->GetCurrentSnapshot().spellBalls.empty() && AimSlot < 0))
	{
		return false;  // nothing to show yet
	}
	if (!bArtTried)
	{
		bArtTried = true;
		Sphere = LoadObject<UStaticMesh>(nullptr, SpellSpherePath);
		FireMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::FireMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!FireMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): a fireball is only its light and its sparks"), SpellFxData::FireMaterial);
		}
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SpellRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

void USpellSubsystem::DrawBall(uint32 Key, const FVector& At, float BallCm, float Power, const FVector& Going, bool bShadows, bool bLightOnly, float DeltaTime)
{
	FBallLook& Look = Balls.FindOrAdd(Key);
	const bool bNew = Look.Seen == 0;
	Look.Seen = GFrameCounter;
	Look.Clock = FMath::Fmod(Look.Clock + DeltaTime, 600.0f);
	// Its flames stand up while it is held and stream off behind it as it flies or is swung about.
	const FVector Still(0.0, 0.0, 1.0);
	const FVector Want = Still - Going.GetClampedToMaxSize(3000.0) * 0.0016;
	Look.Drift = bNew ? Want : FMath::VInterpTo(Look.Drift, Want, DeltaTime, 12.0f);
	if (FireMaterial && Sphere && !bLightOnly)
	{
		UStaticMeshComponent* Mesh = Look.Mesh.Get();
		if (!Mesh)
		{
			Mesh = NewObject<UStaticMeshComponent>(Holder);
			Mesh->SetStaticMesh(Sphere);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(false);
			Mesh->bReceivesDecals = false;
			Mesh->bVisibleInRayTracing = false;
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->TranslucencySortPriority = 2;
			UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(FireMaterial, Mesh);
			Own->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Key % 97u));
			Mesh->SetMaterial(0, Own);
			Mesh->SetupAttachment(Holder->GetRootComponent());
			Mesh->RegisterComponent();
			Look.Mesh = Mesh;
			Look.Material = Own;
		}
		const float Radius = FMath::Max(BallCm * SpellFireRadius, 1.0f);
		// The engine's sphere is 50 cm in radius.
		Mesh->SetWorldTransform(FTransform(FQuat::Identity, At, FVector(static_cast<double>(Radius * SpellFxData::FireSphere) / 50.0)));
		if (UMaterialInstanceDynamic* Own = Look.Material.Get())
		{
			Own->SetScalarParameterValue(TEXT("Radius"), Radius);
			Own->SetScalarParameterValue(TEXT("Clock"), Look.Clock);
			Own->SetScalarParameterValue(TEXT("Power"), Power);
			Own->SetVectorParameterValue(TEXT("Drift"), FLinearColor(static_cast<float>(Look.Drift.X), static_cast<float>(Look.Drift.Y), static_cast<float>(Look.Drift.Z)));
		}
	}
	UPointLightComponent* Light = Look.Light.Get();
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(1.0f, 0.50f, 0.17f));
		Light->SetAttenuationRadius(1800.0f);
		Light->SetCastShadows(bShadows);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Look.Light = Light;
	}
	// The light of that much flame, never steady; by day the eye is set higher and it still shows close by.
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float Day = FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
	const float T = Look.Clock;
	const float Flicker = 1.0f + 0.16f * FMath::PerlinNoise1D(T * 11.0f) + 0.10f * FMath::PerlinNoise1D(T * 27.0f + 40.0f);
	Light->SetWorldLocation(At + FVector(0.0, 0.0, 0.25 * BallCm));
	Light->SetSourceRadius(FMath::Max(BallCm * 0.6f, 2.0f));
	Light->SetIntensity(0.42f * BallCm * BallCm * (0.5f + 0.5f * Power) * Day * Flicker);
}

void USpellSubsystem::DrawStormHand(const FHandLook& Look, const colony::SpellCastView& Spell, uint32 Caster)
{
	ULightningBoltSubsystem* Lightning = GetWorld()->GetSubsystem<ULightningBoltSubsystem>();
	const USimSubsystem* Source = Bridge.Get();
	if (!Lightning || !Source || Spell.phase == static_cast<uint8>(colony::SpellPhase::Hands))
	{
		return;
	}
	// Arcs that jump off the fingers into the air and back, a new way fifteen times a second; more and longer as it nears.
	const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
	const uint32 Beat = static_cast<uint32>(FMath::FloorToInt32(T * 15.0f));
	const float Fade = 1.0f - 0.5f * FMath::Frac(T * 15.0f);
	const int32 Count = 2 + FMath::FloorToInt32(Spell.power * 4.0f);
	for (int32 I = 0; I < Count; ++I)
	{
		const uint32 Seed = HashCombineFast(HashCombineFast(Caster, Beat / (1u + static_cast<uint32>(I) % 3u)), static_cast<uint32>(I) * 7919u);
		const FRandomStream Own(static_cast<int32>(Seed));
		const FVector Out = (Own.VRand() + FVector(0.0, 0.0, 0.7)).GetSafeNormal();
		const float Long = Own.FRandRange(14.0f, 30.0f) * (0.6f + 0.9f * Spell.power);
		Lightning->DrawArc(Look.Palm + Own.VRand() * 4.0, Look.Palm + Out * Long, 1.6f + 1.2f * Spell.power, Fade * (0.35f + 0.65f * Spell.power), 0.30f, Seed);
	}
	// Over the spot the cloud flickers, feelers come down and a column of charged air stands, from the first moment.
	Lightning->CallDown(Caster, ToWorld(Spell.spotX, Spell.spotY, Spell.spotZ), Spell.power);
	// And in the last moments the ground reaches up for it.
	const float Near = FMath::Clamp((Spell.power - 0.5f) / 0.5f, 0.0f, 1.0f);
	if (Near <= 0.0f)
	{
		return;
	}
	const FVector Spot = ToWorld(Spell.spotX, Spell.spotY, Spell.spotZ);
	const int32 Feelers = 2 + FMath::FloorToInt32(Near * 7.0f);
	for (int32 I = 0; I < Feelers; ++I)
	{
		const uint32 Seed = HashCombineFast(HashCombineFast(Caster + 77u, Beat / (1u + static_cast<uint32>(I) % 2u)), static_cast<uint32>(I) * 6151u);
		const FRandomStream Own(static_cast<int32>(Seed));
		const float Turn = Own.FRandRange(0.0f, UE_TWO_PI);
		const FVector Foot = Spot + FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * (Own.FRand() * Spell.radius * 70.0f) + FVector(0.0, 0.0, 3.0);
		const FVector Tip = Foot + FVector(Own.FRandRange(-18.0f, 18.0f), Own.FRandRange(-18.0f, 18.0f), Own.FRandRange(18.0f, 55.0f) * (0.6f + Near));
		Lightning->DrawArc(Foot, Tip, 2.2f, Fade * (0.3f + 0.7f * Near), 0.24f, Seed);
	}
}

void USpellSubsystem::DrawChainHands(const FHandLook& Look, colony::Entity Caster, const colony::SpellCastView& Spell)
{
	ULightningBoltSubsystem* Lightning = GetWorld()->GetSubsystem<ULightningBoltSubsystem>();
	if (!Lightning)
	{
		return;
	}
	const ASimPawnActor* Actor = nullptr;
	const USkeletalMeshComponent* Mesh = SpellArmsOf(*GetWorld(), Caster, Actor);
	const auto PalmOf = [Mesh](const TCHAR* Hand, const TCHAR* Finger)
	{
		const FVector Wrist = Mesh->GetSocketLocation(Hand);
		return Mesh->GetBoneIndex(Finger) != INDEX_NONE ? FMath::Lerp(Wrist, Mesh->GetSocketLocation(Finger), 0.75) : Wrist;
	};
	const FVector Right = Mesh ? PalmOf(TEXT("hand_r"), TEXT("middle_01_r")) : Look.Palm;
	const FVector Left = Mesh && Mesh->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE ? PalmOf(TEXT("hand_l"), TEXT("middle_01_l")) : Right + FVector(0.0, 0.0, 18.0);
	const bool bThrows = Spell.phase == static_cast<uint8>(colony::SpellPhase::Throw);
	const uint32 Id = SpellId(Caster);
	// A new way fifteen times a second. Between the hands while it gathers, off the one that let it go afterwards.
	const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
	const uint32 Beat = static_cast<uint32>(FMath::FloorToInt32(T * 15.0f));
	const float Fade = 1.0f - 0.45f * FMath::Frac(T * 15.0f);
	const float Full = bThrows ? 1.0f - Spell.phaseT : Spell.power;
	const int32 Count = bThrows ? FMath::RoundToInt32(5.0f * Full) : 3 + FMath::FloorToInt32(7.0f * Full);
	for (int32 I = 0; I < Count; ++I)
	{
		const uint32 Seed = HashCombineFast(HashCombineFast(Id + 31u, Beat / (1u + static_cast<uint32>(I) % 3u)), static_cast<uint32>(I) * 7919u);
		const FRandomStream Own(static_cast<int32>(Seed));
		const FVector From = Right + Own.VRand() * 4.0;
		const bool bAcross = !bThrows && I % 3 != 2;
		const FVector To = bAcross ? Left + Own.VRand() * 4.5 : From + Own.VRand() * Own.FRandRange(7.0f, 17.0f);
		Lightning->DrawArc(From, To, 1.6f + 1.2f * Full, Fade * (0.3f + 0.7f * Full), 0.30f, Seed);
	}
	// The light of them on the hands, the face and the ground.
	Lightning->LightHands(Id, bThrows ? Right : (Right + Left) * 0.5, Full * FMath::Sqrt(Full) * (0.75f + 0.25f * FMath::Sin(T * 131.0f)));
}

void USpellSubsystem::DrawCasts(float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	if (Now.spellCasts.empty() && Hands.IsEmpty())
	{
		return;
	}
	const float Pace = static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	for (TPair<uint32, FHandLook>& Pair : Hands)
	{
		Pair.Value.bCasting = false;
	}
	for (const colony::SpellCastView& Spell : Now.spellCasts)
	{
		const float CastDelta = Rim3DSlowTime::BodySeconds(GetWorld(), Spell.caster, DeltaTime) * Pace;
		FHandLook& Look = Hands.FindOrAdd(SpellId(Spell.caster));
		Look.bCasting = Spell.phase != static_cast<uint8>(colony::SpellPhase::Hands);
		Look.Kind = Spell.kind;
		Look.Phase = Spell.phase;
		Look.PhaseT = Spell.phaseT;
		Look.Power = FMath::FInterpTo(Look.Power, Spell.power, CastDelta, 20.0f);
		Look.BallCm = FMath::FInterpTo(Look.BallCm, Spell.ball * 100.0f, CastDelta, 18.0f);
		const FVector Spot = ToWorld(Spell.spotX, Spell.spotY, Spell.spotZ);
		Look.Toward = (SpellIs(Spell.kind, colony::AbilityKind::Thunderbolt) ? Spot - ToWorld(Spell.x, Spell.y, Spell.z) : TowardOf(Spell)).GetSafeNormal(UE_SMALL_NUMBER, Look.Toward);
		Stats.CastFrames += Look.bCasting ? 1 : 0;
		Stats.HighestPower = FMath::Max(Stats.HighestPower, Spell.power);
	}
	for (auto It = Hands.CreateIterator(); It; ++It)
	{
		FHandLook& Look = It.Value();
		const colony::Entity Caster = static_cast<colony::Entity>(It.Key());
		const float HandDelta = Rim3DSlowTime::BodySeconds(GetWorld(), Caster, DeltaTime);
		const colony::SpellCastView* Spell = SpellCastOf(Now, Caster);
		PlaceHand(Look, Caster, HandDelta * Pace);
		if (Spell && Look.bCasting)
		{
			const bool bMe = Protagonist && Protagonist->GetControlled() == Caster;
			if (Look.Kind == static_cast<uint8>(colony::AbilityKind::Fireball))
			{
				DrawBall(It.Key(), Look.Palm, Look.BallCm, Look.Power, Look.PalmSpeed, bMe, false, HandDelta);
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_FireHold"), It.Key(), Look.Palm, 0.25f + 0.75f * Look.Power);
				}
				if (Blast && Random.FRand() < HandDelta * (3.0f + 9.0f * Look.Power))
				{
					Blast->AddTrail(Look.Palm + Random.VRand() * Look.BallCm * 0.6, FVector::DownVector, TEXT("flame"), 0.04f);  // a spark that gets away
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Frostbolt))
			{
				// Gone from the palm once it flies: the sim lets go of it at the end of the swing.
				if (UArcaneFxSubsystem* Arcane = GetWorld()->GetSubsystem<UArcaneFxSubsystem>(); Arcane && Look.BallCm > 0.5f)
				{
					Arcane->HoldShard(It.Key(), Look.Palm, Look.Toward, Look.Power);
				}
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_FrostHold"), It.Key(), Look.Palm, 0.25f + 0.75f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Shadowbolt))
			{
				if (UArcaneFxSubsystem* Arcane = GetWorld()->GetSubsystem<UArcaneFxSubsystem>(); Arcane && Look.BallCm > 0.5f)
				{
					Arcane->HoldGloom(It.Key(), Look.Palm, Look.BallCm, HandDelta);
				}
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_ShadowHold"), It.Key(), Look.Palm, 0.25f + 0.75f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::FrostNova))
			{
				// Cold runs off the raised hands and is drawn down with them; the ring itself is UFrostSubsystem's.
				if (Blast && Random.FRand() < HandDelta * (12.0f + 38.0f * Look.Power))
				{
					Blast->AddEntrySmoke(Look.Palm + Random.VRand() * 7.0, Look.PalmSpeed * 0.5 + Random.VRand() * 18.0 - FVector(0.0, 0.0, 40.0), 2.5f, 9.0f + 11.0f * Look.Power, 0.55f, 0.32f, FLinearColor(0.60f, 0.74f, 0.88f), 0.0f);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::DarkZone))
			{
				// Black runs off the hands like smoke that is too heavy to rise.
				if (Blast && Random.FRand() < HandDelta * (10.0f + 40.0f * Look.Power))
				{
					Blast->AddEntrySmoke(Look.Palm + Random.VRand() * 5.0, Look.PalmSpeed * 0.3 + Random.VRand() * 14.0 - FVector(0.0, 0.0, 34.0), 4.0f + 5.0f * Look.Power, 17.0f + 16.0f * Look.Power, 0.75f, 0.85f, FLinearColor(0.004f, 0.004f, 0.007f), 0.0f);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Twister))
			{
				// Dust goes round the hands, faster and faster; the storm itself is UCycloneSubsystem's.
				if (Blast && Random.FRand() < HandDelta * (12.0f + 30.0f * Look.Power))
				{
					const float Round = GetWorld()->GetTimeSeconds() * (5.0f + 9.0f * Look.Power) + Random.FRandRange(-0.4f, 0.4f);
					const FVector Out(FMath::Cos(Round), FMath::Sin(Round), 0.0);
					const FVector Along(-Out.Y, Out.X, 0.25);
					Blast->AddEntrySmoke(Look.Palm + Out * (9.0 + 9.0 * Look.Power), Look.PalmSpeed * 0.3 + Along * (90.0 + 160.0 * Look.Power), 1.5f, 7.0f + 6.0f * Look.Power, 0.40f, 0.45f, FLinearColor(0.20f, 0.16f, 0.11f), 0.0f);
				}
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_TwisterHold"), It.Key(), Look.Palm, 0.2f + 0.8f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Singularity))
			{
				// A small one over the palm, and dust that falls into it from all round.
				if (UGravitySubsystem* Gravity = GetWorld()->GetSubsystem<UGravitySubsystem>())
				{
					Gravity->HoldSeed(It.Key(), Look.Palm, Look.Power);
				}
				if (Blast && Random.FRand() < HandDelta * (8.0f + 26.0f * Look.Power))
				{
					const FVector Out = Random.VRand();
					const double Far = 22.0 + 26.0 * static_cast<double>(Look.Power);
					Blast->AddEntrySmoke(Look.Palm + Out * Far, Look.PalmSpeed * 0.5 - Out * (Far / 0.35), 5.0f, 1.0f, 0.34f, 0.45f, FLinearColor(0.34f, 0.27f, 0.20f), 0.0f);
				}
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_WellGather"), It.Key(), Look.Palm, 0.2f + 0.8f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::DimensionalDoor))
			{
				if (UPortalSubsystem* Doors = GetWorld()->GetSubsystem<UPortalSubsystem>())
				{
					Doors->HoldSeed(It.Key(), Look.Palm, Look.Power);
				}
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_DoorGather"), It.Key(), Look.Palm, 0.2f + 0.8f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Wave))
			{
				// Spray leaps up to the hands out of the ground they haul the water from, thicker the nearer it is.
				if (Blast && Random.FRand() < HandDelta * (12.0f + 40.0f * Look.Power))
				{
					Blast->AddEntrySmoke(Look.Palm + Random.VRand() * 9.0 - FVector(0.0, 0.0, 14.0), Look.PalmSpeed * 0.6 + Random.VRand() * 30.0 + FVector(0.0, 0.0, 40.0 + 120.0 * static_cast<double>(Look.Power)), 1.5f, 7.0f + 8.0f * Look.Power, 0.45f, 0.34f, FLinearColor(0.66f, 0.76f, 0.78f), 0.0f);
				}
			}
			else if (SpellRushes(static_cast<colony::AbilityKind>(Look.Kind)))
			{
				if (USurgeSubsystem* Surges = GetWorld()->GetSubsystem<USurgeSubsystem>(); Surges && Look.Phase != static_cast<uint8>(colony::SpellPhase::Throw))
				{
					Surges->Gather(Caster, static_cast<colony::AbilityKind>(Look.Kind), Look.Palm, Look.Power, HandDelta);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Meteor))
			{
				// Embers lift off the palms and are drawn up, faster and faster, to what is on its way.
				if (Blast && Random.FRand() < HandDelta * (10.0f + 44.0f * Look.Power))
				{
					Blast->AddTrail(Look.Palm + Random.VRand() * 7.0, FVector(Random.VRand() * 0.35 + FVector::UpVector).GetSafeNormal(), TEXT("flame"), 0.04f);
					Blast->AddEntrySmoke(Look.Palm + Random.VRand() * 6.0, Look.PalmSpeed * 0.3 + FVector(0.0, 0.0, 90.0 + 260.0 * static_cast<double>(Look.Power)), 2.0f, 9.0f + 7.0f * Look.Power, 0.55f, 0.34f, FLinearColor(0.10f, 0.085f, 0.075f), 0.5f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Blizzard))
			{
				// Cold breath runs off the hands as they stir the sky, and snow is drawn up from them; the cloud over there is UBlizzardSubsystem's.
				if (Blast && Random.FRand() < HandDelta * (14.0f + 34.0f * Look.Power))
				{
					Blast->AddEntrySmoke(Look.Palm + Random.VRand() * 6.0, Look.PalmSpeed * 0.45 + Random.VRand() * 22.0 + FVector(0.0, 0.0, 30.0 + 90.0 * static_cast<double>(Look.Power)), 2.0f, 9.0f + 9.0f * Look.Power, 0.50f, 0.30f, FLinearColor(0.62f, 0.72f, 0.82f), 0.0f);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::ChainLightning))
			{
				DrawChainHands(Look, Caster, *Spell);
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_BoltHold"), It.Key(), Look.Palm, 0.45f + 0.55f * Look.Power);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Roots))
			{
				// The ground stirs already under whoever it is for, and dust runs out of the hands that claw at it.
				const colony::ThingView* Whom = Spell->marks.empty() ? nullptr : Now.find(Spell->marks.front());
				if (Blast && Whom && Look.Phase == static_cast<uint8>(colony::SpellPhase::Charge))
				{
					float Debt = Random.FRand();
					Blast->AddLiftDust(ToWorld(Whom->x, Whom->y, Whom->z), 70.0f, 0.2f + 0.5f * Look.Power, HandDelta, Debt);
				}
				if (Blast && Random.FRand() < HandDelta * (6.0f + 14.0f * Look.Power))
				{
					Blast->AddEntrySmoke(Look.Palm + Random.VRand() * 5.0, Look.PalmSpeed * 0.2 - FVector(0.0, 0.0, 45.0), 1.5f, 8.0f, 0.5f, 0.4f, FLinearColor(0.16f, 0.12f, 0.08f), 0.0f);
				}
			}
			else if (SpellIs(Look.Kind, colony::AbilityKind::Levitation))
			{
				// The ground stirs under them before they leave it.
				if (const colony::ThingView* View = Now.find(Caster); Blast && View)
				{
					float Debt = Random.FRand();
					Blast->AddLiftDust(ToWorld(View->x, View->y, View->z), 60.0f, 0.3f + 0.7f * Look.Power, HandDelta * Pace, Debt);
				}
			}
			else if (Look.Kind == static_cast<uint8>(colony::AbilityKind::Thunderbolt))
			{
				DrawStormHand(Look, *Spell, It.Key());
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_BoltHold"), It.Key(), Look.Palm, 0.35f + 0.65f * Look.Power);
					if (Spell->power > 0.5f)
					{
						Sounds->HoldLoop(TEXT("Spell_BoltAir"), It.Key(), ToWorld(Spell->spotX, Spell->spotY, Spell->spotZ + 0.3f), (Spell->power - 0.5f) * 2.0f);
					}
				}
			}
		}
		if (!Spell && !Bodies.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

void USpellSubsystem::DrawBalls(float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	const colony::Snapshot& Before = Source->GetPreviousSnapshot();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>();
	for (const colony::SpellBallView& View : Now.spellBalls)
	{
		if (!View.ability.valid() || Source->GetSim()->defs().get(View.ability).text("kind", "") != "Fireball")
		{
			continue;  // UArcaneFxSubsystem has the others
		}
		const float BallDelta = Rim3DSlowTime::BodySeconds(GetWorld(), View.caster, DeltaTime);
		FVector At(View.x, View.y, View.z);
		for (const colony::SpellBallView& Older : Before.spellBalls)
		{
			if (Older.id == View.id)
			{
				At = FMath::Lerp(FVector(Older.x, Older.y, Older.z), At, static_cast<double>(Source->GetBlendAlpha()));
			}
		}
		FVector World = Source->GetWorldOrigin() + At * 100.0;
		// It leaves from the hand that is drawn, and is on the sim's own way a moment later.
		if (const FHandLook* Look = Hands.Find(SpellId(View.caster)); Look && View.age < 0.25f)
		{
			World = FMath::Lerp(Look->Palm, World, FMath::SmoothStep(0.0, 1.0, static_cast<double>(View.age) / 0.25));
		}
		const FVector Going = FVector(View.vx, View.vy, View.vz) * 100.0;
		const uint32 Key = SpellThrownKey | View.id;
		// In the air it is simulated gas, a ball with its tail torn off it by the wind; its light is the same as in the hand.
		const bool bGas = Gas && Gas->IsReady();
		if (bGas)
		{
			Gas->Fly(Key, World, Going, View.ball * 100.0f, View.power, View.age);
		}
		DrawBall(Key, World, View.ball * 100.0f, View.power, Going, true, bGas, BallDelta);
		++Stats.BallFrames;
		if (Blast)
		{
			Blast->AddTrail(World, -Going.GetSafeNormal(), TEXT("flame"), BallDelta * (1.0f + 2.0f * View.power));
			if (View.power > 0.3f && !bGas)
			{
				Blast->AddTrail(World - Going.GetSafeNormal() * (View.ball * 120.0f), -Going.GetSafeNormal(), TEXT("puff"), BallDelta);
			}
		}
		if (Sounds)
		{
			Sounds->HoldLoop(TEXT("Spell_FireFly"), Key, World, 0.4f + 0.6f * View.power);
		}
	}
	for (auto It = Balls.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen == GFrameCounter)
		{
			continue;
		}
		if (UStaticMeshComponent* Mesh = It.Value().Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
		if (UPointLightComponent* Light = It.Value().Light.Get())
		{
			Light->DestroyComponent();
		}
		It.RemoveCurrent();
	}
}

void USpellSubsystem::PlaceHand(FHandLook& Look, colony::Entity Caster, float Delta)
{
	const FVector Before = Look.Palm;
	const ASimPawnActor* Actor = nullptr;
	const USkeletalMeshComponent* Mesh = SpellArmsOf(*GetWorld(), Caster, Actor);
	const USimSubsystem* Source = Bridge.Get();
	const colony::SpellCastView* Own = SpellCastOf(Source->GetCurrentSnapshot(), Caster);
	if (Mesh)
	{
		// On the hand as it is drawn this frame: the pose of the last step is the one it was drawn with.
		const FVector Hand = Mesh->GetSocketLocation(TEXT("hand_r"));
		Look.Palm = Hand;
		if (const FCastBody* Body = Bodies.Find(SpellId(Caster)))
		{
			const colony::cast::Pose& Pose = Body->Motion.pose();
			const FVector Off = BodyTubes::F(colony::arm::sub(Pose.orb, Pose.arm[1].hand));
			const double Length = SpellArmLength(*Mesh) * static_cast<double>(Pose.arm[1].weight);
			Look.Palm += (Actor->GetActorForwardVector() * Off.X + Actor->GetActorRightVector() * Off.Y + Actor->GetActorUpVector() * Off.Z) * Length;
		}
	}
	else if (Own)
	{
		// No arm to hold it with (another kind of body): where the sim has the hand.
		Look.Palm = ToWorld(Own->x, Own->y, Own->z);
	}
	if (Look.bPlaced && Delta > 0.0f)
	{
		Look.PalmSpeed = ((Look.Palm - Before) / static_cast<double>(Delta)).GetClampedToMaxSize(1500.0);
	}
	Look.bPlaced = true;
	if (!Own || !Look.bCasting || !Actor)
	{
		return;
	}
	colony::cast::Input In;
	const bool bThrows = Look.Phase == static_cast<uint8>(colony::SpellPhase::Throw);
	const bool bKnell = SpellIs(Look.Kind, colony::AbilityKind::Knell);
	switch (static_cast<colony::AbilityKind>(Look.Kind))
	{
	case colony::AbilityKind::Fireball: In.kind = colony::cast::Kind::Fire; break;
	case colony::AbilityKind::ColdCone: In.kind = colony::cast::Kind::Frost; break;
	case colony::AbilityKind::Knell: In.kind = colony::cast::Kind::Knell; break;
	case colony::AbilityKind::Frostbolt: In.kind = colony::cast::Kind::Bolt; break;
	case colony::AbilityKind::Shadowbolt: In.kind = colony::cast::Kind::Shadow; break;
	case colony::AbilityKind::FrostNova: In.kind = colony::cast::Kind::Nova; break;
	case colony::AbilityKind::DarkZone: In.kind = colony::cast::Kind::Maw; break;
	case colony::AbilityKind::ChainLightning: In.kind = colony::cast::Kind::Chain; break;
	case colony::AbilityKind::Singularity: In.kind = colony::cast::Kind::Crush; break;
	case colony::AbilityKind::Meteor: In.kind = colony::cast::Kind::Haul; break;
	case colony::AbilityKind::DimensionalDoor: In.kind = colony::cast::Kind::Crush; break;  // both hands press the air till it gives
	case colony::AbilityKind::Blizzard: In.kind = colony::cast::Kind::Blizzard; break;
	case colony::AbilityKind::Levitation: In.kind = colony::cast::Kind::Rise; break;
	case colony::AbilityKind::TimeStop:
	{
		In.kind = colony::cast::Kind::Halt;
		const colony::ThingView* Body = Source->GetCurrentSnapshot().find(Caster);
		In.armed = Body && Body->weapon.valid();
		break;
	}
	case colony::AbilityKind::Shockwave: In.kind = colony::cast::Kind::Shock; break;
	case colony::AbilityKind::BlastWave: In.kind = colony::cast::Kind::Ring; break;
	case colony::AbilityKind::DragonBreath: In.kind = colony::cast::Kind::Breath; break;
	case colony::AbilityKind::Wave: In.kind = colony::cast::Kind::Tide; break;
	case colony::AbilityKind::Roots: In.kind = colony::cast::Kind::Roots; break;
	case colony::AbilityKind::PsychicScream: In.kind = colony::cast::Kind::Scream; break;
	default: In.kind = colony::cast::Kind::Storm; break;
	}
	In.power = Own->power;
	In.swing = bThrows && !SpellIs(Look.Kind, colony::AbilityKind::Thunderbolt) && !SpellIs(Look.Kind, colony::AbilityKind::Twister) ? Look.PhaseT : -1.0f;
	if (const colony::SpellNumbers* Numbers = bKnell && bThrows && Own->ability.valid() ? Source->GetSim()->spells().numbers(Source->GetSim()->defs().get(Own->ability).defName()) : nullptr)
	{
		// From one pulse to the next, a palm each time: right, left, right.
		In.swing = Own->shot > 0 ? FMath::Clamp(Own->sinceShot * colony::kStepsPerRealSecondAt1x / static_cast<float>(FMath::Max(Numbers->gap, 1)), 0.0f, 1.0f) : -1.0f;
		In.left = Own->shot == 2;
		In.more = Own->shot < Numbers->shots;
	}
	In.ball = Mesh ? static_cast<float>(Look.BallCm / SpellArmLength(*Mesh)) : 0.0f;
	In.way = BodyTubes::V(FVector(FVector::DotProduct(Look.Toward, Actor->GetActorForwardVector()), FVector::DotProduct(Look.Toward, Actor->GetActorRightVector()),
		FVector::DotProduct(Look.Toward, Actor->GetActorUpVector())));
	CastWith(Caster, In);
}

void USpellSubsystem::CastWith(colony::Entity Caster, const colony::cast::Input& In)
{
	FCastBody& Body = Bodies.FindOrAdd(SpellId(Caster));
	const float Speed = Body.In.speed;
	Body.In = In;
	Body.In.on = true;
	Body.In.speed = Speed;
	Body.bFed = true;
}

bool USpellSubsystem::IsBodyCasting(colony::Entity Caster) const
{
	return Bodies.Contains(SpellId(Caster));
}

float USpellSubsystem::GetOpenMouth(colony::Entity Caster) const
{
	const FCastBody* Body = Bodies.Find(SpellId(Caster));
	return Body ? Body->Mouth : 0.0f;
}

void USpellSubsystem::MoveBodies(float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	// The sim's own time: it goes faster with the game and stands still with it.
	const float WorldDelta = DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
	for (auto It = Blinkers.CreateIterator(); It; ++It)
	{
		const colony::Entity Who = static_cast<colony::Entity>(It.Key());
		if (It.Value() < SpellBlinkSeconds)
		{
			colony::cast::Input In;
			In.kind = colony::cast::Kind::Blink;
			In.power = 1.0f;
			In.swing = It.Value() / SpellBlinkSeconds;
			const colony::ThingView* View = Source->GetCurrentSnapshot().find(Who);
			In.armed = View && View->weapon.valid() && View->hands != 2;
			CastWith(Who, In);
			It.Value() += Rim3DSlowTime::BodySeconds(GetWorld(), Who, WorldDelta);
		}
		else
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		FCastBody& Body = It.Value();
		const float Delta = WorldDelta > 0.0f ? Rim3DSlowTime::BodySeconds(GetWorld(), static_cast<colony::Entity>(It.Key()), WorldDelta) : 0.0f;
		const ASimPawnActor* Actor = nullptr;
		const USkeletalMeshComponent* Mesh = SpellArmsOf(*GetWorld(), static_cast<colony::Entity>(It.Key()), Actor);
		UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
		// The mouse has the hands (free hand mode): the spell lets them go, as softly as ever.
		Body.In.on = Body.bFed && Mesh && !(FreeHand && FreeHand->IsOnFor(Actor));
		if (Actor && Delta > 0.0f)
		{
			const FVector At = Actor->GetActorLocation();
			const float Now = Body.bSeen ? static_cast<float>(FVector::Dist2D(At, Body.Before)) / (Delta * 100.0f) : 0.0f;
			Body.In.speed = FMath::Min(FMath::FInterpTo(Body.In.speed, Now, Delta, 6.0f), 8.0f);
			Body.Before = At;
			const FVector Hand = Mesh ? Mesh->GetSocketLocation(TEXT("hand_r")) - At : Body.Hand;
			if (Body.bSeen)
			{
				Stats.MostSwing = FMath::Max(Stats.MostSwing, static_cast<float>(FVector::Dist(Hand, Body.Hand)) / (FMath::Max(Delta, 1.0f / 60.0f) * 100.0f));
			}
			Body.Hand = Hand;
			Body.bSeen = true;
		}
		// Long frames in full, a quarter of a second at a time.
		for (float Left = Delta; Left > 0.0f; Left -= 0.25f)
		{
			Body.Motion.step(Body.In, FMath::Min(Left, 0.25f));
		}
		// A breath is drawn in through parted lips; a roar and the fire itself come out of a wide open mouth.
		const bool bBreath = Body.In.kind == colony::cast::Kind::Breath;
		const bool bRoars = bBreath || Body.In.kind == colony::cast::Kind::Shock || Body.In.kind == colony::cast::Kind::Ring;
		const float Open = !Body.In.on || !bRoars ? 0.0f : Body.In.swing >= 0.0f ? (Body.In.swing < 0.85f ? 1.0f : 0.35f) : bBreath ? 0.32f : 0.0f;
		Body.Mouth = FMath::FInterpTo(Body.Mouth, Open, Delta, Open > Body.Mouth ? 26.0f : 9.0f);
		const bool bOver = !Body.In.on && Body.Motion.over() && Delta > 0.0f;
		Body.bFed = false;
		if (Anim)
		{
			Anim->SetCastPose(bOver ? colony::cast::Pose() : Body.Motion.pose());
			++Stats.BodyFrames;
		}
		if (bOver)
		{
			It.RemoveCurrent();
		}
	}
}

// ---------------------------------------------------------------------------
// What happens

void USpellSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim() || !Event.def.valid())
	{
		return;
	}
	const FString What = UTF8_TO_TCHAR(Event.message.c_str());
	const std::string Kind = Source->GetSim()->defs().get(Event.def).text("kind", "");
	const bool bFire = Kind == "Fireball";
	const bool bCold = Kind == "ColdCone";
	const bool bKnell = Kind == "Knell";
	const bool bIce = Kind == "Frostbolt";
	const bool bShadow = Kind == "Shadowbolt";
	const bool bNova = Kind == "FrostNova";
	const bool bMaw = Kind == "DarkZone";
	const bool bTwister = Kind == "Twister";
	const bool bChain = Kind == "ChainLightning";
	if (Kind == "Singularity" && (What == TEXT("open") || What == TEXT("shut")))
	{
		return;  // over its spot: UGravitySubsystem
	}
	if (Kind == "DimensionalDoor" && What != TEXT("charge") && What != TEXT("broken") && What != TEXT("out"))
	{
		return;  // its two ends and what goes through: UPortalSubsystem
	}
	if (Kind == "TimeStop" && What != TEXT("charge") && What != TEXT("broken"))
	{
		return;  // the world: UTimeStopSubsystem
	}
	if (Kind == "Meteor" && What != TEXT("charge") && What != TEXT("broken") && What != TEXT("out"))
	{
		return;  // on its way and where it strikes: UMeteorSubsystem
	}
	if (Kind == "Blizzard" && What != TEXT("charge") && What != TEXT("broken") && What != TEXT("out"))
	{
		return;  // over its spot: UBlizzardSubsystem
	}
	if (bNova && What != TEXT("nova") && What != TEXT("charge") && What != TEXT("broken") && What != TEXT("out"))
	{
		return;  // the ice at their feet: UFrostSubsystem
	}
	if (Kind == "Wave" && What != TEXT("charge") && What != TEXT("broken") && What != TEXT("out"))
	{
		return;  // the water: UWaveSubsystem
	}
	if (Kind == "Levitation" && What != TEXT("charge") && What != TEXT("broken") && What != TEXT("out"))
	{
		return;  // in the air: ULevitateSubsystem
	}
	const FVector At = ToWorld(Event.x, Event.y, Event.z);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bMe = Protagonist && Protagonist->GetControlled() == Event.thing;
	const TCHAR* Cue = nullptr;
	if (What == TEXT("charge"))
	{
		Cue = bFire ? TEXT("Spell_FireCharge") : bCold ? TEXT("Spell_ColdBreath") : bKnell ? TEXT("Spell_KnellDraw") : bIce ? TEXT("Spell_FrostGrow") : bMaw ? TEXT("Spell_MawCall") : bTwister ? TEXT("Spell_TwisterCall") : bChain ? TEXT("Spell_ChainCall") : Kind == "PsychicScream" ? TEXT("Spell_ScreamDraw") : Kind == "Levitation" ? TEXT("Spell_FlightCall") : Kind == "Singularity" ? TEXT("Spell_WellCall") : Kind == "TimeStop" ? TEXT("Spell_StopCall") : Kind == "Shockwave" ? TEXT("Spell_ShockRaise") : Kind == "BlastWave" ? TEXT("Spell_RingGather") : Kind == "DragonBreath" ? TEXT("Spell_BreathIn") : Kind == "Roots" ? TEXT("Spell_RootsCall") : Kind == "DimensionalDoor" ? TEXT("Spell_DoorCall") : Kind == "Meteor" ? TEXT("Spell_MeteorCall") : Kind == "Blizzard" ? TEXT("Spell_BlizzardCall") : bShadow ? TEXT("Spell_ShadowCall") : bNova ? TEXT("Spell_NovaCall") : Kind == "Wave" ? TEXT("Spell_WaveCall") : TEXT("Spell_BoltCall");
	}
	else if (What == TEXT("full"))
	{
		Cue = bShadow ? nullptr : bIce ? TEXT("Spell_FrostFull") : TEXT("Spell_FireFull");
		if (Blast && bFire)
		{
			Blast->AddHazeRing(At, 20.0f, 110.0f, 0.35f, 0.35f);
		}
	}
	else if (What == TEXT("away"))
	{
		Cue = bShadow ? TEXT("Spell_ShadowThrow") : bIce ? TEXT("Spell_FrostThrow") : TEXT("Spell_FireThrow");
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.35f, 0.16f, 20.0f);
		}
	}
	else if (What == TEXT("burst"))
	{
		++Stats.Bursts;
		if (Blast)
		{
			// The shock wave: hard rings through the air and a wall of dust racing out over the ground. The fireball itself
			// is simulated gas (UBlastFxSubsystem asks for it with the Explosion), what goes on burning the fire's own.
			const float Power = FMath::Clamp(Event.amount, 0.0f, 1.0f);
			const float Wide = FMath::Lerp(380.0f, 1500.0f, Power);
			Blast->AddHazeRing(At, 40.0f, Wide, FMath::Lerp(0.28f, 0.50f, Power), 0.55f + 0.45f * Power);
			Blast->AddHazeRing(At, 20.0f, Wide * 0.6f, FMath::Lerp(0.20f, 0.36f, Power), 0.45f + 0.35f * Power);
			const float Ground = Source->GetSim()->map().heightAt(Event.x, Event.y, Event.cell.level);
			if (Event.z - Ground < 2.0f)
			{
				const EImpactDust Dust = UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level);
				Blast->AddSlamImpact(ToWorld(Event.x, Event.y, Ground), FVector::DownVector, 0.6f + 1.1f * Power, Dust);
			}
		}
	}
	else if (What == TEXT("gloom"))
	{
		Cue = TEXT("Spell_ShadowBurst");
	}
	else if (What == TEXT("nova"))
	{
		Cue = TEXT("Spell_NovaBurst");
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.60f, 0.30f, 15.0f);
		}
	}
	else if (What == TEXT("blast"))
	{
		// It kicks back through the arms of whoever lets it go. (UFrostSubsystem has the wind and its sound.)
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.75f, 0.45f, 17.0f);
		}
	}
	else if (What == TEXT("chain"))
	{
		Cue = TEXT("Spell_ChainStrike");
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.70f, 0.32f, 26.0f);
		}
	}
	else if (What == TEXT("scream"))
	{
		// It is a mind that screams, no throat: the sound comes from the head and goes through everybody's.
		Cue = TEXT("Spell_Scream");
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.85f, 0.60f, 31.0f);
		}
	}
	else if (What == TEXT("terror"))
	{
		Cue = TEXT("Spell_ScreamGrip");
	}
	else if (What == TEXT("shock"))
	{
		Cue = TEXT("Spell_ChainShock");
	}
	else if (What == TEXT("ground") && bChain)
	{
		Cue = TEXT("Spell_ChainShock");
		if (Blast)
		{
			const EImpactDust Dust = UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level);
			Blast->AddSurfaceImpact(At, FVector::UpVector, FVector::UpVector, 2.2f, Dust);
		}
	}
	else if (What == TEXT("pulse"))
	{
		Cue = TEXT("Spell_KnellPulse");
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.40f, 0.14f, 24.0f);
		}
	}
	else if (What == TEXT("knock"))
	{
		Cue = TEXT("Spell_KnellHit");
	}
	else if (What == TEXT("shatter"))
	{
		Cue = TEXT("Spell_FrostHit");
	}
	else if (What == TEXT("open"))
	{
		Cue = bTwister ? TEXT("Cyclone_TouchDown") : TEXT("Spell_MawOpen");
		if (UShooterFeelSubsystem* Feel = bMe ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			Feel->AddShake(0.35f, 0.40f, 9.0f);
		}
	}
	else if (What == TEXT("bite"))
	{
		Cue = TEXT("Spell_MawBite");
	}
	else if (What == TEXT("close"))
	{
		Cue = TEXT("Spell_MawClose");
	}
	else if (What == TEXT("leave"))
	{
		Cue = TEXT("Spell_BlinkOut");
	}
	else if (What == TEXT("arrive"))
	{
		Cue = TEXT("Spell_BlinkIn");
		Blinkers.Add(SpellId(Event.thing), 0.0f);
		const colony::ThingView* Blinker = Source->GetCurrentSnapshot().find(Event.thing);
		if (AProtagonistPawn* Walker = bMe && !(Blinker && Blinker->levitation.on) ? GetWalker() : nullptr)
		{
			Walker->BlinkTo(FVector2D(Event.x, Event.y), Event.cell.level);
		}
	}
	else if (What == TEXT("strike"))
	{
		++Stats.Strikes;
	}
	else if (What == TEXT("out"))
	{
		Cue = TEXT("Spell_Fizzle");
	}
	else if (What == TEXT("broken"))
	{
		Cue = TEXT("Spell_Fizzle");
		if (bMe)
		{
			Say(TEXT("You lose hold of it"));
			StopAiming();
		}
	}
	if (Cue)
	{
		if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
		{
			Sounds->PlayCue(Cue, At);
		}
	}
}
