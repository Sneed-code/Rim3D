// Guard robots and gun drones on screen (docs/design/robots.md).
#include "RobotSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sound.h"

DEFINE_LOG_CATEGORY_STATIC(LogRobotDraw, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GRobotEnable(
		TEXT("Robots.Enable"), 1, TEXT("1 draws the guard robots and gun drones, 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GRobotDebug(
		TEXT("Robots.Debug"), 0, TEXT("1 logs each guard robot and drone once a second."), ECVF_Default);

	const TCHAR* const RobotArtRoot = TEXT("/Game/Rim3D/Generated/Buildings");
	constexpr float RobotNearCm = 9000.0f;      // small motion and small effects only this near the camera
	constexpr int32 RobotMaxPieces = 160;       // torn-off parts lying about; the oldest go first
	constexpr float RobotPieceSeconds = 240.0f;
	constexpr float RobotDamagedBelow = 0.55f;  // the battered surface from here down

	double RobotNum(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, double Fallback)
	{
		double Value = Fallback;
		return J.IsValid() && J->TryGetNumberField(Key, Value) ? Value : Fallback;
	}

	/** Metres forward, left, up in the file to centimetres forward, right, up here. */
	FVector RobotPoint(const TSharedPtr<FJsonValue>& V)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!V.IsValid() || !V->TryGetArray(A) || A->Num() < 3)
		{
			return FVector::ZeroVector;
		}
		return FVector((*A)[0]->AsNumber() * 100.0, (*A)[1]->AsNumber() * -100.0, (*A)[2]->AsNumber() * 100.0);
	}

	void RobotPoints(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, TArray<FVector>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (J.IsValid() && J->TryGetArrayField(Key, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				Out.Add(RobotPoint(V));
			}
		}
	}

	/** A turn about a point, in the machine's frame. */
	FTransform RobotTurn(const FVector& Pivot, const FQuat& Turn, const FVector& Slide = FVector::ZeroVector)
	{
		return FTransform(Turn, Pivot + Slide - Turn.RotateVector(Pivot));
	}

	float RobotLerpAngle(float A, float B, float T)
	{
		return A + FMath::FindDeltaAngleRadians(A, B) * T;
	}
}

void URobotSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void URobotSubsystem::Deinitialize()
{
	ClearAll();
	Super::Deinitialize();
}

TStatId URobotSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URobotSubsystem, STATGROUP_Tickables);
}

bool URobotSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

float URobotSubsystem::NextRandom()
{
	RandomState = RandomState * 1664525u + 1013904223u;
	return static_cast<float>(RandomState >> 8) / 16777216.0f;
}

void URobotSubsystem::ReadConfig()
{
	bConfigRead = true;
	Configs.Reset();
	const FString File = FPaths::Combine(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."))), TEXT("assets/robots.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* All = nullptr;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() ||
		!Root->TryGetObjectField(TEXT("robots"), All))
	{
		UE_LOG(LogRobotDraw, Warning, TEXT("Cannot read %s: guard robots are not drawn"), *File);
		return;
	}
	static const TMap<FString, ERole> Roles = {
		{TEXT("yaw"), ERole::Yaw}, {TEXT("pitch"), ERole::Pitch}, {TEXT("recoil"), ERole::Barrel}, {TEXT("barrels"), ERole::Barrels},
		{TEXT("spin"), ERole::Spin}, {TEXT("tilt"), ERole::Tilt}, {TEXT("gear"), ERole::Gear}, {TEXT("track"), ERole::Track},
		{TEXT("leg"), ERole::Leg}, {TEXT("wheel"), ERole::Wheel}, {TEXT("scan"), ERole::Scan}, {TEXT("sway"), ERole::Sway},
		{TEXT("vane"), ERole::Vane}, {TEXT("heat"), ERole::Heat}};
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*All)->Values)
	{
		const TSharedPtr<FJsonObject> J = Pair.Value.IsValid() ? Pair.Value->AsObject() : nullptr;
		if (!J.IsValid())
		{
			continue;
		}
		TUniquePtr<FConfig> C = MakeUnique<FConfig>();
		J->TryGetStringField(TEXT("art"), C->Art);
		const TArray<TSharedPtr<FJsonValue>>* PartArray = nullptr;
		if (J->TryGetArrayField(TEXT("parts"), PartArray))
		{
			for (const TSharedPtr<FJsonValue>& V : *PartArray)
			{
				const TSharedPtr<FJsonObject> P = V.IsValid() ? V->AsObject() : nullptr;
				if (!P.IsValid() || C->Parts.Num() >= 32)
				{
					continue;
				}
				FPartConfig Part;
				P->TryGetStringField(TEXT("name"), Part.Name);
				FString Role;
				P->TryGetStringField(TEXT("role"), Role);
				if (const ERole* Known = Roles.Find(Role))
				{
					Part.Role = *Known;
				}
				FString Parent;
				P->TryGetStringField(TEXT("parent"), Parent);
				Part.Parent = Parent.IsEmpty() ? INDEX_NONE : C->Parts.IndexOfByPredicate([&Parent](const FPartConfig& O) { return O.Name == Parent; });
				Part.Pivot = RobotPoint(P->TryGetField(TEXT("pivot")));
				Part.Shed = static_cast<float>(RobotNum(P, TEXT("shed"), 0.0));
				Part.Amount = static_cast<float>(RobotNum(P, TEXT("amount"), 0.0));
				Part.Side = Part.Pivot.Y < 0.0 ? -1.0f : 1.0f;
				C->Parts.Add(MoveTemp(Part));
			}
		}
		RobotPoints(J, TEXT("muzzles"), C->Muzzles);
		RobotPoints(J, TEXT("smoke"), C->Smoke);
		RobotPoints(J, TEXT("spark"), C->Spark);
		RobotPoints(J, TEXT("fire"), C->Fire);
		RobotPoints(J, TEXT("exhaust"), C->Exhaust);
		C->TrackPitchCm = static_cast<float>(RobotNum(J, TEXT("trackPitchM"), 0.0) * 100.0);
		C->TrackWidthM = static_cast<float>(RobotNum(J, TEXT("trackWidthM"), 0.8));
		C->WheelRadiusM = FMath::Max(0.02f, static_cast<float>(RobotNum(J, TEXT("wheelRadiusM"), 0.2)));
		C->Rpm = static_cast<float>(RobotNum(J, TEXT("rpm"), 0.0));
		C->RingDegrees = static_cast<float>(RobotNum(J, TEXT("ringDegrees"), 0.0));
		C->GearDegrees = static_cast<float>(RobotNum(J, TEXT("gearDegrees"), 0.0));
		C->SizeM = static_cast<float>(RobotNum(J, TEXT("sizeM"), 1.0));
		Configs.Add(Pair.Key, MoveTemp(C));
	}
}

