// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Camera/CameraShakeBase.h"
#include "MyBondageLifeLibidoShake.generated.h"

UCLASS()
class UMyBondageLifeLibidoShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

	void GetShakePatternInfoImpl(FCameraShakeInfo& Info) const override;
	void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
		FCameraShakePatternUpdateResult& Result) override;
	bool IsFinishedImpl() const override;

	float Elapsed = 0.0f;
	static constexpr float Duration = 0.28f;
};

UCLASS()
class UMyBondageLifeLibidoShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	explicit UMyBondageLifeLibidoShake(const FObjectInitializer& ObjectInitializer);
};
