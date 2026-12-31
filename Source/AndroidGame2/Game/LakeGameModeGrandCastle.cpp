// SURVIVAL in the GRAND CASTLE (rules: GrandSurvivalRules): who appears where, what lies there and who takes it, score, record.

#include "Game/LakeGameMode.h"

#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpiderEnemy.h"
#include "Game/LakeSave.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/FPSCharacter.h"
#include "Player/WeaponPickup.h"
#include "World/CastleSupply.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogGrandSurvival, Log, All);

using EGrandFoe = GrandSurvival::EFoe; // (merged with other files: LabyrinthFoes has an EFoe too)
using GrandSurvival::ESupply;

namespace
{
	FVector GrandFeet(const ALakeWorld& Lake, const ACharacter& C)
	{
		return Lake.ToMetres(C.GetActorLocation() - FVector(0, 0, C.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	}

	/** Capsule of a kind (cm): what must have room where it appears. */
	FVector2D GrandBody(EGrandFoe Kind)
	{
		switch (Kind)
		{
		case EGrandFoe::Spider: return FVector2D(62.f, 62.f);
		case EGrandFoe::Brute: return FVector2D(53.f, 131.f);
		case EGrandFoe::Giant: return FVector2D(72.f, 180.f);
		case EGrandFoe::Axe: return FVector2D(AEnemyCreature::StoopCapsuleRadius, AEnemyCreature::StoopCapsuleHalfHeight);
		case EGrandFoe::Flyer:
		case EGrandFoe::Fire: return FVector2D(60.f, 90.f);
		default: return FVector2D(40.f, 90.f);
		}
	}
}

// ------------------------------------------------------------------ a new game

void ALakeGameMode::BeginGrandSurvival(AFPSCharacter& Player)
{
	GrandRun = GrandSurvival::FRun();
	GrandQueue.Reset();
	GrandTracks.Reset();
	GrandNews.Reset();
	GrandTaken.Reset();
	GrandNewsLeft = GrandTakenLeft = GrandWait = 0.f;
	GrandNumber = 0;
	bGrandRecord = bGrandCheated = false;
	Player.GetArsenalMutable() = GrandSurvival::StartingArsenal();
	Player.GiveGrenades(GrandSurvival::StartingGrenades);
	LayGrandSupplies();
	SayGrandNews(TEXT("SURVIVE  -  the higher the floor, the more points and the more danger"), true, 6.f);
}

void ALakeGameMode::LayGrandSupplies()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !Lake->IsGrandCastle() || GrandSupplies.Num() > 0)
	{
		return;
	}
	FGrandCastleNav& Nav = Lake->GetGrandCastleNav(); // (found now, while loading, not when the first enemy comes)
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const GrandSurvival::FSupply& Spec : GrandSurvival::Supplies())
	{
		FGrandSupply S;
		S.Spec = Spec;
		if (!Nav.NearestFree(Spec.At, Spec.Floor, true, S.Feet))
		{
			UE_LOG(LogGrandSurvival, Error, TEXT("No free place for %s on floor %d, room %d"), GrandSurvival::Name(Spec.Kind), Spec.Floor + 1, Spec.Room);
			continue;
		}
		if (Spec.Kind != ESupply::Weapon)
		{
			S.Actor = GetWorld()->SpawnActor<ACastleSupply>(ACastleSupply::StaticClass(), FTransform(Lake->GetActorLocation() + S.Feet * 100.f), SP);
			if (S.Actor.IsValid())
			{
				S.Actor->Setup(Spec.Kind);
			}
		}
		GrandSupplies.Add(S);
	}
	UE_LOG(LogGrandSurvival, Log, TEXT("%d things lie in the castle"), GrandSupplies.Num());
}

