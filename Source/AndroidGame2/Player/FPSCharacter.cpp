#include "Player/FPSCharacter.h"
#include "Game/Shop.h"
#include "Components/SpotLightComponent.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Game/Cover.h"
#include "Game/Friendly.h"
#include "Player/AllySoldier.h"

#include "Camera/CameraComponent.h"
#include "Player/Landmine.h"
#include "Audio/GameAudio.h"
#include "Player/Footsteps.h"
#include "Player/ShotEffects.h"
#include "Player/WallBlock.h"
#include "Player/Barrel.h"
#include "Player/Explosives.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyCreature.h"
#include "World/CastleLayout.h"
#include "Player/WeaponModels.h"
#include "Player/CharacterFigure.h"
#include "World/CinematicShadows.h"
#include "Player/WeaponPickup.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "World/LabyrinthNav.h"
#include "World/LakeWorld.h"
#include "Game/LakeGameMode.h"
#include "Game/MultiRules.h"
#include "Game/CastleSurvivalRules.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Game/GameSettings.h"
#include "Game/GrandSurvivalRules.h"
#include "ProceduralMeshComponent.h"

namespace
{
	// Gun anchor in camera space when not aiming, and when aiming down the sights (sights just under the eye line).
	// The models are shown at WeaponModels::DisplayScale (2x), so they sit lower and further right than before.
	const FVector HipPos(36.f, 17.f, -21.f);
	const FVector AimPos(30.f, 0.f, -9.5f);
	constexpr int32 MaxDamageArrows = 6;
	constexpr float DamageArrowTime = 1.6f; // seconds a red arrow stays
	constexpr float HipFov = 85.f;
	constexpr int32 BoltPieces = 7;  // segments per lightning bolt
	constexpr int32 MaxBolts = 9;
	constexpr float BoltShowTime = 0.16f;
}

AFPSCharacter::AFPSCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	BaseEyeHeight = 66.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(HipFov);

	// The torch, carried at the camera (on only at night, UpdateTorch). The one light on the phone with real shadows:
	// trees, the house and rocks near the player throw them in its beam.
	Torch = CreateDefaultSubobject<USpotLightComponent>(TEXT("Torch"));
	Torch->SetupAttachment(Camera);
	Torch->SetRelativeLocation(FVector(10.f, 18.f, -14.f));
	Torch->SetMobility(EComponentMobility::Movable);
	Torch->SetIntensityUnits(ELightUnits::Candelas);
	Torch->SetIntensity(TorchRules::IntensityCd);
	Torch->SetLightColor(FLinearColor(1.f, 0.93f, 0.8f));
	Torch->SetAttenuationRadius(TorchRules::RangeM * 100.f);
	Torch->SetInnerConeAngle(TorchRules::InnerConeDeg);
	Torch->SetOuterConeAngle(TorchRules::OuterConeDeg);
	Torch->SetCastShadows(true);
	Torch->SetVisibility(false);

	GunRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GunRoot"));
	GunRoot->SetupAttachment(Camera);
	GunRoot->SetRelativeLocation(HipPos);
	GunRoot->SetRelativeScale3D(FVector(WeaponModels::DisplayScale));

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->JumpZVelocity = HighJumpSpeed;
	Move->JumpOffJumpZFactor = 0.5f; // (hopping off a creature stood on: the jump's gravity too)
	Move->AirControl = 0.35f;
	Move->MaxFlySpeed = 300.f;               // swimming (see UpdateSwimming)
	Move->BrakingDecelerationFlying = 700.f;
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->bOrientRotationToMovement = false;
	// Multiplayer: always seen by the other phone (the square's corners are > 150 m apart).
	SetNetCullDistanceSquared(FMath::Square(1000.f * 100.f));
}

void AFPSCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Health = MaxHealth; // a joined phone gets it from the host
	}
	bNetworked = GetNetMode() != NM_Standalone;
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsMultiplayer())
	{
		bMultiplayer = true;
		const MultiRules::EMap Map = Lake->GetMultiMap();
		Arsenal = MultiRules::ArsenalOf(Map);
		MultiGrenades = MultiRules::GrenadesOf(Map);
		Grenades = MultiGrenades;
		bEndlessShotgun = MultiRules::IsShotgunUnlimited(Map);
		TrustTheirPhone(true);
	}
	BuildViewModel();
	if (bNetworked)
	{
		// The gun in front of the camera is only for the one playing this character; the other player sees a figure.
		TArray<USceneComponent*> Children;
		GunRoot->GetChildrenComponents(true, Children);
		for (USceneComponent* Child : Children)
		{
			if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(Child))
			{
				P->SetOnlyOwnerSee(true);
			}
		}
		BuildThirdPersonBody();
		if (IsLocallyControlled())
		{
			SyncLocalCharacterLook();
		}
	}
}

void AFPSCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFPSCharacter, Health);
	DOREPLIFETIME(AFPSCharacter, RepCharacterLook);
	DOREPLIFETIME(AFPSCharacter, RepHeldWeapon);
}

void AFPSCharacter::TrustTheirPhone(bool bTrust)
{
	// The joined phone says where its player is, and the host believes it. Running, high jumps, a dash, the blaster's kick, a
	// shove and a fall off the castle happen there only; the host, which knows nothing of them, would pull the player back.
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bIgnoreClientMovementErrorChecksAndCorrection = true;
	Move->bServerAcceptClientAuthoritativePosition = bTrust;
}

void AFPSCharacter::PlaceAt(const FVector& Where)
{
	// A joined phone saves up its moves, two at a time, and joining a new one to a saved one starts again from where the saved
	// one began: whoever was put somewhere else in between would be back at once. So send what is saved first.
	GetCharacterMovement()->FlushServerMoves();
	SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
}

void AFPSCharacter::BuildThirdPersonBody()
{
	if (CharacterFigure)
	{
		return;
	}
	CharacterFigure = NewObject<UCharacterFigureComponent>(this, TEXT("CharacterFigure"));
	CharacterFigure->SetupAttachment(GetCapsuleComponent());
	CharacterFigure->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	CharacterFigure->RegisterComponent();
	CharacterFigure->Build(/*bInOwnerNoSee=*/true, /*bInStudioChannel1=*/false, /*bInCastShadow=*/true);
	CharacterFigure->UpdateWorldLighting(GetWorld());
	ApplyCharacterLook();
	ApplyHeldWeapon();
}

void AFPSCharacter::SetCharacterLookForPreview(const FCharacterLook& Look, EWeapon Weapon, bool bVisibleToOwner)
{
	if (!CharacterFigure)
	{
		CharacterFigure = NewObject<UCharacterFigureComponent>(this, TEXT("CharacterFigure"));
		CharacterFigure->SetupAttachment(GetCapsuleComponent());
		CharacterFigure->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
		CharacterFigure->RegisterComponent();
		CharacterFigure->Build(!bVisibleToOwner, /*bInStudioChannel1=*/false, /*bInCastShadow=*/true);
		CharacterFigure->UpdateWorldLighting(GetWorld());
	}
	FCharacterLook Clean = Look;
	Clean.Sanitize();
	RepCharacterLook = Clean.Pack();
	RepHeldWeapon = uint8(FMath::Clamp(int32(Weapon), 0, int32(EWeapon::Count) - 1));
	CharacterFigure->ApplyLook(Clean);
	CharacterFigure->SetHeldWeapon(GetReplicatedHeldWeapon());
	if (bVisibleToOwner)
	{
		// Hide the first-person view model permanently (as SetOnlyOwnerSee(true) does for remote viewers in real
		// multiplayer) so preview & in-game shots show exactly what the other phone sees: one weapon in the figure's hands.
		if (GunRoot)
		{
			TArray<USceneComponent*> GunChildren;
			GunRoot->GetChildrenComponents(true, GunChildren);
			for (USceneComponent* Child : GunChildren)
			{
				if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(Child))
				{
					P->SetOnlyOwnerSee(true);
					P->SetHiddenInGame(true);
				}
			}
		}
		TArray<UPrimitiveComponent*> Prims;
		CharacterFigure->GetAllPrimitives(Prims);
		for (UPrimitiveComponent* P : Prims)
		{
			P->SetOwnerNoSee(false);
		}
	}
}

void AFPSCharacter::SyncLocalCharacterLook()
{
	if (!bNetworked || !IsLocallyControlled() || bLocalLookSynced)
	{
		return;
	}
	bLocalLookSynced = true;
	const FCharacterLook Local = FCharacterLook::LoadForPlay();
	const uint64 Packed = Local.Pack();
	const uint8 CurWeapon = uint8(FMath::Clamp(int32(Arsenal.GetCurrent()), 0, int32(EWeapon::Count) - 1));
	ApplyViewModelWeaponColor(Local.WeaponColor);
	UE_LOG(LogTemp, Log, TEXT("Multiplayer local look applied on %s: %s (weapon %s)"),
		HasAuthority() ? TEXT("host") : TEXT("client"), *Local.Describe(), FWeaponSpec::Get(EWeapon(CurWeapon)).Name);
	if (HasAuthority())
	{
		RepCharacterLook = Packed;
		RepHeldWeapon = CurWeapon;
		ApplyCharacterLook();
		ApplyHeldWeapon();
	}
	else
	{
		RepCharacterLook = Packed;
		RepHeldWeapon = CurWeapon;
		ServerSetCharacterLook(Packed);
		ServerSetHeldWeapon(CurWeapon);
	}
}

void AFPSCharacter::SyncHeldWeapon()
{
	if (!bNetworked || !IsLocallyControlled())
	{
		return;
	}
	const uint8 W = uint8(FMath::Clamp(int32(Arsenal.GetCurrent()), 0, int32(EWeapon::Count) - 1));
	if (HasAuthority())
	{
		if (RepHeldWeapon != W)
		{
			RepHeldWeapon = W;
			ApplyHeldWeapon();
		}
	}
	else
	{
		RepHeldWeapon = W;
		ServerSetHeldWeapon(W);
	}
}

void AFPSCharacter::ServerSetCharacterLook_Implementation(uint64 Packed)
{
	// Host validates & sanitizes every field sent by the joining phone.
	const FCharacterLook Clean = FCharacterLook::Unpack(Packed);
	RepCharacterLook = Clean.Pack();
	ApplyCharacterLook();
}

void AFPSCharacter::ServerSetHeldWeapon_Implementation(uint8 Weapon)
{
	RepHeldWeapon = Weapon < uint8(EWeapon::Count) ? Weapon : uint8(EWeapon::Pistol);
	ApplyHeldWeapon();
}

void AFPSCharacter::OnRep_CharacterLook()
{
	ApplyCharacterLook();
}

void AFPSCharacter::OnRep_HeldWeapon()
{
	ApplyHeldWeapon();
}

void AFPSCharacter::ApplyCharacterLook()
{
	const FCharacterLook Look = FCharacterLook::Unpack(RepCharacterLook);
	if (CharacterFigure)
	{
		CharacterFigure->ApplyLook(Look);
		CharacterFigure->UpdateWorldLighting(GetWorld());
	}
	if (bNetworked && !IsLocallyControlled() && RepCharacterLook != 0)
	{
		UE_LOG(LogTemp, Log, TEXT("Multiplayer partner look applied on %s: %s (weapon %s)"),
			HasAuthority() ? TEXT("host") : TEXT("client"), *Look.Describe(), FWeaponSpec::Get(GetReplicatedHeldWeapon()).Name);
	}
}

void AFPSCharacter::ApplyHeldWeapon()
{
	const EWeapon NewWeapon = GetReplicatedHeldWeapon();
	const bool bChanged = CharacterFigure && CharacterFigure->GetHeldWeapon() != NewWeapon;
	if (CharacterFigure)
	{
		CharacterFigure->SetHeldWeapon(NewWeapon);
	}
	if (bChanged && bNetworked && !IsLocallyControlled())
	{
		UE_LOG(LogTemp, Log, TEXT("Multiplayer partner weapon updated on %s: %s"),
			HasAuthority() ? TEXT("host") : TEXT("client"), FWeaponSpec::Get(NewWeapon).Name);
	}
}

void AFPSCharacter::ApplyViewModelWeaponColor(uint16 WeaponColor)
{
	if (!bMultiplayer && !bNetworked)
	{
		return; // single-player modes don't change
	}
	const uint16 CleanColor = WeaponColor < FCharacterLook::NumWeaponColors ? WeaponColor : 0;
	if (AppliedViewWeaponColor == CleanColor || WeaponRoots.Num() == 0)
	{
		return;
	}
	AppliedViewWeaponColor = CleanColor;
	const FWeaponModelKit Kit = UCharacterFigureComponent::MakeWeaponKit(this, CleanColor, /*bStudioLighting=*/false);
	if (!Kit.IsValid())
	{
		return;
	}
	for (int32 i = 0; i < WeaponRoots.Num(); ++i)
	{
		USceneComponent* Root = WeaponRoots[i];
		if (!Root)
		{
			continue;
		}
		TArray<USceneComponent*> OldParts;
		Root->GetChildrenComponents(true, OldParts);
		for (USceneComponent* C : OldParts)
		{
			if (IsValid(C))
			{
				C->DestroyComponent();
			}
		}
		WeaponModels::Build(this, Root, EWeapon(i), Kit);
		if (bNetworked)
		{
			TArray<USceneComponent*> NewParts;
			Root->GetChildrenComponents(true, NewParts);
			for (USceneComponent* C : NewParts)
			{
				if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C))
				{
					P->SetOnlyOwnerSee(true);
				}
			}
		}
		// Newly built child meshes default to visible; hide every root+children before ShowWeapon() reveals only Cur.
		Root->SetVisibility(false, true);
	}
	MeatPivot = nullptr;
	if (WeaponRoots.IsValidIndex(int32(EWeapon::Thighs)))
	{
		TArray<USceneComponent*> Parts;
		WeaponRoots[int32(EWeapon::Thighs)]->GetChildrenComponents(true, Parts);
		for (USceneComponent* P : Parts)
		{
			if (P->ComponentHasTag(WeaponModels::MeatTag))
			{
				MeatPivot = P;
			}
		}
	}
	ShowWeapon();
}

FVector AFPSCharacter::ThirdPersonMuzzle() const
{
	return CharacterFigure ? CharacterFigure->GetMuzzleWorldLocation() : GetActorLocation() + FVector(0, 0, 50.f);
}

void AFPSCharacter::StopDead()
{
	// For two the game goes on: whoever dies in the air (carried by a flyer) falls down instead of hanging there.
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bMultiplayer && !Move->IsMovingOnGround())
	{
		Move->SetMovementMode(MOVE_Falling);
	}
	else
	{
		Move->DisableMovement();
	}
}

void AFPSCharacter::OnRep_Health(float OldHealth)
{
	if (Health < OldHealth)
	{
		HurtFlash = 1.f;
	}
	if (Health <= 0.f && OldHealth > 0.f)
	{
		bWantsFire = false;
		bAiming = false;
		StopDead();
	}
	else if (Health > 0.f && OldHealth <= 0.f)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AFPSCharacter::Revive(const FTransform& Spawn)
{
	if (!HasAuthority())
	{
		return;
	}
	MaxHealth = GetBaseMaxHealth();
	Health = MaxHealth;
	RevivedAt = GetWorld()->GetTimeSeconds();
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	ResetToSpawn(Spawn);
	ApplyCharacterLook();
	ApplyHeldWeapon();
	if (!IsLocallyControlled())
	{
		ClientRevive(Spawn.GetLocation(), Spawn.Rotator().Yaw);
	}
	else
	{
		SyncHeldWeapon();
	}
}

void AFPSCharacter::ClientRevive_Implementation(FVector Location, float Yaw)
{
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	ResetToSpawn(FTransform(FRotator(0.f, Yaw, 0.f), Location));
	ApplyCharacterLook();
	ApplyHeldWeapon();
	SyncHeldWeapon();
}

void AFPSCharacter::UseWaveWeapons(MultiRules::EMap Map)
{
	bWaveWeapons = true;
	bEndlessShotgun = MultiRules::IsShotgunUnlimited(Map);
	Arsenal = MultiRules::ArsenalOf(Map);
	Grenades = MultiGrenades = MultiRules::GrenadesOf(Map);
}

void AFPSCharacter::NewLevelRefill()
{
	if (IsLocallyControlled())
	{
		RefillAll();
	}
	else
	{
		ClientRefill();
	}
}

void AFPSCharacter::ClientRefill_Implementation()
{
	RefillAll();
}

void AFPSCharacter::RefillAll()
{
	Grenades = MultiGrenades; // (0 but where one has them every wave)
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); bMultiplayer && Lake && Lake->IsCastle())
	{
		return; // (there the weapons come from the courtyard's floor)
	}
	RefillWeapons();
}

