// The tutorial (rules and texts: TutorialRules) put into its meadow (ALakeWorld::BuildTutorialScenery): the targets and weapons of each step, and watching what the player does.

#include "Game/LakeGameMode.h"

#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/TargetEnemy.h"
#include "EngineUtils.h"
#include "Game/LakeSave.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/WeaponPickup.h"
#include "UI/FPSHUD.h"
#include "World/LakeWorld.h"

namespace
{
	/** The weapon a TAKE step is about. */
	EWeapon TutorialWeapon(TutorialRules::EStep Step)
	{
		return Step == TutorialRules::EStep::TakeShotgun ? EWeapon::Shotgun : Step == TutorialRules::EStep::TakeSniper ? EWeapon::Sniper : NoWeapon;
	}
}

bool ALakeGameMode::ShouldOfferTutorial()
{
	const ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
	return !Saves || (!Saves->bTutorialDone && !Saves->HasAnySaveOrRecord());
}

void ALakeGameMode::StartTutorial()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame?Test?Tutorial"));
}

void ALakeGameMode::LeaveTutorial()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame"));
}

void ALakeGameMode::BeginTutorial(AFPSCharacter& Player)
{
	Tutorial = TutorialRules::FRun();
	Euros = 0;
	Player.SetInvincible(1.e6f); // (one's own C4 and grenades hurt)
	GoToTutorialStep(TutorialRules::EStep::Look);
}

void ALakeGameMode::GoToTutorialStep(TutorialRules::EStep Step)
{
	Tutorial.Step = Step;
	Tutorial.Progress = 0.f;
	Tutorial.DoneLeft = -1.f;
	SetUpTutorialStep();
}

void ALakeGameMode::TutorialDo(TutorialRules::EAction Action, float Amount)
{
	if (bTutorial && Tutorial.Do(Action, Amount))
	{
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()); Audio && !TutorialRules::IsInShop(Tutorial.Step)) // (the shop has its own sounds)
		{
			Audio->PlayShop(AGameAudio::EShopSound::Upgrade);
		}
	}
}

bool ALakeGameMode::GetTutorialPlace(FVector& Out) const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!bTutorial || !Player || Tutorial.IsOver() || Tutorial.IsStepDone())
	{
		return false;
	}
	if (const EWeapon Wanted = TutorialWeapon(Tutorial.Step); Wanted != NoWeapon)
	{
		for (TActorIterator<AWeaponPickup> It(GetWorld()); It; ++It)
		{
			if (It->GetWeapon() == Wanted)
			{
				Out = It->GetActorLocation();
				return true;
			}
		}
		return false;
	}
	double Best = TNumericLimits<double>::Max();
	for (TActorIterator<ATargetEnemy> It(GetWorld()); It; ++It)
	{
		const double Dist = FVector::DistSquared(It->GetActorLocation(), Player->GetActorLocation());
		if (!It->IsDead() && Dist < Best)
		{
			Best = Dist;
			Out = It->GetAimPoint();
		}
	}
	return Best < TNumericLimits<double>::Max();
}

FVector ALakeGameMode::TutorialDirection(const AFPSCharacter& Player, TConstArrayView<FVector2D> Places, float SlideCm) const
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const FVector Me = Player.GetActorLocation(), Centre = Lake ? Lake->GetActorLocation() : FVector::ZeroVector;
	const float Yaw = Player.GetControlRotation().Yaw, Room = (TestRules::ArenaHalfMetres - 4.f) * 100.f;
	const FVector Feet = Me - FVector(0.f, 0.f, Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TutorialDirection), false, &Player);
	auto Fits = [&](const FVector& Dir, bool bMustBeSeen)
	{
		const FVector Right(-Dir.Y, Dir.X, 0.f), Eye = Player.GetPawnViewLocation();
		for (const FVector2D& Place : Places)
		{
			for (const float Slide : { 0.f, -SlideCm, SlideCm })
			{
				const FVector At = Feet + Dir * Place.X + Right * (Place.Y + Slide), From = At - Centre, Middle = At + FVector(0.f, 0.f, 120.f);
				if (FMath::Max(FMath::Abs(From.X), FMath::Abs(From.Y)) > Room)
				{
					return false;
				}
				FHitResult Hit;
				FVector Leaves;
				if (bMustBeSeen && (GetWorld()->OverlapAnyTestByObjectType(Middle, FQuat::Identity, Solid, FCollisionShape::MakeSphere(90.f), Params)
					|| GetWorld()->SweepSingleByObjectType(Hit, Eye, Middle, FQuat::Identity, Solid, FCollisionShape::MakeSphere(25.f), Params)
					|| (Lake && Lake->TraceTrees(Eye, (Middle - Eye).GetSafeNormal(), 0.f, FVector::Dist(Eye, Middle), Leaves))))
				{
					return false;
				}
			}
		}
		return true;
	};
	for (const bool bMustBeSeen : { true, false })
	{
		for (int32 Turn = 0; Turn <= 180; Turn += 6)
		{
			for (const int32 Side : { 1, -1 })
			{
				const FVector Dir = FRotator(0.f, Yaw + Turn * Side, 0.f).Vector();
				if (Fits(Dir, bMustBeSeen))
				{
					return Dir;
				}
			}
		}
	}
	return (Centre - Me).GetSafeNormal2D();
}

