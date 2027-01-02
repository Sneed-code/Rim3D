#include "SmokingSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#include "BreathFxData.h"
#include "FaceHold.h"
#include "FrameCost.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "WindSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/HandHolds.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WorkMotions.h"

namespace
{
	TAutoConsoleVariable<int32> GSmokingEnable(TEXT("Smoking.Enable"), 1, TEXT("Draw the smoke people breathe out and the ember of what they smoke (docs/design/smoking.md)."));

	constexpr double SmokingSeenCm = 4500.0;   // a breath is a few pixels beyond that
	constexpr double SmokingWispCm = 1100.0;   // the thread off the ember only near by
	constexpr double SmokingFeetCm = 400.0;    // a puff is over the floor of whoever smokes this near

	colony::exhale::V SmokingM(const FVector& P)
	{
		return colony::exhale::V{static_cast<float>(P.X * 0.01), static_cast<float>(P.Y * 0.01), static_cast<float>(P.Z * 0.01)};
	}

	colony::exhale::V SmokingWay(const FVector& P)
	{
		return colony::exhale::V{static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z)};
	}

	FVector SmokingCm(const colony::exhale::V& P)
	{
		return FVector(P.x, P.y, P.z) * 100.0;
	}

	FVector SmokingCamera(const UWorld& World)
	{
		const APlayerController* Viewer = World.GetFirstPlayerController();
		return Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	}

	UInstancedStaticMeshComponent* SmokingInstances(AActor& Owner, UStaticMesh* Quad, UMaterialInterface* Look, int32 Floats)
	{
		UInstancedStaticMeshComponent* Out = NewObject<UInstancedStaticMeshComponent>(&Owner);
		Out->SetStaticMesh(Quad);
		if (Look)
		{
			Out->SetMaterial(0, Look);
		}
		Out->SetMobility(EComponentMobility::Movable);
		Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Out->SetGenerateOverlapEvents(false);
		Out->SetCanEverAffectNavigation(false);
		Out->SetCastShadow(false);
		Out->bReceivesDecals = false;
		Out->bVisibleInRayTracing = false;
		Out->bAffectDistanceFieldLighting = false;
		Out->SetNumCustomDataFloats(Floats);
		Out->SetupAttachment(Owner.GetRootComponent());
		Out->RegisterComponent();
		return Out;
	}

	void SmokingPush(UInstancedStaticMeshComponent& To, const TArray<FTransform>& Places, const TArray<float>& Data, int32 Floats)
	{
		if (Places.IsEmpty() && To.GetInstanceCount() == 0)
		{
			return;
		}
		if (To.GetInstanceCount() != Places.Num())
		{
			To.ClearInstances();
			if (!Places.IsEmpty())
			{
				To.AddInstances(Places, false, true);
			}
		}
		else
		{
			To.BatchUpdateInstancesTransforms(0, Places, true, false, true);
		}
		for (int32 I = 0; I < Places.Num(); ++I)
		{
			To.SetCustomData(I, TArrayView<const float>(Data.GetData() + I * Floats, Floats), false);
		}
		To.MarkRenderStateDirty();
	}
}

bool USmokingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USmokingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USmokingSubsystem, STATGROUP_Tickables);
}

void USmokingSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Smoke = nullptr;
	Embers = nullptr;
	Hoses = nullptr;
	Smokers.Reset();
	Super::Deinitialize();
}

float USmokingSubsystem::GetBreathing(colony::Entity Who) const
{
	const FSmokerDrawn* Found = Smokers.Find(static_cast<uint32>(entt::to_integral(Who)));
	return Found ? Found->Rule.lips() : 0.0f;
}

