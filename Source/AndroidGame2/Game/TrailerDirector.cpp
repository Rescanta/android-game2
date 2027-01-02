#include "Game/TrailerDirector.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpiderEnemy.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Game/CharacterLook.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeShotDirector.h"
#include "Game/Shop.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"
#include "UI/FPSHUD.h"
#include "UnrealClient.h"
#include "World/ChickenHut.h"
#include "World/LakeWorld.h"
#include "World/ShopRoomRules.h"

ATrailerDirector::ATrailerDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true; // the shop
}

bool ATrailerDirector::IsRequested()
{
	FString S;
	return FParse::Value(FCommandLine::Get(), TEXT("trailer="), S);
}

void ATrailerDirector::BeginPlay()
{
	Super::BeginPlay();
	FParse::Value(FCommandLine::Get(), TEXT("trailer="), Scene);
	FParse::Value(FCommandLine::Get(), TEXT("trailerframes="), Frames);
	FApp::SetUseFixedTimeStep(true);
	FParse::Value(FCommandLine::Get(), TEXT("trailerfps="), Fps);
	FApp::SetFixedDeltaTime(1.0 / FMath::Max(Fps, 10.f));
}

AEnemyBase* ATrailerDirector::Spawn(uint8 Kind, uint8 Variant, const FVector& Feet, float Height)
{
	const float Up = EEnemyKind(Kind) == EEnemyKind::Giant ? Height * 55.f : 110.f;
	const FTransform At((Home - Feet).GetSafeNormal2D().Rotation(), Feet + FVector(0, 0, Up));
	AEnemyBase* E = nullptr;
	if (EEnemyKind(Kind) == EEnemyKind::Spider)
	{
		E = GetWorld()->SpawnActor<ASpiderEnemy>(ASpiderEnemy::StaticClass(), At);
	}
	else if (AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		C->SetKind(EEnemyKind(Kind), Height);
		C->SetVariant(EEnemyVariant(Variant));
		C->FinishSpawning(At);
		E = C;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		GM->RegisterEnemy(E);
	}
	return E;
}

