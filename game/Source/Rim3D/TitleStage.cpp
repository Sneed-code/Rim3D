// The title screen's starship stage (TitleStage.h, docs/design/new-game.md "Title"). Everything here is cosmetic.

#include "TitleStage.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ProceduralMeshComponent.h"
#include "TextureResource.h"

#include "CreatorPeople.h"
#include "MakeHumanArt.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	// For pictures and tests: hold the title's zoom (0 out to 1 in) and her turn (degrees) where these say; -1 and 0 leave
	// them to the mouse.
	TAutoConsoleVariable<float> GTsTestZoom(TEXT("Title.TestZoom"), -1.0f, TEXT("Holds the title camera's zoom (0 out, 1 in to her); -1 leaves it to the wheel."));
	TAutoConsoleVariable<float> GTsTestSpin(TEXT("Title.TestSpin"), 0.0f, TEXT("Turns the title's character by this many degrees on top of the mouse's turn."));

	const TCHAR* const TsPbrPath = TEXT("/Game/Rim3D/Generated/Guns/M_GunPBR.M_GunPBR");
	const TCHAR* const TsPlainPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const TsGlowPath = TEXT("/Game/Rim3D/Generated/Buildings/M_BuildingGhost.M_BuildingGhost");

	// The camera (local cm): eye height, field of view (horizontal), a slight look down, and its drift. With the ship's
	// lounge (TitleShipInterior) the view is wider, to show the room round the viewport.
	constexpr double TsEyeCm = 138.0;
	constexpr float TsFieldOfView = 45.0f;
	constexpr float TsLoungeFieldOfView = 55.0f;
	constexpr double TsPitch = -1.5;
	constexpr double TsDriftCm = 3.0;
	// The wheel brings the camera in to her (sneed 2026-11-29: "click and drag spins them around, mouse scroll zooms"):
	// all the way in it stands this far in front of her, at this height, looking at this height on her, with this view.
	// (PC round 2: 1.5 m and 36 degrees cut her forehead off.) Head to hips.
	constexpr double TsZoomDistanceCm = 175.0;
	constexpr double TsZoomEyeCm = 150.0;
	constexpr double TsZoomLookCm = 136.0;
	constexpr float TsZoomFieldOfView = 44.0f;
	constexpr float TsZoomStep = 0.14f;

	// The exposure the stage is lit for (EV100, held: no auto exposure) and its lights. With 9 EV a surface of 0.18 grey
	// reads mid-grey at about 600 lux.
	constexpr float TsExposureEV = 9.0f;
	constexpr float TsSunLux = 3500.0f;
	const FVector TsSunTravel(-0.35, -1.0, -0.22);  // from screen right and a little behind her: a rim on her, the planet half lit
	// The planet and the wreckage have a sun of their own (light channel 1). Through the lounge's viewport it shines from
	// over the camera's right shoulder, so most of the planet in view is day and its night side, with the city lights,
	// is the left limb (PC round 1: lit from behind, the view was mostly night).
	const FVector TsLoungePlanetSunTravel(0.55, -0.72, -0.42);
	const FLinearColor TsSunColour(1.0f, 0.95f, 0.88f);

	// Her: where she stands (local cm, feet) and which way she faces (degrees; 191 looks straight at the camera).
	const FVector TsPawnSpot(300.0, 58.0, 0.0);
	constexpr float TsPawnYaw = 186.0f;

	// The ship's observation lounge (Codex, tools/codex_assets/TitleShipInterior.md): its model keeps the frame of its
	// brief (codex_prep "keepOrigin"): the game camera at (-320, 0, 148) cm in its frame and the walking floor at z 10,
	// so it sits at this offset from the stage. Her spot in the brief is (30, 90, 10): just right of the middle, in front
	// of the viewport (its opening is y -150..270, z 70..260 here, its inner face at x 720).
	const TCHAR* const TsLoungeMeshPath = TEXT("/Game/Rim3D/Generated/Buildings/TitleShipInterior/SM_TitleShipInterior.SM_TitleShipInterior");
	const FVector TsLoungeOffset(320.0, 0.0, -10.0);
	const FVector TsLoungePawnSpot(350.0, 90.0, 0.0);
	constexpr float TsLoungePawnYaw = 191.0f;
	// The lounge's light fittings (its Empties Lamp_<warm|cool|cyan>_<n>, codex_prep writes them as sockets in the info
	// file) become lamps: candelas and reach by kind. Its glowing surfaces (screens, light lines) at this strength.
	constexpr float TsLoungeGlow = 120.0f;
	// The relaxed standing idle she plays (sneed 2026-11-29: "a normal relaxed idle pose", not the looking round and
	// heavy breathing of the colonists' idles), the first that is imported.
	// Mixamo Longbow "unarmed idle 01" measured on the PC (2026-11-29): feet still, the head turns under 3 degrees, the
	// chest rises 0.4 cm; the axe idle breathes hard and its two "looking" idles turn the head up to 82 degrees.
	const TCHAR* const TsIdlePaths[] = {
		TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Longbow/A_ProLongbowUnarmedIdle01.A_ProLongbowUnarmedIdle01"),
		TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop.M_Neutral_Stand_Idle_Loop"),
	};

	// Wreckage of a broken ship floating outside (Codex, TitleWreck*.md): model, where (local cm), its size against the
	// model's own (scale), its slow tumble (degrees per second) and drift (cm per second). Placed to show through the
	// viewport: the hull high and right against the stars, the engine low over the planet far off, the small debris
	// close by, scattered across the opening.
	struct FTsWreck
	{
		const TCHAR* Name;
		FVector At;
		float Scale;
		FRotator Turn;
		FRotator Tumble;
		FVector Drift;
	};
	const FTsWreck TsWrecks[] = {
		{TEXT("TitleWreckHull"), FVector(18000.0, -1300.0, 1500.0), 1.0f, FRotator(18.0, 35.0, -25.0), FRotator(0.35, 0.6, 0.25), FVector(0.0, 9.0, 1.5)},
		{TEXT("TitleWreckEngine"), FVector(32000.0, -2800.0, -900.0), 1.0f, FRotator(-30.0, -60.0, 40.0), FRotator(-0.5, 0.3, 0.7), FVector(0.0, 6.0, -1.0)},
		{TEXT("TitleWreckDebris"), FVector(8500.0, 900.0, 650.0), 0.45f, FRotator(0.0, 20.0, 0.0), FRotator(0.25, 0.4, -0.2), FVector(0.0, -4.0, 0.8)},
	};

	// The window (local cm): its plane, the sill top, the header's underside, and the mullions.
	constexpr double TsWindowX = 520.0;
	constexpr double TsSillTop = 24.0;
	constexpr double TsHeaderBottom = 236.0;
	constexpr double TsMullions[] = {-165.0, 205.0, -560.0, 560.0};

	// The planet: radius, how big it looks (angular radius, degrees), where its middle is from the eye (pitch, yaw), its
	// axis tilt and spin. The galaxy sphere round the eye, its radius and turn (the band rises behind her to the top right).
	constexpr double TsPlanetRadius = 200000.0;
	constexpr double TsPlanetAngularRadius = 35.0;
	constexpr double TsPlanetPitch = -39.0;
	constexpr double TsPlanetYaw = -10.0;
	const FRotator TsPlanetTilt(-51.0, -10.0, 20.0);  // its equator towards the camera, the axis leaning
	// Through the lounge's smaller viewport (about 33 degrees wide and 15 high, a little right of the middle) the planet
	// is smaller and higher: its limb arcs across the opening with space and the wreckage above it.
	constexpr double TsLoungePlanetAngularRadius = 22.0;
	constexpr double TsLoungePlanetPitch = -16.5;
	constexpr double TsLoungePlanetYaw = 5.0;
	const FRotator TsLoungePlanetTilt(-73.0, 5.0, 20.0);
	constexpr float TsPlanetDegreesPerSecond = 0.35f;
	constexpr double TsGalaxyRadius = 900000.0;
	const FRotator TsGalaxyTurn(0.0, -14.0, 0.0);
	constexpr float TsGalaxyGlow = 700.0f;  // the map is linear light: stars up to 1, the band about 0.1
	// The window's piece of sky (sky_view.png, tools/title_art.py VIEW_HALF_X/Y): a flat picture square to the camera's
	// axis at this distance, these tangent half extents (it covers the window's opening, wider than the 45 degree view),
	// about one texel per screen pixel at 4K, so the stars are crisp dots instead of the galaxy sphere's soft blocks.
	// Nearer than the galaxy sphere (its corners too) and farther than the planet.
	constexpr double TsViewDistance = 760000.0;
	constexpr double TsViewHalfX = 0.46;
	constexpr double TsViewHalfY = 0.46 * 2240.0 / 4096.0;
	// The night side's city lights (planet_lights.r3tx, linear light up to 1) times this (cd/m2): orange specks in the
	// dark, faint by day.
	constexpr float TsCityGlow = 30.0f;

	// Plain colours when a map is missing (linear).
	const FLinearColor TsOceanColour(0.02f, 0.08f, 0.20f);
	const FLinearColor TsNightSky(0.0015f, 0.0018f, 0.003f);

	// The cabin's surfaces (linear colours) and its glowing strips (colour times strength, cd/m2 at full).
	const FLinearColor TsFrameColour(0.035f, 0.040f, 0.046f);
	const FLinearColor TsFloorColour(0.020f, 0.022f, 0.026f);
	const FLinearColor TsCyan(0.25f, 0.85f, 1.0f);
	const FLinearColor TsGold(1.0f, 0.68f, 0.30f);
	constexpr float TsCyanGlow = 1500.0f;
	constexpr float TsGoldGlow = 800.0f;

	// Her clothes (sneed: "glitterworld wear ... rizz up her attire"): a fitted lace-up blouse in pearl satin over tight
	// glossy black jeans (the padded uniform jacket looked bulky in the PC picture, 2026-11-23). The first garment of
	// each list that is imported for her body is worn (a man gets the jacket and trousers).
	// (2026-11-29: the Blouse's laces drew as two twisted black ribbons down her front; the fitted tank first.)
	const TCHAR* const TsTops[] = {TEXT("Tank"), TEXT("Blouse"), TEXT("UniformJacket"), TEXT("TeeTucked")};
	const TCHAR* const TsBottoms[] = {TEXT("JeansClassic"), TEXT("Trousers"), TEXT("JeansStraight")};
	const FLinearColor TsTopColour(0.60f, 0.57f, 0.52f);  // pearl, a step darker (PC round 1: it outshone her face)
	const FLinearColor TsBottomColour(0.012f, 0.013f, 0.018f);
	constexpr float TsTopRoughness = 0.22f;
	constexpr float TsBottomRoughness = 0.15f;
	constexpr uint32 TsTopItem = 0x7FFE0002u;
	constexpr uint32 TsBottomItem = 0x7FFE0001u;

	/** Adds triangle a b c facing along Want (Unreal draws the face whose corners run clockwise as seen). */
	void TsTriangle(TArray<int32>& Tris, const TArray<FVector>& P, int32 A, int32 B, int32 C, const FVector& Want)
	{
		const FVector Front = FVector::CrossProduct(P[C] - P[A], P[B] - P[A]);
		if (FVector::DotProduct(Front, Want) >= 0.0)
		{
			Tris.Append({A, B, C});
		}
		else
		{
			Tris.Append({A, C, B});
		}
	}

	struct FTsMesh
	{
		TArray<FVector> Positions;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colours;
		TArray<FProcMeshTangent> Tangents;  // only spheres have them (the planet's relief map runs east and north)

		/** A UV sphere (u round, v from the north pole, as tools/title_art.py paints), facing out or in. Its tangents point
		 *  east (growing u), so the binormal Unreal derives (normal x tangent) points north: planet_normal.r3tx's y. */
		void AddSphere(double Radius, int32 Rings, int32 Segments, bool bInside, const FLinearColor& Colour)
		{
			const int32 Base = Positions.Num();
			for (int32 R = 0; R <= Rings; ++R)
			{
				const double Theta = UE_DOUBLE_PI * R / Rings;
				for (int32 S = 0; S <= Segments; ++S)
				{
					const double Phi = 2.0 * UE_DOUBLE_PI * S / Segments;
					const FVector Dir(FMath::Sin(Theta) * FMath::Cos(Phi), FMath::Sin(Theta) * FMath::Sin(Phi), FMath::Cos(Theta));
					Positions.Add(Dir * Radius);
					Normals.Add(bInside ? -Dir : Dir);
					UVs.Add(FVector2D(static_cast<double>(S) / Segments, static_cast<double>(R) / Rings));
					Colours.Add(Colour.ToFColor(true));
					Tangents.Add(FProcMeshTangent(FVector(-FMath::Sin(Phi), FMath::Cos(Phi), 0.0), false));
				}
			}
			for (int32 R = 0; R < Rings; ++R)
			{
				for (int32 S = 0; S < Segments; ++S)
				{
					const int32 A = Base + R * (Segments + 1) + S;
					const int32 B = A + Segments + 1;
					const FVector Out = (Positions[A] + Positions[B + 1]).GetSafeNormal();
					const FVector Want = bInside ? -Out : Out;
					if (R > 0)
					{
						TsTriangle(Triangles, Positions, A, A + 1, B, Want);
					}
					if (R < Rings - 1)
					{
						TsTriangle(Triangles, Positions, A + 1, B + 1, B, Want);
					}
				}
			}
		}

		/** A box (centre and half sizes, local cm), its faces outwards. */
		void AddBox(const FVector& Centre, const FVector& Half, const FLinearColor& Colour)
		{
			const FVector Axes[3] = {FVector::ForwardVector, FVector::RightVector, FVector::UpVector};
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				for (const double Side : {-1.0, 1.0})
				{
					const FVector N = Axes[Axis] * Side;
					const FVector U = Axes[(Axis + 1) % 3];
					const FVector V = Axes[(Axis + 2) % 3];
					const double Hn = Half[Axis];
					const double Hu = Half[(Axis + 1) % 3];
					const double Hv = Half[(Axis + 2) % 3];
					const int32 Base = Positions.Num();
					const double Corners[4][2] = {{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}};
					for (const auto& Corner : Corners)
					{
						Positions.Add(Centre + N * Hn + U * (Corner[0] * Hu) + V * (Corner[1] * Hv));
						Normals.Add(N);
						UVs.Add(FVector2D(Corner[0] * 0.5 + 0.5, Corner[1] * 0.5 + 0.5));
						Colours.Add(Colour.ToFColor(true));
					}
					TsTriangle(Triangles, Positions, Base, Base + 1, Base + 2, N);
					TsTriangle(Triangles, Positions, Base, Base + 2, Base + 3, N);
				}
			}
		}

		/** A flat ring in the local YZ plane facing +X, from radius Inner to Outer, angles A0 to A1 (radians). */
		void AddRingPiece(double Inner, double Outer, double A0, double A1, int32 Steps)
		{
			const int32 Base = Positions.Num();
			for (int32 I = 0; I <= Steps; ++I)
			{
				const double A = FMath::Lerp(A0, A1, static_cast<double>(I) / Steps);
				const FVector Radial(0.0, FMath::Cos(A), FMath::Sin(A));
				for (const double R : {Inner, Outer})
				{
					Positions.Add(Radial * R);
					Normals.Add(FVector::ForwardVector);
					UVs.Add(FVector2D(static_cast<double>(I) / Steps, R == Inner ? 0.0 : 1.0));
					Colours.Add(FColor::White);
				}
			}
			for (int32 I = 0; I < Steps; ++I)
			{
				const int32 A = Base + I * 2;
				TsTriangle(Triangles, Positions, A, A + 1, A + 2, FVector::ForwardVector);
				TsTriangle(Triangles, Positions, A + 1, A + 3, A + 2, FVector::ForwardVector);
			}
		}

		/** A flat rectangle square to +X at distance X, Y from -HalfY to HalfY (left to right), Z from HalfZ (top) to -HalfZ,
		 *  facing back along -X (towards the eye); UV (0, 0) at its top left, as a picture's first row. */
		void AddFacingQuad(double X, double HalfY, double HalfZ)
		{
			const int32 Base = Positions.Num();
			const double Corners[4][2] = {{0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}};
			for (const auto& Corner : Corners)
			{
				Positions.Add(FVector(X, (Corner[0] * 2.0 - 1.0) * HalfY, (1.0 - Corner[1] * 2.0) * HalfZ));
				Normals.Add(FVector::BackwardVector);
				UVs.Add(FVector2D(Corner[0], Corner[1]));
				Colours.Add(FColor::White);
			}
			TsTriangle(Triangles, Positions, Base, Base + 1, Base + 2, FVector::BackwardVector);
			TsTriangle(Triangles, Positions, Base, Base + 2, Base + 3, FVector::BackwardVector);
		}

		void Upload(UProceduralMeshComponent& Mesh, int32 Section) const
		{
			Mesh.CreateMeshSection(Section, Positions, Triangles, Normals, UVs, Colours,
				Tangents.Num() == Positions.Num() ? Tangents : TArray<FProcMeshTangent>(), false);
		}
	};

	/** Reads a PNG as BGRA8; false if it is missing or unreadable. */
	bool TsLoadPng(const FString& Path, TArray64<uint8>& OutBgra, int32& OutWidth, int32& OutHeight)
	{
		TArray<uint8> File;
		if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToArray(File, *Path))
		{
			return false;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Wrapper = Module.CreateImageWrapper(EImageFormat::PNG);
		if (!Wrapper.IsValid() || !Wrapper->SetCompressed(File.GetData(), File.Num()) || !Wrapper->GetRaw(ERGBFormat::BGRA, 8, OutBgra))
		{
			UE_LOG(LogTemp, Warning, TEXT("Title stage: %s is not a readable PNG"), *Path);
			return false;
		}
		OutWidth = static_cast<int32>(Wrapper->GetWidth());
		OutHeight = static_cast<int32>(Wrapper->GetHeight());
		return OutWidth > 0 && OutHeight > 0 && OutBgra.Num() == static_cast<int64>(OutWidth) * OutHeight * 4;
	}

	/** A transient sRGB texture of BGRA8 pixels (wrapping east to west unless bClampX). */
	UTexture2D* TsMakeTexture(const uint8* Bgra, int32 Width, int32 Height, bool bClampX = false)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
		{
			return nullptr;
		}
		Texture->SRGB = true;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = bClampX ? TA_Clamp : TA_Wrap;
		Texture->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bgra, static_cast<SIZE_T>(Width) * Height * 4);
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}

	/**
	 * Reads an .r3tx map from tools/title_art.py: every mip level ready to copy, BC1 (DXT1) or BGRA8 (its layout is in
	 * the script's header). sRGB for colour maps, linear for the relief and roughness; a relief map is marked as one.
	 * Null if the file is missing or not one.
	 */
	UTexture2D* TsLoadR3tx(const FString& Path, bool bSrgb, bool bNormalMap)
	{
		TArray64<uint8> File;
		if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToArray(File, *Path))
		{
			return nullptr;
		}
		int64 At = 0;
		const auto ReadU32 = [&File, &At](uint32& Out)
		{
			if (At + 4 > File.Num())
			{
				return false;
			}
			FMemory::Memcpy(&Out, File.GetData() + At, 4);
			At += 4;
			return true;
		};
		uint32 Version = 0;
		uint32 Format = 0;
		uint32 Width = 0;
		uint32 Height = 0;
		uint32 Levels = 0;
		if (File.Num() < 24 || FMemory::Memcmp(File.GetData(), "R3TX", 4) != 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("Title stage: %s is not an R3TX map"), *Path);
			return nullptr;
		}
		At = 4;
		ReadU32(Version);
		ReadU32(Format);
		ReadU32(Width);
		ReadU32(Height);
		ReadU32(Levels);
		const EPixelFormat Pixel = Format == 1 ? PF_DXT1 : (Format == 2 ? PF_B8G8R8A8 : PF_Unknown);
		if (Version != 1 || Pixel == PF_Unknown || Width < 4 || Height < 4 || Width > 16384 || Height > 16384 || Levels < 1 || Levels > 15)
		{
			UE_LOG(LogTemp, Warning, TEXT("Title stage: %s has an unknown layout"), *Path);
			return nullptr;
		}
		UTexture2D* Texture = UTexture2D::CreateTransient(static_cast<int32>(Width), static_cast<int32>(Height), Pixel);
		FTexturePlatformData* Platform = Texture ? Texture->GetPlatformData() : nullptr;
		if (!Platform || Platform->Mips.Num() == 0)
		{
			return nullptr;
		}
		for (uint32 Level = 0; Level < Levels; ++Level)
		{
			uint32 LevelW = 0;
			uint32 LevelH = 0;
			uint32 Bytes = 0;
			if (!ReadU32(LevelW) || !ReadU32(LevelH) || !ReadU32(Bytes) || At + Bytes > File.Num())
			{
				UE_LOG(LogTemp, Warning, TEXT("Title stage: %s is cut short at mip %u"), *Path, Level);
				if (Level == 0)
				{
					return nullptr;
				}
				break;
			}
			FTexture2DMipMap* Mip = nullptr;
			if (Level == 0)
			{
				Mip = &Platform->Mips[0];
			}
			else
			{
				Mip = new FTexture2DMipMap(static_cast<int32>(LevelW), static_cast<int32>(LevelH), 1);
				Platform->Mips.Add(Mip);
			}
			void* Data = Mip->BulkData.Lock(LOCK_READ_WRITE);
			if (Level > 0)
			{
				Data = Mip->BulkData.Realloc(static_cast<int64>(Bytes));
			}
			const int64 Room = Mip->BulkData.GetBulkDataSize();
			FMemory::Memcpy(Data, File.GetData() + At, FMath::Min<int64>(Room, static_cast<int64>(Bytes)));
			Mip->BulkData.Unlock();
			At += Bytes;
		}
		Texture->SRGB = bSrgb;
		if (bNormalMap)
		{
			Texture->CompressionSettings = TC_Normalmap;
		}
		Texture->Filter = TF_Default;  // the world group's anisotropic filtering: the planet is seen edge-on at its limb
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Clamp;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		return Texture;
	}

	bool TsInSmokeTest()
	{
		return FString(FCommandLine::Get()).Contains(TEXT("-SmokeTest="));
	}

	FString TsCharacterFile()
	{
		return TitleStage::ArtFolder() / TEXT("Character.txt");
	}
}

