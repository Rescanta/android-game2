#pragma once

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "Player/WeaponPickup.h"
#include "World/CastleSupply.h"
#include "World/GrandCastleNav.h"
#include "World/LakeWorld.h"

/**
 * Somebody who plays the GRAND CASTLE's survival the way a person does: sees only what is in front of them (and the map's red
 * dots near by), needs time to react, turns at a limited speed, aims a little off, keeps away from what comes close, fetches
 * things. How well they do all that is the skill. Used to see how long people survive (GrandSurvival.Balance).
 */
namespace GrandSurvivalBot
{
	struct FSkill
	{
		const TCHAR* Name;
		float React;       // s from seeing something to doing something about it
		float TurnSpeed;   // degrees/s
		float AimOff;      // degrees, how far off the aim wanders
		float KeepAway;    // of the distance an expert keeps
		float Plans;       // metres: goes for things to take this far away
		float HeadShare;   // of the enemies aimed at the head
		float GrenadeEvery; // s
		bool bStrafes;     // moves while shooting
	};
	inline const FSkill Skills[] = {
		{ TEXT("beginner"), 0.75f, 110.f, 3.6f, 0.45f, 25.f, 0.05f, 60.f, false },
		{ TEXT("average"),  0.50f, 180.f, 2.4f, 0.70f, 45.f, 0.15f, 30.f, true },
		{ TEXT("good"),     0.35f, 270.f, 1.5f, 0.90f, 80.f, 0.35f, 15.f, true },
		{ TEXT("expert"),   0.25f, 400.f, 0.9f, 1.00f, 140.f, 0.60f, 9.f, true },
	};

	struct FGame
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		ALakeGameMode* GM = nullptr;
		APlayerController* PC = nullptr;
		AFPSCharacter* Player = nullptr;
		float Dt = 1.f / 30.f;

