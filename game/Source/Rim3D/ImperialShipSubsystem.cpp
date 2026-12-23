#include "ImperialShipSubsystem.h"

#include "BlastFxSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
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

#include "ColonySim/Defs.h"
#include "ColonySim/ShipGuns.h"

#include <memory>
#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogImperialShip, Log, All);

namespace
{
	const TCHAR* const ImperialShipFolder = TEXT("/Game/Rim3D/Generated/Imperial");
	constexpr double ImperialShipStepsPerSecond = 30.0;
	constexpr double ImperialShipFarCm = 300000.0;
	constexpr float ImperialShipHidden = 0.0001f;  // an instance taken away keeps its place in the list
	constexpr int32 ImperialShipMostShells = 256;
	constexpr int32 ImperialShipShotSounds = 6;  // a frame; a whole broadside at once is one roar anyway
	constexpr double ImperialShipLumens = 60.0;  // for a watt of the preview's lamps, to be tuned in the first pictures
	// The drawn card for a nozzle of radius 1 m (tools/imperial/scene.py, jets()).
	constexpr double ImperialShipJetWidth = 6.45;
	constexpr double ImperialShipJetLength = 6.45 * 207.0 / 71.0 * 1.3;
	// The drill's fighters: ours to choose, nothing in RimWorld flies round a ship.
	constexpr double ImperialShipFighterHealth = 1200.0;
	constexpr double ImperialShipFighterReach = 6.0;
	constexpr double ImperialShipFighterSpeed = 45.0;
	constexpr float ImperialShipFallSeconds = 60.0f;

	/**
	 * From the ship's frame (metres, right-handed) into Unreal's (centimetres, left-handed): x changes sign, on the way in and on
	 * the way out. A piece that is its own mirror image cannot be a turn alone: bMirror says so, and its component carries the flip.
	 */
	FTransform ImperialShipTransform(const colony::ShipFrame& Frame, bool& bMirror)
	{
		FVector Axes[3];
		for (int32 Column = 0; Column < 3; ++Column)
		{
			const double Sign = Column == 0 ? -1.0 : 1.0;
			Axes[Column] = FVector(-Sign * Frame.turn[0][Column], Sign * Frame.turn[1][Column], Sign * Frame.turn[2][Column]);
		}
		FVector At(-Frame.at.x * 100.0, Frame.at.y * 100.0, Frame.at.z * 100.0);
		bMirror = FVector::DotProduct(FVector::CrossProduct(Axes[0], Axes[1]), Axes[2]) < 0.0;
		if (bMirror)
		{
			for (FVector& Axis : Axes)
			{
				Axis.X = -Axis.X;
			}
			At.X = -At.X;
		}
		return FTransform(FMatrix(Axes[0], Axes[1], Axes[2], At));
	}

	FVector ImperialShipLocal(const colony::ShipPoint& P)
	{
		return FVector(-P.x * 100.0, P.y * 100.0, P.z * 100.0);
	}

	FVector ImperialShipWay(const colony::ShipPoint& P)
	{
		return FVector(-P.x, P.y, P.z);
	}

	colony::ShipPoint ImperialShipAlong(const colony::ShipPoint& From, const colony::ShipPoint& Way, double Length)
	{
		return {From.x + Way.x * Length, From.y + Way.y * Length, From.z + Way.z * Length};
	}

	double ImperialShipGap(const colony::ShipPoint& A, const colony::ShipPoint& B)
	{
		return FMath::Sqrt(FMath::Square(A.x - B.x) + FMath::Square(A.y - B.y) + FMath::Square(A.z - B.z));
	}

	/** Three numbers of a json list. */
	colony::ShipPoint ImperialShipPoint(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		return List.Num() < 3 ? colony::ShipPoint{} : colony::ShipPoint{List[0]->AsNumber(), List[1]->AsNumber(), List[2]->AsNumber()};
	}

	/** A 3 x 4 matrix, row by row. */
	colony::ShipFrame ImperialShipFrame(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		colony::ShipFrame Out;
		if (List.Num() == 12)
		{
			for (int32 Row = 0; Row < 3; ++Row)
			{
				for (int32 Column = 0; Column < 3; ++Column)
				{
					Out.turn[Row][Column] = List[Row * 4 + Column]->AsNumber();
				}
			}
			Out.at = {List[3]->AsNumber(), List[7]->AsNumber(), List[11]->AsNumber()};
		}
		return Out;
	}

	template <typename T>
	T* ImperialShipLoad(const TCHAR* Folder, const FString& Name)
	{
		const FString Package = FString(ImperialShipFolder) / Folder / Name;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	}

	AActor* ImperialShipStage(UWorld* World, const FVector& Origin, const FRotator& Turn)
	{
		AActor* const Actor = World->SpawnActor<AActor>();
		USceneComponent* const Root = NewObject<USceneComponent>(Actor);
		Root->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocationAndRotation(Origin, Turn);
		return Actor;
	}

	/** A card that starts at At (cm), runs LengthM along Axis and turns its face to the eye. */
	FTransform ImperialShipCard(const FVector& At, const FVector& Axis, const FVector& Eye, double WidthM, double LengthM)
	{
		FVector Side = FVector::CrossProduct(Axis, Eye - (At + Axis * LengthM * 25.0)).GetSafeNormal();
		if (Side.IsNearlyZero())
		{
			Side = FVector::CrossProduct(Axis, FVector::UpVector).GetSafeNormal();
		}
		return FTransform(FMatrix(Side, Axis, FVector::CrossProduct(Side, Axis), At).ToQuat(), At, FVector(WidthM, LengthM, 1.0));
	}
}

