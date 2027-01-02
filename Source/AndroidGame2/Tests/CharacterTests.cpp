#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/CharacterLook.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Player/CharacterFigure.h"
#include "Player/FPSCharacter.h"
#include "World/CharacterPreviewRoom.h"

namespace CharacterTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	bool Overlaps(const FBox2D& A, const FBox2D& B)
	{
		return A.Min.X < B.Max.X - 0.5f && B.Min.X < A.Max.X - 0.5f
			&& A.Min.Y < B.Max.Y - 0.5f && B.Min.Y < A.Max.Y - 0.5f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterLookRulesTest, "AndroidGame2.Character.LookRulesAndPacking", CharacterTestsLocal::Flags)
bool FCharacterLookRulesTest::RunTest(const FString& Parameters)
{
	// Minimum variety requirements from the user request.
	TestTrue(TEXT("at least 5 distinct outfits"), FCharacterLook::NumOutfits >= 5);
	TestTrue(TEXT("at least 6 distinct faces"), FCharacterLook::NumFaces >= 6);
	TestTrue(TEXT("NONE plus at least 5 masks"), FCharacterLook::NumMasks >= 6);
	TestTrue(TEXT("at least 4 helmet styles (always worn)"), FCharacterLook::NumHelmets >= 4);
	TestEqual(TEXT("20 x 20 colours"), FCharacterLook::NumColors, 400);
	TSet<uint32> Different;
	for (int32 i = 0; i < FCharacterLook::NumColors; ++i)
	{
		Different.Add(FCharacterLook::PaletteColor(i).ToPackedARGB());
		TestEqual(TEXT("swatch and material wear the same colour"), FCharacterLook::SwatchUI(FCharacterLook::PaletteColor(i)), FCharacterLook::PaletteLinear(i));
	}
	TestTrue(FString::Printf(TEXT("hardly any colour twice (%d different)"), Different.Num()), Different.Num() >= 390);
	for (int32 i = 0; i < FCharacterLook::NumFaces; ++i)
	{
		TestFalse(TEXT("no smirk (user's wish)"), FString(FCharacterLook::FaceName(i)).Contains(TEXT("SMIRK")) || FCharacterLook::FaceTexture(i) == 3);
	}
	TestEqual(TEXT("the last face's picture"), FCharacterLook::FaceTexture(FCharacterLook::NumFaces - 1), 7);
	TestEqual(TEXT("mask 0 is NONE"), FString(FCharacterLook::MaskName(0)), FString(TEXT("NONE")));

	// Every helmet style is a real helmet (no "none" choice), and no skull mask exists anywhere.
	for (int32 i = 0; i < FCharacterLook::NumHelmets; ++i)
	{
		const FString Name(FCharacterLook::HelmetName(i));
		TestFalse(FString::Printf(TEXT("helmet %d is not none"), i), Name.Equals(TEXT("NONE"), ESearchCase::IgnoreCase) || Name.IsEmpty());
		TestFalse(FString::Printf(TEXT("helmet %d has no skull"), i), Name.Contains(TEXT("SKULL"), ESearchCase::IgnoreCase));
	}
	for (int32 i = 0; i < FCharacterLook::NumMasks; ++i)
	{
		const FString Name(FCharacterLook::MaskName(i));
		TestFalse(FString::Printf(TEXT("mask %d has no skull"), i), Name.Contains(TEXT("SKULL"), ESearchCase::IgnoreCase));
	}
	TestEqual(TEXT("mask 3 is plain white HOCKEY"), FString(FCharacterLook::MaskName(3)), FString(TEXT("HOCKEY")));
	TestEqual(TEXT("mask 7 is WELDING MASK"), FString(FCharacterLook::MaskName(7)), FString(TEXT("WELDING MASK")));
	TestEqual(TEXT("8 mask slots (NONE + 7 masks)"), FCharacterLook::NumMasks, 8);
	// Every combination index is valid, has a label, and packs/unpacks losslessly.
	const FCharacterLook Def = FCharacterLook::Default();
	TestTrue(TEXT("default is valid"), Def.IsValid());
	TestEqual(TEXT("default round-trips"), FCharacterLook::Unpack(Def.Pack()), Def);

	auto CheckField = [&](auto SetFn, int32 Count, const TCHAR* FieldName)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			FCharacterLook L = Def;
			SetFn(L, uint16(i));
			TestTrue(FString::Printf(TEXT("%s %d valid"), FieldName, i), L.IsValid());
			const FCharacterLook Back = FCharacterLook::Unpack(L.Pack());
			TestEqual(FString::Printf(TEXT("%s %d packs cleanly"), FieldName, i), Back, L);
			FCharacterLook Parsed;
			TestTrue(FString::Printf(TEXT("%s %d string parses"), FieldName, i), FCharacterLook::ParseString(L.ToCompactString(), Parsed));
			TestEqual(FString::Printf(TEXT("%s %d string matches"), FieldName, i), Parsed, L);
		}
	};
	CheckField([](FCharacterLook& L, uint16 v) { L.Outfit = uint8(v); }, FCharacterLook::NumOutfits, TEXT("Outfit"));
	CheckField([](FCharacterLook& L, uint16 v) { L.TopColor = v; }, FCharacterLook::NumColors, TEXT("TopColor"));
	CheckField([](FCharacterLook& L, uint16 v) { L.TrousersColor = v; }, FCharacterLook::NumColors, TEXT("TrousersColor"));
	CheckField([](FCharacterLook& L, uint16 v) { L.SkinColor = v; }, FCharacterLook::NumColors, TEXT("SkinColor"));
	CheckField([](FCharacterLook& L, uint16 v) { L.Face = uint8(v); }, FCharacterLook::NumFaces, TEXT("Face"));
	CheckField([](FCharacterLook& L, uint16 v) { L.Mask = uint8(v); }, FCharacterLook::NumMasks, TEXT("Mask"));
	CheckField([](FCharacterLook& L, uint16 v) { L.Helmet = uint8(v); }, FCharacterLook::NumHelmets, TEXT("Helmet"));
	CheckField([](FCharacterLook& L, uint16 v) { L.HelmetColor = v; }, FCharacterLook::NumColors, TEXT("HelmetColor"));
	CheckField([](FCharacterLook& L, uint16 v) { L.WeaponColor = v; }, FCharacterLook::NumWeaponColors, TEXT("WeaponColor"));

	// Bad / out-of-range values clamp cleanly back to valid defaults.
	FCharacterLook Bad;
	Bad.Outfit = 99;
	Bad.TopColor = 400;
	Bad.TrousersColor = 65535;
	Bad.SkinColor = 511;
	Bad.Face = 42;
	Bad.Mask = 123;
	Bad.Helmet = 88;
	Bad.HelmetColor = 450;
	Bad.WeaponColor = 401;
	TestFalse(TEXT("corrupt look flagged invalid"), Bad.IsValid());
	Bad.Sanitize();
	TestTrue(TEXT("sanitized look is valid"), Bad.IsValid());
	TestEqual(TEXT("all corrupt fields fell back to defaults"), Bad, Def);

	// Unpacking 0 or garbage bit patterns yields a valid look.
	TestEqual(TEXT("zero packed -> default"), FCharacterLook::Unpack(0), Def);
	const uint64 AllOnes = ~0ULL;
	const FCharacterLook UnpackedBad = FCharacterLook::Unpack(AllOnes);
	TestTrue(TEXT("all-ones packed clamps valid"), UnpackedBad.IsValid());

	// Command-line -charlook=... parsing must not stop on commas (FParse::Value bShouldStopOnSeparator=false).
	{
		FString Extracted;
		TestTrue(TEXT("FParse::Value reads comma-separated charlook"),
			FParse::Value(TEXT("-mpbot -charlook=2,0,5,3,2,2,1,0,7 -other"), TEXT("charlook="), Extracted, false));
		FCharacterLook CmdLook;
		TestTrue(TEXT("ParseString parses extracted charlook"), FCharacterLook::ParseString(Extracted, CmdLook));
		TestEqual(TEXT("charlook Outfit"), int32(CmdLook.Outfit), 2);
		TestEqual(TEXT("charlook Mask"), int32(CmdLook.Mask), 2);
		TestEqual(TEXT("charlook WeaponColor"), int32(CmdLook.WeaponColor), 7);
	}

	// Random generator always produces valid varied looks.
	FRandomStream Rng(12345);
	TSet<uint64> Seen;
	for (int32 i = 0; i < 120; ++i)
	{
		const FCharacterLook R = FCharacterLook::Random(Rng);
		TestTrue(TEXT("random look valid"), R.IsValid());
		Seen.Add(R.Pack());
	}
	TestTrue(TEXT("random produces variety"), Seen.Num() > 80);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterSaveLoadTest, "AndroidGame2.Character.SaveAndLoad", CharacterTestsLocal::Flags)