void AFPSCharacter::RefillWeapons()
{
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = Arsenal.GetWeaponInSlot(i);
		if (W != NoWeapon)
		{
			Arsenal.SetSlotState(i, FRifleState::FromSpec(FWeaponSpec::Get(W), Arsenal.GetUpgrades(W)));
		}
	}
	OnWeaponChanged();
}

void AFPSCharacter::ServerHitEnemy_Implementation(AEnemyBase* Enemy, float Damage, FVector_NetQuantizeNormal Dir, bool bHead)
{
	// The host checks it is a living enemy and a sane amount (no gun here does more than a few hundred).
	if (!IsValid(Enemy) || Enemy->IsDead() || IsDead() || Damage <= 0.f)
	{
		return;
	}
	Enemy->TakeNetHit(FMath::Min(Damage, 1000.f), Dir, bHead, Controller, this);
}

void AFPSCharacter::ShareShot(const TArray<FVector_NetQuantize>& Ends)
{
	if (!bNetworked)
	{
		return;
	}
	if (HasAuthority())
	{
		MulticastShot(uint8(Arsenal.GetCurrent()), Ends);
	}
	else
	{
		ServerShot(uint8(Arsenal.GetCurrent()), Ends);
	}
}

void AFPSCharacter::ServerShot_Implementation(uint8 Weapon, const TArray<FVector_NetQuantize>& Ends)
{
	TArray<FVector_NetQuantize> Capped = Ends;
	Capped.SetNum(FMath::Min(Capped.Num(), 16));
	MulticastShot(Weapon, Capped);
}

void AFPSCharacter::ShowShotForTrailer(const TArray<FVector_NetQuantize>& Ends)
{
	MulticastShot_Implementation(RepHeldWeapon, Ends);
}

void AFPSCharacter::MulticastShot_Implementation(uint8 Weapon, const TArray<FVector_NetQuantize>& Ends)
{
	if (IsLocallyControlled())
	{
		return; // the shooter drew it already
	}
	const FVector Muzzle = ThirdPersonMuzzle();
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(EWeapon(FMath::Min<uint8>(Weapon, uint8(EWeapon::Count) - 1)), Muzzle);
	}
	AShotEffects* Fx = Effects();
	if (!Fx)
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RemoteShot), true, this);
	for (const FVector& End : Ends)
	{
		// Where it landed: the splash for what is there on this phone.
		const FVector Dir = (End - Muzzle).GetSafeNormal();
		const FVector TraceEnd = End + Dir * 30.f;
		FHitResult Hit;
		const bool bHit = AEnemyBase::TraceShot(GetWorld(), Hit, Muzzle, TraceEnd, Params);
		FVector FxEnd;
		FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, Muzzle, TraceEnd, FxEnd);
		Impact.Scale = Ends.Num() > 1 ? 0.7f : 1.f;
		if (EWeapon(Weapon) == EWeapon::Laser || EWeapon(Weapon) == EWeapon::Blaster)
		{
			Fx->FireLaser(Muzzle, bHit ? FxEnd : End, Impact);
			continue;
		}
		Fx->FireTracer(Muzzle, bHit ? FxEnd : End, Impact);
	}
}

void AFPSCharacter::ClientHurtFrom_Implementation(FVector From)
{
	AddDamageArrow(From);
	HurtFlash = 1.f;
}

void AFPSCharacter::AddDamageArrow(const FVector& From)
{
	if (DamageArrows.Num() >= MaxDamageArrows)
	{
		DamageArrows.RemoveAt(0);
	}
	DamageArrows.Add({ From, 1.f });
}

void AFPSCharacter::BuildViewModel()
{
	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	if (!Kit.IsValid())
	{
		return;
	}
	// Every weapon there is gets a model (any of them can end up in hand via pick-ups); one is visible.
	WeaponRoots.Reset();
	for (int32 i = 0; i < int32(EWeapon::Count); ++i)
	{
		USceneComponent* Root = NewObject<USceneComponent>(this);
		Root->SetupAttachment(GunRoot);
		Root->SetRelativeLocation(WeaponModels::ViewOffset(EWeapon(i)));
		if (FWeaponSpec::Get(EWeapon(i)).IsThrown())
		{
			Root->SetRelativeScale3D(FVector(0.6f)); // grenades / C4 / dynamite: hand-sized, not doubled like the guns
		}
		if (EWeapon(i) == EWeapon::Thighs)
		{
			Root->SetRelativeScale3D(FVector(0.75f));
			Root->SetRelativeRotation(FRotator(52.f, -38.f, 0.f)); // held by the bone, the meat up
		}
		Root->RegisterComponent();
		WeaponModels::Build(this, Root, EWeapon(i), Kit);
		WeaponRoots.Add(Root);
	}

	// The chicken thigh gets smaller bite by bite.
	{
		TArray<USceneComponent*> Parts;
		WeaponRoots[int32(EWeapon::Thighs)]->GetChildrenComponents(true, Parts);
		for (USceneComponent* P : Parts)
		{
			if (P->ComponentHasTag(WeaponModels::MeatTag))
			{
				MeatPivot = P;
			}
		}
	}
	// The wire gun's wire and hook (world space, placed every frame while it is out).
	WireLine = WeaponModels::AddPart(this, GetRootComponent(), Kit.Cube, Kit.Metal, FVector::ZeroVector, FVector(1, 1, 1));
	WireHook = WeaponModels::AddPart(this, GetRootComponent(), Kit.Cone ? Kit.Cone : Kit.Sphere, Kit.Metal, FVector::ZeroVector, FVector(1, 1, 1));
	for (UStaticMeshComponent* P : { WireLine.Get(), WireHook.Get() })
	{
		P->SetUsingAbsoluteLocation(true);
		P->SetUsingAbsoluteRotation(true);
		P->SetUsingAbsoluteScale(true);
		P->SetVisibility(false);
	}

	// Muzzle fire: white-hot core, a long flame forward and four petals flaring out (sized/animated per shot).
	FireRoot = NewObject<USceneComponent>(this);
	FireRoot->SetupAttachment(GunRoot);
	FireRoot->RegisterComponent();
	FireCoreMat = Kit.FireCore;
	FireOuterMat = Kit.FireOuter;
	FireParts.Reset();
	UStaticMesh* FlameMesh = Kit.Cone ? Kit.Cone : Kit.Sphere;
	FireParts.Add(WeaponModels::AddPart(this, FireRoot, Kit.Sphere, Kit.FireCore, FVector::ZeroVector, FVector(1, 1, 1)));
	FireParts.Add(WeaponModels::AddPart(this, FireRoot, FlameMesh, Kit.FireOuter, FVector::ZeroVector, FVector(1, 1, 1)));
	FireParts.Add(WeaponModels::AddPart(this, FireRoot, FlameMesh, Kit.FireCore, FVector::ZeroVector, FVector(1, 1, 1)));
	for (int32 i = 0; i < 4; ++i)
	{
		FireParts.Add(WeaponModels::AddPart(this, FireRoot, FlameMesh, Kit.FireOuter, FVector::ZeroVector, FVector(1, 1, 1)));
	}
	FireJitter.SetNum(FireParts.Num());
	for (UStaticMeshComponent* P : FireParts)
	{
		P->SetVisibility(false);
	}
	// Blaster smoke: grey puffs (world space, placed every frame at the muzzle while it smokes).
	SmokePuffs.Reset();
	UMaterialInterface* SmokeMat = Kit.Metal;
	if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UMaterialInstanceDynamic* Grey = UMaterialInstanceDynamic::Create(Emissive, this);
		Grey->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.32f, 0.32f, 0.33f, 1.f));
		SmokeMat = Grey;
	}
	for (int32 i = 0; i < 7; ++i)
	{
		UStaticMeshComponent* Puff = WeaponModels::AddPart(this, GetRootComponent(), Kit.Sphere, SmokeMat, FVector::ZeroVector, FVector(1, 1, 1));
		Puff->SetUsingAbsoluteLocation(true);
		Puff->SetUsingAbsoluteScale(true);
		Puff->SetCastShadow(false);
		Puff->SetVisibility(false);
		SmokePuffs.Add(Puff);
	}
	BlueBoltMat = Kit.Glow;
	RedBoltMat = Kit.RedGlow;
	ImpactFlash = WeaponModels::AddPart(this, GetRootComponent(), Kit.Sphere, Kit.RedGlow, FVector::ZeroVector, FVector(1, 1, 1));
	ImpactFlash->SetUsingAbsoluteLocation(true);
	ImpactFlash->SetUsingAbsoluteScale(true);
	ImpactFlash->SetVisibility(false);

	// Lightning pool: world-space boxes, re-placed every frame while a bolt is shown.
	BoltSegments.Reset();
	for (int32 i = 0; i < BoltPieces * MaxBolts; ++i)
	{
		UStaticMeshComponent* Seg = WeaponModels::AddPart(this, GetRootComponent(), Kit.Cube, Kit.Glow, FVector::ZeroVector, FVector(1, 1, 1));
		Seg->SetUsingAbsoluteLocation(true);
		Seg->SetUsingAbsoluteRotation(true);
		Seg->SetUsingAbsoluteScale(true);
		Seg->SetVisibility(false);
		BoltSegments.Add(Seg);
	}
	ShowWeapon();
}

void AFPSCharacter::ShowWeapon()
{
	const EWeapon Cur = Arsenal.GetCurrent();
	const bool bHideForScope = IsScoped() || (Arsenal.State().IsEmpty() && (Arsenal.GetSpec().IsThrown() || Cur == EWeapon::Thighs || Cur == EWeapon::Barrels));
	for (int32 i = 0; i < WeaponRoots.Num(); ++i)
	{
		const bool bShow = i == int32(Cur) && !bHideForScope;
		if (WeaponRoots[i]->IsVisible() != bShow)
		{
			WeaponRoots[i]->SetVisibility(bShow, true);
		}
	}
	if (FireRoot)
	{
		FireRoot->SetRelativeLocation(WeaponModels::ViewOffset(Cur) + WeaponModels::MuzzleOffset(Cur));
	}
}

FVector AFPSCharacter::MuzzleWorld() const
{
	const EWeapon Cur = Arsenal.GetCurrent();
	return GunRoot ? GunRoot->GetComponentTransform().TransformPosition(WeaponModels::ViewOffset(Cur) + WeaponModels::MuzzleOffset(Cur)) : GetActorLocation();
}

void AFPSCharacter::SwitchWeapon()
{
	SelectSlot(Arsenal.NextCarriedSlot()); // skips empty slots (sold / never filled)
}

void AFPSCharacter::SelectSlot(int32 Slot)
{
	if (IsDead() || Slot == Arsenal.GetSlot())
	{
		return;
	}
	Arsenal.SelectSlot(Slot);
	OnWeaponChanged();
}

void AFPSCharacter::OnWeaponChanged()
{
	SwitchDip = 1.f;
	KnifeSwing = 0.f;
	if (!Arsenal.GetSpec().CanAim())
	{
		bAiming = false;
	}
	if (Arsenal.GetCurrent() != EWeapon::WireGun)
	{
		ReleaseWire();
	}
	bFirePressed = false;
	UpdateJumpPerk();
	ShowWeapon();
	SyncHeldWeapon();
}

void AFPSCharacter::UpdateJumpPerk()
{
	JumpMaxCount = Arsenal.bJumpBoots ? JumpRules::Jumps : 1;
}

bool AFPSCharacter::IsPickupBlocked() const
{
	const AWeaponPickup* P = NearbyPickup.Get();
	return P && !FArsenal::IsPerk(P->GetWeapon()) && FArsenal::IsBoundItem(Arsenal.GetCurrent())
		&& Arsenal.FirstEmptySlot() == INDEX_NONE && !Arsenal.Has(P->GetWeapon());
}

void AFPSCharacter::SetAiming(bool bAim)
{
	bAiming = bAim && !IsDead() && Arsenal.GetSpec().CanAim();
}

void AFPSCharacter::UpdateScopeMask()
{
	const bool bShow = bScopeMask && IsScoped() && IsLocallyControlled();
	if (!bShow)
	{
		if (ScopeMask && ScopeMask->IsVisible())
		{
			ScopeMask->SetVisibility(false);
		}
		return;
	}
	if (!ScopeMask)
	{
		ScopeMask = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		ScopeMask->SetupAttachment(Camera);
		ScopeMask->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ScopeMask->SetCastShadow(false);
		ScopeMask->SetOnlyOwnerSee(true);
		// A ring in the YZ plane, inner radius 1, out past the corners of the widest phone.
		constexpr int32 Sides = 48;
		TArray<FVector> V;
		TArray<int32> T;
		for (int32 i = 0; i <= Sides; ++i)
		{
			const float A = UE_TWO_PI * i / Sides;
			const FVector D(0.f, FMath::Cos(A), FMath::Sin(A));
			V.Add(D);
			V.Add(D * 7.f);
			if (i < Sides)
			{
				const int32 B = i * 2;
				T.Append({ B, B + 1, B + 2, B + 2, B + 1, B + 3, B, B + 2, B + 1, B + 2, B + 3, B + 1 }); // (both sides)
			}
		}
		ScopeMask->CreateMeshSection(0, V, T, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInterface* Emissive = AEnemyBase::LakeMaterial(TEXT("M_Emissive")))
		{
			UMaterialInstanceDynamic* Black = UMaterialInstanceDynamic::Create(Emissive, this);
			Black->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.f, 0.f, 0.f, 1.f));
			ScopeMask->SetMaterial(0, Black);
		}
		ScopeMask->RegisterComponent();
	}
	// As big as the HUD's round view (its radius: 0.46 of the screen's height, AFPSHUD), a little outside it.
	const APlayerController* PC = Cast<APlayerController>(GetController());
	int32 W = 0, H = 0;
	FVector At, Middle, Edge;
	if (PC)
	{
		PC->GetViewportSize(W, H);
	}
	if (H <= 0 || !PC->DeprojectScreenPositionToWorld(W * 0.5f, H * 0.5f, At, Middle) || !PC->DeprojectScreenPositionToWorld(W * 0.5f, H * 0.5f - H * 0.46f, At, Edge))
	{
		ScopeMask->SetVisibility(false);
		return;
	}
	constexpr float Ahead = 20.f; // cm, past the near clipping plane
	const float Cos = FMath::Clamp(float(Middle | Edge), 0.1f, 1.f);
	const float Radius = Ahead * FMath::Sqrt(1.f - Cos * Cos) / Cos * 1.05f;
	ScopeMask->SetRelativeLocation(FVector(Ahead, 0.f, 0.f));
	ScopeMask->SetRelativeScale3D(FVector(1.f, Radius, Radius));
	if (!ScopeMask->IsVisible())
	{
		ScopeMask->SetVisibility(true);
	}
}

bool AFPSCharacter::IsScoped() const
{
	return Arsenal.GetSpec().bScope && AimBlend > ScopeBlend;
}

AWeaponPickup* AFPSCharacter::GetPickupInReach() const
{
	return NearbyPickup.Get();
}