void URobotSubsystem::MakeMeshes(FConfig& C)
{
	C.bMade = true;
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("RobotsRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	// The battered and burnt surfaces: the model's own material with those maps in.
	static const TCHAR* const LookTags[] = {TEXT(""), TEXT("_Damaged"), TEXT("_Burnt")};
	static const TCHAR* const MapNames[][2] = {{TEXT("BaseColorMap"), TEXT("BaseColor")}, {TEXT("ORMMap"), TEXT("ORM")}, {TEXT("NormalMap"), TEXT("Normal")}};
	UMaterialInstanceDynamic* Mids[static_cast<int32>(ELook::Count)] = {};
	for (int32 L = 0; L < static_cast<int32>(ELook::Count); ++L)
	{
		C.Meshes[L].SetNum(C.Parts.Num());
		C.Rows[L].SetNum(C.Parts.Num());
	}
	for (int32 I = 0; I < C.Parts.Num(); ++I)
	{
		// The body is SM_<Art>; each part's own file (partFbx in robots_art.json) lies beside it under its file's name.
		const FString Name = C.Parts[I].Name == TEXT("Body") ? TEXT("SM_") + C.Art : C.Art + TEXT("_") + C.Parts[I].Name + TEXT("_Game");
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/%s.%s"), RobotArtRoot, *C.Art, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			++MissingArt;
			UE_LOG(LogRobotDraw, Warning, TEXT("No model for %s yet (art step robot-art)"), *Name);
			continue;
		}
		C.bArt = true;
		for (int32 L = 0; L < static_cast<int32>(ELook::Count); ++L)
		{
			UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
			Component->SetStaticMesh(Mesh);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetGenerateOverlapEvents(false);
			Component->SetCanEverAffectNavigation(false);
			if (L > 0)
			{
				if (!Mids[L])
				{
					Mids[L] = UMaterialInstanceDynamic::Create(Mesh->GetMaterial(0), this);
					Keep.Add(Mids[L]);
					for (const TCHAR* const (&Map)[2] : MapNames)
					{
						const FString Texture = FString::Printf(TEXT("T_%s_%s%s"), *C.Art, Map[1], LookTags[L]);
						if (UTexture2D* Found = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s/%s/%s.%s"), RobotArtRoot, *C.Art, *Texture, *Texture), nullptr, LOAD_NoWarn | LOAD_Quiet))
						{
							Mids[L]->SetTextureParameterValue(FName(Map[0]), Found);
						}
					}
				}
				Component->SetMaterial(0, Mids[L]);
			}
			Component->SetupAttachment(Holder->GetRootComponent());
			Component->RegisterComponent();
			C.Meshes[L][I] = Component;
			Keep.Add(Component);
		}
	}
}

/** The small motion that is ours alone: tracks, rotors, recoil, heat, the antenna. */
void URobotSubsystem::Animate(FRobot& R, const colony::AircraftView& View, float Speed, float Delta)
{
	const FConfig& C = *R.Config;
	R.Clock += Delta;
	const float Turned = FMath::FindDeltaAngleRadians(R.LastYaw, View.yaw);
	R.LastYaw = View.yaw;
	const float Ran = Speed * Delta * 100.0f;
	const float Round = FMath::Clamp(Turned, -0.5f, 0.5f) * C.TrackWidthM * 50.0f;  // turning on the spot runs the sides opposite ways
	R.RunL += Ran - Round;
	R.RunR += Ran + Round;
	R.Rotor = FMath::Fmod(R.Rotor + View.spin * C.Rpm * 6.0f * Delta, 360.0f);
	// Recoil: back in two hundredths of a second, forward over a tenth, each barrel in its turn.
	const bool bShot = View.firing && bNewStep;  // the sim says it once a step: one kick a shot, however many frames show it
	if (bShot)
	{
		R.Kick[R.NextBarrel & 1] = 1.0f;
		R.NextBarrel += C.Muzzles.Num() > 1 ? 1 : 0;
		R.Heat = FMath::Min(1.0f, R.Heat + 0.05f);
	}
	for (float& Kick : R.Kick)
	{
		Kick = FMath::Max(0.0f, Kick - Delta * 11.0f);
	}
	R.Heat = FMath::Max(0.0f, R.Heat - Delta * 0.12f);
	const bool bWinds = View.target != colony::kNoEntity && View.spinUp > 0.02f;
	R.BarrelSpeed = FMath::FInterpTo(R.BarrelSpeed, bWinds ? 2160.0f * View.spinUp : 0.0f, Delta, bWinds ? 5.0f : 1.4f);
	R.Barrels = FMath::Fmod(R.Barrels + R.BarrelSpeed * Delta, 360.0f);
	// The antenna: a spring pushed by stops, starts and shots.
	const float Push = Delta > 0.0f ? FMath::Clamp((Speed - R.LastSpeed) / Delta, -12.0f, 12.0f) : 0.0f;
	R.LastSpeed = Speed;
	for (int32 Step = 0; Step < 4; ++Step)
	{
		const float Dt = Delta * 0.25f;
		R.SwaySpeed += (-160.0f * R.Sway - 3.2f * R.SwaySpeed - 55.0f * Push - (bShot ? 260.0f : 0.0f)) * Dt;
		R.Sway += R.SwaySpeed * Dt;
	}
	R.Sway = FMath::Clamp(R.Sway, -28.0f, 28.0f);
}

void URobotSubsystem::Place(FRobot& R, const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source, bool bNear)
{
	const FConfig& C = *R.Config;
	const colony::AircraftView& A = Before ? *Before : View;
	const bool bWreck = View.phase == static_cast<uint8>(colony::AircraftPhase::Wreck);
	FVector Location = Source.GetWorldOrigin() +
		FVector(FMath::Lerp(A.x, View.x, Alpha) * 100.0, FMath::Lerp(A.y, View.y, Alpha) * 100.0, FMath::Lerp(A.z, View.z, Alpha) * 100.0);
	const float Roll = A.roll + FMath::FindDeltaAngleDegrees(A.roll, View.roll) * Alpha;
	if (bWreck && FMath::Abs(Roll) > 90.0f)
	{
		Location.Z += C.SizeM * 32.0f;  // on its back: its top is what lies on the ground
	}
	const FTransform Frame(FRotator(FMath::Lerp(A.pitch, View.pitch, Alpha), FMath::RadiansToDegrees(RobotLerpAngle(A.yaw, View.yaw, Alpha)), Roll), Location);
	const float Turret = FMath::RadiansToDegrees(RobotLerpAngle(A.turretYaw, View.turretYaw, Alpha));
	const float Gun = FMath::RadiansToDegrees(FMath::Lerp(A.gunPitch, View.gunPitch, Alpha));
	const float Tilt = FMath::Lerp(A.tilt, View.tilt, Alpha);
	const float Gear = FMath::Lerp(A.gear, View.gear, Alpha);
	const float Turning = FMath::Lerp(A.steer, View.steer, Alpha);
	const FVector Up(0.0, 0.0, 1.0);
	const FVector Right(0.0, 1.0, 0.0);
	const FVector Nose(1.0, 0.0, 0.0);
	// Turning about +Y by a positive angle lowers the nose here (FQuat is right-handed about its axis in this frame).
	const auto NoseUp = [&Right](float Degrees) { return FQuat(Right, -FMath::DegreesToRadians(Degrees)); };
	const FTransform ModelTurn(FRotator(0.0f, -90.0f, 0.0f));  // the meshes have their nose at +Y
	const bool bGone = bWreck || View.phase == static_cast<uint8>(colony::AircraftPhase::Crashing);
	const ELook Look = bWreck ? ELook::Burnt : (View.health < RobotDamagedBelow || bGone ? ELook::Damaged : ELook::Clean);
	TArray<FTransform, TInlineAllocator<32>> Local;
	Local.SetNum(C.Parts.Num());
	R.Placed.SetNum(C.Parts.Num());
	uint32 Hidden = R.Off;
	for (int32 I = 0; I < C.Parts.Num(); ++I)
	{
		const FPartConfig& P = C.Parts[I];
		FTransform T = FTransform::Identity;
		bool bDraw = true;
		switch (P.Role)
		{
			case ERole::Fixed:
				break;
			case ERole::Yaw:
				T = RobotTurn(P.Pivot, FQuat(Up, FMath::DegreesToRadians(Turret)));
				break;
			case ERole::Pitch:
				T = RobotTurn(P.Pivot, NoseUp(bWreck ? -14.0f : Gun));
				break;
			case ERole::Barrel:
			{
				const float Kick = R.Kick[C.Muzzles.Num() > 1 && P.Side > 0.0f ? 1 : 0];
				T = FTransform(FVector(-P.Amount * 100.0f * Kick * Kick * (3.0f - 2.0f * Kick), 0.0, 0.0));
				break;
			}
			case ERole::Barrels:
				T = RobotTurn(P.Pivot, FQuat(Nose, FMath::DegreesToRadians(R.Barrels)));
				break;
			case ERole::Spin:
				T = RobotTurn(P.Pivot, FQuat(Up, FMath::DegreesToRadians(R.Rotor * P.Amount + 37.0f * I)));
				break;
			case ERole::Tilt:
				// Each ring leans with the push, and the two sides lean apart as it turns.
				T = RobotTurn(P.Pivot, NoseUp(-C.RingDegrees * Tilt + P.Side * FMath::Clamp(Turning, -2.0f, 2.0f) * 5.0f +
					(bNear && View.spin > 0.5f ? 1.1f * FMath::Sin(R.Clock * 2.3f + I) : 0.0f)));
				break;
			case ERole::Gear:
				T = RobotTurn(P.Pivot, NoseUp(C.GearDegrees * (1.0f - Gear)));
				break;
			case ERole::Track:
			{
				// Four copies of the loop, each a quarter of a link on: the one nearest how far this side has run is drawn.
				const float Run = P.Side > 0.0f ? R.RunR : R.RunL;
				const float Share = C.TrackPitchCm > 0.0f ? Run / C.TrackPitchCm - FMath::FloorToFloat(Run / C.TrackPitchCm) : 0.0f;
				bDraw = (FMath::FloorToInt32(Share * 4.0f + 0.5f) & 3) == FMath::RoundToInt32(P.Amount);
				break;
			}
			case ERole::Leg:
			{
				// It works up and down over the ground as it rolls, out of step with the others.
				const float Going = FMath::Clamp(FMath::Abs(R.LastSpeed) / 3.0f, 0.0f, 1.0f);
				const float Work = bNear ? Going * 2.6f * FMath::Sin(R.RunL * 0.021f + I * 2.1f) * FMath::Sin(R.RunR * 0.013f + I) : 0.0f;
				T = RobotTurn(P.Pivot, NoseUp((P.Pivot.X > 0.0 ? 1.0f : -1.0f) * (Work + (bWreck ? 9.0f + 5.0f * P.Side : 0.0f))));
				break;
			}
			case ERole::Wheel:
				T = RobotTurn(P.Pivot, NoseUp(-FMath::RadiansToDegrees((P.Side > 0.0f ? R.RunR : R.RunL) / (C.WheelRadiusM * 100.0f))));
				break;
			case ERole::Scan:
				T = RobotTurn(P.Pivot, FQuat(Up, FMath::DegreesToRadians(bGone ? 20.0f : 38.0f * FMath::Sin(R.Clock * 0.9f) * FMath::Abs(FMath::Sin(R.Clock * 0.37f)))));
				break;
			case ERole::Sway:
				T = RobotTurn(P.Pivot, NoseUp(R.Sway));
				break;
			case ERole::Vane:
				T = RobotTurn(P.Pivot, NoseUp(FMath::Clamp(View.pitch * 0.6f + P.Side * Turning * 9.0f, -22.0f, 22.0f)));
				break;
			case ERole::Heat:
				T = RobotTurn(P.Pivot, FQuat(Nose, FMath::DegreesToRadians(-P.Side * 38.0f * FMath::SmoothStep(0.15f, 0.7f, R.Heat))));
				break;
		}
		if (P.Parent != INDEX_NONE)
		{
			Local[I] = T * Local[P.Parent];
			Hidden |= (Hidden >> P.Parent & 1u) << I;  // gone with what it hung on
		}
		else
		{
			Local[I] = T;
		}
		R.Placed[I] = Local[I] * Frame;
		if (bDraw && (Hidden >> I & 1u) == 0)
		{
			R.Config->Rows[static_cast<int32>(Look)][I].Add(ModelTurn * R.Placed[I]);
		}
	}
}

void URobotSubsystem::BreakOff(FRobot& R, int32 Part, const FVector& Way)
{
	R.Off |= 1u << Part;
	if (!R.Placed.IsValidIndex(Part))
	{
		return;
	}
	const FConfig& C = *R.Config;
	const FVector Middle = R.Placed[Part].TransformPosition(C.Parts[Part].Pivot);
	const FVector Out = (Middle - R.Placed[0].GetLocation()).GetSafeNormal(1e-3, FVector(0.0, 0.0, 1.0));
	const FVector Fling = Way + Out * (180.0f + 220.0f * NextRandom()) + FVector(0.0, 0.0, 160.0f + 260.0f * NextRandom());
	const FVector Spin(9.0f * (NextRandom() - 0.5f), 9.0f * (NextRandom() - 0.5f), 7.0f * (NextRandom() - 0.5f));
	for (int32 I = 0; I < C.Parts.Num(); ++I)
	{
		// What hangs on it goes with it: a drone's arm takes its rotor.
		if (I != Part && C.Parts[I].Parent != Part)
		{
			continue;
		}
		if (Pieces.Num() >= RobotMaxPieces)
		{
			Pieces.RemoveAt(0);
		}
		FPiece& Piece = Pieces.AddDefaulted_GetRef();
		Piece.Config = R.Config;
		Piece.Part = I;
		Piece.At = R.Placed[I];
		Piece.Centre = Middle;
		Piece.Velocity = Fling;
		Piece.Spin = Spin;
		++PiecesThrown;
	}
	if (UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		Fx->SpawnSmallBurst(Middle, FMath::Clamp(C.SizeM * 0.25f, 0.25f, 0.9f));
	}
	if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>(); Sound && !C.PartOffCue.IsEmpty())
	{
		Sound->PlayCue(C.PartOffCue, Middle);
	}
}

