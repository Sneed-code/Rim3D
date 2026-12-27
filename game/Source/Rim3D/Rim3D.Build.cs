using UnrealBuildTool;

public class Rim3D : ModuleRules
{
	public Rim3D(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		// Smaller unity files (default 384 KB of source each): one compiler process took 8-9 GB on the big ones and three
		// at once ran sneed's PC out of RAM (2026-12-15). Smaller blobs also mean less recompiling after a small change.
		NumIncludedBytesPerUnityCPPOverride = 192 * 1024;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ColonySim", "LiveGas", "WildFire" });

		// The bridge's speed keys (SimSubsystem.cpp).
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// The overseer's panels (OverseerSubsystem.cpp): Dear ImGui, plugin in game/Plugins/ImGui (assets/manifest.json).
		PrivateDependencyModuleNames.Add("ImGui");

		// The clipboard (QuestTuningSubsystem.cpp): FPlatformApplicationMisc.
		PrivateDependencyModuleNames.Add("ApplicationCore");

		// Pawn animation (PawnAnimInstance.cpp): motion matching and the blend stack, all native.
		PrivateDependencyModuleNames.AddRange(new string[] { "AnimGraphRuntime", "BlendStack", "Chooser", "PoseSearch" });

		// Seeded hair styles and beards (PawnActor.cpp): groom components.
		PrivateDependencyModuleNames.Add("HairStrandsCore");

		// MakeHuman characters (docs/design/makehuman.md): their retargeters.
		PrivateDependencyModuleNames.Add("IKRig");

		// The character creator's animation panel (SmokeTestCreator.cpp): finds the clips.
		PrivateDependencyModuleNames.Add("AssetRegistry");

		// Terrain and plants (TerrainSubsystem.cpp): chunk meshes, and plant meshes made at run time.
		PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "StaticMeshDescription" });

		// Smoke tests (SmokeTest.cpp).
		PrivateDependencyModuleNames.AddRange(new string[] { "AIModule", "ProceduralMeshComponent", "Json", "RenderCore", "RHI" });

		// Sound (V20): the procedural voice waves.
		PrivateDependencyModuleNames.Add("AudioExtensions");

		// The title stage (TitleStage.cpp): reads its planet and galaxy maps (PNGs from tools/title_art.py).
		PrivateDependencyModuleNames.Add("ImageWrapper");

		// Ragdoll rest (PawnActor.cpp UpdateRagdollRest): FBodyInstanceCore::ShouldInstanceSimulatingPhysics.
		PrivateDependencyModuleNames.Add("PhysicsCore");
		// Realistic breaking: pre-broken models as Chaos geometry collections (docs/design/breakage.md).
		PrivateDependencyModuleNames.AddRange(new string[] { "GeometryCollectionEngine", "Chaos", "ChaosSolverEngine" });
		// Live gas-simulation fireballs from the NiagaraFluids plugin's templates (docs/design/blast-draw.md "Simulated fire").
		PrivateDependencyModuleNames.Add("Niagara");
	}
}
