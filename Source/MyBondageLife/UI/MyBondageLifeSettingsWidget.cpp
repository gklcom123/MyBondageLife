// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeSettingsWidget.h"

#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeAudioSubsystem.h"
#include "Core/MyBondageLifeLocalSettings.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Internationalization/Internationalization.h"
#include "MyBondageLife.h"

namespace
{
	const TCHAR* SettingsSection = TEXT("/Script/MyBondageLife.Settings");
	const TCHAR* SettingsFile = TEXT("Game");

	void ShowVolume(UTextBlock* Label, float Value)
	{
		Label->SetText(FText::AsPercent(Value));
	}

	const TArray<FString>& QualityNames()
	{
		static TArray<FString> Names = { TEXT("非常低"), TEXT("低"), TEXT("中"), TEXT("高"), TEXT("非常高") };
		return Names;
	}

	const TArray<FString>& ResolutionNames()
	{
		static TArray<FString> Names = {
			TEXT("1280x720"), TEXT("1366x768"), TEXT("1600x900"),
			TEXT("1920x1080"), TEXT("2560x1440"), TEXT("3840x2160") };
		return Names;
	}

	const TArray<FString>& WindowModeNames()
	{
		static TArray<FString> Names = { TEXT("全屏"), TEXT("全屏窗口化"), TEXT("窗口") };
		return Names;
	}

	const TArray<FString>& LanguageNames()
	{
		static TArray<FString> Names = { TEXT("中文简体"), TEXT("中文繁体"), TEXT("英语"), TEXT("日语"), TEXT("韩语") };
		return Names;
	}
}

UMyBondageLifeSettingsWidget* UMyBondageLifeSettingsWidget::CreatePanel(APlayerController* Owner)
{
	if (!Owner)
	{
		return nullptr;
	}
	const auto WidgetClass = LoadClass<UMyBondageLifeSettingsWidget>(
		nullptr, TEXT("/Game/UI/WBP_Settings.WBP_Settings_C"));
	if (!WidgetClass)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("Settings: cannot load WBP_Settings."));
		return nullptr;
	}
	return CreateWidget<UMyBondageLifeSettingsWidget>(Owner, WidgetClass);
}

void UMyBondageLifeSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	W_Close->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
	W_Tab_Picture->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTab0Clicked);
	W_Tab_Sound->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTab1Clicked);
	W_Tab_LanguageGame->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTab2Clicked);

	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	const int32 AALevel = Settings ? Settings->GetAntiAliasingQuality() : 2;
	const int32 OverallLevel = Settings ? Settings->GetOverallScalabilityLevel() : 2;
	BindCombo(W_Quality, QualityNames(), OverallLevel >= 0 ? OverallLevel : AALevel,
		[this](int32 Index) { ApplyQualityLevel(Index); });
	BindCombo(W_AntiAliasing, QualityNames(), AALevel, [this](int32 Index) { ApplyAntiAliasing(Index); });
	BindCombo(W_VSync, { TEXT("开"), TEXT("关") }, !Settings || Settings->IsVSyncEnabled() ? 0 : 1,
		[this](int32 Index) { ApplyVSync(Index == 0); });

	const FIntPoint Resolution = Settings ? Settings->GetScreenResolution() : FIntPoint(1920, 1080);
	const FString ResolutionText = FString::Printf(TEXT("%dx%d"), Resolution.X, Resolution.Y);
	TArray<FString> ResolutionOptions = ResolutionNames();
	if (!ResolutionOptions.Contains(ResolutionText))
	{
		ResolutionOptions.Add(ResolutionText);
		ResolutionOptions.Sort([](const FString& A, const FString& B) { return FCString::Atoi(*A) < FCString::Atoi(*B); });
	}
	BindCombo(W_Resolution, ResolutionOptions, ResolutionOptions.IndexOfByKey(ResolutionText),
		[this, ResolutionOptions](int32 Index) { ApplyResolution(ResolutionOptions[Index]); });

	int32 ModeIndex = 2;
	if (Settings)
	{
		switch (Settings->GetFullscreenMode())
		{
		case EWindowMode::Fullscreen: ModeIndex = 0; break;
		case EWindowMode::WindowedFullscreen: ModeIndex = 1; break;
		default: break;
		}
	}
	BindCombo(W_WindowMode, WindowModeNames(), ModeIndex, [this](int32 Index) { ApplyWindowMode(Index); });

	BindVolume(W_MasterVolume, W_MasterVolumeValue, EMyBondageLifeVolumeChannel::Master);
	BindVolume(W_MusicVolume, W_MusicVolumeValue, EMyBondageLifeVolumeChannel::Music);
	BindVolume(W_EffectsVolume, W_EffectsVolumeValue, EMyBondageLifeVolumeChannel::Effects);
	BindVolume(W_UIVolume, W_UIVolumeValue, EMyBondageLifeVolumeChannel::UI);

	const FString SavedLanguage = LoadString(TEXT("Language"), TEXT("zh-Hans"));
	int32 LanguageIndex = 0;
	for (int32 Index = 0; Index < LanguageNames().Num(); ++Index)
	{
		if (SavedLanguage.Equals(LanguageCode(Index), ESearchCase::IgnoreCase))
		{
			LanguageIndex = Index;
			break;
		}
	}
	BindCombo(W_Language, LanguageNames(), LanguageIndex, [](int32 Index)
	{
		const TCHAR* Code = LanguageCode(Index);
		SaveString(TEXT("Language"), FString(Code));
		FInternationalization::Get().SetCurrentLanguage(Code);
	});
	W_EnableEarMuffling->SetIsChecked(MyBondageLifeLocalSettings::GetToggle(MyBondageLifeLocalSettings::EarMuffling));
	W_EnableStruggleMinigame->SetIsChecked(MyBondageLifeLocalSettings::GetToggle(MyBondageLifeLocalSettings::StruggleMinigame));
	W_EnableEarMuffling->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::HandleEarMufflingChanged);
	W_EnableStruggleMinigame->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::HandleStruggleMinigameChanged);
	if (W_EnableAllowAllBondage)
	{
		const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		bSyncingAllowAllBondage = true;
		W_EnableAllowAllBondage->SetIsChecked(Account && Account->IsAllowAllBondageEnabled());
		bSyncingAllowAllBondage = false;
		W_EnableAllowAllBondage->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::HandleAllowAllBondageChanged);
	}

	ClosePanel();
}

