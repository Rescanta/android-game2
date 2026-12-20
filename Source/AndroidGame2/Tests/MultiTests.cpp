#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Game/MultiRules.h"
#include "Game/SurvivalRules.h"
#include "World/LakeTerrain.h"

namespace MultiTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMultiRulesTest, "AndroidGame2.Game.MultiRules", MultiTestsLocal::Flags)
bool FMultiRulesTest::RunTest(const FString& Parameters)
{
	using namespace MultiRules;
	// Only the pistol, the knife and the shotgun, pistol in hand.
	const FArsenal A = StartingArsenal();
	TestEqual(TEXT("three weapons"), A.NumCarried(), 3);
	TestTrue(TEXT("pistol"), A.Has(EWeapon::Pistol));
	TestTrue(TEXT("knife"), A.Has(EWeapon::Knife));
	TestTrue(TEXT("shotgun"), A.Has(EWeapon::Shotgun));
	TestEqual(TEXT("pistol in hand"), A.GetCurrent(), EWeapon::Pistol);
	TestTrue(TEXT("pistol unlimited"), IsUnlimited(EWeapon::Pistol));
	TestFalse(TEXT("shotgun not"), IsUnlimited(EWeapon::Shotgun));

	// The pistol never runs out: shoot a whole magazine and more, the reserve stays full.
	FArsenal B = StartingArsenal();
	const int32 Full = B.StateOfSlot(0).Reserve;
	for (int32 Shot = 0; Shot < 500; ++Shot)
	{
		FRifleState S = B.StateOfSlot(0);
		if (S.Ammo <= 0)
		{
			S.Ammo = S.MagazineSize; // reloaded from the reserve
			S.Reserve -= S.MagazineSize;
		}
		--S.Ammo;
		B.SetSlotState(0, S);
		KeepUnlimitedFull(B);
	}
	TestTrue(TEXT("pistol never empty"), !B.StateOfSlot(0).IsEmpty());
	TestTrue(TEXT("reserve topped up"), B.StateOfSlot(0).Reserve >= FMath::Min(Full, B.StateOfSlot(0).MagazineSize));
	// The shotgun counts down as always.
	const int32 ShotgunSlot = B.FindSlot(EWeapon::Shotgun);
	FRifleState G = B.StateOfSlot(ShotgunSlot);
	G.Ammo -= 1;
	B.SetSlotState(ShotgunSlot, G);
	KeepUnlimitedFull(B);
	TestEqual(TEXT("shotgun not refilled"), B.StateOfSlot(ShotgunSlot).Ammo, G.Ammo);

	// HUD: the unlimited pistol shows only its magazine, no total.
	FRifleState P = A.StateOfSlot(0);
	P.Ammo = 7;
	TestEqual(TEXT("magazine only"), AmmoText(P, true), FString(TEXT("7")));
	TestTrue(TEXT("others show the total"), AmmoText(P, false).Contains(TEXT("/")));
	TestTrue(TEXT("knife shows nothing"), AmmoText(A.StateOfSlot(A.FindSlot(EWeapon::Knife)), true).IsEmpty());

	// Joining: an IPv4 address only.
	TestTrue(TEXT("lan ip"), IsValidIPv4(TEXT("192.168.1.23")));
	TestTrue(TEXT("spaces trimmed"), IsValidIPv4(TEXT(" 10.0.0.5 ")));
	TestFalse(TEXT("too few parts"), IsValidIPv4(TEXT("192.168.1")));
	TestFalse(TEXT("too many"), IsValidIPv4(TEXT("1.2.3.4.5")));
	TestFalse(TEXT("over 255"), IsValidIPv4(TEXT("192.168.1.256")));
	TestFalse(TEXT("letters"), IsValidIPv4(TEXT("192.168.a.1")));
	TestFalse(TEXT("empty part"), IsValidIPv4(TEXT("192..1.1")));
	TestFalse(TEXT("empty"), IsValidIPv4(TEXT("")));

	// Players: side by side, game over only when both are down, the first group waits for player 2.
	TestTrue(TEXT("spawns apart"), FVector2D::Distance(SpawnXY(0), SpawnXY(1)) >= 2.f);
	TestFalse(TEXT("one alive: on"), IsGameOver(1, 2));
	TestTrue(TEXT("both down: over"), IsGameOver(0, 2));
	TestTrue(TEXT("alone and down: over"), IsGameOver(0, 1));
	TestFalse(TEXT("waits alone"), CanStart(1));
	TestTrue(TEXT("starts with two"), CanStart(2));

	// The fog only at the edges: the middle (and most of the square) is clear, the band starts before the wall.
	TestFalse(TEXT("middle clear"), InFogBand(FVector2D::ZeroVector));
	TestFalse(TEXT("most of the square clear"), InFogBand(FVector2D(WalkHalfMetres - 6.f, 0.f)));
	TestTrue(TEXT("fog at the wall"), InFogBand(FVector2D(0.f, -WalkHalfMetres)));
	for (int32 L = 1; L < NumFogLayers; ++L)
	{
		TestTrue(TEXT("layers go outwards"), FogLayerDistance[L] > FogLayerDistance[L - 1]);
		TestTrue(TEXT("and get thicker"), FogLayerOpacity[L] > FogLayerOpacity[L - 1]);
	}
	TestEqual(TEXT("the last one is solid"), FogLayerOpacity[NumFogLayers - 1], 1.f);
	TestTrue(TEXT("floor reaches past the solid sheet"), FloorHalfMetres > WalkHalfMetres + FogLayerDistance[NumFogLayers - 1]);
	TestTrue(TEXT("survival groups fit inside"), WalkHalfMetres >= SurvivalRules::ArenaHalfMetres);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMultiFieldTest, "AndroidGame2.World.MultiField", MultiTestsLocal::Flags)
bool FMultiFieldTest::RunTest(const FString& Parameters)
{
	// The multiplayer square: plain (no grass, no fog over the field), walkable up to the wall, flat.
	const FLakeTerrain T = FLakeTerrain::MakeMultiArena();
	TestTrue(TEXT("arena"), T.bArena);
	TestTrue(TEXT("plain: no grass"), T.bPlainArena);
	TestTrue(TEXT("fog band"), T.bEdgeFog);
	TestEqual(TEXT("walkable half"), T.ArenaHalf, MultiRules::WalkHalfMetres);
	TestTrue(TEXT("walkable inside"), T.DistanceInsideBoundary(0.f, 0.f) > 0.f && T.DistanceInsideBoundary(MultiRules::WalkHalfMetres - 1.f, 0.f) > 0.f);
	TestTrue(TEXT("not past the wall"), T.DistanceInsideBoundary(MultiRules::WalkHalfMetres + 1.f, 0.f) < 0.f);
	TestEqual(TEXT("flat"), T.Height(10.f, -20.f), T.Height(-40.f, 35.f));
	TestTrue(TEXT("ground covers the fog band"), T.HalfX >= MultiRules::FloorHalfMetres);
	TestEqual(TEXT("single player survival keeps its fog field"), FLakeTerrain::MakeArena(SurvivalRules::ArenaHalfMetres).bEdgeFog, false);
	return true;
}

#endif
