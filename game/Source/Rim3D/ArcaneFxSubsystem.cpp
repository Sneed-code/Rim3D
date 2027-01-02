#include "ArcaneFxSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "BlastFxSubsystem.h"
#include "FrostShard.h"
#include "LiveGasPlan.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SlowTime.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"

#include <string>

namespace
{
	const TCHAR* const ArcaneCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	constexpr int32 ArcaneMostStreaks = 40;
	constexpr float ArcaneKnell = 0.0f;   // SpellStreak.ush: Kind
	constexpr float ArcaneFrost = 1.0f;
	constexpr float ArcaneBlink = 2.0f;
	constexpr float ArcaneGather = 3.0f;
	constexpr float ArcaneBurst = 4.0f;
	constexpr float ArcaneScream = 5.0f;
	constexpr float ArcaneGloom = 6.0f;
	constexpr float ArcaneGloomHeld = 7.0f;
	constexpr float ArcaneGloomFlash = 8.0f;
	constexpr double ArcaneGloomTrail = 650.0;   // cm behind a shadowbolt that are drawn: over that far its way bends less than its smoke is wide
	constexpr float ArcaneGloomLasts = 1.1f;
	constexpr float ArcaneGloomRoom = 4.5f;      // how much wider than the bolt what flies about it reaches
	const FLinearColor ArcaneViolet(0.42f, 0.16f, 1.0f);
	constexpr float ArcaneScreamLasts = 0.95f;   // seconds what it leaves hangs in the air after its front is through
	const FLinearColor ArcaneDread(0.50f, 0.30f, 1.0f);
	const FLinearColor ArcaneSea(0.10f, 1.0f, 0.46f);  // a knell's light, as Baldur's Gate 3's eldritch blast (sneed 2026-12-26)
	constexpr float ArcaneBlinkPace = 90.0f;     // metres a second its light runs
	constexpr uint32 ArcaneFlying = 0x80000000u;  // a splinter in the air, not in a hand

	std::string ArcaneKindOf(const USimSubsystem& Source, colony::DefId Def)
	{
		return Def.valid() ? Source.GetSim()->defs().get(Def).text("kind", "") : std::string();
	}

	/** The way without the points that hardly bend it. */
	void ArcaneStraighten(const TArray<FVector>& Points, int32 From, int32 To, double Off, TArray<FVector>& Out)
	{
		int32 Worst = INDEX_NONE;
		double Most = Off;
		for (int32 I = From + 1; I < To; ++I)
		{
			const double Away = FMath::PointDistToSegment(Points[I], Points[From], Points[To]);
			if (Away > Most)
			{
				Most = Away;
				Worst = I;
			}
		}
		if (Worst == INDEX_NONE)
		{
			Out.Add(Points[To]);
			return;
		}
		ArcaneStraighten(Points, From, Worst, Off, Out);
		ArcaneStraighten(Points, Worst, To, Off, Out);
	}
}

bool UArcaneFxSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UArcaneFxSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UArcaneFxSubsystem, STATGROUP_Tickables);
}

void UArcaneFxSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UArcaneFxSubsystem::OnSimEvent);
	}
}

void UArcaneFxSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Streaks.Reset();
	Glints.Reset();
	Shards.Reset();
	Maws.Reset();
	BlinksSeen.Reset();
	ScreamsSeen.Reset();
	Loosed.Reset();
	Super::Deinitialize();
}

bool UArcaneFxSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, ArcaneCubePath);
		StreakMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::StreakMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		InkMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::InkMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		IceMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::IceMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!StreakMaterial || !InkMaterial || !IceMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): knell, frostbolt, blink and starless maw show only their haze"), SpellFxData::StreakMaterial);
		}
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("ArcaneRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

UStaticMeshComponent* UArcaneFxSubsystem::MakeCube(UMaterialInterface* Material, UMaterialInstanceDynamic*& OutOwn) const
{
	if (!Holder || !Cube || !Material)
	{
		return nullptr;
	}
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->TranslucencySortPriority = 2;
	OutOwn = UMaterialInstanceDynamic::Create(Material, Mesh);
	Mesh->SetMaterial(0, OutOwn);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetVisibility(false);  // until its first frame is set
	Mesh->RegisterComponent();
	return Mesh;
}

float UArcaneFxSubsystem::Daylight() const
{
	// By day the eye is set higher and the light still shows close by.
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	return FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
}

bool UArcaneFxSubsystem::IsOwn(const USimSubsystem& Source, colony::Entity Caster) const
{
	return Source.GetSim()->fighters().sideOf(Caster) == colony::kPlayerFaction;
}

UPointLightComponent* UArcaneFxSubsystem::MakeLight() const
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.0f);
	Light->SetSourceRadius(12.0f);
	Light->SetCastShadows(false);
	Light->SetupAttachment(Holder->GetRootComponent());
	Light->RegisterComponent();
	return Light;
}

UArcaneFxSubsystem::FGlint* UArcaneFxSubsystem::Glint(const FVector& At, const FLinearColor& Color, float Candela, float Seconds, float Reach, bool bShadows)
{
	if (!EnsureScene())
	{
		return nullptr;
	}
	FGlint* Free = Glints.FindByPredicate([](const FGlint& One) { return One.Left <= 0.0f && One.Light.IsValid(); });
	if (!Free)
	{
		if (Glints.Num() >= 14)
		{
			return nullptr;
		}
		Free = &Glints.AddDefaulted_GetRef();
		Free->Light = MakeLight();
	}
	Free->Round = colony::kNoEntity;
	Free->Light->SetAttenuationRadius(Reach);
	Free->Light->SetCastShadows(bShadows);
	Free->Left = Free->Lasts = Seconds;
	Free->Candela = Candela;
	Free->Light->SetWorldLocation(At);
	Free->Light->SetLightColor(Color);
	Free->Light->SetVisibility(true);
	return Free;
}

