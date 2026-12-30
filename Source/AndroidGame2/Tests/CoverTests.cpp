#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/GiantStone.h"
#include "Enemy/SpearProjectile.h"
#include "Game/Cover.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/AllyRules.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/WallBlock.h"

namespace CoverTestsLocal
{
	/** An empty world with a floor at z = 0 and a wall-gun wall across x = 0 (40 cm thick, 3 m high). */
	struct FCoverWorld
	{
		UWorld* World = nullptr;
		AWallBlock* Wall = nullptr;
		FCoverWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("CoverTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			Box(FVector(0, 0, -50.f), FVector(5000.f, 5000.f, 50.f));
			Wall = AWallBlock::Raise(World, FVector::ZeroVector, 90.f, 0.01f);
			for (int32 i = 0; i < 40; ++i)
			{
				Wall->Tick(1.f / 30.f);
			}
		}
		~FCoverWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		UBoxComponent* Box(const FVector& At, const FVector& Half)
		{
			AActor* A = World->SpawnActor<AActor>();
			UBoxComponent* B = NewObject<UBoxComponent>(A);
			A->SetRootComponent(B);
			B->SetBoxExtent(Half);
			B->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			B->RegisterComponent();
			A->SetActorLocation(At);
			return B;
		}
		/** Standing on the floor. */
		template <typename T>
		T* Stand(T* C, float X, float Y = 0.f)
		{
			C->SetActorLocation(FVector(X, Y, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
			return C;
		}
		template <typename T>
		T* Spawn(float X, float Y = 0.f)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			T* C = World->SpawnActor<T>(T::StaticClass(), FVector(X, Y, 200.f), FRotator::ZeroRotator, P);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			return Stand(C, X, Y);
		}
		AEnemyCreature* Creature(EEnemyKind Kind, float X, float Y = 0.f)
		{
			const FTransform T(FRotator::ZeroRotator, FVector(X, Y, 500.f));
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			C->SetKind(Kind, 7.f);
			C->FinishSpawning(T);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			return Stand(C, X, Y);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoverMeleeTest, "AndroidGame2.Cover.Melee", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoverMeleeTest::RunTest(const FString& Parameters)
{
	using namespace CoverTestsLocal;
	FCoverWorld T;
	AFPSCharacter* Player = T.Spawn<AFPSCharacter>(80.f);
	for (const EEnemyKind K : { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Flyer, EEnemyKind::Giant })
	{
		AEnemyCreature* C = T.Creature(K, K == EEnemyKind::Giant ? -200.f : -80.f);
		const int32 Id = int32(K);
		TestFalse(FString::Printf(TEXT("Kind %d: not through the wall (a 7 m giant not down over it either)"), Id), Cover::CanReach(C, Player));
		TestFalse(FString::Printf(TEXT("Kind %d: nor the player's side through it"), Id), Cover::CanReach(Player, C));
		// Another creature right at the wall used to make the way "clear".
		AEnemyCreature* Between = T.Creature(EEnemyKind::Spear, -55.f);
		T.Stand(C, -330.f);
		TestFalse(FString::Printf(TEXT("Kind %d: nor with another creature in between"), Id), Cover::CanReach(C, Player));
		Between->Destroy();
		T.Stand(C, 330.f);
		TestTrue(FString::Printf(TEXT("Kind %d: hits on the same side"), Id), Cover::CanReach(C, Player) && Cover::CanReach(Player, C));
		C->Destroy();
	}
	// A knee-high stone in between doesn't stop it, a tall rock does.
	AEnemyCreature* Giant = T.Creature(EEnemyKind::Giant, 500.f);
	AEnemyCreature* Spear = T.Creature(EEnemyKind::Spear, 300.f, 60.f);
	UBoxComponent* Low = T.Box(FVector(180.f, 0, 40.f), FVector(30.f, 200.f, 40.f));
	TestTrue(TEXT("Over a low stone"), Cover::CanReach(Giant, Player) && Cover::CanReach(Spear, Player));
	Low->SetBoxExtent(FVector(30.f, 200.f, 180.f));
	TestFalse(TEXT("Giant: not through a tall rock"), Cover::CanReach(Giant, Player));
	TestFalse(TEXT("Spear: not through a tall rock"), Cover::CanReach(Spear, Player));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoverShotsTest, "AndroidGame2.Cover.Shots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoverShotsTest::RunTest(const FString& Parameters)
{
	using namespace CoverTestsLocal;
	FCoverWorld T;
	AFPSCharacter* Player = T.Spawn<AFPSCharacter>(90.f);
	const float Full = Player->GetHealth();

	// Standing right at the wall, the hand / muzzle is already on its other side.
	AEnemyCreature* Archer = T.Creature(EEnemyKind::Archer, -56.f);
	const FVector Hand = Archer->GetActorLocation() + FVector(110.f, 0, 70.f);
	const FVector Start = Cover::ClearStart(Archer, Hand, 5.f);
	TestTrue(FString::Printf(TEXT("The arrow starts on the shooter's side (x %.0f)"), Start.X), Start.X < -20.f);
	const FVector Free = Archer->GetActorLocation() + FVector(-110.f, 0, 70.f);
	TestEqual(TEXT("Nothing in the way: from the hand itself"), Cover::ClearStart(Archer, Free, 5.f), Free);
	auto Fly = [&](bool bGiantArrow)
	{
		FActorSpawnParameters P;
		P.Instigator = Archer;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASpearProjectile* A = T.World->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), Cover::ClearStart(Archer, Hand, bGiantArrow ? 15.f : 5.f), FRotator::ZeroRotator, P);
		if (!A->HasActorBegunPlay())
		{
			A->DispatchBeginPlay(); // (else it hangs in the air in a bare test world)
		}
		const FVector V(bGiantArrow ? 9000.f : 4500.f, 0, 0);
		bGiantArrow ? A->LaunchGiantArrow(V, Archer) : A->Launch(V, Archer, true);
		for (int32 i = 0; i < 10; ++i)
		{
			T.World->Tick(LEVELTICK_All, 1.f / 30.f);
			++GFrameCounter;
			T.Stand(Archer, -56.f);
			T.Stand(Player, 90.f);
		}
		TestFalse(TEXT("The arrow has landed"), IsValid(A) && A->GetActorEnableCollision() && A->GetRootComponent()->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
		return Player->GetHealth();
	};
	TestEqual(TEXT("An arrow shot at the wall doesn't come through"), Fly(false), Full);
	TestFalse(TEXT("... and the wall stands"), T.Wall->IsCrumbling());
	for (AActor* Ally : { static_cast<AActor*>(T.Spawn<AAllyFighter>(-56.f, 100.f)), static_cast<AActor*>(T.Spawn<AAllyGunner>(-56.f, -100.f)) })
	{
		TestTrue(TEXT("An ally's gun doesn't poke through"), Cover::ClearStart(Ally, Ally->GetActorLocation() + FVector(120.f, 0, 40.f)).X < -20.f);
		Ally->Destroy();
	}

	// A giant's rock is fatter than the wall is thick: it used to hurt whoever stood right behind it.
	auto Throw = [&](float FromX, float Speed)
	{
		Player->Heal(1000.f);
		const FTransform From(FRotator::ZeroRotator, FVector(FromX, 0, 130.f));
		AGiantStone* Rock = T.World->SpawnActor<AGiantStone>(AGiantStone::StaticClass(), From);
		Rock->Launch(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")), nullptr, FTransform(FRotator::ZeroRotator, From.GetLocation(), FVector(1.4f)),
			FVector(Speed, 0, 0), nullptr, 70.f, true);
		for (int32 i = 0; i < 60 && IsValid(Rock); ++i)
		{
			Rock->Tick(1.f / 30.f);
		}
		return Player->GetHealth();
	};
	T.Stand(Player, 60.f);
	TestEqual(TEXT("Rock against the wall: safe behind it"), Throw(-500.f, 2000.f), Full);
	TestTrue(TEXT("Rock on this side: hurts"), Throw(600.f, -2000.f) < Full);

	// The giant with the bow: his arrow brings the wall down, but doesn't hurt anybody behind it.
	Player->Heal(1000.f);
	TestEqual(TEXT("The giant arrow stops at the wall"), Fly(true), Full);
	TestTrue(TEXT("... which comes down"), !IsValid(T.Wall) || T.Wall->IsCrumbling());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoverBlastTest, "AndroidGame2.Cover.Blast", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoverBlastTest::RunTest(const FString& Parameters)
{
	using namespace CoverTestsLocal;
	FCoverWorld T;
	AEnemyCreature* C = T.Creature(EEnemyKind::Spear, 90.f);
	auto Hurt = [&](const FVector& At)
	{
		const float Before = C->GetHealth();
		AExplosive::Blast(T.World, At, 800.f, 10.f, nullptr, nullptr);
		return Before - C->GetHealth();
	};
	TestEqual(TEXT("Behind the wall: safe from a blast on the other side"), Hurt(FVector(-60.f, 0, 4.f)), 0.f);
	TestTrue(TEXT("On the same side: hurt"), Hurt(FVector(300.f, 0, 4.f)) > 0.f);
	UBoxComponent* Ridge = T.Box(FVector(200.f, 0, 10.f), FVector(20.f, 300.f, 15.f));
	TestTrue(TEXT("A bump in the ground is no cover"), Hurt(FVector(300.f, 0, 4.f)) > 0.f);
	Ridge->SetBoxExtent(FVector(20.f, 300.f, 300.f));
	TestEqual(TEXT("A rock is"), Hurt(FVector(300.f, 0, 4.f)), 0.f);
	T.Box(FVector(90.f, 0, 260.f), FVector(400.f, 400.f, 10.f));
	TestEqual(TEXT("A floor over its head is"), Hurt(FVector(90.f, 0, 275.f)), 0.f);

	// The soldier who has turned waits until he can see the player.
	AllyRules::FBetrayal B;
	B.OnPlayerHit(1000.f, true);
	TestFalse(TEXT("20 s unwatched, but a wall in between"), B.Tick(AllyRules::BetrayAfterUnwatched + 1.f, false, [] { return false; }));
	TestTrue(TEXT("As soon as he sees the player"), B.Tick(0.1f, false, [] { return true; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrenadesFallTest, "AndroidGame2.Player.GrenadesFall", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGrenadesFallTest::RunTest(const FString& Parameters)
{
	// Nothing thrown ever hangs in the air or on a wall, whatever it hits and whatever goes away under it.
	CoverTestsLocal::FCoverWorld T;
	auto Run = [](AExplosive* E, float Seconds)
	{
		for (int32 i = 0; i < FMath::RoundToInt(Seconds * 60.f) && IsValid(E); ++i)
		{
			E->Tick(1.f / 60.f);
		}
	};
	auto Throw = [&](const FVector& From, const FVector& Velocity, EWeapon W = EWeapon::LongGrenade) { return AExplosive::Launch(T.World, W, From, Velocity, 1.f, nullptr); };
	auto OnFloor = [&](const FString& What, AExplosive* E)
	{
		if (TestTrue(What + TEXT(": still there"), IsValid(E)))
		{
			TestTrue(FString::Printf(TEXT("%s: lies on the floor (%.0f cm up)"), *What, E->GetActorLocation().Z), E->IsResting() && E->GetActorLocation().Z < 10.f);
			E->Destroy();
		}
	};
	AExplosive* E = Throw(FVector(300.f, 0, 200.f), FVector(-900.f, 0, 100.f));
	Run(E, 2.8f);
	OnFloor(TEXT("against a wall"), E);
	E = Throw(FVector(300.f, 1500.f, 100.f), FVector(200.f, 0, 0));
	Run(E, 2.8f);
	OnFloor(TEXT("on the ground"), E);
	// A steep roof (60 deg): it slides right down.
	UBoxComponent* Roof = T.Box(FVector(1500.f, 0, 200.f), FVector(200.f, 200.f, 10.f));
	Roof->GetOwner()->SetActorRotation(FRotator(60.f, 0, 0));
	E = Throw(FVector(1500.f, 0, 330.f), FVector::ZeroVector);
	Run(E, 2.8f);
	OnFloor(TEXT("on a steep roof"), E);
	Roof->GetOwner()->Destroy();
	// A shelf it lies on vanishes; the same for C4 stuck to its side and to something that moves.
	for (const EWeapon W : { EWeapon::LongGrenade, EWeapon::C4 })
	{
		UBoxComponent* Shelf = T.Box(FVector(1500.f, 0, 200.f), FVector(100.f, 100.f, 10.f));
		E = Throw(FVector(1500.f, 0, 230.f), FVector::ZeroVector, W);
		Run(E, 1.2f);
		TestTrue(TEXT("lies on the shelf"), E->IsResting() && E->GetActorLocation().Z > 205.f);
		Shelf->GetOwner()->Destroy();
		Run(E, 1.5f);
		OnFloor(TEXT("the shelf is gone"), E);
	}
	E = Throw(FVector(300.f, 0, 150.f), FVector(-900.f, 0, 0), EWeapon::C4);
	Run(E, 2.f);
	TestTrue(TEXT("C4 sticks to a wall"), E->IsResting() && E->GetActorLocation().Z > 50.f);
	T.Wall->Destroy();
	Run(E, 2.f);
	OnFloor(TEXT("C4 on a wall that is gone"), E);
	// Dropped on a creature's head: off it, onto the floor; C4 stays on it until it is gone.
	AEnemyCreature* C = T.Spawn<AEnemyCreature>(2500.f);
	C->GetCharacterMovement()->DisableMovement();
	const FVector Over = C->GetActorLocation() + FVector(0, 0, 250.f);
	E = Throw(Over, FVector::ZeroVector);
	Run(E, 2.8f);
	OnFloor(TEXT("on a creature's head"), E);
	E = Throw(Over, FVector::ZeroVector, EWeapon::C4);
	Run(E, 2.f);
	TestTrue(TEXT("C4 sticks to a creature"), E->IsResting() && E->GetActorLocation().Z > 50.f);
	C->Destroy();
	Run(E, 2.f);
	OnFloor(TEXT("C4 on a creature that is gone"), E);
	return true;
}

#endif
