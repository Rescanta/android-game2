#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Enemy/EnemyBrains.h"
#include "FireBreath.generated.h"

class UProceduralMeshComponent;

/**
 * The fire flyer's breath (CASTLE DEFENCE days 7 and 8), plain C++: within reach and with a clear view it stops in the
 * air, draws breath (its mouth begins to glow: the warning), then blows a jet of fire that follows its victim more
 * slowly than somebody can run, so running sideways gets out of it.
 */
struct ANDROIDGAME2_API FFireBreath
{
	enum class EState : uint8 { Ready, Inhale, Breathe };
	struct FOutput
	{
		bool bBusy = false;    // hangs in the air facing its victim instead of flying on
		bool bStarted = false; // the fire starts this frame
		bool bBurn = false;    // whoever is in the jet is burnt this frame
	};

	static constexpr float RangeCm = 1150.f;       // starts a breath this close
	static constexpr float ReachCm = 1350.f;       // the jet's length
	static constexpr float InhaleSeconds = 0.6f;
	static constexpr float BreatheSeconds = 1.6f;
	static constexpr float RestSeconds = 3.5f;     // claws in between
	static constexpr float BurnEverySeconds = 0.4f;
	static constexpr float BurnDamage = 18.f;      // at full strength 4 burns = 72 of the player's 240
	static constexpr float HalfAngleDeg = 11.f;
	static constexpr float BodyCm = 45.f;          // a body this wide is caught by the jet's edge
	static constexpr float TurnDegPerSecond = 48.f;

	EState State = EState::Ready;
	float Timer = 0.f;
	float Rest = 0.8f;
	float BurnTimer = 0.f;
	/** Where the fire goes (world, unit length). */
	FVector Aim = FVector::ForwardVector;

	/** ToVictim = from the mouth to the middle of the victim. */
	FOutput Update(float DeltaSeconds, const FEnemySense& In, const FVector& ToVictim);
	bool IsBreathing() const { return State == EState::Breathe; }
	/** 0..1 while drawing breath, 1 while the fire comes. */
	float Glow() const;
	/** 0 (shut) .. 1 (wide open): the mouth opens while it draws breath, before any fire comes, and shuts afterwards. */
	float MouthOpen() const;
	static constexpr float MouthOpenedBy = 0.65f; // of InhaleSeconds
	static constexpr float MouthShutSeconds = 0.35f;
	static bool IsInJet(const FVector& Aim, const FVector& ToVictim);
};

/**
 * The fire flyer's flames: its head always burns, and in a breath the same fire shoots out of its mouth. Pictures of a real
 * flame (T_Flame, 32 frames going round; M_Flame) on quads turned to the camera, all in one small mesh with a fixed
 * number of corners that is rewritten every frame.
 */
UCLASS()
class ANDROIDGAME2_API UFlameJetComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	static constexpr int32 MaxFlames = 100; // of the breath
	static constexpr int32 HeadFlames = 27;

	void Setup();
	/** Every frame, before Update: the burning head. HeadToWorld = the head turned as it is held (X = where it looks), in cm. */
	void SetHead(const FTransform& HeadToWorld, const FVector& Velocity) { HeadAt = HeadToWorld; HeadVelocity = Velocity; }
	/** Every frame. Mouth / Direction in the world, LengthCm = how far until a wall; Glow01 = the fire gathering in the mouth. */
	void Update(float DeltaSeconds, bool bBlow, const FVector& Mouth, const FVector& Direction, float LengthCm, float Glow01);
	/** Flames of the breath in the air now. */
	int32 NumFlames() const { return Flames.Num(); }

private:
	struct FFlame
	{
		FVector Pos, Vel;
		float Age = 0.f, Life = 0.6f, Size = 60.f, Left = 0.f;
		float Tone = 0.f;  // redder (+) / yellower (-) than its age says
		float Frame = 0.f; // where in the going round it starts
	};
	struct FQuad
	{
		FVector Base, Along; // the flame's foot and, from there, its tip
		float Width = 0.f, Frame = 0.f, Hot = 1.f, Strength = 1.f, Depth = 0.f;
		bool bMirror = false;
	};
	void Draw(TArray<FQuad>& Quads, const FVector& Eye);
	TArray<FFlame> Flames;
	float EmitDebt = 0.f, Clock = 0.f;
	FTransform HeadAt = FTransform::Identity;
	FVector HeadVelocity = FVector::ZeroVector, Lean = FVector::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mesh;
};
