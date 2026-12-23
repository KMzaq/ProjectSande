#include "TowerPieces.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace TowerModel
{
	// Each pair of left/right pivots is consecutive.
	enum EJoint
	{
		Body, Head, ArmL, ArmR, ElbowL, ElbowR, HipL, HipR, KneeL, KneeR, FootL, FootR,
		Crown, Orbit, Belt, JointCount
	};

	enum EShape { Box, Bevel, Ball, Tube, Cone };

	struct FModel
	{
		ATowerDisplayPiece* Piece;
		const TArray<TObjectPtr<UStaticMesh>>& Meshes;
		const TMap<FName, TObjectPtr<UMaterialInterface>>& Materials;

		USceneComponent* Pivot(EJoint Index, USceneComponent* Parent, FVector At)
		{
			auto* Joint = NewObject<USceneComponent>(Piece);
			Joint->SetMobility(EComponentMobility::Movable);
			Joint->SetupAttachment(Parent);
			Joint->SetRelativeLocation(At);
			Joint->RegisterComponent();
			Piece->Joints[Index] = Joint;
			return Joint;
		}

		void Part(USceneComponent* Parent, EShape Shape, FName Finish, FVector At, FVector Size,
			FRotator Pose = FRotator::ZeroRotator)
		{
			auto* Mesh = NewObject<UStaticMeshComponent>(Piece);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCastShadow(false);
			Mesh->SetStaticMesh(Meshes[Shape]);
			Mesh->SetMaterial(0, Materials.FindChecked(Finish));
			Mesh->SetupAttachment(Parent);
			// Author in centimetres about the visual centre, independent of asset pivots.
			const auto Bounds = Meshes[Shape]->GetBounds();
			const FVector Scale = Size / (Bounds.BoxExtent * 2.);
			Mesh->SetRelativeTransform(FTransform(Pose, At - Pose.RotateVector(Bounds.Origin * Scale), Scale));
			Mesh->RegisterComponent();
		}

		// Leave an open arc so the rotation is visible even at a distance.
		void Ring(USceneComponent* Parent, FName Finish, double Radius, double Width,
			int32 Sides = 16, int32 Gap = 0, FVector Centre = FVector::ZeroVector)
		{
			const double Angle = 360. / Sides;
			const double Length = 2 * Radius * FMath::Tan(UE_DOUBLE_PI / Sides) + .3;
			for (int32 I = 0; I < Sides - Gap; ++I)
			{
				const FRotator Turn(0, Angle * I, 0);
				Part(Parent, Box, Finish, Centre + Turn.Vector() * Radius, {Width, Length, Width}, Turn);
			}
		}

		void Walker();
		void Listener();
		void Anomaly();
		void Props();
	};

	void FModel::Walker()
	{
		auto* Root = Piece->GetRootComponent();
		auto* Torso = Pivot(Body, Root, {0, 0, 86});
		Part(Torso, Bevel, "Ink", {0, 0, 5}, {26, 34, 24});
		Part(Torso, Bevel, "Black", {0, 0, 32}, {25, 36, 52}, {-9, 0, 0});
		Part(Torso, Bevel, "a3512c", {4, 0, 51}, {33, 55, 34}, {-18, 0, -6});
		Part(Torso, Bevel, "Black", {7, 0, 64}, {34, 43, 22}, {-25, 0, 0});
		Part(Torso, Box, "Brass", {-13, 0, 52}, {3, 44, 6}, {-18, 0, 8});
		Part(Torso, Bevel, "Ink", {19, 1, 48}, {7, 11, 36}, {-18, 0, -7});
		// Frayed coat and one long torn shoulder seam.
		for (int32 I = -2; I <= 2; ++I)
		{
			const double Drop = I == 1 ? 48 : 32 + I * 3;
			Part(Torso, Bevel, I % 2 ? "a3512c" : "7a423b", {-15, I * 9., 36 - Drop / 2},
				{7, 10, Drop}, {-12, 0, -I * 4.});
		}
		auto* Face = Pivot(Head, Torso, {22, 1, 69});
		Part(Face, Bevel, "Ink", {0, 0, 5}, {27, 26, 33}, {12, 0, 0});
		Part(Face, Bevel, "Black", {-5, 0, 13}, {27, 30, 18}, {-20, 0, 0});
		Part(Face, Box, "a3512c", {0, 0, -7}, {28, 29, 6}, {8, 0, 4});
		for (int32 I = 0; I < 2; ++I)
		{
			const double S = I ? 1 : -1;
			Part(Face, Ball, "Alarm", {13, 6 * S, 12}, {7, 8, 5}, {0, 0, -13 * S});
			auto* Arm = Pivot(I ? ArmR : ArmL, Torso, {6, S * 26, 55});
			Part(Arm, Bevel, I ? "a3512c" : "Black", {0, 0, -18}, {18, 16, 49});
			Part(Arm, Bevel, "d88443", {0, 0, I ? -29. : -9.}, {19, 17, 6});
			auto* Fore = Pivot(I ? ElbowR : ElbowL, Arm, {0, 0, -40});
			Part(Fore, Bevel, "Ink", {0, 0, -21}, {11, 12, 49});
			Part(Fore, Bevel, "Black", {0, 0, -47}, {10, 16, 17}, {9, 0, 0});
			for (int32 Finger = -1; Finger <= 1; ++Finger)
			{
				Part(Fore, Bevel, "Ink", {4, 5. * Finger, -58}, {5, 4, 18. - Finger * 2}, {24, 0, 0});
			}
			auto* Leg = Pivot(I ? HipR : HipL, Root, {0, 10 * S, 86});
			Part(Leg, Bevel, "Black", {0, 0, -21}, {18, 17, 47});
			auto* Shin = Pivot(I ? KneeR : KneeL, Leg, {0, 0, -43});
			Part(Shin, Bevel, "Ink", {0, 0, -20}, {13, 14, 47});
			Part(Shin, Bevel, "Metal", {0, 0, -33}, {15, 16, 9});
			auto* Foot = Pivot(I ? FootR : FootL, Shin, {0, 0, -43});
			Part(Foot, Bevel, "Ink", {6, 0, -1}, {30, 15, 14});
		}
	}

	void FModel::Listener()
	{
		auto* Spirit = Pivot(Body, Piece->GetRootComponent(), {0, 0, 145});
		Part(Spirit, Cone, "Ink", {0, 0, -20}, {46, 70, 102}, {180, 0, 0});
		Part(Spirit, Bevel, "Black", {0, 0, 22}, {28, 72, 21});
		Part(Spirit, Bevel, "Ink", {0, 0, 39}, {18, 19, 50});
		// Long uneven folds end well above the floor, with gaps between them.
		for (int32 I = -3; I <= 3; ++I)
		{
			const double Length = 92 + (I * I * 17 + 14) % 39;
			Part(Spirit, Cone, I % 2 ? "Black" : "Ink", {-12, I * 9., 20 - Length / 2},
				{25, 20, Length}, {170, 0, I * 3.});
		}
		auto* Veil = Pivot(Head, Spirit, {0, 0, 64});
		Part(Veil, Ball, "Ink", {0, 0, 0}, {32, 34, 56});
		Part(Veil, Cone, "Black", {-7, 0, -15}, {32, 44, 49}, {180, 0, 0});
		Part(Spirit, Ball, "Mint", {18, 0, 13}, {10, 7, 29});
		for (int32 I = 0; I < 2; ++I)
		{
			const double S = I ? 1 : -1;
			Part(Veil, Tube, "Mint", {0, S * 18, 4}, {10, 10, 5}, {0, 0, 90});
			auto* Arm = Pivot(I ? ArmR : ArmL, Spirit, {0, 33 * S, 25});
			Part(Arm, Cone, "Black", {0, 0, -23}, {20, 21, 68}, {180, 0, 0});
			auto* Fore = Pivot(I ? ElbowR : ElbowL, Arm, {0, 0, -48});
			Part(Fore, Bevel, "Ink", {0, 0, -26}, {8, 9, 65});
			Part(Fore, Tube, "Mint", {0, 0, -45}, {15, 15, 4});
			for (int32 Finger = -1; Finger <= 1; ++Finger)
			{
				Part(Fore, Cone, "Steel", {0, Finger * 5., -65}, {5, 6, 31}, {166, 0, 8. * Finger});
			}
		}
		Ring(Pivot(Crown, Spirit, {0, 0, 71}), "Mint", 33, 3, 18, 2);
		Ring(Pivot(Orbit, Spirit, {0, 0, 51}), "Dado", 46, 5, 18, 3);
		Ring(Pivot(Belt, Spirit, {0, 0, 26}), "Mint", 52, 2, 22, 5);
	}

	void FModel::Anomaly()
	{
		auto* Echo = Pivot(Body, Piece->GetRootComponent(), {0, 0, 89});
		for (double S : {-1., 1.})
		{
			Part(Echo, Cone, "Abyss", {0, 0, S * 32}, {30, 30, 58}, {S > 0 ? 0. : 180., 0, 0});
			Part(Echo, Cone, "Violet", {0, 0, S * 6}, {32, 32, 10}, {S > 0 ? 0. : 180., 0, 0});
		}
		Part(Echo, Ball, "Mint", {0, 0, 0}, {11, 11, 11});
		Ring(Pivot(Orbit, Echo, {0, 0, 0}), "Violet", 42, 3, 18, 3);
		Ring(Pivot(Crown, Echo, {0, 0, 0}), "Violet", 32, 2, 16, 2);
		auto* Shards = Pivot(Belt, Echo, {0, 0, 0});
		for (int32 I = 0; I < 9; ++I)
		{
			FVector P = FRotator(0, I * 40., 0).Vector() * 47;
			P.Z = (I * 31) % 109 - 54;
			Part(Shards, Bevel, I % 2 ? "Violet" : "Abyss", P, {6, 6, 15. + I}, {18, 40. * I, 20});
		}
	}

	void FModel::Props()
	{
		auto* R = Piece->GetRootComponent();
		const FName Kind = Piece->Kind;
		const FRotator Across(90, 0, 0);
		if (Kind == "Crate")
		{
			Part(R, Box, "382e27", {0, 0, 14}, {34, 46, 27});
			for (int32 I = -1; I <= 1; ++I)
			{
				Part(R, Box, I ? "Oak" : "Birch", {0, 0, 15. + 9 * I}, {38, 50, 8});
			}
			for (double S : {-1., 1.})
			{
				Part(R, Box, "Metal", {0, S * 18, 15}, {40, 4, 30});
				Part(R, Box, "Oak", {0, S * 12, 31}, {40, 23, 4}, {0, S * 4, S * 3});
			}
			Part(R, Bevel, "Brass", {19, 0, 27}, {5, 13, 13});
			Part(R, Box, "Amber", {15, 0, 34}, {9, 8, 2});
		}
		else if (Kind == "Cache")
		{
			Part(R, Bevel, "Oak", {0, 0, 27}, {36, 48, 50});
			Part(R, Box, "Black", {18, 0, 28}, {2, 44, 41});
			for (double Z : {18., 38.})
			{
				Part(R, Bevel, "Birch", {19, 0, Z}, {3, 42, 18});
				Part(R, Bevel, "Brass", {21, 0, Z}, {4, 16, 4});
			}
			Part(R, Bevel, "Oak", {0, 0, 52}, {40, 52, 5});
			Part(R, Box, "Amber", {19, 0, 54}, {3, 17, 3});
		}
		else if (Kind == "Alarm")
		{
			Part(R, Tube, "bf2629", {0, 0, 16}, {26, 26, 12}, Across);
			Part(R, Tube, "Paper", {6, 0, 16}, {22, 22, 2}, Across);
			Part(R, Box, "Black", {8, -2, 19}, {2, 2, 10}, {0, 0, -33});
			Part(R, Box, "Black", {8, 3, 17}, {2, 7, 2}, {0, 0, -17});
			Part(R, Ball, "Alarm", {0, 0, 31}, {5, 5, 5});
			for (double S : {-1., 1.})
			{
				Part(R, Bevel, "Metal", {0, S * 9, 5}, {5, 4, 11}, {0, 0, -S * 24});
				Part(R, Ball, "bf2629", {0, S * 10, 28}, {13, 15, 9}, {0, 0, 33 * S});
			}
		}
		else if (Kind == "Lamp")
		{
			Part(R, Tube, "Black", {-4, 0, 8}, {11, 11, 27}, Across);
			Part(R, Tube, "e79c44", {10, 0, 8}, {16, 16, 12}, Across);
			Part(R, Tube, "Mint", {16, 0, 8}, {13, 13, 3}, Across);
			Part(R, Tube, "Metal", {-15, 0, 8}, {13, 13, 4}, Across);
			Part(R, Bevel, "Amber", {-1, 0, 14}, {6, 5, 2});
		}
		else if (Kind == "Aid")
		{
			Part(R, Bevel, "bf2629", {0, 0, 8}, {24, 34, 16});
			Part(R, Bevel, "Metal", {14, 0, 8}, {6, 16, 5});
			Part(R, Box, "e1ebeb", {0, 0, 16}, {18, 5, 2});
			Part(R, Box, "e1ebeb", {0, 0, 16}, {5, 18, 2.2});
		}
		else if (Kind == "Calm")
		{
			Part(R, Tube, "176166", {0, 0, 11}, {16, 16, 22});
			Part(R, Ball, "176166", {0, 0, 21}, {16, 16, 12});
			Part(R, Tube, "Paper", {0, 0, 12}, {17, 17, 10});
			Part(R, Tube, "Mint", {0, 0, 25}, {10, 10, 4});
			Part(R, Tube, "Brass", {0, 0, 29}, {11, 11, 5});
		}
		else if (Kind == "Cell")
		{
			for (double S : {-1., 1.})
			{
				Part(R, Tube, "Black", {0, S * 6, 6}, {12, 12, 26}, Across);
				Part(R, Tube, "e79c44", {9, S * 6, 6}, {12.4, 12.4, 8}, Across);
				Part(R, Tube, "Steel", {14, S * 6, 6}, {6, 6, 3}, Across);
			}
			Part(R, Bevel, "Metal", {-3, 0, 7}, {5, 25, 13});
		}
		else if (Kind == "Memo")
		{
			Part(R, Box, "Birch", {0, 0, 2}, {30, 23, 3}, {0, 19, 0});
			Part(R, Box, "Paper", {0, 0, 4}, {31, 21, 2});
			for (double X : {-7., -2., 3.}) Part(R, Box, "Metal", {X, 0, 5}, {1, 14, 1});
			Part(R, Tube, "bf2629", {9, 5, 5}, {7, 7, 2});
		}
		else if (Kind == "Mirror")
		{
			Part(R, Tube, "Brass", {0, 0, 2}, {19, 22, 4});
			Part(R, Tube, "Brass", {0, 0, 9}, {5, 5, 13});
			Part(R, Ball, "Brass", {0, 0, 26}, {7, 27, 33}, {21, 0, 0});
			Part(R, Ball, "Glass", {0, 0, 26}, {9, 23, 29}, {21, 0, 0});
		}
		else if (Kind == "Key")
		{
			Ring(R, "dda55d", 8, 4, 8, 0, {-11, 0, 3});
			Part(R, Bevel, "dda55d", {8, 0, 3}, {25, 5, 4});
			for (double X : {11., 18.}) Part(R, Box, "dda55d", {X, 4, 3}, {4, 9, 4});
			Part(R, Box, "Amber", {0, 0, 3}, {3, 9, 5});
		}
		else if (Kind == "Recorder")
		{
			Part(R, Bevel, "Black", {0, 0, 5}, {33, 18, 10});
			Part(R, Bevel, "Glass", {3, 0, 10}, {9, 13, 2});
			Part(R, Tube, "Alarm", {-8, 0, 10}, {6, 6, 2});
			for (double X : {10., 13.}) Part(R, Box, "Steel", {X, 0, 10}, {1, 13, 1});
		}
		else if (Kind == "Chalk")
		{
			Part(R, Box, "176166", {-6, 0, 3}, {19, 21, 6});
			for (double Y : {-7., 0., 7.})
			{
				Part(R, Tube, "e1ebeb", {Y * .5 + 4, Y, 5}, {6, 6, 26}, Across);
			}
			Part(R, Box, "Paper", {-6, 0, 8}, {8, 21, 2});
		}
		else if (Kind == "Mark")
		{
			Part(R, Box, "ChalkWhite", {0, 0, 2}, {51, 6, 1}, {0, 39, 0});
			Part(R, Box, "ChalkWhite", {0, 0, 2.2}, {48, 5, 1}, {0, -47, 0});
		}
		else if (Kind == "Beacon")
		{
			Part(R, Tube, "Black", {0, 0, 5}, {37, 37, 10});
			Part(R, Tube, "Brass", {0, 0, 45}, {11, 11, 78});
			Part(R, Tube, "Black", {0, 0, 84}, {27, 27, 15});
			Part(R, Tube, "Amber", {0, 0, 82}, {28, 28, 3});
			Part(R, Ball, "Amber", {0, 0, 92}, {22, 22, 16});
		}
		else if (Kind == "Seal")
		{
			for (int32 I = -4; I <= 4; ++I)
			{
				const double Y = I * 20.;
				Part(R, Bevel, "Abyss", {0, Y, 68}, {20, 7, 136});
				Part(R, Box, "Violet", {0, Y, 68}, {22, 2, I % 2 ? 64. : 118.});
			}
			for (double Z : {3., 133.}) Part(R, Box, "Violet", {0, 0, Z}, {21, 180, 5});
		}
	}
}

