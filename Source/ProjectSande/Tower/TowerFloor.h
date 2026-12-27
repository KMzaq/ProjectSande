#pragma once

#include "CoreMinimal.h"
#include "TowerFloorEncounter.h"
#include "TowerFloorPhone.h"
#include "TowerFloorSpace.h"
#include "TowerItems.h"

class UWorld;

enum class ETowerSpot { Loose, Crate, Drawer, Locked, Phone, Switch, Rift, Exit, Lift, Fixture };

enum class ETowerFixture { Cabinet, Cooler, Copier };

struct FTowerFixture
{
	FName Id;
	ETowerFixture Kind;
	FVector Origin;
	FVector Direction; // Unit vector along the floor. Facing and fall direction.
	FVector Approach; // Clear operating position, also the copier's audible source.
	FName Mesh = NAME_None; // None for the assembled copier.
};

// Immutable content. Runtime objects, opened containers, AI and rolls belong to a run.
struct FTowerPlacement
{
	ETowerSpot Type;
	FVector Ground;
	FName Shape = NAME_None; // A prop already present in the level needs no runtime model.
	TArray<ETowerItem> Loot = {};
	float Yaw = 0.f;
	FVector SoundOffset = FVector::ZeroVector;
};

struct FTowerDropZone
{
	// X and Y are sampled independently, in this order, even for a fixed point.
	FVector2f From;
	FVector2f To;
	FString LinkId = {};
	FVector LinkedPoint = FVector::ZeroVector; // Local override if a prepared link exists.
};

struct FTowerEventContext
{
	FVector Feet;
	float Distance;
	float Sanity;
	bool bInHall;
};

enum class ETowerIncident { Watcher, Call, Reflection, Intercom };

struct FTowerIncident
{
	ETowerIncident Kind;
	bool (*Eligible)(const FTowerEventContext&) = nullptr;
	FString Notice;
	float Distress;
	float Chance = 1.f; // Only reflection and intercom roll for occurrence.
	FVector Spawn = FVector::ZeroVector;
};

// Neutral defaults let a floor with just an exit run without references to the phone story.
struct FTowerFloorText
{
	FString Title = TEXT("TOWER");
	FString Badge = TEXT("T O W E R");
	FString Tagline = TEXT("낯선 곳에서 눈을 떴다.");
	FString Briefing = TEXT("주변을 살피고 물자를 챙기세요.");
	FString Objective = TEXT("출구까지 살아서 가세요.");
	FString Start = TEXT("출구를 찾아 이곳을 떠나자.");
	FString InitialGoal = TEXT("주변을 살피고 출구를 찾아라");
	FString SearchGoal = TEXT("출구를 찾아라");
	FString KnownGoal = TEXT("출구로 이동하라");
	FString RingGoal = TEXT("울리는 전화를 받거나 출구를 찾아라");
	FString BlockedGoal = TEXT("청취자를 지나갈 방법을 찾아라");
	FString LureGoal = TEXT("출구에서 먼 곳에 소리를 내라");
	FString EscapeGoal = TEXT("지금 출구로 이동하라");
	FString PhoneTitle = TEXT("수화기");
	FString PhoneClue = TEXT("전화 단서   /   소리를 내면 청취자가 움직인다.");
	FString Memo = TEXT("경비 일지  /  청취자는 소리만 좇는다.");
	FString Locked = TEXT("황동 열쇠가 필요하다.");
	FString KeyHint = TEXT("잠긴 서랍 곁에서 사용하자.");
	FString KeyDescription;
	FString LiftAction = TEXT("승강기 조사");
	FString LiftHint = TEXT("승강기는 멈췄다. 다른 출구를 찾아야 한다.");
	FString Bell = TEXT("비상벨이 울린다.");
	FString UnseenListener = TEXT("낯선 소리가 들린다.");
	FString WalkerAwake = TEXT("어딘가에서 움직이는 소리가 들린다.");
	FString ListenerMoved = TEXT("청취자가 소리를 따라 자리를 비웠다.");
	FString ExitBlocked = TEXT("청취자가 출구를 가로막고 있다.");
	FString ExitAction = TEXT("출구로");
	FString ExitTitle = TEXT("출구");
	FString ExitConfirm = TEXT("이 층을 떠나기");
	FString ClearTitle = TEXT("출구 도착");
	FString Cleared = TEXT("가까스로 이 층을 벗어났다.");
	FString Died = TEXT("주변이 다시 조용해졌다.");
};

struct FTowerFloor
{
	bool bPlayable = false;
	FTowerFloorSpace Space;
	FTowerFloorEncounter Encounter;
	FTowerFloorPhone Phone;
	FTowerFloorText Text;
	TArray<FTowerPlacement> Placements;
	TArray<FTowerFixture> Fixtures;
	TArray<FTowerDropZone> DropZones;
	TArray<ETowerItem> ExtraLoot;
	TArray<FTowerIncident> Incidents; // First eligible announcement wins this frame.
	TArray<FBox2D> Halls;
	FString PhoneRoom;
	FString WakeDoorAfterCall;

	FString ValidationError() const;
	bool IsHall(FVector At) const
	{
		return Halls.ContainsByPredicate([At](const FBox2D& Box) { return Box.IsInside(FVector2D(At)); });
	}
};

namespace TowerFloors
{
	// Each map opts in explicitly. Non-gameplay maps must never inherit a scenario.
	const FTowerFloor& Resolve(const UWorld* World);
	const FTowerFloor& ForPackage(const FString& PackageName);
	FTowerFloor Apartment();
	FTowerFloor Backrooms();
}
