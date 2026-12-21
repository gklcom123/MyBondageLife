// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MyBondageLifeSettingsWidget.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class USlider;
class UTextBlock;
class UWidgetSwitcher;
class UMyBondageLifeAudioSubsystem;
enum class EMyBondageLifeVolumeChannel : uint8;

/**
 *  WBP_Settings 的逻辑父类。控件布局和样式由蓝图维护。
 *
 *  画面：画质等级、分辨率、窗口模式、垂直同步、抗锯齿质量（直接作用于 GameUserSettings）。
 *  声音：总音量 / 背景 / 音效 / UI 音量滑条（实时应用并保存到本机）。
 *  语言：中文简体 / 中文繁体 / 英语 / 日语 / 韩语（写入 Internationalization 并保存）。
 */

/** 动态委托代理：把组合框与滑块的委托转给各自的设置。 */
UCLASS()
class UMyBondageLifeSettingsActionProxy : public UObject
{
	GENERATED_BODY()

public:

	TFunction<void(int32)> OnIndexChanged;
	TArray<FString> Options;

	TFunction<void(float)> OnValueChanged;

	UFUNCTION()
	void HandleComboChanged(FString SelectedItem, ESelectInfo::Type SelectInfo);

	UFUNCTION()
	void HandleSliderChanged(float NewValue);
};
UCLASS()
class MYBONDAGELIFE_API UMyBondageLifeSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	static UMyBondageLifeSettingsWidget* CreatePanel(APlayerController* Owner);

	void OpenPanel();
	void ClosePanel();
	void TogglePanel();
	bool IsPanelOpen() const;

protected:

	virtual void NativeOnInitialized() override;

	/** 画面页 */
	void BindCombo(UComboBoxString* Combo, const TArray<FString>& Options, int32 CurrentIndex, TFunction<void(int32)> OnChanged);
	void BindVolume(USlider* Slider, UTextBlock* ValueLabel, EMyBondageLifeVolumeChannel Channel);
	UMyBondageLifeAudioSubsystem* GetAudio() const;
	void ApplyQualityLevel(int32 Level);
	void ApplyResolution(const FString& ResolutionText);
	void ApplyWindowMode(int32 Mode);
	void ApplyVSync(bool bEnabled);
	void ApplyAntiAliasing(int32 Level);

	/** 页签切换 */
	void SwitchTab(int32 TabIndex);

	/** 配置读写（DefaultGame.ini [/Script/MyBondageLife.Settings]）。 */
	static FString LoadString(const TCHAR* Key, const FString& DefaultValue);
	static void SaveString(const TCHAR* Key, const FString& Value);

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleTab0Clicked();
	UFUNCTION() void HandleTab1Clicked();
	UFUNCTION() void HandleTab2Clicked();

	UFUNCTION() void HandleEarMufflingChanged(bool bEnabled);
	UFUNCTION() void HandleStruggleMinigameChanged(bool bEnabled);
	UFUNCTION() void HandleAllowAllBondageChanged(bool bEnabled);

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidgetSwitcher> W_TabSwitcher;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Close;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Tab_Picture;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Tab_Sound;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> W_Tab_LanguageGame;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_Quality;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_Resolution;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_WindowMode;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_VSync;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_AntiAliasing;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UComboBoxString> W_Language;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<USlider> W_MasterVolume;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<USlider> W_MusicVolume;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<USlider> W_EffectsVolume;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<USlider> W_UIVolume;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_MasterVolumeValue;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_MusicVolumeValue;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_EffectsVolumeValue;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> W_UIVolumeValue;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UCheckBox> W_EnableEarMuffling;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UCheckBox> W_EnableStruggleMinigame;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UCheckBox> W_EnableAllowAllBondage;

	/** 由服务器回包/失败回滚设置复选框时，避免再次触发保存请求。 */
	bool bSyncingAllowAllBondage = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMyBondageLifeSettingsActionProxy>> ActionProxies;

	/** 语言代码（用于 Internationalization）。 */
	static const TCHAR* LanguageCode(int32 Index);
};
