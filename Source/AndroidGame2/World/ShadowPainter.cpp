#include "World/ShadowPainter.h"

namespace ShadowPainterLocal
{
	TArray<FVector2D> ConvexHull(TArray<FVector2D> P)
	{
		P.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		if (P.Num() < 3)
		{
			return P;
		}
		auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
		TArray<FVector2D> H;
		H.SetNum(2 * P.Num());
		int32 K = 0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			while (K >= 2 && Cross(H[K - 2], H[K - 1], P[i]) <= 0.f)
			{
				--K;
			}
			H[K++] = P[i];
		}
		for (int32 i = P.Num() - 2, T = K + 1; i >= 0; --i)
		{
			while (K >= T && Cross(H[K - 2], H[K - 1], P[i]) <= 0.f)
			{
				--K;
			}
			H[K++] = P[i];
		}
		H.SetNum(K - 1);
		return H;
	}

	FVector2D Perp(const FVector2D& V) { return FVector2D(-V.Y, V.X); }
}

FShadowPainter::FShadowPainter(const FVector2D& InMin, const FVector2D& InMax, int32 InSize)
	: Min(InMin), Max(InMax), Size(FMath::Max(InSize, 1))
{
	Pixels.Init(255, Size * Size);
}

FVector2D FShadowPainter::ToPixel(const FVector2D& P) const
{
	return (P - Min) / (Max - Min) * float(Size);
}

uint8 FShadowPainter::At(const FVector2D& P) const
{
	const FVector2D Px = ToPixel(P);
	const int32 X = FMath::FloorToInt(Px.X), Y = FMath::FloorToInt(Px.Y);
	if (X < 0 || Y < 0 || X >= Size || Y >= Size)
	{
		return 255;
	}
	return Pixels[Y * Size + X];
}

FVector2D FShadowPainter::SunShadowPoint(const FVector2D& XY, float H, float ElevationDeg, float LightYawDeg)
{
	const float E = FMath::DegreesToRadians(FMath::Clamp(ElevationDeg, 2.f, 89.5f));
	const float Yaw = FMath::DegreesToRadians(LightYawDeg);
	const float Len = FMath::Min(H / FMath::Tan(E), MaxShadowLength);
	return XY + FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw)) * Len;
}

void FShadowPainter::FillPolygon(const TArray<FVector2D>& Points, float Darkness)
{
	if (Points.Num() < 3)
	{
		return;
	}
	const uint8 Value = uint8(FMath::Clamp(FMath::RoundToInt(255.f * (1.f - Darkness)), 0, 255));
	TArray<FVector2D> Px;
	float Y0 = TNumericLimits<float>::Max(), Y1 = -TNumericLimits<float>::Max();
	for (const FVector2D& P : Points)
	{
		Px.Add(ToPixel(P));
		Y0 = FMath::Min(Y0, Px.Last().Y);
		Y1 = FMath::Max(Y1, Px.Last().Y);
	}
	const int32 RowA = FMath::Max(0, FMath::FloorToInt(Y0));
	const int32 RowB = FMath::Min(Size - 1, FMath::CeilToInt(Y1));
	TArray<float> Xs;
	for (int32 Row = RowA; Row <= RowB; ++Row)
	{
		const float Yc = Row + 0.5f;
		Xs.Reset();
		for (int32 i = 0; i < Px.Num(); ++i)
		{
			const FVector2D& A = Px[i];
			const FVector2D& B = Px[(i + 1) % Px.Num()];
			if ((A.Y <= Yc && B.Y > Yc) || (B.Y <= Yc && A.Y > Yc))
			{
				Xs.Add(A.X + (Yc - A.Y) / (B.Y - A.Y) * (B.X - A.X));
			}
		}
		Xs.Sort();
		for (int32 i = 0; i + 1 < Xs.Num(); i += 2)
		{
			const int32 XA = FMath::Max(0, FMath::CeilToInt(Xs[i] - 0.5f));
			const int32 XB = FMath::Min(Size - 1, FMath::FloorToInt(Xs[i + 1] - 0.5f));
			uint8* RowPx = &Pixels[Row * Size];
			for (int32 X = XA; X <= XB; ++X)
			{
				RowPx[X] = FMath::Min(RowPx[X], Value);
			}
		}
	}
}

void FShadowPainter::FillEllipse(const FVector2D& Center, const FVector2D& AxisU, float SemiU, float SemiV, float Darkness)
{
	// As a polygon: plenty for blurred shadows.
	TArray<FVector2D> Points;
	const FVector2D U = AxisU.GetSafeNormal();
	const FVector2D V = ShadowPainterLocal::Perp(U);
	constexpr int32 Steps = 20;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float A = UE_TWO_PI * i / Steps;
		Points.Add(Center + U * (FMath::Cos(A) * SemiU) + V * (FMath::Sin(A) * SemiV));
	}
	FillPolygon(Points, Darkness);
}