		explicit FGame(int32 Seed = 0)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("GrandSurvivalWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
			FURL URL;
			URL.AddOption(TEXT("GrandCastle"));
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Lake = World->SpawnActor<ALakeWorld>();
			GM = World->GetAuthGameMode<ALakeGameMode>();
			PC = World->SpawnActor<APlayerController>();
			if (GM && PC)
			{
				PC->SetAsLocalPlayerController(); // (or the body would not move at all)
				GM->SetRandomSeed(Seed);
				AFPSCharacter* First = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform());
				PC->Possess(First);
				GM->StartNewGame(false);
				Player = Cast<AFPSCharacter>(PC->GetPawn());
			}
		}
		~FGame()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(int32 Frames = 1)
		{
			for (int32 i = 0; i < Frames; ++i)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, Dt);
			}
		}
		FVector FeetM(const APawn* P) const { return Lake->ToMetres(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight())); }
		FVector AtCm(const FVector& M) const { return Lake->GetActorLocation() + M * 100.f; }
		void PutPlayer(const FVector& FeetOnFloorM) const
		{
			Player->SetActorLocation(AtCm(FeetOnFloorM) + FVector(0, 0, Player->GetSimpleCollisionHalfHeight() + 3.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
	};

	struct FBot
	{
		FGame& G;
		FSkill Skill;
		int32 Floor;           // the storey they mean to play on
		FRandomStream Rng;
		double Hurt[GrandSurvival::NumFoes + 1] = {}; // by whom (health)
		int32 Taken[int32(GrandSurvival::ESupply::Count)] = {};

		FBot(FGame& InG, const FSkill& InSkill, int32 InFloor, int32 Seed) : G(InG), Skill(InSkill), Floor(InFloor), Rng(Seed) {}

		struct FSeen { float Since = -1.f; float Last = -100.f; bool bHead = false; };
		TMap<TWeakObjectPtr<AEnemyBase>, FSeen> Seen;
		TWeakObjectPtr<AEnemyBase> Target;
		float LookIn = 0.f, Now = 0.f, GrenadeIn = 15.f, ChooseIn = 0.f, SideFor = 0.f, Side = 1.f, OffIn = 0.f, SwitchIn = 0.f;
		FVector2D Off = FVector2D::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		bool bGoal = false;
		FVector2D Flee = FVector2D::ZeroVector;
		float LastHealth = 0.f, HurtAt = -100.f, HurtSince = -100.f; // (it tells what it is doing while it is being hurt)
		bool bTalks = FParse::Param(FCommandLine::Get(), TEXT("grandbotlog"));

		static float Keep(GrandSurvival::EFoe Kind)
		{
			using GrandSurvival::EFoe;
			switch (Kind)
			{
			case EFoe::Bomber: return 9.f;
			case EFoe::Giant: return 9.f;
			case EFoe::Axe: return 11.f;
			case EFoe::Fire: return 13.f;
			case EFoe::Brute: return 8.f;
			case EFoe::Archer: return 0.f;
			case EFoe::Thief: return 0.f;
			default: return 6.f;
			}
		}

		void PickWeapon(float Metres, bool bCrowd)
		{
			// The strongest gun that has bullets and suits the distance; the pistol else.
			FArsenal& A = G.Player->GetArsenalMutable();
			int32 Best = INDEX_NONE;
			float BestValue = -1.f;
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				const EWeapon W = A.GetWeaponInSlot(i);
				if (A.IsSlotEmpty(i) || W == EWeapon::Knife || A.StateOfSlot(i).TotalAmmo() <= 0)
				{
					continue;
				}
				float V = 1.f;
				switch (W)
				{
				case EWeapon::Shotgun: V = Metres < 12.f ? 3.f : 0.5f; break;
				case EWeapon::Rifle: V = 2.5f; break;
				case EWeapon::Sniper: V = 2.4f; break;
				case EWeapon::MachineGun: V = 4.f; break;
				case EWeapon::Shock: V = Metres < 14.f ? (bCrowd ? 3.5f : 2.2f) : 0.f; break;
				case EWeapon::Laser: V = 5.f; break;
				case EWeapon::Blaster: V = Metres > 6.f ? 4.5f : 0.f; break;
				case EWeapon::Rocket: V = Metres > 8.f && bCrowd ? 6.f : 0.f; break;
				default: break;
				}
				if (A.StateOfSlot(i).IsReloading() || A.StateOfSlot(i).Ammo == 0)
				{
					V *= 0.5f;
				}
				if (i == A.GetSlot())
				{
					V *= 1.3f;
				}
				if (V > BestValue)
				{
					BestValue = V;
					Best = i;
				}
			}
			if (Best != INDEX_NONE && Best != A.GetSlot() && SwitchIn <= 0.f)
			{
				G.Player->SelectSlot(Best);
				SwitchIn = 0.8f + Skill.React;
			}
		}

		/** Something worth fetching: the way to it (metres) against how much it is wanted now. */
		void ChooseGoal(const FVector& Me, FGrandCastleNav& Nav)
		{
			using GrandSurvival::ESupply;
			bGoal = false;
			const int32 Here = GrandCastleLayout::FloorIndexAtZ(Me.Z);
			if (Here != Floor)
			{
				// Up (or down) to the storey they want to play on: the nearest hall of it there is a way to.
				float Least = 1e9f;
				TArray<FVector2D> Places;
				for (const GrandCastleLayout::FRoomSpec& R : GrandCastleLayout::Rooms())
				{
					if (R.Floor == Floor)
					{
						Places.Add(R.Center());
					}
				}
				if (Floor == GrandCastleLayout::RoofFloorIndex)
				{
					Places = { { -45.f, -15.f }, { -45.f, 15.f }, { 45.f, -15.f }, { 45.f, 15.f } };
				}
				for (const FVector2D& At : Places)
				{
					FVector P;
					if (Nav.NearestFree(At, Floor, false, P))
					{
						const float Way = Nav.WalkMetres(Me, P);
						if (Way >= 0.f && Way < Least)
						{
							Least = Way;
							Goal = P;
							bGoal = true;
						}
					}
				}
				return;
			}
			const FArsenal& A = G.Player->GetArsenal();
			float Need = 0.f; // of ammo
			bool bGun = false;
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				const EWeapon W = A.GetWeaponInSlot(i);
				if (!A.IsSlotEmpty(i) && GrandSurvival::BoxBullets(W) > 0)
				{
					bGun = true;
					Need += FMath::Clamp(1.f - float(A.StateOfSlot(i).TotalAmmo()) / (GrandSurvival::GunBullets(W) * 1.5f), 0.f, 1.f);
				}
			}
			const float Hungry = 1.f - G.Player->GetHealth() / G.Player->GetMaxHealth();
			float Best = 0.f;
			auto Offer = [&](const FVector& At, ESupply Kind, EWeapon Gun)
			{
				if (GrandCastleLayout::FloorIndexAtZ(At.Z) != Here)
				{
					return;
				}
				float Want = 0.f;
				switch (Kind)
				{
				case ESupply::Ammo: Want = bGun ? Need : 0.f; break;
				case ESupply::Food: Want = Hungry > 0.25f ? Hungry * 2.2f : 0.f; break;
				case ESupply::Grenades: Want = G.Player->GetGrenades() < 7 ? 0.45f : 0.f; break;
				case ESupply::Gold: Want = 0.5f; break;
				case ESupply::Fury: Want = 0.4f; break;
				case ESupply::Weapon:
				{
					const int32 Have = A.FindSlot(Gun);
					Want = Have != INDEX_NONE ? 1.f - FMath::Min(1.f, float(A.StateOfSlot(Have).TotalAmmo()) / GrandSurvival::GunBullets(Gun)) : A.FirstEmptySlot() != INDEX_NONE ? 1.6f : 0.7f;
					break;
				}
				default: break;
				}
				if (Want <= 0.05f || FVector::Dist2D(At, Me) > Skill.Plans)
				{
					return;
				}
				const float Way = Nav.WalkMetres(Me, At);
				if (Way < 0.f || Way > Skill.Plans)
				{
					return;
				}
				const float Value = Want / (Way + 12.f);
				if (Value > Best)
				{
					Best = Value;
					Goal = At;
					bGoal = true;
				}
			};
			for (const ALakeGameMode::FGrandSupply& S : G.GM->GetGrandSupplies())
			{
				if (S.Spec.Kind == ESupply::Weapon ? S.Gun.IsValid() : S.Actor.IsValid() && S.Actor->IsThere())
				{
					Offer(S.Feet, S.Spec.Kind, S.Spec.Weapon);
				}
			}
			for (const TWeakObjectPtr<ACastleSupply>& D : G.GM->GetGrandDrops())
			{
				if (D.IsValid())
				{
					Offer(G.Lake->ToMetres(D->GetActorLocation()), D->GetKind(), EWeapon::Pistol);
				}
			}
		}

		void Tick()
		{
			using GrandSurvival::EFoe;
			AFPSCharacter& P = *G.Player;
			const float Dt = G.Dt;
			Now += Dt;
			LookIn -= Dt;
			ChooseIn -= Dt;
			GrenadeIn -= Dt;
			SideFor -= Dt;
			OffIn -= Dt;
			SwitchIn -= Dt;
			FGrandCastleNav& Nav = G.Lake->GetGrandCastleNav();
			const FVector Me = G.FeetM(&P), Eye = P.GetPawnViewLocation();
			const FRotator View = G.PC->GetControlRotation();

			// What is seen: in front, nothing between; behind only what the map shows near by.
			if (LookIn <= 0.f)
			{
				LookIn = 0.1f;
				for (AEnemyBase* E : G.GM->GetEnemies())
				{
					if (!IsValid(E) || E->IsDead())
					{
						continue;
					}
					const FVector To = E->GetActorLocation() - Eye;
					const float Turned = FMath::Abs(FRotator::NormalizeAxis(To.Rotation().Yaw - View.Yaw));
					FHitResult Hit;
					const bool bClear = !G.World->LineTraceSingleByObjectType(Hit, Eye, E->GetActorLocation() + FVector(0, 0, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic));
					FSeen& S = Seen.FindOrAdd(E);
					if (bClear && (Turned < 48.f || To.Size() < 700.f))
					{
						if (Now - S.Last > 1.f)
						{
							S.Since = Now;
							S.bHead = Rng.FRand() < Skill.HeadShare;
						}
						S.Last = Now;
					}
				}
			}
			// The one to shoot: the nearest, bombers and archers first; not before it has been noticed.
			AEnemyBase* Best = nullptr;
			float BestScore = 1e9f;
			int32 Crowd = 0;
			for (auto It = Seen.CreateIterator(); It; ++It)
			{
				AEnemyBase* E = It.Key().Get();
				if (!E || E->IsDead())
				{
					It.RemoveCurrent();
					continue;
				}
				if (Now - It.Value().Last > 0.35f || Now - It.Value().Since < Skill.React)
				{
					continue;
				}
				const float D = FVector::Dist(E->GetActorLocation(), P.GetActorLocation()) / 100.f;
				Crowd += D < 14.f;
				const EFoe K = E->GetGrandFoe();
				float Score = D * (K == EFoe::Bomber ? 0.5f : K == EFoe::Archer ? 0.8f : K == EFoe::Thief ? 0.9f : K == EFoe::Giant || K == EFoe::Axe ? 1.3f : 1.f);
				if (E == Target.Get())
				{
					Score *= 0.7f;
				}
				if (Score < BestScore)
				{
					BestScore = Score;
					Best = E;
				}
			}
			Target = Best;

			// Where from do they press? Away from them (never into a wall or a corner), else to what is wanted.
			float Nearest = 1e9f;
			bool bBigOneNear = false;
			TArray<TPair<FVector2D, float>> Threats;
			for (AEnemyBase* E : G.GM->GetEnemies())
			{
				if (!IsValid(E) || E->IsDead() || E->GetGrandFoe() == EFoe::Thief)
				{
					continue;
				}
				const FVector F = G.FeetM(E);
				const FSeen* S = Seen.Find(E);
				const bool bKnown = S && Now - S->Last < 1.5f && Now - S->Since > Skill.React;
				const float D = FVector::Dist2D(F, Me), K = Keep(E->GetGrandFoe()) * Skill.KeepAway;
				if (FMath::Abs(F.Z - Me.Z) < 4.f && (bKnown || D < 5.f) && D < K)
				{
					Threats.Emplace(FVector2D(F), K);
					bBigOneNear |= Skill.bStrafes && bKnown && D < 6.f && (E->GetGrandFoe() == EFoe::Giant || E->GetGrandFoe() == EFoe::Axe || E->GetGrandFoe() == EFoe::Bomber);
				}
				Nearest = FMath::Min(Nearest, D);
			}
			if (ChooseIn <= 0.f)
			{
				ChooseIn = 0.6f;
				ChooseGoal(Me, Nav);
			}
			FVector2D Way = FVector2D::ZeroVector;
			const bool bWantsRun = bBigOneNear || (Threats.Num() > 0 && P.GetHealth() < 0.5f * P.GetMaxHealth()) || (bGoal && Best == nullptr);
			FVector GoalStep = Goal;
			if (bGoal)
			{
				const FGrandCastleNav::FStep St = Nav.Next(Me, Goal);
				GoalStep = St.Point;
			}
			if (Threats.Num() > 0)
			{
				float Most = -1e9f;
				FVector2D BestDir = FVector2D::ZeroVector;
				for (int32 i = 0; i < 16; ++i)
				{
					const float A = UE_TWO_PI * i / 16.f;
					const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
					float Free = 0.f;
					for (float M = 0.8f; M <= 5.6f && Nav.IsFreeAt(FVector(FVector2D(Me) + Dir * M, Me.Z)); M += 0.8f)
					{
						Free = M;
					}
					if (Free < 0.8f)
					{
						continue;
					}
					float V = Free * 0.35f;
					for (const TPair<FVector2D, float>& T : Threats)
					{
						const float D0 = FVector2D::Distance(T.Key, FVector2D(Me)), D1 = FVector2D::Distance(T.Key, FVector2D(Me) + Dir * FMath::Min(Free, 2.4f));
						V += (D1 - D0) * (1.5f + T.Value / FMath::Max(1.f, D0));
					}
					if (bGoal)
					{
						V += 1.2f * FVector2D::DotProduct(Dir, FVector2D(GoalStep - Me).GetSafeNormal());
					}
					V += 0.8f * FVector2D::DotProduct(Dir, Flee);
					if (V > Most)
					{
						Most = V;
						BestDir = Dir;
					}
				}
				Flee = BestDir;
				Way = BestDir;
			}
			else
			{
				Flee = FVector2D::ZeroVector;
				if (bGoal && (Skill.bStrafes || !Best))
				{
					Way = FVector2D(GoalStep - Me).GetSafeNormal();
				}
				else if (Best && Skill.bStrafes)
				{
					if (SideFor <= 0.f)
					{
						SideFor = Rng.FRandRange(0.7f, 1.6f);
						Side = -Side;
					}
					const FVector2D To = FVector2D(Best->GetActorLocation() - P.GetActorLocation()).GetSafeNormal();
					Way = FVector2D(-To.Y, To.X) * Side;
					if (!Nav.IsFreeAt(FVector(FVector2D(Me) + Way * 1.2f, Me.Z)))
					{
						Side = -Side;
						Way *= -1.f;
					}
				}
			}
			if (P.IsRunning() != (bWantsRun && !Way.IsNearlyZero()) && (P.IsRunning() || P.GetStamina().Energy > 0.3f))
			{
				P.ToggleRun();
			}

			// The view: to the target (a little off, wandering), else where they go.
			if (OffIn <= 0.f)
			{
				OffIn = 0.35f;
				Off = FVector2D(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f) * 0.6f) * Skill.AimOff * 1.6f;
			}
			FRotator Want = View;
			if (Best)
			{
				FVector At = Best->GetAimPoint();
				if (const AEnemyCreature* Creature = Cast<AEnemyCreature>(Best); Creature && Seen[Best].bHead)
				{
					At = Creature->GetHeadCentre();
				}
				Want = (At - Eye).Rotation();
				Want.Yaw += Off.X;
				Want.Pitch += Off.Y;
				PickWeapon(FVector::Dist(At, Eye) / 100.f, Crowd >= 3);
			}
			else if (!Way.IsNearlyZero())
			{
				Want = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.f);
			}
			else
			{
				// Nothing to do: look round.
				Want = FRotator(0.f, View.Yaw + 60.f, 0.f);
			}
			if (!Best && Now - HurtSince > Skill.React && Now - HurtAt < Skill.React + 1.5f)
			{
				// Hurt by somebody not seen: the red arrows show where from.
				float Near = 1e9f;
				for (AEnemyBase* E : G.GM->GetEnemies())
				{
					const FSeen* S = IsValid(E) && !E->IsDead() ? Seen.Find(E) : nullptr;
					const float D = S ? FVector::Dist(E->GetActorLocation(), Eye) : 1e9f;
					FHitResult Hit;
					if (D < Near && !G.World->LineTraceSingleByObjectType(Hit, Eye, E->GetActorLocation() + FVector(0, 0, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic)))
					{
						Near = D;
						Want = (E->GetActorLocation() - Eye).Rotation();
					}
				}
			}
			FRotator New = View;
			const float DYaw = FRotator::NormalizeAxis(Want.Yaw - View.Yaw), DPitch = FRotator::NormalizeAxis(Want.Pitch - View.Pitch);
			// (Smoothly: the last degrees slower, like a finger does.)
			const float MaxStep = Skill.TurnSpeed * Dt;
			New.Yaw += FMath::Clamp(DYaw * FMath::Min(1.f, 9.f * Dt / FMath::Max(0.2f, Skill.React * 2.f)), -MaxStep, MaxStep);
			New.Pitch += FMath::Clamp(DPitch * FMath::Min(1.f, 9.f * Dt / FMath::Max(0.2f, Skill.React * 2.f)), -MaxStep, MaxStep);
			G.PC->SetControlRotation(New);
			if (UCameraComponent* Camera = P.FindComponentByClass<UCameraComponent>())
			{
				Camera->SetWorldRotation(New); // (without a picture nobody turns it: it would always look level)
			}

			// Guns without auto fire: the button.
			const bool bManual = Best && !P.GetArsenal().GetSpec().CanAutoFire();
			P.SetFiring(bManual && FMath::Abs(DYaw) < 3.f && FMath::Abs(DPitch) < 3.f && FVector::Dist(Best->GetActorLocation(), Eye) > 650.f);
			if (Best && GrenadeIn <= 0.f && P.GetGrenades() > 0 && FMath::Abs(DYaw) < 6.f && (Crowd >= 3 || Best->GetHealth() > 700.f))
			{
				const float D = FVector::Dist(Best->GetActorLocation(), Eye);
				if (D > 700.f && D < 1800.f)
				{
					P.ThrowGrenade();
					GrenadeIn = Skill.GrenadeEvery;
				}
			}
			if (AWeaponPickup* Gun = P.GetPickupInReach(); Gun && P.GetArsenal().FirstEmptySlot() == INDEX_NONE && !P.GetArsenal().Has(Gun->GetWeapon()))
			{
				// Better than the emptiest one they carry?
				const int32 Slot = ALakeGameMode::GrandSlotToSwap(P.GetArsenal());
				const EWeapon Old = P.GetArsenal().GetWeaponInSlot(Slot);
				if (float(P.GetArsenal().StateOfSlot(Slot).TotalAmmo()) < 0.4f * GrandSurvival::GunBullets(Old) || GrandSurvival::GunBullets(Gun->GetWeapon()) < GrandSurvival::GunBullets(Old))
				{
					P.TakePickup();
				}
			}
			if (P.GetHealth() < LastHealth - 1.f)
			{
				HurtSince = Now - HurtAt > 2.f ? Now : HurtSince;
				HurtAt = Now;
			}
			LastHealth = P.GetHealth();
			if ((bTalks || Now - HurtAt < 1.f) && int32(Now * 2.f) != int32((Now - Dt) * 2.f))
			{
				UE_LOG(LogTemp, Display, TEXT("BOT %.1f at %s speed %.0f, way %s, threats %d, goal %s, target %s %.1f m, off %.0f/%.0f, %s %d%s, health %.0f"), Now, *Me.ToCompactString(), P.GetVelocity().Size2D(), *Way.ToString(), Threats.Num(),
					bGoal ? *Goal.ToCompactString() : TEXT("-"), Best ? GrandSurvival::Foe(Best->GetGrandFoe()).Name : TEXT("-"), Best ? FVector::Dist(Best->GetActorLocation(), Eye) / 100.f : 0.f, DYaw, DPitch,
					P.GetArsenal().GetSpec().Name, P.GetArsenal().State().Ammo, P.GetArsenal().State().IsReloading() ? TEXT(" reloading") : TEXT(""), P.GetHealth());
			}
			if (!Way.IsNearlyZero())
			{
				const FRotationMatrix R(FRotator(0.f, New.Yaw, 0.f));
				P.Move(FVector2D(FVector2D::DotProduct(Way, FVector2D(R.GetUnitAxis(EAxis::Y))), FVector2D::DotProduct(Way, FVector2D(R.GetUnitAxis(EAxis::X)))));
			}
		}
	};
}

#endif
