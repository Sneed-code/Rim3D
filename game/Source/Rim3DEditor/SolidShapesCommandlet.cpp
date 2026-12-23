#include "SolidShapesCommandlet.h"

#include "ColonySim/Defs.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ColonySim/Solids.h"
#include "CompGeom/ConvexDecomposition3.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConvexElem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogSolidShapes, Log, All);

namespace
{
	// The decomposition (docs/design/solids.md): about 8 pieces, up to 16 for a model that needs them, split no further once a
	// piece's hull is within 2 cm of the model; pieces thinner than 1 cm are merged away.
	constexpr int32 SolidShapesHulls = 8;
	constexpr int32 SolidShapesMaxHulls = 16;
	constexpr int32 SolidShapesExtraSplits = 16;
	constexpr double SolidShapesErrorCm = 2.0;
	constexpr double SolidShapesMinThicknessCm = 1.0;
	// Corners kept per piece in the Solids defs (the sim makes its own plan outline from them): the farthest-apart ones.
	constexpr int32 SolidShapesMaxCorners = 32;
	// Walk-in models (a def with walkOn: docs/design/solids.md "Walk-in models"): measured on a grid this fine (metres), out to
	// this far past the footprint (legs and hatches reach out); a surface up to this high is floor to stand on.
	constexpr double SolidWalkStepM = 0.05;
	constexpr double SolidWalkMarginM = 1.0;
	constexpr double SolidWalkFloorMaxM = 0.35;
	// Bumped when the measuring changes, so every model is measured again.
	const TCHAR* SolidShapesVersion = TEXT("solids-v2");

	/** FNV-1a 64 over everything that makes a model's shape: its triangles, its moving parts as they are held, and how its def places it. */
	struct FSolidHash
	{
		uint64 H = 1469598103934665603ULL;
		void Bytes(const void* Data, int64 Count)
		{
			const uint8* P = static_cast<const uint8*>(Data);
			for (int64 I = 0; I < Count; ++I)
			{
				H ^= P[I];
				H *= 1099511628211ULL;
			}
		}
		void Text(const FString& S)
		{
			const FTCHARToUTF8 Utf8(*S);
			Bytes(Utf8.Get(), Utf8.Length());
			Bytes("|", 1);
		}
		void Number(double V)
		{
			// Rounded to 0.1 mm or 0.001 degrees, so float noise in a re-read def doesn't count as a change.
			const int64 Q = FMath::RoundToInt64(V * 10000.0);
			Bytes(&Q, sizeof(Q));
		}
		FString Hex() const { return FString::Printf(TEXT("%016llx"), H); }
	};