// ---- Remembering the character ----------------------------------------------------------------------

FString TitleStage::ArtFolder()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TitleArt"));
}

FString TitleStage::FindCharacterText(const colony::Sim& Sim)
{
	std::string Protagonist;
	std::string Anyone;
	Sim.things().registry().view<const colony::Colonist, const colony::PawnLooks>().each(
		[&Protagonist, &Anyone](colony::Entity, const colony::Colonist& Colonist, const colony::PawnLooks& Looks)
		{
			if (Looks.creator.empty())
			{
				return;
			}
			if (Colonist.protagonist && Protagonist.empty())
			{
				Protagonist = Looks.creator;
			}
			if (Anyone.empty())
			{
				Anyone = Looks.creator;
			}
		});
	const std::string& Found = Protagonist.empty() ? Anyone : Protagonist;
	return Found.empty() ? FString() : FString(UTF8_TO_TCHAR(Found.c_str()));
}

void TitleStage::RememberCharacterText(const FString& CreatorText)
{
	CreatorPeople::FLook Look;
	if (TsInSmokeTest() || !CreatorPeople::Decode(CreatorText, Look))
	{
		return;
	}
	FString Before;
	if (FFileHelper::LoadFileToString(Before, *TsCharacterFile()) && Before.TrimStartAndEnd() == CreatorText)
	{
		return;
	}
	IFileManager::Get().MakeDirectory(*ArtFolder(), true);
	FFileHelper::SaveStringToFile(CreatorText, *TsCharacterFile());
}

