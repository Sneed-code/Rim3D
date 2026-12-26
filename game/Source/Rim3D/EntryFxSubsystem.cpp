#include "EntryFxSubsystem.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "SimSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "ColonySim/Defs.h"
#include "ColonySim/EntryHeat.h"

DEFINE_LOG_CATEGORY_STATIC(LogEntryFx, Log, All);

namespace
{
	const TCHAR* const EntrySheathPath = TEXT("/Game/Rim3D/Generated/Fights/M_EntrySheath.M_EntrySheath");
	const TCHAR* const EntryHullPath = TEXT("/Game/Rim3D/Generated/Fights/M_EntryHullHeat.M_EntryHullHeat");
	const TCHAR* const EntryTrailPath = TEXT("/Game/Rim3D/Generated/Fights/M_EntryTrail.M_EntryTrail");

	// Faster than this between two frames (m/s) is a jump, not a flight (nothing we draw flies at 30 km/s).
	constexpr float kEntryJumpMps = 30000.0f;

	TAutoConsoleVariable<int32> GEntryFxOn(TEXT("Entry.Fx"), 1, TEXT("1: atmospheric entry heating drawn on falling bodies (UEntryFxSubsystem); 0: off."));
	TAutoConsoleVariable<float> GEntryBright(TEXT("Entry.Bright"), 1.0f, TEXT("Scales every glow of atmospheric entry (sheath, wake, trail, hull)."));
	TAutoConsoleVariable<float> GEntryAltitude(TEXT("Entry.AltitudeM"), 0.0f, TEXT("Added to a body's world height (m) when its caller gives no flight."));
	TAutoConsoleVariable<int32> GEntryLog(TEXT("Entry.Log"), 0, TEXT("1: log each entry body's speed, height, plasma and hull temperature once a second."));

	/** One sheath layer: how its surface is pushed and streamed back, and how it is lit. */
	struct FEntryLayerLook
	{
		float Push;
		float ShockFollow;
		float Share;
		float Pinch;
		float Turb;
		float FadeKind;
		float StreakLo;
		float StreakHi;
		int32 SortPriority;
	};

	// Inner sheath (hot, tight to the hull), outer shock (faint, out to the bow shock's cone), wake (long, ragged).
	constexpr FEntryLayerLook EntryLayers[] = {
		{1.0f, 0.0f, 0.30f, 0.30f, 0.12f, 0.0f, 0.40f, 1.40f, 12},
		{1.0f, 1.0f, 0.12f, 1.00f, 0.00f, 1.0f, 0.70f, 1.30f, 10},
		{1.3f, 0.0f, 1.00f, 0.85f, 0.22f, 2.0f, 0.05f, 1.90f, 11},
	};

	FLinearColor EntryReadColour(const colony::Def& Def, const char* Path, const FLinearColor& Fallback)
	{
		if (Def.count(Path) < 3)
		{
			return Fallback;
		}
		return FLinearColor(static_cast<float>(Def.numberAt(Path, 0, Fallback.R)), static_cast<float>(Def.numberAt(Path, 1, Fallback.G)),
			static_cast<float>(Def.numberAt(Path, 2, Fallback.B)));
	}

	float EntryReadNumber(const colony::Def& Def, const char* Path, float Fallback)
	{
		return Def.has(Path) ? static_cast<float>(Def.number(Path, Fallback)) : Fallback;
	}

	FLinearColor EntryVector(const FVector& V)
	{
		return FLinearColor(static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z), 0.0f);
	}
}

bool UEntryFxSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UEntryFxSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEntryFxSubsystem, STATGROUP_Tickables);
}

void UEntryFxSubsystem::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	UEntryFxSubsystem* This = CastChecked<UEntryFxSubsystem>(InThis);
	for (FBody& Entry : This->Bodies)
	{
		Collector.AddReferencedObjects(Entry.Layers);
		Collector.AddReferencedObjects(Entry.LayerMids);
		Collector.AddReferencedObject(Entry.HullMid);
		Collector.AddReferencedObject(Entry.OldOverlay);
		Collector.AddReferencedObject(Entry.Light);
		Collector.AddReferencedObject(Entry.Trail);
		Collector.AddReferencedObject(Entry.TrailMid);
	}
	Super::AddReferencedObjects(InThis, Collector);
}

