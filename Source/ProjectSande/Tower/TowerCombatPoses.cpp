#include "TowerPieces.h"

#include "CombatArt/HeroRig.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimCurveTypes.h"
#include "Animation/AnimSequence.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "Misc/App.h"
#include "Misc/MemStack.h"

namespace TowerHeroArt
{
	// Sample the authored motion on the gameplay clock. The original AnimBP
	// keeps running. No montage, notify, animation timer or root motion is played.
	static bool SampleClip(UPoseableMeshComponent& Body, const UAnimSequence* Clip, float Alpha, float Weight)
	{
		const USkeleton* Skeleton = Body.GetSkinnedAsset()->GetSkeleton();
		if (!IsValid(Clip) || !Skeleton || !Clip->GetSkeleton() || Clip->GetPlayLength() <= 0.f ||
			!Skeleton->IsCompatibleForRuntime(Clip->GetSkeleton())) return false;
		if (Weight <= 0.f) return true;

		FMemMark Mark(FMemStack::Get());
		const FBoneContainer& Bones = Body.RequiredBones;
		FCompactPose Frame;
		Frame.SetBoneContainer(&Bones);
		FBlendedCurve Curves;
		Curves.InitFrom(Bones);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData Data(Frame, Curves, Attributes);
		Clip->GetAnimationPose(Data, FAnimExtractContext(double(Alpha) * Clip->GetPlayLength()));

		if (Clip->IsValidAdditive())
		{
			// The rifle reaction is a delta, never a standalone body pose.
			FCompactPose Base;
			Base.SetBoneContainer(&Bones);
			for (const FCompactPoseBoneIndex Id : Base.ForEachBoneIndex())
				Base[Id] = Body.BoneSpaceTransforms[Bones.MakeMeshPoseIndex(Id).GetInt()];
			FBlendedCurve BaseCurves;
			BaseCurves.InitFrom(Bones);
			UE::Anim::FStackAttributeContainer BaseAttributes;
			FAnimationPoseData BaseData(Base, BaseCurves, BaseAttributes);
			FAnimationRuntime::AccumulateAdditivePose(BaseData, Data, Weight, Clip->GetAdditiveAnimType());
			for (const FCompactPoseBoneIndex Id : Base.ForEachBoneIndex())
			{
				const int32 Bone = Bones.MakeMeshPoseIndex(Id).GetInt();
				if (Bone > 0) Body.BoneSpaceTransforms[Bone] = Base[Id];
			}
		}
		else
		{
			for (const FCompactPoseBoneIndex Id : Frame.ForEachBoneIndex())
			{
				const int32 Bone = Bones.MakeMeshPoseIndex(Id).GetInt();
				if (Bone > 0) Body.BoneSpaceTransforms[Bone].BlendWith(Frame[Id], Weight);
			}
		}
		return true;
	}
}

void UTowerPieces::ResetHeroPose()
{
	if (UPoseableMeshComponent* Body = ManualPose.Get())
	{
		Body->SetVisibility(false);
		Body->DestroyComponent();
	}
	if (USkeletalMeshComponent* Mesh = HeroMesh.Get())
	{
		Mesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(SavedMode);
		Mesh->SetVisibility(bMeshVisible);
	}
	ManualPose.Reset();
	HeroMesh.Reset();
	ActivePose = TowerMotion::EHeroPose::None;
}