void TitleStage::RememberCharacter(const colony::Sim& Sim)
{
	const FString Text = FindCharacterText(Sim);
	if (!Text.IsEmpty())
	{
		RememberCharacterText(Text);
	}
}

// ---- The stage -------------------------------------------------------------------------------------

ATitleStage::ATitleStage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

UTexture2D* ATitleStage::SolidTexture(const FLinearColor& Colour)
{
	const FColor Pixel = Colour.ToFColor(true);
	const uint8 Bgra[4] = {Pixel.B, Pixel.G, Pixel.R, 255};
	UTexture2D* Texture = TsMakeTexture(Bgra, 1, 1);
	if (Texture)
	{
		Textures.Add(Texture);
	}
	return Texture;
}

UMaterialInterface* ATitleStage::MakeSurface(UMaterialInterface* Pbr, UMaterialInterface* Plain, const FLinearColor& Colour, float Roughness,
	const FLinearColor& Glow, float GlowStrength, UTexture2D* ColourMap, UTexture2D* GlowMap)
{
	if (!Pbr)
	{
		return Plain;
	}
	UMaterialInstanceDynamic* Surface = UMaterialInstanceDynamic::Create(Pbr, this);
	if (!Surface)
	{
		return Plain;
	}
	if (UTexture2D* Base = ColourMap ? ColourMap : SolidTexture(Colour))
	{
		Surface->SetTextureParameterValue(TEXT("BaseColorMap"), Base);
	}
	Surface->SetScalarParameterValue(TEXT("RoughnessScale"), Roughness);
	if (GlowStrength > 0.0f)
	{
		if (UTexture2D* Light = GlowMap ? GlowMap : SolidTexture(Glow))
		{
			Surface->SetTextureParameterValue(TEXT("EmissiveMap"), Light);
			Surface->SetScalarParameterValue(TEXT("EmissiveStrength"), GlowStrength);
		}
	}
	Materials.Add(Surface);
	return Surface;
}

