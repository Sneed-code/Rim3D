// The Mounts tab (sneed 2026-12-27, docs/design/mount-calls.md): the player's own mounts, and every other tame animal that can be
// ridden and motorcycle of the colony's, to take as one. The sim says how each is (Sim::mountCalls) and does what is asked.

#include "ColonyHudSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "AnimalIconSubsystem.h"
#include "ColonyHudStyle.h"
#include "KeyBindings.h"
#include "MountCallSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Sim.h"

#include <algorithm>
#include <vector>

namespace
{
	FString HudMountCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	ImVec4 HudMountColor(colony::CallState State)
	{
		switch (State)
		{
		case colony::CallState::Here:
		case colony::CallState::Coming:
		case colony::CallState::Ridden: return ColonyHud::Good();
		case colony::CallState::Hurt:
		case colony::CallState::Dead: return ColonyHud::Bad();
		default: return ColonyHud::TextDim();
		}
	}
}

void UColonyHudSubsystem::DrawMountsTab(USimSubsystem& Bridge, float Scale)
{
	PlaceTabWindow(Scale, 980.0f * Scale);
	ColonyHud::HoldWidth("##HudMounts", Scale);
	if (ImGui::Begin("##HudMounts", nullptr, ColonyHud::BoxFlags()))
	{
		++Stats.TabWindowFrames;
		ColonyHud::Title(TEXT("Mounts"));
		const colony::Sim* const Sim = Bridge.GetColonySim();  // it keeps them, whichever map is viewed
		UMountCallSubsystem* const Calls = GetWorld() ? GetWorld()->GetSubsystem<UMountCallSubsystem>() : nullptr;
		if (Sim && Calls)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Call one and it comes to the colonist you control. %s calls the one marked Key, or sends it away when it stands beside you. ")
				TEXT("If one dies you can't call any for %d minutes."), *Rim3DKeys::GetKeyLabel(ERim3DAction::CallMount),
				FMath::RoundToInt32(Sim->mountCallSystem().rules().respawnSeconds / 60.0f)));
			const std::vector<colony::CallView> Views = Sim->mountCalls();  // a copy: a button may step the game
			const int32 Own = static_cast<int32>(std::count_if(Views.begin(), Views.end(), [](const colony::CallView& View) { return View.id != 0; }));
			const ImGuiViewport* const Viewport = ImGui::GetMainViewport();
			for (int32 Part = 0; Part < 2; ++Part)
			{
				const bool bMine = Part == 0;
				const int32 Rows = bMine ? Own : static_cast<int32>(Views.size()) - Own;
				ImGui::Spacing();
				ColonyHud::TextColored(ColonyHud::Accent(), bMine ? TEXT("Yours") : TEXT("Others you could ride"));
				if (Rows == 0)
				{
					ColonyHud::TextColored(ColonyHud::TextDim(), bMine ? TEXT("None yet. Ride one, or take one from the list below.")
						: TEXT("None. Tame an animal big enough to ride, or get a motorcycle."));
					continue;
				}
				// As tall as its rows, up to a share of the screen; then it scrolls.
				const float RowHeight = 44.0f * Scale;
				const float Height = FMath::Min(RowHeight * (static_cast<float>(Rows) + 1.0f), Viewport->Size.y * (bMine ? 0.28f : 0.24f));
				if (!ImGui::BeginTable(bMine ? "##HudMine" : "##HudOthers", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
						ImVec2(0.0f, Height)))
				{
					continue;
				}
				static const float Widths[] = {44.0f, 170.0f, 130.0f, 100.0f, 210.0f, 270.0f};
				for (const float Width : Widths)
				{
					ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed, Width * Scale);
				}
				ImGui::TableSetupScrollFreeze(0, 1);
				ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
				for (const TCHAR* const Label : {TEXT(""), TEXT("Name"), TEXT("Kind"), TEXT("Health"), TEXT("How it is"), TEXT("Orders")})
				{
					ImGui::TableNextColumn();
					ColonyHud::TextColored(ColonyHud::TextDim(), Label);
				}
				int32 Index = -1;
				for (const colony::CallView& View : Views)
				{
					++Index;
					if ((View.id != 0) != bMine)
					{
						continue;
					}
					ImGui::PushID(Index);
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					const colony::Def* const Def = View.def.valid() ? &Sim->defs().get(View.def) : nullptr;
					if (Def && Def->has("race"))
					{
						UAnimalIconSubsystem::DrawIcon(GetWorld(), View.def, 2, View.female ? 1 : 0, 38.0f * Scale);
					}
					else
					{
						ImGui::Dummy(ImVec2(38.0f * Scale, 38.0f * Scale));
					}
					ImGui::TableNextColumn();
					ColonyHud::Text(HudMountCapital(View.label));
					ImGui::TableNextColumn();
					ColonyHud::Text(HudMountCapital(View.kind));
					ImGui::TableNextColumn();
					if (View.state != colony::CallState::Dead)
					{
						ImGui::PushStyleColor(ImGuiCol_PlotHistogram, View.hp < 0.5f ? ColonyHud::Bad() : ColonyHud::Good());
						ImGui::ProgressBar(FMath::Clamp(View.hp, 0.0f, 1.0f), ImVec2(92.0f * Scale, 0.0f), "");
						ImGui::PopStyleColor();
					}
					ImGui::TableNextColumn();
					FString State = UMountCallSubsystem::StateText(View);
					if (View.metres >= 0.0f && View.state != colony::CallState::Ridden)
					{
						State += FString::Printf(TEXT(", %d m away"), FMath::RoundToInt32(View.metres));
					}
					ColonyHud::TextColored(HudMountColor(View.state), State);
					ImGui::TableNextColumn();
					const auto Order = [&](colony::MountCallAction Action)
					{
						Calls->OrderMount(Action, View.id, View.tile, View.animal, View.craft);
					};
					if (ColonyHud::Button(TEXT("Call")))
					{
						Order(colony::MountCallAction::Call);
					}
					ColonyHud::Tip(bMine ? TEXT("It comes to the colonist you control") : TEXT("It becomes one of your mounts and comes to the colonist you control"));
					ImGui::SameLine();
					if (!bMine)
					{
						if (ColonyHud::Button(TEXT("Take as mine")))
						{
							Order(colony::MountCallAction::Pick);
						}
						ColonyHud::Tip(TEXT("One of your mounts from now on: nobody else rides it, and it is never slaughtered, bred, milked or shorn"));
					}
					else
					{
						if (ColonyHud::Button(TEXT("Key"), View.last))
						{
							Order(colony::MountCallAction::Pick);
						}
						ColonyHud::Tip(FString::Printf(TEXT("The one %s calls"), *Rim3DKeys::GetKeyLabel(ERim3DAction::CallMount)));
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("Send away")))
						{
							Order(colony::MountCallAction::SendAway);
						}
						ColonyHud::Tip(TEXT("It goes off out of sight and waits there until you call"));
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("Give up")))
						{
							Order(colony::MountCallAction::Forget);
						}
						ColonyHud::Tip(TEXT("No longer yours to call: it stays where it is, for anybody to ride. Nothing is ever got out of it"));
					}
					ImGui::PopID();
				}
				ImGui::EndTable();
			}
		}
	}
	ImGui::End();
}
