#include "SurgeSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "LiveGasFire.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>

namespace
{
	TAutoConsoleVariable<float> GSurgeSteps(
		TEXT("Surge.Steps"), 60.0f, TEXT("Steps the eye takes through a shockwave's front (24 rough, 60 as made, 120 at most)."), ECVF_Default);

	constexpr double SurgeFar = 20000.0;      // cm: past it a shockwave bends nothing that anybody could see
	constexpr float SurgeGust = 4.5f;         // metres from one push of the wind to the next
	constexpr float SurgeSettles = 1.8f;      // seconds its dust hangs there once it is spent
	constexpr float SurgeThins = 0.88f;       // of its reach: from there its front fades to nothing
	constexpr double SurgeBeforeLipsCm = 8.0;  // a fire that is breathed out starts this far in front of the lips
	constexpr uint64 SurgeLoop = 0x53520000ull;

	uint32 SurgeId(colony::Entity Thing) { return static_cast<uint32>(entt::to_integral(Thing)); }

	/** What a wave tears up from the ground there, as colour. */
	/** The air a landing drives out (Martial.h) goes all round; a cast shockwave is a cone. */
	bool SurgeAllRound(const colony::SurgeView& View)
	{
		return View.kind == colony::SurgeKind::Shock && View.shape.half >= 179.0f;
	}

	FLinearColor SurgeDirt(EImpactDust Dust)
	{
		switch (Dust)
		{
		case EImpactDust::Sand: return FLinearColor(0.50f, 0.40f, 0.27f);
		case EImpactDust::Mud: return FLinearColor(0.17f, 0.125f, 0.085f);
		case EImpactDust::Stone:
		case EImpactDust::Metal: return FLinearColor(0.34f, 0.32f, 0.29f);
		case EImpactDust::Wood: return FLinearColor(0.33f, 0.27f, 0.20f);
		case EImpactDust::Water: return FLinearColor(0.52f, 0.56f, 0.58f);
		case EImpactDust::Snow: return FLinearColor(0.78f, 0.81f, 0.85f);
		default: return FLinearColor(0.30f, 0.235f, 0.165f);
		}
	}
}

bool USurgeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USurgeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USurgeSubsystem, STATGROUP_Tickables);
}

void USurgeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void USurgeSubsystem::Deinitialize()
{
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Super::Deinitialize();
}

void USurgeSubsystem::Drop(FLook& Look)
{
	if (UStaticMeshComponent* Mesh = Look.Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
}

void USurgeSubsystem::Forget()
{
	for (TPair<uint32, FLook>& Pair : Looks)
	{
		Drop(Pair.Value);
	}
	Looks.Reset();
}

bool USurgeSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		ShockMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::SurgeMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!ShockMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step surge-art): a shockwave throws people but only its dust can be seen"), SpellFxData::SurgeMaterial);
		}
	}
	return Cube && ShockMaterial;
}

bool USurgeSubsystem::EnsureScene()
{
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SurgeRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

void USurgeSubsystem::Shake(const FVector& At, float Hard, float Seconds, float Pace, float FarM) const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	UShooterFeelSubsystem* Feel = PC && PC->PlayerCameraManager ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr;
	const float Near = Feel ? FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At)) * 0.01f / FarM, 0.0f, 1.0f) : 0.0f;
	if (Near > 0.0f)
	{
		Feel->AddShake(Hard * Near, Seconds, Pace);
	}
}

FVector USurgeSubsystem::MouthOf(const FLook& Look, const FVector& Origin) const
{
	const FVector Way = FVector(Look.View.dx, Look.View.dy, Look.View.dz).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Look.View.caster) : nullptr;
	const USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
	if (Mesh && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		// The lips are 13 cm before the head's joint and 3 under it (measured on the bodies, 11 to 13 cm), a muzzle's length further on
		// the kin. The fire starts a little before them, never in the head.
		const double Size = Mesh->GetComponentScale().GetAbsMax();
		const FVector Up = (FVector::UpVector - Way * Way.Z).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		return Mesh->GetSocketLocation(TEXT("head")) + Way * (13.0 * Size + Actor->GetMuzzleReach() + SurgeBeforeLipsCm) - Up * (3.0 * Size);
	}
	return Origin + FVector(Look.View.x, Look.View.y, Look.View.z) * 100.0;
}

