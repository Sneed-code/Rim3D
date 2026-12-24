#pragma once

#include "CoreMinimal.h"
#include "ColonySim/Cloth.h"
#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothPiece.h"
#include "ColonySim/ClothWorn.h"
#include "ColonySim/ClothMarks.h"
#include "ColonySim/ClothText.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "Tasks/Task.h"

#include <vector>

#include "ClothSubsystem.generated.h"

class ASimPawnActor;
class UMaterialParameterCollection;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

/**
 * Loose cloth moves (docs/design/cloth.md), all cosmetic. Flags, banners, awnings, tarps, curtains and washing all follow one
 * rule (ColonySim/Cloth.h), whatever model they are on:
 *
 * - Every cloth plays the film of its way of hanging, in its material, by the wind passing it (MPC_Wind), still under a roof and
 *   heavier when wet. That costs nothing here.
 * - The few nearest the camera are simulated as they hang, pushed aside by people walking through. They ease in and out over
 *   the film, which is the same cloth at the same moment, so nothing shows. Worked out beside the game on other cores; the
 *   picture shows it a frame later.
 *
 * - Everything worn by the people nearest the camera moves the same way (ColonySim/ClothWorn.h): shirts and trousers sag, lag
 *   and wrinkle by what they are made of, coat tails, skirts and capes swing over the body as the no-clipping rule measured it
 *   (BodyTubes.h). What hangs still on somebody who stands still costs nothing. Further away clothes stay as the garment's bones have them.
 * - Shots, blows, blasts, rotors and vehicles going by reach all of it (Knock, Blast, Passing): whatever makes one says so once.
 * - What tore, burnt and wore each garment is drawn on it (ColonySim/ClothMarks.h, ClothDamage.hlsl), at any setting.
 *
 * Gfx.Cloth: 0 hangs still with its folds, 1 the films only, 2 (as it comes) also the near cloth. Without the assets of
 * -run=ClothArt nothing happens. Console: Cloth.Near and Cloth.WornNear (metres), Cloth.Slots, Cloth.WornMs, Cloth.Dump.
 */