void ATrailerDirector::StartScene()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!PC || !GM || !Lake)
	{
		return;
	}
	GM->StartNewGame(false);
	FGameSettings::Get().bAutoFire = false; // (the finger on FIRE does it)
	AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
	if (!Player)
	{
		return;
	}
	Player->SetCanBeDamaged(Scene == TEXT("banner")); // (no red screen)
	const FVector O = Lake->GetActorLocation();
	Home = Player->GetActorLocation();
	LookAt = Player->GetActorRotation();
	auto Give = [&](EWeapon W)
	{
		Player->GetArsenalMutable().TakeWeapon(W);
		Player->WeaponsChanged();
	};
	if (Lake->IsCastle())
	{
		Home = O + FVector(12.f, 6.f, 2.f) * 100.f;
		LookAt = FRotator(8.f, 0.f, 0.f);
		Give(EWeapon::MachineGun);
		GM->ForceCastleWaveForShots(Scene == TEXT("fire") ? 48 : 5);
		if (Scene == TEXT("fire"))
		{
			// A fire breather before the towers, near enough to breathe at once (the wave's own flyers are far behind).
			const FTransform At(FRotator(0.f, 180.f, 0.f), Home + LookAt.Vector().GetSafeNormal2D() * 950.f + FVector(0.f, 60.f, 330.f));
			if (AEnemyCreature* F = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				F->SetKind(EEnemyKind::Flyer);
				F->MakeFireFlyer(48);
				F->FinishSpawning(At);
				GM->RegisterEnemy(F);
				Target = F;
			}
		}
	}
	else if (Lake->IsRuins())
	{
		Give(Scene == TEXT("waves") ? EWeapon::MachineGun : EWeapon::Shotgun);
		if (Scene == TEXT("waves"))
		{
			GM->GoToDay(5);
			for (int32 i = 0; i < 18; ++i) // (near enough to fight from the first picture on)
			{
				const FVector Dir = FRotator(0.f, LookAt.Yaw - 34.f + 4.f * i, 0.f).Vector();
				const FVector XY = Home + Dir * (2000.f + 420.f * ((i * 7) % 5));
				Spawn(uint8(EEnemyKind::Spear), i % 5 == 2 ? 1 : 0, FVector(XY.X, XY.Y, Lake->GetGroundZ(FVector2D(XY))));
			}
		}
	}
	else if (Lake->IsLabyrinth())
	{
		StartLabyrinth(*Player);
	}
	else if (Scene == TEXT("multi"))
	{
		// GRAND CASTLE for two, in the first hall.
		GM->StartMultiForTrailer();
		const FVector Feet = O + FVector(-37.5f, -33.5f, 0.5f) * 100.f;
		Home = Feet + FVector(0.f, 0.f, 95.f);
		LookAt = FRotator::ZeroRotator;
		StartPartner(Feet + FVector(430.f, -125.f, 0.f));
		FArsenal& A = Player->GetArsenalMutable();
		A.SelectSlot(FMath::Max(0, A.FindSlot(EWeapon::Shotgun)));
		Player->WeaponsChanged();
		for (int32 i = 0; i < 9; ++i)
		{
			Spawn(uint8(EEnemyKind::Spear), i % 4 == 3 ? 1 : 0, Feet + FVector(2000.f + 260.f * i, -420.f + 140.f * ((i * 5) % 7), 0.f));
		}
	}
	else
	{
		const FLakeTerrain& T = Lake->GetTerrain();
		// On the grass ring, D metres from the shore, Th round the lake.
		auto On = [&](float Th, float D)
		{
			const FVector2D S = T.ShorePoint(Th);
			const FVector2D XY = (S + T.InlandNormal(S.X, S.Y) * D) * 100.f + FVector2D(O);
			return FVector(XY, Lake->GetGroundZ(XY));
		};
		const int32 Day = Scene == TEXT("spears") ? 1 : Scene == TEXT("banner") ? 8 : Scene == TEXT("giant") ? 4 : Scene == TEXT("flyers") || Scene == TEXT("shop") ? 3 : Scene == TEXT("rocket") ? 2 : Scene == TEXT("night") ? 6 : Scene == TEXT("hut") ? 2 : LevelPlans::MaxLakeDays;
		if (Day > 1)
		{
			GM->GoToDay(Day);
		}
		const float Th = Scene == TEXT("giant") || Scene == TEXT("flyers") ? 1.2f : Scene == TEXT("rocket") ? 2.2f : 1.7f;
		Home = On(Th, 15.f) + FVector(0, 0, 100.f);
		LookAt = (On(Th + 0.3f, 17.f) - On(Th, 15.f)).GetSafeNormal2D().Rotation();
		if (Scene == TEXT("spears"))
		{
			Give(EWeapon::Shotgun);
			for (int32 i = 0; i < (PC->IsA<AFPSPlayerController>() && CastChecked<AFPSPlayerController>(PC)->UsesTouchUI() ? 14 : 9); ++i)
			{
				Spawn(uint8(EEnemyKind::Spear), 0, On(Th + 0.24f + 0.035f * i, 9.f + (i * 7) % 15));
			}
		}
		else if (Scene == TEXT("flyers"))
		{
			Give(EWeapon::MachineGun);
			for (int32 i = 0; i < 9; ++i)
			{
				Spawn(uint8(EEnemyKind::Flyer), 0, On(Th + 0.2f + 0.035f * i, 9.f + (i * 7) % 13) + FVector(0.f, 0.f, 200.f + 110.f * (i % 3)));
			}
		}
		else if (Scene == TEXT("giant"))
		{
			Give(EWeapon::MachineGun);
			Spawn(uint8(EEnemyKind::Giant), 0, On(Th + 0.42f, 17.f), 6.f);
			for (int32 i = 0; i < 4; ++i)
			{
				Spawn(uint8(EEnemyKind::Spear), 0, On(Th + 0.3f + 0.05f * i, 9.f + (i * 7) % 15));
			}
		}
		else if (Scene == TEXT("rocket"))
		{
			Give(EWeapon::Rocket);
			for (int32 i = 0; i < 12; ++i)
			{
				Spawn(uint8(EEnemyKind::Spear), i % 4 == 0 ? 1 : 0, On(Th + 0.32f + 0.03f * i, 10.f + (i * 5) % 14));
			}
		}
		else if (Scene == TEXT("night"))
		{
			Give(EWeapon::MachineGun);
			for (int32 i = 0; i < 8; ++i)
			{
				Spawn(uint8(i % 2 ? EEnemyKind::Spider : EEnemyKind::Spear), 0, On(Th + 0.16f + 0.03f * i, 9.f + (i * 7) % 15));
			}
		}
		else if (Scene == TEXT("boss"))
		{
			Give(EWeapon::Laser);
		}
		if (Scene == TEXT("banner"))
		{
			// The store banner (day 8: morning, giants): a giant close by in the yard, his club up, being shot at.
			const auto Yard = T.YardFrame();
			auto At = [&](float X, float Y) { const FVector2D XY = Yard.ToWorld(X, Y) * 100.f + FVector2D(O); return FVector(XY, Lake->GetGroundZ(XY)); };
			float X = 16.f, Y = 22.f; // (clear of the old tree)
			FParse::Value(FCommandLine::Get(), TEXT("bannerx="), X);
			FParse::Value(FCommandLine::Get(), TEXT("bannery="), Y);
			const FVector Feet = At(X, Y);
			const FVector Front = (At(X, Y - 4.f) - Feet).GetSafeNormal2D();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, Front);
			float Away = 1.f;
			FParse::Value(FCommandLine::Get(), TEXT("bannerdistance="), Away);
			Home = Feet + (Front * 800.f + Side * 510.f) * Away + FVector(0, 0, 100.f);
			LookAt = (Feet - Home).GetSafeNormal2D().Rotation();
			int32 Weapon = int32(EWeapon::Shotgun);
			float ClubUp = 0.55f;
			FParse::Value(FCommandLine::Get(), TEXT("bannerweapon="), Weapon);
			FParse::Value(FCommandLine::Get(), TEXT("bannerclub="), ClubUp);
			Give(EWeapon(Weapon));
			Target = Spawn(uint8(EEnemyKind::Giant), 0, Feet, 6.f);
			CastChecked<AEnemyCreature>(Target)->HoldActionForShots(uint8(FGiantBrain::EState::Windup), ClubUp);
		}
		if (Scene == TEXT("hut"))
		{
			Lake->SetChickenHutPresent(true); // (no hut on day 2)
			if (const AChickenHut* Hut = Lake->GetChickenHut())
			{
				const FVector Eye0 = Hut->GetActorTransform().TransformPosition(FVector(19.f, 24.f, 0.f) * 100.f);
				const FVector Eye(Eye0.X, Eye0.Y, Lake->GetGroundZ(FVector2D(Eye0)) + 260.f);
				ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(Eye, (Hut->GetActorLocation() + FVector(0, 0, 900.f) - Eye).Rotation());
				Cam->GetCameraComponent()->bConstrainAspectRatio = false;
				Cam->GetCameraComponent()->SetFieldOfView(80.f);
				PC->SetViewTarget(Cam);
				return; // the HUD stays hidden
			}
		}
	}
	ALakeShotDirector::ShowHud();
	if (const AFPSPlayerController* Touch = Cast<AFPSPlayerController>(PC); Touch && Touch->UsesTouchUI() && Scene != TEXT("shop"))
	{
		// Guns upgraded in the shop, as after a few missions.
		FArsenal& A = Player->GetArsenalMutable();
		FWeaponUpgrades Up;
		Up.Level[int32(EUpgrade::Damage)] = 9;
		Up.Level[int32(EUpgrade::ReloadSpeed)] = 5;
		Up.Level[int32(EUpgrade::FireRate)] = 3;
		for (EWeapon W : { EWeapon::Shotgun, EWeapon::Rocket, EWeapon::MachineGun })
		{
			if (A.FindSlot(W) != INDEX_NONE && !(W == EWeapon::MachineGun && Scene != TEXT("flyers")))
			{
				A.SetUpgrades(W, Up);
			}
		}
	}
	if (Scene == TEXT("shop"))
	{
		// After a mission: a shotgun to sell, and the money for better ones.
		FArsenal& A = Player->GetArsenalMutable();
		A.SetSlot(0, EWeapon::Knife);
		A.SetSlot(1, EWeapon::Shotgun);
		A.SelectSlot(1);
		Player->WeaponsChanged();
		GM->EndDayForShots(0);
		GM->GetEurosMutable() = 31400;
		if (AFPSHUD* HUD = PC->GetHUD<AFPSHUD>())
		{
			HUD->ShopSlot = 1;
			HUD->ShopTab = EShopTab::Buy;
			HUD->SetScreen(EMenuScreen::Shop);
		}
		Lead = 2.f;
		return;
	}
	Player->ResetToSpawn(FTransform(LookAt, Home));
	PC->SetControlRotation(LookAt);
	PC->SetViewTarget(Player);
	if (Scene == TEXT("boss"))
	{
		// (Only now: he comes out of the woods where the player looks.)
		if (AEnemyCreature* Boss = GM->SpawnBossForShots(false))
		{
			for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
			{
				if (E != Boss && IsValid(E))
				{
					E->Destroy();
				}
			}
			const FVector Near = Home + LookAt.Vector() * 2300.f;
			Boss->TeleportTo(FVector(Near.X, Near.Y, Lake->GetGroundZ(FVector2D(Near)) + 330.f), (-LookAt.Vector()).Rotation(), false, true);
			GM->SetBowGiantForShots(Boss);
			Target = Boss;
		}
	}
	Lead = Scene == TEXT("castle") ? 15.f : Scene == TEXT("waves") ? 1.6f : Scene == TEXT("labyrinth") ? 4.3f : 0.8f; // (the labyrinth's name is gone by then)
	if (const AFPSPlayerController* Touch = Cast<AFPSPlayerController>(PC); Touch && Touch->UsesTouchUI() && (Scene == TEXT("spears") || Scene == TEXT("flyers")))
	{
		Lead = Scene == TEXT("spears") ? 2.6f : 1.8f; // (they are near by then)
	}
	FParse::Value(FCommandLine::Get(), TEXT("trailerlead="), Lead);
}

