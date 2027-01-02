#include "WaveSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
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
#include "MeshDescription.h"
#include "RHI.h"
#include "StaticMeshAttributes.h"

#include "FrameCost.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Waves.h"

#include <algorithm>
#include <map>
#include <utility>

namespace
{
	TAutoConsoleVariable<float> GWaveDrops(
		TEXT("Wave.Drops"), 1.0f, TEXT("How many of a crushing wave's drops are drawn, times the usual (0 none, 1 all)."), ECVF_Default);
	TAutoConsoleVariable<float> GWaveSteps(
		TEXT("Wave.Steps"), 40.0f, TEXT("Steps the eye takes through a crushing wave's mist (16 rough, 40 as made, 90 at most)."), ECVF_Default);

	constexpr float WaveStep = 1.0f / 30.0f;      // seconds to a step of the sim
	constexpr int32 WaveQuads = 288;              // along each side of its mesh: an eighth of a metre each
	constexpr double WaveSight = 30000.0;         // cm: past it only the water is drawn, no mist or drops
	constexpr double WaveDropSight = 7000.0;
	constexpr float WaveWetEvery = 1.0f;          // seconds between looks at how dry the ground is
	constexpr int32 WaveWetSide = 40;             // cells of ground to one decal
	constexpr int32 WaveWetMost = 24;
	constexpr uint64 WaveRoarKey = 0x57560000ull;
	constexpr uint64 WaveRunKey = 0x57570000ull;

	const FName WaveClockName(TEXT("Clock"));

