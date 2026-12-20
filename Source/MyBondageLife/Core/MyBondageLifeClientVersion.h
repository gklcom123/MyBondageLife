// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace MyBondageLifeClientVersion
{
	inline constexpr TCHAR Number[] = TEXT("0.10");

	constexpr bool IsValid(FStringView Version)
	{
		const int32 Length = Version.Len();
		const TCHAR* Characters = Version.GetData();
		if (Length < 4 || Characters[Length - 3] != TEXT('.'))
		{
			return false;
		}

		for (int32 Index = 0; Index < Length; ++Index)
		{
			if (Index != Length - 3 && (Characters[Index] < TEXT('0') || Characters[Index] > TEXT('9')))
			{
				return false;
			}
		}
		return true;
	}

	static_assert(IsValid(FStringView(Number, UE_ARRAY_COUNT(Number) - 1)), "Client version must use X.YY format.");
}
