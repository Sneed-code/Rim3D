#include "ImperialDeckSubsystem.h"

#include "FrameCost.h"
#include "HorizonSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "StarshipSubsystem.h"
#include "TerrainDressSubsystem.h"
#include "TerrainSubsystem.h"
#include "TitleStage.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponentCube.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTargetCube.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Starship.h"

DEFINE_LOG_CATEGORY_STATIC(LogImperialDeck, Log, All);

namespace
{
	const TCHAR* const ImperialDeckMeshes = TEXT("/Game/Rim3D/Generated/Imperial/Meshes");
	const TCHAR* const ImperialDeckStarship = TEXT("/Game/Rim3D/Generated/Starship/Meshes");  // the colony's own ship (starship.md)
	const TCHAR* const ImperialDeckSea = TEXT("/Game/Rim3D/Generated/Water/M_Water.M_Water");
	const TCHAR* const ImperialDeckSphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const ImperialDeckPlane = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* const ImperialDeckOutside = TEXT("/Game/Rim3D/Generated/Starship/Materials/M_StarshipOutside.M_StarshipOutside");
	const TCHAR* const ImperialDeckClouds = TEXT("/Game/Rim3D/Generated/Starship/Materials/M_StarshipClouds.M_StarshipClouds");
	const FVector ImperialDeckEye(4850.0, 2130.0, 620.0);       // the pilot's eye on the starship's deck
	const FVector ImperialDeckHullEye(0.0, 730.0, 930.0);       // the same place in the frame of the hull's models
	constexpr double ImperialDeckDomeM = 600.0;                 // as wide as that, round the eye
	constexpr double ImperialDeckCloudsCm = -26000.0;
	constexpr double ImperialDeckSheetM = 20000.0;
	constexpr double ImperialDeckLumens = 60.0;      // for a watt of the preview's lamps, as in UImperialShipSubsystem
	constexpr double ImperialDeckSeaCm = -28000.0;   // how far down the sea is
	constexpr int32 ImperialDeckLit[] = {24, 40, 64, 96};  // real lamps on Low, Medium, High, Ultra; the others only glow
	constexpr float ImperialDeckLampReachCm = 1400.0f;

	/** The numbers of an array; empty unless there are Count of them. */
	TArray<double> ImperialDeckNumbers(const TSharedPtr<FJsonObject>& Row, const TCHAR* Key, int32 Count)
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
	FTransform ImperialDeckPlace(const TArray<double>& M)
	{
		return FTransform(FMatrix(FVector(M[0], M[4], M[8]), FVector(M[1], M[5], M[9]), FVector(M[2], M[6], M[10]), FVector(M[3], M[7], M[11]) * 100.0));
	}
}

bool UImperialDeckSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UImperialDeckSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UImperialDeckSubsystem, STATGROUP_Tickables);
}

void UImperialDeckSubsystem::Hide()
{
	ClearOutside();
	if (Stage)
	{
		Stage->Destroy();
	}
	Stage = nullptr;
	Sea = nullptr;
	bOwnShip = false;
	Lights.Reset();
	Lamps.Reset();
	Stats = FImperialDeckStats();
	ShownTile = -1;
	ShownQuality = -1;
}

void UImperialDeckSubsystem::HideLand(bool bHidden)
{
	if (!bHidden && !bLandHidden)
	{
		return;
	}
	bLandHidden = bHidden;
	// Again every tick while aboard: each of them makes its actor anew when the map or a setting changes.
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

UStaticMeshComponent* UImperialDeckSubsystem::AddOutside(const TCHAR* Mesh, UMaterialInterface* Material, const FVector& At, const FVector& Scale)
{
	UStaticMesh* const Shape = LoadObject<UStaticMesh>(nullptr, Mesh);
	if (!Shape || !Material || !Stage)
	{
		return nullptr;
	}
	UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Stage);
	Part->SetStaticMesh(Shape);
	Part->SetMaterial(0, Material);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(false);
	Part->SetupAttachment(Stage->GetRootComponent());
	Part->SetRelativeLocation(At);
	Part->SetRelativeScale3D(Scale);
	Part->RegisterComponent();
	return Part;
}

