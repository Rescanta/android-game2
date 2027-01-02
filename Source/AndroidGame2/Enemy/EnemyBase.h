#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Enemy/EnemyBrains.h"
#include "Game/SpawnRules.h"
#include "EnemyBase.generated.h"

namespace GrandSurvival { enum class EFoe : uint8; }

class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * What all enemies share: health with headshots (x2.5 on head hitboxes), shots hit accurate body-part hitboxes
 * instead of the capsule, primitive body parts with the dark outline shell, sensing the player and walking
 * the route round the lake with a sidestep when stuck. Subclasses build the body and drive a brain.
 */
UCLASS(Abstract)
class ANDROIDGAME2_API AEnemyBase : public ACharacter
{
	GENERATED_BODY()

public:
	AEnemyBase();

	/** Body parts this big (cm) get a dark outline shell; small bits (fingers, hems, teeth) don't. */
	/** Dark contours round the enemies: switched off (the user asked for them to go, Dec 2026). */
	static constexpr bool bDrawOutlines = false;
	static bool WantsOutline(const FVector& SizeCm) { return SizeCm.GetMin() >= 4.f; }
	int32 NumOutlines() const { return Outlines.Num(); }

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Multiplayer: a hit from the joined phone, dealt on the host (bHead: a headshot, x2 like any other). */
	float TakeNetHit(float Damage, const FVector& Dir, bool bHead, AController* By, AActor* Causer);
	/** True if this hit would be a headshot (the joined phone tells the host). */
	bool IsHeadshot(const FHitResult& Hit) const { return IsHeadHit(Hit); }
	const TArray<TObjectPtr<UPrimitiveComponent>>& GetHeadHitboxes() const { return HeadHitboxes; }

	/** Part of the level's waves (FWaveRun): must be killed for the level to be won. The forest / lake snakes aren't. */
	bool bCountsForLevel = false;
	/** The hit that killed it was a headshot ("HEADSHOT!" over the kill). */
	bool bKilledByHeadshot = false;

	/** Carried by a flyer (a spear creature or a snake): no moving or attacking of its own; it can still be shot. The
	 *  carrier places it every frame. */
	void PickUp(AActor* InCarrier);
	/** Dropped / thrown by the carrier with this velocity (falls, lands and fights; a dead one just drops). */
	void Release(const FVector& Velocity);
	bool IsCarried() const { return Carrier.IsValid(); }
	AActor* GetCarrier() const { return Carrier.Get(); }

	/** Hit by the CONFUSION GUN: until it dies it fights the other enemies (and they fight it), never the player. It
	 *  still counts for the level. Pink stars circle over its head and the crosshair is green on it. */
	void Confuse();
	bool IsConfused() const { return bConfused; }

	/** A shot this close to a creature (the bullet's whole way and where it lands, cm) makes a walking one run. */
	static constexpr float ShotAlertCm = 500.f;
	/** ...and so does another enemy getting hurt this close, or a blast this far past its radius. */
	static constexpr float HurtAlertCm = 1200.f;
	/** A player's or ally's shot flew From -> To (where it landed). */
	static void AlertAlongShot(UWorld* World, const FVector& From, const FVector& To, float WithinCm = ShotAlertCm);
	static void AlertAround(UWorld* World, const FVector& Where, float WithinCm) { AlertAlongShot(World, Where, Where, WithinCm); }
	/** Does the line From -> To pass through its visible body (ExtraCm: or this close by)? The hitboxes may be rougher. OutAt: where it goes in. */
	virtual bool IsBodyCrossed(const FVector& From, const FVector& To, float ExtraCm = 0.f, FVector* OutAt = nullptr) const;
	/** A bullet's way: the first thing hit, flying on past creatures whose hitboxes it touches but not their bodies. */
	static bool TraceShot(const UWorld* World, FHitResult& Hit, const FVector& From, const FVector& To, const struct FCollisionQueryParams& Params);
	/** Put somewhere else in one go (the SWAP GUN). */
	virtual void OnTeleported() {}
	/** False: the swap gun has no effect on it now. */
	virtual bool CanBeSwapped() const { return !bEntering; } // (outside the invisible wall the player would be stuck)