void ATrailerDirector::Play(float DeltaSeconds)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AFPSCharacter* Player = PC ? Cast<AFPSCharacter>(PC->GetPawn()) : nullptr;
	if (Scene == TEXT("shop"))
	{
		PlayShop();
		return;
	}
	if (!Player || Scene == TEXT("hut"))
	{
		return;
	}
	if (Way.Num() > 0 && Time < Lead - 0.15f)
	{
		return;
	}
	if (Way.Num() > 0 && !bFoesPlaced && Time > Lead + 1.6f)
	{
		PlaceLabyrinthFoes();
	}
	if (Partner)
	{
		PlayPartner(*Player, DeltaSeconds);
		if (Time < Lead + 0.9f)
		{
			return;
		}
	}
	Player->Heal(DeltaSeconds * 60.f);
	const FVector Eye = Player->GetPawnViewLocation();
	auto Sees = [&](const AEnemyBase* E)
	{
		FHitResult Hit;
		FCollisionQueryParams Q;
		Q.AddIgnoredActor(Player);
		Q.AddIgnoredActor(E);
		Q.AddIgnoredActor(Partner);
		if (const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
		{
			for (const TObjectPtr<AEnemyBase>& Other : GM->GetEnemies())
			{
				Q.AddIgnoredActor(Other.Get());
			}
		}
		// (from a little to both sides too: not past the edge of a wall)
		const FVector Aim = E->GetAimPoint(), Side = FVector::CrossProduct(FVector::UpVector, (Aim - Eye).GetSafeNormal2D()) * (Way.Num() > 0 ? 25.f : 0.f);
		return !GetWorld()->LineTraceSingleByChannel(Hit, Eye + Side, Aim + Side, ECC_Visibility, Q) && !GetWorld()->LineTraceSingleByChannel(Hit, Eye - Side, Aim - Side, ECC_Visibility, Q);
	};
	if (!IsValid(Target) || Target->IsDead() || !Sees(Target))
	{
		// The next one: near, and near the crosshair, so the view doesn't jump about.
		Target = nullptr;
		float Best = TNumericLimits<float>::Max();
		for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetAimPoint() - Eye;
			const float Turn = FMath::Abs(FRotator::NormalizeAxis(To.Rotation().Yaw - PC->GetControlRotation().Yaw));
			const float Cost = To.Size() / 100.f + Turn * 0.6f;
			if (!It->IsDead() && !It->IsHidden() && Cost < Best && Sees(*It))
			{
				Best = Cost;
				Target = *It;
			}
		}
	}
	const EWeapon Held = Player->GetArsenal().GetCurrent();
	bool bFire = false;
	FRotator Want = LookAt;
	float Distance = 1.e6f;
	if (Target)
	{
		FVector Aim = Target->GetAimPoint();
		if (Held == EWeapon::Rocket)
		{
			Aim.Z -= 70.f; // at its feet
		}
		Want = (Aim - Eye).Rotation();
		Distance = FVector::Dist(Aim, Eye) / 100.f;
	}
	FVector2D WayMove = FVector2D::ZeroVector;
	const bool bWalks = Way.Num() > 0 && !(Target && Distance < 8.f);
	if (bWalks)
	{
		const FRotator Ahead = WalkLabyrinth(*Player, WayMove);
		Want = Target && Distance < 20.f ? Want : Ahead;
	}
	const FRotator Now = PC->GetControlRotation();
	const FRotator Next = FMath::RInterpTo(Now, Want, DeltaSeconds, Target && Distance < 15.f ? 12.f : 7.f);
	PC->SetControlRotation(FRotator(Next.Pitch, Next.Yaw, 0.f));
	const FRotator Off = (Want - Next).GetNormalized();
	const float Range = Held == EWeapon::Shotgun ? 17.f : Held == EWeapon::Rocket ? 60.f : Scene == TEXT("flyers") ? 19.f : Scene == TEXT("waves") ? 24.f : 90.f;
	const float Nearest = Held == EWeapon::Rocket ? 9.f : 0.f;
	const float Wide = FMath::Clamp(30.f / FMath::Max(Distance, 1.f), 2.f, 9.f); // (a near one is wide)
	bFire = Target && Distance < Range && Distance > Nearest && FMath::Abs(Off.Yaw) < Wide && FMath::Abs(Off.Pitch) < Wide;
	// Side to side, back from what comes close, never far from where the scene began.
	const FVector ToHome = Home - Player->GetActorLocation();
	const FVector Local = FRotator(0.f, Next.Yaw, 0.f).UnrotateVector(ToHome);
	FVector2D Move(FMath::Sin(Time * 1.5f) * (Partner ? 0.25f : 0.7f), Distance < 6.f ? -1.f : 0.15f);
	if (ToHome.Size2D() > 700.f)
	{
		Move = FVector2D(Local.Y, Local.X).GetSafeNormal();
	}
	if (bWalks)
	{
		Move = WayMove;
	}
	else if (Way.Num() > 0)
	{
		Move = FVector2D(0.f, Distance < 6.f ? -0.8f : 0.f); // (no room to step aside)
	}
	Steer(*Player, Scene == TEXT("banner") ? FVector2D::ZeroVector : Move, bFire && Time > Lead - 1.f, DeltaSeconds);
}