ATowerDisplayPiece::ATowerDisplayPiece()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Ground")));
	GetRootComponent()->SetMobility(EComponentMobility::Movable);
	SetActorEnableCollision(false);
}

UTowerPieces::UTowerPieces()
{
	// Keep the five source meshes and apartment paint instances in the cook.
	for (const TCHAR* Asset : {TEXT("/Engine/BasicShapes/Cube"), TEXT("/Game/LevelPrototyping/Meshes/SM_ChamferCube"),
		TEXT("/Engine/BasicShapes/Sphere"), TEXT("/Engine/BasicShapes/Cylinder"), TEXT("/Engine/BasicShapes/Cone")})
	{
		Shapes.Add(ConstructorHelpers::FObjectFinder<UStaticMesh>(Asset).Object);
	}
	for (const char* Name : {"Black", "Metal", "Steel", "Brass", "Oak", "Birch", "Paper", "Dado",
		"Mint", "Amber", "Alarm", "Glass", "a3512c", "7a423b", "d88443", "382e27", "bf2629",
		"e79c44", "e1ebeb", "176166", "dda55d"})
	{
		const FString Path = FString(TEXT("/Game/Tower/Environment/Apartment/MI_")) + ANSI_TO_TCHAR(Name);
		Palette.Add(Name, ConstructorHelpers::FObjectFinder<UMaterialInterface>(*Path).Object);
	}
}

