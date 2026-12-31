#include "DistrictSubsystem.h"

#include "DistrictShared.h"
#include "JoinedPictures.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityVenues.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Sim.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogDistrict, Log, All);

namespace
{
	const TCHAR* const DistrictMeshes = TEXT("/Game/Rim3D/Generated/District/Meshes");
	const TCHAR* const DistrictMaterials = TEXT("/Game/Rim3D/Generated/District/Materials");
	const TCHAR* const DistrictPlants = TEXT("/Game/Rim3D/Generated/Plants");
	constexpr int32 DistrictCableParts = 8;
	constexpr int32 DistrictDataFloats = DistrictShared::PlainFloats;

	/** Streets, yards and cables: nobody deals them a tone or a condition, they are in the middle. */
	TArray<float> DistrictPlainData(int32 Count)
	{
		TArray<float> Data;
		Data.SetNumZeroed(Count * DistrictDataFloats);
		for (int32 I = 0; I < Count; ++I)
		{
			Data[I * DistrictDataFloats + 3] = 0.5f;
			Data[I * DistrictDataFloats + 4] = 0.6f;
		}
		return Data;
	}

	constexpr double DistrictLiftCm = 3.0;  // its paving lies this much over the map's own ground, which would show through

	template <typename T>
	T* DistrictLoad(const TCHAR* Folder, const FString& Name)
	{
		const FString Package = FString(Folder) / Name;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	}

	FTransform DistrictTransform(const colony::district::Instance& I, const colony::district::Vec2& Focus)
	{
		// As the rules mean it: roll first, then pitch, then yaw, each counted from one axis towards the next.
		const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(I.yaw)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(I.pitch)) *
			FQuat(FVector::XAxisVector, FMath::DegreesToRadians(I.roll));
		return FTransform(Turn, FVector(I.x - Focus.x, I.y - Focus.y, I.z) * 100.0, FVector(I.sx, I.sy, I.sz));
	}
}

bool UDistrictSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDistrictSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDistrictSubsystem, STATGROUP_Tickables);
}

void UDistrictSubsystem::Hide()
{
	if (Stage)
	{
		for (const FBeyond& One : Beyonds)
		{
			if (USceneComponent* const Root = One.Root.Get())
			{
				TArray<USceneComponent*> Parts;
				Root->GetChildrenComponents(true, Parts);
				for (USceneComponent* const Part : Parts)
				{
					Part->DestroyComponent();
				}
				Root->DestroyComponent();
			}
		}
		JoinedPictures::Leave(Stage, BuiltGeneration);  // stays to be seen from a joined tile
	}
	Stage = nullptr;
	Lights.Reset();
	OnGround.Reset();
	Lamps.Reset();
	Kinds.Reset();
	Cables.Reset();
	CableParts = nullptr;
	Beyonds.Reset();
	Seats.Reset();
	Screens.Reset();
	ScreenMaterial = nullptr;
	++Generation;
	Stats = FDistrictStats();
	SinceLamps = 1.0f;
	CityTile = -1;
	CityQuality = -1;
}

void UDistrictSubsystem::FollowMap()
{
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	const colony::CityGround* const City = Viewed ? Viewed->city() : nullptr;
	if (!City)
	{
		if (CityTile >= 0)
		{
			Hide();
		}
		return;
	}
	const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const int32 Quality = FMath::Clamp(Sky ? Sky->GetQualityLevel() : 2, 0, 3);
	const int32 Tile = Bridge->GetViewedTile();
	if (Tile == CityTile && Quality == CityQuality)
	{
		return;
	}
	// The scene's focus is the middle of the map (colony::stampCity).
	const float Middle = Viewed->map().width() * 0.5f;
	Show(UTF8_TO_TCHAR(City->scene.c_str()), Bridge->SimToWorld(Middle, Middle, 0) + FVector(0.0, 0.0, DistrictLiftCm), Quality, Middle * UE_DOUBLE_SQRT_2, &City->links);
	CityTile = Tile;  // after Show, which forgets them; also when it failed, so that it isn't tried every frame
	CityQuality = Quality;
}