void ATitleStage::Build()
{
	UMaterialInterface* Pbr = LoadObject<UMaterialInterface>(nullptr, TsPbrPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TsPlainPath);
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TsGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Pbr)
	{
		UE_LOG(LogTemp, Warning, TEXT("Title stage: %s is missing (GunArt commandlet); plain colours"), TsPbrPath);
	}
	// The ship's lounge when its model is imported, else the plain built cabin.
	if (!BuildInterior())
	{
		BuildCabin(Pbr, Plain);
	}
	BuildPlanet(Pbr, Plain, Glow);
	BuildGalaxy(Pbr, Plain);
	BuildWreckage();
	BuildLights();
	PickLook();
	UE_LOG(LogTemp, Display, TEXT("Title stage built: lounge %d, wrecks %d, planet map %d (detail %d), galaxy map %d (sharp window sky %d), look from %s"),
		HasInterior() ? 1 : 0, Wrecks.Num(), bPlanetMap ? 1 : 0, bPlanetDetail ? 1 : 0, bGalaxyMap ? 1 : 0, bSkyView ? 1 : 0, *LookSource);
}

void ATitleStage::BuildOutside()
{
	bOnlyOutside = true;
	UMaterialInterface* const Pbr = LoadObject<UMaterialInterface>(nullptr, TsPbrPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* const Plain = LoadObject<UMaterialInterface>(nullptr, TsPlainPath);
	BuildPlanet(Pbr, Plain, LoadObject<UMaterialInterface>(nullptr, TsGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet));
	BuildGalaxy(Pbr, Plain);
	BuildPlanetSun();
	BuildExposure();
}

bool ATitleStage::BuildInterior()
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TsLoungeMeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Display, TEXT("Title stage: no ship lounge model yet (%s, art steps codex-models and codex-art); the plain cabin"), TsLoungeMeshPath);
		return false;
	}
	Interior = NewObject<UStaticMeshComponent>(this, TEXT("Lounge"));
	Interior->SetStaticMesh(Mesh);
	Interior->SetMobility(EComponentMobility::Movable);
	Interior->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Interior->SetCanEverAffectNavigation(false);
	Interior->SetupAttachment(Root);
	Interior->SetRelativeLocation(TsLoungeOffset);
	// Its screens and light lines glow at the stage's exposure (the import leaves them at 1).
	for (int32 Slot = 0; Slot < Interior->GetNumMaterials(); ++Slot)
	{
		if (UMaterialInstanceDynamic* Lit = Interior->CreateDynamicMaterialInstance(Slot))
		{
			Lit->SetScalarParameterValue(TEXT("EmissiveStrength"), TsLoungeGlow);
			Materials.Add(Lit);
		}
	}
	Interior->RegisterComponent();

	// Its light fittings, from the sockets codex_prep wrote (Unreal's frame, cm, the model's own origin).
	const FString InfoFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/codex/TitleShipInterior/TitleShipInterior_info.json"));
	FString InfoText;
	TSharedPtr<FJsonObject> Info;
	const TSharedPtr<FJsonObject>* Sockets = nullptr;
	if (FFileHelper::LoadFileToString(InfoText, *InfoFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(InfoText), Info) && Info.IsValid() &&
		Info->TryGetObjectField(TEXT("sockets"), Sockets))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Socket : (*Sockets)->Values)
		{
			if (!Socket.Key.StartsWith(TEXT("Lamp_")))
			{
				continue;
			}
			const TArray<TSharedPtr<FJsonValue>>* Cm = nullptr;
			if (!Socket.Value.IsValid() || !Socket.Value->TryGetArray(Cm) || Cm->Num() != 3)
			{
				continue;
			}
			const FVector At = TsLoungeOffset + FVector((*Cm)[0]->AsNumber(), (*Cm)[1]->AsNumber(), (*Cm)[2]->AsNumber());
			const bool bWarm = Socket.Key.StartsWith(TEXT("Lamp_warm"));
			const bool bCyan = Socket.Key.StartsWith(TEXT("Lamp_cyan"));
			UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->SetIntensity(bCyan ? 250.0f : (bWarm ? 700.0f : 550.0f));
			Lamp->SetLightColor(bCyan ? TsCyan : (bWarm ? FLinearColor(1.0f, 0.80f, 0.60f) : FLinearColor(0.85f, 0.92f, 1.0f)));
			Lamp->SetAttenuationRadius(bCyan ? 350.0f : 650.0f);
			Lamp->SetSourceRadius(15.0f);
			Lamp->SetSoftSourceRadius(40.0f);
			Lamp->SetCastShadows(false);
			Lamp->SetupAttachment(Root);
			Lamp->SetRelativeLocation(At);
			Lamp->RegisterComponent();
			Lamps.Add(Lamp);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Title stage: ship lounge with %d lamps from its fittings"), Lamps.Num());
	return true;
}

void ATitleStage::BuildWreckage()
{
	for (const FTsWreck& Spec : TsWrecks)
	{
		const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), Spec.Name, Spec.Name, Spec.Name);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Wreck = NewObject<UStaticMeshComponent>(this);
		Wreck->SetStaticMesh(Mesh);
		Wreck->SetMobility(EComponentMobility::Movable);
		Wreck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wreck->SetCanEverAffectNavigation(false);
		Wreck->bAffectDynamicIndirectLighting = false;
		Wreck->SetLightingChannels(false, true, false);  // the planet's sun, BuildLights
		Wreck->SetupAttachment(Root);
		Wreck->SetRelativeLocationAndRotation(Spec.At, Spec.Turn);
		Wreck->SetRelativeScale3D(FVector(Spec.Scale));
		for (int32 Slot = 0; Slot < Wreck->GetNumMaterials(); ++Slot)
		{
			if (UMaterialInstanceDynamic* Lit = Wreck->CreateDynamicMaterialInstance(Slot))
			{
				Lit->SetScalarParameterValue(TEXT("EmissiveStrength"), TsLoungeGlow);
				Materials.Add(Lit);
			}
		}
		Wreck->RegisterComponent();
		Wrecks.Add(Wreck);
		WreckTumble.Add(Spec.Tumble);
		WreckDrift.Add(Spec.Drift);
	}
}

