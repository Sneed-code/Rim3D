// Smoke test `clusters` (docs/design/mech-clusters.md): a Remnant cluster comes out of the sky, hot from it, and strikes the ground
// piece by piece; then it stands, asleep. Pictures of the fall and of the cluster. It waits on the sim's steps, not on frames.
#include "SmokeTest.h"

#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SkyFallSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	const FVector ClustersSmokeOrigin(-2700000.0, 2400000.0, 0.0);
}

void USmokeTestSubsystem::BuildClustersPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Falls = [this]() { return GetWorld()->GetSubsystem<USkyFallSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	/** The view turned to where the cluster comes down, `Pitch` degrees up. */
	const auto Look = [=, this](double Pitch)
	{
		APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
		if (!PC || !Prot()->GetBody() || Bridge()->GetCurrentSnapshot().clusters.empty())
		{
			return;
		}
		const colony::ClusterView& Cluster = Bridge()->GetCurrentSnapshot().clusters.front();
		const FVector To = Bridge()->SimToWorld(Cluster.x, Cluster.y, 0) - Prot()->GetBody()->GetActorLocation();
		PC->SetControlRotation(FRotator(Pitch, To.Rotation().Yaw, 0.0));
	};

	AddPhase(TEXT("clusters_fall"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Falls() || !Prot())
		{
			Fail(TEXT("USimSubsystem, USkyFallSubsystem or UProtagonistSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(ClustersSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->Submit(colony::StartThreatCommand{"RemnantCluster", 3000.0f, -1});
		B->StepOnce();
		B->StepOnce();
		Prot()->EnterDirectMode();
		Look(18.0);
	}, 5.0f, 3.0f, [=, this]()
	{
		if (Bridge()->GetCurrentSnapshot().clusters.empty())
		{
			Fail(TEXT("clusters_fall: no cluster came"));
		}
		if (Falls()->GetHeated() <= 0)
		{
			Fail(TEXT("clusters_fall: nothing that fell was hot from the sky"));
		}
	});

	AddPhase(TEXT("clusters_stand"), [=, this]()
	{
		for (int32 I = 0; I < 900 && !Bridge()->GetCurrentSnapshot().skyFalls.empty(); ++I)
		{
			Bridge()->StepOnce();
		}
		Look(-4.0);
	}, 3.0f, 2.0f, [=, this]()
	{
		int32 Parts = 0;
		int32 Asleep = 0;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			Parts += View.clusterPart ? 1 : 0;
			Asleep += View.clusterAsleep ? 1 : 0;
		}
		UE_LOG(LogTemp, Display, TEXT("clusters_stand: %d parts, %d asleep, %d landings, %d heated, %d dome frames"), Parts, Asleep, Falls()->GetLandings(),
			Falls()->GetHeated(), Falls()->GetDomesDrawn());
		if (Parts == 0 || Falls()->GetLandings() == 0)
		{
			Fail(TEXT("clusters_stand: nothing stands where the cluster came down"));
		}
		if (Falls()->GetFalling() > 0)
		{
			Fail(TEXT("clusters_stand: pieces still hang in the sky"));
		}
	});
}
