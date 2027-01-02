#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpearProjectile.h"
#include "EngineUtils.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
#include "Game/Shop.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Player/Barrel.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/SpecialItems.h"
#include "World/LakeWorld.h"

namespace BarrelTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The Lake with a player standing at the spawn, looking away from the water. */
	struct FBarrelWorld
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		AFPSCharacter* Player = nullptr;
		FVector Ahead = FVector::ForwardVector, Side = FVector::RightVector;
		FBarrelWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BarrelTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay(); // (so that what is spawned later ticks)
			Lake = World->SpawnActor<ALakeWorld>();
			const FTransform Spawn = Lake->GetPlayerSpawnTransform();
			const FRotator Back(0.f, Spawn.Rotator().Yaw + 180.f, 0.f);
			Ahead = Back.Vector();
			Side = FVector(-Ahead.Y, Ahead.X, 0.f);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Spawn.GetLocation(), Back, P);
			if (!Player->HasActorBegunPlay())
			{
				Player->DispatchBeginPlay();
			}
			Player->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			Tick(1.f);
		}
		~FBarrelWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(float Seconds)
		{
			for (int32 i = 0; i < FMath::RoundToInt(Seconds * 30.f); ++i)
			{
				World->Tick(LEVELTICK_All, 1.f / 30.f);
				++GFrameCounter;
			}
		}
		/** The ground this far ahead of / beside the player. */
		FVector Ground(float AheadCm, float SideCm = 0.f) const
		{
			const FVector2D XY(Player->GetActorLocation() + Ahead * AheadCm + Side * SideCm);
			return FVector(XY, Lake->GetGroundZ(XY));
		}
		ABarrel* Barrel(float AheadCm, float SideCm = 0.f) { return ABarrel::Place(World, Ground(AheadCm, SideCm), 0.f, BarrelRules::BlastDamage, Player); }
		/** Somebody who stands still there (never ticks). */
		AEnemyCreature* Creature(EEnemyKind Kind, float AheadCm, float SideCm = 0.f)
		{
			const FTransform T(FRotator::ZeroRotator, Ground(AheadCm, SideCm) + FVector(0, 0, Kind == EEnemyKind::Giant ? 310.f : 100.f));
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			C->SetKind(Kind, 6.f);
			C->FinishSpawning(T);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			C->SetActorTickEnabled(false);
			C->GetCharacterMovement()->DisableMovement();
			return C;
		}
		void Press()
		{
			Player->SetFiring(true);
			Tick(0.034f);
			Player->SetFiring(false);
			Tick(0.8f);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBarrelRulesTest, "AndroidGame2.Special.BarrelRules", BarrelTestsLocal::Flags)
