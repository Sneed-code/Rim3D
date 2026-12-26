#include "StarshipSubsystem.h"

#include "AircraftSubsystem.h"
#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "GunFlashSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "ShipDraw.h"
#include "SimSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/GunFlash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Starship.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogStarship, Log, All);

namespace
{
	const TCHAR* const StarshipMeshes = TEXT("/Game/Rim3D/Generated/Starship/Meshes");
	constexpr double StarshipBowCm = 3500.0;       // the middle of the hull behind its bow, as in StarshipFlight.cpp
	constexpr double StarshipMiddleCm = 750.0;     // the middle of the hull over the ground it stands on
	constexpr float StarshipHidden = 0.0001f;
	constexpr double StarshipAimFarCm = 40000.0;
	constexpr float StarshipOrbitSeconds = 1.5f;   // the key held this long, so nobody leaves by a slip
	constexpr double StarshipLumens = 60.0;        // as the imperial cruiser's lamps, to be tuned in the first pictures
	// The drawn card for a nozzle of radius 1 m (tools/imperial/scene.py, jets()).
	constexpr double StarshipFallSeconds = 14.0;
	constexpr double StarshipJetWidth = 6.45;
	constexpr double StarshipJetLength = 6.45 * 207.0 / 71.0 * 1.3;

	/** The part of the battery a point of the ship lies in (its box, a little larger), or none. */
	int32 StarshipPartAt(const colony::ShipBattery& Battery, const colony::ShipPoint& At, const char* PieceName)
	{
		for (int32 Index = 0; Index < static_cast<int32>(Battery.partCount()); ++Index)
		{
			const colony::ShipHullPart& Part = Battery.part(Index);
			const double Across = (At.x - Part.at.x) * (Part.mirror ? -1.0 : 1.0);
			const double Along = At.y - Part.at.y;
			if (Part.piece == PieceName && Across > Part.lo.x - 0.5 && Across < Part.hi.x + 0.5 && Along > Part.lo.y - 0.5 && Along < Part.hi.y + 0.5)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	UStaticMesh* StarshipMesh(const FString& Name)
	{
		const FString Package = FString(StarshipMeshes) / Name;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	}

	/** A place of the models' frame as one transform; a mirrored piece gets the flip on its own x. */
	FTransform StarshipPlace(const colony::ShipFrame& Frame)
	{
		bool bMirror = false;
		const FTransform At = ShipDraw::Transform(Frame, bMirror);
		if (!bMirror)
		{
			return At;
		}
		// ShipDraw gives the piece as it stands before a flip of the ship's x: do that flip here, as a flip of the piece's own.
		const FMatrix Flip = FScaleMatrix(FVector(-1.0, 1.0, 1.0));
		const FMatrix World = At.ToMatrixWithScale() * Flip;
		const FMatrix Turned = Flip * World;  // no longer mirrored: a plain turn
		FTransform Out(Turned);
		const FVector Size = Out.GetScale3D();
		Out.SetScale3D(FVector(-Size.X, Size.Y, Size.Z));
		return Out;
	}
}

bool UStarshipSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UStarshipSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UStarshipSubsystem, STATGROUP_Tickables);
}

void UStarshipSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UStarshipSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

void UStarshipSubsystem::Clear()
{
	if (Stage)
	{
		Stage->Destroy();
	}
	Stage = nullptr;
	Model = nullptr;
	Jets = nullptr;
	JetLights.Reset();
	Pieces.Reset();
	Fires.Reset();
	Loose.Reset();  // their components went with the stage
	PartsNow.Reset();
	SparkWait.Reset();
	Stats = FStarshipStats();
	MainNow = 0.0f;
	LiftNow = 0.0f;
}

bool UStarshipSubsystem::IsStarship(const USimSubsystem& Source, const colony::AircraftView& View)
{
	const colony::Sim* const Map = Source.GetSim();
	const colony::AircraftSpec* const Spec = Map ? Map->aircraft().spec(View.def) : nullptr;
	return Spec && Spec->landLength > 0.0f;
}