void UArcaneFxSubsystem::DropStreak(int32 Index)
{
	if (UStaticMeshComponent* Mesh = Streaks[Index].Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	if (UPointLightComponent* Light = Streaks[Index].Light.Get())
	{
		Light->DestroyComponent();
	}
	Streaks.RemoveAt(Index);
}

UArcaneFxSubsystem::FStreak* UArcaneFxSubsystem::AddStreak(const FVector& From, const FVector& To, float Pace, float Room, float Kind, float Lasts)
{
	if (!EnsureScene())
	{
		return nullptr;
	}
	if (Streaks.Num() >= ArcaneMostStreaks)
	{
		DropStreak(0);
	}
	UMaterialInstanceDynamic* Own = nullptr;
	FStreak& Streak = Streaks.AddDefaulted_GetRef();
	Streak.Mesh = MakeCube(StreakMaterial, Own);
	Streak.Material = Own;
	Streak.From = From;
	Streak.To = To;
	Streak.Pace = Pace;
	Streak.Room = Room;
	Streak.Kind = Kind;
	Streak.Lasts = Lasts;
	Streak.Seed = Random.FRandRange(1.0f, 40.0f);
	return &Streak;
}

void UArcaneFxSubsystem::DrawStreaks(float Delta)
{
	const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>();
	const USimSubsystem* Source = Bridge.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	// Where they are drawn, else where the sim has them.
	const auto FeetOf = [Pawns](const USimSubsystem& From, const colony::ThingView& View)
	{
		const AActor* Actor = Pawns ? Pawns->FindPawn(View.id) : nullptr;
		return Actor ? FVector(Actor->GetActorLocation().X, Actor->GetActorLocation().Y, From.GetWorldOrigin().Z + 100.0 * static_cast<double>(View.z)) : From.GetWorldOrigin() + FVector(View.x, View.y, View.z) * 100.0;
	};
	for (int32 I = Streaks.Num() - 1; I >= 0; --I)
	{
		FStreak& Streak = Streaks[I];
		if (const colony::ThingView* Round = Streak.Round != colony::kNoEntity && Source ? Source->GetCurrentSnapshot().find(Streak.Round) : nullptr)
		{
			const FVector High = Streak.To - Streak.From;
			Streak.From = FeetOf(*Source, *Round);
			Streak.To = Streak.From + High;
		}
		const FVector On = (Streak.To - Streak.From) * 0.01;
		const float Long = static_cast<float>(On.Size());
		if (Streak.Tail >= 0.0f)
		{
			Streak.Tail += Delta;
		}
		else if (Streak.Ball == 0)
		{
			Streak.Head += Streak.Pace * Delta;
			if (Streak.Head >= Long)
			{
				Streak.Tail = (Streak.Head - Long) / Streak.Pace;
			}
		}
		UStaticMeshComponent* Mesh = Streak.Mesh.Get();
		UMaterialInstanceDynamic* Own = Streak.Material.Get();
		const bool bLetGo = Streak.Held != 0 && Streak.Fed + 1 < GFrameCounter;  // (its hand is set by USpellSubsystem, before or after this)
		if (Streak.Tail > Streak.Lasts || bLetGo || !Mesh || !Own)
		{
			DropStreak(I);
			continue;
		}
		if (UPointLightComponent* Light = Streak.Light.Get())
		{
			// It flies with the head and goes out where that struck.
			const FVector Ahead = (Streak.To - Streak.From).GetSafeNormal();
			Light->SetWorldLocation(Streak.To - Ahead * 45.0);
			Light->SetIntensity((Streak.Kind == ArcaneGloom ? 7.0f : 34.0f) * Daylight() * FMath::Exp(-16.0f * FMath::Max(Streak.Tail, 0.0f)));
		}
		if (Streak.Head <= 0.0f || Long < 0.05f)
		{
			Mesh->SetVisibility(false);
			continue;
		}
		const FVector Way = On / static_cast<double>(Long);
		const FVector Size = On.GetAbs() + FVector(3.0 * static_cast<double>(Streak.Room) + 0.9);
		Mesh->SetWorldTransform(FTransform(FQuat::Identity, (Streak.From + Streak.To) * 0.5, Size));
		Own->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(0.5f * static_cast<float>(On.X), 0.5f * static_cast<float>(On.Y), 0.5f * static_cast<float>(On.Z)));
		Own->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Size.X), static_cast<float>(Size.Y), static_cast<float>(Size.Z)));
		Own->SetVectorParameterValue(TEXT("Along"), FLinearColor(static_cast<float>(Way.X), static_cast<float>(Way.Y), static_cast<float>(Way.Z)));
		Own->SetScalarParameterValue(TEXT("Long"), Long);
		Own->SetScalarParameterValue(TEXT("Head"), Streak.Kind == ArcaneGloom ? Streak.Flown : FMath::Min(Streak.Head, Long));
		Own->SetScalarParameterValue(TEXT("Tail"), FMath::Max(Streak.Tail, 0.0f));
		Own->SetScalarParameterValue(TEXT("Pace"), Streak.Pace);
		Own->SetScalarParameterValue(TEXT("Room"), Streak.Room);
		Own->SetScalarParameterValue(TEXT("Kind"), Streak.Kind);
		Own->SetScalarParameterValue(TEXT("Seed"), Streak.Seed);
		Own->SetScalarParameterValue(TEXT("Strong"), 1.0f - FMath::SmoothStep(0.6f * Streak.Lasts, Streak.Lasts, Streak.Tail));
		if (Gas)
		{
			Gas->SetDaylight(*Own, FQuat::Identity);
		}
		Mesh->SetVisibility(true);
		++Stats.StreakFrames;
	}
}

