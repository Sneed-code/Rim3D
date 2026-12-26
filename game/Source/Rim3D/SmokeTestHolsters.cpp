// Smoke test `holsters` (sneed 2026-11-30: "randomly after doing a task guns just do this", the rifle through the head):
// eight colonists of the corner body types, each carrying a set of weapons, none drafted, so every weapon rides on the
// body (WeaponHolster). Checks every frame that each weapon sits at its holster, long ones on the back and one-handers on
// the hips, a second long one crossed over the first and a second one-hander on the left hip, and that none comes near
// the head or the neck. Pictures from behind and from each side of every colonist, then a few seconds of them going about
// their work with the same checks.
#include "SmokeTest.h"

#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include "HoldDraw.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "WeaponDrawSubsystem.h"
#include "WeaponHolster.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

namespace
{
	const FVector HolstersSmokeOrigin(-1800000.0, 600000.0, 0.0);

	struct FHolstersSmokeKit
	{
		bool bFemale;
		float Stature;
		float Weight;
		const char* Weapons[3];
		const char* Armour;  // worn over the sim's clothes, or null
		const TCHAR* Label;
	};
	const FHolstersSmokeKit HolstersSmokeKits[] = {
		{true, -1.0f, -1.0f, {"Gun_BoltActionRifle", "Gun_Revolver", "Melee_Gladius"}, nullptr, TEXT("woman, short, thin: rifle, revolver, gladius")},
		{true, 0.0f, 0.0f, {"Gun_AssaultRifle", "Gun_Autopistol", "Melee_Knife"}, "Apparel_FlakVest", TEXT("woman, medium, flak vest: assault rifle, autopistol, knife")},
		{true, 1.0f, 1.0f, {"Gun_LMG", "Gun_Revolver", "Melee_Longsword"}, nullptr, TEXT("woman, tall, heavy: LMG and longsword crossed, revolver")},
		{true, -1.0f, 1.0f, {"Gun_RecurveBow", "Melee_Mace", nullptr}, nullptr, TEXT("woman, short, heavy: recurve bow, mace")},
		{false, -1.0f, -1.0f, {"Gun_SniperRifle", "Gun_MachinePistol", "Melee_Plasmasword"}, nullptr, TEXT("man, short, thin: sniper rifle, machine pistol, plasma sword")},
		{false, 0.0f, 0.0f, {"Gun_PumpShotgun", "Gun_Revolver", "Melee_Spear"}, nullptr, TEXT("man, medium: shotgun and spear crossed, revolver")},
		{false, 1.0f, 1.0f, {"Gun_Minigun", "Melee_Zeushammer", nullptr}, "Apparel_MarineArmor", TEXT("man, tall, heavy, marine armour: minigun, zeushammer")},
		{false, 0.0f, 1.0f, {"Gun_ChargeRifle", "Gun_Autopistol", "Melee_Monosword"}, nullptr, TEXT("man, medium, heavy: charge rifle and monosword crossed, autopistol")},
	};
	constexpr int32 HolstersSmokeCount = UE_ARRAY_COUNT(HolstersSmokeKits);
	// Colonists stand this many cells apart in a row along Y, facing +X.
	constexpr int32 HolstersSmokeSpacing = 3;

	// Nothing of a holstered weapon within this of the head bone or the neck (cm, at the 1.80 m man).
	constexpr float HolstersSmokeHeadClear = 12.0f;
	// No holstered weapon reaches further than this below the pelvis bone (cm, at the 1.80 m man): about the knee.
	constexpr float HolstersSmokeLowestCm = 52.0f;
	constexpr float HolstersSmokeNeckClear = 7.0f;

	struct FHolstersSmokeState
	{
		TArray<colony::Entity> Row;
		colony::CellPos Middle = colony::CellPos{48, 48, 0};
		TWeakObjectPtr<APointLight> Light;
		int32 Errors = 0;
		FString FirstError;
		int64 Frames = 0;
		int64 Checked = 0;
		TSet<colony::Entity> Drawing;
		TSet<colony::Entity> Stowing;
		bool bPutAway = false;
		double WorstDrawStep = 0.0;
		double WorstDrawShare = 0.0;  // of the way a weapon may go in one frame; over 1 is a jump
		TMap<colony::Entity, FVector> PreviousGrip;
		TMap<colony::Entity, float> LastReady;
		float LastDt = 0.0f;  // the pose seen now was drawn in the frame before, over that frame's length
		float ClosestHead = 1.0e9f;
		FString ClosestHeadWho;

