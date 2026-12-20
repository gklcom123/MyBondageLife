// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AudioDeviceHandle.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MyBondageLifeAudioSubsystem.generated.h"

class USoundClass;
class USoundCue;
class USoundMix;
class IInputProcessor;

enum class EMyBondageLifeVolumeChannel : uint8
{
	Master,
	Music,
	Effects,
	UI,
	Count
};

/** Per-client audio preferences and hearing effects. */
UCLASS()
class UMyBondageLifeAudioSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr float EarOcclusionPitch = 0.35f;

	UMyBondageLifeAudioSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void BindToWorld(const UWorld& World);
	float GetVolume(EMyBondageLifeVolumeChannel Channel) const;
	void SetVolume(EMyBondageLifeVolumeChannel Channel, float Value);
	void SetEarOccluded(bool bOccluded);
	void SetEarMufflingEnabled(bool bEnabled);

	UFUNCTION()
	void PlayUIButtonClick();

private:
	void ReleaseAudioDevice();
	void ApplyVolume(EMyBondageLifeVolumeChannel Channel, float FadeSeconds);
	bool IsEarMixActive() const { return bEarOccluded && bEarMufflingEnabled; }
	void UpdateEarMix(bool bWasActive);

	UPROPERTY()
	TObjectPtr<USoundClass> MusicClass;

	UPROPERTY()
	TObjectPtr<USoundClass> EffectsClass;

	UPROPERTY()
	TObjectPtr<USoundClass> OtherEffectsClass;

	UPROPERTY()
	TObjectPtr<USoundClass> UIClass;

	UPROPERTY()
	TObjectPtr<USoundCue> UIButtonClickCue;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> VolumeMix;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> EarOcclusionMix;

	FAudioDeviceHandle AudioDevice;
	TSharedPtr<IInputProcessor> UIButtonInputProcessor;
	float Volumes[static_cast<int32>(EMyBondageLifeVolumeChannel::Count)] = {};
	bool bEarOccluded = false;
	bool bEarMufflingEnabled = true;
};
