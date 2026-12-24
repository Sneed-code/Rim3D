// The glider over a pawn's head (docs/design/gliders.md): ASimPawnActor::PlaceUnderGlider. The sim says how it flies; here its cloth
// (colony::cloth::Sail) opens, billows, tears and is folded away, and the body swings under it by its hands.
#include "PawnActor.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "MakeHumanAnimInstance.h"
#include "SimSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Glide.h"
#include "ColonySim/GlideCloth.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	namespace GliderSail = colony::cloth;

	/** Seconds the body takes to hang from it, and to stand again. */
	constexpr float PawnGliderInSeconds = 0.18f;
	constexpr float PawnGliderOutSeconds = 0.25f;
	/** Its swing under the glider: how fast it goes back and forth (radians a second) and how soon it dies down. */
	constexpr float PawnGliderSwing = 4.2f;
	constexpr float PawnGliderDamp = 0.34f;
	/** Cloth is moved point by point this near the eye (cm), for this many at once; the rest are drawn at rest. */
	constexpr double PawnGliderLiveCm = 6000.0;
	constexpr int32 PawnGliderLiveMost = 6;
	/** Of those, this near and this many are real cloth while they open, once they are torn and when they are put away. */
	constexpr double PawnGliderRealCm = 3000.0;
	constexpr int32 PawnGliderRealMost = 3;
	constexpr double PawnGliderSkinCm = 0.12;
	/** Folding up in the air goes this much quicker than on the ground. */
	constexpr float PawnGliderAirFold = 3.0f;

	/** A sail at rest (data/gliders/<def>.json, from tools/gliders/model.py), metres, in the mesh's own frame. */
	struct FPawnSail
	{
		GliderSail::SailRest Rest;
		GliderSail::Fabric Fabric;
		TArray<FVector2D> Uv;
	};

	bool PawnGliderFabric(const FString& DataRoot, const std::string& Name, GliderSail::Fabric& Out)
	{
		static GliderSail::Rules Rules;
		if (Rules.fabrics.empty())
		{
			FString Text;
			std::string Error;
			if (!FFileHelper::LoadFileToString(Text, *(DataRoot / TEXT("defs/Rules/ClothRules.json"))) || !GliderSail::readRules(TCHAR_TO_UTF8(*Text), Rules, Error))
			{
				UE_LOG(LogTemp, Warning, TEXT("Glider: no cloth rules (%s)"), UTF8_TO_TCHAR(Error.c_str()));
				return false;
			}
		}
		if (const GliderSail::Fabric* Found = Rules.fabric(Name))
		{
			Out = *Found;
			return true;
		}
		return false;
	}

	/** Null when the file isn't there or makes no sense. Game thread. */
	const FPawnSail* PawnGliderSail(const FString& DataRoot, const FString& Def)
	{
		static TMap<FString, FPawnSail> Read;
		if (const FPawnSail* Known = Read.Find(Def))
		{
			return Known->Rest.valid() ? Known : nullptr;
		}
		FPawnSail& Out = Read.Add(Def);
		FString Text;
		TSharedPtr<FJsonObject> Json;
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Uv = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Battens = nullptr;
		if (!FFileHelper::LoadFileToString(Text, *(DataRoot / TEXT("gliders") / Def + TEXT(".json"))) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid() ||
			!Json->TryGetArrayField(TEXT("points"), Points) || !Json->TryGetArrayField(TEXT("uv"), Uv) || !Json->TryGetArrayField(TEXT("battens"), Battens))
		{
			return nullptr;
		}
		const int32 Rows = static_cast<int32>(Json->GetNumberField(TEXT("rows")));
		const int32 Columns = static_cast<int32>(Json->GetNumberField(TEXT("columns")));
		const int32 Count = Rows * Columns;
		if (Rows < 3 || Columns < 3 || Points->Num() != Count * 3 || Uv->Num() != Count * 2 ||
			!PawnGliderFabric(DataRoot, TCHAR_TO_UTF8(*Json->GetStringField(TEXT("fabric"))), Out.Fabric))
		{
			return nullptr;
		}
		const FString Kind = Json->GetStringField(TEXT("kind"));
		Out.Rest.kind = Kind == TEXT("Poled") ? GliderSail::SailKind::Poled : (Kind == TEXT("Wing") ? GliderSail::SailKind::Wing : GliderSail::SailKind::Round);
		Out.Rest.rows = Rows;
		Out.Rest.columns = Columns;
		for (const TSharedPtr<FJsonValue>& Batten : *Battens)
		{
			Out.Rest.battens.push_back(static_cast<float>(Batten->AsNumber()));
		}
		Out.Uv.SetNum(Count);
		Out.Rest.points.resize(static_cast<size_t>(Count));
		for (int32 I = 0; I < Count; ++I)
		{
			// y the other way round, and pictures from the bottom up, as the model files have them.
			Out.Rest.points[static_cast<size_t>(I)] = {static_cast<float>((*Points)[I * 3]->AsNumber()), -static_cast<float>((*Points)[I * 3 + 1]->AsNumber()),
				static_cast<float>((*Points)[I * 3 + 2]->AsNumber())};
			Out.Uv[I] = FVector2D((*Uv)[I * 2]->AsNumber(), 1.0 - (*Uv)[I * 2 + 1]->AsNumber());
		}
		return &Out;
	}

	UStaticMesh* PawnGliderMesh(const FString& Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	GliderSail::Vec PawnGliderVec(const FVector& Way)
	{
		return {static_cast<float>(Way.X), static_cast<float>(Way.Y), static_cast<float>(Way.Z)};
	}

	FVector PawnGliderCm(const GliderSail::Vec& At)
	{
		return FVector(At.x, At.y, At.z) * 100.0;
	}

	bool PawnGliderRealOn()
	{
		static const IConsoleVariable* Setting = nullptr;
		if (!Setting)
		{
			Setting = IConsoleManager::Get().FindConsoleVariable(TEXT("Gfx.Cloth"));
		}
		return !Setting || Setting->GetInt() >= 2;
	}

	GliderSail::SailKind PawnGliderKind(const FString& DataRoot, const FString& Def)
	{
		const FPawnSail* Sail = PawnGliderSail(DataRoot, Def);
		return Sail ? Sail->Rest.kind : GliderSail::SailKind::Poled;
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
	GliderCloth.Reset();
	GliderSailShape = -1;
	GliderFoldPart = -1.0f;
	GliderOpen = 0.0f;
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

void ASimPawnActor::PoseGliderSail(const USimSubsystem& Bridge, const FVector& Air, float GameSeconds, float Part, float GroundZ)
{
	const FPawnSail* Known = PawnGliderSail(Bridge.GetDataRoot(), GliderDef);
	const APlayerCameraManager* Camera = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->PlayerCameraManager : nullptr;
	static uint64 CountedFrame = 0;
	static int32 LiveNow = 0;
	static int32 RealNow = 0;
	if (CountedFrame != GFrameCounter)
	{
		CountedFrame = GFrameCounter;
		LiveNow = 0;
		RealNow = 0;
	}
	const double Far = Camera ? FVector::Dist(Camera->GetCameraLocation(), GetActorLocation()) : PawnGliderLiveCm;
	const bool bLive = Known && GliderSailStill && LiveNow < PawnGliderLiveMost && Far < PawnGliderLiveCm;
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
		GliderCloth.Reset();
		if (GliderFrame)
		{
			GliderFrame->SetVisibility(true);
		}
		return;
	}
	++LiveNow;
	if (!GliderCloth)
	{
		GliderCloth = MakeShared<GliderSail::Sail>();
		GliderCloth->start(Known->Rest, Known->Fabric, GliderSeed);
		GliderSailShape = -1;
	}
	const FQuat Turn = GliderRoot->GetComponentQuat();
	const FVector Size = GliderRoot->GetComponentScale();
	const FVector Grip = GliderRoot->GetComponentLocation();
	GliderSail::SailPose Pose;
	// The model's x runs across the pawn and its y ahead: turned a quarter, as its frame is hung.
	Pose.across = PawnGliderVec(Turn.RotateVector(FVector(0.0, -1.0, 0.0)));
	Pose.ahead = PawnGliderVec(Turn.RotateVector(FVector(1.0, 0.0, 0.0)));
	Pose.up = PawnGliderVec(Turn.RotateVector(FVector(0.0, 0.0, 1.0)));
	Pose.span = static_cast<float>(Size.Y);
	Pose.chord = static_cast<float>(Size.X);
	Pose.high = static_cast<float>(Size.Z);
	Pose.air = PawnGliderVec(Air / 100.0);
	Pose.torn = GliderTorn;
	Pose.ground = Part >= 0.0f && GroundZ > -1.0e8f ? static_cast<float>((GroundZ - Grip.Z) / 100.0) : -1000.0f;
	Pose.moved = PawnGliderVec((Grip - GliderGrip) / 100.0);
	Pose.seconds = GameSeconds;
	Pose.real = PawnGliderRealOn() && Far < PawnGliderRealCm && RealNow < PawnGliderRealMost;
	if (Part >= 0.0f)
	{
		GliderCloth->fold(Pose, Part);
	}
	else
	{
		GliderCloth->fly(Pose, GliderOpen);
	}
	RealNow += GliderCloth->real() ? 1 : 0;

	const std::vector<GliderSail::Vec>& Points = GliderCloth->points();
	const std::vector<GliderSail::Vec>& Ways = GliderCloth->normals();
	const int32 Count = static_cast<int32>(Points.size());
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FProcMeshTangent> Tangents;
	Vertices.SetNumUninitialized(Count * 2);
	Normals.SetNumUninitialized(Count * 2);
	Tangents.SetNumUninitialized(Count * 2);
	const FVector Across = Turn.RotateVector(FVector(0.0, -1.0, 0.0));
	for (int32 At = 0; At < Count; ++At)
	{
		// Two skins back to back: the first seen from where its normals point, the second from behind.
		const GliderSail::Vec& Way = Ways[static_cast<size_t>(At)];
		const FVector Normal(Way.x, Way.y, Way.z);
		const FVector Tangent = (Across - Normal * FVector::DotProduct(Across, Normal)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Place = PawnGliderCm(Points[static_cast<size_t>(At)]);
		Vertices[At] = Place + Normal * PawnGliderSkinCm;
		Vertices[At + Count] = Place - Normal * PawnGliderSkinCm;
		Normals[At] = Normal;
		Normals[At + Count] = -Normal;
		Tangents[At] = FProcMeshTangent(Tangent, false);
		Tangents[At + Count] = FProcMeshTangent(Tangent, true);
	}
	if (!GliderSailLive)
	{
		// Its points are in the world's directions round the hands: it neither turns nor grows with the glider.
		GliderSailLive = NewObject<UProceduralMeshComponent>(this);
		GliderSailLive->SetMobility(EComponentMobility::Movable);
		GliderSailLive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GliderSailLive->SetCanEverAffectNavigation(false);
		GliderSailLive->bReceivesDecals = false;
		GliderSailLive->SetupAttachment(GetRootComponent());
		GliderSailLive->SetUsingAbsoluteLocation(true);
		GliderSailLive->SetUsingAbsoluteRotation(true);
		GliderSailLive->SetUsingAbsoluteScale(true);
		GliderSailLive->RegisterComponent();
		GliderSailShape = -1;
	}
	GliderSailLive->SetWorldTransform(FTransform(Grip));
	if (GliderSailShape != GliderCloth->version())
	{
		// New, or it tore: other triangles.
		GliderSailShape = GliderCloth->version();
		TArray<FVector2D> Uv;
		Uv.SetNumUninitialized(Count * 2);
		const int32 Row = Known->Rest.columns;
		for (int32 At = 0; At < Count; ++At)
		{
			const int32 From = GliderCloth->source()[static_cast<size_t>(At)];
			const double Aside = GliderCloth->aside()[static_cast<size_t>(At)];
			Uv[At] = Uv[At + Count] = Aside > 0.0 ? FMath::Lerp(Known->Uv[From], Known->Uv[From + Row], Aside) : Known->Uv[From];
		}
		const std::vector<int>& Corners = GliderCloth->triangles();
		TArray<int32> Triangles;
		Triangles.Reserve(static_cast<int32>(Corners.size()) * 2);
		for (size_t C = 0; C + 2 < Corners.size(); C += 3)
		{
			Triangles.Append({Corners[C], Corners[C + 1], Corners[C + 2]});
			Triangles.Append({Corners[C] + Count, Corners[C + 2] + Count, Corners[C + 1] + Count});
		}
		GliderSailLive->CreateMeshSection(0, Vertices, Triangles, Normals, Uv, TArray<FColor>(), Tangents, false);
		GliderSailLive->SetMaterial(0, GliderSailStill->GetMaterial(0));
	}
	else
	{
		GliderSailLive->UpdateMeshSection(0, Vertices, Normals, TArray<FVector2D>(), TArray<FColor>(), Tangents);
	}
	// Once the cloth comes down on its own, its lines are drawn from the harness to wherever it is.
	const bool bSlack = Part >= 0.0f && GliderCloth->real() && Known->Rest.kind != GliderSail::SailKind::Poled;
	if (GliderFrame)
	{
		GliderFrame->SetVisibility(!bSlack);
	}
	if (bSlack)
	{
		DrawGliderLines(FVector(0.0, 0.0, -50.0), Pose.ground * 100.0f);
	}
}

void ASimPawnActor::DrawGliderLines(const FVector& From, float GroundZ)
{
	const std::vector<GliderSail::Vec> Ends = GliderCloth->lineEnds();
	constexpr int32 Parts = 6;
	constexpr int32 Sides = 3;
	constexpr double Thick = 0.22;
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> Uv;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Triangles;
	for (const GliderSail::Vec& End : Ends)
	{
		const FVector To = PawnGliderCm(End);
		const FVector Way = To - From;
		const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		const FVector Over = FVector::CrossProduct(Side, Way).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const double Slack = FMath::Clamp(420.0 - Way.Size(), 0.0, 300.0) * 0.35;
		const int32 First = Vertices.Num();
		for (int32 I = 0; I <= Parts; ++I)
		{
			const double T = static_cast<double>(I) / Parts;
			FVector At = From + Way * T;
			At.Z = FMath::Max(At.Z - Slack * 4.0 * T * (1.0 - T), static_cast<double>(GroundZ) + Thick);
			for (int32 S = 0; S < Sides; ++S)
			{
				const double Angle = UE_DOUBLE_TWO_PI * S / Sides;
				const FVector Out = Side * FMath::Cos(Angle) + Over * FMath::Sin(Angle);
				Vertices.Add(At + Out * Thick);
				Normals.Add(Out);
				Uv.Add(FVector2D(0.5 * S / Sides, T * Way.Size() / 2.2));
				Tangents.Add(FProcMeshTangent(Way.GetSafeNormal(), false));
			}
		}
		for (int32 I = 0; I < Parts; ++I)
		{
			for (int32 S = 0; S < Sides; ++S)
			{
				const int32 A = First + I * Sides + S;
				const int32 B = First + I * Sides + (S + 1) % Sides;
				Triangles.Append({A, B, A + Sides, B, B + Sides, A + Sides});
			}
		}
	}
	if (GliderSailLive->GetNumSections() < 2)
	{
		GliderSailLive->CreateMeshSection(1, Vertices, Triangles, Normals, Uv, TArray<FColor>(), Tangents, false);
		const int32 Rope = GliderFrame ? GliderFrame->GetMaterialIndex(TEXT("GL_Rope")) : INDEX_NONE;
		GliderSailLive->SetMaterial(1, GliderFrame ? GliderFrame->GetMaterial(FMath::Max(Rope, 0)) : nullptr);
	}
	else
	{
		GliderSailLive->UpdateMeshSection(1, Vertices, Normals, Uv, TArray<FColor>(), Tangents);
	}
}

bool ASimPawnActor::PlaceUnderGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Feet, bool bAtOnce, float DeltaTime)
{
	const bool bOpen = Now.gliding.on && Now.gliding.open > 0.0f && !Now.dead && !bRagdoll && Bridge.GetSim() && Bridge.GetDefs() && Now.gliding.def.valid();
	if (!bOpen)
	{
		FoldGlider(Bridge, Now, Feet, DeltaTime);
		if (GliderWeight <= 0.0f)
		{
			return false;
		}
	}
	const float Target = bOpen ? 1.0f : 0.0f;
	GliderWeight = bAtOnce ? Target : FMath::FInterpConstantTo(GliderWeight, Target, DeltaTime, 1.0f / (bOpen ? PawnGliderInSeconds : PawnGliderOutSeconds));
	if (bOpen)
	{
		const FString Def = UTF8_TO_TCHAR(Bridge.GetDefs()->get(Now.gliding.def).defName().c_str());
		if (Def != GliderDef)
		{
			MakeGlider(Def);
			GliderSeed = static_cast<uint32>(Now.id) * 31u + static_cast<uint32>(Now.gliding.def.value) + 1u;
			GliderSwing = FVector2D::ZeroVector;
			GliderSwingRate = FVector2D::ZeroVector;
		}
		GliderFoldPart = -1.0f;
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
	if (GliderRoot && bOpen)
	{
		// The glider itself: its nose up to brake and down to dive, and it opens out from the hands.
		const double Nose = bGliderCanopy ? 0.0 : (bGliderFlare ? 17.0 : -9.0 * GliderLean) + 1.2 * FMath::Sin(static_cast<double>(GliderClock) * 1.9);
		const FQuat Held = FRotator(Nose, Facing.Yaw, FMath::RadiansToDegrees(static_cast<double>(GliderBank))).Quaternion();
		const double Spread = FMath::InterpEaseOut(0.10, 1.0, FMath::Clamp(static_cast<double>(GliderOpen), 0.0, 1.0), 2.0);
		const bool bLines = GliderDef == TEXT("Parachute_Round") || GliderDef == TEXT("Glider_Canopy");
		GliderRoot->SetWorldLocationAndRotation(Grip, Held);
		// Its span is across the body (y here), its length ahead (x).
		GliderRoot->SetWorldScale3D(bLines ? FVector(FMath::Lerp(0.25, 1.0, Spread), Spread, FMath::Lerp(1.12, 1.0, Spread)) : FVector(FMath::Lerp(0.8, 1.0, Spread), Spread, 1.0));
		const FVector Air = Facing.RotateVector(FVector(-GliderAir, 0.0, 0.0)) * 100.0 + FVector(0.0, 0.0, -Now.gliding.vz * 100.0);
		if (GliderFrame)
		{
			GliderFrame->SetVisibility(true);
		}
		PoseGliderSail(Bridge, Air, GameSeconds, -1.0f, -1.0e9f);
		GliderGrip = Grip;
	}
	return true;
}

void ASimPawnActor::FoldGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Feet, float DeltaTime)
{
	if (!GliderRoot || bGliderFoldedNow)
	{
		return;
	}
	bGliderFoldedNow = true;
	const GliderSail::SailKind Kind = PawnGliderKind(Bridge.GetDataRoot(), GliderDef);
	const float GameSeconds = FMath::Min(DeltaTime, 0.1f) * static_cast<float>(FMath::Max(Bridge.GetSpeed(), 0));
	GliderFoldPart = FMath::Max(GliderFoldPart, 0.0f) + GameSeconds * (Now.gliding.on ? PawnGliderAirFold : 1.0f) / GliderSail::foldSeconds(Kind);
	if (GliderFoldPart >= 1.0f)
	{
		DestroyGlider();
		return;
	}
	const GliderSail::FoldPose Fold = GliderSail::foldPose(Kind, GliderFoldPart);
	const FRotator Facing(0.0, DrawnYaw + PreviewSpin, 0.0);
	const double HangCm = static_cast<double>(Bridge.GetSim() ? Bridge.GetSim()->parkour().rules().hangM : 1.9f) * 100.0;
	// Poles come down in front of it, nose first, and close; what hung on lines is let go of and hauled in.
	const double Ahead = Kind == GliderSail::SailKind::Poled ? 45.0 * FMath::SmoothStep(0.0, 0.5, static_cast<double>(GliderFoldPart)) : 0.0;
	const FVector Grip = Feet + FVector(0.0, 0.0, HangCm - static_cast<double>(Fold.down) * 100.0) + Facing.RotateVector(FVector(Ahead, 0.0, 0.0));
	GliderBank *= FMath::Max(0.0f, 1.0f - GameSeconds * 6.0f);
	GliderRoot->SetWorldLocationAndRotation(Grip, FRotator(-static_cast<double>(Fold.tip), Facing.Yaw, FMath::RadiansToDegrees(static_cast<double>(GliderBank))));
	const bool bReal = GliderCloth && GliderCloth->real();
	const double Left = Kind == GliderSail::SailKind::Poled ? 1.0 - FMath::SmoothStep(0.86, 1.0, static_cast<double>(GliderFoldPart)) : (bReal ? 1.0 : 1.0 - static_cast<double>(GliderFoldPart));
	const FVector Size(Fold.chord, Fold.span, Fold.high);
	GliderRoot->SetWorldScale3D(Size);
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	PoseGliderSail(Bridge, Wind ? Wind->GetVelocityAt(Grip) : FVector::ZeroVector, GameSeconds, GliderFoldPart, Now.gliding.on ? -1.0e9f : static_cast<float>(Feet.Z));
	GliderRoot->SetWorldScale3D(Size * FMath::Max(Left, 0.02));
	GliderGrip = Grip;
}

void ASimPawnActor::HoldGlider(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Feet, float DeltaTime)
{
	// Hurt, dead or in a seat, nobody placed it under its glider this frame: that is put away all the same.
	if (GliderRoot && (GliderFoldPart >= 0.0f || bRagdoll || Now.dead || Now.mount != colony::kNoEntity))
	{
		FoldGlider(Bridge, Now, Feet, DeltaTime);
	}
	bGliderFoldedNow = false;
	// The hands stay on the bar until its poles are together.
	const float Hold = FMath::Max(GliderWeight, GliderFoldPart >= 0.0f && !bGliderCanopy && !Now.gliding.on ? 1.0f - FMath::SmoothStep(0.45f, 0.7f, GliderFoldPart) : 0.0f);
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	const bool bHold = GliderRoot && Hold > 0.0f && !bRagdoll;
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
		Anim->SetPairHand(Side == 1, Hold, Wrist, Glider.TransformVectorNoScale(FVector(0.35, 0.0, 0.94)), Glider.TransformVectorNoScale(FVector(0.94, 0.0, -0.35)),
			GetActorQuat().RotateVector(FVector(0.25, Out * 0.9, -0.35)));
	}
}
