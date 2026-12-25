#include "SpellSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "AbilitySubsystem.h"
#include "BlastFxSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FreeHandSubsystem.h"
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
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "SpellGuideSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"

#include <string>

namespace
{
	constexpr float SpellAimFar = 220.0f;          // metres the crosshair reaches
	constexpr float SpellArmOutSeconds = 0.55f;    // from the throw to the arm hanging again
	constexpr float SpellThrustSeconds = 0.22f;    // of it driving forward
	constexpr float SpellFireRadius = 0.72f;       // the fire's own radius for a ball that size: its tongues reach half as far again
	constexpr uint32 SpellThrownKey = 0x80000000u;
	/** The slots of the bar that are spells, and their keys. */
	constexpr int32 SpellSlots[] = {8, 9};

	const TCHAR* const SpellSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	uint32 SpellId(colony::Entity Thing) { return static_cast<uint32>(entt::to_integral(Thing)); }

	ERim3DAction SpellAction(int32 Slot) { return Slot == 8 ? ERim3DAction::Ability8 : ERim3DAction::Ability9; }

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
	if (!Spell || Spell->kind != static_cast<uint8>(colony::AbilityKind::Fireball))
	{
		return false;  // lightning is called with the arm alone: they look and run where they like
	}
	const AProtagonistPawn* Walker = GetWalker();
	if (Walker && Walker->GetThing() == Pawn && !bScripted)
	{
		OutYaw = Walker->GetYaw();  // with the view, as with a gun up
		return true;
	}
	const colony::ThingView* View = Source->GetCurrentSnapshot().find(Pawn);
	if (!View || FMath::Square(Spell->spotX - View->x) + FMath::Square(Spell->spotY - View->y) < 0.09f)
	{
		return false;
	}
	OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Spell->spotY - View->y, Spell->spotX - View->x));
	return true;
}

bool USpellSubsystem::FillTile(int32 Slot, FAbilityTile& Tile) const
{
	if (Slot != SpellSlots[0] && Slot != SpellSlots[1])
	{
		return false;
	}
	Tile.Key = Rim3DKeys::GetKeyLabel(SpellAction(Slot));
	Tile.Color = Slot == 8 ? FLinearColor(1.0f, 0.55f, 0.20f) : FLinearColor(0.55f, 0.70f, 1.0f);
	Tile.bSelected = AimSlot == Slot;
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
	return true;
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
		if (Spell->kind == static_cast<uint8>(Def->kind))
		{
			Send(colony::AbilityAction::PutOut, Slot, false);  // thought better of it: the psy comes back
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
			Say(FString::Printf(TEXT("That takes %.0f psy, you have %.0f"), One.psy, Mine->psy));
			return;
		}
	}
	AimSlot = Slot;
	Aim();
	if (Def->kind == colony::AbilityKind::Fireball)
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
	AimSlot = Slot == 8 ? Slot : -1;
	bAsked = AimSlot >= 0;
	AskedFor = 0.0f;
}

void USpellSubsystem::ReleaseForTest()
{
	Send(colony::AbilityAction::Release, 8, false);
}

