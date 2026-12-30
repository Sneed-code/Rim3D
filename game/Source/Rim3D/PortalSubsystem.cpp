#include "PortalSubsystem.h"

#include <algorithm>
#include <vector>

#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<float> GPortalSize(
		TEXT("Portal.Size"), 1.0f, TEXT("How fine the picture in a dimensional door is (1 as made, 0.5 half as many points each way)."), ECVF_Default);
	TAutoConsoleVariable<int32> GPortalLumen(
		TEXT("Portal.Lumen"), 1, TEXT("Bounced light in the picture of a dimensional door (0: cheaper, darker in the shade)."), ECVF_Default);
	TAutoConsoleVariable<int32> GPortalShow(
		TEXT("Portal.Show"), 1, TEXT("Whether a dimensional door shows the other side (0: only its edge)."), ECVF_Default);

	constexpr float PortalField = 1.6f;        // radii: as far as the air round it is bent (DoorLook.ush)
	constexpr double PortalFar = 40000.0;      // cm: past it nobody could see what is in it
	constexpr double PortalSlackCm = 45.0;     // whoever comes out of the far end is seen this far before it
	constexpr double PortalInsideCm = 12.0;    // the camera is in the ball this far before its middle point is
	constexpr int32 PortalSizes[] = {384, 1024, 1536};
	constexpr int32 PortalSizeCount = UE_ARRAY_COUNT(PortalSizes);
	constexpr float PortalShutLead = 0.35f;    // Spell_DoorShut starts as it begins to draw together
	constexpr uint64 PortalHum = 0x504f0000ull;
	constexpr float PortalJetLast = 0.45f;     // seconds a jet outlives the sim's last word of it

	float PortalSeconds(const colony::PortalPair& Pair, float Alpha)
	{
		return FMath::Max(0.0f, static_cast<float>(Pair.age) - 1.0f + Alpha) / colony::portal::kStepsASecond;
	}

	FVector PortalPlace(const FVector& Origin, const colony::PortalEnd& End) { return Origin + FVector(End.x, End.y, End.z) * 100.0; }
}

bool UPortalSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPortalSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPortalSubsystem, STATGROUP_Tickables);
}

void UPortalSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UPortalSubsystem::OnSimEvent);
	}
	// The pictures are taken once the player's camera has moved this frame, or the window would lag behind it.
	AfterHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPortalSubsystem::AfterActors);
}

void UPortalSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	FWorldDelegates::OnWorldPostActorTick.Remove(AfterHandle);
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Eyes.Reset();
	Pictures.Reset();
	Super::Deinitialize();
}

void UPortalSubsystem::Forget()
{
	for (TMap<uint32, FLook>* Some : {&Looks, &Seeds})
	{
		for (TPair<uint32, FLook>& Pair : *Some)
		{
			if (UStaticMeshComponent* Mesh = Pair.Value.Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
		}
		Some->Reset();
	}
	for (TPair<uint32, FJet>& Pair : Jets)
	{
		if (UProceduralMeshComponent* Mesh = Pair.Value.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Jets.Reset();
	Shown.Reset();
	ShutHeard.Reset();
	Unmark(true);
}

bool UPortalSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		DoorMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::DoorMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		FallMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Water/M_Waterfall.M_Waterfall"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!DoorMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step door-art): a dimensional door works but can't be seen"), SpellFxData::DoorMaterial);
		}
	}
	return Cube && DoorMaterial;
}