void ALakeGameMode::SayGrandNews(const FString& Text, bool bGood, float Seconds)
{
	GrandNews = Text;
	bGrandNewsGood = bGood;
	GrandNewsLeft = Seconds;
	UE_LOG(LogGrandSurvival, Log, TEXT("%s: %s"), *GrandSurvival::Clock(int32(GrandRun.Seconds)), *Text);
}

float ALakeGameMode::GetPlayerDamageFactor() const
{
	return bGrandCastle ? GrandSurvival::DamageScale(GrandRun.Danger()) : 1.f;
}

const AEnemyCreature* ALakeGameMode::GetGrandBoss() const
{
	for (const AEnemyBase* E : Enemies)
	{
		if (bGrandCastle && IsValid(E) && !E->IsDead() && E->GetGrandFoe() == EGrandFoe::Axe)
		{
			return Cast<AEnemyCreature>(E);
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------ the enemies

bool ALakeGameMode::FindGrandSpot(const ALakeWorld& Lake, const AFPSCharacter& Player, EGrandFoe Kind, const AActor* Ignore, int32& InOutRoom, FVector& OutFeet)
{
	namespace G = GrandSurvival;
	using namespace GrandCastleLayout;
	FGrandCastleNav& Nav = Lake.GetGrandCastleNav();
	const FVector Me = GrandFeet(Lake, Player);
	const FVector2D Body = GrandBody(Kind);
	const bool bWide = Body.X > 45.f;
	auto Fits = [&](const FRoomSpec& R, FVector& Feet)
	{
		const FVector2D XY(Rng.FRandRange(R.X0 + 1.5f, R.X1 - 1.5f), Rng.FRandRange(R.Y0 + 1.5f, R.Y1 - 1.5f));
		if (!Nav.NearestFree(XY, R.Floor, bWide, Feet, 4.f) || FVector::Dist(Feet, Me) < G::SpawnMinStraight)
		{
			return false;
		}
		const FVector World = Lake.GetActorLocation() + Feet * 100.f;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GrandSpot), false, Ignore);
		return !PlayerSeesBody(*GetWorld(), Player, Ignore, World, Body.X, Body.Y)
			&& !GetWorld()->OverlapBlockingTestByChannel(World + FVector(0, 0, Body.Y + 8.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Body.X, Body.Y), Params);
	};
	const int32 Here = FloorIndexAtZ(Me.Z);
	const bool bRoof = Here == RoofFloorIndex;
	if (bRoof && (Kind == EGrandFoe::Flyer || Kind == EGrandFoe::Fire))
	{
		// Out of the depth outside the walls, hidden by the battlements until it comes over them (TickOverBattlements); a group on
		// one side (kept as a room number past the real ones).
		for (int32 Try = 0; Try < 8; ++Try)
		{
			const int32 Side = InOutRoom >= Rooms().Num() && Try < 4 ? InOutRoom - Rooms().Num() : Rng.RandHelper(4);
			const float Out = MaxX + G::SkyOutside + Rng.FRandRange(0.f, 5.f), Along = Rng.FRandRange(-45.f, 45.f);
			OutFeet = FVector(Side == 0 ? -Out : Side == 1 ? Out : Along, Side == 2 ? -Out : Side == 3 ? Out : Along, RoofZ - G::SkyBelow);
			if (FVector::Dist(OutFeet, Me) > 22.f && !PlayerSeesBody(*GetWorld(), Player, Ignore, Lake.GetActorLocation() + OutFeet * 100.f, Body.X, Body.Y))
			{
				InOutRoom = Rooms().Num() + Side;
				return true;
			}
		}
		return false;
	}
	if (!Rooms().IsValidIndex(InOutRoom))
	{
		InOutRoom = INDEX_NONE;
	}
	// The same hall as the rest of its group, else one of its own kind's halls near enough, else any near enough.
	if (InOutRoom != INDEX_NONE)
	{
		for (int32 Try = 0; Try < 6; ++Try)
		{
			if (Fits(Rooms()[InOutRoom], OutFeet))
			{
				return true;
			}
		}
		InOutRoom = INDEX_NONE;
	}
	if (GrandHallMiddles.Num() == 0)
	{
		for (const FRoomSpec& R : Rooms())
		{
			FVector& Middle = GrandHallMiddles.Add_GetRef(FVector(R.Center(), R.BaseFloorZ()));
			Nav.NearestFree(R.Center(), R.Floor, false, Middle);
		}
	}
	TArray<TPair<float, int32>> Halls;
	for (const FRoomSpec& R : Rooms())
	{
		// (On the roof only the four halls with the stairs matter.)
		if (FMath::Abs(R.Floor - Here) > 1 || (bRoof && R.Kind != ERoomKind::GrandStairwell))
		{
			continue;
		}
		const float Way = Nav.WalkMetres(GrandHallMiddles[R.Id], Me, bRoof ? G::RoofMaxWalk : G::SpawnMaxWalk);
		if (Way < G::SpawnMinWalk || Way > (bRoof ? G::RoofMaxWalk : G::SpawnMaxWalk))
		{
			continue;
		}
		if (bRoof)
		{
			// Everybody comes up the stairs: from the nearer ones sooner, but from all sides.
			Halls.Emplace(FMath::Pow(Rng.FRandRange(0.0001f, 1.f), FMath::Square(Way / 40.f)), R.Id);
			continue;
		}
		// By chance, its lairs four times as often as any other hall, those of the next storey (up or down the stairs) seldom.
		const float Weight = (G::Foe(Kind).Lairs.Contains(R.Kind) ? 4.f : 1.f) * (R.Floor == Here ? 1.f : 0.35f);
		Halls.Emplace(FMath::Pow(Rng.FRandRange(0.0001f, 1.f), 1.f / Weight), R.Id);
	}
	Halls.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key > B.Key; });
	for (int32 i = 0; i < FMath::Min(Halls.Num(), 5); ++i)
	{
		for (int32 Try = 0; Try < 3; ++Try)
		{
			if (Fits(Rooms()[Halls[i].Value], OutFeet))
			{
				InOutRoom = Halls[i].Value;
				return true;
			}
		}
	}
	return false;
}

