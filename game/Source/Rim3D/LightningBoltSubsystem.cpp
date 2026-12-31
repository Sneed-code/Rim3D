#include "LightningBoltSubsystem.h"

#include "Algo/Count.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BlastFxSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SlowTime.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<float> GLightningFlash(
		TEXT("Spells.Flash"), 1.0f, TEXT("How brightly a bolt of lightning lights the land (0 not at all, 1 as made)."), ECVF_Default);

	constexpr float BoltHeightM = 480.0f;
	constexpr float BoltLeanM = 90.0f;
	constexpr float BoltLeaderSeconds = 0.05f;    // the faint feeler on its way down
	constexpr float BoltCoolSeconds = 0.38f;      // after the last stroke
	constexpr float BoltHalfWideCm = 32.0f;       // of the strip; the white of it is about a quarter
	constexpr float BoltNarrowest = 0.0036f;      // of its distance: about two pixels, or far branches break up into dots
	constexpr int32 BoltMost = 8;
	constexpr int32 BoltGroundArcs = 11;
	/** Stops over what the eye is set for that the ground 10 m from the spot is lit to. */
	constexpr float BoltFlashStops = 2.6f;

	/** When, along a call, the feelers come: seldom at first, then one on the heels of the other. */
	constexpr float BoltFeelers[] = {0.10f, 0.30f, 0.46f, 0.59f, 0.69f, 0.77f, 0.84f, 0.90f, 0.95f};
	constexpr float BoltChargedSeconds = 0.75f;

	constexpr float ChainHalfWideCm = 12.0f;    // the first leap's strip; each one after it is thinner, by what it does
	constexpr float ChainThinner = 1.6f;        // ...to this power
	constexpr float ChainApart = 0.03f;         // seconds from one leap to the next: at once, but the eye can tell the way it went
	constexpr float ChainWeaker = 0.85f;        // only for how it looks; the sim's own numbers have the damage
	/** Stops over what the eye is set for that the ground 2 m from a struck body is lit to. */
	constexpr float ChainFlashStops = 0.5f;
	constexpr float ChainSmokeSeconds = 1.6f;
	/** The limbs arcs run along: the bones at each end, and how thick the body is there (cm). */
	struct FChainLimb
	{
		const TCHAR* A;
		const TCHAR* B;
		float ThickCm;
	};
	const FChainLimb ChainLimbs[] = {
		{TEXT("upperarm_l"), TEXT("lowerarm_l"), 5.5f}, {TEXT("upperarm_r"), TEXT("lowerarm_r"), 5.5f}, {TEXT("lowerarm_l"), TEXT("hand_l"), 4.5f}, {TEXT("lowerarm_r"), TEXT("hand_r"), 4.5f},
		{TEXT("thigh_l"), TEXT("calf_l"), 9.0f}, {TEXT("thigh_r"), TEXT("calf_r"), 9.0f}, {TEXT("calf_l"), TEXT("foot_l"), 6.5f}, {TEXT("calf_r"), TEXT("foot_r"), 6.5f},
		{TEXT("pelvis"), TEXT("neck_01"), 15.0f}, {TEXT("neck_01"), TEXT("head"), 9.0f}};

	float BoltEnvelope(const TArray<FVector2D>& Strokes, float Age, int32 From)
	{
		// Each stroke is there at once and gone in a few hundredths of a second; a little current runs on after it.
		float Lit = 0.0f;
		for (int32 I = From; I < Strokes.Num(); ++I)
		{
			const float Since = Age - static_cast<float>(Strokes[I].X);
			if (Since >= 0.0f)
			{
				Lit = FMath::Max(Lit, static_cast<float>(Strokes[I].Y) * (0.88f * FMath::Exp(-Since / 0.038f) + 0.12f * FMath::Exp(-Since / 0.13f)));
			}
		}
		return Lit;
	}
}

bool ULightningBoltSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULightningBoltSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULightningBoltSubsystem, STATGROUP_Tickables);
}

void ULightningBoltSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Random.Initialize(81224);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &ULightningBoltSubsystem::OnSimEvent);
	}
}

void ULightningBoltSubsystem::Deinitialize()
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
	Bolts.Reset();
	Calls.Reset();
	Charged.Reset();
	Arcs.Reset();
	Chains.Reset();
	HandLights.Reset();
	Owned.Reset();
	Super::Deinitialize();
}

bool ULightningBoltSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		BoltMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::BoltMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!BoltMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): lightning has no channel, only its light"), SpellFxData::BoltMaterial);
		}
	}
	return BoltMaterial != nullptr;
}

UProceduralMeshComponent* ULightningBoltSubsystem::MakeMesh(TObjectPtr<UMaterialInstanceDynamic>& Own, UMaterialInterface* From)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->TranslucencySortPriority = 3;
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Own = UMaterialInstanceDynamic::Create(From, Mesh);
	Mesh->SetMaterial(0, Own);
	Mesh->RegisterComponent();
	return Mesh;
}

bool ULightningBoltSubsystem::EnsureScene()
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("LightningRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	const auto MakeLight = [this, Root](float RangeCm, float SourceCm, bool bShadows)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(FLinearColor(0.72f, 0.80f, 1.0f));
		Light->SetAttenuationRadius(RangeCm);
		Light->SetSourceRadius(SourceCm);
		Light->SetCastShadows(bShadows);
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
		Light->SetVisibility(false);
		return Light;
	};
	NearLight = MakeLight(9000.0f, 12.0f, true);
	HighLight = MakeLight(22000.0f, 60.0f, false);
	return true;
}

