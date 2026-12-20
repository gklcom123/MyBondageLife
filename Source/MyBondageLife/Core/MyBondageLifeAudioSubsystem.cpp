// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/MyBondageLifeAudioSubsystem.h"
#include "Core/MyBondageLifeLocalSettings.h"

#include "AudioDevice.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Button.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Slate/SObjectWidget.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundMix.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr TCHAR SettingsSection[] = TEXT("/Script/MyBondageLife.Settings");
	constexpr float EarOcclusionGain = 0.40f;
	constexpr float EarOcclusionCutoffHz = 1100.0f;
	constexpr float EarOcclusionFadeSeconds = 0.25f;

	struct FVolumePreference
	{
		const TCHAR* Key;
		float DefaultValue;
	};

	constexpr FVolumePreference VolumePreferences[] = {
		{ TEXT("MasterVolume"), 1.0f },
		{ TEXT("MusicVolume"), 0.8f },
		{ TEXT("SFXVolume"), 1.0f },
		{ TEXT("UIVolume"), 1.0f }
	};
	static_assert(UE_ARRAY_COUNT(VolumePreferences) == static_cast<int32>(EMyBondageLifeVolumeChannel::Count));

	class FUIButtonClickInputProcessor final : public IInputProcessor
	{
	public:
		explicit FUIButtonClickInputProcessor(UMyBondageLifeAudioSubsystem& InAudio) : Audio(&InAudio) {}

		void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

		bool HandleMouseButtonDownEvent(FSlateApplication& Slate, const FPointerEvent& Event) override
		{
			if (Event.IsTouchEvent() || Event.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				BindButtons(Slate.LocateWindowUnderMouse(
					Event.GetScreenSpacePosition(), Slate.GetInteractiveTopLevelWindows(), false, Event.GetUserIndex()));
			}
			return false;
		}

		bool HandleMouseButtonDoubleClickEvent(FSlateApplication& Slate, const FPointerEvent& Event) override
		{
			return HandleMouseButtonDownEvent(Slate, Event);
		}

		bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
		{
			if (Slate.GetNavigationActionFromKey(Event) == EUINavigationAction::Accept)
			{
				if (const TSharedPtr<SWidget> Focused = Slate.GetUserFocusedWidget(Event.GetUserIndex()))
				{
					FWidgetPath Path;
					if (Slate.FindPathToWidget(Focused.ToSharedRef(), Path))
					{
						BindButtons(Path);
					}
				}
			}
			return false;
		}

	private:
		void BindButtons(const FWidgetPath& Path)
		{
			UMyBondageLifeAudioSubsystem* Subsystem = Audio.Get();
			if (!Subsystem)
			{
				return;
			}

			// Resolve the live UMG buttons on the input path before Slate routes the event.
			// OnClicked handles successful activation, including release and keyboard clicks.
			UWidgetTree* Tree = nullptr;
			for (int32 Index = 0; Index < Path.Widgets.Num(); ++Index)
			{
				const TSharedRef<SWidget>& Widget = Path.Widgets[Index].Widget;
				if (Widget->GetType() == FName(TEXT("SObjectWidget")))
				{
					UUserWidget* Owner = StaticCastSharedRef<SObjectWidget>(Widget)->GetWidgetObject();
					Tree = Owner && Owner->GetGameInstance() == Subsystem->GetGameInstance() ? Owner->WidgetTree.Get() : nullptr;
				}
				else if (Tree && Widget->GetType() == FName(TEXT("SButton")))
				{
					if (UButton* Button = Cast<UButton>(Tree->FindWidget(Widget)))
					{
						Button->OnClicked.AddUniqueDynamic(Subsystem, &UMyBondageLifeAudioSubsystem::PlayUIButtonClick);
					}
				}
			}
		}

		TWeakObjectPtr<UMyBondageLifeAudioSubsystem> Audio;
	};
}

