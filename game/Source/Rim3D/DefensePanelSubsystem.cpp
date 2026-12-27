#include "DefensePanelSubsystem.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"

#include <imgui.h>

#include "BuildIntoBar.h"
#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "HudIcons.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "ScreenNotices.h"
#include "SimSubsystem.h"

#include "ColonySim/Artillery.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	constexpr int32 DpNoticeKey = 0x44464e53;

	const FColor DpJade(94, 212, 168);
	const FColor DpSand(255, 214, 120);
	const FColor DpRed(235, 80, 70);

	struct FDpRole
	{
		const TCHAR* Label;
		const TCHAR* Tip;
	};
	// In colony::DefenseRole order.
	const FDpRole DpRoles[] = {
		{TEXT("Fight"), TEXT("Takes cover on the side the enemy comes from and shoots, or holds the post you gave them.")},
		{TEXT("Take shelter"), TEXT("Runs to the shelter room and stays there until it is over.")},
		{TEXT("Keep working"), TEXT("Works on as if nothing happened, and only defends themselves when an enemy comes close.")},
		{TEXT("Medic"), TEXT("Waits behind the line, then carries the wounded away and treats them.")},
		{TEXT("Firefighter"), TEXT("Waits behind the line and puts out fires once it is safe to go to them.")},
	};

	FString DpCapital(FString Text)
	{
		if (Text.Len() > 0)
		{
			Text[0] = FChar::ToUpper(Text[0]);
		}
		return Text;
	}

	/** The sim's reason as a sentence. */
	FString DpReason(const std::string& Problem)
	{
		return Problem.empty() ? FString() : DpCapital(UTF8_TO_TCHAR(Problem.c_str())) + TEXT(".");
	}

	void DpTileTip(const FString& Text)
	{
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.0f);
			ColonyHud::Text(Text);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	int32 DpShooting(const colony::Sim& Sim, colony::Entity Pawn)
	{
		if (const colony::Colonist* Colonist = Sim.colonistOf(Pawn))
		{
			for (const colony::SkillRecord& Skill : Colonist->skills)
			{
				if (Skill.def == "Shooting")
				{
					return Skill.level;
				}
			}
		}
		return 0;
	}

	bool DpOwnColonist(const colony::Sim& Sim, const colony::ThingView& View)
	{
		return View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && Sim.colonistOf(View.id) != nullptr;
	}
}

// ---- Setup -------------------------------------------------------------------------------------

bool UDefensePanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDefensePanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDefensePanelSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UDefensePanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

const colony::Sim* UDefensePanelSubsystem::GetSim() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Bridge ? Bridge->GetSim() : nullptr;
}

void UDefensePanelSubsystem::Submit(colony::Command Command)
{
	if (USimSubsystem* Bridge = GetBridge())
	{
		Bridge->Submit(std::move(Command));
		++Stats.CommandsSent;
	}
}

void UDefensePanelSubsystem::StepIfPaused()
{
	USimSubsystem* Bridge = GetBridge();
	if (Bridge && Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

void UDefensePanelSubsystem::Notice(const FString& Text, bool bGood) const
{
	ScreenNotices::Add(Text, bGood ? DpJade : FColor(255, 160, 100), 5.0f, DpNoticeKey);
}

FString UDefensePanelSubsystem::PersonName(colony::Entity Pawn) const
{
	const colony::Sim* Sim = GetSim();
	const colony::Colonist* Colonist = Sim ? Sim->colonistOf(Pawn) : nullptr;
	return Colonist ? FString(UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str())) : FString(TEXT("Someone"));
}

void UDefensePanelSubsystem::KeepGuns(const TArray<colony::Entity>& Things, TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const colony::Sim* Sim = GetSim();
	if (!Sim)
	{
		return;
	}
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = GetBridge()->GetCurrentSnapshot().find(Thing);
		if (View && View->category == colony::ThingCategory::Building && View->stage == colony::ConstructionStage::Built && View->faction <= 1 &&
			Sim->artillery().isArtillery(View->def))
		{
			Out.Add(Thing);
		}
	}
}

// ---- Picking on the map ------------------------------------------------------------------------

void UDefensePanelSubsystem::ArmTool(EDefensePick NewPick)
{
	if (UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr)
	{
		Orders->SetTool(EOrderTool::PanelPick);
		Pick = NewPick;
	}
}

void UDefensePanelSubsystem::BeginAim(const TArray<colony::Entity>& Guns)
{
	KeepGuns(Guns, PickGuns);
	if (!PickGuns.IsEmpty())
	{
		ArmTool(EDefensePick::Aim);
	}
}

void UDefensePanelSubsystem::BeginPost(colony::Entity Pawn)
{
	PickPawn = Pawn;
	ArmTool(EDefensePick::Post);
}

void UDefensePanelSubsystem::BeginShelter()
{
	ArmTool(EDefensePick::Shelter);
}