AActor* UTowerPieces::Create(FName Kind, FVector Ground, float Yaw)
{
	if (!Palette.Contains("Ink"))
	{
		auto Tint = [this](FName Name, FLinearColor Color, float Glow)
		{
			auto* Material = UMaterialInstanceDynamic::Create(Palette.FindChecked("Black"), this);
			Material->SetVectorParameterValue("Paint", Color);
			Material->SetVectorParameterValue("Light", Color * Glow);
			Palette.Add(Name, Material);
		};
		Tint("Ink", {.002f, .002f, .004f}, 0);
		Tint("Abyss", {.045f, .011f, .082f}, .3f);
		Tint("Violet", {.52f, .09f, 1.f}, 4.f);
		Tint("ChalkWhite", {.95f, .96f, 1.f}, 1.3f);
	}

	auto* Actor = GetWorld()->SpawnActor<ATowerDisplayPiece>(Ground, FRotator(0, Yaw, 0));
	if (!Actor) return nullptr;
	Actor->Kind = Kind;
	TowerModel::FModel Model{Actor, Shapes, Palette};
	if (Kind == "Walker" || Kind == "Listener" || Kind == "Distortion")
	{
		Actor->Joints.SetNum(TowerModel::JointCount);
		if (Kind == "Walker") Model.Walker();
		else if (Kind == "Listener") Model.Listener();
		else Model.Anomaly();
		Animate(Actor, 0, 0, 0);
	}
	else
	{
		Model.Props();
	}
	return Actor;
}

