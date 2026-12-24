// Smoke test `suits` (docs/design/suit-body.md): the Concord's suits worn by eight people, with their own weapons in hand.
// Checks that every suit is drawn from its own models, that a bulky one makes its wearer larger but never too tall for a
// door, that both hands still reach the weapon's grips, that one of them walks through a door, and that a suit taken off
// gives the body back exactly. Pictures of the row, and of everyone from the front and from behind.
#include "SmokeTest.h"

#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include "CreatorPeople.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	const FVector SuitsSmokeOrigin(-1900000.0, 700000.0, 0.0);

	struct FSuitsSmokeKit
	{
		bool bFemale;
		float Height;
		const char* Armour;  // null: nobody's suit, for the height beside it
		const char* Helmet;
		const char* Weapon;
	};
	const FSuitsSmokeKit SuitsSmokeKits[] = {
		{false, 1.0f, nullptr, nullptr, "Gun_AssaultRifle"},
		{false, 1.0f, "Apparel_ConcordGuardArmor", "Apparel_ConcordGuardHelmet", "Gun_ConcordCarbine"},
		{true, 0.93f, "Apparel_ConcordGuardArmor", "Apparel_ConcordGuardHelmet", "Gun_ConcordCarbine"},
		{false, 1.0f, "Apparel_ConcordTrooperArmor", "Apparel_ConcordTrooperHelmet", "Gun_ConcordCarbine"},
		{false, 1.0f, "Apparel_ConcordGunnerArmor", "Apparel_ConcordGunnerHelmet", "Gun_ConcordMachineGun"},
		{false, 1.0f, "Apparel_ConcordBreakerArmor", "Apparel_ConcordBreakerHelmet", "Gun_ConcordPlasmaGun"},
		{false, 1.05f, "Apparel_ConcordAssaultArmor", "Apparel_ConcordAssaultHelmet", "Gun_ConcordShotgun"},
		{false, 1.05f, "Apparel_ConcordCataphractArmor", "Apparel_ConcordCataphractHelmet", "Gun_ConcordRotaryCannon"},
	};
	constexpr int32 SuitsSmokeCount = UE_ARRAY_COUNT(SuitsSmokeKits);
	constexpr int32 SuitsSmokeSpacing = 3;
	// Nothing of a standing body above this (cm): the door's clear height, less a little (LooksRules.suitTallest is 216).
	constexpr float SuitsSmokeTallestCm = 222.0f;
	// How far a palm may stay from its grip (cm).
	constexpr float SuitsSmokeHandCm = 4.0f;

	struct FSuitsSmokeState
	{
		TArray<colony::Entity> Row;
		TArray<colony::Entity> Armours;
		colony::CellPos Middle = colony::CellPos{48, 48, 0};
		TWeakObjectPtr<APointLight> Light;
		TMap<int32, float> ShortBy;
		TMap<int32, float> Tallest;
		int32 Frames = 0;
		bool bThroughDoor = false;
	};

	void SuitsSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	colony::Entity SuitsSmokeItemAt(const USimSubsystem& Bridge, const char* DefName, colony::CellPos Cell)
	{
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Item && View.def.valid() && Bridge.GetDefs()->get(View.def).defName() == DefName &&
				FMath::FloorToInt32(View.x) == Cell.x && FMath::FloorToInt32(View.y) == Cell.y)
			{
				return View.id;
			}
		}
		return colony::kNoEntity;
	}

	/** How many of the suit pieces a body wears are drawn from the suits' own models. */
	int32 SuitsSmokePieces(const ASimPawnActor& Actor)
	{
		TArray<USkeletalMeshComponent*> Components;
		Actor.GetComponents(Components);
		int32 Count = 0;
		for (const USkeletalMeshComponent* Component : Components)
		{
			const USkeletalMesh* Mesh = Component ? Component->GetSkeletalMeshAsset() : nullptr;
			Count += Mesh && Mesh->GetName().StartsWith(TEXT("SK_Suit_")) ? 1 : 0;
		}
		return Count;
	}
}