bool UImperialShipSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UImperialShipSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UImperialShipSubsystem, STATGROUP_Tickables);
}

FVector UImperialShipSubsystem::ToWorld(const colony::ShipPoint& Point) const
{
	return Stage ? Stage->GetActorTransform().TransformPosition(ImperialShipLocal(Point)) : FVector::ZeroVector;
}

bool UImperialShipSubsystem::ReadLayout()
{
	if (Layout.IsValid())
	{
		return true;
	}
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/ships/imperial_cruiser.json")));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Layout) || !Layout.IsValid())
	{
		UE_LOG(LogImperialShip, Error, TEXT("Cannot read %s"), *File);
		Layout.Reset();
		return false;
	}
	return true;
}

UStaticMesh* UImperialShipSubsystem::Mesh(const FString& Name)
{
	UStaticMesh* const Found = ImperialShipLoad<UStaticMesh>(TEXT("Meshes"), Name);
	if (!Found)
	{
		Stats.Missing.AddUnique(Name);
	}
	return Found;
}

UInstancedStaticMeshComponent* UImperialShipSubsystem::Component(UStaticMesh* Model, bool bMirror, bool bShadow, int32 DataFloats)
{
	UInstancedStaticMeshComponent* const Out = NewObject<UInstancedStaticMeshComponent>(Stage);
	Out->SetStaticMesh(Model);
	Out->SetMobility(EComponentMobility::Movable);
	Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Out->SetCanEverAffectNavigation(false);
	Out->SetCastShadow(bShadow);
	Out->bAffectDistanceFieldLighting = false;
	Out->SetNumCustomDataFloats(DataFloats);
	Out->SetupAttachment(Stage->GetRootComponent());
	Out->SetRelativeScale3D(FVector(bMirror ? -1.0 : 1.0, 1.0, 1.0));
	Out->RegisterComponent();
	return Out;
}

UImperialShipSubsystem::FSlot UImperialShipSubsystem::Add(const FString& Model, const colony::ShipFrame& Frame)
{
	FSlot Slot;
	Slot.Model = Model;
	Slot.At = ImperialShipTransform(Frame, Slot.bMirror);
	const FString Key = Slot.bMirror ? Model + TEXT("*") : Model;
	TObjectPtr<UInstancedStaticMeshComponent>* Found = Drawn.Find(Key);
	if (!Found)
	{
		UStaticMesh* const Made = Mesh(Model);
		Found = &Drawn.Add(Key, Made ? Component(Made, Slot.bMirror, true, 0) : nullptr);
		Stats.Models += Made ? 1 : 0;
	}
	Slot.Index = *Found ? (*Found)->AddInstance(Slot.At) : INDEX_NONE;
	Stats.Instances += *Found ? 1 : 0;
	return Slot;
}

void UImperialShipSubsystem::Move(FSlot& Slot, const colony::ShipFrame& Frame)
{
	bool bMirror = false;
	Slot.At = ImperialShipTransform(Frame, bMirror);
	SetSlotShown(Slot, true);
}

void UImperialShipSubsystem::SetSlotShown(const FSlot& Slot, bool bShown)
{
	const TObjectPtr<UInstancedStaticMeshComponent>* const Found = Drawn.Find(Slot.bMirror ? Slot.Model + TEXT("*") : Slot.Model);
	if (!Found || !*Found || Slot.Index == INDEX_NONE)
	{
		return;
	}
	FTransform At = Slot.At;
	if (!bShown)
	{
		At.SetScale3D(FVector(ImperialShipHidden));
	}
	(*Found)->UpdateInstanceTransform(Slot.Index, At, false, true, true);
}

void UImperialShipSubsystem::Hide()
{
	if (Stage)
	{
		Stage->Destroy();  // what is falling hangs on it too
	}
	Stage = nullptr;
	Drawn.Reset();
	FarShip = nullptr;
	Jets = nullptr;
	FighterDraw = nullptr;
	ShellDraw = nullptr;
	JetLights.Reset();
	PartSlots.Reset();
	LastPose.Reset();
	LastRecoil.Reset();
	ShipJets.Reset();
	Fighters.Reset();
	Shells.Reset();
	Falling.Reset();
	Reloads.Reset();
	SparkWait.Reset();
	Stats = FImperialShipStats();
	StepDebt = 0.0;
	Victim = 0;
	bDrill = false;
	bShootBack = false;
}

