#include "ItemIconTile.h"

#include "Engine/Texture.h"
#include "Engine/World.h"
#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudIcons.h"
#include "InventoryPanelSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"

namespace
{
	int64 GItemTileCount = 0;

	// The painted icon's file for a thing: one meat, leather, wool and two eggs for all their animals (they share one
	// model each), else item_<defname in lower case>.
	FString ItemTilePaintedName(const FString& DefName)
	{
		if (DefName.StartsWith(TEXT("Meat_")))
		{
			return TEXT("item_meat");
		}
		if (DefName.StartsWith(TEXT("Leather_")))
		{
			return DefName == TEXT("Leather_Human") ? TEXT("item_leather_human") : TEXT("item_leather");
		}
		if (DefName.StartsWith(TEXT("Wool")))
		{
			return TEXT("item_wool");
		}
		if (DefName.StartsWith(TEXT("Egg")))
		{
			const bool bLarge = DefName.Contains(TEXT("Ostrich")) || DefName.Contains(TEXT("Cassowary")) || DefName.Contains(TEXT("Goose"));
			return bLarge ? TEXT("item_egg_large") : TEXT("item_egg_small");
		}
		return TEXT("item_") + DefName.ToLower();
	}
	int64 GItemTilePictures = 0;

	FString ItemTileInitials(const FString& Label)
	{
		TArray<FString> Words;
		Label.ParseIntoArrayWS(Words);
		FString Out;
		for (const FString& Word : Words)
		{
			if (!Word.IsEmpty() && FChar::IsAlpha(Word[0]) && Out.Len() < 2)
			{
				Out.AppendChar(FChar::ToUpper(Word[0]));
			}
		}
		return Out.IsEmpty() ? FString(TEXT("?")) : Out;
	}
}

namespace ItemIconTile
{
	UTexture* Get(UWorld* World, colony::DefId Def)
	{
		// A painted icon first (sneed 2026-12-13: ChatGPT sheets itm00-itm16, assets/ui/icons/item_*.png), else the
		// picture of the thing's own model (weapons all use that, so the icon is the gun or blade drawn in the hands).
		if (const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr; Bridge && Bridge->GetDefs() && Def.valid())
		{
			if (UTexture* Painted = HudIcons::Get(ItemTilePaintedName(UTF8_TO_TCHAR(Bridge->GetDefs()->get(Def).defName().c_str())), 128.0f))
			{
				return Painted;
			}
		}
		UInventoryPanelSubsystem* Panel = World ? World->GetSubsystem<UInventoryPanelSubsystem>() : nullptr;
		return Panel ? Panel->GetItemIcon(Def) : nullptr;
	}

	bool Tile(UWorld* World, colony::DefId Def, const FString& Label, int32 Count, float Size)
	{
		ImGui::PushID(static_cast<int32>(Def.value));
		const ImVec2 At = ImGui::GetCursorScreenPos();
		const bool bClicked = ImGui::InvisibleButton("##itemtile", ImVec2(Size, Size));
		const bool bHover = ImGui::IsItemHovered();
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		const ImVec2 End(At.x + Size, At.y + Size);
		// The HUD's item cell (ChatGPT style review 2026-12-03): control glass, 1 px edge, 2 px corners, jade on hover.
		const float Round = 2.0f;
		const ImU32 Fill = bHover ? IM_COL32(20, 39, 32, 255) : IM_COL32(14, 21, 18, 250);
		Draw->AddRectFilled(At, End, Fill, Round);
		UTexture* Picture = Get(World, Def);
		++GItemTileCount;
		if (Picture)
		{
			++GItemTilePictures;
			const float Pad = Size * 0.04f;
			Draw->AddImage(ImTextureRef(Picture), ImVec2(At.x + Pad, At.y + Pad), ImVec2(End.x - Pad, End.y - Pad));
		}
		else
		{
			const FTCHARToUTF8 Text(*ItemTileInitials(Label));
			const ImVec2 TextSize = ImGui::CalcTextSize(Text.Get());
			Draw->AddText(ImVec2(At.x + (Size - TextSize.x) * 0.5f, At.y + (Size - TextSize.y) * 0.5f), ImGui::ColorConvertFloat4ToU32(ColonyHud::TextFaint()),
				Text.Get());
		}
		if (Count > 1)
		{
			// The count small (three quarters of the text, less on a small tile), so it never hides the picture.
			ImGui::PushFont(nullptr, FMath::Min(ImGui::GetStyle().FontSizeBase * 0.75f, Size * 0.26f));
			const FTCHARToUTF8 Number(*FString::Printf(TEXT("%d"), Count));
			const ImVec2 NumberSize = ImGui::CalcTextSize(Number.Get());
			// A recessed badge in the top right corner, wide enough for its number.
			const float Inset = FMath::Max(3.0f, Size * 0.06f);
			const float BadgeW = FMath::Max(NumberSize.x + 8.0f, NumberSize.y * 1.4f);
			const ImVec2 BadgeMin(End.x - Inset - BadgeW, At.y + Inset);
			const ImVec2 BadgeMax(End.x - Inset, At.y + Inset + NumberSize.y + 2.0f);
			Draw->AddRectFilled(BadgeMin, BadgeMax, IM_COL32(6, 9, 8, 250), Round);
			Draw->AddRect(BadgeMin, BadgeMax, IM_COL32(27, 54, 44, 235), Round, 1.0f);
			Draw->AddText(ImVec2(BadgeMin.x + (BadgeW - NumberSize.x) * 0.5f, BadgeMin.y + 1.0f), ImGui::ColorConvertFloat4ToU32(ColonyHud::TextMain()), Number.Get());
			ImGui::PopFont();
		}
		Draw->AddRect(At, End, bHover ? IM_COL32(94, 212, 168, 255) : IM_COL32(27, 54, 44, 235), Round, 1.0f);
		if (bHover && !Label.IsEmpty())
		{
			ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*(Count > 1 ? FString::Printf(TEXT("%s x%d"), *Label, Count) : Label)));
		}
		ImGui::PopID();
		return bClicked;
	}

	void Inline(UWorld* World, colony::DefId Def, const FString& Label, float Size)
	{
		const ImVec2 At = ImGui::GetCursorScreenPos();
		ImGui::Dummy(ImVec2(Size, Size));
		UTexture* Picture = Get(World, Def);
		++GItemTileCount;
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		Draw->AddRectFilled(At, ImVec2(At.x + Size, At.y + Size), ImGui::ColorConvertFloat4ToU32(ColonyHud::FieldBg()), 2.0f);
		if (Picture)
		{
			++GItemTilePictures;
			Draw->AddImage(ImTextureRef(Picture), At, ImVec2(At.x + Size, At.y + Size));
		}
		if (ImGui::IsItemHovered() && !Label.IsEmpty())
		{
			ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Label));
		}
	}

	int64 TilesDrawn() { return GItemTileCount; }
	int64 TilesWithPicture() { return GItemTilePictures; }
}
