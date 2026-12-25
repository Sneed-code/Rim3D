#include "AircraftSubsystem.h"
#include "LampShared.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshResources.h"

#include "BoatSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "RideDraw.h"
#include "LooseSubsystem.h"
#include "SimSubsystem.h"
#include "StarshipSubsystem.h"
#include "VisualMesh.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Trains.h"

DEFINE_LOG_CATEGORY_STATIC(LogAircraftDraw, Log, All);

namespace
{
	constexpr float AircraftTrainReachM = 2.4f;  // a little inside what the sim lets board from (SimTrainRide.cpp)

	TAutoConsoleVariable<int32> GAircraftEnable(
		TEXT("Aircraft.Enable"), 1, TEXT("1 draws the sim's flying machines (gunship, riding drone), 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GAircraftDebug(
		TEXT("Aircraft.Debug"), 0, TEXT("1 logs each flying machine's phase, height, tilt and gear once a second."), ECVF_Default);

	const TCHAR* const AircraftSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const AircraftDustMaterialPath = TEXT("/Game/Rim3D/Generated/Vehicles/M_JetDust.M_JetDust");
	const TCHAR* const AircraftGlassPath = TEXT("/Game/Rim3D/Generated/Buildings/M_WindowGlass.M_WindowGlass");
	const TCHAR* const AircraftArtRoot = TEXT("/Game/Rim3D/Generated/Buildings");
	constexpr float AircraftPuffRadiusCm = 50.0f;
	constexpr int32 AircraftDustMax = 220;

	double AircraftNum(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, double Fallback)
	{
		double Value = Fallback;
		return J.IsValid() && J->TryGetNumberField(Key, Value) ? Value : Fallback;
	}

	bool AircraftVec(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (J.IsValid() && J->TryGetArrayField(Key, A) && A->Num() >= 3)
		{
			Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
			return true;
		}
		return false;
	}

	float AircraftLerpAngle(float A, float B, float T)
	{
		return A + FMath::FindDeltaAngleRadians(A, B) * T;
	}

	UStaticMeshComponent* AircraftMeshComponent(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Owner);
		Component->SetStaticMesh(Mesh);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetupAttachment(Parent);
		Component->RegisterComponent();
		return Component;
	}
}

void UAircraftSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
	if (USimSubsystem* const Source = Bridge.Get())
	{
		CrossedHandle = Source->OnCrossed.AddUObject(this, &UAircraftSubsystem::OnCrossed);
	}
}

void UAircraftSubsystem::OnCrossed(const FSimCrossing& Crossing)
{
	// What stands or drives on either side of the line stays as it is drawn (docs/design/joined-world.md "Who is over the line").
	const USimSubsystem* const Source = Bridge.Get();
	if (Source && BuiltGeneration == static_cast<uint64>(Crossing.FromGeneration))
	{
		FSimCrossing Machinery = Crossing;
		Machinery.Pawns.Reset();  // people's numbers, not machines'
		BeyondMachines.Cross(Machines, Machinery);
		BuiltGeneration = static_cast<uint64>(Source->GetSimGeneration());
	}
}

void UAircraftSubsystem::Deinitialize()
{
	if (USimSubsystem* const Source = Bridge.Get())
	{
		Source->OnCrossed.Remove(CrossedHandle);
	}
	ClearAll();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Super::Deinitialize();
}

TStatId UAircraftSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAircraftSubsystem, STATGROUP_Tickables);
}

bool UAircraftSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAircraftSubsystem::ReadConfig()
{
	bConfigRead = true;
	Configs.Reset();
	const FString Repo = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("..")));
	const FString File = FPaths::Combine(Repo, TEXT("assets/aircraft.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogAircraftDraw, Warning, TEXT("Cannot read %s: flying machines are drawn as boxes"), *File);
		return;
	}
	const TSharedPtr<FJsonObject>* MachineDefs = nullptr;
	if (!Root->TryGetObjectField(TEXT("aircraft"), MachineDefs))
	{
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*MachineDefs)->Values)
	{
		const TSharedPtr<FJsonObject> J = Entry.Value.IsValid() ? Entry.Value->AsObject() : nullptr;
		if (!J.IsValid())
		{
			continue;
		}
		FMachineConfig& C = Configs.Add(Entry.Key);
		J->TryGetStringField(TEXT("art"), C.Art);
		J->TryGetStringField(TEXT("artFolder"), C.ArtFolder);
		C.NoseYaw = static_cast<float>(AircraftNum(J, TEXT("noseYaw"), C.NoseYaw));
		C.GroundLift = static_cast<float>(AircraftNum(J, TEXT("groundLiftCm"), C.GroundLift));
		AircraftVec(J, TEXT("boxSizeM"), C.BoxSizeM);
		const TSharedPtr<FJsonObject>* DustPtr = nullptr;
		if (J->TryGetObjectField(TEXT("dust"), DustPtr))
		{
			C.DustFromM = static_cast<float>(AircraftNum(*DustPtr, TEXT("fromHeightM"), C.DustFromM));
			C.DustPerSecond = static_cast<float>(AircraftNum(*DustPtr, TEXT("perSecond"), C.DustPerSecond));
			C.DustRadiusM = static_cast<float>(AircraftNum(*DustPtr, TEXT("radiusM"), C.DustRadiusM));
		}
		const TArray<TSharedPtr<FJsonValue>>* MuzzleArray = nullptr;
		if (J->TryGetArrayField(TEXT("muzzlesCm"), MuzzleArray))
		{
			for (const TSharedPtr<FJsonValue>& V : *MuzzleArray)
			{
				const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
				if (V.IsValid() && V->TryGetArray(P) && P->Num() >= 3)
				{
					C.Muzzles.Add(FVector((*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber()));
				}
			}
		}
		// The rider's anchors (the model's SEAT, FOOT_ and HAND_ sockets), metres forward, left, up of the machine's
		// middle: into its drawn frame (cm, +Y right). The hip joint sits `hipAboveSeatM` over the saddle's top.
		const TSharedPtr<FJsonObject>* RiderPtr = nullptr;
		if (J->TryGetObjectField(TEXT("rider"), RiderPtr) && RiderPtr && RiderPtr->IsValid())
		{
			const auto Anchor = [&RiderPtr](const TCHAR* Key, FVector& Out) -> bool
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (!(*RiderPtr)->TryGetArrayField(Key, A) || !A || A->Num() < 3)
				{
					return false;
				}
				Out = FVector((*A)[0]->AsNumber() * 100.0, -(*A)[1]->AsNumber() * 100.0, (*A)[2]->AsNumber() * 100.0);
				return true;
			};
			C.bRider = Anchor(TEXT("seatM"), C.RiderHip) && Anchor(TEXT("footLM"), C.RiderFootL) && Anchor(TEXT("footRM"), C.RiderFootR) &&
				Anchor(TEXT("handLM"), C.RiderHandL) && Anchor(TEXT("handRM"), C.RiderHandR);
		}
		// Pivots the prep measured (on sneed's PC, not in Git): the part objects' own origins in Unreal's frame.
		TSharedPtr<FJsonObject> Info;
		{
			FString InfoText;
			const FString InfoFile = FPaths::Combine(Repo, TEXT("assets/raw/codex"), C.Art, C.Art + TEXT("_info.json"));
			if (FFileHelper::LoadFileToString(InfoText, *InfoFile))
			{
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(InfoText), Info);
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* PartArray = nullptr;
		if (J->TryGetArrayField(TEXT("parts"), PartArray))
		{
			for (const TSharedPtr<FJsonValue>& V : *PartArray)
			{
				const TSharedPtr<FJsonObject> P = V.IsValid() ? V->AsObject() : nullptr;
				if (!P.IsValid())
				{
					continue;
				}
				FPartConfig& Part = C.Parts.AddDefaulted_GetRef();
				P->TryGetStringField(TEXT("name"), Part.Name);
				P->TryGetStringField(TEXT("parent"), Part.Parent);
				P->TryGetStringField(TEXT("role"), Part.Role);
				AircraftVec(P, TEXT("axis"), Part.Axis);
				Part.Axis = Part.Axis.GetSafeNormal(1e-4, FVector(1.0, 0.0, 0.0));
				Part.Rest = static_cast<float>(AircraftNum(P, TEXT("rest"), 0.0));
				Part.Full = static_cast<float>(AircraftNum(P, TEXT("full"), 0.0));
				Part.Rpm = static_cast<float>(AircraftNum(P, TEXT("rpm"), 0.0));
				Part.Lean = static_cast<float>(AircraftNum(P, TEXT("lean"), 0.0));
				Part.bHasPivot = AircraftVec(P, TEXT("pivotCm"), Part.PivotCm);
				const TSharedPtr<FJsonObject>* InfoParts = nullptr;
				const TSharedPtr<FJsonObject>* InfoPart = nullptr;
				if (!Part.bHasPivot && Info.IsValid() && Info->TryGetObjectField(TEXT("parts"), InfoParts) &&
					(*InfoParts)->TryGetObjectField(C.Art + TEXT("_") + Part.Name, InfoPart))
				{
					Part.bHasPivot = AircraftVec(*InfoPart, TEXT("pivotCm"), Part.PivotCm);
				}
			}
		}
	}
}

