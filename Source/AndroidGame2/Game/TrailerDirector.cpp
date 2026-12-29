#include "Game/TrailerDirector.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpiderEnemy.h"
#include "EngineUtils.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeShotDirector.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Player/FPSCharacter.h"
#include "UnrealClient.h"
#include "World/ChickenHut.h"
#include "World/LakeWorld.h"

ATrailerDirector::ATrailerDirector()
{
	PrimaryActorTick.bCanEverTick = true;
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
	FApp::SetFixedDeltaTime(1.0 / 30.0);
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
	AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
	if (!Player)
	{
		return;
	}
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
		Give(EWeapon::Shotgun);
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
		const int32 Day = Scene == TEXT("spears") ? 1 : Scene == TEXT("banner") ? 8 : Scene == TEXT("giant") ? 4 : Scene == TEXT("rocket") ? 2 : Scene == TEXT("night") ? 6 : Scene == TEXT("hut") ? 2 : LevelPlans::MaxLakeDays;
		if (Day > 1)
		{
			GM->GoToDay(Day);
		}
		const float Th = Scene == TEXT("giant") ? 1.2f : Scene == TEXT("rocket") ? 2.2f : 1.7f;
		Home = On(Th, 15.f) + FVector(0, 0, 100.f);
		LookAt = (On(Th + 0.3f, 17.f) - On(Th, 15.f)).GetSafeNormal2D().Rotation();
		if (Scene == TEXT("spears"))
		{
			Give(EWeapon::Shotgun);
			for (int32 i = 0; i < 9; ++i)
			{
				Spawn(uint8(EEnemyKind::Spear), 0, On(Th + 0.24f + 0.035f * i, 9.f + (i * 7) % 15));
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
	Lead = Scene == TEXT("castle") ? 15.f : 0.8f;
	FParse::Value(FCommandLine::Get(), TEXT("trailerlead="), Lead);
}

void ATrailerDirector::Play(float DeltaSeconds)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AFPSCharacter* Player = PC ? Cast<AFPSCharacter>(PC->GetPawn()) : nullptr;
	if (!Player || Scene == TEXT("hut"))
	{
		return;
	}
	Player->Heal(DeltaSeconds * 60.f);
	const FVector Eye = Player->GetPawnViewLocation();
	auto Sees = [&](const AEnemyBase* E)
	{
		FHitResult Hit;
		FCollisionQueryParams Q;
		Q.AddIgnoredActor(Player);
		Q.AddIgnoredActor(E);
		return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, E->GetAimPoint(), ECC_Visibility, Q);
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
	const FRotator Now = PC->GetControlRotation();
	const FRotator Next = FMath::RInterpTo(Now, Want, DeltaSeconds, 7.f);
	PC->SetControlRotation(FRotator(Next.Pitch, Next.Yaw, 0.f));
	const FRotator Off = (Want - Next).GetNormalized();
	const float Range = Held == EWeapon::Shotgun ? 17.f : Held == EWeapon::Rocket ? 60.f : 90.f;
	const float Nearest = Held == EWeapon::Rocket ? 9.f : 0.f;
	bFire = Target && Distance < Range && Distance > Nearest && FMath::Abs(Off.Yaw) < 3.f && FMath::Abs(Off.Pitch) < 3.f;
	Player->bHoldFireForShots = bFire && Time > Lead - 1.f;
	// Side to side, back from what comes close, never far from where the scene began.
	const FVector ToHome = Home - Player->GetActorLocation();
	const FVector Local = FRotator(0.f, Next.Yaw, 0.f).UnrotateVector(ToHome);
	FVector2D Move(FMath::Sin(Time * 1.5f) * 0.7f, Distance < 6.f ? -1.f : 0.15f);
	if (ToHome.Size2D() > 700.f)
	{
		Move = FVector2D(Local.Y, Local.X).GetSafeNormal();
	}
	if (Scene != TEXT("banner"))
	{
		Player->Move(Move);
	}
}

void ATrailerDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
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
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
		return;
	}
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString::Printf(TEXT("trailer_%s/f_%05d.png"), *Scene, Frame)), false, false);
	++Frame;
}