	/** The same stamp as colony::defsFileStamp, over a file's bytes. */
	FString SolidFileStamp(const FString& File)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			return FString();
		}
		FSolidHash Hash;
		Hash.Bytes(Bytes.GetData(), Bytes.Num());
		return Hash.Hex();
	}

	bool SolidShapesSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogSolidShapes, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** Adds the mesh's triangles (centimetres, the model's frame, after Placed) to Out and to the hash. */
	bool SolidShapesAddMesh(UStaticMesh* Mesh, const FTransform& Placed, UE::Geometry::FDynamicMesh3& Out, FSolidHash& Hash)
	{
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Description || Description->Triangles().Num() == 0)
		{
			return false;
		}
		FStaticMeshConstAttributes Attributes(*Description);
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TMap<FVertexID, int32> Index;
		for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
		{
			const FVector3f P = Positions[Vertex];
			Hash.Bytes(&P, sizeof(P));
			Index.Add(Vertex, Out.AppendVertex(FVector3d(Placed.TransformPosition(FVector(P)))));
		}
		for (const FTriangleID Triangle : Description->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexID> Corners = Description->GetTriangleVertices(Triangle);
			const int32 A = Index[Corners[0]];
			const int32 B = Index[Corners[1]];
			const int32 C = Index[Corners[2]];
			const int32 Tri[3] = {Corners[0].GetValue(), Corners[1].GetValue(), Corners[2].GetValue()};
			Hash.Bytes(Tri, sizeof(Tri));
			if (A == B || B == C || A == C)
			{
				continue;
			}
			if (Out.AppendTriangle(A, B, C) < 0)
			{
				// Not manifold there (three faces on an edge): the triangle gets corners of its own so no surface is lost.
				Out.AppendTriangle(Out.AppendVertex(Out.GetVertex(A)), Out.AppendVertex(Out.GetVertex(B)), Out.AppendVertex(Out.GetVertex(C)));
			}
		}
		return Out.TriangleCount() > 0;
	}

	/** A moving part's pose as the game holds it (BuildingSubsystem: the last held clip that moves it, at its end; else its rest pose), from Content/Rim3D/Generated/PropAnims/<Set>.json. */
	FTransform SolidShapesHeldPose(const TSharedPtr<FJsonObject>& Set, const TArray<FString>& HeldClips, const FString& Part)
	{
		const auto Key = [](const TSharedPtr<FJsonValue>& Loc, const TSharedPtr<FJsonValue>& Rot, const TSharedPtr<FJsonValue>& Scale)
		{
			double L[3] = {0.0, 0.0, 0.0};
			double R[4] = {0.0, 0.0, 0.0, 1.0};
			double S[3] = {1.0, 1.0, 1.0};
			const auto Read = [](const TSharedPtr<FJsonValue>& V, int32 N, double* Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (V.IsValid() && V->TryGetArray(A) && A->Num() == N)
				{
					for (int32 I = 0; I < N; ++I)
					{
						Out[I] = (*A)[I]->AsNumber();
					}
				}
			};
			Read(Loc, 3, L);
			Read(Rot, 4, R);
			Read(Scale, 3, S);
			return FTransform(FQuat(R[0], R[1], R[2], R[3]).GetNormalized(), FVector(L[0], L[1], L[2]), FVector(S[0], S[1], S[2]));
		};
		if (!Set.IsValid())
		{
			return FTransform::Identity;
		}
		const TSharedPtr<FJsonObject>* Anims = nullptr;
		if (Set->TryGetObjectField(TEXT("anims"), Anims))
		{
			for (int32 C = HeldClips.Num() - 1; C >= 0; --C)
			{
				const TSharedPtr<FJsonObject>* Clip = nullptr;
				const TSharedPtr<FJsonObject>* Parts = nullptr;
				const TSharedPtr<FJsonObject>* Track = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Locs = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Rots = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Scales = nullptr;
				if ((*Anims)->TryGetObjectField(HeldClips[C], Clip) && (*Clip)->TryGetObjectField(TEXT("parts"), Parts) &&
					(*Parts)->TryGetObjectField(Part, Track) && (*Track)->TryGetArrayField(TEXT("loc"), Locs) &&
					(*Track)->TryGetArrayField(TEXT("rot"), Rots) && (*Track)->TryGetArrayField(TEXT("scale"), Scales) && Locs->Num() > 0 &&
					Rots->Num() == Locs->Num() && Scales->Num() == Locs->Num())
				{
					return Key(Locs->Last(), Rots->Last(), Scales->Last());
				}
			}
		}
		const TSharedPtr<FJsonObject>* Rest = nullptr;
		const TSharedPtr<FJsonObject>* PartRest = nullptr;
		if (Set->TryGetObjectField(TEXT("rest"), Rest) && (*Rest)->TryGetObjectField(Part, PartRest))
		{
			return Key((*PartRest)->TryGetField(TEXT("loc")), (*PartRest)->TryGetField(TEXT("rot")), (*PartRest)->TryGetField(TEXT("scale")));
		}
		return FTransform::Identity;
	}

	/** Up to Max of the points, the farthest apart first (the same choice every run). */
	TArray<FVector3d> SolidShapesSpread(const TArray<FVector3d>& Points, int32 Max)
	{
		if (Points.Num() <= Max)
		{
			return Points;
		}
		TArray<FVector3d> Kept;
		TArray<double> Nearest;
		Nearest.Init(TNumericLimits<double>::Max(), Points.Num());
		int32 Next = 0;
		for (int32 I = 1; I < Points.Num(); ++I)
		{
			if (Points[I].X > Points[Next].X || (Points[I].X == Points[Next].X && Points[I].Y > Points[Next].Y))
			{
				Next = I;
			}
		}
		while (Kept.Num() < Max)
		{
			Kept.Add(Points[Next]);
			double Far = -1.0;
			int32 FarIndex = -1;
			for (int32 I = 0; I < Points.Num(); ++I)
			{
				Nearest[I] = FMath::Min(Nearest[I], FVector3d::DistSquared(Points[I], Points[Next]));
				if (Nearest[I] > Far)
				{
					Far = Nearest[I];
					FarIndex = I;
				}
			}
			if (FarIndex < 0 || Far <= 1.0e-6)
			{
				break;
			}
			Next = FarIndex;
		}
		return Kept;
	}

	FString SolidShapesNumber(double Metres)
	{
		const double Rounded = FMath::RoundToDouble(Metres * 100.0) / 100.0;
		FString Text = FString::Printf(TEXT("%.2f"), Rounded == 0.0 ? 0.0 : Rounded);
		while (Text.Contains(TEXT(".")) && (Text.EndsWith(TEXT("0")) || Text.EndsWith(TEXT("."))))
		{
			Text.LeftChopInline(1);
		}
		return Text == TEXT("-0") ? TEXT("0") : Text;
	}

	/** One Solids.json entry, condensed: its def name, line and recorded hash. */
	struct FSolidEntry
	{
		FString Line;
		FString Hash;
	};

	/** The entries of a Solids file, by def name, in the file's order. */
	bool SolidShapesReadFile(const FString& File, TArray<FString>& Order, TMap<FString, FSolidEntry>& Entries)
	{
		FString Text;
		TArray<TSharedPtr<FJsonValue>> Defs;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Defs))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : Defs)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			FString Name;
			if (Value->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("defName"), Name))
			{
				FSolidEntry Entry;
				(*Object)->TryGetStringField(TEXT("hash"), Entry.Hash);
				const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Entry.Line);
				FJsonSerializer::Serialize(Object->ToSharedRef(), Writer);
				Order.AddUnique(Name);
				Entries.Add(Name, MoveTemp(Entry));
			}
		}
		return true;
	}

	bool SolidShapesWriteFile(const FString& File, TArray<FString> Order, const TMap<FString, FSolidEntry>& Entries)
	{
		Order.Sort();
		FString Text = TEXT("[\n");
		for (int32 I = 0; I < Order.Num(); ++I)
		{
			Text += TEXT("  ") + Entries[Order[I]].Line + (I + 1 < Order.Num() ? TEXT(",\n") : TEXT("\n"));
		}
		Text += TEXT("]\n");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		return FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	/**
	 * A machine as AircraftSubsystem draws it (assets/aircraft.json): its meshes, all in the model's frame (the body and every
	 * part at rest, or every mesh in its art folder), and the model's turn (noseYaw) and lift (groundLiftCm) under the actor,
	 * whose +X is the nose. False when the file has no entry for it.
	 */
	bool SolidShapesMachine(const FString& Name, TArray<UStaticMesh*>& OutMeshes, double& OutYaw, double& OutLiftCm)
	{
		static TSharedPtr<FJsonObject> Machines;
		static bool bRead = false;
		if (!bRead)
		{
			bRead = true;
			FString Text;
			TSharedPtr<FJsonObject> Root;
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("assets/aircraft.json")));
			if (FFileHelper::LoadFileToString(Text, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
			{
				const TSharedPtr<FJsonObject>* Found = nullptr;
				if (Root->TryGetObjectField(TEXT("aircraft"), Found))
				{
					Machines = *Found;
				}
			}
		}
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		if (!Machines.IsValid() || !Machines->TryGetObjectField(Name, Entry))
		{
			return false;
		}
		const TSharedPtr<FJsonObject>& J = *Entry;
		OutYaw = J->HasField(TEXT("noseYaw")) ? J->GetNumberField(TEXT("noseYaw")) : 0.0;
		OutLiftCm = J->HasField(TEXT("groundLiftCm")) ? J->GetNumberField(TEXT("groundLiftCm")) : 0.0;
		const TCHAR* const ArtRoot = TEXT("/Game/Rim3D/Generated/Buildings");
		FString Folder;
		FString Art;
		if (J->TryGetStringField(TEXT("artFolder"), Folder) && !Folder.IsEmpty())
		{
			TArray<FAssetData> Assets;
			IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
			Registry.SearchAllAssets(true);
			Registry.GetAssetsByPath(FName(*Folder), Assets, true);
			Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.GetObjectPathString() < B.GetObjectPathString(); });
			for (const FAssetData& Asset : Assets)
			{
				if (Asset.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName())
				{
					if (UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset()))
					{
						OutMeshes.Add(Mesh);
					}
				}
			}
		}
		else if (J->TryGetStringField(TEXT("art"), Art) && !Art.IsEmpty())
		{
			OutMeshes.Add(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), ArtRoot, *Art, *Art, *Art), nullptr, LOAD_NoWarn | LOAD_Quiet));
			const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
			if (J->TryGetArrayField(TEXT("parts"), Parts))
			{
				for (const TSharedPtr<FJsonValue>& V : *Parts)
				{
					const TSharedPtr<FJsonObject> P = V.IsValid() ? V->AsObject() : nullptr;
					FString PartName;
					if (P.IsValid() && P->TryGetStringField(TEXT("name"), PartName))
					{
						const FString Full = Art + TEXT("_") + PartName;
						if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s/SM_%s.SM_%s"), ArtRoot, *Full, *Full, *Full), nullptr, LOAD_NoWarn | LOAD_Quiet))
						{
							OutMeshes.Add(Mesh);
						}
					}
				}
			}
		}
		return true;
	}

	/** Whether a Things def has a shape for walkers to measure (the same list as colony::solidShapeOf and tools/check_defs.py). */
	bool SolidShapesWanted(const colony::Def& Def)
	{
		if (Def.has("aircraft"))
		{
			return !Def.text("visual.mesh").empty();  // a machine with a model (docs/design/solids.md "Machines")
		}
		if (Def.text("category") != "Building" || Def.text("visual.mesh").empty())
		{
			return false;
		}
		return Def.text("thingClass") != "Building_Door" && !Def.flag("building.gate") && !Def.flag("building.canPlaceOverWall") &&
			!Def.has("building.bridge") && !Def.has("building.climb") && !Def.has("trap") && !Def.flag("building.floorPlan") &&
			Def.text("visual.drawnBy").empty();
	}

	/**
	 * A walk-in model (walkOn): what a body stands on and what stands in its way, on a grid over its footprint and a margin
	 * round it, in the def's frame (metres). Every triangle is sampled finely enough that no grid square it crosses is missed;
	 * a square's floor is its highest surface low enough to step onto, and it is blocked when anything stands between a
	 * step above that floor and a tall man's head above it. Blocked squares are merged into boxes the sim walks round.
	 */
	void SolidShapesWalk(const TArray<FVector3d>& Points, const TArray<FIntVector>& Tris, double FootX, double FootY, FString& FloorJson,
		TArray<TArray<FVector3d>>& Boxes)
	{
		const double X0 = -FootX * 0.5 - SolidWalkMarginM;
		const double Y0 = -FootY * 0.5 - SolidWalkMarginM;
		const int32 NX = FMath::CeilToInt32((FootX + 2.0 * SolidWalkMarginM) / SolidWalkStepM);
		const int32 NY = FMath::CeilToInt32((FootY + 2.0 * SolidWalkMarginM) / SolidWalkStepM);
		TArray<TArray<float>> Columns;
		Columns.SetNum(NX * NY);
		const double Spacing = SolidWalkStepM * 0.5;
		for (const FIntVector& T : Tris)
		{
			const FVector3d& A = Points[T.X];
			const FVector3d& B = Points[T.Y];
			const FVector3d& C = Points[T.Z];
			const double Longest = FMath::Max3(FVector3d::Dist(A, B), FVector3d::Dist(B, C), FVector3d::Dist(C, A));
			const int32 N = FMath::Clamp(FMath::CeilToInt32(Longest / Spacing), 1, 2000);
			for (int32 I = 0; I <= N; ++I)
			{
				for (int32 J = 0; I + J <= N; ++J)
				{
					const double U = static_cast<double>(I) / N;
					const double V = static_cast<double>(J) / N;
					const FVector3d P = A + (B - A) * U + (C - A) * V;
					const int32 IX = FMath::FloorToInt32((P.X - X0) / SolidWalkStepM);
					const int32 IY = FMath::FloorToInt32((P.Y - Y0) / SolidWalkStepM);
					if (IX >= 0 && IY >= 0 && IX < NX && IY < NY)
					{
						Columns[IY * NX + IX].Add(static_cast<float>(P.Z));
					}
				}
			}
		}
		TArray<int32> FloorCm;
		TArray<uint8> Blocked;
		FloorCm.SetNumZeroed(NX * NY);
		Blocked.SetNumZeroed(NX * NY);
		for (int32 I = 0; I < NX * NY; ++I)
		{
			float Floor = 0.0f;
			for (const float Z : Columns[I])
			{
				if (Z <= SolidWalkFloorMaxM)
				{
					Floor = FMath::Max(Floor, Z);
				}
			}
			FloorCm[I] = FMath::RoundToInt32(Floor * 100.0f);
			for (const float Z : Columns[I])
			{
				if (Z > Floor + colony::kSolidStepOverM && Z < Floor + colony::kSolidHeadroomM)
				{
					Blocked[I] = 1;
					break;
				}
			}
		}
		FloorJson = FString::Printf(TEXT("{\"at\": [%s, %s], \"step\": %s, \"size\": [%d, %d], \"cm\": ["), *SolidShapesNumber(X0), *SolidShapesNumber(Y0),
			*SolidShapesNumber(SolidWalkStepM), NX, NY);
		for (int32 I = 0; I < NX * NY; ++I)
		{
			FloorJson += FString::Printf(TEXT("%s%d"), I ? TEXT(", ") : TEXT(""), FloorCm[I]);
		}
		FloorJson += TEXT("]}");
		// Blocked squares as boxes: runs along each row, stacked while the next row has the same run.
		TArray<uint8> Used;
		Used.SetNumZeroed(NX * NY);
		const double ZLow = colony::kSolidStepOverM + 0.01;
		const double ZHigh = colony::kSolidHeadroomM - 0.01;
		for (int32 IY = 0; IY < NY; ++IY)
		{
			for (int32 IX = 0; IX < NX; ++IX)
			{
				if (!Blocked[IY * NX + IX] || Used[IY * NX + IX])
				{
					continue;
				}
				int32 EX = IX;
				while (EX + 1 < NX && Blocked[IY * NX + EX + 1] && !Used[IY * NX + EX + 1])
				{
					++EX;
				}
				int32 EY = IY;
				for (bool bGrow = true; bGrow && EY + 1 < NY;)
				{
					for (int32 X = IX; X <= EX; ++X)
					{
						if (!Blocked[(EY + 1) * NX + X] || Used[(EY + 1) * NX + X])
						{
							bGrow = false;
							break;
						}
					}
					EY += bGrow ? 1 : 0;
				}
				for (int32 Y = IY; Y <= EY; ++Y)
				{
					for (int32 X = IX; X <= EX; ++X)
					{
						Used[Y * NX + X] = 1;
					}
				}
				const double BX0 = X0 + IX * SolidWalkStepM;
				const double BY0 = Y0 + IY * SolidWalkStepM;
				const double BX1 = X0 + (EX + 1) * SolidWalkStepM;
				const double BY1 = Y0 + (EY + 1) * SolidWalkStepM;
				TArray<FVector3d> Box;
				for (const double Z : {ZLow, ZHigh})
				{
					Box.Add(FVector3d(BX0, BY0, Z));
					Box.Add(FVector3d(BX1, BY0, Z));
					Box.Add(FVector3d(BX1, BY1, Z));
					Box.Add(FVector3d(BX0, BY1, Z));
				}
				Boxes.Add(MoveTemp(Box));
			}
		}
	}
}

