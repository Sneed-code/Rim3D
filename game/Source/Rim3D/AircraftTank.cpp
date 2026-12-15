// The tank's extras on top of a drawn machine (docs/design/tank.md "How it is drawn"): its colour scheme and armour plate
// variants picked per tank, the track links running round each side's loop, road wheels and sprockets turning with their
// track, the barrel's recoil and the hull rocking on a shot, hatches, the cupola sight's sweep, antennas swaying,
// exhaust, damage smoke and fire, plates shot off as it is hurt, the burnt look of a wreck and the turret thrown off when
// the ammunition cooks off. All cosmetic: the sim decides (AircraftView's tank fields).

#include "AircraftSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "BlastFxSubsystem.h"
#include "FightSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Snapshot.h"

DEFINE_LOG_CATEGORY_STATIC(LogTankDraw, Log, All);

namespace
{
	double TankNum(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, double Fallback)
	{
		double Value = Fallback;
		return J.IsValid() && J->TryGetNumberField(Key, Value) ? Value : Fallback;
	}

	bool TankVec(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (J.IsValid() && J->TryGetArrayField(Key, A) && A->Num() >= 3)
		{
			Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
			return true;
		}
		return false;
	}

	void TankPoints(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, TArray<FVector>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!J.IsValid() || !J->TryGetArrayField(Key, A))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (V.IsValid() && V->TryGetArray(P) && P->Num() >= 3)
			{
				Out.Add(FVector((*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber()));
			}
		}
	}

	/** A number 0..1 from the tank and a salt (the same tank always looks the same). */
	float TankHash01(uint32 Id, uint32 Salt)
	{
		uint32 H = Id * 0x9E3779B1u ^ (Salt + 0x7F4A7C15u + (Id << 6) + (Id >> 2));
		H ^= H >> 16;
		H *= 0x85EBCA6Bu;
		H ^= H >> 13;
		H *= 0xC2B2AE35u;
		H ^= H >> 16;
		return static_cast<float>(H & 0xFFFFFF) / 16777216.0f;
	}

	/** The point `Distance` cm round a closed loop (Cumulative[i] the distance to point i). */
	FVector TankAlong(const TArray<FVector>& Path, const TArray<float>& Cumulative, float Length, float Distance)
	{
		float D = FMath::Fmod(Distance, Length);
		if (D < 0.0f)
		{
			D += Length;
		}
		int32 Low = 0;
		int32 High = Path.Num() - 1;
		while (Low < High)
		{
			const int32 Mid = (Low + High + 1) / 2;
			if (Cumulative[Mid] <= D)
			{
				Low = Mid;
			}
			else
			{
				High = Mid - 1;
			}
		}
		const FVector& A = Path[Low];
		const FVector& B = Path[(Low + 1) % Path.Num()];
		const float Span = (Low + 1 < Path.Num() ? Cumulative[Low + 1] : Length) - Cumulative[Low];
		return FMath::Lerp(A, B, Span > 1e-3f ? (D - Cumulative[Low]) / Span : 0.0f);
	}

	struct FTankLoop
	{
		TArray<float> Cumulative;
		float Length = 0.0f;
		FVector Centre = FVector::ZeroVector;
	};

	FTankLoop TankMeasure(const TArray<FVector>& Path)
	{
		FTankLoop Loop;
		for (int32 I = 0; I < Path.Num(); ++I)
		{
			Loop.Cumulative.Add(Loop.Length);
			Loop.Length += FVector::Dist(Path[I], Path[(I + 1) % Path.Num()]);
			Loop.Centre += Path[I] / static_cast<double>(FMath::Max(1, Path.Num()));
		}
		return Loop;
	}
}

