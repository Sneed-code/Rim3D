#include "ConvoySubsystem.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "AircraftSubsystem.h"
#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FlyModeSubsystem.h"
#include "HandsOnSubsystem.h"
#include "KeyBindings.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "TradePanelSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Trains.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace
{
	const TCHAR* const ConvoyMeshes = TEXT("/Game/Rim3D/Generated/Buildings");
	// tools/wagon/wagon.py: the hubs of the wagon's wheels, metres in front of its middle and up.
	constexpr double ConvoyAxles[] = {0.92, -0.86};
	constexpr double ConvoyRadii[] = {0.43, 0.56};
	constexpr double ConvoyTrack = 0.77;
	constexpr double ConvoyFloor = 0.84;
	constexpr double ConvoyLoads[] = {0.62, -0.64};
	// The goods car: two rows along its floor.
	constexpr double ConvoyCarFloor = 1.20;
	constexpr double ConvoyCarRow = 0.67;
	constexpr double ConvoyCarStep = 1.32;
	constexpr int32 ConvoyCarRows = 16;
	// What the packs and the harness were made for (a horse): from the ground to its back, and half as wide as that is.
	constexpr double ConvoyPackHalf = 0.28;
	// The trailer (TOW_* in tools/wagon/wagon.py), metres: its axle is 0; the eye of its drawbar, and the truck's hook for it.
	constexpr double ConvoyTowFloor = 0.72;
	constexpr double ConvoyTowWheel = 0.355;
	constexpr double ConvoyTowTrack = 0.86;
	constexpr double ConvoyTowEye = 2.42;
	constexpr double ConvoyTowEyeUp = 0.50;
	constexpr double ConvoyTowHook = -2.60;
	constexpr double ConvoyTalkM = 7.0;
	constexpr double ConvoyUnloadM = 4.5;

	uint64 ConvoyKey(uint32 Visit, int32 Index)
	{
		return (static_cast<uint64>(Visit) << 8) | static_cast<uint64>(Index & 0xFF);
	}

	/** An even number from 0 to 1 that is always the same for the same load and place. */
	double ConvoyPick(uint32 Seed, int32 Place)
	{
		return static_cast<double>(HashCombine(GetTypeHash(Seed * 2654435761u), GetTypeHash(Place * 40503)) & 0xFFFFu) / 65536.0;
	}

	const colony::Def* ConvoyRulesDef(const colony::Sim& Sim)
	{
		return Sim.defs().find("Rules", "ConvoyRules");
	}

	const colony::ConvoyView* ConvoyIn(const colony::Snapshot& Snapshot, uint32 Visit)
	{
		for (const colony::ConvoyView& Convoy : Snapshot.convoys)
		{
			if (Convoy.visit == Visit)
			{
				return &Convoy;
			}
		}
		return nullptr;
	}

	FString ConvoyCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString ConvoyOwner(const colony::Sim& Sim, const colony::ConvoyView& Convoy)
	{
		const colony::Def* const Faction = Sim.defs().find("Factions", Convoy.faction);
		return ConvoyCapital(Faction ? Faction->label() : Convoy.faction);
	}
}

bool UConvoySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UConvoySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UConvoySubsystem, STATGROUP_Tickables);
}

void UConvoySubsystem::Deinitialize()
{
	ClearAll();
	Super::Deinitialize();
}

// ---- The models ---------------------------------------------------------------------------------------------------------

UStaticMesh* UConvoySubsystem::Piece(const FString& Name)
{
	if (const TObjectPtr<UStaticMesh>* const Found = Meshes.Find(Name))
	{
		return *Found;
	}
	UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), ConvoyMeshes, *Name, *Name, *Name), nullptr,
		LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		Stats.Missing.AddUnique(Name);
	}
	Meshes.Add(Name, Mesh);
	return Mesh;
}

UStaticMesh* UConvoySubsystem::GoodsCar()
{
	return Piece(TEXT("GoodsCar"));
}

UStaticMesh* UConvoySubsystem::Trailer()
{
	return Piece(TEXT("TruckTrailer"));
}

UStaticMeshComponent* UConvoySubsystem::Put(const FString& Name, USceneComponent& Parent, const FTransform& At)
{
	UStaticMesh* const Mesh = Piece(Name);
	AActor* const Owner = Parent.GetOwner();
	if (!Mesh || !Owner)
	{
		return nullptr;
	}
	UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Owner);
	Part->SetStaticMesh(Mesh);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // the sim knows where they are
	Part->SetCanEverAffectNavigation(false);
	Part->SetupAttachment(&Parent);
	Part->SetRelativeTransform(At);
	Part->RegisterComponent();
	return Part;
}

void UConvoySubsystem::Clear(FConvoyDrawn& Drawn)
{
	for (TArray<TObjectPtr<UStaticMeshComponent>>* const List : {&Drawn.Load, &Drawn.Wheels, &Drawn.Rest})
	{
		for (const TObjectPtr<UStaticMeshComponent>& Part : *List)
		{
			if (IsValid(Part))
			{
				Part->DestroyComponent();
			}
		}
		List->Reset();
	}
	if (IsValid(Drawn.Root))
	{
		Drawn.Root->DestroyComponent();
		Drawn.Root = nullptr;
	}
	Drawn.Pieces.Reset();
	Drawn.On = nullptr;
}

void UConvoySubsystem::ClearAll()
{
	for (TPair<uint64, FConvoyDrawn>& One : Hung)
	{
		Clear(One.Value);
	}
	Hung.Reset();
	Wagons.Reset();  // on the stage
	for (TPair<TObjectPtr<UStaticMeshComponent>, FConvoyDrawn>& One : Cars)
	{
		Clear(One.Value);
	}
	Cars.Reset();
	Looks.Reset();
	TrainLoads.Reset();
	if (Stage)
	{
		Stage->Destroy();
		Stage = nullptr;
	}
}

