#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Components/CapsuleComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "StaticMeshResources.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Enemy/EnemyCreature.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/GameSettings.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "World/CastleLayout.h"
#include "World/CastleNav.h"
#include "World/LakeWorld.h"

// The castle's three storeys: finding the way (plain math), solid floors, and everybody getting about in the real thing.
namespace CastleStoreysLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using CastleNav::EZone;

	struct FStoreysWorld
	{
		UWorld* World = nullptr;
		ALakeWorld* Castle = nullptr;
		FStoreysWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("CastleStoreysWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			FURL URL;
			URL.AddOption(TEXT("Castle"));
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
			Castle = World->SpawnActor<ALakeWorld>();
			Tick(3);
		}
		~FStoreysWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(int32 Frames = 1)
		{
			for (int32 i = 0; i < Frames; ++i)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
		}
		FVector At(const FVector& M) const { return Castle->GetActorLocation() + M * 100.f; }
		FVector FeetM(const AActor* A) const { return Castle->ToMetres(A->GetActorLocation() - FVector(0, 0, A->GetSimpleCollisionHalfHeight())); }
		/** Somebody to follow or go for, standing there and tough enough to last. */
		void Put(ACharacter* C, const FVector& FloorM)
		{
			C->SetActorLocation(At(FloorM) + FVector(0, 0, C->GetSimpleCollisionHalfHeight() + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
			C->GetCharacterMovement()->StopMovementImmediately();
		}
		AEnemyCreature* Giant(const FVector& FloorM)
		{
			const float Scale = CastleSurvivalRules::GiantHeightMetres * 100.f / AEnemyCreature::HeightCm;
			const FTransform T(FRotator::ZeroRotator, At(FloorM) + FVector(0, 0, 90.f * Scale + 15.f));
			AEnemyCreature* G = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T);
			G->MakeCastleGiant();
			G->FinishSpawning(T);
			return G;
		}
		AEnemyCreature* Boss(const FVector& FloorM)
		{
			const FTransform T(FRotator::ZeroRotator, At(FloorM) + FVector(0, 0, 90.f * CastleSurvivalRules::BossBrute::Scale + 15.f));
			AEnemyCreature* G = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T);
			G->MakeCastleBossBrute();
			G->FinishSpawning(T);
			return G;
		}
		AEnemyCreature* Flyer(bool bBig, int32 Wave, const FVector& M)
		{
			const FTransform T(FRotator::ZeroRotator, At(M));
			AEnemyCreature* F = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T);
			F->SetKind(EEnemyKind::Flyer);
			F->MakeCastleFlyer(bBig, Wave, 10.f);
			F->FinishSpawning(T);
			return F;
		}
	};

	FString S(const FVector& P) { return FString::Printf(TEXT("(%.1f %.1f %.1f)"), P.X, P.Y, P.Z); }

	/** A spot in every zone where one can stand. */
	FVector Spot(EZone Z)
	{
		const FVector2D XY = CastleNav::ClampToZone(Z, Z == EZone::Court ? FVector2D(-16.f, 0.f) : Z == EZone::Yard ? FVector2D(-68.5f, 5.f)
			: Z == EZone::RampW || Z == EZone::RampE ? FVector2D(-5.f, Z == EZone::RampW ? -28.f : 28.f) : FVector2D(-60.f, 2.f));
		return FVector(XY, CastleNav::FloorOf(Z));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleNavTest, "AndroidGame2.Castle.StoreysNav", CastleStoreysLocal::Flags)
