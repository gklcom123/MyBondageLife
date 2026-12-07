// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MyBondageLifeQTEWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"

void UMyBondageLifeQTEWidget::SetStruggleProgress(float Percent)
{
	if (!StruggleProgressBar && WidgetTree)
	{
		StruggleProgressBar = Cast<UProgressBar>(WidgetTree->FindWidget(TEXT("W_StruggleProgressBar")));
	}
	if (StruggleProgressBar)
	{
		StruggleProgressBar->SetPercent(FMath::Clamp(Percent, 0.0f, 1.0f));
	}
}
