#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

class AActor;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Meshes + materials the weapon models are made of (engine primitives, procedural materials). */
struct ANDROIDGAME2_API FWeaponModelKit
{
	UStaticMesh* Cube = nullptr;
	UStaticMesh* Cyl = nullptr;
	UStaticMesh* Sphere = nullptr;
	UStaticMesh* Cone = nullptr;
	UStaticMesh* Barrel = nullptr; // the red barrel (null: made of the basic shapes, for silhouettes)
	UMaterialInterface* Metal = nullptr;
	UMaterialInterface* Wood = nullptr;
	UMaterialInterface* Flash = nullptr;
	UMaterialInterface* Glow = nullptr;  // electric blue-white (shock gun)
	UMaterialInterface* Red = nullptr;   // flat red paint (blaster)
	UMaterialInterface* RedGlow = nullptr; // bright red glow (blaster core, its blast)
	UMaterialInterface* GreenLight = nullptr; // the light of a place marked for a landmine
	UMaterialInterface* RedLight = nullptr; // a landmine's light: stays red (RedGlow burns out to white on the phone)
	UMaterialInterface* FireCore = nullptr;  // muzzle fire: white-hot centre...
	UMaterialInterface* FireOuter = nullptr; // ...orange flames round it
	UMaterialInterface* White = nullptr;     // wall gun: the white bricks it is loaded with
	UMaterialInterface* Orange = nullptr;    // wall gun: hazard stripes
	UMaterialInterface* Olive = nullptr;     // army green (wire gun, allies)
	UMaterialInterface* Putty = nullptr;     // pale paper (dynamite labels, fuse)
	UMaterialInterface* Dynamite = nullptr;  // dynamite sticks: red paper
	UMaterialInterface* Black = nullptr;     // tape, caps
	UMaterialInterface* Spark = nullptr;     // burning fuse / blinking light
	UMaterialInterface* PinkGlow = nullptr;  // confusion gun
	UMaterialInterface* Purple = nullptr;    // confusion gun's body
	UMaterialInterface* Meat = nullptr;      // chicken thigh: roasted golden brown...
	UMaterialInterface* Crust = nullptr;     // ...with darker crispy spots
	UMaterialInterface* Steel = nullptr;     // lighter brushed steel (barrels, rails, bolts)
	UMaterialInterface* Polymer = nullptr;   // matte charcoal tactical polymer (grips, stocks, handguards)
	UMaterialInterface* Brass = nullptr;     // metallic brass (ammo belt casings)
	UMaterialInterface* Copper = nullptr;    // warm copper-bronze (bullet tips)
	UMaterialInterface* OliveMetal = nullptr;// matte military olive drab metal (ammo box)
	UMaterialInterface* RifleGreen = nullptr;     // rifles (user's wish: all dark green): stock, fore-end, grip
	UMaterialInterface* RifleGreenDark = nullptr; // ...and a darker green for barrel, receiver, scope
	UMaterialInterface* BlastRed = nullptr;       // everything that explodes (user's wish: all red): tube, body, charge
	UMaterialInterface* BlastRedDark = nullptr;   // ...and a darker red for grips and handles

	/** Loads the assets; Glow is a dynamic instance owned by Outer. */
	static FWeaponModelKit Load(UObject* Outer);
	/** The same with strong flat colours that read on the white sign over an item on the ground (user's wish), day and night. */
	FWeaponModelKit InSignColours(UObject* Outer) const;
	/** The same in the colours of the weapon's kind: rifles dark green, explosives red, all others as they are. */
	FWeaponModelKit PaintedFor(EWeapon Weapon) const;
	bool IsValid() const { return Cube && Cyl && Sphere; }
};

/** What a weapon's colour tells (user's wish). */
enum class EWeaponPaint : uint8 { Own, RifleGreen, BlastRed };
constexpr EWeaponPaint PaintOf(EWeapon Weapon)
{
	switch (LooksLike(Weapon))
	{
	case EWeapon::Rifle: case EWeapon::Sniper:
		return EWeaponPaint::RifleGreen;
	case EWeapon::Blaster: case EWeapon::Rocket: case EWeapon::C4: case EWeapon::Grenade: case EWeapon::LongGrenade:
	case EWeapon::Dynamite: case EWeapon::Landmines: case EWeapon::Barrels:
		return EWeaponPaint::BlastRed;
	default:
		return EWeaponPaint::Own;
	}
}

/** Weapon models made of primitives, shared by the first-person view and the pick-ups on the ground. */
namespace WeaponModels
{
	/** The part of the chicken thigh that is eaten (shrinks bite by bite). */
	inline const FName MeatTag(TEXT("Meat"));
	/** Every weapon model is shown at twice its modelled size (in hand and on the ground). */
	constexpr float DisplayScale = 2.f;

	/** One part: Mesh scaled to SizeCm, no collision, no shadow. */
	ANDROIDGAME2_API UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat,
		const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator);
	/** Builds the weapon under Root (X forward, cm, grip at the origin). */
	ANDROIDGAME2_API void Build(AActor* Owner, USceneComponent* Root, EWeapon Weapon, const FWeaponModelKit& Kit);
	/** Muzzle position in the model's space. */
	ANDROIDGAME2_API FVector MuzzleOffset(EWeapon Weapon);
	/** Where the model sits relative to the first-person gun anchor (long guns further back). */
	ANDROIDGAME2_API FVector ViewOffset(EWeapon Weapon);
	/** The rocket in flight (X forward, centred). */
	ANDROIDGAME2_API void BuildRocket(AActor* Owner, USceneComponent* Root, const FWeaponModelKit& Kit);
}