bool FCastleNavTest::RunTest(const FString& Parameters)
{
	using namespace CastleStoreysLocal;
	using namespace CastleLayout;
	TestTrue(TEXT("three storeys, 6+ m each"), GroundZ - MidZ >= 6.f && MidZ - LowZ >= 6.f);
	TestTrue(TEXT("the yard lies on the side away from the flyers"), YardX1 < KeepBackX && CastleSurvivalRules::MountainApproachFloorZ(200.f) > GroundZ);
	TestEqual(TEXT("yard's ground"), TerrainHeight(-68.f, 0.f), LowZ);
	TestEqual(TEXT("under the spawn"), FloorBelow(PlayerSpawnXY().X, 0.f, GroundZ), GroundZ);
	TestEqual(TEXT("in the knights' hall"), FloorBelow(PlayerSpawnXY().X, 0.f, MidZ + 1.f), MidZ);
	TestEqual(TEXT("in the cellar"), FloorBelow(-30.f, 0.f, LowZ + 1.f), LowZ);
	TestEqual(TEXT("over the yard"), FloorBelow(-68.f, 0.f, GroundZ + 5.f), LowZ);

	const int32 Count = int32(EZone::Count);
	for (int32 i = 0; i < Count; ++i)
	{
		const EZone Z = EZone(i);
		TestEqual(FString::Printf(TEXT("spot of zone %d lies in it"), i), int32(CastleNav::ZoneAt(Spot(Z))), i);
	}
	// Walkers get from every room to every other one, by a way as long as they were told, gate shut or broken.
	for (const bool bGate : { false, true })
	{
		for (int32 a = 0; a < Count; ++a)
		{
			for (int32 b = 0; b < Count; ++b)
			{
				FVector P = Spot(EZone(a));
				const FVector To = Spot(EZone(b));
				float Length = 0.f, Walked = 0.f;
				CastleNav::NextWalkPoint(P, To, bGate, &Length);
				float MaxStep = 0.f; // climbing without stairs
				while (FVector::Dist(P, To) > 0.3f && Walked < 400.f)
				{
					const FVector D = (CastleNav::NextWalkPoint(P, To, bGate) - P).GetClampedToMaxSize(0.2f);
					MaxStep = FMath::Max(MaxStep, FMath::Abs(D.Z) / FMath::Max(D.Size2D(), 0.01f));
					P += D;
					Walked += 0.2f;
				}
				if (FVector::Dist(P, To) > 0.3f || Walked > Length * 1.25f + 3.f || MaxStep > 1.f)
				{
					AddError(FString::Printf(TEXT("walk from zone %d to %d (gate %d): ended at %s for %s, %.0f m of %.0f m, steepest %.2f"), a, b, bGate, *S(P), *S(To), Walked, Length, MaxStep));
				}
			}
		}
	}
	float Shut = 0.f, Open = 0.f;
	CastleNav::NextWalkPoint(Spot(EZone::Hall), FVector(-48.f, 0.f, GroundZ), false, &Shut);
	CastleNav::NextWalkPoint(Spot(EZone::Hall), FVector(-48.f, 0.f, GroundZ), true, &Open);
	TestTrue(FString::Printf(TEXT("the broken gate is a short cut to the roof terrace (%.0f m, shut %.0f m)"), Open, Shut), Open < 20.f && Shut > 60.f);

	// Flyers: from the North sky into every room below and back out again.
	for (int32 b = int32(EZone::Hall); b < Count; ++b)
	{
		for (const bool bOut : { false, true })
		{
			const FVector Sky(20.f, 5.f, 9.f), Room = Spot(EZone(b)) + FVector(0, 0, 1.f);
			FVector P = bOut ? Room : Sky;
			const FVector To = bOut ? Sky : Room;
			float Flown = 0.f;
			FVector Next;
			while (CastleNav::NextFlyPoint(P, To, Next) && Flown < 300.f)
			{
				P += (Next - P).GetClampedToMaxSize(0.25f);
				Flown += 0.25f;
			}
			if (Flown >= 300.f)
			{
				AddError(FString::Printf(TEXT("flight %s zone %d got stuck at %s"), bOut ? TEXT("out of") : TEXT("into"), b, *S(P)));
			}
		}
	}
	FVector Dummy;
	TestFalse(TEXT("over the courtyard: straight at them as ever"), CastleNav::NextFlyPoint(FVector(60.f, 20.f, 12.f), FVector(PlayerSpawnXY(), GroundZ), Dummy));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleStoreysBuildTest, "AndroidGame2.Castle.StoreysBuild", CastleStoreysLocal::Flags)
