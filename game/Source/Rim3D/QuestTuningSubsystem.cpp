#include "QuestTuningSubsystem.h"

#include "Engine/World.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"

#include <algorithm>

namespace
{
	const ImVec4 QtGrey(0.7f, 0.7f, 0.7f, 1.0f);

	FString QtFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("QuestTuning.txt");
	}

	bool QtUsesFile()
	{
		return !FString(FCommandLine::Get()).Contains(TEXT("-SmokeTest="));
	}

	/** The value as the slider writes it: "150%", "3 days", "x1.25". */
	const char* QtFormat(const colony::QuestKnob& Knob)
	{
		if (Knob.unit == "%")
		{
			return Knob.step < 0.01f ? "%.2f%%" : "%.0f%%";
		}
		if (Knob.unit == "x")
		{
			return "x%.2f";
		}
		if (Knob.unit == "days")
		{
			return Knob.step < 1.0f ? "%.1f days" : "%.0f days";
		}
		return Knob.step < 1.0f ? "%.2f" : "%.0f";
	}
}

bool UQuestTuningSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UQuestTuningSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UQuestTuningSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UQuestTuningSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

void UQuestTuningSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("quest tuning");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetColonySim() || Bridge->IsTitleBackdrop() || ContentGeneration == Bridge->GetSimGeneration())
	{
		return;
	}
	// A game was started or loaded: the player's settings go for every game, else those it was saved with.
	ContentGeneration = Bridge->GetSimGeneration();
	DragKey.clear();
	bAskReset = false;
	Note.Reset();
	Stats = FQuestTuningStats();
	const colony::QuestSystem& Quests = Bridge->GetColonySim()->quests();
	Set = Quests.state().tuning;
	FString Text;
	if (!QtUsesFile() || !FFileHelper::LoadFileToString(Text, *QtFile()))
	{
		return;
	}
	std::vector<colony::QuestTune> Wanted;
	std::string Error;
	if (!colony::questTuningRead(TCHAR_TO_UTF8(*Text), Wanted, Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: %s"), *QtFile(), UTF8_TO_TCHAR(Error.c_str()));
		return;
	}
	Wanted = Quests.tuning().tidy(Wanted);
	if (colony::questTuningText(Wanted) != colony::questTuningText(Set))
	{
		Set = Wanted;
		colony::QuestTuningCommand Command;
		Command.set = Set;
		Bridge->Submit(std::move(Command));
	}
}

// ---- What a click does -------------------------------------------------------------------------

void UQuestTuningSubsystem::Apply(std::vector<colony::QuestTune> Wanted)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetColonySim())
	{
		return;
	}
	Set = Bridge->GetColonySim()->quests().tuning().tidy(Wanted);
	colony::QuestTuningCommand Command;
	Command.set = Set;
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	if (QtUsesFile() && !FFileHelper::SaveStringToFile(GetText(), *QtFile()))
	{
		Note = TEXT("Your settings could not be saved to disk. They still count in this game.");
	}
}

bool UQuestTuningSubsystem::SetKnob(const std::string& Key, float Value)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetColonySim() || !Bridge->GetColonySim()->quests().tuning().knob(Key))
	{
		return false;
	}
	std::vector<colony::QuestTune> Wanted = Set;
	Wanted.push_back(colony::QuestTune{Key, Value});  // the last word on a knob counts
	Apply(std::move(Wanted));
	return true;
}

bool UQuestTuningSubsystem::SetPreset(const std::string& Label)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetColonySim())
	{
		return false;
	}
	for (const colony::QuestPreset& Preset : Bridge->GetColonySim()->quests().tuning().presets())
	{
		if (Preset.label == Label)
		{
			std::vector<colony::QuestTune> Wanted = Set;
			Wanted.insert(Wanted.end(), Preset.set.begin(), Preset.set.end());
			Apply(std::move(Wanted));
			return true;
		}
	}
	return false;
}

void UQuestTuningSubsystem::ResetAll()
{
	Apply({});
}

FString UQuestTuningSubsystem::GetText() const
{
	return FString(UTF8_TO_TCHAR(colony::questTuningText(Set).c_str()));
}

bool UQuestTuningSubsystem::SetText(const FString& Text)
{
	std::vector<colony::QuestTune> Wanted;
	std::string Error;
	if (!colony::questTuningRead(TCHAR_TO_UTF8(*Text), Wanted, Error) || Wanted.empty())
	{
		return false;
	}
	Apply(std::move(Wanted));
	return true;
}

void UQuestTuningSubsystem::OfferNow(const std::string& Kind)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	colony::QuestCommand Command;
	Command.action = "offerNow";
	Command.kind = Kind;
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

// ---- Drawing -----------------------------------------------------------------------------------

