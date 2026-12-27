#include "GreatTempleSubsystem.h"

#include "FrameCost.h"
#include "HorizonSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SoundSubsystem.h"
#include "TerrainDressSubsystem.h"
#include "TerrainSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "ColonySim/Defs.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogGreatTemple, Log, All);

namespace
{
	const TCHAR* const GreatTempleMeshes = TEXT("/Game/Rim3D/Generated/Buildings");
	constexpr double GreatTempleLumens = 60.0;             // for a watt of the preview's lamps, as in UImperialDeckSubsystem
	constexpr int32 GreatTempleLit[] = {10, 16, 24, 36};   // real lamps on Low, Medium, High, Ultra; the others only glow
	constexpr int32 GreatTempleShadowed[] = {0, 1, 3, 5};  // of those, the nearest that throw shadows
	constexpr int32 GreatTempleFlames = 12;                // bowls that burn with real flames
	constexpr float GreatTempleFlameReachCm = 5500.0f;
	constexpr int32 GreatTempleSmallCullCm = 7000;
	constexpr double GreatTempleAboveCm = 1600.0;          // a camera higher than this over the hall's floor looks down on it

	/** The numbers of an array; empty unless there are Count of them. */
	TArray<double> GreatTempleNumbers(const TSharedPtr<FJsonObject>& Row, const TCHAR* Key, int32 Count)
	{
		TArray<double> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Row.IsValid() && Row->TryGetArrayField(Key, Values) && Values->Num() == Count)
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				Out.Add(Value->AsNumber());
			}
		}
		return Out;
	}

	/** A place of the plan: three rows of four, metres on the map. */
	FTransform GreatTemplePlace(const TArray<double>& M)
	{
		return FTransform(FMatrix(FVector(M[0], M[4], M[8]), FVector(M[1], M[5], M[9]), FVector(M[2], M[6], M[10]), FVector(M[3], M[7], M[11]) * 100.0));
	}

	UStaticMesh* GreatTempleMesh(const FString& Name)
	{
		const FString Package = FString::Printf(TEXT("%s/%s/SM_%s"), GreatTempleMeshes, *Name, *Name);
		return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.SM_%s"), *Package, *Name)) : nullptr;
	}
}

bool UGreatTempleSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGreatTempleSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGreatTempleSubsystem, STATGROUP_Tickables);
}

void UGreatTempleSubsystem::Deinitialize()
{
	Hide();
	Super::Deinitialize();
}

void UGreatTempleSubsystem::Hide()
{
	if (Stage)
	{
		Stage->Destroy();
	}
	Stage = nullptr;
	Lights.Reset();
	Overhead.Reset();
	GateParts.Reset();
	Gates.Reset();
	Lamps.Reset();
	LampOfLight.Reset();
	Flames.Reset();
	Rooms.Reset();
	Stats = FGreatTempleStats();
	ShownTile = -1;
	ShownQuality = -1;
	ShownGeneration = -1;
	bOverheadHidden = false;
}

void UGreatTempleSubsystem::HideLand(bool bHidden)
{
	if (!bHidden && !bLandHidden)
	{
		return;
	}
	bLandHidden = bHidden;
	// Again every tick while inside: each of them makes its actor anew when the map or a setting changes.
	const UTerrainSubsystem* const Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	const UTerrainDressSubsystem* const Dress = GetWorld()->GetSubsystem<UTerrainDressSubsystem>();
	const UHorizonSubsystem* const Horizon = GetWorld()->GetSubsystem<UHorizonSubsystem>();
	for (AActor* const Land : {Terrain ? Terrain->GetTerrainActor() : nullptr, Dress ? Dress->GetHolder() : nullptr, Horizon ? Horizon->GetHorizonActor() : nullptr})
	{
		if (Land && Land->IsHidden() != bHidden)
		{
			Land->SetActorHiddenInGame(bHidden);
		}
	}
}

bool UGreatTempleSubsystem::FindRoom(const FString& Role, FBox& Out) const
{
	const FBox* const Found = Rooms.Find(Role);
	if (Found)
	{
		Out = *Found;
	}
	return Found != nullptr;
}

