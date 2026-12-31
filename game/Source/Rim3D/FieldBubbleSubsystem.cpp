#include "FieldBubbleSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "FieldBubbleShared.h"
#include "SimSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogFieldBubble, Log, All);

static TAutoConsoleVariable<float> GFieldBubbleFar(TEXT("FieldBubble.Far"), 130.0f,
	TEXT("Metres: a force field bubble of 1 m radius farther off than this isn't drawn; bigger ones are seen from farther."));
static TAutoConsoleVariable<float> GFieldBubbleGain(TEXT("FieldBubble.Gain"), 1.0f, TEXT("How bright force field bubbles are, times the ordinary."));

TStatId UFieldBubbleSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldBubbleSubsystem, STATGROUP_Tickables);
}

void UFieldBubbleSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* const Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UFieldBubbleSubsystem::OnSimEvent);
	}
}

void UFieldBubbleSubsystem::Deinitialize()
{
	if (USimSubsystem* const Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Bubbles.Reset();
	Spare.Reset();
	Holder = nullptr;
	Super::Deinitialize();
}

bool UFieldBubbleSubsystem::LoadArt()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Material = LoadObject<UMaterialInterface>(nullptr, FieldBubbleShared::MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Mesh = LoadObject<UStaticMesh>(nullptr, FieldBubbleShared::MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material || !Mesh)
		{
			UE_LOG(LogFieldBubble, Warning, TEXT("Force fields are not drawn: run the art step belt-art"));
		}
	}
	return Material && Mesh;
}

uint64 UFieldBubbleSubsystem::KeyOf(colony::Entity Owner, bool bWall) const
{
	const USimSubsystem* const Bridge = BridgeSource.Get();
	const uint64 Tile = Bridge ? static_cast<uint32>(Bridge->GetViewedTile()) : 0;
	return (bWall ? 1ull << 63 : 0ull) | (Tile << 32) | static_cast<uint32>(Owner);
}

void UFieldBubbleSubsystem::Hold(colony::Entity Owner, const FVector& Centre, float RadiusM, bool bUp, float Fill, const FLinearColor& Tint)
{
	if (RadiusM <= 0.0f)
	{
		return;
	}
	FBubble& Bubble = Bubbles.FindOrAdd(KeyOf(Owner));
	Bubble.Centre = Centre;
	Bubble.RadiusM = RadiusM;
	Bubble.bUp = bUp;
	Bubble.Fill = Fill;
	Bubble.Tint = Tint;
	Bubble.HeldFrame = GFrameCounter;
}

void UFieldBubbleSubsystem::HoldWall(colony::Entity Owner, const FVector& Centre, float RadiusM, bool bUp, float Fill, const FLinearColor& Tint, const FVector& Way,
	float ArcDegrees)
{
	if (RadiusM <= 0.0f)
	{
		return;
	}
	FBubble& Bubble = Bubbles.FindOrAdd(KeyOf(Owner, true));
	if (bUp && !Bubble.bUp)
	{
		++Bubble.Raises;
		Bubble.UpAge = 0.0f;
		Bubble.BrokeAge = FieldBubbleShared::Never;
		Bubble.On = 1.0f;
	}
	Bubble.Centre = Centre;
	Bubble.RadiusM = RadiusM;
	Bubble.bUp = bUp;
	Bubble.Fill = Fill;
	Bubble.Tint = Tint;
	const FVector Ahead = Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	Bubble.Front = FLinearColor(static_cast<float>(Ahead.X), static_cast<float>(Ahead.Y), static_cast<float>(Ahead.Z), FMath::Cos(FMath::DegreesToRadians(ArcDegrees)));
	Bubble.HeldFrame = GFrameCounter;
}

void UFieldBubbleSubsystem::Strike(FBubble& Bubble, const FVector& World)
{
	const FVector3f Way(static_cast<FVector3f>((World - Bubble.Centre).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)));
	const FVector4f& Last = Bubble.Struck[0];
	// The same hit told twice (the shot's end and the field's own event).
	if (Last.W < 0.05f && (FVector3f(Last.X, Last.Y, Last.Z) | Way) > 0.98f)
	{
		return;
	}
	for (int32 I = FieldBubbleShared::Hits - 1; I > 0; --I)
	{
		Bubble.Struck[I] = Bubble.Struck[I - 1];
	}
	Bubble.Struck[0] = FVector4f(Way, 0.0f);
	++Bubble.Hits;
}

