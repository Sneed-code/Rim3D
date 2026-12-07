// The gas giant in the sky (sneed 2026-12-07; docs/design/sky.md "Gas giant"): this world as the moon of a banded giant
// planet that hangs still in the sky, goes through its phases as the sun goes round, lights the night with the sunlight
// it throws back and now and then hides the sun. Sky.GasGiant (Settings > Graphics) turns it on and off at once.
// Part of USkySubsystem; ComputeState works out its phase, light and eclipse.

#include "SkySubsystem.h"

#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	const TCHAR* const GasGiantPbrPath = TEXT("/Game/Rim3D/Generated/Guns/M_GunPBR.M_GunPBR");
	// Inside the star dome (50 km), above the clouds: kept round the camera, so it sits at the same place in the sky.
	constexpr double GasGiantDistanceCm = 4.5e6;
	constexpr int32 GasGiantMapWidth = 2048;
	constexpr int32 GasGiantMapHeight = 1024;
	// How far its spin axis leans across the view, degrees.
	constexpr double GasGiantAxisLeanDeg = 18.0;

	uint32 GasGiantHash(int32 X, int32 Y, int32 Z)
	{
		uint32 H = static_cast<uint32>(X) * 0x8DA6B343u ^ static_cast<uint32>(Y) * 0xD8163841u ^ static_cast<uint32>(Z) * 0xCB1AB31Fu;
		H ^= H >> 13;
		H *= 0x5BD1E995u;
		H ^= H >> 15;
		return H;
	}

	float GasGiantLattice(int32 X, int32 Y, int32 Z)
	{
		return static_cast<float>(GasGiantHash(X, Y, Z) & 0xFFFFu) / 65535.0f * 2.0f - 1.0f;
	}

	// Smooth value noise in 3D, -1..1 (sampled on the sphere, so the map wraps with no seam).
	float GasGiantNoise(const FVector3f& P)
	{
		const int32 X0 = FMath::FloorToInt32(P.X);
		const int32 Y0 = FMath::FloorToInt32(P.Y);
		const int32 Z0 = FMath::FloorToInt32(P.Z);
		const float Fx = P.X - X0;
		const float Fy = P.Y - Y0;
		const float Fz = P.Z - Z0;
		const float U = Fx * Fx * (3.0f - 2.0f * Fx);
		const float V = Fy * Fy * (3.0f - 2.0f * Fy);
		const float W = Fz * Fz * (3.0f - 2.0f * Fz);
		const auto Row = [&](int32 Y, int32 Z) { return FMath::Lerp(GasGiantLattice(X0, Y, Z), GasGiantLattice(X0 + 1, Y, Z), U); };
		const float A = FMath::Lerp(Row(Y0, Z0), Row(Y0 + 1, Z0), V);
		const float B = FMath::Lerp(Row(Y0, Z0 + 1), Row(Y0 + 1, Z0 + 1), V);
		return FMath::Lerp(A, B, W);
	}

	float GasGiantFbm(FVector3f P, int32 Octaves)
	{
		float Sum = 0.0f;
		float Amp = 0.5f;
		for (int32 I = 0; I < Octaves; ++I)
		{
			Sum += Amp * GasGiantNoise(P);
			P = P * 2.03f + FVector3f(17.1f, -3.7f, 9.2f);
			Amp *= 0.5f;
		}
		return Sum;
	}

	/** The giant's cloud tops: cream zones and rust belts that wave and shear along their edges, eddies, white ovals,
	 *  one great red storm, greyer haze toward the poles. u round (east), v from the north pole. BGRA8, sRGB. */
	void GasGiantPaint(TArray<uint8>& Bgra)
	{
		Bgra.SetNumUninitialized(GasGiantMapWidth * GasGiantMapHeight * 4);
		const FLinearColor Zone(0.86f, 0.80f, 0.68f);
		const FLinearColor Belt(0.56f, 0.38f, 0.25f);
		const FLinearColor DarkBelt(0.36f, 0.24f, 0.17f);
		const FLinearColor Polar(0.50f, 0.52f, 0.55f);
		const FLinearColor Storm(0.78f, 0.36f, 0.22f);
		const float StormLat = FMath::DegreesToRadians(-22.0f);
		const float StormLon = 1.3f;
		ParallelFor(GasGiantMapHeight, [&](int32 Row)
		{
			const float Lat = (0.5f - (Row + 0.5f) / GasGiantMapHeight) * PI;
			for (int32 Col = 0; Col < GasGiantMapWidth; ++Col)
			{
				const float Lon = (Col + 0.5f) / GasGiantMapWidth * 2.0f * PI;
				const FVector3f P(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
				// Stretched east-west: the winds draw everything out along the bands.
				const FVector3f Q(P.X * 2.2f, P.Y * 2.2f, P.Z * 9.0f);
				const float Warp = GasGiantFbm(Q * 1.6f, 5);
				const float Fine = GasGiantFbm(Q * 7.0f + FVector3f(Warp * 2.0f, 0.0f, 0.0f), 4);
				const float Y = FMath::Sin(Lat) + Warp * 0.05f + Fine * 0.012f;
				// Bands narrowing toward the poles, uneven in width (two frequencies beating).
				const float B = 0.5f + 0.5f * FMath::Sin(Y * 23.0f + 0.6f * FMath::Sin(Y * 7.0f));
				const float Dark = FMath::Clamp((FMath::Sin(Y * 11.0f + 1.3f) - 0.55f) * 2.5f, 0.0f, 1.0f);
				FLinearColor C = FLinearColor::LerpUsingHSV(Zone, Belt, FMath::SmoothStep(0.25f, 0.75f, B));
				C = FMath::Lerp(C, DarkBelt, Dark * 0.6f * FMath::SmoothStep(0.4f, 0.9f, B));
				// Eddies along the band edges and small white ovals.
				const float Eddy = GasGiantFbm(P * 22.0f + FVector3f(Warp * 3.0f), 3);
				C = FMath::Lerp(C, Zone * 1.06f, FMath::Clamp((Eddy - 0.25f) * 3.0f, 0.0f, 0.5f));
				// Toward the poles the bands fade into a grey-blue haze.
				const float Pole = FMath::SmoothStep(0.95f, 1.25f, FMath::Abs(Lat) + Fine * 0.15f);
				C = FMath::Lerp(C, Polar, Pole);
				// The great storm: an oval with a darker rim.
				float DLon = Lon - StormLon;
				DLon = FMath::Atan2(FMath::Sin(DLon), FMath::Cos(DLon));
				const float Ex = DLon * FMath::Cos(Lat) / 0.16f;
				const float Ey = (Lat - StormLat) / 0.075f;
				const float R = FMath::Sqrt(Ex * Ex + Ey * Ey) + Fine * 0.25f;
				C = FMath::Lerp(C, Storm, 1.0f - FMath::SmoothStep(0.75f, 1.0f, R));
				C = FMath::Lerp(C, C * 0.8f, FMath::Clamp(1.0f - FMath::Abs(R - 1.0f) * 6.0f, 0.0f, 1.0f));
				C *= 0.92f + 0.16f * Fine;
				const FColor Out = C.GetClamped().ToFColor(true);
				uint8* Pixel = &Bgra[(Row * GasGiantMapWidth + Col) * 4];
				Pixel[0] = Out.B;
				Pixel[1] = Out.G;
				Pixel[2] = Out.R;
				Pixel[3] = 255;
			}
		});
	}
}