EStarshipOutside UImperialDeckSubsystem::WhereIs(const colony::Sim& Colony) const
{
	const colony::StarshipState& Ship = Colony.starship().state();
	if (Ship.orbit)
	{
		return EStarshipOutside::Orbit;
	}
	const colony::Sim* const Map = Ship.craftMap < 0 ? &Colony : Colony.otherMap(Ship.craftMap);
	const colony::Aircraft* const Craft = Map ? Map->aircraft().find(Ship.craft) : nullptr;
	if (Craft && (Craft->phase == colony::AircraftPhase::Lifting || Craft->phase == colony::AircraftPhase::Flying || Craft->phase == colony::AircraftPhase::Landing))
	{
		return EStarshipOutside::Clouds;
	}
	return bRound ? EStarshipOutside::Ground : EStarshipOutside::Nothing;
}

void UImperialDeckSubsystem::RememberOutside(const colony::Sim& Next)
{
	const colony::ShipDeck* const Deck = Next.shipDeck();
	if (Deck && Deck->rules == colony::kStarshipDeck)
	{
		TakeOutside();
	}
}

bool UImperialDeckSubsystem::TakeOutside()
{
	const UStarshipSubsystem* const Ship = GetWorld()->GetSubsystem<UStarshipSubsystem>();
	FTransform Frame;
	TArray<AActor*> Own;
	bRound = false;
	if (!Ship || !Ship->GetModelFrame(Frame, Own))
	{
		return false;
	}
	const double Start = FPlatformTime::Seconds();
	const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const int32 Side = Sky && Sky->GetQualityLevel() <= 0 ? 512 : 1024;
	if (!Round || Round->SizeX != Side)
	{
		Round = NewObject<UTextureRenderTargetCube>(this);
		Round->Init(static_cast<uint32>(Side), PF_FloatRGBA);
	}
	AActor* const Holder = GetWorld()->SpawnActor<AActor>();
	if (!Holder)
	{
		return false;
	}
	USceneCaptureComponentCube* const Capture = NewObject<USceneCaptureComponentCube>(Holder);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;  // the light itself: the camera's own exposure comes on top
	Capture->TextureTarget = Round;
	Capture->HiddenActors = Own;
	Capture->SetWorldLocation(Frame.TransformPosition(ImperialDeckHullEye));
	Capture->RegisterComponent();
	Capture->CaptureScene();
	Holder->Destroy();
	RoundTurn = Frame.GetRotation();
	RoundLux = Sky ? Sky->GetState().GroundLux : 0.0f;
	bRound = true;
	UE_LOG(LogImperialDeck, Display, TEXT("The view from the starship's bridge: %d pixels a side, %.1f ms"), Side, (FPlatformTime::Seconds() - Start) * 1000.0);
	return true;
}

void UImperialDeckSubsystem::ClearOutside()
{
	for (const TObjectPtr<UStaticMeshComponent>& Part : {Dome, CloudSea})
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	Dome = nullptr;
	DomeLook = nullptr;
	CloudSea = nullptr;
	if (Orbit)
	{
		Orbit->Destroy();
	}
	Orbit = nullptr;
	if (bHeldSky)
	{
		bHeldSky = false;
		if (USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetStageMode(false);
		}
	}
	if (Sea)
	{
		Sea->SetVisibility(true);
	}
	Outside = EStarshipOutside::Nothing;
}