void UAircraftSubsystem::ReloadConfig()
{
	ClearAll();
	ReadConfig();
	UE_LOG(LogAircraftDraw, Display, TEXT("Read assets/aircraft.json again"));
}

void UAircraftSubsystem::EnsureScene()
{
	if (Holder || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("AircraftEffectsRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	UMaterialInterface* Solid = LoadObject<UMaterialInterface>(nullptr, AircraftSolidMaterialPath);
	UMaterialInterface* DustMaterial = LoadObject<UMaterialInterface>(nullptr, AircraftDustMaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	TArray<VisualMesh::FPart> Parts;
	VisualMesh::FPart& Puff = Parts.AddDefaulted_GetRef();
	Puff.Shape = VisualMesh::EShape::Sphere;
	Puff.Size = FVector3f(AircraftPuffRadiusCm, AircraftPuffRadiusCm, AircraftPuffRadiusCm * 2.0f);
	Puff.At = FVector3f(0.0f, 0.0f, -AircraftPuffRadiusCm);
	Puff.Color = FLinearColor(0.55f, 0.48f, 0.38f);
	UStaticMesh* PuffMesh = VisualMesh::MakeMesh(this, Solid, Parts, VisualMesh::EPartSet::All, nullptr, false);
	if (PuffMesh)
	{
		Keep.Add(PuffMesh);
	}
	DustMesh = NewObject<UInstancedStaticMeshComponent>(Holder, TEXT("AircraftDust"));
	DustMesh->SetStaticMesh(PuffMesh);
	if (DustMaterial)
	{
		DustMesh->SetMaterial(0, DustMaterial);
	}
	DustMesh->SetMobility(EComponentMobility::Movable);
	DustMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DustMesh->SetCastShadow(false);
	DustMesh->bReceivesDecals = false;
	DustMesh->NumCustomDataFloats = 1;
	DustMesh->SetupAttachment(Root);
	DustMesh->RegisterComponent();
}

void UAircraftSubsystem::MakeMachine(FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source)
{
	const colony::Sim* Sim = Source.GetSim();
	const std::string DefName = Sim && View.def.valid() ? Sim->defs().get(View.def).defName() : std::string();
	M.Config = Configs.Find(UTF8_TO_TCHAR(DefName.c_str()));

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M.Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(M.Actor, TEXT("AircraftRoot"));
	Root->SetMobility(EComponentMobility::Movable);
	M.Actor->SetRootComponent(Root);
	Root->RegisterComponent();
#if WITH_EDITOR
	M.Actor->SetActorLabel(UTF8_TO_TCHAR(DefName.c_str()));
#endif
	// The model's frame under the actor: turned so its nose is the actor's +X, its wheels or skids on the ground.
	M.Model = NewObject<USceneComponent>(M.Actor, TEXT("AircraftModel"));
	M.Model->SetMobility(EComponentMobility::Movable);
	M.Model->SetupAttachment(Root);
	M.Model->SetRelativeLocationAndRotation(FVector(0.0, 0.0, M.Config ? M.Config->GroundLift : 0.0f), FRotator(0.0f, M.Config ? M.Config->NoseYaw : 0.0f, 0.0f));
	M.Model->RegisterComponent();

	int32 Found = 0;
	if (M.Config && !M.Config->ArtFolder.IsEmpty())
	{
		// Every mesh in the folder, each already placed in the model's frame: the whole machine as one rigid model.
		TArray<FAssetData> Assets;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.GetAssetsByPath(FName(*M.Config->ArtFolder), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName())
			{
				if (UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset()))
				{
					AircraftMeshComponent(M.Actor, M.Model, Mesh);
					++Found;
				}
			}
		}
	}
	else if (M.Config && !M.Config->Art.IsEmpty())
	{
		const FString& Art = M.Config->Art;
		if (UStaticMesh* Body = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), AircraftArtRoot, *Art, *Art, *Art), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			AircraftMeshComponent(M.Actor, M.Model, Body);
			++Found;
		}
		// Each part under a pivot at its pivot point (relative to its parent part's), its mesh offset back, since the meshes
		// are all in the model's frame.
		for (const FPartConfig& PC : M.Config->Parts)
		{
			const FString Name = Art + TEXT("_") + PC.Name;
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), AircraftArtRoot, *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh)
			{
				continue;
			}
			USceneComponent* ParentComponent = M.Model;
			FVector ParentPivot = FVector::ZeroVector;
			for (const FPart& Earlier : M.Parts)
			{
				if (Earlier.Name == PC.Parent && Earlier.Pivot)
				{
					ParentComponent = Earlier.Pivot;
					for (const FPartConfig& Other : M.Config->Parts)
					{
						if (Other.Name == PC.Parent)
						{
							ParentPivot = Other.PivotCm;
						}
					}
				}
			}
			FPart& Part = M.Parts.AddDefaulted_GetRef();
			Part.Name = PC.Name;
			Part.Role = PC.Role;
			Part.Axis = PC.Axis;
			Part.Rest = PC.Rest;
			Part.Full = PC.Full;
			Part.Rpm = PC.Rpm;
			Part.Lean = PC.Lean;
			Part.PivotCm = PC.PivotCm - ParentPivot;
			Part.Pivot = NewObject<USceneComponent>(M.Actor);
			Part.Pivot->SetMobility(EComponentMobility::Movable);
			Part.Pivot->SetupAttachment(ParentComponent);
			Part.Pivot->SetRelativeLocation(Part.PivotCm);
			Part.Pivot->RegisterComponent();
			Part.Mesh = AircraftMeshComponent(M.Actor, Part.Pivot, Mesh);
			if (PC.Role == TEXT("glass"))
			{
				// A cabin's panes, in the windows' see-through glass (boats.md).
				if (UMaterialInterface* Glass = LoadObject<UMaterialInterface>(nullptr, AircraftGlassPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					for (int32 Slot = 0; Slot < Part.Mesh->GetNumMaterials(); ++Slot)
					{
						Part.Mesh->SetMaterial(Slot, Glass);
					}
				}
				Part.Mesh->SetCastShadow(false);
			}
			Part.Mesh->SetRelativeLocation(-PC.PivotCm);
			if (!PC.bHasPivot)
			{
				UE_LOG(LogAircraftDraw, Warning, TEXT("%s: no pivot for part %s (assets/aircraft.json or the prep's _info.json): it turns about the model's origin"), *Art, *PC.Name);
			}
			++Found;
		}
	}
	M.bArt = Found > 0;
	if (!M.bArt)
	{
		// No model yet: a box body and two rings, so the flight still reads.
		const FVector Size = (M.Config ? M.Config->BoxSizeM : FVector(6.0, 6.0, 2.0)) * 100.0;
		TArray<VisualMesh::FPart> Parts;
		VisualMesh::FPart& Body = Parts.AddDefaulted_GetRef();
		Body.Shape = VisualMesh::EShape::Box;
		Body.Size = FVector3f(Size.X * 0.6f, Size.Y * 0.25f, Size.Z * 0.6f);
		Body.At = FVector3f(0.0f, 0.0f, Size.Z * 0.3f);
		Body.Color = FLinearColor(0.32f, 0.35f, 0.3f);
		for (const float Side : {-1.0f, 1.0f})
		{
			VisualMesh::FPart& Ring = Parts.AddDefaulted_GetRef();
			Ring.Shape = VisualMesh::EShape::Cylinder;
			Ring.Size = FVector3f(Size.Y * 0.16f, Size.Y * 0.16f, 40.0f);
			Ring.At = FVector3f(0.0f, Side * Size.Y * 0.36f, Size.Z * 0.5f);
			Ring.Color = FLinearColor(0.25f, 0.27f, 0.26f);
		}
		if (UStaticMesh* Mesh = VisualMesh::MakeMesh(this, LoadObject<UMaterialInterface>(nullptr, AircraftSolidMaterialPath), Parts, VisualMesh::EPartSet::All, nullptr, false))
		{
			Keep.Add(Mesh);
			UStaticMeshComponent* Component = AircraftMeshComponent(M.Actor, Root, Mesh);
			Component->SetRelativeLocation(FVector::ZeroVector);
		}
		UE_LOG(LogAircraftDraw, Warning, TEXT("No model for %hs yet (codex-art art step): a box stands in"), DefName.c_str());
	}
	M.GunLight = NewObject<UPointLightComponent>(M.Actor);
	M.GunLight->SetMobility(EComponentMobility::Movable);
	M.GunLight->SetIntensityUnits(ELightUnits::Candelas);
	M.GunLight->SetIntensity(0.0f);
	M.GunLight->SetAttenuationRadius(900.0f);
	M.GunLight->SetCastShadows(false);
	M.GunLight->SetLightColor(FLinearColor(1.0f, 0.75f, 0.4f));
	M.GunLight->SetupAttachment(M.Model);
	M.GunLight->SetRelativeLocation(M.Config && !M.Config->Muzzles.IsEmpty() ? M.Config->Muzzles[0] : FVector(300.0, 0.0, 50.0));
	M.GunLight->RegisterComponent();
}