bool AFPSCharacter::TakePickup()
{
	AWeaponPickup* P = NearbyPickup.Get();
	if (!P || IsDead() || IsPickupBlocked())
	{
		return false;
	}
	const EWeapon Weapon = P->GetWeapon();
	if (FArsenal::IsPerk(Weapon))
	{
		// Put on: no slot, nothing left behind.
		Arsenal.SetPerk(Weapon, true);
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayGunShot(Weapon);
		}
		P->Destroy();
		OnWeaponChanged();
		return true;
	}
	const TOptional<FRifleState> LeftAmmo = P->GetLeftAmmo();
	const int32 Bullets = P->GetBullets();
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (GM && P->IsStartGun())
	{
		GM->OnStartGunTaken(Weapon);
	}
	// In Castle Defence (no shop), every floor weapon grants exact full level-0 ammo.
	const ALakeWorld* PickupMap = ALakeWorld::Find(GetWorld());
	const bool bCastleFullAmmo = (GM && GM->IsCastle()) || (bMultiplayer && PickupMap && PickupMap->IsCastle());
	if (const int32 Have = Arsenal.FindSlot(Weapon); Have != INDEX_NONE)
	{
		// Already carried: its ammo is filled up (one more magazine for those sold by the magazine) and the one on the
		// ground is used up.
		if (bCastleFullAmmo)
		{
			Arsenal.SetSlotState(Have, FRifleState::FromSpec(FWeaponSpec::Get(Weapon)));
		}
		else if (Bullets > 0)
		{
			Arsenal.AddBullets(Have, Bullets);
		}
		else if (PickupRules::GivesOneMagazine(Weapon))
		{
			Arsenal.AddMagazine(Have);
		}
		else
		{
			Arsenal.SetSlot(Have, Weapon);
		}
		P->Destroy();
		OnWeaponChanged();
		return true;
	}
	if (const int32 Free = Arsenal.FirstEmptySlot(); Free != INDEX_NONE)
	{
		// A free slot (a weapon was sold): it goes there and into the hand.
		Arsenal.SetSlot(Free, Weapon);
		if (bCastleFullAmmo)
		{
			Arsenal.SetSlotState(Free, FRifleState::FromSpec(FWeaponSpec::Get(Weapon)));
		}
		else if (Bullets > 0)
		{
			Arsenal.LoadBullets(Free, Bullets);
		}
		else if (PickupRules::GivesOneMagazine(Weapon))
		{
			Arsenal.LoadOneMagazine(Free);
		}
		if (LeftAmmo.IsSet())
		{
			Arsenal.SetSlotState(Free, LeftAmmo.GetValue());
		}
		Arsenal.SelectSlot(Free);
		P->Destroy();
		OnWeaponChanged();
		return true;
	}
	// The pick-up replaces the weapon in hand; the old one is left lying in its place.
	const bool bGrand = GM && GM->IsGrandCastle();
	if (bGrand)
	{
		Arsenal.SelectSlot(ALakeGameMode::GrandSlotToSwap(Arsenal));
	}
	const FRifleState DroppedState = Arsenal.State();
	const EWeapon Dropped = Arsenal.TakeWeapon(Weapon);
	if (bCastleFullAmmo)
	{
		Arsenal.SetSlotState(Arsenal.GetSlot(), FRifleState::FromSpec(FWeaponSpec::Get(Weapon)));
	}
	else if (Bullets > 0)
	{
		Arsenal.LoadBullets(Arsenal.GetSlot(), Bullets);
	}
	else if (PickupRules::GivesOneMagazine(Weapon))
	{
		Arsenal.LoadOneMagazine(Arsenal.GetSlot());
	}
	if (LeftAmmo.IsSet())
	{
		Arsenal.SetSlotState(Arsenal.GetSlot(), LeftAmmo.GetValue());
	}
	P->SetWeapon(Dropped);
	if (IsSpecialItem(Dropped) || bGrand)
	{
		P->LeaveWithAmmo(DroppedState);
	}
	OnWeaponChanged();
	return true;
}

void AFPSCharacter::FireForShots(EWeapon Weapon)
{
	if (Arsenal.GetCurrent() != Weapon)
	{
		Arsenal.TakeWeapon(Weapon);
		OnWeaponChanged();
		SwitchDip = 0.f;
	}
	if (Controller && Camera)
	{
		Camera->SetWorldRotation(Controller->GetControlRotation()); // the view was just turned: aim with it now
	}
	FireShot();
}

void AFPSCharacter::DetonateC4()
{
	if (IsDead())
	{
		return;
	}
	if (!bNetworked)
	{
		AExplosive::DetonateAll(GetWorld());
	}
	else if (HasAuthority())
	{
		MulticastDetonate();
	}
	else
	{
		ServerDetonate();
	}
}

void AFPSCharacter::ServerDetonate_Implementation()
{
	if (!IsDead())
	{
		MulticastDetonate();
	}
}

void AFPSCharacter::MulticastDetonate_Implementation()
{
	AExplosive::DetonateAll(GetWorld()); // (on the joined phone only the pictures: they vanish)
}

void AFPSCharacter::ResetToSpawn(const FTransform& Spawn)
{
	Rage = RageRules::FRage();
	FuryLeft = 0.f;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	ReleaseWire();
	StopDash();
	Dash = DashRules::FDash();
	WireMissTime = 0.f;
	Eating = ThighRules::FEating();
	bSwimming = false;
	bCrocHolding = false;
	bEatenByCroc = false;
	bKilledByLandmine = false;
	bThrownOffCastle = false;
	bFellOffCastle = false;
	bKilledByOwnBlast = false;
	CrocWatch = CrocodileRules::FWatch();
	LandmineWatch = LandmineRules::FWatch();
	BlastFlash = 0.f;
	Move->StopMovementImmediately();
	Move->SetMovementMode(MOVE_Walking);
	Move->FlushServerMoves(); // (see PlaceAt)
	TeleportTo(Spawn.GetLocation(), Spawn.Rotator(), false, true);
	if (Controller)
	{
		Controller->SetControlRotation(FRotator(0.f, Spawn.Rotator().Yaw, 0.f));
	}
	bWantsFire = false;
	bAiming = false;
	DamageArrows.Reset();
}

void AFPSCharacter::AddHealthBonus(float Amount, float Seconds)
{
	if (Amount <= 0.f)
	{
		return;
	}
	HealthBonuses.Add({ Amount, Seconds });
	MaxHealth += Amount;
	Health += Amount;
}

float AFPSCharacter::GetHealthBonusLeft() const
{
	float Left = 0.f;
	for (const FHealthBonus& B : HealthBonuses)
	{
		Left = FMath::Max(Left, B.Left);
	}
	return Left;
}

float AFPSCharacter::GetBaseMaxHealth() const
{
	return Shop::MaxHealthWith(BaseMaxHealth, MaxHealthLevel);
}

void AFPSCharacter::SetMaxHealthLevel(int32 Level)
{
	const float Before = GetBaseMaxHealth();
	MaxHealthLevel = FMath::Max(0, Level);
	const float Added = GetBaseMaxHealth() - Before; // (a timed bonus stays on top)
	MaxHealth += Added;
	Health = FMath::Clamp(Health + FMath::Max(0.f, Added), 0.f, MaxHealth);
}

void AFPSCharacter::UpdateCodes(float DeltaSeconds)
{
	InvincibleLeft = FMath::Max(0.f, InvincibleLeft - DeltaSeconds);
	for (int32 i = HealthBonuses.Num() - 1; i >= 0; --i)
	{
		FHealthBonus& B = HealthBonuses[i];
		B.Left -= DeltaSeconds;
		if (B.Left <= 0.f)
		{
			// The bonus wears off: the max goes back down (health only drops if it is now over the max).
			MaxHealth = FMath::Max(GetBaseMaxHealth(), MaxHealth - B.Amount);
			Health = FMath::Min(Health, MaxHealth);
			HealthBonuses.RemoveAt(i);
		}
	}
	for (int32 i = DamageArrows.Num() - 1; i >= 0; --i)
	{
		DamageArrows[i].Fresh -= DeltaSeconds / DamageArrowTime;
		if (DamageArrows[i].Fresh <= 0.f)
		{
			DamageArrows.RemoveAt(i);
		}
	}
}

void AFPSCharacter::Move(const FVector2D& Input)
{
	if (IsDead() || !Controller || bWired) // (the wire pulls in a straight line)
	{
		return;
	}
	const FRotator View = Controller->GetControlRotation();
	if (bSwimming)
	{
		// Swim where you look (dive by looking down).
		const FRotationMatrix R(FRotator(View.Pitch, View.Yaw, 0.f));
		AddMovementInput(R.GetUnitAxis(EAxis::X), Input.Y);
		AddMovementInput(R.GetUnitAxis(EAxis::Y), Input.X);
		return;
	}
	const FRotationMatrix R(FRotator(0.f, View.Yaw, 0.f));
	AddMovementInput(R.GetUnitAxis(EAxis::X), Input.Y);
	AddMovementInput(R.GetUnitAxis(EAxis::Y), Input.X);
}

void AFPSCharacter::Look(const FVector2D& DegreesYawPitch)
{
	if (!Controller || IsDead())
	{
		return;
	}
	// Slower turning when zoomed in, so aiming stays steady.
	const float Zoom = Camera ? Camera->FieldOfView / HipFov : 1.f;
	FRotator R = Controller->GetControlRotation();
	R.Yaw += DegreesYawPitch.X * Zoom;
	R.Pitch = FMath::Clamp(FRotator::NormalizeAxis(R.Pitch + DegreesYawPitch.Y * Zoom), -85.f, 85.f);
	Controller->SetControlRotation(R);
}

void AFPSCharacter::StartJump()
{
	if (IsDead())
	{
		return;
	}
	if (bSwimming)
	{
		Jump(); // swims up
		return;
	}
	// Remembered for a moment, so a press just before landing isn't lost.
	JumpWantedLeft = JumpBufferSeconds;
	TryWantedJump();
}

void AFPSCharacter::StopJump()
{
	// (A jump doesn't depend on how long the button is held: a very short tap must not cancel it.)
	if (bSwimming)
	{
		StopJumping();
	}
}

void AFPSCharacter::TryWantedJump()
{
	if (JumpWantedLeft <= 0.f || bPressedJump || bSwimming || IsDead() || !CanJump())
	{
		return;
	}
	JumpWantedLeft = 0.f;
	bGraceJump = CanJumpWhileFalling();
	// High with energy, low (and free) without.
	GetCharacterMovement()->JumpZVelocity = (Stamina.TryHighJump() ? HighJumpSpeed : HighJumpSpeed * FMath::Sqrt(FStamina::LowJumpFactor))
		* (Arsenal.bJumpBoots ? JumpRules::SpeedFactor() : 1.f);
	if (AGameAudio* Audio = Arsenal.bJumpBoots ? AGameAudio::Get(GetWorld()) : nullptr)
	{
		Audio->PlayGunShot(EWeapon::JumpBoots); // boing
	}
	Jump(); // (the movement component carries it out this frame or the next)
}

void AFPSCharacter::TickJump(float DeltaSeconds)
{
	const float Z = GetActorLocation().Z;
	JumpGraceLeft = FMath::Max(0.f, JumpGraceLeft - DeltaSeconds);
	if (GetCharacterMovement()->IsFalling() && !Dash.IsDashing())
	{
		// Wedged on a steep stone or between things: never "on the ground", so without this never able to jump.
		JumpStuckTime = FMath::Abs(Z - LastJumpTickZ) < 20.f * DeltaSeconds ? JumpStuckTime + DeltaSeconds : 0.f;
		if (JumpStuckTime >= JumpStuckSeconds)
		{
			JumpGraceLeft = JumpGraceSeconds;
			JumpCurrentCount = 0;
		}
	}
	else
	{
		JumpStuckTime = 0.f;
	}
	LastJumpTickZ = Z;
	TryWantedJump();
	JumpWantedLeft = FMath::Max(0.f, JumpWantedLeft - DeltaSeconds);
}

void AFPSCharacter::SetJumpGravity(bool bOn)
{
	if (bJumpGravity != bOn)
	{
		bJumpGravity = bOn;
		GetCharacterMovement()->GravityScale = bOn ? JumpGravity : 1.f;
	}
}

bool AFPSCharacter::CanJumpWhileFalling() const
{
	// (Multiplayer host, the other phone's player: that phone has already decided.)
	return JumpGraceLeft > 0.f || (bPressedJump && (bGraceJump || !IsLocallyControlled()));
}

void AFPSCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	JumpGraceLeft = 0.f;
	JumpStuckTime = 0.f;
	bGraceJump = false;
	bThrown = false;
	SetJumpGravity(true);
}

void AFPSCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	if (!GetCharacterMovement()->IsFalling())
	{
		bThrown = false;
		SetJumpGravity(false);
		return;
	}
	// Stepped off an edge: down as fast as after a jump. Only somebody thrown (the blaster's kick; let go by a flyer,
	// who had movement switched off) falls at ordinary gravity.
	SetJumpGravity(!bThrown && PrevMovementMode != MOVE_None);
	if (PrevMovementMode == MOVE_Walking || PrevMovementMode == MOVE_NavWalking)
	{
		JumpGraceLeft = JumpGraceSeconds;
	}
}

void AFPSCharacter::LaunchCharacter(FVector LaunchVelocity, bool bXYOverride, bool bZOverride)
{
	bThrown = true; // (the blaster's kick): as far as ever
	SetJumpGravity(false);
	Super::LaunchCharacter(LaunchVelocity, bXYOverride, bZOverride);
}

void AFPSCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (ViewShake.IsActive())
	{
		// Zoomed in (sniper scope) the same tilt would throw the picture about: less of it.
		const FRotator Shake = ViewShake.Rotation() * (OutResult.FOV / HipFov);
		OutResult.Rotation = (OutResult.Rotation.Quaternion() * Shake.Quaternion()).Rotator();
		OutResult.Location.Z += ViewShake.HeightCm();
	}
}

void AFPSCharacter::ShakeViews(UWorld* World, const FVector& Where, float Strength)
{
	if (!World)
	{
		return;
	}
	for (TActorIterator<AFPSCharacter> It(World); It; ++It)
	{
		It->ViewShake.Add(CastleSurvivalRules::GateShake(Strength, FVector::Dist(It->GetActorLocation(), Where) / 100.f));
	}
}

void AFPSCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ViewShake.Tick(DeltaSeconds);
	if (bNetworked && IsLocallyControlled() && !bLocalLookSynced)
	{
		SyncLocalCharacterLook();
	}
	if (CharacterFigure)
	{
		const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
		CharacterFigure->UpdateAnimation(DeltaSeconds, GetVelocity().Size2D(), MoveComp && MoveComp->IsFalling(), IsDead(), /*bInStudio=*/false);
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsLabyrinth())
		{
			CharacterFigure->SetIndoors(!Lake->GetLabyrinthNav().IsOpenAbove(Lake->ToMetres(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight()))));
		}
		CinematicShadows::Mark(this);
	}
	UpdateSwimming(DeltaSeconds);
	if (const AActor* Flyer = GrabbedBy.Get())
	{
		// Joined phone: hanging under the flyer wherever it is (as AEnemyCreature::TickGrab holds them on the host).
		PlaceAt(Flyer->GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() + Flyer->GetSimpleCollisionHalfHeight() * 0.55f));
	}
	TickWire(DeltaSeconds);
	TickDash(DeltaSeconds);
	TickRage(DeltaSeconds);
	FuryLeft = FMath::Max(0.f, FuryLeft - DeltaSeconds);
	TickJump(DeltaSeconds);
	if (!bNetworked || IsLocallyControlled())
	{
		UpdateTorch(); // the torch writes the shared material parameters: only the one we play
	}
	{
		UCharacterMovementComponent* Move = GetCharacterMovement();
		const bool bRunningNow = !bSwimming && !IsDead() && Move->IsMovingOnGround() && GetVelocity().Size2D() > WalkSpeed * 0.5f;
		Stamina.Tick(DeltaSeconds, bRunningNow);
		if (IsPlanting())
		{
			Stamina.Energy = 1.f; // (the places may be far apart)
		}
		Move->MaxWalkSpeed = WalkSpeed * Stamina.SpeedFactor();
	}

	if (TurnLeft > 0.f && Controller)
	{
		// The 180 turn: swing round quickly (not a jump cut, so it is clear what happened).
		const float Step = FMath::Min(TurnLeft, 180.f * DeltaSeconds / TurnTime);
		TurnLeft -= Step;
		FRotator R = Controller->GetControlRotation();
		R.Yaw += Step;
		Controller->SetControlRotation(R);
	}
	UpdateCodes(DeltaSeconds);
	Arsenal.Tick(DeltaSeconds);
	if (!IsDead() && Arsenal.GetCurrent() != NoWeapon && Arsenal.State().Ammo <= 0 && Arsenal.State().Cooldown <= 0.f)
	{
		// An empty gun that has been given bullets again (an ammo box, a magazine) loads by itself: AUTO FIRE never pulls the
		// trigger of an empty one, so nothing else would start it but the R button. (Does nothing without bullets.)
		Arsenal.State().StartReload();
	}
	if (HasUnlimitedPistol())
	{
		MultiRules::KeepUnlimitedFull(Arsenal, bEndlessShotgun); // these never run out (the HUD shows only their magazine)
	}
	// AUTO FIRE (settings): the gun fires by itself while the crosshair is on an enemy. (Networked: only for the
	// player we play; the other player's copy here never fires by itself.)
	const FWeaponSpec& HeldSpec = Arsenal.GetSpec();
	const EWeapon Held = Arsenal.GetCurrent();
	const float AutoRange = Held == EWeapon::DarkLaser ? SpecialRules::DarkVisionCm : HeldSpec.AutoFireRangeCm(); // never at what can't be seen
	const bool bPressed = bFirePressed;
	bFirePressed = false;
	MarkMessageLeft = FMath::Max(0.f, MarkMessageLeft - DeltaSeconds);
	if (IsPlanting() && bPressed)
	{
		MarkMine();
	}
	TickEating(DeltaSeconds);
	// Empty and FIRE is pressed: NO AMMO for as long as it is held. (After the last bullet not before its shot is over: a tap
	// that fired it isn't a tap on an empty gun.)
	bNoAmmo = (bWantsFire || bPressed) && !IsDead() && Held != NoWeapon && Held != EWeapon::Thighs && Held != EWeapon::Barrels && Arsenal.State().IsEmpty()
		&& (bPressed || bNoAmmo || Arsenal.State().Cooldown <= 0.f);
	// One shot per press: holding FIRE must not let go of the wire again or swap straight back.
	const bool bOncePerPress = Held == EWeapon::WireGun || Held == EWeapon::SwapGun || Held == EWeapon::Confusion || Held == EWeapon::Barrels;
	bool bTrigger = !IsPlanting() && (bOncePerPress ? bPressed : bWantsFire && Held != EWeapon::Thighs);
	NoRoomLeft = Held == EWeapon::Barrels ? FMath::Max(0.f, NoRoomLeft - DeltaSeconds) : 0.f;
	if (FVector Spot; bTrigger && Held == EWeapon::Barrels && !IsDead() && Arsenal.State().CanFireNow())
	{
		bTrigger = FindBarrelSpot(Spot); // no barrel is lost where there is no room for it
		NoRoomLeft = bTrigger ? 0.f : 1.2f;
	}
	const ALakeGameMode* TutorialMode = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bFireFirst = TutorialMode && TutorialMode->IsTutorial() && !TutorialRules::AllowsAutoFire(TutorialMode->GetTutorial().Step); // FIRE is to be tried first
	const bool bAutoFire = !bWantsFire && !bFireFirst && !IsDead() && !IsPlanting() && Arsenal.GetCurrent() != NoWeapon && FGameSettings::Get().bAutoFire
		&& (!bNetworked || IsLocallyControlled())
		&& HeldSpec.CanAutoFire() && Arsenal.State().CanFireNow() && IsAimingAtEnemy(AutoRange) && !IsBarrelInFrontOfGun(HeldSpec);
	const bool bBlasterInHand = Arsenal.GetCurrent() == EWeapon::Blaster;
	BlasterHeat.Tick(DeltaSeconds, bBlasterInHand && Arsenal.State().IsReloading());
	const bool bContinuousShock = HeldSpec.IsContinuous() && Arsenal.GetCurrent() == EWeapon::Shock;
	if (bContinuousShock)
	{
		if ((bWantsFire || bAutoFire) && !IsDead() && Arsenal.State().CanFireNow())
		{
			TickShockStream(DeltaSeconds);
		}
		else
		{
			ShockAmmoCarry = 0.f;
			ShockSplashAccum = 0.f;
			SendShockDamage();
		}
	}
	else if (Held == EWeapon::WireGun && bPressed && bWired)
	{
		ReleaseWire(); // the next press shoots again
	}
	else if ((bTrigger || bAutoFire) && !IsDead() && Arsenal.GetCurrent() != NoWeapon && !(bBlasterInHand && !BlasterHeat.CanFire())
		&& Arsenal.State().TryFire())
	{
		FireShot();
		if (bBlasterInHand)
		{
			BlasterHeat.OnShot();
		}
	}
	UpdateReloadSound();
	UpdateBlasterSmoke(DeltaSeconds);
	// A thrown weapon used up (last grenade gone): the slot frees up, unless it was the only weapon.
	if (Arsenal.GetSpec().IsThrown() && Arsenal.State().IsEmpty() && Arsenal.NumWeapons() > 1)
	{
		Arsenal.ClearSlot(Arsenal.GetSlot());
		OnWeaponChanged();
	}
	UpdateBolts(DeltaSeconds);
	DrawWire(DeltaSeconds);
	UpdateDarkness();
	NearbyPickup = IsDead() || IsPlanting() ? nullptr : AWeaponPickup::FindInReach(GetWorld(), GetActorLocation());

	// Aiming: zoom in and bring the sights to the eye; the sniper hides its model behind the scope view.
	// Reloading a gun with a scope: nothing to see through it, the view comes back from aiming. (Done here, after the shot: the last
	// bullet of a magazine starts the reload and must still fly as aimed.) AIM pressed meanwhile counts once the gun is loaded.
	const bool bScopeReload = Arsenal.GetSpec().bScope && Arsenal.State().IsReloading();
	if (bScopeReload && !bWasScopeReload)
	{
		bAiming = false;
		AimBlend = FMath::Min(AimBlend, ScopeBlend); // the scope is gone at once, the zoom runs back
	}
	bWasScopeReload = bScopeReload;
	AimBlend = FMath::FInterpConstantTo(AimBlend, bAiming && !bScopeReload ? 1.f : 0.f, DeltaSeconds, 6.f);
	const float Ease = AimBlend * AimBlend * (3.f - 2.f * AimBlend);
	if (Camera)
	{
		const float AimFov = Arsenal.GetSpec().CanAim() ? Arsenal.GetSpec().AimFov : HipFov;
		const float Rush = 10.f * Dash.Left / DashRules::Seconds * (1.f - Ease); // the view widens for a moment while dashing
		Camera->SetFieldOfView(FMath::Lerp(HipFov, AimFov, Ease) + Rush);
	}
	UpdateScopeMask();
	ShowWeapon();

	HurtFlash = FMath::Max(0.f, HurtFlash - DeltaSeconds * 1.5f);
	BlastFlash = FMath::Max(0.f, BlastFlash - DeltaSeconds / LandmineRules::FlashSeconds);
	HitMarker = FMath::Max(0.f, HitMarker - DeltaSeconds * 4.f);
	UpdateMuzzleFire(DeltaSeconds);
	if (!bNetworked || IsLocallyControlled())
	{
		UpdateFootsteps(DeltaSeconds); // (the other player's steps would sound like our own)
	}

	// View model: recoil kick, reload dip, switch dip, knife thrust, walk bob.
	Recoil = FMath::FInterpTo(Recoil, 0.f, DeltaSeconds, 12.f);
	KnifeSwing = FMath::Max(0.f, KnifeSwing - DeltaSeconds / 0.3f);
	SwitchDip = FMath::Max(0.f, SwitchDip - DeltaSeconds / FArsenal::SwitchTime);
	const float Speed = GetVelocity().Size2D();
	if (GetCharacterMovement()->IsMovingOnGround() && Speed > 50.f)
	{
		BobPhase += DeltaSeconds * Speed / 60.f;
	}
	const float Bob = FMath::Sin(BobPhase) * FMath::Min(Speed / WalkSpeed, 1.f);
	const FRifleState& W = Arsenal.State();
	const float Lowered = W.Lowered(); // reloading: right out of the picture, and up again when it is done
	const float Dip = SwitchDip * (1.f - Lowered);
	// Knife: quick stab forward and to the centre, then back.
	const float Stab = FMath::Sin(UE_PI * (1.f - KnifeSwing)) * (KnifeSwing > 0.f ? 1.f : 0.f);
	const float Kick = Arsenal.GetCurrent() == EWeapon::Shotgun ? 2.f : 1.f;
	if (GunRoot)
	{
		// Short kick back and a sharp muzzle flip (bigger for the shotgun).
		const FVector Base = FMath::Lerp(HipPos, AimPos, Ease);
		const float Steady = 1.f - 0.7f * Ease; // less bob and kick while aiming
		GunRoot->SetRelativeLocation(Base + FVector(-Recoil * 4.f * Kick * Steady + Stab * 22.f, Bob * 0.5f * Steady - Stab * 9.f, -FMath::Abs(Bob) * 0.6f * Steady - Dip * 12.f - Lowered * 50.f + Stab * 4.f));
		GunRoot->SetRelativeRotation(FRotator(Recoil * 12.f * Kick * Steady - Dip * 30.f - Lowered * 35.f - Stab * 10.f, -Stab * 20.f, Lowered * 20.f));
		// Eating: the thigh comes up in front of the mouth, and nods with every bite.
		EatBlend = FMath::FInterpConstantTo(EatBlend, bEating ? 1.f : 0.f, DeltaSeconds, 5.f);
		BiteNod = FMath::Max(0.f, BiteNod - DeltaSeconds * 3.5f);
		if (EatBlend > 0.f)
		{
			const float E = EatBlend * EatBlend * (3.f - 2.f * EatBlend);
			const float Nod = FMath::Sin(UE_PI * BiteNod);
			GunRoot->SetRelativeLocation(FMath::Lerp(GunRoot->GetRelativeLocation(), FVector(30.f - Nod * 6.f, 5.f, -17.f + Nod * 2.f), E));
			GunRoot->SetRelativeRotation(FMath::Lerp(GunRoot->GetRelativeRotation(), FRotator(Nod * 12.f, -10.f, 0.f), E));
		}
	}
	if (MeatPivot)
	{
		MeatPivot->SetRelativeScale3D(FVector(1.f - 0.8f * Eating.Eaten));
	}
}

void AFPSCharacter::UpdateReloadSound()
{
	if (bNetworked && !IsLocallyControlled())
	{
		return;
	}
	const FRifleState& S = Arsenal.State();
	const EWeapon Held = Arsenal.GetCurrent();
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	if (Audio && ReloadWeapon != NoWeapon && (Held != ReloadWeapon || IsDead()))
	{
		Audio->StopReload(); // put away half way
		ReloadWeapon = NoWeapon;
		LastReloadLeft = 0.f;
	}
	// More time left than before = a new reload (a one-shot gun can start the next one in the tick the last one ended).
	if (Audio && S.ReloadLeft > LastReloadLeft && !IsDead())
	{
		Audio->PlayReload(Held, S.ReloadLeft);
		ReloadWeapon = Held;
	}
	LastReloadLeft = S.ReloadLeft;
}

void AFPSCharacter::FireShot()
{
	const FWeaponSpec& Spec = Arsenal.GetSpec();
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		// The shock stream zaps 10x a second; its crackle (0.34 s) restarts only when the last one is nearly over.
		const double Now = GetWorld()->GetTimeSeconds();
		if (Arsenal.GetCurrent() != EWeapon::Shock || Now - LastShockSound >= 0.3)
		{
			LastShockSound = Now;
			Audio->PlayGunShot(Arsenal.GetCurrent());
		}
	}
	switch (LooksLike(Arsenal.GetCurrent()))
	{
	case EWeapon::Confusion:
	case EWeapon::WireGun:
	case EWeapon::SwapGun:
	case EWeapon::Shock:
	case EWeapon::Blaster:
	case EWeapon::WallGun:
	{
		// Creatures near the shot's way start running (the other guns: per bullet in FireTraces, or the bomb's blast).
		const FVector Start = Camera->GetComponentLocation(), End = Start + Camera->GetForwardVector() * Spec.RangeCm;
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(ShotAlert), false, this));
		AEnemyBase::AlertAlongShot(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : End);
		ALandmine::ShotAlong(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : End);
		break;
	}
	default:
		break;
	}
	switch (LooksLike(Arsenal.GetCurrent()))
	{
	case EWeapon::Confusion:
		Recoil = 0.8f;
		FireConfusion(Spec);
		break;
	case EWeapon::WireGun:
		Recoil = 0.6f;
		FireWire(Spec);
		break;
	case EWeapon::SwapGun:
		Recoil = 1.f;
		FireSwap(Spec);
		break;
	case EWeapon::Barrels:
		SwitchDip = 1.f; // the arms go down with it and bring the next one up
		PutBarrel();
		break;
	case EWeapon::JumpBoots:
	case EWeapon::Dash:
	case EWeapon::Instinct:
	case EWeapon::Rage:
	case EWeapon::Landmines:
	case EWeapon::Thighs:
		break; // not a gun
	case EWeapon::Shock:
		Recoil = 0.6f;
		FireShock(Spec);
		break;
	case EWeapon::Blaster:
		Recoil = 1.f;
		StartMuzzleFire(0.12f, 1.5f);
		FireBlast(Spec);
		break;
	case EWeapon::Rocket:
		Recoil = 1.f;
		StartMuzzleFire(0.16f, 2.4f);
		Look(FVector2D(FMath::FRandRange(-0.4f, 0.4f), 2.2f));
		FireExplosive(Spec);
		break;
	case EWeapon::C4:
	case EWeapon::Grenade:
	case EWeapon::LongGrenade:
	case EWeapon::Dynamite:
		SwitchDip = 1.f; // the arm swings down and brings the next one up
		FireExplosive(Spec);
		break;
	case EWeapon::WallGun:
		Recoil = 1.f;
		StartMuzzleFire(0.14f, 2.2f);
		Look(FVector2D(FMath::FRandRange(-0.3f, 0.3f), 1.4f));
		FireWall(Spec);
		break;
	case EWeapon::Knife:
		KnifeSwing = 1.f;
		FireTraces(Spec);
		break;
	case EWeapon::Sniper:
		Recoil = 1.f;
		StartMuzzleFire(0.11f, 1.9f);
		Look(FVector2D(FMath::FRandRange(-0.2f, 0.2f), IsScoped() ? 0.6f : 1.6f));
		FireTraces(Spec);
		break;
	case EWeapon::Rifle:
		Recoil = 0.9f;
		StartMuzzleFire(0.09f, 1.5f);
		Look(FVector2D(FMath::FRandRange(-0.15f, 0.15f), bAiming ? 0.4f : 0.8f));
		FireTraces(Spec);
		break;
	case EWeapon::Laser:
		// No flames, no kick to speak of: a beam.
		Recoil = 0.4f;
		Look(FVector2D(FMath::FRandRange(-0.05f, 0.05f), 0.15f));
		FireTraces(Spec);
		break;
	case EWeapon::MachineGun:
		// Strong recoil (user's wish, 4x what it was): held down, the aim climbs and has to be pulled back.
		Recoil = 1.8f;
		StartMuzzleFire(0.05f, 1.3f);
		Look(FVector2D(FMath::FRandRange(-0.48f, 0.48f), 0.88f));
		FireTraces(Spec);
		break;
	case EWeapon::Shotgun:
		Recoil = 1.f;
		StartMuzzleFire(0.12f, 2.1f);
		Look(FVector2D(FMath::FRandRange(-0.3f, 0.3f), 1.1f));
		FireTraces(Spec);
		break;
	default:
		Recoil = 1.f;
		StartMuzzleFire(0.09f, 1.f);
		Look(FVector2D(FMath::FRandRange(-0.15f, 0.15f), 0.35f));
		FireTraces(Spec);
		break;
	}
}

