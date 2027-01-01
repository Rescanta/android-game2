#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Game/Shop.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Player/SpecialItems.h"
#include "Player/WeaponModels.h"
#include "Player/WeaponPictogram.h"
#include "World/ShopRoom.h"
#include "World/ShopRoomRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopRoomRulesTest, "AndroidGame2.Shop.RoomLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FShopRoomRulesTest::RunTest(const FString& Parameters)
{
	using namespace ShopRoomRules;
	const int32 Count = Shop::BuyList().Num();
	TestTrue(TEXT("Every weapon has a place"), Columns(Count) * Rows >= Count);
	for (const float W : { 1920.f, 2160.f, 2400.f, 2520.f })
	{
		for (int32 i = 0; i < Count; ++i)
		{
			const FBox2D C = Cell(i, Count, W);
			TestTrue(TEXT("On the screen"), C.Min.X >= 0.f && C.Max.X <= W && C.Min.Y >= 0.f && C.Max.Y <= 780.f);
			TestTrue(TEXT("Wide enough for a thumb"), C.GetSize().X >= 200.f);
			for (int32 k = 0; k < i; ++k)
			{
				const FBox2D O = Cell(k, Count, W);
				TestFalse(TEXT("Cells don't overlap"), C.Min.X < O.Max.X - 0.1f && O.Min.X < C.Max.X - 0.1f && C.Min.Y < O.Max.Y - 0.1f && O.Min.Y < C.Max.Y - 0.1f);
			}
			// The weapon in the room is seen in the middle of its cell.
			const FVector P = At(C.GetCenter(), W, WeaponDepth);
			const float TanH = FMath::Tan(FMath::DegreesToRadians(HorizontalFov(W) * 0.5f));
			TestNearlyEqual(TEXT("Seen where the HUD draws its name"), float(W * 0.5f + P.Y / P.X / TanH * W * 0.5f), float(C.GetCenter().X), 0.1f);
		}
		TestTrue(TEXT("Turning weapons don't touch"), MaxWeaponLength(W, Count) < CellWidth(W, Count) * CmPerUnit(WeaponDepth));
		TestTrue(TEXT("...nor reach through the front board or the wall"), WeaponDepth - MaxWeaponLength(W, Count) * 0.5f > FrontDepth - 5.f && WeaponDepth + MaxWeaponLength(W, Count) * 0.5f < WallDepth);
	}
	for (const FVector2D& Size : { FVector2D(90.f, 15.f), FVector2D(20.f, 18.f), FVector2D(12.f, 25.f) })
	{
		const float Scale = ShownScale(Size.X, Size.Y, 90.f, MaxWeaponLength(2400.f, Count));
		TestTrue(TEXT("Upright weapons fit over the shelf"), SeenHeight(Size.X, Size.Y) * Scale <= MaxSeenHeight() + 0.01f && Size.X * Scale <= MaxWeaponLength(2400.f, Count) + 0.01f);
	}
	const FLinearColor G = Grey(FLinearColor(16.f, 1.2f, 0.5f, 1.f));
	TestTrue(TEXT("Grey has no colour and doesn't glow"), G.R == G.G && G.G == G.B && G.R < 0.7f);
	TestTrue(TEXT("Black stays darker than white"), Grey(FLinearColor::Black).R < Grey(FLinearColor::White).R * 0.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopRoomTest, "AndroidGame2.Shop.Room",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FShopRoomTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	AShopRoom* Room = AShopRoom::FindOrMake(World);
	if (TestNotNull(TEXT("The room"), Room))
	{
		TestTrue(TEXT("Only one room"), AShopRoom::FindOrMake(World) == Room);
		TestEqual(TEXT("Every weapon for sale is in it"), Room->NumDisplays(), Shop::BuyList().Num());
		TestTrue(TEXT("Hidden until the shop opens"), Room->IsHidden() && !Room->IsOpen());
		Room->Open(2400.f);
		TestTrue(TEXT("Open"), Room->IsOpen() && !Room->IsHidden());
		Room->SetAffordable(3, false);
		TestTrue(TEXT("Too expensive = grey"), Room->IsGrey(3) && !Room->IsGrey(2));
		Room->SetAffordable(3, true);
		TestFalse(TEXT("Enough money = colour"), Room->IsGrey(3));
		// The special items' painted pictograms (the choice screen).
		for (const EWeapon W : SpecialRules::Items)
		{
			const FWeaponPictogram P = FWeaponPictogram::Make(Room, W);
			TestTrue(FString::Printf(TEXT("Pictogram of %s"), FWeaponSpec::Get(W).Name), P.Shapes.Num() > 1 && FMath::IsNearlyEqual(P.Size.GetMax(), 1.0, 0.001) && P.Size.GetMin() > 0.05);
		}
		TestEqual(TEXT("Outline of a square with a point inside"), FWeaponPictogram::Hull({ { 0, 0 }, { 1, 1 }, { 1, 0 }, { 0.5, 0.4 }, { 0, 1 } }).Num(), 4);
		Room->Close();
		TestTrue(TEXT("Closed"), Room->IsHidden() && !Room->IsOpen());
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// Every rifle is dark green, everything that explodes is red, in hand, on the ground and on its sign (user's wish).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponPaintTest, "AndroidGame2.Weapons.Paint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponPaintTest::RunTest(const FString& Parameters)
{
	for (int32 i = 0; i < int32(EWeapon::Count); ++i)
	{
		const FWeaponSpec& Spec = FWeaponSpec::Get(EWeapon(i));
		if (Spec.IsThrown())
		{
			TestTrue(FString::Printf(TEXT("%s: red"), Spec.Name), PaintOf(EWeapon(i)) == EWeaponPaint::BlastRed);
		}
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	AActor* Owner = World->SpawnActor<AActor>();
	const FWeaponModelKit Plain = FWeaponModelKit::Load(Owner);
	const FWeaponModelKit Kits[] = { Plain, Plain.InSignColours(Owner) };
	for (const FWeaponModelKit& Kit : Kits)
	{
		for (const EWeapon W : { EWeapon::Rifle, EWeapon::EndlessRifle, EWeapon::Sniper, EWeapon::EndlessSniper,
			EWeapon::Blaster, EWeapon::EndlessBlaster, EWeapon::Rocket, EWeapon::C4, EWeapon::Grenade, EWeapon::LongGrenade, EWeapon::Dynamite, EWeapon::Landmines })
		{
			USceneComponent* Root = NewObject<USceneComponent>(Owner);
			Root->RegisterComponent();
			WeaponModels::Build(Owner, Root, W, Kit);
			TArray<USceneComponent*> Parts;
			Root->GetChildrenComponents(true, Parts);
			// What most of it (by volume) is painted with.
			TMap<UMaterialInterface*, double> Volumes;
			for (USceneComponent* C : Parts)
			{
				if (UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(C))
				{
					const FVector S = C->GetRelativeScale3D();
					Volumes.FindOrAdd(Part->GetMaterial(0)) += S.X * S.Y * S.Z;
				}
			}
			Volumes.ValueSort([](double A, double B) { return A > B; });
			UMaterialInterface* const Main = Volumes.Num() ? Volumes.begin()->Key : nullptr;
			FLinearColor Colour(ForceInit);
			const FString Name = FWeaponSpec::Get(W).Name;
			if (!TestNotNull(*Name, Main) || !(Main->GetVectorParameterValue(FName("Color"), Colour) || Main->GetVectorParameterValue(FName("Tint"), Colour)))
			{
				AddError(Name + TEXT(": no colour"));
				continue;
			}
			if (PaintOf(W) == EWeaponPaint::RifleGreen)
			{
				TestTrue(Name + TEXT(": dark green"), Colour.G > Colour.R * 2.f && Colour.G > Colour.B * 2.f && Colour.G < 0.2f);
			}
			else
			{
				TestTrue(Name + TEXT(": red"), Colour.R > Colour.G * 5.f && Colour.R > Colour.B * 5.f);
			}
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// NEW GAME after a death: the reloaded map is paused by the start shop at time 0; the camera moved into the shop must count.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopCameraAtTimeZeroTest, "AndroidGame2.Shop.CameraAtTimeZero",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FShopCameraAtTimeZeroTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AFPSCameraManager* Camera = World->SpawnActor<AFPSCameraManager>();
	if (TestNotNull(TEXT("Controller"), PC) && TestNotNull(TEXT("Camera manager"), Camera))
	{
		PC->PlayerCameraManager = Camera;
		Camera->InitializeFor(PC);
		TestEqual(TEXT("The clock hasn't moved"), World->GetTimeSeconds(), 0.0);
		Camera->bUseClientSideCameraUpdates = false; // (no local player here)
		Camera->UpdateCamera(0.f);
		TestTrue(TEXT("The camera counts as updated"), Camera->GetCameraCacheTime() > 0.f);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
