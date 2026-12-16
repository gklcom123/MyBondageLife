#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifePatreonWidget.generated.h"

class FJsonObject;
class UButton;
class UScrollBox;
class UTextBlock;

UCLASS(Blueprintable)
class MYBONDAGELIFE_API UMyBondageLifePatreonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	using FResponse = TFunction<void(bool, int32, const TSharedPtr<FJsonObject>&)>;
	void Request(const TCHAR* Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body, FResponse OnDone);
	void QueryStatus();
	void Poll();
	void RefreshButtons();
	void SetNotice(const FString& Text);
	void RestoreUnlinkPrompt();

	UFUNCTION() void StartLink();
	UFUNCTION() void ConfirmLink();
	UFUNCTION() void RefreshMembership();
	UFUNCTION() void Unlink();
	UFUNCTION() void LoadHistory();
	UFUNCTION() void Close();

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Identity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Membership;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Status;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Balance;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Notice;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_UnlinkLabel;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UScrollBox> W_History;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Link;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Confirm;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Refresh;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Unlink;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_HistoryButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Close;

	FString LinkRequestId;
	FTimerHandle PollTimer;
	double LinkDeadline = 0;
	double SyncDeadline = 0;
	double NextSyncPoll = 0;
	double RefreshAvailableAt = 0;
	uint32 ViewGeneration = 0;
	bool bOpen = false;
	bool bBusy = false;
	bool bStatusKnown = false;
	bool bLinked = false;
	bool bAwaitingConfirmation = false;
	bool bConfirmingUnlink = false;
};