void UDefensePanelSubsystem::EndPick()
{
	if (Pick == EDefensePick::None)
	{
		return;
	}
	Pick = EDefensePick::None;
	PickEndFrame = GFrameCounter;
	UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr;
	if (Orders && Orders->GetTool() == EOrderTool::PanelPick)
	{
		Orders->SetTool(EOrderTool::None);
	}
}

void UDefensePanelSubsystem::HandlePick(const FSimPick& Thing, const FSimPick& Ground)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = GetSim();
	if (!Bridge || !Sim || Pick == EDefensePick::None)
	{
		EndPick();
		return;
	}
	const colony::ThingView* View = Thing.Kind == ESimPickKind::Thing ? Bridge->GetCurrentSnapshot().find(Thing.Thing) : nullptr;
	if (Pick == EDefensePick::Aim)
	{
		// Someone clicked on: the guns follow them. Anything else is the spot it stands on, or the ground.
		const bool bPawn = View && View->category == colony::ThingCategory::Pawn && !View->dead;
		if (bPawn && DpOwnColonist(*Sim, *View))
		{
			Notice(FString::Printf(TEXT("That is %s. Pick an enemy or a place on the ground."), *PersonName(View->id)), false);
			return;
		}
		if (!View && Ground.Kind != ESimPickKind::Cell)
		{
			Notice(TEXT("Click on the ground or on an enemy."), false);
			return;
		}
		const FVector2D Point = View ? FVector2D(View->x, View->y) : FVector2D(Ground.Cell.x + 0.5, Ground.Cell.y + 0.5);
		FString WhyNot;
		const int32 Aimed = AimAt(PickGuns, bPawn ? View->id : colony::kNoEntity, Point, WhyNot);
		if (Aimed == 0)
		{
			Notice(TEXT("Can't aim there. ") + WhyNot, false);
			return;  // still in hand: try another place
		}
		Notice(WhyNot.IsEmpty() ? FString(TEXT("Aimed.")) : FString::Printf(TEXT("%d of %d aimed. The rest can't: %s"), Aimed, PickGuns.Num(), *WhyNot), true);
		EndPick();
		return;
	}
	if (Ground.Kind != ESimPickKind::Cell)
	{
		Notice(TEXT("Click on the ground."), false);
		return;
	}
	std::string Error;
	if (Pick == EDefensePick::Post)
	{
		if (!Sim->raids().checkRole(PickPawn, colony::DefenseRole::Defender, true, Ground.Cell, Error))
		{
			Notice(DpReason(Error), false);
			return;
		}
		SetPost(PickPawn, Ground.Cell);
		Notice(FString::Printf(TEXT("%s will hold this spot."), *PersonName(PickPawn)), true);
	}
	else
	{
		if (!Sim->raids().checkShelter(Ground.Cell, Error))
		{
			Notice(DpReason(Error), false);
			return;
		}
		MarkShelter(Ground.Cell);
		Notice(TEXT("This room is the shelter now."), true);
	}
	EndPick();
}

// ---- Commands ----------------------------------------------------------------------------------

FString UDefensePanelSubsystem::WhyNotMan(colony::Entity Gun, colony::Entity Pawn) const
{
	const colony::Sim* Sim = GetSim();
	std::string Error;
	return !Sim || Sim->artillery().checkMan(Gun, Pawn, Error) ? FString() : DpReason(Error);
}

bool UDefensePanelSubsystem::Man(colony::Entity Gun, colony::Entity Pawn)
{
	if (!GetSim() || !WhyNotMan(Gun, Pawn).IsEmpty())
	{
		return false;
	}
	Submit(colony::ArtilleryCommand{"Man", Gun, Pawn, colony::kNoEntity, 0.0f, 0.0f});
	StepIfPaused();
	return true;
}

void UDefensePanelSubsystem::StopManning(const TArray<colony::Entity>& Guns)
{
	for (const colony::Entity Gun : Guns)
	{
		const colony::ThingView* View = GetBridge() ? GetBridge()->GetCurrentSnapshot().find(Gun) : nullptr;
		if (View && View->artilleryCrew != colony::kNoEntity)
		{
			Submit(colony::ArtilleryCommand{"StopManning", Gun, colony::kNoEntity, colony::kNoEntity, 0.0f, 0.0f});
		}
	}
	StepIfPaused();
}

int32 UDefensePanelSubsystem::AimAt(const TArray<colony::Entity>& Guns, colony::Entity Target, const FVector2D& Point, FString& OutWhyNot)
{
	const colony::Sim* Sim = GetSim();
	int32 Aimed = 0;
	for (const colony::Entity Gun : Guns)
	{
		std::string Error;
		if (!Sim || !Sim->artillery().checkAim(Gun, Target, static_cast<float>(Point.X), static_cast<float>(Point.Y), Error))
		{
			OutWhyNot = DpReason(Error);
			continue;
		}
		Submit(colony::ArtilleryCommand{"Aim", Gun, colony::kNoEntity, Target, static_cast<float>(Point.X), static_cast<float>(Point.Y)});
		++Aimed;
	}
	StepIfPaused();
	return Aimed;
}