void UMyBondageLifeSettingsWidget::BindCombo(UComboBoxString* Combo, const TArray<FString>& Options,
	int32 CurrentIndex, TFunction<void(int32)> OnChanged)
{
	Combo->ClearOptions();
	for (const FString& Option : Options)
	{
		Combo->AddOption(Option);
	}
	Combo->SetSelectedIndex(FMath::Clamp(CurrentIndex, 0, Options.Num() - 1));

	auto* Proxy = NewObject<UMyBondageLifeSettingsActionProxy>(this);
	Proxy->Options = Options;
	Proxy->OnIndexChanged = MoveTemp(OnChanged);
	ActionProxies.Add(Proxy);
	Combo->OnSelectionChanged.AddUniqueDynamic(Proxy, &UMyBondageLifeSettingsActionProxy::HandleComboChanged);
}

UMyBondageLifeAudioSubsystem* UMyBondageLifeSettingsWidget::GetAudio() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAudioSubsystem>() : nullptr;
}

void UMyBondageLifeSettingsWidget::BindVolume(USlider* Slider, UTextBlock* ValueLabel, EMyBondageLifeVolumeChannel Channel)
{
	auto* Audio = GetAudio();
	const float Volume = Audio ? Audio->GetVolume(Channel) : 1.0f;
	Slider->SetValue(Volume);
	ShowVolume(ValueLabel, Volume);

	auto* Proxy = NewObject<UMyBondageLifeSettingsActionProxy>(this);
	Proxy->OnValueChanged = [WeakLabel = TWeakObjectPtr(ValueLabel), WeakAudio = TWeakObjectPtr(Audio), Channel](float Value)
	{
		if (auto* Label = WeakLabel.Get())
		{
			ShowVolume(Label, Value);
		}
		if (auto* Subsystem = WeakAudio.Get())
		{
			Subsystem->SetVolume(Channel, Value);
		}
	};
	ActionProxies.Add(Proxy);
	Slider->OnValueChanged.AddUniqueDynamic(Proxy, &UMyBondageLifeSettingsActionProxy::HandleSliderChanged);
}

void UMyBondageLifeSettingsWidget::HandleEarMufflingChanged(bool bEnabled)
{
	MyBondageLifeLocalSettings::SetToggle(MyBondageLifeLocalSettings::EarMuffling, bEnabled);
	if (auto* Audio = GetAudio())
	{
		Audio->SetEarMufflingEnabled(bEnabled);
	}
}

void UMyBondageLifeSettingsWidget::HandleStruggleMinigameChanged(bool bEnabled)
{
	MyBondageLifeLocalSettings::SetToggle(MyBondageLifeLocalSettings::StruggleMinigame, bEnabled);
}

void UMyBondageLifeSettingsWidget::HandleAllowAllBondageChanged(bool bEnabled)
{
	if (bSyncingAllowAllBondage)
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		bSyncingAllowAllBondage = true;
		W_EnableAllowAllBondage->SetIsChecked(false);
		bSyncingAllowAllBondage = false;
		return;
	}

	TWeakObjectPtr<UMyBondageLifeSettingsWidget> WeakThis(this);
	Account->SetAllowAllBondage(bEnabled, [WeakThis](bool bOk)
	{
		UMyBondageLifeSettingsWidget* Self = WeakThis.Get();
		if (!Self || !Self->W_EnableAllowAllBondage)
		{
			return;
		}
		if (!bOk)
		{
			const UMyBondageLifeAccountSubsystem* AccountNow = Self->GetGameInstance()
				? Self->GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
			Self->bSyncingAllowAllBondage = true;
			Self->W_EnableAllowAllBondage->SetIsChecked(AccountNow && AccountNow->IsAllowAllBondageEnabled());
			Self->bSyncingAllowAllBondage = false;
		}
	});
}