void ATitleStage::BuildCabin(UMaterialInterface* Pbr, UMaterialInterface* Plain)
{
	Cabin = NewObject<UProceduralMeshComponent>(this, TEXT("Cabin"));
	Cabin->bUseAsyncCooking = false;
	Cabin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cabin->SetCanEverAffectNavigation(false);
	Cabin->SetupAttachment(Root);

	// Section 0: the frame (sill, header, mullions); 1: the floor; 2: cyan strips; 3: gold strips.
	FTsMesh Frame;
	Frame.AddBox(FVector(TsWindowX + 10.0, 0.0, TsSillTop * 0.5), FVector(30.0, 900.0, TsSillTop * 0.5), TsFrameColour);
	Frame.AddBox(FVector(TsWindowX + 10.0, 0.0, TsHeaderBottom + 60.0), FVector(30.0, 900.0, 60.0), TsFrameColour);
	for (const double Y : TsMullions)
	{
		Frame.AddBox(FVector(TsWindowX + 4.0, Y, (TsSillTop + TsHeaderBottom) * 0.5), FVector(12.0, 7.0, (TsHeaderBottom - TsSillTop) * 0.5), TsFrameColour);
	}
	Frame.Upload(*Cabin, 0);
	FTsMesh Floor;
	Floor.AddBox(FVector(200.0, 0.0, -2.0), FVector(360.0, 900.0, 2.0), TsFloorColour);
	Floor.Upload(*Cabin, 1);
	FTsMesh Cyan;
	Cyan.AddBox(FVector(TsWindowX - 20.5, 0.0, TsSillTop - 1.0), FVector(1.0, 900.0, 0.8), TsCyan);
	for (const double Y : TsMullions)
	{
		Cyan.AddBox(FVector(TsWindowX - 8.5, Y, (TsSillTop + TsHeaderBottom) * 0.5), FVector(0.6, 1.2, (TsHeaderBottom - TsSillTop) * 0.5 - 6.0), TsCyan);
	}
	Cyan.Upload(*Cabin, 2);
	FTsMesh Gold;
	Gold.AddBox(FVector(TsWindowX - 20.5, 0.0, TsHeaderBottom + 1.0), FVector(1.0, 900.0, 0.6), TsGold);
	Gold.Upload(*Cabin, 3);

	Cabin->SetMaterial(0, MakeSurface(Pbr, Plain, TsFrameColour, 0.32f));
	Cabin->SetMaterial(1, MakeSurface(Pbr, Plain, TsFloorColour, 0.18f));
	Cabin->SetMaterial(2, MakeSurface(Pbr, Plain, FLinearColor(0.01f, 0.02f, 0.025f), 0.4f, TsCyan, TsCyanGlow));
	Cabin->SetMaterial(3, MakeSurface(Pbr, Plain, FLinearColor(0.02f, 0.015f, 0.01f), 0.4f, TsGold, TsGoldGlow));
	Cabin->RegisterComponent();
}

void ATitleStage::BuildPlanet(UMaterialInterface* Pbr, UMaterialInterface* Plain, UMaterialInterface* Glow)
{
	const FVector Eye(0.0, 0.0, TsEyeCm);
	const bool bLounge = HasInterior();
	const double AngularRadius = bLounge ? TsLoungePlanetAngularRadius : TsPlanetAngularRadius;
	const FVector Toward = (bLounge ? FRotator(TsLoungePlanetPitch, TsLoungePlanetYaw, 0.0) : FRotator(TsPlanetPitch, TsPlanetYaw, 0.0)).Vector();
	const double Distance = TsPlanetRadius / FMath::Sin(FMath::DegreesToRadians(AngularRadius));
	const FVector Centre = Eye + Toward * Distance;

	PlanetAxis = NewObject<USceneComponent>(this, TEXT("PlanetAxis"));
	PlanetAxis->SetupAttachment(Root);
	PlanetAxis->SetRelativeLocationAndRotation(Centre, bLounge ? TsLoungePlanetTilt : TsPlanetTilt);
	PlanetAxis->RegisterComponent();

	// The surface with the clouds laid over it. The 8K .r3tx maps (with their relief, roughness and city lights) first;
	// else the older 4K PNGs (surface and cloud cover); without either, a plain blue world.
	const FString Folder = TitleStage::ArtFolder();
	UTexture2D* Map = TsLoadR3tx(Folder / TEXT("planet_color.r3tx"), true, false);
	UTexture2D* Relief = nullptr;
	UTexture2D* Rough = nullptr;
	UTexture2D* Lights = nullptr;
	if (Map)
	{
		Textures.Add(Map);
		bPlanetMap = true;
		Relief = TsLoadR3tx(Folder / TEXT("planet_normal.r3tx"), false, true);
		Rough = TsLoadR3tx(Folder / TEXT("planet_rough.r3tx"), false, false);
		Lights = TsLoadR3tx(Folder / TEXT("planet_lights.r3tx"), true, false);
		for (UTexture2D* Extra : {Relief, Rough, Lights})
		{
			if (Extra)
			{
				Textures.Add(Extra);
			}
		}
	}
	TArray64<uint8> Surface;
	TArray64<uint8> Clouds;
	int32 W = 0;
	int32 H = 0;
	int32 CloudW = 0;
	int32 CloudH = 0;
	if (!Map && TsLoadPng(Folder / TEXT("planet_color.png"), Surface, W, H))
	{
		if (TsLoadPng(Folder / TEXT("planet_clouds.png"), Clouds, CloudW, CloudH) && CloudW == W && CloudH == H)
		{
			// The cloud map is grey cover; clouds are a soft white (sRGB 236).
			for (int64 I = 0; I + 3 < Surface.Num(); I += 4)
			{
				const int32 Cover = Clouds[I + 1];
				for (int32 C = 0; C < 3; ++C)
				{
					Surface[I + C] = static_cast<uint8>((Surface[I + C] * (255 - Cover) + 236 * Cover) / 255);
				}
			}
		}
		Map = TsMakeTexture(Surface.GetData(), W, H);
		if (Map)
		{
			Textures.Add(Map);
			bPlanetMap = true;
		}
	}
	bPlanetDetail = Relief != nullptr;

	Planet = NewObject<UProceduralMeshComponent>(this, TEXT("Planet"));
	Planet->bUseAsyncCooking = false;
	Planet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Planet->SetCanEverAffectNavigation(false);
	Planet->SetCastShadow(false);
	Planet->SetupAttachment(PlanetAxis);
	FTsMesh Sphere;
	Sphere.AddSphere(TsPlanetRadius, 192, 384, false, TsOceanColour);
	Sphere.Upload(*Planet, 0);
	UMaterialInterface* PlanetSurface = MakeSurface(Pbr, Plain, TsOceanColour, 0.75f, FLinearColor::Black, Lights ? TsCityGlow : 0.0f, Map, Lights);
	if (UMaterialInstanceDynamic* Detail = Cast<UMaterialInstanceDynamic>(PlanetSurface))
	{
		// The relief catches the low sun along the terminator; the sea is smooth (the sun's glint), land and cloud rough.
		if (Relief)
		{
			Detail->SetTextureParameterValue(TEXT("NormalMap"), Relief);
		}
		if (Rough)
		{
			Detail->SetTextureParameterValue(TEXT("RoughnessMap"), Rough);
			Detail->SetScalarParameterValue(TEXT("RoughnessScale"), 1.0f);
		}
	}
	Planet->SetLightingChannels(false, true, false);
	Planet->SetMaterial(0, PlanetSurface);
	Planet->RegisterComponent();

	// The air: a glow round the limb, on rings facing the camera just in front of the planet: a haze thickening towards
	// the edge over the lit surface, a bright thin line at the edge, fading out into space. Blue where the sun shines on
	// the air, orange-red where the limb crosses the terminator (sunset seen from orbit), dim on the night side. Only the
	// pieces the camera can see are made (the limb's top arc), finely, so the glow is smooth.
	if (!Glow)
	{
		return;
	}
	const double RingDistance = Distance - TsPlanetRadius * 1.02;
	const double Limb = RingDistance * FMath::Tan(FMath::DegreesToRadians(AngularRadius));
	const FVector SunTravel = bLounge ? TsLoungePlanetSunTravel : TsSunTravel;
	AirGlow = NewObject<UProceduralMeshComponent>(this, TEXT("AirGlow"));
	AirGlow->bUseAsyncCooking = false;
	AirGlow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AirGlow->SetCanEverAffectNavigation(false);
	AirGlow->SetCastShadow(false);
	AirGlow->SetupAttachment(Root);
	const FVector RingCentre = Eye + Toward * RingDistance;
	const FRotator RingFacing = (Eye - RingCentre).Rotation();
	AirGlow->SetRelativeLocationAndRotation(RingCentre, RingFacing);
	const double Edges[] = {0.86, 0.90, 0.93, 0.955, 0.972, 0.984, 0.992, 0.997, 1.0, 1.0025, 1.0055, 1.009, 1.014, 1.02, 1.028, 1.038, 1.052, 1.07};
	constexpr int32 Bands = static_cast<int32>(UE_ARRAY_COUNT(Edges)) - 1;
	// Fine sectors (PC round 1: 72 showed as coloured steps along the limb); only those the viewport shows are made.
	constexpr int32 Sectors = 200;
	const FVector ToSun = -SunTravel.GetSafeNormal();
	const FRotationMatrix Facing(RingFacing);
	const FLinearColor DayAir(0.40f, 0.66f, 1.0f);
	const FLinearColor HighAir(0.22f, 0.45f, 1.0f);
	const FLinearColor Sunset(1.0f, 0.42f, 0.16f);
	int32 Section = 0;
	for (int32 Sector = 0; Sector < Sectors; ++Sector)
	{
		const double A0 = 2.0 * UE_DOUBLE_PI * Sector / Sectors;
		const double A1 = 2.0 * UE_DOUBLE_PI * (Sector + 1) / Sectors;
		const double Mid = (A0 + A1) * 0.5;
		const FVector Radial = Facing.TransformVector(FVector(0.0, FMath::Cos(Mid), FMath::Sin(Mid)));
		// Skip what the camera never sees: the limb point's direction from the eye, against the view (45 degrees wide,
		// looking a little down) with a margin.
		const FVector LimbPoint = RingCentre + Radial * Limb - Eye;
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(LimbPoint.Y, LimbPoint.X));
		const double PitchUp = FMath::RadiansToDegrees(FMath::Atan2(LimbPoint.Z, FVector2D(LimbPoint.X, LimbPoint.Y).Size()));
		if (bLounge ? (Yaw < -18.0 || Yaw > 28.0 || PitchUp < -10.0 || PitchUp > 15.0) : (FMath::Abs(Yaw) > 40.0 || PitchUp < -24.0))
		{
			continue;
		}
		const float SunSide = static_cast<float>(FVector::DotProduct(Radial, ToSun));
		const float Lit = FMath::Clamp(SunSide * 0.9f + 0.3f, 0.05f, 1.0f);
		const float Dusk = FMath::Clamp(1.0f - FMath::Abs(SunSide + 0.05f) / 0.32f, 0.0f, 1.0f);
		for (int32 Band = 0; Band < Bands; ++Band)
		{
			const double Middle = (Edges[Band] + Edges[Band + 1]) * 0.5;
			const float Opacity = Middle < 1.0
				? 0.62f * static_cast<float>(FMath::Pow((Middle - 0.86) / 0.14, 2.6))
				: 0.62f * static_cast<float>(FMath::Exp(-(Middle - 1.0) / 0.017));
			FLinearColor Tone = Middle < 1.0 ? DayAir : FLinearColor::LerpUsingHSV(DayAir, HighAir, FMath::Clamp(static_cast<float>((Middle - 1.0) / 0.05), 0.0f, 1.0f));
			Tone = FMath::Lerp(Tone, Sunset, Dusk * (Middle < 1.0 ? 0.55f : 0.8f));
			const float Bright = FMath::Max(Lit, Dusk * 0.7f);
			FTsMesh Piece;
			Piece.AddRingPiece(Limb * Edges[Band], Limb * Edges[Band + 1], A0, A1, 4);
			Piece.Upload(*AirGlow, Section);
			if (UMaterialInstanceDynamic* Air = UMaterialInstanceDynamic::Create(Glow, this))
			{
				Air->SetVectorParameterValue(TEXT("Color"), Tone * Bright);
				Air->SetScalarParameterValue(TEXT("Opacity"), Opacity * FMath::Sqrt(Bright));
				AirGlow->SetMaterial(Section, Air);
				Materials.Add(Air);
			}
			++Section;
		}
	}
	AirGlow->RegisterComponent();
}