bool UImperialShipSubsystem::Show(const FVector& Origin, float YawDegrees)
{
	Hide();
	const double Start = FPlatformTime::Seconds();
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const std::shared_ptr<const colony::DefDatabase> Defs = Bridge ? Bridge->GetDefs() : nullptr;
	std::string Why;
	if (!Defs || !ReadLayout() || !Battery.load(*Defs, "ImperialShip", Why))
	{
		UE_LOG(LogImperialShip, Error, TEXT("The imperial ship cannot be shown: %s"), Defs ? UTF8_TO_TCHAR(Why.c_str()) : TEXT("no game data"));
		return false;
	}
	Random.Initialize(182);
	Stage = ImperialShipStage(GetWorld(), Origin, FRotator(0.0, YawDegrees, 0.0));

	// The hull, and among its pieces the ones that can be shot off.
	const int32 Guns = static_cast<int32>(Battery.gunCount());
	const int32 Parts = static_cast<int32>(Battery.partCount());
	PartSlots.SetNum(Parts);
	SparkWait.SetNumZeroed(Parts);
	for (const TSharedPtr<FJsonValue>& Row : Layout->GetArrayField(TEXT("pieces")))
	{
		const TSharedPtr<FJsonObject> Piece = Row->AsObject();
		const FString Model = Piece->GetStringField(TEXT("model"));
		const colony::ShipFrame Frame = ImperialShipFrame(Piece->GetArrayField(TEXT("at")));
		const FSlot Slot = Add(Model, Frame);
		for (int32 Part = Guns; Part < Parts; ++Part)
		{
			const colony::ShipHullPart& Loose = Battery.part(Part);
			if (Model == TEXT("IS_") + FString(UTF8_TO_TCHAR(Loose.piece.c_str())) && ImperialShipGap(Loose.at, Frame.at) < 0.01 && Loose.mirror == Slot.bMirror)
			{
				PartSlots[Part].Add(Slot);
				break;
			}
		}
	}

	// The guns, piece by piece; which models a gun has is in the layout under its base model's name.
	LastPose.Init(FVector2D::ZeroVector, Guns);
	LastRecoil.SetNumZeroed(Guns);
	const TSharedPtr<FJsonObject> Kinds = Layout->GetObjectField(TEXT("gunParts"));
	for (int32 Gun = 0; Gun < Guns; ++Gun)
	{
		const FString Base(UTF8_TO_TCHAR(Battery.kindOf(Gun).defName.c_str()));
		for (const auto& Kind : Kinds->Values)
		{
			const TSharedPtr<FJsonObject> Pieces = Kind.Value->AsObject();
			if (Pieces->GetObjectField(TEXT(""))->GetStringField(TEXT("model")) != Base)
			{
				continue;
			}
			for (const auto& Entry : Pieces->Values)
			{
				const FString Name(Entry.Key);
				colony::ShipGunPiece Which = colony::ShipGunPiece::Base;
				int32 Barrel = 0;
				if (Name == TEXT("Yaw"))
				{
					Which = colony::ShipGunPiece::Yaw;
				}
				else if (Name == TEXT("Pitch"))
				{
					Which = colony::ShipGunPiece::Pitch;
				}
				else if (Name.StartsWith(TEXT("Barrel")))
				{
					Which = colony::ShipGunPiece::Barrel;
					Barrel = FCString::Atoi(*Name.Mid(6)) - 1;
				}
				if (Barrel < 0 || Barrel >= static_cast<int32>(Battery.kindOf(Gun).muzzles.size()))
				{
					Stats.Missing.AddUnique(Base + TEXT(" ") + Name);
					continue;
				}
				FSlot Slot = Add(Entry.Value->AsObject()->GetStringField(TEXT("model")), Battery.frameOf(Gun, Which, Barrel));
				Slot.Piece = Which;
				Slot.Barrel = Barrel;
				PartSlots[Gun].Add(Slot);
			}
		}
	}
	for (int32 Part = 0; Part < Parts; ++Part)
	{
		if (PartSlots[Part].IsEmpty())
		{
			Stats.Missing.AddUnique(FString::Printf(TEXT("place of part %d, %s"), Part, UTF8_TO_TCHAR(Battery.part(Part).piece.c_str())));
		}
	}

	// Far off, one light model instead of all of it.
	if (UStaticMesh* const Light = Mesh(TEXT("IS_ShipFar")))
	{
		FarShip = Component(Light, false, true, 0);
		FarShip->AddInstance(FTransform::Identity);
		FarShip->SetVisibility(false);
	}

	// The engine fire: one card a nozzle, four more for the two fighters, and a blue light in each big nozzle.
	const auto ReadJet = [](const TSharedPtr<FJsonObject>& Row)
	{
		FJet Out;
		Out.At = ImperialShipPoint(Row->GetArrayField(TEXT("at")));
		Out.Radius = Row->GetNumberField(TEXT("radius"));
		Out.Power = static_cast<float>(Row->GetNumberField(TEXT("power")));
		return Out;
	};
	for (const TSharedPtr<FJsonValue>& Row : Layout->GetArrayField(TEXT("fire")))
	{
		ShipJets.Add(ReadJet(Row->AsObject()));
	}
	FighterJet = ReadJet(Layout->GetObjectField(TEXT("fighterFire")));
	if (UStaticMesh* const Card = Mesh(TEXT("IS_JetCard")))
	{
		Jets = Component(Card, false, false, 2);
		for (int32 I = 0; I < ShipJets.Num() + 4; ++I)
		{
			Jets->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(ImperialShipHidden)));
			Jets->SetCustomDataValue(I, 0, FMath::Frac(I * 19.0f / 64.0f), false);  // every engine at another moment
		}
	}
	for (const FJet& Jet : ShipJets)
	{
		UPointLightComponent* const Light = NewObject<UPointLightComponent>(Stage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetLightColor(FLinearColor(0.45f, 0.72f, 1.0f));
		Light->SetAttenuationRadius(static_cast<float>(Jet.Radius * 1200.0));
		Light->SetSourceRadius(static_cast<float>(Jet.Radius * 80.0));
		Light->SetupAttachment(Stage->GetRootComponent());
		Light->SetRelativeLocation(ImperialShipLocal({Jet.At.x, Jet.At.y + Jet.Radius * 1.3, Jet.At.z}));
		Light->RegisterComponent();
		JetLights.Add(Light);
	}
	SetEnginePower(EnginePower);

	if (UStaticMesh* const Fighter = Mesh(TEXT("IS_fighter")))
	{
		FighterDraw = Component(Fighter, false, true, 0);
		for (int32 I = 0; I < 2; ++I)
		{
			FighterDraw->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(ImperialShipHidden)));
		}
	}
	if (UStaticMesh* const Rod = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		ShellDraw = Component(Rod, false, false, 0);
		if (UMaterialInterface* const Hot = ImperialShipLoad<UMaterialInterface>(TEXT("Materials"), TEXT("MI_IS_Hot")))
		{
			UMaterialInstanceDynamic* const Glow = UMaterialInstanceDynamic::Create(Hot, Stage);
			Glow->SetScalarParameterValue(TEXT("Strength"), 20.0f);
			ShellDraw->SetMaterial(0, Glow);
		}
	}

	// The sounds are named by the defs, as for every gun in the game.
	for (int32 Gun = 0; Gun < Guns; ++Gun)
	{
		const std::string& Name = Battery.kindOf(Gun).defName;
		const FString Key(UTF8_TO_TCHAR(Name.c_str()));
		const colony::Def* const Def = ShotCues.Contains(Key) ? nullptr : Defs->find("ShipGuns", Name);
		if (Def)
		{
			ShotCues.Add(Key, UTF8_TO_TCHAR(Def->text("visual.sound.shot").c_str()));
			TurnCues.Add(Key, UTF8_TO_TCHAR(Def->text("visual.sound.turn").c_str()));
			ReloadCues.Add(Key, UTF8_TO_TCHAR(Def->text("visual.sound.reload").c_str()));
		}
	}
	const colony::Def* const Ship = Defs->find("Ships", "ImperialShip");
	EngineCue = Ship ? FString(UTF8_TO_TCHAR(Ship->text("visual.sound.loop").c_str())) : FString();

	Stats.ShowMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogImperialShip, Display, TEXT("Imperial ship: %d models, %d pieces, %d guns, %d parts, %.0f ms; missing: %s"), Stats.Models, Stats.Instances, Guns, Parts,
		Stats.ShowMs, *FString::Join(Stats.Missing, TEXT(", ")));
	return true;
}