bool AFPSCharacter::DealPointDamage(const FHitResult& Hit, float Damage, const FVector& Dir)
{
	if (!Hit.GetActor() || Hit.GetActor()->IsA<AFPSCharacter>())
	{
		return false; // never the other player
	}
	if (!HasAuthority())
	{
		// A joined phone: the host deals the damage to its creature (ours is only a copy).
		if (AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor()); Enemy && !Enemy->IsDead())
		{
			ServerHitEnemy(Enemy, Damage, Dir, Enemy->IsHeadshot(Hit));
			OnHitEnemy();
			return true;
		}
		return false;
	}
	const float Dealt = UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Damage, Dir, Hit, Controller, this, UDamageType::StaticClass());
	if (Dealt > 0.f)
	{
		if (const AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor()))
		{
			OnHitEnemy();
			if (Arsenal.GetCurrent() == EWeapon::Headhunter && Enemy->IsDead() && Enemy->bKilledByHeadshot)
			{
				Arsenal.HeadhunterBonus += SpecialRules::HeadhunterGain;
			}
		}
		else
		{
			HitMarker = 1.f;
		}
		return true;
	}
	return false;
}

void AFPSCharacter::OnHitEnemy()
{
	HitMarker = 1.f;
	if (AAllySoldier* Soldier = AAllySoldier::Find(GetWorld()))
	{
		Soldier->OnPlayerHitEnemy(Arsenal.ShotDamage());
	}
}

void AFPSCharacter::ShotByTraitor(AActor* Soldier)
{
	bShotByAlly = true;
	TakeDamage(FMath::Max(Health, MaxHealth) * 100.f, FDamageEvent(), nullptr, Soldier);
	if (!IsDead())
	{
		bShotByAlly = false; // invincible
	}
}

void AFPSCharacter::ThrownOffCastle(AActor* Flyer)
{
	bThrownOffCastle = true;
	TakeDamage(FMath::Max(Health, MaxHealth) * 100.f, FDamageEvent(), nullptr, Flyer);
	if (!IsDead())
	{
		bThrownOffCastle = false; // invincible: back inside the walls
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
	}
}

void AFPSCharacter::FellOffCastle()
{
	bFellOffCastle = true;
	TakeDamage(FMath::Max(Health, MaxHealth) * 100.f, FDamageEvent(), nullptr, nullptr);
	if (!IsDead())
	{
		bFellOffCastle = false; // invincible: back inside the walls
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
	}
}

void AFPSCharacter::Heal(float Amount)
{
	if (!IsDead())
	{
		Health = FMath::Min(MaxHealth, Health + FMath::Max(0.f, Amount));
	}
}

bool AFPSCharacter::TryDash()
{
	if (!Arsenal.bDash || IsDead() || bSwimming || bWired || bCrocHolding || !Dash.TryStart())
	{
		return false;
	}
	// Level, where the player looks. The movement component carries it out, so walls, steps and slopes work as ever.
	const FVector Dir = FRotator(0.f, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0.f).Vector();
	const TSharedPtr<FRootMotionSource_ConstantForce> Push = MakeShared<FRootMotionSource_ConstantForce>();
	Push->InstanceName = TEXT("Dash");
	Push->AccumulateMode = ERootMotionAccumulateMode::Override;
	Push->Priority = 5;
	Push->Force = Dir * DashRules::SpeedCmS;
	Push->Duration = DashRules::Seconds;
	Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Push->FinishVelocityParams.ClampVelocity = WalkSpeed;
	DashPush = GetCharacterMovement()->ApplyRootMotionSource(Push);
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShot(EWeapon::Dash);
	}
	return true;
}

void AFPSCharacter::TickDash(float DeltaSeconds)
{
	if (Dash.IsDashing() && (IsDead() || bSwimming || bCrocHolding))
	{
		StopDash();
	}
	Dash.Tick(DeltaSeconds);
}

float AFPSCharacter::GetFuryFactor() const
{
	return FuryLeft > 0.f ? GrandSurvival::FuryFactor : 1.f;
}

void AFPSCharacter::TickRage(float DeltaSeconds)
{
	if (!Arsenal.bRage)
	{
		Rage = RageRules::FRage();
		return;
	}
	bool bNear = false;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It && !bNear && !IsDead(); ++It)
	{
		// (A confused one fights on the player's side.)
		const UCapsuleComponent* Body = It->GetCapsuleComponent();
		bNear = !It->IsDead() && !It->IsHidden() && !It->IsConfused() && RageRules::Distance(GetActorLocation(), It->GetActorLocation(),
			Body->GetScaledCapsuleRadius(), Body->GetScaledCapsuleHalfHeight()) <= RageRules::RangeCm;
	}
	Rage.Tick(DeltaSeconds, bNear);
}

void AFPSCharacter::StopDash()
{
	if (Dash.IsDashing())
	{
		GetCharacterMovement()->RemoveRootMotionSourceByID(DashPush);
		Dash.Left = 0.f;
	}
}

void AFPSCharacter::TurnAround()
{
	if (!IsDead() && TurnLeft <= 0.f)
	{
		TurnLeft = 180.f;
	}
}

bool AFPSCharacter::IsAimingAtEnemy(float RangeCm) const
{
	if (!Camera || RangeCm <= 0.f)
	{
		return false;
	}
	// A fat ray (30 cm) so "almost exactly on it" counts too; walls, trees and allies in the way block it. Enemies it only brushes
	// (one pressing against the player's side) are looked past; when a wall at the player's shoulder stops the fat ray, a thin one decides.
	const FVector Start = Camera->GetComponentLocation(), End = Start + Camera->GetForwardVector() * RangeCm;
	for (const float Radius : { 30.f, 0.f })
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AutoFireAim), false, this);
		FHitResult Hit;
		for (;;)
		{
			if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Params))
			{
				return false;
			}
			const AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor());
			if (!Enemy)
			{
				break;
			}
			if (!Enemy->IsDead() && Enemy->IsBodyCrossed(Start, End, Arsenal.GetSpec().IsMelee() ? 22.f : 12.f))
			{
				return !Enemy->IsConfused();
			}
			Params.AddIgnoredActor(Enemy);
		}
	}
	return false;
}

bool AFPSCharacter::IsBarrelInFrontOfGun(const FWeaponSpec& Spec) const
{
	if (!Camera)
	{
		return false;
	}
	const FVector Start = Camera->GetComponentLocation(), Aim = Camera->GetForwardVector();
	const float Reach = BarrelRules::BlastRadiusCm * ExplosiveRules::SelfRadiusFactor + 100.f;
	return ABarrel::Any(GetWorld(), [&](const ABarrel& B)
	{
		const FVector To = B.GetMiddle() - Start;
		const float Away = To.Size();
		// Half its height counts as part of the angle.
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(To, Aim) / FMath::Max(Away, 1.f), -1.f, 1.f)));
		const float Half = FMath::RadiansToDegrees(FMath::Atan2(BarrelRules::HeightCm * 0.6f, FMath::Max(Away, 1.f)));
		return Away < FMath::Min(Reach, Spec.RangeCm + 100.f) && Angle < Half + FMath::Max(Spec.ConeHalfAngleDegrees, Spec.SpreadDegrees);
	});
}

bool AFPSCharacter::IsAimingAtFriendly() const
{
	if (!Camera || !GetWorld())
	{
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastFriendlyAimTrace < 0.08)
	{
		return bCachedAimFriendly;
	}
	LastFriendlyAimTrace = Now;
	const FVector Start = Camera->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FriendlyAim), false, this);
	FHitResult Hit;
	bCachedAimFriendly = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Camera->GetForwardVector() * 500.f * 100.f, ECC_Visibility, Params)
		&& Friendly::IsFriendly(Hit.GetActor());
	return bCachedAimFriendly;
}

void AFPSCharacter::FireTraces(const FWeaponSpec& Spec)
{
	const FVector Start = Camera->GetComponentLocation();
	const FVector Aim = Camera->GetForwardVector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerShot), true, this);
	if (bNetworked)
	{
		for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
		{
			Params.AddIgnoredActor(*It); // shots go through the other player
		}
	}
	if (Spec.IsMelee())
	{
		// Knife: a short fat sweep, so a stab near the crosshair connects.
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Start, Start + Aim * Spec.RangeCm, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(22.f), Params))
		{
			DealPointDamage(Hit, Arsenal.Damage(), Aim);
			if (AShotEffects* Fx = Effects())
			{
				FVector End;
				FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, true, Start, Hit.ImpactPoint, End);
				Impact.Scale = 0.7f;
				Fx->SpawnImpact(Impact);
			}
		}
		return;
	}
	// Aiming tightens the shotgun's spread; the sniper is only accurate through the scope.
	float SpreadDeg = Spec.SpreadDegrees * (bAiming ? 0.6f : 1.f);
	if (Spec.bScope && !IsScoped())
	{
		SpreadDeg += 4.f;
	}
	const float Spread = FMath::DegreesToRadians(SpreadDeg);
	AShotEffects* Fx = Effects();
	const FVector Muzzle = MuzzleWorld();
	TArray<FVector_NetQuantize> Shared;
	for (int32 i = 0; i < Spec.Pellets; ++i)
	{
		const FVector Dir = Spread > 0.f ? FMath::VRandCone(Aim, Spread) : Aim;
		const FVector TraceEnd = Start + Dir * Spec.RangeCm;
		FHitResult Hit;
		const bool bHit = AEnemyBase::TraceShot(GetWorld(), Hit, Start, TraceEnd, Params);
		if (bHit)
		{
			DealPointDamage(Hit, Arsenal.Damage(), Dir);
		}
		AEnemyBase::AlertAlongShot(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : TraceEnd);
		ALandmine::ShotAlong(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : TraceEnd);
		if (bNetworked)
		{
			Shared.Add(bHit ? FVector(Hit.ImpactPoint) : TraceEnd);
		}
		// A visible bullet flying to where it landed (the damage is already done), then the splash there.
		if (Fx)
		{
			FVector End;
			FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, Start, TraceEnd, End);
			Impact.Scale = Spec.Pellets > 1 ? 0.7f : (Spec.bScope ? 1.4f : 1.f);
			if (LooksLike(Arsenal.GetCurrent()) == EWeapon::Laser)
			{
				Impact.Scale = 1.3f;
				Fx->FireLaser(Muzzle, End, Impact);
			}
			else
			{
				Fx->FireTracer(Muzzle, bHit ? End : FMath::Lerp(Start, End, 0.35f), Impact);
			}
		}
	}
	ShareShot(Shared);
}

void AFPSCharacter::SendShockDamage()
{
	for (const TPair<TWeakObjectPtr<AEnemyBase>, float>& Due : ShockDue)
	{
		if (AEnemyBase* Enemy = Due.Key.Get(); Enemy && !Enemy->IsDead())
		{
			ServerHitEnemy(Enemy, Due.Value, (Enemy->GetActorLocation() - GetActorLocation()).GetSafeNormal(), false);
		}
	}
	ShockDue.Reset();
}

void AFPSCharacter::TickShockStream(float DeltaSeconds)
{
	if (!Camera || DeltaSeconds <= 0.f)
	{
		return;
	}
	const FWeaponSpec& Spec = Arsenal.GetSpec();
	FRifleState& State = Arsenal.State();
	if (State.Ammo <= 0)
	{
		if (State.Reserve > 0)
		{
			State.StartReload();
		}
		return;
	}
	// Continuous ammo drain at 1 / FireInterval rounds per second (scales with FireRate upgrade).
	const float Rate = 1.f / FMath::Max(State.FireInterval, 0.01f);
	ShockAmmoCarry += Rate * DeltaSeconds;
	const int32 Drain = FMath::FloorToInt(ShockAmmoCarry);
	if (Drain > 0)
	{
		ShockAmmoCarry -= float(Drain);
		State.Ammo = FMath::Max(0, State.Ammo - Drain);
		if (State.Ammo == 0 && State.Reserve > 0)
		{
			State.StartReload();
		}
	}
	// Continuous crackling sound while held.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastShockSound >= 0.22)
	{
		LastShockSound = Now;
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayGunShot(EWeapon::Shock);
		}
	}
	// Continuous damage every frame to every enemy in the cone.
	const float FrameDamage = Arsenal.Damage() * Rate * DeltaSeconds;
	ShockSplashAccum += DeltaSeconds;
	const bool bSplash = ShockSplashAccum >= 0.22f;
	if (bSplash)
	{
		ShockSplashAccum = 0.f;
	}
	const FVector Start = Camera->GetComponentLocation();
	const FVector Aim = Camera->GetForwardVector();
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(Spec.ConeHalfAngleDegrees));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerShock), true, this);
	ShockBarrels(Start, Aim, Spec.RangeCm, CosCone);
	SetBoltStyle(false);
	BoltEnds.Reset();
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		AEnemyBase* Creature = *It;
		if (Creature->IsDead())
		{
			continue;
		}
		const FVector Target = Creature->GetAimPoint();
		const FVector To = Target - Start;
		const float Dist = To.Size();
		if (Dist > Spec.RangeCm || FVector::DotProduct(To / FMath::Max(Dist, 1.f), Aim) < CosCone)
		{
			continue;
		}
		FHitResult Block;
		if (GetWorld()->LineTraceSingleByChannel(Block, Start, Target, ECC_Visibility, Params) && Block.GetActor() != Creature)
		{
			continue;
		}
		if (!HasAuthority())
		{
			ShockDue.FindOrAdd(Creature) += FrameDamage; // the host deals it, a few times a second
			OnHitEnemy();
		}
		else if (UGameplayStatics::ApplyDamage(Creature, FrameDamage, Controller, this, UDamageType::StaticClass()) > 0.f)
		{
			OnHitEnemy();
		}
		if (BoltEnds.Num() < MaxBolts)
		{
			BoltEnds.Add(Target);
		}
		if (AShotEffects* Fx = bSplash ? Effects() : nullptr)
		{
			FImpactInfo Zap;
			Zap.Kind = EImpactKind::Sparks;
			Zap.Color = FLinearColor(2.5f, 6.f, 18.f);
			Zap.Point = Target;
			Zap.Normal = -Aim;
			Fx->SpawnImpact(Zap);
		}
	}
	if (bSplash && bNetworked)
	{
		SendShockDamage();
		TArray<FVector_NetQuantize> Shared;
		Shared.Add(BoltEnds.Num() > 0 ? BoltEnds[0] : Start + Aim * Spec.RangeCm);
		ShareShot(Shared);
	}
	// Keep 5 continuous crackling electric tendrils alive while firing.
	const float Cone = FMath::DegreesToRadians(Spec.ConeHalfAngleDegrees);
	while (BoltEnds.Num() < 5)
	{
		const FVector Dir = FMath::VRandCone(Aim, Cone * 0.7f);
		const float Reach = Spec.RangeCm * FMath::FRandRange(0.6f, 1.f);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * Reach, ECC_Visibility, Params);
		BoltEnds.Add(bHit ? Hit.ImpactPoint : Start + Dir * Reach);
	}
	BoltTime = 0.06f;
	FlashTime = 0.05f;
}

