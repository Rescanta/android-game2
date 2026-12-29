#include "Game/CastleSurvivalRules.h"
#include "Game/LevelPlan.h"
#include "Game/GameSettings.h"
#include "Game/SpawnRules.h"
#include "Game/SurvivalRules.h"
#include "World/CastleLayout.h"

namespace CastleSurvivalRules
{
	int32 WaveCount(int32 Wave, float Scale)
	{
		static const int32 First[] = { 3, 5, 6, 7 };
		const int32 I = FMath::Max(1, Wave) - 1;
		return FGameSettings::ScaledCount(I < UE_ARRAY_COUNT(First) ? First[I] : 8, Scale);
	}

	float WaveHealth(bool bBigWings, int32 Wave)
	{
		const float Base = bBigWings ? BigBaseHealth : SmallBaseHealth;
		return Base * SurvivalRules::HealthScale(ScaleLevel(Wave));
	}

	float WaveDamage(bool bBigWings, int32 Wave)
	{
		const float Base = bBigWings ? BigBaseDamage : SmallBaseDamage;
		return SurvivalRules::Damage(Base, ScaleLevel(Wave));
	}

	float GiantHealth()
	{
		return SpawnRules::GiantHealth(GiantHeightMetres) * GiantHealthFactor;
	}

	TArray<FVector> FireFlyer::TakeOffPoints(const FVector& PlayerM)
	{
		using namespace CastleLayout;
		TArray<FVector> Out;
		for (const float X : { YardX0 + 5.f, YardX1 - 5.f })
		{
			for (const float S : { -1.f, 1.f })
			{
				Out.Add(FVector(X, S * 14.f, LowZ + 5.f));
			}
		}
		Out.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared(A, PlayerM) > FVector::DistSquared(B, PlayerM); });
		Out.SetNum(MaxCount);
		return Out;
	}

	TArray<FBriefingLine> DayBriefing(int32 Day, int32 SwiftWaveInDay, float Scale)
	{
		TArray<FBriefingLine> Out;
		const int32 First = FirstWaveOfDay(FMath::Clamp(Day, 1, Days));
		int32 FirstGrabWave = 0;
		auto HP = [](float Health) { return FMath::RoundToInt(Health * LevelPlans::EnemyHealthFactor); }; // what they really have
		for (int32 i = 0; i < WavesPerDay; ++i)
		{
			const int32 Wave = First + i;
			const int32 N = WaveCount(Wave, Scale);
			if (i + 1 == SwiftWaveInDay)
			{
				Out.Add({ FString::Printf(TEXT("Wave %d:  %d SWIFT flyers  -  %d HP, %d damage, 1.5x faster"), i + 1, N,
					HP(SwiftHealth(Wave)), FMath::RoundToInt(SwiftDamage(Wave))), true });
			}
			else
			{
				Out.Add({ FString::Printf(TEXT("Wave %d:  %d flyers  -  small wings %d HP (%d dmg)  /  big wings %d HP (%d dmg)"), i + 1, N,
					HP(WaveHealth(false, Wave)), FMath::RoundToInt(WaveDamage(false, Wave)),
					HP(WaveHealth(true, Wave)), FMath::RoundToInt(WaveDamage(true, Wave))), false });
				if (!FirstGrabWave && WaveHealth(true, Wave) >= Grab::MinMaxHealth)
				{
					FirstGrabWave = i + 1;
				}
			}
			if (IsLastDay(Day) && i + 1 == WavesPerDay)
			{
				Out.Add({ FString::Printf(TEXT("+ the BRUTE WITH THE AXE comes in through the broken gate  -  %d HP, one blow kills, his death wins"),
					HP(BossBrute::Health)), true });
			}
			if (const int32 Fire = FireFlyer::CountOnDay(Day); Fire > 0 && i + 1 == WavesPerDay)
			{
				Out.Add({ FString::Printf(TEXT("+ %s from INSIDE the castle  -  %d HP, keep out of the fire"),
					Fire == 1 ? TEXT("a FIRE BREATHER flies in") : *FString::Printf(TEXT("%d FIRE BREATHERS fly in"), Fire),
					HP(FireFlyer::Health(Wave))), true });
			}
			if (GateBrokenAtDayStart(Day) && i + 1 == GiantArrivesWaveInDay)
			{
				const int32 Giants = GiantCountOnDay(Day);
				Out.Add({ FString::Printf(TEXT("+ %s in through the broken gate  -  %d HP%s, one club hit kills"),
					Giants == 1 ? TEXT("a GIANT comes") : *FString::Printf(TEXT("%d GIANTS come"), Giants),
					HP(GiantHealth()), Giants == 1 ? TEXT("") : TEXT(" each")), true });
			}
			else if (Day == GiantDay && i + 1 == GiantArrivesWaveInDay)
			{
				Out.Add({ FString::Printf(TEXT("+ a GIANT at the gate  -  %d HP, breaks in during wave %d, one club hit kills"),
					HP(GiantHealth()), GiantBreaksWaveInDay), true });
			}
		}
		if (FirstGrabWave)
		{
			Out.Add({ FString::Printf(TEXT("From wave %d: big-winged flyers can GRAB you and throw you off the castle"),
				FirstGrabWave), true });
		}
		return Out;
	}

	FVector2D GiantWaypoint(const FVector2D& Pos, const FVector2D& Goal)
	{
		using namespace CastleLayout;
		constexpr float InsideX = KeepBackX + 3.f;     // just inside the gateway
		constexpr float TurnX = KeepFrontX - 2.7f;     // between the hall's pillars and its front portals
		constexpr float PortalY = 7.1f;                // middle of a side portal
		constexpr float CourtX = KeepFrontX + 3.4f;    // out from under the balcony
		const bool bGoalOutside = Goal.X < KeepBackX;
		if (Pos.X < InsideX - 0.6f && FMath::Abs(Pos.Y) < KeepHalfY)
		{
			if (Pos.X < KeepBackX - 1.f && bGoalOutside)
			{
				return Goal;
			}
			if (FMath::Abs(Pos.Y) > 1.5f)
			{
				// Line up with the gateway first (on whichever side of it he is).
				return FVector2D(Pos.X < KeepBackX ? GiantGateSpotXY().X : InsideX, 0.f);
			}
			return bGoalOutside ? GiantGateSpotXY() : FVector2D(InsideX, 0.f);
		}
		if (Pos.X > CourtX - 0.8f || FMath::Abs(Pos.Y) > KeepHalfY)
		{
			return Goal;
		}
		if (bGoalOutside)
		{
			return FVector2D(InsideX - 1.f, 0.f);
		}
		if (Goal.X < KeepFrontX && FMath::Abs(Goal.Y) < KeepHalfY)
		{
			return Goal;
		}
		const float Side = FMath::Abs(Pos.Y) > 1.5f ? FMath::Sign(Pos.Y) : (Goal.Y >= 0.f ? 1.f : -1.f);
		if (Pos.X < TurnX - 0.6f)
		{
			return FVector2D(TurnX, 0.f);
		}
		if (Pos.X < TurnX + 0.7f && FMath::Abs(FMath::Abs(Pos.Y) - PortalY) > 0.7f)
		{
			return FVector2D(TurnX, Side * PortalY);
		}
		if (Pos.X < KeepFrontX + 0.4f && FMath::Abs(FMath::Abs(Pos.Y) - PortalY) > 1.7f)
		{
			// Ran past the turn into the middle portal or a pier: straight back out of it, then along to the side portal.
			return FVector2D(TurnX, Pos.Y);
		}
		return FVector2D(CourtX, Side * PortalY);
	}

	float SwiftHealth(int32 Wave)
	{
		return WaveHealth(false, Wave) * SwiftHealthFactor;
	}

	float SwiftDamage(int32 Wave)
	{
		return WaveDamage(false, Wave) * SwiftDamageFactor;
	}

	bool ShouldStartNextWave(int32 CurrentWave, float PrepElapsed, float WaveElapsed, int32 Remaining)
	{
		if (CurrentWave <= 0)
		{
			return PrepElapsed >= FirstWaveDelay;
		}
		if (Remaining <= 0)
		{
			return true;
		}
		return WaveElapsed >= EarlyNextWaveSeconds && Remaining <= EarlyNextWaveMaxRemaining;
	}

	float MountainApproachFloorZ(float XMetres)
	{
		constexpr float PeakFloorZ = 36.f;
		constexpr float PeakStartX = 225.f;
		constexpr float ValleyEndX = 55.f;
		if (XMetres >= PeakStartX)
		{
			return PeakFloorZ;
		}
		if (XMetres > ValleyEndX)
		{
			const float T = FMath::SmoothStep(ValleyEndX, PeakStartX, XMetres);
			return FMath::Lerp(CastleLayout::TerraceZ, PeakFloorZ, T);
		}
		if (XMetres > CastleLayout::WallNorthX)
		{
			return CastleLayout::TerraceZ;
		}
		return CastleLayout::GroundZ;
	}

	TArray<FCastleFlyerSpawn> RollWave(int32 Wave, FRandomStream& Rng, bool bSwift, float Scale)
	{
		const int32 Count = WaveCount(Wave, Scale);
		TArray<FCastleFlyerSpawn> Out;
		Out.Reserve(Count);

		// Stratified random lanes across the entire North mountain horizon (-135 m .. +135 m)
		// shuffled randomly so creatures visibly arrive from varied left, centre, and right peaks,
		// never clumping from the exact same spot!
		TArray<int32> Lanes;
		Lanes.Reserve(Count);
		for (int32 i = 0; i < Count; ++i)
		{
			Lanes.Add(i);
		}
		for (int32 i = Count - 1; i > 0; --i)
		{
			const int32 j = Rng.RandRange(0, i);
			Lanes.Swap(i, j);
		}

		constexpr float SpanHalfY = 135.f;
		const float LaneWidth = (2.f * SpanHalfY) / float(FMath::Max(1, Count));

		for (int32 i = 0; i < Count; ++i)
		{
			FCastleFlyerSpawn S;
			S.bBigWings = Rng.FRand() < BigWingChance;
			if (bSwift)
			{
				S.bBigWings = false; // weak fast swarm: all small wings
				S.bSwift = true;
			}

			const float LaneBaseY = -SpanHalfY + (Lanes[i] + 0.5f) * LaneWidth;
			const float LaneJitter = Rng.FRandRange(-LaneWidth * 0.45f, LaneWidth * 0.45f);
			const float Y = FMath::Clamp(LaneBaseY + LaneJitter, -SpanHalfY, SpanHalfY);
			const float X = Rng.FRandRange(235.f, 285.f);
			// Big-winged flyers soar slightly higher over the snow-capped peaks.
			const float Z = Rng.FRandRange(S.bBigWings ? 48.f : 44.f, S.bBigWings ? 60.f : 54.f);
			S.PositionM = FVector(X, Y, Z);

			// Combat hover altitude once over the castle (metres above courtyard).
			S.FlyHeightM = S.bBigWings ? Rng.FRandRange(8.5f, 17.5f) : Rng.FRandRange(5.5f, 13.5f);
			S.bClimbsBack = Rng.FRand() < 0.65f;
			// Distinct lateral approach bias across the valley so each creature curves in from its own angle.
			S.ApproachOffsetY = FMath::Clamp(Y * 0.28f + Rng.FRandRange(-18.f, 18.f), -42.f, 42.f);
			Out.Add(S);
		}
		return Out;
	}

	TArray<FWeaponPedestal> WeaponPedestals()
	{
		// 14 weapons laid out cleanly along two sunlit royal-courtyard rows flanking the central avenue
		// (Y = -5.4 m West row, Y = +5.4 m East row; 3.5 m spacing along X; completely clear of spawn (-16, 0),
		// garden beds (|Y| >= 9.5), central fountain (4, 0, R = 7.4), braziers (-4.2, ±8.2), and staircases).
		return {
			// Between the two rows, in front of the keep's gate
			{ EWeapon::Rifle,       FVector2D(-24.5f,  0.0f) },
			// West row (heavy & precision guns)
			{ EWeapon::MachineGun,  FVector2D(-24.5f, -5.4f) },
			{ EWeapon::Sniper,      FVector2D(-21.0f, -5.4f) },
			{ EWeapon::Shotgun,     FVector2D(-17.5f, -5.4f) },
			{ EWeapon::Laser,       FVector2D(-14.0f, -5.4f) },
			{ EWeapon::Rocket,      FVector2D(-10.5f, -5.4f) },
			{ EWeapon::Shock,       FVector2D( -7.0f, -5.4f) },
			{ EWeapon::Pistol,      FVector2D( -3.5f, -5.4f) },
			// East row (explosives, utility & melee)
			{ EWeapon::Blaster,     FVector2D(-24.5f,  5.4f) },
			{ EWeapon::C4,          FVector2D(-21.0f,  5.4f) },
			{ EWeapon::Grenade,     FVector2D(-17.5f,  5.4f) },
			{ EWeapon::LongGrenade, FVector2D(-14.0f,  5.4f) },
			{ EWeapon::Dynamite,    FVector2D(-10.5f,  5.4f) },
			{ EWeapon::WallGun,     FVector2D( -7.0f,  5.4f) },
			{ EWeapon::Knife,       FVector2D( -3.5f,  5.4f) },
		};
	}

	FBigWingFlightPose FBigWingFlightPose::Evaluate(float PhaseRad, FFlyerBrain::EState State, float StateProgress, float BankDeg)
	{
		FBigWingFlightPose P;
		P.BodyRollDeg = FMath::Clamp(BankDeg, -28.f, 28.f);

		// Asymmetric warped phase: slower gliding recovery upstroke, sharper snapping power downstroke!
		// Adding +0.26 * sin(Phase) compresses the descending half-cycle (power stroke) and broadens the recovery stroke.
		auto StrokeWave = [](float Theta)
		{
			return FMath::Sin(Theta + 0.26f * FMath::Sin(Theta));
		};
		auto StrokeVel = [](float Theta)
		{
			return FMath::Cos(Theta + 0.26f * FMath::Sin(Theta)) * (1.f + 0.26f * FMath::Cos(Theta));
		};

		const float W0 = StrokeWave(PhaseRad);
		const float V0 = StrokeVel(PhaseRad); // > 0 rising (upstroke), < 0 driving down (power downstroke)
		const float WElbow = StrokeWave(PhaseRad - 0.65f);
		const float WWrist = StrokeWave(PhaseRad - 1.25f);
		const float WTip = StrokeWave(PhaseRad - 1.75f);

		// Upstroke fold factor [0..1]: elbows/wrists tuck smoothly during recovery upstroke and snap straight on downstroke.
		const float UpFactor = FMath::Clamp(V0 * 0.65f + 0.35f, 0.f, 1.f);

		// Defaults for soaring flight (deep, commanding beats for huge 2x wings).
		P.FlapRate = 5.4f;
		float FlapAmp = 44.f;
		float FlapBias = 6.f;
		float SweepBase = 10.f;
		float HeaveAmp = 18.f;
		P.SpinePitchDeg = -24.f - W0 * 5.5f;
		P.HipPitchDeg = -28.f + W0 * 5.f;
		P.KneePitchDeg = -48.f - W0 * 4.f;

		switch (State)
		{
		case FFlyerBrain::EState::Dive:
			// Aerodynamic raptor stoop: huge wings swept tightly back into a delta wedge, tiny subtle tremor!
			P.FlapRate = 2.6f;
			FlapAmp = 7.f;
			FlapBias = 16.f;
			SweepBase = 48.f;
			HeaveAmp = 4.f;
			P.SpinePitchDeg = -46.f;
			P.HipPitchDeg = -42.f;
			P.KneePitchDeg = -62.f;
			P.ElbowFoldDeg = 28.f + WElbow * 6.f;
			P.WristFlexDeg = 22.f + WWrist * 5.f;
			P.FingerWhipDeg = 14.f + WTip * 4.f;
			P.ShoulderFlapDeg = FlapBias + W0 * FlapAmp;
			P.ShoulderSweepDeg = SweepBase + UpFactor * 6.f;
			P.ShoulderTwistDeg = -18.f;
			P.BodyHeaveCm = -StrokeWave(PhaseRad - 0.45f) * HeaveAmp;
			return P;

		case FFlyerBrain::EState::Slash:
		{
			// Mid-air braking flare: body pitches upright, wings throw wide and forward to arrest speed while claws rake!
			const float Flare = FMath::Sin(FMath::Clamp(StateProgress, 0.f, 1.f) * UE_PI);
			P.FlapRate = 10.5f;
			FlapAmp = 48.f;
			FlapBias = 14.f;
			SweepBase = -8.f - Flare * 10.f;
			HeaveAmp = 14.f;
			P.SpinePitchDeg = FMath::Lerp(-14.f, 12.f, Flare);
			P.HipPitchDeg = -10.f;
			P.KneePitchDeg = -32.f;
			break;
		}

		case FFlyerBrain::EState::Climb:
			// Powerful pumping climb strokes!
			P.FlapRate = 8.6f;
			FlapAmp = 52.f;
			FlapBias = 10.f;
			SweepBase = 6.f;
			HeaveAmp = 22.f;
			P.SpinePitchDeg = -8.f - W0 * 7.f;
			break;

		default:
			break;
		}

		// Multi-segment articulated wingbeat:
		//  - Shoulder: big flap + forward sweep on downstroke / swept back on upstroke + pronation/supination twist.
		P.ShoulderFlapDeg = FlapBias + W0 * FlapAmp;
		P.ShoulderSweepDeg = SweepBase + UpFactor * 18.f - (1.f - UpFactor) * 10.f;
		P.ShoulderTwistDeg = V0 * 20.f; // nose tilts up on upstroke to cut air, down on power downstroke to thrust!

		//  - Elbow: folds inward/down on upstroke (reducing air resistance), extends wide & slightly arched on power downstroke.
		P.ElbowFoldDeg = UpFactor * 34.f - WElbow * 14.f;
		//  - Wrist: fluid lagging wave propagating out toward the huge wingtips.
		P.WristFlexDeg = UpFactor * 22.f - WWrist * 18.f;
		//  - Outer wing fingers: trailing flexible whip at the wingtip.
		P.FingerWhipDeg = -WTip * 22.f;

		// Vertical body lift heave: rises sharply as the massive wings drive downward (lags flap by ~0.55 rad).
		P.BodyHeaveCm = -StrokeWave(PhaseRad - 0.55f) * HeaveAmp;
		return P;
	}

	namespace Grab
	{
		FVector2D ThrowDir(const FVector2D& PosM)
		{
			const float ToNorth = CastleLayout::WallNorthX - PosM.X;
			const float ToEast = CastleLayout::WallEastY - PosM.Y;
			const float ToWest = PosM.Y - CastleLayout::WallWestY;
			if (ToNorth <= ToEast && ToNorth <= ToWest)
			{
				return FVector2D(1.f, 0.f);
			}
			return ToEast <= ToWest ? FVector2D(0.f, 1.f) : FVector2D(0.f, -1.f);
		}

		FVector Step(const FVector& PosM, const FVector2D& Dir, float DeltaSeconds)
		{
			FVector P = PosM;
			P.Z = FMath::Min(CarryZ, P.Z + LiftSpeed * DeltaSeconds);
			// Inside the walls it must clear the ramparts and the turrets first: only a slow drift outward until high,
			// and straight up while close to the parapet.
			const bool bHigh = P.Z >= CastleLayout::RampartZ + 4.f;
			const float Inside = CastleLayout::DistanceInsideCastle(P.X, P.Y);
			const bool bInYard = CastleLayout::InYard(P.X, P.Y) && P.Z < CastleLayout::GroundZ + 2.5f; // the wings all round it
			const float Speed = (bHigh || Inside <= -2.f) ? HighCruiseSpeed : (Inside > 4.5f && !bInYard ? LowCruiseSpeed : 0.f);
			P.X += Dir.X * Speed * DeltaSeconds;
			P.Y += Dir.Y * Speed * DeltaSeconds;
			return P;
		}

		bool ReadyToThrow(const FVector& PosM)
		{
			return CastleLayout::DistanceInsideCastle(PosM.X, PosM.Y) <= -ThrowOutsideM && PosM.Z >= CastleLayout::RampartZ;
		}
	}
}