bool UGreatTempleSubsystem::Show(const colony::Sim& Sim, const FVector& Origin, int32 Quality)
{
	Hide();
	const double Start = FPlatformTime::Seconds();
	const colony::World* const Planet = Sim.world();
	const std::string Plan = colony::shipDeckPlanText(Sim.defs(), colony::kTempleDeck, Planet ? Planet->seed() : 0);
	const FString Text = UTF8_TO_TCHAR(Plan.c_str());
	TSharedPtr<FJsonObject> Root;
	const TArray<TSharedPtr<FJsonValue>>* Pieces = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* LampRows = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* GateRows = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* RoomRows = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("pieces"), Pieces) ||
		!Root->TryGetArrayField(TEXT("lamps"), LampRows) || !Root->TryGetArrayField(TEXT("gates"), GateRows) || !Root->TryGetArrayField(TEXT("rooms"), RoomRows))
	{
		UE_LOG(LogGreatTemple, Error, TEXT("The great temple's plan can't be read (%d characters)"), Text.Len());
		return false;
	}

	Stage = GetWorld()->SpawnActor<AActor>();
	if (!Stage)
	{
		return false;
	}
	USceneComponent* const Base = NewObject<USceneComponent>(Stage);
	Base->SetMobility(EComponentMobility::Movable);
	Stage->SetRootComponent(Base);
	Base->RegisterComponent();
	Stage->SetActorLocation(Origin);

	// A model that hangs overhead or is small keeps a component of its own: the first can be left out from above, the second far away.
	TMap<FString, TArray<FTransform>> Places;
	for (const TSharedPtr<FJsonValue>& Value : *Pieces)
	{
		const TSharedPtr<FJsonObject> Row = Value->AsObject();
		const TArray<double> At = GreatTempleNumbers(Row, TEXT("at"), 12);
		if (At.Num() != 12)
		{
			continue;
		}
		FString How;
		Row->TryGetStringField(TEXT("kind"), How);
		Places.FindOrAdd(Row->GetStringField(TEXT("model")) + TEXT("|") + How).Add(GreatTemplePlace(At));
	}
	for (const TPair<FString, TArray<FTransform>>& Kind : Places)
	{
		FString Name;
		FString How;
		Kind.Key.Split(TEXT("|"), &Name, &How);
		UStaticMesh* const Mesh = GreatTempleMesh(Name);
		if (!Mesh)
		{
			Stats.Missing.AddUnique(Name);
			continue;
		}
		UInstancedStaticMeshComponent* const Component = NewObject<UInstancedStaticMeshComponent>(Stage);
		Component->SetStaticMesh(Mesh);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // the sim decides who walks and what is hit
		Component->SetCanEverAffectNavigation(false);
		if (How == TEXT("small"))
		{
			Component->SetCullDistances(GreatTempleSmallCullCm * 4 / 5, GreatTempleSmallCullCm);
		}
		Component->SetupAttachment(Base);
		Component->RegisterComponent();
		Component->AddInstances(Kind.Value, false, false, false);
		if (How == TEXT("over"))
		{
			Component->SetCastHiddenShadow(true);  // the hall stays dark under a roof that isn't drawn
			Overhead.Add(Component);
		}
		++Stats.Kinds;
		Stats.Instances += Kind.Value.Num();
	}

	for (const TSharedPtr<FJsonValue>& Value : *LampRows)
	{
		const TSharedPtr<FJsonObject> Row = Value->AsObject();
		const TArray<double> At = GreatTempleNumbers(Row, TEXT("at"), 3);
		FString Kind;
		if (At.IsEmpty() || !Row->TryGetStringField(TEXT("kind"), Kind) || Kind == TEXT("sky"))
		{
			continue;  // the sky comes in through the eye of the dome by itself
		}
		FLamp Lamp;
		Lamp.At = Origin + FVector(At[0], At[1], At[2]) * 100.0;
		Lamp.Kind = Kind == TEXT("fire") ? ELampKind::Fire : Kind == TEXT("candle") ? ELampKind::Candle : ELampKind::White;
		Lamp.Lumens = static_cast<float>(Row->GetNumberField(TEXT("watts")) * GreatTempleLumens);
		Lamp.ReachCm = static_cast<float>(Row->GetNumberField(TEXT("reach")) * 100.0);
		Lamp.Seed = static_cast<float>(FMath::Frac(At[0] * 0.37 + At[1] * 0.73) * 50.0);
		Lamps.Add(Lamp);
	}
	Stats.Lamps = Lamps.Num();
	const int32 Real = FMath::Min(GreatTempleLit[FMath::Clamp(Quality, 0, 3)], Lamps.Num());
	for (int32 I = 0; I < Real; ++I)
	{
		UPointLightComponent* const Light = NewObject<UPointLightComponent>(Stage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetCastShadows(I < GreatTempleShadowed[FMath::Clamp(Quality, 0, 3)]);
		Light->SetupAttachment(Base);
		Light->RegisterComponent();
		Lights.Add(Light);
	}

	for (const TSharedPtr<FJsonValue>& Value : *GateRows)
	{
		const TSharedPtr<FJsonObject> Row = Value->AsObject();
		const TArray<double> At = GreatTempleNumbers(Row, TEXT("at"), 2);
		if (At.IsEmpty())
		{
			continue;
		}
		FGate Gate;
		Gate.Id = Row->GetStringField(TEXT("id"));
		Gate.Thing = Row->GetStringField(TEXT("thing"));
		Gate.At = FVector(At[0], At[1], Row->GetNumberField(TEXT("z"))) * 100.0;
		// As UBuildingSubsystem turns the shut gate (visual.turnEastWest): the model's front is +Y here.
		const FString Face = Row->GetStringField(TEXT("face"));
		Gate.YawDegrees = Face == TEXT("South") ? 180.0f : Face == TEXT("East") ? 270.0f : Face == TEXT("West") ? 90.0f : 0.0f;
		Gates.Add(Gate);
	}
	GateParts.SetNum(Gates.Num());

	for (const TSharedPtr<FJsonValue>& Value : *RoomRows)
	{
		const TSharedPtr<FJsonObject> Row = Value->AsObject();
		const TArray<double> Rect = GreatTempleNumbers(Row, TEXT("rect"), 4);
		FString Role;
		if (!Rect.IsEmpty() && Row->TryGetStringField(TEXT("role"), Role) && !Rooms.Contains(Role))
		{
			const double Floor = Row->GetNumberField(TEXT("z"));
			Rooms.Add(Role, FBox(Origin + FVector(Rect[0], Rect[1], Floor) * 100.0, Origin + FVector(Rect[2], Rect[3], Floor + 4.0) * 100.0));
		}
	}
	ReadGates(Sim, true);
	SinceLamps = 1.0f;
	Stats.DrawMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogGreatTemple, Display, TEXT("The great temple, setting %d: %d pieces of %d kinds, %d lamps (%d real), %.0f ms; missing: %s"), Quality, Stats.Instances, Stats.Kinds,
		Stats.Lamps, Real, Stats.DrawMs, *FString::Join(Stats.Missing, TEXT(" ")));
	return true;
}