void UImperialDeckSubsystem::ShowOutside(EStarshipOutside What)
{
	if (What == Outside || !Stage)
	{
		return;
	}
	ClearOutside();
	Outside = What;
	const FVector Base = Stage->GetActorLocation();
	if (What == EStarshipOutside::Ground && Round)
	{
		// Everything the picture shows is taken as far away, so it stays put behind the panes wherever the camera goes.
		UMaterialInterface* const Look = LoadObject<UMaterialInterface>(nullptr, ImperialDeckOutside, nullptr, LOAD_NoWarn | LOAD_Quiet);
		DomeLook = Look ? UMaterialInstanceDynamic::Create(Look, this) : nullptr;
		if (DomeLook)
		{
			DomeLook->SetTextureParameterValue(TEXT("Round"), Round);
			// The deck's models stand unturned, the ship's stood as RoundTurn: the deck's axes in the world of the picture.
			DomeLook->SetVectorParameterValue(TEXT("AxisX"), FLinearColor(RoundTurn.GetAxisX()));
			DomeLook->SetVectorParameterValue(TEXT("AxisY"), FLinearColor(RoundTurn.GetAxisY()));
			DomeLook->SetVectorParameterValue(TEXT("AxisZ"), FLinearColor(RoundTurn.GetAxisZ()));
		}
		Dome = AddOutside(ImperialDeckSphere, DomeLook, ImperialDeckEye, FVector(ImperialDeckDomeM));
	}
	else if (What == EStarshipOutside::Clouds)
	{
		// The real sky with its own clouds stays; under the ship lies a sea of cloud that slides past.
		CloudSea = AddOutside(ImperialDeckPlane, LoadObject<UMaterialInterface>(nullptr, ImperialDeckClouds, nullptr, LOAD_NoWarn | LOAD_Quiet),
			FVector(0.0, 0.0, ImperialDeckCloudsCm), FVector(ImperialDeckSheetM, ImperialDeckSheetM, 1.0));
	}
	else if (What == EStarshipOutside::Orbit)
	{
		// The planet and the galaxy of the title screen, with their own sun; the sky of the ground steps aside.
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Orbit = GetWorld()->SpawnActor<ATitleStage>(Base + ImperialDeckEye - FVector(0.0, 0.0, 138.0), FRotator(0.0, -90.0, 0.0), Params);  // the bow points to -Y
		if (Orbit)
		{
			Orbit->BuildOutside();
		}
		if (USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetStageMode(true);
			bHeldSky = true;
		}
	}
	if (Sea)
	{
		Sea->SetVisibility(What == EStarshipOutside::Nothing);
	}
}

bool UImperialDeckSubsystem::Show(const FString& Plan, const FVector& Origin, int32 Quality)
{
	Hide();
	const double Start = FPlatformTime::Seconds();
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/ships"), Plan + TEXT(".json")));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogImperialDeck, Error, TEXT("Cannot read %s"), *File);
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Pieces = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* LampRows = nullptr;
	if (!Root->TryGetArrayField(TEXT("pieces"), Pieces) || !Root->TryGetArrayField(TEXT("lamps"), LampRows))
	{
		UE_LOG(LogImperialDeck, Error, TEXT("%s is not a deck plan"), *File);
		return false;
	}

	FString Whose;
	const TCHAR* const Folder = Root->TryGetStringField(TEXT("ship"), Whose) && Whose == TEXT("starship") ? ImperialDeckStarship : ImperialDeckMeshes;

	bOwnShip = Folder == ImperialDeckStarship;
	Stage = GetWorld()->SpawnActor<AActor>();
	USceneComponent* const Base = NewObject<USceneComponent>(Stage);
	Base->SetMobility(EComponentMobility::Movable);
	Stage->SetRootComponent(Base);
	Base->RegisterComponent();
	Stage->SetActorLocation(Origin);

	TMap<FString, TArray<FTransform>> Places;
	for (const TSharedPtr<FJsonValue>& Value : *Pieces)
	{
		const TSharedPtr<FJsonObject> Row = Value->AsObject();
		const TArray<double> At = ImperialDeckNumbers(Row, TEXT("at"), 12);
		if (At.Num() == 12)
		{
			Places.FindOrAdd(Row->GetStringField(TEXT("model"))).Add(ImperialDeckPlace(At));
		}
	}
	for (const TPair<FString, TArray<FTransform>>& Kind : Places)
	{
		const FString Package = FString(Folder) / Kind.Key;
		UStaticMesh* const Mesh = FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Kind.Key)) : nullptr;
		if (!Mesh)
		{
			Stats.Missing.AddUnique(Kind.Key);
			continue;
		}
		UInstancedStaticMeshComponent* const Component = NewObject<UInstancedStaticMeshComponent>(Stage);
		Component->SetStaticMesh(Mesh);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // the sim decides who walks and what is hit
		Component->SetCanEverAffectNavigation(false);
		Component->SetupAttachment(Base);
		Component->RegisterComponent();
		Component->AddInstances(Kind.Value, false, false, false);
		++Stats.Kinds;
		Stats.Instances += Kind.Value.Num();
	}

	// The sea, far below: what one sees from the hangar's mouth and the bridge.
	Sea = AddOutside(ImperialDeckPlane, LoadObject<UMaterialInterface>(nullptr, ImperialDeckSea), FVector(0.0, 0.0, ImperialDeckSeaCm), FVector(ImperialDeckSheetM, ImperialDeckSheetM, 1.0));

	for (const TSharedPtr<FJsonValue>& Value : *LampRows)
	{
		const TSharedPtr<FJsonObject> Row = Value->AsObject();
		const TArray<double> At = ImperialDeckNumbers(Row, TEXT("at"), 3);
		const TArray<double> Way = ImperialDeckNumbers(Row, TEXT("way"), 3);
		const TArray<double> Colour = ImperialDeckNumbers(Row, TEXT("colour"), 3);
		const TArray<double> Size = ImperialDeckNumbers(Row, TEXT("size"), 2);
		if (At.IsEmpty() || Way.IsEmpty() || Colour.IsEmpty() || Size.IsEmpty())
		{
			continue;
		}
		FLamp Lamp;
		Lamp.At = Origin + FVector(At[0], At[1], At[2]) * 100.0;
		Lamp.Way = FVector(Way[0], Way[1], Way[2]).Rotation();
		Lamp.Colour = FLinearColor(static_cast<float>(Colour[0]), static_cast<float>(Colour[1]), static_cast<float>(Colour[2]));
		Lamp.Lumens = static_cast<float>(Row->GetNumberField(TEXT("watts")) * ImperialDeckLumens);
		Lamp.SourceCm = static_cast<float>(FMath::Clamp(FMath::Max(Size[0], Size[1]) * 25.0, 4.0, 40.0));
		Lamps.Add(Lamp);
	}
	Stats.Lamps = Lamps.Num();
	const int32 Real = FMath::Min(ImperialDeckLit[FMath::Clamp(Quality, 0, 3)], Lamps.Num());
	for (int32 I = 0; I < Real; ++I)
	{
		USpotLightComponent* const Light = NewObject<USpotLightComponent>(Stage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetInnerConeAngle(20.0f);
		Light->SetOuterConeAngle(80.0f);
		Light->SetAttenuationRadius(ImperialDeckLampReachCm);
		Light->SetupAttachment(Base);
		Light->RegisterComponent();
		Lights.Add(Light);
	}
	SinceLamps = 1.0f;
	Stats.DrawMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogImperialDeck, Display, TEXT("%s, setting %d: %d pieces of %d kinds, %d lamps (%d real), %.0f ms; missing: %s"), *Plan, Quality, Stats.Instances, Stats.Kinds,
		Stats.Lamps, Real, Stats.DrawMs, *FString::Join(Stats.Missing, TEXT(" ")));
	return true;
}

