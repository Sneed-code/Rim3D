#include "AbilityTuningSubsystem.h"

#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "SimSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"

#include <algorithm>

namespace
{
	const ImVec4 AtunGrey(0.7f, 0.7f, 0.7f, 1.0f);
	const TCHAR* const AtunSection = TEXT("Rim3DAbilities");

	FString AtunFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("AbilityTuning.txt");
	}

	bool AtunUsesFile()
	{
		return !FString(FCommandLine::Get()).Contains(TEXT("-SmokeTest="));
	}

	/** The value as the slider writes it: "15 s", "6.60 m". */
	FString AtunFormat(const colony::AbilityKnob& Knob)
	{
		const TCHAR* const Digits = Knob.step >= 1.0f ? TEXT("%.0f") : Knob.step >= 0.1f ? TEXT("%.1f") : Knob.step >= 0.01f ? TEXT("%.2f") : TEXT("%.3f");
		return Knob.unit.empty() ? FString(Digits) : FString(Digits) + TEXT(" ") + UTF8_TO_TCHAR(Knob.unit.c_str());
	}

	/** Written beside the old one first and then put in its place, so that a crash meanwhile leaves the old one whole. */
	bool AtunSave(const FString& Text)
	{
		const FString Fresh = AtunFile() + TEXT(".new");
		return FFileHelper::SaveStringToFile(Text, *Fresh) && IFileManager::Get().Move(*AtunFile(), *Fresh, true, true);
	}

	bool AtunMatches(const colony::AbilityKnob& Knob, const FString& Wanted)
	{
		return Wanted.IsEmpty() || FString(UTF8_TO_TCHAR(Knob.page.c_str())).Contains(Wanted) || FString(UTF8_TO_TCHAR(Knob.label.c_str())).Contains(Wanted);
	}
}

bool UAbilityTuningSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAbilityTuningSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAbilityTuningSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UAbilityTuningSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

void UAbilityTuningSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("ability tuning");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || Bridge->IsTitleBackdrop() || (AppliedGeneration == Bridge->GetSimGeneration() && AppliedSim == Sim))
	{
		return;
	}
	const bool bNewGame = AppliedGeneration != Bridge->GetSimGeneration();
	AppliedGeneration = Bridge->GetSimGeneration();
	AppliedSim = Sim;
	if (bNewGame)
	{
		// A game was started or loaded: the player's own file alone says what is changed, whatever the save holds. It has only what
		// was changed; without one, or with one that can't be read, every number is the game's own.
		DragKey.clear();
		bAskReset = false;
		Note.Reset();
		Stats = FAbilityTuningStats();
		Set = AtunUsesFile() ? std::vector<colony::AbilityTune>() : Sim->abilityTuning().changed();
		FString Text;
		if (AtunUsesFile() && FFileHelper::LoadFileToString(Text, *AtunFile(), FFileHelper::EHashOptions::None, FILEREAD_Silent))
		{
			std::vector<colony::AbilityTune> Wanted;
			std::string Error;
			if (colony::abilityTuningRead(TCHAR_TO_UTF8(*Text), Wanted, Error))
			{
				Set = Sim->abilityTuning().tidy(Wanted);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("%s: %s"), *AtunFile(), UTF8_TO_TCHAR(Error.c_str()));
				Note = TEXT("The file with your settings was damaged, so every number is the game's own again.");
			}
		}
	}
	// Every map has numbers of its own: one that is entered gets them as well.
	if (colony::abilityTuningText(Set) != colony::abilityTuningText(Sim->abilityTuning().changed()))
	{
		SubmitSet(*Bridge);
	}
	if (AtunUsesFile() && GConfig)
	{
		bool bFriends = Sim->spares().friends;
		bool bBuildings = Sim->spares().built;
		GConfig->GetBool(AtunSection, TEXT("SpareFriends"), bFriends, GGameUserSettingsIni);
		GConfig->GetBool(AtunSection, TEXT("SpareBuildings"), bBuildings, GGameUserSettingsIni);
		if (bFriends != Sim->spares().friends || bBuildings != Sim->spares().built)
		{
			SubmitSpares(*Bridge, bFriends, bBuildings);
		}
	}
}

