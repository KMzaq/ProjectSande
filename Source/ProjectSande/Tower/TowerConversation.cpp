#include "TowerConversation.h"
#include "TowerPhoneVoices.h"

namespace TowerDialogue
{
	bool Has(const FString& Text, std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* Word : Words)
			if (Text.Contains(Word)) return true;
		return false;
	}

	FString GestureKey(const FString& Question)
	{
		FString Key;
		for (TCHAR C : Question)
			if (!FChar::IsWhitespace(C) && !FChar::IsPunct(C)) Key.AppendChar(FChar::ToLower(C));
		return Key;
	}
}

const TCHAR* FTowerConversation::VoiceId() const
{
	return TowerPhoneVoices::Get(Voice).Id;
}

FString FTowerConversation::Begin(int32 Seed, bool bHasMemo, bool bHasMirror, const FTowerFloorPhone& InPhone)
{
	Location = InPhone;
	Voice = static_cast<EVoice>(uint32(Seed) % UE_ARRAY_COUNT(TowerPhoneVoices::Profiles));
	bMemo = bHasMemo;
	bMirror = bHasMirror;
	const auto& Profile = TowerPhoneVoices::Get(Voice);
	const TCHAR* Line = Profile.Greeting;
	if (++Calls > 1)
	{
		if (bWarned) Line = Profile.AfterWarning;
		else if (Promised == EProof::Memo) Line = Profile.bPolite ? TEXT("아까 가져오겠다는 일지는 찾았어요?") : TEXT("아까 약속한 일지는 찾았어?");
		else if (Promised == EProof::Mirror) Line = Profile.bPolite ? TEXT("약속한 손거울은 가져오셨어요?") : TEXT("약속한 손거울은 가져왔어?");
		else if (bForgiven) Line = Profile.AfterApology;
		else if (bHeardWish && Voice == EVoice::Mocking) Line = TEXT("…아까 그 말, 아직도 진심이야?");
		else if (bClue) Line = Profile.bPolite ? TEXT("아직 거기 계세요? 아까 알려 드린 건 기억하시죠?")
			: TEXT("아직 거기야? 아까 한 얘기 벌써 잊었어?");
		else Line = Profile.Return;
	}
	const FString Greeting = Location.Localize(Line);
	AskedAbout = FTowerPhoneInput::AskedProof(Greeting);
	return Greeting;
}

FTowerConversation::FTurn FTowerConversation::Prepare(const FString& Question) const
{
	FTurn Turn;
	Turn.Input = FTowerPhoneInput::Read(Question, AskedAbout, Location.Exit);
	const FTowerPhoneInput& Input = Turn.Input;
	const auto& Profile = TowerPhoneVoices::Get(Voice);
	if (Input.bThreat) Turn.Beat = bWarned ? EBeat::Intrusion : EBeat::Warn;
	else if (bWarned) Turn.Beat = Input.bApology ? EBeat::Apology : EBeat::Withhold;
	else if (Input.bPromise) Turn.Beat = EBeat::Talk;
	else if (Input.Proof != EProof::None && !Input.bDenied && Input.bOffer)
	{
		if (Input.Proof == EProof::Memo ? bMemo : bMirror)
		{
			Turn.Verified = Input.Proof;
			Turn.Beat = EBeat::Share;
		}
		else Turn.Beat = EBeat::Withhold;
	}
	else if (Input.Proof != EProof::None && !Input.bDenied && !Input.bAsksWay)
		Turn.Beat = EBeat::Clarify;
	else if (Input.bConfession && Voice == EVoice::Mocking && !bHeardWish)
		Turn.Beat = EBeat::Share;
	else if (Input.bAsksWay && (bClue || Trust >= Profile.TrustToHelp))
		Turn.Beat = EBeat::Share;
	else if (Voice == EVoice::Mocking && !Trust && (Input.bAsksWay || Exchanges % 3 == 0))
		Turn.Beat = EBeat::Laugh;
	else if (Input.bAsksWay || (Voice == EVoice::Aloof && !Trust && Exchanges % 2 == 0))
		Turn.Beat = EBeat::Withhold;
	return Turn;
}

