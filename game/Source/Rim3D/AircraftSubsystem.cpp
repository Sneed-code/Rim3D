#include "AircraftSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "KeyBindings.h"
#include "LiveFireSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "VisualMesh.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sound.h"

DEFINE_LOG_CATEGORY_STATIC(LogAircraftDraw, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GAircraftEnable(
		TEXT("Aircraft.Enable"), 1, TEXT("1 draws the sim's flying machines (gunship, riding drone), 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GAircraftDebug(
		TEXT("Aircraft.Debug"), 0, TEXT("1 logs each flying machine's phase, height, tilt and gear once a second."), ECVF_Default);

	const TCHAR* const AircraftSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const AircraftDustMaterialPath = TEXT("/Game/Rim3D/Generated/Vehicles/M_JetDust.M_JetDust");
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
}

void UAircraftSubsystem::Deinitialize()
{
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
		J->TryGetStringField(TEXT("skeletal"), C.Skeletal);
		J->TryGetStringField(TEXT("clips"), C.ClipPrefix);
		C.MeshScale = static_cast<float>(AircraftNum(J, TEXT("meshScale"), C.MeshScale));
		C.WalkMps = FMath::Max(0.1f, static_cast<float>(AircraftNum(J, TEXT("walkMps"), C.WalkMps)));
		C.RunMps = FMath::Max(0.1f, static_cast<float>(AircraftNum(J, TEXT("runMps"), C.RunMps)));
		C.SprintMps = FMath::Max(0.1f, static_cast<float>(AircraftNum(J, TEXT("sprintMps"), C.SprintMps)));
		C.TurnDps = FMath::Max(1.0f, static_cast<float>(AircraftNum(J, TEXT("turnDps"), C.TurnDps)));
		C.HipAboveSeatCm = static_cast<float>(AircraftNum(J, TEXT("hipAboveSeatCm"), C.HipAboveSeatCm));
		const auto Names = [&J](const TCHAR* Key, TArray<FString>& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (J->TryGetArrayField(Key, A) && A)
			{
				for (const TSharedPtr<FJsonValue>& V : *A)
				{
					Out.Add(V->AsString());
				}
			}
		};
		TArray<FString> BoneNames;
		Names(TEXT("riderBones"), BoneNames);
		for (const FString& B : BoneNames)
		{
			C.RiderBones.Add(FName(*B));
		}
		BoneNames.Reset();
		Names(TEXT("muzzleBones"), BoneNames);
		for (const FString& B : BoneNames)
		{
			C.MuzzleBones.Add(FName(*B));
		}
		Names(TEXT("wreck"), C.Wreck);
		const TSharedPtr<FJsonObject>* MassPtr = nullptr;
		if (J->TryGetObjectField(TEXT("wreckMassKg"), MassPtr) && MassPtr && MassPtr->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Piece : (*MassPtr)->Values)
			{
				C.WreckMassKg.Add(Piece.Key, static_cast<float>(Piece.Value->AsNumber()));
			}
		}
		const TSharedPtr<FJsonObject>* SuitPtr = nullptr;
		if (J->TryGetObjectField(TEXT("suit"), SuitPtr) && SuitPtr && SuitPtr->IsValid())
		{
			const TSharedPtr<FJsonObject>& S = *SuitPtr;
			C.bSuit = true;
			S->TryGetStringField(TEXT("weapon"), C.SuitWeapon);
			S->TryGetStringField(TEXT("weaponMesh"), C.WeaponMesh);
			S->TryGetStringField(TEXT("magMesh"), C.MagMesh);
			S->TryGetStringField(TEXT("pawnEnter"), C.PawnEnter);
			S->TryGetStringField(TEXT("pawnExit"), C.PawnExit);
			FString Bone;
			if (S->TryGetStringField(TEXT("gripBone"), Bone))
			{
				C.GripBone = FName(*Bone);
			}
			if (S->TryGetStringField(TEXT("holsterBone"), Bone))
			{
				C.HolsterBone = FName(*Bone);
			}
			if (S->TryGetStringField(TEXT("magBone"), Bone))
			{
				C.MagBone = FName(*Bone);
			}
			C.DrawShare = FMath::Clamp(static_cast<float>(AircraftNum(S, TEXT("drawShare"), C.DrawShare)), 0.0f, 1.0f);
			C.WeaponKg = FMath::Max(1.0f, static_cast<float>(AircraftNum(S, TEXT("weaponKg"), C.WeaponKg)));
			const auto SuitBones = [&S](const TCHAR* Key, TArray<FName>& Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (S->TryGetArrayField(Key, A) && A)
				{
					for (const TSharedPtr<FJsonValue>& V : *A)
					{
						Out.Add(FName(*V->AsString()));
					}
				}
			};
			SuitBones(TEXT("platesStage1"), C.PlatesStage1);
			SuitBones(TEXT("platesStage2"), C.PlatesStage2);
			SuitBones(TEXT("sparkBones"), C.SparkBones);
			SuitBones(TEXT("fireBones"), C.FireBones);
		}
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
	if (M.Config && !M.Config->Skeletal.IsEmpty())
	{
		MakeSkeletal(M);
		Found += M.Skel ? 1 : 0;
	}
	else if (M.Config && !M.Config->ArtFolder.IsEmpty())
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
	if (M.Skel && M.Config && !M.Config->MuzzleBones.IsEmpty())
	{
		M.GunLight->SetupAttachment(M.Skel, M.Config->MuzzleBones[0]);
	}
	else
	{
		M.GunLight->SetupAttachment(M.Model);
		M.GunLight->SetRelativeLocation(M.Config && !M.Config->Muzzles.IsEmpty() ? M.Config->Muzzles[0] : FVector(300.0, 0.0, 50.0));
	}
	M.GunLight->RegisterComponent();
}

