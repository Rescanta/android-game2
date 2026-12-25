#include "Game/Cover.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace CoverLocal
{
	/** Creatures and people: their capsules (Pawn) and hitboxes (WorldDynamic) are looked through. */
	FCollisionResponseParams WorldOnly()
	{
		FCollisionResponseParams R(ECR_Block);
		R.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		R.CollisionResponse.SetResponse(ECC_WorldDynamic, ECR_Ignore);
		return R;
	}
}

bool Cover::IsBlocked(const UWorld* World, const FVector& From, const FVector& To, const AActor* Ignore)
{
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(Cover), false, Ignore);
	return World && World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params, CoverLocal::WorldOnly());
}

bool Cover::CanReach(const AActor* Attacker, const AActor* Victim)
{
	if (!Attacker || !Victim)
	{
		return false;
	}
	const FVector A = Attacker->GetActorLocation(), V = Victim->GetActorLocation();
	const float Half = Attacker->GetSimpleCollisionHalfHeight();
	const float Bottom = A.Z - FMath::Max(0.f, Half - 30.f), Top = A.Z + Half;
	const APawn* Pawn = Cast<APawn>(Victim);
	for (const FVector& To : { V, Pawn ? Pawn->GetPawnViewLocation() : V })
	{
		// (Up to a little over the attacker's own head: a big victim is hit where it can be reached.)
		const FVector At(To.X, To.Y, FMath::Min(To.Z, FMath::Max(Top + 60.f, V.Z - Victim->GetSimpleCollisionHalfHeight() + 30.f)));
		if (!IsBlocked(Attacker->GetWorld(), FVector(A.X, A.Y, FMath::Clamp(At.Z, Bottom, Top)), At, Attacker))
		{
			return true;
		}
	}
	return false;
}

FVector Cover::ClearStart(const AActor* Shooter, const FVector& Start, float RadiusCm)
{
	const UWorld* World = Shooter ? Shooter->GetWorld() : nullptr;
	if (!World)
	{
		return Start;
	}
	const FVector L = Shooter->GetActorLocation();
	const float Half = Shooter->GetSimpleCollisionHalfHeight();
	const FVector Body(L.X, L.Y, FMath::Clamp(Start.Z, L.Z - Half, L.Z + Half));
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(CoverStart), false, Shooter);
	if (!World->SweepSingleByChannel(Hit, Body, Start, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(FMath::Max(RadiusCm, 1.f)), Params, CoverLocal::WorldOnly()))
	{
		return Start;
	}
	return Hit.bStartPenetrating ? Body : FVector(Hit.Location) - (Start - Body).GetSafeNormal() * 2.f;
}

bool Cover::BlastReaches(const UWorld* World, const FVector& Center, const AActor* Victim)
{
	if (!World || !Victim)
	{
		return false;
	}
	// From the charge itself and from a little above it (not through a ceiling).
	TArray<FVector, TInlineAllocator<3>> From = { Center };
	for (const float Up : { 40.f, 100.f })
	{
		const FVector High = Center + FVector(0, 0, Up);
		if (!IsBlocked(World, Center, High))
		{
			From.Add(High);
		}
	}
	auto Reaches = [&](const FVector& To)
	{
		return From.ContainsByPredicate([&](const FVector& F) { return !IsBlocked(World, F, To); });
	};
	const FVector L = Victim->GetActorLocation();
	if (Reaches(L) || Reaches(L + FVector(0, 0, Victim->GetSimpleCollisionHalfHeight() * 0.8f)))
	{
		return true;
	}
	// Any other part sticking out (a wing, a snake's tail).
	bool bAny = false;
	Victim->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* P)
	{
		bAny = bAny || (P->IsRegistered() && P->IsCollisionEnabled() && Reaches(P->Bounds.Origin));
	});
	return bAny;
}