void UImperialShipSubsystem::MoveTo(const FVector& Origin, const FRotator& Turn)
{
	if (Stage)
	{
		Stage->SetActorLocationAndRotation(Origin, Turn);
	}
}

void UImperialShipSubsystem::SetEnginePower(float Power)
{
	EnginePower = FMath::Max(Power, 0.0f);
	for (int32 I = 0; I < ShipJets.Num(); ++I)
	{
		if (Jets)
		{
			Jets->SetCustomDataValue(I, 1, ShipJets[I].Power * EnginePower, I + 1 == ShipJets.Num());
		}
		if (JetLights.IsValidIndex(I))
		{
			JetLights[I]->SetIntensity(static_cast<float>(160.0 * ShipJets[I].Radius * ShipJets[I].Radius * ShipJets[I].Power * EnginePower * ImperialShipLumens));
		}
	}
	for (int32 I = 0; Jets && I < 4; ++I)
	{
		Jets->SetCustomDataValue(ShipJets.Num() + I, 1, FighterJet.Power, true);
	}
}

void UImperialShipSubsystem::StartDrill(bool bHitsBack)
{
	bDrill = Stage != nullptr;
	bShootBack = bHitsBack;
	Fighters.SetNum(2);
	for (int32 I = 0; I < 2; ++I)
	{
		FFighter& F = Fighters[I];
		F = FFighter();
		F.Radius = 170.0 + I * 40.0;
		F.Height = 45.0 + I * 25.0;
		F.Turn = (I == 0 ? 1.0 : -1.0) * ImperialShipFighterSpeed / F.Radius;
		F.Angle = PI * (0.1 + I * 0.9);
		F.Health = ImperialShipFighterHealth;
		F.Reload = 2.0 + I;
	}
}

void UImperialShipSubsystem::StopDrill()
{
	bDrill = false;
	bShootBack = false;
	Fighters.Reset();
	Shells.Reset();
	Battery.engage({});
}

void UImperialShipSubsystem::Repair()
{
	for (int32 Part = 0; Part < PartSlots.Num(); ++Part)
	{
		Battery.setHealth(Part, Battery.part(Part).maxHealth);
		for (const FSlot& Slot : PartSlots[Part])
		{
			SetSlotShown(Slot, true);
		}
	}
	PoseGuns(true);
}

void UImperialShipSubsystem::SetFar(bool bFar)
{
	if (bFar == Stats.bFar || !FarShip)
	{
		return;
	}
	Stats.bFar = bFar;
	FarShip->SetVisibility(bFar);
	for (const auto& Pair : Drawn)
	{
		if (Pair.Value)
		{
			Pair.Value->SetVisibility(!bFar);
		}
	}
}

void UImperialShipSubsystem::PoseGuns(bool bAll)
{
	for (int32 Gun = 0; Gun < LastPose.Num(); ++Gun)
	{
		const colony::ShipGunState& State = Battery.state(Gun);
		double Recoil = 0.0;
		for (const colony::ShipBarrelState& Barrel : State.barrels)
		{
			Recoil += Barrel.recoil;
		}
		const FVector2D Pose(State.yaw, State.pitch);
		if (Battery.part(Gun).broken() || (!bAll && Pose.Equals(LastPose[Gun], 0.01) && FMath::IsNearlyEqual(Recoil, LastRecoil[Gun], 0.001)))
		{
			continue;
		}
		LastPose[Gun] = Pose;
		LastRecoil[Gun] = Recoil;
		for (FSlot& Slot : PartSlots[Gun])
		{
			if (Slot.Piece != colony::ShipGunPiece::Base)
			{
				Move(Slot, Battery.frameOf(Gun, Slot.Piece, Slot.Barrel));
			}
		}
	}
}