void UStarshipSubsystem::AddPiece(const FString& Name, const colony::ShipFrame& Frame, const FPiece& Like)
{
	UStaticMesh* const Mesh = StarshipMesh(Name);
	if (!Mesh)
	{
		Stats.Missing.AddUnique(Name);
		return;
	}
	FPiece& Piece = Pieces.Add_GetRef(Like);
	Piece.Mesh = NewObject<UStaticMeshComponent>(Stage);
	Piece.Mesh->SetStaticMesh(Mesh);
	Piece.Mesh->SetMobility(EComponentMobility::Movable);
	Piece.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece.Mesh->SetCanEverAffectNavigation(false);
	Piece.Mesh->SetupAttachment(Model);
	Piece.Mesh->SetRelativeTransform(StarshipPlace(Frame));
	Piece.Size = Piece.Mesh->GetRelativeScale3D();
	Piece.Mesh->SetVisibility(false);
	Piece.Mesh->RegisterComponent();
	++Stats.Pieces;
}

bool UStarshipSubsystem::Build(const USimSubsystem& Source)
{
	const std::shared_ptr<const colony::DefDatabase> Defs = Source.GetDefs();
	const colony::Sim* const Colony = Source.GetColonySim();
	if (!Defs || !Colony)
	{
		return false;
	}
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/ships/starship.json")));
	FString Text;
	TSharedPtr<FJsonObject> Layout;
	std::string Why;
	const std::string& Kind = Colony->starship().rules().battery;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Layout) || !Layout.IsValid() ||
		!Battery.load(*Defs, Kind, Why))
	{
		UE_LOG(LogStarship, Error, TEXT("The starship cannot be drawn: %s %s"), *File, UTF8_TO_TCHAR(Why.c_str()));
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Stage = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* const Root = NewObject<USceneComponent>(Stage);
	Root->SetMobility(EComponentMobility::Movable);
	Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	// The models' bow is at y 0 looking along -y: turned so that it looks along the actor's +X, and moved so that the middle is over it.
	Model = NewObject<USceneComponent>(Stage);
	Model->SetMobility(EComponentMobility::Movable);
	Model->SetupAttachment(Root);
	Model->SetRelativeLocationAndRotation(FVector(StarshipBowCm, 0.0, 0.0), FRotator(0.0, 90.0, 0.0));
	Model->RegisterComponent();

	const colony::StarshipSystem& Ship = Colony->starship();
	TMap<FString, int32> Seen;  // pieces of one model stand in the same order in the battery
	const auto Hull = [this, &Ship, &Layout, &Seen](const TCHAR* Field, bool bScaffold)
	{
		for (const TSharedPtr<FJsonValue>& Row : Layout->GetArrayField(Field))
		{
			const TSharedPtr<FJsonObject> Entry = Row->AsObject();
			const FString Name = Entry->GetStringField(TEXT("model"));
			FPiece Like;
			Like.Section = Ship.sectionIndex(std::string(TCHAR_TO_UTF8(*Entry->GetStringField(TEXT("section")))));
			Like.bScaffold = bScaffold;
			Like.bLeg = Name == TEXT("SS_Leg");
			int32 Nth = Seen.FindOrAdd(Name)++;
			for (int32 Part = static_cast<int32>(Battery.gunCount()); Part < static_cast<int32>(Battery.partCount()) && !bScaffold; ++Part)
			{
				if (Name == UTF8_TO_TCHAR(Battery.part(Part).piece.c_str()) && Nth-- == 0)
				{
					Like.Lost = Part;
				}
			}
			AddPiece(Name, ShipDraw::Frame(Entry->GetArrayField(TEXT("at"))), Like);
		}
	};
	Hull(TEXT("pieces"), false);
	Hull(TEXT("scaffold"), true);

	const int32 Plating = Ship.sectionIndex("plating");
	const TSharedPtr<FJsonObject> Kinds = Layout->GetObjectField(TEXT("gunParts"));
	for (int32 Gun = 0; Gun < static_cast<int32>(Battery.gunCount()); ++Gun)
	{
		const FString Base(UTF8_TO_TCHAR(Battery.kindOf(Gun).defName.c_str()));
		const TSharedPtr<FJsonObject>* Parts = nullptr;
		if (!Kinds->TryGetObjectField(Base, Parts))
		{
			Stats.Missing.AddUnique(Base);
			continue;
		}
		for (const auto& Entry : (*Parts)->Values)
		{
			const FString Name(Entry.Key);
			FString Mesh;
			FPiece Like;
			Like.Section = Plating;
			Like.Gun = Gun;
			Like.Lost = Gun;  // the guns come first among the parts
			Like.Part = Name == TEXT("Yaw") ? colony::ShipGunPiece::Yaw : (Name == TEXT("Pitch") ? colony::ShipGunPiece::Pitch
				: (Name.StartsWith(TEXT("Barrel")) ? colony::ShipGunPiece::Barrel : colony::ShipGunPiece::Base));
			Like.Barrel = Like.Part == colony::ShipGunPiece::Barrel ? FMath::Max(FCString::Atoi(*Name.Mid(6)) - 1, 0) : 0;
			if (Entry.Value->AsObject()->TryGetStringField(TEXT("model"), Mesh) && !Mesh.IsEmpty() && Like.Barrel < static_cast<int32>(Battery.kindOf(Gun).muzzles.size()))
			{
				AddPiece(Mesh, Battery.frameOf(Gun, Like.Part, Like.Barrel), Like);
			}
		}
	}

	// The torn places, seen once what stood on them is gone.
	const TArray<TSharedPtr<FJsonValue>>* Stumps = nullptr;
	if (Layout->TryGetArrayField(TEXT("stumps"), Stumps))
	{
		for (const TSharedPtr<FJsonValue>& Row : *Stumps)
		{
			const TSharedPtr<FJsonObject> Entry = Row->AsObject();
			const FString Gone = Entry->GetStringField(TEXT("lost"));
			FPiece Like;
			Like.Section = Plating;
			Like.bTorn = true;
			for (int32 Part = 0; Part < static_cast<int32>(Battery.partCount()); ++Part)
			{
				const colony::ShipHullPart& Of = Battery.part(Part);
				const FString Name = Of.gun ? FString(UTF8_TO_TCHAR(Battery.mount(Part).name.c_str()))
					: FString(UTF8_TO_TCHAR(Of.piece.c_str())) + (Of.mirror ? TEXT("Starboard") : TEXT("Port"));
				Like.Lost = Name == Gone ? Part : Like.Lost;
			}
			if (Like.Lost != INDEX_NONE)
			{
				AddPiece(TEXT("SS_Torn"), ShipDraw::Frame(Entry->GetArrayField(TEXT("at"))), Like);
			}
		}
	}

	for (const TSharedPtr<FJsonValue>& Row : Layout->GetArrayField(TEXT("fire")))
	{
		const TSharedPtr<FJsonObject> Entry = Row->AsObject();
		FJet& Jet = Fires.AddDefaulted_GetRef();
		const colony::ShipPoint Mouth = ShipDraw::Point(Entry->GetArrayField(TEXT("at")));
		Jet.At = ShipDraw::Local(Mouth);
		Jet.Part = StarshipPartAt(Battery, Mouth, "SS_Engine");
		Jet.Radius = Entry->GetNumberField(TEXT("radius"));
		Jet.Power = static_cast<float>(Entry->GetNumberField(TEXT("power")));
		Jet.bLift = Entry->GetStringField(TEXT("way")) == TEXT("down");
		Jet.Way = Jet.bLift ? -FVector::ZAxisVector : FVector::YAxisVector;
	}
	if (UStaticMesh* const Card = StarshipMesh(TEXT("IS_JetCard")))
	{
		Jets = NewObject<UInstancedStaticMeshComponent>(Stage);
		Jets->SetStaticMesh(Card);
		Jets->SetMobility(EComponentMobility::Movable);
		Jets->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Jets->SetCanEverAffectNavigation(false);
		Jets->SetCastShadow(false);
		Jets->SetNumCustomDataFloats(2);
		Jets->SetupAttachment(Model);
		Jets->RegisterComponent();
		for (int32 I = 0; I < Fires.Num(); ++I)
		{
			Jets->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(StarshipHidden)));
			Jets->SetCustomDataValue(I, 0, FMath::Frac(I * 19.0f / 64.0f), false);  // every engine at another moment
		}
	}
	else
	{
		Stats.Missing.AddUnique(TEXT("IS_JetCard"));
	}
	for (const FJet& Jet : Fires)
	{
		UPointLightComponent* const Light = NewObject<UPointLightComponent>(Stage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(FLinearColor(0.45f, 0.72f, 1.0f));
		Light->SetAttenuationRadius(static_cast<float>(Jet.Radius * 1200.0));
		Light->SetSourceRadius(static_cast<float>(Jet.Radius * 80.0));
		Light->SetupAttachment(Model);
		Light->SetRelativeLocation(Jet.At + Jet.Way * Jet.Radius * 130.0);
		Light->RegisterComponent();
		JetLights.Add(Light);
	}
	UE_LOG(LogStarship, Display, TEXT("Starship: %d pieces; missing: %s"), Stats.Pieces, *FString::Join(Stats.Missing, TEXT(", ")));
	return true;
}

