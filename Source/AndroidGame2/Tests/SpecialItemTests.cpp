#include "Audio/MusicRules.h"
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
#include "Player/HealthRegen.h"
#include "Player/SpecialItems.h"
#include "World/LakeTerrain.h"
#include "Engine/StaticMesh.h"
#include "Player/Explosives.h"
#include "Player/WallBlock.h"
#include "StaticMeshResources.h"
#include "World/LakeWorld.h"
#include "World/TreeShapes.h"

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
	TestEqual(TEXT("17 special items"), SpecialRules::NumItems, 17);
	TestEqual(TEXT("The Lake's last day"), SpecialRules::LastDay, LevelPlans::MaxLakeDays);
	TestEqual(TEXT("Two halves"), SpecialRules::HalfDays * 2, SpecialRules::LastDay);

	for (int32 Day = 1; Day <= SpecialRules::LastDay; ++Day)
	{
		// None: nothing for 13 days, all but instinct and the landmines on the ground on day 14 (an old save without a choice too).
		for (const EPlan Plan : { EPlan::None, EPlan::NotChosen })
		{
			FArsenal A = FArsenal::Starting();
			const TArray<EWeapon> Ground = SpecialRules::BeginDay(A, Choice(Plan), Day);
			TestEqual(FString::Printf(TEXT("None: on the ground on day %d"), Day), Ground.Num(), Day == 14 ? SpecialRules::NumGroundItems : 0);
			for (const EWeapon Never : { EWeapon::Instinct, EWeapon::Landmines })
			{
				TestFalse(TEXT("None: never instinct or landmines"), Ground.Contains(Never) || Choice(Plan).Allows(Never, Day));
			}
			TestEqual(TEXT("None: nothing handed over"), A.NumCarried(), 1);
			TestFalse(TEXT("None: no boots, no dash"), A.bJumpBoots || A.bDash);
		}
		// One: the item on its 7 days only, and never the rest.
		for (int32 i = 0; i < SpecialRules::NumItems; ++i)
		{
			const EWeapon W = SpecialRules::Item(i);
			for (const EPlan Plan : { EPlan::FirstHalf, EPlan::LastHalf })
			{
				FArsenal A = FArsenal::Starting();
				const bool bDue = Plan == EPlan::FirstHalf ? Day <= 7 : Day >= 8;
				const TArray<EWeapon> Ground = SpecialRules::BeginDay(A, Choice(Plan, W), Day);
				const bool bHas = FArsenal::IsPerk(W) ? A.HasPerk(W) : A.Has(W);
				TestEqual(FString::Printf(TEXT("%s on day %d (plan %d)"), FWeaponSpec::Get(W).Name, Day, int32(Plan)), bHas, bDue);
				TestEqual(TEXT("One: nothing else on the ground"), Ground.Num(), 0);
			}
		}
	}

	// Day 8: the first-half item goes; as the only weapon it leaves the knife behind.
	FArsenal A = FArsenal::Empty();
	A.SetSlot(0, EWeapon::DeathKnife);
	SpecialRules::BeginDay(A, Choice(EPlan::FirstHalf, EWeapon::DeathKnife), 8);
	TestFalse(TEXT("Taken away on day 8"), A.Has(EWeapon::DeathKnife));
	TestTrue(TEXT("Never bare-handed"), A.Has(EWeapon::Knife));

	// No free slot: it lies on the ground instead.
	FArsenal Full = FArsenal::Empty();
	const EWeapon Four[] = { EWeapon::Pistol, EWeapon::Knife, EWeapon::Shotgun, EWeapon::Sniper };
	for (int32 i = 0; i < 4; ++i)
	{
		Full.SetSlot(i, Four[i]);
	}
	const TArray<EWeapon> Ground = SpecialRules::BeginDay(Full, Choice(EPlan::LastHalf, EWeapon::SwapGun), 8);
	TestTrue(TEXT("Hands full: on the ground"), Ground.Num() == 1 && Ground[0] == EWeapon::SwapGun);

	const FLakeTerrain Terrain;
	// They lie apart from each other, and past the sniper rifle and the shotgun of day 1 (3.8 m ahead).
	for (int32 i = 0; i < SpecialRules::NumGroundItems; ++i)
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
	}
	for (int32 i = 0; i < SpecialRules::NumItems; ++i)
	{
		TestTrue(TEXT("Described"), FString(SpecialRules::Describe(SpecialRules::Item(i))).Len() > 10);
		const FString Word = SpecialRules::ShortName(SpecialRules::Item(i));
		TestTrue(TEXT("Named in one word"), Word.Len() >= 4 && Word.Len() <= 10 && !Word.Contains(TEXT(" ")) && Word != TEXT("NONE"));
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
	B.bJumpBoots = B.bDash = B.bRage = true;
	FLakeSaveEntry E;
	E.StoreArsenal(B);
	E.StoreSpecialChoice(Choice(EPlan::LastHalf, EWeapon::WireGun));
	FArsenal C;
	E.RestoreArsenal(C);
	TestTrue(TEXT("Saved: weapon, boots, headhunter bonus"), C.Has(EWeapon::Headhunter) && C.bJumpBoots && C.bDash && C.bRage && !C.bInstinct && C.HeadhunterBonus == 17);
	TestTrue(TEXT("Saved: the choice"), E.GetSpecialChoice().Plan == EPlan::LastHalf && E.GetSpecialChoice().Item == EWeapon::WireGun);
	{
		// A save from when the thighs were the last weapon: its numbers still mean the same things.
		FLakeSaveEntry Old = E;
		Old.Slots[0] = 24;
		Old.Slots[2] = 18; // the wire gun
		Old.Slots[3] = 25; // "empty" then, the rifle now
		Old.Upgrades.SetNum(25 * int32(EUpgrade::Count));
		FArsenal D;
		Old.RestoreArsenal(D);
		TestTrue(TEXT("Older save: same weapons"), D.Has(EWeapon::Thighs) && D.Has(EWeapon::WireGun) && !D.Has(EWeapon::Rifle));
	}
	TestTrue(TEXT("The rifle is an ordinary weapon"), !IsSpecialItem(EWeapon::Rifle) && IsSpecialItem(EWeapon::EndlessRifle) && IsSpecialItem(EWeapon::Dash));
	TestTrue(TEXT("Older save: not chosen"), FLakeSaveEntry().GetSpecialChoice().Plan == EPlan::NotChosen);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInstinctTest, "AndroidGame2.Special.Instinct", SpecialItemTestsLocal::Flags)
