#pragma once

#include "TowerConversation.h"

// Keep offline lines and the model's voice directions together. Hidden facts
// (in particular the exit mechanic) never go into the persona prompt.
namespace TowerPhoneVoices
{
	struct FProfile
	{
		const TCHAR* Id;
		const TCHAR* Persona;
		const TCHAR* Greeting;
		const TCHAR* Return;
		const TCHAR* AfterWarning;
		const TCHAR* AfterApology;
		const TCHAR* SmallTalk;
		const TCHAR* Refusal;
		const TCHAR* Lead;
		const TCHAR* Clue;
		int32 TrustToHelp;
		bool bPolite;
	};

	inline constexpr FProfile Profiles[] = {
		{
			TEXT("neighbor"),
			TEXT("떨리는 존댓말의 옆집 사람. 자기 안전이 먼저라 숨은 위치는 절대 말하지 않는다. 남의 공포에는 약하다. 벽 너머 발소리를 듣는다."),
			TEXT("{Receiver}{At}죠? 소리 낮춰요. 방금 {Place} 앞을 지나갔어요."),
			TEXT("…아직 거기 계세요? 끊고 나니까 벽이 조용해져서요."),
			TEXT("다시 거셨네요. 아까처럼 말씀하시면 제가 직접 찾아갈 거예요."),
			TEXT("아까 사과는 들었어요. 이번엔 목소리 좀 낮춰 줘요."),
			TEXT("잠깐만요. …그쪽에서도 벽 긁는 소리가 나요?"),
			TEXT("저도 살고 싶어요. 어디 숨었는지는 묻지 말아요."),
			TEXT("…한 번만 말할게요."),
			TEXT("{Exit}에서 먼 곳에 알람시계를 놔요. 그게 소리를 따라가면 {Go}요."),
			0, true
		},
		{
			TEXT("guarded"),
			TEXT("경비원의 기록을 찾는 의심 많은 목소리. 존댓말로 상대의 정체를 떠본다. {MemoRoom}에 경비 일지가 있었지만 누가 챙겼는지는 모른다."),
			TEXT("전화 받기 전에… {MemoRoom}에서 경비 아저씨가 쓴 거 봤어요?"),
			TEXT("또 그 번호네요. 그동안 경비 일지는 찾았어요?"),
			TEXT("끊으면 기록도 사라질 줄 알았어요? 아까 한 말부터 취소해요."),
			TEXT("사과는 기록해 뒀어요. 아직 믿는다는 뜻은 아니에요."),
			TEXT("거기서 제 목소리가 몇 번 들리는지 세어 보시겠어요?"),
			TEXT("그걸 왜 묻죠? 혹시 {MemoRoom}에서 경비 일지를 보셨어요?"),
			TEXT("한 번만 말씀드릴게요."),
			TEXT("{Exit}에서 먼 복도 비상벨을 울려요. 그게 소리를 쫓아갈 때 {Go}세요."),
			1, true
		},
		{
			TEXT("aloof"),
			TEXT("거울 속에서 전화한 무심한 존재. 짧은 반말. {Receiver}의 손거울에 누가 남는지에만 관심이 있다. 비치지 않은 곳을 봤다고 하지 않는다."),
			TEXT("내가 걸었나? …{Place}에 아직 손거울 있어?"),
			TEXT("끊은 건 넌데 거울 속 넌 아직 듣고 있네."),
			TEXT("그 말 잊으라고? 아직 거울에 입 모양이 남았어."),
			TEXT("사과한 건 너야, 거울에 있는 쪽이야?"),
			TEXT("너 지금 눈 감아 봐. …한쪽이 늦네."),
			TEXT("네가 {Go}면 거울엔 누가 남는데?"),
			TEXT("거울은 두고 가."),
			TEXT("{Exit}에서 먼 곳에 알람시계를 놔. 놈이 소리를 따라갈 때 {Go}."),
			2, false
		},
		{
			TEXT("mocking"),
			TEXT("전화한 사람들의 마지막 말을 수집하지만 목적은 숨긴다. 반말로 비웃고 떠본다. 뻔한 부탁엔 웃어넘기고 진솔한 마지막 소망이나 후회에는 잠시 웃음을 멈춘다."),
			TEXT("후후… 넌 몇 번째야? 경비 일지에 네 이름도 있던데."),
			TEXT("또 너야? 마지막 말은 딱 한 번만 더 받는데."),
			TEXT("하하. 아까 한 말, 직접 만나서도 할 수 있어?"),
			TEXT("아까 그 사과, 제법 그럴듯하던데. 후후."),
			TEXT("네 목소리로 내일도 이 전화를 받을 수 있을까?"),
			TEXT("내가 그걸 왜 답해 줘야 하지?"),
			TEXT("…이번엔 살려 줄게."),
			TEXT("{Exit}에서 먼 복도 비상벨을 울려. 놈이 소리를 따라갈 때 {Go}."),
			2, false
		}
	};

	inline const FProfile& Get(FTowerConversation::EVoice Voice)
	{
		static_assert(UE_ARRAY_COUNT(Profiles) == int32(FTowerConversation::EVoice::Mocking) + 1);
		return Profiles[int32(Voice)];
	}
}