void ATrailerDirector::Steer(AFPSCharacter& Player, const FVector2D& Move, bool bFire, float DeltaSeconds)
{
	AFPSPlayerController* PC = Cast<AFPSPlayerController>(Player.GetController());
	if (!PC || !PC->UsesTouchUI())
	{
		Player.bHoldFireForShots = bFire;
		Player.Move(Move);
		return;
	}
	// The left thumb on the stick, the right one on FIRE.
	const FTouchControls& T = PC->GetTouch();
	Thumb = FMath::Vector2DInterpTo(Thumb, Move.GetClampedToMaxSize(1.f), DeltaSeconds, 9.f);
	const FVector2D Stick = T.StickRestCenter() + (bFingerDown[0] ? FVector2D(Thumb.X, -Thumb.Y) * T.StickRadius() : FVector2D::ZeroVector);
	Finger(0, &Stick);
	const FVector2D Fire = T.FireCenter();
	Finger(1, bFire ? &Fire : nullptr);
}

void ATrailerDirector::Finger(int32 Id, const FVector2D* Pos)
{
	AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!PC || (!Pos && !bFingerDown[Id]))
	{
		return;
	}
	const FTouchId Touch(IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), ETouchIndex::Type(Id));
	PC->InputTouch(Touch, !Pos ? ETouchType::Ended : bFingerDown[Id] ? ETouchType::Moved : ETouchType::Began, Pos ? *Pos : FVector2D::ZeroVector, Pos ? 1.f : 0.f, 0);
	bFingerDown[Id] = Pos != nullptr;
}

