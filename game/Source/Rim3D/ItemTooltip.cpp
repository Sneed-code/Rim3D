#include "ItemTooltip.h"

#include "ColonyHudStyle.h"
#include "ItemIconTile.h"

#include "ColonySim/Defs.h"
#include "ColonySim/ItemInfo.h"
#include "ColonySim/Sim.h"

namespace
{
	int64 GItemTooltipsShown = 0;

	const ImVec4 ItemTipSilver(0.78f, 0.80f, 0.82f, 1.0f);
	const ImVec4 ItemTipGreen(0.12f, 1.0f, 0.0f, 1.0f);          // equip and use effects
	const ImVec4 ItemTipFlavour(1.0f, 0.82f, 0.0f, 1.0f);        // a description, in quotes

	void ItemTipText(const ImVec4& Color, const std::string& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		ImGui::TextUnformatted(Text.c_str(), Text.c_str() + Text.size());
		ImGui::PopStyleColor();
	}

	FString ItemTipValue(float Value)
	{
		return Value >= 100.0f ? FString::Printf(TEXT("%d"), FMath::RoundToInt(Value)) : FString::Printf(TEXT("%.1f"), Value);
	}
}

namespace ItemTooltip
{
	ImVec4 QualityColor(int32 Quality)
	{
		switch (Quality)
		{
		case 0: return ColonyHud::Rgb(0x9D9D9D);  // awful
		case 3: return ColonyHud::Rgb(0x1EFF00);  // good
		case 4: return ColonyHud::Rgb(0x2F8FFF);  // excellent (a touch lighter than the classic blue, to read on dark glass)
		case 5: return ColonyHud::Rgb(0xB548FF);  // masterwork (epic)
		case 6: return ColonyHud::Rgb(0xFF8000);  // legendary
		default: return ColonyHud::Rgb(0xFFFFFF);  // poor, normal, none
		}
	}

	ImU32 QualityEdge(int32 Quality)
	{
		if (Quality == 0 || Quality >= 3)
		{
			ImVec4 C = QualityColor(Quality);
			C.w = 0.85f;
			return ImGui::ColorConvertFloat4ToU32(C);
		}
		return 0;
	}

	void Show(UWorld* World, const colony::Sim& Sim, colony::Entity Thing, const FString& Hint, const FString& Heading)
	{
		const colony::ItemTip Tip = colony::describeItem(Sim, Thing);
		if (!Tip.valid)
		{
			if (!Hint.IsEmpty())
			{
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Hint));
			}
			return;
		}
		++GItemTooltipsShown;
		const float Em = ImGui::GetFontSize();
		// The box is as wide as its widest left + right pair (at least 16 em), and wraps long lines at 24 em.
		float Wide = 16.0f * Em;
		const float Gap = 2.0f * Em;
		for (const colony::TipLine& Line : Tip.lines)
		{
			if (Line.tone == colony::TipTone::Flavour)
			{
				continue;
			}
			const float W = ImGui::CalcTextSize(Line.left.c_str()).x + (Line.right.empty() ? 0.0f : Gap + ImGui::CalcTextSize(Line.right.c_str()).x);
			Wide = FMath::Max(Wide, W);
		}
		Wide = FMath::Min(Wide, 24.0f * Em);

		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Wide);
		if (!Heading.IsEmpty())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ColonyHud::TextFaint());
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*Heading));
			ImGui::PopStyleColor();
		}
		// The name, larger, in the quality's colour.
		const std::string Title = Tip.count > 1 ? Tip.title + " x" + std::to_string(Tip.count) : Tip.title;
		ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
		ItemTipText(QualityColor(Tip.quality), Title);
		ImGui::PopFont();
		const float Left = ImGui::GetCursorPosX();
		for (const colony::TipLine& Line : Tip.lines)
		{
			ImVec4 Color = ColonyHud::Rgb(0xFFFFFF);
			switch (Line.tone)
			{
			case colony::TipTone::Grey: Color = ColonyHud::TextDim(); break;
			case colony::TipTone::Green: Color = ItemTipGreen; break;
			case colony::TipTone::Red: Color = ColonyHud::Bad(); break;
			case colony::TipTone::Quality: Color = QualityColor(Tip.quality); break;
			case colony::TipTone::Flavour: Color = ItemTipFlavour; break;
			default: break;
			}
			ItemTipText(Color, Line.left);
			if (!Line.right.empty())
			{
				ImGui::SameLine(Left + Wide - ImGui::CalcTextSize(Line.right.c_str()).x);
				ItemTipText(Color, Line.right);
			}
		}
		// The value in silver, with silver's own picture.
		if (Tip.marketValue > 0.0f)
		{
			ImGui::Spacing();
			const FString Each = ItemTipValue(Tip.marketValue);
			const FString Line = Tip.count > 1 ? FString::Printf(TEXT("Value %s each (%s)"), *Each, *ItemTipValue(Tip.marketValue * Tip.count))
			                                   : FString::Printf(TEXT("Value %s"), *Each);
			ItemTipText(ItemTipSilver, std::string(TCHAR_TO_UTF8(*Line)));
			const colony::DefId Silver = Sim.defs().idOf("Things", "Silver");
			if (Silver.valid() && ItemIconTile::Get(World, Silver))
			{
				ImGui::SameLine(0.0f, 0.35f * Em);
				ItemIconTile::Inline(World, Silver, FString(), Em);
			}
		}
		if (!Hint.IsEmpty())
		{
			ImGui::Spacing();
			ImGui::PushStyleColor(ImGuiCol_Text, ColonyHud::TextFaint());
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*Hint));
			ImGui::PopStyleColor();
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}

	int64 Shown() { return GItemTooltipsShown; }
}