UCLASS()
class RIM3D_API UClothSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** True once the films, the live picture and the list of models were found. */
	bool HasAssets() const { return bReady; }
	/** Cloths simulated now, and how long the last step of them all took (seconds, spread over the cores). */
	int32 GetLive() const { return LiveCount; }

	/** A blow or a bullet at a place (world, cm; cm/s): cloth within `RadiusCm` of it is knocked along. */
	void Knock(const FVector& At, const FVector& Velocity, float RadiusCm);
	/** A bullet's line (world, cm) and what it did: the cloth it struck, or went through on its way, snaps along it. */
	void Shot(const FVector& From, const FVector& To, const FVector& Direction, float Damage);
	/** A blast that throws what is within so many metres: the cloth about it is blown out, harder the nearer. */
	void Blast(const FVector& At, float RadiusM);
	/** Something big that goes by in this frame (call each frame while it moves): cloth is pushed out of its way and drawn along after
	 *  it. World, cm and cm/s; half its length and width, and its height. */
	void Passing(const FVector& Foot, const FVector& Velocity, float YawRadians, float HalfLength, float HalfWidth, float Height);
	/** Garments simulated now, how many of them hang still, and garments whose damage is drawn. */
	int32 GetWorn() const { return WornCount; }
	int32 GetAsleep() const { return AsleepCount; }
	int32 GetMarked() const { return MarkRows.Num(); }
	double GetLiveSeconds() const { return StepSeconds; }
	/** How far the point that moved most since the frame before did, metres: the smokes see by it that cloth moves. */
	float GetMostMoved() const { return MostMoved; }
	/** The material of a garment by how it tears (goreshape::TearKind); null: plate, or the rules were not found. */
	const colony::cloth::Fabric* GetFabricOf(int32 Tear) const;
	/** The models with cloth, for a check that hangs a few up. */
	TArray<FSoftObjectPath> GetModels() const;
	FString Describe() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FModel
	{
		TArray<colony::cloth::PieceFound> Pieces;
	};
	void Load();
	bool LoadModels();
	/** The components of models with cloth, looked up again now and then. */
	void FindComponents();
	/** The pieces near the camera, nearest first. */
	void Gather(const FVector& Eye, float Metres);
	float OpenAt(const FVector& Top, float Yaw) const;
	void GatherBodies(const FVector& Eye, float Metres);
	/** Takes what the last step made to the picture. */
	void Show();
	void Launch(float Seconds, int32 Slots);

	/** A garment in one body's shape: what of it can move, and what it takes to put its damage on it. */
	struct FDressed
	{
		std::vector<colony::cloth::WornShell> Shells;
		std::vector<colony::cloth::WornPoint> Points;
		colony::cloth::WornBody Body;
		/** The bones its shells hang on. */
		TArray<int32> Bones;
		/** The parts of the body it covers (colony::cloth::wornCovers). */
		int32 Covers = 0;
		bool bCut = false;
		double Used = 0.0;
	};
	/** One garment that is simulated. */
	struct FWorn
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		uint32 Wearer = 0;
		const FDressed* Dressed = nullptr;
		const colony::cloth::Fabric* Fabric = nullptr;
		int32 Under = 0;
		/** Its first place in the live picture; its other shells follow. */
		int32 Slot = 0;
		colony::cloth::WornCloth Cloth;
		std::vector<colony::cloth::WornBone> Bones;
		std::vector<colony::cloth::Capsule> Own;
		std::vector<colony::cloth::Capsule> Others;
		colony::cloth::Wind Air;
		/** What a cape can lie on. */
		colony::cloth::Plane Ground;
		bool bGround = false;
		FVector Middle = FVector::ZeroVector;
		float Share = 0.0f;
		bool bCoarse = false;
		bool bWanted = false;
		/** Shown a frame ago in this slot, so the picture has a "before" for it. */
		bool bShown = false;
	};
	/** One garment's row of T_ClothMarks. */
	struct FMarkRow
	{
		int32 Row = 0;
		uint64 Key = 0;
		bool bWanted = false;
	};
	/** Chooses the garments to simulate and those whose damage is drawn: the nearest people's. */
	void GatherWorn(const FVector& Eye, float Metres, bool bFew);
	/** The garment in this body's shape, made the first time; null while another was made in this look. */
	FDressed* DressedOf(const USkeletalMesh& Mesh, const ASimPawnActor& Wearer);
	/** Its shells, in this wearer's shape. */
	void CutShells(FDressed& Dressed, const USkeletalMesh& Mesh, const ASimPawnActor& Wearer, const colony::cloth::WornRule& Rule);
	void MarkGarment(USkeletalMeshComponent& Mesh, const FDressed& Dressed, uint32 Item, float Wear, const std::vector<colony::ClothMark>& Marks, const ASimPawnActor& Wearer);
	/** The garment's number for its material: its place in the live picture and its row of marks. */
	void TellMesh(USkeletalMeshComponent& Mesh) const;
	int32 FreeSlots(int32 Count) const;
	/** Blasts and what goes by, as the step below takes them. */
	void Stirred(float Seconds);
	void CarryWorn();
	void ShowWorn(FWorn& One);
	void EndWorn(int32 Index);
	void SendMarks();

	bool bTried = false;
	bool bReady = false;
	colony::cloth::Rules Rules;
	colony::cloth::Motion Film;
	colony::cloth::Live Live;
	int32 StartedSlots = 0;
	TMap<FSoftObjectPath, FModel> Models;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Components;
	double NextFind = 0.0;
	double NextGather = 0.0;

	std::vector<colony::cloth::Live::Want> Wants;
	std::vector<colony::cloth::Capsule> Bodies;
	/** Whose body each of them is part of. */
	std::vector<uint32> BodyOf;
	std::vector<colony::cloth::WornRule> WornRules;
	TArray<TUniquePtr<FWorn>> Worn;
	TMap<TPair<FObjectKey, uint32>, TUniquePtr<FDressed>> Wardrobe;
	bool bDressedOne = false;
	/** How many shells it may simulate now, by what they cost (Cloth.WornMs). */
	float WornRoom = static_cast<float>(colony::cloth::kWornSlots);
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FMarkRow> MarkRows;
	TArray<FVector4f> MarkTexels;
	bool bMarksChanged = false;
	/** What stirs the cloth: blows until the next step, blasts while they last (their first strength, and the seconds since). */
	colony::cloth::Stir Stir;
	colony::cloth::Stir StirNow;
	std::vector<TPair<colony::cloth::Gust, float>> Blasts;
	std::vector<colony::cloth::Capsule> PassingBodies;
	std::vector<colony::cloth::Gust> PassingGusts;
	colony::cloth::WeatherNow Weather;
	UE::Tasks::FTask Step;
	bool bStepping = false;
	double StepSeconds = 0.0;

	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WindCollection;
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WeatherCollection;
	UPROPERTY()
	TObjectPtr<UTexture2D> Picture;
	UPROPERTY()
	TObjectPtr<UTexture2D> MarksPicture;
	/** The picture as last sent: the middle third is the frame before (ClothText.h). */
	TArray<FVector4f> Texels;
	double Clock = 0.0;
	int32 LiveCount = 0;
	int32 WornCount = 0;
	int32 AsleepCount = 0;
	int32 SentSlots = 0;
	/** Frames in which nothing in the picture changed: it is sent twice more (so nothing seems to move) and then not at all. */
	int32 StillFrames = 0;
	float MostMoved = 0.0f;
};
