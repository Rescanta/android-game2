using UnrealBuildTool;

/** The Google Play version (tools/build-aab.sh): day lock + payments, no cheat codes. The phone build is AndroidGame2. */
public class AndroidGame2StoreTarget : AndroidGame2Target
{
	public AndroidGame2StoreTarget(TargetInfo Target) : base(Target)
	{
		ProjectDefinitions.Add("GUNS_STORE_BUILD=1");
	}
}
