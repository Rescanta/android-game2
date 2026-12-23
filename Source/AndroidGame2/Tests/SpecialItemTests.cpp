#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Enemy/EnemyCreature.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/LakeSave.h"
#include "Game/LevelPlan.h"
#include "Game/Shop.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/FPSCharacter.h"
#include "Player/SpecialItems.h"
#include "World/LakeTerrain.h"

namespace SpecialItemTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using EPlan = SpecialRules::EPlan;

	SpecialRules::FChoice Choice(EPlan Plan, EWeapon Item = NoWeapon)
	{
		SpecialRules::FChoice C;
		C.Plan = Plan;
		C.Item = Item;
		return C;
	}

	struct FSpecialTestWorld
	{
		UWorld* World = nullptr;
		FSpecialTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SpecialItemTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FSpecialTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		AEnemyCreature* Creature(EEnemyKind Kind, const FVector& At, float Yaw = 0.f)
		{
			const FTransform T(FRotator(0.f, Yaw, 0.f), At);
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			C->SetKind(Kind, 6.f);
			C->FinishSpawning(T);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			return C;
		}
		AFPSCharacter* Player(const FVector& At)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AFPSCharacter* C = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), At, FRotator::ZeroRotator, P);
			if (C && !C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			return C;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialChoiceTest, "AndroidGame2.Special.Choice", SpecialItemTestsLocal::Flags)