FTransform UAircraftSubsystem::MachineFrame(const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source)
{
	const colony::AircraftView& A = Before ? *Before : View;
	const FVector Location = Source.GetWorldOrigin() +
		FVector(FMath::Lerp(A.x, View.x, Alpha) * 100.0, FMath::Lerp(A.y, View.y, Alpha) * 100.0, FMath::Lerp(A.z, View.z, Alpha) * 100.0);
	const FRotator Rotation(FMath::Lerp(A.pitch, View.pitch, Alpha), FMath::RadiansToDegrees(AircraftLerpAngle(A.yaw, View.yaw, Alpha)),
		FMath::Lerp(A.roll, View.roll, Alpha));
	return FTransform(Rotation, Location);
}

const colony::AircraftView* UAircraftSubsystem::RiddenBy(colony::Entity Rider, const colony::AircraftView** OutBefore) const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || Rider == colony::kNoEntity)
	{
		return nullptr;
	}
	for (const colony::AircraftView& View : Source->GetCurrentSnapshot().aircraft)
	{
		if (View.rider != Rider)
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
	const colony::AircraftView* View = RiddenBy(Rider, &Before);
	if (!Source || !View || !Source->GetSim())
	{
		return false;
	}
	Out.Frame = MachineFrame(*View, Before, Source->GetBlendAlpha(), *Source);
	const FMachine* M = Machines.Find(View->id);
	const FMachineConfig* C = M ? M->Config : nullptr;
	FVector Hip;
	FVector FootL;
	FVector FootR;
	FVector HandL;
	FVector HandR;
	if (C && M->Skel && C->RiderBones.Num() == 5)
	{
		// A skinned walker's seat, pedals and grips are bones that move with its clips (the hatch and seat in Pilot_Enter).
		const USkeletalMeshComponent* Skel = M->Skel;
		Out.Hip = Skel->GetSocketLocation(C->RiderBones[0]) + Skel->GetUpVector() * C->HipAboveSeatCm;
		Out.FootL = Skel->GetSocketLocation(C->RiderBones[1]);
		Out.FootR = Skel->GetSocketLocation(C->RiderBones[2]);
		Out.HandL = Skel->GetSocketLocation(C->RiderBones[3]);
		Out.HandR = Skel->GetSocketLocation(C->RiderBones[4]);
		Out.Frame = M->Actor ? M->Actor->GetActorTransform() : Out.Frame;
		return true;
	}
	if (C && C->bRider)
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
	M.Actor->SetActorLocationAndRotation(Location, FRotator(Pitch, Yaw, Roll));

	// Forward speed for the drone's duct lean (m/s along its nose).
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const float Along = View.vx * FMath::Cos(YawRad) + View.vy * FMath::Sin(YawRad);
	M.Clock += Delta;
	if (M.Skel || M.bWrecked)
	{
		PoseSkeletal(M, View, Source, Along, Delta);
	}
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
		Part.Pivot->SetRelativeLocationAndRotation(Part.PivotCm, FQuat(Part.Axis, FMath::DegreesToRadians(Angle)));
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
	if (View->riding == 0)
	{
		float Best = 1e9f;
		for (const colony::AircraftView& Air : Source.GetCurrentSnapshot().aircraft)
		{
			const colony::AircraftSpec* Spec = Sim->aircraft().spec(Air.def);
			if (!Spec || !Spec->rideable || Air.rider != colony::kNoEntity || Air.phase == static_cast<uint8>(colony::AircraftPhase::Wreck) ||
				Air.phase == static_cast<uint8>(colony::AircraftPhase::Crashing))
			{
				continue;
			}
			const float D = FMath::Sqrt(FMath::Square(Air.x - View->x) + FMath::Square(Air.y - View->y));
			if (D <= Spec->mountReach && D < Best)
			{
				Best = D;
				Near = Air.id;
			}
		}
	}
	bWantsInteract = View->riding != 0 || Near != 0;
	// Riding, E gets off too (sneed 2026-12-03: "add a button so I can dismount").
	const bool bOff = View->riding != 0 && Rim3DKeys::WasPressed(PC, ERim3DAction::Dismount);
	if (!bWantsInteract || !(bOff || Rim3DKeys::WasPressed(PC, ERim3DAction::Interact)) || Source.GetSpeed() == 0)
	{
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
	const colony::Snapshot& Current = Source->GetCurrentSnapshot();
	const colony::Snapshot& Previous = Source->GetPreviousSnapshot();
	const float Alpha = Source->GetBlendAlpha();
	for (TPair<uint32, FMachine>& Pair : Machines)
	{
		Pair.Value.bSeen = false;
	}
	for (const colony::AircraftView& View : Current.aircraft)
	{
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
	DebugClock = DebugClock <= 0.0f ? 1.0f : DebugClock - DeltaTime;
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
	DrawDust(Delta);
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

// ---- Skinned walkers (the Goliath piloted mech, sneed 2026-12-13) ---------------------------------------------------

void UAircraftSubsystem::MakeSkeletal(FMachine& M)
{
	const FMachineConfig& C = *M.Config;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *C.Skeletal, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		UE_LOG(LogAircraftDraw, Warning, TEXT("%s is not imported yet (goliath-art art step): a box stands in"), *C.Skeletal);
		return;
	}
	M.Skel = NewObject<USkeletalMeshComponent>(M.Actor, TEXT("WalkerBody"));
	M.Skel->SetSkeletalMesh(Mesh);
	M.Skel->SetMobility(EComponentMobility::Movable);
	M.Skel->SetupAttachment(M.Model);
	M.Skel->SetRelativeScale3D(FVector(C.MeshScale));
	M.Skel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M.Skel->SetCanEverAffectNavigation(false);
	M.Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	M.Skel->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	M.Skel->RegisterComponent();
	for (const TCHAR* Role : {TEXT("Idle"), TEXT("IdleOff"), TEXT("Walk"), TEXT("WalkFire"), TEXT("Gallop"), TEXT("Sprint"), TEXT("TurnL"), TEXT("TurnR"),
			 TEXT("Fire"), TEXT("Enter"), TEXT("Exit")})
	{
		const FString Name = FPaths::GetBaseFilename(C.ClipPrefix) + Role;
		const FString Path = FPaths::GetPath(C.ClipPrefix) / Name + TEXT(".") + Name;
		if (UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			M.Clips.Add(Role, Clip);
			Keep.AddUnique(Clip);  // FMachine is no UPROPERTY: without this the garbage collector frees idle clips
		}
		else
		{
			UE_LOG(LogAircraftDraw, Warning, TEXT("%s: no clip %s"), *C.Skeletal, *Path);
		}
	}
	if (C.bSuit)
	{
		MakeSuit(M);
	}
	M.ClipNow.Reset();
	PlayClip(M, TEXT("IdleOff"), true, 1.0f);
}

void UAircraftSubsystem::PlayClip(FMachine& M, const FString& Role, bool bLoop, float Rate)
{
	if (!M.Skel)
	{
		return;
	}
	const TObjectPtr<UAnimSequence>* Clip = M.Clips.Find(Role);
	if (!Clip && Role == TEXT("IdleOff"))
	{
		Clip = M.Clips.Find(TEXT("Idle"));
	}
	if (!Clip || !*Clip)
	{
		return;
	}
	if (M.ClipNow != Role)
	{
		M.ClipNow = Role;
		M.LastClipShare = 0.0f;
		M.Skel->PlayAnimation(*Clip, bLoop);
	}
	M.Skel->SetPlayRate(Rate);
}

FString UAircraftSubsystem::MachineSound(const colony::AircraftView& View, const char* Slot) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || !View.def.valid())
	{
		return FString();
	}
	return UTF8_TO_TCHAR(colony::soundSlot(Sim->defs().get(View.def), Slot).c_str());
}