void AFPSCharacter::FireShock(const FWeaponSpec& Spec)
{
	// Everything inside the cone (and in sight) gets zapped; extra bolts fan out so the width shows.
	const FVector Start = Camera->GetComponentLocation();
	const FVector Aim = Camera->GetForwardVector();
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(Spec.ConeHalfAngleDegrees));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerShock), true, this);
	ShockBarrels(Start, Aim, Spec.RangeCm, CosCone);
	SetBoltStyle(false);
	BoltEnds.Reset();
	const bool bSplash = (ShockZaps++ % 3) == 0; // the stream zaps 10x a second: splashes on every 3rd
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		AEnemyBase* Creature = *It;
		if (Creature->IsDead())
		{
			continue;
		}
		const FVector Target = Creature->GetAimPoint();
		const FVector To = Target - Start;
		const float Dist = To.Size();
		if (Dist > Spec.RangeCm || FVector::DotProduct(To / FMath::Max(Dist, 1.f), Aim) < CosCone)
		{
			continue;
		}
		// Blocked by a wall/tree/terrain? (The creature's own hitboxes count as clear.)
		FHitResult Block;
		if (GetWorld()->LineTraceSingleByChannel(Block, Start, Target, ECC_Visibility, Params) && Block.GetActor() != Creature)
		{
			continue;
		}
		if (UGameplayStatics::ApplyDamage(Creature, Arsenal.Damage(), Controller, this, UDamageType::StaticClass()) > 0.f)
		{
			OnHitEnemy();
		}
		if (BoltEnds.Num() < MaxBolts)
		{
			BoltEnds.Add(Target);
		}
		AShotEffects* Fx = bSplash ? Effects() : nullptr;
		if (Fx)
		{
			FImpactInfo Zap;
			Zap.Kind = EImpactKind::Blood;
			Zap.Color = FLinearColor(0.45f, 0.01f, 0.01f);
			Zap.Point = Target;
			Zap.Normal = -Aim;
			Fx->SpawnImpact(Zap);
			Zap.Kind = EImpactKind::Sparks;
			Zap.Color = FLinearColor(2.5f, 6.f, 18.f);
			Fx->SpawnImpact(Zap);
		}
	}
	const float Cone = FMath::DegreesToRadians(Spec.ConeHalfAngleDegrees);
	while (BoltEnds.Num() < 5)
	{
		const FVector Dir = FMath::VRandCone(Aim, Cone);
		const float Reach = Spec.RangeCm * FMath::FRandRange(0.45f, 1.f);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * Reach, ECC_Visibility, Params);
		BoltEnds.Add(bHit ? Hit.ImpactPoint : Start + Dir * Reach);
		if (bHit && bSplash)
		{
			if (AShotEffects* Fx = Effects())
			{
				FVector End;
				FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, true, Start, Hit.ImpactPoint, End);
				Impact.Scale = 0.6f;
				Fx->SpawnImpact(Impact);
			}
		}
	}
	BoltTime = BoltShowTime;
}

void AFPSCharacter::SetBoltStyle(bool bRed)
{
	if (bRed == bRedBolts)
	{
		return;
	}
	bRedBolts = bRed;
	for (UStaticMeshComponent* Seg : BoltSegments)
	{
		Seg->SetMaterial(0, bRed ? RedBoltMat : BlueBoltMat);
	}
}

void AFPSCharacter::FireBlast(const FWeaponSpec& Spec)
{
	// A straight red beam to where the crosshair points, a direct hit, and an explosion there.
	const FVector Start = Camera->GetComponentLocation();
	const FVector Aim = Camera->GetForwardVector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerBlast), true, this);
	FHitResult Hit;
	FVector End = Start + Aim * Spec.RangeCm;
	const FVector TraceEnd = End;
	const bool bHit = AEnemyBase::TraceShot(GetWorld(), Hit, Start, End, Params);
	if (bHit)
	{
		End = Hit.ImpactPoint;
		DealPointDamage(Hit, Arsenal.Damage(), Aim);
	}
	if (AShotEffects* Fx = Effects())
	{
		FVector FxEnd;
		FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, Start, TraceEnd, FxEnd);
		Impact.Scale = 2.f;
		Fx->SpawnImpact(Impact);
	}
	const FVector BlastAt = bHit ? End + Hit.ImpactNormal * 5.f : End;
	if (bNetworked)
	{
		TArray<FVector_NetQuantize> Shared;
		Shared.Add(End);
		ShareShot(Shared);
	}
	if (!HasAuthority())
	{
		ServerBlasterBlast(BlastAt);
	}
	else if (Spec.BlastRadiusCm > 0.f)
	{
		ALandmine::BlastNear(GetWorld(), End, Spec.BlastRadiusCm * MineRules::BlastShare);
		TArray<AActor*> Ignore = { this };
		const FVector Center = BlastAt;
		// (The barrels by their own rule: the engine's blast misses them on bumpy ground, and they are no enemy that was hit.)
		ABarrel::BlastNear(GetWorld(), Center, Spec.BlastRadiusCm);
		ABarrel::Any(GetWorld(), [&](const ABarrel& B) { Ignore.Add(const_cast<ABarrel*>(&B)); return false; });
		if (UGameplayStatics::ApplyRadialDamage(this, Arsenal.BlastDamage(), Center, Spec.BlastRadiusCm, UDamageType::StaticClass(), Ignore, this, Controller, true))
		{
			OnHitEnemy();
		}
	}
	SetBoltStyle(true);
	BoltEnds.Reset();
	BoltEnds.Add(End);
	BoltTime = BoltShowTime * 1.5f;
	ImpactTime = 0.35f;
	if (ImpactFlash)
	{
		ImpactFlash->SetWorldLocation(End);
	}
	// The kick: thrown ~5 m away from where you aim (straight up when aiming at your feet).
	LaunchCharacter(Spec.KnockbackVelocity(Aim), true, true);
	Look(FVector2D(FMath::FRandRange(-0.4f, 0.4f), 2.5f));
}

void AFPSCharacter::ServerBlasterBlast_Implementation(FVector_NetQuantize Center)
{
	const FWeaponSpec& Spec = FWeaponSpec::Get(EWeapon::Blaster);
	const TArray<AActor*> Ignore = { this };
	if (!IsDead() && UGameplayStatics::ApplyRadialDamage(this, Spec.BlastDamage, Center, Spec.BlastRadiusCm, UDamageType::StaticClass(), Ignore, this, Controller, true))
	{
		ClientBlastMarker();
	}
}

void AFPSCharacter::UpdateBolts(float DeltaSeconds)
{
	ImpactTime -= DeltaSeconds;
	if (ImpactFlash)
	{
		const bool bBoom = ImpactTime > 0.f;
		if (bBoom)
		{
			// Fireball grows to the blast radius' size and shrinks away.
			const float T = 1.f - ImpactTime / 0.35f;
			const float Size = FMath::Sin(UE_PI * FMath::Sqrt(T)) * FWeaponSpec::Get(EWeapon::Blaster).BlastRadiusCm * 0.9f + 20.f;
			ImpactFlash->SetWorldScale3D(FVector(Size / 100.f));
		}
		if (ImpactFlash->IsVisible() != bBoom)
		{
			ImpactFlash->SetVisibility(bBoom);
		}
	}
	BoltTime -= DeltaSeconds;
	const bool bShow = BoltTime > 0.f && BoltSegments.Num() > 0;
	int32 Used = 0;
	if (bShow)
	{
		// Each bolt: a jagged line of thin boxes from the muzzle, re-randomised every frame so it crackles.
		const FVector From = MuzzleWorld();
		for (const FVector& End : BoltEnds)
		{
			const FVector Span = End - From;
			const float Len = Span.Size();
			const FVector Dir = Span / FMath::Max(Len, 1.f);
			const FVector Side = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Side, Dir);
			FVector Prev = From;
			for (int32 k = 1; k <= BoltPieces && Used < BoltSegments.Num(); ++k)
			{
				const float T = float(k) / BoltPieces;
				FVector P = From + Span * T;
				if (k < BoltPieces)
				{
					const float Jag = Len * (bRedBolts ? 0.004f : 0.045f) * FMath::Sin(UE_PI * T);
					P += Side * FMath::FRandRange(-Jag, Jag) + Up * FMath::FRandRange(-Jag, Jag);
				}
				const FVector Seg = P - Prev;
				const float SegLen = Seg.Size();
				UStaticMeshComponent* C = BoltSegments[Used++];
				const float Thick = FMath::Lerp(1.6f, 4.5f, T) * (bRedBolts ? 2.5f : 1.f) * FMath::Clamp(0.6f + 0.4f * BoltTime / BoltShowTime, 0.f, 1.2f);
				C->SetWorldLocationAndRotation((Prev + P) * 0.5f, Seg.Rotation());
				C->SetWorldScale3D(FVector(SegLen, Thick, Thick) / 100.f);
				C->SetVisibility(true);
				Prev = P;
			}
		}
	}
	for (int32 i = Used; i < BoltSegments.Num(); ++i)
	{
		if (BoltSegments[i]->IsVisible())
		{
			BoltSegments[i]->SetVisibility(false);
		}
	}
}

AShotEffects* AFPSCharacter::Effects()
{
	if (!ShotFxActor.IsValid())
	{
		ShotFxActor = AShotEffects::Get(GetWorld());
	}
	return ShotFxActor.Get();
}

void AFPSCharacter::FireWall(const FWeaponSpec& Spec)
{
	// The shot flies to where the crosshair points (at most Range away); a white brick wall rises there, across the
	// line of fire, facing the player.
	const FVector Start = Camera->GetComponentLocation();
	const FVector Aim = Camera->GetForwardVector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerWall), true, this);
	FHitResult Hit;
	const FVector TraceEnd = Start + Aim * Spec.RangeCm;
	const FVector Target = GetWorld()->LineTraceSingleByChannel(Hit, Start, TraceEnd, ECC_Visibility, Params) ? FVector(Hit.ImpactPoint) : TraceEnd;
	float Yaw = 0.f;
	FVector Base = WallRules::Placement(GetActorLocation(), Target, Yaw);
	// Stand it on whatever is below (ground, floor, pier); in the lake it pokes out of the water.
	FHitResult Floor;
	FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(WallFloor), false, this);
	const float TopZ = FMath::Max(Target.Z, GetActorLocation().Z) + 150.f;
	if (GetWorld()->LineTraceSingleByObjectType(Floor, FVector(Base.X, Base.Y, TopZ), FVector(Base.X, Base.Y, TopZ - 6000.f), Statics, FloorParams))
	{
		Base.Z = Floor.ImpactPoint.Z;
	}
	else if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		Base.Z = Lake->GetGroundZ(FVector2D(Base));
	}
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		if (Lake->IsOverWater(FVector2D(Base)))
		{
			Base.Z = FMath::Max(Base.Z, Lake->GetWaterZ() - 60.f);
		}
	}
	if (bNetworked)
	{
		if (HasAuthority())
		{
			MulticastRaiseWall(Base, Yaw);
		}
		else
		{
			ServerRaiseWall(Base, Yaw);
		}
		return;
	}
	const FVector Muzzle = MuzzleWorld();
	const FVector Landing = Base + FVector(0, 0, 40.f);
	float Delay = ShotFx::TracerFlightTime(FVector::Dist(Muzzle, Landing)) * 1.6f;
	if (AShotEffects* Fx = Effects())
	{
		Fx->FireTracer(Muzzle, Landing, FImpactInfo(), true);
	}
	else
	{
		Delay = 0.f;
	}
	AWallBlock::Raise(GetWorld(), Base, Yaw, Delay, WallRules::WidthWith(Arsenal.GetUpgrades(Arsenal.GetCurrent())),
		Spec.bEndlessMagazine ? WallRules::MaxWallsEndless : WallRules::MaxWalls, this);
}

void AFPSCharacter::ServerRaiseWall_Implementation(FVector_NetQuantize Base, float Yaw)
{
	if (!IsDead() && !Base.ContainsNaN() && FMath::IsFinite(Yaw))
	{
		MulticastRaiseWall(Base, Yaw);
	}
}

void AFPSCharacter::MulticastRaiseWall_Implementation(FVector_NetQuantize Base, float Yaw)
{
	const FVector Muzzle = IsLocallyControlled() ? MuzzleWorld() : ThirdPersonMuzzle();
	UE_LOG(LogTemp, Log, TEXT("Multiplayer: %s raises a wall at %s"), IsLocallyControlled() ? TEXT("this player") : TEXT("the other player"), *Base.ToCompactString());
	const FVector Landing = Base + FVector(0, 0, 40.f);
	if (AShotEffects* Fx = Effects())
	{
		Fx->FireTracer(Muzzle, Landing, FImpactInfo(), true);
	}
	if (AGameAudio* Audio = IsLocallyControlled() ? nullptr : AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(EWeapon::WallGun, Muzzle);
	}
	AWallBlock::Raise(GetWorld(), Base, Yaw, ShotFx::TracerFlightTime(FVector::Dist(Muzzle, Landing)) * 1.6f, WallRules::WidthCm, WallRules::MaxWalls, this);
}

bool AFPSCharacter::ThrowGrenade()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!HasGrenadeButton() || IsDead() || Grenades <= 0 || Now - LastGrenade < MultiRules::GrenadeSeconds)
	{
		return false;
	}
	LastGrenade = Now;
	--Grenades;
	SwitchDip = 1.f; // the arm swings down
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShot(EWeapon::Grenade);
	}
	const FVector Aim = Camera->GetForwardVector();
	const FVector From = Camera->GetComponentLocation() + Aim * 40.f + Camera->GetRightVector() * 12.f - FVector(0, 0, 8.f);
	const FVector Velocity = ExplosiveRules::LaunchVelocity(EWeapon::Grenade, Aim) + GetVelocity() * 0.6f;
	ShareBomb(EWeapon::Grenade, From, Velocity);
	return true;
}

void AFPSCharacter::ShareBomb(EWeapon Kind, const FVector& From, const FVector& Velocity)
{
	if (HasAuthority())
	{
		MulticastBomb(uint8(Kind), From, Velocity);
	}
	else
	{
		ServerBomb(uint8(Kind), From, Velocity);
	}
}

void AFPSCharacter::ServerBomb_Implementation(uint8 Kind, FVector_NetQuantize From, FVector_NetQuantize Velocity)
{
	const EWeapon W = EWeapon(Kind);
	const bool bBomb = W == EWeapon::Rocket || W == EWeapon::C4 || W == EWeapon::Grenade || W == EWeapon::LongGrenade || W == EWeapon::Dynamite;
	// (From their hand, no faster than that kind flies.)
	if (bBomb && !IsDead() && FVector::Dist(From, GetActorLocation()) < 800.f)
	{
		MulticastBomb(Kind, From, Velocity.GetClampedToMaxSize(ExplosiveRules::LaunchVelocity(W, FVector::ForwardVector).Size() + 2500.f));
	}
}

void AFPSCharacter::MulticastBomb_Implementation(uint8 Kind, FVector_NetQuantize From, FVector_NetQuantize Velocity)
{
	const EWeapon W = EWeapon(Kind);
	AExplosive* Bomb = AExplosive::Launch(GetWorld(), W, From, Velocity, FWeaponSpec::Get(W).BlastDamage, this);
	if (Bomb && !HasAuthority())
	{
		Bomb->MakePicture();
	}
	if (AGameAudio* Audio = IsLocallyControlled() ? nullptr : AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(W, From);
	}
}

void AFPSCharacter::ClientGrabbed_Implementation(AActor* By)
{
	GrabbedBy = By;
	Tags.AddUnique(AEnemyCreature::GrabbedTag());
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
}

void AFPSCharacter::ClientLetGo_Implementation(FVector At, FVector Velocity)
{
	GrabbedBy.Reset();
	Tags.Remove(AEnemyCreature::GrabbedTag());
	PlaceAt(At);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = Velocity;
}

void AFPSCharacter::ClientShove_Implementation(FVector2D Way, float Seconds)
{
	AEnemyCreature::Shove(this, Way, Seconds);
}

void AFPSCharacter::MulticastWallDown_Implementation()
{
	if (!HasAuthority())
	{
		AWallBlock::CrumbleOf(GetWorld(), this);
	}
}

void AFPSCharacter::MulticastBlast_Implementation(FVector_NetQuantize Center, float Radius)
{
	UE_LOG(LogTemp, Log, TEXT("Multiplayer: a grenade of %s goes off at %s"), IsLocallyControlled() ? TEXT("this player") : TEXT("the other player"), *Center.ToCompactString());
	if (!HasAuthority())
	{
		AExplosive::BlastEffects(GetWorld(), Center, Radius); // (the host has seen it already)
	}
}

void AFPSCharacter::ShowBlastMarker()
{
	if (bNetworked && !IsLocallyControlled())
	{
		ClientBlastMarker();
	}
	else
	{
		OnHitEnemy();
	}
}

void AFPSCharacter::ClientBlastMarker_Implementation()
{
	OnHitEnemy();
}

