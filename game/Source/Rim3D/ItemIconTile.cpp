#include "ItemIconTile.h"

#include "Engine/Texture.h"
#include "Engine/World.h"
#include <imgui.h>

#include "ColonyHudStyle.h"
#include "InventoryPanelSubsystem.h"

namespace
{
	int64 GItemTileCount = 0;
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
		const float Round = FMath::Max(2.0f, Size * 0.06f);
		Draw->AddRectFilled(At, End, ImGui::ColorConvertFloat4ToU32(ColonyHud::FieldBg()), Round);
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
			const FTCHARToUTF8 Number(*FString::Printf(TEXT("%d"), Count));
			const ImVec2 NumberSize = ImGui::CalcTextSize(Number.Get());
			const ImVec2 NumberAt(End.x - NumberSize.x - Size * 0.07f, End.y - NumberSize.y - Size * 0.03f);
			Draw->AddRectFilled(ImVec2(NumberAt.x - 3.0f, NumberAt.y), ImVec2(End.x - 1.0f, End.y - 1.0f), IM_COL32(6, 10, 9, 190), Round);
			Draw->AddText(NumberAt, ImGui::ColorConvertFloat4ToU32(ColonyHud::TextMain()), Number.Get());
		}
		Draw->AddRect(At, End, ImGui::ColorConvertFloat4ToU32(bHover ? ColonyHud::Accent() : ColonyHud::ButtonBorder()), Round, 0, bHover ? 1.5f : 1.0f);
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
