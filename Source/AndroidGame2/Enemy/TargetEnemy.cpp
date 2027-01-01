#include "Enemy/TargetEnemy.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "World/CinematicShadows.h"

ATargetEnemy::ATargetEnemy()
{
	Kind = EEnemyKind::Spear;
	MaxHealth = Health = 1.f; // falls with the first hit
	GetCapsuleComponent()->InitCapsuleSize(30.f, HalfHeightCm);
	GetCharacterMovement()->DefaultLandMovementMode = MOVE_None;
	GetCharacterMovement()->GravityScale = 0.f;
}

ATargetEnemy* ATargetEnemy::Place(UWorld* World, const FVector& Feet, float Yaw, float SlideCm, float Seconds, float Phase)
{
	const FTransform At(FRotator(0.f, Yaw, 0.f), Feet + FVector(0.f, 0.f, HalfHeightCm));
	ATargetEnemy* T = World ? World->SpawnActorDeferred<ATargetEnemy>(StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (T)
	{
		T->Slide = SlideCm;
		T->Period = Seconds;
		T->Phase01 = Phase;
		T->FinishSpawning(At);
	}
	return T;
}

void ATargetEnemy::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); // (the board moves, the capsule doesn't)
	UStaticMesh* Cube = Shape(TEXT("Cube"));
	UMaterialInterface* Wood = LakeMaterial(TEXT("MI_Wood"));
	const FVector Ground(0.f, 0.f, -HalfHeightCm);
	if (Slide > 0.f)
	{
		// The rail it runs on, with a stop at each end.
		const float Long = Slide * 2.f + 90.f;
		Part(GetRootComponent(), Cube, Wood, Ground + FVector(-8.f, 0.f, 3.f), FVector(16.f, Long, 6.f));
		for (const float Side : { -1.f, 1.f })
		{
			Part(GetRootComponent(), Cube, Wood, Ground + FVector(-8.f, Side * Long * 0.5f, 10.f), FVector(26.f, 10.f, 20.f));
		}
	}
	Sled = Pivot(GetRootComponent(), Ground + FVector(0.f, SlideAt(0.f), Slide > 0.f ? 14.f : 0.f));
	// Its foot, which stays when the board falls over.
	Part(Sled, Cube, Wood, FVector(-12.f, 0.f, Slide > 0.f ? -4.f : 4.f), FVector(34.f, Slide > 0.f ? 70.f : 100.f, 8.f));
	Board = Pivot(Sled, FVector(0.f, 0.f, 2.f));
	Part(Board, Cube, Wood, FVector(-4.f, 0.f, 80.f), FVector(5.f, 9.f, 160.f)); // the post behind it
	if (UMaterialInterface* Picture = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Tutorial/M_TutorialTarget.M_TutorialTarget")))
	{
		// (The engine's plane looks up, its picture's top towards -Y: turned to look forwards, the picture's right to whoever looks at it.)
		Part(Board, Shape(TEXT("Plane")), Picture, FVector(0.f, 0.f, HeightCm * 0.5f), FVector(WidthCm, HeightCm, 100.f),
			FRotationMatrix::MakeFromXY(FVector(0.f, -1.f, 0.f), FVector(0.f, 0.f, -1.f)).Rotator());
	}
	// What a bullet hits: the board's shape in a few boxes (Right = to the right in the picture), never seen.
	auto Hit = [&](const TCHAR* Mesh, float Right, float Up, float Wide, float High, float Roll = 0.f)
	{
		UStaticMeshComponent* C = Part(Board, Shape(Mesh), nullptr, FVector(0.f, -Right, Up), FVector(6.f, Wide, High), FRotator(0.f, 0.f, Roll), true);
		C->SetVisibility(false);
		C->SetCastShadow(false);
		return C;
	};
	HeadHitboxes.Add(Hit(TEXT("Sphere"), 0.f, 169.f, 70.f, 62.f));
	Hit(TEXT("Cube"), 0.f, 95.f, 46.f, 92.f);          // body
	Hit(TEXT("Cube"), -15.f, 26.f, 17.f, 52.f);        // legs
	Hit(TEXT("Cube"), 16.f, 26.f, 17.f, 52.f);
	Hit(TEXT("Cube"), 32.f, 84.f, 19.f, 105.f, 7.f);   // the arm hanging down
	Hit(TEXT("Cube"), -38.f, 115.f, 34.f, 26.f);       // the arm with the spear
	Hit(TEXT("Cube"), -52.f, 135.f, 24.f, 62.f);
	Hit(TEXT("Cube"), -55.5f, 104.f, 12.f, 194.f);     // the spear
}

FVector ATargetEnemy::GetAimPoint() const
{
	return Board ? Board->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, 116.f)) : GetActorLocation(); // the rings on its chest
}

void ATargetEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CinematicShadows::Mark(this);
	if (!Board)
	{
		return;
	}
	if (!IsDead())
	{
		Clock += DeltaSeconds;
		if (Slide > 0.f)
		{
			FVector At = Sled->GetRelativeLocation();
			At.Y = SlideAt(Clock);
			Sled->SetRelativeLocation(At);
		}
		return;
	}
	// Over backwards, faster and faster, and a small bounce.
	const float T = float(GetWorld()->GetTimeSeconds() - DeathTime) / FallSeconds;
	const float Bounce = T > 1.f && T < 1.5f ? 7.f * FMath::Sin(UE_PI * (T - 1.f) * 2.f) : 0.f;
	Board->SetRelativeRotation(FRotator(88.f * FMath::Square(FMath::Clamp(T, 0.f, 1.f)) - Bounce, 0.f, 0.f));
}
