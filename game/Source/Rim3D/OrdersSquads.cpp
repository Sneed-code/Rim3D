// The RTS squad command layer on the Unreal side (sneed 2026-12-21, docs/design/squads.md): an on / off button beside the
// Draft button; with it on, a squad panel for the selected colonists (move, attack-move, hold an area, guard, fall back,
// disband, formation), control groups on the number keys and a formation move on a right click. The sim decides everything
// (Squads.h); this only sends SquadCommand.
#include "OrdersSubsystem.h"

#include "Engine/World.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Squads.h"

#include <algorithm>
#include <vector>

namespace
{
	const TCHAR* const SqGoalNames[] = {TEXT("Together"), TEXT("Moving"), TEXT("Attack-moving"), TEXT("Holding"), TEXT("Guarding"), TEXT("Falling back")};
	const TCHAR* const SqMoodNames[] = {TEXT("steady"), TEXT("pinned down"), TEXT("falling back")};
	const TCHAR* const SqFormationNames[] = {TEXT("Loose"), TEXT("Line"), TEXT("Column"), TEXT("Wedge"), TEXT("Box")};

	/** The top-row number key's group (1 to 9), 0 for any other key. */
	int32 SqGroupOfKey(const FKey& Key)
	{
		static const FKey SqDigits[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(SqDigits)); ++Index)
		{
			if (Key == SqDigits[Index])
			{
				return Index + 1;
			}
		}
		return 0;
	}

	void SqText(const FString& Text)
	{
		ImGui::TextUnformatted(TCHAR_TO_UTF8(*Text));
	}
}

bool UOrdersSubsystem::IsSquadCommandOn(const USimSubsystem& Bridge) const
{
	return Bridge.GetSim() && Bridge.GetCurrentSnapshot().rtsOn;
}

void UOrdersSubsystem::SelectedSquadPawns(const USimSubsystem& Bridge, std::vector<colony::Entity>& Out) const
{
	Out.clear();
	TArray<const colony::ThingView*> Pawns;
	SelectedColonists(Bridge, Pawns);
	for (const colony::ThingView* View : Pawns)
	{
		if (!View->downed)
		{
			Out.push_back(View->id);
		}
	}
}

void UOrdersSubsystem::DrawSquadToggle(USimSubsystem& Bridge)
{
	if (!Bridge.GetSim())
	{
		return;
	}
	const bool bOn = IsSquadCommandOn(Bridge);
	ImGui::SameLine();
	if (ColonyHud::Button(bOn ? TEXT("Squads on##squads") : TEXT("Squads off##squads"), bOn))
	{
		colony::SquadCommand Command;
		Command.action = bOn ? colony::SquadAction::Disable : colony::SquadAction::Enable;
		Submit(Command);
		SquadPick = EOrdersSquadPick::None;
		Say(bOn ? TEXT("Squad command off: every squad is let go") : TEXT("Squad command on: select colonists, then pick a goal"));
		FlushIfPaused();
	}
	ColonyHud::Tip(TEXT("RTS squad command: give large groups general goals (attack-move, hold, guard) in formation. Ctrl+1..9 makes a control group, 1..9 selects it."));
}

bool UOrdersSubsystem::OrderSquadSelected(colony::SquadGoal Goal, colony::CellPos Cell, colony::Entity Guard)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !IsSquadCommandOn(*Bridge))
	{
		return false;
	}
	colony::SquadCommand Command;
	Command.action = colony::SquadAction::Order;
	SelectedSquadPawns(*Bridge, Command.pawns);
	if (Command.pawns.empty())
	{
		Say(TEXT("Select the colonists first"));
		return false;
	}
	const int32 Count = static_cast<int32>(Command.pawns.size());
	Command.goal = static_cast<uint8_t>(Goal);
	Command.cell = Cell;
	Command.guard = Guard;
	Command.formation = static_cast<uint8_t>(SquadFormation);
	Submit(Command);
	Say(FString::Printf(TEXT("%s: %d in the squad"), SqGoalNames[static_cast<int32>(Goal)], Count));
	FlushIfPaused();
	return true;
}