bool UPortalSubsystem::EnsureScene()
{
	IsReady();
	if (Holder)
	{
		return true;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("PortalRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

void UPortalSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim() || !Event.def.valid() || Source->GetSim()->defs().get(Event.def).text("kind", "") != "DimensionalDoor")
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	const bool bFirst = Event.message == "open";
	if (bFirst || Event.message == "opens")
	{
		Stats.Opened += bFirst ? 1 : 0;
		if (Blast)
		{
			Blast->AddHazeRing(At, 6.0f, 430.0f, 0.40f, 0.70f);  // the air is thrust aside as fast as it opens
		}
		if (Sounds)
		{
			Sounds->PlayCue(TEXT("Spell_DoorOpen"), At);
		}
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (UShooterFeelSubsystem* Feel = PC && PC->PlayerCameraManager ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At)) * 0.01f / 18.0f, 0.0f, 1.0f);
			if (Near > 0.0f)
			{
				Feel->AddShake(0.22f * Near, 0.4f, 12.0f);
			}
		}
	}
	else if (Event.message == "shut")
	{
		++Stats.Shut;
	}
	else if (Event.message == "through")
	{
		++Stats.Through;
		if (Blast)
		{
			Blast->AddHazeRing(At, 60.0f, 210.0f, 0.30f, 0.35f);  // the surface gives and closes again
		}
		if (Sounds)
		{
			Sounds->PlayCue(TEXT("Spell_DoorPass"), At);
		}
	}
	else if (Event.message == "water")
	{
		// The amount is what runs out of that end now; which end it is goes by where it is.
		for (const colony::PortalPair& Pair : Source->GetCurrentSnapshot().portals)
		{
			for (int32 End = 0; End < 2; ++End)
			{
				if (colony::portal::away(Pair.end[End], Event.x, Event.y, Event.z) < 0.5f)
				{
					FJet& Jet = Jets.FindOrAdd(Pair.id * 2 + static_cast<uint32>(End));
					Jet.Rate = Jet.Rate > 0.0f ? FMath::Lerp(Jet.Rate, Event.amount, 0.4f) : Event.amount;
					Jet.Fresh = 0.0f;
				}
			}
		}
	}
}

void UPortalSubsystem::DrawLook(FLook& Look, const FVector& At, float RadiusM, float Open, float Clock, float Seed)
{
	UStaticMeshComponent* Mesh = Look.Mesh.Get();
	if (!Mesh)
	{
		Mesh = NewObject<UStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->bVisibleInSceneCaptureOnly = false;
		Mesh->bHiddenInSceneCapture = true;  // no door is seen in a door
		Mesh->TranslucencySortPriority = 3;
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(DoorMaterial, Mesh);
		Mesh->SetMaterial(0, Own);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		Look.Mesh = Mesh;
		Look.Material = Own;
		if (Own)
		{
			Own->SetScalarParameterValue(TEXT("Ready"), 0.0f);
		}
	}
	const float Side = 2.0f * PortalField * RadiusM;
	Mesh->SetWorldTransform(FTransform(FQuat::Identity, At, FVector(static_cast<double>(Side))));
	Mesh->SetVisibility(Open > 0.001f);
	if (UMaterialInstanceDynamic* Material = Look.Material.Get())
	{
		Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(Side, Side, Side));
		Material->SetScalarParameterValue(TEXT("Radius"), RadiusM);
		Material->SetScalarParameterValue(TEXT("Open"), Open);
		Material->SetScalarParameterValue(TEXT("Clock"), Clock);
		Material->SetScalarParameterValue(TEXT("Seed"), Seed);
	}
}

void UPortalSubsystem::HoldSeed(uint32 Caster, const FVector& Palm, float Grown)
{
	if (Grown <= 0.02f || !EnsureScene() || !IsReady())
	{
		return;
	}
	FLook& Look = Seeds.FindOrAdd(Caster);
	Look.bSeen = true;
	DrawLook(Look, Palm, 0.13f, Grown, FMath::Fmod(static_cast<float>(GetWorld()->GetTimeSeconds()), 600.0f) * 2.0f, 0.4f);
}

FVector UPortalSubsystem::CameraBack(const FVector& Camera, const FVector& Body, const FVector& Shift)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Shift.IsNearlyZero() || !Source || !Source->GetSim() || !IsReady() || GPortalShow.GetValueOnGameThread() == 0)
	{
		return FVector::ZeroVector;
	}
	const FVector Eye = Camera - Shift;
	for (const colony::PortalPair& Pair : Source->GetCurrentSnapshot().portals)
	{
		for (int32 End = 0; End < 2; ++End)
		{
			const FVector Here = PortalPlace(Source->GetWorldOrigin(), Pair.end[End]);
			const FVector There = PortalPlace(Source->GetWorldOrigin(), Pair.end[1 - End]);
			if (!(There - Here).Equals(Shift, 5.0))
			{
				continue;
			}
			const double Radius = static_cast<double>(colony::portal::radiusNow(Pair)) * 100.0;
			// In the ball: from here on both places show the same, so it may go over. Or they are no longer seen through it.
			const FVector Nearest = FMath::ClosestPointOnSegment(Here, Eye, Body - Shift);
			if (FVector::Dist(Eye, Here) < Radius + PortalInsideCm || FVector::Dist(Nearest, Here) > Radius * 0.92)
			{
				return FVector::ZeroVector;
			}
			++Stats.BehindFrames;
			return -Shift;
		}
	}
	return FVector::ZeroVector;
}

