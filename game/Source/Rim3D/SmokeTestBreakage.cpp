// Smoke test `breakage` (sneed 2026-12-11, docs/design/breakage.md): every pre-broken building model blown up beside a
// picture of it standing. Rows of four buildings stand on a flat noon map; each row gets a "before" phase (the standing
// row's picture) and an "after" phase (each building wrecked by a blast beside it, with frames as it comes apart and once
// the pieces lie still). Frames go to Saved/Smoke/breakage/. The list of models is the art step's own
// (game/Saved/Breakable/models.json, tools/breakage/list_models.py) plus the stuff walls' kits.
#include "SmokeTest.h"

#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

#include "BlastFxSubsystem.h"
#include "SimSubsystem.h"
#include "WreckSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector BreakSmokeOrigin(-700000.0, -500000.0, 0.0);
	constexpr int32 BreakSmokePerRow = 4;
	constexpr int32 BreakSmokeSpacing = 6;  // cells between the buildings of a row
	constexpr float BreakSmokeAfterSeconds = 7.0f;

	struct FBreakSmokeEntry
	{
		FString Def;
		FString Stuff;  // the kits' walls
	};

	struct FBreakSmokeState
	{
		TArray<colony::Entity> Row;
		int32 Expected = 0;     // with a pre-broken model or chunks of its own
		int32 OwnChunks = 0;    // of those, the kits whose models came with their chunks: these win over a pre-broken model
		int32 WrecksBefore = 0;
		int32 ChunksBefore = 0;
		int32 FxBefore = 0;
		int32 BreaksBefore = 0;
		int32 Frame = 0;
		float Age = 0.0f;
		bool bWrecked = false;
		TArray<FString> NoAsset;
	};

	void BreakSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	TArray<FBreakSmokeEntry> BreakSmokeList()
	{
		TArray<FBreakSmokeEntry> Out;
		// The stuff walls first: stone blocks, planks, steel sheet; and a wooden fence.
		Out.Add({TEXT("Wall"), TEXT("BlocksGranite")});
		Out.Add({TEXT("Wall"), TEXT("WoodLog")});
		Out.Add({TEXT("Wall"), TEXT("Steel")});
		Out.Add({TEXT("Fence"), TEXT("WoodLog")});
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const FString File = FPaths::ProjectSavedDir() / TEXT("Breakable/models.json");
		if (FFileHelper::LoadFileToString(Text, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
		{
			TSet<FString> Seen;
			for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("models")))
			{
				const TSharedPtr<FJsonObject> Model = Value->AsObject();
				FString Stuff;
				if (!Model.IsValid() || !Model->TryGetStringField(TEXT("def"), Text))
				{
					continue;
				}
				Model->TryGetStringField(TEXT("stuff"), Stuff);
				if (!Seen.Contains(Text + Stuff))
				{
					Seen.Add(Text + Stuff);
					Out.Add({Text, Stuff});
				}
			}
		}
		// A PR test has 10 minutes for the whole smoke: the walls plus an even spread of 36 models (about 10 rows),
		// unless -BreakageAll asks for every model (the Debug page / a full art check).
		if (!FParse::Param(FCommandLine::Get(), TEXT("BreakageAll")) && Out.Num() > 40)
		{
			TArray<FBreakSmokeEntry> Few;
			for (int32 I = 0; I < 4; ++I)
			{
				Few.Add(Out[I]);
			}
			const int32 Models = Out.Num() - 4;
			for (int32 K = 0; K < 36; ++K)
			{
				Few.Add(Out[4 + K * Models / 36]);
			}
			Out = MoveTemp(Few);
		}
		return Out;
	}
}

