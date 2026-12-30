#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/HandGrip.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace HandGripTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FTestWorld
	{
		UWorld* World = nullptr;
		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HandGripTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	/** The model a character is shown with, posed now. */
	USkeletalMeshComponent* Pose(ACharacter* Who)
	{
		USkeletalMeshComponent* Model = nullptr;
		for (TInlineComponentArray<USkeletalMeshComponent*> All(Who); USkeletalMeshComponent* C : All)
		{
			Model = C->GetSkeletalMeshAsset() ? C : Model;
		}
		if (Model)
		{
			Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Model->bEnableUpdateRateOptimizations = false;
			for (int32 i = 0; i < 3; ++i) // (the string follows last frame's fingers)
			{
				Who->Tick(0.016f);
				Model->TickAnimation(0.016f, false);
				Model->RefreshBoneTransforms();
				Model->UpdateComponentToWorld();
			}
		}
		return Model;
	}

	constexpr float SpareHalf = 100.f; // half a spear's length

	/** What is measured of one pose (cm at the size of a man, degrees). */
	struct FMeasured
	{
		float Aim = 0.f;    // how far the weapon points from where it should
		float Other = 0.f;  // how far the second hand is from its place on the weapon
		float Askew = 0.f;  // how the handle lies in the second fist
		float String = 100.f; // bows: the gap between the string and the forearm that holds the bow
		float Wrist = 0.f, OtherWrist = 0.f; // how far the hands are bent from their forearms
		float Spare = 100.f;  // the gap between the spare spear on the back and the arms, hands and the spear in the hand
		bool bThroughHead = false; // that spear runs through the head
	};

	bool Measure(ACharacter* Who, USkeletalMeshComponent* Model, FMeasured& Out)
	{
		const UCreatureAnimInstance* Anim = Model ? Cast<UCreatureAnimInstance>(Model->GetAnimInstance()) : nullptr;
		if (!Anim || !Anim->Holds[0].IsActive())
		{
			return false;
		}
		const FWeaponHold& H = Anim->Holds[0];
		const FReferenceSkeleton& Ref = Model->GetSkeletalMeshAsset()->GetRefSkeleton();
		auto Bone = [&](int32 Index) { return Model->GetSocketTransform(Ref.GetBoneName(Index)); };
		const float Man = 180.f / FMath::Max(Model->Bounds.BoxExtent.Z * 2.f, 1.f);
		const FTransform Weapon = H.Main->Canted(H.CantDeg) * Bone(H.Main->Fist.Hand);
		const FVector Shaft = H.Main->Handle.Thumb.GetSafeNormal();
		if (FMath::Max(H.Turn, H.Reach) > 0.99f && H.Follow == 0.f)
		{
			const FQuat Want = Model->GetComponentQuat() * H.ActorToMesh * H.Aim;
			Out.Aim = H.bFreeRoll ? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Weapon.TransformVectorNoScale(Shaft), Want.RotateVector(Shaft)), -1.f, 1.f)))
				: FMath::RadiansToDegrees(Want.AngularDistance(Weapon.GetRotation()));
		}
		if (H.Other && H.OtherReach > 0.99f)
		{
			const FTransform Hand = Bone(H.Other->Fist.Hand);
			const FVector Fist = Hand.TransformPosition(H.Other->Fist.Grip);
			const float Slide = FMath::Clamp(static_cast<float>(FVector::DotProduct(Weapon.InverseTransformPosition(Fist) - H.Other->Handle.At, H.SlideAxis)), H.SlideMin, H.SlideMax);
			Out.Other = FVector::Dist(Fist, Weapon.TransformPosition(H.Other->Handle.At + H.SlideAxis * Slide)) * Man;
			if (!H.bOtherKeepsTurn)
			{
				Out.Askew = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Hand.TransformVectorNoScale(H.Other->Fist.Thumb), Weapon.TransformVectorNoScale(H.Other->Handle.Thumb.GetSafeNormal())), -1.f, 1.f)));
			}
		}
		if (H.bOtherKeepsTurn && H.OtherReach == 0.f)
		{
			// (a carried bow: the undrawn string runs along X, 18 behind the grip)
			FVector A, B;
			FMath::SegmentDistToSegment(Weapon.TransformPosition(FVector(-50.f, 0.f, 18.f)), Weapon.TransformPosition(FVector(50.f, 0.f, 18.f)),
				Bone(H.Main->Fist.ForeArm).GetLocation(), Bone(H.Main->Fist.Hand).GetLocation(), A, B);
			Out.String = FVector::Dist(A, B) * Man;
		}
		auto Kink = [&](const FFist& F)
		{
			const FTransform Hand = Bone(F.Hand);
			return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct((Hand.GetLocation() - Bone(F.ForeArm).GetLocation()).GetSafeNormal(), Hand.TransformVectorNoScale(F.Along)), -1.f, 1.f)));
		};
		Out.Wrist = Kink(H.Main->Fist);
		Out.OtherWrist = H.Other && H.OtherReach > 0.99f ? Kink(H.Other->Fist) : 0.f;
		for (TInlineComponentArray<USceneComponent*> All(Who); USceneComponent* C : All)
		{
			if (C->GetAttachParent() == Model && C->GetAttachSocketName() == TEXT("Spine2"))
			{
				const FTransform S = C->GetComponentTransform();
				const FVector End0 = S.TransformPosition(FVector(0.f, 0.f, -SpareHalf)), End1 = S.TransformPosition(FVector(0.f, 0.f, SpareHalf));
				auto Gap = [&](const FVector& P, const FVector& Q)
				{
					FVector A, B;
					FMath::SegmentDistToSegment(End0, End1, P, Q, A, B);
					Out.Spare = FMath::Min(Out.Spare, static_cast<float>(FVector::Dist(A, B)) * Man);
				};
				for (const TCHAR* Side : { TEXT("Left"), TEXT("Right") })
				{
					const FVector Wrist = Model->GetSocketLocation(*FString::Printf(TEXT("%sHand"), Side));
					Gap(Model->GetSocketLocation(*FString::Printf(TEXT("%sForeArm"), Side)), Wrist);
					Gap(Wrist, Model->GetSocketLocation(*FString::Printf(TEXT("%sHandMiddle3"), Side)));
				}
				if (const FCreatureHead* Head = FCreatureHead::Find(TEXT("Swampling")); Head && Ref.FindBoneIndex(Head->Bone) != INDEX_NONE)
				{
					// Seen from the head as it was modelled.
					FTransform Bind = FTransform::Identity;
					for (int32 i = Ref.FindBoneIndex(Head->Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
					{
						Bind = Bind * Ref.GetRefBonePose()[i];
					}
					const FTransform Now = Model->GetSocketTransform(Head->Bone);
					Out.bThroughHead = Head->IsCrossedBy(Bind.TransformPosition(Now.InverseTransformPosition(End0)), Bind.TransformPosition(Now.InverseTransformPosition(End1)));
				}
				Gap(Weapon.TransformPosition(FVector(0.f, 0.f, -SpareHalf)), Weapon.TransformPosition(FVector(0.f, 0.f, SpareHalf)));
			}
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandGripGeometryTest, "AndroidGame2.Weapons.HandGripGeometry", HandGripTestsLocal::Flags)
bool FHandGripGeometryTest::RunTest(const FString& Parameters)
{
	// A joint bends by how thick the handle is: thin = closed tighter.
	TestTrue(TEXT("A finger closes tighter round a thin handle"), FFist::JointBendDeg(3.f, 1.f) > FFist::JointBendDeg(3.f, 4.f));
	TestNearlyEqual(TEXT("Square round a handle as thick as the finger bone is long"), FFist::JointBendDeg(2.f, 2.f), 90.f, 0.1f);

	// The elbow: both bones keep their length, bent the way asked for; a hand out of reach stops at arm's length.
	FVector Wrist(40.f, 0.f, 0.f);
	const FVector Elbow = FWeaponHold::SolveElbow(FVector::ZeroVector, Wrist, 30.f, 25.f, FVector(0.f, 0.f, -1.f));
	TestNearlyEqual(TEXT("Upper arm's length"), static_cast<float>(Elbow.Size()), 30.f, 0.01f);
	TestNearlyEqual(TEXT("Forearm's length"), static_cast<float>(FVector::Dist(Elbow, Wrist)), 25.f, 0.01f);
	TestTrue(TEXT("Elbow down"), Elbow.Z < -5.f && FMath::Abs(Elbow.Y) < 0.01f);
	Wrist = FVector(200.f, 0.f, 0.f);
	FWeaponHold::SolveElbow(FVector::ZeroVector, Wrist, 30.f, 25.f, FVector(0.f, 0.f, -1.f));
	TestTrue(TEXT("Out of reach: at arm's length"), Wrist.X > 50.f && Wrist.X <= 55.f);

	// Every model's fists: the handle in the palm, the fingers round it, on the right side of the hand.
	for (const TCHAR* Name : { TEXT("Swampling"), TEXT("Grimwing"), TEXT("Titan"), TEXT("BowGiant"), TEXT("Shadow"), TEXT("Gunner") })
	{
		const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Models/%s/SK_%s.SK_%s"), Name, Name, Name));
		TestNotNull(Name, Mesh);
		if (!Mesh)
		{
			continue;
		}
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		for (const bool bLeft : { false, true })
		{
			const FString Which = FString::Printf(TEXT("%s, %s hand"), Name, bLeft ? TEXT("left") : TEXT("right"));
			const FFist Thin = FFist::Measure(Ref, bLeft, 0.f);
			TestTrue(Which + TEXT(": bones found"), Thin.IsValid() && Thin.Fingers.Num() >= 6);
			if (!Thin.IsValid())
			{
				continue;
			}
			// The bones' own unit: the palm is ~9 cm of a man's hand.
			float HandScale = 1.f;
			for (int32 i = Thin.Hand; i != INDEX_NONE; i = Ref.GetParentIndex(i))
			{
				HandScale *= Ref.GetRefBonePose()[i].GetScale3D().X;
			}
			const float R = 0.2f * Thin.PalmLen;
			const FFist F = FFist::Measure(Ref, bLeft, R * HandScale);
			TestTrue(Which + TEXT(": the handle lies before the knuckles, off the palm"), FVector::DotProduct(F.Grip, F.Along) > 0.6f * F.PalmLen
				&& FVector::DotProduct(F.Grip, F.Along) < F.PalmLen && FVector::DotProduct(F.Grip, F.Palm) > R);
			for (const TCHAR* Finger : { TEXT("Index"), TEXT("Middle") })
			{
				// The closed finger, joint by joint: near the handle all the way, never inside it, and round it.
				FTransform Joint = FTransform::Identity;
				float Nearest = 1.e9f, Furthest = 0.f, Before = 0.f, Swept = 0.f;
				int32 Count = 0;
				for (int32 J = 1; J <= 3; ++J)
				{
					const FFist::FFinger* Closed = F.Fingers.FindByPredicate([&](const FFist::FFinger& G) { return Ref.GetBoneName(G.Bone).ToString().EndsWith(FString::Printf(TEXT("Hand%s%d"), Finger, J)); });
					if (!Closed)
					{
						break;
					}
					Joint = FTransform(Closed->Closed, Ref.GetRefBonePose()[Closed->Bone].GetTranslation(), Ref.GetRefBonePose()[Closed->Bone].GetScale3D()) * Joint;
					FVector Off = Joint.GetLocation() - F.Grip;
					Off -= F.Thumb * FVector::DotProduct(Off, F.Thumb);
					Nearest = FMath::Min(Nearest, static_cast<float>(Off.Size()));
					Furthest = FMath::Max(Furthest, static_cast<float>(Off.Size()));
					const float Angle = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Off, F.Palm), FVector::DotProduct(Off, F.Along)));
					Swept += J == 1 ? 0.f : FRotator::NormalizeAxis(Angle - Before);
					Before = Angle;
					++Count;
				}
				if (Count == 3)
				{
					TestTrue(FString::Printf(TEXT("%s, %s finger: round the handle (%.2f .. %.2f palms from its axis, radius 0.2)"), *Which, Finger, Nearest / F.PalmLen, Furthest / F.PalmLen),
						Nearest > 0.85f * R && Furthest < 0.75f * F.PalmLen);
					TestTrue(FString::Printf(TEXT("%s, %s finger: goes round it (%.0f deg from its first to its last joint)"), *Which, Finger, Swept), Swept > 60.f);
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandsOnWeaponsTest, "AndroidGame2.Weapons.HandsOnWeapons", HandGripTestsLocal::Flags)
bool FHandsOnWeaponsTest::RunTest(const FString& Parameters)
{
	using namespace HandGripTestsLocal;
	using EBrute = FCreatureBrain::EState;
	using EArcher = FArcherBrain::EState;
	using EGiant = FGiantBrain::EState;
	using EBow = FBowGiantBrain::EState;
	FTestWorld W;
	const bool bPrint = FParse::Param(FCommandLine::Get(), TEXT("gripnumbers"));
	/** bBoth: the second hand must be on it. MaxAim: how far (degrees) it may point from where it should. */
	auto Check = [&](const FString& Name, ACharacter* Who, bool bBoth, float MaxAim = 8.f)
	{
		USkeletalMeshComponent* Model = Pose(Who);
		FMeasured M;
		const bool bHolds = Measure(Who, Model, M);
		TestTrue(Name + TEXT(": holds its weapon"), bHolds);
		if (!bHolds)
		{
			return;
		}
		const FWeaponHold& H = CastChecked<UCreatureAnimInstance>(Model->GetAnimInstance())->Holds[0];
		if (bPrint)
		{
			UE_LOG(LogTemp, Display, TEXT("GRIP %-24s aim %5.1f  other hand %5.1f cm, askew %5.1f  string %5.1f  wrists %3.0f %3.0f  spare %5.1f head %d"), *Name, M.Aim, M.Other, M.Askew, M.String, M.Wrist, M.OtherWrist, M.Spare, M.bThroughHead);
		}
		TestTrue(Name + TEXT(": its fist is closed"), H.MainFist > 0.99f);
		TestTrue(FString::Printf(TEXT("%s: the weapon points where it should (%.1f deg off)"), *Name, M.Aim), M.Aim <= MaxAim);
		TestTrue(FString::Printf(TEXT("%s: the spare spear on its back is clear of the arms (%.1f cm)"), *Name, M.Spare), M.Spare > 4.f);
		if (Name.StartsWith(TEXT("spear")))
		{
			TestFalse(Name + TEXT(": the spare spear runs through its head"), M.bThroughHead);
		}
		if (bBoth)
		{
			TestTrue(Name + TEXT(": the second hand is on it too"), H.Other.IsValid() && H.OtherReach > 0.99f && H.OtherFist > 0.99f);
			TestTrue(FString::Printf(TEXT("%s: ...round its handle (%.1f cm off)"), *Name, M.Other), M.Other <= 3.f);
			TestTrue(FString::Printf(TEXT("%s: ...which lies across its palm (%.0f deg askew)"), *Name, M.Askew), M.Askew <= 30.f);
		}
		TestTrue(FString::Printf(TEXT("%s: the bow string runs beside the arm (%.1f cm)"), *Name, M.String), M.String >= 5.5f);
		Who->Destroy();
	};
	enum class EWho { Spear, Archer, Giant, BowGiant, AxeBrute };
	const struct { const TCHAR* Name; EWho Who; uint8 State; float Progress, Speed; bool bBoth; } Creatures[] = {
		{ TEXT("spear, standing"), EWho::Spear, uint8(EBrute::Approach), 0.f, 0.f, false },
		{ TEXT("spear, walking"), EWho::Spear, uint8(EBrute::Approach), 0.f, 306.f, false },
		{ TEXT("spear, running"), EWho::Spear, uint8(EBrute::Chase), 0.f, 693.f, false },
		{ TEXT("spear, throwing"), EWho::Spear, uint8(EBrute::ThrowWindup), 1.f, 693.f, false },
		{ TEXT("spear, reaching back"), EWho::Spear, uint8(EBrute::Drawing), 0.6f, 0.f, false },
		{ TEXT("spear, stab back"), EWho::Spear, uint8(EBrute::StabWindup), 1.f, 693.f, false },
		{ TEXT("spear, stab"), EWho::Spear, uint8(EBrute::Stab), 1.f, 693.f, false },
		{ TEXT("spear, stab back, standing"), EWho::Spear, uint8(EBrute::StabWindup), 1.f, 0.f, false },
		{ TEXT("spear, stab, standing"), EWho::Spear, uint8(EBrute::Stab), 1.f, 0.f, false },
		{ TEXT("archer, standing"), EWho::Archer, uint8(EArcher::Approach), 0.f, 0.f, false },
		{ TEXT("archer, running"), EWho::Archer, uint8(EArcher::Approach), 0.f, 600.f, false },
		{ TEXT("archer, half drawn"), EWho::Archer, uint8(EArcher::Draw), 0.6f, 0.f, true },
		{ TEXT("archer, drawn"), EWho::Archer, uint8(EArcher::Draw), 0.99f, 0.f, true },
		{ TEXT("giant, walking"), EWho::Giant, uint8(EGiant::Approach), 0.f, 770.f, false },
		{ TEXT("giant, club up"), EWho::Giant, uint8(EGiant::Windup), 0.99f, 0.f, true },
		{ TEXT("giant, club lands"), EWho::Giant, uint8(EGiant::Smash), 0.99f, 0.f, true },
		{ TEXT("bow giant, walking"), EWho::BowGiant, uint8(EBow::Approach), 0.f, 600.f, false },
		{ TEXT("bow giant, near"), EWho::BowGiant, uint8(EBow::DrawNear), 0.92f, 0.f, true },
		{ TEXT("bow giant, far"), EWho::BowGiant, uint8(EBow::DrawFar), 0.92f, 0.f, true },
		{ TEXT("bow giant, eating"), EWho::BowGiant, uint8(EBow::Eat), 0.5f, 0.f, false },
		{ TEXT("axe brute, running"), EWho::AxeBrute, uint8(EBrute::Chase), 0.f, 700.f, false },
		{ TEXT("axe brute, axe up"), EWho::AxeBrute, uint8(EBrute::StabWindup), 0.6f, 0.f, true },
		{ TEXT("axe brute, axe lands"), EWho::AxeBrute, uint8(EBrute::Stab), 0.99f, 0.f, true },
	};
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const auto& T : Creatures)
	{
		for (const float Phase : { 0.2f, 0.7f })
		{
			AEnemyCreature* C = W.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform::Identity, nullptr, nullptr, P.SpawnCollisionHandlingOverride);
			switch (T.Who)
			{
			case EWho::Archer: C->SetKind(EEnemyKind::Archer); break;
			case EWho::Giant: C->SetKind(EEnemyKind::Giant, 5.f); break;
			case EWho::BowGiant: C->MakeBowGiant(); break;
			case EWho::AxeBrute: C->MakeCastleBossBrute(); break;
			default: break;
			}
			C->FinishSpawning(FTransform::Identity);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			C->GetCharacterMovement()->DisableMovement();
			if (T.Who == EWho::BowGiant)
			{
				C->HoldBowForShots(EBow(T.State), T.Progress);
			}
			else
			{
				C->HoldActionForShots(T.State, T.Progress);
			}
			C->HoldGaitForShots(T.Speed, Phase);
			Check(FString::Printf(TEXT("%s %.1f"), T.Name, Phase), C, T.bBoth);
		}
	}
	{
		// A stab is a big movement (user's wish): from drawn back to thrust out the hand with the spear goes well over a metre forward.
		float HandX[2] = {};
		for (int32 i = 0; i < 2; ++i)
		{
			AEnemyCreature* C = W.World->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform::Identity, P);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			C->GetCharacterMovement()->DisableMovement();
			C->HoldActionForShots(uint8(i == 0 ? EBrute::StabWindup : EBrute::Stab), 1.f);
			C->HoldGaitForShots(0.f, 0.f);
			if (const USkeletalMeshComponent* Model = Pose(C))
			{
				HandX[i] = Model->GetSocketLocation(TEXT("RightHand")).X;
			}
			C->Destroy();
		}
		TestTrue(FString::Printf(TEXT("the stab moves the hand %.0f cm forward (%.0f to %.0f)"), HandX[1] - HandX[0], HandX[0], HandX[1]), HandX[1] - HandX[0] > 120.f);
		AddInfo(FString::Printf(TEXT("stab %.0f to %.0f"), HandX[0], HandX[1]));
	}
	const struct { const TCHAR* Name; FFighterBrain::EState State; float Progress, Speed; bool bNoShells; } Fighters[] = {
		{ TEXT("shotgun, standing"), FFighterBrain::EState::Follow, 0.f, 0.f, false },
		{ TEXT("shotgun, walking"), FFighterBrain::EState::Follow, 0.f, 260.f, false },
		{ TEXT("shotgun, running"), FFighterBrain::EState::Follow, 0.f, 720.f, false },
		{ TEXT("shotgun, shooting"), FFighterBrain::EState::Fight, 0.f, 0.f, false },
		{ TEXT("shotgun, shoot + run"), FFighterBrain::EState::Fight, 0.f, 720.f, false },
		{ TEXT("axe, up"), FFighterBrain::EState::Melee, 0.3f, 0.f, false },
		{ TEXT("axe, hits"), FFighterBrain::EState::Melee, 0.5f, 0.f, false },
		{ TEXT("axe, after"), FFighterBrain::EState::Melee, 0.7f, 0.f, false },
		{ TEXT("axe, running"), FFighterBrain::EState::Fight, 0.f, 720.f, true },
	};
	for (const auto& T : Fighters)
	{
		for (const float Phase : { 0.2f, 0.7f })
		{
			AAllyFighter* A = W.World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), FTransform::Identity, P);
			if (!A->HasActorBegunPlay())
			{
				A->DispatchBeginPlay();
			}
			A->HoldForShots(T.State, T.Progress, T.Speed, Phase, T.bNoShells);
			Check(FString::Printf(TEXT("%s %.1f"), T.Name, Phase), A, true);
		}
	}
	const struct { const TCHAR* Name; FGunnerBrain::EState State; float Progress, Speed; bool bBoth; } Gunners[] = {
		{ TEXT("machine gun, standing"), FGunnerBrain::EState::Cover, 0.f, 0.f, true },
		{ TEXT("machine gun, walking"), FGunnerBrain::EState::Cover, 0.f, 280.f, true },
		{ TEXT("machine gun, running"), FGunnerBrain::EState::Cover, 0.f, 700.f, true },
		{ TEXT("machine gun, shooting"), FGunnerBrain::EState::Shoot, 0.f, 0.f, true },
		{ TEXT("machine gun, shoot walk"), FGunnerBrain::EState::Shoot, 0.f, 280.f, true },
		{ TEXT("knife"), FGunnerBrain::EState::Knife, 0.45f, 0.f, false },
		{ TEXT("machine gun, kick"), FGunnerBrain::EState::Kick, 0.45f, 0.f, true },
	};
	for (const auto& T : Gunners)
	{
		for (const float Phase : { 0.2f, 0.7f })
		{
			AAllyGunner* A = W.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), FTransform::Identity, P);
			if (!A->HasActorBegunPlay())
			{
				A->DispatchBeginPlay();
			}
			A->HoldForShots(T.State, T.Progress, T.Speed, Phase);
			Check(FString::Printf(TEXT("%s %.1f"), T.Name, Phase), A, T.bBoth);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGearFallsWithTheDeadTest, "AndroidGame2.Weapons.GearFallsWithTheDead", HandGripTestsLocal::Flags)