	/** A flat square of a metre each way, its corner at nought: M_WaveWater lifts its dots. */
	UStaticMesh* WaveSheet(UObject* Outer, UMaterialInterface* Material)
	{
		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		const FPolygonGroupID Group = Description.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Water"));
		constexpr float Side = colony::wave::kCell * static_cast<float>(colony::wave::kSide) * 100.0f;
		constexpr int32 Across = WaveQuads + 1;
		Description.ReserveNewVertices(Across * Across);
		Description.ReserveNewVertexInstances(Across * Across);
		Description.ReserveNewTriangles(WaveQuads * WaveQuads * 2);
		TArray<FVertexInstanceID> Corners;
		Corners.Reserve(Across * Across);
		for (int32 Y = 0; Y < Across; ++Y)
		{
			for (int32 X = 0; X < Across; ++X)
			{
				const FVector2f Uv(static_cast<float>(X) / WaveQuads, static_cast<float>(Y) / WaveQuads);
				const FVertexID Vertex = Description.CreateVertex();
				Attributes.GetVertexPositions()[Vertex] = FVector3f(Uv.X * Side, Uv.Y * Side, 0.0f);
				const FVertexInstanceID Corner = Description.CreateVertexInstance(Vertex);
				Attributes.GetVertexInstanceNormals()[Corner] = FVector3f::UpVector;
				Attributes.GetVertexInstanceTangents()[Corner] = FVector3f::ForwardVector;
				Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
				Attributes.GetVertexInstanceUVs().Set(Corner, 0, Uv);
				Corners.Add(Corner);
			}
		}
		for (int32 Y = 0; Y < WaveQuads; ++Y)
		{
			for (int32 X = 0; X < WaveQuads; ++X)
			{
				const int32 I = Y * Across + X;
				Description.CreateTriangle(Group, {Corners[I], Corners[I + Across], Corners[I + 1]});
				Description.CreateTriangle(Group, {Corners[I + 1], Corners[I + Across], Corners[I + Across + 1]});
			}
		}
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, FName(TEXT("Water"))));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Params.bMarkPackageDirty = false;
		Params.bCommitMeshDescription = false;
		// It stands up to this far over where it lies, and leans over its rim.
		Mesh->SetPositiveBoundsExtension(FVector(300.0, 300.0, 1400.0));
		Mesh->SetNegativeBoundsExtension(FVector(300.0, 300.0, 1400.0));
		Mesh->BuildFromMeshDescriptions({&Description}, Params);
		return Mesh;
	}

	UTexture2D* WavePicture(int32 Side)
	{
		UTexture2D* Picture = UTexture2D::CreateTransient(Side, Side, PF_A32B32G32R32F);
		Picture->SRGB = false;
		Picture->Filter = TF_Bilinear;
		Picture->AddressX = TA_Clamp;
		Picture->AddressY = TA_Clamp;
		Picture->NeverStream = true;
		FTexture2DMipMap& Mip = Picture->GetPlatformData()->Mips[0];
		if (void* Into = Mip.BulkData.Lock(LOCK_READ_WRITE))
		{
			FMemory::Memzero(Into, static_cast<SIZE_T>(Side) * static_cast<SIZE_T>(Side) * sizeof(FVector4f));
		}
		Mip.BulkData.Unlock();
		Picture->UpdateResource();
		return Picture;
	}

	/** Takes the dots over. */
	void WaveSend(UTexture2D& Picture, int32 Side, TArray<FVector4f>* Dots)
	{
		if (!Picture.GetResource())
		{
			delete Dots;
			return;
		}
		const FUpdateTextureRegion2D* const Region = new FUpdateTextureRegion2D(0, 0, 0, 0, static_cast<uint32>(Side), static_cast<uint32>(Side));
		Picture.UpdateTextureRegions(0, 1, Region, static_cast<uint32>(Side) * sizeof(FVector4f), sizeof(FVector4f), reinterpret_cast<uint8*>(Dots->GetData()),
			[Dots](uint8*, const FUpdateTextureRegion2D* Regions)
			{
				delete Dots;
				delete Regions;
			});
	}

	void WaveMix(const std::vector<WaveDress::FTexel>& A, const std::vector<WaveDress::FTexel>& B, float T, std::vector<WaveDress::FTexel>& Out)
	{
		Out.resize(B.size());
		for (size_t I = 0; I < B.size(); ++I)
		{
			const WaveDress::FTexel& P = A.size() == B.size() ? A[I] : B[I];
			const WaveDress::FTexel& Q = B[I];
			Out[I].X = P.X + (Q.X - P.X) * T;
			Out[I].Y = P.Y + (Q.Y - P.Y) * T;
			Out[I].Z = P.Z + (Q.Z - P.Z) * T;
			Out[I].W = P.W + (Q.W - P.W) * T;
		}
	}

	TArray<FVector4f>* WaveCopy(const std::vector<WaveDress::FTexel>& From)
	{
		static_assert(sizeof(WaveDress::FTexel) == sizeof(FVector4f), "a dot is four floats");
		return new TArray<FVector4f>(reinterpret_cast<const FVector4f*>(From.data()), static_cast<int32>(From.size()));
	}

	WaveDress::FWater WaveOf(const colony::Wave& Wave)
	{
		WaveDress::FWater Water;
		Water.H = Wave.water.h.data();
		Water.MX = Wave.water.mx.data();
		Water.MY = Wave.water.my.data();
		Water.Bed = Wave.water.bed.data();
		Water.Foam = Wave.water.foam.data();
		Water.Ground = Wave.water.ground.data();
		Water.Side = colony::wave::kSide;
		Water.Cell = colony::wave::kCell;
		return Water;
	}
}

bool UWaveSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWaveSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWaveSubsystem, STATGROUP_Tickables);
}

void UWaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UWaveSubsystem::OnSimEvent);
	}
}

void UWaveSubsystem::Deinitialize()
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

void UWaveSubsystem::Drop(FLook& Look)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Held : {Look.Mesh, Look.Spray})
	{
		if (UStaticMeshComponent* Mesh = Held.Get())
		{
			Mesh->DestroyComponent();
		}
	}
}

void UWaveSubsystem::Forget()
{
	for (FLook& Look : Looks)
	{
		Drop(Look);
	}
	Looks.Reset();
	for (const FWet& Wet : Wets)
	{
		if (UDecalComponent* Decal = Wet.Decal.Get())
		{
			Decal->DestroyComponent();
		}
	}
	Wets.Reset();
	WetChanges = 0;
	WetIn = 0.0f;
	if (DropMesh)
	{
		DropMesh->ClearInstances();
	}
}

bool UWaveSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		const auto Material = [](const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); };
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		WaterMaterial = Material(SpellFxData::WaveWaterMaterial);
		SprayLook = Material(SpellFxData::WaveSprayMaterial);
		DropMaterial = Material(SpellFxData::WaveDropMaterial);
		WetMaterial = Material(SpellFxData::WaveWetMaterial);
		if (!WaterMaterial || !SprayLook)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step wave-art): a crushing wave pushes but can't be seen"), SpellFxData::WaveWaterMaterial);
		}
	}
	return Cube && Sphere && WaterMaterial && SprayLook;
}