bool FInstinctTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	// All 14 days, and no weapon can be upgraded on any of them.
	for (int32 Day = 1; Day <= SpecialRules::LastDay; ++Day)
	{
		FArsenal A = FArsenal::Starting();
		int32 Money = 100000;
		const TArray<EWeapon> Ground = SpecialRules::BeginDay(A, Choice(EPlan::OwnDays, EWeapon::Instinct), Day);
		TestTrue(FString::Printf(TEXT("Had on day %d, nothing on the ground"), Day), A.bInstinct && Ground.Num() == 0);
		TestTrue(TEXT("No upgrades"), Shop::Upgrade(A, 0, EUpgrade::Damage, Money) == Shop::EResult::NoUpgrades && Money == 100000);
		int32 Slot = INDEX_NONE;
		TestTrue(TEXT("Weapons and magazines are still sold"), Shop::Buy(A, EWeapon::Pistol, Money, Slot) == Shop::EResult::Ok);
	}
	// Upgrades from the start shop are taken off and paid back in full.
	{
		FArsenal A = FArsenal::Starting();
		int32 Money = Shop::StartingEuros;
		Shop::Upgrade(A, 0, EUpgrade::Damage, Money);
		Shop::Upgrade(A, 0, EUpgrade::Damage, Money);
		Shop::Upgrade(A, 0, EUpgrade::FireRate, Money);
		TestTrue(TEXT("Upgrades cost something"), Money < Shop::StartingEuros);
		TestEqual(TEXT("All paid back"), Shop::RefundUpgrades(A, Money), 400 + 440 + 400);
		TestTrue(TEXT("... and gone"), Money == Shop::StartingEuros && A.GetUpgrades(EWeapon::Knife).IsZero());
	}
	// 6 health a second, 1 while it is low.
	{
		FLowHealthRegen Regen;
		float Got = 0.f;
		for (int32 i = 0; i < 605; ++i)
		{
			Got += Regen.Tick(1.f / 60.f, true, InstinctRules::PerSecond(false));
		}
		TestEqual(TEXT("60 health in 10 s"), Got, 60.f);
		TestEqual(TEXT("Low health: as slowly as without it"), InstinctRules::PerSecond(true), FLowHealthRegen::PointsPerSecond);
		TestTrue(TEXT("... and the screen says so"), FString(SpecialRules::Describe(EWeapon::Instinct)).Contains(TEXT("only +1 while your health is below 30%")) && MusicRules::IntenseHealthFraction == 0.3f);
		TestEqual(TEXT("A long frame gives all of its points"), FLowHealthRegen().Tick(1.5f, true, 2.f), 3.f);
	}
	FArsenal B = FArsenal::Starting();
	B.bInstinct = true;
	FLakeSaveEntry E;
	E.StoreArsenal(B);
	E.StoreSpecialChoice(Choice(EPlan::OwnDays, EWeapon::Instinct));
	FArsenal C;
	E.RestoreArsenal(C);
	TestTrue(TEXT("Saved"), C.bInstinct && !C.bRage && E.GetSpecialChoice().Plan == EPlan::OwnDays && E.GetSpecialChoice().HasItemOn(14));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRageTest, "AndroidGame2.Special.Rage", SpecialItemTestsLocal::Flags)
