#include "World/ChickenHutWalk.h"

#include "Algo/Reverse.h"
#include "World/LakeTerrain.h"

namespace ChickenHutWalk
{
	FLegPose SolveLeg(const FVector& T)
	{
		using namespace ChickenHutRules;
		const float L1 = ThighLength();
		const float L2 = ShinLength();
		// Swing the leg's plane sideways (about the hut's Y axis) so it contains the target, then solve in that plane.
		const float Phi = FMath::Atan2(-T.X, -T.Z);
		const FQuat Plane(FVector::YAxisVector, Phi);
		const FVector P = Plane.UnrotateVector(T);
		float D = FMath::Sqrt(P.Y * P.Y + P.Z * P.Z);
		FLegPose Out;
		Out.bReached = D <= L1 + L2 - 1e-3f;
		D = FMath::Clamp(D, FMath::Abs(L1 - L2) + 0.01f, L1 + L2 - 1e-3f);
		const float Base = FMath::Atan2(P.Z, P.Y);
		const float A = FMath::Acos(FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f));
		// Knee towards the back (-Y), like the model's rest pose.
		const float ThighAng = Base - A;
		const FVector2D Knee(L1 * FMath::Cos(ThighAng), L1 * FMath::Sin(ThighAng));
		const FVector2D Ankle(D * FMath::Cos(Base), D * FMath::Sin(Base));
		const FVector2D Shin = Ankle - Knee;
		const float ShinAng = FMath::Atan2(Shin.Y, Shin.X);
		const float RestThigh = FMath::Atan2(HipToKnee().Z, HipToKnee().Y);
		const float RestShin = FMath::Atan2(KneeToAnkle().Z, KneeToAnkle().Y);
		const float AT = ThighAng - RestThigh;
		const float AS = ShinAng - RestShin;
		Out.Hip = Plane * FQuat(FVector::XAxisVector, AT);
		Out.Knee = FQuat(FVector::XAxisVector, AS - AT);
		Out.Shin = Out.Hip * Out.Knee;
		return Out;
	}

	FVector AnkleOf(const FLegPose& Pose)
	{
		return Pose.Hip.RotateVector(ChickenHutRules::HipToKnee()) + Pose.Shin.RotateVector(ChickenHutRules::KneeToAnkle());
	}

	// ------------------------------------------------------------------ route

	FHutRoute FHutRoute::Make(const FLakeTerrain& Terrain)
	{
		using namespace ChickenHutRules;
		FHutRoute R;
		const FLakeTerrain::FFrame F = Terrain.HutFrame();
		const float Theta0 = Terrain.YardAngle + AngleFromYard;
		TArray<FVector2D> Out;
		for (int32 K = 0; K <= WalkPoints; ++K)
		{
			// Away from the stair (which runs down the hut's +X = round the lake the other way).
			Out.Add(K == 0 ? F.Origin : Terrain.PointAt(Theta0 - WalkAngle * K / WalkPoints, HutShoreMetres));
		}
		TArray<FVector2D> Back = Out;
		Algo::Reverse(Back);
		const float DockYaw = F.YawDegrees();
		auto Rest = [&R](float S, bool bDocked) { FStage St; St.Phase = EPhase::Rest; St.Seconds = S; St.bDocked = bDocked; R.Stages.Add(St); };
		auto Turn = [&R](float Y) { FStage St; St.Phase = EPhase::Turn; St.Yaw = Y; R.Stages.Add(St); };
		auto Walk = [&R](const TArray<FVector2D>& P) { FStage St; St.Phase = EPhase::Walk; St.Path = P; R.Stages.Add(St); };
		Rest(DockRestSeconds, true);
		Turn(YawFacing(Out[1] - Out[0]));
		Walk(Out);
		Rest(FarRestSeconds, false);
		Turn(YawFacing(Back[1] - Back[0]));
		Walk(Back);
		Turn(DockYaw);
		R.Pos = F.Origin;
		R.Yaw = DockYaw;
		R.Begin(0);
		return R;
	}

	void FHutRoute::Begin(int32 NewIndex)
	{
		Index = Stages.Num() > 0 ? NewIndex % Stages.Num() : 0;
		StageTime = 0.f;
		Dist = 0.f;
	}

	bool FHutRoute::IsDocked() const
	{
		return Stages.IsValidIndex(Index) && Stages[Index].Phase == EPhase::Rest && Stages[Index].bDocked;
	}

	bool FHutRoute::IsMoving() const
	{
		return Stages.IsValidIndex(Index) && Stages[Index].Phase != EPhase::Rest;
	}

	void FHutRoute::Advance(float Dt)
	{
		Time += Dt;
		for (int32 Guard = 0; Dt > 1e-6f && Stages.Num() > 0 && Guard < 16; ++Guard)
		{
			const FStage& S = Stages[Index];
			if (S.Phase == EPhase::Rest)
			{
				const float Len = (S.bDocked && bFirstRest) ? FirstRestSeconds : S.Seconds;
				const float Use = FMath::Min(Dt, Len - StageTime);
				StageTime += Use;
				Dt -= Use;
				if (StageTime >= Len - 1e-6f)
				{
					bFirstRest = false;
					Begin(Index + 1);
				}
			}
			else if (S.Phase == EPhase::Turn)
			{
				const float Diff = FMath::FindDeltaAngleDegrees(Yaw, S.Yaw);
				const float Step = TurnSpeed * Dt;
				if (FMath::Abs(Diff) <= Step)
				{
					Yaw = S.Yaw;
					Dt -= FMath::Abs(Diff) / TurnSpeed;
					Begin(Index + 1);
				}
				else
				{
					Yaw = FRotator::NormalizeAxis(Yaw + FMath::Sign(Diff) * Step);
					Dt = 0.f;
				}
			}
			else
			{
				float Total = 0.f;
				for (int32 I = 1; I < S.Path.Num(); ++I)
				{
					Total += FVector2D::Distance(S.Path[I - 1], S.Path[I]);
				}
				const float Use = FMath::Min(Dt, (Total - Dist) / WalkSpeed);
				Dist += Use * WalkSpeed;
				Dt -= Use;
				// Where along the path, and which way it runs there.
				float Left = Dist;
				FVector2D Dir = S.Path.Num() > 1 ? (S.Path[1] - S.Path[0]).GetSafeNormal() : FVector2D(0.f, 1.f);
				Pos = S.Path.Last();
				for (int32 I = 1; I < S.Path.Num(); ++I)
				{
					const float Seg = FVector2D::Distance(S.Path[I - 1], S.Path[I]);
					Dir = (S.Path[I] - S.Path[I - 1]).GetSafeNormal();
					if (Left <= Seg)
					{
						Pos = S.Path[I - 1] + Dir * Left;
						break;
					}
					Left -= Seg;
				}
				// Face along the path (gently: the corners are only a degree or two).
				const float Want = YawFacing(Dir);
				const float Diff = FMath::FindDeltaAngleDegrees(Yaw, Want);
				Yaw = FRotator::NormalizeAxis(Yaw + FMath::Clamp(Diff, -TurnSpeed * Use, TurnSpeed * Use));
				if (Dist >= Total - 1e-4f)
				{
					Pos = S.Path.Last();
					Begin(Index + 1);
				}
			}
		}
	}

	// ------------------------------------------------------------------ gait

	FVector2D FHutGait::Neutral(int32 I, const FVector2D& Pos, float YawDeg)
	{
		using namespace ChickenHutRules;
		const FVector Rest = HipToKnee() + KneeToAnkle();
		return ToWorld(Pos, YawDeg, FVector2D((I == 0 ? -1.f : 1.f) * HipX, HipY + Rest.Y));
	}

	void FHutGait::Reset(const FVector2D& Pos, float YawDeg, TFunctionRef<float(const FVector2D&)> Ground)
	{
		float Sum = 0.f;
		for (int32 I = 0; I < 2; ++I)
		{
			FFoot& F = Feet[I];
			const FVector2D N = Neutral(I, Pos, YawDeg);
			F = FFoot();
			F.Planted = FVector(N.X, N.Y, Ground(N));
			F.PlantedYaw = YawDeg;
			F.Pos = F.Planted;
			F.Yaw = YawDeg;
			Sum += F.Planted.Z;
		}
		BodyHeight = Sum * 0.5f;
		LastPos = Pos;
		Velocity = FVector2D::ZeroVector;
		WalkBlend = 0.f;
		NextFoot = 0; // the same walk replays the same steps after a Reset
	}

	void FHutGait::Update(float Dt, const FVector2D& Pos, float YawDeg, TFunctionRef<float(const FVector2D&)> Ground)
	{
		if (Dt <= 0.f)
		{
			return;
		}
		const FVector2D V = (Pos - LastPos) / Dt;
		LastPos = Pos;
		Velocity = FMath::Lerp(Velocity, V, FMath::Min(1.f, Dt * 4.f));
		const bool bTurning = FMath::Abs(FMath::FindDeltaAngleDegrees(Feet[0].PlantedYaw, YawDeg)) > 1.f
			|| FMath::Abs(FMath::FindDeltaAngleDegrees(Feet[1].PlantedYaw, YawDeg)) > 1.f;
		const bool bMoving = Velocity.Size() > 0.05f;
		WalkBlend = FMath::FInterpConstantTo(WalkBlend, (bMoving || bTurning) ? 1.f : 0.f, Dt, 1.2f);

		// Feet in the air: along an arc to where they come down.
		for (FFoot& F : Feet)
		{
			if (!F.IsSwinging())
			{
				continue;
			}
			F.SwingT += Dt / SwingSeconds;
			if (F.SwingT >= 1.f)
			{
				F.SwingT = -1.f;
				F.Planted = F.To;
				F.PlantedYaw = F.ToYaw;
				F.Pos = F.Planted;
				F.Yaw = F.PlantedYaw;
				F.Curl = 0.f;
				continue;
			}
			const float S = FMath::SmoothStep(0.f, 1.f, F.SwingT);
			F.Pos = FMath::Lerp(F.From, F.To, S) + FVector(0.f, 0.f, FMath::Sin(UE_PI * F.SwingT) * LiftMetres);
			F.Yaw = F.FromYaw + FMath::FindDeltaAngleDegrees(F.FromYaw, F.ToYaw) * S;
			F.Curl = FMath::Sin(UE_PI * F.SwingT);
		}

		// One foot at a time: lift the one furthest from where it should stand (a little ahead when walking).
		if (!Feet[0].IsSwinging() && !Feet[1].IsSwinging())
		{
			const float Trigger = bMoving ? StepTriggerWalking : StepTriggerStill;
			int32 Best = INDEX_NONE;
			float BestErr = 0.f;
			FVector2D BestTarget = FVector2D::ZeroVector;
			for (int32 K = 0; K < 2; ++K)
			{
				const int32 I = (NextFoot + K) % 2;
				const FVector2D Target = Neutral(I, Pos, YawDeg) + Velocity * LeadSeconds;
				const float Err = FVector2D::Distance(FVector2D(Feet[I].Planted), Target);
				const float YawErr = FMath::Abs(FMath::FindDeltaAngleDegrees(Feet[I].PlantedYaw, YawDeg));
				const float Score = FMath::Max(Err / Trigger, YawErr / StepTriggerYaw);
				if (Score > 1.f && Score > BestErr + (K == 0 ? 0.f : 0.25f))
				{
					Best = I;
					BestErr = Score;
					BestTarget = Target;
				}
			}
			if (Best != INDEX_NONE)
			{
				FFoot& F = Feet[Best];
				F.From = F.Planted;
				F.FromYaw = F.PlantedYaw;
				F.To = FVector(BestTarget.X, BestTarget.Y, Ground(BestTarget));
				F.ToYaw = YawDeg;
				F.SwingT = 0.f;
				NextFoot = 1 - Best;
			}
		}

		// The body rides on the ground between the feet, lower while walking, dipping as a foot swings.
		float Ground2 = 0.f;
		float Dip = 0.f;
		for (const FFoot& F : Feet)
		{
			Ground2 += F.IsSwinging() ? FMath::Lerp(F.From.Z, F.To.Z, F.SwingT) : F.Planted.Z;
			Dip = FMath::Max(Dip, F.IsSwinging() ? FMath::Sin(UE_PI * F.SwingT) : 0.f);
		}
		const float Target = Ground2 * 0.5f - WalkBlend * (WalkCrouch + 0.12f * Dip);
		BodyHeight = FMath::FInterpTo(BodyHeight, Target, Dt, 4.f);
	}
}
