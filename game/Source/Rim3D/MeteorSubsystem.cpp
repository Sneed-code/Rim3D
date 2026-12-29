#include "MeteorSubsystem.h"

#include <algorithm>
#include <string>

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<float> GMeteorSteps(
		TEXT("Meteor.Steps"), 48.0f, TEXT("Steps through a meteor's fire and smoke (24 rough, 48 as made, 96 at most); the earth takes half as many again."), ECVF_Default);
	TAutoConsoleVariable<int32> GMeteorLumps(
		TEXT("Meteor.Lumps"), 40, TEXT("Most burning lumps drawn of one meteor (0: none)."), ECVF_Default);

	constexpr float MeteorSmokeStays = 45.0f;    // seconds until the last of its smoke has gone once it has struck; most of it goes puff by puff before (MeteorLook.ush, tools/meteor/comp.py has the same)
	constexpr float MeteorSmokeThins = 12.0f;    // and thins out over the last of them
	constexpr float MeteorGrain = 0.06f;         // metres from corner to corner of the ground it broke up
	constexpr float MeteorGroundSeen = 160.0f;   // metres from the eye it is laid
	constexpr float MeteorGroundGone = 190.0f;   // and taken up again
	constexpr float MeteorReeks = 75.0f;         // seconds smoke rises out of the hollow
	constexpr float MeteorWashed = 6.0f;         // days until rain and feet have the black out of it, as burnt ground (Fire)
	constexpr float MeteorTremorPace = 150.0f;   // metres a second the blow runs out through the ground; slower than in earth, so that it is seen to come
	constexpr float MeteorTremorReach = 240.0f;  // metres it is felt
	constexpr float MeteorDustReach = 46.0f;     // metres round it dust jumps off the ground
	constexpr float MeteorEarthFlies = 4.6f;     // seconds till the last of the earth is down again
	constexpr float MeteorPallFrom = 2.6f;       // seconds after the strike the dark smoke over the hollow takes over from the burst's own (SpellGasSubsystem.cpp: that one fades from 3.4 on)
	constexpr float MeteorPallGone = 34.0f;      // and the last of it has gone: both as in MeteorPall (MeteorLook.ush)
	constexpr float MeteorPallReach = 11.6f;     // metres, for a whole meteor: as wide as the burst's own smoke
	constexpr float MeteorHotFor = 34.0f;        // seconds the stones in the hollow glow
	constexpr float MeteorStays = 90.0f;         // seconds they lie there; then they sink into the ground
	constexpr float MeteorSinks = 6.0f;
	constexpr float MeteorCloseLead = 1.5f;      // Spell_MeteorClose: seconds it rises for before it is cut off by the blow
	constexpr float MeteorBright = 3.2f;         // as in the clouds' films (tools/meteor/comp.py)
	constexpr int32 MeteorStones = 14;
	constexpr uint64 MeteorRoar = 0x4D540000ull;
	constexpr uint64 MeteorCrackle = 0x4D550000ull;

	FVector MeteorAt(const colony::MeteorFall& Fall, float AgeSteps)
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		colony::meteor::at(Fall, AgeSteps, X, Y, Z);
		return FVector(X, Y, Z);
	}

	/** Whether the broken ground may show on that cell: open soil, nothing built or laid on it. */
	bool MeteorOpen(const colony::Sim& Sim, const colony::CellPos& Cell)
	{
		const colony::Map& Map = Sim.map();
		return Map.inBounds(Cell) && Map.terrain(Cell) != colony::Terrain::Rock && Map.terrain(Cell) != colony::Terrain::Water && Map.buildingAt(Cell) == colony::kNoEntity && !Sim.floors().at(Cell).valid();
	}

	/** A number between 0 and 1 of its own for each of a meteor's stones and lumps. */
	float MeteorChance(uint32 Seed, uint32 Salt)
	{
		return static_cast<float>(HashCombineFast(Seed, Salt * 2654435761u) & 0xffffu) / 65535.0f;
	}

	FLinearColor MeteorDirt(EImpactDust Dust)
	{
		switch (Dust)
		{
		case EImpactDust::Sand: return FLinearColor(0.42f, 0.33f, 0.21f);
		case EImpactDust::Mud: return FLinearColor(0.12f, 0.085f, 0.060f);
		case EImpactDust::Stone: return FLinearColor(0.23f, 0.22f, 0.21f);
		case EImpactDust::Snow: return FLinearColor(0.62f, 0.66f, 0.72f);
		case EImpactDust::Water: return FLinearColor(0.60f, 0.68f, 0.72f);
		default: return FLinearColor(0.20f, 0.145f, 0.10f);
		}
	}
}

bool UMeteorSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UMeteorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMeteorSubsystem, STATGROUP_Tickables);
}

void UMeteorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UMeteorSubsystem::OnSimEvent);
	}
}

void UMeteorSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Super::Deinitialize();
}

void UMeteorSubsystem::Drop(FLook& Look)
{
	TArray<TWeakObjectPtr<UStaticMeshComponent>> All = Look.Stones;
	All.Add(Look.Trail.Mesh);
	All.Add(Look.Earth.Mesh);
	All.Add(Look.Pall.Mesh);
	All.Add(Look.Rock);
	for (const FLump& Lump : Look.Lumps)
	{
		All.Add(Lump.Mesh);
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& One : All)
	{
		if (UStaticMeshComponent* Mesh = One.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	if (UPointLightComponent* Light = Look.Light.Get())
	{
		Light->DestroyComponent();
	}
}

void UMeteorSubsystem::Forget()
{
	for (TPair<uint32, FLook>& Pair : Looks)
	{
		Drop(Pair.Value);
	}
	Looks.Reset();
	for (TPair<uint64, FGround>& Pair : Grounds)
	{
		if (UProceduralMeshComponent* Mesh = Pair.Value.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Grounds.Reset();
	Tremors.Reset();
}

bool UMeteorSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		const auto Load = [](const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); };
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		TrailMaterial = Load(SpellFxData::MeteorTrailMaterial);
		EarthMaterial = Load(SpellFxData::MeteorEarthMaterial);
		PallMaterial = Load(SpellFxData::MeteorPallMaterial);
		RockMaterial = Load(SpellFxData::MeteorRockMaterial);
		GroundMaterial = Load(SpellFxData::MeteorGroundMaterial);
		for (int32 I = 0; I < SpellFxData::MeteorStoneModels; ++I)
		{
			const FString Name = FString::Printf(TEXT("%s_%d"), SpellFxData::MeteorStoneModel, I);
			if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), SpellFxData::MeteorFolder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				StoneModels.Add(Model);
			}
		}
		if (!TrailMaterial || !EarthMaterial || !RockMaterial || StoneModels.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step meteor-art): a meteor strikes but can't be seen coming"), SpellFxData::MeteorFolder);
		}
	}
	return Cube && TrailMaterial && EarthMaterial && RockMaterial && !StoneModels.IsEmpty();
}