void USurgeSubsystem::Gather(colony::Entity Caster, colony::AbilityKind Kind, const FVector& Palm, float Grown, float Delta)
{
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const USimSubsystem* Source = Bridge.Get();
	const colony::ThingView* View = Source ? Source->GetCurrentSnapshot().find(Caster) : nullptr;
	if (!Blast || !View || Delta <= 0.0f)
	{
		return;
	}
	const FVector Feet = Source->GetWorldOrigin() + FVector(View->x, View->y, View->z) * 100.0;
	if (Kind == colony::AbilityKind::Shockwave)
	{
		// The ground knows before the foot comes down.
		float Debt = Random.FRand();
		Blast->AddLiftDust(Feet, 90.0f, 0.25f + 0.55f * Grown, Delta, Debt);
	}
	else if (Kind == colony::AbilityKind::BlastWave)
	{
		// Sparks and heat are drawn in to them from all round.
		if (Random.FRand() < Delta * (14.0f + 50.0f * Grown))
		{
			const float Turn = Random.FRandRange(0.0f, UE_TWO_PI);
			const FVector Out(FMath::Cos(Turn), FMath::Sin(Turn), 0.0);
			Blast->AddTrail(Feet + Out * Random.FRandRange(60.0f, 150.0f) + FVector(0.0, 0.0, Random.FRandRange(20.0f, 150.0f)), Out * -1.0, TEXT("flame"), 0.04f);
		}
		if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
		{
			Sounds->HoldLoop(TEXT("Spell_FireHold"), SurgeLoop | SurgeId(Caster), Palm, 0.2f + 0.8f * Grown);
		}
	}
}

void USurgeSubsystem::Start(FLook& Look, const USimSubsystem& Source)
{
	const colony::SurgeView& View = Look.View;
	const FVector Origin = Source.GetWorldOrigin();
	const FVector At = Origin + FVector(View.x, View.y, View.z) * 100.0;
	const float Ground = Source.GetSim()->map().heightAt(View.x, View.y, View.level);
	const FVector Floor(At.X, At.Y, Origin.Z + 100.0 * static_cast<double>(Ground));
	const FVector Way = FVector(View.dx, View.dy, View.dz).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const EImpactDust Dust = UBlastFxSubsystem::DustOf(Source, View.x, View.y, View.level);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>();
	UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	const TCHAR* Cue = TEXT("Spell_ShockBlast");
	if (View.kind == colony::SurgeKind::Shock)
	{
		if (Blast)
		{
			if (SurgeAllRound(View))
			{
				// Somebody has landed: the air goes out all round them. Their blow brings its own dust, sound and shake (MartialSubsystem).
				Blast->AddHazeRing(Floor + FVector(0.0, 0.0, 45.0), 60.0f, 105.0f * View.shape.reach, 0.45f, 0.9f);
			}
			else
			{
				Blast->AddSlamImpact(Floor, FVector::DownVector, 1.5f, Dust);
			}
		}
		++Stats.Shocks;
		if (SurgeAllRound(View))
		{
			return;
		}
		Shake(At, 1.35f, 0.75f, 13.0f, 60.0f);
	}
	else
	{
		FLiveGasFlame Flame;
		Flame.bRing = View.kind == colony::SurgeKind::Ring;
		Flame.Way = FVector3f(Way);
		Flame.HalfWide = View.mouth;
		Flame.WideAtEnd = View.wide;
		Flame.Speed = View.shape.speed;
		Flame.Seconds = View.seconds;
		Flame.Slows = View.shape.slows;
		const FVector From = Flame.bRing ? Floor + FVector(0.0, 0.0, 5.0) : MouthOf(Look, Origin);
		Look.Gas = Gas ? Gas->Flame(Floor, From, Flame, View.shape.reach, View.level) : 0;
		Stats.LiveFires += Look.Gas != 0 ? 1 : 0;
		if (Flame.bRing)
		{
			Cue = TEXT("Spell_RingBurst");
			if (Blast)
			{
				Blast->AddSlamImpact(Floor, FVector::DownVector, 1.0f, Dust);
				Blast->AddSlamScorch(Floor, FVector::UpVector, 0.75f * View.shape.reach, 0.8f);
				Blast->AddHazeRing(Floor + FVector(0.0, 0.0, 90.0), 40.0f, 130.0f * View.shape.reach, 0.34f, 0.8f);
			}
			if (Wind)
			{
				Wind->Blow(Floor + FVector(0.0, 0.0, 80.0), 3.2f, true);
			}
			Shake(At, 1.1f, 0.6f, 15.0f, 40.0f);
			++Stats.Rings;
		}
		else
		{
			Cue = TEXT("Spell_BreathFire");
			if (Wind)
			{
				Wind->Blow(From + Way * 120.0, 1.6f, true);
				Wind->Blow(From + Way * (55.0 * static_cast<double>(View.shape.reach)), 2.2f, true);
			}
			++Stats.Breaths;
		}
	}
	if (Sounds)
	{
		Sounds->PlayCue(Cue, View.kind == colony::SurgeKind::Breath ? At + Way * 100.0 : At + FVector(0.0, 0.0, 60.0));
	}
}

