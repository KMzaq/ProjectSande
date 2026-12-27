// Local rotations only. The encounter owns movement, facing, visibility and
// all clocks. Keep the shoulder/elbow pivots on the original rigid pieces.
using FJoints = TArray<TObjectPtr<USceneComponent>>;

static void Reach(const FJoints& J, int32 I, FQuat Chest, FRotator RestArm, FRotator RestFore,
	FVector Upper, FVector Lower, double Weight)
{
	// Both arm meshes extend down -Z in their own frame. Aim their long
	// axes in actor space, cancelling the chest twist on the striking arm.
	const FVector Down = -FVector::UpVector;
	const FQuat Arm = FQuat::FindBetweenNormals(Down, Upper.GetSafeNormal());
	const FQuat Fore = FQuat::FindBetweenNormals(Down, Lower.GetSafeNormal());
	J[ArmL + I]->SetRelativeRotation(FQuat::Slerp(RestArm.Quaternion(), Chest.Inverse() * Arm, Weight));
	J[ElbowL + I]->SetRelativeRotation(FQuat::Slerp(RestFore.Quaternion(), Arm.Inverse() * Fore, Weight));
}

static void WalkerPose(const FJoints& J, double T, double Speed, double Pulse, const TowerMotion::FPose& Pose)
{
	// Fall is already 1 when killed on the ground. Release the supporting
	// limbs on the independent death clock, even if the body never falls farther.
	const double Fall = Pose.Fall;
	const double Death = Pose.DeathAlpha;
	const double Life = 1. - FMath::SmoothStep(0., .42, Death);
	const double Settle = FMath::SmoothStep(.06, .78, Death);
	const double HeadDrop = FMath::SmoothStep(.20, .91, Death);
	const double Down = FMath::SmoothStep(.1, .97, Fall);
	const double Buckle = 4. * Fall * (1. - Fall);
	const double Standing = 1. - Down;
	const double Hit = FMath::Max(0., double(Pose.Flinch));
	const double Recoil = Hit * Standing;
	// One small contraction of the raised claw before the grip goes slack.
	const double Twitch = FMath::SmoothStep(0., .09, Death) * (1. - FMath::SmoothStep(.09, .26, Death));
	const double GroundHit = Down * (Hit * Life + .24 * Twitch);
	const double Wind = Pose.Wind * Standing, Swipe = Pose.Swing * Standing;
	const double Brace = Pose.Brace * Standing;
	const double Rush = Speed > 0. && Brace > 0. ? Standing : 0.;
	const double Set = Rush > 0. ? 0. : Brace;
	const double Breath = Life * FMath::Sin(T * 2.6);
	const double Flare = Pulse * Standing;
	const double Cycle = T * (Rush > 0. ? 20. : 8.);
	const double Swing = Speed * Standing * FMath::Sin(Cycle);
	const double Step = FMath::Max(0., 1. - Wind - Swipe - Recoil) * Swing;

	// Draw the right shoulder behind the head, then cut across the midline.
	// In the charge stance the spine points down the announced line, with
	// one hand nearly scraping the floor. The rush leads with that shoulder.
	const double BaseZ = 85. + Breath - 4. * Step * Step - 4. * Flare - 13. * Wind
		- 9. * Recoil - 26. * Set - 17. * Rush;
	const double Z = FMath::Lerp(BaseZ, 26. + 1.5 * Breath - Settle, Down) - 9. * Buckle * Standing;
	const double X = 19. * Swipe - 8. * Wind - 11. * Recoil * Pose.LocalSource.X
		- 10. * Set + 10. * Rush - 24. * Down;
	const double Y = -9. * Recoil * Pose.LocalSource.Y + (6. - 9. * Settle) * Down;
	const double Lean = -10. - 4. * Speed + 2. * Breath - 24. * Swipe + 13. * Wind
		+ 29. * Recoil * Pose.LocalSource.X - 32. * Set - 34. * Rush;
	const FRotator Chest(
		FMath::Lerp(Lean, 69. + Breath + 21. * Settle, Down) + 14. * Buckle,
		-10. * Step + 40. * Wind - 32. * Swipe - 13. * Set - 18. * Rush + (12. - 19. * Settle) * Down,
		5. * Step + 9. * Wind - 23. * Recoil * Pose.LocalSource.Y + (-22. + 28. * Settle) * Down);
	J[Body]->SetRelativeLocationAndRotation({X, Y, Z}, Chest);
	// Uncurl the neck about the top of the coat. On the back, local +X is up.
	const FVector Neck = WalkerHeadRest + FVector(-16., 0., 10.) * (HeadDrop * Down);
	J[Head]->SetRelativeLocationAndRotation(Neck, FRotator(
		20. + 5. * Breath + 16. * Recoil + 22. * Brace - 13. * Wind + 9. * Swipe - 24. * Down + 15. * GroundHit,
		11. * Life * FMath::Sin(1.8 * T) - 32. * Wind + 24. * Swipe + 15. * Brace - 26. * GroundHit * Pose.LocalSource.Y,
		9. + 15. * Flare + 16. * Recoil * Pose.LocalSource.Y + (-26. + 64. * HeadDrop) * Down));

	for (int32 I = 0; I < 2; ++I)
	{
		const double S = I ? 1. : -1.;
		const double Sweep = S * Step;
		const FRotator Arm((I ? 8. : -13.) - 28. * Sweep + 5. * Breath + 16. * Flare, 0., -10. * S);
		const FRotator Fore(25. + 9. * Sweep + 8. * Flare, 0., 0.);
		FVector Upper, Lower;
		double Weight;
		if (Fall > 0.)
		{
			// The planted elbow slips first, then the raised hand rolls open.
			const double Release = I ? FMath::SmoothStep(.08, .68, Death) : FMath::SmoothStep(0., .54, Death);
			const double Grab = I ? 1. - Release : 0.;
			Upper = {-.12 + .55 * Grab, S * .9, -.16 + .62 * Grab - .27 * Release + .25 * Buckle};
			Lower = {.94, S * (-.24 + .58 * Release), -.09 + (.18 + .72 * GroundHit) * Grab + .36 * Buckle};
			Weight = FMath::SmoothStep(0., .64, Fall);
		}
		else if (Brace > 0.)
		{
			Upper = I ? FVector(.46, .14, -.92) : FVector(-.87, -.38, -.46);
			Lower = I ? FVector(.91, -.32, -.32) : FVector(-.62, -.38, -.69);
			if (Rush > 0.)
			{
				Upper = {-.42 - .56 * Sweep, S * .33, -.69};
				Lower = {.65 - .5 * Sweep, -S * .32, .43 - .44 * Sweep};
			}
			Weight = 1.;
		}
		else if (Recoil > 0.)
		{
			Upper = {-.56 * Pose.LocalSource.X, S * .91, -.19};
			Lower = {.32, S * .49 - .57 * Pose.LocalSource.Y, -.62 + .74 * Recoil};
			Weight = Recoil;
		}
		else
		{
			// The wind/swing curves meet at unit weight at the top of the arc.
			const double Phase = Swipe / FMath::Max(.001, Wind + Swipe);
			Upper = I ? FMath::Lerp(FVector(-.55, .82, .42), FVector(.94, .27, .04), Phase)
				: FMath::Lerp(FVector(.77, -.27, -.55), FVector(-.88, -.47, -.23), Phase);
			Lower = I ? FMath::Lerp(FVector(.38, -.17, .92), FVector(1., -.34, -.19), Phase)
				: FMath::Lerp(FVector(.62, .45, .14), FVector(.08, -.38, -.89), Phase);
			Weight = Wind + Swipe;
		}
		Reach(J, I, Chest.Quaternion(), Arm, Fore, Upper, Lower, FMath::Clamp(Weight, 0., 1.));

		// Keep the boot planted during the wind-up and brace. The two rigid
		// 43 cm links meet at the knee. Fold one leg under the live body.
		const double FootX = (29. + 8. * Rush) * Sweep - X + S * (19. * Set + 6. * Wind);
		const double Unfold = I ? FMath::SmoothStep(.20, 1., Death) : FMath::SmoothStep(.09, .83, Death);
		const double RestReach = FMath::Lerp(I ? 40. : 72., 81. + S * 3., Unfold);
		const double Forward = FMath::Lerp(FootX, RestReach, Down);
		const double Lift = (15. + 8. * Rush) * Speed * Standing * FMath::Max(0., S * FMath::Cos(Cycle));
		// The boot extends 9 cm behind, 7.5 cm sideways and 8 cm
		// beneath the ankle. Rotate it about the heel as the leg rolls out.
		const double Pitch = FMath::DegreesToRadians(57. * Down);
		const double Roll = FMath::DegreesToRadians(12. * Down);
		const double Sole = 9. * FMath::Sin(Pitch) + FMath::Cos(Pitch) *
			(8. * FMath::Cos(Roll) + 7.5 * FMath::Sin(Roll));
		const double Drop = Z - Sole - Lift;
		const double Ratio = FMath::Sqrt(Forward * Forward + Drop * Drop) / 86.;
		const double Bend = FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1., Ratio)));
		const double Thigh = FMath::RadiansToDegrees(FMath::Atan2(Forward, Drop)) + Bend;
		J[HipL + I]->SetRelativeLocationAndRotation({X, Y + 10. * S, Z},
			FRotator(Thigh, S * (14. * Set + 17. * Down), 0.));
		J[KneeL + I]->SetRelativeRotation(FRotator(-2. * Bend, 0., 0.));
		J[FootL + I]->SetRelativeRotation(FRotator(2. * Bend - Thigh + 57. * Down, 0., S * 12. * Down));
	}
}