UMyBondageLifeAudioSubsystem::UMyBondageLifeAudioSubsystem()
{
	static ConstructorHelpers::FObjectFinder<USoundClass> Music(TEXT("/Game/Sound/SC_BGM.SC_BGM"));
	static ConstructorHelpers::FObjectFinder<USoundClass> Effects(TEXT("/Game/Sound/SC_Effect.SC_Effect"));
	static ConstructorHelpers::FObjectFinder<USoundClass> OtherEffects(TEXT("/Game/Sound/SC_Effect_Other.SC_Effect_Other"));
	static ConstructorHelpers::FObjectFinder<USoundClass> Interface(TEXT("/Game/Sound/SC_UI.SC_UI"));
	static ConstructorHelpers::FObjectFinder<USoundCue> Click(TEXT("/Game/Sound/UI/BtnClick_Cue.BtnClick_Cue"));
	MusicClass = Music.Object;
	EffectsClass = Effects.Object;
	OtherEffectsClass = OtherEffects.Object;
	UIClass = Interface.Object;
	UIButtonClickCue = Click.Object;
}

void UMyBondageLifeAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bEarMufflingEnabled = MyBondageLifeLocalSettings::GetToggle(MyBondageLifeLocalSettings::EarMuffling);
	if (FSlateApplication::IsInitialized() && !IsRunningDedicatedServer() && !IsRunningCommandlet())
	{
		UIButtonInputProcessor = MakeShared<FUIButtonClickInputProcessor>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(UIButtonInputProcessor);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(VolumePreferences); ++Index)
	{
		const FVolumePreference& Preference = VolumePreferences[Index];
		float Value = Preference.DefaultValue;
		if (GConfig && !GConfig->GetFloat(SettingsSection, Preference.Key, Value, GGameUserSettingsIni))
		{
			// Read values saved by the previous settings panel as a fallback.
			GConfig->GetFloat(SettingsSection, Preference.Key, Value, TEXT("Game"));
		}
		Volumes[Index] = FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, 1.0f) : Preference.DefaultValue;
	}

	VolumeMix = NewObject<USoundMix>(this);
	VolumeMix->Duration = -1.0f;

	EarOcclusionMix = NewObject<USoundMix>(this);
	EarOcclusionMix->Duration = -1.0f;
	EarOcclusionMix->FadeInTime = EarOcclusionFadeSeconds;
	EarOcclusionMix->FadeOutTime = EarOcclusionFadeSeconds;
	for (USoundClass* SoundClass : { MusicClass.Get(), EffectsClass.Get() })
	{
		if (SoundClass)
		{
			FSoundClassAdjuster& Adjuster = EarOcclusionMix->SoundClassEffects.AddDefaulted_GetRef();
			Adjuster.SoundClassObject = SoundClass;
			Adjuster.VolumeAdjuster = EarOcclusionGain;
			Adjuster.PitchAdjuster = SoundClass == MusicClass ? EarOcclusionPitch : 1.0f;
			Adjuster.LowPassFilterFrequency = EarOcclusionCutoffHz;
			Adjuster.bApplyToChildren = SoundClass == EffectsClass;
		}
	}
	if (OtherEffectsClass)
	{
		// Other effects already receive the parent class's gain and low-pass filter.
		FSoundClassAdjuster& Adjuster = EarOcclusionMix->SoundClassEffects.AddDefaulted_GetRef();
		Adjuster.SoundClassObject = OtherEffectsClass;
		Adjuster.PitchAdjuster = EarOcclusionPitch;
	}
}

void UMyBondageLifeAudioSubsystem::Deinitialize()
{
	if (UIButtonInputProcessor && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(UIButtonInputProcessor);
	}
	UIButtonInputProcessor.Reset();
	ReleaseAudioDevice();
	Super::Deinitialize();
}

void UMyBondageLifeAudioSubsystem::PlayUIButtonClick()
{
	if (UIButtonClickCue)
	{
		if (UAudioComponent* Click = UGameplayStatics::CreateSound2D(this, UIButtonClickCue))
		{
			Click->SoundClassOverride = UIClass;
			Click->Play();
		}
	}
}

