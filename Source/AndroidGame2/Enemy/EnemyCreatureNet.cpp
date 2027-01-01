// MULTIPLAYER: the joining phone's copy of a creature. The host moves it and decides everything; its looks come once (FCreatureLook),
// what it is doing whenever that changes (FCreatureShow), and the copy plays that with its own timers.

#include "Enemy/EnemyCreature.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Audio/GameAudio.h"
#include "World/LakeWorld.h"

void AEnemyCreature::FillNetLook()
{
	NetLook.bSet = true;
	NetLook.Kind = uint8(Kind);
	NetLook.Variant = uint8(Variant);
	NetLook.LabyrinthFoe = uint8(LabyrinthFoe);
	NetLook.GiantMetres = GiantMetres;
	NetLook.WingScale = WingScale;
	NetLook.Flags = (bBigWings ? FCreatureLook::BigWings : 0) | (bSwiftFlyer ? FCreatureLook::Swift : 0) | (bFireFlyer ? FCreatureLook::Fire : 0)
		| (bCastleBossBrute ? FCreatureLook::Boss : 0) | (bCastleFlyer ? FCreatureLook::Castle : 0) | (bMeleeOnly ? FCreatureLook::MeleeOnly : 0);
}

void AEnemyCreature::ApplyNetLook()
{
	if (!NetLook.bSet)
	{
		return;
	}
	const float HostHealth = Health, HostMax = MaxHealth;
	auto Has = [this](uint8 Flag) { return (NetLook.Flags & Flag) != 0; };
	if (Has(FCreatureLook::Boss))
	{
		MakeCastleBossBrute();
	}
	else
	{
		SetKind(EEnemyKind(NetLook.Kind), NetLook.GiantMetres);
		SetVariant(EEnemyVariant(NetLook.Variant));
	}
	LabyrinthFoe = LabyrinthFoes::EFoe(NetLook.LabyrinthFoe);
	WingScale = NetLook.WingScale;
	bBigWings = Has(FCreatureLook::BigWings);
	bSwiftFlyer = Has(FCreatureLook::Swift);
	bFireFlyer = Has(FCreatureLook::Fire);
	bCastleFlyer = Has(FCreatureLook::Castle);
	bMeleeOnly = Has(FCreatureLook::MeleeOnly);
	Brain.bHasThrowSpear = !bMeleeOnly;
	MaxHealth = HostMax;
	Health = HostHealth;
	PrevFlyerYaw = GetActorRotation().Yaw;
}

FCreatureShow AEnemyCreature::MakeNetShow() const
{
	FCreatureShow S;
	S.State = Kind == EEnemyKind::Giant ? uint8(GiantBrain.State) : Kind == EEnemyKind::Flyer ? uint8(FlyerBrain.State)
		: Kind == EEnemyKind::Archer ? uint8(ArcherBrain.State) : uint8(Brain.State);
	S.Flags = (bBossPouncing ? FCreatureShow::Pounce : 0) | (BossLanded >= 0.f ? FCreatureShow::Landed : 0) | (bStooping ? FCreatureShow::Stoop : 0)
		| (JumpTime >= 0.f ? FCreatureShow::Jump : 0) | (bAtGate && !bGateFight ? FCreatureShow::AtGate : 0);
	S.Stone = IsHoldingStone() ? uint8(FMath::Clamp(FMath::RoundToInt(HeldStone->GetRelativeScale3D().X * 20.f), 1, 255)) : 0;
	if (bFireFlyer)
	{
		S.Fire = uint8(FireBreath.State);
		S.Aim = FireBreath.State == FFireBreath::EState::Ready ? FVector::ForwardVector : FireBreath.Aim;
	}
	return S;
}

void AEnemyCreature::UpdateNetShow()
{
	if (!HasAuthority() || GetNetMode() != NM_ListenServer)
	{
		return;
	}
	if (const FCreatureShow Now = MakeNetShow(); !(Now == NetShow))
	{
		NetShow = Now;
	}
}

