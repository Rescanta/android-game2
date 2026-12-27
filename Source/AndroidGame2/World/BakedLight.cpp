#include "World/BakedLight.h"

#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/VolumeTexture.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "TextureResource.h"

DEFINE_LOG_CATEGORY_STATIC(LogBakedLight, Log, All);

namespace BakedLightLocal
{
	constexpr uint32 Magic = 0x4C4B4142; // "BAKL"
	constexpr int32 Version = 2;

	/** Torch light on a surface facing it, Cm away: 1 / distance squared, softened close by, fading to nothing at its radius. */
	float Strength(const FBakedLight::FEmitter& E, float Cm)
	{
		const float D = Cm / 100.f;
		const float Edge = FMath::Clamp(1.f - FMath::Pow(Cm / E.RadiusCm, 4.f), 0.f, 1.f);
		return E.Power * Edge * Edge / (D * D + 2.f); // (soft: the wall behind a torch must stay darker than its flame)
	}

	uint32 HashCm(const FVector& V)
	{
		return HashCombineFast(HashCombineFast(GetTypeHash(FMath::RoundToInt32(V.X / 2.)), GetTypeHash(FMath::RoundToInt32(V.Y / 2.))), GetTypeHash(FMath::RoundToInt32(V.Z / 2.)));
	}
}

bool FBakedLight::FGrid::Contains(const FVector& World, float MarginCm) const
{
	const FVector L = ToLocal(World), S = SizeCm();
	return L.X >= -MarginCm && L.Y >= -MarginCm && L.Z >= -MarginCm && L.X <= S.X + MarginCm && L.Y <= S.Y + MarginCm && L.Z <= S.Z + MarginCm;
}

FString FBakedLight::FilePath(const FString& Name)
{
	return FPaths::ProjectContentDir() / TEXT("BakedLight") / Name + TEXT(".bakedlight");
}

bool FBakedLight::Load()
{
	using namespace BakedLightLocal;
	Texels.Reset();
	TArray<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *FilePath(Name), FILEREAD_Silent))
	{
		UE_LOG(LogBakedLight, Warning, TEXT("No light baked for %s (tools/bake-light.sh)"), *Name);
		return false;
	}
	FMemoryReader Ar(File);
	uint32 FileMagic = 0;
	int32 FileVersion = 0, PackedSize = 0;
	FIntVector Cells = FIntVector::ZeroValue;
	Ar << FileMagic << FileVersion << Key << Cells << Brightest << PackedSize;
	if (Ar.IsError() || FileMagic != Magic || FileVersion != Version || Cells != Grid.Cells || PackedSize <= 0 || Ar.Tell() + PackedSize > File.Num())
	{
		UE_LOG(LogBakedLight, Warning, TEXT("The light baked for %s doesn't fit any more (tools/bake-light.sh)"), *Name);
		return false;
	}
	Texels.SetNumUninitialized(Grid.Num());
	if (!FCompression::UncompressMemory(NAME_Zlib, Texels.GetData(), Texels.Num() * sizeof(FColor), File.GetData() + Ar.Tell(), PackedSize))
	{
		Texels.Reset();
		return false;
	}
	return true;
}

bool FBakedLight::Save(uint32 InKey)
{
	using namespace BakedLightLocal;
	Key = InKey;
	const int32 RawSize = Texels.Num() * sizeof(FColor);
	int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, RawSize);
	TArray<uint8> Packed;
	Packed.SetNumUninitialized(PackedSize);
	if (RawSize == 0 || !FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedSize, Texels.GetData(), RawSize))
	{
		return false;
	}
	TArray<uint8> File;
	FMemoryWriter Ar(File);
	uint32 FileMagic = Magic;
	int32 FileVersion = Version;
	Ar << FileMagic << FileVersion << Key << Grid.Cells << Brightest << PackedSize;
	Ar.Serialize(Packed.GetData(), PackedSize);
	return FFileHelper::SaveArrayToFile(File, *FilePath(Name));
}