void UArcaneFxSubsystem::DrawShard(uint32 Key, const FVector& At, const FVector& Way, float HalfCm, float DeltaTime)
{
	if (!EnsureScene())
	{
		return;
	}
	FShardLook& Look = Shards.FindOrAdd(Key);
	Look.Seen = GFrameCounter;
	UProceduralMeshComponent* Mesh = Look.Mesh.Get();
	if (!Mesh && IceMaterial)
	{
		const frostshard::FShard Shape = frostshard::Make(Key % 9973u + 1u);
		TArray<FVector> Places, Normals;
		TArray<FVector2D> Shares, None;
		TArray<int32> Triangles;
		const int32 Count = static_cast<int32>(Shape.Places.size());
		for (int32 I = 0; I < Count; ++I)
		{
			const size_t From = static_cast<size_t>(I);
			Places.Add(FVector(Shape.Places[From].X, Shape.Places[From].Y, Shape.Places[From].Z) * 100.0);
			Normals.Add(FVector(Shape.Normals[From].X, Shape.Normals[From].Y, Shape.Normals[From].Z));
			Shares.Add(FVector2D(Shape.White[From], 0.24f * Shape.Deep[From]));
			None.Add(FVector2D::ZeroVector);
			// Unreal's front goes round the other way.
			Triangles.Add(I % 3 == 0 ? I : I % 3 == 1 ? I + 1 : I - 1);
		}
		Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(true);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->RegisterComponent();
		// Not grown out of anything (the third and fourth): whole from the first.
		Mesh->CreateMeshSection(0, Places, Triangles, Normals, Shares, None, None, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(IceMaterial, Mesh);
		Own->SetScalarParameterValue(TEXT("Clock"), 100.0f);
		Mesh->SetMaterial(0, Own);
		Look.Mesh = Mesh;
	}
	// It turns about its own length, slowly over the palm, fast in the air.
	Look.Roll = FMath::Fmod(Look.Roll + DeltaTime * ((Key & ArcaneFlying) != 0u ? 900.0f : 70.0f), 360.0f);
	const FQuat Turn = FRotationMatrix::MakeFromX(Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)).ToQuat() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(static_cast<double>(Look.Roll)));
	if (Mesh)
	{
		Mesh->SetWorldTransform(FTransform(Turn, At, FVector(FMath::Max(static_cast<double>(HalfCm), 0.5) / 100.0)));
		++Stats.ShardFrames;
	}
	UPointLightComponent* Light = Look.Light.Get();
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(0.42f, 0.74f, 1.0f));
		Light->SetAttenuationRadius(700.0f);
		Light->SetSourceRadius(8.0f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Look.Light = Light;
	}
	Light->SetWorldLocation(At + FVector(0.0, 0.0, 4.0));
	Light->SetIntensity(0.16f * HalfCm * Daylight());
}

void UArcaneFxSubsystem::HoldShard(uint32 Caster, const FVector& Palm, const FVector& Toward, float Grown)
{
	const float Half = 24.0f * FMath::Clamp(Grown, 0.0f, 1.0f);
	if (Half < 1.0f)
	{
		return;
	}
	DrawShard(Caster & ~ArcaneFlying, Palm + Toward * (0.25f * Half), Toward, Half, Rim3DSlowTime::BodySeconds(GetWorld(), static_cast<colony::Entity>(Caster & ~ArcaneFlying), GetWorld()->GetDeltaSeconds()));
	// Its cold breath runs down off it.
	if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		if (Random.FRand() < Rim3DSlowTime::BodySeconds(GetWorld(), static_cast<colony::Entity>(Caster & ~ArcaneFlying), GetWorld()->GetDeltaSeconds()) * 9.0f * Grown)
		{
			Blast->AddEntrySmoke(Palm + Random.VRand() * (0.4 * static_cast<double>(Half)), FVector(Random.FRandRange(-8.0f, 8.0f), Random.FRandRange(-8.0f, 8.0f), -26.0f), 4.0f, 15.0f, 0.8f, 0.16f, FLinearColor(0.78f, 0.90f, 1.0f), 0.0f);
		}
	}
}