bool FSpecialChoiceTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	TestEqual(TEXT("11 special items"), SpecialRules::NumItems, 11);
	TestEqual(TEXT("The Lake's last day"), SpecialRules::LastDay, LevelPlans::MaxLakeDays);
	TestEqual(TEXT("Two halves"), SpecialRules::HalfDays * 2, SpecialRules::LastDay);

	for (int32 Day = 1; Day <= SpecialRules::LastDay; ++Day)
	{
		// None: nothing for 11 days, all 11 on the ground on day 12 (an old save without a choice too).
		for (const EPlan Plan : { EPlan::None, EPlan::NotChosen })
		{
			FArsenal A = FArsenal::Starting();
			const TArray<EWeapon> Ground = SpecialRules::BeginDay(A, Choice(Plan), Day);
			TestEqual(FString::Printf(TEXT("None: on the ground on day %d"), Day), Ground.Num(), Day == 12 ? 11 : 0);
			TestEqual(TEXT("None: nothing handed over"), A.NumCarried(), 1);
			TestFalse(TEXT("None: no boots"), A.bJumpBoots);
		}
		// One: the item on its 6 days only, and never the rest.
		for (int32 i = 0; i < SpecialRules::NumItems; ++i)
		{
			const EWeapon W = SpecialRules::Item(i);
			for (const EPlan Plan : { EPlan::FirstHalf, EPlan::LastHalf })
			{
				FArsenal A = FArsenal::Starting();
				const bool bDue = Plan == EPlan::FirstHalf ? Day <= 6 : Day >= 7;
				const TArray<EWeapon> Ground = SpecialRules::BeginDay(A, Choice(Plan, W), Day);
				const bool bHas = W == EWeapon::JumpBoots ? A.bJumpBoots : A.Has(W);
				TestEqual(FString::Printf(TEXT("%s on day %d (plan %d)"), FWeaponSpec::Get(W).Name, Day, int32(Plan)), bHas, bDue);
				TestEqual(TEXT("One: nothing else on the ground"), Ground.Num(), 0);
			}
		}
	}

	// Day 7: the first-half item goes; as the only weapon it leaves the knife behind.
	FArsenal A = FArsenal::Empty();
	A.SetSlot(0, EWeapon::DeathKnife);
	SpecialRules::BeginDay(A, Choice(EPlan::FirstHalf, EWeapon::DeathKnife), 7);
	TestFalse(TEXT("Taken away on day 7"), A.Has(EWeapon::DeathKnife));
	TestTrue(TEXT("Never bare-handed"), A.Has(EWeapon::Knife));

	// No free slot: it lies on the ground instead.
	FArsenal Full = FArsenal::Empty();
	const EWeapon Four[] = { EWeapon::Pistol, EWeapon::Knife, EWeapon::Shotgun, EWeapon::Sniper };
	for (int32 i = 0; i < 4; ++i)
	{
		Full.SetSlot(i, Four[i]);
	}
	const TArray<EWeapon> Ground = SpecialRules::BeginDay(Full, Choice(EPlan::LastHalf, EWeapon::SwapGun), 7);
	TestTrue(TEXT("Hands full: on the ground"), Ground.Num() == 1 && Ground[0] == EWeapon::SwapGun);

	const FLakeTerrain Terrain;
	// The 11 lie apart from each other, and past the sniper rifle and the shotgun of day 1 (3.8 m ahead).
	for (int32 i = 0; i < 11; ++i)
	{
		const FVector2D P = SpecialRules::GroundSpot(i);
		TestTrue(TEXT("Near the spawn, in view"), P.X > 0.f && P.Size() > 3.f && P.Size() < 11.f);
		// On dry, open ground: not in the lake, not in the fire.
		const FVector2D Spawn = Terrain.PlayerSpawnXY();
		const float Yaw = FMath::DegreesToRadians(Terrain.PlayerSpawnYawDegrees());
		const FVector2D Ahead(FMath::Cos(Yaw), FMath::Sin(Yaw)), Right(-Ahead.Y, Ahead.X);
		const FVector2D At = Spawn + Ahead * P.X + Right * P.Y;
		TestTrue(FString::Printf(TEXT("Item %d is dry (%.1f m from the water)"), i, Terrain.ShoreDistance(At.X, At.Y)), Terrain.ShoreDistance(At.X, At.Y) > 2.f);
		for (const FVector2D& Fire : Terrain.FirePlaces())
		{
			TestTrue(TEXT("... and not in the fire"), FVector2D::Distance(Fire, At) > 1.8f);
		}
		for (int32 j = 0; j < i; ++j)
		{
			TestTrue(TEXT("Apart"), FVector2D::Distance(P, SpecialRules::GroundSpot(j)) > 2.8f);
		}
		TestTrue(TEXT("Described"), FString(SpecialRules::Describe(SpecialRules::Item(i))).Len() > 10);
	}

	// Only on the Lake: not sold anywhere, not on the castle's floor.
	for (int32 i = 0; i < SpecialRules::NumItems; ++i)
	{
		const EWeapon W = SpecialRules::Item(i);
		TestFalse(TEXT("Not in the shop"), Shop::BuyList().Contains(W));
		TestEqual(TEXT("No price"), Shop::BuyPrice(W), 0);
		for (const CastleSurvivalRules::FWeaponPedestal& P : CastleSurvivalRules::WeaponPedestals())
		{
			TestTrue(TEXT("Not in the castle"), P.Weapon != W);
		}
	}

	// Kept in the save.
	FArsenal B = FArsenal::Starting();
	B.SetSlot(1, EWeapon::Headhunter);
	B.HeadhunterBonus = 17;
	B.bJumpBoots = true;
	FLakeSaveEntry E;
	E.StoreArsenal(B);
	E.StoreSpecialChoice(Choice(EPlan::LastHalf, EWeapon::WireGun));
	FArsenal C;
	E.RestoreArsenal(C);
	TestTrue(TEXT("Saved: weapon, boots, headhunter bonus"), C.Has(EWeapon::Headhunter) && C.bJumpBoots && C.HeadhunterBonus == 17);
	TestTrue(TEXT("Saved: the choice"), E.GetSpecialChoice().Plan == EPlan::LastHalf && E.GetSpecialChoice().Item == EWeapon::WireGun);
	TestTrue(TEXT("Older save: not chosen"), FLakeSaveEntry().GetSpecialChoice().Plan == EPlan::NotChosen);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialSpecsTest, "AndroidGame2.Special.Specs", SpecialItemTestsLocal::Flags)