void FTowerConversation::Commit(const FTurn& Turn, const FString& Question, const FString& Intent, const FString& Spoken)
{
	++Exchanges;
	AskedAbout = FTowerPhoneInput::AskedProof(Spoken);
	if (Turn.Beat == EBeat::Warn || Turn.Beat == EBeat::Intrusion)
	{
		bIntrusion = Turn.Beat == EBeat::Intrusion;
		bWarned = true;
		bForgiven = false;
		bWary = true;
		Trust = 0;
		return;
	}
	if (Turn.Beat == EBeat::Apology)
	{
		bWarned = false;
		bForgiven = true;
		return;
	}
	if (bWarned || Turn.Beat == EBeat::Clarify) return;

	const auto& Input = Turn.Input;
	if (Input.bPromise) Promised = Input.Proof;
	if (Turn.Verified != EProof::None && Turn.Verified == Promised) Promised = EProof::None;
	bHeardWish |= Input.bConfession;
	if (Turn.Beat == EBeat::Share)
	{
		bClue = true;
		bShownMemo |= Turn.Verified == EProof::Memo;
		bShownMirror |= Turn.Verified == EProof::Mirror;
		// A first confession can earn advice. Only proof or established trust earns a recorder.
		if (Gift == EGift::None && (Turn.Verified != EProof::None || Trust >= 2)) Gift = EGift::Pending;
	}
	if (Input.bOffer && Turn.Verified == EProof::None)
	{
		bWary = true;
		return;
	}
	if (Input.bAmbiguous || Input.bDenied) return;
	if (Intent == TEXT("rude"))
	{
		bWary = true;
		Trust = FMath::Max(0, Trust - 1);
	}
	else if (Input.bCare || (Intent == TEXT("care") && !Input.bAsksWay))
	{
		const FString Gesture = TowerDialogue::GestureKey(Question);
		if (!Gesture.IsEmpty() && Gesture != LastGesture)
		{
			LastGesture = Gesture;
			bWary = false;
			Trust = FMath::Min(2, Trust + 1);
		}
	}
}

void FTowerConversation::RecordGift(bool bInBag)
{
	if (Gift == EGift::Pending) Gift = bInBag ? EGift::Bag : EGift::Floor;
}

FString FTowerConversation::Direction(const FTurn& Turn, bool bTeam) const
{
	// Both paths select the same scoped facts. The relay accepts only closed
	// ASCII tags, never instructions, identifiers or raw memory in a header.
	FString Line = bTeam ? FString(TEXT("v2")) : Location.Localize(TowerPhoneVoices::Get(Voice).Persona);
	auto Fact = [&](const TCHAR* Tag, const TCHAR* Description)
	{
		Line += bTeam ? TEXT(",") : TEXT(" ");
		Line += bTeam ? Tag : Description;
	};
	if (Calls > 1) Fact(TEXT("returning"), TEXT("다시 전화가 왔다."));
	if (bWarned) Fact(TEXT("warned"), TEXT("이미 경고했다. 아직 사과를 기다린다."));
	else if (bForgiven) Fact(TEXT("forgiven"), TEXT("전에 사과를 받아들였다."));
	if (bWary) Fact(TEXT("wary"), TEXT("상대를 경계한다."));
	else if (Trust >= 2) Fact(TEXT("trusting"), TEXT("상대를 전보다 신뢰한다."));
	else if (Trust || bHeardWish) Fact(TEXT("curious"), TEXT("상대의 이야기에 흥미가 생겼다."));
	if (bShownMemo) Fact(TEXT("memo"), TEXT("상대가 일지를 제시한 적이 있다."));
	if (bShownMirror) Fact(TEXT("mirror"), TEXT("상대가 손거울을 제시한 적이 있다."));
	if (bHeardWish) Fact(TEXT("confession"), TEXT("상대의 소망이나 후회를 들은 적이 있다."));
	if (Promised == EProof::Memo) Fact(TEXT("promised_memo"), TEXT("전에 일지를 가져오겠다고 약속했다. 약속은 소지 증거가 아니다."));
	if (Promised == EProof::Mirror) Fact(TEXT("promised_mirror"), TEXT("전에 손거울을 가져오겠다고 약속했다. 약속은 소지 증거가 아니다."));
	if (Gift == EGift::Bag) Fact(TEXT("bag"), TEXT("지난 통화가 끝난 뒤 상대의 가방에 녹음기가 생겼다."));
	if (Gift == EGift::Floor) Fact(TEXT("floor"), TEXT("지난 통화가 끝난 뒤 상대의 발밑에 녹음기가 놓였다."));
	if (Turn.Verified == EProof::Memo) Fact(TEXT("offered_memo"), TEXT("지금 상대가 경비 일지를 제시했다."));
	else if (Turn.Verified == EProof::Mirror) Fact(TEXT("offered_mirror"), TEXT("지금 상대가 손거울을 제시했다."));
	else if (Turn.Input.bOffer && !bWarned) Fact(TEXT("unverified"), TEXT("이번 소지 주장은 미확인이다. 거짓이라고 단정하지 마라."));
	if (Turn.Input.bConfession) Fact(TEXT("wish"), TEXT("상대가 방금 마지막 소망이나 후회를 고백했다."));
	if (bTeam) return Line;
	switch (Turn.Beat)
	{
	case EBeat::Withhold:
		return Line + TEXT(" 이번엔 거절하거나 필요한 것 한 가지만 되물어라. 조언이나 단서는 숨겨라.");
	case EBeat::Laugh:
		return Line + TEXT(" 웃으며 질문을 무시해라. 웃음만으로도 좋다. 조언이나 단서는 숨겨라.");
	case EBeat::Share:
		return Line + TEXT(" 거래에 응한다. 게임이 단서를 이어 붙인다. 응하는 도입 대사만 24자 이내로 써라. 방법, 도구, 방향, 보상은 언급하지 마라.");
	default:
		return Line + TEXT(" 네 목적에 따라 대답하거나 기묘하게 되물어라. 탈출법이나 단서는 숨겨라.");
	}
}

