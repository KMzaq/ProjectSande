#include "TowerPhoneInput.h"

#include "Internationalization/Regex.h"

namespace TowerPhoneInput
{
	using EProof = FTowerPhoneInput::EProof;

	bool Has(const FString& Line, const FRegexPattern& Pattern)
	{
		return FRegexMatcher(Pattern, Line).FindNext();
	}

	// Keep word boundaries until we know the subject. "꿈일지도" is not an 일지.
	EProof LastMention(const FString& Line, int32& After)
	{
		static const FRegexPattern Noun(TEXT(
			"(경비\\s*일지|(?:^|[^가-힣])일지|경비(?:원|\\s*아저씨)?(?:가|이|의)?\\s*(?:쓴|적은|기록|쪽지|수첩))"
			"|(손거울|(?:^|[^가-힣])거울)"));
		FRegexMatcher Match(Noun, Line);
		EProof Result = EProof::None;
		After = 0;
		while (Match.FindNext())
		{
			Result = Match.GetCaptureGroupBeginning(1) != INDEX_NONE ? EProof::Memo : EProof::Mirror;
			After = Match.GetMatchEnding();
		}
		return Result;
	}

	void ReadProof(FTowerPhoneInput& Out, const FString& Line, EProof AskedAbout)
	{
		int32 After;
		Out.Proof = LastMention(Line, After);
		FString Answer = Line.Mid(After).Replace(TEXT(" "), TEXT(""));
		// Only a direct answer may inherit the subject of the last question.
		static const FRegexPattern ShortAnswer(TEXT(
			"^(?:네|예|응|어|맞아|아니요?)?[,，.…]*(?:그거를|그거|그걸|그건)?(?:저도|저는|제가|내가|난|나도)?"
			"(?=봤|읽었|보았|찾았|주웠|가져왔|가지고|갖고|들고|있어|있습|여기있|없|못|안봤|안읽|안가져)"));
		if (Out.Proof == EProof::None)
		{
			if (AskedAbout == EProof::None) return;
			FRegexMatcher Short(ShortAnswer, Answer);
			if (!Short.FindNext()) return;
			Answer = Answer.Mid(Short.GetMatchEnding());
			Out.Proof = AskedAbout;
		}

		static const FRegexPattern Negative(TEXT(
			"없|못|않|아니야|아닙|아닌데|잃어|잃었|두고왔|놓고왔|버렸|안(?:봤|읽|찾|가져|갖|가지|들고|보여|챙)"));
		static const FRegexPattern Offer(TEXT(
			"찾았|봤|읽었|보았|주웠|챙겼|가져왔|발견했|보여줄게|보여드릴게|"
			"(?:갖고|가지고|들고)(?:왔|있)|(?:여기|내게|나한테|저한테|내손에|가방에)있|^(?:이|가|은|는)?있(?:어|습|다)"));
		static const FRegexPattern Unconfirmed(TEXT(
			"[?？]|어디|누가|나요|봤니|있니|찾았니|을까|으면|다면|을지도|는지|인지|몰라|모르|거짓말|농담|"
			"(?:찾아|알아|물어|들어|살펴|흉내내)봤"));
		// An unrelated follow-up question is fine, but an explicit refusal
		// or loss in the next clause still invalidates a claim of possession.
		static const FRegexPattern Decline(TEXT(
			"안보여|못보여|보여(?:주|드리)지않|보여(?:주|드리)기싫|보여(?:줄|드릴)(?:생각|수)가?없|"
			"잃어버렸|잃었|분실했|두고왔|놓고왔|버렸|지금은?(?:내게|저한테|가방에)?없"));
		static const FRegexPattern Promise(TEXT(
			"(?:가져올|찾아올|찾아볼|가져다줄|구해올|나중에보여줄|다음에보여줄)게|"
			"(?:가져오|찾아오|구해오)겠(?:어|습니다)|(?:나중에|다음에|내일).{0,8}보여(?:줄게|드릴게)"));
		// Keep the statement in "찾았어요. 계단은요?" or "찾았는데 도와줄래요?"
		static const FRegexPattern Boundary(TEXT("[.!。！…]|는데|으니"));
		FRegexMatcher End(Boundary, Answer);
		const bool bDeclined = Has(Answer, Decline);
		if (End.FindNext()) Answer.LeftInline(End.GetMatchBeginning());
		Out.bDenied = bDeclined || Has(Answer, Negative);
		const bool bClaim = !Out.bDenied && !Has(Answer, Unconfirmed);
		Out.bPromise = bClaim && Has(Line.Replace(TEXT(" "), TEXT("")), Promise);
		Out.bOffer = bClaim && !Out.bPromise && Has(Answer, Offer);
		Out.bAmbiguous = !Out.bOffer;
	}
}