FTransform UAircraftSubsystem::MachineFrame(const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source)
{
	const colony::AircraftView& A = Before ? *Before : View;
	const FVector Location = Source.GetWorldOrigin() +
		FVector(FMath::Lerp(A.x, View.x, Alpha) * 100.0, FMath::Lerp(A.y, View.y, Alpha) * 100.0, FMath::Lerp(A.z, View.z, Alpha) * 100.0);
	const FRotator Rotation(FMath::Lerp(A.pitch, View.pitch, Alpha), FMath::RadiansToDegrees(AircraftLerpAngle(A.yaw, View.yaw, Alpha)),
		FMath::Lerp(A.roll, View.roll, Alpha));
	// On its springs, over what its wheels stand on (loose-things.md): its riders rock with it.
	float Up = 0.0f;
	FRotator Lean = FRotator::ZeroRotator;
	if (const ULooseSubsystem* Loose = ULooseSubsystem::Get(Source.GetWorld()); Loose && Loose->GetRide(View.id, Up, Lean))
	{
		return FTransform(Rotation.Quaternion() * Lean.Quaternion(), Location + FVector(0.0, 0.0, Up));
	}
	return FTransform(Rotation, Location);
}

bool UAircraftSubsystem::GetWheels(uint32 Craft, TArray<FVector>& Out) const
{
	Out.Reset();
	if (const FMachine* M = Machines.Find(Craft))
	{
		for (const FPart& Part : M->Parts)
		{
			if (Part.Role == TEXT("wheel") && Part.Pivot && !Part.HubCm.IsZero())
			{
				Out.Add(Part.HubCm);
			}
		}
	}
	return !Out.IsEmpty();
}

