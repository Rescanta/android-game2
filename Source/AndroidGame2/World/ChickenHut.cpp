#include "World/ChickenHut.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Player/FPSCharacter.h"
#include "World/HutArchers.h"
#include "World/LakeWorld.h"

AChickenHut::AChickenHut()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // StartWalking
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable); // it will walk one day
}

void AChickenHut::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Built as it spawns (like ALakeWorld), so it collides before anyone walks into it.
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		Build();
	}
}

UStaticMeshComponent* AChickenHut::AddPart(USceneComponent* Parent, const TCHAR* MeshName, const FVector& LocalM, bool bCollide)
{
	const FString Path = FString::Printf(TEXT("/Game/Hut/Meshes/%s.%s"), MeshName, MeshName);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	C->SetRelativeLocation(LocalM * 100.f);
	// The meshes don't collide themselves: invisible boxes / capsules do (Build), cheap and the same everywhere.
	C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	// Real sun shadows (the sun only casts them from "cinematic" objects): the roof shades the room.
	C->SetCastShadow(true);
	C->bCastCinematicShadow = true;
	C->RegisterComponent();
	return C;
}

void AChickenHut::AddBone(USceneComponent* Joint, const FVector& ToNextM, float RadiusM)
{
	UCapsuleComponent* C = NewObject<UCapsuleComponent>(this);
	C->SetupAttachment(Joint);
	const float Len = ToNextM.Size() * 100.f;
	C->InitCapsuleSize(RadiusM * 100.f, Len * 0.5f + RadiusM * 100.f);
	C->SetRelativeLocation(ToNextM * 50.f);
	C->SetRelativeRotation(FRotationMatrix::MakeFromZ(ToNextM.GetSafeNormal()).Rotator());
	C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	C->RegisterComponent();
}

void AChickenHut::LeaveOnGround(USceneComponent* C)
{
	const FTransform World = C->GetComponentTransform();
	C->SetMobility(EComponentMobility::Movable); // a Static one refuses to be placed
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	// Absolute: the relative transform IS the world one. Written directly: SetRelative/WorldLocation would measure
	// the move from the (already right) world transform, find nothing to do and leave the relative one at the hip.
	C->SetRelativeLocation_Direct(World.GetLocation());
	C->SetRelativeRotation_Direct(World.Rotator());
	C->UpdateComponentToWorld();
}

void AChickenHut::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	using namespace ChickenHutRules;
	Body = AddPart(RootComponent, TEXT("SM_Hut_Body"), FVector(0.f, 0.f, HipHeight), false);
	if (!Body)
	{
		UE_LOG(LogTemp, Warning, TEXT("ChickenHut: no /Game/Hut meshes (tools/build-hut.sh)"));
		return;
	}
	// Steps to the hut removed (no stair mesh or stair collision).
	// Legs: hip -> knee -> ankle joints (scene components), one mesh hung on each, so a walk only turns the joints.
	Joints.Reset();
	for (const float Side : { -1.f, 1.f })
	{
		USceneComponent* Hip = NewObject<USceneComponent>(this);
		Hip->SetupAttachment(RootComponent);
		Hip->SetRelativeLocation(FVector(Side * HipX, HipY, HipHeight) * 100.f);
		Hip->RegisterComponent();
		USceneComponent* Knee = NewObject<USceneComponent>(this);
		Knee->SetupAttachment(Hip);
		Knee->SetRelativeLocation(HipToKnee() * 100.f);
		Knee->RegisterComponent();
		USceneComponent* Ankle = NewObject<USceneComponent>(this);
		Ankle->SetupAttachment(Knee);
		Ankle->SetRelativeLocation(KneeToAnkle() * 100.f);
		Ankle->RegisterComponent();
		AddPart(Hip, TEXT("SM_Hut_Thigh"), FVector::ZeroVector, false);
		AddPart(Knee, TEXT("SM_Hut_Shin"), FVector::ZeroVector, false);
		AddPart(Ankle, TEXT("SM_Hut_Foot"), FVector::ZeroVector, false);
		Joints.Append({ Hip, Knee, Ankle });
		// Leg collision: a capsule along each bone, hung on its joint (it moves with the leg).
		AddBone(Hip, HipToKnee(), ThighRadius);
		AddBone(Knee, KneeToAnkle(), ShinRadius);
	}
	for (const FHutBox& Box : CollisionBoxes())
	{
		if (Box.bStair)
		{
			continue; // steps removed from the Lake map
		}
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(RootComponent);
		B->SetBoxExtent(Box.Half * 100.f);
		B->SetRelativeLocation(Box.Centre * 100.f);
		B->SetRelativeRotation(FRotator(Box.PitchDeg, 0.f, 0.f));
		B->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		B->SetCanEverAffectNavigation(false);
		B->RegisterComponent();
		if (Box.bStair)
		{
			StairParts.Add(B);
		}
	}
	// A warm glow inside (no shadows: cheap on the phone), like the lit windows.
	InsideLight = NewObject<UPointLightComponent>(this);
	InsideLight->SetupAttachment(RootComponent);
	InsideLight->SetRelativeLocation(FVector(0.3f, 0.f, FloorHeight + 2.4f) * 100.f);
	InsideLight->SetMobility(EComponentMobility::Movable);
	InsideLight->SetIntensityUnits(ELightUnits::Candelas);
	InsideLight->SetIntensity(12.f);
	InsideLight->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
	InsideLight->SetAttenuationRadius(650.f);
	InsideLight->SetCastShadows(false);
	InsideLight->RegisterComponent();
}

