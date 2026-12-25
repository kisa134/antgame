using UnrealBuildTool;

public class AntKitchen : ModuleRules
{
	public AntKitchen(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Small module: compile files separately so per-file helper names never collide.
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "AIModule", "NetCore", "PhysicsCore", "OnlineSubsystem", "OnlineSubsystemUtils", "Slate", "SlateCore", "ProceduralMeshComponent", "Niagara", "RenderCore", "RHI", "MoviePlayer", "Chaos", "Json", "JsonUtilities", "CoreOnline", "MediaAssets", "Media", "AudioMixer", "PlaytestKit", "HairStrandsCore"
		});
		PrivateDependencyModuleNames.Add("MeshDescription");   // AntArtTools: LODs of the hero props from their own meshes (editor import)
		DynamicallyLoadedModuleNames.Add("OnlineSubsystemSteam");
	}
}