// ---- What a click does -------------------------------------------------------------------------

void UAbilityTuningSubsystem::SubmitSet(USimSubsystem& Bridge)
{
	colony::AbilityTuningCommand Command;
	Command.set = Set;
	Bridge.Submit(std::move(Command));
	++Stats.CommandsSent;
}

void UAbilityTuningSubsystem::SubmitSpares(USimSubsystem& Bridge, bool bFriends, bool bBuildings)
{
	colony::AbilityCommand Command;
	Command.action = colony::AbilityAction::Spare;
	Command.key = "friends";
	Command.open = bFriends;
	Bridge.Submit(Command);
	Command.key = "buildings";
	Command.open = bBuildings;
	Bridge.Submit(std::move(Command));
	Stats.CommandsSent += 2;
}

void UAbilityTuningSubsystem::Apply(std::vector<colony::AbilityTune> Wanted)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	Set = Sim->abilityTuning().tidy(Wanted);
	SubmitSet(*Bridge);
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	if (AtunUsesFile() && !AtunSave(GetText()))
	{
		Note = TEXT("Your settings could not be saved to disk. They still count in this game.");
	}
}

bool UAbilityTuningSubsystem::SetKnob(const std::string& Key, float Value)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetSim()->abilityTuning().knob(Key))
	{
		return false;
	}
	std::vector<colony::AbilityTune> Wanted = Set;
	Wanted.push_back(colony::AbilityTune{Key, Value});  // the last word on a number counts
	Apply(std::move(Wanted));
	return true;
}

void UAbilityTuningSubsystem::Reset(const std::string& Key)
{
	std::vector<colony::AbilityTune> Wanted = Set;
	Wanted.erase(std::remove_if(Wanted.begin(), Wanted.end(), [&Key](const colony::AbilityTune& Each) { return Each.key == Key; }), Wanted.end());
	Apply(std::move(Wanted));
}

void UAbilityTuningSubsystem::ResetPage(const std::string& Group, const std::string& Page)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::AbilityTuning& Tuning = Bridge->GetSim()->abilityTuning();
	std::vector<colony::AbilityTune> Wanted;
	for (const colony::AbilityTune& Each : Set)
	{
		const colony::AbilityKnob* Knob = Tuning.knob(Each.key);
		if (Knob && !(Knob->group == Group && Knob->page == Page))
		{
			Wanted.push_back(Each);
		}
	}
	Apply(std::move(Wanted));
}

void UAbilityTuningSubsystem::ResetAll()
{
	Apply({});
}

FString UAbilityTuningSubsystem::GetText() const
{
	return FString(UTF8_TO_TCHAR(colony::abilityTuningText(Set).c_str()));
}

bool UAbilityTuningSubsystem::SetText(const FString& Text)
{
	std::vector<colony::AbilityTune> Wanted;
	std::string Error;
	if (!colony::abilityTuningRead(TCHAR_TO_UTF8(*Text), Wanted, Error) || Wanted.empty())
	{
		return false;
	}
	Apply(std::move(Wanted));
	return true;
}

bool UAbilityTuningSubsystem::SparesFriends() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Bridge && Bridge->GetCurrentSnapshot().spareFriends;
}

bool UAbilityTuningSubsystem::SparesBuildings() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Bridge && Bridge->GetCurrentSnapshot().spareBuilt;
}

