#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace TowerSpace
{
	// Centimetres relative to the entrance, positive X into the room.
	class FRoomBuilder
	{
	public:
		explicit FRoomBuilder(AActor& InRoot) : Root(InRoot) {}
		void Part(FVector Center, FVector Size, const TCHAR* Material, bool bSolid = false,
			float Yaw = 0.f, const TCHAR* Shape = TEXT("cube"));
		void Wall(double X, double Y, double Width, double Depth);
		void Floor(double Depth, double Width);
		void Lamp(FVector Center, const TCHAR* Hex, float Intensity, float Radius);
		bool IsComplete() const { return bComplete; }

	private:
		AActor& Root;
		bool bComplete = true;
		void Mesh(FVector Center, FVector Size, const TCHAR* Material, bool bSolid, float Yaw,
			const TCHAR* Shape, FName Tag);
	};

	void Furnish104(FRoomBuilder& B);
	struct FLink;
	bool Prepare104(UWorld* World, const FVector& DoorCenter, FLink& Link);
}
