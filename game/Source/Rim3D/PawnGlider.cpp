// The glider over a pawn's head (docs/design/gliders.md): ASimPawnActor::PlaceUnderGlider. The sim says how it flies; here its cloth
// opens, billows and flutters, and the body swings under it by its hands.
#include "PawnActor.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "MakeHumanAnimInstance.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	/** Seconds the body takes to hang from it, and to stand again. */
	constexpr float PawnGliderInSeconds = 0.18f;
	constexpr float PawnGliderOutSeconds = 0.25f;
	/** Its swing under the glider: how fast it goes back and forth (radians a second) and how soon it dies down. */
	constexpr float PawnGliderSwing = 4.2f;
	constexpr float PawnGliderDamp = 0.34f;
	/** Cloth is moved point by point this near the eye (cm), for this many at once; the rest are drawn at rest. */
	constexpr double PawnGliderLiveCm = 6000.0;
	constexpr int32 PawnGliderLiveMost = 6;
	constexpr double PawnGliderSkinCm = 0.12;

	/** A sail's points at rest (tools/gliders/model.py writes them), cm, in the mesh's own frame. */
	struct FPawnSail
	{
		int32 Rows = 0;
		int32 Columns = 0;
		TArray<FVector> Points;
		TArray<FVector2D> Uv;
		TArray<int32> Triangles;
	};

	/** Null when the file isn't there or makes no sense. Game thread. */
	const FPawnSail* PawnGliderSail(const FString& DataRoot, const FString& Def)
	{
		static TMap<FString, FPawnSail> Read;
		if (const FPawnSail* Known = Read.Find(Def))
		{
			return Known->Points.IsEmpty() ? nullptr : Known;
		}
		FPawnSail& Out = Read.Add(Def);
		FString Text;
		TSharedPtr<FJsonObject> Json;
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Uv = nullptr;
		if (!FFileHelper::LoadFileToString(Text, *(DataRoot / TEXT("gliders") / Def + TEXT(".json"))) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid() ||
			!Json->TryGetArrayField(TEXT("points"), Points) || !Json->TryGetArrayField(TEXT("uv"), Uv))
		{
			return nullptr;
		}
		const int32 Rows = static_cast<int32>(Json->GetNumberField(TEXT("rows")));
		const int32 Columns = static_cast<int32>(Json->GetNumberField(TEXT("columns")));
		const int32 Count = Rows * Columns;
		if (Rows < 2 || Columns < 2 || Points->Num() != Count * 3 || Uv->Num() != Count * 2)
		{
			return nullptr;
		}
		Out.Rows = Rows;
		Out.Columns = Columns;
		Out.Uv.SetNum(Count * 2);
		Out.Points.SetNum(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			// Metres with y the other way round, and pictures from the bottom up, as the model files have them.
			Out.Points[I] = FVector((*Points)[I * 3]->AsNumber(), -(*Points)[I * 3 + 1]->AsNumber(), (*Points)[I * 3 + 2]->AsNumber()) * 100.0;
			Out.Uv[I] = Out.Uv[I + Count] = FVector2D((*Uv)[I * 2]->AsNumber(), 1.0 - (*Uv)[I * 2 + 1]->AsNumber());
		}
		// Two skins back to back: the first seen from where its normals point, the second from behind.
		for (int32 I = 0; I + 1 < Rows; ++I)
		{
			for (int32 J = 0; J + 1 < Columns; ++J)
			{
				const int32 A = I * Columns + J;
				const int32 B = A + 1;
				const int32 C = A + Columns;
				const int32 D = C + 1;
				Out.Triangles.Append({A, B, C, C, B, D});
				Out.Triangles.Append({A + Count, C + Count, B + Count, C + Count, D + Count, B + Count});
			}
		}
		return &Out;
	}

	UStaticMesh* PawnGliderMesh(const FString& Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** How loose the cloth is at a point: 0 where it is held (its front edge, its seams' ends) to 1 at its free edge. */
	double PawnGliderLoose(const FString& Def, double Row, double Column)
	{
		if (Def == TEXT("Parachute_Round"))
		{
			return FMath::Pow(Column, 3.0);  // the skirt
		}
		if (Def == TEXT("Glider_Canopy"))
		{
			return FMath::Pow(FMath::Abs(Column - 0.49) / 0.51, 3.0);  // the back edge, top and belly
		}
		return FMath::Pow(Column, 1.6) * (0.55 + 0.45 * FMath::Abs(FMath::Sin(UE_DOUBLE_PI * FMath::Abs(Row * 2.0 - 1.0) * 2.0)));
	}
}

void ASimPawnActor::DestroyGlider()
{
	for (UActorComponent* Part : {static_cast<UActorComponent*>(GliderSailLive), static_cast<UActorComponent*>(GliderSailStill), static_cast<UActorComponent*>(GliderFrame),
			 static_cast<UActorComponent*>(GliderRoot)})
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	GliderSailLive = nullptr;
	GliderSailStill = nullptr;
	GliderFrame = nullptr;
	GliderRoot = nullptr;
	GliderDef.Reset();
}

void ASimPawnActor::MakeGlider(const FString& Def)
{
	DestroyGlider();
	GliderDef = Def;
	GliderRoot = NewObject<USceneComponent>(this);
	GliderRoot->SetMobility(EComponentMobility::Movable);
	GliderRoot->SetupAttachment(GetRootComponent());
	GliderRoot->RegisterComponent();
	const auto Hang = [this](const FString& Name) -> UStaticMeshComponent*
	{
		UStaticMesh* Mesh = PawnGliderMesh(Name);
		if (!Mesh)
		{
			UE_LOG(LogTemp, Warning, TEXT("Glider: no model %s (the codex-art step)"), *Name);
			return nullptr;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->bReceivesDecals = false;
		Part->SetupAttachment(GliderRoot);
		// The models' nose is at +y, the pawn looks along +x.
		Part->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
		Part->RegisterComponent();
		return Part;
	};
	GliderFrame = Hang(Def + TEXT("_Frame"));
	GliderSailStill = Hang(Def + TEXT("_Sail"));
}

void ASimPawnActor::PoseGliderSail(const FString& DataRoot, float Air, float Torn, float Slack)
{
	const FPawnSail* Sail = PawnGliderSail(DataRoot, GliderDef);
	const APlayerCameraManager* Camera = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->PlayerCameraManager : nullptr;
	static uint64 CountedFrame = 0;
	static int32 LiveNow = 0;
	if (CountedFrame != GFrameCounter)
	{
		CountedFrame = GFrameCounter;
		LiveNow = 0;
	}
	const bool bLive = Sail && GliderSailStill && Camera && LiveNow < PawnGliderLiveMost &&
		FVector::DistSquared(Camera->GetCameraLocation(), GetActorLocation()) < FMath::Square(PawnGliderLiveCm);
	if (GliderSailStill)
	{
		GliderSailStill->SetVisibility(!bLive);
	}
	if (GliderSailLive)
	{
		GliderSailLive->SetVisibility(bLive);
	}
	if (!bLive)
	{
		return;
	}
	++LiveNow;
	const int32 Rows = Sail->Rows;
	const int32 Columns = Sail->Columns;
	const int32 Count = Rows * Columns;
	TArray<FVector> Moved;
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FProcMeshTangent> Tangents;
	Moved.SetNumUninitialized(Count);
	Vertices.SetNumUninitialized(Count * 2);
	Normals.SetNumUninitialized(Count * 2);
	Tangents.SetNumUninitialized(Count * 2);
	// Ripples run from the held edge to the free one, quicker the faster it flies; torn cloth beats about.
	const double Fast = FMath::Clamp(static_cast<double>(Air) / 12.0, 0.15, 1.6);
	const double High = 0.7 + 1.3 * Fast + 9.0 * Slack + 7.0 * Torn;
	const double Clock = static_cast<double>(GliderClock) * (5.0 + 9.0 * Fast);
	for (int32 I = 0; I < Rows; ++I)
	{
		const double Row = static_cast<double>(I) / (Rows - 1);
		for (int32 J = 0; J < Columns; ++J)
		{
			const double Column = static_cast<double>(J) / (Columns - 1);
			const double Loose = PawnGliderLoose(GliderDef, Row, Column);
			// Whole waves round, so a round canopy's first and last row stay together.
			const double Wave = FMath::Sin(Column * 11.0 - Clock + 2.0 * FMath::Sin(Row * UE_DOUBLE_TWO_PI * 3.0)) +
				0.5 * FMath::Sin(Column * 23.0 - Clock * 1.7 + 1.5 * FMath::Sin(Row * UE_DOUBLE_TWO_PI * 7.0 + 1.0));
			const FVector& Rest = Sail->Points[I * Columns + J];
			Moved[I * Columns + J] = Rest + FVector(0.0, 0.0, High * Loose * Wave);
		}
	}
	const bool bRound = GliderDef == TEXT("Parachute_Round");
	for (int32 I = 0; I < Rows; ++I)
	{
		const int32 Before = I > 0 ? I - 1 : (bRound ? Rows - 2 : 0);
		const int32 After = I + 1 < Rows ? I + 1 : (bRound ? 1 : Rows - 1);
		for (int32 J = 0; J < Columns; ++J)
		{
			const int32 At = I * Columns + J;
			const FVector Along = Moved[After * Columns + J] - Moved[Before * Columns + J];
			const FVector Down = Moved[I * Columns + FMath::Min(J + 1, Columns - 1)] - Moved[I * Columns + FMath::Max(J - 1, 0)];
			const FVector Normal = FVector::CrossProduct(Along, Down).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			const FVector Tangent = Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
			Vertices[At] = Moved[At] + Normal * PawnGliderSkinCm;
			Vertices[At + Count] = Moved[At] - Normal * PawnGliderSkinCm;
			Normals[At] = Normal;
			Normals[At + Count] = -Normal;
			Tangents[At] = FProcMeshTangent(Tangent, false);
			Tangents[At + Count] = FProcMeshTangent(Tangent, true);
		}
	}
	if (!GliderSailLive)
	{
		GliderSailLive = NewObject<UProceduralMeshComponent>(this);
		GliderSailLive->SetMobility(EComponentMobility::Movable);
		GliderSailLive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GliderSailLive->SetCanEverAffectNavigation(false);
		GliderSailLive->bReceivesDecals = false;
		GliderSailLive->SetupAttachment(GliderRoot);
		GliderSailLive->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
		GliderSailLive->RegisterComponent();
		GliderSailLive->CreateMeshSection(0, Vertices, Sail->Triangles, Normals, Sail->Uv, TArray<FColor>(), Tangents, false);
		GliderSailLive->SetMaterial(0, GliderSailStill->GetMaterial(0));
	}
	else
	{
		GliderSailLive->UpdateMeshSection(0, Vertices, Normals, Sail->Uv, TArray<FColor>(), Tangents);
	}
}

bool ASimPawnActor::PlaceUnderGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Feet, bool bAtOnce, float DeltaTime)
{
	const bool bOpen = Now.gliding.on && Now.gliding.open > 0.0f && !Now.dead && !bRagdoll && Bridge.GetSim() && Bridge.GetDefs() && Now.gliding.def.valid();
	if (!bOpen && GliderWeight <= 0.0f && GliderOpen <= 0.0f)
	{
		return false;
	}
	const float Target = bOpen ? 1.0f : 0.0f;
	GliderWeight = bAtOnce ? Target : FMath::FInterpConstantTo(GliderWeight, Target, DeltaTime, 1.0f / (bOpen ? PawnGliderInSeconds : PawnGliderOutSeconds));
	if (bOpen)
	{
		const FString Def = UTF8_TO_TCHAR(Bridge.GetDefs()->get(Now.gliding.def).defName().c_str());
		if (Def != GliderDef)
		{
			MakeGlider(Def);
			GliderSwing = FVector2D::ZeroVector;
			GliderSwingRate = FVector2D::ZeroVector;
		}
		const float Alpha = Bridge.GetBlendAlpha();
		const colony::ThingView::Gliding* Old = Before && Before->gliding.on ? &Before->gliding : &Now.gliding;
		GliderBank = FMath::Lerp(Old->bank, Now.gliding.bank, Alpha);
		GliderLean = FMath::Lerp(Old->lean, Now.gliding.lean, Alpha);
		GliderAir = FMath::Lerp(Old->air, Now.gliding.air, Alpha);
		GliderOpen = FMath::Lerp(Old->open, Now.gliding.open, Alpha);
		GliderTorn = Now.gliding.torn;
		bGliderCanopy = Now.gliding.canopy;
		bGliderFlare = Now.gliding.phase == static_cast<uint8>(colony::GlidePhase::Flare);
	}
	else
	{
		GliderOpen = FMath::FInterpConstantTo(GliderOpen, 0.0f, DeltaTime, 1.0f / PawnGliderOutSeconds);
	}
	const float GameSeconds = FMath::Min(DeltaTime, 0.1f) * static_cast<float>(FMath::Max(Bridge.GetSpeed(), 0));
	GliderClock += GameSeconds;
	// The body: it trails behind its hands the faster it goes, comes forward to land, and leans over with the bank. It gets there
	// by swinging, as anything that hangs does.
	const float Trail = bGliderFlare ? -16.0f : (bGliderCanopy ? 3.0f : 6.0f + 1.1f * FMath::Min(GliderAir, 20.0f) + 16.0f * FMath::Max(GliderLean, 0.0f) - 10.0f * FMath::Max(-GliderLean, 0.0f));
	const FVector2D Wanted(-Trail, FMath::RadiansToDegrees(GliderBank));
	const int32 Parts = FMath::Clamp(FMath::CeilToInt32(GameSeconds / 0.02f), 0, 8);
	for (int32 I = 0; I < Parts; ++I)
	{
		const double Step = static_cast<double>(GameSeconds) / Parts;
		GliderSwingRate += ((Wanted - GliderSwing) * FMath::Square(static_cast<double>(PawnGliderSwing)) - GliderSwingRate * (2.0 * PawnGliderDamp * PawnGliderSwing)) * Step;
		GliderSwing += GliderSwingRate * Step;
	}
	const FRotator Facing(0.0, DrawnYaw + PreviewSpin, 0.0);
	const double Weight = FMath::SmoothStep(0.0, 1.0, static_cast<double>(GliderWeight));
	const FRotator Hung(GliderSwing.X * Weight, Facing.Yaw, GliderSwing.Y * Weight);
	const double HangCm = static_cast<double>(Bridge.GetSim() ? Bridge.GetSim()->parkour().rules().hangM : 1.9f) * 100.0;
	const FVector Grip = Feet + FVector(0.0, 0.0, HangCm);
	SetActorLocationAndRotation(FMath::Lerp(Feet, Grip - Hung.RotateVector(FVector(0.0, 0.0, HangCm)), Weight), Hung);
	if (GliderRoot)
	{
		// The glider itself: its nose up to brake and down to dive, and it opens out from the hands.
		const double Nose = bGliderCanopy ? 0.0 : (bGliderFlare ? 17.0 : -9.0 * GliderLean) + 1.2 * FMath::Sin(static_cast<double>(GliderClock) * 1.9);
		const FQuat Held = FRotator(Nose, Facing.Yaw, FMath::RadiansToDegrees(static_cast<double>(GliderBank))).Quaternion();
		const double Spread = FMath::InterpEaseOut(0.10, 1.0, FMath::Clamp(static_cast<double>(GliderOpen), 0.0, 1.0), 2.0);
		const bool bLines = GliderDef == TEXT("Parachute_Round") || GliderDef == TEXT("Glider_Canopy");
		GliderRoot->SetWorldLocationAndRotation(Grip, Held);
		// Its span is across the body (y here), its length ahead (x).
		GliderRoot->SetWorldScale3D(bLines ? FVector(FMath::Lerp(0.25, 1.0, Spread), Spread, FMath::Lerp(1.12, 1.0, Spread)) : FVector(FMath::Lerp(0.8, 1.0, Spread), Spread, 1.0));
		PoseGliderSail(Bridge.GetDataRoot(), GliderAir, GliderTorn, 1.0f - static_cast<float>(Spread));
		if (!bOpen && GliderOpen <= 0.0f)
		{
			DestroyGlider();
		}
	}
	return true;
}

void ASimPawnActor::HoldGlider()
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	const bool bHold = GliderRoot && GliderWeight > 0.0f && !bRagdoll;
	if (!Anim || (!bHold && !bGliderHeld))
	{
		return;
	}
	bGliderHeld = bHold;
	if (!bHold)
	{
		Anim->SetPairHand(false, 0.0f);
		Anim->SetPairHand(true, 0.0f);
		return;
	}
	const FTransform Glider(GliderRoot->GetComponentQuat(), GliderRoot->GetComponentLocation());
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// An overhand grip on the bar or the handles: the wrist under and behind it, the fingers over it, the palm ahead.
		const double Out = Side == 0 ? -1.0 : 1.0;
		const FVector Wrist = Glider.TransformPosition(FVector(-3.0, Out * 25.0, -8.0));
		Anim->SetPairHand(Side == 1, GliderWeight, Wrist, Glider.TransformVectorNoScale(FVector(0.35, 0.0, 0.94)), Glider.TransformVectorNoScale(FVector(0.94, 0.0, -0.35)),
			GetActorQuat().RotateVector(FVector(0.25, Out * 0.9, -0.35)));
	}
}