// ------------------------------------------------------------------ walking

void AChickenHut::StartWalking(ALakeWorld* InLake)
{
	if (!InLake || !Body)
	{
		return;
	}
	Lake = InLake;
	// The stair stays on the ground where it was built (done now that the spawn transform is final).
	for (USceneComponent* C : StairParts)
	{
		LeaveOnGround(C);
	}
	StairParts.Reset();
	bHunting = false;
	Route = ChickenHutWalk::FHutRoute::Make(InLake->GetTerrain());
	Gait.Reset(Route.GetPos(), Route.GetYaw(), [this](const FVector2D& P) { return GroundAt(P); });
	bWalking = true;
	SetActorTickEnabled(true);
}

float AChickenHut::GroundAt(const FVector2D& LakeXY) const
{
	const ALakeWorld* L = Lake.Get();
	return L ? L->GetGroundZ(FVector2D(L->GetActorLocation()) + LakeXY * 100.f) / 100.f : GetActorLocation().Z / 100.f;
}

void AChickenHut::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Step(FMath::Min(DeltaSeconds, 0.1f));
}

void AChickenHut::FastForwardTo(float Seconds)
{
	for (int32 Guard = 0; bWalking && !bHunting && Route.GetTime() < Seconds - 0.25f / 30.f && Guard < 100000; ++Guard)
	{
		Step(1.f / 30.f);
	}
}

void AChickenHut::ShowAt(float Seconds)
{
	if (!Lake.IsValid())
	{
		return;
	}
	// Later than now: just walk on (frame by frame for a video); earlier: from the start again.
	// (Half a step of slack: the 1/30 s steps never land exactly on a frame's time in float.)
	if (bHunting || Seconds < Route.GetTime() - 0.5f / 30.f)
	{
		bHunting = false;
		Route = ChickenHutWalk::FHutRoute::Make(Lake->GetTerrain());
		Gait.Reset(Route.GetPos(), Route.GetYaw(), [this](const FVector2D& P) { return GroundAt(P); });
		Step(1e-4f);
	}
	FastForwardTo(Seconds);
	SetActorTickEnabled(false);
}

