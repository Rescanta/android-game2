#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Enemy/EnemyBrains.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

namespace GiantShakeTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Height of a bone above the model's root at this time of the clip. */
	double BoneHeight(const UAnimSequence& Clip, FName Bone, double Time)
	{
		const FReferenceSkeleton& Ref = Clip.GetSkeleton()->GetReferenceSkeleton();
		FTransform All = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			FTransform T;
			Clip.GetBoneTransform(T, FSkeletonPoseBoneIndex(i), FAnimExtractContext(Time), false);
			All = All * T;
		}
		return All.GetLocation().Z;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantShakeRulesTest, "AndroidGame2.Enemy.GiantShakeRules", GiantShakeTestsLocal::Flags)
bool FGiantShakeRulesTest::RunTest(const FString& Parameters)
{
	using namespace GiantShake;
	TestTrue(TEXT("A step: a little, near him"), Step(5.f, 6.f) > 0.1f && Step(5.f, 8.f) < 0.25f);
	TestTrue(TEXT("The club far more"), Strike(5.f, 6.f) > 3.f * Step(5.f, 6.f));
	TestTrue(TEXT("Less further away"), Step(20.f, 6.f) < Step(5.f, 6.f) && Strike(25.f, 6.f) < Strike(10.f, 6.f));
	TestTrue(TEXT("Nothing far away"), Step(StepWithinMetres, 8.f) == 0.f && Strike(StrikeWithinMetres, 8.f) == 0.f);
	TestTrue(TEXT("The bigger the more"), Step(5.f, 8.f) > Step(5.f, 4.f));
	// The steps are felt when his feet really come down in the run clips.
	for (const TCHAR* Name : { TEXT("Titan"), TEXT("BowGiant") })
	{
		const UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Models/%s/A_%s_Run.A_%s_Run"), Name, Name, Name));
		if (!TestNotNull(Name, Clip))
		{
			continue;
		}
		const double Length = Clip->GetPlayLength();
		auto Height = [&](const TCHAR* Foot, float Share) { return GiantShakeTestsLocal::BoneHeight(*Clip, Foot, Length * FMath::Frac(Share)); };
		double Top = 0.0;
		for (float Share = 0.f; Share < 1.f; Share += 0.05f)
		{
			Top = FMath::Max(Top, Height(TEXT("LeftFoot"), Share));
		}
		for (const TCHAR* Foot : { TEXT("LeftFoot"), TEXT("RightFoot") })
		{
			const float Down = FirstFootDown + (Foot[0] == TEXT('L') ? 0.f : 0.5f);
			TestTrue(FString::Printf(TEXT("%s: %s has just come down"), Name, Foot), Height(Foot, Down) < 0.3 * Top && Height(Foot, Down + 0.15f) < 0.3 * Top && Height(Foot, Down - 0.15f) > 0.35 * Top);
		}
		TestEqual(TEXT("Two steps in a clip"), FeetDown(float(Length) * 3.1f, float(Length)) - FeetDown(float(Length) * 0.1f, float(Length)), 6);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantShakeTest, "AndroidGame2.Enemy.GiantShake", GiantShakeTestsLocal::Flags)
bool FGiantShakeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
	Ctx.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform());
	PC->Possess(Player);
	const FVector Ahead = -Lake->GetPlayerSpawnTransform().GetRotation().GetForwardVector();
	const FVector2D XY(Player->GetActorLocation() + Ahead * 2600.f);
	const FTransform T((-Ahead).Rotation(), FVector(XY, Lake->GetGroundZ(XY) + 320.f));
	AEnemyCreature* Giant = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Giant->SetKind(EEnemyKind::Giant, 6.f);
	Giant->FinishSpawning(T);
	float Running = 0.f, Clubbed = 0.f;
	for (int32 i = 0; i < 30 * 12 && Clubbed < 0.4f; ++i)
	{
		World->Tick(LEVELTICK_All, 1.f / 30.f);
		++GFrameCounter;
		const float Now = Player->GetViewShake().Strength;
		(Now < 0.3f ? Running : Clubbed) = FMath::Max(Now < 0.3f ? Running : Clubbed, Now);
	}
	TestTrue(FString::Printf(TEXT("A little as he runs up (%.2f)"), Running), Running > 0.08f);
	TestTrue(FString::Printf(TEXT("Much more as his club lands (%.2f)"), Clubbed), Clubbed > 0.4f);
	return true;
}

#endif
