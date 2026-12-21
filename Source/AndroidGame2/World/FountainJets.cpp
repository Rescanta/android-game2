#include "World/FountainJets.h"

FVector FountainJetRules::PourPoint(int32 Stream, float T, float RimZ0Cm, float RimZ1Cm)
{
	const float Ang = UE_HALF_PI * Stream + UE_PI * 0.25f;
	const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
	// Same 3 points as the drawn arcs (LakeWorldCastle): lip -> bend -> pool.
	const FVector2D P0(145.f, RimZ0Cm + 255.f);
	const FVector2D P1(225.f, RimZ0Cm + 215.f);
	const FVector2D P2(275.f, RimZ1Cm - 15.f);
	T = FMath::Clamp(T, 0.f, 1.f);
	// Accelerating fall: ease-in along a quadratic curve through the bend.
	const float U = T * (0.55f + 0.45f * T);
	const FVector2D C = P1; // control point: the bend of the drawn arc (keeps the drop always falling)
	const FVector2D RZ = P0 * FMath::Square(1.f - U) + C * (2.f * U * (1.f - U)) + P2 * FMath::Square(U);
	return FVector(Dir.X * RZ.X, Dir.Y * RZ.X, RZ.Y);
}

FVector FountainJetRules::TopPoint(int32 Index, float T, float RimZ0Cm)
{
	const float Ang = (UE_TWO_PI / TopDrops) * Index + 0.3f;
	T = FMath::Clamp(T, 0.f, 1.f);
	const float R = 15.f + 110.f * T;
	const float Z = RimZ0Cm + 345.f + 120.f * T - 210.f * T * T; // up ~0.5 m, then down into the bowl
	return FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, Z);
}

UFountainJetsComponent::UFountainJetsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bUseAsOccluder = false;
	SetMobility(EComponentMobility::Movable);
}

void UFountainJetsComponent::Setup(const FVector& CenterWorld, float RimZ0Cm, float RimZ1Cm)
{
	Center = CenterWorld;
	RimZ0 = RimZ0Cm;
	RimZ1 = RimZ1Cm;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	SetWorldTransform(FTransform::Identity);
	ClearInstances();
	Xf.SetNum(FountainJetRules::Total);
	Place(0.f);
	AddInstances(Xf, false, true);
}

void UFountainJetsComponent::Place(float Time)
{
	using namespace FountainJetRules;
	int32 I = 0;
	for (int32 S = 0; S < Streams; ++S)
	{
		for (int32 D = 0; D < DropsPerStream; ++D)
		{
			const float T = FMath::Frac(Time / PourSeconds + (D + 0.37f * S) / DropsPerStream);
			const float Size = 0.085f + 0.02f * FMath::Sin(D * 2.1f + S);
			Xf[I++] = FTransform(FQuat::Identity, Center + PourPoint(S, T, RimZ0, RimZ1), FVector(Size, Size, Size * 1.5f));
		}
	}
	for (int32 D = 0; D < TopDrops; ++D)
	{
		const float T = FMath::Frac(Time / TopSeconds + D * 0.61f);
		Xf[I++] = FTransform(FQuat::Identity, Center + TopPoint(D, T, RimZ0), FVector(0.07f));
	}
}

void UFountainJetsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Xf.Num() != FountainJetRules::Total || GetInstanceCount() != Xf.Num())
	{
		return;
	}
	Clock = FMath::Fmod(Clock + DeltaTime, 1000.f);
	// Skip work when nobody has seen the fountain lately (off-screen / behind the keep).
	if (GetWorld() && GetWorld()->GetTimeSeconds() - GetLastRenderTimeOnScreen() > 0.5f)
	{
		return;
	}
	Place(Clock);
	BatchUpdateInstancesTransforms(0, Xf, true, true, false);
}