void AChickenHut::Step(float Dt)
{
	const ALakeWorld* L = Lake.Get();
	if (!bWalking || !L || Dt <= 0.f)
	{
		return;
	}
	if (bHunting)
	{
		StepHunt(Dt);
		return;
	}
	Route.Advance(Dt);
	Gait.Update(Dt, Route.GetPos(), Route.GetYaw(), [this](const FVector2D& P) { return GroundAt(P); });
	const FVector2D XY = FVector2D(L->GetActorLocation()) + Route.GetPos() * 100.f;
	// Moved (not teleported): whoever stands on the floor or the porch is carried along.
	SetActorLocationAndRotation(FVector(XY.X, XY.Y, Gait.BodyZ() * 100.f), FRotator(0.f, Route.GetYaw(), 0.f));
	PoseLegs();
}

void AChickenHut::SetHunting(bool bHunt)
{
	ALakeWorld* L = Lake.Get();
	if (!L || !Body || (!bHunt && !bHunting && bWalking))
	{
		return;
	}
	StartWalking(L); // from its usual place
	if (!bHunt)
	{
		Step(1e-4f);
		return;
	}
	bHunting = true;
	const FVector2D Origin(L->GetActorLocation());
	TArray<FVector2D> Trees;
	for (const ALakeWorld::FFellableTree& T : L->GetFellableTrees())
	{
		Trees.Add((FVector2D(T.TrunkT.GetLocation()) - Origin) / 100.f);
	}
	Hunt.Start(L->GetTerrain(), Trees, Route.GetPos(), Route.GetYaw());
	StepHunt(1e-4f);
}

int32 AChickenHut::PostsSeeing(const AFPSCharacter* Player, const FVector2D& Pos, float YawDeg, bool bNow) const
{
	const ALakeWorld* L = Lake.Get();
	if (!L || !Player)
	{
		return 0;
	}
	const FTransform At = bNow ? GetActorTransform()
		: FTransform(FRotator(0.f, YawDeg, 0.f), FVector(FVector2D(L->GetActorLocation()) + Pos * 100.f, GroundAt(Pos) * 100.f));
	// Only solid things that stay where they are: no other creature that happens to be in between.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HutSight), false, Player);
	if (!bNow)
	{
		Params.AddIgnoredActor(this);
	}
	if (UPrimitiveComponent* Boundary = L->GetBoundary())
	{
		Params.AddIgnoredComponent(Boundary);
	}
	int32 See = 0;
	for (int32 Post = 0; Post < HutArcherRules::Posts; ++Post)
	{
		// An archer's eyes (AEnemyCreature: 90 cm to the middle of the body, 75 cm more to the eyes).
		const FVector Eyes = At.TransformPosition(FVector(HutArcherRules::Spot(Post), ChickenHutRules::FloorHeight + 1.67f) * 100.f);
		FHitResult Hit;
		See += GetWorld()->LineTraceSingleByObjectType(Hit, Eyes, Player->GetPawnViewLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Params) ? 0 : 1;
	}
	return See;
}

void AChickenHut::StepHunt(float Dt)
{
	ALakeWorld* L = Lake.Get();
	const AFPSCharacter* Player = nullptr;
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It && !Player; ++It)
	{
		Player = *It;
	}
	const FVector2D Origin(L->GetActorLocation());
	const FVector2D Before = Hunt.GetPos();
	if (Player)
	{
		Hunt.Advance(Dt, (FVector2D(Player->GetActorLocation()) - Origin) / 100.f, !Player->IsDead(),
			[this, Player](const FVector2D& P, float Yaw, bool bNow) { return PostsSeeing(Player, P, Yaw, bNow); });
	}
	const FVector2D Pos = Hunt.GetPos();
	if (!Pos.Equals(Before, 1e-4f))
	{
		// Trees it couldn't get round are pushed over, the way it is going.
		const FVector Dir = FVector(Pos - Before, 0.f).GetSafeNormal();
		const TArray<ALakeWorld::FFellableTree>& Trees = L->GetFellableTrees();
		for (int32 I = 0; I < Trees.Num(); ++I)
		{
			if (!Trees[I].bFelled && FVector2D::Distance((FVector2D(Trees[I].TrunkT.GetLocation()) - Origin) / 100.f, Pos) < ChickenHutWalk::FHutHunt::TreeReach)
			{
				L->FellTree(I, Dir);
			}
		}
	}
	// The same gait as ever, only quicker.
	Gait.Update(Dt * ChickenHutWalk::FHutHunt::Pace, Pos, Hunt.GetYaw(), [this](const FVector2D& P) { return GroundAt(P); });
	SetActorLocationAndRotation(FVector(Origin + Pos * 100.f, Gait.BodyZ() * 100.f), FRotator(0.f, Hunt.GetYaw(), 0.f));
	PoseLegs();
}

