// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MyBondageLifeBodyProfile.generated.h"

USTRUCT()
struct FMyBondageLifeBodyProfile
{
	GENERATED_BODY()

	UPROPERTY() float HeightScale = 1.0f;
	UPROPERTY() int32 HairIndex = 1;
	UPROPERTY() int32 SkinId = 1;
	UPROPERTY() int32 SkinColorIndex = 1;
	UPROPERTY() int32 MakeupIndex = 1;
	UPROPERTY() int32 EyeIndex = 1;
	UPROPERTY() int32 BreastIndex = 1;
	UPROPERTY() int32 WaistIndex = 1;
	UPROPERTY() int32 ThighIndex = 1;
	UPROPERTY() int32 ButtIndex = 1;
	UPROPERTY() int32 ShoulderIndex = 0;
	UPROPERTY() int32 IdlePose = 0;
	UPROPERTY() int32 WalkPose = 0;

	bool IsValid() const;
};