void UAircraftSubsystem::PoseSkeletal(FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source, float Along, float Delta)
{
	USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	const FMachineConfig& C = *M.Config;
	const auto Play = [this, &View, Sound](const char* Slot, const FVector& At)
	{
		const FString Cue = MachineSound(View, Slot);
		if (Sound && !Cue.IsEmpty())
		{
			Sound->PlayCue(Cue, At);
		}
	};
	const FVector Body = M.Actor->GetActorLocation() + FVector(0.0, 0.0, 380.0);
	const auto Phase = static_cast<colony::AircraftPhase>(View.phase);
	if (Phase == colony::AircraftPhase::Crashing || Phase == colony::AircraftPhase::Wreck)
	{
		if (!M.bWrecked)
		{
			if (C.bSuit)
			{
				// A warsuit's back blows open (the sim has thrown its pilot out) and it falls apart, burning.
				Play("eject", Body);
				Play("death", M.Actor->GetActorLocation());
			}
			BreakApart(M, View);
		}
		M.WreckAge += Delta;
		if (C.bSuit && M.WreckAge < 120.0f)
		{
			if (ULiveFireSubsystem* Live = GetWorld()->GetSubsystem<ULiveFireSubsystem>())
			{
				Live->AddBodyFire(M.Actor, nullptr, NAME_None, M.Actor->GetActorLocation(), true);
			}
			M.SparkIn -= Delta;
			if (M.SparkIn <= 0.0f)
			{
				M.SparkIn = 2.0f;
				Play("fire", M.Actor->GetActorLocation());
			}
		}
		return;
	}
	if (!M.Skel)
	{
		return;
	}
	if (C.bSuit)
	{
		PoseSuit(M, View, Along, Delta);
		return;
	}
	// Bullets pinging off its armour: each time its hit points drop.
	if (M.LastHp >= 0.0f && View.health < M.LastHp - 0.0001f)
	{
		Play("hit", Body);
	}
	M.LastHp = View.health;
	// Climbing in or out: the hatch and seat clip (Pilot_Enter / Pilot_Exit) plays through, latching at both ends.
	const bool bRidden = View.rider != colony::kNoEntity;
	if (bRidden != M.bRidden)
	{
		M.bRidden = bRidden;
		const FString Role = bRidden ? TEXT("Enter") : TEXT("Exit");
		if (const TObjectPtr<UAnimSequence>* Clip = M.Clips.Find(Role); Clip && *Clip)
		{
			M.ClipNow.Reset();
			PlayClip(M, Role, false, 1.0f);
			M.OneShotLeft = (*Clip)->GetPlayLength();
			M.LatchAt = M.OneShotLeft * 0.15f;
			Play("hatch", Body);
		}
	}
	// Driven off before the hatch clip is through: its legs take over at once.
	if (M.OneShotLeft > 0.0f && (FMath::Abs(Along) > 0.3f || FMath::Abs(View.steer) > 0.2f))
	{
		M.OneShotLeft = 0.0f;
		M.LatchAt = -1.0f;
	}
	if (M.OneShotLeft > 0.0f)
	{
		M.OneShotLeft -= Delta;
		if (M.LatchAt >= 0.0f && M.OneShotLeft <= M.LatchAt)
		{
			M.LatchAt = -1.0f;
			Play("hatch", Body);
		}
		return;
	}
	// Moving: the walk, run or sprint clip at the speed the sim walks it; turning on the spot: a turn clip; still: idle
	// (powered down with nobody in it), or the guns' firing loop.
	const float Speed = FMath::Abs(Along);
	const float TurnDps = FMath::RadiansToDegrees(View.steer);
	FString Role = bRidden ? TEXT("Idle") : TEXT("IdleOff");
	float Rate = 1.0f;
	bool bSprint = false;
	if (Speed > 0.15f)
	{
		if (Speed > (C.RunMps + C.SprintMps) * 0.5f && M.Clips.Contains(TEXT("Sprint")))
		{
			Role = TEXT("Sprint");
			Rate = Speed / C.SprintMps;
			bSprint = true;
		}
		else if (Speed > C.WalkMps * 1.6f && M.Clips.Contains(TEXT("Gallop")))
		{
			Role = TEXT("Gallop");
			Rate = Speed / C.RunMps;
		}
		else
		{
			Role = View.firing && M.Clips.Contains(TEXT("WalkFire")) ? TEXT("WalkFire") : TEXT("Walk");
			Rate = FMath::Max(0.35f, Speed / C.WalkMps);
		}
	}
	else if (FMath::Abs(TurnDps) > 6.0f)
	{
		Role = TurnDps > 0.0f ? TEXT("TurnL") : TEXT("TurnR");
		Rate = FMath::Clamp(FMath::Abs(TurnDps) / C.TurnDps, 0.35f, 2.0f);
	}
	else if (View.firing && M.Clips.Contains(TEXT("Fire")))
	{
		Role = TEXT("Fire");
	}
	const bool bTurning = Role.StartsWith(TEXT("Turn"));
	if (bTurning && !M.bTurning)
	{
		Play("servo", Body);
	}
	M.bTurning = bTurning;
	PlayClip(M, Role, true, Rate);
	// Footfalls: each half of a stride clip (the clips' Dust_L at the start, Dust_R halfway), a third of a turn.
	if (UAnimSingleNodeInstance* Single = M.Skel->GetSingleNodeInstance(); Single && Single->GetLength() > 0.0f && Role != TEXT("Idle") &&
		Role != TEXT("IdleOff") && Role != TEXT("Fire"))
	{
		const float Share = Single->GetCurrentTime() / Single->GetLength();
		const int32 Beats = bTurning ? 3 : 2;
		const int32 Before = FMath::FloorToInt(M.LastClipShare * Beats);
		const int32 Now = FMath::FloorToInt(Share * Beats);
		if (Now != Before || Share < M.LastClipShare)
		{
			const FVector Foot = M.Actor->GetActorLocation();
			Play(bSprint ? "sprint" : "step", Foot);
		}
		M.LastClipShare = Share;
	}
}