bool FBarrelRulesTest::RunTest(const FString& Parameters)
{
	using namespace BarrelRules;
	const FWeaponSpec& S = FWeaponSpec::Get(EWeapon::Barrels);
	// 10000 right beside it, less and less further away, nothing past the edge.
	TestEqual(TEXT("10000 beside it"), DamageAt(S.BlastDamage, S.BlastRadiusCm, 0.f), 10000.f);
	TestEqual(TEXT("... and 1.5 m away"), DamageAt(S.BlastDamage, S.BlastRadiusCm, 150.f), 10000.f);
	for (float D = 200.f; D <= BlastRadiusCm; D += 50.f)
	{
		TestTrue(TEXT("Always less further away"), DamageAt(S.BlastDamage, S.BlastRadiusCm, D) < DamageAt(S.BlastDamage, S.BlastRadiusCm, D - 50.f));
	}
	const float Mid = DamageAt(S.BlastDamage, S.BlastRadiusCm, 500.f), Far = DamageAt(S.BlastDamage, S.BlastRadiusCm, 1000.f);
	TestTrue(FString::Printf(TEXT("5 m: %.0f, 10 m: %.0f"), Mid, Far), Mid > 5000.f && Mid < 7000.f && Far > 1500.f && Far < 3000.f);
	TestEqual(TEXT("Nothing 15.1 m away"), DamageAt(S.BlastDamage, S.BlastRadiusCm, 1510.f), 0.f);
	for (int32 i = 0; i < NumNormalWeapons; ++i)
	{
		const EWeapon W = i == NumNormalWeapons - 1 ? EWeapon::Rifle : EWeapon(i);
		TestTrue(TEXT("The biggest bang there is"), S.BlastRadiusCm > FWeaponSpec::Get(W).BlastRadiusCm && S.BlastDamage > FWeaponSpec::Get(W).BlastDamage);
	}

	// 2 a mission, back at the next one, kept in the save; only the damage can be upgraded; never fired by AUTO FIRE.
	FArsenal A = FArsenal::Starting();
	A.SetSlot(1, EWeapon::Barrels);
	TestEqual(TEXT("2 barrels"), A.StateOfSlot(1).TotalAmmo(), 2);
	A.SelectSlot(1);
	int32 Down = 0;
	for (int32 i = 0; i < 60; ++i)
	{
		A.Tick(0.6f);
		Down += A.State().TryFire() ? 1 : 0;
	}
	TestTrue(TEXT("2 put down, then none left"), Down == 2 && A.State().IsEmpty());
	FLakeSaveEntry E;
	E.StoreArsenal(A);
	FArsenal B;
	E.RestoreArsenal(B);
	TestTrue(TEXT("Saved"), B.Has(EWeapon::Barrels));
	TestTrue(TEXT("Renewed every mission"), FArsenal::RefillsDaily(EWeapon::Barrels));
	A.RefillGuns();
	TestEqual(TEXT("Both again"), A.State().TotalAmmo(), 2);
	int32 Ups = 0;
	for (int32 U = 0; U < int32(EUpgrade::Count); ++U)
	{
		Ups += Shop::HasUpgrade(EWeapon::Barrels, EUpgrade(U)) ? 1 : 0;
	}
	TestTrue(TEXT("Damage upgrade only"), Ups == 1 && Shop::HasUpgrade(EWeapon::Barrels, EUpgrade::Damage));
	TestEqual(TEXT("Barrels alone are no weapon: the knife can't be sold"), A.NumWeapons(), 1);
	TestFalse(TEXT("No auto fire"), S.CanAutoFire());
	TestTrue(TEXT("Last in the list of weapons (saves keep them by number)"), int32(EWeapon::Barrels) == int32(EWeapon::Landmines) + 1);
	TestNotNull(TEXT("Its model"), LoadObject<UStaticMesh>(nullptr, MeshPath));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBarrelInWorldTest, "AndroidGame2.Special.Barrels", BarrelTestsLocal::Flags)