ULightningBoltSubsystem::FStrand ULightningBoltSubsystem::FromSim(const colony::BoltStrand& Strand, const FVector& At)
{
	FStrand Out;
	Out.Depth = Strand.depth;
	const int32 Count = static_cast<int32>(Strand.points.size());
	Out.Points.Reserve(Count);
	Out.Width.Reserve(Count);
	Out.Leader.Reserve(Count);
	for (const colony::BoltStrand::Point& P : Strand.points)
	{
		Out.Points.Add(At + FVector(P.x, P.y, P.z) * 100.0);
		Out.Width.Add(P.width);
		Out.Leader.Add(P.at);
	}
	return Out;
}

void ULightningBoltSubsystem::DropBolt(int32 Index)
{
	if (UProceduralMeshComponent* Mesh = Bolts[Index].Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	Owned.Remove(Bolts[Index].Material.Get());
	Bolts.RemoveAt(Index);
}

ULightningBoltSubsystem::FBolt& ULightningBoltSubsystem::AddBolt(const FVector& At)
{
	if (Bolts.Num() >= BoltMost)
	{
		// A feeler goes first: a real one is seen out.
		const int32 Feeler = Bolts.IndexOfByPredicate([](const FBolt& Old) { return Old.Reaches < 1.0f; });
		DropBolt(Feeler != INDEX_NONE ? Feeler : 0);
	}
	FBolt& Bolt = Bolts.AddDefaulted_GetRef();
	Bolt.At = At;
	return Bolt;
}

void ULightningBoltSubsystem::Feel(const FCall& Call)
{
	if (!EnsureScene() || !IsReady())
	{
		return;
	}
	const uint32 Seed = HashCombineFast(Call.Seed, static_cast<uint32>(Call.Feelers) * 2654435761u);
	FRandomStream Own(static_cast<int32>(Seed));
	FBolt& Bolt = AddBolt(Call.At);
	Bolt.Style = colony::boltStyle(Seed);
	Bolt.Style.forks = 1.7f;  // they grope about in all directions
	Bolt.Style.wide = 0.42f;
	Bolt.Style.burnsOn = 0.0f;
	// They die up in the sky, lower as it nears but never by the ground: nothing stands over the spot before the strike (sneed).
	Bolt.Reaches = 1.0f - FMath::Lerp(0.45f, 0.18f, Call.Near) * Own.FRandRange(0.85f, 1.15f);
	Bolt.Bright = 0.10f + 0.30f * Call.Near * Own.FRandRange(0.7f, 1.0f);
	Bolt.Strokes.Emplace(0.05, 1.0);
	if (Own.FRand() < 0.4f)
	{
		Bolt.Strokes.Emplace(0.12, 0.6);
	}
	const colony::BoltShape Shape = colony::lightningBolt(Seed, BoltHeightM, BoltLeanM, Bolt.Style);
	for (const colony::BoltStrand& Strand : Shape.strands)
	{
		Bolt.Strands.Add(FromSim(Strand, Call.At));
	}
	TObjectPtr<UMaterialInstanceDynamic> Material;
	Bolt.Mesh = MakeMesh(Material, BoltMaterial);
	Bolt.Material = Material;
	Owned.Add(Material);
	++Stats.Feelers;
	if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
	{
		Sky->FlashAbove(Call.At, 0.25f + 0.35f * Call.Near);
	}
}

void ULightningBoltSubsystem::CallDown(uint32 Key, const FVector& At, float Near)
{
	FCall* Call = Calls.Find(Key);
	if (!Call)
	{
		Call = &Calls.Add(Key);
		Call->Seed = HashCombineFast(Key, static_cast<uint32>(Random.RandHelper(MAX_int32)));
	}
	Call->At = At;
	Call->Near = Near;
	Call->Seen = GFrameCounter;
	// One a frame at most: after a frozen moment they must not all come at once.
	const int32 Due = Algo::CountIf(BoltFeelers, [Near](float When) { return When <= Near; });
	if (Due > Call->Feelers)
	{
		Call->Feelers = Due;
		Feel(*Call);
	}
}

void ULightningBoltSubsystem::ForgetCalls()
{
	for (auto It = Calls.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen + 1 < GFrameCounter)
		{
			It.RemoveCurrent();
		}
	}
}

void ULightningBoltSubsystem::DrawCharged(float DeltaTime)
{
	// Arcs that leap over the ground and out of it once the bolt has gone, fewer and fainter.
	const uint32 Beat = static_cast<uint32>(FMath::FloorToInt32(Clock * 22.0f));
	for (int32 C = Charged.Num() - 1; C >= 0; --C)
	{
		FCharged& Spot = Charged[C];
		Spot.Age += DeltaTime;
		const float Left = 1.0f - Spot.Age / BoltChargedSeconds;
		if (Left <= 0.0f)
		{
			Charged.RemoveAt(C);
			continue;
		}
		const int32 Count = FMath::CeilToInt32(15.0f * Left);
		for (int32 I = 0; I < Count; ++I)
		{
			const uint32 Seed = HashCombineFast(Beat / (1u + static_cast<uint32>(I) % 2u), static_cast<uint32>(I) * 7919u + static_cast<uint32>(C));
			const FRandomStream Own(static_cast<int32>(Seed));
			const float Turn = Own.FRandRange(0.0f, UE_TWO_PI);
			const float Out = Spot.ReachCm * FMath::Sqrt(Own.FRand()) * (1.15f - 0.4f * Left);
			const FVector From = Spot.At + FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * Out + FVector(0.0, 0.0, 4.0);
			const float Next = Turn + Own.FRandRange(-1.3f, 1.3f);
			const float Long = Own.FRandRange(35.0f, 130.0f);
			const FVector To = From + FVector(FMath::Cos(Next), FMath::Sin(Next), 0.0) * Long + FVector(0.0, 0.0, Own.FRand() < 0.35f ? Own.FRandRange(20.0f, 90.0f) : 0.0f);
			DrawArc(From, To, 3.4f, Left * Own.FRandRange(0.4f, 1.0f), 0.26f, Seed);
		}
	}
}