AEnemyBase* ALakeGameMode::PlaceGrandFoe(EGrandFoe Kind, const FVector& Feet, float Yaw)
{
	const FRotator Facing(0.f, Yaw, 0.f);
	const float Health = GrandSurvival::HealthScale(GrandRun.Danger());
	AEnemyBase* E = nullptr;
	if (Kind == EGrandFoe::Spider)
	{
		E = GetWorld()->SpawnActorDeferred<ASpiderEnemy>(ASpiderEnemy::StaticClass(), FTransform(Facing, Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (E)
		{
			E->SetGrandFoe(Kind);
			E->SetFullHealth(GrandSurvival::Foe(Kind).Health * Health);
		}
	}
	else if (AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		C->MakeGrandFoe(Kind, GrandRun.Danger(), GrandNumber);
		E = C;
	}
	if (!E)
	{
		return nullptr;
	}
	++GrandNumber;
	const float Up = E->GetKind() == EEnemyKind::Flyer ? GrandSurvival::FlyHeightM * 100.f : E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f;
	E->FinishSpawning(FTransform(Facing, Feet + FVector(0, 0, Up)));
	Enemies.Add(E);
	GrandTracks.AddDefaulted_GetRef().Foe = E;
	return E;
}

void ALakeGameMode::OnGrandThiefGone()
{
	SayGrandNews(TEXT("The golden thief got away"), false, 3.f);
}

void ALakeGameMode::TickGrandSurvival(float DeltaSeconds)
{
	namespace G = GrandSurvival;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Lake || !Player || Player->IsDead())
	{
		return;
	}
	if (GrandNewsLeft > 0.f && (GrandNewsLeft -= DeltaSeconds) <= 0.f)
	{
		GrandNews.Reset();
	}
	if (GrandTakenLeft > 0.f && (GrandTakenLeft -= DeltaSeconds) <= 0.f)
	{
		GrandTaken.Reset();
	}
	bGrandCheated |= Player->IsInvincible();
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	const FVector Feet = GrandFeet(*Lake, *Player);
	const int32 Floor = GrandCastleLayout::FloorIndexAtZ(Feet.Z);

	int32 Alive[G::NumFoes] = {};
	for (const AEnemyBase* E : Enemies)
	{
		if (IsValid(E) && !E->IsDead() && E->GetGrandFoe() != EGrandFoe::Count)
		{
			++Alive[int32(E->GetGrandFoe())];
		}
	}
	for (const FGrandWaiting& W : GrandQueue)
	{
		++Alive[int32(W.Kind)];
	}
	const G::FRun::FEvents News = GrandRun.Tick(DeltaSeconds, Floor, Alive, Rng);
	if (News.Minute > 0)
	{
		SayGrandNews(FString::Printf(TEXT("%d %s SURVIVED   +%s"), News.Minute, News.Minute == 1 ? TEXT("MINUTE") : TEXT("MINUTES"), *G::Points(News.MinutePoints)), true, 3.f);
		if (Audio)
		{
			Audio->PlayShop(AGameAudio::EShopSound::Upgrade);
		}
	}
	if (News.NewFloor != INDEX_NONE)
	{
		const G::FFloor& F = G::Floor(News.NewFloor);
		SayGrandNews(FString::Printf(TEXT("%s   +%s   -   all points x%d now, and more danger"), F.Name, *G::Points(News.NewFloorPoints), F.Multiplier), true, 5.f);
		if (Audio)
		{
			Audio->PlayShop(AGameAudio::EShopSound::Buy);
		}
	}
	if (News.Group.Kind != EGrandFoe::Count)
	{
		for (int32 i = 0; i < News.Group.Count; ++i)
		{
			GrandQueue.Add({ News.Group.Kind, INDEX_NONE });
		}
		if (News.Group.bFirst || News.Group.Kind == EGrandFoe::Axe || News.Group.Kind == EGrandFoe::Thief)
		{
			SayGrandNews(G::Foe(News.Group.Kind).Coming, News.Group.Kind == EGrandFoe::Thief, 4.f);
			if (Audio && News.Group.Kind >= EGrandFoe::Brute && News.Group.Kind != EGrandFoe::Thief)
			{
				// Heard through the walls.
				Audio->PlayRoar(Player->GetActorLocation() + FVector(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * 1500.f, News.Group.Kind == EGrandFoe::Axe ? 1.4f : 1.f);
			}
		}
	}

	// One after the other out of their hall (several in one frame would stutter on the phone).
	if (GrandQueue.Num() > 0 && (GrandWait -= DeltaSeconds) <= 0.f)
	{
		GrandWait = 0.25f;
		FGrandWaiting& W = GrandQueue[0];
		FVector Spot;
		if (FindGrandSpot(*Lake, *Player, W.Kind, nullptr, W.Room, Spot))
		{
			const FVector To = Player->GetActorLocation() - (Lake->GetActorLocation() + Spot * 100.f);
			PlaceGrandFoe(W.Kind, Lake->GetActorLocation() + Spot * 100.f, To.Rotation().Yaw);
			const FGrandWaiting Done = W;
			GrandQueue.RemoveAt(0);
			if (GrandQueue.Num() > 0 && GrandQueue[0].Kind == Done.Kind && GrandQueue[0].Room == INDEX_NONE)
			{
				GrandQueue[0].Room = Done.Room;
			}
		}
		else if (GrandQueue.Num() > 1)
		{
			// No place for this one now: the next one's turn (or one that never finds a place would keep all the others away).
			const FGrandWaiting Later = { W.Kind, INDEX_NONE };
			GrandQueue.RemoveAt(0);
			GrandQueue.Add(Later);
		}
	}

	// Left behind (another storey, the far end of the castle) or held up by something: it turns up again near the player.
	GrandTracks.RemoveAll([](const FGrandTrack& T) { return !T.Foe.IsValid() || T.Foe->IsDead(); });
	for (FGrandTrack& T : GrandTracks)
	{
		AEnemyBase& E = *T.Foe;
		const FVector At = E.GetActorLocation();
		if (E.CanSeeTarget() || E.GetGrandFoe() == EGrandFoe::Thief || FVector::Dist(At, T.At) > 150.f)
		{
			T.Still = 0.f;
			T.At = At;
		}
		T.Still += DeltaSeconds;
		const bool bFar = !E.CanSeeTarget() && E.GetGrandFoe() != EGrandFoe::Thief && (E.GetWayMetres() < 0.f || E.GetWayMetres() > (Floor == GrandCastleLayout::RoofFloorIndex ? G::RoofLostWalk : G::LostWalk));
		T.Lost = bFar ? T.Lost + DeltaSeconds : 0.f;
		if (T.Lost < G::LostSeconds && T.Still < G::StuckSeconds)
		{
			continue;
		}
		T.Lost = T.Still = 0.f; // (nothing found: again after a while)
		const float Half = E.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		int32 Room = INDEX_NONE;
		FVector Spot;
		if (!PlayerSeesBody(*GetWorld(), *Player, &E, At - FVector(0, 0, Half), E.GetCapsuleComponent()->GetScaledCapsuleRadius(), Half)
			&& FindGrandSpot(*Lake, *Player, E.GetGrandFoe(), &E, Room, Spot))
		{
			UE_LOG(LogGrandSurvival, Log, TEXT("%s was left behind (%.0f m to go): appears in %s"), G::Foe(E.GetGrandFoe()).Name, E.GetWayMetres(), GrandCastleLayout::Rooms().IsValidIndex(Room) ? GrandCastleLayout::Rooms()[Room].Name : TEXT("the sky"));
			E.SetActorLocation(Lake->GetActorLocation() + Spot * 100.f + FVector(0, 0, E.GetKind() == EEnemyKind::Flyer ? G::FlyHeightM * 100.f : Half + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
			E.OnTeleported();
			T.At = E.GetActorLocation();
			break; // (one a frame)
		}
	}

	TickGrandSupplies(*Lake, *Player, Feet, Floor, DeltaSeconds);
}

void ALakeGameMode::OnGrandKill(AEnemyBase& Enemy)
{
	namespace G = GrandSurvival;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Lake || !Player || !Enemy.WasKilledByPlayer() || Enemy.GetGrandFoe() == EGrandFoe::Count)
	{
		return;
	}
	++Kills;
	const FVector Feet = GrandFeet(*Lake, Enemy) - FVector(0, 0, Enemy.GetKind() == EEnemyKind::Flyer ? 1.5f : 0.f);
	const int32 Floor = GrandCastleLayout::FloorIndexAtZ(Feet.Z);
	const int32 Won = GrandRun.OnKill(Enemy.GetGrandFoe(), Enemy.bKilledByHeadshot, Floor);
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayKillConfirm(false);
		if (Enemy.GetGrandFoe() == EGrandFoe::Thief)
		{
			Audio->PlayShop(AGameAudio::EShopSound::Buy);
		}
		else if (Enemy.GetGrandFoe() == EGrandFoe::Axe)
		{
			Audio->PlayVictory();
		}
	}
	if (Enemy.GetGrandFoe() == EGrandFoe::Thief)
	{
		SayGrandNews(FString::Printf(TEXT("GOLDEN THIEF CAUGHT!   +%s"), *G::Points(Won)), true, 4.f);
	}
	else if (Enemy.GetGrandFoe() == EGrandFoe::Axe)
	{
		SayGrandNews(FString::Printf(TEXT("THE RED BRUTE IS DEAD!   +%s"), *G::Points(Won)), true, 5.f);
	}
	Rewards::FKillPopup Popup;
	Popup.Euros = Won;
	Popup.bPoints = true;
	Popup.bHeadshot = Enemy.bKilledByHeadshot;
	if (Enemy.bKilledByHeadshot)
	{
		const float Before = Player->GetHealth();
		Player->Heal(G::HeadshotHealth);
		Popup.Health = FMath::RoundToInt(Player->GetHealth() - Before);
	}
	Popup.Where = Enemy.GetActorLocation() + FVector(0, 0, Enemy.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 40.f);
	KillPopups.Add(Popup);

	const ESupply Left = G::Drop(Enemy.GetGrandFoe(), Player->GetHealth() / FMath::Max(1.f, Player->GetMaxHealth()), Rng);
	FVector Spot;
	if (Left != ESupply::Count && Lake->GetGrandCastleNav().NearestFree(FVector2D(Feet), Floor, false, Spot, 4.f))
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ACastleSupply* S = GetWorld()->SpawnActor<ACastleSupply>(ACastleSupply::StaticClass(), FTransform(Lake->GetActorLocation() + Spot * 100.f), SP))
		{
			S->Setup(Left, true);
			S->SetTimeLeft(G::DropStaysSeconds);
			GrandDrops.Add(S);
		}
	}
}