void UStarshipSubsystem::ShowSections(const USimSubsystem& Source, bool bWhole, float Gear)
{
	const std::vector<colony::StarshipView::Section>& Sections = Source.GetCurrentSnapshot().starship.sections;
	const auto Done = [&Sections](int32 Section)
	{
		return Section >= 0 && Section < static_cast<int32>(Sections.size()) && Sections[Section].done >= Sections[Section].units;
	};
	// How much of a section stands, for the frame, which grows with every load.
	bool bPlated = bWhole;
	for (int32 I = 0; I < static_cast<int32>(Sections.size()); ++I)
	{
		bPlated = bPlated || (Sections[I].name == "plating" && Done(I));
	}
	Stats.Shown = 0;
	int32 Scaffold = 0;
	for (FPiece& Piece : Pieces)
	{
		bool bShow = bWhole || Done(Piece.Section);
		if (Piece.bScaffold)
		{
			// The keel lies there from the first load, the frame over it once half of the loads are in.
			const bool bStarted = Piece.Section >= 0 && Piece.Section < static_cast<int32>(Sections.size()) &&
				Sections[Piece.Section].done * 2 >= (Scaffold == 0 ? 1 : Sections[Piece.Section].units);
			bShow = !bPlated && bStarted;
			++Scaffold;
		}
		if (Piece.Lost != INDEX_NONE)
		{
			bShow = bShow && IsOff(Piece.Lost) == Piece.bTorn;
		}
		if (Piece.bLeg)
		{
			bShow = bShow && Gear > 0.05f;
			Piece.Mesh->SetRelativeScale3D(Piece.Size * FVector(1.0, 1.0, FMath::Max(Gear, 0.05f)));
		}
		if (Piece.Mesh->IsVisible() != bShow)
		{
			Piece.Mesh->SetVisibility(bShow);
		}
		Stats.Shown += bShow ? 1 : 0;
	}
}