UMaterialInterface* UDistrictSubsystem::Grounded(UMaterialInterface* Material, float GroundZ)
{
	if (!Material)
	{
		return nullptr;
	}
	TObjectPtr<UMaterialInstanceDynamic>& Made = OnGround.FindOrAdd(Material);
	if (!Made)
	{
		Made = UMaterialInstanceDynamic::Create(Material, this);
		Made->SetScalarParameterValue(TEXT("GroundZ"), GroundZ);  // moss grows from here up
	}
	return Made;
}

UInstancedStaticMeshComponent* UDistrictSubsystem::AddKind(USceneComponent* Under, UStaticMesh* Mesh, float CullCm, bool bShadow, const TArray<FTransform>& Where, const TArray<float>& Data)
{
	// Nanite picks detail by itself; the others need the hierarchical kind to pick a detail level for each piece.
	UInstancedStaticMeshComponent* const Component = Mesh->IsNaniteEnabled() ? NewObject<UInstancedStaticMeshComponent>(Stage)
																			: NewObject<UHierarchicalInstancedStaticMeshComponent>(Stage);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bShadow);
	Component->bAffectDistanceFieldLighting = false;
	Component->SetNumCustomDataFloats(DistrictDataFloats);
	if (CullCm > 0.0f)
	{
		Component->SetCullDistances(static_cast<int32>(CullCm * 0.85f), static_cast<int32>(CullCm));
	}
	Component->SetupAttachment(Under);
	Component->RegisterComponent();
	Component->AddInstances(Where, false, false, false);
	for (int32 I = 0; I < Where.Num(); ++I)
	{
		Component->SetCustomData(I, MakeArrayView(Data.GetData() + I * DistrictDataFloats, DistrictDataFloats), false);
	}
	Component->MarkRenderStateDirty();
	++Stats.Kinds;
	Stats.Instances += Where.Num();
	return Component;
}