void UImperialDeckSubsystem::LightNearest()
{
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (Lights.IsEmpty() || !Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	Lamps.Sort([&Eye](const FLamp& A, const FLamp& B) { return FVector::DistSquared(A.At, Eye) < FVector::DistSquared(B.At, Eye); });
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		const FLamp& Lamp = Lamps[I];
		Lights[I]->SetWorldLocationAndRotation(Lamp.At, Lamp.Way);
		Lights[I]->SetLightColor(Lamp.Colour);
		Lights[I]->SetIntensity(Lamp.Lumens);
		Lights[I]->SetSourceRadius(Lamp.SourceCm);
	}
	Stats.LitLamps = Lights.Num();
}

void UImperialDeckSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("imperial deck");
	Super::Tick(DeltaTime);
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	const colony::ShipDeck* const Any = Viewed ? Viewed->shipDeck() : nullptr;
	const colony::ShipDeck* const Deck = Any && Any->rules != colony::kTempleDeck ? Any : nullptr;  // the temple: UGreatTempleSubsystem
	HideLand(Deck != nullptr);
	if (!Deck)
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
	if (Tile != ShownTile || Quality != ShownQuality)
	{
		Show(UTF8_TO_TCHAR(Deck->plan.c_str()), Bridge->SimToWorld(0.0f, 0.0f, 0), Quality);
		ShownTile = Tile;  // after Show, which forgets them; also when it failed, so that it isn't tried every frame
		ShownQuality = Quality;
	}
	const colony::Sim* const Colony = Bridge->GetColonySim();
	if (bOwnShip && Colony)
	{
		ShowOutside(WhereIs(*Colony));
	}
	if (DomeLook && RoundLux > 0.0f && Sky)
	{
		// The picture was taken at another hour: it brightens and darkens with the day.
		DomeLook->SetScalarParameterValue(TEXT("Level"), FMath::Clamp(Sky->GetState().GroundLux / RoundLux, 0.0f, 20.0f));
	}
	SinceLamps += DeltaTime;
	if (SinceLamps >= 0.25f)
	{
		SinceLamps = 0.0f;
		LightNearest();
	}
}