void URobotSubsystem::Effects(FRobot& R, const colony::AircraftView& View, float Delta, bool bNear)
{
	const FConfig& C = *R.Config;
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (R.Placed.IsEmpty())
	{
		return;
	}
	const FTransform& Body = R.Placed[0];
	const FVector Middle = Body.GetLocation() + FVector(0.0, 0.0, C.SizeM * 30.0f);
	const FVector Going(View.vx * 100.0, View.vy * 100.0, View.vz * 100.0);
	const bool bWreck = View.phase == static_cast<uint8>(colony::AircraftPhase::Wreck);
	const bool bCrashing = View.phase == static_cast<uint8>(colony::AircraftPhase::Crashing);
	const auto Play = [Sound](const FString& Cue, const FVector& At)
	{
		if (Sound && !Cue.IsEmpty())
		{
			Sound->PlayCue(Cue, At);
		}
	};
	const auto Pick = [this](const TArray<FVector>& Points) { return Points.IsEmpty() ? FVector::ZeroVector : Points[FMath::Min(Points.Num() - 1, static_cast<int32>(NextRandom() * Points.Num()))]; };
	// (Its gun's flash is every gun's: UFightSubsystem draws it from the shot itself, docs/design/gun-flash.md.)
	const bool bTarget = View.target != colony::kNoEntity;
	if (bTarget && !R.bHadTarget && !bWreck && !bCrashing)
	{
		Play(C.AlertCue, Middle);
	}
	// The turret's motor, heard when it swings round fast.
	const float Swing = FMath::Abs(FMath::FindDeltaAngleRadians(R.LastTurret, View.turretYaw));
	R.LastTurret = View.turretYaw;
	R.ServoQuiet = FMath::Max(0.0f, R.ServoQuiet - Delta);
	if (Delta > 0.0f && Swing > 0.7f * Delta && R.ServoQuiet <= 0.0f && bNear && !bWreck && !bCrashing)
	{
		Play(C.ServoCue, Middle);
		R.ServoQuiet = 0.45f;
	}
	R.bHadTarget = bTarget;
	// Hit: sparks where it is struck, and what has had enough comes off.
	R.HitQuiet = FMath::Max(0.0f, R.HitQuiet - Delta);
	if (View.health < R.LastHealth - 0.0005f)
	{
		const FVector At = Body.TransformPosition(Pick(C.Spark));
		if (Fx && bNear)
		{
			Fx->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At, 45.0f + 25.0f * C.SizeM, 0.35f);
		}
		if (R.HitQuiet <= 0.0f)
		{
			Play(C.HitCue, At);
			R.HitQuiet = 0.09f;
		}
		for (int32 I = 0; I < C.Parts.Num(); ++I)
		{
			if (C.Parts[I].Shed > 0.0f && View.health < C.Parts[I].Shed && (R.Off >> I & 1u) == 0)
			{
				BreakOff(R, I, Going);
			}
		}
	}
	R.LastHealth = View.health;
	if (View.phase != R.LastPhase)
	{
		if (bCrashing)
		{
			Play(C.FailCue, Middle);
			if (Fx)
			{
				Fx->SpawnSmallBurst(Middle, FMath::Clamp(C.SizeM * 0.4f, 0.4f, 1.5f));
			}
		}
		else if (bWreck)
		{
			Play(C.CrashCue, Middle);
			R.BurnFor = 14.0f + 9.0f * C.SizeM;
			// The blow takes off whatever could still come off, bar one it may keep.
			for (int32 I = 0; I < C.Parts.Num(); ++I)
			{
				if (C.Parts[I].Shed > 0.0f && (R.Off >> I & 1u) == 0 && NextRandom() < 0.75f)
				{
					BreakOff(R, I, Going * 0.4);
				}
			}
		}
		R.LastPhase = View.phase;
	}
	if (!Fx || Delta <= 0.0f)
	{
		return;
	}
	// Hurt: it sparks now and then, smokes, and at the last burns. Falling, it trails a black streak.
	if (bCrashing)
	{
		Fx->AddTrail(Body.TransformPosition(Pick(C.Smoke)), -Going.GetSafeNormal(1e-3, FVector(0.0, 0.0, -1.0)), TEXT("puff"), Delta * (1.5f + C.SizeM));
		Fx->AddFlames(Body.TransformPosition(Pick(C.Fire)), 18.0f * C.SizeM, 8.0f * C.SizeM, 0.5f, 0.35f + 0.2f * C.SizeM, true, Delta);
	}
	else if (bWreck)
	{
		R.BurnFor -= Delta;
		if (R.BurnFor > 0.0f)
		{
			const float Fade = FMath::Clamp(R.BurnFor / 8.0f, 0.15f, 1.0f);
			Fx->AddFlames(Body.TransformPosition(C.Fire.IsEmpty() ? FVector::ZeroVector : C.Fire[0]), 26.0f * C.SizeM, 10.0f * C.SizeM, Fade, 0.4f + 0.2f * C.SizeM, true, Delta);
		}
	}
	else if (View.health < RobotDamagedBelow)
	{
		const float Bad = 1.0f - View.health / RobotDamagedBelow;
		Fx->AddTrail(Body.TransformPosition(C.Smoke.IsEmpty() ? FVector::ZeroVector : C.Smoke[0]), FVector(0.0, 0.0, 1.0), TEXT("puff"), Delta * Bad * 1.3f);
		if (View.health < 0.22f)
		{
			Fx->AddFlames(Body.TransformPosition(Pick(C.Fire)), 10.0f * C.SizeM, 4.0f * C.SizeM, 0.35f, 0.3f + 0.1f * C.SizeM, true, Delta);
		}
		R.SparkIn -= Delta;
		if (R.SparkIn <= 0.0f && bNear)
		{
			R.SparkIn = 0.5f + 2.6f * NextRandom() * (1.1f - Bad);
			const FVector At = Body.TransformPosition(Pick(C.Spark));
			Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, At, 22.0f + 10.0f * C.SizeM, 0.16f);
			Play(C.SparkCue, At);
		}
	}
	else if (bNear && !C.Exhaust.IsEmpty() && FMath::Abs(R.LastSpeed) > 0.4f)
	{
		Fx->AddTrail(Body.TransformPosition(C.Exhaust[0]), FVector(0.0, 0.0, 1.0), TEXT("puff"), Delta * 0.12f);  // the little engine working
	}
}