void USkySubsystem::BuildGasGiant()
{
	bGasGiantTried = true;
	UMaterialInterface* Pbr = LoadObject<UMaterialInterface>(nullptr, GasGiantPbrPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Holder || !Pbr)
	{
		UE_LOG(LogTemp, Warning, TEXT("Gas giant: no %s (the gun-art step makes it); none drawn"), GasGiantPbrPath);
		return;
	}
	if (!GasGiantMap)
	{
		TArray<uint8> Bgra;
		GasGiantPaint(Bgra);
		GasGiantMap = UTexture2D::CreateTransient(GasGiantMapWidth, GasGiantMapHeight, PF_B8G8R8A8);
		if (!GasGiantMap || !GasGiantMap->GetPlatformData() || GasGiantMap->GetPlatformData()->Mips.Num() == 0)
		{
			GasGiantMap = nullptr;
			return;
		}
		GasGiantMap->SRGB = true;
		GasGiantMap->Filter = TF_Trilinear;
		GasGiantMap->AddressX = TA_Wrap;
		GasGiantMap->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = GasGiantMap->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bgra.GetData(), Bgra.Num());
		Mip.BulkData.Unlock();
		GasGiantMap->UpdateResource();
	}

	// A UV sphere of radius 1 m, scaled to size: u round its equator (east), v from its north pole.
	const int32 Rings = 96;
	const int32 Segments = 192;
	TArray<FVector> Positions;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;
	for (int32 R = 0; R <= Rings; ++R)
	{
		const double Theta = UE_DOUBLE_PI * R / Rings;
		for (int32 S = 0; S <= Segments; ++S)
		{
			const double Phi = 2.0 * UE_DOUBLE_PI * S / Segments;
			const FVector Dir(FMath::Sin(Theta) * FMath::Cos(Phi), FMath::Sin(Theta) * FMath::Sin(Phi), FMath::Cos(Theta));
			Positions.Add(Dir * 100.0);
			Normals.Add(Dir);
			UVs.Add(FVector2D(static_cast<double>(S) / Segments, static_cast<double>(R) / Rings));
			Tangents.Add(FProcMeshTangent(FVector(-FMath::Sin(Phi), FMath::Cos(Phi), 0.0), false));
		}
	}
	for (int32 R = 0; R < Rings; ++R)
	{
		for (int32 S = 0; S < Segments; ++S)
		{
			const int32 A = R * (Segments + 1) + S;
			const int32 B = A + Segments + 1;
			// Clockwise seen from outside (Unreal's front faces).
			if (R > 0)
			{
				Triangles.Append({A, A + 1, B});
			}
			if (R < Rings - 1)
			{
				Triangles.Append({A + 1, B + 1, B});
			}
		}
	}
	GasGiant = NewObject<UProceduralMeshComponent>(Holder, TEXT("GasGiant"));
	GasGiant->bUseAsyncCooking = false;
	GasGiant->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GasGiant->SetCanEverAffectNavigation(false);
	GasGiant->SetCastShadow(false);
	GasGiant->bAffectDistanceFieldLighting = false;
	GasGiant->bVisibleInReflectionCaptures = false;
	GasGiant->bVisibleInRealTimeSkyCaptures = false;
	GasGiant->bVisibleInRayTracing = false;
	GasGiant->SetUsingAbsoluteLocation(true);
	GasGiant->SetUsingAbsoluteRotation(true);
	GasGiant->SetUsingAbsoluteScale(true);
	GasGiant->CreateMeshSection(0, Positions, Triangles, Normals, UVs, TArray<FColor>(), Tangents, false);
	GasGiantMaterial = UMaterialInstanceDynamic::Create(Pbr, Holder);
	GasGiantMaterial->SetTextureParameterValue(TEXT("BaseColorMap"), GasGiantMap);
	GasGiantMaterial->SetScalarParameterValue(TEXT("RoughnessScale"), 1.0f);
	GasGiant->SetMaterial(0, GasGiantMaterial);
	// Lit only by its own sun (channel 1), never by the ground's lights or shaded by the land.
	GasGiant->SetLightingChannels(false, true, false);
	GasGiant->SetupAttachment(Holder->GetRootComponent());
	GasGiant->RegisterComponent();

	GasGiantSun = NewObject<UDirectionalLightComponent>(Holder, TEXT("GasGiantSun"));
	GasGiantSun->SetMobility(EComponentMobility::Movable);
	GasGiantSun->SetCastShadows(false);
	GasGiantSun->SetAtmosphereSunLight(false);
	GasGiantSun->SetLightingChannels(false, true, false);
	GasGiantSun->SetLightColor(Look.SunColor);
	GasGiantSun->ForwardShadingPriority = -1;
	GasGiantSun->SetupAttachment(Holder->GetRootComponent());
	GasGiantSun->RegisterComponent();
}