FVector ALakeGameMode::TutorialSpot(const AFPSCharacter& Player, const FVector& Dir, float Ahead, float Right, float& OutYawToPlayer) const
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const FVector Me = Player.GetActorLocation(), Centre = Lake ? Lake->GetActorLocation() : FVector::ZeroVector;
	FVector At = Me + Dir * Ahead + FVector(-Dir.Y, Dir.X, 0.f) * Right;
	At.Z = Me.Z - Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TutorialSpot), false, &Player);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Centre.Z + 300.f), FVector(At.X, At.Y, Centre.Z - 300.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		At = Hit.ImpactPoint;
	}
	OutYawToPlayer = (Me - At).Rotation().Yaw;
	return At;
}

void ALakeGameMode::PlaceTutorialTargets(const AFPSCharacter& Player, TConstArrayView<FVector2D> Places, float SlideCm)
{
	const FVector Dir = TutorialDirection(Player, Places, SlideCm);
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		float Yaw = 0.f;
		const FVector At = TutorialSpot(Player, Dir, Places[i].X, Places[i].Y, Yaw);
		RegisterEnemy(ATargetEnemy::Place(GetWorld(), At, Yaw, SlideCm, 4.5f + i * 0.9f, i * 0.33f));
	}
}

void ALakeGameMode::SetUpTutorialStep()
{
	using namespace TutorialRules;
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	const EStep Step = Tutorial.Step;
	for (TActorIterator<ATargetEnemy> It(GetWorld()); It && Step != EStep::Detonate; ++It) // (those the C4 was thrown at stay)
	{
		It->Destroy();
	}
	FArsenal& Arsenal = Player->GetArsenalMutable();
	Arsenal.bDash = Step == EStep::Dash;
	switch (Step)
	{
	case EStep::TakeShotgun:
	case EStep::TakeSniper:
	{
		const EWeapon Weapon = TutorialWeapon(Step);
		float Yaw = 0.f;
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector2D Places[] = { { 800.f, 0.f } };
		const FVector At = TutorialSpot(*Player, TutorialDirection(*Player, Places), 800.f, 0.f, Yaw);
		if (AWeaponPickup* Pickup = GetWorld()->SpawnActor<AWeaponPickup>(AWeaponPickup::StaticClass(), At, FRotator(0.f, Yaw, 0.f), SP))
		{
			Pickup->SetWeapon(Weapon);
		}
		break;
	}
	case EStep::Fire:
	{
		const FVector2D Places[] = { { 1100.f, 0.f }, { 1200.f, -320.f }, { 1200.f, 320.f } };
		PlaceTutorialTargets(*Player, Places);
		break;
	}
	case EStep::Aim:
		Player->SetAiming(false);
		break;
	case EStep::FarTarget:
	{
		const FVector2D Places[] = { { 4000.f, 0.f } };
		PlaceTutorialTargets(*Player, Places);
		break;
	}
	case EStep::Moving:
	{
		const FVector2D Places[] = { { 1300.f, 0.f }, { 1700.f, 0.f }, { 2100.f, 0.f } };
		PlaceTutorialTargets(*Player, Places, 380.f);
		break;
	}
	case EStep::Sell:
		Euros = ShopEuros;
		Player->SetAiming(false);
		OpenStartShop();
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
			{
				HUD->ShopTab = EShopTab::Upgrade; // (the tabs are to be tried too)
				HUD->ShopSlot = 0;
			}
		}
		break;
	case EStep::ThrowC4:
	{
		const FVector2D Places[] = { { 1400.f, 0.f }, { 1520.f, -210.f }, { 1520.f, 210.f } };
		PlaceTutorialTargets(*Player, Places);
		break;
	}
	case EStep::Detonate:
		if (AExplosive::CountC4(GetWorld()) == 0)
		{
			TutorialDo(EAction::Detonated); // blown up already
		}
		break;
	case EStep::Reload:
		Arsenal.State().ReloadLeft = 0.f; // one that the last shot began: R is to be tried
		break;
	case EStep::Grenade:
	{
		const FVector2D Places[] = { { 1500.f, 0.f }, { 1620.f, -210.f }, { 1620.f, 210.f } };
		PlaceTutorialTargets(*Player, Places);
		Player->GiveGrenades(5);
		break;
	}
	default:
		break;
	}
	// What the player is like now: only what changes from here on counts.
	TutorialWatch.View = Player->GetControlRotation();
	TutorialWatch.At = Player->GetActorLocation();
	TutorialWatch.Slot = Arsenal.GetSlot();
	TutorialWatch.C4 = AExplosive::CountC4(GetWorld());
	TutorialWatch.Grenades = Player->GetGrenades();
	TutorialWatch.bReloading = false;
}