// ------------------------------------------------------------------ what lies there

bool ALakeGameMode::TakeGrandSupply(AFPSCharacter& Player, ESupply Kind)
{
	namespace G = GrandSurvival;
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	auto Say = [this](const FString& Text, float Seconds = 2.5f)
	{
		GrandTaken = Text;
		GrandTakenLeft = Seconds;
	};
	switch (Kind)
	{
	case ESupply::Ammo:
	{
		FArsenal& A = Player.GetArsenalMutable();
		TArray<FString> Got;
		bool bAnyGun = false;
		for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
		{
			const EWeapon W = A.GetWeaponInSlot(i);
			const int32 Box = A.IsSlotEmpty(i) ? 0 : G::BoxBullets(W);
			const int32 Before = A.StateOfSlot(i).TotalAmmo();
			bAnyGun |= Box > 0;
			if (Box > 0 && Before < A.StateOfSlot(i).MaxTotal)
			{
				A.AddBullets(i, Box);
				Got.Add(FString::Printf(TEXT("+%d %s"), A.StateOfSlot(i).TotalAmmo() - Before, FWeaponSpec::Get(W).Name));
			}
		}
		if (Got.Num() == 0)
		{
			Say(bAnyGun ? TEXT("AMMO: every gun is full") : TEXT("AMMO: for guns you find (the pistol never runs out)"));
			return false;
		}
		Say(FString::Join(Got, TEXT("   ")));
		if (Audio)
		{
			Audio->PlayReload(EWeapon::Pistol, 0.6f);
		}
		return true;
	}
	case ESupply::Food:
		if (Player.GetHealth() >= Player.GetMaxHealth() - 1.f)
		{
			Say(TEXT("FOOD: you are not hurt"));
			return false;
		}
		Say(FString::Printf(TEXT("+%d HEALTH"), FMath::RoundToInt(FMath::Min(G::FoodHealth, Player.GetMaxHealth() - Player.GetHealth()))));
		Player.Heal(G::FoodHealth);
		break;
	case ESupply::Grenades:
	{
		const int32 Had = Player.GetGrenades(), Now = FMath::Min(G::MostGrenades, Had + G::GrenadesEach);
		if (Now <= Had)
		{
			Say(FString::Printf(TEXT("GRENADES: you can't carry more than %d"), G::MostGrenades));
			return false;
		}
		Player.GiveGrenades(Now);
		Say(FString::Printf(TEXT("+%d %s"), Now - Had, Now - Had == 1 ? TEXT("GRENADE") : TEXT("GRENADES")));
		break;
	}
	case ESupply::Gold:
		Say(FString::Printf(TEXT("GOLD   +%s"), *G::Points(GrandRun.OnGold())));
		if (Audio)
		{
			Audio->PlayShop(AGameAudio::EShopSound::Sell);
		}
		return true;
	case ESupply::Fury:
		Player.GiveFury(G::FurySeconds);
		Say(FString::Printf(TEXT("FURY!   x%d damage for %d seconds"), FMath::RoundToInt(G::FuryFactor), FMath::RoundToInt(G::FurySeconds)), 3.5f);
		if (Audio)
		{
			Audio->PlayFireBreath(Player.GetActorLocation());
		}
		return true;
	default:
		return false;
	}
	if (Audio)
	{
		Audio->PlayShop(AGameAudio::EShopSound::Upgrade);
	}
	return true;
}

