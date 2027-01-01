#pragma once

#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Player/FPSCharacter.h"

/** Whom an ally goes with. Two players (Castle Defence over Wi-Fi): one ally for each, both with the one still standing. */
namespace AllyPlayers
{
	inline AFPSCharacter* Lead(const UWorld* World, int32 Ally)
	{
		TArray<AFPSCharacter*, TInlineAllocator<2>> Living;
		AFPSCharacter* Anybody = nullptr;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (AFPSCharacter* P = It->Get() ? Cast<AFPSCharacter>(It->Get()->GetPawn()) : nullptr)
			{
				Anybody = Anybody ? Anybody : P;
				if (!P->IsDead())
				{
					Living.Add(P);
				}
			}
		}
		return Living.Num() > 0 ? Living[Ally % Living.Num()] : Anybody;
	}

	/** Shots and looks of an ally go through every player. */
	inline void Ignore(const UWorld* World, FCollisionQueryParams& Params)
	{
		for (TActorIterator<AFPSCharacter> It(World); It; ++It)
		{
			Params.AddIgnoredActor(*It);
		}
	}
}