bool UOrdersSubsystem::OrderArmySelected(colony::CommanderAction Action, colony::CellPos Cell)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !IsSquadCommandOn(*Bridge))
	{
		return false;
	}
	colony::CommanderCommand Command;
	Command.action = Action;
	Command.cell = Cell;
	SelectedSquadPawns(*Bridge, Command.pawns);
	if (Command.pawns.empty())
	{
		Say(TEXT("Select the colonists first"));
		return false;
	}
	const int32 Count = static_cast<int32>(Command.pawns.size());
	Submit(Command);
	Say(Action == colony::CommanderAction::Stop	  ? FString(TEXT("The commander stands down"))
		: Action == colony::CommanderAction::Defend ? FString::Printf(TEXT("A commander defends there with %d"), Count)
												  : FString::Printf(TEXT("A commander leads %d in the attack"), Count));
	FlushIfPaused();
	return true;
}

bool UOrdersSubsystem::HandleSquadKey(const FKey& Key, bool bCtrl)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !IsSquadCommandOn(*Bridge))
	{
		return false;
	}
	if (Key == EKeys::Escape && SquadPick != EOrdersSquadPick::None)
	{
		SquadPick = EOrdersSquadPick::None;
		Say(TEXT("Squad order dropped"));
		return true;
	}
	const int32 Group = SqGroupOfKey(Key);
	if (Group == 0)
	{
		return false;
	}
	UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (bCtrl)
	{
		colony::SquadCommand Command;
		Command.action = colony::SquadAction::SetGroup;
		Command.group = Group;
		SelectedSquadPawns(*Bridge, Command.pawns);
		const int32 Count = static_cast<int32>(Command.pawns.size());
		Submit(Command);
		Say(Count > 0 ? FString::Printf(TEXT("Group %d: %d"), Group, Count) : FString::Printf(TEXT("Group %d cleared"), Group));
		FlushIfPaused();
		return true;
	}
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	if (!Overseer || Group >= static_cast<int32>(Snap.controlGroups.size()))
	{
		return true;
	}
	TArray<colony::Entity> Things;
	for (const colony::Entity Pawn : Snap.controlGroups[static_cast<size_t>(Group)])
	{
		const colony::ThingView* View = Snap.find(Pawn);
		if (View && !View->dead)
		{
			Things.Add(Pawn);
		}
	}
	if (Things.IsEmpty())
	{
		Say(FString::Printf(TEXT("Group %d is empty (Ctrl+%d makes it)"), Group, Group));
		return true;
	}
	Overseer->SelectThings(Things);
	Say(FString::Printf(TEXT("Group %d: %d"), Group, Things.Num()));
	return true;
}

bool UOrdersSubsystem::HandleSquadPick(const FVector2D& Screen)
{
	if (SquadPick == EOrdersSquadPick::None)
	{
		return false;
	}
	USimSubsystem* Bridge = GetBridge();
	UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	AOverseerPawn* Camera = Overseer ? Overseer->GetOverseerPawn() : nullptr;
	if (!Bridge || !Camera)
	{
		SquadPick = EOrdersSquadPick::None;
		return false;
	}
	const EOrdersSquadPick Armed = SquadPick;
	if (Armed == EOrdersSquadPick::Guard)
	{
		const FSimPick Pick = Camera->PickAtScreenPosition(Screen);
		if (Pick.Kind != ESimPickKind::Thing)
		{
			Say(TEXT("Click a person or a building to guard"));
			return true;
		}
		SquadPick = EOrdersSquadPick::None;
		OrderSquadSelected(colony::SquadGoal::Guard, colony::CellPos{}, Pick.Thing);
		return true;
	}
	const FSimPick Pick = PickGroundAt(Screen);
	if (Pick.Kind != ESimPickKind::Cell)
	{
		Say(TEXT("Click on the ground"));
		return true;
	}
	SquadPick = EOrdersSquadPick::None;
	if (Armed == EOrdersSquadPick::ArmyAttack || Armed == EOrdersSquadPick::ArmyDefend)
	{
		OrderArmySelected(Armed == EOrdersSquadPick::ArmyAttack ? colony::CommanderAction::Attack : colony::CommanderAction::Defend, Pick.Cell);
		return true;
	}
	const colony::SquadGoal Goal = Armed == EOrdersSquadPick::Move ? colony::SquadGoal::Move
		: Armed == EOrdersSquadPick::Hold						   ? colony::SquadGoal::Hold
																   : colony::SquadGoal::AttackMove;
	OrderSquadSelected(Goal, Pick.Cell, colony::kNoEntity);
	return true;
}