void UArcaneFxSubsystem::HoldGloom(uint32 Caster, const FVector& Palm, float BallCm, float Delta)
{
	if (BallCm < 1.0f)
	{
		return;
	}
	FStreak* Orb = Streaks.FindByPredicate([Caster](const FStreak& One) { return One.Held == Caster; });
	if (!Orb)
	{
		Orb = AddStreak(Palm, Palm, 1.0f, 0.05f, ArcaneGloomHeld, 1.0e6f);
		if (!Orb)
		{
			return;
		}
		Orb->Held = Caster;
		Orb->Ball = ArcaneFlying | Caster;  // it goes nowhere by itself
		Orb->Tail = 0.0f;
	}
	// DrawStreaks counts its seconds at the world's pace; whoever holds it may have another (time stopped round them).
	Orb->Fed = GFrameCounter;
	Orb->Room = 0.01f * BallCm;
	// (It sits on the palm, not in it.)
	const FVector Middle = Palm + FVector(0.0, 0.0, 0.35 * static_cast<double>(BallCm));
	Orb->From = Middle - FVector(80.0, 0.0, 0.0);
	Orb->To = Middle + FVector(80.0, 0.0, 0.0);
	Orb->Head = 1.6f;
	++Stats.HeldFrames;
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	if (Blast && Random.FRand() < Delta * (4.0f + 1.4f * BallCm))
	{
		// Ink that gets away from it drips off the hand and is gone.
		Blast->AddEntrySmoke(Middle + Random.VRand() * (0.8 * static_cast<double>(BallCm)), Random.VRand() * 16.0 - FVector(0.0, 0.0, 26.0), 2.5f, 0.9f * BallCm + 4.0f, 0.6f, 0.75f, FLinearColor(0.006f, 0.004f, 0.012f), 0.0f);
	}
}

void UArcaneFxSubsystem::DrawGloom(FStreak& Streak, const FVector& World) const
{
	if (Streak.Past.IsEmpty() || FVector::DistSquared(Streak.Past.Last(), World) > 16.0)
	{
		Streak.Flown += Streak.Past.IsEmpty() ? 0.0f : static_cast<float>(FVector::Dist(Streak.Past.Last(), World)) * 0.01f;
		Streak.Past.Add(World);
	}
	// The last of its way, as long as it still counts as straight.
	double Left = ArcaneGloomTrail;
	FVector From = World;
	int32 First = Streak.Past.Num() - 1;
	for (; First >= 0 && Left > 0.0; --First)
	{
		const FVector& Next = Streak.Past[First];
		const double Far = FVector::Dist(From, Next);
		From = Far > Left ? FMath::Lerp(From, Next, Left / Far) : Next;
		Left -= Far;
	}
	if (First > 0)
	{
		Streak.Past.RemoveAt(0, First);
	}
	Streak.From = From;
	Streak.To = World;
	Streak.Head = static_cast<float>(FVector::Dist(World, From)) * 0.01f;
}

void UArcaneFxSubsystem::BreakGloom(const USimSubsystem& Source, const FVector& At, const FVector& Way, const colony::Event& Event)
{
	++Stats.GloomBursts;
	const colony::SpellNumbers* Numbers = Source.GetSim()->spells().numbers(Source.GetSim()->defs().get(Event.def).defName());
	const float Reach = Numbers ? FMath::Max(Source.GetSim()->spells().radiusOf(*Numbers, 1.0f), 0.4f) : 1.6f;
	const float Ground = Source.GetSim()->map().heightAt(Event.x, Event.y, Event.cell.level);
	const FVector Floor = Source.GetWorldOrigin() + FVector(Event.x, Event.y, Ground) * 100.0;
	USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const bool bLive = Gas && Gas->Gloom(Floor, At, Way, Reach, Event.cell.level) != 0;
	// Cracks of light the moment it breaks; what hangs after them is the ink's own.
	if (FStreak* Flash = AddStreak(At - Way * (70.0 * Reach), At + Way * (70.0 * Reach), 28.0f, 0.70f * Reach, ArcaneGloomFlash, 0.22f))
	{
		Flash->Head = 1.4f * Reach;
		Flash->Tail = 0.0f;
	}
	Glint(At - Way * 30.0, ArcaneViolet, 14.0f, 0.34f, 1200.0f, true);
	if (Blast)
	{
		if (!bLive)
		{
			// No room to work one out: puffs of it, each its own way.
			for (int32 I = 0; I < 14; ++I)
			{
				const FVector Out = Random.VRand();
				Blast->AddEntrySmoke(At + Out * (12.0 * static_cast<double>(Reach)), Out * (static_cast<double>(Reach) * Random.FRandRange(60.0f, 230.0f)), 14.0f * Reach, Reach * Random.FRandRange(34.0f, 70.0f), Random.FRandRange(0.7f, 1.5f), 0.9f, FLinearColor(0.004f, 0.003f, 0.008f), 0.0f);
			}
		}
		Blast->AddHazeRing(At, 12.0f, 105.0f * Reach, 0.24f, 1.0f);
		Blast->AddHazeRing(At, 6.0f, 60.0f * Reach, 0.15f, 0.8f);
		if (Event.z - Ground < 1.7f)
		{
			Blast->AddSlamImpact(Floor, FVector::DownVector, 0.35f, UBlastFxSubsystem::DustOf(Source, Event.x, Event.y, Event.cell.level));
		}
	}
	if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>())
	{
		Wind->Blow(At, 1.8f, false);
	}
}