void UStarshipSubsystem::PoseGuns(const USimSubsystem& Source)
{
	const std::vector<colony::StarshipView::Gun>& Guns = Source.GetCurrentSnapshot().starship.guns;
	std::vector<colony::ShipGunState> States;
	for (size_t Gun = 0; Gun < Battery.gunCount(); ++Gun)
	{
		colony::ShipGunState State = Battery.state(Gun);
		if (Gun < Guns.size())
		{
			State.yaw = Guns[Gun].yaw;
			State.pitch = Guns[Gun].pitch;
			for (size_t Barrel = 0; Barrel < State.barrels.size() && Barrel < Guns[Gun].recoil.size(); ++Barrel)
			{
				State.barrels[Barrel].recoil = Guns[Gun].recoil[Barrel];
			}
		}
		States.push_back(State);
	}
	Battery.restoreGuns(States);
	for (const FPiece& Piece : Pieces)
	{
		if (Piece.Gun != INDEX_NONE && Piece.Part != colony::ShipGunPiece::Base)
		{
			Piece.Mesh->SetRelativeTransform(StarshipPlace(Battery.frameOf(Piece.Gun, Piece.Part, Piece.Barrel)));
		}
	}
}

void UStarshipSubsystem::WatchParts(const USimSubsystem& Source, float DeltaTime)
{
	const std::vector<float>& Parts = Source.GetCurrentSnapshot().starship.parts;
	const bool bFirst = PartsNow.Num() != static_cast<int32>(Parts.size());  // just come into sight: what is gone is gone already
	if (bFirst)
	{
		PartsNow.Init(1.0f, static_cast<int32>(Parts.size()));
		SparkWait.Init(0.0f, static_cast<int32>(Parts.size()));
	}
	UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	Stats.PartsOff = 0;
	for (int32 Part = 0; Part < PartsNow.Num(); ++Part)
	{
		const float Now = Parts[Part];
		if (!bFirst && Now <= 0.0f && PartsNow[Part] > 0.0f)
		{
			ThrowOff(Part);
		}
		PartsNow[Part] = Now;
		Stats.PartsOff += Now <= 0.0f ? 1 : 0;
		if (Now > 0.5f || !Blast || Part >= static_cast<int32>(Battery.partCount()))
		{
			continue;
		}
		// Half shot up it sparks and smokes; so does the torn place for as long as nobody has mended it, only less.
		const FVector At = Model->GetComponentTransform().TransformPosition(ShipDraw::Local(Battery.partMiddle(Part)));
		SparkWait[Part] -= DeltaTime;
		if (Now > 0.0f)
		{
			Blast->AddTrail(At, FVector::UpVector, TEXT("puff"), DeltaTime);
		}
		if (SparkWait[Part] <= 0.0f)
		{
			SparkWait[Part] = Now > 0.0f ? Dice.FRandRange(0.4f, 1.6f) : Dice.FRandRange(2.5f, 7.0f);
			Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, Dice.FRandRange(150.0f, 350.0f), 0.6f);
		}
	}
	FallDown(DeltaTime);
}