void ATrailerDirector::PlayShop()
{
	FVector2D Size(1920.f, 1080.f);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(Size);
	}
	const float S = Size.Y / 1080.f;
	auto Shelf = [&](EWeapon W)
	{
		const FBox2D Cell = ShopRoomRules::Cell(Shop::BuyList().Find(W), Shop::BuyList().Num(), Size.X / S);
		return FVector2D(Cell.GetCenter().X, Cell.Min.Y + ShopRoomRules::PlateY + ShopRoomRules::PlateHeight * 0.5f) * S;
	};
	// Seconds of the video, where: two weapons, then the old one is sold.
	const TPair<float, FVector2D> List[] = { { 0.9f, Shelf(EWeapon::MachineGun) }, { 1.8f, Shelf(EWeapon::Rocket) },
		{ 2.8f, FVector2D(Size.X * 0.5f, 72.f * S) }, { 3.7f, FVector2D(Size.X * 0.5f, Size.Y * 0.6f + 55.f * S) } };
	Finger(0, nullptr);
	if (NextTap < UE_ARRAY_COUNT(List) && Time >= Lead + List[NextTap].Key)
	{
		Finger(0, &List[NextTap].Value);
		Taps += FString::Printf(TEXT("%d %.0f %.0f\n"), Frame, List[NextTap].Value.X, List[NextTap].Value.Y);
		++NextTap;
	}
}