bool FCharacterSaveLoadTest::RunTest(const FString& Parameters)
{
	const FString TempIni = FPaths::ProjectSavedDir() / TEXT("TestCharacterLook.ini");
	IFileManager::Get().Delete(*TempIni, false, true, true);

	// 1. Save a custom look to disk and read it back cleanly.
	FCharacterLook Custom;
	Custom.Outfit = 4;
	Custom.TopColor = 399;
	Custom.TrousersColor = 257;
	Custom.SkinColor = 10;
	Custom.Face = 6;
	Custom.Mask = 5;
	Custom.Helmet = 3;
	Custom.HelmetColor = 300;
	Custom.WeaponColor = 400;
	Custom.SaveToConfig(TempIni);

	const FCharacterLook Loaded = FCharacterLook::LoadFromConfig(TempIni);
	TestEqual(TEXT("saved and loaded look matches"), Loaded, Custom);

	// 2. Corrupt / older broken values in config must fall back to valid defaults.
	{
		FConfigFile Corrupt;
		Corrupt.Read(TempIni);
		const TCHAR* Sec = FCharacterLook::ConfigSection();
		Corrupt.SetString(Sec, TEXT("Outfit"), TEXT("-5"));
		Corrupt.SetString(Sec, TEXT("TopColor"), TEXT("999"));
		Corrupt.SetString(Sec, TEXT("Mask"), TEXT("garbage"));
		Corrupt.SetString(Sec, TEXT("Helmet"), TEXT("-1"));
		Corrupt.SetString(Sec, TEXT("WeaponColor"), TEXT("777"));
		Corrupt.Write(TempIni);
	}
	const FCharacterLook Repaired = FCharacterLook::LoadFromConfig(TempIni);
	const FCharacterLook Def = FCharacterLook::Default();
	TestTrue(TEXT("repaired look is valid"), Repaired.IsValid());
	TestEqual(TEXT("negative outfit fell back"), Repaired.Outfit, Def.Outfit);
	TestEqual(TEXT("out-of-range top colour fell back"), Repaired.TopColor, Def.TopColor);
	TestEqual(TEXT("garbage mask fell back"), Repaired.Mask, Def.Mask);
	TestEqual(TEXT("negative helmet fell back"), Repaired.Helmet, Def.Helmet);
	TestEqual(TEXT("out-of-range weapon colour fell back"), Repaired.WeaponColor, Def.WeaponColor);
	TestEqual(TEXT("untouched valid fields kept"), Repaired.Face, Custom.Face);

	IFileManager::Get().Delete(*TempIni, false, true, true);

	// A look saved by the first version (12 named colours, 8 faces) comes back in the nearest colours, with the same face.
	{
		FConfigFile Old;
		const TCHAR* Sec = FCharacterLook::ConfigSection();
		const TPair<const TCHAR*, int32> Values[] = { { TEXT("Outfit"), 3 }, { TEXT("TopColor"), 2 }, { TEXT("TrousersColor"), 7 }, { TEXT("SkinColor"), 8 }, { TEXT("Face"), 7 },
			{ TEXT("Mask"), 1 }, { TEXT("Helmet"), 4 }, { TEXT("HelmetColor"), 1 }, { TEXT("WeaponColor"), 6 } };
		for (const auto& V : Values)
		{
			Old.SetString(Sec, V.Key, *FString::FromInt(V.Value));
		}
		Old.Write(TempIni);
		const FCharacterLook L = FCharacterLook::LoadFromConfig(TempIni);
		auto Near = [](int32 Index, const FColor& To)
		{
			const FColor C = FCharacterLook::PaletteColor(Index);
			return FMath::Abs(C.R - To.R) + FMath::Abs(C.G - To.G) + FMath::Abs(C.B - To.B) < 75;
		};
		TestTrue(TEXT("first version: same things on"), L.IsValid() && L.Outfit == 3 && L.Mask == 1 && L.Helmet == 4);
		TestEqual(TEXT("first version: still FIERCE"), FString(FCharacterLook::FaceName(L.Face)), FString(TEXT("FIERCE")));
		TestTrue(TEXT("first version: crimson top"), Near(L.TopColor, FColor(196, 38, 42)));
		TestTrue(TEXT("first version: white trousers"), Near(L.TrousersColor, FColor(228, 230, 232)));
		TestTrue(TEXT("first version: dark skin"), Near(L.SkinColor, FColor(74, 44, 28)));
		TestTrue(TEXT("first version: blue weapon"), L.WeaponColor > 0 && Near(L.WeaponColor - 1, FColor(42, 118, 224)));
		IFileManager::Get().Delete(*TempIni, false, true, true);
	}

	// 3. Real GameUserSettings.ini round-trip (preserving prior saved look).
	const FCharacterLook Before = FCharacterLook::LoadFromConfig(GGameUserSettingsIni);
	Custom.Save();
	TestEqual(TEXT("GameUserSettings round-trip matches"), FCharacterLook::LoadFromConfig(GGameUserSettingsIni), Custom);
	Before.Save();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterFigureBuildTest, "AndroidGame2.Character.FigureBuildsAllParts", CharacterTestsLocal::Flags)
