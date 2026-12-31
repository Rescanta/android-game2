#include "Enemy/HandGrip.h"

#include "BoneContainer.h"
#include "BonePose.h"
#include "ReferenceSkeleton.h"

namespace HandGrip
{
	/** By the short name: Mixamo bones may keep their "mixamorig:" prefix. */
	static int32 Find(const FReferenceSkeleton& Ref, const FString& Short)
	{
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			const FString Name = Ref.GetBoneName(i).ToString();
			if (Name == Short || (Name.EndsWith(Short) && !FChar::IsAlnum(Name[Name.Len() - Short.Len() - 1])))
			{
				return i;
			}
		}
		return INDEX_NONE;
	}

	static FTransform Bind(const FReferenceSkeleton& Ref, int32 Bone)
	{
		FTransform T = FTransform::Identity;
		for (int32 i = Bone; i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			T = T * Ref.GetRefBonePose()[i];
		}
		return T;
	}

	static FTransform ToComponent(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform T = FTransform::Identity;
		for (FCompactPoseBoneIndex i = Bone; i.IsValid(); i = Pose.GetParentBoneIndex(i))
		{
			T = T * Pose[i];
		}
		return T;
	}

	static FQuat RefTurn(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FQuat Q = FQuat::Identity;
		for (FCompactPoseBoneIndex i = Bone; i.IsValid(); i = Pose.GetParentBoneIndex(i))
		{
			Q = Pose.GetRefPose(i).GetRotation() * Q;
		}
		return Q;
	}

	static FQuat Part(const FQuat& Q, float Alpha)
	{
		return FQuat::Slerp(FQuat::Identity, Q, Alpha).GetNormalized();
	}

	/** A hand frame: X = Along (knuckles), Z = Thumb. */
	static FQuat Frame(const FVector& Knuckles, const FVector& Thumb)
	{
		return FRotationMatrix::MakeFromZX(Thumb, Knuckles).ToQuat();
	}

	/** The bones of one arm in a pose. */
	struct FArm
	{
		FCompactPoseBoneIndex Arm, Fore, Hand;
		FArm(const FCompactPose& Pose, const FFist& F) : Arm(INDEX_NONE), Fore(INDEX_NONE), Hand(INDEX_NONE)
		{
			const FBoneContainer& B = Pose.GetBoneContainer();
			auto Compact = [&B](int32 Bone) { return Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : B.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone)); };
			Arm = Compact(F.Arm);
			Fore = Compact(F.ForeArm);
			Hand = Compact(F.Hand);
		}
		bool IsValid() const { return Arm.IsValid() && Fore.IsValid() && Hand.IsValid(); }
	};

	/** How far the collar bone may turn to help a hand reach its handle. */
	constexpr float MaxShrugDeg = 32.f;

	/** Want = the hand's wanted turn; the bend of the wrist is limited, half of the twist goes into the forearm. */
	static void SplitTurn(const FQuat& Natural, const FQuat& Want, const FVector& ForeDir, float MaxBendDeg, FQuat& OutHand, FQuat& OutForeTwist)
	{
		FQuat D = Want * Natural.Inverse();
		D.EnforceShortestArcWith(FQuat::Identity);
		FQuat Bend, Twist;
		D.ToSwingTwist(ForeDir, Bend, Twist);
		Bend.EnforceShortestArcWith(FQuat::Identity);
		Twist.EnforceShortestArcWith(FQuat::Identity);
		const float Angle = FMath::RadiansToDegrees(Bend.GetAngle());
		if (Angle > MaxBendDeg)
		{
			Bend = Part(Bend, MaxBendDeg / Angle);
		}
		OutHand = (Bend * Twist * Natural).GetNormalized();
		OutForeTwist = Part(Twist, 0.5f);
	}

	static void Mix(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& Local, float Weight)
	{
		Pose[Bone].SetRotation(FQuat::Slerp(Pose[Bone].GetRotation(), Local, Weight).GetNormalized());
	}

	/** The hand only: turned to HandTurn(its natural turn), the arm stays. */
	template <typename FTurn>
	static void TurnHand(FCompactPose& Pose, const FArm& A, float Weight, float MaxBendDeg, FTurn&& HandTurn)
	{
		const FTransform Fore = ToComponent(Pose, A.Fore);
		const FVector Dir = Fore.TransformVector(Pose[A.Hand].GetTranslation()).GetSafeNormal();
		const FQuat Natural = Fore.GetRotation() * Pose.GetRefPose(A.Hand).GetRotation();
		FQuat Hand, Twist;
		SplitTurn(Natural, HandTurn(Natural), Dir, MaxBendDeg, Hand, Twist);
		const FQuat Above = Fore.GetRotation() * Pose[A.Fore].GetRotation().Inverse(); // the forearm's parent
		const FQuat NewFore = Twist * Fore.GetRotation();
		Mix(Pose, A.Hand, NewFore.Inverse() * Hand, Weight);
		Mix(Pose, A.Fore, Above.Inverse() * NewFore, Weight);
	}

	/** The whole arm: the point GripInHand (hand bone's frame) goes to At, the hand is turned to HandTurn(natural). */
	template <typename FTurn>
	static void ReachArm(FCompactPose& Pose, const FArm& A, const FVector& GripInHand, const FVector& At, const FVector& Pole, float Weight, float MaxBendDeg, FTurn&& HandTurn)
	{
		const FCompactPoseBoneIndex Collar = Pose.GetParentBoneIndex(A.Arm);
		const FTransform Hand0 = ToComponent(Pose, A.Hand);
		const FVector GripScaled = GripInHand * Hand0.GetScale3D();
		FQuat Hand = Hand0.GetRotation(), Above = FQuat::Identity, ArmTurn = FQuat::Identity, ForeTurn = FQuat::Identity;
		// Twice: when the arm is too short, the shoulder comes forward (the collar bone turns) and it tries again.
		for (int32 Try = 0; Try < 2; ++Try)
		{
			const FTransform Arm = ToComponent(Pose, A.Arm);
			const FVector Shoulder = Arm.GetLocation();
			Above = Arm.GetRotation() * Pose[A.Arm].GetRotation().Inverse();
			const FQuat RefArm = Above * Pose.GetRefPose(A.Arm).GetRotation();
			const FVector ToElbow = RefArm.RotateVector(Pose[A.Fore].GetTranslation() * Arm.GetScale3D());
			const FVector ToWristLocal = Pose[A.Hand].GetTranslation() * (Arm.GetScale3D() * Pose[A.Fore].GetScale3D());
			// The wrist's place depends on the hand's turn and the other way round: a few damped rounds settle it, the last one
			// puts the arm where the hand, as it is turned now, has its grip exactly on the handle.
			constexpr int32 Rounds = 6;
			FVector Short = FVector::ZeroVector;
			for (int32 Round = 0; Round < Rounds; ++Round)
			{
				const FVector Wanted = At - Hand.RotateVector(GripScaled);
				FVector Wrist = Wanted;
				const FVector Elbow = FWeaponHold::SolveElbow(Shoulder, Wrist, ToElbow.Size(), ToWristLocal.Size(), Pole);
				Short = Wanted - Wrist;
				ArmTurn = FQuat::FindBetweenVectors(ToElbow, Elbow - Shoulder) * RefArm;
				const FQuat RefFore = ArmTurn * Pose.GetRefPose(A.Fore).GetRotation();
				ForeTurn = FQuat::FindBetweenVectors(RefFore.RotateVector(ToWristLocal), Wrist - Elbow) * RefFore;
				const FQuat Natural = ForeTurn * Pose.GetRefPose(A.Hand).GetRotation();
				FQuat Twist, Next;
				SplitTurn(Natural, HandTurn(Natural), (Wrist - Elbow).GetSafeNormal(), MaxBendDeg, Next, Twist);
				ForeTurn = Twist * ForeTurn;
				if (Round < Rounds - 1)
				{
					Hand = Round == 0 ? Next : FQuat::Slerp(Hand, Next, 0.6f).GetNormalized();
				}
			}
			const FVector Out = Shoulder - ToComponent(Pose, Collar).GetLocation();
			if (Try > 0 || !Collar.IsValid() || Short.Size() < 0.01f * ToElbow.Size() || Out.IsNearlyZero())
			{
				break;
			}
			FVector Side = Short - Out * (FVector::DotProduct(Short, Out) / Out.SizeSquared());
			const float Missing = Short.Size() * Short.Size() / FMath::Max(Side.Size(), 0.3f * Short.Size()); // (moving sideways only)
			const float Turn = FMath::Min(Missing / Out.Size(), FMath::DegreesToRadians(MaxShrugDeg));
			const FQuat Shrug(FVector::CrossProduct(Out, Side).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Turn);
			const FQuat CollarTurn = ToComponent(Pose, Collar).GetRotation();
			const FQuat CollarAbove = CollarTurn * Pose[Collar].GetRotation().Inverse();
			Mix(Pose, Collar, CollarAbove.Inverse() * Shrug * CollarTurn, Weight);
		}
		Mix(Pose, A.Arm, Above.Inverse() * ArmTurn, Weight);
		Mix(Pose, A.Fore, ArmTurn.Inverse() * ForeTurn, Weight);
		Mix(Pose, A.Hand, ForeTurn.Inverse() * Hand, Weight);
	}

	static void CloseFist(FCompactPose& Pose, const FFist& Fist, float Weight, float CantDeg = 0.f)
	{
		if (Weight <= 0.f)
		{
			return;
		}
		const FBoneContainer& B = Pose.GetBoneContainer();
		for (const FFist::FFinger& F : Fist.Fingers)
		{
			const FCompactPoseBoneIndex I = B.MakeCompactPoseIndex(FMeshPoseBoneIndex(F.Bone));
			if (I.IsValid())
			{
				const float Askew = Fist.CantDeg > 0.f ? FMath::Clamp(CantDeg / Fist.CantDeg, 0.f, 1.f) : 0.f;
				Mix(Pose, I, Askew > 0.f ? FQuat::Slerp(F.Closed, F.Askew, Askew) : F.Closed, Weight);
			}
		}
	}
}