void ATrailerDirector::StartLabyrinth(AFPSCharacter& Player)
{
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(Lake->GetLabyrinthLevel());
	const TArray<LabyrinthLayout::FCellCoord> Path = Maze.FindShortestPath();
	// A piece of the way out with a few corners, then a straight passage where the enemies are.
	constexpr int32 Before = 7, Straight = 3;
	int32 Best = 0, BestTurns = -1, Skip = 0;
	FParse::Value(FCommandLine::Get(), TEXT("trailerway="), Skip);
	for (int32 i = Skip; i + Before + Straight < Path.Num(); ++i)
	{
		bool bGood = true;
		int32 Turns = 0;
		for (int32 k = 1; k <= Before + Straight; ++k)
		{
			const auto &A = Path[i + k - 1], &B = Path[i + k];
			bGood &= A.Floor == B.Floor && Maze.At(B.X, B.Y, B.Floor).Role == LabyrinthLayout::ECellRole::Normal && Maze.At(A.X, A.Y, A.Floor).Role == LabyrinthLayout::ECellRole::Normal;
			if (k > 1)
			{
				const auto& Z = Path[i + k - 2];
				const bool bTurn = A.X - Z.X != B.X - A.X || A.Y - Z.Y != B.Y - A.Y;
				Turns += bTurn;
				bGood &= !(bTurn && (k > Before + 1 || k == 2)); // (not facing a wall to begin with)
			}
		}
		if (bGood && Turns > BestTurns)
		{
			Best = i;
			BestTurns = Turns;
		}
	}
	const FVector O = Lake->GetActorLocation();
	for (int32 k = 0; k <= Before + Straight && Path.IsValidIndex(Best + k); ++k)
	{
		Way.Add(O + Maze.CellFloorPos(Path[Best + k]) * 100.f);
	}
	UE_LOG(LogTemp, Display, TEXT("[trailer] labyrinth way from cell %d of %d, %d turns"), Best, Path.Num(), BestTurns);
	if (Way.Num() < 2)
	{
		return;
	}
	Home = Way[0] + FVector(0.f, 0.f, 95.f);
	LookAt = (Way[1] - Way[0]).GetSafeNormal2D().Rotation();
	FArsenal& A = Player.GetArsenalMutable();
	A.SelectSlot(FMath::Max(0, A.FindSlot(EWeapon::Shotgun)));
	Player.WeaponsChanged();
}