bool UDistrictSubsystem::Show(const FString& Scene, const FVector& Origin, int32 Quality, double Reach, const colony::district::Links* Links)
{
	namespace district = colony::district;
	Hide();
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/city/scenes"), Scene + TEXT(".json")));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File))
	{
		UE_LOG(LogDistrict, Error, TEXT("Cannot read %s"), *File);
		return false;
	}
	const std::string Json(TCHAR_TO_UTF8(*Text));
	const double Start = FPlatformTime::Seconds();
	district::Input In;
	district::Rules Rules;
	std::uint64_t Seed = 0;
	if (!district::readScene(Json, In, Rules, Seed))
	{
		UE_LOG(LogDistrict, Error, TEXT("%s is not a district scene"), *File);
		return false;
	}
	// What this part of the city builds (docs/design/city-estates.md).
	const FString Characters = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/city/districts.json")));
	FString CharacterText;
	if (!FFileHelper::LoadFileToString(CharacterText, *Characters) || !district::readDistricts(std::string(TCHAR_TO_UTF8(*CharacterText)), Rules))
	{
		UE_LOG(LogDistrict, Error, TEXT("Cannot use %s for %s"), *Characters, *Scene);
		return false;
	}
	if (Links)
	{
		district::addLinks(In, Rules, *Links);  // the world's roads and railways, as the sim laid them
	}
	else
	{
		district::keepPresets(In, {});  // their buildings are raised by the sim, on a map of its own
	}
	district::Output Out = district::build(In, Rules, Seed);
	district::placeHighway(Json, Seed, Out);
	const district::Quality Detail = static_cast<district::Quality>(FMath::Clamp(Quality, 0, 3));
	district::applyDetail(Out, Detail, Rules.focus, Reach);
	// What lies on the tiles beside this one goes into backdrops of its own.
	std::vector<district::Output> Theirs;
	for (std::size_t I = 0; Links && I < Links->next.size(); ++I)
	{
		Theirs.push_back(district::takeBeyond(Out, *Links, Links->next[I], Rules.focus));
		// A district with a skyline of its own shows it from next door (docs/design/city-layers.md).
		const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
		if (const colony::Sim* const Core = Bridge ? Bridge->GetSim() : nullptr; Core && Core->world())
		{
			const FString There(UTF8_TO_TCHAR(colony::cityDistrictAt(*Core->world(), Core->defs(), Links->next[I].tile).scene.c_str()));
			const FString Skyline = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/city/skylines"), There + TEXT(".json")));
			FString Outline;
			if (!There.IsEmpty() && FPaths::FileExists(Skyline) && FFileHelper::LoadFileToString(Outline, *Skyline) &&
				!district::addSkyline(std::string(TCHAR_TO_UTF8(*Outline)), Links->next[I], Rules.focus, Theirs.back()))
			{
				UE_LOG(LogDistrict, Error, TEXT("%s is not a skyline"), *Skyline);
			}
		}
	}
	Stats.RulesMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	Stage = GetWorld()->SpawnActor<AActor>();
	BuiltGeneration = GetWorld()->GetSubsystem<USimSubsystem>()->GetSimGeneration();
	USceneComponent* const Root = NewObject<USceneComponent>(Stage);
	Root->SetMobility(EComponentMobility::Movable);
	Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	Stage->SetActorLocation(Origin);
	// The bare ground: one wide yard, in parts where other districts lie on it.
	const std::vector<district::GroundPatch> Yard = Links ? district::groundPatches(*Links) : std::vector<district::GroundPatch>{{-1500.0, -1500.0, 1500.0, 1500.0, -1}};
	const auto LayYard = [&](USceneComponent* Under, int32 Next)
	{
		UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		TArray<FTransform> Where;
		for (const district::GroundPatch& P : Yard)
		{
			if (P.next == Next)
			{
				Where.Emplace(FQuat::Identity, FVector((P.x0 + P.x1) * 50.0, (P.y0 + P.y1) * 50.0, -2.0), FVector(P.x1 - P.x0, P.y1 - P.y0, 1.0));
			}
		}
		if (!Plane || Where.IsEmpty())
		{
			return;
		}
		TArray<float> Data = DistrictPlainData(Where.Num());
		UInstancedStaticMeshComponent* const Component = AddKind(Under, Plane, 0.0f, false, Where, Data);
		const FString Surface = TEXT("MI_") + FString(UTF8_TO_TCHAR(Out.base.c_str()));
		Component->SetMaterial(0, Grounded(DistrictLoad<UMaterialInterface>(DistrictMaterials, Surface), static_cast<float>(Origin.Z / 100.0)));
	};
	DrawnFocus = FVector2D(Rules.focus.x, Rules.focus.y);
	DrawnOrigin = Origin;
	LayYard(Root, -1);
	Draw(Out, Rules.focus, Origin, Quality, Root, -1);
	for (std::size_t I = 0; WantsBeyond() && I < Theirs.size(); ++I)
	{
		USceneComponent* const Under = NewObject<USceneComponent>(Stage);
		Under->SetMobility(EComponentMobility::Movable);
		Under->SetupAttachment(Root);
		Under->RegisterComponent();
		FBeyond& One = Beyonds.AddDefaulted_GetRef();
		One.Tile = Links->next[I].tile;
		One.Root = Under;
		LayYard(Under, static_cast<int32>(I));
		Draw(Theirs[I], Rules.focus, Origin, Quality, Under, static_cast<int32>(I));
	}
	FollowBeyonds();
	Lights.Reserve(district::lightBudget(Detail));
	for (int32 I = 0; I < FMath::Min(district::lightBudget(Detail), Lamps.Num()); ++I)
	{
		UPointLightComponent* const Light = NewObject<UPointLightComponent>(Stage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetUseTemperature(true);
		Light->SetAttenuationRadius(900.0f);
		Light->SetSourceRadius(8.0f);
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
		Lights.Add(Light);
	}
	Stats.Lamps = Lamps.Num();
	for (const district::Commons& C : Out.commons)
	{
		if (C.ringway && !Stats.bHasCommons)
		{
			Stats.bHasCommons = true;
			const double Yaw = FMath::DegreesToRadians(C.yaw);
			const auto Spot = [&](double Ahead, double Inward, double Up)
			{
				const double Side = Inward * C.inner;
				return Origin + FVector(C.x + Ahead * FMath::Cos(Yaw) - Side * FMath::Sin(Yaw) - Rules.focus.x, C.y + Ahead * FMath::Sin(Yaw) + Side * FMath::Cos(Yaw) - Rules.focus.y, Up) * 100.0;
			};
			Stats.Eye = Spot(0.0, 0.0, 1.62);
			Stats.Target = Spot(60.0, 1.0, 6.9);
		}
	}
	Stats.DrawMs = (FPlatformTime::Seconds() - Start) * 1000.0 - Stats.RulesMs;
	UE_LOG(LogDistrict, Display, TEXT("%s, setting %d: %d pieces of %d kinds, %d cables, %d lamps; rules %.0f ms, drawing %.0f ms; missing: %s"), *Scene, Quality, Stats.Instances,
		Stats.Kinds, Stats.Cables, Stats.Lamps, Stats.RulesMs, Stats.DrawMs, *FString::Join(Stats.Missing, TEXT(" ")));
	return true;
}

void UDistrictSubsystem::FollowBeyonds()
{
	const USimSubsystem* const Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	const UJoinedPictureSubsystem* const Stills = GetWorld()->GetSubsystem<UJoinedPictureSubsystem>();
	for (FBeyond& One : Beyonds)
	{
		const bool bThere = Sim && (Sim->GetViewedTile() == One.Tile || (Stills && (Stills->HasPicture(One.Tile) || Stills->GetAheadCount(One.Tile) > 0)));
		if (One.bShown == bThere)
		{
			One.bShown = !bThere;
			if (USceneComponent* const Root = One.Root.Get())
			{
				Root->SetVisibility(One.bShown, true);
			}
		}
	}
}

void UDistrictSubsystem::Dress(UInstancedStaticMeshComponent* Component, const FString& Finish, float GroundZ, bool bBroken)
{
	const TArray<FStaticMaterial>& Slots = Component->GetStaticMesh()->GetStaticMaterials();
	for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
	{
		UMaterialInterface* Material = Slots[Slot].MaterialInterface;
		const FString SlotName = Slots[Slot].MaterialSlotName.ToString();
		if (!Finish.IsEmpty() && (SlotName == TEXT("FINISH") || SlotName == TEXT("SR_Render")))  // the borrowed walls' own render too
		{
			UMaterialInterface* const Chosen = DistrictLoad<UMaterialInterface>(DistrictMaterials, FString::Printf(TEXT("MI_FINISH_%s"), *Finish));
			Material = Chosen ? Chosen : Material;
		}
		if (bBroken && Material)
		{
			UMaterialInterface* const Cut = DistrictLoad<UMaterialInterface>(DistrictMaterials, Material->GetName() + TEXT("_BR"));
			Material = Cut ? Cut : Material;
		}
		Component->SetMaterial(Slot, Grounded(Material, GroundZ));
	}
}

FTransform UDistrictSubsystem::PlaceOf(const colony::district::Instance& I) const
{
	return DistrictTransform(I, colony::district::Vec2{DrawnFocus.X, DrawnFocus.Y});
}

UInstancedStaticMeshComponent* UDistrictSubsystem::AddEmpty(const FString& Name, USceneComponent* Under, bool bBroken)
{
	FString Base = Name;
	FString Finish;
	Name.Split(TEXT("@"), &Base, &Finish);
	UStaticMesh* Mesh = DistrictLoad<UStaticMesh>(DistrictMeshes, Base);
	Mesh = Mesh ? Mesh : DistrictLoad<UStaticMesh>(DistrictPlants, Base);
	if (!Mesh || !Stage)
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* const Component = NewObject<UInstancedStaticMeshComponent>(Stage);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->bAffectDistanceFieldLighting = false;
	Component->SetNumCustomDataFloats(bBroken ? DistrictShared::BrokenFloats : DistrictShared::PlainFloats);
	Component->SetupAttachment(Under);
	Component->RegisterComponent();
	Dress(Component, Finish, static_cast<float>(DrawnOrigin.Z / 100.0), bBroken);
	return Component;
}

void UDistrictSubsystem::Light(const FVector& At, float Watts, float Kelvin)
{
	FLamp& Lamp = Lamps.AddDefaulted_GetRef();
	Lamp.At = DrawnOrigin + At;
	Lamp.Kelvin = Kelvin;
	Lamp.Lumens = Watts * 60.0f;
	Lamp.bIndoors = true;
}

void UDistrictSubsystem::PutOut(const FVector& At, double RadiusCm)
{
	const FVector World = DrawnOrigin + At;
	for (FLamp& Lamp : Lamps)
	{
		if (Lamp.Beyond < 0 && FVector::DistSquared(Lamp.At, World) < FMath::Square(RadiusCm))
		{
			Lamp.Lumens = 0.0f;
		}
	}
	UInstancedStaticMeshComponent* const Parts = CableParts.Get();
	for (FCable& Cable : Cables)
	{
		if (!Parts || Cable.Num == 0 || FMath::Min(FVector::DistSquared(Cable.A, At), FVector::DistSquared(Cable.B, At)) > FMath::Square(RadiusCm))
		{
			continue;
		}
		for (int32 I = 0; I < Cable.Num; ++I)
		{
			Parts->UpdateInstanceTransform(Cable.First + I, FTransform(FQuat::Identity, (Cable.A + Cable.B) * 0.5, FVector::ZeroVector), false, I + 1 == Cable.Num, true);
		}
		Cable.Num = 0;
	}
}

void UDistrictSubsystem::Draw(const colony::district::Output& Out, const colony::district::Vec2& Focus, const FVector& Origin, int32 Quality, USceneComponent* Under, int32 Beyond)
{
	namespace district = colony::district;
	const district::Quality Detail = static_cast<district::Quality>(FMath::Clamp(Quality, 0, 3));
	const float GroundZ = static_cast<float>(Origin.Z / 100.0);
	for (const auto& [Key, List] : Out.pieces)
	{
		const FString Name(UTF8_TO_TCHAR(Key.c_str()));
		FString Base = Name;
		FString Finish;
		Name.Split(TEXT("@"), &Base, &Finish);
		UStaticMesh* Mesh = DistrictLoad<UStaticMesh>(DistrictMeshes, Base);
		Mesh = Mesh ? Mesh : DistrictLoad<UStaticMesh>(DistrictPlants, Base);
		if (!Mesh)
		{
			Stats.Missing.AddUnique(Base);
			continue;
		}
		TArray<FTransform> Where;
		TArray<float> Data;
		Where.Reserve(static_cast<int32>(List.size()));
		Data.Reserve(static_cast<int32>(List.size()) * DistrictDataFloats);
		for (const district::Instance& I : List)
		{
			Where.Add(DistrictTransform(I, Focus));
			Data.Append({I.seed, I.style, I.lit, I.tone, FMath::Max(I.wear, 0.0f)});
		}
		const bool bAir = Base == TEXT("DX_Steam") || Base == TEXT("DX_VentSteam") || Base == TEXT("DX_MistBank") || Base == TEXT("DX_LightTrail");
		const float See = district::viewDistance(Key, Detail);
		const bool bTrifle = Quality < 2 && See > 0.0f && See <= 40.0f; // bowls and baskets cast no shadow on the lower settings
		UInstancedStaticMeshComponent* const Component = AddKind(Under, Mesh, See * 100.0f, !bAir && !bTrifle, Where, Data);
		if (Beyond < 0 && Base.StartsWith(TEXT("VN_Fan")))
		{
			const int32 Figure = FCString::Atoi(*Base.RightChop(6));
			for (int32 I = 0; I < Where.Num(); ++I)
			{
				FDistrictSeat& Seat = Seats.AddDefaulted_GetRef();
				Seat.Fans = Component;
				Seat.Index = I;
				Seat.Figure = Figure;
				Seat.Local = Where[I];
				Seat.At = Origin + Where[I].GetLocation();
				Seat.Yaw = static_cast<float>(Where[I].GetRotation().Rotator().Yaw) - 90.0f;  // the models look along -Y, pawns along +X
			}
		}
		Dress(Component, Finish, GroundZ, false);
		if (Beyond < 0)
		{
			FKind& Kind = Kinds.Add(Name);
			Kind.Drawn = Component;
			Kind.At.Reserve(Where.Num());
			for (const FTransform& Spot : Where)
			{
				Kind.At.Add(FVector3f(Spot.GetLocation()));
			}
			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
			{
				if (Slots[Slot].MaterialSlotName == FName(TEXT("VN_SCREEN")))
				{
					ScreenMaterial = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(Slot));
					for (const FTransform& Spot : Where)
					{
						Screens.Add(Mesh->GetBoundingBox().TransformBy(Spot * FTransform(Origin)));
					}
				}
			}
		}
	}

	// A flat strip for every piece of street.
	if (UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		const auto Strips = [&](const TCHAR* Material, const TArray<FTransform>& Where)
		{
			if (Where.IsEmpty())
			{
				return;
			}
			TArray<float> Data = DistrictPlainData(Where.Num());
			for (int32 I = 0; I < Where.Num(); ++I)
			{
				Data[I * DistrictDataFloats + 1] = static_cast<float>(Where[I].GetScale3D().Y);  // the strip's width: M_DistrictRoad lays its lanes by it
			}
			UInstancedStaticMeshComponent* const Component = AddKind(Under, Plane, 0.0f, false, Where, Data);
			Component->SetMaterial(0, Grounded(DistrictLoad<UMaterialInterface>(DistrictMaterials, Material), GroundZ));
		};
		TArray<FTransform> Paved;
		TMap<FString, TArray<FTransform>> Roads;  // by surface: asphalt, or what the district's own streets are laid with
		for (const district::Ribbon& R : Out.ribbons)
		{
			const bool bPaved = R.material == "paving" || R.material == "commons";
			const FString Surface = R.material == "asphalt" ? FString(TEXT("ASPHALT")) : FString(UTF8_TO_TCHAR(R.material.c_str()));
			for (std::size_t I = 1; I < R.points.size(); ++I)
			{
				const FVector A((R.points[I - 1].x - Focus.x) * 100.0, (R.points[I - 1].y - Focus.y) * 100.0, 0.0);
				const FVector B((R.points[I].x - Focus.x) * 100.0, (R.points[I].y - Focus.y) * 100.0, 0.0);
				const double Length = FVector::Dist(A, B) + (bPaved || R.material == "WATER" ? 0.0 : R.width * 100.0);  // asphalt runs on round its corners
				FVector Middle = (A + B) * 0.5;
				Middle.Z = 0.1 + 0.03 * R.order + (bPaved ? 1.5 : 0.0);
				(bPaved ? Paved : Roads.FindOrAdd(Surface)).Emplace(FQuat(FVector::ZAxisVector, FMath::Atan2(B.Y - A.Y, B.X - A.X)), Middle, FVector(Length / 100.0, R.width, 1.0));
			}
		}
		Strips(TEXT("MI_LANE"), Paved);
		for (const TPair<FString, TArray<FTransform>>& Road : Roads)
		{
			Strips(*(TEXT("MI_") + Road.Key), Road.Value);
		}
	}

	// Cables hang in a parabola, a few straight parts each.
	if (UStaticMesh* const Rod = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		TArray<FTransform> Where;
		for (const district::Cable& C : Out.cables)
		{
			const int32 FirstPart = Where.Num();
			const FVector A(C.ax - Focus.x, C.ay - Focus.y, C.az);
			const FVector B(C.bx - Focus.x, C.by - Focus.y, C.bz);
			const auto At = [&](int32 Part)
			{
				const double T = static_cast<double>(Part) / DistrictCableParts;
				FVector P = FMath::Lerp(A, B, T);
				P.Z -= 4.0 * C.sag * T * (1.0 - T);
				return P * 100.0;
			};
			for (int32 Part = 0; Part < DistrictCableParts; ++Part)
			{
				const FVector From = At(Part);
				const FVector To = At(Part + 1);
				const double Length = FVector::Dist(From, To);
				if (Length > 0.5)
				{
					Where.Emplace(FQuat::FindBetweenNormals(FVector::ZAxisVector, (To - From) / Length), (From + To) * 0.5, FVector(C.radius * 2.0, C.radius * 2.0, Length / 100.0));
				}
			}
			++Stats.Cables;
			if (Beyond < 0)
			{
				Cables.Add(FCable{A * 100.0, B * 100.0, FirstPart, Where.Num() - FirstPart});
			}
		}
		if (!Where.IsEmpty())
		{
			TArray<float> Data = DistrictPlainData(Where.Num());
			UInstancedStaticMeshComponent* const Component = AddKind(Under, Rod, 12000.0f, false, Where, Data);
			Component->SetMaterial(0, Grounded(DistrictLoad<UMaterialInterface>(DistrictMaterials, TEXT("MI_CABLE")), GroundZ));
			if (Beyond < 0)
			{
				CableParts = Component;
			}
		}
	}

	for (const district::Light& L : Out.lights)
	{
		FLamp& Lamp = Lamps.AddDefaulted_GetRef();
		Lamp.At = Origin + FVector(L.x - Focus.x, L.y - Focus.y, L.z) * 100.0;
		Lamp.Beyond = Beyond;
		Lamp.Kelvin = L.kelvin;
		Lamp.bIndoors = L.kind == "indoor";
		if (L.kind == "neon")
		{
			// The rules deal a neon sign 3000 to 8000 K at random: here that picks one of the colours the signs burn in.
			static const FLinearColor Neon[] = {{1.0f, 0.1f, 0.45f}, {1.0f, 0.38f, 0.06f}, {0.1f, 0.85f, 1.0f}, {0.5f, 0.14f, 1.0f}, {1.0f, 0.08f, 0.06f}};
			Lamp.Colour = Neon[FMath::Clamp(FMath::FloorToInt32((L.kelvin - 3000.0f) / 1000.0f), 0, 4)];
			Lamp.Kelvin = 6500.0f;
		}
		Lamp.Lumens = L.watts * 60.0f;  // the rules give an old bulb's watts scaled up; to be tuned in the first picture
	}
	Stats.People += static_cast<int32>(Out.people.size());
}