void UPortalSubsystem::Unmark(bool bAll)
{
	for (auto It = Marks.CreateIterator(); It; ++It)
	{
		if (bAll || It.Value().Seen != GFrameCounter)
		{
			UPrimitiveComponent* Part = It.Key().Get();
			if (Part && Part->CustomDepthStencilValue == SpellFxData::StencilDoor)
			{
				Part->SetRenderCustomDepth(It.Value().bDrawn);
				Part->SetCustomDepthStencilValue(It.Value().Stencil);
			}
			It.RemoveCurrent();
		}
	}
}

void UPortalSubsystem::MarkThoseGoingIn(const USimSubsystem& Source)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	int32 Marked = 0;
	TArray<USceneComponent*> Parts;
	for (const colony::ThingView& View : Now.things)
	{
		if (!Pawns || View.category != colony::ThingCategory::Pawn)
		{
			continue;
		}
		bool bClose = false;
		for (const colony::PortalPair& Pair : Now.portals)
		{
			for (const colony::PortalEnd& End : Pair.end)
			{
				bClose = bClose || (FMath::Abs(View.x - End.x) < Pair.radius + 1.6f && FMath::Abs(View.y - End.y) < Pair.radius + 1.6f && FMath::Abs(View.z + 0.9f - End.z) < Pair.radius + 2.4f);
			}
		}
		ASimPawnActor* Actor = bClose ? Pawns->FindPawn(View.id) : nullptr;
		USceneComponent* Root = Actor ? Actor->GetRootComponent() : nullptr;
		if (!Root)
		{
			continue;
		}
		Parts.Reset();
		Root->GetChildrenComponents(true, Parts);
		Parts.Add(Root);
		for (USceneComponent* Part : Parts)
		{
			UMeshComponent* Mesh = Cast<UMeshComponent>(Part);
			if (!Mesh || !Mesh->IsVisible())
			{
				continue;
			}
			FWas* Was = Marks.Find(Mesh);
			if (!Was)
			{
				if (Mesh->bRenderCustomDepth && Mesh->CustomDepthStencilValue != 0)
				{
					continue;  // somebody else's mark (an outline, stopped time): theirs goes first
				}
				Was = &Marks.Add(Mesh);
				Was->bDrawn = Mesh->bRenderCustomDepth;
				Was->Stencil = Mesh->CustomDepthStencilValue;
				Mesh->SetRenderCustomDepth(true);
				Mesh->SetCustomDepthStencilValue(SpellFxData::StencilDoor);
			}
			Was->Seen = GFrameCounter;
			++Marked;
		}
	}
	Stats.MarkedMost = FMath::Max(Stats.MarkedMost, Marked);
}

