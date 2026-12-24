#include "Enemy/FireBreath.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

FFireBreath::FOutput FFireBreath::Update(float DeltaSeconds, const FEnemySense& In, const FVector& ToVictim)
{
	FOutput Out;
	const FVector Want = ToVictim.GetSafeNormal(UE_SMALL_NUMBER, Aim);
	Timer -= DeltaSeconds;
	switch (State)
	{
	case EState::Ready:
		Rest -= DeltaSeconds;
		if (Rest <= 0.f && In.bPlayerAlive && In.bLineOfSight && ToVictim.Size() < RangeCm)
		{
			State = EState::Inhale;
			Timer = InhaleSeconds;
			Aim = Want;
			Out.bBusy = true;
		}
		break;
	case EState::Inhale:
		Out.bBusy = true;
		Aim = Want;
		if (!In.bPlayerAlive)
		{
			State = EState::Ready;
			Rest = 1.f;
		}
		else if (Timer <= 0.f)
		{
			State = EState::Breathe;
			Timer = BreatheSeconds;
			BurnTimer = 0.25f; // the flames need a moment to get there
			Out.bStarted = true;
		}
		break;
	case EState::Breathe:
	{
		Out.bBusy = true;
		// The jet swings after its victim, no faster than this.
		const float Off = FMath::Acos(FMath::Clamp(FVector::DotProduct(Aim, Want), -1.f, 1.f));
		const float Step = FMath::DegreesToRadians(TurnDegPerSecond) * DeltaSeconds;
		Aim = Off <= Step ? Want : FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Aim, Want), Step / Off).RotateVector(Aim).GetSafeNormal();
		BurnTimer -= DeltaSeconds;
		if (BurnTimer <= 0.f)
		{
			BurnTimer += BurnEverySeconds;
			Out.bBurn = IsInJet(Aim, ToVictim);
		}
		if (Timer <= 0.f)
		{
			State = EState::Ready;
			Rest = RestSeconds;
		}
		break;
	}
	}
	return Out;
}

float FFireBreath::Glow() const
{
	return State == EState::Breathe ? 1.f : State == EState::Inhale ? FMath::Clamp(1.f - Timer / InhaleSeconds, 0.f, 1.f) : 0.f;
}

bool FFireBreath::IsInJet(const FVector& Aim, const FVector& ToVictim)
{
	const float Along = FVector::DotProduct(Aim, ToVictim);
	if (Along < 0.f || Along > ReachCm)
	{
		return false;
	}
	const float Aside = (ToVictim - Aim * Along).Size();
	return Aside < Along * FMath::Tan(FMath::DegreesToRadians(HalfAngleDeg)) + BodyCm;
}

void UFlameJetComponent::Setup()
{
	UStaticMesh* Tongue = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"));
	if (!Tongue || !Emissive || Layers.Num() > 0)
	{
		return;
	}
	const FLinearColor Colors[] = { FLinearColor(1.5f, 0.85f, 0.1f), FLinearColor(1.3f, 0.33f, 0.02f), FLinearColor(0.7f, 0.07f, 0.01f) };
	TArray<FTransform> Hidden;
	Hidden.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), MaxFlames + 1);
	for (const FLinearColor& Color : Colors)
	{
		UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Emissive, this);
		Mat->SetVectorParameterValue(TEXT("Color"), Color);
		UInstancedStaticMeshComponent* L = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		L->SetupAttachment(this);
		L->SetUsingAbsoluteLocation(true);
		L->SetUsingAbsoluteRotation(true);
		L->SetUsingAbsoluteScale(true);
		L->SetStaticMesh(Tongue);
		L->SetMaterial(0, Mat);
		L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		L->SetGenerateOverlapEvents(false);
		L->SetCastShadow(false);
		L->SetVisibility(false);
		L->RegisterComponent();
		L->AddInstances(Hidden, false, true);
		Layers.Add(L);
	}
}