bool FRageTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	RageRules::FRage R;
	auto Run = [&R](float Seconds, bool bNear)
	{
		for (int32 i = 0; i < FMath::RoundToInt(Seconds * 60.f); ++i)
		{
			R.Tick(1.f / 60.f, bNear);
		}
	};
	Run(5.f, false);
	TestEqual(TEXT("Never below normal"), R.Factor(), 1.f);
	Run(10.f, true);
	TestNearlyEqual(TEXT("+5% a second"), R.Factor(), 1.5f, 0.001f);
	Run(1.f, false);
	TestNearlyEqual(TEXT("-20% a second"), R.Factor(), 1.3f, 0.001f);
	Run(5.f, false);
	TestEqual(TEXT("Back to normal"), R.Factor(), 1.f);

	FSpecialTestWorld W;
	AFPSCharacter* P = W.Player(FVector(0, 0, 5000));
	// (Beside the player: straight ahead, auto fire would kill them by headshot.)
	AEnemyCreature* Near = W.Creature(EEnemyKind::Spear, FVector(0, 900, 5000));
	AEnemyCreature* Far = W.Creature(EEnemyKind::Spear, FVector(0, 6000, 5000));
	if (!TestTrue(TEXT("Spawned"), P && Near && Far))
	{
		return false;
	}
	P->Tick(2.f);
	TestEqual(TEXT("Nothing without the item"), P->GetRage().Bonus, 0.f);
	P->GetArsenalMutable().bRage = true;
	P->Tick(2.f);
	TestNearlyEqual(TEXT("An enemy 9 m away for 2 s"), P->GetRage().Bonus, 0.1f, 0.001f);
	const float Before = Far->GetHealth();
	Far->TakeDamage(10.f, FDamageEvent(), nullptr, P);
	TestNearlyEqual(TEXT("More damage to a far enemy too"), Before - Far->GetHealth(), 11.f, 0.01f);
	const float NearBefore = Near->GetHealth();
	Near->TakeDamage(10.f, FDamageEvent(), nullptr, Far);
	TestNearlyEqual(TEXT("Not when somebody else hits"), NearBefore - Near->GetHealth(), 10.f, 0.01f);
	Near->SetActorLocation(FVector(0, 1500, 5000));
	P->Tick(0.25f);
	TestNearlyEqual(TEXT("15 m away: it goes down"), P->GetRage().Bonus, 0.05f, 0.001f);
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
	// The rifle likewise.
	{
		FRifleState G = FRifleState::FromSpec(S(E::EndlessRifle));
		int32 Shots = 0;
		bool bReloaded = false;
		for (int32 i = 0; i < 4000; ++i)
		{
			G.Tick(0.1f);
			Shots += G.TryFire() ? 1 : 0;
			bReloaded |= G.IsReloading();
		}
		TestTrue(TEXT("Endless rifle: never runs out, but reloads"), Shots > S(E::Rifle).TotalAmmo && bReloaded && !G.IsEmpty());
		TestTrue(TEXT("Endless rifle: the rifle otherwise"), S(E::EndlessRifle).Damage == S(E::Rifle).Damage && S(E::EndlessRifle).MagazineSize == S(E::Rifle).MagazineSize);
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
	TestTrue(TEXT("Confusion gun: bullets only"), Ups(E::Confusion) == 1 && Shop::HasUpgrade(E::Confusion, EUpgrade::MaxAmmo));
	{
		// Each upgrade: one more bullet, always 30000.
		FArsenal C = FArsenal::Starting();
		C.SetSlot(1, E::Confusion);
		TestEqual(TEXT("Confusion gun: 1 bullet at first"), C.StateOfSlot(1).TotalAmmo(), 1);
		int32 Euros = 3 * 30000 - 1;
		for (int32 i = 1; i <= 2; ++i)
		{
			TestTrue(TEXT("... upgraded"), Shop::Upgrade(C, 1, EUpgrade::MaxAmmo, Euros) == Shop::EResult::Ok);
			TestEqual(TEXT("... 30000 each"), Euros, (3 - i) * 30000 - 1);
			TestEqual(TEXT("... one more bullet, loaded at once"), C.StateOfSlot(1).Ammo, 1 + i);
			TestEqual(TEXT("... shown in the shop"), Shop::UpgradeValueText(E::Confusion, EUpgrade::MaxAmmo, C.GetUpgrades(E::Confusion)), FString::FromInt(1 + i));
		}
		TestTrue(TEXT("... 29999 is not enough"), Shop::Upgrade(C, 1, EUpgrade::MaxAmmo, Euros) == Shop::EResult::NotEnoughMoney);
		FRifleState Used = C.StateOfSlot(1);
		Used.Ammo = 0;
		C.SetSlotState(1, Used);
		C.RefillGuns();
		TestEqual(TEXT("... all back the next day"), C.StateOfSlot(1).TotalAmmo(), 3);
		TestEqual(TEXT("... sold for half the upgrades"), Shop::SellPrice(E::Confusion, C.GetUpgrades(E::Confusion)), 30000);
	}
	TestEqual(TEXT("Headhunter: none"), Ups(E::Headhunter), 0);
	for (const E W : { E::EndlessBlaster, E::EndlessWallGun, E::EndlessSniper, E::EndlessRifle, E::WireGun, E::DeathKnife, E::SwapGun, E::DarkLaser })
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
	TestTrue(TEXT("Looks"), LooksLike(E::EndlessBlaster) == E::Blaster && LooksLike(E::EndlessWallGun) == E::WallGun && LooksLike(E::EndlessSniper) == E::Sniper && LooksLike(E::EndlessRifle) == E::Rifle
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
	// The view: as the enemy faced; up or down at it only if it is in front then.
	const FRotator Faced = SwapRules::NewView(180.f, FVector(1000, 0, 0), FVector(0, 0, 1000));
	TestNearlyEqual(TEXT("Swap view: faces the enemy still"), FMath::Abs(FRotator::NormalizeAxis(Faced.Yaw)), 180.0, 0.01);
	TestNearlyEqual(TEXT("Swap view: looks up at it"), Faced.Pitch, 45.0, 0.01);
	const FRotator Away = SwapRules::NewView(0.f, FVector(1000, 0, 0), FVector(0, 0, 1000));
	TestTrue(TEXT("Swap view: it faced away, so the player does, level"), FMath::IsNearlyZero(Away.Yaw) && FMath::IsNearlyZero(Away.Pitch));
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

	// ... and each faces the way the other did, whether they faced each other (180), or not.
	APlayerController* Control = Test.World->SpawnActor<APlayerController>();
	Control->Possess(Player);
	const FVector Home = Player->GetActorLocation();
	for (const float Yaw : { 180.f, 90.f, 0.f })
	{
		Player->SetActorLocation(Home);
		Control->SetControlRotation(FRotator::ZeroRotator);
		AEnemyCreature* Giant = Test.Creature(EEnemyKind::Giant, FVector(1500.f, 0, 1000.f), Yaw);
		Player->FireForShots(EWeapon::SwapGun);
		TestTrue(FString::Printf(TEXT("Swap, enemy facing %.0f: swapped"), Yaw), Player->GetActorLocation().X > 1400.f);
		TestTrue(FString::Printf(TEXT("Swap, enemy facing %.0f: the player faces that way"), Yaw),
			FMath::Abs(FRotator::NormalizeAxis(Control->GetControlRotation().Yaw - Yaw)) < 0.1f);
		TestTrue(FString::Printf(TEXT("Swap, enemy facing %.0f: it faces as the player did"), Yaw), FMath::Abs(FRotator::NormalizeAxis(Giant->GetActorRotation().Yaw)) < 0.1f);
		Giant->Destroy();
	}
	Player->SetActorLocation(Home);
	Control->SetControlRotation(FRotator::ZeroRotator);
	Player->SetActorRotation(FRotator::ZeroRotator);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShotAlertTest, "AndroidGame2.Enemy.ShotAlert", SpecialItemTestsLocal::Flags)
bool FShotAlertTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	FSpecialTestWorld Test;
	auto Spear = [&](float X, float Y) { return Test.Creature(EEnemyKind::Spear, FVector(X, Y, 0), 180.f); };
	AEnemyCreature* Near = Spear(5000.f, 400.f);
	AEnemyCreature* Aside = Spear(5000.f, 900.f);
	AEnemyCreature* Behind = Spear(9000.f, 0.f);
	TestFalse(TEXT("Walks at first"), Near->IsRunning());
	AEnemyBase::AlertAlongShot(Test.World, FVector::ZeroVector, FVector(8000.f, 0, 0));
	TestTrue(TEXT("A bullet passing 4 m away: runs"), Near->IsRunning());
	TestFalse(TEXT("9 m away: still walks"), Aside->IsRunning());
	TestFalse(TEXT("Past where the bullet landed: still walks"), Behind->IsRunning());

	AEnemyCreature* Hit = Spear(20000.f, 0.f);
	AEnemyCreature* Fellow = Spear(20000.f, 1000.f);
	AEnemyCreature* FarOff = Spear(20000.f, 3000.f);
	Hit->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr);
	TestTrue(TEXT("Hurt: it and the one 10 m from it run"), Hit->IsRunning() && Fellow->IsRunning());
	TestFalse(TEXT("One 30 m away still walks"), FarOff->IsRunning());

	// Giants walk up too, and run for good once they or somebody near them is hurt.
	AEnemyCreature* Giant = Test.Creature(EEnemyKind::Giant, FVector(40000.f, 0.f, 0.f), 180.f);
	AEnemyCreature* Friend = Spear(40000.f, 900.f);
	AEnemyCreature* Other = Test.Creature(EEnemyKind::Giant, FVector(60000.f, 0.f, 0.f), 180.f);
	TestFalse(TEXT("Giants walk at first"), Giant->IsRunning() || Other->IsRunning());
	Friend->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr);
	TestTrue(TEXT("Somebody hurt 9 m from him: the giant runs"), Giant->IsRunning());
	TestFalse(TEXT("The other giant still walks"), Other->IsRunning());
	Other->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr);
	TestTrue(TEXT("Hurt himself: runs"), Other->IsRunning());

	// A real shot from the player's gun that misses.
	AFPSCharacter* Player = Test.Player(FVector(0, 50000.f, 0));
	AEnemyCreature* Missed = Spear(3000.f, 50300.f);
	Player->FireForShots(EWeapon::Pistol);
	TestEqual(TEXT("Missed"), Missed->GetHealth(), Missed->GetMaxHealth());
	TestTrue(TEXT("The player's near miss makes it run"), Missed->IsRunning());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDashTest, "AndroidGame2.Special.Dash", SpecialItemTestsLocal::Flags)