TArray<FString> UConvoySubsystem::PiecesFor(uint32 Visit, uint32 Freight, int32 Count)
{
	const uint32 Key = Freight != 0 ? Freight : Visit | 0x80000000u;
	if (const TArray<FString>* const Known = Looks.Find(Key))
	{
		return *Known;
	}
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	const colony::Economy* const Economy = Colony ? Colony->economy() : nullptr;
	const colony::EconomyFreight* const Load = Economy && Freight != 0 ? Economy->freight(Freight) : nullptr;
	const colony::Def* const Rules = Colony ? ConvoyRulesDef(*Colony) : nullptr;
	TArray<FString> Out;
	double All = 0.0;
	if (Load)
	{
		for (const std::pair<std::int32_t, float>& Good : Load->goods)
		{
			All += Good.second;
		}
	}
	for (int32 I = 0; I < Count; ++I)
	{
		std::string Kind = "sundries";
		double At = (I + 0.5) / Count * All;  // each kind gets as many places as it has of the load
		for (size_t K = 0; Load && K < Load->goods.size(); ++K)
		{
			At -= Load->goods[K].second;
			if (At <= 0.0 || K + 1 == Load->goods.size())
			{
				const size_t Id = static_cast<size_t>(Load->goods[K].first);
				Kind = Id < Economy->rules().goods.size() ? Economy->rules().goods[Id].id : Kind;
				break;
			}
		}
		const std::string Path = "cargo." + Kind;
		const size_t Choices = Rules ? Rules->count(Path.c_str()) : 0;
		const size_t Taken = Choices > 0 ? std::min(Choices - 1, static_cast<size_t>(ConvoyPick(Key, I) * static_cast<double>(Choices))) : 0;
		Out.Add(Choices > 0 ? FString(UTF8_TO_TCHAR(Rules->textAt(Path.c_str(), Taken).c_str())) : FString(TEXT("Cargo_Crates")));
	}
	if (Load || Freight == 0)
	{
		Looks.Add(Key, Out);
	}
	return Out;
}

// ---- Wagons and animals -------------------------------------------------------------------------------------------------

void UConvoySubsystem::DrawWagon(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index)
{
	const colony::ConvoyCarrierView& Now = Convoy.carriers[static_cast<size_t>(Index)];
	FConvoyDrawn& Drawn = Wagons.FindOrAdd(ConvoyKey(Convoy.visit, Index));
	Drawn.bSeen = true;
	const bool bNew = !Drawn.Root;
	if (bNew)
	{
		USceneComponent* const Root = NewObject<USceneComponent>(Stage);
		Root->SetMobility(EComponentMobility::Movable);
		Root->SetupAttachment(Stage->GetRootComponent());
		Root->RegisterComponent();
		Drawn.Root = Root;
		Drawn.Rest.Add(Put(TEXT("TradeWagon"), *Root, FTransform::Identity));
		Drawn.Rest.Add(Put(TEXT("TradeWagon_Glass"), *Root, FTransform::Identity));  // of its lantern
		// The model's left is Unreal's -Y. Front left, front right, rear left, rear right.
		const TCHAR* const Names[] = {TEXT("TradeWagon_WheelFL"), TEXT("TradeWagon_WheelFR"), TEXT("TradeWagon_WheelRL"), TEXT("TradeWagon_WheelRR")};
		for (int32 W = 0; W < 4; ++W)
		{
			const FVector Hub(ConvoyAxles[W / 2] * 100.0, (W % 2 == 0 ? -ConvoyTrack : ConvoyTrack) * 100.0, ConvoyRadii[W / 2] * 100.0);
			Drawn.Wheels.Add(Put(Names[W], *Root, FTransform(Hub)));
		}
	}
	// Between the sim's last two steps, as the animal that draws it.
	const colony::ConvoyView* const Old = ConvoyIn(Bridge.GetPreviousSnapshot(), Convoy.visit);
	const colony::ConvoyCarrierView* const Before = Old && Old->carriers.size() > static_cast<size_t>(Index) && Old->carriers[static_cast<size_t>(Index)].kind == 1
		? &Old->carriers[static_cast<size_t>(Index)] : nullptr;
	const double Blend = Before ? static_cast<double>(Bridge.GetBlendAlpha()) : 1.0;
	const auto Mix = [Blend](double A, double B) { return FMath::Lerp(A, B, Blend); };
	const double X = Before ? Mix(Before->x, Now.x) : Now.x;
	const double Y = Before ? Mix(Before->y, Now.y) : Now.y;
	const FVector2D Way = (Before ? FVector2D(Mix(Before->dirX, Now.dirX), Mix(Before->dirY, Now.dirY)) : FVector2D(Now.dirX, Now.dirY)).GetSafeNormal();
	const FVector2D Ahead = Way.IsNearlyZero() ? FVector2D(1.0, 0.0) : Way;
	const FVector2D Side(-Ahead.Y, Ahead.X);
	const colony::Map& Map = Bridge.GetSim()->map();
	double Under[4];
	double Mean = 0.0;
	for (int32 W = 0; W < 4; ++W)
	{
		const FVector2D Foot = FVector2D(X, Y) + Ahead * ConvoyAxles[W / 2] + Side * (W % 2 == 0 ? -ConvoyTrack : ConvoyTrack);
		const float Ground = Map.heightAt(static_cast<float>(Foot.X), static_cast<float>(Foot.Y), 0);
		Under[W] = FMath::IsFinite(Ground) ? Ground : 0.0;
		Mean += Under[W] * 0.25;
	}
	const double Pitch = FMath::Atan2((Under[0] + Under[1] - Under[2] - Under[3]) * 0.5, ConvoyAxles[0] - ConvoyAxles[1]);
	const double Roll = FMath::Atan2((Under[1] + Under[3] - Under[0] - Under[2]) * 0.5, 2.0 * ConvoyTrack);
	const FVector Forward(Ahead.X * FMath::Cos(Pitch), Ahead.Y * FMath::Cos(Pitch), FMath::Sin(Pitch));
	const FVector Right(Side.X * FMath::Cos(Roll), Side.Y * FMath::Cos(Roll), FMath::Sin(Roll));
	const FQuat Turn = FRotationMatrix::MakeFromXY(Forward, Right).ToQuat();
	// The middle is not half way between the axles.
	const double Height = Mean - FMath::Tan(Pitch) * (ConvoyAxles[0] + ConvoyAxles[1]) * 0.5;
	const FTransform Place(Turn, Bridge.GetWorldOrigin() + FVector(X, Y, Height) * 100.0);
	Drawn.Root->SetWorldTransform(Place, false, nullptr, bNew ? ETeleportType::TeleportPhysics : ETeleportType::None);
	const double Rolled = Before ? Mix(Before->rolled, Now.rolled) : Now.rolled;
	for (int32 W = 0; W < Drawn.Wheels.Num(); ++W)
	{
		if (Drawn.Wheels[W])
		{
			Drawn.Wheels[W]->SetRelativeRotation(FQuat(FVector::YAxisVector, FMath::Fmod(Rolled / ConvoyRadii[W / 2], UE_DOUBLE_TWO_PI)));
		}
	}
	DrawLoad(Bridge, Convoy, Index, Drawn, ConvoyFloor);
	++Stats.Wagons;
}