const colony::AircraftView* UAircraftSubsystem::RiddenBy(colony::Entity Rider, const colony::AircraftView** OutBefore) const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || Rider == colony::kNoEntity)
	{
		return nullptr;
	}
	// A passenger's machine too (riding.md): its view names the machine.
	const colony::ThingView* Aboard = Source->GetCurrentSnapshot().find(Rider);
	for (const colony::AircraftView& View : Source->GetCurrentSnapshot().aircraft)
	{
		if (View.rider != Rider && !(Aboard && Aboard->riding != 0 && Aboard->riding == View.id))
		{
			continue;
		}
		if (OutBefore)
		{
			*OutBefore = nullptr;
			for (const colony::AircraftView& B : Source->GetPreviousSnapshot().aircraft)
			{
				if (B.id == View.id)
				{
					*OutBefore = &B;
					break;
				}
			}
		}
		return &View;
	}
	return nullptr;
}

bool UAircraftSubsystem::GetRiderSeat(colony::Entity Rider, FRiderSeat& Out) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AircraftView* Before = nullptr;
	const colony::ThingView* const Aboard = Source ? Source->GetCurrentSnapshot().find(Rider) : nullptr;
	if (Aboard && colony::rideOnTrain(Aboard->riding))
	{
		// In a railway carriage: where the train's seat is this frame, blended as URailwaySubsystem::MoveTrains does the cars.
		const colony::TrainSystem* const Trains = Source->GetSim() ? Source->GetSim()->trains() : nullptr;
		colony::TrainSeat Seat;
		if (!Trains || !Trains->seatAt(Aboard->riding, Aboard->rideSeat, Seat))
		{
			return false;
		}
		const float Behind = (1.0f - Source->GetBlendAlpha()) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
		const FVector Along(Seat.pose.dirX, Seat.pose.dirY, Seat.pose.slope);
		const FVector At = FVector(Seat.pose.x, Seat.pose.y, Seat.pose.z) - Along * (Seat.speed * Behind);
		Out.Frame = FTransform((Seat.speed < 0.0f ? -Along : Along).Rotation(), Source->GetWorldOrigin() + At * 100.0);
		Out.Hip = Out.Frame.GetLocation();
		Out.FootL = Out.Frame.TransformPosition(FVector(44.0, -12.0, -40.0));
		Out.FootR = Out.Frame.TransformPosition(FVector(44.0, 12.0, -40.0));
		Out.HandL = Out.Frame.TransformPosition(FVector(30.0, -13.0, 12.0));
		Out.HandR = Out.Frame.TransformPosition(FVector(30.0, 13.0, 12.0));
		return true;
	}
	const colony::AircraftView* View = RiddenBy(Rider, &Before);
	if (!Source || !View || !Source->GetSim())
	{
		return false;
	}
	Out.Frame = MachineFrame(*View, Before, Source->GetBlendAlpha(), *Source);
	const FMachine* M = FindMachine(View->id);
	const FMachineConfig* C = M ? M->Config : nullptr;
	FVector Hip;
	FVector FootL;
	FVector FootR;
	FVector HandL;
	FVector HandR;
	const colony::ThingView* Me = Source->GetCurrentSnapshot().find(Rider);
	const colony::AircraftSpec* RideSpec = Source->GetSim()->aircraft().spec(View->def);
	const int32 SeatAt = Me && Me->rideSeat > 0 ? (Me->rideSeat - 1) * 3 : -1;
	if (RideSpec && SeatAt >= 0 && SeatAt + 2 < static_cast<int32>(RideSpec->seats.size()))
	{
		// Riding along: behind the rider of a motorcycle, astride, holding on to them; else in a seat, feet ahead.
		const FVector Place(RideSpec->seats[SeatAt] * 100.0, -RideSpec->seats[SeatAt + 1] * 100.0, RideSpec->seats[SeatAt + 2] * 100.0);
		const bool bAstride = RideSpec->lean;
		Hip = Place;
		FootL = Place + (bAstride ? FVector(14.0, -24.0, -52.0) : FVector(62.0, -14.0, -24.0));
		FootR = Place + (bAstride ? FVector(14.0, 24.0, -52.0) : FVector(62.0, 14.0, -24.0));
		HandL = Place + (bAstride ? FVector(36.0, -19.0, 14.0) : FVector(34.0, -20.0, 12.0));
		HandR = Place + (bAstride ? FVector(36.0, 19.0, 14.0) : FVector(34.0, 20.0, 12.0));
	}
	else if (C && C->bRider)
	{
		Hip = C->RiderHip;
		FootL = C->RiderFootL;
		FootR = C->RiderFootR;
		HandL = C->RiderHandL;
		HandR = C->RiderHandR;
	}
	else
	{
		// No anchors: a saddle at the def's seat, feet 55 cm under it either side, hands ahead at chest height.
		const colony::AircraftSpec* Spec = Source->GetSim()->aircraft().spec(View->def);
		const FVector Seat = Spec ? FVector(Spec->seat[0] * 100.0, -Spec->seat[1] * 100.0, Spec->seat[2] * 100.0) : FVector(0.0, 0.0, 95.0);
		Hip = Seat;
		FootL = Seat + FVector(15.0, -38.0, -57.0);
		FootR = Seat + FVector(15.0, 38.0, -57.0);
		HandL = Seat + FVector(70.0, -32.0, 12.0);
		HandR = Seat + FVector(70.0, 32.0, 12.0);
	}
	Out.Hip = Out.Frame.TransformPosition(Hip);
	Out.FootL = Out.Frame.TransformPosition(FootL);
	Out.FootR = Out.Frame.TransformPosition(FootR);
	Out.HandL = Out.Frame.TransformPosition(HandL);
	Out.HandR = Out.Frame.TransformPosition(HandR);
	return true;
}

