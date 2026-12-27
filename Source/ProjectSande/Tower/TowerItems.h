#pragma once

#include "CoreMinimal.h"

enum class ETowerItem : uint8
{
	Lamp, Cell, Alarm, Recorder, Memo, Mirror, Aid, Calm, Key, Chalk, Scanner, None
};

struct FTowerItem
{
	const TCHAR* Kind;
	const TCHAR* Title;
	const TCHAR* Description;
	int32 Cost;
	bool bConsumed;
};

namespace TowerItems
{
	using E = ETowerItem;
	inline constexpr FTowerItem Items[] = {
		{TEXT("Lamp"), TEXT("손전등"), TEXT("순간적으로 강한 빛을 비춘다. 최대 거리 6.5 m. 사용 시 건전지 1개 소모."), 3, false},
		{TEXT("Cell"), TEXT("건전지"), TEXT("손전등에 쓰는 전원. 손전등을 켤 때 자동으로 소모된다."), 0, false},
		{TEXT("Alarm"), TEXT("알람시계"), TEXT("보이는 바닥에 놓으면 18초 동안 알람이 울린다. 한 번만 쓸 수 있다."), 3, true},
		{TEXT("Recorder"), TEXT("녹음기"), TEXT("보이는 바닥에 놓으면 녹음된 발소리를 15초 동안 재생한다. 한 번만 쓸 수 있다."), 3, true},
		{TEXT("Memo"), TEXT("경비 일지"), TEXT("경비원이 근무 중에 남긴 일지다. 읽은 내용은 탐색 기록에 남는다."), 0, false},
		{TEXT("Mirror"), TEXT("손거울"), TEXT("한 손에 들어오는 작은 거울이다. 가까이 있는 대상을 비춰 볼 수 있다."), 2, false},
		{TEXT("Aid"), TEXT("구급 상자"), TEXT("체력을 40 회복한다. 체력이 가득 차면 소모되지 않는다."), 3, true},
		{TEXT("Calm"), TEXT("진정제"), TEXT("정신력을 35 회복한다. 정신력이 가득 차면 소모되지 않는다."), 2, true},
		{TEXT("Key"), TEXT("황동 열쇠"), TEXT("잠긴 서랍 근처에서 사용한다. 서랍을 직접 조사해도 된다."), 2, true},
		{TEXT("Chalk"), TEXT("분필"), TEXT("시야 안의 바닥에 하얀 표식을 남긴다. 돌아오는 길을 표시할 수 있다."), 2, true},
		{TEXT("Scanner"), TEXT("월드스캔"), TEXT("반경 12m를 1초간 훑는다. 가려진 구조물과 사용 당시 적의 실루엣이 3초간 남는다. 일회용이다."), 2, true},
		{TEXT("None"), TEXT("빈칸"), TEXT(""), 0, false}
	};
	static_assert(UE_ARRAY_COUNT(Items) == int32(E::None) + 1);
	inline const FTowerItem& Info(E Id) { return Items[int32(Id)]; }
	inline bool Targeted(E Id) { return Id == E::Alarm || Id == E::Recorder || Id == E::Chalk; }
	inline constexpr int32 ThrowCost = 2;
	inline constexpr bool Recoverable(E Id)
	{
		return Id != E::None && Id != E::Chalk && Id != E::Alarm && Id != E::Recorder;
	}
	inline constexpr float LureSeconds(E Id) { return Id == E::Alarm ? 18.f : Id == E::Recorder ? 15.f : 0.f; }
	inline constexpr float ThrowNoise(E Id)
	{
		switch (Id)
		{
		case E::Alarm: case E::Recorder: return 3000.f;
		case E::Chalk: return 200.f;
		case E::Cell: case E::Key: return 600.f;
		case E::Lamp: case E::Mirror: case E::Scanner: return 500.f;
		case E::None: return 0.f;
		default: return 300.f;
		}
	}
}

struct FTowerStack
{
	ETowerItem Item = ETowerItem::None;
	int32 Count = 0;
};

struct FTowerPack
{
	static constexpr int32 Capacity = 8;
	FTowerStack Slots[Capacity];

	int32 Find(ETowerItem Item) const
	{
		for (int32 I = 0; I < Capacity; ++I)
			if (Slots[I].Item == Item) return I;
		return INDEX_NONE;
	}
	bool Has(ETowerItem Item) const { return Item != ETowerItem::None && Find(Item) != INDEX_NONE; }
	bool Add(ETowerItem Item)
	{
		if (Item == ETowerItem::None) return false;
		int32 Slot = Find(Item);
		if (Slot == INDEX_NONE) Slot = Find(ETowerItem::None);
		if (Slot == INDEX_NONE) return false;
		Slots[Slot].Item = Item;
		++Slots[Slot].Count;
		return true;
	}
	void Take(ETowerItem Item)
	{
		const int32 Slot = Find(Item);
		if (Slot != INDEX_NONE && Item != ETowerItem::None && --Slots[Slot].Count == 0)
			Slots[Slot].Item = ETowerItem::None;
	}
};