void URobotSubsystem::MovePieces(const USimSubsystem& Source, float Delta)
{
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const FTransform ModelTurn(FRotator(0.0f, -90.0f, 0.0f));
	for (int32 I = Pieces.Num() - 1; I >= 0; --I)
	{
		FPiece& P = Pieces[I];
		P.Age += Delta;
		if (P.Age > RobotPieceSeconds)
		{
			Pieces.RemoveAt(I);
			continue;
		}
		if (!P.bResting && Delta > 0.0f)
		{
			P.Velocity.Z -= 981.0 * Delta;
			const FVector Move = P.Velocity * Delta;
			const FQuat Turn = FQuat::MakeFromRotationVector(P.Spin * Delta);
			P.At.SetLocation(P.Centre + Move + Turn.RotateVector(P.At.GetLocation() - P.Centre));
			P.At.SetRotation((Turn * P.At.GetRotation()).GetNormalized());
			P.Centre += Move;
			const FVector Origin = Source.GetWorldOrigin();
			const double Ground = Source.SimToWorld(static_cast<float>((P.Centre.X - Origin.X) / 100.0), static_cast<float>((P.Centre.Y - Origin.Y) / 100.0), 0).Z + 6.0;
			if (P.Centre.Z < Ground)
			{
				P.At.AddToTranslation(FVector(0.0, 0.0, Ground - P.Centre.Z));
				P.Centre.Z = Ground;
				if (Fx && P.Velocity.Z < -250.0)
				{
					Fx->AddSurfaceImpact(P.Centre, FVector(0.0, 0.0, 1.0), FVector(0.0, 0.0, 1.0), 0.8f, EImpactDust::Soil);
				}
				P.Velocity = FVector(P.Velocity.X * 0.55, P.Velocity.Y * 0.55, -P.Velocity.Z * 0.28);
				P.Spin *= 0.5;
				P.bResting = P.Velocity.SizeSquared() < 2500.0;
			}
		}
		P.Config->Rows[static_cast<int32>(P.Look)][P.Part].Add(ModelTurn * P.At);
	}
}