float FFist::JointBendDeg(float Tangent, float HandleRadius)
{
	return FMath::RadiansToDegrees(2.f * FMath::Atan2(FMath::Max(Tangent, 0.f), FMath::Max(HandleRadius, UE_SMALL_NUMBER)));
}

float FFist::FirstBendDeg(float Ahead, float Below, float HandleRadius, float& OutTangent)
{
	// The finger bone is a line through the joint that touches the circle on its far side.
	const float D = FMath::Sqrt(Ahead * Ahead + Below * Below);
	OutTangent = FMath::Sqrt(FMath::Max(D * D - HandleRadius * HandleRadius, 0.f));
	return FMath::RadiansToDegrees(FMath::Atan2(Below, Ahead) - FMath::Asin(FMath::Clamp(HandleRadius / FMath::Max(D, UE_SMALL_NUMBER), 0.f, 1.f)));
}

FFist FFist::Measure(const FReferenceSkeleton& Ref, bool bLeft, float Radius, float FingerScale, float CantDeg)
{
	FFist F;
	F.bLeft = bLeft;
	F.CantDeg = CantDeg;
	const FString Side = bLeft ? TEXT("Left") : TEXT("Right");
	F.Arm = HandGrip::Find(Ref, Side + TEXT("Arm"));
	F.ForeArm = HandGrip::Find(Ref, Side + TEXT("ForeArm"));
	F.Hand = HandGrip::Find(Ref, Side + TEXT("Hand"));
	if (F.Arm == INDEX_NONE || F.ForeArm == INDEX_NONE || F.Hand == INDEX_NONE)
	{
		F.Hand = INDEX_NONE;
		return F;
	}
	const FTransform HandCS = HandGrip::Bind(Ref, F.Hand);
	auto Bone = [&](const TCHAR* Finger, int32 Joint) { return HandGrip::Find(Ref, FString::Printf(TEXT("%sHand%s%d"), *Side, Finger, Joint)); };
	auto Pos = [&](int32 Index) { return HandCS.InverseTransformPosition(HandGrip::Bind(Ref, Index).GetLocation()); };
	const int32 Middle = Bone(TEXT("Middle"), 1);
	if (Middle == INDEX_NONE)
	{
		return F;
	}
	const FVector Knuckle = Pos(Middle);
	F.PalmLen = Knuckle.Size();
	F.Along = Knuckle.GetSafeNormal();
	// To the thumb's side: along the row of knuckles, else to the thumb itself.
	const int32 Index = Bone(TEXT("Index"), 1);
	int32 Outer = Bone(TEXT("Pinky"), 1);
	Outer = Outer != INDEX_NONE ? Outer : Bone(TEXT("Ring"), 1);
	const int32 ThumbBase = Bone(TEXT("Thumb"), 1);
	FVector ToThumb = Index != INDEX_NONE && Outer != INDEX_NONE ? Pos(Index) - Pos(Outer) : ThumbBase != INDEX_NONE ? Pos(ThumbBase) : FVector::UpVector;
	ToThumb -= F.Along * FVector::DotProduct(ToThumb, F.Along);
	F.Thumb = ToThumb.GetSafeNormal();
	F.Palm = FVector::CrossProduct(F.Along, F.Thumb) * (bLeft ? -1.f : 1.f);

	const float R = Radius / FMath::Max(HandCS.GetScale3D().X, UE_SMALL_NUMBER);
	const float PalmHalf = 0.17f * F.PalmLen, FingerHalf = 0.10f * F.PalmLen * FingerScale;
	const int32 Middle2 = Bone(TEXT("Middle"), 2);
	const float First = (Middle2 != INDEX_NONE ? (Pos(Middle2) - Knuckle).Size() : 0.4f * F.PalmLen) * FingerScale;
	// The handle lies in the palm just before the knuckles.
	const float Before = FMath::Min(0.5f * First, 0.3f * F.PalmLen);
	F.Grip = F.Along * (F.PalmLen - Before) + F.Palm * (R + PalmHalf);

	const FVector CurlAxis = FVector::CrossProduct(F.Along, F.Palm); // + turns Along towards Palm
	const float Reach = R + FingerHalf;
	/** Closes everything round a handle lying this much askew: Take(bone, its local turn). */
	auto Close = [&](float Cant, TFunctionRef<void(int32, const FQuat&)> Take)
	{
		/** The handle's axis where it passes under a point of the hand. */
		const float Lean = FMath::Tan(FMath::DegreesToRadians(Cant));
		auto Axis = [&](const FVector& P)
		{
			const float Side = FVector::DotProduct(P - F.Grip, F.Thumb);
			return F.Grip + F.Thumb * Side + F.Along * (Side * Lean);
		};
		float IndexSide = 0.f;
		for (const TCHAR* Finger : { TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Pinky") })
		{
			float Curl = 0.f, Tangent = 0.f, Length = 0.f;
			FVector LastDir = F.Along;
			FQuat AboveClosed = FQuat::Identity; // of the joint above, in the hand's frame
			for (int32 J = 1; J <= 3; ++J)
			{
				const int32 B = Bone(Finger, J);
				if (B == INDEX_NONE)
				{
					break;
				}
				const int32 Next = Bone(Finger, J + 1);
				const FVector Here = Pos(B);
				const FQuat Turn = HandCS.GetRotation().Inverse() * HandGrip::Bind(Ref, B).GetRotation();
				float Bend = 0.f;
				if (J == 1)
				{
					const int32 Parent = Ref.GetParentIndex(B);
					AboveClosed = HandCS.GetRotation().Inverse() * HandGrip::Bind(Ref, Parent).GetRotation();
					const FVector To = Axis(Here) - Here;
					Bend = FMath::Clamp(FirstBendDeg(FVector::DotProduct(To, F.Along), FVector::DotProduct(To, F.Palm), Reach, Tangent), 5.f, 85.f);
					IndexSide = IndexSide == 0.f ? FVector::DotProduct(Here - F.Grip, F.Thumb) : IndexSide;
				}
				else
				{
					Tangent = FMath::Max(Length - Tangent, 0.25f * Length);
					Bend = FMath::Clamp(JointBendDeg(Tangent, Reach), 20.f, 95.f);
				}
				Curl = FMath::Min(Curl + Bend, 255.f);
				const FVector Dir = Next != INDEX_NONE ? (Pos(Next) - Here).GetSafeNormal() : LastDir;
				Length = (Next != INDEX_NONE ? (Pos(Next) - Here).Size() : 0.f) * FingerScale;
				LastDir = Dir;
				// Straightened to point along the hand, then curled round the handle.
				const FQuat Closed = FQuat(CurlAxis, FMath::DegreesToRadians(Curl)) * FQuat::FindBetweenNormals(Dir, F.Along) * Turn;
				Take(B, (AboveClosed.Inverse() * Closed).GetNormalized());
				AboveClosed = Closed;
			}
		}
		// The thumb comes round the other side, over the handle, and lies on the fingers.
		const FVector Under = Axis(F.Grip + F.Thumb * IndexSide * 1.15f);
		const FVector Goals[3] = { Under - F.Along * Reach * 1.05f + F.Palm * Reach * 0.35f, Under - F.Along * Reach * 0.1f + F.Palm * Reach * 1.15f, Under + F.Along * Reach * 1.3f + F.Palm * Reach * 0.9f };
		FQuat AboveClosed = FQuat::Identity;
		FVector Here = FVector::ZeroVector, LastDir = F.Along;
		for (int32 J = 1; J <= 3; ++J)
		{
			const int32 B = Bone(TEXT("Thumb"), J);
			if (B == INDEX_NONE)
			{
				break;
			}
			if (J == 1)
			{
				AboveClosed = HandCS.GetRotation().Inverse() * HandGrip::Bind(Ref, Ref.GetParentIndex(B)).GetRotation();
				Here = Pos(B);
			}
			const int32 Next = Bone(TEXT("Thumb"), J + 1);
			const FVector Bone0 = Next != INDEX_NONE ? Pos(Next) - Pos(B) : LastDir;
			LastDir = Bone0;
			const FVector To = (Goals[J - 1] - Here).GetSafeNormal(UE_SMALL_NUMBER, F.Along);
			const FQuat Closed = FQuat::FindBetweenNormals(Bone0.GetSafeNormal(), To) * HandCS.GetRotation().Inverse() * HandGrip::Bind(Ref, B).GetRotation();
			Take(B, (AboveClosed.Inverse() * Closed).GetNormalized());
			AboveClosed = Closed;
			Here += To * (Next != INDEX_NONE ? Bone0.Size() * FingerScale : 0.f);
		}
	};
	Close(0.f, [&F](int32 B, const FQuat& Local) { F.Fingers.Add({ B, Local, Local }); });
	if (CantDeg != 0.f)
	{
		int32 i = 0;
		Close(CantDeg, [&F, &i](int32, const FQuat& Local) { F.Fingers[i++].Askew = Local; });
	}
	return F;
}

TSharedPtr<const FWeaponGrip> FWeaponGrip::Make(const FReferenceSkeleton& Ref, bool bLeft, const FHandle& Handle, float WeaponScale, float ModelScale, float FingerScale, float CantDeg)
{
	const float Units = WeaponScale / FMath::Max(ModelScale, UE_SMALL_NUMBER); // weapon cm -> component units
	TSharedPtr<FWeaponGrip> G = MakeShared<FWeaponGrip>();
	G->Handle = Handle;
	G->Fist = FFist::Measure(Ref, bLeft, Handle.Radius * Units, FingerScale, CantDeg);
	if (!G->Fist.IsValid())
	{
		return nullptr;
	}
	const float Scale = Units / FMath::Max(HandGrip::Bind(Ref, G->Fist.Hand).GetScale3D().X, UE_SMALL_NUMBER);
	const FQuat Turn = HandGrip::Frame(G->Fist.Along, G->Fist.Thumb) * HandGrip::Frame(Handle.Knuckles, Handle.Thumb).Inverse();
	G->WeaponInHand = FTransform(Turn, G->Fist.Grip - Turn.RotateVector(Handle.At * Scale), FVector(Scale));
	return G;
}

FTransform FWeaponGrip::Canted(float CantDeg) const
{
	if (CantDeg == 0.f)
	{
		return WeaponInHand;
	}
	const FQuat Turn = FQuat(FVector::CrossProduct(Fist.Thumb, Fist.Along), FMath::DegreesToRadians(CantDeg)) * WeaponInHand.GetRotation();
	return FTransform(Turn, Fist.Grip - Turn.RotateVector(Handle.At * WeaponInHand.GetScale3D()), WeaponInHand.GetScale3D());
}

FVector FWeaponHold::SolveElbow(const FVector& Shoulder, FVector& Wrist, float UpperLen, float ForeLen, const FVector& Pole)
{
	const FVector To = Wrist - Shoulder;
	const FVector Dir = To.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(UpperLen - ForeLen) * 1.02f + UE_SMALL_NUMBER, (UpperLen + ForeLen) * 0.995f);
	Wrist = Shoulder + Dir * D;
	const float Along = (UpperLen * UpperLen - ForeLen * ForeLen + D * D) / (2.f * D);
	const float Out = FMath::Sqrt(FMath::Max(UpperLen * UpperLen - Along * Along, 0.f));
	FVector Side = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
	if (Side.IsNearlyZero())
	{
		Side = FVector::CrossProduct(Dir, FVector::RightVector).GetSafeNormal();
	}
	return Shoulder + Dir * Along + Side * Out;
}

void FWeaponHold::Apply(FCompactPose& Pose) const
{
	using namespace HandGrip;
	if (!IsActive())
	{
		return;
	}
	const FWeaponGrip& G = *Main;
	const FArm A(Pose, G.Fist);
	if (!A.IsValid())
	{
		return;
	}
	const FWeaponGrip* G2 = Other.IsValid() && Other->Fist.IsValid() ? Other.Get() : nullptr;
	FQuat Weapon = ActorToMesh * Aim;
	FQuat Body = FQuat::Identity;
	if (Follow > 0.f)
	{
		// How the chest (the bone above the collar bone) is turned from its upright bind pose.
		const FCompactPoseBoneIndex Chest = Pose.GetParentBoneIndex(Pose.GetParentBoneIndex(A.Arm));
		if (Chest.IsValid())
		{
			FQuat Lean = ToComponent(Pose, Chest).GetRotation() * RefTurn(Pose, Chest).Inverse();
			Lean.EnforceShortestArcWith(FQuat::Identity);
			Body = Part(Lean, Follow);
			Weapon = Body * Weapon;
		}
	}
	auto Wish = [](const FWeaponGrip& Grip, const FQuat& WeaponInHand, const FQuat& WeaponTurn, bool bRoll)
	{
		return [&Grip, WeaponInHand, WeaponTurn, bRoll](const FQuat& Natural)
		{
			const FVector Shaft = Grip.Handle.Thumb.GetSafeNormal();
			return bRoll ? FQuat::FindBetweenNormals(Natural.RotateVector(WeaponInHand.RotateVector(Shaft)), WeaponTurn.RotateVector(Shaft)) * Natural
				: WeaponTurn * WeaponInHand.Inverse();
		};
	};
	if (FMath::Max(Reach, Turn) < 1.f)
	{
		// The clip's own hand: the clips twist it only at the wrist, which pinches the skin there; half of that goes into the forearm.
		const FQuat Kept = ToComponent(Pose, A.Hand).GetRotation();
		TurnHand(Pose, A, 1.f, 180.f, [Kept](const FQuat&) { return Kept; });
	}
	const FTransform InHand = G.Canted(CantDeg);
	const auto MainWish = Wish(G, InHand.GetRotation(), Weapon, bFreeRoll);
	auto Pole = [this](const FVector& Dir, bool bLeft) { return ActorToMesh.RotateVector(FVector(Dir.X, bLeft ? -Dir.Y : Dir.Y, Dir.Z)); };
	if (Reach > 0.f)
	{
		const FVector At = ToComponent(Pose, A.Arm).GetLocation() + Body.RotateVector(ActorToMesh.RotateVector(Offset)) / ModelScale;
		ReachArm(Pose, A, InHand.GetLocation(), At, Pole(MainElbow, G.Fist.bLeft), Reach, MaxBendDeg, MainWish);
	}
	else if (LevelWithOther > 0.f && G2)
	{
		const FArm O(Pose, G2->Fist);
		FVector At = (InHand * ToComponent(Pose, A.Hand)).GetLocation();
		if (O.IsValid())
		{
			At.Z = FMath::Lerp(At.Z, ToComponent(Pose, O.Hand).TransformPosition(G2->Fist.Grip).Z, LevelWithOther);
		}
		ReachArm(Pose, A, InHand.GetLocation(), At, Pole(MainElbow, G.Fist.bLeft), Turn, MaxBendDeg, MainWish);
	}
	else if (Turn > 0.f)
	{
		TurnHand(Pose, A, Turn, MaxBendDeg, MainWish);
		if (Rebend > 0.f)
		{
			ReachArm(Pose, A, InHand.GetLocation(), (InHand * ToComponent(Pose, A.Hand)).GetLocation(), Pole(MainElbow, G.Fist.bLeft), Rebend, MaxBendDeg, MainWish);
		}
	}
	CloseFist(Pose, G.Fist, MainFist, CantDeg);
	if (!G2)
	{
		return;
	}
	const FArm O(Pose, G2->Fist);
	if (OtherReach > 0.f && O.IsValid())
	{
		const FTransform Held = InHand * ToComponent(Pose, A.Hand); // where the weapon really is now
		const FTransform Hand = ToComponent(Pose, O.Hand);
		const float Slide = FMath::Clamp(static_cast<float>(FVector::DotProduct(Held.InverseTransformPosition(Hand.TransformPosition(G2->Fist.Grip)) - G2->Handle.At, SlideAxis)), SlideMin, SlideMax);
		const FVector At = Held.TransformPosition(G2->Handle.At + SlideAxis * Slide);
		const FQuat Kept = Hand.GetRotation();
		if (bOtherKeepsTurn)
		{
			ReachArm(Pose, O, G2->Fist.Grip, At, Pole(OtherElbow, G2->Fist.bLeft), OtherReach, 180.f, [Kept](const FQuat&) { return Kept; });
		}
		else
		{
			ReachArm(Pose, O, G2->Fist.Grip, At, Pole(OtherElbow, G2->Fist.bLeft), OtherReach, MaxBendDeg, Wish(*G2, G2->WeaponInHand.GetRotation(), Held.GetRotation(), bOtherFreeRoll));
		}
	}
	CloseFist(Pose, G2->Fist, OtherFist);
}
