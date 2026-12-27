#include "WorldScanComponent.h"

#include "BatchedElements.h"
#include "CanvasTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GlobalRenderResources.h"

namespace WorldScan
{
	static bool Reached(FVector Ground, FVector Origin, float Radius)
	{
		return FVector::DistSquared2D(Ground, Origin) <= FMath::Square(double(Radius));
	}

	static void BoxCorners(FVector (&Points)[8], const FTransform& Pose, FVector HalfSize)
	{
		for (int32 I = 0; I < 8; ++I)
		{
			Points[I] = Pose.TransformPosition(FVector(
				(I & 1) ? HalfSize.X : -HalfSize.X, (I & 2) ? HalfSize.Y : -HalfSize.Y, (I & 4) ? HalfSize.Z : -HalfSize.Z));
		}
	}

	// A horizontal scan line through a projected part. Crossing edges give
	// the visible span even if the camera has rotated since the snapshot.
	static bool ScanSpan(const FVector (&Points)[8], double Y, double& Left, double& Right)
	{
		Left = TNumericLimits<double>::Max();
		Right = -Left;
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector& A = Points[I];
			for (int32 K : {1, 2, 4})
			{
				if (I & K) continue;
				const FVector& B = Points[I | K];
				if ((A.Y > Y) == (B.Y > Y)) continue;
				const double X = FMath::Lerp(A.X, B.X, (Y - A.Y) / (B.Y - A.Y));
				Left = FMath::Min(Left, X);
				Right = FMath::Max(Right, X);
			}
		}
		return Left < Right;
	}

	// Intersect against a vertical cylinder, even with both endpoints outside.
	static bool ClipScan(FVector& A, FVector& B, const FVector& Center, double Radius)
	{
		const FVector2D V(B - A), P(A - Center);
		const double Q = V.SizeSquared(), C = P.SizeSquared() - Radius * Radius;
		if (Q < 1.e-8) return C <= 0.;
		const double D = FVector2D::DotProduct(P, V);
		const double Disc = D * D - Q * C;
		if (Disc < 0.) return false;
		const double Root = FMath::Sqrt(Disc);
		const double Lo = FMath::Max(0., (-D - Root) / Q);
		const double Hi = FMath::Min(1., (-D + Root) / Q);
		if (Lo >= Hi) return false;
		const FVector End = B;
		B = FMath::Lerp(A, End, Hi);
		A = FMath::Lerp(A, End, Lo);
		return true;
	}

	// Canvas line items discard alpha. Submit all translucent quads in the same
	// coordinate system so a rotated canvas transform isn't needed per edge.
	static void Stroke(FBatchedElements& Batch, FHitProxyId Hit, FVector2D A, FVector2D B,
		FVector2D Normal, FLinearColor Color)
	{
		auto Vertex = [&](FVector2D P)
		{
			return Batch.AddVertexf(FVector4f(float(P.X), float(P.Y), 0.f, 1.f), FVector2f::ZeroVector, Color, Hit);
		};
		const int32 V0 = Vertex(A - Normal);
		const int32 V1 = Vertex(B - Normal);
		const int32 V2 = Vertex(B + Normal);
		const int32 V3 = Vertex(A + Normal);
		Batch.AddTriangle(V0, V1, V2, GWhiteTexture, SE_BLEND_Translucent);
		Batch.AddTriangle(V0, V2, V3, GWhiteTexture, SE_BLEND_Translucent);
	}
}

double UWorldScanComponent::Elapsed() const
{
	if (Start < 0. || !GetWorld()) return -1.;
	return (PausedAt >= 0. ? PausedAt : GetWorld()->GetTimeSeconds()) - Start;
}

bool UWorldScanComponent::IsScanning() const
{
	const double Time = Elapsed();
	return Time >= 0. && Time < Sweep + Hold;
}

void UWorldScanComponent::SetScanPaused(bool bPaused)
{
	if (bPaused == (PausedAt >= 0.) || !IsScanning()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (bPaused) PausedAt = Now;
	else
	{
		Start += Now - PausedAt;
		PausedAt = -1.;
	}
}

void UWorldScanComponent::CancelScan()
{
	Start = PausedAt = -1.;
	Edges.Reset();
	Monsters.Reset();
}

void UWorldScanComponent::RemoveScannedBox(const FBox& PreviousBounds)
{
	if (!IsScanning() || !PreviousBounds.IsValid) return;
	const FBox Box = PreviousBounds.ExpandBy(.5);
	Edges.RemoveAll([&Box](const FSegment& Edge)
	{
		return Box.IsInsideOrOn(Edge.A) && Box.IsInsideOrOn(Edge.B);
	});
}

void UWorldScanComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelScan();
	Super::EndPlay(EndPlayReason);
}