void UStarshipSubsystem::ThrowOff(int32 Part)
{
	const colony::ShipPoint Middle = Battery.partMiddle(Part);
	const FVector At = Model->GetComponentTransform().TransformPosition(ShipDraw::Local(Middle));
	// Its models hang on one point in its middle, so that it tumbles as one.
	USceneComponent* const Root = NewObject<USceneComponent>(Stage);
	Root->SetMobility(EComponentMobility::Movable);
	Root->RegisterComponent();
	Root->SetWorldLocation(At);
	for (const FPiece& Piece : Pieces)
	{
		if (Piece.Lost != Part || Piece.bTorn)
		{
			continue;
		}
		UStaticMeshComponent* const Copy = NewObject<UStaticMeshComponent>(Stage);
		Copy->SetStaticMesh(Piece.Mesh->GetStaticMesh());
		Copy->SetMobility(EComponentMobility::Movable);
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetCanEverAffectNavigation(false);
		Copy->RegisterComponent();
		Copy->SetWorldTransform(Piece.Mesh->GetComponentTransform());
		Copy->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
	}
	const colony::ShipHullPart& Of = Battery.part(Part);
	const FVector Half = FVector(Of.hi.x - Of.lo.x, Of.hi.y - Of.lo.y, Of.hi.z - Of.lo.z) * Of.size * 50.0;
	FLoose& Off = Loose.AddDefaulted_GetRef();
	Off.Root = Root;
	Off.Part = Part;
	Off.RestCm = static_cast<float>(FMath::Min3(Half.X, Half.Y, Half.Z) * 0.8);
	Off.SizeM = static_cast<float>(Half.GetMax() / 100.0);
	// Away from the ship's long middle line, a little up, and turning over; the heavy ones slowly.
	const FVector Out = Model->GetComponentTransform().TransformVectorNoScale(ShipDraw::Way({Middle.x, 0.0, Middle.z - 6.0}).GetSafeNormal());
	const double Light = 1.0 / FMath::Max(1.0, Off.SizeM * 0.4);
	Off.Velocity = (Out * Dice.FRandRange(3.0f, 6.0f) + FVector(0.0, 0.0, Dice.FRandRange(1.0f, 3.0f))) * 100.0 * Light;
	Off.Axis = Dice.GetUnitVector();
	Off.Spin = Dice.FRandRange(0.6f, 2.0f) * static_cast<float>(Light);
	if (UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->SpawnSmallBurst(At, FMath::Clamp(Off.SizeM * 0.6f, 0.8f, 2.0f));
		Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, FMath::Clamp(Off.SizeM * 250.0f, 400.0f, 1500.0f), 1.2f);
	}
}