bool FCastleStoreysBuildTest::RunTest(const FString& Parameters)
{
	using namespace CastleStoreysLocal;
	using namespace CastleLayout;
	FStoreysWorld T;
	// Every zone has a solid floor with room to stand on it; the rooms have a ceiling, the yard and the roofs open sky.
	for (int32 i = 0; i < int32(EZone::Count); ++i)
	{
		const EZone Z = EZone(i);
		const FVector P = Spot(Z);
		FHitResult Hit;
		const bool bFloor = T.World->LineTraceSingleByObjectType(Hit, T.At(P + FVector(0, 0, 1.5f)), T.At(P - FVector(0, 0, 1.f)), FCollisionObjectQueryParams(ECC_WorldStatic));
		TestTrue(FString::Printf(TEXT("zone %d has a floor at %.1f (%.2f)"), i, P.Z, Hit.ImpactPoint.Z / 100.f), bFloor && FMath::Abs(Hit.ImpactPoint.Z / 100.f - P.Z) < 0.15f);
		TestFalse(FString::Printf(TEXT("zone %d: room to stand"), i), T.World->OverlapBlockingTestByChannel(T.At(P) + FVector(0, 0, 100.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f)));
		const bool bRoof = T.World->LineTraceSingleByObjectType(Hit, T.At(P + FVector(0, 0, 1.5f)), T.At(P + FVector(0, 0, 40.f)), FCollisionObjectQueryParams(ECC_WorldStatic));
		if (CastleNav::IsIndoorsBelow(Z))
		{
			TestTrue(FString::Printf(TEXT("zone %d has a ceiling"), i), bRoof && Hit.ImpactPoint.Z / 100.f < P.Z + StoreyHeight + 0.1f);
		}
		else if (Z == EZone::Yard || CastleNav::IsRoof(Z) || Z == EZone::Court)
		{
			TestFalse(FString::Printf(TEXT("zone %d lies under the open sky"), i), bRoof);
		}
	}
	// Solid waist-high parapets border the ward's roof and the yard's main gate stays shut (no invisible safety wall above the parapets).
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(34.f, 90.f);
	const struct { const TCHAR* Name; FVector From, To; } Edges[] = {
		{ TEXT("roof's South parapet"), FVector(-86.f, 5.f, GroundZ + 0.9f), FVector(-95.f, 5.f, GroundZ + 0.9f) },
		{ TEXT("roof's West parapet"), FVector(-68.f, -24.f, GroundZ + 0.9f), FVector(-68.f, -35.f, GroundZ + 0.9f) },
		{ TEXT("roof's East parapet"), FVector(-48.f, 24.f, GroundZ + 0.9f), FVector(-48.f, 35.f, GroundZ + 0.9f) },
		{ TEXT("main gate"), FVector(-88.f, 0.f, LowZ + 1.2f), FVector(-99.f, 0.f, LowZ + 1.2f) } };
	for (const auto& E : Edges)
	{
		FHitResult Hit;
		TestTrue(E.Name, T.World->SweepSingleByChannel(Hit, T.At(E.From), T.At(E.To), FQuat::Identity, ECC_Pawn, Capsule));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleStoreysAlliesTest, "AndroidGame2.Castle.StoreysAllies", CastleStoreysLocal::Flags)
bool FCastleStoreysAlliesTest::RunTest(const FString& Parameters)
{
	using namespace CastleStoreysLocal;
	using namespace CastleLayout;
	FStoreysWorld T;
	AFPSCharacter* Player = T.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), T.At(FVector(PlayerSpawnXY(), GroundZ + 1.f)), FRotator::ZeroRotator);
	APlayerController* PC = T.World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController(); // (or the body would not move at all)
	PC->Possess(Player);
	AAllyFighter* Fighter = T.World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), T.At(FVector(-14.f, -4.f, GroundZ + 1.f)), FRotator::ZeroRotator);
	Fighter->SetCastleAlly(true, 240.f);
	AAllyGunner* Gunner = T.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), T.At(FVector(-14.f, 4.f, GroundZ + 1.f)), FRotator::ZeroRotator);
	Gunner->SetCastleAlly(true, 240.f);
	// The player goes round the castle; both walk after them, up and down the stairs (no jumping there by magic).
	const struct { const TCHAR* Name; FVector P; } Stops[] = {
		{ TEXT("knights' hall"), FVector(-25.f, 5.f, MidZ) }, { TEXT("cellar"), FVector(-34.f, -4.f, LowZ) }, { TEXT("yard"), FVector(-68.f, 5.f, LowZ) },
		{ TEXT("mid south wing"), FVector(-88.f, 0.f, MidZ) }, { TEXT("roof terrace"), FVector(-88.f, 5.f, GroundZ) }, { TEXT("south rampart"), FVector(-29.5f, 20.f, RampartZ) },
		{ TEXT("great hall"), FVector(-33.f, 2.f, GroundZ) }, { TEXT("east rampart"), FVector(10.f, 28.f, RampartZ) }, { TEXT("courtyard"), FVector(-16.f, 0.f, GroundZ) } };
	for (const auto& Stop : Stops)
	{
		T.Put(Player, Stop.P);
		float FighterAt = -1.f, GunnerAt = -1.f, Jump = 0.f;
		FVector LastG = Gunner->GetActorLocation();
		FString Way;
		for (int32 i = 0; i < 60 * 40 && (FighterAt < 0.f || GunnerAt < 0.f); ++i)
		{
			T.Tick();
			auto Near = [&](const AActor* A) { return FVector::Dist(A->GetActorLocation(), Player->GetActorLocation()) < 900.f && FMath::Abs(T.FeetM(A).Z - T.FeetM(Player).Z) < 1.f; };
			FighterAt = FighterAt < 0.f && Near(Fighter) ? i / 60.f : FighterAt;
			GunnerAt = GunnerAt < 0.f && Near(Gunner) ? i / 60.f : GunnerAt;
			Jump = FMath::Max(Jump, FVector::Dist(LastG, Gunner->GetActorLocation()));
			LastG = Gunner->GetActorLocation();
			if (i % 60 == 0)
			{
				Way += S(T.FeetM(Fighter)) + TEXT("/") + S(T.FeetM(Gunner)) + TEXT(" ");
			}
		}
		AddInfo(FString::Printf(TEXT("%s: fighter after %.1f s, gunner after %.1f s (biggest jump %.0f cm)"), Stop.Name, FighterAt, GunnerAt, Jump));
		TestTrue(FString::Printf(TEXT("fighter came to the %s: %s"), Stop.Name, *Way), FighterAt >= 0.f);
		TestTrue(FString::Printf(TEXT("gunner came to the %s: %s"), Stop.Name, *Way), GunnerAt >= 0.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleStoreysFlyersTest, "AndroidGame2.Castle.StoreysFlyers", CastleStoreysLocal::Flags)
bool FCastleStoreysFlyersTest::RunTest(const FString& Parameters)
{
	using namespace CastleStoreysLocal;
	using namespace CastleLayout;
	FStoreysWorld T;
	AAllyGunner* Prey = T.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), T.At(FVector(-16.f, 0.f, GroundZ + 1.f)), FRotator::ZeroRotator);
	Prey->GetCharacterMovement()->DisableMovement();
	Prey->SetActorTickEnabled(false); // doesn't shoot back
	const struct { const TCHAR* Name; FVector P; } Stops[] = {
		{ TEXT("courtyard"), FVector(-16.f, 0.f, GroundZ) }, { TEXT("great hall"), FVector(-32.8f, 1.2f, GroundZ) }, { TEXT("great hall's corner"), FVector(-38.5f, -13.f, GroundZ) },
		{ TEXT("cloister"), FVector(8.f, 27.5f, GroundZ) }, { TEXT("roof terrace"), FVector(-88.f, 5.f, GroundZ) }, { TEXT("yard"), FVector(-68.f, 5.f, LowZ) },
		{ TEXT("arcade"), FVector(-70.f, 24.f, MidZ) }, { TEXT("knights' hall"), FVector(-22.f, 6.f, MidZ) }, { TEXT("cellar"), FVector(-32.f, -9.f, LowZ) },
		{ TEXT("gallery"), FVector(15.f, -22.f, MidZ) } };
	for (const auto& Stop : Stops)
	{
		for (const bool bBig : { false, true })
		{
			Prey->SetCastleAlly(true, 1.e6f);
			T.Put(Prey, Stop.P);
			// (Wave 1: the big ones don't grab yet.) From over the terrace, as they all come.
			AEnemyCreature* F = T.Flyer(bBig, 1, FVector(45.f, bBig ? 8.f : -8.f, 12.f));
			float HitAt = -1.f;
			FString Way;
			for (int32 i = 0; i < 60 * 45 && HitAt < 0.f; ++i)
			{
				const float Before = Prey->GetHealth();
				T.Tick();
				HitAt = Prey->GetHealth() < Before ? i / 60.f : -1.f;
				if (i % 60 == 0)
				{
					Way += S(T.FeetM(F)) + TEXT(" ");
				}
			}
			AddInfo(FString::Printf(TEXT("%s flyer clawed somebody in the %s after %.1f s"), bBig ? TEXT("big") : TEXT("small"), Stop.Name, HitAt));
			TestTrue(FString::Printf(TEXT("%s flyer reached the %s: %s"), bBig ? TEXT("big") : TEXT("small"), Stop.Name, *Way), HitAt >= 0.f);
			F->Destroy();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleStoreysGiantTest, "AndroidGame2.Castle.StoreysGiant", CastleStoreysLocal::Flags)
bool FCastleStoreysGiantTest::RunTest(const FString& Parameters)
{
	using namespace CastleStoreysLocal;
	using namespace CastleLayout;
	FStoreysWorld T;
	AAllyGunner* Prey = T.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), T.At(FVector(-16.f, 0.f, GroundZ + 1.f)), FRotator::ZeroRotator);
	Prey->SetCastleAlly(true, 1.e6f);
	Prey->GetCharacterMovement()->DisableMovement();
	Prey->SetActorTickEnabled(false); // doesn't shoot back
	T.Castle->SetCastleGateBroken(true);
	// He finds his way to whoever hides on another storey.
	const struct { const TCHAR* Name; FVector From, To; } Runs[] = {
		{ TEXT("gate to courtyard"), FVector(CastleSurvivalRules::GiantBrokenGateSpotXY(), GroundZ), FVector(-16.f, 5.f, GroundZ) },
		{ TEXT("gate to knights' hall"), FVector(CastleSurvivalRules::GiantBrokenGateSpotXY(), GroundZ), FVector(-22.f, 5.f, MidZ) },
		{ TEXT("gate to yard"), FVector(CastleSurvivalRules::GiantBrokenGateSpotXY(), GroundZ), FVector(-68.f, 5.f, LowZ) },
		{ TEXT("cellar to roof terrace"), FVector(CastleSurvivalRules::GiantCellarSpotXY(), LowZ), FVector(-88.f, 0.f, GroundZ) },
		{ TEXT("courtyard to cellar"), FVector(-16.f, 6.f, GroundZ), FVector(-30.f, 0.f, LowZ) } };
	for (int32 r = 0; r < 2 * UE_ARRAY_COUNT(Runs); ++r)
	{
		// The giants, then day 9's boss brute (twice their size, bent low in the rooms).
		const bool bBoss = r >= UE_ARRAY_COUNT(Runs);
		const auto& Run = Runs[r % UE_ARRAY_COUNT(Runs)];
		T.Put(Prey, Run.To);
		AEnemyCreature* G = bBoss ? T.Boss(Run.From) : T.Giant(Run.From);
		TestFalse(FString::Printf(TEXT("%s: he starts in a free spot"), Run.Name), T.World->OverlapBlockingTestByChannel(G->GetActorLocation(), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(G->GetCapsuleComponent()->GetScaledCapsuleRadius(), G->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FCollisionQueryParams(NAME_None, false, G)));
		float HitAt = -1.f;
		FString Way;
		for (int32 i = 0; i < 60 * 60 && HitAt < 0.f; ++i)
		{
			const float Before = Prey->GetHealth();
			T.Tick();
			HitAt = Prey->GetHealth() < Before ? i / 60.f : -1.f;
			if (i % 60 == 0)
			{
				Way += S(T.FeetM(G)) + TEXT(" ");
			}
		}
		AddInfo(FString::Printf(TEXT("%s, %s: %.1f s"), bBoss ? TEXT("boss brute") : TEXT("giant"), Run.Name, HitAt));
		TestTrue(FString::Printf(TEXT("%s, %s: %s"), bBoss ? TEXT("boss brute") : TEXT("giant"), Run.Name, *Way), HitAt >= 0.f);
		G->Destroy();
	}
	// Day 9: three of them, one after the other. None gets stuck on the others in the gateway or on the stairs.
	for (const int32 r : { 0, 1, 3 })
	{
		T.Put(Prey, Runs[r].To);
		TArray<AEnemyCreature*> All;
		TArray<float> ThereAt;
		const int32 Gap = FMath::RoundToInt(CastleSurvivalRules::GiantGapSeconds * 60.f);
		for (int32 i = 0; i < 60 * 60 && (ThereAt.Num() < 3 || ThereAt.Contains(-1.f)); ++i)
		{
			if (All.Num() < 3 && i % Gap == 0)
			{
				if (All.Num() > 0)
				{
					TestTrue(FString::Printf(TEXT("three giants, %s: the spot is free for the next one"), Runs[r].Name), FVector::Dist(T.FeetM(All.Last()), Runs[r].From) > 2.5f);
				}
				All.Add(T.Giant(Runs[r].From));
				ThereAt.Add(-1.f);
			}
			T.Tick();
			for (int32 g = 0; g < All.Num(); ++g)
			{
				if (ThereAt[g] < 0.f && FVector::Dist(T.FeetM(All[g]), Runs[r].To) < 7.f)
				{
					ThereAt[g] = i / 60.f;
				}
			}
		}
		for (int32 g = 0; g < All.Num(); ++g)
		{
			TestTrue(FString::Printf(TEXT("three giants, %s: number %d is there after %.1f s, now at %s"), Runs[r].Name, g + 1, ThereAt[g], *S(T.FeetM(All[g]))), ThereAt[g] >= 0.f);
			AddInfo(FString::Printf(TEXT("three giants, %s: number %d there at %.1f s"), Runs[r].Name, g + 1, ThereAt[g]));
			All[g]->Destroy();
		}
	}
	// Beating on the gate, he turns on somebody who comes out to him on the roof terrace, then goes back to it.
	T.Castle->SetCastleGateBroken(false);
	T.Put(Prey, FVector(-60.f, 23.5f, MidZ));
	AEnemyCreature* G = T.Giant(FVector(CastleSurvivalRules::GiantGateSpotXY(), GroundZ));
	const FVector Gate = G->GetActorLocation();
	G->HoldAtGate(FVector::ForwardVector, Gate);
	T.Tick(120);
	TestTrue(TEXT("held at the gate"), G->IsHeldAtGate());
	T.Put(Prey, FVector(-48.f, 18.f, GroundZ));
	float HitAt = -1.f;
	for (int32 i = 0; i < 60 * 15 && HitAt < 0.f; ++i)
	{
		const float Before = Prey->GetHealth();
		T.Tick();
		HitAt = Prey->GetHealth() < Before ? i / 60.f : -1.f;
	}
	TestTrue(FString::Printf(TEXT("he goes for somebody out there (%.1f s, now at %s)"), HitAt, *S(T.FeetM(G))), HitAt >= 0.f && !G->IsHeldAtGate());
	T.Put(Prey, FVector(-16.f, 5.f, GroundZ));
	float BackAt = -1.f;
	for (int32 i = 0; i < 60 * 20 && BackAt < 0.f; ++i)
	{
		T.Tick();
		BackAt = FVector::Dist2D(G->GetActorLocation(), Gate) < 90.f ? i / 60.f : -1.f;
	}
	TestTrue(FString::Printf(TEXT("and back to the gate (%.1f s, now at %s)"), BackAt, *S(T.FeetM(G))), BackAt >= 0.f && G->IsHeldAtGate());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleFallTest, "AndroidGame2.Castle.ThrownOffFallsFar", CastleStoreysLocal::Flags)
