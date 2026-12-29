#include "Enemy/EnemyNav.h"

#include "World/LakeCastleNav.h"

namespace EnemyNavLocal
{
	/** Within this of its middle a walker minds the castle across the lake (its walls reach 27 m). */
	constexpr float LakeCastleNear = 60.f;

	/** The big castle across the lake stands in the straight ways there: round its walls to Next, or to a gate if To is inside. */
	FVector2D RoundLakeCastle(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To, const FVector2D& Next)
	{
		if (!Terrain.HasLakeCastle())
		{
			return Next;
		}
		const FLakeTerrain::FFrame Frame = Terrain.LakeCastleFrame();
		if (FVector2D::DistSquared(Frame.Origin, From) > FMath::Square(LakeCastleNear))
		{
			return Next;
		}
		const FVector2D Me = Frame.ToLocal(From), Goal = Frame.ToLocal(To);
		if (LakeCastleNav::IsIndoors(Me))
		{
			return Next; // (which storey? AEnemyBase::RouteThroughLakeCastle knows)
		}
		const FVector2D P = LakeCastleNav::WalkPoint(FVector(Me, 0.f), FVector(LakeCastleNav::IsIndoors(Goal) ? Goal : Frame.ToLocal(Next), 0.f));
		return Frame.ToWorld(P.X, P.Y);
	}
}

bool EnemyNav::IsDryLine(const FLakeTerrain& Terrain, const FVector2D& A, const FVector2D& B)
{
	const float Len = FVector2D::Distance(A, B);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / 3.f));
	for (int32 i = 0; i <= Steps; ++i)
	{
		const FVector2D P = FMath::Lerp(A, B, float(i) / Steps);
		if (Terrain.Height(P.X, P.Y) < 0.05f)
		{
			return false;
		}
	}
	return true;
}

float EnemyNav::AngleOf(const FLakeTerrain& Terrain, const FVector2D& P)
{
	return FMath::Atan2(P.Y / Terrain.LakeRadiusY, P.X / Terrain.LakeRadiusX);
}

FVector2D EnemyNav::NextWaypoint(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To, bool bMayWade)
{
	if (IsDryLine(Terrain, From, To))
	{
		return EnemyNavLocal::RoundLakeCastle(Terrain, From, To, To);
	}
	const float A = AngleOf(Terrain, From);
	float Delta = AngleOf(Terrain, To) - A;
	while (Delta > UE_PI) Delta -= UE_TWO_PI;
	while (Delta < -UE_PI) Delta += UE_TWO_PI;
	if (bMayWade && Terrain.Height(To.X, To.Y) < 0.05f && (FMath::Abs(Delta) < WadeWithinRad || Terrain.Height(From.X, From.Y) < 0.05f))
	{
		return To;
	}
	const float Step = FMath::Sign(Delta) * FMath::Min(FMath::Abs(Delta), 0.22f);
	const float Theta = A + Step;
	const FVector2D Shore = Terrain.ShorePoint(Theta);
	const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
	return EnemyNavLocal::RoundLakeCastle(Terrain, From, To, Shore + In * Terrain.PathOffset(Theta));
}

FVector2D EnemyNav::PierWaypoint(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To, bool bOnDeck)
{
	const FVector2D Shore = Terrain.ShorePoint(Terrain.YardAngle + FLakeTerrain::PierAngleOffset), In = Terrain.InlandNormal(Shore.X, Shore.Y);
	const FVector2D Start = Shore + In * (FLakeTerrain::PierInlandMetres + 1.5f);
	const FVector2D Me = From - Start;
	const float Along = -FVector2D::DotProduct(Me, In), Beside = FMath::Abs(FVector2D::DotProduct(Me, FVector2D(In.Y, -In.X)));
	if (bOnDeck || (Beside < 0.6f && Along > -1.5f && Along < 2.5f))
	{
		return To;
	}
	return NextWaypoint(Terrain, From, Start, true);
}