void UStarshipSubsystem::FallDown(float DeltaTime)
{
	UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	Stats.PartsLain = 0;
	for (int32 I = Loose.Num() - 1; I >= 0; --I)
	{
		FLoose& Off = Loose[I];
		USceneComponent* const Root = Off.Root.Get();
		Off.Age += DeltaTime;
		// Back on the ship, or fallen out of the world: gone from here.
		if (!Root || !IsOff(Off.Part) || (!Off.bLies && Off.Age > StarshipFallSeconds))
		{
			if (Root)
			{
				TArray<USceneComponent*> Hanging;
				Root->GetChildrenComponents(true, Hanging);
				for (USceneComponent* const Child : Hanging)
				{
					Child->DestroyComponent();
				}
				Root->DestroyComponent();
			}
			Loose.RemoveAtSwap(I);
			continue;
		}
		if (Off.bLies)
		{
			++Stats.PartsLain;
			continue;
		}
		const FVector From = Root->GetComponentLocation();
		Off.Velocity.Z = FMath::Max(Off.Velocity.Z - 981.0 * DeltaTime, -9000.0);
		const FVector To = From + Off.Velocity * DeltaTime;
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(StarshipFall), false);
		Query.AddIgnoredActor(Stage);
		const FVector Rest(0.0, 0.0, Off.RestCm);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To - Rest, ECC_Visibility, Query))
		{
			Root->SetWorldLocationAndRotation(To, FQuat(Off.Axis, Off.Spin * DeltaTime) * Root->GetComponentQuat());
			if (Blast && Off.Age < 4.0f)
			{
				Blast->AddTrail(To, -Off.Velocity.GetSafeNormal(), TEXT("puff"), DeltaTime);
			}
			continue;
		}
		// Down: it stays lying there until it is mended.
		Off.bLies = true;
		Root->SetWorldLocation(Hit.ImpactPoint + Rest);
		if (Blast)
		{
			Blast->SpawnSmallBurst(Hit.ImpactPoint, FMath::Clamp(Off.SizeM, 1.0f, 2.0f));
			Blast->AddDirtImpact(Hit.ImpactPoint, Hit.ImpactNormal, 6.0f);
		}
	}
}

void UStarshipSubsystem::DrawJets(float Main, float Lift)
{
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	const FVector Eye = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const FVector EyeHere = Model->GetComponentTransform().InverseTransformPosition(Eye);
	TArray<FTransform> Cards;
	for (int32 I = 0; I < Fires.Num(); ++I)
	{
		const FJet& Jet = Fires[I];
		const float Power = IsOff(Jet.Part) ? 0.0f : (Jet.bLift ? Lift : Main) * Jet.Power;
		// A weak fire is short; the lift engines' is stubby even at full.
		const double Length = Jet.Radius * StarshipJetLength * (Jet.bLift ? 0.55 : 1.0) * (0.35 + 0.65 * FMath::Min(Power, 1.0f));
		Cards.Add(Power > 0.01f ? ShipDraw::Card(Jet.At, Jet.Way, EyeHere, Jet.Radius * StarshipJetWidth, Length)
								: FTransform(FQuat::Identity, FVector::ZeroVector, FVector(StarshipHidden)));
		if (Jets)
		{
			Jets->SetCustomDataValue(I, 1, Power, false);
		}
		JetLights[I]->SetIntensity(static_cast<float>(160.0 * Jet.Radius * Jet.Radius * Power * StarshipLumens));
	}
	if (Jets && !Cards.IsEmpty())
	{
		Jets->BatchUpdateInstancesTransforms(0, Cards, false, true, true);
	}
}