bool UMeteorSubsystem::EnsureScene()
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("MeteorRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

UStaticMeshComponent* UMeteorSubsystem::NewMesh(UStaticMesh* Model, UMaterialInterface* Material, bool bShadow)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Model);
	Mesh->SetMaterial(0, Material);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(bShadow);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->RegisterComponent();
	return Mesh;
}

void UMeteorSubsystem::DrawBox(FBox3& Box, UMaterialInterface* Material, const FTransform& Where, bool bShown)
{
	UStaticMeshComponent* Mesh = Box.Mesh.Get();
	if (!Mesh)
	{
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Material, this);
		Mesh = NewMesh(Cube, Own, false);
		Mesh->TranslucencySortPriority = 1;
		Box.Mesh = Mesh;
		Box.Material = Own;
	}
	Mesh->SetWorldTransform(Where);
	Mesh->SetVisibility(bShown);
}

void UMeteorSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim() || !Event.def.valid() || Source->GetSim()->defs().get(Event.def).text("kind", "") != "Meteor")
	{
		return;
	}
	const std::string& What = Event.message;
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const TCHAR* Cue = nullptr;
	if (What == "called")
	{
		Cue = TEXT("Spell_MeteorHeave");
	}
	else if (What == "punch")
	{
		++Stats.Punches;
		Cue = TEXT("Spell_MeteorPunch");
		if (Blast)
		{
			// Dust and splinters out of the hole, up behind it and down into the room.
			Blast->AddSlamImpact(At, FVector::DownVector, 1.0f, EImpactDust::Wood);
			Blast->AddHazeRing(At, 60.0f, 520.0f, 0.24f, 0.55f);
		}
	}
	else if (What == "lump")
	{
		Cue = TEXT("Spell_MeteorLump");
		if (Blast)
		{
			const EImpactDust Dust = UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level);
			Blast->AddSurfaceImpact(At, FVector::UpVector, FVector::UpVector, 1.0f + 5.0f * Event.amount, Dust);
		}
	}
	else if (What == "impact" || What == "splash" || What == "burst")
	{
		// Its sound is the Explosion's own (DamageTypes "Meteor"), but for water.
		++Stats.Struck;
		Cue = What == "splash" ? TEXT("Spell_MeteorSplash") : nullptr;
		if (Blast)
		{
			Blast->AddHazeRing(At, 80.0f, 3400.0f, 0.62f, 1.0f);
			Blast->AddHazeRing(At, 40.0f, 1700.0f, 0.40f, 0.8f);
			if (What != "burst")
			{
				const EImpactDust Dust = UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level);
				Blast->AddSlamImpact(At + FVector(0.0, 0.0, 30.0), FVector::DownVector, 2.6f, Dust);
			}
		}
		FTremor& Tremor = Tremors.AddDefaulted_GetRef();
		Tremor.At = At;
		Tremor.Whole = What == "impact" ? 1.0f : What == "splash" ? 0.6f : 0.35f;
		Tremor.bDust = What == "impact" && Event.cell.level == 0;
	}
	if (Cue && Sounds)
	{
		// The heave is heard from where it comes: high up on its way.
		FVector From = At;
		if (What == "called" && !Source->GetSim()->meteors().all().empty())
		{
			const colony::MeteorFall& Last = Source->GetSim()->meteors().all().back();
			From -= FVector(Last.dirX, Last.dirY, Last.dirZ) * 30000.0;
		}
		Sounds->PlayCue(Cue, From);
	}
}

FVector UMeteorSubsystem::AirAt(const USimSubsystem& Source, FLook& Look) const
{
	if (!Look.bAired)
	{
		// The wind by the ground carries all of its smoke: what is higher up is far off.
		const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
		Look.Air = (Wind ? Wind->GetVelocityAt(Source.GetWorldOrigin() + FVector(Look.Hit.X, Look.Hit.Y, Look.Hit.Z + 12.0) * 100.0) * 0.01 : FVector(1.4, 0.4, 0.0)).GetClampedToMaxSize(9.0) * 0.6;
		Look.bAired = true;
	}
	return Look.Air;
}