bool FCastleFallTest::RunTest(const FString& Parameters)
{
	using namespace CastleStoreysLocal;
	using namespace CastleLayout;
	FStoreysWorld T;
	AFPSCharacter* Player = T.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), T.At(FVector(PlayerSpawnXY(), GroundZ + 1.f)), FRotator::ZeroRotator);
	APlayerController* PC = T.World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController(); // (or the body would not move at all)
	PC->Possess(Player);
	TGuardValue<bool> NoAutoFire(FGameSettings::Get().bAutoFire, false); // (the player would shoot it down)
	// From all over the castle, and out of the closed yard: it is always the whole way down to the valley.
	const FVector Stands[] = { FVector(PlayerSpawnXY(), GroundZ), FVector(29.f, 0.f, TerraceZ), FVector(-89.f, 0.f, GroundZ), FVector(-66.f, 3.f, LowZ) };
	for (const FVector& Stand : Stands)
	{
		Player->Revive(FTransform(T.At(Stand + FVector(0, 0, 1.f))));
		T.Put(Player, Stand);
		T.Tick(5);
		AEnemyCreature* F = T.Flyer(true, 6, Stand + FVector(-4.f, 0.f, 4.f));
		float TopZ = -1000.f, GrabbedAt = -1.f, DeadAt = -1.f, ThrownAt = -1.f, LowZSeen = 1000.f;
		FString Way;
		for (int32 i = 0; i < 60 * 40 && DeadAt < 0.f; ++i)
		{
			T.Tick();
			const bool bHeld = Player->ActorHasTag(AEnemyCreature::GrabbedTag());
			const float Now = i / 60.f, Z = T.FeetM(Player).Z;
			GrabbedAt = GrabbedAt < 0.f && bHeld ? Now : GrabbedAt;
			ThrownAt = GrabbedAt >= 0.f && ThrownAt < 0.f && !bHeld ? Now : ThrownAt;
			TopZ = GrabbedAt >= 0.f ? FMath::Max(TopZ, Z) : TopZ;
			LowZSeen = FMath::Min(LowZSeen, Z);
			DeadAt = Player->IsDead() ? Now : -1.f;
			if (ThrownAt >= 0.f && i % 30 == 0)
			{
				Way += S(T.FeetM(Player)) + TEXT(" ");
			}
		}
		const FString What = FString::Printf(TEXT("from %s: grabbed %.1f s, thrown %.1f s, dead %.1f s, fell from %.0f m to %.0f m: %s"), *S(Stand), GrabbedAt, ThrownAt, DeadAt, TopZ, LowZSeen, *Way);
		AddInfo(What);
		TestTrue(What, GrabbedAt >= 0.f && ThrownAt > GrabbedAt && DeadAt > ThrownAt + 1.5f && TopZ - LowZSeen > 50.f);
		F->Destroy();
	}
	return true;
}