void FShadowPainter::PaintSun(const TArray<FShadowCaster>& Casters, float ElevationDeg, float LightYawDeg)
{
	using namespace ShadowPainterLocal;
	const float E = FMath::DegreesToRadians(FMath::Clamp(ElevationDeg, 2.f, 89.5f));
	const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(LightYawDeg)), FMath::Sin(FMath::DegreesToRadians(LightYawDeg)));
	const FVector2D Side = Perp(Dir);
	for (const FShadowCaster& C : Casters)
	{
		if (C.bGone)
		{
			continue;
		}
		switch (C.Kind)
		{
		case FShadowCaster::EKind::Blob:
		{
			const FVector2D Centre = SunShadowPoint(C.XY, (C.Bottom + C.Top) * 0.5f, ElevationDeg, LightYawDeg);
			const float Along = FMath::Min(C.Radius / FMath::Sin(E), C.Radius * 4.f);
			FillEllipse(Centre, Dir, Along, C.Radius, C.Darkness);
			break;
		}
		case FShadowCaster::EKind::Trunk:
		{
			const FVector2D Tip = SunShadowPoint(C.XY, C.Top, ElevationDeg, LightYawDeg);
			FillPolygon({ C.XY + Side * C.Radius, Tip + Side * C.Radius, Tip - Side * C.Radius, C.XY - Side * C.Radius }, C.Darkness);
			break;
		}
		case FShadowCaster::EKind::Box:
		{
			const FVector2D AX(FMath::Cos(FMath::DegreesToRadians(C.YawDegrees)), FMath::Sin(FMath::DegreesToRadians(C.YawDegrees)));
			const FVector2D AY = Perp(AX);
			const FVector2D Offset = SunShadowPoint(FVector2D::ZeroVector, C.Top, ElevationDeg, LightYawDeg);
			TArray<FVector2D> P;
			for (const float SX : { -1.f, 1.f })
			{
				for (const float SY : { -1.f, 1.f })
				{
					const FVector2D Corner = C.XY + AX * (SX * C.HalfSize.X) + AY * (SY * C.HalfSize.Y);
					P.Add(Corner);
					P.Add(Corner + Offset);
				}
			}
			FillPolygon(ConvexHull(P), C.Darkness);
			break;
		}
		}
	}
}

void FShadowPainter::PaintPoint(const TArray<FShadowCaster>& Casters, const FVector2D& LightXY, float LightHeight, float Radius)
{
	using namespace ShadowPainterLocal;
	auto Far = [&](const FVector2D& P, float Dist) { return LightXY + (P - LightXY).GetSafeNormal() * Dist; };
	for (FShadowCaster C : Casters)
	{
		C.Darkness = FMath::Max(C.Darkness, 0.75f); // a firelit night: what the fire can't reach stays dark
		const float Reach = C.Kind == FShadowCaster::EKind::Box ? C.HalfSize.Size() : C.Radius;
		const float D = FVector2D::Distance(C.XY, LightXY);
		if (D > Radius + Reach || D < Reach + 0.2f)
		{
			continue; // out of the light, or the light is inside it
		}
		const FVector2D U = (C.XY - LightXY) / D;
		const FVector2D Side = Perp(U);
		float Length = Radius;
		if (C.Kind == FShadowCaster::EKind::Blob)
		{
			if (C.Bottom > LightHeight)
			{
				continue; // a crown above the flames throws its shadow up into the air
			}
			if (C.Top < LightHeight)
			{
				Length = FMath::Min(Radius, D * LightHeight / (LightHeight - C.Top));
			}
		}
		if (C.Kind == FShadowCaster::EKind::Box)
		{
			const FVector2D AX(FMath::Cos(FMath::DegreesToRadians(C.YawDegrees)), FMath::Sin(FMath::DegreesToRadians(C.YawDegrees)));
			const FVector2D AY = Perp(AX);
			TArray<FVector2D> P;
			for (const float SX : { -1.f, 1.f })
			{
				for (const float SY : { -1.f, 1.f })
				{
					const FVector2D Corner = C.XY + AX * (SX * C.HalfSize.X) + AY * (SY * C.HalfSize.Y);
					P.Add(Corner);
					P.Add(Far(Corner, Radius));
				}
			}
			P.Add(Far(C.XY, Radius));
			FillPolygon(ConvexHull(P), C.Darkness);
			continue;
		}
		const FVector2D A = C.XY + Side * C.Radius;
		const FVector2D B = C.XY - Side * C.Radius;
		FillPolygon(ConvexHull({ A, B, Far(A, Length), Far(B, Length), Far(C.XY, Length) }), C.Darkness);
	}
}

void FShadowPainter::Blur(int32 Radius)
{
	if (Radius <= 0)
	{
		return;
	}
	TArray<uint8> Tmp;
	Tmp.SetNumUninitialized(Pixels.Num());
	const int32 Window = 2 * Radius + 1;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		// Rows into Tmp, then columns back into Pixels.
		for (int32 Y = 0; Y < Size; ++Y)
		{
			const uint8* Src = &Pixels[Y * Size];
			uint8* Dst = &Tmp[Y * Size];
			int32 Sum = 0;
			for (int32 X = -Radius; X <= Radius; ++X)
			{
				Sum += Src[FMath::Clamp(X, 0, Size - 1)];
			}
			for (int32 X = 0; X < Size; ++X)
			{
				Dst[X] = uint8(Sum / Window);
				Sum += Src[FMath::Min(X + Radius + 1, Size - 1)] - Src[FMath::Max(X - Radius, 0)];
			}
		}
		for (int32 X = 0; X < Size; ++X)
		{
			int32 Sum = 0;
			for (int32 Y = -Radius; Y <= Radius; ++Y)
			{
				Sum += Tmp[FMath::Clamp(Y, 0, Size - 1) * Size + X];
			}
			for (int32 Y = 0; Y < Size; ++Y)
			{
				Pixels[Y * Size + X] = uint8(Sum / Window);
				Sum += Tmp[FMath::Min(Y + Radius + 1, Size - 1) * Size + X] - Tmp[FMath::Max(Y - Radius, 0) * Size + X];
			}
		}
	}
}