void UImperialShipSubsystem::DrawJets(const FVector& EyeLocal)
{
	if (!Jets)
	{
		return;
	}
	TArray<FTransform> Cards;
	for (const FJet& Jet : ShipJets)
	{
		const double Scale = Jet.Radius * (EnginePower > 0.01f ? 1.0 : 0.0);
		Cards.Add(Scale > 0.0 ? ImperialShipCard(ImperialShipLocal(Jet.At), FVector::YAxisVector, EyeLocal, Scale * ImperialShipJetWidth, Scale * ImperialShipJetLength)
							  : FTransform(FQuat::Identity, FVector::ZeroVector, FVector(ImperialShipHidden)));
	}
	for (int32 I = 0; I < 2; ++I)
	{
		const bool bThere = Fighters.IsValidIndex(I) && Fighters[I].Away <= 0.0;
		FTransform Body(FQuat::Identity, FVector::ZeroVector, FVector(ImperialShipHidden));
		if (bThere)
		{
			// Nose along its way, leaning into the turn.
			const FVector Ahead = ImperialShipWay(Fighters[I].Velocity).GetSafeNormal();
			const FVector Inward = (ImperialShipLocal({0.0, 90.0, Fighters[I].At.z}) - ImperialShipLocal(Fighters[I].At)).GetSafeNormal();
			const FVector Up = (FVector::UpVector + Inward * 0.7).GetSafeNormal();
			Body = FTransform(FRotationMatrix::MakeFromYZ(-Ahead, Up).ToQuat(), ImperialShipLocal(Fighters[I].At));
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector At = Body.TransformPosition(ImperialShipLocal({Side == 0 ? FighterJet.At.x : -FighterJet.At.x, FighterJet.At.y, FighterJet.At.z}));
			Cards.Add(bThere ? ImperialShipCard(At, Body.TransformVectorNoScale(FVector::YAxisVector), EyeLocal, FighterJet.Radius * ImperialShipJetWidth, FighterJet.Radius * ImperialShipJetLength)
							 : Body);
		}
		if (FighterDraw)
		{
			FighterDraw->UpdateInstanceTransform(I, Body, false, true, true);
		}
	}
	Jets->BatchUpdateInstancesTransforms(0, Cards, false, true, true);
}

void UImperialShipSubsystem::DrawShells()
{
	if (!ShellDraw || (Shells.IsEmpty() && ShellDraw->GetInstanceCount() == 0))
	{
		return;
	}
	const int32 Room = FMath::Max(ShellDraw->GetInstanceCount(), FMath::Min(Shells.Num(), ImperialShipMostShells));
	TArray<FTransform> Rods;
	Rods.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(ImperialShipHidden)), Room);
	for (int32 I = 0; I < FMath::Min(Shells.Num(), Room); ++I)
	{
		const FShell& Shell = Shells[I];
		Rods[I] = FTransform(FQuat::FindBetweenNormals(FVector::UpVector, ImperialShipWay(Shell.Way)), ImperialShipLocal(Shell.At), FVector(Shell.WidthM, Shell.WidthM, Shell.LengthM));
	}
	while (ShellDraw->GetInstanceCount() < Room)
	{
		ShellDraw->AddInstance(Rods[ShellDraw->GetInstanceCount()]);
	}
	ShellDraw->BatchUpdateInstancesTransforms(0, Rods, false, true, true);
}

void UImperialShipSubsystem::Fire(const colony::ShipShot& Shot)
{
	++Stats.Shots;
	const int32 Gun = static_cast<int32>(Shot.gun);
	const colony::ShipGunKind& Kind = Battery.kindOf(Gun);
	const FString Key(UTF8_TO_TCHAR(Kind.defName.c_str()));
	const FVector Muzzle = ToWorld(Shot.from);
	const FVector Way = Stage->GetActorTransform().TransformVectorNoScale(ImperialShipWay(Shot.direction));
	const double Reach = -Kind.muzzles[Shot.barrel].y * Battery.mount(Gun).size;  // metres of gun in front of its pivot

	// The drawn barrel, as it stands before it slides back.
	colony::ShipPoint Tip = Kind.muzzles[Shot.barrel];
	Tip.y -= Battery.state(Gun).barrels[Shot.barrel].recoil;
	Stats.WorstTipM = FMath::Max(Stats.WorstTipM, ImperialShipGap(Battery.frameOf(Gun, colony::ShipGunPiece::Barrel, Shot.barrel).point(Tip), Shot.from));

	if (Shells.Num() < ImperialShipMostShells)
	{
		FShell& Shell = Shells.AddDefaulted_GetRef();
		Shell.At = Shot.from;
		Shell.Way = Shot.direction;
		Shell.Speed = Kind.shellSpeed * ImperialShipStepsPerSecond;
		Shell.Left = Kind.range;
		Shell.Damage = 100.0;
		Shell.LengthM = static_cast<float>(Reach * 0.6);
		Shell.WidthM = static_cast<float>(FMath::Clamp(Reach * 0.03, 0.08, 0.35));
	}
	if (UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->SpawnMuzzleFlash(Muzzle, Way, static_cast<float>(Reach * 60.0));
	}
	USoundSubsystem* const Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	const FString* const Cue = ShotCues.Find(Key);
	if (Sound && Cue && !Cue->IsEmpty() && ShotSounds < ImperialShipShotSounds)
	{
		++ShotSounds;
		Sound->PlayCue(*Cue, Muzzle);
	}
	const FString* const Again = ReloadCues.Find(Key);
	if (Again && !Again->IsEmpty() && Battery.state(Gun).barrels[Shot.barrel].left <= 0)
	{
		Reloads.Add({*Again, Muzzle, 1.2});
	}
}

