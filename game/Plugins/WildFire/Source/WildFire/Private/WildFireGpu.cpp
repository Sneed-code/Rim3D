#include "WildFireGpu.h"

#include "Engine/TextureRenderTarget2D.h"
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

DECLARE_GPU_STAT_NAMED(WildFireStat, TEXT("WildFire"));

namespace
{
	/** In the order of WILDFIRE_WHICH in WildFire.usf. */
	enum class EWildFireKernel : int32
	{
		Open, OpenDown, Move, Carry, PutRight, Curl, Burn, Want, Smooth, Left, Down, Up, Settle, Lamp, Glow, Show, Keep, Walls,
		// Over the map, flat:
		Cells, Map, Reach, ReachOver, Count
	};

	constexpr int32 WildFireBodyRows = FWildFireGpu::MostBodies * 3;

	BEGIN_SHADER_PARAMETER_STRUCT(FWildFireParameters, )
		SHADER_PARAMETER(FIntVector, Size)
		SHADER_PARAMETER(FIntVector, Shift)
		SHADER_PARAMETER(int32, Mode)
		SHADER_PARAMETER(int32, Fresh)
		SHADER_PARAMETER(int32, Bodies)
		SHADER_PARAMETER(int32, Turn)
		SHADER_PARAMETER(int32, MapTexels)
		SHADER_PARAMETER(int32, ReachTexels)
		SHADER_PARAMETER(float, Cell)
		SHADER_PARAMETER(float, Dt)
		SHADER_PARAMETER(float, Way)
		SHADER_PARAMETER(float, Whirl)
		SHADER_PARAMETER(float, Rough)
		SHADER_PARAMETER(float, Lift)
		SHADER_PARAMETER(float, Rich)
		SHADER_PARAMETER(float, Sooty)
		SHADER_PARAMETER(float, Dark)
		SHADER_PARAMETER(float, Clock)
		SHADER_PARAMETER(float, MapTexel)
		SHADER_PARAMETER(FVector3f, Low)
		SHADER_PARAMETER(FVector3f, Wind)
		SHADER_PARAMETER(FVector3f, Sun)
		SHADER_PARAMETER(FVector2f, MapLow)
		SHADER_PARAMETER(FVector2f, CellsLow)
		SHADER_PARAMETER(FVector3f, Box)
		SHADER_PARAMETER_ARRAY(FVector4f, BodyRows, [WildFireBodyRows])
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
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, MapIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, ReachIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CellsIn)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, Bytes)
		SHADER_PARAMETER_SAMPLER(SamplerState, Between)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, OutA)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, OutB)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, OutR)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, Press)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D, OutMap)
	END_SHADER_PARAMETER_STRUCT()

	class FWildFireCS : public FGlobalShader
	{
	public:
		DECLARE_GLOBAL_SHADER(FWildFireCS);
		SHADER_USE_PARAMETER_STRUCT(FWildFireCS, FGlobalShader);
		using FParameters = FWildFireParameters;

		class FWhich : SHADER_PERMUTATION_INT("WILDFIRE_WHICH", static_cast<int32>(EWildFireKernel::Count));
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

	IMPLEMENT_GLOBAL_SHADER(FWildFireCS, "/Plugin/WildFire/Private/WildFire.usf", "MainCS", SF_Compute);

	/** What a box keeps from one frame to the next. */
	struct FWildFireKept
	{
		TRefCountPtr<IPooledRenderTarget> Vel;
		TRefCountPtr<IPooledRenderTarget> Gas;
		TRefCountPtr<IPooledRenderTarget> Open[WildFirePlan::Levels];
	};

	/** The passes, on the render thread. */
	class FWildFireRun
	{
	public:
		FWildFireRun(FRDGBuilder& InGraph, const FWildFireFrame& InFrame) : Graph(InGraph), Frame(InFrame), Shaders(GetGlobalShaderMap(GMaxRHIFeatureLevel)) {}

		/** Everything a box does this frame. Solids, bodies: the near one's only. Look: where what there is to see goes. */
		void Box(WildFirePlan::EBox Which, const FWildFireBoxWork& Work, FWildFireKept& Kept, FRDGTextureRef Look);
		void MapStep(TRefCountPtr<IPooledRenderTarget>& KeptMap, TRefCountPtr<IPooledRenderTarget>& KeptCells, TRefCountPtr<IPooledRenderTarget>& KeptReach);

		FRDGTextureRef Map = nullptr;
		FRDGTextureRef Reach = nullptr;
		FRDGBufferRef Solids = nullptr;

	private:
		FIntVector At(int32 Level) const { return FIntVector(Grid.X >> Level, Grid.Y >> Level, Grid.Z >> Level); }

		FRDGTextureRef Volume(int32 Level, EPixelFormat Format, const TCHAR* Name) const
		{
			return Graph.CreateTexture(FRDGTextureDesc::Create3D(At(Level), Format, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_UAV), Name);
		}

		FRDGTextureRef Four(const TCHAR* Name) const { return Volume(0, PF_FloatRGBA, Name); }

		FRDGTextureRef Flat(int32 Across, EPixelFormat Format, const TCHAR* Name) const
		{
			return Graph.CreateTexture(FRDGTextureDesc::Create2D(FIntPoint(Across, Across), Format, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_UAV), Name);
		}

		FRDGTextureUAVRef Out(FRDGTextureRef Texture) const { return Graph.CreateUAV(Texture); }

		template <typename TFill>
		void Pass(EWildFireKernel Which, const FIntVector& Over, TFill&& Fill)
		{
			FWildFireParameters* Parameters = Graph.AllocParameters<FWildFireParameters>();
			*Parameters = Numbers;
			Parameters->Between = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
			Fill(*Parameters);
			FWildFireCS::FPermutationDomain Domain;
			Domain.Set<FWildFireCS::FWhich>(static_cast<int32>(Which));
			const TShaderMapRef<FWildFireCS> Shader(Shaders, Domain);
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("WildFire %d (%d)", static_cast<int32>(Which), Over.X), Shader, Parameters,
				FComputeShaderUtils::GetGroupCount(Over, FIntVector(8, 8, Which < EWildFireKernel::Cells ? 4 : 1)));
		}

		void Common(WildFirePlan::EBox Which);
		void TellBodies();
		void OpenAll(bool bWalls);
		void Step(float Dt);
		void Settle();
		void Show(FRDGTextureRef Look, int32 Spread);

		FRDGBuilder& Graph;
		const FWildFireFrame& Frame;
		FGlobalShaderMap* Shaders;
		FIntVector Grid = FIntVector(8, 8, 8);
		FWildFireParameters Numbers;
		FRDGTextureRef Vel = nullptr;
		FRDGTextureRef Gas = nullptr;
		FRDGTextureRef Open[WildFirePlan::Levels] = {};
	};

	void FWildFireRun::TellBodies()
	{
		Numbers.Bodies = FMath::Min(Frame.Bodies.Num(), FWildFireGpu::MostBodies);
		for (int32 I = 0; I < Numbers.Bodies; ++I)
		{
			const FWildFireCapsule& Body = Frame.Bodies[I];
			Numbers.BodyRows[I * 3] = FVector4f(Body.A, Body.Fat);
			Numbers.BodyRows[I * 3 + 1] = FVector4f(Body.B, Body.Burn);
			Numbers.BodyRows[I * 3 + 2] = FVector4f(Body.Speed, Body.bAir ? 1.0f : 0.0f);
		}
	}

	void FWildFireRun::Common(WildFirePlan::EBox Which)
	{
		Numbers = FWildFireParameters();
		Numbers.Mode = static_cast<int32>(Which);
		Numbers.MapTexels = WildFirePlan::MapTexels;
		Numbers.ReachTexels = WildFirePlan::ReachTexels;
		Numbers.MapTexel = WildFirePlan::MapTexel;
		Numbers.MapLow = Frame.MapLow;
		Numbers.CellsLow = Frame.MapLow;
		Numbers.Clock = Frame.Clock;
		Numbers.Way = 1.0f;
		Numbers.Lift = Frame.Nature.Lift;
		Numbers.Whirl = Frame.Nature.Whirl;
		Numbers.Rough = Frame.Nature.Rough;
		Numbers.Rich = Frame.Nature.Rich;
		Numbers.Sooty = Frame.Nature.Sooty;
		Numbers.Dark = Which == WildFirePlan::EBox::Smoke ? 0.55f : 1.6f;
		Numbers.Wind = FVector3f(Frame.Wind.X, Frame.Wind.Y, 0.0f);
		Numbers.Sun = Frame.Sun;
	}

	void FWildFireRun::MapStep(TRefCountPtr<IPooledRenderTarget>& KeptMap, TRefCountPtr<IPooledRenderTarget>& KeptCells, TRefCountPtr<IPooledRenderTarget>& KeptReach)
	{
		Common(WildFirePlan::EBox::Near);
		Map = KeptMap.IsValid() ? Graph.RegisterExternalTexture(KeptMap) : nullptr;
		Reach = KeptReach.IsValid() ? Graph.RegisterExternalTexture(KeptReach) : nullptr;
		FRDGTextureRef Cells = KeptCells.IsValid() ? Graph.RegisterExternalTexture(KeptCells) : nullptr;
		if (!Frame.Cells.IsEmpty())
		{
			constexpr int32 Across = WildFirePlan::CellsAcross;
			const FRDGBufferRef Told = CreateStructuredBuffer(Graph, TEXT("WildFire.Told"), sizeof(uint32), Frame.Cells.Num(), Frame.Cells.GetData(), Frame.Cells.Num() * sizeof(uint32));
			Cells = Flat(Across, PF_R8G8B8A8, TEXT("WildFire.Cells"));
			Pass(EWildFireKernel::Cells, FIntVector(Across, Across, 1), [&](FWildFireParameters& P)
			{
				P.Size = FIntVector(Across, Across, 1);
				P.Bytes = Graph.CreateSRV(Told);
				P.OutMap = Out(Cells);
			});
			Graph.QueueTextureExtraction(Cells, &KeptCells);
		}
		if (!Cells || (Map && Reach && Frame.MapStep <= 0.0f && Frame.MapShift == FIntPoint::ZeroValue && !Frame.bFreshMap))
		{
			return;
		}
		const bool bFresh = Frame.bFreshMap || !Map;
		if (!Map)
		{
			Map = Flat(WildFirePlan::MapTexels, PF_FloatRGBA, TEXT("WildFire.Map"));
			AddClearUAVPass(Graph, Out(Map), 0.0f);
		}
		const FRDGTextureRef Next = Flat(WildFirePlan::MapTexels, PF_FloatRGBA, TEXT("WildFire.Map"));
		Pass(EWildFireKernel::Map, FIntVector(WildFirePlan::MapTexels, WildFirePlan::MapTexels, 1), [&](FWildFireParameters& P)
		{
			P.Dt = Frame.MapStep;
			P.Fresh = bFresh ? 1 : 0;
			P.Shift = FIntVector(Frame.MapShift.X, Frame.MapShift.Y, 0);
			P.MapIn = Map;
			P.CellsIn = Cells;
			P.OutMap = Out(Next);
		});
		Map = Next;
		TellBodies();
		const FIntVector Coarse(WildFirePlan::ReachTexels, WildFirePlan::ReachTexels, 1);
		const FRDGTextureRef High = Flat(Coarse.X, PF_FloatRGBA, TEXT("WildFire.High"));
		Pass(EWildFireKernel::Reach, Coarse, [&](FWildFireParameters& P)
		{
			P.MapIn = Map;
			P.OutMap = Out(High);
		});
		Reach = Flat(Coarse.X, PF_FloatRGBA, TEXT("WildFire.Reach"));
		Pass(EWildFireKernel::ReachOver, Coarse, [&](FWildFireParameters& P)
		{
			P.ReachIn = High;
			P.OutMap = Out(Reach);
		});
		Graph.QueueTextureExtraction(Map, &KeptMap);
		Graph.QueueTextureExtraction(Reach, &KeptReach);
	}

	void FWildFireRun::OpenAll(bool bWalls)
	{
		const FRDGTextureRef Stone = Volume(0, PF_R32_FLOAT, TEXT("WildFire.Walls"));
		if (bWalls && Solids)
		{
			Pass(EWildFireKernel::Walls, Grid, [&](FWildFireParameters& P)
			{
				P.Shift = Frame.SolidsShift;
				P.Bytes = Graph.CreateSRV(Solids);
				P.OutR = Out(Stone);
			});
		}
		else
		{
			AddClearUAVPass(Graph, Out(Stone), 0.0f);
		}
		for (int32 L = 0; L < WildFirePlan::Levels; ++L)
		{
			Open[L] = Volume(L, PF_FloatRGBA, TEXT("WildFire.Open"));
			Pass(L == 0 ? EWildFireKernel::Open : EWildFireKernel::OpenDown, At(L), [&](FWildFireParameters& P)
			{
				P.Walls = L == 0 ? Stone : nullptr;
				P.OpenIn = L == 0 ? nullptr : Open[L - 1];
				P.OutA = Out(Open[L]);
			});
		}
	}

	void FWildFireRun::Settle()
	{
		// The pressure that keeps the air its room: from the finest grid down to the coarsest and up again.
		FRDGTextureRef Press[WildFirePlan::Levels];
		FRDGTextureRef Want[WildFirePlan::Levels];
		FRDGTextureRef Left[WildFirePlan::Levels];
		for (int32 L = 0; L < WildFirePlan::Levels; ++L)
		{
			Press[L] = Volume(L, PF_R32_FLOAT, TEXT("WildFire.Press"));
			Want[L] = Volume(L, PF_R32_FLOAT, TEXT("WildFire.Want"));
			Left[L] = Volume(L, PF_R32_FLOAT, TEXT("WildFire.Left"));
		}
		const auto On = [this](FWildFireParameters& P, int32 L)
		{
			P.Size = At(L);
			P.Cell = Numbers.Cell * static_cast<float>(1 << L);
		};
		const auto Smooth = [&](int32 L, int32 Times)
		{
			for (int32 I = 0; I < Times * 2; ++I)
			{
				Pass(EWildFireKernel::Smooth, At(L), [&](FWildFireParameters& P)
				{
					On(P, L);
					P.Turn = I & 1;
					P.OpenIn = Open[L];
					P.WantIn = Want[L];
					P.Press = Out(Press[L]);
				});
			}
		};
		Pass(EWildFireKernel::Want, Grid, [&](FWildFireParameters& P)
		{
			P.VelIn = Vel;
			P.OpenIn = Open[0];
			P.OutR = Out(Want[0]);
		});
		AddClearUAVPass(Graph, Out(Press[0]), 0.0f);
		constexpr int32 Last = WildFirePlan::Levels - 1;
		for (int32 L = 0; L < Last; ++L)
		{
			Smooth(L, 2);
			Pass(EWildFireKernel::Left, At(L), [&](FWildFireParameters& P)
			{
				On(P, L);
				P.OpenIn = Open[L];
				P.WantIn = Want[L];
				P.Press = Out(Press[L]);
				P.OutR = Out(Left[L]);
			});
			Pass(EWildFireKernel::Down, At(L + 1), [&](FWildFireParameters& P)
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
			Pass(EWildFireKernel::Up, At(L), [&](FWildFireParameters& P)
			{
				On(P, L);
				P.OpenIn = Open[L];
				P.Walls = Open[L + 1];
				P.WantIn = Press[L + 1];
				P.Press = Out(Press[L]);
			});
			Smooth(L, 2);
		}
		const FRDGTextureRef Next = Four(TEXT("WildFire.Vel"));
		Pass(EWildFireKernel::Settle, Grid, [&](FWildFireParameters& P)
		{
			P.VelIn = Vel;
			P.OpenIn = Open[0];
			P.Press = Out(Press[0]);
			P.OutA = Out(Next);
		});
		Vel = Next;
	}

	void FWildFireRun::Step(float Dt)
	{
		Numbers.Dt = Dt;
		// Carried along, there and back again, and what that lost put right.
		const FRDGTextureRef VelOn = Four(TEXT("WildFire.VelOn"));
		const FRDGTextureRef GasOn = Four(TEXT("WildFire.GasOn"));
		const FRDGTextureRef VelBack = Four(TEXT("WildFire.VelBack"));
		const FRDGTextureRef GasBack = Four(TEXT("WildFire.GasBack"));
		for (int32 I = 0; I < 2; ++I)
		{
			Pass(EWildFireKernel::Carry, Grid, [&](FWildFireParameters& P)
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
		const FRDGTextureRef Moved = Four(TEXT("WildFire.Vel"));
		const FRDGTextureRef Mixed = Four(TEXT("WildFire.Gas"));
		Pass(EWildFireKernel::PutRight, Grid, [&](FWildFireParameters& P)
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
		const FRDGTextureRef Curl = Four(TEXT("WildFire.Curl"));
		Pass(EWildFireKernel::Curl, Grid, [&](FWildFireParameters& P)
		{
			P.VelIn = Moved;
			P.OutA = Out(Curl);
		});
		Vel = Four(TEXT("WildFire.Vel"));
		Gas = Four(TEXT("WildFire.Gas"));
		Pass(EWildFireKernel::Burn, Grid, [&](FWildFireParameters& P)
		{
			P.OpenIn = Open[0];
			P.VelIn = Moved;
			P.GasIn = Mixed;
			P.CurlIn = Curl;
			P.MapIn = Map;
			P.ReachIn = Reach;
			P.OutA = Out(Vel);
			P.OutB = Out(Gas);
		});
		Settle();
	}

	void FWildFireRun::Show(FRDGTextureRef Look, int32 Spread)
	{
		// The flames as lamps, a quarter as fine, their light spread a few cells further each time.
		constexpr int32 Quarter = 2;
		const FRDGTextureRef Lamp = Volume(Quarter, PF_R32_FLOAT, TEXT("WildFire.Lamp"));
		Pass(EWildFireKernel::Lamp, At(Quarter), [&](FWildFireParameters& P)
		{
			P.GasIn = Gas;
			P.OpenIn = Open[0];
			P.ReachIn = Reach;
			P.OutR = Out(Lamp);
		});
		FRDGTextureRef Glow = Lamp;
		for (int32 I = 0; I < Spread; ++I)
		{
			const FRDGTextureRef Next = Volume(Quarter, PF_R32_FLOAT, TEXT("WildFire.Glow"));
			Pass(EWildFireKernel::Glow, At(Quarter), [&](FWildFireParameters& P)
			{
				P.GasIn = Gas;
				P.OpenIn = Open[0];
				P.WantIn = Lamp;
				P.LampIn = Glow;
				P.OutR = Out(Next);
			});
			Glow = Next;
		}
		Pass(EWildFireKernel::Show, Grid, [&](FWildFireParameters& P)
		{
			P.GasIn = Gas;
			P.OpenIn = Open[0];
			P.LampIn = Glow;
			P.OutA = Out(Look);
		});
	}

	void FWildFireRun::Box(WildFirePlan::EBox Which, const FWildFireBoxWork& Work, FWildFireKept& Kept, FRDGTextureRef Look)
	{
		if (Work.Steps.IsEmpty() || !Map || !Reach || !Look)
		{
			return;
		}
		const WildFirePlan::FBoxSize& Plan = Which == WildFirePlan::EBox::Near ? WildFirePlan::Near : Which == WildFirePlan::EBox::Stock ? WildFirePlan::Stock : WildFirePlan::Smoke;
		const bool bNear = Which == WildFirePlan::EBox::Near;
		Grid = FIntVector(Plan.X, Plan.Y, Plan.Z);
		Common(Which);
		Numbers.Size = Grid;
		Numbers.Box = FVector3f(Grid);
		Numbers.Cell = Plan.Cell;
		Numbers.Low = Work.Low;
		if (bNear)
		{
			TellBodies();
		}
		const bool bFresh = Work.bFresh || !Kept.Vel.IsValid();
		const bool bMoved = Work.Shift != FIntVector::ZeroValue;
		// The near box's walls are laid anew every frame it works: it moves, people walk through it, and it costs next to nothing.
		if (bFresh || bNear)
		{
			OpenAll(bNear);
		}
		else
		{
			for (int32 L = 0; L < WildFirePlan::Levels; ++L)
			{
				Open[L] = Graph.RegisterExternalTexture(Kept.Open[L]);
			}
		}
		if (bFresh)
		{
			Vel = Four(TEXT("WildFire.Vel"));
			Gas = Four(TEXT("WildFire.Gas"));
			AddClearUAVPass(Graph, Out(Vel), 0.0f);
			AddClearUAVPass(Graph, Out(Gas), 0.0f);
		}
		else
		{
			Vel = Graph.RegisterExternalTexture(Kept.Vel);
			Gas = Graph.RegisterExternalTexture(Kept.Gas);
		}
		if (bFresh || bMoved)
		{
			const FRDGTextureRef NewVel = Four(TEXT("WildFire.Vel"));
			const FRDGTextureRef NewGas = Four(TEXT("WildFire.Gas"));
			Pass(EWildFireKernel::Move, Grid, [&](FWildFireParameters& P)
			{
				P.Shift = Work.Shift;
				P.Fresh = bFresh ? 1 : 0;
				P.VelIn = Vel;
				P.GasIn = Gas;
				P.OutA = Out(NewVel);
				P.OutB = Out(NewGas);
			});
			Vel = NewVel;
			Gas = NewGas;
		}
		int32 Moment = Frame.Moment;
		for (const float Dt : Work.Steps)
		{
			Step(Dt);
			if (Which == WildFirePlan::EBox::Stock)
			{
				Pass(EWildFireKernel::Keep, Grid, [&](FWildFireParameters& P)
				{
					P.Shift = FIntVector((Moment % WildFirePlan::AcrossX) * Grid.X, (Moment / WildFirePlan::AcrossX) * Grid.Y, 0);
					P.GasIn = Gas;
					P.OutA = Out(Look);
				});
				Moment = (Moment + 1) % WildFirePlan::Moments;
			}
		}
		if (Which != WildFirePlan::EBox::Stock)
		{
			Show(Look, bNear ? 8 : 16);
		}
		Graph.QueueTextureExtraction(Vel, &Kept.Vel);
		Graph.QueueTextureExtraction(Gas, &Kept.Gas);
		for (int32 L = 0; L < WildFirePlan::Levels && (bFresh || bNear); ++L)
		{
			Graph.QueueTextureExtraction(Open[L], &Kept.Open[L]);
		}
	}
}

struct FWildFireGpu::FHeld
{
	FWildFireKept Boxes[3];
	TRefCountPtr<IPooledRenderTarget> Map;
	TRefCountPtr<IPooledRenderTarget> Cells;
	TRefCountPtr<IPooledRenderTarget> Reach;
	TRefCountPtr<FRDGPooledBuffer> Solids;
};

FWildFireGpu::FWildFireGpu() : Held(MakeShared<FHeld, ESPMode::ThreadSafe>())
{
}

FWildFireGpu::~FWildFireGpu()
{
	// Its textures go where they are used, once nothing draws with them any more.
	ENQUEUE_RENDER_COMMAND(WildFireDone)([Keep = MoveTemp(Held)](FRHICommandListImmediate&) mutable { Keep.Reset(); });
}

bool FWildFireGpu::IsSupported()
{
	return GMaxRHIFeatureLevel >= ERHIFeatureLevel::SM5 && GIsRHIInitialized && !IsRunningCommandlet();
}

UTextureRenderTargetVolume* FWildFireGpu::MakeVolume(UObject* Outer, const FIntVector& Size)
{
	UTextureRenderTargetVolume* Target = NewObject<UTextureRenderTargetVolume>(Outer ? Outer : GetTransientPackage(), NAME_None, RF_Transient);
	Target->bCanCreateUAV = true;
	Target->ClearColor = FLinearColor::Transparent;
	Target->bForceLinearGamma = true;
	Target->SRGB = false;
	Target->Init(static_cast<uint32>(Size.X), static_cast<uint32>(Size.Y), static_cast<uint32>(Size.Z), PF_R8G8B8A8);
	Target->UpdateResourceImmediate(true);
	return Target;
}

UTextureRenderTarget2D* FWildFireGpu::MakeFlat(UObject* Outer, int32 Across)
{
	UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(Outer ? Outer : GetTransientPackage(), NAME_None, RF_Transient);
	Target->bCanCreateUAV = true;
	Target->ClearColor = FLinearColor::Transparent;
	Target->bAutoGenerateMips = false;
	Target->Filter = TF_Bilinear;
	Target->AddressX = TA_Clamp;
	Target->AddressY = TA_Clamp;
	Target->InitCustomFormat(static_cast<uint32>(Across), static_cast<uint32>(Across), PF_FloatRGBA, true);
	Target->UpdateResourceImmediate(true);
	return Target;
}

void FWildFireGpu::Send(FWildFireFrame&& Frame, const FWildFireLooks& Looks)
{
	const auto ResourceOf = [](UTextureRenderTarget* Target) { return Target ? Target->GameThread_GetRenderTargetResource() : nullptr; };
	FTextureRenderTargetResource* const Targets[5] = {ResourceOf(Looks.Near), ResourceOf(Looks.Stock), ResourceOf(Looks.Smoke), ResourceOf(Looks.Map), ResourceOf(Looks.Reach)};
	for (const FTextureRenderTargetResource* Target : Targets)
	{
		if (!Target)
		{
			return;
		}
	}
	ENQUEUE_RENDER_COMMAND(WildFireWork)([Keep = Held, Frame = MoveTemp(Frame), Near = Targets[0], Stock = Targets[1], Smoke = Targets[2], Map = Targets[3], Reach = Targets[4]](FRHICommandListImmediate& RHICmdList)
	{
		FRHITexture* const Rhi[5] = {Near->GetTextureRHI(), Stock->GetTextureRHI(), Smoke->GetTextureRHI(), Map->GetTextureRHI(), Reach->GetTextureRHI()};
		for (const FRHITexture* Texture : Rhi)
		{
			if (!Texture)
			{
				return;
			}
		}
		FRDGBuilder Builder(RHICmdList, RDG_EVENT_NAME("WildFire"));
		{
			RDG_EVENT_SCOPE_STAT(Builder, WildFireStat, "WildFire");
			RDG_GPU_STAT_SCOPE(Builder, WildFireStat);
			const TCHAR* const Names[5] = {TEXT("WildFire.NearLook"), TEXT("WildFire.StockLook"), TEXT("WildFire.SmokeLook"), TEXT("WildFire.MapLook"), TEXT("WildFire.ReachLook")};
			FRDGTextureRef Seen[5];
			for (int32 I = 0; I < 5; ++I)
			{
				Seen[I] = RegisterExternalTexture(Builder, Rhi[I], Names[I]);
			}
			FWildFireRun Run(Builder, Frame);
			if (!Frame.Solids.IsEmpty())
			{
				Run.Solids = CreateStructuredBuffer(Builder, TEXT("WildFire.Solids"), sizeof(uint32), Frame.Solids.Num(), Frame.Solids.GetData(), Frame.Solids.Num() * sizeof(uint32));
				Builder.QueueBufferExtraction(Run.Solids, &Keep->Solids);
			}
			else if (Keep->Solids.IsValid())
			{
				Run.Solids = Builder.RegisterExternalBuffer(Keep->Solids);
			}
			Run.MapStep(Keep->Map, Keep->Cells, Keep->Reach);
			Run.Box(WildFirePlan::EBox::Near, Frame.Near, Keep->Boxes[0], Seen[0]);
			Run.Box(WildFirePlan::EBox::Stock, Frame.Stock, Keep->Boxes[1], Seen[1]);
			Run.Box(WildFirePlan::EBox::Smoke, Frame.Smoke, Keep->Boxes[2], Seen[2]);
			if (Run.Map && Run.Reach)
			{
				AddCopyTexturePass(Builder, Run.Map, Seen[3]);
				AddCopyTexturePass(Builder, Run.Reach, Seen[4]);
			}
			for (const FRDGTextureRef Texture : Seen)
			{
				Builder.SetTextureAccessFinal(Texture, ERHIAccess::SRVMask);
			}
		}
		Builder.Execute();
	});
}