void USmokeTestSubsystem::BuildSuitsPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FSuitsSmokeState> State = MakeShared<FSuitsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto ActorOf = [=, this](int32 Index) -> const ASimPawnActor*
	{
		USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		return Pawns && State->Row.IsValidIndex(Index) ? Pawns->FindPawn(State->Row[Index]) : nullptr;
	};
	const auto Lamp = [=, this](const FVector& At, float Intensity)
	{
		if (!State->Light.IsValid())
		{
			State->Light = GetWorld()->SpawnActor<APointLight>(At, FRotator::ZeroRotator, FActorSpawnParameters());
			Spawned.Add(State->Light.Get());
		}
		if (APointLight* Light = State->Light.Get())
		{
			Light->PointLightComponent->SetMobility(EComponentMobility::Movable);
			Light->SetActorLocation(At);
			Light->PointLightComponent->SetIntensity(Intensity);
			Light->PointLightComponent->SetAttenuationRadius(1200.0f);
		}
	};
	const auto LookAt = [=, this](int32 Index, float Yaw, float Distance)
	{
		const ASimPawnActor* Actor = ActorOf(Index);
		if (!Actor)
		{
			return;
		}
		const FVector Target = Actor->GetActorLocation() + FVector(0.0, 0.0, 100.0 * Actor->GetBodyScale());
		const FVector Dir = Actor->GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(Yaw, FVector::UpVector);
		const FVector From = Target + Dir * Distance + FVector(0.0, 0.0, 35.0);
		ViewFrom(From, (Target - From).Rotation());
		Lamp(From + FVector(0.0, 0.0, 100.0), 70000.0f);
	};
	// Every frame, once the suits have grown in: the hands on the grips and the height of the head.
	const auto Measure = [=, this]()
	{
		if (PhaseTime < 2.0f)
		{
			return;
		}
		++State->Frames;
		for (int32 Index = 0; Index < State->Row.Num(); ++Index)
		{
			const ASimPawnActor* Actor = ActorOf(Index);
			const USkeletalMeshComponent* Mesh = Actor ? HoldDraw::VisibleMesh(*Actor) : nullptr;
			const UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
			if (!Anim)
			{
				continue;
			}
			for (const bool bRight : {true, false})
			{
				colony::arm::ArmAngles Angles;
				float Short = 0.0f;
				if (Anim->GetSolvedArm(bRight, Angles, Short))
				{
					float& Worst = State->ShortBy.FindOrAdd(Index);
					Worst = FMath::Max(Worst, Short);
				}
			}
			// The head bone sits about 16 cm under the crown on a 1.80 m man.
			const float Top = static_cast<float>(Mesh->GetBoneLocation(TEXT("head")).Z - Actor->GetActorLocation().Z) + 16.0f * Actor->GetBodyScale();
			float& Highest = State->Tallest.FindOrAdd(Index);
			Highest = FMath::Max(Highest, Top);
		}
	};

	// 1. The row: dressed, armed and at the ready.
	FPhase Setup;
	Setup.Name = TEXT("suits_row");
	Setup.WarmupSeconds = 8.0f;
	Setup.MeasureSeconds = 3.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		if (!B || !Pawns)
		{
			Fail(TEXT("USimSubsystem or USimPawnSubsystem did not start"));
			return;
		}
		SuitsSmokeSet(TEXT("Sky.Hour"), 10.0f);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			PC->ConsoleCommand(TEXT("r.SetRes 1920x1080w"));
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		B->SetWorldOrigin(SuitsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		const int32 X = State->Middle.x;
		const int32 FirstY = State->Middle.y - SuitsSmokeCount * SuitsSmokeSpacing / 2;
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (FMath::Abs(View.x - X) < 26.0f && FMath::Abs(View.y - State->Middle.y) < 26.0f)
			{
				B->Submit(colony::DestroyThingCommand{View.id});
			}
		}
		if (colony::Sim* Sim = SimOf())
		{
			for (int32 x = X - 26; x <= X + 26; ++x)
			{
				for (int32 y = State->Middle.y - 26; y <= State->Middle.y + 26; ++y)
				{
					Sim->plants().remove(colony::CellPos{x, y, 0});
				}
			}
		}
		B->StepOnce();
		for (int32 i = 0; i < SuitsSmokeCount; ++i)
		{
			const FSuitsSmokeKit& Kit = SuitsSmokeKits[i];
			const int32 Y = FirstY + i * SuitsSmokeSpacing;
			B->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{X, Y, 0}});
			B->Submit(colony::SpawnThingCommand{Kit.Weapon, colony::CellPos{X - 3, Y, 0}, 1});
			if (Kit.Armour)
			{
				B->Submit(colony::SpawnThingCommand{Kit.Armour, colony::CellPos{X - 4, Y, 0}, 1});
				B->Submit(colony::SpawnThingCommand{Kit.Helmet, colony::CellPos{X - 5, Y, 0}, 1});
			}
		}
		// A wall with a door in it, ahead of the last one in the row.
		const int32 LastY = FirstY + (SuitsSmokeCount - 1) * SuitsSmokeSpacing;
		for (int32 y = LastY - 3; y <= LastY + 3; ++y)
		{
			B->Submit(colony::SpawnThingCommand{y == LastY ? "Door" : "Wall", colony::CellPos{X + 5, y, 0}, 1, colony::Rot4::East});
		}
		B->StepOnce();
		colony::Sim* Sim = SimOf();
		const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
		for (int32 i = 0; Sim && i < SuitsSmokeCount; ++i)
		{
			const FSuitsSmokeKit& Kit = SuitsSmokeKits[i];
			const int32 Y = FirstY + i * SuitsSmokeSpacing;
			const colony::ThingView* Found = nullptr;
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (View.category == colony::ThingCategory::Pawn && FMath::FloorToInt32(View.x) == X && FMath::FloorToInt32(View.y) == Y)
				{
					Found = &View;
				}
			}
			if (!Found)
			{
				Fail(FString::Printf(TEXT("person %d was not made"), i));
				continue;
			}
			FSimPawnLooks Looks = Found->looks >= 0 ? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(Found->looks)], B->GetDefs().get()) : FSimPawnLooks();
			Looks = CreatorPeople::DefaultLooks(Kit.bFemale, Looks);  // the creator's body: a suit is only drawn on that kind
			Looks.bFemale = Kit.bFemale;
			Looks.Height = Kit.Height;
			Looks.Stature = 0.0f;
			Looks.Weight = 0.0f;
			Looks.HornLength = 0.0f;
			Looks.Beard = TEXT("None");
			Pawns->SetLooksOverride(Found->id, Looks);
			State->Row.Add(Found->id);
			colony::Entity Armour = colony::kNoEntity;
			for (const char* Def : {Kit.Armour, Kit.Helmet})
			{
				if (!Def)
				{
					continue;
				}
				const colony::Entity Item = SuitsSmokeItemAt(*B, Def, colony::CellPos{Def == Kit.Armour ? X - 4 : X - 5, Y, 0});
				Armour = Def == Kit.Armour ? Item : Armour;
				std::string Error;
				if (Item == colony::kNoEntity || !Sim->apparel().putOn(Found->id, Item, Error))
				{
					Fail(FString::Printf(TEXT("person %d: could not put on %s (%s)"), i, UTF8_TO_TCHAR(Def), UTF8_TO_TCHAR(Error.c_str())));
				}
			}
			State->Armours.Add(Armour);
			std::string Error;
			const colony::Entity Gun = SuitsSmokeItemAt(*B, Kit.Weapon, colony::CellPos{X - 3, Y, 0});
			if (Gun == colony::kNoEntity || !Sim->combat().equip(Found->id, Gun, &Error))
			{
				Fail(FString::Printf(TEXT("person %d: could not take %s (%s)"), i, UTF8_TO_TCHAR(Kit.Weapon), UTF8_TO_TCHAR(Error.c_str())));
			}
			B->Submit(colony::DraftCommand{Found->id, true});
		}
		B->StepOnce();
		B->StepOnce();
		const FVector Mid = B->SimToWorld(X + 0.5f, State->Middle.y + 0.5f, 0);
		const FVector From = Mid + FVector(1150.0, 0.0, 230.0);
		ViewFrom(From, (Mid + FVector(0.0, 0.0, 95.0) - From).Rotation());
		Lamp(From + FVector(-300.0, 0.0, 250.0), 260000.0f);
	};
	Setup.OnFrame = Measure;
	Setup.Verify = [=, this]()
	{
		const USimSubsystem* B = Bridge();
		if (!B || State->Frames < 5)
		{
			Fail(FString::Printf(TEXT("suits_row: too little checked (%d frames)"), State->Frames));
			return;
		}
		for (int32 i = 0; i < State->Row.Num(); ++i)
		{
			const FSuitsSmokeKit& Kit = SuitsSmokeKits[i];
			const ASimPawnActor* Actor = ActorOf(i);
			if (!Actor)
			{
				Fail(FString::Printf(TEXT("person %d is not drawn"), i));
				continue;
			}
			size_t Pieces = 0;
			colony::SuitBody Suit;
			for (const char* Def : {Kit.Armour, Kit.Helmet})
			{
				if (Def)
				{
					const colony::Def& Worn = B->GetDefs()->get(B->GetDefs()->idOf("Things", Def));
					Pieces += Worn.count("visual.suit.meshes");
					Suit = Def == Kit.Armour ? colony::suitBodyOf(Worn) : Suit;
				}
			}
			const int32 Drawn = SuitsSmokePieces(*Actor);
			const float Want = Actor->GetOwnScale() * colony::suitScaleFor(*B->GetDefs(), Actor->GetOwnScale(), Suit, colony::SuitPlace::Standing);
			const float Short = State->ShortBy.FindRef(i);
			const float Top = State->Tallest.FindRef(i);
			Notes.Add(FString::Printf(TEXT("  person %d %s: %d suit pieces, scale %.3f (own %.3f), head at %.0f cm, hands within %.1f cm of the grips"), i,
				UTF8_TO_TCHAR(Kit.Armour ? Kit.Armour : "no suit"), Drawn, Actor->GetBodyScale(), Actor->GetOwnScale(), Top, Short));
			if (Drawn != static_cast<int32>(Pieces))
			{
				Fail(FString::Printf(TEXT("person %d: %d of %d suit pieces drawn (art step suit-art)"), i, Drawn, static_cast<int32>(Pieces)));
			}
			if (FMath::Abs(Actor->GetBodyScale() - Want) > 0.004f)
			{
				Fail(FString::Printf(TEXT("person %d: drawn at %.3f, wanted %.3f"), i, Actor->GetBodyScale(), Want));
			}
			if (Top > SuitsSmokeTallestCm)
			{
				Fail(FString::Printf(TEXT("person %d: %.0f cm tall, too tall for a door"), i, Top));
			}
			if (Short > SuitsSmokeHandCm)
			{
				Fail(FString::Printf(TEXT("person %d with %s: a hand stays %.1f cm short of its grip"), i, UTF8_TO_TCHAR(Kit.Weapon), Short));
			}
		}
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Everyone from the front and from behind.
	for (int32 i = 1; i < SuitsSmokeCount; ++i)
	{
		for (const bool bBack : {false, true})
		{
			FPhase Look;
			Look.Name = FString::Printf(TEXT("suits_%d_%s"), i, bBack ? TEXT("back") : TEXT("front"));
			Look.WarmupSeconds = 1.0f;
			Look.MeasureSeconds = 0.5f;
			const float Yaw = bBack ? 160.0f : 25.0f;
			Look.Setup = [=]() { LookAt(i, Yaw, 330.0f); };
			Look.OnFrame = [=]() { LookAt(i, Yaw, 330.0f); };
			Phases.Add(MoveTemp(Look));
		}
	}

	// 3. The largest walks through the door.
	FPhase Door;
	Door.Name = TEXT("suits_door");
	Door.WarmupSeconds = 1.0f;
	Door.MeasureSeconds = 10.0f;
	Door.ScreenshotAt = 3.0f;
	Door.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || State->Row.IsEmpty())
		{
			return;
		}
		const int32 LastY = State->Middle.y - SuitsSmokeCount * SuitsSmokeSpacing / 2 + (SuitsSmokeCount - 1) * SuitsSmokeSpacing;
		B->Submit(colony::MoveOrderCommand{State->Row.Last(), colony::CellPos{State->Middle.x + 9, LastY, 0}});
		B->SetSpeed(1);
		const FVector At = B->SimToWorld(State->Middle.x + 5.5f, LastY + 0.5f, 0);
		const FVector From = At + FVector(480.0, 170.0, 150.0);
		ViewFrom(From, (At + FVector(0.0, 0.0, 105.0) - From).Rotation());
		Lamp(From + FVector(0.0, 0.0, 120.0), 120000.0f);
	};
	Door.OnFrame = [=, this]()
	{
		const USimSubsystem* B = Bridge();
		const colony::ThingView* View = B && !State->Row.IsEmpty() ? B->GetCurrentSnapshot().find(State->Row.Last()) : nullptr;
		State->bThroughDoor |= View && View->x > static_cast<float>(State->Middle.x) + 7.0f;
	};
	Door.Verify = [=, this]()
	{
		if (!State->bThroughDoor)
		{
			Fail(TEXT("suits_door: the cataphract did not get through the door"));
		}
	};
	Phases.Add(MoveTemp(Door));

	// 4. The suit comes off: the body is its own again.
	FPhase Off;
	Off.Name = TEXT("suits_off");
	Off.WarmupSeconds = 1.0f;
	Off.MeasureSeconds = 3.0f;
	Off.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = SimOf();
		if (!B || !Sim || State->Row.IsEmpty() || State->Armours.Num() != State->Row.Num())
		{
			return;
		}
		B->SetSpeed(0);
		std::string Error;
		if (!Sim->apparel().takeOff(State->Row.Last(), State->Armours.Last(), Error))
		{
			Fail(FString::Printf(TEXT("suits_off: could not take the armour off (%s)"), UTF8_TO_TCHAR(Error.c_str())));
		}
		B->StepOnce();
		LookAt(State->Row.Num() - 1, 25.0f, 330.0f);
	};
	Off.Verify = [=, this]()
	{
		const ASimPawnActor* Actor = ActorOf(State->Row.Num() - 1);
		if (!Actor || Actor->GetSuitBody().changes() || FMath::Abs(Actor->GetBodyScale() - Actor->GetOwnScale()) > 0.0005f)
		{
			Fail(FString::Printf(TEXT("suits_off: the body did not go back to its own (scale %.3f, own %.3f)"), Actor ? Actor->GetBodyScale() : 0.0f, Actor ? Actor->GetOwnScale() : 0.0f));
		}
	};
	Phases.Add(MoveTemp(Off));
}