void UPortalSubsystem::DrawJets(const USimSubsystem& Source, float Delta)
{
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	for (auto It = Jets.CreateIterator(); It; ++It)
	{
		FJet& Jet = It.Value();
		Jet.Fresh += Delta;
		const colony::PortalPair* Pair = Shown.FindByPredicate([&It](const colony::PortalPair& One) { return One.id == It.Key() / 2; });
		if (!Pair || Jet.Fresh > PortalJetLast)
		{
			if (UProceduralMeshComponent* Old = Jet.Mesh.Get())
			{
				Old->DestroyComponent();
			}
			It.RemoveCurrent();
			continue;
		}
		const colony::PortalEnd& End = Pair->end[It.Key() % 2];
		const FVector Middle = PortalPlace(Source.GetWorldOrigin(), End);
		const FVector Foot = Source.SimToWorld(End.x, End.y, End.level);
		const FVector Mouth = Middle - FVector(0.0, 0.0, static_cast<double>(Pair->radius) * 82.0);
		const double Drop = (Mouth.Z - Foot.Z) * 0.01;
		if (Drop < 0.4 || !FallMaterial || !EnsureScene())
		{
			continue;  // it stands in the water or on the ground: the flood itself shows it
		}
		// A round stream: as thick as that much water is at the speed it leaves with, drawn together as it falls faster.
		constexpr int32 Rows = 18;
		constexpr int32 Columns = 14;
		constexpr double Leaves = 2.2;
		const double Thick = FMath::Clamp(FMath::Sqrt(static_cast<double>(Jet.Rate) / (UE_DOUBLE_PI * Leaves)), 0.10, static_cast<double>(Pair->radius) * 0.55);
		const double Fade1 = FMath::Clamp(1.0 - (static_cast<double>(Jet.Fresh) - 0.25) / 0.2, 0.0, 1.0);
		TArray<FVector> Points;
		TArray<FVector> Normals;
		TArray<FVector2D> Uv0;
		TArray<FVector2D> Uv1;
		TArray<FVector2D> Uv2;
		TArray<FColor> Colors;
		const double Falls = (FMath::Sqrt(Leaves * Leaves + 2.0 * 9.81 * Drop) - Leaves) / 9.81;
		for (int32 R = 0; R <= Rows; ++R)
		{
			const double S = static_cast<double>(R) / Rows;
			const double T = Falls * S;
			const double Speed = Leaves + 9.81 * T;
			const double Down = Leaves * T + 0.5 * 9.81 * T * T;
			const double Wide = Thick * (0.55 * FMath::Sqrt(Leaves / Speed) + 0.45 + 0.35 * S * S);  // drawn together, then breaking up
			for (int32 C = 0; C <= Columns; ++C)
			{
				const double Round = UE_DOUBLE_TWO_PI * C / Columns;
				const FVector Out(FMath::Cos(Round), FMath::Sin(Round), 0.0);
				Points.Add(Out * (Wide * 100.0) - FVector(0.0, 0.0, Down * 100.0));
				Normals.Add(Out);
				Uv0.Emplace(Round * Thick, Down);
				Uv1.Emplace(Speed, 0.0);
				Uv2.Emplace(S, Drop);
				Colors.Emplace(255, 255, 255, static_cast<uint8>(FMath::RoundToInt(235.0 * Fade1 * FMath::Clamp(S / 0.06 + 0.25, 0.0, 1.0))));
			}
		}
		UProceduralMeshComponent* Mesh = Jet.Mesh.Get();
		if (!Mesh)
		{
			Mesh = NewObject<UProceduralMeshComponent>(Holder);
			Mesh->bUseAsyncCooking = false;
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(false);
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->SetupAttachment(Holder->GetRootComponent());
			Mesh->SetUsingAbsoluteLocation(true);
			Mesh->RegisterComponent();
			Mesh->SetMaterial(0, FallMaterial);
			Jet.Mesh = Mesh;
			TArray<int32> Triangles;
			for (int32 R = 0; R < Rows; ++R)
			{
				for (int32 C = 0; C < Columns; ++C)
				{
					const int32 A = R * (Columns + 1) + C;
					Triangles.Append({A, A + Columns + 1, A + 1, A + 1, A + Columns + 1, A + Columns + 2});
				}
			}
			Mesh->CreateMeshSection(0, Points, Triangles, Normals, Uv0, Uv1, Uv2, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
		}
		else
		{
			Mesh->UpdateMeshSection(0, Points, Normals, Uv0, Uv1, Uv2, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>());
		}
		Mesh->SetWorldLocation(Mouth);
		if (Blast)
		{
			const float Mist = FMath::Clamp(Jet.Rate * 0.7f, 0.15f, 1.0f);
			if (FMath::FRand() < Delta * 22.0f * Mist)
			{
				Blast->AddEntrySmoke(Foot + FMath::VRand() * (Thick * 90.0) + FVector(0.0, 0.0, 12.0), FMath::VRand() * 90.0 + FVector(0.0, 0.0, 110.0), 12.0f, 70.0f + 60.0f * Mist, 0.8f, 0.30f, FLinearColor(0.80f, 0.86f, 0.90f), 0.0f);
			}
		}
		if (Sounds)
		{
			Sounds->HoldLoop(TEXT("Amb_Waterfall"), PortalHum + 0x8000ull + (It.Key() & 0x7fffu), Foot, FMath::Clamp(0.25f + 0.5f * Jet.Rate, 0.25f, 1.0f));
		}
		++Stats.JetFrames;
	}
}

void UPortalSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("doors");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		if (!Looks.IsEmpty() || !Seeds.IsEmpty() || !Shown.IsEmpty())
		{
			Forget();
		}
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();  // another game, or a load
	}
	const std::vector<colony::PortalPair>& Now = Source->GetCurrentSnapshot().portals;
	if (Now.empty() && Looks.IsEmpty() && Seeds.IsEmpty() && Shown.IsEmpty() && Jets.IsEmpty() && Marks.IsEmpty())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const float Delta = FMath::Min(DeltaTime, 0.25f) * Pace;
	const FVector Origin = Source->GetWorldOrigin();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	Shown.Reset();
	for (const colony::PortalPair& Pair : Now)
	{
		Shown.Add(Pair);
		const float Seconds = PortalSeconds(Pair, Source->GetBlendAlpha());
		const float Life = static_cast<float>(Pair.life) / colony::portal::kStepsASecond;
		const float Open = colony::portal::openness(Seconds, Life);
		const bool bShuts = Seconds >= Life - PortalShutLead && !ShutHeard.Contains(Pair.id);
		for (int32 End = 0; End < 2; ++End)
		{
			const FVector At = PortalPlace(Origin, Pair.end[End]);
			if (EnsureScene() && IsReady())
			{
				FLook& Look = Looks.FindOrAdd(Pair.id * 2 + static_cast<uint32>(End));
				Look.bSeen = true;
				DrawLook(Look, At, Pair.radius, Open, Seconds + 3.0f, End == 0 ? 0.17f : 0.61f);
				++Stats.EndFrames;
			}
			if (Sounds && Pace > 0.0f)
			{
				if (bShuts)
				{
					Sounds->PlayCue(TEXT("Spell_DoorShut"), At);
				}
				Sounds->HoldLoop(TEXT("Spell_DoorHold"), PortalHum + ((Pair.id * 2 + static_cast<uint32>(End)) & 0x7fffu), At, FMath::Clamp(Open, 0.0f, 1.0f));
			}
		}
		if (bShuts && Pace > 0.0f)
		{
			ShutHeard.Add(Pair.id);
		}
	}
	if (!Now.empty())
	{
		MarkThoseGoingIn(*Source);
	}
	Unmark(false);
	DrawJets(*Source, Delta);
	for (TMap<uint32, FLook>* Some : {&Looks, &Seeds})
	{
		for (auto It = Some->CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				if (UStaticMeshComponent* Mesh = It.Value().Mesh.Get())
				{
					Mesh->DestroyComponent();
				}
				It.RemoveCurrent();
				continue;
			}
			It.Value().bSeen = false;
		}
	}
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}