void UFlameJetComponent::Update(float DeltaSeconds, bool bBlow, const FVector& Mouth, const FVector& Direction, float LengthCm, float Glow01)
{
	for (int32 i = Flames.Num() - 1; i >= 0; --i)
	{
		FFlame& F = Flames[i];
		F.Age += DeltaSeconds;
		F.Left -= F.Vel.Size() * DeltaSeconds;
		if (F.Left <= 0.f && F.Age < F.Life * 0.75f)
		{
			F.Vel = FVector(0.f, 0.f, 120.f); // against a wall: licks up it and dies
			F.Age = F.Life * 0.75f;
			F.Left = 1e6f;
		}
		F.Vel *= FMath::Exp(-DeltaSeconds * 1.1f);
		F.Vel.Z += 260.f * DeltaSeconds; // hot air rises
		F.Pos += F.Vel * DeltaSeconds;
		if (F.Age >= F.Life)
		{
			Flames.RemoveAtSwap(i);
		}
	}
	EmitDebt = bBlow ? EmitDebt + DeltaSeconds * 165.f : 0.f;
	while (EmitDebt >= 1.f)
	{
		EmitDebt -= 1.f;
		if (Flames.Num() >= MaxFlames)
		{
			continue;
		}
		FFlame F;
		const FVector Dir = FMath::VRandCone(Direction, FMath::DegreesToRadians(FFireBreath::HalfAngleDeg * 0.8f));
		F.Vel = Dir * FMath::FRandRange(2100.f, 2700.f);
		F.Age = FMath::FRand() * FMath::Min(DeltaSeconds, 0.03f);
		F.Pos = Mouth + F.Vel * F.Age;
		F.Life = FMath::FRandRange(0.5f, 0.72f);
		F.Size = FMath::FRandRange(45.f, 105.f);
		F.Tone = FMath::FRandRange(-0.2f, 0.22f);
		F.Roll = FMath::FRandRange(-0.35f, 0.35f);
		F.Left = LengthCm;
		Flames.Add(F);
	}
	const bool bShow = Flames.Num() > 0 || Glow01 > 0.f;
	if (bShow != bShown)
	{
		bShown = bShow;
		for (UInstancedStaticMeshComponent* L : Layers)
		{
			L->SetVisibility(bShow);
		}
	}
	if (!bShow || Layers.Num() != 3)
	{
		return;
	}
	TArray<FTransform> Xf[3];
	for (TArray<FTransform>& X : Xf)
	{
		X.Init(FTransform(FQuat::Identity, Mouth, FVector::ZeroVector), MaxFlames + 1);
	}
	for (int32 i = 0; i < Flames.Num(); ++i)
	{
		const FFlame& F = Flames[i];
		const float A = F.Age / F.Life;
		// Small at the lips, billowing out, gone at the end.
		const float Size = F.Size * FMath::Lerp(0.12f, 1.f, FMath::Min(A / 0.65f, 1.f)) * FMath::Min(1.f, (1.f - A) / 0.3f);
		const float Tone = A + F.Tone * FMath::Min(A * 4.f, 1.f);
		// The point runs ahead, waving a little.
		const FVector Ahead = (F.Vel.GetSafeNormal() + FVector(0.f, 0.f, 0.25f * A) + FVector::CrossProduct(Direction, FVector::UpVector) * F.Roll * A).GetSafeNormal();
		const float Wide = FMath::Max(Size, 1.f) / 100.f;
		Xf[Tone < 0.36f ? 0 : Tone < 0.72f ? 1 : 2][i] = FTransform(FRotationMatrix::MakeFromZ(Ahead).ToQuat(), F.Pos, FVector(Wide * 0.8f, Wide * 0.8f, Wide * 2.1f));
	}
	Xf[bBlow ? 0 : 1][MaxFlames] = FTransform(FRotationMatrix::MakeFromZ(Direction).ToQuat(), Mouth, FVector(0.14f, 0.14f, 0.3f) * Glow01);
	for (int32 i = 0; i < 3; ++i)
	{
		Layers[i]->BatchUpdateInstancesTransforms(0, Xf[i], true, true, true);
	}
}
