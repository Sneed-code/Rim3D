#include "LiveGasFire.h"

#include "Engine/TextureRenderTargetVolume.h"
#include "GlobalShader.h"
#include "PixelFormat.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"
#include "TextureResource.h"
#include "UObject/Package.h"

DECLARE_GPU_STAT_NAMED(LiveGasStat, TEXT("LiveGas"));

namespace
{
	/** In the order of LIVEGAS_WHICH in LiveGas.usf. */
	enum class ELiveGasKernel : int32
	{
		Open, OpenDown, Light, Again, Carry, PutRight, Curl, Burn, Want, Smooth, Left, Down, Up, Settle, Lamp, Glow, Show, Walls, Still, Cold, Ink, Miasma, Gloom, Nova, Count
	};

	constexpr int32 LiveGasBodyRows = FLiveGasFire::MostBodies * 3;
	constexpr int32 LiveGasPieceRows = 32;
	static_assert(LiveGasPlan::Pieces * 2 <= LiveGasPieceRows);
	/** A frame never works out more steps than this; a slow one takes longer steps in their place. */
	constexpr int32 LiveGasMostSteps = 6;

	BEGIN_SHADER_PARAMETER_STRUCT(FLiveGasParameters, )
		SHADER_PARAMETER(FIntVector, Size)
		SHADER_PARAMETER(int32, Bodies)
		SHADER_PARAMETER(int32, Chunks)
		SHADER_PARAMETER(int32, Turn)
		SHADER_PARAMETER(int32, Seed)
		SHADER_PARAMETER(float, Cell)
		SHADER_PARAMETER(float, Dt)
		SHADER_PARAMETER(float, OldCell)
		SHADER_PARAMETER(float, Ball)
		SHADER_PARAMETER(float, Blow)
		SHADER_PARAMETER(float, Way)
		SHADER_PARAMETER(float, Whirl)
		SHADER_PARAMETER(float, Rough)
		SHADER_PARAMETER(float, Quick)
		SHADER_PARAMETER(float, Dusty)
		SHADER_PARAMETER(float, Scale)
		SHADER_PARAMETER(float, Clock)
		SHADER_PARAMETER(FVector3f, Low)
		SHADER_PARAMETER(FVector3f, OldLow)
		SHADER_PARAMETER(FVector3f, Heart)
		SHADER_PARAMETER(FVector3f, Ring)
		SHADER_PARAMETER(FVector3f, Wind)
		SHADER_PARAMETER(FVector3f, Sun)
		SHADER_PARAMETER(FVector4f, JetAt)
		SHADER_PARAMETER(FVector4f, JetWay)
		SHADER_PARAMETER(FVector3f, Box)
		SHADER_PARAMETER_ARRAY(FVector4f, BodyRows, [LiveGasBodyRows])
		SHADER_PARAMETER_ARRAY(FVector4f, ChunkRows, [LiveGasPieceRows])
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Walls)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, OpenIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, VelIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, GasIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, VelFrom)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, GasFrom)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, VelOn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, GasOn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, VelBack)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, GasBack)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, CurlIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, WantIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, LampIn)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, WallBytes)
		SHADER_PARAMETER_SAMPLER(SamplerState, Between)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, OutA)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, OutB)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, OutR)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, Press)
	END_SHADER_PARAMETER_STRUCT()

	class FLiveGasCS : public FGlobalShader
	{
	public:
		DECLARE_GLOBAL_SHADER(FLiveGasCS);
		SHADER_USE_PARAMETER_STRUCT(FLiveGasCS, FGlobalShader);
		using FParameters = FLiveGasParameters;

		class FWhich : SHADER_PERMUTATION_INT("LIVEGAS_WHICH", static_cast<int32>(ELiveGasKernel::Count));
		using FPermutationDomain = TShaderPermutationDomain<FWhich>;

		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
		{
			return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
		}

		static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
		{
			FGlobalShader::ModifyCompilationEnvironment(Parameters, OutEnvironment);
		}
	};

	IMPLEMENT_GLOBAL_SHADER(FLiveGasCS, "/Plugin/LiveGas/Private/LiveGas.usf", "MainCS", SF_Compute);

	/** One step, with the numbers it is worked out with. */
	struct FLiveGasStep
	{
		FLiveGasParameters Numbers;
		int32 Rounds = 1;
		bool bLight = false;             // the first: it goes off
		bool bCold = false;              // icy wind, not fire
		bool bInk = false;               // the black of a starless maw
		bool bMiasma = false;            // the vapour of a void rift
		bool bGloom = false;             // where a shadowbolt breaks
		bool bNova = false;              // the cold of a frost nova
		bool bFlame = false;             // a breath or a ring of fire: it starts out of still air
		bool bAgain = false;             // the box has grown
		bool bOpen = false;              // something in the box has moved, or it is another box
		TArray<uint32> Cells;            // new solid cells, four to a number; empty: as they were
	};

	/** The passes of one frame's steps, on the render thread. */
	class FLiveGasRun
	{
	public:
		FLiveGasRun(FRDGBuilder& InGraph, const FIntVector& InGrid) : Grid(InGrid), Graph(InGraph), Shaders(GetGlobalShaderMap(GMaxRHIFeatureLevel)) {}

		/** The box at a level: each half as fine as the one before. */
		FIntVector At(int32 Level) const { return FIntVector(Grid.X >> Level, Grid.Y >> Level, Grid.Z >> Level); }

		FRDGTextureRef Volume(int32 Level, EPixelFormat Format, const TCHAR* Name) const
		{
			return Graph.CreateTexture(FRDGTextureDesc::Create3D(At(Level), Format, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_UAV), Name);
		}

		FRDGTextureRef Four(const TCHAR* Name) const { return Volume(0, PF_FloatRGBA, Name); }

		template <typename TFill>
		void Pass(ELiveGasKernel Which, int32 Level, const FLiveGasParameters& Numbers, TFill&& Fill)
		{
			FLiveGasParameters* Parameters = Graph.AllocParameters<FLiveGasParameters>();
			*Parameters = Numbers;
			Parameters->Between = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
			Fill(*Parameters);
			FLiveGasCS::FPermutationDomain Domain;
			Domain.Set<FLiveGasCS::FWhich>(static_cast<int32>(Which));
			const TShaderMapRef<FLiveGasCS> Shader(Shaders, Domain);
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("LiveGas %d (%d)", static_cast<int32>(Which), Level), Shader, Parameters,
				FComputeShaderUtils::GetGroupCount(At(Level), FIntVector(8, 8, 4)));
		}

		FRDGTextureUAVRef Out(FRDGTextureRef Texture) const { return Graph.CreateUAV(Texture); }

		void Work(const FLiveGasStep& Step);
		void Show(const FLiveGasParameters& Numbers, FRDGTextureRef Look, FRDGTextureRef More);

		FRDGTextureRef Vel = nullptr;
		FRDGTextureRef Gas = nullptr;
		FRDGTextureRef Walls = nullptr;
		FRDGTextureRef Open[LiveGasPlan::Levels] = {};

		const FIntVector Grid;

	private:
		void OpenAll(const FLiveGasParameters& Numbers);
		void Settle(const FLiveGasStep& Step);

		FRDGBuilder& Graph;
		FGlobalShaderMap* Shaders;
	};

	void FLiveGasRun::OpenAll(const FLiveGasParameters& Numbers)
	{
		for (int32 L = 0; L < LiveGasPlan::Levels; ++L)
		{
			Open[L] = Volume(L, PF_FloatRGBA, TEXT("LiveGas.Open"));
			Pass(L == 0 ? ELiveGasKernel::Open : ELiveGasKernel::OpenDown, L, Numbers, [&](FLiveGasParameters& P)
			{
				P.Walls = L == 0 ? Walls : nullptr;
				P.OpenIn = L == 0 ? nullptr : Open[L - 1];
				P.OutA = Out(Open[L]);
			});
		}
	}

	void FLiveGasRun::Settle(const FLiveGasStep& Step)
	{
		// The pressure that keeps the air its room: from the finest grid down to the coarsest and up again.
		const FLiveGasParameters& Numbers = Step.Numbers;
		FRDGTextureRef Press[LiveGasPlan::Levels];
		FRDGTextureRef Want[LiveGasPlan::Levels];
		FRDGTextureRef Left[LiveGasPlan::Levels];
		for (int32 L = 0; L < LiveGasPlan::Levels; ++L)
		{
			Press[L] = Volume(L, PF_R32_FLOAT, TEXT("LiveGas.Press"));
			Want[L] = Volume(L, PF_R32_FLOAT, TEXT("LiveGas.Want"));
			Left[L] = Volume(L, PF_R32_FLOAT, TEXT("LiveGas.Left"));
		}
		const auto On = [this, &Numbers](FLiveGasParameters& P, int32 L)
		{
			P.Size = At(L);
			P.Cell = Numbers.Cell * static_cast<float>(1 << L);
		};
		const auto Smooth = [&](int32 L, int32 Times)
		{
			for (int32 I = 0; I < Times * 2; ++I)
			{
				Pass(ELiveGasKernel::Smooth, L, Numbers, [&](FLiveGasParameters& P)
				{
					On(P, L);
					P.Turn = I & 1;
					P.OpenIn = Open[L];
					P.WantIn = Want[L];
					P.Press = Out(Press[L]);
				});
			}
		};
		Pass(ELiveGasKernel::Want, 0, Numbers, [&](FLiveGasParameters& P)
		{
			P.VelIn = Vel;
			P.OpenIn = Open[0];
			P.OutR = Out(Want[0]);
		});
		AddClearUAVPass(Graph, Out(Press[0]), 0.0f);
		constexpr int32 Last = LiveGasPlan::Levels - 1;
		for (int32 Round = 0; Round < Step.Rounds; ++Round)
		{
			for (int32 L = 0; L < Last; ++L)
			{
				Smooth(L, 2);
				Pass(ELiveGasKernel::Left, L, Numbers, [&](FLiveGasParameters& P)
				{
					On(P, L);
					P.OpenIn = Open[L];
					P.WantIn = Want[L];
					P.Press = Out(Press[L]);
					P.OutR = Out(Left[L]);
				});
				Pass(ELiveGasKernel::Down, L + 1, Numbers, [&](FLiveGasParameters& P)
				{
					On(P, L + 1);
					P.WantIn = Left[L];
					P.OutR = Out(Want[L + 1]);
					P.Press = Out(Press[L + 1]);
				});
			}
			Smooth(Last, 8);
			for (int32 L = Last - 1; L >= 0; --L)
			{
				Pass(ELiveGasKernel::Up, L, Numbers, [&](FLiveGasParameters& P)
				{
					On(P, L);
					P.OpenIn = Open[L];
					P.Walls = Open[L + 1];
					P.WantIn = Press[L + 1];
					P.Press = Out(Press[L]);
				});
				Smooth(L, 2);
			}
		}
		FRDGTextureRef Next = Four(TEXT("LiveGas.Vel"));
		Pass(ELiveGasKernel::Settle, 0, Numbers, [&](FLiveGasParameters& P)
		{
			P.VelIn = Vel;
			P.OpenIn = Open[0];
			P.Press = Out(Press[0]);
			P.OutA = Out(Next);
		});
		Vel = Next;
	}

	void FLiveGasRun::Work(const FLiveGasStep& Step)
	{
		const FLiveGasParameters& Numbers = Step.Numbers;
		if (!Step.Cells.IsEmpty())
		{
			const FRDGBufferRef Bytes = CreateStructuredBuffer(Graph, TEXT("LiveGas.Bytes"), sizeof(uint32), Step.Cells.Num(), Step.Cells.GetData(), Step.Cells.Num() * sizeof(uint32));
			Walls = Volume(0, PF_R32_FLOAT, TEXT("LiveGas.Walls"));
			Pass(ELiveGasKernel::Walls, 0, Numbers, [&](FLiveGasParameters& P)
			{
				P.WallBytes = Graph.CreateSRV(Bytes);
				P.OutR = Out(Walls);
			});
		}
		if (Step.bOpen)
		{
			OpenAll(Numbers);
		}
		if (Step.bLight || Step.bAgain)
		{
			FRDGTextureRef NewVel = Four(TEXT("LiveGas.Vel"));
			FRDGTextureRef NewGas = Four(TEXT("LiveGas.Gas"));
			Pass(!Step.bLight ? ELiveGasKernel::Again : Step.bCold || Step.bInk || Step.bMiasma || Step.bFlame || Step.bGloom || Step.bNova ? ELiveGasKernel::Still : ELiveGasKernel::Light, 0, Numbers, [&](FLiveGasParameters& P)
			{
				P.OpenIn = Open[0];
				P.VelIn = Vel;
				P.GasIn = Gas;
				P.OutA = Out(NewVel);
				P.OutB = Out(NewGas);
			});
			Vel = NewVel;
			Gas = NewGas;
		}
		// Carried along, there and back again, and what that lost put right.
		FRDGTextureRef VelOn = Four(TEXT("LiveGas.VelOn"));
		FRDGTextureRef GasOn = Four(TEXT("LiveGas.GasOn"));
		FRDGTextureRef VelBack = Four(TEXT("LiveGas.VelBack"));
		FRDGTextureRef GasBack = Four(TEXT("LiveGas.GasBack"));
		for (int32 I = 0; I < 2; ++I)
		{
			Pass(ELiveGasKernel::Carry, 0, Numbers, [&](FLiveGasParameters& P)
			{
				P.Way = I == 0 ? 1.0f : -1.0f;
				P.OpenIn = Open[0];
				P.VelIn = Vel;
				P.VelFrom = I == 0 ? Vel : VelOn;
				P.GasFrom = I == 0 ? Gas : GasOn;
				P.OutA = Out(I == 0 ? VelOn : VelBack);
				P.OutB = Out(I == 0 ? GasOn : GasBack);
			});
		}
		FRDGTextureRef Moved = Four(TEXT("LiveGas.Vel"));
		FRDGTextureRef Mixed = Four(TEXT("LiveGas.Gas"));
		Pass(ELiveGasKernel::PutRight, 0, Numbers, [&](FLiveGasParameters& P)
		{
			P.OpenIn = Open[0];
			P.VelIn = Vel;
			P.GasIn = Gas;
			P.VelOn = VelOn;
			P.GasOn = GasOn;
			P.VelBack = VelBack;
			P.GasBack = GasBack;
			P.OutA = Out(Moved);
			P.OutB = Out(Mixed);
		});
		FRDGTextureRef Curl = Four(TEXT("LiveGas.Curl"));
		Pass(ELiveGasKernel::Curl, 0, Numbers, [&](FLiveGasParameters& P)
		{
			P.VelIn = Moved;
			P.OutA = Out(Curl);
		});
		Vel = Four(TEXT("LiveGas.Vel"));
		Gas = Four(TEXT("LiveGas.Gas"));
		Pass(Step.bNova ? ELiveGasKernel::Nova : Step.bGloom ? ELiveGasKernel::Gloom : Step.bMiasma ? ELiveGasKernel::Miasma : Step.bInk ? ELiveGasKernel::Ink : Step.bCold ? ELiveGasKernel::Cold : ELiveGasKernel::Burn, 0, Numbers, [&](FLiveGasParameters& P)
		{
			P.Walls = Step.bMiasma || Step.bNova ? Walls : nullptr;
			P.OpenIn = Open[0];
			P.VelIn = Moved;
			P.GasIn = Mixed;
			P.CurlIn = Curl;
			P.OutA = Out(Vel);
			P.OutB = Out(Gas);
		});
		Settle(Step);
	}

	void FLiveGasRun::Show(const FLiveGasParameters& Numbers, FRDGTextureRef Look, FRDGTextureRef More)
	{
		// The flames as lamps, a quarter as fine, their light spread a few cells further each time.
		constexpr int32 Quarter = 2;
		FRDGTextureRef Lamp = Volume(Quarter, PF_R32_FLOAT, TEXT("LiveGas.Lamp"));
		Pass(ELiveGasKernel::Lamp, Quarter, Numbers, [&](FLiveGasParameters& P)
		{
			P.GasIn = Gas;
			P.OpenIn = Open[0];
			P.OutR = Out(Lamp);
		});
		FRDGTextureRef Glow = Lamp;
		for (int32 I = 0; I < 8; ++I)
		{
			FRDGTextureRef Next = Volume(Quarter, PF_R16F, TEXT("LiveGas.Glow"));
			Pass(ELiveGasKernel::Glow, Quarter, Numbers, [&](FLiveGasParameters& P)
			{
				P.GasIn = Gas;
				P.OpenIn = Open[0];
				P.WantIn = Lamp;
				P.LampIn = Glow;
				P.OutR = Out(Next);
			});
			Glow = Next;
		}
		Pass(ELiveGasKernel::Show, 0, Numbers, [&](FLiveGasParameters& P)
		{
			P.Walls = Walls;
			P.GasIn = Gas;
			P.OpenIn = Open[0];
			P.LampIn = Glow;
			P.OutA = Out(Look);
			P.OutB = Out(More);
		});
	}

	TArray<uint32> LiveGasPacked(const TArray<uint8>& Bytes)
	{
		TArray<uint32> Packed;
		Packed.SetNumUninitialized(Bytes.Num() / 4);
		FMemory::Memcpy(Packed.GetData(), Bytes.GetData(), static_cast<SIZE_T>(Packed.Num()) * sizeof(uint32));
		return Packed;
	}
}