FString FTowerConversation::ClueLine() const
{
	if (!Location.ClueOverride.IsEmpty()) return Location.ClueOverride;
	return Location.Localize(TowerPhoneVoices::Get(Voice).Clue);
}

FString FTowerConversation::Fallback(const FTurn& Turn) const
{
	const auto& Profile = TowerPhoneVoices::Get(Voice);
	switch (Turn.Beat)
	{
	case EBeat::Warn: return Profile.bPolite
		? TEXT("그런 말 한 번만 더 하시면 제가 직접 그 방으로 갈 거예요.")
		: TEXT("한 번만 더 그런 식으로 말해 봐. 그땐 내가 직접 네 방으로 갈게.");
	case EBeat::Intrusion: return Profile.bPolite
		? TEXT("…수화기 내려놓으세요. 이제 뒤에서 말씀드릴게요.")
		: TEXT("…수화기 내려놔. 이제 네 뒤에서 말할게.");
	case EBeat::Apology: return Profile.bPolite
		? TEXT("사과는 받아들일게요. 다시는 그러지 마세요.") : TEXT("…그래. 이번 한 번은 못 들은 걸로 하지.");
	case EBeat::Clarify:
		if (Turn.Input.Proof == EProof::Memo)
			return Profile.bPolite ? TEXT("경비 일지, 지금 갖고 계세요?") : TEXT("일지는 네 손에 있어?");
		return Profile.bPolite ? TEXT("그 손거울, 지금 갖고 계세요?") : TEXT("손거울은 네가 갖고 있어?");
	case EBeat::Share:
		if (Voice == EVoice::Mocking && Turn.Input.bConfession)
			return FString(TEXT("…그 말은 남겨 둘게. ")) + ClueLine();
		return FString(Profile.Lead) + TEXT(" ") + ClueLine();
	case EBeat::Withhold:
		if (bWarned) return Profile.bPolite ? TEXT("아까 하신 말씀부터 취소해 주세요.") : TEXT("아까 한 말, 취소할 마음은 없어?");
		if (Turn.Input.bOffer) return Profile.bPolite ? TEXT("말씀만으로 믿긴 어렵네요.") : TEXT("…말로는 뭘 못 해?");
		return Location.Localize(Profile.Refusal);
	case EBeat::Laugh: return Exchanges % 2 ? TEXT("풉. …아, 계속해 봐.") : TEXT("하하. 그게 마지막으로 남길 말이야?");
	default:
		if (Turn.Input.bPromise) return Profile.bPolite ? TEXT("기다릴게요. 가져오시면 다시 전화해 주세요.") : TEXT("그럼 기다릴게. 약속한 거야.");
		if (Turn.Input.bCare) return Profile.bPolite ? TEXT("…제 걱정을 다 해 주시네요.") : TEXT("그런 말은 참 오랜만이네.");
		return Location.Localize(Profile.SmallTalk);
	}
}