void UConvoySubsystem::DrawLoad(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index, FConvoyDrawn& Drawn, double Floor)
{
	const colony::ConvoyCarrierView& Now = Convoy.carriers[static_cast<size_t>(Index)];
	TArray<FString> Wanted;
	if (Now.loaded)
	{
		const colony::Convoy* const Source = Bridge.GetSim()->convoys().find(Convoy.visit);
		const TArray<FString> All = PiecesFor(Convoy.visit, Source ? Source->freight : 0, 32);
		for (int32 L = 0; L < 2 && !All.IsEmpty(); ++L)
		{
			Wanted.Add(All[(Index * 11 + L * 17) % All.Num()]);
		}
	}
	if (Wanted != Drawn.Pieces && !(Now.loaded && !Drawn.Pieces.IsEmpty()))
	{
		for (const TObjectPtr<UStaticMeshComponent>& Part : Drawn.Load)
		{
			if (IsValid(Part))
			{
				Part->DestroyComponent();
			}
		}
		Drawn.Load.Reset();
		for (int32 L = 0; L < Wanted.Num(); ++L)
		{
			const FRotator Laid(0.0, ConvoyPick(Convoy.visit, Index * 2 + L) < 0.5 ? 180.0 : 0.0, 0.0);
			Drawn.Load.Add(Put(Wanted[L], *Drawn.Root, FTransform(Laid, FVector(ConvoyLoads[L] * 100.0, 0.0, Floor * 100.0), FVector(0.98, 0.96, 1.0))));
		}
		Drawn.Pieces = Wanted;
	}
	Stats.Loads += Drawn.Load.Num();
}