void ATitleStage::BuildGalaxy(UMaterialInterface* Pbr, UMaterialInterface* Plain)
{
	UTexture2D* Map = nullptr;
	TArray64<uint8> Pixels;
	int32 W = 0;
	int32 H = 0;
	if (TsLoadPng(TitleStage::ArtFolder() / TEXT("galaxy.png"), Pixels, W, H))
	{
		Map = TsMakeTexture(Pixels.GetData(), W, H);
		if (Map)
		{
			Textures.Add(Map);
			bGalaxyMap = true;
		}
	}
	Galaxy = NewObject<UProceduralMeshComponent>(this, TEXT("Galaxy"));
	Galaxy->bUseAsyncCooking = false;
	Galaxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Galaxy->SetCanEverAffectNavigation(false);
	Galaxy->SetCastShadow(false);
	Galaxy->bAffectDynamicIndirectLighting = false;
	// Only on the third light channel: the sun and the lamps (channel 0) leave the sky black, only its glow shows.
	Galaxy->SetLightingChannels(false, false, true);
	Galaxy->SetupAttachment(Root);
	Galaxy->SetRelativeLocationAndRotation(FVector(0.0, 0.0, TsEyeCm), TsGalaxyTurn);
	FTsMesh Sphere;
	Sphere.AddSphere(TsGalaxyRadius, 64, 128, true, TsNightSky);
	Sphere.Upload(*Galaxy, 0);
	Galaxy->SetMaterial(0, MakeSurface(Pbr, Plain, FLinearColor::Black, 1.0f, Map ? FLinearColor::White : TsNightSky, Map ? TsGalaxyGlow : 300.0f,
		nullptr, Map));
	Galaxy->RegisterComponent();

	// The window's piece of sky at full sharpness (sky_view.png): in front of the sphere, the same stars and band.
	TArray64<uint8> ViewPixels;
	int32 ViewW = 0;
	int32 ViewH = 0;
	UTexture2D* ViewMap = nullptr;
	if (TsLoadPng(TitleStage::ArtFolder() / TEXT("sky_view.png"), ViewPixels, ViewW, ViewH))
	{
		ViewMap = TsMakeTexture(ViewPixels.GetData(), ViewW, ViewH, true);
	}
	if (!ViewMap)
	{
		return;
	}
	Textures.Add(ViewMap);
	SkyView = NewObject<UProceduralMeshComponent>(this, TEXT("SkyView"));
	SkyView->bUseAsyncCooking = false;
	SkyView->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyView->SetCanEverAffectNavigation(false);
	SkyView->SetCastShadow(false);
	SkyView->bAffectDynamicIndirectLighting = false;
	SkyView->SetLightingChannels(false, false, true);
	SkyView->SetupAttachment(Root);
	SkyView->SetRelativeLocation(FVector(0.0, 0.0, TsEyeCm));
	FTsMesh Quad;
	Quad.AddFacingQuad(TsViewDistance, TsViewDistance * TsViewHalfX, TsViewDistance * TsViewHalfY);
	Quad.Upload(*SkyView, 0);
	SkyView->SetMaterial(0, MakeSurface(Pbr, Plain, FLinearColor::Black, 1.0f, FLinearColor::White, TsGalaxyGlow, nullptr, ViewMap));
	SkyView->RegisterComponent();
	bSkyView = true;
}

void ATitleStage::BuildLights()
{
	Sun = NewObject<UDirectionalLightComponent>(this, TEXT("Sun"));
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetIntensity(TsSunLux);
	Sun->SetLightColor(TsSunColour);
	Sun->SetCastShadows(true);
	Sun->SetAtmosphereSunLight(false);
	Sun->ForwardShadingPriority = 1;  // the main one (two directional lights stand; round 2 showed the engine's warning)
	Sun->SetDynamicShadowDistanceMovableLight(3000.0f);
	Sun->SetupAttachment(Root);
	Sun->RegisterComponent();
	Sun->SetRelativeRotation(TsSunTravel.Rotation());
	BuildPlanetSun();

	// Lamps (local cm, candelas, colour, reach): a soft key up and left of the camera for her face, a cool glow from
	// the sill behind her, a warm light over her head for her hair.
	struct FTsLamp
	{
		FVector At;
		float Candelas;
		FLinearColor Colour;
		float Reach;
		float Soft;
	};
	const FTsLamp LampSpecs[] = {
		{FVector(70.0, -120.0, 225.0), 9000.0f, FLinearColor(0.92f, 0.95f, 1.0f), 900.0f, 60.0f},
		{FVector(470.0, 40.0, 60.0), 2500.0f, TsCyan, 500.0f, 30.0f},
		{FVector(330.0, 50.0, 330.0), 1500.0f, FLinearColor(1.0f, 0.86f, 0.7f), 400.0f, 40.0f},
	};
	// In the lounge: her key light and the warm light over her hair, moved to her spot (the room's own fittings light the
	// rest, BuildInterior).
	const FTsLamp LoungeLampSpecs[] = {
		// PC round 1: her face was too dark at 7000; round 2: 15000 a metre nearer washed her skin out white (the subsurface
		// light overflows, as on the You screen in #475). About 1.7 times round 1's light on her face.
		{FVector(130.0, 0.0, 210.0), 9000.0f, FLinearColor(0.95f, 0.96f, 1.0f), 800.0f, 50.0f},
		{FVector(390.0, 90.0, 290.0), 1200.0f, FLinearColor(1.0f, 0.86f, 0.7f), 350.0f, 40.0f},
	};
	for (const FTsLamp& Spec : HasInterior() ? MakeArrayView(LoungeLampSpecs) : MakeArrayView(LampSpecs))
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(Spec.Candelas);
		Lamp->SetLightColor(Spec.Colour);
		Lamp->SetAttenuationRadius(Spec.Reach);
		Lamp->SetSourceRadius(Spec.Soft);
		Lamp->SetSoftSourceRadius(Spec.Soft * 2.0f);
		Lamp->SetCastShadows(false);
		Lamp->SetupAttachment(Root);
		Lamp->SetRelativeLocation(Spec.At);
		Lamp->RegisterComponent();
		Lamps.Add(Lamp);
	}
	BuildExposure();
}