bool FDashTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	// On the ground (the lake's yard) and in the air: about 9 m straight ahead, then no faster than a walk.
	for (const bool bAir : { false, true })
	{
		FSpecialTestWorld Test;
		ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
		const FLakeTerrain Terrain;
		const FVector2D At = Terrain.PlayerSpawnXY() * 100.f;
		AFPSCharacter* Player = Test.Player(FVector(At, Lake->GetGroundZ(At) + (bAir ? 3000.f : 100.f)));
		UCharacterMovementComponent* Move = Player->GetCharacterMovement();
		Move->bRunPhysicsWithNoController = true;
		Move->SetMovementMode(MOVE_Falling); // (possessing the player does that in the game)
		auto Tick = [&](int32 Frames)
		{
			for (int32 i = 0; i < Frames; ++i)
			{
				Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
				++GFrameCounter;
			}
		};
		// Away from the water: along the bank, back past the spawn.
		Player->SetActorRotation(FRotator(0.f, Terrain.PlayerSpawnYawDegrees() + 180.f, 0.f));
		Tick(bAir ? 3 : 30);
		TestFalse(TEXT("Not without the item"), Player->TryDash());
		Player->GetArsenalMutable().bDash = true;
		const FVector From = Player->GetActorLocation(), Dir = Player->GetActorForwardVector();
		TestTrue(TEXT("Standing / flying"), Move->MovementMode == (bAir ? MOVE_Falling : MOVE_Walking));
		TestTrue(TEXT("Dashes"), Player->TryDash());
		TestFalse(TEXT("Not twice at once"), Player->TryDash());
		Tick(8);
		const FVector Way = Player->GetActorLocation() - From;
		const float Ahead = FVector::DotProduct(Way, Dir);
		TestTrue(FString::Printf(TEXT("%s: %.0f cm ahead"), bAir ? TEXT("Air") : TEXT("Ground"), Ahead), Ahead > 800.f && Ahead < 1050.f);
		TestTrue(TEXT("Straight"), (FVector(Way.X, Way.Y, 0.f) - Dir * Ahead).Size() < 40.f);
		TestTrue(TEXT("No longer rushing"), Move->Velocity.Size2D() <= AFPSCharacter::WalkSpeed + 1.f);
		TestFalse(TEXT("Not again right away"), Player->TryDash());
		Tick(FMath::CeilToInt(DashRules::CooldownSeconds * 30.f));
		TestTrue(TEXT("Again after 3 s"), Player->TryDash());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeShapesTest, "AndroidGame2.Lake.TreeShapes", SpecialItemTestsLocal::Flags)