void AEnemyCreature::OnRep_NetShow(const FCreatureShow& Old)
{
	auto Is = [this](uint8 Flag) { return (NetShow.Flags & Flag) != 0; };
	auto Was = [&Old](uint8 Flag) { return (Old.Flags & Flag) != 0; };
	if (NetShow.State != Old.State)
	{
		// The same state as the host's, from its beginning.
		switch (Kind)
		{
		case EEnemyKind::Giant:
		{
			const FGiantBrain::EState Before = GiantBrain.State;
			GiantBrain.State = FGiantBrain::EState(NetShow.State);
			GiantBrain.Timer = GiantBrain.State == FGiantBrain::EState::Windup ? GiantBrain.WindupTime : GiantBrain.State == FGiantBrain::EState::Smash ? GiantBrain.SmashTime
				: GiantBrain.State == FGiantBrain::EState::Recover ? GiantBrain.RecoverTime : 0.f;
			if (GiantBrain.State == FGiantBrain::EState::Recover && (Before == FGiantBrain::EState::Smash || Before == FGiantBrain::EState::Windup) && !Old.Stone && !NetShow.Stone
				&& !Is(FCreatureShow::AtGate) && !IsDead())
			{
				ShakeGround(GetActorLocation() + GetActorForwardVector() * BigFight::ClubReachPerScale * BodyScale - FVector(0, 0, GetSimpleCollisionHalfHeight()), true); // the club has come down
			}
			break;
		}
		case EEnemyKind::Flyer:
			FlyerBrain.State = FFlyerBrain::EState(NetShow.State);
			FlyerBrain.Timer = FlyerBrain.State == FFlyerBrain::EState::Dive ? FlyerBrain.MaxDiveTime : FlyerBrain.State == FFlyerBrain::EState::Slash ? FlyerBrain.SlashTime
				: FlyerBrain.State == FFlyerBrain::EState::Climb ? FlyerBrain.ClimbTime : 0.f;
			break;
		case EEnemyKind::Archer:
			ArcherBrain.State = FArcherBrain::EState(NetShow.State);
			ArcherBrain.Timer = ArcherBrain.State == FArcherBrain::EState::Draw ? ArcherBrain.DrawTime : ArcherBrain.State == FArcherBrain::EState::Nock ? ArcherBrain.NockTime
				: ArcherBrain.State == FArcherBrain::EState::BashWindup ? ArcherBrain.BashWindup : ArcherBrain.BashRecover;
			break;
		default:
			Brain.ShowState(FCreatureBrain::EState(NetShow.State));
			if (Brain.State == FCreatureBrain::EState::Drawing && HandSpear && !bCastleBossBrute)
			{
				HandSpear->SetVisibility(false, true); // it has just left his hand (the next one comes from the back: Animate)
			}
			break;
		}
	}
	// The brute's leap: in the air, then the moment after it.
	if (Is(FCreatureShow::Pounce) && !Was(FCreatureShow::Pounce))
	{
		bBossPouncing = true;
		BossAirTime = BossAir = 0.f;
		BossLanded = -1.f;
	}
	else if (!Is(FCreatureShow::Pounce) && Was(FCreatureShow::Pounce))
	{
		bBossPouncing = false;
		BossLanded = 0.f;
	}
	if (Is(FCreatureShow::Stoop) != Was(FCreatureShow::Stoop) && bCastleBossBrute)
	{
		// (Where he is comes from the host: only his size changes here, or his feet would be drawn in the air.)
		bStooping = Is(FCreatureShow::Stoop);
		GetCapsuleComponent()->SetCapsuleSize(bStooping ? StoopCapsuleRadius : 36.f * BodyScale, bStooping ? StoopCapsuleHalfHeight : 90.f * BodyScale);
	}
	if (Is(FCreatureShow::Jump) && !Was(FCreatureShow::Jump))
	{
		JumpTime = 0.f;
	}
	if (NetShow.Stone != Old.Stone)
	{
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		if (UStaticMesh* Rock = NetShow.Stone && Lake && !IsDead() ? Lake->GetRandomRockMesh() : nullptr)
		{
			HoldStone(Rock, FVector(NetShow.Stone / 20.f), Lake->GetRockMaterial());
		}
		else if (HeldStone)
		{
			HeldStone->SetVisibility(false);
		}
	}
	if (bFireFlyer)
	{
		FireBreath.Aim = NetShow.Aim;
		if (const FFireBreath::EState Fire = FFireBreath::EState(NetShow.Fire); Fire != FireBreath.State)
		{
			FireBreath.State = Fire;
			FireBreath.Timer = Fire == FFireBreath::EState::Inhale ? FFireBreath::InhaleSeconds : FFireBreath::BreatheSeconds;
			FireBreath.Rest = FFireBreath::RestSeconds;
			if (Fire == FFireBreath::EState::Breathe)
			{
				if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
				{
					Audio->PlayFireBreath(FireMouth());
				}
			}
		}
	}
}