bool FCharacterFigureBuildTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("CharFigureTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);

	AActor* Host = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Host, TEXT("Root"));
	Host->SetRootComponent(Root);
	Root->RegisterComponent();

	UCharacterFigureComponent* Fig = NewObject<UCharacterFigureComponent>(Host, TEXT("Figure"));
	Fig->SetupAttachment(Root);
	Fig->RegisterComponent();
	Fig->Build(/*bOwnerNoSee=*/true, /*bStudioChannel1=*/false, /*bCastShadow=*/true);

	TestTrue(TEXT("figure built"), Fig->IsBuilt());
	TestTrue(TEXT("default look has all meshes"), Fig->HasAllRequiredMeshes());

	// Every outfit builds with all meshes present and stays within the 6000-triangle budget.
	for (int32 O = 0; O < FCharacterLook::NumOutfits; ++O)
	{
		FCharacterLook L = FCharacterLook::Default();
		L.Outfit = uint8(O);
		L.Mask = 2;   // heaviest mask (Gas Mask)
		L.Helmet = 2; // heaviest helmet (Motorcycle)
		Fig->ApplyLook(L);
		const int32 Tris = Fig->TotalTriangleCount();
		TestTrue(FString::Printf(TEXT("outfit %d has all meshes"), O), Fig->HasAllRequiredMeshes());
		TestTrue(FString::Printf(TEXT("outfit %d triangle budget (%d <= 6000)"), O, Tris), Tris > 1000 && Tris <= 6000);
	}

	// Every face, mask (including NONE) and helmet builds cleanly on the same existing figure.
	for (int32 F = 0; F < FCharacterLook::NumFaces; ++F)
	{
		FCharacterLook L = FCharacterLook::Default();
		L.Face = uint8(F);
		Fig->ApplyLook(L);
		TestEqual(TEXT("face updated in place"), Fig->GetLook().Face, uint8(F));
		TestTrue(FString::Printf(TEXT("face %d meshes present"), F), Fig->HasAllRequiredMeshes());
	}
	for (int32 M = 0; M < FCharacterLook::NumMasks; ++M)
	{
		FCharacterLook L = FCharacterLook::Default();
		L.Mask = uint8(M);
		Fig->ApplyLook(L);
		TestEqual(TEXT("mask updated in place"), Fig->GetLook().Mask, uint8(M));
		TestTrue(FString::Printf(TEXT("mask %d meshes present"), M), Fig->HasAllRequiredMeshes());
	}
	for (int32 H = 0; H < FCharacterLook::NumHelmets; ++H)
	{
		FCharacterLook L = FCharacterLook::Default();
		L.Helmet = uint8(H);
		L.HelmetColor = uint8(H % FCharacterLook::NumColors);
		Fig->ApplyLook(L);
		TestEqual(TEXT("helmet updated in place"), Fig->GetLook().Helmet, uint8(H));
		TestTrue(FString::Printf(TEXT("helmet %d meshes present"), H), Fig->HasAllRequiredMeshes());
	}

	// All 4 multiplayer preview weapons & weapon colours work, give valid muzzle world positions,
	// AND have right/left fists closed squarely on the weapon grips (no floating gun!).
	for (int32 w = 0; w < FCharacterLook::NumPreviewWeapons; ++w)
	{
		FCharacterLook L = FCharacterLook::Default();
		L.WeaponColor = uint8((w * 3) % FCharacterLook::NumWeaponColors);
		Fig->ApplyLook(L);
		const EWeapon Wp = FCharacterLook::PreviewWeapon(w);
		Fig->SetHeldWeapon(Wp);
		TestEqual(TEXT("held weapon updated"), Fig->GetHeldWeapon(), Wp);
		TestTrue(TEXT("weapon meshes built"), Fig->HasAllRequiredMeshes());
		const FVector Muzzle = Fig->GetMuzzleWorldLocation();
		TestTrue(FString::Printf(TEXT("weapon %d muzzle ahead of body"), w), Muzzle.X > 20.f && Muzzle.Z > 80.f && Muzzle.Z < 170.f);
		const float RightErr = FVector::Dist(Fig->GetRightFistWorldLocation(), Fig->GetExpectedRightGripWorldLocation());
		const float LeftErr = FVector::Dist(Fig->GetLeftFistWorldLocation(), Fig->GetExpectedLeftGripWorldLocation());
		TestTrue(FString::Printf(TEXT("weapon %d right fist on grip (err=%.2f cm < 1.5)"), w, RightErr), RightErr < 1.5f);
		TestTrue(FString::Printf(TEXT("weapon %d left fist on target (err=%.2f cm < 1.5)"), w, LeftErr), LeftErr < 1.5f);
	}

	// The same for every other weapon that lies on the floor of Castle Defence or is given out in the Labyrinth: both hands reach
	// their grips, and what is thrown is held in the right hand alone.
	for (int32 w = 0; w < int32(EWeapon::Count); ++w)
	{
		const EWeapon Wp = EWeapon(w);
		if (IsSpecialItem(Wp))
		{
			continue;
		}
		Fig->SetHeldWeapon(Wp);
		const TCHAR* Name = FWeaponSpec::Get(Wp).Name;
		const float RightErr = FVector::Dist(Fig->GetRightFistWorldLocation(), Fig->GetExpectedRightGripWorldLocation());
		const float LeftErr = FVector::Dist(Fig->GetLeftFistWorldLocation(), Fig->GetExpectedLeftGripWorldLocation());
		TestTrue(FString::Printf(TEXT("%s: right fist on its grip (%.2f cm off)"), Name, RightErr), RightErr < 1.5f);
		TestTrue(FString::Printf(TEXT("%s: left fist where it belongs (%.2f cm off)"), Name, LeftErr), LeftErr < 1.5f);
		const bool bOneHand = Wp == EWeapon::Knife || Wp == EWeapon::C4 || Wp == EWeapon::Grenade || Wp == EWeapon::LongGrenade || Wp == EWeapon::Dynamite;
		TestEqual(FString::Printf(TEXT("%s: one or two hands"), Name), Fig->IsLeftHandOnWeapon(), !bOneHand);
	}

	// In a roofed room of the Labyrinth the sun leaves the whole figure alone, weapon picked up in there included.
	Fig->SetIndoors(true);
	Fig->SetHeldWeapon(EWeapon::Rifle);
	{
		TArray<UPrimitiveComponent*> RoomPrims;
		Fig->GetAllPrimitives(RoomPrims);
		for (const UPrimitiveComponent* P : RoomPrims)
		{
			TestTrue(TEXT("lit by the room only"), P->LightingChannels.bChannel1 && !P->LightingChannels.bChannel0);
		}
	}
	Fig->SetIndoors(false);

	// Verify owner-no-see, no-collision, cinematic shadow flags on EVERY primitive (including weapon).
	TArray<UPrimitiveComponent*> Prims;
	Fig->GetAllPrimitives(Prims);
	TestTrue(TEXT("figure has body + weapon primitives"), Prims.Num() >= 14);
	for (const UPrimitiveComponent* P : Prims)
	{
		TestTrue(TEXT("owner no see preserved"), P->bOwnerNoSee);
		TestTrue(TEXT("cinematic shadow enabled"), P->bCastCinematicShadow && P->CastShadow);
		TestEqual(TEXT("no collision on visual meshes"), P->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	}

	// Walking & death/revive animation runs cleanly.
	Fig->UpdateAnimation(0.05f, 700.f, false, false, false);
	Fig->UpdateAnimation(0.3f, 0.f, false, true, false);
	Fig->UpdateAnimation(0.3f, 0.f, false, false, false);

	// Studio preview room builds, opens, turns, zooms and uses channel 1 exclusively.
	ACharacterPreviewRoom* Room = ACharacterPreviewRoom::FindOrMake(World);
	if (TestNotNull(TEXT("studio room created"), Room))
	{
		TestTrue(TEXT("hidden before open"), Room->IsHidden() && !Room->IsOpen());
		Room->Open(2400.f, 440.f);
		TestTrue(TEXT("open"), Room->IsOpen() && !Room->IsHidden());
		const float YawBefore = Room->GetTurnYaw();
		Room->AddTurnYaw(45.f);
		TestNearlyEqual(TEXT("drag turns figure"), float(FRotator::NormalizeAxis(Room->GetTurnYaw() - YawBefore)), 45.f, 0.01f);
		Room->SetCloseUp(true, true);
		TestTrue(TEXT("close-up active"), Room->IsCloseUp());
		TArray<UPrimitiveComponent*> StudioPrims;
		Room->GetFigure()->GetAllPrimitives(StudioPrims);
		for (const UPrimitiveComponent* P : StudioPrims)
		{
			TestTrue(TEXT("studio uses channel 1 only"), !P->LightingChannels.bChannel0 && P->LightingChannels.bChannel1);
			TestFalse(TEXT("studio figure visible to viewer"), P->bOwnerNoSee);
		}
		Room->Close();
		TestTrue(TEXT("closed"), !Room->IsOpen() && Room->IsHidden());
	}

	// AFPSCharacter capsule stays unchanged and accepts late look updates & revive cleanly.
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>();
	if (TestNotNull(TEXT("player spawned"), Player))
	{
		TestNearlyEqual(TEXT("capsule radius unchanged"), Player->GetCapsuleComponent()->GetUnscaledCapsuleRadius(), 34.f, 0.01f);
		TestNearlyEqual(TEXT("capsule half-height unchanged"), Player->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), 90.f, 0.01f);
		FCharacterLook Late;
		Late.Outfit = 2; Late.Mask = 3; Late.Helmet = 4; Late.WeaponColor = 7;
		Player->SetCharacterLookForPreview(Late, EWeapon::Shotgun, false);
		TestEqual(TEXT("look applied to character"), Player->GetCharacterLook(), Late);
		TestEqual(TEXT("weapon applied to character"), Player->GetReplicatedHeldWeapon(), EWeapon::Shotgun);
		TestNotNull(TEXT("figure attached"), Player->GetCharacterFigure());
		TestTrue(TEXT("muzzle ahead of character"), Player->GetThirdPersonMuzzle().X > Player->GetActorLocation().X + 20.f);
		// Standalone preview hides first-person viewmodel primitives so only one weapon is ever shown.
		Player->SetCharacterLookForPreview(Late, EWeapon::Shotgun, true);
		TArray<UPrimitiveComponent*> FigPrims;
		Player->GetCharacterFigure()->GetAllPrimitives(FigPrims);
		for (const UPrimitiveComponent* P : FigPrims)
		{
			TestFalse(TEXT("preview figure visible"), P->bHiddenInGame);
		}
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterPageLayoutTest, "AndroidGame2.Character.PageLayoutNoOverlap", CharacterTestsLocal::Flags)
bool FCharacterPageLayoutTest::RunTest(const FString& Parameters)
{
	struct FViewportCase { const TCHAR* Name; float W, H, SL, SR; };
	const FViewportCase Cases[] = {
		{ TEXT("1600x720"),           1600.f,  720.f,   0.f,   0.f },
		{ TEXT("1600x720 cutout"),    1600.f,  720.f,  80.f,  80.f },
		{ TEXT("2400x1080"),          2400.f, 1080.f,   0.f,   0.f },
		{ TEXT("2400x1080 cutout"),   2400.f, 1080.f, 120.f, 120.f },
		{ TEXT("1920x1080"),          1920.f, 1080.f,   0.f,   0.f },
		{ TEXT("1920x1080 cutout"),   1920.f, 1080.f,  96.f,  96.f },
		{ TEXT("1280x720 cutout"),    1280.f,  720.f,  64.f,  64.f },
	};

	for (const FViewportCase& V : Cases)
	{
		const FCharacterPageLayout L = FCharacterPageLayout::Compute(V.W, V.H, V.SL, V.SR);
		const float MinTouchPx = 95.5f * (V.H / 1080.f);
		TestTrue(FString::Printf(TEXT("%s: stage inside safe screen"), V.Name),
			L.StageRect.Min.X >= V.SL - 0.1f && L.StageRect.Max.X <= V.W - V.SR + 0.1f
			&& L.StageRect.Min.Y >= 0.f && L.StageRect.Max.Y <= V.H);

		for (int32 t = 0; t < int32(ECharacterTab::Count); ++t)
		{
			const ECharacterTab Tab = ECharacterTab(t);
			// Every colour is found where it is drawn, and nothing beside the palette.
			if (const FBox2D Palette = L.PaletteRect(Tab); Palette.bIsValid)
			{
				for (int32 i = 0; i < FCharacterLook::NumColors; ++i)
				{
					TestEqual(TEXT("colour under the finger"), FCharacterPageLayout::PaletteIndexAt(Palette, FCharacterPageLayout::PaletteCell(Palette, i).GetCenter()), i);
				}
				TestEqual(TEXT("the last corner"), FCharacterPageLayout::PaletteIndexAt(Palette, Palette.Max), FCharacterLook::NumColors - 1);
				TestEqual(TEXT("beside it"), FCharacterPageLayout::PaletteIndexAt(Palette, Palette.Min - FVector2D(2.f, 2.f)), int32(INDEX_NONE));
			}
			const TArray<FBox2D> Buttons = L.AllButtonsOnTab(Tab);
			TestTrue(FString::Printf(TEXT("%s tab %d has buttons"), V.Name, t), Buttons.Num() >= 9);
			for (int32 i = 0; i < Buttons.Num(); ++i)
			{
				const FBox2D& B = Buttons[i];
				TestTrue(FString::Printf(TEXT("%s tab %d btn %d on screen & clear of cutout"), V.Name, t, i),
					B.Min.X >= V.SL - 0.1f && B.Max.X <= V.W - V.SR + 0.1f && B.Min.Y >= 0.f && B.Max.Y <= V.H + 0.1f);
				TestTrue(FString::Printf(TEXT("%s tab %d btn %d height >= 96@1080p (%.1f >= %.1f)"), V.Name, t, i, B.GetSize().Y, MinTouchPx),
					B.GetSize().Y >= MinTouchPx);
				TestTrue(FString::Printf(TEXT("%s tab %d btn %d width >= 96@1080p (%.1f >= %.1f)"), V.Name, t, i, B.GetSize().X, MinTouchPx),
					B.GetSize().X >= MinTouchPx);
				TestFalse(FString::Printf(TEXT("%s tab %d btn %d clear of drag stage"), V.Name, t, i),
					CharacterTestsLocal::Overlaps(B, L.StageRect));
				for (int32 k = 0; k < i; ++k)
				{
					TestFalse(FString::Printf(TEXT("%s tab %d btn %d overlaps btn %d"), V.Name, t, i, k),
						CharacterTestsLocal::Overlaps(B, Buttons[k]));
				}
			}
		}
	}
	return true;
}

#endif