void ATitleStage::BuildPlanetSun()
{
	// The planet's and the wreckage's own sun (their light channel 1): the room's sun above lights only the room and her.
	PlanetSun = NewObject<UDirectionalLightComponent>(this, TEXT("PlanetSun"));
	PlanetSun->SetMobility(EComponentMobility::Movable);
	PlanetSun->SetIntensity(TsSunLux);
	PlanetSun->SetLightColor(TsSunColour);
	PlanetSun->SetCastShadows(true);
	PlanetSun->SetAtmosphereSunLight(false);
	PlanetSun->SetLightingChannels(false, true, false);
	PlanetSun->ForwardShadingPriority = 0;
	PlanetSun->SetupAttachment(Root);
	PlanetSun->RegisterComponent();
	PlanetSun->SetRelativeRotation((HasInterior() ? TsLoungePlanetSunTravel : TsSunTravel).Rotation());
}

void ATitleStage::BuildExposure()
{
	// A held exposure (the sky's auto exposure is off while the stage stands), soft bloom and vignette.
	Exposure = NewObject<UPostProcessComponent>(this, TEXT("Exposure"));
	Exposure->bUnbound = true;
	Exposure->Priority = 50.0f;
	FPostProcessSettings& P = Exposure->Settings;
	P.bOverride_AutoExposureMethod = true;
	P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureBias = true;
	P.AutoExposureBias = 0.0f;
	P.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	P.AutoExposureApplyPhysicalCameraExposure = false;
	P.bOverride_AutoExposureMinBrightness = true;
	P.AutoExposureMinBrightness = TsExposureEV;
	P.bOverride_AutoExposureMaxBrightness = true;
	P.AutoExposureMaxBrightness = TsExposureEV;
	P.bOverride_AutoExposureSpeedUp = true;
	P.AutoExposureSpeedUp = 20.0f;
	P.bOverride_AutoExposureSpeedDown = true;
	P.AutoExposureSpeedDown = 20.0f;
	P.bOverride_BloomIntensity = true;
	P.BloomIntensity = 0.6f;
	P.bOverride_VignetteIntensity = true;
	P.VignetteIntensity = 0.35f;
	P.bOverride_LensFlareIntensity = true;
	P.LensFlareIntensity = 0.0f;
	P.bOverride_FilmGrainIntensity = true;
	P.FilmGrainIntensity = 0.0f;
	Exposure->SetupAttachment(Root);
	Exposure->RegisterComponent();
}

void ATitleStage::PickLook()
{
	// 1. The character of the last game saved or loaded (TitleStage::RememberCharacter).
	CreatorPeople::FLook Look;
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *TsCharacterFile()) && CreatorPeople::Decode(Text.TrimStartAndEnd(), Look))
	{
		LookText = Text.TrimStartAndEnd();
		LookSource = TEXT("remembered");
	}
	// 2. Before anything was remembered: the protagonist of the newest save (read once, then remembered).
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	if (LookText.IsEmpty() && Bridge && Bridge->GetDefs())
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(USimSubsystem::GetSaveDirectory() / TEXT("*.save")), true, false);
		FString Newest;
		FDateTime NewestTime = FDateTime::MinValue();
		for (const FString& File : Files)
		{
			const FDateTime Time = IFileManager::Get().GetTimeStamp(*(USimSubsystem::GetSaveDirectory() / File));
			if (Time > NewestTime)
			{
				NewestTime = Time;
				Newest = File;
			}
		}
		std::vector<uint8_t> Bytes;
		std::string Error;
		if (!Newest.IsEmpty() && colony::readSaveFile(TCHAR_TO_UTF8(*(USimSubsystem::GetSaveDirectory() / Newest)), Bytes, Error))
		{
			const colony::SaveLoadResult Loaded = colony::loadSim(Bytes, Bridge->GetDefs());
			const FString Found = Loaded.sim ? TitleStage::FindCharacterText(*Loaded.sim) : FString();
			if (!Found.IsEmpty() && CreatorPeople::Decode(Found, Look))
			{
				LookText = Found;
				LookSource = TEXT("save");
				TitleStage::RememberCharacterText(Found);
			}
		}
	}
	// 3. The creator's own woman with long straight hair.
	if (LookText.IsEmpty())
	{
		Look = CreatorPeople::FLook();
		Look.Seed = CreatorPeople::kDefaultSeed;
		Look.bFemale = true;
		Look.Values.Add(TEXT("hairStyle"), 1.0f);  // Long (CreatorHairStyles)
		LookText = CreatorPeople::Encode(Look);
		LookSource = TEXT("default");
	}
	bLookFemale = Look.bFemale;
}

bool ATitleStage::HasPlanet() const
{
	return Planet.Get() != nullptr;
}

bool ATitleStage::HasGalaxy() const
{
	return Galaxy.Get() != nullptr;
}

bool ATitleStage::HasBody() const
{
	return DisplayPawn && DisplayPawn->GetMakeHumanMesh() && DisplayPawn->GetMakeHumanMesh()->GetSkeletalMeshAsset();
}

FTransform ATitleStage::GetCameraTransform() const
{
	// A slow drift of a few centimetres and a fraction of a degree, so the picture breathes (less as the camera comes in).
	const double T = Age;
	const double Still = 1.0 - ZoomShown;
	const FVector Drift = FVector(FMath::Sin(T * 0.21) * TsDriftCm * 0.6, FMath::Sin(T * 0.13 + 1.0) * TsDriftCm, FMath::Sin(T * 0.17 + 2.0) * TsDriftCm * 0.6) * Still;
	const FRotator Look(TsPitch + 0.15 * FMath::Sin(T * 0.11), 0.25 * FMath::Sin(T * 0.09 + 0.5), 0.0);
	FVector At = FVector(0.0, 0.0, TsEyeCm) + Drift;
	FQuat Facing = Look.Quaternion();
	if (ZoomShown > 0.0f)
	{
		// In towards her: along the line from her to the camera, to a spot in front of her face, looking at her chest.
		const FVector Her = HasInterior() ? TsLoungePawnSpot : TsPawnSpot;
		FVector Back = FVector(0.0, 0.0, 0.0) - FVector(Her.X, Her.Y, 0.0);
		Back.Normalize();
		const FVector Near = FVector(Her.X, Her.Y, TsZoomEyeCm) + Back * TsZoomDistanceCm;
		const FQuat NearFacing = (FVector(Her.X, Her.Y, TsZoomLookCm) - Near).Rotation().Quaternion();
		const float Ease = ZoomShown * ZoomShown * (3.0f - 2.0f * ZoomShown);
		At = FMath::Lerp(At, Near, static_cast<double>(Ease));
		Facing = FQuat::Slerp(Facing, NearFacing, Ease);
	}
	const FTransform Local(Facing, At);
	return Local * GetActorTransform();
}

float ATitleStage::GetFieldOfView() const
{
	const float Wide = HasInterior() ? TsLoungeFieldOfView : TsFieldOfView;
	const float Ease = ZoomShown * ZoomShown * (3.0f - 2.0f * ZoomShown);
	return FMath::Lerp(Wide, TsZoomFieldOfView, Ease);
}