		void Reset()
		{
			Errors = 0;
			FirstError.Reset();
			Frames = 0;
			Checked = 0;
			ClosestHead = 1.0e9f;
			ClosestHeadWho.Reset();
		}
		void Error(const FString& Message)
		{
			if (Errors++ == 0)
			{
				FirstError = Message;
			}
		}
	};

	void HolstersSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	float HolstersSmokeHeight(bool bFemale, float Stature)
	{
		const float Low = bFemale ? 0.88f : 0.95f;
		const float High = bFemale ? 0.97f : 1.05f;
		return (Low + High) * 0.5f + Stature * (High - Low) * 0.5f;
	}

	/** How far a point is from the weapon's mesh box (cm, world; 0 inside it). */
	float HolstersSmokeDistance(const UStaticMeshComponent& Weapon, const FVector& Point)
	{
		const UStaticMesh* Mesh = Weapon.GetStaticMesh();
		if (!Mesh)
		{
			return 1.0e9f;
		}
		const FTransform& World = Weapon.GetComponentTransform();
		const FVector Local = World.InverseTransformPosition(Point);
		const FBox Box = Mesh->GetBoundingBox();
		const FVector Nearest(FMath::Clamp(Local.X, Box.Min.X, Box.Max.X), FMath::Clamp(Local.Y, Box.Min.Y, Box.Max.Y), FMath::Clamp(Local.Z, Box.Min.Z, Box.Max.Z));
		return static_cast<float>(FVector::Dist(World.TransformPosition(Nearest), Point));
	}

	colony::Entity HolstersSmokeItemAt(const USimSubsystem& Bridge, const char* DefName, colony::CellPos Cell)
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
}

