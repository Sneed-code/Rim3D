#include "SpellGasSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SpellFxData.h"
#include "SpellGasShape.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

namespace
{
	TAutoConsoleVariable<float> GSpellGasSteps(
		TEXT("Spells.GasSteps"), 60.0f, TEXT("Steps the eye takes through a spell's fire (24 rough, 60 as made, 100 at most)."), ECVF_Default);

	TAutoConsoleVariable<float> GSpellCinders(
		TEXT("Spells.Cinders"), 1.0f, TEXT("How many glowing cinders a spell's fire throws out, times the usual (0 none)."), ECVF_Default);

	constexpr int32 GasMostCinders = 900;      // at once, whatever burns
	constexpr float GasShutter = 0.016f;       // seconds a cinder is drawn out over
	constexpr int32 GasMostBursts = 6;
	constexpr float GasBurstFades = 3.3f;      // seconds into a burst its smoke starts to thin out, so it doesn't hide a fight
	constexpr float GasBurstSeconds = 4.7f;
	constexpr float GasClapSeconds = 2.3f;     // the clap where lightning goes in
	constexpr float GasTailSeconds = 1.3f;     // a ball's tail after the ball
	constexpr float GasMostBend = 2.6f;        // metres of the simulation's a tail may bend: past that it ends
	const TCHAR* const GasCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
}

bool USpellGasSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USpellGasSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USpellGasSubsystem, STATGROUP_Tickables);
}

void USpellGasSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Bursts.Reset();
	Flights.Reset();
	Cinders.clear();
	Super::Deinitialize();
}

bool USpellGasSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, GasCubePath);
		BurstMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::BurstMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		FlightMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::FlightMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		CinderMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::CinderMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!BurstMaterial || !FlightMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): a fireball bursts as a molotov does"), SpellFxData::BurstMaterial);
		}
	}
	return Cube && BurstMaterial && FlightMaterial;
}

bool USpellGasSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (!IsReady())
	{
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SpellGasRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

bool USpellGasSubsystem::MakeCloud(FCloud& Cloud, UMaterialInterface* Material)
{
	if (!EnsureScene())
	{
		return false;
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
	UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Material, Mesh);
	Mesh->SetMaterial(0, Own);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetVisibility(false);  // until its first frame is set
	Mesh->RegisterComponent();
	Cloud.Mesh = Mesh;
	Cloud.Material = Own;
	return true;
}

void USpellGasSubsystem::Drop(FCloud& Cloud)
{
	if (UStaticMeshComponent* Mesh = Cloud.Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	if (UPointLightComponent* Light = Cloud.Light.Get())
	{
		Light->DestroyComponent();
	}
}

void USpellGasSubsystem::Burst(const FVector& Foot, float RadiusM, bool bElectric)
{
	if (Bursts.Num() >= GasMostBursts)
	{
		Drop(Bursts[0]);
		Bursts.RemoveAt(0);
	}
	FCloud Cloud;
	if (!MakeCloud(Cloud, BurstMaterial))
	{
		return;
	}
	Cloud.At = Foot;
	Cloud.Size = FMath::Clamp(RadiusM, 0.5f, 12.0f) / spellgas::BurstReach;
	Cloud.Turn = Random.FRandRange(0.0f, 360.0f);
	Cloud.Clock = Random.FRandRange(0.0f, 50.0f);
	Cloud.bElectric = bElectric;
	if (!bElectric)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(FLinearColor(1.0f, 0.52f, 0.19f));
		Light->SetAttenuationRadius(1200.0f + 700.0f * RadiusM);
		Light->SetSourceRadius(35.0f * RadiusM);
		Light->SetCastShadows(true);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Cloud.Light = Light;
	}
	// Cinders of burning stuff; where lightning goes in, crumbs of the ground it has melted.
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const int32 Room = GasMostCinders - static_cast<int32>(Cinders.size());
	const int32 Count = FMath::Min(Room, FMath::RoundToInt32(FMath::Clamp((bElectric ? 28.0f : 70.0f) * RadiusM, 30.0f, 420.0f) * GSpellCinders.GetValueOnGameThread()));
	if (Source && Count > 0)
	{
		const FVector From = (Foot - Source->GetWorldOrigin()) * 0.01;
		spellcinders::Fling(Cinders, static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z), RadiusM, Count, Luck);
		Stats.Cinders += Count;
	}
	Bursts.Add(MoveTemp(Cloud));
	++Stats.Bursts;
}

