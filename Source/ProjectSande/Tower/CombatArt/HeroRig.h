#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"

// A frame-local overlay on the mannequin's current pose. Work in world axes so
// neither the mesh's import yaw nor the mirrored arm bind axes enter the poses.
namespace TowerHeroArt
{
	struct FRig
	{
		UPoseableMeshComponent& Mesh;
		const FVector Forward;
		const FVector Right;
		const FVector Up = FVector::UpVector;

		FTransform World(int32 Bone) const
		{
			FTransform Joint = Mesh.BoneSpaceTransforms[Bone];
			for (int32 Parent = Mesh.RequiredBones.GetParentBoneIndex(Bone); Parent != INDEX_NONE;
				Parent = Mesh.RequiredBones.GetParentBoneIndex(Parent))
			{
				Joint *= Mesh.BoneSpaceTransforms[Parent];
			}
			return Joint * Mesh.GetComponentTransform();
		}

		void Rotate(int32 Bone, const FQuat& WorldDelta)
		{
			const FQuat Frame = World(Bone).GetRotation();
			FTransform& Local = Mesh.BoneSpaceTransforms[Bone];
			Local.SetRotation((Local.GetRotation() * Frame.Inverse() * WorldDelta * Frame).GetNormalized());
		}

		void Turn(FName Bone, FVector Axis, double Degrees)
		{
			const int32 Id = Mesh.GetBoneIndex(Bone);
			if (Id != INDEX_NONE && !FMath::IsNearlyZero(Degrees))
				Rotate(Id, FQuat(Axis, FMath::DegreesToRadians(Degrees)));
		}

		void OffsetPelvis(FVector Delta)
		{
			const int32 Id = Mesh.GetBoneIndex("pelvis");
			if (Id == INDEX_NONE) return;
			const int32 Parent = Mesh.RequiredBones.GetParentBoneIndex(Id);
			const FTransform Frame = Parent == INDEX_NONE ? Mesh.GetComponentTransform() : World(Parent);
			Mesh.BoneSpaceTransforms[Id].AddToTranslation(Frame.InverseTransformVector(Delta));
		}

		void Aim(int32 Bone, int32 Child, FVector Target, double Weight)
		{
			if (Bone == INDEX_NONE || Child == INDEX_NONE || Weight <= 0.) return;
			const FVector From = (World(Child).GetLocation() - World(Bone).GetLocation()).GetSafeNormal();
			const FVector To = Target.GetSafeNormal();
			if (From.IsNearlyZero() || To.IsNearlyZero()) return;
			Rotate(Bone, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(From, To), Weight));
		}

		// Wrist targets are fractions of measured arm length from the shoulder.
		// Solve the elbow on the outward side of the reach, retaining bone lengths.
		void Arm(bool bRight, FVector Target, double Weight, double ElbowHeight = -.85, double Release = 0.)
		{
			if (Weight <= 0.) return;
			const int32 Shoulder = Mesh.GetBoneIndex(bRight ? "upperarm_r" : "upperarm_l");
			const int32 Elbow = Mesh.GetBoneIndex(bRight ? "lowerarm_r" : "lowerarm_l");
			const int32 Hand = Mesh.GetBoneIndex(bRight ? "hand_r" : "hand_l");
			if (Shoulder == INDEX_NONE || Elbow == INDEX_NONE || Hand == INDEX_NONE) return;
			const FVector A = World(Shoulder).GetLocation();
			const FVector B = World(Elbow).GetLocation();
			const FVector C = World(Hand).GetLocation();
			const double Upper = FVector::Distance(A, B), Lower = FVector::Distance(B, C);
			if (FMath::Min(Upper, Lower) < 1.) return;

			const FVector Out = bRight ? Right : -Right;
			FVector Reach = Forward * Target.X + Out * Target.Y + Up * Target.Z;
			if (Release > 0.)
			{
				// The flight starts at the pawn centre at Z=108. Keep the wrist
				// just clear of the waist as the existing projectile appears.
				FVector HandOff = Mesh.GetComponentLocation() + Forward * 13. + Out * 10.;
				HandOff.Z = 108.;
				Reach = FMath::Lerp(Reach, (HandOff - A) / (Upper + Lower), Release);
			}
			const FVector Line = Reach.GetSafeNormal();
			if (Line.IsNearlyZero()) return;
			const double Length = FMath::Clamp(Reach.Size() * (Upper + Lower),
				FMath::Abs(Upper - Lower) + .5, Upper + Lower - .5);
			const double Along = (Length * Length + Upper * Upper - Lower * Lower) / (2. * Length);
			const double Across = FMath::Sqrt(FMath::Max(0., Upper * Upper - Along * Along));
			const FVector Pole = Out * .85 + Up * ElbowHeight - Forward * .35;
			const FVector Bend = FVector::VectorPlaneProject(Pole, Line).GetSafeNormal();
			Aim(Shoulder, Elbow, Line * Along + Bend * Across, Weight);
			Aim(Elbow, Hand, A + Line * Length - World(Elbow).GetLocation(), Weight);
		}

		void Punch(double Wind, double Contact, bool bClip)
		{
			const double Action = Wind + Contact;
			const double Torque = bClip ? .32 : 1.;
			Turn("spine_01", Up, (30. * Wind - 29. * Contact) * Torque);
			Turn("spine_02", Right, (-9. * Wind + 19. * Contact) * Torque);
			Turn("clavicle_r", Up, (17. * Wind - 16. * Contact) * Torque);
			Turn("neck_01", Up, (-22. * Wind + 24. * Contact) * Torque);
			// Keep the fist on the hit line even if the authored clip peaks early.
			const double Extension = Contact / FMath::Max(.001, Action);
			Arm(true, FMath::Lerp(FVector(.21, .13, -.04), FVector(.98, -.14, -.08), Extension),
				bClip ? Contact : Action);
			Arm(false, {.39, -.19, .06}, Action * (bClip ? .45 : 1.));
		}