void UGreatTempleSubsystem::ReadGates(const colony::Sim& Sim, bool bFirst)
{
	for (const colony::Site& Place : Sim.sites().sites())
	{
		for (const colony::SiteGate& Row : Place.gates)
		{
			const FString Id = UTF8_TO_TCHAR(Row.id.c_str());
			const int32 Index = Gates.IndexOfByPredicate([&Id](const FGate& G) { return G.Id == Id; });
			if (Index == INDEX_NONE || Gates[Index].bOpen == Row.open)
			{
				continue;
			}
			Gates[Index].bOpen = Row.open;
			if (!StartGate(Index, Sim))
			{
				continue;
			}
			if (bFirst)
			{
				Gates[Index].Passed = Gates[Index].Seconds;  // opened long ago
			}
			else
			{
				++Stats.Moved;
			}
			MoveGate(Index);
		}
	}
}

bool UGreatTempleSubsystem::StartGate(int32 Index, const colony::Sim& Sim)
{
	FGate& Gate = Gates[Index];
	UStaticMesh* const Mesh = GreatTempleMesh(Gate.Thing);
	const colony::DefId Id = Sim.defs().idOf("Things", TCHAR_TO_UTF8(*Gate.Thing));
	if (!Mesh || !Stage || !Id.valid())
	{
		return false;
	}
	const colony::Def& Def = Sim.defs().get(Id);
	Gate.Seconds = FMath::Max(0.5f, static_cast<float>(Def.number("gate.seconds", 5.0)));
	Gate.SwingDegrees = static_cast<float>(Def.number("gate.swing", 0.0));
	const FBoxSphereBounds Bounds = Mesh->GetBounds();
	Gate.HeightCm = static_cast<float>(Bounds.Origin.Z + Bounds.BoxExtent.Z);
	Gate.HalfWidthCm = static_cast<float>(Bounds.BoxExtent.X);
	Gate.Passed = 0.0f;
	if (GateParts[Index])
	{
		GateParts[Index]->DestroyComponent();
	}
	UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Stage);
	Part->SetStaticMesh(Mesh);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetupAttachment(Stage->GetRootComponent());
	Part->RegisterComponent();
	GateParts[Index] = Part;
	if (USoundSubsystem* const Sound = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		const FString Cue = UTF8_TO_TCHAR(Def.text("gate.sound").c_str());
		if (!Cue.IsEmpty() && ShownTile >= 0)  // not for a gate that stood open already when we came
		{
			Sound->PlayCue(Cue, Stage->GetActorLocation() + Gate.At + FVector(0.0, 0.0, 150.0));
		}
	}
	return true;
}

