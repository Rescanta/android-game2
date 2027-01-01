
using System.IO;
using UnrealBuildTool;

public class AndroidGame2 : ModuleRules
{
	public AndroidGame2(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ProceduralMeshComponent", "AIModule", "RHI", "RenderCore" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Sockets", "NetCore", "Slate", "SlateCore", "EOSShared", "EOSSDK" }); // EOS: multiplayer over the internet, Net/InternetPlay; (Slate: the phone's own keyboard, UI/PhoneKeyboard)

		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.Add("Launch");
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "Audio", "CustomMusic_UPL.xml"));
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "Store", "RateApp_UPL.xml"));
			if (Target.Name == "AndroidGame2Store")
			{
				// Google Play payments (Store/StoreBilling.h): only in the store version.
				AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "Store", "Store_UPL.xml"));
			}
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
