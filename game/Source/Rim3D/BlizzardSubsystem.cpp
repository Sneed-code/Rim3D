#include "BlizzardSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TextureResource.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BlizzardIce.h"
#include "BodyTubes.h"
#include "FrameCost.h"
#include "FrostSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "RootsSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "SpellSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/CastMotion.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"

#include <algorithm>
#include <string>

namespace
{
	TAutoConsoleVariable<float> GBlizzardSteps(
		TEXT("Blizzard.Steps"), 40.0f, TEXT("Steps the eye takes through a blizzard (16 rough, 40 as made, 90 at most); a third storm at once gets half as many."), ECVF_Default);
	TAutoConsoleVariable<float> GBlizzardHail(
		TEXT("Blizzard.Hail"), 1.0f, TEXT("How much hail a blizzard throws down, times the usual (0 none, 1 at most)."), ECVF_Default);

	constexpr int32 BlizzardFull = 2;             // storms drawn in full at once
	constexpr double BlizzardHailSight = 6000.0;  // cm: past it nobody sees a splinter
	constexpr double BlizzardSight = 30000.0;     // and past this only the cloud is drawn
	constexpr float BlizzardHalfSplinter = 10.0f;  // cm, as UFrostSubsystem::MakeSplinter makes them
	constexpr int32 BlizzardHailShapes = 4;
	constexpr float BlizzardLets = 0.8f;          // seconds a cloud takes to come apart that was never let loose
	constexpr int32 BlizzardShades = 5;
	constexpr float BlizzardCloudHigh = 7.0f;     // metres to its cloud while it is only called, as Blizzard.cpp will have it,
	constexpr float BlizzardCloudLow = 2.5f;      // and under a roof
	constexpr uint64 BlizzardHowlKey = 0x424c0000ull;
	constexpr uint64 BlizzardHailKey = 0x424d0000ull;

	float BlizzardEase(float T) { return FMath::SmoothStep(0.0f, 1.0f, T); }

	FVector BlizzardSun(const UMaterialInstanceDynamic& Material)
	{
		FLinearColor Sun(0.0f, 0.0f, 1.0f);
		Material.GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Sun")), Sun);
		return FVector(Sun.R, Sun.G, Sun.B);
	}

	/** A coat cut out of a sheet (fur, manes) would show the cards it is on. */
	bool BlizzardTakesCoat(const USkeletalMeshComponent& Mesh)
	{
		for (int32 I = 0; I < Mesh.GetNumMaterials(); ++I)
		{
			const UMaterialInterface* One = Mesh.GetMaterial(I);
			if (One && One->GetBlendMode() != BLEND_Opaque)
			{
				return false;
			}
		}
		return true;
	}
}

bool UBlizzardSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBlizzardSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBlizzardSubsystem, STATGROUP_Tickables);
}

void UBlizzardSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UBlizzardSubsystem::OnSimEvent);
	}
}

void UBlizzardSubsystem::Deinitialize()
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

void UBlizzardSubsystem::Drop(FLook& Look)
{
	if (UStaticMeshComponent* Mesh = Look.Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	if (UDecalComponent* Ground = Look.Ground.Get())
	{
		Ground->DestroyComponent();
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& Lump : Look.Shade)
	{
		if (UStaticMeshComponent* Mesh = Lump.Get())
		{
			Mesh->DestroyComponent();
		}
	}
}

void UBlizzardSubsystem::Forget()
{
	for (FLook& Look : Looks)
	{
		Drop(Look);
	}
	Looks.Reset();
	for (const TPair<uint32, FIcedAnimal>& Pair : Animals)
	{
		USkeletalMeshComponent* Mesh = Pair.Value.Mesh.Get();
		if (Mesh && Mesh->GetOverlayMaterial() == Pair.Value.Material.Get())
		{
			Mesh->SetOverlayMaterial(nullptr);
		}
	}
	Animals.Reset();
	for (UInstancedStaticMeshComponent* Mesh : HailMeshes)
	{
		if (Mesh)
		{
			Mesh->ClearInstances();
		}
	}
}

bool UBlizzardSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		const auto Material = [](const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); };
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		StormMaterial = Material(SpellFxData::BlizzardMaterial);
		RimeMaterial = Material(SpellFxData::BlizzardGroundMaterial);
		BitMaterial = Material(SpellFxData::IceBitMaterial);
		BodyMaterial = Material(TEXT("/Game/Rim3D/Generated/Blood/M_GrimeOverlay.M_GrimeOverlay"));
		if (!StormMaterial || !RimeMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step blizzard-art): a blizzard freezes but can't be seen"), SpellFxData::BlizzardMaterial);
		}
	}
	return Cube && Sphere && StormMaterial && RimeMaterial;
}