		void Guard(double Weight)
		{
			// Stagger the wrists across the face. Legs stay on the live walk cycle.
			Turn("spine_01", Right, 12. * Weight);
			Turn("spine_03", Up, 17. * Weight);
			Turn("neck_01", Up, -14. * Weight);
			Turn("head", Right, 9. * Weight);
			Arm(false, {.48, -.37, .08}, Weight, -1.5);
			Arm(true, {.36, -.27, .27}, Weight, -1.2);
		}

		void Shove(double Alpha)
		{
			const double Push = FMath::SmoothStep(.04, .36, Alpha);
			const double Hold = 1. - FMath::SmoothStep(.48, 1., Alpha);
			const double Load = (1. - Push) * Hold;
			const double Extend = Push * Hold;
			Turn("spine_01", Right, -8. * Load + 21. * Extend);
			Turn("spine_03", Right, 7. * Extend);
			Turn("neck_01", Right, -17. * Extend);
			for (bool bRight : {false, true})
			{
				Turn(bRight ? "clavicle_r" : "clavicle_l", Up, (bRight ? -1. : 1.) * 14. * Extend);
				Arm(bRight, FMath::Lerp(FVector(.33, -.12, -.02), FVector(.97, .04, -.12), Push), Hold);
				// Both palms open up, with a small outward fan at full extension.
				Aim(Mesh.GetBoneIndex(bRight ? "hand_r" : "hand_l"),
					Mesh.GetBoneIndex(bRight ? "middle_01_r" : "middle_01_l"),
					Up + Forward * .28 + Right * (bRight ? .16 : -.16), Hold);
			}
		}

		void Throw(double Alpha)
		{
			// Aim may be held indefinitely. Release is the first flight sample,
			// then the hand crosses the body before returning to locomotion.
			const double Release = FMath::SmoothStep(0., .5, Alpha);
			const double Lift = FMath::SmoothStep(.5, .64, Alpha);
			const double Follow = FMath::SmoothStep(.64, .83, Alpha);
			const double Hold = 1. - FMath::SmoothStep(.7, 1., Alpha);
			const double Coil = (1. - Release) * Hold;
			Turn("spine_01", Up, 36. * Coil - (22. + 14. * Follow) * Release * Hold);
			Turn("spine_02", Right, -9. * Coil + 18. * Release * Hold);
			Turn("spine_03", Forward, 9. * Coil - 13. * Release * Hold);
			Turn("neck_01", Up, -27. * Coil + 24. * Release * Hold);
			const FVector Cocked(-.69, .34, -.47), Open(.92, .08, .24), Across(.5, -.62, -.29);
			Arm(true, FMath::Lerp(FMath::Lerp(Cocked, Open, Lift), Across, Follow), Hold, -.57,
				Release * (1. - Lift));
			Arm(false, FMath::Lerp(FVector(.72, -.18, -.13), FVector(.15, .21, -.58), Release), Hold);
		}

		void Reaction(FVector Source, double Alpha, bool bDead, bool bClip)
		{
			if (bDead && bClip) return;
			const FVector Axis = FVector::CrossProduct(Up, Source).GetSafeNormal();
			const double Snap = FMath::SmoothStep(0., .16, Alpha) * (1. - FMath::SmoothStep(.31, 1., Alpha));
			const double Flinch = Snap * (bClip ? .53 : 1.);
			const double Drop = bDead ? FMath::SmoothStep(.13, .9, Alpha) : 0.;
			const double Side = FVector::DotProduct(Source, Right);
			Turn("spine_01", Axis, -24. * Flinch);
			Turn("spine_03", Up, (10. - 23. * Side) * Flinch);
			Turn("neck_01", Axis, -13. * Flinch + 7. * Drop);
			// Lower the pelvis along an arc as the legs go from vertical to
			// horizontal. A linear drop would drive the feet through the floor.
			const double Tilt = 88. * Drop;
			const double Sink = 1. - FMath::Cos(FMath::DegreesToRadians(Tilt));
			const int32 Hip = Mesh.GetBoneIndex("pelvis");
			const double Height = Hip == INDEX_NONE ? 0. : World(Hip).GetLocation().Z - Mesh.GetComponentLocation().Z;
			OffsetPelvis(-Up * (6. * Flinch + (Height - 15.) * Sink) - Source * (5. * Flinch + 14. * Drop));
			Turn("pelvis", Axis, -Tilt);
			for (bool bRight : {false, true})
			{
				const double S = bRight ? 1. : -1.;
				const double Bend = (21. + S * 7.) * Flinch;
				Turn(bRight ? "thigh_r" : "thigh_l", Right, -Bend);
				Turn(bRight ? "calf_r" : "calf_l", Right, 2. * Bend);
				Turn(bRight ? "foot_r" : "foot_l", Right, -Bend);
				Arm(bRight, {.16, .52, -.48}, Flinch * (.7 + .25 * S * Side));
				// Splay across the floor instead of sending the lower arm below it.
				Arm(bRight, {S * .47, .56, -.06}, Drop, .1);
			}
		}
	};
}
