#include "Player/Landmine.h"

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Enemy/EnemyBase.h"
#include "EngineUtils.h"
#include "Game/Cover.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Player/AllySoldier.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "Player/SpecialItems.h"
#include "Player/WeaponModels.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogLandmine, Log, All);

namespace LandmineLocal
{
	/** Everybody who can step on a mine and be killed by it, besides the enemies. */
	TArray<ACharacter*> Friends(UWorld* World)
	{
		TArray<ACharacter*> Out;
		for (TActorIterator<AFPSCharacter> It(World); It; ++It)
		{
			if (!It->IsDead())
			{
				Out.Add(*It);
			}
		}
		if (AAllyFighter* F = AAllyFighter::Find(World); F && !F->IsDead())
		{
			Out.Add(F);
		}
		if (AAllyGunner* G = AAllyGunner::Find(World); G && !G->IsDead())
		{
			Out.Add(G);
		}
		if (AAllySoldier* S = AAllySoldier::Find(World); S && !S->IsDead())
		{
			Out.Add(S);
		}
		return Out;
	}

	bool StandsOn(const ACharacter& Who, const FVector& Mine)
	{
		const UCapsuleComponent* Cap = Who.GetCapsuleComponent();
		return MineRules::IsSteppedOn(Mine, Who.GetActorLocation() - FVector(0, 0, Cap->GetScaledCapsuleHalfHeight()), Cap->GetScaledCapsuleRadius());
	}

	float DistanceToBody(const ACharacter& Who, const FVector& From)
	{
		const UCapsuleComponent* Cap = Who.GetCapsuleComponent();
		return RageRules::Distance(From, Who.GetActorLocation(), Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight());
	}
}

ALandmine::ALandmine()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool ALandmine::FindSpot(const ALakeWorld& Lake, const FVector& Metres, FVector& OutMetres, FVector& OutWorld)
{
	const FLakeTerrain& T = Lake.GetTerrain();
	const UWorld* World = Lake.GetWorld();
	const FVector Origin = Lake.GetActorLocation();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(MineSpot), false);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	FCollisionObjectQueryParams Things(ECC_WorldStatic); // (the trees' trunks are "dynamic")
	Things.AddObjectTypesToQuery(ECC_WorldDynamic);
	auto Try = [&](const FVector2D& P)
	{
		const bool bPier = T.IsOnPier(P);
		if (!bPier && (!T.IsWalkable(P.X, P.Y) || T.ClearOfBoundary(P) < 0.5f || T.ShoreDistance(P.X, P.Y) < MineRules::FromWaterMetres))
		{
			return false;
		}
		if (FVector2D::Distance(P, T.PlayerSpawnXY()) < MineRules::FromStartMetres)
		{
			return false;
		}
		FVector At = Origin + FVector(P * 100.f, 0.f);
		// The ground, or the floor of the house / castle a little above it; not the top of a stone.
		At.Z = bPier ? Lake.GetWaterZ() + FLakeTerrain::PierDeckZMetres * 100.f : Lake.GetGroundZ(FVector2D(At));
		if (const float Floor = Origin.Z + Metres.Z * 100.f; Metres.Z > MineRules::OnGround && FMath::Abs(Floor - At.Z) > 100.f)
		{
			At.Z = Floor; // upstairs, or on top of something
		}
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 150.f), At - FVector(0, 0, 80.f), Solid, Params) || Hit.bStartPenetrating
			|| Hit.ImpactNormal.Z < 0.7f || Hit.ImpactPoint.Z - At.Z > 65.f)
		{
			return false;
		}
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByObjectType(Overlaps, Hit.ImpactPoint + FVector(0, 0, 45.f), FQuat::Identity, Things, FCollisionShape::MakeSphere(25.f), Params);
		if (Overlaps.ContainsByPredicate([](const FOverlapResult& O) { return O.Component.IsValid() && O.Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block; }))
		{
			return false; // against a wall, a trunk, a stone
		}
		OutMetres = FVector(P, (Hit.ImpactPoint.Z - Origin.Z) / 100.f);
		OutWorld = Hit.ImpactPoint;
		return true;
	};
	const FVector2D Wanted(Metres);
	if (Try(Wanted))
	{
		return true;
	}
	for (float R = 0.5f; R <= MineRules::NudgeMetres; R += 0.5f)
	{
		constexpr int32 Ways = 12;
		for (int32 i = 0; i < Ways; ++i)
		{
			const float A = UE_TWO_PI * i / Ways;
			if (Try(Wanted + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R))
			{
				return true;
			}
		}
	}
	return false;
}