USolidShapesCommandlet::USolidShapesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USolidShapesCommandlet::Main(const FString& Params)
{
	const bool bCollision = Params.Contains(TEXT("-Collision"));
	const bool bForce = Params.Contains(TEXT("-Force"));
	const bool bCheck = Params.Contains(TEXT("-Check"));
	FString OutFile;
	FParse::Value(*Params, TEXT("Out="), OutFile);
	FString Only;
	FParse::Value(*Params, TEXT("Only="), Only, /*bShouldStopOnSeparator=*/ false);
	TArray<FString> OnlyNames;
	Only.ParseIntoArray(OnlyNames, TEXT(","));
	if (!bCollision && OutFile.IsEmpty() && !bCheck)
	{
		UE_LOG(LogSolidShapes, Error, TEXT("Nothing to do: give -Collision, -Out=<file> and/or -Check"));
		return 1;
	}

	const FString DataRoot = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("data")));
	colony::DefDatabase Defs;
	std::vector<std::string> Errors;
	if (!colony::DefDatabase::loadDirectory(TCHAR_TO_UTF8(*DataRoot), Defs, Errors))
	{
		for (const std::string& Error : Errors)
		{
			UE_LOG(LogSolidShapes, Error, TEXT("%s"), UTF8_TO_TCHAR(Error.c_str()));
		}
		return 1;
	}

	// The shapes in Git (data/defs/Solids/Solids.json) and the ones measured here since (data/local/Solids/Solids.json, used by
	// the sim while its .base names the Git file as it is: DefDatabase::loadDirectory). A shape is current when its recorded
	// hash is the model's hash now: the model's content, not its name or file date (sneed 2026-12-15: a model replaced under
	// the same name kept its old shape).
	const FString RepoFile = FPaths::Combine(DataRoot, TEXT("defs"), TEXT("Solids"), TEXT("Solids.json"));
	const FString LocalFile = FPaths::Combine(DataRoot, TEXT("local"), TEXT("Solids"), TEXT("Solids.json"));
	const FString LocalBase = LocalFile + TEXT(".base");
	const FString RepoStamp = SolidFileStamp(RepoFile);
	TArray<FString> RepoOrder;
	TMap<FString, FSolidEntry> Repo;
	SolidShapesReadFile(RepoFile, RepoOrder, Repo);
	TArray<FString> LocalOrder;
	TMap<FString, FSolidEntry> Local;
	{
		FString Base;
		if (FFileHelper::LoadFileToString(Base, *LocalBase) && Base.TrimStartAndEnd() == RepoStamp)
		{
			SolidShapesReadFile(LocalFile, LocalOrder, Local);
		}
	}
	TArray<FString> OutOrder;
	TMap<FString, FSolidEntry> Out;
	if (!OutFile.IsEmpty())
	{
		SolidShapesReadFile(OutFile, OutOrder, Out);
	}

	// Collision already in each model, by mesh path: the hash it was made from (game/Saved/SolidShapes/Measured.txt).
	const FString MeasuredFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SolidShapes"), TEXT("Measured.txt"));
	TMap<FString, FString> Measured;
	{
		TArray<FString> MeasuredLines;
		FFileHelper::LoadFileToStringArray(MeasuredLines, *MeasuredFile);
		for (const FString& MeasuredLine : MeasuredLines)
		{
			FString Path, Hash;
			if (MeasuredLine.Split(TEXT("|"), &Path, &Hash))
			{
				Measured.Add(Path, Hash);
			}
		}
	}

	TArray<FString> Report;
	TArray<FString> Stale;
	TMap<FString, FString> NowHash;
	int32 Current = 0;
	int32 Done = 0;
	int32 Failed = 0;
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		const FString Name = UTF8_TO_TCHAR(Def.defName().c_str());
		if (!SolidShapesWanted(Def) || (OnlyNames.Num() > 0 && !OnlyNames.Contains(Name)))
		{
			continue;
		}
		const std::string MeshPath = Def.text("visual.mesh");
		const FString MeshKey = UTF8_TO_TCHAR(MeshPath.c_str());
		// A machine (docs/design/solids.md "Machines"): measured whole as AircraftSubsystem draws it, in its actor's frame
		// (metres forward, left, up), which the sim turns as the machine stands.
		const bool bMachine = Def.has("aircraft");
		TArray<UStaticMesh*> MachineMeshes;
		double MachineYaw = 0.0;
		double MachineLiftCm = 0.0;
		if (bMachine && !SolidShapesMachine(Name, MachineMeshes, MachineYaw, MachineLiftCm))
		{
			UE_LOG(LogSolidShapes, Warning, TEXT("%s: no entry in assets/aircraft.json (the sim uses its hit spheres)"), *Name);
			Report.Add(FString::Printf(TEXT("%s\tno machine entry"), *Name));
			++Failed;
			continue;
		}
		UStaticMesh* Mesh = bMachine ? nullptr : LoadObject<UStaticMesh>(nullptr, *MeshKey);

		// The whole model as the game shows it standing: its mesh, and its moving parts where their held clips leave them.
		FSolidHash Hash;
		Hash.Text(SolidShapesVersion);
		const double Scale = bMachine ? 1.0 : FMath::Clamp(Def.number("visual.scale", 1.0), 0.1, 10.0);
		const FVector3d At = bMachine ? FVector3d(0.0, 0.0, MachineLiftCm)
			: FVector3d(Def.numberAt("visual.meshAt", 0, 0.0) * 100.0, Def.numberAt("visual.meshAt", 1, 0.0) * 100.0, Def.numberAt("visual.meshAt", 2, 0.0) * 100.0);
		const double Yaw = bMachine ? MachineYaw : Def.number("visual.meshYaw", 0.0);
		const bool bWalk = !bMachine && Def.has("walkOn");
		const double FootX = FMath::Max(1.0, Def.numberAt("size", 0, 1.0));
		const double FootY = FMath::Max(1.0, Def.numberAt("size", 1, 1.0));
		Hash.Number(Scale);
		Hash.Number(At.X);
		Hash.Number(At.Y);
		Hash.Number(At.Z);
		Hash.Number(Yaw);
		Hash.Number(bWalk ? FootX : 0.0);
		Hash.Number(bWalk ? FootY : 0.0);
		UE::Geometry::FDynamicMesh3 Source;
		bool bAdded = false;
		if (bMachine)
		{
			for (UStaticMesh* Piece : MachineMeshes)
			{
				bAdded = SolidShapesAddMesh(Piece, FTransform::Identity, Source, Hash) || bAdded;
			}
		}
		else
		{
			bAdded = SolidShapesAddMesh(Mesh, FTransform::Identity, Source, Hash);
		}
		if (!bAdded)
		{
			UE_LOG(LogSolidShapes, Warning, TEXT("%s: no mesh at %s (the sim uses its visual parts or footprint box)"), *Name, *MeshKey);
			Report.Add(FString::Printf(TEXT("%s\tno model\t%s"), *Name, *MeshKey));
			++Failed;
			continue;
		}
		const size_t PartCount = Def.count("visual.moving.parts");
		if (PartCount > 0)
		{
			TArray<FString> HeldClips;
			for (size_t R = 0; R < Def.count("visual.moving.play"); ++R)
			{
				const std::string Base = "visual.moving.play." + std::to_string(R);
				if (Def.flag((Base + ".hold").c_str()) && !Def.flag((Base + ".loop").c_str()))
				{
					HeldClips.Add(UTF8_TO_TCHAR(Def.text((Base + ".clip").c_str()).c_str()));
				}
			}
			TSharedPtr<FJsonObject> Set;
			FString SetText;
			const FString SetFile = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Rim3D/Generated/PropAnims"),
				FString(UTF8_TO_TCHAR(Def.text("visual.moving.anims").c_str())) + TEXT(".json"));
			if (FFileHelper::LoadFileToString(SetText, *SetFile))
			{
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SetText), Set);
			}
			for (size_t P = 0; P < PartCount; ++P)
			{
				const std::string Base = "visual.moving.parts." + std::to_string(P);
				const FString Part = UTF8_TO_TCHAR(Def.text((Base + ".part").c_str()).c_str());
				UStaticMesh* PartMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Def.text((Base + ".mesh").c_str()).c_str()));
				const FTransform Pose = SolidShapesHeldPose(Set, HeldClips, Part);
				Hash.Text(Part);
				for (const double V : {Pose.GetLocation().X, Pose.GetLocation().Y, Pose.GetLocation().Z, Pose.GetRotation().X, Pose.GetRotation().Y,
						 Pose.GetRotation().Z, Pose.GetRotation().W})
				{
					Hash.Number(V);
				}
				if (!SolidShapesAddMesh(PartMesh, Pose, Source, Hash))
				{
					UE_LOG(LogSolidShapes, Warning, TEXT("%s: moving part %s has no mesh"), *Name, *Part);
				}
			}
		}
		const FString HashNow = Hash.Hex();
		NowHash.Add(Name, HashNow);

		const FSolidEntry* InRepo = Repo.Find(Name);
		const FSolidEntry* InLocal = Local.Find(Name);
		const bool bRepoCurrent = InRepo && InRepo->Hash == HashNow;
		const bool bLocalCurrent = InLocal && InLocal->Hash == HashNow;
		const FSolidEntry* InOut = Out.Find(Name);
		const bool bNeedShape = bForce || (!OutFile.IsEmpty() ? !(InOut && InOut->Hash == HashNow) : (bCollision && !bRepoCurrent && !bLocalCurrent));
		const bool bNeedCollision = !bMachine && bCollision && (bForce || Measured.FindRef(MeshKey) != HashNow);
		if (!bRepoCurrent)
		{
			Stale.Add(Name);
		}
		if (!bNeedShape && !bNeedCollision)
		{
			++Current;
			Report.Add(FString::Printf(TEXT("%s\t%s\t%s"), *Name, bRepoCurrent ? TEXT("current") : bLocalCurrent ? TEXT("current here (measured on this PC)") : TEXT("STALE"), *HashNow));
			continue;
		}

		UE::Geometry::FConvexDecomposition3 Decomposition(Source, /*bMergeEdges=*/ true);
		Decomposition.Compute(SolidShapesHulls, SolidShapesExtraSplits, SolidShapesErrorCm, SolidShapesMinThicknessCm, SolidShapesMaxHulls);
		TArray<TArray<FVector3d>> Hulls;
		for (int32 H = 0; H < Decomposition.NumHulls(); ++H)
		{
			TArray<FVector3d> Points;
			const TArray<FVector3d> All = Decomposition.GetVertices<double>(H);
			// GetVertices leaves unused slots at zero; only the hull's own corners count (those on its triangles).
			TSet<int32> Used;
			for (const UE::Geometry::FIndex3i& Tri : Decomposition.GetTriangles(H))
			{
				Used.Add(Tri.A);
				Used.Add(Tri.B);
				Used.Add(Tri.C);
			}
			TArray<int32> UsedSorted = Used.Array();
			UsedSorted.Sort();
			for (const int32 V : UsedSorted)
			{
				if (All.IsValidIndex(V))
				{
					Points.Add(All[V]);
				}
			}
			if (Points.Num() >= 4)
			{
				Hulls.Add(MoveTemp(Points));
			}
		}
		if (Hulls.Num() == 0)
		{
			UE_LOG(LogSolidShapes, Warning, TEXT("%s: the decomposition gave no pieces"), *Name);
			Report.Add(FString::Printf(TEXT("%s\tFAILED (no pieces)\t%s"), *Name, *HashNow));
			++Failed;
			continue;
		}

		if (bNeedCollision && Mesh)
		{
			UBodySetup* Body = Mesh->GetBodySetup();
			if (!Body)
			{
				Mesh->CreateBodySetup();
				Body = Mesh->GetBodySetup();
			}
			if (Body)
			{
				Body->Modify();
				Body->RemoveSimpleCollision();
				for (const TArray<FVector3d>& Points : Hulls)
				{
					FKConvexElem Elem;
					for (const FVector3d& P : Points)
					{
						Elem.VertexData.Add(FVector(P));
					}
					Elem.UpdateElemBox();
					Body->AggGeom.ConvexElems.Add(Elem);
				}
				Body->CollisionTraceFlag = CTF_UseDefault;
				Body->InvalidatePhysicsData();
				Body->CreatePhysicsMeshes();
				Mesh->MarkPackageDirty();
				if (!SolidShapesSave(Mesh))
				{
					++Failed;
				}
				else
				{
					Measured.Add(MeshKey, HashNow);
				}
			}
		}

		if (bNeedShape)
		{
			// Into the def's frame as BuildingSubsystem draws the model: the model's own turn and offset (visual.meshYaw,
			// visual.meshAt), then its scale, centimetres to metres. Facing north is Unreal's yaw 0: +X east (sim x), +Y north (sim y).
			const FRotator3d Turn(0.0, Yaw, 0.0);
			const auto ToDef = [&](const FVector3d& P) { return (Turn.RotateVector(P) + At) * Scale / 100.0; };
			FString Line = FString::Printf(TEXT("{\"defName\": \"%s\", \"source\": \"%s\", \"hash\": \"%s\", "), *Name, bWalk ? TEXT("walk") : TEXT("mesh"), *HashNow);
			TArray<TArray<FVector3d>> DefHulls;
			if (bWalk)
			{
				// A walk-in model (a pod with its ramp down): what is in the way and what is floor, measured square by square.
				TArray<FVector3d> Points;
				Points.Reserve(Source.MaxVertexID());
				TMap<int32, int32> Remap;
				for (const int32 V : Source.VertexIndicesItr())
				{
					Remap.Add(V, Points.Add(ToDef(Source.GetVertex(V))));
				}
				TArray<FIntVector> Tris;
				for (const int32 T : Source.TriangleIndicesItr())
				{
					const UE::Geometry::FIndex3i Tri = Source.GetTriangle(T);
					Tris.Add(FIntVector(Remap[Tri.A], Remap[Tri.B], Remap[Tri.C]));
				}
				FString FloorJson;
				SolidShapesWalk(Points, Tris, FootX, FootY, FloorJson, DefHulls);
				Line += TEXT("\"floor\": ") + FloorJson + TEXT(", ");
			}
			else
			{
				for (const TArray<FVector3d>& Hull : Hulls)
				{
					TArray<FVector3d> Corners;
					for (const FVector3d& P : SolidShapesSpread(Hull, SolidShapesMaxCorners))
					{
						Corners.Add(ToDef(P));
					}
					DefHulls.Add(MoveTemp(Corners));
				}
			}
			Line += TEXT("\"hulls\": [");
			for (int32 H = 0; H < DefHulls.Num(); ++H)
			{
				Line += H ? TEXT(", [") : TEXT("[");
				for (int32 C = 0; C < DefHulls[H].Num(); ++C)
				{
					const FVector3d& P = DefHulls[H][C];
					Line += FString::Printf(TEXT("%s%s, %s, %s"), C ? TEXT(", ") : TEXT(""), *SolidShapesNumber(P.X), *SolidShapesNumber(P.Y), *SolidShapesNumber(P.Z));
				}
				Line += TEXT("]");
			}
			Line += TEXT("]}");
			FSolidEntry Entry;
			Entry.Line = Line;
			Entry.Hash = HashNow;
			if (!OutFile.IsEmpty())
			{
				OutOrder.AddUnique(Name);
				Out.Add(Name, Entry);
			}
			else
			{
				LocalOrder.AddUnique(Name);
				Local.Add(Name, Entry);
			}
		}
		UE_LOG(LogSolidShapes, Display, TEXT("%s: %d pieces (%s)"), *Name, Hulls.Num(), *HashNow);
		Report.Add(FString::Printf(TEXT("%s\tmeasured now\t%s"), *Name, *HashNow));
		++Done;
	}

	if (!OutFile.IsEmpty())
	{
		// Defs gone from the game, or that have no shape (doors, stairs, traps), leave the file (check_defs.py fails on them).
		TArray<FString> Keep;
		for (const FString& Name : OutOrder)
		{
			const colony::Def* Kept = Defs.find("Things", TCHAR_TO_UTF8(*Name));
			if (Kept != nullptr && SolidShapesWanted(*Kept))
			{
				Keep.Add(Name);
			}
		}
		if (!SolidShapesWriteFile(OutFile, Keep, Out))
		{
			UE_LOG(LogSolidShapes, Error, TEXT("Cannot write %s"), *OutFile);
			return 1;
		}
		UE_LOG(LogSolidShapes, Display, TEXT("Wrote %d defs to %s"), Keep.Num(), *OutFile);
	}
	else if (bCollision && OnlyNames.Num() == 0)
	{
		// This PC's shapes: Git's file with every entry whose model changed here since replaced by its measuring (and kept only
		// while it still matches the model). None differ: the local file goes, and Git's is used as it is.
		TMap<FString, FSolidEntry> Merged = Repo;
		TArray<FString> MergedOrder = RepoOrder;
		int32 Differ = 0;
		for (const FString& Name : LocalOrder)
		{
			const FSolidEntry* Mine = Local.Find(Name);
			const FString* HashNow = NowHash.Find(Name);
			const FSolidEntry* InRepo = Repo.Find(Name);
			if (Mine && HashNow && Mine->Hash == *HashNow && !(InRepo && InRepo->Hash == *HashNow))
			{
				Merged.Add(Name, *Mine);
				MergedOrder.AddUnique(Name);
				++Differ;
			}
		}
		if (Differ == 0)
		{
			IFileManager::Get().Delete(*LocalFile, false, true, true);
			IFileManager::Get().Delete(*LocalBase, false, true, true);
		}
		else if (!SolidShapesWriteFile(LocalFile, MergedOrder, Merged) || !FFileHelper::SaveStringToFile(RepoStamp, *LocalBase))
		{
			UE_LOG(LogSolidShapes, Error, TEXT("Cannot write %s"), *LocalFile);
			return 1;
		}
		UE_LOG(LogSolidShapes, Display, TEXT("%d shapes measured on this PC stand in for Git's (%s)"), Differ, *LocalFile);
	}
	if (bCollision)
	{
		TArray<FString> Keys;
		Measured.GetKeys(Keys);
		Keys.Sort();
		TArray<FString> Lines;
		for (const FString& Key : Keys)
		{
			Lines.Add(Key + TEXT("|") + Measured[Key]);
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(MeasuredFile), true);
		FFileHelper::SaveStringArrayToFile(Lines, *MeasuredFile);
	}
	Report.Sort();
	FFileHelper::SaveStringArrayToFile(Report, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SolidShapes"), TEXT("Report.txt")));
	UE_LOG(LogSolidShapes, Display, TEXT("SolidShapes: %d measured, %d current, %d without a model; %d not current in Git"), Done, Current, Failed, Stale.Num());
	if (bCheck && Stale.Num() > 0)
	{
		// -Check: every model's shape in Git must be the model as it is now (a PC test before a merge).
		UE_LOG(LogSolidShapes, Error, TEXT("Solids.json is not current for: %s"), *FString::Join(Stale, TEXT(", ")));
		return 3;
	}
	return 0;
}