bool FGearFallsWithTheDeadTest::RunTest(const FString& Parameters)
{
	// The spare spear on the back and the archer's quiver used to stay standing in the air over a dead creature.
	using namespace HandGripTestsLocal;
	FTestWorld W;
	for (const EEnemyKind Kind : { EEnemyKind::Spear, EEnemyKind::Archer })
	{
		const FString Name = Kind == EEnemyKind::Spear ? TEXT("spear creature") : TEXT("archer");
		AEnemyCreature* C = W.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		C->SetKind(Kind);
		C->FinishSpawning(FTransform::Identity);
		if (!C->HasActorBegunPlay())
		{
			C->DispatchBeginPlay();
		}
		C->GetCharacterMovement()->DisableMovement();
		const float Feet = C->GetActorLocation().Z - C->GetSimpleCollisionHalfHeight();
		/** The highest point of everything it carries, over its feet. */
		auto Top = [&]
		{
			Pose(C);
			float Z = 0.f;
			for (TInlineComponentArray<UStaticMeshComponent*> All(C); UStaticMeshComponent* Part : All)
			{
				Part->UpdateComponentToWorld();
				Z = Part->IsVisible() ? FMath::Max(Z, static_cast<float>(Part->Bounds.Origin.Z + Part->Bounds.BoxExtent.Z)) : Z;
			}
			return Z - Feet;
		};
		const float Alive = Top();
		TestTrue(FString::Printf(TEXT("%s: alive, its gear reaches up (%.0f cm)"), *Name, Alive), Alive > 110.f);
		C->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
		for (int32 i = 0; i < 60; ++i)
		{
			W.World->TimeSeconds += 0.05;
			C->Tick(0.05f);
		}
		const float Dead = Top();
		TestTrue(FString::Printf(TEXT("%s: dead, all of it lies low (%.0f cm)"), *Name, Dead), Dead < 105.f);
		C->Destroy();
	}
	return true;
}

#endif