void ALakeGameMode::TickGrandSupplies(const ALakeWorld& Lake, AFPSCharacter& Player, const FVector& Feet, int32 Floor, float DeltaSeconds)
{
	namespace G = GrandSurvival;
	const FVector Me = Player.GetActorLocation();
	auto Reached = [&](const FVector& Where) { return FVector::Dist2D(Where, Me) < G::TakeWithinCm && FMath::Abs(Where.Z - (Lake.GetActorLocation().Z + Feet.Z * 100.f)) < 150.f; };
	const float InView = Floor == GrandCastleLayout::RoofFloorIndex ? 20000.f : 5500.f; // (nothing hides things on the open roof)
	auto Near = [&](const FVector& Where) { return FVector::Dist(Where, Me) < InView && GrandCastleLayout::FloorIndexAtZ(Lake.ToMetres(Where).Z) == Floor; };
	for (FGrandSupply& S : GrandSupplies)
	{
		const FVector Where = Lake.GetActorLocation() + S.Feet * 100.f;
		if (S.Spec.Kind == ESupply::Weapon)
		{
			// Swapped for the one in hand: that one lies there for a while.
			if (AWeaponPickup* P = S.Gun.Get(); P && P->GetWeapon() != S.Spec.Weapon)
			{
				P->SetLifeSpan(G::DropStaysSeconds * 1.6f);
				GrandLeftGuns.Add(P);
				S.Gun.Reset();
			}
			if (!S.Gun.IsValid())
			{
				if (S.bWasThere)
				{
					S.bWasThere = false;
					S.ReturnIn = G::ReturnSeconds(S.Spec.Kind);
				}
				if ((S.ReturnIn -= DeltaSeconds) <= 0.f)
				{
					FActorSpawnParameters SP;
					SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (AWeaponPickup* P = GetWorld()->SpawnActor<AWeaponPickup>(AWeaponPickup::StaticClass(), FTransform(Where), SP))
					{
						P->SetWeapon(S.Spec.Weapon);
						P->SetBullets(G::GunBullets(S.Spec.Weapon));
						S.Gun = P;
						S.bWasThere = true;
					}
				}
			}
			if (AWeaponPickup* P = S.Gun.Get())
			{
				P->SetActorHiddenInGame(!Near(Where));
				// Walked over: into a free hand, or its bullets to the same gun. (Both hands full: the TAKE button swaps it.)
				const FArsenal& A = Player.GetArsenal();
				const int32 Have = A.FindSlot(S.Spec.Weapon);
				if (Reached(Where) && Player.GetPickupInReach() == P && (Have != INDEX_NONE ? A.StateOfSlot(Have).TotalAmmo() < A.StateOfSlot(Have).MaxTotal : A.FirstEmptySlot() != INDEX_NONE)
					&& Player.TakePickup())
				{
					GrandTaken = FString::Printf(TEXT("%s   +%d"), FWeaponSpec::Get(S.Spec.Weapon).Name, G::GunBullets(S.Spec.Weapon));
					GrandTakenLeft = 2.5f;
					if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
					{
						Audio->PlayReload(S.Spec.Weapon, 0.7f);
					}
				}
			}
			continue;
		}
		ACastleSupply* A = S.Actor.Get();
		if (!A)
		{
			continue;
		}
		A->SetShown(Near(Where));
		if (!A->IsThere())
		{
			if ((S.ReturnIn -= DeltaSeconds) <= 0.f)
			{
				A->SetThere(true);
			}
		}
		else if (Reached(Where) && TakeGrandSupply(Player, S.Spec.Kind))
		{
			A->SetThere(false);
			S.ReturnIn = G::ReturnSeconds(S.Spec.Kind);
		}
	}
	GrandDrops.RemoveAll([](const TWeakObjectPtr<ACastleSupply>& D) { return !D.IsValid(); });
	for (const TWeakObjectPtr<ACastleSupply>& D : GrandDrops)
	{
		D->SetShown(Near(D->GetActorLocation()));
		if (Reached(D->GetActorLocation()) && TakeGrandSupply(Player, D->GetKind()))
		{
			D->Destroy();
		}
	}
	GrandLeftGuns.RemoveAll([](const TWeakObjectPtr<AWeaponPickup>& P) { return !P.IsValid(); });
}