void UAircraftSubsystem::ReadTankConfig(const TSharedPtr<FJsonObject>& J, FMachineConfig& C, const FString& Repo)
{
	const TSharedPtr<FJsonObject>* TankPtr = nullptr;
	if (!J.IsValid() || !J->TryGetObjectField(TEXT("tank"), TankPtr) || !TankPtr->IsValid())
	{
		return;
	}
	const TSharedPtr<FJsonObject>& T = *TankPtr;
	FTankConfig& K = C.Tank;
	K.bOn = true;
	T->TryGetStringArrayField(TEXT("schemes"), K.Schemes);
	T->TryGetStringField(TEXT("burnt"), K.Burnt);
	T->TryGetStringField(TEXT("textures"), K.TextureFormat);
	T->TryGetStringArrayField(TEXT("materials"), K.Materials);
	T->TryGetStringField(TEXT("textureParam"), K.TextureParam);
	T->TryGetStringArrayField(TEXT("toss"), K.Toss);
	K.RecoilCm = static_cast<float>(TankNum(T, TEXT("recoilCm"), K.RecoilCm));
	K.PlatesOffShare = static_cast<float>(TankNum(T, TEXT("platesOffShare"), K.PlatesOffShare));
	// The prep's slot names: which material each slot came from (assets/raw/codex/<art>/<art>_info.json "slots").
	FString InfoText;
	TSharedPtr<FJsonObject> Info;
	const TSharedPtr<FJsonObject>* InfoSlots = nullptr;
	if (FFileHelper::LoadFileToString(InfoText, *FPaths::Combine(Repo, TEXT("assets/raw/codex"), C.Art, C.Art + TEXT("_info.json"))) &&
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(InfoText), Info) && Info.IsValid() && Info->TryGetObjectField(TEXT("slots"), InfoSlots))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Slot : (*InfoSlots)->Values)
		{
			FString From;
			if (Slot.Value.IsValid() && Slot.Value->AsObject().IsValid() && Slot.Value->AsObject()->TryGetStringField(TEXT("from"), From))
			{
				K.SlotFrom.Add(Slot.Key, From);
			}
		}
	}
	// The rig (tools/tank/tank_rig.py makes it from the model's rig.json): the track loops and the model's marks, in the
	// model's frame (cm).
	FString RigFile;
	TSharedPtr<FJsonObject> Rig;
	FString Text;
	if (T->TryGetStringField(TEXT("rig"), RigFile) && FFileHelper::LoadFileToString(Text, *FPaths::Combine(Repo, RigFile)))
	{
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rig);
	}
	if (!Rig.IsValid())
	{
		UE_LOG(LogTankDraw, Warning, TEXT("%s: no tank rig %s (tools/tank/tank_rig.py): no track links, exhaust or muzzle marks"), *C.Art, *RigFile);
		return;
	}
	Rig->TryGetStringField(TEXT("linkPart"), K.LinkPart);
	K.LinkPitchCm = static_cast<float>(TankNum(Rig, TEXT("linkPitchCm"), 0.0));
	K.LinkCount = static_cast<int32>(TankNum(Rig, TEXT("linkCount"), 0.0));
	TankPoints(Rig, TEXT("pathL"), K.PathL);
	TankPoints(Rig, TEXT("pathR"), K.PathR);
	TankPoints(Rig, TEXT("exhausts"), K.Exhausts);
	TankVec(Rig, TEXT("engine"), K.Engine);
	TankVec(Rig, TEXT("ammo"), K.Ammo);
	TankVec(Rig, TEXT("muzzle"), K.MuzzleCm);
	K.RecoilCm = static_cast<float>(TankNum(Rig, TEXT("recoilCm"), K.RecoilCm));
}