/** Hands each instanced mesh its rows: only moved when their number is the same, made again when it changed. */
void URobotSubsystem::Flush()
{
	InstancesDrawn = 0;
	for (TPair<FString, TUniquePtr<FConfig>>& Pair : Configs)
	{
		FConfig& C = *Pair.Value;
		if (!C.bMade)
		{
			continue;
		}
		for (int32 L = 0; L < static_cast<int32>(ELook::Count); ++L)
		{
			for (int32 I = 0; I < C.Parts.Num(); ++I)
			{
				TArray<FTransform>& Rows = C.Rows[L][I];
				if (UInstancedStaticMeshComponent* Mesh = C.Meshes[L][I])
				{
					if (Mesh->GetInstanceCount() != Rows.Num())
					{
						Mesh->ClearInstances();
						if (!Rows.IsEmpty())
						{
							Mesh->AddInstances(Rows, false, true);
						}
					}
					else if (!Rows.IsEmpty())
					{
						Mesh->BatchUpdateInstancesTransforms(0, Rows, true, true, false);
					}
					InstancesDrawn += Rows.Num();
				}
				Rows.Reset();
			}
		}
	}
}

void URobotSubsystem::ClearAll()
{
	Robots.Reset();
	Pieces.Reset();
	for (TPair<FString, TUniquePtr<FConfig>>& Pair : Configs)
	{
		FConfig& C = *Pair.Value;
		C.bMade = false;
		for (int32 L = 0; L < static_cast<int32>(ELook::Count); ++L)
		{
			C.Meshes[L].Reset();
			C.Rows[L].Reset();
		}
	}
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Keep.Reset();
	InstancesDrawn = 0;
	MissingArt = 0;
}

void URobotSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("robot");
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Source || !Sim || GRobotEnable.GetValueOnGameThread() == 0)
	{
		if (!Robots.IsEmpty() || Holder)
		{
			ClearAll();
		}
		return;
	}
	const colony::Snapshot& Current = Source->GetCurrentSnapshot();
	if (Current.aircraft.empty() && Robots.IsEmpty() && Pieces.IsEmpty())
	{
		return;  // no machine on the map: nothing to do
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!bConfigRead || (PC && PC->WasInputKeyJustPressed(EKeys::F6)))
	{
		ClearAll();
		ReadConfig();
	}
	if (static_cast<uint64>(Source->GetSimGeneration()) != BuiltGeneration)
	{
		ClearAll();
		BuiltGeneration = static_cast<uint64>(Source->GetSimGeneration());
	}
	const float Delta = Source->GetSpeed() > 0 ? FMath::Min(DeltaTime, 0.1f) : 0.0f;
	const float Alpha = Source->GetBlendAlpha();
	bNewStep = Current.steps != LastStep;
	LastStep = Current.steps;
	const colony::Snapshot& Previous = Source->GetPreviousSnapshot();
	FVector Eye = FVector::ZeroVector;
	FRotator EyeWay;
	if (PC)
	{
		PC->GetPlayerViewPoint(Eye, EyeWay);
	}
	for (TPair<uint32, FRobot>& Pair : Robots)
	{
		Pair.Value.bSeen = false;
	}
	size_t At = 0;  // both snapshots list machines in the same order: walked together
	for (const colony::AircraftView& View : Current.aircraft)
	{
		const colony::AircraftSpec* Spec = Sim->aircraft().spec(View.def);
		if (!Spec || !Spec->robot)
		{
			continue;
		}
		FRobot* R = Robots.Find(View.id);
		if (!R)
		{
			TUniquePtr<FConfig>* Config = Configs.Find(UTF8_TO_TCHAR(Sim->defs().get(View.def).defName().c_str()));
			if (!Config)
			{
				continue;
			}
			if (!(*Config)->bMade)
			{
				MakeMeshes(**Config);
				const colony::Def& Def = Sim->defs().get(View.def);
				const auto Cue = [&Def](const char* Slot) { return FString(UTF8_TO_TCHAR(colony::soundSlot(Def, Slot).c_str())); };
				(*Config)->AlertCue = Cue("alert");
				(*Config)->ServoCue = Cue("servo");
				(*Config)->HitCue = Cue("hit");
				(*Config)->SparkCue = Cue("spark");
				(*Config)->PartOffCue = Cue("partOff");
				(*Config)->FailCue = Cue("fail");
				(*Config)->CrashCue = Cue("crash");
			}
			R = &Robots.Add(View.id);
			R->Config = Config->Get();
			R->LastYaw = View.yaw;
			R->LastHealth = View.health;
			R->LastPhase = View.phase;
			// One already shot up (a loaded game) has lost its parts before now.
			for (int32 I = 0; I < R->Config->Parts.Num(); ++I)
			{
				R->Off |= View.health < R->Config->Parts[I].Shed ? 1u << I : 0u;
			}
		}
		R->bSeen = true;
		const colony::AircraftView* Before = nullptr;
		while (At < Previous.aircraft.size() && Previous.aircraft[At].id < View.id)
		{
			++At;
		}
		if (At < Previous.aircraft.size() && Previous.aircraft[At].id == View.id)
		{
			Before = &Previous.aircraft[At];
		}
		const FVector Where = Source->GetWorldOrigin() + FVector(View.x * 100.0, View.y * 100.0, View.z * 100.0);
		const bool bNear = FVector::DistSquared(Where, Eye) < FMath::Square(static_cast<double>(RobotNearCm));
		const float Speed = View.vx * FMath::Cos(View.yaw) + View.vy * FMath::Sin(View.yaw);
		Animate(*R, View, Speed, Delta);
		Place(*R, View, Before, Alpha, *Source, bNear);
		Effects(*R, View, Delta, bNear);
		if (GRobotDebug.GetValueOnGameThread() != 0 && DebugClock <= 0.0f)
		{
			UE_LOG(LogRobotDraw, Display, TEXT("Robot %u: phase %s, health %.2f, %.1f m up, pitch %.1f roll %.1f, parts off %x"), View.id,
				UTF8_TO_TCHAR(colony::aircraftPhaseName(static_cast<colony::AircraftPhase>(View.phase))), View.health, View.z - View.ground, View.pitch, View.roll, R->Off);
		}
	}
	DebugClock = DebugClock <= 0.0f ? 1.0f : DebugClock - DeltaTime;
	for (auto It = Robots.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			It.RemoveCurrent();
		}
	}
	MovePieces(*Source, Delta);
	Flush();
}