void ALakeGameMode::TickTutorial(float DeltaSeconds)
{
	using namespace TutorialRules;
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	if (Tutorial.Tick(DeltaSeconds))
	{
		if (Tutorial.IsOver())
		{
			EndTutorial();
			return;
		}
		SetUpTutorialStep();
		if (Tutorial.Step == EStep::Sell)
		{
			return; // (the world stands still)
		}
	}
	FArsenal& Arsenal = Player->GetArsenalMutable();
	// Never out of bullets.
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		FRifleState State = Arsenal.StateOfSlot(i);
		if (!Arsenal.IsSlotEmpty(i) && !State.IsMelee() && !FWeaponSpec::Get(Arsenal.GetWeaponInSlot(i)).IsThrown() && State.Reserve < State.MagazineSize)
		{
			State.Reserve = State.MagazineSize;
			Arsenal.SetSlotState(i, State);
		}
	}
	// R must have something to do, and nobody but the player may begin it: neither a full nor an empty magazine.
	if (Tutorial.Step == EStep::Reload && !Tutorial.IsStepDone() && !Arsenal.State().IsMelee())
	{
		FRifleState& Gun = Arsenal.State();
		Gun.Ammo = FMath::Clamp(Gun.Ammo, 2, FMath::Max(2, Gun.MagazineSize - 1));
	}
	const FRotator View = Player->GetControlRotation();
	const FVector At = Player->GetActorLocation();
	const bool bInAir = Player->GetCharacterMovement()->IsFalling(), bTurning = Player->IsTurning(), bReloading = Arsenal.State().IsReloading(),
		bDashing = Player->GetDash().IsDashing();
	const int32 C4 = AExplosive::CountC4(GetWorld()), Grenades = Player->GetGrenades();
	FTutorialWatch& Was = TutorialWatch;
	if (!bTurning && !Was.bTurning)
	{
		TutorialDo(EAction::Looked, FMath::Abs(FRotator::NormalizeAxis(View.Yaw - Was.View.Yaw)) + FMath::Abs(FRotator::NormalizeAxis(View.Pitch - Was.View.Pitch)));
	}
	if (const float Metres = FVector::Dist2D(At, Was.At) / 100.f; Metres < 5.f)
	{
		TutorialDo(EAction::Walked, Metres);
		if (Player->IsRunning())
		{
			TutorialDo(EAction::Ran, Metres);
		}
	}
	if (bInAir && !Was.bInAir && Player->GetVelocity().Z > 100.f)
	{
		TutorialDo(EAction::Jumped);
	}
	if (bTurning && !Was.bTurning)
	{
		TutorialDo(EAction::Turned);
	}
	if (const EWeapon Wanted = TutorialWeapon(Tutorial.Step); Wanted != NoWeapon && Arsenal.Has(Wanted))
	{
		TutorialDo(EAction::Took);
	}
	if (bReloading && !Was.bReloading)
	{
		TutorialDo(EAction::Reloaded);
	}
	if (Player->IsAiming() && Arsenal.GetSpec().bScope)
	{
		TutorialDo(EAction::Aimed);
	}
	if (Arsenal.GetSlot() != Was.Slot)
	{
		TutorialDo(EAction::Swapped);
	}
	if (C4 > Was.C4)
	{
		TutorialDo(EAction::ThrewC4);
	}
	else if (C4 == 0 && Was.C4 > 0)
	{
		TutorialDo(EAction::Detonated);
	}
	if (bDashing && !Was.bDashing)
	{
		TutorialDo(EAction::Dashed);
	}
	if (Grenades < Was.Grenades)
	{
		TutorialDo(EAction::ThrewGrenade);
	}
	if (Tutorial.Step == EStep::Grenade && Grenades == 0)
	{
		Player->GiveGrenades(5);
	}
	Was = { View, At, bInAir, bTurning, bReloading, bDashing, Arsenal.GetSlot(), C4, Player->GetGrenades() };
}

void ALakeGameMode::EndTutorial()
{
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate(); Saves && !Saves->bTutorialDone && !GIsAutomationTesting)
	{
		Saves->bTutorialDone = true;
		Saves->Write();
	}
	MatchState = ELakeMatchState::DayEnd;
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayVictory();
	}
	UGameplayStatics::SetGamePaused(this, true);
	SetMenuModeAll(true);
}