void UArcaneFxSubsystem::DrawBolts(const USimSubsystem& Source, float DeltaTime, float Delta)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	const colony::Snapshot& Before = Source.GetPreviousSnapshot();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	TSet<uint32> Flying;
	for (const colony::SpellBallView& View : Now.spellBalls)
	{
		const std::string Kind = ArcaneKindOf(Source, View.ability);
		const bool bKnell = Kind == "Knell";
		const bool bGloom = Kind == "Shadowbolt";
		if (!bKnell && !bGloom && Kind != "Frostbolt")
		{
			continue;
		}
		Flying.Add(View.id);
		FVector At(View.x, View.y, View.z);
		const FVector Going(View.vx, View.vy, View.vz);
		const float Pace = FMath::Max(static_cast<float>(Going.Size()), 1.0f);
		FVector Was = At - Going * (1.0 / 30.0);
		for (const colony::SpellBallView& Older : Before.spellBalls)
		{
			if (Older.id == View.id)
			{
				Was = FVector(Older.x, Older.y, Older.z);
			}
		}
		At = FMath::Lerp(Was, At, static_cast<double>(Source.GetBlendAlpha()));
		const FVector World = Source.GetWorldOrigin() + At * 100.0;
		FStreak* Streak = Streaks.FindByPredicate([&View](const FStreak& One) { return One.Ball == View.id; });
		if (!Streak)
		{
			// From where it left the hand, however far it has come by the first frame that shows it.
			const FVector From = World - Going * (100.0 * static_cast<double>(View.age));
			Streak = AddStreak(From, World, Pace, bKnell ? 0.62f : bGloom ? ArcaneGloomRoom * View.ball : 0.5f, bKnell ? ArcaneKnell : bGloom ? ArcaneGloom : ArcaneFrost, bKnell ? 0.8f : bGloom ? ArcaneGloomLasts : 1.4f);
			if (!Streak)
			{
				continue;
			}
			Streak->Ball = View.id;
			if (const int32 Of = Loosed.IndexOfByPredicate([Streak](const FLoosed& One) { return One.Kind == Streak->Kind; }); Of != INDEX_NONE)
			{
				Loosed.RemoveAt(Of);
			}
			++(bKnell ? Stats.Pulses : bGloom ? Stats.Glooms : Stats.Bolts);
			if (bGloom)
			{
				Streak->Past.Add(From);
			}
			if (bKnell || bGloom)
			{
				UPointLightComponent* Light = MakeLight();
				Light->SetLightColor(bGloom ? ArcaneViolet : ArcaneSea);
				Light->SetAttenuationRadius(1300.0f);
				Light->SetWorldLocation(World);
				Streak->Light = Light;
			}
		}
		if (Streak->Tail >= 0.0f)
		{
			continue;  // it has struck already; the sim's next step takes it away
		}
		if (bGloom)
		{
			DrawGloom(*Streak, World);
		}
		else
		{
			Streak->To = World;
			Streak->Head = static_cast<float>(FVector::Dist(World, Streak->From)) * 0.01f;
		}
		if (!bKnell && !bGloom)
		{
			DrawShard(ArcaneFlying | View.id, World, Going, 24.0f, DeltaTime);
		}
		if (Sounds)
		{
			Sounds->HoldLoop(bKnell ? TEXT("Spell_KnellFly") : bGloom ? TEXT("Spell_ShadowFly") : TEXT("Spell_FrostFly"), ArcaneFlying | View.id, World, 1.0f);
		}
	}
	if (Flying.IsEmpty())
	{
		Loosed.Reset();
	}
	for (FStreak& Streak : Streaks)
	{
		if (Streak.Ball != 0 && Streak.Tail < 0.0f && !Flying.Contains(Streak.Ball))
		{
			Streak.Tail = 0.0f;
		}
	}
	for (auto It = Shards.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen + 1 >= GFrameCounter)
		{
			continue;  // (a held one is set by USpellSubsystem, before or after this)
		}
		if (UProceduralMeshComponent* Mesh = It.Value().Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
		if (UPointLightComponent* Light = It.Value().Light.Get())
		{
			Light->DestroyComponent();
		}
		It.RemoveCurrent();
	}
	for (FGlint& One : Glints)
	{
		if (UPointLightComponent* Light = One.Light.Get(); Light && One.Left > 0.0f)
		{
			One.Left -= FMath::Max(Delta, 0.001f);
			if (One.Round != colony::kNoEntity)
			{
				// Between the hands, wherever they have got to; it swells while the spell is drawn.
				for (const colony::SpellCastView& Cast : Now.spellCasts)
				{
					if (Cast.caster == One.Round)
					{
						Light->SetWorldLocation(Source.GetWorldOrigin() + FVector(Cast.x, Cast.y, Cast.z) * 100.0);
					}
				}
			}
			Light->SetIntensity(One.Candela * Daylight() * FMath::Square(FMath::Max(One.Left, 0.0f) / One.Lasts));
			Light->SetVisibility(One.Left > 0.0f);
		}
	}
}