void UStarshipSubsystem::OrbitKey(USimSubsystem& Source, const colony::AircraftView* Craft, float DeltaTime)
{
	const UProtagonistSubsystem* const Me = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	const bool bPilot = Craft && Me && Me->IsDirectMode() && Craft->rider != colony::kNoEntity && Craft->rider == Me->GetControlled() &&
		Craft->phase == static_cast<uint8>(colony::AircraftPhase::Flying);
	const bool bHeld = bPilot && Player && !Rim3DKeys::AreGameKeysBlocked() && Rim3DKeys::IsDown(Player, ERim3DAction::ToOrbit);
	const float Before = OrbitHeld;
	// Sent once when the hold is full; it stays full until the key is let go.
	OrbitHeld = bHeld ? FMath::Min(OrbitHeld + DeltaTime / StarshipOrbitSeconds, 1.0f) : 0.0f;
	if (OrbitHeld >= 1.0f && Before < 1.0f)
	{
		colony::StarshipCommand Up;
		Up.action = "ToOrbit";
		Source.Submit(Up);
	}
}

void UStarshipSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("starship");
	Super::Tick(DeltaTime);
	USimSubsystem* const Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		Clear();
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		bTried = false;
		Clear();
	}
	const colony::StarshipView& Ship = Source->GetCurrentSnapshot().starship;
	const colony::AircraftView* Craft = nullptr;
	for (const colony::AircraftView& View : Source->GetCurrentSnapshot().aircraft)
	{
		if (IsStarship(*Source, View))
		{
			Craft = &View;
			break;
		}
	}
	const bool bDock = !Craft && Ship.stage == static_cast<uint8>(colony::StarshipStage::Building) && Source->GetViewedTile() < 0;
	Stats.bInDock = bDock;
	Stats.bFlying = Craft != nullptr;
	OrbitKey(*Source, Craft, DeltaTime);
	if (!Craft && !bDock)
	{
		if (Stage)
		{
			Clear();
		}
		bTried = false;
		return;
	}
	if (!Stage)
	{
		if (bTried)
		{
			return;
		}
		bTried = true;
		if (!Build(*Source))
		{
			return;
		}
	}

	if (bDock)
	{
		Stage->SetActorLocationAndRotation(Source->SimToWorld(Ship.dockX, Ship.dockY, 0), FRotator(0.0, FMath::RadiansToDegrees(Ship.dockYaw), 0.0));
		ShowSections(*Source, false, 1.0f);
		DrawJets(0.0f, 0.0f);
		return;
	}
	const colony::AircraftView* Before = nullptr;
	for (const colony::AircraftView& View : Source->GetPreviousSnapshot().aircraft)
	{
		Before = View.id == Craft->id ? &View : Before;
	}
	Stage->SetActorTransform(UAircraftSubsystem::MachineFrame(*Craft, Before, Source->GetBlendAlpha(), *Source));
	WatchParts(*Source, DeltaTime);
	ShowSections(*Source, true, Craft->gear);
	PoseGuns(*Source);
	// The lift engines hold it up when it is slow, the main ones push it; both only as far as they have wound up.
	const float Speed = FMath::Sqrt(FMath::Square(Craft->vx) + FMath::Square(Craft->vy));
	const float Fast = FMath::Clamp(Speed / 45.0f, 0.0f, 1.0f);
	const bool bUp = Craft->z - Craft->ground > 0.3f;
	const float WantLift = Craft->spin * (bUp ? FMath::Lerp(1.0f, 0.15f, Fast) + FMath::Clamp(Craft->vz * 0.05f, 0.0f, 0.4f) : 0.45f);
	const float WantMain = Craft->spin * (bUp ? FMath::Lerp(0.12f, 1.0f, Fast) + FMath::Clamp(Craft->vz * 0.04f, 0.0f, 0.6f) : 0.05f);
	LiftNow = FMath::FInterpTo(LiftNow, WantLift, DeltaTime, 3.0f);
	MainNow = FMath::FInterpTo(MainNow, WantMain, DeltaTime, 2.0f);
	DrawJets(MainNow, LiftNow);
}

bool UStarshipSubsystem::GetModelFrame(FTransform& OutFrame, TArray<AActor*>& OutActors) const
{
	if (!Stage || !Model || !Stats.bFlying)
	{
		return false;
	}
	OutFrame = Model->GetComponentTransform();
	OutActors.Add(Stage);
	return true;
}

