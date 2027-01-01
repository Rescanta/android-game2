#include "Player/Barrel.h"

#include "Audio/GameAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/Cover.h"
#include "GameFramework/Pawn.h"
#include "Player/Explosives.h"
#include "Player/SpecialItems.h"
#include "World/CinematicShadows.h"
#include "World/LakeWorld.h"

ABarrel::ABarrel()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	UStaticMesh* const Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Body->SetStaticMesh(Cylinder);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetRelativeScale3D(FVector(BarrelRules::RadiusCm * 2.f, BarrelRules::RadiusCm * 2.f, BarrelRules::HeightCm) / 100.f);
	Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Body->CanCharacterStepUpOn = ECB_No;
	Body->SetVisibility(false);
	Body->SetCastShadow(false);

	Look = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Look"));
	Look->SetupAttachment(Body);
	Look->SetUsingAbsoluteScale(true);
	Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Look->SetRelativeLocation(FVector(0, 0, -50.f)); // (in the cylinder's own scale: its foot)
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, BarrelRules::MeshPath))
	{
		Look->SetStaticMesh(Mesh);
		Look->SetRelativeScale3D(FVector(BarrelRules::Size));
	}
	else
	{
		Look->SetStaticMesh(Cylinder); // (without the asset: a plain drum)
		Look->SetRelativeLocation(FVector::ZeroVector);
		Look->SetRelativeScale3D(FVector(BarrelRules::RadiusCm * 2.f, BarrelRules::RadiusCm * 2.f, BarrelRules::HeightCm) / 100.f);
	}
}

ABarrel* ABarrel::Place(UWorld* World, const FVector& Base, float Yaw, float Damage, AActor* By)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters P;
	P.Owner = By;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABarrel* B = World->SpawnActor<ABarrel>(ABarrel::StaticClass(), Base + FVector(0, 0, BarrelRules::HeightCm * 0.5f + BarrelRules::DropCm), FRotator(0.f, Yaw, 0.f), P);
	if (B)
	{
		B->Damage = Damage;
	}
	return B;
}

bool ABarrel::FindSpot(const AActor* By, const FVector& Eye, const FVector& Aim, FVector& OutBase)
{
	const UWorld* World = By ? By->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	const FVector Middle = By->GetActorLocation();
	const float Feet = Middle.Z - By->GetSimpleCollisionHalfHeight();
	const FVector2D Way = FVector2D(Aim).SizeSquared() > 0.001f ? FVector2D(Aim).GetSafeNormal() : FVector2D(By->GetActorForwardVector()).GetSafeNormal();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BarrelSpot), false, By);
	FHitResult Seen;
	const FVector End = Eye + Aim * BarrelRules::FarCm * 2.f;
	const FVector At = World->LineTraceSingleByChannel(Seen, Eye, End, ECC_Visibility, Params) ? FVector(Seen.ImpactPoint) : End;
	const float Want = FMath::Clamp(float(FVector2D::DotProduct(FVector2D(At - Middle), Way)), BarrelRules::NearCm, BarrelRules::FarCm);
	const ALakeWorld* Lake = ALakeWorld::Find(World);
	FCollisionResponseParams NoPawns;
	NoPawns.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	for (float Reach = Want;; Reach = FMath::Max(Reach - 30.f, BarrelRules::NearCm))
	{
		const FVector2D XY = FVector2D(Middle) + Way * Reach;
		FHitResult Floor;
		const bool bFloor = World->LineTraceSingleByObjectType(Floor, FVector(XY, Feet + BarrelRules::StepUpCm), FVector(XY, Feet - BarrelRules::StepDownCm),
			FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		if (bFloor && !Floor.bStartPenetrating && Floor.ImpactNormal.Z >= BarrelRules::MinFloorNormalZ
			&& !(Lake && Lake->IsOverWater(XY) && Floor.ImpactPoint.Z < Lake->GetWaterZ() - BarrelRules::MaxWaterCm))
		{
			// Room for it (nobody and nothing solid there), and nothing solid between the player and it.
			const FVector Base = Floor.ImpactPoint;
			const float Lift = 15.f, Half = (BarrelRules::HeightCm - Lift) * 0.5f;
			const FVector Centre = Base + FVector(0, 0, Lift + Half);
			FHitResult Between;
			if (!World->OverlapBlockingTestByChannel(Centre, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(BarrelRules::RadiusCm, Half), Params)
				&& !World->LineTraceSingleByChannel(Between, Middle, Centre, ECC_Pawn, Params, NoPawns))
			{
				OutBase = Base;
				return true;
			}
		}
		if (Reach <= BarrelRules::NearCm)
		{
			return false;
		}
	}
}

FVector ABarrel::GetMiddle() const
{
	return Body->GetComponentLocation();
}

void ABarrel::Strike(float Delay)
{
	Fuse = Fuse < 0.f ? FMath::Max(0.f, Delay) : FMath::Min(Fuse, FMath::Max(0.f, Delay));
}

int32 ABarrel::StrikeWhere(const UWorld* World, TFunctionRef<bool(const ABarrel&)> Where, float Delay)
{
	int32 N = 0;
	if (World)
	{
		for (TActorIterator<ABarrel> It(World); It; ++It)
		{
			if (!It->bExploded && Where(**It))
			{
				It->Strike(Delay);
				++N;
			}
		}
	}
	return N;
}