bool FBarrelInWorldTest::RunTest(const FString& Parameters)
{
	using namespace BarrelTestsLocal;
	{
		// FIRE puts one down in front of the player, one per press, standing on the ground; the 3rd press does nothing.
		FBarrelWorld T;
		T.Player->GetArsenalMutable().TakeWeapon(EWeapon::Barrels);
		T.Player->WeaponsChanged();
		T.Tick(0.5f);
		T.Press();
		TestEqual(TEXT("One press, one barrel"), ABarrel::Count(T.World), 1);
		TestEqual(TEXT("1 left"), T.Player->GetArsenal().State().TotalAmmo(), 1);
		for (TActorIterator<ABarrel> It(T.World); It; ++It)
		{
			const float Away = FVector::Dist2D(It->GetMiddle(), T.Player->GetActorLocation());
			const float High = It->GetMiddle().Z - T.Lake->GetGroundZ(FVector2D(It->GetMiddle()));
			TestTrue(FString::Printf(TEXT("%.0f cm in front"), Away), Away > 90.f && Away < 360.f);
			TestTrue(FString::Printf(TEXT("Stands on the ground (middle %.0f cm up)"), High), It->IsStanding() && High > 0.5f * BarrelRules::HeightCm - 10.f && High < 0.5f * BarrelRules::HeightCm + 10.f);
			TestTrue(TEXT("Upright"), It->GetActorUpVector().Z > 0.9f);
		}
		for (int32 i = 0; i < 8; ++i)
		{
			T.Player->SetActorRotation(FRotator(0.f, T.Player->GetActorRotation().Yaw + 40.f, 0.f));
			T.Press();
		}
		const int32 Left = T.Player->GetArsenal().State().TotalAmmo();
		TestTrue(FString::Printf(TEXT("%d stand, %d left"), ABarrel::Count(T.World), Left), ABarrel::Count(T.World) + Left == 2 && Left <= 1);
		// They block the way.
		FHitResult Hit;
		ABarrel* const One = *TActorIterator<ABarrel>(T.World);
		TestTrue(TEXT("Solid"), T.World->SweepSingleByChannel(Hit, One->GetMiddle() + FVector(0, 0, 400.f), One->GetMiddle(), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(20.f)) && Hit.GetActor() == One);
	}
	{
		// No room: a wall right in front of the face, a barrel already there, deep water.
		FBarrelWorld T;
		FVector Base;
		const FVector Eye = T.Player->GetActorLocation() + FVector(0, 0, 60.f);
		TestTrue(TEXT("Room on open ground"), ABarrel::FindSpot(T.Player, Eye, T.Ahead, Base));
		TestTrue(TEXT("... looking straight down too"), ABarrel::FindSpot(T.Player, Eye, -FVector::UpVector, Base));
		const FVector2D Shore = T.Lake->GetTerrain().ShorePoint(0.5f);
		const FVector2D Inland = T.Lake->GetTerrain().InlandNormal(Shore.X, Shore.Y);
		const FVector2D Deep = (Shore - Inland * 6.f) * 100.f + FVector2D(T.Lake->GetActorLocation());
		T.Player->SetActorLocation(FVector(Deep, T.Lake->GetWaterZ() + 60.f), false, nullptr, ETeleportType::TeleportPhysics);
		TestFalse(TEXT("Not in the lake"), ABarrel::FindSpot(T.Player, T.Player->GetActorLocation() + FVector(0, 0, 60.f), FVector(Inland, 0.f) * -1.f, Base));
	}
	{
		// A shot sets it off: 10000 to the giant beside it, less to the one further away, nothing past 15 m.
		FBarrelWorld T;
		ABarrel* const B = T.Barrel(900.f);
		AEnemyCreature* const Beside = T.Creature(EEnemyKind::Giant, 900.f, 160.f);
		AEnemyCreature* const Further = T.Creature(EEnemyKind::Giant, 900.f, -900.f);
		for (AEnemyCreature* C : { Beside, Further })
		{
			C->SetFullHealth(100000.f);
		}
		T.Tick(0.6f);
		TestTrue(TEXT("Nothing happens by itself"), ABarrel::Count(T.World) == 1 && B->IsStanding() && !B->IsStruck());
		FHitResult Hit;
		const FVector Eye = T.Player->GetActorLocation() + FVector(0, 0, 60.f);
		const FCollisionQueryParams Shot(NAME_None, true, T.Player);
		TestTrue(TEXT("A bullet meets it"), AEnemyBase::TraceShot(T.World, Hit, Eye, Eye + (B->GetMiddle() - Eye) * 3.f, Shot) && Hit.GetActor() == B);
		const float Health = T.Player->GetHealth();
		B->TakeDamage(1.f, FDamageEvent(), nullptr, T.Player);
		T.Tick(0.1f);
		TestEqual(TEXT("Gone"), ABarrel::Count(T.World), 0);
		const float A = 100000.f - Beside->GetHealth(), F = 100000.f - Further->GetHealth();
		TestTrue(FString::Printf(TEXT("Beside it %.0f, further away %.0f"), A, F), A >= 9999.f && A < 10001.f && F > 1500.f && F < 6000.f);
		TestTrue(TEXT("The player, 9 m away, is just out of it"), T.Player->GetHealth() > Health - 45.f);
	}
	{
		// The next ones go off too if close, one after another; one further away stays.
		FBarrelWorld T;
		ABarrel* const First = T.Barrel(1200.f, -400.f);
		T.Barrel(1200.f, 0.f);
		T.Barrel(1200.f, 400.f);
		ABarrel* const Alone = T.Barrel(1200.f, 1050.f);
		T.Tick(0.6f);
		First->Strike();
		T.Tick(0.07f);
		TestEqual(TEXT("Not all at once"), ABarrel::Count(T.World), 3);
		T.Tick(1.f);
		TestTrue(TEXT("The chain stops where the next is too far"), ABarrel::Count(T.World) == 1 && IsValid(Alone) && !Alone->IsStruck());
		// A rocket near it, a flying rock, an arrow.
		AExplosive::Blast(T.World, Alone->GetMiddle() + FVector(0, 100.f, 60.f), 420.f, 100.f, nullptr, nullptr);
		T.Tick(0.3f);
		TestEqual(TEXT("Another blast sets it off"), ABarrel::Count(T.World), 0);
		T.Barrel(1200.f);
		TestEqual(TEXT("A rock flying past"), ABarrel::StrikeAlong(T.World, T.Ground(1200.f, -300.f) + FVector(0, 0, 250.f), T.Ground(1200.f, 300.f) + FVector(0, 0, 250.f), 40.f), 0);
		TestEqual(TEXT("... and into it"), ABarrel::StrikeAlong(T.World, T.Ground(1200.f, -300.f) + FVector(0, 0, 70.f), T.Ground(1200.f, 300.f) + FVector(0, 0, 70.f), 40.f), 1);
		T.Tick(0.2f);
		ABarrel* const Target = T.Barrel(1200.f);
		T.Tick(0.6f);
		const FVector From = Target->GetMiddle() - T.Side * 600.f + FVector(0, 0, 10.f);
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASpearProjectile* const Arrow = T.World->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), From, T.Side.Rotation(), P);
		Arrow->Launch(T.Side * 4000.f, nullptr, true);
		T.Tick(0.5f);
		TestEqual(TEXT("An arrow sets it off"), ABarrel::Count(T.World), 0);
	}
	{
		// AUTO FIRE never shoots past a barrel whose blast would hurt the player; an enemy's stab through one sets it off.
		FBarrelWorld T;
		T.World->SpawnActor<APlayerController>()->Possess(T.Player);
		T.Player->GetController()->SetControlRotation(T.Ahead.Rotation());
		T.Player->SetInvincible(100.f);
		T.Player->GetArsenalMutable() = FArsenal::Starting();
		T.Player->WeaponsChanged();
		ABarrel* const Near = T.Barrel(330.f);
		T.Tick(0.6f);
		TestTrue(TEXT("The shock gun holds back"), T.Player->IsBarrelInFrontOfGun(FWeaponSpec::Get(EWeapon::Shock)));
		UCameraComponent* const Eye = T.Player->FindComponentByClass<UCameraComponent>(); // (nobody's screen here, so the camera must be turned by hand)
		Eye->SetWorldRotation(FRotator(8.f, T.Ahead.Rotation().Yaw, 0.f));
		TestFalse(TEXT("The shotgun, aimed a little up, shoots over it"), T.Player->IsBarrelInFrontOfGun(FWeaponSpec::Get(EWeapon::Shotgun)));
		Eye->SetWorldRotation(FRotator(-10.f, T.Ahead.Rotation().Yaw, 0.f));
		TestTrue(TEXT("... but not aimed lower"), T.Player->IsBarrelInFrontOfGun(FWeaponSpec::Get(EWeapon::Shotgun)));
		TestFalse(TEXT("The knife doesn't reach it"), T.Player->IsBarrelInFrontOfGun(FWeaponSpec::Get(EWeapon::Knife)));
		Near->Destroy();
		Eye->SetWorldRotation(T.Ahead.Rotation());
		T.Barrel(-330.f);
		T.Barrel(1300.f);
		TestFalse(TEXT("Not for one behind or far away"), T.Player->IsBarrelInFrontOfGun(FWeaponSpec::Get(EWeapon::Shock)));
		ABarrel::RemoveAll(T.World);
		T.Barrel(85.f);
		AEnemyCreature* const C = T.Creature(EEnemyKind::Spear, 170.f);
		C->SetFullHealth(1000000.f);
		C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		C->SetActorTickEnabled(true);
		T.Tick(6.f);
		TestEqual(TEXT("Stabbed through"), ABarrel::Count(T.World), 0);
	}
	{
		// An enemy held up by one hits it: barrels never shut anybody out.
		FBarrelWorld T;
		T.Player->SetInvincible(100.f);
		T.World->SpawnActor<APlayerController>()->Possess(T.Player); // (enemies go for the player who is played)
		AEnemyCreature* const C = T.Creature(EEnemyKind::Spear, 1500.f);
		C->SetFullHealth(1000000.f); // (the player's gun fires by itself at whoever is in front of it)
		for (int32 i = -2; i <= 2; ++i)
		{
			for (const float Ring : { -110.f, 110.f })
			{
				T.Barrel(1500.f + Ring, i * 62.f);
			}
			if (FMath::Abs(i) == 2)
			{
				T.Barrel(1500.f, i * 62.f);
				T.Barrel(1500.f + 55.f, i * 62.f);
				T.Barrel(1500.f - 55.f, i * 62.f);
			}
		}
		const int32 Before = ABarrel::Count(T.World);
		C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		C->SetActorTickEnabled(true);
		T.Tick(8.f);
		TestTrue(FString::Printf(TEXT("Shut in by %d barrels: %d left after 8 s"), Before, ABarrel::Count(T.World)), ABarrel::Count(T.World) < Before);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBarrelMissionsTest, "AndroidGame2.Special.BarrelsEachMission", BarrelTestsLocal::Flags)