void USpellGasSubsystem::Fly(uint32 Key, const FVector& At, const FVector& Going, float BallCm, float Power, float FlownSeconds)
{
	FCloud* Cloud = Flights.Find(Key);
	if (!Cloud)
	{
		FCloud Fresh;
		if (!MakeCloud(Fresh, FlightMaterial))
		{
			return;
		}
		Fresh.Clock = static_cast<float>(Key % 7u) * 0.31f;
		Cloud = &Flights.Add(Key, MoveTemp(Fresh));
	}
	Cloud->At = At;
	Cloud->Going = Going;
	Cloud->Size = FMath::Max(BallCm * 0.0105f, 0.03f) / spellgas::FlightBall;
	Cloud->Power = Power;
	Cloud->Flown = FlownSeconds;
	Cloud->Seen = GFrameCounter;
}

void USpellGasSubsystem::SetFrame(UMaterialInstanceDynamic& Material, float Frame, int32 Frames, const FIntVector& Tiles, bool bRound)
{
	const int32 Now = FMath::Clamp(FMath::FloorToInt32(Frame), 0, Frames - 1);
	const int32 Next = bRound ? (Now + 1) % Frames : FMath::Min(Now + 1, Frames - 1);
	const auto Corner = [&Tiles](int32 Index)
	{
		return FLinearColor(static_cast<float>(Index % Tiles.X) / static_cast<float>(Tiles.X), static_cast<float>((Index / Tiles.X) % Tiles.Y) / static_cast<float>(Tiles.Y),
			static_cast<float>(Index / (Tiles.X * Tiles.Y)) / static_cast<float>(Tiles.Z), 0.0f);
	};
	Material.SetVectorParameterValue(TEXT("TileA"), Corner(Now));
	Material.SetVectorParameterValue(TEXT("TileB"), Corner(Next));
	Material.SetScalarParameterValue(TEXT("Mix"), FMath::Clamp(Frame - static_cast<float>(Now), 0.0f, 1.0f));
	Material.SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread(), 12.0f, 100.0f));
}

void USpellGasSubsystem::SetDaylight(UMaterialInstanceDynamic& Material, const FQuat& Box) const
{
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const UDirectionalLightComponent* Sun = Sky ? Sky->GetSun() : nullptr;
	FLinearColor Direct(0.0f, 0.0f, 0.0f);
	FVector ToSun = FVector::UpVector;
	const float White = 1.2f * FMath::Pow(2.0f, Sky ? Sky->GetExposure() : 9.0f);
	if (Sun && Sun->IsVisible())
	{
		// A white wall in that sun, as a share of what the screen shows as white.
		const float Share = FMath::Min(Sun->Intensity / UE_PI / FMath::Max(White, 0.0001f), 6.0f);
		Direct = Sun->GetLightColor() * Share;
		ToSun = -Sun->GetForwardVector();
	}
	const FLinearColor Around(0.030f + 0.17f * Direct.R, 0.034f + 0.20f * Direct.G, 0.042f + 0.27f * Direct.B);
	const FVector Local = Box.UnrotateVector(ToSun);
	Material.SetVectorParameterValue(TEXT("Sun"), FLinearColor(static_cast<float>(Local.X), static_cast<float>(Local.Y), static_cast<float>(Local.Z)));
	Material.SetVectorParameterValue(TEXT("SunLight"), Direct);
	Material.SetVectorParameterValue(TEXT("SkyLight"), Around);
}

void USpellGasSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Source || (Bursts.IsEmpty() && Flights.IsEmpty() && Cinders.empty() && !bCindersUp))
	{
		return;
	}
	const float Delta = Source->GetSpeed() == 0 ? 0.0f : DeltaTime;
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	// By day the eye is set higher and the light still shows close by.
	const float Day = FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
	Veils.clear();
	for (int32 I = Bursts.Num() - 1; I >= 0; --I)
	{
		FCloud& Cloud = Bursts[I];
		UStaticMeshComponent* Mesh = Cloud.Mesh.Get();
		UMaterialInstanceDynamic* Material = Cloud.Material.Get();
		// Twice as big rises only so much slower: a small one is over sooner.
		const float Pace = 1.0f / FMath::Sqrt(FMath::Max(Cloud.Size, 0.05f));
		const bool bFirst = Cloud.Age == 0.0f;
		const float Lasts = Cloud.bElectric ? GasClapSeconds : GasBurstSeconds;
		if (!Mesh || !Material || Cloud.Age * (Cloud.bElectric ? 1.0f : Pace) > Lasts)
		{
			Drop(Cloud);
			Bursts.RemoveAt(I);
			continue;
		}
		// Whatever the frame rate, its first moment is on the screen.
		Cloud.Age += bFirst ? FMath::Max(FMath::Min(Delta, 0.03f), 0.001f) : Delta;
		Cloud.Clock += Delta;
		const float T = Cloud.bElectric ? 0.42f + Cloud.Age * 0.9f : Cloud.Age * Pace;
		const float Half = spellgas::BurstHalf(T);
		const float Tall = spellgas::BurstTall(T);
		const FQuat Box(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Cloud.Turn)));
		Mesh->SetWorldTransform(FTransform(Box, Cloud.At + FVector(0.0, 0.0, 50.0 * static_cast<double>(Tall * Cloud.Size)),
			FVector(2.0 * static_cast<double>(Half), 2.0 * static_cast<double>(Half), static_cast<double>(Tall)) * static_cast<double>(Cloud.Size)));
		SetFrame(*Material, spellgas::BurstFrame(T), spellgas::BurstFrames, FIntVector(spellgas::BurstTiles.X, spellgas::BurstTiles.Y, spellgas::BurstTiles.Z), false);
		SetDaylight(*Material, Box);
		Material->SetVectorParameterValue(TEXT("Box"), FLinearColor(Half, Half, Tall));
		Material->SetScalarParameterValue(TEXT("Clock"), FMath::Fmod(Cloud.Clock, 600.0f));
		Material->SetScalarParameterValue(TEXT("Ground"), 1.0f);
		Material->SetScalarParameterValue(TEXT("Sooty"), Cloud.bElectric ? 0.0f : spellgas::BurstSooty(T));
		if (!Cloud.bElectric && T < GasBurstFades)
		{
			// Its cinders are hidden by it as anything behind it is.
			const FVector Foot = (Cloud.At - Source->GetWorldOrigin()) * 0.01;
			Veils.push_back({static_cast<float>(Foot.X), static_cast<float>(Foot.Y), static_cast<float>(Foot.Z) + 0.45f * Tall * Cloud.Size,
				0.70f * Half * Cloud.Size, 0.42f * Tall * Cloud.Size});
		}
		if (Cloud.bElectric)
		{
			// Plasma is gone in a blink; what it leaves is steam and dust, pale.
			Material->SetScalarParameterValue(TEXT("Electric"), 1.0f);
			Material->SetScalarParameterValue(TEXT("Hot"), 1.9f * FMath::Exp(-Cloud.Age * 4.5f));
			Material->SetScalarParameterValue(TEXT("Bright"), 16.0f);
			Material->SetVectorParameterValue(TEXT("Smoke"), FLinearColor(0.40f, 0.39f, 0.37f));
			Material->SetScalarParameterValue(TEXT("Fade"), 0.75f * FMath::Square(FMath::Clamp(1.0f - Cloud.Age / GasClapSeconds, 0.0f, 1.0f)) + 0.25f * FMath::Clamp(1.0f - Cloud.Age * 5.0f, 0.0f, 1.0f));
		}
		else
		{
			Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(GasBurstFades, GasBurstSeconds, T));
		}
		Mesh->SetVisibility(true);
		++Stats.BurstFrames;
		if (UPointLightComponent* Light = Cloud.Light.Get())
		{
			// As bright as that much flame, gone with it; higher as the ball rises.
			const float Reach = Cloud.Size * spellgas::BurstReach * 100.0f;
			const float Flame = (1.0f - FMath::SmoothStep(0.5f, 2.9f, T)) * (0.65f + 1.5f * FMath::Exp(-T * 5.0f));
			const float Flicker = 1.0f + 0.13f * FMath::PerlinNoise1D(Cloud.Clock * 13.0f);
			Light->SetWorldLocation(Cloud.At + FVector(0.0, 0.0, static_cast<double>(Cloud.Size) * (90.0 + 260.0 * static_cast<double>(FMath::Min(T, 2.3f)))));
			Light->SetIntensity(0.34f * Reach * Reach * Flame * Flicker * Day);
			Light->SetVisibility(Flame > 0.001f);
		}
	}
	for (auto It = Flights.CreateIterator(); It; ++It)
	{
		FCloud& Cloud = It.Value();
		UStaticMeshComponent* Mesh = Cloud.Mesh.Get();
		UMaterialInstanceDynamic* Material = Cloud.Material.Get();
		const bool bFlies = Cloud.Seen + 1 >= GFrameCounter;
		Cloud.Gone = bFlies ? 0.0f : Cloud.Gone + Delta;
		if (!Mesh || !Material || Cloud.Gone > GasTailSeconds)
		{
			Drop(Cloud);
			It.RemoveCurrent();
			continue;
		}
		Cloud.Clock += Delta * (bFlies ? 1.0f : 0.35f);
		const float Speed = FMath::Max(static_cast<float>(Cloud.Going.Size()) * 0.01f, 4.0f);
		const FVector Ahead = Cloud.Going.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		// The tail lies along the way it came: straight behind, and lower by the square of how far behind, as it fell all the while.
		const FVector Down = FVector::DownVector - Ahead * FVector::DotProduct(FVector::DownVector, Ahead);
		const float Falls = static_cast<float>(Down.Size());
		const FQuat Box = Falls > 0.02f ? FRotationMatrix::MakeFromZX(Ahead, Down / static_cast<double>(Falls)).ToQuat() : FRotationMatrix::MakeFromZ(Ahead).ToQuat();
		const float Bend = Falls > 0.02f ? 0.5f * 9.81f * Falls * Cloud.Size / FMath::Square(Speed) : 0.0f;
		const float Tall = spellgas::FlightTall;
		const float Head = Tall - spellgas::FlightAhead;
		const float Reach = FMath::Min3(Head, 0.75f * Cloud.Flown * Speed / Cloud.Size + 0.8f, Bend > 0.0001f ? FMath::Sqrt(GasMostBend / Bend) : Head);
		const float Thins = Cloud.Gone / GasTailSeconds;
		const float Half = spellgas::FlightHalf * (1.0f + 0.45f * Thins);
		const float BoxHalf = Half + Bend * Reach * Reach;
		Mesh->SetWorldTransform(FTransform(Box, Cloud.At + Ahead * (static_cast<double>((0.5f * Tall - Head) * Cloud.Size) * 100.0),
			FVector(2.0 * static_cast<double>(BoxHalf), 2.0 * static_cast<double>(BoxHalf), static_cast<double>(Tall)) * static_cast<double>(Cloud.Size)));
		SetFrame(*Material, FMath::Fmod(Cloud.Clock * spellgas::FlightRate, static_cast<float>(spellgas::FlightFrames)), spellgas::FlightFrames,
			FIntVector(spellgas::FlightTiles.X, spellgas::FlightTiles.Y, spellgas::FlightTiles.Z), true);
		SetDaylight(*Material, Box);
		Material->SetVectorParameterValue(TEXT("Box"), FLinearColor(BoxHalf, Half, Tall));
		Material->SetVectorParameterValue(TEXT("Bend"), FLinearColor(Bend, 0.0f, Head));
		Material->SetScalarParameterValue(TEXT("Reach"), Reach);
		Material->SetScalarParameterValue(TEXT("Clock"), FMath::Fmod(Cloud.Clock, 600.0f));
		Material->SetScalarParameterValue(TEXT("Hot"), (0.92f + 0.10f * Cloud.Power) * FMath::Exp(-Cloud.Gone * 7.0f));
		Material->SetScalarParameterValue(TEXT("Fade"), FMath::Square(1.0f - Thins));
		Mesh->SetVisibility(true);
		Stats.FlightFrames += bFlies ? 1 : 0;
		if (bFlies && static_cast<int32>(Cinders.size()) < GasMostCinders)
		{
			// The wind tears crumbs off it all the way.
			ShedOwed = FMath::Min(ShedOwed + Delta * (12.0f + 55.0f * Cloud.Power) * GSpellCinders.GetValueOnGameThread(), 12.0f);
			const FVector Middle = (Cloud.At - Source->GetWorldOrigin()) * 0.01;
			const FVector3f Pace(Cloud.Going * 0.01);
			for (; ShedOwed >= 1.0f; ShedOwed -= 1.0f)
			{
				Cinders.push_back(spellcinders::Shed(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), static_cast<float>(Middle.Z), Pace.X, Pace.Y, Pace.Z,
					Cloud.Size * spellgas::FlightBall * 0.7f, Luck));
				++Stats.Cinders;
			}
		}
	}
	DrawCinders(*Source, Delta);
}