bool USmokingSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (bNoArt)
	{
		return false;
	}
	UStaticMesh* Quad = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* SmokeLook = LoadObject<UMaterialInterface>(nullptr, BreathFxData::SmokeMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* EmberLook = LoadObject<UMaterialInterface>(nullptr, BreathFxData::EmberMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Quad || !SmokeLook || !EmberLook)
	{
		UE_LOG(LogTemp, Warning, TEXT("No %s (art step breath-art): nobody's smoke is drawn"), BreathFxData::SmokeMaterial);
		bNoArt = true;
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SmokingRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Smoke = SmokingInstances(*Holder, Quad, SmokeLook, BreathFxData::DataCount);
	Embers = SmokingInstances(*Holder, Quad, EmberLook, BreathFxData::EmberCount);
	return true;
}

void USmokingSubsystem::ReadPeople(const USimSubsystem& Source, float DeltaTime, const FVector& Camera)
{
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::DefDatabase* Defs = Source.GetDefs().get();
	const colony::Snapshot& Current = Source.GetCurrentSnapshot();
	if (!Pawns || !Defs || Current.motions.empty())
	{
		return;
	}
	const colony::MotionBook& Book = Pawns->GetMotionBook();
	for (const colony::ThingView& View : Current.things)
	{
		if (View.motion < 0 || static_cast<size_t>(View.motion) >= Current.motions.size())
		{
			continue;
		}
		const colony::WorkMotion* Motion = Book.find(Current.motions[static_cast<size_t>(View.motion)].def);
		if (!Motion || Motion->smokes.empty())
		{
			continue;
		}
		const ASimPawnActor* Actor = Pawns->FindPawn(View.id);
		const double Away = Actor ? FVector::Dist(Actor->GetActorLocation(), Camera) : UE_BIG_NUMBER;
		FVector Mouth;
		FVector Ahead;
		if (Away > SmokingSeenCm || Actor->IsRagdoll() || !Actor->GetLips(Mouth, Ahead))
		{
			continue;
		}
		const uint32 Who = static_cast<uint32>(entt::to_integral(View.id));
		FSmokerDrawn& One = Smokers.FindOrAdd(Who);
		if (!One.Rule.begun())
		{
			One.Rule.begin(static_cast<uint64>(Who) * 7919u + 17u);
		}
		One.Seen = GFrameCounter;
		One.Mouth = Mouth;
		One.Ahead = Ahead;
		One.FeetZ = static_cast<float>(Actor->GetActorLocation().Z);
		One.bEmber = false;
		One.Burns = 0.0f;
		colony::exhale::Person Person;
		Person.size = Actor->GetBodyScale();
		Person.mouth = SmokingM(Mouth);
		Person.ahead = SmokingWay(Ahead);
		// The rule's axes are right-handed and Unreal's are not: its "right" has to be our left for its "up" to be up.
		Person.right = SmokingWay(FVector::CrossProduct(Ahead, FVector::UpVector).GetSafeNormal());
		Person.close = Away < SmokingWispCm;
		const colony::MotionTrack& Track = Actor->GetMotionTrack();
		const colony::MotionTrack::Frame& Frame = Track.now();
		if (Track.playing() == Motion->def && Frame.take >= 0 && static_cast<size_t>(Frame.take) < Book.takes.size())
		{
			const colony::MotionTake& Take = Book.takes[static_cast<size_t>(Frame.take)];
			Person.kind = colony::exhale::kindFrom(Motion->smokes);
			Person.draws = &Take.draws;
			Person.breaths = &Take.breaths;
			Person.time = Frame.time;
			Person.length = Take.seconds;
			Person.loop = Take.loop;
			FaceHold::FThing Thing;
			FaceHold::FPlaced Placed;
			const std::string Row = FaceHold::RowFor(Defs, FaceHold::ToolOf(*Motion, Take), Who);
			if (View.motionTool && Take.inHand(Track.atMain(), Frame.time) && FaceHold::Of(Defs, Row, Thing) && (Thing.bLit || Thing.bHose || Thing.bFlame) &&
				FaceHold::Place(*Actor, Thing, FaceHold::NearOf(Take, Frame.time), Placed))
			{
				if (Thing.bHose)
				{
					ReadHose(Source, Motion->tool, Placed.Thing.TransformPosition(Thing.Tail), Placed.Thing.GetUnitAxis(EAxis::X), One.FeetZ);
				}
			}
			if (const float Lights = Thing.bFlame && !Placed.Meets.IsZero() ? Take.lightsNear(Frame.time) : 0.0f; Lights > 0.0f)
			{
				One.Flame = Placed.Meets;
				One.Burns = FMath::Min(1.0f, 2.0f * Lights);
			}
			FaceHold::FOther Lighter;
			if (!Placed.Meets.IsZero() && FaceHold::PlaceOther(*Actor, Defs, Take, Frame.time, Who, Thing, Placed, Lighter) && Lighter.Thing.bFlame && Lighter.Near > 0.0f)
			{
				One.Flame = Lighter.Placed.Meets;
				One.Burns = FMath::Min(1.0f, 2.0f * Lighter.Near);
			}
			if (Thing.bLit && !Placed.Meets.IsZero() && Frame.time >= Take.litFrom)
			{
				One.Ember = Placed.Thing.TransformPosition(Thing.Lit);
				One.bEmber = true;
				Person.lit = true;
				Person.tip = SmokingM(One.Ember);
				Person.tipWay = SmokingWay(Placed.Thing.GetUnitAxis(EAxis::X));
			}
		}
		// Nobody but the free one breathes while time stands still.
		const float Seconds = Rim3DSlowTime::BodySeconds(GetWorld(), View.id, DeltaTime);
		One.Rule.step(Rules, Person, Seconds, Cloud.puffs());
		const bool bBreathes = One.Rule.breathingOut();
		Stats.Breaths += bBreathes && !One.bBreathed ? 1 : 0;
		One.bBreathed = bBreathes;
		++Stats.Smokers;
	}
}

void USmokingSubsystem::ReadHose(const USimSubsystem& Source, const std::string& Tool, const FVector& Tail, const FVector& Into, float FloorZ)
{
	const colony::DefDatabase& Defs = *Source.GetDefs();
	const colony::Def* Tools = Defs.find("Rules", "WorkTools");
	const std::string At = "motionTools." + Tool;
	if (!Tools || bNoHose || !Holder)
	{
		return;
	}
	// The pipe it stands at: the nearest one within reach of the hose.
	const double Length = Tools->number((At + ".lengthM").c_str(), 1.5) * 100.0;
	const colony::DefId Pipe = Defs.idOf("Things", Tools->text((At + ".from.thing").c_str()).c_str());
	FVector Foot = FVector::ZeroVector;
	double Nearest = Length;
	for (const colony::ThingView& View : Source.GetCurrentSnapshot().things)
	{
		FVector Here;
		if (View.def == Pipe && Source.GetBlendedLocation(View.id, Here))
		{
			if (const double Away = FVector::Dist2D(Here, Tail); Away < Nearest && FMath::Abs(Here.Z - FloorZ) < 120.0)
			{
				Nearest = Away;
				Foot = Here;
			}
		}
	}
	if (Nearest >= Length)
	{
		return;
	}
	if (!Hoses)
	{
		UStaticMesh* Link = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Tools->text((At + ".link.mesh").c_str()).c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Link)
		{
			bNoHose = true;
			return;
		}
		Hoses = SmokingInstances(*Holder, Link, nullptr, 0);
		Hoses->SetCastShadow(true);
	}
	const FVector Out = (Tail - Foot).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector From = FVector(Foot.X, Foot.Y, FloorZ) + Out * Tools->number((At + ".from.out").c_str(), 0.25) * 100.0 + FVector(0.0, 0.0, Tools->number((At + ".from.up").c_str(), 0.5) * 100.0);
	const double Piece = FMath::Max(1.0, Tools->number((At + ".linkM").c_str(), 0.04) * 100.0);
	const int32 Links = FMath::Clamp(FMath::CeilToInt32(Length / Piece) + 1, 8, 90);
	const auto V = [](const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; };
	const std::vector<colony::arm::V3> Line = colony::holds::hose(V(From), V(Out), V(Tail), V(Into), Length, FloorZ + 1.2, Links);
	for (size_t I = 0; I + 1 < Line.size(); ++I)
	{
		const FVector A(Line[I].x, Line[I].y, Line[I].z);
		const FVector B(Line[I + 1].x, Line[I + 1].y, Line[I + 1].z);
		// A little over each other where it is pulled out long.
		HoseLinks.Emplace(FRotationMatrix::MakeFromX(B - A).ToQuat(), 0.5 * (A + B), FVector(FMath::Max(0.3, FVector::Dist(A, B) / Piece), 1.0, 1.0));
	}
}

