#include "SolidShapesCommandlet.h"

#include "ColonySim/Defs.h"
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

	/** A model's package file as last measured: its size and time, so a reimported model is measured again. */
	FString SolidShapesStamp(UStaticMesh* Mesh)
	{
		const FString File = FPackageName::LongPackageNameToFilename(Mesh->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		return FString::Printf(TEXT("%lld@%s"), IFileManager::Get().FileSize(*File), *IFileManager::Get().GetTimeStamp(*File).ToString());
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

	/** The model's triangles as one mesh for the decomposition (centimetres, the mesh's own frame). */
	bool SolidShapesReadMesh(UStaticMesh* Mesh, UE::Geometry::FDynamicMesh3& Out)
	{
		const FMeshDescription* Description = Mesh->GetMeshDescription(0);
		if (!Description || Description->Triangles().Num() == 0)
		{
			return false;
		}
		FStaticMeshConstAttributes Attributes(*Description);
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TMap<FVertexID, int32> Index;
		for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
		{
			Index.Add(Vertex, Out.AppendVertex(FVector3d(Positions[Vertex])));
		}
		for (const FTriangleID Triangle : Description->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexID> Corners = Description->GetTriangleVertices(Triangle);
			const int32 A = Index[Corners[0]];
			const int32 B = Index[Corners[1]];
			const int32 C = Index[Corners[2]];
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
	FString OutFile;
	FParse::Value(*Params, TEXT("Out="), OutFile);
	FString Only;
	FParse::Value(*Params, TEXT("Only="), Only, /*bShouldStopOnSeparator=*/ false);
	TArray<FString> OnlyNames;
	Only.ParseIntoArray(OnlyNames, TEXT(","));
	if (!bCollision && OutFile.IsEmpty())
	{
		UE_LOG(LogSolidShapes, Error, TEXT("Nothing to do: give -Collision and/or -Out=<file>"));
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

	// The entries already in the file, kept for every def not done this time (by name, in the file's order).
	TArray<FString> Order;
	TMap<FString, FString> Lines;
	if (!OutFile.IsEmpty())
	{
		FString Old;
		TArray<TSharedPtr<FJsonValue>> OldDefs;
		if (FFileHelper::LoadFileToString(Old, *OutFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Old), OldDefs))
		{
			for (const TSharedPtr<FJsonValue>& Value : OldDefs)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				FString Name;
				if (Value->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("defName"), Name))
				{
					FString Line;
					const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Line);
					FJsonSerializer::Serialize(Object->ToSharedRef(), Writer);
					Order.AddUnique(Name);
					Lines.Add(Name, Line);
				}
			}
		}
	}

	// Models given collision before and unchanged since (game/Saved/SolidShapes/Measured.txt: mesh path, then its package's
	// stamp after saving): the art step runs on every defs change, and only new or reimported models take the time.
	const FString MeasuredFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SolidShapes"), TEXT("Measured.txt"));
	TMap<FString, FString> Measured;
	{
		TArray<FString> MeasuredLines;
		FFileHelper::LoadFileToStringArray(MeasuredLines, *MeasuredFile);
		for (const FString& MeasuredLine : MeasuredLines)
		{
			FString Path, Stamp;
			if (MeasuredLine.Split(TEXT("|"), &Path, &Stamp))
			{
				Measured.Add(Path, Stamp);
			}
		}
	}
	const bool bSkipMeasured = bCollision && OutFile.IsEmpty() && OnlyNames.Num() == 0 && !bForce;
	int32 Skipped = 0;
	int32 Done = 0;
	int32 Failed = 0;
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		const FString Name = UTF8_TO_TCHAR(Def.defName().c_str());
		const std::string MeshPath = Def.text("visual.mesh");
		if (Def.text("category") != "Building" || MeshPath.empty() || (OnlyNames.Num() > 0 && !OnlyNames.Contains(Name)))
		{
			continue;
		}
		// A door's leaf swings or slides (its frame is the wall's); a building drawn by another system has no model of its own here.
		if (Def.text("thingClass") == "Building_Door" || !Def.text("visual.drawnBy").empty())
		{
			continue;
		}
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(MeshPath.c_str()));
		const FString MeshKey = UTF8_TO_TCHAR(MeshPath.c_str());
		if (bSkipMeasured && Mesh && Measured.FindRef(MeshKey) == SolidShapesStamp(Mesh))
		{
			++Skipped;
			continue;
		}
		UE::Geometry::FDynamicMesh3 Source;
		if (!Mesh || !SolidShapesReadMesh(Mesh, Source))
		{
			UE_LOG(LogSolidShapes, Warning, TEXT("%s: no mesh at %s (the sim falls back to its visual parts or footprint)"), *Name, UTF8_TO_TCHAR(MeshPath.c_str()));
			++Failed;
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
			++Failed;
			continue;
		}

		if (bCollision)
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
					Measured.Add(MeshKey, SolidShapesStamp(Mesh));
				}
			}
		}

		if (!OutFile.IsEmpty())
		{
			// Into the def's frame as BuildingSubsystem draws the model: scale, then the model's own turn and offset (visual.meshYaw,
			// visual.meshAt), centimetres to metres. Facing north is Unreal's yaw 0: +X east (sim x), +Y north (sim y).
			const double Scale = FMath::Clamp(Def.number("visual.scale", 1.0), 0.1, 10.0);
			const FVector3d At(Def.numberAt("visual.meshAt", 0, 0.0) * 100.0, Def.numberAt("visual.meshAt", 1, 0.0) * 100.0, Def.numberAt("visual.meshAt", 2, 0.0) * 100.0);
			const FRotator3d Yaw(0.0, Def.number("visual.meshYaw", 0.0), 0.0);
			FString Line = FString::Printf(TEXT("{\"defName\": \"%s\", \"source\": \"mesh\", \"hulls\": ["), *Name);
			for (int32 H = 0; H < Hulls.Num(); ++H)
			{
				Line += H ? TEXT(", [") : TEXT("[");
				const TArray<FVector3d> Corners = SolidShapesSpread(Hulls[H], SolidShapesMaxCorners);
				for (int32 C = 0; C < Corners.Num(); ++C)
				{
					const FVector3d P = (Yaw.RotateVector(Corners[C]) + At) * Scale / 100.0;
					Line += FString::Printf(TEXT("%s%s, %s, %s"), C ? TEXT(", ") : TEXT(""), *SolidShapesNumber(P.X), *SolidShapesNumber(P.Y), *SolidShapesNumber(P.Z));
				}
				Line += TEXT("]");
			}
			Line += TEXT("]}");
			Order.AddUnique(Name);
			Lines.Add(Name, Line);
		}
		UE_LOG(LogSolidShapes, Display, TEXT("%s: %d pieces"), *Name, Hulls.Num());
		++Done;
	}

	if (!OutFile.IsEmpty())
	{
		Order.Sort();
		FString Text = TEXT("[\n");
		for (int32 I = 0; I < Order.Num(); ++I)
		{
			Text += TEXT("  ") + Lines[Order[I]] + (I + 1 < Order.Num() ? TEXT(",\n") : TEXT("\n"));
		}
		Text += TEXT("]\n");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutFile), true);
		if (!FFileHelper::SaveStringToFile(Text, *OutFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogSolidShapes, Error, TEXT("Cannot write %s"), *OutFile);
			return 1;
		}
		UE_LOG(LogSolidShapes, Display, TEXT("Wrote %d defs to %s"), Order.Num(), *OutFile);
	}
	if (bCollision)
	{
		TArray<FString> Keys;
		Measured.GetKeys(Keys);
		Keys.Sort();
		TArray<FString> Out;
		for (const FString& Key : Keys)
		{
			Out.Add(Key + TEXT("|") + Measured[Key]);
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(MeasuredFile), true);
		FFileHelper::SaveStringArrayToFile(Out, *MeasuredFile);
	}
	UE_LOG(LogSolidShapes, Display, TEXT("SolidShapes: %d done, %d unchanged since measured, %d without a model"), Done, Skipped, Failed);
	return 0;
}