void ATrailerDirector::PlaceLabyrinthFoes()
{
	bFoesPlaced = true; // (only now: they would come to the player at once)
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const FVector Last = Way.Last(), Back = (Way[Way.Num() - 2] - Last).GetSafeNormal2D();
	for (int32 i = 0; i < 3; ++i)
	{
		GM->PlaceLabyrinthFoe(LabyrinthFoes::EFoe::Spear, Last + Back * (420.f * i) + FVector(-Back.Y, Back.X, 0.f) * (i - 1) * 90.f, Back.Rotation().Yaw);
	}
}

FRotator ATrailerDirector::WalkLabyrinth(const AFPSCharacter& Player, FVector2D& OutMove) const
{
	// The nearest piece of the way, then a point a little ahead on it to walk to and one further on to look at.
	const FVector At = Player.GetActorLocation();
	float Done = 0.f, Nearest = TNumericLimits<float>::Max(), Along = 0.f;
	for (int32 i = 1; i < Way.Num(); ++i)
	{
		const FVector P = FMath::ClosestPointOnSegment(FVector(At.X, At.Y, Way[i].Z), Way[i - 1], Way[i]);
		const float D = FVector::Dist2D(P, At);
		if (D < Nearest)
		{
			Nearest = D;
			Along = Done + FVector::Dist2D(P, Way[i - 1]);
		}
		Done += FVector::Dist2D(Way[i], Way[i - 1]);
	}
	auto Ahead = [&](float Metres)
	{
		float Left = Along + Metres * 100.f;
		for (int32 i = 1; i < Way.Num(); ++i)
		{
			const float L = FVector::Dist2D(Way[i], Way[i - 1]);
			if (Left <= L)
			{
				return FMath::Lerp(Way[i - 1], Way[i], Left / L);
			}
			Left -= L;
		}
		return Way.Last();
	};
	const FVector Step = (Ahead(1.8f) - At).GetSafeNormal2D(), Look = Ahead(4.5f) - At;
	const FVector Local = FRotator(0.f, Player.GetControlRotation().Yaw, 0.f).UnrotateVector(Step);
	OutMove = FVector2D(Local.Y, Local.X);
	return FRotator(0.f, Look.Size2D() > 50.f ? Look.Rotation().Yaw : Player.GetControlRotation().Yaw, 0.f);
}