struct FLiveGasFire::FHeld
{
	TRefCountPtr<IPooledRenderTarget> Vel;
	TRefCountPtr<IPooledRenderTarget> Gas;
	TRefCountPtr<IPooledRenderTarget> Walls;
	TRefCountPtr<IPooledRenderTarget> Open[LiveGasPlan::Levels];
};

bool FLiveGasFire::IsSupported()
{
	return GMaxRHIFeatureLevel >= ERHIFeatureLevel::SM5 && GIsRHIInitialized && !IsRunningCommandlet();
}

bool FLiveGasFire::MakeTargets(UObject* Outer, UTextureRenderTargetVolume*& Look, UTextureRenderTargetVolume*& More, bool bLow)
{
	const auto Make = [Outer, bLow](EPixelFormat Format)
	{
		UTextureRenderTargetVolume* Target = NewObject<UTextureRenderTargetVolume>(Outer ? Outer : GetTransientPackage(), NAME_None, RF_Transient);
		Target->bCanCreateUAV = true;
		Target->ClearColor = FLinearColor::Transparent;
		Target->bForceLinearGamma = true;
		constexpr int32 N = LiveGasPlan::Cells;
		if (bLow)
		{
			Target->Init(LiveGasPlan::Miasma::CellsWide, LiveGasPlan::Miasma::CellsWide, LiveGasPlan::Miasma::CellsHigh, Format);
		}
		else
		{
			Target->Init(N, N, N, Format);
		}
		Target->UpdateResourceImmediate(true);
		return Target;
	};
	Look = Make(PF_FloatRGBA);
	More = Make(bLow ? PF_FloatRGBA : PF_G16R16F);
	return Look && More;
}