	EEnemyKind GetKind() const { return Kind; }
	bool IsDead() const { return Health <= 0.f; }
	/** True if the last damage dealt to this enemy came from the player (not an ally). */
	bool WasKilledByPlayer() const { return bLastHitByPlayer; }
	/** True once the player has hurt it at all (an assist when an ally finishes it: Rewards::Payout). */
	bool WasHurtByPlayer() const { return bHurtByPlayer; }
	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	/** Where shock bolts and the like aim at (middle of the body). */
	virtual FVector GetAimPoint() const { return GetActorLocation() + FVector(0, 0, 25.f); }

	/** Engine basic shape (Sphere, Cylinder, Cube, Cone) and /Game/Lake/Materials material by name. */
	static UStaticMesh* Shape(const TCHAR* Name);
	static UMaterialInterface* LakeMaterial(const TCHAR* Name);
	/** LABYRINTH: cells to go to its target through the passages, -1 = no way there. */
	int32 GetMazeSteps() const { return MazeSteps; }
	bool CanSeeTarget() const { return bLineOfSight; }
	/** GRAND CASTLE: metres to go to its target through the halls and over the stairs, < 0 = no way there. */
	float GetWayMetres() const { return WayMetres; }
	/** GRAND CASTLE's survival: which of its kinds this is (GrandSurvival::EFoe::Count = none of them). */
	GrandSurvival::EFoe GetGrandFoe() const { return GrandFoe; }
	void SetGrandFoe(GrandSurvival::EFoe Foe) { GrandFoe = Foe; }
	/** This much health when unhurt (before ApplyDifficultyHealth). */
	void SetFullHealth(float InHealth) { MaxHealth = Health = InHealth; }
	/** LABYRINTH: it stays about where it is until it sees somebody to go for (or is hurt), and is after them from then on. */
	virtual void WaitToSee() { bWaitsToSee = true; }
	bool IsWaitingToSee() const { return bWaitsToSee; }
	static constexpr float SeesWithinCm = 7000.f;
	/** Made of wood (the tutorial's targets): chips fly instead of blood, a knock instead of a yell. */
	virtual bool IsWooden() const { return false; }
	/** Can the gunner's kick throw it back? */
	virtual bool CanBePushed() const { return true; }

protected:
	virtual void BeginPlay() override;
	/** True if a shot that hit this is a headshot (Rewards::HeadshotMultiplier damage): its line goes through the head, no more than HeadDepthCm
	 *  behind where it came into the body (a neck, a leg or leaves in front of the head don't save it). */
	virtual bool IsHeadHit(const FHitResult& Hit) const;
	float HeadDepthCm = 40.f;
	/** Called on every hit that hurts (before death is checked). */
	virtual void OnHurt(float Amount) {}
	/** Something dangerous happened close by (AlertAlongShot). */
	virtual void OnAlerted() {}
	/** Called once when health reaches zero (after collision is off and the game mode was told). */
	virtual void OnDeath() {}
	/** Just hit by the confusion gun. */
	virtual void OnConfused() {}
	/** Just let go by its carrier, alive (Release). */
	virtual void OnReleased() {}
	/** Killed in mid-air (flyers): the body falls under gravity to the ground (Tick). */
	virtual bool FallsWhenKilled() const { return false; }
	/** Goes on legs (or its belly): floats when it gets into deep water. Not flyers and those who swim by themselves. */
	virtual bool CanWade() const { return true; }
	/** Goes for the player even when an ally is nearer. */
	virtual bool PrefersPlayer() const { return false; }
public:
	/** The body is still dropping to the ground. */
	bool IsCorpseFalling() const { return bCorpseFalling; }
	/** Apply the difficulty and the mode's factor (ALakeGameMode::EnemyHealthFactor) to MaxHealth & Health once after spawn/setup. */
	void ApplyDifficultyHealth();
	/** Boss died: stop attacking and flee away (or hide inside the chicken hut). */
	void StartFleeing(const FVector& AwayFrom);
	void StartHidingInHut(const FVector& InsidePos);
	/** Can walk through the invisible wall round the map (out of the woods, or back into them). */
	void IgnoreBoundary();
	/**
	 * Comes out of the fog round the lake: spawned past the invisible boundary, it goes to EntryXY (world cm, on the grass) first,
	 * through the boundary, which is solid for it again once it is in. Flyers just fly in.
	 */
	void EnterFromWoods(const FVector2D& EntryXY);
	bool IsEntering() const { return bEntering; }
	/** Swimming in the lake, because whoever it goes for is in there (TickWading). */
	bool IsWading() const { return bWading; }
	/** It floats with this share of its height under water, at this share of its speed on land. */
	static constexpr float WadeSunk = 0.6f;
	static constexpr float WadeSpeed = 0.6f;
	const FVector2D& GetEntryPoint() const { return EntryPoint; }
	bool IsFleeing() const { return bFleeing; }
	bool IsHidingInHut() const { return bHidingInHut; }
protected:

	USceneComponent* Pivot(USceneComponent* Parent, const FVector& Loc, const FRotator& Rot = FRotator::ZeroRotator);
	UStaticMeshComponent* Part(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator, bool bHitbox = false);
	/** A copy of a mesh-texture material (M_MeshTex "Tint") in another colour; it keeps its outline if the base had one. */
	UMaterialInterface* Tinted(UMaterialInterface* Base, const FLinearColor& Tint);

	/** Who it goes for: the player, or the ally (AAllyFighter) when he is nearer and alive. Picked in UpdateSense. */
	APawn* GetTarget() const;
	/** The target is alive (player not dead / ally not fallen). */
	static bool IsTargetAlive(const APawn* Target);

	/** Line of sight to the target and the next waypoint, refreshed 4x a second. bDirect: fly straight (no lake detour). */
	void UpdateSense(float DeltaSeconds, float EyeHeight, bool bDirect = false);
	/** (In a labyrinth somebody behind a wall is as far away as the way to them is long: nobody strikes at walls.) */
	FEnemySense SensePlayer() const;
	/** In and about the Lake castle: the waypoint over its stairs and round its walls instead (LakeCastleNav). False = not there. */
	bool RouteThroughLakeCastle();
	/** Walk towards the waypoint, sidestepping for a moment when stuck on a trunk or wall. TurnDegrees: weave off the line. */
	void WalkToWaypoint(float DeltaSeconds, float SidestepStrength = 1.5f, float TurnDegrees = 0.f);
	void TurnTowardsPlayer(float DeltaSeconds, float Speed = 8.f);
	void HurtPlayer(float Damage);
	/** True when nothing solid (walls, floors, trunks, rocks) stands between this creature and Victim. */
	bool HasClearReach(const AActor* Victim) const;
	/** True if the player is in front (within ~65 degrees). */
	bool PlayerInFront(float MinDot = 0.4f) const;