void ULightningBoltSubsystem::Strike(const FVector& At, float ReachCm, uint32 Seed)
{
	++Stats.Bolts;
	if (!EnsureScene())
	{
		return;
	}
	FBolt& Bolt = AddBolt(At);
	Bolt.Style = colony::boltStyle(Seed);
	// The first stroke is the brightest; as many more as its style has run down the same channel.
	FRandomStream Own(static_cast<int32>(Seed));
	float When = BoltLeaderSeconds;
	Bolt.Strokes.Emplace(When, 1.0);
	for (int32 I = 1; I < Bolt.Style.strokes; ++I)
	{
		When += Bolt.Style.gaps * Own.FRandRange(0.65f, 1.4f);
		Bolt.Strokes.Emplace(When, Own.FRandRange(0.45f, 0.85f));
	}
	if (IsReady())
	{
		const colony::BoltShape Shape = colony::lightningBolt(Seed, BoltHeightM, BoltLeanM, Bolt.Style);
		for (const colony::BoltStrand& Strand : Shape.strands)
		{
			Bolt.Strands.Add(FromSim(Strand, At));
		}
		// Arcs that creep out over the ground, and on to whoever stands too close.
		const USimSubsystem* Source = Bridge.Get();
		const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
		if (Sim && ReachCm > 0.0f)
		{
			const FVector Origin = Source->GetWorldOrigin();
			const FVector Spot = (At - Origin) / 100.0;
			const auto GroundAt = [Sim, &Origin, &At, ReachCm](const FVector& Place)
			{
				const FVector M = (Place - Origin) / 100.0;
				const double Z = Origin.Z + 100.0 * static_cast<double>(Sim->map().heightAt(static_cast<float>(M.X), static_cast<float>(M.Y)));
				return FMath::Abs(Z - At.Z) < ReachCm ? Z : At.Z;
			};
			const auto AddArc = [&](const FVector& To, float Rough, float Width, bool bCreeps)
			{
				const FVector Off = (To - At) / 100.0;
				const colony::BoltStrand Arc = colony::lightningArc(static_cast<uint64>(Seed) * 31u + static_cast<uint64>(Bolt.Strands.Num()), 0.0f, 0.0f, 0.03f,
					static_cast<float>(Off.X), static_cast<float>(Off.Y), static_cast<float>(Off.Z), Rough, 0.035f);
				FStrand Strand = FromSim(Arc, At);
				Strand.Depth = 3;
				for (int32 I = 0; I < Strand.Points.Num(); ++I)
				{
					Strand.Width[I] *= Width;
					Strand.Leader[I] = 1.0f;
					if (bCreeps)
					{
						Strand.Points[I].Z = GroundAt(Strand.Points[I]) + 3.0;
					}
				}
				Bolt.Strands.Add(MoveTemp(Strand));
			};
			for (int32 I = 0; I < BoltGroundArcs; ++I)
			{
				const float Turn = UE_TWO_PI * (static_cast<float>(I) + Own.FRandRange(-0.35f, 0.35f)) / static_cast<float>(BoltGroundArcs);
				AddArc(At + FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * (ReachCm * Own.FRandRange(0.35f, 1.0f)), 0.22f, Own.FRandRange(0.10f, 0.22f), true);
			}
			for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
			{
				const double Far = FVector::Dist2D(FVector(View.x, View.y, 0.0), Spot);
				if (View.category == colony::ThingCategory::Pawn && Far > 0.25 && Far * 100.0 <= static_cast<double>(ReachCm) && FMath::Abs(View.z - Spot.Z) < 2.5)
				{
					AddArc(Origin + FVector(View.x, View.y, View.z + 0.9f) * 100.0, 0.20f, 0.30f, false);
				}
			}
		}
		TObjectPtr<UMaterialInstanceDynamic> Material;
		Bolt.Mesh = MakeMesh(Material, BoltMaterial);
		Bolt.Material = Material;
		Owned.Add(Material);
	}
	Land(At, ReachCm);
}

