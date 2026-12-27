using UnrealBuildTool;

// Makes the three materials the fire is drawn with (WildFireArtCommandlet.h).
public class WildFireEditor : ModuleRules
{
	public WildFireEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UnrealEd", "AssetTools", "MaterialEditor", "RenderCore", "RHI", "WildFire" });
	}
}