void UConvoySubsystem::DrawTrailer(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index)
{
	const colony::ConvoyCarrierView& Now = Convoy.carriers[static_cast<size_t>(Index)];
	const auto CraftIn = [&Now](const colony::Snapshot& Snapshot) -> const colony::AircraftView*
	{
		for (const colony::AircraftView& One : Snapshot.aircraft)
		{
			if (One.id == Now.craft)
			{
				return &One;
			}
		}
		return nullptr;
	};
	const colony::AircraftView* const Truck = CraftIn(Bridge.GetCurrentSnapshot());
	if (!Truck)
	{
		return;
	}
	FConvoyDrawn& Drawn = Wagons.FindOrAdd(ConvoyKey(Convoy.visit, Index));
	Drawn.bSeen = true;
	const bool bNew = !Drawn.Root;
	if (bNew)
	{
		USceneComponent* const Root = NewObject<USceneComponent>(Stage);
		Root->SetMobility(EComponentMobility::Movable);
		Root->SetupAttachment(Stage->GetRootComponent());
		Root->RegisterComponent();
		Drawn.Root = Root;
		Drawn.Rest.Add(Put(TEXT("TruckTrailer"), *Root, FTransform::Identity));
		// The model's left is Unreal's -Y.
		Drawn.Wheels.Add(Put(TEXT("TruckTrailer_WheelL"), *Root, FTransform(FVector(0.0, -ConvoyTowTrack * 100.0, ConvoyTowWheel * 100.0))));
		Drawn.Wheels.Add(Put(TEXT("TruckTrailer_WheelR"), *Root, FTransform(FVector(0.0, ConvoyTowTrack * 100.0, ConvoyTowWheel * 100.0))));
	}
	// The frame the truck itself is drawn in, so the hook and the eye stay together.
	const FTransform Frame = UAircraftSubsystem::MachineFrame(*Truck, CraftIn(Bridge.GetPreviousSnapshot()), Bridge.GetBlendAlpha(), Bridge);
	const FVector Hook = (Frame.TransformPosition(FVector(ConvoyTowHook, 0.0, ConvoyTowEyeUp) * 100.0) - Bridge.GetWorldOrigin()) / 100.0;
	const FVector2D HookAt(Hook.X, Hook.Y);
	const FVector2D Nose = FVector2D(Frame.GetUnitAxis(EAxis::X)).GetSafeNormal();
	const FVector2D Before = Drawn.Axle;
	FVector2D Ahead = HookAt - Before;
	const bool bPlaced = bNew || Ahead.Size() > ConvoyTowEye + 4.0 || Ahead.IsNearlyZero();
	Ahead = bPlaced ? Nose : Ahead.GetSafeNormal();
	// The axle follows the hook; the drawbar can't turn into the truck's corner.
	const double Bend = FMath::Atan2(FVector2D::CrossProduct(Nose, Ahead), FVector2D::DotProduct(Nose, Ahead));
	const double Most = FMath::DegreesToRadians(62.0);
	if (FMath::Abs(Bend) > Most)
	{
		Ahead = Nose.GetRotated(FMath::RadiansToDegrees(FMath::Clamp(Bend, -Most, Most)));
	}
	Drawn.Axle = HookAt - Ahead * ConvoyTowEye;
	Drawn.Rolled = bPlaced ? 0.0 : FMath::Fmod(Drawn.Rolled + FVector2D::DotProduct(Drawn.Axle - Before, Ahead), UE_DOUBLE_TWO_PI * ConvoyTowWheel);
	const FVector2D Side(-Ahead.Y, Ahead.X);
	const colony::Map& Map = Bridge.GetSim()->map();
	double Under[2];
	for (int32 W = 0; W < 2; ++W)
	{
		const FVector2D Foot = Drawn.Axle + Side * (W == 0 ? -ConvoyTowTrack : ConvoyTowTrack);
		const float Ground = Map.heightAt(static_cast<float>(Foot.X), static_cast<float>(Foot.Y), 0);
		Under[W] = FMath::IsFinite(Ground) ? Ground : Hook.Z - ConvoyTowEyeUp;
	}
	// Its wheels on the ground, its eye on the hook.
	const double Pitch = FMath::Atan2(Hook.Z - ConvoyTowEyeUp - (Under[0] + Under[1]) * 0.5, ConvoyTowEye);
	const double Roll = FMath::Atan2(Under[1] - Under[0], 2.0 * ConvoyTowTrack);
	const FVector Forward(Ahead.X * FMath::Cos(Pitch), Ahead.Y * FMath::Cos(Pitch), FMath::Sin(Pitch));
	const FVector Right(Side.X * FMath::Cos(Roll), Side.Y * FMath::Cos(Roll), FMath::Sin(Roll));
	const FQuat Turn = FRotationMatrix::MakeFromXY(Forward, Right).ToQuat();
	const FVector Middle = Hook - Turn.RotateVector(FVector(ConvoyTowEye, 0.0, ConvoyTowEyeUp));
	Drawn.Root->SetWorldTransform(FTransform(Turn, Bridge.GetWorldOrigin() + Middle * 100.0), false, nullptr,
		bPlaced ? ETeleportType::TeleportPhysics : ETeleportType::None);
	for (const TObjectPtr<UStaticMeshComponent>& Wheel : Drawn.Wheels)
	{
		if (Wheel)
		{
			Wheel->SetRelativeRotation(FQuat(FVector::YAxisVector, Drawn.Rolled / ConvoyTowWheel));
		}
	}
	DrawLoad(Bridge, Convoy, Index, Drawn, ConvoyTowFloor);
	++Stats.Trailers;
}

void UConvoySubsystem::DrawOnBeast(const USimSubsystem& Bridge, const colony::ConvoyView& Convoy, int32 Index, bool bPack)
{
	const colony::ConvoyCarrierView& Now = Convoy.carriers[static_cast<size_t>(Index)];
	if (Now.beast == colony::kNoEntity || (bPack && !Now.loaded))
	{
		return;
	}
	const USimAnimalSubsystem* const Beasts = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	ASimAnimalActor* const Beast = Beasts ? Beasts->FindAnimal(Now.beast) : nullptr;
	const colony::ThingView* const View = Bridge.GetCurrentSnapshot().find(Now.beast);
	const colony::Def* const Rules = ConvoyRulesDef(*Bridge.GetSim());
	if (!Beast || !Beast->GetRootComponent() || !View || View->dead || !Rules)
	{
		return;
	}
	FConvoyDrawn& Drawn = Hung.FindOrAdd(ConvoyKey(Convoy.visit, Index));
	if (Drawn.On.Get() != Beast)
	{
		Clear(Drawn);
	}
	Drawn.bSeen = true;
	if (Drawn.Rest.IsEmpty())
	{
		Drawn.On = Beast;
		Drawn.Rest.Add(Put(bPack ? TEXT("PackLoad") : TEXT("Harness"), *Beast->GetRootComponent(), FTransform::Identity));
	}
	if (!Drawn.Rest[0])
	{
		return;
	}
	const std::string Path = "backs." + Bridge.GetSim()->defs().get(View->def).defName();
	const double Size = View->animalLook.scale;
	const double Back = Rules->numberAt(Path.c_str(), 0, 1.42) * Size;
	const double Wide = Rules->numberAt(Path.c_str(), 1, ConvoyPackHalf) * Size / ConvoyPackHalf;
	const double Long = FMath::Sqrt(Wide);  // a broad back is not as much longer as it is wider
	const FTransform Place(FQuat::Identity, FVector(0.0, 0.0, Back * 100.0), FVector(Long, Wide, Long));
	FName Bone = NAME_None;
	FTransform Rest = FTransform::Identity;
	USceneComponent* const Spine = Beast->GetPackBone(Bone, Rest);
	USceneComponent* const Hold = Spine ? Spine : Beast->GetRootComponent();
	if (Drawn.Rest[0]->GetAttachParent() != Hold || Drawn.Rest[0]->GetAttachSocketName() != Bone)
	{
		Drawn.Rest[0]->AttachToComponent(Hold, FAttachmentTransformRules::KeepRelativeTransform, Bone);
	}
	Drawn.Rest[0]->SetRelativeTransform(Place.GetRelativeTransform(Rest));
	Drawn.Rest[0]->SetVisibility(!View->downed && Beast->GetDetail() != ESimAnimalDetail::Hidden);
	++Stats.Packs;
}