void UTowerPieces::Animate(AActor* Piece, float Seconds, float Speed, float Pulse, float RecoilCm)
{
	using namespace TowerModel;
	auto* Actor = Cast<ATowerDisplayPiece>(Piece);
	if (!IsValid(Actor) || Actor->Joints.IsEmpty()) return;
	const auto& J = Actor->Joints;
	const double T = Seconds;
	const double Breath = FMath::Sin(T * 2.6);
	const double Tremor = Pulse * FMath::Sin(T * 39.);
	if (Actor->Kind == "Walker")
	{
		const double Cycle = T * 8.;
		const double Swing = Speed * FMath::Sin(Cycle);
		const double Height = 85. + Breath - 4 * Swing * Swing - 6 * Pulse;
		J[Body]->SetRelativeLocationAndRotation({RecoilCm, 0, Height},
			FRotator(-10 - 4 * Speed - 17 * Pulse + 2 * Breath, -10 * Swing, 5 * Swing + 4 * Tremor));
		J[Head]->SetRelativeRotation(FRotator(20 + 6 * Breath, 11 * FMath::Sin(1.8 * T), 9 + 12 * Tremor));
		for (int32 I = 0; I < 2; ++I)
		{
			const double Side = I ? 1. : -1.;
			const double Reach = I ? 8 : -13;
			J[ArmL + I]->SetRelativeRotation(FRotator(
				Reach - 28 * Side * Swing + 58 * Pulse + 5 * Breath, 0, -Side * (10 + 8 * Pulse)));
			J[ElbowL + I]->SetRelativeRotation(FRotator(25 + 9 * Side * Swing + 8 * Tremor, 0, 0));

			// Solve the equal-length upper and lower legs to keep the support foot level.
			const double Forward = 29 * Side * Swing;
			const double Lift = 15 * Speed * FMath::Max(0., Side * FMath::Cos(Cycle));
			const double Drop = Height - 8 - Lift;
			const double ReachRatio = FMath::Sqrt(Forward * Forward + Drop * Drop) / 86.;
			const double Bend = FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1., ReachRatio)));
			const double Thigh = FMath::RadiansToDegrees(FMath::Atan2(Forward, Drop)) + Bend;
			J[HipL + I]->SetRelativeLocationAndRotation({RecoilCm, 10 * Side, Height}, FRotator(Thigh, 0, 0));
			J[KneeL + I]->SetRelativeRotation(FRotator(-2 * Bend, 0, 0));
			J[FootL + I]->SetRelativeRotation(FRotator(2 * Bend - Thigh, 0, 0));
		}
	}
	else if (Actor->Kind == "Listener")
	{
		J[Body]->SetRelativeLocationAndRotation({0, 0, 145 + 7 * Breath - 17 * Pulse},
			FRotator(-5 - 9 * Speed - 15 * Pulse, 4 * Tremor, 4 * FMath::Sin(T)));
		J[Head]->SetRelativeRotation(FRotator(9 * Breath, 22 * FMath::Sin(T * .9), 11 + 16 * Tremor));
		J[Crown]->SetRelativeRotation(FRotator(17 * Breath, 63 * T, 28 + 27 * Pulse));
		J[Orbit]->SetRelativeRotation(FRotator(-21, -42 * T, -32 * Breath));
		J[Belt]->SetRelativeRotation(FRotator(8, 30 * T, 11 * Breath));
		J[Belt]->SetRelativeScale3D(FVector(1. + Pulse * .65));
		for (int32 I = 0; I < 2; ++I)
		{
			const double S = I ? 1 : -1;
			J[ArmL + I]->SetRelativeRotation(FRotator(13 * S * Breath + 70 * Pulse, 0, -S * (23 + 19 * Pulse)));
			J[ElbowL + I]->SetRelativeRotation(FRotator(26 + 12 * Breath, 0, 17 * S));
		}
	}
	else
	{
		J[Body]->SetRelativeLocation({0, 0, 89 + 9 * Breath});
		J[Crown]->SetRelativeRotation(FRotator(64, 56 * T, 0));
		J[Orbit]->SetRelativeRotation(FRotator(-47, -37 * T, 18 * Breath));
		J[Belt]->SetRelativeRotation(FRotator(0, -24 * T, 12 * Breath));
	}
}