// An NPC can mention a prop without asking about it. A short answer only
// inherits the subject of the final, explicit possession/reading question.
FTowerPhoneInput::EProof FTowerPhoneInput::AskedProof(const FString& Line)
{
	if (!Line.EndsWith(TEXT("?")) && !Line.EndsWith(TEXT("？"))) return EProof::None;
	int32 Start = Line.Len()-1;
	while (Start > 0 && !FCString::Strchr(TEXT(".?!。！？…"), Line[Start-1])) --Start;
	const FString Question = Line.Mid(Start);
	int32 After;
	const EProof Subject = TowerPhoneInput::LastMention(Question, After);
	if (Subject == EProof::None) return EProof::None;
	static const FRegexPattern Ask(TEXT("봤|보셨|보았|읽었|읽으셨|있|찾|가져|갖|가지고|들고"));
	static const FRegexPattern Other(TEXT("누가|누구|어떤|얼마|무슨|뭐가|어디|몇번째|이름|왜"));
	const FString Tail = Question.Mid(After).Replace(TEXT(" "), TEXT(""));
	return TowerPhoneInput::Has(Tail, Ask) && !TowerPhoneInput::Has(Question, Other) ? Subject : EProof::None;
}

FTowerPhoneInput FTowerPhoneInput::Read(const FString& Text, EProof AskedAbout, const FString& ExitLabel)
{
	using namespace TowerPhoneInput;
	FTowerPhoneInput Result;
	FString Line = Text.TrimStartAndEnd().ToLower();

	// Do not act on a quoted command, a reported threat or another person's claim.
	static const FRegexPattern Report(TEXT(
		"[\"“”‘’「」『』]|'[^']+'|라고했|라고하|라며|다고|다며|다던|다니|다는|죽인대|했대|라던|라고말|"
		"(?:누가|다른사람이|그사람이).{0,12}(?:찾았|읽었|봤|가져왔|주웠|들고있)"));
	if (Has(Line.Replace(TEXT(" "), TEXT("")), Report))
	{
		Result.bAmbiguous = true;
		return Result;
	}

	// A correction replaces the previous claim. It may still refer to its subject.
	static const FRegexPattern Correction(TEXT("아니(?:요)?[,，.…]|정정(?:할게요?)?[,，.:]|말고|아니라"));
	FRegexMatcher Edit(Correction, Line);
	int32 Start = 0;
	while (Edit.FindNext()) Start = Edit.GetMatchEnding();
	if (Start)
	{
		int32 After;
		const EProof Previous = LastMention(Line.Left(Start), After);
		if (Previous != EProof::None) AskedAbout = Previous;
		Line = Line.Mid(Start).TrimStartAndEnd();
	}

	ReadProof(Result, Line, AskedAbout);
	const FString S = Line.Replace(TEXT(" "), TEXT(""));
	// Escalation requires an address to the listener or a stand-alone command.
	// "전화가 꺼져", "그게 날 죽인다" and questions do not qualify.
	static const FRegexPattern Threat(TEXT(
		"(?:^|[.,!…])(?:야|내가|너는|너를|너|널|당신을|지금|당장|진짜|정말|입|그냥|다){0,5}"
		"(?:닥쳐|꺼져(?:버려)?|죽인다|죽이겠어|죽일거야|죽이겠다|(?:죽여|찢어)버(?:린다|릴거야|리겠다|리겠어|릴게)|"
		"가만안둬|(?:iwill|i'll)?killyou|shutup)[.!…！]*$"));
	static const FRegexPattern Apology(TEXT(
		"(?:미안(?:해요?|합니다|하다|했어(?:요)?|했습니다)?|죄송(?:해요?|합니다|했어요|했습니다)?|"
		"사과(?:드립니다|합니다|할게요?|드려요)|(?:^|내가|제가)잘못했(?:어요?|습니다)|sorry)[.!…！]*$"));
	static const FRegexPattern Disavow(TEXT("안미안|안죄송|안사과|안잘못|notsorry|사과할생각없|미안하지않"));
	Result.bThreat = Has(S, Threat);
	Result.bApology = !Result.bThreat && !Has(S, Disavow) && Has(S, Apology);
	if (Result.bThreat || Result.bApology) return Result;

	static const FRegexPattern Uncertain(TEXT(
		"^(?:네|예|응|그래|어|괜찮아(?:요)?|괜찮습니다|아니요?|됐어|좋아|알았어)?[.,!?…？]*$|"
		"죽인|죽여|죽일|닥쳐|꺼져|미안|죄송|사과|잘못했|sorry|꿈일지도"));
	Result.bAmbiguous = Result.bAmbiguous || Has(S, Uncertain);
	static const FRegexPattern Concern(TEXT(
		"괜찮으세|괜찮으신|괜찮니|다치지마|고마워|고맙|감사해|감사합|도와(?:줄게|드릴|줄까)|걱정마|안심해|믿을게"));
	static const FRegexPattern Refusal(TEXT("않|안도와|못도와|말아|하지마|필요없|고맙긴"));
	Result.bCare = !Result.bAmbiguous && !Has(S, Refusal) && Has(S, Concern);

	static const FRegexPattern Topic(TEXT("계단|시계|비상벨|녹음기|청취|탈출|출구|도망|괴물|빠져나|나가는|나갈|어떻게나가|피하|피할|유인|단서"));
	static const FRegexPattern Request(TEXT("[?？]|어떻게|어디|어딘|방법|는법|을법|알려|가르쳐|도움|좀줘|은요$"));
	static const FRegexPattern Plea(TEXT("도와(?:줘|주세|줄래|주시|주실)|살려(?:줘|주)|나가려면|escape|stairs|lure"));
	const bool bRoute = Has(S, Topic) || (!ExitLabel.IsEmpty() && S.Contains(ExitLabel.Replace(TEXT(" "), TEXT(""))));
	Result.bAsksWay = !Result.bDenied && !Has(S, Refusal) && (Has(S, Plea) || (bRoute && Has(S, Request)));

	static const FRegexPattern LastWords(TEXT("죽기전|내가죽으면|내가죽어도|마지막으로|마지막소원|유언|후회|미련"));
	static const FRegexPattern Personal(TEXT("엄마|아빠|어머니|아버지|가족|동생|누나|친구|내아이|내가족|고향|집에|약속|사랑한|전해줘"));
	static const FRegexPattern Feeling(TEXT("고싶|전해줘|찾아줘|보고파|그리워|후회(?:돼|해|한다|하고|가돼)|미련이남"));
	static const FRegexPattern NotWish(TEXT("[?？]|후회(?:가|는|도)?없|후회하지않|싶지않|죽었으면|죽으면좋|죽길바라"));
	Result.bConfession = !Result.bAmbiguous && Has(S, LastWords) && Has(S, Personal) && Has(S, Feeling) && !Has(S, NotWish);
	return Result;
}