bool UAircraftSubsystem::GetRiderGun(colony::Entity Rider, FVector& OutFrom, FVector& OutDir, float& OutSpread, float& OutSpinUp, bool& bOutFiring) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::AircraftView* Before = nullptr;
	const colony::AircraftView* View = RiddenBy(Rider, &Before);
	if (!Source || !View)
	{
		return false;
	}
	const colony::AircraftSpec* GunSpec = Source->GetSim() ? Source->GetSim()->aircraft().spec(View->def) : nullptr;
	if (View->rider != Rider || !GunSpec || !GunSpec->gun.valid())
	{
		return false;  // it shoots its own gun, along the view (riding.md)
	}
	const float Alpha = Source->GetBlendAlpha();
	const FTransform Frame = MachineFrame(*View, Before, Alpha, *Source);
	// The sim fires along the nose's heading at the rider's aim pitch (AircraftSystem::riderAim), from the middle's line.
	const colony::AircraftView& A = Before ? *Before : *View;
	const float Yaw = AircraftLerpAngle(A.yaw, View->yaw, Alpha);
	const float Pitch = FMath::DegreesToRadians(FMath::Lerp(A.aimPitch, View->aimPitch, Alpha));
	OutFrom = Frame.GetLocation();
	OutDir = FVector(FMath::Cos(Yaw) * FMath::Cos(Pitch), FMath::Sin(Yaw) * FMath::Cos(Pitch), FMath::Sin(Pitch));
	OutSpread = View->spread;
	OutSpinUp = View->spinUp;
	bOutFiring = View->firing;
	return true;
}

void UAircraftSubsystem::PoseMachine(FMachine& M, const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source, float Delta)
{
	// Where it is between the last two steps, so the flight is smooth at any frame rate.
	const colony::AircraftView& A = Before ? *Before : View;
	const float X = FMath::Lerp(A.x, View.x, Alpha);
	const float Y = FMath::Lerp(A.y, View.y, Alpha);
	const float Z = FMath::Lerp(A.z, View.z, Alpha);
	const float Yaw = FMath::RadiansToDegrees(AircraftLerpAngle(A.yaw, View.yaw, Alpha));
	const float Pitch = FMath::Lerp(A.pitch, View.pitch, Alpha);
	const float Roll = FMath::Lerp(A.roll, View.roll, Alpha);
	const float Tilt = FMath::Lerp(A.tilt, View.tilt, Alpha);
	const float Gear = FMath::Lerp(A.gear, View.gear, Alpha);
	const float Turret = FMath::RadiansToDegrees(AircraftLerpAngle(A.turretYaw, View.turretYaw, Alpha));
	const float GunPitch = FMath::Lerp(A.gunPitch, View.gunPitch, Alpha);
	const float Steer = FMath::RadiansToDegrees(FMath::Lerp(A.steer, View.steer, Alpha));
	const float Wheel = FMath::RadiansToDegrees(AircraftLerpAngle(A.wheel, View.wheel, Alpha));
	FVector Location = Source.GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Z * 100.0);
	// Rolled over on the ground (an overturned quad bike): its origin is at its wheels, so turned about it the body would sink
	// into the ground; lifted by as much as its height swings down, so it lies on its roof (or side) on the ground.
	if (View.z - View.ground < 0.5f && FMath::Abs(Roll) > 35.0f)
	{
		const float HeightCm = (M.Config ? M.Config->BoxSizeM.Z : 2.0f) * 100.0f;
		Location.Z += HeightCm * 0.5f * (1.0f - FMath::Cos(FMath::DegreesToRadians(Roll))) + HeightCm * 0.5f * FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Roll))) * 0.6f;
	}
	float RideUp = 0.0f;
	FRotator RideLean = FRotator::ZeroRotator;
	const ULooseSubsystem* Loose = ULooseSubsystem::Get(Source.GetWorld());
	const bool bRides = Loose && Loose->GetRide(View.id, RideUp, RideLean);
	M.Actor->SetActorLocationAndRotation(Location + FVector(0.0, 0.0, RideUp), FRotator(Pitch, Yaw, Roll).Quaternion() * RideLean.Quaternion());

	// Forward speed for the drone's duct lean (m/s along its nose).
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const float Along = View.vx * FMath::Cos(YawRad) + View.vy * FMath::Sin(YawRad);
	M.Clock += Delta;
	M.SpinAngle = FMath::Fmod(M.SpinAngle + View.spin * Delta * 360.0f, 360.0f);  // one turn a second at full, scaled by rpm below
	if (View.firing)
	{
		M.BarrelAngle = FMath::Fmod(M.BarrelAngle + Delta * 1800.0f, 360.0f);
	}
	for (FPart& Part : M.Parts)
	{
		if (!Part.Pivot)
		{
			continue;
		}
		float Angle = 0.0f;
		if (Part.Role == TEXT("tilt"))
		{
			Angle = FMath::Lerp(Part.Rest, Part.Full, FMath::Clamp(Tilt, 0.0f, 1.0f)) + Part.Lean * Along;
			// A little hunting in a hover.
			Angle += View.spin > 0.5f ? 1.2f * FMath::Sin(M.Clock * 1.3f + Part.PivotCm.Y * 0.01f) * (1.0f - Tilt) : 0.0f;
		}
		else if (Part.Role == TEXT("spin"))
		{
			Angle = FMath::Fmod(M.SpinAngle * (Part.Rpm / 60.0f), 360.0f);
		}
		else if (Part.Role == TEXT("stroke"))
		{
			// A paddle: forward and back with the strokes, still when nobody pulls.
			Angle = Part.Full * FMath::Sin(M.Clock * 3.4f) * FMath::Clamp(View.spin * 1.6f, 0.0f, 1.0f);
		}
		else if (Part.Role == TEXT("gear"))
		{
			Angle = FMath::Lerp(Part.Full, Part.Rest, FMath::Clamp(Gear, 0.0f, 1.0f));
		}
		else if (Part.Role == TEXT("yaw"))
		{
			Angle = Turret;
		}
		else if (Part.Role == TEXT("pitch"))
		{
			Angle = GunPitch;
		}
		else if (Part.Role == TEXT("barrels"))
		{
			Angle = M.BarrelAngle;
		}
		else if (Part.Role == TEXT("steer"))
		{
			// A ground machine's front wheels and bars: the sim's steer angle, scaled by 'full' (1 = as steered).
			Angle = Steer * (Part.Full != 0.0f ? Part.Full : 1.0f);
		}
		else if (Part.Role == TEXT("wheel"))
		{
			Angle = Wheel;
		}
		else if (Part.Role == TEXT("stand"))
		{
			// A motorcycle's side stand: down ('full') when parked with nobody on it, folded up ('rest') when ridden.
			const bool bParked = View.rider == colony::kNoEntity && FMath::Abs(Along) < 0.3f;
			M.StandShare = FMath::FInterpConstantTo(M.StandShare, bParked ? 1.0f : 0.0f, Delta, 2.0f);
			Angle = FMath::Lerp(Part.Rest, Part.Full, M.StandShare);
		}
		Part.Angle = Angle;
		FVector PivotNow = Part.PivotCm;
		if (Part.Role == TEXT("wheel"))
		{
			if (Part.HubCm.IsZero())
			{
				Part.HubCm = M.Actor->GetActorTransform().InverseTransformPosition(Part.Pivot->GetComponentLocation());
			}
			// Each wheel stands on its own bit of ground, the body hangs between them.
			PivotNow.Z += bRides ? Loose->GetWheelLift(View.id, static_cast<float>(Part.HubCm.X), static_cast<float>(Part.HubCm.Y)) : 0.0f;
		}
		Part.Pivot->SetRelativeLocationAndRotation(PivotNow, FQuat(Part.Axis, FMath::DegreesToRadians(Angle)));
	}
	// Its lamps burn after dark while it is under way or somebody sits in it; a wreck's are broken (docs/design/lamps.md).
	const colony::AircraftPhase Phase = static_cast<colony::AircraftPhase>(View.phase);
	const bool bDead = Phase == colony::AircraftPhase::Wreck || Phase == colony::AircraftPhase::Crashing;
	const bool bUsed = View.rider != colony::kNoEntity || (Phase != colony::AircraftPhase::Parked && Phase != colony::AircraftPhase::Overturned);
	const float LampState = bDead ? LampShared::Broken : bUsed ? LampShared::Auto : LampShared::Off;
	if (LampState != M.LampState)
	{
		M.LampState = LampState;
		TInlineComponentArray<UPrimitiveComponent*> LampMeshes(M.Actor.Get());
		for (UPrimitiveComponent* LampMesh : LampMeshes)
		{
			LampMesh->SetCustomPrimitiveDataFloat(LampShared::PrimitiveDataIndex, LampState);
		}
	}
	if (M.GunLight)
	{
		const float Flash = View.firing ? (0.6f + 0.4f * FMath::Abs(FMath::Sin(M.Clock * 47.0f))) : 0.0f;
		M.GunLight->SetIntensity(4000.0f * Flash);
	}
}

