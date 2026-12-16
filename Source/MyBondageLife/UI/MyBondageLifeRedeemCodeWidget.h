#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeRedeemCodeWidget.generated.h"

class UButton;
class UEditableTextBox;
class UTextBlock;

UCLASS(Blueprintable)
class MYBONDAGELIFE_API UMyBondageLifeRedeemCodeWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open();

protected:
	virtual void NativeConstruct() override;

private:
	UFUNCTION() void SubmitCode();
	UFUNCTION() void HandleCodeCommitted(const FText& Text, ETextCommit::Type CommitMethod);
	UFUNCTION() void OpenAfdianShop();
	UFUNCTION() void Close();

	void ShowMessage(const FString& Text, bool bError);
	UFUNCTION() void UpdateBalance();
	void SetRequestInFlight(bool bInFlight);

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UEditableTextBox> W_Code;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Redeem;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_BuyCode;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> W_Close;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Status;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> W_Balance;

	bool bRequestInFlight = false;
};