uint32 FBakedLight::MakeKey(const AActor& Owner) const
{
	using namespace BakedLightLocal;
	// Sums, so the order things are built in doesn't matter.
	uint32 Sum = GetTypeHash(Grid.Cells) + HashCm(Grid.CellCm) + HashCm(Grid.Corner);
	for (const FEmitter& E : Emitters)
	{
		Sum += HashCombineFast(HashCm(E.Pos), HashCombineFast(GetTypeHash(FMath::RoundToInt32(E.Power * 100.f)), GetTypeHash(FMath::RoundToInt32(E.RadiusCm))));
	}
	TInlineComponentArray<UPrimitiveComponent*> Parts(&Owner);
	for (const UPrimitiveComponent* P : Parts)
	{
		if (P->GetCollisionEnabled() == ECollisionEnabled::NoCollision || P->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block)
		{
			continue;
		}
		if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(P))
		{
			const uint32 Mesh = GetTypeHash(GetNameSafe(ISM->GetStaticMesh()));
			for (int32 i = 0; i < ISM->GetInstanceCount(); ++i)
			{
				FTransform T;
				ISM->GetInstanceTransform(i, T, true);
				if (Grid.Contains(T.GetLocation(), 50.f))
				{
					Sum += HashCombineFast(HashCombineFast(Mesh, HashCm(T.GetLocation())), HashCm(T.TransformVector(FVector(100.f))));
				}
			}
		}
		else if (const UProceduralMeshComponent* PMC = Cast<UProceduralMeshComponent>(P))
		{
			const FBox Box = PMC->Bounds.GetBox();
			if (Grid.Contains(Box.Min, 800.f) && Grid.Contains(Box.Max, 800.f)) // (not the ground around)
			{
				Sum += HashCombineFast(HashCm(Box.Min), HashCm(Box.Max));
			}
		}
	}
	return Sum;
}

FBakedLight::FSample FBakedLight::At(const FVector& World) const
{
	FSample Out;
	if (!IsLoaded())
	{
		return Out;
	}
	const FVector P = Grid.ToLocal(World) / Grid.CellCm - 0.5;
	const FIntVector I(FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), FMath::FloorToInt32(P.Z));
	FVector4f Sum(0.f, 0.f, 0.f, 0.f);
	for (int32 c = 0; c < 8; ++c)
	{
		const FIntVector D(c & 1, (c >> 1) & 1, c >> 2);
		const float W = float((D.X ? P.X - I.X : 1. - (P.X - I.X)) * (D.Y ? P.Y - I.Y : 1. - (P.Y - I.Y)) * (D.Z ? P.Z - I.Z : 1. - (P.Z - I.Z)));
		const FColor& T = Texels[Grid.Index(FMath::Clamp(I.X + D.X, 0, Grid.Cells.X - 1), FMath::Clamp(I.Y + D.Y, 0, Grid.Cells.Y - 1), FMath::Clamp(I.Z + D.Z, 0, Grid.Cells.Z - 1))];
		Sum += FVector4f(T.R, T.G, T.B, T.A) * (W / 255.f);
	}
	Out.All = Sum.W * Sum.W * Brightest * Gain;
	Out.From = (FVector3f(Sum.X, Sum.Y, Sum.Z) * 2.f - FVector3f(1.f)) * MaxOneSided;
	return Out;
}

UVolumeTexture* FBakedLight::MakeTexture(bool bKeep)
{
	if (!IsLoaded())
	{
		return nullptr;
	}
	UVolumeTexture* Tex = UVolumeTexture::CreateTransient(Grid.Cells.X, Grid.Cells.Y, Grid.Cells.Z, PF_B8G8R8A8);
	if (!Tex)
	{
		return nullptr;
	}
	Tex->SRGB = false;
	Tex->Filter = TF_Bilinear;
	Tex->NeverStream = true;
	FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
	FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Texels.GetData(), Texels.Num() * sizeof(FColor));
	Mip.BulkData.Unlock();
	Tex->UpdateResource();
	if (!bKeep)
	{
		Texels.Empty();
	}
	return Tex;
}

void FBakedLight::Apply(UMaterialInstanceDynamic& Mat, UVolumeTexture* Texture) const
{
	const FVector Size = Grid.SizeCm();
	const FVector X = FVector::ForwardVector.RotateAngleAxis(Grid.YawDegrees, FVector::UpVector) / Size.X;
	const FVector Y = FVector::RightVector.RotateAngleAxis(Grid.YawDegrees, FVector::UpVector) / Size.Y;
	Mat.SetTextureParameterValue(TEXT("BakedTex"), Texture);
	Mat.SetVectorParameterValue(TEXT("BakedCorner"), FLinearColor(Grid.Corner.X, Grid.Corner.Y, Grid.Corner.Z, OffSurfaceCm));
	Mat.SetVectorParameterValue(TEXT("BakedAxes"), FLinearColor(X.X, X.Y, Y.X, Y.Y));
	Mat.SetVectorParameterValue(TEXT("BakedScale"), FLinearColor(1.f / Size.Z, Brightest * Gain, 0.f, 0.f));
}