bool UBlizzardSubsystem::EnsureScene()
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("BlizzardRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	for (int32 Which = 0; BitMaterial && Which < BlizzardHailShapes; ++Which)
	{
		UStaticMesh* Shape = UFrostSubsystem::MakeSplinter(this, BitMaterial, Which);
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(Shape);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->SetupAttachment(Root);
		Mesh->RegisterComponent();
		HailShapes.Add(Shape);
		HailMeshes.Add(Mesh);
	}
	HailPlaces.SetNum(HailMeshes.Num());
	return true;
}

float UBlizzardSubsystem::GetRime(colony::Entity Thing) const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return 0.0f;
	}
	const std::vector<colony::Chilled>& All = Source->GetCurrentSnapshot().chilled;
	if (All.empty())
	{
		return 0.0f;
	}
	const auto At = std::lower_bound(All.begin(), All.end(), Thing, [](const colony::Chilled& One, colony::Entity Id) { return One.thing < Id; });
	return At != All.end() && At->thing == Thing ? FMath::Clamp(At->slow / colony::blizzard::kFrosted, 0.0f, 1.0f) : 0.0f;
}

void UBlizzardSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type != colony::EventType::Spell || !Event.def.valid())
	{
		return;
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sim || !Sounds || Sim->blizzards().numbers(Sim->defs().get(Event.def).defName()) == nullptr)
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	if (Event.message == "open")
	{
		++Stats.Opened;
		Sounds->PlayCue(TEXT("Spell_BlizzardBreak"), At + FVector(0.0, 0.0, 300.0));
		Sounds->PlayCue(TEXT("Spell_BlizzardFreeze"), At);
		if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			const double Far = PC && PC->PlayerCameraManager ? FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) * 0.01 : 100.0;
			if (Far < 40.0)
			{
				Feel->AddShake(0.45f * static_cast<float>(1.0 - Far / 40.0), 0.7f, 9.0f);
			}
		}
	}
	else if (Event.message == "close")
	{
		Sounds->PlayCue(TEXT("Spell_BlizzardThaw"), At);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// From the sim

/** Its cloud draws together while it is called; let go of too early, it comes apart. */
void UBlizzardSubsystem::Gather(const USimSubsystem& Source, float Delta)
{
	const colony::Sim& Sim = *Source.GetSim();
	for (const colony::SpellCastView& Cast : Source.GetCurrentSnapshot().spellCasts)
	{
		if (Cast.kind != static_cast<uint8>(colony::AbilityKind::Blizzard) || Cast.phase != static_cast<uint8>(colony::SpellPhase::Charge))
		{
			continue;
		}
		const uint32 Caster = static_cast<uint32>(Cast.caster);
		FLook* Look = Looks.FindByPredicate([Caster](const FLook& One) { return One.Storm.id == 0 && One.Caster == Caster; });
		if (!Look)
		{
			Look = &Looks.AddDefaulted_GetRef();
			Look->Caster = Caster;
			Look->Seed = static_cast<float>((Caster * 7919u + static_cast<uint32>(FMath::Abs(Cast.spotX * 13.0f + Cast.spotY * 31.0f))) % 97u) / 97.0f;
			if (const colony::BlizzardNumbers* Numbers = Cast.ability.valid() ? Sim.blizzards().numbers(Sim.defs().get(Cast.ability).defName()) : nullptr)
			{
				Look->Storm.radius = Numbers->radius;
			}
			const colony::ThingView* Who = Source.GetCurrentSnapshot().find(Cast.caster);
			Look->Storm.level = Who ? Who->level : 0;
			Look->Storm.x = Cast.spotX;
			Look->Storm.y = Cast.spotY;
			Look->Storm.z = Cast.spotZ;
			const colony::CellPos Cell{FMath::FloorToInt32(Cast.spotX), FMath::FloorToInt32(Cast.spotY), Look->Storm.level};
			Look->Storm.high = Sim.map().inBounds(Cell) && Sim.map().roof(Cell) != colony::Roof::None ? BlizzardCloudLow : BlizzardCloudHigh;
			Look->At = Source.GetWorldOrigin() + FVector(Cast.spotX, Cast.spotY, Cast.spotZ) * 100.0;
		}
		Look->bSeen = true;
		Look->Gather = FMath::Max(Look->Gather, BlizzardEase(FMath::Clamp(Cast.phaseT + Source.GetBlendAlpha() / 30.0f, 0.0f, 1.0f)));
		++Stats.GatherFrames;
	}
	for (FLook& Look : Looks)
	{
		if (Look.Storm.id == 0)
		{
			Look.Clock += Delta;
			// The arms come down between the end of the call and the first gust: it holds that long.
			if (!Look.bSeen)
			{
				Look.Age += Delta;
				Look.Gather = Look.Age < 0.7f && Look.Gather > 0.97f ? Look.Gather : FMath::Max(0.0f, Look.Gather - Delta / BlizzardLets);
				Look.bSeen = Look.Gather > 0.0f;
			}
		}
	}
}

/** The storms that blow, or thaw: all by the sim's own seconds. */
void UBlizzardSubsystem::Follow(const USimSubsystem& Source)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	for (const colony::Blizzard& Storm : Now.blizzards)
	{
		FLook* Look = Looks.FindByPredicate([&Storm](const FLook& One) { return One.Storm.id == Storm.id; });
		if (!Look)
		{
			// The cloud that drew together for it goes on turning.
			const uint32 Caster = static_cast<uint32>(Storm.caster);
			Look = Looks.FindByPredicate([&Storm, Caster](const FLook& One) { return One.Storm.id == 0 && One.Caster == Caster && FMath::Square(One.Storm.x - Storm.x) + FMath::Square(One.Storm.y - Storm.y) < 1.0f; });
			if (Look)
			{
				Look->Clock -= static_cast<float>(Storm.age) / colony::blizzard::kSteps;
			}
			else
			{
				Look = &Looks.AddDefaulted_GetRef();
				Look->Caster = Caster;
				Look->Seed = static_cast<float>(Storm.seed % 97u) / 97.0f;
				Look->Clock = 1.2f;  // out of a save
			}
			Look->Age = 0.0f;
		}
		// Between the last two steps, like everything else that moves.
		int32 Before = Storm.age;
		for (const colony::Blizzard& Old : Source.GetPreviousSnapshot().blizzards)
		{
			Before = Old.id == Storm.id ? Old.age : Before;
		}
		const float Was = Look->Age;
		Look->Storm = Storm;
		Look->At = Source.GetWorldOrigin() + FVector(Storm.x, Storm.y, Storm.z) * 100.0;
		Look->Age = FMath::Lerp(static_cast<float>(Before), static_cast<float>(Storm.age), Source.GetBlendAlpha()) / colony::blizzard::kSteps;
		Look->Clock += FMath::Max(0.0f, Look->Age - Was);
		const float Life = static_cast<float>(Storm.life) / colony::blizzard::kSteps;
		const float Thaw = static_cast<float>(Storm.thaw) / colony::blizzard::kSteps;
		Look->Strong = colony::blizzard::strength(Look->Age, Life);
		Look->Rime = colony::blizzard::rime(Look->Age, Life, Thaw);
		Look->Gather = FMath::Max(Look->Age < 0.5f ? Look->Gather : 0.0f, BlizzardEase(FMath::Clamp(0.5f + Look->Age, 0.0f, 1.0f))) * (1.0f - BlizzardEase(FMath::Clamp((Look->Age - Life + 0.3f) / 2.4f, 0.0f, 1.0f)));
		Look->bSeen = true;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The storm

/** The cells its wind gets to as a picture. Outside its circle, where the sim doesn't ask, a cell is as open as the nearest one inside. */
UTexture2D* UBlizzardSubsystem::PaintOpen(const std::vector<uint8_t>& Cells, int32 Half, float Radius, float X, float Y, UTexture2D* Picture, FLinearColor& OutOpenAt)
{
	const int32 Wide = 2 * Half + 1;
	if (Cells.size() != static_cast<size_t>(Wide * Wide))
	{
		return nullptr;
	}
	TArray<FColor> Dots;
	Dots.SetNum(Wide * Wide);
	const float Inner = Radius - 0.75f;
	const float MidX = X - FMath::Floor(X) + static_cast<float>(Half);
	const float MidY = Y - FMath::Floor(Y) + static_cast<float>(Half);
	for (int32 DotY = 0; DotY < Wide; ++DotY)
	{
		for (int32 DotX = 0; DotX < Wide; ++DotX)
		{
			FVector2f Out(static_cast<float>(DotX) + 0.5f - MidX, static_cast<float>(DotY) + 0.5f - MidY);
			const float Far = Out.Size();
			if (Far > Inner)
			{
				Out *= Inner / Far;
			}
			const int32 FromX = FMath::Clamp(FMath::FloorToInt32(MidX + Out.X), 0, Wide - 1);
			const int32 FromY = FMath::Clamp(FMath::FloorToInt32(MidY + Out.Y), 0, Wide - 1);
			const uint8 Much = Cells[static_cast<size_t>(FromY * Wide + FromX)] != 0 ? 255 : 0;
			Dots[DotY * Wide + DotX] = FColor(Much, Much, Much, 255);
		}
	}
	if (!Picture || Picture->GetSizeX() != Wide)
	{
		Picture = UTexture2D::CreateTransient(Wide, Wide, PF_B8G8R8A8);
		Picture->SRGB = false;
		Picture->Filter = TF_Bilinear;
		Picture->AddressX = TA_Clamp;
		Picture->AddressY = TA_Clamp;
	}
	FTexture2DMipMap& Mip = Picture->GetPlatformData()->Mips[0];
	if (void* Into = Mip.BulkData.Lock(LOCK_READ_WRITE))
	{
		FMemory::Memcpy(Into, Dots.GetData(), static_cast<SIZE_T>(Dots.Num()) * sizeof(FColor));
	}
	Mip.BulkData.Unlock();
	Picture->UpdateResource();
	OutOpenAt = FLinearColor(MidX, MidY, 1.0f / static_cast<float>(Wide));
	return Picture;
}

void UBlizzardSubsystem::ShowOpen(FLook& Look)
{
	const colony::Blizzard& Storm = Look.Storm;
	UMaterialInstanceDynamic* Materials[] = {Look.Material.Get(), Look.GroundMaterial.Get()};
	if (Storm.cells == Look.OpenCells || !Materials[0] || !Materials[1])
	{
		return;
	}
	FLinearColor OpenAt;
	UTexture2D* Picture = PaintOpen(Storm.cells, Storm.half(), Storm.radius, Storm.x, Storm.y, Look.Open.Get(), OpenAt);
	if (!Picture)
	{
		return;
	}
	Look.OpenCells = Storm.cells;
	if (Look.Open.Get() != Picture)
	{
		Look.Open.Reset(Picture);
	}
	for (UMaterialInstanceDynamic* Material : Materials)
	{
		Material->SetTextureParameterValue(TEXT("Open"), Picture);
		Material->SetVectorParameterValue(TEXT("OpenAt"), OpenAt);
	}
}

void UBlizzardSubsystem::DrawGround(FLook& Look)
{
	UDecalComponent* Ground = Look.Ground.Get();
	if (!Ground)
	{
		Ground = NewObject<UDecalComponent>(Holder);
		Ground->SetMobility(EComponentMobility::Movable);
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(RimeMaterial, Ground);
		Ground->SetDecalMaterial(Own);
		// Its long way (X) looks down: a little into the ground, and as high as the storm.
		const double Up = static_cast<double>(FMath::Min(Look.Storm.high, 7.0f)) * 50.0;
		const double Wide = static_cast<double>(Look.Storm.radius) * 150.0;
		Ground->DecalSize = FVector(Up + 60.0, Wide, Wide);
		Ground->SortOrder = 20;
		Ground->FadeScreenSize = 0.0f;
		Ground->SetupAttachment(Holder->GetRootComponent());
		Ground->SetUsingAbsoluteLocation(true);
		Ground->SetUsingAbsoluteRotation(true);
		Ground->SetWorldLocationAndRotation(Look.At + FVector(0.0, 0.0, Up), FRotator(-90.0, 0.0, 0.0));
		Ground->RegisterComponent();
		Own->SetVectorParameterValue(TEXT("Middle"), FLinearColor(static_cast<float>(Look.At.X), static_cast<float>(Look.At.Y), static_cast<float>(Look.At.Z)));
		Own->SetScalarParameterValue(TEXT("Radius"), Look.Storm.radius);
		Own->SetScalarParameterValue(TEXT("Seed"), Look.Seed);
		Look.Ground = Ground;
		Look.GroundMaterial = Own;
	}
	if (UMaterialInstanceDynamic* Own = Look.GroundMaterial.Get())
	{
		Own->SetScalarParameterValue(TEXT("Rime"), Look.Rime);
	}
	Ground->SetVisibility(Look.Rime > 0.002f);
}

/** What keeps the sun off the ground under it: lumps nobody sees, turning as the cloud does. */
void UBlizzardSubsystem::DrawShade(FLook& Look, const FVector& ToSun)
{
	const bool bWanted = Look.Gather > 0.02f && ToSun.Z > 0.05 && Look.Storm.high > 4.0f;
	for (int32 I = 0; I < BlizzardShades; ++I)
	{
		UStaticMeshComponent* Mesh = Look.Shade[I].Get();
		if (!Mesh)
		{
			if (!bWanted)
			{
				continue;
			}
			Mesh = NewObject<UStaticMeshComponent>(Holder);
			Mesh->SetStaticMesh(Sphere);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(true);
			Mesh->bCastHiddenShadow = true;
			Mesh->SetHiddenInGame(true);
			Mesh->bVisibleInRayTracing = false;
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->bAffectDynamicIndirectLighting = false;
			Mesh->SetupAttachment(Holder->GetRootComponent());
			Mesh->SetUsingAbsoluteLocation(true);
			Mesh->SetUsingAbsoluteScale(true);
			Mesh->RegisterComponent();
			Look.Shade[I] = Mesh;
		}
		Mesh->SetCastHiddenShadow(bWanted);
		if (bWanted)
		{
			// One in the middle, the others round it.
			const float Turn = 0.55f * Look.Clock + UE_TWO_PI * static_cast<float>(I) / static_cast<float>(BlizzardShades - 1) + 5.0f * Look.Seed;
			const float Out = I == 0 ? 0.0f : Look.Storm.radius * 0.62f;
			const float Big = Look.Storm.radius * (I == 0 ? 1.7f : 1.15f + 0.15f * static_cast<float>(I % 3)) * Look.Gather;
			Mesh->SetWorldLocation(Look.At + FVector(FMath::Cos(Turn) * Out, FMath::Sin(Turn) * Out, Look.Storm.high + 1.2f) * 100.0);
			Mesh->SetWorldScale3D(FVector(Big, Big, 0.8f * Look.Gather));
		}
	}
}

void UBlizzardSubsystem::Draw(const USimSubsystem& Source, FLook& Look, bool bFull)
{
	const float Radius = Look.Storm.radius;
	const float High = Look.Storm.high;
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
		Mesh->TranslucencySortPriority = 1;
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(StormMaterial, Mesh);
		Mesh->SetMaterial(0, Own);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteScale(true);
		// As far as BlizzardLook looks for it.
		const double Tall = static_cast<double>(High + FMath::Min(3.6f, 0.5f * High) * 1.25f) + 0.6;
		const double Wide = static_cast<double>(Radius) * 3.55;
		Mesh->SetWorldTransform(FTransform(FQuat::Identity, Look.At + FVector(0.0, 0.0, (Tall * 0.5 - 0.4) * 100.0), FVector(Wide, Wide, Tall)));
		Mesh->RegisterComponent();
		Own->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, static_cast<float>(Tall * 0.5 - 0.4)));
		Own->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Wide), static_cast<float>(Wide), static_cast<float>(Tall)));
		Own->SetScalarParameterValue(TEXT("Radius"), Radius);
		Own->SetScalarParameterValue(TEXT("High"), High);
		Own->SetScalarParameterValue(TEXT("Seed"), Look.Seed);
		Look.Mesh = Mesh;
		Look.Material = Own;
	}
	UMaterialInstanceDynamic* Material = Look.Material.Get();
	if (!Material)
	{
		return;
	}
	if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Gas->SetDaylight(*Material, FQuat::Identity);
	}
	Material->SetScalarParameterValue(TEXT("Strong"), Look.Strong);
	Material->SetScalarParameterValue(TEXT("Gather"), Look.Gather);
	Material->SetScalarParameterValue(TEXT("Rime"), Look.Rime);
	Material->SetScalarParameterValue(TEXT("Clock"), Look.Clock);
	Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GBlizzardSteps.GetValueOnGameThread() * (bFull ? 1.0f : 0.5f), 12.0f, 90.0f));
	const bool bShown = Look.Gather > 0.005f || Look.Strong > 0.005f;
	Mesh->SetVisibility(bShown);
	Stats.StormFrames += bShown && Look.Storm.id != 0 ? 1 : 0;
	DrawGround(Look);
	DrawShade(Look, BlizzardSun(*Material));
	ShowOpen(Look);
}