void UArcaneFxSubsystem::DrawBlinks(const USimSubsystem& Source)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	TSet<uint32> Still;
	for (const colony::BlinkView& View : Now.blinks)
	{
		Still.Add(View.id);
		if (BlinksSeen.Contains(View.id) || View.way.size() < 2)
		{
			continue;
		}
		++Stats.Blinks;
		TArray<FVector> Points;
		for (const colony::BlinkView::Point& Point : View.way)
		{
			Points.Add(Source.GetWorldOrigin() + FVector(Point.x, Point.y, Point.z + 1.0f) * 100.0);
		}
		TArray<FVector> Way;
		Way.Add(Points[0]);
		ArcaneStraighten(Points, 0, Points.Num() - 1, 30.0, Way);
		float Come = FMath::Max(View.age, 0.02f) * ArcaneBlinkPace;
		// Where they stood it stays upright a moment, as tall as they are; then it runs, and gathers where they are now.
		const FVector Up(0.0, 0.0, 95.0);
		if (FStreak* Left = AddStreak(Way[0] - Up, Way[0] + Up, 14.0f, 0.55f, ArcaneBlink, 1.2f))
		{
			Left->Head = 1.9f;
			Left->Tail = 0.0f;
		}
		const int32 Most = FMath::Min(Way.Num(), 14);
		for (int32 I = 1; I < Most; ++I)
		{
			if (FStreak* Run = AddStreak(Way[I - 1], Way[I], ArcaneBlinkPace, 0.72f, ArcaneBlink, 1.2f))
			{
				Run->Head = Come;
			}
			Come -= static_cast<float>(FVector::Dist(Way[I - 1], Way[I])) * 0.01f;
		}
		if (FStreak* There = AddStreak(Way.Last() - Up, Way.Last() + Up, 14.0f, 0.55f, ArcaneBlink, 1.2f))
		{
			There->Head = FMath::Min(1.0f, Come * 14.0f / ArcaneBlinkPace + 1.0f);
		}
		const FLinearColor Lilac(0.62f, 0.50f, 1.0f);
		Glint(Way[0], Lilac, 9.0f, 0.22f);
		Glint(Way.Last(), Lilac, 14.0f, 0.35f);
		if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
		{
			// The air falls in where they were and is pushed aside where they are.
			Blast->AddHazeRing(Way[0], 130.0f, 12.0f, 0.18f, 0.7f);
			Blast->AddHazeRing(Way.Last(), 15.0f, 170.0f, 0.30f, 0.8f);
		}
		if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>())
		{
			Wind->Blow(Way.Last(), 0.8f, false);
		}
	}
	BlinksSeen = MoveTemp(Still);
}

void UArcaneFxSubsystem::DrawScreams(const USimSubsystem& Source)
{
	TSet<uint32> Still;
	for (const colony::ScreamView& View : Source.GetCurrentSnapshot().screams)
	{
		Still.Add(View.id);
		++Stats.ScreamFrames;
		const FVector Way(View.dx, View.dy, View.dz);
		const FVector Head = Source.GetWorldOrigin() + FVector(View.x, View.y, View.z) * 100.0;
		UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
		if (ScreamsSeen.Contains(View.id))
		{
			continue;
		}
		++Stats.Screams;
		const float Pace = FMath::Max(View.speed, 1.0f);
		const float Opens = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(View.angle, 5.0f, 60.0f)));
		if (FStreak* Front = AddStreak(Head, Head + Way * (100.0 * static_cast<double>(View.reach)), Pace, View.reach * Opens, ArcaneScream, ArcaneScreamLasts))
		{
			Front->Head = Pace * FMath::Max(View.age, 0.015f);  // however far it has come by the first frame that shows it
		}
		if (Blast)
		{
			// The air itself is pushed out before it, wider and wider: what lies behind bends.
			Blast->AddHazeRing(Head + Way * 25.0, 8.0f, 120.0f, 0.20f, 1.0f);
			for (int32 I = 1; I <= 4; ++I)
			{
				const float Far = View.reach * (0.12f + 0.20f * static_cast<float>(I));
				const float Wide = 100.0f * Far * Opens;
				Blast->AddHazeRing(Head + Way * (100.0 * static_cast<double>(Far)), 0.45f * Wide, 1.15f * Wide, 0.16f + Far / Pace, 0.85f - 0.10f * static_cast<float>(I));
			}
		}
		Glint(Head + Way * 60.0, ArcaneDread, 45.0f, 0.42f, 1500.0f, true);
		Glint(Head + Way * (45.0 * static_cast<double>(View.reach)), ArcaneDread, 45.0f, 0.55f, 1600.0f);
		if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>())
		{
			Wind->Blow(Head + Way * (35.0 * static_cast<double>(View.reach)), 1.1f, false);
		}
	}
	ScreamsSeen = MoveTemp(Still);
}