void AFPSCharacter::FireExplosive(const FWeaponSpec& Spec)
{
	// Rockets leave from the muzzle; everything else is thrown from the hand, a little to the right and below the eye.
	const FVector Aim = Camera->GetForwardVector();
	const FWeaponSpec& S = Arsenal.GetSpec();
	const FVector From = S.IsThrown()
		? Camera->GetComponentLocation() + Aim * 40.f + Camera->GetRightVector() * 12.f - FVector(0, 0, 8.f)
		: Cover::ClearStart(this, MuzzleWorld() + Aim * 20.f, 10.f); // (standing at a wall the launcher pokes through it)
	FVector Velocity = ExplosiveRules::LaunchVelocity(Arsenal.GetCurrent(), Aim);
	if (S.IsThrown())
	{
		Velocity += GetVelocity() * 0.6f; // running throws further
	}
	if (bNetworked)
	{
		ShareBomb(Arsenal.GetCurrent(), From, Velocity);
		return;
	}
	AExplosive::Launch(GetWorld(), Arsenal.GetCurrent(), From, Velocity, Arsenal.BlastDamage(), this);
}

void AFPSCharacter::UpdateBlasterSmoke(float DeltaSeconds)
{
	const bool bShow = BlasterHeat.IsSmoking() && Arsenal.GetCurrent() == EWeapon::Blaster && !IsScoped() && !IsDead();
	SmokeClock += DeltaSeconds;
	const FVector Muzzle = MuzzleWorld();
	for (int32 i = 0; i < SmokePuffs.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SmokePuffs[i];
		if (bShow)
		{
			// Each puff rises from the muzzle, drifts and swells, then starts again (staggered).
			const float T = FMath::Frac(SmokeClock * 0.7f + float(i) / SmokePuffs.Num());
			const FVector Drift(FMath::Sin(i * 2.1f + SmokeClock) * 4.f * T, FMath::Cos(i * 1.7f + SmokeClock * 0.8f) * 4.f * T, 26.f * T);
			Puff->SetWorldLocation(Muzzle + Drift);
			Puff->SetWorldScale3D(FVector((2.f + 7.f * T) / 100.f));
		}
		if (Puff->IsVisible() != bShow)
		{
			Puff->SetVisibility(bShow);
		}
	}
}

void AFPSCharacter::StartMuzzleFire(float Seconds, float Size)
{
	FlashTime = FlashDuration = Seconds;
	FlashSize = Size;
	// New flicker for every shot: random flame lengths and a random turn of the petals.
	for (FVector& J : FireJitter)
	{
		J = FVector(FMath::FRandRange(0.75f, 1.3f), FMath::FRandRange(0.8f, 1.2f), FMath::FRandRange(0.f, 360.f));
	}
	if (FireRoot)
	{
		FireRoot->SetRelativeRotation(FRotator(0.f, 0.f, FMath::FRandRange(0.f, 90.f)));
	}
}

void AFPSCharacter::UpdateMuzzleFire(float DeltaSeconds)
{
	FlashTime -= DeltaSeconds;
	const bool bShow = FlashTime > 0.f && !IsScoped() && FireParts.Num() == 7;
	if (bShow)
	{
		// Bursts out at full size, then shrinks and flickers away.
		const float T = 1.f - FlashTime / FMath::Max(FlashDuration, 0.01f);
		const float F = (T < 0.2f ? 0.8f + T : 1.f - (T - 0.2f) * 0.9f) * FlashSize * FMath::FRandRange(0.9f, 1.1f);
		auto Flame = [&](int32 Index, const FVector& Dir, float Length, float Width)
		{
			const float L = Length * F * FireJitter[Index].X;
			const float W = Width * F * FireJitter[Index].Y;
			UStaticMeshComponent* P = FireParts[Index];
			// Cones point along +Z: turn them to Dir, base at the muzzle.
			P->SetRelativeRotation(FRotationMatrix::MakeFromZ(Dir).Rotator());
			P->SetRelativeLocation(Dir * L * 0.5f);
			P->SetRelativeScale3D(FVector(W, W, L) / 100.f);
		};
		FireParts[0]->SetRelativeLocation(FVector(2.f * F, 0, 0));
		// Close to the eye, so small in cm (a pistol flame is ~16 cm long), but bright and spiky.
		FireParts[0]->SetRelativeScale3D(FVector(3.2f * F * FireJitter[0].X) / 100.f);
		Flame(1, FVector::ForwardVector, 16.f, 4.5f);
		Flame(2, FVector::ForwardVector, 10.f, 2.2f);
		for (int32 i = 0; i < 4; ++i)
		{
			const float A = FMath::DegreesToRadians(90.f * i + 45.f);
			const FVector Dir = FVector(1.f, 0.9f * FMath::Cos(A), 0.9f * FMath::Sin(A)).GetSafeNormal();
			Flame(3 + i, Dir, 7.f, 2.2f);
		}
	}
	for (UStaticMeshComponent* P : FireParts)
	{
		if (P->IsVisible() != bShow)
		{
			P->SetVisibility(bShow);
		}
	}
}

void AFPSCharacter::UpdateFootsteps(float DeltaSeconds)
{
	const bool bOnGround = !IsDead() && !bSwimming && GetCharacterMovement()->IsMovingOnGround();
	if (bOnGround && !bWasOnGround && GetVelocity().Z < -250.f)
	{
		PlayFootstep(); // landing from a jump or a fall
	}
	if (!bOnGround && bWasOnGround)
	{
		StepDistance = 0.f;
	}
	bWasOnGround = bOnGround;
	const float Speed = GetVelocity().Size2D();
	if (!bOnGround || Speed < 60.f)
	{
		StepDistance = FMath::Min(StepDistance, Footsteps::StrideCm * 0.6f); // first step comes soon after starting off
		return;
	}
	StepDistance += Speed * DeltaSeconds;
	if (StepDistance >= Footsteps::StrideCm)
	{
		StepDistance -= Footsteps::StrideCm;
		PlayFootstep();
	}
}

void AFPSCharacter::PlayFootstep()
{
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsLabyrinth())
	{
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayFootstep(int32(Footsteps::ESurface::Floor));
		}
		return;
	}
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsRuins())
	{
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayFootstep(int32(Footsteps::ESurface::Ruins));
		}
		return;
	}
	// What is underfoot: the ground mesh (grass, or dirt on paths, the shore and the forest floor) or a hard floor.
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Footstep), false, this);
	bool bTerrain = true;
	FLinearColor Weights(0.f, 0.f, 0.f, 1.f);
	if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), GetActorLocation() - FVector(0, 0, Half + 60.f), ECC_Visibility, Params))
	{
		const UPrimitiveComponent* Comp = Hit.GetComponent();
		const UMaterialInterface* Mat = Comp ? Comp->GetMaterial(0) : nullptr;
		bTerrain = Mat && Mat->GetName().Contains(TEXT("Terrain"));
	}
	if (bTerrain)
	{
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			const FVector2D Local = (FVector2D(GetActorLocation()) - FVector2D(Lake->GetActorLocation())) / 100.f;
			Weights = Lake->GetTerrain().SurfaceWeights(Local.X, Local.Y);
		}
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayFootstep(int32(Footsteps::SurfaceFor(bTerrain, Weights)));
	}
}

float AFPSCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead() || DamageAmount <= 0.f || !HasAuthority() || IsPlanting() || !CanBeDamaged())
	{
		return 0.f; // (a joined phone's health comes from the host)
	}
	if (Cast<AFPSCharacter>(DamageCauser) || (EventInstigator && Cast<AFPSCharacter>(EventInstigator->GetPawn())))
	{
		return 0.f; // players never hurt each other
	}
	// Red arrow on the HUD pointing where it came from (the thrown spear / arrow, or the creature itself).
	const AActor* Source = DamageCauser ? DamageCauser : (EventInstigator ? EventInstigator->GetPawn() : nullptr);
	if (Source && Source != this)
	{
		FVector From = Source->GetActorLocation();
		if (const APawn* By = EventInstigator ? EventInstigator->GetPawn() : nullptr)
		{
			From = By->GetActorLocation(); // the shooter rather than the projectile
		}
		AddDamageArrow(From);
		if (bNetworked && !IsLocallyControlled())
		{
			ClientHurtFrom(From);
		}
	}
	const ALakeGameMode* Mode = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (IsInvincible() || (Mode && Mode->IsLabyrinthEscaped())) // (out of the maze: nothing takes that away any more)
	{
		return 0.f;
	}
	DamageAmount *= Mode ? Mode->GetPlayerDamageFactor() : 1.f;
	LoseHealth(DamageAmount, *GetNameSafe(DamageCauser));
	return DamageAmount;
}

void AFPSCharacter::HurtByOwnBlast(const FVector& Center, float BlastRadius)
{
	if (IsDead() || !HasAuthority() || IsInvincible())
	{
		return;
	}
	// To the nearest part of the body.
	const float R = GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector L = GetActorLocation();
	const FVector Axis(L.X, L.Y, FMath::Clamp(Center.Z, L.Z - Half + R, L.Z + Half - R));
	const float Amount = ExplosiveRules::SelfDamageAt(BlastRadius, FMath::Max(0.f, FVector::Dist(Axis, Center) - R));
	if (Amount <= 0.f)
	{
		return;
	}
	// Something solid in between (a wall, a house, a big stone) is cover. From a little above the bomb, so that the bumpy
	// ground it lies on is not.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OwnBlast), false, this);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const FVector From = Center + FVector(0, 0, 40.f);
	bool bCover = true;
	for (const float Up : { 0.8f, 0.f })
	{
		FHitResult Hit;
		bCover &= GetWorld()->LineTraceSingleByObjectType(Hit, From, L + FVector(0, 0, Half * Up), Solid, Params);
	}
	if (bCover)
	{
		return;
	}
	AddDamageArrow(Center);
	if (bNetworked && !IsLocallyControlled())
	{
		ClientHurtFrom(Center);
	}
	bKilledByOwnBlast = Amount >= Health;
	LoseHealth(Amount, TEXT("their own explosive"));
}

void AFPSCharacter::LoseHealth(float Amount, const TCHAR* By)
{
	Health = FMath::Max(0.f, Health - Amount);
	HurtFlash = 1.f;
	UE_LOG(LogTemp, Log, TEXT("Player hit by %s for %.0f, health %.0f"), By, Amount, Health);
	if (IsDead())
	{
		bWantsFire = false;
		bAiming = false;
		ReleaseWire();
		StopDead();
		if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
		{
			GM->OnPlayerDied();
		}
	}
}

void AFPSCharacter::UpdateTorch()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	// Big Castle is lit purely by medieval wall torches & iron braziers (no modern flashlight spotlight).
	const bool bOn = Lake && Lake->IsNight() && !Lake->IsBigCastle() && !IsDead();
	if (Torch->IsVisible() != bOn)
	{
		Torch->SetVisibility(bOn);
	}
	if (!bOn && !bTorchWasOn)
	{
		return; // daytime: avoid dirtying the shared MPC buffer every frame while the torch stays off
	}
	bTorchWasOn = bOn;
	// The grass is unlit, so it is told where the beam is (MPC_Lake Torch*) and lights itself in it.
	UMaterialParameterCollection* MPC = ALakeWorld::GetLakeParameters();
	if (!MPC)
	{
		return;
	}
	if (!bOn)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, TEXT("TorchPower"), 0.f);
		return;
	}
	const FVector P = Torch->GetComponentLocation();
	const FVector D = Torch->GetForwardVector();
	UKismetMaterialLibrary::SetVectorParameterValue(this, MPC, TEXT("TorchPos"), FLinearColor(P.X, P.Y, P.Z, TorchRules::RangeM * 100.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MPC, TEXT("TorchDir"), FLinearColor(D.X, D.Y, D.Z, FMath::Cos(FMath::DegreesToRadians(TorchRules::OuterConeDeg))));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, TEXT("TorchPower"), 1.f);
}

void AFPSCharacter::EatenByCrocodile(AActor* Croc)
{
	bCrocHolding = false;
	bEatenByCroc = true;
	TakeDamage(FMath::Max(Health, MaxHealth) * 100.f, FDamageEvent(), nullptr, Croc);
	if (!IsDead())
	{
		// Invincible: it lets go again.
		bEatenByCroc = false;
		bSwimming = false;
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}

void AFPSCharacter::KilledByLandmine(const FVector& BlastCenter, bool bEffects)
{
	if (AShotEffects* Fx = bEffects ? Effects() : nullptr)
	{
		Fx->SpawnLandmineBlast(BlastCenter, LandmineRules::BlastRadiusCm);
	}
	BlastFlash = 1.f;
	ViewShake.Add(LandmineRules::Shake);
	if (AGameAudio* Audio = bEffects ? AGameAudio::Get(GetWorld()) : nullptr)
	{
		Audio->PlayExplosion(BlastCenter, LandmineRules::BlastRadiusCm);
	}
	bKilledByLandmine = true;
	TakeDamage(FMath::Max(Health, MaxHealth) * 100.f, FDamageEvent(), nullptr, nullptr);
	if (!IsDead())
	{
		// Invincible: survives the blast.
		bKilledByLandmine = false;
	}
}

void AFPSCharacter::UpdateSwimming(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Lake || IsDead())
	{
		return;
	}
	const FVector L = GetActorLocation();
	const float Feet = L.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (Lake->IsLabyrinth())
	{
		return;
	}
	if (Lake->IsCastle())
	{
		if (!HasAuthority() || (!IsLocallyControlled() && GetWorld()->GetTimeSeconds() - RevivedAt < 2.0))
		{
			return; // (the host's business; and a phone that has just been told it is back may still say it lies in the valley)
		}
		// No invisible parapet safety: falling off the castle below the lowest storey kills the player on impact
		// (or below the valley floor; flyer throws still fall all the way to the valley for ThrownOffCastle).
		const float FeetM = (Feet - Lake->GetActorLocation().Z) / 100.f;
		const bool bCarried = Tags.Contains(AEnemyCreature::GrabbedTag());
		if (!bCarried && !bThrownOffCastle && FeetM < CastleLayout::LowZ - 2.0f
			&& (!Move->IsFalling() || FeetM < CastleLayout::LowZ - 35.0f))
		{
			FellOffCastle();
		}
		return;
	}
	const float WaterZ = Lake->GetWaterZ();
	const float Depth = WaterZ - Feet;
	const bool bOver = Lake->IsOverWater(FVector2D(L));
	const bool bOnHouseRoof = Lake->IsOnHouseRoof(FVector(L.X, L.Y, Feet));
	// Landmines on top of the brick house: instant explosion death.
	if (LandmineWatch.Tick(DeltaSeconds, bOnHouseRoof && !IsPlanting()))
	{
		KilledByLandmine(FVector(L.X, L.Y, Feet + 15.f));
		if (IsDead())
		{
			return;
		}
	}
	// The crocodile: 35 cm+ deep in the lake — bursts out and snaps, no escape. Not once it is out on land (Lake day 14).
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bCrocInLake = !IsPlanting() && (!GM || !GM->HasCrocodileLeftLake());
	if (bCrocHolding)
	{
		return; // frozen in its jaws
	}
	if (CrocWatch.Tick(DeltaSeconds, bCrocInLake && CrocodileRules::InReach(bOver, Depth)))
	{
		bCrocHolding = true;
		if (!ACrocodileAttack::Strike(this, WaterZ))
		{
			bCrocHolding = false;
		}
		return;
	}

	if (!bSwimming && bOver && Depth > 135.f)
	{
		bSwimming = true;
		Move->SetMovementMode(MOVE_Flying);
	}
	else if (bSwimming && (!bOver || Depth < 110.f))
	{
		bSwimming = false;
		Move->SetMovementMode(MOVE_Falling);
	}
	if (!bSwimming)
	{
		return;
	}
	// Float with the head just above the surface; can dive by swimming downwards.
	const float SurfaceZ = WaterZ - 28.f;
	if (L.Z > SurfaceZ)
	{
		SetActorLocation(FVector(L.X, L.Y, SurfaceZ));
		Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 0.f);
	}
	else if (Move->GetCurrentAcceleration().Z <= 0.f)
	{
		Move->Velocity.Z = FMath::Min(Move->Velocity.Z + 160.f * DeltaSeconds, 90.f);
	}
	if (bPressedJump)
	{
		AddMovementInput(FVector::UpVector, 1.f);
	}
}

// ------------------------------------------------------------------ the special items (SpecialItems.h)