void UMyBondageLifeAudioSubsystem::BindToWorld(const UWorld& World)
{
	FAudioDeviceHandle WorldDevice = World.GetAudioDevice();
	if (!WorldDevice.IsValid() || AudioDevice == WorldDevice)
	{
		return;
	}

	ReleaseAudioDevice();
	AudioDevice = MoveTemp(WorldDevice);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(VolumePreferences); ++Index)
	{
		ApplyVolume(static_cast<EMyBondageLifeVolumeChannel>(Index), 0.0f);
	}
	AudioDevice->PushSoundMixModifier(VolumeMix);
	if (IsEarMixActive())
	{
		AudioDevice->PushSoundMixModifier(EarOcclusionMix);
	}
}

float UMyBondageLifeAudioSubsystem::GetVolume(EMyBondageLifeVolumeChannel Channel) const
{
	return Volumes[static_cast<int32>(Channel)];
}

void UMyBondageLifeAudioSubsystem::SetVolume(EMyBondageLifeVolumeChannel Channel, float Value)
{
	const int32 Index = static_cast<int32>(Channel);
	if (!FMath::IsFinite(Value))
	{
		return;
	}
	const float ClampedValue = FMath::Clamp(Value, 0.0f, 1.0f);
	if (Volumes[Index] == ClampedValue)
	{
		return;
	}

	Volumes[Index] = ClampedValue;
	ApplyVolume(Channel, 0.05f);
	if (GConfig)
	{
		GConfig->SetFloat(SettingsSection, VolumePreferences[Index].Key, ClampedValue, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UMyBondageLifeAudioSubsystem::SetEarOccluded(bool bOccluded)
{
	const bool bWasActive = IsEarMixActive();
	bEarOccluded = bOccluded;
	UpdateEarMix(bWasActive);
}

void UMyBondageLifeAudioSubsystem::SetEarMufflingEnabled(bool bEnabled)
{
	const bool bWasActive = IsEarMixActive();
	bEarMufflingEnabled = bEnabled;
	UpdateEarMix(bWasActive);
}

void UMyBondageLifeAudioSubsystem::UpdateEarMix(bool bWasActive)
{
	const bool bIsActive = IsEarMixActive();
	if (AudioDevice.IsValid() && bWasActive != bIsActive)
	{
		if (bIsActive)
		{
			AudioDevice->PushSoundMixModifier(EarOcclusionMix);
		}
		else
		{
			AudioDevice->PopSoundMixModifier(EarOcclusionMix);
		}
	}
}

void UMyBondageLifeAudioSubsystem::ReleaseAudioDevice()
{
	if (AudioDevice.IsValid())
	{
		if (IsEarMixActive())
		{
			AudioDevice->PopSoundMixModifier(EarOcclusionMix);
		}
		AudioDevice->PopSoundMixModifier(VolumeMix);
		AudioDevice->SetTransientPrimaryVolume(1.0f);
		AudioDevice.Reset();
	}
}

void UMyBondageLifeAudioSubsystem::ApplyVolume(EMyBondageLifeVolumeChannel Channel, float FadeSeconds)
{
	if (!AudioDevice.IsValid())
	{
		return;
	}

	if (Channel == EMyBondageLifeVolumeChannel::Master)
	{
		AudioDevice->SetTransientPrimaryVolume(GetVolume(Channel));
		return;
	}

	USoundClass* Classes[] = { nullptr, MusicClass.Get(), EffectsClass.Get(), UIClass.Get() };
	if (USoundClass* SoundClass = Classes[static_cast<int32>(Channel)])
	{
		AudioDevice->SetSoundMixClassOverride(VolumeMix, SoundClass, GetVolume(Channel), 1.0f, FadeSeconds,
			Channel == EMyBondageLifeVolumeChannel::Effects);
	}
}