bool UGreatTempleSubsystem::RehearseGate(const FString& Id)
{
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	const int32 Index = Gates.IndexOfByPredicate([&Id](const FGate& G) { return G.Id == Id; });
	if (!Viewed || Index == INDEX_NONE || !StartGate(Index, *Viewed))
	{
		return false;
	}
	++Stats.Moved;
	return true;
}

void UGreatTempleSubsystem::MoveGate(int32 Index)
{
	FGate& Gate = Gates[Index];
	UStaticMeshComponent* const Part = GateParts[Index];
	if (!Part)
	{
		Gate.Passed = -1.0f;
		return;
	}
	const float Share = FMath::Clamp(Gate.Passed / Gate.Seconds, 0.0f, 1.0f);
	const float Way = FMath::InterpEaseInOut(0.0f, 1.0f, Share, 1.7f);
	const FRotator Stand(0.0, Gate.YawDegrees, 0.0);
	if (Gate.SwingDegrees != 0.0f)
	{
		// Round its own edge, away from its front; it stays there, standing open.
		const FVector Hinge(-Gate.HalfWidthCm, 0.0, 0.0);
		const FRotator Turned(0.0, Gate.YawDegrees - Gate.SwingDegrees * Way, 0.0);
		Part->SetRelativeLocationAndRotation(Gate.At + Stand.RotateVector(Hinge) - Turned.RotateVector(Hinge), Turned);
	}
	else
	{
		// Up into the wall, shaking a little while the weight is on it.
		const float Shake = Share > 0.0f && Share < 1.0f ? 0.5f * FMath::Sin(Gate.Passed * 71.0f) * FMath::Sin(Gate.Passed * 9.0f) : 0.0f;
		Part->SetRelativeLocationAndRotation(Gate.At + FVector(0.0, 0.0, Gate.HeightCm * Way) + Stand.RotateVector(FVector(Shake, 0.0, 0.0)), Stand);
	}
	if (Share >= 1.0f)
	{
		Gate.Passed = -1.0f;
		if (Gate.SwingDegrees == 0.0f)
		{
			Part->DestroyComponent();
			GateParts[Index] = nullptr;
		}
	}
}