void AEnemyCreature::TickNetCopy(float DeltaSeconds)
{
	auto Run = [DeltaSeconds](float& Timer, float Rate = 1.f) { Timer = FMath::Max(0.f, Timer - DeltaSeconds * Rate); };
	Run(Brain.Timer);
	Run(ArcherBrain.Timer);
	Run(FlyerBrain.Timer);
	// (Lifting a rock takes longer than lifting the club.)
	Run(GiantBrain.Timer, NetShow.Stone && GiantBrain.State == FGiantBrain::EState::Windup ? GiantBrain.WindupTime / FGiantStoneThrow::LiftTime : 1.f);
	if (bBossPouncing)
	{
		BossAirTime += DeltaSeconds;
		const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector Loc = GetActorLocation();
		FHitResult Floor;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BossLeapFloorCopy), false, this);
		const float Drop = GetWorld()->LineTraceSingleByObjectType(Floor, Loc, Loc - FVector(0, 0, Half + 1500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
			? FMath::Max(0.f, Floor.Distance - Half) : 0.f;
		BossAir = FMath::Max(BossAir, CastleSurvivalRules::BossBrute::LeapProgress(BossAirTime, GetVelocity().Z, Drop));
	}
	else if (BossLanded >= 0.f && (BossLanded += DeltaSeconds) > FActionClip::LeapRecoverSeconds)
	{
		BossLanded = -1.f;
	}
	StoopAmount = FMath::FInterpTo(StoopAmount, bStooping ? 1.f : 0.f, DeltaSeconds, 5.f);
	if (JumpTime >= 0.f && (!JumpClip || (JumpTime += DeltaSeconds) > JumpClip->GetPlayLength()))
	{
		JumpTime = -1.f;
	}
	if (IsHoldingStone())
	{
		const float Lift = GiantBrain.State == FGiantBrain::EState::Windup ? GiantBrain.Progress() : 1.f;
		const FVector Low(65.f * BodyScale, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.75f);
		HeldStone->SetRelativeLocation(FMath::Lerp(Low, StoneHighPoint(), FMath::SmoothStep(0.f, 0.8f, Lift)));
	}
	if (bFireFlyer)
	{
		Run(FireBreath.Timer);
		Run(FireBreath.Rest);
		if (FireBreath.State != FFireBreath::EState::Ready)
		{
			SurpriseHold = FMath::Max(SurpriseHold, 0.15f); // the mouth wide open
		}
	}
	if (Kind == EEnemyKind::Flyer && DeltaSeconds > 1e-4f)
	{
		const float Yaw = GetActorRotation().Yaw;
		const float Rate = FRotator::NormalizeAxis(Yaw - PrevFlyerYaw) / DeltaSeconds;
		PrevFlyerYaw = Yaw;
		FlyerBankDeg = FMath::FInterpTo(FlyerBankDeg, FMath::Clamp(Rate * 0.32f, -26.f, 26.f), DeltaSeconds, 6.f);
	}
}