void ATitleStage::AddSpin(float Degrees)
{
	SpinAsked += Degrees;
}

void ATitleStage::AddZoom(float Steps)
{
	ZoomAsked = FMath::Clamp(ZoomAsked + Steps * TsZoomStep, 0.0f, 1.0f);
}

void ATitleStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Delta = FMath::Clamp(DeltaSeconds, 0.0f, 0.1f);
	Age += Delta;
	if (Planet)
	{
		Planet->AddLocalRotation(FRotator(0.0, TsPlanetDegreesPerSecond * Delta, 0.0));
	}
	if (bOnlyOutside)
	{
		return;
	}
	for (int32 I = 0; I < Wrecks.Num(); ++I)
	{
		if (UStaticMeshComponent* Wreck = Wrecks[I])
		{
			Wreck->AddLocalRotation(WreckTumble[I] * Delta);
			Wreck->AddRelativeLocation(WreckDrift[I] * Delta);
		}
	}
	// Her turn and the camera's zoom ease to what the mouse asked.
	if (GTsTestZoom.GetValueOnGameThread() >= 0.0f)
	{
		ZoomAsked = FMath::Clamp(GTsTestZoom.GetValueOnGameThread(), 0.0f, 1.0f);
	}
	SpinShown = FMath::FInterpTo(SpinShown, SpinAsked + GTsTestSpin.GetValueOnGameThread(), Delta, 9.0f);
	ZoomShown = FMath::FInterpTo(ZoomShown, ZoomAsked, Delta, 6.0f);
	UpdatePawn();
}

void ATitleStage::UpdatePawn()
{
	UWorld* World = GetWorld();
	USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	if (!Pawns || !Pawns->AreAssetsLoaded())
	{
		return;
	}
	const FVector Spot = GetActorTransform().TransformPosition(HasInterior() ? TsLoungePawnSpot : TsPawnSpot);
	const float Yaw = static_cast<float>(GetActorRotation().Yaw) + (HasInterior() ? TsLoungePawnYaw : TsPawnYaw) + SpinShown;
	if (!DisplayPawn)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		DisplayPawn = World->SpawnActor<ASimPawnActor>(Spot, FRotator(0.0, Yaw, 0.0), Params);
		if (!DisplayPawn)
		{
			return;
		}
		DisplayPawn->Setup(*Pawns, colony::kNoEntity, 400.0f, false);
		DisplayPawn->SetDetail(ESimPawnDetail::Full, 0.0f);
		CreatorPeople::FLook Look;
		CreatorPeople::Decode(LookText, Look);
		FSimPawnLooks Base;
		Base.bFemale = Look.bFemale;
		DisplayPawn->ApplyLooks(*Pawns, CreatorPeople::LooksFor(Look, Base));
		bPawnFirstFrame = true;
	}
	DisplayPawn->SetActorLocationAndRotation(Spot, FRotator(0.0, Yaw, 0.0));
	DisplayPawn->ApplyCreatorLook(LookText);
	if (!bDressed && DisplayPawn->GetMakeHumanMesh())
	{
		Dress(*Pawns);
	}
	DisplayPawn->SyncGarmentMorphs();
	DisplayPawn->UpdateGarmentBends();
	// Standing at ease: the idle the animation picks when a body stands still (it breathes and shifts its weight).
	if (USimPawnAnimInstance* Anim = DisplayPawn->GetAnim())
	{
		FSimPawnAnimInputs& In = Anim->Inputs;
		In.Location = Spot;
		In.Yaw = Yaw;
		In.Velocity = FVector::ZeroVector;
		In.CruiseSpeed = 400.0f;
		In.Detail = ESimPawnDetail::Full;
		In.bTeleported = bPawnFirstFrame;
		In.bHoldFacing = false;
		In.bStandTwist = true;
		In.bTurnFeet = false;
		In.bLegsFromClip = false;
		In.bHitLayer = false;
		In.Route.Reset();
		bPawnFirstFrame = false;
	}
	if (IdleName.IsEmpty())
	{
		PlayIdle();
	}
}

void ATitleStage::PlayIdle()
{
	USimPawnAnimInstance* Anim = DisplayPawn ? DisplayPawn->GetAnim() : nullptr;
	if (!Anim || !HasBody())
	{
		return;
	}
	for (const TCHAR* Path : TsIdlePaths)
	{
		UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Clip || Clip->GetPlayLength() <= 0.5f)
		{
			continue;
		}
		// The whole body, looped for as long as the title stands.
		if (Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, 0.3f, 0.3f, 1.0f, 100000))
		{
			IdleName = Clip->GetName();
			UE_LOG(LogTemp, Display, TEXT("Title stage: she stands at ease (%s)"), *IdleName);
		}
		return;
	}
	IdleName = TEXT("none");
}

void ATitleStage::Dress(USimPawnSubsystem& Pawns)
{
	const FString Base = DisplayPawn->GetLooks().MakeHuman;
	const auto Pick = [&Pawns, &Base](TArrayView<const TCHAR* const> Names) -> FString
	{
		for (const TCHAR* Name : Names)
		{
			if (Pawns.GetGarmentMesh(Base, Name))
			{
				return Name;
			}
		}
		return FString();
	};
	const FString Top = Pick(MakeArrayView(TsTops));
	const FString Bottom = Pick(MakeArrayView(TsBottoms));
	// Put on in order, trousers first; made up for the stage (no sim items), so the same garments every time.
	FSimPawnApparel Clothes;
	if (!Bottom.IsEmpty())
	{
		FSimWornPiece& Piece = Clothes.Pieces.AddDefaulted_GetRef();
		Piece.Item = TsBottomItem;
		Piece.Def = 1;
		Piece.Cuts.Add(Bottom);
		Piece.bHasTint = true;
		Piece.Tint = TsBottomColour;
		Piece.bCoversCrotch = true;
		Piece.bLegwear = true;
	}
	if (!Top.IsEmpty())
	{
		FSimWornPiece& Piece = Clothes.Pieces.AddDefaulted_GetRef();
		Piece.Item = TsTopItem;
		Piece.Def = 2;
		Piece.Cuts.Add(Top);
		Piece.bHasTint = true;
		Piece.Tint = TsTopColour;
		Piece.PuffWaist = 1.5f;  // over the jeans at the waist, on the skin above (FSimWornPiece::PuffWaist)
		Piece.bTuckIn = true;    // tucked into the jeans below their top edge (FSimWornPiece::bTuckIn)
	}
	DisplayPawn->ApplyApparel(Pawns, Clothes, 0x5449544C45535447ULL);
	// The lumen-world look: one colour each (not the item palette), no wear, and a sheen.
	const TArray<TObjectPtr<UMeshComponent>>& Worn = DisplayPawn->GetWornMeshes();
	const TArray<uint32>& Items = DisplayPawn->GetWornMeshItems();
	for (int32 I = 0; I < Worn.Num(); ++I)
	{
		UMeshComponent* Mesh = Worn[I];
		if (!Mesh)
		{
			continue;
		}
		const bool bTop = Items.IsValidIndex(I) && Items[I] == TsTopItem;
		const FLinearColor Colour = bTop ? TsTopColour : TsBottomColour;
		Mesh->SetCustomPrimitiveDataVector3(MakeHumanGarmentTintIndex, FVector(Colour.R, Colour.G, Colour.B));
		Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentWearIndex, 0.0f);
		Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentTintAmountIndex, 1.0f);
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			if (UMaterialInstanceDynamic* Sheen = Mesh->CreateDynamicMaterialInstance(Slot))
			{
				Sheen->SetScalarParameterValue(TEXT("Roughness"), bTop ? TsTopRoughness : TsBottomRoughness);
			}
		}
	}
	Outfit = Bottom.IsEmpty() ? Top : (Top.IsEmpty() ? Bottom : Top + TEXT("+") + Bottom);
	bDressed = true;
	UE_LOG(LogTemp, Display, TEXT("Title stage: she wears %s"), Outfit.IsEmpty() ? TEXT("nothing (no garments imported)") : *Outfit);
}

void ATitleStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (DisplayPawn)
	{
		DisplayPawn->Destroy();
		DisplayPawn = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