int32 ABarrel::StrikeAlong(const UWorld* World, const FVector& From, const FVector& To, float RadiusCm)
{
	return StrikeWhere(World, [&](const ABarrel& B)
	{
		const FVector Up(0, 0, BarrelRules::HeightCm * 0.5f - BarrelRules::RadiusCm), M = B.GetMiddle();
		FVector P, Q;
		FMath::SegmentDistToSegmentSafe(From, To, M - Up, M + Up, P, Q);
		return FVector::DistSquared(P, Q) <= FMath::Square(RadiusCm + BarrelRules::RadiusCm);
	});
}

int32 ABarrel::BlastNear(const UWorld* World, const FVector& Center, float BlastRadius)
{
	int32 N = 0;
	if (World)
	{
		for (TActorIterator<ABarrel> It(World); It; ++It)
		{
			const float Away = FMath::Max(0.f, float(FVector::Dist(Center, It->GetMiddle())) - BarrelRules::RadiusCm);
			if (!It->bExploded && !It->IsStruck() && Away <= FMath::Min(BlastRadius * BarrelRules::ChainShare, BarrelRules::ChainMaxCm) && Cover::BlastReaches(World, Center, *It))
			{
				It->Strike(BarrelRules::ChainSeconds * ++N);
			}
		}
	}
	return N;
}

int32 ABarrel::Count(const UWorld* World)
{
	int32 N = 0;
	if (World)
	{
		for (TActorIterator<ABarrel> It(World); It; ++It)
		{
			N += !It->bExploded;
		}
	}
	return N;
}

bool ABarrel::Any(const UWorld* World, TFunctionRef<bool(const ABarrel&)> Where)
{
	if (World)
	{
		for (TActorIterator<ABarrel> It(World); It; ++It)
		{
			if (!It->bExploded && Where(**It))
			{
				return true;
			}
		}
	}
	return false;
}

void ABarrel::RemoveAll(UWorld* World, bool bOnlyStruck)
{
	if (World)
	{
		for (TActorIterator<ABarrel> It(World); It; ++It)
		{
			if (!bOnlyStruck || It->IsStruck())
			{
				It->Destroy();
			}
		}
	}
}

TArray<FVector4> ABarrel::Standing(const UWorld* World)
{
	TArray<FVector4> Out;
	if (World)
	{
		for (TActorIterator<ABarrel> It(World); It; ++It)
		{
			if (!It->bExploded && !It->IsStruck())
			{
				// (One just put down hasn't dropped its last few centimetres yet.)
				const float Foot = BarrelRules::HeightCm * 0.5f + (It->bStanding ? 0.f : BarrelRules::DropCm);
				Out.Add(FVector4(It->GetMiddle() - FVector(0, 0, Foot), It->Damage));
			}
		}
	}
	return Out;
}

float ABarrel::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount <= 0.f || bExploded)
	{
		return 0.f;
	}
	Strike();
	return DamageAmount;
}

void ABarrel::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const FVector Center = GetMiddle();
	AActor* By = GetOwner();
	const APawn* Pawn = Cast<APawn>(By);
	AExplosive::Blast(GetWorld(), Center, BarrelRules::BlastRadiusCm, Damage, By ? By : this, Pawn ? Pawn->GetController() : nullptr, true);
	Destroy();
}

void ABarrel::Settle(float DeltaSeconds)
{
	const float Half = BarrelRules::HeightCm * 0.5f;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BarrelFloor), false, this);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const FVector M = GetActorLocation();
	FHitResult Floor;
	if (bStanding)
	{
		NextLook -= DeltaSeconds;
		if (NextLook <= 0.f)
		{
			NextLook = 0.5f;
			// (A wall-gun wall it stood on may crumble.)
			bStanding = GetWorld()->LineTraceSingleByObjectType(Floor, M, M - FVector(0, 0, Half + 15.f), Solid, Params);
			FallSpeed = 0.f;
			if (!bStanding)
			{
				DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			}
		}
		return;
	}
	FallSpeed += ExplosiveRules::Gravity * DeltaSeconds;
	const float Fall = FallSpeed * DeltaSeconds;
	if (!GetWorld()->LineTraceSingleByObjectType(Floor, M, M - FVector(0, 0, Half + Fall), Solid, Params))
	{
		SetActorLocation(M - FVector(0, 0, Fall));
		if (FallSpeed > 5000.f)
		{
			Destroy(); // fell out of the world
		}
		return;
	}
	// Down: leaning a little with the ground, its foot a bit in the grass.
	bStanding = true;
	FallSpeed = 0.f;
	const FVector Up = (FVector(Floor.ImpactNormal) + FVector::UpVector).GetSafeNormal();
	SetActorLocationAndRotation(Floor.ImpactPoint + Up * (Half - 2.f), FRotationMatrix::MakeFromZX(Up, GetActorForwardVector()).ToQuat());
	if (const AActor* On = Floor.GetActor(); On && On->IsRootComponentMovable())
	{
		AttachToComponent(Floor.GetComponent(), FAttachmentTransformRules::KeepWorldTransform); // (rides along in the walking hut)
	}
}

void ABarrel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CinematicShadows::Mark(this);
	if (Fuse >= 0.f)
	{
		Fuse -= DeltaSeconds;
		if (Fuse <= 0.f)
		{
			Explode();
			return;
		}
	}
	Settle(DeltaSeconds);
}