void UArcaneFxSubsystem::DrawMaws(const USimSubsystem& Source, float Delta)
{
	USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	for (const colony::DarkZoneView& View : Source.GetCurrentSnapshot().darkZones)
	{
		FMawLook& Look = Maws.FindOrAdd(View.id);
		const bool bNew = Look.Seen == 0;
		Look.Seen = GFrameCounter;
		Look.Age = View.age;
		Look.Radius = View.radius;
		Look.At = Source.GetWorldOrigin() + FVector(View.x, View.y, View.z) * 100.0;
		const bool bOwn = IsOwn(Source, View.caster);
		if (bNew)
		{
			++Stats.Maws;
			Look.Live = Gas ? Gas->OpenMaw(Look.At, View.radius, View.level) : 0;
		}
		if (Look.Live != 0 && !Gas->KeepMaw(Look.Live, bOwn))
		{
			Look.Live = 0;  // pushed out by newer ones: it goes on as a still shape
		}
		Stats.MawFrames += Look.Live != 0 ? 1 : 0;
		if (Sounds)
		{
			Sounds->HoldLoop(TEXT("Spell_MawHold"), View.id, Look.At + FVector(0.0, 0.0, 120.0), FMath::Min(1.0f, View.age * 2.0f));
		}
		if (UMaterialInstanceDynamic* Own = Look.Material.Get())
		{
			Own->SetScalarParameterValue(TEXT("See"), bOwn ? 1.0f : 0.0f);
		}
	}
	for (auto It = Maws.CreateIterator(); It; ++It)
	{
		FMawLook& Look = It.Value();
		const bool bOpen = Look.Seen == GFrameCounter;
		if (!bOpen)
		{
			Look.Shut = Look.Shut < 0.0f ? 0.0f : Look.Shut + Delta;
			Look.Age += Delta;
			if (Look.Live != 0 && Gas)
			{
				Gas->ShutMaw(Look.Live);  // it closes by itself from here
			}
		}
		const bool bOver = !bOpen && (Look.Live != 0 || Look.Shut > LiveGasPlan::Ink::Shuts);
		UStaticMeshComponent* Mesh = Look.Still.Get();
		if (bOver || Look.Live != 0)
		{
			if (Mesh)
			{
				Mesh->DestroyComponent();
			}
			if (bOver)
			{
				It.RemoveCurrent();
			}
			continue;
		}
		if (!EnsureScene())
		{
			continue;
		}
		if (!Mesh)
		{
			UMaterialInstanceDynamic* Own = nullptr;
			Mesh = MakeCube(InkMaterial, Own);
			Look.Still = Mesh;
			Look.Material = Own;
		}
		UMaterialInstanceDynamic* Own = Look.Material.Get();
		if (!Mesh || !Own)
		{
			continue;
		}
		const float Wide = LiveGasPlan::Ink::CellOf(Look.Radius) * static_cast<float>(LiveGasPlan::Cells);
		const float Closing = Look.Shut < 0.0f ? 1.0f : FMath::Max(0.05f, 1.0f - Look.Shut / LiveGasPlan::Ink::Shuts);
		Mesh->SetWorldTransform(FTransform(FQuat::Identity, Look.At + FVector(0.0, 0.0, 50.0 * static_cast<double>(Wide)), FVector(static_cast<double>(Wide))));
		Own->SetVectorParameterValue(TEXT("Low"), FLinearColor(-0.5f * Wide, -0.5f * Wide, 0.0f));
		Own->SetScalarParameterValue(TEXT("Wide"), Wide);
		Own->SetScalarParameterValue(TEXT("Grain"), LiveGasPlan::Ink::GrainOf(Look.Radius));
		Own->SetScalarParameterValue(TEXT("Age"), Look.Age);
		Own->SetScalarParameterValue(TEXT("Steps"), 60.0f);
		Own->SetScalarParameterValue(TEXT("Still"), LiveGasPlan::Ink::WideAt(Look.Age, Look.Radius) * Closing);
		Own->SetScalarParameterValue(TEXT("Fade"), FMath::Min(1.0f, 2.0f * Closing));
		if (Gas)
		{
			Gas->SetDaylight(*Own, FQuat::Identity);
		}
		Mesh->SetVisibility(true);
		Stats.MawFrames += bOpen ? 1 : 0;
	}
}

void UArcaneFxSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	Source->AdvanceFrame(DeltaTime);
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	DrawBolts(*Source, DeltaTime, Delta);
	DrawBlinks(*Source);
	DrawScreams(*Source);
	DrawMaws(*Source, Delta);
	DrawStreaks(Delta);
}

void UArcaneFxSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim())
	{
		return;
	}
	const std::string Kind = ArcaneKindOf(*Source, Event.def);
	const bool bKnell = Kind == "Knell";
	const bool bFrost = Kind == "Frostbolt";
	const bool bGloom = Kind == "Shadowbolt";
	const FString What = UTF8_TO_TCHAR(Event.message.c_str());
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	if ((bKnell && What == TEXT("pulse")) || ((bFrost || bGloom) && What == TEXT("away")))
	{
		if (Loosed.Num() >= 12)
		{
			Loosed.RemoveAt(0);
		}
		FLoosed& One = Loosed.AddDefaulted_GetRef();
		One.From = At;
		One.Kind = bKnell ? ArcaneKnell : bGloom ? ArcaneGloom : ArcaneFrost;
	}
	if (bKnell && What == TEXT("pulse"))
	{
		if (Blast)
		{
			Blast->AddHazeRing(At, 6.0f, 85.0f, 0.16f, 0.9f);
		}
		Glint(At, ArcaneSea, 48.0f, 0.16f, 1500.0f, true);
		return;
	}
	if (bKnell && What == TEXT("charge"))
	{
		// Black smoke climbs out of the ground about them and the light of it is on everything near.
		const colony::ThingView* Whom = Source->GetCurrentSnapshot().find(Event.thing);
		const FVector Feet = Whom ? Source->GetWorldOrigin() + FVector(Whom->x, Whom->y, Whom->z) * 100.0 : At - FVector(0.0, 0.0, 110.0);
		if (FStreak* About = AddStreak(Feet, Feet + FVector(0.0, 0.0, 230.0), 60.0f, 0.9f, ArcaneGather, 1.0f))
		{
			About->Head = 2.3f;
			About->Tail = 0.0f;
			About->Round = Event.thing;
			++Stats.Gathers;
		}
		if (FGlint* Hands = Glint(At, ArcaneSea, 30.0f, 0.75f, 1300.0f, true))
		{
			Hands->Round = Event.thing;
		}
		return;
	}
	if (Kind == "PsychicScream" && What == TEXT("charge"))
	{
		// A light behind the brow till it gets out.
		if (FGlint* Brow = Glint(At, ArcaneDread, 22.0f, 1.30f, 700.0f))
		{
			Brow->Round = Event.thing;
		}
		if (Blast)
		{
			Blast->AddHazeRing(At, 75.0f, 6.0f, 0.50f, 0.7f);
		}
		return;
	}
	if (Kind == "PsychicScream" && What == TEXT("terror"))
	{
		// It goes through the head and out behind, and drags something of them with it.
		++Stats.Reels;
		const colony::ThingView* By = Source->GetCurrentSnapshot().find(Event.thing);
		const FVector From = By ? Source->GetWorldOrigin() + FVector(By->x, By->y, By->z + 1.5) * 100.0 : At - FVector(100.0, 0.0, 0.0);
		const FVector Out = (At - From).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		if (FStreak* Torn = AddStreak(At - Out * 12.0, At + Out * 150.0, 16.0f, 0.34f, ArcaneBlink, 0.9f))
		{
			Torn->Head = 0.3f;
		}
		if (Blast)
		{
			Blast->AddHazeRing(At, 10.0f, 75.0f, 0.24f, 0.8f);
		}
		return;
	}
	const bool bLands = What == TEXT("knock") || What == TEXT("spent") || What == TEXT("shatter") || What == TEXT("gloom");
	if ((bKnell || bFrost || bGloom) && bLands)
	{
		// What it leaves in the air goes right up to where it struck.
		FVector Way = FVector::DownVector;
		bool bDrawn = false;
		for (FStreak& Streak : Streaks)
		{
			if (Streak.Ball != 0 && Streak.Tail < 0.0f && (Streak.Kind == ArcaneKnell) == bKnell && (Streak.Kind == ArcaneGloom) == bGloom && Streak.Held == 0 && FMath::PointDistToLine(At, Streak.To - Streak.From, Streak.From) < 90.0f)
			{
				Way = (At - Streak.From).GetSafeNormal(UE_SMALL_NUMBER, Way);
				if (bGloom)
				{
					DrawGloom(Streak, At);
				}
				else
				{
					Streak.To = At;
					Streak.Head = static_cast<float>(FVector::Dist(At, Streak.From)) * 0.01f;
				}
				Streak.Tail = 0.0f;
				bDrawn = true;
				break;
			}
		}
		if (!bDrawn)
		{
			const colony::SpellNumbers* Numbers = bGloom ? Source->GetSim()->spells().numbers(Source->GetSim()->defs().get(Event.def).defName()) : nullptr;
			// It flew and struck between two frames: its whole way is drawn at once.
			const float Of = bKnell ? ArcaneKnell : bGloom ? ArcaneGloom : ArcaneFrost;
			if (const int32 Which = Loosed.IndexOfByPredicate([Of](const FLoosed& One) { return One.Kind == Of; }); Which != INDEX_NONE)
			{
				const FVector From = Loosed[Which].From;
				Loosed.RemoveAt(Which);
				Way = (At - From).GetSafeNormal(UE_SMALL_NUMBER, Way);
				if (FStreak* Whole = AddStreak(From, At, 60.0f, bKnell ? 0.62f : Numbers ? ArcaneGloomRoom * Numbers->ball[1] : 0.5f, Of, bKnell ? 0.8f : bGloom ? ArcaneGloomLasts : 1.4f))
				{
					Whole->Head = static_cast<float>(FVector::Dist(At, From)) * 0.01f;
					if (bGloom)
					{
						Whole->Past.Add(From);
						DrawGloom(*Whole, At);
					}
					Whole->Tail = 0.0f;
					++(bKnell ? Stats.Pulses : bGloom ? Stats.Glooms : Stats.Bolts);
				}
			}
		}
		if (What == TEXT("spent"))
		{
			return;
		}
		if (bGloom)
		{
			BreakGloom(*Source, At, Way, Event);
			return;
		}
		const bool bPerson = Event.amount > 0.5f;
		if (bKnell)
		{
			// Splinters of light, sparks and sea-green vapour, its middle where the pulse struck.
			if (FStreak* Burst = AddStreak(At - Way * 130.0, At + Way * 130.0, 60.0f, 1.2f, ArcaneBurst, 0.95f))
			{
				Burst->Head = 2.6f;
				Burst->Tail = 0.0f;
				++Stats.Bursts;
			}
		}
		if (Blast)
		{
			Blast->AddHazeRing(At, 10.0f, bKnell ? 210.0f : 110.0f, bKnell ? 0.24f : 0.20f, bKnell ? 1.0f : 0.5f);
			if (bKnell && !bPerson)
			{
				Blast->AddSlamImpact(At, Way, 0.42f, UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level));
			}
			else if (bKnell)
			{
				// Behind whoever it struck, the ground feels it as well.
				const float Ground = Source->GetSim()->map().heightAt(Event.x, Event.y, Event.cell.level);
				if (Event.z - Ground < 1.6f)
				{
					Blast->AddSlamImpact(Source->GetWorldOrigin() + FVector(Event.x, Event.y, Ground) * 100.0, FVector::DownVector, 0.22f, UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level));
				}
			}
		}
		if (bKnell)
		{
			Glint(At - Way * 35.0, ArcaneSea, 95.0f, 0.30f, 1800.0f, true);
		}
		else
		{
			Glint(At, FLinearColor(0.42f, 0.74f, 1.0f), 14.0f, 0.14f);
		}
		if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>())
		{
			Wind->Blow(At, bKnell ? 1.6f : 0.9f, false);
		}
	}
	else if (What == TEXT("open") && Blast)
	{
		// The air is sucked to it before it swells.
		Blast->AddHazeRing(At + FVector(0.0, 0.0, 40.0), 100.0f * Event.amount, 30.0f, 0.28f, 0.8f);
	}
}