void UDefensePanelSubsystem::ClearAim(const TArray<colony::Entity>& Guns)
{
	for (const colony::Entity Gun : Guns)
	{
		Submit(colony::ArtilleryCommand{"ClearAim", Gun, colony::kNoEntity, colony::kNoEntity, 0.0f, 0.0f});
	}
	StepIfPaused();
}

void UDefensePanelSubsystem::SetHoldFire(const TArray<colony::Entity>& Guns, bool bHold)
{
	for (const colony::Entity Gun : Guns)
	{
		Submit(colony::ArtilleryCommand{bHold ? "HoldFire" : "FireAtWill", Gun, colony::kNoEntity, colony::kNoEntity, 0.0f, 0.0f});
	}
	StepIfPaused();
}

FString UDefensePanelSubsystem::WhyNotRole(colony::Entity Pawn, uint8 Role) const
{
	const colony::Sim* Sim = GetSim();
	std::string Error;
	return !Sim || Sim->raids().checkRole(Pawn, static_cast<colony::DefenseRole>(Role), false, colony::CellPos{}, Error) ? FString() : DpReason(Error);
}

bool UDefensePanelSubsystem::SetRole(colony::Entity Pawn, uint8 Role)
{
	const colony::Sim* Sim = GetSim();
	if (!Sim || !WhyNotRole(Pawn, Role).IsEmpty())
	{
		return false;
	}
	const colony::DefensePlan* Plan = Sim->things().registry().try_get<colony::DefensePlan>(Pawn);
	if (!Plan || static_cast<uint8>(Plan->role) != Role)  // the same role again would take their post away
	{
		Submit(colony::SetDefenseRoleCommand{Pawn, Role, false, colony::CellPos{}});
		StepIfPaused();
	}
	return true;
}

bool UDefensePanelSubsystem::SetPost(colony::Entity Pawn, colony::CellPos Cell)
{
	const colony::Sim* Sim = GetSim();
	std::string Error;
	if (!Sim || !Sim->raids().checkRole(Pawn, colony::DefenseRole::Defender, true, Cell, Error))
	{
		return false;
	}
	Submit(colony::SetDefenseRoleCommand{Pawn, static_cast<uint8_t>(colony::DefenseRole::Defender), true, Cell});
	StepIfPaused();
	return true;
}

bool UDefensePanelSubsystem::ClearPost(colony::Entity Pawn)
{
	const colony::Sim* Sim = GetSim();
	std::string Error;
	if (!Sim || !Sim->raids().checkRole(Pawn, colony::DefenseRole::Defender, false, colony::CellPos{}, Error))
	{
		return false;
	}
	Submit(colony::SetDefenseRoleCommand{Pawn, static_cast<uint8_t>(colony::DefenseRole::Defender), false, colony::CellPos{}});
	StepIfPaused();
	return true;
}

bool UDefensePanelSubsystem::MarkShelter(colony::CellPos Cell)
{
	const colony::Sim* Sim = GetSim();
	std::string Error;
	if (!Sim || !Sim->raids().checkShelter(Cell, Error))
	{
		return false;
	}
	Submit(colony::MarkShelterCommand{Cell, false});
	StepIfPaused();
	return true;
}

bool UDefensePanelSubsystem::ClearShelter()
{
	const colony::Sim* Sim = GetSim();
	if (!Sim || !Sim->raids().state().hasShelter)
	{
		return false;
	}
	Submit(colony::MarkShelterCommand{colony::CellPos{}, true});
	StepIfPaused();
	return true;
}

// ---- The gun tiles -----------------------------------------------------------------------------