void UAbilityTuningSubsystem::SetSpares(bool bFriends, bool bBuildings)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	SubmitSpares(*Bridge, bFriends, bBuildings);
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	if (AtunUsesFile() && GConfig)
	{
		GConfig->SetBool(AtunSection, TEXT("SpareFriends"), bFriends, GGameUserSettingsIni);
		GConfig->SetBool(AtunSection, TEXT("SpareBuildings"), bBuildings, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

// ---- Drawing -----------------------------------------------------------------------------------

void UAbilityTuningSubsystem::Draw(float Scale)
{
	Stats.Rows = 0;
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || Bridge->IsTitleBackdrop())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Start or load a game first."));
		return;
	}
	ColonyHud::Heading(TEXT("What your spells and moves leave alone"));
	bool bFriends = SparesFriends();
	bool bBuildings = SparesBuildings();
	if (ImGui::Checkbox("Friends: nobody who isn't an enemy is hurt by them", &bFriends))
	{
		SetSpares(bFriends, bBuildings);
	}
	if (ImGui::Checkbox("Buildings: walls, furniture and things lying about are left whole", &bBuildings))
	{
		SetSpares(bFriends, bBuildings);
	}
	ImGui::PushStyleColor(ImGuiCol_Text, AtunGrey);
	ImGui::TextWrapped("Both count for every spell and every martial art. With buildings spared a dash stops at a wall instead of going through it. Whoever you are locked on to is always hit.");
	ImGui::PopStyleColor();
	ImGui::Spacing();

	ColonyHud::Heading(TEXT("Every number"));
	ImGui::PushStyleColor(ImGuiCol_Text, AtunGrey);
	ImGui::TextWrapped("Changes count at once, in every game, and save by themselves in a file of their own, never in your saved games. What you changed is coloured and stays as you set it, also when the game's own number changes later; Normal takes yours away. When it feels right, copy your settings and paste them to Claude: that makes them the game's own. A weapon's numbers count for everybody who uses it, enemies too.");
	ImGui::PopStyleColor();
	if (ImGui::Button("Copy my settings"))
	{
		FPlatformApplicationMisc::ClipboardCopy(*GetText());
		Note = Set.empty() ? TEXT("Nothing is changed yet, so there is nothing to copy.") : TEXT("Copied. Paste the text to Claude to make it the game's own.");
	}
	ImGui::SameLine();
	if (ImGui::Button("Paste settings"))
	{
		FString Text;
		FPlatformApplicationMisc::ClipboardPaste(Text);
		Note = SetText(Text) ? TEXT("Pasted.") : TEXT("What you copied is not a set of these settings. Nothing changed.");
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(Set.empty());
	if (ImGui::Button(bAskReset ? "All back to normal: sure?###AtunReset" : "All back to normal###AtunReset"))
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
	ImGui::SetNextItemWidth(260.0f * Scale);
	ImGui::InputTextWithHint("##AtunSearch", "Find: dash, fireball, longsword, magazine ...", Search, sizeof(Search));

	const colony::AbilityTuning& Tuning = Sim->abilityTuning();
	const FString Wanted = FString(UTF8_TO_TCHAR(Search)).TrimStartAndEnd();
	const std::vector<colony::AbilityKnob>& Knobs = Tuning.knobs();
	std::string Group;
	std::string Page;
	bool bGroupOpen = false;
	bool bPageOpen = false;
	const auto ClosePage = [&bPageOpen]()
	{
		if (bPageOpen)
		{
			ImGui::TreePop();
		}
		bPageOpen = false;
	};
	for (size_t I = 0; I < Knobs.size(); ++I)
	{
		const colony::AbilityKnob& Knob = Knobs[I];
		if (!AtunMatches(Knob, Wanted))
		{
			continue;
		}
		const bool bNewGroup = Knob.group != Group;
		if (bNewGroup)
		{
			ClosePage();
			Group = Knob.group;
			Page.clear();
			if (!Wanted.IsEmpty())
			{
				ImGui::SetNextItemOpen(true);
			}
			bGroupOpen = ImGui::CollapsingHeader(Group.c_str(), Group == "Martial arts" ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None);
		}
		if (!bGroupOpen)
		{
			continue;
		}
		if (bNewGroup || Knob.page != Page)
		{
			ClosePage();
			Page = Knob.page;
			const auto Changed = std::count_if(Set.begin(), Set.end(), [&Tuning, &Knob](const colony::AbilityTune& Each)
			{
				const colony::AbilityKnob* Own = Tuning.knob(Each.key);
				return Own && Own->group == Knob.group && Own->page == Knob.page;
			});
			FString Head = UTF8_TO_TCHAR(Page.c_str());
			Head = Head.Left(1).ToUpper() + Head.Mid(1);
			if (Changed > 0)
			{
				Head += FString::Printf(TEXT("  (%d changed)"), static_cast<int32>(Changed));
			}
			Head += TEXT("###") + FString(UTF8_TO_TCHAR((Group + "/" + Page).c_str()));
			if (!Wanted.IsEmpty())
			{
				ImGui::SetNextItemOpen(true);
			}
			ImGui::PushStyleColor(ImGuiCol_Text, Changed > 0 ? ColonyHud::Ember() : ColonyHud::TextMain());
			bPageOpen = ImGui::TreeNode(TCHAR_TO_UTF8(*Head));
			ImGui::PopStyleColor();
			if (bPageOpen && Changed > 0)
			{
				if (ImGui::SmallButton("All of these back to normal"))
				{
					ResetPage(Group, Page);
				}
			}
		}
		if (bPageOpen)
		{
			DrawKnob(Knob, Sim->abilityTuning().value(Knob.key, Knob.usual), Scale);
			++Stats.Rows;
		}
	}
	ClosePage();
}

void UAbilityTuningSubsystem::DrawKnob(const colony::AbilityKnob& Knob, float Value, float Scale)
{
	ImGui::PushID(Knob.key.c_str());
	const bool bChanged = std::any_of(Set.begin(), Set.end(), [&Knob](const colony::AbilityTune& Each) { return Each.key == Knob.key; });
	ImGui::AlignTextToFramePadding();
	ImGui::PushStyleColor(ImGuiCol_Text, bChanged ? ColonyHud::Ember() : ColonyHud::TextMain());
	ImGui::TextUnformatted(Knob.label.c_str());
	ImGui::PopStyleColor();
	if (!Knob.help.empty())
	{
		ColonyHud::Tip(UTF8_TO_TCHAR(Knob.help.c_str()));
	}
	ImGui::SameLine(300.0f * Scale);
	if (Knob.onOff)
	{
		bool bOn = Value > 0.5f;
		if (ImGui::Checkbox("##value", &bOn))
		{
			SetKnob(Knob.key, bOn ? 1.0f : 0.0f);
		}
	}
	else
	{
		DrawKnobSlider(Knob, Value, Scale);
	}
	if (bChanged)
	{
		ImGui::SameLine();
		if (ImGui::SmallButton("Normal"))
		{
			Reset(Knob.key);
		}
	}
	ImGui::PopID();
}

void UAbilityTuningSubsystem::DrawKnobSlider(const colony::AbilityKnob& Knob, float Value, float Scale)
{
	float Now = DragKey == Knob.key ? DragValue : Value;
	ImGui::SetNextItemWidth(130.0f * Scale);
	const FTCHARToUTF8 Format(*AtunFormat(Knob));
	if (ImGui::SliderFloat("##value", &Now, Knob.low, Knob.high, Format.Get(), ImGuiSliderFlags_AlwaysClamp))
	{
		DragKey = Knob.key;
		DragValue = Now;
	}
	if (ImGui::IsItemHovered())
	{
		ColonyHud::Tip(FString::Printf(TEXT("Normally %s."), *FString::SanitizeFloat(Knob.usual)));
	}
	// Sent once, when the slider is let go; the sim rounds it to the number's own steps.
	if (ImGui::IsItemDeactivatedAfterEdit() && DragKey == Knob.key)
	{
		DragKey.clear();
		SetKnob(Knob.key, DragValue);
	}
	// Or typed; it counts with Enter or a click elsewhere.
	ImGui::SameLine();
	ImGui::SetNextItemWidth(70.0f * Scale);
	float Typed = DragKey == Knob.key ? DragValue : Value;
	if (ImGui::InputFloat("##typed", &Typed, 0.0f, 0.0f, "%g"))
	{
		DragKey = Knob.key;
		DragValue = Typed;
	}
	if (ImGui::IsItemHovered())
	{
		ColonyHud::Tip(FString::Printf(TEXT("Type a number from %s to %s."), *FString::SanitizeFloat(Knob.low), *FString::SanitizeFloat(Knob.high)));
	}
	if (ImGui::IsItemDeactivatedAfterEdit() && DragKey == Knob.key)
	{
		DragKey.clear();
		SetKnob(Knob.key, DragValue);
	}
}
