// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifeUIStyle.h"

#include "Components/EditableTextBox.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "MyBondageLife.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"

namespace MyBondageLifeUI
{
	void ApplyReadableTextInputStyle(UEditableTextBox* TextBox, int32 FontSize)
	{
		if (!TextBox)
		{
			return;
		}

		FEditableTextBoxStyle Style = TextBox->GetWidgetStyle();

		// The field is dark so light text reads well on the dark menus. The stock
		// rounded border image is reused; only its tint changes.
		Style.BackgroundColor = FLinearColor(0.04f, 0.05f, 0.07f, 0.90f);
		Style.BackgroundImageNormal.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		Style.BackgroundImageHovered.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		Style.BackgroundImageFocused.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		Style.BackgroundImageReadOnly.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

		// Placeholder text (drawn from ForegroundColor) is a readable light grey,
		// typed text turns near-white and fully white while the field has focus.
		Style.ForegroundColor = FSlateColor(FLinearColor(0.82f, 0.85f, 0.92f, 1.0f));
		Style.FocusedForegroundColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
		Style.ReadOnlyForegroundColor = FSlateColor(FLinearColor(0.74f, 0.77f, 0.84f, 1.0f));

		if (FontSize > 0)
		{
			Style.TextStyle.SetFont(Font(FontSize));
		}

		TextBox->SetWidgetStyle(Style);
		// UE 5.8 Slate keeps a pointer to the style passed to SetWidgetStyle.
		// Rebind it to the persistent UEditableTextBox copy before Style goes out of scope.
		TextBox->SetWidgetStyle(TextBox->GetWidgetStyle());
	}

	UFont* LoadUIFont()
	{
		// 纯 Slate 控件（STextBlock 等）不会持有字体的 GC 引用；跨地图时必须让字体常驻，
		// 否则切图后 FSlateFontInfo 会指向已回收对象，首次绘制就会崩溃。
		static UFont* CachedFont = nullptr;
		if (IsValid(CachedFont))
		{
			return CachedFont;
		}

		UFont* Font = LoadObject<UFont>(nullptr,
			TEXT("/Game/Font/AlimamaFangYuanTiVF-Thin-2_Font.AlimamaFangYuanTiVF-Thin-2_Font"));
		if (Font)
		{
			Font->AddToRoot();
		}

		CachedFont = Font;
		return Font;
	}


	FSlateFontInfo Font(int32 Size)
	{
		if (UFont* UIFont = LoadUIFont())
		{
			return FSlateFontInfo(UIFont, Size);
		}

		FSlateFontInfo Info;
		Info.Size = Size;
		Info.FontObject = MyBondageLifeUI::LoadUIFont();
		return Info;
	}

	FSlateFontInfo FontWithEmoji(int32 Size)
	{
		// 目前与 UI 字体相同；字体补上 emoji 字形后自动显示。
		return Font(Size);
	}

	void ApplyFonts(UWidget* Root)
	{
		if (!Root)
		{
			return;
		}

		UFont* UIFont = LoadUIFont();
		if (!UIFont)
		{
			return;
		}

		TArray<UWidget*> Stack;

		// UUserWidget 本身不是 Panel：必须从它的 WidgetTree 根控件开始遍历。
		if (const UUserWidget* UserWidget = Cast<UUserWidget>(Root))
		{
			if (UserWidget->WidgetTree && UserWidget->WidgetTree->RootWidget)
			{
				Stack.Add(UserWidget->WidgetTree->RootWidget);
			}
		}
		else
		{
			Stack.Add(Root);
		}

		while (Stack.Num() > 0)
		{
			UWidget* Current = Stack.Pop();
			if (!Current)
			{
				continue;
			}

			if (UTextBlock* Label = Cast<UTextBlock>(Current))
			{
				FSlateFontInfo Info = Label->GetFont();
				Info.FontObject = UIFont;
				Label->SetFont(Info);
			}

			if (UPanelWidget* Panel = Cast<UPanelWidget>(Current))
			{
				for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
				{
					Stack.Add(Panel->GetChildAt(Index));
				}
			}
		}
	}
}