void UEntryFxSubsystem::Deinitialize()
{
	for (FBody& Entry : Bodies)
	{
		DropBodyParts(Entry);
		if (Entry.Trail)
		{
			Entry.Trail->DestroyComponent();
		}
	}
	Bodies.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Super::Deinitialize();
}

bool UEntryFxSubsystem::LoadArt()
{
	if (!bArtTried)
	{
		bArtTried = true;
		SheathMaterial = LoadObject<UMaterialInterface>(nullptr, EntrySheathPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		HullMaterial = LoadObject<UMaterialInterface>(nullptr, EntryHullPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		TrailMaterial = LoadObject<UMaterialInterface>(nullptr, EntryTrailPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!SheathMaterial || !HullMaterial || !TrailMaterial)
		{
			UE_LOG(LogEntryFx, Warning, TEXT("Entry heating: no M_EntrySheath / M_EntryHullHeat / M_EntryTrail (art step fight-materials): not drawn"));
		}
	}
	return SheathMaterial && HullMaterial && TrailMaterial;
}

void UEntryFxSubsystem::ReadRules()
{
	if (bRulesRead)
	{
		return;
	}
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	if (!Defs)
	{
		return;  // the defs are not loaded yet: the built-in numbers for now, read again later
	}
	bRulesRead = true;
	Rules = colony::entry::entryRulesFrom(*Defs);
	if (const colony::Def* Def = Defs->find("Rules", "EntryRules"))
	{
		SheathCore = EntryReadColour(*Def, "look.sheathCore", SheathCore);
		SheathHot = EntryReadColour(*Def, "look.sheathHot", SheathHot);
		SheathEdge = EntryReadColour(*Def, "look.sheathEdge", SheathEdge);
		WakeTail = EntryReadColour(*Def, "look.wakeTail", WakeTail);
		SmokeTint = EntryReadColour(*Def, "look.smokeTint", SmokeTint);
		SheathBright = EntryReadNumber(*Def, "look.sheathBright", SheathBright);
		ShockBright = EntryReadNumber(*Def, "look.shockBright", ShockBright);
		WakeBright = EntryReadNumber(*Def, "look.wakeBright", WakeBright);
		TrailBright = EntryReadNumber(*Def, "look.trailBright", TrailBright);
		HullBright = EntryReadNumber(*Def, "look.hullBright", HullBright);
		SmokeOpacity = EntryReadNumber(*Def, "look.smokeOpacity", SmokeOpacity);
		MaxBodies = FMath::Clamp(FMath::RoundToInt32(EntryReadNumber(*Def, "look.maxBodies", static_cast<float>(MaxBodies))), 1, 200);
		TrailPoints = FMath::Clamp(FMath::RoundToInt32(EntryReadNumber(*Def, "look.trailPoints", static_cast<float>(TrailPoints))), 4, 256);
	}
}

bool UEntryFxSubsystem::IsReady()
{
	return GEntryFxOn.GetValueOnGameThread() != 0 && LoadArt();
}

int32 UEntryFxSubsystem::Begin(UMeshComponent* Body, float Bluntness)
{
	UWorld* World = GetWorld();
	if (!Body || !World || !IsReady() || Bodies.Num() >= MaxBodies)
	{
		return 0;
	}
	ReadRules();
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("EntryRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
#if WITH_EDITOR
		Holder->SetActorLabel(TEXT("EntryFx"));
#endif
	}
	FBody& Entry = Bodies.AddDefaulted_GetRef();
	Entry.Handle = NextHandle++;
	Entry.Body = Body;
	Entry.Bluntness = FMath::Clamp(Bluntness, 0.1f, 2.0f);
	if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Body); Static && Static->GetStaticMesh())
	{
		Entry.LocalBox = Static->GetStaticMesh()->GetBoundingBox();
	}
	else if (const USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Body); Skinned && Skinned->GetSkeletalMeshAsset())
	{
		Entry.LocalBox = Skinned->GetSkeletalMeshAsset()->GetBounds().GetBox();
	}
	if (!Entry.LocalBox.IsValid)
	{
		Entry.LocalBox = Body->CalcBounds(FTransform::Identity).GetBox();
	}
	MakeLayers(Entry, *Body);
	return Entry.Handle;
}

