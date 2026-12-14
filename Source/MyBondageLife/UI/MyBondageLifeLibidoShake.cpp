// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeLibidoShake.h"

UMyBondageLifeLibidoShake::UMyBondageLifeLibidoShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UMyBondageLifeLibidoShakePattern>(TEXT("Pulse")));
}

void UMyBondageLifeLibidoShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& Info) const
{
	Info.Duration = FCameraShakeDuration(Duration);
}

void UMyBondageLifeLibidoShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params)
{
	Elapsed = 0.0f;
}

void UMyBondageLifeLibidoShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
	FCameraShakePatternUpdateResult& Result)
{
	Elapsed += Params.DeltaTime;
	const float Phase = FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f);
	const float Pulse = FMath::Sin(4.0f * PI * Phase) * FMath::Sin(PI * Phase);
	Result.Rotation = FRotator(0.32f * Pulse, 0.0f, 0.16f * Pulse);
}

bool UMyBondageLifeLibidoShakePattern::IsFinishedImpl() const
{
	return Elapsed >= Duration;
}
