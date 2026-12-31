#include "Tests/GrandSurvivalBot.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/DamageEvents.h"
#include "Game/LakeSave.h"

namespace GrandSurvivalTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalRulesTest, "AndroidGame2.GrandSurvival.Rules", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalRulesTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvival;
	// Harder with time and with every storey, up to the roof; worth more too.
	TestEqual(TEXT("starts at nothing"), Danger(0.f, 0), 0.f);
	TestEqual(TEXT("five floors and the roof"), MaxFloors, 6);
	int32 UpThere = 0;
	for (int32 F = 0; F < MaxFloors; ++F)
	{
		TestTrue(TEXT("more and more dangerous"), Danger(2400.f, F) > Danger(1500.f, F) + 1.f && Danger(1500.f, F) > Danger(600.f, F) + 1.f && Danger(600.f, F) > Danger(300.f, F) && Danger(300.f, F) > Danger(0.f, F));
		TestTrue(TEXT("points x the storey"), Floor(F).Multiplier == F + 1);
		if (F > 0)
		{
			for (const float T : { 0.f, 300.f, 1500.f })
			{
				TestTrue(TEXT("a storey up is more dangerous at any time"), Danger(T, F) > Danger(T, F - 1));
			}
			TestTrue(TEXT("getting there is worth more"), Floor(F).FirstVisitPoints > Floor(F - 1).FirstVisitPoints);
			UpThere += Floor(F).FirstVisitPoints;
		}
	}
	TestTrue(TEXT("only running up to the roof is worth less than five minutes of fighting"), UpThere <= 60 * Foe(EFoe::Spear).Points);
	for (float D = 0.f; D < 60.f; D += 1.f)
	{
		TestTrue(TEXT("all of it grows"), Inflow(D + 1.f) > Inflow(D) && HealthScale(D + 1.f) > HealthScale(D) && DamageScale(D + 1.f) >= DamageScale(D) && MaxAlive(D + 1.f) >= MaxAlive(D));
		TestTrue(TEXT("no more than the phone can show"), MaxAlive(D) <= MostOfAll);
		for (int32 k = 0; k < NumFoes; ++k)
		{
			const FFoe& F = Foe(EFoe(k));
			TestTrue(FString::Printf(TEXT("danger %.0f: a group of %s can be saved up for"), D, F.Name), F.Cost * HealthScale(D) * (F.GroupSize + (F.GroupSize > 1 ? 1 : 0)) <= MostBudget(D));
		}
	}

	// The score.
	TestEqual(TEXT("a plain kill"), KillPoints(EFoe::Spear, false, 1, 0, 0), 100);
	TestEqual(TEXT("by headshot"), KillPoints(EFoe::Spear, true, 1, 0, 0), 150);
	TestEqual(TEXT("the third of a chain"), KillPoints(EFoe::Spear, false, 3, 0, 0), 120);
	TestEqual(TEXT("a long chain is worth double, not more"), KillPoints(EFoe::Spear, false, 40, 0, 0), 200);
	TestEqual(TEXT("four times as much on floor 4"), KillPoints(EFoe::Spear, false, 1, 3, 3), 400);
	TestEqual(TEXT("shot down the stairs: the lower floor's"), KillPoints(EFoe::Spear, false, 1, 3, 2), 300);
	TestEqual(TEXT("shot up the stairs: the lower floor's"), KillPoints(EFoe::Spear, false, 1, 0, 1), 100);
	TestEqual(TEXT("points are easy to read"), Points(1234567) + TEXT("|") + Points(950) + TEXT("|") + Points(12000), FString(TEXT("1 234 567|950|12 000")));
	TestEqual(TEXT("the clock"), Clock(425), FString(TEXT("7:05")));
	TestEqual(TEXT("no record yet"), RecordLine(FRecord()), FString(TEXT("RECORD: -")));
	TestEqual(TEXT("record"), RecordLine({ 12450, 425, 2 }), FString(TEXT("RECORD: 12 450 points")));

	// Whole games on each floor: who comes, when, how many. Everybody dies 12 s after coming.
	for (int32 F = 0; F < GrandCastleLayout::NumStoreys; ++F)
	{
		FRandomStream Rng(17 + F);
		FRun Run;
		TArray<TPair<EFoe, float>> There;
		float FirstOf[NumFoes];
		for (float& T : FirstOf)
		{
			T = -1.f;
		}
		int32 Groups = 0, NewFloors = 0, Minutes = 0, Most = 0;
		float Last = 0.f, Pause = 0.f;
		for (float T = 0.f; T < 1500.f; T += 0.1f)
		{
			There.RemoveAll([T](const TPair<EFoe, float>& E) { return T > E.Value; });
			int32 Alive[NumFoes] = {};
			int32 All = 0;
			for (const TPair<EFoe, float>& E : There)
			{
				++Alive[int32(E.Key)];
				All += E.Key != EFoe::Thief;
			}
			Most = FMath::Max(Most, All);
			const FRun::FEvents Events = Run.Tick(0.1f, F, Alive, Rng);
			Minutes += Events.Minute > 0;
			NewFloors += Events.NewFloor != INDEX_NONE;
			if (Events.Group.Kind == EFoe::Count)
			{
				continue;
			}
			++Groups;
			const int32 k = int32(Events.Group.Kind);
			Pause = FMath::Max(Pause, T - Last);
			Last = T;
			TestTrue(TEXT("announced the first time, and only then"), Events.Group.bFirst == (FirstOf[k] < 0.f));
			FirstOf[k] = FirstOf[k] < 0.f ? T : FirstOf[k];
			TestTrue(TEXT("not before their time"), Events.Group.Kind == EFoe::Thief || Danger(T + 0.2f, F) >= Foe(Events.Group.Kind).FromDanger);
			TestTrue(TEXT("never more of a kind than allowed"), Alive[k] + Events.Group.Count <= FMath::Max(MostAlive(Events.Group.Kind, Danger(T, F)), 1));
			TestTrue(TEXT("never more in all than allowed"), Events.Group.Kind == EFoe::Thief || Events.Group.Kind == EFoe::Axe || All + Events.Group.Count <= MaxAlive(Danger(T + 0.2f, F)));
			for (int32 i = 0; i < Events.Group.Count; ++i)
			{
				There.Emplace(Events.Group.Kind, T + 12.f);
			}
		}
		FString When;
		for (int32 k = 0; k < NumFoes; ++k)
		{
			When += FString::Printf(TEXT("%s %s, "), Foe(EFoe(k)).Name, *Clock(int32(FirstOf[k])));
			TestTrue(FString::Printf(TEXT("floor %d: %s come within 25 minutes"), F + 1, Foe(EFoe(k)).Name), FirstOf[k] >= 0.f);
		}
		TestTrue(TEXT("time to look round before the red brute comes"), FirstOf[int32(EFoe::Axe)] >= AxeFirstSeconds);
		AddInfo(FString::Printf(TEXT("floor %d: %d groups, at most %d at once; first %s"), F + 1, Groups, Most, *When));
		TestTrue(FString::Printf(TEXT("floor %d: never nobody for long (%.0f s at most, the last ones at %.0f s)"), F + 1, Pause, Last), Pause < 40.f && Last > 1460.f);
		TestEqual(TEXT("every minute counted"), Minutes, 24 + (Run.Seconds >= 1500.f ? 1 : 0));
		TestEqual(TEXT("a new floor is only new once"), NewFloors, F > 0 ? 1 : 0);
		TestTrue(TEXT("somebody comes at once, and all the time"), FMath::Min3(FirstOf[int32(EFoe::Spear)], FirstOf[int32(EFoe::Spider)], FirstOf[int32(EFoe::Archer)]) < 10.f && Groups > 60);
	}
	{
		FRun Run;
		Run.OnKill(EFoe::Spear, false, 0);
		Run.OnKill(EFoe::Spear, false, 0);
		TestTrue(TEXT("two kills at once are a chain"), Run.Chain == 2 && Run.Score == 210);
		const int32 Nobody[NumFoes] = {};
		FRandomStream Rng(1);
		for (int32 i = 0; i < 70; ++i)
		{
			Run.Tick(0.1f, 0, Nobody, Rng);
		}
		Run.OnKill(EFoe::Spear, false, 0);
		TestTrue(TEXT("too late: a new chain"), Run.Chain == 1 && Run.BestChain == 2 && Run.Score == 310);
	}

	// What lies there: on every storey the same halls, never two things in one of them, guns only the game's own.
	const TArray<FSupply> All = Supplies();
	for (int32 F = 0; F < GrandCastleLayout::NumStoreys; ++F)
	{
		const bool bRoof = F == GrandCastleLayout::RoofFloorIndex;
		int32 Count[int32(ESupply::Count)] = {};
		TSet<int32> Halls;
		for (const FSupply& S : All)
		{
			if (S.Floor == F)
			{
				++Count[int32(S.Kind)];
				if (bRoof)
				{
					TestTrue(TEXT("on the roof"), S.Room == INDEX_NONE && GrandCastleLayout::IsWalkableXY(S.At.X, S.At.Y, F));
				}
				else
				{
					const GrandCastleLayout::FRoomSpec& R = GrandCastleLayout::Room(S.Room);
					TestFalse(FString::Printf(TEXT("only one thing in %s"), R.Name), Halls.Contains(S.Room));
					Halls.Add(S.Room);
					TestTrue(TEXT("in its hall"), R.Floor == F && R.Contains(S.At.X, S.At.Y));
				}
				TestTrue(TEXT("a gun has bullets, and the ammo boxes have some for it"), S.Kind != ESupply::Weapon || (GunBullets(S.Weapon) > 0 && BoxBullets(S.Weapon) > 0));
			}
		}
		TestTrue(FString::Printf(TEXT("floor %d: ammo, food, grenades, gold, fury, guns"), F + 1), Count[int32(ESupply::Ammo)] == 6 && Count[int32(ESupply::Food)] == 4 && Count[int32(ESupply::Grenades)] == 2
			&& Count[int32(ESupply::Gold)] == 2 && Count[int32(ESupply::Fury)] == 1 && Count[int32(ESupply::Weapon)] == Guns(F).Num() && Guns(F).Num() >= 2);
	}
	const FArsenal A = StartingArsenal();
	TestTrue(TEXT("pistol without end, knife, two free hands"), A.Has(EWeapon::Pistol) && A.Has(EWeapon::Knife) && A.StateOfSlot(A.FindSlot(EWeapon::Pistol)).bEndlessReserve && A.FirstEmptySlot() != INDEX_NONE && A.NumWeapons() == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalFoesTest, "AndroidGame2.GrandSurvival.FoesReachThePlayer", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalFoesTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvivalBot;
	using GrandSurvival::EFoe;
	FGame G(3);
	if (!TestTrue(TEXT("the game runs"), G.Player && G.GM->IsGrandCastle() && G.GM->GetMatchState() == ELakeMatchState::Playing))
	{
		return false;
	}
	FGameSettings::Get().bAutoFire = false;
	G.GM->SetActorTickEnabled(false); // (nobody but those placed here)
	FGrandCastleNav& Nav = G.Lake->GetGrandCastleNav();
	FRandomStream Rng(11);
	for (int32 F = 0; F < GrandCastleLayout::NumStoreys; ++F)
	{
		// The player stands in a hall (or on the open roof); every kind comes from ~35 m away, some of them from the storey next to it.
		const bool bRoof = F == GrandCastleLayout::RoofFloorIndex;
		FVector Me;
		TestTrue(TEXT("a place to stand"), Nav.NearestFree(bRoof ? FVector2D(12.f, -20.f) : GrandCastleLayout::Room(F * 36 + 14).Center() + FVector2D(3.f, 2.f), F, true, Me));
		G.PutPlayer(Me);
		G.Player->SetInvincible(1e6f);
		struct FWalker { TWeakObjectPtr<AEnemyBase> E; EFoe Kind; float Way = 0.f; float Saw = -1.f; float Near = 1e9f; };
		TArray<FWalker> Walkers;
		for (int32 k = 0; k < GrandSurvival::NumFoes; ++k)
		{
			if (EFoe(k) == EFoe::Thief)
			{
				continue;
			}
			FVector P;
			const int32 From = k == int32(EFoe::Runner) || k == int32(EFoe::Flyer) || k == int32(EFoe::Giant) ? (F == 0 ? 1 : F - 1) : F;
			// (On the roof as in the game: everybody from the storey below, the flyers from outside.)
			const bool bSky = bRoof && (k == int32(EFoe::Flyer) || k == int32(EFoe::Fire));
			if (bSky)
			{
				P = FVector(k == int32(EFoe::Fire) ? 74.f : -20.f, k == int32(EFoe::Fire) ? 10.f : -73.f, GrandCastleLayout::RoofZ - GrandSurvival::SkyBelow);
			}
			if (bSky || TestTrue(TEXT("a place to come from"), Nav.RandomSpot(Me, bRoof ? F - 1 : From, From == F && !bRoof ? 25.f : 30.f, From == F && !bRoof ? 50.f : 140.f, true, Rng, P)))
			{
				FWalker W;
				W.Kind = EFoe(k);
				W.E = G.GM->PlaceGrandFoe(W.Kind, G.AtCm(P), 0.f);
				W.Way = bSky ? FVector::Dist(P, Me) : Nav.WalkMetres(P, Me);
				Walkers.Add(W);
			}
		}
		for (float T = 0.f; T < 75.f; T += G.Dt)
		{
			G.Tick();
			int32 Left = 0;
			for (FWalker& W : Walkers)
			{
				if (W.E.IsValid() && !W.E->IsDead())
				{
					W.Near = FMath::Min(W.Near, float(FVector::Dist(W.E->GetActorLocation(), G.Player->GetActorLocation())) / 100.f);
					W.Saw = W.Saw < 0.f && (W.E->CanSeeTarget() || W.Near < 6.f) ? T : W.Saw; // (one behind the others' backs doesn't see much)
				}
				Left += W.Saw < 0.f;
			}
			if (Left == 0)
			{
				break;
			}
		}
		for (const FWalker& W : Walkers)
		{
			TestTrue(FString::Printf(TEXT("floor %d: %s (%.0f m away) got to the player (nearest %.1f m, there after %.1f s)"), F + 1, GrandSurvival::Foe(W.Kind).Name, W.Way, W.Near, W.Saw), W.Saw >= 0.f);
			if (W.Saw < 0.f && W.E.IsValid())
			{
				AddInfo(FString::Printf(TEXT("  it stands at %s, the player at %s"), *G.FeetM(W.E.Get()).ToCompactString(), *Me.ToCompactString()));
			}
			if (W.E.IsValid())
			{
				W.E->Destroy();
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalNewFoesTest, "AndroidGame2.GrandSurvival.BomberAndThief", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalNewFoesTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvivalBot;
	using GrandSurvival::EFoe;
	FGame G(5);
	if (!TestTrue(TEXT("the game runs"), G.Player != nullptr))
	{
		return false;
	}
	FGameSettings::Get().bAutoFire = false;
	FGrandCastleNav& Nav = G.Lake->GetGrandCastleNav();
	FVector Me, At, Beside;
	const GrandCastleLayout::FRoomSpec& Hall = GrandCastleLayout::Room(8); // the great hall
	Nav.NearestFree(FVector2D(Hall.X0 + 4.f, Hall.Center().Y), 0, true, Me);
	Nav.NearestFree(FVector2D(Hall.X0 + 17.f, Hall.Center().Y), 0, true, At);
	Nav.NearestFree(FVector2D(Hall.X0 + 17.f, Hall.Center().Y + 2.5f), 0, true, Beside);
	G.PutPlayer(Me);
	auto Clear = [&]()
	{
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(G.GM->GetEnemies()))
		{
			if (IsValid(E))
			{
				E->Destroy();
			}
		}
	};
	// Shot far away: the keg takes the one beside it along, and the points are the player's; the player isn't touched.
	{
		AEnemyBase* Bomber = G.GM->PlaceGrandFoe(EFoe::Bomber, G.AtCm(At), 180.f);
		TWeakObjectPtr<AEnemyBase> Other = G.GM->PlaceGrandFoe(EFoe::Spear, G.AtCm(Beside), 180.f);
		G.Tick(3);
		const int32 Before = G.GM->GetGrandRun().Score;
		Bomber->TakeDamage(1e6f, FDamageEvent(), G.PC, G.Player);
		TestTrue(TEXT("the bomber is dead"), Bomber->IsDead());
		G.Tick(12);
		TestTrue(TEXT("its keg killed the one beside it"), !Other.IsValid() || Other->IsDead());
		TestTrue(FString::Printf(TEXT("both count for the player (%d points)"), G.GM->GetGrandRun().Score - Before), G.GM->GetGrandRun().Kills == 2 && G.GM->GetGrandRun().Score - Before >= 220);
		TestEqual(TEXT("13 m away nothing happens to the player"), G.Player->GetHealth(), G.Player->GetMaxHealth());
		Clear();
	}
	// Not shot: it runs up, hisses, blows itself up; whoever stays there loses a good part of their health, no more.
	{
		TWeakObjectPtr<AEnemyBase> Bomber = G.GM->PlaceGrandFoe(EFoe::Bomber, G.AtCm(At), 180.f);
		float T = 0.f, Hurt = 0.f;
		for (; T < 12.f && Hurt <= 0.f; T += G.Dt)
		{
			G.Tick();
			for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(G.GM->GetEnemies()))
			{
				if (IsValid(E) && E != Bomber.Get())
				{
					E->Destroy(); // (the real ones, who begin to come now)
				}
			}
			Hurt = G.Player->GetMaxHealth() - G.Player->GetHealth();
		}
		TestTrue(FString::Printf(TEXT("it blew itself up at the player after %.1f s: %.0f health lost"), T, Hurt), Hurt > 25.f && Hurt < 0.45f * G.Player->GetMaxHealth());
		TestTrue(TEXT("and is gone"), !Bomber.IsValid() || Bomber->IsDead());
		TestEqual(TEXT("no points for that"), G.GM->GetGrandRun().Kills, 2);
		Clear();
	}
	// The thief runs away from the player, does nothing to them, is worth 1000, and is gone after a while.
	{
		G.Player->SetHealth(240.f);
		AEnemyBase* Thief = G.GM->PlaceGrandFoe(EFoe::Thief, G.AtCm(Me + (At - Me) * 0.5f), 180.f);
		const float Near = FVector::Dist(Thief->GetActorLocation(), G.Player->GetActorLocation());
		G.GM->SetActorTickEnabled(false);
		G.Tick(int32(4.f / G.Dt));
		const float Far = FVector::Dist(Thief->GetActorLocation(), G.Player->GetActorLocation());
		TestTrue(FString::Printf(TEXT("he runs away (%.0f m, then %.0f m)"), Near / 100.f, Far / 100.f), Far > Near + 1000.f);
		TestTrue(TEXT("he has hurt nobody"), G.Player->GetHealth() >= 240.f);
		const int32 Before = G.GM->GetGrandRun().Score;
		Thief->TakeDamage(1e6f, FDamageEvent(), G.PC, G.Player);
		G.Tick(2);
		TestTrue(TEXT("a thousand points"), G.GM->GetGrandRun().Score - Before >= 1000);
		TWeakObjectPtr<AEnemyBase> Second = G.GM->PlaceGrandFoe(EFoe::Thief, G.AtCm(At), 180.f);
		float T = 0.f;
		for (; T < 60.f && Second.IsValid(); T += G.Dt)
		{
			G.Tick();
		}
		TestTrue(FString::Printf(TEXT("not caught: gone after %.0f s"), T), T >= GrandSurvival::Thief::StaysSeconds - 1.f && T < 55.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalSuppliesTest, "AndroidGame2.GrandSurvival.Supplies", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalSuppliesTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvivalBot;
	using GrandSurvival::ESupply;
	FGame G(7);
	if (!TestTrue(TEXT("the game runs"), G.Player != nullptr))
	{
		return false;
	}
	FGameSettings::Get().bAutoFire = false;
	FGrandCastleNav& Nav = G.Lake->GetGrandCastleNav();
	const FVector Start = G.FeetM(G.Player);
	G.Tick(2);
	TestEqual(TEXT("all of it found a place"), G.GM->GetGrandSupplies().Num(), GrandSurvival::Supplies().Num());
	for (const ALakeGameMode::FGrandSupply& S : G.GM->GetGrandSupplies())
	{
		TestTrue(FString::Printf(TEXT("%s in %s can be walked to"), GrandSurvival::Name(S.Spec.Kind), S.Spec.Room == INDEX_NONE ? TEXT("the open") : GrandCastleLayout::Room(S.Spec.Room).Name), Nav.WalkMetres(Start, S.Feet) >= 0.f);
		TestTrue(TEXT("on its storey, in its hall"), GrandCastleLayout::RoomAt(S.Feet.X, S.Feet.Y, S.Feet.Z + 0.5f) == S.Spec.Room && GrandCastleLayout::FloorIndexAtZ(S.Feet.Z) == S.Spec.Floor);
	}
	G.Player->SetInvincible(1e6f);
	FArsenal& Arsenal = G.Player->GetArsenalMutable();
	auto Nobody = [&]()
	{
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(G.GM->GetEnemies()))
		{
			if (IsValid(E))
			{
				E->Destroy();
			}
		}
	};
	/** Goes there and stands on it for a moment. */
	auto Step = [&](const FVector& Feet)
	{
		G.PutPlayer(Feet);
		G.Tick(4);
		Nobody();
	};
	auto Find = [&](ESupply Kind, EWeapon Gun = EWeapon::Pistol) -> const ALakeGameMode::FGrandSupply&
	{
		return *G.GM->GetGrandSupplies().FindByPredicate([&](const ALakeGameMode::FGrandSupply& S) { return S.Spec.Kind == Kind && (Kind != ESupply::Weapon || S.Spec.Weapon == Gun); });
	};
	const FVector Away = GrandCastleLayout::PlayerSpawnXY().X < 0.f ? FVector(Start) : Start;

	// No gun yet: an ammo box has nothing for a pistol that never runs out, and stays.
	Step(Find(ESupply::Ammo).Feet);
	TestTrue(TEXT("the ammo box stays"), Find(ESupply::Ammo).Actor->IsThere());
	// The shotgun goes into the free hand by itself, with its shells.
	Step(Find(ESupply::Weapon, EWeapon::Shotgun).Feet);
	const int32 Slot = Arsenal.FindSlot(EWeapon::Shotgun);
	if (TestTrue(TEXT("shotgun taken"), Slot != INDEX_NONE))
	{
		TestEqual(TEXT("with 24 shells"), Arsenal.StateOfSlot(Slot).TotalAmmo(), GrandSurvival::GunBullets(EWeapon::Shotgun));
	}
	TestTrue(TEXT("pistol and knife still there"), Arsenal.Has(EWeapon::Pistol) && Arsenal.Has(EWeapon::Knife));
	Step(Find(ESupply::Weapon, EWeapon::Rifle).Feet);
	TestTrue(TEXT("rifle too"), Arsenal.Has(EWeapon::Rifle));
	// The box: bullets for both; then it is empty for a while, then back.
	const int32 Shells = Arsenal.StateOfSlot(Slot).TotalAmmo(), Rounds = Arsenal.StateOfSlot(Arsenal.FindSlot(EWeapon::Rifle)).TotalAmmo();
	Step(Find(ESupply::Ammo).Feet);
	TestEqual(TEXT("12 shells more"), Arsenal.StateOfSlot(Slot).TotalAmmo(), Shells + GrandSurvival::BoxBullets(EWeapon::Shotgun));
	TestEqual(TEXT("20 rifle bullets more"), Arsenal.StateOfSlot(Arsenal.FindSlot(EWeapon::Rifle)).TotalAmmo(), Rounds + GrandSurvival::BoxBullets(EWeapon::Rifle));
	TestFalse(TEXT("the box is taken"), Find(ESupply::Ammo).Actor->IsThere());
	Step(Away);
	for (int32 i = 0; i < 10 * int32(GrandSurvival::ReturnSeconds(ESupply::Ammo) + 2.f); ++i)
	{
		G.Tick(3);
		Nobody();
	}
	TestTrue(TEXT("and is there again after 50 s"), Find(ESupply::Ammo).Actor->IsThere());
	// Both hands full: a gun on the floor waits for the TAKE button, which swaps it for the emptier one, never for the pistol.
	const ALakeGameMode::FGrandSupply& Sniper = Find(ESupply::Weapon, EWeapon::Sniper);
	Step(Sniper.Feet);
	TestFalse(TEXT("not taken by itself"), Arsenal.Has(EWeapon::Sniper));
	TestTrue(TEXT("TAKE is there"), G.Player->GetPickupInReach() && G.Player->GetPickupInReach()->GetWeapon() == EWeapon::Sniper);
	Arsenal.SelectSlot(Arsenal.FindSlot(EWeapon::Pistol));
	G.Player->TakePickup();
	TestTrue(TEXT("swapped, the pistol and the knife stay"), Arsenal.Has(EWeapon::Sniper) && Arsenal.Has(EWeapon::Pistol) && Arsenal.Has(EWeapon::Knife) && !(Arsenal.Has(EWeapon::Shotgun) && Arsenal.Has(EWeapon::Rifle)));

	// Food only when hurt; grenades up to eight; gold; fury.
	Step(Find(ESupply::Food).Feet);
	TestTrue(TEXT("nobody eats who isn't hurt"), Find(ESupply::Food).Actor->IsThere());
	G.Player->SetHealth(100.f);
	Step(Find(ESupply::Food).Feet);
	TestTrue(FString::Printf(TEXT("+80 health (%.0f)"), G.Player->GetHealth()), G.Player->GetHealth() >= 180.f && G.Player->GetHealth() < 186.f && !Find(ESupply::Food).Actor->IsThere());
	TestEqual(TEXT("three grenades at the start"), G.Player->GetGrenades(), GrandSurvival::StartingGrenades);
	Step(Find(ESupply::Grenades).Feet);
	TestEqual(TEXT("two more"), G.Player->GetGrenades(), GrandSurvival::StartingGrenades + GrandSurvival::GrenadesEach);
	{
		// A kill by headshot gives a little health back, any other doesn't.
		for (const bool bHead : { false, true })
		{
			AEnemyBase* E = G.GM->PlaceGrandFoe(GrandSurvival::EFoe::Spear, G.AtCm(Away), 0.f);
			G.Player->SetHealth(100.f);
			E->TakeNetHit(1e6f, FVector::ForwardVector, bHead, G.PC, G.Player);
			TestTrue(FString::Printf(TEXT("health %.0f after a kill%s"), G.Player->GetHealth(), bHead ? TEXT(" by headshot") : TEXT("")), E->IsDead() && FMath::IsNearlyEqual(G.Player->GetHealth(), bHead ? 100.f + GrandSurvival::HeadshotHealth : 100.f, 0.1f));
			E->Destroy();
		}
	}
	const int32 Before = G.GM->GetGrandRun().Score;
	Step(Find(ESupply::Gold).Feet);
	TestEqual(TEXT("gold is points"), G.GM->GetGrandRun().Score - Before, GrandSurvival::GoldPoints);
	Step(Find(ESupply::Fury).Feet);
	TestTrue(TEXT("fury"), G.Player->GetFuryLeft() > 15.f && G.Player->GetFuryFactor() == GrandSurvival::FuryFactor);
	{
		AEnemyBase* E = G.GM->PlaceGrandFoe(GrandSurvival::EFoe::Brute, G.AtCm(Away), 0.f);
		const float H = E->GetHealth();
		E->TakeDamage(50.f, FDamageEvent(), G.PC, G.Player);
		TestEqual(TEXT("hurts twice as much"), FMath::RoundToInt(H - E->GetHealth()), 100);
		E->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalPlayTest, "AndroidGame2.GrandSurvival.WholePlay", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalPlayTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvivalBot;
	using GrandSurvival::EFoe;
	// Two minutes on floor 1, one on floor 2, played by somebody good; then they are killed. Everybody appears out of sight and
	// far enough away; the score goes up; the record is kept.
	ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
	const int32 OldScore = Saves->BestGrandCastleScore, OldSeconds = Saves->BestGrandCastleSeconds, OldFloor = Saves->BestGrandCastleFloor;
	Saves->BestGrandCastleScore = Saves->BestGrandCastleSeconds = Saves->BestGrandCastleFloor = 0;
	Saves->Write();
	{
		FGame G(21);
		if (!TestTrue(TEXT("the game runs"), G.Player != nullptr))
		{
			return false;
		}
		FGameSettings::Get().bAutoFire = true;
		TestTrue(TEXT("no shop, no money, no briefing"), G.GM->GetMatchState() == ELakeMatchState::Playing && G.GM->GetEuros() == 0 && !G.GM->IsInStartShop());
		FBot Bot(G, Skills[2], 0, 4);
		TSet<TWeakObjectPtr<AEnemyBase>> Known;
		int32 Came = 0, InSight = 0, TooNear = 0, Most = 0;
		for (float T = 0.f; T < 180.f && !G.Player->IsDead(); T += G.Dt)
		{
			Bot.Floor = T < 120.f ? 0 : 1;
			G.Player->SetHealth(FMath::Max(G.Player->GetHealth(), 60.f)); // (this test isn't about how long they live)
			Bot.Tick();
			G.Tick();
			Most = FMath::Max(Most, G.GM->GetAliveEnemies());
			for (AEnemyBase* E : G.GM->GetEnemies())
			{
				if (IsValid(E) && !Known.Contains(E))
				{
					Known.Add(E);
					++Came;
					TooNear += FVector::Dist(E->GetActorLocation(), G.Player->GetActorLocation()) < 1000.f;
					InSight += ALakeGameMode::PlayerSeesBody(*G.World, *G.Player, E, E->GetActorLocation() - FVector(0, 0, E->GetSimpleCollisionHalfHeight()), 30.f, E->GetSimpleCollisionHalfHeight());
				}
			}
		}
		const GrandSurvival::FRun& Run = G.GM->GetGrandRun();
		AddInfo(FString::Printf(TEXT("%d came, at most %d at once, %d killed (%d by headshot), %d points, best chain %d, floor %d"), Came, Most, Run.Kills, Run.Headshots, Run.Score, Run.BestChain, Run.HighestFloor + 1));
		TestTrue(TEXT("enemies come"), Came >= 25);
		TestEqual(TEXT("none appears close to the player"), TooNear, 0);
		TestTrue(FString::Printf(TEXT("none appears in sight (%d)"), InSight), InSight <= 1); // (the player may step round a corner in that very frame)
		TestTrue(TEXT("they die, by the player's hand"), Run.Kills >= 20 && Run.Kills == G.GM->GetKills());
		TestTrue(TEXT("points"), Run.Score > Run.Kills * 60);
		TestEqual(TEXT("up on floor 2"), Run.HighestFloor, 1);
		TestTrue(TEXT("no other mode's money"), G.GM->GetEuros() == 0);

		// The end.
		G.Player->SetInvincible(0.f);
		for (int32 i = 0; i < 20 && !G.Player->IsDead(); ++i)
		{
			G.Player->TakeDamage(1000.f, FDamageEvent(), nullptr, nullptr);
		}
		G.Tick(5);
		TestTrue(TEXT("dead: the game is over"), G.GM->GetMatchState() == ELakeMatchState::Dead);
		TestTrue(TEXT("a new record"), G.GM->IsGrandRecord() && G.GM->GetGrandBest().Score == Run.Score && G.GM->GetGrandBest().Floor == 2);
		const ULakeSaveGame* Now = ULakeSaveGame::LoadOrCreate();
		TestTrue(TEXT("kept in the saves"), Now->BestGrandCastleScore == Run.Score && Now->BestGrandCastleSeconds == int32(Run.Seconds) && Now->BestGrandCastleFloor == 2);
	}
	Saves = ULakeSaveGame::LoadOrCreate();
	Saves->BestGrandCastleScore = OldScore;
	Saves->BestGrandCastleSeconds = OldSeconds;
	Saves->BestGrandCastleFloor = OldFloor;
	Saves->Write();
	return true;
}

/** Nowhere in the castle is a player safe: not in the nook beside a wall pier either, which the way-finding's grid has no way into. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalNoSafeCornerTest, "AndroidGame2.GrandSurvival.NoSafeCorner", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalNoSafeCornerTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvivalBot;
	for (const int32 F : { 1, 3 })
	{
		FGame G(5 + F);
		if (!TestNotNull(TEXT("the game runs"), G.Player))
		{
			return false;
		}
		G.GM->SkipGrandTime(0.f); // (no record)
		FGameSettings::Get().bAutoFire = false;
		G.PutPlayer(FVector(-21.5f, -45.5f, GrandCastleLayout::FloorZ(F)));
		float HurtAt = -1.f;
		int32 Most = 0;
		for (float T = 0.f; T < 90.f && HurtAt < 0.f; T += G.Dt)
		{
			G.Tick();
			Most = FMath::Max(Most, G.GM->GetAliveEnemies());
			HurtAt = G.Player->GetHealth() < G.Player->GetMaxHealth() - 5.f ? T : -1.f;
		}
		FGameSettings::Get().bAutoFire = true;
		AddInfo(FString::Printf(TEXT("floor %d: hurt after %.0f s, %d enemies"), F + 1, HurtAt, Most));
		TestTrue(TEXT("they come"), Most > 0);
		TestTrue(TEXT("and get at who hides there"), HurtAt > 0.f);
	}
	return true;
}

/**
 * How long people live and how much they score: GrandSurvivalBot plays whole games. Slow, so only when asked for:
 * tools/grand-balance.sh. (-grandskills=0,1 -grandfloors=1,4 -grandseeds=3 -grandminutes=40)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandSurvivalBalanceTest, "AndroidGame2.GrandSurvival.Balance", GrandSurvivalTestsLocal::Flags)
bool FGrandSurvivalBalanceTest::RunTest(const FString& Parameters)
{
	using namespace GrandSurvivalBot;
	if (!FParse::Param(FCommandLine::Get(), TEXT("grandbalance")))
	{
		return true;
	}
	auto List = [](const TCHAR* Key, const TCHAR* Default)
	{
		FString S = Default;
		FParse::Value(FCommandLine::Get(), Key, S, false);
		TArray<FString> Parts;
		S.ParseIntoArray(Parts, TEXT(","));
		TArray<int32> Out;
		for (const FString& P : Parts)
		{
			Out.Add(FCString::Atoi(*P));
		}
		return Out;
	};
	const TArray<int32> WhichSkills = List(TEXT("grandskills="), TEXT("0,1,2,3")), Floors = List(TEXT("grandfloors="), TEXT("1"));
	const int32 Seeds = List(TEXT("grandseeds="), TEXT("1"))[0], FirstSeed = List(TEXT("grandseed="), TEXT("1"))[0];
	const float Minutes = List(TEXT("grandminutes="), TEXT("45"))[0];
	for (const int32 F : Floors)
	{
		for (const int32 K : WhichSkills)
		{
			for (int32 Seed = FirstSeed; Seed < FirstSeed + Seeds; ++Seed)
			{
				const double T0 = FPlatformTime::Seconds();
				FGame G(Seed * 977 + K);
				if (!TestTrue(TEXT("the game runs"), G.Player && G.GM->IsGrandCastle()))
				{
					return false;
				}
				G.GM->SkipGrandTime(0.f); // (never a record: only the test WholePlay looks at that)
				FGameSettings::Get().bAutoFire = true;
				FBot Bot(G, Skills[K], FMath::Max(0, F - 1), Seed * 31 + K);
				FString Path;
				float NextLine = 60.f;
				float AliveSum = 0.f;
				int32 Frames = 0;
				float Before = G.Player->GetHealth();
				double HurtSum = 0.0, HealSum = 0.0;
				while (!G.Player->IsDead() && G.GM->GetGrandRun().Seconds < Minutes * 60.f)
				{
					if (F == 0)
					{
						Bot.Floor = FMath::Min(GrandSurvival::MaxFloors - 1, int32(G.GM->GetGrandRun().Seconds / 120.f)); // (floor 0: climbs, one storey every 2 minutes)
					}
					Bot.Tick();
					G.Tick();
					++Frames;
					AliveSum += G.GM->GetAliveEnemies();
					const float H = G.Player->GetHealth();
					HurtSum += FMath::Max(0.f, Before - H);
					HealSum += FMath::Max(0.f, H - Before);
					Before = H;
					if (G.GM->GetGrandRun().Seconds >= NextLine)
					{
						NextLine += 60.f;
						const FArsenal& A = G.Player->GetArsenal();
						FString Guns;
						for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
						{
							const EWeapon W = A.GetWeaponInSlot(i);
							if (!A.IsSlotEmpty(i) && W != EWeapon::Knife && W != EWeapon::Pistol)
							{
								Guns += FString::Printf(TEXT(" %s %d"), FWeaponSpec::Get(W).Name, A.StateOfSlot(i).TotalAmmo());
							}
						}
						UE_LOG(LogTemp, Display, TEXT("GB   %s f%d s%d  %2.0f min: health %3.0f, alive %4.1f, kills %3d, points %6d, hurt %4.0f, healed %4.0f, grenades %d, floor %d,%s"), Skills[K].Name, F, Seed,
							G.GM->GetGrandRun().Seconds / 60.f, H, AliveSum / Frames, G.GM->GetGrandRun().Kills, G.GM->GetGrandRun().Score, HurtSum, HealSum, G.Player->GetGrenades(), G.GM->GetGrandRun().FloorIndex + 1, *Guns);
						AliveSum = 0.f;
						Frames = 0;
						HurtSum = HealSum = 0.0;
					}
				}
				const GrandSurvival::FRun& R = G.GM->GetGrandRun();
				UE_LOG(LogTemp, Display, TEXT("GB %s f%d s%d  DIED AT %s  points %d  kills %d  (%.0f s to work out)"), Skills[K].Name, F, Seed, *GrandSurvival::Clock(int32(R.Seconds)), R.Score, R.Kills,
					FPlatformTime::Seconds() - T0);
			}
		}
	}
	return true;
}

#endif