void UConvoySubsystem::DrawCarriers(const USimSubsystem& Bridge)
{
	Stats.Wagons = 0;
	Stats.Packs = 0;
	Stats.Trailers = 0;
	Stats.Loads = 0;
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	if (Snapshot.convoys.empty() && Wagons.IsEmpty() && Hung.IsEmpty())
	{
		return;
	}
	if (!Stage)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Stage = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* const Root = NewObject<USceneComponent>(Stage);
		Root->SetMobility(EComponentMobility::Movable);
		Stage->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	for (TMap<uint64, FConvoyDrawn>* const Drawn : {&Wagons, &Hung})
	{
		for (TPair<uint64, FConvoyDrawn>& One : *Drawn)
		{
			One.Value.bSeen = false;
		}
	}
	for (const colony::ConvoyView& Convoy : Snapshot.convoys)
	{
		for (int32 I = 0; I < static_cast<int32>(Convoy.carriers.size()); ++I)
		{
			const uint8 Kind = Convoy.carriers[static_cast<size_t>(I)].kind;
			if (Kind == 1)
			{
				DrawWagon(Bridge, Convoy, I);
				DrawOnBeast(Bridge, Convoy, I, false);
			}
			else if (Kind == 2)
			{
				DrawTrailer(Bridge, Convoy, I);
			}
			else if (Kind == 0)
			{
				DrawOnBeast(Bridge, Convoy, I, true);
			}
		}
	}
	for (TMap<uint64, FConvoyDrawn>* const Drawn : {&Wagons, &Hung})
	{
		for (auto It = Drawn->CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				Clear(It.Value());
				It.RemoveCurrent();
			}
		}
	}
}

void UConvoySubsystem::DressCar(UStaticMeshComponent& Car, int32 Line, int32 Number, int32 Index)
{
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	// The one that stands here has its people beside it; any other carries what the towns send over this line now, or goes empty. A
	// train keeps what it was seen with until it is out of sight.
	const uint64 Key = (static_cast<uint64>(static_cast<uint32>(Line)) << 32) | static_cast<uint32>(Number);
	if (TrainLoads.Num() > 64)
	{
		TrainLoads.Reset();
	}
	FConvoyTrainLoad* Known = TrainLoads.Find(Key);
	for (const colony::Convoy& Convoy : Sim->convoys().state().convoys)
	{
		if (Convoy.way != colony::ConvoyWay::Train || Convoy.line != Line || Convoy.number != Number)
		{
			continue;
		}
		if (!Known)
		{
			Known = &TrainLoads.Add(Key);
		}
		Known->Visit = Convoy.visit;
		Known->Freight = Convoy.freight != 0 ? Convoy.freight : Known->Freight;
		Known->Unloaded = 0;
		for (const colony::ConvoyCarrier& Carrier : Convoy.carriers)
		{
			Known->Unloaded |= Carrier.loaded || Carrier.car < 0 ? 0u : 1u << (Carrier.car & 31);
		}
	}
	if (!Known)
	{
		const colony::TrainSystem* const Trains = Sim->trains();
		const colony::TrainView* const Train = Trains ? Trains->train(Line, Number) : nullptr;
		const colony::EconomyFreight* const Load = Train ? Sim->convoys().loadFor(Line, Train->outward) : nullptr;
		Known = &TrainLoads.Add(Key);
		Known->Freight = Load ? Load->id : 0;
	}
	const uint32 Freight = Known->Freight;
	const bool bLoaded = (Known->Freight != 0 || Known->Visit != 0) && (Known->Unloaded & (1u << (Index & 31))) == 0;
	FConvoyDrawn& Drawn = Cars.FindOrAdd(&Car);
	TArray<FString> Wanted;
	if (bLoaded)
	{
		Wanted = PiecesFor(Known->Visit, Freight, 32);
	}
	// Goods don't change on the way; only a car that is loaded, unloaded, or now drawn for another train gets a new look.
	if (Wanted == Drawn.Pieces)
	{
		return;
	}
	for (const TObjectPtr<UStaticMeshComponent>& Part : Drawn.Load)
	{
		if (IsValid(Part))
		{
			Part->DestroyComponent();
		}
	}
	Drawn.Load.Reset();
	Drawn.Pieces = Wanted;
	for (int32 I = 0; I < 2 * ConvoyCarRows && I < Wanted.Num(); ++I)
	{
		if (ConvoyPick(Freight + 77u * static_cast<uint32>(Index), I) < 0.12)
		{
			continue;  // a gap
		}
		const double X = (I / 2 - (ConvoyCarRows - 1) * 0.5) * ConvoyCarStep;
		const double Y = I % 2 == 0 ? -ConvoyCarRow : ConvoyCarRow;
		const FRotator Laid(0.0, ConvoyPick(Freight, 100 + I) < 0.5 ? 180.0 : 0.0, 0.0);
		if (UStaticMeshComponent* const Part = Put(Wanted[(I + Index * 7) % Wanted.Num()], Car, FTransform(Laid, FVector(X, Y, ConvoyCarFloor) * 100.0)))
		{
			Drawn.Load.Add(Part);
		}
	}
}

// ---- What the player does -----------------------------------------------------------------------------------------------

