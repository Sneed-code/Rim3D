#pragma once

#include <imgui.h>
#include <imgui_internal.h>

/**
 * Cuts ImGui's draw lists into one list per draw command, each with only the points it uses (docs/design/frame-cost.md).
 *
 * The ImGui plugin's overlay hands Slate a copy of the list's points for every command: all of them from the command's
 * start to the list's end. A window that takes turns between pictures and text (the Build menu, the bottom bar) has a
 * command for each turn, so it copied its thousands of points a hundred times over, three times on the way to the screen.
 * Cut up, every point is copied once. What is drawn, and in which order, is the same. Nothing of Unreal here, so the
 * cloud can run it against ImGui itself.
 */
class FHudDrawSplit
{
public:
	FHudDrawSplit() = default;
	FHudDrawSplit(const FHudDrawSplit&) = delete;
	FHudDrawSplit& operator=(const FHudDrawSplit&) = delete;

	/** Frees the lists; call it while the ImGui context lives, or never (the game's context lives as long as the game). */
	void Clear()
	{
		for (ImDrawList* List : Pool)
		{
			IM_DELETE(List);
		}
		Pool.clear();
	}

	/** Replaces the frame's lists that hold several commands. The new ones are this object's, good until the next call. */
	void Split(ImDrawData& Data)
	{
		int Used = 0;
		Out.resize(0);
		Out.reserve(Data.CmdLists.Size);
		int Points = 0;
		int Corners = 0;
		for (ImDrawList* Source : Data.CmdLists)
		{
			if (Source->CmdBuffer.Size <= 1 || HasCallback(*Source))
			{
				Out.push_back(Source);
				Points += Source->VtxBuffer.Size;
				Corners += Source->IdxBuffer.Size;
				continue;
			}
			for (const ImDrawCmd& Command : Source->CmdBuffer)
			{
				if (Command.ElemCount == 0)
				{
					continue;
				}
				ImDrawList* Piece = Take(Used++);
				Cut(*Source, Command, *Piece);
				Out.push_back(Piece);
				Points += Piece->VtxBuffer.Size;
				Corners += Piece->IdxBuffer.Size;
			}
		}
		Data.CmdLists.swap(Out);
		Data.CmdListsCount = Data.CmdLists.Size;
		Data.TotalVtxCount = Points;
		Data.TotalIdxCount = Corners;
	}

private:
	static bool HasCallback(const ImDrawList& List)
	{
		for (const ImDrawCmd& Command : List.CmdBuffer)
		{
			if (Command.UserCallback != nullptr)
			{
				return true;
			}
		}
		return false;
	}

	ImDrawList* Take(int Index)
	{
		if (Index >= Pool.Size)
		{
			Pool.push_back(IM_NEW(ImDrawList)(ImGui::GetDrawListSharedData()));
		}
		return Pool[Index];
	}

	static void Cut(const ImDrawList& Source, const ImDrawCmd& Command, ImDrawList& Piece)
	{
		const ImDrawIdx* From = Source.IdxBuffer.Data + Command.IdxOffset;
		ImDrawIdx Low = From[0];
		ImDrawIdx High = From[0];
		for (unsigned int I = 1; I < Command.ElemCount; ++I)
		{
			Low = From[I] < Low ? From[I] : Low;
			High = From[I] > High ? From[I] : High;
		}
		const int Points = static_cast<int>(High) - static_cast<int>(Low) + 1;
		Piece.VtxBuffer.resize(Points);
		memcpy(Piece.VtxBuffer.Data, Source.VtxBuffer.Data + Command.VtxOffset + Low, static_cast<size_t>(Points) * sizeof(ImDrawVert));
		Piece.IdxBuffer.resize(static_cast<int>(Command.ElemCount));
		for (unsigned int I = 0; I < Command.ElemCount; ++I)
		{
			Piece.IdxBuffer.Data[I] = static_cast<ImDrawIdx>(From[I] - Low);
		}
		Piece.CmdBuffer.resize(0);
		Piece.CmdBuffer.push_back(Command);
		Piece.CmdBuffer[0].VtxOffset = 0;
		Piece.CmdBuffer[0].IdxOffset = 0;
		Piece.Flags = Source.Flags;
	}

	ImVector<ImDrawList*> Pool;
	ImVector<ImDrawList*> Out;
};