void ULightningBoltSubsystem::Land(const FVector& At, float ReachCm)
{
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const USimSubsystem* Source = Bridge.Get();
	if (!Blast || !Source || !Source->GetSim())
	{
		return;
	}
	const FVector Spot = (At - Source->GetWorldOrigin()) / 100.0;
	const float X = static_cast<float>(Spot.X);
	const float Y = static_cast<float>(Spot.Y);
	const float Big = FMath::Clamp(ReachCm / 240.0f, 0.6f, 1.6f);
	// The air it heats bursts outward: a crack of a ring, nothing painted.
	Blast->AddHazeRing(At + FVector(0.0, 0.0, 60.0), 30.0f, 900.0f * Big, 0.30f, 0.8f);
	Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, At + FVector(0.0, 0.0, 45.0), 260.0f * Big, 0.7f, FLinearColor(1.0f, 0.86f, 0.68f), 2.2f);
	Blast->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, At + FVector(0.0, 0.0, 25.0), 300.0f * Big, 0.22f, FLinearColor(0.80f, 0.86f, 1.0f), 2.5f);
	if (ReachCm <= 0.0f)
	{
		return;  // taken by a dome, up in the air: no ground to throw up or burn
	}
	// The air it goes through bursts: a clap of plasma that is steam and dust a moment later, and the ground stays charged.
	if (USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Gas->Clap(At, 3.1f * Big);
	}
	Charged.Add(FCharged{At, ReachCm, 0.0f});
	const int32 Level = Source->GetSim()->map().levelNear(X, Y, static_cast<float>(Spot.Z), 0);
	const EImpactDust Dust = UBlastFxSubsystem::DustOf(*Source, X, Y, Level);
	Blast->AddSurfaceImpact(At, FVector::UpVector, FVector::UpVector, 5.0f * Big, Dust);
	Blast->AddSlamImpact(At, FVector::DownVector, 0.7f * Big, Dust);
	if (Dust != EImpactDust::Water)
	{
		Blast->AddSlamScorch(At, FVector::UpVector, 0.9f * Big, 1.0f);
	}
	// What was wet in the ground, gone up at once: thin and pale, on the wind.
	for (int32 I = 0; I < 6; ++I)
	{
		const FVector Out = FVector(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f), 0.0);
		Blast->AddEntrySmoke(At + Out * 40.0 + FVector(0.0, 0.0, 20.0), Out * 60.0 + FVector(0.0, 0.0, Random.FRandRange(60.0f, 150.0f)), 50.0f, Random.FRandRange(180.0f, 300.0f) * Big,
			Random.FRandRange(1.8f, 3.6f), 0.30f, FLinearColor(0.60f, 0.61f, 0.63f), 0.0f);
	}
}

void ULightningBoltSubsystem::DrawArc(const FVector& From, const FVector& To, float WideCm, float Bright, float Rough, uint32 Seed)
{
	if (Bright <= 0.0f || Arcs.Num() >= 96)
	{
		return;
	}
	const FVector Off = (To - From) / 100.0;
	FArc& Arc = Arcs.AddDefaulted_GetRef();
	Arc.Strand = FromSim(colony::lightningArc(Seed, 0.0f, 0.0f, 0.0f, static_cast<float>(Off.X), static_cast<float>(Off.Y), static_cast<float>(Off.Z), Rough,
							 FMath::Max(0.006f, static_cast<float>(Off.Size()) * 0.035f)), From);
	Arc.WideCm = WideCm;
	Arc.Bright = Bright;
}

void ULightningBoltSubsystem::Build(UProceduralMeshComponent& Mesh, const TArray<const FStrand*>& Strands, const TArray<FVector2D>& WideAndBright, const FVector& Origin, float LeaderAt) const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Origin + FVector(-1000.0, 0.0, 0.0);
	TArray<FVector> Points;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	TArray<int32> Triangles;
	for (int32 S = 0; S < Strands.Num(); ++S)
	{
		const FStrand& Strand = *Strands[S];
		const float Wide = static_cast<float>(WideAndBright[S].X);
		const float Bright = static_cast<float>(WideAndBright[S].Y);
		const float Again = Strand.Depth == 0 || Strand.Depth == 3 ? 1.0f : 0.0f;  // lights up with every stroke
		double Along = 0.0;
		FVector LastSide = FVector::ZeroVector;
		const int32 First = Points.Num();
		for (int32 I = 0; I < Strand.Points.Num(); ++I)
		{
			const FVector& At = Strand.Points[I];
			Along += I > 0 ? FVector::Dist(Strand.Points[I - 1], At) * 0.01 : 0.0;
			const float Own = Strand.Width[I];
			const float Least = static_cast<float>(FVector::Dist(At, Eye)) * BoltNarrowest * FMath::Sqrt(FMath::Max(Own, 0.0f));
			const double Half = FMath::Max(Wide * Own, Least);
			// Which way it runs here, over a stretch as long as it is wide: by the next bend alone the strip folds over itself at
			// every sharp one, and the folds show as spikes.
			int32 Ahead = I;
			int32 Back = I;
			while (Ahead + 1 < Strand.Points.Num() && (Ahead == I || FVector::DistSquared(Strand.Points[Ahead], At) < FMath::Square(Half * 1.6)))
			{
				++Ahead;
			}
			while (Back > 0 && (Back == I || FVector::DistSquared(Strand.Points[Back], At) < FMath::Square(Half * 1.6)))
			{
				--Back;
			}
			const FVector Way = (Strand.Points[Ahead] - Strand.Points[Back]).GetSafeNormal();
			FVector Side = FVector::CrossProduct(Way, At - Eye).GetSafeNormal(1e-4, LastSide.IsNearlyZero() ? FVector::RightVector : LastSide);
			if (FVector::DotProduct(Side, LastSide) < 0.0)
			{
				Side = -Side;
			}
			LastSide = Side;
			// Drawn wider than it is, it is that much fainter; and nothing where the leader hasn't been.
			const float Thin = FMath::Clamp(Wide * Own / FMath::Max(static_cast<float>(Half), 0.01f), 0.35f, 1.0f);
			const float Shows = Strand.Leader[I] <= LeaderAt ? Bright * Thin * FMath::Clamp(Own * 2.5f, 0.0f, 1.0f) : 0.0f;
			for (int32 J = 0; J < 2; ++J)
			{
				Points.Add(At + Side * (J == 0 ? -Half : Half) - Origin);
				Places.Emplace(J == 0 ? -1.0 : 1.0, Along);
				Shares.Emplace(Shows, Again);
			}
			if (I > 0)
			{
				const int32 K = First + I * 2;
				Triangles.Append({K - 2, K - 1, K, K - 1, K + 1, K});
			}
		}
	}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Points.Num());
	const TArray<FVector2D> None;
	const TArray<FProcMeshTangent> NoTangents;
	Mesh.SetWorldLocation(Origin);
	const FProcMeshSection* Section = Mesh.GetProcMeshSection(0);
	if (Section && Section->ProcVertexBuffer.Num() == Points.Num() && Section->ProcIndexBuffer.Num() == Triangles.Num())
	{
		Mesh.UpdateMeshSection(0, Points, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents);
	}
	else
	{
		Mesh.CreateMeshSection(0, Points, Triangles, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents, false);
	}
}

void ULightningBoltSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock = FMath::Fmod(Clock + DeltaTime, 600.0f);
	LitNow = 0.0f;
	FVector LitAt = FVector::ZeroVector;
	for (int32 B = Bolts.Num() - 1; B >= 0; --B)
	{
		FBolt& Bolt = Bolts[B];
		// The frame it comes in shows its first stroke, however long that frame was.
		const float BoltDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Bolt.Age, DeltaTime);
		Bolt.Age += Bolt.bSeen ? BoltDelta : FMath::Min(BoltDelta, 0.017f);
		const float First = static_cast<float>(Bolt.Strokes[0].X);
		const float Last = static_cast<float>(Bolt.Strokes.Last().X);
		if (!Bolt.bSeen && Bolt.Age >= First)
		{
			Bolt.Age = First;
			Bolt.bSeen = true;
		}
		const float Ends = Last + Bolt.Style.burnsOn;
		if (Bolt.Age > Ends + BoltCoolSeconds + 0.1f)
		{
			DropBolt(B);
			continue;
		}
		float Lit = BoltEnvelope(Bolt.Strokes, Bolt.Age, 0);
		if (Bolt.Age >= Last && Bolt.Age < Ends)
		{
			// One in three goes on burning a while, trembling.
			Lit = FMath::Max(Lit, 0.24f + 0.12f * FMath::PerlinNoise1D(Clock * 34.0f));
		}
		Lit *= Bolt.Bright;
		const bool bLeader = Bolt.Age < First;
		// A feeler flickers in the sky and lights nothing down here.
		if (Lit > LitNow && Bolt.Reaches >= 1.0f)
		{
			LitNow = Lit;
			LitAt = Bolt.At;
		}
		Stats.LitFrames += Lit > 0.05f ? 1 : 0;
		UProceduralMeshComponent* Mesh = Bolt.Mesh.Get();
		UMaterialInstanceDynamic* Material = Bolt.Material.Get();
		if (!Mesh || !Material)
		{
			continue;
		}
		TArray<const FStrand*> Strands;
		TArray<FVector2D> WideAndBright;
		for (const FStrand& Strand : Bolt.Strands)
		{
			Strands.Add(&Strand);
			WideAndBright.Emplace(BoltHalfWideCm * Bolt.Style.wide, 1.0);
		}
		Build(*Mesh, Strands, WideAndBright, Bolt.At, Bolt.Reaches * (bLeader ? Bolt.Age / First : 1.0f));
		const TArray<FVector2D> Once = {Bolt.Strokes[0]};
		Material->SetScalarParameterValue(TEXT("Lit"), bLeader ? 0.05f * Bolt.Bright : Lit);
		Material->SetScalarParameterValue(TEXT("Branch"), (bLeader ? 0.05f : BoltEnvelope(Once, Bolt.Age, 0) * 0.8f) * Bolt.Bright);
		Material->SetScalarParameterValue(TEXT("Hue"), Bolt.Style.hue);
		Material->SetScalarParameterValue(TEXT("Cool"), FMath::Clamp(1.0f - (Bolt.Age - Ends) / BoltCoolSeconds, 0.0f, 1.0f) * (bLeader || Bolt.Reaches < 1.0f ? 0.0f : 1.0f));
		Material->SetScalarParameterValue(TEXT("Clock"), Clock);
	}

	// The light of it, by what the eye is set for: blinding by night as by day, white all over in neither.
	if (NearLight && HighLight)
	{
		const bool bOn = LitNow > 0.004f && GLightningFlash.GetValueOnGameThread() > 0.0f;
		if (bOn)
		{
			const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
			const float Exposure = Sky ? Sky->GetExposure() : 14.0f;
			const float Lux = 1.2f * UE_PI * FMath::Pow(2.0f, Exposure + BoltFlashStops) * LitNow * GLightningFlash.GetValueOnGameThread();
			NearLight->SetWorldLocation(LitAt + FVector(0.0, 0.0, 420.0));
			NearLight->SetIntensity(Lux * 100.0f);  // candela: that many lux at 10 m
			HighLight->SetWorldLocation(LitAt + FVector(0.0, 0.0, 5500.0));
			HighLight->SetIntensity(Lux * 900.0f);
		}
		if (NearLight->IsVisible() != bOn)
		{
			NearLight->SetVisibility(bOn);
			HighLight->SetVisibility(bOn);
		}
	}

	ForgetCalls();
	DrawCharged(DeltaTime);
	FindChains();
	DrawChains(DeltaTime);
	for (auto It = HandLights.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen + 1 < GFrameCounter)
		{
			if (UPointLightComponent* Light = It.Value().Light.Get())
			{
				Light->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}

	// The small arcs asked for since the last frame, all in one mesh.
	if (!Arcs.IsEmpty() && IsReady() && EnsureScene())
	{
		if (!ArcMesh)
		{
			ArcMesh = MakeMesh(ArcMaterial, BoltMaterial);
			ArcMaterial->SetScalarParameterValue(TEXT("Lit"), 1.0f);
			ArcMaterial->SetScalarParameterValue(TEXT("Cool"), 0.0f);
		}
		TArray<const FStrand*> Strands;
		TArray<FVector2D> WideAndBright;
		for (const FArc& Arc : Arcs)
		{
			Strands.Add(&Arc.Strand);
			WideAndBright.Emplace(Arc.WideCm, Arc.Bright);
		}
		Build(*ArcMesh, Strands, WideAndBright, Arcs[0].Strand.Points[0], 2.0f);
		ArcMesh->SetVisibility(true);
		ArcMaterial->SetScalarParameterValue(TEXT("Clock"), Clock);
		bArcsUp = true;
		Stats.ArcFrames += Arcs.Num();
	}
	else if (bArcsUp && ArcMesh)
	{
		ArcMesh->SetVisibility(false);
		bArcsUp = false;
	}
	Arcs.Reset();
}

