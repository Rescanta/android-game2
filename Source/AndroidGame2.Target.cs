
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
	}
}