void UImperialShipSubsystem::StepDrill(double Seconds)
{
	for (FFighter& F : Fighters)
	{
		if (F.Away > 0.0)
		{
			F.Away -= Seconds;
			F.Health = ImperialShipFighterHealth;
			continue;
		}
		F.Angle += F.Turn * Seconds;
		F.At = {FMath::Cos(F.Angle) * F.Radius, 90.0 + FMath::Sin(F.Angle) * F.Radius, F.Height + 8.0 * FMath::Sin(F.Angle * 3.0)};
		F.Velocity = {-FMath::Sin(F.Angle) * F.Radius * F.Turn, FMath::Cos(F.Angle) * F.Radius * F.Turn, 24.0 * FMath::Cos(F.Angle * 3.0) * F.Turn};
		F.Reload -= Seconds;
		if (!bShootBack || F.Reload > 0.0 || Shells.Num() >= ImperialShipMostShells)
		{
			continue;
		}
		// One part after another, a shot every 0.3 seconds until it is off.
		F.Reload = 0.3;
		for (int32 Try = 0; Try < PartSlots.Num() && Battery.part(Victim).broken(); ++Try)
		{
			Victim = (Victim + 7) % PartSlots.Num();
		}
		const colony::ShipPoint To = Battery.partMiddle(Victim);
		const double Length = ImperialShipGap(F.At, To);
		const colony::ShipPoint Way{(To.x - F.At.x) / Length, (To.y - F.At.y) / Length, (To.z - F.At.z) / Length};
		if (Battery.hullInTheWay(F.At, Way, Length - 3.0))
		{
			Victim = (Victim + 7) % PartSlots.Num();  // the hull hides it from here: another
			continue;
		}
		FShell& Shell = Shells.AddDefaulted_GetRef();
		Shell.At = F.At;
		Shell.Way = Way;
		Shell.Speed = 250.0;
		Shell.Left = Length + 30.0;
		Shell.Damage = 55.0;
		Shell.bEnemy = true;
		if (USoundSubsystem* const Sound = GetWorld()->GetSubsystem<USoundSubsystem>())
		{
			if (const FString* const Cue = ShotCues.Find(TEXT("IS_TurretLight")))
			{
				Sound->PlayCue(*Cue, ToWorld(F.At));
			}
		}
	}
}

void UImperialShipSubsystem::FlyShells(double Seconds)
{
	UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	for (int32 I = Shells.Num() - 1; I >= 0; --I)
	{
		FShell& Shell = Shells[I];
		const double Go = FMath::Min(Shell.Speed * Seconds, Shell.Left);
		bool bGone = Shell.Left <= 0.0;
		if (Shell.bEnemy)
		{
			const colony::ShipHit Hit = Battery.shootAt(Shell.At, Shell.Way, Go, Shell.Damage);
			if (Hit.what != colony::ShipHit::What::Nothing)
			{
				bGone = true;
				++Stats.ShipHits;
				const FVector At = ToWorld(Hit.at);
				if (Blast)
				{
					Blast->SpawnSmallBurst(At, 0.5f);
					Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, 260.0f, 0.7f);
				}
				if (Hit.broke)
				{
					Break(static_cast<int32>(Hit.part));
				}
			}
		}
		else
		{
			for (FFighter& F : Fighters)
			{
				const double Along = FMath::Clamp((F.At.x - Shell.At.x) * Shell.Way.x + (F.At.y - Shell.At.y) * Shell.Way.y + (F.At.z - Shell.At.z) * Shell.Way.z, 0.0, Go);
				if (F.Away > 0.0 || ImperialShipGap(ImperialShipAlong(Shell.At, Shell.Way, Along), F.At) > ImperialShipFighterReach)
				{
					continue;
				}
				bGone = true;
				++Stats.FighterHits;
				F.Health -= Shell.Damage;
				const bool bDown = F.Health <= 0.0;
				if (Blast)
				{
					Blast->SpawnSmallBurst(ToWorld(F.At), bDown ? 2.0f : 0.6f);
					Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, ToWorld(F.At), bDown ? 1200.0f : 300.0f, 0.9f);
				}
				if (bDown)
				{
					++Stats.FightersDown;
					F.Away = 6.0;
				}
				break;
			}
		}
		Shell.At = ImperialShipAlong(Shell.At, Shell.Way, Go);
		Shell.Left -= Go;
		if (bGone)
		{
			Shells.RemoveAtSwap(I);
		}
	}
}