// ---- Chain lightning ----------------------------------------------------------------------------

bool ULightningBoltSubsystem::MiddleOf(colony::Entity Thing, FVector& Out) const
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Pawn = Thing != colony::kNoEntity && Pawns ? Pawns->FindPawn(Thing) : nullptr;
	if (const USkeletalMeshComponent* Mesh = Pawn ? Pawn->GetMakeHumanMesh() : nullptr; Mesh && Mesh->GetBoneIndex(TEXT("spine_03")) != INDEX_NONE)
	{
		Out = Mesh->GetSocketLocation(TEXT("spine_03"));
		return true;
	}
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	const AActor* Actor = Pawn ? static_cast<const AActor*>(Pawn) : Thing != colony::kNoEntity && Animals ? static_cast<const AActor*>(Animals->FindAnimal(Thing)) : nullptr;
	if (!Actor)
	{
		return false;
	}
	Out = Actor->GetActorLocation();
	return true;
}

void ULightningBoltSubsystem::LimbsOf(colony::Entity Thing, const FVector& Origin, std::vector<colony::LeapLimb>& Out) const
{
	const auto Add = [&Origin, &Out](const FVector& From, const FVector& To, float ThickCm)
	{
		const FVector A = (From - Origin) / 100.0;
		const FVector B = (To - Origin) / 100.0;
		colony::LeapLimb Limb;
		Limb.ax = static_cast<float>(A.X);
		Limb.ay = static_cast<float>(A.Y);
		Limb.az = static_cast<float>(A.Z);
		Limb.bx = static_cast<float>(B.X);
		Limb.by = static_cast<float>(B.Y);
		Limb.bz = static_cast<float>(B.Z);
		Limb.radius = ThickCm * 0.01f;
		Out.push_back(Limb);
	};
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Pawn = Pawns ? Pawns->FindPawn(Thing) : nullptr;
	if (const USkeletalMeshComponent* Mesh = Pawn ? Pawn->GetMakeHumanMesh() : nullptr)
	{
		for (const FChainLimb& Limb : ChainLimbs)
		{
			if (Mesh->GetBoneIndex(Limb.A) != INDEX_NONE && Mesh->GetBoneIndex(Limb.B) != INDEX_NONE)
			{
				Add(Mesh->GetSocketLocation(Limb.A), Mesh->GetSocketLocation(Limb.B), Limb.ThickCm * Pawn->GetBodyScale());
			}
		}
	}
	if (!Out.empty())
	{
		return;
	}
	// Anything else is one rod along the longest way through it.
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	const AActor* Actor = Pawn ? static_cast<const AActor*>(Pawn) : Animals ? static_cast<const AActor*>(Animals->FindAnimal(Thing)) : nullptr;
	const USkeletalMeshComponent* Shape = Actor ? Actor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Shape)
	{
		return;
	}
	const FBoxSphereBounds Bounds = Shape->Bounds;
	const FVector Half = Bounds.BoxExtent * 0.6;
	const bool bTall = Half.Z > FMath::Max(Half.X, Half.Y);
	const FVector Along = bTall ? FVector(0.0, 0.0, Half.Z) : Actor->GetActorForwardVector() * FMath::Max(Half.X, Half.Y);
	Add(Bounds.Origin - Along, Bounds.Origin + Along, FMath::Clamp(static_cast<float>(bTall ? FMath::Min(Half.X, Half.Y) : FMath::Min(Half.Z, FMath::Min(Half.X, Half.Y))), 8.0f, 90.0f));
}

void ULightningBoltSubsystem::LightHands(uint32 Key, const FVector& At, float Bright)
{
	if (!EnsureScene())
	{
		return;
	}
	FHandLight& Hand = HandLights.FindOrAdd(Key);
	Hand.Seen = GFrameCounter;
	UPointLightComponent* Light = Hand.Light.Get();
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(0.70f, 0.79f, 1.0f));
		Light->SetAttenuationRadius(900.0f);
		Light->SetSourceRadius(7.0f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Hand.Light = Light;
	}
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float Lux = 1.2f * UE_PI * FMath::Pow(2.0f, (Sky ? Sky->GetExposure() : 14.0f) - 0.6f) * GLightningFlash.GetValueOnGameThread();
	Light->SetWorldLocation(At);
	Light->SetIntensity(Lux * FMath::Clamp(Bright, 0.0f, 1.0f));  // candela: that many lux a metre off
}