void UDefensePanelSubsystem::DrawGizmos(USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Size, float Scale, int32& Count)
{
	const colony::Sim* Sim = Bridge.GetSim();
	TArray<colony::Entity> Guns;
	KeepGuns(Selected, Guns);
	if (!Sim || Guns.IsEmpty())
	{
		return;
	}
	++Stats.GizmoFrames;
	ShownGuns = Guns;
	ShownGunsFrame = GFrameCounter;
	int32 Crewed = 0;
	int32 Held = 0;
	int32 Aims = 0;
	for (const colony::Entity Gun : Guns)
	{
		const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Gun);
		Crewed += View->artilleryCrew != colony::kNoEntity ? 1 : 0;
		Held += View->holdFire ? 1 : 0;
		Aims += View->artilleryAim ? 1 : 0;
	}

	BuildIntoBar::FGizmo Crew;
	Crew.Id = "gunman";
	Crew.Icon = HudIcons::Get(TEXT("pawn_draft"), Size);
	Crew.Label = Crewed > 0 ? TEXT("Change crew") : TEXT("Man it");
	Crew.bOn = Crewed == Guns.Num();
	Crew.bLocked = Guns.Num() != 1;
	if (BuildIntoBar::GizmoTile(Crew, Size, Scale, Count) && !Crew.bLocked)
	{
		ImGui::OpenPopup("##guncrew");
	}
	DpTileTip(Crew.bLocked ? TEXT("Select one gun at a time to pick who mans it.")
						   : TEXT("Pick a colonist to stand at it and fire it. Good shooters hit closer to the mark. They stay until you send them away or they need food or sleep."));
	if (ImGui::BeginPopup("##guncrew"))
	{
		DrawCrewList(*Sim, Guns[0], Scale);
		ImGui::EndPopup();
	}

	BuildIntoBar::FGizmo Aim;
	Aim.Id = "gunaim";
	Aim.Icon = HudIcons::Get(TEXT("order_hunt"), Size);
	Aim.Label = TEXT("Aim");
	Aim.bOn = Pick == EDefensePick::Aim || Aims > 0;
	if (BuildIntoBar::GizmoTile(Aim, Size, Scale, Count))
	{
		if (Pick == EDefensePick::Aim)
		{
			EndPick();
		}
		else
		{
			BeginAim(Guns);
		}
	}
	DpTileTip(TEXT("Then click an enemy, which the gun follows, or any place on the ground. Right click stops. The circles show how far it reaches, where it is too close to fire, and where the shell may land."));

	if (Aims > 0)
	{
		BuildIntoBar::FGizmo Clear;
		Clear.Id = "gunclear";
		Clear.Icon = HudIcons::Get(TEXT("order_cancel"), Size);
		Clear.Label = TEXT("Stop aiming");
		if (BuildIntoBar::GizmoTile(Clear, Size, Scale, Count))
		{
			ClearAim(Guns);
		}
		DpTileTip(TEXT("Forgets the place or enemy you picked. A mortar then picks the nearest enemy it can reach by itself."));
	}

	const bool bHeld = Held == Guns.Num();
	BuildIntoBar::FGizmo Hold;
	Hold.Id = "gunhold";
	Hold.Icon = HudIcons::Get(TEXT("order_forbid"), Size);
	Hold.Label = TEXT("Hold fire");
	Hold.bOn = bHeld;
	Hold.Badge = bHeld ? BuildIntoBar::EBadge::Tick : BuildIntoBar::EBadge::None;
	if (BuildIntoBar::GizmoTile(Hold, Size, Scale, Count))
	{
		SetHoldFire(Guns, !bHeld);
	}
	DpTileTip(bHeld ? TEXT("It doesn't fire, not even where you aimed it. Click to let it fire again.") : TEXT("Stops it firing. The crew stays at it, and it keeps its aim."));

	if (Crewed > 0)
	{
		BuildIntoBar::FGizmo Leave;
		Leave.Id = "gunleave";
		Leave.Icon = HudIcons::Get(TEXT("pawn_undraft"), Size);
		Leave.Label = TEXT("Stand down");
		if (BuildIntoBar::GizmoTile(Leave, Size, Scale, Count))
		{
			StopManning(Guns);
		}
		DpTileTip(TEXT("The crew leaves the gun and goes back to work."));
	}
	const ImVec2 Row = ImGui::GetWindowPos();
	DrawGunBox(*Sim, Guns, FVector2D(Row.x, Row.y - 6.0f * Scale), Scale);
}

void UDefensePanelSubsystem::DrawCrewList(const colony::Sim& Sim, colony::Entity Gun, float Scale)
{
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Who mans it?"));
	TArray<const colony::ThingView*> People;
	for (const colony::ThingView& View : GetBridge()->GetCurrentSnapshot().things)
	{
		if (DpOwnColonist(Sim, View))
		{
			People.Add(&View);
		}
	}
	// The best shot first.
	People.Sort([&Sim](const colony::ThingView& A, const colony::ThingView& B)
	{
		const int32 SkillA = DpShooting(Sim, A.id);
		const int32 SkillB = DpShooting(Sim, B.id);
		return SkillA != SkillB ? SkillA > SkillB : A.id < B.id;
	});
	const colony::ThingView* GunView = GetBridge()->GetCurrentSnapshot().find(Gun);
	colony::Entity Picked = colony::kNoEntity;
	for (const colony::ThingView* View : People)
	{
		const bool bCrew = GunView && GunView->artilleryCrew == View->id;
		const FString WhyNot = WhyNotMan(Gun, View->id);
		const FString Line = FString::Printf(TEXT("%s, Shooting %d, lands within %.0f m##crew%u"), *PersonName(View->id), DpShooting(Sim, View->id),
			Sim.artillery().missRadius(Gun, View->id), static_cast<uint32>(entt::to_integral(View->id)));
		ImGui::BeginDisabled(!WhyNot.IsEmpty());
		if (ImGui::Selectable(TCHAR_TO_UTF8(*Line), bCrew, ImGuiSelectableFlags_None, ImVec2(330.0f * Scale, 0.0f)))
		{
			Picked = View->id;
		}
		ImGui::EndDisabled();
		if (!WhyNot.IsEmpty())
		{
			ColonyHud::TextColored(ColonyHud::Warn(), TEXT("    ") + WhyNot);
		}
		else if (View->drafted || View->defending)
		{
			ColonyHud::Tip(TEXT("They leave the fight to man it."));
		}
	}
	if (People.IsEmpty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Nobody is here to man it."));
	}
	if (Picked != colony::kNoEntity)
	{
		Man(Gun, Picked);
	}
}