void AChickenHut::PoseLegs()
{
	using namespace ChickenHutRules;
	if (Joints.Num() < 6)
	{
		return;
	}
	const ALakeWorld* L = Lake.Get();
	const FTransform Root = GetActorTransform();
	const FVector LakeOrigin = L ? FVector(L->GetActorLocation().X, L->GetActorLocation().Y, 0.f) : FVector::ZeroVector;
	float Roll = 0.f;
	for (int32 I = 0; I < 2; ++I)
	{
		const ChickenHutWalk::FHutGait::FFoot& F = Gait.Foot(I);
		const FVector Hip(I == 0 ? -HipX : HipX, HipY, HipHeight);
		// The ankle sits AnkleHeight over the toes.
		const FVector FootWorld = LakeOrigin + FVector(F.Pos.X, F.Pos.Y, F.Pos.Z + AnkleHeight) * 100.f;
		const FVector AnkleLocal = Root.InverseTransformPosition(FootWorld) / 100.f;
		const ChickenHutWalk::FLegPose Pose = ChickenHutWalk::SolveLeg(AnkleLocal - Hip);
		Joints[I * 3]->SetRelativeRotation(Pose.Hip);
		Joints[I * 3 + 1]->SetRelativeRotation(Pose.Knee);
		// Foot: flat, turned the way it was put down, toes curled while in the air.
		const FQuat FootYaw(FVector::ZAxisVector, FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, F.Yaw)));
		const FQuat Curl(FVector::XAxisVector, -0.6f * F.Curl);
		Joints[I * 3 + 2]->SetRelativeRotation(Pose.Shin.Inverse() * FootYaw * Curl);
		// The cabin leans a little over the leg it stands on.
		Roll += (I == 0 ? 1.f : -1.f) * F.Curl;
	}
	if (Body)
	{
		// Sideways = about the hut's Y axis (its front is +Y).
		Body->SetRelativeRotation(FQuat(FVector::YAxisVector, FMath::DegreesToRadians(1.8f * Roll * Gait.Walking())));
	}
}

void AChickenHut::StopWalkingForever()
{
	bWalking = false;
	SetActorTickEnabled(false);
}

void AChickenHut::SetPresent(bool bPresent)
{
	if (bPresent == IsPresent())
	{
		return;
	}
	SetActorHiddenInGame(!bPresent);
	SetActorEnableCollision(bPresent);
	if (bPresent)
	{
		StartWalking(Lake.Get());
		Step(1e-4f); // back at its dock right away, even while the world is paused
	}
	else
	{
		SetActorTickEnabled(false);
	}
}

bool AChickenHut::IsInsideHut(const FVector& WorldLoc) const
{
	using namespace ChickenHutRules;
	const FVector LocalM = GetActorTransform().InverseTransformPosition(WorldLoc) / 100.f;
	return FMath::Abs(LocalM.X) <= WallHalfSpan + 1.f && LocalM.Y >= InsideY0 - 1.f && LocalM.Y <= StairY1 + 0.5f
		&& LocalM.Z >= FloorHeight - 1.5f && LocalM.Z <= WallTopZ + 3.5f;
}

FVector AChickenHut::GetInteriorHideSpot() const
{
	using namespace ChickenHutRules;
	return GetActorTransform().TransformPosition(FVector(0.f, (InsideY0 + InsideY1) * 0.5f, FloorHeight + 0.9f) * 100.f);
}