void UMeteorSubsystem::DrawFall(const USimSubsystem& Source, FLook& Look, float Delta)
{
	const colony::MeteorFall& Fall = Look.Fall;
	const FVector Origin = Source.GetWorldOrigin();
	const FVector Go(Fall.dirX, Fall.dirY, Fall.dirZ);
	const bool bFalls = Look.Since < 0.0f;
	const FVector Metres = bFalls ? MeteorAt(Fall, Look.Age) : FVector(Fall.x, Fall.y, Fall.z);
	const FVector At = Origin + Metres * 100.0;
	if (bFalls)
	{
		UStaticMeshComponent* Rock = Look.Rock.Get();
		if (!Rock)
		{
			UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(RockMaterial, this);
			Rock = NewMesh(StoneModels[Fall.seed % static_cast<uint32>(StoneModels.Num())], Skin, true);
			Skin->SetScalarParameterValue(TEXT("Heat"), 1.0f);
			Look.Rock = Rock;
			Look.RockSkin = Skin;
		}
		// The models are a metre wide. It tumbles.
		const float Seconds = Look.Age / colony::meteor::kStepsASecond;
		const FQuat Tumble = FQuat(FVector(0.36, 0.48, 0.80), Seconds * 5.1f) * FQuat(FVector(0.80, -0.60, 0.0), Seconds * 2.3f);
		Rock->SetWorldTransform(FTransform(Tumble, At, FVector(2.0 * static_cast<double>(colony::meteor::sizeNow(Fall)))));
		++Stats.FallFrames;
	}
	else if (UStaticMeshComponent* Rock = Look.Rock.Get())
	{
		Rock->DestroyComponent();
		Look.Rock = nullptr;
	}

	// Its fire and its smoke, in one long box along the way it came.
	const float Thin = bFalls ? 1.0f : FMath::Clamp((MeteorSmokeStays - Look.Since) / MeteorSmokeThins, 0.0f, 1.0f);
	const float Track = FMath::Max(1.0f, Fall.speed * (bFalls ? Look.Age : static_cast<float>(Fall.fall)) / colony::meteor::kStepsASecond);
	if (Thin <= 0.0f)
	{
		if (UStaticMeshComponent* Mesh = Look.Trail.Mesh.Get())
		{
			Mesh->SetVisibility(false);
		}
		return;
	}
	const FVector Air = AirAt(Source, Look);
	const float Oldest = Track / FMath::Max(Fall.speed, 1.0f) + FMath::Max(Look.Since, 0.0f);
	// As wide as MtWide in MeteorLook.ush gets, with its loose edges, and as far as MtDrift has taken it.
	const double Gone = Air.Size() * static_cast<double>(Oldest) + 1.8 * static_cast<double>(Oldest) + 4.5;
	const double Half = 1.75 * static_cast<double>(Look.Size * (2.0f + 3.3f * FMath::Sqrt(Oldest + 0.3f))) + 0.5 + 1.5 * static_cast<double>(Oldest / (1.0f + Oldest / 16.0f)) + Gone;
	const double Ahead = 2.0 * static_cast<double>(Look.Size) + (bFalls ? 0.0 : Gone);
	const double Long = static_cast<double>(Track) + Ahead + Gone;
	const FQuat Turn = FRotationMatrix::MakeFromX(Go).ToQuat();
	const FVector Middle(Ahead - 0.5 * Long, 0.0, 0.0);
	DrawBox(Look.Trail, TrailMaterial, FTransform(Turn, At + Turn.RotateVector(Middle) * 100.0, FVector(Long, 2.0 * Half, 2.0 * Half)), true);
	if (UMaterialInstanceDynamic* Material = Look.Trail.Material.Get())
	{
		if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
		{
			Gas->SetDaylight(*Material, Turn);
		}
		const FVector Up = Turn.UnrotateVector(FVector::UpVector);
		const FVector Blows = Turn.UnrotateVector(Air);
		Material->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(static_cast<float>(Middle.X), 0.0f, 0.0f));
		Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Long), static_cast<float>(2.0 * Half), static_cast<float>(2.0 * Half)));
		Material->SetVectorParameterValue(TEXT("Up"), FLinearColor(static_cast<float>(Up.X), static_cast<float>(Up.Y), static_cast<float>(Up.Z)));
		Material->SetVectorParameterValue(TEXT("Wind"), FLinearColor(static_cast<float>(Blows.X), static_cast<float>(Blows.Y), static_cast<float>(Blows.Z)));
		Material->SetScalarParameterValue(TEXT("Pace"), Fall.speed);
		Material->SetScalarParameterValue(TEXT("Size"), Look.Size);
		Material->SetScalarParameterValue(TEXT("Track"), Track);
		Material->SetScalarParameterValue(TEXT("Since"), FMath::Max(Look.Since, 0.0f));
		Material->SetScalarParameterValue(TEXT("Thin"), Thin);
		Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Fall.seed % 97u) / 97.0f);
		Material->SetScalarParameterValue(TEXT("Bright"), MeteorBright);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GMeteorSteps.GetValueOnGameThread(), 16.0f, 96.0f));
	}
	++Stats.TrailFrames;
	DrawLight(Look, bFalls ? At - Go * 300.0 : At);
}

void UMeteorSubsystem::DrawLight(FLook& Look, const FVector& At)
{
	UPointLightComponent* Light = Look.Light.Get();
	const float Flicker = 1.0f + 0.10f * FMath::PerlinNoise1D(Look.Age * 0.31f) + 0.06f * FMath::PerlinNoise1D(Look.Age * 0.83f + 40.0f);
	// While it falls, the light of the whole of it; afterwards only the glow of what lies in the hollow (the burst brings its own).
	const float Strong = Look.Since < 0.0f ? 1.0f : 0.012f * FMath::Exp(-Look.Since / 9.0f);
	if (Strong < 0.0004f || Look.bInAir || (Look.bWater && Look.Since >= 0.0f))
	{
		if (Light)
		{
			Light->SetVisibility(false);
		}
		return;
	}
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(1.0f, 0.56f, 0.24f));
		Light->SetAttenuationRadius(16000.0f);
		Light->SetSourceRadius(160.0f);
		Light->SetCastShadows(true);  // the shadows that run over the ground say how fast it comes
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->SetUsingAbsoluteLocation(true);
		Light->RegisterComponent();
		Look.Light = Light;
	}
	if (Look.Since >= 0.0f && Light->CastShadows)
	{
		Light->SetCastShadows(false);
		Light->SetAttenuationRadius(1500.0f);
	}
	// By day the eye is set higher and it still shows close by.
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float Day = FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
	Light->SetVisibility(true);
	Light->SetWorldLocation(Look.Since < 0.0f ? At : At + FVector(0.0, 0.0, 70.0));
	Light->SetIntensity(90000.0f * Strong * Flicker * Day);
}