bool FSpecialSpecsTest::RunTest(const FString& Parameters)
{
	using E = EWeapon;
	auto S = [](EWeapon W) -> const FWeaponSpec& { return FWeaponSpec::Get(W); };
	// 1. Blaster: a quarter of the damage, twice the distance (goes with the speed squared).
	TestEqual(TEXT("Blaster: 1/4 damage"), S(E::EndlessBlaster).Damage, S(E::Blaster).Damage / 4.f);
	TestEqual(TEXT("Blaster: 1/4 blast"), S(E::EndlessBlaster).BlastDamage, S(E::Blaster).BlastDamage / 4.f);
	TestNearlyEqual(TEXT("Blaster: 2x the distance back"), FMath::Square(S(E::EndlessBlaster).KnockbackSpeed / S(E::Blaster).KnockbackSpeed), 2.f, 0.01f);
	// 1, 2, 5, 8: never empty, never reloading.
	for (const E W : { E::EndlessBlaster, E::EndlessWallGun, E::WireGun, E::DarkLaser })
	{
		FRifleState G = FRifleState::FromSpec(S(W));
		int32 Shots = 0;
		bool bReloaded = false;
		for (int32 i = 0; i < 500; ++i)
		{
			G.Tick(1.f);
			Shots += G.TryFire() ? 1 : 0;
			bReloaded |= G.IsReloading() || G.StartReload();
		}
		TestTrue(FString::Printf(TEXT("%s: 500 shots, no reload"), S(W).Name), Shots == 500 && !bReloaded && !G.IsEmpty());
	}
	// 3. Sniper: endless, but after every magazine a reload.
	{
		FRifleState G = FRifleState::FromSpec(S(E::EndlessSniper));
		int32 Shots = 0, Reloads = 0;
		bool bWas = false;
		for (int32 i = 0; i < 4000; ++i)
		{
			G.Tick(0.1f);
			Shots += G.TryFire() ? 1 : 0;
			Reloads += G.IsReloading() && !bWas ? 1 : 0;
			bWas = G.IsReloading();
		}
		TestTrue(TEXT("Sniper: far more shots than a sniper carries"), Shots > S(E::Sniper).TotalAmmo);
		TestTrue(TEXT("Sniper: reloads every 5"), FMath::Abs(Reloads - Shots / S(E::Sniper).MagazineSize) <= 1);
		TestEqual(TEXT("Sniper: same damage"), S(E::EndlessSniper).Damage, S(E::Sniper).Damage);
	}
	// 4, 7: one and ten shots a day.
	for (const E W : { E::Confusion, E::SwapGun })
	{
		FRifleState G = FRifleState::FromSpec(S(W));
		int32 Shots = 0;
		for (int32 i = 0; i < 100; ++i)
		{
			G.Tick(1.f);
			Shots += G.TryFire() ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s: shots a day"), S(W).Name), Shots, W == E::SwapGun ? 10 : 1);
		TestTrue(TEXT("New ones the next day"), FArsenal::RefillsDaily(W));
	}
	TestEqual(TEXT("Wire: 30 m"), S(E::WireGun).RangeCm, 3000.f);
	// 6. Kills the biggest there is.
	TestTrue(TEXT("Death knife"), S(E::DeathKnife).Damage > 1.e6f && S(E::DeathKnife).RangeCm == S(E::Knife).RangeCm);
	// 8. As strong as the laser.
	TestEqual(TEXT("Dark laser"), S(E::DarkLaser).Damage, S(E::Laser).Damage);
	TestEqual(TEXT("... sees 10 m"), SpecialRules::DarkVisionCm, 1000.f);
	// 9. Headhunter: half the pistol, +1 per kill by headshot.
	FArsenal A = FArsenal::Starting();
	A.SetSlot(1, E::Headhunter);
	A.SelectSlot(1);
	TestEqual(TEXT("Headhunter: half the pistol"), A.Damage(), S(E::Pistol).Damage / 2.f);
	A.HeadhunterBonus = 3;
	TestEqual(TEXT("... +3 after 3 headshot kills"), A.Damage(), S(E::Pistol).Damage / 2.f + 3.f);
	A.SelectSlot(0);
	TestEqual(TEXT("... only itself"), A.Damage(), S(E::Knife).Damage);

	// Upgrades: the normal ones, except where the user said none.
	auto Ups = [](EWeapon W)
	{
		int32 N = 0;
		for (int32 U = 0; U < int32(EUpgrade::Count); ++U)
		{
			N += Shop::HasUpgrade(W, EUpgrade(U)) ? 1 : 0;
		}
		return N;
	};
	TestEqual(TEXT("Confusion gun: none"), Ups(E::Confusion), 0);
	TestEqual(TEXT("Headhunter: none"), Ups(E::Headhunter), 0);
	for (const E W : { E::EndlessBlaster, E::EndlessWallGun, E::EndlessSniper, E::WireGun, E::DeathKnife, E::SwapGun, E::DarkLaser })
	{
		TestTrue(FString::Printf(TEXT("%s can be upgraded"), S(W).Name), Ups(W) > 0);
	}
	FWeaponUpgrades More;
	More.Level[int32(EUpgrade::MaxAmmo)] = 2;
	TestEqual(TEXT("Swap gun: 10 bullets at first, 12 with two upgrades"), FRifleState::FromSpec(S(E::SwapGun), More).TotalAmmo(), 12);

	// The chicken can't be sold, and doesn't count as a weapon.
	FArsenal T = FArsenal::Starting();
	T.SetSlot(1, E::Thighs);
	int32 Money = 0;
	TestTrue(TEXT("Chicken can't be sold"), Shop::Sell(T, 1, Money) == Shop::EResult::CantSell && T.Has(E::Thighs));
	TestTrue(TEXT("The knife is the last weapon"), Shop::Sell(T, 0, Money) == Shop::EResult::LastWeapon);

	// In hand they look like the guns they are like.
	TestTrue(TEXT("Looks"), LooksLike(E::EndlessBlaster) == E::Blaster && LooksLike(E::EndlessWallGun) == E::WallGun && LooksLike(E::EndlessSniper) == E::Sniper
		&& LooksLike(E::DeathKnife) == E::Knife && LooksLike(E::DarkLaser) == E::Laser && LooksLike(E::Headhunter) == E::Pistol);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialRulesTest, "AndroidGame2.Special.Rules", SpecialItemTestsLocal::Flags)
bool FSpecialRulesTest::RunTest(const FString& Parameters)
{
	// Eating: slowly, +50 each, bite by bite; stopping half way loses nothing.
	ThighRules::FEating Eat;
	float Healed = 0.f, Seconds = 0.f;
	int32 Bites = 0, Eaten = 0;
	while (Eaten < ThighRules::PerDay && Seconds < 100.f)
	{
		const ThighRules::FEating::FOutput O = Eat.Eat(0.05f);
		Healed += O.Heal;
		Bites += O.bBite ? 1 : 0;
		Eaten += O.bFinished ? 1 : 0;
		Seconds += 0.05f;
	}
	TestNearlyEqual(TEXT("5 thighs = 250 health"), Healed, 250.f, 0.5f);
	TestTrue(TEXT("Slowly"), Seconds > 5 * 3.f);
	TestTrue(TEXT("Bite by bite"), Bites >= 5 * 5);

	// The wire: straight at the hook, stops short of it, never past it.
	FVector P(0, 0, 0);
	const FVector Hook(2000.f, 1000.f, 1500.f);
	const FVector Dir = Hook.GetSafeNormal();
	float T = 0.f, Off = 0.f;
	for (; T < 5.f && FVector::Dist(P, Hook) > WireRules::HangCm + 5.f; T += 1.f / 30.f)
	{
		P += WireRules::PullVelocity(P, Hook, 1.f / 30.f) / 30.f;
		Off = FMath::Max(Off, (P - Dir * FVector::DotProduct(P, Dir)).Size());
	}
	TestTrue(FString::Printf(TEXT("Pulled there quickly (%.1f s)"), T), T > 0.3f && T < 2.f);
	TestTrue(TEXT("In a straight line"), Off < 1.f);
	TestNearlyEqual(TEXT("Hangs just short of the hook"), float(FVector::Dist(P, Hook)), WireRules::HangCm, 10.f);

	TestNearlyEqual(TEXT("Boots: 3x the height"), FMath::Square(JumpRules::SpeedFactor()), 3.f, 0.001f);
	TestEqual(TEXT("Boots: double jump"), JumpRules::Jumps, 2);

	// Swapped: both stand with their feet where the other's were.
	FVector A, B;
	SwapRules::NewCentres(FVector(0, 0, 90), 90.f, FVector(1000, 0, 400), 300.f, A, B);
	TestEqual(TEXT("Player's feet at the giant's"), A, FVector(1000, 0, 190));
	TestEqual(TEXT("Giant's feet at the player's"), B, FVector(0, 0, 300));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialInWorldTest, "AndroidGame2.Special.InWorld", SpecialItemTestsLocal::Flags)
bool FSpecialInWorldTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	FSpecialTestWorld Test;
	AFPSCharacter* Player = Test.Player(FVector(0, 0, 1000.f));
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	const FVector Eye = Player->FindComponentByClass<UCameraComponent>()->GetComponentLocation();

	// The swap gun: the player where the giant was, the giant where the player was.
	{
		AEnemyCreature* Giant = Test.Creature(EEnemyKind::Giant, FVector(1500.f, 0, 1000.f), 180.f);
		const FVector Theirs = Giant->GetActorLocation(), Mine = Player->GetActorLocation();
		Player->FireForShots(EWeapon::SwapGun);
		TestTrue(TEXT("Swap: the player is where the giant was"), FVector::Dist2D(Player->GetActorLocation(), Theirs) < 1.f);
		TestTrue(TEXT("Swap: the giant is where the player was"), FVector::Dist2D(Giant->GetActorLocation(), Mine) < 1.f);
		TestEqual(TEXT("Swap: nobody hurt"), Giant->GetHealth(), Giant->GetMaxHealth());
		Player->SetActorLocation(Mine);
		Giant->Destroy();
	}

	// The confusion gun: the one hit fights the other creature, which fights back; the player is left alone.
	AEnemyCreature* Friend = Test.Creature(EEnemyKind::Spear, FVector(600.f, 0, Eye.Z - 20.f), 180.f);
	Player->FireForShots(EWeapon::Confusion);
	TestTrue(TEXT("Hit = confused"), Friend->IsConfused());
	TestEqual(TEXT("... and not hurt"), Friend->GetHealth(), Friend->GetMaxHealth());
	Player->Destroy();
	AEnemyCreature* Foe = Test.Creature(EEnemyKind::Spear, Friend->GetActorLocation() + FVector(130.f, 0, 0), 180.f);
	for (AEnemyCreature* C : { Friend, Foe })
	{
		C->GetCharacterMovement()->GravityScale = 0.f;
	}
	const float FoeFull = Foe->GetHealth();
	float FriendLow = Friend->GetHealth();
	for (int32 i = 0; i < 300 && !Foe->IsDead() && !Friend->IsDead(); ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
		++GFrameCounter; // (the world skips timers and some ticks within one frame number)
		FriendLow = FMath::Min(FriendLow, Friend->GetHealth());
	}
	TestTrue(FString::Printf(TEXT("The other one gets hurt (%.0f of %.0f)"), Foe->GetHealth(), FoeFull), Foe->GetHealth() < FoeFull);
	AddInfo(FString::Printf(TEXT("The confused one was at %.0f"), FriendLow));
	TestTrue(TEXT("It still counts as an enemy"), Friend->IsA<AEnemyBase>() && Friend->IsConfused());
	return true;
}

#endif