FLiveGasFire::FLiveGasFire(float ReachM, float HeartUpM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: Held(MakeShared<FHeld, ESPMode::ThreadSafe>())
	, Heart(0.0f, 0.0f, HeartUpM)
	, Sun(ToSun.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector))
	, Wind(InWind * FMath::Min(1.0f, 6.0f / FMath::Max(InWind.Size(), 0.01f)))
	, Seed(InSeed % 997u)
	, Reach(FMath::Clamp(ReachM, 0.5f, 12.0f))
{
	LiveGasPlan::Throw(Pieces, HeartUpM, Reach, InSeed);
	Shown = BoxOf(0);
}

FLiveGasFire::FLiveGasFire(const FLiveGasBlast& InBlast, float ReachM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: FLiveGasFire(ReachM, InBlast.Mouth.Z, InSeed, InWind, ToSun)
{
	bCold = true;
	Blast = InBlast;
	Blast.Way = InBlast.Way.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
	Heart = Blast.Mouth;
	ColdFrom = Blast.Mouth;
	for (LiveGasPlan::FPiece& Piece : Pieces)
	{
		Piece.Heat = 0.0f;
	}
	Shown = BoxOf(0);
}

FLiveGasFire::FLiveGasFire(const FLiveGasInk& Ink, float ReachM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: FLiveGasFire(ReachM, Ink.HeartUp, InSeed, InWind, ToSun)
{
	bInk = true;
	for (LiveGasPlan::FPiece& Piece : Pieces)
	{
		Piece.Heat = 0.0f;
	}
	Shown = BoxOf(0);
}

FLiveGasFire::FLiveGasFire(const FLiveGasMiasma& InMiasma, float ReachM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: FLiveGasFire(ReachM, 0.0f, InSeed, InWind, ToSun)
{
	bMiasma = true;
	Miasma = InMiasma;
	for (LiveGasPlan::FPiece& Piece : Pieces)
	{
		Piece.Heat = 0.0f;
	}
	Shown = BoxOf(0);
}

FLiveGasFire::FLiveGasFire(const FLiveGasGloom& InGloom, float ReachM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: FLiveGasFire(ReachM, InGloom.HeartUp, InSeed, InWind, ToSun)
{
	bGloom = true;
	Gloom = InGloom;
	Gloom.Way = InGloom.Way.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
	for (LiveGasPlan::FPiece& Piece : Pieces)
	{
		Piece.Heat = 0.0f;
	}
	Shown = BoxOf(0);
}

FLiveGasFire::FLiveGasFire(const FLiveGasNova& InNova, float ReachM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: FLiveGasFire(ReachM, 0.0f, InSeed, InWind, ToSun)
{
	bNova = true;
	Nova = InNova;
	for (LiveGasPlan::FPiece& Piece : Pieces)
	{
		Piece.Heat = 0.0f;
	}
	Shown = BoxOf(0);
}

FLiveGasFire::FLiveGasFire(const FLiveGasFlame& InFlame, float ReachM, uint32 InSeed, const FVector2f& InWind, const FVector3f& ToSun)
	: FLiveGasFire(ReachM, InFlame.Mouth.Z, InSeed, InWind, ToSun)
{
	bFlame = true;
	Flame = InFlame;
	Flame.Way = InFlame.Way.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
	Blast.Mouth = Flame.Mouth;
	Heart = Flame.Mouth;
	ColdFrom = Flame.Mouth;
	for (LiveGasPlan::FPiece& Piece : Pieces)
	{
		Piece.Heat = 0.0f;
	}
	Shown = BoxOf(0);
}

void FLiveGasFire::Shut()
{
	if ((bInk || bMiasma) && ShutAt < 0.0f)
	{
		ShutAt = Age;
	}
}

bool FLiveGasFire::IsOver() const
{
	if (bMiasma)
	{
		return ShutAt >= 0.0f && Age - ShutAt >= LiveGasPlan::Miasma::Shuts;
	}
	if (bInk)
	{
		return ShutAt >= 0.0f && Age - ShutAt >= LiveGasPlan::Ink::Shuts;
	}
	return Age >= (bGloom ? LiveGasPlan::Gloom::Lasts : bNova ? LiveGasPlan::Nova::Lasts : bCold ? LiveGasPlan::Cold::Lasts : bFlame ? LiveGasPlan::Flame::Lasts : LiveGasPlan::Lasts);
}

void FLiveGasFire::MoveMouth(const FVector3f& Mouth, bool bBlows)
{
	Blast.Mouth = Mouth;
	Heart = Mouth;
	bBlowing = bBlowing && bBlows;
}

FLiveGasFire::~FLiveGasFire()
{
	// Its textures go where they are used, once nothing draws with them any more.
	ENQUEUE_RENDER_COMMAND(LiveGasDone)([Keep = MoveTemp(Held)](FRHICommandListImmediate&) mutable { Keep.Reset(); });
}

FLiveGasBox FLiveGasFire::BoxOf(int32 InStage) const
{
	if (bCold)
	{
		FLiveGasBox Along;
		Along.Cell = LiveGasPlan::Cold::CellOf(Reach);
		Along.Low = FVector3f(LiveGasPlan::Cold::LowOf(ColdFrom.X, Blast.Way.X, Reach, false), LiveGasPlan::Cold::LowOf(ColdFrom.Y, Blast.Way.Y, Reach, false),
			LiveGasPlan::Cold::LowOf(ColdFrom.Z, Blast.Way.Z, Reach, true));
		return Along;
	}
	if (bFlame)
	{
		FLiveGasBox Whole;
		Whole.Cell = LiveGasPlan::Flame::CellOf(Reach, Flame.bRing);
		Whole.Low = Flame.bRing ? FVector3f(ColdFrom.X - 0.5f * Whole.Wide(), ColdFrom.Y - 0.5f * Whole.Wide(), 0.0f)
								: FVector3f(LiveGasPlan::Flame::LowOf(ColdFrom.X, Flame.Way.X, Reach, false), LiveGasPlan::Flame::LowOf(ColdFrom.Y, Flame.Way.Y, Reach, false),
									  LiveGasPlan::Flame::LowOf(ColdFrom.Z, Flame.Way.Z, Reach, true));
		return Whole;
	}
	if (bGloom)
	{
		FLiveGasBox Round;
		Round.Cell = LiveGasPlan::Gloom::CellOf(Reach);
		Round.Low = FVector3f(-0.5f * Round.Wide(), -0.5f * Round.Wide(), LiveGasPlan::Gloom::LowOf(Heart.Z, Reach));
		return Round;
	}
	if (bMiasma || bNova)
	{
		FLiveGasBox Around;
		Around.Cell = LiveGasPlan::Miasma::CellOf(Reach);
		Around.Cells = FIntVector(LiveGasPlan::Miasma::CellsWide, LiveGasPlan::Miasma::CellsWide, LiveGasPlan::Miasma::CellsHigh);
		Around.Low = FVector3f(-0.5f * Around.Wide(), -0.5f * Around.Wide(), 0.0f);
		return Around;
	}
	if (bInk)
	{
		FLiveGasBox About;
		About.Cell = LiveGasPlan::Ink::CellOf(Reach);
		About.Low = FVector3f(-0.5f * About.Wide(), -0.5f * About.Wide(), 0.0f);
		return About;
	}
	const float From = LiveGasPlan::StageAt[FMath::Clamp(InStage, 0, LiveGasPlan::Stages - 1)] + 0.0001f;
	FLiveGasBox Box;
	Box.Cell = LiveGasPlan::CellAt(From, Reach);
	Box.Low = FVector3f(LiveGasPlan::LowAt(From, Reach, Wind.X), LiveGasPlan::LowAt(From, Reach, Wind.Y), 0.0f);
	return Box;
}

void FLiveGasFire::SetCells(int32 InStage, TArray<uint8>&& Solid)
{
	constexpr int32 Whole = LiveGasPlan::Cells * LiveGasPlan::Cells * LiveGasPlan::Cells;
	if (InStage >= 0 && InStage < LiveGasPlan::Stages && ensureMsgf(Solid.Num() == Whole, TEXT("A live fire's box is %d cells, not %d"), Whole, Solid.Num()))
	{
		Cells[InStage] = MoveTemp(Solid);
		bCellsNew |= InStage == Stage;
	}
}

bool FLiveGasFire::SolidAt(float X, float Y, float Z) const
{
	constexpr int32 N = LiveGasPlan::Cells;
	const FIntVector C(FMath::FloorToInt32((X - Shown.Low.X) / Shown.Cell), FMath::FloorToInt32((Y - Shown.Low.Y) / Shown.Cell), FMath::FloorToInt32((Z - Shown.Low.Z) / Shown.Cell));
	if (C.Z < 0)
	{
		return true;
	}
	return Stage != INDEX_NONE && C.X >= 0 && C.Y >= 0 && C.X < N && C.Y < N && C.Z < N && Cells[Stage][(C.Z * N + C.Y) * N + C.X] > 127;
}

bool FLiveGasFire::Advance(float Seconds, TConstArrayView<FLiveGasBody> Bodies, UTextureRenderTargetVolume& Look, UTextureRenderTargetVolume& More)
{
	// Whatever the frame rate, the first moment is seen: a frame's worth at most.
	Owed += FMath::Min(Seconds, Steps == 0 ? 0.034f : 0.12f);
	TArray<FLiveGasStep> Work;
	int32 Room = LiveGasMostSteps;
	while (Room > 0 && !IsOver())
	{
		// The very first at once, so that something is there.
		const float First = Steps == 0 && Work.IsEmpty() ? (bFlame ? LiveGasPlan::Flame::StepAt(Age) : bGloom ? LiveGasPlan::Gloom::StepAt(Age) : bNova ? LiveGasPlan::Nova::StepAt(Age) : LiveGasPlan::StepAt(Age)) : 0.0f;
		const float Dt = bGloom ? LiveGasPlan::Gloom::StepFor(Age, FMath::Max(Owed, First), Room) : bNova ? LiveGasPlan::Nova::StepFor(Age, FMath::Max(Owed, First), Room) : bMiasma ? LiveGasPlan::Miasma::StepFor(Age, FMath::Max(Owed, First), Room) : bInk ? LiveGasPlan::Ink::StepFor(Age, FMath::Max(Owed, First), Room) : bCold ? LiveGasPlan::Cold::StepFor(Age, FMath::Max(Owed, First), Room) : bFlame ? LiveGasPlan::Flame::StepFor(Age, FMath::Max(Owed, First), Room) : LiveGasPlan::StepFor(Age, FMath::Max(Owed, First), Room);
		if (Dt <= 0.0f)
		{
			break;
		}
		const int32 Now = GetBoxes() == 1 ? 0 : LiveGasPlan::StageOf(Age);
		if (!HasCells(Now))
		{
			break;
		}
		FLiveGasStep Step;
		FLiveGasParameters& P = Step.Numbers;
		const FLiveGasBox Before = Shown;
		if (Now != Stage)
		{
			Step.bLight = Stage == INDEX_NONE;
			Step.bAgain = !Step.bLight;
			Stage = Now;
			Shown = BoxOf(Now);
			bCellsNew = true;
		}
		if (bCellsNew)
		{
			Step.Cells = LiveGasPacked(Cells[Stage]);
			bCellsNew = false;
			Step.bOpen = true;
		}
		P.Size = Shown.Cells;
		P.Box = FVector3f(Shown.Cells);
		P.Turn = 0;
		P.Seed = static_cast<int32>(Seed);
		P.Cell = Shown.Cell;
		P.OldCell = Before.Cell;
		P.Low = Shown.Low;
		P.OldLow = Before.Low;
		P.Dt = Dt;
		P.Ball = LiveGasPlan::BallOf(Reach);
		P.Blow = LiveGasPlan::BlowAt(Age, Dt, Reach);
		P.Way = 1.0f;
		P.Whirl = 9.0f;
		P.Rough = FMath::Max(0.0f, 1.0f - Age / 0.35f);
		P.Quick = 1.0f;
		P.Dusty = 1.0f;
		P.Scale = Reach / 4.5f;
		P.Clock = Age;
		P.Heart = Heart;
		P.Ring = FVector3f(LiveGasPlan::FrontAt(Age, Reach), LiveGasPlan::FrontPull(Age), 0.0f);
		P.Wind = FVector3f(Wind.X, Wind.Y, 0.0f);
		P.Sun = Sun;
		Step.bCold = bCold;
		P.JetAt = FVector4f(Blast.Mouth, Blast.HalfWide);
		P.JetWay = FVector4f(Blast.Way, bCold && bBlowing ? LiveGasPlan::Cold::SpeedAt(Age, Blast.Speed) : 0.0f);
		Step.bFlame = bFlame;
		if (bFlame)
		{
			P.Blow = 0.0f;
			P.Rough = 0.35f;
			if (Flame.bRing)
			{
				const float Front = LiveGasPlan::Flame::RingAt(Age + Dt, Reach, Flame.Speed, Flame.Slows);
				const float Pace = bBlowing ? LiveGasPlan::Flame::RingSpeed(Front, Reach, Flame.Speed, Flame.Slows) : 0.0f;
				P.JetAt = FVector4f(Flame.Mouth, Front);
				P.JetWay = FVector4f(0.0f, 0.0f, 0.0f, -Pace);
				P.Ring = FVector3f(Front + 0.6f, Pace > 0.0f ? 0.8f : 0.0f, 1.0f);
			}
			else
			{
				P.JetAt = FVector4f(Blast.Mouth, Flame.HalfWide);
				P.JetWay = FVector4f(Flame.Way, bBlowing && Age < Flame.Seconds ? LiveGasPlan::Flame::SpeedAt(Age, Flame.Speed, Flame.Seconds) : 0.0f);
				P.Ring = FVector3f(Flame.WideAtEnd, 0.0f, 1.0f);
			}
		}
		Step.bInk = bInk;
		if (bInk)
		{
			P.JetAt = FVector4f(0.0f, 0.0f, 0.0f, LiveGasPlan::Ink::WideAt(Age, Reach));
			P.JetWay = FVector4f(0.0f, 0.0f, 1.0f, ShutAt < 0.0f ? 1.0f : 0.0f);
		}
		Step.bMiasma = bMiasma;
		if (bMiasma)
		{
			P.JetAt = FVector4f(0.0f, 0.0f, 0.0f, Miasma.Hole * Open);
			P.JetWay = FVector4f(0.0f, 0.0f, 1.0f, ShutAt < 0.0f ? 1.0f : 0.0f);
			P.Ring = FVector3f(Miasma.GroundLow, FMath::Max(Miasma.GroundSpan, 0.05f), 1.0f);
		}
		Step.bGloom = bGloom;
		if (bGloom)
		{
			P.JetAt = FVector4f(Heart, Reach);
			P.JetWay = FVector4f(Gloom.Way, 0.0f);
		}
		Step.bNova = bNova;
		if (bNova)
		{
			P.JetAt = FVector4f(0.0f, 0.0f, 0.0f, LiveGasPlan::Nova::FrontAt(Age + Dt, Reach, Nova.Speed));
			P.JetWay = FVector4f(0.0f, 0.0f, 0.0f, LiveGasPlan::Nova::RunsAt(Age, Reach, Nova.Speed));
			P.Ring = FVector3f(Nova.GroundLow, FMath::Max(Nova.GroundSpan, 0.05f), 1.0f);
		}
		Step.Rounds = LiveGasPlan::RoundsAt(Age);
		P.Bodies = FMath::Min(Bodies.Num(), MostBodies);
		for (int32 I = 0; I < P.Bodies; ++I)
		{
			const FLiveGasBody& Body = Bodies[I];
			P.BodyRows[I * 3] = FVector4f(Body.A, Body.Fat);
			P.BodyRows[I * 3 + 1] = FVector4f(Body.B, 0.0f);
			P.BodyRows[I * 3 + 2] = FVector4f(Body.Speed, 0.0f);
		}
		Step.bOpen |= P.Bodies > 0;
		int32 Burning = 0;
		for (LiveGasPlan::FPiece& Piece : Pieces)
		{
			LiveGasPlan::Step(Piece, Dt, [this](float X, float Y, float Z) { return SolidAt(X, Y, Z); });
			if (Piece.Heat > 0.3f)
			{
				P.ChunkRows[Burning * 2] = FVector4f(Piece.WasX, Piece.WasY, Piece.WasZ, Piece.Fat);
				P.ChunkRows[Burning * 2 + 1] = FVector4f(Piece.X, Piece.Y, Piece.Z, Piece.Heat);
				++Burning;
			}
		}
		P.Chunks = Burning;
		Work.Add(MoveTemp(Step));
		Age += Dt;
		Owed -= Dt;
		++Steps;
		--Room;
	}
	Owed = FMath::Clamp(Owed, -0.02f, 0.05f);
	if (Work.IsEmpty())
	{
		return Steps > 0;
	}
	FTextureRenderTargetResource* const LookTo = Look.GameThread_GetRenderTargetResource();
	FTextureRenderTargetResource* const MoreTo = More.GameThread_GetRenderTargetResource();
	if (!LookTo || !MoreTo)
	{
		return false;
	}
	ENQUEUE_RENDER_COMMAND(LiveGasWork)([Keep = Held, Work = MoveTemp(Work), Grid = Shown.Cells, LookTo, MoreTo](FRHICommandListImmediate& RHICmdList)
	{
		FRHITexture* const LookRHI = LookTo->GetTextureRHI();
		FRHITexture* const MoreRHI = MoreTo->GetTextureRHI();
		if (!LookRHI || !MoreRHI)
		{
			return;
		}
		FRDGBuilder Builder(RHICmdList, RDG_EVENT_NAME("LiveGas"));
		{
			RDG_EVENT_SCOPE_STAT(Builder, LiveGasStat, "LiveGas");
			RDG_GPU_STAT_SCOPE(Builder, LiveGasStat);
			FLiveGasRun Run(Builder, Grid);
			const auto Back = [&Builder](const TRefCountPtr<IPooledRenderTarget>& From) { return From.IsValid() ? Builder.RegisterExternalTexture(From) : nullptr; };
			Run.Vel = Back(Keep->Vel);
			Run.Gas = Back(Keep->Gas);
			Run.Walls = Back(Keep->Walls);
			for (int32 L = 0; L < LiveGasPlan::Levels; ++L)
			{
				Run.Open[L] = Back(Keep->Open[L]);
			}
			const FRDGTextureRef LookOut = RegisterExternalTexture(Builder, LookRHI, TEXT("LiveGas.Look"));
			const FRDGTextureRef MoreOut = RegisterExternalTexture(Builder, MoreRHI, TEXT("LiveGas.More"));
			for (const FLiveGasStep& Step : Work)
			{
				Run.Work(Step);
			}
			Run.Show(Work.Last().Numbers, LookOut, MoreOut);
			Builder.SetTextureAccessFinal(LookOut, ERHIAccess::SRVMask);
			Builder.SetTextureAccessFinal(MoreOut, ERHIAccess::SRVMask);
			Builder.QueueTextureExtraction(Run.Vel, &Keep->Vel);
			Builder.QueueTextureExtraction(Run.Gas, &Keep->Gas);
			Builder.QueueTextureExtraction(Run.Walls, &Keep->Walls);
			for (int32 L = 0; L < LiveGasPlan::Levels; ++L)
			{
				Builder.QueueTextureExtraction(Run.Open[L], &Keep->Open[L]);
			}
		}
		Builder.Execute();
	});
	return true;
}
