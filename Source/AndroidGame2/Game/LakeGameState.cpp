#include "Game/LakeGameState.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

void ALakeGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALakeGameState, bMulti);
	DOREPLIFETIME(ALakeGameState, bWaiting);
	DOREPLIFETIME(ALakeGameState, bGameOver);
	DOREPLIFETIME(ALakeGameState, bWaveCleared);
	DOREPLIFETIME(ALakeGameState, Level);
	DOREPLIFETIME(ALakeGameState, Kills);
	DOREPLIFETIME(ALakeGameState, BestKills);
	DOREPLIFETIME(ALakeGameState, Players);
}

const ALakeGameState* ALakeGameState::Get(const UWorld* World)
{
	return World ? World->GetGameState<ALakeGameState>() : nullptr;
}
