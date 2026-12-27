#pragma once

#include "CoreMinimal.h"
#include "TowerFloor.h"

class AActor;
class UStaticMeshComponent;

struct FTowerPropPreview
{
	bool bValid = false;
	bool bConfirm = false;
	bool bVisibleHit = false;
	FString Reason;
	FString Effect;
	TArray<FVector> Points;
	FVector End = FVector::ZeroVector;
	float Noise = 0.f;
	float Radius = 0.f;
	FVector2D Extent = FVector2D::ZeroVector;
	int32 Cost = 0;
};

struct FTowerFlight
{
	ETowerItem Item = ETowerItem::None;
	TWeakObjectPtr<AActor> Model;
	TArray<FVector> Arc;
	float Time = 0;
	float Duration = 0;
	int32 Reached = 0;
};

struct FTowerLiveFixture
{
	const FTowerFixture* Def = nullptr;
	int32 Spot = INDEX_NONE;
	TWeakObjectPtr<AActor> Original;
	TWeakObjectPtr<UStaticMeshComponent> Light;
	TWeakObjectPtr<UStaticMeshComponent> Paper;
	FBox2D Obstacle = FBox2D(ForceInit);
	TOptional<FVector> Water;
};

struct FTowerTip
{
	int32 Spot = INDEX_NONE;
	TWeakObjectPtr<AActor> Falling;
	TWeakObjectPtr<AActor> Spill;
	FVector Pivot = FVector::ZeroVector;
	FTransform Start = FTransform::Identity;
	FVector Eject = FVector::ZeroVector;
	bool bHit = false;
	float Age = 0.f;
};

namespace TowerProps
{
	inline constexpr double SpillRadius = 150.;
	inline constexpr double ThrowRadius = 5.;
	inline constexpr double MinThrow = 50., MaxThrow = 600.;

	inline void Arc(FVector Hand, FVector End, TArray<FVector>& Out)
	{
		// Horizontal slope is constant. The maximum vertical slope is at an endpoint.
		const double MaxSlope = FMath::Abs(End.Z - Hand.Z) + 320.;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(
			FMath::Sqrt(FVector::DistSquared2D(Hand, End) + MaxSlope * MaxSlope) / 15.));
		Out.Reset(Steps + 1);
		for (int32 I = 0; I <= Steps; ++I)
		{
			const double T = double(I) / Steps;
			Out.Add(FMath::Lerp(Hand, End, T) + FVector(0., 0., 320. * T * (1. - T)));
		}
	}

	inline bool Intersects(FVector A, FVector B, const FBox2D& Box)
	{
		double Low = 0., High = 1.;
		for (int32 Axis : {0, 1})
		{
			const double Length = B[Axis] - A[Axis];
			if (FMath::Abs(Length) < 1.e-8)
			{
				if (A[Axis] < Box.Min[Axis] || A[Axis] > Box.Max[Axis]) return false;
				continue;
			}
			const double First = (Box.Min[Axis] - A[Axis]) / Length;
			const double Last = (Box.Max[Axis] - A[Axis]) / Length;
			Low = FMath::Max(Low, FMath::Min(First, Last));
			High = FMath::Min(High, FMath::Max(First, Last));
			if (Low > High) return false;
		}
		return true;
	}
}