void UAircraftSubsystem::EmitDust(const FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source, float Delta)
{
	const FMachineConfig* C = M.Config;
	const float Height = View.z - View.ground;
	const float FromM = C ? C->DustFromM : 10.0f;
	const float Strength = FMath::Clamp(View.spin, 0.0f, 1.0f) * FMath::Clamp(1.0f - Height / FMath::Max(FromM, 1.0f), 0.0f, 1.0f) * (1.0f - 0.6f * View.tilt);
	if (Strength <= 0.02f || Delta <= 0.0f || !DustMesh)
	{
		return;
	}
	const FVector Centre = Source.GetWorldOrigin() + FVector(View.x * 100.0, View.y * 100.0, View.ground * 100.0);
	DustCarry += (C ? C->DustPerSecond : 30.0f) * Strength * Delta;
	const float Radius = (C ? C->DustRadiusM : 5.0f) * 100.0f;
	while (DustCarry >= 1.0f && Dust.Num() < AircraftDustMax)
	{
		DustCarry -= 1.0f;
		const auto Next = [this]()
		{
			RandomState = RandomState * 1664525u + 1013904223u;
			return static_cast<float>(RandomState >> 8) / 16777216.0f;
		};
		const float Angle = Next() * 2.0f * PI;
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		FDustPuff& Puff = Dust.AddDefaulted_GetRef();
		const FVector At = Centre + Dir * (Radius * (0.3f + 0.5f * Next()));
		const float SimX = static_cast<float>((At.X - Source.GetWorldOrigin().X) / 100.0);
		const float SimY = static_cast<float>((At.Y - Source.GetWorldOrigin().Y) / 100.0);
		Puff.Position = Source.SimToWorld(SimX, SimY, 0) + FVector(0.0, 0.0, 30.0);
		Puff.Velocity = Dir * (500.0f + 700.0f * Strength) * (0.6f + 0.6f * Next()) + FVector(0.0, 0.0, 40.0f + 80.0f * Next());
		Puff.Life = 1.6f + 1.4f * Next();
		Puff.SizeCm = 60.0f + 80.0f * Next();
	}
	if (Dust.Num() >= AircraftDustMax)
	{
		DustCarry = 0.0f;
	}
}

void UAircraftSubsystem::DrawDust(float Delta)
{
	if (!DustMesh)
	{
		return;
	}
	TArray<FTransform> Puffs;
	TArray<float> Alpha;
	for (int32 I = Dust.Num() - 1; I >= 0; --I)
	{
		FDustPuff& Puff = Dust[I];
		Puff.Age += Delta;
		if (Puff.Age >= Puff.Life)
		{
			Dust.RemoveAtSwap(I);
			continue;
		}
		Puff.Position += Puff.Velocity * Delta;
		Puff.Velocity *= FMath::Max(0.0f, 1.0f - 1.5f * Delta);
		const float T = Puff.Age / Puff.Life;
		const float Size = Puff.SizeCm + 220.0f * T;
		Puffs.Add(FTransform(FQuat::Identity, Puff.Position, FVector(Size / AircraftPuffRadiusCm, Size / AircraftPuffRadiusCm, Size * 0.6f / AircraftPuffRadiusCm)));
		Alpha.Add(0.35f * FMath::Min(T * 6.0f, 1.0f) * (1.0f - T));
	}
	if (DustMesh->GetInstanceCount() > 0)
	{
		DustMesh->ClearInstances();
	}
	if (!Puffs.IsEmpty())
	{
		DustMesh->AddInstances(Puffs, false, true);
		for (int32 I = 0; I < Alpha.Num(); ++I)
		{
			DustMesh->SetCustomDataValue(I, 0, Alpha[I], I == Alpha.Num() - 1);
		}
	}
}