void UMeteorSubsystem::DrawEarth(const USimSubsystem& Source, FLook& Look)
{
	const bool bFlies = Look.Since > 0.0f && Look.Since < MeteorEarthFlies && !Look.bInAir;
	if (!bFlies)
	{
		if (UStaticMeshComponent* Mesh = Look.Earth.Mesh.Get())
		{
			Mesh->DestroyComponent();
			Look.Earth = FBox3();
		}
		return;
	}
	const colony::MeteorFall& Fall = Look.Fall;
	const colony::MeteorRules& Rules = Source.GetSim()->meteors().rules();
	const float Room = Rules.crater * FMath::Pow(FMath::Clamp(Fall.whole, 0.1f, 1.0f), 1.0f / 3.0f);
	// The drum MeteorEarth looks in, the same sums.
	const double Fast = 11.5 * FMath::Sqrt(static_cast<double>(Room));
	const double Tall = FMath::Min(0.50 * Fast * Fast / 9.81, Fast * static_cast<double>(Look.Since)) + 0.5;
	const double Out = 1.3 * static_cast<double>(Room) + 1.05 * Fast * static_cast<double>(Look.Since);
	const FVector Size(2.0 * Out, 2.0 * Out, Tall + 0.5 * static_cast<double>(Room));
	const FVector Middle(0.0, 0.0, 0.5 * (Tall - 0.5 * static_cast<double>(Room)));
	DrawBox(Look.Earth, EarthMaterial, FTransform(FQuat::Identity, Source.GetWorldOrigin() + (Look.Hit + Middle) * 100.0, Size), true);
	if (UMaterialInstanceDynamic* Material = Look.Earth.Material.Get())
	{
		if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
		{
			Gas->SetDaylight(*Material, FQuat::Identity);
		}
		if (UStaticMeshComponent* Mesh = Look.Earth.Mesh.Get())
		{
			Mesh->TranslucencySortPriority = 3;  // the fire is inside it
		}
		const float Fire = 3.0f * FMath::Exp(-Look.Since / 0.35f);
		Material->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, static_cast<float>(Middle.Z)));
		Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Size.X), static_cast<float>(Size.Y), static_cast<float>(Size.Z)));
		Material->SetVectorParameterValue(TEXT("Lean"), FLinearColor(Fall.dirX, Fall.dirY, 0.0f));
		Material->SetVectorParameterValue(TEXT("Dirt"), Look.Dirt);
		Material->SetVectorParameterValue(TEXT("FireLight"), Look.bWater ? FLinearColor::Black : FLinearColor(Fire, 0.38f * Fire, 0.09f * Fire));
		Material->SetScalarParameterValue(TEXT("Since"), Look.Since);
		Material->SetScalarParameterValue(TEXT("Room"), Room);
		Material->SetScalarParameterValue(TEXT("Water"), Look.bWater ? 1.0f : 0.0f);
		Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Fall.seed % 97u) / 97.0f);
		Material->SetScalarParameterValue(TEXT("Steps"), 1.5f * FMath::Clamp(GMeteorSteps.GetValueOnGameThread(), 16.0f, 96.0f));
	}
	++Stats.EarthFrames;
}

void UMeteorSubsystem::DrawPall(const USimSubsystem& Source, FLook& Look)
{
	if (!PallMaterial || Look.bInAir || Look.Since <= MeteorPallFrom || Look.Since >= MeteorPallGone)
	{
		if (UStaticMeshComponent* Mesh = Look.Pall.Mesh.Get())
		{
			Mesh->DestroyComponent();
			Look.Pall = FBox3();
		}
		return;
	}
	const float Reach = MeteorPallReach * FMath::Pow(FMath::Clamp(Look.Fall.whole, 0.1f, 1.0f), 1.0f / 3.0f);
	// The box MeteorPall looks in, the same sums.
	const double Aged = static_cast<double>(Look.Since) - 2.5;
	const double Big = static_cast<double>(Reach) / 11.6;
	const double Wide = 24.0 * Big * (1.0 + 0.070 * Aged - 0.0008 * Aged * Aged);
	const double Tall = 30.0 * Big * (1.0 + 0.085 * Aged - 0.0009 * Aged * Aged);
	const FVector Air = AirAt(Source, Look);
	const FVector Blown(Air.X * static_cast<double>(Look.Since), Air.Y * static_cast<double>(Look.Since), 0.0);
	const FVector Size(2.0 * Wide + 0.65 * FMath::Abs(Blown.X), 2.0 * Wide + 0.65 * FMath::Abs(Blown.Y), Tall + 0.5);
	const FVector Middle(0.775 * Blown.X, 0.775 * Blown.Y, 0.5 * (Tall - 0.5));
	DrawBox(Look.Pall, PallMaterial, FTransform(FQuat::Identity, Source.GetWorldOrigin() + (Look.Hit + Middle) * 100.0, Size), true);
	if (UMaterialInstanceDynamic* Material = Look.Pall.Material.Get())
	{
		if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
		{
			Gas->SetDaylight(*Material, FQuat::Identity);
		}
		Material->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), static_cast<float>(Middle.Z)));
		Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Size.X), static_cast<float>(Size.Y), static_cast<float>(Size.Z)));
		Material->SetVectorParameterValue(TEXT("Wind"), FLinearColor(static_cast<float>(Air.X), static_cast<float>(Air.Y), 0.0f));
		Material->SetVectorParameterValue(TEXT("Dirt"), Look.Dirt);
		Material->SetScalarParameterValue(TEXT("Since"), Look.Since);
		Material->SetScalarParameterValue(TEXT("Reach"), Reach);
		Material->SetScalarParameterValue(TEXT("Water"), Look.bWater ? 1.0f : 0.0f);
		Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Look.Fall.seed % 97u) / 97.0f);
		Material->SetScalarParameterValue(TEXT("Steps"), 1.15f * FMath::Clamp(GMeteorSteps.GetValueOnGameThread(), 16.0f, 96.0f));
	}
	++Stats.PallFrames;
}