void UEntryFxSubsystem::MakeLayers(FBody& Entry, UMeshComponent& Body)
{
	// The sheath: the body's own mesh again, three times, each with its layer of M_EntrySheath. Attached to the body, so
	// it rides along in the same frame (no lag at speed), and a skinned body's copy follows its pose.
	const int32 Slots = FMath::Max(1, Body.GetNumMaterials());
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(EntryLayers); ++Index)
	{
		const FEntryLayerLook& LayerLook = EntryLayers[Index];
		UMeshComponent* Layer = nullptr;
		if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(&Body))
		{
			UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Holder);
			Copy->bDisallowNanite = true;  // translucent, and pushed by its material
			Copy->SetStaticMesh(Static->GetStaticMesh());
			Layer = Copy;
		}
		else if (USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(&Body))
		{
			USkeletalMeshComponent* Copy = NewObject<USkeletalMeshComponent>(Holder);
			Copy->SetSkeletalMesh(Skinned->GetSkeletalMeshAsset());
			Layer = Copy;
		}
		if (!Layer)
		{
			UE_LOG(LogEntryFx, Warning, TEXT("Entry heating: %s is neither a static nor a skeletal mesh: no sheath"), *Body.GetName());
			break;
		}
		Layer->SetMobility(EComponentMobility::Movable);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		Layer->SetReceivesDecals(false);
		Layer->SetTranslucentSortPriority(LayerLook.SortPriority);
		// Its drawn shape reaches tens of body widths back: keep it from being culled as the body's own box.
		Layer->SetBoundsScale(40.0f);
		// Hidden in game, not invisible: a caller showing its body with SetVisibility(true, true) must not show these too.
		Layer->SetHiddenInGame(true);
		Layer->RegisterComponent();
		Layer->AttachToComponent(&Body, FAttachmentTransformRules::SnapToTargetIncludingScale);
		if (USkeletalMeshComponent* Follower = Cast<USkeletalMeshComponent>(Layer))
		{
			Follower->SetLeaderPoseComponent(Cast<USkeletalMeshComponent>(&Body));
		}
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(SheathMaterial, Layer);
		Mid->SetScalarParameterValue(TEXT("Push"), LayerLook.Push);
		Mid->SetScalarParameterValue(TEXT("ShockFollow"), LayerLook.ShockFollow);
		Mid->SetScalarParameterValue(TEXT("Share"), LayerLook.Share);
		Mid->SetScalarParameterValue(TEXT("Pinch"), LayerLook.Pinch);
		Mid->SetScalarParameterValue(TEXT("Turb"), LayerLook.Turb);
		Mid->SetScalarParameterValue(TEXT("FadeKind"), LayerLook.FadeKind);
		Mid->SetScalarParameterValue(TEXT("StreakLo"), LayerLook.StreakLo);
		Mid->SetScalarParameterValue(TEXT("StreakHi"), LayerLook.StreakHi);
		Mid->SetVectorParameterValue(TEXT("Core"), SheathCore);
		Mid->SetVectorParameterValue(TEXT("Hot"), SheathHot);
		Mid->SetVectorParameterValue(TEXT("Edge"), SheathEdge);
		Mid->SetVectorParameterValue(TEXT("Tail"), WakeTail);
		for (int32 Slot = 0; Slot < Slots; ++Slot)
		{
			Layer->SetMaterial(Slot, Mid);
		}
		Entry.Layers.Add(Layer);
		Entry.LayerMids.Add(Mid);
	}
	// The hull's own glow over its skin, whatever materials it has.
	Entry.OldOverlay = Body.GetOverlayMaterial();
	Entry.HullMid = UMaterialInstanceDynamic::Create(HullMaterial, Holder);
	Entry.HullMid->SetScalarParameterValue(TEXT("HullK"), colony::entry::kAmbientK);
	Entry.HullMid->SetScalarParameterValue(TEXT("GlowFrom"), Rules.hullGlowFromK);
	Body.SetOverlayMaterial(Entry.HullMid);

	Entry.Light = NewObject<UPointLightComponent>(Holder);
	Entry.Light->SetupAttachment(Holder->GetRootComponent());
	Entry.Light->SetMobility(EComponentMobility::Movable);
	Entry.Light->SetIntensityUnits(ELightUnits::Candelas);
	Entry.Light->SetIntensity(0.0f);
	Entry.Light->SetCastShadows(false);
	Entry.Light->SetVisibility(false);
	Entry.Light->RegisterComponent();

	Entry.Trail = NewObject<UProceduralMeshComponent>(Holder);
	Entry.Trail->SetupAttachment(Holder->GetRootComponent());
	Entry.Trail->SetMobility(EComponentMobility::Movable);
	Entry.Trail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Entry.Trail->SetCanEverAffectNavigation(false);
	Entry.Trail->SetCastShadow(false);
	Entry.Trail->SetTranslucentSortPriority(9);
	Entry.Trail->RegisterComponent();
	Entry.TrailMid = UMaterialInstanceDynamic::Create(TrailMaterial, Entry.Trail);
}