ALandmine* ALandmine::Lay(UWorld* World, const FVector& Where, EMineKind Kind)
{
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.Instigator = UGameplayStatics::GetPlayerPawn(World, 0); // whom it kills is the player's kill
	ALandmine* Mine = World->SpawnActor<ALandmine>(StaticClass(), Where, FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), P);
	if (!Mine)
	{
		return nullptr;
	}
	Mine->Kind = Kind;
	if (Kind == EMineKind::Hidden)
	{
		return Mine; // nothing to see, not even for the player
	}
	const FWeaponModelKit Kit = FWeaponModelKit::Load(Mine);
	if (!Kit.IsValid())
	{
		return Mine;
	}
	USceneComponent* Body = NewObject<USceneComponent>(Mine);
	Body->SetupAttachment(Mine->GetRootComponent());
	Body->SetRelativeScale3D(FVector(WeaponModels::DisplayScale));
	Body->RegisterComponent();
	WeaponModels::Build(Mine, Body, EWeapon::Landmines, Kit);
	// The light: on a thin rod beside the plate, over the grass.
	const FVector Rod(-15.f, 0.f, 0.f);
	WeaponModels::AddPart(Mine, Mine->GetRootComponent(), Kit.Cyl, Kit.Black, Rod + FVector(0, 0, MineRules::LightCm * 0.5f), FVector(2.f, 2.f, MineRules::LightCm));
	Mine->Light = NewObject<USceneComponent>(Mine);
	Mine->Light->SetupAttachment(Mine->GetRootComponent());
	Mine->Light->SetRelativeLocation(Rod + FVector(0, 0, MineRules::LightCm));
	Mine->Light->RegisterComponent();
	WeaponModels::AddPart(Mine, Mine->Light, Kit.Sphere, Kind == EMineKind::Mark ? Kit.GreenLight : Kit.RedLight, FVector::ZeroVector, FVector(11.f));
	return Mine;
}

void ALandmine::ShotAlong(UWorld* World, const FVector& From, const FVector& To, float ExtraCm)
{
	if (!World)
	{
		return;
	}
	for (TActorIterator<ALandmine> It(World); It; ++It)
	{
		if (It->Kind != EMineKind::Mark && MineRules::IsShot(It->GetActorLocation(), From, To, ExtraCm, It->Kind == EMineKind::Hidden ? 5.f : MineRules::LightCm))
		{
			It->SetOff();
		}
	}
}

void ALandmine::BlastNear(UWorld* World, const FVector& Center, float WithinCm)
{
	if (!World)
	{
		return;
	}
	for (TActorIterator<ALandmine> It(World); It; ++It)
	{
		if (It->Kind != EMineKind::Mark && FVector::DistSquared(It->GetActorLocation(), Center) <= FMath::Square(WithinCm))
		{
			It->SetOff(MineRules::ChainSeconds);
		}
	}
}

TArray<const ALandmine*> ALandmine::All(const UWorld* World)
{
	TArray<const ALandmine*> Out;
	for (TActorIterator<ALandmine> It(World); It; ++It)
	{
		if (!It->bExploded && It->Kind != EMineKind::Mark)
		{
			Out.Add(*It);
		}
	}
	return Out;
}

TArray<const ALandmine*> ALandmine::Marks(const UWorld* World)
{
	TArray<const ALandmine*> Out;
	for (TActorIterator<ALandmine> It(World); It; ++It)
	{
		if (It->Kind == EMineKind::Mark)
		{
			Out.Add(*It);
		}
	}
	return Out;
}

void ALandmine::RemoveAll(UWorld* World)
{
	for (TActorIterator<ALandmine> It(World); It; ++It)
	{
		It->Destroy();
	}
}

void ALandmine::SetOff(float Seconds)
{
	if (!bExploded && (FuseLeft < 0.f || Seconds < FuseLeft))
	{
		FuseLeft = Seconds; // (goes off in Tick: whoever shot at it is still busy with that shot)
	}
}