void UMeteorSubsystem::DrawLumps(const USimSubsystem& Source, FLook& Look, float Delta)
{
	const colony::MeteorFall& Fall = Look.Fall;
	const int32 Count = FMath::Min(static_cast<int32>(Fall.chunks.size()), GMeteorLumps.GetValueOnGameThread());
	Stats.MostLumps = FMath::Max(Stats.MostLumps, Count);
	if (Count > 0 && !Look.LumpSkin.IsValid())
	{
		Look.LumpSkin = UMaterialInstanceDynamic::Create(RockMaterial, this);
	}
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const FVector Origin = Source.GetWorldOrigin();
	const float Sinks = FMath::Clamp((Look.Since - MeteorStays) / MeteorSinks, 0.0f, 1.0f);
	for (int32 I = 0; I < Count; ++I)
	{
		if (!Look.Lumps.IsValidIndex(I))
		{
			Look.Lumps.AddDefaulted();
			// Of the skin's own object: a component holds it, so it lives as long as they do.
			Look.Lumps[I].Mesh = NewMesh(StoneModels[HashCombineFast(Fall.seed, static_cast<uint32>(I)) % static_cast<uint32>(StoneModels.Num())], Look.LumpSkin.Get(), true);
		}
		FLump& Lump = Look.Lumps[I];
		UStaticMeshComponent* Mesh = Lump.Mesh.Get();
		if (!Mesh)
		{
			continue;
		}
		const colony::MeteorChunk& Chunk = Fall.chunks[static_cast<size_t>(I)];
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		colony::meteor::chunkAt(Chunk, Look.Age, X, Y, Z);
		const float Flown = (FMath::Min(Look.Age, static_cast<float>(Chunk.land)) - static_cast<float>(Chunk.born)) / colony::meteor::kStepsASecond;
		const bool bDown = Look.Age >= static_cast<float>(Chunk.land);
		Lump.Turned += bDown ? 0.0f : Delta;
		const uint32 Own = HashCombineFast(Fall.seed, 77u + static_cast<uint32>(I));
		const FVector Axis = FVector(MeteorChance(Own, 1) - 0.5, MeteorChance(Own, 2) - 0.5, MeteorChance(Own, 3) - 0.4).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FQuat Turn(Axis, static_cast<double>(Lump.Turned * (4.0f + 9.0f * MeteorChance(Own, 4)) + 6.0f * MeteorChance(Own, 5)));
		// It lies a third sunk in, and in the end all of it is gone.
		const FVector At = Origin + FVector(X, Y, static_cast<double>(Z) - (bDown ? static_cast<double>(Chunk.size) * (0.25 + 1.5 * static_cast<double>(Sinks)) : 0.0)) * 100.0;
		Mesh->SetWorldTransform(FTransform(Turn, At, FVector(2.0 * static_cast<double>(Chunk.size))));
		Mesh->SetVisibility(Sinks < 1.0f && Look.Age >= static_cast<float>(Chunk.born));
		if (!Blast || Delta <= 0.0f)
		{
			continue;
		}
		// Fire and smoke torn off it in the air; a wisp from where it lies.
		if (!bDown)
		{
			const FVector Goes = FVector(Chunk.vx, Chunk.vy, Chunk.vz - colony::meteor::kGravity * Flown);
			Blast->AddTrail(At, -Goes.GetSafeNormal(), TEXT("flame"), Delta * 1.4f);
			Lump.SmokeOwed += Delta * 26.0f;
			for (; Lump.SmokeOwed > 1.0f; Lump.SmokeOwed -= 1.0f)
			{
				Blast->AddEntrySmoke(At, FVector(0.0, 0.0, 55.0) + Random.VRand() * 14.0, 40.0f * Chunk.size + 6.0f, 210.0f * Chunk.size + 30.0f, 3.2f, 0.38f, FLinearColor(0.10f, 0.092f, 0.085f), 0.5f);
			}
		}
		else if (Look.Since < MeteorHotFor)
		{
			Lump.SmokeOwed += Delta * 1.6f * (1.0f - Look.Since / MeteorHotFor);
			if (Lump.SmokeOwed > 1.0f)
			{
				Lump.SmokeOwed = 0.0f;
				Blast->AddEntrySmoke(At, FVector(0.0, 0.0, 60.0) + Random.VRand() * 10.0, 12.0f, 85.0f, 2.4f, 0.22f, FLinearColor(0.20f, 0.19f, 0.18f), 0.0f);
			}
		}
	}
	if (UMaterialInstanceDynamic* Skin = Look.LumpSkin.Get())
	{
		Skin->SetScalarParameterValue(TEXT("Heat"), Look.Since < 0.0f ? 1.0f : FMath::Max(0.0f, 0.92f * FMath::Exp(-Look.Since / (0.40f * MeteorHotFor)) - 0.03f));
	}
}

void UMeteorSubsystem::LayStones(const USimSubsystem& Source, FLook& Look)
{
	// What is left of it lies in the hollow: broken, glowing, some of it half buried.
	if (Look.bInAir || Look.bWater || !Look.Stones.IsEmpty())
	{
		return;
	}
	if (!Look.LumpSkin.IsValid())
	{
		Look.LumpSkin = UMaterialInstanceDynamic::Create(RockMaterial, this);
	}
	const colony::MeteorFall& Fall = Look.Fall;
	const colony::Map& Map = Source.GetSim()->map();
	const float Room = Source.GetSim()->meteors().rules().crater;
	for (int32 I = 0; I < MeteorStones; ++I)
	{
		const uint32 Own = HashCombineFast(Fall.seed, 501u + static_cast<uint32>(I));
		const float Turn = UE_TWO_PI * MeteorChance(Own, 1);
		const float Out = 0.62f * Room * FMath::Pow(MeteorChance(Own, 2), 0.75f);
		const float X = Fall.x + Out * FMath::Cos(Turn);
		const float Y = Fall.y + Out * FMath::Sin(Turn);
		if (!Map.inBounds(colony::CellPos{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), Fall.level}))
		{
			continue;
		}
		const float Half = FMath::Lerp(0.10f, 0.52f, FMath::Pow(MeteorChance(Own, 3), 2.2f)) * (1.15f - 0.5f * Out / Room);
		const FVector At = Source.GetWorldOrigin() + FVector(X, Y, Map.heightAt(X, Y, Fall.level) + Half * FMath::Lerp(-0.35f, 0.35f, MeteorChance(Own, 4))) * 100.0;
		UStaticMeshComponent* Mesh = NewMesh(StoneModels[Own % static_cast<uint32>(StoneModels.Num())], Look.LumpSkin.Get(), true);
		const FVector Axis = FVector(MeteorChance(Own, 5) - 0.5, MeteorChance(Own, 6) - 0.5, 0.35).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		Mesh->SetWorldTransform(FTransform(FQuat(Axis, static_cast<double>(UE_TWO_PI * MeteorChance(Own, 7))), At, FVector(2.0 * static_cast<double>(Half))));
		Look.Stones.Add(Mesh);
	}
}