void UEntryFxSubsystem::DropBodyParts(FBody& Entry)
{
	for (UMeshComponent* Layer : Entry.Layers)
	{
		if (Layer)
		{
			Layer->DestroyComponent();
		}
	}
	Entry.Layers.Reset();
	Entry.LayerMids.Reset();
	if (UMeshComponent* Body = Entry.Body.Get(); Body && Entry.HullMid && Body->GetOverlayMaterial() == Entry.HullMid)
	{
		Body->SetOverlayMaterial(Entry.OldOverlay);
	}
	Entry.HullMid = nullptr;
	if (Entry.Light)
	{
		Entry.Light->DestroyComponent();
		Entry.Light = nullptr;
	}
}

UEntryFxSubsystem::FBody* UEntryFxSubsystem::Find(int32 Handle)
{
	return Handle > 0 ? Bodies.FindByPredicate([Handle](const FBody& Entry) { return Entry.Handle == Handle; }) : nullptr;
}

const UEntryFxSubsystem::FBody* UEntryFxSubsystem::Find(int32 Handle) const
{
	return Handle > 0 ? Bodies.FindByPredicate([Handle](const FBody& Entry) { return Entry.Handle == Handle; }) : nullptr;
}

void UEntryFxSubsystem::SetFlight(int32 Handle, const FVector& Way, float SpeedMps, float AltitudeM)
{
	if (FBody* Entry = Find(Handle))
	{
		Entry->bFlightSet = true;
		Entry->Way = Way.GetSafeNormal(UE_SMALL_NUMBER, Entry->Way);
		Entry->SpeedMps = FMath::Max(0.0f, SpeedMps);
		Entry->AltitudeM = AltitudeM;
	}
}

void UEntryFxSubsystem::SetHullAtLeast(int32 Handle, float Kelvin)
{
	if (FBody* Entry = Find(Handle))
	{
		Entry->HullFloorK = Kelvin;
		Entry->HullK = FMath::Max(Entry->HullK, Kelvin);
	}
}

void UEntryFxSubsystem::End(int32 Handle)
{
	if (FBody* Entry = Find(Handle); Entry && !Entry->bEnding)
	{
		Entry->bEnding = true;
		DropBodyParts(*Entry);
	}
}

void UEntryFxSubsystem::EndAll()
{
	for (FBody& Entry : Bodies)
	{
		if (!Entry.bEnding)
		{
			Entry.bEnding = true;
			DropBodyParts(Entry);
		}
	}
}

int32 UEntryFxSubsystem::GetActive() const
{
	int32 Count = 0;
	for (const FBody& Entry : Bodies)
	{
		Count += Entry.bEnding ? 0 : 1;
	}
	return Count;
}

float UEntryFxSubsystem::GetPlasma(int32 Handle) const
{
	const FBody* Entry = Find(Handle);
	return Entry ? Entry->Look.plasma : 0.0f;
}

float UEntryFxSubsystem::GetHullK(int32 Handle) const
{
	const FBody* Entry = Find(Handle);
	return Entry ? Entry->HullK : 0.0f;
}

void UEntryFxSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("entry fx");
	if (Bodies.IsEmpty() || DeltaTime <= 0.0f)
	{
		return;
	}
	ReadRules();
	Clock += DeltaTime;
	FVector Eye = FVector::ZeroVector;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0))
	{
		Eye = Camera->GetCameraLocation();
	}
	for (int32 Index = Bodies.Num() - 1; Index >= 0; --Index)
	{
		FBody& Entry = Bodies[Index];
		if (!Entry.bEnding && !Entry.Body.IsValid())
		{
			Entry.bEnding = true;
			DropBodyParts(Entry);
		}
		StepBody(Entry, DeltaTime, Eye);
		if (Entry.bEnding && Entry.Points.IsEmpty())
		{
			if (Entry.Trail)
			{
				Entry.Trail->DestroyComponent();
			}
			Bodies.RemoveAt(Index);
		}
	}
}