// ------------------------------------------------------------------ baking (PC)

void FBakedLight::Encode(const TArray<FVector4f>& Light)
{
	TArray<float> Sorted;
	for (const FVector4f& L : Light)
	{
		if (L.W > 0.f)
		{
			Sorted.Add(L.W);
		}
	}
	Sorted.Sort();
	Brightest = Sorted.Num() > 0 ? FMath::Max(1.e-3f, Sorted[FMath::Min(Sorted.Num() - 1, int32(Sorted.Num() * 0.9995))]) : 1.f;
	Texels.SetNumUninitialized(Light.Num());
	for (int32 i = 0; i < Light.Num(); ++i)
	{
		const FVector4f& L = Light[i];
		FVector3f From = L.W > 0.f ? FVector3f(L.X, L.Y, L.Z) / L.W : FVector3f::ZeroVector;
		From = From.GetClampedToMaxSize(MaxOneSided) / MaxOneSided;
		auto Byte = [](float V) { return uint8(FMath::Clamp(FMath::RoundToInt(V * 255.f), 0, 255)); };
		Texels[i] = FColor(Byte(From.X * 0.5f + 0.5f), Byte(From.Y * 0.5f + 0.5f), Byte(From.Z * 0.5f + 0.5f), Byte(FMath::Sqrt(L.W / Brightest)));
	}
}