// ---- Warsuits (the Vanguard, sneed 2026-12-15) -----------------------------------------------------------------------

void UAircraftSubsystem::MakeSuit(FMachine& M)
{
	const FMachineConfig& C = *M.Config;
	const FString W = C.SuitWeapon;
	// The suit's own clips beyond a walker's, and the chosen weapon's.
	TArray<FString> Roles = {TEXT("HatchOpen"), TEXT("HatchClose"), TEXT("Eject"), TEXT("PowerUp"), TEXT("WalkBack"), TEXT("HitBack"), TEXT("HitSide"),
		TEXT("HitFront"), TEXT("Death")};
	for (const TCHAR* Part : {TEXT("_Draw"), TEXT("_Holster"), TEXT("_Idle"), TEXT("_Walk"), TEXT("_Run"), TEXT("_Attack1"), TEXT("_Attack2"),
			 TEXT("_Attack3"), TEXT("_Heavy"), TEXT("_Aim"), TEXT("_Fire"), TEXT("_Reload"), TEXT("_Charge")})
	{
		Roles.Add(W + Part);
	}
	for (const FString& Role : Roles)
	{
		const FString Name = FPaths::GetBaseFilename(C.ClipPrefix) + Role;
		const FString Path = FPaths::GetPath(C.ClipPrefix) / Name + TEXT(".") + Name;
		if (UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			M.Clips.Add(Role, Clip);
			Keep.AddUnique(Clip);  // FMachine is no UPROPERTY: without this the garbage collector frees idle clips
		}
	}
	M.PawnEnter = C.PawnEnter.IsEmpty() ? nullptr : LoadObject<UAnimSequence>(nullptr, *C.PawnEnter, nullptr, LOAD_NoWarn | LOAD_Quiet);
	M.PawnExit = C.PawnExit.IsEmpty() ? nullptr : LoadObject<UAnimSequence>(nullptr, *C.PawnExit, nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (UAnimSequence* Pilot : {M.PawnEnter.Get(), M.PawnExit.Get()})
	{
		if (Pilot)
		{
			Keep.AddUnique(Pilot);
		}
	}
	if (UStaticMesh* Mesh = C.WeaponMesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *C.WeaponMesh, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		M.Weapon = AircraftMeshComponent(M.Actor, M.Skel, Mesh);
	}
	if (UStaticMesh* Mesh = C.MagMesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *C.MagMesh, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		M.Mag = AircraftMeshComponent(M.Actor, M.Skel, Mesh);
		M.Mag->AttachToComponent(M.Skel, FAttachmentTransformRules::SnapToTargetNotIncludingScale, C.MagBone);
	}
	HoldSuitWeapon(M, false);
	UE_LOG(LogAircraftDraw, Display, TEXT("Warsuit %s: %d clips, weapon %s, pilot clips %d/%d"), *C.Art, M.Clips.Num(), M.Weapon ? *W : TEXT("missing"),
		M.PawnEnter ? 1 : 0, M.PawnExit ? 1 : 0);
}

void UAircraftSubsystem::SuitBoardClip(const FMachine& M, uint8 Board, float BoardShare, FString& OutRole, float& OutShare, float* OutPawnShare)
{
	const bool bIn = Board == static_cast<uint8>(colony::SuitBoard::Enter);
	const auto Length = [&M](const TCHAR* Role)
	{
		const TObjectPtr<UAnimSequence>* Clip = M.Clips.Find(Role);
		return Clip && *Clip ? (*Clip)->GetPlayLength() : 0.0f;
	};
	// In: HatchOpen then Enter (the pilot climbs during Enter). Out: Exit (the pilot climbs down) then HatchClose.
	const FString First = bIn ? TEXT("HatchOpen") : TEXT("Exit");
	const FString Second = bIn ? TEXT("Enter") : TEXT("HatchClose");
	const float A = Length(*First);
	const float B = Length(*Second);
	const float Total = A + B;
	const float T = FMath::Clamp(BoardShare, 0.0f, 1.0f) * Total;
	const bool bFirst = Total <= 0.0f || T < A || B <= 0.0f;
	OutRole = bFirst ? First : Second;
	OutShare = bFirst ? (A > 0.0f ? T / A : BoardShare) : (T - A) / B;
	if (OutPawnShare)
	{
		const bool bPawnClipFirst = !bIn;  // the pilot's clip runs with Enter (second) or Exit (first)
		*OutPawnShare = bPawnClipFirst ? (bFirst ? OutShare : 1.0f) : (bFirst ? 0.0f : OutShare);
	}
}

void UAircraftSubsystem::HoldSuitWeapon(FMachine& M, bool bInHand)
{
	M.bWeaponInHand = bInHand;
	if (M.Weapon && M.Skel)
	{
		M.Weapon->AttachToComponent(M.Skel, FAttachmentTransformRules::SnapToTargetNotIncludingScale, bInHand ? M.Config->GripBone : M.Config->HolsterBone);
	}
}

void UAircraftSubsystem::PoseSuit(FMachine& M, const colony::AircraftView& View, float Along, float Delta)
{
	const FMachineConfig& C = *M.Config;
	USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	const auto Play = [this, &View, Sound](const char* Slot, const FVector& At)
	{
		const FString Cue = MachineSound(View, Slot);
		if (Sound && !Cue.IsEmpty())
		{
			Sound->PlayCue(Cue, At);
		}
	};
	const FVector Chest = M.Actor->GetActorLocation() + FVector(0.0, 0.0, 240.0);
	const FVector Foot = M.Actor->GetActorLocation();
	const FString W = C.SuitWeapon;
	// A clip held at a share of its length (the sim times climbs, blows, reloads and charges; the clip follows).
	const auto Hold = [this, &M](const FString& Role, float Share)
	{
		const TObjectPtr<UAnimSequence>* Clip = M.Clips.Find(Role);
		if (!Clip || !*Clip)
		{
			return false;
		}
		PlayClip(M, Role, false, 0.0f);
		M.Skel->SetPosition(FMath::Clamp(Share, 0.0f, 1.0f) * (*Clip)->GetPlayLength(), false);
		return true;
	};
	const auto Crossed = [](float Before, float Now, float Mark) { return Before < Mark && Now >= Mark; };

	// Hits: bullets crack off the plates; a big drop is a heavy blow. Past two thirds and one third of its health plates
	// come off (their bones hidden, the damaged frame under them shows), with a tearing sound and sparks.
	if (M.LastHp >= 0.0f && View.health < M.LastHp - 0.0001f)
	{
		Play(M.LastHp - View.health > 0.03f ? "hitHeavy" : "hit", Chest);
	}
	M.LastHp = View.health;
	const int32 Stage = View.health < 0.33f ? 2 : (View.health < 0.66f ? 1 : 0);
	if (Stage > M.SuitStage)
	{
		for (int32 S = M.SuitStage + 1; S <= Stage; ++S)
		{
			for (const FName& Bone : S == 1 ? C.PlatesStage1 : C.PlatesStage2)
			{
				if (M.Skel->GetBoneIndex(Bone) != INDEX_NONE)
				{
					M.Skel->HideBoneByName(Bone, EPhysBodyOp::PBO_None);
				}
			}
		}
		Play("plateBreak", Chest);
		M.SuitStage = Stage;
	}
	if (M.SuitStage >= 1 && C.SparkBones.Num() > 0)
	{
		M.SparkIn -= Delta;
		if (M.SparkIn <= 0.0f)
		{
			M.SparkIn = M.SuitStage >= 2 ? 1.2f : 2.5f;
			const FName Bone = C.SparkBones[FMath::RandRange(0, C.SparkBones.Num() - 1)];
			Play("sparks", M.Skel->GetBoneIndex(Bone) != INDEX_NONE ? M.Skel->GetSocketLocation(Bone) : Chest);
		}
	}
	if (M.SuitStage >= 2)
	{
		if (ULiveFireSubsystem* Live = GetWorld()->GetSubsystem<ULiveFireSubsystem>())
		{
			const FName Bone = C.FireBones.Num() > 0 ? C.FireBones[0] : NAME_None;
			const bool bBone = Bone != NAME_None && M.Skel->GetBoneIndex(Bone) != INDEX_NONE;
			Live->AddBodyFire(M.Actor, bBone ? M.Skel.Get() : nullptr, bBone ? Bone : NAME_None, bBone ? M.Skel->GetSocketLocation(Bone) : Chest, false);
		}
	}

	const bool bRidden = View.rider != colony::kNoEntity;
	M.bRidden = bRidden;
	// The pilot breathing in the cockpit, every few seconds while sealed in.
	if (bRidden && View.board == static_cast<uint8>(colony::SuitBoard::None))
	{
		M.BreatheIn -= Delta;
		if (M.BreatheIn <= 0.0f)
		{
			M.BreatheIn = 4.0f;
			Play("breathing", Chest);
		}
	}
	// The pilot climbing in or out: the hatch clip at the sim's share of the climb, the back's sounds at its ends.
	if (View.board != M.LastBoard)
	{
		if (View.board == static_cast<uint8>(colony::SuitBoard::Enter))
		{
			Play("hatch", Chest);
			Play("hatchOpen", Chest);
		}
		else if (View.board == static_cast<uint8>(colony::SuitBoard::Exit))
		{
			HoldSuitWeapon(M, false);
			Play("powerDown", Chest);
			Play("hatchOpen", Chest);
		}
		else if (M.LastBoard == static_cast<uint8>(colony::SuitBoard::Enter))
		{
			Play("hatchClose", Chest);
			Play("powerUp", Chest);
			M.bDrawing = M.Clips.Contains(W + TEXT("_Draw"));
			M.OneShotLeft = 0.0f;
			if (M.bDrawing)
			{
				M.ClipNow.Reset();
				PlayClip(M, W + TEXT("_Draw"), false, 1.0f);
				M.OneShotLeft = M.Clips[W + TEXT("_Draw")]->GetPlayLength();
				Play("draw", Chest);
			}
			else
			{
				HoldSuitWeapon(M, true);
			}
		}
		else
		{
			Play("hatchClose", Chest);
		}
		M.LastBoard = View.board;
	}
	if (View.board != 0)
	{
		// Climbing in: the back opens (HatchOpen), then the pilot climbs in and it shuts (Enter). Climbing out: it opens
		// and lets the pilot down (Exit), then shuts (HatchClose). The sim's climb time is both clips end to end.
		FString Role;
		float Share = 0.0f;
		SuitBoardClip(M, View.board, View.boardShare, Role, Share, nullptr);
		Hold(Role, Share);
		return;
	}
	// Drawing the weapon over the shoulder after climbing in: it leaves the back part way through.
	if (M.bDrawing)
	{
		M.OneShotLeft -= Delta;
		const TObjectPtr<UAnimSequence>* Draw = M.Clips.Find(W + TEXT("_Draw"));
		const float Length = Draw && *Draw ? (*Draw)->GetPlayLength() : 1.0f;
		if (!M.bWeaponInHand && M.OneShotLeft <= Length * (1.0f - C.DrawShare))
		{
			HoldSuitWeapon(M, true);
		}
		if (M.OneShotLeft > 0.0f && FMath::Abs(Along) < 0.3f && View.act == 0)
		{
			return;
		}
		M.bDrawing = false;
		HoldSuitWeapon(M, bRidden);
	}
	if (!bRidden && M.bWeaponInHand)
	{
		HoldSuitWeapon(M, false);
	}

	// The weapon's act: each clip held at the sim's share of it, with its sounds.
	const uint8 Act = View.act;
	const float Share = View.actShare;
	const float Was = Act == M.LastAct ? M.LastActShare : 0.0f;
	if (View.blowsLanded > M.LastBlows && M.LastBlows > 0)
	{
		Play("blowHit", Chest + M.Actor->GetActorForwardVector() * 250.0);
	}
	M.LastBlows = View.blowsLanded;
	M.LastAct = Act;
	M.LastActShare = Share;
	if (Act == static_cast<uint8>(colony::SuitAct::Light) || Act == static_cast<uint8>(colony::SuitAct::Heavy))
	{
		const bool bHeavy = Act == static_cast<uint8>(colony::SuitAct::Heavy);
		const FString Role = bHeavy ? W + TEXT("_Heavy") : FString::Printf(TEXT("%s_Attack%d"), *W, FMath::Clamp(View.combo, 0, 2) + 1);
		if (Crossed(Was, Share, bHeavy ? 0.4f : 0.25f) || (Was == 0.0f && Share > 0.0f && !bHeavy && Share >= 0.25f))
		{
			Play("swing", Chest);
		}
		if (Hold(Role, Share))
		{
			return;
		}
	}
	else if (Act == static_cast<uint8>(colony::SuitAct::Reload))
	{
		if (W == TEXT("Plasma"))
		{
			if (Was == 0.0f)
			{
				Play("vent", Chest);
			}
		}
		else
		{
			if (Crossed(Was, Share, 0.2f))
			{
				Play("magOut", Chest);
			}
			if (Crossed(Was, Share, 0.6f))
			{
				Play("magIn", Chest);
			}
			if (Crossed(Was, Share, 0.82f))
			{
				Play("bolt", Chest);
			}
		}
		if (Hold(W + TEXT("_Reload"), Share))
		{
			return;
		}
	}
	else if (Act == static_cast<uint8>(colony::SuitAct::Charge))
	{
		if (Was == 0.0f)
		{
			Play("charge", Chest);
		}
		if (Hold(W + TEXT("_Charge"), Share))
		{
			return;
		}
	}
	else if (Act == static_cast<uint8>(colony::SuitAct::Shot) || (View.firing && FMath::Abs(Along) < 0.15f))
	{
		if (M.Clips.Contains(W + TEXT("_Fire")))
		{
			PlayClip(M, W + TEXT("_Fire"), false, 1.0f);
			return;
		}
	}
	else if (M.ClipNow == W + TEXT("_Fire") && M.Skel->GetSingleNodeInstance() && M.Skel->GetSingleNodeInstance()->IsPlaying())
	{
		return;  // the recoil plays out
	}

	// Moving or standing, the weapon's own walk, run and idle when it is in hand.
	const float Speed = FMath::Abs(Along);
	const float TurnDps = FMath::RadiansToDegrees(View.steer);
	const bool bArmed = M.bWeaponInHand;
	const auto Pick = [&M, &W, bArmed](const TCHAR* Own, const TCHAR* Plain)
	{
		const FString Armed = W + Own;
		return bArmed && M.Clips.Contains(Armed) ? Armed : FString(Plain);
	};
	FString Role = bRidden ? Pick(TEXT("_Idle"), TEXT("Idle")) : TEXT("IdleOff");
	float Rate = 1.0f;
	bool bSprint = false;
	if (Speed > 0.15f)
	{
		if (Along < -0.15f && M.Clips.Contains(TEXT("WalkBack")))
		{
			Role = TEXT("WalkBack");
			Rate = FMath::Max(0.35f, Speed / (C.WalkMps * 0.65f));
		}
		else if (Speed > (C.RunMps + C.SprintMps) * 0.5f && M.Clips.Contains(TEXT("Sprint")))
		{
			Role = TEXT("Sprint");
			Rate = Speed / C.SprintMps;
			bSprint = true;
		}
		else if (Speed > C.WalkMps * 1.6f)
		{
			Role = Pick(TEXT("_Run"), TEXT("Gallop"));
			Rate = Speed / C.RunMps;
		}
		else
		{
			Role = Pick(TEXT("_Walk"), TEXT("Walk"));
			Rate = FMath::Max(0.35f, Speed / C.WalkMps);
		}
	}
	else if (FMath::Abs(TurnDps) > 6.0f)
	{
		Role = TurnDps > 0.0f ? TEXT("TurnL") : TEXT("TurnR");
		Rate = FMath::Clamp(FMath::Abs(TurnDps) / C.TurnDps, 0.35f, 2.0f);
	}
	const bool bTurning = Role.StartsWith(TEXT("Turn"));
	if (bTurning && !M.bTurning)
	{
		Play("turn", Chest);
	}
	M.bTurning = bTurning;
	if (!M.Clips.Contains(Role))
	{
		Role = bRidden ? TEXT("Idle") : TEXT("IdleOff");
	}
	PlayClip(M, Role, true, Rate);
	// Footfalls: each half of a stride clip, a third of a turn.
	if (UAnimSingleNodeInstance* Single = M.Skel->GetSingleNodeInstance(); Single && Single->GetLength() > 0.0f && (Speed > 0.15f || bTurning))
	{
		const float ClipShare = Single->GetCurrentTime() / Single->GetLength();
		const int32 Beats = bTurning ? 3 : 2;
		const int32 Before = FMath::FloorToInt(M.LastClipShare * Beats);
		const int32 Now = FMath::FloorToInt(ClipShare * Beats);
		if (Now != Before || ClipShare < M.LastClipShare)
		{
			Play(bSprint ? "sprint" : "step", Foot);
			if (!bTurning && Speed > 0.15f)
			{
				Play("servo", Chest);
			}
		}
		M.LastClipShare = ClipShare;
	}
}

bool UAircraftSubsystem::GetRiderClip(colony::Entity Rider, UAnimSequence*& OutClip, float& OutSeconds, FTransform& OutFrame) const
{
	const colony::AircraftView* View = RiddenBy(Rider, nullptr);
	if (!View || View->board == 0)
	{
		return false;
	}
	const FMachine* M = Machines.Find(View->id);
	if (!M || !M->Actor)
	{
		return false;
	}
	UAnimSequence* Clip = View->board == static_cast<uint8>(colony::SuitBoard::Enter) ? M->PawnEnter.Get() : M->PawnExit.Get();
	if (!Clip || Clip->GetPlayLength() <= 0.0f)
	{
		return false;
	}
	// The pilot's clip runs alongside the suit's Enter (or Exit) clip: it waits at its start while the back opens and
	// rests at its end while the back shuts.
	FString Role;
	float Share = 0.0f;
	float PawnShare = 0.0f;
	SuitBoardClip(*M, View->board, View->boardShare, Role, Share, &PawnShare);
	OutClip = Clip;
	OutSeconds = FMath::Clamp(PawnShare, 0.0f, 1.0f) * Clip->GetPlayLength();
	OutFrame = M->Actor->GetActorTransform();
	return true;
}

void UAircraftSubsystem::BreakApart(FMachine& M, const colony::AircraftView& View)
{
	M.bWrecked = true;
	if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		const FString Cue = MachineSound(View, "hit");
		if (!Cue.IsEmpty())
		{
			Sound->PlayCue(Cue, M.Actor->GetActorLocation() + FVector(0.0, 0.0, 300.0));
		}
	}
	if (!M.Config || M.Config->Wreck.IsEmpty() || !M.Model)
	{
		return;  // no pieces: the body stays, still, where it fell
	}
	const FTransform Frame = M.Model->GetComponentTransform();
	const FVector Centre = M.Actor->GetActorLocation();
	// A ground under the pieces (the terrain has no physics of its own here), hidden, like the building wrecks'.
	UBoxComponent* Floor = NewObject<UBoxComponent>(M.Actor);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->SetBoxExtent(FVector(1500.0, 1500.0, 20.0));
	Floor->SetCollisionProfileName(TEXT("BlockAll"));
	Floor->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Floor->SetCanEverAffectNavigation(false);
	Floor->SetHiddenInGame(true);
	Floor->RegisterComponent();
	Floor->SetWorldLocation(Centre - FVector(0.0, 0.0, 20.0));
	M.WreckBodies.Add(Floor);
	FRandomStream Random(static_cast<int32>(View.id * 7919u));
	int32 Made = 0;
	for (const FString& Piece : M.Config->Wreck)
	{
		const FString Name = M.Config->Art + TEXT("_Wreck_") + Piece;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), AircraftArtRoot, *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			continue;
		}
		// Each piece in a box the size of its bounds that tumbles under physics (the imported pieces have no collision),
		// starting where it sat on the standing machine.
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Local = Bounds.GetCenter() * M.Config->MeshScale;
		UBoxComponent* Box = NewObject<UBoxComponent>(M.Actor);
		Box->SetMobility(EComponentMobility::Movable);
		Box->SetBoxExtent(FVector::Max(Bounds.GetExtent() * M.Config->MeshScale * 0.8f, FVector(8.0)));
		Box->SetCollisionProfileName(TEXT("PhysicsActor"));
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Box->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Box->SetCanEverAffectNavigation(false);
		Box->SetHiddenInGame(true);
		Box->SetWorldTransform(FTransform(Frame.GetRotation(), Frame.TransformPosition(Local)));
		Box->RegisterComponent();
		UStaticMeshComponent* Part = AircraftMeshComponent(M.Actor, Box, Mesh);
		Part->SetRelativeLocation(-Bounds.GetCenter());
		Part->SetRelativeScale3D(FVector(M.Config->MeshScale));
		Box->SetSimulatePhysics(true);
		Box->SetEnableGravity(true);
		Box->SetLinearDamping(0.2f);
		Box->SetAngularDamping(0.5f);
		const float* PieceKg = M.Config->WreckMassKg.Find(Piece);
		Box->SetMassOverrideInKg(NAME_None, PieceKg ? *PieceKg : (Piece == TEXT("Hull") ? 6000.0f : 1200.0f), true);
		FVector Out = (Box->GetComponentLocation() - Centre).GetSafeNormal2D();
		if (Out.IsNearlyZero())
		{
			Out = Frame.GetRotation().GetForwardVector();
		}
		Box->SetPhysicsLinearVelocity(Out * Random.FRandRange(150.0f, 450.0f) + FVector(0.0, 0.0, Random.FRandRange(100.0f, 400.0f)));
		Box->SetPhysicsAngularVelocityInDegrees(Random.VRand() * Random.FRandRange(40.0f, 160.0f));
		M.WreckBodies.Add(Box);
		++Made;
	}
	if (Made > 0 && M.Skel)
	{
		M.Skel->SetVisibility(false);
		M.Skel->SetComponentTickEnabled(false);
	}
	// A warsuit's weapon falls with the pieces: in a box its size, at the mass its def gives, from where it was held.
	if (M.Weapon && M.Weapon->GetStaticMesh())
	{
		const FBox Bounds = M.Weapon->GetStaticMesh()->GetBoundingBox();
		const FTransform At = M.Weapon->GetComponentTransform();
		UBoxComponent* Box = NewObject<UBoxComponent>(M.Actor);
		Box->SetMobility(EComponentMobility::Movable);
		Box->SetBoxExtent(FVector::Max(Bounds.GetExtent() * At.GetScale3D() * 0.9f, FVector(5.0)));
		Box->SetCollisionProfileName(TEXT("PhysicsActor"));
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Box->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Box->SetCanEverAffectNavigation(false);
		Box->SetHiddenInGame(true);
		Box->SetWorldTransform(FTransform(At.GetRotation(), At.TransformPosition(Bounds.GetCenter())));
		Box->RegisterComponent();
		M.Weapon->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		M.Weapon->AttachToComponent(Box, FAttachmentTransformRules::KeepWorldTransform);
		M.Weapon->SetVisibility(true);
		Box->SetSimulatePhysics(true);
		Box->SetEnableGravity(true);
		Box->SetMassOverrideInKg(NAME_None, M.Config->WeaponKg, true);
		Box->SetPhysicsLinearVelocity(FVector(Random.FRandRange(-150.0f, 150.0f), Random.FRandRange(-150.0f, 150.0f), Random.FRandRange(50.0f, 200.0f)));
		M.WreckBodies.Add(Box);
		if (M.Mag)
		{
			M.Mag->SetVisibility(false);
		}
	}
	UE_LOG(LogAircraftDraw, Display, TEXT("Aircraft %u broke apart into %d wreck pieces"), View.id, Made);
}