void USmokeTestSubsystem::BuildHolstersPhases()
{
	const TSharedRef<FHolstersSmokeState> State = MakeShared<FHolstersSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto PawnsOf = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto WeaponsOf = [this]() { return GetWorld()->GetSubsystem<UWeaponDrawSubsystem>(); };
	const auto SimOf = [=]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };

	// Every frame: each carried weapon at its holster, at the right place, clear of the head and neck.
	const auto CheckFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		UWeaponDrawSubsystem* W = WeaponsOf();
		if (!B || !Pawns || !W || PhaseTime < 1.5f)
		{
			return;
		}
		++State->Frames;
		const colony::DefDatabase* Defs = B->GetDefs().get();
		for (int32 Index = 0; Index < State->Row.Num(); ++Index)
		{
			const colony::Entity Thing = State->Row[Index];
			const colony::ThingView* View = B->GetCurrentSnapshot().find(Thing);
			const ASimPawnActor* Actor = Pawns->FindPawn(Thing);
			const USkeletalMeshComponent* Mesh = Actor ? HoldDraw::VisibleMesh(*Actor) : nullptr;
			if (!View || !Actor || !Mesh || View->downed || View->dead)
			{
				continue;
			}
			const float Scale = Actor->GetBodyScale();
			int32 Backs = 0;
			int32 Hips = 0;
			int32 PlacesSeen = 0;
			for (int32 Slot = 0; Slot < colony::kWeaponSlotCount; ++Slot)
			{
				if (!View->carried[Slot].valid())
				{
					continue;
				}
				const UStaticMeshComponent* Component = W->GetSlotComponent(Thing, Slot);
				FTransform Holster;
				int32 Place = -1;
				if (!Component || !W->GetHolster(Thing, Slot, Holster, Place))
				{
					State->Error(FString::Printf(TEXT("colonist %d slot %d: no holster from the body's bones"), Index, Slot));
					continue;
				}
				const bool bInHands = View->weapon.valid() && View->weapon == View->carried[Slot] && W->GetReady(Thing) > 0.01f;
				if (bInHands)
				{
					continue;
				}
				++State->Checked;
				const FString Name = Defs ? FString(UTF8_TO_TCHAR(Defs->get(View->carried[Slot]).defName().c_str())) : FString::FromInt(Slot);
				const float Off = static_cast<float>(FVector::Dist(Component->GetComponentLocation(), Holster.GetLocation()));
				if (W->GetReady(Thing) < 0.001f && Off > 2.0f)
				{
					State->Error(FString::Printf(TEXT("colonist %d %s: %.1f cm from its holster"), Index, *Name, Off));
				}
				const bool bBack = Place == static_cast<int32>(WeaponHolster::EPlace::Back) || Place == static_cast<int32>(WeaponHolster::EPlace::BackCross);
				Backs += bBack ? 1 : 0;
				Hips += bBack ? 0 : 1;
				if (PlacesSeen & (1 << Place))
				{
					State->Error(FString::Printf(TEXT("colonist %d %s: two weapons at place %d"), Index, *Name, Place));
				}
				PlacesSeen |= 1 << Place;
				// Clear of the head and neck (the screenshot's rifle ran through the face).
				const float Head = HolstersSmokeDistance(*Component, Mesh->GetBoneLocation(TEXT("head")));
				const float Neck = Mesh->GetBoneIndex(TEXT("neck_01")) != INDEX_NONE ? HolstersSmokeDistance(*Component, Mesh->GetBoneLocation(TEXT("neck_01"))) : 1.0e9f;
				if (Head < State->ClosestHead)
				{
					State->ClosestHead = Head;
					State->ClosestHeadWho = FString::Printf(TEXT("colonist %d %s"), Index, *Name);
				}
				if (Head < HolstersSmokeHeadClear * Scale || Neck < HolstersSmokeNeckClear * Scale)
				{
					State->Error(FString::Printf(TEXT("colonist %d %s: %.1f cm from the head bone, %.1f from the neck"), Index, *Name, Head, Neck));
				}
				// Clear of the ground: nothing hangs further below the pelvis than about the knee (a plasma sword on the hip
				// hung past the knee into the ground).
				const double Lowest = Mesh->GetBoneLocation(TEXT("pelvis")).Z - Component->Bounds.GetBox().Min.Z;
				if (W->GetReady(Thing) < 0.001f && Lowest > HolstersSmokeLowestCm * Scale)
				{
					State->Error(FString::Printf(TEXT("colonist %d %s: hangs %.0f cm below the pelvis"), Index, *Name, Lowest));
				}
			}
			// Long weapons on the back, one-handers on the hips, as the kit says.
			int32 WantBacks = 0;
			int32 WantHips = 0;
			for (const char* Def : HolstersSmokeKits[FMath::Min(Index, HolstersSmokeCount - 1)].Weapons)
			{
				if (!Def)
				{
					continue;
				}
				const FString Name = UTF8_TO_TCHAR(Def);
				const bool bLong = Name.Contains(TEXT("Rifle")) || Name.Contains(TEXT("LMG")) || Name.Contains(TEXT("Minigun")) || Name.Contains(TEXT("Shotgun")) ||
					Name.Contains(TEXT("Bow")) || Name.Contains(TEXT("Longsword")) || Name.Contains(TEXT("Monosword")) || Name.Contains(TEXT("Spear")) ||
					Name.Contains(TEXT("Zeushammer"));  // two-handed in its def: the game carries it on the back
				(bLong ? WantBacks : WantHips) += 1;
			}
			const bool bAllHolstered = W->GetReady(Thing) < 0.01f;
			if (bAllHolstered && (Backs != WantBacks || Hips != WantHips))
			{
				State->Error(FString::Printf(TEXT("colonist %d: %d on the back and %d on the hips, expected %d and %d"), Index, Backs, Hips, WantBacks, WantHips));
			}
		}
	};
	const auto VerifyFrames = [=, this](const TCHAR* Phase)
	{
		Notes.Add(FString::Printf(TEXT("%s: %lld frames, %lld holstered weapons checked; nearest to a head: %.1f cm (%s)"), Phase, State->Frames, State->Checked,
			State->ClosestHead, *State->ClosestHeadWho));
		PhaseNumbers.Add(TEXT("closestHeadCm"), State->ClosestHead);
		if (State->Frames < 5 || State->Checked < 10)
		{
			Fail(FString::Printf(TEXT("%s: too little checked (%lld frames, %lld weapons)"), Phase, State->Frames, State->Checked));
		}
		if (State->Errors > 0)
		{
			Fail(FString::Printf(TEXT("%s: %d problems; the first: %s"), Phase, State->Errors, *State->FirstError));
		}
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
			Light->PointLightComponent->SetAttenuationRadius(1000.0f);
		}
	};
	// Looks at one colonist from Yaw degrees round it (0 the front, 90 its right, 180 the back), at its chest.
	const auto LookAt = [=, this](int32 Index, float Yaw, float Distance)
	{
		USimPawnSubsystem* Pawns = PawnsOf();
		const ASimPawnActor* Actor = Pawns && State->Row.IsValidIndex(Index) ? Pawns->FindPawn(State->Row[Index]) : nullptr;
		if (!Actor)
		{
			return;
		}
		const FVector Target = Actor->GetActorLocation() + FVector(0.0, 0.0, 105.0 * Actor->GetBodyScale());
		const FVector Dir = Actor->GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(Yaw, FVector::UpVector);
		const FVector From = Target + Dir * Distance + FVector(0.0, 0.0, 25.0);
		ViewFrom(From, (Target - From).Rotation());
		Lamp(From + FVector(0.0, 0.0, 80.0), 60000.0f);
	};

	// 1. The colonists, dressed by the sim, armour on two, weapons carried, nobody drafted.
	FPhase Setup;
	Setup.Name = TEXT("holsters_row");
	Setup.WarmupSeconds = 8.0f;  // grooms bind on first use
	Setup.MeasureSeconds = 2.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		if (!B || !Pawns)
		{
			Fail(TEXT("USimSubsystem or USimPawnSubsystem did not start"));
			return;
		}
		HolstersSmokeSet(TEXT("Pawns.MetaHumans"), 1.0f);
		HolstersSmokeSet(TEXT("Sky.Hour"), 10.0f);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			PC->ConsoleCommand(TEXT("r.SetRes 1920x1080w"));
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		B->SetWorldOrigin(HolstersSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		const int32 FirstY = State->Middle.y - HolstersSmokeCount * HolstersSmokeSpacing / 2;
		for (int32 i = 0; i < HolstersSmokeCount; ++i)
		{
			const colony::CellPos Cell{State->Middle.x, FirstY + i * HolstersSmokeSpacing, 0};
			B->Submit(colony::SpawnThingCommand{"Human", Cell});
			for (int32 w = 0; w < 3; ++w)
			{
				if (const char* Def = HolstersSmokeKits[i].Weapons[w])
				{
					B->Submit(colony::SpawnThingCommand{Def, colony::CellPos{Cell.x - 2 - w, Cell.y, 0}, 1});
				}
			}
			if (HolstersSmokeKits[i].Armour)
			{
				B->Submit(colony::SpawnThingCommand{HolstersSmokeKits[i].Armour, colony::CellPos{Cell.x - 6, Cell.y, 0}, 1});
			}
		}
		// Clear ground round the row.
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category != colony::ThingCategory::Pawn && View.category != colony::ThingCategory::Item && FMath::Abs(View.x - State->Middle.x) < 26.0f &&
				FMath::Abs(View.y - State->Middle.y) < 26.0f)
			{
				B->Submit(colony::DestroyThingCommand{View.id});
			}
		}
		if (colony::Sim* Sim = SimOf())
		{
			for (int32 x = State->Middle.x - 26; x <= State->Middle.x + 26; ++x)
			{
				for (int32 y = State->Middle.y - 26; y <= State->Middle.y + 26; ++y)
				{
					Sim->plants().remove(colony::CellPos{x, y, 0});
				}
			}
		}
		B->StepOnce();
		const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
		const colony::DefDatabase* Defs = B->GetDefs().get();
		for (int32 i = 0; i < HolstersSmokeCount; ++i)
		{
			const colony::CellPos Cell{State->Middle.x, FirstY + i * HolstersSmokeSpacing, 0};
			const colony::ThingView* Found = nullptr;
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (View.category == colony::ThingCategory::Pawn && View.lifeStage < 0 && FMath::FloorToInt32(View.x) == Cell.x && FMath::FloorToInt32(View.y) == Cell.y)
				{
					Found = &View;
				}
			}
			if (!Found)
			{
				Fail(FString::Printf(TEXT("colonist %d was not made"), i));
				continue;
			}
			const FHolstersSmokeKit& Kit = HolstersSmokeKits[i];
			FSimPawnLooks Looks = Found->looks >= 0 ? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(Found->looks)], Defs) : FSimPawnLooks();
			if (Looks.bFemale != Kit.bFemale)
			{
				Looks.bFemale = Kit.bFemale;
				Looks.HairStyle = Kit.bFemale ? TEXT("Ponytail") : TEXT("Short");
				Looks.Beard = Kit.bFemale ? TEXT("None") : Looks.Beard;
			}
			Looks.Stature = Kit.Stature;
			Looks.Weight = Kit.Weight;
			Looks.Height = HolstersSmokeHeight(Kit.bFemale, Kit.Stature);
			Looks.HornLength = 0.0f;
			Pawns->SetLooksOverride(Found->id, Looks);
			State->Row.Add(Found->id);
			for (int32 w = 0; w < 3; ++w)
			{
				if (const char* Def = Kit.Weapons[w])
				{
					const colony::Entity Item = HolstersSmokeItemAt(*B, Def, colony::CellPos{Cell.x - 2 - w, Cell.y, 0});
					if (Item == colony::kNoEntity)
					{
						Fail(FString::Printf(TEXT("colonist %d: no %s was made to carry"), i, UTF8_TO_TCHAR(Def)));
						continue;
					}
					B->Submit(colony::CarryWeaponCommand{Found->id, Item});
				}
			}
			if (Kit.Armour)
			{
				const colony::Entity Item = HolstersSmokeItemAt(*B, Kit.Armour, colony::CellPos{Cell.x - 6, Cell.y, 0});
				std::string Error;
				colony::Sim* Sim = SimOf();
				if (Item == colony::kNoEntity || !Sim || !Sim->apparel().putOn(Found->id, Item, Error))
				{
					Fail(FString::Printf(TEXT("colonist %d: could not put on %s (%s)"), i, UTF8_TO_TCHAR(Kit.Armour), UTF8_TO_TCHAR(Error.c_str())));
				}
			}
			Notes.Add(FString::Printf(TEXT("  colonist %d: %s, height %.2f"), i, Kit.Label, Looks.Height));
		}
		B->StepOnce();
		B->StepOnce();
		// The whole row from behind and above.
		const FVector Mid = B->SimToWorld(State->Middle.x + 0.5f, State->Middle.y + 0.5f, 0);
		const FVector From = Mid + FVector(-900.0, 0.0, 380.0);
		ViewFrom(From, (Mid + FVector(0.0, 0.0, 100.0) - From).Rotation());
		Lamp(From + FVector(200.0, 0.0, 100.0), 200000.0f);
		State->Reset();
	};
	Setup.OnFrame = CheckFrame;
	Setup.Verify = [=, this]()
	{
		const USimSubsystem* B = Bridge();
		for (int32 i = 0; B && i < State->Row.Num(); ++i)
		{
			const colony::ThingView* View = B->GetCurrentSnapshot().find(State->Row[i]);
			int32 Carried = 0;
			int32 Want = 0;
			for (int32 s = 0; View && s < colony::kWeaponSlotCount; ++s)
			{
				Carried += View->carried[s].valid() ? 1 : 0;
			}
			for (const char* Def : HolstersSmokeKits[i].Weapons)
			{
				Want += Def ? 1 : 0;
			}
			if (Carried != Want)
			{
				Fail(FString::Printf(TEXT("colonist %d carries %d weapons, wanted %d"), i, Carried, Want));
			}
		}
		VerifyFrames(TEXT("holsters_row"));
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Each colonist from behind, its right and its left (the pictures sneed looks at).
	const TCHAR* const Views[] = {TEXT("back"), TEXT("right"), TEXT("left")};
	const float Yaws[] = {180.0f, 90.0f, -90.0f};
	for (int32 i = 0; i < HolstersSmokeCount; ++i)
	{
		for (int32 v = 0; v < 3; ++v)
		{
			FPhase Look;
			Look.Name = FString::Printf(TEXT("holsters_%d_%s"), i, Views[v]);
			Look.WarmupSeconds = 0.6f;
			Look.MeasureSeconds = 0.6f;
			const float Yaw = Yaws[v];
			const FString Name = Look.Name;
			Look.Setup = [=]()
			{
				State->Reset();
				LookAt(i, Yaw, 230.0f);
			};
			Look.OnFrame = [=]()
			{
				LookAt(i, Yaw, 230.0f);
			};
			Look.Verify = [=, this]()
			{
				if (State->Errors > 0)
				{
					Fail(FString::Printf(TEXT("%s: %d problems; the first: %s"), *Name, State->Errors, *State->FirstError));
				}
			};
			Phases.Add(MoveTemp(Look));
		}
	}

	// 3. Draw and put away the weapon in each pawn's first slot. The pictures above only see the endpoints.
	FPhase Draw;
	Draw.Name = TEXT("holsters_draw");
	Draw.WarmupSeconds = 0.0f;
	Draw.MeasureSeconds = 3.0f;
	Draw.Setup = [=]()
	{
		State->Reset();
		if (USimSubsystem* B = Bridge())
		{
			B->SetSpeed(1);
			for (const colony::Entity Thing : State->Row)
			{
				B->Submit(colony::DraftCommand{Thing, true});
			}
		}
	};
	Draw.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const USimPawnSubsystem* Pawns = PawnsOf();
		const UWeaponDrawSubsystem* W = WeaponsOf();
		if (!B || !Pawns || !W)
		{
			return;
		}
		const float Dt = GetWorld()->GetDeltaSeconds();
		const bool bRelease = !State->bPutAway && PhaseTime > 1.5f;
		for (const colony::Entity Thing : State->Row)
		{
			if (bRelease)
			{
				B->Submit(colony::DraftCommand{Thing, false});
			}
			const ASimPawnActor* Actor = Pawns->FindPawn(Thing);
			const UStaticMeshComponent* Component = W->GetSlotComponent(Thing, static_cast<int32>(colony::WeaponSlot::Primary));
			if (!Actor || !Component)
			{
				continue;
			}
			const float Ready = W->GetReady(Thing);
			// On the way there; or there all at once in a frame longer than the whole move can be seen in (a busy PC).
			const float* const Was = State->LastReady.Find(Thing);
			const bool bWithinFrame = Was && Dt > 0.1f && FMath::Abs(Ready - *Was) >= 0.9f;
			State->LastReady.Add(Thing, Ready);
			if ((Ready > 0.05f && Ready < 0.95f) || bWithinFrame)
			{
				(State->bPutAway ? State->Stowing : State->Drawing).Add(Thing);
			}
			const FVector Local = Actor->GetActorTransform().InverseTransformPosition(Component->GetComponentLocation());
			if (const FVector* Previous = State->PreviousGrip.Find(Thing))
			{
				const double Travel = FVector::Dist(*Previous, Local);
				State->WorstDrawStep = FMath::Max(State->WorstDrawStep, Travel);
				// Written down only until it has passed once on the PC: docs/setup/record-only-checks.md.
				State->WorstDrawShare = FMath::Max(State->WorstDrawShare, Travel / (15.0 + 650.0 * FMath::Max(Dt, State->LastDt)));
			}
			State->PreviousGrip.Add(Thing, Local);
		}
		State->LastDt = Dt;
		State->bPutAway = State->bPutAway || bRelease;
	};
	Draw.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("drawn"), State->Drawing.Num());
		PhaseNumbers.Add(TEXT("stowed"), State->Stowing.Num());
		PhaseNumbers.Add(TEXT("largest_draw_step_cm"), State->WorstDrawStep);
		PhaseNumbers.Add(TEXT("draw_jump_share"), State->WorstDrawShare);
		if (State->WorstDrawShare > 1.0)
		{
			Notes.Add(FString::Printf(TEXT("DRAW JUMP CHECK (advisory): a weapon went %.2f times as far in one frame as it may"), State->WorstDrawShare));
		}
		if (State->Drawing.Num() != HolstersSmokeCount || State->Stowing.Num() != HolstersSmokeCount || State->Errors > 0)
		{
			Fail(FString::Printf(TEXT("holsters_draw: %d draws and %d returns, %s"), State->Drawing.Num(), State->Stowing.Num(), *State->FirstError));
		}
	};
	Phases.Add(MoveTemp(Draw));

	// 4. Going about their work at normal speed: weapons stay on the body, wherever the bodies bend.
	FPhase Work;
	Work.Name = TEXT("holsters_working");
	Work.WarmupSeconds = 1.0f;
	Work.MeasureSeconds = 8.0f;
	Work.Setup = [=, this]()
	{
		if (USimSubsystem* B = Bridge())
		{
			B->SetSpeed(1);
		}
		State->Reset();
		if (const USimSubsystem* B = Bridge())
		{
			const FVector Mid = B->SimToWorld(State->Middle.x + 0.5f, State->Middle.y + 0.5f, 0);
			const FVector From = Mid + FVector(-1300.0, 300.0, 700.0);
			ViewFrom(From, (Mid + FVector(0.0, 0.0, 100.0) - From).Rotation());
		}
	};
	Work.OnFrame = CheckFrame;
	Work.Verify = [=, this]()
	{
		VerifyFrames(TEXT("holsters_working"));
		if (USimSubsystem* B = Bridge())
		{
			B->SetSpeed(0);
		}
	};
	Phases.Add(MoveTemp(Work));
}
