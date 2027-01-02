#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/EnemyNav.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
#include "Game/Shop.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Barrel.h"
#include "Player/FPSCharacter.h"
#include "Player/Landmine.h"
#include "Player/SpecialItems.h"
#include "Player/WeaponPickup.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "World/ChickenHut.h"
#include "World/LakeWorld.h"

/**
 * WHOLE LAKE GAMES, played by the computer to find bugs: all 14 missions with the shop between them, the special items, saving and
 * loading, and PLAY DAY 1 afterwards. While it plays, everything that must always be true is looked at all the time; what isn't is logged
 * ("FULLGAME BUG ..."). Slow, so only when asked for: tools/full-games.sh.
 */
namespace FullGameLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	constexpr float Dt = 1.f / 30.f;

	struct FSetup
	{
		const TCHAR* Name;
		SpecialRules::EPlan Plan;
		EWeapon Item;
		int32 Way;
		float Difficulty, EnemyCount, MoneyGain;
		bool bReloads;      // saves and loads before every mission
		bool bReplays;      // after the victory: PLAY DAY 1 with the gear kept
		SpecialRules::EPlan Plan2;
		EWeapon Item2;
		int32 Way2;
	};
	using SpecialRules::EPlan;
	const FSetup Setups[] = {
		{ TEXT("nothing chosen, items on the last day"), EPlan::None, NoWeapon, 0, 0.f, 0.f, 0.f, false, false, EPlan::None, NoWeapon, 0 },
		{ TEXT("barrels that stay, then PLAY DAY 1 with hidden landmines"), EPlan::FirstHalf, EWeapon::Barrels, 1, 0.f, 0.f, 0.f, false, true, EPlan::OwnDays, EWeapon::Landmines, 1 },
		{ TEXT("visible landmines, saved and loaded before every mission"), EPlan::OwnDays, EWeapon::Landmines, 0, 0.f, 0.f, 0.f, true, false, EPlan::None, NoWeapon, 0 },
		{ TEXT("2 barrels late, more enemies, less money, saved and loaded"), EPlan::LastHalf, EWeapon::Barrels, 0, 0.5f, 0.5f, -2.f, true, false, EPlan::None, NoWeapon, 0 },
		{ TEXT("instinct, more money, weaker enemies"), EPlan::OwnDays, EWeapon::Instinct, 0, -1.f, 0.f, 1.f, false, false, EPlan::None, NoWeapon, 0 },
		{ TEXT("confusion gun"), EPlan::FirstHalf, EWeapon::Confusion, 0, 0.f, 0.f, 0.f, true, true, EPlan::LastHalf, EWeapon::SwapGun, 0 },
		{ TEXT("headhunter"), EPlan::FirstHalf, EWeapon::Headhunter, 0, 0.f, 0.f, 0.f, true, true, EPlan::FirstHalf, EWeapon::Thighs, 0 },
		{ TEXT("endless blaster"), EPlan::LastHalf, EWeapon::EndlessBlaster, 0, 0.f, 0.f, 0.f, true, true, EPlan::LastHalf, EWeapon::DarkLaser, 0 },
	};

	/** One world with the Lake in it, as the map is after loading. */
	struct FGame
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		ALakeGameMode* GM = nullptr;
		APlayerController* PC = nullptr;

		explicit FGame(int32 Seed)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("FullGameWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
			const FURL URL;
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Lake = World->SpawnActor<ALakeWorld>();
			GM = World->GetAuthGameMode<ALakeGameMode>();
			PC = World->SpawnActor<APlayerController>();
			PC->SetAsLocalPlayerController();
			GM->SetRandomSeed(Seed);
			PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
		}
		~FGame()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		}
		AFPSCharacter* Player() const { return Cast<AFPSCharacter>(PC->GetPawn()); }
		void Tick()
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, Dt);
		}
		FVector FeetM(const APawn* P) const { return Lake->ToMetres(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight())); }
		FVector2D AtCm(const FVector2D& M) const { return FVector2D(Lake->GetActorLocation()) + M * 100.f; }
	};

	FString NameOf(const AEnemyBase& E)
	{
		const AEnemyCreature* C = Cast<AEnemyCreature>(&E);
		return FString::Printf(TEXT("%s%s"), SpawnRules::Spec(E.GetKind()).Name, C && C->GetVariant() != EEnemyVariant::Normal ? (C->GetVariant() == EEnemyVariant::Brute ? TEXT(" (brute)") : TEXT(" (runner)")) : TEXT(""));
	}

	/** What is written in the save comes back out of it. */
	FLakeSaveEntry ThroughDisk(FLakeSaveEntry In)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FObjectAndNameAsStringProxyArchive Out(Writer, false);
		FLakeSaveEntry::StaticStruct()->SerializeItem(Out, &In, nullptr);
		FLakeSaveEntry Back;
		FMemoryReader Reader(Bytes);
		FObjectAndNameAsStringProxyArchive InAr(Reader, false);
		FLakeSaveEntry::StaticStruct()->SerializeItem(InAr, &Back, nullptr);
		return Back;
	}

	struct FRun
	{
		FSetup Setup;
		int32 Seed;
		FRandomStream Rng;
		TUniquePtr<FGame> G;
		int32 Bugs = 0;
		TMap<FString, int32> Said; // the same bug isn't told over and over
		int32 Round = 1;           // 2 = after PLAY DAY 1
		int32 Deaths = 0;

		FRun(const FSetup& InSetup, int32 InSeed) : Setup(InSetup), Seed(InSeed), Rng(InSeed) {}

		int32 Day() const { return G->GM->GetDayClock().Day; }
		void Say(const FString& What) const { UE_LOG(LogTemp, Display, TEXT("FULLGAME %s"), *What); }
		void Bug(const FString& Kind, const FString& What)
		{
			int32& N = Said.FindOrAdd(Kind);
			if (++N <= 6)
			{
				++Bugs;
				UE_LOG(LogTemp, Display, TEXT("FULLGAME BUG [%s] round %d mission %d, %.1f s: %s"), *Kind, Round, Day(), Now, *What);
			}
		}
		void Check(bool bOk, const FString& Kind, const FString& What)
		{
			if (!bOk)
			{
				Bug(Kind, What);
			}
		}

		// ------------------------------------------------------------- playing
		struct FSeen { float Since = -1.f; float Last = -100.f; bool bHead = false, bOnlyHead = false; };
		TMap<TWeakObjectPtr<AEnemyBase>, FSeen> Seen;
		TWeakObjectPtr<AEnemyBase> Target;
		float Now = 0.f, LookIn = 0.f, OffIn = 0.f, SwitchIn = 0.f, SideFor = 0.f, Side = 1.f, NoTargetFor = 0.f, StuckFor = 0.f, AroundFor = 0.f, GadgetIn = 5.f, FireIn = 0.f, BarrelIn = 0.f;
		FVector2D Off = FVector2D::ZeroVector, Flee = FVector2D::ZeroVector, Home = FVector2D::ZeroVector;
		TWeakObjectPtr<AWeaponPickup> Fetch;
		TSet<TWeakObjectPtr<AWeaponPickup>> NotWanted;
		float FetchFor = 0.f;

		static float Keep(const AEnemyBase& E)
		{
			const float H = E.GetCapsuleComponent() ? E.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
			switch (E.GetKind())
			{
			case EEnemyKind::Archer: return 0.f;
			case EEnemyKind::Giant: return 16.f;
			default: return H > 120.f ? 11.f : 7.f;
			}
		}
		static bool HasBullets(const FArsenal& A)
		{
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				if (!A.IsSlotEmpty(i) && !A.StateOfSlot(i).IsMelee() && FWeaponSpec::Get(A.GetWeaponInSlot(i)).Damage > 0.f && !A.StateOfSlot(i).IsEmpty())
				{
					return true;
				}
			}
			return false;
		}
		float NoBulletsFor = 0.f, HutSideFor = -1.f, HutSide = 0.f;
		FString Doing; // (for the log)
		int32 RanDry = 0;
		bool IsFree(const FVector2D& P) const
		{
			const FLakeTerrain& T = G->Lake->GetTerrain();
			if (!T.IsWalkable(P.X, P.Y) || T.ShoreDistance(P.X, P.Y) < 1.2f || T.ClearOfBoundary(P) < 1.5f)
			{
				return false;
			}
			const FVector2D Cm = G->AtCm(P);
			for (const ALandmine* M : ALandmine::All(G->World))
			{
				if (FVector2D::Distance(FVector2D(M->GetActorLocation()), Cm) < (M->GetKind() == EMineKind::Visible ? 180.f : 120.f))
				{
					return false; // (they remember where they put them)
				}
			}
			return true;
		}
		float FreeWay(const FVector& Me, const FVector2D& Dir, float Most) const
		{
			float Free = 0.f;
			const float GroundMe = G->Lake->GetGroundZ(G->AtCm(FVector2D(Me)));
			FVector Last(G->AtCm(FVector2D(Me)), FMath::Max(GroundMe, float(G->Lake->GetActorLocation().Z + Me.Z * 100.f)) + 95.f);
			for (float M = 0.9f; M <= Most; M += 0.9f)
			{
				const FVector2D P = FVector2D(Me) + Dir * M;
				if (!IsFree(P))
				{
					break;
				}
				const FVector At(G->AtCm(P), G->Lake->GetGroundZ(G->AtCm(P)) + 95.f);
				FHitResult Hit;
				if (G->World->SweepSingleByObjectType(Hit, Last, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(40.f)) && !Hit.bStartPenetrating)
				{
					break;
				}
				Free = M;
				Last = At;
			}
			return Free;
		}
		void PickWeapon(float Metres, int32 Crowd, const AEnemyBase& E)
		{
			FArsenal& A = G->Player()->GetArsenalMutable();
			int32 Best = INDEX_NONE;
			float Most = -1.f;
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				const EWeapon W = A.GetWeaponInSlot(i);
				if (A.IsSlotEmpty(i) || A.StateOfSlot(i).IsEmpty())
				{
					continue;
				}
				float V = 0.f;
				switch (W)
				{
				case EWeapon::Pistol: V = Metres < 90.f ? 1.f : 0.3f; break;
				case EWeapon::Headhunter: V = 0.9f; break;
				case EWeapon::Shotgun: V = Metres < 14.f ? 3.f : Metres < 22.f ? 1.2f : 0.1f; break;
				case EWeapon::Rifle: case EWeapon::EndlessRifle: V = Metres > 12.f ? 2.6f : 1.8f; break;
				case EWeapon::Sniper: case EWeapon::EndlessSniper: V = Metres > 30.f ? 3.f : 1.5f; break;
				case EWeapon::MachineGun: V = Metres < 60.f ? 4.f : 1.5f; break;
				case EWeapon::Shock: V = Metres < 20.f ? (Crowd > 2 ? 3.5f : 2.f) : 0.f; break;
				case EWeapon::Laser: case EWeapon::DarkLaser: V = 5.f; break;
				case EWeapon::Blaster: case EWeapon::EndlessBlaster: V = Metres > 8.f && Metres < 80.f ? 3.2f : 0.f; break;
				case EWeapon::Rocket: V = Metres > 10.f && Metres < 80.f && (Crowd > 2 || E.GetHealth() > 1500.f) ? 7.f : 0.f; break;
				case EWeapon::Grenade: case EWeapon::LongGrenade: case EWeapon::Dynamite: V = Metres > 10.f && Metres < 18.f && Crowd > 1 ? 6.f : 0.f; break;
				case EWeapon::DeathKnife: V = Metres < 2.6f ? 9.f : 0.f; break;
				case EWeapon::Knife: V = Metres < 2.6f ? 0.2f : 0.01f; break;
				case EWeapon::Confusion: V = Metres < 60.f && E.GetHealth() > 1000.f && !E.IsConfused() ? 8.f : 0.f; break;
				default: break;
				}
				if (V > 0.f && (A.StateOfSlot(i).IsReloading() || (A.StateOfSlot(i).Ammo == 0 && !A.StateOfSlot(i).IsMelee())))
				{
					V *= 0.5f;
				}
				if (i == A.GetSlot())
				{
					V *= 1.3f;
				}
				if (V > Most)
				{
					Most = V;
					Best = i;
				}
			}
			if (Best != INDEX_NONE && Best != A.GetSlot() && SwitchIn <= 0.f)
			{
				G->Player()->SelectSlot(Best);
				SwitchIn = 1.1f;
			}
		}

		void Play()
		{
			AFPSCharacter& P = *G->Player();
			const FLakeTerrain& T = G->Lake->GetTerrain();
			const FVector Me = G->FeetM(&P), Eye = P.GetPawnViewLocation();
			const FRotator View = G->PC->GetControlRotation();
			for (float* C : { &LookIn, &OffIn, &SwitchIn, &SideFor, &AroundFor, &GadgetIn, &FireIn, &BarrelIn })
			{
				*C -= Dt;
			}
			auto Clear = [&](const FVector& To)
			{
				FHitResult Hit;
				return !G->World->LineTraceSingleByObjectType(Hit, Eye, To, FCollisionObjectQueryParams(ECC_WorldStatic));
			};
			if (LookIn <= 0.f)
			{
				LookIn = 0.12f;
				for (AEnemyBase* E : G->GM->GetEnemies())
				{
					if (!IsValid(E) || E->IsDead() || E->IsEntering() || E->IsConfused())
					{
						continue;
					}
					const FVector To = E->GetAimPoint() - Eye;
					if (To.Size() > 16000.f || (FMath::Abs(FRotator::NormalizeAxis(To.Rotation().Yaw - View.Yaw)) > 50.f && To.Size() > 1500.f))
					{
						continue;
					}
					const AEnemyCreature* C = Cast<AEnemyCreature>(E);
					const bool bBody = Clear(E->GetAimPoint());
					if (!bBody && !(C && Clear(C->GetHeadCentre())))
					{
						continue;
					}
					FSeen& S = Seen.FindOrAdd(E);
					S.bOnlyHead = !bBody;
					if (Now - S.Last > 1.f)
					{
						S.Since = Now;
						S.bHead = Rng.FRand() < 0.5f;
					}
					S.Last = Now;
				}
			}
			AEnemyBase* Best = nullptr;
			float Least = 1e9f;
			int32 Crowd = 0;
			for (auto It = Seen.CreateIterator(); It; ++It)
			{
				AEnemyBase* E = It.Key().Get();
				if (!E || E->IsDead() || E->IsConfused())
				{
					It.RemoveCurrent();
					continue;
				}
				if (Now - It.Value().Last > 0.4f || Now - It.Value().Since < 0.3f)
				{
					continue;
				}
				const float D = FVector::Dist(E->GetActorLocation(), P.GetActorLocation()) / 100.f;
				Crowd += D < 15.f;
				const float Score = D * (E->GetKind() == EEnemyKind::Giant ? 1.4f : 1.f) * (E == Target.Get() ? 0.7f : 1.f);
				if (Score < Least)
				{
					Least = Score;
					Best = E;
				}
			}
			Target = Best;
			const float BestM = Best ? FVector::Dist(Best->GetActorLocation(), Eye) / 100.f : 1e9f;
			NoBulletsFor = HasBullets(P.GetArsenal()) ? 0.f : NoBulletsFor + Dt;
			if (NoBulletsFor > 20.f)
			{
				// A person would be down to the knife now. Not a bug, but worth knowing; the game goes on with new ones.
				++RanDry;
				Say(FString::Printf(TEXT("mission %d: OUT OF BULLETS after %.0f s, %d killed of %d, %d archers in the hut"), Day(), Now, G->GM->GetWaves().Killed, G->GM->GetWaves().Total(), G->GM->GetHutArchersLeft()));
				for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
				{
					P.GetArsenalMutable().AddBullets(i, 150);
				}
				P.Reload();
				NoBulletsFor = 0.f;
			}
			NoTargetFor = Best && BestM < 75.f ? 0.f : NoTargetFor + Dt;

			// Away from what comes close.
			TArray<TPair<FVector2D, float>> Threats;
			bool bPanic = false;
			for (AEnemyBase* E : G->GM->GetEnemies())
			{
				if (!IsValid(E) || E->IsDead() || E->IsConfused() || E->IsCarried() || E->IsFleeing())
				{
					continue;
				}
				const float D = FVector::Dist2D(G->FeetM(E), Me), K = Keep(*E);
				if (D < K && FMath::Abs(G->FeetM(E).Z - Me.Z) < 9.f)
				{
					Threats.Emplace(FVector2D(G->FeetM(E)), K);
					bPanic |= D < 5.f || E->GetKind() == EEnemyKind::Giant;
				}
			}
			for (const FVector4& B : ABarrel::Standing(G->World))
			{
				// Never beside a barrel somebody may be about to hit.
				const FVector2D At(G->Lake->ToMetres(FVector(B)));
				if (Crowd > 0 && FVector2D::Distance(At, FVector2D(Me)) < 11.f)
				{
					Threats.Emplace(At, 11.f);
				}
			}

			// Where to: fetch a gun, go looking for those who don't come, or stay about the start.
			FVector2D Goal = Home;
			bool bGoal = FVector2D::Distance(Home, FVector2D(Me)) > 14.f;
			if (!Fetch.IsValid() || NotWanted.Contains(Fetch))
			{
				Fetch.Reset();
				FetchFor = 0.f;
				float Near = 70.f;
				for (TActorIterator<AWeaponPickup> It(G->World); It; ++It)
				{
					const FVector2D At(G->Lake->ToMetres(It->GetActorLocation()));
					const float D = FVector2D::Distance(At, FVector2D(Me));
					const bool bRoom = P.GetArsenal().FirstEmptySlot() != INDEX_NONE || FArsenal::IsPerk(It->GetWeapon());
					if (!NotWanted.Contains(*It) && bRoom && !P.GetArsenal().Has(It->GetWeapon()) && !P.GetArsenal().HasPerk(It->GetWeapon()) && D < Near)
					{
						Near = D;
						Fetch = *It;
					}
				}
			}
			if (Fetch.IsValid())
			{
				Goal = FVector2D(G->Lake->ToMetres(Fetch->GetActorLocation()));
				bGoal = true;
				FetchFor += Dt;
				if (AWeaponPickup* Near = P.GetPickupInReach(); Near && Near == Fetch.Get())
				{
					const EWeapon W = Near->GetWeapon();
					const bool bTook = P.TakePickup();
					Check(bTook && (P.GetArsenal().Has(W) || P.GetArsenal().HasPerk(W)), TEXT("take"), FString::Printf(TEXT("TAKE %s: took %d"), FWeaponSpec::Get(W).Name, bTook));
					NotWanted.Add(Fetch);
				}
				else if (FetchFor > 30.f)
				{
					Bug(TEXT("fetch"), FString::Printf(TEXT("could not get to the %s at %s from %s in 30 s"), FWeaponSpec::Get(Fetch->GetWeapon()).Name, *Goal.ToString(), *Me.ToCompactString()));
					NotWanted.Add(Fetch);
				}
			}
			else if (NoTargetFor > 9.f)
			{
				float Near = 1e9f;
				for (AEnemyBase* E : G->GM->GetEnemies())
				{
					if (!IsValid(E) || E->IsDead() || E->IsEntering() || E->IsFleeing() || E->IsHidingInHut())
					{
						continue;
					}
					const float D = FVector::Dist2D(G->FeetM(E), Me) * (E->bCountsForLevel ? 1.f : 2.f);
					if (D < Near)
					{
						Near = D;
						Goal = FVector2D(G->FeetM(E));
						bGoal = true;
						if (Cast<AEnemyCreature>(E) && Cast<AEnemyCreature>(E)->IsStationedInHut())
						{
							// On the porch high up: seen from the shore some way off, not from under it.
							const float Hut = EnemyNav::AngleOf(T, Goal), Mine = FMath::FindDeltaAngleRadians(Hut, EnemyNav::AngleOf(T, FVector2D(Me)));
							if (Now > HutSideFor)
							{
								HutSideFor = Now + 30.f;
								HutSide = (Mine > 0.f ? 1.f : -1.f) * (HutSide == 0.f || Rng.FRand() < 0.6f ? 1.f : -1.f) * Rng.FRandRange(0.05f, 0.5f);
							}
							Goal = T.PointAt(Hut + HutSide, 6.f);
							bGoal = FVector2D::Distance(Goal, FVector2D(Me)) > 4.f;
						}
					}
				}
			}
			FVector2D Way = FVector2D::ZeroVector;
			FVector2D To = FVector2D::ZeroVector;
			if (bGoal)
			{
				To = (EnemyNav::NextWaypoint(T, FVector2D(Me), Goal) - FVector2D(Me)).GetSafeNormal();
			}
			else if (Best)
			{
				if (SideFor <= 0.f)
				{
					SideFor = Rng.FRandRange(0.7f, 1.6f);
					Side = -Side;
				}
				const FVector2D D = FVector2D(Best->GetActorLocation() - P.GetActorLocation()).GetSafeNormal();
				To = FVector2D(-D.Y, D.X) * Side;
			}
			if (Threats.Num() > 0 || !To.IsNearlyZero())
			{
				float Most = -1e9f;
				for (int32 i = 0; i < 16; ++i)
				{
					const float A = UE_TWO_PI * i / 16.f + FMath::Atan2(To.Y, To.X);
					const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
					const float Free = FreeWay(Me, Dir, 6.3f);
					if (Free < 0.9f)
					{
						continue;
					}
					float V = Free * 0.35f + (Threats.Num() > 0 ? 1.5f : 6.f) * FVector2D::DotProduct(Dir, To) + 0.8f * FVector2D::DotProduct(Dir, Flee);
					for (const TPair<FVector2D, float>& H : Threats)
					{
						const float D0 = FVector2D::Distance(H.Key, FVector2D(Me)), D1 = FVector2D::Distance(H.Key, FVector2D(Me) + Dir * FMath::Min(Free, 2.5f));
						V += (D1 - D0) * (1.5f + H.Value / FMath::Max(1.f, D0));
					}
					if (V > Most)
					{
						Most = V;
						Way = Dir;
					}
				}
				Flee = Way;
			}
			// Held up by something: round it, or over it.
			StuckFor = !Way.IsNearlyZero() && P.GetVelocity().Size2D() < 60.f ? StuckFor + Dt : 0.f;
			if (StuckFor > 0.6f)
			{
				AroundFor = 0.8f;
				Side = Rng.FRand() < 0.5f ? 1.f : -1.f;
				P.StartJump();
				StuckFor = 0.f;
			}
			if (AroundFor > 0.f)
			{
				Way = FVector2D(-Way.Y, Way.X) * Side + Way * 0.3f;
			}
			const bool bRun = !Way.IsNearlyZero() && (bPanic || (bGoal && !Best));
			if (P.IsRunning() != bRun && (P.IsRunning() || P.GetStamina().Energy > 0.3f))
			{
				P.ToggleRun();
			}
			if (bPanic && P.GetArsenal().bDash)
			{
				P.TryDash();
			}

			if (OffIn <= 0.f)
			{
				OffIn = 0.35f;
				Off = FVector2D(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f) * 0.6f) * 1.1f;
			}
			FRotator Want = View;
			const FWeaponSpec* Spec = &P.GetArsenal().GetSpec();
			if (Best)
			{
				PickWeapon(BestM, Crowd, *Best);
				Spec = &P.GetArsenal().GetSpec();
				FVector At = Best->GetAimPoint();
				if (const AEnemyCreature* C = Cast<AEnemyCreature>(Best); C && (Seen[Best].bHead || Seen[Best].bOnlyHead))
				{
					At = C->GetHeadCentre();
				}
				if (Spec->IsProjectile())
				{
					At += Best->GetVelocity() * ((At - Eye).Size() / Spec->ProjectileSpeed);
				}
				Want = (At - Eye).Rotation();
				if (Spec->IsThrown())
				{
					Want.Pitch += 12.f;
				}
				const float Steady = P.IsAiming() ? 0.3f : 1.f;
				Want.Yaw += Off.X * Steady;
				Want.Pitch += Off.Y * Steady;
			}
			else if (!Way.IsNearlyZero())
			{
				Want = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.f);
			}
			else
			{
				Want = FRotator(0.f, View.Yaw + 50.f, 0.f);
			}
			P.SetAiming(Best && BestM > 25.f && Spec->CanAim() && Threats.Num() == 0);

			// BARRELS: put down ahead while nobody is near.
			bool bPress = false;
			const int32 BarrelSlot = P.GetArsenal().FindSlot(EWeapon::Barrels);
			if (BarrelSlot != INDEX_NONE && P.GetArsenal().StateOfSlot(BarrelSlot).Ammo > 0 && Threats.Num() == 0 && Crowd == 0 && BestM > 40.f && !Fetch.IsValid())
			{
				if (P.GetArsenal().GetSlot() != BarrelSlot)
				{
					P.SelectSlot(BarrelSlot);
				}
				else if (BarrelIn <= 0.f)
				{
					const int32 Before = ABarrel::Count(G->World), Left = P.GetArsenal().State().Ammo;
					BarrelsBefore = Before;
					BarrelsLeftBefore = Left;
					BarrelIn = 1.5f;
					bPress = true;
				}
				Want = FRotator(-25.f, View.Yaw + 2.f, 0.f);
				Way = FVector2D(Want.Vector()) * -0.6f; // walking backwards, so that they stand apart
				if (FreeWay(Me, Way.GetSafeNormal(), 2.7f) < 1.8f)
				{
					Way = FVector2D(-Way.Y, Way.X);
				}
			}
			FRotator New = View;
			const float DYaw = FRotator::NormalizeAxis(Want.Yaw - View.Yaw), DPitch = FRotator::NormalizeAxis(Want.Pitch - View.Pitch);
			const float MaxStep = 400.f * Dt;
			New.Yaw += FMath::Clamp(DYaw * 0.5f, -MaxStep, MaxStep);
			New.Pitch += FMath::Clamp(DPitch * 0.5f, -MaxStep, MaxStep);
			New.Yaw = FRotator::NormalizeAxis(New.Yaw);
			G->PC->SetControlRotation(New);
			if (UCameraComponent* Camera = P.FindComponentByClass<UCameraComponent>())
			{
				Camera->SetWorldRotation(New);
			}
			// Things without auto fire: the button, pressed and let go.
			if (Best && !Spec->CanAutoFire() && P.GetArsenal().GetCurrent() != EWeapon::Barrels && FMath::Abs(DYaw) < 3.f && FMath::Abs(DPitch) < 3.f && BestM > 7.f && FireIn <= 0.f)
			{
				bPress = true;
				FireIn = 0.25f;
			}
			// The special tools now and then, as somebody trying them out would.
			if (GadgetIn <= 0.f)
			{
				GadgetIn = Rng.FRandRange(4.f, 10.f);
				for (const EWeapon W : { EWeapon::WireGun, EWeapon::SwapGun, EWeapon::WallGun, EWeapon::EndlessWallGun, EWeapon::Thighs })
				{
					const int32 Slot = P.GetArsenal().FindSlot(W);
					if (Slot != INDEX_NONE && !P.GetArsenal().StateOfSlot(Slot).IsEmpty() && (W != EWeapon::Thighs || (P.GetHealth() < 0.6f * P.GetMaxHealth() && Crowd == 0)) && Rng.FRand() < 0.5f)
					{
						P.SelectSlot(Slot);
						SwitchIn = W == EWeapon::Thighs ? 4.8f : 1.2f;
						EatFor = W == EWeapon::Thighs ? 4.8f : 0.f;
						break;
					}
				}
			}
			EatFor -= Dt;
			P.SetFiring(bPress || EatFor > 0.f);
			if (int32(Now * 2.f) != int32((Now - Dt) * 2.f))
			{
				Doing = FString::Printf(TEXT("target %s %.0f m, none for %.0f s, goal %d %s to %s, way %s, threats %d, fetch %d, speed %.0f, view %.0f/%.0f off %.0f/%.0f, aiming %d, slots"), Best ? *NameOf(*Best) : TEXT("-"), Best ? BestM : 0.f, NoTargetFor, bGoal, *Goal.ToString(),
					*To.ToString(), *Way.ToString(), Threats.Num(), Fetch.IsValid(), P.GetVelocity().Size(), New.Yaw, New.Pitch, DYaw, DPitch, P.IsAiming());
				for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
				{
					Doing += FString::Printf(TEXT(" %s%s %d/%d"), i == P.GetArsenal().GetSlot() ? TEXT("*") : TEXT(""), P.GetArsenal().IsSlotEmpty(i) ? TEXT("-") : FWeaponSpec::Get(P.GetArsenal().GetWeaponInSlot(i)).Name, P.GetArsenal().StateOfSlot(i).Ammo, P.GetArsenal().StateOfSlot(i).Reserve);
				}
				if (FParse::Param(FCommandLine::Get(), TEXT("fulltalk")))
				{
					UE_LOG(LogTemp, Display, TEXT("FULLTALK %.0f s at %s: %s"), Now, *Me.ToCompactString(), *Doing);
				}
			}
			if (!Way.IsNearlyZero())
			{
				const FRotationMatrix R(FRotator(0.f, New.Yaw, 0.f));
				P.Move(FVector2D(FVector2D::DotProduct(Way, FVector2D(R.GetUnitAxis(EAxis::Y))), FVector2D::DotProduct(Way, FVector2D(R.GetUnitAxis(EAxis::X)))));
			}
		}
		float EatFor = 0.f;
		int32 BarrelsBefore = 0, BarrelsLeftBefore = 0;

		// ------------------------------------------------------------- looking for what is wrong
		struct FTrack { FVector At = FVector::ZeroVector; float Since = 0.f; bool bTold = false, bSeen = false; };
		TMap<TWeakObjectPtr<AEnemyBase>, FTrack> Tracks;
		int32 LastEuros = 0, LastScore = 0, LastKills = 0;
		float LookOverIn = 0.f;
		FString Describe(const AEnemyBase& E) const
		{
			const FVector F = G->FeetM(&E);
			const FLakeTerrain& T = G->Lake->GetTerrain();
			const FVector2D Yard = T.YardFrame().ToLocal(FVector2D(F)), Castle = T.LakeCastleFrame().ToLocal(FVector2D(F));
			return FString::Printf(TEXT("%s at (%.1f, %.1f, %.1f) ground %.1f shore %.1f edge %.1f yard (%.1f, %.1f) castle (%.1f, %.1f), %.0f m away, health %.0f/%.0f, speed %.0f%s%s%s%s%s"), *NameOf(E), F.X, F.Y, F.Z,
				(G->Lake->GetGroundZ(FVector2D(E.GetActorLocation())) - G->Lake->GetActorLocation().Z) / 100.f, T.ShoreDistance(F.X, F.Y), T.ClearOfBoundary(FVector2D(F)), Yard.X, Yard.Y, Castle.X, Castle.Y,
				FVector::Dist(E.GetActorLocation(), G->Player()->GetActorLocation()) / 100.f, E.GetHealth(), E.GetMaxHealth(), E.GetVelocity().Size(),
				E.IsEntering() ? TEXT(", entering") : TEXT(""), E.IsCarried() ? TEXT(", carried") : TEXT(""), E.IsWading() ? TEXT(", wading") : TEXT(""), E.IsConfused() ? TEXT(", confused") : TEXT(""), E.bCountsForLevel ? TEXT("") : TEXT(", not counted"));
		}
		void Watch()
		{
			ALakeGameMode& GM = *G->GM;
			const AFPSCharacter& P = *G->Player();
			// Money: only kills bring any, and as much as the setting says.
			const int32 DE = GM.GetEuros() - LastEuros, DS = GM.GetScore() - LastScore, DK = GM.GetKills() - LastKills;
			const float Scale = FGameSettings::Get().MoneyScale();
			Check(DS >= 0 && DK >= 0, TEXT("score"), FString::Printf(TEXT("score %+d, kills %+d"), DS, DK));
			Check(FMath::Abs(DE - DS * Scale) <= 10.f * FMath::Max(1, DK), TEXT("money"), FString::Printf(TEXT("euros %+d for a score of %+d (x%.2f), kills %+d"), DE, DS, Scale, DK));
			Check(GM.GetEuros() >= 0, TEXT("debt"), FString::Printf(TEXT("%d euros"), GM.GetEuros()));
			LastEuros = GM.GetEuros();
			LastScore = GM.GetScore();
			LastKills = GM.GetKills();
			const FVector Loc = P.GetActorLocation();
			if (Loc.ContainsNaN())
			{
				Bug(TEXT("nan"), TEXT("the player's place is not a number"));
				return;
			}
			LookOverIn -= Dt;
			if (LookOverIn > 0.f)
			{
				return;
			}
			LookOverIn = 1.f;
			const FLakeTerrain& T = G->Lake->GetTerrain();
			const FVector Me = G->FeetM(&P);
			const float Ground = (G->Lake->GetGroundZ(FVector2D(Loc)) - G->Lake->GetActorLocation().Z) / 100.f;
			Check(P.IsSwimming() || Me.Z > Ground - 1.2f, TEXT("player under ground"), FString::Printf(TEXT("at %s, ground %.1f"), *Me.ToCompactString(), Ground));
			Check(T.ClearOfBoundary(FVector2D(Me)) > -1.5f, TEXT("player outside"), FString::Printf(TEXT("at %s, %.1f m"), *Me.ToCompactString(), T.ClearOfBoundary(FVector2D(Me))));
			Check(P.GetHealth() <= P.GetMaxHealth() + 0.5f, TEXT("health"), FString::Printf(TEXT("%.1f of %.1f"), P.GetHealth(), P.GetMaxHealth()));
			const FArsenal& A = P.GetArsenal();
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				const FRifleState& S = A.StateOfSlot(i);
				if (!A.IsSlotEmpty(i) && !S.IsMelee())
				{
					Check(S.Ammo >= 0 && S.Reserve >= 0 && S.Ammo <= S.MagazineSize && S.TotalAmmo() <= S.MaxTotal, TEXT("ammo"),
						FString::Printf(TEXT("%s: %d / %d, magazine %d, at most %d"), FWeaponSpec::Get(A.GetWeaponInSlot(i)).Name, S.Ammo, S.Reserve, S.MagazineSize, S.MaxTotal));
				}
			}
			Check(A.NumWeapons() > 0, TEXT("no weapon"), TEXT("nothing to fight with"));
			for (AEnemyBase* E : GM.GetEnemies())
			{
				if (!IsValid(E) || E->IsDead() || E->IsCarried())
				{
					continue;
				}
				const FVector F = G->FeetM(E);
				if (F.ContainsNaN())
				{
					Bug(TEXT("nan"), NameOf(*E));
					continue;
				}
				const float Under = (G->Lake->GetGroundZ(FVector2D(E->GetActorLocation())) - G->Lake->GetActorLocation().Z) / 100.f;
				FTrack& K = Tracks.FindOrAdd(E);
				Check(F.Z > Under - 1.5f || E->GetKind() == EEnemyKind::Snake, TEXT("under ground"), Describe(*E));
				Check(FMath::Abs(F.X) < 320.f && FMath::Abs(F.Y) < 340.f && F.Z < 120.f, TEXT("off the map"), Describe(*E));
				if (!E->IsEntering() && !E->IsFleeing() && E->GetKind() != EEnemyKind::Flyer && E->GetKind() != EEnemyKind::Mosquito)
				{
					Check(T.ClearOfBoundary(FVector2D(F)) > -2.f, TEXT("outside the edge"), Describe(*E));
				}
				const FSeen* S = Seen.Find(E);
				const bool bSeenNow = S && Now - S->Last < 2.f;
				const bool bInHut = E->IsHidingInHut() || (Cast<AEnemyCreature>(E) && Cast<AEnemyCreature>(E)->IsStationedInHut());
				if (K.Since == 0.f || FVector::Dist(K.At, F) > 3.f || bSeenNow || bInHut || FVector::Dist(F, Me) < 9.f)
				{
					K.At = F;
					K.Since = Now;
					K.bTold = false;
				}
				else if (!K.bTold && Now - K.Since > 40.f)
				{
					K.bTold = true;
					Bug(TEXT("stuck"), FString::Printf(TEXT("%.0f s on one spot: %s"), Now - K.Since, *Describe(*E)));
				}
			}
		}

		// ------------------------------------------------------------- between the missions
		void GoShopping(bool bStart)
		{
			ALakeGameMode& GM = *G->GM;
			AFPSCharacter& P = *G->Player();
			FArsenal& A = P.GetArsenalMutable();
			int32& Euros = GM.GetEurosMutable();
			FString Bought;
			auto Pay = [&](const TCHAR* What, int32 Price, Shop::EResult R, int32 Before)
			{
				Check(Euros == Before - (R == Shop::EResult::Ok ? Price : 0) && Euros >= 0, TEXT("shop"), FString::Printf(TEXT("%s for %d: %s, %d -> %d"), What, Price, Shop::ResultText(R), Before, Euros));
				if (R == Shop::EResult::Ok)
				{
					Bought += FString::Printf(TEXT(" %s (%d)"), What, Price);
				}
				return R == Shop::EResult::Ok;
			};
			if (P.GetHealth() < 0.75f * P.GetMaxHealth() && Euros >= Shop::HealPrice)
			{
				const int32 Before = Euros;
				const float H = P.GetHealth();
				if (Pay(TEXT("HEAL"), Shop::HealPrice, GM.BuyHeal(), Before))
				{
					Check(P.GetHealth() > H, TEXT("heal"), FString::Printf(TEXT("%.0f -> %.0f"), H, P.GetHealth()));
				}
			}
			// Bullets first, for the guns whose magazines are sold.
			auto Magazines = [&](int32 Most)
			{
				for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
				{
					const EWeapon W = A.GetWeaponInSlot(i);
					const int32 Price = Shop::MagazinePrice(W);
					for (int32 n = 0; n < 40 && !A.IsSlotEmpty(i) && Price > 0 && Euros >= Price && A.StateOfSlot(i).TotalAmmo() < FMath::Min(Most, A.StateOfSlot(i).MaxTotal); ++n)
					{
						const int32 Before = Euros, Had = A.StateOfSlot(i).TotalAmmo();
						if (!Pay(TEXT("magazine"), Price, Shop::BuyMagazine(A, i, Euros), Before))
						{
							break;
						}
						Check(A.StateOfSlot(i).TotalAmmo() > Had, TEXT("magazine"), FString::Printf(TEXT("%s: %d -> %d"), FWeaponSpec::Get(W).Name, Had, A.StateOfSlot(i).TotalAmmo()));
					}
				}
			};
			auto BuyGun = [&](EWeapon W)
			{
				const int32 Price = Shop::BuyPrice(W);
				if (A.Has(W) || Euros < Price)
				{
					return false;
				}
				if (A.FirstEmptySlot() == INDEX_NONE)
				{
					// The worst one goes.
					int32 Worst = INDEX_NONE;
					for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
					{
						const EWeapon Old = A.GetWeaponInSlot(i);
						if (!IsSpecialItem(Old) && (Worst == INDEX_NONE || Shop::BaseValue(Old) < Shop::BaseValue(A.GetWeaponInSlot(Worst))))
						{
							Worst = i;
						}
					}
					if (Worst == INDEX_NONE || Shop::BaseValue(A.GetWeaponInSlot(Worst)) >= Price)
					{
						return false;
					}
					const int32 Before = Euros, Worth = Shop::SellPrice(A.GetWeaponInSlot(Worst), A.GetUpgrades(A.GetWeaponInSlot(Worst)));
					const Shop::EResult R = Shop::Sell(A, Worst, Euros);
					Check(R == Shop::EResult::Ok && Euros == Before + Worth, TEXT("sell"), FString::Printf(TEXT("%s, %d -> %d, worth %d"), Shop::ResultText(R), Before, Euros, Worth));
				}
				int32 Slot = INDEX_NONE;
				const int32 Before = Euros;
				const bool bOk = Pay(FWeaponSpec::Get(W).Name, Price, Shop::Buy(A, W, Euros, Slot), Before);
				Check(!bOk || A.Has(W), TEXT("buy"), FWeaponSpec::Get(W).Name);
				return bOk;
			};
			if (bStart)
			{
				BuyGun(EWeapon::Pistol);
			}
			Magazines(90);
			TArray<EWeapon> Wishes = { EWeapon::MachineGun, EWeapon::Laser, EWeapon::Sniper, EWeapon::Blaster, EWeapon::Rocket, EWeapon::Shock, EWeapon::Grenade, EWeapon::WallGun, EWeapon::Dynamite, EWeapon::LongGrenade };
			if (!A.Has(EWeapon::MachineGun))
			{
				BuyGun(EWeapon::MachineGun);
			}
			else if (Euros > 16000)
			{
				BuyGun(Wishes[Rng.RandRange(1, Wishes.Num() - 1)]);
			}
			Magazines(240);
			// Ammo that is sold only as a whole.
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				const EWeapon W = A.GetWeaponInSlot(i);
				const int32 Price = A.IsSlotEmpty(i) || IsSpecialItem(W) ? 0 : Shop::RefillPrice(A, i);
				if (Price > 0 && !Shop::IsOneOnly(W) && Euros >= Price && A.StateOfSlot(i).TotalAmmo() * 2 < A.StateOfSlot(i).MaxTotal)
				{
					int32 Slot = INDEX_NONE;
					const int32 Before = Euros;
					Pay(TEXT("refill"), Price, Shop::Buy(A, W, Euros, Slot), Before);
				}
			}
			for (int32 n = 0; n < 12 && Euros > 3000; ++n)
			{
				if (Rng.FRand() < 0.35f && Euros > Shop::MaxHealthCost(P.GetMaxHealthLevel()))
				{
					const int32 Before = Euros, Price = Shop::MaxHealthCost(P.GetMaxHealthLevel());
					const float Max = P.GetMaxHealth();
					Pay(TEXT("MAX HEALTH"), Price, GM.BuyMaxHealth(), Before);
					Check(P.GetMaxHealth() > Max, TEXT("max health"), FString::Printf(TEXT("%.0f -> %.0f"), Max, P.GetMaxHealth()));
					continue;
				}
				const int32 Slot = Rng.RandRange(0, FArsenal::MaxWeapons - 1);
				const EUpgrade U = EUpgrade(Rng.RandRange(0, int32(EUpgrade::Count) - 1));
				if (!A.IsSlotEmpty(Slot) && Shop::HasUpgrade(A.GetWeaponInSlot(Slot), U))
				{
					const int32 Before = Euros, Price = Shop::UpgradeCost(A.GetWeaponInSlot(Slot), A.GetUpgrades(A.GetWeaponInSlot(Slot)).Get(U));
					const Shop::EResult R = Shop::Upgrade(A, Slot, U, Euros);
					Pay(Shop::UpgradeName(U), Price, R, Before);
					Check(A.CanUpgrade() || R != Shop::EResult::Ok, TEXT("instinct"), TEXT("an upgrade was sold"));
				}
			}
			if (!bStart && Euros > 45000 && !GM.IsAllyHired() && Rng.FRand() < 0.4f) // (he turns on whoever has better guns than he)
			{
				const int32 Before = Euros;
				const Shop::EResult R = GM.HireAlly();
				Check(R == Shop::EResult::Ok && GM.IsAllyHired(), TEXT("hire"), Shop::ResultText(R));
				Bought += FString::Printf(TEXT(" SOLDIER (%d)"), Before - Euros);
			}
			P.WeaponsChanged();
			Say(FString::Printf(TEXT("shop:%s; %d euros left"), *Bought, Euros));
		}

		void Compare(const FLakeSaveEntry& A, const FLakeSaveEntry& B, const TCHAR* When)
		{
			for (TFieldIterator<FProperty> It(FLakeSaveEntry::StaticStruct()); It; ++It)
			{
				if (It->GetName() == TEXT("Name") || It->GetName() == TEXT("SavedAt") || It->Identical_InContainer(&A, &B))
				{
					continue;
				}
				FString TA, TB;
				It->ExportText_InContainer(0, TA, &A, nullptr, nullptr, PPF_None);
				It->ExportText_InContainer(0, TB, &B, nullptr, nullptr, PPF_None);
				if (It->GetName() == TEXT("Barrels") && A.Barrels.Num() == B.Barrels.Num())
				{
					continue; // (they settle by millimetres)
				}
				Bug(FString(TEXT("save ")) + It->GetName(), FString::Printf(TEXT("%s: %s, loaded %s"), When, *TA, *TB));
			}
		}

		/** LOAD as on the phone: a fresh map, then that save. */
		void Load(const FLakeSaveEntry& Entry)
		{
			const FLakeSaveEntry Read = ThroughDisk(Entry);
			Compare(Entry, Read, TEXT("written and read"));
			G.Reset();
			G = MakeUnique<FGame>(Seed * 100 + ++Loads);
			G->GM->StartNewGame(false);
			G->GM->ApplySave(Read);
			FreshMission();
		}
		int32 Loads = 0;

		void FreshMission()
		{
			Seen.Reset();
			Tracks.Reset();
			NotWanted.Reset();
			Fetch.Reset();
			Target.Reset();
			NoTargetFor = StuckFor = EatFor = Now = NoBulletsFor = HutSide = 0.f;
			HutSideFor = -1.f;
			GadgetIn = 5.f;
			Home = G->Lake->GetTerrain().PlayerSpawnXY();
			LastEuros = G->GM->GetEuros();
			LastScore = G->GM->GetScore();
			LastKills = G->GM->GetKills();
		}

		/** Landmines: places across the ways the enemies come, marked through the button itself. */
		void Plant()
		{
			ALakeGameMode& GM = *G->GM;
			AFPSCharacter& P = *G->Player();
			const FLakeTerrain& T = G->Lake->GetTerrain();
			const bool bHidden = GM.GetSpecialChoice().MinesHidden();
			const int32 Had = GM.GetMineMarks().Num();
			Check(Had <= GM.GetMaxMarks() && (!bHidden || Had == 0), TEXT("marks"), FString::Printf(TEXT("%d proposed"), Had));
			Check(P.IsPlanting() && GM.GetAliveEnemies() == 0, TEXT("planting"), FString::Printf(TEXT("planting %d, %d enemies"), P.IsPlanting(), GM.GetAliveEnemies()));
			for (int32 n = 0; n < 40 && GM.GetMineMarks().Num() < GM.GetMaxMarks(); ++n)
			{
				const float Theta = T.YardAngle + (Rng.FRand() < 0.5f ? -1.f : 1.f) * Rng.FRandRange(0.32f, 0.9f);
				const FVector2D At = T.PointAt(Theta, Rng.FRandRange(3.f, 20.f));
				if (!T.IsWalkable(At.X, At.Y))
				{
					continue;
				}
				P.SetActorLocation(FVector(G->AtCm(At), G->Lake->GetGroundZ(G->AtCm(At)) + P.GetSimpleCollisionHalfHeight() + 3.f), false, nullptr, ETeleportType::TeleportPhysics);
				const FRotator Down(-40.f, Rng.FRandRange(0.f, 360.f), 0.f);
				G->PC->SetControlRotation(Down);
				if (UCameraComponent* Camera = P.FindComponentByClass<UCameraComponent>())
				{
					Camera->SetWorldRotation(Down);
				}
				for (int32 i = 0; i < 4; ++i)
				{
					G->Tick();
				}
				P.SetFiring(true);
				G->Tick();
				P.SetFiring(false);
				for (int32 i = 0; i < 12; ++i)
				{
					G->Tick();
				}
			}
			Check(GM.GetMineMarks().Num() == GM.GetMaxMarks(), TEXT("marks"), FString::Printf(TEXT("only %d of %d could be marked"), GM.GetMineMarks().Num(), GM.GetMaxMarks()));
			const int32 Marked = GM.GetMineMarks().Num();
			GM.FinishPlanting();
			Check(GM.GetMineMarks().Num() == Marked && !G->Player()->IsPlanting(), TEXT("marks"), TEXT("not the same after DONE"));
		}

		/** As the mission begins: everything where it belongs. */
		void LookAtStart(int32 MinesDue)
		{
			ALakeGameMode& GM = *G->GM;
			const AFPSCharacter& P = *G->Player();
			const int32 D = Day();
			const SpecialRules::FChoice& Choice = GM.GetSpecialChoice();
			const bool bSecond = Round == 2;
			const EPlan Plan = bSecond ? Setup.Plan2 : Setup.Plan;
			const EWeapon Item = bSecond ? Setup.Item2 : Setup.Item;
			Check(Choice.Plan == Plan && (Plan == EPlan::None || Choice.Item == Item), TEXT("special"), FString::Printf(TEXT("plan %d item %s"), int32(Choice.Plan), FWeaponSpec::Get(Choice.Item).Name));
			Check(GM.GetMatchState() == ELakeMatchState::Playing, TEXT("start"), FString::Printf(TEXT("state %d"), int32(GM.GetMatchState())));
			Check(FVector::Dist2D(P.GetActorLocation(), G->Lake->GetPlayerSpawnTransform().GetLocation()) < 100.f, TEXT("start"), TEXT("not at the starting point"));
			const bool bDue = Plan == EPlan::FirstHalf ? D <= 7 : Plan == EPlan::LastHalf ? D >= 8 : Plan == EPlan::OwnDays ? D <= (Item == EWeapon::Landmines ? 11 : 14) : false;
			int32 OnGround = 0;
			bool bItemOnGround = false;
			for (TActorIterator<AWeaponPickup> It(G->World); It; ++It)
			{
				OnGround += IsSpecialItem(It->GetWeapon());
				bItemOnGround |= It->GetWeapon() == Item;
			}
			for (int32 i = 0; i < SpecialRules::NumItems; ++i)
			{
				const EWeapon W = SpecialRules::Item(i);
				const bool bHas = P.GetArsenal().Has(W) || P.GetArsenal().HasPerk(W);
				Check(bHas == (bDue && W == Item && !bItemOnGround), TEXT("special item"), FString::Printf(TEXT("%s: has %d, due %d, on the ground %d"), FWeaponSpec::Get(W).Name, bHas, bDue && W == Item, bItemOnGround));
			}
			Check(OnGround == (Plan == EPlan::None && D == 14 ? SpecialRules::NumGroundItems : bItemOnGround ? 1 : 0), TEXT("items on the ground"), FString::FromInt(OnGround));
			const int32 Standing = ABarrel::Count(G->World);
			if (Item == EWeapon::Barrels)
			{
				const int32 Slot = P.GetArsenal().FindSlot(EWeapon::Barrels);
				const bool bStay = (bSecond ? Setup.Way2 : Setup.Way) == 1;
				Check(!bDue || bItemOnGround || (Slot != INDEX_NONE && P.GetArsenal().StateOfSlot(Slot).Ammo == BarrelRules::PerDayOf(bStay)), TEXT("barrels"), FString::Printf(TEXT("slot %d, %d in hand"), Slot, Slot == INDEX_NONE ? -1 : P.GetArsenal().StateOfSlot(Slot).Ammo));
				Check(bStay ? Standing == BarrelsAtEnd : Standing == 0, TEXT("barrels"), FString::Printf(TEXT("%d stand, %d were left"), Standing, BarrelsAtEnd));
			}
			else
			{
				Check(Standing == 0, TEXT("barrels"), FString::Printf(TEXT("%d stand there"), Standing));
			}
			Check(ALandmine::All(G->World).Num() == MinesDue, TEXT("mines"), FString::Printf(TEXT("%d lie there, %d should"), ALandmine::All(G->World).Num(), MinesDue));
			Check(ALandmine::Marks(G->World).Num() == 0, TEXT("mines"), TEXT("marks left on the map"));
			int32 Fighters = 0, Gunners = 0;
			for (TActorIterator<AAllyFighter> It(G->World); It; ++It)
			{
				Fighters += !It->IsDead();
			}
			for (TActorIterator<AAllyGunner> It(G->World); It; ++It)
			{
				Gunners += !It->IsDead();
			}
			Check(Fighters == (GM.GetAllies().FighterMission == D), TEXT("fighter"), FString::Printf(TEXT("%d there, his mission is %d"), Fighters, GM.GetAllies().FighterMission));
			Check(Gunners == (GM.GetAllies().GunnerMission == D), TEXT("gunner"), FString::Printf(TEXT("%d there, his mission is %d"), Gunners, GM.GetAllies().GunnerMission));
			Check(GM.GetAllies().IsSet(), TEXT("allies"), TEXT("not drawn"));
			const AChickenHut* Hut = G->Lake->GetChickenHut();
			Check(Hut && Hut->IsPresent() == ((D >= 5 && D <= 9) || D == 14), TEXT("hut"), FString::Printf(TEXT("there %d"), Hut && Hut->IsPresent()));
			static const int32 Archers[] = { 0, 0, 0, 0, 14, 18, 12, 18, 18, 0, 0, 0, 0 };
			Check(D == 14 || GM.GetHutArchersLeft() == Archers[D - 1], TEXT("hut archers"), FString::FromInt(GM.GetHutArchersLeft()));
			const FArsenal& A = P.GetArsenal();
			for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
			{
				if (!A.IsSlotEmpty(i) && FArsenal::RefillsDaily(A.GetWeaponInSlot(i)) && A.GetWeaponInSlot(i) != EWeapon::Barrels)
				{
					Check(A.StateOfSlot(i).TotalAmmo() == A.StateOfSlot(i).MaxTotal, TEXT("refill"), FString::Printf(TEXT("%s: %d of %d"), FWeaponSpec::Get(A.GetWeaponInSlot(i)).Name, A.StateOfSlot(i).TotalAmmo(), A.StateOfSlot(i).MaxTotal));
				}
			}
		}
		int32 BarrelsAtEnd = 0;

		/** From the briefing until the mission is won. False: it can't go on. */
		bool Mission()
		{
			const int32 D = Day();
			for (int32 Try = 1;; ++Try)
			{
				ALakeGameMode* GM = G->GM;
				Check(GM->GetMatchState() == ELakeMatchState::Briefing, TEXT("briefing"), FString::Printf(TEXT("state %d"), int32(GM->GetMatchState())));
				const FLakeSaveEntry Before = GM->MakeSave(*G->Player(), TEXT("before"));
				const int32 MinesDue = Before.GetMinePlaces().Num();
				GM->ContinueFromBriefing();
				if (GM->IsPlanting())
				{
					Plant();
				}
				FreshMission();
				LookAtStart(MinesDue);
				if (Try > 2)
				{
					G->Player()->SetInvincible(1.e6f); // (somebody better would get through; the game must go on)
				}
				const double Wall = FPlatformTime::Seconds();
				float LastKillAt = 0.f;
				int32 Kills = GM->GetKills();
				bool bSlow = false;
				while (GM->GetMatchState() == ELakeMatchState::Playing)
				{
					Play();
					G->Tick();
					Now += Dt;
					Watch();
					if (GM->GetKills() != Kills)
					{
						Kills = GM->GetKills();
						LastKillAt = Now;
					}
					const bool bHangs = Now - LastKillAt > 150.f || Now > 1500.f;
					if (bHangs && !bSlow)
					{
						bSlow = true;
						TArray<FString> Left;
						for (const AEnemyBase* E : GM->GetEnemies())
						{
							if (IsValid(E) && !E->IsDead())
							{
								Left.Add(Describe(*E));
							}
						}
						Bug(TEXT("no end"), FString::Printf(TEXT("%.0f s without a kill; (%s) wave %d/%d, %d counted alive, %d killed of %d, hut %d; player at %s, in hand %s %d; alive: %s"), Now - LastKillAt, *Doing, GM->GetWaves().WaveNumber(),
							GM->GetWaves().Plan.NumWaves(), GM->GetAliveCounted(), GM->GetWaves().Killed, GM->GetWaves().Total(), GM->GetHutArchersLeft(), *G->FeetM(G->Player()).ToCompactString(), G->Player()->GetArsenal().GetSpec().Name,
							G->Player()->GetArsenal().State().TotalAmmo(), *FString::Join(Left, TEXT(" | "))));
					}
					if (bHangs && int32(Now / 5.f) != int32((Now - Dt) / 5.f))
					{
						// On with it: one of them falls every few seconds.
						for (AEnemyBase* E : TArray<AEnemyBase*>(ObjectPtrDecay(GM->GetEnemies())))
						{
							if (IsValid(E) && !E->IsDead() && !E->IsEntering())
							{
								UGameplayStatics::ApplyDamage(E, 1.e6f, G->PC, G->Player(), nullptr);
								break;
							}
						}
					}
					if (Now > 2400.f)
					{
						Bug(TEXT("never ends"), TEXT("40 minutes"));
						return false;
					}
				}
				const float PerTick = (FPlatformTime::Seconds() - Wall) * 1000.f / FMath::Max(1.f, Now / Dt);
				const AFPSCharacter& P = *G->Player();
				if (GM->GetMatchState() == ELakeMatchState::Dead)
				{
					++Deaths;
					FString Near;
					for (const AEnemyBase* E : GM->GetEnemies())
					{
						if (IsValid(E) && !E->IsDead() && FVector::Dist(E->GetActorLocation(), P.GetActorLocation()) < 2000.f)
						{
							Near += NameOf(*E) + TEXT(", ");
						}
					}
					Say(FString::Printf(TEXT("mission %d: DIED after %.0f s (try %d), wave %d, %d killed of %d, at %s;%s%s%s%s near: %s (%.1f ms a tick)"), D, Now, Try, GM->GetWaves().WaveNumber(), GM->GetWaves().Killed, GM->GetWaves().Total(), *G->FeetM(&P).ToCompactString(),
						P.WasEatenByCrocodile() ? TEXT(" CROCODILE") : TEXT(""), P.WasKilledByLandmine() ? TEXT(" LANDMINE") : TEXT(""), P.WasKilledByOwnBlast() ? TEXT(" OWN BLAST") : TEXT(""), P.WasShotByAlly() ? TEXT(" SOLDIER") : TEXT(""), *Near, PerTick));
					for (int32 i = 0; i < 60; ++i)
					{
						G->Tick(); // the death screen
					}
					Load(Before);
					Compare(Before, G->GM->MakeSave(*G->Player(), TEXT("loaded")), TEXT("loaded after a death"));
					continue;
				}
				Check(GM->GetMatchState() == ELakeMatchState::DayEnd, TEXT("end"), FString::Printf(TEXT("state %d"), int32(GM->GetMatchState())));
				Check(GM->GetAliveCounted() == 0 || D == 14, TEXT("end"), FString::Printf(TEXT("%d still alive"), GM->GetAliveCounted()));
				Check(D == 14 || GM->GetHutArchersLeft() <= 0, TEXT("end"), TEXT("archers left in the hut"));
				Check(GM->IsLakeVictory() == (D == 14), TEXT("victory"), TEXT("wrong day"));
				Check(GM->GetRunStats().DaySeconds.Num() == D || LastDayToPlay != 14, TEXT("times"), FString::Printf(TEXT("%d missions timed"), GM->GetRunStats().DaySeconds.Num()));
				BarrelsAtEnd = ABarrel::Count(G->World);
				Say(FString::Printf(TEXT("mission %d: WON in %.0f s (try %d%s), health %.0f/%.0f, %d euros, score %d, kills %d, barrels %d, mines %d (%.1f ms a tick)"), D, Now, Try, Try > 2 ? TEXT(", invincible") : TEXT(""),
					P.GetHealth(), P.GetMaxHealth(), GM->GetEuros(), GM->GetScore(), GM->GetKills(), BarrelsAtEnd, ALandmine::All(G->World).Num(), PerTick));
				return true;
			}
		}

		int32 LastDayToPlay = 14;
		bool Fourteen()
		{
			for (int32 D = Day(); D <= 14; ++D)
			{
				if (!Mission())
				{
					return false;
				}
				if (D == LastDayToPlay)
				{
					return true;
				}
				GoShopping(false);
				const FLakeSaveEntry Saved = G->GM->MakeSave(*G->Player(), TEXT("between"));
				Check(Saved.Day == D + 1, TEXT("save"), FString::Printf(TEXT("day %d saved after %d"), Saved.Day, D));
				G->GM->NextDay();
				Check(Day() == D + 1, TEXT("next day"), FString::FromInt(Day()));
				if (Setup.bReloads)
				{
					// The same whether one goes on or saves, leaves and loads.
					const FLakeSaveEntry Going = G->GM->MakeSave(*G->Player(), TEXT("going on"));
					Load(Saved);
					Compare(Going, G->GM->MakeSave(*G->Player(), TEXT("loaded")), TEXT("NEXT DAY against SAVE + LOAD"));
				}
			}
			return true;
		}

		void All()
		{
			FGameSettings& S = FGameSettings::Get();
			S.bAutoFire = true;
			S.Difficulty = Setup.Difficulty;
			S.EnemyCount = Setup.EnemyCount;
			S.MoneyGain = Setup.MoneyGain;
			G = MakeUnique<FGame>(Seed);
			G->GM->StartNewGame(true);
			G->GM->ChooseSpecial(Setup.Plan, Setup.Item, Setup.Way);
			FreshMission();
			Check(G->GM->GetEuros() == Shop::StartingEuros, TEXT("start money"), FString::FromInt(G->GM->GetEuros()));
			GoShopping(true);
			G->GM->LeaveStartShop();
			int32 From = 1;
			if (FParse::Value(FCommandLine::Get(), TEXT("fullday="), From) && From > 1)
			{
				// (To look into one mission: straight there, with about the money earned by then.)
				G->GM->GetEurosMutable() += From * From * 1100;
				GoShopping(false);
				GoShopping(false);
				G->GM->GoToDay(From);
				LastDayToPlay = From;
			}
			if (!Fourteen())
			{
				return;
			}
			Say(FString::Printf(TEXT("VICTORY: %.0f s, %d kills, %d headshots, %d deaths, %d times out of bullets"), G->GM->GetRunStats().Seconds, G->GM->GetKills(), G->GM->GetRunStats().Headshots, Deaths, RanDry));
			if (!Setup.bReplays || LastDayToPlay != 14)
			{
				return;
			}
			// PLAY DAY 1: everything earned is kept, the rest starts over.
			GoShopping(false);
			const FLakeSaveEntry Won = G->GM->MakeSave(*G->Player(), TEXT("won"));
			Round = 2;
			BarrelsAtEnd = 0;
			G->GM->ReplayFromDay1();
			G->GM->ChooseSpecial(Setup.Plan2, Setup.Item2, Setup.Way2);
			const FLakeSaveEntry Again = G->GM->MakeSave(*G->Player(), TEXT("again"));
			Check(Won.Day == 1 && Again.Day == 1 && Again.Money == Won.Money && Again.MaxHealthLevel == Won.MaxHealthLevel && Again.Kills == 0 && Again.PlaySeconds < 1.0 && Again.Headshots == 0 && Again.DaySeconds.Num() == 0,
				TEXT("replay"), FString::Printf(TEXT("day %d, money %d of %d, kills %d, %.1f s"), Again.Day, Again.Money, Won.Money, Again.Kills, Again.PlaySeconds));
			for (int32 i = 0; i < Won.Slots.Num(); ++i)
			{
				Check(Again.Slots[i] == Won.Slots[i] || Won.Slots[i] == 255 || IsSpecialItem(EWeapon(Won.Slots[i])), TEXT("replay"), FString::Printf(TEXT("slot %d: %d was %d"), i, Again.Slots[i], Won.Slots[i]));
			}
			Check(Again.StartGunsTaken == Won.StartGunsTaken, TEXT("replay"), TEXT("the free guns lie there again"));
			if (!Fourteen())
			{
				return;
			}
			Say(FString::Printf(TEXT("SECOND VICTORY: %.0f s, %d kills, %d deaths in all"), G->GM->GetRunStats().Seconds, G->GM->GetKills(), Deaths));
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFullGamesTest, "AndroidGame2.Level.FullGames", FullGameLocal::Flags)
bool FFullGamesTest::RunTest(const FString& Parameters)
{
	using namespace FullGameLocal;
	int32 Number = 0, Seed = 1;
	if (!FParse::Value(FCommandLine::Get(), TEXT("fullgame="), Number))
	{
		return true; // (an hour or more: tools/full-games.sh)
	}
	FParse::Value(FCommandLine::Get(), TEXT("fullseed="), Seed);
	const FGameSettings Old = FGameSettings::Get();
	FRun Run(Setups[FMath::Clamp(Number, 1, int32(UE_ARRAY_COUNT(Setups))) - 1], Seed * 10 + Number);
	Run.Say(FString::Printf(TEXT("GAME %d: %s"), Number, Run.Setup.Name));
	Run.All();
	Run.Say(FString::Printf(TEXT("GAME %d OVER: %d things wrong"), Number, Run.Bugs));
	Run.G.Reset();
	FGameSettings::Get() = Old;
	TestEqual(TEXT("things wrong"), Run.Bugs, 0);
	return true;
}

#endif
