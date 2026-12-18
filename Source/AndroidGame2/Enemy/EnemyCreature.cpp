#include "Enemy/EnemyCreature.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Enemy/EnemyNav.h"
#include "Enemy/SpearProjectile.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogCreature, Log, All);

namespace
{
	UStaticMesh* Shape(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
	}

	UMaterialInterface* Mat(const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name));
	}

	float Ease(float A)
	{
		return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f);
	}
}

AEnemyCreature::AEnemyCreature()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(36.f, 90.f); // wide enough for the thick body
	// Shots hit the body parts (accurate hitboxes, head = double damage), not the capsule.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 420.f, 0.f);
	Move->MaxWalkSpeed = 360.f;
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
}

void AEnemyCreature::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	BuildBody();
}

USceneComponent* AEnemyCreature::Pivot(USceneComponent* Parent, const FVector& Loc, const FRotator& Rot)
{
	USceneComponent* C = NewObject<USceneComponent>(this);
	C->SetupAttachment(Parent);
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->RegisterComponent();
	return C;
}

UStaticMeshComponent* AEnemyCreature::Part(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Material, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot, bool bHitbox)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	if (Material)
	{
		C->SetMaterial(0, Material);
	}
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(SizeCm / 100.f);
	if (bHitbox)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Hitboxes.Add(C);
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	C->RegisterComponent();

	if (OutlineMaterial && Material && OutlinedMaterials.Contains(Material) && WantsOutline(SizeCm))
	{
		// Same shape and transform; M_Outline inflates it in the vertex shader, and reversed culling draws only its
		// back faces, so it shows only as a rim round the part (and round the parts in front of others).
		UStaticMeshComponent* O = NewObject<UStaticMeshComponent>(this);
		O->bReverseCulling = true;
		O->SetupAttachment(Parent);
		O->SetStaticMesh(Mesh);
		O->SetMaterial(0, OutlineMaterial);
		O->SetRelativeLocation(Loc);
		O->SetRelativeRotation(Rot);
		O->SetRelativeScale3D(SizeCm / 100.f);
		O->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		O->SetCastShadow(false);
		// The vertex shader pushes it out by up to tens of cm when far away: keep it from being culled early.
		O->SetBoundsScale(3.f);
		O->RegisterComponent();
		Outlines.Add(O);
	}
	return C;
}