void UMeteorSubsystem::LayGround(const USimSubsystem& Source, FGround& Ground) const
{
	// What it needs of the map is copied, a point every quarter of a metre; the rest is worked out beside the game.
	struct FUnder
	{
		float X0 = 0.0f;
		float Y0 = 0.0f;
		int32 Side = 0;
		int32 CellX = 0;
		int32 CellY = 0;
		int32 Cells = 0;
		TArray<float> High;
		TArray<uint8> Open;
	};
	constexpr float Apart = 0.25f;
	const colony::Sim& Sim = *Source.GetSim();
	const colony::MeteorScar Scar = Ground.Scar;
	const float Reach = 3.4f * Scar.radius;
	FUnder Under;
	Under.X0 = Scar.x - Reach;
	Under.Y0 = Scar.y - Reach;
	Under.Side = FMath::CeilToInt32(2.0f * Reach / Apart) + 2;
	Under.High.Reserve(Under.Side * Under.Side);
	for (int32 J = 0; J < Under.Side; ++J)
	{
		for (int32 I = 0; I < Under.Side; ++I)
		{
			Under.High.Add(Sim.map().heightAt(Under.X0 + Apart * static_cast<float>(I), Under.Y0 + Apart * static_cast<float>(J), 0));
		}
	}
	Under.CellX = FMath::FloorToInt32(Under.X0);
	Under.CellY = FMath::FloorToInt32(Under.Y0);
	Under.Cells = FMath::CeilToInt32(2.0f * Reach) + 2;
	Under.Open.Reserve(Under.Cells * Under.Cells);
	for (int32 J = 0; J < Under.Cells; ++J)
	{
		for (int32 I = 0; I < Under.Cells; ++I)
		{
			Under.Open.Add(MeteorOpen(Sim, colony::CellPos{Under.CellX + I, Under.CellY + J, 0}) ? 1 : 0);
		}
	}
	Ground.Coming = Async(EAsyncExecution::Thread, [Scar, Under = MoveTemp(Under)]() {
		const auto Height = [&Under](float X, float Y) {
			const float U = FMath::Clamp((X - Under.X0) / Apart, 0.0f, static_cast<float>(Under.Side) - 1.01f);
			const float V = FMath::Clamp((Y - Under.Y0) / Apart, 0.0f, static_cast<float>(Under.Side) - 1.01f);
			const int32 I = FMath::FloorToInt32(U);
			const int32 J = FMath::FloorToInt32(V);
			const int32 K = J * Under.Side + I;
			return FMath::Lerp(FMath::Lerp(Under.High[K], Under.High[K + 1], U - static_cast<float>(I)), FMath::Lerp(Under.High[K + Under.Side], Under.High[K + Under.Side + 1], U - static_cast<float>(I)), V - static_cast<float>(J));
		};
		const auto Open = [&Under](float X, float Y) {
			const int32 I = FMath::FloorToInt32(X) - Under.CellX;
			const int32 J = FMath::FloorToInt32(Y) - Under.CellY;
			return I >= 0 && J >= 0 && I < Under.Cells && J < Under.Cells && Under.Open[J * Under.Cells + I] != 0;
		};
		return colony::meteor::brokenSkin(Scar, MeteorGrain, Height, Open);
	});
}

void UMeteorSubsystem::ShowGround(const USimSubsystem& Source, FGround& Ground)
{
	const colony::meteor::BrokenSkin Broken = Ground.Coming.Get();
	Ground.Coming = TFuture<colony::meteor::BrokenSkin>();
	Ground.Under = Ground.UnderComing;
	UProceduralMeshComponent* Mesh = Ground.Mesh.Get();
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(true);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->RegisterComponent();
		Ground.Mesh = Mesh;
		UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(GroundMaterial, this);
		const EImpactDust Dust = UBlastFxSubsystem::DustOf(Source, Ground.Scar.x, Ground.Scar.y, 0);
		Skin->SetVectorParameterValue(TEXT("Dirt"), MeteorDirt(Dust == EImpactDust::Water ? EImpactDust::Mud : Dust));
		Ground.Skin = Skin;
	}
	Mesh->SetWorldLocation(Source.GetWorldOrigin() + FVector(Ground.Scar.x, Ground.Scar.y, 0.0f) * 100.0);
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0;  // burnt, melted
	TArray<FVector2D> UV1;  // how hot its skin and its cracks were
	TArray<FVector2D> UV2;  // how deep in a crack
	TArray<int32> Triangles;
	const int32 Count = static_cast<int32>(Broken.corners.size());
	Positions.Reserve(Count);
	Normals.Reserve(Count);
	UV0.Reserve(Count);
	UV1.Reserve(Count);
	UV2.Reserve(Count);
	for (const colony::meteor::BrokenSkin::Corner& Corner : Broken.corners)
	{
		Positions.Add(FVector(Corner.x - Ground.Scar.x, Corner.y - Ground.Scar.y, Corner.z) * 100.0);
		Normals.Add(FVector(Corner.nx, Corner.ny, Corner.nz));
		UV0.Add(FVector2D(Corner.is.burnt, Corner.is.crust));
		UV1.Add(FVector2D(Corner.is.skin, Corner.is.crack));
		UV2.Add(FVector2D(Corner.is.deep, 0.0));
	}
	// Unreal's front is the other way round.
	Triangles.Reserve(static_cast<int32>(Broken.triangles.size()));
	for (size_t I = 0; I + 2 < Broken.triangles.size(); I += 3)
	{
		Triangles.Append({static_cast<int32>(Broken.triangles[I]), static_cast<int32>(Broken.triangles[I + 2]), static_cast<int32>(Broken.triangles[I + 1])});
	}
	Mesh->ClearAllMeshSections();
	if (!Triangles.IsEmpty())
	{
		Mesh->CreateMeshSection(0, Positions, Triangles, Normals, UV0, UV1, UV2, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, Ground.Skin.Get());
	}
	++Stats.Skins;
	Stats.SkinTriangles = FMath::Max(Stats.SkinTriangles, Triangles.Num() / 3);
}