void UTowerPieces::PoseHero(APawn* Pawn, TowerMotion::EHeroPose Pose, float Alpha, FVector ToAttacker)
{
	using namespace TowerMotion;
	ACharacter* Character = Cast<ACharacter>(Pawn);
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (Pose == EHeroPose::None || !FApp::CanEverRender() || !IsValid(Mesh) ||
		!Mesh->IsRegistered() || !Mesh->GetSkeletalMeshAsset())
	{
		ResetHeroPose();
		return;
	}

	// Reuse the display mesh across guard -> action -> reaction transitions.
	// Do not replace the animation instance, even when a full clip is available.
	UPoseableMeshComponent* Body = ManualPose.Get();
	if (Mesh != HeroMesh.Get() || !Body || Body->GetSkinnedAsset() != Mesh->GetSkinnedAsset())
	{
		ResetHeroPose();
		HeroMesh = Mesh;
		bMeshVisible = Mesh->GetVisibleFlag();
		SavedMode = uint8(Mesh->VisibilityBasedAnimTickOption);
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body = NewObject<UPoseableMeshComponent>(Pawn);
		Body->SetVisibility(false);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetCanEverAffectNavigation(false);
		Body->SetGenerateOverlapEvents(false);
		Body->SetupAttachment(Mesh);
		Body->bUseAttachParentBound = true;
		Body->SetSkinnedAssetAndUpdate(Mesh->GetSkeletalMeshAsset());
		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			Body->SetMaterial(Index, Mesh->GetMaterial(Index));
		Body->RegisterComponent();
		Body->SetComponentTickEnabled(false);
		ManualPose = Body;
	}

	// The view waits for parallel animation evaluation. A partial pose during
	// mesh replacement must never expose the bind pose or accumulate last frame.
	const auto Walk = Mesh->GetBoneSpaceTransformsView();
	if (!Body->IsRegistered() || !Body->RequiredBones.IsValid() || Walk.IsEmpty() ||
		Walk.Num() != Body->BoneSpaceTransforms.Num() || Walk.Num() != Body->GetNumComponentSpaceTransforms())
	{
		ResetHeroPose();
		return;
	}
	Body->BoneSpaceTransforms.Reset(Walk.Num());
	Body->BoneSpaceTransforms.Append(Walk.GetData(), Walk.Num());
	ActivePose = Pose;
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	const FVector Forward = Character->GetActorForwardVector();
	const FVector Right = Character->GetActorRightVector();
	const FVector Direction = ToAttacker.GetSafeNormal2D(UE_SMALL_NUMBER, Forward);
	const double Facing = FVector::DotProduct(Forward, Direction);
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Right, Direction), Facing));
	TowerHeroArt::FRig Rig{*Body, Forward, Right};
	switch (Pose)
	{
	case EHeroPose::Attack:
	{
		const float Time = Alpha * Recovery;
		const float Extend = FMath::SmoothStep(.15f, Contact, Time);
		const float Wind = FMath::SmoothStep(0.f, .15f, Time) * (1.f - Extend);
		const float Strike = Extend * (1.f - FMath::SmoothStep(.47f, Recovery, Time));
		const bool bClip = TowerHeroArt::SampleClip(*Body, AttackClip.Get(), Alpha, Wind + Strike);
		Rig.Punch(Wind, Strike, bClip);
		break;
	}
	case EHeroPose::Hit:
	case EHeroPose::Death:
	{
		const bool bDeath = Pose == EHeroPose::Death;
		const UAnimSequence* Clip = bDeath ? DeathClip.Get() : ImpactClip.Get();
		const float In = FMath::SmoothStep(0.f, .11f, Alpha);
		const float Out = bDeath ? 1.f : 1.f - FMath::SmoothStep(.62f, 1.f, Alpha);
		const bool bClip = Facing > .65 && TowerHeroArt::SampleClip(*Body, Clip, Alpha, In * Out);
		Rig.Reaction(Direction, Alpha, bDeath, bClip);
		break;
	}
	case EHeroPose::Shove:
		Rig.Shove(Alpha);
		break;
	case EHeroPose::Guard:
	{
		// Fade to a straight guard as an opponent crosses behind the player.
		const double Twist = FMath::Clamp(Yaw, -48., 48.) * FMath::SmoothStep(-1., -.3, Facing) * Alpha;
		Rig.Turn("spine_01", FVector::UpVector, Twist);
		const FRotator Aim(0., Twist, 0.);
		TowerHeroArt::FRig{*Body, Aim.RotateVector(Forward), Aim.RotateVector(Right)}.Guard(Alpha);
		break;
	}
	case EHeroPose::Throw:
	{
		const double Turn = Yaw * (1. - FMath::SmoothStep(.63f, 1.f, Alpha));
		const FRotator Aim(0., Turn, 0.);
		const double Upper = FMath::Clamp(Turn, -42., 42.);
		Rig.Turn("pelvis", FVector::UpVector, Turn - Upper);
		Rig.Turn("spine_01", FVector::UpVector, Upper);
		TowerHeroArt::FRig{*Body, Aim.RotateVector(Forward), Aim.RotateVector(Right)}.Throw(Alpha);
		break;
	}
	case EHeroPose::None:
		break;
	}

	Body->RefreshBoneTransforms();
	Mesh->SetVisibility(false);
	Body->SetVisibility(bMeshVisible);
}