void AEnemyCreature::BuildBody()
{
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cube = Shape(TEXT("Cube"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	if (!Sphere || !Cyl || !Cube || !Cone)
	{
		return;
	}
	UMaterialInterface* Skin = Mat(TEXT("MI_Skin"));
	UMaterialInterface* EarIn = Mat(TEXT("MI_EarInner"));
	UMaterialInterface* EyeWhite = Mat(TEXT("MI_EyeWhite"));
	UMaterialInterface* EyeRim = Mat(TEXT("MI_EyeRim"));
	UMaterialInterface* Iris = Mat(TEXT("MI_Iris"));
	UMaterialInterface* Pupil = Mat(TEXT("MI_Pupil"));
	UMaterialInterface* Lips = Mat(TEXT("MI_Lips"));
	UMaterialInterface* MouthDark = Mat(TEXT("MI_MouthDark"));
	UMaterialInterface* Teeth = Mat(TEXT("MI_Teeth"));
	UMaterialInterface* Brow = Mat(TEXT("MI_Brow"));
	UMaterialInterface* Cloth = Mat(TEXT("MI_Cloth"));
	UMaterialInterface* ClothWhite = Mat(TEXT("MI_ClothWhite"));
	OutlineMaterial = Mat(TEXT("M_Outline"));
	OutlinedMaterials = { Skin, Cloth, ClothWhite };

	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	BodyRoot = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half)); // at the feet (pivot for falling over)
	USceneComponent* Pelvis = Pivot(BodyRoot, FVector(0, 0, 92));
	// Body parts (not the head) are BodyThickness times as wide and deep as the original slim build; heights stay.
	const float Th = BodyThickness;

	// Legs: thick thighs and shins.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Y = (Side == 0 ? -9.f : 9.f) * Th;
		USceneComponent* Hip = Pivot(Pelvis, FVector(0, Y, 0));
		Part(Hip, Cyl, Skin, FVector(0, 0, -22), FVector(8 * Th, 8 * Th, 46), FRotator::ZeroRotator, true);
		USceneComponent* Knee = Pivot(Hip, FVector(0, 0, -44));
		Part(Knee, Sphere, Skin, FVector(1, 0, 0), FVector(9 * Th, 9 * Th, 9));
		Part(Knee, Cyl, Skin, FVector(0, 0, -22), FVector(6.5f * Th, 6.5f * Th, 44), FRotator::ZeroRotator, true);
		// Foot: long oval with a round heel and three stubby toes, flat on the ground (knee is 48 cm up).
		Part(Knee, Sphere, Skin, FVector(6, 0, -44.5f), FVector(26, 6 * Th, 8));
		Part(Knee, Sphere, Skin, FVector(-3, 0, -44), FVector(10, 5 * Th, 9));
		for (int32 T = -1; T <= 1; ++T)
		{
			Part(Knee, Sphere, Skin, FVector(18 - FMath::Abs(T) * 1.5f, T * 1.8f * Th, -46), FVector(7, 1.9f * Th, 4));
		}
		(Side == 0 ? HipL : HipR) = Hip;
		(Side == 0 ? KneeL : KneeR) = Knee;
	}
	// Ragged loincloth.
	Part(Pelvis, Cube, Cloth, FVector(0, 0, -4), FVector(17 * Th, 24 * Th, 19), FRotator::ZeroRotator, true);
	Part(Pelvis, Cube, ClothWhite, FVector(0, 0, 4.5f), FVector(18 * Th, 25 * Th, 2.6f)); // white waistband
	// Front and back flaps: blue with a white hem.
	USceneComponent* FrontFlap = Pivot(Pelvis, FVector(9 * Th, 0, -15), FRotator(8, 0, 0));
	Part(FrontFlap, Cube, Cloth, FVector::ZeroVector, FVector(3, 15 * Th, 22));
	Part(FrontFlap, Cube, ClothWhite, FVector(0, 0, -9.8f), FVector(3.4f, 15.4f * Th, 3));
	USceneComponent* BackFlap = Pivot(Pelvis, FVector(-9 * Th, 0, -14), FRotator(-8, 0, 0));
	Part(BackFlap, Cube, Cloth, FVector::ZeroVector, FVector(3, 17 * Th, 20));
	Part(BackFlap, Cube, ClothWhite, FVector(0, 0, -8.8f), FVector(3.4f, 17.4f * Th, 3));

	// Stocky torso with a pot belly.
	Spine = Pivot(Pelvis, FVector(0, 0, 4));
	Part(Spine, Sphere, Skin, FVector(0, 0, 27), FVector(20 * Th, 26 * Th, 56), FRotator::ZeroRotator, true);
	Part(Spine, Sphere, Skin, FVector(3 * Th, 0, 11), FVector(20 * Th, 21 * Th, 22));
	Part(Spine, Cyl, Skin, FVector(0, 0, 57), FVector(8.5f * Th, 8.5f * Th, 16));

	// Arms: thick.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Y = (Side == 0 ? -15.f : 15.f) * Th;
		USceneComponent* Shoulder = Pivot(Spine, FVector(0, Y, 47));
		Part(Shoulder, Sphere, Skin, FVector::ZeroVector, FVector(9 * Th, 9 * Th, 9 * Th));
		Part(Shoulder, Cyl, Skin, FVector(0, 0, -15), FVector(5.5f * Th, 5.5f * Th, 30), FRotator::ZeroRotator, true);
		USceneComponent* Elbow = Pivot(Shoulder, FVector(0, 0, -30));
		Part(Elbow, Cyl, Skin, FVector(0, 0, -14), FVector(4.6f * Th, 4.6f * Th, 28), FRotator::ZeroRotator, true);
		Part(Elbow, Sphere, Skin, FVector(0, 0, -30), FVector(7 * Th, 6 * Th, 9));
		// Long bony fingers.
		for (int32 F = -1; F <= 1; ++F)
		{
			Part(Elbow, Cyl, Skin, FVector(1.5f * Th, F * 1.8f * Th, -36), FVector(1.4f * Th, 1.4f * Th, 8), FRotator(10, 0, F * 8.f));
		}
		(Side == 0 ? ShoulderL : ShoulderR) = Shoulder;
		(Side == 0 ? ElbowL : ElbowR) = Elbow;
	}
	// Spear in the right hand (thrown first) and one strapped on the back (drawn for melee).
	HandSpear = Pivot(ElbowR, FVector(1 * Th, 0, -31));
	ASpearProjectile::BuildSpearMesh(this, HandSpear, FVector::ZeroVector, false);
	BackSpear = Pivot(Spine, FVector(-13 * Th, 0, 30), FRotator(0, 0, 25));
	ASpearProjectile::BuildSpearMesh(this, BackSpear, FVector::ZeroVector, false);
	Part(Spine, Cube, ClothWhite, FVector(-1, 0, 32), FVector(24 * Th, 30 * Th, 3), FRotator(0, 0, -35)); // white strap

	// ----- Head (the concept picture): wide bulbous lower face, big ears, huge eyes, toothy grin.
	Head = Pivot(Spine, FVector(0, 0, 63));
	HeadHitboxes.Add(Part(Head, Sphere, Skin, FVector(0, 0, 25), FVector(30, 33, 31), FRotator::ZeroRotator, true));  // cranium
	HeadHitboxes.Add(Part(Head, Sphere, Skin, FVector(4, 0, 9), FVector(32, 41, 25), FRotator::ZeroRotator, true));   // jowls
	Part(Head, Sphere, Skin, FVector(5, 0, 2), FVector(24, 30, 14));                                                  // chin/throat
	FaceNormal = Mat(TEXT("MI_Face"));
	FaceSurprised = Mat(TEXT("MI_FaceSurprised"));
	if (FaceNormal && FaceSurprised)
	{
		// The face IS the user's picture (cut out, on a curved mask in front of the head shapes above).
		BuildFaceMask(Head);
	}
	else
	{
		// Fallback when the face textures are missing: the face built from primitives.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float S = Side == 0 ? -1.f : 1.f;
			Part(Head, Sphere, Skin, FVector(-2, S * 21, 21), FVector(6, 16, 21), FRotator(0, S * 25.f, 0));
			Part(Head, Sphere, EarIn, FVector(0.5f, S * 21.5f, 21), FVector(3, 11, 15), FRotator(0, S * 25.f, 0));
			// Eye: red rim behind a big white eyeball, orange-brown iris, black pupil.
			Part(Head, Sphere, EyeRim, FVector(10.5f, S * 8.2f, 27), FVector(15.5f, 15.5f, 15.5f));
			USceneComponent* Eye = Pivot(Head, FVector(12.5f, S * 8.2f, 27));
			Part(Eye, Sphere, EyeWhite, FVector::ZeroVector, FVector(14, 14, 14));
			Part(Eye, Sphere, Iris, FVector(6.4f, 0, 0), FVector(2.2f, 7.2f, 7.2f));
			USceneComponent* PupilPivot = Pivot(Eye, FVector(7.3f, 0, 0));
			Part(PupilPivot, Sphere, Pupil, FVector::ZeroVector, FVector(1.2f, 3.2f, 3.2f));
			Eyes.Add(Eye);
			Pupils.Add(PupilPivot);
			// Sparse furrowed brow.
			USceneComponent* BrowPivot = Pivot(Head, FVector(13.5f, S * 8.5f, 35.5f));
			Part(BrowPivot, Cube, Brow, FVector::ZeroVector, FVector(3, 12, 2.2f));
			Brows.Add(BrowPivot);
		}
		// Flat nose with two nostrils.
		Part(Head, Sphere, Skin, FVector(17, 0, 18), FVector(7, 10, 6));
		Part(Head, Sphere, MouthDark, FVector(20, -2.4f, 16.6f), FVector(2, 2.6f, 2));
		Part(Head, Sphere, MouthDark, FVector(20, 2.4f, 16.6f), FVector(2, 2.6f, 2));
		// Mouth: lips, dark inside, tongue, pointed teeth (scaled as one for expressions).
		Mouth = Pivot(Head, FVector(15.5f, 0, 8));
		Part(Mouth, Sphere, Lips, FVector(0, 0, 0), FVector(6, 30, 15));
		Part(Mouth, Sphere, MouthDark, FVector(1.3f, 0, 0), FVector(6, 27, 12.5f));
		Part(Mouth, Sphere, Lips, FVector(2, 0, -2.5f), FVector(4, 11, 3.5f)); // tongue
		for (int32 i = 0; i < 7; ++i)
		{
			const float Y = -10.f + i * (20.f / 6.f);
			const float Curve = FMath::Square(Y / 12.f) * 3.f;
			const float Len = (i % 2 == 0) ? 8.f : 5.5f; // big fangs alternate with smaller teeth
			Part(Mouth, Cone, Teeth, FVector(3.4f - Curve, Y, 4.2f - Len * 0.5f), FVector(3.4f, 3.4f, Len), FRotator(180, 0, 0));
		}
		for (int32 i = 0; i < 5; ++i)
		{
			const float Y = -8.f + i * 4.f;
			const float Curve = FMath::Square(Y / 12.f) * 3.f;
			Part(Mouth, Cone, Teeth, FVector(3.2f - Curve, Y, -4.2f + 2.6f), FVector(2.8f, 2.8f, 5.2f));
		}
	}
	for (UPrimitiveComponent* P : HeadHitboxes)
	{
		Hitboxes.AddUnique(P);
	}
	UE_LOG(LogCreature, Log, TEXT("Creature body: %d outline shells (%s)"), Outlines.Num(), *GetNameSafe(OutlineMaterial));
}