void UGreatTempleSubsystem::PickLamps(const FVector& Eye)
{
	TArray<int32> Order;
	Order.Reserve(Lamps.Num());
	for (int32 I = 0; I < Lamps.Num(); ++I)
	{
		Order.Add(I);
	}
	// Those that reach farthest count as nearer: a bowl across the hall lights more than a candle in the next room.
	Order.Sort([this, &Eye](int32 A, int32 B) { return FVector::Dist(Lamps[A].At, Eye) - Lamps[A].ReachCm < FVector::Dist(Lamps[B].At, Eye) - Lamps[B].ReachCm; });
	LampOfLight.SetNum(Lights.Num());
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		const FLamp& Lamp = Lamps[Order[I]];
		LampOfLight[I] = Order[I];
		Lights[I]->SetWorldLocation(Lamp.At + FVector(0.0, 0.0, Lamp.Kind == ELampKind::Fire ? 25.0 : 12.0));
		Lights[I]->SetLightColor(Lamp.Kind == ELampKind::White ? FLinearColor(0.86f, 0.95f, 1.0f) : Lamp.Kind == ELampKind::Fire ? FLinearColor(1.0f, 0.50f, 0.20f) : FLinearColor(1.0f, 0.56f, 0.24f));
		Lights[I]->SetSourceRadius(Lamp.Kind == ELampKind::White ? 80.0f : Lamp.Kind == ELampKind::Fire ? 24.0f : 4.0f);
		Lights[I]->SetAttenuationRadius(Lamp.ReachCm);
		// The white room's one great lamp hangs behind a nearly shut eye: without a shadow it would light the whole room, so it always has one.
		Lights[I]->SetCastShadows(I < GreatTempleShadowed[FMath::Clamp(ShownQuality, 0, 3)] || (Lamp.Kind == ELampKind::White && Lamp.ReachCm > 2000.0f));
	}
	Stats.LitLamps = Lights.Num();
	Flames.Reset();
	for (const int32 I : Order)
	{
		if (Flames.Num() >= GreatTempleFlames)
		{
			break;
		}
		if (Lamps[I].Kind == ELampKind::Fire && FVector::Dist(Lamps[I].At, Eye) < GreatTempleFlameReachCm)
		{
			FTempleFlame Flame;
			Flame.Position = Lamps[I].At - FVector(0.0, 0.0, 12.0);
			Flame.Bowl = I;
			Flames.Add(Flame);
		}
	}
}

void UGreatTempleSubsystem::Flicker(float Seconds)
{
	for (int32 I = 0; I < Lights.Num() && I < LampOfLight.Num(); ++I)
	{
		const FLamp& Lamp = Lamps[LampOfLight[I]];
		const float T = Seconds + Lamp.Seed;
		const float Wave = Lamp.Kind == ELampKind::White ? 0.0f : FMath::Sin(T * 7.3f) * 0.05f + FMath::Sin(T * 12.7f + 1.1f) * 0.04f + FMath::Sin(T * 2.1f) * 0.05f;
		Lights[I]->SetIntensity(Lamp.Lumens * (1.0f + Wave));
	}
}

void UGreatTempleSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("great temple");
	Super::Tick(DeltaTime);
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	const colony::ShipDeck* const Deck = Viewed ? Viewed->shipDeck() : nullptr;
	const bool bInside = Deck && Deck->rules == colony::kTempleDeck;
	HideLand(bInside);
	if (!bInside)
	{
		if (ShownTile >= 0)
		{
			Hide();
		}
		return;
	}
	const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const int32 Quality = FMath::Clamp(Sky ? Sky->GetQualityLevel() : 2, 0, 3);
	const int32 Tile = Bridge->GetViewedTile();
	// The generation too: another game's temple stands on the same tile, and is another temple.
	if (Tile != ShownTile || Quality != ShownQuality || Bridge->GetSimGeneration() != ShownGeneration)
	{
		Show(*Viewed, Bridge->SimToWorld(0.0f, 0.0f, 0), Quality);
		ShownTile = Tile;  // after Show, which forgets them; also when it failed, so that it isn't tried every frame
		ShownQuality = Quality;
		ShownGeneration = Bridge->GetSimGeneration();
	}
	if (!Stage)
	{
		return;
	}
	ReadGates(*Viewed, false);
	Stats.Moving = 0;
	for (int32 I = 0; I < Gates.Num(); ++I)
	{
		if (Gates[I].Passed >= 0.0f)
		{
			++Stats.Moving;
			Gates[I].Passed += DeltaTime;
			MoveGate(I);
		}
	}
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	const UProtagonistSubsystem* const Me = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bFromAbove = !(Me && Me->IsDirectMode()) && Eye.Z - Stage->GetActorLocation().Z > GreatTempleAboveCm;
	if (bFromAbove != bOverheadHidden)
	{
		bOverheadHidden = bFromAbove;
		for (const TObjectPtr<UInstancedStaticMeshComponent>& Part : Overhead)
		{
			if (Part)
			{
				Part->SetVisibility(!bFromAbove);
			}
		}
	}
	SinceLamps += DeltaTime;
	if (SinceLamps >= 0.25f)
	{
		SinceLamps = 0.0f;
		PickLamps(Eye);
	}
	Flicker(static_cast<float>(FMath::Fmod(GetWorld()->GetTimeSeconds(), 1000.0)));
}
