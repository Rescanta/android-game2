#include "Player/WeaponModels.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

FWeaponModelKit FWeaponModelKit::Load(UObject* Outer)
{
	FWeaponModelKit K;
	K.Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	K.Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	K.Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	K.Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	K.Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_GunMetal.MI_GunMetal"));
	K.Wood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_GunWood.MI_GunWood"));
	K.Flash = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_MuzzleFlash.MI_MuzzleFlash"));
	K.Glow = K.Red = K.RedGlow = K.FireCore = K.FireOuter = K.White = K.Orange = K.Flash;
	K.Olive = K.Putty = K.Dynamite = K.Black = K.Spark = K.PinkGlow = K.Purple = K.Meat = K.Crust = K.Flash;
	if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive")))
	{
		auto Make = [&](const FLinearColor& Color)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Emissive, Outer);
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			return MID;
		};
		K.Glow = Make(FLinearColor(2.5f, 6.f, 18.f, 1.f));
		K.Red = Make(FLinearColor(0.55f, 0.02f, 0.015f, 1.f));
		K.RedGlow = Make(FLinearColor(16.f, 1.2f, 0.5f, 1.f));
		K.FireCore = Make(FLinearColor(20.f, 15.f, 6.f, 1.f));
		K.FireOuter = Make(FLinearColor(14.f, 4.5f, 0.6f, 1.f));
		K.White = Make(FLinearColor(0.95f, 0.94f, 0.92f, 1.f));
		K.Orange = Make(FLinearColor(1.1f, 0.38f, 0.04f, 1.f));
		K.Olive = Make(FLinearColor(0.11f, 0.15f, 0.05f, 1.f));
		K.Putty = Make(FLinearColor(0.62f, 0.55f, 0.36f, 1.f));
		K.Dynamite = Make(FLinearColor(0.6f, 0.05f, 0.03f, 1.f));
		K.Black = Make(FLinearColor(0.015f, 0.015f, 0.015f, 1.f));
		K.Spark = Make(FLinearColor(18.f, 8.f, 1.5f, 1.f));
		K.PinkGlow = Make(FLinearColor(1.5f, 0.03f, 0.75f, 1.f));
		K.Purple = Make(FLinearColor(0.2f, 0.05f, 0.32f, 1.f));
		K.Meat = Make(FLinearColor(0.62f, 0.25f, 0.06f, 1.f));
		K.Crust = Make(FLinearColor(0.26f, 0.08f, 0.015f, 1.f));
	}
	return K;
}

namespace WeaponModels
{
UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	if (Mat)
	{
		C->SetMaterial(0, Mat);
	}
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(SizeCm / 100.f);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->RegisterComponent();
	return C;
}

FVector MuzzleOffset(EWeapon Weapon)
{
	switch (LooksLike(Weapon))
	{
	case EWeapon::Confusion: return FVector(27, 0, 2.f);
	case EWeapon::WireGun: return FVector(27, 0, 2.f);
	case EWeapon::SwapGun: return FVector(30, 0, 2.f);
	case EWeapon::JumpBoots: case EWeapon::Dash: case EWeapon::Instinct: case EWeapon::Rage: return FVector(0, 0, 0);
	case EWeapon::Thighs: return FVector(8, 0, 0);
	case EWeapon::Shock: return FVector(27, 0, 1.5f);
	case EWeapon::Shotgun: return FVector(37, 0, 2.f);
	case EWeapon::Knife: return FVector(28, 0, 0.5f);
	case EWeapon::Sniper: return FVector(66, 0, 2.f);
	case EWeapon::Rifle: return FVector(57, 0, 1.5f);
	case EWeapon::Blaster: return FVector(15, 0, 2.f);
	case EWeapon::Laser: return FVector(29, 0, 2.f);
	case EWeapon::MachineGun: return FVector(50, 0, 2.f);
	case EWeapon::WallGun: return FVector(43, 0, 2.f);
	case EWeapon::Rocket: return FVector(41, 0, 3.f);
	case EWeapon::C4: case EWeapon::Grenade: case EWeapon::LongGrenade: case EWeapon::Dynamite: return FVector(6, 0, 0);
	default: return FVector(19, 0, 2.3f);
	}
}

FVector ViewOffset(EWeapon Weapon)
{
	switch (LooksLike(Weapon))
	{
	case EWeapon::Confusion: return FVector(-2, 0, -1);
	case EWeapon::WireGun: return FVector(-3, 0, -1);
	case EWeapon::SwapGun: return FVector(-4, 0, -1.5f);
	case EWeapon::Thighs: return FVector(10, -3, -3);
	case EWeapon::Shock: return FVector(-2, 0, -1);
	case EWeapon::Shotgun: return FVector(-9, 0, -1.5f);
	case EWeapon::Knife: return FVector(-6, -2, -3);
	case EWeapon::Sniper: return FVector(-16, 0, -2.5f);
	case EWeapon::Rifle: return FVector(-14, 0, -2.f);
	case EWeapon::Blaster: return FVector(2, 0, 0);
	case EWeapon::Laser: return FVector(-4, 0, -1);
	case EWeapon::MachineGun: return FVector(-12, 0, -2.5f);
	case EWeapon::WallGun: return FVector(-14, 1, -4);
	case EWeapon::Rocket: return FVector(-4, 3, -1.5f);
	// Thrown things are held up higher, so they show above the bottom of the screen.
	case EWeapon::C4: return FVector(4, -1, 2);
	case EWeapon::Grenade: return FVector(5, -1, 2);
	case EWeapon::LongGrenade: return FVector(0, -1, 1.5f);
	case EWeapon::Dynamite: return FVector(5, -1, 2);
	default: return FVector::ZeroVector;
	}
}