void AEnemyCreature::BuildFaceMask(USceneComponent* Parent)
{
	// The picture (2000 px square) covers W x H cm, eyes at the height the primitive eyes used to be. The mask
	// wraps round the sides (ears) and curves back a little at the top and bottom.
	constexpr float W = 64.f;
	constexpr float H = 64.f;
	constexpr float Top = 45.f;
	constexpr float Front = 22.f;
	constexpr float Wrap = 16.f;
	constexpr int32 NU = 24;
	constexpr int32 NV = 24;
	auto Pos = [&](float U, float V)
	{
		const float X = 2.f * U - 1.f;
		const float Y = 2.f * V - 1.f;
		const float Depth = Front - Wrap * (1.f - FMath::Sqrt(FMath::Max(0.f, 1.f - X * X * 0.85f))) - 4.f * Y * Y;
		// Image right is the creature's left (-Y) when you look at it from the front.
		return FVector(Depth, (0.5f - U) * W, Top - V * H);
	};
	TArray<FVector> Verts, Normals;
	TArray<FVector2D> UVs;
	TArray<int32> Tris;
	for (int32 J = 0; J <= NV; ++J)
	{
		for (int32 I = 0; I <= NU; ++I)
		{
			const float U = float(I) / NU;
			const float V = float(J) / NV;
			Verts.Add(Pos(U, V));
			UVs.Add(FVector2D(U, V));
			const float E = 0.01f;
			const FVector DU = Pos(U + E, V) - Pos(U - E, V);
			const FVector DV = Pos(U, V + E) - Pos(U, V - E);
			Normals.Add(FVector::CrossProduct(DU, DV).GetSafeNormal());
		}
	}
	for (int32 J = 0; J < NV; ++J)
	{
		for (int32 I = 0; I < NU; ++I)
		{
			// Unreal's front face for (I0, I1, I2) is (P2 - P0) x (P1 - P0): (A, A + row, A + 1) faces +X here.
			const int32 A = J * (NU + 1) + I, B = A + 1, C = A + NU + 1, D = C + 1;
			Tris.Append({ A, C, B, B, C, D });
		}
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(Parent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // shots pass through to the head hitboxes behind
	Mesh->CreateMeshSection(0, Verts, Tris, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, FaceNormal);
	Mesh->RegisterComponent();
	FaceMask = Mesh;

	// Dark contour round the picture (the head shapes' outlines are hidden behind it): a copy just behind it, cut
	// out by the same alpha, whose vertices M_FaceOutline pushes out from its centre (the middle of the face).
	FaceOutlineNormal = Mat(TEXT("MI_FaceOutline"));
	FaceOutlineSurprised = Mat(TEXT("MI_FaceOutlineSurprised"));
	if (FaceOutlineNormal && FaceOutlineSurprised)
	{
		const FVector Centre(0.f, 0.f, Top - H * 0.5f);
		const FVector Back(-1.5f, 0.f, 0.f);
		TArray<FVector> OutlineVerts;
		for (const FVector& V : Verts)
		{
			OutlineVerts.Add(V - Centre + Back);
		}
		UProceduralMeshComponent* O = NewObject<UProceduralMeshComponent>(this);
		O->SetupAttachment(Parent);
		O->SetRelativeLocation(Centre);
		O->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		O->SetCastShadow(false);
		O->CreateMeshSection(0, OutlineVerts, Tris, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		O->SetMaterial(0, FaceOutlineNormal);
		O->SetBoundsScale(1.5f);
		O->RegisterComponent();
		FaceOutline = O;
	}
}

// ------------------------------------------------------------------ behaviour

void AEnemyCreature::UpdateSense(float DeltaSeconds)
{
	SenseTimer -= DeltaSeconds;
	if (SenseTimer > 0.f)
	{
		return;
	}
	SenseTimer = 0.25f;
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Player)
	{
		bLineOfSight = false;
		return;
	}
	// Line of sight from the eyes to the player's eyes (trees and the house block it).
	const FVector From = GetActorLocation() + FVector(0, 0, 75.f);
	const FVector To = Player->GetPawnViewLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CreatureSight), false, this);
	bLineOfSight = !GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params) || Hit.GetActor() == Player;

	// Route: around the lake when the straight line crosses water.
	if (Lake)
	{
		const FVector2D Origin(Lake->GetActorLocation());
		const FVector2D Me = (FVector2D(GetActorLocation()) - Origin) / 100.f;
		const FVector2D Target = (FVector2D(Player->GetActorLocation()) - Origin) / 100.f;
		Waypoint = Origin + EnemyNav::NextWaypoint(Lake->GetTerrain(), Me, Target) * 100.f;
	}
	else
	{
		Waypoint = FVector2D(Player->GetActorLocation());
	}
}