bool FTreeShapesTest::RunTest(const FString& Parameters)
{
	// The baked shapes (tools/art/tree_shapes.py) are the real models: every corner of a mesh lies in one of its cells.
	for (const TCHAR* Kind : { TEXT("Pine"), TEXT("Tree"), TEXT("TwistedTree"), TEXT("OldTree") })
	{
		const bool bOld = FCString::Strcmp(Kind, TEXT("OldTree")) == 0;
		for (int32 i = 1; i <= (bOld ? 1 : 5); ++i)
		{
			const FString Name = bOld ? FString(TEXT("SM_OldTree")) : FString::Printf(TEXT("SM_QT_%s_%d"), Kind, i);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/%s/%s.%s"), bOld ? TEXT("OldTree") : TEXT("Lake/Meshes"), *Name, *Name));
			const FTreeShape* Shape = FTreeShape::Find(Name);
			if (!TestNotNull(*(Name + TEXT(" mesh")), Mesh) || !TestNotNull(*(Name + TEXT(" shape")), Shape))
			{
				continue;
			}
			TSet<FIntVector> Cells;
			for (int32 c = 0; c < Shape->Num; ++c)
			{
				Cells.Add(FIntVector(Shape->Cells[c * 3], Shape->Cells[c * 3 + 1], Shape->Cells[c * 3 + 2]));
			}
			const FPositionVertexBuffer& V = Mesh->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
			int32 In = 0;
			for (uint32 v = 0; v < V.GetNumVertices(); ++v)
			{
				const FVector P = FVector(V.VertexPosition(v)) / Shape->CellCm;
				In += Cells.Contains(FIntVector(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z)));
			}
			TestTrue(FString::Printf(TEXT("%s: %d of %d corners in its shape"), *Name, In, V.GetNumVertices()), In > 0.97f * V.GetNumVertices());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWireOnTreesTest, "AndroidGame2.Special.WireOnTrees", SpecialItemTestsLocal::Flags)
bool FWireOnTreesTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	FSpecialTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	AFPSCharacter* Player = Test.Player(FVector(0, 0, 5000.f));
	if (!TestNotNull(TEXT("lake"), Lake) || !TestNotNull(TEXT("player"), Player))
	{
		return false;
	}
	Player->GetCharacterMovement()->GravityScale = 0.f;
	Player->GetCharacterMovement()->bRunPhysicsWithNoController = true; // (the engine moves nobody without one)
	UCameraComponent* Eye = Player->FindComponentByClass<UCameraComponent>();
	// Every tree, from 15 m away on 4 sides, aimed at its trunk low down and at the middle of its crown: always caught.
	int32 Shots = 0, Caught = 0, AtTree = 0;
	const TArray<ALakeWorld::FFellableTree>& Trees = Lake->GetFellableTrees();
	for (const ALakeWorld::FFellableTree& T : Trees)
	{
		const FTreeShape* Shape = FTreeShape::Find(T.Mesh->GetName());
		if (!TestNotNull(TEXT("shape"), Shape))
		{
			return false;
		}
		// The crown: the middle of all its cells in the upper half.
		FVector Sum = FVector::ZeroVector;
		for (int32 c = 0; c < Shape->Num; ++c)
		{
			Sum += (FVector(Shape->Cells[c * 3], Shape->Cells[c * 3 + 1], Shape->Cells[c * 3 + 2]) + 0.5) * Shape->CellCm;
		}
		const FVector Foot = T.MeshT.GetLocation(), Crown = T.MeshT.TransformPosition(Sum / Shape->Num);
		for (int32 Side = 0; Side < 4; ++Side)
		{
			for (const FVector& Aim : { Foot + FVector(0, 0, 200.f), Crown })
			{
				Player->ReleaseWire();
				Player->SetActorLocation(FVector(FVector2D(Aim), Foot.Z + 250.f) + FRotator(0.f, Side * 90.f, 0.f).Vector() * 1500.f);
				Eye->SetWorldRotation((Aim - Eye->GetComponentLocation()).Rotation());
				Player->FireForShots(EWeapon::WireGun);
				++Shots;
				Caught += Player->IsWired();
				FVector Hook;
				AtTree += Lake->TraceTrees(Eye->GetComponentLocation(), Eye->GetForwardVector(), WireRules::LeavesFromCm, 3000.f, Hook);
			}
		}
	}
	TestTrue(TEXT("Shots were fired"), Shots > 200);
	TestEqual(TEXT("The wire always catches"), Caught, Shots);
	TestTrue(FString::Printf(TEXT("%d of %d meet a tree"), AtTree, Shots), AtTree > 0.97f * Shots);

	// Past a tree, over its top: nothing there. A felled one is gone too.
	const ALakeWorld::FFellableTree First = Trees[0];
	const FVector Foot = First.MeshT.GetLocation();
	FVector Hook;
	const FVector Low = Foot + FVector(300.f, 0, 200.f);
	TestTrue(TEXT("Standing: caught"), Lake->TraceTrees(Low, FVector(-1, 0, 0), 0.f, 400.f, Hook));
	TestFalse(TEXT("Twigs right in front: shot past"), Lake->TraceTrees(Low, FVector(-1, 0, 0), WireRules::LeavesFromCm, 400.f, Hook));
	TestFalse(TEXT("Over the top: not"), Lake->TraceTrees(Foot + FVector(300.f, 0, 4000.f), FVector(-1, 0, 0), 0.f, 400.f, Hook));
	Lake->FellTree(0, FVector(1, 0, 0));
	TestFalse(TEXT("Felled: not"), Lake->TraceTrees(Low, FVector(-1, 0, 0), 0.f, 400.f, Hook));

	// It pulls the player up into the crown.
	const ALakeWorld::FFellableTree& Up = Trees[1];
	const FVector Top = Up.MeshT.GetLocation() + FVector(0, 0, 450.f);
	Player->ReleaseWire();
	Player->SetActorLocation(Up.MeshT.GetLocation() + FVector(1200.f, 0, 300.f));
	Eye->SetWorldRotation((Top - Eye->GetComponentLocation()).Rotation());
	Player->FireForShots(EWeapon::WireGun);
	Lake->TraceTrees(Eye->GetComponentLocation(), Eye->GetForwardVector(), WireRules::LeavesFromCm, 3000.f, Hook);
	const float Before = FVector::Dist(Player->GetActorLocation(), Hook);
	for (int32 i = 0; i < 45; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
		++GFrameCounter;
	}
	const float After = FVector::Dist(Player->GetActorLocation(), Hook);
	TestTrue(FString::Printf(TEXT("Pulled to the hook (%.0f -> %.0f cm)"), Before, After), Before > 300.f && After < WireRules::HangCm + 20.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOwnBlastTest, "AndroidGame2.Weapons.OwnBlast", SpecialItemTestsLocal::Flags)
bool FOwnBlastTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	FSpecialTestWorld Test;
	AFPSCharacter* Player = Test.Player(FVector(0, 0, 1000.f));
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	const FWeaponSpec& Rocket = FWeaponSpec::Get(EWeapon::Rocket);
	auto Hurt = [&](const FVector& Off, AActor* By)
	{
		Player->Heal(1000.f);
		const float Full = Player->GetHealth();
		AExplosive::Blast(Test.World, Player->GetActorLocation() + Off, Rocket.BlastRadiusCm, Rocket.BlastDamage, By, nullptr);
		return Full - Player->GetHealth();
	};
	const float Close = Hurt(FVector(60.f, 0, -60.f), Player), Near = Hurt(FVector(200.f, 0, 0), Player);
	TestTrue(FString::Printf(TEXT("At the feet: a lot (%.0f), not dead from full health"), Close), Close > 150.f && Close < 240.f);
	TestTrue(FString::Printf(TEXT("2 m away: less (%.0f)"), Near), Near > 20.f && Near < Close);
	TestEqual(TEXT("5 m away: nothing"), Hurt(FVector(500.f, 0, 0), Player), 0.f);
	TestEqual(TEXT("Somebody else's: nothing"), Hurt(FVector(60.f, 0, 0), nullptr), 0.f);
	for (const EWeapon W : { EWeapon::Rocket, EWeapon::Grenade, EWeapon::LongGrenade, EWeapon::Dynamite, EWeapon::C4 })
	{
		const float R = FWeaponSpec::Get(W).BlastRadiusCm;
		TestTrue(FString::Printf(TEXT("%s hurts up close, not at its full reach"), FWeaponSpec::Get(W).Name),
			ExplosiveRules::SelfDamageAt(R, 50.f) > 100.f && ExplosiveRules::SelfDamageAt(R, R * 0.7f) == 0.f);
	}

	// A wall in between is cover; one rocket into it brings it down, a grenade doesn't.
	auto RaiseWall = [&]()
	{
		AWallBlock* Wall = AWallBlock::Raise(Test.World, FVector(1000.f, 0, 900.f), 90.f, 0.01f);
		for (int32 i = 0; i < 30; ++i)
		{
			Wall->Tick(1.f / 30.f);
		}
		return Wall;
	};
	AWallBlock* Wall = RaiseWall();
	Player->SetActorLocation(FVector(900.f, 0, 1000.f));
	TestEqual(TEXT("Behind the wall: safe"), Hurt(FVector(160.f, 0, 0), Player), 0.f);
	Player->SetActorLocation(FVector(0, 0, 1000.f));
	auto Shoot = [&](EWeapon W)
	{
		AExplosive* E = AExplosive::Launch(Test.World, W, FVector(300.f, 0, 1000.f), FVector(3000.f, 0, 0), 100.f, Player);
		for (int32 i = 0; i < 120 && IsValid(E); ++i)
		{
			E->Tick(1.f / 30.f);
		}
		return !IsValid(E);
	};
	TestTrue(TEXT("Grenade went off"), Shoot(EWeapon::Grenade));
	TestFalse(TEXT("The wall stands after a grenade"), Wall->IsCrumbling());
	TestTrue(TEXT("Rocket went off"), Shoot(EWeapon::Rocket));
	TestTrue(TEXT("One rocket: the wall comes down"), Wall->IsCrumbling());
	return true;
}