void UAircraftSubsystem::MakeTank(FMachine& M, const colony::AircraftView& View)
{
	const FTankConfig& K = M.Config->Tank;
	FTankState& S = M.Tank;
	S.LastHealth = View.health;
	S.LastAmmo = View.ammo;
	S.Hatch = View.rider == colony::kNoEntity ? 1.0f : 0.0f;

	// Plates: one variant per slot (Plate_<Slot>_<V>), picked from the tank's id; some of them come off as it is hurt.
	TMap<FString, TArray<int32>> Slots;
	for (int32 I = 0; I < M.Parts.Num(); ++I)
	{
		FPart& Part = M.Parts[I];
		if (Part.Role == TEXT("recoil"))
		{
			S.Barrel = I;
		}
		else if (Part.Role == TEXT("yaw") && S.Turret < 0)
		{
			S.Turret = I;
		}
		if (!Part.Name.StartsWith(TEXT("Plate_")))
		{
			continue;
		}
		FString Slot;
		FString Variant;
		if (Part.Name.RightChop(6).Split(TEXT("_"), &Slot, &Variant, ESearchCase::CaseSensitive, ESearchDir::FromEnd))
		{
			Part.Slot = Slot;
			Slots.FindOrAdd(Slot).Add(I);
		}
	}
	for (TPair<FString, TArray<int32>>& Slot : Slots)
	{
		Slot.Value.Sort([&](int32 A, int32 B) { return M.Parts[A].Name < M.Parts[B].Name; });
		const uint32 Salt = GetTypeHash(Slot.Key);
		const int32 Pick = FMath::Min(static_cast<int32>(TankHash01(View.id, Salt) * Slot.Value.Num()), Slot.Value.Num() - 1);
		for (int32 N = 0; N < Slot.Value.Num(); ++N)
		{
			FPart& Part = M.Parts[Slot.Value[N]];
			const bool bShown = N == Pick;
			if (Part.Pivot)
			{
				Part.Pivot->SetVisibility(bShown, true);
			}
			Part.bFallen = !bShown;
			const float Roll = TankHash01(View.id, Salt ^ 0x5bd1e995u);
			Part.FallAt = bShown && Roll < K.PlatesOffShare ? 0.3f + 0.55f * (Roll / FMath::Max(K.PlatesOffShare, 0.01f)) : -1.0f;
		}
	}

	// The colour scheme: every material of the model gets its scheme's base colour map.
	if (!K.Schemes.IsEmpty())
	{
		S.Scheme = FMath::Min(static_cast<int32>(TankHash01(View.id, 0xC01Au) * K.Schemes.Num()), K.Schemes.Num() - 1);
	}
	TArray<UStaticMeshComponent*> Meshes;
	M.Actor->GetComponents<UStaticMeshComponent>(Meshes);
	TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Made;
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			UMaterialInterface* Material = Mesh->GetMaterial(Slot);
			if (!Material || Cast<UMaterialInstanceDynamic>(Material))
			{
				continue;
			}
			UMaterialInstanceDynamic*& Mid = Made.FindOrAdd(Material);
			if (!Mid)
			{
				Mid = UMaterialInstanceDynamic::Create(Material, M.Actor);
				S.Mids.Add(Mid);
			}
			Mesh->SetMaterial(Slot, Mid);
		}
	}

	// Track links: the one link mesh instanced round each loop.
	const FPart* Link = M.Parts.FindByPredicate([&](const FPart& P) { return P.Name == K.LinkPart; });
	if (Link && Link->Mesh && K.LinkCount > 0 && K.LinkPitchCm > 0.0f && K.PathL.Num() > 2 && K.PathR.Num() > 2)
	{
		Link->Pivot->SetVisibility(false, true);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			UInstancedStaticMeshComponent* Links = NewObject<UInstancedStaticMeshComponent>(M.Actor);
			Links->SetStaticMesh(Link->Mesh->GetStaticMesh());
			for (int32 Slot = 0; Slot < Link->Mesh->GetNumMaterials(); ++Slot)
			{
				Links->SetMaterial(Slot, Link->Mesh->GetMaterial(Slot));
			}
			Links->SetMobility(EComponentMobility::Movable);
			Links->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Links->SetCanEverAffectNavigation(false);
			Links->SetupAttachment(M.Model);
			Links->RegisterComponent();
			TArray<FTransform> Start;
			Start.Init(FTransform::Identity, K.LinkCount);
			Links->AddInstances(Start, false);
			S.Links.Add(Links);
		}
		// The joined-up tracks are the far stand-in only: hidden while the links are drawn.
		for (FPart& Part : M.Parts)
		{
			if ((Part.Name == TEXT("TrackL") || Part.Name == TEXT("TrackR")) && Part.Pivot)
			{
				Part.Pivot->SetVisibility(false, true);
			}
		}
	}
	if (S.Barrel >= 0)
	{
		// The muzzle in the barrel's own frame (its pivot's), so it follows the turret, gun and recoil.
		S.Muzzle = K.MuzzleCm - M.Config->Parts.FindByPredicate([&](const FPartConfig& P) { return P.Name == M.Parts[S.Barrel].Name; })->PivotCm;
	}
}