void UAircraftSubsystem::UpdateMountKey(const USimSubsystem& Source)
{
	// F near a rideable machine gets on; F riding gets off (aircraft.md). Only in direct control.
	bWantsInteract = false;
	bByTrain = false;
	const UProtagonistSubsystem* Me = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Sim* Sim = Source.GetSim();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Me || !Me->IsDirectMode() || !Sim || !PC)
	{
		return;
	}
	const colony::Entity Pawn = Me->GetControlled();
	const colony::ThingView* View = Source.GetCurrentSnapshot().find(Pawn);
	if (!View || View->dead || View->downed)
	{
		return;
	}
	uint32 Near = 0;
	int32 NearSeat = 0;  // over 0: someone drives it, a seat beside or behind them is free
	colony::Entity NearBeast = colony::kNoEntity;
	const bool bRides = RideDraw::Rides(*View);
	if (!bRides)
	{
		float Best = 1e9f;
		for (const colony::AircraftView& Air : Source.GetCurrentSnapshot().aircraft)
		{
			const colony::AircraftSpec* Spec = Sim->aircraft().spec(Air.def);
			const bool bTaken = Air.rider != colony::kNoEntity;
			if (!Spec || !Spec->rideable || (bTaken && (Spec->seats.empty() || !Spec->ground || Air.faction != 1)) || Air.phase == static_cast<uint8>(colony::AircraftPhase::Wreck) ||
				Air.phase == static_cast<uint8>(colony::AircraftPhase::Crashing))
			{
				continue;
			}
			// A big ship is boarded at its ramp, not under its middle (starship.md).
			const float DoorX = Air.x + FMath::Cos(Air.yaw) * Spec->mountAt[0] - FMath::Sin(Air.yaw) * Spec->mountAt[1];
			const float DoorY = Air.y + FMath::Sin(Air.yaw) * Spec->mountAt[0] + FMath::Cos(Air.yaw) * Spec->mountAt[1];
			const float D = FMath::Sqrt(FMath::Square(DoorX - View->x) + FMath::Square(DoorY - View->y));
			if (D <= Spec->mountReach && D < Best)
			{
				Best = D;
				Near = Air.id;
				NearSeat = bTaken ? 1 : 0;
			}
		}
		// A tame horse, or another animal that carries people (its def's `riding`), nearer than any machine.
		std::string Refused;
		for (const colony::ThingView& Beast : Source.GetCurrentSnapshot().things)
		{
			const float D = FMath::Sqrt(FMath::Square(Beast.x - View->x) + FMath::Square(Beast.y - View->y));
			const colony::RideSpec* Spec = Beast.lifeStage >= 0 && D < FMath::Min(Best, 6.0f) ? Sim->riding().spec(Beast.def) : nullptr;
			if (Spec && D <= Spec->reach && Beast.level == View->level && Sim->riding().canRide(Pawn, Beast.id, false, Refused))
			{
				Best = D;
				Near = 0;
				NearBeast = Beast.id;
			}
		}
	}
	// A train standing at a stop: nearer things to ride come first.
	if (!bRides && Near == 0 && NearBeast == colony::kNoEntity && View->level == 0 && Source.IsJoined() && Sim->trains())
	{
		int TrainSeat = 0;
		Near = Sim->trains()->standingBy(View->x, View->y, AircraftTrainReachM, TrainSeat);
		NearSeat = Near != 0 ? 1 : 0;
	}
	bByTrain = colony::rideOnTrain(bRides ? View->riding : Near);
	const UBoatSubsystem* Boats = GetWorld()->GetSubsystem<UBoatSubsystem>();
	const bool bFishes = Boats && Boats->WantsInteract();  // F lets the boat's net out, or casts: E gets off then (boats.md)
	bWantsInteract = (bRides && !bFishes) || Near != 0 || NearBeast != colony::kNoEntity;
	// Riding, E gets off too (sneed 2026-12-03: "add a button so I can dismount").
	const bool bOff = bRides && Rim3DKeys::WasPressed(PC, ERim3DAction::Dismount);
	if (!(bOff || (bWantsInteract && Rim3DKeys::WasPressed(PC, ERim3DAction::Interact))) || Source.GetSpeed() == 0)
	{
		return;
	}
	if (NearBeast != colony::kNoEntity || NearSeat > 0 || View->mount != colony::kNoEntity || (View->riding != 0 && View->rideSeat > 0))
	{
		// Horses and passenger seats (riding.md).
		colony::RideCommand Ride;
		Ride.action = bRides ? colony::RideAction::Dismount : colony::RideAction::Mount;
		Ride.pawn = Pawn;
		Ride.mount = NearBeast;
		Ride.craft = Near;
		const_cast<USimSubsystem&>(Source).Submit(Ride);
		++MountsSent;
		return;
	}
	colony::AircraftCommand Command;
	Command.pawn = Pawn;
	if (View->riding != 0)
	{
		Command.action = colony::AircraftAction::Dismount;
	}
	else
	{
		Command.action = colony::AircraftAction::Mount;
		Command.id = Near;
	}
	const_cast<USimSubsystem&>(Source).Submit(Command);
	++MountsSent;
}

bool UAircraftSubsystem::WantsInteract() const
{
	return bWantsInteract;
}

void UAircraftSubsystem::ClearAll()
{
	for (TPair<uint32, FMachine>& Pair : Machines)
	{
		if (Pair.Value.Actor)
		{
			Pair.Value.Actor->Destroy();
		}
	}
	Machines.Reset();
	BeyondMachines.Clear([](FMachine& M)
	{
		if (M.Actor)
		{
			M.Actor->Destroy();
		}
	});
	Dust.Reset();
	if (DustMesh)
	{
		DustMesh->ClearInstances();
	}
}