#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerJumpTest, "AndroidGame2.Player.Jump", SpecialItemTestsLocal::Flags)
bool FPlayerJumpTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	FSpecialTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	const FVector2D At = FLakeTerrain().PlayerSpawnXY() * 100.f;
	const FVector Start(At, Lake->GetGroundZ(At) + 100.f);
	AFPSCharacter* Player = Test.Player(Start);
	UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true;
	Move->SetMovementMode(MOVE_Falling);
	constexpr float Dt = 1.f / 60.f;
	auto Tick = [&]() { Test.World->Tick(LEVELTICK_All, Dt); ++GFrameCounter; };
	auto Settle = [&]() { for (int32 i = 0; i < 90; ++i) { Tick(); } return Move->IsMovingOnGround(); };
	auto Tap = [&]() { Player->StartJump(); Player->StopJump(); }; // pressed and let go within one frame

	// A short tap: as high as ever (2.26 m), up and down in half the 1.36 s it used to take.
	TestTrue(TEXT("Standing"), Settle());
	const float Z0 = Player->GetActorLocation().Z;
	float Top = Z0, Air = 0.f;
	Tap();
	for (int32 i = 0; i < 120; ++i)
	{
		Tick();
		Top = FMath::Max(Top, float(Player->GetActorLocation().Z));
		if (Move->IsFalling()) { Air += Dt; }
		else if (Air > 0.f) { break; }
	}
	TestTrue(FString::Printf(TEXT("Height %.0f cm"), Top - Z0), Top - Z0 > 195.f && Top - Z0 < 240.f);
	TestTrue(FString::Printf(TEXT("%.2f s in the air"), Air), Air > 0.55f && Air < 0.78f);
	TestEqual(TEXT("Ordinary gravity after landing"), Move->GravityScale, 1.f);

	// Getting up takes as long as getting down, whatever the frame rate.
	for (const float Fps : { 30.f, 60.f, 120.f })
	{
		TestTrue(TEXT("Standing before the timing"), Settle());
		const float From = Player->GetActorLocation().Z;
		float Up = 0.f, Down = 0.f, High = From;
		Tap();
		for (int32 i = 0; i < 300; ++i)
		{
			Test.World->Tick(LEVELTICK_All, 1.f / Fps);
			++GFrameCounter;
			if (!Move->IsFalling())
			{
				if (Up > 0.f) { break; }
				continue;
			}
			High = FMath::Max(High, float(Player->GetActorLocation().Z));
			(Move->Velocity.Z > 0.f ? Up : Down) += 1.f / Fps;
		}
		AddInfo(FString::Printf(TEXT("Jump at %.0f fps: up %.3f s, down %.3f s, %.0f cm high"), Fps, Up, Down, High - From));
		TestTrue(TEXT("Up in 0.34 s"), FMath::Abs(Up - 0.34f) < 0.05f);
		TestTrue(TEXT("Down in 0.34 s"), FMath::Abs(Down - 0.34f) < 0.05f);
	}

	// Stepping off an edge 3 m up: down at the same pace as after a jump (0.39 s, not 0.78 s).
	{
		TestTrue(TEXT("Standing before the edge"), Settle());
		Player->SetActorLocation(Player->GetActorLocation() + FVector(0, 0, 300.f));
		Move->SetMovementMode(MOVE_Falling);
		float Fall = 0.f;
		while (Move->IsFalling() && Fall < 3.f) { Tick(); Fall += Dt; }
		AddInfo(FString::Printf(TEXT("3 m down off an edge: %.3f s"), Fall));
		TestTrue(TEXT("Off an edge as fast as a jump"), FMath::Abs(Fall - 0.39f) < 0.06f);
	}

	// Pressed just before landing: jumps on landing. Pressed at the top: no second jump.
	TestTrue(TEXT("Standing again"), Settle());
	Tap();
	Tick(); Tick();
	while (Move->IsFalling() && Move->Velocity.Z > 0.f) { Tick(); }
	Tap();
	Tick();
	TestTrue(TEXT("No jump in mid-air"), Move->Velocity.Z < 100.f);
	while (Move->IsFalling() && Player->GetActorLocation().Z > Z0 + 100.f) { Tick(); }
	Tap();
	bool bAgain = false;
	for (int32 i = 0; i < 12; ++i) { Tick(); bAgain |= Move->Velocity.Z > 600.f; }
	TestTrue(TEXT("A press just before landing jumps"), bAgain);

	// Just off the ground without having jumped (a bump at a run): still jumps; later: no.
	for (const bool bLate : { false, true })
	{
		TestTrue(TEXT("Standing before the ledge"), Settle());
		Player->SetActorLocation(Player->GetActorLocation() + FVector(0, 0, 1500.f));
		Move->SetMovementMode(MOVE_Falling);
		for (int32 i = 0; i < (bLate ? 30 : 4); ++i) { Tick(); }
		Tap();
		Tick(); Tick();
		TestTrue(bLate ? TEXT("Long off the ground: no jump") : TEXT("Just off the ground: jumps"), (Move->Velocity.Z > 600.f) != bLate);
		for (int32 i = 0; i < 180; ++i) { Tick(); }
	}

	// Thrown (blaster) in the middle of a jump: ordinary gravity.
	TestTrue(TEXT("Standing before the throw"), Settle());
	Tap();
	Tick(); Tick();
	TestEqual(TEXT("Jump gravity"), Move->GravityScale, AFPSCharacter::JumpGravity);
	Player->LaunchCharacter(FVector(0, 0, 500.f), true, true);
	TestEqual(TEXT("Thrown: ordinary gravity"), Move->GravityScale, 1.f);
	// Thrown while standing: ordinary gravity all the way too.
	for (int32 i = 0; i < 90; ++i) { Tick(); }
	TestTrue(TEXT("Standing before the second throw"), Settle());
	Player->LaunchCharacter(FVector(0, 0, 500.f), true, true);
	Tick(); Tick();
	TestTrue(TEXT("Thrown off the ground"), Move->IsFalling());
	TestEqual(TEXT("Thrown off the ground: ordinary gravity"), Move->GravityScale, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScopeReloadTest, "AndroidGame2.Weapons.ScopeReload", SpecialItemTestsLocal::Flags)