void UDefensePanelSubsystem::DrawGunBox(const colony::Sim& Sim, const TArray<colony::Entity>& Guns, const FVector2D& Above, float Scale)
{
	const colony::Snapshot& Snapshot = GetBridge()->GetCurrentSnapshot();
	ImGui::SetNextWindowPos(ImVec2(static_cast<float>(Above.X), static_cast<float>(Above.Y)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	if (ImGui::Begin("##DefenceGunBox", nullptr, ColonyHud::BoxFlags()))
	{
		if (Pick == EDefensePick::Aim)
		{
			ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Click an enemy or a place to fire at. Right click stops."));
		}
		if (Guns.Num() > 1)
		{
			int32 Ready = 0;
			for (const colony::Entity Gun : Guns)
			{
				Ready += Sim.artillery().whyQuiet(Gun).empty() ? 1 : 0;
			}
			ColonyHud::Text(FString::Printf(TEXT("%d guns, %d ready to fire."), Guns.Num(), Ready));
		}
		else if (const colony::ThingView* View = Snapshot.find(Guns[0]))
		{
			const colony::FuelSpec& Fuel = Sim.jobs().fuel().specOf(View->id);
			if (View->fuelCapacity > 0.0f && Fuel.item.valid())
			{
				ColonyHud::Text(FString::Printf(TEXT("Loaded: %d of %d %s"), FMath::FloorToInt32(View->fuel + 0.01f), FMath::RoundToInt32(View->fuelCapacity),
					UTF8_TO_TCHAR(Sim.defs().get(Fuel.item).label().c_str())));
				if (View->fuel < 1.0f)
				{
					ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Colonists who haul bring more by themselves when there is any."));
				}
			}
			ColonyHud::Text(FString::Printf(TEXT("Fires from %.0f to %.0f m"), Sim.artillery().minRange(View->id), Sim.artillery().range(View->id)));
			if (View->artilleryCrew != colony::kNoEntity)
			{
				ColonyHud::Text(FString::Printf(TEXT("Crew: %s. Shells land within %.0f m of the mark."), *PersonName(View->artilleryCrew),
					Sim.artillery().missRadius(View->id, View->artilleryCrew)));
			}
			if (View->artilleryAim)
			{
				const colony::ThingView* Target = View->artilleryAimPawn == colony::kNoEntity ? nullptr : Snapshot.find(View->artilleryAimPawn);
				const float X = Target ? Target->x : View->artilleryAimX;
				const float Y = Target ? Target->y : View->artilleryAimY;
				const float Away = FMath::Sqrt(FMath::Square(X - View->x) + FMath::Square(Y - View->y));
				ColonyHud::Text(FString::Printf(TEXT("Aimed at %s, %.0f m away"), Target ? TEXT("the one you picked") : TEXT("the place you picked"), Away));
			}
			const FString Quiet = DpReason(Sim.artillery().whyQuiet(View->id));
			if (!Quiet.IsEmpty())
			{
				ColonyHud::TextColored(ColonyHud::Warn(), TEXT("Not firing: ") + Quiet);
			}
			else
			{
				const colony::TurretPhase Phase = static_cast<colony::TurretPhase>(View->turretPhase);
				ColonyHud::TextColored(ColonyHud::Good(), Phase == colony::TurretPhase::Cooling ? TEXT("Reloading.")
						: Phase == colony::TurretPhase::Idle ? TEXT("Ready. It fires at enemies it can reach.")
																		   : TEXT("Taking aim."));
			}
		}
	}
	ImGui::End();
}

// ---- The Defence window ------------------------------------------------------------------------

bool UDefensePanelSubsystem::DrawWindow(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim)
	{
		return true;
	}
	++Stats.WindowFrames;
	WindowFrame = GFrameCounter;
	HoveredPawn = colony::kNoEntity;
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	if (Pick == EDefensePick::Post || Pick == EDefensePick::Shelter)
	{
		// Out of the way of the map while a place is picked on it.
		if (ImGui::Begin("##HudDefencePick", nullptr, ColonyHud::BoxFlags()))
		{
			ColonyHud::Text(Pick == EDefensePick::Shelter ? FString(TEXT("Click inside the room they should hide in."))
				: FString::Printf(TEXT("Click where %s should stand when the alarm sounds."), *PersonName(PickPawn)));
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Cancel")))
			{
				EndPick();
			}
		}
		ImGui::End();
		return true;
	}
	const float Width = FMath::Min(900.0f * Scale, Viewport->Size.x - 24.0f * Scale);
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.75f));
	ColonyHud::HoldWidth("##HudDefence", Scale);
	bool bStays = true;
	if (ImGui::Begin("##HudDefence", nullptr, ColonyHud::BoxFlags()))
	{
		ColonyHud::Title(TEXT("Defence"));
		ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 90.0f * Scale);
		const bool bEscape = ImGui::IsKeyPressed(ImGuiKey_Escape, false) && GFrameCounter > PickEndFrame + 2;
		bStays = !ColonyHud::Button(TEXT("Close##defence"), false, ImVec2(90.0f * Scale, 0.0f)) && !bEscape;
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("The alarm sounds by itself when someone spots an enemy, and everyone does what you set here. Colonists you draft, or set to Flee or Ignore, do that instead."));

		// The shelter.
		const colony::RaidState& Raids = Sim->raids().state();
		ColonyHud::Heading(TEXT("Shelter"));
		ColonyHud::Text(Raids.hasShelter ? TEXT("A room is marked.") : TEXT("No room is marked: they run to any room under a roof."));
		ImGui::SameLine();
		if (ColonyHud::Button(Raids.hasShelter ? TEXT("Change room") : TEXT("Pick a room")))
		{
			BeginShelter();
		}
		ColonyHud::Tip(TEXT("Then click inside a room with walls and a roof. Those set to Take shelter hide in it."));
		if (Raids.hasShelter)
		{
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Unmark")))
			{
				ClearShelter();
			}
			ColonyHud::Tip(TEXT("They pick a room by themselves again."));
		}

		// Everyone's part.
		ColonyHud::Heading(TEXT("When the alarm sounds"));
		int32 Listed = 0;
		if (ImGui::BeginTable("##HudDefenceTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
				ImVec2(0.0f, FMath::Min(Viewport->Size.y * 0.35f, ImGui::GetFrameHeightWithSpacing() * 8.0f))))
		{
			ImGui::TableSetupColumn("who", ImGuiTableColumnFlags_WidthFixed, 170.0f * Scale);
			ImGui::TableSetupColumn("does", ImGuiTableColumnFlags_WidthFixed, 225.0f * Scale);
			ImGui::TableSetupColumn("post", ImGuiTableColumnFlags_WidthFixed, 215.0f * Scale);
			ImGui::TableSetupColumn("now", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
			for (const TCHAR* Label : {TEXT("Colonist"), TEXT("Does"), TEXT("Post"), TEXT("Now")})
			{
				ImGui::TableNextColumn();
				ColonyHud::TextColored(ColonyHud::TextDim(), Label);
			}
			for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
			{
				if (!DpOwnColonist(*Sim, View))
				{
					continue;
				}
				++Listed;
				ImGui::PushID(static_cast<int32>(entt::to_integral(View.id)));
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				if (ImGui::Selectable(TCHAR_TO_UTF8(*PersonName(View.id)), false, ImGuiSelectableFlags_None, ImVec2(170.0f * Scale, 0.0f)))
				{
					if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
					{
						FSimPick Person;
						Person.Kind = ESimPickKind::Thing;
						Person.Thing = View.id;
						Overseer->Select(Person);
						Overseer->FocusOnSelection();
					}
				}
				ColonyHud::Tip(TEXT("Click to select them and go there"));
				if (ImGui::IsItemHovered())
				{
					HoveredPawn = View.id;
				}

				ImGui::TableNextColumn();
				const int32 Role = FMath::Clamp(static_cast<int32>(View.defenseRole), 0, static_cast<int32>(UE_ARRAY_COUNT(DpRoles)) - 1);
				ImGui::SetNextItemWidth(225.0f * Scale);
				const colony::DefensePlan* Plan = Sim->things().registry().try_get<colony::DefensePlan>(View.id);
				if (ImGui::BeginCombo("##role", TCHAR_TO_UTF8(Plan ? DpRoles[Role].Label : TEXT("Fight if armed"))))
				{
					for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(DpRoles)); ++Index)
					{
						const FString WhyNot = WhyNotRole(View.id, static_cast<uint8>(Index));
						ImGui::BeginDisabled(!WhyNot.IsEmpty());
						const bool bPicked = ImGui::Selectable(TCHAR_TO_UTF8(DpRoles[Index].Label), Plan && Index == Role);
						ImGui::EndDisabled();
						ColonyHud::Tip(WhyNot.IsEmpty() ? FString(DpRoles[Index].Tip) : WhyNot);
						if (bPicked)
						{
							SetRole(View.id, static_cast<uint8>(Index));
						}
					}
					ImGui::EndCombo();
				}
				ColonyHud::Tip(Plan ? DpRoles[Role].Tip : TEXT("Not told anything yet: fights with a weapon in hand, takes shelter without one. Pick what they should do."));

				ImGui::TableNextColumn();
				if (Role != static_cast<int32>(colony::DefenseRole::Defender))
				{
					ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Only fighters"));
				}
				else
				{
					const bool bPost = Plan && Plan->hasSpot;
					if (ColonyHud::Button(bPost ? TEXT("Move post") : TEXT("Give a post"), bPost))
					{
						BeginPost(View.id);
					}
					ColonyHud::Tip(TEXT("Then click where they should stand and fight. Without one they pick cover facing the enemy."));
					if (ImGui::IsItemHovered())
					{
						HoveredPawn = View.id;
					}
					if (bPost)
					{
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("Clear")))
						{
							ClearPost(View.id);
						}
						ColonyHud::Tip(TEXT("They pick their own cover again."));
					}
				}

				ImGui::TableNextColumn();
				ColonyHud::TextColored(ColonyHud::TextDim(), View.downed ? TEXT("Down")
						: View.drafted	  ? TEXT("Drafted by you")
						: View.sheltering ? TEXT("Taking shelter")
						: View.defending  ? TEXT("At their post")
										  : TEXT("Not called up"));
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (Listed == 0)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("None of your people are on this map."));
		}

		// The big guns, so they are found from here.
		ColonyHud::Heading(TEXT("Mortars and rocket launchers"));
		int32 GunCount = 0;
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			if (View.category != colony::ThingCategory::Building || View.stage != colony::ConstructionStage::Built || View.faction > 1 ||
				!Sim->artillery().isArtillery(View.def))
			{
				continue;
			}
			++GunCount;
			ImGui::PushID(static_cast<int32>(entt::to_integral(View.id)));
			if (ColonyHud::Button(TEXT("Show")))
			{
				if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
				{
					FSimPick GunPick;
					GunPick.Kind = ESimPickKind::Thing;
					GunPick.Thing = View.id;
					Overseer->Select(GunPick);
					Overseer->FocusOnSelection();
					bStays = false;
				}
			}
			ColonyHud::Tip(TEXT("Selects it, with its buttons to man and aim it, and goes there."));
			ImGui::SameLine();
			const FString Quiet = DpReason(Sim->artillery().whyQuiet(View.id));
			ColonyHud::Text(DpCapital(UTF8_TO_TCHAR(Sim->defs().get(View.def).label().c_str())) + TEXT(": ") + (Quiet.IsEmpty() ? FString(TEXT("Ready.")) : Quiet));
			ImGui::PopID();
		}
		if (GunCount == 0)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("None yet. Research mortars, then build one from the Security part of the build menu."));
		}
	}
	ImGui::End();
	return bStays;
}