/** No two surfaces of different materials in the same plane, where one can see them: they flicker through each other. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleNoFlickerTest, "AndroidGame2.Castle.NoFlickeringSurfaces", CastleStoreysLocal::Flags)
bool FCastleNoFlickerTest::RunTest(const FString&)
{
	CastleStoreysLocal::FStoreysWorld W;
	struct FFace
	{
		FVector P, U, V, N; // P + a U + b V, a and b 0..1 (a triangle: a + b <= 1)
		FString Mat;
		bool bTriangle;
		int32 Piece; // which box / model it belongs to
		bool Has(const FVector& Q) const
		{
			const FVector D = Q - P;
			const double UU = U | U, VV = V | V, UV = U | V, DU = D | U, DV = D | V, Det = UU * VV - UV * UV;
			const double A = (DU * VV - DV * UV) / Det, B = (DV * UU - DU * UV) / Det;
			return A > 0.0 && B > 0.0 && (bTriangle ? A + B < 1.0 : A < 1.0 && B < 1.0);
		}
	};
	TArray<FFace> Faces;
	TArray<FTransform> Boxes;
	int32 Piece = 0;
	const FVector O = W.Castle->GetActorLocation();
	// Columns, arches, battlements, banners...: triangle by triangle.
	int32 ModelFaces = 0;
	auto AddModel = [&](const UStaticMeshComponent* C, const FTransform& T)
	{
		const FStaticMeshRenderData* Data = C->GetStaticMesh()->GetRenderData();
		if (!Data || Data->LODResources.IsEmpty())
		{
			return;
		}
		const FStaticMeshLODResources& Lod = Data->LODResources[0];
		const FIndexArrayView Index = Lod.IndexBuffer.GetArrayView();
		const FPositionVertexBuffer& Pos = Lod.VertexBuffers.PositionVertexBuffer;
		for (const FStaticMeshSection& Sec : Lod.Sections)
		{
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				FVector P[3];
				for (int32 k = 0; k < 3; ++k)
				{
					P[k] = T.TransformPosition(FVector(Pos.VertexPosition(Index[Sec.FirstIndex + t * 3 + k])));
				}
				FVector N = FVector::CrossProduct(P[2] - P[0], P[1] - P[0]).GetSafeNormal();
				const FVector Lit = T.TransformVectorNoScale(FVector(Lod.VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(Index[Sec.FirstIndex + t * 3])));
				N *= (N | Lit) < 0.0 ? -1.0 : 1.0; // out of the model
				++ModelFaces;
				if (!N.IsZero())
				{
					Faces.Add({ P[0], P[1] - P[0], P[2] - P[0], N, GetNameSafe(C->GetMaterial(Sec.MaterialIndex)), true, Piece });
				}
			}
		}
	};
	TArray<UStaticMeshComponent*> Singles;
	W.Castle->GetComponents(Singles);
	for (const UStaticMeshComponent* C : Singles)
	{
		if (C->GetStaticMesh() && C->IsVisible() && !C->IsA<UInstancedStaticMeshComponent>())
		{
			++Piece;
			AddModel(C, C->GetComponentTransform());
		}
	}
	// The same picture laid on by position in the world looks the same on both: only these are wrapped round their mesh.
	auto Wrapped = [](const FString& M) { return M == TEXT("MI_CastleTower") || M.Contains(TEXT("Cone")) || M.Contains(TEXT("Banner")); };
	constexpr double Apart = 0.9; // cm; closer than this flickers from afar
	TArray<UInstancedStaticMeshComponent*> Batches;
	W.Castle->GetComponents(Batches);
	for (const UInstancedStaticMeshComponent* B : Batches)
	{
		if (!B->GetStaticMesh() || B->IsA<UHierarchicalInstancedStaticMeshComponent>()) // (plants and boulders)
		{
			continue;
		}
		const bool bCube = B->GetStaticMesh()->GetName() == TEXT("Cube");
		for (int32 i = 0; i < B->GetInstanceCount(); ++i)
		{
			FTransform T;
			B->GetInstanceTransform(i, T, true);
			++Piece;
			if (!bCube)
			{
				AddModel(B, T);
				continue;
			}
			Boxes.Add(T);
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				for (const double S : { -50.0, 50.0 })
				{
					FVector C = FVector::ZeroVector, U = C, V = C, N = C;
					C[Axis] = S;
					N[Axis] = FMath::Sign(S);
					U[(Axis + 1) % 3] = 100.0;
					V[(Axis + 2) % 3] = 100.0;
					Faces.Add({ T.TransformPosition(C - (U + V) * 0.5), T.TransformVector(U), T.TransformVector(V), T.TransformVectorNoScale(N), GetNameSafe(B->GetMaterial(0)), false, Piece });
				}
			}
		}
	}
	TestTrue(TEXT("The castle's boxes were found"), Boxes.Num() > 500);
	AddInfo(FString::Printf(TEXT("%d boxes, %d model triangles"), Boxes.Num(), ModelFaces));
	TestTrue(TEXT("The models' triangles were found"), ModelFaces > 5000);
	TArray<UProceduralMeshComponent*> Meshes;
	W.Castle->GetComponents(Meshes);
	for (UProceduralMeshComponent* M : Meshes)
	{
		++Piece;
		for (int32 s = 0; s < M->GetNumSections(); ++s)
		{
			const FProcMeshSection* Sec = M->GetProcMeshSection(s);
			const FString Mat = GetNameSafe(M->GetMaterial(s));
			if (Mat.StartsWith(TEXT("M_Terrain")) || Mat.StartsWith(TEXT("M_Water")))
			{
				continue;
			}
			for (int32 i = 0; i + 2 < Sec->ProcIndexBuffer.Num(); i += 3)
			{
				const FProcMeshVertex& A = Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[i]];
				const FTransform& T = M->GetComponentTransform();
				const FVector P = T.TransformPosition(A.Position);
				Faces.Add({ P, T.TransformPosition(Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[i + 1]].Position) - P,
					T.TransformPosition(Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[i + 2]].Position) - P, A.Normal, Mat, true, Piece });
			}
		}
	}
	// Faces by plane (1 cm steps; each also looks into the next one).
	auto Key = [&](const FFace& F, int32 Off) { return FIntVector4(FMath::RoundToInt(F.N.X * 200), FMath::RoundToInt(F.N.Y * 200), FMath::RoundToInt(F.N.Z * 200), FMath::FloorToInt32(((F.P - O) | F.N) / 1.0) + Off); };
	TMap<FIntVector4, TArray<int32>> Planes;
	for (int32 i = 0; i < Faces.Num(); ++i)
	{
		Planes.FindOrAdd(Key(Faces[i], 0)).Add(i);
	}
	int32 Bad = 0;
	for (int32 i = 0; i < Faces.Num(); ++i)
	{
		const FFace& A = Faces[i];
		for (const int32 Off : { -1, 0, 1 })
		{
			const TArray<int32>* Near = Planes.Find(Key(A, Off));
			for (const int32 j : Near ? *Near : TArray<int32>())
			{
				const FFace& B = Faces[j];
				if (A.Piece == B.Piece || (A.Mat == B.Mat && !Wrapped(A.Mat)) || (A.N | B.N) < 0.9999 || FMath::Abs((B.P - A.P) | A.N) > Apart)
				{
					continue;
				}
				// The part of A that B covers too, and that isn't inside a box.
				const int32 NU = FMath::Clamp(FMath::CeilToInt32(A.U.Size() / 8.0), 3, 400), NV = FMath::Clamp(FMath::CeilToInt32(A.V.Size() / 8.0), 3, 400);
				int32 Seen = 0;
				FBox Where(ForceInit);
				for (int32 u = 0; u < NU; ++u)
				{
					for (int32 v = 0; v < NV; ++v)
					{
						const double FU = (u + 0.5) / NU, FV = (v + 0.5) / NV;
						const FVector Q = A.P + A.U * FU + A.V * FV;
						if ((A.bTriangle && FU + FV >= 1.0) || !B.Has(Q))
						{
							continue;
						}
						const FVector Out = Q + A.N * 1.0;
						if (!Boxes.ContainsByPredicate([&](const FTransform& T) { const FVector L = T.InverseTransformPosition(Out); return L.GetAbsMax() < 50.0; }))
						{
							++Seen;
							Where += (Q - O) / 100.0;
						}
					}
				}
				if (Seen > 0 && (A.Mat < B.Mat || (A.Mat == B.Mat && i < j)))
				{
					++Bad;
					AddError(FString::Printf(TEXT("%s / %s facing (%.1f %.1f %.1f), %d spots, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f"), *A.Mat, *B.Mat, A.N.X, A.N.Y, A.N.Z, Seen,
						Where.Min.X, Where.Max.X, Where.Min.Y, Where.Max.Y, Where.Min.Z, Where.Max.Z));
				}
			}
		}
	}
	TestEqual(TEXT("Flickering pairs"), Bad, 0);
	return true;
}

/** Castle Defence's garden beds (courtyard + lower yard) use T_CastleGrass with black vertex colour so M_Terrain shows pure grass, not gravel/dirt. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleGardenBedGrassTest, "AndroidGame2.Castle.GardenBedGrass", CastleStoreysLocal::Flags)
bool FCastleGardenBedGrassTest::RunTest(const FString&)
{
	CastleStoreysLocal::FStoreysWorld W;
	TArray<UProceduralMeshComponent*> Meshes;
	W.Castle->GetComponents(Meshes);
	int32 GrassBeds = 0;
	for (UProceduralMeshComponent* M : Meshes)
	{
		if (M->GetNumSections() != 1)
		{
			continue;
		}
		const FProcMeshSection* Sec = M->GetProcMeshSection(0);
		if (!Sec || Sec->ProcVertexBuffer.Num() != 4)
		{
			continue;
		}
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0));
		if (!MID || MID->GetName() != TEXT("M_Terrain_Shadowed"))
		{
			continue;
		}
		UTexture* GrassTex = nullptr;
		TestTrue(TEXT("M_Terrain_Shadowed has Grass parameter"), MID->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Grass")), GrassTex));
		TestEqual(TEXT("Castle Grass parameter is T_CastleGrass"), GetNameSafe(GrassTex), FString(TEXT("T_CastleGrass")));
		for (const FProcMeshVertex& V : Sec->ProcVertexBuffer)
		{
			TestEqual(TEXT("Grass slab vertex R is 0"), int32(V.Color.R), 0);
			TestEqual(TEXT("Grass slab vertex G is 0"), int32(V.Color.G), 0);
			TestEqual(TEXT("Grass slab vertex B is 0"), int32(V.Color.B), 0);
		}
		++GrassBeds;
	}
	TestEqual(TEXT("All 6 garden beds (4 courtyard + 2 lower yard) have grass slabs"), GrassBeds,
		CastleLayout::GardenBeds().Num() + CastleLayout::YardBeds().Num());
	return true;
}

#endif