void AEnemyCreature::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsDead())
	{
		Animate(DeltaSeconds);
		return;
	}
	UpdateSense(DeltaSeconds);

	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	FCreatureBrain::FInput In;
	In.bPlayerAlive = Player && !Player->IsDead();
	In.DistanceToPlayer = Player ? FVector::Dist(Player->GetActorLocation(), GetActorLocation()) : 1e9f;
	In.bLineOfSight = bLineOfSight;
	const FCreatureBrain::EState Before = Brain.State;
	const FCreatureBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	if (Brain.State != Before)
	{
		UE_LOG(LogCreature, Log, TEXT("%s: state %d -> %d (dist %.0f m, sight %d)"), *GetName(), int32(Before), int32(Brain.State), In.DistanceToPlayer / 100.f, In.bLineOfSight);
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = Brain.MoveSpeed();
	FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);

	if (Out.bMove && FlinchTime <= 0.f)
	{
		FVector Dir = FVector(Waypoint - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
		// Unstick: if walking into a tree trunk or wall, sidestep for a moment.
		if (SidestepTime > 0.f)
		{
			SidestepTime -= DeltaSeconds;
			Dir = (Dir + FVector::CrossProduct(FVector::UpVector, Dir) * SidestepSign * 1.5f).GetSafeNormal();
		}
		else if (GetVelocity().Size2D() < 40.f)
		{
			StuckTime += DeltaSeconds;
			if (StuckTime > 0.6f)
			{
				StuckTime = 0.f;
				SidestepTime = 0.9f;
				SidestepSign = FMath::RandBool() ? 1.f : -1.f;
			}
		}
		else
		{
			StuckTime = 0.f;
		}
		AddMovementInput(Dir, 1.f);
	}
	if (Out.bFacePlayer && Player)
	{
		const FRotator Want = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation();
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 8.f));
	}
	if (Out.bReleaseThrow)
	{
		ThrowSpear();
	}
	if (Out.bStabHit && Player)
	{
		const FVector ToPlayer = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(GetActorForwardVector(), ToPlayer) > 0.4f)
		{
			UGameplayStatics::ApplyDamage(Player, StabDamage, GetController(), this, UDamageType::StaticClass());
		}
	}
	Animate(DeltaSeconds);
}