void ATrailerDirector::StartPartner(const FVector& Feet)
{
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Partner = GetWorld()->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), Feet + FVector(0.f, 0.f, 95.f)), P);
	if (!Partner)
	{
		return;
	}
	Partner->GetCharacterMovement()->bRunPhysicsWithNoController = true;
	// As silly as the game allows.
	FCharacterLook L;
	L.Outfit = 4;
	L.TopColor = uint16(FCharacterLook::NearestColor(FColor(255, 225, 40)));
	L.TrousersColor = uint16(FCharacterLook::NearestColor(FColor(255, 70, 190)));
	L.SkinColor = uint16(FCharacterLook::NearestColor(FColor(110, 220, 90)));
	L.Face = 4;
	L.Mask = 5;
	L.Helmet = 3;
	L.HelmetColor = uint16(FCharacterLook::NearestColor(FColor(40, 200, 235)));
	L.WeaponColor = uint16(FCharacterLook::NearestColor(FColor(255, 130, 20)) + 1);
	FString Text;
	if (FParse::Value(FCommandLine::Get(), TEXT("trailerlook="), Text, false))
	{
		FCharacterLook::ParseString(Text, L);
	}
	Partner->SetCharacterLookForPreview(L, EWeapon::Shotgun, true);
}

void ATrailerDirector::PlayPartner(const AFPSCharacter& Player, float DeltaSeconds)
{
	const float T = Time - Lead;
	AEnemyBase* Foe = nullptr;
	float Best = 2600.f;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), Partner->GetActorLocation());
		if (!It->IsDead() && *It != Target && D < Best)
		{
			Best = D;
			Foe = *It;
		}
	}
	// First a hello to the player, jumping up and down, then to work.
	const bool bHello = T < 1.3f;
	const FVector To = ((bHello || !Foe ? (bHello ? Player.GetActorLocation() : Partner->GetActorLocation() + LookAt.Vector() * 500.f) : Foe->GetActorLocation()) - Partner->GetActorLocation()).GetSafeNormal2D();
	Partner->SetActorRotation(FMath::RInterpTo(Partner->GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), DeltaSeconds, 9.f));
	if (bHello)
	{
		if (!Partner->GetCharacterMovement()->IsFalling())
		{
			Partner->LaunchCharacter(FVector(0.f, 0.f, 330.f), false, true);
		}
		return;
	}
	const float Side = FMath::Sin(T * 2.3f);
	const FVector Ahead = LookAt.Vector().GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.f);
	const float Forward = FVector::DotProduct(Partner->GetActorLocation() - Player.GetActorLocation(), Ahead);
	const float Beside = FVector::DotProduct(Partner->GetActorLocation() - Player.GetActorLocation(), Right);
	Partner->AddMovementInput((Right * FMath::Clamp((-165.f + 60.f * Side - Beside) / 120.f, -0.7f, 0.7f) + Ahead * FMath::Clamp((470.f - Forward) / 200.f, -0.7f, 0.7f)).GetClampedToMaxSize(1.f), 1.f, true);
	PartnerShot -= DeltaSeconds;
	if (Foe && PartnerShot <= 0.f && Best < 2200.f && FVector::DotProduct(Partner->GetActorForwardVector(), To) > 0.97f)
	{
		PartnerShot = 0.75f;
		TArray<FVector_NetQuantize> Ends;
		for (int32 i = 0; i < 9; ++i)
		{
			Ends.Add(Foe->GetAimPoint() + FMath::VRand() * 45.f);
		}
		Partner->ShowShotForTrailer(Ends);
		Foe->TakeDamage(190.f, FDamageEvent(), nullptr, Partner);
	}
}

void ATrailerDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += 1.f / Fps; // (the same while the world is paused)
	if (Time < 0.f)
	{
		return;
	}
	if (!bStarted)
	{
		bStarted = true;
		StartScene();
		return;
	}
	Play(DeltaSeconds);
	if (Time < Lead)
	{
		return; // the grass round the new place; the castle's flyers on their way
	}
	if (Frame >= Frames)
	{
		if (!Taps.IsEmpty())
		{
			FFileHelper::SaveStringToFile(Taps, *FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString::Printf(TEXT("trailer_%s/taps.txt"), *Scene)));
		}
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
		return;
	}
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString::Printf(TEXT("trailer_%s/f_%05d.png"), *Scene, Frame)), false, false);
	++Frame;
}