const colony::ThingView* UConvoySubsystem::Mine(const USimSubsystem& Bridge) const
{
	const UProtagonistSubsystem* const Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Protagonist || !Protagonist->IsDirectMode() || !Protagonist->GetBody())
	{
		return nullptr;
	}
	const colony::ThingView* const View = Bridge.GetCurrentSnapshot().find(Protagonist->GetControlled());
	return View && !View->dead && !View->downed ? View : nullptr;
}

bool UConvoySubsystem::Order(const char* Action, uint32 Visit, int32 Carrier)
{
	USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Sim = Bridge ? Bridge->GetSim() : nullptr;
	const colony::ConvoyView* const Convoy = Sim ? ConvoyIn(Bridge->GetCurrentSnapshot(), Visit) : nullptr;
	if (!Convoy)
	{
		return false;
	}
	colony::ConvoyCommand Command;
	Command.map = Bridge->GetViewedTile();
	Command.action = Action;
	Command.visit = Visit;
	Command.carrier = Carrier;
	if (const colony::ThingView* const Me = Mine(*Bridge))
	{
		Command.pawn = Me->id;
	}
	else
	{
		// Seen from above: whoever of the colony's is nearest.
		const bool bAtCarrier = static_cast<size_t>(Carrier) < Convoy->carriers.size() && Convoy->carriers[static_cast<size_t>(Carrier)].kind != 255 && FCStringAnsi::Strcmp(Action, "unload") == 0;
		const FVector2D At = bAtCarrier ? FVector2D(Convoy->carriers[static_cast<size_t>(Carrier)].x, Convoy->carriers[static_cast<size_t>(Carrier)].y) : FVector2D(Convoy->x, Convoy->y);
		double Best = MAX_dbl;
		for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
		{
			const double Far = FVector2D::DistSquared(FVector2D(View.x, View.y), At);
			if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && !View.downed && Far < Best && Sim->colonistOf(View.id))
			{
				Best = Far;
				Command.pawn = View.id;
			}
		}
	}
	if (Command.pawn == colony::kNoEntity)
	{
		return false;
	}
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	return true;
}

bool UConvoySubsystem::HandleClick(const FSimPick& Pick)
{
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Pick.IsValid())
	{
		return false;
	}
	const FVector Local = (Pick.Location - Bridge->GetWorldOrigin()) / 100.0;
	for (const colony::ConvoyView& Convoy : Bridge->GetCurrentSnapshot().convoys)
	{
		bool bHit = Pick.Kind == ESimPickKind::Thing && Pick.Thing == Convoy.trader;
		for (const colony::ConvoyCarrierView& Carrier : Convoy.carriers)
		{
			if (Carrier.kind == 255)
			{
				continue;
			}
			bHit = bHit || (Pick.Kind == ESimPickKind::Thing && Carrier.beast != colony::kNoEntity && Pick.Thing == Carrier.beast);
			if (Carrier.kind == 1 || Carrier.kind == 3)
			{
				const FVector2D Off(Local.X - Carrier.x, Local.Y - Carrier.y);
				const double Along = Off.X * Carrier.dirX + Off.Y * Carrier.dirY;
				const double Across = -Off.X * Carrier.dirY + Off.Y * Carrier.dirX;
				bHit = bHit || (Carrier.kind == 1 ? FMath::Abs(Along) < 1.9 && FMath::Abs(Across) < 1.3 : Off.Size() < 9.0);
			}
		}
		if (bHit)
		{
			Selected = Convoy.visit;
			bAttackArmed = false;
			return true;
		}
	}
	Selected = 0;  // a click elsewhere closes the panel, and goes on to what it hit
	return false;
}

void UConvoySubsystem::UpdateKeys(USimSubsystem& Bridge, const APlayerController& PC)
{
	NearVisit = 0;
	NearCarrier = -1;
	const colony::ThingView* const Me = Mine(Bridge);
	if (!Me || Me->riding != 0 || Me->mount != colony::kNoEntity || Selected != 0)
	{
		return;
	}
	const UHandsOnSubsystem* const Hands = GetWorld()->GetSubsystem<UHandsOnSubsystem>();
	const bool bFree = !Hands || !Hands->GetTarget().bValid || Hands->GetTarget().bGround;
	const FVector2D At(Me->x, Me->y);
	double Best = ConvoyTalkM;
	for (const colony::ConvoyView& Convoy : Bridge.GetCurrentSnapshot().convoys)
	{
		const bool bLost = Convoy.phase == static_cast<uint8>(colony::ConvoyPhase::Lost);
		if (!bLost && FVector2D::Distance(At, FVector2D(Convoy.x, Convoy.y)) < Best)
		{
			Best = FVector2D::Distance(At, FVector2D(Convoy.x, Convoy.y));
			NearVisit = Convoy.visit;
			NearCarrier = -1;
		}
		for (int32 I = 0; I < static_cast<int32>(Convoy.carriers.size()); ++I)
		{
			const colony::ConvoyCarrierView& Carrier = Convoy.carriers[static_cast<size_t>(I)];
			const double Far = FVector2D::Distance(At, FVector2D(Carrier.x, Carrier.y)) - (Carrier.kind == 3 ? 9.0 : 0.0);
			if (Carrier.kind != 255 && (!bLost || Carrier.loaded) && Far < FMath::Min(Best, ConvoyUnloadM))
			{
				Best = FMath::Max(Far, 0.0);
				NearVisit = Convoy.visit;
				NearCarrier = bLost && Convoy.held.empty() ? I : -1;
			}
		}
	}
	bWantsInteract = bFree && NearVisit != 0;
	if (bWantsInteract && Bridge.GetSpeed() != 0 && Rim3DKeys::WasPressed(&PC, ERim3DAction::Interact))
	{
		if (NearCarrier >= 0)
		{
			Order("unload", NearVisit, NearCarrier);
		}
		else
		{
			Selected = NearVisit;
			bAttackArmed = false;
		}
	}
}