// ---- In the world ------------------------------------------------------------------------------

void UDefensePanelSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("defense panel");
	Super::Tick(DeltaTime);
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = GetSim();
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (Pick != EDefensePick::None && (!Orders || Orders->GetTool() != EOrderTool::PanelPick))
	{
		Pick = EDefensePick::None;  // Esc, a right click or another tool
		PickEndFrame = GFrameCounter;
	}
	if (!Bridge || !Sim || !Overseer || !Overseer->IsOverseerActive())
	{
		return;
	}
	if (Pick == EDefensePick::Aim)
	{
		for (const colony::Entity Gun : PickGuns)
		{
			DrawGunCircles(*Bridge, *Sim, Gun, true);
		}
	}
	else if (GFrameCounter <= ShownGunsFrame + 1)
	{
		for (const colony::Entity Gun : ShownGuns)
		{
			DrawGunCircles(*Bridge, *Sim, Gun, false);
		}
	}
	if (GFrameCounter <= WindowFrame + 1 || Pick == EDefensePick::Post || Pick == EDefensePick::Shelter)
	{
		DrawPosts(*Bridge, *Sim);
	}
}

void UDefensePanelSubsystem::DrawRing(const USimSubsystem& Bridge, const colony::Sim& Sim, float X, float Y, int32 Level, float Radius, const FColor& Color, float Thickness)
{
	const int32 Pieces = FMath::Clamp(FMath::CeilToInt32(Radius * 2.0f), 32, 160);
	const auto At = [&](int32 Index, FVector& Out)
	{
		const float Angle = 2.0f * UE_PI * static_cast<float>(Index) / static_cast<float>(Pieces);
		const float PX = X + FMath::Cos(Angle) * Radius;
		const float PY = Y + FMath::Sin(Angle) * Radius;
		Out = Bridge.SimToWorld(PX, PY, Level) + FVector(0.0, 0.0, 15.0);
		return Sim.map().inBounds(colony::CellPos{FMath::FloorToInt32(PX), FMath::FloorToInt32(PY), Level});
	};
	FVector From;
	bool bFrom = At(0, From);
	for (int32 Index = 1; Index <= Pieces; ++Index)
	{
		FVector To;
		const bool bTo = At(Index, To);
		if (bFrom && bTo)
		{
			DrawDebugLine(GetWorld(), From, To, Color, false, -1.0f, SDPG_Foreground, Thickness);
		}
		From = To;
		bFrom = bTo;
	}
}