bool UStarshipSubsystem::GetPilotView(colony::Entity Pawn, FVector& OutMiddle) const
{
	const USimSubsystem* const Source = Bridge.Get();
	if (!Source || !Stage || Pawn == colony::kNoEntity)
	{
		return false;
	}
	for (const colony::AircraftView& View : Source->GetCurrentSnapshot().aircraft)
	{
		if (View.rider == Pawn && IsStarship(*Source, View))
		{
			const colony::AircraftView* Before = nullptr;
			for (const colony::AircraftView& Old : Source->GetPreviousSnapshot().aircraft)
			{
				Before = Old.id == View.id ? &Old : Before;
			}
			OutMiddle = UAircraftSubsystem::MachineFrame(View, Before, Source->GetBlendAlpha(), *Source).TransformPosition(FVector(0.0, 0.0, StarshipMiddleCm));
			return true;
		}
	}
	return false;
}

bool UStarshipSubsystem::GetPilotAim(const FVector& Eye, const FVector& Way, FVector& OutSimMetres) const
{
	const USimSubsystem* const Source = Bridge.Get();
	if (!Source || !Stage)
	{
		return false;
	}
	// From past the ship, so that nothing between it and the camera is taken for the target.
	const FVector From = Eye + Way * FMath::Max(FVector::DotProduct(Stage->GetActorLocation() - Eye, Way), 0.0);
	FVector To = Eye + Way * StarshipAimFarCm;
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(StarshipAim), false);
	Query.AddIgnoredActor(Stage);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Query))
	{
		To = Hit.ImpactPoint;
	}
	OutSimMetres = (To - Source->GetWorldOrigin()) / 100.0;
	return true;
}

bool UStarshipSubsystem::DrawShot(const colony::Event& Event, const FVector& Muzzle)
{
	const USimSubsystem* const Source = Bridge.Get();
	if (!Source || !Stage || !Stats.bFlying || Pieces.IsEmpty())
	{
		return false;
	}
	// The ship's shots are its pilot's, or nobody's when nobody flies it.
	FVector Unused;
	if (Event.thing != colony::kNoEntity && !GetPilotView(Event.thing, Unused))
	{
		return false;
	}
	const FVector Here = Model->GetComponentTransform().InverseTransformPosition(Muzzle);
	double Best = TNumericLimits<double>::Max();
	int32 Gun = INDEX_NONE;
	FVector Way = FVector::ForwardVector;
	for (int32 G = 0; G < static_cast<int32>(Battery.gunCount()); ++G)
	{
		for (int32 B = 0; B < static_cast<int32>(Battery.kindOf(G).muzzles.size()); ++B)
		{
			const colony::ShipFrame Frame = Battery.frameOf(G, colony::ShipGunPiece::Barrel, B);
			const FVector Tip = ShipDraw::Local(Frame.point(Battery.kindOf(G).muzzles[B]));
			if (const double Gap = FVector::Dist(Tip, Here); Gap < Best)
			{
				Best = Gap;
				Gun = G;
				Way = ShipDraw::Way({-Frame.turn[0][1], -Frame.turn[1][1], -Frame.turn[2][1]});
			}
		}
	}
	if (Gun == INDEX_NONE || Best > 1000.0)
	{
		return false;
	}
	++Stats.Shots;
	Stats.WorstTipM = FMath::Max(Stats.WorstTipM, Best / 100.0);
	if (UGunFlashSubsystem* const GunFlash = GetWorld()->GetSubsystem<UGunFlashSubsystem>())
	{
		const double Reach = FMath::Abs(Battery.kindOf(Gun).muzzles[0].y) * Battery.mount(Gun).size;  // metres of gun before its pivot
		GunFlash->Fire(0xE0000000u + static_cast<uint32>(Gun), Muzzle, Model->GetComponentTransform().TransformVectorNoScale(Way).GetSafeNormal(),
			colony::draw::powderFlash(static_cast<float>(FMath::Clamp(Reach * 60.0, 60.0, 450.0))));
	}
	return true;
}