void UBlizzardSubsystem::DrawHail(const USimSubsystem& Source, const TArray<FLook*>& Near)
{
	const colony::Map& Map = Source.GetSim()->map();
	for (TArray<FTransform>& Places : HailPlaces)
	{
		Places.Reset();
	}
	const int32 Many = FMath::FloorToInt32(static_cast<float>(BlizzardIce::Many) * FMath::Clamp(GBlizzardHail.GetValueOnGameThread(), 0.0f, 1.0f));
	for (const FLook* Look : Near)
	{
		const colony::Blizzard& Storm = Look->Storm;
		const float Life = static_cast<float>(Storm.life) / colony::blizzard::kSteps;
		const float Thaw = static_cast<float>(Storm.thaw) / colony::blizzard::kSteps;
		for (int32 I = 0; I < Many; ++I)
		{
			const BlizzardIce::FBit Bit = BlizzardIce::At(I, Look->Age, Storm.radius, Life, Thaw, Storm.seed);
			if (Bit.Size <= 0.0f || HailPlaces.IsEmpty())
			{
				continue;
			}
			const float X = Storm.x + Bit.GX;
			const float Y = Storm.y + Bit.GY;
			const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), Storm.level};
			// It falls where the wind blows, on top of what stands there.
			if (!Map.inBounds(Cell) || !Source.GetSim()->blizzards().inside(Storm, X, Y, Storm.level))
			{
				continue;
			}
			const float Floor = Map.heightAt(X, Y, colony::Map::footLevel(Storm.level)) + 0.1f * static_cast<float>(Map.obstacleDm(Cell));
			const FVector At = Source.GetWorldOrigin() + FVector(static_cast<double>(Storm.x + Bit.X), static_cast<double>(Storm.y + Bit.Y), static_cast<double>(Floor + Bit.Z)) * 100.0;
			const double Long = static_cast<double>(Bit.Size) * 100.0 / static_cast<double>(BlizzardHalfSplinter);
			HailPlaces[Bit.Shape % HailPlaces.Num()].Emplace(FQuat(FVector(Bit.AX, Bit.AY, Bit.AZ), static_cast<double>(Bit.Turn)), At, FVector(Long, Long * static_cast<double>(Bit.Slim), Long * static_cast<double>(Bit.Slim)));
		}
	}
	int32 Drawn = 0;
	for (int32 Which = 0; Which < HailMeshes.Num(); ++Which)
	{
		UInstancedStaticMeshComponent* Mesh = HailMeshes[Which];
		const TArray<FTransform>& Places = HailPlaces[Which];
		Drawn += Places.Num();
		if (Mesh->GetInstanceCount() != Places.Num())
		{
			Mesh->ClearInstances();
			if (!Places.IsEmpty())
			{
				Mesh->AddInstances(Places, false, true);
			}
		}
		else if (!Places.IsEmpty())
		{
			Mesh->BatchUpdateInstancesTransforms(0, Places, true, true, true);
		}
	}
	Stats.MostHail = FMath::Max(Stats.MostHail, Drawn);
}