void UDefensePanelSubsystem::DrawGunCircles(const USimSubsystem& Bridge, const colony::Sim& Sim, colony::Entity Gun, bool bAiming)
{
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Gun);
	if (!View)
	{
		return;
	}
	++Stats.CircleFrames;
	DrawRing(Bridge, Sim, View->x, View->y, View->level, Sim.artillery().range(Gun), DpJade, 6.0f);
	if (Sim.artillery().minRange(Gun) > 0.0f)
	{
		DrawRing(Bridge, Sim, View->x, View->y, View->level, Sim.artillery().minRange(Gun), DpRed, 6.0f);
	}
	const float Miss = Sim.artillery().missRadius(Gun, View->artilleryCrew);
	if (View->artilleryAim)
	{
		const colony::ThingView* Target = View->artilleryAimPawn == colony::kNoEntity ? nullptr : Bridge.GetCurrentSnapshot().find(View->artilleryAimPawn);
		DrawRing(Bridge, Sim, Target ? Target->x : View->artilleryAimX, Target ? Target->y : View->artilleryAimY, View->level, Miss, DpSand, 8.0f);
	}
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	if (bAiming && Orders && Orders->HasHoverCell())
	{
		const colony::CellPos Cell = Orders->GetHoverCell();
		std::string Error;
		const float X = static_cast<float>(Cell.x) + 0.5f;
		const float Y = static_cast<float>(Cell.y) + 0.5f;
		const bool bCan = Sim.artillery().checkAim(Gun, colony::kNoEntity, X, Y, Error);
		DrawRing(Bridge, Sim, X, Y, View->level, FMath::Max(Miss, 1.0f), bCan ? DpSand : DpRed, 8.0f);
		DrawRing(Bridge, Sim, X, Y, View->level, 0.5f, bCan ? DpSand : DpRed, 8.0f);
	}
}