void UQuestTuningSubsystem::Draw(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim* Sim = Bridge.GetColonySim();
	if (!Sim)
	{
		return;
	}
	Stats.Rows = 0;
	ImGui::PushStyleColor(ImGuiCol_Text, QtGrey);
	ImGui::TextWrapped("How hard the game is, and what the side quests are like. You can change it at any time: it saves by itself and counts for the next raid and the next quest, in every game.");
	ImGui::PopStyleColor();

	if (ImGui::Button("Copy my settings"))
	{
		FPlatformApplicationMisc::ClipboardCopy(*GetText());
		Note = TEXT("Copied. Paste the text to Claude to make it the game's own.");
	}
	ImGui::SameLine();
	if (ImGui::Button("Paste settings"))
	{
		FString Text;
		FPlatformApplicationMisc::ClipboardPaste(Text);
		Note = SetText(Text) ? TEXT("Pasted.") : TEXT("What you copied is not a set of quest settings. Nothing changed.");
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(Set.empty());
	if (ImGui::Button(bAskReset ? "All back to normal: sure?" : "All back to normal"))
	{
		if (bAskReset)
		{
			ResetAll();
			Note = TEXT("Everything is back to normal.");
		}
		bAskReset = !bAskReset;
	}
	ImGui::EndDisabled();
	if (!Note.IsEmpty())
	{
		ImGui::PushStyleColor(ImGuiCol_Text, ColonyHud::Accent());
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Note));
		ImGui::PopStyleColor();
	}

	const colony::QuestTuning& Tuning = Sim->quests().tuning();
	// The presets, and what they come to now.
	bool bLit = false;
	for (const colony::QuestPreset& Preset : Tuning.presets())
	{
		const bool bOn = !bLit && Tuning.matches(Set, Preset);
		bLit = bLit || bOn;
		if (ColonyHud::Button(FString(UTF8_TO_TCHAR(Preset.label.c_str())) + TEXT("##preset"), bOn, ImVec2(104.0f * Scale, 0.0f)))
		{
			SetPreset(Preset.label);
		}
		ColonyHud::Tip(UTF8_TO_TCHAR(Preset.help.c_str()));
		ImGui::SameLine();
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), bLit ? TEXT("") : TEXT("Your own mix"));
	const colony::RaidSystem::Threat Raid = Sim->raids().threat(false);
	const colony::RaidSystem::Threat Quest = Sim->raids().threat(true);
	ImGui::PushStyleColor(ImGuiCol_Text, QtGrey);
	ImGui::TextWrapped("Right now: you are level %d on day %d with %.0f fighters. Difficulty %.0f for random raids (about %.0f as well armed as your people), %.0f for a fair quest.",
		Raid.level, static_cast<int>(Sim->time().day()) + 1, Raid.fighters, Raid.difficulty,
		FMath::Max(1.0f, FMath::RoundToFloat(Sim->narrator().threatPoints() / FMath::Max(1.0f, Raid.enemyCost))), Quest.difficulty);
	ImGui::PopStyleColor();
	std::string Group;
	bool bGroupOpen = false;
	for (const colony::QuestKnob& Knob : Tuning.knobs())
	{
		if (Knob.group != Group)
		{
			// The numbers stand open; the long lists by name are folded.
			const bool bFirst = Group.empty();
			Group = Knob.group;
			bGroupOpen = ImGui::CollapsingHeader(Group.c_str(), bFirst ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None);
			if (bGroupOpen && Knob.key.rfind("kind.", 0) == 0)
			{
				ImGui::PushStyleColor(ImGuiCol_Text, QtGrey);
				ImGui::TextWrapped("How often each comes up against the others. 0: never.");
				ImGui::PopStyleColor();
			}
		}
		if (bGroupOpen)
		{
			DrawKnob(Knob, Tuning.value(Set, Knob.key, Knob.usual), Scale);
			++Stats.Rows;
		}
	}
}

void UQuestTuningSubsystem::DrawKnob(const colony::QuestKnob& Knob, float Value, float Scale)
{
	ImGui::PushID(Knob.key.c_str());
	const bool bChanged = std::any_of(Set.begin(), Set.end(), [&Knob](const colony::QuestTune& Each) { return Each.key == Knob.key; });
	if (Knob.unit == "onoff")
	{
		bool bOn = Value > 0.5f;
		if (ImGui::Checkbox(Knob.label.c_str(), &bOn))
		{
			SetKnob(Knob.key, bOn ? 1.0f : 0.0f);
		}
		ImGui::PopID();
		return;
	}
	ImGui::AlignTextToFramePadding();
	ImGui::PushStyleColor(ImGuiCol_Text, bChanged ? ColonyHud::Ember() : ColonyHud::TextMain());
	ImGui::TextUnformatted(Knob.label.c_str());
	ImGui::PopStyleColor();
	if (!Knob.help.empty())
	{
		ColonyHud::Tip(UTF8_TO_TCHAR(Knob.help.c_str()));
	}
	ImGui::SameLine(260.0f * Scale);
	const float Shown = Knob.unit == "%" ? 100.0f : 1.0f;
	float Now = (DragKey == Knob.key ? DragValue : Value) * Shown;
	ImGui::SetNextItemWidth(170.0f * Scale);
	const bool bWide = Knob.high > 1000.0f;  // raid points: fine at the low end
	if (ImGui::SliderFloat("##value", &Now, Knob.low * Shown, Knob.high * Shown, QtFormat(Knob),
			ImGuiSliderFlags_AlwaysClamp | (bWide ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None)))
	{
		DragKey = Knob.key;
		DragValue = FMath::Clamp(FMath::GridSnap(Now / Shown, Knob.step), Knob.low, Knob.high);
	}
	// Sent once, when the slider is let go.
	if (ImGui::IsItemDeactivatedAfterEdit() && DragKey == Knob.key)
	{
		DragKey.clear();
		SetKnob(Knob.key, DragValue);
	}
	if (bChanged)
	{
		ImGui::SameLine();
		if (ImGui::SmallButton("Normal"))
		{
			SetKnob(Knob.key, Knob.usual);
		}
	}
	if (Knob.key.rfind("kind.", 0) == 0)
	{
		ImGui::SameLine(505.0f * Scale);
		if (ImGui::SmallButton("Offer now"))
		{
			OfferNow(Knob.key.substr(5));
			Note = TEXT("Asked for one. It stands under Waiting for an answer, unless nobody within reach has such work.");
		}
	}
	ImGui::PopID();
}
