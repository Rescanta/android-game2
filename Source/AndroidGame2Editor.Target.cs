
using UnrealBuildTool;
using System.Collections.Generic;

public class AndroidGame2EditorTarget : TargetRules
{
	public AndroidGame2EditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("AndroidGame2");
	}
}