void UDefensePanelSubsystem::DrawPosts(const USimSubsystem& Bridge, const colony::Sim& Sim)
{
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		const colony::DefensePlan* Plan = DpOwnColonist(Sim, View) ? Sim.things().registry().try_get<colony::DefensePlan>(View.id) : nullptr;
		if (Plan && Plan->hasSpot)
		{
			const float X = static_cast<float>(Plan->spot.x) + 0.5f;
			const float Y = static_cast<float>(Plan->spot.y) + 0.5f;
			const bool bLit = HoveredPawn == View.id;
			DrawRing(Bridge, Sim, X, Y, Plan->spot.level, 0.5f, bLit ? DpSand : DpJade, bLit ? 6.0f : 3.0f);
			if (bLit)
			{
				// Whose post it is: a line from them to it.
				DrawDebugLine(GetWorld(), Bridge.SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 20.0),
					Bridge.SimToWorld(X, Y, Plan->spot.level) + FVector(0.0, 0.0, 20.0), DpSand, false, -1.0f, SDPG_Foreground, 3.0f);
			}
		}
	}
	const colony::RaidState& Raids = Sim.raids().state();
	if (Raids.hasShelter)
	{
		DrawRing(Bridge, Sim, static_cast<float>(Raids.shelter.x) + 0.5f, static_cast<float>(Raids.shelter.y) + 0.5f, Raids.shelter.level, 1.2f, FColor(150, 205, 255), 5.0f);
	}
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	if ((Pick == EDefensePick::Post || Pick == EDefensePick::Shelter) && Orders && Orders->HasHoverCell())
	{
		const colony::CellPos Cell = Orders->GetHoverCell();
		std::string Error;
		const bool bCan = Pick == EDefensePick::Post ? Sim.raids().checkRole(PickPawn, colony::DefenseRole::Defender, true, Cell, Error) : Sim.raids().checkShelter(Cell, Error);
		DrawRing(Bridge, Sim, static_cast<float>(Cell.x) + 0.5f, static_cast<float>(Cell.y) + 0.5f, Cell.level, Pick == EDefensePick::Post ? 0.5f : 1.2f, bCan ? DpSand : DpRed, 6.0f);
	}
}