	EEnemyKind Kind = EEnemyKind::Spear;
	UPROPERTY(Replicated)
	float MaxHealth = 100.f;
	/** Replicated: a joined phone's copy flinches, yells and falls over when the host's creature does. */
	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;
	UFUNCTION()
	void OnRep_Health(float OldHealth);
	float DeathTime = -1.f;
	float FlinchTime = 0.f;
	bool bLineOfSight = false;
	FVector2D Waypoint = FVector2D::ZeroVector;
	/** GRAND CASTLE: wall-gun walls close every way to the target (the waypoint leads up to one of them). */
	bool bWalledOff = false;
	/** GRAND CASTLE: the way to the target (metres) and the waypoint with its height (on the floor, world cm). */
	float WayMetres = 0.f;
	FVector WayPoint3D = FVector::ZeroVector;
	/** Its way to somewhere else (feet, castle metres) instead of to the target. */
	/** GRAND CASTLE and BIG CASTLE: each by its own way through the halls. */
	void RouteThroughGrandCastle(const class ALakeWorld& Lake, const FVector& ToFeetM);
	GrandSurvival::EFoe GrandFoe;
	/** LABYRINTH: cells to go to the target through the passages (FLabyrinthNav), -1 = no way there. */
	int32 MazeSteps = 0;
	bool bWaitsToSee = false;
	TWeakObjectPtr<APawn> Target;
	FVector FleeOrigin = FVector::ZeroVector;
	FVector HutHideTarget = FVector::ZeroVector;

	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> HeadHitboxes;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Hitboxes;
	/** Balls round the hitboxes that are flattened spheres: the engine's sphere collides only as the biggest BALL that fits in (test Enemy.EveryHead:
	 *  most shots at the snakes' heads flew through). They only find the creature, IsBodyCrossed says whether the body was hit. */
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> RoughHitboxes;
	/** Dark contour round head and body so the enemy stands out from far away (see M_Outline). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OutlineMaterial;
	/** Parts in these materials (skin, clothes) form the silhouette and get outlined. */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> OutlinedMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Outlines;

private:
	void Die();

	/** The nearest living enemy a confused one can go for (null = none left: it stands about). */
	AEnemyBase* PickEnemyTarget() const;
	void UpdateConfusionStars(float DeltaSeconds);
	bool bConfused = false;
	float ConfusionTime = 0.f;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ConfusionStars;

	/** Cries of pain and the dying yell (AGameAudio). */
	void PlayHurtSound(float Damage);

	/** Blood where another enemy (or its missile) hit it. The player's shots make their own (AShotEffects). */
	void Bleed(const AActor* By);
	double LastBleedTime = -100.0;
public:
	double GetLastBleedTime() const { return LastBleedTime; }
private:

	TWeakObjectPtr<AActor> Carrier;
	/** Killed while carried (or let go dead): the body drops to the ground by hand (its capsule no longer collides). */
	bool bCorpseFalling = false;
	FVector CorpseVelocity = FVector::ZeroVector;
	bool bDifficultyApplied = false;
	bool bFleeing = false;
	bool bEntering = false;
	FVector2D EntryPoint = FVector2D::ZeroVector;
	/** That close to its entry point (metres) it has arrived there. */
	static constexpr float EntryReached = 2.f;
	/** How far inside the boundary wall (metres) its body no longer touches it. */
	float BoundaryRoom() const;
	float EnterTime = 0.f;
	/** Seconds after which one held up out there is put on the grass. */
	float EnterGiveUp = 10.f;
	void TickEntering(float DeltaSeconds);
	/** A walker in water too deep for it floats, up to its chest in it, and swims slowly; on the bank it walks again. */
	void TickWading(float DeltaSeconds);
	bool bWading = false;
	/** Seconds it has been held up in the water, by the stones along the bank: then it hops out over them. */
	float BankTime = 0.f;
	bool bHidingInHut = false;

	double LastGruntTime = -100.0;
	bool bLastHitByPlayer = false;
	bool bHurtByPlayer = false;
	/** TakeNetHit: the next hit is a headshot. */
	bool bForceHeadshot = false;
	float SenseTimer = 0.f;
	float StuckTime = 0.f;
	float SidestepTime = 0.f;
	float SidestepSign = 1.f;
	/** Walking, but for HeldFor seconds no further than HeldWithinCm from HeldAt. */
	static constexpr float HeldWithinCm = 500.f;
	FVector2D HeldAt = FVector2D(1.e9f, 1.e9f);
	float HeldFor = 0.f;
	bool bPocketStep = false;
};