static void ListenerPose(const FJoints& J, double T, double Speed, double Pulse, const TowerMotion::FPose& Pose)
{
	const double Wind = Pose.Wind, Swipe = Pose.Swing;
	const double Breath = FMath::Sin(T * 2.6);
	const double Cast = Wind + Swipe;
	const double Phase = Swipe / FMath::Max(.001, Cast);
	// The listener opens both arms like a tuning fork, then dives. The gap
	// between the three broken rings closes on contact, with no flash.
	const FRotator Chest(-5. - 9. * Speed - 29. * Swipe + 14. * Wind, 0., 4. * FMath::Sin(T));
	J[Body]->SetRelativeLocationAndRotation(
		{37. * Swipe - 14. * Wind, 0., 145. + 7. * Breath + 17. * Wind - 28. * Swipe}, Chest);
	J[Head]->SetRelativeRotation(FRotator(9. * Breath - 16. * Wind + 21. * Swipe,
		22. * FMath::Sin(T * .9) * (1. - Cast), 11. + 31. * Wind - 19. * Swipe));
	J[Crown]->SetRelativeLocationAndRotation({0., 0., 71. + 9. * Wind - 12. * Swipe},
		FRotator(17. * Breath - 28. * Swipe, 63. * T + 83. * Swipe, 28. + 27. * Pulse - 24. * Cast));
	J[Orbit]->SetRelativeRotation(FRotator(-21. - 13. * Swipe, -42. * T - 92. * Swipe, -32. * Breath * (1. - Cast)));
	J[Belt]->SetRelativeLocationAndRotation({0., 0., 26. - 8. * Wind + 17. * Swipe},
		FRotator(8. - 33. * Swipe, 30. * T + 46. * Swipe, 11. * Breath));
	J[Belt]->SetRelativeScale3D(FVector(1. + Pulse * .65));
	for (int32 I = 0; I < 2; ++I)
	{
		const double S = I ? 1. : -1.;
		const FVector Upper = FMath::Lerp(FVector(.24, .94 * S, .21), FVector(.95, .16 * S, -.11), Phase);
		const FVector Lower = FMath::Lerp(FVector(.54, -.23 * S, .72), FVector(.96, -.37 * S, -.23), Phase);
		Reach(J, I, Chest.Quaternion(), {13. * S * Breath, 0., -23. * S},
			{26. + 12. * Breath, 0., 17. * S}, Upper, Lower, Cast);
	}
}