bool FScopeReloadTest::RunTest(const FString& Parameters)
{
	using namespace SpecialItemTestsLocal;
	FSpecialTestWorld W;
	AFPSCharacter* P = W.Player(FVector(0, 0, 5000));
	UCameraComponent* Cam = P ? P->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!TestNotNull(TEXT("Camera"), Cam))
	{
		return false;
	}
	FArsenal& A = P->GetArsenalMutable();
	auto Run = [P](float Seconds) { for (float T = 0.f; T < Seconds; T += 0.02f) { P->Tick(0.02f); } };
	for (const EWeapon Gun : { EWeapon::Sniper, EWeapon::Rifle })
	{
		const bool bScope = Gun == EWeapon::Sniper;
		A.SetSlot(A.GetSlot(), Gun);
		P->SetAiming(false);
		Run(1.f);
		const float Hip = Cam->FieldOfView;
		P->SetAiming(true);
		Run(1.f);
		const float Aimed = Cam->FieldOfView;
		TestTrue(TEXT("Zoomed in"), Aimed < Hip - 1.f);
		TestEqual(TEXT("Through the scope"), P->IsScoped(), bScope);
		// The magazine's last bullet: the reload starts by itself.
		A.State().Ammo = 1;
		P->SetFiring(true);
		P->Tick(0.02f);
		P->SetFiring(false);
		TestTrue(TEXT("Reloading"), A.State().IsReloading());
		TestFalse(TEXT("No scope from the first moment"), P->IsScoped());
		TestEqual(TEXT("Only a scope ends the aiming"), P->IsAiming(), !bScope);
		Run(0.4f);
		TestTrue(TEXT("Still reloading"), A.State().IsReloading());
		TestNearlyEqual(TEXT("The view while reloading"), Cam->FieldOfView, bScope ? Hip : Aimed, 0.01f);
		// AIM pressed meanwhile: only once it is loaded.
		P->SetAiming(true);
		while (A.State().IsReloading())
		{
			TestFalse(TEXT("No scope while reloading"), P->IsScoped());
			P->Tick(0.02f);
		}
		Run(1.f);
		TestEqual(TEXT("The scope again when loaded"), P->IsScoped(), bScope);
	}
	return true;
}