void USpellGasSubsystem::DrawCinders(const USimSubsystem& Source, float Delta)
{
	const colony::Sim* Sim = Source.GetSim();
	if (Sim && Delta > 0.0f && !Cinders.empty())
	{
		// Bits of a fortieth of a second at most, or the fast ones hop through what they should bounce off.
		const int32 Bits = FMath::Clamp(FMath::CeilToInt32(Delta * 40.0f), 1, 8);
		const colony::Map& Map = Sim->map();
		for (int32 I = 0; I < Bits; ++I)
		{
			spellcinders::Step(Cinders, FMath::Min(Delta, 0.2f) / static_cast<float>(Bits), [&Map](float X, float Y) { return Map.heightAt(X, Y); });
		}
	}
	if (Cinders.empty() || !CinderMaterial || !EnsureScene())
	{
		if (CinderMesh && bCindersUp)
		{
			CinderMesh->SetVisibility(false);
		}
		bCindersUp = false;
		return;
	}
	if (!CinderMesh)
	{
		CinderMesh = NewObject<UProceduralMeshComponent>(Holder);
		CinderMesh->bUseAsyncCooking = false;
		CinderMesh->SetMobility(EComponentMobility::Movable);
		CinderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CinderMesh->SetCanEverAffectNavigation(false);
		CinderMesh->SetCastShadow(false);
		CinderMesh->bReceivesDecals = false;
		CinderMesh->bVisibleInRayTracing = false;
		CinderMesh->bAffectDistanceFieldLighting = false;
		CinderMesh->TranslucencySortPriority = 3;
		CinderMesh->SetMaterial(0, CinderMaterial);
		CinderMesh->SetupAttachment(Holder->GetRootComponent());
		CinderMesh->SetUsingAbsoluteLocation(true);
		CinderMesh->RegisterComponent();
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Origin = Source.GetWorldOrigin();
	const FVector Middle = Origin + FVector(Cinders[0].X, Cinders[0].Y, Cinders[0].Z) * 100.0;
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Middle + FVector(-1000.0, 0.0, 300.0);
	// Always the same number of cards, the unused ones folded up: the mesh is made once and only its corners move after that.
	TArray<FVector> Corners;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	Corners.Reserve(GasMostCinders * 4);
	Places.Reserve(GasMostCinders * 4);
	Shares.Reserve(GasMostCinders * 4);
	const FVector3f From((Eye - Origin) * 0.01);
	for (int32 I = 0; I < GasMostCinders; ++I)
	{
		FVector At = FVector::ZeroVector;
		FVector Long = FVector::ZeroVector;
		FVector Wide = FVector::ZeroVector;
		FVector2D Share(0.0, 0.0);
		if (I < static_cast<int32>(Cinders.size()))
		{
			const spellcinders::Cinder& C = Cinders[static_cast<size_t>(I)];
			At = Origin + FVector(C.X, C.Y, C.Z) * 100.0 - Middle;
			const FVector Look = At + Middle - Eye;
			const double Far = Look.Size();
			// Never thinner than about a pixel and a half; drawn wider than it is, it is that much fainter.
			const double Own = static_cast<double>(C.Size) * 100.0;
			const double Half = FMath::Max(Own, Far * 0.0011);
			const FVector Sight = Look / FMath::Max(Far, 1.0);
			const FVector Speed = C.bLies ? FVector::ZeroVector : FVector(C.VX, C.VY, C.VZ) * 100.0;
			const FVector Across = Speed - Sight * FVector::DotProduct(Speed, Sight);
			const FVector Way = Across.GetSafeNormal(1.0, FVector::CrossProduct(Sight, FVector::RightVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
			Long = Way * (Half * 2.2 + Across.Size() * static_cast<double>(GasShutter) * 0.5);
			Wide = FVector::CrossProduct(Sight, Way) * (Half * 2.2);
			float Shown = spellcinders::Shows(C);
			for (const spellcinders::Veil& Veil : Veils)
			{
				Shown *= spellcinders::Past(C, Veil, From.X, From.Y, From.Z);
			}
			Share = FVector2D(static_cast<double>(C.Heat), FMath::Clamp(Own / Half, 0.25, 1.0) * static_cast<double>(Shown));
		}
		Corners.Add(At - Long - Wide);
		Corners.Add(At - Long + Wide);
		Corners.Add(At + Long + Wide);
		Corners.Add(At + Long - Wide);
		Places.Append({FVector2D(-1.0, -1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, 1.0), FVector2D(1.0, -1.0)});
		Shares.Append({Share, Share, Share, Share});
	}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Corners.Num());
	const TArray<FVector2D> None;
	const TArray<FProcMeshTangent> NoTangents;
	CinderMesh->SetWorldLocation(Middle);
	if (CinderMesh->GetNumSections() > 0)
	{
		CinderMesh->UpdateMeshSection(0, Corners, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents);
	}
	else
	{
		TArray<int32> Triangles;
		Triangles.Reserve(GasMostCinders * 6);
		for (int32 I = 0; I < GasMostCinders; ++I)
		{
			const int32 K = I * 4;
			Triangles.Append({K, K + 1, K + 2, K, K + 2, K + 3});
		}
		CinderMesh->CreateMeshSection(0, Corners, Triangles, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents, false);
	}
	CinderMesh->SetVisibility(true);
	bCindersUp = true;
}