void Build(AActor* O, USceneComponent* R, EWeapon Weapon, const FWeaponModelKit& K)
{
	if (!K.IsValid())
	{
		return;
	}
	UMaterialInterface* Metal = K.Metal;
	UMaterialInterface* Wood = K.Wood;
	const FRotator AlongX(-90, 0, 0); // cylinders point along +X
	switch (LooksLike(Weapon))
	{
	case EWeapon::Confusion:
		// Purple ray gun: a slim body, a neck with glowing pink rings getting smaller, a pink ball at the tip.
		AddPart(O, R, K.Sphere, K.Purple, FVector(5, 0, 2), FVector(17, 5.2f, 5.6f));                     // body
		AddPart(O, R, K.Cyl, Metal, FVector(16, 0, 2), FVector(1.6f, 1.6f, 18), AlongX);                 // neck
		for (int32 i = 0; i < 3; ++i)
		{
			const float D = 6.f - i * 1.2f;
			AddPart(O, R, K.Cyl, K.PinkGlow, FVector(14.f + i * 3.8f, 0, 2), FVector(D, D, 0.7f), AlongX); // rings
		}
		AddPart(O, R, K.Sphere, K.PinkGlow, FVector(26, 0, 2), FVector(2.8f, 2.8f, 2.8f));                // tip
		AddPart(O, R, K.Cube, Metal, FVector(5, 0, 5.f), FVector(8, 0.7f, 1.2f), FRotator(-6, 0, 0));     // fin on top
		AddPart(O, R, K.Cube, K.Purple, FVector(-1.5f, 0, -5.f), FVector(3.8f, 2.7f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Metal, FVector(3.2f, 0, -2.6f), FVector(4.5f, 0.9f, 0.7f));                 // trigger guard
		break;
	case EWeapon::WireGun:
		// Grapple gun: a dark body, a big drum of steel wire on the side, a barrel with a three-clawed hook in it.
		AddPart(O, R, K.Cube, K.Olive, FVector(6, 0, 1.6f), FVector(18, 3.2f, 4));                          // body
		AddPart(O, R, K.Cyl, Metal, FVector(18, 0, 2), FVector(4, 4, 10), AlongX);                        // barrel
		AddPart(O, R, K.Cyl, K.Orange, FVector(21.5f, 0, 2), FVector(4.6f, 4.6f, 1.4f), AlongX);          // front ring
		AddPart(O, R, K.Cyl, Metal, FVector(9, 0, 5.2f), FVector(5.4f, 5.4f, 3.2f), FRotator(0, 0, 90));  // wire drum
		AddPart(O, R, K.Cyl, K.Black, FVector(9, 0, 5.2f), FVector(3.6f, 3.6f, 3.8f), FRotator(0, 0, 90));   // its core
		AddPart(O, R, K.Cone, Metal, FVector(26.5f, 0, 2), FVector(2.2f, 2.2f, 6), AlongX);               // hook tip
		for (int32 i = 0; i < 3; ++i)
		{
			const float A = UE_TWO_PI * i / 3.f;
			const FVector Side(0, FMath::Cos(A), FMath::Sin(A));
			AddPart(O, R, K.Cube, Metal, FVector(24.f, 0, 2) + Side * 2.6f, FVector(5.5f, 0.8f, 0.8f),
				(FVector(-1.f, 0, 0) + Side * 0.7f).Rotation());                                             // claws
		}
		AddPart(O, R, K.Cube, Wood, FVector(-1.5f, 0, -5.5f), FVector(4.2f, 3.0f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Metal, FVector(3.2f, 0, -2.6f), FVector(4.5f, 1.0f, 0.7f));                 // trigger guard
		break;
	case EWeapon::SwapGun:
		// A slim dark body with a blue and an orange stripe crossing (there and back), a fat muzzle with a big white ball
		// in it and three more loaded on top.
		AddPart(O, R, K.Cube, Metal, FVector(7, 0, 1.6f), FVector(22, 3.4f, 4.4f));                      // body
		AddPart(O, R, K.Cyl, Metal, FVector(23, 0, 2), FVector(5.6f, 5.6f, 11), AlongX);                  // fat muzzle
		AddPart(O, R, K.Cyl, K.Glow, FVector(28.2f, 0, 2), FVector(6.2f, 6.2f, 0.9f), AlongX);            // blue rim
		AddPart(O, R, K.Sphere, K.White, FVector(28.4f, 0, 2), FVector(4.6f, 4.6f, 4.6f));                // ball in the bore
		for (int32 i = 0; i < 3; ++i)
		{
			AddPart(O, R, K.Sphere, K.White, FVector(8.f + i * 3.6f, 0, 5.2f), FVector(3.3f, 3.3f, 3.3f)); // loaded balls
			AddPart(O, R, K.Cube, Metal, FVector(6.2f + i * 3.6f, 0, 4.4f), FVector(0.5f, 3.6f, 1.8f));    // held by clips
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cube, K.Glow, FVector(7, Side * 1.75f, 1.6f), FVector(17, 0.25f, 0.8f), FRotator(9, 0, 0)); // crossing stripes
			AddPart(O, R, K.Cube, K.Orange, FVector(7, Side * 1.85f, 1.6f), FVector(17, 0.25f, 0.8f), FRotator(-9, 0, 0));
		}
		AddPart(O, R, K.Cube, Wood, FVector(-1.5f, 0, -5.5f), FVector(4.2f, 2.8f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Metal, FVector(3.2f, 0, -2.6f), FVector(4.5f, 1.0f, 0.7f));                 // trigger guard
		break;
	case EWeapon::JumpBoots:
		// A pair of red boots with white soles, a coiled spring under each.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const float X = Side * 1.5f, Y = Side * 5.f;
			AddPart(O, R, K.Cyl, K.Red, FVector(X - 3, Y, 8), FVector(6.5f, 6.5f, 11));                     // leg
			AddPart(O, R, K.Sphere, K.Red, FVector(X + 2, Y, 3), FVector(14, 6.8f, 7));                     // foot
			AddPart(O, R, K.Cyl, K.White, FVector(X - 3, Y, 13.4f), FVector(7.2f, 7.2f, 1.4f));             // cuff
			AddPart(O, R, K.Cube, K.White, FVector(X + 1.5f, Y, -0.4f), FVector(14, 6.2f, 1.4f));           // sole
			for (int32 i = 0; i < 3; ++i)
			{
				AddPart(O, R, K.Cyl, Metal, FVector(X, Y, -2.f - i * 1.7f), FVector(5.5f, 5.5f, 0.7f), FRotator(12, 0, 0)); // spring
			}
			AddPart(O, R, K.Cube, K.Spark, FVector(X - 5.5f, Y, 6), FVector(5, 0.8f, 3), FRotator(35, 0, 0)); // little wing
		}
		break;
	case EWeapon::Dash:
		// Three glowing arrow-heads one behind the other: >>>
		for (int32 i = 0; i < 3; ++i)
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				AddPart(O, R, K.Cube, i == 1 ? K.White : K.Glow, FVector(-9.f + i * 9.f, 0, 4.f + Side * 4.2f), FVector(13, 2.2f, 3.2f), FRotator(Side * -45.f, 0, 0));
			}
		}
		break;
	case EWeapon::Instinct:
		// A red heart: a square standing on its corner, a disc on each of its upper sides.
		AddPart(O, R, K.Cube, K.Red, FVector(0, 0, 2), FVector(12, 4, 12), FRotator(45, 0, 0));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cyl, K.Red, FVector(Side * 4.24f, 0, 6.24f), FVector(12, 12, 4), FRotator(0, 0, 90));
		}
		break;
	case EWeapon::Rage:
		// A fire: a big flame between two small ones, each a ball with a pointed tip, a bright core in the middle.
		for (int32 i = -1; i <= 1; ++i)
		{
			const float D = i == 0 ? 13.f : 8.f, X = i * 7.6f;
			AddPart(O, R, K.Sphere, i == 0 ? K.Red : K.Orange, FVector(X, 0, D * 0.5f - 4.f), FVector(D, D * 0.7f, D));
			AddPart(O, R, K.Cone ? K.Cone : K.Sphere, i == 0 ? K.Red : K.Orange, FVector(X, 0, D * 1.22f - 4.f), FVector(D * 0.92f, D * 0.64f, D * 1.2f));
		}
		AddPart(O, R, K.Sphere, K.Spark, FVector(0, 0, 1.5f), FVector(6.5f, 10.5f, 8.f));
		break;
	case EWeapon::Thighs:
	{
		// A roasted chicken thigh: a white bone with two knobs in the hand, a fat drop of golden brown meat in front.
		AddPart(O, R, K.Cyl, K.White, FVector(-1, 0, 0), FVector(1.5f, 1.5f, 10), AlongX);                 // bone
		AddPart(O, R, K.Sphere, K.White, FVector(-6, 0.9f, 0), FVector(2.4f, 2.2f, 2.2f));                 // knobs
		AddPart(O, R, K.Sphere, K.White, FVector(-6, -0.9f, 0), FVector(2.4f, 2.2f, 2.2f));
		USceneComponent* Meat = NewObject<USceneComponent>(O);
		Meat->SetupAttachment(R);
		Meat->SetRelativeLocation(FVector(2, 0, 0));
		Meat->ComponentTags.Add(MeatTag);
		Meat->RegisterComponent();
		// A fat end, a cone narrowing down to the bone, and a few darker crisp stripes over the back.
		AddPart(O, Meat, K.Sphere, K.Meat, FVector(8, 0, 0), FVector(8.6f, 7.6f, 7.2f));
		AddPart(O, Meat, K.Cone ? K.Cone : K.Sphere, K.Meat, FVector(1.6f, 0, 0), FVector(7.4f, 7.0f, 10.5f), FRotator(90, 0, 0));
		for (int32 i = 0; i < 3; ++i)
		{
			const float X = 5.8f + i * 1.9f;
			const float D = 7.75f * FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square((X - 8.f) / 4.3f)));
			AddPart(O, Meat, K.Cyl, K.Crust, FVector(X, 0, 0.12f), FVector(D * 0.955f, D, 0.45f), AlongX);  // grill marks
		}
		break;
	}
	case EWeapon::Pistol:
		// A semi-automatic pistol: slide on a frame, angled grip, sights.
		AddPart(O, R, K.Cube, Metal, FVector(7, 0, 2.2f), FVector(19, 3.0f, 3.2f));                       // slide
		AddPart(O, R, K.Cube, Metal, FVector(9, 0, 3.9f), FVector(14, 1.2f, 0.3f));                       // slide top rib
		AddPart(O, R, K.Cube, Metal, FVector(6, 0, -0.2f), FVector(15, 2.6f, 2.0f));                      // frame
		AddPart(O, R, K.Cyl, Metal, FVector(16.8f, 0, 2.3f), FVector(1.3f, 1.3f, 1.4f), AlongX);          // muzzle
		AddPart(O, R, K.Cube, Wood, FVector(-1.5f, 0, -5.5f), FVector(4.2f, 2.9f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Metal, FVector(3.2f, 0, -2.6f), FVector(4.5f, 1.0f, 0.7f));                 // trigger guard
		AddPart(O, R, K.Cube, Metal, FVector(3.0f, 0, -1.6f), FVector(0.6f, 0.6f, 1.6f), FRotator(10, 0, 0)); // trigger
		AddPart(O, R, K.Cube, Metal, FVector(15.5f, 0, 4.1f), FVector(0.8f, 0.6f, 0.9f));                 // front sight
		AddPart(O, R, K.Cube, Metal, FVector(-1.5f, 0, 4.1f), FVector(0.8f, 2.2f, 0.9f));                 // rear sight
		break;
	case EWeapon::Shock:
		// Chunky body, a glowing core showing through three coil rings, two prongs the lightning jumps from.
		AddPart(O, R, K.Cube, Metal, FVector(5, 0, 1), FVector(20, 6, 6));                                // body
		AddPart(O, R, K.Cyl, K.Glow, FVector(14, 0, 1.5f), FVector(2.6f, 2.6f, 14), AlongX);              // glowing core
		for (int32 i = 0; i < 3; ++i)
		{
			AddPart(O, R, K.Cyl, Metal, FVector(9 + i * 4.5f, 0, 1.5f), FVector(5.2f, 5.2f, 1.2f), AlongX); // coil rings
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cube, Metal, FVector(23, Side * 2.2f, 1.5f), FVector(7, 0.9f, 0.9f), FRotator(0, -Side * 8.f, 0)); // prong
			AddPart(O, R, K.Sphere, K.Glow, FVector(26.5f, Side * 2.7f, 1.5f), FVector(1.6f, 1.6f, 1.6f));               // prong tip
		}
		AddPart(O, R, K.Cube, Wood, FVector(-1.5f, 0, -5.5f), FVector(4.2f, 3.2f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Metal, FVector(-6, 0, 2), FVector(5, 5, 5));                                // battery pack
		AddPart(O, R, K.Cube, K.Glow, FVector(-6, 2.6f, 2), FVector(3, 0.3f, 1.2f));                      // charge light
		break;
	case EWeapon::Shotgun:
		// Side-by-side double barrel: long barrels, wooden fore-end and stock.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cyl, Metal, FVector(19, Side * 1.45f, 2.2f), FVector(2.8f, 2.8f, 36), AlongX);
		}
		AddPart(O, R, K.Cube, Metal, FVector(19, 0, 3.6f), FVector(36, 1.2f, 0.6f));                      // rib
		AddPart(O, R, K.Cube, Wood, FVector(12, 0, 0), FVector(14, 5, 3));                                // fore-end
		AddPart(O, R, K.Cube, Metal, FVector(-1, 0, 1.2f), FVector(10, 5, 5.5f));                         // receiver
		AddPart(O, R, K.Cube, Metal, FVector(-1, 0, -2.6f), FVector(5, 1, 0.8f));                         // trigger guard
		AddPart(O, R, K.Cube, Wood, FVector(-6, 0, -4), FVector(4.5f, 4, 9), FRotator(-25, 0, 0));        // grip
		AddPart(O, R, K.Cube, Wood, FVector(-16, 0, -4.5f), FVector(16, 4.4f, 6), FRotator(-10, 0, 0));   // stock
		break;
	case EWeapon::Knife:
		// Combat knife held blade forward: wooden handle, cross guard, long blade with a slanted tip.
		AddPart(O, R, K.Cube, Wood, FVector(0, 0, 0), FVector(10, 2.6f, 3));                              // handle
		AddPart(O, R, K.Cube, Metal, FVector(5.6f, 0, 0), FVector(1, 2.4f, 5.5f));                        // guard
		AddPart(O, R, K.Cube, Metal, FVector(15, 0, 0.4f), FVector(18, 0.5f, 3.4f));                      // blade
		AddPart(O, R, K.Cube, Metal, FVector(25.2f, 0, 0.9f), FVector(4, 0.45f, 2.4f), FRotator(-28, 0, 0)); // tip
		AddPart(O, R, K.Cube, Metal, FVector(-5.5f, 0, 0), FVector(1.2f, 3, 3.4f));                       // pommel
		break;
	case EWeapon::Sniper:
		// Bolt-action sniper rifle: long thin barrel with a muzzle brake, big scope, wooden stock, bipod.
		AddPart(O, R, K.Cyl, Metal, FVector(36, 0, 2), FVector(2.2f, 2.2f, 56), AlongX);                  // barrel
		AddPart(O, R, K.Cube, Metal, FVector(64, 0, 2), FVector(4, 3.2f, 3.2f));                          // muzzle brake
		AddPart(O, R, K.Cube, Metal, FVector(2, 0, 1.5f), FVector(18, 4.4f, 5));                          // receiver
		AddPart(O, R, K.Cyl, Metal, FVector(3, 0, 7.5f), FVector(4, 4, 24), AlongX);                      // scope tube
		AddPart(O, R, K.Cyl, Metal, FVector(15.5f, 0, 7.5f), FVector(5.6f, 5.6f, 4), AlongX);             // objective bell
		AddPart(O, R, K.Cyl, Metal, FVector(-9.5f, 0, 7.5f), FVector(5, 5, 3), AlongX);                   // eyepiece
		AddPart(O, R, K.Cyl, K.Glow, FVector(17.6f, 0, 7.5f), FVector(4.6f, 4.6f, 0.3f), AlongX);         // lens glint
		AddPart(O, R, K.Cube, Metal, FVector(3, 0, 4.6f), FVector(3, 2, 1.6f));                           // scope mount
		AddPart(O, R, K.Cube, Metal, FVector(-1, 3.2f, 2.5f), FVector(1, 4, 1), FRotator(0, 0, 20));      // bolt handle
		AddPart(O, R, K.Sphere, Metal, FVector(-1, 5.2f, 2.0f), FVector(1.8f, 1.8f, 1.8f));               // bolt knob
		AddPart(O, R, K.Cube, Wood, FVector(18, 0, -0.5f), FVector(26, 4.6f, 3.6f));                      // fore-stock
		AddPart(O, R, K.Cube, Wood, FVector(-6, 0, -4), FVector(4.5f, 4, 9), FRotator(-22, 0, 0));        // grip
		AddPart(O, R, K.Cube, Wood, FVector(-20, 0, -2.5f), FVector(22, 4.6f, 7), FRotator(-6, 0, 0));    // stock
		AddPart(O, R, K.Cube, Metal, FVector(0, 0, -2.6f), FVector(5, 1, 0.8f));                          // trigger guard
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cube, Metal, FVector(30, Side * 1.6f, -2), FVector(1, 1, 9), FRotator(-30, 0, Side * 10.f)); // bipod legs (folded)
		}
		break;
	case EWeapon::Rifle:
		// The game's very first gun, part by part as it was then: a long steel receiver on a wooden fore-end, a slanted
		// box magazine, a short sight tube on top.
		AddPart(O, R, K.Cube, Metal, FVector(6, 0, 0), FVector(34, 5, 7));                                // receiver
		AddPart(O, R, K.Cyl, Metal, FVector(36, 0, 1.5f), FVector(2.6f, 2.6f, 40), AlongX);               // barrel
		AddPart(O, R, K.Cube, Wood, FVector(14, 0, -3.5f), FVector(30, 5.4f, 5));                         // fore-end
		AddPart(O, R, K.Cube, Wood, FVector(-17, 0, -4), FVector(20, 4.6f, 9), FRotator(-8, 0, 0));       // stock
		AddPart(O, R, K.Cube, Metal, FVector(4, 0, -8), FVector(6, 3.6f, 12), FRotator(10, 0, 0));        // magazine
		AddPart(O, R, K.Cube, Metal, FVector(-6, 0, -7), FVector(4, 3, 8), FRotator(-15, 0, 0));          // grip
		AddPart(O, R, K.Cyl, Metal, FVector(8, 0, 6), FVector(3, 3, 16), AlongX);                         // sight tube
		break;
	case EWeapon::Blaster:
		// Small red handgun: stubby body, fat glowing muzzle ring, red core showing through vents.
		AddPart(O, R, K.Cube, K.Red, FVector(5, 0, 2), FVector(13, 3.4f, 3.6f));                         // body
		AddPart(O, R, K.Cyl, K.Red, FVector(12, 0, 2), FVector(3.6f, 3.6f, 3), AlongX);                  // muzzle block
		AddPart(O, R, K.Cyl, K.RedGlow, FVector(13.6f, 0, 2), FVector(2.4f, 2.4f, 0.4f), AlongX);        // glowing bore
		for (int32 i = 0; i < 3; ++i)
		{
			AddPart(O, R, K.Cube, K.RedGlow, FVector(2.5f + i * 2.6f, 0, 3.9f), FVector(1.2f, 2.2f, 0.3f)); // vents
		}
		AddPart(O, R, K.Cube, Metal, FVector(5, 0, -0.2f), FVector(11, 2.8f, 1.2f));                     // dark frame
		AddPart(O, R, K.Cube, K.Red, FVector(-1, 0, -4.8f), FVector(4, 3, 8.5f), FRotator(-14, 0, 0));   // grip
		AddPart(O, R, K.Cube, Metal, FVector(2.8f, 0, -2.4f), FVector(4, 1, 0.7f));                      // trigger guard
		break;
	case EWeapon::MachineGun:
		// Belt-fed machine gun: perforated barrel shroud, box receiver, ammo box under it with a belt, carry handle,
		// folded bipod, skeleton stock.
		AddPart(O, R, K.Cyl, Metal, FVector(30, 0, 2), FVector(2, 2, 38), AlongX);                        // barrel
		AddPart(O, R, K.Cyl, Metal, FVector(22, 0, 2), FVector(4, 4, 20), AlongX);                        // shroud
		for (int32 i = 0; i < 4; ++i)
		{
			AddPart(O, R, K.Cyl, Wood, FVector(15 + i * 4.5f, 0, 2), FVector(4.3f, 4.3f, 0.8f), AlongX); // cooling rings
		}
		AddPart(O, R, K.Cube, Metal, FVector(48, 0, 2), FVector(4, 3, 3));                                // flash hider
		AddPart(O, R, K.Cube, Metal, FVector(2, 0, 1.5f), FVector(22, 6, 6.5f));                          // receiver
		AddPart(O, R, K.Cube, Metal, FVector(2, 0, 5.5f), FVector(16, 5, 1.2f));                          // feed cover
		AddPart(O, R, K.Cube, Wood, FVector(4, 0, -5.5f), FVector(10, 6.5f, 7));                          // ammo box
		AddPart(O, R, K.Cube, K.Glow, FVector(4, -3.4f, -2.5f), FVector(7, 0.4f, 1.0f));                  // belt
		AddPart(O, R, K.Cube, Metal, FVector(6, 0, 8.5f), FVector(8, 1.2f, 1.2f));                        // carry handle
		AddPart(O, R, K.Cube, Metal, FVector(-6, 0, -5), FVector(4.5f, 3.6f, 9), FRotator(-22, 0, 0));    // grip
		AddPart(O, R, K.Cube, Metal, FVector(-18, 0, 0), FVector(18, 2, 2));                              // stock bar
		AddPart(O, R, K.Cube, Metal, FVector(-26, 0, -2), FVector(2.5f, 4, 8));                           // butt plate
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cube, Metal, FVector(36, Side * 1.6f, -1.5f), FVector(1, 1, 8), FRotator(-60, 0, Side * 8.f)); // bipod legs
		}
		break;
	case EWeapon::Laser:
		// Sleek laser gun: white body over a dark frame, a long thin emitter barrel ending in a glowing red lens, red
		// light strips along the sides, a glowing power cell at the back.
		AddPart(O, R, K.Cube, K.White, FVector(6, 0, 2), FVector(20, 4, 4.4f));                           // body
		AddPart(O, R, K.Cube, Metal, FVector(6, 0, -0.5f), FVector(18, 3.4f, 1.6f));                      // frame
		AddPart(O, R, K.Cyl, Metal, FVector(21, 0, 2), FVector(2.4f, 2.4f, 14), AlongX);                  // emitter barrel
		for (int32 i = 0; i < 3; ++i)
		{
			AddPart(O, R, K.Cyl, K.White, FVector(17 + i * 3.5f, 0, 2), FVector(3.6f, 3.6f, 1.0f), AlongX); // cooling rings
		}
		AddPart(O, R, K.Cyl, Metal, FVector(28, 0, 2), FVector(3.4f, 3.4f, 1.6f), AlongX);                // lens housing
		AddPart(O, R, K.Cyl, K.RedGlow, FVector(28.9f, 0, 2), FVector(2.4f, 2.4f, 0.4f), AlongX);         // red lens
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cube, K.RedGlow, FVector(6, Side * 2.05f, 2.4f), FVector(16, 0.2f, 0.6f));    // light strips
		}
		AddPart(O, R, K.Cube, K.White, FVector(4, 0, 4.6f), FVector(10, 1.6f, 1.0f));                     // top rail
		AddPart(O, R, K.Cube, Metal, FVector(-5.5f, 0, 2.5f), FVector(4, 4.4f, 4.4f));                    // power cell
		AddPart(O, R, K.Cube, K.RedGlow, FVector(-5.5f, 2.3f, 2.5f), FVector(2.4f, 0.2f, 2.4f));          // cell light
		AddPart(O, R, K.Cube, Metal, FVector(-1.5f, 0, -5.5f), FVector(4.2f, 3.0f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Metal, FVector(3.2f, 0, -2.6f), FVector(4.5f, 1.0f, 0.7f));                 // trigger guard
		break;
	case EWeapon::WallGun:
		// Big chunky launcher: boxy body, wide square barrel, a stack of white bricks loaded on top, orange stripes.
		AddPart(O, R, K.Cube, Metal, FVector(8, 0, 2), FVector(34, 10, 10));                               // body
		AddPart(O, R, K.Cube, Metal, FVector(33, 0, 2), FVector(18, 8, 8));                                // barrel
		AddPart(O, R, K.Cube, Metal, FVector(42, 0, 2), FVector(3, 11, 11));                               // muzzle frame
		AddPart(O, R, K.Cube, K.White, FVector(41, 0, 2), FVector(2, 6.5f, 4));                            // brick in the bore
		for (int32 i = 0; i < 3; ++i)
		{
			AddPart(O, R, K.Cube, K.White, FVector(2 + i * 8.5f, 0, 8.6f), FVector(8, 5, 3.2f));         // loaded bricks
		}
		AddPart(O, R, K.Cube, Metal, FVector(10, 0, 7), FVector(30, 7, 0.6f));                             // brick rail
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddPart(O, R, K.Cube, K.Orange, FVector(8, Side * 5.1f, 2), FVector(26, 0.3f, 2.2f));         // stripes
		}
		AddPart(O, R, K.Cube, Wood, FVector(-1, 0, -6.5f), FVector(4.6f, 3.6f, 10), FRotator(-14, 0, 0)); // grip
		AddPart(O, R, K.Cube, Wood, FVector(24, 0, -5.5f), FVector(4, 3.4f, 8), FRotator(8, 0, 0));       // front grip
		AddPart(O, R, K.Cube, Metal, FVector(3, 0, -3.8f), FVector(6, 1.2f, 0.8f));                       // trigger guard
		AddPart(O, R, K.Cube, Metal, FVector(-13, 0, 1), FVector(10, 6, 8));                               // back end
		break;
	case EWeapon::Rocket:
		// Shoulder-fired tube: army green, flared ends, a small sight on top, a rocket's nose poking out of the front.
		AddPart(O, R, K.Cyl, K.Olive, FVector(14, 0, 3), FVector(5.2f, 5.2f, 44), AlongX);                 // tube
		AddPart(O, R, K.Cyl, Metal, FVector(36, 0, 3), FVector(6.4f, 6.4f, 2.4f), AlongX);                 // front ring
		AddPart(O, R, K.Cyl, Metal, FVector(-8.5f, 0, 3), FVector(6.8f, 6.8f, 3), AlongX);                 // rear bell
		AddPart(O, R, K.Cone, K.Olive, FVector(39, 0, 3), FVector(3.8f, 3.8f, 4.5f), AlongX);              // rocket nose
		AddPart(O, R, K.Cube, Metal, FVector(22, -1.2f, 6.4f), FVector(4, 1.4f, 2));                       // sight
		AddPart(O, R, K.Cube, K.Glow, FVector(24.1f, -1.2f, 6.4f), FVector(0.2f, 1.f, 1.2f));               // sight lens
		AddPart(O, R, K.Cube, Wood, FVector(0, 0, -2.5f), FVector(3.6f, 2.8f, 8), FRotator(-14, 0, 0));    // grip
		AddPart(O, R, K.Cube, Wood, FVector(16, 0, -1.5f), FVector(3.2f, 2.6f, 6), FRotator(6, 0, 0));     // front grip
		AddPart(O, R, K.Cube, Metal, FVector(3.5f, 0, -0.4f), FVector(4.5f, 1, 0.6f));                     // trigger guard
		for (int32 i = 0; i < 2; ++i)
		{
			AddPart(O, R, K.Cyl, K.Orange, FVector(29 - i * 26.f, 0, 3), FVector(5.5f, 5.5f, 1.1f), AlongX); // warning bands
		}
		break;
	case EWeapon::C4:
		// A block of plastic explosive taped up, a detonator with a blinking red light and wires.
		AddPart(O, R, K.Cube, K.Putty, FVector(4, 0, 0), FVector(12, 7, 4.5f));                            // block
		for (int32 i = 0; i < 2; ++i)
		{
			AddPart(O, R, K.Cube, K.Black, FVector(0.5f + i * 7.f, 0, 0), FVector(1.4f, 7.3f, 4.8f));       // tape
		}
		AddPart(O, R, K.Cube, Metal, FVector(4, 0, 2.9f), FVector(5, 3.5f, 1.4f));                         // detonator
		AddPart(O, R, K.Sphere, K.RedGlow, FVector(5.5f, 0, 3.8f), FVector(1.1f, 1.1f, 1.1f));             // light
		AddPart(O, R, K.Cyl, K.Red, FVector(1, 1.2f, 3.2f), FVector(0.4f, 0.4f, 5), FRotator(0, 0, 70));   // wire
		AddPart(O, R, K.Cyl, K.Glow, FVector(1, -1.2f, 3.2f), FVector(0.4f, 0.4f, 5), FRotator(0, 0, -70)); // wire
		break;
	case EWeapon::Grenade:
		// Round green frag grenade: ribbed body, spoon lever and a ring pin.
		AddPart(O, R, K.Sphere, K.Olive, FVector(3, 0, 0), FVector(6.5f, 6.5f, 7.5f));                     // body
		for (int32 i = 0; i < 3; ++i)
		{
			AddPart(O, R, K.Cyl, K.Black, FVector(3, 0, -2.2f + i * 2.2f), FVector(6.8f, 6.8f, 0.4f));      // ribs
		}
		AddPart(O, R, K.Cyl, Metal, FVector(3, 0, 4.2f), FVector(2.6f, 2.6f, 2));                          // fuse cap
		AddPart(O, R, K.Cube, Metal, FVector(1.2f, 0, 2.5f), FVector(1, 1.6f, 6), FRotator(-12, 0, 0));    // spoon
		AddPart(O, R, K.Cyl, Metal, FVector(5, 0, 5), FVector(2.4f, 2.4f, 0.3f), FRotator(0, 0, 90));      // ring
		break;
	case EWeapon::LongGrenade:
		// Stick grenade: a long wooden handle with a green can on the front.
		AddPart(O, R, K.Cyl, Wood, FVector(2, 0, 0), FVector(2.6f, 2.6f, 22), AlongX);                     // handle
		AddPart(O, R, K.Cyl, K.Olive, FVector(16, 0, 0), FVector(6, 6, 9), AlongX);                        // head
		AddPart(O, R, K.Cyl, Metal, FVector(11.2f, 0, 0), FVector(6.3f, 6.3f, 0.8f), AlongX);              // rim
		AddPart(O, R, K.Cyl, Metal, FVector(-9.2f, 0, 0), FVector(3, 3, 1.2f), AlongX);                    // end cap
		break;
	case EWeapon::Dynamite:
		// Three red sticks taped together, a fuse with a glowing tip.
		for (int32 i = 0; i < 3; ++i)
		{
			const FVector P(3, (i - 1) * 2.7f, i == 1 ? 1.5f : 0.f);
			AddPart(O, R, K.Cyl, K.Dynamite, P, FVector(2.6f, 2.6f, 13), AlongX);                          // stick
		}
		for (int32 i = 0; i < 2; ++i)
		{
			AddPart(O, R, K.Cube, K.Black, FVector(-0.5f + i * 7.f, 0, 0.5f), FVector(1.f, 7.4f, 3.6f));    // tape
		}
		AddPart(O, R, K.Cyl, K.Black, FVector(10.5f, 0, 1.5f), FVector(0.4f, 0.4f, 5), FRotator(-60, 0, 0)); // fuse
		AddPart(O, R, K.Sphere, K.Spark, FVector(12, 0, 3.6f), FVector(1.3f, 1.3f, 1.3f));                 // spark
		break;
	default:
		break;
	}
}

void BuildRocket(AActor* O, USceneComponent* R, const FWeaponModelKit& K)
{
	if (!K.IsValid())
	{
		return;
	}
	const FRotator AlongX(-90, 0, 0);
	AddPart(O, R, K.Cyl, K.Olive, FVector(0, 0, 0), FVector(5, 5, 26), AlongX);       // body
	AddPart(O, R, K.Cone, K.Olive, FVector(16, 0, 0), FVector(5, 5, 7), AlongX);      // nose
	AddPart(O, R, K.Cyl, K.Orange, FVector(8, 0, 0), FVector(5.2f, 5.2f, 1.5f), AlongX); // band
	for (int32 i = 0; i < 4; ++i)
	{
		AddPart(O, R, K.Cube, K.Metal, FVector(-11, 0, 0), FVector(6, 0.5f, 11), FRotator(0, 0, 45.f + 90.f * i)); // fins
	}
	AddPart(O, R, K.Sphere, K.FireCore, FVector(-15, 0, 0), FVector(5, 5, 5));        // exhaust core
	AddPart(O, R, K.Cone, K.FireOuter, FVector(-22, 0, 0), FVector(6, 6, 14), FRotator(90, 0, 0)); // flame (points back)
}
}
