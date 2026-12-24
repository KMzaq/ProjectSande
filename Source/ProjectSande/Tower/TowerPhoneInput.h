#pragma once

#include "CoreMinimal.h"

// The caller's words, not an inventory check. Only the conversation can accept an offer.
struct FTowerPhoneInput
{
	enum class EProof : uint8 { None, Memo, Mirror };

	EProof Proof = EProof::None;
	bool bOffer = false;
	bool bPromise = false;
	bool bDenied = false;
	bool bThreat = false;
	bool bApology = false;
	bool bAsksWay = false;
	bool bCare = false;
	bool bAmbiguous = false;
	bool bConfession = false;

	static FTowerPhoneInput Read(const FString& Text, EProof AskedAbout, const FString& ExitLabel);
	static EProof AskedProof(const FString& Line);
};