void UImperialShipSubsystem::Break(int32 Part)
{
	++Stats.PartsBroken;
	const colony::ShipPoint Middle = Battery.partMiddle(Part);
	const FVector At = ToWorld(Middle);
	// The pieces hang on one point in the middle of the part, so that it tumbles as one.
	USceneComponent* const Root = NewObject<USceneComponent>(Stage);
	Root->SetMobility(EComponentMobility::Movable);
	Root->RegisterComponent();
	Root->SetWorldLocation(At);
	double Size = 1.0;
	for (const FSlot& Slot : PartSlots[Part])
	{
		SetSlotShown(Slot, false);
		UStaticMesh* const Model = Mesh(Slot.Model);
		if (!Model)
		{
			continue;
		}
		UStaticMeshComponent* const Piece = NewObject<UStaticMeshComponent>(Stage);
		Piece->SetStaticMesh(Model);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetCanEverAffectNavigation(false);
		// The mirrored component's flip, after the instance's own place.
		const FTransform Flip(FQuat::Identity, FVector::ZeroVector, FVector(Slot.bMirror ? -1.0 : 1.0, 1.0, 1.0));
		const FMatrix World = Slot.At.ToMatrixWithScale() * Flip.ToMatrixWithScale() * Stage->GetActorTransform().ToMatrixWithScale();
		Piece->RegisterComponent();
		Piece->SetWorldTransform(FTransform(World));
		Piece->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
		Size = FMath::Max(Size, Model->GetBounds().SphereRadius / 100.0);
	}
	FFalling& Loose = Falling.AddDefaulted_GetRef();
	Loose.Root = Root;
	Loose.SizeM = static_cast<float>(Size);
	// Off the ship: away from its long middle line, a little up, and turning over.
	const FVector Out = Stage->GetActorTransform().TransformVectorNoScale(ImperialShipWay({Middle.x, 0.0, Middle.z - 4.0}).GetSafeNormal());
	Loose.Velocity = (Out * Random.FRandRange(3.0f, 7.0f) + FVector(0.0, 0.0, Random.FRandRange(1.0f, 4.0f))) * 100.0;
	Loose.Axis = Random.GetUnitVector();
	Loose.Spin = Random.FRandRange(0.6f, 2.2f);
	if (UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->SpawnSmallBurst(At, FMath::Clamp(static_cast<float>(Size) * 0.6f, 0.8f, 2.0f));
		Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, FMath::Clamp(static_cast<float>(Size) * 250.0f, 400.0f, 1500.0f), 1.2f);
	}
}

void UImperialShipSubsystem::Fall(float DeltaTime)
{
	UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	for (int32 I = Falling.Num() - 1; I >= 0; --I)
	{
		FFalling& Loose = Falling[I];
		USceneComponent* const Root = Loose.Root.Get();
		if (!Root)
		{
			Falling.RemoveAtSwap(I);
			continue;
		}
		Loose.Age += DeltaTime;
		const FVector From = Root->GetComponentLocation();
		Loose.Velocity.Z = FMath::Max(Loose.Velocity.Z - 981.0 * DeltaTime, -9000.0);
		const FVector To = From + Loose.Velocity * DeltaTime;
		FHitResult Hit;
		const bool bLanded = GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(ImperialShipFall), false));
		if (!bLanded && Loose.Age < ImperialShipFallSeconds)
		{
			Root->SetWorldLocationAndRotation(To, FQuat(Loose.Axis, Loose.Spin * DeltaTime) * Root->GetComponentQuat());
			if (Blast && Loose.Age < 4.0f)
			{
				Blast->AddTrail(To, -Loose.Velocity.GetSafeNormal(), TEXT("puff"), DeltaTime);
			}
			continue;
		}
		if (bLanded)
		{
			++Stats.PartsLanded;
			if (Blast)
			{
				Blast->SpawnSmallBurst(Hit.ImpactPoint, FMath::Clamp(Loose.SizeM, 1.0f, 2.0f));
				Blast->AddDirtImpact(Hit.ImpactPoint, Hit.ImpactNormal, 6.0f);
			}
		}
		TArray<USceneComponent*> Pieces;
		Root->GetChildrenComponents(true, Pieces);
		for (USceneComponent* const Piece : Pieces)
		{
			Piece->DestroyComponent();
		}
		Root->DestroyComponent();
		Falling.RemoveAtSwap(I);
	}
}

void UImperialShipSubsystem::Smoulder(float DeltaTime)
{
	UBlastFxSubsystem* const Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	if (!Blast || Stats.bFar)
	{
		return;
	}
	for (int32 Part = 0; Part < SparkWait.Num(); ++Part)
	{
		if (!Battery.part(Part).sparking())
		{
			continue;
		}
		const FVector At = ToWorld(Battery.partMiddle(Part));
		Blast->AddTrail(At, FVector::UpVector, TEXT("puff"), DeltaTime);
		SparkWait[Part] -= DeltaTime;
		if (SparkWait[Part] <= 0.0f)
		{
			SparkWait[Part] = Random.FRandRange(0.4f, 1.6f);
			Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, Random.FRandRange(150.0f, 350.0f), 0.6f);
		}
	}
}

void UImperialShipSubsystem::Sounds(const FVector& Eye)
{
	USoundSubsystem* const Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sound)
	{
		return;
	}
	if (!EngineCue.IsEmpty() && EnginePower > 0.01f)
	{
		Sound->HoldLoop(EngineCue, 0x15000, ToWorld({0.0, 150.0, 5.0}), FMath::Clamp(EnginePower, 0.2f, 1.0f));
	}
	// The nearest turning turret only: they all sound the same.
	int32 Nearest = INDEX_NONE;
	double Best = 0.0;
	for (int32 Gun = 0; Gun < LastPose.Num(); ++Gun)
	{
		const FString* const Cue = TurnCues.Find(UTF8_TO_TCHAR(Battery.kindOf(Gun).defName.c_str()));
		if (!Cue || Cue->IsEmpty() || !Battery.state(Gun).turning || Battery.part(Gun).broken())
		{
			continue;
		}
		const double Gap = FVector::DistSquared(ToWorld(Battery.mount(Gun).at), Eye);
		if (Nearest == INDEX_NONE || Gap < Best)
		{
			Nearest = Gun;
			Best = Gap;
		}
	}
	if (Nearest != INDEX_NONE)
	{
		Sound->HoldLoop(TurnCues[UTF8_TO_TCHAR(Battery.kindOf(Nearest).defName.c_str())], 0x15001, ToWorld(Battery.mount(Nearest).at));
	}
}