// ---------------------------------------------------------------------------------------------------------------------
// Whoever stands in it

void UBlizzardSubsystem::Brace(const USimSubsystem& Source)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	USpellSubsystem* Spells = GetWorld()->GetSubsystem<USpellSubsystem>();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const UFrostSubsystem* Frost = GetWorld()->GetSubsystem<UFrostSubsystem>();
	const URootsSubsystem* Roots = GetWorld()->GetSubsystem<URootsSubsystem>();
	for (const colony::Chilled& One : Now.chilled)
	{
		Stats.MostRime = FMath::Max(Stats.MostRime, One.slow / colony::blizzard::kFrosted);
		if (!One.inside || !Spells || !Pawns)
		{
			continue;
		}
		const ASimPawnActor* Actor = Pawns->FindPawn(One.thing);
		const colony::ThingView* View = Now.find(One.thing);
		const bool bCasts = std::any_of(Now.spellCasts.begin(), Now.spellCasts.end(), [&One](const colony::SpellCastView& Cast) { return Cast.caster == One.thing; });
		if (!Actor || !View || View->dead || View->downed || Actor->IsRagdoll() || bCasts || (Frost && (Frost->IsStiff(One.thing) || Frost->IsCaught(One.thing))) || (Roots && Roots->IsStiff(One.thing)))
		{
			continue;
		}
		for (const FLook& Look : Looks)
		{
			const colony::Blizzard& Storm = Look.Storm;
			if (Storm.id == 0 || !Storm.blows() || !Source.GetSim()->blizzards().inside(Storm, View->x, View->y, View->level))
			{
				continue;
			}
			float Wind[3];
			colony::blizzard::windAt(View->x - Storm.x, View->y - Storm.y, 1.4f, Storm.radius, Storm.high, Look.Age, FMath::Max(Look.Strong, 0.05f), Storm.seed, Wind);
			// Towards where it comes from.
			const FVector Into = FVector(-Wind[0], -Wind[1], 0.0).GetSafeNormal(UE_SMALL_NUMBER, Actor->GetActorForwardVector());
			colony::cast::Input In;
			In.kind = colony::cast::Kind::Braced;
			In.power = FMath::Clamp(One.slow / colony::blizzard::kFrosted, 0.0f, 1.0f);
			In.armed = View->weapon.valid() && View->hands != 2;
			In.way = BodyTubes::V(FVector(FVector::DotProduct(Into, Actor->GetActorForwardVector()), FVector::DotProduct(Into, Actor->GetActorRightVector()), 0.0));
			Spells->CastWith(One.thing, In);
			++Stats.BracedFrames;
			break;
		}
	}
}

