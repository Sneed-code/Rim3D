using System.IO;
using UnrealBuildTool;

// Editor-only tools: commandlets that make generated assets (docs/design/looks.md).
public class Rim3DEditor : ModuleRules
{
	public Rim3DEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "UnrealEd", "PhysicsUtilities", "AssetTools", "AssetRegistry",
			"Json", "MeshDescription", "SkeletalMeshDescription", "StaticMeshDescription", "RigLogicModule", "MaterialEditor", "ImageCore", "RHI", "InterchangePipelines", "InterchangeCore", "ImageWrapper",
			"Rim3D",
			// BreakArt: the pre-broken models (docs/design/breakage.md).
			"GeometryCollectionEngine", "Chaos", "ChaosSolverEngine",
			// SolidShapes: convex pieces from each building model (docs/design/solids.md), defs read through the sim.
			"GeometryCore", "PhysicsCore", "ColonySim",
		});
		// PawnFaces: faces from the MetaHuman Creator presets, and its grooms (an editor-only plugin in Rim3D.uproject).
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"MetaHumanCharacter", "MetaHumanCharacterEditor", "MetaHumanCoreTech", "MetaHumanCoreTechLib", "HairStrandsCore", "Projects",
			// MakeHumanArt: the IK rig and retargeter for imported MakeHuman characters.
			"IKRig", "IKRigEditor", "Slate", "SlateCore",
		});
		// SuitArt: levels of detail onto an imported suit (USkeletalMeshEditorSubsystem).
		PrivateDependencyModuleNames.Add("SkeletalMeshEditor");
		// LiveFireArt: copies of the Niagara Fluids gas templates (docs/design/live-fire.md).
		PrivateDependencyModuleNames.AddRange(new string[] { "Niagara", "NiagaraCore", "NiagaraEditor" });
		// PawnLooks.h: names shared with the game module.
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "Rim3D"));
	}
}
