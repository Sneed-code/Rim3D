#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DistrictSubsystem.generated.h"

namespace colony::district
{
struct Instance;
struct Links;
struct Output;
struct Vec2;
}

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPointLightComponent;
class UStaticMesh;
class USceneComponent;

/** What a drawn district holds (smoke test `district`). */
struct FDistrictStats
{
	int32 Kinds = 0;
	int32 Instances = 0;
	int32 Cables = 0;
	int32 People = 0;
	int32 Lamps = 0;
	int32 LitLamps = 0;
	TArray<FString> Missing;
	double RulesMs = 0.0;
	double DrawMs = 0.0;
	/** The concept picture's own viewpoint on the ringway commons, in world cm. */
	bool bHasCommons = false;
	FVector Eye = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
};

/** One seated spectator of the stadium's stands, an instance of a cheap model (ArenaShowSubsystem puts a real pawn there close by). */
struct FDistrictSeat
{
	TWeakObjectPtr<UInstancedStaticMeshComponent> Fans;
	int32 Index = 0;
	/** Which of the twelve figures (VN_Fan0 .. VN_Fan11). */
	int32 Figure = 0;
	FTransform Local;  // in the component's space
	FVector At = FVector::ZeroVector;  // world cm, the ground under the seat
	float Yaw = 0.0f;  // world degrees, where the spectator looks
};

/**
 * Draws a city district (docs/design/city-district-rules.md): the sim's rules (ColonySim/CityDistrict.h) place the kit's
 * pieces on a scene file of the city generator (data/city/scenes/<Name>.json), this puts them in the world as instanced
 * meshes made by the DistrictArt commandlet, with real lamps only near the camera. The graphics setting (0 low .. 3 ultra)
 * says how much filling there is, how far each piece is seen and how many lamps are real.
 *
 * On the big city's tile (colony::CityGround, reached by developer travel) it draws itself over that map's ground while the
 * map is viewed; Debug > City district shows a scene anywhere, to look at.
 */
UCLASS()
class RIM3D_API UDistrictSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Builds the scene with its focus at Origin (world cm). Quality 0..3; whatever was drawn before goes first. */
	bool Show(const FString& Scene, const FVector& Origin, int32 Quality, double Reach = 0.0, const colony::district::Links* Links = nullptr);
	void Hide();
	const FDistrictStats& GetStats() const { return Stats; }
	/** The stadium's spectators, its lamp screens (world boxes) and their material; a new Generation says they were made anew. */
	const TArray<FDistrictSeat>& GetSeats() const { return Seats; }
	const TArray<FBox>& GetScreens() const { return Screens; }
	UMaterialInstanceDynamic* GetScreenMaterial() const { return ScreenMaterial; }
	int32 GetGeneration() const { return Generation; }
	/** Every lamp, sign and lit room of the city follows the sun. The railway's do too (RailwaySubsystem), also where no city is drawn. */
	void TurnLampsWithSun();
	/** 0 by day .. 1 after dark, as last turned. */
	float GetNight() const { return Night; }

	/** What is drawn of the pieces of one name ("DX_Wall@3"), in the order they were placed; null when there are none. For UCityBreakView. */
	struct FKind
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Drawn;
		TArray<FVector3f> At;  // their places under the stage, centimetres
	};
	const FKind* FindKind(const FString& Name) const { return Kinds.Find(Name); }
	/** A new, empty lot of pieces of this name under `Under`; with bBroken they take bites. Null when its model is not there. */
	UInstancedStaticMeshComponent* AddEmpty(const FString& Name, USceneComponent* Under, bool bBroken);
	FTransform PlaceOf(const colony::district::Instance& I) const;
	AActor* GetStage() const { return Stage; }
	/** Lamps within RadiusCm of this place (under the stage) go out, and the cables that hang there are gone. */
	void PutOut(const FVector& At, double RadiusCm);
	/** One more lamp that burns indoors, by day too, at this place (under the stage). */
	void Light(const FVector& At, float Watts, float Kelvin);
	/** Draws the viewed map's city afresh. */
	void Redraw() { CityTile = -1; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	/** Whether what is seen of the districts on the tiles beside this one is drawn too (docs/design/city-seams.md). */
	virtual bool WantsBeyond() const { return true; }

private:
	struct FLamp
	{
		FVector At = FVector::ZeroVector;
		float Kelvin = 2700.0f;
		float Lumens = 800.0f;
		FLinearColor Colour = FLinearColor::White;  // a neon sign's; everything else has its temperature
		int32 Beyond = -1;  // in Beyonds, when it stands on a neighbour's tile
		bool bIndoors = false;  // burns by day too: no sun gets to the back of a shop
	};
	/** What this district shows of the one on a tile beside it: a backdrop, away as soon as that tile's own map is drawn. */
	struct FBeyond
	{
		int32 Tile = -1;
		TWeakObjectPtr<USceneComponent> Root;
		bool bShown = true;
	};

	/** Puts one Output into the world, its pieces under `Under`; Beyond as in FLamp. */
	void Draw(const colony::district::Output& Out, const colony::district::Vec2& Focus, const FVector& Origin, int32 Quality, USceneComponent* Under, int32 Beyond);
	/** Hides the backdrops of tiles whose own drawing stands there. */
	void FollowBeyonds();
	UInstancedStaticMeshComponent* AddKind(USceneComponent* Under, UStaticMesh* Mesh, float CullCm, bool bShadow, const TArray<FTransform>& Where, const TArray<float>& Data);
	void Dress(UInstancedStaticMeshComponent* Component, const FString& Finish, float GroundZ, bool bBroken);
	UMaterialInterface* Grounded(UMaterialInterface* Material, float GroundZ);
	/** Shows the viewed map's city, and takes it away when another map is viewed. */
	void FollowMap();

	UPROPERTY()
	TObjectPtr<AActor> Stage;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY()
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> OnGround;

	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> NightCollection;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ScreenMaterial;

	struct FCable
	{
		FVector A = FVector::ZeroVector;
		FVector B = FVector::ZeroVector;
		int32 First = 0;
		int32 Num = 0;
	};
	TMap<FString, FKind> Kinds;
	TArray<FCable> Cables;
	TWeakObjectPtr<UInstancedStaticMeshComponent> CableParts;
	FVector2D DrawnFocus = FVector2D::ZeroVector;
	FVector DrawnOrigin = FVector::ZeroVector;
	TArray<FLamp> Lamps;
	TArray<FBeyond> Beyonds;
	TArray<FDistrictSeat> Seats;
	TArray<FBox> Screens;
	int32 Generation = 0;
	int32 BuiltGeneration = -1;  // USimSubsystem::GetSimGeneration of what is drawn
	/** 0 by day .. 1 after dark. */
	float Night = 1.0f;
	FDistrictStats Stats;
	float SinceLamps = 1.0f;
	/** The city drawn over a map: its tile (-1: none, or a scene shown by hand) and setting. */
	int32 CityTile = -1;
	int32 CityQuality = -1;
};