void UFieldBubbleSubsystem::StrikeAt(const FVector& World)
{
	FBubble* Best = nullptr;
	double Nearest = 0.0;
	for (TPair<uint64, FBubble>& Pair : Bubbles)
	{
		FBubble& Bubble = Pair.Value;
		const double Over = FVector::Dist(World, Bubble.Centre) - Bubble.RadiusM * 100.0;
		if (Bubble.bUp && Over < 30.0 && (!Best || FMath::Abs(Over) < Nearest))
		{
			Best = &Bubble;
			Nearest = FMath::Abs(Over);
		}
	}
	if (Best)
	{
		Strike(*Best, World);
	}
}

void UFieldBubbleSubsystem::OnSimEvent(const colony::Event& Event)
{
	const bool bWall = Event.type == colony::EventType::Martial;
	const bool bBurst = bWall && Event.message == "burst";
	const bool bHit = Event.type == colony::EventType::BeltBlocked || Event.type == colony::EventType::DomeBlocked || bBurst || (bWall && Event.message == "guarded");
	const bool bBroke = Event.type == colony::EventType::BeltBroken || Event.type == colony::EventType::DomeBroken || bBurst;
	const bool bRaised = Event.type == colony::EventType::BeltRaised || Event.type == colony::EventType::DomeRestored;
	const USimSubsystem* const Bridge = BridgeSource.Get();
	if ((!bHit && !bBroke && !bRaised) || !Bridge || !Bridge->IsEventOfViewedMap())
	{
		return;
	}
	FBubble* const Bubble = Bubbles.Find(KeyOf(Event.thing, bWall));
	if (!Bubble)
	{
		return;
	}
	if (bHit)
	{
		Strike(*Bubble, Bridge->GetWorldOrigin() + FVector(Event.x * 100.0, Event.y * 100.0, Event.z * 100.0));
	}
	if (bBroke)
	{
		++Bubble->Breaks;
		Bubble->BrokeAge = 0.0f;
		Bubble->UpAge = FieldBubbleShared::Never;
		Bubble->On = 0.0f;
	}
	else if (bRaised)
	{
		++Bubble->Raises;
		Bubble->UpAge = 0.0f;
		Bubble->BrokeAge = FieldBubbleShared::Never;
		Bubble->On = 1.0f;
	}
}

void UFieldBubbleSubsystem::LetGo(FBubble& Bubble)
{
	if (UStaticMeshComponent* const Ball = Bubble.Ball.Get())
	{
		Ball->SetVisibility(false);
		Spare.Add(Ball);
	}
	Bubble.Ball.Reset();
	Bubble.Glow.Reset();
}

void UFieldBubbleSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Bubbles.IsEmpty())
	{
		return;
	}
	const APlayerCameraManager* const Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	// A frozen frame must not swallow a flash.
	const float Step = FMath::Min(DeltaTime, 0.05f);
	for (auto It = Bubbles.CreateIterator(); It; ++It)
	{
		FBubble& Bubble = It.Value();
		// Its owner is drawn before or after this, in one frame or the next; what breaks as its owner falls still falls apart.
		const bool bHeld = Bubble.HeldFrame + 2 >= GFrameCounter;
		if (!bHeld && Bubble.BrokeAge >= FieldBubbleShared::BreakSeconds)
		{
			LetGo(Bubble);
			It.RemoveCurrent();
			continue;
		}
		const bool bUp = bHeld && Bubble.bUp;
		Bubble.On = FMath::FInterpConstantTo(Bubble.On, bUp ? 1.0f : 0.0f, Step, 4.0f);
		if (Bubble.On <= 0.0f && Bubble.BrokeAge >= FieldBubbleShared::BreakSeconds)
		{
			LetGo(Bubble);
		}
		else
		{
			Draw(Bubble, It.Key(), Eye);
		}
		// Older after it was drawn: the first frame of a hit is its brightest.
		for (FVector4f& Hit : Bubble.Struck)
		{
			Hit.W = FMath::Min(Hit.W + Step, FieldBubbleShared::Never);
		}
		Bubble.UpAge = FMath::Min(Bubble.UpAge + Step, FieldBubbleShared::Never);
		Bubble.BrokeAge = FMath::Min(Bubble.BrokeAge + Step, FieldBubbleShared::Never);
	}
}