void AEnemyCreature::ThrowSpear()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || !HandSpear)
	{
		return;
	}
	const FVector Start = GetActorLocation() + GetActorForwardVector() * 40.f + FVector(0, 0, 80.f);
	// Lead the target a little and miss sometimes.
	const float Dist = FVector::Dist(Start, Player->GetActorLocation());
	FVector Target = Player->GetActorLocation() + Player->GetVelocity() * (Dist / ThrowSpeed) * 0.7f;
	Target += FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-20.f, 50.f));
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Start, Target, 0.f, 0.42f))
	{
		Velocity = (Target - Start).GetSafeNormal() * ThrowSpeed + FVector(0, 0, 300.f);
	}
	FActorSpawnParameters Params;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASpearProjectile* Spear = GetWorld()->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), Start, Velocity.Rotation(), Params))
	{
		Spear->Launch(Velocity, this);
	}
	HandSpear->SetVisibility(false, true);
}

float AEnemyCreature::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead() || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	float Amount = DamageAmount;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		if (HeadHitboxes.Contains(Point.HitInfo.GetComponent()))
		{
			Amount *= 2.f; // headshot
		}
	}
	Health = FMath::Max(0.f, Health - Amount);
	// The surprised wide-eyed look.
	SurpriseHold = 0.9f;
	FlinchTime = 0.2f;
	Brain.OnHurt();
	if (IsDead())
	{
		Die();
	}
	return Amount;
}

