#include "AnimalGizmos.h"

#include "BuildIntoBar.h"
#include "ColonyHudStyle.h"
#include "HudIcons.h"
#include "OrdersSubsystem.h"
#include "SimSubsystem.h"
#include "Engine/World.h"
#include <imgui.h>
#include "ColonySim/Husbandry.h"
#include "ColonySim/Sim.h"

namespace
{
	int64 GAnimalGizmoFrames = 0;

	void AnimalGizmoTip(const TCHAR* Text)
	{
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.0f);
			ImGui::TextColored(ColonyHud::TextMain(), "%s", TCHAR_TO_UTF8(Text));
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	/** One mark tile for `Animals`: lit when all of them carry the mark; a click puts it on all, or takes it off all. */
	void AnimalGizmoMark(UOrdersSubsystem& Orders, const TArray<colony::Entity>& Animals, int32 MarkedCount, const char* Id, const TCHAR* Icon,
		const TCHAR* Label, const char* Mark, const TCHAR* TipOff, const TCHAR* TipOn, float Size, float Scale, int32& Count)
	{
		if (Animals.IsEmpty())
		{
			return;
		}
		const bool bAll = MarkedCount == Animals.Num();
		BuildIntoBar::FGizmo Gizmo;
		Gizmo.Id = Id;
		Gizmo.Icon = HudIcons::Get(Icon, Size);
		Gizmo.Label = Label;
		Gizmo.bOn = bAll;
		Gizmo.Badge = bAll ? BuildIntoBar::EBadge::Tick : BuildIntoBar::EBadge::None;
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		AnimalGizmoTip(bAll ? TipOn : TipOff);
		if (bClicked)
		{
			for (const colony::Entity Animal : Animals)
			{
				Orders.SubmitCommand(colony::MarkAnimalCommand{Animal, Mark, !bAll});
			}
		}
	}
}

namespace AnimalGizmos
{
	void Draw(UWorld* World, USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Size, float Scale, int32& Count)
	{
		const colony::Sim* Sim = Bridge.GetSim();
		UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
		if (!Sim || !Orders || Selected.IsEmpty())
		{
			return;
		}
		TArray<colony::Entity> Wild;
		TArray<colony::Entity> Tame;
		TArray<colony::Entity> Dead;
		int32 TameMarks = 0;
		int32 HuntMarks = 0;
		int32 SlaughterMarks = 0;
		int32 ButcherMarks = 0;
		for (const colony::Entity Thing : Selected)
		{
			const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Thing);
			if (!View || View->category != colony::ThingCategory::Pawn || View->lifeStage < 0)
			{
				continue;
			}
			if (View->dead)
			{
				Dead.Add(Thing);
				ButcherMarks += Sim->husbandry().butcherMarked(Thing) ? 1 : 0;
			}
			else if (View->faction == 100)
			{
				Wild.Add(Thing);
				TameMarks += View->markTame ? 1 : 0;
				HuntMarks += View->markHunt ? 1 : 0;
			}
			else if (View->faction == 1)
			{
				Tame.Add(Thing);
				SlaughterMarks += View->markSlaughter ? 1 : 0;
			}
		}
		if (Wild.IsEmpty() && Tame.IsEmpty() && Dead.IsEmpty())
		{
			return;
		}
		++GAnimalGizmoFrames;
		AnimalGizmoMark(*Orders, Wild, TameMarks, "tame", TEXT("order_tame"), TEXT("Tame"), "Tame",
			TEXT("A handler with animals skill goes out to tame it, with food in hand. Click to mark it."),
			TEXT("Marked to be tamed. Click to take the mark off."), Size, Scale, Count);
		AnimalGizmoMark(*Orders, Wild, HuntMarks, "hunt", TEXT("order_hunt"), TEXT("Hunt"), "Hunt",
			TEXT("A hunter with a ranged weapon shoots it, then cuts it up on the spot for meat and leather. Click to mark it."),
			TEXT("Marked to be hunted. Click to take the mark off."), Size, Scale, Count);
		AnimalGizmoMark(*Orders, Tame, SlaughterMarks, "slaughter", TEXT("order_slaughter"), TEXT("Slaughter"), "Slaughter",
			TEXT("A handler kills it for its meat and leather. Click to mark it."),
			TEXT("Marked to be slaughtered. Click to take the mark off."), Size, Scale, Count);
		AnimalGizmoMark(*Orders, Dead, ButcherMarks, "butcher", TEXT("build_butchertable"), TEXT("Butcher"), "Butcher",
			TEXT("A colonist cuts it up here in 3 seconds: its meat and leather go in their bag, then to a stockpile. "
				 "In control of a colonist, walk up and press F."),
			TEXT("Marked to be butchered. Click to take the mark off."), Size, Scale, Count);
	}

	int64 FramesDrawn()
	{
		return GAnimalGizmoFrames;
	}
}