void UAircraftSubsystem::ThrowPart(FMachine& M, USceneComponent* Pivot, const FVector& Velocity, const FVector& Spin, float RestZ)
{
	if (!Pivot || !Pivot->GetAttachParent())
	{
		return;
	}
	Pivot->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	FTankState::FThrown& Piece = M.Tank.Thrown.AddDefaulted_GetRef();
	Piece.Piece = Pivot;
	Piece.Velocity = Velocity;
	Piece.Spin = Spin;
	Piece.RestZ = RestZ;
}

void UAircraftSubsystem::PoseTank(FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source, float Delta)
{
	const FTankConfig& K = M.Config->Tank;
	FTankState& S = M.Tank;
	const bool bWreck = View.phase == static_cast<uint8_t>(colony::AircraftPhase::Wreck);
	const bool bCrew = View.rider != colony::kNoEntity && !bWreck;
	const FTransform ModelFrame = M.Model->GetComponentTransform();
	const FVector Forward = M.Actor->GetActorForwardVector();
	const float GroundZ = static_cast<float>(Source.GetWorldOrigin().Z + View.ground * 100.0);
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();

	// The scheme now (the base colour maps swapped on every material), burnt once it is a wreck.
	const int32 Want = bWreck ? -1 : S.Scheme;
	if (Want != S.Applied && !K.TextureFormat.IsEmpty())
	{
		S.Applied = Want;
		const FString Scheme = Want < 0 ? K.Burnt : (K.Schemes.IsValidIndex(Want) ? K.Schemes[Want] : FString());
		for (UMaterialInstanceDynamic* Mid : S.Mids)
		{
			// Each material by the model material its slot came from (M_Hull, M_Running, M_Kit: Hull, Running, Kit).
			FString Parent = Mid && Mid->Parent ? Mid->Parent->GetName() : FString();
			if (const FString* From = K.SlotFrom.Find(Parent.RightChop(3)))  // MI_<slot>
			{
				Parent = *From;
			}
			for (const FString& Mat : K.Materials)
			{
				if (Scheme.IsEmpty() || !Parent.Contains(Mat))
				{
					continue;
				}
				const FString Path = K.TextureFormat.Replace(TEXT("{mat}"), *Mat).Replace(TEXT("{scheme}"), *Scheme);
				if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					Mid->SetTextureParameterValue(FName(*K.TextureParam), Texture);
				}
				else
				{
					UE_LOG(LogTankDraw, Verbose, TEXT("No scheme texture %s (that material keeps its own)"), *Path);
				}
			}
		}
	}

	// The main gun: a round gone from the rack is a shot (the snapshot can skip steps; the count cannot).
	S.SinceShot += Delta;
	if (S.LastAmmo >= 0 && View.ammo < S.LastAmmo)
	{
		S.SinceShot = 0.0f;
		S.RockSpeed -= 40.0f;
		S.AntennaSpeed += 160.0f;
		if (S.Barrel >= 0 && M.Parts[S.Barrel].Pivot && Fx)
		{
			const FTransform Barrel = M.Parts[S.Barrel].Pivot->GetComponentTransform();
			const FVector Muzzle = Barrel.TransformPosition(S.Muzzle);
			const FVector Dir = Barrel.TransformVectorNoScale(FVector(0.0, 1.0, 0.0)).GetSafeNormal();
			Fx->SpawnMuzzleFlash(Muzzle, Dir, 520.0f);
			// The blast off the muzzle brake kicks up the ground under it.
			Fx->AddSlamImpact(FVector(Muzzle.X, Muzzle.Y, GroundZ), Dir, 1.6f, EImpactDust::Soil);
		}
	}
	S.LastAmmo = View.ammo;
	const float T = S.SinceShot;
	const float Recoil = T < 0.06f ? T / 0.06f : FMath::Square(FMath::Max(0.0f, 1.0f - (T - 0.06f) / 0.9f));
	S.RecoilCm = K.RecoilCm * Recoil;
	if (M.GunLight && T < 0.15f)
	{
		M.GunLight->SetIntensity(90000.0f * (1.0f - T / 0.15f));
		M.GunLight->SetAttenuationRadius(3000.0f);
	}

	// The hull rocks on its suspension (a shot, braking, pulling away) and the antennas whip.
	const float YawRad = FMath::DegreesToRadians(static_cast<float>(M.Actor->GetActorRotation().Yaw));
	const float Along = View.vx * FMath::Cos(YawRad) + View.vy * FMath::Sin(YawRad);
	const float Accel = Delta > 0.0f ? (Along - S.LastAlong) / Delta : 0.0f;
	S.LastAlong = Along;
	S.RockSpeed += (-60.0f * S.Rock - 9.0f * S.RockSpeed - 0.25f * FMath::Clamp(Accel, -8.0f, 8.0f)) * Delta;
	S.Rock += S.RockSpeed * Delta;
	S.Rock = FMath::Clamp(S.Rock, -3.0f, 3.0f);
	S.AntennaSpeed += (-90.0f * S.AntennaSway - 3.0f * S.AntennaSpeed - 6.0f * FMath::Clamp(Accel, -8.0f, 8.0f)) * Delta;
	S.AntennaSway = FMath::Clamp(S.AntennaSway + S.AntennaSpeed * Delta, -25.0f, 25.0f);
	// The rock is about the axis across the gun (a shot pushes the hull back along it).
	const float TurretRad = View.turretYaw;
	const FVector RockAxis(-FMath::Sin(TurretRad), FMath::Cos(TurretRad), 0.0);
	M.Model->SetRelativeRotation(FQuat(RockAxis, FMath::DegreesToRadians(S.Rock)) * FRotator(0.0f, M.Config->NoseYaw, 0.0f).Quaternion());

	S.Hatch = FMath::FInterpConstantTo(S.Hatch, bCrew ? 0.0f : 1.0f, Delta, 1.2f);
	S.Scan += Delta * (bCrew ? 1.0f : 0.0f);
	for (FPart& Part : M.Parts)
	{
		if (!Part.Pivot || Part.Pivot->GetAttachParent() == nullptr)
		{
			continue;
		}
		FVector At = Part.PivotCm;
		float Angle = Part.Angle;
		bool bSet = true;
		if (Part.Role == TEXT("trackL") || Part.Role == TEXT("trackR"))
		{
			const float Run = Part.Role == TEXT("trackL") ? View.trackL : View.trackR;
			Angle = FMath::RadiansToDegrees(Run * 100.0f / FMath::Max(Part.RadiusCm, 5.0f));
			Angle = FMath::Fmod(Angle, 360.0f);
		}
		else if (Part.Role == TEXT("recoil"))
		{
			At -= Part.Axis * S.RecoilCm;
			Angle = 0.0f;
		}
		else if (Part.Role == TEXT("hatch"))
		{
			Angle = FMath::Lerp(Part.Rest, Part.Full, bWreck ? 1.0f : S.Hatch);
		}
		else if (Part.Role == TEXT("antenna"))
		{
			Angle = S.AntennaSway * (Part.Full != 0.0f ? Part.Full : 1.0f) + 1.5f * FMath::Sin(M.Clock * 2.3f + Part.PivotCm.X * 0.02f);
		}
		else if (Part.Role == TEXT("scan"))
		{
			Angle = Part.Full * FMath::Sin(S.Scan * 0.35f);
		}
		else
		{
			bSet = false;
		}
		if (bSet)
		{
			Part.Angle = Angle;
			Part.Pivot->SetRelativeLocationAndRotation(At, FQuat(Part.Axis, FMath::DegreesToRadians(Angle)));
		}
		// Plates shot off as it is hurt: blown away from the hull with a little burst.
		if (!Part.bFallen && Part.FallAt > 0.0f && View.health < Part.FallAt && !bWreck)
		{
			Part.bFallen = true;
			++S.PlatesOff;
			const FVector Where = Part.Pivot->GetComponentLocation();
			FVector Out = Where - M.Actor->GetActorLocation();
			Out.Z = 0.0;
			Out = Out.GetSafeNormal(1e-3, M.Actor->GetActorRightVector());
			ThrowPart(M, Part.Pivot, Out * 420.0 + FVector(0.0, 0.0, 380.0), FVector(TankHash01(View.id, Part.Name.Len()) - 0.5f, 0.5f, 0.3f).GetSafeNormal() * 260.0, GroundZ + 8.0f);
			if (Fx)
			{
				Fx->SpawnSmallBurst(Where, 0.5f);
			}
			if (UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>())
			{
				Fight->SpawnMachineDebris(Where);
			}
		}
	}

	// The track links round each loop, moved on by how far that track has run.
	if (S.Links.Num() == 2)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TArray<FVector>& Path = Side == 0 ? K.PathL : K.PathR;
			const FTankLoop Loop = TankMeasure(Path);
			if (Loop.Length < 1.0f)
			{
				continue;
			}
			const float Pitch = Loop.Length / static_cast<float>(K.LinkCount);
			const float Run = (Side == 0 ? View.trackL : View.trackR) * 100.0f;
			TArray<FTransform> Places;
			Places.Reserve(K.LinkCount);
			for (int32 I = 0; I < K.LinkCount; ++I)
			{
				const float D = static_cast<float>(I) * Pitch + Run;
				const FVector P = TankAlong(Path, Loop.Cumulative, Loop.Length, D);
				const FVector Next = TankAlong(Path, Loop.Cumulative, Loop.Length, D + Pitch);
				const FVector Way = (Next - P).GetSafeNormal(1e-3, FVector(0.0, 1.0, 0.0));
				FVector In = Loop.Centre - P;
				In = (In - Way * FVector::DotProduct(In, Way)).GetSafeNormal(1e-3, FVector::UpVector);
				// The link mesh lies along +Y (the tank's front), up +Z, with its front pin at the origin.
				const FQuat Turn = FRotationMatrix::MakeFromYZ(Way, In).ToQuat();
				Places.Add(FTransform(Turn, P));
			}
			S.Links[Side]->BatchUpdateInstancesTransforms(0, Places, false, true, true);
		}
	}

	// Exhaust while the engine runs (darker and thicker pulling away), smoke from a damaged engine deck, then fire.
	if (Fx && Delta > 0.0f)
	{
		const FVector Up = M.Actor->GetActorUpVector();
		if (bCrew)
		{
			for (const FVector& Pipe : K.Exhausts)
			{
				const FVector At = ModelFrame.TransformPosition(Pipe);
				Fx->AddTrail(At, -Forward * 0.6 + Up * 0.8, TEXT("puff"), Delta * (1.0f + FMath::Clamp(Accel * 0.5f, 0.0f, 2.0f)));
			}
		}
		const FVector Engine = ModelFrame.TransformPosition(K.Engine);
		const float Crippled = 0.3f;
		if (!bWreck && View.health < 0.55f)
		{
			Fx->AddTrail(Engine + Up * 40.0, Up, TEXT("puff"), Delta * (View.health < Crippled ? 3.0f : 1.5f));
		}
		if (!bWreck && View.health < Crippled)
		{
			Fx->AddFlames(Engine, 90.0f, 20.0f, 0.45f, 0.7f, true, Delta);
		}
		if (bWreck)
		{
			// A burning hulk: big at first, down to a smoulder over some minutes.
			const float Burn = FMath::Clamp(1.0f - (View.phaseSeconds - 120.0f) / 300.0f, 0.2f, 1.0f);
			Fx->AddFlames(Engine, 220.0f, 60.0f, 1.2f * Burn, 1.0f, true, Delta);
			if (View.cookedOff && View.phaseSeconds < 60.0f)
			{
				Fx->AddFlames(ModelFrame.TransformPosition(K.Ammo), 120.0f, 80.0f, 1.5f, 1.2f, true, Delta);
			}
		}
	}

	// Cooked off: the turret (with its gun) goes up and tumbles off to one side; loose plates and kit too.
	if (View.cookedOff && !S.bTossed)
	{
		S.bTossed = true;
		const float Side = TankHash01(View.id, 0x70551u) < 0.5f ? -1.0f : 1.0f;
		for (const FString& Name : K.Toss)
		{
			for (FPart& Part : M.Parts)
			{
				if (Part.Name == Name && Part.Pivot)
				{
					const FVector Out = M.Actor->GetActorRightVector() * Side;
					ThrowPart(M, Part.Pivot, Out * 260.0 + FVector(0.0, 0.0, 1150.0) - Forward * 80.0, M.Actor->GetActorForwardVector() * (Side * 140.0f), GroundZ + 70.0f);
				}
			}
		}
		if (Fx)
		{
			Fx->SpawnSmallBurst(ModelFrame.TransformPosition(K.Ammo), 1.5f);
		}
	}

	// Pieces in the air: thrown, falling, a bounce and they lie still.
	for (FTankState::FThrown& Piece : S.Thrown)
	{
		if (!Piece.Piece || Piece.bResting)
		{
			continue;
		}
		Piece.Velocity.Z -= 980.0f * Delta;
		FVector At = Piece.Piece->GetComponentLocation() + Piece.Velocity * Delta;
		FQuat Turn = Piece.Piece->GetComponentQuat();
		if (!Piece.Spin.IsNearlyZero())
		{
			Turn = FQuat(Piece.Spin.GetSafeNormal(), FMath::DegreesToRadians(static_cast<float>(Piece.Spin.Size()) * Delta)) * Turn;
		}
		if (At.Z <= Piece.RestZ && Piece.Velocity.Z < 0.0f)
		{
			At.Z = Piece.RestZ;
			Piece.Velocity = FVector(Piece.Velocity.X * 0.4, Piece.Velocity.Y * 0.4, -Piece.Velocity.Z * 0.25);
			Piece.Spin *= 0.35f;
			if (!Piece.bLanded && Fx)
			{
				Fx->AddSlamImpact(At, FVector(Piece.Velocity.X, Piece.Velocity.Y, 0.0).GetSafeNormal(1e-3, Forward), 1.0f, EImpactDust::Soil);
			}
			Piece.bLanded = true;
			if (Piece.Velocity.Size() < 60.0f)
			{
				Piece.bResting = true;
			}
		}
		Piece.Piece->SetWorldLocationAndRotation(At, Turn);
	}
	S.LastHealth = View.health;
}

bool UAircraftSubsystem::GetTankLook(uint32 Id, int32& OutScheme, int32& OutPlates, int32& OutPlatesOff, int32& OutLinks, float& OutRecoilCm) const
{
	const FMachine* M = Machines.Find(Id);
	if (!M || !M->Config || !M->Config->Tank.bOn || !M->bArt)
	{
		return false;
	}
	OutScheme = M->Tank.Scheme;
	OutPlates = 0;
	for (const FPart& Part : M->Parts)
	{
		OutPlates += !Part.Slot.IsEmpty() && !Part.bFallen ? 1 : 0;
	}
	OutPlatesOff = M->Tank.PlatesOff;
	OutLinks = 0;
	for (const UInstancedStaticMeshComponent* Links : M->Tank.Links)
	{
		OutLinks += Links ? Links->GetInstanceCount() : 0;
	}
	OutRecoilCm = M->Tank.RecoilCm;
	return true;
}
