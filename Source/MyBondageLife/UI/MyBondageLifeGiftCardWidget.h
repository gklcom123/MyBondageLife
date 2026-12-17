#pragma once

#include "Blueprint/UserWidget.h"
#include "Core/MyBondageLifeGiftCard.h"
#include "Types/SlateEnums.h"
#include "MyBondageLifeGiftCardWidget.generated.h"

class UButton;
class UComboBoxString;
class UEditableTextBox;
class UTextBlock;

UCLASS()
class UMyBondageLifeGiftCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open();

protected:
	virtual void NativeConstruct() override;

private:
	UFUNCTION() void Close();
	UFUNCTION() void PreviewCode();
	UFUNCTION() void Confirm();
	UFUNCTION() void Back();
	UFUNCTION() void OnCodeCommitted(const FText& Text, ETextCommit::Type Method);
	UFUNCTION() void OnOptionChanged(FString Option, ESelectInfo::Type Method);
	UFUNCTION() UWidget* GenerateChoiceLabel(FString Option);

	void ShowPreview();
	void ShowReceipt(const FMyBondageLifeGiftReceipt& Receipt);
	void ShowStatus(const FString& Message, bool bError = false);
	void SetBusy(bool bInFlight);

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> W_Entry;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> W_Preview;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEditableTextBox> W_Code;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_Status;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_Summary;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_Rewards;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_Choice;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_CheckCode;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Confirm;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Back;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Close;

	FString CheckedCode;
	FMyBondageLifeGiftPreview CheckedGift;
	bool bBusy = false;
};