void USmokeTestSubsystem::BuildBreakagePhases()
{
	const TSharedRef<FBreakSmokeState> State = MakeShared<FBreakSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto Wrecks = [this]() { return GetWorld()->GetSubsystem<UWreckSubsystem>(); };
	const TArray<FBreakSmokeEntry> List = BreakSmokeList();
	if (List.Num() <= 4)
	{
		Notes.Add(TEXT("breakage: no game/Saved/Breakable/models.json (art step breakables): only the wall kits are tried"));
	}
	const int32 Rows = (List.Num() + BreakSmokePerRow - 1) / BreakSmokePerRow;
	// About ten seconds a row: give the whole list time.
	TimeoutSeconds = FMath::Max(TimeoutSeconds, 120.0 + 15.0 * Rows);
	const auto CellOf = [](int32 Slot) { return colony::CellPos{12 + Slot * BreakSmokeSpacing, 40, 0}; };

	// A flat noon map with nothing on it; the row's buildings spawned built (the kits' walls of their stuff).
	const auto StartRow = [=, this](int32 RowIndex) -> bool
	{
		USimSubsystem* B = Bridge();
		if (!B)
		{
			Fail(TEXT("USimSubsystem did not start"));
			return false;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 64;
		Options.bFlatMap = true;
		B->SetWorldOrigin(BreakSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return false;
		}
		BreakSmokeSet(TEXT("Sky.Hour"), 12.0f);
		BreakSmokeSet(TEXT("Sky.DayOfYear"), 22.5f);
		colony::Sim* Sim = SimOf();
		for (int32 Y = 0; Y < Options.MapSize; ++Y)
		{
			for (int32 X = 0; X < Options.MapSize; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (Sim->plants().has(C))
				{
					Sim->plants().remove(C);
				}
			}
		}
		State->Row.Reset();
		State->NoAsset.Reset();
		State->Expected = 0;
		State->OwnChunks = 0;
		UWreckSubsystem* W = Wrecks();
		for (int32 Slot = 0; Slot < BreakSmokePerRow; ++Slot)
		{
			const int32 Index = RowIndex * BreakSmokePerRow + Slot;
			if (!List.IsValidIndex(Index))
			{
				break;
			}
			const FBreakSmokeEntry& Entry = List[Index];
			const colony::Def* Def = Sim->defs().find("Things", TCHAR_TO_UTF8(*Entry.Def));
			if (Def && Def->flag("building.upperFloor", false))
			{
				// A roof or floor piece has no hit points: it comes down with what holds it, never shot to a wreck by itself.
				Notes.Add(FString::Printf(TEXT("breakage: %s is an upper floor, left out"), *Entry.Def));
				continue;
			}
			const colony::Entity Thing = Sim->things().spawn(TCHAR_TO_UTF8(*Entry.Def), CellOf(Slot), 1, colony::Rot4::South);
			if (Thing == colony::kNoEntity)
			{
				Notes.Add(FString::Printf(TEXT("breakage: could not spawn %s"), *Entry.Def));
				continue;
			}
			const colony::DefId Stuff = Entry.Stuff.IsEmpty() ? colony::DefId{} : Sim->defs().idOf("Things", TCHAR_TO_UTF8(*Entry.Stuff));
			if (Stuff.valid())
			{
				Sim->things().registry().emplace_or_replace<colony::BuiltOf>(Thing, colony::BuiltOf{Stuff});
			}
			FVector KitScale;
			if (W && W->FindBreakable(Sim->defs().idOf("Things", TCHAR_TO_UTF8(*Entry.Def)), Stuff, KitScale))
			{
				++State->Expected;
				State->OwnChunks += Def && Def->count("visual.chunkMeshes") > 0 ? 1 : 0;
			}
			else
			{
				State->NoAsset.Add(Entry.Def + (Entry.Stuff.IsEmpty() ? FString() : TEXT("/") + Entry.Stuff));
			}
			State->Row.Add(Thing);
		}
		B->SetSpeed(0);
		B->StepOnce();
		B->StepOnce();
		const FVector Mid = B->SimToWorld(static_cast<float>(CellOf(0).x + CellOf(BreakSmokePerRow - 1).x) * 0.5f + 0.5f, static_cast<float>(CellOf(0).y) + 0.5f, 0);
		const FVector From = Mid + FVector(0.0, -1500.0, 900.0);
		ViewFrom(From, (Mid + FVector(0.0, 0.0, 80.0) - From).Rotation());
		return true;
	};

	for (int32 RowIndex = 0; RowIndex < Rows; ++RowIndex)
	{
		const FString Tag = FString::Printf(TEXT("breakage_%02d"), RowIndex);
		FPhase Before;
		Before.Name = Tag + TEXT("_before");
		Before.WarmupSeconds = 2.0f;
		Before.MeasureSeconds = 0.5f;
		Before.ScreenshotAt = 0.1f;
		Before.Setup = [=, this]()
		{
			if (UWreckSubsystem* W = Wrecks())
			{
				W->ClearForTest();
			}
			if (UBlastFxSubsystem* BlastFx = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
			{
				BlastFx->ClearForTest();
			}
			StartRow(RowIndex);
		};
		Phases.Add(MoveTemp(Before));

		FPhase After;
		After.Name = Tag + TEXT("_after");
		After.WarmupSeconds = 0.0f;
		After.MeasureSeconds = BreakSmokeAfterSeconds;
		After.ScreenshotAt = BreakSmokeAfterSeconds - 0.3f;
		After.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = SimOf();
			UWreckSubsystem* W = Wrecks();
			if (!B || !Sim || !W)
			{
				return;
			}
			State->WrecksBefore = W->GetBreakWrecksMade();
			State->ChunksBefore = W->GetChunkWrecksMade();
			State->FxBefore = W->GetBreakFxPlayed();
			State->BreaksBefore = W->GetBreaksSeen();
			State->Frame = 0;
			State->Age = 0.0f;
			// Each building blown up by a blast a metre south-west of it, one after the other.
			for (const colony::Entity Thing : State->Row)
			{
				const colony::ThingView* View = B->GetCurrentSnapshot().find(Thing);
				if (!View)
				{
					continue;
				}
				W->NoteBlast(B->SimToWorld(View->x - 1.0f, View->y - 1.0f, 0) + FVector(0.0, 0.0, 30.0), 2.0f);
				Sim->combat().damageBuilding(Thing, 1000000);
				B->StepOnce();
			}
			B->StepOnce();
		};
		After.OnFrame = [=, this]()
		{
			State->Age += GetWorld()->GetDeltaSeconds();
			// Frames as it comes apart (0.15, 0.5, 1.2 s) and once it lies still.
			static const float FrameAt[] = {0.15f, 0.5f, 1.2f, 3.0f};
			if (State->Frame < static_cast<int32>(UE_ARRAY_COUNT(FrameAt)) && State->Age >= FrameAt[State->Frame])
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/breakage") / FString::Printf(TEXT("%s_t%d.png"), *Tag, State->Frame), false, false);
				++State->Frame;
			}
		};
		After.Verify = [=, this]()
		{
			const UWreckSubsystem* W = Wrecks();
			if (!W)
			{
				Fail(TEXT("breakage: no UWreckSubsystem"));
				return;
			}
			const int32 Chunked = W->GetChunkWrecksMade() - State->ChunksBefore;
			const int32 Broke = W->GetBreakWrecksMade() - State->WrecksBefore + Chunked;
			const int32 Effects = W->GetBreakFxPlayed() - State->FxBefore;
			const int32 Breaks = W->GetBreaksSeen() - State->BreaksBefore;
			FString Names;
			for (int32 Slot = 0; Slot < BreakSmokePerRow; ++Slot)
			{
				const int32 Index = RowIndex * BreakSmokePerRow + Slot;
				if (List.IsValidIndex(Index))
				{
					Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + List[Index].Def + (List[Index].Stuff.IsEmpty() ? FString() : TEXT("/") + List[Index].Stuff);
				}
			}
			Notes.Add(FString::Printf(TEXT("%s: %s: %d of %d broke as their pre-broken model, %d of them into their own chunks (%d breaks, %d dust/spark effects)%s%s"), *Tag, *Names, Broke, State->Expected, Chunked,
				Breaks, Effects, State->NoAsset.IsEmpty() ? TEXT("") : TEXT("; no pre-broken model: "), *FString::Join(State->NoAsset, TEXT(", "))));
			PhaseNumbers.Add(Tag + TEXT("_broke"), Broke);
			if (Broke < State->Expected)
			{
				Fail(FString::Printf(TEXT("%s: only %d of %d buildings with a pre-broken model broke as it (%s)"), *Tag, Broke, State->Expected, *Names));
			}
			if (State->Expected > State->OwnChunks && Breaks == 0)
			{
				Fail(FString::Printf(TEXT("%s: the pre-broken models never came apart (%s)"), *Tag, *Names));
			}
		};
		Phases.Add(MoveTemp(After));
	}
}
