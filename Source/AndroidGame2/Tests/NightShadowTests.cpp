#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Game/DayCycle.h"
#include "Game/Shop.h"
#include "Player/Weapons.h"
#include "World/Crocodile.h"
#include "World/Fireplace.h"
#include "World/LakeTerrain.h"
#include "World/ShadowPainter.h"

namespace NightShadowTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowPainterTest, "AndroidGame2.World.DrawnShadows", NightShadowTestsLocal::Flags)
bool FShadowPainterTest::RunTest(const FString& Parameters)
{
	// A 100 x 100 m patch, 10 px per metre. A tree at the middle: 0.3 m trunk, crown of 2 m radius 5 m up.
	const TArray<FShadowCaster> Tree = {
		FShadowCaster::MakeTrunk(FVector2D::ZeroVector, 0.3f, 5.f, 0.5f),
		FShadowCaster::MakeBlob(FVector2D::ZeroVector, 2.f, 3.f, 7.f, 0.5f),
	};
	{
		// Sun 45 deg up, light travelling +X: the crown's shadow lands 5 m along +X, nothing on the sunny side.
		FShadowPainter P(FVector2D(-50, -50), FVector2D(50, 50), 1000);
		P.PaintSun(Tree, 45.f, 0.f);
		TestTrue(TEXT("crown shadow 5 m away from the sun"), P.At(FVector2D(5.f, 0.f)) < 200);
		TestEqual(TEXT("sunny side lit"), int32(P.At(FVector2D(-5.f, 0.f))), 255);
		TestEqual(TEXT("beside it lit"), int32(P.At(FVector2D(5.f, 6.f))), 255);
		TestTrue(TEXT("trunk shadow on the way"), P.At(FVector2D(1.5f, 0.f)) < 200);
		TestTrue(TEXT("leaves let some light through"), P.At(FVector2D(5.f, 0.f)) > 60);
	}
	{
		// High noon: the shadow sits right under the tree; a low sun stretches it (but never past MaxShadowLength).
		FShadowPainter Noon(FVector2D(-50, -50), FVector2D(50, 50), 1000);
		Noon.PaintSun(Tree, 82.f, 0.f);
		TestTrue(TEXT("noon: under the tree"), Noon.At(FVector2D(0.5f, 0.f)) < 200);
		TestEqual(TEXT("noon: short"), int32(Noon.At(FVector2D(4.f, 0.f))), 255);
		FShadowPainter Low(FVector2D(-50, -50), FVector2D(50, 50), 1000);
		Low.PaintSun(Tree, 6.f, 90.f);
		TestTrue(TEXT("low sun: long shadow along +Y"), Low.At(FVector2D(0.f, 30.f)) < 200);
		TestEqual(TEXT("...not past the cap"), int32(Low.At(FVector2D(0.f, FShadowPainter::MaxShadowLength + 12.f))), 255);
	}
	{
		// A fire 4 m west of the tree: its trunk throws a shadow away from the fire (east), out to the light's reach.
		FShadowPainter P(FVector2D(-50, -50), FVector2D(50, 50), 1000);
		P.PaintPoint(Tree, FVector2D(-4.f, 0.f), FireRules::LightHeightM, FireRules::LightRadiusM);
		TestTrue(TEXT("behind the trunk: shadow"), P.At(FVector2D(4.f, 0.f)) < 128);
		TestEqual(TEXT("between fire and tree: lit"), int32(P.At(FVector2D(-2.f, 0.f))), 255);
		TestEqual(TEXT("off to the side: lit"), int32(P.At(FVector2D(4.f, 3.f))), 255);
		TestEqual(TEXT("past the light's reach: nothing"), int32(P.At(FVector2D(12.f, 0.f))), 255);
	}
	{
		// The house box throws a solid shadow; blurring softens the edge.
		FShadowPainter P(FVector2D(-50, -50), FVector2D(50, 50), 1000);
		P.PaintSun({ FShadowCaster::MakeBox(FVector2D::ZeroVector, FVector2D(5.f, 4.f), 0.f, 7.f, 0.6f) }, 45.f, 0.f);
		TestTrue(TEXT("house shadow"), P.At(FVector2D(8.f, 0.f)) < 128);
		P.Blur(2);
		TestTrue(TEXT("soft edge"), P.At(FVector2D(11.99f, 0.f)) > 102 && P.At(FVector2D(11.99f, 0.f)) < 255);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteepLakeTest, "AndroidGame2.World.SteepLake", NightShadowTestsLocal::Flags)
bool FSteepLakeTest::RunTest(const FString& Parameters)
{
	// The crocodile strikes much closer to the shore now: 35 cm deep within ~2 m of the shoreline.
	FLakeTerrain T;
	for (const float Theta : { 0.f, 1.f, 2.5f, -1.2f })
	{
		float Waterline = -1.f, Deep = -1.f;
		for (float Out = 0.f; Out < 10.f; Out += 0.05f)
		{
			const FVector2D P = T.PointAt(Theta, -Out);
			const float H = T.Height(P.X, P.Y);
			if (Waterline < 0.f && H < 0.f)
			{
				Waterline = Out;
			}
			if (Deep < 0.f && -H >= CrocodileRules::AttackDepthCm / 100.f)
			{
				Deep = Out;
			}
		}
		TestTrue(FString::Printf(TEXT("%.1f: water starts near the shore line (%.2f m)"), Theta, Waterline), Waterline > 0.f && Waterline < 1.5f);
		TestTrue(FString::Printf(TEXT("%.1f: crocodile depth within ~1 m of the water's edge (%.2f m)"), Theta, Deep - Waterline), Deep > Waterline && Deep - Waterline < 1.2f);
		const FVector2D Far = T.PointAt(Theta, -(FLakeTerrain::ShoreBandMetres + 3.f));
		TestTrue(TEXT("past the shore band: the flat floor"), FMath::IsNearlyEqual(T.Height(Far.X, Far.Y), -FLakeTerrain::LakeFloorDepth, 0.01f));
	}
	// Fires: one near the spawn, one across the lake, both on dry walkable land.
	const TArray<FVector2D> Fires = T.FirePlaces();
	TestEqual(TEXT("two fires"), Fires.Num(), 2);
	for (const FVector2D& F : Fires)
	{
		TestTrue(TEXT("fire on walkable land"), T.IsWalkable(F.X, F.Y) && !T.IsUnderWater(F.X, F.Y));
	}
	TestTrue(TEXT("one near the spawn"), FVector2D::Distance(Fires[0], T.PlayerSpawnXY()) < 15.f);
	TestTrue(TEXT("one across the lake"), FVector2D::Distance(Fires[1], T.PlayerSpawnXY()) > 120.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallGunOneTest, "AndroidGame2.Game.WallGunOne", NightShadowTestsLocal::Flags)
bool FWallGunOneTest::RunTest(const FString& Parameters)
{
	const FWeaponSpec& Wall = FWeaponSpec::Get(EWeapon::WallGun);
	TestTrue(TEXT("holds one wall"), Wall.MagazineSize == 1 && Wall.TotalAmmo == 1);
	TestEqual(TEXT("one wall standing at a time"), WallRules::MaxWalls, 1);
	FArsenal A = FArsenal::Empty();
	int32 Money = 100000, Slot = INDEX_NONE;
	TestTrue(TEXT("buy one"), Shop::Buy(A, EWeapon::WallGun, Money, Slot) == Shop::EResult::Ok);
	const int32 Before = Money;
	TestTrue(TEXT("can't buy a second / refill it"), Shop::Buy(A, EWeapon::WallGun, Money, Slot) == Shop::EResult::AlreadyOwned && Money == Before);
	// Its one shot is bought again once it is used up: 2000, never more than one, and no free refill on a new day.
	const int32 Gun = A.FindSlot(EWeapon::WallGun);
	TestEqual(TEXT("ammo costs 2000"), Shop::MagazinePrice(EWeapon::WallGun), 2000);
	TestTrue(TEXT("full: nothing to buy"), Shop::BuyMagazine(A, Gun, Money) == Shop::EResult::Maxed && Money == Before);
	A.SelectSlot(Gun);
	A.State().Ammo = 0;
	A.RefillGuns();
	TestEqual(TEXT("a new day doesn't refill it"), A.StateOfSlot(Gun).TotalAmmo(), 0);
	TestTrue(TEXT("buy the shot"), Shop::BuyMagazine(A, Gun, Money) == Shop::EResult::Ok && Before - Money == 2000);
	TestTrue(TEXT("ready to fire, one shot"), A.StateOfSlot(Gun).Ammo == 1 && A.StateOfSlot(Gun).Reserve == 0);
	TestTrue(TEXT("not a second one"), Shop::BuyMagazine(A, Gun, Money) == Shop::EResult::Maxed);
	Money = Before;
	// Only one upgrade: WALL LENGTH (in the Damage slot), and it makes the wall longer.
	TestTrue(TEXT("wall length upgrade"), Shop::HasUpgrade(EWeapon::WallGun, EUpgrade::Damage));
	TestFalse(TEXT("no reload speed"), Shop::HasUpgrade(EWeapon::WallGun, EUpgrade::ReloadSpeed));
	TestFalse(TEXT("no firing speed"), Shop::HasUpgrade(EWeapon::WallGun, EUpgrade::FireRate));
	TestFalse(TEXT("no more bullets"), Shop::HasUpgrade(EWeapon::WallGun, EUpgrade::MaxAmmo));
	TestEqual(TEXT("named WALL LENGTH"), FString(Shop::UpgradeName(EWeapon::WallGun, EUpgrade::Damage)), FString(TEXT("WALL LENGTH")));
	TestEqual(TEXT("other guns still say DAMAGE"), FString(Shop::UpgradeName(EWeapon::Pistol, EUpgrade::Damage)), FString(TEXT("DAMAGE")));
	const int32 WallSlot = A.FindSlot(EWeapon::WallGun);
	TestTrue(TEXT("upgrade it"), Shop::Upgrade(A, WallSlot, EUpgrade::Damage, Money) == Shop::EResult::Ok && Before - Money == Shop::FirstUpgradeCost);
	TestTrue(TEXT("longer wall"), WallRules::WidthWith(A.GetUpgrades(EWeapon::WallGun)) > WallRules::WidthCm * 1.09f);
	TestEqual(TEXT("shown in metres"), Shop::UpgradeValueText(EWeapon::WallGun, EUpgrade::Damage, A.GetUpgrades(EWeapon::WallGun)), FString(TEXT("6.1 m")));
	return true;
}

#endif