bool UWaveSubsystem::EnsureScene()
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("WaveRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Sheet = WaveSheet(this, WaterMaterial);
	if (DropMaterial)
	{
		DropMesh = NewObject<UInstancedStaticMeshComponent>(Holder);
		DropMesh->SetStaticMesh(Sphere);
		DropMesh->SetMaterial(0, DropMaterial);
		DropMesh->SetMobility(EComponentMobility::Movable);
		DropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DropMesh->SetGenerateOverlapEvents(false);
		DropMesh->SetCanEverAffectNavigation(false);
		DropMesh->SetCastShadow(false);
		DropMesh->bReceivesDecals = false;
		DropMesh->bVisibleInRayTracing = false;
		DropMesh->bAffectDistanceFieldLighting = false;
		DropMesh->SetupAttachment(Root);
		DropMesh->RegisterComponent();
	}
	return true;
}

UStaticMeshComponent* UWaveSubsystem::NewMesh(UStaticMesh* Shape, UMaterialInterface* Material)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Shape);
	Mesh->SetMaterial(0, Material);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	return Mesh;
}

void UWaveSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type != colony::EventType::Spell || !Event.def.valid())
	{
		return;
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sim || !Sounds || Sim->waves().numbers(Sim->defs().get(Event.def).defName()) == nullptr)
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const float Far = PC && PC->PlayerCameraManager ? static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) * 0.01) : 100.0f;
	UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>();
	if (Event.message == "rise")
	{
		++Stats.Risen;
		Sounds->PlayCue(TEXT("Spell_WaveRise"), At);
		if (Feel && Far < 40.0f)
		{
			Feel->AddShake(0.50f * (1.0f - Far / 40.0f), 0.8f, 7.0f);
		}
	}
	else if (Event.message == "slam")
	{
		++Stats.Slams;
		// A long wall is struck all along at once: one crash for it, not twenty.
		if (SplashIn <= 0.0f)
		{
			SplashIn = 0.18f;
			Sounds->PlayCue(TEXT("Spell_WaveSlam"), At);
			if (Feel && Far < 50.0f)
			{
				Feel->AddShake(0.85f * (1.0f - Far / 50.0f), 0.5f, 13.0f);
			}
		}
	}
	else if (Event.message == "struck")
	{
		Sounds->PlayCue(TEXT("Spell_WaveStrike"), At);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// From the sim

void UWaveSubsystem::Follow(const USimSubsystem& Source, float Delta)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	const colony::Snapshot& Before = Source.GetPreviousSnapshot();
	for (const colony::Wave& Wave : Now.waves)
	{
		if (!Wave.water.ready())
		{
			continue;
		}
		FLook* Look = Looks.FindByPredicate([&Wave](const FLook& One) { return One.Id == Wave.id; });
		if (!Look)
		{
			Look = &Looks.AddDefaulted_GetRef();
			Look->Id = Wave.id;
			Look->Seed = static_cast<float>((Wave.id * 37u) % 97u) / 97.0f;
			Look->Corner = FVector2f(Wave.water.x0, Wave.water.y0);
			if (const colony::WaveNumbers* Numbers = Source.GetSim()->waves().numbers(Wave.ability))
			{
				Look->High = FMath::Max(0.3f, Numbers->shape.high);
				Look->Speed = FMath::Max(1.0f, Numbers->shape.speed);
			}
			float Low = TNumericLimits<float>::Max();
			for (size_t I = 0; I < Wave.water.bed.size(); ++I)
			{
				Low = Wave.water.ground[I] != colony::wave::Away ? FMath::Min(Low, Wave.water.bed[I]) : Low;
			}
			Look->Base = Low < 1.0e9f ? Low : 0.0f;
		}
		const colony::Wave* Old = nullptr;
		for (const colony::Wave& One : Before.waves)
		{
			Old = One.id == Wave.id && One.water.ready() ? &One : Old;
		}
		if (Look->Painted != Wave.age)
		{
			// The step that was the newest is the older one now.
			if (Old && Look->Painted == Old->age)
			{
				std::swap(Look->Was, Look->Now);
			}
			else if (Old)
			{
				WaveDress::Paint(WaveOf(*Old), Look->Was);
			}
			WaveDress::Paint(WaveOf(Wave), Look->Now, Old ? &Look->Was : nullptr);
			if (!Old)
			{
				Look->Was = Look->Now;
			}
			Look->Painted = Wave.age;
		}
		const float Blend = FMath::Clamp(Source.GetBlendAlpha(), 0.0f, 1.0f);
		Look->Age = FMath::Lerp(static_cast<float>(Old ? Old->age : Wave.age), static_cast<float>(Wave.age), Blend) * WaveStep;
		Look->Shown.Side = Look->Now.Side;
		WaveMix(Look->Was.Water, Look->Now.Water, Blend, Look->Shown.Water);
		WaveMix(Look->Was.Air, Look->Now.Air, Blend, Look->Shown.Air);
		Look->bSeen = true;

		// Where most of it is, for the ear.
		double SumX = 0.0, SumY = 0.0, SumZ = 0.0, Weight = 0.0, Thin = 0.0;
		float Highest = 0.0f;
		const int32 Side = Look->Shown.Side;
		for (int32 I = 0; I < Side * Side; ++I)
		{
			const WaveDress::FTexel& Dot = Look->Shown.Water[static_cast<size_t>(I)];
			if (Dot.X < 0.03f)
			{
				continue;
			}
			const double Speed = FMath::Sqrt(static_cast<double>(Dot.Y * Dot.Y + Dot.Z * Dot.Z));
			const double Much = static_cast<double>(Dot.X * Dot.X) * Speed;
			SumX += Much * (I % Side);
			SumY += Much * (I / Side);
			SumZ += Much * static_cast<double>(Look->Shown.Air[static_cast<size_t>(I)].X);
			Weight += Much;
			Thin += FMath::Min(1.0, Speed * 0.5) * (Dot.X < 0.6f ? 1.0 : 0.0);
			Highest = FMath::Max(Highest, Dot.X);
		}
		Stats.Highest = FMath::Max(Stats.Highest, Highest);
		if (Weight > 0.01)
		{
			const double Cell = static_cast<double>(colony::wave::kCell);
			Look->Crest = Source.GetWorldOrigin() + FVector(Look->Corner.X + (SumX / Weight + 0.5) * Cell, Look->Corner.Y + (SumY / Weight + 0.5) * Cell, SumZ / Weight + 1.0) * 100.0;
		}
		Look->Force = FMath::Clamp(static_cast<float>(Weight / 2500.0), 0.0f, 1.0f);
		Look->Runs = FMath::Clamp(static_cast<float>(Thin / 500.0), 0.0f, 1.0f);
		if (Delta > 0.0f)
		{
			// Drops fly by themselves; a slow frame takes a few strides.
			const int32 Strides = FMath::Clamp(FMath::CeilToInt32(Delta * 30.0f), 1, 6);
			for (int32 I = 0; I < Strides; ++I)
			{
				Look->Drops.Step(Look->Shown, colony::wave::kCell, Look->High, Delta / static_cast<float>(Strides));
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The water

void UWaveSubsystem::Draw(const USimSubsystem& Source, FLook& Look)
{
	const float Wide = colony::wave::kCell * static_cast<float>(colony::wave::kSide);
	const int32 Side = colony::wave::kSide;
	const FVector Corner = Source.GetWorldOrigin() + FVector(Look.Corner.X, Look.Corner.Y, Look.Base) * 100.0;
	if (!Look.Mesh.IsValid())
	{
		Look.Water.Reset(WavePicture(Side));
		Look.Air.Reset(WavePicture(Side));
		UStaticMeshComponent* Mesh = NewMesh(Sheet, WaterMaterial);
		UStaticMeshComponent* Spray = NewMesh(Cube, SprayLook);
		Spray->TranslucencySortPriority = 1;
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(WaterMaterial, Mesh);
		UMaterialInstanceDynamic* Mist = UMaterialInstanceDynamic::Create(SprayLook, Spray);
		Mesh->SetMaterial(0, Own);
		Spray->SetMaterial(0, Mist);
		for (UMaterialInstanceDynamic* One : {Own, Mist})
		{
			One->SetTextureParameterValue(TEXT("WvWater"), Look.Water.Get());
			One->SetTextureParameterValue(TEXT("WvAir"), Look.Air.Get());
			One->SetVectorParameterValue(TEXT("Shape"), FLinearColor(Look.High, Look.Speed, Wide));
			One->SetScalarParameterValue(TEXT("Seed"), Look.Seed);
		}
		Own->SetScalarParameterValue(TEXT("Base"), Look.Base);
		Mesh->SetWorldLocation(Corner);
		Mesh->RegisterComponent();
		Spray->RegisterComponent();
		Look.Mesh = Mesh;
		Look.Material = Own;
		Look.Spray = Spray;
		Look.SprayMaterial = Mist;
	}
	UMaterialInstanceDynamic* Own = Look.Material.Get();
	UMaterialInstanceDynamic* Mist = Look.SprayMaterial.Get();
	UStaticMeshComponent* Spray = Look.Spray.Get();
	if (!Own || !Mist || !Spray || !Look.Water.IsValid() || !Look.Air.IsValid())
	{
		return;
	}
	WaveSend(*Look.Water, Side, WaveCopy(Look.Shown.Water));
	WaveSend(*Look.Air, Side, WaveCopy(Look.Shown.Air));
	Own->SetScalarParameterValue(WaveClockName, Look.Age);
	Mist->SetScalarParameterValue(WaveClockName, Look.Age);
	++Stats.WaterFrames;

	// The box the mist can be in, as small as it is: that is what it costs.
	FBox3f Box(ForceInit);
	for (int32 I = 0; I < Side * Side; ++I)
	{
		const WaveDress::FTexel& Air = Look.Shown.Air[static_cast<size_t>(I)];
		if (Air.Y > 0.004f)
		{
			const float X = (static_cast<float>(I % Side) + 0.5f) * colony::wave::kCell, Y = (static_cast<float>(I / Side) + 0.5f) * colony::wave::kCell;
			Box += FVector3f(X, Y, Air.X);
			Box += FVector3f(X, Y, Air.X + Look.Shown.Water[static_cast<size_t>(I)].X + 3.2f);
		}
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const bool bMist = Box.IsValid && FVector::DistSquared(Eye, Look.Crest) < FMath::Square(WaveSight);
	Spray->SetVisibility(bMist);
	if (bMist)
	{
		Box = Box.ExpandBy(FVector3f(2.0f, 2.0f, 0.2f));
		const FVector3f Middle = Box.GetCenter();
		const FVector3f Size = Box.GetSize();
		Spray->SetWorldTransform(FTransform(FQuat::Identity, Source.GetWorldOrigin() + FVector(Look.Corner.X + Middle.X, Look.Corner.Y + Middle.Y, Middle.Z) * 100.0, FVector(Size)));
		Mist->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(Middle.X, Middle.Y, Middle.Z));
		Mist->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(Size.X, Size.Y, Size.Z));
		Mist->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GWaveSteps.GetValueOnGameThread(), 12.0f, 90.0f));
		if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
		{
			Gas->SetDaylight(*Mist, FQuat::Identity);
		}
	}
}

void UWaveSubsystem::DrawDrops(const USimSubsystem& Source)
{
	if (!DropMesh)
	{
		return;
	}
	DropPlaces.Reset();
	const float Much = FMath::Clamp(GWaveDrops.GetValueOnGameThread(), 0.0f, 1.0f);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	for (const FLook& Look : Looks)
	{
		if (FVector::DistSquared(Eye, Look.Crest) > FMath::Square(WaveDropSight + 3000.0))
		{
			continue;
		}
		const std::vector<WaveDress::FDrop>& All = Look.Drops.All();
		const size_t Many = static_cast<size_t>(static_cast<float>(All.size()) * Much);
		for (size_t I = 0; I < Many; ++I)
		{
			const WaveDress::FDrop& One = All[I];
			const FVector At = Source.GetWorldOrigin() + FVector(Look.Corner.X + One.X, Look.Corner.Y + One.Y, One.Z) * 100.0;
			if (FVector::DistSquared(At, Eye) > FMath::Square(WaveDropSight))
			{
				continue;
			}
			// Drawn out along its way as long as a shutter is open.
			const FVector Way(One.VX, One.VY, One.VZ);
			const double Speed = Way.Size();
			const double Size = static_cast<double>(One.Size) * FMath::Clamp((static_cast<double>(One.Life) - static_cast<double>(One.Age)) * 6.0, 0.1, 1.0);
			DropPlaces.Emplace(Speed > 0.1 ? FRotationMatrix::MakeFromX(Way).ToQuat() : FQuat::Identity, At, FVector(Size + FMath::Min(0.10, Speed / 90.0), Size, Size));
		}
	}
	Stats.MostDrops = FMath::Max(Stats.MostDrops, DropPlaces.Num());
	if (DropMesh->GetInstanceCount() != DropPlaces.Num())
	{
		DropMesh->ClearInstances();
		if (!DropPlaces.IsEmpty())
		{
			DropMesh->AddInstances(DropPlaces, false, true);
		}
	}
	else if (!DropPlaces.IsEmpty())
	{
		DropMesh->BatchUpdateInstancesTransforms(0, DropPlaces, true, true, true);
	}
}

/** The wet ground, a decal to each square of the map that has any. */
void UWaveSubsystem::DrawWet(const USimSubsystem& Source, float DeltaTime)
{
	const colony::Sim& Sim = *Source.GetSim();
	const std::map<std::pair<int, int>, int64_t>& Soaked = Sim.waves().soaked();
	WetIn -= DeltaTime;
	if (!WetMaterial || (Soaked.empty() && Wets.IsEmpty()) || (WetIn > 0.0f && !(WetChanges != Sim.waves().soakedChanges() && WetIn < WaveWetEvery - 0.15f)))
	{
		return;
	}
	WetIn = WaveWetEvery;
	WetChanges = Sim.waves().soakedChanges();
	const colony::Map& Map = Sim.map();
	TMap<FIntVector, TArray<FVector4f>*> Squares;
	for (const auto& [Where, Until] : Soaked)
	{
		const colony::CellPos Cell{Where.second % Map.width(), Where.second / Map.width(), Where.first};
		const float Wet = Sim.waves().wetAt(Cell);
		if (Wet <= 0.0f || !Map.inBounds(Cell))
		{
			continue;
		}
		const FIntVector Corner(Cell.x / WaveWetSide * WaveWetSide, Cell.y / WaveWetSide * WaveWetSide, Cell.level);
		TArray<FVector4f>** Dots = Squares.Find(Corner);
		if (!Dots)
		{
			if (Squares.Num() >= WaveWetMost)
			{
				continue;
			}
			Dots = &Squares.Add(Corner, new TArray<FVector4f>());
			// The height is asked for everywhere, so that it is right where wet and dry meet.
			(*Dots)->Init(FVector4f(0.0f, 0.0f, 0.0f, 0.0f), WaveWetSide * WaveWetSide);
			for (int32 I = 0; I < WaveWetSide * WaveWetSide; ++I)
			{
				const colony::CellPos At{Corner.X + I % WaveWetSide, Corner.Y + I / WaveWetSide, Corner.Z};
				(**Dots)[I].Y = Map.inBounds(At) ? Map.heightAt(static_cast<float>(At.x) + 0.5f, static_cast<float>(At.y) + 0.5f, colony::Map::footLevel(Corner.Z)) : 0.0f;
			}
		}
		(**Dots)[(Cell.y - Corner.Y) * WaveWetSide + Cell.x - Corner.X].X = Wet;
	}
	for (int32 I = Wets.Num() - 1; I >= 0; --I)
	{
		if (!Squares.Contains(Wets[I].Corner))
		{
			if (UDecalComponent* Decal = Wets[I].Decal.Get())
			{
				Decal->DestroyComponent();
			}
			Wets.RemoveAt(I);
		}
	}
	for (const TPair<FIntVector, TArray<FVector4f>*>& Square : Squares)
	{
		const FIntVector Corner = Square.Key;
		FWet* Wet = Wets.FindByPredicate([&Corner](const FWet& One) { return One.Corner == Corner; });
		if (!Wet)
		{
			Wet = &Wets.AddDefaulted_GetRef();
			Wet->Corner = Corner;
			Wet->Picture.Reset(WavePicture(WaveWetSide));
			float Low = TNumericLimits<float>::Max();
			float High = TNumericLimits<float>::Lowest();
			for (const FVector4f& Dot : *Square.Value)
			{
				Low = FMath::Min(Low, Dot.Y);
				High = FMath::Max(High, Dot.Y);
			}
			// What stands there is wet as far up as the water went, not the storey above.
			High = FMath::Min(High + 3.2f, Corner.Z > 0 ? Low + 2.7f : High + 3.2f);
			Low -= 0.3f;
			UDecalComponent* Decal = NewObject<UDecalComponent>(Holder);
			Decal->SetMobility(EComponentMobility::Movable);
			UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(WetMaterial, Decal);
			Decal->SetDecalMaterial(Own);
			const double Half = 50.0 * static_cast<double>(WaveWetSide);
			Decal->DecalSize = FVector(static_cast<double>(High - Low) * 50.0, Half, Half);
			Decal->SortOrder = 4;  // under blood and burns
			Decal->FadeScreenSize = 0.0f;
			Decal->SetupAttachment(Holder->GetRootComponent());
			Decal->SetUsingAbsoluteLocation(true);
			Decal->SetUsingAbsoluteRotation(true);
			const FVector At = Source.GetWorldOrigin() + FVector(Corner.X, Corner.Y, 0.0) * 100.0;
			Decal->SetWorldLocationAndRotation(At + FVector(Half, Half, static_cast<double>(Low + High) * 50.0), FRotator(-90.0, 0.0, 0.0));
			Decal->RegisterComponent();
			Own->SetVectorParameterValue(TEXT("Corner"), FLinearColor(static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z)));
			Own->SetScalarParameterValue(TEXT("Wide"), static_cast<float>(WaveWetSide));
			Own->SetTextureParameterValue(TEXT("Wets"), Wet->Picture.Get());
			Wet->Decal = Decal;
			Wet->Material = Own;
		}
		WaveSend(*Wet->Picture, WaveWetSide, Square.Value);
	}
	Stats.WetGrounds = Wets.Num();
}

