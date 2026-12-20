#include "Ally/AllyLook.h"

#include "Game/DayCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/LakeWorld.h"

UMaterialInstanceDynamic* AllyLook::SunProofSkin(UObject* Outer, UMaterialInterface* Base, const UWorld* World)
{
	if (!Base)
	{
		return nullptr;
	}
	float Day = 1.f;
	if (const ALakeWorld* Lake = World ? ALakeWorld::Find(World) : nullptr; Lake && Lake->GetSunStage() != INDEX_NONE)
	{
		Day = DayRules::UnlitBrightness(DayRules::Stage(Lake->GetSunStage()));
	}
	UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, Outer);
	D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(LitShare, LitShare, LitShare, 1.f));
	D->SetScalarParameterValue(TEXT("Glow"), GlowFor(Day));
	D->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	return D;
}