void ULightningBoltSubsystem::DropChain(int32 Index)
{
	for (const FHop& Hop : Chains[Index].Hops)
	{
		if (UProceduralMeshComponent* Mesh = Hop.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
		if (UPointLightComponent* Light = Hop.Light.Get())
		{
			Light->DestroyComponent();
		}
		Owned.Remove(Hop.Material.Get());
	}
	Chains.RemoveAt(Index);
}

void ULightningBoltSubsystem::FindChains()
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	if (Source->GetSimGeneration() != ChainGeneration)
	{
		ChainGeneration = Source->GetSimGeneration();
		LastChain = 0;
		while (!Chains.IsEmpty())
		{
			DropChain(Chains.Num() - 1);
		}
	}
	for (const colony::ChainView& View : Source->GetCurrentSnapshot().chains)
	{
		if (View.id <= LastChain || View.points.size() < 2)
		{
			continue;
		}
		LastChain = View.id;
		if (!EnsureScene())
		{
			return;
		}
		const FVector Origin = Source->GetWorldOrigin();
		FChain& Chain = Chains.AddDefaulted_GetRef();
		for (size_t I = 1; I < View.points.size(); ++I)
		{
			const colony::ChainView::Point& From = View.points[I - 1];
			const colony::ChainView::Point& To = View.points[I];
			const int32 Nth = static_cast<int32>(I) - 1;
			FHop& Hop = Chain.Hops.AddDefaulted_GetRef();
			Hop.From = From.thing;
			Hop.To = To.thing;
			Hop.bHand = I == 1;
			Hop.A = Origin + FVector(From.x, From.y, From.z) * 100.0;
			Hop.B = Origin + FVector(To.x, To.y, To.z) * 100.0;
			FVector Middle;
			Hop.OnB = MiddleOf(Hop.To, Middle) ? (Hop.B - Middle).GetClampedToMaxSize(60.0) : FVector::ZeroVector;
			Hop.Seed = static_cast<uint64>(View.id) * 1000003ull + static_cast<uint64>(Source->GetSim()->seed()) * 31ull + static_cast<uint64>(Nth) * 37ull;
			Hop.Begins = static_cast<float>(Nth) * ChainApart;
			Hop.Strong = FMath::Pow(ChainWeaker, static_cast<float>(Nth));
			Hop.HalfWideCm = ChainHalfWideCm * FMath::Pow(Hop.Strong, ChainThinner);
			if (IsReady())
			{
				TObjectPtr<UMaterialInstanceDynamic> Material;
				Hop.Mesh = MakeMesh(Material, BoltMaterial);
				Hop.Material = Material;
				Owned.Add(Material);
				Material->SetScalarParameterValue(TEXT("Hue"), static_cast<float>(Hop.Seed % 7ull) / 7.0f);
			}
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(0.0f);
			Light->SetLightColor(FLinearColor(0.70f, 0.79f, 1.0f));
			Light->SetAttenuationRadius(1700.0f);
			Light->SetSourceRadius(9.0f);
			Light->SetCastShadows(Nth == 0);  // the first is the brightest: its shadows are enough
			Light->SetupAttachment(Holder->GetRootComponent());
			Light->RegisterComponent();
			Hop.Light = Light;
			++Stats.ChainHops;
		}
		++Stats.Chains;
	}
}