void USurgeSubsystem::DrawShock(FLook& Look, const USimSubsystem& Source)
{
	const colony::SurgeView& View = Look.View;
	const FVector Origin = Source.GetWorldOrigin();
	const FVector At = Origin + FVector(View.x, View.y, View.z) * 100.0;
	const FVector2D Aim = FVector2D(View.dx, View.dy).GetSafeNormal(UE_SMALL_NUMBER);
	const float Front = colony::surge::frontAt(View.shape, Look.Age);
	Stats.MostFront = FMath::Max(Stats.MostFront, Front);
	// The wind that goes with it, for leaves, hair, cloth and smoke: a row of gusts across the cone each few metres.
	UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const float Half = FMath::DegreesToRadians(View.shape.half);
	const float Gust = SurgeAllRound(View) ? SurgeGust / 3.0f : SurgeGust;
	while (Look.Blown + Gust <= Front)
	{
		Look.Blown += Gust;
		const float Force = colony::surge::forceAt(View.shape, Look.Blown);
		const bool bRound = SurgeAllRound(View);
		const int32 Across = bRound ? 10 : FMath::Clamp(FMath::CeilToInt32(1.6f * Half * Look.Blown / 6.0f), 1, 5);
		for (int32 I = 0; I < Across; ++I)
		{
			const float Off = bRound ? UE_TWO_PI * (static_cast<float>(I) + 0.5f * static_cast<float>(FMath::FloorToInt32(Look.Blown) % 2)) / static_cast<float>(Across) : Across == 1 ? 0.0f : 0.75f * Half * (2.0f * static_cast<float>(I) / static_cast<float>(Across - 1) - 1.0f);
			const FVector2D Way = Aim.GetRotated(static_cast<double>(FMath::RadiansToDegrees(Off)));
			const float X = View.x + static_cast<float>(Way.X) * Look.Blown;
			const float Y = View.y + static_cast<float>(Way.Y) * Look.Blown;
			if (!Source.GetSim()->map().inBounds(colony::CellPos{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0}))
			{
				continue;
			}
			const FVector Spot = Origin + FVector(X, Y, Source.GetSim()->map().heightAt(X, Y, View.level)) * 100.0;
			if (Wind)
			{
				Wind->Blow(Spot + FVector(0.0, 0.0, 60.0), 1.2f + 2.0f * Force, false);
			}
			if (Blast)
			{
				// Grit off the ground that goes on rolling after the front has passed.
				const FLinearColor Tint = SurgeDirt(UBlastFxSubsystem::DustOf(Source, X, Y, View.level));
				Blast->AddEntrySmoke(Spot + FVector(0.0, 0.0, 25.0), FVector(Way.X, Way.Y, 0.10) * (350.0 + 900.0 * static_cast<double>(Force)), 40.0f, 230.0f, 1.8f, 0.10f + 0.16f * Force, Tint, 0.0f);
			}
		}
	}
	const float Outer = Front * 1.06f + 0.6f;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const float Force = colony::surge::forceAt(View.shape, Front) * (1.0f - FMath::SmoothStep(SurgeThins, 1.0f, Front / View.shape.reach));
	const float Spent = Look.Age - colony::surge::timeAt(View.shape, View.shape.reach);
	const float Settle = 1.0f - FMath::SmoothStep(0.0f, SurgeSettles, Spent);
	const bool bShows = Force + Settle > 0.003f && Front > 0.05f && FVector::Dist(Eye, At) < SurgeFar;
	UStaticMeshComponent* Mesh = Look.Mesh.Get();
	if (!Mesh)
	{
		if (!bShows || !IsReady() || !EnsureScene())
		{
			return;
		}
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
		Mesh->TranslucencySortPriority = 1;
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(ShockMaterial, Mesh);
		Mesh->SetMaterial(0, Own);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		Look.Mesh = Mesh;
		Look.Material = Own;
	}
	Mesh->SetVisibility(bShows);
	UMaterialInstanceDynamic* Material = Look.Material.Get();
	if (!bShows || !Material)
	{
		return;
	}
	const double Side = 2.0 * static_cast<double>(Outer);
	Mesh->SetWorldTransform(FTransform(FQuat::Identity, At, FVector(Side)));
	if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Gas->SetDaylight(*Material, FQuat::Identity);
	}
	Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Side), static_cast<float>(Side), static_cast<float>(Side)));
	Material->SetVectorParameterValue(TEXT("Aim"), FLinearColor(static_cast<float>(Aim.X), static_cast<float>(Aim.Y), 0.0f));
	Material->SetVectorParameterValue(TEXT("Dirt"), SurgeDirt(UBlastFxSubsystem::DustOf(Source, View.x, View.y, View.level)));
	Material->SetScalarParameterValue(TEXT("Half"), SurgeAllRound(View) ? 2.0f * UE_TWO_PI : Half);  // past the whole circle: it has no edge to fade at
	Material->SetScalarParameterValue(TEXT("Front"), Front);
	Material->SetScalarParameterValue(TEXT("Force"), Force);
	Material->SetScalarParameterValue(TEXT("Rush"), FMath::Max(0.0f, Front - 1.5f) + 2.5f * FMath::Max(0.0f, Spent));
	Material->SetScalarParameterValue(TEXT("Settle"), Settle);
	Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(View.seed % 997u) / 97.0f);
	Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSurgeSteps.GetValueOnGameThread(), 24.0f, 120.0f));
	++Stats.ShockFrames;
}

void USurgeSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("surge");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		Forget();
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();  // another game, or a load
	}
	const std::vector<colony::SurgeView>& Now = Source->GetCurrentSnapshot().surges;
	if (Now.empty() && Looks.IsEmpty())
	{
		return;
	}
	const float Delta = FMath::Min(DeltaTime, 0.25f) * static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const FVector Origin = Source->GetWorldOrigin();
	for (TPair<uint32, FLook>& Pair : Looks)
	{
		Pair.Value.bSeen = false;
		Pair.Value.Age += Rim3DSlowTime::EffectSeconds(GetWorld(), Pair.Value.Age, Delta);
	}
	for (const colony::SurgeView& View : Now)
	{
		FLook* Look = Looks.Find(View.id);
		if (!Look)
		{
			Look = &Looks.Add(View.id);
			Look->View = View;
			Look->Age = View.age;
			Start(*Look, *Source);
		}
		Look->View = View;
		Look->bSeen = true;
		// It runs by itself between the sim's steps, and never far from them.
		Look->Age = FMath::Clamp(Look->Age, View.age - 0.04f, View.age + 0.04f);
	}
	for (auto It = Looks.CreateIterator(); It; ++It)
	{
		FLook& Look = It.Value();
		if (Look.View.kind == colony::SurgeKind::Shock)
		{
			DrawShock(Look, *Source);
		}
		else if (Look.View.kind == colony::SurgeKind::Breath && Look.Gas != 0)
		{
			if (USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
			{
				Gas->MoveBlow(Look.Gas, MouthOf(Look, Origin), Look.bSeen && Look.View.blowing);
			}
		}
		if (!Look.bSeen)
		{
			Drop(Look);
			It.RemoveCurrent();
		}
	}
}