void UDistrictSubsystem::TurnLampsWithSun()
{
	// The city lights up while the sun goes down: from 6 degrees over the horizon to 4 under it. By day nothing glows.
	const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	Night = Sky ? 1.0f - FMath::SmoothStep(-4.0f, 6.0f, Sky->GetState().SunElevation) : 1.0f;
	if (!NightCollection)
	{
		NightCollection = LoadObject<UMaterialParameterCollection>(nullptr, DistrictShared::NightPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (NightCollection)
	{
		if (UMaterialParameterCollectionInstance* const Instance = GetWorld()->GetParameterCollectionInstance(NightCollection))
		{
			Instance->SetScalarParameterValue(DistrictShared::NightParam, Night);
		}
	}
}

void UDistrictSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	FollowMap();
	FollowBeyonds();
	SinceLamps += DeltaTime;
	if (SinceLamps >= 0.5f && Stage)
	{
		TurnLampsWithSun();
	}
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (SinceLamps < 0.5f || Lights.IsEmpty() || !Player || !Player->PlayerCameraManager)
	{
		return;
	}
	SinceLamps = 0.0f;
	// The real lights go to the lamps nearest the camera; those further off only glow.
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	const auto Rank = [this, &Eye](const FLamp& Lamp)
	{
		const bool bAway = Lamp.Beyond >= 0 && !Beyonds[Lamp.Beyond].bShown;
		return FVector::DistSquared(Lamp.At, Eye) + (bAway ? 1.0e14 : 0.0);
	};
	Lamps.Sort([&Rank](const FLamp& A, const FLamp& B) { return Rank(A) < Rank(B); });
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		Lights[I]->SetWorldLocation(Lamps[I].At);
		Lights[I]->SetTemperature(Lamps[I].Kelvin);
		Lights[I]->SetLightColor(Lamps[I].Colour);
		Lights[I]->SetIntensity(Lamps[I].Lumens * (Lamps[I].bIndoors ? 1.0f : Night));
	}
	Stats.LitLamps = Lights.Num();
}