void USpellSubsystem::Aim()
{
	const USimSubsystem* Source = Bridge.Get();
	const AProtagonistPawn* Walker = GetWalker();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const colony::ThingView* Me = Sim && Walker ? Source->GetCurrentSnapshot().find(Walker->GetThing()) : nullptr;
	const colony::AbilityDef* Def = DefOf(AimSlot);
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
	if (Def->kind == colony::AbilityKind::Fireball)
	{
		return;
	}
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
	bSpotOk = Sim->spells().canStrike(Me->id, *Def, static_cast<float>(Spot.X), static_cast<float>(Spot.Y), static_cast<float>(Spot.Z), Level, Why);
	SpotWhy = bSpotOk ? FString() : FString(UTF8_TO_TCHAR(Why.c_str()));
	if (bSpotOk)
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
	if (Def->kind == colony::AbilityKind::Thunderbolt)
	{
		if (bAway || (bRight && !bFocus))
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
			if (!Whom || !Walker || !Source->GetSim()->spells().canStrike(Walker->GetThing(), *Def, Whom->x, Whom->y, Whom->z, Level, Why))
			{
				Say(Why.empty() ? FString(TEXT("Not there")) : FString(UTF8_TO_TCHAR(Why.c_str())));
				return;
			}
			AimPoint = FVector(Whom->x, Whom->y, Source->GetSim()->map().heightAt(Whom->x, Whom->y, Level));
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
	// Fire in the hand.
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
	NoteFor = FMath::Max(0.0f, NoteFor - DeltaTime);
	bPath = false;
	const colony::AbilityView* Mine = FindMine();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bKeys = Mine && PC && !Rim3DKeys::AreGameKeysBlocked();
	if (bKeys)
	{
		for (const int32 Slot : SpellSlots)
		{
			if (Rim3DKeys::WasPressed(PC, SpellAction(Slot)))
			{
				PressSpell(Slot);
			}
		}
	}
	if (AimSlot >= 0)
	{
		const colony::ThingView* Me = Mine ? Source->GetCurrentSnapshot().find(Mine->pawn) : nullptr;
		const colony::SpellCastView* Spell = FindMyCast();
		const colony::AbilityDef* Def = DefOf(AimSlot);
		const bool bFire = Def && Def->kind == colony::AbilityKind::Fireball;
		AskedFor += DeltaTime;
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
			Aim();
			ReadMouse();
		}
	}
	if (AimSlot >= 0)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::Attack, true);
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, true);
		bMouseTaken = true;
	}
	else if (bMouseTaken && PC && !PC->IsInputKeyDown(EKeys::LeftMouseButton) && !PC->IsInputKeyDown(EKeys::RightMouseButton))
	{
		const AProtagonistPawn* Walker = GetWalker();
		const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
		const UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
		if (!(Walker && Walker->IsJetAiming()) && !(FreeHand && FreeHand->IsOn()) && !(Abilities && Abilities->IsAiming()))
		{
			Rim3DKeys::SetSuppressed(ERim3DAction::Attack, false);
			Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
			bMouseTaken = false;
		}
	}
	if (EnsureScene())
	{
		DrawCasts(DeltaTime);
		DrawBalls(DeltaTime);
	}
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
	const bool bChoosing = Def && Def->kind == colony::AbilityKind::Thunderbolt;
	const bool bCalling = Spell && Spell->kind == static_cast<uint8>(colony::AbilityKind::Thunderbolt);
	if (bChoosing || bCalling)
	{
		// Only the ring on the ground, closing as it comes: nothing stands over the spot (sneed 12-24).
		const FVector Spot = bCalling ? ToWorld(Spell->spotX, Spell->spotY, Spell->spotZ) : ToWorld(static_cast<float>(AimPoint.X), static_cast<float>(AimPoint.Y), static_cast<float>(AimPoint.Z));
		const colony::SpellNumbers* Numbers = Def ? Sim.spells().numbers(Def->defName) : nullptr;
		FSpellGuide Guide;
		Guide.Look = ESpellLook::Storm;
		Guide.WideCm = 0.0f;
		Guide.At = Spot;
		Guide.RadiusCm = 100.0f * (bCalling ? Spell->radius : Numbers ? Sim.spells().radiusOf(*Numbers, 1.0f) : 2.4f);
		Guide.Charge = bCalling ? Spell->power : 0.0f;
		Guide.bReaches = bCalling || bSpotOk;
		Guide.Strength = bCalling ? 1.0f : 0.8f;
		Guides->Draw(TEXT("SpellStorm"), Guide);
		++Stats.GuideFrames;
		return;
	}
	if (!Spell || !Def || Spell->phase == static_cast<uint8>(colony::SpellPhase::Hands))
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
	Guide.Look = ESpellLook::Fire;
	Guide.Line.Reserve(static_cast<int32>(Path.points.size()));
	for (size_t I = 0; I < Path.points.size(); ++I)
	{
		const double Left = 1.0 - static_cast<double>(I) / static_cast<double>(Path.points.size() - 1);
		Guide.Line.Add(ToWorld(Path.points[I].x, Path.points[I].y, Path.points[I].z) + Shift * Left);
	}
	Guide.WideCm = 24.0f + 22.0f * Power;
	Guide.Charge = Power;
	Guide.bReaches = Path.reaches || (Path.pawn && Path.hit != colony::kNoEntity);
	if (Path.lands)
	{
		Guide.At = ToWorld(Path.x, Path.y, Path.z);
		Guide.Normal = FVector(Path.nx, Path.ny, Path.nz);
		// The ring marks where it goes off, a third as wide as its fire reaches (sneed 12-24: the full width was too big to aim by).
		Guide.RadiusCm = 34.0f * Sim.spells().radiusOf(*Numbers, Power);
		if (Path.pawn && Path.hit != colony::kNoEntity)
		{
			// It bursts on them; the ring lies on the ground under them.
			Guide.Target = Guide.At;
			Guide.TargetCm = 85.0f;
			Guide.Normal = FVector::UpVector;
			Guide.At.Z = ToWorld(0.0f, 0.0f, Sim.map().heightAt(Path.x, Path.y, Sim.map().levelNear(Path.x, Path.y, Path.z, 0))).Z;
		}
	}
	Guides->Draw(TEXT("SpellFire"), Guide);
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
	if (Spell && Spell->phase != static_cast<uint8>(colony::SpellPhase::Hands))
	{
		// Round the crosshair: it fills as the fire swells or the lightning nears, then runs out while a full fire is held.
		const bool bHeld = Spell->phase == static_cast<uint8>(colony::SpellPhase::Hold);
		const bool bFire = Spell->kind == static_cast<uint8>(colony::AbilityKind::Fireball);
		const float Share = bHeld ? 1.0f - Spell->phaseT : Spell->power;
		const float Radius = 27.0f * Scale;
		Draw->PathArcTo(Middle, Radius, 0.0f, UE_TWO_PI, 48);
		Draw->PathStroke(IM_COL32(0, 0, 0, 90), 0, 3.5f * Scale);
		Draw->PathArcTo(Middle, Radius, -UE_HALF_PI, -UE_HALF_PI + UE_TWO_PI * FMath::Clamp(Share, 0.001f, 1.0f), 48);
		Draw->PathStroke(bHeld && Spell->secondsLeft < 0.7f ? Bad : bFire ? IM_COL32(255, 168, 74, 240) : IM_COL32(176, 200, 255, 240), 0, 2.4f * Scale);
	}
	if (!Def)
	{
		return;
	}
	const UAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UAbilitySubsystem>();
	const ImVec2 Foot(Middle.x, Viewport->Pos.y + Viewport->Size.y - (Abilities ? Abilities->GetBarRoom() : 80.0f * Scale) - 18.0f * Scale);
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bFocus = Protagonist && Protagonist->GetFocusTarget() != colony::kNoEntity;
	const FString Key = Rim3DKeys::GetKeyLabel(SpellAction(AimSlot));
	if (Def->kind == colony::AbilityKind::Thunderbolt)
	{
		if (!bSpotOk && !SpotWhy.IsEmpty())
		{
			SpellText(Draw, SpotWhy, 15.0f * Scale, ImVec2(Middle.x, Middle.y + 46.0f * Scale), Bad);
		}
		SpellText(Draw, FString::Printf(TEXT("left button: strike there    %s%s: never mind"), bFocus ? TEXT("right button: strike your target    ") : TEXT(""), *Key), 14.0f * Scale, Foot, Dim);
		return;
	}
	if (bPath && !Path.reaches)
	{
		SpellText(Draw, TEXT("out of reach"), 14.0f * Scale, ImVec2(Middle.x, Middle.y + 46.0f * Scale), Bad);
	}
	SpellText(Draw, FString::Printf(TEXT("left button: throw    %s%s: put it out"), bFocus ? TEXT("right button: throw at your target    ") : TEXT(""), *Key), 14.0f * Scale, Foot, Dim);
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