bool UPortalSubsystem::Capture(int32 End, const FVector& Eye, const FRotator& Turn, float Fov, const FVector& Here, const FVector& There, float RadiusM, UMaterialInstanceDynamic& Into)
{
	const double Radius = static_cast<double>(RadiusM) * 100.0;
	const FVector To = Here - Eye;
	const double Away = To.Size();
	const FVector Ahead = Turn.Vector();
	const double Half = FMath::DegreesToRadians(static_cast<double>(Fov)) * 0.5;
	// Out of the picture altogether, or too far: no picture is taken.
	const double Aside = Away > 1.0 ? FMath::Acos(FMath::Clamp(FVector::DotProduct(To / Away, Ahead), -1.0, 1.0)) : 0.0;
	const double Wide = Away > Radius * 1.02 ? FMath::Asin(Radius / Away) : UE_DOUBLE_PI * 0.5;
	if (Away > PortalFar || Aside > Half * 1.25 + Wide)
	{
		return false;
	}
	// Far enough off the second eye looks at the ball alone, so all its points go into it. Close to, it looks the way the player does.
	const bool bOwn = Wide < 0.62;
	const FVector Look = bOwn ? To / Away : Ahead;
	const double Open = bOwn ? FMath::Tan(Wide) * 1.10 : FMath::Tan(FMath::Min(Half, 1.2)) * 1.12;
	while (Eyes.Num() < 2)
	{
		USceneCaptureComponent2D* New = NewObject<USceneCaptureComponent2D>(Holder);
		New->SetupAttachment(Holder->GetRootComponent());
		New->SetUsingAbsoluteLocation(true);
		New->SetUsingAbsoluteRotation(true);
		New->bCaptureEveryFrame = false;
		New->bCaptureOnMovement = false;
		New->bAlwaysPersistRenderingState = true;  // its shadows and bounced light carry on from frame to frame
		New->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
		New->bOverride_CustomNearClippingPlane = true;
		New->ShowFlags.SetMotionBlur(false);
		New->ShowFlags.SetBloom(false);
		New->ShowFlags.SetLensFlares(false);
		New->ShowFlags.SetDepthOfField(false);
		New->ShowFlags.SetEyeAdaptation(false);
		New->ShowFlags.SetScreenSpaceReflections(false);
		New->ShowFlags.SetContactShadows(false);
		New->RegisterComponent();
		Eyes.Add(New);
	}
	Pictures.SetNum(2 * PortalSizeCount);
	USceneCaptureComponent2D* Second = Eyes[End];
	const int32 Step = Wide > 0.30 ? 2 : Wide > 0.10 ? 1 : 0;
	const int32 Size = FMath::Clamp(FMath::RoundToInt32(static_cast<float>(PortalSizes[Step]) * GPortalSize.GetValueOnGameThread()), 64, 2048);
	TObjectPtr<UTextureRenderTarget2D>& Picture = Pictures[End * PortalSizeCount + Step];
	if (!Picture)
	{
		Picture = NewObject<UTextureRenderTarget2D>(this);
		Picture->RenderTargetFormat = RTF_RGBA16f;
		Picture->ClearColor = FLinearColor::Black;
		Picture->InitAutoFormat(static_cast<uint32>(Size), static_cast<uint32>(Size));
		Picture->UpdateResourceImmediate(true);
	}
	else if (Picture->SizeX != Size)
	{
		Picture->ResizeTarget(static_cast<uint32>(Size), static_cast<uint32>(Size));
	}
	const bool bLumen = GPortalLumen.GetValueOnGameThread() != 0;
	Second->ShowFlags.SetLumenGlobalIllumination(bLumen);
	Second->ShowFlags.SetLumenReflections(false);
	Second->bCameraCutThisFrame = Second->TextureTarget != Picture;
	Second->TextureTarget = Picture;
	const FRotator Facing = Look.Rotation();
	Second->FOVAngle = static_cast<float>(FMath::RadiansToDegrees(2.0 * FMath::Atan(Open)));
	// Nothing between the second eye and the far ball may stand before the window; whoever has just come out of it may.
	Second->CustomNearClippingPlane = static_cast<float>(FMath::Max(FVector::DotProduct(To, Look) - Radius - PortalSlackCm, 5.0));
	Second->SetWorldLocationAndRotation(Eye + (There - Here), Facing);
	Second->CaptureSceneDeferred();
	const FRotationMatrix Axes(Facing);
	const FVector Right = Axes.GetScaledAxis(EAxis::Y) / Open;
	const FVector Up = Axes.GetScaledAxis(EAxis::Z) / Open;
	Into.SetTextureParameterValue(TEXT("Seen"), Picture);
	Into.SetVectorParameterValue(TEXT("CamF"), FLinearColor(Look));
	Into.SetVectorParameterValue(TEXT("CamR"), FLinearColor(Right));
	Into.SetVectorParameterValue(TEXT("CamU"), FLinearColor(Up));
	Into.SetScalarParameterValue(TEXT("Ready"), 1.0f);
	++Stats.Captures;
	return true;
}

void UPortalSubsystem::AfterActors(UWorld* World, ELevelTick TickType, float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	if (World != GetWorld() || Shown.IsEmpty() || !Holder || !Source || !Source->GetSim())
	{
		return;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const APlayerCameraManager* Camera = PC ? PC->PlayerCameraManager : nullptr;
	if (!Camera)
	{
		return;
	}
	const colony::PortalPair& Pair = Shown.Last();
	for (int32 End = 0; End < 2; ++End)
	{
		FLook* Look = Looks.Find(Pair.id * 2 + static_cast<uint32>(End));
		UMaterialInstanceDynamic* Into = Look ? Look->Material.Get() : nullptr;
		const FVector Here = PortalPlace(Source->GetWorldOrigin(), Pair.end[End]);
		const FVector There = PortalPlace(Source->GetWorldOrigin(), Pair.end[1 - End]);
		if (Into && (GPortalShow.GetValueOnGameThread() == 0 || !Capture(End, Camera->GetCameraLocation(), Camera->GetCameraRotation(), Camera->GetFOVAngle(), Here, There, Pair.radius, *Into)))
		{
			Into->SetScalarParameterValue(TEXT("Ready"), 0.0f);
		}
	}
}