void UAircraftSubsystem::Tick(float DeltaTime)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Source || !Sim || GAircraftEnable.GetValueOnGameThread() == 0)
	{
		if (!Machines.IsEmpty())
		{
			ClearAll();
		}
		bWantsInteract = false;
		bByTrain = false;
		return;
	}
	if (!bConfigRead)
	{
		ReadConfig();
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->WasInputKeyJustPressed(EKeys::F6))
	{
		ReloadConfig();
	}
	if (static_cast<uint64>(Source->GetSimGeneration()) != BuiltGeneration)
	{
		ClearAll();
		BuiltGeneration = static_cast<uint64>(Source->GetSimGeneration());
	}
	EnsureScene();
	UpdateMountKey(*Source);

	const float Delta = Source->GetSpeed() > 0 ? FMath::Min(DeltaTime, 0.1f) : 0.0f;
	DrawShown(*Source, Delta);
	BeyondMachines.Trim(*Source, [](FMachine& M)
	{
		if (M.Actor)
		{
			M.Actor->Destroy();
		}
	});
	for (const int32 Tile : Source->GetBeyondTiles())
	{
		const FSimBeyondLook Look(*Source, Tile);
		if (Look.IsOpen())
		{
			Swap(Machines, BeyondMachines.Maps.FindOrAdd(Tile));
			bMachinesSwapped = true;
			DrawShown(*Source, Delta);
			bMachinesSwapped = false;
			Swap(Machines, BeyondMachines.Maps.FindOrAdd(Tile));
		}
	}
	DebugClock = DebugClock <= 0.0f ? 1.0f : DebugClock - DeltaTime;
	DrawDust(Delta);
}

void UAircraftSubsystem::DrawShown(USimSubsystem& Shown, float Delta)
{
	const USimSubsystem* const Source = &Shown;
	const colony::Sim* const Sim = Source->GetSim();
	const colony::Snapshot& Current = Source->GetCurrentSnapshot();
	const colony::Snapshot& Previous = Source->GetPreviousSnapshot();
	const float Alpha = Source->GetBlendAlpha();
	for (TPair<uint32, FMachine>& Pair : Machines)
	{
		Pair.Value.bSeen = false;
	}
	for (const colony::AircraftView& View : Current.aircraft)
	{
		if (const colony::AircraftSpec* Spec = Sim->aircraft().spec(View.def); Spec && Spec->robot)
		{
			continue;  // guard robots and gun drones are drawn many at a time (URobotSubsystem, robots.md)
		}
		if (UStarshipSubsystem::IsStarship(*Source, View))
		{
			continue;  // drawn piece by piece, with its guns (UStarshipSubsystem, starship.md)
		}
		const colony::AircraftView* Before = nullptr;
		for (const colony::AircraftView& B : Previous.aircraft)
		{
			if (B.id == View.id)
			{
				Before = &B;
				break;
			}
		}
		FMachine& M = Machines.FindOrAdd(View.id);
		M.bSeen = true;
		if (!M.Actor)
		{
			MakeMachine(M, View, *Source);
		}
		PoseMachine(M, View, Before, Alpha, *Source, Delta);
		EmitDust(M, View, *Source, Delta);
		if (GAircraftDebug.GetValueOnGameThread() != 0 && DebugClock <= 0.0f)
		{
			UE_LOG(LogAircraftDraw, Display, TEXT("Aircraft %u: phase %s, %.1f m up, tilt %.2f, gear %.2f, spin %.2f, pitch %.1f roll %.1f, art %d"),
				View.id, UTF8_TO_TCHAR(colony::aircraftPhaseName(static_cast<colony::AircraftPhase>(View.phase))), View.z - View.ground, View.tilt, View.gear,
				View.spin, View.pitch, View.roll, M.bArt ? 1 : 0);
		}
	}
	for (auto It = Machines.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			if (It.Value().Actor)
			{
				It.Value().Actor->Destroy();
			}
			It.RemoveCurrent();
		}
	}
}

const UAircraftSubsystem::FMachine* UAircraftSubsystem::FindMachine(uint32 Id) const
{
	const USimSubsystem* const Source = Bridge.Get();
	if (Source && Source->IsLookingBeyond() && !bMachinesSwapped)
	{
		const TMap<uint32, FMachine>* const Over = BeyondMachines.Maps.Find(Source->GetViewedTile());
		return Over ? Over->Find(Id) : nullptr;
	}
	return Machines.Find(Id);
}

bool UAircraftSubsystem::HasArt(uint32 Id) const
{
	const FMachine* M = Machines.Find(Id);
	return M && M->bArt;
}

bool UAircraftSubsystem::GetLocation(uint32 Id, FVector& Out) const
{
	if (const FMachine* M = Machines.Find(Id); M && M->Actor)
	{
		Out = M->Actor->GetActorLocation();
		return true;
	}
	return false;
}

bool UAircraftSubsystem::GetTowHook(uint32 Id, FVector& Out) const
{
	const FMachine* const M = FindMachine(Id);
	if (!M || !M->Model || !M->Config || M->Config->Art.IsEmpty())
	{
		return false;
	}
	const FString& Art = M->Config->Art;
	const FVector* Known = TowHooks.Find(Art);
	if (!Known)
	{
		FVector Hook = FVector::ZeroVector;
		const UStaticMesh* const Body = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), AircraftArtRoot, *Art, *Art, *Art), nullptr,
			LOAD_NoWarn | LOAD_Quiet);
		const FStaticMeshRenderData* const Data = Body ? Body->GetRenderData() : nullptr;
		if (Data && Data->LODResources.Num() > 0)
		{
			const FPositionVertexBuffer& Positions = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
			const FTransform ToFrame = M->Model->GetRelativeTransform();
			TArray<FVector> Low;
			double Rear = 0.0;
			for (uint32 V = 0; Positions.GetVertexData() && V < Positions.GetNumVertices(); ++V)
			{
				const FVector P = ToFrame.TransformPosition(FVector(Positions.VertexPosition(V)));
				if (FMath::Abs(P.Y) < 15.0 && P.Z > 25.0 && P.Z < 80.0 && P.X < 0.0)
				{
					Low.Add(P);
					Rear = FMath::Min(Rear, P.X);
				}
			}
			double Up = 0.0;
			int32 Count = 0;
			for (const FVector& P : Low)
			{
				if (P.X < Rear + 3.0)
				{
					Up += P.Z;
					++Count;
				}
			}
			if (Count > 0)
			{
				Hook = FVector(Rear + 1.0, 0.0, Up / Count);
			}
			UE_LOG(LogTemp, Display, TEXT("%s: a trailer hangs %.0f cm behind its middle, %.0f cm up"), *Art, -Hook.X, Hook.Z);
		}
		Known = &TowHooks.Add(Art, Hook);
	}
	if (Known->IsZero())
	{
		return false;
	}
	Out = *Known;
	return true;
}

bool UAircraftSubsystem::GetPartAngle(uint32 Id, const FString& Part, float& OutDegrees) const
{
	if (const FMachine* M = Machines.Find(Id))
	{
		for (const FPart& P : M->Parts)
		{
			if (P.Name == Part)
			{
				OutDegrees = P.Angle;
				return true;
			}
		}
	}
	return false;
}