void UConvoySubsystem::DrawHint(const USimSubsystem& Bridge) const
{
	if (!bWantsInteract || Selected != 0)
	{
		return;
	}
	const colony::ConvoyView* const Convoy = ConvoyIn(Bridge.GetCurrentSnapshot(), NearVisit);
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* const Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Convoy || !Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	const float Size = 18.0f * Scale;
	const FString Key = Rim3DKeys::GetKeyLabel(ERim3DAction::Interact);
	const FString Words = NearCarrier >= 0 ? FString::Printf(TEXT("%s unload it"), *Key)
		: Convoy->phase == static_cast<uint8>(colony::ConvoyPhase::Lost) ? FString::Printf(TEXT("%s look it over"), *Key)
																		: FString::Printf(TEXT("%s talk about the goods for %s"), *Key, UTF8_TO_TCHAR(Convoy->to.c_str()));
	const FTCHARToUTF8 Utf8(*Words);
	ImDrawList* const Draw = ImGui::GetForegroundDrawList();
	const float LineX = Viewport->Pos.x + (Viewport->Size.x - ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get()).x) * 0.5f;
	const float LineY = Viewport->Pos.y + Viewport->Size.y * 0.72f;
	Draw->AddText(ImGui::GetFont(), Size, ImVec2(LineX + 1.5f * Scale, LineY + 1.5f * Scale), IM_COL32(0, 0, 0, 200), Utf8.Get());
	Draw->AddText(ImGui::GetFont(), Size, ImVec2(LineX, LineY), IM_COL32(232, 226, 210, 235), Utf8.Get());
}

void UConvoySubsystem::DrawPanel(USimSubsystem& Bridge)
{
	const colony::ConvoyView* const Convoy = ConvoyIn(Bridge.GetCurrentSnapshot(), Selected);
	const colony::ThingView* const Me = Mine(Bridge);
	const UOverseerSubsystem* const Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
	UTradePanelSubsystem* const Trade = GetWorld()->GetSubsystem<UTradePanelSubsystem>();
	const bool bTrades = Trade && Trade->GetOpenVisit() == Selected;
	const bool bWalkedOff = Convoy && Me && FVector2D::Distance(FVector2D(Me->x, Me->y), FVector2D(Convoy->x, Convoy->y)) > 45.0;
	const bool bEsc = Me && PC && PC->WasInputKeyJustPressed(EKeys::Escape);
	EscFrame = bEsc ? GFrameCounter : EscFrame;
	if (!Convoy || bWalkedOff || bEsc || (!Me && !(Overseer && Overseer->IsOverseerActive())))
	{
		if (bTrades && Me)
		{
			Trade->Close();
		}
		Selected = 0;
		bAttackArmed = false;
		return;
	}
	if (bTrades && Me)
	{
		return;  // the trade window has the screen
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* const Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	const uint32 Visit = Convoy->visit;
	const colony::ConvoyPhase Phase = static_cast<colony::ConvoyPhase>(Convoy->phase);
	const bool bLost = Phase == colony::ConvoyPhase::Lost;
	const bool bFights = Phase == colony::ConvoyPhase::Fighting;
	const bool bStands = Phase == colony::ConvoyPhase::Halted;
	const bool bTrain = Convoy->way == static_cast<uint8>(colony::ConvoyWay::Train);
	const float Scale = ColonyHud::ViewScale(Viewport);
	ColonyHud::ApplyFrameStyle(Scale);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(440.0f * Scale, 0.0f), ImVec2(580.0f * Scale, Viewport->Size.y * 0.7f));
	if (ImGui::Begin("##ConvoyPanel", nullptr, ColonyHud::BoxFlags()))
	{
		++Stats.PanelFrames;
		ColonyHud::PushLarge();
		ColonyHud::Text(FString::Printf(TEXT("%s to %s"), UTF8_TO_TCHAR(Convoy->from.c_str()), UTF8_TO_TCHAR(Convoy->to.c_str())));
		ColonyHud::PopLarge();
		ImGui::SameLine();
		if (ImGui::SmallButton(" x ##ConvoyClose"))
		{
			Selected = 0;
		}
		const TCHAR* const Does = bLost ? TEXT("nobody is with it any more") : bFights ? TEXT("fighting") : bStands ? (bTrain ? TEXT("standing at the stop") : TEXT("standing")) : TEXT("on the road");
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%s, %s"), *ConvoyOwner(Sim, *Convoy), Does));
		if (bStands && Convoy->goesAt > 0)
		{
			const double Hours = static_cast<double>(Convoy->goesAt - Bridge.GetGameSeconds()) / colony::kSecondsPerHour;
			ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("Goes on in %.1f hours"), FMath::Max(Hours, 0.0)));
		}
		FString Goods;
		for (size_t I = 0; I < Convoy->load.size() && I < 6; ++I)
		{
			const colony::Def* const Thing = Sim.defs().find("Things", Convoy->load[I]);
			Goods += (I > 0 ? TEXT(", ") : TEXT("")) + FString(UTF8_TO_TCHAR(Thing ? Thing->label().c_str() : Convoy->load[I].c_str()));
		}
		if (Convoy->load.size() > 6)
		{
			Goods += TEXT(" and more");
		}
		ColonyHud::Heading(TEXT("Aboard"));
		ColonyHud::Text(Goods.IsEmpty() ? FString(TEXT("Nothing")) : FString::Printf(TEXT("%s. Worth about %d silver."), *ConvoyCapital(std::string(TCHAR_TO_UTF8(*Goods))), FMath::RoundToInt32(Convoy->worth)));
		if (!bLost)
		{
			ColonyHud::Text(FString::Printf(TEXT("%d of theirs with it"), Convoy->guards));
		}
		if (Convoy->robbers)
		{
			ColonyHud::TextColored(ColonyHud::Bad(), TEXT("Robbers are after it"));
		}
		if (Convoy->hired && !bLost)
		{
			ColonyHud::TextColored(ColonyHud::Good(), FString::Printf(TEXT("You guard it for %d silver. Stay close until it is off this ground."), Convoy->pay));
		}
		ImGui::Separator();
		if (bLost)
		{
			if (!Convoy->held.empty())
			{
				ColonyHud::TextColored(ColonyHud::Warn(), ConvoyCapital(Convoy->held));
			}
			int32 Loaded = 0;
			for (int32 I = 0; I < static_cast<int32>(Convoy->carriers.size()); ++I)
			{
				const colony::ConvoyCarrierView& Carrier = Convoy->carriers[static_cast<size_t>(I)];
				if (!Carrier.loaded || Carrier.kind == 255)
				{
					continue;
				}
				++Loaded;
				ImGui::PushID(I);
				const TCHAR* const What = Carrier.kind == 0 ? TEXT("animal") : Carrier.kind == 1 ? TEXT("wagon") : Carrier.kind == 2 ? TEXT("truck") : TEXT("car");
				if (ColonyHud::Button(FString::Printf(TEXT("Unload %s %d"), What, I + 1)))
				{
					Order("unload", Visit, I);
				}
				ImGui::PopID();
				ImGui::SameLine();
			}
			if (Loaded == 0)
			{
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("It is empty"));
			}
			else
			{
				ImGui::NewLine();
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("One of your people has to stand beside it."));
			}
		}
		else if (!bFights)
		{
			if (!Convoy->hostile)
			{
				if (bTrain ? !(bStands && Convoy->goesAt > 0) : true)
				{
					if (ColonyHud::Button(bStands && !bTrain ? TEXT("Let them go on") : bTrain ? TEXT("Hold the train") : TEXT("Wave them down")))
					{
						Order("hail", Visit);
					}
					ColonyHud::Tip(TEXT("They stop for an hour if one of yours is within 40 metres."));
					ImGui::SameLine();
				}
				if (Trade && ColonyHud::Button(TEXT("Trade")))
				{
					Trade->OpenTrade(Visit);
				}
				ColonyHud::Tip(TEXT("What you buy never gets to the town that waits for it, and the price there goes up."));
				ImGui::SameLine();
				if (!Convoy->hired && ColonyHud::Button(FString::Printf(TEXT("Guard it for %d silver"), Convoy->pay)))
				{
					Order("guard", Visit);
				}
			}
			else
			{
				ColonyHud::TextColored(ColonyHud::Bad(), TEXT("They are your enemies: no deals."));
			}
			if (ColonyHud::Button(TEXT("Tell them to hand it over")))
			{
				Order("demand", Visit);
			}
			ColonyHud::Tip(Convoy->gives ? TEXT("There are too few of them to refuse. Their people and the town that waits will hold it against you.")
										 : TEXT("They will fight for it. Bring more people, or better armed ones, and they give in."));
			ImGui::SameLine();
			if (ColonyHud::Button(bAttackArmed ? TEXT("Yes, attack them") : TEXT("Attack"), bAttackArmed))
			{
				if (bAttackArmed || Convoy->hostile)
				{
					Order("attack", Visit);
					bAttackArmed = false;
				}
				else
				{
					bAttackArmed = true;
				}
			}
			if (bAttackArmed)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), FString::Printf(TEXT("%s will turn on you."), *ConvoyOwner(Sim, *Convoy)));
			}
		}
	}
	ImGui::End();
}

