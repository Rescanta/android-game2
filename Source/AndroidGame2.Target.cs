
using UnrealBuildTool;
using System.Collections.Generic;

public class AndroidGame2Target : TargetRules
{
	public AndroidGame2Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("AndroidGame2");

		// Smaller game: Unreal links ~290 plugins by default (Niagara, PCG, hair, MetaSounds ...); the phone gets only what the
		// game uses (the editor keeps them all). A new feature that needs another plugin must be added here too.
		bAllowEnginePluginsEnabledByDefault = false;
		EnablePlugins.AddRange(new string[]
		{
			"EnhancedInput", // the controls
			"ACLPlugin", // unpacks the models' animations
			"AndroidDeviceProfileSelector", // picks our settings per phone (Config/DefaultDeviceProfiles.ini)
			"OnlineSubsystemUtils", // IpNetDriver: the two-phone survival
			"OnlineSubsystem",
			"OnlineSubsystemNull",
			"OnlineServices", // (the net driver's module links it)
			"AndroidPermission", // the engine's own Android code calls it
		});
	}
}
