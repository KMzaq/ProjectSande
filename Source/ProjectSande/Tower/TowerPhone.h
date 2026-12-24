#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "TowerConversation.h"
#include "TowerPhone.generated.h"

class ATowerPlayerController;
class IHttpRequest;
class SEditableTextBox;
class SWidget;
class UGameViewportClient;

// A call owns its own input, short conversation and at most one pending reply.
// IsActive() is the inherited component activation state.
UCLASS()
class UTowerPhone : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowerPhone();
	void Open(int32 Seed, bool bHasMemo, bool bHasMirror, int32 Sanity, const FTowerFloorPhone& InPhone);
	void Close();
	bool Submit(const FString& Text);

	// One submitted line stays pending across both HTTP attempts and the delay.
	bool IsWaiting() const { return !PendingPayload.IsEmpty(); }
	bool IsRetrying() const { return bRetrying; }
	bool HasClue() const { return Contact.bClue; }
	bool HasGift() const { return Contact.Gift == FTowerConversation::EGift::Pending; }
	void RecordGift(bool bInBag) { Contact.RecordGift(bInBag); }
	bool IsWarned() const { return Contact.bWarned; }
	bool IsIntrusion() const { return Contact.bIntrusion; }
	bool WantsClose() const;
	bool UsedModel() const { return bUsedModel; }
	const TArray<FString>& Lines() const { return History; }
	int32 ReconnectIndex() const { return ReconnectAt; }
	const FString& ReconnectLine() const { return ReconnectGreeting; }
	FString ProviderLabel() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class EProvider : uint8 { Offline, Ollama, GPT, Team };
	EProvider Provider = EProvider::Offline;
	FString TeamEndpoint;
	FString TeamAccess;
	FString ProviderNotice;
	FString Model;
	int32 Port = 11434;
	bool bShaken = false;
	FTowerConversation Contact;
	FTowerConversation::FTurn Turn;
	double DropAt = 0;
	bool bWantsClose = false;
	bool bUsedModel = false;
	TArray<FString> History;
	// A reconnection is an additional NPC line, not a made-up player turn.
	FString ReconnectGreeting;
	int32 ReconnectAt = INDEX_NONE;
	FString PendingPayload;
	FString PendingContext;
	FTimerHandle RetryTimer;
	bool bRetrying = false;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Pending;
#if !UE_BUILD_SHIPPING
	friend void TickTowerRunTest(ATowerPlayerController&, float);
	TFunction<void()> SimulatedAttempt;
#endif

	TWeakObjectPtr<UGameViewportClient> Viewport;
	TSharedPtr<SWidget> InputLayer;
	TSharedPtr<SEditableTextBox> TextBox;

	void ShowInput();
	FString MakeBody() const;
	void SendAttempt();
	void FinishAttempt(int32 Code, FString Content);
	void Answer(FString Reply = {}, const FString& Intent = {});
};