void UMeteorSubsystem::DrawGround(const USimSubsystem& Source, const FVector& Eye, float Delta, float RealDelta)
{
	const colony::Sim& Sim = *Source.GetSim();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	for (const colony::MeteorScar& Scar : Sim.meteors().scars())
	{
		const FVector Middle = Source.GetWorldOrigin() + FVector(Scar.x, Scar.y, Sim.map().heightAt(Scar.x, Scar.y, 0)) * 100.0;
		const double Away = FVector::Dist(Eye, Middle) * 0.01;
		const uint64 Key = (static_cast<uint64>(Scar.seed) << 32) ^ static_cast<uint64>(Scar.at);
		FGround* Known = Grounds.Find(Key);
		if (Away > static_cast<double>(Known ? MeteorGroundGone : MeteorGroundSeen))
		{
			continue;
		}
		FGround& Ground = Known ? *Known : Grounds.Add(Key);
		Ground.bSeen = true;
		Ground.Scar = Scar;
		if (Ground.Coming.IsValid())
		{
			if (Ground.Coming.IsReady())
			{
				ShowGround(Source, Ground);
			}
		}
		else if ((Ground.LookIn -= RealDelta) <= 0.0f)
		{
			// Somebody may have built, paved or dug there since.
			Ground.LookIn = 1.5f;
			uint64 Hash = 1469598103934665603ull;
			const int32 Reach = FMath::CeilToInt32(3.3f * Scar.radius);
			for (int32 Y = FMath::FloorToInt32(Scar.y) - Reach; Y <= FMath::FloorToInt32(Scar.y) + Reach; ++Y)
			{
				for (int32 X = FMath::FloorToInt32(Scar.x) - Reach; X <= FMath::FloorToInt32(Scar.x) + Reach; ++X)
				{
					const colony::CellPos Cell{X, Y, 0};
					const uint64 There = Sim.map().inBounds(Cell) ? static_cast<uint64>(FMath::RoundToInt32(Sim.map().groundHeight(Cell) * 100.0f)) * 2u + (MeteorOpen(Sim, Cell) ? 1u : 0u) : 7u;
					Hash = (Hash ^ There) * 1099511628211ull;
				}
			}
			if (Hash != Ground.Under || !Ground.Mesh.IsValid())
			{
				Ground.UnderComing = Hash;
				LayGround(Source, Ground);
			}
		}
		const float Since = FMath::Max(0.0f, (static_cast<float>(Sim.time().steps - Scar.at) + Source.GetBlendAlpha()) / colony::meteor::kStepsASecond);
		if (UMaterialInstanceDynamic* Skin = Ground.Skin.Get())
		{
			const float Days = static_cast<float>(Sim.time().steps - Scar.at) / 86400.0f;
			Skin->SetScalarParameterValue(TEXT("Since"), FMath::Min(Since, 1000.0f));
			Skin->SetScalarParameterValue(TEXT("Black"), 1.0f - FMath::SmoothStep(0.4f, MeteorWashed, Days));
		}
		if (Blast && Delta > 0.0f && Since > 0.8f && Since < MeteorReeks && Away < 90.0)
		{
			// Thin smoke out of the hollow, less and less of it.
			Ground.SmokeOwed += Delta * 5.0f * FMath::Square(1.0f - Since / MeteorReeks);
			for (; Ground.SmokeOwed > 1.0f; Ground.SmokeOwed -= 1.0f)
			{
				const float Turn = Random.FRandRange(0.0f, UE_TWO_PI);
				const float Out = 0.65f * Scar.radius * FMath::Sqrt(Random.FRand());
				const float X = Scar.x + Out * FMath::Cos(Turn);
				const float Y = Scar.y + Out * FMath::Sin(Turn);
				const FVector From = Source.GetWorldOrigin() + FVector(X, Y, Sim.map().heightAt(X, Y, 0) + 0.05f) * 100.0;
				Blast->AddEntrySmoke(From, FVector(0.0, 0.0, 75.0) + Random.VRand() * 14.0, 16.0f, 135.0f, 3.2f, 0.15f, FLinearColor(0.26f, 0.25f, 0.24f), 0.0f);
			}
		}
	}
	for (auto It = Grounds.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			if (UProceduralMeshComponent* Mesh = It.Value().Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
			It.RemoveCurrent();
			continue;
		}
		It.Value().bSeen = false;
	}
}

void UMeteorSubsystem::Shake(const FVector& Eye, float Delta)
{
	UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const USimSubsystem* Source = Bridge.Get();
	for (int32 I = Tremors.Num() - 1; I >= 0; --I)
	{
		FTremor& Tremor = Tremors[I];
		const float Was = Tremor.Since * MeteorTremorPace;
		Tremor.Since += Delta;
		const float Now = Tremor.Since * MeteorTremorPace;
		const float Away = static_cast<float>(FVector::Dist(Eye, Tremor.At)) * 0.01f;
		if (!Tremor.bFelt && Away <= Now)
		{
			Tremor.bFelt = true;
			const float Near = Tremor.Whole * FMath::Clamp(1.0f - Away / MeteorTremorReach, 0.0f, 1.0f);
			if (Feel && Near > 0.0f)
			{
				// The jolt, then the ground rolling under it, then a long low trembling: each weaker with the distance.
				Feel->AddShake(3.4f * Near * Near * Near, 0.8f, 14.0f);
				Feel->AddShake(1.5f * Near * Near, 2.6f, 6.5f);
				Feel->AddShake(0.55f * Near, 5.0f, 3.2f);
			}
		}
		// Dust jumps off the ground where it goes by.
		if (Tremor.bDust && Blast && Source && Source->GetSim() && Away < 180.0f)
		{
			constexpr float Apart = 5.5f;
			for (float Ring = Apart * FMath::CeilToFloat(FMath::Max(Was, 12.0f) / Apart); Ring < FMath::Min(Now, MeteorDustReach); Ring += Apart)
			{
				const int32 Puffs = 6 + FMath::RoundToInt32(Ring * 0.25f);
				const float First = Random.FRandRange(0.0f, UE_TWO_PI);
				for (int32 Puff = 0; Puff < Puffs; ++Puff)
				{
					const float Turn = First + UE_TWO_PI * (static_cast<float>(Puff) + Random.FRandRange(-0.35f, 0.35f)) / static_cast<float>(Puffs);
					const FVector Place = (Tremor.At - Source->GetWorldOrigin()) * 0.01 + FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * static_cast<double>(Ring + Random.FRandRange(-1.5f, 1.5f));
					const float X = static_cast<float>(Place.X);
					const float Y = static_cast<float>(Place.Y);
					const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
					if (Source->GetSim()->map().inBounds(Cell) && Source->GetSim()->map().buildingAt(Cell) == colony::kNoEntity)
					{
						const FVector From = Source->GetWorldOrigin() + FVector(X, Y, Source->GetSim()->map().heightAt(X, Y, 0) + 0.03f) * 100.0;
						Blast->AddSurfaceImpact(From, FVector::UpVector, FVector::UpVector, 2.4f * (1.1f - Ring / MeteorDustReach), UBlastFxSubsystem::DustOf(*Source, X, Y, 0));
					}
				}
			}
		}
		if ((Tremor.bFelt && Now > MeteorDustReach) || Now > MeteorTremorReach + 10.0f)
		{
			Tremors.RemoveAt(I);
		}
	}
}