void AEnemyCreature::Die()
{
	DeathTime = GetWorld()->GetTimeSeconds();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (UPrimitiveComponent* P : Hitboxes)
	{
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	SetLifeSpan(8.f);
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		GM->OnEnemyKilled(this);
	}
}

// ------------------------------------------------------------------ procedural animation

void AEnemyCreature::Animate(float DeltaSeconds)
{
	if (!BodyRoot)
	{
		return;
	}

	// Face: surprise snaps in fast and relaxes slowly.
	SurpriseHold -= DeltaSeconds;
	Surprise = SurpriseHold > 0.f ? FMath::FInterpTo(Surprise, 1.f, DeltaSeconds, 18.f) : FMath::FInterpTo(Surprise, 0.f, DeltaSeconds, 3.f);
	const float Sp = IsDead() ? 1.f : Surprise;
	for (int32 i = 0; i < Eyes.Num(); ++i)
	{
		Eyes[i]->SetRelativeScale3D(FVector(FMath::Lerp(1.f, 1.45f, Sp)));
		Pupils[i]->SetRelativeScale3D(FVector(1.f, FMath::Lerp(1.f, 0.5f, Sp), FMath::Lerp(1.f, 0.5f, Sp)));
		const float Side = i == 0 ? -1.f : 1.f;
		// Angry (inner ends down) -> raised high and arched.
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(22.f, -14.f, Sp)) * Side;
		Brows[i]->SetRelativeRotation(FQuat(FVector::ForwardVector, Angle));
		Brows[i]->SetRelativeLocation(FVector(13.5f + Sp * 1.5f, Side * 8.5f, 35.5f + Sp * 5.f));
	}
	if (FaceMask && (Sp > 0.5f) != bShowingSurprised)
	{
		bShowingSurprised = Sp > 0.5f;
		FaceMask->SetMaterial(0, bShowingSurprised ? FaceSurprised : FaceNormal);
		if (FaceOutline)
		{
			FaceOutline->SetMaterial(0, bShowingSurprised ? FaceOutlineSurprised : FaceOutlineNormal);
		}
	}
	if (Mouth)
	{
		// Wide grin -> rounder, open "O".
		Mouth->SetRelativeScale3D(FVector(1.f, FMath::Lerp(1.f, 0.62f, Sp), FMath::Lerp(1.f, 1.75f, Sp)));
	}

	if (IsDead())
	{
		// Topple over backwards.
		const float A = Ease((GetWorld()->GetTimeSeconds() - DeathTime) / 0.7f);
		BodyRoot->SetRelativeRotation(FRotator(A * 88.f, 0.f, A * 10.f));
		return;
	}

	// Walk cycle.
	const float Speed = GetVelocity().Size2D();
	WalkPhase += DeltaSeconds * Speed / 38.f;
	const float Amount = FMath::Min(Speed / 300.f, 1.f);
	const float Swing = FMath::Sin(WalkPhase) * Amount;
	HipL->SetRelativeRotation(FRotator(Swing * 32.f, 0, 0));
	HipR->SetRelativeRotation(FRotator(-Swing * 32.f, 0, 0));
	KneeL->SetRelativeRotation(FRotator(-FMath::Max(0.f, FMath::Cos(WalkPhase)) * 45.f * Amount, 0, 0));
	KneeR->SetRelativeRotation(FRotator(-FMath::Max(0.f, -FMath::Cos(WalkPhase)) * 45.f * Amount, 0, 0));
	BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + FMath::Abs(FMath::Cos(WalkPhase)) * 3.f * Amount));

	// Upper body by state. Angles: shoulder pitch > 0 swings the arm forward/up.
	float SpineLean = -6.f * Amount;         // hunched forward when moving
	float ShL = -Swing * 28.f, ElL = 25.f;
	float ShR = 15.f + Swing * 10.f, ElR = 30.f;
	float SpearPitch = -15.f;                // total pitch of the held spear (0 = upright, -90 = pointing forward)
	const float P = Brain.Progress();
	switch (Brain.State)
	{
	case FCreatureBrain::EState::ThrowWindup:
		ShR = FMath::Lerp(15.f, 205.f, Ease(P));
		ElR = FMath::Lerp(30.f, -20.f, Ease(P));
		SpineLean = FMath::Lerp(0.f, 14.f, Ease(P));
		ShL = FMath::Lerp(0.f, 70.f, Ease(P)); // aiming arm
		SpearPitch = -90.f;
		break;
	case FCreatureBrain::EState::Drawing:
		// Follow-through of the throw, then reach over the shoulder for the back spear.
		if (P < 0.25f)
		{
			ShR = FMath::Lerp(205.f, 60.f, Ease(P / 0.25f));
			SpineLean = FMath::Lerp(14.f, -14.f, Ease(P / 0.25f));
		}
		else
		{
			const float Q = (P - 0.25f) / 0.75f;
			ShR = Q < 0.5f ? FMath::Lerp(60.f, 195.f, Ease(Q * 2.f)) : FMath::Lerp(195.f, 20.f, Ease(Q * 2.f - 1.f));
			ElR = Q < 0.5f ? 60.f : 30.f;
			if (Q >= 0.5f && BackSpear && BackSpear->IsVisible())
			{
				BackSpear->SetVisibility(false, true);
				HandSpear->SetVisibility(true, true);
			}
		}
		SpearPitch = 0.f;
		break;
	case FCreatureBrain::EState::Chase:
		SpineLean = -14.f * Amount;
		ShR = 35.f + Swing * 8.f;
		ElR = 50.f;
		SpearPitch = -80.f; // spear levelled while charging
		break;
	case FCreatureBrain::EState::StabWindup:
		ShR = FMath::Lerp(35.f, -25.f, Ease(P));
		ElR = FMath::Lerp(50.f, 95.f, Ease(P));
		SpineLean = FMath::Lerp(-6.f, 8.f, Ease(P));
		SpearPitch = -90.f;
		break;
	case FCreatureBrain::EState::Stab:
		ShR = FMath::Lerp(-25.f, 88.f, Ease(P));
		ElR = FMath::Lerp(95.f, 0.f, Ease(P));
		SpineLean = FMath::Lerp(8.f, -18.f, Ease(P));
		SpearPitch = -90.f;
		break;
	case FCreatureBrain::EState::Recover:
		ShR = FMath::Lerp(88.f, 35.f, Ease(P));
		ElR = FMath::Lerp(0.f, 50.f, Ease(P));
		SpineLean = FMath::Lerp(-18.f, -6.f, Ease(P));
		SpearPitch = -85.f;
		break;
	default:
		break;
	}
	// Flinch backwards when shot.
	SpineLean += FlinchTime * 60.f;

	Spine->SetRelativeRotation(FRotator(SpineLean, 0, 0));
	Head->SetRelativeRotation(FRotator(-SpineLean * 0.6f - Sp * 8.f, 0, 0));
	ShoulderL->SetRelativeRotation(FRotator(ShL, 0, -8.f));
	ElbowL->SetRelativeRotation(FRotator(ElL, 0, 0));
	ShoulderR->SetRelativeRotation(FRotator(ShR, 0, 8.f));
	ElbowR->SetRelativeRotation(FRotator(ElR, 0, 0));
	HandSpear->SetRelativeRotation(FRotator(SpearPitch - SpineLean - ShR - ElR, 0, 0));
}
