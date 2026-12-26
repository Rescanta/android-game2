#include "Enemy/FireBreath.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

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

float FFireBreath::MouthOpen() const
{
	const float Open = State == EState::Breathe ? 1.f : State == EState::Inhale ? Glow() / MouthOpenedBy
		: Rest > RestSeconds - MouthShutSeconds ? (Rest - RestSeconds + MouthShutSeconds) / MouthShutSeconds : 0.f;
	return FMath::SmoothStep(0.f, 1.f, Open);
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

namespace FlamePictures
{
	constexpr int32 Columns = 8, Rows = 4, Frames = Columns * Rows; // T_Flame (tools/art/flame_texture.py)
	constexpr float PerSecond = 26.f;
	constexpr int32 NumQuads = UFlameJetComponent::MaxFlames + UFlameJetComponent::HeadFlames + 1;

	/** Corner (U across, V from the flame's foot 0 to its tip 1) of a frame's cell. */
	FVector2D Corner(int32 Frame, float U, float V)
	{
		const int32 F = ((Frame % Frames) + Frames) % Frames;
		constexpr float Edge = 0.012f; // (the next cell must not show)
		return FVector2D((F % Columns + FMath::Lerp(Edge, 1.f - Edge, U)) / Columns, (F / Columns + FMath::Lerp(1.f - Edge, Edge, V)) / Rows);
	}

	/**
	 * The burning head: where each flame stands (from the top of the neck, X = where it looks), how tall it is, cm, and how
	 * strong: all of it burns, from the jaw up; what burns in front of the face is thinner, so the eyes and teeth show through.
	 */
	struct FHeadFlame { FVector At; float Tall; float Strength = 1.f; };
	const FHeadFlame Head[UFlameJetComponent::HeadFlames] = {
		{ FVector(2.f, 0.f, 27.f), 96.f }, { FVector(-8.f, 9.f, 24.f), 81.f }, { FVector(-8.f, -9.f, 24.f), 86.f }, { FVector(-15.f, 2.f, 14.f), 75.f },
		{ FVector(3.f, 15.f, 22.f), 60.f }, { FVector(3.f, -15.f, 22.f), 56.f }, { FVector(11.f, 6.f, 27.f), 47.f }, { FVector(11.f, -6.f, 27.f), 51.f },
		// All round the jaw...
		{ FVector(27.f, 8.f, -11.f), 50.f, 0.7f }, { FVector(27.f, -8.f, -11.f), 53.f, 0.7f }, { FVector(18.f, 21.f, -10.f), 60.f, 0.9f }, { FVector(18.f, -21.f, -10.f), 57.f, 0.9f },
		{ FVector(2.f, 26.f, -7.f), 64.f }, { FVector(2.f, -26.f, -7.f), 67.f }, { FVector(-15.f, 18.f, -6.f), 64.f }, { FVector(-15.f, -18.f, -6.f), 61.f }, { FVector(-23.f, 0.f, -6.f), 68.f },
		// ... and round the cheeks, the forehead and the back of the head.
		{ FVector(26.f, 13.f, 9.f), 52.f, 0.65f }, { FVector(26.f, -13.f, 9.f), 49.f, 0.65f }, { FVector(26.f, 0.f, 20.f), 56.f, 0.8f }, { FVector(6.f, 26.f, 11.f), 62.f }, { FVector(6.f, -26.f, 11.f), 65.f },
		{ FVector(-17.f, 15.f, 11.f), 66.f }, { FVector(-17.f, -15.f, 11.f), 64.f },
		{ FVector(24.f, 20.f, 5.f), 56.f, 0.8f }, { FVector(24.f, -20.f, 5.f), 58.f, 0.8f }, { FVector(18.f, 2.f, 37.f), 56.f, 0.85f },
	};
}

void UFlameJetComponent::Setup()
{
	UMaterialInterface* Fire = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Flame.M_Flame"));
	if (!Fire || Mesh)
	{
		return;
	}
	Mesh = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	Mesh->SetupAttachment(this);
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->RegisterComponent();
	const int32 N = FlamePictures::NumQuads * 4;
	TArray<FVector> V, Normals;
	V.Init(FVector::ZeroVector, N);
	Normals.Init(FVector::UpVector, N);
	TArray<FVector2D> UV;
	UV.Init(FVector2D::ZeroVector, N);
	TArray<FLinearColor> Colors;
	Colors.Init(FLinearColor(0, 0, 0, 0), N);
	TArray<int32> Tris;
	for (int32 q = 0; q < N; q += 4)
	{
		Tris.Append({ q, q + 2, q + 1, q + 1, q + 2, q + 3 });
	}
	Mesh->CreateMeshSection_LinearColor(0, V, Tris, Normals, UV, UV, UV, UV, Colors, TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, Fire);
}

void UFlameJetComponent::Update(float DeltaSeconds, bool bBlow, const FVector& Mouth, const FVector& Direction, float LengthCm, float Glow01)
{
	Clock += DeltaSeconds;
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
	EmitDebt = bBlow ? EmitDebt + DeltaSeconds * 150.f : 0.f;
	while (EmitDebt >= 1.f)
	{
		EmitDebt -= 1.f;
		if (Flames.Num() >= MaxFlames)
		{
			continue;
		}
		FFlame F;
		const FVector Dir = FMath::VRandCone(Direction, FMath::DegreesToRadians(FFireBreath::HalfAngleDeg * 0.95f));
		F.Vel = Dir * FMath::FRandRange(2100.f, 2700.f);
		F.Age = FMath::FRand() * FMath::Min(DeltaSeconds, 0.03f);
		F.Pos = Mouth + F.Vel * F.Age;
		F.Life = FMath::FRandRange(0.5f, 0.68f);
		F.Size = FMath::FRandRange(280.f, 430.f);
		F.Tone = FMath::FRandRange(-0.2f, 0.2f);
		F.Frame = FMath::FRand() * FlamePictures::Frames;
		F.Left = LengthCm;
		Flames.Add(F);
	}
	if (!Mesh)
	{
		return;
	}
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Eye = Cam ? Cam->GetCameraLocation() : Mouth + Direction * 1000.f;
	TArray<FQuad> Quads;
	for (const FFlame& F : Flames)
	{
		const float A = F.Age / F.Life;
		FQuad Q;
		// Thin at the lips, billowing out; its tip runs ahead and turns up as it slows.
		const float Tall = F.Size * FMath::Lerp(0.26f, 1.f, FMath::Min(A / 0.5f, 1.f));
		Q.Along = (F.Vel.GetSafeNormal() + FVector(0.f, 0.f, 0.45f * A * A)).GetSafeNormal() * Tall;
		Q.Base = F.Pos - Q.Along * FMath::Min(0.35f, FVector::Dist(F.Pos, Mouth) / Tall); // (never starts behind the lips)
		Q.Width = Tall * FMath::Lerp(0.4f, 0.62f, A);
		Q.Frame = F.Frame + F.Age * FlamePictures::PerSecond * 1.3f;
		Q.Hot = 1.f - FMath::Clamp(A * 0.9f + F.Tone, 0.f, 1.f);
		Q.Strength = FMath::Min(1.f, (1.f - A) / 0.35f) * 0.9f;
		Q.bMirror = int32(F.Frame) & 1;
		Quads.Add(Q);
	}
	if (Glow01 > 0.f && !bBlow)
	{
		// Drawing breath: small flames lick out of the open mouth.
		FQuad Q;
		Q.Along = (Direction + FVector(0.f, 0.f, 0.8f)).GetSafeNormal() * 34.f * Glow01;
		Q.Base = Mouth - Direction * 6.f;
		Q.Width = 20.f * Glow01;
		Q.Frame = Clock * FlamePictures::PerSecond * 1.5f;
		Q.Strength = Glow01;
		Quads.Add(Q);
	}
	// The head: flames stand up from it and are blown back as it flies.
	Lean = FMath::VInterpTo(Lean, (-HeadVelocity / 900.f).GetClampedToMaxSize(1.1f), DeltaSeconds, 6.f);
	const float Scale = HeadAt.GetScale3D().X;
	for (int32 i = 0; i < HeadFlames; ++i)
	{
		const FlamePictures::FHeadFlame& H = FlamePictures::Head[i];
		FQuad Q;
		const float Flicker = 1.f + 0.12f * FMath::Sin(Clock * (7.f + i * 1.3f) + i * 2.f);
		const FVector Out = HeadAt.TransformVectorNoScale(FVector(H.At.X * 0.012f, H.At.Y * 0.016f, 0.f));
		Q.Along = (FVector::UpVector + Out + Lean * (H.At.Z > 21.f ? 1.f : 0.4f)).GetSafeNormal() * H.Tall * Scale * Flicker;
		Q.Base = HeadAt.TransformPosition(H.At);
		Q.Width = H.Tall * Scale * 0.72f;
		Q.Frame = Clock * FlamePictures::PerSecond * (0.9f + 0.04f * i) + i * 11.f;
		Q.Hot = 0.8f;
		Q.Strength = H.Strength;
		Q.bMirror = i & 1;
		Quads.Add(Q);
	}
	Draw(Quads, Eye);
}

void UFlameJetComponent::Draw(TArray<FQuad>& Quads, const FVector& Eye)
{
	const FVector Origin = Quads.Last().Base;
	for (FQuad& Q : Quads)
	{
		Q.Depth = FVector::DistSquared(Q.Base + Q.Along * 0.5f, Eye);
	}
	Quads.Sort([](const FQuad& A, const FQuad& B) { return A.Depth > B.Depth; }); // the far ones first
	const int32 N = FlamePictures::NumQuads * 4;
	TArray<FVector> V;
	V.Init(FVector::ZeroVector, N);
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, N);
	TArray<FVector2D> UV0, UV1;
	UV0.Init(FVector2D::ZeroVector, N);
	UV1.Init(FVector2D::ZeroVector, N);
	TArray<FLinearColor> Colors;
	Colors.Init(FLinearColor(0, 0, 0, 0), N);
	for (int32 q = 0; q < Quads.Num() && q < FlamePictures::NumQuads; ++q)
	{
		const FQuad& Q = Quads[q];
		const FVector Middle = Q.Base + Q.Along * 0.5f;
		const FVector View = (Middle - Eye).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		// Turned to the camera round its own length. One that points at (or away from) the camera is seen end-on: then a
		// round puff that burns upwards, not a sliver.
		const float Tall = Q.Along.Size();
		const FVector Axis = Q.Along / FMath::Max(Tall, 1.f);
		const FVector Seen = Axis - View * FVector::DotProduct(Axis, View);
		const float Side = Seen.Size();
		const FVector Up = (FVector::UpVector - View * View.Z).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Tip = (Seen + Up * FMath::Square(1.f - Side) * 0.6f).GetSafeNormal(UE_SMALL_NUMBER, Up);
		const float Length = FMath::Lerp(FMath::Min(Q.Width * 1.6f, Tall), Tall, Side);
		const FVector Across = FVector::CrossProduct(Tip, View).GetSafeNormal() * Q.Width * 0.5f * FMath::Lerp(1.25f, 1.f, Side);
		const FVector Foot = Middle - Tip * Length * 0.5f - Origin;
		const int32 F0 = FMath::FloorToInt32(Q.Frame);
		// (right in front of the eyes it would hide everything)
		const float Near = FMath::Clamp((FMath::Sqrt(Q.Depth) - 60.f) / 220.f, 0.f, 1.f);
		const FLinearColor C(Q.Frame - F0, FMath::Clamp(Q.Hot, 0.f, 1.f), 0.f, FMath::Clamp(Q.Strength, 0.f, 1.f) * Near);
		for (int32 c = 0; c < 4; ++c)
		{
			const float U = c & 1 ? 1.f : 0.f, T = c & 2 ? 1.f : 0.f;
			V[q * 4 + c] = Foot + Tip * Length * T + Across * (U * 2.f - 1.f);
			UV0[q * 4 + c] = FlamePictures::Corner(F0, Q.bMirror ? 1.f - U : U, T);
			UV1[q * 4 + c] = FlamePictures::Corner(F0 + 1, Q.bMirror ? 1.f - U : U, T);
			Colors[q * 4 + c] = C;
		}
	}
	Mesh->SetWorldLocation(Origin);
	Mesh->UpdateMeshSection_LinearColor(0, V, Normals, UV0, UV1, TArray<FVector2D>(), TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
}