void UMyBondageLifeSettingsWidget::ApplyQualityLevel(int32 Level)
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SetOverallScalabilityLevel(FMath::Clamp(Level, 0, 4));
		Settings->SetAntiAliasingQuality(FMath::Clamp(Level, 0, 4));
		Settings->ApplySettings(false);
		Settings->SaveSettings();
	}
}

void UMyBondageLifeSettingsWidget::ApplyResolution(const FString& ResolutionText)
{
	FString Left;
	FString Right;
	if (!ResolutionText.Split(TEXT("x"), &Left, &Right))
	{
		return;
	}

	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SetScreenResolution(FIntPoint(FCString::Atoi(*Left), FCString::Atoi(*Right)));
		Settings->ApplyResolutionSettings(false);
		Settings->SaveSettings();
	}
}

void UMyBondageLifeSettingsWidget::ApplyWindowMode(int32 Mode)
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		const EWindowMode::Type NewMode =
			Mode == 0 ? EWindowMode::Fullscreen :
			(Mode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);

		Settings->SetFullscreenMode(NewMode);
		Settings->ApplyResolutionSettings(false);
		Settings->SaveSettings();
	}
}

void UMyBondageLifeSettingsWidget::ApplyVSync(bool bEnabled)
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SetVSyncEnabled(bEnabled);
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
	}
}

void UMyBondageLifeSettingsWidget::ApplyAntiAliasing(int32 Level)
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SetAntiAliasingQuality(FMath::Clamp(Level, 0, 4));
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
	}
}

void UMyBondageLifeSettingsWidget::SwitchTab(int32 TabIndex)
{
	W_TabSwitcher->SetActiveWidgetIndex(TabIndex);
	W_Tab_Picture->SetIsEnabled(TabIndex != 0);
	W_Tab_Sound->SetIsEnabled(TabIndex != 1);
	W_Tab_LanguageGame->SetIsEnabled(TabIndex != 2);
}

void UMyBondageLifeSettingsWidget::OpenPanel()
{
	SetVisibility(ESlateVisibility::Visible);
	SwitchTab(0);
}

void UMyBondageLifeSettingsWidget::ClosePanel()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UMyBondageLifeSettingsWidget::TogglePanel()
{
	if (IsPanelOpen())
	{
		ClosePanel();
	}
	else
	{
		OpenPanel();
	}
}

bool UMyBondageLifeSettingsWidget::IsPanelOpen() const
{
	return GetVisibility() != ESlateVisibility::Collapsed && GetVisibility() != ESlateVisibility::Hidden;
}

void UMyBondageLifeSettingsWidget::HandleCloseClicked()
{
	ClosePanel();
}

void UMyBondageLifeSettingsWidget::HandleTab0Clicked() { SwitchTab(0); }
void UMyBondageLifeSettingsWidget::HandleTab1Clicked() { SwitchTab(1); }
void UMyBondageLifeSettingsWidget::HandleTab2Clicked() { SwitchTab(2); }

const TCHAR* UMyBondageLifeSettingsWidget::LanguageCode(int32 Index)
{
	static const TCHAR* Codes[] = { TEXT("zh-Hans"), TEXT("zh-Hant"), TEXT("en"), TEXT("ja"), TEXT("ko") };
	return Codes[FMath::Clamp(Index, 0, 4)];
}

FString UMyBondageLifeSettingsWidget::LoadString(const TCHAR* Key, const FString& DefaultValue)
{
	FString Value = DefaultValue;
	if (GConfig)
	{
		GConfig->GetString(SettingsSection, Key, Value, SettingsFile);
	}
	return Value;
}

void UMyBondageLifeSettingsWidget::SaveString(const TCHAR* Key, const FString& Value)
{
	if (GConfig)
	{
		GConfig->SetString(SettingsSection, Key, *Value, SettingsFile);
		GConfig->Flush(false, SettingsFile);
	}
}

void UMyBondageLifeSettingsActionProxy::HandleComboChanged(FString SelectedItem, ESelectInfo::Type SelectInfo)
{
	if (!OnIndexChanged)
	{
		return;
	}

	const int32 Index = Options.IndexOfByKey(SelectedItem);
	if (Index != INDEX_NONE)
	{
		OnIndexChanged(Index);
	}
}

void UMyBondageLifeSettingsActionProxy::HandleSliderChanged(float NewValue)
{
	if (OnValueChanged)
	{
		OnValueChanged(NewValue);
	}
}