bool UWorldScanComponent::StartScan(FVector Center)
{
	UWorld* World = GetWorld();
	if (!World || IsScanning() || Center.ContainsNaN() || !FMath::IsFinite(RadiusCm) || RadiusCm <= 0.f ||
		!FMath::IsFinite(SweepSeconds) || !FMath::IsFinite(HoldSeconds)) return false;
	Origin = Center;
	Range = RadiusCm;
	Sweep = FMath::Max(.05f, SweepSeconds);
	Hold = FMath::Max(0.f, HoldSeconds);
	Start = World->GetTimeSeconds();
	PausedAt = -1.;
	Edges.Reset();
	Monsters.Reset();
	if (TargetTag.IsNone()) return true;

	static const FName Excluded(TEXT("NoScan"));
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (*It == GetOwner() || It->ActorHasTag(Excluded)) continue;
		const bool bTagged = It->ActorHasTag(TargetTag);
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (!Mesh->IsRegistered() || !Mesh->GetStaticMesh() || Mesh->ComponentHasTag(Excluded)) continue;
			if (!bTagged && !Mesh->ComponentHasTag(TargetTag)) continue;
			const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
			auto Record = [&](FTransform Transform)
			{
				Transform.SetLocation(Transform.TransformPosition(Box.GetCenter()));
				AddScanBox(Transform, Box.GetExtent());
			};
			if (auto* Instances = Cast<UInstancedStaticMeshComponent>(Mesh))
			{
				FTransform Transform;
				for (int32 I = 0; I < Instances->GetInstanceCount(); ++I)
					if (Instances->GetInstanceTransform(I, Transform, true)) Record(Transform);
			}
			else Record(Mesh->GetComponentTransform());
		}
	}
	return true;
}

bool UWorldScanComponent::HasMonsterAt(FVector Position) const
{
	return IsScanning() && Monsters.ContainsByPredicate([Position](const FMonster& Snapshot)
	{
		return FVector::DistSquared2D(Snapshot.Ground, Position) <= 1.;
	});
}

bool UWorldScanComponent::AddMonsterSnapshot(const AActor& Monster)
{
	const FVector At = Monster.GetActorLocation();
	if (!IsScanning() || Monster.GetWorld() != GetWorld() || At.ContainsNaN() ||
		!WorldScan::Reached(At, Origin, Range)) return false;

	FMonster& Snapshot = Monsters.AddDefaulted_GetRef();
	Snapshot.Ground = At;
	TInlineComponentArray<UStaticMeshComponent*> Parts(&Monster);
	Snapshot.Parts.Reserve(Parts.Num());
	for (const UStaticMeshComponent* Mesh : Parts)
	{
		if (!Mesh->IsRegistered() || !Mesh->GetStaticMesh() || !Mesh->IsVisible() ||
			Mesh->ComponentHasTag(TEXT("NoScan"))) continue;
		const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
		FTransform Pose = Mesh->GetComponentTransform();
		Pose.SetLocation(Pose.TransformPosition(Box.GetCenter()));
		WorldScan::BoxCorners(Snapshot.Parts.AddDefaulted_GetRef().Corners, Pose, Box.GetExtent());
	}
	return true;
}

void UWorldScanComponent::AddScanBox(FTransform BoxTransform, FVector HalfSize)
{
	if (!IsScanning() || !BoxTransform.IsValid() || HalfSize.ContainsNaN() || HalfSize.GetMin() < 0.) return;
	const double Bound = (HalfSize * BoxTransform.GetScale3D()).Size();
	if (FVector::DistSquared2D(BoxTransform.GetLocation(), Origin) > FMath::Square(Range + Bound)) return;

	FVector Points[8];
	WorldScan::BoxCorners(Points, BoxTransform, HalfSize);
	for (int32 I = 0; I < 8; ++I)
	{
		for (int32 K : {1, 2, 4})
		{
			if (I & K) continue;
			FVector A = Points[I], B = Points[I | K];
			if (!A.Equals(B) && WorldScan::ClipScan(A, B, Origin, Range)) Edges.Add(FSegment{A, B});
		}
	}
}

void UWorldScanComponent::DrawScan(AHUD* HUD)
{
	if (!IsValid(HUD) || !IsScanning()) return;
	// The Blueprint HUD path has no access to AHUD's protected Canvas.
	if (!Pixel)
	{
		const uint8 White[] = {255, 255, 255, 255};
		Pixel = UTexture2D::CreateTransient(1, 1, PF_B8G8R8A8, NAME_None, MakeConstArrayView64(White));
	}
	if (Pixel && Pixel->GetResource()) DrawInternal(nullptr, HUD);
}