void USkySubsystem::UpdateGasGiant(const FVector& CameraLocation)
{
	const bool bWanted = State.bGasGiant && Holder;
	if (bWanted && !GasGiant && !bGasGiantTried)
	{
		BuildGasGiant();
	}
	if (!GasGiant || !GasGiantSun)
	{
		return;
	}
	if (GasGiant->IsVisible() != bWanted)
	{
		GasGiant->SetVisibility(bWanted);
		GasGiantSun->SetVisibility(bWanted);
	}
	if (!bWanted)
	{
		return;
	}
	// Its size in the sky, its spin axis leaning across the view, turning once in its day (its bands drift past).
	const FVector Toward = State.ToGasGiant.GetSafeNormal();
	const double Radius = GasGiantDistanceCm * FMath::Sin(FMath::DegreesToRadians(Look.GasGiantDiameterDeg * 0.5));
	FVector Axis = (FVector::UpVector - Toward * FVector::DotProduct(FVector::UpVector, Toward)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	Axis = Axis.RotateAngleAxis(GasGiantAxisLeanDeg, Toward);
	const double Spin = FMath::Fmod((State.DayOfYear * 24.0 + State.Hour) / FMath::Max(0.5, static_cast<double>(Look.GasGiantDayHours)), 1.0) * 360.0;
	const FQuat Facing = FRotationMatrix::MakeFromZX(Axis, -Toward).ToQuat();
	GasGiant->SetWorldLocationAndRotation(CameraLocation + Toward * GasGiantDistanceCm, Facing * FQuat(FVector::UpVector, FMath::DegreesToRadians(Spin)));
	GasGiant->SetWorldScale3D(FVector(Radius / 100.0));
	// Lit by the sun from wherever it is, above the horizon or not (Lambert phases, a black night side).
	GasGiantSun->SetWorldRotation((-State.ToSun).Rotation());
	static IConsoleVariable* SurfaceLux = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.GasGiantLux"));
	const float Lux = SurfaceLux && SurfaceLux->GetFloat() > 0.0f ? SurfaceLux->GetFloat() : Look.GasGiantSurfaceLux;
	GasGiantSun->SetIntensity(Lux);
}