void UImperialShipSubsystem::Step(double Seconds)
{
	StepDebt = FMath::Min(StepDebt + Seconds * ImperialShipStepsPerSecond, 10.0);  // a slow frame must not call for a slower one
	while (StepDebt >= 1.0)
	{
		StepDebt -= 1.0;
		StepDrill(1.0 / ImperialShipStepsPerSecond);
		std::vector<colony::ShipTarget> Targets;
		for (const FFighter& F : Fighters)
		{
			if (F.Away <= 0.0)
			{
				const double K = 1.0 / ImperialShipStepsPerSecond;
				Targets.push_back({F.At, {F.Velocity.x * K, F.Velocity.y * K, F.Velocity.z * K}});
			}
		}
		Battery.engage(Targets);
		Battery.step();
		for (const colony::ShipShot& Shot : Battery.shots())
		{
			Fire(Shot);
		}
		FlyShells(1.0 / ImperialShipStepsPerSecond);
	}
}

void UImperialShipSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Stage)
	{
		return;
	}
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	const FVector Eye = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : ToWorld({60.0, -60.0, 20.0});
	SetFar(FVector::Dist(Eye, ToWorld({0.0, 90.0, 10.0})) > ImperialShipFarCm);

	// The drill has its own clock: it is a show, not part of the game's time. Otherwise the ship keeps the sim's.
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	ShotSounds = 0;
	Step(DeltaTime * (bDrill ? 1.0 : (Bridge ? Bridge->GetSpeed() : 0)));
	for (int32 I = Reloads.Num() - 1; I >= 0; --I)
	{
		Reloads[I].Wait -= DeltaTime;
		if (Reloads[I].Wait <= 0.0)
		{
			if (USoundSubsystem* const Sound = GetWorld()->GetSubsystem<USoundSubsystem>())
			{
				Sound->PlayCue(Reloads[I].Cue, Reloads[I].At);
			}
			Reloads.RemoveAtSwap(I);
		}
	}
	if (!Stats.bFar)
	{
		PoseGuns(false);
	}
	DrawJets(Stage->GetActorTransform().InverseTransformPosition(Eye));
	DrawShells();
	Fall(DeltaTime);
	Smoulder(DeltaTime);
	Sounds(Eye);
}

void UImperialShipSubsystem::HideRoom()
{
	if (RoomStage)
	{
		RoomStage->Destroy();
	}
	RoomStage = nullptr;
}

bool UImperialShipSubsystem::ShowRoom(const FString& Name, const FVector& Origin)
{
	HideRoom();
	Stats.Lamps = 0;
	const TSharedPtr<FJsonObject>* Room = nullptr;
	if (!ReadLayout() || !Layout->GetObjectField(TEXT("rooms"))->TryGetObjectField(Name, Room))
	{
		UE_LOG(LogImperialShip, Error, TEXT("The imperial ship has no room %s"), *Name);
		return false;
	}
	UStaticMesh* const Model = Mesh((*Room)->GetStringField(TEXT("model")));
	if (!Model)
	{
		return false;
	}
	RoomStage = ImperialShipStage(GetWorld(), Origin, FRotator::ZeroRotator);
	UStaticMeshComponent* const Walls = NewObject<UStaticMeshComponent>(RoomStage);
	Walls->SetStaticMesh(Model);
	Walls->SetMobility(EComponentMobility::Movable);
	Walls->SetupAttachment(RoomStage->GetRootComponent());
	Walls->RegisterComponent();
	for (const TSharedPtr<FJsonValue>& Row : (*Room)->GetArrayField(TEXT("lamps")))
	{
		const TSharedPtr<FJsonObject> Lamp = Row->AsObject();
		const colony::ShipPoint Colour = ImperialShipPoint(Lamp->GetArrayField(TEXT("colour")));
		USpotLightComponent* const Light = NewObject<USpotLightComponent>(RoomStage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetIntensity(static_cast<float>(Lamp->GetNumberField(TEXT("watts")) * ImperialShipLumens));
		Light->SetLightColor(FLinearColor(static_cast<float>(Colour.x), static_cast<float>(Colour.y), static_cast<float>(Colour.z)));
		Light->SetInnerConeAngle(20.0f);
		Light->SetOuterConeAngle(80.0f);
		Light->SetAttenuationRadius(1600.0f);
		Light->SetSourceRadius(15.0f);
		Light->SetupAttachment(RoomStage->GetRootComponent());
		Light->SetRelativeLocationAndRotation(ImperialShipLocal(ImperialShipPoint(Lamp->GetArrayField(TEXT("at")))),
			ImperialShipWay(ImperialShipPoint(Lamp->GetArrayField(TEXT("way")))).Rotation());
		Light->RegisterComponent();
		++Stats.Lamps;
	}
	return true;
}