/** Animals wear no dirt, so the rime on them is put on here (people's: UGrimeSubsystem). */
void UBlizzardSubsystem::IceAnimals(const USimSubsystem& Source)
{
	const USimAnimalSubsystem* Beasts = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	if (!Beasts || !BodyMaterial)
	{
		return;
	}
	for (const colony::Chilled& One : Source.GetCurrentSnapshot().chilled)
	{
		const uint32 Id = static_cast<uint32>(One.thing);
		const ASimAnimalActor* Actor = Beasts->FindAnimal(One.thing);
		if (!Actor || Animals.Contains(Id))
		{
			continue;
		}
		USkeletalMeshComponent* Mesh = Actor->FindComponentByClass<USkeletalMeshComponent>();
		if (!Mesh || Mesh->GetOverlayMaterial() || !BlizzardTakesCoat(*Mesh))
		{
			continue;
		}
		FIcedAnimal& Iced = Animals.Add(Id);
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(BodyMaterial, Mesh);
		Mesh->SetOverlayMaterial(Own);
		Iced.Mesh = Mesh;
		Iced.Material = Own;
	}
	for (auto It = Animals.CreateIterator(); It; ++It)
	{
		USkeletalMeshComponent* Mesh = It.Value().Mesh.Get();
		UMaterialInstanceDynamic* Own = It.Value().Material.Get();
		const float Rime = GetRime(static_cast<colony::Entity>(It.Key()));
		if (Mesh && Own && Rime > 0.0f && Mesh->GetOverlayMaterial() == Own)
		{
			Own->SetScalarParameterValue(TEXT("Rime"), Rime);
			continue;
		}
		if (Mesh && Mesh->GetOverlayMaterial() == Own)
		{
			Mesh->SetOverlayMaterial(nullptr);
		}
		It.RemoveCurrent();
	}
}