void UEntryFxSubsystem::StepBody(FBody& Entry, float DeltaTime, const FVector& Eye)
{
	namespace entry = colony::entry;
	const float TrailLife = FMath::Max(0.1f, Rules.trailSecondsMax);
	for (FTrailPoint& Point : Entry.Points)
	{
		Point.Age += DeltaTime;
	}
	Entry.Points.RemoveAll([TrailLife](const FTrailPoint& Point) { return Point.Age >= TrailLife; });
	UMeshComponent* Body = Entry.Body.Get();
	if (Entry.bEnding || !Body)
	{
		Entry.EndAge += DeltaTime;
		DrawTrail(Entry, Eye, 0.0f);
		return;
	}
	const FTransform Xf = Body->GetComponentTransform();
	const float Scale = FMath::Max(0.01f, static_cast<float>(Xf.GetMaximumAxisScale()));
	const FVector CentreLocal = Entry.LocalBox.GetCenter();
	const FVector At = Xf.TransformPosition(CentreLocal);
	float MovedCm = Entry.bHasLast ? static_cast<float>(FVector::Dist(At, Entry.LastAt)) : 0.0f;
	if (MovedCm > kEntryJumpMps * 100.0f * DeltaTime)
	{
		// Put somewhere else (a film's cut): not a flight. Its trail so far stays where it was laid.
		MovedCm = 0.0f;
		Entry.bHasLast = false;
		Entry.Points.Reset();
	}
	if (!Entry.bFlightSet)
	{
		// No caller's flight: its own motion in the world and its height.
		if (Entry.bHasLast && MovedCm > 0.01f)
		{
			Entry.Way = (At - Entry.LastAt) / MovedCm;
		}
		if (Entry.bHasLast)
		{
			Entry.SpeedMps = MovedCm / 100.0f / DeltaTime;
		}
		Entry.AltitudeM = static_cast<float>(At.Z) / 100.0f + GEntryAltitude.GetValueOnGameThread();
	}
	Entry.bFlightSet = false;
	Entry.LastAt = At;
	Entry.bHasLast = true;

	// The body as the air meets it: its box measured along the way it flies and across it (the model's own frame).
	const FVector FlowLocal = Xf.InverseTransformVectorNoScale(Entry.Way).GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 0.0, -1.0));
	const FVector Up = FMath::Abs(FlowLocal.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector;
	const FVector E1 = FVector::CrossProduct(FlowLocal, Up).GetSafeNormal();
	const FVector E2 = FVector::CrossProduct(FlowLocal, E1);
	FVector Corners[8];
	Entry.LocalBox.GetVertices(Corners);
	float Min[3] = {UE_BIG_NUMBER, UE_BIG_NUMBER, UE_BIG_NUMBER};
	float Max[3] = {-UE_BIG_NUMBER, -UE_BIG_NUMBER, -UE_BIG_NUMBER};
	for (const FVector& Corner : Corners)
	{
		const float Along[3] = {static_cast<float>(FVector::DotProduct(Corner, FlowLocal)), static_cast<float>(FVector::DotProduct(Corner, E1)),
			static_cast<float>(FVector::DotProduct(Corner, E2))};
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Min[Axis] = FMath::Min(Min[Axis], Along[Axis]);
			Max[Axis] = FMath::Max(Max[Axis], Along[Axis]);
		}
	}
	entry::EntryBody Shape;
	Shape.lengthM = (Max[0] - Min[0]) * Scale / 100.0f;
	Shape.widthM = (Max[1] - Min[1]) * Scale / 100.0f;
	Shape.heightM = (Max[2] - Min[2]) * Scale / 100.0f;
	Shape.bluntness = Entry.Bluntness;
	Entry.Look = entry::evaluate(Rules, Shape, Entry.SpeedMps, Entry.AltitudeM);
	const entry::EntryLook& Look = Entry.Look;
	Entry.HullK = entry::stepHullK(Rules, Entry.HullK, FMath::Max(Look.hullTargetK, Entry.HullFloorK), DeltaTime);
	const float Bright = FMath::Max(0.0f, GEntryBright.GetValueOnGameThread());
	const float AcrossM = Shape.across();
	const float AcrossLocal = AcrossM * 100.0f / Scale;
	const FVector NoseLocal = CentreLocal + FlowLocal * (Max[0] - FVector::DotProduct(CentreLocal, FlowLocal));
	const FVector Nose = Xf.TransformPosition(NoseLocal);

	// The sheath, pushed off the hull by the shock's standoff and streamed out into the wake (all in the model's frame).
	const bool bSheath = Look.plasma > 0.01f;
	if (bSheath != Entry.bSheathShown)
	{
		Entry.bSheathShown = bSheath;
		for (UMeshComponent* Layer : Entry.Layers)
		{
			if (Layer)
			{
				Layer->SetHiddenInGame(!bSheath);
			}
		}
	}
	if (bSheath)
	{
		++SheathFrames;
		const float LayerBright[] = {SheathBright, ShockBright, WakeBright};
		for (int32 Index = 0; Index < Entry.LayerMids.Num(); ++Index)
		{
			UMaterialInstanceDynamic* Mid = Entry.LayerMids[Index];
			if (!Mid)
			{
				continue;
			}
			Mid->SetVectorParameterValue(TEXT("Flow"), EntryVector(FlowLocal));
			Mid->SetVectorParameterValue(TEXT("Nose"), EntryVector(NoseLocal));
			Mid->SetVectorParameterValue(TEXT("Centre"), EntryVector(CentreLocal));
			Mid->SetScalarParameterValue(TEXT("Standoff"), Look.standoffM * 100.0f / Scale);
			Mid->SetScalarParameterValue(TEXT("ShockRc"), Look.shockCurvatureM * 100.0f / Scale);
			Mid->SetScalarParameterValue(TEXT("ShockTan"), FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Look.coneDeg, 1.0f, 80.0f))));
			Mid->SetScalarParameterValue(TEXT("Wake"), Look.wakeM * 100.0f / Scale);
			Mid->SetScalarParameterValue(TEXT("Across"), AcrossLocal);
			Mid->SetScalarParameterValue(TEXT("BodyLength"), Shape.lengthM * 100.0f / Scale);
			Mid->SetScalarParameterValue(TEXT("Plasma"), Look.plasma);
			Mid->SetScalarParameterValue(TEXT("Bright"), LayerBright[FMath::Min(Index, 2)] * Bright);
		}
	}
	if (Entry.HullMid)
	{
		Entry.HullMid->SetVectorParameterValue(TEXT("Flow"), EntryVector(FlowLocal));
		Entry.HullMid->SetVectorParameterValue(TEXT("Centre"), EntryVector(CentreLocal));
		Entry.HullMid->SetScalarParameterValue(TEXT("HullK"), Entry.HullK);
		Entry.HullMid->SetScalarParameterValue(TEXT("Bright"), HullBright * Bright);
	}

	// The light it throws: the plasma's, and the hull's own dull glow after it. Nothing from a body not shown yet.
	const bool bShown = Body->IsVisible();
	const float HullGlow = entry::hullGlow(Rules, Entry.HullK);
	if (Entry.Light)
	{
		const float Candelas = bShown ? (Look.lightCandelas + 0.04f * Rules.lightPerM2 * Shape.widthM * Shape.heightM * HullGlow) * Bright : 0.0f;
		Entry.Light->SetVisibility(Candelas > 1.0f);
		if (Candelas > 1.0f)
		{
			const entry::EntryColour Hot = entry::blackbody(Look.plasma > 0.05f ? 2600.0f + 2400.0f * Look.plasma : Entry.HullK);
			Entry.Light->SetWorldLocation(Nose - Entry.Way * (AcrossM * 40.0f));
			Entry.Light->SetIntensity(Candelas);
			Entry.Light->SetAttenuationRadius(FMath::Clamp(AcrossM * 3000.0f, 3000.0f, 60000.0f));
			Entry.Light->SetLightColor(FLinearColor(Hot.r, Hot.g, Hot.b));
		}
	}

	UBlastFxSubsystem* Fx = bShown && GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	// Burning flakes of the hull shed off its shoulders, streaking back (at this speed a spark is a line).
	if (Fx && Look.sparksPerSecond > 0.01f && Fx->HasFx(UBlastFxSubsystem::EFx::SparkShower))
	{
		Entry.SparkDebt += DeltaTime * Look.sparksPerSecond;
		const FVector Side = FVector::CrossProduct(Entry.Way, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		const FVector Lift = FVector::CrossProduct(Side, Entry.Way).GetSafeNormal();
		int32 Made = 0;
		while (Entry.SparkDebt >= 1.0f && Made < 6)
		{
			Entry.SparkDebt -= 1.0f;
			++Made;
			const float Angle = Random.FRandRange(0.0f, UE_TWO_PI);
			const float RimCm = AcrossM * 50.0f * Random.FRandRange(0.9f, 1.15f);
			const FVector Rim = Nose + (Side * FMath::Cos(Angle) + Lift * FMath::Sin(Angle)) * RimCm - Entry.Way * (AcrossM * 100.0f * Random.FRandRange(0.3f, 4.0f));
			Fx->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, Rim, AcrossM * 50.0f * Random.FRandRange(0.4f, 1.0f), 0.18f,
				FLinearColor(1.0f, 0.62f, 0.28f), 2.5f * Look.plasma * Bright, -Entry.Way, 5.0f);
		}
		Entry.SparkDebt = FMath::Min(Entry.SparkDebt, 1.0f);
	}
	// Smoke off the hot skin once the plasma has gone (char outgassing): laid by the distance flown, so a fast body leaves
	// a line; each puff swells, thins and drifts on the wind. While the plasma glows the smoke is hidden in it.
	const float Smoke = entry::hullSmoke(Rules, Entry.HullK) * (1.0f - Look.plasma);
	if (Fx && Smoke > 0.02f && MovedCm > 0.0f && Fx->GetSpritesAlive() < 2000)
	{
		const float AcrossCm = AcrossM * 100.0f;
		const float SpacingCm = FMath::Max(10.0f, Rules.smokeSpacingWidths * AcrossCm);
		Entry.SmokeDebtCm += MovedCm;
		const int32 Cap = FMath::Max(1, FMath::CeilToInt32(30.0f * DeltaTime));
		const int32 Owed = FMath::FloorToInt32(Entry.SmokeDebtCm / SpacingCm);
		const int32 Count = FMath::Min(Owed, Cap);
		// Too many owed (a fast body): fewer, bigger puffs spaced out along the whole way it came this frame.
		const float Step = Owed > 0 ? MovedCm / static_cast<float>(FMath::Max(Count, 1)) : 0.0f;
		const float Life = FMath::Clamp(Rules.smokeSeconds * FMath::Sqrt(FMath::Max(0.1f, AcrossM)), 3.0f, 30.0f);
		const float Bigger = Owed > Count && Count > 0 ? FMath::Sqrt(static_cast<float>(Owed) / static_cast<float>(Count)) : 1.0f;
		for (int32 Puff = 0; Puff < Count; ++Puff)
		{
			const FVector Where = At - Entry.Way * (Shape.lengthM * 50.0f + Step * static_cast<float>(Puff)) + Random.VRand() * (AcrossCm * 0.15f);
			const FVector Drift = Random.VRand() * (AcrossCm * 0.08f) - Entry.Way * (AcrossCm * 0.05f);
			Fx->AddEntrySmoke(Where, Drift, AcrossCm * 1.1f * Bigger, AcrossCm * Random.FRandRange(4.5f, 7.0f) * Bigger, Life * Random.FRandRange(0.8f, 1.2f),
				SmokeOpacity * Smoke, SmokeTint, HullGlow);
			++SmokePuffs;
		}
		Entry.SmokeDebtCm = FMath::Fmod(Entry.SmokeDebtCm, SpacingCm);
	}
	else
	{
		Entry.SmokeDebtCm = 0.0f;
	}

	// The ionised trail: a point each half width flown while the plasma glows.
	if (bShown && Look.plasma > 0.01f)
	{
		const float GapCm = AcrossM * 50.0f;
		if (Entry.Points.IsEmpty() || FVector::Dist(Entry.Points.Last().At, At) >= GapCm)
		{
			Entry.Points.Add({At, 0.0f, Look.plasma});
			if (Entry.Points.Num() > TrailPoints)
			{
				Entry.Points.RemoveAt(0, Entry.Points.Num() - TrailPoints);
			}
		}
	}
	DrawTrail(Entry, Eye, AcrossM * 100.0f);

	if (GEntryLog.GetValueOnGameThread() != 0)
	{
		Entry.LogDebt += DeltaTime;
		if (Entry.LogDebt >= 1.0f)
		{
			Entry.LogDebt = 0.0f;
			UE_LOG(LogEntryFx, Display, TEXT("Entry %d: %.0f m/s at %.1f km, Mach %.1f, %.0f kW/m2, plasma %.2f, hull %.0f K, standoff %.2f m, wake %.0f m, body %.1f x %.1f x %.1f m"),
				Entry.Handle, Entry.SpeedMps, Entry.AltitudeM / 1000.0f, Look.mach, Look.fluxWm2 / 1000.0f, Look.plasma, Entry.HullK, Look.standoffM, Look.wakeM,
				Shape.lengthM, Shape.widthM, Shape.heightM);
		}
	}
}