ACharacter* ALandmine::SteppedOnBy() const
{
	const FVector Mine = GetActorLocation();
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && !It->IsCarried() && LandmineLocal::StandsOn(**It, Mine))
		{
			return *It;
		}
	}
	for (ACharacter* Friend : LandmineLocal::Friends(GetWorld()))
	{
		if (LandmineLocal::StandsOn(*Friend, Mine))
		{
			return Friend;
		}
	}
	return nullptr;
}

void ALandmine::TickHidden(float DeltaSeconds)
{
	if (!bClicked)
	{
		if (ACharacter* Who = SteppedOnBy())
		{
			bClicked = true;
			SinceClick = 0.f;
			Stepper = Who;
			ClickedAt = FVector2D(Who->GetActorLocation());
			if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
			{
				Audio->PlayMineClick(GetActorLocation());
			}
			UE_LOG(LogLandmine, Log, TEXT("Landmine clicked under %s"), *Who->GetName());
		}
		return;
	}
	SinceClick += DeltaSeconds;
	const ACharacter* Who = Stepper.Get();
	const AEnemyBase* Enemy = Cast<AEnemyBase>(Who);
	const bool bStillOnIt = Who && !(Enemy && (Enemy->IsDead() || Enemy->IsCarried())) && LandmineLocal::StandsOn(*Who, GetActorLocation())
		&& FVector2D::Distance(FVector2D(Who->GetActorLocation()), ClickedAt) < MineRules::NextStepCm;
	if (!bStillOnIt && SinceClick >= MineRules::ClickSeconds)
	{
		SetOff();
	}
}

void ALandmine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bExploded)
	{
		return;
	}
	Age += DeltaSeconds;
	if (Kind == EMineKind::Hidden)
	{
		TickHidden(DeltaSeconds);
	}
	else if (Kind == EMineKind::Visible && FuseLeft < 0.f && SteppedOnBy())
	{
		FuseLeft = 0.f;
	}
	if (FuseLeft >= 0.f)
	{
		FuseLeft -= DeltaSeconds;
		if (FuseLeft <= 0.f)
		{
			Explode();
		}
		return;
	}
	if (Light)
	{
		const bool bOn = FMath::Fmod(Age, 1.f) < 0.7f;
		if (Light->IsVisible() != bOn)
		{
			Light->SetVisibility(bOn, true);
		}
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
		{
			Light->SetWorldScale3D(FVector(MineRules::LightScale(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()))));
		}
	}
}

void ALandmine::Explode()
{
	bExploded = true;
	UWorld* World = GetWorld();
	const FVector Center = GetActorLocation() + FVector(0, 0, 15.f);
	SetActorHiddenInGame(true);
	SetLifeSpan(1.f);
	auto CountEnemies = [&]() { int32 N = 0; for (TActorIterator<AEnemyBase> It(World); It; ++It) { N += !It->IsDead(); } return N; };
	const int32 Before = CountEnemies();
	// (The mine itself is the causer, not the player: that would be "your own explosive", which only wounds.)
	const APawn* Layer = GetInstigator();
	AExplosive::Blast(World, Center, MineRules::KillCm, SpecialRules::InstantKillDamage, this, Layer ? Layer->GetController() : nullptr);
	if (AShotEffects* Fx = AShotEffects::Get(World))
	{
		Fx->SpawnLandmineBlast(Center, MineRules::KillCm);
	}
	AFPSCharacter::ShakeViews(World, Center, 0.7f);
	for (ACharacter* Friend : LandmineLocal::Friends(World))
	{
		AFPSCharacter* Player = Cast<AFPSCharacter>(Friend);
		if (LandmineLocal::DistanceToBody(*Friend, Center) <= MineRules::KillCm && Cover::BlastReaches(World, Center, Friend))
		{
			if (Player)
			{
				Player->KilledByLandmine(Center, false);
			}
			else
			{
				UGameplayStatics::ApplyDamage(Friend, SpecialRules::InstantKillDamage, nullptr, this, UDamageType::StaticClass());
			}
		}
	}
	UE_LOG(LogLandmine, Log, TEXT("Landmine blew up: %d enemies killed"), Before - CountEnemies());
}
