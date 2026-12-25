#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/WireRope.h"
#include "ColonySim/Wires.h"
#include "IsmDiff.h"

#include "WireSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class USimSubsystem;
namespace colony { class Sim; }

/** What the `wires` smoke test asks about. */
struct FWireStats
{
	int32 Strung = 0;     // whole wires drawn
	int32 Planned = 0;    // plans, as ghosts
	int32 Ropes = 0;      // loose or carried wires moving by themselves
	int32 Fittings = 0;   // grips, brackets, masts, torn ends, ladders
	int32 Sparks = 0;     // since the map was loaded
	int32 Missing = 0;    // models that are not imported on this PC
	bool bArt = false;    // the wire's own mesh and material are there
	float LastMs = 0.0f;  // game thread, last frame
};

/**
 * Hanging power wires (docs/design/power-wires.md): draws them, and is the build menu's "hanging wire" tool.
 *
 * Drawing. Every whole wire is one instance of one straight tube that its material bends by its sag and swings in the wind
 * (WireShader.hlsl), so hundreds cost one draw and no work a frame. Torn halves and the end a builder carries are ropes
 * (colony::WireRope), stepped here and drawn as short pieces of the same tube. Brackets, masts, grips and ladders are
 * instances put down again only when a wire changed. The sim alone decides what hangs where and who is shocked.
 *
 * The tool. Click a pole, a machine that uses power or a wall, then another: the wire is planned between them and the line
 * goes on from there. Click open ground and a new pole is planned there too (R picks which). Right click ends the line.
 *
 * Console: Wires.Enable, Wires.Loose (0: torn wires lie still).
 */
UCLASS()
class RIM3D_API UWireSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- The tool (UOrdersSubsystem calls these while the hanging wire is in hand) ----
	/** A click where the player aims. True if it did something; what, UOrdersSubsystem's message says. */
	bool Click();
	/** A click on this cell (a pole, machine or wall there, else open ground). */
	bool ClickAt(colony::CellPos Cell);
	/** Ends the line being drawn; false if there was none. */
	bool EndLine();
	/** Which pole goes on open ground. */
	void NextPole();
	/** The Deconstruct and Cancel tools: the wire aimed at is dropped, taken down, or left up again. */
	bool RemoveAimed();
	/** The length, the longest it may be, the room under it, or why it can't go there: beside the cursor. In a UI frame. */
	void DrawHint() const;

	const FWireStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Models of tools/powerlines, and the building sites' ladder. */
	enum class EPiece : uint8 { Grip, Bracket, MastHead, MastPipe, MastFoot, TornEnd, Ladder, Count };

	struct FRope
	{
		colony::WireRope Rope;
		colony::WirePoint Top;
		colony::WirePoint End;     // held there (the hands), when bHeld
		bool bHeld = false;
		bool bLive = false;
		bool bTorn = false;
		bool bSeen = false;
		float Seed = 0.0f;
		double NextSpark = 0.0;
	};
	struct FPieces
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		FIsmDiff Diff;
	};
	/** What a click would do now. */
	struct FAim
	{
		bool bOn = false;
		bool bEnd = false;         // on something a wire can be fastened to
		colony::CellPos Cell;
		colony::WirePlan Plan;     // from the line's last point, when there is one
		std::string WhyNot;
		FVector At = FVector::ZeroVector;
	};

	void Clear();
	bool LoadArt();
	void MakeHolder();
	UInstancedStaticMeshComponent* NewTube(UMaterialInterface* Material, bool bShadow);
	const colony::Sim* GetSimNow() const;
	bool IsToolOut() const;
	bool AimRay(FVector& OutFrom, FVector& OutWay) const;
	bool AimCell(colony::CellPos& OutCell) const;
	colony::CellPos PoleOrigin(colony::CellPos Cell) const;
	void UpdateAim();
	void DrawWhole(const USimSubsystem& Bridge);
	void DrawPieces(const USimSubsystem& Bridge);
	void StepRopes(const USimSubsystem& Bridge, float Seconds);
	void DrawRopes(const USimSubsystem& Bridge);
	void DrawGhosts(const USimSubsystem& Bridge);
	void AddCurve(const colony::WireSpan& Span, const FVector& Origin, float Thick, TArray<FTransform>& Out) const;
	void Fill(UInstancedStaticMeshComponent* Component, const TArray<FTransform>& Tubes, uint64& Shown) const;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Tube;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Whole;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Loose;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> GhostPlan;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> GhostGood;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> GhostBad;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> GhostLooks;

	FPieces Pieces[static_cast<int32>(EPiece::Count)];
	TMap<uint64, FRope> Ropes;  // wire id * 2 + its end
	FWireStats Stats;
	FAim Aim;
	bool bLoaded = false;
	const void* DrawnSim = nullptr;
	int32 BuiltGeneration = -1;  // USimSubsystem::GetSimGeneration of what is drawn
	uint64 WholeSignature = 0;
	uint64 PiecesSignature = 0;
	uint64 PlanShown = 0;
	uint64 GoodShown = 0;
	uint64 BadShown = 0;

	colony::DefId PoleDef;
	bool bLine = false;             // a line is being drawn, from:
	colony::CellPos LineFrom;
	double LineSince = 0.0;         // real seconds: its pole's plan may take a step to be there
};