bool FTowerConversation::AcceptReply(const FTurn& Turn, FString& Reply, bool bTeam) const
{
	using TowerDialogue::Has;
	const FString S = Reply.Replace(TEXT(" "), TEXT(""));
	// Reject common false receipt claims. No generated text is executable.
	if (Has(S, { TEXT("지급"), TEXT("보상"), TEXT("가방에넣"), TEXT("가방에녹음기"), TEXT("발밑에놓"),
		TEXT("전투시작"), TEXT("아이템획득") }) ||
		(S.Contains(TEXT("녹음기")) && Has(S, {TEXT("줄게"), TEXT("줄거"), TEXT("줬"), TEXT("넣었"), TEXT("뒀"),
			TEXT("건넸"), TEXT("드릴게"), TEXT("드렸"), TEXT("주겠"), TEXT("드리겠")})))
		return false;

	const bool bTool = Has(S, { TEXT("알람"), TEXT("녹음기"), TEXT("비상벨") });
	const bool bRoute = Has(S, { TEXT("계단"), TEXT("출구"), TEXT("탈출") })
		|| (!Location.Exit.IsEmpty() && S.Contains(Location.Exit.Replace(TEXT(" "), TEXT(""))));
	const bool bTactic = Has(S, { TEXT("유인"), TEXT("소리를쫓"), TEXT("소리를좇"), TEXT("소리를따라"),
		TEXT("소리따라"), TEXT("끌어내"), TEXT("소리만따라"), TEXT("소리나는쪽"), TEXT("소리만좇"),
		TEXT("소리만쫓"), TEXT("소리에반응"), TEXT("소리만듣"), TEXT("소리가나는쪽") })
		|| ((bTool || bRoute || S.Contains(TEXT("청취자"))) && Has(S, {TEXT("소리내"), TEXT("소리를내"), TEXT("소음")}));
	if (Turn.Beat != EBeat::Share)
	{
		if (Turn.Input.bOffer && Turn.Verified == EProof::None && Has(S, {TEXT("확인했"), TEXT("진짜네"), TEXT("맞네요")}))
			return false;
		return !bTactic && !(bTool && (bRoute || Has(S, {TEXT("울려"), TEXT("울리"), TEXT("눌러"), TEXT("누르"),
			TEXT("켜"), TEXT("놓"), TEXT("놔"), TEXT("틀어"), TEXT("재생"), TEXT("작동")})))
			&& !(bRoute && Has(S, {TEXT("멀리"), TEXT("먼곳"), TEXT("반대"), TEXT("비워"), TEXT("도망쳐"), TEXT("울려")}));
	}

	// A legacy relay ignores X-Tower-Context and returns a complete clue.
	// Use only its choice of tool. Never present its free-form directions.
	if (bTeam && bTool)
	{
		const auto& Profile = TowerPhoneVoices::Get(Voice);
		const TCHAR* Action = S.Contains(TEXT("비상벨")) ? TEXT("복도 비상벨을 울려")
			: S.Contains(TEXT("녹음기")) ? TEXT("곳에 녹음기를 놔") : TEXT("곳에 알람시계를 놔");
		Reply = Location.Localize(FString(Profile.Lead) + TEXT(" {Exit}에서 먼 ") + Action +
			(Profile.bPolite ? TEXT("요. 놈이 소리를 따라가면 {Go}세요.") : TEXT(". 놈이 소리를 따라가면 {Go}.")));
		return true;
	}
	if (bTool || bRoute || bTactic || Reply.Len() > 24 ||
		Has(S, { TEXT("안알려"), TEXT("못알려"), TEXT("싫어"), TEXT("거절"), TEXT("모르겠"), TEXT("안돼"),
			TEXT("알려줄수없"), TEXT("말해줄수없"), TEXT("말할수없"), TEXT("알려드릴수없"), TEXT("말씀드릴수없") }))
		return false;
	Reply += TEXT(" ");
	Reply += ClueLine();
	return true;
}