bool URobotSubsystem::FindMuzzle(const FVector& SimMuzzle, FVector& Out) const
{
	double Best = FMath::Square(120.0);
	bool bFound = false;
	for (const TPair<uint32, FRobot>& Entry : Robots)
	{
		const FRobot& R = Entry.Value;
		if (!R.Config || R.Placed.IsEmpty())
		{
			continue;
		}
		const FVector Local = R.Placed[0].InverseTransformPosition(SimMuzzle);
		for (const FVector& Tip : R.Config->Muzzles)
		{
			if (const double Away = FVector::DistSquared(Tip, Local); Away < Best)
			{
				const int32 GunPart = R.Config->Parts.IndexOfByPredicate([](const FPartConfig& P) { return P.Role == ERole::Pitch; });
				Best = Away;
				Out = (R.Placed.IsValidIndex(GunPart) ? R.Placed[GunPart] : R.Placed[0]).TransformPosition(Tip);
				bFound = true;
			}
		}
	}
	return bFound;
}

bool URobotSubsystem::GetPart(uint32 Id, const FString& Part, FTransform& Out) const
{
	const FRobot* R = Robots.Find(Id);
	if (!R || !R->Config)
	{
		return false;
	}
	const int32 I = R->Config->Parts.IndexOfByPredicate([&Part](const FPartConfig& P) { return P.Name == Part; });
	if (!R->Placed.IsValidIndex(I) || (R->Off >> I & 1u) != 0)
	{
		return false;
	}
	Out = R->Placed[I];
	return true;
}
