#include "TowerRoomBuilder.h"

void TowerSpace::Furnish104(FRoomBuilder& B)
{
	// The first sight line from the flat ends here. The return around the
	// partition is 3.1 m wide and stays clear of furniture on both sides.
	B.Wall(320, -155, 18, 710);

	// A console opposite the doorway, with a brass-framed mirror above it.
	B.Part({278, 0, 35}, {54, 153, 70}, TEXT("596b83"), true);
	B.Part({278, 0, 72}, {60, 158, 5}, TEXT("Ash"));
	for (double Y : {-37., 37.})
	{
		B.Part({249, Y, 37}, {5, 70, 52}, TEXT("Oak"));
		B.Part({245, Y, 49}, {4, 21, 4}, TEXT("Brass"));
	}
	B.Part({308, 0, 106}, {6, 118, 55}, TEXT("Brass"));
	B.Part({304, 0, 106}, {3, 111, 48}, TEXT("85a2a7"));
	B.Part({272, 46, 77}, {27, 35, 5}, TEXT("2f4667"), false, 4);
	B.Part({272, 46, 81}, {25, 33, 3}, TEXT("Paper"), false, -7);

	// Repeat the dining setting from the front room on either side of the
	// bend. The last table is still set for two, but has only one chair.
	auto DiningSet = [&B](double X, double Y, bool bMissingChair)
	{
		B.Part({X, Y, 37}, {118, 89, 74}, TEXT("Oak"), true);
		B.Part({X, Y, 75}, {134, 98, 7}, TEXT("Birch"), false, 0, TEXT("bevel"));
		for (double Side : {-1., 1.})
		{
			B.Part({X, Y + Side * 27, 80}, {29, 29, 3}, TEXT("e1ebeb"), false, 0, TEXT("cylinder"));
			B.Part({X, Y + Side * 27, 82}, {22, 22, 2}, TEXT("f1e0c0"), false, 0, TEXT("cylinder"));
			if (bMissingChair && Side < 0.) continue;
			const double Seat = Y + Side * 77;
			B.Part({X, Seat, 24}, {54, 48, 48}, TEXT("Oak"), true);
			B.Part({X, Seat, 48}, {54, 48, 8}, TEXT("516e96"), false, 0, TEXT("bevel"));
			B.Part({X, Seat + Side * 20, 67}, {54, 8, 55}, TEXT("Oak"));
		}
		B.Part({X + 34, Y, 91}, {16, 16, 25}, TEXT("596b83"), false, 0, TEXT("cylinder"));
		B.Part({X + 34, Y, 108}, {9, 9, 12}, TEXT("596b83"), false, 0, TEXT("cylinder"));
	};
	DiningSet(154, -331, false);
	DiningSet(812, 331, true);
	B.Lamp({161, -184, 224}, TEXT("ffd19b"), 74, 415);
	B.Lamp({511, 355, 242}, TEXT("c6dfff"), 86, 514);

	// The same rust rug, indigo sofa and orange cushion as in 104.
	B.Part({690, -301, .42}, {347, 313, .7}, TEXT("9c5747"));
	B.Part({690, -301, .83}, {324, 290, .2}, TEXT("f1e0c0"));
	B.Part({690, -301, .99}, {314, 280, .1}, TEXT("9c5747"));
	B.Part({690, -171, 20}, {258, 103, 40}, TEXT("2f4667"), true);
	B.Part({690, -132, 58}, {252, 25, 70}, TEXT("2f4667"), false, 0, TEXT("bevel"));
	for (double Side : {-1., 1.})
	{
		B.Part({690 + Side * 117, -171, 50}, {26, 102, 47}, TEXT("2f4667"), false, 0, TEXT("bevel"));
		B.Part({690 + Side * 81, -171, 73}, {41, 27, 40}, Side > 0 ? TEXT("e17d49") : TEXT("f1e0c0"),
			false, float(-Side * 19), TEXT("bevel"));
	}
	for (double X : {621., 690., 759.})
	{
		B.Part({X, -184, 46}, {68, 77, 19}, TEXT("516e96"), false, 0, TEXT("bevel"));
		B.Part({X, -150, 71}, {68, 24, 51}, TEXT("516e96"), false, 0, TEXT("bevel"));
	}
	B.Part({690, -309, 21}, {126, 69, 42}, TEXT("Ash"), true);
	B.Part({690, -309, 43}, {143, 78, 8}, TEXT("Oak"), false, 0, TEXT("bevel"));
	B.Part({721, -312, 49}, {25, 33, 4}, TEXT("2f4667"), false, 4);
	B.Part({721, -312, 53}, {25, 33, 4}, TEXT("Paper"), false, -7);
	B.Part({657, -298, 54}, {15, 15, 14}, TEXT("e1ebeb"), false, 0, TEXT("cylinder"));
	B.Part({657, -298, 61}, {12, 12, 1}, TEXT("382e27"), false, 0, TEXT("cylinder"));
	B.Part({648, -298, 55}, {8, 6, 6}, TEXT("e1ebeb"), false, 0, TEXT("bevel"));
	B.Part({690, -471, 28}, {248, 59, 56}, TEXT("Oak"), true);
	for (double X : {613., 690., 767.})
	{
		B.Part({X, -441, 31}, {73, 4, 36}, TEXT("Ash"));
		B.Part({X, -437, 38}, {24, 5, 4}, TEXT("Brass"));
	}
	B.Lamp({667, -295, 253}, TEXT("ffbf89"), 92, 485);
}