void USpellSubsystem::DrawCasts(float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	if (Now.spellCasts.empty() && Hands.IsEmpty())
	{
		return;
	}
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	for (TPair<uint32, FHandLook>& Pair : Hands)
	{
		Pair.Value.bCasting = false;
	}
	for (const colony::SpellCastView& Spell : Now.spellCasts)
	{
		FHandLook& Look = Hands.FindOrAdd(SpellId(Spell.caster));
		if (Look.Arm <= 0.0f)
		{
			Look.Hand = FVector::ZeroVector;
			Look.HandSpeed = FVector::ZeroVector;
			Look.Palm = ToWorld(Spell.x, Spell.y, Spell.z);
		}
		Look.bCasting = Spell.phase != static_cast<uint8>(colony::SpellPhase::Hands);
		Look.SinceCast = 100.0f;
		Look.Kind = Spell.kind;
		Look.Phase = Spell.phase;
		Look.PhaseT = Spell.phaseT;
		Look.Power = FMath::FInterpTo(Look.Power, Spell.power, Delta, 20.0f);
		Look.BallCm = FMath::FInterpTo(Look.BallCm, Spell.ball * 100.0f, Delta, 18.0f);
		const FVector Spot = ToWorld(Spell.spotX, Spell.spotY, Spell.spotZ);
		Look.Toward = (Spot - ToWorld(Spell.x, Spell.y, Spell.z)).GetSafeNormal(UE_SMALL_NUMBER, Look.Toward);
		Stats.CastFrames += Look.bCasting ? 1 : 0;
		Stats.HighestPower = FMath::Max(Stats.HighestPower, Spell.power);
	}
	for (auto It = Hands.CreateIterator(); It; ++It)
	{
		FHandLook& Look = It.Value();
		const colony::Entity Caster = static_cast<colony::Entity>(It.Key());
		const colony::SpellCastView* Spell = SpellCastOf(Now, Caster);
		if (!Spell)
		{
			Look.SinceCast = Look.SinceCast > 50.0f ? 0.0f : Look.SinceCast + Delta;
		}
		MoveArm(Look, Caster, DeltaTime);
		if (Spell && Look.bCasting)
		{
			const bool bMe = Protagonist && Protagonist->GetControlled() == Caster;
			if (Look.Kind == static_cast<uint8>(colony::AbilityKind::Fireball))
			{
				DrawBall(It.Key(), Look.Palm, Look.BallCm, Look.Power, Look.HandSpeed, bMe, false, DeltaTime);
				if (Sounds)
				{
					Sounds->HoldLoop(TEXT("Spell_FireHold"), It.Key(), Look.Palm, 0.25f + 0.75f * Look.Power);
				}
				if (Blast && Random.FRand() < DeltaTime * (3.0f + 9.0f * Look.Power))
				{
					Blast->AddTrail(Look.Palm + Random.VRand() * Look.BallCm * 0.6, FVector::DownVector, TEXT("flame"), 0.04f);  // a spark that gets away
				}
			}
			else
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
		if (!Spell && Look.Arm <= 0.0f)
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
		DrawBall(Key, World, View.ball * 100.0f, View.power, Going, true, bGas, DeltaTime);
		++Stats.BallFrames;
		if (Blast)
		{
			Blast->AddTrail(World, -Going.GetSafeNormal(), TEXT("flame"), DeltaTime * (1.0f + 2.0f * View.power));
			if (View.power > 0.3f && !bGas)
			{
				Blast->AddTrail(World - Going.GetSafeNormal() * (View.ball * 120.0f), -Going.GetSafeNormal(), TEXT("puff"), DeltaTime);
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

void USpellSubsystem::MoveArm(FHandLook& Look, colony::Entity Caster, float DeltaTime)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Caster) : nullptr;
	USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
	if (!Anim || (FreeHand && FreeHand->IsOnFor(Actor)) || Mesh->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("lowerarm_r")) == INDEX_NONE)
	{
		Look.Arm = 0.0f;
		// No arm to hold it with (another kind of body): where the sim has the hand.
		if (const USimSubsystem* Source = Bridge.Get())
		{
			if (const colony::SpellCastView* Own = SpellCastOf(Source->GetCurrentSnapshot(), Caster))
			{
				Look.Palm = ToWorld(Own->x, Own->y, Own->z);
			}
		}
		return;
	}
	const bool bFire = Look.Kind == static_cast<uint8>(colony::AbilityKind::Fireball);
	const float Out = Look.bCasting || Look.SinceCast < SpellArmOutSeconds ? 1.0f : 0.0f;
	Look.Arm = FMath::FInterpConstantTo(Look.Arm, Out, DeltaTime, Out > 0.5f ? 5.0f : 2.8f);
	if (Look.Arm <= 0.0f)
	{
		if (Look.bArmOut)
		{
			Anim->SetFreeHandGoal(true, FMakeHumanHandGoal());
		}
		Look.bArmOut = false;
		return;
	}
	const FVector Shoulder = Mesh->GetSocketLocation(TEXT("upperarm_r"));
	const FVector Elbow = Mesh->GetSocketLocation(TEXT("lowerarm_r"));
	const FTransform HandNow = Mesh->GetSocketTransform(TEXT("hand_r"), RTS_World);
	const float Length = static_cast<float>(FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, HandNow.GetLocation()));
	const FVector Forward = Actor->GetActorForwardVector();
	const FVector Right = Actor->GetActorRightVector();
	const FVector Up = FVector::UpVector;
	const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
	// Where the hand wants to be, in arm's lengths from the shoulder, and which way the open palm looks.
	FVector Want;
	FVector Palm;
	double Rate = 14.0;
	const float Tremble = 0.012f * Look.Power;
	const FVector Shake = FVector(FMath::PerlinNoise1D(T * 9.0f), FMath::PerlinNoise1D(T * 8.3f + 31.0f), FMath::PerlinNoise1D(T * 10.1f + 67.0f)) * Tremble;
	if (bFire && Look.bCasting && Look.Phase == static_cast<uint8>(colony::SpellPhase::Throw))
	{
		// Back over the shoulder, then through.
		const double Swing = FMath::SmoothStep(0.25, 1.0, static_cast<double>(Look.PhaseT));
		Want = FMath::Lerp(Forward * 0.10 + Right * 0.34 + Up * 0.58, Forward * 0.72 + Right * 0.10 + Up * 0.46, Swing);
		Palm = FMath::Lerp(Up * 0.6 + Forward * 0.8, Forward, Swing);
		Rate = 34.0;
	}
	else if (bFire && Look.bCasting)
	{
		// Low before the body, the palm up under it; farther out and to the side the bigger it gets, so it never burns the arm or the face.
		const double Big = Look.BallCm / FMath::Max(Length, 20.0f);
		Want = Forward * (0.52 + 0.22 * Big) + Right * (0.18 + 0.50 * Big) - Up * (0.26 + 0.10 * Big) + Shake;
		Palm = Up;
	}
	else if (Look.bCasting)
	{
		// The arm goes up and calls it, reaching higher as it nears.
		Want = Up * (0.62 + 0.30 * Look.Power) + Forward * 0.22 + Right * 0.20 + Shake;
		Palm = Up * 0.75 + Forward * 0.65;
	}
	else if (bFire)
	{
		const bool bThrust = Look.SinceCast < SpellThrustSeconds;
		Want = (Look.Toward + Up * 0.12).GetSafeNormal() * (bThrust ? 0.97 : 0.70);
		Want += Forward * FMath::Max(0.0, 0.15 - FVector::DotProduct(Want, Forward));
		Palm = Look.Toward;
		Rate = 26.0;
	}
	else
	{
		// Brought down with it, open hand toward the place.
		const FVector Toward = (FVector(Look.Toward.X, Look.Toward.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, Forward) + Forward * 0.6).GetSafeNormal(UE_SMALL_NUMBER, Forward);
		Want = Toward * 0.88 - Up * 0.10;
		Want += Forward * FMath::Max(0.0, 0.15 - FVector::DotProduct(Want, Forward));
		Palm = Toward;
		Rate = 30.0;
	}
	Want *= Length;
	if (Look.Hand.IsNearlyZero())
	{
		Look.Hand = HandNow.GetLocation() - Shoulder;
	}
	const float Step = FMath::Min(DeltaTime, 0.05f);
	for (int32 I = 0; I < 3 && Step > 0.0f; ++I)
	{
		Look.HandSpeed += ((Want - Look.Hand) * (Rate * Rate) - Look.HandSpeed * (2.0 * 0.78 * Rate)) * (Step / 3.0);
		Look.Hand += Look.HandSpeed * (Step / 3.0);
	}
	Look.Hand = Look.Hand.GetClampedToMaxSize(Length * 0.985);
	Palm = Palm.GetSafeNormal(UE_SMALL_NUMBER, Forward);
	const FTransform C = Mesh->GetComponentTransform();
	const FVector HandAt = Shoulder + Look.Hand;
	FMakeHumanHandGoal Goal;
	Goal.Alpha = FMath::SmoothStep(0.0f, 1.0f, Look.Arm);
	Goal.Space = EMakeHumanGoalSpace::Component;
	Goal.Target = FTransform(C.InverseTransformPosition(HandAt));
	Goal.bElbowPoint = true;
	Goal.ElbowPoint = C.InverseTransformPosition(FMath::Lerp(Shoulder, HandAt, 0.5) - FVector(0.0, 0.0, 22.0) + Right * 14.0);
	if (Mesh->GetBoneIndex(TEXT("index_01_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("pinky_01_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("middle_01_r")) != INDEX_NONE)
	{
		const FVector Fingers = (Mesh->GetSocketLocation(TEXT("middle_01_r")) - HandNow.GetLocation()).GetSafeNormal();
		const FVector Knuckles = (Mesh->GetSocketLocation(TEXT("index_01_r")) - Mesh->GetSocketLocation(TEXT("pinky_01_r"))).GetSafeNormal();
		const FVector PalmHas = FVector::CrossProduct(Fingers, Knuckles);
		// The fingers point on along the arm where the palm lets them.
		const FVector Along = Look.Hand.GetSafeNormal(UE_SMALL_NUMBER, Forward) + (Palm.Z < 0.7 ? Up * 0.8 : Forward * 0.5);
		const FVector FingersWant = Along - Palm * FVector::DotProduct(Along, Palm);
		if (!PalmHas.IsNearlyZero() && !Fingers.IsNearlyZero() && FingersWant.SizeSquared() > 0.01)
		{
			const FMatrix Has = FRotationMatrix::MakeFromXZ(Fingers, PalmHas.GetSafeNormal());
			const FMatrix Wants = FRotationMatrix::MakeFromXZ(FingersWant.GetSafeNormal(), Palm);
			Goal.Target.SetRotation(C.InverseTransformRotation(Wants.ToQuat() * Has.ToQuat().Inverse() * HandNow.GetRotation()));
			Goal.bRotation = true;
		}
	}
	Anim->SetFreeHandGoal(true, Goal);
	Look.bArmOut = true;
	// The fire floats clear of the palm by its own size; what crackles does so round the fingers.
	const FVector Middle = HandNow.GetLocation() + Palm * 6.0 + (HandAt - HandNow.GetLocation()) * 0.5;
	Look.Palm = Middle + Palm * (bFire ? static_cast<double>(Look.BallCm) * 0.95 + 3.0 : 5.0);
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
	const bool bFire = Source->GetSim()->defs().get(Event.def).text("kind", "") == "Fireball";
	const FVector At = ToWorld(Event.x, Event.y, Event.z);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bMe = Protagonist && Protagonist->GetControlled() == Event.thing;
	const TCHAR* Cue = nullptr;
	if (What == TEXT("charge"))
	{
		Cue = bFire ? TEXT("Spell_FireCharge") : TEXT("Spell_BoltCall");
	}
	else if (What == TEXT("full"))
	{
		Cue = TEXT("Spell_FireFull");
		if (Blast)
		{
			Blast->AddHazeRing(At, 20.0f, 110.0f, 0.35f, 0.35f);
		}
	}
	else if (What == TEXT("away"))
	{
		Cue = TEXT("Spell_FireThrow");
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