void ULightningBoltSubsystem::DrawChains(float DeltaTime)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Chains.IsEmpty() || !Source || !Source->GetSim())
	{
		return;
	}
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float Lux = 1.2f * UE_PI * FMath::Pow(2.0f, (Sky ? Sky->GetExposure() : 14.0f) + ChainFlashStops) * GLightningFlash.GetValueOnGameThread();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	for (int32 C = Chains.Num() - 1; C >= 0; --C)
	{
		FChain& Chain = Chains[C];
		// Its first frame shows it at its brightest, however long that frame was.
		Chain.Age = Chain.Age < 0.0f ? 0.0f : Chain.Age + Delta;
		bool bOver = true;
		FVector Last = FVector::ZeroVector;
		for (int32 H = 0; H < Chain.Hops.Num(); ++H)
		{
			FHop& Hop = Chain.Hops[H];
			// Every leap is there in the first frame too: at a low frame rate a later one must not come after the first has gone.
			const float Age = Chain.Age <= 0.0f ? 0.0f : FMath::Max(0.0f, Chain.Age - Hop.Begins);
			// The ends stay on the hand and on the bodies.
			FVector A = H == 0 ? Hop.A : Last;
			if (Hop.bHand)
			{
				const ASimPawnActor* Caster = Pawns && Hop.From != colony::kNoEntity ? Pawns->FindPawn(Hop.From) : nullptr;
				const USkeletalMeshComponent* Mesh = Caster ? Caster->GetMakeHumanMesh() : nullptr;
				if (Mesh && Mesh->GetBoneIndex(TEXT("middle_01_r")) != INDEX_NONE)
				{
					A = Mesh->GetSocketLocation(TEXT("middle_01_r"));
				}
				else if (Mesh && Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
				{
					A = Mesh->GetSocketLocation(TEXT("hand_r"));
				}
			}
			FVector Middle;
			const FVector B = MiddleOf(Hop.To, Middle) ? Middle + Hop.OnB : Hop.B;
			Last = B;
			const colony::LeapBeat Beat = colony::leapBeat(Hop.Seed, Age);
			bOver = bOver && Beat.stroke < 0 && Age > ChainSmokeSeconds;
			UProceduralMeshComponent* Mesh = Hop.Mesh.Get();
			UMaterialInstanceDynamic* Material = Hop.Material.Get();
			if (Mesh && Material)
			{
				if (Beat.stroke >= 0)
				{
					const FVector Off = (B - A) / 100.0;
					TArray<FStrand> Strands;
					for (const colony::BoltStrand& Strand : colony::lightningLeap(Hop.Seed, Beat.stroke, 0.0f, 0.0f, 0.0f, static_cast<float>(Off.X), static_cast<float>(Off.Y), static_cast<float>(Off.Z), Hop.Strong))
					{
						// Those that run beside the channel light up with every stroke, as it does; the branches mostly with the first.
						FStrand& Own = Strands.Add_GetRef(FromSim(Strand, A));
						Own.Depth = Strand.depth == 2 ? 2 : 0;
					}
					TArray<const FStrand*> Each;
					TArray<FVector2D> WideAndBright;
					for (const FStrand& Strand : Strands)
					{
						Each.Add(&Strand);
						WideAndBright.Emplace(Hop.HalfWideCm, 0.35 + 0.65 * static_cast<double>(Hop.Strong));
					}
					Build(*Mesh, Each, WideAndBright, A, 2.0f);
					Material->SetScalarParameterValue(TEXT("Lit"), Beat.lit);
					Material->SetScalarParameterValue(TEXT("Branch"), Beat.side);
					Material->SetScalarParameterValue(TEXT("Cool"), Beat.cool);
					Material->SetScalarParameterValue(TEXT("Clock"), Clock);
					Stats.ChainFrames += Beat.lit > 0.05f ? 1 : 0;
				}
				Mesh->SetVisibility(Beat.stroke >= 0);
			}
			if (UPointLightComponent* Light = Hop.Light.Get())
			{
				const bool bOn = Beat.lit > 0.01f && Lux > 0.0f;
				Light->SetVisibility(bOn);
				if (bOn)
				{
					// A good step off the body on the side it came from: that side is lit and the other stays dark, so they keep their shape.
					const double Off = FMath::Min(115.0, FVector::Dist(A, B) * 0.45);
					Light->SetWorldLocation(B + (A - B).GetSafeNormal() * Off + FVector(0.0, 0.0, 22.0));
					Light->SetIntensity(Lux * 4.0f * Beat.lit * Hop.Strong);  // candela: that many lux at 2 m
				}
			}
			if (!Hop.bLanded && Blast)
			{
				Hop.bLanded = true;
				Blast->AddHazeRing(B, 14.0f, 190.0f * Hop.Strong + 60.0f, 0.22f, 0.45f * Hop.Strong);
				Blast->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, B, 95.0f * (0.6f + 0.4f * Hop.Strong), 0.45f, FLinearColor(1.0f, 0.87f, 0.70f), 1.8f);
			}
			if (Hop.To == colony::kNoEntity || Beat.stroke == 0)
			{
				continue;
			}
			// What it leaves on them: arcs that crawl from limb to limb, and a little smoke off their clothes.
			if (Age < colony::kLeapArcSeconds)
			{
				std::vector<colony::LeapLimb> Limbs;
				LimbsOf(Hop.To, B, Limbs);
				for (const colony::LeapArc& Arc : colony::leapArcs(Hop.Seed, Age, Hop.Strong, Limbs))
				{
					DrawArc(B + FVector(Arc.ax, Arc.ay, Arc.az) * 100.0, B + FVector(Arc.bx, Arc.by, Arc.bz) * 100.0, Arc.wide * 100.0f, Arc.bright, 0.26f, Arc.seed);
					++Stats.BodyArcs;
				}
			}
			if (Blast && Age < ChainSmokeSeconds && Delta > 0.0f)
			{
				Hop.SmokeDue += Delta * 13.0f * Hop.Strong * (1.0f - Age / ChainSmokeSeconds);
				if (Hop.SmokeDue >= 1.0f)
				{
					Hop.SmokeDue = FMath::Fmod(Hop.SmokeDue, 1.0f);
					Blast->AddEntrySmoke(B + Random.VRand() * 17.0, FVector(Random.FRandRange(-9.0f, 9.0f), Random.FRandRange(-9.0f, 9.0f), Random.FRandRange(28.0f, 60.0f)), 5.0f, Random.FRandRange(26.0f, 48.0f),
						Random.FRandRange(0.9f, 1.7f), 0.22f, FLinearColor(0.42f, 0.43f, 0.45f), 0.0f);
				}
			}
		}
		if (bOver)
		{
			DropChain(C);
		}
	}
}

void ULightningBoltSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::LightningStrike || !Source || !Source->GetSim())
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	const uint32 Seed = HashCombine(GetTypeHash(Source->GetSteps()), GetTypeHash(FMath::RoundToInt32(Event.x * 16.0f) * 4099 + FMath::RoundToInt32(Event.y * 16.0f)));
	// A dome takes it before it gets to the ground: no arcs over the earth, only over the field (drawn by the blow it is dealt).
	Strike(At, Event.message == "dome" ? 0.0f : FMath::Clamp(Event.amount, 1.0f, 4.0f) * 100.0f, Seed);
}