int32 ALakeGameMode::GrandSlotToSwap(const FArsenal& Arsenal)
{
	// The pistol stays (it never runs out): with it or the knife in hand, the gun with the least shots left goes.
	const EWeapon InHand = Arsenal.GetCurrent();
	if (InHand != EWeapon::Pistol && InHand != EWeapon::Knife)
	{
		return Arsenal.GetSlot();
	}
	int32 Best = INDEX_NONE;
	float Least = TNumericLimits<float>::Max();
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = Arsenal.GetWeaponInSlot(i);
		if (Arsenal.IsSlotEmpty(i) || W == EWeapon::Pistol || W == EWeapon::Knife)
		{
			continue;
		}
		const float Share = float(Arsenal.StateOfSlot(i).TotalAmmo()) / FMath::Max(1, GrandSurvival::GunBullets(W));
		if (Share < Least)
		{
			Least = Share;
			Best = i;
		}
	}
	return Best != INDEX_NONE ? Best : Arsenal.GetSlot();
}

// ------------------------------------------------------------------ the record

void ALakeGameMode::OfferGrandRecord()
{
	if (bGrandCheated || GrandRun.Score <= GrandBest.Score)
	{
		return;
	}
	GrandBest.Score = GrandRun.Score;
	GrandBest.Seconds = int32(GrandRun.Seconds);
	GrandBest.Floor = GrandRun.HighestFloor + 1;
	bGrandRecord = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestGrandCastleScore = GrandBest.Score;
		Saves->BestGrandCastleSeconds = GrandBest.Seconds;
		Saves->BestGrandCastleFloor = GrandBest.Floor;
		Saves->Write();
	}
	UE_LOG(LogGrandSurvival, Log, TEXT("New record: %d points, %d s, floor %d"), GrandBest.Score, GrandBest.Seconds, GrandBest.Floor);
}

void ALakeGameMode::SkipGrandTime(float Seconds)
{
	GrandRun.Seconds += FMath::Max(0.f, Seconds);
	bGrandCheated = true;
}

void ALakeGameMode::SetGrandRunForShots(float Seconds, int32 InScore, int32 InKills, int32 Headshots, int32 Chain, bool bRecord)
{
	GrandRun.Seconds = Seconds;
	GrandRun.Score = InScore;
	GrandRun.Kills = InKills;
	GrandRun.Headshots = Headshots;
	GrandRun.Chain = GrandRun.BestChain = Chain;
	GrandRun.ChainLeft = Chain > 0 ? GrandSurvival::ChainSeconds * 0.7f : 0.f;
	bGrandRecord = bRecord;
	bGrandCheated = true; // (never kept)
}
