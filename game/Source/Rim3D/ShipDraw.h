#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonValue.h"

#include "ColonySim/ShipGuns.h"

/** What the big ships' drawing shares (the imperial cruiser, the colony's starship): out of the models' frame into Unreal's. */
namespace ShipDraw
{
	/**
	 * From the ship's frame (metres, right-handed) into Unreal's (centimetres, left-handed): x changes sign, on the way in and on
	 * the way out. A piece that is its own mirror image cannot be a turn alone: bMirror says so, and its component carries the flip.
	 */
	inline FTransform Transform(const colony::ShipFrame& From, bool& bMirror)
	{
		FVector Axes[3];
		for (int32 Column = 0; Column < 3; ++Column)
		{
			const double Sign = Column == 0 ? -1.0 : 1.0;
			Axes[Column] = FVector(-Sign * From.turn[0][Column], Sign * From.turn[1][Column], Sign * From.turn[2][Column]);
		}
		FVector At(-From.at.x * 100.0, From.at.y * 100.0, From.at.z * 100.0);
		bMirror = FVector::DotProduct(FVector::CrossProduct(Axes[0], Axes[1]), Axes[2]) < 0.0;
		if (bMirror)
		{
			for (FVector& Axis : Axes)
			{
				Axis.X = -Axis.X;
			}
			At.X = -At.X;
		}
		return FTransform(FMatrix(Axes[0], Axes[1], Axes[2], At));
	}

	/** A place of the models' frame as one transform that a component can carry: a mirrored piece gets the flip on its own x. */
	inline FTransform Place(const colony::ShipFrame& From)
	{
		bool bMirror = false;
		const FTransform At = Transform(From, bMirror);
		if (!bMirror)
		{
			return At;
		}
		const FMatrix Flip = FScaleMatrix(FVector(-1.0, 1.0, 1.0));
		FTransform Out(Flip * At.ToMatrixWithScale() * Flip);
		const FVector Size = Out.GetScale3D();
		Out.SetScale3D(FVector(-Size.X, Size.Y, Size.Z));
		return Out;
	}

	inline FVector Local(const colony::ShipPoint& P)
	{
		return FVector(-P.x * 100.0, P.y * 100.0, P.z * 100.0);
	}

	inline FVector Way(const colony::ShipPoint& P)
	{
		return FVector(-P.x, P.y, P.z);
	}

	/** Three numbers of a json list. */
	inline colony::ShipPoint Point(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		return List.Num() < 3 ? colony::ShipPoint{} : colony::ShipPoint{List[0]->AsNumber(), List[1]->AsNumber(), List[2]->AsNumber()};
	}

	/** A 3 x 4 matrix, row by row. */
	inline colony::ShipFrame Frame(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		colony::ShipFrame Out;
		if (List.Num() == 12)
		{
			for (int32 Row = 0; Row < 3; ++Row)
			{
				for (int32 Column = 0; Column < 3; ++Column)
				{
					Out.turn[Row][Column] = List[Row * 4 + Column]->AsNumber();
				}
			}
			Out.at = {List[3]->AsNumber(), List[7]->AsNumber(), List[11]->AsNumber()};
		}
		return Out;
	}

	/** A card that starts at At (cm), runs LengthM along Axis and turns its face to the eye. */
	inline FTransform Card(const FVector& At, const FVector& Axis, const FVector& Eye, double WidthM, double LengthM)
	{
		FVector Side = FVector::CrossProduct(Axis, Eye - (At + Axis * LengthM * 25.0)).GetSafeNormal();
		if (Side.IsNearlyZero())
		{
			Side = FVector::CrossProduct(Axis, FVector::UpVector).GetSafeNormal();
		}
		return FTransform(FMatrix(Side, Axis, FVector::CrossProduct(Side, Axis), At).ToQuat(), At, FVector(WidthM, LengthM, 1.0));
	}
}
