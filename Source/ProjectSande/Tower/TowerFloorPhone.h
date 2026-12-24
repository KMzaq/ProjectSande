#pragma once

#include "CoreMinimal.h"

// Public setting and local line substitutions for one floor's telephone.
// Keep the exit mechanic out of Context, which goes into the model prompt.
struct FTowerFloorPhone
{
	FString Context = TEXT("낯선 층");
	FString Receiver = TEXT("전화실");
	FString MemoRoom = TEXT("기록실");
	FString Exit = TEXT("출구");
	bool bTeam103 = false;
	// Game-authored hint for a custom layout. Never sent to the model as a persona.
	FString ClueOverride;

	static FTowerFloorPhone Unanswered();

	// The hosted endpoint has a fixed scenario. Customizing even a copy of
	// that scenario must not transmit another floor's dialogue to it.
	bool SupportsRelay() const { return bTeam103 && IsUnanswered(); }

	FString Localize(FString Line) const
	{
		const bool bOriginal = IsUnanswered();
		Line.ReplaceInline(TEXT("{Receiver}"), *Receiver);
		Line.ReplaceInline(TEXT("{MemoRoom}"), *MemoRoom);
		Line.ReplaceInline(TEXT("{Exit}"), *Exit);
		Line.ReplaceInline(TEXT("{At}"), bOriginal ? TEXT("") : TEXT("에서 받으셨"));
		Line.ReplaceInline(TEXT("{Place}"), bOriginal ? TEXT("그 집") : TEXT("거기"));
		Line.ReplaceInline(TEXT("{Go}"), bOriginal ? TEXT("내려가") : TEXT("나가"));
		return Line;
	}

private:
	bool IsUnanswered() const
	{
		static const FTowerFloorPhone Original = Unanswered();
		return Context == Original.Context && Receiver == Original.Receiver && MemoRoom == Original.MemoRoom
			&& Exit == Original.Exit && ClueOverride.IsEmpty();
	}
};
