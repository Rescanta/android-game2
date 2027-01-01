#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "GunsLocalPlayer.generated.h"

/** Multiplayer: strangers may play together, so the other phone is told "Player" and not Unreal's default, the phone's own name + id. */
UCLASS()
class UGunsLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetNickname() const override { return TEXT("Player"); }
};