void UOrdersSubsystem::DrawSquadPanel(USimSubsystem& Bridge, float Scale)
{
	if (!IsSquadCommandOn(Bridge) || !IsOverseerActive())
	{
		SquadPick = EOrdersSquadPick::None;
		return;
	}
	std::vector<colony::Entity> Pawns;
	SelectedSquadPawns(Bridge, Pawns);
	if (Pawns.empty())
	{
		SquadPick = EOrdersSquadPick::None;
		return;
	}
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	// The squad they are all in, if one.
	uint32 Shared = 0;
	bool bOneSquad = true;
	for (const colony::Entity Pawn : Pawns)
	{
		const colony::ThingView* View = Snap.find(Pawn);
		const uint32 Id = View ? View->commandSquad : 0;
		if (Id == 0 || (Shared != 0 && Id != Shared))
		{
			bOneSquad = false;
		}
		Shared = Id;
	}
	const colony::CommandSquadView* Squad = nullptr;
	if (bOneSquad)
	{
		for (const colony::CommandSquadView& View : Snap.commandSquads)
		{
			if (View.id == Shared)
			{
				Squad = &View;
			}
		}
	}

	// The army one of them is in, if any.
	const colony::ArmyView* Army = nullptr;
	for (const colony::Entity Pawn : Pawns)
	{
		const colony::ThingView* View = Snap.find(Pawn);
		for (const colony::ArmyView& Led : Snap.armies)
		{
			if (!Army && View && View->commandSquad != 0 && std::find(Led.squads.begin(), Led.squads.end(), View->commandSquad) != Led.squads.end())
			{
				Army = &Led;
			}
		}
	}

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - 12.0f * Scale, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
	if (ImGui::Begin("##SquadPanel", nullptr, ColonyHud::BoxFlags()))
	{
		if (Squad)
		{
			SqText(FString::Printf(TEXT("Squad %u: %s, %s"), Squad->id, SqGoalNames[FMath::Clamp<int32>(Squad->goal, 0, 5)], SqMoodNames[FMath::Clamp<int32>(Squad->mood, 0, 2)]));
			SqText(FString::Printf(TEXT("%d of %d on their feet, %d enemies seen"), Squad->able, Squad->members, Squad->enemies));
		}
		else
		{
			SqText(FString::Printf(TEXT("%d selected: pick a goal"), static_cast<int32>(Pawns.size())));
		}
		const auto Arm = [this](EOrdersSquadPick Pick, const TCHAR* Hint)
		{
			SquadPick = SquadPick == Pick ? EOrdersSquadPick::None : Pick;
			if (SquadPick != EOrdersSquadPick::None)
			{
				Say(Hint);
			}
		};
		if (ColonyHud::Button(TEXT("Attack-move##sq"), SquadPick == EOrdersSquadPick::AttackMove))
		{
			Arm(EOrdersSquadPick::AttackMove, TEXT("Click where to attack-move to (Esc drops it)"));
		}
		ColonyHud::Tip(TEXT("March there in formation; stop and fight whatever they meet, then go on"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Move##sq"), SquadPick == EOrdersSquadPick::Move))
		{
			Arm(EOrdersSquadPick::Move, TEXT("Click where to march to (Esc drops it)"));
		}
		ColonyHud::Tip(TEXT("March there in formation, shooting back on the way (a right click on the ground does this too)"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Hold area##sq"), SquadPick == EOrdersSquadPick::Hold))
		{
			Arm(EOrdersSquadPick::Hold, TEXT("Click the middle of the area to hold (Esc drops it)"));
		}
		ColonyHud::Tip(TEXT("Spread over the area facing the way they came, and fight from inside it"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Guard##sq"), SquadPick == EOrdersSquadPick::Guard))
		{
			Arm(EOrdersSquadPick::Guard, TEXT("Click the person or building to guard (Esc drops it)"));
		}
		ColonyHud::Tip(TEXT("Stand round a person or building (and follow a person) and fight off whoever comes at it"));
		if (ColonyHud::Button(TEXT("Fall back##sq")))
		{
			OrderSquadSelected(colony::SquadGoal::FallBack, colony::CellPos{}, colony::kNoEntity);
		}
		ColonyHud::Tip(TEXT("Back to where the last order was given, and hold there"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Disband##sq")))
		{
			colony::SquadCommand Command;
			Command.action = colony::SquadAction::Disband;
			Command.pawns = Pawns;
			Submit(Command);
			FlushIfPaused();
		}
		ColonyHud::Tip(TEXT("They leave the squad and stay drafted where they are"));
		if (Army)
		{
			const TCHAR* const Doing = Army->phase == 0 ? TEXT("getting into place") : Army->phase == 2 ? TEXT("pulling out") : Army->stance == 1 ? TEXT("defending") : TEXT("attacking");
			SqText(FString::Printf(TEXT("Commander: %s, %d of %d on their feet, %d groups (%d held back)"), Doing, Army->able, Army->started, Army->groups, Army->reserves));
		}
		if (ColonyHud::Button(TEXT("Commander: attack##sq"), SquadPick == EOrdersSquadPick::ArmyAttack))
		{
			Arm(EOrdersSquadPick::ArmyAttack, TEXT("Click what the commander should take (Esc drops it)"));
		}
		ColonyHud::Tip(TEXT("A commander leads them: it splits them into groups, picks the way in, keeps some back, sends help where it goes badly and pulls out if they are beaten"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Commander: defend##sq"), SquadPick == EOrdersSquadPick::ArmyDefend))
		{
			Arm(EOrdersSquadPick::ArmyDefend, TEXT("Click what the commander should defend (Esc drops it)"));
		}
		ColonyHud::Tip(TEXT("A commander holds a line round that place with a reserve behind it, and sends the reserve where it is needed"));
		if (Army)
		{
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("No commander##sq")))
			{
				OrderArmySelected(colony::CommanderAction::Stop, colony::CellPos{});
			}
			ColonyHud::Tip(TEXT("The commander stands down; everyone stays drafted where they are"));
		}
		SqText(TEXT("Formation:"));
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(SqFormationNames)); ++Index)
		{
			ImGui::SameLine();
			const colony::Formation Shape = static_cast<colony::Formation>(Index);
			const bool bCurrent = Squad ? Squad->formation == Index : SquadFormation == Shape;
			if (ColonyHud::Button(FString::Printf(TEXT("%s##sqf%d"), SqFormationNames[Index], Index), bCurrent))
			{
				SquadFormation = Shape;
				if (Squad)
				{
					colony::SquadCommand Command;
					Command.action = colony::SquadAction::Formation;
					Command.pawns = Pawns;
					Command.formation = static_cast<uint8_t>(Shape);
					Submit(Command);
					FlushIfPaused();
				}
			}
		}
	}
	ImGui::End();
}