void UFieldBubbleSubsystem::Draw(FBubble& Bubble, uint64 Key, const FVector& Eye)
{
	const double Far = GFieldBubbleFar.GetValueOnGameThread() * 100.0 * FMath::Max(1.0f, Bubble.RadiusM);
	if (FVector::DistSquared(Eye, Bubble.Centre) > Far * Far || !LoadArt())
	{
		LetGo(Bubble);
		return;
	}
	UStaticMeshComponent* Ball = Bubble.Ball.Get();
	if (!Ball)
	{
		if (!Holder)
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
			if (!Holder)
			{
				return;
			}
			USceneComponent* const Root = NewObject<USceneComponent>(Holder, TEXT("FieldBubbleRoot"));
			Holder->SetRootComponent(Root);
			Root->RegisterComponent();
		}
		while (!Ball && !Spare.IsEmpty())
		{
			Ball = Spare.Pop();
		}
		if (!Ball)
		{
			Ball = NewObject<UStaticMeshComponent>(Holder);
			Ball->SetStaticMesh(Mesh);
			Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ball->SetCanEverAffectNavigation(false);
			Ball->SetCastShadow(false);
			Ball->bReceivesDecals = false;
			Ball->bAffectDistanceFieldLighting = false;
			Ball->bAffectDynamicIndirectLighting = false;
			Ball->SetupAttachment(Holder->GetRootComponent());
			Ball->RegisterComponent();
			Ball->SetMaterial(0, UMaterialInstanceDynamic::Create(Material, Ball));  // the component keeps it
		}
		Bubble.Ball = Ball;
		Bubble.Glow = Cast<UMaterialInstanceDynamic>(Ball->GetMaterial(0));
	}
	UMaterialInstanceDynamic* const Glow = Bubble.Glow.Get();
	if (!Glow)
	{
		return;
	}
	Ball->SetWorldTransform(FTransform(FQuat::Identity, Bubble.Centre, FVector(Bubble.RadiusM)));
	for (int32 I = 0; I < FieldBubbleShared::Hits; ++I)
	{
		const FVector4f& Hit = Bubble.Struck[I];
		Glow->SetVectorParameterValue(FieldBubbleShared::HitNames[I], FLinearColor(Hit.X, Hit.Y, Hit.Z, Hit.W));
	}
	Glow->SetVectorParameterValue(FieldBubbleShared::Life, FLinearColor(Bubble.UpAge, Bubble.BrokeAge, Bubble.Fill, static_cast<float>(Key % 97)));
	Glow->SetVectorParameterValue(FieldBubbleShared::Tint, Bubble.Tint);
	Glow->SetVectorParameterValue(FieldBubbleShared::Front, Bubble.Front);
	Glow->SetScalarParameterValue(FieldBubbleShared::Radius, Bubble.RadiusM);
	Glow->SetScalarParameterValue(FieldBubbleShared::On, Bubble.On);
	Glow->SetScalarParameterValue(FieldBubbleShared::Gain, GFieldBubbleGain.GetValueOnGameThread());
	if (!Ball->IsVisible())
	{
		Ball->SetVisibility(true);
	}
}

bool UFieldBubbleSubsystem::GetStats(colony::Entity Owner, FStats& Out, bool bWall) const
{
	const FBubble* const Bubble = Bubbles.Find(KeyOf(Owner, bWall));
	if (!Bubble)
	{
		return false;
	}
	Out.bShown = Bubble->Ball.IsValid() && Bubble->Ball->IsVisible();
	Out.RadiusM = Bubble->RadiusM;
	Out.Centre = Bubble->Centre;
	Out.Hits = Bubble->Hits;
	Out.Breaks = Bubble->Breaks;
	Out.Raises = Bubble->Raises;
	return true;
}

int32 UFieldBubbleSubsystem::CountShown() const
{
	int32 Shown = 0;
	for (const TPair<uint64, FBubble>& Pair : Bubbles)
	{
		Shown += Pair.Value.Ball.IsValid() && Pair.Value.Ball->IsVisible() ? 1 : 0;
	}
	return Shown;
}