void UMeteorSubsystem::Hear(const USimSubsystem& Source, FLook& Look, float Pace)
{
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sounds || Pace <= 0.0f)
	{
		return;
	}
	const colony::MeteorFall& Fall = Look.Fall;
	const FVector Origin = Source.GetWorldOrigin();
	const FVector Foot = Origin + Look.Hit * 100.0;
	if (Look.Since < 0.0f)
	{
		// From far up it would be heard only after it has struck: it is heard as if sound were quick, and grows all the way down.
		const float Left = FMath::Max(0.0f, colony::meteor::left(Fall, Look.Age));
		const float Whole = static_cast<float>(Fall.fall) / colony::meteor::kStepsASecond;
		const float Down = FMath::Clamp(1.0f - Left / FMath::Max(Whole, 0.1f), 0.0f, 1.0f);
		const FVector At = Origin + MeteorAt(Fall, Look.Age) * 100.0;
		const FVector From = Foot + (At - Foot).GetClampedToMaxSize(12000.0);
		Sounds->HoldLoop(TEXT("Spell_MeteorFall"), MeteorRoar + (Fall.id & 0xffffu), From, 0.10f + 1.10f * Down * Down * Down, 0.82f + 0.40f * Down * Down);
		if (Left <= MeteorCloseLead * Pace && !Look.bClose)
		{
			Look.bClose = true;
			Sounds->PlayCue(TEXT("Spell_MeteorClose"), Foot + (At - Foot).GetClampedToMaxSize(4000.0));
		}
		return;
	}
	if (!Look.bRain && Look.Since > 0.9f && !Look.bInAir)
	{
		Look.bRain = true;
		Sounds->PlayCue(TEXT("Spell_MeteorRain"), Foot);
	}
	if (!Look.bWater && !Look.bInAir && Look.Since > 0.6f && Look.Since < MeteorHotFor)
	{
		Sounds->HoldLoop(TEXT("Spell_MeteorCrackle"), MeteorCrackle + (Fall.id & 0xffffu), Foot, 1.9f * FMath::Sqrt(1.0f - Look.Since / MeteorHotFor));
	}
}

void UMeteorSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("meteor");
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
	const std::vector<colony::MeteorFall>& Now = Source->GetCurrentSnapshot().meteors;
	if (Now.empty() && Looks.IsEmpty() && Tremors.IsEmpty() && Grounds.IsEmpty() && Source->GetSim()->meteors().scars().empty())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const float Delta = FMath::Min(DeltaTime, 0.25f) * Pace;
	const float Alpha = Source->GetBlendAlpha();
	const colony::Map& Map = Source->GetSim()->map();
	for (const colony::MeteorFall& Fall : Now)
	{
		FLook& Look = Looks.FindOrAdd(Fall.id);
		Look.bSeen = true;
		const bool bStrikes = Fall.struck >= 0 && Look.Since < 0.0f;
		if (Fall.struck < 0)
		{
			Look.Size = colony::meteor::sizeNow(Fall);
			Look.Hit = FVector(Fall.x, Fall.y, Map.heightAt(Fall.x, Fall.y, Fall.level));
		}
		else if (bStrikes)
		{
			// Look.Hit has the ground as it was, or the place in the air where it burst.
			const colony::CellPos Cell{FMath::FloorToInt32(Fall.x), FMath::FloorToInt32(Fall.y), Fall.level};
			const float Ground = Map.inBounds(Cell) ? Map.heightAt(Fall.x, Fall.y, Fall.level) : Fall.z;
			Look.bInAir = Fall.z > Ground + 3.0f;
			Look.Hit = FVector(Fall.x, Fall.y, Fall.z);
			Look.bWater = Map.inBounds(Cell) && Map.waterDepthAt(Fall.x, Fall.y, Fall.level) > 0.4f;
			Look.Dirt = MeteorDirt(Look.bWater ? EImpactDust::Water : UBlastFxSubsystem::DustOf(*Source, Fall.x, Fall.y, Fall.level));
		}
		Look.Fall = Fall;
		Look.Age = FMath::Max(0.0f, static_cast<float>(Fall.age) - 1.0f + Alpha);
		if (Fall.struck >= 0)
		{
			Look.Since = FMath::Max(0.0f, (Look.Age - static_cast<float>(Fall.struck) + 1.0f) / colony::meteor::kStepsASecond);
		}
		if (bStrikes && EnsureScene() && IsReady())
		{
			LayStones(*Source, Look);
		}
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	float Trembles = 0.0f;
	Shake(Eye, Delta);
	if (GroundMaterial && Holder)
	{
		DrawGround(*Source, Eye, Delta, DeltaTime);
	}
	else if (!Source->GetSim()->meteors().scars().empty() && EnsureScene())
	{
		IsReady();
	}
	for (auto It = Looks.CreateIterator(); It; ++It)
	{
		FLook& Look = It.Value();
		if (!Look.bSeen)
		{
			// The sim is done with it; its smoke and its stones are only looks.
			Look.Age += Delta * colony::meteor::kStepsASecond;
			Look.Since = Look.Since < 0.0f ? MeteorStays + MeteorSinks : Look.Since + Delta;
		}
		Look.bSeen = false;
		if (Look.Since >= MeteorStays + MeteorSinks)
		{
			Drop(Look);
			It.RemoveCurrent();
			continue;
		}
		Hear(*Source, Look, Pace);
		if (Look.Since < 0.0f)
		{
			const float Left = FMath::Max(0.0f, colony::meteor::left(Look.Fall, Look.Age));
			const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, Source->GetWorldOrigin() + Look.Hit * 100.0)) / 12000.0f, 0.0f, 1.0f);
			Trembles = FMath::Max(Trembles, Near * FMath::Square(FMath::Clamp(1.0f - Left / 3.0f, 0.0f, 1.0f)));
		}
		if (!EnsureScene() || !IsReady())
		{
			continue;
		}
		DrawFall(*Source, Look, Delta);
		DrawEarth(*Source, Look);
		DrawPall(*Source, Look);
		DrawLumps(*Source, Look, Delta);
		if (Look.Since > MeteorStays && Delta > 0.0f)
		{
			// The ground closes over them.
			for (const TWeakObjectPtr<UStaticMeshComponent>& Stone : Look.Stones)
			{
				if (UStaticMeshComponent* Mesh = Stone.Get())
				{
					Mesh->AddWorldOffset(FVector(0.0, 0.0, -120.0 * static_cast<double>(Delta / MeteorSinks)));
				}
			}
		}
	}
	if (Pace > 0.0f && Trembles > 0.02f)
	{
		ShakeIn -= DeltaTime;
		if (UShooterFeelSubsystem* Feel = ShakeIn <= 0.0f ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			ShakeIn = 0.25f;
			Feel->AddShake(0.85f * Trembles, 0.45f, 14.0f);
		}
	}
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
