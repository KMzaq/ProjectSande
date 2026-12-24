#pragma once

#include "CoreMinimal.h"
#include "TowerFloorPhone.h"
#include "TowerPhoneInput.h"

// Run-local memory. Preparing a turn has no side effects, even if the call
// is cancelled or retried. Only a delivered answer can commit a turn.
struct FTowerConversation
{
	using EProof = FTowerPhoneInput::EProof;
	enum class EVoice : uint8 { Neighbor, Guarded, Aloof, Mocking };
	enum class EBeat : uint8 { Talk, Withhold, Laugh, Share, Clarify, Warn, Apology, Intrusion };
	enum class EGift : uint8 { None, Pending, Bag, Floor };

	struct FTurn
	{
		FTowerPhoneInput Input;
		EProof Verified = EProof::None;
		EBeat Beat = EBeat::Talk;
	};

	FString Begin(int32 Seed, bool bHasMemo, bool bHasMirror, const FTowerFloorPhone& InPhone = FTowerFloorPhone::Unanswered());
	FTurn Prepare(const FString& Question) const;
	void Commit(const FTurn& Turn, const FString& Question, const FString& Intent, const FString& Spoken);
	void RecordGift(bool bInBag);

	const TCHAR* VoiceId() const;
	FString Direction(const FTurn& Turn, bool bTeam) const;
	FString Fallback(const FTurn& Turn) const;
	FString ClueLine() const;
	bool AcceptReply(const FTurn& Turn, FString& Reply, bool bTeam) const;

	FTowerFloorPhone Location;
	EVoice Voice = EVoice::Guarded;
	EGift Gift = EGift::None;
	int32 Trust = 0;
	int32 Exchanges = 0;
	int32 Calls = 0;
	bool bWarned = false;
	bool bClue = false;
	bool bIntrusion = false;

private:
	bool bMemo = false;
	bool bMirror = false;
	bool bShownMemo = false;
	bool bShownMirror = false;
	bool bHeardWish = false;
	bool bForgiven = false;
	bool bWary = false;
	EProof AskedAbout = EProof::None;
	EProof Promised = EProof::None;
	FString LastGesture;
};