bool FBarrelMissionsTest::RunTest(const FString& Parameters)
{
	// The texts of both ways tell the real numbers (the buttons once still said 6 and 2).
	for (const int32 Way : { 0, 1 })
	{
		const FString Number = FString::Printf(TEXT("%d "), BarrelRules::PerDayOf(Way == 1));
		TestTrue(TEXT("Number on the button"), FString(SpecialRules::WayName(EWeapon::Barrels, Way)).StartsWith(Number));
		TestTrue(TEXT("Number in the explanation"), FString(SpecialRules::Describe(EWeapon::Barrels, Way)).StartsWith(Number));
	}
	// As the game itself plays it: chosen for missions 1-7, 2 new ones at each, those left standing are taken away, gone from 8 on.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BarrelMissionsWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->GetWorldSettings()->NotifyBeginPlay();
	const ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	if (TestTrue(TEXT("game mode"), Lake && GM && GM->IsLakeCampaign() && PC))
	{
		PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
		GM->StartNewGame(true); // (asks for the special item first)
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		GM->ChooseSpecial(SpecialRules::EPlan::FirstHalf, EWeapon::Barrels);
		const FArsenal& A = Player->GetArsenal();
		for (int32 Day = 1; Day <= 8; ++Day)
		{
			if (Day > 1)
			{
				GM->GoToDay(Day);
			}
			const int32 Slot = A.FindSlot(EWeapon::Barrels);
			TestEqual(FString::Printf(TEXT("Mission %d: nothing left standing"), Day), ABarrel::Count(World), 0);
			TestEqual(FString::Printf(TEXT("Mission %d: barrels"), Day), Slot == INDEX_NONE ? 0 : A.StateOfSlot(Slot).TotalAmmo(), Day <= 7 ? 2 : 0);
			if (Slot != INDEX_NONE)
			{
				// Both used up, still standing.
				FRifleState S = A.StateOfSlot(Slot);
				S.Ammo = 0;
				Player->GetArsenalMutable().SetSlotState(Slot, S);
				for (const float Aside : { -300.f, 300.f })
				{
					ABarrel::Place(World, Player->GetActorLocation() + FVector(Aside, 0, 0), 0.f, BarrelRules::BlastDamage, Player);
				}
				TestEqual(TEXT("Two stand"), ABarrel::Count(World), 2);
			}
		}

		// The other way (user's wish): 1 new one a mission, and those standing stay for all missions, until it starts over from mission 1.
		GM->StartNewGame(true);
		Player = Cast<AFPSCharacter>(PC->GetPawn());
		GM->ChooseSpecial(SpecialRules::EPlan::FirstHalf, EWeapon::Barrels, 1);
		TestTrue(TEXT("They stay"), GM->GetSpecialChoice().BarrelsStay());
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		const FVector Side = Start.GetRotation().GetRightVector();
		auto Put = [&](float Aside)
		{
			return ABarrel::Place(World, Start.GetLocation() + Side * Aside, 0.f, BarrelRules::BlastDamage * 1.1f, Player);
		};
		for (int32 Day = 1; Day <= 9; ++Day)
		{
			if (Day > 1)
			{
				GM->GoToDay(Day);
			}
			const int32 Slot = Player->GetArsenal().FindSlot(EWeapon::Barrels);
			TestEqual(FString::Printf(TEXT("Mission %d: new barrels"), Day), Slot == INDEX_NONE ? 0 : Player->GetArsenal().StateOfSlot(Slot).TotalAmmo(), Day <= 7 ? 1 : 0);
			TestEqual(FString::Printf(TEXT("Mission %d: still standing"), Day), ABarrel::Count(World), FMath::Min(Day - 1, 7));
			if (Day <= 7)
			{
				Put(400.f + 200.f * Day);
			}
		}
		// One that was about to blow up isn't there in the next mission.
		Put(-500.f)->Strike(5.f);
		GM->GoToDay(10);
		TestEqual(TEXT("The struck one is gone"), ABarrel::Count(World), 7);
		// Saved and loaded: back to how the mission began.
		Put(-900.f);
		const FLakeSaveEntry Save = GM->MakeSave(*Player, TEXT("barrels"));
		TestEqual(TEXT("Saved"), Save.Barrels.Num(), 7);
		GM->ApplySave(Save);
		TestTrue(TEXT("Loaded"), GM->GetSpecialChoice().BarrelsStay() && ABarrel::Count(World) == 7);
		const TArray<FVector4> Again = ABarrel::Standing(World);
		TestTrue(TEXT("In their places, as strong as they were"), Again.Num() == 7 && FVector(Again[0]).Equals(FVector(Save.Barrels[0]), 1.f) && Again[0].W == BarrelRules::BlastDamage * 1.1f);
		// Not where the next mission starts.
		PC->SetControlRotation(FRotator(-60.f, 0.f, 0.f));
		Player->SetActorLocation(Start.GetLocation() - Side * 100.f);
		FVector Spot;
		TestFalse(TEXT("No barrel on the start"), Player->FindBarrelSpot(Spot) && FVector::Dist2D(Spot, Start.GetLocation()) < BarrelRules::FromStartCm);
		GM->ReplayFromDay1();
		TestEqual(TEXT("Over from mission 1: none"), ABarrel::Count(World), 0);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