bool AFPSCharacter::TraceTool(float RangeCm, float FatCm, FHitResult& Hit, FVector& OutEnd) const
{
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * RangeCm;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerTool), true, this);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	if (FatCm > 0.f && !(bHit && Hit.GetActor() && Hit.GetActor()->IsA<AEnemyBase>()))
	{
		// (Up to where the thin one landed: never through a wall.)
		FHitResult Fat;
		Params.bTraceComplex = false;
		if (GetWorld()->SweepSingleByChannel(Fat, Start, bHit ? FVector(Hit.ImpactPoint) : End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(FatCm), Params)
			&& Fat.GetActor() && Fat.GetActor()->IsA<AEnemyBase>())
		{
			Hit = Fat;
			OutEnd = Fat.ImpactPoint;
			return true;
		}
	}
	OutEnd = bHit ? FVector(Hit.ImpactPoint) : End;
	return bHit;
}

void AFPSCharacter::FireConfusion(const FWeaponSpec& Spec)
{
	FHitResult Hit;
	FVector End;
	TraceTool(Spec.RangeCm, 25.f, Hit, End); // the only shot of the day: a near miss still hits
	AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor());
	const FLinearColor Pink(1.f, 0.15f, 0.8f);
	if (AShotEffects* Fx = Effects())
	{
		Fx->FireTracer(MuzzleWorld(), End, FImpactInfo());
		const FVector Muzzle = MuzzleWorld();
		for (int32 i = 1; i <= 6; ++i)
		{
			Fx->SpawnPuff(FMath::Lerp(Muzzle, End, i / 6.f), Pink, 14.f + 6.f * i, 0.7f);
		}
	}
	if (Enemy && !Enemy->IsDead())
	{
		Enemy->Confuse();
		HitMarker = 1.f;
		UE_LOG(LogTemp, Log, TEXT("%s is confused: it fights the others now"), *Enemy->GetName());
	}
}

void AFPSCharacter::FireSwap(const FWeaponSpec& Spec)
{
	FHitResult Hit;
	FVector End;
	const bool bHit = TraceTool(Spec.RangeCm, 17.f, Hit, End); // (the ball's own size)
	AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor());
	if (Enemy && !Enemy->IsDead() && Enemy->CanBeSwapped())
	{
		SwapPlaces(Enemy);
		return;
	}
	if (AShotEffects* Fx = Effects())
	{
		FVector FxEnd;
		const FVector Start = Camera->GetComponentLocation();
		Fx->FireBall(MuzzleWorld(), End, AShotEffects::Classify(GetWorld(), Hit, bHit, Start, Start + Camera->GetForwardVector() * Spec.RangeCm, FxEnd));
	}
}

bool AFPSCharacter::FindBarrelSpot(FVector& OutBase) const
{
	if (!Camera || bSwimming || !ABarrel::FindSpot(this, Camera->GetComponentLocation(), Camera->GetForwardVector(), OutBase))
	{
		return false;
	}
	// One that stays must not stand where the next mission starts.
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	return !GM || !Lake || !GM->GetSpecialChoice().BarrelsStay() || FVector::Dist2D(OutBase, Lake->GetPlayerSpawnTransform().GetLocation()) >= BarrelRules::FromStartCm;
}

void AFPSCharacter::BeginPlanting()
{
	if (!IsPlanting())
	{
		KeptArsenal = Arsenal;
	}
	Arsenal = FArsenal::Empty();
	Arsenal.SetPerk(EWeapon::Landmines, true);
	Arsenal.SetSlot(0, EWeapon::Landmines);
	Arsenal.SelectSlot(0);
	MarkMessageLeft = 0.f;
	WeaponsChanged();
}

void AFPSCharacter::EndPlanting()
{
	if (IsPlanting())
	{
		Arsenal = KeptArsenal.GetValue();
		KeptArsenal.Reset();
		MarkMessageLeft = 0.f;
		WeaponsChanged();
	}
}

void AFPSCharacter::MarkMine()
{
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!GM || !Lake || !Camera)
	{
		return;
	}
	// The ground looked at, or looking up or at a wall, the ground below that place.
	const FVector Start = Camera->GetComponentLocation(), Aim = Camera->GetForwardVector();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(MineMark), false, this);
	FHitResult Hit, Floor;
	FVector At = Start + Aim * MineRules::MarkReachCm;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, At, ECC_Visibility, Params))
	{
		At = Hit.ImpactPoint;
	}
	if (!Hit.bBlockingHit || Hit.ImpactNormal.Z < 0.7f)
	{
		const FVector From = At - Aim * (Hit.bBlockingHit ? 40.f : 0.f);
		if (GetWorld()->LineTraceSingleByObjectType(Floor, From, From - FVector(0, 0, 1500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			At = Floor.ImpactPoint;
		}
	}
	const MineRules::ETap Done = GM->MarkMine(Lake->ToMetres(At));
	const int32 Max = GM->GetMaxMarks(), N = GM->GetMineMarks().Num();
	MarkMessage = Done == MineRules::ETap::Placed ? FString::Printf(TEXT("MARKED  %d / %d"), N, Max)
		: Done == MineRules::ETap::Removed ? FString(TEXT("TAKEN BACK"))
		: Done == MineRules::ETap::AllPlaced ? FString::Printf(TEXT("ALL %d ARE MARKED"), Max)
		: FString(TEXT("NOT HERE"));
	MarkMessageLeft = 1.5f;
	if (AGameAudio* Audio = Done == MineRules::ETap::Placed || Done == MineRules::ETap::Removed ? AGameAudio::Get(GetWorld()) : nullptr)
	{
		Audio->PlayMineClick(At);
	}
}

void AFPSCharacter::PutBarrel()
{
	FVector Base;
	if (FindBarrelSpot(Base))
	{
		ABarrel::Place(GetWorld(), Base, FMath::FRandRange(0.f, 360.f), Arsenal.BlastDamage(), this);
	}
}

void AFPSCharacter::ShockBarrels(const FVector& Start, const FVector& Aim, float RangeCm, float CosCone) const
{
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShockBarrel), true, this);
	ABarrel::StrikeWhere(GetWorld(), [&](const ABarrel& B)
	{
		const FVector To = B.GetMiddle() - Start;
		const float Dist = To.Size();
		FHitResult Block;
		return Dist < RangeCm && FVector::DotProduct(To, Aim) >= CosCone * Dist
			&& (!GetWorld()->LineTraceSingleByChannel(Block, Start, B.GetMiddle(), ECC_Visibility, Params) || Block.GetActor() == &B);
	});
}

void AFPSCharacter::SwapPlaces(AEnemyBase* Enemy)
{
	const FVector Mine = GetActorLocation(), Theirs = Enemy->GetActorLocation();
	const float MyYaw = Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw;
	const float TheirYaw = Enemy->GetActorRotation().Yaw;
	const FVector AimInBody = Enemy->GetActorRotation().UnrotateVector(Enemy->GetAimPoint() - Theirs);
	FVector MyNew, TheirNew;
	SwapRules::NewCentres(Mine, GetSimpleCollisionHalfHeight(), Theirs, Enemy->GetSimpleCollisionHalfHeight(), MyNew, TheirNew);
	if (Enemy->IsCarried())
	{
		Enemy->Release(FVector::ZeroVector); // snatched from the flyer's claws
	}
	// No sweep: each goes exactly where the other was, whatever is in between, and faces the way the other did.
	const FRotator TheirNewRot(0.f, MyYaw, 0.f);
	Enemy->SetActorLocationAndRotation(TheirNew, TheirNewRot, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorLocationAndRotation(MyNew, FRotator(0.f, TheirYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	TurnLeft = 0.f; // (a 180 turn under way would turn the new view)
	if (Controller)
	{
		const FVector Eye = Camera ? Camera->GetComponentLocation() : GetPawnViewLocation();
		Controller->SetControlRotation(SwapRules::NewView(TheirYaw, Eye, TheirNew + TheirNewRot.RotateVector(AimInBody)));
	}
	bSwimming = false;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (UCharacterMovementComponent* Move = Enemy->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		if (Move->IsMovingOnGround())
		{
			Move->SetMovementMode(MOVE_Falling); // finds its feet again
		}
	}
	Enemy->OnTeleported();
	HitMarker = 1.f;
	if (AShotEffects* Fx = Effects())
	{
		Fx->FireBall(MyNew, TheirNew, FImpactInfo());
		for (const FVector& P : { Mine, Theirs })
		{
			for (int32 i = 0; i < 5; ++i)
			{
				Fx->SpawnPuff(P + FMath::VRand() * 45.f, FLinearColor(1.f, 1.f, 1.f), 40.f, 0.6f);
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("Swapped places with %s"), *Enemy->GetName());
}

void AFPSCharacter::FireWire(const FWeaponSpec& Spec)
{
	FHitResult Hit;
	FVector End;
	const float Range = WireRules::RangeWith(Arsenal.GetUpgrades(EWeapon::WireGun));
	bool bHit = TraceTool(Range, 12.f, Hit, End);
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && !Cast<AEnemyBase>(Hit.GetActor()))
	{
		// Trees are solid only as a short trunk: their branches and leaves are looked up (up to what is solid behind).
		const FVector Eye = Camera->GetComponentLocation();
		FVector Hook;
		if (Lake->TraceTrees(Eye, Camera->GetForwardVector(), WireRules::LeavesFromCm, bHit ? FVector::Dist(Eye, End) : Range, Hook))
		{
			End = Hook;
			bHit = true;
		}
	}
	WirePoint = End;
	WireActor.Reset();
	if (!bHit)
	{
		WireMissTime = 0.15f; // it flies out and comes back
		return;
	}
	if (AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor()))
	{
		// It moves: the hook goes along.
		WireActor = Enemy;
		WirePoint = Enemy->GetActorTransform().InverseTransformPosition(End);
	}
	bWired = true;
}

void AFPSCharacter::ReleaseWire()
{
	if (!bWired)
	{
		return;
	}
	bWired = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxFlySpeed = 300.f; // (swimming)
	if (!IsDead() && !bSwimming && !bCrocHolding && Move->MovementMode == MOVE_Flying)
	{
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = Move->Velocity.GetClampedToMaxSize(WalkSpeed); // no longer pulled: only a little swing is left
	}
}

void AFPSCharacter::TickWire(float DeltaSeconds)
{
	if (!bWired)
	{
		return;
	}
	const AEnemyBase* Enemy = Cast<AEnemyBase>(WireActor.Get());
	const bool bOnActor = !WireActor.IsExplicitlyNull();
	if (IsDead() || bCrocHolding || Arsenal.GetCurrent() != EWeapon::WireGun || (bOnActor && (!Enemy || Enemy->IsDead())))
	{
		ReleaseWire();
		return;
	}
	const FVector Hook = Enemy ? Enemy->GetActorTransform().TransformPosition(WirePoint) : WirePoint;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->MovementMode != MOVE_Flying)
	{
		Move->SetMovementMode(MOVE_Flying);
	}
	Move->MaxFlySpeed = WireRules::SpeedCmS;
	Move->Velocity = WireRules::PullVelocity(GetActorLocation(), Hook, DeltaSeconds);
}

void AFPSCharacter::DrawWire(float DeltaSeconds)
{
	WireMissTime = FMath::Max(0.f, WireMissTime - DeltaSeconds);
	const bool bShow = (bWired || WireMissTime > 0.f) && !IsDead();
	if (!WireLine || !WireHook)
	{
		return;
	}
	if (bShow)
	{
		const AActor* On = bWired ? WireActor.Get() : nullptr;
		const FVector From = MuzzleWorld(), To = On ? On->GetActorTransform().TransformPosition(WirePoint) : WirePoint;
		const FVector Span = To - From;
		WireLine->SetWorldLocationAndRotation((From + To) * 0.5f, Span.Rotation());
		WireLine->SetWorldScale3D(FVector(Span.Size(), 1.8f, 1.8f) / 100.f);
		WireHook->SetWorldLocationAndRotation(To, FRotationMatrix::MakeFromZ(Span.GetSafeNormal()).Rotator());
		WireHook->SetWorldScale3D(FVector(9.f, 9.f, 18.f) / 100.f);
	}
	if (WireLine->IsVisible() != bShow)
	{
		WireLine->SetVisibility(bShow);
		WireHook->SetVisibility(bShow);
	}
}

void AFPSCharacter::TickEating(float DeltaSeconds)
{
	FRifleState& W = Arsenal.State();
	bEating = Arsenal.GetCurrent() == EWeapon::Thighs && bWantsFire && !IsDead() && W.Ammo > 0 && W.Cooldown <= 0.f && Health < MaxHealth;
	if (!bEating)
	{
		return;
	}
	const ThighRules::FEating::FOutput Out = Eating.Eat(DeltaSeconds);
	Heal(Out.Heal);
	if (Out.bBite)
	{
		BiteNod = 1.f;
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayGunShot(EWeapon::Thighs);
		}
	}
	if (Out.bFinished)
	{
		--W.Ammo;
		SwitchDip = 1.f; // the bone goes, the next one comes up
		W.Cooldown = FArsenal::SwitchTime;
	}
}

void AFPSCharacter::UpdateDarkness()
{
	const bool bDark = Arsenal.GetCurrent() == EWeapon::DarkLaser && !IsDead() && (!bNetworked || IsLocallyControlled());
	if (bDark && DarkShells.Num() == 0 && Camera)
	{
		// Balls of darkness round the eyes: see-through ones that thicken over the last metres, then a solid one.
		UMaterialInterface* Sheet = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_FogSheet.M_FogSheet"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Solid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FLinearColor Night(0.004f, 0.004f, 0.006f);
		const float Radius[] = { 0.6f, 0.72f, 0.82f, 0.9f, 0.96f, 1.f };
		const uint8 Alpha[] = { 60, 80, 110, 140, 170, 255 };
		for (int32 i = 0; i < UE_ARRAY_COUNT(Radius); ++i)
		{
			const bool bSolid = i == UE_ARRAY_COUNT(Radius) - 1;
			UMaterialInterface* Base = bSolid ? Solid : Sheet;
			if (!Base)
			{
				continue;
			}
			UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Base, this);
			Mat->SetVectorParameterValue(bSolid ? TEXT("Color") : TEXT("FogColor"), Night);
			TArray<FVector> V;
			TArray<int32> T;
			TArray<FColor> C;
			constexpr int32 Rings = 12, Sides = 24;
			const float R = SpecialRules::DarkVisionCm * Radius[i];
			for (int32 a = 0; a <= Rings; ++a)
			{
				const float Lat = UE_PI * a / Rings;
				for (int32 b = 0; b <= Sides; ++b)
				{
					const float Lon = UE_TWO_PI * b / Sides;
					V.Add(FVector(FMath::Sin(Lat) * FMath::Cos(Lon), FMath::Sin(Lat) * FMath::Sin(Lon), FMath::Cos(Lat)) * R);
					C.Add(FColor(255, 255, 255, Alpha[i]));
				}
			}
			for (int32 a = 0; a < Rings; ++a)
			{
				for (int32 b = 0; b < Sides; ++b)
				{
					const int32 A = a * (Sides + 1) + b, B = A + 1, D = A + Sides + 1, E = D + 1;
					// The solid one both ways round (its material is one-sided), the see-through ones are two-sided.
					T.Append({ A, B, D, B, E, D });
					if (bSolid)
					{
						T.Append({ A, D, B, B, D, E });
					}
				}
			}
			UProceduralMeshComponent* Shell = NewObject<UProceduralMeshComponent>(this);
			Shell->SetupAttachment(Camera);
			Shell->SetUsingAbsoluteRotation(true);
			Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Shell->SetCastShadow(false);
			Shell->RegisterComponent();
			Shell->CreateMeshSection(0, V, T, TArray<FVector>(), TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false);
			Shell->SetMaterial(0, Mat);
			Shell->SetTranslucentSortPriority(100 - i); // the nearest is drawn last
			DarkShells.Add(Shell);
		}
	}
	for (USceneComponent* Shell : DarkShells)
	{
		if (Shell->IsVisible() != bDark)
		{
			Shell->SetVisibility(bDark);
		}
	}
}