void USmokingSubsystem::Draw(const FVector& Camera)
{
	if (Hoses)
	{
		if (Hoses->GetInstanceCount() != HoseLinks.Num())
		{
			Hoses->ClearInstances();
			Hoses->AddInstances(HoseLinks, false, true);
		}
		else if (!HoseLinks.IsEmpty())
		{
			Hoses->BatchUpdateInstancesTransforms(0, HoseLinks, true, true, true);
		}
	}
	// Far ones first, as what is see-through has to be drawn.
	const std::vector<colony::exhale::Puff>& Puffs = Cloud.puffs();
	TArray<TPair<double, int32>> Order;
	Order.Reserve(static_cast<int32>(Puffs.size()));
	for (size_t I = 0; I < Puffs.size(); ++I)
	{
		Order.Emplace(FVector::DistSquared(SmokingCm(Puffs[I].at), Camera), static_cast<int32>(I));
	}
	Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
	TArray<FTransform> Places;
	TArray<float> Data;
	Places.Reserve(Order.Num());
	Data.Reserve(Order.Num() * BreathFxData::DataCount);
	for (const TPair<double, int32>& Next : Order)
	{
		const colony::exhale::Puff& Puff = Puffs[static_cast<size_t>(Next.Value)];
		const FVector At = SmokingCm(Puff.at);
		const FVector Facing = (Camera - At).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FQuat Turn = FRotationMatrix::MakeFromZ(Facing).ToQuat() * FQuat(FVector::UpVector, Puff.turn);
		const double Radius = Puff.radius * 100.0;
		Places.Emplace(Turn, At, FVector(Radius / 50.0));  // the engine's plane is 100 cm wide
		const float Row[BreathFxData::DataCount] = {static_cast<float>(Puff.look % 16u), Puff.thickness(), Puff.warmth == 1 ? 1.0f : 0.0f, static_cast<float>(FMath::Clamp(Radius * 0.6, 0.6, 40.0))};
		Data.Append(Row, BreathFxData::DataCount);
	}
	SmokingPush(*Smoke, Places, Data, BreathFxData::DataCount);
	Places.Reset();
	Data.Reset();
	int32 Flames = 0;
	for (const TPair<uint32, FSmokerDrawn>& Pair : Smokers)
	{
		const FSmokerDrawn& One = Pair.Value;
		if (One.Burns > 0.0f)
		{
			// A lighter's flame: a few glows one over the other, smaller and restless toward its tip.
			const FVector To = (Camera - One.Flame).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			const double When = GetWorld()->GetTimeSeconds() * 11.0 + Pair.Key;
			for (int32 Step = 0; Step < 4; ++Step)
			{
				const double High = Step / 3.0;
				const FVector Sway(FMath::Sin(When + Step) * 0.12 * High, FMath::Cos(When * 1.3 + Step) * 0.12 * High, 0.4 + (1.5 + 0.25 * FMath::Sin(When * 0.7)) * High);
				Places.Emplace(FRotationMatrix::MakeFromZ(To).ToQuat(), One.Flame + Sway * One.Burns + To * 0.3, FVector((0.017 - 0.010 * High) * One.Burns));
				const float Lights[BreathFxData::EmberCount] = {2.2f, 1.0f};
				Data.Append(Lights, BreathFxData::EmberCount);
			}
			++Flames;
		}
		if (!One.bEmber)
		{
			continue;
		}
		const float Glow = One.Rule.ember();
		const FVector Facing = (Camera - One.Ember).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		Places.Emplace(FRotationMatrix::MakeFromZ(Facing).ToQuat(), One.Ember + Facing * 0.7, FVector(0.017 * (1.0 + 0.5 * Glow)));
		const float Row[BreathFxData::EmberCount] = {0.35f + 2.4f * Glow, Glow};
		Data.Append(Row, BreathFxData::EmberCount);
	}
	Stats.Embers = Places.Num() - 4 * Flames;
	Stats.Flames = FMath::Max(Stats.Flames, Flames);
	SmokingPush(*Embers, Places, Data, BreathFxData::EmberCount);
}

void USmokingSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	RIM_FRAME_PART("smoking");
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	Stats.Smokers = 0;
	if (!Source || !Source->GetSim() || GSmokingEnable.GetValueOnGameThread() == 0 || Source->GetSimGeneration() != BuiltGeneration)
	{
		Smokers.Reset();
		Cloud.puffs().clear();
		BuiltGeneration = Source ? Source->GetSimGeneration() : -1;
		if (Holder)
		{
			Draw(FVector::ZeroVector);
		}
		return;
	}
	const FVector Camera = SmokingCamera(*GetWorld());
	const float Delta = FMath::Min(DeltaTime, 0.1f) * static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 3));
	HoseLinks.Reset();
	ReadPeople(*Source, Delta, Camera);
	if (Smokers.IsEmpty() && Cloud.puffs().empty())
	{
		if (Holder && (Smoke->GetInstanceCount() > 0 || Embers->GetInstanceCount() > 0 || (Hoses && Hoses->GetInstanceCount() > 0)))
		{
			Draw(Camera);
		}
		Stats.Puffs = Stats.Embers = 0;
		return;
	}
	const bool bStopped = Rim3DSlowTime::IsStopped(GetWorld());
	for (auto It = Smokers.CreateIterator(); It; ++It)
	{
		FSmokerDrawn& One = It.Value();
		if (One.Seen == GFrameCounter)
		{
			continue;
		}
		// Done smoking: what it still holds goes out where it stood.
		One.bEmber = false;
		One.Burns = 0.0f;
		One.Rule.stop();
		colony::exhale::Person Person;
		Person.mouth = SmokingM(One.Mouth);
		Person.ahead = SmokingWay(One.Ahead);
		Person.right = SmokingWay(FVector::CrossProduct(One.Ahead, FVector::UpVector).GetSafeNormal());
		One.Rule.step(Rules, Person, bStopped ? 0.0f : Delta, Cloud.puffs());
		if (One.Rule.done())
		{
			It.RemoveCurrent();
		}
	}
	// In stopped time it hangs where it is.
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	Cloud.step(Rules, bStopped ? 0.0f : Delta,
		[Wind](const colony::exhale::V& At) { return Wind ? SmokingM(Wind->GetVelocityAt(SmokingCm(At))) : colony::exhale::V(); },
		[this](const colony::exhale::V& At)
		{
			float Floor = -1.0e6f;
			double Nearest = FMath::Square(SmokingFeetCm);
			for (const TPair<uint32, FSmokerDrawn>& Pair : Smokers)
			{
				const double Away = FVector::DistSquared2D(Pair.Value.Mouth, SmokingCm(At));
				if (Away < Nearest)
				{
					Nearest = Away;
					Floor = Pair.Value.FeetZ * 0.01f;
				}
			}
			return Floor;
		});
	Stats.Puffs = static_cast<int32>(Cloud.puffs().size());
	Stats.Oldest = 0.0f;
	for (const colony::exhale::Puff& Puff : Cloud.puffs())
	{
		Stats.Oldest = FMath::Max(Stats.Oldest, Puff.warmth == 0 ? Puff.age : 0.0f);
	}
	if (EnsureScene())
	{
		Draw(Camera);
	}
}