void FBakedLight::Bake(UWorld& World)
{
	using namespace BakedLightLocal;
	const double Start = FPlatformTime::Seconds();
	const int32 Num = Grid.Num();
	const int32 Rows = Grid.Cells.Y * Grid.Cells.Z;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BakedLight), true);
	Query.bReturnPhysicalMaterial = false;

	// A light of strength E from direction D adds E/4 to "all" (W) and D x E/2 to "from" (XYZ): the smooth sum that comes closest to
	// what a surface turned any way would get.
	auto Add = [](FVector4f& Cell, const FVector3f& D, float E) { Cell += FVector4f(D.X * 0.5f, D.Y * 0.5f, D.Z * 0.5f, 0.25f) * E; };

	// 1. Straight from the torches: each a small ball of fire (soft shadow edges).
	const FVector Ball[] = { FVector(12, 7, 10), FVector(-12, -7, 10), FVector(7, -12, -10), FVector(-7, 12, -10) };
	TArray<FVector4f> Direct;
	Direct.SetNumZeroed(Num);
	ParallelFor(Rows, [&](int32 Row)
	{
		const int32 Y = Row % Grid.Cells.Y, Z = Row / Grid.Cells.Y;
		for (int32 X = 0; X < Grid.Cells.X; ++X)
		{
			const FVector P = Grid.CellCenter(X, Y, Z);
			FVector4f& Cell = Direct[Grid.Index(X, Y, Z)];
			for (const FEmitter& E : Emitters)
			{
				if (FVector::DistSquared(P, E.Pos) > FMath::Square(E.RadiusCm))
				{
					continue;
				}
				for (const FVector& Off : Ball)
				{
					const FVector To = E.Pos + Off - P;
					if (!World.LineTraceTestByChannel(P, E.Pos + Off, ECC_Visibility, Query))
					{
						Add(Cell, FVector3f(To.GetSafeNormal()), Strength(E, float(To.Size())) / float(UE_ARRAY_COUNT(Ball)));
					}
				}
			}
		}
	}, EParallelForFlags::Unbalanced);
	UE_LOG(LogBakedLight, Display, TEXT("%s: %d torches into %d cells, %.1f s"), *Name, Emitters.Num(), Num, FPlatformTime::Seconds() - Start);

	// 2. Off the walls, twice: what each surface around a cell got before, sent on by its colour.
	constexpr int32 NumRays = 64, NumBounces = 3;
	constexpr float Albedo = 0.42f;
	TArray<FVector> Rays;
	for (int32 i = 0; i < NumRays; ++i)
	{
		const double Z = 1. - 2. * (i + 0.5) / NumRays, R = FMath::Sqrt(1. - Z * Z), A = i * 2.399963;
		Rays.Add(FVector(R * FMath::Cos(A), R * FMath::Sin(A), Z));
	}
	struct FHit { int32 Cell = INDEX_NONE; FVector3f Normal; };
	TArray<FVector4f> Total = Direct, Last = Direct;
	TArray<FVector4f> Next;
	for (int32 Bounce = 0; Bounce < NumBounces; ++Bounce)
	{
		Next.Reset();
		Next.SetNumZeroed(Num);
		ParallelFor(Rows, [&](int32 Row)
		{
			const int32 Y = Row % Grid.Cells.Y, Z = Row / Grid.Cells.Y;
			for (int32 X = 0; X < Grid.Cells.X; ++X)
			{
				const FVector P = Grid.CellCenter(X, Y, Z);
				FVector4f& Cell = Next[Grid.Index(X, Y, Z)];
				for (const FVector& D : Rays)
				{
					FHitResult Hit;
					if (!World.LineTraceSingleByChannel(Hit, P, P + D * 4000., ECC_Visibility, Query) || Hit.bStartPenetrating)
					{
						continue;
					}
					const FVector N = FVector::DotProduct(Hit.ImpactNormal, D) > 0. ? -Hit.ImpactNormal : Hit.ImpactNormal;
					const FVector L = Grid.ToLocal(Hit.ImpactPoint + N * OffSurfaceCm) / Grid.CellCm;
					const FIntVector C(FMath::FloorToInt32(L.X), FMath::FloorToInt32(L.Y), FMath::FloorToInt32(L.Z));
					if (C.X < 0 || C.Y < 0 || C.Z < 0 || C.X >= Grid.Cells.X || C.Y >= Grid.Cells.Y || C.Z >= Grid.Cells.Z)
					{
						continue;
					}
					const FVector4f& From = Last[Grid.Index(C.X, C.Y, C.Z)];
					const float Got = FMath::Max(0.f, From.W + FVector3f::DotProduct(FVector3f(From.X, From.Y, From.Z), FVector3f(N)));
					Add(Cell, FVector3f(D), Got * Albedo * 4.f / NumRays);
				}
			}
		}, EParallelForFlags::Unbalanced);
		for (int32 i = 0; i < Num; ++i)
		{
			Total[i] += Next[i];
		}
		Swap(Last, Next);
		UE_LOG(LogBakedLight, Display, TEXT("%s: bounce %d, %.1f s"), *Name, Bounce + 1, FPlatformTime::Seconds() - Start);
	}

	// 3. Cells inside walls got nothing: they take their neighbours' light, else every wall had a dark edge between two cells.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const TArray<FVector4f> Before = Total;
		ParallelFor(Rows, [&](int32 Row)
		{
			const int32 Y = Row % Grid.Cells.Y, Z = Row / Grid.Cells.Y;
			for (int32 X = 0; X < Grid.Cells.X; ++X)
			{
				const int32 i = Grid.Index(X, Y, Z);
				if (Before[i].W > 1.e-5f)
				{
					continue;
				}
				FVector4f Sum(0.f, 0.f, 0.f, 0.f);
				float Weight = 0.f;
				for (int32 n = 0; n < 27; ++n)
				{
					const FIntVector C(X + n % 3 - 1, Y + (n / 3) % 3 - 1, Z + n / 9 - 1);
					if (C.X < 0 || C.Y < 0 || C.Z < 0 || C.X >= Grid.Cells.X || C.Y >= Grid.Cells.Y || C.Z >= Grid.Cells.Z)
					{
						continue;
					}
					const FVector4f& B = Before[Grid.Index(C.X, C.Y, C.Z)];
					if (B.W > 1.e-5f)
					{
						const float W = 1.f / float(FMath::Square(C.X - X) + FMath::Square(C.Y - Y) + FMath::Square(C.Z - Z));
						Sum += B * W;
						Weight += W;
					}
				}
				if (Weight > 0.f)
				{
					Total[i] = Sum / Weight;
				}
			}
		});
	}
	Encode(Total);
	UE_LOG(LogBakedLight, Display, TEXT("%s: done in %.1f s, brightest %.2f"), *Name, FPlatformTime::Seconds() - Start, Brightest);
}