void UEntryFxSubsystem::DrawTrail(FBody& Entry, const FVector& Eye, float AcrossCm)
{
	if (!Entry.Trail)
	{
		return;
	}
	// Oldest first; with the body still flying, its own place is the newest point (the trail meets the wake).
	TArray<FTrailPoint> Line = Entry.Points;
	if (AcrossCm > 0.0f && !Line.IsEmpty() && Entry.Look.plasma > 0.01f)
	{
		Line.Add({Entry.LastAt, 0.0f, Entry.Look.plasma});
	}
	if (Line.Num() < 2)
	{
		Entry.Trail->ClearAllMeshSections();
		return;
	}
	if (AcrossCm <= 0.0f)
	{
		AcrossCm = FMath::Max(50.0f, static_cast<float>(FVector::Dist(Line[0].At, Line[1].At)) * 2.0f);
	}
	const float Life = FMath::Max(0.1f, Rules.trailSecondsMax);
	const FVector Origin = Line.Last().At;
	Entry.Trail->SetWorldLocation(Origin);
	TArray<FVector> Positions;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colours;
	Positions.Reserve(Line.Num() * 2);
	for (int32 Index = 0; Index < Line.Num(); ++Index)
	{
		const FTrailPoint& Point = Line[Index];
		const FVector Along = (Line[FMath::Min(Index + 1, Line.Num() - 1)].At - Line[FMath::Max(Index - 1, 0)].At).GetSafeNormal(UE_SMALL_NUMBER, Entry.Way);
		const FVector ToEye = (Eye - Point.At).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector Side = FVector::CrossProduct(Along, ToEye).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		const float AgeShare = FMath::Clamp(Point.Age / Life, 0.0f, 1.0f);
		const float Width = AcrossCm * (0.7f + 2.5f * AgeShare);
		const float Glow = Point.Glow * FMath::Pow(1.0f - AgeShare, 2.0f);
		const FLinearColor Colour = FMath::Lerp(SheathEdge, WakeTail, FMath::Min(1.0f, AgeShare * 1.5f));
		Positions.Add(Point.At - Origin - Side * (Width * 0.5f));
		Positions.Add(Point.At - Origin + Side * (Width * 0.5f));
		Normals.Add(ToEye);
		Normals.Add(ToEye);
		UVs.Add(FVector2D(AgeShare, 0.0));
		UVs.Add(FVector2D(AgeShare, 1.0));
		Colours.Add(FLinearColor(Colour.R, Colour.G, Colour.B, FMath::Clamp(Glow, 0.0f, 1.0f)));
		Colours.Add(FLinearColor(Colour.R, Colour.G, Colour.B, FMath::Clamp(Glow, 0.0f, 1.0f)));
		if (Index > 0)
		{
			const int32 A = (Index - 1) * 2;
			Triangles.Append({A, A + 1, A + 2, A + 1, A + 3, A + 2});
		}
	}
	Entry.Trail->CreateMeshSection_LinearColor(0, Positions, Triangles, Normals, UVs, Colours, TArray<FProcMeshTangent>(), false);
	if (Entry.TrailMid)
	{
		Entry.TrailMid->SetScalarParameterValue(TEXT("Bright"), TrailBright * FMath::Max(0.0f, GEntryBright.GetValueOnGameThread()));
		Entry.Trail->SetMaterial(0, Entry.TrailMid);
	}
}
