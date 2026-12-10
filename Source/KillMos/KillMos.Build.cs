using System.IO;
using UnrealBuildTool;
public class KillMos : ModuleRules
{
    public KillMos(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateIncludePaths.Add(ModuleDirectory);
        // Source is grouped by role. Headers are included by file name from any folder.
        //   Core      game mode, player, HUD, interactable props, text, settings
        //   Quest     quest flow and placeable authoring actors (talk, doors, arrivals, companions)
        //   World     shared villa layout and neighbourhood hours
        //   Phone     phone documents and messages
        //   Days/*    one folder per weekday's gimmick
        //   Tests     scripted review driver
        foreach (string Folder in new[] { "Core", "Quest", "World", "Phone", "Days/Sunday", "Days/Monday", "Days/Tuesday", "Days/Wednesday" })
            PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, Folder));
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "SlateCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "AudioMixer", "Slate", "Json", "RHI", "ProceduralMeshComponent" });
        RuntimeDependencies.Add("$(ProjectDir)/Config/StoryStages.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Config/StoryText.csv", StagedFileType.NonUFS);
        if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
    }
}