void UBlizzardSubsystem::Hear(const FLook& Look, const FVector& Eye, float DeltaTime)
{
	const FVector Middle = Look.At + FVector(0.0, 0.0, 150.0);
	const FVector Off(Eye.X - Middle.X, Eye.Y - Middle.Y, 0.0);
	const double Wide = static_cast<double>(Look.Storm.radius) * 100.0;
	if (USoundSubsystem* Sounds = Look.Strong > 0.03f ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr)
	{
		// From the nearest part of it.
		const FVector From = Middle + Off.GetSafeNormal() * FMath::Min(Off.Size(), Wide);
		Sounds->HoldLoop(TEXT("Spell_BlizzardHowl"), BlizzardHowlKey + (Look.Storm.id & 0xffffu), From, FMath::Sqrt(Look.Strong));
		Sounds->HoldLoop(TEXT("Spell_BlizzardHail"), BlizzardHailKey + (Look.Storm.id & 0xffffu), Look.At, 1.8f * Look.Strong);  // recorded some 7 dB under the wind
	}
	// In it, or close by, the view trembles.
	const float Near = static_cast<float>(1.0 - FMath::Clamp((Off.Size() - Wide * 0.8) / 600.0, 0.0, 1.0)) * Look.Strong;
	ShakeIn -= DeltaTime;
	if (UShooterFeelSubsystem* Feel = ShakeIn <= 0.0f && Near > 0.05f ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
	{
		ShakeIn = 0.35f;
		Feel->AddShake(0.16f * Near, 0.6f, 11.0f);
	}
}

void UBlizzardSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("blizzard");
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
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	const bool bCalled = std::any_of(Now.spellCasts.begin(), Now.spellCasts.end(), [](const colony::SpellCastView& Cast) { return Cast.kind == static_cast<uint8>(colony::AbilityKind::Blizzard); });
	if (!bCalled && Now.blizzards.empty() && Now.chilled.empty() && Looks.IsEmpty() && Animals.IsEmpty())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	// The sim's own time: it goes faster with the game and stands still with it.
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const float Delta = FMath::Min(DeltaTime, 0.25f) * Pace;
	for (FLook& Look : Looks)
	{
		Look.bSeen = false;
	}
	Gather(*Source, Delta);
	Follow(*Source);
	for (int32 I = Looks.Num() - 1; I >= 0; --I)
	{
		if (!Looks[I].bSeen)
		{
			Drop(Looks[I]);
			Looks.RemoveAt(I);
		}
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	if (IsReady() && EnsureScene())
	{
		// The nearest first: those get all of it.
		TArray<FLook*> Order;
		for (FLook& Look : Looks)
		{
			Order.Add(&Look);
		}
		Order.Sort([&Eye](const FLook& A, const FLook& B) { return FVector::DistSquared(A.At, Eye) < FVector::DistSquared(B.At, Eye); });
		TArray<FLook*> Hailing;
		int32 Blows = 0;
		for (FLook* Look : Order)
		{
			const double Far = FVector::Dist(Look->At, Eye);
			const bool bThick = Look->Gather > 0.005f || Look->Strong > 0.005f;
			const bool bFull = Blows < BlizzardFull && Far < BlizzardSight;
			Blows += bThick ? 1 : 0;
			Draw(*Source, *Look, bFull);
			if (Look->Storm.id != 0 && Far < BlizzardHailSight && Hailing.Num() < BlizzardFull)
			{
				Hailing.Add(Look);
			}
		}
		DrawHail(*Source, Hailing);
	}
	if (Pace > 0.0f)
	{
		for (const FLook& Look : Looks)
		{
			Hear(Look, Eye, DeltaTime);
		}
		Brace(*Source);
	}
	IceAnimals(*Source);
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