void UConvoySubsystem::UpdateCursor(bool bWant)
{
	APlayerController* const PC = GetWorld()->GetFirstPlayerController();
	const UProtagonistSubsystem* const Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const UColonyHudSubsystem* const Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bWalking = Protagonist && Protagonist->IsDirectMode() && !Protagonist->IsBuildUiOpen() && !(Hud && Hud->IsMainMenuOpen());
	if (!PC)
	{
		bCursorTaken = false;
		return;
	}
	if (bWant && bWalking)
	{
		if (!bCursorTaken || !PC->bShowMouseCursor)
		{
			bCursorTaken = true;
			Rim3DKeys::SetGameKeysBlocked(true);
			PC->bShowMouseCursor = true;
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
		}
		return;
	}
	if (bCursorTaken)
	{
		bCursorTaken = false;
		if (!(Protagonist && Protagonist->IsBuildUiOpen()))
		{
			Rim3DKeys::SetGameKeysBlocked(false);
		}
		if (bWalking)
		{
			PC->bShowMouseCursor = false;
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void UConvoySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	bWantsInteract = false;
	USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
	if (!Bridge || !Bridge->GetSim() || !PC || Bridge->IsTitleBackdrop())
	{
		return;
	}
	if (Bridge->GetSimGeneration() != Generation)
	{
		// Another game, or another map to look at.
		Generation = Bridge->GetSimGeneration();
		Selected = 0;
		ClearAll();
	}
	DrawCarriers(*Bridge);
	const UColonyHudSubsystem* const Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bMenus = (Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuBusy())) || UFlyModeSubsystem::IsFlying(GetWorld());
	if (bMenus || (Rim3DKeys::AreGameKeysBlocked() && !bCursorTaken))
	{
		UpdateCursor(false);
		return;
	}
	UpdateKeys(*Bridge, *PC);
	DrawHint(*Bridge);
	if (Selected != 0)
	{
		DrawPanel(*Bridge);
	}
	UpdateCursor(Selected != 0);
}
