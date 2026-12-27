// Included in TowerModel after FModel. Keep the identifying marks on the
// existing item root so a rotating throw and a recovered pickup share them.
void FModel::ItemDetails()
{
	auto* R = Piece->GetRootComponent();
	const FName Kind = Piece->Kind;
	const FRotator Across(90, 0, 0);
	if (Kind == "Lamp")
	{
		// Stepped reflector collar, grip rings and a sprung belt clip.
		Part(R, Tube, "Steel", {3, 0, 8}, {14, 14, 2.4}, Across);
		for (double X : {-10., -7.})
			Part(R, Tube, "Metal", {X, 0, 8}, {12.5, 12.5, 1.6}, Across);
		Part(R, Bevel, "Steel", {-6, -5.8, 8}, {12, 1.4, 2.8});
		Part(R, Bevel, "Brass", {-11, -5.5, 8}, {3, 2.4, 4});
	}
	else if (Kind == "Cell")
	{
		// Both positive terminals face +X on the strapped pair.
		for (double Y : {-6., 6.})
		{
			Part(R, Tube, "Steel", {-11, Y, 6}, {12.3, 12.3, 2.3}, Across);
			Part(R, Box, "e1ebeb", {2.2, Y, 12}, {4.6, 1.7, .8});
			Part(R, Box, "e1ebeb", {2.2, Y, 12}, {1.7, 5, 1});
		}
	}
	else if (Kind == "Alarm")
	{
		// The brass bezel sits behind the enamel dial. The bridge connects
		// the two bells to the hammer even when viewed from above.
		Part(R, Tube, "Brass", {6.1, 0, 16}, {24.6, 24.6, .9}, Across);
		Part(R, Tube, "bf2629", {7.5, 0, 16}, {5, 5, 1}, Across);
		Part(R, Tube, "Metal", {-6.1, 0, 16}, {11, 11, .6}, Across);
		Part(R, Bevel, "Steel", {0, 0, 27.5}, {4, 15, 3});
		for (double S : {-1., 1.})
		{
			Part(R, Box, "Black", {7.1, S * 9, 16}, {.6, 2.8, 1.8});
			Part(R, Box, "Black", {7.1, 0, 16 + S * 9}, {.6, 1.8, 2.8});
		}
	}
	else if (Kind == "Recorder")
	{
		// Raised transport keys and a striped speaker grille flank the glass.
		Part(R, Bevel, "Paper", {-13, -3.5, 10}, {3.5, 4, 1.6});
		for (double S : {-1., 1.})
		{
			Part(R, Box, "Steel", {-13 + S, 3.5, 10}, {1.3, 5, 1.5});
			Part(R, Box, "Brass", {3, S * 7, 10}, {10, 1.5, 1.5});
		}
		Part(R, Box, "Steel", {7.9, 0, 10}, {.9, 13, 1.4});
	}
	else if (Kind == "Memo")
	{
		// Cloth binding, two staples, page flag and the second half of the stamp.
		Part(R, Box, "176166", {-13, 0, 5}, {4, 21, 1});
		for (double Y : {-6., 6.})
			Part(R, Bevel, "Steel", {-12, Y, 5.5}, {5.5, 1.8, .8});
		Part(R, Box, "bf2629", {-6, -11.5, 3.8}, {4.5, 6, .5});
		Part(R, Box, "bf2629", {9, -3.5, 5}, {3, 7, .9}, {0, -9, 0});
	}
	else if (Kind == "Mirror")
	{
		// Two oblique glints follow the tilted oval on both sides during a flip.
		const FRotator Tilt(21, 0, 0);
		const FRotator Glint(21, 0, -43);
		const FVector Centre(0, 0, 26);
		for (double S : {-1., 1.})
		{
			Part(R, Bevel, "ChalkWhite", Centre + Tilt.RotateVector(FVector(S * 4.1, -2, 3)),
				{1.4, 13, 2.2}, Glint);
			Part(R, Bevel, "e1ebeb", Centre + Tilt.RotateVector(FVector(S * 3.35, -5, 6.5)),
				{1.3, 6, 1.4}, Glint);
		}
		Part(R, Tube, "176166", {0, 0, 7}, {7, 7, 7});
		Part(R, Tube, "dda55d", {0, 0, 11}, {9, 9, 2.5});
	}
	else if (Kind == "Aid")
	{
		Part(R, Box, "Black", {12, 0, 8}, {1, 30, 2});
		for (double S : {-1., 1.})
		{
			Part(R, Bevel, "Brass", {12.4, S * 12, 8}, {2, 4, 7});
			Part(R, Bevel, "Black", {0, S * 12.5, 16}, {20, 2.5, 1.5});
		}
	}
	else if (Kind == "Calm")
	{
		// Graduated bottle shoulder and a ribbed safety cap.
		Part(R, Tube, "Brass", {0, 0, 5}, {16.8, 16.8, 2});
		Part(R, Tube, "Steel", {0, 0, 24}, {14.5, 14.5, 1.8});
		for (double S : {-1., 1.})
		{
			Part(R, Bevel, "dda55d", {S * 5, 0, 29}, {2.8, 6, 4.5});
			Part(R, Box, "Paper", {S * 7.85, 0, 20.5}, {1.1, 5.5, 1.7});
			Part(R, Box, "Paper", {S * 7.85, 0, 20.5}, {1.2, 1.7, 5});
		}
	}
	else if (Kind == "Key")
	{
		// An enamel tab clips over the bow, keeping the opening visible.
		Part(R, Bevel, "176166", {-11, -7, 3}, {10, 5.5, 4.5});
		Part(R, Box, "Paper", {-11, -7, 5.2}, {5, 2, .5});
		Part(R, Box, "Metal", {11, 0, 5}, {14, 1.5, .6});
		Part(R, Bevel, "Brass", {3.5, 0, 3}, {2, 7, 4.7});
	}
	else if (Kind == "Chalk")
	{
		Part(R, Box, "Paper", {-14, 0, 6.5}, {3, 21, 2.5});
		Part(R, Box, "bf2629", {-11.5, 0, 7}, {2, 21, 3});
		for (double Y : {-7., 0., 7.})
			Part(R, Tube, "176166", {Y * .5 + 11, Y, 5}, {6.8, 6.8, 2.4}, Across);
	}
	else if (Kind == "Scanner")
	{
		// The wraparound crash rails leave the entire sweep visible.
		for (double S : {-1., 1.})
		{
			Part(R, Bevel, "Steel", {6, S * 12, 10}, {20, 2, 1.8});
			Part(R, Bevel, "Steel", {15, S * 9, 10}, {2, 4, 1.8});
			Part(R, Box, "Brass", {-5.5, S * 12, 10}, {3, 2, 2.5});
		}
	}
}