void UWaveSubsystem::Hear(const FLook& Look, const FVector& Eye, float DeltaTime)
{
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sounds)
	{
		return;
	}
	if (Look.Force > 0.02f)
	{
		Sounds->HoldLoop(TEXT("Spell_WaveRoar"), WaveRoarKey + Look.Id, Look.Crest, FMath::Sqrt(Look.Force));
	}
	if (Look.Runs > 0.03f && Look.Age > 0.8f)
	{
		Sounds->HoldLoop(TEXT("Spell_WaveRun"), WaveRunKey + Look.Id, Look.Crest, 1.8f * FMath::Sqrt(Look.Runs));  // recorded quietly
	}
	ShakeIn -= DeltaTime;
	const float Far = static_cast<float>(FVector::Dist(Eye, Look.Crest) * 0.01);
	if (ShakeIn <= 0.0f && Look.Force > 0.15f && Far < 30.0f)
	{
		ShakeIn = 0.25f;
		if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
		{
			Feel->AddShake(0.35f * Look.Force * (1.0f - Far / 30.0f), 0.35f, 9.0f);
		}
	}
}

void UWaveSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("wave");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		if (!Looks.IsEmpty() || !Wets.IsEmpty())
		{
			Forget();
		}
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();  // another game, or a load
	}
	SplashIn -= DeltaTime;
	if (Source->GetCurrentSnapshot().waves.empty() && Looks.IsEmpty() && Wets.IsEmpty() && Source->GetSim()->waves().soaked().empty())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	for (FLook& Look : Looks)
	{
		Look.bSeen = false;
	}
	// While time stands still for the world its drops hang there too.
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	const colony::Snapshot& Before = Source->GetPreviousSnapshot();
	const bool bStands = !Now.waves.empty() && !Before.waves.empty() && Now.waves.front().id == Before.waves.front().id && Now.waves.front().age == Before.waves.front().age;
	Follow(*Source, bStands ? 0.0f : FMath::Min(DeltaTime, 0.25f) * Pace);
	for (int32 I = Looks.Num() - 1; I >= 0; --I)
	{
		if (!Looks[I].bSeen)
		{
			Drop(Looks[I]);
			Looks.RemoveAt(I);
		}
	}
	if (IsReady() && EnsureScene())
	{
		for (FLook& Look : Looks)
		{
			Draw(*Source, Look);
		}
		DrawDrops(*Source);
		DrawWet(*Source, DeltaTime);
	}
	if (Pace > 0.0f && !bStands)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		for (const FLook& Look : Looks)
		{
			Hear(Look, Eye, DeltaTime);
		}
	}
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