void UWorldScanComponent::DrawScanOnCanvas(UCanvas* Canvas)
{
	if (!Canvas || !Canvas->Canvas || !GWhiteTexture || !IsScanning()) return;
	DrawInternal(Canvas, nullptr);
}

void UWorldScanComponent::DrawInternal(UCanvas* Canvas, AHUD* HUD) const
{
	const float Time = float(Elapsed());
	const bool bSweeping = Time < Sweep;
	const float Radius = bSweeping ? Range * (Time / Sweep) : Range;
	if (Radius <= 0.f) return;
	const float Alpha = FMath::Clamp((Sweep + Hold - Time) / FMath::Min(.65f, Sweep + Hold), 0.f, 1.f);
	int32 Width = 0, Height = 0;
	FBatchedElements* Batch = nullptr;
	if (Canvas)
	{
		Width = Canvas->SizeX;
		Height = Canvas->SizeY;
		Batch = Canvas->Canvas->GetBatchedElements(FCanvas::ET_Triangle, nullptr, GWhiteTexture, SE_BLEND_Translucent);
	}
	else if (APlayerController* PC = HUD->GetOwningPlayerController()) PC->GetViewportSize(Width, Height);

	auto Project = [&](FVector Point) { return Canvas ? Canvas->Project(Point) : HUD->Project(Point); };
	auto ScreenLine = [&](FVector X, FVector Y, float Opacity, float Thickness, bool bMonster)
	{
		if (X.Z <= 0. || Y.Z <= 0. || X.ContainsNaN() || Y.ContainsNaN()) return;
		if (FMath::Max(X.X, Y.X) < -4. || FMath::Max(X.Y, Y.Y) < -4. ||
			(Width > 0 && FMath::Min(X.X, Y.X) > Width + 4.) ||
			(Height > 0 && FMath::Min(X.Y, Y.Y) > Height + 4.)) return;
		const FVector2D Delta(Y - X);
		const double Length = Delta.Size();
		if (Length < .25) return;
		const FVector2D Normal = FVector2D(-Delta.Y, Delta.X) / Length;
		auto Stroke = [&](float Size, FLinearColor Tint)
		{
			if (Batch)
			{
				WorldScan::Stroke(*Batch, Canvas->Canvas->GetHitProxyId(), FVector2D(X), FVector2D(Y),
					Normal * (.5 * Size), Tint);
			}
			else if (HUD)
			{
				const float Angle = float(FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)));
				HUD->DrawTexture(Pixel, float(X.X), float(X.Y) - Size * .5f, float(Length), Size, 0, 0, 1, 1, Tint,
					BLEND_Translucent, 1.f, false, Angle, FVector2D(0, .5));
			}
		};
		const float Fade = Opacity * Alpha;
		if (!bReducedEffects)
			Stroke(Thickness + 4.f, bMonster ? FLinearColor(1.f, .025f, .01f, .09f * Fade)
				: FLinearColor(0.f, .55f, .75f, .12f * Fade));
		Stroke(Thickness, bMonster ? FLinearColor(1.f, .115f, .06f, Fade) : FLinearColor(.09f, 1.f, .82f, Fade));
	};
	auto Line = [&](FVector A, FVector B, float Opacity, float Thickness)
	{
		ScreenLine(Project(A), Project(B), Opacity, Thickness, false);
	};

	for (const FSegment& Edge : Edges)
	{
		FVector A = Edge.A, B = Edge.B;
		if (bSweeping && !WorldScan::ClipScan(A, B, Origin, Radius)) continue;
		Line(A, B, .83f, 1.6f);
		if (!bReducedEffects && FMath::Abs(A.Z - B.Z) > 40. && FVector::DistSquared2D(A, B) < 1.)
		{
			const FVector P = FMath::Lerp(A, B, FMath::Frac(Time * 1.6f));
			const FVector D(6. + 3. * FMath::Sin(32. * Time + P.Y), 0, 0);
			if (FVector::Dist2D(P, Origin) + D.X <= Radius) Line(P - D, P + D, .9f, 2.f);
		}
	}

	constexpr int32 Sides = 160;
	FVector Previous(1., 0., 0.);
	for (int32 I = 0; I < Sides; ++I)
	{
		const double Rad = (I + 1) * UE_DOUBLE_TWO_PI / Sides;
		const FVector Next(FMath::Cos(Rad), FMath::Sin(Rad), 0.);
		if (bSweeping || I % 5 < 3)
			Line(Origin + Previous * Radius, Origin + Next * Radius, bSweeping ? 1.f : .33f, 2.f);
		if (!bReducedEffects && bSweeping && Radius > 35.f && I % 7 < 4)
		{
			const float Trail = Radius - 22.f + 10.f * FMath::Sin(I + FMath::FloorToFloat(Time * 22.f));
			Line(Origin + Previous * Trail, Origin + Next * Trail, .5f, 1.f);
		}
		Previous = Next;
	}

	// Reveal each whole silhouette when the sweep reaches its feet. The
	// diamond locates the snapshot even for floating or very small models.
	const double Pitch = FMath::Max(2., Height / 360.);
	for (const FMonster& Monster : Monsters)
	{
		if (!WorldScan::Reached(Monster.Ground, Origin, Radius)) continue;
		const FVector X(49., 0., 0.), Y(0., 49., 0.);
		for (double Side : {-1., 1.})
		{
			const FVector Tip = Project(Monster.Ground + X * Side);
			ScreenLine(Tip, Project(Monster.Ground + Y), .95f, 2.f, true);
			ScreenLine(Tip, Project(Monster.Ground - Y), .95f, 2.f, true);
		}
		for (const FPart& Part : Monster.Parts)
		{
			FVector Corners[8];
			double Top = Height, Bottom = 0.;
			bool bProjected = true;
			for (int32 I = 0; I < 8; ++I)
			{
				Corners[I] = Project(Part.Corners[I]);
				if (Corners[I].Z <= 0. || Corners[I].ContainsNaN()) { bProjected = false; break; }
				Top = FMath::Min(Top, Corners[I].Y);
				Bottom = FMath::Max(Bottom, Corners[I].Y);
			}
			if (!bProjected) continue;
			Top = FMath::CeilToDouble(FMath::Max(Top, 0.) / Pitch) * Pitch;
			Bottom = FMath::Min(Bottom, double(Height));
			for (double Row = Top; Row < Bottom; Row += Pitch)
			{
				double Left, Right;
				if (WorldScan::ScanSpan(Corners, Row, Left, Right))
					ScreenLine({Left, Row, 1.}, {Right, Row, 1.}, .94f, float(Pitch * .72), true);
			}
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldScanMonsterTest, "ScanLab.MonsterSilhouette",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldScanMonsterTest::RunTest(const FString&)
{
	const FVector Center(100., 50., 0.), At(1300., 50., 120.);
	TestFalse(TEXT("Wait for the wavefront"), WorldScan::Reached(At, Center, 1199.f));
	TestTrue(TEXT("Include the horizontal range limit"), WorldScan::Reached(At, Center, 1200.f));
	TestFalse(TEXT("Exclude a target past the limit"), WorldScan::Reached(At + FVector(1., 0., 0.), Center, 1200.f));

	FVector Corners[8];
	WorldScan::BoxCorners(Corners, FTransform(FRotator(0., 90., 0.), Center), FVector(10., 20., 30.));
	double Left, Right;
	TestTrue(TEXT("A rotated part occupies the projected scan line"),
		WorldScan::ScanSpan(Corners, 50., Left, Right) &&
		FMath::IsNearlyEqual(Left, 80., .001) && FMath::IsNearlyEqual(Right, 120., .001));
	TestFalse(TEXT("No silhouette outside the part"), WorldScan::ScanSpan(Corners, 61., Left, Right));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldScanRangeTest, "ScanLab.Range",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldScanRangeTest::RunTest(const FString&)
{
	FVector A(-2000, 0, 0), B(2000, 0, 0);
	TestTrue(TEXT("Long wall"), WorldScan::ClipScan(A, B, FVector::ZeroVector, 1200.));
	TestTrue(TEXT("Both ends clipped"), A.Equals({-1200, 0, 0}) && B.Equals({1200, 0, 0}));
	A = FVector(1300, 0, 0);
	B = FVector(1300, 0, 200);
	TestFalse(TEXT("Outside"), WorldScan::ClipScan(A, B, FVector::ZeroVector, 1200.));
	TestTrue(TEXT("Vertical edge on boundary"), WorldScan::ClipScan(A, B, FVector(100, 0, 0), 1200.));
	TestTrue(TEXT("Height preserved"), A.Z == 0. && B.Z == 200.);

	A = FVector(300, 0, 20);
	B = FVector(300, 400, 100);
	TestTrue(TEXT("Offset center and sloped edge"), WorldScan::ClipScan(A, B, FVector(300, 100, 0), 100.));
	TestTrue(TEXT("Partial segment"), A.Equals({300, 0, 20}) && B.Equals({300, 200, 60}));
	A = FVector(-60, 100, 0);
	B = FVector(60, 100, 0);
	TestFalse(TEXT("Tangent has no drawable length"), WorldScan::ClipScan(A, B, FVector::ZeroVector, 100.));
	return true;
}
#endif
